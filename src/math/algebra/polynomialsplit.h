// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_POLYNOMIALSPLIT_H
#define MATH_ALGEBRA_POLYNOMIALSPLIT_H

#include "math/algebra/intpoly.h"
#include "math/algebra/radicalexpression.h"
#include "math/algebra/workcontrol.h"

#include <functional>
#include <string>
#include <vector>

namespace Algebra {

enum class SplitTarget { Real, Complex };

struct SplitFactor {
    // From x^0 up; the last one is 1 for a monic factor.
    std::vector<RadicalExpression> coefficients;
};

struct Split {
    // The product of the factors times this is the polynomial.
    BigRational scale = 1;
    std::vector<SplitFactor> factors;
};

namespace PolynomialSplit {

// Writes the root with this index (from 1, in RootIsolation order) as
// SpeedCrunch text, such as rootof(x^5-x-1;1).
using RootText = std::function<std::string(int index)>;

// Splits a polynomial that is irreducible over Q into factors of degree 1
// and 2 over R, or of degree 1 over C. Roots use radicals for degree 2,
// for x^n - c, for cyclotomic polynomials and for even quartics, and
// rootof() otherwise.
Split splitIrreducible(const IntPoly& g, SplitTarget target, const RootText& rootText, WorkControl& control);

} // namespace PolynomialSplit

} // namespace Algebra

#endif // MATH_ALGEBRA_POLYNOMIALSPLIT_H
