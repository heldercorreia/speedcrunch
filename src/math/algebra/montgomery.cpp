// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/montgomery.h"

#include <stdexcept>

namespace Algebra {

Montgomery64::Montgomery64(std::uint64_t modulus)
    : m_n(modulus)
{
    if (!(modulus & 1u) || modulus < 3)
        throw std::invalid_argument("Montgomery modulus must be odd");
    // Newton's iteration doubles the correct low bits each step.
    std::uint64_t inverse = modulus;
    for (int i = 0; i < 6; ++i)
        inverse *= 2 - modulus * inverse;
    m_inverse = inverse;
    // 2^64 mod n, then 2^128 mod n.
    m_one = (0ull - modulus) % modulus;
    m_r2 = mulMod64(m_one, m_one, modulus);
}

std::uint64_t Montgomery64::power(std::uint64_t base, std::uint64_t exponent) const
{
    std::uint64_t result = m_one;
    while (exponent) {
        if (exponent & 1u)
            result = multiply(result, base);
        base = multiply(base, base);
        exponent >>= 1;
    }
    return result;
}

MontgomeryRing::MontgomeryRing(const BigInt& modulus)
    : m_modulus(modulus)
    , m_k(modulus.limbCount())
{
    if (!modulus.isOdd() || modulus.isNegative() || modulus.isOne())
        throw std::invalid_argument("Montgomery modulus must be odd");
    m_n = modulus.limbs();
    std::uint32_t inverse = m_n[0];
    for (int i = 0; i < 5; ++i)
        inverse *= 2 - m_n[0] * inverse;
    m_n0inv = 0u - inverse;
    const BigInt r = BigInt::powerOfTwo(32 * m_k);
    const BigInt r2 = (r * r) % modulus;
    m_r2 = r2.limbs();
    m_r2.resize(m_k, 0);
    BigInt one = r % modulus;
    m_one = one.limbs();
    m_one.resize(m_k, 0);
    m_scratch.assign(m_k + 2, 0);
}

MontgomeryRing::Residue MontgomeryRing::toForm(const BigInt& x) const
{
    Residue value = x.mod(m_modulus).limbs();
    value.resize(m_k, 0);
    Residue out(m_k);
    multiply(value, m_r2, out);
    return out;
}

BigInt MontgomeryRing::fromForm(const Residue& x) const
{
    Residue one(m_k, 0);
    one[0] = 1;
    Residue out(m_k);
    multiply(x, one, out);
    return BigInt::fromLimbs(out);
}

bool MontgomeryRing::geqModulus(const Limb* t) const
{
    if (t[m_k])
        return true;
    for (std::size_t i = m_k; i-- > 0;) {
        if (t[i] != m_n[i])
            return t[i] > m_n[i];
    }
    return true;
}

void MontgomeryRing::subtractModulus(Limb* t) const
{
    std::int64_t borrow = 0;
    for (std::size_t i = 0; i < m_k; ++i) {
        const std::int64_t diff = std::int64_t(t[i]) - m_n[i] - borrow;
        borrow = diff < 0;
        t[i] = Limb(diff + (borrow << 32));
    }
    t[m_k] = Limb(std::int64_t(t[m_k]) - borrow);
}

void MontgomeryRing::multiply(const Residue& a, const Residue& b, Residue& out) const
{
    // Coarsely integrated operand scanning (CIOS).
    Limb* t = m_scratch.data();
    for (std::size_t i = 0; i < m_k + 2; ++i)
        t[i] = 0;
    for (std::size_t i = 0; i < m_k; ++i) {
        BigInt::DoubleLimb carry = 0;
        const BigInt::DoubleLimb bi = b[i];
        for (std::size_t j = 0; j < m_k; ++j) {
            const BigInt::DoubleLimb sum = BigInt::DoubleLimb(t[j]) + BigInt::DoubleLimb(a[j]) * bi + carry;
            t[j] = Limb(sum);
            carry = sum >> 32;
        }
        BigInt::DoubleLimb sum = BigInt::DoubleLimb(t[m_k]) + carry;
        t[m_k] = Limb(sum);
        t[m_k + 1] = Limb(sum >> 32);

        const BigInt::DoubleLimb m = Limb(t[0] * m_n0inv);
        sum = BigInt::DoubleLimb(t[0]) + m * m_n[0];
        carry = sum >> 32;
        for (std::size_t j = 1; j < m_k; ++j) {
            sum = BigInt::DoubleLimb(t[j]) + m * m_n[j] + carry;
            t[j - 1] = Limb(sum);
            carry = sum >> 32;
        }
        sum = BigInt::DoubleLimb(t[m_k]) + carry;
        t[m_k - 1] = Limb(sum);
        t[m_k] = Limb(BigInt::DoubleLimb(t[m_k + 1]) + (sum >> 32));
    }
    if (geqModulus(t))
        subtractModulus(t);
    out.resize(m_k);
    for (std::size_t i = 0; i < m_k; ++i)
        out[i] = t[i];
}

void MontgomeryRing::add(const Residue& a, const Residue& b, Residue& out) const
{
    Limb* t = m_scratch.data();
    BigInt::DoubleLimb carry = 0;
    for (std::size_t i = 0; i < m_k; ++i) {
        const BigInt::DoubleLimb sum = BigInt::DoubleLimb(a[i]) + b[i] + carry;
        t[i] = Limb(sum);
        carry = sum >> 32;
    }
    t[m_k] = Limb(carry);
    if (geqModulus(t))
        subtractModulus(t);
    out.resize(m_k);
    for (std::size_t i = 0; i < m_k; ++i)
        out[i] = t[i];
}

void MontgomeryRing::subtract(const Residue& a, const Residue& b, Residue& out) const
{
    std::int64_t borrow = 0;
    out.resize(m_k);
    Limb* t = m_scratch.data();
    for (std::size_t i = 0; i < m_k; ++i) {
        const std::int64_t diff = std::int64_t(a[i]) - b[i] - borrow;
        borrow = diff < 0;
        t[i] = Limb(diff + (borrow << 32));
    }
    if (borrow) {
        BigInt::DoubleLimb carry = 0;
        for (std::size_t i = 0; i < m_k; ++i) {
            const BigInt::DoubleLimb sum = BigInt::DoubleLimb(t[i]) + m_n[i] + carry;
            t[i] = Limb(sum);
            carry = sum >> 32;
        }
    }
    for (std::size_t i = 0; i < m_k; ++i)
        out[i] = t[i];
}

void MontgomeryRing::half(const Residue& a, Residue& out) const
{
    Limb* t = m_scratch.data();
    BigInt::DoubleLimb carry = 0;
    if (a[0] & 1u) {
        for (std::size_t i = 0; i < m_k; ++i) {
            const BigInt::DoubleLimb sum = BigInt::DoubleLimb(a[i]) + m_n[i] + carry;
            t[i] = Limb(sum);
            carry = sum >> 32;
        }
    } else {
        for (std::size_t i = 0; i < m_k; ++i)
            t[i] = a[i];
    }
    out.resize(m_k);
    for (std::size_t i = 0; i < m_k; ++i) {
        const Limb next = i + 1 < m_k ? t[i + 1] : Limb(carry);
        out[i] = (t[i] >> 1) | (next << 31);
    }
}

MontgomeryRing::Residue MontgomeryRing::power(const Residue& base, const BigInt& exponent) const
{
    Residue result = m_one;
    Residue temp(m_k);
    for (std::size_t bit = exponent.bitLength(); bit-- > 0;) {
        multiply(result, result, temp);
        result.swap(temp);
        if (exponent.testBit(bit)) {
            multiply(result, base, temp);
            result.swap(temp);
        }
    }
    return result;
}

bool MontgomeryRing::isZero(const Residue& a) const
{
    for (Limb limb : a) {
        if (limb)
            return false;
    }
    return true;
}

} // namespace Algebra
