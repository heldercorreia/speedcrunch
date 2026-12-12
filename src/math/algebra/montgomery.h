// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_MONTGOMERY_H
#define MATH_ALGEBRA_MONTGOMERY_H

#include "math/algebra/bigint.h"

#include <cstdint>
#include <vector>

namespace Algebra {

// Arithmetic modulo an odd 64-bit modulus in Montgomery form (R = 2^64).
class Montgomery64 {
public:
    explicit Montgomery64(std::uint64_t modulus);

    std::uint64_t modulus() const { return m_n; }
    std::uint64_t toForm(std::uint64_t x) const { return multiply(x % m_n, m_r2); }
    std::uint64_t fromForm(std::uint64_t x) const { return reduce(0, x); }
    std::uint64_t one() const { return m_one; }

    std::uint64_t multiply(std::uint64_t a, std::uint64_t b) const
    {
        return reduce(mulHigh64(a, b), a * b);
    }
    std::uint64_t add(std::uint64_t a, std::uint64_t b) const
    {
        const std::uint64_t sum = a + b;
        return (sum < a || sum >= m_n) ? sum - m_n : sum;
    }
    std::uint64_t subtract(std::uint64_t a, std::uint64_t b) const
    {
        return a >= b ? a - b : a + (m_n - b);
    }
    std::uint64_t power(std::uint64_t base, std::uint64_t exponent) const;

private:
    // (high * 2^64 + low) / 2^64 mod n, for a product of two reduced values.
    std::uint64_t reduce(std::uint64_t high, std::uint64_t low) const
    {
        const std::uint64_t m = low * m_inverse;
        const std::uint64_t t = mulHigh64(m, m_n);
        return high >= t ? high - t : high + (m_n - t);
    }

    std::uint64_t m_n;
    std::uint64_t m_inverse; // n^-1 mod 2^64
    std::uint64_t m_r2;      // 2^128 mod n
    std::uint64_t m_one;     // 2^64 mod n
};

// Arithmetic modulo any odd modulus in Montgomery form (R = 2^(32k)).
// Values are vectors of k limbs. Not thread-safe: it keeps scratch space.
class MontgomeryRing {
public:
    using Limb = BigInt::Limb;
    using Residue = std::vector<Limb>;

    explicit MontgomeryRing(const BigInt& modulus);

    const BigInt& modulus() const { return m_modulus; }
    std::size_t size() const { return m_k; }

    Residue toForm(const BigInt& x) const;
    BigInt fromForm(const Residue& x) const;
    Residue zero() const { return Residue(m_k, 0); }
    const Residue& one() const { return m_one; }

    void multiply(const Residue& a, const Residue& b, Residue& out) const;
    void square(const Residue& a, Residue& out) const { multiply(a, a, out); }
    void add(const Residue& a, const Residue& b, Residue& out) const;
    void subtract(const Residue& a, const Residue& b, Residue& out) const;
    // x / 2 mod n.
    void half(const Residue& a, Residue& out) const;
    Residue power(const Residue& base, const BigInt& exponent) const;
    bool isZero(const Residue& a) const;
    bool equal(const Residue& a, const Residue& b) const { return a == b; }

private:
    bool geqModulus(const Limb* t) const;
    void subtractModulus(Limb* t) const;

    BigInt m_modulus;
    std::size_t m_k;
    std::vector<Limb> m_n;
    Limb m_n0inv; // -n^-1 mod 2^32
    Residue m_r2;
    Residue m_one;
    mutable std::vector<Limb> m_scratch;
};

} // namespace Algebra

#endif // MATH_ALGEBRA_MONTGOMERY_H
