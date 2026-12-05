// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotswidget.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/settings.h"
#include "core/sessionhistory.h"
#include "gui/dockliststyle.h"
#include "gui/editorcompletion.h"
#include "gui/editorutils.h"
#include "gui/oklchutils.h"
#include "gui/themeappearance.h"
#include "gui/themedlineedit.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QJsonObject>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QStandardItemModel>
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
        "arcsin arccos arctan erf erfc erfi gamma lngamma round roundeven trunc").split(QLatin1Char(' '));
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
    using QDoubleSpinBox::QDoubleSpinBox;

protected:
    QString textFromValue(double value) const override
    {
        const char format = value != 0 && qAbs(value) < 1e-9 ? 'g' : 'f';
        return locale().toString(value, format, QLocale::FloatingPointShortest);
    }
};

class PlotExpressionEdit : public ThemedLineEdit {
    static constexpr int FunctionColumn = 1;

public:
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
            auto* marker = new QStandardItem(QStringLiteral("f"));
            marker->setFont(markerFont);
            marker->setTextAlignment(Qt::AlignCenter);
            const Function* function = FunctionRepo::instance()->find(entry.second);
            m_completionModel->appendRow({marker, new QStandardItem(entry.second),
                                          new QStandardItem(function ? function->name() : QString())});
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

    void insertCompletion(const QString& name)
    {
        const QScopedValueRollback inserting(m_insertingCompletion, true);
        const QString source = text();
        const auto [start, end] = completionSpan(source);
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
    QCompleter* m_completer;
    QStandardItemModel* m_completionModel;
    bool m_insertingCompletion = false;
};

class PlotRemoveButton : public QToolButton {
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

constexpr int sampleTimeLimitMs = 20;
constexpr int curveTimeLimitMs = 1000;
constexpr int samplePrecisionDigits = 32;
constexpr int sampleIntervals = 768;
constexpr int maxIntervalRefinements = 12;
// Leaves a gap at a jump far narrower than a pixel. Each level costs two
// samples, and a curve can have a jump in most intervals.
constexpr int maxJumpRefinements = 8;
// A new curve is first sampled on a grid this many times coarser, so it shows
// sooner. The full pass reuses those values, which lie on its own grid.
constexpr int roughStepFactor = 4;
// Well above the samples of a typical pass, which refines each interval at
// most maxIntervalRefinements times near poles and maxJumpRefinements times
// near jumps.
constexpr qsizetype maxCachedSamples = 1 << 16;
// Changes this small next to the values are rounding noise, not jumps.
constexpr double minJumpRelativeChange = 1e-9;
// Across a jump, an interval half as wide still changes this much as its
// parent. Continuous functions change less, even with a vertical tangent
// like cbrt(x), which keeps about 79 % per halving.
constexpr double minJumpChangeKept = 0.99;
constexpr int visibleFunctionRows = 5;

bool mayCrossPole(double left, double middle, double right)
{
    // At a pole the samples on either side have opposite signs, but the
    // midpoint moves farther from zero on its branch before the sign flips.
    return ((left < 0 && right > 0) || (left > 0 && right < 0))
        && (middle < qMin(left, right) || middle > qMax(left, right));
}

bool mayJump(double left, double middle, double right)
{
    // Across a jump, nearly all of the change is in one half of the interval.
    const double change = qAbs(right - left);
    return change > minJumpRelativeChange * qMax(qAbs(left), qAbs(right))
        && (qAbs(middle - left) < change / 4 || qAbs(right - middle) < change / 4);
}

}

struct PlotsWidget::EvaluationState {
    SymbolContext symbols;
    EvaluationContext context;
    Settings::NumberFormatStyle numberFormat;
    char radix;

    bool matches(const Evaluator& evaluator, const EvaluationContext& current,
                 const Settings& settings) const
    {
        return symbols.sharesStorageWith(evaluator.symbolContext())
            && context.angle == current.angle && context.complexOn == current.complexOn
            && context.unit == current.unit && context.round == current.round
            && numberFormat == settings.numberFormatStyle && radix == settings.radixCharacter();
    }
};

PlotsWidget::PlotsWidget(QWidget* parent)
    : QWidget(parent)
    , m_canvas(new PlotCanvas(this))
    , m_functions(new QGroupBox(tr("Functions"), this))
    , m_scroll(new QScrollArea(m_functions))
    , m_rows(new QWidget(m_scroll))
    , m_rowsLayout(new QVBoxLayout(m_rows))
    , m_add(new QPushButton(m_functions))
    , m_reset(new QPushButton(this))
    , m_axisRange(new QPushButton(this))
    , m_gridLabel(new QLabel(this))
    , m_grid(new QComboBox(this))
    , m_errorMessage(new QLabel(m_functions))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    layout->addWidget(m_canvas, 1);
    layout->addWidget(m_functions);
    auto* functionsLayout = new QVBoxLayout(m_functions);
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
    functionsLayout->addWidget(m_scroll);
    functionsLayout->addWidget(m_add, 0, Qt::AlignLeading);
    auto* messageArea = new QWidget(m_functions);
    auto* messageLayout = new QHBoxLayout(messageArea);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLayout->addWidget(m_errorMessage);
    m_errorMessage->setObjectName(QStringLiteral("plotExpressionError"));
    m_errorMessage->setTextFormat(Qt::PlainText);
    m_errorMessage->setAlignment(Qt::AlignLeading | Qt::AlignTop);
    m_errorMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    // Keep the graph in place as messages appear and clear.
    messageArea->setFixedHeight(m_errorMessage->fontMetrics().lineSpacing());
    functionsLayout->addWidget(messageArea);

    auto* tools = new QHBoxLayout;
    tools->addWidget(m_reset);
    tools->addWidget(m_axisRange);
    tools->addStretch();
    tools->addWidget(m_gridLabel);
    tools->addWidget(m_grid);
    layout->addLayout(tools);
    m_add->setText(tr("Add Expression"));
    m_add->setObjectName(QStringLiteral("plotAddExpression"));
    m_reset->setText(tr("Reset View"));
    m_axisRange->setText(tr("Axis Range…"));
    m_axisRange->setObjectName(QStringLiteral("plotAxisRange"));

    m_gridLabel->setText(tr("Grid"));
    m_gridLabel->setBuddy(m_grid);
    m_grid->setObjectName(QStringLiteral("plotGrid"));
    m_grid->addItem(tr("None"), int(Settings::PlotsGridNone));
    m_grid->addItem(tr("Cartesian"), int(Settings::PlotsGridCartesian));
    m_grid->setCurrentIndex(m_grid->findData(int(Settings::instance()->plotsGrid)));
    m_canvas->setGrid(Settings::instance()->plotsGrid);
    connect(m_grid, &QComboBox::currentIndexChanged, this, [this]() {
        const auto grid = static_cast<Settings::PlotsGrid>(m_grid->currentData().toInt());
        Settings::instance()->plotsGrid = grid;
        m_canvas->setGrid(grid);
    });
    connect(m_add, &QPushButton::clicked, this, [this]() { addExpression(true); });
    connect(qApp, &QApplication::focusChanged, this,
            [this](QWidget*, QWidget* focus) { selectCurve(focus); });
    connect(m_canvas, &PlotCanvas::colorsChanged, this, [this]() {
        for (Row& row : m_expressions)
            configureRow(row);
    });
    connect(m_reset, &QPushButton::clicked, this, [this]() { m_canvas->setRange({}); });
    connect(m_axisRange, &QPushButton::clicked, this, &PlotsWidget::showAxisRangeDialog);
    connect(m_canvas, &PlotCanvas::viewChanged, this, [this]() {
        const PlotRange current = m_canvas->range();
        // Most samples of a new view are cached, so curves can follow a drag.
        if (current.xMin != m_samplingRange.xMin || current.xMax != m_samplingRange.xMax)
            scheduleSampling(0);
        emit viewChanged();
    });
    m_samplingTimer.setSingleShot(true);
    connect(&m_samplingTimer, &QTimer::timeout, this, &PlotsWidget::sampleNextBatch);
    addExpression(false);
    setTabOrder(m_add, m_reset);
    setTabOrder(m_reset, m_axisRange);
    setTabOrder(m_axisRange, m_grid);
}

PlotsWidget::~PlotsWidget()
{
    // Destroying the focused child can emit focusChanged after our rows are gone.
    QObject::disconnect(qApp, &QApplication::focusChanged, this, nullptr);
}

QJsonArray PlotsWidget::expressions() const
{
    QJsonArray result;
    for (const Row& row : m_expressions) {
        if (!row.expression->text().trimmed().isEmpty()) {
            result.append(QJsonObject{
                {QStringLiteral("expression"), row.expression->text()},
                {QStringLiteral("visible"), row.visible->isChecked()}
            });
        }
    }
    return result;
}

QJsonObject PlotsWidget::viewState() const
{
    return m_canvas->viewState();
}

void PlotsWidget::restoreState(const QJsonArray& expressions, const QJsonObject& view)
{
    const QSignalBlocker noSaveDuringRestore(m_canvas);
    m_canvas->restoreViewState(view);
    QList<Row> previousRows;
    previousRows.swap(m_expressions);
    for (const Row& row : previousRows)
        delete row.widget;
    m_nextStyle = 0;
    m_selectedStyle = -1;
    for (const QJsonValue& value : expressions) {
        const QJsonObject row = value.toObject();
        const QString text = row.value(QStringLiteral("expression")).toString();
        if (!text.trimmed().isEmpty())
            addExpression(false, text, row.value(QStringLiteral("visible")).toBool(true));
    }
    if (m_expressions.isEmpty())
        addExpression(false);
    updateCurves();
    updateErrorMessage();
    scheduleSampling();
}

void PlotsWidget::setEvaluator(Evaluator* evaluator, char angleUnit)
{
    const bool sessionChanged = m_sourceEvaluator != evaluator || (m_evaluator && !evaluator);
    m_sourceEvaluator = evaluator;
    setEnabled(evaluator != nullptr);
    if (sessionChanged) {
        for (Row& row : m_expressions) {
            row.samples.clear();
            row.error.clear();
            row.expression->setAccessibleDescription({});
            row.expression->setToolTip({});
        }
        updateCurves();
        updateErrorMessage();
    }
    if (!evaluator) {
        m_evaluator.reset();
        m_evaluationState.reset();
        scheduleSampling();
        return;
    }

    const Settings& settings = *Settings::instance();
    EvaluationContext context = EvaluationContext::fromSettings(settings);
    context.angle = angleUnit;
    if (!sessionChanged && m_evaluationState
        && m_evaluationState->matches(*evaluator, context, settings)) {
        resumeSampling();
        return;
    }

    if (!m_evaluator)
        m_evaluator = std::make_unique<Evaluator>(allowedPlotFunctions());
    clearSampleCaches();
    // Plots are kept in app settings, so they must not depend on one session.
    m_evaluator->copyGlobalSymbolContextFrom(*evaluator);
    m_evaluationState = std::make_unique<EvaluationState>(EvaluationState{
        evaluator->symbolContext(), context, settings.numberFormatStyle, settings.radixCharacter()
    });
    scheduleSampling();
}

void PlotsWidget::resumeSampling()
{
    if (m_evaluator && !m_samplingTimer.isActive() && samplingPending()
        && !DockListStyle::shouldDeferPopulation(this)) {
        m_samplingTimer.start(0);
    }
}

void PlotsWidget::addExpression(bool focus, const QString& text, bool enabled)
{
    auto* widget = new QWidget(m_rows);
    auto* layout = new QGridLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto* visible = new QCheckBox(widget);
    visible->setObjectName(QStringLiteral("plotCurveVisible"));
    visible->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    visible->setChecked(enabled);
    auto* swatch = new QLabel(widget);
    swatch->setAlignment(Qt::AlignCenter);
    swatch->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    auto* equals = new QLabel(QStringLiteral("y ") + MathDsl::Equals, widget);
    auto* expression = new PlotExpressionEdit(widget);
    expression->setObjectName(QStringLiteral("plotExpression"));
    expression->setText(text);
    auto* remove = new PlotRemoveButton(widget);
    remove->setAutoRaise(true);
    remove->setText(QStringLiteral("×"));
    layout->addWidget(visible, 0, 0);
    layout->addWidget(swatch, 0, 1);
    layout->addWidget(equals, 0, 2);
    layout->addWidget(expression, 0, 3, 1, 1);
    layout->addWidget(remove, 0, 4);
    layout->setColumnStretch(3, 1);

    setTabOrder(m_expressions.isEmpty() ? static_cast<QWidget*>(m_canvas) : m_expressions.last().remove,
                visible);
    setTabOrder(visible, expression);
    setTabOrder(expression, remove);
    setTabOrder(remove, m_add);
    m_rowsLayout->addWidget(widget);
    m_expressions.append({widget, visible, swatch, expression, remove, {}, m_nextStyle++, {}});
    configureRow(m_expressions.last());
    fitExpressionList();
    emit expressionRowAdded();

    connect(expression, &QLineEdit::textChanged, this, [this, widget]() {
        for (Row& row : m_expressions) {
            if (row.widget == widget) {
                row.samples.clear();
                row.cache.clear();
                break;
            }
        }
        updateCurves();
        scheduleSampling();
        emit expressionsChanged();
    });
    connect(visible, &QCheckBox::toggled, this, [this]() {
        updateCurves();
        scheduleSampling();
        emit expressionsChanged();
    });
    connect(remove, &QToolButton::clicked, this, [this, widget]() { removeExpression(widget); });
    if (focus) {
        expression->setFocus();
        if (m_expressions.size() > visibleFunctionRows) {
            QTimer::singleShot(0, widget, [this]() {
                // Commit the new content height before scrolling to its last row.
                m_rowsLayout->activate();
                QScrollBar* bar = m_scroll->verticalScrollBar();
                bar->setValue(bar->maximum());
            });
        }
    }
}

void PlotsWidget::removeExpression(QWidget* widget)
{
    const auto row = std::find_if(m_expressions.begin(), m_expressions.end(),
                                  [widget](const Row& row) { return row.widget == widget; });
    m_expressions.erase(row);
    m_rowsLayout->removeWidget(widget);
    widget->hide();
    widget->deleteLater();
    if (m_expressions.isEmpty())
        addExpression(true);
    else
        m_expressions.first().expression->setFocus();
    fitExpressionList();
    updateCurves();
    updateErrorMessage();
    scheduleSampling();
    emit expressionsChanged();
}

void PlotsWidget::configureRow(Row& row)
{
    const int number = row.style + 1;
    row.visible->setAccessibleName(tr("Show expression %1").arg(number));
    row.visible->setToolTip(tr("Show or hide this curve"));
    row.expression->setAccessibleName(tr("Expression %1").arg(number));
    row.expression->setPlaceholderText(tr("Enter an expression in x"));
    row.remove->setAccessibleName(tr("Remove expression %1").arg(number));
    row.remove->setToolTip(tr("Remove expression"));

    const QSize size(12, 12);
    const qreal scale = devicePixelRatioF();
    QPixmap swatch(size * scale);
    swatch.setDevicePixelRatio(scale);
    swatch.fill(Qt::transparent);
    QPainter painter(&swatch);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(PlotCanvas::curvePen(row.style, m_canvas->palette()).color());
    painter.drawEllipse(QPointF(size.width() / 2.0, size.height() / 2.0), 6, 6);
    row.swatch->setPixmap(swatch);
}

void PlotsWidget::fitExpressionList()
{
    const int count = qMin(visibleFunctionRows, m_expressions.size());
    int height = qMax(0, count - 1) * m_rowsLayout->spacing();
    for (int i = 0; i < count; ++i)
        height += m_expressions.at(i).widget->sizeHint().height();
    m_scroll->setFixedHeight(height);
}

void PlotsWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        m_functions->setTitle(tr("Functions"));
        m_add->setText(tr("Add Expression"));
        m_reset->setText(tr("Reset View"));
        m_axisRange->setText(tr("Axis Range…"));
        m_gridLabel->setText(tr("Grid"));
        m_grid->setItemText(m_grid->findData(int(Settings::PlotsGridNone)), tr("None"));
        m_grid->setItemText(m_grid->findData(int(Settings::PlotsGridCartesian)), tr("Cartesian"));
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
    if (watched == m_rows && event->type() == QEvent::LayoutRequest)
        fitExpressionList();
    return QWidget::eventFilter(watched, event);
}

void PlotsWidget::showAxisRangeDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Plot Range"));
    dialog.setPalette(palette());
    auto* layout = new QGridLayout(&dialog);
    auto* minimum = new QLabel(tr("Minimum"), &dialog);
    auto* maximum = new QLabel(tr("Maximum"), &dialog);
    layout->addWidget(minimum, 0, 1);
    layout->addWidget(maximum, 0, 2);
    layout->addWidget(new QLabel(tr("X axis"), &dialog), 1, 0);
    layout->addWidget(new QLabel(tr("Y axis"), &dialog), 2, 0);

    PlotRange range = m_canvas->range();
    const QLocale locale = plotLocale();
    const auto addBound = [&](const QString& name, const QString& objectName, double value, double span,
                              int row, int column) {
        auto* field = new PlotBoundSpinBox(&dialog);
        field->setLocale(locale);
        // Keep the precision of small ranges reached by zooming.
        field->setDecimals(std::numeric_limits<double>::max_exponent10 + std::numeric_limits<double>::digits10);
        field->setRange(-PlotRange::AxisLimit, PlotRange::AxisLimit);
        field->setSingleStep(std::pow(10.0, std::floor(std::log10(span / 10))));
        field->setKeyboardTracking(false);
        field->setValue(value);
        field->setAccessibleName(name);
        field->setObjectName(objectName);
        field->setMinimumWidth(field->sizeHint().width()
                               + field->fontMetrics().horizontalAdvance(QStringLiteral(".000000")));
        layout->addWidget(field, row, column);
        return field;
    };
    auto* xMin = addBound(tr("X minimum"), QStringLiteral("plotXMin"), range.xMin, range.width(), 1, 1);
    auto* xMax = addBound(tr("X maximum"), QStringLiteral("plotXMax"), range.xMax, range.width(), 1, 2);
    auto* yMin = addBound(tr("Y minimum"), QStringLiteral("plotYMin"), range.yMin, range.height(), 2, 1);
    auto* yMax = addBound(tr("Y maximum"), QStringLiteral("plotYMax"), range.yMax, range.height(), 2, 2);
    auto* error = new QLabel(&dialog);
    error->setObjectName(QStringLiteral("plotRangeError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error, 3, 0, 1, 3);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons, 4, 0, 1, 3);

    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        const auto readAxis = [&](QDoubleSpinBox* low, QDoubleSpinBox* high, double& min, double& max,
                                  const QString& invalidRange) {
            low->interpretText();
            high->interpretText();
            min = low->value();
            max = high->value();
            if (PlotRange::validAxis(min, max))
                return true;
            error->setText(invalidRange);
            error->show();
            low->setFocus();
            return false;
        };
        if (readAxis(xMin, xMax, range.xMin, range.xMax,
                     tr("The X maximum must be at least %1 above the minimum.")
                         .arg(locale.toString(PlotRange::MinimumAxisSpan)))
            && readAxis(yMin, yMax, range.yMin, range.yMax,
                        tr("The Y maximum must be at least %1 above the minimum.")
                            .arg(locale.toString(PlotRange::MinimumAxisSpan)))) {
            dialog.accept();
        }
    });
    xMin->setFocus();
    xMin->selectAll();
    if (dialog.exec() == QDialog::Accepted)
        m_canvas->setRange(range);
}

void PlotsWidget::scheduleSampling(int delayMs)
{
    m_pendingSamples.clear();
    m_pendingIntervals.clear();
    m_samplingRow = false;
    m_rowIndex = 0;
    m_roughPhase = true;
    for (Row& row : m_expressions)
        row.roughTimeNs = 0;
    ++m_samplingPass;
    m_samplingRange = m_canvas->range();
    if (m_evaluator && !DockListStyle::shouldDeferPopulation(this))
        m_samplingTimer.start(delayMs);
    else
        m_samplingTimer.stop();
}

void PlotsWidget::clearSampleCaches()
{
    for (Row& row : m_expressions)
        row.cache.clear();
}

bool PlotsWidget::samplingPending() const
{
    return m_roughPhase || m_rowIndex < m_expressions.size();
}

bool PlotsWidget::beginSampling(Row& row)
{
    // The rough pass only previews curves that show nothing yet. Errors and
    // the other curves wait for the full pass.
    const auto skip = [this, &row](const QString& error = QString()) {
        if (m_roughPhase)
            ++m_rowIndex;
        else
            finishSampling(row, error);
        return false;
    };
    if (m_roughPhase && !row.samples.isEmpty())
        return skip();
    const QString text = row.expression->text().trimmed();
    if (!row.visible->isChecked() || text.isEmpty() || Evaluator::isCommentOnlyExpression(text))
        return skip();

    const QString expression = m_evaluator->autoFix(text, Evaluator::ImplicitFunctionArgument::Disabled);
    const Tokens tokens = m_evaluator->scan(expression.section(MathDsl::CommentSep, 0, 0));
    if (tokens.size() == 1 && tokens.at(0).isIdentifier()) {
        const QString name = tokens.at(0).text();
        if (!m_evaluator->hasVariable(name)
            && (FunctionRepo::instance()->find(name) || m_evaluator->hasUserFunction(name))) {
            return skip(tr("Enter a function argument, such as x."));
        }
    }
    if (std::any_of(tokens.cbegin(), tokens.cend(), [](const Token& token) {
            return token.asOperator() == Token::Assignment;
        })) {
        return skip(tr("Enter an expression without an assignment."));
    }
    m_evaluator->setExpression(expression);
    // Anchor samples to the X axis. A small pan changes which points are
    // visible without moving the points or changing their distance to poles.
    const double targetStep = m_samplingRange.width() / sampleIntervals;
    m_sampleStep = std::exp2(std::floor(std::log2(targetStep) + 1e-10));
    if (m_roughPhase)
        m_sampleStep *= roughStepFactor;
    m_sampleIndex = std::floor(m_samplingRange.xMin / m_sampleStep);
    m_lastSampleIndex = std::ceil(m_samplingRange.xMax / m_sampleStep);
    m_pendingSamples.reserve(2 * sampleIntervals + 1);
    m_sampleError.clear();
    m_hasValue = false;
    m_samplingRow = true;
    // The time limit of a curve covers its rough pass too.
    m_sampleTimeNs = m_roughPhase ? 0 : std::exchange(row.roughTimeNs, 0);
    return true;
}

std::optional<PlotsWidget::CachedSample> PlotsWidget::evaluateAt(double x)
{
    QElapsedTimer sampleTime;
    sampleTime.start();
    m_evaluator->setVariable(QStringLiteral("x"),
                             Quantity(HNumber(QByteArray::number(x, 'g', 17).constData())),
                             Variable::BuiltIn);
    m_evaluator->setTimeLimit(QDeadlineTimer(sampleTimeLimitMs));
    const Quantity result = [this]() {
        const HMath::ScopedWorkingPrecision precision(samplePrecisionDigits);
        return m_evaluator->evalNoAssign();
    }();
    m_sampleTimeNs += sampleTime.nsecsElapsed();
    if (m_evaluator->stoppedForTimeLimit() || m_sampleTimeNs / 1000000 >= curveTimeLimitMs)
        return std::nullopt;

    const QString error = m_evaluator->error();
    if (error.isEmpty() && !result.isCollection() && !result.isSymbolic() && !result.isNan()
        && result.isDimensionless() && result.isReal()) {
        const QString value = HMath::format(result.numericValue().real,
            HNumber::Format::Scientific() + HNumber::Format::Precision(16));
        bool ok;
        const double converted = value.toDouble(&ok);
        if (ok && std::isfinite(converted))
            return CachedSample{converted, {}, m_samplingPass};
    }
    return CachedSample{std::numeric_limits<double>::quiet_NaN(), error, m_samplingPass};
}

std::optional<QPointF> PlotsWidget::sampleAt(double x)
{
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

    const bool inRange = x >= m_samplingRange.xMin && x <= m_samplingRange.xMax;
    if (std::isfinite(sample->y)) {
        m_hasValue = m_hasValue || inRange;
        return QPointF(x, sample->y);
    }
    if (inRange && m_sampleError.isEmpty() && !sample->error.isEmpty())
        m_sampleError = QTextDocumentFragment::fromHtml(sample->error).toPlainText();
    return QPointF(x, std::numeric_limits<double>::quiet_NaN());
}

bool PlotsWidget::sampleInterval()
{
    if (m_pendingIntervals.isEmpty()) {
        if (m_pendingSamples.isEmpty()) {
            const auto left = sampleAt(qMax(-std::numeric_limits<double>::max(), m_sampleIndex * m_sampleStep));
            if (!left)
                return false;
            m_pendingSamples.append(*left);
        }
        ++m_sampleIndex;
        const auto right = sampleAt(qMin(std::numeric_limits<double>::max(), m_sampleIndex * m_sampleStep));
        if (!right)
            return false;
        m_pendingIntervals.append({m_pendingSamples.last(), *right});
        m_refinements = 0;
        m_jumpRefinements = 0;
    }

    const SampleInterval interval = m_pendingIntervals.takeLast();
    const double midpointX = interval.left.x() + (interval.right.x() - interval.left.x()) / 2;
    const auto middle = sampleAt(midpointX);
    if (!middle)
        return false;

    const double left = interval.left.y();
    const double right = interval.right.y();
    const int finiteCount =
        int(std::isfinite(left)) + int(std::isfinite(middle->y())) + int(std::isfinite(right));
    const bool crossesPole = finiteCount == 3 && mayCrossPole(left, middle->y(), right);
    const bool mixedDomain = finiteCount > 0 && finiteCount < 3;
    const bool jumpCandidate = finiteCount == 3 && !crossesPole && mayJump(left, middle->y(), right);
    const double change = qAbs(right - left);
    // Jumps have their own limit, so steep curves next to a pole do not use
    // up the refinements that find the pole.
    int& refinements = jumpCandidate ? m_jumpRefinements : m_refinements;
    const int maxRefinements = jumpCandidate ? maxJumpRefinements : maxIntervalRefinements;
    if ((crossesPole || mixedDomain || jumpCandidate) && refinements < maxRefinements
        && midpointX > interval.left.x() && midpointX < interval.right.x()) {
        m_pendingIntervals.append({*middle, interval.right, change});
        m_pendingIntervals.append({interval.left, *middle, change});
        ++refinements;
        return true;
    }

    // Keep the two branches separate if the final interval still crosses a
    // pole. Do the same at a jump, whose size stays the same as the interval
    // shrinks, so that no vertical line joins the two sides.
    const bool jumps = jumpCandidate && change >= minJumpChangeKept * interval.parentChange;
    m_pendingSamples.append(crossesPole || jumps
        ? QPointF(midpointX, std::numeric_limits<double>::quiet_NaN()) : *middle);
    m_pendingSamples.append(interval.right);
    return true;
}

void PlotsWidget::sampleNextBatch()
{
    if (!m_evaluator || DockListStyle::shouldDeferPopulation(this))
        return;

    ScopedEvaluationContext scopedContext(*Settings::instance());
    scopedContext.apply(m_evaluationState->context);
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

        const bool sampled = m_sampleIndex >= m_lastSampleIndex && m_pendingIntervals.isEmpty();
        if (m_roughPhase) {
            if (sampled || !sampleInterval())
                finishRoughSampling(row, sampled);
        } else if (sampled) {
            // Keep only the values this view used.
            row.cache.removeIf([pass = m_samplingPass](QHash<double, CachedSample>::iterator entry) {
                return entry->pass != pass;
            });
            const QString noValues = m_sampleError.isEmpty()
                ? tr("No finite real values in this range.") : m_sampleError;
            finishSampling(row, m_hasValue ? QString() : noValues);
        } else if (!sampleInterval()) {
            // Start over next time, so the same view keeps the same result.
            row.cache.clear();
            finishSampling(row, tr("This expression takes too long to plot."));
        }
    }

    if (samplingPending())
        m_samplingTimer.start(0);
}

void PlotsWidget::finishSampling(Row& row, QString error)
{
    if (error.isEmpty())
        row.samples = std::move(m_pendingSamples);
    else
        row.samples.clear();
    m_pendingSamples.clear();
    m_pendingIntervals.clear();
    m_samplingRow = false;
    ++m_rowIndex;
    setRowError(row, std::move(error));
    updateCurves();
}

void PlotsWidget::setRowError(Row& row, QString error)
{
    if (row.error == error)
        return;
    row.error = std::move(error);
    row.expression->setAccessibleDescription(row.error);
    row.expression->setToolTip(row.error.isEmpty() ? QString() :
                               QStringLiteral("<qt>%1</qt>").arg(row.error.toHtmlEscaped()));
    updateErrorMessage();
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
    const double tolerance = 2 * m_samplingRange.height() / graph.height();
    const double spacing = 2 * m_sampleStep / roughStepFactor;
    const auto hidden = [&](double a, double b) {
        return (a > m_samplingRange.yMax + tolerance && b > m_samplingRange.yMax + tolerance)
            || (a < m_samplingRange.yMin - tolerance && b < m_samplingRange.yMin - tolerance);
    };
    QVector<qsizetype> candidates;
    for (qsizetype i = 1; i < m_pendingSamples.size(); ++i) {
        const QPointF& a = m_pendingSamples.at(i - 1);
        const QPointF& b = m_pendingSamples.at(i);
        if (b.x() - a.x() == spacing && a.x() >= m_samplingRange.xMin && b.x() <= m_samplingRange.xMax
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
        const QPointF a = m_pendingSamples.at(i - 1);
        const QPointF b = m_pendingSamples.at(i);
        const double quarter = (b.x() - a.x()) / 4;
        const std::optional<QPointF> finer = sampleAt(k % 2 ? b.x() - quarter : a.x() + quarter);
        if (!finer || !std::isfinite(finer->y()) || finer->y() < qMin(a.y(), b.y()) - tolerance
            || finer->y() > qMax(a.y(), b.y()) + tolerance) {
            return false;
        }
    }
    return true;
}

void PlotsWidget::finishRoughSampling(Row& row, bool completed)
{
    if (completed && m_hasValue && roughSamplesMatchFinerGrid()) {
        // The full pass reaches these values too, so an earlier error is out
        // of date. Only its time limit can still stop it.
        row.samples = std::move(m_pendingSamples);
        setRowError(row, {});
        updateCurves();
    }
    row.roughTimeNs = m_sampleTimeNs;
    m_pendingSamples.clear();
    m_pendingIntervals.clear();
    m_samplingRow = false;
    ++m_rowIndex;
}

void PlotsWidget::selectCurve(QWidget* focus)
{
    const auto selected = std::find_if(m_expressions.cbegin(), m_expressions.cend(),
        [focus](const Row& row) { return row.expression == focus; });
    const int style = selected == m_expressions.cend() ? -1 : selected->style;
    if (style != m_selectedStyle) {
        m_selectedStyle = style;
        updateErrorMessage();
        updateCurves();
    }
}

void PlotsWidget::updateErrorMessage()
{
    const Row* messageRow = nullptr;
    for (const Row& row : std::as_const(m_expressions)) {
        if (row.error.isEmpty())
            continue;
        if (!messageRow || row.style == m_selectedStyle)
            messageRow = &row;
    }

    const QString message = messageRow ? messageRow->error : QString();
    if (m_errorMessage->text() != message) {
        m_errorMessage->setText(message);
        m_errorMessage->setToolTip(message.isEmpty() ? QString() :
                                 QStringLiteral("<qt>%1</qt>").arg(message.toHtmlEscaped()));
    }
}

void PlotsWidget::updateCurves()
{
    QVector<PlotCanvas::Curve> curves;
    for (const Row& row : std::as_const(m_expressions)) {
        if (row.visible->isChecked() && !row.samples.isEmpty())
            curves.append({row.style, row.samples});
    }
    m_canvas->setCurves(std::move(curves), m_selectedStyle);
}
