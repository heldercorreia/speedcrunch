// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorutils.h"

#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "base/unicodechars.h"

#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace EditorUtils {

QString normalizeExpressionTypedInEditor(QString text)
{
    return EditorUtils::normalizeExpressionOperatorsForEditorInput(text);
}

bool isInsideUnmatchedSquareBracketContext(const QString& text, int cursorPosition)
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

bool isTypedMultiplicationCharacter(const QChar& ch)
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

QString wrappedShiftLeftToken()
{
    return MathDsl::buildWrappedToken(MathDsl::ShiftLeftOp);
}

QString wrappedShiftRightToken()
{
    return MathDsl::buildWrappedToken(MathDsl::ShiftRightOp);
}

bool isAfterGroupedSpacedOperator(const QString& text, int cursorPosition)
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

bool isBeforeGroupedSpacedOperator(const QString& text, int cursorPosition)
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

int groupedTokenLengthBefore(const QString& text, int cursorPosition)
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

int groupedTokenLengthAfter(const QString& text, int cursorPosition)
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

int groupedTokenStartAround(const QString& text, int cursorPosition, int* tokenLength)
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

bool isRightOfOpeningSquareBracketWithOnlySpaces(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i >= 0 && text.at(i) == MathDsl::UnitStart;
}

bool isCurrentUnitContextEmptyOrOnlySpaces(const QString& text, int cursorPosition)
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

bool hasOnlySpacesToRight(const QString& text, int cursorPosition)
{
    const int safeCursor = qBound(0, cursorPosition, text.size());
    for (int i = safeCursor; i < text.size(); ++i) {
        if (!text.at(i).isSpace())
            return false;
    }
    return true;
}

bool isAnyMultiplicationOperator(const QChar& ch)
{
    return ch == MathDsl::MulDotOp
           || ch == MathDsl::MulCrossOp
           || MathDsl::isMultiplicationOperatorAlias(ch, true);
}

bool isAnyAdditionOperator(const QChar& ch)
{
    // Treat both normalized '+' and accepted plus aliases as one operator
    // class for insertion guards (prevents consecutive plus insertion).
    return ch == MathDsl::AddOp
           || MathDsl::isAdditionOperatorAlias(ch);
}

bool acceptsUnaryMinusAfter(const QChar& ch)
{
    // A minus after these binary operators negates the next operand.
    // Subtraction needs a separate check to distinguish it from a leading sign.
    return isAnyAdditionOperator(ch)
           || MathDsl::isDivisionOperatorAlias(ch)
           || isAnyMultiplicationOperator(ch);
}

bool isBlockingBinaryOperator(const QChar& ch)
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

bool textContainsOnlyAdditionAliases(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!MathDsl::isAdditionOperatorAlias(ch))
            return false;
    }
    return true;
}

bool isCaretOperatorAlias(const QChar& ch)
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

bool textContainsOnlyCaretOperators(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!isCaretOperatorAlias(ch))
            return false;
    }
    return true;
}

bool textContainsOnlyDivisionAliases(const QString& text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (!MathDsl::isDivisionOperatorAlias(ch))
            return false;
    }
    return true;
}

bool textContainsOnlySubtractionAliases(const QString& text)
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

QChar previousNonSpaceChar(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i >= 0 ? text.at(i) : QChar();
}

int previousNonSpaceIndex(const QString& text, int cursorPosition)
{
    int i = qBound(0, cursorPosition, text.size()) - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    return i;
}

bool isAfterBinarySubtraction(const QString& text, int cursorPosition)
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

bool isExponentTailBeforeIndex(const QString& text, int index)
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

bool isValidUnitExponentBase(const QChar& ch)
{
    return ch.isLetterOrNumber()
           || ch == MathDsl::GroupEnd
           || ch == MathDsl::UnitEnd;
}

bool isInsideCommentFromQuestionMark(const QString& text, int cursorPosition)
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

bool hasOnlyWhitespaceToLeft(const QString& text, int cursorPosition)
{
    const int safeCursorPosition = qBound(0, cursorPosition, text.size());
    for (int i = 0; i < safeCursorPosition; ++i) {
        if (!text.at(i).isSpace())
            return false;
    }
    return true;
}

bool hasAnyNonWhitespace(const QString& text)
{
    for (const QChar ch : text) {
        if (!ch.isSpace())
            return true;
    }
    return false;
}

bool isCurrencySymbolChar(const QChar& ch)
{
    return ch.category() == QChar::Symbol_Currency;
}

bool isUnitIdentifierCharInEditor(const QChar& ch)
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

QString renderUnitAsciiExponentsAsSuperscripts(const QString& unitText)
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

QString normalizeTypedTextForSquareBracketContext(const QString& surroundingText,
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

std::optional<TextEdit> superscriptPowerEdit(const QString& text, int cursorPos, QChar typed,
                                             bool deadCaret, bool blockRepeatedMinus)
{
    const bool digit = typed.isDigit();
    const bool minus = MathDsl::isSubtractionOperatorAlias(typed) || typed == MathDsl::PowNeg;
    if (!digit && !minus)
        return std::nullopt;

    const int previous = previousNonSpaceIndex(text, cursorPos);
    const QChar ch = previous >= 0 ? text.at(previous) : QChar();
    const bool rawCaret = isCaretOperatorAlias(ch);
    const bool continuing = ch == MathDsl::PowNeg || MathDsl::isSuperscriptDigit(ch);
    if (!rawCaret && !deadCaret && !continuing)
        return std::nullopt;

    const int base = rawCaret ? previousNonSpaceIndex(text, previous) : -1;
    const bool chained = base >= 0 && MathDsl::isSuperscriptPowerChar(text.at(base));
    if (minus && ((!rawCaret && !deadCaret) || chained || continuing)) {
        if (blockRepeatedMinus)
            return TextEdit{cursorPos, cursorPos, {}};
        return std::nullopt;
    }

    const QChar superscript = digit ? MathDsl::asciiDigitToSuperscript(typed) : MathDsl::PowNeg;
    if (superscript.isNull())
        return std::nullopt;
    return rawCaret ? TextEdit{previous, previous + 1, QString(superscript)}
                    : TextEdit{cursorPos, cursorPos, QString(superscript)};
}

std::optional<TextEdit> decimalPowerEdit(const QString& text, int cursorPos, const QString& radix)
{
    const auto exponent = trailingSuperscriptExponent(text, cursorPos);
    if (!exponent)
        return std::nullopt;

    QString ascii;
    for (int i = exponent->start; i <= exponent->end; ++i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::PowNeg)
            ascii += MathDsl::SubOpAl1;
        else if (ch == MathDsl::PowPos)
            ascii += MathDsl::AddOp;
        else if (const QChar digit = MathDsl::superscriptDigitToAscii(ch); !digit.isNull())
            ascii += digit;
        else
            return std::nullopt;
    }
    return TextEdit{exponent->start, exponent->end + 1,
                    QStringLiteral("^(%1%2)").arg(ascii, radix)};
}

std::optional<TextEdit> trailingAsciiUnitExponentEdit(const QString& current, int cursorPos, const QString& suffix)
{
    int pos = qBound(0, cursorPos, current.size()) - 1;
    while (pos >= 0 && current.at(pos).isSpace())
        --pos;
    if (pos < 0 || !current.at(pos).isDigit())
        return std::nullopt;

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
        return std::nullopt;

    const QString asciiExponent = current.mid(caretPos + 1, pos - caretPos);
    const QString superscript = superscriptFromAsciiExponent(asciiExponent);
    if (superscript.isEmpty())
        return std::nullopt;

    return TextEdit{caretPos, pos + 1, superscript + suffix};
}

std::optional<UnitExponent> trailingSuperscriptExponent(const QString& current, int cursorPos)
{
    int pos = qBound(0, cursorPos, current.size()) - 1;
    while (pos >= 0 && current.at(pos).isSpace())
        --pos;
    if (pos < 0 || !MathDsl::isSuperscriptPowerChar(current.at(pos)))
        return std::nullopt;

    const int exponentEnd = pos;
    while (pos >= 0 && MathDsl::isSuperscriptPowerChar(current.at(pos)))
        --pos;
    if (pos < 0)
        return std::nullopt;

    const QChar base = current.at(pos);
    if (!base.isLetterOrNumber() && base != MathDsl::GroupEnd && base != MathDsl::UnitEnd)
        return std::nullopt;
    return UnitExponent{pos + 1, exponentEnd, base};
}

bool shouldIgnoreTypedSpaceAfterDigit(const QString& text, int cursorPosition)
{
    if (cursorPosition <= 0 || cursorPosition > text.size())
        return false;

    int i = cursorPosition - 1;
    while (i >= 0 && text.at(i).isSpace())
        --i;
    if (i < 0)
        return false;

    const QChar prevNonSpace = text.at(i);
    return prevNonSpace.isDigit()
           || prevNonSpace.isLetter()
           || MathDsl::isSuperscriptDigit(prevNonSpace)
           || prevNonSpace == MathDsl::GroupEnd
           || prevNonSpace == MathDsl::UnitEnd;
}

QString adjustedTypedTextForImplicitMultiplicationAfterDigit(
    const QString& text, int cursorPosition, const QString& typedText)
{
    if (typedText.size() != 1)
        return typedText;
    if (cursorPosition <= 0 || cursorPosition > text.size())
        return typedText;

    const QChar typed = typedText.at(0);
    const auto isScientificExponentSignContext = [&]() {
        int i = cursorPosition - 1;
        while (i >= 0 && text.at(i).isSpace())
            --i;
        if (i < 0)
            return false;
        const QChar marker = text.at(i);
        if (marker != QLatin1Char('e') && marker != QLatin1Char('E'))
            return false;

        --i;
        if (i < 0)
            return false;

        bool sawDigit = false;
        while (i >= 0) {
            const QChar ch = text.at(i);
            if (ch.isDigit()) {
                sawDigit = true;
                --i;
                continue;
            }
            if (ch == MathDsl::DotSep || ch == MathDsl::CommaSep) {
                --i;
                continue;
            }
            if (MathDsl::isSubtractionOperatorAlias(ch)
                || MathDsl::isAdditionOperatorAlias(ch)) {
                const int boundaryIndex = i - 1;
                if (boundaryIndex < 0)
                    return sawDigit;
                const QChar boundary = text.at(boundaryIndex);
                return sawDigit
                       && (boundary.isSpace()
                           || MathDsl::isExpressionBoundaryOperatorOrSeparator(boundary)
                           || boundary == MathDsl::GroupStart
                           || boundary == MathDsl::UnitStart);
            }
            return sawDigit
                   && (ch.isSpace()
                       || MathDsl::isExpressionBoundaryOperatorOrSeparator(ch)
                       || ch == MathDsl::GroupStart
                       || ch == MathDsl::UnitStart);
        }
        return sawDigit;
    };
    QString operatorPrefix;
    const auto leftNonSpaceSupportsOperatorInsertion = [&]() {
        int i = cursorPosition - 1;
        while (i >= 0 && text.at(i).isSpace())
            --i;
        if (i < 0)
            return false;
        const QChar prevNonSpace = text.at(i);
        return prevNonSpace.isDigit()
            || prevNonSpace.isLetter()
            || MathDsl::isSuperscriptDigit(prevNonSpace)
            || prevNonSpace == MathDsl::GroupEnd
            || prevNonSpace == MathDsl::UnitEnd;
    };
    if (typed == MathDsl::GroupStart || typed == MathDsl::UnitStart) {
        int i = cursorPosition - 1;
        while (i >= 0 && text.at(i).isSpace())
            --i;
        if (i < 0)
            return typedText;

        const QChar prevNonSpace = text.at(i);
        if (!prevNonSpace.isDigit()
            && !MathDsl::isSuperscriptDigit(prevNonSpace)
            && !prevNonSpace.isLetter()) {
            return typedText;
        }
    } else if (typed == MathDsl::AddOp || MathDsl::isAdditionOperatorAlias(typed)) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::AddOp, MathDsl::AddWrap);
    } else if (MathDsl::isSubtractionOperatorAlias(typed)) {
        if (isScientificExponentSignContext())
            return typedText;
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::SubOp, MathDsl::SubWrapSp);
    } else if (typed == MathDsl::DivOp || MathDsl::isDivisionOperatorAlias(typed)) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::DivOp, MathDsl::DivWrap);
    } else if (typed == MathDsl::PhasorOp) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::PhasorOp, MathDsl::AddWrap);
    } else if (MathDsl::isMultiplicationOperator(typed)
               || MathDsl::isMultiplicationOperatorAlias(typed, true)) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        const QChar sign = MultiplicationSign::sign(
            typed == MathDsl::MulDotOp ? MathDsl::MulDotOp : MathDsl::MulCrossOp);
        operatorPrefix = MathDsl::buildWrappedToken(sign, MultiplicationSign::wrapSpace(sign));
    } else if (typed == MathDsl::Equals) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::Equals, UnicodeChars::Space);
    } else if (typed == MathDsl::LessThanOp) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::ShiftLeftOp);
    } else if (typed == MathDsl::GreaterThanOp) {
        if (!leftNonSpaceSupportsOperatorInsertion())
            return typedText;
        operatorPrefix = MathDsl::buildWrappedToken(MathDsl::ShiftRightOp);
    } else {
        return typedText;
    }

    if (!operatorPrefix.isEmpty()) {
        // Avoid producing double spaces when the cursor is already after a
        // space and we are about to insert a grouped " <op> " sequence.
        if (cursorPosition > 0 && text.at(cursorPosition - 1).isSpace()
            && operatorPrefix.size() >= 3
            && operatorPrefix.at(0).isSpace()) {
            return operatorPrefix.mid(1);
        }
        return operatorPrefix;
    }

    if (typed == MathDsl::GroupStart) {
        int i = cursorPosition - 1;
        while (i >= 0 && text.at(i).isSpace())
            --i;
        if (i >= 0) {
            const QChar prevNonSpace = text.at(i);
            bool numericLeftTerm = prevNonSpace.isDigit()
                                   && !MathDsl::isSuperscriptDigit(prevNonSpace);
            if (!numericLeftTerm && MathDsl::isSuperscriptDigit(prevNonSpace)) {
                int baseIndex = i;
                while (baseIndex >= 0 && MathDsl::isSuperscriptPowerChar(text.at(baseIndex)))
                    --baseIndex;
                numericLeftTerm = baseIndex >= 0 && text.at(baseIndex).isDigit();
            }
            if (numericLeftTerm) {
                const QChar sign = MultiplicationSign::sign(MathDsl::MulCrossOp);
                return MathDsl::buildWrappedToken(sign, MultiplicationSign::wrapSpace(sign))
                       + typedText;
            }
        }
    }

    const QChar sign = MultiplicationSign::sign(MathDsl::MulDotOp);
    return MathDsl::buildWrappedToken(sign, MultiplicationSign::wrapSpace(sign))
           + typedText;
}

bool isAnyOperator(const QChar& ch)
{
    return ch == MathDsl::AddOp
           || ch == MathDsl::SubOpAl1
           || ch == MathDsl::MulOpAl1
           || ch == QLatin1Char('/')
           || ch == MathDsl::PhasorOp
           || ch == MathDsl::PercentOp
           || ch == MathDsl::PowOp
           || ch == MathDsl::BitAndOp
           || ch == MathDsl::BitOrOp
           || ch == MathDsl::Equals
           || ch == MathDsl::LessThanOp
           || ch == MathDsl::GreaterThanOp
           || MathDsl::isAdditionOperatorAlias(ch)
           || MathDsl::isSubtractionOperatorAlias(ch)
           || MathDsl::isDivisionOperatorAlias(ch)
           || MathDsl::isMultiplicationOperatorAlias(ch, true);
}

bool endsWithIncompleteExpressionToken(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;

    const QChar last = trimmed.at(trimmed.size() - 1);
    return last == MathDsl::GroupStart || MathDsl::isExpressionBoundaryOperatorOrSeparator(last);
}

bool expressionWithoutIgnorableTrailingToken(const QString& text, QString* out)
{
    if (!out)
        return false;

    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;

    int i = trimmed.size() - 1;
    const QChar last = trimmed.at(i);
    const bool isPlusMinusTail =
        (last == MathDsl::AddOp || MathDsl::isSubtractionOperatorAlias(last));
    const bool isMultiplicationTail =
        (MathDsl::isMultiplicationOperator(last)
         || MathDsl::isMultiplicationOperatorAlias(last, true));
    const bool isPhasorTail = last == MathDsl::PhasorOp;

    if (last != MathDsl::GroupStart
        && !isPlusMinusTail
        && !isMultiplicationTail
        && !isPhasorTail
        && last != MathDsl::FunArgSep
        && last != QLatin1Char('/')
        && last != MathDsl::PowOp
        && last != MathDsl::IntDivOp)
        return false;

    // Allow safe trailing suffixes:
    // - one or more '+'
    // - one or more '−'
    // - one or more '('
    // - one or more '\'
    // - one '/' only
    if (last == QLatin1Char('/')) {
        --i;
        if (i >= 0 && trimmed.at(i) == QLatin1Char('/'))
            return false;
    } else if (last == MathDsl::PowOp) {
        --i;
        if (i >= 0 && trimmed.at(i) == MathDsl::PowOp)
            return false;
    } else if (isPlusMinusTail) {
        while (i >= 0 && (trimmed.at(i) == MathDsl::AddOp
                          || MathDsl::isSubtractionOperatorAlias(trimmed.at(i))))
            --i;
    } else if (isMultiplicationTail) {
        --i;
        if (i >= 0) {
            const QChar prev = trimmed.at(i);
            const bool prevIsMultiplication =
                (MathDsl::isMultiplicationOperator(prev)
                 || MathDsl::isMultiplicationOperatorAlias(prev, true));
            if (prevIsMultiplication) {
                --i;
                if (i >= 0) {
                    const QChar prevPrev = trimmed.at(i);
                    const bool prevPrevIsMultiplication =
                        (MathDsl::isMultiplicationOperator(prevPrev)
                         || MathDsl::isMultiplicationOperatorAlias(prevPrev, true));
                    if (prevPrevIsMultiplication)
                        return false;
                }
            }
        }
    } else {
        while (i >= 0 && trimmed.at(i) == last)
            --i;
    }

    const QString prefix = trimmed.left(i + 1).trimmed();
    if (prefix.isEmpty())
        return false;

    const QChar prefixLast = prefix.at(prefix.size() - 1);
    if (prefixLast == MathDsl::GroupStart
        || MathDsl::isExpressionBoundaryOperatorOrSeparator(prefixLast)
        || prefixLast == MathDsl::IntDivOp)
        return false;

    *out = prefix;
    return true;
}

template <typename NormalizeExpression>
static QStringList parsePastedExpressionsImpl(const QString& text, NormalizeExpression normalizeExpression)
{
    QStringList expressions;
    const QStringList candidates =
        text.split('\n', Qt::KeepEmptyParts, Qt::CaseSensitive);
    expressions.reserve(candidates.size());

    const auto isApproximateResultLine = [](QStringView line) {
        return line.size() > 1 && line.startsWith(MathDsl::Approximate) && line.at(1).isSpace();
    };
    const bool hasApproximation = text.contains(MathDsl::Approximate);
    const bool hasExpression = hasApproximation
        && std::any_of(candidates.cbegin(), candidates.cend(), [&](const QString& candidate) {
            const QStringView line = QStringView(candidate).trimmed();
            return !line.isEmpty() && !isApproximateResultLine(line);
        });
    for (const QString& candidate : candidates) {
        QString line = candidate.trimmed();
        if (isApproximateResultLine(line)) {
            if (hasExpression)
                continue;
            line = line.mid(1).trimmed();
        } else if (hasApproximation) {
            const auto marker = line.indexOf(MathDsl::Approximate);
            const auto comment = line.indexOf(MathDsl::CommentSep);
            if (marker > 0 && line.at(marker - 1).isSpace()
                && marker + 1 < line.size() && line.at(marker + 1).isSpace()
                && (comment < 0 || marker < comment)) {
                line = line.left(marker).trimmed();
            }
        }
        const auto expression = normalizeExpression(line);
        if (!expression.isEmpty())
            expressions.append(expression);
    }

    return expressions;
}

QStringList parsePastedExpressions(const QString& text)
{
    return parsePastedExpressionsImpl(text, normalizeExpressionOperators);
}

QStringList parsePastedExpressionsForEditorInput(const QString& text)
{
    return parsePastedExpressionsImpl(text, normalizeExpressionOperatorsForEditorInput);
}

QStringList parsePastedExpressionsWithoutNormalization(const QString& text)
{
    return parsePastedExpressionsImpl(text, [](const QString& line) { return line; });
}

AutoAnsRewriteMode autoAnsRewriteModeForLeadingOperator(const QString& operatorText)
{
    if (operatorText.size() != 1)
        return AutoAnsNoRewrite;

    const QChar op = normalizeExpressionOperatorsForEditorInput(operatorText).at(0);
    if (op == QLatin1Char('~'))
        return AutoAnsAppendAns;
    if (op == MathDsl::AddOp
        || MathDsl::isSubtractionOperatorAlias(op)
        || MathDsl::isMultiplicationOperator(op)
        || MathDsl::isDivisionOperator(op)
        || op == MathDsl::PowOp
        || op == MathDsl::FactorOp) {
        return AutoAnsPrependAns;
    }
    return AutoAnsNoRewrite;
}

QString applyAutoAnsRewrite(const QString& expression, AutoAnsRewriteMode mode,
                            bool automaticInputAdjustments)
{
    const QString ans = QStringLiteral("ans");
    if (mode == AutoAnsAppendAns)
        return expression + ans;
    if (mode == AutoAnsPrependAns) {
        if (automaticInputAdjustments)
            return ans + adjustedTypedTextForImplicitMultiplicationAfterDigit(ans, ans.size(), expression);
        return ans + expression;
    }
    return expression;
}

bool isAllowedLeadingCharAtExpressionStart(const QChar& ch, bool autoAnsEnabled)
{
    if (ch.isDigit())
        return true;
    if (ch == UnicodeChars::LowLine
        || ch == MathDsl::DollarSign
        || ch == MathDsl::VariablePrefix
        || ch == UnicodeChars::Summation
        || ch == UnicodeChars::Product
        || ch == UnicodeChars::SquareRoot
        || ch == UnicodeChars::CubeRoot) {
        return true;
    }
    if (ch.isLetter()) {
        // Exclude ordinal indicators that behave like symbols on PT/US layouts
        // and are not intended to be valid leading tokens.
        if (ch == UnicodeChars::FeminineOrdinalIndicator || ch == UnicodeChars::MasculineOrdinalIndicator)
            return false;
        return true;
    }
    if (ch.category() == QChar::Symbol_Currency)
        return true;
    if (MathDsl::isSubtractionOperatorAlias(ch))
        return true;
    if (ch == QLatin1Char('~')
        || ch == MathDsl::GroupStart
        || ch == MathDsl::ListStart
        || ch == MathDsl::UnitStart
        || ch == MathDsl::HexPrefixAl1
        || ch == MathDsl::CommentSep) {
        return true;
    }
    if (!autoAnsEnabled)
        return false;

    // When auto-ans is enabled, allow leading operator starts that can be
    // rewritten as "ans <op> ..." or "~ans".
    return ch == MathDsl::AddOp
           || MathDsl::isDivisionOperator(ch)
           || MathDsl::isMultiplicationOperator(ch)
           || ch == MathDsl::FactorOp
           || MathDsl::isAdditionOperatorAlias(ch)
           || MathDsl::isDivisionOperatorAlias(ch)
           || MathDsl::isMultiplicationOperatorAlias(ch, true)
           || ch == MathDsl::PowOp;
}

} // namespace EditorUtils
