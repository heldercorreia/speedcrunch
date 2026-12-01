// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor.h"
#include "gui/constantcompletion.h"
#include "gui/editorcompletion.h"

#include "gui/startupappearance.h"
#include "gui/displayformatutils.h"
#include "gui/editorutils.h"
#include "gui/functiontooltiputils.h"
#include "gui/oklchutils.h"
#include "gui/resultlineformatutils.h"
#include "gui/syntaxhighlighter.h"
#include "gui/tooltipstyleutils.h"
#include "gui/uiconfig.h"
#include "core/evaluator.h"
#include "core/numberformatter.h"
#include "core/regexpatterns.h"
#include "core/settings.h"
#include "core/session.h"
#include "core/unicodechars.h"
#include "core/units.h"
#include "core/mathdsl.h"

#include <QApplication>
#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QFrame>
#include <QInputMethodEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QResizeEvent>
#include <QTimer>
#include <QTextBlock>
#include <QTextLayout>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <utility>

constexpr int kEditorOuterLeft = UiConfig::ModernEditorHorizontalMargin;
constexpr int kEditorOuterTop = UiConfig::ModernEditorTopMargin;
constexpr int kEditorOuterRight = UiConfig::ModernEditorHorizontalMargin;
constexpr int kEditorOuterBottom = UiConfig::ModernEditorBottomMargin;
constexpr int kEditorHorizontalPadding = UiConfig::ModernEditorHorizontalPadding;
constexpr int kEditorVerticalPadding = UiConfig::ModernEditorVerticalPadding;
constexpr int kEditorRadius = UiConfig::ModernEditorCornerRadius;
constexpr int kEditorCursorWidth = 2;
constexpr int kEditorDocumentMargin = 2;
constexpr int kClassicEditorHorizontalPadding = UiConfig::ClassicTextInset - kEditorDocumentMargin;

using EditorUtils::hasOnlyWhitespaceToLeft;
using EditorUtils::isAfterBinarySubtraction;
using EditorUtils::isAnyAdditionOperator;
using EditorUtils::isAnyMultiplicationOperator;
using EditorUtils::isCaretOperatorAlias;
using EditorUtils::isInsideCommentFromQuestionMark;
using EditorUtils::isInsideUnmatchedSquareBracketContext;
using EditorUtils::isValidUnitExponentBase;
using EditorUtils::normalizeExpressionTypedInEditor;
using EditorUtils::normalizeTypedTextForSquareBracketContext;
using EditorUtils::previousNonSpaceChar;
using EditorUtils::previousNonSpaceIndex;
using EditorUtils::textContainsOnlyAdditionAliases;
using EditorUtils::textContainsOnlyCaretOperators;
using EditorUtils::textContainsOnlySubtractionAliases;

static int editorVerticalDecorationHeight()
{
    if (Settings::instance()->editorDisplayStyle == Settings::EditorDisplayClassic)
        return 2 * (kEditorDocumentMargin + UiConfig::ClassicEditorVerticalPadding)
            + UiConfig::OutlineStrokeWidth;
    return kEditorOuterTop + kEditorOuterBottom + 2 * kEditorVerticalPadding
           + 2 * kEditorDocumentMargin + 2 * UiConfig::OutlineStrokeWidth;
}

static int editorLineHeight(const QFont& font)
{
    // QPlainTextEdit advances each line by a whole-pixel height. Integer font
    // metrics can round down and leave too little space below the text.
    return int(std::ceil(QFontMetricsF(font).height()));
}

static QColor editorFillColorForThemeBackground(const QColor& background)
{
    const int factor = 115;
    return background.lightnessF() < 0.5
        ? background.lighter(factor)
        : background.darker(factor);
}

static void moveCursorToEnd(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    cursor.movePosition(QTextCursor::EndOfBlock);
    editor->setTextCursor(cursor);
}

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
    for (const QString& line : lines)
        escapedLines.append(line.toHtmlEscaped());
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

Editor::Editor(QWidget* parent)
    : QPlainTextEdit(parent)
{
    m_ownedSession.reset(new Session);
    m_session = m_ownedSession.get();
    m_evaluator = m_session->evaluator();
    m_currentHistoryIndex = 0;
    m_isAutoCompletionEnabled = true;
    m_completion = new EditorCompletion(this);
    m_constantCompletion = 0;
    m_completionTimer = new QTimer(this);
    m_isAutoCalcEnabled = true;
    m_highlighter = new SyntaxHighlighter(this, true);
    updateMatchedParenthesisColors();
    m_matchingTimer = new QTimer(this);
    m_cursorBlinkTimer = new QTimer(this);
    m_cursorBlinkingEnabled = Settings::instance()->cursorBlinking;
    m_customCursorVisible = true;
    m_historyArrowNavigationEnabled = true;
    refreshKeyBindings();

    setViewportMargins(0, 0, 0, 0);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setTabChangesFocus(true);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAnywhere);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setCursorWidth(kEditorCursorWidth);
    setAttribute(Qt::WA_StyledBackground, true);
    viewport()->setObjectName(QStringLiteral("editorViewport"));
    viewport()->setAutoFillBackground(false);
    document()->setDocumentMargin(kEditorDocumentMargin);

    m_cursorBlinkTimer->setSingleShot(false);
    connect(m_cursorBlinkTimer, &QTimer::timeout, this, [this]() {
        m_themedCursorVisible = !m_themedCursorVisible;
        viewport()->update(themedCursorRect());
    });
    connect(m_completion, &EditorCompletion::selectedCompletion,
            this, &Editor::autoComplete);
    connect(m_completionTimer, SIGNAL(timeout()), SLOT(triggerAutoComplete()));
    connect(m_matchingTimer, SIGNAL(timeout()), SLOT(doMatchingPar()));
    connect(this, &Editor::selectionChanged, this, &Editor::checkSelectionAutoCalc);
    connect(this, &Editor::textChanged, this, [this]() { m_currentAutoCalcDismissed = false; });
    connect(this, &Editor::textChanged, this, &Editor::checkAutoCalc);
    connect(this, &Editor::textChanged, this, &Editor::checkAutoComplete);
    connect(this, &Editor::textChanged, this, &Editor::checkMatching);
    connect(this, &Editor::textChanged, this, &Editor::showThemedCursorAndRestartBlink);
    connect(this, &Editor::cursorPositionChanged, this, &Editor::updateHeightAndEnsureCursorVisible);
    connect(this, &Editor::cursorPositionChanged, this, &Editor::showThemedCursorAndRestartBlink);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this](const QSizeF&) { updateHeightAndEnsureCursorVisible(); });

    adjustSize();
    updateHeightAndEnsureCursorVisible();
}

Editor::~Editor() = default;

void Editor::setSession(Session* session)
{
    if (session == nullptr) {
        if (!m_ownedSession)
            m_ownedSession.reset(new Session);
        session = m_ownedSession.get();
    }

    m_session = session;
    m_evaluator = m_session->evaluator();
    {
        // Rebinding the highlighter changes formatting, not the expression.
        const QSignalBlocker blocker(this);
        m_highlighter->setEvaluator(m_evaluator);
    }
    updateHistory();
}

void Editor::refreshAutoCalc()
{
    m_tooSlowLiveCalculation.clear();
    if (m_isAutoCalcEnabled) {
      if (!textCursor().selectedText().isEmpty())
          checkSelectionAutoCalc();
      else
          checkAutoCalc();
    }
}

QString Editor::text() const
{
    return toPlainText();
}

void Editor::dismissCurrentAutoCalc()
{
    m_currentAutoCalcDismissed = true;
}

void Editor::setText(const QString& text)
{
    setPlainText(Settings::instance()->automaticInputAdjustments ? normalizeExpressionTypedInEditor(text) : text);
    updateHeightAndEnsureCursorVisible();
}

QString Editor::historyExpressionForInput(const QString& text)
{
    if (Settings::instance()->automaticInputAdjustments)
        return text;

    // Older entries can contain adjustments made before the option was disabled.
    const int commentPos = text.indexOf(MathDsl::CommentSep);
    const QString expression = Evaluator::expandSuperscriptPowers(
        commentPos >= 0 ? text.left(commentPos) : text);
    QString raw;
    raw.reserve(expression.size());
    for (QChar ch : expression) {
        if (MathDsl::isMultiplicationOperator(ch) || MathDsl::isMultiplicationOperatorAlias(ch))
            raw += MathDsl::MulOpAl1;
        else if (MathDsl::isDivisionOperatorAlias(ch) || ch == UnicodeChars::BigSolidus)
            raw += MathDsl::DivOp;
        else if (MathDsl::isSubtractionOperatorAlias(ch))
            raw += MathDsl::SubOpAl1;
        else if (ch == MathDsl::TransOp)
            raw += QStringLiteral("->");
        else
            raw += ch;
    }
    return commentPos >= 0 ? raw + text.mid(commentPos) : raw;
}

char Editor::radixChar() const
{
    return Settings::instance()->radixCharacter();
}

int Editor::cursorPosition() const
{
    return textCursor().position();
}

void Editor::setCursorPosition(int position)
{
    QTextCursor cursor = textCursor();
    cursor.setPosition(position);
    setTextCursor(cursor);
}

void Editor::doSetTextCursor(const QTextCursor& cursor)
{
    // An edit block delays Qt's layout update. Automatic rewrites can move
    // past the old line ends before it finishes, so refresh the block before
    // Qt tries to scroll the new cursor into view.
    if (m_inputEditInProgress)
        cursor.block().clearLayout();
    QPlainTextEdit::doSetTextCursor(cursor);
}

QSize Editor::sizeHint() const
{
    ensurePolished();
    const QFontMetrics metrics = fontMetrics();
    const int width = metrics.horizontalAdvance('x') * 10;
    const int height = editorLineHeight(font()) + editorVerticalDecorationHeight();
    return QSize(width, height);
}

void Editor::clearHistory()
{
    m_history.clear();
    m_currentHistoryIndex = 0;
}

bool Editor::isAutoCalcEnabled() const
{
    return m_isAutoCalcEnabled;
}

void Editor::setAutoCalcEnabled(bool enable)
{
    m_isAutoCalcEnabled = enable;
}

void Editor::setCustomCursorVisible(bool visible)
{
    setCursorWidth(visible ? kEditorCursorWidth : 0);

    if (m_customCursorVisible == visible)
        return;

    m_customCursorVisible = visible;
    if (visible)
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
    viewport()->update();
}

void Editor::setCursorBlinkingEnabled(bool enabled)
{
    if (m_cursorBlinkingEnabled == enabled)
        return;
    m_cursorBlinkingEnabled = enabled;
    if (hasFocus() || m_completion->isVisible())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

void Editor::showThemedCursorAndRestartBlink()
{
    m_themedCursorVisible = true;
    if (shouldPaintThemedCursor() && m_cursorBlinkingEnabled) {
        const int cursorFlashTime = QApplication::cursorFlashTime();
        const int blinkInterval = cursorFlashTime > 0 ? qMax(1, cursorFlashTime / 2) : 500;
        m_cursorBlinkTimer->start(blinkInterval);
    } else {
        m_cursorBlinkTimer->stop();
    }
    viewport()->update(themedCursorRect());
}

void Editor::hideThemedCursorAndStopBlink()
{
    m_cursorBlinkTimer->stop();
    m_themedCursorVisible = false;
    viewport()->update(themedCursorRect());
}

bool Editor::shouldPaintThemedCursor() const
{
    return m_customCursorVisible && m_themePrimaryColor.isValid();
}

QRect Editor::themedCursorRect() const
{
    const QRect nativeRect = cursorRect();
    if (!nativeRect.isValid() || nativeRect.height() <= 0)
        return QRect();

    return QRect(nativeRect.x() + (nativeRect.width() - kEditorCursorWidth) / 2,
                 nativeRect.y(),
                 kEditorCursorWidth,
                 nativeRect.height());
}

void Editor::setHistoryArrowNavigationEnabled(bool enabled)
{
    m_historyArrowNavigationEnabled = enabled;
    updateHistoryKeyBindings();
}

void Editor::checkMatching()
{
    if (!Settings::instance()->syntaxHighlighting)
        return;

    m_matchingTimer->stop();
    m_matchingTimer->setSingleShot(true);
    m_matchingTimer->start();
}

void Editor::checkAutoCalc()
{
    if (m_mouseSelectionInProgress)
        return;
    if (m_currentAutoCalcDismissed)
        return;

    if (m_isAutoCalcEnabled)
        autoCalc();
}

void Editor::doMatchingPar()
{
    // Clear previous.
    setExtraSelections(QList<QTextEdit::ExtraSelection>());

    if (!Settings::instance()->syntaxHighlighting)
        return;

    doMatchingLeft();
    doMatchingRight();
}

void Editor::checkSelectionAutoCalc()
{
    if (m_mouseSelectionInProgress)
        return;

    if (m_isAutoCalcEnabled)
        autoCalcSelection();
}

void Editor::doMatchingLeft()
{
    const int currentPosition = textCursor().position();
    if (currentPosition <= 0)
        return;
    const QString currentText = text();
    const int closePos = currentPosition - 1;
    if (closePos < 0 || closePos >= currentText.size())
        return;

    const auto isOpen = [](QChar ch) {
        return ch == MathDsl::GroupStart || ch == MathDsl::UnitStart || ch == MathDsl::ListStart;
    };
    const auto isClose = [](QChar ch) {
        return ch == MathDsl::GroupEnd || ch == MathDsl::UnitEnd || ch == MathDsl::ListEnd;
    };
    const auto matchingOpen = [](QChar ch) {
        if (ch == MathDsl::GroupEnd) return MathDsl::GroupStart;
        if (ch == MathDsl::UnitEnd) return MathDsl::UnitStart;
        if (ch == MathDsl::ListEnd) return MathDsl::ListStart;
        return QChar();
    };

    const QChar closing = currentText.at(closePos);
    if (!isClose(closing))
        return;

    QVector<QChar> expectedOpenStack;
    expectedOpenStack.append(matchingOpen(closing));
    int matchPos = -1;
    for (int i = closePos - 1; i >= 0; --i) {
        const QChar ch = currentText.at(i);
        if (isClose(ch)) {
            expectedOpenStack.append(matchingOpen(ch));
            continue;
        }
        if (!isOpen(ch))
            continue;
        if (expectedOpenStack.isEmpty())
            break;
        if (ch == expectedOpenStack.last()) {
            expectedOpenStack.removeLast();
            if (expectedOpenStack.isEmpty()) {
                matchPos = i;
                break;
            }
        } else {
            break;
        }
    }

    if (matchPos < 0)
        return;

    QTextEdit::ExtraSelection hilite1;
    hilite1.cursor = textCursor();
    hilite1.cursor.setPosition(matchPos);
    hilite1.cursor.setPosition(matchPos + 1, QTextCursor::KeepAnchor);
    hilite1.format = matchedParenthesisFormat();

    QTextEdit::ExtraSelection hilite2;
    hilite2.cursor = textCursor();
    hilite2.cursor.setPosition(closePos);
    hilite2.cursor.setPosition(closePos + 1, QTextCursor::KeepAnchor);
    hilite2.format = hilite1.format;

    QList<QTextEdit::ExtraSelection> extras;
    extras << hilite1;
    extras << hilite2;
    setExtraSelections(extras);
}

void Editor::doMatchingRight()
{
    const int currentPosition = textCursor().position();
    const QString currentText = text();
    if (currentPosition < 0 || currentPosition >= currentText.size())
        return;
    const auto isOpen = [](QChar ch) {
        return ch == MathDsl::GroupStart || ch == MathDsl::UnitStart || ch == MathDsl::ListStart;
    };
    const auto isClose = [](QChar ch) {
        return ch == MathDsl::GroupEnd || ch == MathDsl::UnitEnd || ch == MathDsl::ListEnd;
    };
    const auto matchingClose = [](QChar ch) {
        if (ch == MathDsl::GroupStart) return MathDsl::GroupEnd;
        if (ch == MathDsl::UnitStart) return MathDsl::UnitEnd;
        if (ch == MathDsl::ListStart) return MathDsl::ListEnd;
        return QChar();
    };

    const int openPos = currentPosition;
    const QChar opening = currentText.at(openPos);
    if (!isOpen(opening))
        return;

    QVector<QChar> expectedCloseStack;
    expectedCloseStack.append(matchingClose(opening));
    int matchPos = -1;
    for (int i = openPos + 1; i < currentText.size(); ++i) {
        const QChar ch = currentText.at(i);
        if (isOpen(ch)) {
            expectedCloseStack.append(matchingClose(ch));
            continue;
        }
        if (!isClose(ch))
            continue;
        if (expectedCloseStack.isEmpty())
            break;
        if (ch == expectedCloseStack.last()) {
            expectedCloseStack.removeLast();
            if (expectedCloseStack.isEmpty()) {
                matchPos = i;
                break;
            }
        } else {
            break;
        }
    }

    if (matchPos < 0)
        return;

    QTextEdit::ExtraSelection hilite1;
    hilite1.cursor = textCursor();
    hilite1.cursor.setPosition(matchPos);
    hilite1.cursor.setPosition(matchPos + 1, QTextCursor::KeepAnchor);
    hilite1.format = matchedParenthesisFormat();

    QTextEdit::ExtraSelection hilite2;
    hilite2.cursor = textCursor();
    hilite2.cursor.setPosition(openPos);
    hilite2.cursor.setPosition(openPos + 1, QTextCursor::KeepAnchor);
    hilite2.format = hilite1.format;

    QList<QTextEdit::ExtraSelection> extras;
    extras << hilite1;
    extras << hilite2;
    setExtraSelections(extras);
}


void Editor::autoCalc()
{
    if (!m_isAutoCalcEnabled)
        return;

    const auto str = m_evaluator->autoFix(text());
    if (str.isEmpty())
        return;

    const LiveResultTimeLimit timeLimit(m_evaluator);
    const auto showTooSlow = [this]() {
        emit autoCalcMessageAvailable(
            tr("Current result:<br/>Press Enter to calculate. This takes too long to show while typing."));
    };
    // A comment does not change the result, so typing one after a calculation
    // that took too long does not try it again.
    const auto evaluateLive = [this](const QString& expression, Quantity& quantity) {
        const QString calculation = expression.section(MathDsl::CommentSep, 0, 0).trimmed();
        if (!m_tooSlowLiveCalculation.isEmpty() && calculation == m_tooSlowLiveCalculation)
            return false;
        // Same reason as above, do not update "ans".
        m_evaluator->setExpression(expression);
        quantity = m_evaluator->evalNoAssign();
        if (!m_evaluator->stoppedForTimeLimit())
            return true;
        m_tooSlowLiveCalculation = calculation;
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
            || Evaluator::isCommentOnlyExpression(str))) {
            // Result is not available for user function assignment and
            // comment-only expressions.
            emit autoCalcDisabled();
        } else {
            const auto formatted =
                formattedLiveResultWithAlternatives(
                    quantity, str, interpretedExpr, text(), m_evaluator);
            auto message = tr("Current result:<br/>%1").arg(formatted);
            emit autoCalcMessageAvailable(message);
            emit autoCalcQuantityAvailable(quantity);
        }
    } else {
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
                        || Evaluator::isCommentOnlyExpression(baseExpression))) {
                        emit autoCalcDisabled();
                    } else {
                        const auto formatted =
                            formattedLiveResultWithAlternatives(
                                baseQuantity, baseExpression, interpretedExpr, text(), m_evaluator);
                        auto message = tr("Current result:<br/>%1").arg(formatted);
                        emit autoCalcMessageAvailable(message);
                        emit autoCalcQuantityAvailable(baseQuantity);
                    }
                    return;
                }
            }
        }
        emit autoCalcMessageAvailable(
            usageTooltip.isEmpty() ? m_evaluator->error() : usageTooltip
        );
    }
}

void Editor::increaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() + 1;
    if (newSize > 96)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void Editor::decreaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() - 1;
    if (newSize < 8)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void Editor::autoCalcSelection(const QString& custom)
{
    if (!m_isAutoCalcEnabled)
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
    m_evaluator->setExpression(str);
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
            || Evaluator::isCommentOnlyExpression(str))) {
            // Result is not available for user function assignment and
            // comment-only expressions.
            auto message = tr("Selection result: n/a");
            emit autoCalcMessageAvailable(message);
        } else {
            const auto formatted =
                formattedLiveResultWithAlternatives(
                    quantity, str, interpretedExpr, rawSelection, m_evaluator);
            auto message = tr("Selection result:<br/>%1").arg(formatted);
            emit autoCalcMessageAvailable(message);
            emit autoCalcQuantityAvailable(quantity);
        }
    } else {
        if (isOperatorOnlyIncompleteInput(str)) {
            emit autoCalcDisabled();
            return;
        }

        QString baseExpression;
        if (EditorUtils::expressionWithoutIgnorableTrailingToken(str, &baseExpression)) {
            m_evaluator->setExpression(baseExpression);
            const auto baseQuantity = m_evaluator->evalNoAssign();
            if (m_evaluator->stoppedForTimeLimit()) {
                showTooSlow();
                return;
            }
            if (m_evaluator->error().isEmpty()) {
                const QString interpretedExpr = m_evaluator->interpretedExpression();
                if (baseQuantity.isNan() && (m_evaluator->isUserFunctionAssign()
                    || Evaluator::isCommentOnlyExpression(baseExpression))) {
                    auto message = tr("Selection result: n/a");
                    emit autoCalcMessageAvailable(message);
                } else {
                    const auto formatted =
                        formattedLiveResultWithAlternatives(
                            baseQuantity, baseExpression, interpretedExpr, rawSelection, m_evaluator);
                    auto message = tr("Selection result:<br/>%1").arg(formatted);
                    emit autoCalcMessageAvailable(message);
                    emit autoCalcQuantityAvailable(baseQuantity);
                }
                return;
            }
        }
        auto message = tr("Selection result: %1").arg(m_evaluator->error());
        emit autoCalcMessageAvailable(message);
    }
}

void Editor::insertConstant(const QString& constant)
{
    auto formattedConstant = constant;
    if (radixChar() == MathDsl::CommaSep)
        formattedConstant.replace(MathDsl::DotSep, MathDsl::CommaSep);
    formattedConstant = DisplayFormatUtils::applyValueUnitSpacingForDisplay(formattedConstant);
    if (!constant.isNull())
        insert(formattedConstant);
    if (m_constantCompletion) {
        disconnect(m_constantCompletion);
        m_constantCompletion->deleteLater();
        m_constantCompletion = 0;
        emit constantSearchVisibilityChanged();
    }
}

void Editor::cancelConstantCompletion()
{
    if (m_constantCompletion) {
        disconnect(m_constantCompletion);
        m_constantCompletion->deleteLater();
        m_constantCompletion = 0;
        // Native hide events can arrive while the popup still reports visible.
        // Refresh again after clearing the picker, before its deferred deletion.
        emit constantSearchVisibilityChanged();
    }
}

void Editor::evaluate()
{
    triggerEnter();
}

void Editor::showConstantCompletion()
{
    if (m_constantCompletion)
        return;
    m_completionTimer->stop();
    m_completion->hideCompletion();
    m_constantCompletion = new ConstantCompletion(this);
    m_constantCompletion->setThemeColors(m_completionBackgroundColor,
                                         m_completionForegroundColor,
                                         m_completionScrollbarThumbColor,
                                         m_completionScrollbarThumbForegroundColor,
                                         m_completionSelectedRowColor,
                                         m_completionSelectedRowForegroundColor,
                                         m_completionOutlineColor,
                                         m_completionCornerRadius,
                                         m_completionSearchButtonFill,
                                         m_completionSearchButtonCross);
    connect(m_constantCompletion, &ConstantCompletion::selectedCompletion, this, &Editor::insertConstant);
    connect(m_constantCompletion, &ConstantCompletion::canceledCompletion, this, &Editor::cancelConstantCompletion);
    connect(m_constantCompletion, &ConstantCompletion::visibilityChanged, this, &Editor::constantSearchVisibilityChanged);
    m_constantCompletion->showCompletion();
}

static void paintInputDigitSeparators(QPainter& painter, const QTextBlock& block,
                                     const QPointF& offset,
                                     const QAbstractTextDocumentLayout::PaintContext& context)
{
    // The layout has already drawn the unchanged document text. Add the glyphs
    // described by SyntaxHighlighter's format properties. A space needs only
    // the reserved gap, while commas, dots and underscores need a painted glyph.
    // The grouping glyph belongs to the preceding digit for selection colors.
    // It is never a separate character that the cursor or Backspace can visit.
    const QTextLayout* layout = block.layout();
    for (const auto& range : layout->formats()) {
        const bool replacement = range.format.hasProperty(SyntaxHighlighter::InputRadixReplacement);
        const QString separator = range.format.stringProperty(replacement
            ? SyntaxHighlighter::InputRadixReplacement : SyntaxHighlighter::InputDigitSeparator);
        if (separator.isEmpty() || separator == QLatin1String(" "))
            continue;
        for (int pos = range.start; pos < range.start + range.length; ++pos) {
            const QTextLine line = layout->lineForTextPosition(pos);
            if (!line.isValid())
                continue;
            QFont font = range.format.font().resolve(layout->font());
            font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
            QColor color = range.format.foreground().color();
            QBrush background = block.blockFormat().background();
            if (background == Qt::NoBrush)
                background = context.palette.base();
            for (const auto& selection : context.selections) {
                const int absolutePos = block.position() + pos;
                if (absolutePos >= selection.cursor.selectionStart()
                        && absolutePos < selection.cursor.selectionEnd()) {
                    if (selection.format.foreground() != Qt::NoBrush)
                        color = selection.format.foreground().color();
                    if (selection.format.background() != Qt::NoBrush)
                        background = selection.format.background();
                }
            }
            painter.save();
            painter.setFont(font);
            painter.setPen(color);
            const qreal x = replacement ? line.cursorToX(pos)
                : line.cursorToX(pos + 1) - range.format.fontLetterSpacing();
            if (replacement) {
                // Cover the original decimal glyph, including its selection
                // background, then draw the selected one in the same place.
                // This changes the view without rewriting the document.
                painter.fillRect(QRectF(offset + QPointF(x, line.y()),
                                       QSizeF(line.cursorToX(pos + 1) - x, line.height())), background);
            }
            painter.drawText(offset + QPointF(x, line.y() + line.ascent()), separator);
            painter.restore();
        }
    }
}

void Editor::paintEvent(QPaintEvent* event)
{
    if (m_customCursorVisible && !m_themePrimaryColor.isValid()) {
        QPlainTextEdit::paintEvent(event);
        if (!Settings::instance()->inputDigitGrouping)
            return;
        QPainter painter(viewport());
        painter.setClipRegion(event->region());
        QPointF offset = contentOffset();
        const auto context = getPaintContext();
        for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            paintInputDigitSeparators(painter, block, offset, context);
            offset.ry() += blockBoundingRect(block).height();
            if (offset.y() > viewport()->height())
                break;
        }
        return;
    }

    // Paint the text layouts directly so Qt never draws its native cursor.
    // A zero cursor width is insufficient: QTextLayout can still draw a
    // cosmetic hairline at fractional display scales (and bidi cursor marks).
    // Its independent blink and raster inversion then add extra cursor states.
    QPainter painter(viewport());
    painter.setClipRegion(event->region());
    QPointF offset = contentOffset();
    painter.setBrushOrigin(offset);
    const auto context = getPaintContext();
    painter.setPen(context.palette.text().color());
    QRect clip = event->rect();
    const qreal maximumWidth = qMax(qreal(viewport()->width()),
                                    document()->documentLayout()->documentSize().width());

    if (document()->isEmpty() && !placeholderText().isEmpty()
        && !textCursor().hasSelection()
        && textCursor().block().layout()->preeditAreaText().isEmpty()) {
        painter.save();
        painter.setPen(context.palette.placeholderText().color());
        const int margin = int(document()->documentMargin());
        painter.drawText(viewport()->rect().adjusted(margin, margin, 0, 0),
                         Qt::AlignTop | Qt::TextWordWrap, placeholderText());
        painter.restore();
    }

    // Keep full-width selections out of the document's right margin, as in
    // QPlainTextEdit's normal paint path.
    const int rightEdge = int(offset.x() + maximumWidth - document()->documentMargin())
        + cursorWidth();
    clip.setRight(qMin(clip.right(), rightEdge));
    painter.setClipRect(clip, Qt::IntersectClip);

    QTextBlock block = firstVisibleBlock();
    for (; block.isValid(); block = block.next()) {
        const QRectF bounds = blockBoundingRect(block).translated(offset);
        if (block.isVisible() && bounds.bottom() >= clip.top() && bounds.top() <= clip.bottom()) {
            const QBrush background = block.blockFormat().background();
            if (background != Qt::NoBrush) {
                QRectF backgroundRect = bounds;
                backgroundRect.setWidth(maximumWidth);
                painter.fillRect(backgroundRect, background);
            }

            QList<QTextLayout::FormatRange> selections;
            QTextLayout* layout = block.layout();
            for (const auto& selection : context.selections) {
                const int start = selection.cursor.selectionStart() - block.position();
                const int end = selection.cursor.selectionEnd() - block.position();
                QTextLayout::FormatRange range;
                range.format = selection.format;
                if (start < block.length() && end > 0 && end > start) {
                    range.start = start;
                    range.length = end - start;
                } else if (!selection.cursor.hasSelection()
                           && selection.format.boolProperty(QTextFormat::FullWidthSelection)
                           && block.contains(selection.cursor.position())) {
                    const QTextLine line = layout->lineForTextPosition(start);
                    range.start = line.textStart();
                    range.length = line.textLength();
                    if (range.start + range.length == block.length() - 1)
                        ++range.length;
                } else {
                    continue;
                }
                selections.append(range);
            }
            layout->draw(&painter, offset, selections, clip);
            paintInputDigitSeparators(painter, block, offset, context);
        }
        offset.ry() += bounds.height();
        if (offset.y() > viewport()->height()) {
            block = block.next();
            break;
        }
    }
    if (backgroundVisible() && !block.isValid() && offset.y() <= clip.bottom()
        && (centerOnScroll() || verticalScrollBar()->maximum() == verticalScrollBar()->minimum())) {
        painter.fillRect(QRect(QPoint(clip.left(), int(offset.y())), clip.bottomRight()),
                         palette().window());
    }

    const bool paintThemedCursor = shouldPaintThemedCursor();
    const QRect themedCursor = paintThemedCursor ? themedCursorRect() : QRect();
    if (!paintThemedCursor || !m_themedCursorVisible || !themedCursor.isValid())
        return;

    painter.setClipRegion(event->region());
    painter.setPen(Qt::NoPen);
    painter.fillRect(themedCursor, m_themePrimaryColor);
}

void Editor::historyBack()
{
    if (!m_history.count())
        return;
    if (!m_currentHistoryIndex)
        return;

    m_shouldBlockAutoCompletionOnce = true;
    if (m_currentHistoryIndex == m_history.count())
        m_savedCurrentEditor = toPlainText();
    --m_currentHistoryIndex;
    setText(historyExpressionForInput(m_history.at(m_currentHistoryIndex).expr()));
    moveCursorToEnd(this);
    ensureCursorVisible();
}

void Editor::historyForward()
{
    if (!m_history.count())
        return;
    if (m_currentHistoryIndex == m_history.count())
        return;

    m_shouldBlockAutoCompletionOnce = true;
    m_currentHistoryIndex++;
    if (m_currentHistoryIndex == m_history.count())
        setText(m_savedCurrentEditor);
    else
        setText(historyExpressionForInput(m_history.at(m_currentHistoryIndex).expr()));
    moveCursorToEnd(this);
    ensureCursorVisible();
}

void Editor::triggerEnter()
{
    m_completionTimer->stop();
    m_matchingTimer->stop();
    m_currentHistoryIndex = m_history.count();
    emit returnPressed();
}

void Editor::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        m_highlighter->rehighlight();
        updateHeightAndEnsureCursorVisible();
    }
}

void Editor::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    updateHeightAndEnsureCursorVisible();
    updateHistoryKeyBindings();
}

void Editor::focusInEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusInEvent(event);
    showThemedCursorAndRestartBlink();
}

void Editor::focusOutEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusOutEvent(event);
    if (m_completion->isVisible())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

void Editor::inputMethodEvent(QInputMethodEvent* event)
{
    if (!Settings::instance()->automaticInputAdjustments) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }
    const int replacementPosition = event->replacementLength() > 0
        ? textCursor().position() + event->replacementStart()
        : textCursor().selectionStart();
    if (isInsideCommentFromQuestionMark(text(), replacementPosition)) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }

    // Composed input can also rewrite existing text, such as an exponent.
    // Keep that rewrite in the same undo step as the committed characters.
    const bool hasCommittedEdit = !event->commitString().isEmpty() || event->replacementLength() > 0;
    const QScopedValueRollback<bool> inputEdit(m_inputEditInProgress, hasCommittedEdit);
    QTextCursor editCursor = textCursor();
    if (hasCommittedEdit)
        editCursor.beginEditBlock();
    const auto finishEdit = qScopeGuard([&]() {
        if (hasCommittedEdit)
            editCursor.endEditBlock();
    });

    const QString normalizedCommit = normalizeExpressionTypedInEditor(event->commitString());
    const QString normalizedPreedit = normalizeExpressionTypedInEditor(event->preeditString());
    const int cursorPosition = textCursor().position();
    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        text(),
        cursorPosition);
    const QChar prev = previousNonSpaceChar(text(), cursorPosition);
    const bool autoAnsEnabled = Settings::instance()->autoAns;
    const bool atExpressionStart =
        !textCursor().hasSelection()
        && hasOnlyWhitespaceToLeft(text(), cursorPosition);

    if (atExpressionStart) {
        // Mirror keyPressEvent start-of-expression filtering for IME/dead-key
        // commits and preedit text; otherwise composed symbols can still appear.
        if (!normalizedCommit.isEmpty()) {
            const bool allAllowed = std::all_of(
                normalizedCommit.cbegin(),
                normalizedCommit.cend(),
                [autoAnsEnabled](const QChar& ch) {
                    return EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabled);
                });
            if (!allAllowed) {
                event->accept();
                return;
            }
        }
        if (normalizedCommit.isEmpty() && !normalizedPreedit.isEmpty()) {
            const bool allAllowedPreedit = std::all_of(
                normalizedPreedit.cbegin(),
                normalizedPreedit.cend(),
                [autoAnsEnabled](const QChar& ch) {
                    return EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabled);
                });
            if (!allAllowedPreedit) {
                QInputMethodEvent clearEvent;
                QPlainTextEdit::inputMethodEvent(&clearEvent);
                event->accept();
                return;
            }
        }
    }

    if (event->commitString().isEmpty()
        && textContainsOnlyCaretOperators(normalizedPreedit)) {
        if (isCaretOperatorAlias(prev)) {
            // Block dead-key/preedit caret echoes after an existing caret.
            // Send an empty IME update so any pending preedit is cleared.
            QInputMethodEvent clearEvent;
            QPlainTextEdit::inputMethodEvent(&clearEvent);
            event->accept();
            return;
        }
        // On layouts that use dead-caret preedit (e.g. PT), remember this
        // so the next committed digit/minus can be converted to superscript
        // even if preedit is not carried over to the commit event.
        if (squareBracketContext) {
            const bool validExponentBase =
                prev.isLetterOrNumber()
                || prev == MathDsl::GroupEnd
                || prev == MathDsl::UnitEnd;
            m_pendingDeadCaretPreedit = validExponentBase;
        } else {
            m_pendingDeadCaretPreedit = true;
        }
        event->accept();
        return;
    }

    if (textContainsOnlyCaretOperators(normalizedCommit)) {
        if (squareBracketContext && !isValidUnitExponentBase(prev)) {
            event->accept();
            return;
        }
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev);
        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }
        if (isCaretOperatorAlias(prev)
            || MathDsl::isSuperscriptPowerChar(prev)) {
            event->accept();
            return;
        }
    }

    if (normalizedCommit.size() == 1
        && !textCursor().hasSelection()
        && !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        const QChar typed = normalizedCommit.at(0);
        const bool isTypedDigit = typed.isDigit();
        const bool isTypedMinus = MathDsl::isSubtractionOperatorAlias(typed)
                                  || typed == MathDsl::PowNeg;
        if (isTypedDigit || isTypedMinus) {
            const int cursorPos = textCursor().position();
            const int prevIndex = previousNonSpaceIndex(text(), cursorPos);
            const QChar prevChar = prevIndex >= 0 ? text().at(prevIndex) : QChar();
            const int baseIndex = previousNonSpaceIndex(text(), prevIndex);
            const QChar baseBeforeCaret = baseIndex >= 0 ? text().at(baseIndex) : QChar();
            const bool preeditCarriesCaret = textContainsOnlyCaretOperators(normalizedPreedit);
            const bool afterCaretRaw = isCaretOperatorAlias(prevChar);
            const bool afterCaretFromIme = preeditCarriesCaret || m_pendingDeadCaretPreedit;
            const bool afterCaret = afterCaretRaw || afterCaretFromIme;
            const bool continuingSuperscript =
                prevChar == MathDsl::PowNeg
                || MathDsl::isSuperscriptDigit(prevChar);
            const bool chainedAfterSuperscriptBase =
                afterCaretRaw && MathDsl::isSuperscriptPowerChar(baseBeforeCaret);

            if (squareBracketContext && afterCaretFromIme && !afterCaretRaw) {
                const bool validExponentBase =
                    prevChar.isLetterOrNumber()
                    || prevChar == MathDsl::GroupEnd
                    || prevChar == MathDsl::UnitEnd;
                if (!validExponentBase) {
                    event->accept();
                    return;
                }
            }

            const bool invalidSuperscriptMinus =
                isTypedMinus
                && (!afterCaret || chainedAfterSuperscriptBase || continuingSuperscript);

            if ((afterCaret || continuingSuperscript) && invalidSuperscriptMinus) {
                // Do not let raw IME minus/superscript-minus commit leak through
                // while inside an existing superscript exponent chain.
                event->accept();
                return;
            }

            if ((afterCaret || continuingSuperscript) && !invalidSuperscriptMinus) {
                const QChar superscript = isTypedDigit
                    ? MathDsl::asciiDigitToSuperscript(typed)
                    : MathDsl::PowNeg;
                if (!superscript.isNull()) {
                    QTextCursor cursor = textCursor();
                    if (isCaretOperatorAlias(prevChar)) {
                        cursor.setPosition(prevIndex);
                        cursor.setPosition(prevIndex + 1, QTextCursor::KeepAnchor);
                        cursor.insertText(QString(superscript));
                    } else {
                        cursor.insertText(QString(superscript));
                    }
                    setTextCursor(cursor);
                    m_pendingDeadCaretPreedit = false;
                    event->accept();
                    return;
                }
            }
        }
    }
    if (!normalizedCommit.isEmpty())
        m_pendingDeadCaretPreedit = false;

    if (textContainsOnlyAdditionAliases(normalizedCommit)) {
        if (squareBracketContext) {
            event->accept();
            return;
        }

        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp;

        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }

        const QString singlePlusAdjusted =
            EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                cursorPosition,
                QString(MathDsl::AddOp));
        if (singlePlusAdjusted.isEmpty()) {
            event->accept();
            return;
        }

        QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
        normalizedEvent.setCommitString(singlePlusAdjusted,
                                        event->replacementStart(),
                                        event->replacementLength());
        QPlainTextEdit::inputMethodEvent(&normalizedEvent);
        return;
    }

    if (normalizedCommit.size() == 1
        && MathDsl::isSubtractionOperatorAlias(normalizedCommit.at(0))
        && !squareBracketContext) {
        if (!Settings::instance()->autoAns
            && textContainsOnlySubtractionAliases(text())) {
            event->accept();
            return;
        }
        const bool prevIsBlockingOperator =
            (MathDsl::isSubtractionOperatorAlias(prev)
             && !isAfterBinarySubtraction(text(), cursorPosition))
            || prev == MathDsl::PowOp;
        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }
    }

    if (squareBracketContext && !normalizedCommit.isEmpty()) {
        const QString adjusted = normalizeTypedTextForSquareBracketContext(
            text(),
            cursorPosition,
            normalizedCommit);
        if (adjusted.isEmpty()) {
            event->accept();
            return;
        }
        if (adjusted != event->commitString()) {
            QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
            normalizedEvent.setCommitString(adjusted,
                                            event->replacementStart(),
                                            event->replacementLength());
            QPlainTextEdit::inputMethodEvent(&normalizedEvent);
            return;
        }
    }

    if (normalizedCommit == event->commitString()) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }

    QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
    normalizedEvent.setCommitString(normalizedCommit, event->replacementStart(), event->replacementLength());
    QPlainTextEdit::inputMethodEvent(&normalizedEvent);
}

void Editor::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_mouseSelectionInProgress = true;
        m_currentAutoCalcDismissed = true;
    }

    QPlainTextEdit::mousePressEvent(event);
}

void Editor::mouseReleaseEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseReleaseEvent(event);

    if (event->button() != Qt::LeftButton)
        return;

    m_mouseSelectionInProgress = false;
    if (textCursor().hasSelection())
        checkSelectionAutoCalc();
}

void Editor::scrollContentsBy(int dx, int dy)
{
    if (dy && !m_canScrollWrappedText) {
        verticalScrollBar()->setValue(verticalScrollBar()->minimum());
        return;
    }
    QPlainTextEdit::scrollContentsBy(dx, dy);
}

void Editor::updateHeightForWrappedText()
{
    int visualLineCount = 0;
    qreal blockTop = 0;
    qreal textHeight = 0;

    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        // Highlighting can invalidate wrapping before Qt lays the block out again.
        // Resolve it before counting lines so the editor does not briefly shrink.
        const QRectF bounds = blockBoundingRect(block);
        const QTextLayout* layout = block.layout();
        if (layout) {
            for (int i = 0; i < layout->lineCount() && visualLineCount + i < 5; ++i) {
                const QTextLine line = layout->lineAt(i);
                textHeight = qMax(textHeight, blockTop + line.y() + line.height());
            }
        }
        visualLineCount += layout ? std::max(1, layout->lineCount()) : 1;
        blockTop += bounds.height();
    }

    // Use Qt's laid-out span, including leading and font fallback. Multiplying
    // font metrics by the line count can leave extra space or clip the text.
    if (textHeight <= 0)
        textHeight = editorLineHeight(font());
    m_canScrollWrappedText = visualLineCount > 5;
    setFixedHeight(int(std::ceil(textHeight)) + editorVerticalDecorationHeight());
    if (!m_canScrollWrappedText)
        verticalScrollBar()->setValue(verticalScrollBar()->minimum());
}

void Editor::updateHeightAndEnsureCursorVisible()
{
    if (m_updatingWrappedTextHeight)
        return;
    const QScopedValueRollback<bool> updatingHeight(m_updatingWrappedTextHeight, true);
    updateHeightForWrappedText();
    if (m_canScrollWrappedText)
        ensureCursorVisible();
}

void Editor::wheelEvent(QWheelEvent* event)
{
    if (m_completion->handleEditorWheelEvent(event))
        return;

    if (event->angleDelta().y() > 0)
        historyBack();
    else if (event->angleDelta().y() < 0)
        historyForward();
    event->accept();
}

void Editor::refreshInputMode()
{
    // A dead caret from the previous mode must not affect the next edit.
    m_pendingDeadCaretPreedit = false;
    rehighlight();
}

void Editor::rehighlight()
{
    StartupDiagnostics::AppearanceScope timing("Refresh editor highlighting and appearance", this);
    if (StartupDiagnostics::isRecording()) {
        const QByteArray theme = m_themePreviewColorScheme.has_value()
            ? StartupDiagnostics::themeInputs(*m_themePreviewColorScheme)
            : StartupDiagnostics::configuredThemeInputs();
        StartupDiagnostics::observeHighlightInputs(timing, this, theme,
            {m_themeSurfaceColor, m_themeOuterSurfaceColor, m_themePrimaryColor, m_usePrimaryOutline},
            m_evaluator);
    }
    // Qt can emit textChanged while applying styles and highlighting.
    // A theme refresh must not act like an edit or clear a result selection.
    const QSignalBlocker blocker(this);
    if (m_themePreviewColorScheme.has_value())
        m_highlighter->setColorScheme(
            ColorScheme::fromJsonObject(m_themePreviewColorScheme->toJsonObject()));
    else
        m_highlighter->updateColorScheme();
    updateMatchedParenthesisColors();
    updateAppearance();
    {
        StartupDiagnostics::AppearanceScope highlightTiming("Highlight editor document", this);
        m_highlighter->rehighlight();
    }
    updateHeightAndEnsureCursorVisible();
}

void Editor::updateAppearance()
{
    StartupDiagnostics::AppearanceScope timing("Refresh editor appearance", this);
    // Style changes must preserve the expression and any result selection.
    const QSignalBlocker blocker(this);
    const QColor themeBackground = m_highlighter->colorForRole(ColorScheme::Background);
    const QColor generatedPrimary = generatePrimaryFromBackground(themeBackground);
    // Editors can rehighlight before MainWindow injects the resolved theme
    // primary. Use the same generated primary fallback here so the editor's
    // default text styling never depends on a color-scheme accent role.
    const QColor primaryColor = m_themePrimaryColor.isValid()
        ? m_themePrimaryColor
        : (generatedPrimary.isValid()
              ? generatedPrimary
              : QApplication::palette().color(QPalette::Text));
    const bool classic = Settings::instance()->editorDisplayStyle == Settings::EditorDisplayClassic;
    const QColor modernColor = m_themeSurfaceColor.isValid()
        ? m_themeSurfaceColor
        : editorFillColorForThemeBackground(themeBackground);
    const QColor outerColor = m_themeOuterSurfaceColor.isValid()
        ? m_themeOuterSurfaceColor
        : (classic ? themeBackground : modernColor);
    const QColor color = modernColor;
    const QString colorName = color.name();
    const QString primaryColorName = primaryColor.name();
    const QString borderColorName = m_usePrimaryOutline
        ? primaryColorName
        : (classic ? modernColor.name() : QStringLiteral("transparent"));
    QPalette pal = palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        pal.setColor(group, QPalette::Base, color);
        pal.setColor(group, QPalette::Window, classic ? color : outerColor);
        pal.setColor(group, QPalette::Text, primaryColor);
    }
    StartupDiagnostics::setAppearancePalette(this, pal);
    setAutoFillBackground(false);
    setAttribute(Qt::WA_StyledBackground, true);

    QPalette viewportPalette = viewport()->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        viewportPalette.setColor(group, QPalette::Base, color);
        viewportPalette.setColor(group, QPalette::Window, color);
        viewportPalette.setColor(group, QPalette::Text, primaryColor);
    }
    StartupDiagnostics::setAppearancePalette(viewport(), viewportPalette);
    viewport()->setAutoFillBackground(false);
    viewport()->setAttribute(Qt::WA_StyledBackground, true);
    if (classic) {
        const int separatorWidth = m_usePrimaryOutline
            ? UiConfig::OutlineStrokeWidth : UiConfig::ClassicUnfocusedSeparatorWidth;
        // Keep the text in place when the focus line changes thickness.
        const int topPadding = UiConfig::ClassicEditorVerticalPadding
            + UiConfig::OutlineStrokeWidth - separatorWidth;
        StartupDiagnostics::setAppearanceStyleSheet(this, QStringLiteral(R"(
            QPlainTextEdit {
                background-color: %1;
                color: %2;
                border: 0;
                border-top: %4px solid %3;
                border-radius: 0;
                margin: 0;
                padding: %7px %5px %6px;
            }
        )").arg(colorName, primaryColorName, borderColorName)
           .arg(separatorWidth)
           .arg(kClassicEditorHorizontalPadding)
           .arg(UiConfig::ClassicEditorVerticalPadding)
           .arg(topPadding));
    } else {
        StartupDiagnostics::setAppearanceStyleSheet(this, QStringLiteral(R"(
            QPlainTextEdit {
                background-color: %1;
                color: %2;
                border: %11px solid %3;
                border-radius: %4px;
                margin: %5px %6px %7px %8px;
                padding: %9px %10px;
            }
        )").arg(colorName,
                primaryColorName,
                borderColorName)
           .arg(kEditorRadius)
           .arg(kEditorOuterTop)
           .arg(kEditorOuterRight)
           .arg(kEditorOuterBottom)
           .arg(kEditorOuterLeft)
           .arg(kEditorVerticalPadding)
           .arg(kEditorHorizontalPadding)
           .arg(UiConfig::OutlineStrokeWidth));
    }
    StartupDiagnostics::setAppearancePalette(this, pal);
    document()->setDocumentMargin(kEditorDocumentMargin);
    // Qt parents the right-click menu to the viewport. Keep transparency
    // scoped to the viewport so system menus can paint their own background.
    StartupDiagnostics::setAppearanceStyleSheet(viewport(), QStringLiteral("QWidget#editorViewport { background: transparent; }"));
    StartupDiagnostics::setAppearancePalette(viewport(), viewportPalette);
    clearMask();
}

void Editor::setThemeSurfaceColor(const QColor& color, const QColor& outerColor)
{
    m_themeSurfaceColor = color;
    m_themeOuterSurfaceColor = outerColor;
}

void Editor::updateMatchedParenthesisColors()
{
    const QColor background = m_highlighter->colorForRole(ColorScheme::Parens);
    if (background == m_matchedParenthesisBackgroundColor
        && m_matchedParenthesisForegroundColor.isValid()) {
        return;
    }

    m_matchedParenthesisBackgroundColor = background;
    m_matchedParenthesisForegroundColor = aaForegroundForBackground(background);
}

QTextCharFormat Editor::matchedParenthesisFormat() const
{
    QTextCharFormat format;
    format.setBackground(m_matchedParenthesisBackgroundColor);
    format.setForeground(m_matchedParenthesisForegroundColor);
    return format;
}

void Editor::setThemePrimaryColor(const QColor& color, bool usePrimaryOutline)
{
    // Pane activation runs while typing. Keep unchanged themes from rebuilding
    // the editor's styles and text layout on every character.
    const bool themeChanged = m_themePrimaryColor != color
        || m_usePrimaryOutline != usePrimaryOutline
        // Qt can reset the viewport palette when polishing a parent widget.
        || viewport()->palette().color(QPalette::Base) != palette().color(QPalette::Base);
    m_themePrimaryColor = color;
    m_usePrimaryOutline = usePrimaryOutline;
    if (themeChanged) {
        updateAppearance();
        updateHeightAndEnsureCursorVisible();
    }
    if (shouldPaintThemedCursor())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

bool Editor::isConstantSearchVisible() const
{
    return m_constantCompletion && m_constantCompletion->isVisible();
}

void Editor::setThemeCompletionColors(const QColor& background,
                                      const QColor& foreground,
                                      const QColor& scrollbarThumb,
                                      const QColor& scrollbarThumbForeground,
                                      const QColor& selectedRow,
                                      const QColor& selectedRowForeground,
                                      const QColor& outline,
                                      int cornerRadius,
                                      const QColor& searchButtonFill,
                                      const QColor& searchButtonCross)
{
    m_completionBackgroundColor = background;
    m_completionForegroundColor = foreground;
    m_completionScrollbarThumbColor = scrollbarThumb;
    m_completionScrollbarThumbForegroundColor = scrollbarThumbForeground;
    m_completionSelectedRowColor = selectedRow;
    m_completionSelectedRowForegroundColor = selectedRowForeground;
    m_completionOutlineColor = outline;
    m_completionCornerRadius = cornerRadius;
    m_completionSearchButtonFill = searchButtonFill;
    m_completionSearchButtonCross = searchButtonCross;
    m_completion->setThemeColors(background,
                                 foreground,
                                 scrollbarThumb,
                                 scrollbarThumbForeground,
                                 selectedRow,
                                 selectedRowForeground,
                                 outline,
                                 cornerRadius);
    if (m_constantCompletion) {
        m_constantCompletion->setThemeColors(background,
                                             foreground,
                                             scrollbarThumb,
                                             scrollbarThumbForeground,
                                             selectedRow,
                                             selectedRowForeground,
                                             outline,
                                             cornerRadius,
                                             searchButtonFill,
                                             searchButtonCross);
    }
}

void Editor::setThemePreviewColorScheme(const ColorScheme& scheme)
{
    m_themePreviewColorScheme = ColorScheme::fromJsonObject(scheme.toJsonObject());
    rehighlight();
}

void Editor::updateHistory()
{
    // New results can change variables, so slow calculations get another try.
    m_tooSlowLiveCalculation.clear();
    const Session* session = m_session;
    if (session == nullptr)
        return;
    const int sessionHistoryCount = session->historySize();

    // Fast path for appending one new history entry.
    if (sessionHistoryCount == m_history.count() + 1) {
        m_history.append(session->historyEntryAtRef(sessionHistoryCount - 1));
        m_currentHistoryIndex = m_history.count();
        return;
    }

    // Fast path for history cap behavior: oldest entry dropped, newest appended.
    if (sessionHistoryCount == m_history.count() && sessionHistoryCount > 0) {
        const int count = sessionHistoryCount;
        if (count == 1) {
            m_history[0] = session->historyEntryAtRef(count - 1);
            m_currentHistoryIndex = m_history.count();
            return;
        }
        if (m_history.count() > 1
            && session->historyEntryAtRef(0).expr() == m_history.at(1).expr())
        {
            m_history.removeFirst();
            m_history.append(session->historyEntryAtRef(count - 1));
            m_currentHistoryIndex = m_history.count();
            return;
        }
    }

    m_history.clear();
    m_history.reserve(sessionHistoryCount);
    for (int i = 0; i < sessionHistoryCount; ++i)
        m_history.append(session->historyEntryAtRef(i));
    m_currentHistoryIndex = m_history.count();
}

void Editor::stopAutoCalc()
{
    emit autoCalcDisabled();
}
