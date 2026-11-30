// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EXPRESSIONOPERATORS_H
#define CORE_EXPRESSIONOPERATORS_H

#include "core/mathdsl.h"
#include "core/unicodechars.h"

#include <QString>

namespace ExpressionOperators {

// Turns "**" into "^", so that "2**3" is not read as two multiplications.
inline QString normalizeExponentiationOperators(QString text)
{
    return text.replace(QString(2, MathDsl::MulOpAl1), QString(MathDsl::PowOp));
}

inline QString normalizeMultiplicationOperators(QString text, bool keepDotOperator = false)
{
    for (QChar& ch : text) {
        if (MathDsl::isMultiplicationOperatorAlias(ch, keepDotOperator))
            ch = MathDsl::MulCrossOp;
    }
    return text;
}

inline QString normalizeDivisionOperators(QString text)
{
    for (QChar& ch : text) {
        if (MathDsl::isDivisionOperatorAlias(ch))
            ch = UnicodeChars::BigSolidus; // ⧸ BIG SOLIDUS
    }
    return text;
}

inline QString normalizeDivisionOperatorsForEditorInput(QString text)
{
    for (QChar& ch : text) {
        if (MathDsl::isDivisionOperatorAlias(ch) || ch == UnicodeChars::BigSolidus)
            ch = MathDsl::DivOp; // / SOLIDUS
    }
    return text;
}

inline QString normalizeAdditionOperators(QString text)
{
    for (QChar& ch : text) {
        if (MathDsl::isAdditionOperatorAlias(ch))
            ch = MathDsl::AddOp; // + PLUS SIGN
    }
    return text;
}

inline QString normalizeSubtractionOperators(QString text)
{
    for (QChar& ch : text) {
        if (MathDsl::isSubtractionOperatorAlias(ch))
            ch = UnicodeChars::MinusSign;
    }
    return text;
}

inline QString normalizeExpressionOperators(QString text)
{
    const int commentPos = text.indexOf(MathDsl::CommentSep);
    if (commentPos >= 0)
        return normalizeExpressionOperators(text.left(commentPos)) + text.mid(commentPos);

    text = UnicodeChars::normalizeUnitSymbolAliases(text);
    text = UnicodeChars::normalizeSexagesimalSymbolAliases(text);
    text = normalizeExponentiationOperators(text);
    text = normalizeMultiplicationOperators(text);
    text = normalizeDivisionOperators(text);
    text = normalizeAdditionOperators(text);
    text = normalizeSubtractionOperators(text);
    return text;
}

inline QString normalizeExpressionOperatorsForEditorInput(QString text)
{
    const int commentPos = text.indexOf(MathDsl::CommentSep);
    if (commentPos >= 0)
        return normalizeExpressionOperatorsForEditorInput(text.left(commentPos)) + text.mid(commentPos);

    text = UnicodeChars::normalizeUnitSymbolAliases(text);
    text = UnicodeChars::normalizeSexagesimalSymbolAliases(text);
    text = UnicodeChars::normalizePiAliasesToPi(text);
    text = UnicodeChars::normalizeRootFunctionAliasesForInput(text);
    text = normalizeExponentiationOperators(text);
    text = normalizeMultiplicationOperators(text, true);
    text = normalizeDivisionOperatorsForEditorInput(text);
    text = normalizeAdditionOperators(text);
    text = normalizeSubtractionOperators(text);
    return text;
}

} // namespace ExpressionOperators

#endif
