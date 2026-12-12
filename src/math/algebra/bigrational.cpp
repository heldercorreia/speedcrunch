// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/bigrational.h"

#include <cmath>
#include <stdexcept>

namespace Algebra {

void BigRational::normalize()
{
    if (m_den.isZero())
        throw std::domain_error("zero denominator");
    if (m_den.isNegative()) {
        m_num = -m_num;
        m_den = -m_den;
    }
    if (m_num.isZero()) {
        m_den = 1;
        return;
    }
    if (m_den.isOne())
        return;
    const BigInt g = gcd(m_num, m_den);
    if (!g.isOne()) {
        m_num /= g;
        m_den /= g;
    }
}

BigRational BigRational::inverse() const
{
    if (m_num.isZero())
        throw std::domain_error("inverse of zero");
    return m_num.isNegative() ? BigRational(-m_den, -m_num, true) : BigRational(m_den, m_num, true);
}

BigRational& BigRational::operator+=(const BigRational& other)
{
    if (m_den == other.m_den) {
        m_num += other.m_num;
    } else {
        m_num = m_num * other.m_den + other.m_num * m_den;
        m_den *= other.m_den;
    }
    normalize();
    return *this;
}

BigRational& BigRational::operator-=(const BigRational& other)
{
    if (m_den == other.m_den) {
        m_num -= other.m_num;
    } else {
        m_num = m_num * other.m_den - other.m_num * m_den;
        m_den *= other.m_den;
    }
    normalize();
    return *this;
}

BigRational& BigRational::operator*=(const BigRational& other)
{
    if (m_den.isOne() && other.m_den.isOne()) {
        m_num *= other.m_num;
        return *this;
    }
    // Cross-cancel first to keep the numbers small.
    const BigInt g1 = gcd(m_num, other.m_den);
    const BigInt g2 = gcd(other.m_num, m_den);
    m_num = (m_num / g1) * (other.m_num / g2);
    m_den = (m_den / g2) * (other.m_den / g1);
    if (m_num.isZero())
        m_den = 1;
    return *this;
}

BigRational& BigRational::operator/=(const BigRational& other)
{
    return *this *= other.inverse();
}

BigRational pow(const BigRational& base, int exponent)
{
    if (exponent < 0)
        return pow(base.inverse(), -exponent);
    return BigRational(pow(base.m_num, unsigned(exponent)), pow(base.m_den, unsigned(exponent)), true);
}

BigInt BigRational::floor() const
{
    BigInt q;
    BigInt::floorDivMod(m_num, m_den, &q, nullptr);
    return q;
}

double BigRational::toDouble() const
{
    if (m_num.isZero())
        return 0.0;
    const double log2 = m_num.log2Abs() - m_den.log2Abs();
    const double value = std::exp2(log2);
    return m_num.isNegative() ? -value : value;
}

std::string BigRational::toString() const
{
    if (m_den.isOne())
        return m_num.toString();
    return m_num.toString() + "/" + m_den.toString();
}

} // namespace Algebra
