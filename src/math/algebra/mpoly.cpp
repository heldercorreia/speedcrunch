// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/mpoly.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace Algebra {

namespace MPolys {

Monomial trimmed(Monomial monomial)
{
    while (!monomial.empty() && monomial.back() == 0)
        monomial.pop_back();
    return monomial;
}

std::uint16_t exponent(const Monomial& monomial, int variable)
{
    return std::size_t(variable) < monomial.size() ? monomial[std::size_t(variable)] : 0;
}

Monomial withExponent(Monomial monomial, int variable, int value)
{
    if (std::size_t(variable) >= monomial.size())
        monomial.resize(std::size_t(variable) + 1, 0);
    if (value > 65535)
        throw WorkStopped{StopReason::SizeLimit};
    monomial[std::size_t(variable)] = std::uint16_t(value);
    return trimmed(std::move(monomial));
}

} // namespace MPolys

namespace {

Monomial multiplyMonomials(const Monomial& a, const Monomial& b)
{
    Monomial result(std::max(a.size(), b.size()), 0);
    for (std::size_t i = 0; i < result.size(); ++i) {
        const unsigned sum = unsigned(i < a.size() ? a[i] : 0) + unsigned(i < b.size() ? b[i] : 0);
        if (sum > 65535)
            throw WorkStopped{StopReason::SizeLimit};
        result[i] = std::uint16_t(sum);
    }
    return result;
}

bool dividesMonomial(const Monomial& divisor, const Monomial& value)
{
    if (divisor.size() > value.size())
        return false;
    for (std::size_t i = 0; i < divisor.size(); ++i) {
        if (divisor[i] > value[i])
            return false;
    }
    return true;
}

Monomial divideMonomials(const Monomial& value, const Monomial& divisor)
{
    Monomial result(value);
    for (std::size_t i = 0; i < divisor.size(); ++i)
        result[i] = std::uint16_t(result[i] - divisor[i]);
    return MPolys::trimmed(std::move(result));
}

int maskedDegree(const Monomial& monomial, const std::vector<bool>& mask)
{
    int degree = 0;
    for (std::size_t i = 0; i < monomial.size(); ++i) {
        if (i < mask.size() && mask[i])
            degree += monomial[i];
    }
    return degree;
}

} // namespace

MPoly::MPoly(const BigRational& constant)
{
    if (!constant.isZero())
        m_terms.emplace(Monomial{}, constant);
}

MPoly MPoly::variable(int index)
{
    return term(MPolys::withExponent({}, index, 1), 1);
}

MPoly MPoly::term(const Monomial& monomial, const BigRational& coefficient)
{
    MPoly result;
    result.addTerm(monomial, coefficient);
    return result;
}

bool MPoly::isConstant() const
{
    return m_terms.empty() || (m_terms.size() == 1 && m_terms.begin()->first.empty());
}

BigRational MPoly::constant() const
{
    const auto it = m_terms.find(Monomial{});
    return it == m_terms.end() ? BigRational() : it->second;
}

int MPoly::variableCount() const
{
    std::size_t count = 0;
    for (const auto& [monomial, coefficient] : m_terms)
        count = std::max(count, monomial.size());
    return int(count);
}

bool MPoly::dependsOn(int variable) const
{
    return std::any_of(m_terms.cbegin(), m_terms.cend(), [variable](const auto& term) {
        return MPolys::exponent(term.first, variable) > 0;
    });
}

int MPoly::degree(int variable) const
{
    if (m_terms.empty())
        return -1;
    int result = 0;
    for (const auto& [monomial, coefficient] : m_terms)
        result = std::max(result, int(MPolys::exponent(monomial, variable)));
    return result;
}

int MPoly::totalDegree() const
{
    int result = m_terms.empty() ? -1 : 0;
    for (const auto& [monomial, coefficient] : m_terms) {
        int sum = 0;
        for (std::uint16_t e : monomial)
            sum += e;
        result = std::max(result, sum);
    }
    return result;
}

int MPoly::totalDegree(const std::vector<bool>& mask) const
{
    int result = m_terms.empty() ? -1 : 0;
    for (const auto& [monomial, coefficient] : m_terms)
        result = std::max(result, maskedDegree(monomial, mask));
    return result;
}

void MPoly::addTerm(const Monomial& monomial, const BigRational& coefficient)
{
    if (coefficient.isZero())
        return;
    const Monomial key = MPolys::trimmed(monomial);
    auto it = m_terms.find(key);
    if (it == m_terms.end()) {
        m_terms.emplace(key, coefficient);
        return;
    }
    it->second += coefficient;
    if (it->second.isZero())
        m_terms.erase(it);
}

MPoly MPoly::operator-() const
{
    MPoly result(*this);
    for (auto& [monomial, coefficient] : result.m_terms)
        coefficient = -coefficient;
    return result;
}

MPoly& MPoly::operator+=(const MPoly& other)
{
    for (const auto& [monomial, coefficient] : other.m_terms)
        addTerm(monomial, coefficient);
    return *this;
}

MPoly& MPoly::operator-=(const MPoly& other)
{
    for (const auto& [monomial, coefficient] : other.m_terms)
        addTerm(monomial, -coefficient);
    return *this;
}

MPoly operator*(const MPoly& a, const MPoly& b)
{
    MPoly result;
    for (const auto& [ma, ca] : a.m_terms) {
        for (const auto& [mb, cb] : b.m_terms)
            result.addTerm(multiplyMonomials(ma, mb), ca * cb);
    }
    return result;
}

MPoly MPoly::scaled(const BigRational& factor) const
{
    if (factor.isZero())
        return MPoly();
    MPoly result(*this);
    for (auto& [monomial, coefficient] : result.m_terms)
        coefficient *= factor;
    return result;
}

namespace MPolys {

MPoly power(const MPoly& base, unsigned exponent)
{
    MPoly result(1);
    MPoly b = base;
    while (exponent) {
        if (exponent & 1u)
            result = result * b;
        exponent >>= 1;
        if (exponent)
            b = b * b;
    }
    return result;
}

std::vector<MPoly> coefficients(const MPoly& f, int variable)
{
    std::vector<MPoly> result(std::size_t(std::max(f.degree(variable), 0) + 1));
    for (const auto& [monomial, coefficient] : f.terms())
        result[exponent(monomial, variable)].addTerm(withExponent(monomial, variable, 0), coefficient);
    if (f.isZero())
        result.clear();
    return result;
}

MPoly fromCoefficients(const std::vector<MPoly>& coefficients, int variable)
{
    MPoly result;
    for (std::size_t k = 0; k < coefficients.size(); ++k) {
        for (const auto& [monomial, coefficient] : coefficients[k].terms())
            result.addTerm(withExponent(monomial, variable, int(k)), coefficient);
    }
    return result;
}

MPoly leadingCoefficient(const MPoly& f, int variable)
{
    const std::vector<MPoly> c = coefficients(f, variable);
    return c.empty() ? MPoly() : c.back();
}

MPoly derivative(const MPoly& f, int variable)
{
    MPoly result;
    for (const auto& [monomial, coefficient] : f.terms()) {
        const int e = exponent(monomial, variable);
        if (e > 0)
            result.addTerm(withExponent(monomial, variable, e - 1), coefficient * BigRational(e));
    }
    return result;
}

MPoly evaluate(const MPoly& f, int variable, const BigRational& value)
{
    MPoly result;
    std::vector<BigRational> powers{BigRational(1)};
    for (const auto& [monomial, coefficient] : f.terms()) {
        const int e = exponent(monomial, variable);
        while (int(powers.size()) <= e)
            powers.push_back(powers.back() * value);
        result.addTerm(withExponent(monomial, variable, 0), coefficient * powers[std::size_t(e)]);
    }
    return result;
}

MPoly shifted(const MPoly& f, int variable, const BigRational& shift)
{
    if (shift.isZero())
        return f;
    const std::vector<MPoly> c = coefficients(f, variable);
    const int n = int(c.size()) - 1;
    std::vector<BigRational> shiftPowers{BigRational(1)};
    for (int i = 1; i <= n; ++i)
        shiftPowers.push_back(shiftPowers.back() * shift);
    std::vector<MPoly> result(c.size());
    for (int k = 0; k <= n; ++k) {
        if (c[std::size_t(k)].isZero())
            continue;
        // (v + s)^k = sum binom(k, j) s^(k-j) v^j.
        BigInt binomial = 1;
        for (int j = 0; j <= k; ++j) {
            if (j > 0)
                binomial = binomial * BigInt(k - j + 1) / BigInt(j);
            result[std::size_t(j)] += c[std::size_t(k)].scaled(BigRational(binomial) * shiftPowers[std::size_t(k - j)]);
        }
    }
    return fromCoefficients(result, variable);
}

MPoly renamed(const MPoly& f, const std::vector<int>& order)
{
    MPoly result;
    for (const auto& [monomial, coefficient] : f.terms()) {
        Monomial renamedMonomial;
        for (std::size_t i = 0; i < monomial.size(); ++i) {
            if (monomial[i])
                renamedMonomial = withExponent(renamedMonomial, order.at(i), monomial[i]);
        }
        result.addTerm(renamedMonomial, coefficient);
    }
    return result;
}

MPoly truncated(const MPoly& f, const std::vector<bool>& mask, int maxDegree)
{
    MPoly result;
    for (const auto& [monomial, coefficient] : f.terms()) {
        if (maskedDegree(monomial, mask) <= maxDegree)
            result.addTerm(monomial, coefficient);
    }
    return result;
}

MPoly homogeneousPart(const MPoly& f, const std::vector<bool>& mask, int degree)
{
    MPoly result;
    for (const auto& [monomial, coefficient] : f.terms()) {
        if (maskedDegree(monomial, mask) == degree)
            result.addTerm(monomial, coefficient);
    }
    return result;
}

bool divideExact(const MPoly& a, const MPoly& b, MPoly* quotient, WorkControl& control)
{
    if (b.isZero())
        throw std::domain_error("division by zero polynomial");
    MPoly q;
    if (a.isZero()) {
        if (quotient)
            *quotient = q;
        return true;
    }
    // Quick degree checks.
    const int variables = std::max(a.variableCount(), b.variableCount());
    for (int v = 0; v < variables; ++v) {
        if (b.degree(v) > a.degree(v))
            return false;
    }
    MPoly r = a;
    const Monomial& leadB = b.leadingMonomial();
    const BigRational leadInverse = b.leadingCoefficient().inverse();
    while (!r.isZero()) {
        control.check();
        const Monomial leadR = r.leadingMonomial();
        if (!dividesMonomial(leadB, leadR))
            return false;
        const MPoly t = MPoly::term(divideMonomials(leadR, leadB), r.leadingCoefficient() * leadInverse);
        q += t;
        r -= t * b;
    }
    if (quotient)
        *quotient = std::move(q);
    return true;
}

MPoly integerPrimitive(const MPoly& f, BigRational* unit)
{
    if (f.isZero()) {
        if (unit)
            *unit = 0;
        return f;
    }
    BigInt denominators = 1;
    for (const auto& [monomial, coefficient] : f.terms())
        denominators = lcm(denominators, coefficient.denominator());
    BigInt numerators;
    for (const auto& [monomial, coefficient] : f.terms()) {
        numerators = gcd(numerators, coefficient.numerator() * (denominators / coefficient.denominator()));
        if (numerators.isOne())
            break;
    }
    BigRational factor(denominators, numerators);
    if (f.leadingCoefficient().isNegative())
        factor = -factor;
    if (unit)
        *unit = factor.inverse();
    return f.scaled(factor);
}

namespace {

int lowestVariable(const MPoly& a, const MPoly& b)
{
    const int count = std::max(a.variableCount(), b.variableCount());
    for (int v = 0; v < count; ++v) {
        if (a.dependsOn(v) || b.dependsOn(v))
            return v;
    }
    return -1;
}

// Pseudo-remainder sequences can grow very fast. A gcd that needs this
// much is beyond the work a calculator should do: stop instead.
void checkGrowth(const MPoly& p)
{
    if (p.termCount() > 20000)
        throw WorkStopped{StopReason::SizeLimit};
    for (const auto& [monomial, coefficient] : p.terms()) {
        if (coefficient.numerator().bitLength() + coefficient.denominator().bitLength() > 40000)
            throw WorkStopped{StopReason::SizeLimit};
    }
}

MPoly pseudoRemainder(const MPoly& a, const MPoly& b, int variable, WorkControl& control)
{
    MPoly r = a;
    const int db = b.degree(variable);
    const MPoly lb = leadingCoefficient(b, variable);
    while (!r.isZero() && r.degree(variable) >= db) {
        control.check();
        checkGrowth(r);
        const int shift = r.degree(variable) - db;
        const MPoly lr = leadingCoefficient(r, variable);
        r = lb * r - lr * MPoly::term(withExponent({}, variable, shift), 1) * b;
    }
    return r;
}

} // namespace

MPoly content(const MPoly& f, int variable, WorkControl& control)
{
    std::vector<MPoly> parts = coefficients(f, variable);
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const MPoly& p) { return p.isZero(); }),
                parts.end());
    // A constant coefficient makes the content 1; small ones go first.
    std::sort(parts.begin(), parts.end(),
              [](const MPoly& a, const MPoly& b) { return a.termCount() < b.termCount(); });
    if (!parts.empty() && parts.front().isConstant())
        return MPoly(1);
    MPoly result;
    for (const MPoly& coefficient : parts) {
        if (coefficient.isZero())
            continue;
        result = result.isZero() ? integerPrimitive(coefficient) : gcd(result, coefficient, control);
        if (result.isConstant())
            return MPoly(1);
    }
    return result;
}

namespace {

BigInt maxCoefficient(const MPoly& f)
{
    BigInt result;
    for (const auto& [monomial, coefficient] : f.terms()) {
        if (compareMagnitude(coefficient.numerator(), result) > 0)
            result = coefficient.numerator().abs();
    }
    return result;
}

BigInt integerContent(const MPoly& f)
{
    BigInt result;
    for (const auto& [monomial, coefficient] : f.terms())
        result = Algebra::gcd(result, coefficient.numerator());
    return result;
}

// Rebuilds a polynomial in the variable from the base-xi digits of each
// integer coefficient, with digits in (-xi/2, xi/2].
MPoly fromDigits(const MPoly& image, const BigInt& xi, int variable)
{
    MPoly result;
    for (const auto& [monomial, coefficient] : image.terms()) {
        BigInt value = coefficient.numerator();
        for (int power = 0; !value.isZero(); ++power) {
            BigInt digit = value.mod(xi);
            if (digit * 2 > xi)
                digit -= xi;
            result.addTerm(withExponent(monomial, variable, power), BigRational(digit));
            value = (value - digit) / xi;
        }
    }
    return result;
}

// The heuristic gcd (Char, Geddes and Gonnet) of polynomials with integer
// coefficients, with its integer content. Nothing when it gives up.
std::optional<MPoly> heuristicGcd(const MPoly& a, const MPoly& b, WorkControl& control)
{
    control.check();
    const BigInt contentA = integerContent(a);
    const BigInt contentB = integerContent(b);
    const BigInt commonContent = Algebra::gcd(contentA, contentB);
    if (a.isConstant() || b.isConstant())
        return MPoly(BigRational(commonContent));
    const MPoly pa = a.scaled(BigRational(BigInt(1), contentA));
    const MPoly pb = b.scaled(BigRational(BigInt(1), contentB));
    const int v = lowestVariable(pa, pb);
    if (!pa.dependsOn(v) || !pb.dependsOn(v))
        return std::nullopt;
    const int degree = std::max(pa.degree(v), pb.degree(v));
    BigInt xi = std::min(maxCoefficient(pa), maxCoefficient(pb)) * 2 + 29;
    for (int attempt = 0; attempt < 6; ++attempt) {
        // Evaluations grow with xi^degree; give up before they get huge.
        if (xi.bitLength() * std::size_t(degree) > 120000)
            return std::nullopt;
        const auto image = heuristicGcd(evaluate(pa, v, BigRational(xi)), evaluate(pb, v, BigRational(xi)), control);
        if (image) {
            MPoly candidate = fromDigits(*image, xi, v);
            if (!candidate.isZero()) {
                candidate = integerPrimitive(candidate);
                if (divideExact(pa, candidate, nullptr, control) && divideExact(pb, candidate, nullptr, control))
                    return candidate.scaled(BigRational(commonContent));
            }
        }
        xi = xi * 73794 / 27011;
    }
    return std::nullopt;
}

} // namespace

MPoly gcd(const MPoly& a, const MPoly& b, WorkControl& control)
{
    control.check();
    if (a.isZero())
        return integerPrimitive(b);
    if (b.isZero())
        return integerPrimitive(a);
    if (a.isConstant() || b.isConstant())
        return MPoly(1);
    if (const auto fast = heuristicGcd(integerPrimitive(a), integerPrimitive(b), control))
        return integerPrimitive(*fast);
    const int v = lowestVariable(a, b);
    if (!a.dependsOn(v))
        return gcd(a, content(b, v, control), control);
    if (!b.dependsOn(v))
        return gcd(content(a, v, control), b, control);
    const MPoly ca = content(a, v, control);
    const MPoly cb = content(b, v, control);
    MPoly pa;
    MPoly pb;
    if (!divideExact(a, ca, &pa, control) || !divideExact(b, cb, &pb, control))
        throw std::logic_error("content does not divide");
    const MPoly commonContent = gcd(ca, cb, control);
    if (pa.degree(v) < pb.degree(v))
        std::swap(pa, pb);
    while (!pb.isZero()) {
        control.check();
        if (pb.degree(v) == 0) {
            pa = MPoly(1);
            break;
        }
        MPoly r = pseudoRemainder(pa, pb, v, control);
        pa = std::move(pb);
        if (r.isZero()) {
            pb = MPoly();
        } else {
            MPoly primitive;
            if (!divideExact(r, content(r, v, control), &primitive, control))
                throw std::logic_error("content does not divide");
            pb = std::move(primitive);
        }
    }
    MPoly primitiveGcd = integerPrimitive(pa);
    if (primitiveGcd.degree(v) > 0) {
        MPoly p;
        if (divideExact(primitiveGcd, content(primitiveGcd, v, control), &p, control))
            primitiveGcd = p;
    } else {
        primitiveGcd = MPoly(1);
    }
    return integerPrimitive(commonContent * primitiveGcd);
}

IntPoly toIntPoly(const MPoly& f, int variable)
{
    IntPoly result(std::size_t(std::max(f.degree(variable), 0) + 1));
    for (const auto& [monomial, coefficient] : f.terms()) {
        if (!coefficient.isInteger())
            throw std::logic_error("coefficient is not an integer");
        result[exponent(monomial, variable)] = coefficient.numerator();
    }
    IntPolys::trim(result);
    return result;
}

MPoly fromIntPoly(const IntPoly& f, int variable)
{
    MPoly result;
    for (std::size_t k = 0; k < f.size(); ++k)
        result.addTerm(withExponent({}, variable, int(k)), BigRational(f[k]));
    return result;
}

} // namespace MPolys

bool PolynomialFactorization::isComplete() const
{
    return std::all_of(factors.cbegin(), factors.cend(), [](const PolynomialFactor& f) { return f.proven; });
}

namespace {

using QPoly = std::vector<BigRational>;

void trimQ(QPoly& f)
{
    while (!f.empty() && f.back().isZero())
        f.pop_back();
}

QPoly mulQ(const QPoly& a, const QPoly& b)
{
    if (a.empty() || b.empty())
        return {};
    QPoly result(a.size() + b.size() - 1);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].isZero())
            continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            result[i + j] += a[i] * b[j];
    }
    trimQ(result);
    return result;
}

QPoly subQ(const QPoly& a, const QPoly& b)
{
    QPoly result(std::max(a.size(), b.size()));
    for (std::size_t i = 0; i < result.size(); ++i) {
        if (i < a.size())
            result[i] += a[i];
        if (i < b.size())
            result[i] -= b[i];
    }
    trimQ(result);
    return result;
}

void divModQ(const QPoly& a, const QPoly& b, QPoly* quotient, QPoly* remainder)
{
    QPoly r = a;
    QPoly q(a.size() >= b.size() ? a.size() - b.size() + 1 : 0);
    const BigRational leadInverse = b.back().inverse();
    while (r.size() >= b.size() && !r.empty()) {
        const std::size_t shift = r.size() - b.size();
        const BigRational c = r.back() * leadInverse;
        q[shift] = c;
        for (std::size_t j = 0; j < b.size(); ++j)
            r[shift + j] -= c * b[j];
        r.pop_back();
        trimQ(r);
    }
    trimQ(q);
    if (quotient)
        *quotient = std::move(q);
    if (remainder)
        *remainder = std::move(r);
}

// The inverse of a mod m in Q[x] for coprime a and m.
QPoly inverseModQ(const QPoly& a, const QPoly& m)
{
    QPoly r0 = m;
    QPoly r1;
    divModQ(a, m, nullptr, &r1);
    QPoly t0;
    QPoly t1{BigRational(1)};
    while (!r1.empty() && r1.size() > 1) {
        QPoly q;
        QPoly r;
        divModQ(r0, r1, &q, &r);
        r0 = std::move(r1);
        r1 = std::move(r);
        QPoly t = subQ(t0, mulQ(q, t1));
        t0 = std::move(t1);
        t1 = std::move(t);
    }
    if (r1.empty())
        throw std::logic_error("factors are not coprime");
    const BigRational scale = r1[0].inverse();
    for (BigRational& c : t1)
        c *= scale;
    QPoly result;
    divModQ(t1, m, nullptr, &result);
    return result;
}

MPoly fromQPoly(const QPoly& f, int variable, const Monomial& times = {})
{
    MPoly result;
    for (std::size_t k = 0; k < f.size(); ++k) {
        if (!f[k].isZero())
            result.addTerm(MPolys::withExponent(times, variable, int(k)), f[k]);
    }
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

class Factorizer {
public:
    explicit Factorizer(WorkControl& control) : m_control(control) {}

    std::vector<PolynomialFactor> factors;
    StopReason stopReason = StopReason::None;

    void factorPrimitive(MPoly g, int multiplicity)
    {
        if (g.isConstant())
            return;
        // Monomial content: x^k for each variable.
        const int count = g.variableCount();
        for (int v = 0; v < count; ++v) {
            int lowest = -1;
            for (const auto& [monomial, coefficient] : g.terms()) {
                const int e = MPolys::exponent(monomial, v);
                lowest = lowest < 0 ? e : std::min(lowest, e);
            }
            if (lowest > 0) {
                add(MPoly::variable(v), multiplicity * lowest, true);
                MPoly reduced;
                for (const auto& [monomial, coefficient] : g.terms())
                    reduced.addTerm(MPolys::withExponent(monomial, v, MPolys::exponent(monomial, v) - lowest),
                                    coefficient);
                g = reduced;
            }
        }
        if (g.isConstant())
            return;
        // The main variable has the lowest positive degree.
        int x = -1;
        for (int v = 0; v < count; ++v) {
            const int d = g.degree(v);
            if (d > 0 && (x < 0 || d < g.degree(x)))
                x = v;
        }
        const MPoly cont = MPolys::content(g, x, m_control);
        if (!cont.isConstant()) {
            factorPrimitive(cont, multiplicity);
            MPoly quotient;
            MPolys::divideExact(g, cont, &quotient, m_control);
            g = MPolys::integerPrimitive(quotient);
        }
        for (const auto& [part, k] : squareFree(g, x))
            factorSquareFree(part, x, multiplicity * k);
    }

private:
    void add(const MPoly& factor, int multiplicity, bool proven)
    {
        const MPoly normalized = MPolys::integerPrimitive(factor);
        for (PolynomialFactor& existing : factors) {
            if (existing.factor == normalized) {
                existing.multiplicity += multiplicity;
                existing.proven = existing.proven && proven;
                return;
            }
        }
        factors.push_back({normalized, multiplicity, proven});
    }

    // True when some point keeps the degree in x and gives a square-free
    // image; then f is square-free too. Most inputs pass, without any
    // multivariate gcd.
    bool provablySquareFree(const MPoly& f, int x)
    {
        std::vector<int> others;
        for (int v = 0; v < f.variableCount(); ++v) {
            if (v != x && f.dependsOn(v))
                others.push_back(v);
        }
        const MPoly lc = MPolys::leadingCoefficient(f, x);
        std::uint64_t state = 0x2545f4914f6cdd1dull;
        for (int attempt = 0; attempt < 4; ++attempt) {
            MPoly image = f;
            MPoly lcImage = lc;
            for (int v : others) {
                state = state * 6364136223846793005ull + 1442695040888963407ull;
                const BigRational value(static_cast<long long>((state >> 33) % 23) - 11);
                image = MPolys::evaluate(image, v, value);
                lcImage = MPolys::evaluate(lcImage, v, value);
            }
            if (lcImage.isZero())
                continue;
            const IntPoly u = MPolys::toIntPoly(MPolys::integerPrimitive(image), x);
            return IntPolys::degree(IntPolys::gcd(u, IntPolys::derivative(u), m_control)) == 0;
        }
        return false;
    }

    std::vector<std::pair<MPoly, int>> squareFree(const MPoly& f, int x)
    {
        std::vector<std::pair<MPoly, int>> result;
        if (provablySquareFree(f, x))
            return {{f, 1}};
        const MPoly fp = MPolys::derivative(f, x);
        const MPoly a0 = MPolys::gcd(f, fp, m_control);
        MPoly b;
        MPoly c;
        if (!MPolys::divideExact(f, a0, &b, m_control) || !MPolys::divideExact(fp, a0, &c, m_control))
            throw std::logic_error("square-free decomposition failed");
        MPoly d = c - MPolys::derivative(b, x);
        for (int i = 1; b.degree(x) > 0; ++i) {
            m_control.check();
            const MPoly a = d.isZero() ? MPolys::integerPrimitive(b) : MPolys::gcd(b, d, m_control);
            MPoly nextB;
            MPoly nextC;
            if (!MPolys::divideExact(b, a, &nextB, m_control) || !MPolys::divideExact(d, a, &nextC, m_control))
                throw std::logic_error("square-free decomposition failed");
            if (a.degree(x) > 0)
                result.emplace_back(MPolys::integerPrimitive(a), i);
            b = std::move(nextB);
            d = nextC - MPolys::derivative(b, x);
        }
        return result;
    }

    void factorSquareFree(const MPoly& f, int x, int multiplicity)
    {
        bool univariate = true;
        for (int v = 0; v < f.variableCount(); ++v) {
            if (v != x && f.dependsOn(v))
                univariate = false;
        }
        if (univariate) {
            bool complete = true;
            const IntPoly poly = MPolys::toIntPoly(MPolys::integerPrimitive(f), x);
            const std::vector<IntPoly> parts = IntPolys::factorSquareFree(poly, m_control, &complete);
            if (!complete)
                stopReason = StopReason::TimeLimit;
            for (std::size_t i = 0; i < parts.size(); ++i)
                add(MPolys::fromIntPoly(parts[i], x), multiplicity, complete || i + 1 < parts.size());
            return;
        }
        for (const auto& [part, proven] : multivariate(f, x))
            add(part, multiplicity, proven);
    }

    // Factors a primitive, square-free polynomial in x and other variables.
    std::vector<std::pair<MPoly, bool>> multivariate(const MPoly& f, int x)
    {
        const int n = f.degree(x);
        if (n == 1)
            return {{f, true}};
        std::vector<int> others;
        for (int v = 0; v < f.variableCount(); ++v) {
            if (v != x && f.dependsOn(v))
                others.push_back(v);
        }
        const MPoly lc = MPolys::leadingCoefficient(f, x);

        // Look for a point where f keeps its degree and stays square-free.
        // The point with the fewest univariate factors is best.
        std::vector<BigRational> bestPoint;
        std::vector<IntPoly> bestFactors;
        int valid = 0;
        std::uint64_t state = 0x9e3779b97f4a7c15ull;
        for (int attempt = 0; attempt < 60 && valid < 3; ++attempt) {
            m_control.check();
            std::vector<BigRational> point(others.size());
            if (attempt > 0) {
                const int range = 1 + attempt / 4;
                for (BigRational& value : point) {
                    state = state * 6364136223846793005ull + 1442695040888963407ull;
                    value = BigRational(static_cast<long long>((state >> 33) % std::uint64_t(2 * range + 1)) - range);
                }
            }
            MPoly image = f;
            MPoly lcImage = lc;
            for (std::size_t k = 0; k < others.size(); ++k) {
                image = MPolys::evaluate(image, others[k], point[k]);
                lcImage = MPolys::evaluate(lcImage, others[k], point[k]);
            }
            if (lcImage.isZero() || image.degree(x) != n)
                continue;
            const IntPoly u = MPolys::toIntPoly(MPolys::integerPrimitive(image), x);
            if (IntPolys::degree(IntPolys::gcd(u, IntPolys::derivative(u), m_control)) > 0)
                continue;
            bool complete = true;
            const std::vector<IntPoly> parts = IntPolys::factorSquareFree(u, m_control, &complete);
            if (!complete)
                throw WorkStopped{StopReason::TimeLimit};
            ++valid;
            if (bestFactors.empty() || parts.size() < bestFactors.size()) {
                bestFactors = parts;
                bestPoint = point;
            }
            if (parts.size() == 1)
                return {{f, true}};
        }
        if (valid == 0) {
            stopReason = StopReason::TimeLimit;
            return {{f, false}};
        }

        // Move the point to the origin.
        MPoly g = f;
        for (std::size_t k = 0; k < others.size(); ++k)
            g = MPolys::shifted(g, others[k], bestPoint[k]);

        std::vector<std::pair<MPoly, bool>> found;
        MPoly rest = g;
        try {
            lift(g, x, others, bestFactors, found, rest);
        } catch (const WorkStopped& stopped) {
            if (stopped.reason == StopReason::Cancelled)
                throw;
            stopReason = stopped.reason;
            if (!rest.isConstant())
                found.emplace_back(rest, false);
        }
        // Back to the original variables.
        for (auto& [part, proven] : found) {
            for (std::size_t k = 0; k < others.size(); ++k)
                part = MPolys::shifted(part, others[k], -bestPoint[k]);
            part = MPolys::integerPrimitive(part);
        }
        return found;
    }

    // Lifts the factors of g(x, 0) to power series in the other variables,
    // then tries products of the lifted factors. rest is what is left.
    void lift(const MPoly& g, int x, const std::vector<int>& others, const std::vector<IntPoly>& imageFactors,
              std::vector<std::pair<MPoly, bool>>& found, MPoly& rest)
    {
        std::vector<bool> mask(std::size_t(g.variableCount()) + 1, false);
        for (int v : others)
            mask[std::size_t(v)] = true;
        const MPoly lc = MPolys::leadingCoefficient(g, x);
        const int bound = g.totalDegree(mask) + lc.totalDegree(mask);

        // Monic factors of g(x, 0) and their Bezout cofactors.
        const std::size_t r = imageFactors.size();
        std::vector<QPoly> u(r);
        for (std::size_t i = 0; i < r; ++i) {
            QPoly q;
            for (const BigInt& c : imageFactors[i])
                q.emplace_back(c);
            const BigRational leadInverse = q.back().inverse();
            for (BigRational& c : q)
                c *= leadInverse;
            u[i] = q;
        }
        std::vector<QPoly> s(r);
        for (std::size_t i = 0; i < r; ++i) {
            QPoly product{BigRational(1)};
            for (std::size_t j = 0; j < r; ++j) {
                if (j != i)
                    product = mulQ(product, u[j]);
            }
            s[i] = inverseModQ(product, u[i]);
        }

        // g / lc(g) as a power series: monic in x.
        const BigRational lc0 = lc.constant();
        MPoly inverse(lc0.inverse());
        for (int t = 1; t <= bound; ++t) {
            MPoly sum;
            for (int k = 1; k <= t; ++k)
                sum += MPolys::homogeneousPart(lc, mask, k) * MPolys::homogeneousPart(inverse, mask, t - k);
            inverse += sum.scaled(-lc0.inverse());
        }
        const MPoly target = MPolys::truncated(g * inverse, mask, bound);

        std::vector<MPoly> lifted(r);
        for (std::size_t i = 0; i < r; ++i)
            lifted[i] = fromQPoly(u[i], x);
        for (int t = 1; t <= bound; ++t) {
            m_control.check();
            MPoly product(1);
            for (const MPoly& factor : lifted)
                product = MPolys::truncated(product * factor, mask, t);
            const MPoly error = MPolys::homogeneousPart(target - product, mask, t);
            // The error by monomial in the other variables.
            std::map<Monomial, QPoly> byMonomial;
            for (const auto& [monomial, coefficient] : error.terms()) {
                const Monomial outside = MPolys::withExponent(monomial, x, 0);
                QPoly& e = byMonomial[outside];
                const std::size_t k = MPolys::exponent(monomial, x);
                if (e.size() <= k)
                    e.resize(k + 1);
                e[k] = coefficient;
            }
            for (auto& [outside, e] : byMonomial) {
                trimQ(e);
                for (std::size_t i = 0; i < r; ++i) {
                    QPoly delta;
                    divModQ(mulQ(e, s[i]), u[i], nullptr, &delta);
                    lifted[i] += fromQPoly(delta, x, outside);
                }
            }
        }

        // Recombination: a true factor h has lc(g/h) * h = lc * product of
        // some lifted factors, truncated to the degree bound.
        std::vector<MPoly> remaining = lifted;
        rest = g;
        for (std::size_t size = 1; 2 * size <= remaining.size();) {
            bool foundOne = false;
            std::vector<std::size_t> combination(size);
            for (std::size_t i = 0; i < size; ++i)
                combination[i] = i;
            do {
                m_control.check();
                MPoly candidate = MPolys::leadingCoefficient(rest, x);
                for (std::size_t index : combination)
                    candidate = MPolys::truncated(candidate * remaining[index], mask, bound);
                if (candidate.degree(x) < 1)
                    continue;
                MPoly h;
                if (!MPolys::divideExact(candidate, MPolys::content(candidate, x, m_control), &h, m_control))
                    continue;
                h = MPolys::integerPrimitive(h);
                MPoly quotient;
                if (!MPolys::divideExact(rest, h, &quotient, m_control))
                    continue;
                found.emplace_back(h, true);
                rest = quotient;
                for (std::size_t i = size; i-- > 0;)
                    remaining.erase(remaining.begin() + std::ptrdiff_t(combination[i]));
                foundOne = true;
                break;
            } while (nextCombination(combination, remaining.size()));
            if (!foundOne)
                ++size;
        }
        if (rest.degree(x) > 0)
            found.emplace_back(MPolys::integerPrimitive(rest), true);
        rest = MPoly(1);
    }

    WorkControl& m_control;
};

} // namespace

PolynomialFactorization PolynomialFactorizer::factorOverRationals(const MPoly& f, WorkControl& control)
{
    PolynomialFactorization result;
    if (f.isZero()) {
        result.unit = 0;
        return result;
    }
    const MPoly primitive = MPolys::integerPrimitive(f, &result.unit);
    Factorizer factorizer(control);
    try {
        factorizer.factorPrimitive(primitive, 1);
    } catch (const WorkStopped& stopped) {
        if (stopped.reason == StopReason::Cancelled)
            throw;
        // Keep what was found and leave the rest as one unproven factor.
        MPoly product(1);
        for (const PolynomialFactor& factor : factorizer.factors)
            product = product * MPolys::power(factor.factor, unsigned(factor.multiplicity));
        MPoly rest;
        WorkControl unlimited;
        if (MPolys::divideExact(primitive, product, &rest, unlimited) && !rest.isConstant())
            factorizer.factors.push_back({MPolys::integerPrimitive(rest), 1, false});
        else if (!rest.isConstant())
            factorizer.factors = {{primitive, 1, false}};
        factorizer.stopReason = stopped.reason;
    }
    result.factors = factorizer.factors;
    result.stopReason = factorizer.stopReason;
    // The unit makes the product exact, whatever signs the parts have.
    MPoly product(1);
    for (const PolynomialFactor& factor : result.factors)
        product = product * MPolys::power(factor.factor, unsigned(factor.multiplicity));
    result.unit = f.leadingCoefficient() / product.leadingCoefficient();
    if (product.scaled(result.unit) != f)
        throw std::logic_error("factorization does not reproduce the polynomial");
    return result;
}

} // namespace Algebra
