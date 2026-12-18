// SPDX-FileCopyrightText: 2007-2010, 2015-2016, 2018, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef MATH_HMATH_H
#define MATH_HMATH_H

#include "base/errors.h"

#include <QJsonObject>
#include <QString>

#include <ostream>

class HMath;
class HNumberPrivate;
class CNumber;
class CMath;
class Rational;

class HNumber {
    friend class HMath;
    friend class CNumber;
    friend class CMath;
    friend HNumber operator-(const HNumber&);
    friend HNumber operator-(const HNumber&, const HNumber&);
    friend bool operator>(const HNumber&, const HNumber&);
    friend bool operator<(const HNumber&, const HNumber&);
    friend bool operator>=(const HNumber&, const HNumber&);
    friend bool operator<=(const HNumber&, const HNumber&);
    friend bool operator==(const HNumber&, const HNumber&);
    friend bool operator!=(const HNumber&, const HNumber&);

public:
    HNumber();
    HNumber(const HNumber&);
    HNumber(HNumber&&) noexcept;
    HNumber(int);
    HNumber(const char*);
    HNumber(const QJsonObject&);
    ~HNumber();

    bool isNan() const;
    bool isZero() const;
    bool isNearZero() const;
    bool isPositive() const;
    bool isNegative() const;
    bool isInteger() const;
    int decimalExponent() const;

    void serialize(QJsonObject&) const;
    static HNumber deSerialize(const QJsonObject&);

    int toInt() const;
    Error error() const;

    HNumber& operator=(const HNumber&);
    HNumber& operator=(HNumber&&) noexcept;
    HNumber operator+(const HNumber&) const;
    HNumber& operator+=(const HNumber&);
    HNumber& operator-=(const HNumber&);
    HNumber operator*(const HNumber&) const;
    HNumber& operator*=(const HNumber&);
    HNumber operator/(const HNumber&) const;
    HNumber& operator/=(const HNumber&);
    HNumber operator%(const HNumber&) const;
    HNumber operator&(const HNumber&) const;
    HNumber& operator&=(const HNumber&);
    HNumber operator|(const HNumber&) const;
    HNumber& operator|=(const HNumber&);
    HNumber operator^(const HNumber&) const;
    HNumber& operator^=(const HNumber&);
    HNumber operator~() const;
    HNumber operator>>(const HNumber&) const;
    HNumber operator<<(const HNumber&) const;

private:
    HNumberPrivate* d;

    int compare(const HNumber&) const;

public:
    struct Format {
        enum class Base {Null, Binary, Decimal, Octal, Hexadecimal};
        enum class RadixChar {Null, Point, Comma};
        enum class Mode {Null, General, Fixed, Scientific, Engineering, Sexagesimal};

        Base base;
        RadixChar radixChar;
        Mode mode;
        int precision;  // -1 means 'auto'
        // Display-only choice, applied after rounding to the requested precision.
        bool removeTrailingZeroes = false;
        bool keepLargeResultsInFixedPoint = false;
        // 0 disables integer-part padding. Positive values pad to at least this many bits.
        // -1 pads to the next multiple of 8 bits.
        int paddedBits;
        // Keeps exponent selection automatic when set to ForcedExponentNull.
        int forcedExponent;
        static const int PrecisionNull = -1000;
        static const int PaddedBitsAutoByte = -1;
        static const int ForcedExponentNull = -2147483647 - 1;

        Format();
        Format(const Format&);
        Format operator+(const Format&) const;

        static Format Binary();
        static Format Octal();
        static Format Decimal();
        static Format Hexadecimal();

        static Format Precision(int);

        static Format Point();
        static Format Comma();

        static Format General();
        static Format Fixed();
        static Format Scientific();
        static Format Engineering();
        static Format ForcedExponent(int exponent);
        static Format Sexagesimal();
        static Format PadBits(int bits);
        static Format PadToByteBoundary();
    };
};

class HMath {
public:
    class ScopedWorkingPrecision {
    public:
        explicit ScopedWorkingPrecision(int significantDigits);
        ~ScopedWorkingPrecision();
        ScopedWorkingPrecision(const ScopedWorkingPrecision&) = delete;
        ScopedWorkingPrecision& operator=(const ScopedWorkingPrecision&) = delete;

    private:
        int m_previous;
    };

    class ScopedExtraPrecision {
    public:
        explicit ScopedExtraPrecision(int extraDigits);
        ~ScopedExtraPrecision();
        ScopedExtraPrecision(const ScopedExtraPrecision&) = delete;
        ScopedExtraPrecision& operator=(const ScopedExtraPrecision&) = delete;

    private:
        int m_previous;
    };

    // FORMAT
    static QString format(const HNumber&, HNumber::Format = HNumber::Format(), bool* rounded = nullptr);
    // The value that format() shows, with the same precision and rounding
    // mode, so callers can tell if a displayed number rounds up to a limit.
    static HNumber roundForDisplay(const HNumber&, HNumber::Format);
    // Every digit of the number in scientific form, such as 8.25e-1, so that
    // parseAllDigits() gives back exactly the same number. NaN gives "NaN".
    static QString formatAllDigits(const HNumber&);
    // PARSING
    static HNumber parse_str(const char*, const char** out);
    // Reads the text of formatAllDigits(). Other text gives NaN.
    static HNumber parseAllDigits(const QString&);
    // CONSTANTS
    static HNumber e();
    static HNumber phi();
    static HNumber pi();
    static HNumber nan(Error = Success);
    // GENERAL MATH
    static HNumber rad2deg(const HNumber&);
    static HNumber deg2rad(const HNumber&);
    static HNumber rad2gon(const HNumber&);
    static HNumber gon2rad(const HNumber&);
    static HNumber max(const HNumber&, const HNumber&);
    static HNumber min(const HNumber&, const HNumber&);
    static HNumber multiplyDivide(const HNumber&, const HNumber&, const HNumber& divisor,
                                  bool* exact = nullptr);
    static HNumber fromIntegerRatio(const char* numerator, const char* denominator);
    static HNumber abs(const HNumber&);
    static HNumber integer(const HNumber&);
    static HNumber frac(const HNumber&);
    static HNumber floor(const HNumber&);
    static HNumber ceil(const HNumber&);
    static HNumber gcd(const HNumber&, const HNumber&);
    static HNumber lcm(const HNumber&, const HNumber&);
    static HNumber idiv(const HNumber&, const HNumber&);
    static HNumber round(const HNumber&, int prec = 0);
    static HNumber roundHalfAwayFromZero(const HNumber&, int prec = 0);
    static HNumber trunc(const HNumber&, int prec = 0);
    static HNumber sqrt(const HNumber&);
    static int workingDigits();
    static int maxDecimalExponent();
    static HNumber scaleByPowerOfTen(const HNumber&, int exponent);
    static HNumber cbrt(const HNumber&);
    static HNumber raise(const HNumber&, int);
    static HNumber raise(const HNumber&, const HNumber&);
    static HNumber sgn(const HNumber&);
    // EXPONENTIAL FUNCTION AND RELATED
    static HNumber exp(const HNumber&);
    static HNumber expMinusOne(const HNumber&);
    static HNumber ln(const HNumber&);
    static HNumber lnOnePlus(const HNumber&);
    static HNumber lg(const HNumber&);
    static HNumber lb(const HNumber&);
    static HNumber log(const HNumber& base, const HNumber& x);
    static HNumber sinh(const HNumber&);
    static HNumber cosh(const HNumber&);
    static HNumber tanh(const HNumber&);
    static HNumber arsinh(const HNumber&);
    static HNumber arcosh(const HNumber&);
    static HNumber artanh(const HNumber&);
    // TRIGONOMETRY
    static HNumber sin(const HNumber&);
    static HNumber cos(const HNumber&);
    static HNumber tan(const HNumber&);
    static HNumber cot(const HNumber&);
    static HNumber sec(const HNumber&);
    static HNumber csc(const HNumber&);
    static HNumber arcsin(const HNumber&);
    static HNumber arccos(const HNumber&);
    static HNumber arctan(const HNumber&);
    static HNumber arctan2(const HNumber&, const HNumber&);
    // HIGHER MATH FUNCTIONS
    static HNumber factorial(const HNumber&, const HNumber& base = HNumber(1));
    static HNumber gamma(const HNumber&);
    static HNumber lnGamma(const HNumber&);
    static HNumber erf(const HNumber&);
    static HNumber erfc(const HNumber&);
    static HNumber erfi(const HNumber&);
    // Defined in zeta.cpp.
    static HNumber zeta(const HNumber&);
    static HNumber eta(const HNumber&);
    static HNumber sumInversePowers(const HNumber& offset, const HNumber& exponent,
                                    const HNumber& tolerance);
    // PROBABILITY
    static HNumber nCr(const HNumber& n, const HNumber& k);
    static HNumber nPr(const HNumber& n, const HNumber& r);
    static HNumber binomialPmf(const HNumber& k, const HNumber& n, const HNumber& p);
    static HNumber binomialCdf(const HNumber& k, const HNumber& n, const HNumber& p);
    static HNumber binomialMean(const HNumber& n, const HNumber& p);
    static HNumber binomialVariance(const HNumber& n, const HNumber& p);
    static HNumber hypergeometricPmf(const HNumber& k, const HNumber& N, const HNumber& M, const HNumber& n);
    static HNumber hypergeometricCdf(const HNumber& k, const HNumber& N, const HNumber& M, const HNumber& n);
    static HNumber hypergeometricMean(const HNumber& N, const HNumber& M, const HNumber& n);
    static HNumber hypergeometricVariance(const HNumber& N, const HNumber& M, const HNumber& n);
    static HNumber poissonPmf(const HNumber& k, const HNumber& l);
    static HNumber poissonCdf(const HNumber& k, const HNumber& l);
    static HNumber poissonMean(const HNumber& l);
    static HNumber poissonVariance(const HNumber& l);
    // LOGIC
    static HNumber mask(const HNumber&, const HNumber& bits);
    static HNumber sgnext(const HNumber&, const HNumber& bits);
    static HNumber ashr(const HNumber&, const HNumber& bits);
    // IEEE-754 CONVERSION
    static HNumber decodeIeee754(const HNumber&, const HNumber& exp_bits, const HNumber& significand_bits);
    static HNumber decodeIeee754(const HNumber&, const HNumber& exp_bits, const HNumber& significand_bits,
                                 const HNumber& exp_bias);
    static HNumber encodeIeee754(const HNumber&, const HNumber& exp_bits, const HNumber& significand_bits);
    static HNumber encodeIeee754(const HNumber&, const HNumber& exp_bits, const HNumber& significand_bits,
                                 const HNumber& exp_bias);
};

std::ostream& operator<<(std::ostream&, const HNumber&);

#endif // MATH_HMATH_H
