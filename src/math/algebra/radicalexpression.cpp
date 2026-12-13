// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/radicalexpression.h"

#include "math/algebra/integerfactorization.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <tuple>

namespace Algebra {

namespace {

using Radical = RadicalExpression;

long double toLongDouble(const BigRational& value)
{
    return static_cast<long double>(value.toDouble());
}

// "c*text" with the sign left out, for a positive c: sqrt(2), 3*sqrt(2),
// sqrt(5)/2, 3*sqrt(5)/2.
std::string scaledText(const BigRational& magnitude, const std::string& text)
{
    std::string result;
    if (!magnitude.numerator().isOne())
        result = magnitude.numerator().toString() + "*";
    result += text;
    if (!magnitude.denominator().isOne())
        result += "/" + magnitude.denominator().toString();
    return result;
}

std::string rootText(const BigInt& n, const BigInt& radicand)
{
    if (n == BigInt(2))
        return "sqrt(" + radicand.toString() + ")";
    if (n == BigInt(3))
        return "cbrt(" + radicand.toString() + ")";
    return "root(" + n.toString() + ";" + radicand.toString() + ")";
}

// Multiplies a monomial by p^e, moving whole powers of p into the
// coefficient.
void multiplyRadical(Radical::Monomial* monomial, BigRational* coefficient, const BigInt& base,
                     const BigRational& exponent)
{
    BigRational sum = exponent;
    const auto it = monomial->radicals.find(base);
    if (it != monomial->radicals.end())
        sum += it->second;
    const BigInt whole = sum.floor();
    if (!whole.isZero()) {
        *coefficient *= pow(BigRational(base), int(whole.toInt64()));
        sum -= BigRational(whole);
    }
    if (sum.isZero()) {
        if (it != monomial->radicals.end())
            monomial->radicals.erase(it);
    } else {
        monomial->radicals[base] = sum;
    }
}

Radical::Monomial multiplyMonomials(const Radical::Monomial& a, const Radical::Monomial& b,
                                    BigRational* coefficient)
{
    Radical::Monomial result = a;
    for (const auto& [base, exponent] : b.radicals)
        multiplyRadical(&result, coefficient, base, exponent);
    if (a.imaginary && b.imaginary) {
        result.imaginary = false;
        *coefficient = -*coefficient;
    } else {
        result.imaginary = a.imaginary || b.imaginary;
    }
    for (const auto& [text, power] : b.named)
        result.named[text] += power;
    return result;
}

} // namespace

std::optional<BigInt> RadicalExpression::Monomial::squareRootOf() const
{
    if (imaginary || !named.empty() || radicals.empty())
        return std::nullopt;
    BigInt product = 1;
    for (const auto& [base, exponent] : radicals) {
        if (exponent != BigRational(BigInt(1), BigInt(2)))
            return std::nullopt;
        product *= base;
    }
    return product;
}

std::complex<long double> RadicalExpression::Monomial::radicalValue() const
{
    long double logarithm = 0;
    for (const auto& [base, exponent] : radicals)
        logarithm += static_cast<long double>(base.log2Abs()) * toLongDouble(exponent);
    const long double magnitude = std::exp2(logarithm);
    return imaginary ? std::complex<long double>(0, magnitude) : std::complex<long double>(magnitude, 0);
}

std::string RadicalExpression::Monomial::text() const
{
    // Radicals with the same index share one root: sqrt(6), cbrt(4).
    std::map<BigInt, BigInt> roots;
    for (const auto& [base, exponent] : radicals) {
        BigInt& radicand = roots.try_emplace(exponent.denominator(), BigInt(1)).first->second;
        radicand *= pow(base, unsigned(exponent.numerator().toInt64()));
    }
    std::vector<std::string> parts;
    for (const auto& [index, radicand] : roots)
        parts.push_back(rootText(index, radicand));
    for (const auto& [text, power] : named)
        parts.push_back(power == 1 ? text : text + "^" + std::to_string(power));
    if (imaginary)
        parts.push_back("i");
    std::string result;
    for (const std::string& part : parts)
        result += (result.empty() ? "" : "*") + part;
    return result;
}

bool operator==(const RadicalExpression::Monomial& a, const RadicalExpression::Monomial& b)
{
    return a.radicals == b.radicals && a.imaginary == b.imaginary && a.named == b.named;
}

bool operator<(const RadicalExpression::Monomial& a, const RadicalExpression::Monomial& b)
{
    return std::tie(a.radicals, a.imaginary, a.named) < std::tie(b.radicals, b.imaginary, b.named);
}

RadicalExpression RadicalExpression::named(const std::string& text, std::complex<long double> value,
                                           const BigRational& coefficient)
{
    RadicalExpression result;
    if (!coefficient.isZero()) {
        Monomial monomial;
        monomial.named[text] = 1;
        result.m_terms.push_back({monomial, coefficient, value});
    }
    return result;
}

RadicalExpression RadicalExpression::imaginaryUnit()
{
    RadicalExpression result;
    Monomial monomial;
    monomial.imaginary = true;
    result.m_terms.push_back({monomial, 1, {0, 1}});
    return result;
}

RadicalExpression RadicalExpression::radical(const BigInt& base, const BigRational& exponent)
{
    RadicalExpression result;
    Monomial monomial;
    BigRational coefficient = 1;
    multiplyRadical(&monomial, &coefficient, base, exponent);
    if (monomial.isOne())
        return coefficient;
    result.m_terms.push_back({monomial, coefficient, monomial.radicalValue()});
    return result;
}

bool RadicalExpression::isReal() const
{
    return std::none_of(m_terms.begin(), m_terms.end(), [](const Term& t) { return t.monomial.imaginary; });
}

std::complex<long double> RadicalExpression::value() const
{
    std::complex<long double> result(toLongDouble(m_rational), 0);
    for (const Term& term : m_terms)
        result += term.value * toLongDouble(term.coefficient);
    return result;
}

RadicalExpression RadicalExpression::realPart() const
{
    RadicalExpression result(m_rational);
    for (const Term& term : m_terms) {
        if (!term.monomial.imaginary)
            result.m_terms.push_back(term);
    }
    return result;
}

RadicalExpression RadicalExpression::imaginaryPart() const
{
    RadicalExpression result;
    for (const Term& term : m_terms) {
        if (term.monomial.imaginary) {
            Term real = term;
            real.monomial.imaginary = false;
            real.value = std::complex<long double>(term.value.imag(), 0);
            result.add(real);
        }
    }
    return result;
}

RadicalExpression RadicalExpression::conjugate() const
{
    return realPart() - imaginaryPart() * imaginaryUnit();
}

void RadicalExpression::add(const Term& term)
{
    if (term.monomial.isOne()) {
        m_rational += term.coefficient;
        return;
    }
    for (auto it = m_terms.begin(); it != m_terms.end(); ++it) {
        if (it->monomial == term.monomial) {
            it->coefficient += term.coefficient;
            if (it->coefficient.isZero())
                m_terms.erase(it);
            return;
        }
    }
    if (!term.coefficient.isZero())
        m_terms.push_back(term);
}

RadicalExpression RadicalExpression::operator-() const
{
    return scaled(-1);
}

RadicalExpression& RadicalExpression::operator+=(const RadicalExpression& other)
{
    m_rational += other.m_rational;
    for (const Term& term : other.m_terms)
        add(term);
    return *this;
}

RadicalExpression& RadicalExpression::operator-=(const RadicalExpression& other)
{
    return *this += -other;
}

RadicalExpression RadicalExpression::scaled(const BigRational& factor) const
{
    RadicalExpression result;
    if (factor.isZero())
        return result;
    result.m_rational = m_rational * factor;
    for (const Term& term : m_terms)
        result.m_terms.push_back({term.monomial, term.coefficient * factor, term.value});
    return result;
}

RadicalExpression operator*(const RadicalExpression& a, const RadicalExpression& b)
{
    RadicalExpression result(a.m_rational * b.m_rational);
    for (const auto& term : b.m_terms)
        result.add({term.monomial, term.coefficient * a.m_rational, term.value});
    for (const auto& term : a.m_terms)
        result.add({term.monomial, term.coefficient * b.m_rational, term.value});
    for (const auto& x : a.m_terms) {
        for (const auto& y : b.m_terms) {
            BigRational factor = 1;
            const RadicalExpression::Monomial monomial = multiplyMonomials(x.monomial, y.monomial, &factor);
            // The value of the monomial without the factor taken out.
            const std::complex<long double> value = x.value * y.value / toLongDouble(factor);
            result.add({monomial, x.coefficient * y.coefficient * factor, value});
        }
    }
    return result;
}

bool operator==(const RadicalExpression& a, const RadicalExpression& b)
{
    return (a - b).isZero();
}

std::string RadicalExpression::text() const
{
    std::string result;
    if (!m_rational.isZero())
        result = m_rational.toString();
    // Real terms first, then those with i.
    std::vector<const Term*> order;
    for (const Term& term : m_terms)
        order.push_back(&term);
    std::stable_sort(order.begin(), order.end(),
                     [](const Term* x, const Term* y) { return !x->monomial.imaginary && y->monomial.imaginary; });
    for (const Term* term : order) {
        if (term->coefficient.isNegative())
            result += "-";
        else if (!result.empty())
            result += "+";
        result += scaledText(term->coefficient.abs(), term->monomial.text());
    }
    return result.empty() ? "0" : result;
}

bool RadicalExpression::isSum() const
{
    return m_terms.size() + (m_rational.isZero() ? 0 : 1) > 1;
}

RadicalPoly RadicalPolys::fromMPoly(const MPoly& f)
{
    RadicalPoly result;
    for (const auto& [monomial, coefficient] : f.terms())
        result.emplace(monomial, RadicalExpression(coefficient));
    return result;
}

bool RadicalPolys::isRational(const RadicalPoly& f)
{
    return std::all_of(f.begin(), f.end(), [](const auto& term) { return term.second.isRational(); });
}

int RadicalPolys::totalDegree(const RadicalPoly& f)
{
    int result = 0;
    for (const auto& term : f) {
        int degree = 0;
        for (std::uint16_t e : term.first)
            degree += e;
        result = std::max(result, degree);
    }
    return result;
}

namespace Radicals {

RadicalExpression realRoot(const BigRational& value, int n)
{
    if (value.isZero() || n == 1)
        return value;
    if (value.isNegative()) {
        if (n % 2 == 0)
            throw std::domain_error("even root of a negative number");
        return -realRoot(-value, n);
    }
    WorkControl control;
    control.setDeadline(WorkControl::Clock::now() + std::chrono::milliseconds(300));
    RadicalExpression result(1);
    for (int part = 0; part < 2; ++part) {
        const BigInt& number = part == 0 ? value.numerator() : value.denominator();
        if (number.isOne())
            continue;
        const IntegerFactorization factorization = IntegerFactorizer::factorize(number, control);
        for (const PrimePower& power : factorization.factors) {
            const BigRational exponent(BigInt(part == 0 ? power.exponent : -power.exponent), BigInt(n));
            result = result * RadicalExpression::radical(power.base, exponent);
        }
    }
    return result;
}

namespace {

// Reads a + b*sqrt(m) back from an expression with one square root term.
bool asSurd(const RadicalExpression& value, BigRational* a, BigRational* b, BigInt* m)
{
    if (value.terms().size() != 1)
        return false;
    const auto root = value.terms().front().monomial.squareRootOf();
    if (!root)
        return false;
    *a = value.rational();
    *b = value.terms().front().coefficient;
    *m = *root;
    return true;
}

} // namespace

RadicalExpression squareRoot(const RadicalExpression& value)
{
    if (value.isRational())
        return realRoot(value.rational(), 2);
    // c * monomial with only radicals: halve the exponents.
    if (value.rational().isZero() && value.terms().size() == 1) {
        const RadicalExpression::Term& term = value.terms().front();
        if (!term.monomial.imaginary && term.monomial.named.empty() && term.coefficient.sign() > 0) {
            RadicalExpression result = realRoot(term.coefficient, 2);
            for (const auto& [base, exponent] : term.monomial.radicals)
                result = result * RadicalExpression::radical(base, exponent * BigRational(BigInt(1), BigInt(2)));
            return result;
        }
    }
    BigRational a;
    BigRational b;
    BigInt m;
    // sqrt(a + b*sqrt(m)) = sqrt((a+d)/2) + sqrt((a-d)/2) when
    // a^2 - b^2 m = d^2.
    if (asSurd(value, &a, &b, &m)) {
        const BigRational square = a * a - b * b * BigRational(m);
        if (!square.isNegative()) {
            const RadicalExpression d = realRoot(square, 2);
            if (d.isRational() && a > d.rational()) {
                const BigRational dd = d.rational();
                const RadicalExpression first = realRoot((a + dd) / BigRational(2), 2);
                const RadicalExpression second = realRoot((a - dd) / BigRational(2), 2);
                return b.isNegative() ? first - second : first + second;
            }
        }
    }
    // Takes the square part of the rational content out: sqrt(4a) is
    // 2*sqrt(a), and sqrt(a/2) is sqrt(2a)/2.
    BigInt numerators = value.rational().numerator().abs();
    BigInt denominators = value.rational().denominator();
    for (const RadicalExpression::Term& term : value.terms()) {
        numerators = gcd(numerators, term.coefficient.numerator().abs());
        denominators = denominators / gcd(denominators, term.coefficient.denominator()) * term.coefficient.denominator();
    }
    const RadicalExpression contentRoot = realRoot(BigRational(numerators, denominators), 2);
    const BigRational outside = contentRoot.isRational() ? contentRoot.rational()
                                                         : contentRoot.terms().front().coefficient;
    const RadicalExpression inside = value.scaled((outside * outside).inverse());
    const long double approximate = std::sqrt(inside.value().real());
    return RadicalExpression::named("sqrt(" + inside.text() + ")", {approximate, 0}).scaled(outside);
}

std::optional<RadicalExpression> cosPi(long long a, long long b)
{
    if (b <= 0)
        return std::nullopt;
    const long long g = std::gcd(std::llabs(a), b);
    a /= g;
    b /= g;
    // Reduce the angle to [0, pi] with cos(-x) = cos(x) and period 2 pi.
    a %= 2 * b;
    if (a < 0)
        a += 2 * b;
    if (a > b)
        a = 2 * b - a;
    // Then to [0, pi/2] with cos(pi - x) = -cos(x).
    bool negative = false;
    if (2 * a > b) {
        a = b - a;
        negative = true;
    }
    const long long g2 = std::gcd(a, b);
    if (g2 > 0) {
        a /= g2;
        b /= g2;
    }
    const auto root = [](int m) { return realRoot(m, 2); };
    const auto half = BigRational(BigInt(1), BigInt(2));
    const auto quarter = BigRational(BigInt(1), BigInt(4));
    std::optional<RadicalExpression> result;
    if (a == 0)
        result = RadicalExpression(1);
    else if (a == 1 && b == 2)
        result = RadicalExpression(0);
    else if (a == 1 && b == 3)
        result = RadicalExpression(half);
    else if (a == 1 && b == 4)
        result = root(2).scaled(half);
    else if (a == 1 && b == 6)
        result = root(3).scaled(half);
    else if (a == 1 && b == 12)
        result = (root(6) + root(2)).scaled(quarter);
    else if (a == 5 && b == 12)
        result = (root(6) - root(2)).scaled(quarter);
    else if (a == 1 && b == 5)
        result = (RadicalExpression(1) + root(5)).scaled(quarter);
    else if (a == 2 && b == 5)
        result = (root(5) - RadicalExpression(1)).scaled(quarter);
    else if (a == 1 && b == 8)
        result = squareRoot(RadicalExpression(2) + root(2)).scaled(half);
    else if (a == 3 && b == 8)
        result = squareRoot(RadicalExpression(2) - root(2)).scaled(half);
    else if (a == 1 && b == 10)
        result = squareRoot(RadicalExpression(10) + root(5).scaled(2)).scaled(quarter);
    else if (a == 3 && b == 10)
        result = squareRoot(RadicalExpression(10) - root(5).scaled(2)).scaled(quarter);
    if (result && negative)
        result = -*result;
    return result;
}

} // namespace Radicals

} // namespace Algebra
