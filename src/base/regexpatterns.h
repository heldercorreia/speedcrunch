// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_REGEXPATTERNS_H
#define CORE_REGEXPATTERNS_H

#include <QRegularExpression>
#include <QStringView>

namespace RegExpPatterns {

// Matches one standalone numeric token (decimal, hex, octal, or binary).
// Example input/output: "x = 0xFF" -> match "0xFF"; "abc123def" -> no standalone match.
inline const QRegularExpression& numericToken()
{
    static const QRegularExpression pattern(
        QStringLiteral("(?<![\\p{L}\\p{N}])(?:0[xX][0-9A-Fa-f]+(?:[\\.,][0-9A-Fa-f]+)?|0[oO][0-7]+(?:[\\.,][0-7]+)?|0[bB][01]+(?:[\\.,][01]+)?|\\d+(?:[\\.,]\\d+)?(?:[eE][+\\-−]?\\d+)?)(?![\\p{L}\\p{N}])"));
    return pattern;
}

// Matches a number in any base, with its digits in groups separated by spaces.
// A number without complete groups matches only up to its first space.
// Example input/output: "= 1 234.567 8 m" -> match "1 234.567 8"; "12 34" -> match "12" and "34".
inline const QRegularExpression& spaceGroupedNumber()
{
    static const QRegularExpression pattern = []() {
        const auto number = [](const char* prefix, const char* digit, int groupSize) {
            return QStringLiteral("%1(?:%2{1,%3}(?: %2{%3})+|%2+)(?:[.,](?:(?:%2{%3} )+%2{1,%3}|%2+))?(?!%2)")
                .arg(QLatin1String(prefix), QLatin1String(digit), QString::number(groupSize));
        };
        const QStringList bases{number("(?:0[xX]|#)", "[0-9A-Fa-f]", 4), number("0[oO]", "[0-7]", 3),
                                number("0[bB]", "[01]", 4), number("(?:0[dD])?", "[0-9]", 3)};
        return QRegularExpression(QStringLiteral("(?<![\\p{L}\\p{N}])(?:%1)")
                                      .arg(bases.join(QLatin1Char('|'))));
    }();
    return pattern;
}

// Matches a full string that is a signed numeric literal with optional spaces.
// Example input/output: "  - 1.23e4  " -> match; "1 + 2" -> no match.
inline const QRegularExpression& signedNumericLiteralWithSpaces()
{
    static const QRegularExpression pattern(
        QStringLiteral("^\\s*[+\\-−]?\\s*(?:0[xX][0-9A-Fa-f]+(?:[\\.,][0-9A-Fa-f]+)?|0[oO][0-7]+(?:[\\.,][0-7]+)?|0[bB][01]+(?:[\\.,][01]+)?|\\d+(?:[\\.,]\\d+)?(?:[eE][+\\-−]?\\d+)?)\\s*$"));
    return pattern;
}

// Matches an exponent suffix at the end of a decimal literal.
// Example input/output: "1.2e-3" -> match "e-3"; "1.2e" -> no match.
inline const QRegularExpression& decimalExponentSuffix()
{
    static const QRegularExpression pattern(QStringLiteral("[eE][+\\-−]?\\d+$"));
    return pattern;
}

// Captures a decimal mantissa and its exponent suffix, including the e.
inline const QRegularExpression& decimalScientificLiteral()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^([0-9.,_\s]+)(%1))").arg(decimalExponentSuffix().pattern()));
    return pattern;
}

// Matches one character that XML 1.0 does not allow in text.
// Example input/output: "a\x01b" -> match "\x01"; "a\tb" -> no match.
inline const QRegularExpression& invalidXmlCharacter()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"([\x{0}-\x{8}\x{B}\x{C}\x{E}-\x{1F}\x{FFFE}\x{FFFF}])"));
    return pattern;
}

// Captures a compact root sign (√ or ∛) and the name or number it applies to.
// Example input/output: "√2/3" -> captures "√" and "2"; "∛π" -> "∛" and "π".
inline const QRegularExpression& compactRootOperand()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(([\x{221A}\x{221B}])([\p{L}_][\p{L}\p{Nd}_]*|[0-9]+(?:[.,][0-9]+)?(?:[eE][+−-]?[0-9]+)?))"));
    return pattern;
}

// Matches radix separators accepted by parser helpers ('.' or ',').
// Example input/output: "12,34" -> match ","; "1234" -> no match.
inline const QRegularExpression& radixSeparator()
{
    static const QRegularExpression pattern(QStringLiteral("[\\.,]"));
    return pattern;
}

// Matches any Unicode line-break character handled by the editor/parser.
// Example input/output: "a\nb" -> match "\n"; "ab" -> no match.
inline const QRegularExpression& lineBreak()
{
    static const QRegularExpression pattern(
        QStringLiteral("[\\n\\r\\x{0085}\\x{2028}\\x{2029}]")
    );
    return pattern;
}

// Matches a token separator (characters not allowed in expression tokens).
// Example input/output: "a@b" -> match "@"; "a+b" -> no match.
inline const QRegularExpression& separatorToken()
{
    static const QRegularExpression pattern(
        // Match everything that is not alphanumeric or an expression operator.
        QStringLiteral(R"([^a-zA-Z0-9\+\-\−\*\×·÷\/⧸\^;\(\)\[\]%!=\\&\|<>\?#→\x0000])")
    );
    return pattern;
}

// Matches a trigonometric function call start, case-insensitive.
// Example input/output: "Sin (x)" -> match "Sin ("; "sinh(x)" -> no match.
inline const QRegularExpression& trigFunctionCall()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\b(?:sin|cos|tan|cot|sec|csc|cis|arcsin|arccos|arctan|arctan2|radians|degrees|gradians)\s*\()"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

// Matches a generic function-call start and captures function identifier.
// Example input/output: "foo(x)" -> captures "foo"; "1+2" -> no match.
inline const QRegularExpression& anyFunctionCall()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\b([\p{L}_][\p{L}\p{N}_]*)\s*\()"));
    return pattern;
}

// Matches standalone ASCII "pi" aliases for the π built-in constant.
// Example input/output: "cos(pi)" -> match "pi"; "pixel" -> no match.
inline const QRegularExpression& piAliasWord()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_])pi(?![\p{L}\p{N}_]))"));
    return pattern;
}

// Matches ASCII "pi" aliases for the π built-in constant, also right after
// the digits of a factor.
// Example input/output: "2pi/3" -> match "pi"; "pixel" -> no match.
inline const QRegularExpression& piAliasFactor()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}_])pi(?![\p{L}\p{N}_]))"));
    return pattern;
}

// Matches standalone ASCII "e" aliases for the ℯ built-in constant.
// Example input/output: "2*e" -> match "e"; "exp" -> no match.
inline const QRegularExpression& eAliasWord()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_])e(?![\p{L}\p{N}_]))"));
    return pattern;
}

// Returns true when identifier text names a trigonometric function.
// Example input/output: "tan" -> true; "round" -> false.
inline bool isTrigFunctionIdentifier(QStringView identifier)
{
    return identifier.compare(QStringLiteral("sin"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("cos"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("tan"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("cot"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("sec"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("csc"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("cis"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("arcsin"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("arccos"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("arctan"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("arctan2"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("degrees"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("radians"), Qt::CaseInsensitive) == 0
        || identifier.compare(QStringLiteral("gradians"), Qt::CaseInsensitive) == 0;
}

// Matches a full expression that is one plain function call.
// Example input/output: " f(x+1) " -> match; "f(x)+g(x)" -> no match.
inline const QRegularExpression& trivialSingleFunctionCall()
{
    static const QRegularExpression pattern(
        // Keep this intentionally strict (ASCII identifier only) so we don't
        // hide meaningful simplifications like "f²(x)".
        QStringLiteral("^\\s*[+\\-−]?\\s*[A-Za-z_][A-Za-z0-9_]*\\s*\\(.*\\)\\s*$"));
    return pattern;
}

// Matches a full unsigned decimal integer.
// Example input/output: "12345" -> match; "-123" -> no match.
inline const QRegularExpression& unsignedDecimalInteger()
{
    static const QRegularExpression pattern(QStringLiteral(R"(^\d+$)"));
    return pattern;
}

// Captures the base letter and digits of a prefixed integer literal.
// Example input/output: "0x1F4" -> "x", "1F4"; "0d12" -> "d", "12".
inline const QRegularExpression& prefixedIntegerLiteral()
{
    static const QRegularExpression pattern(QStringLiteral("^0([xXbBoOdD])([0-9A-Fa-f]+)$"));
    return pattern;
}

// Captures the integer digits, fraction digits and exponent of an unsigned
// decimal literal with a point or comma.
// Example input/output: "1.25e-3" -> "1", "25", "-3"; ",5" -> "", "5", "".
inline const QRegularExpression& exactDecimalLiteral()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^([0-9]*)(?:[.,]([0-9]*))?(?:[eE]([+-]?[0-9]{1,6}))?$)"));
    return pattern;
}

// Captures the numerator and optional denominator of an exact value.
inline const QRegularExpression& integerOrFraction()
{
    static const QRegularExpression pattern(QStringLiteral(R"(^(-?[0-9]+)(?:/([0-9]+))?$)"));
    return pattern;
}

// Matches a full unsigned decimal number (integer or fixed-point).
// Example input/output: "12.34" -> match; "+12.34" -> no match.
inline const QRegularExpression& unsignedDecimalNumber()
{
    static const QRegularExpression pattern(QStringLiteral(R"(^\d+(?:\.\d+)?$)"));
    return pattern;
}

// Matches a full signed decimal number.
// Example input/output: "-12.34" -> match; "12e3" -> no match.
inline const QRegularExpression& signedDecimalNumber()
{
    static const QRegularExpression pattern(QStringLiteral(R"(^[+\-]?\d+(?:\.\d+)?$)"));
    return pattern;
}

// Captures both numbers and the binary sign in an expression like "3-(-6)".
inline const QRegularExpression& decimalSumWithNegativeRightOperand()
{
    static const QString decimal = QStringLiteral(R"((?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+\-−]?\d+)?)");
    static const QRegularExpression pattern(
        QStringLiteral(R"(^([\-−]?%1)\s*([+\-−])\s*\(\s*[\-−]\s*(%1)\s*\)$)").arg(decimal));
    return pattern;
}

// Matches decimals equivalent to integers, capturing whole and fractional parts.
// Example input/output: "42.000" -> match groups ("42","000"); "42.01" -> match but not integer-equivalent by itself.
inline const QRegularExpression& unsignedIntegerEquivalentDecimal()
{
    static const QRegularExpression pattern(QStringLiteral(R"(^(\d+)\.(\d*)$)"));
    return pattern;
}

// Matches a simple unit identifier used by unit-token parsing.
// Example input/output: "m2" -> match; "m/s" -> no match.
inline const QRegularExpression& simpleUnitIdentifier()
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z_µμΩ°º˚][A-Za-z0-9_µμΩ°º˚]*$"));
    return pattern;
}

// Matches a simple quotient whose denominator is a parenthesized expression.
// Example input/output: "2/(m s^-1)" -> match; "2/m/s" -> no match.
inline const QRegularExpression& simpleParenthesizedDenominatorQuotient()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^\s*[+\-−]?\d+(?:\.\d+)?\s*/\s*\([^()]+\)\s*$)"));
    return pattern;
}

// Matches one bracketed unit block like "[kg]" and captures inner text.
// Example input/output: "1[kg]" -> match "[kg]" with group "kg".
inline const QRegularExpression& unitBrackets()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\[([^\[\]]+)\])"));
    return pattern;
}

// Matches one bracketed simple unit identifier and captures the identifier.
// Example input/output: "[rev]" -> match with group "rev"; "[kg·m]" -> no match.
inline const QRegularExpression& bracketedSimpleUnitIdentifier()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\[\s*([A-Za-z_µμΩ°º˚][A-Za-z0-9_µμΩ°º˚]*)\s*\])"));
    return pattern;
}

// Matches bracketed compact-angle unit tokens and captures the inner token.
// Example input/output: "1 [arcmin]" -> captures "arcmin"; "1 [′]" -> captures "′".
inline const QRegularExpression& compactAngleTokenInBrackets()
{
    static const QRegularExpression pattern(
        QStringLiteral("\\[\\s*([\\x{00B0}\\x{00BA}\\x{02DA}\\x{2032}\\x{2033}]|deg(?:ree)?|arcmin(?:ute)?|arcsec(?:ond)?)\\s*\\]"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

// Matches a missing quantity-space before unit bracket.
// Example input/output: "1[kg]" -> match "1[" with group "1".
inline const QRegularExpression& missingQuantSpBeforeUnit()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((\S)\[)"));
    return pattern;
}

// Matches value×[unit] style text to normalize as value [unit] in display.
// Example input/output: "750 · [h]" -> groups ("0","[h]"); "a · [h]" -> no match.
inline const QRegularExpression& valueTimesBracketedUnit()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((\d)\s*[*·×]\s*(\[[^\[\]]+\]))"));
    return pattern;
}

// Matches text ending in power-of-ten scientific notation:
// "*10^n", "× 10^n", or "× 10ⁿ", or with '·' for the multiplication sign
// setting.
// Example input/output: "1.2 × 10⁻³" -> match; "1.2e-3" -> no match.
inline const QRegularExpression& trailingPowerOfTenScientificNotation()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(.*(?:\*|×|·)\s*10(?:\^[−-]?\d+|[⁰¹²³⁴⁵⁶⁷⁸⁹⁻⁺]+)$)"));
    return pattern;
}

// Matches the standalone word "sum", case-insensitive.
// Example input/output: "sum(1;10;n)" -> match; "sums" -> no match.
inline const QRegularExpression& sumWord()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_$])sum(?![\p{L}\p{N}_$]))"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

// Matches the standalone word "prod", case-insensitive.
// Example input/output: "prod(1;5;n)" -> match; "product" -> no match.
inline const QRegularExpression& prodWord()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_$])prod(?![\p{L}\p{N}_$]))"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

// Matches the name i on its own.
// Example input/output: "x-2*i" -> match; "pi", "i(2)" -> no match.
inline const QRegularExpression& imaginaryUnitName()
{
    static const QRegularExpression pattern(QStringLiteral(R"((?<![\p{L}\p{N}_$])i(?![\p{L}\p{N}_$(]))"));
    return pattern;
}

// Matches the standalone word "sqrt", case-insensitive.
// Example input/output: "sqrt(x)" -> match; "asqrtb" -> no match.
inline const QRegularExpression& sqrtWord()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_$])sqrt(?![\p{L}\p{N}_$]))"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

// Matches a standalone "∛", with any number before it in group 1. Next to other
// identifier characters it stays part of one unknown name, so "∛8" stays invalid.
// Example input/output: "2∛(x)" -> match; "∛8" and "a2∛(x)" -> no match.
inline const QRegularExpression& cubeRootSymbol()
{
    static const QRegularExpression pattern(
        QStringLiteral(R"((?<![\p{L}\p{N}_$])(\p{N}*)∛(?![\p{L}\p{N}_$]))"));
    return pattern;
}

// Matches characters allowed in a standalone sexagesimal angle literal.
// Example input/output: "1°2′3″" -> full match; "cos(1°)" -> no full match.
inline const QRegularExpression& standaloneSexagesimalAngleLiteralAllowed()
{
    static const QRegularExpression pattern(
        QStringLiteral("^[\\s\\p{Zs}+\\-−0-9\\.,°º˚'′\"″]+$"));
    return pattern;
}

// Matches a decimal digit anywhere in the input.
// Example input/output: "°′″" -> no match; "1°" -> match.
inline const QRegularExpression& anyDigit()
{
    static const QRegularExpression pattern(QStringLiteral("\\d"));
    return pattern;
}

} // namespace RegExpPatterns

#endif
