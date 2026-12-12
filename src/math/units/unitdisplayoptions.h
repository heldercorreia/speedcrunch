// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_UNITS_UNITDISPLAYOPTIONS_H
#define MATH_UNITS_UNITDISPLAYOPTIONS_H

// How unit results look. Settings stores these choices and sets them here, so
// the math code can read them without knowing about Settings. They change
// display only, never a value or the unit that calculations use.
namespace UnitDisplay {

enum NegativeExponentStyle : char {
    NegativeExponentSuperscript = 's', // m·s⁻¹
    NegativeExponentFraction = 'f' // m/s
};

// Which unit results show: the SI form, the unit as typed, or the unit as
// typed with the SI form on another line.
enum ResultUnits : char {
    ResultUnitsSi = 's',
    ResultUnitsTyped = 't',
    ResultUnitsBoth = 'b'
};

} // namespace UnitDisplay

inline char g_runtimeUnitNegativeExponentStyle = UnitDisplay::NegativeExponentSuperscript;

inline bool isValidUnitNegativeExponentStyle(char style)
{
    return style == UnitDisplay::NegativeExponentSuperscript
        || style == UnitDisplay::NegativeExponentFraction;
}

inline void setRuntimeUnitNegativeExponentStyle(char style)
{
    if (!isValidUnitNegativeExponentStyle(style))
        return;
    g_runtimeUnitNegativeExponentStyle = style;
}

inline char runtimeUnitNegativeExponentStyle()
{
    return g_runtimeUnitNegativeExponentStyle;
}

// Whether the formatter picks readable SI prefixes, as in 2000 W -> 2 kW.
inline bool g_runtimeAutoScaleUnitPrefixes = true;

inline void setRuntimeAutoScaleUnitPrefixes(bool enabled)
{
    g_runtimeAutoScaleUnitPrefixes = enabled;
}

inline bool runtimeAutoScaleUnitPrefixes()
{
    return g_runtimeAutoScaleUnitPrefixes;
}

inline bool isValidResultUnits(char mode)
{
    return mode == UnitDisplay::ResultUnitsSi || mode == UnitDisplay::ResultUnitsTyped
        || mode == UnitDisplay::ResultUnitsBoth;
}

inline char g_runtimeResultUnits = UnitDisplay::ResultUnitsBoth;

inline void setRuntimeResultUnits(char mode)
{
    if (isValidResultUnits(mode))
        g_runtimeResultUnits = mode;
}

inline char runtimeResultUnits()
{
    return g_runtimeResultUnits;
}

#endif // MATH_UNITS_UNITDISPLAYOPTIONS_H
