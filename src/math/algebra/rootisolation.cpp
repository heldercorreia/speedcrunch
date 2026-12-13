// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/rootisolation.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace Algebra {

namespace {

int sign(const BigRational& value)
{
    return value.sign();
}

// Divides by the positive content only, so signs stay as they are.
IntPoly positivePrimitive(const IntPoly& f)
{
    if (f.empty())
        return f;
    const BigInt c = IntPolys::content(f);
    IntPoly result;
    for (const BigInt& coefficient : f)
        result.push_back(coefficient / c);
    return result;
}

// A positive multiple of the remainder of a divided by b: each step
// multiplies by |lc(b)|, so the sign is right however many steps there are.
IntPoly positiveRemainder(const IntPoly& a, const IntPoly& b)
{
    IntPoly r = a;
    const int db = IntPolys::degree(b);
    const BigInt lead = b.back().abs();
    const bool negative = b.back().isNegative();
    while (IntPolys::degree(r) >= db) {
        const int shift = IntPolys::degree(r) - db;
        const BigInt c = negative ? -r.back() : r.back();
        for (BigInt& coefficient : r)
            coefficient *= lead;
        for (int j = 0; j <= db; ++j)
            r[std::size_t(j + shift)] -= c * b[std::size_t(j)];
        IntPolys::trim(r);
    }
    return r;
}

std::vector<IntPoly> sturmChain(const IntPoly& f, WorkControl& control)
{
    std::vector<IntPoly> chain{positivePrimitive(f), positivePrimitive(IntPolys::derivative(f))};
    while (IntPolys::degree(chain.back()) > 0) {
        control.checkNow();
        IntPoly r = positiveRemainder(chain[chain.size() - 2], chain.back());
        if (r.empty())
            break;
        // The next element is minus the remainder.
        chain.push_back(IntPolys::scale(positivePrimitive(r), BigInt(-1)));
    }
    return chain;
}

int signChanges(const std::vector<IntPoly>& chain, const BigRational& x)
{
    int changes = 0;
    int previous = 0;
    for (const IntPoly& p : chain) {
        const int s = sign(IntPolys::evaluate(p, x));
        if (s == 0)
            continue;
        if (previous != 0 && s != previous)
            ++changes;
        previous = s;
    }
    return changes;
}

int signChangesAtInfinity(const std::vector<IntPoly>& chain, bool positive)
{
    int changes = 0;
    int previous = 0;
    for (const IntPoly& p : chain) {
        int s = p.back().sign();
        if (!positive && IntPolys::degree(p) % 2 == 1)
            s = -s;
        if (previous != 0 && s != previous)
            ++changes;
        previous = s;
    }
    return changes;
}

// A power of two above every root (Cauchy's bound).
BigRational rootBound(const IntPoly& f)
{
    BigRational largest;
    const BigRational lead = BigRational(f.back()).abs();
    for (std::size_t i = 0; i + 1 < f.size(); ++i) {
        const BigRational ratio = BigRational(f[i]).abs() / lead;
        if (ratio > largest)
            largest = ratio;
    }
    BigRational bound(1);
    while (bound <= largest + BigRational(1))
        bound *= BigRational(2);
    return bound;
}

// Complex numbers in fixed point: the value is (re + i im) / 2^precision.
struct Fixed {
    BigInt re;
    BigInt im;
};

Fixed add(const Fixed& a, const Fixed& b) { return {a.re + b.re, a.im + b.im}; }
Fixed sub(const Fixed& a, const Fixed& b) { return {a.re - b.re, a.im - b.im}; }

Fixed mul(const Fixed& a, const Fixed& b, int precision)
{
    return {(a.re * b.re - a.im * b.im) >> std::size_t(precision),
            (a.re * b.im + a.im * b.re) >> std::size_t(precision)};
}

Fixed div(const Fixed& a, const Fixed& b, int precision)
{
    const BigInt denominator = b.re * b.re + b.im * b.im;
    if (denominator.isZero())
        throw std::domain_error("division by zero");
    return {((a.re * b.re + a.im * b.im) << std::size_t(precision)) / denominator,
            ((a.im * b.re - a.re * b.im) << std::size_t(precision)) / denominator};
}

void evaluateFixed(const IntPoly& f, const Fixed& z, int precision, Fixed* value, Fixed* derivative)
{
    Fixed v{f.back() << std::size_t(precision), 0};
    Fixed d{0, 0};
    for (std::size_t i = f.size() - 1; i-- > 0;) {
        d = add(mul(d, z, precision), v);
        v = add(mul(v, z, precision), Fixed{f[i] << std::size_t(precision), 0});
    }
    *value = v;
    *derivative = d;
}

BigRational fixedToRational(const BigInt& value, int precision)
{
    return BigRational(value, BigInt::powerOfTwo(std::size_t(precision)));
}

// A dyadic upper bound for sqrt(value), at 2^-bits resolution.
BigRational sqrtUpper(const BigRational& value, int bits)
{
    const BigInt scale = BigInt::powerOfTwo(std::size_t(2 * bits));
    BigInt scaled;
    BigInt remainder;
    BigInt::divMod(value.numerator() * scale, value.denominator(), &scaled, &remainder);
    if (!remainder.isZero())
        scaled += 1;
    BigInt root = isqrt(scaled);
    if (root * root < scaled)
        root += 1;
    return BigRational(root, BigInt::powerOfTwo(std::size_t(bits)));
}

// An exact inclusion radius n |f(z)| / |f'(z)| for a fixed-point z.
// Some root lies in the disk with this radius around z.
BigRational inclusionRadius(const IntPoly& f, const Fixed& z, int precision, bool* ok)
{
    const int n = IntPolys::degree(f);
    // F = sum a_k Z^k 2^(P(n-k)), D = sum k a_k Z^(k-1) 2^(P(n-k)), Z = X + iY.
    std::vector<Fixed> powers{{BigInt(1), BigInt(0)}};
    for (int k = 1; k <= n; ++k) {
        const Fixed& p = powers.back();
        powers.push_back({p.re * z.re - p.im * z.im, p.re * z.im + p.im * z.re});
    }
    Fixed value{0, 0};
    Fixed derivative{0, 0};
    for (int k = 0; k <= n; ++k) {
        const BigInt scale = f[std::size_t(k)] << std::size_t(precision * (n - k));
        value.re += powers[std::size_t(k)].re * scale;
        value.im += powers[std::size_t(k)].im * scale;
        if (k > 0) {
            const BigInt dScale = scale * BigInt(k);
            derivative.re += powers[std::size_t(k - 1)].re * dScale;
            derivative.im += powers[std::size_t(k - 1)].im * dScale;
        }
    }
    const BigInt valueNorm = value.re * value.re + value.im * value.im;
    const BigInt derivativeNorm = derivative.re * derivative.re + derivative.im * derivative.im;
    if (derivativeNorm.isZero()) {
        *ok = false;
        return BigRational();
    }
    *ok = true;
    const BigRational radiusSquared(valueNorm * BigInt(n) * BigInt(n),
                                    derivativeNorm * BigInt::powerOfTwo(std::size_t(2 * precision)));
    return sqrtUpper(radiusSquared, precision + 16);
}

} // namespace

RootIsolation::RootIsolation(const IntPoly& input, WorkControl& control)
{
    IntPoly f = IntPolys::primitivePart(input);
    if (IntPolys::degree(f) < 1)
        throw std::invalid_argument("constant polynomial");
    const IntPoly g = IntPolys::gcd(f, IntPolys::derivative(f), control);
    if (IntPolys::degree(g) > 0)
        IntPolys::divideExact(f, g, &f);
    m_f = IntPolys::primitivePart(f);
    isolateReal(control);
    isolateComplex(control);
    order(control);
}

void RootIsolation::isolateReal(WorkControl& control)
{
    const std::vector<IntPoly> chain = sturmChain(m_f, control);
    const BigRational bound = rootBound(m_f);
    struct Interval {
        BigRational a;
        BigRational b;
        int count;
    };
    const int total = signChangesAtInfinity(chain, false) - signChangesAtInfinity(chain, true);
    std::vector<Interval> pending{{-bound, bound, total}};
    std::vector<RootBox> found;
    while (!pending.empty()) {
        control.check();
        Interval interval = pending.back();
        pending.pop_back();
        if (interval.count == 0)
            continue;
        if (interval.count == 1) {
            found.push_back({interval.a, interval.b, BigRational(), BigRational(), true});
            continue;
        }
        BigRational middle = (interval.a + interval.b) / BigRational(2);
        // Keep exact roots away from the ends.
        for (int step = 3; IntPolys::evaluate(m_f, middle).isZero(); ++step)
            middle = middle + (interval.b - interval.a) / BigRational(BigInt::powerOfTwo(std::size_t(step)));
        const int atMiddle = signChanges(chain, middle);
        const int left = signChanges(chain, interval.a) - atMiddle;
        pending.push_back({middle, interval.b, interval.count - left});
        pending.push_back({interval.a, middle, left});
    }
    std::sort(found.begin(), found.end(), [](const RootBox& x, const RootBox& y) { return x.reLow < y.reLow; });
    m_realCount = int(found.size());
    m_roots = found;
}

void RootIsolation::isolateComplex(WorkControl& control)
{
    const int n = IntPolys::degree(m_f);
    const int pairs = (n - m_realCount) / 2;
    if (pairs == 0)
        return;
    const double bound = rootBound(m_f).toDouble();
    // Aberth's method in fixed point, then a check with inclusion disks.
    for (int precision = 64; precision <= 8192; precision *= 2) {
        control.check();
        std::vector<Fixed> z(static_cast<std::size_t>(n));
        const double scale = std::ldexp(1.0, 52);
        for (int k = 0; k < n; ++k) {
            const double angle = 6.283185307179586 * k / n + 0.4;
            const double radius = bound * 0.5;
            const BigInt re = BigInt(static_cast<long long>(std::cos(angle) * radius * scale));
            const BigInt im = BigInt(static_cast<long long>(std::sin(angle) * radius * scale));
            z[std::size_t(k)] = {precision >= 52 ? re << std::size_t(precision - 52) : re,
                                 precision >= 52 ? im << std::size_t(precision - 52) : im};
        }
        const Fixed one{BigInt::powerOfTwo(std::size_t(precision)), 0};
        const BigInt tolerance = BigInt::powerOfTwo(std::size_t(std::max(1, precision / 4)));
        for (int iteration = 0; iteration < 400 + 20 * n; ++iteration) {
            control.checkNow();
            BigInt largestStep;
            for (int k = 0; k < n; ++k) {
                control.check();
                Fixed value;
                Fixed derivative;
                evaluateFixed(m_f, z[std::size_t(k)], precision, &value, &derivative);
                if (value.re.isZero() && value.im.isZero())
                    continue;
                if (derivative.re.isZero() && derivative.im.isZero())
                    derivative = one;
                const Fixed newton = div(value, derivative, precision);
                Fixed sum{0, 0};
                for (int j = 0; j < n; ++j) {
                    if (j == k)
                        continue;
                    const Fixed difference = sub(z[std::size_t(k)], z[std::size_t(j)]);
                    if (difference.re.isZero() && difference.im.isZero())
                        continue;
                    sum = add(sum, div(one, difference, precision));
                }
                const Fixed denominator = sub(one, mul(newton, sum, precision));
                if (denominator.re.isZero() && denominator.im.isZero())
                    continue;
                const Fixed step = div(newton, denominator, precision);
                z[std::size_t(k)] = sub(z[std::size_t(k)], step);
                const BigInt size = step.re.abs() + step.im.abs();
                if (size > largestStep)
                    largestStep = size;
            }
            if (largestStep < tolerance)
                break;
        }
        // A few Newton steps polish each approximation.
        for (int round = 0; round < 6; ++round) {
            control.checkNow();
            for (Fixed& w : z) {
                Fixed value;
                Fixed derivative;
                evaluateFixed(m_f, w, precision, &value, &derivative);
                if (!(derivative.re.isZero() && derivative.im.isZero()))
                    w = sub(w, div(value, derivative, precision));
            }
        }
        // The roots in the upper half plane, with the largest imaginary parts.
        std::sort(z.begin(), z.end(), [](const Fixed& a, const Fixed& b) { return a.im > b.im; });
        std::vector<RootBox> upper;
        bool certified = true;
        for (int k = 0; k < pairs && certified; ++k) {
            control.checkNow();
            const Fixed& w = z[std::size_t(k)];
            bool ok = false;
            const BigRational radius = inclusionRadius(m_f, w, precision, &ok);
            const BigRational re = fixedToRational(w.re, precision);
            const BigRational im = fixedToRational(w.im, precision);
            // The disk must stay off the real axis.
            if (!ok || im - radius <= BigRational())
                certified = false;
            upper.push_back({re - radius, re + radius, im - radius, im + radius, false});
        }
        // The disks must not meet: then each holds exactly one root.
        for (std::size_t a = 0; certified && a < upper.size(); ++a) {
            for (std::size_t b = a + 1; certified && b < upper.size(); ++b) {
                const BigRational dx = upper[a].reMid() - upper[b].reMid();
                const BigRational dy = upper[a].imMid() - upper[b].imMid();
                const BigRational ra = (upper[a].reHigh - upper[a].reLow) / BigRational(2);
                const BigRational rb = (upper[b].reHigh - upper[b].reLow) / BigRational(2);
                if (dx * dx + dy * dy <= (ra + rb) * (ra + rb))
                    certified = false;
            }
        }
        if (!certified)
            continue;
        m_precision = precision;
        for (const RootBox& box : upper) {
            m_roots.push_back(box);
            m_roots.push_back({box.reLow, box.reHigh, -box.imHigh, -box.imLow, false});
        }
        return;
    }
    throw WorkStopped{StopReason::SizeLimit};
}

void RootIsolation::order(WorkControl& control)
{
    // Real roots are in order. Nonreal ones: by real part, then imaginary.
    std::vector<int> nonreal;
    for (int i = m_realCount; i < count(); ++i)
        nonreal.push_back(i);
    const auto disjointRe = [this](int a, int b) {
        return m_roots[std::size_t(a)].reHigh < m_roots[std::size_t(b)].reLow
            || m_roots[std::size_t(b)].reHigh < m_roots[std::size_t(a)].reLow;
    };
    // Refine until every pair of different real parts is told apart.
    for (int bits = 64; bits <= RealPartTieBits; bits *= 2) {
        bool undecided = false;
        for (std::size_t a = 0; a < nonreal.size(); ++a) {
            for (std::size_t b = a + 1; b < nonreal.size(); ++b) {
                const int x = nonreal[a];
                const int y = nonreal[b];
                // A conjugate pair shares its real part exactly.
                if (m_roots[std::size_t(x)].reLow == m_roots[std::size_t(y)].reLow
                    && m_roots[std::size_t(x)].reHigh == m_roots[std::size_t(y)].reHigh)
                    continue;
                if (!disjointRe(x, y))
                    undecided = true;
            }
        }
        if (!undecided)
            break;
        for (int index : nonreal)
            refineComplex(index, bits, control);
    }
    std::vector<RootBox> sorted(m_roots.begin() + m_realCount, m_roots.end());
    std::stable_sort(sorted.begin(), sorted.end(), [](const RootBox& a, const RootBox& b) {
        const bool tied = !(a.reHigh < b.reLow || b.reHigh < a.reLow);
        if (!tied)
            return a.reHigh < b.reLow;
        return a.imHigh < b.imLow;
    });
    std::copy(sorted.begin(), sorted.end(), m_roots.begin() + m_realCount);
    m_conjugates.assign(m_roots.size(), 0);
    for (int i = 0; i < count(); ++i) {
        m_conjugates[std::size_t(i)] = i;
        if (m_roots[std::size_t(i)].real)
            continue;
        for (int j = m_realCount; j < count(); ++j) {
            if (j != i && m_roots[std::size_t(j)].reLow == m_roots[std::size_t(i)].reLow
                && m_roots[std::size_t(j)].imLow == -m_roots[std::size_t(i)].imHigh)
                m_conjugates[std::size_t(i)] = j;
        }
    }
}

void RootIsolation::refineComplex(int index, int bits, WorkControl& control)
{
    // The conjugate keeps the mirror image of the box.
    int partner = -1;
    for (int j = m_realCount; j < count(); ++j) {
        const RootBox& other = m_roots[std::size_t(j)];
        const RootBox& self = m_roots[std::size_t(index)];
        if (j != index && other.reLow == self.reLow && other.reHigh == self.reHigh
            && other.imLow == -self.imHigh && other.imHigh == -self.imLow) {
            partner = j;
        }
    }
    refineOne(index, bits, control);
    if (partner >= 0) {
        const RootBox& self = m_roots[std::size_t(index)];
        m_roots[std::size_t(partner)] = {self.reLow, self.reHigh, -self.imHigh, -self.imLow, false};
    }
}

void RootIsolation::refineOne(int index, int bits, WorkControl& control)
{
    RootBox& box = m_roots[std::size_t(index)];
    const int precision = std::max(m_precision, bits + 32);
    Fixed z{(box.reMid() * BigRational(BigInt::powerOfTwo(std::size_t(precision)))).floor(),
            (box.imMid() * BigRational(BigInt::powerOfTwo(std::size_t(precision)))).floor()};
    const BigRational oldRadius = (box.reHigh - box.reLow) / BigRational(2);
    const BigRational oldRe = box.reMid();
    const BigRational oldIm = box.imMid();
    const BigRational target(BigInt(1), BigInt::powerOfTwo(std::size_t(bits + 1)));
    // A conjugate may already have the mirror of a refined box.
    if (oldRadius <= target)
        return;
    for (int step = 0; step < 200; ++step) {
        control.check();
        bool ok = false;
        const BigRational radius = inclusionRadius(m_f, z, precision, &ok);
        const BigRational re = fixedToRational(z.re, precision);
        const BigRational im = fixedToRational(z.im, precision);
        // The new disk must lie inside the old one, so it is the same root.
        const BigRational dx = re - oldRe;
        const BigRational dy = im - oldIm;
        const BigRational room = oldRadius - radius;
        if (ok && room > BigRational() && dx * dx + dy * dy < room * room && radius <= target) {
            box = {re - radius, re + radius, im - radius, im + radius, false};
            return;
        }
        Fixed value;
        Fixed derivative;
        evaluateFixed(m_f, z, precision, &value, &derivative);
        if (derivative.re.isZero() && derivative.im.isZero())
            break;
        z = sub(z, div(value, derivative, precision));
    }
}

const RootBox& RootIsolation::refine(int index, int bits, WorkControl& control)
{
    RootBox& box = m_roots.at(std::size_t(index));
    if (!box.real) {
        refineComplex(index, bits, control);
        return box;
    }
    const BigRational target(BigInt(1), BigInt::powerOfTwo(std::size_t(bits)));
    int lowSign = IntPolys::evaluate(m_f, box.reLow).sign();
    while (box.reHigh - box.reLow > target) {
        control.check();
        const BigRational middle = (box.reLow + box.reHigh) / BigRational(2);
        const int s = IntPolys::evaluate(m_f, middle).sign();
        if (s == 0) {
            box.reLow = middle;
            box.reHigh = middle;
            break;
        }
        if (s == lowSign) {
            box.reLow = middle;
        } else {
            box.reHigh = middle;
        }
        lowSign = IntPolys::evaluate(m_f, box.reLow).sign();
    }
    return box;
}

std::string RootIsolations::decimal(const BigRational& value, int digits)
{
    if (value.isZero())
        return "0";
    const bool negative = value.isNegative();
    const BigRational magnitude = value.abs();
    // Find e with 10^e <= magnitude < 10^(e+1).
    int e = int(std::floor((magnitude.numerator().log2Abs() - magnitude.denominator().log2Abs()) / std::log2(10.0)));
    auto scaled = [&](int exponent) {
        const int shift = digits - 1 - exponent;
        BigRational x = magnitude;
        if (shift >= 0)
            x *= BigRational(pow(BigInt(10), unsigned(shift)));
        else
            x /= BigRational(pow(BigInt(10), unsigned(-shift)));
        return (x + BigRational(BigInt(1), BigInt(2))).floor();
    };
    BigInt mantissa = scaled(e);
    std::string text = mantissa.toString();
    if (int(text.size()) > digits) {
        ++e;
        mantissa = scaled(e);
        text = mantissa.toString();
    } else if (int(text.size()) < digits) {
        --e;
        mantissa = scaled(e);
        text = mantissa.toString();
    }
    std::string result = negative ? "-" : "";
    result += text.substr(0, 1);
    if (text.size() > 1)
        result += "." + text.substr(1);
    result += "e" + std::to_string(e);
    return result;
}

} // namespace Algebra
