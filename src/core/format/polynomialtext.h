// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_FORMAT_POLYNOMIALTEXT_H
#define CORE_FORMAT_POLYNOMIALTEXT_H

#include "math/algebra/mpoly.h"

#include <QStringList>

// Writes exact polynomials in SpeedCrunch syntax, such as x^2-2*x*y+1, so
// the text is valid input. The display formatter turns it into math text.
namespace PolynomialText {

// "3", "-1/2".
QString rational(const Algebra::BigRational& value);
// Terms in the order of the polynomial, the leading term first. Variable i
// is written as names[i].
QString polynomial(const Algebra::MPoly& f, const QStringList& names);

} // namespace PolynomialText

#endif // CORE_FORMAT_POLYNOMIALTEXT_H
