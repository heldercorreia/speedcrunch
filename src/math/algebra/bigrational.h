// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_BIGRATIONAL_H
#define MATH_ALGEBRA_BIGRATIONAL_H

#include "math/algebra/bigint.h"

#include <string>
#include <utility>

namespace Algebra {

// An exact rational number in lowest terms with a positive denominator.
class BigRational {
public:
    BigRational() : m_den(1) {}
    BigRational(int value) : m_num(value), m_den(1) {}
    BigRational(long long value) : m_num(value), m_den(1) {}
    BigRational(BigInt value) : m_num(std::move(value)), m_den(1) {}
    BigRational(BigInt numerator, BigInt denominator)
        : m_num(std::move(numerator)), m_den(std::move(denominator))
    {
        normalize();
    }

    const BigInt& numerator() const { return m_num; }
    const BigInt& denominator() const { return m_den; }
    bool isZero() const { return m_num.isZero(); }
    bool isOne() const { return m_num.isOne() && m_den.isOne(); }
    bool isInteger() const { return m_den.isOne(); }
    bool isNegative() const { return m_num.isNegative(); }
    int sign() const { return m_num.sign(); }

    BigRational operator-() const { return BigRational(-m_num, m_den, true); }
    BigRational abs() const { return BigRational(m_num.abs(), m_den, true); }
    BigRational inverse() const;

    BigRational& operator+=(const BigRational& other);
    BigRational& operator-=(const BigRational& other);
    BigRational& operator*=(const BigRational& other);
    BigRational& operator/=(const BigRational& other);
    friend BigRational operator+(BigRational a, const BigRational& b) { return a += b; }
    friend BigRational operator-(BigRational a, const BigRational& b) { return a -= b; }
    friend BigRational operator*(BigRational a, const BigRational& b) { return a *= b; }
    friend BigRational operator/(BigRational a, const BigRational& b) { return a /= b; }

    friend bool operator==(const BigRational& a, const BigRational& b)
    {
        return a.m_num == b.m_num && a.m_den == b.m_den;
    }
    friend bool operator!=(const BigRational& a, const BigRational& b) { return !(a == b); }
    friend int compare(const BigRational& a, const BigRational& b)
    {
        return compare(a.m_num * b.m_den, b.m_num * a.m_den);
    }
    friend bool operator<(const BigRational& a, const BigRational& b) { return compare(a, b) < 0; }
    friend bool operator>(const BigRational& a, const BigRational& b) { return compare(a, b) > 0; }
    friend bool operator<=(const BigRational& a, const BigRational& b) { return compare(a, b) <= 0; }
    friend bool operator>=(const BigRational& a, const BigRational& b) { return compare(a, b) >= 0; }

    // Integer powers, also negative ones for nonzero values.
    friend BigRational pow(const BigRational& base, int exponent);
    BigInt floor() const;
    double toDouble() const;
    // "p" or "p/q".
    std::string toString() const;
    std::size_t hash() const { return m_num.hash() * 31 + m_den.hash(); }

private:
    BigRational(BigInt numerator, BigInt denominator, bool)
        : m_num(std::move(numerator)), m_den(std::move(denominator))
    {
    }
    void normalize();

    BigInt m_num;
    BigInt m_den;
};

} // namespace Algebra

#endif // MATH_ALGEBRA_BIGRATIONAL_H
