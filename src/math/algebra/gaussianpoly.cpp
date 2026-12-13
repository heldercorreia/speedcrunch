// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/gaussianpoly.h"

#include "math/algebra/radicalexpression.h"
#include "math/algebra/rootisolation.h"

#include <algorithm>
#include <complex>
#include <numeric>
#include <stdexcept>

namespace Algebra {

GaussianRational GaussianRational::inverse() const
{
    const BigRational n = norm();
    if (n.isZero())
        throw std::domain_error("division by zero");
    return {re / n, -im / n};
}

namespace {

using Radical = RadicalExpression;

void trim(GaussianPoly& f)
{
    while (!f.empty() && f.back().isZero())
        f.pop_back();
}

GaussianPoly subtract(GaussianPoly a, const GaussianPoly& b)
{
    if (a.size() < b.size())
        a.resize(b.size());
    for (std::size_t k = 0; k < b.size(); ++k)
        a[k] = a[k] - b[k];
    trim(a);
    return a;
}

GaussianPoly derivative(const GaussianPoly& f)
{
    GaussianPoly result;
    for (std::size_t k = 1; k < f.size(); ++k)
        result.push_back(f[k] * GaussianRational(BigRational(static_cast<long long>(k))));
    trim(result);
    return result;
}

void divMod(const GaussianPoly& a, const GaussianPoly& b, GaussianPoly* quotient, GaussianPoly* remainder)
{
    GaussianPoly r = a;
    GaussianPoly q;
    const int db = GaussianPolys::degree(b);
    if (db < 0)
        throw std::domain_error("division by zero");
    const GaussianRational inverseLead = b.back().inverse();
    if (GaussianPolys::degree(r) >= db)
        q.resize(std::size_t(GaussianPolys::degree(r) - db + 1));
    while (GaussianPolys::degree(r) >= db) {
        const int shift = GaussianPolys::degree(r) - db;
        const GaussianRational c = r.back() * inverseLead;
        q[std::size_t(shift)] = c;
        for (int k = 0; k <= db; ++k)
            r[std::size_t(k + shift)] = r[std::size_t(k + shift)] - c * b[std::size_t(k)];
        trim(r);
    }
    trim(q);
    if (quotient)
        *quotient = q;
    if (remainder)
        *remainder = r;
}

GaussianPoly quotient(const GaussianPoly& a, const GaussianPoly& b)
{
    GaussianPoly q;
    divMod(a, b, &q, nullptr);
    return q;
}

// Integer coefficients with the same roots, for a polynomial whose
// coefficients are all real.
IntPoly toIntPoly(const GaussianPoly& f)
{
    BigInt common = 1;
    for (const GaussianRational& c : f)
        common = common / gcd(common, c.re.denominator()) * c.re.denominator();
    IntPoly result;
    for (const GaussianRational& c : f)
        result.push_back((c.re * BigRational(common)).numerator());
    return IntPolys::primitivePart(result);
}

GaussianPoly fromIntPoly(const IntPoly& f)
{
    GaussianPoly result;
    for (const BigInt& c : f)
        result.emplace_back(BigRational(c));
    return GaussianPolys::monic(result);
}

GaussianPoly conjugate(GaussianPoly f)
{
    for (GaussianRational& c : f)
        c = c.conjugate();
    return f;
}

// f * conj(f) as a polynomial with integer coefficients.
IntPoly norm(const GaussianPoly& f)
{
    return toIntPoly(GaussianPolys::multiply(f, conjugate(f)));
}

Radical toRadical(const GaussianRational& c)
{
    return Radical(c.re) + Radical(c.im) * Radical::imaginaryUnit();
}

// sqrt(w) for a nonzero w: sqrt((|w|+a)/2) + i sgn(b) sqrt((|w|-a)/2).
Radical gaussianSquareRoot(const GaussianRational& w)
{
    if (w.im.isZero()) {
        if (w.re.isNegative())
            return Radicals::realRoot(-w.re, 2) * Radical::imaginaryUnit();
        return Radicals::realRoot(w.re, 2);
    }
    const Radical modulus = Radicals::realRoot(w.norm(), 2);
    const Radical real = Radicals::squareRoot((modulus + Radical(w.re)).scaled(BigRational(1, 2)));
    const Radical imaginary = Radicals::squareRoot((modulus - Radical(w.re)).scaled(BigRational(1, 2)));
    return real + imaginary.scaled(w.im.isNegative() ? -1 : 1) * Radical::imaginaryUnit();
}

std::complex<long double> evaluate(const GaussianPoly& f, std::complex<long double> x)
{
    std::complex<long double> result = 0;
    for (auto it = f.rbegin(); it != f.rend(); ++it) {
        result = result * x
            + std::complex<long double>(static_cast<long double>(it->re.toDouble()),
                                        static_cast<long double>(it->im.toDouble()));
    }
    return result;
}

SplitFactor linear(const Radical& root)
{
    return {{-root, Radical(1)}};
}

} // namespace

int GaussianPolys::degree(const GaussianPoly& f)
{
    return int(f.size()) - 1;
}

GaussianPoly GaussianPolys::multiply(const GaussianPoly& a, const GaussianPoly& b)
{
    if (a.empty() || b.empty())
        return {};
    GaussianPoly result(a.size() + b.size() - 1);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].isZero())
            continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            result[i + j] = result[i + j] + a[i] * b[j];
    }
    trim(result);
    return result;
}

GaussianPoly GaussianPolys::monic(const GaussianPoly& f)
{
    if (f.empty())
        return f;
    const GaussianRational inverseLead = f.back().inverse();
    GaussianPoly result;
    for (const GaussianRational& c : f)
        result.push_back(c * inverseLead);
    return result;
}

GaussianPoly GaussianPolys::shifted(const GaussianPoly& f, const GaussianRational& c)
{
    // Horner: result = result * (x + c) + coefficient.
    GaussianPoly result;
    for (auto it = f.rbegin(); it != f.rend(); ++it) {
        GaussianPoly next(result.size() + 1);
        for (std::size_t k = 0; k < result.size(); ++k) {
            next[k + 1] = next[k + 1] + result[k];
            next[k] = next[k] + result[k] * c;
        }
        next[0] = next[0] + *it;
        trim(next);
        result = next;
    }
    return result;
}

GaussianPoly GaussianPolys::gcd(GaussianPoly a, GaussianPoly b, WorkControl& control)
{
    trim(a);
    trim(b);
    while (!b.empty()) {
        control.check();
        GaussianPoly r;
        divMod(a, b, nullptr, &r);
        a = std::move(b);
        b = std::move(r);
    }
    return monic(a);
}

bool GaussianPolys::isRational(const GaussianPoly& f)
{
    return std::all_of(f.begin(), f.end(), [](const GaussianRational& c) { return c.im.isZero(); });
}

std::vector<std::pair<GaussianPoly, int>> GaussianPolys::squareFree(const GaussianPoly& f, WorkControl& control)
{
    // Yun's algorithm.
    std::vector<std::pair<GaussianPoly, int>> result;
    const GaussianPoly df = derivative(f);
    const GaussianPoly a0 = gcd(f, df, control);
    GaussianPoly b = quotient(f, a0);
    GaussianPoly c = quotient(df, a0);
    GaussianPoly d = subtract(c, derivative(b));
    for (int multiplicity = 1; degree(b) > 0; ++multiplicity) {
        control.check();
        const GaussianPoly a = gcd(b, d, control);
        b = quotient(b, a);
        c = quotient(d, a);
        d = subtract(c, derivative(b));
        if (degree(a) > 0)
            result.push_back({monic(a), multiplicity});
    }
    return result;
}

std::vector<GaussianPoly> GaussianPolys::factorSquareFree(const GaussianPoly& f, WorkControl& control,
                                                         bool* complete)
{
    *complete = true;
    if (degree(f) <= 1)
        return {monic(f)};
    if (isRational(f)) {
        // Factors over Q, and then each factor over Q(i) through its norm.
        std::vector<GaussianPoly> result;
        bool rationalComplete = true;
        for (const IntPoly& g : IntPolys::factorSquareFree(toIntPoly(f), control, &rationalComplete)) {
            if (IntPolys::degree(g) <= 1) {
                result.push_back(fromIntPoly(g));
                continue;
            }
            // g splits over Q(i) when g(x) = h(x) conj(h)(x); find h with a
            // shift that makes the norm square-free.
            bool partComplete = true;
            const GaussianPoly gg = fromIntPoly(g);
            std::vector<GaussianPoly> parts;
            for (long long s = 1; s <= 8 && parts.empty(); ++s) {
                const GaussianRational shift(BigRational(0), BigRational(s));
                const GaussianPoly shiftedG = shifted(gg, -shift);
                const IntPoly n = norm(shiftedG);
                if (IntPolys::degree(IntPolys::gcd(n, IntPolys::derivative(n), control)) > 0)
                    continue;
                for (const IntPoly& factor : IntPolys::factorSquareFree(n, control, &partComplete)) {
                    const GaussianPoly common = gcd(shiftedG, fromIntPoly(factor), control);
                    if (degree(common) > 0)
                        parts.push_back(shifted(common, shift));
                }
            }
            if (parts.empty())
                parts.push_back(gg);
            *complete = *complete && partComplete;
            result.insert(result.end(), parts.begin(), parts.end());
        }
        *complete = *complete && rationalComplete;
        return result;
    }
    for (long long s = 0; s <= 16; ++s) {
        // F(x) = f(x - s i) has a square-free norm for all but a few s.
        const GaussianRational shift(BigRational(0), BigRational(s));
        const GaussianPoly g = shifted(f, -shift);
        const IntPoly n = norm(g);
        if (IntPolys::degree(IntPolys::gcd(n, IntPolys::derivative(n), control)) > 0)
            continue;
        std::vector<GaussianPoly> result;
        for (const IntPoly& factor : IntPolys::factorSquareFree(n, control, complete)) {
            const GaussianPoly common = gcd(g, fromIntPoly(factor), control);
            if (degree(common) > 0)
                result.push_back(shifted(common, shift));
        }
        return result;
    }
    *complete = false;
    return {monic(f)};
}

Split GaussianPolys::splitIrreducible(const GaussianPoly& h, const GaussianRootText& rootText,
                                      WorkControl& control)
{
    const int n = degree(h);
    if (n < 1)
        throw std::invalid_argument("constant polynomial");
    const GaussianPoly f = monic(h);
    if (n == 1)
        return Split{1, {linear(toRadical(-f[0]))}};
    if (isRational(f)) {
        const IntPoly g = toIntPoly(f);
        Split split = PolynomialSplit::splitIrreducible(
            g, SplitTarget::Complex, [&](int index) { return rootText(g, index); }, control);
        split.scale = 1;
        return split;
    }
    if (n == 2) {
        // x^2 + b x + c: -b/2 +- sqrt(b^2/4 - c).
        const GaussianRational half(BigRational(1, 2));
        const GaussianRational base = -(f[1] * half);
        const Radical root = gaussianSquareRoot(base * base - f[0]);
        const Radical center = toRadical(base);
        return Split{1, {linear(center - root), linear(center + root)}};
    }
    // The roots of f are roots of its norm, which is irreducible over Q.
    const IntPoly g = norm(f);
    RootIsolation roots(g, control);
    const GaussianPoly other = conjugate(f);
    struct Candidate {
        int index;
        long double ratio;
        std::complex<long double> value;
    };
    std::vector<Candidate> candidates;
    for (int k = 0; k < roots.count(); ++k) {
        const RootBox& box = roots.refine(k, 64, control);
        const std::complex<long double> x(static_cast<long double>(box.reMid().toDouble()),
                                          static_cast<long double>(box.imMid().toDouble()));
        const long double mine = std::abs(evaluate(f, x));
        const long double theirs = std::abs(evaluate(other, x));
        candidates.push_back({k, mine / (theirs + 1e-300L), x});
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.ratio < b.ratio; });
    candidates.resize(std::size_t(n));
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.index < b.index; });
    Split split{1, {}};
    for (const Candidate& candidate : candidates)
        split.factors.push_back(linear(Radical::named(rootText(g, candidate.index + 1), candidate.value)));
    return split;
}

} // namespace Algebra
