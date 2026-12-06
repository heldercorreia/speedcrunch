// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_EXACTINTEGER_H
#define MATH_EXACTINTEGER_H

#include "math/floatnum/floatcommon.h"
#include "math/hmath.h"

#include <QByteArray>
#include <QString>

#include <functional>
#include <limits>

namespace Exact {

// An exact integer. HNumber rounds to its working precision, which is too
// short for large coefficients.
class Integer {
public:
    Integer(int value = 0) : m_small(value) {}

    Integer(const Integer& other) : m_small(other.m_small)
    {
        if (!other.isSmall()) {
            float_create(&m_value);
            float_copy(&m_value, &other.m_value, EXACT);
            m_storage = Storage::Decimal;
        }
    }

    Integer& operator=(const Integer& other)
    {
        if (this == &other)
            return *this;
        if (other.isSmall()) {
            if (m_storage != Storage::Small)
                float_free(&m_value);
            m_storage = Storage::Small;
            m_small = other.m_small;
        } else {
            if (m_storage == Storage::Small)
                float_create(&m_value);
            float_copy(&m_value, &other.m_value, EXACT);
            m_storage = Storage::Decimal;
        }
        return *this;
    }

    ~Integer()
    {
        if (m_storage != Storage::Small)
            float_free(&m_value);
    }

    // Decimal digits with an optional leading minus sign.
    static Integer fromDigits(const QString& digits)
    {
        bool fits = false;
        const int small = digits.toInt(&fits);
        if (fits)
            return small;
        Integer result(Decimal{});
        float_setscientific(&result.m_value, digits.toLatin1().constData(), NULLTERMINATED);
        return result;
    }

    bool isValid() const { return isSmall() || !float_isnan(&m_value); }
    bool isZero() const { return isSmall() ? m_small == 0 : float_iszero(&m_value); }
    bool isNegative() const { return isSmall() ? m_small < 0 : float_getsign(&m_value) < 0; }
    bool isPositive() const { return isSmall() ? m_small > 0 : float_getsign(&m_value) > 0; }

    // The number of decimal digits, or 0 for zero.
    int digits() const
    {
        if (!isSmall())
            return isZero() ? 0 : float_getexponent(&m_value) + 1;
        int count = 0;
        for (int value = m_small; value; value /= 10)
            ++count;
        return count;
    }

    // Only for values that fit, such as small exponents.
    int toInt() const { return isSmall() ? m_small : float_asinteger(&m_value); }

    QString toString() const
    {
        if (isSmall())
            return QString::number(m_small);
        if (!isValid())
            return QStringLiteral("NaN");
        if (isZero())
            return QStringLiteral("0");
        const int length = float_getlength(&m_value);
        QByteArray significand(length, '0');
        float_getsignificand(significand.data(), length, &m_value);
        return (isNegative() ? QStringLiteral("-") : QString()) + QString::fromLatin1(significand)
            + QString(digits() - length, QLatin1Char('0'));
    }

    HNumber toHNumber() const
    {
        if (!isValid())
            return HMath::nan();
        if (digits() <= DECPRECISION)
            return HNumber(toString().toLatin1().constData());
        // A number result only shows the leading digits.
        const QString text = toString();
        const int sign = isNegative() ? 1 : 0;
        const QString scientific = text.left(sign + 1) + QLatin1Char('.')
            + text.mid(sign + 1, DECPRECISION - 1) + QStringLiteral("e%1").arg(digits() - 1);
        return HNumber(scientific.toLatin1().constData());
    }

    Integer operator-() const
    {
        if (isSmall() && m_small != std::numeric_limits<int>::min())
            return -m_small;
        Integer result(Decimal{});
        float_copy(&result.m_value, decimal(), EXACT);
        float_neg(&result.m_value);
        return result;
    }

    friend Integer abs(const Integer& value) { return value.isNegative() ? -value : value; }
    friend Integer operator+(const Integer& a, const Integer& b)
    {
        return apply(a, b, std::plus<qint64>{}, float_add);
    }
    friend Integer operator-(const Integer& a, const Integer& b)
    {
        return apply(a, b, std::minus<qint64>{}, float_sub);
    }
    friend Integer operator*(const Integer& a, const Integer& b)
    {
        return apply(a, b, std::multiplies<qint64>{}, float_mul);
    }

    // Truncates towards zero, like integer division in C++.
    static void divide(const Integer& dividend, const Integer& divisor, Integer& quotient,
                       Integer& remainder)
    {
        if (dividend.isSmall() && divisor.isSmall() && divisor.m_small != 0) {
            const qint64 value = qint64(dividend.m_small) / divisor.m_small;
            if (fitsInt(value)) {
                const int rest = dividend.m_small % divisor.m_small;
                quotient = int(value);
                remainder = rest;
                float_geterror();
                return;
            }
        }
        Integer q(Decimal{});
        Integer r(Decimal{});
        float_divmod(&q.m_value, &r.m_value, dividend.decimal(), divisor.decimal(), INTQUOT);
        float_geterror();
        quotient = q;
        remainder = r;
    }

    friend Integer operator/(const Integer& dividend, const Integer& divisor)
    {
        Integer quotient;
        Integer remainder;
        divide(dividend, divisor, quotient, remainder);
        return quotient;
    }

    friend Integer operator%(const Integer& dividend, const Integer& divisor)
    {
        Integer quotient;
        Integer remainder;
        divide(dividend, divisor, quotient, remainder);
        return remainder;
    }

    friend Integer gcd(Integer a, Integer b)
    {
        a = abs(a);
        b = abs(b);
        while (b.isValid() && !b.isZero()) {
            const Integer remainder = a % b;
            a = b;
            b = remainder;
        }
        return b.isValid() ? a : b;
    }

    friend Integer lcm(const Integer& a, const Integer& b)
    {
        if (a.isZero() || b.isZero())
            return 0;
        return abs(a) / gcd(a, b) * abs(b);
    }

    // The largest integer whose square is at most a non-negative value.
    friend Integer floorSqrt(const Integer& value)
    {
        if (value.isZero())
            return 0;
        // Newton's method falls to the root from any value above it.
        Integer root = fromDigits(QLatin1Char('1') + QString((value.digits() + 1) / 2, QLatin1Char('0')));
        for (;;) {
            const Integer next = (root + value / root) / 2;
            if (!next.isValid() || next >= root)
                return root;
            root = next;
        }
    }

    friend bool operator==(const Integer& a, const Integer& b)
    {
        return a.isSmall() && b.isSmall() ? a.m_small == b.m_small : float_cmp(a.decimal(), b.decimal()) == 0;
    }
    friend bool operator!=(const Integer& a, const Integer& b) { return !(a == b); }
    friend bool operator<(const Integer& a, const Integer& b)
    {
        return a.isSmall() && b.isSmall() ? a.m_small < b.m_small : float_cmp(a.decimal(), b.decimal()) < 0;
    }
    friend bool operator>(const Integer& a, const Integer& b) { return b < a; }
    friend bool operator<=(const Integer& a, const Integer& b) { return !(b < a); }
    friend bool operator>=(const Integer& a, const Integer& b) { return !(a < b); }

private:
    enum class Storage { Small, Cached, Decimal };
    struct Decimal {};

    explicit Integer(Decimal) : m_storage(Storage::Decimal) { float_create(&m_value); }

    bool isSmall() const { return m_storage != Storage::Decimal; }

    static bool fitsInt(qint64 value)
    {
        return value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
    }

    cfloatnum decimal() const
    {
        if (m_storage == Storage::Small) {
            float_create(&m_value);
            float_setinteger(&m_value, m_small);
            m_storage = Storage::Cached;
        }
        return &m_value;
    }

    template <typename SmallOperation>
    static Integer apply(const Integer& a, const Integer& b, SmallOperation small,
                         char (*decimalOperation)(floatnum, cfloatnum, cfloatnum, int))
    {
        static_assert(std::numeric_limits<int>::digits <= 31);
        if (a.isSmall() && b.isSmall()) {
            const qint64 value = small(a.m_small, b.m_small);
            if (fitsInt(value)) {
                float_geterror();
                return int(value);
            }
        }
        Integer result(Decimal{});
        decimalOperation(&result.m_value, a.decimal(), b.decimal(), EXACT);
        // HMath reads the shared error state, so leave it clean.
        float_geterror();
        return result;
    }

    // Keep common coefficients and exponents in an int. Materialize a decimal
    // operand only for mixed arithmetic or when the result does not fit.
    int m_small = 0;
    mutable Storage m_storage = Storage::Small;
    mutable floatstruct m_value;
};

} // namespace Exact

#endif // MATH_EXACTINTEGER_H
