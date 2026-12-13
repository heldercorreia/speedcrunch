// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/intpoly.h"

#include "math/algebra/integerfactorization.h"

#include <algorithm>
#include <stdexcept>

namespace Algebra {

namespace IntPolys {

int degree(const IntPoly& f)
{
    return int(f.size()) - 1;
}

void trim(IntPoly& f)
{
    while (!f.empty() && f.back().isZero())
        f.pop_back();
}

const BigInt& leading(const IntPoly& f)
{
    static const BigInt zero;
    return f.empty() ? zero : f.back();
}

IntPoly add(const IntPoly& a, const IntPoly& b)
{
    IntPoly result(std::max(a.size(), b.size()));
    for (std::size_t i = 0; i < result.size(); ++i) {
        if (i < a.size())
            result[i] += a[i];
        if (i < b.size())
            result[i] += b[i];
    }
    trim(result);
    return result;
}

IntPoly subtract(const IntPoly& a, const IntPoly& b)
{
    IntPoly result(std::max(a.size(), b.size()));
    for (std::size_t i = 0; i < result.size(); ++i) {
        if (i < a.size())
            result[i] += a[i];
        if (i < b.size())
            result[i] -= b[i];
    }
    trim(result);
    return result;
}

IntPoly multiply(const IntPoly& a, const IntPoly& b)
{
    if (a.empty() || b.empty())
        return {};
    IntPoly result(a.size() + b.size() - 1);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].isZero())
            continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            result[i + j] += a[i] * b[j];
    }
    trim(result);
    return result;
}

IntPoly scale(const IntPoly& a, const BigInt& factor)
{
    IntPoly result;
    if (factor.isZero())
        return result;
    result.reserve(a.size());
    for (const BigInt& c : a)
        result.push_back(c * factor);
    return result;
}

IntPoly derivative(const IntPoly& f)
{
    IntPoly result;
    for (std::size_t i = 1; i < f.size(); ++i)
        result.push_back(f[i] * BigInt(static_cast<unsigned long long>(i)));
    trim(result);
    return result;
}

BigInt content(const IntPoly& f)
{
    BigInt g;
    for (const BigInt& c : f) {
        g = Algebra::gcd(g, c);
        if (g.isOne())
            break;
    }
    return g;
}

IntPoly primitivePart(const IntPoly& f)
{
    if (f.empty())
        return f;
    BigInt c = content(f);
    if (f.back().isNegative())
        c = -c;
    IntPoly result;
    result.reserve(f.size());
    for (const BigInt& coefficient : f)
        result.push_back(coefficient / c);
    return result;
}

bool divideExact(const IntPoly& a, const IntPoly& b, IntPoly* quotient)
{
    if (b.empty())
        throw std::domain_error("division by zero polynomial");
    if (a.empty()) {
        if (quotient)
            quotient->clear();
        return true;
    }
    if (a.size() < b.size())
        return false;
    IntPoly remainder = a;
    IntPoly q(a.size() - b.size() + 1);
    const BigInt& lead = b.back();
    for (std::size_t k = q.size(); k-- > 0;) {
        BigInt c;
        BigInt r;
        BigInt::divMod(remainder[k + b.size() - 1], lead, &c, &r);
        if (!r.isZero())
            return false;
        q[k] = c;
        if (c.isZero())
            continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            remainder[k + j] -= c * b[j];
    }
    trim(remainder);
    if (!remainder.empty())
        return false;
    trim(q);
    if (quotient)
        *quotient = std::move(q);
    return true;
}

IntPoly pseudoRemainder(const IntPoly& a, const IntPoly& b)
{
    IntPoly r = a;
    const int db = degree(b);
    const BigInt& lead = b.back();
    while (degree(r) >= db) {
        const int shift = degree(r) - db;
        const BigInt c = r.back();
        for (BigInt& coefficient : r)
            coefficient *= lead;
        for (int j = 0; j <= db; ++j)
            r[std::size_t(j + shift)] -= c * b[std::size_t(j)];
        trim(r);
    }
    return r;
}

namespace {

BigInt maxCoefficient(const IntPoly& f)
{
    BigInt result;
    for (const BigInt& c : f) {
        if (compareMagnitude(c, result) > 0)
            result = c.abs();
    }
    return result;
}

// The heuristic gcd (Char, Geddes and Gonnet) of primitive polynomials:
// evaluate at a large integer, take the integer gcd and read the digits.
bool heuristicGcd(const IntPoly& a, const IntPoly& b, IntPoly* result, WorkControl& control)
{
    const int degree = std::max(IntPolys::degree(a), IntPolys::degree(b));
    BigInt xi = std::min(maxCoefficient(a), maxCoefficient(b)) * 2 + 29;
    for (int attempt = 0; attempt < 6; ++attempt) {
        control.check();
        if (xi.bitLength() * std::size_t(degree) > 200000)
            return false;
        BigInt value = Algebra::gcd(IntPolys::evaluate(a, xi), IntPolys::evaluate(b, xi));
        IntPoly candidate;
        while (!value.isZero()) {
            BigInt digit = value.mod(xi);
            if (digit * 2 > xi)
                digit -= xi;
            candidate.push_back(digit);
            value = (value - digit) / xi;
        }
        IntPolys::trim(candidate);
        if (!candidate.empty()) {
            candidate = IntPolys::primitivePart(candidate);
            if (IntPolys::divideExact(a, candidate, nullptr) && IntPolys::divideExact(b, candidate, nullptr)) {
                *result = candidate;
                return true;
            }
        }
        xi = xi * 73794 / 27011;
    }
    return false;
}

} // namespace

IntPoly gcd(const IntPoly& a, const IntPoly& b, WorkControl& control)
{
    if (a.empty())
        return primitivePart(b);
    if (b.empty())
        return primitivePart(a);
    IntPoly fast;
    if (heuristicGcd(primitivePart(a), primitivePart(b), &fast, control))
        return fast;
    IntPoly x = primitivePart(a);
    IntPoly y = primitivePart(b);
    if (degree(x) < degree(y))
        std::swap(x, y);
    while (!y.empty()) {
        control.check();
        if (degree(y) == 0)
            return IntPoly{BigInt(1)};
        IntPoly r = primitivePart(pseudoRemainder(x, y));
        x = std::move(y);
        y = std::move(r);
    }
    return primitivePart(x);
}

BigInt evaluate(const IntPoly& f, const BigInt& x)
{
    BigInt result;
    for (std::size_t i = f.size(); i-- > 0;)
        result = result * x + f[i];
    return result;
}

BigRational evaluate(const IntPoly& f, const BigRational& x)
{
    // Horner with a common denominator: sum f_i p^i q^(n-i) / q^n.
    const BigInt& p = x.numerator();
    const BigInt& q = x.denominator();
    BigInt numerator;
    BigInt qPower = 1;
    for (std::size_t i = f.size(); i-- > 0;) {
        numerator = numerator * p + f[i] * qPower;
        qPower *= q;
    }
    return BigRational(numerator, f.empty() ? BigInt(1) : pow(q, unsigned(f.size() - 1)));
}

BigInt normSquared(const IntPoly& f)
{
    BigInt sum;
    for (const BigInt& c : f)
        sum += c * c;
    return sum;
}

std::vector<std::pair<IntPoly, int>> squareFree(const IntPoly& f, WorkControl& control)
{
    std::vector<std::pair<IntPoly, int>> result;
    if (degree(f) < 1)
        return result;
    const IntPoly fp = derivative(f);
    const IntPoly a0 = gcd(f, fp, control);
    IntPoly b;
    IntPoly c;
    if (!divideExact(f, a0, &b) || !divideExact(fp, a0, &c))
        throw std::logic_error("square-free decomposition failed");
    IntPoly d = subtract(c, derivative(b));
    for (int i = 1; degree(b) > 0; ++i) {
        control.check();
        const IntPoly a = d.empty() ? primitivePart(b) : gcd(b, d, control);
        IntPoly nextB;
        IntPoly nextC;
        if (!divideExact(b, a, &nextB) || !divideExact(d, a, &nextC))
            throw std::logic_error("square-free decomposition failed");
        if (degree(a) > 0)
            result.emplace_back(primitivePart(a), i);
        b = std::move(nextB);
        d = subtract(nextC, derivative(b));
    }
    return result;
}

} // namespace IntPolys

namespace ModPolys {

void trim(Poly& f)
{
    while (!f.empty() && f.back() == 0)
        f.pop_back();
}

Poly reduce(const IntPoly& f, std::uint64_t p)
{
    Poly result(f.size());
    const BigInt modulus(static_cast<unsigned long long>(p));
    for (std::size_t i = 0; i < f.size(); ++i)
        result[i] = f[i].mod(modulus).magnitudeLow64();
    trim(result);
    return result;
}

std::uint64_t inverse(std::uint64_t a, std::uint64_t p)
{
    return powMod64(a % p, p - 2, p);
}

Poly multiply(const Poly& a, const Poly& b, std::uint64_t p)
{
    if (a.empty() || b.empty())
        return {};
    Poly result(a.size() + b.size() - 1, 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!a[i])
            continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            result[i + j] = (result[i + j] + a[i] * b[j]) % p;
    }
    trim(result);
    return result;
}

Poly subtract(const Poly& a, const Poly& b, std::uint64_t p)
{
    Poly result(std::max(a.size(), b.size()), 0);
    for (std::size_t i = 0; i < result.size(); ++i) {
        const std::uint64_t x = i < a.size() ? a[i] : 0;
        const std::uint64_t y = i < b.size() ? b[i] : 0;
        result[i] = (x + p - y) % p;
    }
    trim(result);
    return result;
}

void divMod(const Poly& a, const Poly& b, std::uint64_t p, Poly* quotient, Poly* remainder)
{
    if (b.empty())
        throw std::domain_error("division by zero polynomial");
    Poly r = a;
    Poly q(a.size() >= b.size() ? a.size() - b.size() + 1 : 0, 0);
    const std::uint64_t leadInverse = inverse(b.back(), p);
    while (r.size() >= b.size() && !r.empty()) {
        const std::size_t shift = r.size() - b.size();
        const std::uint64_t c = r.back() * leadInverse % p;
        q[shift] = c;
        for (std::size_t j = 0; j < b.size(); ++j)
            r[shift + j] = (r[shift + j] + p - c * b[j] % p) % p;
        trim(r);
    }
    trim(q);
    if (quotient)
        *quotient = std::move(q);
    if (remainder)
        *remainder = std::move(r);
}

Poly makeMonic(const Poly& f, std::uint64_t p)
{
    if (f.empty())
        return f;
    const std::uint64_t leadInverse = inverse(f.back(), p);
    Poly result(f.size());
    for (std::size_t i = 0; i < f.size(); ++i)
        result[i] = f[i] * leadInverse % p;
    return result;
}

Poly gcd(Poly a, Poly b, std::uint64_t p)
{
    while (!b.empty()) {
        Poly r;
        divMod(a, b, p, nullptr, &r);
        a = std::move(b);
        b = std::move(r);
    }
    return makeMonic(a, p);
}

// base^exponent mod modulus.
Poly powMod(const Poly& base, const BigInt& exponent, const Poly& modulus, std::uint64_t p)
{
    Poly result{1};
    Poly b;
    divMod(base, modulus, p, nullptr, &b);
    for (std::size_t bit = exponent.bitLength(); bit-- > 0;) {
        divMod(multiply(result, result, p), modulus, p, nullptr, &result);
        if (exponent.testBit(bit))
            divMod(multiply(result, b, p), modulus, p, nullptr, &result);
    }
    return result;
}

// Pairs of (product of all irreducible factors of degree d, d).
std::vector<std::pair<Poly, int>> distinctDegree(Poly f, std::uint64_t p, WorkControl& control)
{
    std::vector<std::pair<Poly, int>> result;
    const BigInt prime(static_cast<unsigned long long>(p));
    Poly h{0, 1};
    for (int d = 1; 2 * d <= int(f.size()) - 1; ++d) {
        // Each step is slow for a large degree: read the clock every time.
        control.checkNow();
        h = powMod(h, prime, f, p);
        const Poly g = gcd(f, subtract(h, Poly{0, 1}, p), p);
        if (g.size() > 1) {
            result.emplace_back(g, d);
            divMod(f, g, p, &f, nullptr);
            divMod(h, f, p, nullptr, &h);
        }
    }
    if (f.size() > 1)
        result.emplace_back(f, int(f.size()) - 1);
    return result;
}

void equalDegree(const Poly& f, int d, std::uint64_t p, WorkControl& control, std::uint64_t& state,
                 std::vector<Poly>& out)
{
    const int n = int(f.size()) - 1;
    if (n == d) {
        out.push_back(f);
        return;
    }
    const BigInt exponent = (pow(BigInt(static_cast<unsigned long long>(p)), unsigned(d)) - 1) / 2;
    for (;;) {
        control.checkNow();
        Poly a(std::size_t(n), 0);
        for (std::uint64_t& c : a) {
            state = state * 6364136223846793005ull + 1442695040888963407ull;
            c = (state >> 33) % p;
        }
        trim(a);
        if (a.size() < 2)
            continue;
        Poly g = gcd(f, a, p);
        if (g.size() > 1 && g.size() < f.size()) {
            Poly rest;
            divMod(f, g, p, &rest, nullptr);
            equalDegree(makeMonic(g, p), d, p, control, state, out);
            equalDegree(makeMonic(rest, p), d, p, control, state, out);
            return;
        }
        const Poly b = subtract(powMod(a, exponent, f, p), Poly{1}, p);
        g = gcd(f, b, p);
        if (g.size() > 1 && g.size() < f.size()) {
            Poly rest;
            divMod(f, g, p, &rest, nullptr);
            equalDegree(makeMonic(g, p), d, p, control, state, out);
            equalDegree(makeMonic(rest, p), d, p, control, state, out);
            return;
        }
    }
}

std::vector<Poly> factorSquareFree(const Poly& f, std::uint64_t p, WorkControl& control, std::uint64_t seed)
{
    std::vector<Poly> result;
    std::uint64_t state = seed;
    for (const auto& [product, d] : distinctDegree(makeMonic(f, p), p, control))
        equalDegree(product, d, p, control, state, result);
    std::sort(result.begin(), result.end(), [](const Poly& a, const Poly& b) {
        return a.size() != b.size() ? a.size() < b.size() : a < b;
    });
    return result;
}

int countFactors(const Poly& f, std::uint64_t p, WorkControl& control)
{
    int count = 0;
    for (const auto& [product, d] : distinctDegree(makeMonic(f, p), p, control))
        count += (int(product.size()) - 1) / d;
    return count;
}

} // namespace ModPolys

namespace {

// Polynomials with coefficients mod m, kept in [0, m).
IntPoly reduceMod(const IntPoly& f, const BigInt& m)
{
    IntPoly result(f.size());
    for (std::size_t i = 0; i < f.size(); ++i)
        result[i] = f[i].mod(m);
    IntPolys::trim(result);
    return result;
}

IntPoly mulMod(const IntPoly& a, const IntPoly& b, const BigInt& m)
{
    return reduceMod(IntPolys::multiply(a, b), m);
}

// Division by a monic divisor mod m.
void divModMonic(const IntPoly& a, const IntPoly& b, const BigInt& m, IntPoly* quotient, IntPoly* remainder)
{
    IntPoly r = reduceMod(a, m);
    IntPoly q(r.size() >= b.size() ? r.size() - b.size() + 1 : 0);
    while (r.size() >= b.size() && !r.empty()) {
        const std::size_t shift = r.size() - b.size();
        const BigInt c = r.back();
        q[shift] = c;
        for (std::size_t j = 0; j < b.size(); ++j)
            r[shift + j] = (r[shift + j] - c * b[j]).mod(m);
        IntPolys::trim(r);
    }
    IntPolys::trim(q);
    if (quotient)
        *quotient = std::move(q);
    if (remainder)
        *remainder = std::move(r);
}

IntPoly fromMod(const ModPolys::Poly& f)
{
    IntPoly result;
    for (std::uint64_t c : f)
        result.emplace_back(static_cast<unsigned long long>(c));
    IntPolys::trim(result);
    return result;
}

// s and t with s*a + t*b = 1 mod p for coprime a and b.
void extendedGcdMod(const ModPolys::Poly& a, const ModPolys::Poly& b, std::uint64_t p, ModPolys::Poly* s,
                    ModPolys::Poly* t)
{
    using namespace ModPolys;
    Poly r0 = a;
    Poly r1 = b;
    Poly s0{1};
    Poly s1;
    Poly t0;
    Poly t1{1};
    while (!r1.empty()) {
        Poly q;
        Poly r;
        divMod(r0, r1, p, &q, &r);
        r0 = std::move(r1);
        r1 = std::move(r);
        Poly nextS = subtract(s0, multiply(q, s1, p), p);
        s0 = std::move(s1);
        s1 = std::move(nextS);
        Poly nextT = subtract(t0, multiply(q, t1, p), p);
        t0 = std::move(t1);
        t1 = std::move(nextT);
    }
    // r0 is a nonzero constant.
    const std::uint64_t scale = inverse(r0.at(0), p);
    for (std::uint64_t& c : s0)
        c = c * scale % p;
    for (std::uint64_t& c : t0)
        c = c * scale % p;
    *s = s0;
    *t = t0;
}

// One quadratic Hensel step (von zur Gathen and Gerhard, Algorithm 15.10)
// from f = g h, s g + t h = 1 mod m to the same mod m^2, for monic g, h.
void henselStep(const IntPoly& f, IntPoly& g, IntPoly& h, IntPoly& s, IntPoly& t, const BigInt& m2)
{
    const IntPoly e = reduceMod(IntPolys::subtract(f, IntPolys::multiply(g, h)), m2);
    IntPoly q;
    IntPoly r;
    divModMonic(mulMod(s, e, m2), h, m2, &q, &r);
    const IntPoly gNew = reduceMod(IntPolys::add(g, IntPolys::add(IntPolys::multiply(t, e), IntPolys::multiply(q, g))), m2);
    const IntPoly hNew = reduceMod(IntPolys::add(h, r), m2);
    const IntPoly b = reduceMod(
        IntPolys::subtract(IntPolys::add(IntPolys::multiply(s, gNew), IntPolys::multiply(t, hNew)), IntPoly{BigInt(1)}),
        m2);
    IntPoly c;
    IntPoly d;
    divModMonic(mulMod(s, b, m2), hNew, m2, &c, &d);
    s = reduceMod(IntPolys::subtract(s, d), m2);
    t = reduceMod(IntPolys::subtract(t, IntPolys::add(IntPolys::multiply(t, b), IntPolys::multiply(c, gNew))), m2);
    g = gNew;
    h = hNew;
}

// Lifts a monic f = prod(factors) mod p to mod modulus (a power of p).
void liftTree(const IntPoly& f, const std::vector<ModPolys::Poly>& factors, std::uint64_t p, const BigInt& modulus,
              WorkControl& control, std::vector<IntPoly>& out)
{
    if (factors.size() == 1) {
        out.push_back(reduceMod(f, modulus));
        return;
    }
    const std::size_t half = factors.size() / 2;
    const std::vector<ModPolys::Poly> left(factors.begin(), factors.begin() + std::ptrdiff_t(half));
    const std::vector<ModPolys::Poly> right(factors.begin() + std::ptrdiff_t(half), factors.end());
    ModPolys::Poly g0{1};
    for (const auto& u : left)
        g0 = ModPolys::multiply(g0, u, p);
    ModPolys::Poly h0{1};
    for (const auto& u : right)
        h0 = ModPolys::multiply(h0, u, p);
    ModPolys::Poly s0;
    ModPolys::Poly t0;
    extendedGcdMod(g0, h0, p, &s0, &t0);
    IntPoly g = fromMod(g0);
    IntPoly h = fromMod(h0);
    IntPoly s = fromMod(s0);
    IntPoly t = fromMod(t0);
    BigInt m(static_cast<unsigned long long>(p));
    while (m < modulus) {
        control.checkNow();
        m = m * m;
        henselStep(reduceMod(f, m), g, h, s, t, m);
    }
    liftTree(reduceMod(g, modulus), left, p, modulus, control, out);
    liftTree(reduceMod(h, modulus), right, p, modulus, control, out);
}

BigInt symmetric(const BigInt& value, const BigInt& modulus)
{
    BigInt r = value.mod(modulus);
    if (r * 2 > modulus)
        r -= modulus;
    return r;
}

IntPoly symmetricPoly(const IntPoly& f, const BigInt& modulus)
{
    IntPoly result(f.size());
    for (std::size_t i = 0; i < f.size(); ++i)
        result[i] = symmetric(f[i], modulus);
    IntPolys::trim(result);
    return result;
}

bool nextCombination(std::vector<std::size_t>& combination, std::size_t n)
{
    const std::size_t k = combination.size();
    for (std::size_t i = k; i-- > 0;) {
        if (combination[i] < n - k + i) {
            ++combination[i];
            for (std::size_t j = i + 1; j < k; ++j)
                combination[j] = combination[j - 1] + 1;
            return true;
        }
    }
    return false;
}

} // namespace

namespace IntPolys {

void factorSquareFreeOf(const IntPoly& f, IntPoly& rest, std::vector<IntPoly>& result, WorkControl& control);

// x^n - 1 is the product of the cyclotomic polynomials Phi_d for d | n, and
// x^n + 1 the product of those for d | 2n with d not dividing n. They are
// irreducible, so no search is needed; modulo every prime these binomials
// have many factors, which makes the general method slow.
bool cyclotomicFactors(const IntPoly& f, std::vector<IntPoly>& result, WorkControl& control)
{
    const int n = degree(f);
    if (n < 2 || !f.back().isOne() || !(f[0].isOne() || f[0] == BigInt(-1)))
        return false;
    for (int k = 1; k < n; ++k) {
        if (!f[std::size_t(k)].isZero())
            return false;
    }
    const bool plus = f[0].isOne();
    const int m = plus ? 2 * n : n;
    // Phi_d = (x^d - 1) / product of Phi_e for e | d, e < d.
    std::vector<std::pair<int, IntPoly>> phi;
    for (int d = 1; d <= m; ++d) {
        if (m % d != 0)
            continue;
        control.check();
        IntPoly p(std::size_t(d + 1));
        p[0] = -1;
        p[std::size_t(d)] = 1;
        for (const auto& [e, q] : phi) {
            if (d % e == 0) {
                IntPoly quotient;
                divideExact(p, q, &quotient);
                p = quotient;
            }
        }
        if (!plus || n % d != 0)
            result.push_back(p);
        phi.emplace_back(d, p);
    }
    return true;
}

std::vector<IntPoly> factorSquareFree(const IntPoly& input, WorkControl& control, bool* complete)
{
    *complete = true;
    std::vector<IntPoly> result;
    IntPoly f = primitivePart(input);
    // A factor x is split off first, so the constant term is nonzero.
    if (!f.empty() && f[0].isZero()) {
        result.push_back(IntPoly{BigInt(0), BigInt(1)});
        f.erase(f.begin());
        f = primitivePart(f);
    }
    const int n = degree(f);
    if (n < 1)
        return result;
    if (n == 1) {
        result.push_back(f);
        return result;
    }
    if (cyclotomicFactors(f, result, control))
        return result;
    IntPoly rest = f;
    try {
        factorSquareFreeOf(f, rest, result, control);
    } catch (const WorkStopped& stopped) {
        if (stopped.reason == StopReason::Cancelled)
            throw;
        // The rest is not proven irreducible.
        *complete = false;
        result.push_back(primitivePart(rest));
    }
    return result;
}

// Adds the factors of f to result. rest is the part not yet split.
void factorSquareFreeOf(const IntPoly& f, IntPoly& rest, std::vector<IntPoly>& result, WorkControl& control)
{
    const int n = degree(f);
    // Choose the prime with the fewest modular factors among a few good ones.
    const IntPoly fp = derivative(f);
    std::uint64_t bestPrime = 0;
    int bestCount = 0;
    int tried = 0;
    for (std::uint32_t p : IntegerFactorizer::smallPrimes()) {
        if (p < 3)
            continue;
        const ModPolys::Poly fMod = ModPolys::reduce(f, p);
        if (int(fMod.size()) - 1 != n)
            continue;
        const ModPolys::Poly g = ModPolys::gcd(fMod, ModPolys::reduce(fp, p), p);
        if (g.size() != 1)
            continue;
        const int count = ModPolys::countFactors(fMod, p, control);
        if (bestPrime == 0 || count < bestCount) {
            bestPrime = p;
            bestCount = count;
        }
        if (count == 1 || ++tried >= 5)
            break;
    }
    if (bestPrime == 0)
        throw std::logic_error("no suitable prime");
    if (bestCount == 1) {
        result.push_back(f);
        rest.clear();
        return;
    }
    const std::uint64_t p = bestPrime;
    const std::vector<ModPolys::Poly> modular = ModPolys::factorSquareFree(ModPolys::reduce(f, p), p, control, 0x1234567ull);

    // Mignotte: every factor of lc(f) f has coefficients below this.
    const BigInt lc = f.back();
    const BigInt bound = BigInt::powerOfTwo(std::size_t(n)) * (isqrt(normSquared(f)) + 1) * lc;
    BigInt modulus(static_cast<unsigned long long>(p));
    while (modulus <= bound * 2)
        modulus *= BigInt(static_cast<unsigned long long>(p));

    // Lift a monic version of f.
    BigInt lcInverse;
    invMod(lc, modulus, &lcInverse);
    const IntPoly monic = reduceMod(scale(f, lcInverse), modulus);
    std::vector<IntPoly> lifted;
    liftTree(monic, modular, p, modulus, control, lifted);

    // Recombine subsets of the lifted factors. The caller keeps rest
    // when the work stops.
    std::size_t size = 1;
    {
        while (2 * size <= lifted.size()) {
            bool found = false;
            std::vector<std::size_t> combination(size);
            for (std::size_t i = 0; i < size; ++i)
                combination[i] = i;
            do {
                control.check();
                const BigInt restLc = rest.back();
                // Constant term test.
                BigInt constant = restLc;
                for (std::size_t index : combination)
                    constant = (constant * lifted[index][0]).mod(modulus);
                constant = symmetric(constant, modulus);
                if (constant.isZero() || !((restLc * rest[0]) % constant).isZero())
                    continue;
                IntPoly candidate{restLc};
                for (std::size_t index : combination)
                    candidate = mulMod(candidate, lifted[index], modulus);
                candidate = primitivePart(symmetricPoly(candidate, modulus));
                IntPoly quotient;
                if (!divideExact(rest, candidate, &quotient))
                    continue;
                result.push_back(candidate);
                rest = quotient;
                for (std::size_t i = size; i-- > 0;)
                    lifted.erase(lifted.begin() + std::ptrdiff_t(combination[i]));
                found = true;
                break;
            } while (nextCombination(combination, lifted.size()));
            if (!found)
                ++size;
        }
    }
    if (degree(rest) > 0)
        result.push_back(primitivePart(rest));
    rest.clear();
}

} // namespace IntPolys

} // namespace Algebra
