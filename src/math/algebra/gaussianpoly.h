// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_GAUSSIANPOLY_H
#define MATH_ALGEBRA_GAUSSIANPOLY_H

#include "math/algebra/bigrational.h"
#include "math/algebra/intpoly.h"
#include "math/algebra/polynomialsplit.h"
#include "math/algebra/workcontrol.h"

#include <utility>
#include <vector>

namespace Algebra {

// a + b*i with rational a and b.
struct GaussianRational {
    BigRational re;
    BigRational im;

    GaussianRational() = default;
    GaussianRational(const BigRational& real) : re(real) {}
    GaussianRational(const BigRational& real, const BigRational& imaginary) : re(real), im(imaginary) {}

    bool isZero() const { return re.isZero() && im.isZero(); }
    GaussianRational conjugate() const { return {re, -im}; }
    // re^2 + im^2.
    BigRational norm() const { return re * re + im * im; }
    GaussianRational inverse() const;
    GaussianRational operator-() const { return {-re, -im}; }
    friend GaussianRational operator+(const GaussianRational& a, const GaussianRational& b)
    {
        return {a.re + b.re, a.im + b.im};
    }
    friend GaussianRational operator-(const GaussianRational& a, const GaussianRational& b)
    {
        return {a.re - b.re, a.im - b.im};
    }
    friend GaussianRational operator*(const GaussianRational& a, const GaussianRational& b)
    {
        return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
    }
    friend GaussianRational operator/(const GaussianRational& a, const GaussianRational& b) { return a * b.inverse(); }
    friend bool operator==(const GaussianRational& a, const GaussianRational& b)
    {
        return a.re == b.re && a.im == b.im;
    }
    friend bool operator!=(const GaussianRational& a, const GaussianRational& b) { return !(a == b); }
};

// Dense univariate polynomials over Q(i), from x^0 up, without zero
// leading coefficients.
using GaussianPoly = std::vector<GaussianRational>;

namespace GaussianPolys {

int degree(const GaussianPoly& f);
GaussianPoly multiply(const GaussianPoly& a, const GaussianPoly& b);
GaussianPoly monic(const GaussianPoly& f);
// f(x + c).
GaussianPoly shifted(const GaussianPoly& f, const GaussianRational& c);
GaussianPoly gcd(GaussianPoly a, GaussianPoly b, WorkControl& control);
// True when every coefficient is real.
bool isRational(const GaussianPoly& f);

// Square-free factors of a monic polynomial with their multiplicities.
std::vector<std::pair<GaussianPoly, int>> squareFree(const GaussianPoly& f, WorkControl& control);

// The monic irreducible factors over Q(i) of a monic square-free
// polynomial (Trager's method with the norm f * conj(f)). Sets complete to
// false when the time limit stopped the work; the last factor is then the
// part that was not split.
std::vector<GaussianPoly> factorSquareFree(const GaussianPoly& f, WorkControl& control, bool* complete);

// Splits a monic polynomial that is irreducible over Q(i) into linear
// factors over C. Roots of factors of degree 3 or more are written with
// rootof() of a rational polynomial through rootText(g, index).
using GaussianRootText = std::function<std::string(const IntPoly& g, int index)>;
Split splitIrreducible(const GaussianPoly& h, const GaussianRootText& rootText, WorkControl& control);

} // namespace GaussianPolys

} // namespace Algebra

#endif // MATH_ALGEBRA_GAUSSIANPOLY_H
