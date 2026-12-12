// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef BASE_MULTIPLICATIONSIGN_H
#define BASE_MULTIPLICATIONSIGN_H

#include "base/mathdsl.h"

#include <QChar>

// The sign that input, expressions and results show for a multiplication.
// Settings stores the choice and sets it here, so every layer can read it.
// It changes the display only, never a value: '·' and '×' mean the same.
// Unit products, as in m·s⁻¹, always keep the dot.
namespace MultiplicationSign {

enum Style : char {
    // A cross between two numbers, as in 2 × 3, and a dot elsewhere,
    // as in 2 · x.
    Auto = 'a',
    Dot = 'd',
    Cross = 'c'
};

inline char g_runtimeStyle = Auto;

inline bool isValidStyle(char style)
{
    return style == Auto || style == Dot || style == Cross;
}

inline void setRuntimeStyle(char style)
{
    if (!isValidStyle(style))
        return;
    g_runtimeStyle = style;
}

inline char runtimeStyle()
{
    return g_runtimeStyle;
}

// The sign to show where Auto would show autoSign.
inline QChar sign(QChar autoSign)
{
    switch (g_runtimeStyle) {
    case Dot:
        return MathDsl::MulDotOp;
    case Cross:
        return MathDsl::MulCrossOp;
    default:
        return autoSign;
    }
}

// The sign to show for a multiplication of left and right, in the Auto
// rule: a cross between two numbers, a dot elsewhere.
inline QChar signForOperands(bool numbersOnBothSides)
{
    return sign(numbersOnBothSides ? MathDsl::MulCrossOp : MathDsl::MulDotOp);
}

// The space around a sign. Both signs use the same space now, but keep the
// pair together for when they differ.
inline QChar wrapSpace(QChar sign)
{
    return sign == MathDsl::MulCrossOp ? MathDsl::MulCrossWrapSp : MathDsl::MulDotWrapSp;
}

} // namespace MultiplicationSign

#endif // BASE_MULTIPLICATIONSIGN_H
