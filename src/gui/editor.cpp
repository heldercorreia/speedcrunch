// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor.h"
#include "gui/constantcompletion.h"
#include "gui/editorcompletion.h"
#include "gui/keybindings.h"

#include <QAction>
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
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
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

using EditorUtils::isInsideUnmatchedSquareBracketContext;
using EditorUtils::isUnitIdentifierCharInEditor;
using EditorUtils::normalizeTypedTextForSquareBracketContext;

static QString normalizeExpressionTypedInEditor(QString text)
{
    return EditorUtils::normalizeExpressionOperatorsForEditorInput(text);
}

bool EditorUtils::isInsideUnmatchedSquareBracketContext(const QString& text, int cursorPosition)
{
    int squareBracketDepth = 0;
    const int safeCursorPosition = qBound(0, cursorPosition, text.size());
    for (int i = 0; i < safeCursorPosition; ++i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::UnitStart) {
            ++squareBracketDepth;
            continue;
        }
        if (ch == MathDsl::UnitEnd && squareBracketDepth > 0)
            --squareBracketDepth;
    }
    return squareBracketDepth > 0;
}

static bool isTypedMultiplicationCharacter(const QChar& ch)
{
    return MathDsl::isMultiplicationOperator(ch)
           || MathDsl::isMultiplicationOperatorAlias(ch, true);
}

static bool isGroupedSpacedOperator(QChar leftSpace, QChar sign, QChar rightSpace)
{
    const auto matches = [leftSpace, sign, rightSpace](QChar expectedSpace, QChar expectedSign) {
        return leftSpace == expectedSpace
               && sign == expectedSign
               && rightSpace == expectedSpace;
    };

    return matches(MathDsl::MulDotWrapSp, MathDsl::MulDotOp)
           || matches(MathDsl::MulCrossWrapSp, MathDsl::MulCrossOp)
           || matches(MathDsl::AddWrap, MathDsl::AddOp)
           || matches(MathDsl::SubWrapSp, MathDsl::SubOp)
           || matches(MathDsl::DivWrap, MathDsl::DivOp)
           || matches(QLatin1Char(' '), MathDsl::Equals)
           || matches(MathDsl::SubWrapSp, MathDsl::TransOp)
           || matches(QLatin1Char(' '), MathDsl::CommentSep);
}

static QString wrappedShiftLeftToken()
{
    return MathDsl::buildWrappedToken(MathDsl::ShiftLeftOp);
}

static QString wrappedShiftRightToken()
{
    return MathDsl::buildWrappedToken(MathDsl::ShiftRightOp);
}

static bool isAfterGroupedSpacedOperator(const QString& text, int cursorPosition)
{
    if (cursorPosition > text.size())
        return false;
    const QString shiftLeft = wrappedShiftLeftToken();
    const QString shiftRight = wrappedShiftRightToken();
    if (cursorPosition >= shiftLeft.size()
        && text.mid(cursorPosition - shiftLeft.size(), shiftLeft.size()) == shiftLeft) {
        return true;
    }
    if (cursorPosition >= shiftRight.size()
        && text.mid(cursorPosition - shiftRight.size(), shiftRight.size()) == shiftRight) {
        return true;
    }
    if (cursorPosition < 3)
        return false;

    const QChar leftSpace = text.at(cursorPosition - 3);
    const QChar sign = text.at(cursorPosition - 2);
    const QChar rightSpace = text.at(cursorPosition - 1);

    // Keep display-formatted binary operators atomic for Backspace when the
    // cursor is exactly after "<space><operator><space>".
    return isGroupedSpacedOperator(leftSpace, sign, rightSpace);
}

static bool isBeforeGroupedSpacedOperator(const QString& text, int cursorPosition)
{
    if (cursorPosition < 0 || cursorPosition > text.size())
        return false;
    const QString shiftLeft = wrappedShiftLeftToken();
    const QString shiftRight = wrappedShiftRightToken();
    if (cursorPosition + shiftLeft.size() <= text.size()
        && text.mid(cursorPosition, shiftLeft.size()) == shiftLeft) {
        return true;
    }
    if (cursorPosition + shiftRight.size() <= text.size()
        && text.mid(cursorPosition, shiftRight.size()) == shiftRight) {
        return true;
    }
    if (cursorPosition + 3 > text.size())
        return false;

    const QChar leftSpace = text.at(cursorPosition);
    const QChar sign = text.at(cursorPosition + 1);
    const QChar rightSpace = text.at(cursorPosition + 2);

    return isGroupedSpacedOperator(leftSpace, sign, rightSpace);
}

static int groupedSpacedOperatorStartAround(const QString& text, int cursorPosition)
{
    // Detect whether the cursor is currently at/inside a grouped
    // "<space><operator><space>" triplet and return its first index.
    // We probe up to two chars to the left so positions on the sign or
    // right-space are still recognized as belonging to the same group.
    if (isBeforeGroupedSpacedOperator(text, cursorPosition))
        return cursorPosition;
    if (cursorPosition > 0 && isBeforeGroupedSpacedOperator(text, cursorPosition - 1))
        return cursorPosition - 1;
    if (cursorPosition > 1 && isBeforeGroupedSpacedOperator(text, cursorPosition - 2))
        return cursorPosition - 2;
    if (cursorPosition > 2 && isBeforeGroupedSpacedOperator(text, cursorPosition - 3))
        return cursorPosition - 3;
    return -1;
}

static bool isLeadingQuestionCommentToken(const QString& text)
{
    return text.size() >= 2
           && text.at(0) == MathDsl::CommentSep
           && text.at(1) == QLatin1Char(' ');
}

static int groupedTokenLengthBefore(const QString& text, int cursorPosition)
{
    const QString shiftLeft = wrappedShiftLeftToken();
    const QString shiftRight = wrappedShiftRightToken();
    if (cursorPosition >= shiftLeft.size()
        && cursorPosition <= text.size()
        && text.mid(cursorPosition - shiftLeft.size(), shiftLeft.size()) == shiftLeft) {
        return shiftLeft.size();
    }
    if (cursorPosition >= shiftRight.size()
        && cursorPosition <= text.size()
        && text.mid(cursorPosition - shiftRight.size(), shiftRight.size()) == shiftRight) {
        return shiftRight.size();
    }
    if (isAfterGroupedSpacedOperator(text, cursorPosition))
        return 3;
    if (cursorPosition >= 2
        && cursorPosition <= text.size()
        && cursorPosition - 2 == 0
        && isLeadingQuestionCommentToken(text)) {
        return 2;
    }
    return 0;
}

static int groupedTokenLengthAfter(const QString& text, int cursorPosition)
{
    const QString shiftLeft = wrappedShiftLeftToken();
    const QString shiftRight = wrappedShiftRightToken();
    if (cursorPosition >= 0
        && cursorPosition + shiftLeft.size() <= text.size()
        && text.mid(cursorPosition, shiftLeft.size()) == shiftLeft) {
        return shiftLeft.size();
    }
    if (cursorPosition >= 0
        && cursorPosition + shiftRight.size() <= text.size()
        && text.mid(cursorPosition, shiftRight.size()) == shiftRight) {
        return shiftRight.size();
    }
    if (isBeforeGroupedSpacedOperator(text, cursorPosition))
        return 3;
    if (cursorPosition == 0 && isLeadingQuestionCommentToken(text))
        return 2;
    return 0;
}

static int groupedTokenStartAround(const QString& text, int cursorPosition, int* tokenLength)
{
    const QString shiftLeft = wrappedShiftLeftToken();
    const QString shiftRight = wrappedShiftRightToken();
    for (int delta = 0; delta <= 3; ++delta) {
        const int start = cursorPosition - delta;
        if (start < 0)
            continue;
        if (start + shiftLeft.size() <= text.size()
            && text.mid(start, shiftLeft.size()) == shiftLeft) {
            if (tokenLength)
                *tokenLength = shiftLeft.size();
            return start;
        }
        if (start + shiftRight.size() <= text.size()
            && text.mid(start, shiftRight.size()) == shiftRight) {
            if (tokenLength)
                *tokenLength = shiftRight.size();
            return start;
        }
    }

    const int tripletStart = groupedSpacedOperatorStartAround(text, cursorPosition);
    if (tripletStart >= 0) {
        if (tokenLength)
            *tokenLength = 3;
        return tripletStart;
    }

    if (isLeadingQuestionCommentToken(text)
        && cursorPosition >= 0
        && cursorPosition <= 2) {
        if (tokenLength)
            *tokenLength = 2;
        return 0;
    }

    return -1;
}

static bool isRightOfOpeningSquareBracketWithOnlySpaces(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i >= 0 && text.at(i) == MathDsl::UnitStart;
}

static bool isCurrentUnitContextEmptyOrOnlySpaces(const QString& text, int cursorPosition)
{
    const int safeCursor = qBound(0, cursorPosition, text.size());
    int depth = 0;
    int openPos = -1;
    for (int i = 0; i < safeCursor; ++i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::UnitStart) {
            ++depth;
            openPos = i;
        } else if (ch == MathDsl::UnitEnd && depth > 0) {
            --depth;
            if (depth == 0)
                openPos = -1;
        }
    }

    if (depth <= 0 || openPos < 0)
        return false;

    for (int i = openPos + 1; i < safeCursor; ++i) {
        if (!text.at(i).isSpace())
            return false;
    }
    return true;
}

static bool hasOnlySpacesToRight(const QString& text, int cursorPosition)
{
    const int safeCursor = qBound(0, cursorPosition, text.size());
    for (int i = safeCursor; i < text.size(); ++i) {
        if (!text.at(i).isSpace())
            return false;
    }
    return true;
}

static bool isAnyOperatorKey(int key)
{
    return key == Qt::Key_Plus
           || key == Qt::Key_Minus
           || key == Qt::Key_Asterisk
           || key == Qt::Key_Slash
           || key == Qt::Key_division
           || key == Qt::Key_Percent
           || key == Qt::Key_AsciiCircum
           || key == Qt::Key_Ampersand
           || key == Qt::Key_Bar
           || key == Qt::Key_Equal
           || key == Qt::Key_Less
           || key == Qt::Key_Greater;
}

static bool isAnyMultiplicationOperator(const QChar& ch)
{
    return ch == MathDsl::MulDotOp
           || ch == MathDsl::MulCrossOp
           || MathDsl::isMultiplicationOperatorAlias(ch, true);
}

static bool isAnyAdditionOperator(const QChar& ch)
{
    // Treat both normalized '+' and accepted plus aliases as one operator
    // class for insertion guards (prevents consecutive plus insertion).
    return ch == MathDsl::AddOp
           || MathDsl::isAdditionOperatorAlias(ch);
}

static bool acceptsUnaryMinusAfter(const QChar& ch)
{
    // A minus after these binary operators negates the next operand.
    // Subtraction needs a separate check to distinguish it from a leading sign.
    return isAnyAdditionOperator(ch)
           || MathDsl::isDivisionOperatorAlias(ch)
           || isAnyMultiplicationOperator(ch);
}

static QChar normalizedTypedCharFromEvent(const QKeyEvent* event, const QString& normalizedEventText)
{
    // Editing keys can carry text (e.g. Backspace's U+0008), but must not
    // enter the character-insertion rules. Unknown keys may carry symbols
    // from keyboard layouts, so keep accepting their printable payloads.
    if ((event->key() >= Qt::Key_Escape && event->key() != Qt::Key_unknown)
        || (!event->text().isEmpty() && !event->text().at(0).isPrint())) {
        return QChar();
    }

    if (normalizedEventText.size() == 1)
        return normalizedEventText.at(0);

    if (event->text().size() == 1) {
        const QChar raw = event->text().at(0);
        if (MathDsl::isAdditionOperatorAlias(raw))
            return MathDsl::AddOp;
        if (MathDsl::isSubtractionOperatorAlias(raw))
            return MathDsl::SubOp;
        if (MathDsl::isDivisionOperatorAlias(raw))
            return MathDsl::DivOp;
        if (MathDsl::isMultiplicationOperatorAlias(raw, true))
            return raw == MathDsl::MulDotOp ? MathDsl::MulDotOp : MathDsl::MulCrossOp;
        return raw;
    }

    switch (event->key()) {
    case Qt::Key_Plus: return MathDsl::AddOp;
    case Qt::Key_Equal: return MathDsl::Equals;
    case Qt::Key_Minus: return MathDsl::SubOp;
    case Qt::Key_Slash: return MathDsl::DivOp;
    case Qt::Key_Asterisk: return MathDsl::MulCrossOp;
    case Qt::Key_AsciiCircum: return MathDsl::PowOp;
    case Qt::Key_ParenLeft: return MathDsl::GroupStart;
    default: return QChar();
    }
}

static void replacePreviousOperatorAtCursorWithCaret(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const QString text = editor->text();
    const int pos = cursor.position();
    if (pos <= 0)
        return;

    int signPos = pos - 1;
    while (signPos >= 0 && text.at(signPos).isSpace())
        --signPos;
    if (signPos < 0 || !isAnyMultiplicationOperator(text.at(signPos)))
        return;

    int start = signPos;
    int end = signPos + 1;

    if (signPos > 0 && text.at(signPos - 1).isSpace())
        start = signPos - 1;
    if (signPos + 1 < pos && text.at(signPos + 1).isSpace())
        end = signPos + 2;

    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.insertText(QString::fromUtf8("^"));
    editor->setTextCursor(cursor);
}

static void replacePreviousSubtractionAtCursorWithUnitConversion(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const QString text = editor->text();
    const int pos = cursor.position();
    if (pos <= 0)
        return;

    int signPos = pos - 1;
    while (signPos >= 0 && text.at(signPos).isSpace())
        --signPos;
    if (signPos < 0 || !MathDsl::isSubtractionOperatorAlias(text.at(signPos)))
        return;

    int start = signPos;
    int end = signPos + 1;

    if (signPos > 0 && text.at(signPos - 1).isSpace())
        start = signPos - 1;
    if (signPos + 1 < pos && text.at(signPos + 1).isSpace())
        end = signPos + 2;

    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    const QString insertion =
        MathDsl::buildWrappedToken(MathDsl::TransOp, MathDsl::SubWrapSp)
        + QStringLiteral("[]");
    cursor.insertText(insertion);
    cursor.setPosition(start + insertion.size() - 1);
    editor->setTextCursor(cursor);
}

static bool isBlockingBinaryOperator(const QChar& ch)
{
    return isAnyAdditionOperator(ch)
        || MathDsl::isSubtractionOperatorAlias(ch)
        || MathDsl::isDivisionOperatorAlias(ch)
        || isAnyMultiplicationOperator(ch)
        || ch == MathDsl::PowOp
        || ch == MathDsl::PercentOp
        || ch == MathDsl::BitAndOp
        || ch == MathDsl::BitOrOp
        || ch == MathDsl::Equals
        || ch == MathDsl::LessThanOp
        || ch == MathDsl::GreaterThanOp;
}

static void insertUnitConversionAtCursorWithUnitPlaceholder(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const int start = cursor.position();
    QString insertion =
        MathDsl::buildWrappedToken(MathDsl::TransOp, MathDsl::SubWrapSp)
        + QStringLiteral("[]");
    if (start > 0 && editor->text().at(start - 1).isSpace() && insertion.at(0).isSpace())
        insertion.remove(0, 1);
    cursor.insertText(insertion);
    cursor.setPosition(start + insertion.size() - 1);
    editor->setTextCursor(cursor);
}

static bool textContainsOnlyAdditionAliases(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!MathDsl::isAdditionOperatorAlias(ch))
            return false;
    }
    return true;
}

static bool isCaretOperatorAlias(const QChar& ch)
{
    // Caret may arrive as ASCII '^' or as layout/IME-specific variants
    // (for example PT dead-key composition). Keep them equivalent here.
    switch (ch.unicode()) {
    case MathDsl::PowOp.unicode():
    case UnicodeChars::ModifierLetterCircumflexAccent.unicode():
    case UnicodeChars::Caret.unicode():
    case UnicodeChars::FullwidthCircumflexAccent.unicode():
        return true;
    default:
        return false;
    }
}

static bool textContainsOnlyCaretOperators(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!isCaretOperatorAlias(ch))
            return false;
    }
    return true;
}

static bool textContainsOnlyDivisionAliases(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!MathDsl::isDivisionOperatorAlias(ch))
            return false;
    }
    return true;
}

static bool textContainsOnlySubtractionAliases(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const QChar ch : trimmed) {
        if (!MathDsl::isSubtractionOperatorAlias(ch))
            return false;
    }
    return true;
}

static bool isDeadKey(int key)
{
    return key >= Qt::Key_Dead_Grave && key <= Qt::Key_Dead_Small_Schwa;
}

static QChar previousNonSpaceChar(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i >= 0 ? text.at(i) : QChar();
}

static int previousNonSpaceIndex(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i;
}

static bool isAfterBinarySubtraction(const QString& text, int cursorPosition)
{
    const int signIndex = previousNonSpaceIndex(text, cursorPosition);
    if (signIndex < 0 || !MathDsl::isSubtractionOperatorAlias(text.at(signIndex)))
        return false;
    const int operandIndex = previousNonSpaceIndex(text, signIndex);
    if (operandIndex < 0)
        return false;

    const QChar ch = text.at(operandIndex);
    return ch.isLetterOrNumber()
        || ch == MathDsl::GroupEnd
        || ch == MathDsl::UnitEnd
        || ch == MathDsl::Deg
        || ch == UnicodeChars::MasculineOrdinalIndicator
        || ch == UnicodeChars::Prime
        || ch == UnicodeChars::DoublePrime;
}

static bool isExponentTailBeforeIndex(const QString& text, int index)
{
    if (index < 0 || index >= text.size())
        return false;

    const QChar ch = text.at(index);
    if (MathDsl::isSuperscriptPowerChar(ch))
        return true;

    if (!ch.isDigit())
        return false;

    int start = index;
    while (start >= 0 && text.at(start).isDigit())
        --start;
    const int beforeDigits = previousNonSpaceIndex(text, start + 1);
    if (beforeDigits < 0)
        return false;
    const QChar before = text.at(beforeDigits);
    return isCaretOperatorAlias(before) || before == MathDsl::PowNeg;
}

static bool isValidUnitExponentBase(const QChar& ch)
{
    return ch.isLetterOrNumber()
           || ch == MathDsl::GroupEnd
           || ch == MathDsl::UnitEnd;
}

static bool isInsideCommentFromQuestionMark(const QString& text, int cursorPosition)
{
    const int safeCursorPosition = qBound(0, cursorPosition, text.size());
    for (int i = safeCursorPosition - 1; i >= 0; --i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::CommentSep)
            return true;
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))
            return false;
    }
    return false;
}

static bool hasOnlyWhitespaceToLeft(const QString& text, int cursorPosition)
{
    const int safeCursorPosition = qBound(0, cursorPosition, text.size());
    for (int i = 0; i < safeCursorPosition; ++i) {
        if (!text.at(i).isSpace())
            return false;
    }
    return true;
}

static bool hasAnyNonWhitespace(const QString& text)
{
    for (const QChar ch : text) {
        if (!ch.isSpace())
            return true;
    }
    return false;
}

static bool isCurrencySymbolChar(const QChar& ch)
{
    return ch.category() == QChar::Symbol_Currency;
}

bool EditorUtils::isUnitIdentifierCharInEditor(const QChar& ch)
{
    return ch.isLetterOrNumber()
           || ch == QLatin1Char('_')
           || ch == UnicodeChars::MicroSign
           || ch == UnicodeChars::GreekSmallLetterMu
           || ch == UnicodeChars::GreekCapitalOmega
           || ch == UnicodeChars::OhmSign
           || ch == MathDsl::Deg
           || ch == UnicodeChars::MasculineOrdinalIndicator
           || ch == MathDsl::ArcminOp
           || ch == MathDsl::ArcsecOp
           || ch == MathDsl::ArcminOpAl1
           || ch == MathDsl::ArcsecOpAl1;
}

static bool isAllowedUnitBracketChar(const QChar& ch)
{
    return isUnitIdentifierCharInEditor(ch)
           || ch == MathDsl::GroupStart
           || ch == MathDsl::GroupEnd
           || ch == MathDsl::UnitEnd
           || ch == MathDsl::PowOp
           || MathDsl::isDivisionOperator(ch)
           || MathDsl::isMultiplicationOperator(ch);
}

static QString superscriptFromAsciiExponent(const QString& asciiExponent)
{
    QString superscript;
    superscript.reserve(asciiExponent.size());
    for (const QChar ch : asciiExponent) {
        if (ch == MathDsl::AddOp) {
            superscript += MathDsl::PowPos;
            continue;
        }
        if (MathDsl::isSubtractionOperatorAlias(ch)) {
            superscript += MathDsl::PowNeg;
            continue;
        }
        const QChar superscriptDigit = MathDsl::asciiDigitToSuperscript(ch);
        if (superscriptDigit.isNull())
            return QString();
        superscript += superscriptDigit;
    }
    return superscript;
}

static bool rewriteTrailingAsciiUnitExponentToSuperscript(Editor* editor, const QString& suffix)
{
    QTextCursor cursor = editor->textCursor();
    const QString current = editor->text();
    const int cursorPos = cursor.position();
    int pos = qBound(0, cursorPos, current.size()) - 1;
    while (pos >= 0 && current.at(pos).isSpace())
        --pos;
    if (pos < 0 || !current.at(pos).isDigit())
        return false;

    int exponentStart = pos;
    while (exponentStart >= 0 && current.at(exponentStart).isDigit())
        --exponentStart;
    ++exponentStart;

    int caretPos = exponentStart - 1;
    if (caretPos >= 1 && MathDsl::isSubtractionOperatorAlias(current.at(caretPos))
        && current.at(caretPos - 1) == MathDsl::PowOp) {
        --caretPos;
    }
    if (caretPos < 0 || current.at(caretPos) != MathDsl::PowOp)
        return false;

    const QString asciiExponent = current.mid(caretPos + 1, pos - caretPos);
    const QString superscript = superscriptFromAsciiExponent(asciiExponent);
    if (superscript.isEmpty())
        return false;

    cursor.setPosition(caretPos);
    cursor.setPosition(pos + 1, QTextCursor::KeepAnchor);
    cursor.insertText(superscript + suffix);
    editor->setTextCursor(cursor);
    return true;
}

static bool appendSuffixAfterTrailingSuperscriptExponent(Editor* editor,
                                                         const QString& suffix,
                                                         const QString& numericBaseSuffix = QString())
{
    QTextCursor cursor = editor->textCursor();
    const QString current = editor->text();
    const int cursorPos = cursor.position();
    int pos = qBound(0, cursorPos, current.size()) - 1;
    while (pos >= 0 && current.at(pos).isSpace())
        --pos;
    if (pos < 0 || !MathDsl::isSuperscriptPowerChar(current.at(pos)))
        return false;

    const int exponentEnd = pos;
    while (pos >= 0 && MathDsl::isSuperscriptPowerChar(current.at(pos)))
        --pos;
    if (pos < 0)
        return false;

    const QChar base = current.at(pos);
    if (!base.isLetterOrNumber() && base != MathDsl::GroupEnd && base != MathDsl::UnitEnd)
        return false;

    const int insertPos = exponentEnd + 1;
    cursor.setPosition(insertPos);
    // Keep numeric-exponent products visually distinct: use the caller-provided
    // numeric suffix (typically " × ") when the exponent base is numeric.
    const QString chosenSuffix = (!numericBaseSuffix.isEmpty() && base.isDigit())
        ? numericBaseSuffix
        : suffix;
    cursor.insertText(chosenSuffix);
    editor->setTextCursor(cursor);
    return true;
}

static bool rewriteTrailingSuperscriptExponentToParenthesizedAscii(Editor* editor, const QString& suffix)
{
    QTextCursor cursor = editor->textCursor();
    const QString current = editor->text();
    const int cursorPos = cursor.position();
    int pos = qBound(0, cursorPos, current.size()) - 1;
    while (pos >= 0 && current.at(pos).isSpace())
        --pos;
    if (pos < 0 || !MathDsl::isSuperscriptPowerChar(current.at(pos)))
        return false;

    const int exponentEnd = pos;
    while (pos >= 0 && MathDsl::isSuperscriptPowerChar(current.at(pos)))
        --pos;
    if (pos < 0)
        return false;

    const QChar base = current.at(pos);
    if (!base.isLetterOrNumber() && base != MathDsl::GroupEnd && base != MathDsl::UnitEnd)
        return false;

    const int exponentStart = pos + 1;
    QString asciiExponent;
    asciiExponent.reserve(exponentEnd - exponentStart + 1);
    for (int i = exponentStart; i <= exponentEnd; ++i) {
        const QChar ch = current.at(i);
        if (MathDsl::isSuperscriptDigit(ch)) {
            const QChar asciiDigit = MathDsl::superscriptDigitToAscii(ch);
            if (asciiDigit.isNull())
                return false;
            asciiExponent += asciiDigit;
            continue;
        }
        if (ch == MathDsl::PowNeg) {
            asciiExponent += MathDsl::SubOpAl1;
            continue;
        }
        if (ch == MathDsl::PowPos) {
            asciiExponent += MathDsl::AddOp;
            continue;
        }
        return false;
    }
    if (asciiExponent.isEmpty())
        return false;

    const QString replacement = QStringLiteral("^(%1%2)").arg(asciiExponent, suffix);
    cursor.setPosition(exponentStart);
    cursor.setPosition(exponentEnd + 1, QTextCursor::KeepAnchor);
    cursor.insertText(replacement);
    cursor.setPosition(exponentStart + replacement.size() - 1);
    editor->setTextCursor(cursor);
    return true;
}

static QString renderUnitAsciiExponentsAsSuperscripts(const QString& unitText)
{
    static const QRegularExpression exponentPattern(
        QStringLiteral(R"(\^(?:\(([−-]?)(\d+)\)|([−-]?)(\d+)))"));

    QString output;
    output.reserve(unitText.size());
    int lastPos = 0;
    auto it = exponentPattern.globalMatch(unitText);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        output += unitText.mid(lastPos, match.capturedStart() - lastPos);

        QString sign = match.captured(1);
        QString digits = match.captured(2);
        if (digits.isEmpty()) {
            sign = match.captured(3);
            digits = match.captured(4);
        }

        if (!sign.isEmpty() && sign != QLatin1String("-") && sign != QString(MathDsl::SubOp)) {
            output += match.captured(0);
        } else {
            if (!sign.isEmpty())
                output += MathDsl::PowNeg;
            for (const QChar ch : digits) {
                const QChar superscript = MathDsl::asciiDigitToSuperscript(ch);
                output += superscript.isNull() ? ch : superscript;
            }
        }

        lastPos = match.capturedEnd();
    }
    output += unitText.mid(lastPos);
    return output;
}

QString EditorUtils::normalizeTypedTextForSquareBracketContext(const QString& surroundingText,
                                                         int cursorPosition,
                                                         QString text)
{
    QString normalized;
    normalized.reserve(text.size());
    const auto previousNonSpaceBefore = [](const QString& source, int fromExclusive) {
        int i = qBound(0, fromExclusive, source.size()) - 1;
        while (i >= 0 && source.at(i).isSpace())
            --i;
        return i >= 0 ? source.at(i) : QChar();
    };

    const int cursor = qBound(0, cursorPosition, surroundingText.size());
    QChar previous = previousNonSpaceBefore(surroundingText, cursor);
    int previousIndex = cursor - 1;
    while (previousIndex >= 0 && surroundingText.at(previousIndex).isSpace())
        --previousIndex;
    QChar previousPrevious = previousNonSpaceBefore(surroundingText, previousIndex);
    int previousPreviousIndex = previousIndex - 1;
    while (previousPreviousIndex >= 0 && surroundingText.at(previousPreviousIndex).isSpace())
        --previousPreviousIndex;
    QChar previousThird = previousNonSpaceBefore(surroundingText, previousPreviousIndex);
    const auto initialParenthesizedExponentDepth = [&]() {
        int depth = 0;
        const int end = qBound(0, cursorPosition, surroundingText.size());
        for (int idx = 0; idx < end; ++idx) {
            const QChar current = surroundingText.at(idx);
            if (current == MathDsl::GroupStart) {
                const QChar beforeOpen = previousNonSpaceBefore(surroundingText, idx);
                if (beforeOpen == MathDsl::PowOp) {
                    ++depth;
                } else if (depth > 0) {
                    ++depth;
                }
            } else if (current == MathDsl::GroupEnd && depth > 0) {
                --depth;
            }
        }
        return depth;
    };
    int parenthesizedExponentDepth = initialParenthesizedExponentDepth();

    for (int i = 0; i < text.size(); ++i) {
        QChar ch = text.at(i);

        if (MathDsl::isAdditionOperatorAlias(ch)) {
            return QString();
        }

        if (MathDsl::isDivisionOperatorAlias(ch))
            ch = MathDsl::DivOp;

        // Keep unit-symbol aliases normalized as users type inside [].
        if (ch == UnicodeChars::OhmSign)
            ch = UnicodeChars::GreekCapitalOmega;
        else if (ch == UnicodeChars::GreekSmallLetterMu)
            ch = UnicodeChars::MicroSign;
        else if (ch == UnicodeChars::MasculineOrdinalIndicator)
            ch = MathDsl::Deg;
        else if (ch == MathDsl::ArcminOpAl1)
            ch = MathDsl::ArcminOp;
        else if (ch == MathDsl::ArcsecOpAl1)
            ch = MathDsl::ArcsecOp;

        if (MathDsl::isSubtractionOperatorAlias(ch)) {
            const bool afterExponentStart =
                previous == MathDsl::PowOp
                || previous == MathDsl::PowNeg
                || (previous == MathDsl::GroupStart && previousPrevious == MathDsl::PowOp);
            if (!afterExponentStart)
                return QString();
            ch = MathDsl::SubOp;
        }

        if (isUnitIdentifierCharInEditor(ch) && !ch.isDigit()) {
            if (ch == QLatin1Char('e') || ch == QLatin1Char('E')) {
                const bool inExponentTypingPosition =
                    previous == MathDsl::PowOp
                    || parenthesizedExponentDepth > 0
                    || previousPrevious == MathDsl::PowOp;
                if (inExponentTypingPosition)
                    return QString();
            }

            const bool rightAfterExponentStart =
                previous == MathDsl::PowOp
                || (previous == MathDsl::GroupStart && previousPrevious == MathDsl::PowOp);
            if (rightAfterExponentStart)
                return QString();
        }

        if (previous == MathDsl::DivOp) {
            if (parenthesizedExponentDepth > 0) {
                const bool isValidExponentDenominatorDigit = ch.isDigit();
                if (!isValidExponentDenominatorDigit)
                    return QString();
            } else {
                const bool isValidUnitDenominator =
                    (isUnitIdentifierCharInEditor(ch) && !ch.isDigit())
                    || ch == MathDsl::GroupStart;
                if (!isValidUnitDenominator)
                    return QString();
            }
        }

        if (ch == MathDsl::DotSep || ch == MathDsl::CommaSep) {
            if (parenthesizedExponentDepth <= 0 || !previous.isDigit())
                return QString();

            int idx = normalized.size() - 1;
            while (idx >= 0 && normalized.at(idx).isDigit())
                --idx;
            if (idx >= 0 && normalized.at(idx) == MathDsl::DotSep)
                return QString();

            ch = MathDsl::DotSep;
        }

        if (MathDsl::isDivisionOperator(ch)) {
            if (MathDsl::isDivisionOperator(previous))
                return QString();
            if (MathDsl::isMultiplicationOperator(previous)) {
                return QString();
            }
            const bool afterExponentStart =
                previous == MathDsl::PowOp
                || previous == MathDsl::PowNeg
                || (previous == MathDsl::GroupStart && previousPrevious == MathDsl::PowOp);
            const bool afterSignedExponentStart =
                MathDsl::isSubtractionOperatorAlias(previous)
                && (previousPrevious == MathDsl::PowOp
                    || (previousPrevious == MathDsl::GroupStart && previousThird == MathDsl::PowOp));
            if (afterExponentStart || afterSignedExponentStart)
                return QString();
        }

        if (ch == MathDsl::PowOp) {
            const bool validExponentBase =
                previous.isLetterOrNumber()
                || previous == MathDsl::GroupEnd
                || previous == MathDsl::UnitEnd;
            if (!validExponentBase)
                return QString();
        }

        if (ch == QLatin1Char(' ')) {
            if (previous.isNull()
                || previous == MathDsl::PowOp
                || previous == MathDsl::GroupStart
                || MathDsl::isMultiplicationOperator(previous)) {
                return QString();
            }
            ch = MathDsl::MulDotOp;
        } else if (MathDsl::isMultiplicationOperatorAlias(ch, true)) {
            if (!MathDsl::isMultiplicationOperator(ch))
                ch = MathDsl::MulCrossOp;
        }

        if (!isAllowedUnitBracketChar(ch) && ch != MathDsl::SubOp)
            return QString();

        normalized += ch;
        if (!ch.isSpace()) {
            if (ch == MathDsl::GroupStart) {
                if (previous == MathDsl::PowOp)
                    ++parenthesizedExponentDepth;
                else if (parenthesizedExponentDepth > 0)
                    ++parenthesizedExponentDepth;
            } else if (ch == MathDsl::GroupEnd && parenthesizedExponentDepth > 0) {
                --parenthesizedExponentDepth;
            }
            previousThird = previousPrevious;
            previousPrevious = previous;
            previous = ch;
        }
    }

    return normalized;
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

void Editor::insert(const QString& text)
{
    // Inserted fragments may belong to an existing comment even without a '?'.
    // Use the start of a selection, since the selected delimiter may be removed.
    if (!Settings::instance()->automaticInputAdjustments
        || isInsideCommentFromQuestionMark(this->text(), textCursor().selectionStart())) {
        insertPlainText(text);
        updateHeightAndEnsureCursorVisible();
        return;
    }

    QString normalized = normalizeExpressionTypedInEditor(text);
    const QString normalizedTrimmed = normalized.trimmed();
    const int pos = textCursor().position();
    const QString surroundingText = this->text();
    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        surroundingText,
        pos);

    if (squareBracketContext) {
        normalized = normalizeTypedTextForSquareBracketContext(
            surroundingText,
            pos,
            normalized);
        if (normalized.isEmpty())
            return;
    }

    // Reject repeated exponent operators when the nearest left non-space is
    // already a caret operator, regardless of how caret is encoded.
    if (textContainsOnlyCaretOperators(normalized)
        || textContainsOnlyCaretOperators(normalizedTrimmed)) {
        const QChar prev = previousNonSpaceChar(this->text(), pos);
        if (isCaretOperatorAlias(prev))
            return;
    }

    if (textContainsOnlyAdditionAliases(normalized)
        || textContainsOnlyAdditionAliases(normalizedTrimmed)) {
        const QChar prev = previousNonSpaceChar(this->text(), pos);
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp;
        if (prevIsBlockingOperator)
            return;

        normalized = EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            this->text(),
            pos,
            QString(MathDsl::AddOp));
    }

    insertPlainText(normalized);
    updateHeightAndEnsureCursorVisible();
}

void Editor::doBackspace()
{
    QTextCursor cursor = textCursor();

    const int groupedLength = Settings::instance()->automaticInputAdjustments && !cursor.hasSelection()
        ? groupedTokenLengthBefore(toPlainText(), cursor.position())
        : 0;
    if (groupedLength > 0) {
        cursor.setPosition(cursor.position() - groupedLength, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
        return;
    }

    cursor.deletePreviousChar();
    setTextCursor(cursor);
}

void Editor::doDelete()
{
    QTextCursor cursor = textCursor();

    const int groupedLength = Settings::instance()->automaticInputAdjustments && !cursor.hasSelection()
        ? groupedTokenLengthAfter(toPlainText(), cursor.position())
        : 0;
    if (groupedLength > 0) {
        cursor.setPosition(cursor.position() + groupedLength, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
        return;
    }

    cursor.deleteChar();
    setTextCursor(cursor);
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


void Editor::insertFromMimeData(const QMimeData* source)
{
    if (!source->text().contains(RegExpPatterns::lineBreak())
        && isInsideCommentFromQuestionMark(text(), textCursor().selectionStart())) {
        insert(source->text());
        return;
    }

    const QStringList expressions = EditorUtils::parsePastedExpressionsImpl(
        source->text(), [](const QString& text) { return text; });

    if (expressions.isEmpty())
        return;

    if (expressions.size() == 1) {
        // Insert text manually to make sure expression does not contain new line characters
        insert(expressions.at(0));
        return;
    }
    emit bulkEvaluationStarted();
    for (int i = 0; i < expressions.size(); ++i) {
        insert(expressions.at(i));
        evaluate();
    }
    emit bulkEvaluationFinished();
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

void Editor::refreshKeyBindings()
{
    for (const KeyBindings::Action& definition : KeyBindings::editorActions()) {
        QAction* action = m_keyBindingActions.value(definition.id);
        if (!action) {
            action = new QAction(this);
            action->setObjectName(QStringLiteral("KeyBinding.") + definition.id);
            action->setShortcutContext(Qt::WidgetShortcut);
            addAction(action);
            connect(action, &QAction::triggered, this, [this, id = definition.id]() {
                triggerKeyBinding(id);
            });
            m_keyBindingActions.insert(definition.id, action);
        }
        action->setText(definition.label);
        action->setShortcuts(KeyBindings::shortcuts(definition, Settings::instance()->keyBindings));
    }
    updateHistoryKeyBindings();
}

bool Editor::historyKeyBindingEnabled(const QString& id) const
{
    if (!m_historyArrowNavigationEnabled)
        return false;
    const Settings* settings = Settings::instance();
    return settings->keyBindings.contains(id)
        || settings->upDownArrowBehavior == Settings::UpDownArrowBehaviorAlways
        || (settings->upDownArrowBehavior == Settings::UpDownArrowBehaviorSingleLineOnly
            && height() <= sizeHint().height());
}

void Editor::updateHistoryKeyBindings()
{
    for (const QString& id : {QStringLiteral("editorHistoryPrevious"), QStringLiteral("editorHistoryNext")}) {
        if (QAction* action = m_keyBindingActions.value(id))
            action->setEnabled(historyKeyBindingEnabled(id));
    }
    for (const QString& id : {QStringLiteral("settingsDisplayZoomIn"), QStringLiteral("settingsDisplayZoomOut")}) {
        if (QAction* action = m_keyBindingActions.value(id))
            action->setEnabled(m_historyArrowNavigationEnabled);
    }
}

void Editor::triggerKeyBinding(const QString& id)
{
    if (id == QLatin1String("editorConstants")) {
        showConstantCompletion();
    } else if (id == QLatin1String("editorHistoryPrevious")) {
        m_currentAutoCalcDismissed = true;
        historyBack();
    } else if (id == QLatin1String("editorHistoryNext")) {
        m_currentAutoCalcDismissed = true;
        historyForward();
    } else if (id == QLatin1String("settingsDisplayZoomIn")) {
        emit shiftUpPressed();
    } else if (id == QLatin1String("settingsDisplayZoomOut")) {
        emit shiftDownPressed();
    } else if (id == QLatin1String("resultsScrollPageUp")) {
        emit pageUpPressed();
    } else if (id == QLatin1String("resultsScrollPageDown")) {
        emit pageDownPressed();
    } else if (id == QLatin1String("resultsScrollLineUp")) {
        emit shiftPageUpPressed();
    } else if (id == QLatin1String("resultsScrollLineDown")) {
        emit shiftPageDownPressed();
    } else if (id == QLatin1String("resultsScrollTop")) {
        emit controlPageUpPressed();
    } else if (id == QLatin1String("resultsScrollBottom")) {
        emit controlPageDownPressed();
    }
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

bool Editor::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        updateHistoryKeyBindings();
        if (reservesCompletionKey(keyEvent)) {
            keyEvent->accept();
            return true;
        }
        for (QAction* action : m_keyBindingActions) {
            if (!action->isEnabled())
                continue;
            for (const QKeySequence& sequence : action->shortcuts()) {
                if (KeyBindings::startsWith(sequence, keyEvent)) {
                    keyEvent->ignore();
                    return true;
                }
            }
        }
    }
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Tab && m_completion->handleEditorKeyPress(keyEvent))
            return true;
    }

    return QPlainTextEdit::event(event);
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

void Editor::keyPressEvent(QKeyEvent* event)
{
    if (m_completion->isVisible())
        m_completionTimer->stop();
    if (m_completion->handleEditorKeyPress(event))
        return;

    // Commands run before opening an edit block, so a popup cannot emit an
    // unrelated textChanged signal and lose focus to the active pane.
    updateHistoryKeyBindings();
    for (auto action = m_keyBindingActions.cbegin(); action != m_keyBindingActions.cend(); ++action) {
        if (action.value()->isEnabled()
            && KeyBindings::matchesSingleKey(action.value()->shortcuts(), event)) {
            triggerKeyBinding(action.key());
            event->accept();
            return;
        }
    }
    if (KeyBindings::suppressStandardKey(Settings::instance()->keyBindings, event)) {
        event->accept();
        return;
    }

    // Shortcut text can contain control characters or printable letters.
    // Let Qt perform the edit before any expression insertion rules run.
    if (event->matches(QKeySequence::Undo)
        || event->matches(QKeySequence::Redo)
        || event->matches(QKeySequence::Cut)
        || event->matches(QKeySequence::Paste)) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }
    if (event->matches(QKeySequence::Copy)) {
        emit copySequencePressed();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        QPlainTextEdit::keyPressEvent(event);
        if (textCursor().hasSelection())
            checkSelectionAutoCalc();
        else
            checkAutoCalc();
        event->accept();
        return;
    }

    const bool hasPrintableTextPayload =
        !event->text().isEmpty()
        && (event->key() < Qt::Key_Escape || event->key() == Qt::Key_unknown)
        && std::all_of(event->text().cbegin(), event->text().cend(),
                       [](const QChar& ch) { return ch.isPrint(); });

    // Keep a typed key and its automatic rewrites together, while preventing
    // consecutive digits from merging into one undo step.
    const QScopedValueRollback<bool> inputEdit(m_inputEditInProgress, hasPrintableTextPayload);
    QTextCursor editCursor = textCursor();
    if (hasPrintableTextPayload)
        editCursor.beginEditBlock();
    const auto finishEdit = qScopeGuard([&]() {
        if (hasPrintableTextPayload)
            editCursor.endEditBlock();
    });

    int key = event->key();
    switch (key) {
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
        m_currentAutoCalcDismissed = true;
        break;
    default:
        break;
    }
    switch (key) {
    case Qt::Key_Tab:
        // setTabChangesFocus() still allows entering a Tab character when
        // there's no other widgets to change focus to. To avoid that,
        // explicitly consume any Tabs that make it here.
        event->accept();
        return;

    case Qt::Key_Enter:
    case Qt::Key_Return:
        triggerEnter();
        event->accept();
        return;

    case Qt::Key_Escape:
        m_currentAutoCalcDismissed = true;
        emit escapePressed();
        event->accept();
        return;

    case Qt::Key_Up:
    case Qt::Key_Down:
        QPlainTextEdit::keyPressEvent(event);
        event->accept();
        return;

    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        QPlainTextEdit::keyPressEvent(event);
        event->accept();
        return;


    default:
        break;
    }

    if (!Settings::instance()->automaticInputAdjustments) {
        // Keep calculator commands above, but let Qt edit every character as
        // ordinary text, including operators and incomplete expressions.
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    const int cursorPosition = textCursor().position();
    if (isInsideCommentFromQuestionMark(text(), textCursor().selectionStart())
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && hasPrintableTextPayload) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        text(),
        cursorPosition);
    const bool rightOfOpeningSquareBracket = squareBracketContext
        && isRightOfOpeningSquareBracketWithOnlySpaces(text(), cursorPosition);
    const bool emptyOrOnlySpacesUnitContext = squareBracketContext
        && isCurrentUnitContextEmptyOrOnlySpaces(text(), cursorPosition);

    if (squareBracketContext
        && isDeadKey(key)
        && key != Qt::Key_Dead_Circumflex
        && key != Qt::Key_Dead_Acute
        && key != Qt::Key_Dead_Diaeresis) {
        event->accept();
        return;
    }

    const auto implicitMulPrefixForTypedChar = [this](QChar typedChar) {
        const QString typedText(typedChar);
        const QString adjusted =
            EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                textCursor().position(),
                typedText);
        if (adjusted.size() > typedText.size() && adjusted.endsWith(typedText))
            return adjusted.left(adjusted.size() - typedText.size());
        return QString();
    };

    const QString normalizedEventText = hasPrintableTextPayload
        ? normalizeExpressionTypedInEditor(event->text()) : QString();
    const auto isOperatorLikeSingleCharInput = [](const QString& input) {
        if (input.size() != 1)
            return false;
        const QChar ch = input.at(0);
        return EditorUtils::isAnyOperator(ch)
               || MathDsl::isAdditionOperatorAlias(ch)
               || MathDsl::isSubtractionOperatorAlias(ch)
               || MathDsl::isDivisionOperatorAlias(ch)
               || MathDsl::isMultiplicationOperatorAlias(ch, true);
    };

    if (emptyOrOnlySpacesUnitContext
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && (key == Qt::Key_Space
            || isAnyOperatorKey(key)
            || isOperatorLikeSingleCharInput(event->text())
            || isOperatorLikeSingleCharInput(normalizedEventText))) {
        event->accept();
        return;
    }

    if (!textCursor().hasSelection()
        && (hasPrintableTextPayload || isDeadKey(key))
        && hasOnlyWhitespaceToLeft(text(), cursorPosition)) {
        const bool autoAnsEnabledForStart = Settings::instance()->autoAns;
        // When "Auto-insert ans..." is off, treat expression start as a strict
        // allowlist gate. This blocks layout-specific AltGr/dead-key symbols
        // from bypassing leading-operator restrictions.
        //
        // When it is on, apply the same gate but allow +/*//^ starters too so
        // main-window auto-ans rewrite can still trigger.
        const QString typedCandidate =
            !normalizedEventText.isEmpty() ? normalizedEventText : event->text();
        if (!typedCandidate.isEmpty()) {
            const bool allAllowed = std::all_of(
                typedCandidate.cbegin(),
                typedCandidate.cend(),
                [autoAnsEnabledForStart](const QChar& ch) {
                    return ch.isSpace()
                           || ch == MathDsl::DotSep
                           || ch == MathDsl::CommaSep
                           || EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabledForStart);
                });
            if (!allAllowed) {
                event->accept();
                return;
            }
        } else if (isDeadKey(key)
                   && key != Qt::Key_Dead_Tilde
                   && (key != Qt::Key_Dead_Circumflex || !autoAnsEnabledForStart)) {
            event->accept();
            return;
        }
    }

    const auto tryHandleSuperscriptExponentTyping = [&]() -> bool {
        if ((event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
            || textCursor().hasSelection()
            || normalizedEventText.size() != 1) {
            return false;
        }

        const QChar typed = normalizedEventText.at(0);
        const bool isTypedDigit = typed.isDigit();
        const bool isTypedMinus = MathDsl::isSubtractionOperatorAlias(typed)
                                  || typed == MathDsl::PowNeg;
        if (!isTypedDigit && !isTypedMinus)
            return false;

        const int cursorPos = textCursor().position();
        const int prevIndex = previousNonSpaceIndex(text(), cursorPos);
        if (prevIndex < 0)
            return false;
        const QChar prev = text().at(prevIndex);
        const int baseIndex = previousNonSpaceIndex(text(), prevIndex);
        const QChar baseBeforeCaret = baseIndex >= 0 ? text().at(baseIndex) : QChar();
        const bool afterCaret = isCaretOperatorAlias(prev);
        const bool continuingSuperscript = prev == MathDsl::PowNeg
                                           || MathDsl::isSuperscriptDigit(prev);
        const bool chainedAfterSuperscriptBase =
            afterCaret && MathDsl::isSuperscriptPowerChar(baseBeforeCaret);

        if (!afterCaret && !continuingSuperscript)
            return false;
        if (isTypedMinus && (!afterCaret || chainedAfterSuperscriptBase || continuingSuperscript))
            return false;

        const QChar superscript = isTypedDigit
            ? MathDsl::asciiDigitToSuperscript(typed)
            : MathDsl::PowNeg;
        if (superscript.isNull())
            return false;

        QTextCursor cursor = textCursor();
        if (afterCaret) {
            cursor.setPosition(prevIndex);
            cursor.setPosition(prevIndex + 1, QTextCursor::KeepAnchor);
            cursor.insertText(QString(superscript));
        } else {
            cursor.insertText(QString(superscript));
        }
        setTextCursor(cursor);
        event->accept();
        return true;
    };
    if (tryHandleSuperscriptExponentTyping())
        return;

    const auto tryHandleTypedGroupStart = [&]() -> bool {
        if (textCursor().hasSelection())
            return false;

        QTextCursor cursor = textCursor();
        const int position = cursor.position();
        const bool shouldAutoInsertGroupEnd = hasOnlySpacesToRight(text(), position);
        const QString insertedGroupStart = QString(MathDsl::GroupStart);
        const QString insertedGroupPair =
            QString(MathDsl::GroupStart) + QString(MathDsl::GroupEnd);
        cursor.insertText(shouldAutoInsertGroupEnd ? insertedGroupPair : insertedGroupStart);
        cursor.setPosition(position + 1);
        setTextCursor(cursor);
        event->accept();
        return true;
    };

    if (key == Qt::Key_Dead_Circumflex) {
        // PT and similar layouts emit a dead-circumflex key before commit.
        // Consume it when a caret is already on the left to avoid a second
        // pending caret from composition.
        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        if (squareBracketContext && !isValidUnitExponentBase(prev)) {
            event->accept();
            return;
        }
        if (isCaretOperatorAlias(prev)) {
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
        insert(QStringLiteral("^"));
        event->accept();
        return;
    }

    const bool isTypedTilde =
        key == Qt::Key_Dead_Tilde
        || key == Qt::Key_AsciiTilde
        || event->text() == QLatin1String("~")
        || normalizedEventText == QLatin1String("~");
    if (isTypedTilde) {
        if (squareBracketContext) {
            event->accept();
            return;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        const bool prevAllowsUnaryTilde =
            prev.isNull()
            || prev == MathDsl::GroupStart
            || prev == MathDsl::UnitStart
            || isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || isCaretOperatorAlias(prev);
        if (prevAllowsUnaryTilde) {
            insert(QStringLiteral("~"));
        }
        event->accept();
        return;
    }

    if (textContainsOnlyAdditionAliases(event->text())
        || textContainsOnlyAdditionAliases(normalizedEventText)) {
        if (squareBracketContext) {
            event->accept();
            return;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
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
                textCursor().position(),
                QString(MathDsl::AddOp));
        if (!singlePlusAdjusted.isEmpty())
            insert(singlePlusAdjusted);
        event->accept();
        return;
    }

    // Use the layout's text payload before falling back to the logical key.
    // Shift+Key_Equal can produce '=' on Portuguese keyboards, not just '+'.
    const bool isTypedPlus =
        normalizedTypedCharFromEvent(event, normalizedEventText) == MathDsl::AddOp;
    if (isTypedPlus) {
        if (squareBracketContext) {
            event->accept();
            return;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        if (isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp) {
            event->accept();
            return;
        }
    }

    const bool isTypedCaret =
        key == Qt::Key_AsciiCircum
        || textContainsOnlyCaretOperators(event->text())
        || textContainsOnlyCaretOperators(normalizedEventText);
    if (isTypedCaret) {
        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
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

    if (squareBracketContext
        && (textContainsOnlyDivisionAliases(event->text())
            || textContainsOnlyDivisionAliases(normalizedEventText))) {
        rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
        const int cursorPos = textCursor().position();
        const QChar previous = previousNonSpaceChar(text(), cursorPos);
        if (MathDsl::isDivisionOperatorAlias(previous)) {
            int previousIndex = qBound(0, cursorPos, text().size()) - 1;
            while (previousIndex >= 0 && text().at(previousIndex).isSpace())
                --previousIndex;
            if (previousIndex >= 1 && text().at(previousIndex - 1) == MathDsl::PowOp) {
                auto cursor = textCursor();
                cursor.setPosition(previousIndex + 1);
                cursor.deletePreviousChar();
                setTextCursor(cursor);
                event->accept();
                return;
            }
        }
        const QString adjusted = normalizeTypedTextForSquareBracketContext(
            text(),
            textCursor().position(),
            QString(MathDsl::DivOp));
        if (!adjusted.isEmpty())
            insert(adjusted);
        event->accept();
        return;
    }
    if (squareBracketContext
        && (event->text() == QLatin1String("]") || key == Qt::Key_BracketRight)
        && !textCursor().hasSelection()) {
        const QString currentText = text();
        const int cursorPos = textCursor().position();
        const int openPos = currentText.lastIndexOf(MathDsl::UnitStart, cursorPos - 1);
        if (openPos >= 0) {
            QTextCursor cursor = textCursor();
            const QString unitBody = currentText.mid(openPos + 1, cursorPos - (openPos + 1));
            const QString normalizedBody = renderUnitAsciiExponentsAsSuperscripts(unitBody);
            cursor.setPosition(openPos + 1);
            cursor.setPosition(cursorPos, QTextCursor::KeepAnchor);
            cursor.insertText(normalizedBody);
            cursor.insertText(QStringLiteral("]"));
            setTextCursor(cursor);
            event->accept();
            return;
        }
    }
    if (squareBracketContext
        && !normalizedEventText.isEmpty()
        && std::all_of(normalizedEventText.cbegin(), normalizedEventText.cend(), isTypedMultiplicationCharacter)) {
        rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
    }

    const bool isTypedGroupStart =
        key == Qt::Key_ParenLeft
        || event->text() == QLatin1String("(")
        || normalizedEventText == QLatin1String("(");
    if (isTypedGroupStart && tryHandleTypedGroupStart())
        return;

    const bool isTypedRadixSeparator =
        key == Qt::Key_Period
        || key == Qt::Key_Comma
        || event->text() == QLatin1String(".")
        || event->text() == QLatin1String(",")
        || normalizedEventText == QLatin1String(".")
        || normalizedEventText == QLatin1String(",");
    if (isTypedRadixSeparator) {
        const QChar typed = normalizedTypedCharFromEvent(event, normalizedEventText);
        const QString radix(typed == MathDsl::CommaSep || typed == MathDsl::DotSep
                            ? typed : key == Qt::Key_Comma ? MathDsl::CommaSep : MathDsl::DotSep);
        if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            const QString left = text().left(textCursor().selectionStart());
            const Tokens tokens = evaluator()->scan(left);
            if (!squareBracketContext && !tokens.isEmpty()
                && tokens.last().isNumber()
                && tokens.last().pos() + tokens.last().size() == left.size()
                && tokens.last().text().startsWith(MathDsl::HexPrefix, Qt::CaseInsensitive)) {
                // Hex digits A-F belong to the number, so punctuation after
                // them must not start an implicit multiplication.
                insert(radix);
                event->accept();
                return;
            }
            if (rewriteTrailingSuperscriptExponentToParenthesizedAscii(this, radix)) {
                event->accept();
                return;
            }
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            const bool startsNewDecimalAfterOperator =
                prev.isNull()
                || prev == MathDsl::AddOp
                || MathDsl::isSubtractionOperatorAlias(prev)
                || MathDsl::isMultiplicationOperator(prev)
                || MathDsl::isMultiplicationOperatorAlias(prev, true)
                || MathDsl::isDivisionOperator(prev)
                || MathDsl::isDivisionOperatorAlias(prev)
                || prev == MathDsl::PercentOp
                || prev == MathDsl::PowOp
                || prev == MathDsl::BitAndOp
                || prev == MathDsl::BitOrOp
                || prev == MathDsl::Equals
                || prev == MathDsl::LessThanOp
                || prev == MathDsl::GreaterThanOp;
            if (startsNewDecimalAfterOperator) {
                insert(QStringLiteral("0") + radix);
                event->accept();
                return;
            }
            if (prev == MathDsl::GroupEnd
                || prev == MathDsl::UnitEnd
                || prev.isLetter()) {
                QString prefix = MathDsl::buildWrappedToken(MathDsl::MulCrossOp, MathDsl::MulCrossWrapSp);
                const int pos = textCursor().position();
                if (pos > 0 && text().at(pos - 1).isSpace() && !prefix.isEmpty() && prefix.at(0).isSpace())
                    prefix.remove(0, 1);
                insert(prefix + QStringLiteral("0") + radix);
                event->accept();
                return;
            }
            if (!prev.isDigit() && prev != MathDsl::DotSep && prev != MathDsl::CommaSep) {
                event->accept();
                return;
            }
        }
        if (event->modifiers() == Qt::KeypadModifier) {
            insert(radix);
            event->accept();
            return;
        }
    }

    const QChar typedForRules = normalizedTypedCharFromEvent(event, normalizedEventText);
    if (key != Qt::Key_Enter
        && key != Qt::Key_Return
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && !textCursor().hasSelection()
        && !typedForRules.isNull()) {
        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        const auto isGroupStartLetterDigitOrCurrency = [](const QChar& ch) {
            return ch == MathDsl::GroupStart
                || ch == MathDsl::ListStart
                || ch.isLetter()
                || ch.isDigit()
                || isCurrencySymbolChar(ch);
        };

        if (typedForRules == MathDsl::GreaterThanOp
            && MathDsl::isSubtractionOperatorAlias(prev)) {
            replacePreviousSubtractionAtCursorWithUnitConversion(this);
            event->accept();
            return;
        }
        if (typedForRules == MathDsl::SubOp
            && MathDsl::isSubtractionOperatorAlias(prev)) {
            if (isAfterBinarySubtraction(text(), cursorPosition))
                insert(QString(MathDsl::SubOp));
            event->accept();
            return;
        }
        if (typedForRules == MathDsl::TransOp && !squareBracketContext) {
            insertUnitConversionAtCursorWithUnitPlaceholder(this);
            event->accept();
            return;
        }
        if (typedForRules == MathDsl::LessThanOp || typedForRules == MathDsl::GreaterThanOp) {
            const int pos = textCursor().position();
            const QString wrappedShift =
                typedForRules == MathDsl::LessThanOp ? wrappedShiftLeftToken()
                                                     : wrappedShiftRightToken();
            if (pos >= wrappedShift.size()
                && text().mid(pos - wrappedShift.size(), wrappedShift.size()) == wrappedShift) {
                event->accept();
                return;
            }
            if (isBlockingBinaryOperator(prev)) {
                event->accept();
                return;
            }
        }

        if (MathDsl::isSubtractionOperatorAlias(prev)
            || isAnyAdditionOperator(prev)
            || MathDsl::isDivisionOperatorAlias(prev)) {
            const bool isRadixSeparator =
                typedForRules == MathDsl::DotSep || typedForRules == MathDsl::CommaSep;
            const bool isUnitConversionTail =
                MathDsl::isSubtractionOperatorAlias(prev)
                && typedForRules == MathDsl::GreaterThanOp;
            const bool isUnaryMinus =
                acceptsUnaryMinusAfter(prev)
                && MathDsl::isSubtractionOperatorAlias(typedForRules);
            if (!isGroupStartLetterDigitOrCurrency(typedForRules)
                && !isRadixSeparator
                && !isUnitConversionTail
                && !isUnaryMinus) {
                event->accept();
                return;
            }
        } else if (isCaretOperatorAlias(prev)) {
            if (!(MathDsl::isSubtractionOperatorAlias(typedForRules)
                  || typedForRules == MathDsl::GroupStart
                  || typedForRules == MathDsl::ListStart
                  || typedForRules.isLetter()
                  || typedForRules.isDigit()
                  || isCurrencySymbolChar(typedForRules))) {
                event->accept();
                return;
            }
        } else if (isAnyMultiplicationOperator(prev)) {
            if (typedForRules == MathDsl::GroupStart
                || typedForRules == MathDsl::ListStart
                || typedForRules.isLetter()
                || isCurrencySymbolChar(typedForRules)
                || (typedForRules.isDigit() && !squareBracketContext)
                || (MathDsl::isSubtractionOperatorAlias(typedForRules) && !squareBracketContext)) {
                // Allowed as-is.
            } else if (isAnyMultiplicationOperator(typedForRules)) {
                const int prevIndex = previousNonSpaceIndex(text(), cursorPosition);
                const int beforePrevIndex = previousNonSpaceIndex(text(), prevIndex);
                if (beforePrevIndex >= 0 && isExponentTailBeforeIndex(text(), beforePrevIndex)) {
                    event->accept();
                    return;
                }
                replacePreviousOperatorAtCursorWithCaret(this);
                event->accept();
                return;
            } else {
                event->accept();
                return;
            }
        }
    }

    if (rightOfOpeningSquareBracket
        && (isAnyOperatorKey(key)
            || (event->text().size() == 1
                && EditorUtils::isAnyOperator(event->text().at(0)))
            || (normalizedEventText.size() == 1
                && EditorUtils::isAnyOperator(normalizedEventText.at(0))))) {
        event->accept();
        return;
    }

    if ((event->text() == QLatin1String("[") || key == Qt::Key_BracketLeft)
        && !textCursor().hasSelection()) {
        if (squareBracketContext) {
            event->accept();
            return;
        }
        const QChar previous = previousNonSpaceChar(text(), textCursor().position());
        if (previous == MathDsl::UnitEnd) {
            event->accept();
            return;
        }
        QTextCursor cursor = textCursor();
        const int position = cursor.position();
        const bool shouldAutoInsertUnitEnd = hasOnlySpacesToRight(text(), position);
        const bool shouldInsertValueUnitSpace =
            previous == MathDsl::GroupEnd
            || !implicitMulPrefixForTypedChar(MathDsl::UnitStart).isEmpty();
        const QString prefix = shouldInsertValueUnitSpace
            ? QString(MathDsl::QuantSp)
            : QString();
        if (shouldInsertValueUnitSpace) {
            int left = position;
            while (left > 0 && text().at(left - 1).isSpace())
                --left;
            if (left < position) {
                cursor.setPosition(left);
                cursor.setPosition(position, QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
            }
        }
        const int insertionPosition = cursor.position();
        QString insertedUnit = prefix + MathDsl::UnitStart;
        if (shouldAutoInsertUnitEnd)
            insertedUnit += MathDsl::UnitEnd;
        cursor.insertText(insertedUnit);
        cursor.setPosition(insertionPosition + prefix.size() + 1);
        setTextCursor(cursor);
        event->accept();
        return;
    }

    switch (key) {
    case Qt::Key_Left:
    case Qt::Key_Right:
        {
            const bool isModifiedNavigation =
                event->modifiers() & (Qt::AltModifier | Qt::ControlModifier | Qt::MetaModifier);
            const bool keepAnchor = event->modifiers() & Qt::ShiftModifier;
            QTextCursor cursor = textCursor();
            if (!isModifiedNavigation && (keepAnchor || !cursor.hasSelection())) {
                // Plain left/right movement should keep grouped spaced
                // operators atomic, so single-step arrows do not stop
                // inside "<space><operator><space>".
                const int position = cursor.position();
                int newPosition = -1;
                if (key == Qt::Key_Left) {
                    const int groupedLength = groupedTokenLengthBefore(text(), position);
                    if (groupedLength > 0)
                        newPosition = position - groupedLength;
                    else {
                        const int groupedLengthAtNext = groupedTokenLengthBefore(text(), position + 1);
                        if (groupedLengthAtNext > 0)
                            newPosition = position - (groupedLengthAtNext - 1);
                    }
                } else if (key == Qt::Key_Right) {
                    const int groupedLength = groupedTokenLengthAfter(text(), position);
                    if (groupedLength > 0)
                        newPosition = position + groupedLength;
                    else if (position > 0) {
                        const int groupedLengthAtPrev = groupedTokenLengthAfter(text(), position - 1);
                        if (groupedLengthAtPrev > 0)
                            newPosition = position + (groupedLengthAtPrev - 1);
                    }
                }

                if (newPosition >= 0) {
                    cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
                    setTextCursor(cursor);
                    checkMatching();
                    if (textCursor().hasSelection())
                        checkSelectionAutoCalc();
                    event->accept();
                    return;
                }
            }
            const int oldPosition = textCursor().position();
            QPlainTextEdit::keyPressEvent(event);
            cursor = textCursor();
            int newPosition = cursor.position();
            if (isModifiedNavigation && newPosition == oldPosition) {
                // Some platforms/layouts may not move with Alt/Ctrl/Meta+arrows.
                // Still keep grouped spaced operators atomic when the cursor is
                // immediately before/after one.
                if (key == Qt::Key_Left) {
                    const int groupedLength = groupedTokenLengthBefore(text(), oldPosition);
                    if (groupedLength > 0)
                        newPosition = oldPosition - groupedLength;
                } else if (key == Qt::Key_Right) {
                    const int groupedLength = groupedTokenLengthAfter(text(), oldPosition);
                    if (groupedLength > 0)
                        newPosition = oldPosition + groupedLength;
                }
                if (newPosition != oldPosition) {
                    cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
                    setTextCursor(cursor);
                    checkMatching();
                    if (textCursor().hasSelection())
                        checkSelectionAutoCalc();
                    event->accept();
                    return;
                }
            }
            if (isModifiedNavigation && newPosition != oldPosition) {
                // Alt/Ctrl/Meta navigation uses native Qt word movement first.
                // Then, if that move lands at/inside a grouped spaced operator,
                // snap to the nearest valid side of the triplet to keep it
                // atomic without changing normal word-jump semantics.
                int groupLength = 0;
                const int groupStart = groupedTokenStartAround(text(), newPosition, &groupLength);
                if (groupStart >= 0) {
                    if (key == Qt::Key_Right && newPosition > oldPosition) {
                        // Use strict-side comparison so repeated Alt+Right does
                        // not get stuck at the same boundary.
                        newPosition = (oldPosition < groupStart)
                            ? groupStart
                            : groupStart + groupLength;
                    } else if (key == Qt::Key_Left && newPosition < oldPosition) {
                        // Use strict-side comparison so repeated Alt+Left keeps
                        // progressing past grouped operators.
                        newPosition = (oldPosition > groupStart + groupLength)
                            ? groupStart + groupLength
                            : groupStart;
                    }
                }
                if (newPosition != cursor.position()) {
                    cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
                    setTextCursor(cursor);
                }
            }
        }
        checkMatching();
        if (textCursor().hasSelection())
            checkSelectionAutoCalc();
        event->accept();
        return;

    case Qt::Key_Home:
    case Qt::Key_End:
        QPlainTextEdit::keyPressEvent(event);
        checkMatching();
        if (textCursor().hasSelection())
            checkSelectionAutoCalc();
        event->accept();
        return;

    case Qt::Key_Backspace:
        if (event->matches(QKeySequence::DeleteStartOfWord)) {
            // Preserve word-delete shortcuts (platform-dependent Alt/Ctrl+BS),
            // but still treat grouped spaced operators as a single unit.
            if (!textCursor().hasSelection()
                && isAfterGroupedSpacedOperator(text(), textCursor().position())) {
                doBackspace();
                event->accept();
                return;
            }
            QPlainTextEdit::keyPressEvent(event);
            event->accept();
            return;
        }
        doBackspace();
        event->accept();
        return;
    case Qt::Key_Delete:
        if (event->matches(QKeySequence::DeleteEndOfWord)) {
            // Preserve word-delete shortcuts (platform-dependent Alt/Ctrl+Del),
            // but still treat grouped spaced operators as a single unit.
            if (!textCursor().hasSelection()
                && isBeforeGroupedSpacedOperator(text(), textCursor().position())) {
                doDelete();
                event->accept();
                return;
            }
            QPlainTextEdit::keyPressEvent(event);
            event->accept();
            return;
        }
        doDelete();
        event->accept();
        return;

    case Qt::Key_Space:
        if (event->modifiers() == Qt::NoModifier) {
            const int pos = textCursor().position();
            if (pos > 0 && text().at(pos - 1).isSpace()) {
                event->accept();
                return;
            }
        }
        if (event->modifiers() == Qt::NoModifier
            && squareBracketContext) {
            if (appendSuffixAfterTrailingSuperscriptExponent(this, QString(MathDsl::MulDotOp))) {
                event->accept();
                return;
            }
            if (rewriteTrailingAsciiUnitExponentToSuperscript(this, QString(MathDsl::MulDotOp))) {
                event->accept();
                return;
            }
        }
        if (event->modifiers() == Qt::NoModifier && squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QStringLiteral(" "));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        break;

    case Qt::Key_Asterisk: {
        if (squareBracketContext) {
            rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
            auto position = textCursor().position();
            const QChar prev = previousNonSpaceChar(text(), position);
            if (MathDsl::isSuperscriptPowerChar(prev)) {
                insert(QString(MathDsl::MulDotOp));
                event->accept();
                return;
            }
            const int opIndex = previousNonSpaceIndex(text(), position);
            const QChar op = opIndex >= 0 ? text().at(opIndex) : QChar();
            if (op == MathDsl::MulOpAl1
                || op == MathDsl::MulCrossOp
                || op == MathDsl::MulDotOp) {
                const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
                if (beforeOpIndex >= 0
                    && isExponentTailBeforeIndex(text(), beforeOpIndex)) {
                    // Do not allow "**" to become "^" after superscript exponents.
                    event->accept();
                    return;
                }
                auto cursor = textCursor();
                cursor.removeSelectedText();
                cursor.deletePreviousChar();
                insert(QString::fromUtf8("^"));
            } else {
                insert(QString(MathDsl::MulDotOp));
            }
            event->accept();
            return;
        }
        auto position = textCursor().position();
        const int opIndex = previousNonSpaceIndex(text(), position);
        const QChar op = opIndex >= 0 ? text().at(opIndex) : QChar();
        if (op == MathDsl::MulOpAl1
            || op == MathDsl::MulCrossOp
            || op == MathDsl::MulDotOp) {
          const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
          if (beforeOpIndex >= 0
              && isExponentTailBeforeIndex(text(), beforeOpIndex)) {
              event->accept();
              return;
          }
        }
        if (op == MathDsl::MulOpAl1 || op == MathDsl::MulCrossOp) {
          const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
          if (beforeOpIndex >= 0
              && MathDsl::isSuperscriptPowerChar(text().at(beforeOpIndex))) {
              event->accept();
              return;
          }
          // Replace ×* by ^ operator
          auto cursor = textCursor();
          cursor.removeSelectedText();  // just in case some text is selected
          cursor.deletePreviousChar();
          insert(QString::fromUtf8("^"));
        } else {
          insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
              text(),
              textCursor().position(),
              QString(MathDsl::MulCrossOp)));
        }
        event->accept();
        return;
    }

    case Qt::Key_Plus:
    case Qt::Key_Equal:
        if (key == Qt::Key_Equal && !isTypedPlus) {
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            if (isAnyAdditionOperator(prev)
                || MathDsl::isSubtractionOperatorAlias(prev)
                || MathDsl::isDivisionOperatorAlias(prev)
                || isAnyMultiplicationOperator(prev)
                || prev == MathDsl::PowOp
                || prev == MathDsl::Equals) {
                event->accept();
                return;
            }
            insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                textCursor().position(),
                QString(MathDsl::Equals)));
            event->accept();
            return;
        }
        {
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            if (isAnyAdditionOperator(prev)
                || MathDsl::isSubtractionOperatorAlias(prev)
                || MathDsl::isDivisionOperatorAlias(prev)
                || isAnyMultiplicationOperator(prev)
                || prev == MathDsl::PowOp) {
                event->accept();
                return;
            }
            insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                textCursor().position(),
                QString(MathDsl::AddOp)));
            event->accept();
            return;
        }

    case Qt::Key_Minus:
        if (squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QString(MathDsl::SubOp));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        if (!Settings::instance()->autoAns
            && textContainsOnlySubtractionAliases(text())) {
            event->accept();
            return;
        }
        {
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            if (MathDsl::isSubtractionOperatorAlias(prev)
                || prev == MathDsl::PowOp) {
                event->accept();
                return;
            }
        }
        insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            text(),
            textCursor().position(),
            QString(MathDsl::SubOp)));
        event->accept();
        return;
    case Qt::Key_Slash:
        if (squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QString(MathDsl::DivOp));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        break;
    case Qt::Key_At:
        insert(QString(MathDsl::Deg)); // U+00B0 ° DEGREE SIGN
        event->accept();
        return;
    case Qt::Key_ParenLeft:
        break;
    default:;
    }

    QString normalizedText = normalizedEventText;
    if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && normalizedText == QLatin1String("?")
        && !isInsideCommentFromQuestionMark(text(), textCursor().position())) {
        const int cursorPos = textCursor().position();
        const int prevIndex = cursorPos - 1;
        const bool needsLeftSpace = hasAnyNonWhitespace(text())
                                    && prevIndex >= 0
                                    && !text().at(prevIndex).isSpace();
        const bool needsRightSpace = cursorPos >= text().size() || !text().at(cursorPos).isSpace();

        normalizedText = QString();
        if (needsLeftSpace)
            normalizedText += QLatin1Char(' ');
        normalizedText += MathDsl::CommentSep;
        if (needsRightSpace)
            normalizedText += QLatin1Char(' ');
    }
    const QString implicitMulAdjustedText =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            text(),
            textCursor().position(),
            normalizedText);
    const QString contextAdjustedText = squareBracketContext
        ? normalizeTypedTextForSquareBracketContext(text(), textCursor().position(), implicitMulAdjustedText)
        : implicitMulAdjustedText;
    if (squareBracketContext && contextAdjustedText != implicitMulAdjustedText) {
        if (!contextAdjustedText.isEmpty())
            insert(contextAdjustedText);
        event->accept();
        return;
    }
    if (!contextAdjustedText.isEmpty() && contextAdjustedText != event->text()) {
        insert(contextAdjustedText);
        event->accept();
        return;
    }

    // For printable text input, always go through Editor::insert() so all
    // normalization and operator guards are consistently applied.
    if (!normalizedText.isEmpty()) {
        insert(contextAdjustedText.isEmpty() ? normalizedText : contextAdjustedText);
        event->accept();
        return;
    }

    QPlainTextEdit::keyPressEvent(event);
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

void Editor::wrapSelection()
{
    auto cursor = textCursor();
    if (cursor.hasSelection()) {
        const int selectionStart = cursor.selectionStart();
        const int selectionEnd = cursor.selectionEnd();
        cursor.setPosition(selectionStart);
        cursor.insertText(QString(MathDsl::GroupStart));
        cursor.setPosition(selectionEnd + 1);
        cursor.insertText(QString(MathDsl::GroupEnd));
    } else {
        cursor.movePosition(QTextCursor::Start);
        cursor.insertText(QString(MathDsl::GroupStart));
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QString(MathDsl::GroupEnd));
    }
    setTextCursor(cursor);
}
