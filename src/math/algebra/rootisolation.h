// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_ROOTISOLATION_H
#define MATH_ALGEBRA_ROOTISOLATION_H

#include "math/algebra/bigrational.h"
#include "math/algebra/intpoly.h"
#include "math/algebra/workcontrol.h"

#include <vector>

namespace Algebra {

// A rectangle that contains exactly one root. For a real root the
// imaginary bounds are zero.
struct RootBox {
    BigRational reLow;
    BigRational reHigh;
    BigRational imLow;
    BigRational imHigh;
    bool real = false;

    BigRational reMid() const { return (reLow + reHigh) / BigRational(2); }
    BigRational imMid() const { return (imLow + imHigh) / BigRational(2); }
};

// The distinct roots of a polynomial with integer coefficients, each in a
// box that contains no other root. Roots come in a fixed order: real roots
// in increasing order, then nonreal roots by real part and then by
// imaginary part. Real parts that agree to RealPartTieBits bits count as
// equal for this order. Real roots are found with Sturm sequences;
// nonreal roots are approximated numerically and then proven with
// inclusion disks computed in exact arithmetic.
class RootIsolation {
public:
    static constexpr int RealPartTieBits = 1000;

    // f must be nonconstant; repeated roots count once.
    RootIsolation(const IntPoly& f, WorkControl& control);

    int count() const { return int(m_roots.size()); }
    int realCount() const { return m_realCount; }
    const RootBox& box(int index) const { return m_roots.at(std::size_t(index)); }
    // Shrinks the box of a root until both sides are below 2^-bits.
    const RootBox& refine(int index, int bits, WorkControl& control);
    // The index of the complex conjugate of a root.
    int conjugate(int index) const { return m_conjugates.at(std::size_t(index)); }
    const IntPoly& polynomial() const { return m_f; }

private:
    void isolateReal(WorkControl& control);
    void isolateComplex(WorkControl& control);
    void order(WorkControl& control);
    void refineComplex(int index, int bits, WorkControl& control);
    void refineOne(int index, int bits, WorkControl& control);

    IntPoly m_f; // square-free
    std::vector<RootBox> m_roots;
    std::vector<int> m_conjugates;
    int m_realCount = 0;
    // Nonreal roots: fixed-point centers at m_precision bits.
    int m_precision = 0;
};

namespace RootIsolations {

// A decimal approximation with the given number of significant digits,
// for display or HNumber input.
std::string decimal(const BigRational& value, int digits);

} // namespace RootIsolations

} // namespace Algebra

#endif // MATH_ALGEBRA_ROOTISOLATION_H
