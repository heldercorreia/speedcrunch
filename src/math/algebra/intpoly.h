// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_INTPOLY_H
#define MATH_ALGEBRA_INTPOLY_H

#include "math/algebra/bigint.h"
#include "math/algebra/bigrational.h"
#include "math/algebra/workcontrol.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace Algebra {

// Dense univariate polynomials with integer coefficients. The index is the
// degree; there are no zero leading coefficients, and zero is empty.
using IntPoly = std::vector<BigInt>;

namespace IntPolys {

int degree(const IntPoly& f);
void trim(IntPoly& f);
const BigInt& leading(const IntPoly& f);
IntPoly add(const IntPoly& a, const IntPoly& b);
IntPoly subtract(const IntPoly& a, const IntPoly& b);
IntPoly multiply(const IntPoly& a, const IntPoly& b);
IntPoly scale(const IntPoly& a, const BigInt& factor);
IntPoly derivative(const IntPoly& f);
BigInt content(const IntPoly& f);
// The primitive part with a positive leading coefficient.
IntPoly primitivePart(const IntPoly& f);
// a / b when b divides a in Z[x]; false otherwise.
bool divideExact(const IntPoly& a, const IntPoly& b, IntPoly* quotient);
// lc(b)^(deg a - deg b + 1) * a = q * b + r.
IntPoly pseudoRemainder(const IntPoly& a, const IntPoly& b);
// The primitive gcd with a positive leading coefficient.
IntPoly gcd(const IntPoly& a, const IntPoly& b, WorkControl& control);
BigInt evaluate(const IntPoly& f, const BigInt& x);
BigRational evaluate(const IntPoly& f, const BigRational& x);
// The squared Euclidean norm of the coefficients.
BigInt normSquared(const IntPoly& f);

// Square-free factors of a primitive polynomial with positive leading
// coefficient: pairs of a factor and its multiplicity (Yun's algorithm).
std::vector<std::pair<IntPoly, int>> squareFree(const IntPoly& f, WorkControl& control);

// The irreducible factors over Z of a primitive, square-free polynomial
// with positive leading coefficient and degree >= 1 (Zassenhaus). When the
// time limit stops the work, the last factor is the part that was not
// split, and complete is false. Cancellation throws WorkStopped.
std::vector<IntPoly> factorSquareFree(const IntPoly& f, WorkControl& control, bool* complete);

} // namespace IntPolys

// Polynomials over Z/p for a prime p < 2^31, as coefficient vectors.
namespace ModPolys {

using Poly = std::vector<std::uint64_t>;

void trim(Poly& f);
Poly reduce(const IntPoly& f, std::uint64_t p);
std::uint64_t inverse(std::uint64_t a, std::uint64_t p);
Poly multiply(const Poly& a, const Poly& b, std::uint64_t p);
void divMod(const Poly& a, const Poly& b, std::uint64_t p, Poly* quotient, Poly* remainder);
Poly gcd(Poly a, Poly b, std::uint64_t p);
Poly makeMonic(const Poly& f, std::uint64_t p);
// The monic irreducible factors of a monic square-free polynomial.
std::vector<Poly> factorSquareFree(const Poly& f, std::uint64_t p, WorkControl& control, std::uint64_t seed);
// The number of irreducible factors, from the distinct-degree split.
int countFactors(const Poly& f, std::uint64_t p, WorkControl& control);

} // namespace ModPolys

} // namespace Algebra

#endif // MATH_ALGEBRA_INTPOLY_H
