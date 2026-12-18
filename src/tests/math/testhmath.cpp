// SPDX-FileCopyrightText: 2006-2010, 2014-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "math/hmath.h"
#include "math/zeta.h"
#include "math/floatnum/floatconst.h"
#include "math/floatnum/floatconvert.h"
#include "tests/testcommon.h"

#include <QtCore/QCoreApplication>

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>

using namespace std;
typedef HNumber::Format Format;

#define CHECK(x,y) check_value(__FILE__,__LINE__,#x,x,y)
#define CHECK_FORMAT(f,x,y) check_format(__FILE__,__LINE__,#x,x,f,y)
#define CHECK_PRECISE(x,y) check_precise(__FILE__,__LINE__,#x,x,y)
#define CHECK_KNOWN_ISSUE(x,y,n) check_value(__FILE__,__LINE__,#x,x,y,n)

static int hmath_total_tests = 0;
static int hmath_failed_tests = 0;
static int hmath_new_failed_tests = 0;

HNumber PI;

static void check_value(const char* file, int line, const char* msg, const HNumber& n, const char* expected, int issue = 0)
{
    ++hmath_total_tests;
    string result = HMath::format(n, HNumber::Format::Fixed()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, hmath_failed_tests, hmath_new_failed_tests, issue);
}

static void check_format(const char* file, int line, const char* msg, const HNumber& n, Format format, const char* expected)
{
    ++hmath_total_tests;
    string result = HMath::format(n, format).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, hmath_failed_tests, hmath_new_failed_tests);
}

static void check_precise(const char* file, int line, const char* msg, const HNumber& n, const char* expected)
{
    ++hmath_total_tests;
    string result = HMath::format(n, Format::Fixed() + Format::Precision(50)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, hmath_failed_tests, hmath_new_failed_tests);
}

void test_remove_trailing_zeroes()
{
    Format trimmed = Format::Fixed() + Format::Precision(3);
    trimmed.removeTrailingZeroes = true;
    CHECK_FORMAT(trimmed, HNumber("1.9999"), "2");
    CHECK_FORMAT(trimmed, HNumber("1200"), "1200");
    CHECK_FORMAT(trimmed, HNumber("1.203"), "1.203");
    CHECK_FORMAT(trimmed, HNumber("-0.0001"), "0");
    CHECK_FORMAT(trimmed, HNumber("NaN"), "NaN");
    CHECK_FORMAT(Format(trimmed), HNumber("3.14"), "3.14");
    CHECK_FORMAT(Format::Scientific() + trimmed, HNumber("1e20"), "1e20");
    CHECK_FORMAT(trimmed + Format::Decimal(), HNumber("3.14"), "3.14");
    CHECK_FORMAT(Format::Engineering() + Format::ForcedExponent(3) + trimmed,
                 HNumber("1200"), "1.2e3");
    CHECK_FORMAT(Format::Binary() + Format::PadBits(8) + trimmed,
                 HNumber("1.5"), "0b00000001.1");
    CHECK_FORMAT(Format::Fixed() + Format::Precision(3), HNumber("3.14"), "3.140");
}

void test_create()
{
    CHECK(HNumber("1.0"), "1");
    CHECK(HNumber("2.0"), "2");
    CHECK(HNumber("1e-3"), "0.001");

    // Too large or too small.
    CHECK(HNumber("1e1000000000"), "NaN");
    CHECK(HNumber("1e-1000000000"), "NaN");
    CHECK_FORMAT(Format::Scientific() + Format::Precision(2), HNumber("1e1000000000"), "NaN");
    CHECK_FORMAT(Format::Scientific() + Format::Precision(2), HNumber("1e-1000000000"), "NaN");
}

void test_format()
{
    // Fixed decimal digits.
    Format f = Format::Fixed();
    CHECK_FORMAT(f + Format::Precision(0), HNumber("NaN"), "NaN");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("0"), "0");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("1.1"), "1");
    CHECK_FORMAT(f + Format::Precision(1), HNumber("2.11"), "2.1");
    CHECK_FORMAT(f + Format::Precision(2), HNumber("3.111"), "3.11");
    CHECK_FORMAT(f + Format::Precision(1), HNumber("4.001"), "4.0");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("4.1111"), "4.111");
    CHECK_FORMAT(f + Format::Precision(2), HNumber("3.14"), "3.14");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("3.14"), "3.140");
    CHECK_FORMAT(f + Format::Precision(5), HNumber("3.14"), "3.14000");
    CHECK_FORMAT(f + Format::Precision(7), HNumber("3.14"), "3.1400000");
    CHECK_FORMAT(f + Format::Precision(7), HNumber("-0.001"), "-0.0010000");
    CHECK_FORMAT(f + Format::Precision(8), HNumber("-0.001"), "-0.00100000");
    CHECK_FORMAT(f + Format::Precision(9), HNumber("-0.001"), "-0.001000000");
    CHECK_FORMAT(f + Format::Precision(-1), HNumber("4.000000000000000000000000000000000000000000001"), "4");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("1.19502868068833652008E-6"), "0");
    CHECK_FORMAT(f + Format::Precision(1), HNumber("1.19502868068833652008E-6"), "0.0");
    CHECK_FORMAT(f + Format::Precision(2), HNumber("1.19502868068833652008E-6"), "0.00");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("1.19502868068833652008E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("1.195028680688336520083456938469843765E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("-1.19502868068833652008E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("0.0004999"), "0.000");
    // Half a unit of the last place rounds away from zero, as 0.0015 does. It
    // used to show as 0.000 because its first digit is below the last place.
    CHECK_FORMAT(f + Format::Precision(3), HNumber("0.0005"), "0.001");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("-0.0005"), "-0.001");
    CHECK_FORMAT(f + Format::Precision(3), HNumber("0.0015"), "0.002");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("0.84"), "1");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("-0.84"), "-1");
    CHECK_FORMAT(f + Format::Precision(0), HNumber("0.0999"), "0");
    CHECK_FORMAT(f + Format::Precision(6), HNumber("1.19502868068833652008E-6"), "0.000001");
    CHECK_FORMAT(f + Format::Precision(-1) + Format::Hexadecimal(), HNumber("0.6"), "0x0.9999999999999999999A"); /* Issue 659 */

    // Engineering notation.
    Format n = Format::Engineering();
    CHECK_FORMAT(n + Format::Precision(0), HNumber("NaN"), "NaN");
    CHECK_FORMAT(n + Format::Precision(0), HNumber("0"), "0");
    CHECK_FORMAT(n + Format::Precision(0), HNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(1), HNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(3), HNumber("3.14"), "3.140e0");
    CHECK_FORMAT(n + Format::Precision(5), HNumber("3.14"), "3.14000e0");
    CHECK_FORMAT(n + Format::Precision(7), HNumber("3.14"), "3.1400000e0");
    CHECK_FORMAT(n + Format::Precision(3), HNumber("-0.001"), "-1.000e-3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("0.0001"), "100.e-6");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("0.001"), "1.00e-3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("0.01"), "10.0e-3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("0.1"), "100.e-3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("1"), "1.00e0");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("10"), "10.0e0");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("100"), "100.e0");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("1000"), "1.00e3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("10000"), "10.0e3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("100000"), "100.e3");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("1000000"), "1.00e6");
    CHECK_FORMAT(n + Format::Precision(2), HNumber("10000000"), "10.0e6");

    // Scientific notation.
    Format e = Format::Scientific();
    CHECK_FORMAT(e + Format::Precision(0), HNumber("NaN"), "NaN");
    CHECK_FORMAT(e + Format::Precision(0), HNumber("0"), "0");
    CHECK_FORMAT(e + Format::Precision(0), HNumber("3.14"), "3e0");
    CHECK_FORMAT(e + Format::Precision(1), HNumber("3.14"), "3.1e0");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("3.14"), "3.14e0");
    CHECK_FORMAT(e + Format::Precision(3), HNumber("3.14"), "3.140e0");
    CHECK_FORMAT(e + Format::Precision(5), HNumber("3.14"), "3.14000e0");
    CHECK_FORMAT(e + Format::Precision(7), HNumber("3.14"), "3.1400000e0");
    CHECK_FORMAT(e + Format::Precision(3), HNumber("-0.001"), "-1.000e-3");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("0.0001"), "1.00e-4");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("0.001"), "1.00e-3");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("0.01"), "1.00e-2");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("0.1"), "1.00e-1");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("1"), "1.00e0");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("10"), "1.00e1");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("100"), "1.00e2");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("1000"), "1.00e3");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("10000"), "1.00e4");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("100000"), "1.00e5");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("1000000"), "1.00e6");
    CHECK_FORMAT(e + Format::Precision(2), HNumber("10000000"), "1.00e7");

    // General format.
    Format g = Format::General();
    CHECK_FORMAT(g + Format::Precision(-1), PI, "3.14159265358979323846");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0"), "0");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.000000001"), "1.000e-9");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.00000001"), "1.000e-8");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.0000001"), "1.000e-7");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.000001"), "1.000e-6");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.00001"), "1.000e-5");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.0001"), "1.000e-4");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.001"), "0.001");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.01"), "0.010");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("0.1"), "0.100");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("10"), "10.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("100"), "100.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("1000"), "1000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("10000"), "10000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("100000"), "100000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("1000000"), "1000000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("10000000"), "10000000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("100000000"), "100000000.000");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("1403.1977"), "1403.198");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("2604.1980"), "2604.198");
    CHECK_FORMAT(g + Format::Precision(3), HNumber("2.47e4"), "24700.000");

    const Format sixPlaces = g + Format::Precision(6);
    Format largeFixed = sixPlaces;
    largeFixed.keepLargeResultsInFixedPoint = true;
    CHECK_FORMAT(sixPlaces, HNumber("1000000000000000"), "1.000000e15");
    CHECK_FORMAT(largeFixed, HNumber("1000000000000000"), "1000000000000000.000000");
    CHECK_FORMAT(largeFixed, HNumber("-1234567890123456.1234567"), "-1234567890123456.123457");
    CHECK_FORMAT(Format::Precision(-1) + largeFixed, HNumber("4096000000000000"), "4096000000000000");
    CHECK_FORMAT(largeFixed, HNumber("1.23456789"), "1.234568");
    CHECK_FORMAT(largeFixed, HNumber("0.000001"), "0.000001");
    CHECK_FORMAT(largeFixed, HNumber("0.00000012"), "1.200000e-7");
    CHECK_FORMAT(largeFixed, HNumber("0"), "0");
    CHECK_FORMAT(largeFixed, HNumber("NaN"), "NaN");
    CHECK_FORMAT(largeFixed, HNumber("1e100"), "1.00000000000000000000e+100");
    CHECK_FORMAT(Format::Scientific() + largeFixed, HNumber("1000000000000000"), "1.000000e15");
}

void test_op()
{
    // Addition.
    CHECK(HNumber(0) + HNumber(0), "0");
    CHECK(HNumber(1) + HNumber(0), "1");
    CHECK(HNumber(1) + HNumber(1), "2");
    CHECK(HNumber(1) + HNumber(2), "3");
    CHECK(HNumber(1) + HNumber(10), "11");
    CHECK(HNumber(1) + HNumber(100), "101");
    CHECK(HNumber(1) + HNumber(1000), "1001");
    CHECK(HNumber("NaN") + HNumber(1000), "NaN");
    CHECK(HNumber(1000) + HNumber("NaN"), "NaN");

    // Subtraction.
    CHECK(HNumber(0) - HNumber(0), "0");
    CHECK(HNumber(1) - HNumber(0), "1");
    CHECK(HNumber(1) - HNumber(2), "-1");
    CHECK(HNumber("NaN") - HNumber(1000), "NaN");
    CHECK(HNumber(1000) - HNumber("NaN"), "NaN");

    // Division.
    CHECK(HNumber(1) / HNumber(2), "0.5");
    CHECK(HNumber(1) / HMath::sin(PI), "NaN");
    CHECK(HNumber("NaN") / HNumber(1000), "NaN");
    CHECK(HNumber(1000) / HNumber("NaN"), "NaN");

    // Division by zero.
    CHECK(HNumber(1) / HNumber(0), "NaN");
    CHECK(HNumber(1) / HMath::sin(0), "NaN");
    CHECK(HNumber(1) / HMath::sin(PI), "NaN");
    CHECK(HNumber(1) / HMath::cos(PI/2), "NaN");
    CHECK(HNumber(1) / HMath::tan(0), "NaN");
    CHECK(HNumber(1) / HMath::tan(PI), "NaN");
    CHECK(HNumber(1) / HMath::trunc("0.123"), "NaN");
    CHECK(HNumber(1) / HMath::round("0.456"), "NaN");
    CHECK(HNumber(1) / HMath::binomialPmf(1, 10, 0), "NaN");

    CHECK_PRECISE(HNumber(1) / HNumber(3), "0.33333333333333333333333333333333333333333333333333");
    CHECK_PRECISE(HNumber(2) / HNumber(3), "0.66666666666666666666666666666666666666666666666667");
    CHECK_PRECISE(HNumber(1) / HNumber(7), "0.14285714285714285714285714285714285714285714285714");
    CHECK_PRECISE(HNumber(2) / HNumber(7), "0.28571428571428571428571428571428571428571428571429");
    CHECK_PRECISE(HNumber(3) / HNumber(7), "0.42857142857142857142857142857142857142857142857143");
    CHECK_PRECISE(HNumber(4) / HNumber(7), "0.57142857142857142857142857142857142857142857142857");
    CHECK_PRECISE(HNumber(1) / HNumber(9), "0.11111111111111111111111111111111111111111111111111");

    // Multiplication.
    CHECK(HNumber(0)* HNumber(0), "0");
    CHECK(HNumber("1.0")* HNumber("0.0"), "0");
    CHECK(HNumber(1)* HNumber(1), "1");
    CHECK(HNumber(3)* HNumber(-4), "-12");
    CHECK(HNumber(-2)* HNumber(5), "-10");
    CHECK(HNumber(6)* HNumber(7), "42");
    CHECK(HNumber("1.5")* HNumber("1.5"), "2.25");
    CHECK(HNumber("NaN") * HNumber(1000), "NaN");
    CHECK(HNumber(1000) * HNumber("NaN"), "NaN");
}

void test_functions()
{
    CHECK(PI, "3.14159265358979323846");
    CHECK_PRECISE(PI, "3.14159265358979323846264338327950288419716939937511");

    CHECK(HMath::abs("NaN"), "NaN");
    CHECK(HMath::abs("0"), "0");
    CHECK(HMath::abs("1"), "1");
    CHECK(HMath::abs("100"), "100");
    CHECK(HMath::abs("-100"), "100");
    CHECK(HMath::abs("-3.14159"), "3.14159");
    CHECK(HMath::abs("-0.00000014159"), "0.00000014159");

    CHECK(HMath::floor("NaN"), "NaN");
    CHECK(HMath::floor("0"), "0");
    CHECK(HMath::floor("5"), "5");
    CHECK(HMath::floor("-5"), "-5");
    CHECK(HMath::floor("3.14"), "3");
    CHECK(HMath::floor("1.77"), "1");
    CHECK(HMath::floor("-2.6041980"), "-3");
    CHECK(HMath::floor("2.6041980"), "2");
    CHECK(HMath::floor("0.000001"), "0");
    CHECK(HMath::floor("-0.000001"), "-1");
    CHECK(HMath::floor(HNumber(1) / 3 * 3), "1");

    CHECK(HMath::ceil("NaN"), "NaN");
    CHECK(HMath::ceil("0"), "0");
    CHECK(HMath::ceil("5"), "5");
    CHECK(HMath::ceil("-5"), "-5");
    CHECK(HMath::ceil("3.14"), "4");
    CHECK(HMath::ceil("1.77"), "2");
    CHECK(HMath::ceil("-2.6041980"), "-2");
    CHECK(HMath::ceil("2.6041980"), "3");
    CHECK(HMath::ceil("0.000001"), "1");
    CHECK(HMath::ceil("-0.000001"), "0");
    CHECK(HMath::ceil(HMath::log(2, 128)), "7");

    CHECK(HMath::gcd("NaN", "NaN"), "NaN");
    CHECK(HMath::gcd("NaN", "5"), "NaN");
    CHECK(HMath::gcd("5", "NaN"), "NaN");
    CHECK(HMath::gcd("0", "0"), "0");
    CHECK(HMath::gcd("0", "5"), "5");
    CHECK(HMath::gcd("5", "0"), "5");
    CHECK(HMath::gcd("0", "-5"), "5");
    CHECK(HMath::gcd("-5", "0"), "5");
    CHECK(HMath::gcd("9", "-27"), "9");
    CHECK(HMath::gcd("99", "103"), "1");
    CHECK(HMath::gcd("-102", "306"), "102");

    CHECK(HMath::lcm("NaN", "NaN"), "NaN");
    CHECK(HMath::lcm("NaN", "5"), "NaN");
    CHECK(HMath::lcm("5", "NaN"), "NaN");
    CHECK(HMath::lcm("0", "0"), "0");
    CHECK(HMath::lcm("0", "5"), "0");
    CHECK(HMath::lcm("5", "0"), "0");
    CHECK(HMath::lcm("9", "-27"), "27");
    CHECK(HMath::lcm("99", "103"), "10197");
    CHECK(HMath::lcm("-102", "306"), "306");

    CHECK(HMath::round("NaN"), "NaN");
    CHECK(HMath::round("3.14"), "3");
    CHECK(HMath::round("-1.77"), "-2");

    CHECK(HMath::round("NaN", 3), "NaN");
    CHECK(HMath::round("0.005", -3), "0");
    CHECK(HMath::round("0.005", 2), "0");
    CHECK(HMath::round("0.00000000055", 2), "0");
    CHECK(HMath::round("3.14159", 4), "3.1416");
    CHECK(HMath::round("3.14159", 3), "3.142");
    CHECK(HMath::round("3.14159", 2), "3.14");
    CHECK(HMath::round("3.14159", 1), "3.1");
    CHECK(HMath::round("3.14159", 0), "3");
    CHECK(HMath::round("-2.6041980", 4), "-2.6042");
    CHECK(HMath::round("-2.6041980", 3), "-2.604");
    CHECK(HMath::round("-2.6041980", 2), "-2.6");
    CHECK(HMath::round("-2.6041980", 1), "-2.6");
    CHECK(HMath::round("-2.6041980", 0), "-3");

    CHECK(HMath::round("0.5", 0), "0");
    CHECK(HMath::round("1.5", 0), "2");
    CHECK(HMath::round("2.5", 0), "2");
    CHECK(HMath::round("3.5", 0), "4");
    CHECK(HMath::round("-0.5", 0), "0");
    CHECK(HMath::round("-1.5", 0), "-2");

    CHECK(HMath::trunc("NaN"), "NaN");
    CHECK(HMath::trunc("0"), "0");
    CHECK(HMath::trunc("3.14"), "3");
    CHECK(HMath::trunc("1.77"), "1");

    CHECK(HMath::trunc("NaN", 3), "NaN");
    CHECK(HMath::trunc("0.00013", -3), "0");
    CHECK(HMath::trunc("0.00013", 4), "0.0001");
    CHECK(HMath::trunc("3.14159", 4), "3.1415");
    CHECK(HMath::trunc("3.14159", 3), "3.141");
    CHECK(HMath::trunc("3.14159", 2), "3.14");
    CHECK(HMath::trunc("3.14159", 1), "3.1");
    CHECK(HMath::trunc("3.14159", 0), "3");
    CHECK(HMath::trunc("-2.6041980", 4), "-2.6041");
    CHECK(HMath::trunc("-2.6041980", 3), "-2.604");
    CHECK(HMath::trunc("-2.6041980", 2), "-2.6");
    CHECK(HMath::trunc("-2.6041980", 1), "-2.6");
    CHECK(HMath::trunc("-2.6041980", 0), "-2");
    CHECK(HMath::trunc("-2.6041980", 999), "-2.604198");
    CHECK(HMath::trunc("-2.6041980", -2), "0");

    CHECK(HMath::integer("NaN"), "NaN");
    CHECK(HMath::integer("0"), "0");
    CHECK(HMath::integer("0.25"), "0");
    CHECK(HMath::integer("0.85"), "0");
    CHECK(HMath::integer("14.0377"), "14");
    CHECK(HMath::integer("-0.25"), "0");
    CHECK(HMath::integer("-0.85"), "0");
    CHECK(HMath::integer("-14.0377"), "-14");

    CHECK(HMath::frac("NaN"), "NaN");
    CHECK(HMath::frac("0"), "0");
    CHECK(HMath::frac("3.14159"), "0.14159");
    CHECK(HMath::frac("0.14159"), "0.14159");
    CHECK(HMath::frac("-3.14159"), "-0.14159");
    CHECK(HMath::frac("-0.14159"), "-0.14159");

    CHECK(HMath::sqrt("NaN"), "NaN");
    CHECK(HMath::sqrt(-1), "NaN");
    CHECK(HMath::sqrt(0), "0");
    CHECK(HMath::sqrt(1), "1");
    CHECK(HMath::sqrt(4), "2");
    CHECK(HMath::sqrt(9), "3");
    CHECK(HMath::sqrt(16), "4");
    CHECK(HMath::sqrt("0.04"), "0.2");
    CHECK(HMath::sqrt("0.09"), "0.3");
    CHECK(HMath::sqrt("0.16"), "0.4");
    CHECK_PRECISE(HMath::sqrt(2), "1.41421356237309504880168872420969807856967187537695");
    CHECK_PRECISE(HMath::sqrt(3), "1.73205080756887729352744634150587236694280525381038");
    CHECK_PRECISE(HMath::sqrt(5), "2.23606797749978969640917366873127623544061835961153");
    CHECK_PRECISE(HMath::sqrt(7), "2.64575131106459059050161575363926042571025918308245");
    CHECK_PRECISE(HMath::sqrt(8), "2.82842712474619009760337744841939615713934375075390");
    CHECK_PRECISE(HMath::sqrt(10), "3.16227766016837933199889354443271853371955513932522");
    CHECK_PRECISE(HMath::sqrt(11), "3.31662479035539984911493273667068668392708854558935");
    CHECK_PRECISE(HMath::sqrt(12), "3.46410161513775458705489268301174473388561050762076");
    CHECK_PRECISE(HMath::sqrt(13), "3.60555127546398929311922126747049594625129657384525");
    CHECK_PRECISE(HMath::sqrt(14), "3.74165738677394138558374873231654930175601980777873");
    CHECK_PRECISE(HMath::sqrt(15), "3.87298334620741688517926539978239961083292170529159");
    CHECK_PRECISE(HMath::sqrt(17), "4.12310562561766054982140985597407702514719922537362");
    CHECK_PRECISE(HMath::sqrt(18), "4.24264068711928514640506617262909423570901562613084");
    CHECK_PRECISE(HMath::sqrt(19), "4.35889894354067355223698198385961565913700392523244");
    CHECK_PRECISE(HMath::sqrt(20), "4.47213595499957939281834733746255247088123671922305");

    CHECK(HMath::cbrt("NaN"), "NaN");
    CHECK(HMath::cbrt(0), "0");
    CHECK(HMath::cbrt(1), "1");
    CHECK(HMath::cbrt(-1), "-1");
    CHECK(HMath::cbrt(8), "2");
    CHECK(HMath::cbrt(-8), "-2");
    CHECK(HMath::cbrt(27), "3");
    CHECK(HMath::cbrt(-27), "-3");
    CHECK(HMath::cbrt(64), "4");
    CHECK(HMath::cbrt(-64), "-4");
    CHECK(HMath::cbrt("0.008"), "0.2");
    CHECK(HMath::cbrt("-0.008"), "-0.2");
    CHECK(HMath::cbrt("0.027"), "0.3");
    CHECK(HMath::cbrt("-0.027"), "-0.3");
    CHECK(HMath::cbrt("0.064"), "0.4");
    CHECK(HMath::cbrt("-0.064"), "-0.4");
    CHECK_PRECISE(HMath::cbrt(2), "1.25992104989487316476721060727822835057025146470151");
    CHECK_PRECISE(HMath::cbrt(3), "1.44224957030740838232163831078010958839186925349935");
    CHECK_PRECISE(HMath::cbrt(-20), "-2.71441761659490657151808946967948920480510776948910");

    CHECK(HMath::sgn("NaN"), "NaN");
    CHECK(HMath::sgn(0), "0");
    CHECK(HMath::sgn(1), "1");
    CHECK(HMath::sgn(-1), "-1");
    CHECK(HMath::sgn(2), "1");
    CHECK(HMath::sgn(-2), "-1");

    CHECK(HMath::factorial("NaN"), "NaN");
    CHECK(HMath::factorial(-1), "NaN");
    CHECK(HMath::factorial(0), "1");
    CHECK(HMath::factorial(1), "1");
    CHECK(HMath::factorial(2), "2");
    CHECK(HMath::factorial(3), "6");
    CHECK(HMath::factorial(4), "24");
    CHECK(HMath::factorial(5), "120");
    CHECK(HMath::factorial(6), "720");
    CHECK(HMath::factorial(7), "5040");
    CHECK(HMath::factorial(8), "40320");
    CHECK_PRECISE(HMath::factorial("5.23"), "178.50732778544229114185259335979946974446422321576241");
    CHECK(HMath::factorial("-5"), "NaN");

    CHECK(HMath::factorial("NaN", "NaN"), "NaN");
    CHECK(HMath::factorial("NaN", 7), "NaN");
    CHECK(HMath::factorial(8, "NaN"), "NaN");
    CHECK(HMath::factorial(8, 0), "0");
    CHECK(HMath::factorial(8, 6), "336");
    CHECK(HMath::factorial(8, 7), "56");
    CHECK(HMath::factorial(8, 8), "8");

    CHECK(HMath::nCr("NaN", "NaN"), "NaN");
    CHECK(HMath::nCr("NaN", 5), "NaN");
    CHECK(HMath::nCr(5, "NaN"), "NaN");
    CHECK(HMath::nCr(21, -1), "0");
    CHECK(HMath::nCr(-21, 2), "231");
    CHECK(HMath::nCr(21, 0), "1");
    CHECK(HMath::nCr(21, 1), "21");
    CHECK(HMath::nCr(21, 2), "210");
    CHECK(HMath::nCr(21, 3), "1330");
    CHECK(HMath::nCr(21, 19), "210");
    CHECK(HMath::nCr(21, 20), "21");
    CHECK(HMath::nCr(21, 21), "1");
    CHECK(HMath::nCr(21, 22), "0");
    CHECK(HMath::nCr(0, 0), "1");

    CHECK(HMath::nPr("NaN", "NaN"), "NaN");
    CHECK(HMath::nPr("NaN", 5), "NaN");
    CHECK(HMath::nPr(5, "NaN"), "NaN");
    CHECK(HMath::nPr(21, 22), "0");
    CHECK(HMath::nPr(-21, 2), "462");
    CHECK(HMath::nPr(21, -1), "0.04545454545454545455");
    CHECK(HMath::nPr(0, 0), "1");
    CHECK(HMath::nPr(21, 0), "1");
    CHECK(HMath::nPr(21, 1), "21");
    CHECK(HMath::nPr(21, 2), "420");
    CHECK(HMath::nPr(21, 3), "7980");
    CHECK(HMath::nPr(21, 4), "143640");
    CHECK(HMath::nPr(21, 5), "2441880");
    CHECK(HMath::nPr(21, 6), "39070080");
    CHECK(HMath::nPr(21, 7), "586051200");

    CHECK(HMath::raise("NaN", "NaN"), "NaN");
    CHECK(HMath::raise("NaN", "0"), "NaN");
    CHECK(HMath::raise("-1", "NaN"), "NaN");
    CHECK(HMath::raise("0", "0"), "NaN");
    CHECK(HMath::raise(10, -3), "0.001");
    CHECK(HMath::raise(10, -2), "0.01");
    CHECK(HMath::raise(10, -1), "0.1");
    CHECK(HMath::raise(10, 0), "1");
    CHECK(HMath::raise(10, 1), "10");
    CHECK(HMath::raise(10, 2), "100");
    CHECK(HMath::raise(10, 3), "1000");
    CHECK(HMath::raise(10, 4), "10000");
    CHECK(HMath::raise("2", "2"), "4");
    CHECK(HMath::raise("3", "3"), "27");
    CHECK(HMath::raise("4", "4"), "256");
    CHECK(HMath::raise("-27", HNumber("1") / HNumber("3")), "-3");
    CHECK(HMath::raise("-27", HNumber("-1") / HNumber("3")), "-0.33333333333333333333");
    CHECK(HMath::raise("-1", HNumber("1") / HNumber("7")), "-1");
    CHECK(HMath::raise("-1", HNumber("2") / HNumber("3")), "1");
    CHECK(HMath::raise("-8", HNumber("2") / HNumber("3")), "4");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("3")), "-2.3513346877207574895");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("9")), "-1.32975454563978597291");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("27")), "-1.0996567925533755264");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("3.123")), "2.27347485100383238372");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("9.123")), "1.32465488702830785593");
    CHECK(HMath::raise("-13", HNumber("1") / HNumber("27.123")), "1.09918315510346486963");
    CHECK(HMath::raise("-2", HMath::pi()), "NaN");
    CHECK_PRECISE(HMath::raise("2", "0.1"), "1.07177346253629316421300632502334202290638460497756");
    CHECK_PRECISE(HMath::raise("2", "0.2"), "1.14869835499703500679862694677792758944385088909780");
    CHECK_PRECISE(HMath::raise("2", "0.3"), "1.23114441334491628449939306916774310987613776110082");

    CHECK(HMath::exp("NaN"), "NaN");
    CHECK(HMath::exp("0"), "1");
    CHECK_PRECISE(HMath::exp("0.1"), "1.10517091807564762481170782649024666822454719473752");
    CHECK_PRECISE(HMath::exp("0.2"), "1.22140275816016983392107199463967417030758094152050");
    CHECK_PRECISE(HMath::exp("0.3"), "1.34985880757600310398374431332800733037829969735937");
    CHECK_PRECISE(HMath::exp("0.4"), "1.49182469764127031782485295283722228064328277393743");
    CHECK_PRECISE(HMath::exp("0.5"), "1.64872127070012814684865078781416357165377610071015");
    CHECK_PRECISE(HMath::exp("0.6"), "1.82211880039050897487536766816286451338223880854644");
    CHECK_PRECISE(HMath::exp("0.7"), "2.01375270747047652162454938858306527001754239414587");
    CHECK_PRECISE(HMath::exp("0.8"), "2.22554092849246760457953753139507675705363413504848");
    CHECK_PRECISE(HMath::exp("0.9"), "2.45960311115694966380012656360247069542177230644008");
    CHECK_PRECISE(HMath::exp("1.0"), "2.71828182845904523536028747135266249775724709369996");
    CHECK_PRECISE(HMath::exp("100"), "26881171418161354484126255515800135873611118.77374192241519160861528028703490956400000000000000"/*"91415887109722"*/);
    {
        const HMath::ScopedExtraPrecision precision(16);
        const HNumber x("-1e-60");
        CHECK_PRECISE(HMath::expMinusOne(x) / x, "1.00000000000000000000000000000000000000000000000000");
        CHECK(HMath::sqrt(25), "5");
    }

    CHECK(HMath::binomialPmf("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::binomialPmf("NaN", "NaN", "0.5"), "NaN");
    CHECK(HMath::binomialPmf("NaN", "10", "NaN"), "NaN");
    CHECK(HMath::binomialPmf("NaN", "10", "0.5"), "NaN");
    CHECK(HMath::binomialPmf("5", "NaN", "NaN"), "NaN");
    CHECK(HMath::binomialPmf("5", "NaN", "0.5"), "NaN");
    CHECK(HMath::binomialPmf("5", "10", "NaN"), "NaN");
    CHECK(HMath::binomialPmf("5", "10", "0.5"), "0.24609375");
    CHECK(HMath::binomialPmf("-5", "10", "0.5"), "0");
    CHECK_PRECISE(HMath::binomialPmf("5", "10", "0.5"), "0.24609375000000000000000000000000000000000000000000");

    CHECK(HMath::binomialCdf("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::binomialCdf("NaN", "NaN", "0.5"), "NaN");
    CHECK(HMath::binomialCdf("NaN", "10", "NaN"), "NaN");
    CHECK(HMath::binomialCdf("NaN", "10", "0.5"), "NaN");
    CHECK(HMath::binomialCdf("5", "NaN", "NaN"), "NaN");
    CHECK(HMath::binomialCdf("5", "NaN", "0.5"), "NaN");
    CHECK(HMath::binomialCdf("5", "10", "NaN"), "NaN");
    CHECK(HMath::binomialCdf("5", "10", "0.5"), "0.623046875");
    CHECK(HMath::binomialCdf("-5", "10", "0.5"), "0");
    CHECK_PRECISE(HMath::binomialCdf("5", "10", "0.5"), "0.62304687500000000000000000000000000000000000000000");

    CHECK(HMath::binomialMean("NaN", "NaN"), "NaN");
    CHECK(HMath::binomialMean("NaN", "0.5"), "NaN");
    CHECK(HMath::binomialMean("10", "NaN"), "NaN");
    CHECK(HMath::binomialMean("10", "0.5"), "5");
    CHECK(HMath::binomialMean("-10", "0.5"), "NaN");
    CHECK_PRECISE(HMath::binomialMean("10", "0.5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(HMath::binomialVariance("NaN", "NaN"), "NaN");
    CHECK(HMath::binomialVariance("NaN", "0.5"), "NaN");
    CHECK(HMath::binomialVariance("10", "NaN"), "NaN");
    CHECK(HMath::binomialVariance("10", "0.5"), "2.5");
    CHECK(HMath::binomialVariance("-10", "0.5"), "NaN");
    CHECK_PRECISE(HMath::binomialVariance("10", "0.5"), "2.50000000000000000000000000000000000000000000000000");

    CHECK(HMath::hypergeometricPmf("NaN", "NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricPmf("NaN", "NaN", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricPmf("NaN", "NaN", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricPmf("NaN", "NaN", "10", "5"), "NaN");
    CHECK(HMath::hypergeometricPmf("1", "15", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricPmf("1", "15", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricPmf("1", "15", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricPmf("-1", "15", "10", "5"), "0");
    CHECK(HMath::hypergeometricPmf("1", "15", "10", "5"), "0.01665001665001665002");
    CHECK_PRECISE(HMath::hypergeometricPmf("1", "15", "10", "5"), "0.01665001665001665001665001665001665001665001665002");

    CHECK(HMath::hypergeometricCdf("NaN", "NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricCdf("NaN", "NaN", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricCdf("NaN", "NaN", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricCdf("NaN", "NaN", "10", "5"), "NaN");
    CHECK(HMath::hypergeometricCdf("1", "15", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricCdf("1", "15", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricCdf("1", "15", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricCdf("-1", "15", "10", "5"), "0");
    CHECK(HMath::hypergeometricCdf("1", "15", "10", "5"), "0.01698301698301698302");
    CHECK_PRECISE(HMath::hypergeometricCdf("1", "15", "10", "5"), "0.01698301698301698301698301698301698301698301698302");

    CHECK(HMath::hypergeometricMean("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricMean("NaN", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricMean("15", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricMean("15", "10", "5"), "3.33333333333333333333");
    CHECK_PRECISE(HMath::hypergeometricMean("15", "10", "5"), "3.33333333333333333333333333333333333333333333333333");

    CHECK(HMath::hypergeometricVariance("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::hypergeometricVariance("NaN", "NaN", "5"), "NaN");
    CHECK(HMath::hypergeometricVariance("15", "10", "NaN"), "NaN");
    CHECK(HMath::hypergeometricVariance("15", "10", "5"), "0.79365079365079365079");
    CHECK_PRECISE(HMath::hypergeometricVariance("15", "10", "5"), "0.79365079365079365079365079365079365079365079365079");

    CHECK(HMath::poissonPmf("NaN", "NaN"), "NaN");
    CHECK(HMath::poissonPmf("NaN", "5"), "NaN");
    CHECK(HMath::poissonPmf("2", "NaN"), "NaN");
    CHECK(HMath::poissonPmf("-2", "5"), "0");
    CHECK(HMath::poissonPmf("2", "5"), "0.08422433748856833871");
    CHECK_PRECISE(HMath::poissonPmf("2", "5"), "0.08422433748856833870795060528935530311061981284194");

    CHECK(HMath::poissonCdf("NaN", "NaN"), "NaN");
    CHECK(HMath::poissonCdf("NaN", "5"), "NaN");
    CHECK(HMath::poissonCdf("2", "NaN"), "NaN");
    CHECK(HMath::poissonCdf("-2", "5"), "0");
    CHECK(HMath::poissonCdf("2", "5"), "0.12465201948308114129");
    CHECK_PRECISE(HMath::poissonCdf("2", "5"), "0.12465201948308114128776689582824584860371732300607");

    CHECK(HMath::poissonMean("NaN"), "NaN");
    CHECK(HMath::poissonMean("5"), "5");
    CHECK(HMath::poissonMean("-5"), "NaN");
    CHECK_PRECISE(HMath::poissonMean("5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(HMath::poissonVariance("NaN"), "NaN");
    CHECK(HMath::poissonVariance("5"), "5");
    CHECK(HMath::poissonVariance("-5"), "NaN");
    CHECK_PRECISE(HMath::poissonVariance("5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(HMath::ln("NaN"), "NaN");
    CHECK(HMath::ln("-0.1"), "NaN");
    CHECK(HMath::ln("0"), "NaN");
    CHECK(HMath::ln("0.00000000001"), "-25.3284360229345025242");
    CHECK_PRECISE(HMath::ln("0.1"), "-2.30258509299404568401799145468436420760110148862877");
    CHECK_PRECISE(HMath::ln("0.2"), "-1.60943791243410037460075933322618763952560135426852");
    CHECK_PRECISE(HMath::ln("0.3"), "-1.20397280432593599262274621776183850295361093080602");
    CHECK_PRECISE(HMath::ln("0.4"), "-0.91629073187415506518352721176801107145010121990826");
    CHECK_PRECISE(HMath::ln("0.5"), "-0.69314718055994530941723212145817656807550013436026");
    CHECK_PRECISE(HMath::ln("0.6"), "-0.51082562376599068320551409630366193487811079644577");
    CHECK_PRECISE(HMath::ln("0.7"), "-0.35667494393873237891263871124118447796401675904691");
    CHECK_PRECISE(HMath::ln("0.8"), "-0.22314355131420975576629509030983450337460108554801");
    CHECK_PRECISE(HMath::ln("0.9"), "-0.10536051565782630122750098083931279830612037298327");
    CHECK_PRECISE(HMath::ln("1.0"), "0");
    CHECK_PRECISE(HMath::ln("1.1"), "0.09531017980432486004395212328076509222060536530864");
    CHECK_PRECISE(HMath::ln("1.2"), "0.18232155679395462621171802515451463319738933791449");
    CHECK_PRECISE(HMath::ln("1.3"), "0.26236426446749105203549598688095439720416645613143");
    CHECK_PRECISE(HMath::ln("1.4"), "0.33647223662121293050459341021699209011148337531334");
    CHECK_PRECISE(HMath::ln("1.5"), "0.40546510810816438197801311546434913657199042346249");
    CHECK_PRECISE(HMath::ln("1.6"), "0.47000362924573555365093703114834206470089904881225");
    CHECK_PRECISE(HMath::ln("1.7"), "0.53062825106217039623154316318876232798710152395697");
    CHECK_PRECISE(HMath::ln("1.8"), "0.58778666490211900818973114061886376976937976137698");
    CHECK_PRECISE(HMath::ln("1.9"), "0.64185388617239477599103597720348932963627777267036");
    CHECK_PRECISE(HMath::ln("2.0"), "0.69314718055994530941723212145817656807550013436026");
    CHECK_PRECISE(HMath::ln("3.0"), "1.09861228866810969139524523692252570464749055782275");
    CHECK_PRECISE(HMath::ln("4.0"), "1.38629436111989061883446424291635313615100026872051");
    CHECK_PRECISE(HMath::ln("100"), "4.60517018598809136803598290936872841520220297725755");

    CHECK(HMath::lg("NaN"), "NaN");
    CHECK(HMath::lg("-1"), "NaN");
    CHECK(HMath::lg("0"), "NaN");
    CHECK(HMath::lg("1e-5"), "-5");
    CHECK(HMath::lg("1e-4"), "-4");
    CHECK(HMath::lg("1e-3"), "-3");
    CHECK(HMath::lg("10"), "1");
    CHECK(HMath::lg("100"), "2");
    CHECK(HMath::lg("1000"), "3");
    CHECK(HMath::lg("10000"), "4");
    CHECK(HMath::lg("1e5"), "5");
    CHECK(HMath::lg("1e6"), "6");
    CHECK(HMath::lg("1e7"), "7");
    CHECK(HMath::lg("1e8"), "8");
    CHECK(HMath::lg("1e9"), "9");
    CHECK(HMath::lg("1e10"), "10");
    CHECK(HMath::lg("0.00000000001"), "-11");

    CHECK(HMath::lb("NaN"), "NaN");
    CHECK(HMath::lb("-1"), "NaN");
    CHECK(HMath::lb("0"), "NaN");
    CHECK(HMath::lb("1"), "0");
    CHECK(HMath::lb("2"), "1");
    CHECK(HMath::lb("4"), "2");
    CHECK(HMath::lb("8"), "3");
    CHECK(HMath::lb("16"), "4");
    CHECK(HMath::lb("32"), "5");
    CHECK(HMath::lb("0.00000000001"), "-36.54120904376098582657");

    CHECK(HMath::log("NaN", "NaN"), "NaN");
    CHECK(HMath::log("1", "NaN"), "NaN");
    CHECK(HMath::log("NaN", "1"), "NaN");
    CHECK(HMath::log("123", "1234"), "1.47916531845224081828");
    CHECK(HMath::log("0.123", "0.1234"), "0.99845065797473594741");
    CHECK(HMath::log("0.00000000001", "0.00000000000001"), "1.27272727272727272727");

    CHECK(HMath::sin("NaN"), "NaN");
    CHECK(HMath::sin("0"), "0");
    CHECK(HMath::sin(PI), "0");
    CHECK(HMath::sin(PI*2), "0");
    CHECK(HMath::sin(PI*(-1)), "0");
    CHECK(HMath::sin(PI*(-3)), "0");
    CHECK(HMath::sin(PI*6/3), "0");
    CHECK(HMath::sin(PI*9/3), "0");
    CHECK(HMath::sin(PI/2), "1");
    CHECK(HMath::sin(PI/4), "0.7071067811865475244");
    CHECK(HMath::sin(PI/3), "0.86602540378443864676");
    CHECK(HMath::sin(PI*2/3), "0.86602540378443864676");
    CHECK(HMath::sin(PI*4/3), "-0.86602540378443864676");
    CHECK(HMath::sin(PI*5/3), "-0.86602540378443864676");
    CHECK(HMath::sin(PI*7/3), "0.86602540378443864676");
    CHECK_PRECISE(HMath::sin("0.0"), "0");
    CHECK_PRECISE(HMath::sin("0.1"), "0.09983341664682815230681419841062202698991538801798");
    CHECK_PRECISE(HMath::sin("0.2"), "0.19866933079506121545941262711838975037020672954021");
    CHECK_PRECISE(HMath::sin("0.3"), "0.29552020666133957510532074568502737367783211174262");
    CHECK_PRECISE(HMath::sin("0.4"), "0.38941834230865049166631175679570526459306018344396");
    CHECK_PRECISE(HMath::sin("0.5"), "0.47942553860420300027328793521557138808180336794060");
    CHECK_PRECISE(HMath::sin("0.6"), "0.56464247339503535720094544565865790710988808499415");
    CHECK_PRECISE(HMath::sin("0.7"), "0.64421768723769105367261435139872018306581384457369");
    CHECK_PRECISE(HMath::sin("0.8"), "0.71735609089952276162717461058138536619278523779142");
    CHECK_PRECISE(HMath::sin("0.9"), "0.78332690962748338846138231571354862314014792572031");
    CHECK_PRECISE(HMath::sin("1.0"), "0.84147098480789650665250232163029899962256306079837");
    CHECK_PRECISE(HMath::sin("2.0"), "0.90929742682568169539601986591174484270225497144789");
    CHECK_PRECISE(HMath::sin("3.0"), "0.14112000805986722210074480280811027984693326425227");
    CHECK_PRECISE(HMath::sin("4.0"), "-0.75680249530792825137263909451182909413591288733647");
    CHECK_PRECISE(HMath::sin("5.0"), "-0.95892427466313846889315440615599397335246154396460");
    CHECK_PRECISE(HMath::sin("1e22"), "-0.85220084976718880177270589375302936826176215041004");

    CHECK(HMath::cos("NaN"), "NaN");
    CHECK(HMath::cos(PI/2), "0");
    CHECK(HMath::cos(PI*3/2), "0");
    CHECK(HMath::cos(PI/2*(-1)*9), "0");
    CHECK(HMath::cos(0), "1");
    CHECK(HMath::cos(PI*6/3), "1");
    CHECK(HMath::cos(PI*9/3), "-1");
    CHECK(HMath::cos(PI/1), "-1");
    CHECK(HMath::cos(PI/3), "0.5");
    CHECK(HMath::cos(PI*2/3), "-0.5");
    CHECK(HMath::cos(PI*4/3), "-0.5");
    CHECK(HMath::cos(PI*5/3), "0.5");
    CHECK(HMath::cos(PI*7/3), "0.5");
    CHECK(HMath::cos(PI/4), "0.7071067811865475244");
    CHECK_PRECISE(HMath::cos("0.0"), "1.00000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::cos("0.1"), "0.99500416527802576609556198780387029483857622541508");
    CHECK_PRECISE(HMath::cos("0.2"), "0.98006657784124163112419651674816887739352436080657");
    CHECK_PRECISE(HMath::cos("0.3"), "0.95533648912560601964231022756804989824421408263204");
    CHECK_PRECISE(HMath::cos("0.4"), "0.92106099400288508279852673205180161402585956931985");
    CHECK_PRECISE(HMath::cos("0.5"), "0.87758256189037271611628158260382965199164519710974");
    CHECK_PRECISE(HMath::cos("0.6"), "0.82533561490967829724095249895537603887809103918847");
    CHECK_PRECISE(HMath::cos("0.7"), "0.76484218728448842625585999019186490926821055037370");
    CHECK_PRECISE(HMath::cos("0.8"), "0.69670670934716542092074998164232492610178601370806");
    CHECK_PRECISE(HMath::cos("0.9"), "0.62160996827066445648471615140713350872176136659124");
    CHECK_PRECISE(HMath::cos("1.0"), "0.54030230586813971740093660744297660373231042061792");
    CHECK_PRECISE(HMath::cos("2.0"), "-0.41614683654714238699756822950076218976600077107554");
    CHECK_PRECISE(HMath::cos("3.0"), "-0.98999249660044545727157279473126130239367909661559");
    CHECK_PRECISE(HMath::cos("4.0"), "-0.65364362086361191463916818309775038142413359664622");
    CHECK_PRECISE(HMath::cos("1e22"), "0.52321478539513894549759447338470949214091997243939");

    CHECK(HMath::tan("NaN"), "NaN");
    CHECK(HMath::tan(PI/2), "NaN");
    CHECK(HMath::tan(PI/2*3), "NaN");
    CHECK(HMath::tan(PI/2*5), "NaN");
    CHECK(HMath::tan(PI/2*(-3)), "NaN");
    CHECK(HMath::tan(PI/2*(-5)), "NaN");
    CHECK(HMath::tan(PI/1), "0");
    CHECK(HMath::tan(PI*(-3)), "0");
    CHECK(HMath::tan(PI*11), "0");
    CHECK(HMath::tan(PI/4), "1");
    CHECK(HMath::tan(PI/3), "1.73205080756887729353");
    CHECK_PRECISE(HMath::tan("0.0"), "0");
    CHECK_PRECISE(HMath::tan("0.1"), "0.10033467208545054505808004578111153681900480457644");
    CHECK_PRECISE(HMath::tan("0.2"), "0.20271003550867248332135827164753448262687566965163");
    CHECK_PRECISE(HMath::tan("0.3"), "0.30933624960962323303530367969829466725781590680046");
    CHECK_PRECISE(HMath::tan("0.4"), "0.42279321873816176198163542716529033394198977271569");
    CHECK_PRECISE(HMath::tan("0.5"), "0.54630248984379051325517946578028538329755172017979");
    CHECK_PRECISE(HMath::tan("0.6"), "0.68413680834169231707092541746333574524265408075678");
    CHECK_PRECISE(HMath::tan("0.7"), "0.84228838046307944812813500221293771718722125080420");
    CHECK_PRECISE(HMath::tan("0.8"), "1.02963855705036401274636117282036528416821960677231");
    CHECK_PRECISE(HMath::tan("0.9"), "1.26015821755033913713457548539574847783362583439629");
    CHECK_PRECISE(HMath::tan("1.0"), "1.55740772465490223050697480745836017308725077238152");
    CHECK_PRECISE(HMath::tan("2.0"), "-2.18503986326151899164330610231368254343201774622766");
    CHECK_PRECISE(HMath::tan("3.0"), "-0.14254654307427780529563541053391349322609228490180");
    CHECK_PRECISE(HMath::tan("4.0"), "1.15782128234957758313734241826732392311976276736714");

    CHECK(HMath::cot("NaN"), "NaN");
    CHECK(HMath::cot(0), "NaN");
    CHECK(HMath::cot(PI), "NaN");
    CHECK(HMath::cot(PI*2), "NaN");
    CHECK(HMath::cot(PI*3), "NaN");
    CHECK(HMath::cot(PI*(-1)), "NaN");
    CHECK(HMath::cot(PI*(-2)), "NaN");
    CHECK(HMath::cot(PI*(-3)), "NaN");
    CHECK(HMath::cot(PI/2), "0");
    CHECK(HMath::cot(PI/2*3), "0");
    CHECK(HMath::cot(PI/2*5), "0");
    CHECK(HMath::cot(PI/(-2)), "0");
    CHECK(HMath::cot(PI/(-2)*3), "0");
    CHECK(HMath::cot(PI/(-2)*5), "0");
    CHECK_PRECISE(HMath::cot("0.1"), "9.96664442325923785979411268927059390763024832915145");
    CHECK_PRECISE(HMath::cot("0.2"), "4.93315487558689365736801632174474118540562176228750");
    CHECK_PRECISE(HMath::cot("0.3"), "3.23272814376582751371392053451257979612306377207793");
    CHECK_PRECISE(HMath::cot("0.4"), "2.36522242003911058702332902504860335138937304631794");
    CHECK_PRECISE(HMath::cot("0.5"), "1.83048772171245191926801943896881662375810794801613");
    CHECK_PRECISE(HMath::cot("0.6"), "1.46169594707810214033930842740714256443262393263873");
    CHECK_PRECISE(HMath::cot("0.7"), "1.18724183212667935367236269369115744209994867903861");
    CHECK_PRECISE(HMath::cot("0.8"), "0.97121460065047441252084679894165650872369163680112");
    CHECK_PRECISE(HMath::cot("0.9"), "0.79355114784231712550449309982343541572162687887550");
    CHECK_PRECISE(HMath::cot("1.0"), "0.64209261593433070300641998659426562023027811391817");
    CHECK_PRECISE(HMath::cot("2.0"), "-0.45765755436028576375027741043204727642848632923167");
    CHECK_PRECISE(HMath::cot("3.0"), "-7.01525255143453346942855137952647657829310335209635");
    CHECK_PRECISE(HMath::cot("4.0"), "0.86369115445061661394651434594081763350176570849799");

    CHECK(HMath::sec("NaN"), "NaN");
    CHECK(HMath::sec(0), "1");
    CHECK(HMath::sec(PI), "-1");
    CHECK(HMath::sec(PI*2), "1");
    CHECK(HMath::sec(PI*3), "-1");
    CHECK(HMath::sec(PI*(-1)), "-1");
    CHECK(HMath::sec(PI*(-2)), "1");
    CHECK(HMath::sec(PI*(-3)), "-1");
    CHECK(HMath::sec(PI/2), "NaN");
    CHECK(HMath::sec(PI/2*3), "NaN");
    CHECK(HMath::sec(PI/2*5), "NaN");
    CHECK(HMath::sec(PI/(-2)), "NaN");
    CHECK(HMath::sec(PI/(-2)*3), "NaN");
    CHECK(HMath::sec(PI/(-2)*5), "NaN");
    CHECK_PRECISE(HMath::sec("0.1"), "1.00502091840045542846511410131163581939665289709269");
    CHECK_PRECISE(HMath::sec("0.2"), "1.02033884494119268979243277684919018946197757380999");
    CHECK_PRECISE(HMath::sec("0.3"), "1.04675160153808560093279084558703692841456893499328");
    CHECK_PRECISE(HMath::sec("0.4"), "1.08570442838323870311392995515876310121797526730283");
    CHECK_PRECISE(HMath::sec("0.5"), "1.13949392732454912231332776820494992842372524604900");
    CHECK_PRECISE(HMath::sec("0.6"), "1.21162831451231670461455512137241473057527998567989");
    CHECK_PRECISE(HMath::sec("0.7"), "1.30745925973359386987467283530531145422836345495873");
    CHECK_PRECISE(HMath::sec("0.8"), "1.43532419967223980049695240816284402319218304405383");
    CHECK_PRECISE(HMath::sec("0.9"), "1.60872581046604951302401286230639310432053967212693");
    CHECK_PRECISE(HMath::sec("1.0"), "1.85081571768092561791175324139865019347039665509401");
    CHECK_PRECISE(HMath::sec("2.0"), "-2.40299796172238098975460040142006622624512109315453");
    CHECK_PRECISE(HMath::sec("3.0"), "-1.01010866590799375130303648146319295518501902819060");
    CHECK_PRECISE(HMath::sec("4.0"), "-1.52988565646639757462951092293735504703880002436905");

    CHECK(HMath::csc("NaN"), "NaN");
    CHECK(HMath::csc(0), "NaN");
    CHECK(HMath::csc(PI), "NaN");
    CHECK(HMath::csc(PI*2), "NaN");
    CHECK(HMath::csc(PI*3), "NaN");
    CHECK(HMath::csc(PI*(-1)), "NaN");
    CHECK(HMath::csc(PI*(-2)), "NaN");
    CHECK(HMath::csc(PI*(-3)), "NaN");
    CHECK(HMath::csc(PI/2), "1");
    CHECK(HMath::csc(PI/2*3), "-1");
    CHECK(HMath::csc(PI/2*5), "1");
    CHECK(HMath::csc(PI/(-2)), "-1");
    CHECK(HMath::csc(PI/(-2)*3), "1");
    CHECK(HMath::csc(PI/(-2)*5), "-1");
    CHECK_PRECISE(HMath::csc("0.1"), "10.01668613163477664870635254208068373689462246452006");
    CHECK_PRECISE(HMath::csc("0.2"), "5.03348954767234420242609636752585272222462656686394");
    CHECK_PRECISE(HMath::csc("0.3"), "3.38386336182412258496047655147742034395467222595556");
    CHECK_PRECISE(HMath::csc("0.4"), "2.56793245554778307034468729669613783401624871596957");
    CHECK_PRECISE(HMath::csc("0.5"), "2.08582964293348818577250167545929030196230958681696");
    CHECK_PRECISE(HMath::csc("0.6"), "1.77103219668772537337461210710543723169043983943920");
    CHECK_PRECISE(HMath::csc("0.7"), "1.55227032695710391198997364095492783063640855362864");
    CHECK_PRECISE(HMath::csc("0.8"), "1.39400781938863617450248222610694684266568140951681");
    CHECK_PRECISE(HMath::csc("0.9"), "1.27660621345889549601564565223201364314354454128779");
    CHECK_PRECISE(HMath::csc("1.0"), "1.18839510577812121626159945237455100352782983409796");
    CHECK_PRECISE(HMath::csc("2.0"), "1.09975017029461646675669739702631289665876444314985");
    CHECK_PRECISE(HMath::csc("3.0"), "7.08616739573718591821753227246127986736644022513951");
    CHECK_PRECISE(HMath::csc("4.0"), "-1.32134870881090237769679175637286490993025203772967");

    CHECK(HMath::arctan("NaN"), "NaN");
    CHECK(HMath::arctan("0.10033467208545054505808004578111153681900480457644"), "0.1");
    CHECK(HMath::arctan("0.20271003550867248332135827164753448262687566965163"), "0.2");
    CHECK(HMath::arctan("0.30933624960962323303530367969829466725781590680046"), "0.3");
    CHECK(HMath::arctan("0.42279321873816176198163542716529033394198977271569"), "0.4");
    CHECK(HMath::arctan("0.54630248984379051325517946578028538329755172017979"), "0.5");
    CHECK(HMath::arctan("0.68413680834169231707092541746333574524265408075678"), "0.6");
    CHECK(HMath::arctan("0.84228838046307944812813500221293771718722125080420"), "0.7");
    CHECK(HMath::arctan("1.02963855705036401274636117282036528416821960677231"), "0.8");
    CHECK(HMath::arctan("1.26015821755033913713457548539574847783362583439629"), "0.9");
    CHECK(HMath::arctan("1.55740772465490223050697480745836017308725077238152"), "1");
    CHECK_PRECISE(HMath::arctan("0.0"), "0");
    CHECK_PRECISE(HMath::arctan("0.1"), "0.09966865249116202737844611987802059024327832250431");
    CHECK_PRECISE(HMath::arctan("0.2"), "0.19739555984988075837004976519479029344758510378785");
    CHECK_PRECISE(HMath::arctan("0.3"), "0.29145679447786709199560462143289119350316759901207");
    CHECK_PRECISE(HMath::arctan("0.4"), "0.38050637711236488630358791681043310449740571365810");
    CHECK_PRECISE(HMath::arctan("0.5"), "0.46364760900080611621425623146121440202853705428612");
    CHECK_PRECISE(HMath::arctan("0.6"), "0.54041950027058415544357836460859991013514825146259");
    CHECK_PRECISE(HMath::arctan("1.0"), "0.78539816339744830961566084581987572104929234984378");
    CHECK_PRECISE(HMath::arctan("-0.1"), "-0.09966865249116202737844611987802059024327832250431");
    CHECK_PRECISE(HMath::arctan("-0.2"), "-0.19739555984988075837004976519479029344758510378785");
    CHECK_PRECISE(HMath::arctan("-0.3"), "-0.29145679447786709199560462143289119350316759901207");
    CHECK_PRECISE(HMath::arctan("-0.4"), "-0.38050637711236488630358791681043310449740571365810");
    CHECK_PRECISE(HMath::arctan("-0.5"), "-0.46364760900080611621425623146121440202853705428612");
    CHECK_PRECISE(HMath::arctan("-0.6"), "-0.54041950027058415544357836460859991013514825146259");
    CHECK_PRECISE(HMath::arctan("-1.0"), "-0.78539816339744830961566084581987572104929234984378");

    CHECK(HMath::arctan2(0, 0), "NaN");
    CHECK(HMath::arctan2(0, 1), "1.57079632679489661923");
    CHECK(HMath::arctan2(0, -1), "-1.57079632679489661923");
    CHECK(HMath::arctan2(1, 0), "0");
    CHECK(HMath::arctan2(-1, 0), "3.14159265358979323846");
    CHECK(HMath::arctan2(1, 1), "0.78539816339744830962");
    CHECK(HMath::arctan2(1, -1), "-0.78539816339744830962");
    CHECK(HMath::arctan2(-1, 1), "2.35619449019234492885");
    CHECK(HMath::arctan2(-1, -1), "-2.35619449019234492885");

    CHECK(HMath::arcsin("NaN"), "NaN");
    CHECK(HMath::arcsin("-1"), "-1.57079632679489661923");
    CHECK(HMath::arcsin("0"), "0");
    CHECK(HMath::arcsin("1"), "1.57079632679489661923");
    CHECK(HMath::arcsin("0.09983341664682815230681419841062202698991538801798"), "0.1");
    CHECK(HMath::arcsin("0.19866933079506121545941262711838975037020672954021"), "0.2");
    CHECK(HMath::arcsin("0.29552020666133957510532074568502737367783211174262"), "0.3");
    CHECK(HMath::arcsin("0.38941834230865049166631175679570526459306018344396"), "0.4");
    CHECK(HMath::arcsin("0.47942553860420300027328793521557138808180336794060"), "0.5");
    CHECK(HMath::arcsin("0.56464247339503535720094544565865790710988808499415"), "0.6");
    CHECK(HMath::arcsin("0.64421768723769105367261435139872018306581384457369"), "0.7");
    CHECK(HMath::arcsin("0.71735609089952276162717461058138536619278523779142"), "0.8");
    CHECK_PRECISE(HMath::arcsin("0.0"), "0");
    CHECK_PRECISE(HMath::arcsin("0.1"), "0.10016742116155979634552317945269331856867597222963");
    CHECK_PRECISE(HMath::arcsin("0.2"), "0.20135792079033079145512555221762341024003808140223");
    CHECK_PRECISE(HMath::arcsin("0.3"), "0.30469265401539750797200296122752916695456003170678");
    CHECK_PRECISE(HMath::arcsin("0.4"), "0.41151684606748801938473789761733560485570113512703");

    CHECK(HMath::arccos("NaN"), "NaN");
    CHECK(HMath::arccos("-1"), "3.14159265358979323846");
    CHECK(HMath::arccos("0"), "1.57079632679489661923");
    CHECK(HMath::arccos("1"), "0");
    CHECK_PRECISE(HMath::arccos("0.1"), "1.47062890563333682288579851218705812352990872745792");
    CHECK_PRECISE(HMath::arccos("0.2"), "1.36943840600456582777619613942212803185854661828532");
    CHECK_PRECISE(HMath::arccos("0.3"), "1.26610367277949911125931873041222227514402466798078");
    CHECK_PRECISE(HMath::arccos("0.4"), "1.15927948072740859984658379402241583724288356456053");

    CHECK(HMath::sinh("NaN"), "NaN");
    CHECK_PRECISE(HMath::sinh("0.1"), "0.10016675001984402582372938352190502351492091687856");
    CHECK_PRECISE(HMath::sinh("0.2"), "0.20133600254109398762556824301031737297449484262574");
    CHECK_PRECISE(HMath::sinh("0.3"), "0.30452029344714261895843526700509522909802423268018");
    CHECK_PRECISE(HMath::sinh("0.4"), "0.41075232580281550854021001384469810435315092436331");
    CHECK_PRECISE(HMath::sinh("0.5"), "0.52109530549374736162242562641149155910592898261148");
    CHECK_PRECISE(HMath::sinh("0.6"), "0.63665358214824127112345437546514831902496342592790");
    CHECK_PRECISE(HMath::sinh("0.7"), "0.75858370183953350345987464759276815415493761421703");
    CHECK_PRECISE(HMath::sinh("0.8"), "0.88810598218762300657471757318975698055970959688815");
    CHECK_PRECISE(HMath::sinh("0.9"), "1.02651672570817527595833616197842235379403446513485");
    CHECK_PRECISE(HMath::sinh("1.0"), "1.17520119364380145688238185059560081515571798133410");

    CHECK(HMath::cosh("NaN"), "NaN");
    CHECK_PRECISE(HMath::cosh("0.1"), "1.00500416805580359898797844296834164470962627785896");
    CHECK_PRECISE(HMath::cosh("0.2"), "1.02006675561907584629550375162935679733308609889476");
    CHECK_PRECISE(HMath::cosh("0.3"), "1.04533851412886048502530904632291210128027546467919");
    CHECK_PRECISE(HMath::cosh("0.4"), "1.08107237183845480928464293899252417629013184957412");
    CHECK_PRECISE(HMath::cosh("0.5"), "1.12762596520638078522622516140267201254784711809867");
    CHECK_PRECISE(HMath::cosh("0.6"), "1.18546521824226770375191329269771619435727538261853");
    CHECK_PRECISE(HMath::cosh("0.7"), "1.25516900563094301816467474099029711586260477992884");
    CHECK_PRECISE(HMath::cosh("0.8"), "1.33743494630484459800481995820531977649392453816033");
    CHECK_PRECISE(HMath::cosh("0.9"), "1.43308638544877438784179040162404834162773784130523");
    CHECK_PRECISE(HMath::cosh("1.0"), "1.54308063481524377847790562075706168260152911236586");

    CHECK(HMath::tanh("NaN"), "NaN");
    CHECK_PRECISE(HMath::tanh("0.1"), "0.09966799462495581711830508367835218353896209577673");
    CHECK_PRECISE(HMath::tanh("0.2"), "0.19737532022490400073815731881101566838937268384235");
    CHECK_PRECISE(HMath::tanh("0.3"), "0.29131261245159090581822127282376592815359680491761");
    CHECK_PRECISE(HMath::tanh("0.4"), "0.37994896225522488526774812389687331051318437437140");
    CHECK_PRECISE(HMath::tanh("0.5"), "0.46211715726000975850231848364367254873028928033011");
    CHECK_PRECISE(HMath::tanh("0.6"), "0.53704956699803528586182530492689670598284198771923");
    CHECK_PRECISE(HMath::tanh("0.7"), "0.60436777711716349630868718310382647501556664741686");
    CHECK_PRECISE(HMath::tanh("0.8"), "0.66403677026784896368484465640024285007465529270892");
    CHECK_PRECISE(HMath::tanh("0.9"), "0.71629787019902442081144378305809486317486516460076");
    CHECK_PRECISE(HMath::tanh("1.0"), "0.76159415595576488811945828260479359041276859725794");

    CHECK(HMath::arcosh("NaN"), "NaN");
    CHECK_PRECISE(HMath::arcosh("1.00500416805580359898797844296834164470962627785896"), "0.10000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.02006675561907584629550375162935679733308609889476"), "0.20000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.04533851412886048502530904632291210128027546467919"), "0.30000000000000000000000000000000000000000000000001");
    CHECK_PRECISE(HMath::arcosh("1.08107237183845480928464293899252417629013184957412"), "0.40000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.12762596520638078522622516140267201254784711809867"), "0.50000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.18546521824226770375191329269771619435727538261853"), "0.60000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.25516900563094301816467474099029711586260477992884"), "0.70000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.33743494630484459800481995820531977649392453816033"), "0.79999999999999999999999999999999999999999999999999");
    CHECK_PRECISE(HMath::arcosh("1.43308638544877438784179040162404834162773784130523"), "0.90000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::arcosh("1.54308063481524377847790562075706168260152911236586"), "1.00000000000000000000000000000000000000000000000000");

    CHECK(HMath::artanh("NaN"), "NaN");
    CHECK_PRECISE(HMath::artanh("0.09966799462495581711830508367835218353896209577673"), "0.10000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.19737532022490400073815731881101566838937268384235"), "0.20000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.29131261245159090581822127282376592815359680491761"), "0.30000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.37994896225522488526774812389687331051318437437140"), "0.40000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.46211715726000975850231848364367254873028928033011"), "0.50000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.53704956699803528586182530492689670598284198771923"), "0.60000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.60436777711716349630868718310382647501556664741686"), "0.70000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.66403677026784896368484465640024285007465529270892"), "0.80000000000000000000000000000000000000000000000001");
    CHECK_PRECISE(HMath::artanh("0.71629787019902442081144378305809486317486516460076"), "0.90000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(HMath::artanh("0.76159415595576488811945828260479359041276859725794"), "1.00000000000000000000000000000000000000000000000001");

    CHECK(HMath::decodeIeee754("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::decodeIeee754("1", "-1", "1"), "NaN");
    CHECK(HMath::decodeIeee754("1", "1", "0"), "NaN");
    CHECK(HMath::decodeIeee754("1", "1.5", "1"), "NaN");
    CHECK(HMath::decodeIeee754("0", "5", "10"), "0");
    CHECK(HMath::decodeIeee754("0x7ff00000", "8", "23"), "NaN");
    CHECK(HMath::decodeIeee754("0xffc0feed", "8", "23"), "NaN");
    CHECK(HMath::decodeIeee754("0x7fffffff", "8", "23"), "NaN");
    CHECK(HMath::decodeIeee754("0x8000", "5", "10"), "0");
    CHECK_PRECISE(HMath::decodeIeee754("0x00800000", "8", "23"), "0.00000000000000000000000000000000000001175494350822");
    CHECK_PRECISE(HMath::decodeIeee754("0x006f6eed", "8", "23"), "0.00000000000000000000000000000000000001023353274603");
    CHECK(HMath::decodeIeee754("0x41200000", "8", "23"), "10");
    CHECK(HMath::decodeIeee754("0xc1200000", "8", "23"), "-10");
    CHECK(HMath::decodeIeee754("0x3fc00000", "8", "23"), "1.5");
    CHECK_PRECISE(HMath::decodeIeee754("0x3dcccccd", "8", "23"), "0.10000000149011611938476562500000000000000000000000");
    CHECK(HMath::decodeIeee754("0x7f7fffff", "8", "23"), "340282346638528859811704183484516925440");
    CHECK(HMath::decodeIeee754("0x418100b9", "8", "23"), "16.1253528594970703125");
    CHECK(HMath::decodeIeee754("0x4024000000000000", "11", "52"), "10");
    CHECK(HMath::decodeIeee754("0x01", "4", "3", "-2"), "1");
    CHECK(HMath::decodeIeee754("0x07", "4", "3", "-2"), "7");
    CHECK(HMath::decodeIeee754("0x08", "4", "3", "-2"), "8");
    CHECK(HMath::decodeIeee754("0xf1", "4", "3", "-2"), "-73728");
    CHECK(HMath::decodeIeee754("0x77", "4", "3", "-2"), "122880");
    CHECK(HMath::decodeIeee754("0x5", "2", "1"), "3");
    CHECK_PRECISE(HMath::decodeIeee754("0x3ffd5555555555555555555555555555", "15", "112"), "0.33333333333333333333333333333333331728391713010637");

    CHECK(HMath::encodeIeee754("NaN", "NaN", "NaN"), "NaN");
    CHECK(HMath::encodeIeee754("1", "NaN", "NaN"), "NaN");
    CHECK(HMath::encodeIeee754("1", "-1", "1"), "NaN");
    CHECK(HMath::encodeIeee754("1", "1", "0"), "NaN");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("NaN", "5", "10"), "0x7FFF");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("NaN", "11", "52"), "0x7FFFFFFFFFFFFFFF");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("0", "5", "10"), "0");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("1.17549435E-38", "8", "23"), "0x800000");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("10", "8", "23"), "0x41200000");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("-10", "8", "23"), "0xC1200000");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("1.5", "8", "23"), "0x3FC00000");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("0.999755859375", "5", "10"), "0x3C00");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("340282346638528859811704183484516925440","8", "23"), "0x7F7FFFFF");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("9999999999999999999999999999999999", "5", "10"), "0x7C00");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("-0.1", "8", "23"), "0xBDCCCCCD");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("-0.1", "11", "52"), "0xBFB999999999999A");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("16.1253528594970703125", "8", "23"), "0x418100B9");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("1", "4", "3", "-2"), "0x1");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("7", "4", "3", "-2"), "0x7");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("8", "4", "3", "-2"), "0x8");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("-73728", "4", "3", "-2"), "0xF1");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("122880", "4", "3", "-2"), "0x77");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("3", "2", "1"), "0x5");
    CHECK_FORMAT(Format::Fixed() + Format::Hexadecimal(), HMath::encodeIeee754("1.5", "2", "1"), "0x3");
}

void test_erfi()
{
    // The Taylor series for small arguments.
    CHECK(HMath::erfi(0), "0");
    CHECK_PRECISE(HMath::erfi(HNumber("0.25")), "0.28808361979497198403470006572693591693065894169653");
    CHECK_PRECISE(HMath::erfi(1), "1.65042575879754287602533772956136244389567987487402");
    CHECK_PRECISE(HMath::erfi(2), "18.56480241457555259870429191324101719885800172608341");
    CHECK_PRECISE(HMath::erfi(-3), "-1629.99462260156565106164795207627416277888991091525999");
    CHECK_PRECISE(HMath::erfi(10) / HNumber("1524307422708669699360546614726544062463812.0746988573105572"),
                  "1.00000000000000000000000000000000000000000000000000");
    // The asymptotic series for large arguments.
    for (const auto& [x, value] : {std::pair<int, const char*>{16, "5.34004432460843677436831595079058976268676699297783e109"},
                                   {20, "1.47479753962878620244773315313183512459925928330448e172"},
                                   {30, "1.37904720563539832014395149301193459210279430381176e389"}}) {
        CHECK_PRECISE(HMath::erfi(x) / HNumber(value), "1.00000000000000000000000000000000000000000000000000");
        CHECK_PRECISE(HMath::erfi(-x) / HNumber(value), "-1.00000000000000000000000000000000000000000000000000");
    }
    const HNumber tiny("1e-500000000");
    CHECK_PRECISE(HMath::erfi(tiny) / tiny, "1.12837916709551257389615890312154517168810125865800");
    CHECK_PRECISE(HMath::erfi(500) / HNumber("1e108570"),
                  "4.70903307548126612603990049777666523620741333799470");
    CHECK(HMath::erfi(HNumber("1e10")), "NaN");
}

void test_negative_hyperbolic_and_large_erf()
{
    // sinh and cosh for x <= -195 used to need a reciprocal with more than
    // MAXDIGITS digits and gave NaN. They follow from their symmetry now.
    for (const char* x : {"195", "500", "1000", "100000"}) {
        const HNumber positive(x);
        const HNumber negative = -positive;
        CHECK_PRECISE(HMath::sinh(negative) / HMath::sinh(positive), "-1.00000000000000000000000000000000000000000000000000");
        CHECK_PRECISE(HMath::cosh(negative) / HMath::cosh(positive), "1.00000000000000000000000000000000000000000000000000");
    }
    CHECK_PRECISE(HMath::sinh(HNumber(-500)) / HNumber("1e216"),
                  "-7.01796108926418705369885166420456041090301057782773");
    CHECK(HMath::sinh(HNumber("-1e10")), "NaN");
    CHECK(HMath::cosh(HNumber("-1e10")), "NaN");

    // erf(x) is 1 once erfc(x) is below the number range, from about
    // x = 35150 on. The underflow of erfc must not reach erf.
    for (const char* x : {"35200", "40000", "1e6", "9e6", "1.1e7", "1e50"}) {
        const HNumber value(x);
        CHECK(HMath::erf(value), "1");
        CHECK(HMath::erf(-value), "-1");
        CHECK(HMath::erfc(-value), "2");
    }
    CHECK(HMath::erfc(HNumber(35200)), "NaN");
    CHECK_PRECISE(HMath::erfc(HNumber(35000)) / HNumber("1e-532010746"),
                  "7.51404047769866896041740961241465534827660179349020");
}

void test_scoped_working_precision()
{
    const HNumber large("1e40");
    const HNumber moderate("1e20");
    CHECK((large + HNumber(7)) - large, "7");
    {
        const HMath::ScopedWorkingPrecision plotPrecision(32);
        CHECK((large + HNumber(7)) - large, "0");
        CHECK((moderate + HNumber(7)) - moderate, "7");
        {
            const HMath::ScopedWorkingPrecision higherPrecision(60);
            CHECK((large + HNumber(7)) - large, "7");
        }
        CHECK((large + HNumber(7)) - large, "0");
    }
    CHECK((large + HNumber(7)) - large, "7");
}

// Compares with a reference value of 80 digits, read with all its digits.
// Subtraction treats a difference below the last 8 working digits as zero,
// so the comparison uses more digits than the result has.
static void check_close(const char* file, int line, const char* msg, const HNumber& n, const char* expected,
                        const char* tolerance)
{
    ++hmath_total_tests;
    const HMath::ScopedExtraPrecision extra(16);
    const HNumber target = HMath::parseAllDigits(QString::fromLatin1(expected));
    const bool close = !n.isNan() && HMath::abs(n - target) <= HMath::abs(target) * HNumber(tolerance);
    const string result = close ? string(expected)
                                : HMath::format(n, Format::Scientific() + Format::Precision(78)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, hmath_failed_tests, hmath_new_failed_tests);
}
#define CHECK_CLOSE(x,y) check_close(__FILE__,__LINE__,#x,x,y,"1e-78")

static void check_error(const char* file, int line, const char* msg, const HNumber& n, Error expected)
{
    ++hmath_total_tests;
    const string result = n.isNan() ? std::to_string(int(n.error())) : HMath::format(n).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, std::to_string(int(expected)).c_str(),
                           hmath_failed_tests, hmath_new_failed_tests);
}
#define CHECK_ERROR(x,y) check_error(__FILE__,__LINE__,#x,x,y)

static void check_text(const char* file, int line, const char* msg, const QString& text, const char* expected)
{
    ++hmath_total_tests;
    DisplayErrorOnMismatch(file, line, msg, text.toStdString(), expected, hmath_failed_tests, hmath_new_failed_tests);
}
#define CHECK_TEXT(x,y) check_text(__FILE__,__LINE__,#x,x,y)

void test_zeta_eta()
{
    const Format decimals20 = Format::Fixed() + Format::Precision(20);
    // Spot values to 20 decimals.
    CHECK_FORMAT(decimals20, HMath::zeta(HNumber("0.5")), "-1.46035450880958681289");
    CHECK_FORMAT(decimals20, HMath::zeta(HNumber("1.5")), "2.61237534868548834335");
    CHECK_FORMAT(decimals20, HMath::zeta(3), "1.20205690315959428540");
    CHECK_FORMAT(decimals20, HMath::zeta(5), "1.03692775514336992633");
    CHECK_FORMAT(decimals20, HMath::eta(HNumber("0.5")), "0.60489864342163037025");
    CHECK_FORMAT(decimals20, HMath::eta(1), "0.69314718055994530942");
    CHECK_FORMAT(decimals20, HMath::eta(3), "0.90154267736969571405");

    // Full working precision, against an independent implementation.
    CHECK_CLOSE(HMath::zeta(HNumber("0.5")),
                "-1.4603545088095868128894991525152980124672293310125814905428860878255305294745006e0");
    CHECK_CLOSE(HMath::zeta(3), "1.2020569031595942853997381615114499907649862923404988817922715553418382057863131e0");
    CHECK_CLOSE(HMath::zeta(HNumber("-0.5")),
                "-2.0788622497735456601730672539704930222626853128767253761011355710614729193229234e-1");
    CHECK_CLOSE(HMath::zeta(HNumber("-10.5")),
                "1.1146122473942814136138675470066976084788253314507095002001545635773506042732343e-2");
    CHECK_CLOSE(HMath::eta(HNumber("0.25")),
                "5.5448738591407312154935249419289585702204144348270005418145079186105993143141186e-1");
    CHECK_CLOSE(HMath::eta(HNumber("-1.5")),
                "1.1868087071984021204359855724919298785601240163177826358459121860942516630092644e-1");

    // Closed forms at integers.
    CHECK(HMath::zeta(0), "-0.5");
    CHECK(HMath::eta(0), "0.5");
    CHECK_CLOSE(HMath::zeta(2), "1.6449340668482264364724151666460251892189499012067984377355582293700074704032009e0");
    CHECK_CLOSE(HMath::zeta(4), "1.0823232337111381915160036965411679027747509519187269076829762154441206161869688e0");
    CHECK_CLOSE(HMath::eta(1), "6.9314718055994530941723212145817656807550013436025525412068000949339362196969472e-1");
    CHECK_CLOSE(HMath::eta(2), "8.2246703342411321823620758332301259460947495060339921886777911468500373520160044e-1");
    CHECK_CLOSE(HMath::zeta(-11), "2.1092796092796092796092796092796092796092796092796092796092796092796092796092796e-2");
    CHECK_CLOSE(HMath::eta(-11), "-8.6375e1");
    CHECK(HMath::zeta(-1), "-0.08333333333333333333");
    CHECK(HMath::zeta(-3), "0.00833333333333333333");
    CHECK(HMath::eta(-1), "0.25");
    CHECK(HMath::eta(-3), "-0.125");
    // The trivial zeros are exact, whatever their size.
    for (const char* s : {"-2", "-4", "-1000", "-1e100"}) {
        CHECK(HMath::zeta(HNumber(s)), "0");
        CHECK(HMath::eta(HNumber(s)), "0");
    }
    // Beyond the table of Bernoulli numbers, the integers are evaluated.
    CHECK_CLOSE(HMath::zeta(-141), "-1.7290907606676748316748920707104711549065982422524228493186477696487730119227281e130");
    CHECK_CLOSE(HMath::zeta(141), "1.0000000000000000000000000000000000000000003587324068671531701564748265211714595e0");
    CHECK_CLOSE(HMath::zeta(-139), "3.4580429141577771791992283364259580543664678530231871703654183041430451076086804e127");
    CHECK_CLOSE(HMath::eta(140), "9.9999999999999999999999999999999999999999928253518626569365968705061295242173058e-1");

    // The pole of zeta at 1, and the values close to it on both sides.
    CHECK_ERROR(HMath::zeta(1), ZeroDivide);
    CHECK_CLOSE(HMath::zeta(HNumber("1.0000000001")),
                "1.0000000000577215664908814445154831310752496364731490108388252082698955163558836e10");
    CHECK_CLOSE(HMath::zeta(HNumber("0.9999999999")),
                "-9.9999999994227843351057487239419040342196202258320167209906731314868442062826927e9");
    CHECK_CLOSE(HMath::eta(HNumber("1.0000000001")),
                "6.9314718057593219979114835567107843110396624491513442322736684120762391777741183e-1");
    CHECK_CLOSE(HMath::eta(HNumber("0.999")),
                "6.9298727896833835736749527802217882588272264217809413804845380213260216576358318e-1");
    // 1 + 1e-80 is the closest number above 1, where only the pole term counts.
    CHECK_FORMAT(Format::Scientific() + Format::Precision(20), HMath::zeta(HNumber("1") + HNumber("1e-80")),
                 "1.00000000000000000000e80");

    // Near the trivial zeros, the sine of the reflection keeps its digits.
    CHECK_CLOSE(HMath::zeta(HNumber("-2.0000001")),
                "3.0448453770217600096387949219858953786623464375136579286218484015870680796877464e-9");
    CHECK_CLOSE(HMath::zeta(HNumber("-1.9999999")),
                "-3.0448460346569218838915709831810678404219593440241488243899445958238097513312005e-9");
    CHECK_CLOSE(HMath::zeta(HNumber("-3.999999")),
                "7.9838143189747513355245652786632826812811080612344836894895792511998932390001756e-9");
    CHECK_CLOSE(HMath::eta(HNumber("-2.0000001")),
                "-2.1313919327573169242571757531216515847116327302164921067514960414027664127698992e-8");
    // Close to 0, Euler–Maclaurin summation keeps the digits of a tiny s.
    CHECK_CLOSE(HMath::zeta(HNumber("1e-20")),
                "-5.0000000000000000000918938533204672741790361518685160564117548052290880919248944e-1");
    CHECK_CLOSE(HMath::zeta(HNumber("-1e-20")),
                "-4.9999999999999999999081061466795327258229702045873925284394552947976418685133048e-1");

    // Large arguments.
    CHECK_CLOSE(HMath::zeta(HNumber("100.5")),
                "1.0000000000000000000000000000005578088954947358013735219234892857193008770473631e0");
    CHECK_CLOSE(HMath::zeta(HNumber("-100.5")),
                "-1.2790431911215158384277662111761928974398990921987022147447451203899453114264024e78");
    CHECK_CLOSE(HMath::eta(HNumber("-50.5")),
                "-7.6399775849726618995232149267895593421469870472427564092087250511549658644444027e39");
    CHECK(HMath::zeta(HNumber("1e9")), "1");
    CHECK(HMath::eta(HNumber("1e9")), "1");
    CHECK(HMath::zeta(HNumber("1e300")), "1");
    CHECK_ERROR(HMath::zeta(HNumber("-1e9") - HNumber("0.5")), Overflow);
    CHECK_ERROR(HMath::eta(HNumber("-1e9") - HNumber("0.5")), Overflow);

    // A NaN argument keeps its error.
    CHECK_ERROR(HMath::zeta(HMath::nan(OutOfDomain)), OutOfDomain);
    CHECK_ERROR(HMath::eta(HMath::nan()), NoOperand);

    // The results agree at every working precision.
    for (const int digits : {20, 32, 50}) {
        const HMath::ScopedWorkingPrecision precision(digits);
        const Format format = Format::Scientific() + Format::Precision(digits - 1);
        const HNumber zeta = HMath::zeta(HNumber("2.5"));
        const HNumber eta = HMath::eta(HNumber("-0.5"));
        const HMath::ScopedWorkingPrecision full(81);
        ++hmath_total_tests;
        const string expectedZeta = HMath::format(HMath::zeta(HNumber("2.5")), format).toStdString();
        const string expectedEta = HMath::format(HMath::eta(HNumber("-0.5")), format).toStdString();
        DisplayErrorOnMismatch(__FILE__, __LINE__, "zeta(2.5) at a lower precision",
                               HMath::format(zeta, format).toStdString(), expectedZeta.c_str(),
                               hmath_failed_tests, hmath_new_failed_tests);
        DisplayErrorOnMismatch(__FILE__, __LINE__, "eta(-0.5) at a lower precision",
                               HMath::format(eta, format).toStdString(), expectedEta.c_str(),
                               hmath_failed_tests, hmath_new_failed_tests);
    }
}

void test_bernoulli_numbers()
{
    QString numerator;
    QString denominator;
    const auto fraction = [&](int n) -> QString {
        if (!Zeta::bernoulli(n, &numerator, &denominator))
            return QStringLiteral("none");
        return numerator + QLatin1Char('/') + denominator;
    };
    CHECK_TEXT(fraction(0), "1/1");
    CHECK_TEXT(fraction(1), "-1/2");
    CHECK_TEXT(fraction(2), "1/6");
    CHECK_TEXT(fraction(3), "0/1");
    CHECK_TEXT(fraction(4), "-1/30");
    CHECK_TEXT(fraction(12), "-691/2730");
    CHECK_TEXT(fraction(20), "-174611/330");
    CHECK_TEXT(fraction(60), "-1215233140483755572040304994079820246041491/56786730");
    CHECK_TEXT(fraction(139), "0/1");
    CHECK_TEXT(fraction(140), "-3289490986435898803930699548851884006880537476931130981307"
                              "467085162504802973618096693859598125274741604181467826651144393874696601946049/679470");
    CHECK_TEXT(fraction(141), "none");
    CHECK_TEXT(fraction(-1), "none");

    // The table of floatnum has the same numbers, exact up to B(60) and with
    // about 66 digits after that.
    for (int k = 1; k <= MAXBERNOULLIIDX && 2 * k <= Zeta::maxBernoulliIndex(); ++k) {
        char numeratorDigits[MAXDIGITS + 48];
        char denominatorDigits[MAXDIGITS + 48];
        float_getscientific(numeratorDigits, sizeof numeratorDigits, &cBernoulliNum[k - 1]);
        float_getscientific(denominatorDigits, sizeof denominatorDigits, &cBernoulliDen[k - 1]);
        const HNumber floatnum = HNumber(numeratorDigits) / HNumber(denominatorDigits);
        Zeta::bernoulli(2 * k, &numerator, &denominator);
        const HNumber exact = HMath::fromIntegerRatio(qPrintable(numerator), qPrintable(denominator));
        ++hmath_total_tests;
        const bool close = HMath::abs(exact - floatnum) <= HMath::abs(exact) * HNumber("1e-60");
        DisplayErrorOnMismatch(__FILE__, __LINE__, qPrintable(QStringLiteral("B(%1)").arg(2 * k)),
                               close ? "same" : qPrintable(fraction(2 * k)), "same",
                               hmath_failed_tests, hmath_new_failed_tests);
    }
}

void test_zeta_eta_closed_forms()
{
    const auto expression = [](const std::optional<Zeta::ExactValue>& value) {
        return value ? value->expression : QStringLiteral("none");
    };
    CHECK_TEXT(expression(Zeta::exactZeta(0)), "-1/2");
    CHECK_TEXT(expression(Zeta::exactZeta(1)), "none");
    CHECK_TEXT(expression(Zeta::exactZeta(2)), "π^2/6");
    CHECK_TEXT(expression(Zeta::exactZeta(4)), "π^4/90");
    CHECK_TEXT(expression(Zeta::exactZeta(6)), "π^6/945");
    CHECK_TEXT(expression(Zeta::exactZeta(8)), "π^8/9450");
    CHECK_TEXT(expression(Zeta::exactZeta(12)), "691*π^12/638512875");
    CHECK_TEXT(expression(Zeta::exactZeta(3)), "none");
    CHECK_TEXT(expression(Zeta::exactZeta(HNumber("2.5"))), "none");
    CHECK_TEXT(expression(Zeta::exactZeta(-1)), "-1/12");
    CHECK_TEXT(expression(Zeta::exactZeta(-2)), "");
    CHECK_TEXT(expression(Zeta::exactZeta(-3)), "1/120");
    CHECK_TEXT(expression(Zeta::exactZeta(-4)), "");
    CHECK_TEXT(expression(Zeta::exactZeta(-11)), "691/32760");
    CHECK_TEXT(expression(Zeta::exactZeta(-13)), "-1/12");
    // Fractions with more digits than a result keep only their value.
    CHECK_TEXT(expression(Zeta::exactZeta(-97)), "-1385882870875622359674512602987828685864126443438867092021917576530468307311/12");
    CHECK_TEXT(expression(Zeta::exactZeta(-99)), "");
    CHECK_TEXT(expression(Zeta::exactZeta(66)), "");
    CHECK_TEXT(expression(Zeta::exactZeta(-141)), "none");

    CHECK_TEXT(expression(Zeta::exactEta(0)), "1/2");
    CHECK_TEXT(expression(Zeta::exactEta(1)), "ln(2)");
    CHECK_TEXT(expression(Zeta::exactEta(2)), "π^2/12");
    CHECK_TEXT(expression(Zeta::exactEta(4)), "7*π^4/720");
    CHECK_TEXT(expression(Zeta::exactEta(6)), "31*π^6/30240");
    CHECK_TEXT(expression(Zeta::exactEta(3)), "none");
    CHECK_TEXT(expression(Zeta::exactEta(-1)), "1/4");
    CHECK_TEXT(expression(Zeta::exactEta(-2)), "");
    CHECK_TEXT(expression(Zeta::exactEta(-3)), "-1/8");
    CHECK_TEXT(expression(Zeta::exactEta(-4)), "");
    CHECK_TEXT(expression(Zeta::exactEta(-7)), "-17/16");
    CHECK_TEXT(expression(Zeta::exactEta(-11)), "-691/8");

    // The values follow the formulas with Bernoulli numbers.
    CHECK_CLOSE(Zeta::exactZeta(12)->value,
                "1.0002460865533080482986379980477396709604160884580034045330409521332520196819409e0");
    CHECK_CLOSE(Zeta::exactZeta(64)->value,
                "1.0000000000000000000542101086245664541091870040438863371506342238942403905838900e0");
    CHECK_CLOSE(Zeta::exactZeta(-97)->value,
                "-1.1549023923963519663954271691565239048867720361990559100182646471087235894258333e74");
    CHECK_CLOSE(Zeta::exactEta(12)->value,
                "9.9975768514385819085317967871275542307420494778981102005817130323084320521920559e-1");
    CHECK_CLOSE(Zeta::exactEta(-139)->value,
                "-4.8198083696385558273785566676236273503426756201746559399868056395464108168116748e169");
}

static void check_same(const char* file, int line, const char* msg, const HNumber& n, const char* expected)
{
    ++hmath_total_tests;
    const HNumber wanted(expected);
    const string result = n == wanted ? string(expected) : HMath::format(n, Format::Scientific()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, hmath_failed_tests, hmath_new_failed_tests);
}
#define CHECK_SAME(x,y) check_same(__FILE__,__LINE__,#x,x,y)

void test_round_for_display()
{
    // roundForDisplay() gives exactly the value that format() shows.
    const Format fixed3 = Format::Fixed() + Format::Precision(3);
    const Format scientific2 = Format::Scientific() + Format::Precision(2);
    CHECK_SAME(HMath::roundForDisplay(HNumber("999.9996"), fixed3), "1000");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-999.9996"), fixed3), "-1000");
    CHECK_SAME(HMath::roundForDisplay(HNumber("999.9994"), fixed3), "999.999");
    CHECK_SAME(HMath::roundForDisplay(HNumber("1234.5"), Format::General()), "1234.5");
    CHECK_SAME(HMath::roundForDisplay(HNumber("12.3456"), scientific2), "12.3");
    CHECK_SAME(HMath::roundForDisplay(HNumber("999999.7"), Format::Engineering() + Format::Precision(4)), "1000000");
    // Extreme exponents keep every digit.
    CHECK_SAME(HMath::roundForDisplay(HNumber("1.23456e-300"), scientific2), "1.23e-300");
    CHECK_SAME(HMath::roundForDisplay(HNumber("9.996e300"), scientific2), "1e301");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-9.996e-300"), scientific2), "-1e-299");

    // Every output rounding mode.
    float_set_output_rounding_mode(IO_ROUND_TOWARD_ZERO);
    CHECK_SAME(HMath::roundForDisplay(HNumber("999.9996"), fixed3), "999.999");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-999.9996"), fixed3), "-999.999");
    float_set_output_rounding_mode(IO_ROUND_TOWARD_PLUS_INFINITY);
    CHECK_SAME(HMath::roundForDisplay(HNumber("999.9991"), fixed3), "1000");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-999.9996"), fixed3), "-999.999");
    float_set_output_rounding_mode(IO_ROUND_TOWARD_MINUS_INFINITY);
    CHECK_SAME(HMath::roundForDisplay(HNumber("999.9996"), fixed3), "999.999");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-999.9991"), fixed3), "-1000");
    float_set_output_rounding_mode(IO_ROUND_HALF_EVEN);
    CHECK_SAME(HMath::roundForDisplay(HNumber("0.0005"), fixed3), "0");
    CHECK_SAME(HMath::roundForDisplay(HNumber("0.0015"), fixed3), "0.002");
    float_set_output_rounding_mode(IO_ROUND_HALF_AWAY_FROM_ZERO);
    CHECK_SAME(HMath::roundForDisplay(HNumber("0.0005"), fixed3), "0.001");
    CHECK_SAME(HMath::roundForDisplay(HNumber("-0.0005"), fixed3), "-0.001");
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    hmath_total_tests  = 0;
    hmath_failed_tests = 0;

    floatmath_init();
    PI = HMath::pi();

    test_create();
    test_remove_trailing_zeroes();
    test_format();
    test_op();
    test_functions();
    test_erfi();
    test_zeta_eta();
    test_bernoulli_numbers();
    test_zeta_eta_closed_forms();
    test_negative_hyperbolic_and_large_erf();
    test_scoped_working_precision();
    test_round_for_display();

    if (!hmath_failed_tests)
        return 0;
    cout << hmath_total_tests  << " total, "
         << hmath_failed_tests << " failed, "
         << hmath_new_failed_tests << " new" << endl;
    return hmath_new_failed_tests;
}
