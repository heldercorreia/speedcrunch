// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_MPOLY_H
#define MATH_ALGEBRA_MPOLY_H

#include "math/algebra/bigrational.h"
#include "math/algebra/intpoly.h"
#include "math/algebra/workcontrol.h"

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace Algebra {

// Exponents of the variables, without trailing zeros, so the same monomial
// has one representation whatever the number of variables.
using Monomial = std::vector<std::uint16_t>;

// A sparse polynomial in any number of variables with rational
// coefficients. Variables are numbered; lower numbers come first in the
// lexicographic order. Terms are kept with the leading term first.
class MPoly {
public:
    using Terms = std::map<Monomial, BigRational, std::greater<Monomial>>;

    MPoly() = default;
    MPoly(const BigRational& constant);
    static MPoly variable(int index);
    static MPoly term(const Monomial& monomial, const BigRational& coefficient);

    bool isZero() const { return m_terms.empty(); }
    bool isConstant() const;
    BigRational constant() const;
    const Terms& terms() const { return m_terms; }
    std::size_t termCount() const { return m_terms.size(); }
    const Monomial& leadingMonomial() const { return m_terms.begin()->first; }
    const BigRational& leadingCoefficient() const { return m_terms.begin()->second; }

    // One past the highest variable that occurs.
    int variableCount() const;
    bool dependsOn(int variable) const;
    int degree(int variable) const;
    int totalDegree() const;
    // The total degree in the variables of the mask.
    int totalDegree(const std::vector<bool>& mask) const;

    MPoly operator-() const;
    MPoly& operator+=(const MPoly& other);
    MPoly& operator-=(const MPoly& other);
    friend MPoly operator+(MPoly a, const MPoly& b) { return a += b; }
    friend MPoly operator-(MPoly a, const MPoly& b) { return a -= b; }
    friend MPoly operator*(const MPoly& a, const MPoly& b);
    MPoly scaled(const BigRational& factor) const;
    friend bool operator==(const MPoly& a, const MPoly& b) { return a.m_terms == b.m_terms; }
    friend bool operator!=(const MPoly& a, const MPoly& b) { return !(a == b); }

    void addTerm(const Monomial& monomial, const BigRational& coefficient);

private:
    Terms m_terms;
};

namespace MPolys {

Monomial trimmed(Monomial monomial);
std::uint16_t exponent(const Monomial& monomial, int variable);
Monomial withExponent(Monomial monomial, int variable, int value);

MPoly power(const MPoly& base, unsigned exponent);
// Coefficients as polynomials in the other variables, by power of the
// variable.
std::vector<MPoly> coefficients(const MPoly& f, int variable);
MPoly fromCoefficients(const std::vector<MPoly>& coefficients, int variable);
MPoly leadingCoefficient(const MPoly& f, int variable);
MPoly derivative(const MPoly& f, int variable);
// f with the variable set to a value.
MPoly evaluate(const MPoly& f, int variable, const BigRational& value);
// f with the variable replaced by variable + shift.
MPoly shifted(const MPoly& f, int variable, const BigRational& shift);
// f with each variable i renamed to order[i].
MPoly renamed(const MPoly& f, const std::vector<int>& order);
// Drops the terms whose total degree in the masked variables is above a bound.
MPoly truncated(const MPoly& f, const std::vector<bool>& mask, int maxDegree);
// The terms with exactly this total degree in the masked variables.
MPoly homogeneousPart(const MPoly& f, const std::vector<bool>& mask, int degree);

// a / b when the division is exact.
bool divideExact(const MPoly& a, const MPoly& b, MPoly* quotient, WorkControl& control);
// Integer coefficients without a common factor and a positive leading
// coefficient; unit is set so that f = unit * result.
MPoly integerPrimitive(const MPoly& f, BigRational* unit = nullptr);
// The greatest common divisor, normalized by integerPrimitive.
MPoly gcd(const MPoly& a, const MPoly& b, WorkControl& control);
// The gcd of the coefficients in a variable.
MPoly content(const MPoly& f, int variable, WorkControl& control);

// Conversions for polynomials in one variable.
IntPoly toIntPoly(const MPoly& f, int variable);
MPoly fromIntPoly(const IntPoly& f, int variable);

} // namespace MPolys

// The factors of a polynomial over Q.
struct PolynomialFactor {
    MPoly factor;      // integer primitive, positive leading coefficient
    int multiplicity = 1;
    bool proven = true; // irreducibility proven, else the work stopped first
};

struct PolynomialFactorization {
    BigRational unit = 1;
    std::vector<PolynomialFactor> factors;
    StopReason stopReason = StopReason::None;

    bool isComplete() const;
};

namespace PolynomialFactorizer {

// Factors a polynomial over Q into irreducible factors with integer
// coefficients. Stops at the time limit with the unsplit parts marked as
// not proven. Cancellation throws WorkStopped.
PolynomialFactorization factorOverRationals(const MPoly& f, WorkControl& control);

} // namespace PolynomialFactorizer

} // namespace Algebra

#endif // MATH_ALGEBRA_MPOLY_H
