// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/bigint.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <utility>

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

namespace Algebra {

namespace {

constexpr int KaratsubaThreshold = 40;

#if defined(__SIZEOF_INT128__)
__extension__ using UInt128 = unsigned __int128;
#endif

int leadingZeros32(std::uint32_t value)
{
    if (value == 0)
        return 32;
    int count = 0;
    while (!(value & 0x80000000u)) {
        value <<= 1;
        ++count;
    }
    return count;
}

int trailingZeros32(std::uint32_t value)
{
    int count = 0;
    while (!(value & 1u)) {
        value >>= 1;
        ++count;
    }
    return count;
}

using Limbs = std::vector<BigInt::Limb>;

void trimLimbs(Limbs& limbs)
{
    while (!limbs.empty() && limbs.back() == 0)
        limbs.pop_back();
}

// result = a + b (magnitudes, any sizes), written at an offset.
void addInto(Limbs& result, std::size_t offset, const Limbs& value)
{
    if (result.size() < offset + value.size() + 1)
        result.resize(offset + value.size() + 1, 0);
    BigInt::DoubleLimb carry = 0;
    std::size_t i = 0;
    for (; i < value.size(); ++i) {
        const BigInt::DoubleLimb sum = BigInt::DoubleLimb(result[offset + i]) + value[i] + carry;
        result[offset + i] = BigInt::Limb(sum);
        carry = sum >> 32;
    }
    for (std::size_t k = offset + i; carry; ++k) {
        if (k >= result.size())
            result.push_back(0);
        const BigInt::DoubleLimb sum = BigInt::DoubleLimb(result[k]) + carry;
        result[k] = BigInt::Limb(sum);
        carry = sum >> 32;
    }
}

// a -= b in place, requires a >= b.
void subtractInPlace(Limbs& a, const Limbs& b)
{
    std::int64_t borrow = 0;
    std::size_t i = 0;
    for (; i < b.size(); ++i) {
        std::int64_t diff = std::int64_t(a[i]) - b[i] - borrow;
        borrow = diff < 0;
        a[i] = BigInt::Limb(diff + (borrow << 32));
    }
    for (; borrow && i < a.size(); ++i) {
        std::int64_t diff = std::int64_t(a[i]) - borrow;
        borrow = diff < 0;
        a[i] = BigInt::Limb(diff + (borrow << 32));
    }
    trimLimbs(a);
}

Limbs schoolbook(const BigInt::Limb* a, std::size_t na, const BigInt::Limb* b, std::size_t nb)
{
    Limbs result(na + nb, 0);
    for (std::size_t i = 0; i < na; ++i) {
        BigInt::DoubleLimb carry = 0;
        const BigInt::DoubleLimb ai = a[i];
        if (ai == 0)
            continue;
        for (std::size_t j = 0; j < nb; ++j) {
            const BigInt::DoubleLimb t = ai * b[j] + result[i + j] + carry;
            result[i + j] = BigInt::Limb(t);
            carry = t >> 32;
        }
        result[i + nb] = BigInt::Limb(carry);
    }
    trimLimbs(result);
    return result;
}

Limbs karatsuba(const BigInt::Limb* a, std::size_t na, const BigInt::Limb* b, std::size_t nb)
{
    while (na && a[na - 1] == 0)
        --na;
    while (nb && b[nb - 1] == 0)
        --nb;
    if (na == 0 || nb == 0)
        return {};
    if (na < KaratsubaThreshold || nb < KaratsubaThreshold)
        return schoolbook(a, na, b, nb);

    const std::size_t half = std::max(na, nb) / 2;
    const std::size_t aLow = std::min(half, na);
    const std::size_t bLow = std::min(half, nb);
    const Limbs low = karatsuba(a, aLow, b, bLow);
    const Limbs high = karatsuba(a + aLow, na - aLow, b + bLow, nb - bLow);

    Limbs aSum(a, a + aLow);
    addInto(aSum, 0, Limbs(a + aLow, a + na));
    trimLimbs(aSum);
    Limbs bSum(b, b + bLow);
    addInto(bSum, 0, Limbs(b + bLow, b + nb));
    trimLimbs(bSum);
    Limbs middle = karatsuba(aSum.data(), aSum.size(), bSum.data(), bSum.size());
    subtractInPlace(middle, low);
    subtractInPlace(middle, high);

    Limbs result(na + nb + 1, 0);
    addInto(result, 0, low);
    addInto(result, half, middle);
    addInto(result, 2 * half, high);
    trimLimbs(result);
    return result;
}

int digitValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

} // namespace

BigInt::BigInt(long long value)
{
    if (value == 0)
        return;
    m_negative = value < 0;
    // Avoid overflow for the most negative value.
    unsigned long long magnitude = m_negative ? 0ull - static_cast<unsigned long long>(value)
                                              : static_cast<unsigned long long>(value);
    while (magnitude) {
        m_limbs.push_back(Limb(magnitude));
        magnitude >>= 32;
    }
}

BigInt::BigInt(unsigned long long value)
{
    while (value) {
        m_limbs.push_back(Limb(value));
        value >>= 32;
    }
}

BigInt BigInt::fromLimbs(std::vector<Limb> limbs, bool negative)
{
    BigInt result;
    result.m_limbs = std::move(limbs);
    result.m_negative = negative;
    result.trim();
    return result;
}

BigInt BigInt::powerOfTwo(std::size_t exponent)
{
    BigInt result;
    result.m_limbs.assign(exponent / 32 + 1, 0);
    result.m_limbs.back() = Limb(1) << (exponent % 32);
    return result;
}

bool BigInt::fromString(std::string_view text, BigInt* out)
{
    *out = BigInt();
    std::size_t pos = 0;
    bool negative = false;
    if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) {
        negative = text[pos] == '-';
        ++pos;
    }
    unsigned base = 10;
    if (text.size() - pos > 2 && text[pos] == '0') {
        const char prefix = text[pos + 1];
        if (prefix == 'x' || prefix == 'X')
            base = 16;
        else if (prefix == 'b' || prefix == 'B')
            base = 2;
        else if (prefix == 'o' || prefix == 'O')
            base = 8;
        if (base != 10)
            pos += 2;
    }
    if (pos >= text.size())
        return false;

    BigInt result;
    if (base == 10) {
        // Nine digits at a time fit in one limb.
        while (pos < text.size()) {
            const std::size_t chunk = std::min<std::size_t>(9, text.size() - pos);
            Limb value = 0;
            Limb scale = 1;
            for (std::size_t i = 0; i < chunk; ++i) {
                const int digit = digitValue(text[pos + i]);
                if (digit < 0 || digit > 9)
                    return false;
                value = value * 10 + Limb(digit);
                scale *= 10;
            }
            result.mulSmallInPlace(scale, value);
            pos += chunk;
        }
    } else {
        for (; pos < text.size(); ++pos) {
            const int digit = digitValue(text[pos]);
            if (digit < 0 || unsigned(digit) >= base)
                return false;
            result.mulSmallInPlace(base, Limb(digit));
        }
    }
    result.m_negative = negative && !result.isZero();
    *out = std::move(result);
    return true;
}

BigInt BigInt::fromString(std::string_view text)
{
    BigInt result;
    if (!fromString(text, &result))
        throw std::invalid_argument("invalid integer");
    return result;
}

std::string BigInt::toString() const
{
    if (isZero())
        return "0";
    BigInt value = abs();
    std::vector<Limb> chunks;
    while (!value.isZero())
        chunks.push_back(value.divSmallInPlace(1000000000u));
    std::string text = m_negative ? "-" : "";
    text += std::to_string(chunks.back());
    for (std::size_t i = chunks.size() - 1; i-- > 0;) {
        const std::string part = std::to_string(chunks[i]);
        text.append(9 - part.size(), '0');
        text += part;
    }
    return text;
}

std::string BigInt::toHexString() const
{
    if (isZero())
        return "0x0";
    static const char digits[] = "0123456789abcdef";
    std::string text;
    for (std::size_t i = m_limbs.size(); i-- > 0;) {
        for (int shift = 28; shift >= 0; shift -= 4)
            text += digits[(m_limbs[i] >> shift) & 0xF];
    }
    const std::size_t first = text.find_first_not_of('0');
    return std::string(m_negative ? "-0x" : "0x") + text.substr(first);
}

void BigInt::trim()
{
    trimLimbs(m_limbs);
    if (m_limbs.empty())
        m_negative = false;
}

std::size_t BigInt::bitLength() const
{
    if (m_limbs.empty())
        return 0;
    return m_limbs.size() * 32 - std::size_t(leadingZeros32(m_limbs.back()));
}

bool BigInt::testBit(std::size_t bit) const
{
    const std::size_t limb = bit / 32;
    return limb < m_limbs.size() && ((m_limbs[limb] >> (bit % 32)) & 1u);
}

std::size_t BigInt::trailingZeros() const
{
    for (std::size_t i = 0; i < m_limbs.size(); ++i) {
        if (m_limbs[i])
            return i * 32 + std::size_t(trailingZeros32(m_limbs[i]));
    }
    return 0;
}

bool BigInt::fitsUInt64() const
{
    return m_limbs.size() <= 2;
}

bool BigInt::fitsInt64() const
{
    if (m_limbs.size() < 2)
        return true;
    if (m_limbs.size() > 2)
        return false;
    const std::uint64_t magnitude = magnitudeLow64();
    return m_negative ? magnitude <= (std::uint64_t(1) << 63)
                      : magnitude < (std::uint64_t(1) << 63);
}

std::uint64_t BigInt::magnitudeLow64() const
{
    std::uint64_t value = 0;
    if (!m_limbs.empty())
        value = m_limbs[0];
    if (m_limbs.size() > 1)
        value |= std::uint64_t(m_limbs[1]) << 32;
    return value;
}

long long BigInt::toInt64() const
{
    const std::uint64_t magnitude = magnitudeLow64();
    return m_negative ? static_cast<long long>(0ull - magnitude) : static_cast<long long>(magnitude);
}

double BigInt::toDouble() const
{
    if (isZero())
        return 0.0;
    const double value = std::exp2(log2Abs());
    return m_negative ? -value : value;
}

double BigInt::log2Abs() const
{
    if (isZero())
        return -std::numeric_limits<double>::infinity();
    const std::size_t n = m_limbs.size();
    double top = double(m_limbs[n - 1]);
    if (n > 1)
        top = top * 4294967296.0 + double(m_limbs[n - 2]);
    if (n > 2)
        top = top * 4294967296.0 + double(m_limbs[n - 3]);
    const std::size_t used = std::min<std::size_t>(n, 3);
    return std::log2(top) + double(32 * (n - used));
}

std::size_t BigInt::decimalDigits() const
{
    if (isZero())
        return 1;
    return toString().size() - (m_negative ? 1 : 0);
}

BigInt BigInt::abs() const
{
    BigInt result(*this);
    result.m_negative = false;
    return result;
}

BigInt BigInt::operator-() const
{
    BigInt result(*this);
    if (!result.isZero())
        result.m_negative = !result.m_negative;
    return result;
}

int BigInt::compareLimbs(const Limbs& a, const Limbs& b)
{
    if (a.size() != b.size())
        return a.size() < b.size() ? -1 : 1;
    for (std::size_t i = a.size(); i-- > 0;) {
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

int compareMagnitude(const BigInt& a, const BigInt& b)
{
    return BigInt::compareLimbs(a.m_limbs, b.m_limbs);
}

int compare(const BigInt& a, const BigInt& b)
{
    if (a.m_negative != b.m_negative)
        return a.m_negative ? -1 : 1;
    const int magnitude = BigInt::compareLimbs(a.m_limbs, b.m_limbs);
    return a.m_negative ? -magnitude : magnitude;
}

void BigInt::addMagnitudes(Limbs& result, const Limbs& a, const Limbs& b)
{
    const Limbs& longer = a.size() >= b.size() ? a : b;
    const Limbs& shorter = a.size() >= b.size() ? b : a;
    Limbs sum(longer.size() + 1, 0);
    DoubleLimb carry = 0;
    for (std::size_t i = 0; i < longer.size(); ++i) {
        const DoubleLimb t = DoubleLimb(longer[i]) + (i < shorter.size() ? shorter[i] : 0) + carry;
        sum[i] = Limb(t);
        carry = t >> 32;
    }
    sum[longer.size()] = Limb(carry);
    trimLimbs(sum);
    result = std::move(sum);
}

void BigInt::subtractMagnitudes(Limbs& result, const Limbs& a, const Limbs& b)
{
    Limbs difference(a);
    subtractInPlace(difference, b);
    result = std::move(difference);
}

BigInt& BigInt::operator+=(const BigInt& other)
{
    if (m_negative == other.m_negative) {
        addMagnitudes(m_limbs, m_limbs, other.m_limbs);
    } else if (compareLimbs(m_limbs, other.m_limbs) >= 0) {
        subtractMagnitudes(m_limbs, m_limbs, other.m_limbs);
    } else {
        subtractMagnitudes(m_limbs, other.m_limbs, m_limbs);
        m_negative = other.m_negative;
    }
    trim();
    return *this;
}

BigInt& BigInt::operator-=(const BigInt& other)
{
    if (m_negative != other.m_negative) {
        addMagnitudes(m_limbs, m_limbs, other.m_limbs);
    } else if (compareLimbs(m_limbs, other.m_limbs) >= 0) {
        subtractMagnitudes(m_limbs, m_limbs, other.m_limbs);
    } else {
        subtractMagnitudes(m_limbs, other.m_limbs, m_limbs);
        m_negative = !m_negative;
    }
    trim();
    return *this;
}

std::vector<BigInt::Limb> BigInt::multiplyMagnitudes(const Limbs& a, const Limbs& b)
{
    if (a.empty() || b.empty())
        return {};
    return karatsuba(a.data(), a.size(), b.data(), b.size());
}

BigInt operator*(const BigInt& a, const BigInt& b)
{
    BigInt result;
    result.m_limbs = BigInt::multiplyMagnitudes(a.m_limbs, b.m_limbs);
    result.m_negative = a.m_negative != b.m_negative;
    result.trim();
    return result;
}

BigInt& BigInt::operator*=(const BigInt& other)
{
    *this = *this * other;
    return *this;
}

void BigInt::mulSmallInPlace(Limb factor, Limb addend)
{
    DoubleLimb carry = addend;
    for (Limb& limb : m_limbs) {
        const DoubleLimb t = DoubleLimb(limb) * factor + carry;
        limb = Limb(t);
        carry = t >> 32;
    }
    if (carry)
        m_limbs.push_back(Limb(carry));
    trim();
}

BigInt::Limb BigInt::divSmallInPlace(Limb divisor)
{
    DoubleLimb remainder = 0;
    for (std::size_t i = m_limbs.size(); i-- > 0;) {
        const DoubleLimb current = (remainder << 32) | m_limbs[i];
        m_limbs[i] = Limb(current / divisor);
        remainder = current % divisor;
    }
    trim();
    return Limb(remainder);
}

BigInt::Limb BigInt::modSmall(Limb m) const
{
    DoubleLimb remainder = 0;
    for (std::size_t i = m_limbs.size(); i-- > 0;)
        remainder = ((remainder << 32) | m_limbs[i]) % m;
    return Limb(remainder);
}

void BigInt::divideMagnitudes(const Limbs& a, const Limbs& b, Limbs* quotient, Limbs* remainder)
{
    if (b.empty())
        throw std::domain_error("division by zero");
    if (compareLimbs(a, b) < 0) {
        if (quotient)
            quotient->clear();
        if (remainder)
            *remainder = a;
        return;
    }
    if (b.size() == 1) {
        BigInt q = BigInt::fromLimbs(a);
        const Limb r = q.divSmallInPlace(b[0]);
        if (quotient)
            *quotient = std::move(q.m_limbs);
        if (remainder) {
            remainder->clear();
            if (r)
                remainder->push_back(r);
        }
        return;
    }

    // Knuth's algorithm D, as in Hacker's Delight (divmnu).
    const std::size_t m = a.size();
    const std::size_t n = b.size();
    const int s = leadingZeros32(b[n - 1]);
    Limbs vn(n);
    for (std::size_t i = n - 1; i > 0; --i)
        vn[i] = Limb((b[i] << s) | (DoubleLimb(b[i - 1]) >> (32 - s)));
    vn[0] = b[0] << s;
    Limbs un(m + 1);
    un[m] = Limb(DoubleLimb(a[m - 1]) >> (32 - s));
    for (std::size_t i = m - 1; i > 0; --i)
        un[i] = Limb((a[i] << s) | (DoubleLimb(a[i - 1]) >> (32 - s)));
    un[0] = a[0] << s;

    Limbs q(m - n + 1, 0);
    const DoubleLimb base = DoubleLimb(1) << 32;
    for (std::size_t jj = m - n + 1; jj-- > 0;) {
        const std::size_t j = jj;
        const DoubleLimb numerator = (DoubleLimb(un[j + n]) << 32) | un[j + n - 1];
        DoubleLimb qhat = numerator / vn[n - 1];
        DoubleLimb rhat = numerator - qhat * vn[n - 1];
        while (qhat >= base || qhat * vn[n - 2] > ((rhat << 32) | un[j + n - 2])) {
            --qhat;
            rhat += vn[n - 1];
            if (rhat >= base)
                break;
        }
        std::int64_t k = 0;
        std::int64_t t = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const DoubleLimb p = qhat * vn[i];
            t = std::int64_t(un[i + j]) - k - std::int64_t(p & 0xFFFFFFFFull);
            un[i + j] = Limb(t);
            k = std::int64_t(p >> 32) - (t >> 32);
        }
        t = std::int64_t(un[j + n]) - k;
        un[j + n] = Limb(t);
        q[j] = Limb(qhat);
        if (t < 0) {
            --q[j];
            DoubleLimb carry = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const DoubleLimb sum = DoubleLimb(un[i + j]) + vn[i] + carry;
                un[i + j] = Limb(sum);
                carry = sum >> 32;
            }
            un[j + n] = Limb(DoubleLimb(un[j + n]) + carry);
        }
    }
    if (quotient) {
        trimLimbs(q);
        *quotient = std::move(q);
    }
    if (remainder) {
        Limbs r(n);
        for (std::size_t i = 0; i + 1 < n; ++i)
            r[i] = Limb((un[i] >> s) | (DoubleLimb(un[i + 1]) << (32 - s)));
        r[n - 1] = un[n - 1] >> s;
        trimLimbs(r);
        *remainder = std::move(r);
    }
}

void BigInt::divMod(const BigInt& a, const BigInt& b, BigInt* quotient, BigInt* remainder)
{
    Limbs q;
    Limbs r;
    divideMagnitudes(a.m_limbs, b.m_limbs, quotient ? &q : nullptr, remainder ? &r : nullptr);
    if (quotient) {
        quotient->m_limbs = std::move(q);
        quotient->m_negative = a.m_negative != b.m_negative;
        quotient->trim();
    }
    if (remainder) {
        remainder->m_limbs = std::move(r);
        remainder->m_negative = a.m_negative;
        remainder->trim();
    }
}

void BigInt::floorDivMod(const BigInt& a, const BigInt& b, BigInt* quotient, BigInt* remainder)
{
    BigInt q;
    BigInt r;
    divMod(a, b, &q, &r);
    if (!r.isZero() && (r.m_negative != b.m_negative)) {
        q -= 1;
        r += b;
    }
    if (quotient)
        *quotient = std::move(q);
    if (remainder)
        *remainder = std::move(r);
}

BigInt operator/(const BigInt& a, const BigInt& b)
{
    BigInt q;
    BigInt::divMod(a, b, &q, nullptr);
    return q;
}

BigInt operator%(const BigInt& a, const BigInt& b)
{
    BigInt r;
    BigInt::divMod(a, b, nullptr, &r);
    return r;
}

BigInt& BigInt::operator/=(const BigInt& other)
{
    *this = *this / other;
    return *this;
}

BigInt& BigInt::operator%=(const BigInt& other)
{
    *this = *this % other;
    return *this;
}

BigInt BigInt::mod(const BigInt& modulus) const
{
    BigInt r = *this % modulus;
    if (r.m_negative)
        r += modulus.abs();
    return r;
}

bool BigInt::isDivisibleBy(const BigInt& divisor) const
{
    return (*this % divisor).isZero();
}

BigInt& BigInt::operator<<=(std::size_t bits)
{
    if (isZero() || bits == 0)
        return *this;
    const std::size_t limbShift = bits / 32;
    const int bitShift = int(bits % 32);
    Limbs result(m_limbs.size() + limbShift + 1, 0);
    for (std::size_t i = 0; i < m_limbs.size(); ++i) {
        const DoubleLimb value = DoubleLimb(m_limbs[i]) << bitShift;
        result[i + limbShift] |= Limb(value);
        result[i + limbShift + 1] |= Limb(value >> 32);
    }
    m_limbs = std::move(result);
    trim();
    return *this;
}

BigInt& BigInt::operator>>=(std::size_t bits)
{
    if (isZero() || bits == 0)
        return *this;
    const bool roundDown = m_negative && trailingZeros() < bits;
    const std::size_t limbShift = bits / 32;
    const int bitShift = int(bits % 32);
    if (limbShift >= m_limbs.size()) {
        m_limbs.clear();
    } else {
        Limbs result(m_limbs.size() - limbShift, 0);
        for (std::size_t i = 0; i < result.size(); ++i) {
            DoubleLimb value = m_limbs[i + limbShift] >> bitShift;
            if (bitShift && i + limbShift + 1 < m_limbs.size())
                value |= DoubleLimb(m_limbs[i + limbShift + 1]) << (32 - bitShift);
            result[i] = Limb(value);
        }
        m_limbs = std::move(result);
    }
    const bool negative = m_negative;
    trim();
    m_negative = negative && !m_limbs.empty();
    if (roundDown) {
        m_negative = true;
        *this -= 1;
    }
    return *this;
}

BigInt gcd(BigInt a, BigInt b)
{
    a.m_negative = false;
    b.m_negative = false;
    while (!b.isZero()) {
        if (a.m_limbs.size() <= 2 && b.m_limbs.size() <= 2) {
            std::uint64_t x = a.magnitudeLow64();
            std::uint64_t y = b.magnitudeLow64();
            while (y) {
                const std::uint64_t t = x % y;
                x = y;
                y = t;
            }
            return BigInt(static_cast<unsigned long long>(x));
        }
        BigInt r = a % b;
        a = std::move(b);
        b = std::move(r);
    }
    return a;
}

BigInt extendedGcd(const BigInt& a, const BigInt& b, BigInt* x, BigInt* y)
{
    BigInt oldR = a;
    BigInt r = b;
    BigInt oldS = 1;
    BigInt s = 0;
    BigInt oldT = 0;
    BigInt t = 1;
    while (!r.isZero()) {
        BigInt q;
        BigInt rem;
        BigInt::divMod(oldR, r, &q, &rem);
        oldR = std::move(r);
        r = std::move(rem);
        BigInt nextS = oldS - q * s;
        oldS = std::move(s);
        s = std::move(nextS);
        BigInt nextT = oldT - q * t;
        oldT = std::move(t);
        t = std::move(nextT);
    }
    if (oldR.isNegative()) {
        oldR = -oldR;
        oldS = -oldS;
        oldT = -oldT;
    }
    if (x)
        *x = oldS;
    if (y)
        *y = oldT;
    return oldR;
}

BigInt lcm(const BigInt& a, const BigInt& b)
{
    if (a.isZero() || b.isZero())
        return 0;
    return (a.abs() / gcd(a, b)) * b.abs();
}

BigInt pow(BigInt base, unsigned exponent)
{
    BigInt result = 1;
    while (exponent) {
        if (exponent & 1u)
            result *= base;
        exponent >>= 1;
        if (exponent)
            base *= base;
    }
    return result;
}

BigInt isqrt(const BigInt& value)
{
    if (value.isNegative())
        throw std::domain_error("square root of a negative integer");
    if (value.isZero())
        return 0;
    if (value.m_limbs.size() <= 2) {
        const std::uint64_t n = value.magnitudeLow64();
        std::uint64_t r = std::uint64_t(std::sqrt(double(n)));
        while (r > 0 && (r > n / r))
            --r;
        while ((r + 1) <= n / (r + 1))
            ++r;
        return BigInt(static_cast<unsigned long long>(r));
    }
    BigInt x = BigInt::powerOfTwo((value.bitLength() + 1) / 2 + 1);
    for (;;) {
        BigInt y = (x + value / x) >> 1;
        if (y >= x)
            return x;
        x = std::move(y);
    }
}

BigInt iroot(const BigInt& value, unsigned k, bool* exact)
{
    if (exact)
        *exact = false;
    if (k == 0 || value.isNegative())
        throw std::domain_error("invalid integer root");
    if (value.isZero() || k == 1) {
        if (exact)
            *exact = true;
        return value;
    }
    if (k == 2) {
        BigInt root = isqrt(value);
        if (exact)
            *exact = root * root == value;
        return root;
    }
    const std::size_t bits = value.bitLength();
    if (bits <= k) {
        // The root is 1.
        if (exact)
            *exact = value.isOne();
        return 1;
    }
    BigInt x;
    if (bits / k < 50) {
        // A double estimate is close; correct it below.
        const double estimate = std::exp2(value.log2Abs() / double(k));
        x = BigInt(static_cast<unsigned long long>(estimate)) + 2;
    } else {
        x = BigInt::powerOfTwo(bits / k + 1);
    }
    // Newton's method falls to the root from above.
    for (;;) {
        BigInt power = pow(x, k - 1);
        BigInt y = (x * BigInt(k - 1) + value / power) / BigInt(k);
        if (y >= x)
            break;
        x = std::move(y);
    }
    while (pow(x, k) > value)
        x -= 1;
    while (pow(x + 1, k) <= value)
        x += 1;
    if (exact)
        *exact = pow(x, k) == value;
    return x;
}

bool BigInt::isPerfectSquare(BigInt* root) const
{
    if (isNegative())
        return false;
    // Squares mod 64 are 0, 1, 4, 9, 16, 17, 25, 33, 36, 41, 49, 57.
    static const bool squareMod64[64] = {
        true, true, false, false, true, false, false, false, false, true, false, false, false, false,
        false, false, true, true, false, false, false, false, false, false, false, true, false, false,
        false, false, false, false, false, true, false, false, true, false, false, false, false, true,
        false, false, false, false, false, false, false, true, false, false, false, false, false, false,
        false, true, false, false, false, false, false, false};
    if (!isZero() && !squareMod64[m_limbs[0] & 63u])
        return false;
    BigInt r = isqrt(*this);
    if (r * r != *this)
        return false;
    if (root)
        *root = std::move(r);
    return true;
}

BigInt powMod(const BigInt& base, const BigInt& exponent, const BigInt& modulus)
{
    if (modulus.isOne())
        return 0;
    BigInt result = 1;
    BigInt b = base.mod(modulus);
    const std::size_t bits = exponent.bitLength();
    for (std::size_t i = bits; i-- > 0;) {
        result = (result * result) % modulus;
        if (exponent.testBit(i))
            result = (result * b) % modulus;
    }
    return result;
}

bool invMod(const BigInt& value, const BigInt& modulus, BigInt* inverse)
{
    BigInt x;
    const BigInt g = extendedGcd(value.mod(modulus), modulus, &x, nullptr);
    if (!g.isOne())
        return false;
    if (inverse)
        *inverse = x.mod(modulus);
    return true;
}

std::size_t BigInt::hash() const
{
    std::size_t seed = m_negative ? 0x9e3779b97f4a7c15ull : 0;
    for (Limb limb : m_limbs)
        seed ^= std::hash<Limb>{}(limb) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
    return seed;
}

std::uint64_t mulHigh64(std::uint64_t a, std::uint64_t b)
{
#if defined(__SIZEOF_INT128__)
    return std::uint64_t((static_cast<UInt128>(a) * b) >> 64);
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    return __umulh(a, b);
#else
    const std::uint64_t aLow = a & 0xFFFFFFFFull;
    const std::uint64_t aHigh = a >> 32;
    const std::uint64_t bLow = b & 0xFFFFFFFFull;
    const std::uint64_t bHigh = b >> 32;
    const std::uint64_t lowLow = aLow * bLow;
    const std::uint64_t lowHigh = aLow * bHigh;
    const std::uint64_t highLow = aHigh * bLow;
    const std::uint64_t highHigh = aHigh * bHigh;
    const std::uint64_t middle = (lowLow >> 32) + (lowHigh & 0xFFFFFFFFull) + (highLow & 0xFFFFFFFFull);
    return highHigh + (lowHigh >> 32) + (highLow >> 32) + (middle >> 32);
#endif
}

std::uint64_t mulMod64(std::uint64_t a, std::uint64_t b, std::uint64_t modulus)
{
#if defined(__SIZEOF_INT128__)
    return std::uint64_t((static_cast<UInt128>(a) * b) % modulus);
#else
    a %= modulus;
    b %= modulus;
    std::uint64_t result = 0;
    while (b) {
        if (b & 1u) {
            result = (result >= modulus - a) ? result - (modulus - a) : result + a;
        }
        a = (a >= modulus - a) ? a - (modulus - a) : a + a;
        b >>= 1;
    }
    return result;
#endif
}

std::uint64_t powMod64(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus)
{
    if (modulus == 1)
        return 0;
    std::uint64_t result = 1;
    base %= modulus;
    while (exponent) {
        if (exponent & 1u)
            result = mulMod64(result, base, modulus);
        base = mulMod64(base, base, modulus);
        exponent >>= 1;
    }
    return result;
}

} // namespace Algebra
