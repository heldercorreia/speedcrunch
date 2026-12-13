// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/polynomialsplit.h"

#include "math/algebra/rootisolation.h"

#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <stdexcept>

namespace Algebra {

namespace {

using Radical = RadicalExpression;

SplitFactor linear(const Radical& root)
{
    return {{-root, Radical(1)}};
}

SplitFactor quadratic(const Radical& constant, const Radical& linearCoefficient)
{
    return {{constant, linearCoefficient, Radical(1)}};
}

SplitFactor rationalFactor(const IntPoly& g)
{
    SplitFactor factor;
    for (const BigInt& c : g)
        factor.coefficients.emplace_back(BigRational(c));
    return factor;
}

// The sign of a + b*sqrt(m) for m > 0, exactly.
int surdSign(const BigRational& a, const BigRational& b, const BigRational& m)
{
    const int sa = a.sign();
    const int sb = b.sign();
    if (sb == 0)
        return sa;
    if (sa == 0 || sa == sb)
        return sb;
    // Opposite signs: compare a^2 with b^2 m.
    const int c = compare(a * a, b * b * m);
    return c == 0 ? 0 : (c > 0 ? sa : sb);
}

// Reads a + b*sqrt(m) back from an expression with one square root term.
bool asSurd(const Radical& value, BigRational* a, BigRational* b, BigRational* m)
{
    if (value.terms().size() != 1)
        return false;
    const auto root = value.terms().front().monomial.squareRootOf();
    if (!root)
        return false;
    *a = value.rational();
    *b = value.terms().front().coefficient;
    *m = BigRational(*root);
    return true;
}

// Phi_n for small n, by dividing x^n - 1 by Phi_d for every proper d | n.
IntPoly cyclotomic(int n)
{
    IntPoly result(std::size_t(n + 1));
    result[0] = -1;
    result[std::size_t(n)] = 1;
    for (int d = 1; d < n; ++d) {
        if (n % d == 0) {
            IntPoly quotient;
            IntPolys::divideExact(result, cyclotomic(d), &quotient);
            result = quotient;
        }
    }
    return result;
}

int eulerPhi(int n)
{
    int result = n;
    for (int p = 2; p * p <= n; ++p) {
        if (n % p == 0) {
            while (n % p == 0)
                n /= p;
            result -= result / p;
        }
    }
    if (n > 1)
        result -= result / n;
    return result;
}

// The n with g = Phi_n, for n up to 120, or 0.
int cyclotomicIndex(const IntPoly& g)
{
    const int degree = IntPolys::degree(g);
    if (!g.back().isOne())
        return 0;
    for (int n = 3; n <= 120; ++n) {
        if (eulerPhi(n) == degree && cyclotomic(n) == g)
            return n;
    }
    return 0;
}

Split splitQuadratic(const IntPoly& g, SplitTarget target)
{
    const BigRational a(g[2]);
    const BigRational b(g[1]);
    const BigRational c(g[0]);
    const BigRational discriminant = b * b - a * c * BigRational(4);
    if (discriminant.isNegative() && target == SplitTarget::Real)
        return Split{1, {rationalFactor(g)}};
    const Radical base(-b / (a * BigRational(2)));
    Radical root = Radicals::realRoot(discriminant.abs(), 2).scaled((a * BigRational(2)).inverse());
    if (discriminant.isNegative())
        root = root * Radical::imaginaryUnit();
    return Split{a, {linear(base - root), linear(base + root)}};
}

// The roots of a real quadratic x^2 + c1 x + c0 without real roots:
// -c1/2 +- i*sqrt(c0 - c1^2/4).
void appendComplexRoots(const SplitFactor& quadratic, Split* split)
{
    const Radical& c0 = quadratic.coefficients[0];
    const Radical& c1 = quadratic.coefficients[1];
    const Radical base = c1.scaled(BigRational(-1, 2));
    const Radical root = Radicals::squareRoot(c0 - c1 * c1.scaled(BigRational(1, 4))) * Radical::imaginaryUnit();
    split->factors.push_back(linear(base - root));
    split->factors.push_back(linear(base + root));
}

// Splits the quadratic factors of a real split into linear ones.
Split complexified(const Split& real)
{
    Split split{real.scale, {}};
    for (const SplitFactor& factor : real.factors) {
        if (factor.coefficients.size() == 3)
            appendComplexRoots(factor, &split);
        else
            split.factors.push_back(factor);
    }
    return split;
}

// a x^n + c: the roots are r * exp(i*theta) with |q|^(1/n) = r.
std::optional<Split> splitBinomial(const IntPoly& g)
{
    const int n = IntPolys::degree(g);
    for (int i = 1; i < n; ++i) {
        if (!g[std::size_t(i)].isZero())
            return std::nullopt;
    }
    const BigRational q = BigRational(-g[0]) / BigRational(g.back());
    const Radical r = Radicals::realRoot(q.abs(), n);
    const Radical r2 = Radicals::realRoot(q * q, n);
    Split split{BigRational(g.back()), {}};
    // Angles pi*k/n: q > 0 has k even, q < 0 has k odd.
    const int parity = q.isNegative() ? 1 : 0;
    // Angles from 0 to pi: 0 and pi are real roots, the others stand for
    // a conjugate pair each.
    for (int k = parity; k <= n; k += 2) {
        if (k == 0) {
            split.factors.push_back(linear(r));
        } else if (k == n) {
            split.factors.push_back(linear(-r));
        } else {
            const auto c = Radicals::cosPi(k, n);
            if (!c)
                return std::nullopt;
            split.factors.push_back(quadratic(r2, (r * *c).scaled(-2)));
        }
    }
    return split;
}

// a x^n + c over C: the roots are r * (cos(pi k/n) + i sin(pi k/n)).
std::optional<Split> splitComplexBinomial(const IntPoly& g)
{
    const int n = IntPolys::degree(g);
    for (int i = 1; i < n; ++i) {
        if (!g[std::size_t(i)].isZero())
            return std::nullopt;
    }
    const BigRational q = BigRational(-g[0]) / BigRational(g.back());
    const Radical r = Radicals::realRoot(q.abs(), n);
    Split split{BigRational(g.back()), {}};
    const int parity = q.isNegative() ? 1 : 0;
    for (int k = parity; k < 2 * n; k += 2) {
        // sin(pi k/n) = cos(pi (n - 2k)/(2n)).
        const auto c = Radicals::cosPi(k, n);
        const auto s = Radicals::cosPi(n - 2 * k, 2 * n);
        if (!c || !s)
            return std::nullopt;
        split.factors.push_back(linear(r * (*c + *s * Radical::imaginaryUnit())));
    }
    return split;
}

std::optional<Split> splitComplexCyclotomic(const IntPoly& g)
{
    const int n = cyclotomicIndex(g);
    if (n == 0)
        return std::nullopt;
    Split split{1, {}};
    for (int k = 1; k < n; ++k) {
        if (std::gcd(k, n) != 1)
            continue;
        const auto c = Radicals::cosPi(2 * k, n);
        const auto s = Radicals::cosPi(n - 4 * k, 2 * n);
        if (!c || !s)
            return std::nullopt;
        split.factors.push_back(linear(*c + *s * Radical::imaginaryUnit()));
    }
    return split;
}

std::optional<Split> splitCyclotomic(const IntPoly& g)
{
    const int n = cyclotomicIndex(g);
    if (n == 0)
        return std::nullopt;
    Split split{1, {}};
    // Conjugate roots exp(+-2 pi i k/n), gcd(k, n) = 1, k < n/2.
    for (int k = 1; 2 * k < n; ++k) {
        if (std::gcd(k, n) != 1)
            continue;
        const auto c = Radicals::cosPi(2 * k, n);
        if (!c)
            return std::nullopt;
        split.factors.push_back(quadratic(Radical(1), c->scaled(-2)));
    }
    return split;
}

// a x^4 + b x^2 + c.
std::optional<Split> splitEvenQuartic(const IntPoly& g, SplitTarget target)
{
    if (IntPolys::degree(g) != 4 || !g[1].isZero() || !g[3].isZero())
        return std::nullopt;
    const BigRational lead(g[4]);
    const BigRational p = BigRational(g[2]) / lead;
    const BigRational q = BigRational(g[0]) / lead;
    const BigRational discriminant = p * p - q * BigRational(4);
    Split split{lead, {}};
    if (discriminant.isNegative() && target == SplitTarget::Complex) {
        // x^2 = u with |u| = s = sqrt(q) and Re u = -p/2, so the roots are
        // +-sqrt((s - p/2)/2) +- i*sqrt((s + p/2)/2).
        const Radical s = Radicals::realRoot(q, 2);
        const Radical re = Radicals::squareRoot((s - Radical(p / BigRational(2))).scaled(BigRational(1, 2)));
        const Radical im = Radicals::squareRoot((s + Radical(p / BigRational(2))).scaled(BigRational(1, 2)))
            * Radical::imaginaryUnit();
        for (const Radical& root : {-re - im, -re + im, re - im, re + im})
            split.factors.push_back(linear(root));
        return split;
    }
    if (discriminant.isNegative()) {
        // x^4 + p x^2 + q = (x^2 + s)^2 - (2s - p) x^2 with s = sqrt(q).
        const Radical s = Radicals::realRoot(q, 2);
        const Radical t = Radicals::squareRoot(s.scaled(2) - Radical(p));
        split.factors.push_back(quadratic(s, -t));
        split.factors.push_back(quadratic(s, t));
        return split;
    }
    // x^2 = u with u = (-p +- sqrt(D)) / 2.
    for (int sign : {-1, 1}) {
        const BigRational a = -p / BigRational(2);
        const BigRational b(sign, 2);
        const Radical u = Radical(a) + Radicals::realRoot(discriminant, 2).scaled(b);
        BigRational ua;
        BigRational ub;
        BigRational um;
        int s = u.isRational() ? u.rational().sign() : 0;
        if (!u.isRational()) {
            if (!asSurd(u, &ua, &ub, &um))
                return std::nullopt;
            s = surdSign(ua, ub, um);
        }
        if (s > 0) {
            const Radical root = Radicals::squareRoot(u);
            split.factors.push_back(linear(-root));
            split.factors.push_back(linear(root));
        } else {
            split.factors.push_back(quadratic(-u, Radical(0)));
        }
    }
    return split;
}

Split splitGeneral(const IntPoly& g, SplitTarget target, const PolynomialSplit::RootText& rootText,
                   WorkControl& control)
{
    RootIsolation roots(g, control);
    Split split{BigRational(g.back()), {}};
    for (int k = 0; k < roots.count(); ++k) {
        const RootBox& box = roots.refine(k, 80, control);
        const std::string text = rootText(k + 1);
        const std::complex<long double> value(static_cast<long double>(box.reMid().toDouble()),
                                              static_cast<long double>(box.imMid().toDouble()));
        if (box.real || target == SplitTarget::Complex) {
            split.factors.push_back(linear(Radical::named(text, value)));
            continue;
        }
        // One quadratic per conjugate pair, from its first root.
        if (roots.conjugate(k) < k)
            continue;
        const Radical realPart = Radical::named("real(" + text + ")", {value.real(), 0});
        const Radical normSquared = Radical::named("abs(" + text + ")^2", {std::norm(value), 0});
        split.factors.push_back(quadratic(normSquared, realPart.scaled(-2)));
    }
    return split;
}

} // namespace

Split PolynomialSplit::splitIrreducible(const IntPoly& g, SplitTarget target, const RootText& rootText,
                                        WorkControl& control)
{
    const int n = IntPolys::degree(g);
    if (n < 1)
        throw std::invalid_argument("constant polynomial");
    if (n == 1)
        return Split{1, {rationalFactor(g)}};
    if (n == 2)
        return splitQuadratic(g, target);
    if (target == SplitTarget::Real) {
        if (const auto split = splitBinomial(g))
            return *split;
        if (const auto split = splitCyclotomic(g))
            return *split;
        if (const auto split = splitEvenQuartic(g, target))
            return *split;
    } else {
        if (const auto split = splitComplexBinomial(g))
            return *split;
        if (const auto split = splitComplexCyclotomic(g))
            return *split;
        if (const auto split = splitEvenQuartic(g, target))
            return complexified(*split);
    }
    return splitGeneral(g, target, rootText, control);
}

} // namespace Algebra
