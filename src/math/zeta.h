// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ZETA_H
#define MATH_ZETA_H

#include "math/hmath.h"

#include <QString>

#include <optional>

// The Riemann zeta function and the Dirichlet eta function. HMath::zeta(),
// HMath::eta(), CMath::zeta() and CMath::eta() give their numeric values.
namespace Zeta {

// A value with a closed form: a rational number, a rational multiple of a
// power of pi, or ln(2).
struct ExactValue {
    HNumber value;
    // The closed form as an expression that evaluates to the value, such as
    // "π^2/6" or "-1/12". Empty for an integer, and for a closed form with
    // more digits than a result shows.
    QString expression;
};

// The closed forms at integers: zeta(0), zeta(2k) and zeta(-m), and the eta
// values that follow from them, and eta(1) = ln(2). No value at the pole of
// zeta at 1, at other integers, or past the table of Bernoulli numbers.
std::optional<ExactValue> exactZeta(const HNumber& s);
std::optional<ExactValue> exactEta(const HNumber& s);

// The Bernoulli number B(n) as an exact fraction, with B(1) = -1/2.
// Supports 0 <= n <= maxBernoulliIndex(). Returns false otherwise.
bool bernoulli(int n, QString* numerator, QString* denominator);
int maxBernoulliIndex();

}

#endif // MATH_ZETA_H
