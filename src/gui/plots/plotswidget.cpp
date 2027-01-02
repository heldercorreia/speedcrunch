// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotswidget.h"

#include "base/anglemode.h"
#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "core/session/sessionhistory.h"
#include "gui/editor/editorcompletion.h"
#include "gui/editor/editorutils.h"
#include "gui/theme/oklchutils.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotfit.h"
#include "gui/plots/plotpolar.h"
#include "gui/plots/plottoolbar.h"
#include "gui/plots/plottooltip.h"
#include "gui/plots/plottransform.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/themedlineedit.h"

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QJsonObject>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QElapsedTimer>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QIcon>
#include <QHeaderView>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStyleOption>
#include <QStylePainter>
#include <QTextDocumentFragment>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

const QStringList& allowedPlotFunctions()
{
    static const QStringList functions = QStringLiteral(
        "abs cbrt ceil floor frac int sgn sqrt exp ln log10 log2 sin cos tan cot sec csc "
        "arcsin arccos arctan arctan2 erf erfc erfi gamma lngamma max min round roundeven trunc")
                                             .split(QLatin1Char(' '));
    return functions;
}

QLocale plotLocale()
{
    const char radix = Settings::instance()->radixCharacter();
    QLocale locale = radix == ',' ? QLocale(QLocale::German) : QLocale::c();
    locale.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
    return locale;
}

class PlotBoundSpinBox : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::lineEdit;

    PlotBoundSpinBox(const QLocale& locale, QWidget* parent)
        : QDoubleSpinBox(parent)
    {
        setLocale(locale);
        m_validator.setLocale(locale);
        m_validator.setNotation(QDoubleValidator::ScientificNotation);
        setDecimals(std::numeric_limits<double>::max_exponent10 + std::numeric_limits<double>::digits10);
        setRange(-std::numeric_limits<double>::max(), std::numeric_limits<double>::max());
        setKeyboardTracking(false);
        connect(lineEdit(), &QLineEdit::textEdited, this, [this]() { m_rejected = false; });
    }

    void setPlotScale(PlotScale scale) { m_scale = scale; }

    void setBoundValue(double value)
    {
        // QDoubleSpinBox::setValue rounds in fixed-point notation. Let the
        // spin box read the shortest round-trip text instead, even for
        // subnormal values near the smallest span.
        m_rejected = false;
        lineEdit()->setText(textFromValue(value));
        interpretText();
    }

    std::optional<double> boundValue() const
    {
        bool ok = false;
        const double parsed = locale().toDouble(text(), &ok);
        if (m_rejected || !ok || !std::isfinite(parsed))
            return std::nullopt;
        return parsed;
    }

    void stepBy(int steps) override
    {
        if (steps == 0)
            return;
        const auto& limits = PlotAxis::limits(m_scale);
        const double current = boundValue().value_or(value());
        // A logarithmic bound steps by a decade.
        double next = m_scale == PlotScale::Log10 ? current * std::pow(10.0, steps)
                                                 : std::fma(singleStep(), steps, current);
        if (m_scale == PlotScale::Linear && next == current)
            next = std::nextafter(current, steps > 0 ? limits.highestCoordinate : limits.lowestCoordinate);
        setBoundValue(qBound(limits.lowestCoordinate, next, limits.highestCoordinate));
        selectAll();
    }

    QValidator::State validate(QString& input, int& position) const override
    {
        // Parse complete values directly so decimals are not limited by
        // their position relative to the radix point. The dialog checks
        // the scale and the relationship between the two bounds.
        bool ok = false;
        const double value = locale().toDouble(input, &ok);
        return ok && std::isfinite(value) ? QValidator::Acceptable : m_validator.validate(input, position);
    }

protected:
    double valueFromText(const QString& text) const override { return locale().toDouble(text); }

    void fixup(QString&) const override
    {
        // Qt restores the previous value on focus loss. Keep the error so
        // that clicking OK cannot silently apply a different range.
        m_rejected = true;
    }

    StepEnabled stepEnabled() const override
    {
        if (isReadOnly())
            return StepNone;
        const auto& limits = PlotAxis::limits(m_scale);
        const double current = boundValue().value_or(value());
        StepEnabled enabled;
        if (current < limits.highestCoordinate)
            enabled |= StepUpEnabled;
        if (current > limits.lowestCoordinate)
            enabled |= StepDownEnabled;
        return enabled;
    }

    QString textFromValue(double value) const override
    {
        const char format = value != 0 && (qAbs(value) < 1e-9 || qAbs(value) >= 1e9) ? 'g' : 'f';
        return locale().toString(value, format, QLocale::FloatingPointShortest);
    }

private:
    QDoubleValidator m_validator;
    PlotScale m_scale = PlotScale::Linear;
    mutable bool m_rejected = false;
};

class PlotExpressionEdit : public ThemedLineEdit {
    static constexpr int FunctionColumn = 1;

public:
    // What the text at a cursor position belongs to: a parametric curve,
    // where t is a name to complete too, or a polar curve, where θ is.
    enum class Curve { None, Parametric, Polar, PolarRegion };
    using CurveContext = std::function<Curve(const QString& text, int position)>;
    void setCurveContext(CurveContext context) { m_curveContext = std::move(context); }

    explicit PlotExpressionEdit(QWidget* parent)
        : ThemedLineEdit(parent)
        , m_completer(new QCompleter(this))
        , m_completionModel(new QStandardItemModel(0, 3, m_completer))
    {
        setAttribute(Qt::WA_MacShowFocusRect, false);
        m_completer->setObjectName(QStringLiteral("plotFunctionCompleter"));
        m_completer->setWidget(this);
        m_completer->setModel(m_completionModel);
        m_completer->setCompletionColumn(FunctionColumn);
        m_completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
        m_completer->setMaxVisibleItems(8);
        m_completer->setWrapAround(false);
        auto* popup = new QTreeView;
        popup->setObjectName(QStringLiteral("plotCompletionPopup"));
        popup->setHeaderHidden(true);
        popup->header()->setStretchLastSection(false);
        popup->setRootIsDecorated(false);
        popup->setEditTriggers(QAbstractItemView::NoEditTriggers);
        popup->setSelectionBehavior(QAbstractItemView::SelectRows);
        popup->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        popup->setMouseTracking(true);
        m_completer->setPopup(popup);
#ifdef Q_OS_MACOS
        popup->setAttribute(Qt::WA_TranslucentBackground);
#endif
        connect(popup, &QAbstractItemView::entered, popup, [popup](const QModelIndex& index) {
            popup->setCurrentIndex(index.siblingAtColumn(FunctionColumn));
        });
        connect(this, &QLineEdit::textEdited, this, &PlotExpressionEdit::offerCompletions);
        connect(m_completer, qOverload<const QString&>(&QCompleter::activated),
                this, &PlotExpressionEdit::insertCompletion);
    }

protected:
    bool event(QEvent* event) override
    {
        // QCompleter forwards these keys to the field before handling them.
        // Accept the selection before the field uses Tab to move focus.
        if (event->type() == QEvent::KeyPress) {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Enter || key->key() == Qt::Key_Return) {
                auto* popup = m_completer->popup();
                if (popup->isVisible() && popup->currentIndex().isValid()) {
                    const QString name = popup->currentIndex().siblingAtColumn(FunctionColumn).data().toString();
                    popup->hide();
                    insertCompletion(name);
                    event->accept();
                    return true;
                }
            }
        }
        return ThemedLineEdit::event(event);
    }

    void changeEvent(QEvent* event) override
    {
        ThemedLineEdit::changeEvent(event);
        if (event->type() == QEvent::StyleChange)
            setAttribute(Qt::WA_MacShowFocusRect, false);
        // The theme style sheet pads the field, and its size changes with
        // either event. A hidden field does not update the layouts around it,
        // so the row would keep the old height and cut letters like y.
        if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange) {
            if (isVisible())
                updateGeometry();
            else
                m_geometryChanged = true;
        }
    }

    void showEvent(QShowEvent* event) override
    {
        ThemedLineEdit::showEvent(event);
        if (std::exchange(m_geometryChanged, false))
            updateGeometry();
    }

    void paintEvent(QPaintEvent* event) override
    {
        ThemedLineEdit::paintEvent(event);
        if (hasFocus() && styleSheet().isEmpty()) {
            QPainter painter(this);
            painter.setRenderHint(QPainter::Antialiasing);
            const QColor ring = legibleForegroundForBackground(palette().color(QPalette::Base),
                                                               palette().color(QPalette::Highlight), 3);
            painter.setPen(QPen(ring, 2));
            painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 5, 5);
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const auto modifiers = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
        if (!(event->modifiers() & modifiers)) {
            const QString input = event->key() == Qt::Key_Dead_Circumflex
                ? QString(MathDsl::PowOp) : event->text();
            if (!input.isEmpty() && input.at(0).isPrint())
                finishParameterName(input);
            if (!input.isEmpty() && handlePowerInput(input, std::exchange(m_deadCaret, false))) {
                event->accept();
                return;
            }
            const QString typed = event->text();
            if (!typed.isEmpty() && std::all_of(typed.cbegin(), typed.cend(), [](QChar ch) { return ch.isPrint(); })) {
                const int start = hasSelectedText() ? selectionStart() : cursorPosition();
                const QString adjusted = adjustedInput(typed, start);
                if (adjusted != typed) {
                    if (!adjusted.isEmpty())
                        insert(adjusted);
                    event->accept();
                    return;
                }
            }
        }
        ThemedLineEdit::keyPressEvent(event);
    }

    void inputMethodEvent(QInputMethodEvent* event) override
    {
        // A finished commit that goes on past theta, never while composing.
        if (event->preeditString().isEmpty() && event->replacementLength() == 0 && event->replacementStart() == 0
            && !event->commitString().isEmpty()) {
            finishParameterName(event->commitString());
        }
        if (adjustInputAt(cursorPosition()) && !hasSelectedText() && event->replacementLength() == 0) {
            if (event->commitString().isEmpty()
                && EditorUtils::textContainsOnlyCaretOperators(event->preeditString())) {
                m_deadCaret = true;
                event->accept();
                return;
            }
            if (!event->commitString().isEmpty()) {
                const bool deadCaret = std::exchange(m_deadCaret, false);
                const auto modifiers = Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
                if (!(QApplication::keyboardModifiers() & modifiers)
                    && handlePowerInput(event->commitString(), deadCaret, true)) {
                    event->accept();
                    return;
                }
            } else if (event->preeditString().isEmpty()) {
                m_deadCaret = false;
            }
        }
        const int start = event->replacementLength() > 0 ? cursorPosition() + event->replacementStart()
            : hasSelectedText() ? selectionStart() : cursorPosition();
        const QString adjusted = adjustedInput(event->commitString(), start);
        if (adjusted != event->commitString()) {
            QInputMethodEvent normalized(event->preeditString(), event->attributes());
            normalized.setCommitString(adjusted, event->replacementStart(), event->replacementLength());
            ThemedLineEdit::inputMethodEvent(&normalized);
            return;
        }
        ThemedLineEdit::inputMethodEvent(event);
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        m_deadCaret = false;
        ThemedLineEdit::focusOutEvent(event);
    }

private:
    std::pair<int, int> completionSpan(const QString& source) const
    {
        const int position = cursorPosition();
        int start = position;
        int end = position;
        const auto isIdentifierChar = [](QChar ch) {
            return ch.isLetterOrNumber() || ch == UnicodeChars::LowLine;
        };
        while (start > 0 && isIdentifierChar(source.at(start - 1)))
            --start;
        while (start < position && source.at(start).isDigit())
            ++start;
        while (end < source.size() && isIdentifierChar(source.at(end)))
            ++end;
        return {start, end};
    }

    void offerCompletions(const QString& source)
    {
        if (m_insertingCompletion)
            return;

        const Settings& settings = *Settings::instance();
        const int position = cursorPosition();
        const int start = completionSpan(source).first;
        if (!settings.autoCompletion || !settings.autoCompletionBuiltInFunctions || start == position
            || (start > 0 && source.at(start - 1) == MathDsl::DollarSign)
            || EditorUtils::isInsideCommentFromQuestionMark(source, position)
            || EditorUtils::isInsideUnmatchedSquareBracketContext(source, position)) {
            m_completer->popup()->hide();
            return;
        }

        using CompletionMatching::Match;
        const auto fragment = QStringView(source).sliced(start, position - start);
        QList<std::pair<Match, QString>> ranked;
        for (const QString& name : allowedPlotFunctions()) {
            const Match match = CompletionMatching::rank(name, fragment);
            if (match != Match::None)
                ranked.append({match, name});
        }
        const Curve curve = m_curveContext ? m_curveContext(source, position) : Curve::None;
        if (curve == Curve::Parametric) {
            const QString& parameter = PlotParametric::parameterName();
            const Match match = CompletionMatching::rank(parameter, fragment);
            if (match != Match::None)
                ranked.append({match, parameter});
        } else if (curve == Curve::Polar || curve == Curve::PolarRegion) {
            // θ matches the start of theta too, and shows as θ where typing
            // turns theta into θ.
            const Match ascii = CompletionMatching::rank(PlotPolar::asciiParameterName(), fragment);
            const Match match = qMin(CompletionMatching::rank(PlotPolar::parameterName(), fragment),
                                     ascii <= Match::PrefixIgnoringCase ? ascii : Match::None);
            if (match != Match::None) {
                ranked.append({match, adjustInputAt(position) ? PlotPolar::parameterName()
                                                              : PlotPolar::asciiParameterName()});
            }
        }
        // r starts a polar curve.
        if (m_curveContext && QStringView(source).left(start).trimmed().isEmpty()) {
            const Match match = CompletionMatching::rank(PlotPolar::radiusName(), fragment);
            if (match != Match::None)
                ranked.append({match, PlotPolar::radiusName()});
        }
        std::sort(ranked.begin(), ranked.end());
        if (ranked.isEmpty()) {
            m_completer->popup()->hide();
            return;
        }
        auto* popup = static_cast<QTreeView*>(m_completer->popup());
        const auto surfaces = ThemeAppearance::generatedSurfaceColors(&settings);
        const auto theme = ThemeAppearance::completionPopupTheme(
            surfaces, settings.dockAppearance == Settings::DockAppearanceSystem);
        popup->setFrameShape(theme.background.isValid() || theme.cornerRadius > 0
                                 ? QFrame::NoFrame : QFrame::StyledPanel);
        ToolTipStyleUtils::applyTreePopupTheme(popup, theme);
        ToolTipStyleUtils::setSmoothPopupCorners(popup, theme.background.isValid() ? 0 : theme.cornerRadius);

        popup->setUpdatesEnabled(false);
        m_completionModel->removeRows(0, m_completionModel->rowCount());
        QFont markerFont = popup->font();
        markerFont.setItalic(true);
        for (const auto& entry : std::as_const(ranked)) {
            const bool parameter = isParameter(entry.second);
            // As the editor marks functions and variables.
            auto* marker = new QStandardItem(parameter ? QStringLiteral("x") : QStringLiteral("f"));
            marker->setFont(markerFont);
            marker->setTextAlignment(Qt::AlignCenter);
            const Function* function = FunctionRepo::instance()->find(entry.second);
            const QString description = entry.second == PlotPolar::radiusName()
                ? QCoreApplication::translate("PlotsWidget", "Radius of a polar curve")
                : PlotPolar::isParameterName(entry.second)
                ? QCoreApplication::translate("PlotsWidget", "Angle of the polar curve")
                : parameter ? QCoreApplication::translate("PlotsWidget", "Parameter of the curve")
                : function  ? function->name()
                            : QString();
            m_completionModel->appendRow({marker, new QStandardItem(entry.second), new QStandardItem(description)});
        }
        int width = 1;
        for (int column = 0; column < m_completionModel->columnCount(); ++column) {
            popup->resizeColumnToContents(column);
            popup->setColumnWidth(column, popup->columnWidth(column) + (column == 0 ? 18 : 25));
            width += popup->columnWidth(column);
        }
        const int anchor = qMax(0, cursorRect().left() - fontMetrics().horizontalAdvance(fragment.toString()));
        m_completer->complete(QRect(anchor, 0, width, height()));
        ToolTipStyleUtils::applyRoundedPopupMask(popup, theme.cornerRadius);
        popup->setCurrentIndex(m_completer->completionModel()->index(0, FunctionColumn));
        popup->setUpdatesEnabled(true);
    }

    // The names of curves, which take no parentheses.
    static bool isParameter(const QString& name)
    {
        return name == PlotParametric::parameterName() || PlotPolar::isParameterName(name)
            || name == PlotPolar::radiusName();
    }

    // Turns a whole theta just before the input into θ, as the input goes on
    // past the name, in a polar curve. A selection that the input replaces
    // keeps its place in the text.
    void finishParameterName(const QString& input)
    {
        if (input.isEmpty() || Evaluator::isIdentifierContinueChar(input.at(0)))
            return;
        const bool selected = hasSelectedText();
        const int selectionFrom = selected ? selectionStart() : cursorPosition();
        if (!adjustInputAt(selectionFrom))
            return;
        const QString source = text();
        if (!QStringView(source).left(selectionFrom).endsWith(PlotPolar::asciiParameterName()))
            return;
        const QString candidate = source.left(selectionFrom) + input
            + source.mid(selectionFrom + (selected ? selectedText().size() : 0));
        const bool polarRegion = m_curveContext && m_curveContext(candidate, selectionFrom) == Curve::PolarRegion;
        const auto edit = PlotPolar::parameterNameEdit(text(), selectionFrom, polarRegion);
        if (!edit)
            return;
        const int selectionLength = selected ? int(selectedText().size()) : 0;
        const bool backward = selected && cursorPosition() == selectionFrom;
        applyPowerEdit(*edit);
        if (!selected)
            return;
        const int from = selectionFrom + int(edit->text.size()) - (edit->end - edit->start);
        if (backward)
            setSelection(from + selectionLength, -selectionLength);
        else
            setSelection(from, selectionLength);
    }

    void insertCompletion(const QString& name)
    {
        const QScopedValueRollback inserting(m_insertingCompletion, true);
        const QString source = text();
        const auto [start, end] = completionSpan(source);
        if (isParameter(name)) {
            setSelection(start, end - start);
            insert(name);
            return;
        }
        int next = end;
        while (next < source.size() && source.at(next).isSpace())
            ++next;
        const bool hasArguments = next < source.size() && source.at(next) == MathDsl::GroupStart;
        setSelection(start, end - start);
        insert(hasArguments ? name : name + MathDsl::GroupStart + MathDsl::GroupEnd);
        setCursorPosition(hasArguments ? start + name.size() + (next - end) + 1
                                       : cursorPosition() - 1);
    }

    bool adjustInputAt(int position) const
    {
        return Settings::instance()->automaticInputAdjustments
            && !EditorUtils::isInsideCommentFromQuestionMark(text(), position);
    }

    QString adjustedInput(const QString& input, int position) const
    {
        if (input.isEmpty() || !adjustInputAt(position))
            return input;
        const QString normalized = EditorUtils::normalizeExpressionTypedInEditor(input);
        if (normalized == QString(MathDsl::MulCrossOp)
            && EditorUtils::isInsideUnmatchedSquareBracketContext(text(), position)) {
            return QString(MathDsl::MulDotOp);
        }
        return normalized;
    }

    void applyPowerEdit(const EditorUtils::TextEdit& edit)
    {
        if (edit.text.isEmpty())
            return;
        setSelection(edit.start, edit.end - edit.start);
        insert(edit.text);
    }

    bool handlePowerInput(const QString& input, bool deadCaret = false, bool composed = false)
    {
        if (!adjustInputAt(cursorPosition()) || hasSelectedText() || input.size() != 1)
            return false;

        const QString current = text();
        const int position = cursorPosition();
        const QChar typed = input.at(0);
        const QChar previous = EditorUtils::previousNonSpaceChar(current, position);
        const bool unitContext = EditorUtils::isInsideUnmatchedSquareBracketContext(current, position);
        if (deadCaret && unitContext && !EditorUtils::isCaretOperatorAlias(previous)
            && !EditorUtils::isValidUnitExponentBase(previous)) {
            return true;
        }

        if (const auto edit = EditorUtils::superscriptPowerEdit(current, position, typed, deadCaret, composed)) {
            applyPowerEdit(*edit);
            return true;
        }
        if (typed == MathDsl::DotSep || typed == MathDsl::CommaSep) {
            if (const auto edit = EditorUtils::decimalPowerEdit(current, position, input)) {
                applyPowerEdit(*edit);
                setCursorPosition(edit->start + edit->text.size() - 1);
                return true;
            }
        }
        if (EditorUtils::isCaretOperatorAlias(typed)) {
            if ((unitContext && !EditorUtils::isValidUnitExponentBase(previous))
                || EditorUtils::isCaretOperatorAlias(previous)
                || MathDsl::isSuperscriptPowerChar(previous)
                || EditorUtils::isAnyAdditionOperator(previous)
                || MathDsl::isSubtractionOperatorAlias(previous)
                || MathDsl::isDivisionOperatorAlias(previous)
                || EditorUtils::isAnyMultiplicationOperator(previous)) {
                return true;
            }
            insert(QString(MathDsl::PowOp));
            return true;
        }
        // <= and >= become ≤ and ≥, but not after a shift, << or >>.
        if (typed == MathDsl::Equals && position > 0
            && (current.at(position - 1) == MathDsl::LessThanOp || current.at(position - 1) == MathDsl::GreaterThanOp)
            && (position < 2 || current.at(position - 2) != current.at(position - 1))) {
            const bool less = current.at(position - 1) == MathDsl::LessThanOp;
            applyPowerEdit({position - 1, position,
                            QString(less ? MathDsl::LessOrEqualOp : MathDsl::GreaterOrEqualOp)});
            return true;
        }
        if (typed == MathDsl::MulOpAl1
            && (previous == MathDsl::MulOpAl1 || previous == MathDsl::MulCrossOp
                || (unitContext && previous == MathDsl::MulDotOp))) {
            const int start = EditorUtils::previousNonSpaceIndex(current, position);
            const QChar base = EditorUtils::previousNonSpaceChar(current, start);
            if (!MathDsl::isSuperscriptPowerChar(base))
                applyPowerEdit({start, position, QString(MathDsl::PowOp)});
            return true;
        }
        return false;
    }

    bool m_deadCaret = false;
    bool m_geometryChanged = false;
    QCompleter* m_completer;
    QStandardItemModel* m_completionModel;
    bool m_insertingCompletion = false;
    CurveContext m_curveContext;
};

class PlotRowButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        if (!styleSheet().isEmpty() || underMouse() || isDown() || hasFocus()) {
            QToolButton::paintEvent(event);
            return;
        }

        // Some system styles draw a bezel even for idle auto-raise buttons.
        QStyleOptionToolButton option;
        initStyleOption(&option);
        QStylePainter painter(this);
        painter.drawControl(QStyle::CE_ToolButtonLabel, option);
    }
};

class PlotMoveHandle : public PlotRowButton {
public:
    explicit PlotMoveHandle(QWidget* parent) : PlotRowButton(parent)
    {
        setAutoRaise(true);
        setCursor(Qt::OpenHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setIconSize(QSize(12, 12));
        setMinimumSize(20, 20);
        setAttribute(Qt::WA_LayoutUsesWidgetRect);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        PlotRowButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().buttonText());
        const QPointF center = QRectF(rect()).center();
        for (int y : {-4, 0, 4}) {
            for (int x : {-2, 2})
                painter.drawEllipse(center + QPointF(x, y), 1.25, 1.25);
        }
    }
};

class PlotDropIndicator : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().highlight());
    }
};

// Shows the color of a curve. Its menu has no arrow, so the button stays a
// plain dot until it has focus or the mouse is over it.
class PlotColorButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.features &= ~QStyleOptionToolButton::HasMenu;
        QStylePainter painter(this);
        if (!styleSheet().isEmpty() || underMouse() || isDown() || hasFocus())
            painter.drawComplexControl(QStyle::CC_ToolButton, option);
        else
            painter.drawControl(QStyle::CE_ToolButtonLabel, option);
    }
};

// Fill opacities in the color menu of a curve, in percent. At 0, a region
// shows only its boundary.
constexpr int fillOpacities[] = {0, 10, 20, 30, 50, 70, 100};
// Line widths in the color menu of a curve, in pixels.
constexpr int lineWidths[] = {1, 2, 3, 4, 6};

constexpr int sampleTimeLimitMs = 20 * PlotSampler::timeScale;
constexpr int polarRegionBatchMs = 5;
constexpr int curveTimeLimitMs = 1000 * PlotSampler::timeScale;
// A setting is a short calculation, as the bounds of a curve are.
constexpr int settingTimeLimitMs = 200 * PlotSampler::timeScale;
// Equations sample the plane instead of a line, so they get more time.
constexpr int equationTimeLimitMs = 4000 * PlotSampler::timeScale;
// Parametric curves evaluate two coordinates for each sample, and sample
// their whole interval of t whatever the view.
constexpr int parametricTimeLimitMs = 4000 * PlotSampler::timeScale;
// The rough pass of an equation plans its cells for this share of the time
// limit, so that it shows the curve soon.
constexpr int roughEquationTimeShare = 4;
// A new curve is first sampled on a grid this many times coarser, so it shows
// sooner. The full pass reuses those values, which lie on its own grid.
constexpr int roughStepFactor = 4;
// Above the evaluations of one pass. The grid has fewer than twice the
// minimum number of intervals, plus one at each end.
constexpr qsizetype maxCachedSamples = 1 << 16;
static_assert(maxCachedSamples > PlotSampler::maxEvaluations(2 * PlotSampler::minGridIntervals + 2));
// Above the samples of one pass of a parametric curve.
constexpr qsizetype maxCachedParametricSamples = 2 * ParametricPlotSampler::defaultMaxSamples;
// The lines of a curve passed their tests for the view of their pass. They
// stay until the next pass ends while the view zooms in by up to this
// factor, so they stray from the curve at most as many times as far as the
// tests allowed.
constexpr double maxCurveZoom = 1.5;
// How often a curve without lines for the view shows the lines of its pass
// so far.
constexpr int curveProgressMs = 50;
constexpr int visibleFunctionRows = 5;

// The grids by the names they are saved with. None has no name.
const QString& gridName(Settings::PlotsGrid grid)
{
    static const QString none;
    static const QString cartesian = QStringLiteral("cartesian");
    static const QString polar = QStringLiteral("polar");
    return grid == Settings::PlotsGridCartesian ? cartesian : grid == Settings::PlotsGridPolar ? polar : none;
}

// Saved views without a grid, or with one this version does not know, show
// none.
Settings::PlotsGrid gridNamed(const QString& name)
{
    for (const Settings::PlotsGrid grid : {Settings::PlotsGridCartesian, Settings::PlotsGridPolar}) {
        if (gridName(grid) == name)
            return grid;
    }
    return Settings::PlotsGridNone;
}

const QString& xName()
{
    static const QString name = QStringLiteral("x");
    return name;
}

const QString& yName()
{
    static const QString name = QStringLiteral("y");
    return name;
}

// A coordinate of a parametric curve as the axis places it.
double transformedCoordinate(PlotScale scale, double value, bool belowDoubleRange)
{
    // A value above zero too small for a double lies far below the view of
    // a logarithmic axis.
    if (belowDoubleRange && scale == PlotScale::Log10)
        return -std::numeric_limits<double>::infinity();
    return PlotAxis::forward(scale, value);
}

PlotCanvas::Endpoint canvasEndpoint(const ParametricPlotSampler::Endpoint& end)
{
    return {end.point, end.included};
}

// Ends the last polyline of a contour, if it has not ended yet.
void appendGap(QVector<QPointF>& outline, bool always = false)
{
    const double undefined = std::numeric_limits<double>::quiet_NaN();
    if (always || (!outline.isEmpty() && !std::isnan(outline.constLast().x())))
        outline.append(QPointF(undefined, undefined));
}

// The lines of a radial outline that belong to lobes narrower than a pixel,
// by the sample each one ends at. A few of them can be narrow parts that still
// show as a line, so only a longer series of them counts.
QVector<bool> blurredLobes(const QVector<ParametricPlotSampler::Sample>& samples, const PlotRange& view,
                           const QSizeF& size)
{
    constexpr double narrowPx = 0.5;
    constexpr int seriesFlanks = 4;
    QVector<bool> result(samples.size(), false);
    const auto toPixels = [&](const QPointF& point) {
        return QPointF(point.x() / view.width() * size.width(), point.y() / view.height() * size.height());
    };
    // Each flank of a lobe runs outward or inward all along.
    struct Flank {
        qsizetype first;
        qsizetype last;
        bool narrow;
    };
    QVector<Flank> flanks;
    const auto endFlank = [&](qsizetype first, qsizetype last) {
        const QPointF& a = samples.at(first).point;
        const QPointF& b = samples.at(last).point;
        const double near = std::hypot(a.x(), a.y());
        const double far = std::hypot(b.x(), b.y());
        // How far apart its first and last rays lie where the outer one ends.
        const double turns = samples.at(last).t - samples.at(first).t;
        const QPointF from = toPixels(PlotPolar::pointAt(qMax(near, far), samples.at(first).t, AngleMode::Turn));
        const QPointF to = toPixels(PlotPolar::pointAt(qMax(near, far), samples.at(last).t, AngleMode::Turn));
        const double length = qMax(std::hypot(from.x(), from.y()), std::hypot(to.x(), to.y()));
        const double width = length > 0 ? qAbs(from.x() * to.y() - from.y() * to.x()) / length : 0;
        const bool narrow = turns < 0.25 && width < narrowPx
            && std::hypot(toPixels(a).x() - toPixels(b).x(), toPixels(a).y() - toPixels(b).y()) > narrowPx;
        flanks.append({first, last, narrow});
    };
    const auto endSeries = [&](bool unresolved) {
        // So does anything that narrow between rays that tell nothing.
        if (unresolved && std::all_of(flanks.cbegin(), flanks.cend(), [](const Flank& flank) { return flank.narrow; })) {
            for (const Flank& flank : std::as_const(flanks))
                std::fill(result.begin() + flank.first + 1, result.begin() + flank.last + 1, true);
        }
        for (qsizetype start = 0; start < flanks.size();) {
            qsizetype end = start;
            while (end < flanks.size() && flanks.at(end).narrow)
                ++end;
            if (end - start >= seriesFlanks) {
                for (qsizetype i = flanks.at(start).first + 1; i <= flanks.at(end - 1).last; ++i)
                    result[i] = true;
            }
            start = qMax(end, start + 1);
        }
        flanks.clear();
    };
    qsizetype first = 0;
    int direction = 0;
    for (qsizetype i = 1; i <= samples.size(); ++i) {
        const bool joined = i < samples.size() && !samples.at(i - 1).breakAfter && std::isfinite(samples.at(i - 1).point.x())
            && std::isfinite(samples.at(i).point.x());
        if (!joined) {
            if (i - 1 > first)
                endFlank(first, i - 1);
            endSeries(i < samples.size() && samples.at(i - 1).unresolved && first > 0 && samples.at(first - 1).unresolved);
            first = i;
            direction = 0;
            continue;
        }
        const double change = std::hypot(samples.at(i).point.x(), samples.at(i).point.y())
            - std::hypot(samples.at(i - 1).point.x(), samples.at(i - 1).point.y());
        const int next = change > 0 ? 1 : change < 0 ? -1 : direction;
        if (direction != 0 && next != direction) {
            endFlank(first, i - 1);
            first = i - 1;
        }
        direction = next;
    }
    return result;
}

// Adds the line between the ends of two neighboring rays to the outline of a
// radial region.
void appendRadialLine(QVector<QPointF>& outline, const ParametricPlotSampler::Sample& left,
                      const ParametricPlotSampler::Sample& right)
{
    if (left.clipped && right.clipped) {
        appendGap(outline);
        return;
    }
    if (outline.isEmpty() || std::isnan(outline.constLast().x()))
        outline.append(left.point);
    outline.append(right.point);
    // Each side reaches the origin separately. Trace can stop here.
    if (right.point.isNull())
        appendGap(outline);
}

}

struct PlotsWidget::EvaluationState {
    SymbolContext sourceSymbols;
    GlobalSymbols::UserDefinitionNames definitionNames;
    SymbolContext symbols;
    QJsonObject symbolValues;
    EvaluationContext context;
    Settings::NumberFormatStyle numberFormat{};
    char radix = '\0';

    bool matchesSettings(const EvaluationContext& current, const Settings& settings) const
    {
        return context.angle == current.angle && context.complexOn == current.complexOn
            && context.unit == current.unit && context.round == current.round && context.unitExp == current.unitExp
            && numberFormat == settings.numberFormatStyle && radix == settings.radixCharacter();
    }

    bool updateSymbols(const Evaluator& evaluator)
    {
        const SymbolContext& source = evaluator.symbolContext();
        auto names = source.globals().userDefinitionNames();
        if (sourceSymbols.sharesStorageWith(source) && names.variables == definitionNames.variables
            && names.functions == definitionNames.functions && names.units == definitionNames.units) {
            return false;
        }
        sourceSymbols = source;
        definitionNames = std::move(names);

        // Different sessions can contain identical plot symbols. Compare their
        // stored values to preserve precision, including complex components.
        Evaluator globalEvaluator;
        globalEvaluator.copyGlobalSymbolContextFrom(evaluator);
        const SymbolContext& globals = globalEvaluator.symbolContext();
        const auto serialize = [](const auto& items, auto identifier) {
            QJsonObject values;
            for (const auto& item : items) {
                QJsonObject value;
                item.serialize(value);
                values.insert((item.*identifier)(), value);
            }
            return values;
        };
        QJsonObject values{
            {QStringLiteral("variables"), serialize(globals.variables().toList(), &Variable::identifier)},
            {QStringLiteral("functions"), serialize(globals.functions().toList(), &UserFunction::name)},
            {QStringLiteral("units"), serialize(globals.units().toList(), &UserUnit::name)}
        };
        symbols = globals;
        if (symbolValues == values)
            return false;
        symbolValues = std::move(values);
        return true;
    }
};

PlotsWidget::PlotsWidget(QWidget* parent)
    : QWidget(parent)
    , m_canvas(new PlotCanvas(this))
    , m_toolbar(new PlotToolbar(m_canvas))
    , m_functions(new QGroupBox(this))
    , m_scroll(new QScrollArea(m_functions))
    , m_rows(new QWidget(m_scroll))
    , m_rowsLayout(new QVBoxLayout(m_rows))
    , m_dropIndicator(new PlotDropIndicator(m_rows))
    , m_fitCurves(m_toolbar->button(PlotToolbar::FitCurves))
    , m_reset(m_toolbar->button(PlotToolbar::ResetView))
    , m_equalAxes(m_toolbar->button(PlotToolbar::EqualAxes))
    , m_trace(m_toolbar->button(PlotToolbar::Trace))
    , m_intersectionButton(m_toolbar->button(PlotToolbar::Intersections))
    , m_axisRange(m_toolbar->button(PlotToolbar::AxesAndGrid))
    , m_errorMessage(new QLabel(m_functions))
    , m_intersectionMessage(new QLabel(m_functions))
    , m_expressionToolTip(new PlotToolTip(QStringLiteral("plotExpressionToolTip"), this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    layout->addWidget(m_canvas, 1);
    layout->addWidget(m_functions);
    auto* functionsLayout = new QGridLayout(m_functions);
    functionsLayout->setSpacing(6);
    QMargins groupMargins = functionsLayout->contentsMargins();
    groupMargins.setBottom(6);
    functionsLayout->setContentsMargins(groupMargins);

    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(4);
    m_rowsLayout->setSizeConstraint(QLayout::SetMinAndMaxSize);
    m_scroll->setWidget(m_rows);
    // Let the group box paint the background behind the expression rows.
    m_rows->setAutoFillBackground(false);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_rows->installEventFilter(this);
    m_dropIndicator->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropIndicator->hide();
    m_dragScrollTimer.setInterval(30);
    connect(&m_dragScrollTimer, &QTimer::timeout, this, [this]() {
        auto* bar = m_scroll->verticalScrollBar();
        bar->setValue(bar->value() + m_dragScrollStep);
        updateExpressionDrag();
    });
    functionsLayout->addWidget(m_scroll, 0, 0);
    auto* messageArea = new QWidget(m_functions);
    auto* messageLayout = new QHBoxLayout(messageArea);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLayout->addWidget(m_errorMessage, 1);
    messageLayout->addWidget(m_intersectionMessage, 1);
    m_intersectionMessage->setObjectName(QStringLiteral("plotIntersectionMessage"));
    m_intersectionMessage->setTextFormat(Qt::PlainText);
    m_intersectionMessage->setAlignment(Qt::AlignTrailing | Qt::AlignTop);
    m_intersectionMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_intersectionMessage->hide();
    m_errorMessage->setObjectName(QStringLiteral("plotExpressionError"));
    m_errorMessage->setTextFormat(Qt::PlainText);
    m_errorMessage->hide();
    m_errorMessage->setAlignment(Qt::AlignLeading | Qt::AlignTop);
    m_errorMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    // Keep the graph in place as messages appear and clear.
    messageArea->setFixedHeight(m_errorMessage->fontMetrics().lineSpacing());
    functionsLayout->addWidget(messageArea, 1, 0);
    m_expressionToolTip->watch(m_errorMessage);
    m_expressionToolTip->watch(m_intersectionMessage);

    m_functions->setAccessibleName(tr("Expressions"));
    retranslateToolbar();
    m_equalAxes->setCheckable(true);
    m_equalAxes->setChecked(true);
    m_canvas->setEqualAxes(true);
    m_trace->setCheckable(true);
    m_trace->setEnabled(false);
    m_intersectionButton->setCheckable(true);
    connect(m_fitCurves, &QPushButton::clicked, this, &PlotsWidget::startFit);
    connect(qApp, &QApplication::focusChanged, this,
            [this](QWidget*, QWidget* focus) { selectCurve(focus); });
    connect(m_canvas, &PlotCanvas::colorsChanged, this, [this]() {
        for (Row& row : m_expressions)
            configureRow(row);
        syncTrace();
    });
    connect(m_reset, &QPushButton::clicked, this, [this]() {
        invalidateFit();
        m_canvas->resetView();
    });
    connect(m_equalAxes, &QPushButton::toggled, this, [this](bool enabled) {
        if (m_fit || m_viewFitted)
            invalidateFit();
        m_canvas->setEqualAxes(enabled);
    });
    connect(m_toolbar->button(PlotToolbar::AngleUnit), &QPushButton::clicked, this, &PlotsWidget::showAngleUnitDialog);
    connect(m_axisRange, &QPushButton::clicked, this, &PlotsWidget::showAxesDialog);
    connect(m_trace, &QPushButton::toggled, this, [this](bool enabled) {
        m_canvas->setTracing(enabled);
        if (!enabled)
            clearTraceSelection();
        syncTrace();
    });
    connect(m_canvas, &PlotCanvas::traceMoved, this, [this](const QPointF& point) { tracePointer(point, false); });
    connect(m_canvas, &PlotCanvas::traceClicked, this, [this](const QPointF& point) { tracePointer(point, true); });
    connect(m_canvas, &PlotCanvas::traceLeft, this, [this]() {
        if (m_tracedStyle < 0)
            m_canvas->setTracePoint({});
    });
    connect(m_canvas, &PlotCanvas::traceStep, this, &PlotsWidget::stepTrace);
    connect(m_canvas, &PlotCanvas::traceExited, this, [this]() {
        if (m_intersectionButton->isChecked() && m_tracePosition)
            clearTraceSelection();
        else
            m_trace->setChecked(false);
    });
    connect(m_canvas, &PlotCanvas::intersectionSelected, this, &PlotsWidget::clearTraceSelection);
    connect(m_intersectionButton, &QPushButton::toggled, this, &PlotsWidget::setIntersectionMode);
    m_intersectionTimer.setSingleShot(true);
    connect(&m_intersectionTimer, &QTimer::timeout, this, &PlotsWidget::advanceIntersections);
    connect(m_canvas, &PlotCanvas::viewChanged, this, [this]() {
        m_equalAxes->setEnabled(m_canvas->scales().canHaveEqualAxes());
        // Curves lie in the transformed coordinates of their scales.
        const bool scalesChanged = m_canvas->scales() != m_samplingScales;
        const bool boundsChanged = !(m_canvas->view() == m_samplingView);
        if (!m_applyingFit && (m_fit || m_viewFitted) && (scalesChanged || boundsChanged))
            invalidateFit();
        if (scalesChanged) {
            clearCurves();
            updateErrorMessage();
        }
        // Most samples of a new view are cached, so curves can follow a drag.
        // The Y range decides where the curves need more samples.
        if (scalesChanged || boundsChanged)
            scheduleSampling(0);
        emit viewChanged();
    });
    connect(m_canvas, &PlotCanvas::graphSizeChanged, this, [this]() {
        if (graphSize() != m_samplingSize)
            scheduleSampling();
    });
    m_fitTimer.setSingleShot(true);
    connect(&m_fitTimer, &QTimer::timeout, this, &PlotsWidget::fitNextBatch);
    m_samplingTimer.setSingleShot(true);
    connect(&m_samplingTimer, &QTimer::timeout, this, &PlotsWidget::sampleNextBatch);
    addExpression(false);
    setTabOrder(m_fitCurves, m_reset);
    setTabOrder(m_reset, m_equalAxes);
    setTabOrder(m_equalAxes, m_trace);
    setTabOrder(m_trace, m_intersectionButton);
    setTabOrder(m_intersectionButton, m_toolbar->button(PlotToolbar::AngleUnit));
    setTabOrder(m_toolbar->button(PlotToolbar::AngleUnit), m_axisRange);
}

PlotsWidget::~PlotsWidget()
{
    // Destroying the focused child can emit focusChanged after our rows are gone.
    QObject::disconnect(qApp, &QApplication::focusChanged, this, nullptr);
}

bool PlotsWidget::samplingDeferred() const
{
    return !isVisible() && qobject_cast<QStackedWidget*>(parentWidget());
}

int PlotsWidget::focusedExpression() const
{
    for (int i = 0; i < m_expressions.size(); ++i) {
        if (m_expressions.at(i).expression == m_lastExpression)
            return i;
    }
    return 0;
}

QLineEdit* PlotsWidget::currentExpression() const
{
    return m_expressions.isEmpty() ? nullptr : m_expressions.at(focusedExpression()).expression;
}

void PlotsWidget::showAngleUnitDialog()
{
    if (!m_evaluationState)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Plot Angle Unit"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* label = new QLabel(tr("Angle unit for all expressions in this plot:"), &dialog);
    auto* units = new QComboBox(&dialog);
    label->setBuddy(units);
    units->addItem(tr("Radian"), int(AngleMode::Radian));
    units->addItem(tr("Degree"), int(AngleMode::Degree));
    units->addItem(tr("Gradian"), int(AngleMode::Gradian));
    units->addItem(tr("Turn"), int(AngleMode::Turn));
    units->addItem(tr("Revolution"), int(AngleMode::Revolution));
    units->setCurrentIndex(units->findData(int(m_evaluationState->context.angle)));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(label);
    layout->addWidget(units);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        const char unit = char(units->currentData().toInt());
        if (unit != m_evaluationState->context.angle) {
            setEvaluator(m_sourceEvaluator, unit);
            emit angleUnitChanged(unit);
        }
    }
}

QJsonArray PlotsWidget::expressions() const
{
    QJsonArray result;
    for (const Row& row : m_expressions) {
        QJsonObject object{
            {QStringLiteral("expression"), row.expression->text()},
            {QStringLiteral("visible"), row.visible->isChecked()}
        };
        if (row.color.isValid())
            object.insert(QStringLiteral("color"), row.color.name(QColor::HexRgb));
        if (row.fillOpacity != PlotCanvas::defaultFillOpacity)
            object.insert(QStringLiteral("fillOpacity"), row.fillOpacity);
        if (row.lineWidth != PlotCanvas::defaultLineWidth)
            object.insert(QStringLiteral("lineWidth"), row.lineWidth);
        if (row.directionArrows)
            object.insert(QStringLiteral("directionArrows"), true);
        if (row.startPoint)
            object.insert(QStringLiteral("startPoint"), true);
        if (row.endPoint)
            object.insert(QStringLiteral("endPoint"), true);
        if (m_evaluator ? parseRow(row).polarRegion()
                        : (row.restoredPolarRegion && row.expression->text() == row.restoredText))
            object.insert(QStringLiteral("polarRegion"), true);
        result.append(object);
    }
    return result;
}

QJsonObject PlotsWidget::viewState() const
{
    QJsonObject view = m_canvas->viewState();
    const QString& grid = gridName(m_canvas->grid());
    if (!grid.isEmpty())
        view.insert(QStringLiteral("grid"), grid);
    const QJsonObject polarGrid = m_canvas->polarGridSettings().toJson();
    if (!polarGrid.isEmpty())
        view.insert(QStringLiteral("polarGrid"), polarGrid);
    if (!m_equalAxes->isChecked())
        view.insert(QStringLiteral("equalAxes"), false);
    if (m_intersectionButton->isChecked())
        view.insert(QStringLiteral("intersections"), true);
    return view;
}

void PlotsWidget::restoreState(const QJsonArray& expressions, const QJsonObject& view, int focusedExpression)
{
    // A save of the rows restored so far would lose the others.
    const QScopedValueRollback restoring(m_restoring, true);
    m_trace->setChecked(false);
    m_intersectionButton->setChecked(false);
    cancelExpressionDrag();
    invalidateFit();
    const QSignalBlocker noSaveDuringRestore(m_canvas);
    const bool equalAxes = view.value(QStringLiteral("equalAxes")).toBool(true);
    m_canvas->restoreViewState(view, equalAxes);
    m_toolbar->updatePosition();
    {
        const QSignalBlocker noToggle(m_equalAxes);
        m_equalAxes->setChecked(equalAxes);
        m_equalAxes->setEnabled(m_canvas->scales().canHaveEqualAxes());
    }
    m_canvas->setGrid(gridNamed(view.value(QStringLiteral("grid")).toString()));
    m_canvas->setPolarGridSettings(
        PlotPolarGridSettings::fromJson(view.value(QStringLiteral("polarGrid")).toObject()));
    QList<Row> previousRows;
    previousRows.swap(m_expressions);
    for (const Row& row : previousRows)
        delete row.widget;
    m_nextStyle = 0;
    m_selectedStyle = -1;
    for (const QJsonValue& value : expressions) {
        const QJsonObject row = value.toObject();
        const QString text = row.value(QStringLiteral("expression")).toString();
        addExpression(false, text, row.value(QStringLiteral("visible")).toBool(true));
        m_expressions.last().restoredText = text;
        m_expressions.last().restoredPolarRegion = row.value(QStringLiteral("polarRegion")).toBool();
        const QColor color(row.value(QStringLiteral("color")).toString());
        const double fillOpacity = row.value(QStringLiteral("fillOpacity")).toDouble(PlotCanvas::defaultFillOpacity);
        const double lineWidth = row.value(QStringLiteral("lineWidth")).toDouble(PlotCanvas::defaultLineWidth);
        setRowAppearance(m_expressions.last().widget, color,
                         std::isfinite(fillOpacity) ? qBound(0.0, fillOpacity, 1.0) : PlotCanvas::defaultFillOpacity,
                         std::isfinite(lineWidth) ? qBound(0.5, lineWidth, 12.0) : PlotCanvas::defaultLineWidth);
        setRowCurveOptions(m_expressions.last().widget, row.value(QStringLiteral("directionArrows")).toBool(),
                           row.value(QStringLiteral("startPoint")).toBool(),
                           row.value(QStringLiteral("endPoint")).toBool());
    }
    if (m_expressions.isEmpty())
        addExpression(false);
    m_lastExpression = m_expressions.at(qBound(0, focusedExpression, m_expressions.size() - 1)).expression;
    updateCurves();
    updateErrorMessage();
    scheduleSampling();
    m_intersectionButton->setChecked(view.value(QStringLiteral("intersections")).toBool(false));
}

void PlotsWidget::setEvaluator(Evaluator* evaluator, char angleUnit)
{
    const bool sessionChanged = m_sourceEvaluator != evaluator || (m_evaluator && !evaluator);
    m_sourceEvaluator = evaluator;
    setEnabled(evaluator != nullptr);

    const Settings& settings = *Settings::instance();
    EvaluationContext context = EvaluationContext::fromSettings(settings);
    context.angle = angleUnit;
    const bool radixChanged = m_evaluationState && m_evaluationState->radix != settings.radixCharacter();
    if (evaluator) {
        m_canvas->setAngleUnit(angleUnit);
        const bool settingsChanged = !m_evaluationState || !m_evaluationState->matchesSettings(context, settings);
        if (!m_evaluationState)
            m_evaluationState = std::make_unique<EvaluationState>();
        const bool symbolsChanged = m_evaluationState->updateSymbols(*evaluator);
        if (!settingsChanged && !symbolsChanged) {
            if (m_traceDisplayed)
                syncTrace();
            resumeSampling();
            return;
        }
    }

    if (sessionChanged) {
        invalidateIntersections();
        m_trace->setChecked(false);
        for (Row& row : m_expressions) {
            row.traceRevision = 0;
            row.samples.clear();
            row.dashedSamples.clear();
            row.areas.clear();
            row.polygons.clear();
            row.start.reset();
            row.end.reset();
            row.componentStarts.clear();
            row.componentEnds.clear();
            row.isolatedPoints.clear();
            row.error.clear();
            row.note.clear();
            row.domainHint.clear();
            row.expression->setAccessibleDescription({});
            row.expression->setToolTip({});
        }
        updateCurves();
        updateErrorMessage();
    }
    if (!evaluator) {
        m_evaluator.reset();
        m_evaluationState.reset();
        invalidateFit();
        scheduleSampling();
        return;
    }

    if (!m_evaluator)
        m_evaluator = std::make_unique<Evaluator>(allowedPlotFunctions());
    invalidateTrace();
    invalidateIntersections();
    for (Row& row : m_expressions) {
        row.traceRevision = 0;
        row.fitEligible.reset();
    }
    syncTrace();
    invalidateFit();
    clearSampleCaches();
    m_evaluator->symbolContext() = m_evaluationState->symbols;
    m_globalY = m_evaluator->hasVariable(yName()) ? std::optional<Variable>(m_evaluator->getVariable(yName()))
                                                  : std::nullopt;
    m_evaluationState->context = context;
    m_evaluationState->numberFormat = settings.numberFormatStyle;
    m_evaluationState->radix = settings.radixCharacter();
    const quint32 pass = m_samplingPass;
    if (radixChanged)
        m_canvas->refreshGraphLayout();
    if (pass == m_samplingPass)
        scheduleSampling();
}

void PlotsWidget::resumeSampling()
{
    if (m_evaluator && !m_samplingTimer.isActive() && samplingPending()
        && !samplingDeferred()) {
        m_samplingTimer.start(0);
    }
    if (m_restartIntersections)
        startIntersections();
    if (m_intersectionSearch && !m_intersectionTimer.isActive() && !samplingDeferred())
        m_intersectionTimer.start(0);
}

void PlotsWidget::addExpression(bool focus, const QString& text, bool enabled, int index)
{
    if (index < 0)
        index = m_expressions.size();
    const bool appending = index == m_expressions.size();
    const bool restartSampling = !appending && m_evaluator && samplingPending();

    auto* widget = new QWidget(m_rows);
    auto* layout = new QGridLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto* handle = new PlotMoveHandle(widget);
    handle->setObjectName(QStringLiteral("plotMoveExpression"));
    handle->installEventFilter(this);
    auto* visible = new QCheckBox(widget);
    visible->setObjectName(QStringLiteral("plotCurveVisible"));
    visible->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    visible->setChecked(enabled);
    auto* swatch = new PlotColorButton(widget);
    swatch->setObjectName(QStringLiteral("plotCurveColor"));
    swatch->setAutoRaise(true);
    swatch->setPopupMode(QToolButton::InstantPopup);
    swatch->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    auto* menu = new QMenu(swatch);
    menu->setObjectName(QStringLiteral("plotCurveColorMenu"));
    auto* chooseColor = menu->addAction(QString());
    chooseColor->setObjectName(QStringLiteral("plotChooseColor"));
    auto* opacityMenu = menu->addMenu(QString());
    opacityMenu->setObjectName(QStringLiteral("plotFillOpacityMenu"));
    auto* opacities = new QActionGroup(opacityMenu);
    for (int percent : fillOpacities) {
        auto* action = opacityMenu->addAction(QString());
        action->setCheckable(true);
        action->setData(percent);
        opacities->addAction(action);
    }
    auto* widthMenu = menu->addMenu(QString());
    widthMenu->setObjectName(QStringLiteral("plotLineWidthMenu"));
    auto* widths = new QActionGroup(widthMenu);
    for (int width : lineWidths) {
        auto* action = widthMenu->addAction(QString());
        action->setCheckable(true);
        action->setData(width);
        widths->addAction(action);
    }
    // Only parametric and polar curves show these.
    auto* curveSeparator = menu->addSeparator();
    curveSeparator->setObjectName(QStringLiteral("plotCurveOptionsSeparator"));
    auto* arrows = menu->addAction(QString());
    arrows->setObjectName(QStringLiteral("plotDirectionArrows"));
    auto* startPoint = menu->addAction(QString());
    startPoint->setObjectName(QStringLiteral("plotStartPoint"));
    auto* endPoint = menu->addAction(QString());
    endPoint->setObjectName(QStringLiteral("plotEndPoint"));
    for (QAction* action : {arrows, startPoint, endPoint})
        action->setCheckable(true);
    menu->addSeparator();
    auto* resetAppearance = menu->addAction(QString());
    resetAppearance->setObjectName(QStringLiteral("plotResetAppearance"));
    auto* traceAction = menu->addAction(QString());
    traceAction->setObjectName(QStringLiteral("plotTraceExpression"));
    connect(traceAction, &QAction::triggered, this, [this, widget]() { traceRow(widget); });
    swatch->setMenu(menu);
    auto* expression = new PlotExpressionEdit(widget);
    expression->setObjectName(QStringLiteral("plotExpression"));
    expression->setText(text);
    expression->setCurveContext([this](const QString& source, int position) {
        using Curve = PlotExpressionEdit::Curve;
        if (m_evaluator && PlotEquation::parse(source, *m_evaluator).polarRegion())
            return Curve::PolarRegion;
        return isParametric(source, position) ? Curve::Parametric
            : isPolar(source, position)       ? Curve::Polar
                                              : Curve::None;
    });
    auto* remove = new PlotRowButton(widget);
    remove->setObjectName(QStringLiteral("plotRemoveExpression"));
    remove->setAutoRaise(true);
    remove->setText(QStringLiteral("×"));
    layout->addWidget(handle, 0, 0);
    layout->addWidget(visible, 0, 1);
    layout->addWidget(swatch, 0, 2);
    layout->addWidget(expression, 0, 3);
    layout->addWidget(remove, 0, 4);
    layout->setColumnStretch(3, 1);

    for (QWidget* control : {static_cast<QWidget*>(visible), static_cast<QWidget*>(swatch),
                             static_cast<QWidget*>(expression), static_cast<QWidget*>(remove)})
        control->installEventFilter(this);
    for (QWidget* control : {static_cast<QWidget*>(handle), static_cast<QWidget*>(visible),
                             static_cast<QWidget*>(swatch), static_cast<QWidget*>(expression),
                             static_cast<QWidget*>(remove)})
        m_expressionToolTip->watch(control);

    m_rowsLayout->insertWidget(index, widget);
    m_expressions.insert(index, {widget, handle, visible, swatch, expression, remove, {}, m_nextStyle++, {}});
    invalidateFit();
    setRowTabOrder(index);
    if (appending)
        setTabOrder(remove, m_fitCurves);
    m_expressions.first().handle->setEnabled(m_expressions.size() > 1);
    configureRow(m_expressions[index]);
    // Inserting before an existing row can shift the indices in the current sampling pass.
    if (restartSampling)
        scheduleSampling(0);
    fitExpressionList();
    emit expressionRowAdded();

    connect(expression, &QLineEdit::returnPressed, this, [this, expression]() {
        const auto row = std::find_if(m_expressions.cbegin(), m_expressions.cend(),
                                      [expression](const Row& row) { return row.expression == expression; });
        if (row != m_expressions.cend())
            addExpression(true, {}, true, int(row - m_expressions.cbegin()) + 1);
    });
    connect(expression, &QLineEdit::selectionChanged, this, &PlotsWidget::editStateChanged);
    connect(expression, &QLineEdit::textChanged, this, &PlotsWidget::editStateChanged);
    connect(expression, &QLineEdit::textChanged, this, [this, widget]() {
        for (Row& row : m_expressions) {
            if (row.widget == widget) {
                invalidateTrace(&row);
                invalidateIntersections(row.style);
                row.traceRevision = 0;
                row.traceParameters.clear();
                row.samples.clear();
                row.dashedSamples.clear();
                row.areas.clear();
                row.polygons.clear();
                row.start.reset();
                row.end.reset();
                row.componentStarts.clear();
                row.componentEnds.clear();
                row.isolatedPoints.clear();
                row.cache.clear();
                row.pointCache.clear();
                row.parametricCache.clear();
                row.restriction.reset();
                row.restrictedEquation.reset();
                row.fitEligible.reset();
                setRowDomainHint(row, {});
                break;
            }
        }
        updateCurves();
        invalidateFit();
        scheduleSampling();
        emit expressionsChanged();
    });
    connect(visible, &QCheckBox::toggled, this, [this, widget]() {
        if (const Row* row = rowFor(widget))
            invalidateIntersections(row->style);
        updateCurves();
        invalidateFit();
        scheduleSampling();
        emit expressionsChanged();
    });
    connect(remove, &QToolButton::clicked, this, [this, widget]() { removeExpression(widget); });
    connect(menu, &QMenu::aboutToShow, this,
            [this, widget, resetAppearance, traceAction, opacityMenu, opacities, widths, curveSeparator, arrows, startPoint,
             endPoint]() {
        const Row* row = rowFor(widget);
        if (!row)
            return;
        traceAction->setVisible(m_trace->isChecked() && canTrace(*row));
        resetAppearance->setEnabled(row->color.isValid() || row->fillOpacity != PlotCanvas::defaultFillOpacity
                                    || row->lineWidth != PlotCanvas::defaultLineWidth || row->directionArrows
                                    || row->startPoint || row->endPoint);
        for (QAction* action : opacities->actions())
            action->setChecked(action->data().toInt() == qRound(row->fillOpacity * 100));
        for (QAction* action : widths->actions())
            action->setChecked(action->data().toDouble() == row->lineWidth);
        // A curve fills no region, and only a curve has a direction and ends.
        const bool curve = m_evaluator && parseRow(*row).curve();
        opacityMenu->menuAction()->setVisible(!curve);
        for (QAction* action : {curveSeparator, arrows, startPoint, endPoint})
            action->setVisible(curve);
        arrows->setChecked(row->directionArrows);
        startPoint->setChecked(row->startPoint);
        endPoint->setChecked(row->endPoint);
    });
    connect(arrows, &QAction::toggled, this, [this, widget](bool checked) {
        if (const Row* row = rowFor(widget))
            setRowCurveOptions(widget, checked, row->startPoint, row->endPoint);
    });
    connect(startPoint, &QAction::toggled, this, [this, widget](bool checked) {
        if (const Row* row = rowFor(widget))
            setRowCurveOptions(widget, row->directionArrows, checked, row->endPoint);
    });
    connect(endPoint, &QAction::toggled, this, [this, widget](bool checked) {
        if (const Row* row = rowFor(widget))
            setRowCurveOptions(widget, row->directionArrows, row->startPoint, checked);
    });
    connect(chooseColor, &QAction::triggered, this, [this, widget]() { this->chooseColor(widget); });
    connect(resetAppearance, &QAction::triggered, this, [this, widget]() {
        setRowAppearance(widget, {}, PlotCanvas::defaultFillOpacity, PlotCanvas::defaultLineWidth);
        setRowCurveOptions(widget, false, false, false);
    });
    connect(opacities, &QActionGroup::triggered, this, [this, widget](QAction* action) {
        if (const Row* row = rowFor(widget))
            setRowAppearance(widget, row->color, action->data().toInt() / 100.0, row->lineWidth);
    });
    connect(widths, &QActionGroup::triggered, this, [this, widget](QAction* action) {
        if (const Row* row = rowFor(widget))
            setRowAppearance(widget, row->color, row->fillOpacity, action->data().toDouble());
    });
    if (focus) {
        m_lastExpression = expression;
        emit expressionsChanged();
        expression->setFocus();
        if (m_expressions.size() > visibleFunctionRows) {
            QTimer::singleShot(0, widget, [this, widget]() {
                m_rowsLayout->activate();
                m_scroll->ensureWidgetVisible(widget, 0, 0);
            });
        }
    }
}

void PlotsWidget::removeExpression(QWidget* widget)
{
    cancelExpressionDrag();
    const auto row = std::find_if(m_expressions.begin(), m_expressions.end(),
                                  [widget](const Row& row) { return row.widget == widget; });
    if (row->style == m_tracedStyle)
        clearTraceSelection();
    invalidateIntersections(row->style);
    m_expressions.erase(row);
    invalidateFit();
    m_rowsLayout->removeWidget(widget);
    widget->hide();
    widget->deleteLater();
    if (m_expressions.isEmpty())
        addExpression(true);
    else {
        m_expressions.first().handle->setEnabled(m_expressions.size() > 1);
        m_expressions.first().expression->setFocus();
    }
    fitExpressionList();
    updateCurves();
    updateErrorMessage();
    scheduleSampling();
    emit expressionsChanged();
}

void PlotsWidget::moveExpression(int from, int to)
{
    if (from < 0 || from == to || to < 0 || to >= m_expressions.size())
        return;

    // Move the existing row so it keeps its controls, appearance and samples.
    m_expressions.move(from, to);
    invalidateFit();
    m_rowsLayout->insertItem(to, m_rowsLayout->takeAt(from));
    setRowTabOrder(to);
    m_rowsLayout->activate();
    m_scroll->ensureWidgetVisible(m_expressions.at(to).widget, 0, 0);
    updateCurves();
    updateErrorMessage();
    // A pass in progress uses row indices. Restart it with the same caches.
    if (samplingPending())
        scheduleSampling(0);
    emit expressionsChanged();
}

void PlotsWidget::setRowTabOrder(int index)
{
    const Row& row = m_expressions.at(index);
    QWidget* previous = index == 0 ? static_cast<QWidget*>(m_canvas) : m_expressions.at(index - 1).remove;
    setTabOrder(previous, row.handle);
    setTabOrder(row.handle, row.visible);
    setTabOrder(row.visible, row.swatch);
    setTabOrder(row.swatch, row.expression);
    setTabOrder(row.expression, row.remove);
}

bool PlotsWidget::filterMoveHandleEvent(QToolButton* handle, QEvent* event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton && handle->isEnabled()) {
            m_pressedHandle = handle;
            m_dragStart = mouse->globalPosition().toPoint();
        }
        break;
    }
    case QEvent::MouseMove: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (m_pressedHandle != handle || !mouse->buttons().testFlag(Qt::LeftButton))
            break;
        m_dragPosition = mouse->globalPosition().toPoint();
        if (!m_draggingExpression) {
            if (qAbs(m_dragPosition.y() - m_dragStart.y()) < QApplication::startDragDistance())
                break;
            m_draggingExpression = true;
            handle->setCursor(Qt::ClosedHandCursor);
        }
        updateExpressionDrag();
        return true;
    }
    case QEvent::MouseButtonRelease: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton || m_pressedHandle != handle)
            break;
        if (!m_draggingExpression) {
            m_pressedHandle.clear();
            break;
        }
        const int from = m_rowsLayout->indexOf(handle->parentWidget());
        const int to = expressionDropIndex(from, mouse->globalPosition().toPoint());
        cancelExpressionDrag();
        moveExpression(from, to);
        return true;
    }
    case QEvent::KeyPress: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (m_pressedHandle == handle && key->key() == Qt::Key_Escape) {
            cancelExpressionDrag();
            return true;
        }
        // Plain arrows move the focus between rows, so Alt moves the row.
        if (!m_pressedHandle && handle->isEnabled()
            && (key->modifiers() & ~Qt::KeypadModifier) == Qt::AltModifier
            && (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)) {
            const int from = m_rowsLayout->indexOf(handle->parentWidget());
            moveExpression(from, from + (key->key() == Qt::Key_Up ? -1 : 1));
            return true;
        }
        break;
    }
    case QEvent::FocusOut:
    case QEvent::Hide:
    case QEvent::UngrabMouse:
    case QEvent::EnabledChange:
        if (m_pressedHandle == handle)
            cancelExpressionDrag();
        break;
    default:
        break;
    }
    return false;
}

int PlotsWidget::expressionDropIndex(int from, const QPoint& globalPosition) const
{
    QWidget* viewport = m_scroll->viewport();
    if (from < 0 || !viewport->rect().contains(viewport->mapFromGlobal(globalPosition)))
        return -1;

    const int y = m_rows->mapFromGlobal(globalPosition).y();
    int to = 0;
    for (int i = 0; i < m_expressions.size(); ++i) {
        if (i == from)
            continue;
        if (y < m_expressions.at(i).widget->geometry().center().y())
            break;
        ++to;
    }
    return to;
}

void PlotsWidget::updateExpressionDrag()
{
    const int from = m_pressedHandle ? m_rowsLayout->indexOf(m_pressedHandle->parentWidget()) : -1;
    const int to = expressionDropIndex(from, m_dragPosition);
    if (to < 0) {
        m_dropIndicator->hide();
        m_dragScrollTimer.stop();
        return;
    }

    if (from == to) {
        m_dropIndicator->hide();
    } else {
        const QRect target = m_expressions.at(to).widget->geometry();
        const int halfGap = m_rowsLayout->spacing() / 2;
        const int line = to < from ? target.top() - halfGap : target.bottom() + 1 + halfGap;
        constexpr int thickness = 2;
        const int top = qBound(0, line - thickness / 2, m_rows->height() - thickness);
        m_dropIndicator->setGeometry(0, top, m_rows->width(), thickness);
        m_dropIndicator->raise();
        m_dropIndicator->show();
    }

    // Keep scrolling while the pointer stays near an edge of the viewport.
    auto* bar = m_scroll->verticalScrollBar();
    QWidget* viewport = m_scroll->viewport();
    const int y = viewport->mapFromGlobal(m_dragPosition).y();
    const int margin = qMin(16, viewport->height() / 2);
    m_dragScrollStep = 0;
    if (y < margin && bar->value() > bar->minimum())
        m_dragScrollStep = -6;
    else if (y >= viewport->height() - margin && bar->value() < bar->maximum())
        m_dragScrollStep = 6;
    if (m_dragScrollStep == 0)
        m_dragScrollTimer.stop();
    else if (!m_dragScrollTimer.isActive())
        m_dragScrollTimer.start();
}

void PlotsWidget::cancelExpressionDrag()
{
    if (m_pressedHandle) {
        m_pressedHandle->setDown(false);
        m_pressedHandle->setCursor(Qt::OpenHandCursor);
        m_pressedHandle.clear();
    }
    m_draggingExpression = false;
    m_dragScrollTimer.stop();
    m_dropIndicator->hide();
}

PlotsWidget::Row* PlotsWidget::rowFor(const QWidget* widget)
{
    const auto row = std::find_if(m_expressions.begin(), m_expressions.end(),
                                  [widget](const Row& row) { return row.widget == widget; });
    return row == m_expressions.end() ? nullptr : &*row;
}

void PlotsWidget::chooseColor(QWidget* widget)
{
    const Row* row = rowFor(widget);
    if (!row)
        return;
    const QColor current = row->color.isValid() ? row->color
                                                : PlotCanvas::curvePen(row->style, m_canvas->palette()).color();
    const QColor chosen = QColorDialog::getColor(current, this,
                                                 tr("Select color for expression %1").arg(row->style + 1));
    // The row can go while the dialog is open.
    row = rowFor(widget);
    if (chosen.isValid() && row)
        setRowAppearance(widget, chosen, row->fillOpacity, row->lineWidth);
}

void PlotsWidget::setRowAppearance(QWidget* widget, const QColor& color, double fillOpacity, double lineWidth)
{
    Row* row = rowFor(widget);
    if (!row || (row->color == color && row->fillOpacity == fillOpacity && row->lineWidth == lineWidth))
        return;
    row->color = color.isValid() ? color : QColor();
    row->fillOpacity = fillOpacity;
    row->lineWidth = lineWidth;
    configureRow(*row);
    updateCurves();
    if (!m_restoring)
        emit expressionsChanged();
}

void PlotsWidget::setRowCurveOptions(QWidget* widget, bool directionArrows, bool startPoint, bool endPoint)
{
    Row* row = rowFor(widget);
    if (!row || (row->directionArrows == directionArrows && row->startPoint == startPoint && row->endPoint == endPoint))
        return;
    row->directionArrows = directionArrows;
    row->startPoint = startPoint;
    row->endPoint = endPoint;
    updateCurves();
    if (!m_restoring)
        emit expressionsChanged();
}

bool PlotsWidget::isParametric(const QString& text, int position) const
{
    if (!m_evaluator)
        return false;
    if (PlotEquation::parse(text, *m_evaluator).kind == PlotEquation::Kind::Parametric)
        return true;
    if (position < 0)
        return false;
    // While the first coordinate is typed, the pair has no ; yet.
    const Tokens tokens = m_evaluator->scan(text.left(position));
    if (tokens.isEmpty() || tokens.first().text() != QString(MathDsl::GroupStart))
        return false;
    int depth = 0;
    for (const Token& token : tokens) {
        if (token.type() == Token::stxOpenPar)
            ++depth;
        else if (token.type() == Token::stxClosePar && --depth == 0)
            return false;
    }
    return depth > 0;
}

bool PlotsWidget::isPolar(const QString& text, int position) const
{
    // Before position, the text is a polar curve once it has r =.
    const QString source = position < 0 ? text : text.left(position);
    return PlotPolar::startsCurve(source.section(MathDsl::CommentSep, 0, 0));
}

PlotEquation PlotsWidget::parseRow(const Row& row) const
{
    if (row.restrictedEquation)
        return *row.restrictedEquation;
    const QString text = row.expression->text();
    auto equation = PlotEquation::parse(text.trimmed(), *m_evaluator, row.usesLegacyBindings(text));
    if (equation.parametric.restriction)
        row.restrictedEquation = equation;
    return equation;
}

bool PlotsWidget::drawsSomething(const Row& row)
{
    return !row.samples.isEmpty() || !row.dashedSamples.isEmpty() || !row.areas.isEmpty() || !row.polygons.isEmpty();
}

void PlotsWidget::configureRow(Row& row)
{
    const int number = row.style + 1;
    row.handle->setAccessibleName(tr("Move expression %1").arg(number));
    const QString moveTip = tr("Drag to move this expression, or press Up or Down");
    row.handle->setToolTip(moveTip);
    row.handle->setAccessibleDescription(moveTip);
    row.visible->setAccessibleName(tr("Show expression %1").arg(number));
    row.visible->setToolTip(tr("Show or hide this curve"));
    row.swatch->setAccessibleName(tr("Color of expression %1").arg(number));
    row.swatch->setToolTip(tr("Choose the appearance of this curve"));
    row.expression->setAccessibleName(tr("Expression %1").arg(number));
    row.expression->setPlaceholderText(
        tr("Enter an expression in x, an equation or inequality in x and y, or a curve such as (cos(t); sin(t)) "
           "or r = sin(3θ)"));
    row.remove->setAccessibleName(tr("Remove expression %1").arg(number));
    row.remove->setToolTip(tr("Remove expression"));
    if (QMenu* menu = row.swatch->menu()) {
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotChooseColor")))
            action->setText(tr("Color…"));
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotResetAppearance")))
            action->setText(tr("Reset to Defaults"));
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotTraceExpression")))
            action->setText(tr("Trace Curve"));
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotDirectionArrows")))
            action->setText(tr("Show Direction Arrows"));
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotStartPoint")))
            action->setText(tr("Show Start Point"));
        if (auto* action = menu->findChild<QAction*>(QStringLiteral("plotEndPoint")))
            action->setText(tr("Show End Point"));
        if (auto* opacities = menu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"))) {
            opacities->setTitle(tr("Fill Opacity"));
            const QLocale locale;
            for (QAction* action : opacities->actions())
                action->setText(tr("%1%", "fill opacity").arg(locale.toString(action->data().toInt())));
        }
        if (auto* widths = menu->findChild<QMenu*>(QStringLiteral("plotLineWidthMenu"))) {
            widths->setTitle(tr("Line Thickness"));
            const QLocale locale;
            for (QAction* action : widths->actions())
                action->setText(tr("%1 px", "line thickness").arg(locale.toString(action->data().toInt())));
        }
    }

    const QSize size(12, 12);
    const qreal scale = devicePixelRatioF();
    QPixmap swatch(size * scale);
    swatch.setDevicePixelRatio(scale);
    swatch.fill(Qt::transparent);
    QPainter painter(&swatch);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(row.color.isValid() ? row.color : PlotCanvas::curvePen(row.style, m_canvas->palette()).color());
    painter.drawEllipse(QPointF(size.width() / 2.0, size.height() / 2.0), 6, 6);
    painter.end();
    row.swatch->setIcon(QIcon(swatch));
    row.swatch->setIconSize(size);
}

void PlotsWidget::fitExpressionList()
{
    const int count = qMin(visibleFunctionRows, m_expressions.size());
    int height = qMax(0, count - 1) * m_rowsLayout->spacing();
    for (int i = 0; i < count; ++i)
        height += m_expressions.at(i).widget->sizeHint().height();
    m_scroll->setFixedHeight(height);
}

void PlotsWidget::setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_canvas->setToolTipTheme(theme);
    m_toolbar->setToolTipTheme(theme);
    m_expressionToolTip->setTheme(theme);
}

void PlotsWidget::retranslateToolbar()
{
    const std::pair<QPushButton*, QString> labels[] = {
        {m_fitCurves, tr("Fit curves")},
        {m_reset, tr("Reset pan and zoom")},
        {m_equalAxes, tr("Equal axis scaling")},
        {m_trace, tr("Trace")},
        {m_intersectionButton, tr("Intersections")},
        {m_toolbar->button(PlotToolbar::AngleUnit), tr("Angle unit...")},
        {m_axisRange, tr("Axes & grid...")}
    };
    for (const auto& [button, label] : labels) {
        button->setToolTip(label);
        button->setAccessibleName(label);
    }
}

void PlotsWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        m_functions->setAccessibleName(tr("Expressions"));
        retranslateToolbar();
        updateIntersectionMessage();
        updateErrorMessage();
        // Cached evaluator errors are in the previous language.
        clearSampleCaches();
        scheduleSampling();
    }
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange
        || event->type() == QEvent::FontChange) {
        for (Row& row : m_expressions)
            configureRow(row);
        fitExpressionList();
        m_errorMessage->parentWidget()->setFixedHeight(m_errorMessage->fontMetrics().lineSpacing());
    }
}

bool PlotsWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress && focusAdjacentRow(watched, static_cast<QKeyEvent*>(event)))
        return true;
    if (watched == m_rows && event->type() == QEvent::LayoutRequest)
        fitExpressionList();
    if (auto* handle = qobject_cast<QToolButton*>(watched)) {
        if (filterMoveHandleEvent(handle, event))
            return true;
    }
    return QWidget::eventFilter(watched, event);
}

bool PlotsWidget::focusAdjacentRow(QObject* watched, const QKeyEvent* key)
{
    if ((key->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier
        || (key->key() != Qt::Key_Up && key->key() != Qt::Key_Down)) {
        return false;
    }
    // The same control in the row above or below.
    using Control = QWidget* (*)(const Row&);
    static constexpr Control controls[] = {
        [](const Row& row) -> QWidget* { return row.handle; },
        [](const Row& row) -> QWidget* { return row.visible; },
        [](const Row& row) -> QWidget* { return row.swatch; },
        [](const Row& row) -> QWidget* { return row.expression; },
        [](const Row& row) -> QWidget* { return row.remove; },
    };
    for (int i = 0; i < m_expressions.size(); ++i) {
        const Row& row = m_expressions.at(i);
        for (Control control : controls) {
            if (control(row) != watched)
                continue;
            // Arrows choose a suggestion while the completion list is open.
            const auto* completer = row.expression->findChild<QCompleter*>();
            if (watched == row.expression && completer && completer->popup()->isVisible())
                return false;
            // Without a row there, the field keeps its own keys. Buttons
            // ignore them, so that they do not move to another control.
            const bool field = watched == row.expression;
            const int target = i + (key->key() == Qt::Key_Up ? -1 : 1);
            if (target < 0 || target >= m_expressions.size())
                return !field;
            QWidget* next = control(m_expressions.at(target));
            if (!next->isEnabled() || !next->isVisibleTo(this))
                return !field;
            // A field keeps its cursor. Buttons show the keyboard focus frame.
            next->setFocus(field ? Qt::OtherFocusReason : Qt::TabFocusReason);
            m_scroll->ensureWidgetVisible(next, 0, 0);
            return true;
        }
    }
    return false;
}

void PlotsWidget::showAxesDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Axes & Grid"));
    dialog.setPalette(palette());
    auto* layout = new QVBoxLayout(&dialog);
    auto* axesGroup = new QGroupBox(tr("Axes"), &dialog);
    axesGroup->setObjectName(QStringLiteral("plotAxesGroup"));
    auto* axesLayout = new QGridLayout(axesGroup);
    axesLayout->addWidget(new QLabel(tr("Scale"), axesGroup), 0, 1);
    axesLayout->addWidget(new QLabel(tr("Minimum"), axesGroup), 0, 2);
    axesLayout->addWidget(new QLabel(tr("Maximum"), axesGroup), 0, 3);
    axesLayout->addWidget(new QLabel(tr("X axis"), axesGroup), 1, 0);
    axesLayout->addWidget(new QLabel(tr("Y axis"), axesGroup), 2, 0);
    // A wider dialog widens the bounds.
    axesLayout->setColumnStretch(2, 1);
    axesLayout->setColumnStretch(3, 1);
    layout->addWidget(axesGroup);

    const PlotRange current = m_canvas->range();
    const PlotScales currentScales = m_canvas->scales();
    const PlotCanvas::AxesState axesBefore = m_canvas->axesState();
    const Settings::PlotsGrid gridBefore = m_canvas->grid();
    const PlotPolarGridSettings polarGridBefore = m_canvas->polarGridSettings();
    const bool fittedBefore = m_viewFitted;
    const bool fitUncertainBefore = m_fitUncertain;
    const QLocale locale = plotLocale();
    const auto addScale = [&](const QString& name, const QString& objectName, PlotScale scale, int row) {
        auto* field = new QComboBox(axesGroup);
        field->addItem(tr("Linear"), int(PlotScale::Linear));
        field->addItem(tr("Logarithmic"), int(PlotScale::Log10));
        field->setCurrentIndex(field->findData(int(scale)));
        field->setAccessibleName(name);
        field->setObjectName(objectName);
        axesLayout->addWidget(field, row, 1);
        return field;
    };
    const auto addBound = [&](const QString& name, const QString& objectName, int row, int column) {
        auto* field = new PlotBoundSpinBox(locale, axesGroup);
        field->setAccessibleName(name);
        field->setObjectName(objectName);
        field->setMinimumWidth(field->sizeHint().width()
                               + field->fontMetrics().horizontalAdvance(QStringLiteral(".000000")));
        axesLayout->addWidget(field, row, column);
        return field;
    };
    // Fits the bounds of an axis to its scale.
    const auto setBounds = [](PlotBoundSpinBox* low, PlotBoundSpinBox* high, PlotScale scale, double minimum,
                              double maximum) {
        const double step = std::pow(10.0, std::floor(std::log10((maximum - minimum) / 10)));
        for (PlotBoundSpinBox* field : {low, high}) {
            field->setPlotScale(scale);
            field->setSingleStep(step > 0 ? step : std::numeric_limits<double>::denorm_min());
        }
        low->setBoundValue(minimum);
        high->setBoundValue(maximum);
    };
    auto* xScale = addScale(tr("X scale"), QStringLiteral("plotXScale"), currentScales.x, 1);
    auto* yScale = addScale(tr("Y scale"), QStringLiteral("plotYScale"), currentScales.y, 2);
    auto* xMin = addBound(tr("X minimum"), QStringLiteral("plotXMin"), 1, 2);
    auto* xMax = addBound(tr("X maximum"), QStringLiteral("plotXMax"), 1, 3);
    auto* yMin = addBound(tr("Y minimum"), QStringLiteral("plotYMin"), 2, 2);
    auto* yMax = addBound(tr("Y maximum"), QStringLiteral("plotYMax"), 2, 3);
    setBounds(xMin, xMax, currentScales.x, current.xMin, current.xMax);
    setBounds(yMin, yMax, currentScales.y, current.yMin, current.yMax);
    auto* error = new QLabel(&dialog);
    error->setObjectName(QStringLiteral("plotRangeError"));
    error->setWordWrap(true);
    error->hide();
    auto* gridGroup = new QGroupBox(tr("Grid"), &dialog);
    gridGroup->setObjectName(QStringLiteral("plotGridGroup"));
    auto* gridLayout = new QGridLayout(gridGroup);
    auto* grid = new QComboBox(gridGroup);
    grid->setObjectName(QStringLiteral("plotGrid"));
    grid->addItem(tr("None"), int(Settings::PlotsGridNone));
    grid->addItem(tr("Cartesian"), int(Settings::PlotsGridCartesian));
    grid->addItem(tr("Polar"), int(Settings::PlotsGridPolar));
    grid->setCurrentIndex(grid->findData(int(gridBefore)));
    grid->setAccessibleName(tr("Grid"));
    auto* gridLabel = new QLabel(tr("Type"), gridGroup);
    gridLabel->setBuddy(grid);
    gridLayout->addWidget(gridLabel, 0, 0);
    gridLayout->addWidget(grid, 0, 1);
    gridLayout->setColumnStretch(2, 1);
    auto* polarGrid = new PlotPolarGridFields(
        polarGridBefore, m_evaluationState ? m_evaluationState->context.angle : char(AngleMode::Default),
        [this](const QString& text) { return calculate(text); },
        [](QWidget* parent) { return new PlotExpressionEdit(parent); }, gridGroup);
    gridLayout->addWidget(polarGrid, 1, 0, 1, 3);
    layout->addWidget(gridGroup);
    layout->addWidget(error);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                             | QDialogButtonBox::RestoreDefaults, &dialog);
    // A taller dialog leaves the rest of its room below the fields.
    layout->addStretch(1);
    layout->addWidget(buttons);

    const auto scaleOf = [](const QComboBox* field) { return static_cast<PlotScale>(field->currentData().toInt()); };
    struct Axis {
        QComboBox* scaleField;
        PlotBoundSpinBox* low;
        PlotBoundSpinBox* high;
        // The axis as the dialog found it.
        const PlotScale scaleBefore;
        const PlotAxis::Bounds boundsBefore;
        // What the fields ask for, or asked for before bounds that do not
        // suit the scale.
        PlotScale scale;
        PlotAxis::Bounds bounds;
        // Equal scaling can change the bounds shown until someone edits them.
        bool edited = false;

        PlotAxis::Bounds typed() const
        {
            const double invalid = std::numeric_limits<double>::quiet_NaN();
            return {low->boundValue().value_or(invalid), high->boundValue().value_or(invalid)};
        }
    };
    Axis x{xScale, xMin, xMax, currentScales.x, {current.xMin, current.xMax}, currentScales.x,
           {current.xMin, current.xMax}};
    Axis y{yScale, yMin, yMax, currentScales.y, {current.yMin, current.yMax}, currentScales.y,
           {current.yMin, current.yMax}};
    bool showingBounds = false;
    const auto showBounds = [&](const Axis& axis, const PlotAxis::Bounds& bounds) {
        const QScopedValueRollback showing(showingBounds, true);
        setBounds(axis.low, axis.high, axis.scale, bounds.minimum, bounds.maximum);
    };
    const auto updateGridToolTip = [&]() {
        const QString note = gridNote();
        grid->setToolTip(note);
        grid->setAccessibleDescription(note);
    };
    bool axesApplied = false;
    const auto applyAxes = [&]() {
        error->hide();
        axesApplied = true;
        for (Axis* axis : {&x, &y}) {
            if (!axis->edited)
                continue;
            const PlotAxis::Bounds typed = axis->typed();
            if (PlotAxis::checkBounds(axis->scale, typed.minimum, typed.maximum) == PlotAxis::BoundsError::None)
                axis->bounds = typed;
        }
        // Always from the view before, so that the order of the changes does
        // not matter.
        m_canvas->setAxes({x.scale, y.scale}, {x.bounds.minimum, x.bounds.maximum, y.bounds.minimum, y.bounds.maximum},
                          axesBefore);
        const PlotRange shown = m_canvas->range();
        if (const PlotAxis::Bounds bounds{shown.xMin, shown.xMax}; !x.edited && !(x.typed() == bounds))
            showBounds(x, bounds);
        if (const PlotAxis::Bounds bounds{shown.yMin, shown.yMax}; !y.edited && !(y.typed() == bounds))
            showBounds(y, bounds);
        updateGridToolTip();
    };
    const auto setGrids = [&](Settings::PlotsGrid choice, const PlotPolarGridSettings& settings) {
        if (m_canvas->grid() == choice && m_canvas->polarGridSettings() == settings)
            return;
        m_canvas->setGrid(choice);
        m_canvas->setPolarGridSettings(settings);
        updateErrorMessage();
        emit viewChanged();
    };
    // The settings of the polar grid show only with it.
    const auto showPolarGridFields = [&]() {
        const bool polar = grid->currentData().toInt() == int(Settings::PlotsGridPolar);
        if (polarGrid->isVisibleTo(&dialog) == polar)
            return;
        polarGrid->setVisible(polar);
        // The group around it has to know its new size first.
        gridLayout->activate();
        layout->activate();
        dialog.adjustSize();
    };
    const auto applyGrid = [&]() {
        error->hide();
        showPolarGridFields();
        setGrids(static_cast<Settings::PlotsGrid>(grid->currentData().toInt()), polarGrid->settings());
        updateGridToolTip();
    };
    // A new scale keeps the bounds that suit it. Back at the scale of the
    // view, the axis shows the bounds of the view again.
    const auto changeScale = [&](Axis& axis) {
        axis.scale = scaleOf(axis.scaleField);
        if (axis.scale == axis.scaleBefore) {
            axis.edited = false;
            axis.bounds = axis.boundsBefore;
        } else {
            axis.bounds = axis.edited
                ? PlotAxis::boundsFor(axis.scale, axis.low->boundValue().value_or(axis.low->value()),
                                      axis.high->boundValue().value_or(axis.high->value()))
                : PlotAxis::boundsFor(axis.scale, axis.boundsBefore.minimum, axis.boundsBefore.maximum);
        }
        showBounds(axis, axis.bounds);
        applyAxes();
    };
    updateGridToolTip();
    polarGrid->setVisible(gridBefore == Settings::PlotsGridPolar);
    for (Axis* axis : {&x, &y}) {
        connect(axis->scaleField, &QComboBox::currentIndexChanged, &dialog, [&, axis]() { changeScale(*axis); });
        for (PlotBoundSpinBox* field : {axis->low, axis->high}) {
            const auto applyBound = [&, axis]() {
                if (showingBounds)
                    return;
                axis->edited = true;
                applyAxes();
            };
            // The value follows only after typing, and the text alone does
            // not tell of values set otherwise.
            connect(field->lineEdit(), &QLineEdit::textChanged, &dialog, applyBound);
            connect(field, &QDoubleSpinBox::valueChanged, &dialog, applyBound);
        }
    }
    connect(grid, &QComboBox::currentIndexChanged, &dialog, applyGrid);
    connect(polarGrid, &PlotPolarGridFields::settingsEdited, &dialog, applyGrid);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dialog, [&]() {
        const PlotRange defaults = PlotAxis::defaultRange({});
        for (Axis* axis : {&x, &y}) {
            const QSignalBlocker noBoundsFromScale(axis->scaleField);
            axis->scaleField->setCurrentIndex(axis->scaleField->findData(int(PlotScale::Linear)));
            axis->scale = PlotScale::Linear;
            axis->edited = true;
        }
        showBounds(x, {defaults.xMin, defaults.xMax});
        showBounds(y, {defaults.yMin, defaults.yMax});
        {
            const QSignalBlocker noGridYet(grid);
            grid->setCurrentIndex(grid->findData(int(Settings::PlotsGridNone)));
        }
        polarGrid->setSettings({});
        applyAxes();
        applyGrid();
    });

    // Why the bounds of an axis do not suit its scale.
    const auto boundsError = [&](const QString& axis, PlotScale scale, PlotAxis::BoundsError reason) {
        using PlotAxis::BoundsError;
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        switch (reason) {
        case BoundsError::NotIncreasing:
            //: %1 is the name of the axis, X or Y.
            return tr("The %1 maximum must be greater than the minimum.").arg(axis);
        case BoundsError::NotPositive:
            //: %1 is the name of the axis, X or Y.
            return tr("On a logarithmic scale, the %1 bounds must be above 0.").arg(axis);
        case BoundsError::OutOfRange:
            //: %1 is the name of the axis, X or Y.
            return tr("The %1 bounds are outside the supported range of %2 to %3.")
                .arg(axis, locale.toString(limits.lowestCoordinate, 'g', QLocale::FloatingPointShortest),
                     locale.toString(limits.highestCoordinate, 'g', QLocale::FloatingPointShortest));
        case BoundsError::TooWide:
            if (scale == PlotScale::Log10) {
                //: %1 is the name of the axis, X or Y.
                return tr("On a logarithmic scale, the %1 maximum can be at most %2 times the minimum.")
                    .arg(axis, locale.toString(std::pow(10.0, limits.maximumSpan), 'g'));
            }
            //: %1 is the name of the axis, X or Y.
            return tr("The %1 span is too large to plot.").arg(axis);
        case BoundsError::NotFinite:
            //: %1 is the name of the axis, X or Y.
            return tr("Enter finite numbers for the %1 bounds.").arg(axis);
        case BoundsError::TooNarrow:
            if (scale == PlotScale::Linear) {
                //: %1 is the name of the axis, X or Y.
                return tr("The %1 maximum must be at least %2 greater than the minimum.")
                    .arg(axis, locale.toString(limits.minimumSpan, 'g', QLocale::FloatingPointShortest));
            }
            //: %1 is the name of the axis, X or Y.
            return tr("On a logarithmic scale, the %1 maximum must be at least %2 times the minimum.")
                .arg(axis, locale.toString(std::pow(10.0, limits.minimumSpan), 'g', 7));
        case BoundsError::None:
            return QString();
        }
        return QString();
    };
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        const auto checkAxis = [&](const QString& name, const Axis& axis) {
            const PlotAxis::Bounds typed = axis.typed();
            const PlotAxis::BoundsError reason = PlotAxis::checkBounds(axis.scale, typed.minimum, typed.maximum);
            if (reason == PlotAxis::BoundsError::None)
                return true;
            // Leaving a field can change its text, which hides the error.
            (std::isfinite(typed.minimum) && !std::isfinite(typed.maximum) ? axis.high : axis.low)->setFocus();
            error->setText(boundsError(name, axis.scale, reason));
            error->show();
            return false;
        };
        if (!checkAxis(QStringLiteral("X"), x) || !checkAxis(QStringLiteral("Y"), y))
            return;
        // Hidden steps keep the last good ones.
        QString message;
        if (polarGrid->isHidden() || polarGrid->validate(message)) {
            dialog.accept();
        } else {
            error->setText(message);
            error->show();
        }
    });
    xMin->setFocus();
    xMin->selectAll();
    if (dialog.exec() == QDialog::Accepted)
        return;
    if (axesApplied) {
        m_canvas->restoreAxes(axesBefore);
        m_viewFitted = fittedBefore;
        m_fitUncertain = fitUncertainBefore;
        updateErrorMessage();
    }
    setGrids(gridBefore, polarGridBefore);
}

PlotPolarGridFields::Calculation PlotsWidget::calculate(const QString& text) const
{
    if (!m_sourceEvaluator || !m_evaluationState)
        return {};
    // An evaluator of its own, since curves can be halfway through their
    // samples.
    Evaluator evaluator(allowedPlotFunctions());
    evaluator.copyGlobalSymbolContextFrom(*m_sourceEvaluator);
    ScopedEvaluationContext scopedContext(*Settings::instance());
    scopedContext.apply(m_evaluationState->context);
    evaluator.setExpression(evaluator.autoFix(text, Evaluator::ImplicitFunctionArgument::Disabled));
    evaluator.setTimeLimit(QDeadlineTimer(settingTimeLimitMs));
    const Quantity value = evaluator.evalNoAssign();
    if (evaluator.stoppedForTimeLimit())
        return {std::nullopt, tr("The calculation takes too long.")};
    // No text, and definitions such as a = 2, are no numbers.
    if (text.trimmed().isEmpty() || evaluator.isUserVariableAssign() || evaluator.isUserFunctionAssign()
        || evaluator.isUserUnitAssign() || evaluator.isUserDefinitionDelete()) {
        return {Quantity(HMath::nan()), {}};
    }
    const QString error = QTextDocumentFragment::fromHtml(evaluator.error()).toPlainText();
    return error.isEmpty() ? PlotPolarGridFields::Calculation{value, {}}
                           : PlotPolarGridFields::Calculation{std::nullopt, error};
}

void PlotsWidget::updateFitAction()
{
    const bool eligible = std::any_of(m_expressions.cbegin(), m_expressions.cend(), [](const Row& row) {
        return row.visible->isChecked() && row.fitEligible.value_or(false);
    });
    m_fitCurves->setEnabled(m_sourceEvaluator && !m_fit && eligible);
}

void PlotsWidget::invalidateFit()
{
    m_fitTimer.stop();
    m_fit.reset();
    m_viewFitted = false;
    if (std::exchange(m_fitUncertain, false))
        updateErrorMessage();
    updateFitAction();
}

void PlotsWidget::startFit()
{
    if (!m_fitCurves->isEnabled() || m_viewFitted || !m_sourceEvaluator)
        return;
    m_fitRows.clear();
    for (qsizetype i = 0; i < m_expressions.size(); ++i) {
        const Row& row = m_expressions.at(i);
        const QString text = row.expression->text().trimmed();
        if (row.visible->isChecked() && row.fitEligible.value_or(true) && !text.isEmpty()
            && !Evaluator::isCommentOnlyExpression(text)) {
            m_fitRows.append(i);
        }
    }
    m_fit = std::make_unique<PlotFit>(m_canvas->view(), m_canvas->scales(), m_evaluationState->context.angle,
                                      *m_sourceEvaluator, allowedPlotFunctions(), m_fitRows.size());
    m_fitRow = 0;
    m_fitRowStarted = false;
    updateFitAction();
    m_fitTimer.start(0);
}

void PlotsWidget::fitNextBatch()
{
    if (!m_sourceEvaluator || !m_fit) {
        invalidateFit();
        return;
    }

    QElapsedTimer batch;
    batch.start();
    {
        ScopedEvaluationContext scopedContext(*Settings::instance());
        scopedContext.apply(m_evaluationState->context);
        while (m_fitRow < m_fitRows.size() && batch.elapsed() < 5) {
            const Row& row = m_expressions.at(m_fitRows.at(m_fitRow));
            if (!m_fitRowStarted) {
                const QString text = row.expression->text();
                m_fit->startRow(text.trimmed(), row.usesLegacyBindings(text), row.restriction);
                m_fitRowStarted = true;
            }
            const PlotFit::Cache cache{
                [&row](double x) -> std::optional<double> {
                    const auto found = row.cache.constFind(x);
                    if (found != row.cache.constEnd() && !found->invalidExpression)
                        return found->y;
                    return std::nullopt;
                },
                [&row](double x, double y, bool withSizes) -> std::optional<PlotChain::Sample> {
                    const auto found = row.pointCache.constFind({x, y});
                    if (found == row.pointCache.constEnd() || (withSizes && found->sizes.isEmpty()))
                        return std::nullopt;
                    QVector<ImplicitPlotSampler::WideValue> values = found->comparisons;
                    if (values.isEmpty())
                        values.append({found->y, found->exponent});
                    return PlotChain::Sample{std::move(values), found->sizes, found->error, found->invalidExpression};
                },
                [&row](double t) -> std::optional<QPointF> {
                    const auto found = row.parametricCache.constFind(t);
                    if (found != row.parametricCache.constEnd() && !found->value.invalidExpression)
                        return QPointF(found->value.x, found->value.y);
                    return std::nullopt;
                }
            };
            if (!m_fit->step(cache)) {
                ++m_fitRow;
                m_fitRowStarted = false;
            }
        }
    }
    if (m_fitRow < m_fitRows.size()) {
        m_fitTimer.start(1);
        return;
    }

    const std::optional<PlotRange> result = m_fit->fittedView();
    m_fitUncertain = m_fit->uncertain();
    m_fit.reset();
    m_viewFitted = true;
    updateErrorMessage();
    if (result) {
        const QScopedValueRollback applyingFit(m_applyingFit, true);
        m_canvas->navigateTo(*result);
    }
    updateFitAction();
}

QSizeF PlotsWidget::graphSize() const
{
    const QSizeF size = m_canvas->graphRect().size();
    // Before its first layout, sample for a typical graph. A resize samples again.
    return size.width() > 0 && size.height() > 0 ? size : QSizeF(640, 400);
}

void PlotsWidget::scheduleSampling(int delayMs)
{
    m_sampler.takeSamples();
    clearImplicitResults();
    m_restriction.reset();
    m_samplingRow = false;
    m_rowIndex = 0;
    m_roughPhase = true;
    for (Row& row : m_expressions)
        row.roughTimeNs = 0;
    ++m_samplingPass;
    m_samplingView = m_canvas->view();
    m_samplingScales = m_canvas->scales();
    m_samplingSize = graphSize();
    if (m_intersectionButton->isChecked())
        cancelIntersections();
    // Closer than their tests allow, the lines of a curve could stray far
    // from it, as a line across many turns of it, so they go until the
    // curve has lines for this view.
    const QSizeF scale = samplingScale();
    bool dropped = false;
    for (Row& row : m_expressions) {
        if (!row.curveScale.isEmpty()
            && (scale.width() > maxCurveZoom * row.curveScale.width()
                || scale.height() > maxCurveZoom * row.curveScale.height())) {
            row.samples.clear();
            row.traceRevision = 0;
            row.traceParameters.clear();
            row.componentStarts.clear();
            row.componentEnds.clear();
            row.isolatedPoints.clear();
            row.curveScale = {};
            dropped = true;
        }
    }
    if (dropped)
        updateCurves();
    if (m_evaluator && !samplingDeferred())
        m_samplingTimer.start(delayMs);
    else
        m_samplingTimer.stop();
}

void PlotsWidget::clearSampleCaches()
{
    for (Row& row : m_expressions) {
        row.cache.clear();
        row.pointCache.clear();
        row.parametricCache.clear();
        row.restriction.reset();
        row.restrictedEquation.reset();
    }
}

bool PlotsWidget::samplingPending() const
{
    return m_roughPhase || m_rowIndex < m_expressions.size();
}

bool PlotsWidget::beginSampling(Row& row)
{
    // The rough pass only previews curves that show nothing yet. Errors and
    // the other curves wait for the full pass.
    m_parametricRow = false;
    m_polarRow = false;
    m_radialRow = false;
    m_radialParts = false;
    m_radialEndpoint.reset();
    m_radialAttempts = 0;
    const auto skip = [this, &row](const QString& error = QString()) {
        if (!error.isEmpty() && row.fitEligible != false) {
            row.fitEligible = false;
            updateFitAction();
        }
        if (m_roughPhase)
            ++m_rowIndex;
        else
            finishSampling(row, error);
        return false;
    };
    if (m_roughPhase && drawsSomething(row))
        return skip();
    const QString text = row.expression->text().trimmed();
    if (!row.visible->isChecked() || text.isEmpty() || Evaluator::isCommentOnlyExpression(text))
        return skip();

    const PlotEquation equation = parseRow(row);
    m_sampleKind = equation.kind;
    const bool curve = equation.curve();
    const bool polar = equation.kind == PlotEquation::Kind::Polar;
    const bool polarRegion = equation.polarRegion();
    if (!curve)
        setRowDomainHint(row, {});
    switch (equation.error) {
    case PlotEquation::Error::ChainedEquation:
        return skip(tr("Enter = only once and without <, <=, > or >=. Only inequalities form chains."));
    case PlotEquation::Error::MissingSide:
        return skip(equation.chain() ? tr("Enter an expression on both sides of each sign.")
                                     : tr("Enter an expression on both sides of the sign."));
    case PlotEquation::Error::MissingCondition:
        return skip(tr("Enter an equation or inequality on both sides of and, or and xor, after not, "
                       "and in each pair of parentheses."));
    case PlotEquation::Error::NotACondition:
        return skip(tr("Use and, or, xor and not only with equations and inequalities, such as x > 0 and y < 1."));
    case PlotEquation::Error::MissingOperator:
        return skip(tr("Join equations and inequalities with and, or or xor."));
    case PlotEquation::Error::RelationInExpression:
        return skip(tr("Use <, >, = and the other signs only between expressions, not inside a function or a "
                       "calculation."));
    case PlotEquation::Error::UnmatchedParenthesis:
        return skip(tr("Remove the ) that has no matching (."));
    case PlotEquation::Error::MixedCoordinates:
        return skip(tr("Use x and y or r and θ in a plot condition. Prefix a global variable with @."));
    case PlotEquation::Error::None:
        break;
    }
    // The samplers work in transformed coordinates.
    const PlotRange& range = m_samplingView;
    const PlotSampler::Viewport view{range.xMin, range.xMax, range.yMin, range.yMax,
        m_samplingSize.width(), m_samplingSize.height(),
        PlotAxis::sampleResolution(PlotAxis::limits(m_samplingScales.x), range.xMin, range.xMax),
        PlotAxis::sampleResolution(PlotAxis::limits(m_samplingScales.y), range.yMin, range.yMax)};
    m_implicitRow = equation.implicit();
    // An equation alone takes the passes of joined conditions too, so that
    // it fills where it holds all over an area and draws the edges of that
    // area as the region of an inequality would.
    m_logicRow = m_implicitRow && (equation.hasLogic() || (!equation.chain() && !equation.inequality()));
    m_chainRow = m_implicitRow && !m_logicRow && equation.chain();
    // A curve gets its full pass at once. Its grid of its parameter is the
    // same in every view, so a rough grid would only add values to compute.
    if (curve && m_roughPhase)
        return skip();
    const PlotParametric& parametric = equation.parametric;
    if (curve && parametric.error != PlotParametric::Error::None) {
        setRowDomainHint(row, {});
        return skip(parametricError(parametric));
    }
    // The texts that name variables.
    const QStringList parts = curve ? parametric.expressions() + QStringList{parametric.lower, parametric.upper}
                                       + (parametric.restriction ? parametric.restriction->operands : QStringList())
        : m_implicitRow             ? equation.operands
                                    : QStringList{equation.function};
    const auto uses = [this, &parts](const QString& name) {
        return std::any_of(parts.cbegin(), parts.cend(), [&](const QString& part) {
            const Tokens tokens = m_evaluator->scan(part.section(MathDsl::CommentSep, 0, 0));
            return std::any_of(tokens.cbegin(), tokens.cend(), [&](const Token& token) {
                return (token.isIdentifier() || token.isBareUnitIdentifier()) && token.text() == name;
            });
        });
    };
    const auto local = [this, &uses](const QString& name) { return !m_evaluator->hasVariable(name) && uses(name); };
    // Outside a pair, t is no name of its own. Point to the curves where a
    // name t would otherwise be unknown or read as tonnes.
    if (equation.kind != PlotEquation::Kind::Parametric && local(PlotParametric::parameterName()))
        return skip(tr("Use t only in a curve, such as (cos(t); sin(t)), or define a global variable t."));
    // Outside a polar curve, neither are r, θ and theta, so that forms that
    // are no polar curve, such as r < 2, r^2 = θ or θ = 1, say what is.
    if (!polar && !polarRegion) {
        if (local(PlotPolar::radiusName())) {
            return skip(tr("Use r in a polar curve or inequality, such as r = 1 + cos(θ) or r <= 2, "
                           "or define a global variable r."));
        }
        for (const QString* name : {&PlotPolar::parameterName(), &PlotPolar::asciiParameterName()}) {
            if (local(*name)) {
                //: %1 is θ or theta, which name the same angle.
                return skip(tr("Use %1 in a polar curve or inequality, or define a global variable %1.")
                                .arg(*name));
            }
        }
    }
    m_polarRow = polar;
    if (curve) {
        restoreGlobalY();
        // A predicate sees global names, even if an earlier row used the
        // same names as Cartesian axes.
        std::optional<QScopedValueRollback<SymbolContext>> symbols;
        if (parametric.restriction)
            symbols.emplace(m_evaluator->symbolContext(), m_evaluationState->symbols);
        const char angle = m_evaluationState->context.angle;
        std::array<HNumber, 2> bounds;
        const auto domain = parametric.domain(*m_evaluator, angle, parametric.restriction ? &bounds : nullptr);
        if (parametric.explicitDomain || parametric.restriction) {
            setRowDomainHint(row, {});
        } else if (polar) {
            //: %1 is an interval such as 0 ≤ θ ≤ 2π.
            setRowDomainHint(row, tr("Without an interval of its own, θ runs over %1, one full turn of the angle unit.")
                                      .arg(PlotParametric::fullTurnText(angle, parametric.parameter())));
        } else {
            //: %1 is an interval such as 0 ≤ t ≤ 2π.
            setRowDomainHint(row, tr("Without an interval of its own, t runs over %1, one full turn of the angle unit.")
                                      .arg(PlotParametric::fullTurnText(angle)));
        }
        if (domain.error != PlotParametric::DomainError::None)
            return skip(domainError(domain, polar));
        if (!m_parametricCurve)
            m_parametricCurve = std::make_unique<PlotParametricCurve>(allowedPlotFunctions());
        m_parametricCurve->setUp(parametric, *m_evaluator, angle);
        m_componentStarts.clear();
        m_componentEnds.clear();
        m_isolatedPoints.clear();
        m_restrictionEndpoint = 0;
        m_restrictionPrecisionLimited = false;
        if (row.restriction) {
            ParametricPlotSampler::Limits limits;
            limits.maxSamples -= row.restriction->samplingCost;
            m_parametricSampler.startRestricted(view, row.restriction->searchHalfWidth, row.restriction->domains(),
                                                limits);
        } else if (parametric.restriction) {
            m_parametricView = view;
            m_restriction = std::make_unique<PlotRestriction>(parametric, domain.domain, bounds, *m_evaluator,
                                                               allowedPlotFunctions(), angle);
        } else {
            m_parametricSampler.start(view, domain.domain);
        }
        m_parametricRow = true;
        m_curveProgress = row.curveScale.isEmpty();
        m_curveProgressTime.invalidate();
    } else if (m_implicitRow) {
        // Both coordinates are plot variables, also where the global user
        // definitions have an x or a y.
        if (polarRegion) {
            // Earlier Cartesian rows gave x and y scratch values. Explicit
            // global references in a polar predicate see the real globals.
            m_evaluator->copyGlobalSymbolContextFrom(*m_sourceEvaluator);
        } else {
            setPlotVariable(xName(), 0);
            setPlotVariable(yName(), 0);
        }
        // Each side, or each operand of a chain, keeps a compiled expression
        // of its own, which sees the plot variables as this evaluator does.
        // Each one must have a real value on its own, so that sides whose
        // values are not real can never cancel, as sqrt(x) - sqrt(x) does for
        // x < 0 with complex numbers.
        if (!m_chain)
            m_chain = std::make_unique<PlotChain>(allowedPlotFunctions());
        m_chain->setUp(equation, *m_evaluator, m_evaluationState->context.angle);
        // A whole radial outline is useful when the view spans a useful
        // part of it. A microscopic view needs samples local to the view.
        const bool localZoom = qMax(qAbs(range.xMin), qAbs(range.xMax)) > 32 * range.width()
            || qMax(qAbs(range.yMin), qAbs(range.yMax)) > 32 * range.height();
        if (m_chain->hasRadialBound() && m_samplingScales.linear() && !localZoom) {
            if (m_roughPhase)
                return skip();
            // Reserve part of the existing allowance if this outline needs
            // the more general sampler.
            startRadialRegion(false, ImplicitPlotSampler::maxEvaluations(view.width, view.height) * 3 / 4);
        }
        // The rough pass stops at bigger cells of the same grid, so the full
        // pass reuses its values.
        const double cellPx = m_roughPhase ? ImplicitPlotSampler::roughCellPx : ImplicitPlotSampler::fineCellPx;
        const auto polarLinearAxes = m_chain->usesPolarAngle() ? std::optional(m_samplingScales.linear()) : std::nullopt;
        if (m_logicRow) {
            // Joined conditions fill where the whole expression holds, and
            // draw the parts of the curves of their equations that count.
            const PlotLogic logic
                = equation.hasLogic() ? equation.logic : PlotLogic::allOf({PlotLogic::Relation::Equal});
            m_logicSampler.start(view, cellPx, logic, m_chain->constant(), m_chain->sameCurves(), polarLinearAxes,
                                 polarRegion);
        } else if (m_chainRow) {
            // A chain fills where every comparison holds.
            m_implicitSampler.startChain(view, cellPx, m_chain->strict(), m_chain->constant());
        } else {
            // An inequality fills where F = lower - upper is negative, or
            // not positive. An undefined F fills nothing, so the region
            // keeps the domain of both sides.
            m_implicitSampler.start(view, cellPx,
                                    equation.strict() ? ImplicitPlotSampler::Region::Negative
                                                      : ImplicitPlotSampler::Region::NotPositive);
        }
        if (!m_logicRow && polarLinearAxes)
            m_implicitSampler.setPolarAngles(*polarLinearAxes);
        if (!m_logicRow && polarRegion)
            m_implicitSampler.checkUnevenCells();
    } else {
        restoreGlobalY();
        const QString expression = m_evaluator->autoFix(equation.function,
                                                        Evaluator::ImplicitFunctionArgument::Disabled);
        const Tokens tokens = m_evaluator->scan(expression.section(MathDsl::CommentSep, 0, 0));
        m_functionUsesX = std::any_of(tokens.cbegin(), tokens.cend(), [](const Token& token) {
            return (token.isIdentifier() || token.isExplicitVariable()) && token.text() == xName();
        });
        if (tokens.size() == 1 && tokens.at(0).isIdentifier()) {
            const QString name = tokens.at(0).text();
            if (!m_evaluator->hasVariable(name)
                && (FunctionRepo::instance()->find(name) || m_evaluator->hasUserFunction(name))) {
                return skip(tr("Enter a function argument, such as x."));
            }
        }
        m_evaluator->setExpression(expression);
        // Anchor samples to the X axis. A small pan changes which points are
        // visible without moving the points or changing their distance to poles.
        double step = PlotSampler::gridStepFor(m_samplingView.width());
        if (m_roughPhase)
            step *= roughStepFactor;
        // The rough pass only previews the curve, so it skips extra samples
        // where the curve bends. Poles and jumps still get them.
        m_sampler.start(view, step, !m_roughPhase);
    }
    m_sampleError.clear();
    m_nameError.clear();
    m_hasValue = false;
    m_hasShownValue = false;
    m_samplingRow = true;
    // The time limit of a curve covers its rough pass too.
    m_sampleTimeNs = m_roughPhase ? 0 : std::exchange(row.roughTimeNs, 0);
    m_passStartTimeNs = m_sampleTimeNs;
    m_passEvaluations = 0;
    m_scale = {};
    m_comparisonScales
        = QVector<ImplicitPlotSampler::Scale>(m_chainRow || m_logicRow ? m_chain->comparisons().size() : 0);
    return true;
}

void PlotsWidget::setPlotVariable(const QString& name, double value)
{
    m_evaluator->setVariable(name, Quantity(HNumber(QByteArray::number(value, 'g', 17).constData())),
                             Variable::BuiltIn);
}

void PlotsWidget::restoreGlobalY()
{
    // Functions of x see y as the global user definitions give it.
    if (m_globalY) {
        m_evaluator->setVariable(m_globalY->identifier(), m_globalY->value(), m_globalY->type(),
                                 m_globalY->description());
    } else if (m_evaluator->hasVariable(yName())) {
        m_evaluator->unsetVariable(yName(), true);
    }
}

void PlotsWidget::clearCurves()
{
    for (Row& row : m_expressions) {
        row.samples.clear();
        row.traceRevision = 0;
        row.traceParameters.clear();
        row.dashedSamples.clear();
        row.areas.clear();
        row.polygons.clear();
        row.start.reset();
        row.end.reset();
        row.componentStarts.clear();
        row.componentEnds.clear();
        row.isolatedPoints.clear();
        row.curveScale = {};
    }
    updateCurves();
}

std::optional<PlotsWidget::CachedSample> PlotsWidget::evaluateAt(double x, std::optional<double> y, bool withSizes)
{
    QElapsedTimer sampleTime;
    sampleTime.start();
    if (m_implicitRow) {
        const std::optional<PlotChain::Sample> sample = [&]() {
            const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
            return m_chain->evaluate(x, y.value_or(0), QDeadlineTimer(sampleTimeLimitMs), withSizes);
        }();
        m_sampleTimeNs += sampleTime.nsecsElapsed();
        if (!sample || m_sampleTimeNs / 1000000 >= equationTimeLimitMs)
            return std::nullopt;
        // The first value tells whether the point has values at all, and is F
        // where there is one relation. A comparison without a value can still
        // leave joined conditions true or false.
        ImplicitPlotSampler::WideValue first{std::numeric_limits<double>::quiet_NaN(), 0};
        for (const ImplicitPlotSampler::WideValue& value : sample->values) {
            if (!std::isnan(value.mantissa)) {
                first = value;
                break;
            }
        }
        if (!m_chainRow && !m_logicRow)
            first = sample->values.value(0, {std::numeric_limits<double>::quiet_NaN(), 0});
        CachedSample result{first.mantissa, sample->error, m_samplingPass, first.exponent,
                            m_chainRow || m_logicRow ? sample->values : QVector<ImplicitPlotSampler::WideValue>(),
                            sample->sizes};
        result.invalidExpression = sample->invalidExpression;
        return result;
    }
    setPlotVariable(xName(), x);
    if (y)
        setPlotVariable(yName(), *y);
    m_evaluator->setTimeLimit(QDeadlineTimer(sampleTimeLimitMs));
    const Quantity result = [this]() {
        const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
        return m_evaluator->evalNoAssign();
    }();
    m_sampleTimeNs += sampleTime.nsecsElapsed();
    if (m_evaluator->stoppedForTimeLimit() || m_sampleTimeNs / 1000000 >= curveTimeLimitMs)
        return std::nullopt;

    const EvaluationError error = m_evaluator->evaluationError();
    if (error.isEmpty()) {
        const double value = PlotSampler::valueOf(result);
        if (!std::isnan(value)) {
            CachedSample sample{value, {}, m_samplingPass};
            sample.belowDoubleRange = value == 0 && !std::signbit(value) && result.numericValue().real.isPositive();
            return sample;
        }
    }
    CachedSample sample{std::numeric_limits<double>::quiet_NaN(), error, m_samplingPass};
    sample.invalidExpression = PlotEquation::invalidEvaluation(*m_evaluator) || result.isCollection()
        || (!result.isNan() && !result.isDimensionless());
    return sample;
}

void PlotsWidget::noteSample(const CachedSample& sample, bool inRange)
{
    Row& row = m_expressions[m_rowIndex];
    const bool eligible = !sample.invalidExpression && (m_implicitRow || m_functionUsesX || std::isfinite(sample.y));
    if (row.fitEligible != eligible) {
        row.fitEligible = eligible;
        updateFitAction();
    }
    // A comparison without a value can leave joined conditions true or
    // false, but a name that does not exist is a mistake in the text.
    if (m_implicitRow && m_nameError.isEmpty() && sample.error.kind() == EvaluationError::Kind::UnknownName)
        m_nameError = QTextDocumentFragment::fromHtml(sample.error.message()).toPlainText();
    if (std::isfinite(sample.y)) {
        m_hasValue = m_hasValue || inRange;
        // An equation gives F, and every point of its grid is in view. A
        // value too small for a double is still above zero.
        if (inRange && (m_implicitRow || sample.belowDoubleRange
                        || PlotAxis::representable(m_samplingScales.y, sample.y))) {
            m_hasShownValue = true;
        }
    } else if (inRange && m_sampleError.isEmpty() && !sample.error.isEmpty())
        m_sampleError = QTextDocumentFragment::fromHtml(sample.error.message()).toPlainText();
}

std::optional<double> PlotsWidget::sampleAt(double position)
{
    const double x = PlotAxis::inverse(m_samplingScales.x, position);
    QHash<double, CachedSample>& cache = m_expressions[m_rowIndex].cache;
    auto sample = cache.find(x);
    if (sample == cache.end()) {
        const std::optional<CachedSample> value = evaluateAt(x);
        if (!value)
            return std::nullopt;
        // Passes that keep restarting never prune, so drop older values here.
        if (cache.size() >= maxCachedSamples) {
            cache.removeIf([pass = m_samplingPass](QHash<double, CachedSample>::iterator entry) {
                return entry->pass != pass;
            });
        }
        sample = cache.insert(x, *value);
    } else {
        sample->pass = m_samplingPass;
    }
    noteSample(*sample, position >= m_samplingView.xMin && position <= m_samplingView.xMax);
    if (sample->belowDoubleRange && m_samplingScales.y == PlotScale::Log10)
        return -std::numeric_limits<double>::infinity();
    return PlotAxis::forward(m_samplingScales.y, sample->y);
}

std::optional<QPointF> PlotsWidget::parametricSampleAt(double t)
{
    Row& row = m_expressions[m_rowIndex];
    QHash<double, ParametricSample>& cache = row.parametricCache;
    auto sample = cache.find(t);
    if (sample == cache.end()) {
        QElapsedTimer sampleTime;
        sampleTime.start();
        const std::optional<PlotParametricCurve::Sample> value = [&]() {
            const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
            if (row.restriction && row.restriction->anchors.contains(t)) {
                PlotParametricCurve::Numbers numbers;
                return m_parametricCurve->evaluate(row.restriction->parameter(t), QDeadlineTimer(sampleTimeLimitMs),
                                                   numbers);
            }
            return m_parametricCurve->evaluate(t, QDeadlineTimer(sampleTimeLimitMs));
        }();
        m_sampleTimeNs += sampleTime.nsecsElapsed();
        if (!value || m_sampleTimeNs / 1000000 >= parametricTimeLimitMs)
            return std::nullopt;
        ++m_passEvaluations;
        // Passes that keep restarting never prune, so drop older values here.
        if (cache.size() >= maxCachedParametricSamples) {
            cache.removeIf([pass = m_samplingPass](QHash<double, ParametricSample>::iterator entry) {
                return entry->pass != pass;
            });
        }
        sample = cache.insert(t, {*value, m_samplingPass});
    } else {
        sample->pass = m_samplingPass;
    }
    const PlotParametricCurve::Sample& value = sample->value;
    if (row.fitEligible != !value.invalidExpression) {
        row.fitEligible = !value.invalidExpression;
        updateFitAction();
    }
    // A name that does not exist, or a coordinate with a unit, is wrong for
    // every t, so the pass stops at once.
    if (value.invalidExpression && m_nameError.isEmpty()) {
        m_nameError = !value.error.isEmpty() ? QTextDocumentFragment::fromHtml(value.error).toPlainText()
            : m_polarRow                     ? tr("Enter a radius that is a number without a unit.")
                                             : tr("Enter coordinates that are numbers without units.");
    }
    const double x = transformedCoordinate(m_samplingScales.x, value.x, value.xBelowDoubleRange);
    const double y = transformedCoordinate(m_samplingScales.y, value.y, value.yBelowDoubleRange);
    if (std::isfinite(value.x) && std::isfinite(value.y)) {
        m_hasValue = true;
        m_hasShownValue = m_hasShownValue || (!std::isnan(x) && !std::isnan(y));
    } else if (m_sampleError.isEmpty() && !value.error.isEmpty()) {
        m_sampleError = QTextDocumentFragment::fromHtml(value.error).toPlainText();
    }
    return QPointF(x, y);
}

bool PlotsWidget::advanceRestriction(Row& row)
{
    QElapsedTimer time;
    time.start();
    const bool advanced = m_restriction->step(QDeadlineTimer(sampleTimeLimitMs));
    m_sampleTimeNs += time.nsecsElapsed();
    // Leave time in the existing row budget to draw the parts already proved.
    if (!advanced || m_sampleTimeNs / 1000000 >= 3 * parametricTimeLimitMs / 4)
        m_restriction->finishPartial();
    if (m_restriction->atEnd()) {
        row.restriction = std::make_shared<const PlotRestriction::Result>(m_restriction->takeResult());
        m_restriction.reset();
        ParametricPlotSampler::Limits limits;
        limits.maxSamples -= row.restriction->samplingCost;
        m_parametricSampler.startRestricted(m_parametricView, row.restriction->searchHalfWidth,
                                            row.restriction->domains(), limits);
    }
    return true;
}

void PlotsWidget::sampleRestrictedEndpoint(const Row& row)
{
    const qsizetype index = m_restrictionEndpoint++;
    const auto& piece = row.restriction->pieces.at(index / 2);
    const auto& boundary = index % 2 == 0 ? piece.start : piece.end;
    if (!boundary)
        return;
    const double t = index % 2 == 0 ? piece.domain.first() : piece.domain.last();
    const auto sample = row.parametricCache.constFind(t);
    if (sample == row.parametricCache.constEnd() || sample->pass != m_samplingPass
        || !std::isfinite(sample->value.x) || !std::isfinite(sample->value.y)) {
        return;
    }
    const auto value = [&]() -> std::optional<PlotParametricCurve::Sample> {
        const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
        if (row.restriction->parameter(t) == boundary->parameter)
            return sample->value;
        QElapsedTimer time;
        time.start();
        PlotParametricCurve::Numbers numbers;
        const auto evaluated = m_parametricCurve->evaluate(boundary->parameter, QDeadlineTimer(sampleTimeLimitMs), numbers);
        m_sampleTimeNs += time.nsecsElapsed();
        return evaluated;
    }();
    if (!value || !std::isfinite(value->x) || !std::isfinite(value->y))
        return;
    const QPointF point(transformedCoordinate(m_samplingScales.x, value->x, value->xBelowDoubleRange),
                        transformedCoordinate(m_samplingScales.y, value->y, value->yBelowDoubleRange));
    if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
        return;
    if (point.x() >= m_samplingView.xMin && point.x() <= m_samplingView.xMax
        && point.y() >= m_samplingView.yMin && point.y() <= m_samplingView.yMax) {
        const auto& nearby = sample->value;
        const double x = transformedCoordinate(m_samplingScales.x, nearby.x, nearby.xBelowDoubleRange);
        const double y = transformedCoordinate(m_samplingScales.y, nearby.y, nearby.yBelowDoubleRange);
        const QSizeF scale = samplingScale();
        const double distance = std::hypot((point.x() - x) * scale.width(), (point.y() - y) * scale.height());
        if (distance > ParametricPlotSampler::tolerance) {
            m_restrictionPrecisionLimited = true;
            if (!boundary->included)
                return;
        }
    }
    auto& endpoints = index % 2 == 0 ? m_componentStarts : m_componentEnds;
    endpoints.append({point, boundary->included});
    if (index % 2 == 0 && piece.start && piece.end && boundary->included && piece.domain.first() == piece.domain.last())
        m_isolatedPoints.append(point);
}

QString PlotsWidget::parametricError(const PlotParametric& curve) const
{
    using ParametricError = PlotParametric::Error;
    if (curve.form == PlotParametric::Form::Polar) {
        switch (curve.error) {
        case ParametricError::MissingRadius:
            return tr("Enter an expression in θ after r =, such as r = 1 + cos(θ).");
        case ParametricError::RelationInRadius:
            return tr("The radius cannot compare values. Use <, ≤, > and ≥ only in the interval for θ, after a ;, "
                      "as in r = θ; 0 ≤ θ ≤ 4π.");
        case ParametricError::UsesRadius:
            return tr("A polar curve cannot use r after its =, as r is the radius that it gives. Give a variable "
                      "another name to use it here.");
        case ParametricError::MissingDomain:
            return tr("Enter an interval for θ after the ;, such as 0 ≤ θ ≤ π, or remove the ;.");
        case ParametricError::DomainFormat:
            return tr("Enter the interval for θ as a ≤ θ ≤ b, with < or ≤ on each side, such as 0 ≤ θ ≤ π.");
        case ParametricError::DomainDirection:
            return tr("Point both signs of the interval for θ the same way, as in 0 ≤ θ < π or π > θ ≥ 0.");
        case ParametricError::BoundUsesParameter:
            return tr("The bounds of the interval for θ cannot use θ.");
        case ParametricError::UsesCoordinateName:
            return tr("Use θ, not x or y, in a polar curve. Its radius and angle give x and y.");
        default:
            return {};
        }
    }
    switch (curve.error) {
    case ParametricError::UnclosedPair:
        return tr("Close the pair of coordinates with ).");
    case ParametricError::RelationInPair:
        return tr("A coordinate cannot compare values. Put the condition for t after the pair.");
    case ParametricError::CoordinateCount:
        return tr("Enter exactly two coordinates in the pair, separated by ;, as in (cos(t); sin(t)).");
    case ParametricError::MissingCoordinate:
        return tr("Enter an expression for each coordinate of the pair, as in (cos(t); sin(t)).");
    case ParametricError::TrailingText:
        return tr("After the pair, use ; before an interval or a condition for t.");
    case ParametricError::MissingDomain:
        return tr("Enter an interval or a condition for t after the semicolon, or remove it.");
    case ParametricError::DomainFormat:
        return tr("Enter a complete condition after the semicolon, such as 0 ≤ t ≤ π or sin(t) > 0.");
    case ParametricError::DomainDirection:
        return tr("Point both signs of the interval for t the same way, as in 0 ≤ t < π or π > t ≥ 0.");
    case ParametricError::BoundUsesParameter:
        return tr("The bounds of the interval for t cannot use t.");
    case ParametricError::UsesCoordinateName:
        return tr("Use t, not x or y, in a curve. Its pair of coordinates gives x and y.");
    default:
        return {};
    }
}

QString PlotsWidget::domainError(const PlotParametric::DomainResult& domain, bool polar) const
{
    using DomainError = PlotParametric::DomainError;
    switch (domain.error) {
    case DomainError::Calculation:
        if (domain.message.isEmpty()) {
            return polar ? tr("A bound of the interval for θ takes too long to calculate.")
                         : tr("A bound of the interval for t takes too long to calculate.");
        }
        //: %1 is the error of the calculation.
        return (polar ? tr("A bound of the interval for θ has no value: %1")
                      //: %1 is the error of the calculation.
                      : tr("A bound of the interval for t has no value: %1"))
            .arg(domain.message);
    case DomainError::NotFinite:
        return polar ? tr("The bounds of the interval for θ must be finite real numbers without units.")
                     : tr("The bounds of the interval for t must be finite real numbers without units.");
    case DomainError::Reversed:
        return polar ? tr("The lower bound of θ must not be greater than the upper bound.")
                     : tr("The lower bound of t must not be greater than the upper bound.");
    case DomainError::Empty:
        return polar ? tr("The interval for θ is empty. Use ≤ on both sides to plot a single point.")
                     : tr("The interval for t is empty. Use ≤ on both sides to plot a single point.");
    case DomainError::None:
        break;
    }
    return {};
}

std::optional<ImplicitPlotSampler::Comparisons> PlotsWidget::comparisonSampleAt(double u, double v, bool withSizes)
{
    // Every transformed point has an original one, also on logarithmic
    // axes, which never reach zero. The values stay as they are.
    const bool inRange = u >= m_samplingView.xMin && u <= m_samplingView.xMax && v >= m_samplingView.yMin
        && v <= m_samplingView.yMax;
    const double x = PlotAxis::inverse(m_samplingScales.x, u);
    const double y = PlotAxis::inverse(m_samplingScales.y, v);
    if (!std::isfinite(x) || !std::isfinite(y)) {
        const qsizetype count = m_chainRow || m_logicRow ? m_chain->comparisons().size() : 1;
        return ImplicitPlotSampler::Comparisons{QVector<double>(count, std::numeric_limits<double>::quiet_NaN()), {}};
    }
    const CachedSample* sample = pointSampleAt(x, y, inRange, withSizes);
    if (!sample)
        return std::nullopt;
    ImplicitPlotSampler::Comparisons result{{}, sample->sizes};
    if (!m_chainRow && !m_logicRow) {
        result.values = {m_scale({sample->y, sample->exponent})};
        return result;
    }
    // Each comparison measures its values against its own first value of the
    // pass. The sampler then sizes them against each other.
    result.values.reserve(sample->comparisons.size());
    for (qsizetype k = 0; k < sample->comparisons.size() && k < m_comparisonScales.size(); ++k)
        result.values.append(m_comparisonScales[k](sample->comparisons.at(k)));
    return result;
}

void PlotsWidget::startRadialRegion(bool parts, qsizetype maxSamples)
{
    const PlotRange& range = m_samplingView;
    const PlotSampler::Viewport view{range.xMin, range.xMax, range.yMin, range.yMax,
        m_samplingSize.width(), m_samplingSize.height(),
        PlotAxis::sampleResolution(PlotAxis::limits(m_samplingScales.x), range.xMin, range.xMax),
        PlotAxis::sampleResolution(PlotAxis::limits(m_samplingScales.y), range.yMin, range.yMax)};
    ParametricPlotSampler::Limits limits;
    limits.maxSamples = maxSamples;
    limits.radialEnvelope = true;
    // Pad the rectangle before computing the rays, so their ends lie outside
    // the visible chart even after screen rounding.
    const double xPad = range.width() / view.width;
    const double yPad = range.height() / view.height;
    const QRectF padded(QPointF(range.xMin - xPad, range.yMin - yPad), QPointF(range.xMax + xPad, range.yMax + yPad));
    const auto directions = PlotPolar::viewTurns(padded);
    // The margin keeps chords between capped rays outside the view. The
    // largest angle between samples is a little over one grid step.
    limits.radialClip = 1.25 * std::hypot(qMax(qAbs(padded.left()), qAbs(padded.right())),
                                          qMax(qAbs(padded.top()), qAbs(padded.bottom())));
    if (parts) {
        const double x = qBound(padded.left(), 0.0, padded.right());
        const double y = qBound(padded.top(), 0.0, padded.bottom());
        constexpr double nearShare = 0.98;
        limits.radialNear = nearShare * std::hypot(x, y);
        // Rays much closer than a pixel can only tell apart lobes that no
        // screen shows.
        constexpr double closestRaysPx = 1.0 / 64;
        const double full = PlotParametric::fullTurn(AngleMode::Radian).upper;
        limits.minInterval = closestRaysPx * qMin(xPad, yPad) * 1.25 / (full * limits.radialClip);
        limits.closeRays = 4 * limits.minInterval;
    }
    m_radialFullTurn = directions.first() == 0 && directions.last() == 1;
    m_radialParts = parts;
    m_radialEndpoint.reset();
    m_parametricSampler.start(view, directions, limits);
    m_radialRow = true;
}

bool PlotsWidget::radialPartsHelp() const
{
    if (m_radialRow || m_radialParts || m_roughPhase || !m_implicitRow || m_chainRow || m_logicRow
        || !m_chain->hasRadialBound() || !m_samplingScales.linear()) {
        return false;
    }
    // Each ray is a double, which must tell the pixels of the view apart.
    constexpr double minViewShare = 1e-6;
    const PlotRange& range = m_samplingView;
    const double farthest = std::hypot(qMax(qAbs(range.xMin), qAbs(range.xMax)), qMax(qAbs(range.yMin), qAbs(range.yMax)));
    if (qMin(range.width(), range.height()) < minViewShare * farthest)
        return false;
    // Cells too large for the outline, or with more of it than their samples
    // can tell, leave out parts that single rays can still follow.
    return m_implicitSampler.limited() && !m_implicitSampler.precisionLimited();
}

std::optional<QPointF> PlotsWidget::radialSampleAt(double turn, HNumber* precise)
{
    if (m_radialEndpoint && (turn == 0 || turn == 1))
        return m_radialEndpoint;
    QElapsedTimer elapsed;
    elapsed.start();
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    const auto radius = m_chain->radialBoundAt(turn > 1 ? turn - 1 : turn, QDeadlineTimer(sampleTimeLimitMs), precise);
    m_sampleTimeNs += elapsed.nsecsElapsed();
    ++m_radialAttempts;
    ++m_passEvaluations;
    if (m_sampleTimeNs / 1000000 >= equationTimeLimitMs)
        return std::nullopt;
    const double largest = 32 * qMin(m_samplingView.width(), m_samplingView.height());
    if (m_radialParts) {
        // Along a ray without a bound, nothing holds. With a negative one,
        // neither does anything. All of a ray past the view looks the same.
        if (!radius || std::isnan(*radius)) {
            const double undefined = std::numeric_limits<double>::quiet_NaN();
            return QPointF(undefined, undefined);
        }
        const double farthest = std::hypot(qMax(qAbs(m_samplingView.xMin), qAbs(m_samplingView.xMax)),
                                           qMax(qAbs(m_samplingView.yMin), qAbs(m_samplingView.yMax)));
        return PlotPolar::pointAt(qBound(0.0, *radius, 2 * farthest + largest), turn, AngleMode::Turn);
    }
    if (!radius || !std::isfinite(*radius) || *radius < 0)
        return std::nullopt;
    // This pass builds a complete outline for filling. Very distant radii
    // need the clipping and domain logic of the Cartesian sampler.
    if (*radius > largest)
        return std::nullopt;
    return PlotPolar::pointAt(*radius, turn, AngleMode::Turn);
}

bool PlotsWidget::advanceRadialRegion(Row& row)
{
    const auto fallback = [this] {
        m_radialRow = false;
        // Both samplers share the row's evaluation allowance.
        const qsizetype max = ImplicitPlotSampler::maxEvaluations(m_samplingSize.width(), m_samplingSize.height());
        m_implicitSampler.setEvaluationLimit(qMax(qsizetype(0), max - m_radialAttempts));
        return false;
    };
    if (m_radialParts) {
        // Without time for another ray, the ones so far still count.
        if (m_parametricSampler.atEnd() || !m_parametricSampler.step([this](double turn) { return radialSampleAt(turn); }))
            finishRadialParts(row);
        return true;
    }
    if (!m_radialEndpoint) {
        HNumber lower;
        HNumber upper;
        const auto start = radialSampleAt(0, &lower);
        const auto end = radialSampleAt(1, &upper);
        if (!start || !end || lower != upper)
            return fallback();
        m_radialEndpoint = start;
    }
    if (!m_parametricSampler.atEnd()) {
        if (!m_parametricSampler.step([this](double turn) { return radialSampleAt(turn); }))
            return fallback();
        return true;
    }
    if (m_parametricSampler.precisionLimited())
        return fallback();
    if (m_parametricSampler.limited()) {
        // Cells would show less of an outline that takes this many rays.
        m_radialParts = true;
        finishRadialParts(row);
        return true;
    }
    const auto samples = m_parametricSampler.samples();
    const QRectF viewport(QPointF(m_samplingView.xMin, m_samplingView.yMin),
                          QPointF(m_samplingView.xMax, m_samplingView.yMax));
    QPolygonF polygon;
    polygon.reserve(samples.size() + 1);
    if (!m_radialFullTurn)
        polygon.append(QPointF(0, 0));
    bool visible = false;
    for (const auto& sample : samples) {
        if (!std::isfinite(sample.point.x()) || !std::isfinite(sample.point.y())
            || sample.breakAfter || sample.unresolved) {
            return fallback();
        }
        polygon.append(sample.point);
        visible |= viewport.contains(sample.point);
    }
    if (polygon.size() < 3 || polygon.boundingRect().isEmpty()
        || (!visible && !polygon.containsPoint(viewport.center(), Qt::WindingFill))) {
        return fallback();
    }
    ImplicitResult result;
    const bool strict = m_chain->comparisons().constFirst().strict;
    auto& outline = strict ? result.dashedCurve : result.curve;
    for (qsizetype i = 1; i < samples.size(); ++i)
        appendRadialLine(outline, samples.at(i - 1), samples.at(i));
    const std::optional<bool> origin = radialOriginIncluded();
    if (!origin)
        return fallback();
    result.polygons.append(std::move(polygon));
    finishRadialRegion(row, std::move(result), *origin, {});
    return true;
}

void PlotsWidget::finishRadialParts(Row& row)
{
    const auto samples = m_parametricSampler.samples();
    ImplicitResult result;
    const bool strict = m_chain->comparisons().constFirst().strict;
    auto& outline = strict ? result.dashedCurve : result.curve;
    const auto hasPoint = [](const ParametricPlotSampler::Sample& sample) {
        return std::isfinite(sample.point.x()) && std::isfinite(sample.point.y());
    };
    const QRectF viewport(QPointF(m_samplingView.xMin, m_samplingView.yMin),
                          QPointF(m_samplingView.xMax, m_samplingView.yMax));
    bool visible = false;
    bool missing = m_parametricSampler.limited() || m_parametricSampler.precisionLimited() || !m_parametricSampler.atEnd();
    // Lobes narrower than a pixel, one after another, only blur together.
    const QVector<bool> blurred = blurredLobes(samples, m_samplingView, m_samplingSize);
    QPolygonF part;
    const auto endPart = [&] {
        if (part.size() > 2)
            result.polygons.append(std::exchange(part, {}));
        part.clear();
        appendGap(outline);
    };
    for (qsizetype i = 1; i < samples.size(); ++i) {
        const auto& left = samples.at(i - 1);
        const auto& right = samples.at(i);
        const bool leftPoint = hasPoint(left);
        const bool rightPoint = hasPoint(right);
        // Only a line that the sampler vouches for bounds the region. What
        // lies between other rays stays open.
        if (!leftPoint || !rightPoint || left.breakAfter || left.unresolved || blurred.at(i)) {
            missing = missing || (leftPoint && !left.point.isNull()) || (rightPoint && !right.point.isNull());
            endPart();
            continue;
        }
        if (left.point.isNull() && right.point.isNull()) {
            endPart();
            continue;
        }
        if (part.isEmpty())
            part << QPointF(0, 0) << left.point;
        part.append(right.point);
        appendRadialLine(outline, left, right);
        QPointF from;
        QPointF to = right.point;
        visible = visible || clipPlotLine(from, to, viewport);
    }
    endPart();
    if (!missing && !visible) {
        m_radialRow = false;
        finishSampling(row, tr("No solution detected in the visible range."));
        return;
    }
    const std::optional<bool> origin = result.polygons.isEmpty() ? true : radialOriginIncluded();
    finishRadialRegion(row, std::move(result), origin.value_or(true),
                       missing ? tr("Sampling limit reached. Some curve details may be missing.") : QString());
}

std::optional<bool> PlotsWidget::radialOriginIncluded()
{
    const QRectF viewport(QPointF(m_samplingView.xMin, m_samplingView.yMin),
                          QPointF(m_samplingView.xMax, m_samplingView.yMax));
    if (!viewport.contains(QPointF(0, 0)))
        return true;
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    const auto origin = m_chain->evaluate(0, 0, QDeadlineTimer(sampleTimeLimitMs));
    if (!origin)
        return std::nullopt;
    ++m_radialAttempts;
    const double at = origin->values.constFirst().mantissa;
    return at < 0 || (at == 0 && !m_chain->comparisons().constFirst().strict);
}

void PlotsWidget::finishRadialRegion(Row& row, ImplicitResult result, bool originIncluded, const QString& note)
{
    if (!originIncluded) {
        appendGap(result.dashedCurve, true);
        result.dashedCurve.append(QPointF(0, 0));
    }
    m_radialResult = std::move(result);
    m_radialRow = false;
    row.pointCache.clear();
    row.fitEligible = true;
    updateFitAction();
    finishSampling(row, note, Shown::Found);
}

const PlotsWidget::CachedSample* PlotsWidget::pointSampleAt(double x, double y, bool inRange, bool withSizes)
{
    QHash<ImplicitPlotSampler::Point, CachedSample>& cache = m_expressions[m_rowIndex].pointCache;
    const ImplicitPlotSampler::Point point{x, y};
    auto sample = cache.find(point);
    // The sizes of the operands take another evaluation of a point that
    // already has its values.
    if (sample != cache.end() && withSizes && sample->sizes.isEmpty()) {
        cache.erase(sample);
        sample = cache.end();
    }
    if (sample == cache.end()) {
        const std::optional<CachedSample> value = evaluateAt(x, y, withSizes);
        if (!value)
            return nullptr;
        ++m_passEvaluations;
        // Above the evaluations of one pass, as for functions.
        const qsizetype maxCachedPoints
            = 2 * ImplicitPlotSampler::maxEvaluations(m_samplingSize.width(), m_samplingSize.height());
        if (cache.size() >= maxCachedPoints) {
            cache.removeIf([pass = m_samplingPass](QHash<ImplicitPlotSampler::Point, CachedSample>::iterator entry) {
                return entry->pass != pass;
            });
        }
        sample = cache.insert(point, *value);
    } else {
        sample->pass = m_samplingPass;
    }
    noteSample(*sample, inRange);
    return &*sample;
}

void PlotsWidget::sampleNextBatch()
{
    if (!m_evaluator || samplingDeferred())
        return;

    ScopedEvaluationContext scopedContext(*Settings::instance());
    scopedContext.apply(m_evaluationState->context);
    const PlotSampler::Function function = [this](double x) { return sampleAt(x); };
    const ImplicitPlotSampler::ComparisonFunction comparisons = [this](double x, double y, bool withSizes) {
        return comparisonSampleAt(x, y, withSizes);
    };
    const ParametricPlotSampler::Function curve = [this](double t) { return parametricSampleAt(t); };
    const auto step = [&]() {
        if (m_restriction)
            return advanceRestriction(m_expressions[m_rowIndex]);
        if (m_parametricRow)
            return m_parametricSampler.step(curve);
        if (!m_implicitRow)
            return m_sampler.step(function);
        limitEquationEvaluations();
        return m_logicRow ? m_logicSampler.step(comparisons) : m_implicitSampler.stepComparisons(comparisons);
    };
    QElapsedTimer batch;
    batch.start();
    while (samplingPending() && batch.elapsed() < 8) {
        if (m_rowIndex >= m_expressions.size()) {
            // Every new curve has a preview now. Sample all curves in full.
            m_roughPhase = false;
            m_rowIndex = 0;
            continue;
        }
        Row& row = m_expressions[m_rowIndex];
        if (!m_samplingRow && !beginSampling(row))
            continue;
        // The paint after a polar sampling pass can also take time. Leave
        // room for input and paint events between batches of predicate work.
        if (m_sampleKind == PlotEquation::Kind::PolarRegion && batch.elapsed() >= polarRegionBatchMs)
            break;
        if (m_radialRow && advanceRadialRegion(row))
            continue;
        if (radialPartsHelp()) {
            const qsizetype left = ImplicitPlotSampler::maxEvaluations(m_samplingSize.width(), m_samplingSize.height())
                - m_implicitSampler.evaluations() - m_radialAttempts;
            startRadialRegion(true, left);
            continue;
        }

        if (!m_nameError.isEmpty()) {
            row.cache.clear();
            row.pointCache.clear();
            row.parametricCache.clear();
            if (m_roughPhase)
                finishRoughSampling(row, false);
            else
                finishSampling(row, m_nameError);
            continue;
        }
        const bool sampled = m_parametricRow ? !m_restriction && m_parametricSampler.atEnd()
            : m_implicitRow                  ? implicitAtEnd()
                                             : m_sampler.atEnd();
        if (m_roughPhase) {
            if (sampled || !step())
                finishRoughSampling(row, sampled);
        } else if (sampled) {
            if (m_parametricRow && row.restriction && m_restrictionEndpoint < 2 * row.restriction->pieces.size()) {
                if (m_sampleTimeNs / 1000000 < parametricTimeLimitMs) {
                    sampleRestrictedEndpoint(row);
                    continue;
                }
                finishSampling(row, tr("This curve takes too long to plot in full."), Shown::Found);
                continue;
            }
            // Keep only the values this view used.
            const auto older = [pass = m_samplingPass](auto entry) { return entry->pass != pass; };
            row.cache.removeIf(older);
            row.pointCache.removeIf(older);
            row.parametricCache.removeIf(older);
            if (m_parametricRow) {
                finishParametricSampling(row);
                continue;
            }
            const bool found = implicitFound();
            const bool incomplete = m_logicRow ? m_logicSampler.incomplete() : m_implicitSampler.incomplete();
            const bool overflow = m_logicRow ? m_logicSampler.overflow() : m_implicitSampler.overflow();
            const bool limited = m_logicRow ? m_logicSampler.limited() : m_implicitSampler.limited();
            const bool unresolved = m_logicRow ? m_logicSampler.unresolved() : m_implicitSampler.unresolved();
            if (!m_hasValue) {
                finishSampling(row, m_sampleError.isEmpty() ? tr("No finite real values in this range.") : m_sampleError);
            } else if (!m_hasShownValue) {
                // Only a function can have values the Y axis cannot show.
                finishSampling(row, tr("The logarithmic Y axis shows only values above 0."));
            } else if (!m_implicitRow) {
                finishSampling(row);
            } else if (incomplete && !unresolved) {
                // Out of evaluations, some parts may be missing.
                if (found)
                    finishSampling(row, tr("This equation takes too long to plot in full."), Shown::Found);
                else
                    finishSampling(row, tr("This expression takes too long to plot."));
            } else if (overflow) {
                // Values too large for a double hid some sign changes.
                if (found)
                    finishSampling(row, tr("Some values are too large to show all of the curve."), Shown::Found);
                else
                    finishSampling(row, tr("The values are too large to find solutions here."));
            } else if (!found && !unresolved) {
                // The samples can miss solutions between them, so this does
                // not claim that there are none.
                finishSampling(row, tr("No solution detected in the visible range."));
            } else if (limited) {
                const bool precision = m_logicRow ? m_logicSampler.precisionLimited() : m_implicitSampler.precisionLimited();
                finishSampling(row, precision ? tr("Plotting precision limits the detail in this view.")
                                              : tr("Sampling limit reached. Some curve details may be missing."), Shown::Found);
            } else {
                finishSampling(row);
            }
        } else if (!step()) {
            // Start over next time, so the same view keeps the same result.
            row.cache.clear();
            row.pointCache.clear();
            row.parametricCache.clear();
            m_restriction.reset();
            // A curve shows the part of its interval sampled so far, and an
            // equation keeps what it shows, from its rough pass or from the
            // view before.
            if (m_parametricRow && m_hasShownValue)
                finishSampling(row, tr("This curve takes too long to plot in full."), Shown::Found);
            else if (m_implicitRow && drawsSomething(row))
                finishSampling(row, tr("This equation takes too long to plot in full."), Shown::Before);
            else
                finishSampling(row, tr("This expression takes too long to plot."));
        }
    }

    // A slow curve without lines for this view fills in as its pass goes,
    // with only lines that passed their tests.
    if (m_curveProgress && m_samplingRow && m_parametricRow && !m_restriction && m_rowIndex < m_expressions.size()
        && (!m_curveProgressTime.isValid() || m_curveProgressTime.elapsed() >= curveProgressMs)) {
        showParametricCurve(m_expressions[m_rowIndex]);
        updateCurves();
        m_curveProgressTime.start();
    }

    if (samplingPending())
        m_samplingTimer.start(0);
    else if (m_intersectionButton->isChecked())
        startIntersections();
}

QSizeF PlotsWidget::samplingScale() const
{
    return {m_samplingSize.width() / m_samplingView.width(), m_samplingSize.height() / m_samplingView.height()};
}

void PlotsWidget::showParametricCurve(Row& row)
{
    row.samples = m_parametricSampler.curve(&row.traceParameters);
    row.traceKind = m_polarRow ? PlotEquation::Kind::Polar : PlotEquation::Kind::Parametric;
    row.traceRevision = ++m_traceRevision;
    row.dashedSamples.clear();
    row.areas.clear();
    row.polygons.clear();
    // A curve is drawn as a contour, which keeps the order of t.
    row.contour = true;
    if (row.restriction) {
        row.start.reset();
        row.end.reset();
        row.componentStarts = m_componentStarts;
        row.componentEnds = m_componentEnds;
        row.isolatedPoints = m_isolatedPoints;
    } else {
        const auto start = m_parametricSampler.startPoint();
        const auto end = m_parametricSampler.endPoint();
        row.start = start ? std::optional(canvasEndpoint(*start)) : std::nullopt;
        row.end = end ? std::optional(canvasEndpoint(*end)) : std::nullopt;
    }
    row.curveScale = samplingScale();
}

void PlotsWidget::finishParametricSampling(Row& row)
{
    if (row.restriction && row.restriction->searchDomain == PlotRestriction::SearchDomain::Default) {
        const char angle = m_evaluationState->context.angle;
        //: %1 is an interval such as 0 ≤ t ≤ 2π.
        setRowDomainHint(row, tr("Without an interval of its own, t runs over %1, one full turn of the angle unit.")
                                  .arg(PlotParametric::fullTurnText(angle)));
    }
    if (row.restriction && !row.restriction->error.isEmpty()) {
        finishSampling(row, QTextDocumentFragment::fromHtml(row.restriction->error).toPlainText(),
                       m_hasShownValue ? Shown::Found : Shown::None);
    } else if (row.restriction && row.restriction->limited) {
        if (m_hasShownValue) {
            finishSampling(row, tr("Some parts of the condition could not be resolved."), Shown::Found);
        } else {
            finishSampling(row, tr("The condition could not be resolved in the parameter interval."));
        }
    } else if (row.restriction && row.restriction->pieces.isEmpty()) {
        finishSampling(row, tr("The condition includes no points in the parameter interval."));
    } else if (!m_hasValue) {
        finishSampling(row, !m_sampleError.isEmpty() ? m_sampleError
                           : m_polarRow ? tr("This curve has no finite real points for θ in its interval.")
                                        : tr("This curve has no finite real points for t in its interval."));
    } else if (!m_hasShownValue) {
        const bool logX = m_samplingScales.x == PlotScale::Log10;
        const bool logY = m_samplingScales.y == PlotScale::Log10;
        finishSampling(row, logX && logY ? tr("The logarithmic axes show only values above 0.")
                           : logX         ? tr("The logarithmic X axis shows only values above 0.")
                                          : tr("The logarithmic Y axis shows only values above 0."));
    } else if (m_parametricSampler.precisionLimited() || m_restrictionPrecisionLimited) {
        finishSampling(row, tr("Plotting precision limits the detail in this view."), Shown::Found);
    } else if (m_parametricSampler.limited()) {
        finishSampling(row, tr("Sampling limit reached. Some curve details may be missing."), Shown::Found);
    } else {
        finishSampling(row);
    }
}

void PlotsWidget::limitEquationEvaluations()
{
    // Plan the rest of the pass with the time its evaluations took so far,
    // so that an equation that is slow to evaluate ends with bigger cells
    // instead of at the time limit. Values reused from earlier passes cost
    // almost nothing.
    constexpr qsizetype minEvaluations = 128;
    constexpr double timeShare = 0.8;
    const qint64 spentNs = m_sampleTimeNs - m_passStartTimeNs;
    if (m_passEvaluations < minEvaluations || spentNs <= 0)
        return;
    // Plan as if no later value came from the cache.
    const double limitNs = 1e6 * (m_roughPhase ? equationTimeLimitMs / roughEquationTimeShare : equationTimeLimitMs);
    const double remaining = timeShare * (limitNs - double(m_sampleTimeNs)) * double(m_passEvaluations) / double(spentNs);
    const qsizetype evaluations = qsizetype(qBound(0.0, remaining, 1e12));
    if (m_logicRow)
        m_logicSampler.setEvaluationLimit(m_logicSampler.evaluations() + evaluations);
    else
        m_implicitSampler.setEvaluationLimit(qMin(m_implicitSampler.evaluations() + evaluations,
            ImplicitPlotSampler::maxEvaluations(m_samplingSize.width(), m_samplingSize.height()) - m_radialAttempts));
}

PlotsWidget::ImplicitResult PlotsWidget::takeImplicitResult()
{
    if (m_radialResult)
        return std::move(*std::exchange(m_radialResult, std::nullopt));
    if (m_logicRow) {
        return {m_logicSampler.takeCurve(), m_logicSampler.takeDashedCurve(), m_logicSampler.takeAreas(),
                m_logicSampler.takePolygons()};
    }
    return {m_implicitSampler.takeCurve(), m_implicitSampler.takeDashedCurve(), m_implicitSampler.takeAreas(),
            m_implicitSampler.takePolygons()};
}

void PlotsWidget::clearImplicitResults()
{
    m_radialResult.reset();
    m_implicitSampler.takeCurve();
    m_implicitSampler.takeDashedCurve();
    m_implicitSampler.takeAreas();
    m_implicitSampler.takePolygons();
    m_logicSampler.takeCurve();
    m_logicSampler.takeDashedCurve();
    m_logicSampler.takeAreas();
    m_logicSampler.takePolygons();
}

bool PlotsWidget::implicitAtEnd() const
{
    return m_logicRow ? m_logicSampler.atEnd() : m_implicitSampler.atEnd();
}

bool PlotsWidget::implicitFound() const
{
    if (m_logicRow) {
        return !m_logicSampler.curve().isEmpty() || !m_logicSampler.dashedCurve().isEmpty()
            || !m_logicSampler.areas().isEmpty() || !m_logicSampler.polygons().isEmpty();
    }
    return !m_implicitSampler.curve().isEmpty() || !m_implicitSampler.dashedCurve().isEmpty()
        || !m_implicitSampler.areas().isEmpty() || !m_implicitSampler.polygons().isEmpty();
}

void PlotsWidget::finishSampling(Row& row, QString error)
{
    const Shown shown = error.isEmpty() ? Shown::Found : Shown::None;
    finishSampling(row, std::move(error), shown);
}

void PlotsWidget::finishSampling(Row& row, QString message, Shown shown)
{
    row.unresolved = !m_implicitRow && !m_parametricRow && shown == Shown::Found
        ? m_sampler.takeUnresolvedIntervals() : PlotSampler::UnresolvedIntervals{};
    ImplicitResult result = m_implicitRow ? takeImplicitResult()
        : m_parametricRow                 ? ImplicitResult{}
                                          : ImplicitResult{m_sampler.takeSamples(), {}, {}, {}};
    switch (shown) {
    case Shown::Found: {
        if (m_parametricRow) {
            showParametricCurve(row);
            break;
        }
        row.samples = std::move(result.curve);
        row.dashedSamples = std::move(result.dashedCurve);
        row.areas = std::move(result.areas);
        row.polygons = std::move(result.polygons);
        row.contour = m_implicitRow;
        row.traceKind = m_sampleKind;
        row.traceRevision = ++m_traceRevision;
        row.traceParameters.clear();
        row.start.reset();
        row.end.reset();
        row.componentStarts.clear();
        row.componentEnds.clear();
        row.isolatedPoints.clear();
        row.curveScale = {};
        break;
    }
    case Shown::Before:
        break;
    case Shown::None:
        row.samples.clear();
        row.traceRevision = 0;
        row.traceParameters.clear();
        row.dashedSamples.clear();
        row.areas.clear();
        row.polygons.clear();
        row.start.reset();
        row.end.reset();
        row.componentStarts.clear();
        row.componentEnds.clear();
        row.isolatedPoints.clear();
        row.curveScale = {};
        break;
    }
    row.fullSamplePass = shown == Shown::Found ? m_samplingPass : 0;
    m_samplingRow = false;
    m_curveProgress = false;
    ++m_rowIndex;
    if (shown == Shown::None)
        setRowMessage(row, std::move(message));
    else
        setRowMessage(row, {}, std::move(message));
    updateCurves();
}

void PlotsWidget::setRowMessage(Row& row, QString error, QString note)
{
    if (row.error == error && row.note == note)
        return;
    row.error = std::move(error);
    row.note = std::move(note);
    const QString& message = row.error.isEmpty() ? row.note : row.error;
    row.expression->setAccessibleDescription(message);
    updateRowToolTip(row);
    updateErrorMessage();
}

void PlotsWidget::setRowDomainHint(Row& row, QString hint)
{
    if (row.domainHint == hint)
        return;
    row.domainHint = std::move(hint);
    updateRowToolTip(row);
}

void PlotsWidget::updateRowToolTip(Row& row)
{
    // The message of the row, then the interval a curve uses by default.
    QStringList lines{row.error.isEmpty() ? row.note : row.error, row.domainHint};
    lines.removeAll(QString());
    row.expression->setToolTip(lines.join(u'\n'));
}

bool PlotsWidget::roughSamplesMatchFinerGrid()
{
    // A curve that changes faster than the rough grid can look smooth but
    // wrong there. Between rough samples that the pass did not refine, check
    // the midpoints of the full grid. They show the finest detail of the full
    // pass, which reuses them.
    const QRectF graph = m_canvas->graphRect();
    if (graph.height() <= 0)
        return false;
    const double tolerance = 2 * m_samplingView.height() / graph.height();
    // Rough grid intervals that the sampler did not split.
    const QVector<QPointF>& samples = m_sampler.samples();
    const double spacing = m_sampler.gridStep() / 2;
    const auto hidden = [&](double a, double b) {
        return (a > m_samplingView.yMax + tolerance && b > m_samplingView.yMax + tolerance)
            || (a < m_samplingView.yMin - tolerance && b < m_samplingView.yMin - tolerance);
    };
    QVector<qsizetype> candidates;
    for (qsizetype i = 1; i < samples.size(); ++i) {
        const QPointF& a = samples.at(i - 1);
        const QPointF& b = samples.at(i);
        if (b.x() - a.x() == spacing && a.x() >= m_samplingView.xMin && b.x() <= m_samplingView.xMax
            && std::isfinite(a.y()) && std::isfinite(b.y()) && !hidden(a.y(), b.y())) {
            candidates.append(i);
        }
    }
    if (candidates.isEmpty())
        return false;

    constexpr qsizetype maxChecks = 32;
    const qsizetype checks = qMin(maxChecks, candidates.size());
    for (qsizetype k = 0; k < checks; ++k) {
        const qsizetype i = candidates.at((2 * k + 1) * candidates.size() / (2 * checks));
        const QPointF a = samples.at(i - 1);
        const QPointF b = samples.at(i);
        const double quarter = (b.x() - a.x()) / 4;
        const std::optional<double> finer = sampleAt(k % 2 ? b.x() - quarter : a.x() + quarter);
        if (!finer || !std::isfinite(*finer) || *finer < qMin(a.y(), b.y()) - tolerance
            || *finer > qMax(a.y(), b.y()) + tolerance) {
            return false;
        }
    }
    return true;
}

void PlotsWidget::finishRoughSampling(Row& row, bool completed)
{
    // The rough pass of an equation uses the grid of the full pass, so it
    // only lacks detail.
    if (completed && m_hasShownValue && (m_implicitRow || roughSamplesMatchFinerGrid())) {
        // The full pass reaches these values too, so an earlier error is out
        // of date. Only its time limit can still stop it.
        ImplicitResult result
            = m_implicitRow ? takeImplicitResult() : ImplicitResult{m_sampler.takeSamples(), {}, {}, {}};
        row.samples = std::move(result.curve);
        row.dashedSamples = std::move(result.dashedCurve);
        row.areas = std::move(result.areas);
        row.polygons = std::move(result.polygons);
        row.contour = m_implicitRow;
        row.traceKind = m_sampleKind;
        row.traceRevision = ++m_traceRevision;
        row.traceParameters.clear();
        row.curveScale = {};
        setRowMessage(row, {});
        updateCurves();
    }
    row.roughTimeNs = m_sampleTimeNs;
    m_sampler.takeSamples();
    clearImplicitResults();
    m_samplingRow = false;
    ++m_rowIndex;
}

void PlotsWidget::selectCurve(QWidget* focus)
{
    const auto selected = std::find_if(m_expressions.cbegin(), m_expressions.cend(),
        [focus](const Row& row) { return row.expression == focus; });
    if (!m_restoring && selected != m_expressions.cend() && m_lastExpression != selected->expression) {
        m_lastExpression = selected->expression;
        emit focusedExpressionChanged();
    }
    const int style = selected == m_expressions.cend() ? -1 : selected->style;
    if (style != m_selectedStyle) {
        m_selectedStyle = style;
        updateErrorMessage();
        updateCurves();
    }
}

void PlotsWidget::updateErrorMessage()
{
    // Errors come before notes, and the selected row before the others.
    // While an expression box has focus, only its own row has a message.
    QString message;
    for (QString Row::*field : {&Row::error, &Row::note}) {
        const Row* messageRow = nullptr;
        for (const Row& row : std::as_const(m_expressions)) {
            if ((row.*field).isEmpty() || (m_selectedStyle >= 0 && row.style != m_selectedStyle))
                continue;
            if (!messageRow || row.style == m_selectedStyle)
                messageRow = &row;
        }
        if (messageRow) {
            message = messageRow->*field;
            break;
        }
    }
    if (message.isEmpty() && m_fitUncertain)
        message = tr("Fit Curves could not find the full extent. Some parts may be out of view.");
    if (message.isEmpty())
        message = gridNote();
    if (m_errorMessage->text() != message) {
        m_errorMessage->setText(message);
        m_errorMessage->setVisible(!message.isEmpty());
        m_errorMessage->setToolTip(message);
    }
}

QString PlotsWidget::gridNote() const
{
    return m_canvas->polarGridSuspended() ? tr("Polar grid requires linear axes.") : QString();
}

void PlotsWidget::updateCurves()
{
    QVector<PlotCanvas::Curve> curves;
    for (const Row& row : std::as_const(m_expressions)) {
        if (row.visible->isChecked() && drawsSomething(row)) {
            curves.append({row.style, row.samples, row.contour, row.areas, row.polygons, row.color, row.fillOpacity,
                           row.lineWidth, row.dashedSamples, row.directionArrows,
                           row.startPoint ? row.start : std::nullopt, row.endPoint ? row.end : std::nullopt,
                           row.startPoint ? row.componentStarts : QVector<PlotCanvas::Endpoint>(),
                           row.endPoint ? row.componentEnds : QVector<PlotCanvas::Endpoint>(), bool(row.restriction),
                           row.isolatedPoints});
        }
    }
    m_canvas->setCurves(std::move(curves), m_selectedStyle);
    syncTrace();
    if (m_intersectionButton->isChecked())
        syncIntersectionLabels();
}

std::optional<PlotTrace::Result> PlotsWidget::evaluateTrace(const Row& row, const PlotTrace::View& view,
    const PlotTrace::Hit& hit, QDeadlineTimer deadline, std::optional<QPointF> pointer)
{
    if (!m_sourceEvaluator || !m_evaluationState || !canTrace(row) || deadline.hasExpired())
        return std::nullopt;
    ScopedEvaluationContext scopedContext(*Settings::instance());
    scopedContext.apply(m_evaluationState->context);
    if (!m_traceEvaluator || row.style != m_traceEvaluatorStyle) {
        const PlotEquation equation = parseRow(row);
        m_traceEvaluator = std::make_unique<PlotTrace::Expression>(equation, *m_sourceEvaluator,
                                                                  allowedPlotFunctions(), m_evaluationState->context.angle);
        m_traceEvaluatorStyle = row.style;
    }
    return m_traceEvaluator->refine(traceGeometry(row), view, hit, deadline, pointer);
}

void PlotsWidget::startIntersections()
{
    if (!m_intersectionButton->isChecked() || !m_sourceEvaluator || !m_evaluationState
        || samplingPending() || m_intersectionSearch) {
        return;
    }
    m_restartIntersections = !isVisible() || samplingDeferred();
    if (m_restartIntersections)
        return;

    QVector<PlotIntersections::Curve> curves;
    for (const Row& row : std::as_const(m_expressions)) {
        if (!canTrace(row) || row.fullSamplePass != m_samplingPass)
            continue;
        const auto equation = parseRow(row);
        const bool equalityRegion = equation.kind == PlotEquation::Kind::Implicit
            && !equation.inequality() && !equation.hasLogic() && (!row.areas.isEmpty() || !row.polygons.isEmpty());
        curves.append({row.style, equation, row.samples, row.dashedSamples, row.traceParameters,
                       row.unresolved, equalityRegion, row.restriction});
    }
    if (curves.isEmpty())
        return;

    m_intersectionSearch = std::make_unique<PlotIntersections::Search>(
        traceView(), std::move(curves), *m_sourceEvaluator, allowedPlotFunctions(),
        m_evaluationState->context.angle, PlotIntersections::Limits{}, m_intersections,
        PlotIntersections::Axes::Include);
    m_intersectionTimer.start(0);
}

void PlotsWidget::advanceIntersections()
{
    if (!m_intersectionSearch || !m_sourceEvaluator || !m_evaluationState)
        return;
    if (samplingDeferred()) {
        cancelIntersections();
        m_restartIntersections = true;
        return;
    }

    bool done;
    {
        ScopedEvaluationContext scopedContext(*Settings::instance());
        scopedContext.apply(m_evaluationState->context);
        done = m_intersectionSearch->advance(QDeadlineTimer(PlotIntersections::sliceMs, Qt::PreciseTimer));
    }
    // Most slices find nothing new, and painting takes time from the search.
    if (m_intersectionSearch->takeChanges()) {
        m_intersections = m_intersectionSearch->points();
        m_canvas->setIntersections(m_intersections);
    }
    m_intersectionNotices = m_intersectionSearch->notices();
    updateIntersectionMessage();
    if (done)
        m_intersectionSearch.reset();
    else
        m_intersectionTimer.start(0);
}
