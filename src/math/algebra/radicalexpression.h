// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_RADICALEXPRESSION_H
#define MATH_ALGEBRA_RADICALEXPRESSION_H

#include "math/algebra/bigrational.h"
#include "math/algebra/mpoly.h"

#include <complex>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Algebra {

// An exact number written as a rational part plus rational multiples of
// products of radicals, such as 3 - 2*sqrt(2) or cbrt(2)*sqrt(3)*i. Each
// radical is p^(a/n) with 0 < a/n < 1 for an integer p > 1, normally a
// prime, so products simplify: cbrt(2)*cbrt(2) is cbrt(4) and
// sqrt(2)*sqrt(2) is 2. Other numbers, such as pi or rootof(x^5-x-1;1),
// are named parts that keep their text and an approximate value.
class RadicalExpression {
public:
    struct Monomial {
        // Base -> exponent strictly between 0 and 1.
        std::map<BigInt, BigRational> radicals;
        // A factor of i.
        bool imaginary = false;
        // Named numbers -> positive powers.
        std::map<std::string, int> named;

        bool isOne() const { return radicals.empty() && !imaginary && named.empty(); }
        // m for a monomial that is sqrt(m), else nothing.
        std::optional<BigInt> squareRootOf() const;
        // The value of the monomial, without the named numbers.
        std::complex<long double> radicalValue() const;
        std::string text() const;
        friend bool operator==(const Monomial& a, const Monomial& b);
        friend bool operator<(const Monomial& a, const Monomial& b);
    };

    struct Term {
        Monomial monomial;
        BigRational coefficient;
        // The value of the monomial.
        std::complex<long double> value;
    };

    RadicalExpression() = default;
    RadicalExpression(const BigRational& rational) : m_rational(rational) {}
    // A named number with its value, such as pi.
    static RadicalExpression named(const std::string& text, std::complex<long double> value,
                                   const BigRational& coefficient = 1);
    static RadicalExpression imaginaryUnit();
    // p^(a/n) for an integer p > 1 and 0 < a/n < 1.
    static RadicalExpression radical(const BigInt& base, const BigRational& exponent);

    bool isZero() const { return m_rational.isZero() && m_terms.empty(); }
    bool isRational() const { return m_terms.empty(); }
    // True when no term has a factor of i. Named numbers count as real.
    bool isReal() const;
    const BigRational& rational() const { return m_rational; }
    const std::vector<Term>& terms() const { return m_terms; }
    std::complex<long double> value() const;
    // The parts without and with i: a + b*i.
    RadicalExpression realPart() const;
    RadicalExpression imaginaryPart() const;
    RadicalExpression conjugate() const;

    RadicalExpression operator-() const;
    RadicalExpression& operator+=(const RadicalExpression& other);
    RadicalExpression& operator-=(const RadicalExpression& other);
    friend RadicalExpression operator+(RadicalExpression a, const RadicalExpression& b) { return a += b; }
    friend RadicalExpression operator-(RadicalExpression a, const RadicalExpression& b) { return a -= b; }
    friend RadicalExpression operator*(const RadicalExpression& a, const RadicalExpression& b);
    friend bool operator==(const RadicalExpression& a, const RadicalExpression& b);
    friend bool operator!=(const RadicalExpression& a, const RadicalExpression& b) { return !(a == b); }
    RadicalExpression scaled(const BigRational& factor) const;

    // SpeedCrunch text with the rational part first and i last in each
    // term: 3-2*sqrt(2), sqrt(5)/2, -2-i, sqrt(3)*i/2.
    std::string text() const;
    // True when the text needs parentheses as a factor.
    bool isSum() const;

private:
    void add(const Term& term);

    BigRational m_rational;
    std::vector<Term> m_terms;
};

// A polynomial in numbered variables with RadicalExpression coefficients.
using RadicalPoly = std::map<Monomial, RadicalExpression, std::greater<Monomial>>;

namespace RadicalPolys {

RadicalPoly fromMPoly(const MPoly& f);
// True when every coefficient is rational.
bool isRational(const RadicalPoly& f);
int totalDegree(const RadicalPoly& f);

} // namespace RadicalPolys

namespace Radicals {

// The real n-th root of a rational, simplified: root(8;2) is 2^(1/8),
// sqrt(8) is 2*sqrt(2), cbrt(-16) is -2*cbrt(2). Requires value >= 0 for
// even n. Big numbers that cannot be split into primes quickly stay whole
// under the root.
RadicalExpression realRoot(const BigRational& value, int n);

// sqrt(value) for a value > 0 with a real value: simplified for one term,
// denested for a + b*sqrt(m) when possible, else a named sqrt(...).
RadicalExpression squareRoot(const RadicalExpression& value);

// cos(pi * a / b) exactly, for b dividing 24 or 5, 10; nothing otherwise.
std::optional<RadicalExpression> cosPi(long long a, long long b);

} // namespace Radicals

} // namespace Algebra

#endif // MATH_ALGEBRA_RADICALEXPRESSION_H
