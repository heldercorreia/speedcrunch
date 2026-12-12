// SPDX-FileCopyrightText: 2015-2017, 2020, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "math/cmath.h"
#include "math/floatnum/floatconst.h"

#include "tests/testcommon.h"

#include <QByteArray>

#include <cstdlib>
#include <string>
#include <iostream>
#include <tuple>
#include <vector>

using namespace std;

typedef CNumber::Format Format;

#define CHECK(x,y) check_value(__FILE__,__LINE__,#x,x,y)
#define CHECK_FORMAT(f,x,y) check_format(__FILE__,__LINE__,#x,x,f,y)
#define CHECK_PRECISE(x,y) check_precise(__FILE__,__LINE__,#x,x,y)
#define CHECK_KNOWN_ISSUE(x,y,n) check_value(__FILE__,__LINE__,#x,x,y,n)
#define CHECK_KNOWN_ISSUE_PRECISE(x,y,n) check_precise(__FILE__,__LINE__,#x,x,y,n)

static int cmath_total_tests = 0;
static int cmath_failed_tests = 0;
static int cmath_new_failed_tests = 0;

CNumber PI;

static void check_value(const char* file, int line, const char* msg, const CNumber& n, const char* expected, int issue = 0)
{
    ++cmath_total_tests;
    string result = CMath::format(n, Format::Fixed()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, cmath_failed_tests, cmath_new_failed_tests, issue);
}

static void check_format(const char* file, int line, const char* msg, const CNumber& n, Format format, const char* expected)
{
    ++cmath_total_tests;
    string result = CMath::format(n, format).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, cmath_failed_tests, cmath_new_failed_tests, 0);
}

static void check_precise(const char* file, int line, const char* msg, const CNumber& n, const char* expected, int issue = 0)
{
    ++cmath_total_tests;
    string result = CMath::format(n, Format::Fixed() + Format::Precision(50)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, cmath_failed_tests, cmath_new_failed_tests, issue);
}

void test_create()
{
    // Real numbers
    CHECK(CNumber("1"),      "1");
    CHECK(CNumber("2"),      "2");
    CHECK(CNumber("1.0"),    "1");
    CHECK(CNumber("1e-3"),   "0.001");
    CHECK(CNumber("1.0e-3"), "0.001");

    // Complex number
    CHECK(CNumber("0+1j"),           "1j");
    CHECK(CNumber("1+1j"),           "1+1j");
    CHECK(CNumber("2+2j"),           "2+2j");
    CHECK(CNumber("0+1.0j"),         "1j");
    CHECK(CNumber("0.0+1.0j"),       "1j");
    CHECK(CNumber("1.0+1.0j"),       "1+1j");
    CHECK(CNumber("1e-3+1e-3j"),     "0.001+0.001j");
    CHECK(CNumber("1.0e-3+1.0e-3j"), "0.001+0.001j");

    // Too large or too small.
    CHECK(CNumber("1e1000000000"), "NaN");
    CHECK(CNumber("1e-1000000000"), "NaN");
    CHECK_FORMAT(Format::Scientific() + Format::Precision(2), CNumber("1e1000000000"), "NaN");
    CHECK_FORMAT(Format::Scientific() + Format::Precision(2), CNumber("1e-1000000000"), "NaN");

    CHECK(CMath::i()*CMath::i(), "-1");

    // Long numbers, like in session history
    CHECK(CNumber("0+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j"), "1j");
}

void test_format()
{
    Format f = Format::Fixed();
    Format n = Format::Engineering();
    Format e = Format::Scientific();
    Format g = Format::General();

    // Fixed decimal digits.
    CHECK_FORMAT(f + Format::Precision(0), CNumber("NaN"), "NaN");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("0"), "0");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("1.1"), "1");
    CHECK_FORMAT(f + Format::Precision(1), CNumber("2.11"), "2.1");
    CHECK_FORMAT(f + Format::Precision(2), CNumber("3.111"), "3.11");
    CHECK_FORMAT(f + Format::Precision(1), CNumber("4.001"), "4.0");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("4.1111"), "4.111");
    CHECK_FORMAT(f + Format::Precision(2), CNumber("3.14"), "3.14");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("3.14"), "3.140");
    CHECK_FORMAT(f + Format::Precision(5), CNumber("3.14"), "3.14000");
    CHECK_FORMAT(f + Format::Precision(7), CNumber("3.14"), "3.1400000");
    CHECK_FORMAT(f + Format::Precision(7), CNumber("-0.001"), "-0.0010000");
    CHECK_FORMAT(f + Format::Precision(8), CNumber("-0.001"), "-0.00100000");
    CHECK_FORMAT(f + Format::Precision(9), CNumber("-0.001"), "-0.001000000");
    CHECK_FORMAT(f + Format::Precision(-1), CNumber("4.000000000000000000000000000000000000000000001"), "4");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("1.19502868068833652008E-6"), "0");
    CHECK_FORMAT(f + Format::Precision(1), CNumber("1.19502868068833652008E-6"), "0.0");
    CHECK_FORMAT(f + Format::Precision(2), CNumber("1.19502868068833652008E-6"), "0.00");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("1.19502868068833652008E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("1.195028680688336520083456938469843765E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("-1.19502868068833652008E-6"), "0.000");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("0.0004999"), "0.000");
    // Half a unit of the last place rounds away from zero, as 0.0015 does. It
    // used to show as 0.000 because its first digit is below the last place.
    CHECK_FORMAT(f + Format::Precision(3), CNumber("0.0005"), "0.001");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("-0.0005"), "-0.001");
    CHECK_FORMAT(f + Format::Precision(3), CNumber("0.0015"), "0.002");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("0.84"), "1");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("-0.84"), "-1");
    CHECK_FORMAT(f + Format::Precision(0), CNumber("0.0999"), "0");
    CHECK_FORMAT(f + Format::Precision(6), CNumber("1.19502868068833652008E-6"), "0.000001");

    // Engineering notation.
    CHECK_FORMAT(n + Format::Precision(0), CNumber("NaN"), "NaN");
    CHECK_FORMAT(n + Format::Precision(0), CNumber("0"), "0");
    CHECK_FORMAT(n + Format::Precision(0), CNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(1), CNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("3.14"), "3.14e0");
    CHECK_FORMAT(n + Format::Precision(3), CNumber("3.14"), "3.140e0");
    CHECK_FORMAT(n + Format::Precision(5), CNumber("3.14"), "3.14000e0");
    CHECK_FORMAT(n + Format::Precision(7), CNumber("3.14"), "3.1400000e0");
    CHECK_FORMAT(n + Format::Precision(3), CNumber("-0.001"), "-1.000e-3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("0.0001"), "100.e-6");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("0.001"), "1.00e-3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("0.01"), "10.0e-3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("0.1"), "100.e-3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("1"), "1.00e0");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("10"), "10.0e0");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("100"), "100.e0");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("1000"), "1.00e3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("10000"), "10.0e3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("100000"), "100.e3");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("1000000"), "1.00e6");
    CHECK_FORMAT(n + Format::Precision(2), CNumber("10000000"), "10.0e6");

    // Scientific notation.
    CHECK_FORMAT(e + Format::Precision(0), CNumber("NaN"), "NaN");
    CHECK_FORMAT(e + Format::Precision(0), CNumber("0"), "0");
    CHECK_FORMAT(e + Format::Precision(0), CNumber("3.14"), "3e0");
    CHECK_FORMAT(e + Format::Precision(1), CNumber("3.14"), "3.1e0");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("3.14"), "3.14e0");
    CHECK_FORMAT(e + Format::Precision(3), CNumber("3.14"), "3.140e0");
    CHECK_FORMAT(e + Format::Precision(5), CNumber("3.14"), "3.14000e0");
    CHECK_FORMAT(e + Format::Precision(7), CNumber("3.14"), "3.1400000e0");
    CHECK_FORMAT(e + Format::Precision(3), CNumber("-0.001"), "-1.000e-3");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("0.0001"), "1.00e-4");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("0.001"), "1.00e-3");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("0.01"), "1.00e-2");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("0.1"), "1.00e-1");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("1"), "1.00e0");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("10"), "1.00e1");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("100"), "1.00e2");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("1000"), "1.00e3");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("10000"), "1.00e4");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("100000"), "1.00e5");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("1000000"), "1.00e6");
    CHECK_FORMAT(e + Format::Precision(2), CNumber("10000000"), "1.00e7");

    // General format.
    CHECK_FORMAT(g + Format::Precision(-1), PI, "3.14159265358979323846");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0"), "0");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.000000001"), "1.000e-9");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.00000001"), "1.000e-8");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.0000001"), "1.000e-7");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.000001"), "1.000e-6");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.00001"), "1.000e-5");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.0001"), "1.000e-4");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.001"), "0.001");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.01"), "0.010");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("0.1"), "0.100");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("10"), "10.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("100"), "100.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("1000"), "1000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("10000"), "10000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("100000"), "100000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("1000000"), "1000000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("10000000"), "10000000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("100000000"), "100000000.000");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("1403.1977"), "1403.198");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("2604.1980"), "2604.198");
    CHECK_FORMAT(g + Format::Precision(3), CNumber("2.47e4"), "24700.000");
}

void test_op()
{
    // Addition.
    CHECK(CNumber(0) + CNumber(0), "0");
    CHECK(CNumber(1) + CNumber(0), "1");
    CHECK(CNumber(1) + CNumber(1), "2");
    CHECK(CNumber(1) + CNumber(2), "3");
    CHECK(CNumber(1) + CNumber(10), "11");
    CHECK(CNumber(1) + CNumber(100), "101");
    CHECK(CNumber(1) + CNumber(1000), "1001");
    CHECK(CNumber(5) + CNumber("NaN"), "NaN");
    CHECK(CNumber("NaN") + CNumber(5), "NaN");

    // Subtraction.
    CHECK(CNumber(0) - CNumber(0), "0");
    CHECK(CNumber(1) - CNumber(0), "1");
    CHECK(CNumber(1) - CNumber(2), "-1");
    CHECK(CNumber(1) - CNumber("NaN"), "NaN");
    CHECK(CNumber("NaN") - CNumber(1), "NaN");

    // Division.
    CHECK(CNumber(1) / CNumber(2), "0.5");
    CHECK(CNumber(1) / CMath::sin(PI), "NaN");
    CHECK(CNumber(1) / CNumber("NaN"), "NaN");
    CHECK(CNumber("NaN") / CNumber(4), "NaN");

    // Division by zero.
    CHECK(CNumber(1) / CNumber(0), "NaN");
    CHECK(CNumber(1) / CMath::sin(0), "NaN");
    CHECK(CNumber(1) / CMath::sin(PI), "NaN");
    CHECK(CNumber(1) / CMath::cos(PI/2), "NaN");
    CHECK(CNumber(1) / CMath::tan(0), "NaN");
    CHECK(CNumber(1) / CMath::tan(PI), "NaN");
    CHECK(CNumber(1) / CMath::trunc("0.123"), "NaN");
    CHECK(CNumber(1) / CMath::round("0.456"), "NaN");
    CHECK(CNumber(1) / CMath::binomialPmf(1, 10, 0), "NaN");

    CHECK_PRECISE(CNumber(1) / CNumber(3), "0.33333333333333333333333333333333333333333333333333");
    CHECK_PRECISE(CNumber(2) / CNumber(3), "0.66666666666666666666666666666666666666666666666667");
    CHECK_PRECISE(CNumber(1) / CNumber(7), "0.14285714285714285714285714285714285714285714285714");
    CHECK_PRECISE(CNumber(2) / CNumber(7), "0.28571428571428571428571428571428571428571428571429");
    CHECK_PRECISE(CNumber(3) / CNumber(7), "0.42857142857142857142857142857142857142857142857143");
    CHECK_PRECISE(CNumber(4) / CNumber(7), "0.57142857142857142857142857142857142857142857142857");
    CHECK_PRECISE(CNumber(1) / CNumber(9), "0.11111111111111111111111111111111111111111111111111");

    // Multiplication.
    CHECK(CNumber(0)* CNumber(0), "0");
    CHECK(CNumber("1.0")* CNumber("0.0"), "0");
    CHECK(CNumber(1)* CNumber(1), "1");
    CHECK(CNumber(3)* CNumber(-4), "-12");
    CHECK(CNumber(-2)* CNumber(5), "-10");
    CHECK(CNumber(6)* CNumber(7), "42");
    CHECK(CNumber("1.5")* CNumber("1.5"), "2.25");
    CHECK(CNumber(4) * CNumber("NaN"), "NaN");
    CHECK(CNumber("NaN") * CNumber(4), "NaN");
}

void test_functions()
{
    CHECK(PI, "3.14159265358979323846");
    CHECK_PRECISE(PI, "3.14159265358979323846264338327950288419716939937511");

    CHECK(CMath::abs("NaN"), "NaN");
    CHECK(CMath::abs("0"), "0");
    CHECK(CMath::abs("1"), "1");
    CHECK(CMath::abs("100"), "100");
    CHECK(CMath::abs("-100"), "100");
    CHECK(CMath::abs("-3.14159"), "3.14159");
    CHECK(CMath::abs("-0.00000014159"), "0.00000014159");

    CHECK(CMath::conj("NaN"), "NaN");
    CHECK(CMath::conj("1"), "1");
    CHECK(CMath::conj("1j"), "-1j");
    CHECK(CMath::conj("1+1j"), "1-1j");

    CHECK(CMath::floor("NaN"), "NaN");
    CHECK(CMath::floor("0"), "0");
    CHECK(CMath::floor("5"), "5");
    CHECK(CMath::floor("-5"), "-5");
    CHECK(CMath::floor("3.14"), "3");
    CHECK(CMath::floor("1.77"), "1");
    CHECK(CMath::floor("-2.6041980"), "-3");
    CHECK(CMath::floor("2.6041980"), "2");
    CHECK(CMath::floor("0.000001"), "0");
    CHECK(CMath::floor("-0.000001"), "-1");
    CHECK(CMath::floor(CNumber(1) / 3 * 3), "1");

    CHECK(CMath::ceil("NaN"), "NaN");
    CHECK(CMath::ceil("0"), "0");
    CHECK(CMath::ceil("5"), "5");
    CHECK(CMath::ceil("-5"), "-5");
    CHECK(CMath::ceil("3.14"), "4");
    CHECK(CMath::ceil("1.77"), "2");
    CHECK(CMath::ceil("-2.6041980"), "-2");
    CHECK(CMath::ceil("2.6041980"), "3");
    CHECK(CMath::ceil("0.000001"), "1");
    CHECK(CMath::ceil("-0.000001"), "0");
    CHECK(CMath::ceil(CMath::log(2, 128)), "7");

    CHECK(CMath::gcd("NaN", "NaN"), "NaN");
    CHECK(CMath::gcd("NaN", "5"), "NaN");
    CHECK(CMath::gcd("5", "NaN"), "NaN");
    CHECK(CMath::gcd("0", "0"), "0");
    CHECK(CMath::gcd("0", "5"), "5");
    CHECK(CMath::gcd("5", "0"), "5");
    CHECK(CMath::gcd("0", "-5"), "5");
    CHECK(CMath::gcd("-5", "0"), "5");
    CHECK(CMath::gcd("9", "-27"), "9");
    CHECK(CMath::gcd("99", "103"), "1");
    CHECK(CMath::gcd("-102", "306"), "102");

    CHECK(CMath::round("NaN"), "NaN");
    CHECK(CMath::round("3.14"), "3");
    CHECK(CMath::round("-1.77"), "-2");

    CHECK(CMath::round("NaN", 3), "NaN");
    CHECK(CMath::round("0.005", -3), "0");
    CHECK(CMath::round("0.005", 2), "0");
    CHECK(CMath::round("3.14159", 4), "3.1416");
    CHECK(CMath::round("3.14159", 3), "3.142");
    CHECK(CMath::round("3.14159", 2), "3.14");
    CHECK(CMath::round("3.14159", 1), "3.1");
    CHECK(CMath::round("3.14159", 0), "3");
    CHECK(CMath::round("-2.6041980", 4), "-2.6042");
    CHECK(CMath::round("-2.6041980", 3), "-2.604");
    CHECK(CMath::round("-2.6041980", 2), "-2.6");
    CHECK(CMath::round("-2.6041980", 1), "-2.6");
    CHECK(CMath::round("-2.6041980", 0), "-3");

    CHECK(CMath::trunc("NaN"), "NaN");
    CHECK(CMath::trunc("0"), "0");
    CHECK(CMath::trunc("3.14"), "3");
    CHECK(CMath::trunc("1.77"), "1");

    CHECK(CMath::trunc("NaN", 3), "NaN");
    CHECK(CMath::trunc("0.00013", -3), "0");
    CHECK(CMath::trunc("0.00013", 4), "0.0001");
    CHECK(CMath::trunc("3.14159", 4), "3.1415");
    CHECK(CMath::trunc("3.14159", 3), "3.141");
    CHECK(CMath::trunc("3.14159", 2), "3.14");
    CHECK(CMath::trunc("3.14159", 1), "3.1");
    CHECK(CMath::trunc("3.14159", 0), "3");
    CHECK(CMath::trunc("-2.6041980", 4), "-2.6041");
    CHECK(CMath::trunc("-2.6041980", 3), "-2.604");
    CHECK(CMath::trunc("-2.6041980", 2), "-2.6");
    CHECK(CMath::trunc("-2.6041980", 1), "-2.6");
    CHECK(CMath::trunc("-2.6041980", 0), "-2");
    CHECK(CMath::trunc("-2.6041980", 999), "-2.604198");
    CHECK(CMath::trunc("-2.6041980", -2), "0");

    CHECK(CMath::integer("NaN"), "NaN");
    CHECK(CMath::integer("0"), "0");
    CHECK(CMath::integer("0.25"), "0");
    CHECK(CMath::integer("0.85"), "0");
    CHECK(CMath::integer("14.0377"), "14");
    CHECK(CMath::integer("-0.25"), "0");
    CHECK(CMath::integer("-0.85"), "0");
    CHECK(CMath::integer("-14.0377"), "-14");

    CHECK(CMath::frac("NaN"), "NaN");
    CHECK(CMath::frac("0"), "0");
    CHECK(CMath::frac("3.14159"), "0.14159");
    CHECK(CMath::frac("0.14159"), "0.14159");
    CHECK(CMath::frac("-3.14159"), "-0.14159");
    CHECK(CMath::frac("-0.14159"), "-0.14159");

    CHECK(CMath::sqrt("NaN"), "NaN");
    CHECK(CMath::sqrt(-1), "1j");
    CHECK(CMath::sqrt(0), "0");
    CHECK(CMath::sqrt(1), "1");
    CHECK(CMath::sqrt(4), "2");
    CHECK(CMath::sqrt(9), "3");
    CHECK(CMath::sqrt(16), "4");
    CHECK(CMath::sqrt("0.04"), "0.2");
    CHECK(CMath::sqrt("0.09"), "0.3");
    CHECK(CMath::sqrt("0.16"), "0.4");
    CHECK_PRECISE(CMath::sqrt(2), "1.41421356237309504880168872420969807856967187537695");
    CHECK_PRECISE(CMath::sqrt(3), "1.73205080756887729352744634150587236694280525381038");
    CHECK_PRECISE(CMath::sqrt(5), "2.23606797749978969640917366873127623544061835961153");
    CHECK_PRECISE(CMath::sqrt(7), "2.64575131106459059050161575363926042571025918308245");
    CHECK_PRECISE(CMath::sqrt(8), "2.82842712474619009760337744841939615713934375075390");
    CHECK_PRECISE(CMath::sqrt(10), "3.16227766016837933199889354443271853371955513932522");
    CHECK_PRECISE(CMath::sqrt(11), "3.31662479035539984911493273667068668392708854558935");
    CHECK_PRECISE(CMath::sqrt(12), "3.46410161513775458705489268301174473388561050762076");
    CHECK_PRECISE(CMath::sqrt(13), "3.60555127546398929311922126747049594625129657384525");
    CHECK_PRECISE(CMath::sqrt(14), "3.74165738677394138558374873231654930175601980777873");
    CHECK_PRECISE(CMath::sqrt(15), "3.87298334620741688517926539978239961083292170529159");
    CHECK_PRECISE(CMath::sqrt(17), "4.12310562561766054982140985597407702514719922537362");
    CHECK_PRECISE(CMath::sqrt(18), "4.24264068711928514640506617262909423570901562613084");
    CHECK_PRECISE(CMath::sqrt(19), "4.35889894354067355223698198385961565913700392523244");
    CHECK_PRECISE(CMath::sqrt(20), "4.47213595499957939281834733746255247088123671922305");

    CHECK(CMath::cbrt("NaN"), "NaN");
    CHECK(CMath::cbrt(0), "0");
    CHECK(CMath::cbrt(1), "1");
    CHECK(CMath::cbrt(-1), "-1");
    CHECK(CMath::cbrt(8), "2");
    CHECK(CMath::cbrt(-8), "-2");
    CHECK(CMath::cbrt(27), "3");
    CHECK(CMath::cbrt(-27), "-3");
    CHECK(CMath::cbrt(64), "4");
    CHECK(CMath::cbrt(-64), "-4");
    CHECK(CMath::cbrt("0.008"), "0.2");
    CHECK(CMath::cbrt("-0.008"), "-0.2");
    CHECK(CMath::cbrt("0.027"), "0.3");
    CHECK(CMath::cbrt("-0.027"), "-0.3");
    CHECK(CMath::cbrt("0.064"), "0.4");
    CHECK(CMath::cbrt("-0.064"), "-0.4");
    CHECK_PRECISE(CMath::cbrt(2), "1.25992104989487316476721060727822835057025146470151");
    CHECK_PRECISE(CMath::cbrt(3), "1.44224957030740838232163831078010958839186925349935");
    CHECK_PRECISE(CMath::cbrt(-20), "-2.71441761659490657151808946967948920480510776948910");

    CHECK(CMath::sgn("NaN"), "NaN");
    CHECK(CMath::sgn(0), "0");
    CHECK(CMath::sgn(1), "1");
    CHECK(CMath::sgn(-1), "-1");
    CHECK(CMath::sgn(2), "1");
    CHECK(CMath::sgn(-2), "-1");

    CHECK(CMath::factorial("NaN"), "NaN");
    CHECK(CMath::factorial(-1), "NaN");
    CHECK(CMath::factorial(0), "1");
    CHECK(CMath::factorial(1), "1");
    CHECK(CMath::factorial(2), "2");
    CHECK(CMath::factorial(3), "6");
    CHECK(CMath::factorial(4), "24");
    CHECK(CMath::factorial(5), "120");
    CHECK(CMath::factorial(6), "720");
    CHECK(CMath::factorial(7), "5040");
    CHECK(CMath::factorial(8), "40320");
    CHECK_PRECISE(CMath::factorial("5.23"), "178.50732778544229114185259335979946974446422321576241");
    CHECK(CMath::factorial("-5"), "NaN");

    CHECK(CMath::factorial("NaN", "NaN"), "NaN");
    CHECK(CMath::factorial("NaN", 7), "NaN");
    CHECK(CMath::factorial(8, "NaN"), "NaN");
    CHECK(CMath::factorial(8, 0), "0");
    CHECK(CMath::factorial(8, 6), "336");
    CHECK(CMath::factorial(8, 7), "56");
    CHECK(CMath::factorial(8, 8), "8");

    CHECK(CMath::nCr("NaN", "NaN"), "NaN");
    CHECK(CMath::nCr("NaN", 5), "NaN");
    CHECK(CMath::nCr(5, "NaN"), "NaN");
    CHECK(CMath::nCr(21, -1), "0");
    CHECK(CMath::nCr(-21, 2), "231");
    CHECK(CMath::nCr(21, 0), "1");
    CHECK(CMath::nCr(21, 1), "21");
    CHECK(CMath::nCr(21, 2), "210");
    CHECK(CMath::nCr(21, 3), "1330");
    CHECK(CMath::nCr(21, 19), "210");
    CHECK(CMath::nCr(21, 20), "21");
    CHECK(CMath::nCr(21, 21), "1");
    CHECK(CMath::nCr(21, 22), "0");
    CHECK(CMath::nCr(0, 0), "1");

    CHECK(CMath::nPr("NaN", "NaN"), "NaN");
    CHECK(CMath::nPr("NaN", 5), "NaN");
    CHECK(CMath::nPr(5, "NaN"), "NaN");
    CHECK(CMath::nPr(21, 22), "0");
    CHECK(CMath::nPr(-21, 2), "462");
    CHECK(CMath::nPr(21, -1), "0.04545454545454545455");
    CHECK(CMath::nPr(0, 0), "1");
    CHECK(CMath::nPr(21, 0), "1");
    CHECK(CMath::nPr(21, 1), "21");
    CHECK(CMath::nPr(21, 2), "420");
    CHECK(CMath::nPr(21, 3), "7980");
    CHECK(CMath::nPr(21, 4), "143640");
    CHECK(CMath::nPr(21, 5), "2441880");
    CHECK(CMath::nPr(21, 6), "39070080");
    CHECK(CMath::nPr(21, 7), "586051200");

    CHECK(CMath::raise("NaN", "NaN"), "NaN");
    CHECK(CMath::raise("NaN", "0"), "NaN");
    CHECK(CMath::raise("-1", "NaN"), "NaN");
    CHECK(CMath::raise(10, -3), "0.001");
    CHECK(CMath::raise(10, -2), "0.01");
    CHECK(CMath::raise(10, -1), "0.1");
    CHECK(CMath::raise(10, 0), "1");
    CHECK(CMath::raise(10, 1), "10");
    CHECK(CMath::raise(10, 2), "100");
    CHECK(CMath::raise(10, 3), "1000");
    CHECK(CMath::raise(10, 4), "10000");
    CHECK(CMath::raise("2", "2"), "4");
    CHECK(CMath::raise("3", "3"), "27");
    CHECK(CMath::raise("4", "4"), "256");
    // Integer powers of negative numbers stay real, with no rounding left
    // over from the complex logarithm.
    CHECK(CMath::raise("-2", "3"), "-8");
    CHECK(CMath::raise("-1.5", "2"), "2.25");
    CHECK(CMath::raise("-2", "-2"), "0.25");
    CHECK(CNumber(CMath::raise("-7", "33").imag.isZero() ? 1 : 0), "1");
    CHECK(CMath::raise("-27", CNumber("1") / CNumber("3")), "1.5+2.59807621135331594029j");
    CHECK(CMath::raise("-27", CNumber("-1") / CNumber("3")), "0.16666666666666666667-0.28867513459481288225j");
    CHECK_PRECISE(CMath::raise("2", "0.1"), "1.07177346253629316421300632502334202290638460497756");
    CHECK_PRECISE(CMath::raise("2", "0.2"), "1.14869835499703500679862694677792758944385088909780");
    CHECK_PRECISE(CMath::raise("2", "0.3"), "1.23114441334491628449939306916774310987613776110082");
    // See https://en.wikipedia.org/wiki/Exponentiation#Powers_of_zero
    CHECK_KNOWN_ISSUE(CMath::raise("0", "1"),      "0", 728);
    CHECK_KNOWN_ISSUE(CMath::raise("0", "1.5"),    "0", 728);
    CHECK_KNOWN_ISSUE(CMath::raise("0", "2"),      "0", 728);
    CHECK_KNOWN_ISSUE(CMath::raise("0", "1+1j"),   "0", 718);
    CHECK_KNOWN_ISSUE(CMath::raise("0", "1.5+1j"), "0", 718);
    CHECK_KNOWN_ISSUE(CMath::raise("0", "2+1j"),   "0", 718);

    CHECK(CMath::exp("NaN"), "NaN");
    CHECK(CMath::exp("0"), "1");
    CHECK_PRECISE(CMath::exp("0.1"), "1.10517091807564762481170782649024666822454719473752");
    CHECK_PRECISE(CMath::exp("0.2"), "1.22140275816016983392107199463967417030758094152050");
    CHECK_PRECISE(CMath::exp("0.3"), "1.34985880757600310398374431332800733037829969735937");
    CHECK_PRECISE(CMath::exp("0.4"), "1.49182469764127031782485295283722228064328277393743");
    CHECK_PRECISE(CMath::exp("0.5"), "1.64872127070012814684865078781416357165377610071015");
    CHECK_PRECISE(CMath::exp("0.6"), "1.82211880039050897487536766816286451338223880854644");
    CHECK_PRECISE(CMath::exp("0.7"), "2.01375270747047652162454938858306527001754239414587");
    CHECK_PRECISE(CMath::exp("0.8"), "2.22554092849246760457953753139507675705363413504848");
    CHECK_PRECISE(CMath::exp("0.9"), "2.45960311115694966380012656360247069542177230644008");
    CHECK_PRECISE(CMath::exp("1.0"), "2.71828182845904523536028747135266249775724709369996");
    CHECK_PRECISE(CMath::exp("100"), "26881171418161354484126255515800135873611118.77374192241519160861528028703490956400000000000000"/*"91415887109722"*/);

    CHECK(CMath::binomialPmf("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::binomialPmf("NaN", "NaN", "0.5"), "NaN");
    CHECK(CMath::binomialPmf("NaN", "10", "NaN"), "NaN");
    CHECK(CMath::binomialPmf("NaN", "10", "0.5"), "NaN");
    CHECK(CMath::binomialPmf("5", "NaN", "NaN"), "NaN");
    CHECK(CMath::binomialPmf("5", "NaN", "0.5"), "NaN");
    CHECK(CMath::binomialPmf("5", "10", "NaN"), "NaN");
    CHECK(CMath::binomialPmf("5", "10", "0.5"), "0.24609375");
    CHECK(CMath::binomialPmf("-5", "10", "0.5"), "0");
    CHECK_PRECISE(CMath::binomialPmf("5", "10", "0.5"), "0.24609375000000000000000000000000000000000000000000");

    CHECK(CMath::binomialCdf("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::binomialCdf("NaN", "NaN", "0.5"), "NaN");
    CHECK(CMath::binomialCdf("NaN", "10", "NaN"), "NaN");
    CHECK(CMath::binomialCdf("NaN", "10", "0.5"), "NaN");
    CHECK(CMath::binomialCdf("5", "NaN", "NaN"), "NaN");
    CHECK(CMath::binomialCdf("5", "NaN", "0.5"), "NaN");
    CHECK(CMath::binomialCdf("5", "10", "NaN"), "NaN");
    CHECK(CMath::binomialCdf("5", "10", "0.5"), "0.623046875");
    CHECK(CMath::binomialCdf("-5", "10", "0.5"), "0");
    CHECK_PRECISE(CMath::binomialCdf("5", "10", "0.5"), "0.62304687500000000000000000000000000000000000000000");

    CHECK(CMath::binomialMean("NaN", "NaN"), "NaN");
    CHECK(CMath::binomialMean("NaN", "0.5"), "NaN");
    CHECK(CMath::binomialMean("10", "NaN"), "NaN");
    CHECK(CMath::binomialMean("10", "0.5"), "5");
    CHECK(CMath::binomialMean("-10", "0.5"), "NaN");
    CHECK_PRECISE(CMath::binomialMean("10", "0.5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(CMath::binomialVariance("NaN", "NaN"), "NaN");
    CHECK(CMath::binomialVariance("NaN", "0.5"), "NaN");
    CHECK(CMath::binomialVariance("10", "NaN"), "NaN");
    CHECK(CMath::binomialVariance("10", "0.5"), "2.5");
    CHECK(CMath::binomialVariance("-10", "0.5"), "NaN");
    CHECK_PRECISE(CMath::binomialVariance("10", "0.5"), "2.50000000000000000000000000000000000000000000000000");

    CHECK(CMath::hypergeometricPmf("NaN", "NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricPmf("NaN", "NaN", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricPmf("NaN", "NaN", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricPmf("NaN", "NaN", "10", "5"), "NaN");
    CHECK(CMath::hypergeometricPmf("1", "15", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricPmf("1", "15", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricPmf("1", "15", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricPmf("-1", "15", "10", "5"), "0");
    CHECK(CMath::hypergeometricPmf("1", "15", "10", "5"), "0.01665001665001665002");
    CHECK_PRECISE(CMath::hypergeometricPmf("1", "15", "10", "5"), "0.01665001665001665001665001665001665001665001665002");

    CHECK(CMath::hypergeometricCdf("NaN", "NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricCdf("NaN", "NaN", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricCdf("NaN", "NaN", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricCdf("NaN", "NaN", "10", "5"), "NaN");
    CHECK(CMath::hypergeometricCdf("1", "15", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricCdf("1", "15", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricCdf("1", "15", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricCdf("-1", "15", "10", "5"), "0");
    CHECK(CMath::hypergeometricCdf("1", "15", "10", "5"), "0.01698301698301698302");
    CHECK_PRECISE(CMath::hypergeometricCdf("1", "15", "10", "5"), "0.01698301698301698301698301698301698301698301698302");

    CHECK(CMath::hypergeometricMean("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricMean("NaN", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricMean("15", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricMean("15", "10", "5"), "3.33333333333333333333");
    CHECK_PRECISE(CMath::hypergeometricMean("15", "10", "5"), "3.33333333333333333333333333333333333333333333333333");

    CHECK(CMath::hypergeometricVariance("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::hypergeometricVariance("NaN", "NaN", "5"), "NaN");
    CHECK(CMath::hypergeometricVariance("15", "10", "NaN"), "NaN");
    CHECK(CMath::hypergeometricVariance("15", "10", "5"), "0.79365079365079365079");
    CHECK_PRECISE(CMath::hypergeometricVariance("15", "10", "5"), "0.79365079365079365079365079365079365079365079365079");

    CHECK(CMath::poissonPmf("NaN", "NaN"), "NaN");
    CHECK(CMath::poissonPmf("NaN", "5"), "NaN");
    CHECK(CMath::poissonPmf("2", "NaN"), "NaN");
    CHECK(CMath::poissonPmf("-2", "5"), "0");
    CHECK(CMath::poissonPmf("2", "5"), "0.08422433748856833871");
    CHECK_PRECISE(CMath::poissonPmf("2", "5"), "0.08422433748856833870795060528935530311061981284194");

    CHECK(CMath::poissonCdf("NaN", "NaN"), "NaN");
    CHECK(CMath::poissonCdf("NaN", "5"), "NaN");
    CHECK(CMath::poissonCdf("2", "NaN"), "NaN");
    CHECK(CMath::poissonCdf("-2", "5"), "0");
    CHECK(CMath::poissonCdf("2", "5"), "0.12465201948308114129");
    CHECK_PRECISE(CMath::poissonCdf("2", "5"), "0.12465201948308114128776689582824584860371732300607");

    CHECK(CMath::poissonMean("NaN"), "NaN");
    CHECK(CMath::poissonMean("5"), "5");
    CHECK(CMath::poissonMean("-5"), "NaN");
    CHECK_PRECISE(CMath::poissonMean("5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(CMath::poissonVariance("NaN"), "NaN");
    CHECK(CMath::poissonVariance("5"), "5");
    CHECK(CMath::poissonVariance("-5"), "NaN");
    CHECK_PRECISE(CMath::poissonVariance("5"), "5.00000000000000000000000000000000000000000000000000");

    CHECK(CMath::ln("NaN"), "NaN");
    CHECK(CMath::ln("-0.1"), "-2.30258509299404568402+3.14159265358979323846j");
    CHECK(CMath::ln("0"), "NaN");
    CHECK(CMath::ln("0.00000000001"), "-25.3284360229345025242");
    CHECK_PRECISE(CMath::ln("0.1"), "-2.30258509299404568401799145468436420760110148862877");
    CHECK_PRECISE(CMath::ln("0.2"), "-1.60943791243410037460075933322618763952560135426852");
    CHECK_PRECISE(CMath::ln("0.3"), "-1.20397280432593599262274621776183850295361093080602");
    CHECK_PRECISE(CMath::ln("0.4"), "-0.91629073187415506518352721176801107145010121990826");
    CHECK_PRECISE(CMath::ln("0.5"), "-0.69314718055994530941723212145817656807550013436026");
    CHECK_PRECISE(CMath::ln("0.6"), "-0.51082562376599068320551409630366193487811079644577");
    CHECK_PRECISE(CMath::ln("0.7"), "-0.35667494393873237891263871124118447796401675904691");
    CHECK_PRECISE(CMath::ln("0.8"), "-0.22314355131420975576629509030983450337460108554801");
    CHECK_PRECISE(CMath::ln("0.9"), "-0.10536051565782630122750098083931279830612037298327");
    CHECK_PRECISE(CMath::ln("1.0"), "0");
    CHECK_PRECISE(CMath::ln("1.1"), "0.09531017980432486004395212328076509222060536530864");
    CHECK_PRECISE(CMath::ln("1.2"), "0.18232155679395462621171802515451463319738933791449");
    CHECK_PRECISE(CMath::ln("1.3"), "0.26236426446749105203549598688095439720416645613143");
    CHECK_PRECISE(CMath::ln("1.4"), "0.33647223662121293050459341021699209011148337531334");
    CHECK_PRECISE(CMath::ln("1.5"), "0.40546510810816438197801311546434913657199042346249");
    CHECK_PRECISE(CMath::ln("1.6"), "0.47000362924573555365093703114834206470089904881225");
    CHECK_PRECISE(CMath::ln("1.7"), "0.53062825106217039623154316318876232798710152395697");
    CHECK_PRECISE(CMath::ln("1.8"), "0.58778666490211900818973114061886376976937976137698");
    CHECK_PRECISE(CMath::ln("1.9"), "0.64185388617239477599103597720348932963627777267036");
    CHECK_PRECISE(CMath::ln("2.0"), "0.69314718055994530941723212145817656807550013436026");
    CHECK_PRECISE(CMath::ln("3.0"), "1.09861228866810969139524523692252570464749055782275");
    CHECK_PRECISE(CMath::ln("4.0"), "1.38629436111989061883446424291635313615100026872051");
    CHECK_PRECISE(CMath::ln("100"), "4.60517018598809136803598290936872841520220297725755");

    // Issue 965
    CHECK_KNOWN_ISSUE_PRECISE(CMath::ln(CMath::raise("16", "3")), "8.31776616671934371300678545749811881690600161232306", 965);
    CHECK_KNOWN_ISSUE_PRECISE(CMath::log("2", CMath::raise("16", "3")), "12.00000000000000000000000000000000000000000000000000", 965);

    CHECK(CMath::lg("NaN"), "NaN");
    CHECK(CMath::lg("-1"), "1.36437635384184134749j");
    CHECK(CMath::lg("0"), "NaN");
    CHECK(CMath::lg("1e-5"), "-5");
    CHECK(CMath::lg("1e-4"), "-4");
    CHECK(CMath::lg("1e-3"), "-3");
    CHECK(CMath::lg("10"), "1");
    CHECK(CMath::lg("100"), "2");
    CHECK(CMath::lg("1000"), "3");
    CHECK(CMath::lg("10000"), "4");
    CHECK(CMath::lg("1e5"), "5");
    CHECK(CMath::lg("1e6"), "6");
    CHECK(CMath::lg("1e7"), "7");
    CHECK(CMath::lg("1e8"), "8");
    CHECK(CMath::lg("1e9"), "9");
    CHECK(CMath::lg("1e10"), "10");
    CHECK(CMath::lg("0.00000000001"), "-11");

    CHECK(CMath::lb("NaN"), "NaN");
    CHECK(CMath::lb("-1"), "4.53236014182719380963j");
    CHECK(CMath::lb("0"), "NaN");
    CHECK(CMath::lb("1"), "0");
    CHECK(CMath::lb("2"), "1");
    CHECK(CMath::lb("4"), "2");
    CHECK(CMath::lb("8"), "3");
    CHECK(CMath::lb("16"), "4");
    CHECK(CMath::lb("32"), "5");
    CHECK(CMath::lb("0.00000000001"), "-36.54120904376098582657");

    CHECK(CMath::log("NaN", "NaN"), "NaN");
    CHECK(CMath::log("1", "NaN"), "NaN");
    CHECK(CMath::log("NaN", "1"), "NaN");
    CHECK(CMath::log("123", "1234"), "1.47916531845224081828");
    CHECK(CMath::log("0.123", "0.1234"), "0.99845065797473594741");
    CHECK(CMath::log("0.00000000001", "0.00000000000001"), "1.27272727272727272727");

    CHECK(CMath::sin("NaN"), "NaN");
    CHECK(CMath::sin("0"), "0");
    CHECK(CMath::sin(PI), "0");
    CHECK(CMath::sin(PI*2), "0");
    CHECK(CMath::sin(PI*(-1)), "0");
    CHECK(CMath::sin(PI*(-3)), "0");
    CHECK(CMath::sin(PI*6/3), "0");
    CHECK(CMath::sin(PI*9/3), "0");
    CHECK(CMath::sin(PI/2), "1");
    CHECK(CMath::sin(PI/4), "0.7071067811865475244");
    CHECK(CMath::sin(PI/3), "0.86602540378443864676");
    CHECK(CMath::sin(PI*2/3), "0.86602540378443864676");
    CHECK(CMath::sin(PI*4/3), "-0.86602540378443864676");
    CHECK(CMath::sin(PI*5/3), "-0.86602540378443864676");
    CHECK(CMath::sin(PI*7/3), "0.86602540378443864676");
    CHECK_PRECISE(CMath::sin("0.0"), "0");
    CHECK_PRECISE(CMath::sin("0.1"), "0.09983341664682815230681419841062202698991538801798");
    CHECK_PRECISE(CMath::sin("0.2"), "0.19866933079506121545941262711838975037020672954021");
    CHECK_PRECISE(CMath::sin("0.3"), "0.29552020666133957510532074568502737367783211174262");
    CHECK_PRECISE(CMath::sin("0.4"), "0.38941834230865049166631175679570526459306018344396");
    CHECK_PRECISE(CMath::sin("0.5"), "0.47942553860420300027328793521557138808180336794060");
    CHECK_PRECISE(CMath::sin("0.6"), "0.56464247339503535720094544565865790710988808499415");
    CHECK_PRECISE(CMath::sin("0.7"), "0.64421768723769105367261435139872018306581384457369");
    CHECK_PRECISE(CMath::sin("0.8"), "0.71735609089952276162717461058138536619278523779142");
    CHECK_PRECISE(CMath::sin("0.9"), "0.78332690962748338846138231571354862314014792572031");
    CHECK_PRECISE(CMath::sin("1.0"), "0.84147098480789650665250232163029899962256306079837");
    CHECK_PRECISE(CMath::sin("2.0"), "0.90929742682568169539601986591174484270225497144789");
    CHECK_PRECISE(CMath::sin("3.0"), "0.14112000805986722210074480280811027984693326425227");
    CHECK_PRECISE(CMath::sin("4.0"), "-0.75680249530792825137263909451182909413591288733647");
    CHECK_PRECISE(CMath::sin("5.0"), "-0.95892427466313846889315440615599397335246154396460");
    CHECK_PRECISE(CMath::sin("1e22"), "-0.85220084976718880177270589375302936826176215041004");
    {
        const HMath::ScopedWorkingPrecision working(32);
        CHECK(CMath::sin(PI / 2), "1");
        CHECK(CMath::cos(PI / 2), "0");
        CHECK(CMath::sin(PI), "0");
        CHECK(CMath::cos(PI), "-1");
    }

    CHECK(CMath::cos("NaN"), "NaN");
    CHECK(CMath::cos(PI/2), "0");
    CHECK(CMath::cos(PI*3/2), "0");
    CHECK(CMath::cos(PI/2*(-1)*9), "0");
    CHECK(CMath::cos(0), "1");
    CHECK(CMath::cos(PI*6/3), "1");
    CHECK(CMath::cos(PI*9/3), "-1");
    CHECK(CMath::cos(PI/1), "-1");
    CHECK(CMath::cos(PI/3), "0.5");
    CHECK(CMath::cos(PI*2/3), "-0.5");
    CHECK(CMath::cos(PI*4/3), "-0.5");
    CHECK(CMath::cos(PI*5/3), "0.5");
    CHECK(CMath::cos(PI*7/3), "0.5");
    CHECK(CMath::cos(PI/4), "0.7071067811865475244");
    CHECK_PRECISE(CMath::cos("0.0"), "1.00000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::cos("0.1"), "0.99500416527802576609556198780387029483857622541508");
    CHECK_PRECISE(CMath::cos("0.2"), "0.98006657784124163112419651674816887739352436080657");
    CHECK_PRECISE(CMath::cos("0.3"), "0.95533648912560601964231022756804989824421408263204");
    CHECK_PRECISE(CMath::cos("0.4"), "0.92106099400288508279852673205180161402585956931985");
    CHECK_PRECISE(CMath::cos("0.5"), "0.87758256189037271611628158260382965199164519710974");
    CHECK_PRECISE(CMath::cos("0.6"), "0.82533561490967829724095249895537603887809103918847");
    CHECK_PRECISE(CMath::cos("0.7"), "0.76484218728448842625585999019186490926821055037370");
    CHECK_PRECISE(CMath::cos("0.8"), "0.69670670934716542092074998164232492610178601370806");
    CHECK_PRECISE(CMath::cos("0.9"), "0.62160996827066445648471615140713350872176136659124");
    CHECK_PRECISE(CMath::cos("1.0"), "0.54030230586813971740093660744297660373231042061792");
    CHECK_PRECISE(CMath::cos("2.0"), "-0.41614683654714238699756822950076218976600077107554");
    CHECK_PRECISE(CMath::cos("3.0"), "-0.98999249660044545727157279473126130239367909661559");
    CHECK_PRECISE(CMath::cos("4.0"), "-0.65364362086361191463916818309775038142413359664622");
    CHECK_PRECISE(CMath::cos("1e22"), "0.52321478539513894549759447338470949214091997243939");

    CHECK(CMath::tan("NaN"), "NaN");
    CHECK(CMath::tan(PI/2), "NaN");
    CHECK(CMath::tan(PI/2*3), "NaN");
    CHECK(CMath::tan(PI/2*5), "NaN");
    CHECK(CMath::tan(PI/2*(-3)), "NaN");
    CHECK(CMath::tan(PI/2*(-5)), "NaN");
    CHECK(CMath::tan(PI/1), "0");
    CHECK(CMath::tan(PI*(-3)), "0");
    CHECK(CMath::tan(PI*11), "0");
    CHECK(CMath::tan(PI/4), "1");
    CHECK(CMath::tan(PI/3), "1.73205080756887729353");
    CHECK_PRECISE(CMath::tan("0.0"), "0");
    CHECK_PRECISE(CMath::tan("0.1"), "0.10033467208545054505808004578111153681900480457644");
    CHECK_PRECISE(CMath::tan("0.2"), "0.20271003550867248332135827164753448262687566965163");
    CHECK_PRECISE(CMath::tan("0.3"), "0.30933624960962323303530367969829466725781590680046");
    CHECK_PRECISE(CMath::tan("0.4"), "0.42279321873816176198163542716529033394198977271569");
    CHECK_PRECISE(CMath::tan("0.5"), "0.54630248984379051325517946578028538329755172017979");
    CHECK_PRECISE(CMath::tan("0.6"), "0.68413680834169231707092541746333574524265408075678");
    CHECK_PRECISE(CMath::tan("0.7"), "0.84228838046307944812813500221293771718722125080420");
    CHECK_PRECISE(CMath::tan("0.8"), "1.02963855705036401274636117282036528416821960677231");
    CHECK_PRECISE(CMath::tan("0.9"), "1.26015821755033913713457548539574847783362583439629");
    CHECK_PRECISE(CMath::tan("1.0"), "1.55740772465490223050697480745836017308725077238152");
    CHECK_PRECISE(CMath::tan("2.0"), "-2.18503986326151899164330610231368254343201774622766");
    CHECK_PRECISE(CMath::tan("3.0"), "-0.14254654307427780529563541053391349322609228490180");
    CHECK_PRECISE(CMath::tan("4.0"), "1.15782128234957758313734241826732392311976276736714");

    CHECK(CMath::cot("NaN"), "NaN");
    CHECK(CMath::cot(0), "NaN");
    CHECK(CMath::cot(PI), "NaN");
    CHECK(CMath::cot(PI*2), "NaN");
    CHECK(CMath::cot(PI*3), "NaN");
    CHECK(CMath::cot(PI*(-1)), "NaN");
    CHECK(CMath::cot(PI*(-2)), "NaN");
    CHECK(CMath::cot(PI*(-3)), "NaN");
    CHECK(CMath::cot(PI/2), "0");
    CHECK(CMath::cot(PI/2*3), "0");
    CHECK(CMath::cot(PI/2*5), "0");
    CHECK(CMath::cot(PI/(-2)), "0");
    CHECK(CMath::cot(PI/(-2)*3), "0");
    CHECK(CMath::cot(PI/(-2)*5), "0");
    CHECK_PRECISE(CMath::cot("0.1"), "9.96664442325923785979411268927059390763024832915145");
    CHECK_PRECISE(CMath::cot("0.2"), "4.93315487558689365736801632174474118540562176228750");
    CHECK_PRECISE(CMath::cot("0.3"), "3.23272814376582751371392053451257979612306377207793");
    CHECK_PRECISE(CMath::cot("0.4"), "2.36522242003911058702332902504860335138937304631794");
    CHECK_PRECISE(CMath::cot("0.5"), "1.83048772171245191926801943896881662375810794801613");
    CHECK_PRECISE(CMath::cot("0.6"), "1.46169594707810214033930842740714256443262393263873");
    CHECK_PRECISE(CMath::cot("0.7"), "1.18724183212667935367236269369115744209994867903861");
    CHECK_PRECISE(CMath::cot("0.8"), "0.97121460065047441252084679894165650872369163680112");
    CHECK_PRECISE(CMath::cot("0.9"), "0.79355114784231712550449309982343541572162687887550");
    CHECK_PRECISE(CMath::cot("1.0"), "0.64209261593433070300641998659426562023027811391817");
    CHECK_PRECISE(CMath::cot("2.0"), "-0.45765755436028576375027741043204727642848632923167");
    CHECK_PRECISE(CMath::cot("3.0"), "-7.01525255143453346942855137952647657829310335209635");
    CHECK_PRECISE(CMath::cot("4.0"), "0.86369115445061661394651434594081763350176570849799");

    CHECK(CMath::sec("NaN"), "NaN");
    CHECK(CMath::sec(0), "1");
    CHECK(CMath::sec(PI), "-1");
    CHECK(CMath::sec(PI*2), "1");
    CHECK(CMath::sec(PI*3), "-1");
    CHECK(CMath::sec(PI*(-1)), "-1");
    CHECK(CMath::sec(PI*(-2)), "1");
    CHECK(CMath::sec(PI*(-3)), "-1");
    CHECK(CMath::sec(PI/2), "NaN");
    CHECK(CMath::sec(PI/2*3), "NaN");
    CHECK(CMath::sec(PI/2*5), "NaN");
    CHECK(CMath::sec(PI/(-2)), "NaN");
    CHECK(CMath::sec(PI/(-2)*3), "NaN");
    CHECK(CMath::sec(PI/(-2)*5), "NaN");
    CHECK_PRECISE(CMath::sec("0.1"), "1.00502091840045542846511410131163581939665289709269");
    CHECK_PRECISE(CMath::sec("0.2"), "1.02033884494119268979243277684919018946197757380999");
    CHECK_PRECISE(CMath::sec("0.3"), "1.04675160153808560093279084558703692841456893499328");
    CHECK_PRECISE(CMath::sec("0.4"), "1.08570442838323870311392995515876310121797526730283");
    CHECK_PRECISE(CMath::sec("0.5"), "1.13949392732454912231332776820494992842372524604900");
    CHECK_PRECISE(CMath::sec("0.6"), "1.21162831451231670461455512137241473057527998567989");
    CHECK_PRECISE(CMath::sec("0.7"), "1.30745925973359386987467283530531145422836345495873");
    CHECK_PRECISE(CMath::sec("0.8"), "1.43532419967223980049695240816284402319218304405383");
    CHECK_PRECISE(CMath::sec("0.9"), "1.60872581046604951302401286230639310432053967212693");
    CHECK_PRECISE(CMath::sec("1.0"), "1.85081571768092561791175324139865019347039665509401");
    CHECK_PRECISE(CMath::sec("2.0"), "-2.40299796172238098975460040142006622624512109315453");
    CHECK_PRECISE(CMath::sec("3.0"), "-1.01010866590799375130303648146319295518501902819060");
    CHECK_PRECISE(CMath::sec("4.0"), "-1.52988565646639757462951092293735504703880002436905");

    CHECK(CMath::csc("NaN"), "NaN");
    CHECK(CMath::csc(0), "NaN");
    CHECK(CMath::csc(PI), "NaN");
    CHECK(CMath::csc(PI*2), "NaN");
    CHECK(CMath::csc(PI*3), "NaN");
    CHECK(CMath::csc(PI*(-1)), "NaN");
    CHECK(CMath::csc(PI*(-2)), "NaN");
    CHECK(CMath::csc(PI*(-3)), "NaN");
    CHECK(CMath::csc(PI/2), "1");
    CHECK(CMath::csc(PI/2*3), "-1");
    CHECK(CMath::csc(PI/2*5), "1");
    CHECK(CMath::csc(PI/(-2)), "-1");
    CHECK(CMath::csc(PI/(-2)*3), "1");
    CHECK(CMath::csc(PI/(-2)*5), "-1");
    CHECK_PRECISE(CMath::csc("0.1"), "10.01668613163477664870635254208068373689462246452006");
    CHECK_PRECISE(CMath::csc("0.2"), "5.03348954767234420242609636752585272222462656686394");
    CHECK_PRECISE(CMath::csc("0.3"), "3.38386336182412258496047655147742034395467222595556");
    CHECK_PRECISE(CMath::csc("0.4"), "2.56793245554778307034468729669613783401624871596957");
    CHECK_PRECISE(CMath::csc("0.5"), "2.08582964293348818577250167545929030196230958681696");
    CHECK_PRECISE(CMath::csc("0.6"), "1.77103219668772537337461210710543723169043983943920");
    CHECK_PRECISE(CMath::csc("0.7"), "1.55227032695710391198997364095492783063640855362864");
    CHECK_PRECISE(CMath::csc("0.8"), "1.39400781938863617450248222610694684266568140951681");
    CHECK_PRECISE(CMath::csc("0.9"), "1.27660621345889549601564565223201364314354454128779");
    CHECK_PRECISE(CMath::csc("1.0"), "1.18839510577812121626159945237455100352782983409796");
    CHECK_PRECISE(CMath::csc("2.0"), "1.09975017029461646675669739702631289665876444314985");
    CHECK_PRECISE(CMath::csc("3.0"), "7.08616739573718591821753227246127986736644022513951");
    CHECK_PRECISE(CMath::csc("4.0"), "-1.32134870881090237769679175637286490993025203772967");

    CHECK(CMath::arctan("NaN"), "NaN");
    CHECK(CMath::arctan("0.10033467208545054505808004578111153681900480457644"), "0.1");
    CHECK(CMath::arctan("0.20271003550867248332135827164753448262687566965163"), "0.2");
    CHECK(CMath::arctan("0.30933624960962323303530367969829466725781590680046"), "0.3");
    CHECK(CMath::arctan("0.42279321873816176198163542716529033394198977271569"), "0.4");
    CHECK(CMath::arctan("0.54630248984379051325517946578028538329755172017979"), "0.5");
    CHECK(CMath::arctan("0.68413680834169231707092541746333574524265408075678"), "0.6");
    CHECK(CMath::arctan("0.84228838046307944812813500221293771718722125080420"), "0.7");
    CHECK(CMath::arctan("1.02963855705036401274636117282036528416821960677231"), "0.8");
    CHECK(CMath::arctan("1.26015821755033913713457548539574847783362583439629"), "0.9");
    CHECK(CMath::arctan("1.55740772465490223050697480745836017308725077238152"), "1");
    CHECK_PRECISE(CMath::arctan("0.0"), "0");
    CHECK_PRECISE(CMath::arctan("0.1"), "0.09966865249116202737844611987802059024327832250431");
    CHECK_PRECISE(CMath::arctan("0.2"), "0.19739555984988075837004976519479029344758510378785");
    CHECK_PRECISE(CMath::arctan("0.3"), "0.29145679447786709199560462143289119350316759901207");
    CHECK_PRECISE(CMath::arctan("0.4"), "0.38050637711236488630358791681043310449740571365810");
    CHECK_PRECISE(CMath::arctan("0.5"), "0.46364760900080611621425623146121440202853705428612");
    CHECK_PRECISE(CMath::arctan("0.6"), "0.54041950027058415544357836460859991013514825146259");
    CHECK_PRECISE(CMath::arctan("1.0"), "0.78539816339744830961566084581987572104929234984378");
    CHECK_PRECISE(CMath::arctan("-0.1"), "-0.09966865249116202737844611987802059024327832250431");
    CHECK_PRECISE(CMath::arctan("-0.2"), "-0.19739555984988075837004976519479029344758510378785");
    CHECK_PRECISE(CMath::arctan("-0.3"), "-0.29145679447786709199560462143289119350316759901207");
    CHECK_PRECISE(CMath::arctan("-0.4"), "-0.38050637711236488630358791681043310449740571365810");
    CHECK_PRECISE(CMath::arctan("-0.5"), "-0.46364760900080611621425623146121440202853705428612");
    CHECK_PRECISE(CMath::arctan("-0.6"), "-0.54041950027058415544357836460859991013514825146259");
    CHECK_PRECISE(CMath::arctan("-1.0"), "-0.78539816339744830961566084581987572104929234984378");

    CHECK(CMath::arcsin("NaN"), "NaN");
    CHECK(CMath::arcsin("-1"), "-1.57079632679489661923");
    CHECK(CMath::arcsin("0"), "0");
    CHECK(CMath::arcsin("1"), "1.57079632679489661923");
    CHECK(CMath::arcsin("0.09983341664682815230681419841062202698991538801798"), "0.1");
    CHECK(CMath::arcsin("0.19866933079506121545941262711838975037020672954021"), "0.2");
    CHECK(CMath::arcsin("0.29552020666133957510532074568502737367783211174262"), "0.3");
    CHECK(CMath::arcsin("0.38941834230865049166631175679570526459306018344396"), "0.4");
    CHECK(CMath::arcsin("0.47942553860420300027328793521557138808180336794060"), "0.5");
    CHECK(CMath::arcsin("0.56464247339503535720094544565865790710988808499415"), "0.6");
    CHECK(CMath::arcsin("0.64421768723769105367261435139872018306581384457369"), "0.7");
    CHECK(CMath::arcsin("0.71735609089952276162717461058138536619278523779142"), "0.8");
    CHECK_PRECISE(CMath::arcsin("0.0"), "0");
    CHECK_PRECISE(CMath::arcsin("0.1"), "0.10016742116155979634552317945269331856867597222963");
    CHECK_PRECISE(CMath::arcsin("0.2"), "0.20135792079033079145512555221762341024003808140223");
    CHECK_PRECISE(CMath::arcsin("0.3"), "0.30469265401539750797200296122752916695456003170678");
    CHECK_PRECISE(CMath::arcsin("0.4"), "0.41151684606748801938473789761733560485570113512703");

    CHECK(CMath::arccos("NaN"), "NaN");
    CHECK(CMath::arccos("-1"), "3.14159265358979323846");
    CHECK(CMath::arccos("0"), "1.57079632679489661923");
    CHECK(CMath::arccos("1"), "0");
    CHECK_PRECISE(CMath::arccos("0.1"), "1.47062890563333682288579851218705812352990872745792");
    CHECK_PRECISE(CMath::arccos("0.2"), "1.36943840600456582777619613942212803185854661828532");
    CHECK_PRECISE(CMath::arccos("0.3"), "1.26610367277949911125931873041222227514402466798078");
    CHECK_PRECISE(CMath::arccos("0.4"), "1.15927948072740859984658379402241583724288356456053");

    CHECK(CMath::sinh("NaN"), "NaN");
    CHECK_PRECISE(CMath::sinh("0.1"), "0.10016675001984402582372938352190502351492091687856");
    CHECK_PRECISE(CMath::sinh("0.2"), "0.20133600254109398762556824301031737297449484262574");
    CHECK_PRECISE(CMath::sinh("0.3"), "0.30452029344714261895843526700509522909802423268018");
    CHECK_PRECISE(CMath::sinh("0.4"), "0.41075232580281550854021001384469810435315092436331");
    CHECK_PRECISE(CMath::sinh("0.5"), "0.52109530549374736162242562641149155910592898261148");
    CHECK_PRECISE(CMath::sinh("0.6"), "0.63665358214824127112345437546514831902496342592790");
    CHECK_PRECISE(CMath::sinh("0.7"), "0.75858370183953350345987464759276815415493761421703");
    CHECK_PRECISE(CMath::sinh("0.8"), "0.88810598218762300657471757318975698055970959688815");
    CHECK_PRECISE(CMath::sinh("0.9"), "1.02651672570817527595833616197842235379403446513485");
    CHECK_PRECISE(CMath::sinh("1.0"), "1.17520119364380145688238185059560081515571798133410");

    CHECK(CMath::cosh("NaN"), "NaN");
    CHECK_PRECISE(CMath::cosh("0.1"), "1.00500416805580359898797844296834164470962627785896");
    CHECK_PRECISE(CMath::cosh("0.2"), "1.02006675561907584629550375162935679733308609889476");
    CHECK_PRECISE(CMath::cosh("0.3"), "1.04533851412886048502530904632291210128027546467919");
    CHECK_PRECISE(CMath::cosh("0.4"), "1.08107237183845480928464293899252417629013184957412");
    CHECK_PRECISE(CMath::cosh("0.5"), "1.12762596520638078522622516140267201254784711809867");
    CHECK_PRECISE(CMath::cosh("0.6"), "1.18546521824226770375191329269771619435727538261853");
    CHECK_PRECISE(CMath::cosh("0.7"), "1.25516900563094301816467474099029711586260477992884");
    CHECK_PRECISE(CMath::cosh("0.8"), "1.33743494630484459800481995820531977649392453816033");
    CHECK_PRECISE(CMath::cosh("0.9"), "1.43308638544877438784179040162404834162773784130523");
    CHECK_PRECISE(CMath::cosh("1.0"), "1.54308063481524377847790562075706168260152911236586");

    CHECK(CMath::tanh("NaN"), "NaN");
    CHECK_PRECISE(CMath::tanh("0.1"), "0.09966799462495581711830508367835218353896209577673");
    CHECK_PRECISE(CMath::tanh("0.2"), "0.19737532022490400073815731881101566838937268384235");
    CHECK_PRECISE(CMath::tanh("0.3"), "0.29131261245159090581822127282376592815359680491761");
    CHECK_PRECISE(CMath::tanh("0.4"), "0.37994896225522488526774812389687331051318437437140");
    CHECK_PRECISE(CMath::tanh("0.5"), "0.46211715726000975850231848364367254873028928033011");
    CHECK_PRECISE(CMath::tanh("0.6"), "0.53704956699803528586182530492689670598284198771923");
    CHECK_PRECISE(CMath::tanh("0.7"), "0.60436777711716349630868718310382647501556664741686");
    CHECK_PRECISE(CMath::tanh("0.8"), "0.66403677026784896368484465640024285007465529270892");
    CHECK_PRECISE(CMath::tanh("0.9"), "0.71629787019902442081144378305809486317486516460076");
    CHECK_PRECISE(CMath::tanh("1.0"), "0.76159415595576488811945828260479359041276859725794");

    CHECK(CMath::arcosh("NaN"), "NaN");
    CHECK_PRECISE(CMath::arcosh("1.00500416805580359898797844296834164470962627785896"), "0.10000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.02006675561907584629550375162935679733308609889476"), "0.20000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.04533851412886048502530904632291210128027546467919"), "0.30000000000000000000000000000000000000000000000001");
    CHECK_PRECISE(CMath::arcosh("1.08107237183845480928464293899252417629013184957412"), "0.40000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.12762596520638078522622516140267201254784711809867"), "0.50000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.18546521824226770375191329269771619435727538261853"), "0.60000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.25516900563094301816467474099029711586260477992884"), "0.70000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.33743494630484459800481995820531977649392453816033"), "0.79999999999999999999999999999999999999999999999999");
    CHECK_PRECISE(CMath::arcosh("1.43308638544877438784179040162404834162773784130523"), "0.90000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::arcosh("1.54308063481524377847790562075706168260152911236586"), "1.00000000000000000000000000000000000000000000000000");

    CHECK(CMath::artanh("NaN"), "NaN");
    CHECK_PRECISE(CMath::artanh("0.09966799462495581711830508367835218353896209577673"), "0.10000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.19737532022490400073815731881101566838937268384235"), "0.20000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.29131261245159090581822127282376592815359680491761"), "0.30000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.37994896225522488526774812389687331051318437437140"), "0.40000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.46211715726000975850231848364367254873028928033011"), "0.50000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.53704956699803528586182530492689670598284198771923"), "0.60000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.60436777711716349630868718310382647501556664741686"), "0.70000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.66403677026784896368484465640024285007465529270892"), "0.80000000000000000000000000000000000000000000000001");
    CHECK_PRECISE(CMath::artanh("0.71629787019902442081144378305809486317486516460076"), "0.90000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::artanh("0.76159415595576488811945828260479359041276859725794"), "1.00000000000000000000000000000000000000000000000001");

    CHECK(CMath::decodeIeee754("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::decodeIeee754("1", "-1", "1"), "NaN");
    CHECK(CMath::decodeIeee754("1", "1", "0"), "NaN");
    CHECK(CMath::decodeIeee754("1", "1.5", "1"), "NaN");
    CHECK(CMath::decodeIeee754("0", "5", "10"), "0");
    CHECK(CMath::decodeIeee754("0x7ff00000", "8", "23"), "NaN");
    CHECK(CMath::decodeIeee754("0xffc0feed", "8", "23"), "NaN");
    CHECK(CMath::decodeIeee754("0x7fffffff", "8", "23"), "NaN");
    CHECK(CMath::decodeIeee754("0x8000", "5", "10"), "0");
    CHECK_PRECISE(CMath::decodeIeee754("0x00800000", "8", "23"), "0.00000000000000000000000000000000000001175494350822");
    CHECK_PRECISE(CMath::decodeIeee754("0x006f6eed", "8", "23"), "0.00000000000000000000000000000000000001023353274603");
    CHECK(CMath::decodeIeee754("0x41200000", "8", "23"), "10");
    CHECK(CMath::decodeIeee754("0xc1200000", "8", "23"), "-10");
    CHECK(CMath::decodeIeee754("0x3fc00000", "8", "23"), "1.5");
    CHECK_PRECISE(CMath::decodeIeee754("0x3dcccccd", "8", "23"), "0.10000000149011611938476562500000000000000000000000");
    CHECK(CMath::decodeIeee754("0x7f7fffff", "8", "23"), "340282346638528859811704183484516925440");
    CHECK(CMath::decodeIeee754("0x418100b9", "8", "23"), "16.1253528594970703125");
    CHECK(CMath::decodeIeee754("0x4024000000000000", "11", "52"), "10");
    CHECK(CMath::decodeIeee754("0x01", "4", "3", "-2"), "1");
    CHECK(CMath::decodeIeee754("0x07", "4", "3", "-2"), "7");
    CHECK(CMath::decodeIeee754("0x08", "4", "3", "-2"), "8");
    CHECK(CMath::decodeIeee754("0xf1", "4", "3", "-2"), "-73728");
    CHECK(CMath::decodeIeee754("0x77", "4", "3", "-2"), "122880");
    CHECK(CMath::decodeIeee754("0x5", "2", "1"), "3");
    CHECK_PRECISE(CMath::decodeIeee754("0x3ffd5555555555555555555555555555", "15", "112"), "0.33333333333333333333333333333333331728391713010637");

    CHECK(CMath::encodeIeee754("NaN", "NaN", "NaN"), "NaN");
    CHECK(CMath::encodeIeee754("1", "NaN", "NaN"), "NaN");
    CHECK(CMath::encodeIeee754("1", "-1", "1"), "NaN");
    CHECK(CMath::encodeIeee754("1", "1", "0"), "NaN");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("NaN", "5", "10"), "0x7FFF");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("NaN", "11", "52"), "0x7FFFFFFFFFFFFFFF");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("0", "5", "10"), "0");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("1.17549435E-38", "8", "23"), "0x800000");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("10", "8", "23"), "0x41200000");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("-10", "8", "23"), "0xC1200000");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("1.5", "8", "23"), "0x3FC00000");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("0.999755859375", "5", "10"), "0x3C00");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("340282346638528859811704183484516925440","8", "23"), "0x7F7FFFFF");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("9999999999999999999999999999999999", "5", "10"), "0x7C00");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("-0.1", "8", "23"), "0xBDCCCCCD");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("-0.1", "11", "52"), "0xBFB999999999999A");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("16.1253528594970703125", "8", "23"), "0x418100B9");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("1", "4", "3", "-2"), "0x1");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("7", "4", "3", "-2"), "0x7");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("8", "4", "3", "-2"), "0x8");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("-73728", "4", "3", "-2"), "0xF1");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("122880", "4", "3", "-2"), "0x77");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("3", "2", "1"), "0x5");
    CHECK_FORMAT(Format::Hexadecimal() + Format::Fixed(), CMath::encodeIeee754("1.5", "2", "1"), "0x3");
}

// Compares with a reference value of 80 digits per part, read with all its
// digits. The error is measured against the modulus, and each part that is
// not tiny next to it must also keep its own digits.
static void check_close(const char* file, int line, const char* msg, const CNumber& n, const char* re,
                        const char* im, const char* tolerance = "1e-78")
{
    ++cmath_total_tests;
    const HMath::ScopedExtraPrecision extra(16);
    const CNumber target(HMath::parseAllDigits(QString::fromLatin1(re)), HMath::parseAllDigits(QString::fromLatin1(im)));
    const HNumber modulus = CMath::abs(target).real;
    const CNumber difference = n - target;
    const auto partClose = [&](const HNumber& part, const HNumber& wanted) {
        return HMath::abs(part - wanted) <= HMath::max(HMath::abs(wanted) * HNumber("1e-72"),
                                                      modulus * HNumber(tolerance));
    };
    const bool close = !n.isNan() && CMath::abs(difference).real <= modulus * HNumber(tolerance)
        && partClose(n.real, target.real) && partClose(n.imag, target.imag);
    const string expected = string(re) + " " + im;
    const string result = close ? expected
                                : HMath::formatAllDigits(n.real).toStdString() + " " + HMath::formatAllDigits(n.imag).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected.c_str(), cmath_failed_tests, cmath_new_failed_tests);
}

static void check_true(const char* file, int line, const char* msg, bool condition)
{
    ++cmath_total_tests;
    DisplayErrorOnMismatch(file, line, msg, condition ? "true" : "false", "true", cmath_failed_tests,
                           cmath_new_failed_tests);
}
#define CHECK_TRUE(x) check_true(__FILE__,__LINE__,#x,x)

// The formulas for complex numbers, which the shortcuts for real ones skip.
static CNumber complexSin(const CNumber& x)
{
    return CNumber(HMath::sin(x.real) * HMath::cosh(x.imag), HMath::cos(x.real) * HMath::sinh(x.imag));
}

static CNumber complexCos(const CNumber& x)
{
    return CNumber(HMath::cos(x.real) * HMath::cosh(x.imag), -HMath::sin(x.real) * HMath::sinh(x.imag));
}

static CNumber complexAbs(const CNumber& x)
{
    return CNumber(HMath::sqrt(x.real * x.real + x.imag * x.imag));
}

static string allDigits(const CNumber& n)
{
    const auto part = [](const HNumber& value) {
        return value.isNan() ? string("NaN") : HMath::formatAllDigits(value).toStdString();
    };
    return part(n.real) + " " + part(n.imag);
}

void test_real_shortcuts()
{
    // Digits from an independent implementation at 200 digits.
    CHECK_PRECISE(CMath::sin("1e-30"), "0.00000000000000000000000000000100000000000000000000");
    CHECK_PRECISE(CMath::cos("1e-30"), "1.00000000000000000000000000000000000000000000000000");
    CHECK_PRECISE(CMath::sin("-0.001"), "-0.00099999983333334166666646825397100970015131473481");
    CHECK_PRECISE(CMath::cos("-0.001"), "0.99999950000004166666527777780257936480379188921290");
    CHECK_PRECISE(CMath::sin("1e15"), "0.85827279317023583552388639084840664660020340822073");
    CHECK_PRECISE(CMath::cos("1e15"), "-0.51319373778697025223453613642316492958815677124475");
    CHECK_PRECISE(CMath::sin("-98765432109876543210"), "0.98297041342706670384162508742743821979930615869371");
    CHECK_PRECISE(CMath::cos("-98765432109876543210"), "-0.18376388743989272254729414153162442436384198884182");
    CHECK_PRECISE(CMath::sin("1e25"), "-0.74478984874482979990229695981280644041768907443071");
    CHECK_PRECISE(CMath::cos("-1e24"), "0.08392315906428226636249583357955158997743743268666");
    CHECK_PRECISE(CMath::sin("3.14159"), "0.00000265358979323534841747262980242114522253869903");
    CHECK_PRECISE(CMath::cos("1.5707963267948966"), "0.00000000000000001923132169163975144209858469968755");
    CHECK_PRECISE(CMath::sin("6.283185307179586"), "-0.00000000000000047692528676655900576839433879873213");
    CHECK(CMath::sin("1e50"), "-0.78967249342931008271");
    CHECK(CMath::cos("-1e60"), "-0.55718294824856670897");
    // Past the argument reduction, there is no value in either part.
    CHECK(CMath::sin("1e78"), "NaN");
    CHECK(CMath::cos("-1e78"), "NaN");

    // Around multiples of a quarter turn, around the largest arguments the
    // shortcuts take, and past those, at every precision that callers use.
    for (const int digits : {1, 8, 16, 32, 48, 70, 81, 98}) {
        const HMath::ScopedWorkingPrecision working(digits);
        vector<HNumber> values{HNumber(0), HNumber("NaN"), -HNumber(0)};
        for (int exponent = -90; exponent <= digits + 6; exponent += exponent < -30 ? 20 : exponent < digits - 8 ? 5 : 1) {
            for (const char* mantissa : {"1", "-1.5707963267948966", "3.1415926535897932384626433832795028842", "-9.87654321"})
                values.push_back(HMath::scaleByPowerOfTen(HNumber(mantissa), exponent));
        }
        for (int quarter = -5; quarter <= 5; ++quarter) {
            for (const char* offset : {"0", "1e-6", "-1e-13", "1e-28", "-1e-50", "1e-76"})
                values.push_back(HMath::pi() * HNumber(quarter) / HNumber(2) + HNumber(offset));
        }
        for (const HNumber& real : values) {
            for (const char* imag : {"0", "1e-60", "-0.5", "3"}) {
                const CNumber x(real, HNumber(imag));
                for (const auto& [name, result, expected] : {
                         make_tuple("sin", CMath::sin(x), complexSin(x)),
                         make_tuple("cos", CMath::cos(x), complexCos(x)),
                         make_tuple("abs", CMath::abs(x), complexAbs(x))}) {
                    ++cmath_total_tests;
                    const string message = string(name) + " at " + allDigits(x) + " with " + to_string(digits) + " digits";
                    DisplayErrorOnMismatch(__FILE__, __LINE__, message.c_str(), allDigits(result),
                                           allDigits(expected).c_str(), cmath_failed_tests, cmath_new_failed_tests);
                }
            }
        }
    }
}

void test_zeta_eta()
{
    // Values from an independent implementation at 260 digits, which uses other
    // algorithms: zeta from the alternating series, and Gamma from Spouge's
    // formula. They cover both sides of the critical strip, the reflection,
    // tiny imaginary parts and large real and imaginary parts.
    const struct {
        const char* function;
        const char* re;
        const char* im;
        const char* valueRe;
        const char* valueIm;
    } references[] = {
        {"zeta", "2", "3", "7.9802198514627572062229450072481268602522008160837612832480509978268958480399507e-1", "-1.1374430805293850021591336585731507557013780639966508896472440699235853255141286e-1"},
        {"zeta", "-2", "3", "1.3297115587929864827304741664446135061845908469553732973349836653938701774017582e-1", "1.2305330040458776493940783012579172658146062003597583278308473277006384054441385e-1"},
        {"zeta", "-2.5", "-1", "2.3593610586379648604285861769516359505157315728243774408404915930388439498737020e-2", "-1.4077996058383770387519333544852685914755413714693924687948499238384749720442949e-3"},
        {"zeta", "0.5", "1", "1.4393642707718906032438966648372157903562010555574604735050461461901733788691622e-1", "-7.2209974353167308912617513458032492501318439535370243312212014789401999261791524e-1"},
        {"zeta", "1", "1", "5.8215805975200364819946316791425920187798931682653464572110227468666617960639679e-1", "-9.2684856433080707653642431391750077405345489387394342768487141631043344586040802e-1"},
        {"zeta", "0", "10", "1.7564685929749629607966539734135521430782389993088205050562570905095003589480029e0", "-1.0151198543617116894340190783536602037800473402469877870638306708073025980440728e-1"},
        {"zeta", "-10", "1", "-1.3025747660385954060848248771821594481849388923879948755988606585081868517074591e-2", "-2.3012702406903519164066897598785926797014242150286467538409675624294720517777996e-2"},
        {"zeta", "3", "20", "9.8826148470410569331537478816507928437743567491477742726659111118082075158726006e-1", "-1.3204479027108086229620737946981629863822805671595718343852988200005614878220688e-1"},
        {"zeta", "0.25", "50", "-6.0436258871169960228799570473761629612982386199270565393773946023034234693519648e-1", "2.8572400370721698645050694801093796601084134988813056712810533152959642463486143e-1"},
        {"zeta", "1.5", "60", "6.0491058453227866197593960737735406853936543096106957780155821514845457902084051e-1", "9.4510328159323753148403532506054870641189916763045167347457588856192465525960251e-2"},
        {"zeta", "-1", "0.5", "-5.3889430282093246561379163811604914937331556181616520865732439120143493161083086e-2", "-7.5200426011838550800881235772104700146521911488032977882646758010861497435576321e-2"},
        {"zeta", "-3", "40", "-5.2480747262058217383524750508372555264965071258897667132660158559732429923641184e1", "-6.2581702789223217078737876931080948016835908919440030992506285896615064740124934e2"},
        {"zeta", "-0.4999", "30", "-3.7175277099104294048181661680478229475438816136629462019110446641267730026963998e0", "-3.6378877003748317923694489107087580896905680965976365397026325310524813902826341e-1"},
        {"zeta", "-0.25", "-80", "-6.0057604475541299747154255818471797950457711827736210766069564123874139466416630e0", "-6.4148663032474644781979917077110586328373761859667835603307222442121566732504717e0"},
        {"zeta", "0.5", "100", "2.6926198856813240904760964705215905770630302273071717661562022403038558459319470e0", "-2.0386029602598161770726853298321520991726471909499988710674808974864839640063727e-2"},
        {"zeta", "1", "1e-20", "5.7721566490153286060651209008240243104215982045808324242169146140416948740413262e-1", "-9.9999999999999999999999999999999999999999271841545163232751394136241250986808623e19"},
        {"zeta", "-2", "1e-30", "3.2881758093712597794974133104595454844547291581519060461487258876692950585916045e-62", "-3.0448457058393270780251530471154776647000483544973936252971875990297788039482341e-32"},
        {"zeta", "0.5", "1e-40", "-1.4603545088095868128894991525152980124672293310125814905428860878255305294745005e0", "-3.9226461392091517274715314467145995137303239715065052095682984852547208031503381e-40"},
        {"zeta", "400", "5", "1.0000000000000000000000000000000000000000000000000000000000000000000000000000000e0", "1.2334080096613623955213349181341466775962819762565711055681494136705884049739649e-121"},
        {"zeta", "-60.5", "2", "-6.8661933470076993891009203546855261518205829865610398471299527026978629769327574e34", "-9.6684410796093535863719856932613176888160218230396367448129401538798972498847029e34"},
        {"zeta", "-0.6", "1e-50", "-1.7459571193801337871813030097823570715868773641085038860063120754768719660298308e-1", "-3.0670254935821580666336055722182756325937615784514757543184698367714507632995105e-51"},
        {"eta", "2", "3", "1.0420105395745811746616372119498779996838054912588821313275649141493081714033299e0", "2.0705749899589491746561021932712457518453754278094033315799687872587161505959088e-1"},
        {"eta", "-2", "3", "-2.0878218203158581090638923206825687330974923011800336906619401941246867212107807e-1", "1.5315649298746572064082795941003108878826633639769478209584378174945673511414917e0"},
        {"eta", "0.7", "2", "7.9256590511590494133675024947195022887232418324179735260809707327397465504357868e-1", "3.4789983751904982217409437944866354991740940022607932333809219623710463901916215e-1"},
        {"eta", "70", "3", "1.0000000000000000000004125003171455536554950113674442154129213988576221235007588e0", "7.3980288056271390399730655667753200639818397523404836570101982044554420479564374e-22"},
        {"eta", "2", "100", "6.1256528990163149943629973109526910145414808980690459888451806119684298449390487e-1", "9.0617969995293031024893165387314589301862058429774325168995336648404843196199794e-2"},
        {"eta", "0.4", "3", "9.8716214737684287894749579887370586536634048782885097680069659798865930404009960e-1", "5.5601587212189410742139089807403155364662961687360868476604576272285108655699981e-1"},
        {"eta", "1.1", "0.3", "7.1170964316875954310815370416034851074761144908153056505877474461379584910417035e-1", "4.5964098913004258613659162151429850173916307125814428822912024447123981934459398e-2"},
        {"eta", "0.5", "-1", "6.3986191393674743113643131377593235163275874915340904848016590045267753928856765e-1", "-1.9351446604549376608100296630404819103749090064111211820725929627868945974333539e-1"},
        {"eta", "-3", "-40", "4.4514192426037584197135580307462045053519429385999955744311537949122365611524820e3", "9.6081100133691440595009184364248716953600063039629756305934945009545117604314081e3"},
        {"eta", "1", "1e-20", "6.9314718055994530941723212145817656807550340298988319905063731986336303202235615e-1", "1.5986890374243097175694787032491657049622186685728820111932894344040096330021264e-21"},
        {"eta", "0.99999999999999999999", "1e-25", "6.9314718055994530941563343242075225835792738702737847034872327180986365058250454e-1", "1.5986890374243097175760159625050555648768456844785236216768011257471496810657842e-26"},
        {"eta", "0.5", "64", "8.6226625480472958510138710401160018589127031274361991985150919111917369551347218e-1", "1.5819264096845852545266288429622170747614254690571671585459926868268854739322849e0"},
        {"eta", "0.5", "65", "2.1705375429094267331912820318347773804397579618329788001380448241081885622408022e-1", "-2.6673484610360392609887612710059695668602828143345178141669015141009215915409112e-1"},
        {"eta", "1.05", "9", "5.1673621893179824140855721691030903618167907140674273523341344478796294545470771e-2", "-5.3518120597235741615145932547831414014872020108218331658979229063724173792371778e-2"},
    };
    for (const auto& item : references) {
        const CNumber s(HNumber(item.re), HNumber(item.im));
        const bool zeta = QByteArray(item.function) == "zeta";
        const CNumber value = zeta ? CMath::zeta(s) : CMath::eta(s);
        const QByteArray label = QByteArray(item.function) + "(" + item.re + " + " + item.im + "i)";
        check_close(__FILE__, __LINE__, label.constData(), value, item.valueRe, item.valueIm);
    }

    // Real arguments give real results, with an exactly zero imaginary part.
    for (const char* s : {"0.5", "-0.5", "-10.5", "3", "-3", "-4", "2"}) {
        CHECK_TRUE(CMath::zeta(CNumber(s)).imag.isZero());
        CHECK_TRUE(CMath::eta(CNumber(s)).imag.isZero());
    }

    // Conjugate arguments give conjugate results.
    for (const char* s : {"2+3j", "-2+3j", "0.5+14j", "-10+1j", "0.25+50j", "0.7+2j", "70+3j", "-3+40j",
                          "1+1e-20j", "2+100j", "1.05+9j", "-0.4999+30j"}) {
        const CNumber x(s);
        for (const bool zeta : {true, false}) {
            const CNumber a = zeta ? CMath::zeta(x) : CMath::eta(x);
            const CNumber b = zeta ? CMath::zeta(CMath::conj(x)) : CMath::eta(CMath::conj(x));
            CHECK_TRUE(a.real == b.real && a.imag == -b.imag);
        }
    }

    // eta(s) = (1 - 2^(1-s)) zeta(s). For Re(s) >= 1/2 away from the zeros of
    // the factor, eta comes from an alternating series and zeta from
    // Euler–Maclaurin summation, so the identity compares two methods.
    for (const char* s : {"0.5+1j", "0.75", "1.5", "2+3j", "3-7j", "0.6+20j", "5+0.1j", "40+2j", "1.3-30j",
                          "0.5+60j", "-0.3+2j", "-5+3j", "0.2-10j"}) {
        const CNumber x(s);
        const HMath::ScopedExtraPrecision extra(16);
        const CNumber factor = CNumber(1) - CMath::exp((CNumber(1) - x) * CNumber(HMath::ln(HNumber(2))));
        const CNumber eta = CMath::eta(x);
        const CNumber difference = eta - factor * CMath::zeta(x);
        CHECK_TRUE(CMath::abs(difference).real <= CMath::abs(eta).real * HNumber("1e-77"));
    }

    // At the pole, zeta(1 + it) grows like 1/(it), and eta stays near ln(2).
    const CNumber nearPole(HNumber(1), HNumber("1e-30"));
    check_close(__FILE__, __LINE__, "zeta(1 + 1e-30i)", CMath::zeta(nearPole),
                "5.7721566490153286060651209008240243104215933593992359880576723973004932321382391e-1",
                "-9.9999999999999999999999999999999999999999999999999999999999992718415451632327514e29");
    check_close(__FILE__, __LINE__, "eta(1 + 1e-30i)", CMath::eta(nearPole),
                "6.9314718055994530941723212145817656807550013436025525412068004217968990141899429e-1",
                "1.5986890374243097175694787032491657049622202375645874267082452807066529676851405e-31");

    // At the zeros 1 + 2 pi i k / ln(2) of the factor, eta is zero. Close to
    // them, the factor comes from a reduced argument, so its tiny result has
    // the absolute error of the working precision: it is neither noise nor
    // rounded to zero.
    const HNumber zeroHeight("9.0647202836543876192553658914333336203437229354475");
    const CNumber small = CMath::eta(CNumber(HNumber(1), zeroHeight));
    CHECK_TRUE(!small.real.isZero() && !small.imag.isZero());
    {
        const HMath::ScopedExtraPrecision extra(16);
        const CNumber reference(
            HMath::parseAllDigits(QStringLiteral("6.9438560552845900352983549283413306392011430171796721442591704308119696795854596e-51")),
            HMath::parseAllDigits(QStringLiteral("-8.5094535750127479724197158156683587812577460503169109352631464754555368138155577e-50")));
        CHECK_TRUE(CMath::abs(small - reference).real < HNumber("1e-94"));
    }
    check_close(__FILE__, __LINE__, "eta near a zero of 1 - 2^(1-s)",
                CMath::eta(CNumber(HNumber(1), zeroHeight + HNumber("1e-30"))) / CNumber(HNumber("1e-30")),
                "-7.6165186461417080825103535504591299312683742566618830731768414199000511238969093e-2",
                "9.3337781351669325063515041390294177633117064978222817363794013301892418284453865e-1", "1e-60");

    // The cost of Euler–Maclaurin summation grows with the imaginary part.
    CHECK_TRUE(CMath::zeta(CNumber(HNumber("0.5"), HNumber("1e6"))).error() == TooExpensive);
    CHECK_TRUE(CMath::eta(CNumber(HNumber("0.5"), HNumber("1e6"))).error() == TooExpensive);
    CHECK_TRUE(CMath::zeta(CNumber(1)).error() == ZeroDivide);
    CHECK(CMath::zeta(CNumber("1e9+3j")).real, "1");
}

void test_branches()
{
    /* Test behavior of complex functions relative to branch cuts */

    /* artanh */
    /* Branch cuts: ]-inf;-1], [1;+inf[ */
    CHECK(CMath::artanh("1.5-0.0000001j"),  "0.8047189562170405873-1.57079624679489661923j");
    CHECK(CMath::artanh("1.5"),             "0.8047189562170501873-1.57079632679489661923j");
    CHECK(CMath::artanh("1.5+0.0000001j"),  "0.8047189562170405873+1.57079624679489661923j");
    CHECK(CMath::artanh("-1.5-0.0000001j"), "-0.8047189562170405873-1.57079624679489661923j");
    CHECK(CMath::artanh("-1.5"),            "-0.8047189562170501873+1.57079632679489661923j");
    CHECK(CMath::artanh("-1.5+0.0000001j"), "-0.8047189562170405873+1.57079624679489661923j");

    /* arcosh */
    /* Branch cut: ]-inf;-1] */
    CHECK(CMath::arcosh("-1.5-0.0000001j"), "0.96242365011921226156-3.14159256414707413847j");
    CHECK(CMath::arcosh("-1.5"),            "0.962423650119206895+3.14159265358979323846j");
    CHECK(CMath::arcosh("-1.5+0.0000001j"), "0.96242365011921226156+3.14159256414707413847j");
    CHECK(CMath::arcosh("1.5-0.0000001j"),  "0.96242365011921226156-0.00000008944271909999j");
    CHECK(CMath::arcosh("1.5"),             "0.962423650119206895");
    CHECK(CMath::arcosh("1.5+0.0000001j"),  "0.96242365011921226156+0.00000008944271909999j");
    /* On [-1;1], arcosh(x) = i*arccos(x) with no rounding noise in the real
       part, which used to show as "0+1.047...j" for arcosh(0.5). */
    CHECK(CMath::arcosh("0.5"),             "1.04719755119659774615j");
    CHECK(CMath::arcosh("-0.5"),            "2.09439510239319549231j");
    CHECK(CMath::arcosh("0"),               "1.57079632679489661923j");
    CHECK(CMath::arcosh("-1"),              "3.14159265358979323846j");
    CHECK(CMath::arcosh("1"),               "0");

    /* arsinh */
    /* Branch cuts: ]-j*inf;-j], ]j;j*inf] */
    CHECK(CMath::arsinh("-0.0000001+1.5j"), "-0.96242365011921226156+1.57079623735217751924j");
    CHECK(CMath::arsinh("1.5j"),            "0.962423650119206895+1.57079632679489661923j");
    CHECK(CMath::arsinh("0.0000001+1.5j"),  "0.96242365011921226156+1.57079623735217751924j");
    CHECK(CMath::arsinh("-0.0000001-1.5j"), "-0.96242365011921226156-1.57079623735217751924j");
    CHECK(CMath::arsinh("-1.5j"),           "-0.962423650119206895-1.57079632679489661923j");
    CHECK(CMath::arsinh("0.0000001+1.5j"),  "0.96242365011921226156+1.57079623735217751924j");
}

int main(int, char**)
{
    cmath_total_tests  = 0;
    cmath_failed_tests = 0;

    floatmath_init();
    PI = CMath::pi();

    test_create();
    test_format();
    test_op();
    test_functions();
    test_real_shortcuts();
    test_branches();
    test_zeta_eta();

    if (!cmath_failed_tests)
        return 0;
    cout << cmath_total_tests  << " total, "
         << cmath_failed_tests << " failed, "
         << cmath_new_failed_tests << " new" << endl;
    return cmath_new_failed_tests;
}
