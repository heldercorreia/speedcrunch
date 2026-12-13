// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATOR_ROOTOF_H
#define CORE_EVALUATOR_ROOTOF_H

#include "math/algebra/intpoly.h"
#include "math/algebra/workcontrol.h"
#include "math/cmath.h"

#include <QString>

#include <complex>

// The roots that rootof(polynomial; index) names. The polynomial has
// rational coefficients; its distinct roots are numbered from 1, real roots
// first in increasing order, then the others by real part and imaginary
// part (see Algebra::RootIsolation).
namespace RootOf {

// The number of distinct roots.
int rootCount(const Algebra::IntPoly& f, Algebra::WorkControl& control);
// The root with an index from 1 at the working precision.
CNumber value(const Algebra::IntPoly& f, int index, Algebra::WorkControl& control);
// The root with an index from 1, for sorting and signs.
std::complex<long double> approximate(const Algebra::IntPoly& f, int index, Algebra::WorkControl& control);
// rootof(x^5-x-1;1) in SpeedCrunch syntax.
QString text(const Algebra::IntPoly& f, const QString& variable, int index);

} // namespace RootOf

#endif // CORE_EVALUATOR_ROOTOF_H
