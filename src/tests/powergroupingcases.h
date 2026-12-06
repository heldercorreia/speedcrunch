// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef TESTS_POWERGROUPINGCASES_H
#define TESTS_POWERGROUPINGCASES_H

// Parentheses around the base of a power. A power after a quantity raises
// only its unit, so 2 kVA² is 2·kVA², while (2 kVA)² raises the number and
// the unit together. The history keeps the parentheses that change what an
// expression means and drops the others.
namespace PowerGroupingCases {

// The unitless cases use these variables.
inline constexpr const char* variables[] = {"x = 3", "y = 2"};

struct DisplayCase {
    const char* input;
    // The expression line, with plain spaces where the display puts a
    // no-break space between a value and its unit.
    const char* expression;
    // The first result line, as the display shows it.
    const char* result;
};

inline constexpr DisplayCase displayCases[] = {
    // A unit raised to a power, and the whole quantity raised to it.
    {"2 kVA^2 / 1 kVA", u8"2 kVA² / 1 kVA", "= 2 kVA"},
    {"(2 kVA)^2 / 1 kVA", u8"(2 kVA)² / 1 kVA", "= 4 kVA"},
    {"2 kVA^(-1)", u8"2 kVA⁻¹", u8"= 2 kVA⁻¹"},
    {"(2 kVA)^(-1)", u8"(2 kVA)⁻¹", u8"= 0.5 kVA⁻¹"},
    {"4 m^2", u8"4 m²", u8"= 4 m²"},
    {"(4 m)^2", u8"(4 m)²", u8"= 16 m²"},
    {"2 cm^3", u8"2 cm³", u8"= 2 cm³"},
    {"(2 cm)^3", u8"(2 cm)³", u8"= 8 cm³"},
    {"4 m^(1/2)", "4 m^(1/2)", "= 4 m^(1/2)"},
    {"(4 m)^(1/2)", "(4 m)^(1/2)", "= 2 m^(1/2)"},

    // Zero, negative and fractional exponents.
    {"(2 m)^0", u8"(2 m)⁰", "= 1"},
    {"2 m^0", u8"2 m⁰", "= 2"},
    {"(2 m)^-2", u8"(2 m)⁻²", u8"= 0.25 m⁻²"},
    {"(4 m)^(-1/2)", u8"(4 m)^(−1/2)", u8"= 0.5 m^(−1/2)"},
    {u8"(2 m)²", u8"(2 m)²", u8"= 4 m²"},

    // Nested powers.
    {"((2 m)^2)^3", u8"((2 m)²)³", u8"= 64 m⁶"},
    {"(2 m^2)^3", u8"(2 m²)³", u8"= 8 m⁶"},
    {"(2 m)^3^2", u8"(2 m)^(3²)", u8"= 512 m⁹"},
    {"sqrt((4 m)^2)", u8"√((4 m)²)", "= 4 m"},

    // Composite units.
    {"(2 m s)^2", u8"(2 m · s)²", u8"= 4 m²·s²"},
    {"2 m s^2", u8"2 m · s²", u8"= 2 m·s²"},
    {"(2 m/s)^2", u8"(2 m / s)²", u8"= 4 J·kg⁻¹"},
    {"2 (m/s)^2", u8"2 (m / s)²", u8"= 2 J·kg⁻¹"},
    {"2 m/s^2", u8"2 m / s²", u8"= 2 m·s⁻²"},
    {"(2[m])^2", u8"(2 [m])²", u8"= 4 m²"},
    {"2 [m^2]", u8"2 [m²]", u8"= 2 m²"},

    // Implicit and explicit multiplication, division and conversion.
    {"2 (3 m)^2", u8"2 · (3 m)²", u8"= 18 m²"},
    {"2 * (3 m)^2", u8"2 · (3 m)²", u8"= 18 m²"},
    {"(3 m)^2 (2 m)", u8"(3 m)² · 2 m", u8"= 18 m³"},
    {"(2 kVA)^2 * 3", u8"(2 kVA)² · 3", u8"= 12 kVA²"},
    {"(6 m / 2 s)^2", u8"(6 m / 2 s)²", u8"= 9 J·kg⁻¹"},
    {"6 m / (2 s)^2", u8"6 m / (2 s)²", u8"= 1.5 m·s⁻²"},
    {"(2 m)^2 / (1 m) * (4 m)^-1", u8"(2 m)² / 1 m · (4 m)⁻¹", "= 1"},
    {"(2 kVA)^2 / 1 kVA -> kVA", u8"(2 kVA)² / 1 kVA → kVA", "= 4 kVA"},

    // Unary minus.
    {"-(2 m)^2", u8"−(2 m)²", u8"= −4 m²"},
    {"(-2 m)^2", u8"(−2 m)²", u8"= 4 m²"},
    {"-2 m^2", u8"−2 m²", u8"= −2 m²"},

    // Parentheses that change nothing are still dropped.
    {"((2 m))^2", u8"(2 m)²", u8"= 4 m²"},
    {"((2 m)^2)", u8"(2 m)²", u8"= 4 m²"},
    {"6 m / (2 s)", "6 m / 2 s", u8"= 3 m·s⁻¹"},
    {"-(2 m)", u8"−2 m", u8"= −2 m"},
    {"(2)^2", u8"2²", "= 4"},
    {"((2))^2", u8"2²", "= 4"},
    {"(x)^2", u8"x²", "= 9"},

    // The same rules without units.
    {"(2 x)^2", u8"(2 · x)²", "= 36"},
    {"2 x^2", u8"2 · x²", "= 18"},
    {"(x y)^2", u8"(x · y)²", "= 36"},
    {"x y^2", u8"x · y²", "= 12"},
    {"(x/y)^2", u8"(x / y)²", "= 2.25"},
    {"x/y^2", u8"x / y²", "= 0.75"},
    {"(-x)^2", u8"(−x)²", "= 9"},
    {"-x^2", u8"−x²", u8"= −9"},
    {"(x^2)^3", u8"(x²)³", "= 729"},
    {"x^2^3", u8"x^(2³)", "= 6561"},
    {"(2^3)^2", u8"(2³)²", "= 64"},
    {"2^3^2", u8"2^(3²)", "= 512"},
    {"(2 y)^0", u8"(2 · y)⁰", "= 1"},
    {"(x + 1)^(-1)", u8"(x + 1)⁻¹", "= 0.25"},
    {"4^(1/2)", "4^(1/2)", "= 2"},
};

struct SimplifiedCase {
    const char* input;
    // The simplified expression line, or an empty string for none.
    const char* simplified;
};

// (a^m)^n becomes a^(m·n) only when a is a single operand. The parentheses
// of a call hold its argument and are never the base of a power.
inline constexpr SimplifiedCase simplifiedCases[] = {
    {"(x^2)^3", u8"x⁶"},
    {"((x^2)^3)^2", u8"x¹²"},
    {"(sin(x)^2)^3", u8"sin⁶(x)"},
    {"(x^2)^3 + (y^2)^2", u8"x⁶ + y⁴"},
    {"((2 m)^2)^3", u8"(2 m)⁶"},
    {"(2 m)^3^2", u8"(2 m)⁹"},
    {"(2 x^2)^3", ""},
    {"(x 2^2)^3", ""},
    {"(-x^2)^2", ""},
    {"(-2^2)^2", ""},
    {"(2 m^2)^3", ""},
    {"sin(x^2)^3", ""},
    {"abs(x^2)^2", ""},
    {"sqrt(x^2)^3", ""},
};

} // namespace PowerGroupingCases

#endif
