// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/integerfactorization.h"

#include "math/algebra/montgomery.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <optional>
#include <utility>

namespace Algebra {

namespace {

using Residue = MontgomeryRing::Residue;

// Deterministic pseudo-random numbers, so results never depend on timing
// or the platform.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) : m_state(seed) {}
    std::uint64_t next()
    {
        std::uint64_t z = (m_state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

private:
    std::uint64_t m_state;
};

std::vector<std::uint32_t> sieve(std::uint32_t limit)
{
    std::vector<bool> composite(limit + 1, false);
    std::vector<std::uint32_t> primes;
    for (std::uint32_t i = 2; i <= limit; ++i) {
        if (composite[i])
            continue;
        primes.push_back(i);
        for (std::uint64_t j = std::uint64_t(i) * i; j <= limit; j += i)
            composite[j] = true;
    }
    return primes;
}

// Primes up to a limit, computed once per limit and shared.
const std::vector<std::uint32_t>& primesUpTo(std::uint32_t limit)
{
    static std::mutex mutex;
    static std::vector<std::uint32_t> primes;
    static std::uint32_t computedLimit = 0;
    std::lock_guard<std::mutex> lock(mutex);
    if (limit > computedLimit) {
        computedLimit = std::max<std::uint32_t>(limit, 1u << 16);
        primes = sieve(computedLimit);
    }
    return primes;
}

constexpr std::uint32_t TrialDivisionLimit = 1u << 16;

// Below this bound, Miller-Rabin with the first 13 primes as bases is
// deterministic (Sorenson and Webster, 2015).
const BigInt& deterministicBound()
{
    static const BigInt bound = BigInt::fromString("3317044064679887385961981");
    return bound;
}

bool millerRabin64(std::uint64_t n, std::uint64_t base, const Montgomery64& ring)
{
    base %= n;
    if (base == 0)
        return true;
    std::uint64_t d = n - 1;
    int s = 0;
    while (!(d & 1u)) {
        d >>= 1;
        ++s;
    }
    const std::uint64_t one = ring.one();
    const std::uint64_t minusOne = ring.subtract(0, one);
    std::uint64_t x = ring.power(ring.toForm(base), d);
    if (x == one || x == minusOne)
        return true;
    for (int r = 1; r < s; ++r) {
        x = ring.multiply(x, x);
        if (x == minusOne)
            return true;
        if (x == one)
            return false;
    }
    return false;
}

// Exact for every 64-bit n (bases by Jim Sinclair).
bool isPrime64(std::uint64_t n)
{
    if (n < 2)
        return false;
    for (std::uint32_t p : {2u, 3u, 5u, 7u, 11u, 13u, 17u, 19u, 23u, 29u, 31u, 37u}) {
        if (n % p == 0)
            return n == p;
    }
    if (n < 37u * 37u)
        return true;
    const Montgomery64 ring(n);
    for (std::uint64_t base : {2ull, 325ull, 9375ull, 28178ull, 450775ull, 9780504ull, 1795265022ull}) {
        if (!millerRabin64(n, base, ring))
            return false;
    }
    return true;
}

bool millerRabin(const MontgomeryRing& ring, const BigInt& base)
{
    const BigInt& n = ring.modulus();
    const BigInt nMinusOne = n - 1;
    const std::size_t s = nMinusOne.trailingZeros();
    const BigInt d = nMinusOne >> s;
    const Residue one = ring.one();
    Residue minusOne;
    ring.subtract(ring.zero(), one, minusOne);
    Residue x = ring.power(ring.toForm(base), d);
    if (x == one || x == minusOne)
        return true;
    Residue t;
    for (std::size_t r = 1; r < s; ++r) {
        ring.square(x, t);
        x.swap(t);
        if (x == minusOne)
            return true;
        if (x == one)
            return false;
    }
    return false;
}

int jacobiSmall(std::int64_t a, std::uint64_t n)
{
    // n odd and positive.
    int result = 1;
    std::uint64_t value;
    if (a < 0) {
        value = std::uint64_t(-a);
        if ((n & 3u) == 3u)
            result = -result;
    } else {
        value = std::uint64_t(a);
    }
    value %= n;
    while (value) {
        while (!(value & 1u)) {
            value >>= 1;
            const std::uint64_t r = n & 7u;
            if (r == 3 || r == 5)
                result = -result;
        }
        std::swap(value, n);
        if ((value & 3u) == 3u && (n & 3u) == 3u)
            result = -result;
        value %= n;
    }
    return n == 1 ? result : 0;
}

// The Jacobi symbol (d / n) for a small d and an odd n > 0.
int jacobi(std::int64_t d, const BigInt& n)
{
    const std::uint64_t absD = std::uint64_t(d < 0 ? -d : d);
    int result = 1;
    if (d < 0 && n.modSmall(4) == 3)
        result = -result;
    // (|d| / n) with |d| odd: reciprocity gives (n mod |d| / |d|).
    std::uint64_t a = absD;
    while (!(a & 1u)) {
        a >>= 1;
        const std::uint32_t r = n.modSmall(8);
        if (r == 3 || r == 5)
            result = -result;
    }
    if (a == 1)
        return result;
    if ((a & 3u) == 3u && n.modSmall(4) == 3)
        result = -result;
    return result * jacobiSmall(std::int64_t(n.modSmall(std::uint32_t(a))), a);
}

// The strong Lucas probable prime test with Selfridge's parameters.
bool strongLucas(const BigInt& n)
{
    if (n.isPerfectSquare())
        return false;
    std::int64_t d = 5;
    for (int step = 0;; ++step) {
        const int j = jacobi(d, n);
        if (j == -1)
            break;
        if (j == 0) {
            const BigInt absD = BigInt(d < 0 ? -d : d);
            if (absD != n)
                return false;
        }
        d = d > 0 ? -(d + 2) : -(d - 2);
        if (step > 100000)
            return false;
    }
    const std::int64_t q = (1 - d) / 4;

    const MontgomeryRing ring(n);
    const BigInt np1 = n + 1;
    const std::size_t s = np1.trailingZeros();
    const BigInt k = np1 >> s;

    const Residue dForm = ring.toForm(BigInt(static_cast<long long>(d)));
    const Residue qForm = ring.toForm(BigInt(static_cast<long long>(q)));
    // U_1 = 1, V_1 = P = 1, Q^1.
    Residue u = ring.one();
    Residue v = ring.one();
    Residue qk = qForm;
    Residue t1;
    Residue t2;
    for (std::size_t bit = k.bitLength() - 1; bit-- > 0;) {
        // Doubling: U_2m = U_m V_m, V_2m = V_m^2 - 2 Q^m.
        ring.multiply(u, v, t1);
        u.swap(t1);
        ring.square(v, t1);
        ring.add(qk, qk, t2);
        ring.subtract(t1, t2, v);
        ring.square(qk, t1);
        qk.swap(t1);
        if (k.testBit(bit)) {
            // U_{m+1} = (P U + V) / 2, V_{m+1} = (D U + P V) / 2 with P = 1.
            ring.add(u, v, t1);
            ring.multiply(dForm, u, t2);
            ring.add(t2, v, v);
            ring.half(t1, u);
            ring.half(v, v);
            ring.multiply(qk, qForm, t1);
            qk.swap(t1);
        }
    }
    if (ring.isZero(u) || ring.isZero(v))
        return true;
    for (std::size_t r = 1; r < s; ++r) {
        // V_2m = V_m^2 - 2 Q^m.
        ring.square(v, t1);
        ring.add(qk, qk, t2);
        ring.subtract(t1, t2, v);
        if (ring.isZero(v))
            return true;
        ring.square(qk, t1);
        qk.swap(t1);
    }
    return false;
}

std::optional<std::uint64_t> pollardRho64(std::uint64_t n, WorkControl& control, SplitMix64& random)
{
    if (!(n & 1u))
        return 2;
    const Montgomery64 ring(n);
    for (int attempt = 0; attempt < 64; ++attempt) {
        const std::uint64_t c = ring.toForm(random.next() % (n - 1) + 1);
        std::uint64_t y = ring.toForm(random.next() % n);
        std::uint64_t x = y;
        std::uint64_t ys = y;
        std::uint64_t q = ring.one();
        std::uint64_t g = 1;
        const std::uint64_t m = 128;
        auto f = [&](std::uint64_t value) { return ring.add(ring.multiply(value, value), c); };
        auto gcd64 = [](std::uint64_t a, std::uint64_t b) {
            while (b) {
                const std::uint64_t t = a % b;
                a = b;
                b = t;
            }
            return a;
        };
        for (std::uint64_t r = 1; g == 1; r <<= 1) {
            x = y;
            for (std::uint64_t i = 0; i < r; ++i)
                y = f(y);
            for (std::uint64_t k = 0; k < r && g == 1; k += m) {
                control.check();
                ys = y;
                const std::uint64_t steps = std::min(m, r - k);
                for (std::uint64_t i = 0; i < steps; ++i) {
                    y = f(y);
                    q = ring.multiply(q, x > y ? x - y : y - x);
                }
                g = gcd64(q, n);
            }
            if (r > (1ull << 40))
                break;
        }
        if (g == n) {
            do {
                ys = f(ys);
                g = gcd64(x > ys ? x - ys : ys - x, n);
            } while (g == 1);
        }
        if (g != n && g != 1)
            return g;
    }
    return std::nullopt;
}

std::optional<BigInt> pollardRho(const BigInt& n, std::uint64_t maxIterations, WorkControl& control,
                                 SplitMix64& random)
{
    const MontgomeryRing ring(n);
    const Residue c = ring.toForm(BigInt(static_cast<unsigned long long>(random.next() % 1000 + 1)));
    Residue y = ring.toForm(BigInt(static_cast<unsigned long long>(random.next())));
    Residue x = y;
    Residue ys = y;
    Residue q = ring.one();
    Residue t;
    Residue diff;
    BigInt g = 1;
    const std::uint64_t m = 256;
    std::uint64_t iterations = 0;
    auto f = [&](Residue& value) {
        ring.square(value, t);
        ring.add(t, c, value);
    };
    for (std::uint64_t r = 1; g.isOne() && iterations < maxIterations; r <<= 1) {
        x = y;
        for (std::uint64_t i = 0; i < r; ++i)
            f(y);
        for (std::uint64_t k = 0; k < r && g.isOne(); k += m) {
            control.check();
            ys = y;
            const std::uint64_t steps = std::min(m, r - k);
            for (std::uint64_t i = 0; i < steps; ++i) {
                f(y);
                ring.subtract(x, y, diff);
                ring.multiply(q, diff, t);
                q.swap(t);
            }
            iterations += steps;
            g = gcd(BigInt::fromLimbs(q), n);
        }
    }
    if (g == n) {
        do {
            control.check();
            f(ys);
            ring.subtract(x, ys, diff);
            g = gcd(BigInt::fromLimbs(diff), n);
        } while (g.isOne());
    }
    if (!g.isOne() && g != n)
        return g;
    return std::nullopt;
}

std::optional<BigInt> pollardPMinus1(const BigInt& n, std::uint32_t bound, WorkControl& control)
{
    const MontgomeryRing ring(n);
    Residue a = ring.toForm(3);
    const std::vector<std::uint32_t>& primes = primesUpTo(bound);
    std::size_t count = 0;
    for (std::uint32_t p : primes) {
        if (p > bound)
            break;
        std::uint64_t power = p;
        while (power * p <= bound)
            power *= p;
        a = ring.power(a, BigInt(static_cast<unsigned long long>(power)));
        if (++count % 512 == 0)
            control.check();
    }
    Residue aMinusOne;
    ring.subtract(a, ring.one(), aMinusOne);
    const BigInt g = gcd(ring.fromForm(aMinusOne), n);
    if (!g.isOne() && g != n)
        return g;
    return std::nullopt;
}

// Elliptic curve method with Montgomery curves and Suyama's parameters.
class Ecm {
public:
    Ecm(const BigInt& n, WorkControl& control) : m_n(n), m_ring(n), m_control(control) {}

    std::optional<BigInt> tryCurve(std::uint64_t sigmaValue, std::uint32_t b1, std::uint64_t b2)
    {
        const BigInt sigma(static_cast<unsigned long long>(sigmaValue));
        const BigInt u = (sigma * sigma - 5).mod(m_n);
        const BigInt v = (sigma * 4).mod(m_n);
        const BigInt x0 = pow(u, 3).mod(m_n);
        const BigInt z0 = pow(v, 3).mod(m_n);
        const BigInt numerator = (pow(v - u, 3) * (u * 3 + v)).mod(m_n);
        const BigInt denominator = (pow(u, 3) * v * 16).mod(m_n);
        BigInt inverse;
        if (!invMod(denominator, m_n, &inverse)) {
            const BigInt g = gcd(denominator, m_n);
            if (!g.isOne() && g != m_n)
                return g;
            return std::nullopt;
        }
        m_a24 = m_ring.toForm((numerator * inverse).mod(m_n));

        Point p{m_ring.toForm(x0), m_ring.toForm(z0)};
        const std::vector<std::uint32_t>& primes = primesUpTo(b1);
        std::size_t count = 0;
        for (std::uint32_t prime : primes) {
            if (prime > b1)
                break;
            std::uint64_t power = prime;
            while (power * prime <= b1)
                power *= prime;
            p = multiply(power, p);
            if (++count % 64 == 0)
                m_control.check();
        }
        BigInt g = gcd(m_ring.fromForm(p.z), m_n);
        if (!g.isOne())
            return g != m_n ? std::optional<BigInt>(g) : std::nullopt;
        return stageTwo(p, b1, b2);
    }

private:
    struct Point {
        Residue x;
        Residue z;
    };

    Point doubled(const Point& p)
    {
        m_ring.add(p.x, p.z, m_s);
        m_ring.subtract(p.x, p.z, m_d);
        m_ring.square(m_s, m_s2);
        m_ring.square(m_d, m_d2);
        m_ring.subtract(m_s2, m_d2, m_t);
        Point r;
        m_ring.multiply(m_s2, m_d2, r.x);
        m_ring.multiply(m_a24, m_t, m_u);
        m_ring.add(m_d2, m_u, m_u);
        m_ring.multiply(m_t, m_u, r.z);
        return r;
    }

    // p + q, given p - q.
    Point added(const Point& p, const Point& q, const Point& difference)
    {
        m_ring.subtract(p.x, p.z, m_d);
        m_ring.add(q.x, q.z, m_s);
        m_ring.multiply(m_d, m_s, m_u);
        m_ring.add(p.x, p.z, m_s);
        m_ring.subtract(q.x, q.z, m_d);
        m_ring.multiply(m_s, m_d, m_v);
        m_ring.add(m_u, m_v, m_s);
        m_ring.subtract(m_u, m_v, m_d);
        m_ring.square(m_s, m_s2);
        m_ring.square(m_d, m_d2);
        Point r;
        m_ring.multiply(difference.z, m_s2, r.x);
        m_ring.multiply(difference.x, m_d2, r.z);
        return r;
    }

    Point multiply(std::uint64_t k, const Point& p)
    {
        if (k == 1)
            return p;
        Point r0 = p;
        Point r1 = doubled(p);
        int top = 63;
        while (!((k >> top) & 1u))
            --top;
        for (int bit = top - 1; bit >= 0; --bit) {
            if ((k >> bit) & 1u) {
                r0 = added(r1, r0, p);
                r1 = doubled(r1);
            } else {
                r1 = added(r0, r1, p);
                r0 = doubled(r0);
            }
        }
        return r0;
    }

    std::optional<BigInt> stageTwo(const Point& q, std::uint32_t b1, std::uint64_t b2)
    {
        constexpr std::uint32_t D = 2310;
        std::vector<std::uint32_t> residues;
        for (std::uint32_t d = 1; d < D / 2; d += 2) {
            if (d % 3 && d % 5 && d % 7 && d % 11)
                residues.push_back(d);
        }
        // S[d] = d*Q for odd d.
        std::vector<Point> s(D / 2 + 1);
        s[1] = q;
        const Point q2 = doubled(q);
        s[3] = added(q2, q, q);
        for (std::uint32_t d = 5; d < D / 2; d += 2)
            s[d] = added(s[d - 2], q2, s[d - 4]);

        std::uint64_t m = std::max<std::uint64_t>(1, b1 / D);
        const Point dq = multiply(D, q);
        Point previous = m > 1 ? multiply((m - 1) * D, q) : Point{};
        Point current = multiply(m * D, q);
        Residue product = m_ring.one();
        Residue a;
        Residue b;
        Residue t;
        while (m * D < b2 + D) {
            m_control.check();
            for (std::uint32_t d : residues) {
                m_ring.multiply(current.x, s[d].z, a);
                m_ring.multiply(s[d].x, current.z, b);
                m_ring.subtract(a, b, t);
                m_ring.multiply(product, t, a);
                product.swap(a);
            }
            Point next = m > 1 ? added(current, dq, previous) : doubled(current);
            previous = std::move(current);
            current = std::move(next);
            ++m;
        }
        const BigInt g = gcd(m_ring.fromForm(product), m_n);
        if (!g.isOne() && g != m_n)
            return g;
        return std::nullopt;
    }

    const BigInt& m_n;
    MontgomeryRing m_ring;
    WorkControl& m_control;
    Residue m_a24;
    Residue m_s, m_d, m_s2, m_d2, m_t, m_u, m_v;
};

// A nontrivial factor of a composite n > 1 that is not a perfect power,
// or nothing when the work stops first.
BigInt findFactor(const BigInt& n, WorkControl& control, SplitMix64& random)
{
    if (n.isEven())
        return 2;
    if (n.fitsUInt64()) {
        for (;;) {
            if (const auto factor = pollardRho64(n.magnitudeLow64(), control, random))
                return BigInt(static_cast<unsigned long long>(*factor));
        }
    }
    if (const auto factor = pollardRho(n, 1u << 17, control, random))
        return *factor;
    if (const auto factor = pollardPMinus1(n, 100000, control))
        return *factor;
    static constexpr struct {
        std::uint32_t b1;
        int curves;
    } schedule[] = {{2000, 25}, {11000, 90}, {50000, 300}, {250000, 700}, {1000000, 1800}, {3000000, 5100}};
    Ecm ecm(n, control);
    for (const auto& level : schedule) {
        for (int curve = 0; curve < level.curves; ++curve) {
            const std::uint64_t sigma = 6 + random.next() % ((1ull << 31) - 7);
            if (const auto factor = ecm.tryCurve(sigma, level.b1, std::uint64_t(level.b1) * 50))
                return *factor;
        }
    }
    // A last resort that keeps going until the control stops it.
    for (;;) {
        if (const auto factor = pollardRho(n, 1ull << 40, control, random))
            return *factor;
    }
}

bool isPerfectPower(const BigInt& n, BigInt* root, unsigned* exponent)
{
    const std::size_t bits = n.bitLength();
    for (std::uint32_t k : primesUpTo(TrialDivisionLimit)) {
        if (k >= bits)
            break;
        bool exact = false;
        BigInt r = iroot(n, k, &exact);
        if (exact) {
            // Take the largest power: the root may itself be a power.
            BigInt innerRoot;
            unsigned innerExponent = 1;
            if (isPerfectPower(r, &innerRoot, &innerExponent)) {
                *root = innerRoot;
                *exponent = k * innerExponent;
            } else {
                *root = r;
                *exponent = k;
            }
            return true;
        }
    }
    return false;
}

class Prover {
public:
    explicit Prover(WorkControl& control) : m_control(control), m_random(0x5eed5eedull) {}

    // Proven only with a proof that the probable prime n is prime.
    PrimeCertainty prove(const BigInt& n, int depth)
    {
        bool decided = false;
        const bool prime = IntegerFactorizer::isProvenPrimeSmall(n, &decided);
        if (decided)
            return prime ? PrimeCertainty::Proven : PrimeCertainty::Composite;
        if (depth > 8)
            return PrimeCertainty::Probable;

        // Collect a fully factored part F of n - 1.
        const BigInt nMinusOne = n - 1;
        BigInt rest = nMinusOne;
        std::vector<BigInt> primes;
        for (std::uint32_t p : primesUpTo(TrialDivisionLimit)) {
            if (rest.modSmall(p) == 0) {
                primes.emplace_back(static_cast<unsigned long long>(p));
                while (rest.modSmall(p) == 0)
                    rest.divSmallInPlace(p);
            }
        }
        std::vector<BigInt> pending;
        if (!rest.isOne())
            pending.push_back(rest);
        BigInt factored = nMinusOne / rest;
        auto enough = [&]() { return pow(factored, 3) >= n; };
        while (!pending.empty() && !enough()) {
            m_control.check();
            BigInt c = pending.back();
            pending.pop_back();
            BigInt root;
            unsigned exponent = 1;
            if (isPerfectPower(c, &root, &exponent))
                c = root;
            if (IntegerFactorizer::isProbablePrime(c)) {
                if (prove(c, depth + 1) == PrimeCertainty::Proven) {
                    primes.push_back(c);
                    factored *= pow(c, exponent);
                }
                continue;
            }
            const BigInt d = findFactor(c, m_control, m_random);
            for (int e = 0; e < int(exponent); ++e) {
                pending.push_back(d);
                pending.push_back(c / d);
            }
        }
        if (!enough())
            return PrimeCertainty::Probable;

        // Pocklington's conditions for every prime of F.
        for (const BigInt& q : primes) {
            if (!(nMinusOne % q).isZero() || !(factored % q).isZero())
                continue;
            bool found = false;
            for (std::uint32_t a : primesUpTo(TrialDivisionLimit)) {
                if (a > 1000)
                    break;
                const BigInt base(a);
                // A Fermat witness: n is composite.
                if (!powMod(base, nMinusOne, n).isOne())
                    return PrimeCertainty::Composite;
                const BigInt g = gcd(powMod(base, nMinusOne / q, n) - 1, n);
                if (g.isOne()) {
                    found = true;
                    break;
                }
                if (g != n)
                    return PrimeCertainty::Composite;
            }
            if (!found)
                return PrimeCertainty::Probable;
        }
        // Pocklington: every prime factor of n is 1 mod F, so F^2 > n
        // leaves only n itself.
        if (factored * factored > n)
            return PrimeCertainty::Proven;
        // Brillhart, Lehmer and Selfridge (1975), Theorem 5, for
        // F^3 >= n: write n = c2 F^2 + c1 F + 1 with 0 <= c1, c2 < F.
        // Then n is prime exactly when c1^2 - 4 c2 is not a square.
        const BigInt r = nMinusOne / factored;
        const BigInt c2 = r / factored;
        const BigInt c1 = r % factored;
        if (c2 >= factored)
            return PrimeCertainty::Probable;
        return (c1 * c1 - c2 * 4).isPerfectSquare() ? PrimeCertainty::Composite : PrimeCertainty::Proven;
    }

private:
    WorkControl& m_control;
    SplitMix64 m_random;
};

} // namespace

bool IntegerFactorization::isComplete() const
{
    return std::none_of(factors.cbegin(), factors.cend(), [](const PrimePower& factor) {
        return factor.certainty == PrimeCertainty::Composite;
    });
}

bool IntegerFactorization::hasProbablePrimes() const
{
    return std::any_of(factors.cbegin(), factors.cend(), [](const PrimePower& factor) {
        return factor.certainty == PrimeCertainty::Probable;
    });
}

BigInt IntegerFactorization::product() const
{
    BigInt result = sign;
    for (const PrimePower& factor : factors)
        result *= pow(factor.base, unsigned(factor.exponent));
    return result;
}

namespace IntegerFactorizer {

const std::vector<std::uint32_t>& smallPrimes()
{
    return primesUpTo(TrialDivisionLimit);
}

bool isProvenPrimeSmall(const BigInt& n, bool* decided)
{
    *decided = false;
    if (n.isNegative() || n < 2) {
        *decided = true;
        return false;
    }
    if (n.fitsUInt64()) {
        *decided = true;
        return isPrime64(n.magnitudeLow64());
    }
    if (n >= deterministicBound())
        return false;
    *decided = true;
    for (std::uint32_t p : {2u, 3u, 5u, 7u, 11u, 13u, 17u, 19u, 23u, 29u, 31u, 37u, 41u}) {
        if (n.modSmall(p) == 0)
            return false;
    }
    const MontgomeryRing ring(n);
    for (std::uint32_t p : {2u, 3u, 5u, 7u, 11u, 13u, 17u, 19u, 23u, 29u, 31u, 37u, 41u}) {
        if (!millerRabin(ring, BigInt(p)))
            return false;
    }
    return true;
}

bool isProbablePrime(const BigInt& n)
{
    if (n.isNegative() || n < 2)
        return false;
    if (n.fitsUInt64())
        return isPrime64(n.magnitudeLow64());
    for (std::uint32_t p : primesUpTo(TrialDivisionLimit)) {
        if (p > 1000)
            break;
        if (n.modSmall(p) == 0)
            return false;
    }
    const MontgomeryRing ring(n);
    return millerRabin(ring, 2) && strongLucas(n);
}

PrimeCertainty primality(const BigInt& n, WorkControl& outerControl)
{
    WorkControl control = outerControl.hasDeadline() ? outerControl
                                                     : outerControl.withTimeLimit(DefaultTimeLimit);
    bool decided = false;
    const bool prime = isProvenPrimeSmall(n, &decided);
    if (decided)
        return prime ? PrimeCertainty::Proven : PrimeCertainty::Composite;
    if (!isProbablePrime(n))
        return PrimeCertainty::Composite;
    Prover prover(control);
    return prover.prove(n, 0);
}

IntegerFactorization factorize(const BigInt& value, WorkControl& outerControl)
{
    WorkControl control = outerControl.hasDeadline() ? outerControl
                                                     : outerControl.withTimeLimit(DefaultTimeLimit);
    IntegerFactorization result;
    result.sign = value.isNegative() ? -1 : 1;
    BigInt n = value.abs();
    if (n.isZero() || n.isOne())
        return result;

    struct Entry {
        BigInt value;
        int exponent;
        bool prime = false;
        bool stuck = false;
    };
    std::vector<Entry> entries;

    for (std::uint32_t p : primesUpTo(TrialDivisionLimit)) {
        if (n.fitsUInt64() && std::uint64_t(p) * p > n.magnitudeLow64())
            break;
        if (n.modSmall(p) != 0)
            continue;
        int exponent = 0;
        while (n.modSmall(p) == 0) {
            n.divSmallInPlace(p);
            ++exponent;
        }
        entries.push_back({BigInt(p), exponent, true});
    }
    if (!n.isOne()) {
        const bool smallPrime = n.fitsUInt64()
            && n.magnitudeLow64() < std::uint64_t(TrialDivisionLimit) * TrialDivisionLimit;
        entries.push_back({n, 1, smallPrime});
    }

    // Keeps the entries pairwise coprime after a split.
    auto refine = [&entries]() {
        for (bool changed = true; changed;) {
            changed = false;
            for (std::size_t i = 0; i < entries.size() && !changed; ++i) {
                for (std::size_t j = i + 1; j < entries.size() && !changed; ++j) {
                    if (entries[i].prime && entries[j].prime)
                        continue;
                    const BigInt g = gcd(entries[i].value, entries[j].value);
                    if (g.isOne())
                        continue;
                    Entry a = entries[i];
                    Entry b = entries[j];
                    entries.erase(entries.begin() + std::ptrdiff_t(j));
                    entries.erase(entries.begin() + std::ptrdiff_t(i));
                    if (g == a.value && g == b.value) {
                        entries.push_back({g, a.exponent + b.exponent, a.prime || b.prime});
                    } else {
                        entries.push_back({g, a.exponent + b.exponent, false});
                        if (a.value != g)
                            entries.push_back({a.value / g, a.exponent, false});
                        if (b.value != g)
                            entries.push_back({b.value / g, b.exponent, false});
                    }
                    changed = true;
                }
            }
        }
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [](const Entry& entry) { return entry.value.isOne(); }),
                      entries.end());
    };

    SplitMix64 random(0xfac70e5ull);
    try {
        for (;;) {
            const auto it = std::find_if(entries.begin(), entries.end(),
                                         [](const Entry& entry) { return !entry.prime && !entry.stuck; });
            if (it == entries.end())
                break;
            // The entry stays in the list until it is split, so a stop
            // keeps the product whole.
            const std::size_t index = std::size_t(it - entries.begin());
            const Entry entry = *it;
            BigInt root;
            unsigned exponent = 1;
            if (isPerfectPower(entry.value, &root, &exponent)) {
                entries[index] = {root, entry.exponent * int(exponent), false};
                refine();
                continue;
            }
            if (isProbablePrime(entry.value)) {
                entries[index].prime = true;
                continue;
            }
            const BigInt d = findFactor(entry.value, control, random);
            entries.erase(entries.begin() + std::ptrdiff_t(index));
            entries.push_back({d, entry.exponent, false});
            entries.push_back({entry.value / d, entry.exponent, false});
            refine();
        }
    } catch (const WorkStopped& stopped) {
        if (stopped.reason == StopReason::Cancelled)
            throw;
        result.stopReason = stopped.reason;
    }

    for (Entry& entry : entries) {
        PrimePower factor{entry.value, entry.exponent, PrimeCertainty::Composite};
        if (entry.prime || isProbablePrime(entry.value)) {
            factor.certainty = PrimeCertainty::Probable;
            try {
                // An unprovable prime must not use the whole budget.
                WorkControl proofControl = control.withTimeLimit(ProofTimeLimit);
                factor.certainty = primality(entry.value, proofControl);
            } catch (const WorkStopped& stopped) {
                if (stopped.reason == StopReason::Cancelled)
                    throw;
            }
        }
        result.factors.push_back(factor);
    }
    std::sort(result.factors.begin(), result.factors.end(),
              [](const PrimePower& a, const PrimePower& b) { return a.base < b.base; });
    return result;
}

} // namespace IntegerFactorizer

} // namespace Algebra
