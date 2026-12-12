// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_BIGINT_H
#define MATH_ALGEBRA_BIGINT_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Algebra {

// An exact integer of any size. It stores the magnitude in binary 32-bit
// limbs and uses no shared state, so it is safe to use on any thread.
// HNumber keeps only DECPRECISION digits, and Exact::Integer works in
// decimal, which is too slow for modular arithmetic.
class BigInt {
public:
    using Limb = std::uint32_t;
    using DoubleLimb = std::uint64_t;
    static constexpr int LimbBits = 32;

    BigInt() = default;
    BigInt(int value) : BigInt(static_cast<long long>(value)) {}
    BigInt(long value) : BigInt(static_cast<long long>(value)) {}
    BigInt(long long value);
    BigInt(unsigned value) : BigInt(static_cast<unsigned long long>(value)) {}
    BigInt(unsigned long value) : BigInt(static_cast<unsigned long long>(value)) {}
    BigInt(unsigned long long value);

    // Decimal digits with an optional sign. Also accepts 0x, 0b and 0o
    // prefixes. Returns false and leaves zero for anything else.
    static bool fromString(std::string_view text, BigInt* out);
    static BigInt fromString(std::string_view text);
    static BigInt fromLimbs(std::vector<Limb> limbs, bool negative = false);
    static BigInt powerOfTwo(std::size_t exponent);

    std::string toString() const;
    std::string toHexString() const;

    bool isZero() const { return m_limbs.empty(); }
    bool isNegative() const { return m_negative; }
    bool isPositive() const { return !m_negative && !m_limbs.empty(); }
    bool isOne() const { return !m_negative && m_limbs.size() == 1 && m_limbs[0] == 1; }
    bool isOdd() const { return !m_limbs.empty() && (m_limbs[0] & 1u); }
    bool isEven() const { return !isOdd(); }
    int sign() const { return m_limbs.empty() ? 0 : (m_negative ? -1 : 1); }

    std::size_t bitLength() const;
    bool testBit(std::size_t bit) const;
    // The number of trailing zero bits of a nonzero value.
    std::size_t trailingZeros() const;
    std::size_t limbCount() const { return m_limbs.size(); }
    const std::vector<Limb>& limbs() const { return m_limbs; }

    bool fitsInt64() const;
    bool fitsUInt64() const;
    long long toInt64() const;
    // The low 64 bits of the magnitude.
    std::uint64_t magnitudeLow64() const;
    double toDouble() const;
    // log2(|x|) for nonzero x, accurate to about 1e-15 relative.
    double log2Abs() const;
    // The number of decimal digits of |x| (1 for zero).
    std::size_t decimalDigits() const;

    BigInt abs() const;
    BigInt operator-() const;

    BigInt& operator+=(const BigInt& other);
    BigInt& operator-=(const BigInt& other);
    BigInt& operator*=(const BigInt& other);
    BigInt& operator/=(const BigInt& other);
    BigInt& operator%=(const BigInt& other);
    BigInt& operator<<=(std::size_t bits);
    // Rounds toward minus infinity, like an arithmetic shift.
    BigInt& operator>>=(std::size_t bits);

    friend BigInt operator+(BigInt a, const BigInt& b) { return a += b; }
    friend BigInt operator-(BigInt a, const BigInt& b) { return a -= b; }
    friend BigInt operator*(const BigInt& a, const BigInt& b);
    // Truncates toward zero, like C++ integer division.
    friend BigInt operator/(const BigInt& a, const BigInt& b);
    friend BigInt operator%(const BigInt& a, const BigInt& b);
    friend BigInt operator<<(BigInt a, std::size_t bits) { return a <<= bits; }
    friend BigInt operator>>(BigInt a, std::size_t bits) { return a >>= bits; }

    // Truncated division: a = q * b + r, |r| < |b|, r has the sign of a.
    static void divMod(const BigInt& a, const BigInt& b, BigInt* quotient, BigInt* remainder);
    // Floor division: r has the sign of b.
    static void floorDivMod(const BigInt& a, const BigInt& b, BigInt* quotient, BigInt* remainder);
    // The least nonnegative residue for a positive modulus.
    BigInt mod(const BigInt& modulus) const;
    // |x| mod m for 0 < m < 2^32.
    Limb modSmall(Limb m) const;
    // Divides |x| by a small value in place and returns the remainder.
    Limb divSmallInPlace(Limb divisor);
    void mulSmallInPlace(Limb factor, Limb addend = 0);
    bool isDivisibleBy(const BigInt& divisor) const;

    friend BigInt gcd(BigInt a, BigInt b);
    // x and y with a*x + b*y = gcd(a, b) >= 0.
    friend BigInt extendedGcd(const BigInt& a, const BigInt& b, BigInt* x, BigInt* y);
    friend BigInt lcm(const BigInt& a, const BigInt& b);
    friend BigInt pow(BigInt base, unsigned exponent);
    // The floor of the square root of a nonnegative value.
    friend BigInt isqrt(const BigInt& value);
    // The floor of the k-th root of a nonnegative value; exact is set when
    // the root is exact.
    friend BigInt iroot(const BigInt& value, unsigned k, bool* exact);
    bool isPerfectSquare(BigInt* root = nullptr) const;
    // base^exponent mod modulus for exponent >= 0 and modulus > 0.
    friend BigInt powMod(const BigInt& base, const BigInt& exponent, const BigInt& modulus);
    // The inverse mod a positive modulus; false when none exists.
    friend bool invMod(const BigInt& value, const BigInt& modulus, BigInt* inverse);

    friend int compare(const BigInt& a, const BigInt& b);
    friend int compareMagnitude(const BigInt& a, const BigInt& b);
    friend bool operator==(const BigInt& a, const BigInt& b)
    {
        return a.m_negative == b.m_negative && a.m_limbs == b.m_limbs;
    }
    friend bool operator!=(const BigInt& a, const BigInt& b) { return !(a == b); }
    friend bool operator<(const BigInt& a, const BigInt& b) { return compare(a, b) < 0; }
    friend bool operator>(const BigInt& a, const BigInt& b) { return compare(a, b) > 0; }
    friend bool operator<=(const BigInt& a, const BigInt& b) { return compare(a, b) <= 0; }
    friend bool operator>=(const BigInt& a, const BigInt& b) { return compare(a, b) >= 0; }

    std::size_t hash() const;
    void swap(BigInt& other) noexcept
    {
        m_limbs.swap(other.m_limbs);
        std::swap(m_negative, other.m_negative);
    }

private:
    void trim();
    static void addMagnitudes(std::vector<Limb>& result, const std::vector<Limb>& a,
                              const std::vector<Limb>& b);
    // Requires |a| >= |b|.
    static void subtractMagnitudes(std::vector<Limb>& result, const std::vector<Limb>& a,
                                   const std::vector<Limb>& b);
    static int compareLimbs(const std::vector<Limb>& a, const std::vector<Limb>& b);
    static std::vector<Limb> multiplyMagnitudes(const std::vector<Limb>& a, const std::vector<Limb>& b);
    static void divideMagnitudes(const std::vector<Limb>& a, const std::vector<Limb>& b,
                                 std::vector<Limb>* quotient, std::vector<Limb>* remainder);

    std::vector<Limb> m_limbs;
    bool m_negative = false;
};

inline void swap(BigInt& a, BigInt& b) noexcept { a.swap(b); }

// The friends above, for qualified calls such as Algebra::gcd.
BigInt gcd(BigInt a, BigInt b);
BigInt extendedGcd(const BigInt& a, const BigInt& b, BigInt* x, BigInt* y);
BigInt lcm(const BigInt& a, const BigInt& b);
BigInt pow(BigInt base, unsigned exponent);
BigInt isqrt(const BigInt& value);
BigInt iroot(const BigInt& value, unsigned k, bool* exact);
BigInt powMod(const BigInt& base, const BigInt& exponent, const BigInt& modulus);
bool invMod(const BigInt& value, const BigInt& modulus, BigInt* inverse);
int compare(const BigInt& a, const BigInt& b);
int compareMagnitude(const BigInt& a, const BigInt& b);

// 64-bit helpers that also build with MSVC.
std::uint64_t mulHigh64(std::uint64_t a, std::uint64_t b);
std::uint64_t mulMod64(std::uint64_t a, std::uint64_t b, std::uint64_t modulus);
std::uint64_t powMod64(std::uint64_t base, std::uint64_t exponent, std::uint64_t modulus);

} // namespace Algebra

#endif // MATH_ALGEBRA_BIGINT_H
