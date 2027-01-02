// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorlivepreview.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "gui/editor/editor.h"
#include "gui/editor/editorutils.h"
#include "gui/editor/functiontooltiputils.h"
#include "gui/display/resultlineformatutils.h"

#include <QDeadlineTimer>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextLayout>
#include <QToolTip>

#include <algorithm>

static bool isOperatorOnlyIncompleteInput(const QString& expression)
{
    const QString trimmed = expression.trimmed();
    if (trimmed.isEmpty())
        return false;

    bool sawOperator = false;
    for (int i = 0; i < trimmed.size(); ++i) {
        const QChar ch = trimmed.at(i);
        if (ch.isSpace())
            continue;
        if (ch == MathDsl::AddOp || MathDsl::isSubtractionOperatorAlias(ch)) {
            sawOperator = true;
            continue;
        }
        return false;
    }

    return sawOperator;
}

static QString withoutSpaces(QString text)
{
    text.removeIf([](QChar ch) { return ch.isSpace(); });
    return text;
}

// True if inserting one piece of text anywhere in the old text gives the new one.
static bool isInsertionInto(const QString& oldText, const QString& newText)
{
    if (oldText.isEmpty() || newText.size() < oldText.size())
        return false;
    const auto prefix = std::mismatch(oldText.cbegin(), oldText.cend(), newText.cbegin()).first - oldText.cbegin();
    return QStringView(newText).endsWith(QStringView(oldText).sliced(prefix));
}

static QString formattedLiveResultWithAlternatives(const Quantity& quantity,
                                                   const QString& expression,
                                                   const QString& interpretedExpression,
                                                   const QString& sourceExpression = QString(),
                                                   const Evaluator* evaluator = nullptr)
{
    const QString source = sourceExpression.isEmpty() ? expression : sourceExpression;
    const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        source,
        interpretedExpression,
        quantity,
        false,
        true,
        evaluator,
        true);
    QStringList escapedLines;
    const QString exactPrefix = ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals);
    for (const QString& line : lines) {
        const QString markedLine = line.startsWith(MathDsl::Approximate) ? line : exactPrefix + line;
        escapedLines.append(markedLine.toHtmlEscaped());
    }
    return escapedLines.join(QStringLiteral("<br/>"));
}

namespace {

// A live result runs on every key press, so a slow calculation such as a
// numerical integral must give up instead of blocking the editor.
constexpr int kLiveResultTimeLimitMs = 100;

class LiveResultTimeLimit {
public:
    explicit LiveResultTimeLimit(Evaluator* evaluator)
        : m_evaluator(evaluator)
    {
        m_evaluator->setTimeLimit(QDeadlineTimer(kLiveResultTimeLimitMs));
    }
    ~LiveResultTimeLimit() { m_evaluator->setTimeLimit(QDeadlineTimer(QDeadlineTimer::Forever)); }

private:
    Q_DISABLE_COPY(LiveResultTimeLimit)
    Evaluator* m_evaluator;
};

}

void Editor::connectLivePreview()
{
    connect(this, &Editor::selectionChanged, this, &Editor::checkSelectionAutoCalc);
    connect(this, &Editor::textChanged, this, [this]() {
        m_livePreview->dismissed = false;
        if (text().trimmed().isEmpty()) {
            m_livePreview->quantity.reset();
            m_livePreview->clearLastResult();
        }
        if (!m_livePreview->hoveredUnitAmbiguity.isEmpty()
            && QToolTip::text() == m_livePreview->hoveredUnitAmbiguity) {
            QToolTip::hideText();
        }
        m_livePreview->hoveredUnitAmbiguity.clear();
    });
    connect(this, &Editor::textChanged, this, &Editor::checkAutoCalc);
}

bool Editor::viewportEvent(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const QTextBlock block = cursorForPosition(help->pos()).block();
        const QPointF point = help->pos() - blockBoundingGeometry(block).translated(contentOffset()).topLeft();
        const QTextLayout* layout = block.layout();
        for (int i = 0; layout && i < layout->lineCount(); ++i) {
            const QTextLine line = layout->lineAt(i);
            if (!line.naturalTextRect().contains(point))
                continue;
            const int position = line.xToCursor(point.x(), QTextLine::CursorOnCharacter);
            for (const auto& range : layout->formats()) {
                if (position < range.start || position >= range.start + range.length)
                    continue;
                const QString tip = range.format.toolTip();
                if (!tip.isEmpty()) {
                    m_livePreview->hoveredUnitAmbiguity = tip;
                    QToolTip::showText(help->globalPos(), tip, viewport());
                    return true;
                }
            }
        }
    }
    return QPlainTextEdit::viewportEvent(event);
}

void Editor::clearLivePreviewTimeout()
{
    m_livePreview->timedOutExpression.clear();
}

void Editor::refreshAutoCalc()
{
    m_livePreview->timedOutExpression.clear();
    // Changed settings can give the same text another result.
    m_livePreview->clearLastResult();
    if (m_livePreview->enabled) {
      if (!textCursor().selectedText().isEmpty())
          checkSelectionAutoCalc();
      else
          checkAutoCalc();
    }
}

void Editor::dismissCurrentAutoCalc()
{
    m_livePreview->dismissed = true;
}

const Quantity* Editor::liveQuantity() const
{
    return m_livePreview->quantity ? &*m_livePreview->quantity : nullptr;
}

void Editor::setLiveQuantity(const Quantity& quantity)
{
    m_livePreview->quantity = quantity;
}

QString Editor::errorWithLastResult(const QString& error, const QString& separator) const
{
    if (!m_livePreview->enabled || m_livePreview->lastResultMarkup.isEmpty()
        || !isInsertionInto(m_livePreview->lastResultText, withoutSpaces(text()))) {
        return QString();
    }
    return QStringLiteral("<a name=\"%1\">").arg(QLatin1String(kLastResultAnchor))
        + m_livePreview->lastResultMarkup + QStringLiteral("</a>") + separator
        + (Qt::mightBeRichText(error) ? error : error.toHtmlEscaped());
}

bool Editor::isAutoCalcEnabled() const
{
    return m_livePreview->enabled;
}

void Editor::setAutoCalcEnabled(bool enable)
{
    m_livePreview->enabled = enable;
}

void Editor::checkAutoCalc()
{
    if (m_livePreview->mouseSelectionInProgress)
        return;
    if (m_livePreview->dismissed)
        return;

    if (m_livePreview->enabled)
        autoCalc();
}

void Editor::checkSelectionAutoCalc()
{
    // Let an empty selection dismiss the preview during a mouse gesture.
    if (m_livePreview->mouseSelectionInProgress && textCursor().hasSelection())
        return;

    if (m_livePreview->enabled)
        autoCalcSelection();
}

void Editor::autoCalc()
{
    if (!m_livePreview->enabled || m_evaluator->isRunningLongTask())
        return;

    const auto str = m_evaluator->autoFix(text());
    if (str.isEmpty())
        return;

    const auto showResult = [this](const QString& markup, const Quantity& quantity) {
        m_livePreview->lastResultMarkup = markup;
        m_livePreview->lastResultText = withoutSpaces(text());
        emit autoCalcMessageAvailable(markup, AutoCalcMessageKind::CurrentResult);
        setLiveQuantity(quantity);
        emit autoCalcQuantityAvailable(quantity);
    };
    const auto showError = [this](const QString& error, const QString& separator) {
        const QString message = errorWithLastResult(error, separator);
        if (message.isEmpty())
            emit autoCalcMessageAvailable(error);
        else
            emit autoCalcMessageAvailable(message, AutoCalcMessageKind::ErrorWithLastResult);
    };
    const QString inlineSeparator = QStringLiteral(" · ");

    const LiveResultTimeLimit timeLimit(m_evaluator);
    const auto showTooSlow = [this]() {
        emit autoCalcMessageAvailable(
            tr("Current result:<br/>Press Enter to calculate. This takes too long to show while typing."),
            AutoCalcMessageKind::CurrentResult);
    };
    // A comment does not change the result, so typing one after a calculation
    // that took too long does not try it again.
    const auto evaluateLive = [this](const QString& expression, Quantity& quantity) {
        const QString calculation = expression.section(MathDsl::CommentSep, 0, 0).trimmed();
        if (!m_livePreview->timedOutExpression.isEmpty() && calculation == m_livePreview->timedOutExpression)
            return false;
        // Same reason as above, do not update "ans".
        m_evaluator->setExpression(expression, Evaluator::ExpressionInput::CalculatorEditor);
        quantity = m_evaluator->evalNoAssign();
        if (!m_evaluator->stoppedForTimeLimit())
            return true;
        m_livePreview->timedOutExpression = calculation;
        return false;
    };
    Quantity quantity;
    if (!evaluateLive(str, quantity)) {
        showTooSlow();
        return;
    }

    if (m_evaluator->error().isEmpty()) {
        QString interpretedExpr = m_evaluator->interpretedExpression();
        if (quantity.isNan() && (m_evaluator->isUserFunctionAssign()
            || m_evaluator->isUserDefinitionDelete()
            || Evaluator::isCommentOnlyExpression(str))) {
            // Result is not available for user function assignment, del and
            // comment-only expressions.
            emit autoCalcDisabled();
        } else {
            const auto formatted =
                formattedLiveResultWithAlternatives(
                    quantity, str, interpretedExpr, text(), m_evaluator);
            showResult(formatted, quantity);
        }
    } else {
        if (m_evaluator->hasBareUnitAmbiguity()) {
            showError(m_evaluator->error(), inlineSeparator);
            return;
        }
        if (isOperatorOnlyIncompleteInput(str)) {
            emit autoCalcDisabled();
            return;
        }

        const QString usageTooltip = FunctionTooltipUtils::activeFunctionUsageTooltip(
            m_evaluator,
            text(),
            textCursor().position()
        );
        if (usageTooltip.isEmpty()) {
            QString baseExpression;
            if (EditorUtils::expressionWithoutIgnorableTrailingToken(str, &baseExpression)) {
                Quantity baseQuantity;
                if (!evaluateLive(baseExpression, baseQuantity)) {
                    showTooSlow();
                    return;
                }
                if (m_evaluator->error().isEmpty()) {
                    const QString interpretedExpr = m_evaluator->interpretedExpression();
                    if (baseQuantity.isNan() && (m_evaluator->isUserFunctionAssign()
                        || m_evaluator->isUserDefinitionDelete()
                        || Evaluator::isCommentOnlyExpression(baseExpression))) {
                        emit autoCalcDisabled();
                    } else {
                        const auto formatted =
                            formattedLiveResultWithAlternatives(
                                baseQuantity, baseExpression, interpretedExpr, text(), m_evaluator);
                        showResult(formatted, baseQuantity);
                    }
                    return;
                }
            }
        }
        if (usageTooltip.isEmpty())
            showError(m_evaluator->error(), inlineSeparator);
        else
            showError(usageTooltip, QStringLiteral("<br/>"));
    }
}

void Editor::autoCalcSelection(const QString& custom)
{
    if (!m_livePreview->enabled || m_evaluator->isRunningLongTask())
        return;

    const QString rawSelection = custom.isNull() ? textCursor().selectedText() : custom;
    if (rawSelection.contains(RegExpPatterns::lineBreak())) {
        emit autoCalcDisabled();
        return;
    }

    auto str = rawSelection;
    str = m_evaluator->autoFix(str);
    if (str.isEmpty()) {
        emit autoCalcDisabled();
        return;
    }

    // Same reason as above, do not update "ans".
    m_evaluator->setExpression(str, Evaluator::ExpressionInput::CalculatorEditor);
    const LiveResultTimeLimit timeLimit(m_evaluator);
    const auto showTooSlow = [this]() {
        emit autoCalcMessageAvailable(tr("Selection result: too slow to calculate here"));
    };
    auto quantity = m_evaluator->evalNoAssign();
    if (m_evaluator->stoppedForTimeLimit()) {
        showTooSlow();
        return;
    }

    if (m_evaluator->error().isEmpty()) {
        const QString interpretedExpr = m_evaluator->interpretedExpression();
        if (quantity.isNan() && (m_evaluator->isUserFunctionAssign()
            || m_evaluator->isUserDefinitionDelete()
            || Evaluator::isCommentOnlyExpression(str))) {
            // Result is not available for user function assignment, del and
            // comment-only expressions.
            auto message = tr("Selection result: n/a");
            emit autoCalcMessageAvailable(message);
        } else {
            const auto formatted =
                formattedLiveResultWithAlternatives(
                    quantity, str, interpretedExpr, rawSelection, m_evaluator);
            auto message = tr("Selection result:<br/>%1").arg(formatted);
            emit autoCalcMessageAvailable(message, AutoCalcMessageKind::SelectionResult);
            setLiveQuantity(quantity);
            emit autoCalcQuantityAvailable(quantity);
        }
    } else {
        if (m_evaluator->hasBareUnitAmbiguity()) {
            emit autoCalcMessageAvailable(m_evaluator->error());
            return;
        }
        if (isOperatorOnlyIncompleteInput(str)) {
            emit autoCalcDisabled();
            return;
        }

        QString baseExpression;
        if (EditorUtils::expressionWithoutIgnorableTrailingToken(str, &baseExpression)) {
            m_evaluator->setExpression(baseExpression, Evaluator::ExpressionInput::CalculatorEditor);
            const auto baseQuantity = m_evaluator->evalNoAssign();
            if (m_evaluator->stoppedForTimeLimit()) {
                showTooSlow();
                return;
            }
            if (m_evaluator->error().isEmpty()) {
                const QString interpretedExpr = m_evaluator->interpretedExpression();
                if (baseQuantity.isNan() && (m_evaluator->isUserFunctionAssign()
                    || m_evaluator->isUserDefinitionDelete()
                    || Evaluator::isCommentOnlyExpression(baseExpression))) {
                    auto message = tr("Selection result: n/a");
                    emit autoCalcMessageAvailable(message);
                } else {
                    const auto formatted =
                        formattedLiveResultWithAlternatives(
                            baseQuantity, baseExpression, interpretedExpr, rawSelection, m_evaluator);
                    auto message = tr("Selection result:<br/>%1").arg(formatted);
                    emit autoCalcMessageAvailable(message, AutoCalcMessageKind::SelectionResult);
                    setLiveQuantity(baseQuantity);
                    emit autoCalcQuantityAvailable(baseQuantity);
                }
                return;
            }
        }
        auto message = tr("Selection result: %1").arg(m_evaluator->error());
        emit autoCalcMessageAvailable(message);
    }
}

void Editor::stopAutoCalc()
{
    emit autoCalcDisabled();
}

void Editor::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_livePreview->mouseSelectionInProgress = true;
        m_livePreview->dismissed = true;
    }

    QPlainTextEdit::mousePressEvent(event);
}

void Editor::mouseReleaseEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseReleaseEvent(event);

    if (event->button() != Qt::LeftButton)
        return;

    m_livePreview->mouseSelectionInProgress = false;
    if (textCursor().hasSelection())
        checkSelectionAutoCalc();
}
