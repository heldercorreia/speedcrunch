// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/factorizefields.h"

#include "core/evaluator/rootof.h"
#include "core/format/polynomialtext.h"
#include "math/algebra/gaussianpoly.h"
#include "math/algebra/mpoly.h"
#include "math/algebra/polynomialsplit.h"

#include <algorithm>
#include <cmath>
#include <functional>

using Algebra::BigInt;
using Algebra::BigRational;
using Algebra::IntPoly;
using Algebra::MPoly;
using Algebra::RadicalPoly;
using FactorizeReader::Kind;
namespace MPolys = Algebra::MPolys;
namespace IntPolys = Algebra::IntPolys;
namespace GaussianPolys = Algebra::GaussianPolys;

namespace {

using Radical = Algebra::RadicalExpression;
using FactorizeFields::Field;

// A polynomial with its multiplicity in a split.
struct Piece {
    RadicalPoly polynomial;
    int multiplicity = 1;
    bool proven = true;
};

// polynomial = scale * product of the pieces.
struct Pieces {
    Radical scale = Radical(1);
    std::vector<Piece> pieces;
};

Radical power(const Radical& base, int exponent)
{
    Radical result(1);
    for (int k = 0; k < exponent; ++k)
        result = result * base;
    return result;
}

void addTerm(RadicalPoly& f, const Algebra::Monomial& monomial, const Radical& coefficient)
{
    if (coefficient.isZero())
        return;
    const auto it = f.find(monomial);
    if (it == f.end()) {
        f.emplace(monomial, coefficient);
        return;
    }
    it->second += coefficient;
    if (it->second.isZero())
        f.erase(it);
}

RadicalPoly scaled(const RadicalPoly& f, const Radical& factor)
{
    RadicalPoly result;
    for (const auto& [monomial, coefficient] : f)
        addTerm(result, monomial, coefficient * factor);
    return result;
}

RadicalPoly sum(RadicalPoly a, const RadicalPoly& b)
{
    for (const auto& [monomial, coefficient] : b)
        addTerm(a, monomial, coefficient);
    return a;
}

RadicalPoly variable(int v)
{
    RadicalPoly result;
    result.emplace(MPolys::withExponent({}, v, 1), Radical(1));
    return result;
}

int degreeIn(const RadicalPoly& f, int v)
{
    int result = 0;
    for (const auto& term : f)
        result = std::max(result, int(MPolys::exponent(term.first, v)));
    return result;
}

Radical numberPower(const FactorizeReader::Variables& variables, int v, int exponent)
{
    switch (variables.kinds.at(v)) {
    case Kind::ImaginaryUnit:
        return power(Radical::imaginaryUnit(), exponent);
    case Kind::Radical: {
        const auto& atom = variables.atoms.at(v);
        return Radical::radical(atom.base, BigRational(BigInt(exponent), BigInt(atom.index)));
    }
    default:
        return power(Radical::named(variables.names.at(v).toStdString(), variables.atoms.at(v).value), exponent);
    }
}

class Splitter {
public:
    Splitter(const FactorizeFields::Setup& setup, Algebra::WorkControl& control)
        : m_setup(setup)
        , m_control(control)
    {
    }

    FactorizeFields::Result factor(const QVector<FactorizeReader::Multiplicand>& multiplicands)
    {
        const MPoly product = FactorizeReader::product(multiplicands, m_setup.variables, &m_control);
        bool algebraic = false;
        for (int v : m_setup.variables.numbers(product))
            algebraic = algebraic || m_setup.variables.isAlgebraic(v);
        QVector<FactorizeReader::Multiplicand> parts{{product, 1}};
        if (algebraic && m_setup.field == Field::Complex) {
            parts = multiplicands;
        } else if (algebraic) {
            // Over R, the factors with i are joined; their product is real
            // when they come in conjugate pairs.
            QVector<FactorizeReader::Multiplicand> real;
            QVector<FactorizeReader::Multiplicand> complex;
            for (const FactorizeReader::Multiplicand& part : multiplicands) {
                const bool imaginary = !m_setup.variables.occurring(part.value, Kind::ImaginaryUnit).isEmpty();
                (imaginary ? complex : real).append(part);
            }
            const MPoly joined = FactorizeReader::product(complex, m_setup.variables, &m_control);
            if (m_setup.variables.occurring(joined, Kind::ImaginaryUnit).isEmpty()) {
                parts = real;
                if (!complex.isEmpty())
                    parts.append({joined, 1});
            }
        }
        for (const FactorizeReader::Multiplicand& part : parts) {
            if (symbols(part.value).isEmpty()) {
                m_result.unit = m_result.unit * power(toRadical(part.value), part.power);
            } else if (!hasAlgebraic(part.value)) {
                addRational(part.value, part.power);
            } else {
                addAlgebraic(part.value, part.power);
            }
        }
        merge();
        std::sort(m_result.factors.begin(), m_result.factors.end(), FactorizeFields::factorBefore);
        return m_result;
    }

private:
    Algebra::SplitTarget target() const
    {
        return m_setup.field == Field::Real ? Algebra::SplitTarget::Real : Algebra::SplitTarget::Complex;
    }

    QVector<int> symbols(const MPoly& f) const
    {
        QVector<int> result;
        for (int v = 0; v < m_setup.symbolCount; ++v) {
            if (f.dependsOn(v))
                result.append(v);
        }
        return result;
    }

    QVector<int> transcendentals(const MPoly& f) const
    {
        QVector<int> result = m_setup.variables.occurring(f, Kind::Pi);
        result += m_setup.variables.occurring(f, Kind::E);
        return result;
    }

    bool hasAlgebraic(const MPoly& f) const
    {
        for (int v : m_setup.variables.numbers(f)) {
            if (m_setup.variables.isAlgebraic(v))
                return true;
        }
        return false;
    }

    bool onlyImaginary(const MPoly& f) const
    {
        for (int v : m_setup.variables.numbers(f)) {
            if (m_setup.variables.kinds.at(v) != Kind::ImaginaryUnit)
                return false;
        }
        return true;
    }

    QString name(int v) const { return m_setup.variables.names.value(v); }

    Radical numberPower(int v, int exponent) const { return ::numberPower(m_setup.variables, v, exponent); }

    // A polynomial in the numbers as one number.
    Radical toRadical(const MPoly& f) const { return FactorizeFields::number(f, m_setup.variables); }

    RadicalPoly toRadicalPoly(const MPoly& f) const
    {
        RadicalPoly result;
        for (const auto& [monomial, coefficient] : f.terms()) {
            Algebra::Monomial symbolPart;
            Radical number(coefficient);
            for (int v = 0; v < int(monomial.size()); ++v) {
                const int e = monomial[std::size_t(v)];
                if (!e)
                    continue;
                if (v < m_setup.symbolCount)
                    symbolPart = MPolys::withExponent(symbolPart, v, e);
                else
                    number = number * numberPower(v, e);
            }
            addTerm(result, MPolys::trimmed(symbolPart), number);
        }
        return result;
    }

    RadicalPoly fromSplit(const Algebra::SplitFactor& factor, int v) const
    {
        RadicalPoly result;
        for (std::size_t k = 0; k < factor.coefficients.size(); ++k)
            addTerm(result, MPolys::trimmed(MPolys::withExponent({}, v, int(k))), factor.coefficients[k]);
        return result;
    }

    static Pieces single(RadicalPoly f, bool proven) { return Pieces{Radical(1), {{std::move(f), 1, proven}}}; }
    Pieces proven(const MPoly& f) const { return single(toRadicalPoly(f), true); }
    Pieces unproven(const MPoly& f) const { return single(toRadicalPoly(f), false); }

    void add(const Pieces& pieces, int multiplicity)
    {
        m_result.unit = m_result.unit * power(pieces.scale, multiplicity);
        for (const Piece& piece : pieces.pieces)
            m_result.factors.push_back({piece.polynomial, piece.multiplicity * multiplicity, piece.proven});
    }

    // Factors over Q, with π and e as variables, then splits each factor.
    void addRational(const MPoly& f, int multiplicity)
    {
        Algebra::PolynomialFactorization factorization
            = Algebra::PolynomialFactorizer::factorOverRationals(f, m_control);
        m_result.unit = m_result.unit * power(Radical(factorization.unit), multiplicity);
        for (const Algebra::PolynomialFactor& factor : factorization.factors) {
            const int count = factor.multiplicity * multiplicity;
            if (symbols(factor.factor).isEmpty())
                m_result.unit = m_result.unit * power(toRadical(factor.factor), count);
            else if (!factor.proven)
                m_result.factors.push_back({toRadicalPoly(factor.factor), count, false});
            else
                add(splitRational(factor.factor), count);
        }
    }

    // Splits a polynomial that is irreducible over Q[π, e].
    Pieces splitRational(const MPoly& f)
    {
        const QVector<int> vars = symbols(f);
        const QVector<int> constants = transcendentals(f);
        if (vars.size() == 1 && constants.isEmpty())
            return splitUnivariate(f, vars.first());
        for (int v : vars) {
            if (f.degree(v) == 1)
                return proven(f);
        }
        std::vector<bool> symbolMask(std::size_t(f.variableCount()), false);
        for (int v : vars)
            symbolMask[std::size_t(v)] = true;
        if (vars.size() >= 2 && isHomogeneous(f, symbolMask))
            return dehomogenized(f, vars.last(), [this](const MPoly& g) { return splitRational(g); });
        if (constants.size() == 1) {
            std::vector<bool> mask = symbolMask;
            mask[std::size_t(constants.first())] = true;
            if (isHomogeneous(f, mask))
                return dehomogenized(f, constants.first(), [this](const MPoly& g) { return splitRational(g); });
        }
        if (const auto pieces = splitQuadratic(f, vars))
            return *pieces;
        if (constants.isEmpty() && hasSmoothRationalPoint(f, vars))
            return proven(f);
        return unproven(f);
    }

    static bool isHomogeneous(const MPoly& f, const std::vector<bool>& mask)
    {
        const int degree = f.totalDegree(mask);
        return MPolys::homogeneousPart(f, mask, degree) == f;
    }

    // f(x, w) = w^d g(x/w) with g = f(x, 1): splits g and makes each factor
    // homogeneous again.
    Pieces dehomogenized(const MPoly& f, int w, const std::function<Pieces(const MPoly&)>& split)
    {
        const Pieces inner = split(MPolys::evaluate(f, w, 1));
        Pieces result{inner.scale, {}};
        const bool symbol = w < m_setup.symbolCount;
        for (const Piece& piece : inner.pieces) {
            const int degree = Algebra::RadicalPolys::totalDegree(piece.polynomial);
            RadicalPoly homogeneous;
            for (const auto& [monomial, coefficient] : piece.polynomial) {
                int d = 0;
                for (std::uint16_t e : monomial)
                    d += e;
                if (symbol)
                    addTerm(homogeneous, MPolys::withExponent(monomial, w, degree - d), coefficient);
                else
                    addTerm(homogeneous, monomial, coefficient * numberPower(w, degree - d));
            }
            result.pieces.push_back({homogeneous, piece.multiplicity, piece.proven});
        }
        return result;
    }

    Pieces splitUnivariate(const MPoly& f, int v)
    {
        const IntPoly g = MPolys::toIntPoly(MPolys::integerPrimitive(f), v);
        try {
            const Algebra::Split split = Algebra::PolynomialSplit::splitIrreducible(
                g, target(), [&](int index) { return RootOf::text(g, name(v), index).toStdString(); }, m_control);
            Pieces pieces{Radical(split.scale), {}};
            for (const Algebra::SplitFactor& factor : split.factors)
                pieces.pieces.push_back({fromSplit(factor, v), 1, true});
            return pieces;
        } catch (const Algebra::WorkStopped& stopped) {
            if (stopped.reason == Algebra::StopReason::Cancelled)
                throw;
            return unproven(f);
        }
    }

    // sqrt(q) for a number q in π and e that is not zero.
    Radical squareRoot(const MPoly& q, int sign) const
    {
        const MPoly magnitude = sign < 0 ? -q : q;
        Radical result;
        if (magnitude.isConstant()) {
            result = Algebra::Radicals::realRoot(magnitude.constant(), 2);
        } else if (magnitude.termCount() == 1) {
            const auto& [monomial, coefficient] = *magnitude.terms().begin();
            result = Algebra::Radicals::realRoot(coefficient, 2);
            for (int v = 0; v < int(monomial.size()); ++v) {
                const int e = monomial[std::size_t(v)];
                if (!e)
                    continue;
                result = result * numberPower(v, e / 2);
                if (e % 2) {
                    const long double value = std::sqrt(m_setup.variables.atoms.at(v).value.real());
                    result = result * Radical::named("sqrt(" + name(v).toStdString() + ")", {value, 0});
                }
            }
        } else {
            const long double value = std::sqrt(std::abs(toRadical(magnitude).value().real()));
            const QString text = PolynomialText::polynomial(magnitude, m_setup.variables.names);
            result = Radical::named("sqrt(" + text.toStdString() + ")", {value, 0});
        }
        return sign < 0 ? result * Radical::imaginaryUnit() : result;
    }

    // The sign of a nonzero number in π and e, or 0 when it is too close to
    // zero to tell.
    int numberSign(const MPoly& q) const
    {
        if (q.isConstant())
            return q.constant().sign();
        // Keep the number: a loop over terms() of a temporary would read
        // them after it is gone.
        const Radical number = toRadical(q);
        const long double value = number.value().real();
        long double size = 0;
        for (const auto& term : number.terms())
            size += std::abs(term.value.real() * static_cast<long double>(term.coefficient.toDouble()));
        if (!(std::abs(value) > size * 1e-12L))
            return 0;
        return value > 0 ? 1 : -1;
    }

    // a v^2 + b v + c splits over the field exactly when b^2 - 4ac = q m^2
    // for a number q (q > 0 over R) and a polynomial m. Then
    // 4a f = (2a v + b - s)(2a v + b + s) with s = sqrt(q) m.
    std::optional<Pieces> splitQuadratic(const MPoly& f, const QVector<int>& vars)
    {
        // A variable with a rational leading coefficient gives monic factors.
        QVector<int> order;
        for (int v : vars) {
            if (f.degree(v) == 2)
                order.append(v);
        }
        std::stable_sort(order.begin(), order.end(), [&](int x, int y) {
            return MPolys::leadingCoefficient(f, x).isConstant() && !MPolys::leadingCoefficient(f, y).isConstant();
        });
        for (int v : order) {
            const std::vector<MPoly> c = MPolys::coefficients(f, v);
            const MPoly discriminant = c[1] * c[1] - (c[0] * c[2]).scaled(4);
            const Algebra::PolynomialFactorization factorization
                = Algebra::PolynomialFactorizer::factorOverRationals(discriminant, m_control);
            if (!factorization.isComplete())
                return unproven(f);
            MPoly q(factorization.unit);
            MPoly m(1);
            for (const Algebra::PolynomialFactor& factor : factorization.factors) {
                if (symbols(factor.factor).isEmpty()) {
                    q = q * MPolys::power(factor.factor, unsigned(factor.multiplicity));
                } else if (factor.multiplicity % 2) {
                    // Not a square: irreducible over C, so also over R.
                    return proven(f);
                } else {
                    m = m * MPolys::power(factor.factor, unsigned(factor.multiplicity / 2));
                }
            }
            const int sign = numberSign(q);
            if (sign == 0)
                return unproven(f);
            if (m_setup.field == Field::Real && sign < 0)
                return proven(f);
            const Radical root = squareRoot(q, sign);
            if (c[2].isConstant()) {
                const BigRational a = c[2].constant();
                const BigRational half = (a * BigRational(2)).inverse();
                const RadicalPoly s = scaled(toRadicalPoly(m), root.scaled(half));
                const RadicalPoly base = sum(variable(v), scaled(toRadicalPoly(c[1]), Radical(half)));
                return Pieces{Radical(a), {{sum(base, scaled(s, Radical(-1))), 1, true}, {sum(base, s), 1, true}}};
            }
            // Divides 2a v + b -+ s by g = gcd(a, b, m); this works when
            // a = r g^2 for a rational r, and then f = (1/4r) F- F+.
            MPoly g = MPolys::gcd(c[2], MPolys::gcd(c[1], m, m_control), m_control);
            MPoly a;
            MPoly b;
            MPoly n;
            MPoly rest;
            if (!MPolys::divideExact(c[2], g, &a, m_control) || !MPolys::divideExact(c[1], g, &b, m_control)
                || !MPolys::divideExact(m, g, &n, m_control) || !MPolys::divideExact(a, g, &rest, m_control)
                || !rest.isConstant())
                return unproven(f);
            const RadicalPoly base = sum(scaled(toRadicalPoly(a * MPoly::variable(v)), Radical(2)), toRadicalPoly(b));
            const RadicalPoly s = scaled(toRadicalPoly(n), root);
            const Radical scale((rest.constant() * BigRational(4)).inverse());
            return Pieces{scale, {{sum(base, scaled(s, Radical(-1))), 1, true}, {sum(base, s), 1, true}}};
        }
        return std::nullopt;
    }

    // A rational point where f is smooth lies on exactly one component over
    // C, which is then defined over Q; so f, irreducible over Q, is
    // irreducible over C.
    bool hasSmoothRationalPoint(const MPoly& f, const QVector<int>& vars)
    {
        int x = vars.first();
        for (int v : vars) {
            if (f.degree(v) > f.degree(x))
                x = v;
        }
        const int degree = f.degree(x);
        if (degree > 40)
            return false;
        QVector<int> others;
        for (int v : vars) {
            if (v != x)
                others.append(v);
        }
        static const int values[] = {0, 1, -1, 2, -2, 3, -3};
        for (int attempt = 0; attempt < 64; ++attempt) {
            m_control.check();
            MPoly g = f;
            int code = attempt;
            for (int v : others) {
                g = MPolys::evaluate(g, v, values[code % 7]);
                code /= 7;
            }
            if (code > 0 && attempt > 0)
                break;
            if (g.degree(x) != degree || !symbols(g).contains(x) || symbols(g).size() != 1)
                continue;
            const IntPoly h = MPolys::toIntPoly(MPolys::integerPrimitive(g), x);
            if (IntPolys::degree(IntPolys::gcd(h, IntPolys::derivative(h), m_control)) > 0)
                continue;
            bool complete = true;
            for (const IntPoly& factor : IntPolys::factorSquareFree(h, m_control, &complete)) {
                if (IntPolys::degree(factor) == 1)
                    return true;
            }
        }
        return false;
    }

    // 1/x for a rational x or a single term with radicals and i.
    static std::optional<Radical> inverse(const Radical& x)
    {
        if (x.isRational()) {
            if (x.rational().isZero())
                return std::nullopt;
            return Radical(x.rational().inverse());
        }
        if (!x.rational().isZero() || x.terms().size() != 1 || !x.terms().front().monomial.named.empty())
            return std::nullopt;
        const Radical::Term& term = x.terms().front();
        Radical result(term.coefficient.inverse());
        for (const auto& [base, exponent] : term.monomial.radicals)
            result = result * Radical::radical(base, -exponent);
        if (term.monomial.imaginary)
            result = result * -Radical::imaginaryUnit();
        return result;
    }

    // Takes out powers of the symbols and the leading coefficient; a factor
    // that is then rational is factored as such.
    void addAlgebraic(const MPoly& value, int multiplicity)
    {
        Algebra::Monomial common;
        bool first = true;
        for (const auto& term : value.terms()) {
            Algebra::Monomial symbolPart(term.first.begin(),
                                         term.first.begin() + std::min<std::ptrdiff_t>(term.first.size(), m_setup.symbolCount));
            symbolPart.resize(std::size_t(m_setup.symbolCount));
            if (first)
                common = symbolPart;
            for (std::size_t v = 0; v < common.size(); ++v)
                common[v] = std::min(common[v], symbolPart[v]);
            first = false;
        }
        MPoly f = value;
        for (int v = 0; v < int(common.size()); ++v) {
            if (!common[std::size_t(v)])
                continue;
            m_result.factors.push_back({variable(v), common[std::size_t(v)] * multiplicity, true});
            MPoly reduced;
            for (const auto& [monomial, coefficient] : f.terms())
                reduced.addTerm(MPolys::trimmed(MPolys::withExponent(
                                    monomial, v, MPolys::exponent(monomial, v) - common[std::size_t(v)])),
                                coefficient);
            f = reduced;
        }
        if (symbols(f).isEmpty()) {
            m_result.unit = m_result.unit * power(toRadical(f), multiplicity);
            return;
        }
        const RadicalPoly r = toRadicalPoly(f);
        const Radical lead = r.begin()->second;
        if (const auto inverted = inverse(lead)) {
            const RadicalPoly monic = scaled(r, *inverted);
            if (Algebra::RadicalPolys::isRational(monic)) {
                MPoly rational;
                for (const auto& [monomial, coefficient] : monic)
                    rational.addTerm(monomial, coefficient.rational());
                m_result.unit = m_result.unit * power(lead, multiplicity);
                addRational(rational, multiplicity);
                return;
            }
        }
        add(splitAlgebraic(f), multiplicity);
    }

    // A factor with i, radicals or rootof() in its coefficients.
    Pieces splitAlgebraic(const MPoly& f)
    {
        const QVector<int> vars = symbols(f);
        if (m_setup.field == Field::Complex && onlyImaginary(f) && vars.size() == 1)
            return splitGaussian(f, vars.first());
        std::vector<bool> mask(std::size_t(f.variableCount()), false);
        for (int v : vars)
            mask[std::size_t(v)] = true;
        if (vars.size() >= 2 && isHomogeneous(f, mask))
            return dehomogenized(f, vars.last(), [this](const MPoly& g) { return splitAlgebraic(g); });
        if (vars.size() == 1)
            return splitAlgebraicUnivariate(toRadicalPoly(f), vars.first());
        for (int v : vars) {
            if (f.degree(v) == 1 && symbols(MPolys::leadingCoefficient(f, v)).isEmpty())
                return proven(f);
        }
        return unproven(f);
    }

    // sqrt(d) for a nonzero number d, or nothing when its sign is unclear.
    std::optional<Radical> squareRoot(const Radical& d) const
    {
        const Radical re = d.realPart();
        const Radical im = d.imaginaryPart();
        const auto tiny = [](const Radical& x) {
            long double size = 0;
            for (const auto& term : x.terms())
                size += std::abs(term.value) * std::abs(static_cast<long double>(term.coefficient.toDouble()));
            size += std::abs(static_cast<long double>(x.rational().toDouble()));
            return !(std::abs(x.value()) > size * 1e-12L);
        };
        if (im.isZero()) {
            if (tiny(re))
                return std::nullopt;
            if (re.value().real() > 0)
                return Algebra::Radicals::squareRoot(re);
            if (m_setup.field == Field::Real)
                return std::nullopt;
            return Algebra::Radicals::squareRoot(-re) * Radical::imaginaryUnit();
        }
        if (m_setup.field == Field::Real || tiny(im))
            return std::nullopt;
        // sqrt((|d|+a)/2) + i sgn(b) sqrt((|d|-a)/2).
        const Radical modulus = Algebra::Radicals::squareRoot(re * re + im * im);
        const Radical half(BigRational(1, 2));
        const Radical x = Algebra::Radicals::squareRoot((modulus + re) * half);
        const Radical y = Algebra::Radicals::squareRoot((modulus - re) * half);
        return x + y.scaled(im.value().real() < 0 ? -1 : 1) * Radical::imaginaryUnit();
    }

    Pieces splitAlgebraicUnivariate(const RadicalPoly& f, int v)
    {
        const int n = degreeIn(f, v);
        const Radical lead = f.begin()->second;
        if (n == 1)
            return single(f, true);
        const auto inverted = inverse(lead);
        if (n != 2 || !inverted)
            return single(f, false);
        const auto coefficient = [&](int k) {
            const auto it = f.find(MPolys::trimmed(MPolys::withExponent({}, v, k)));
            return it == f.end() ? Radical() : it->second * *inverted;
        };
        // v^2 + b v + c = (v + b/2)^2 - d/4 with d = b^2 - 4c.
        const Radical b = coefficient(1);
        const Radical c = coefficient(0);
        const Radical d = b * b - c.scaled(4);
        const RadicalPoly base = sum(variable(v), scaled(RadicalPoly{{{}, Radical(1)}}, b.scaled(BigRational(1, 2))));
        if (d.isZero())
            return Pieces{lead, {{base, 2, true}}};
        const auto root = squareRoot(d);
        if (!root) {
            // Over R a negative d means no real roots.
            const bool negative = m_setup.field == Field::Real && d.isReal()
                && d.value().real() < 0 && std::abs(d.value().real()) > 1e-12L;
            return single(f, negative);
        }
        const RadicalPoly half = scaled(RadicalPoly{{{}, Radical(1)}}, root->scaled(BigRational(1, 2)));
        return Pieces{lead, {{sum(base, scaled(half, Radical(-1))), 1, true}, {sum(base, half), 1, true}}};
    }

    // Over C with coefficients in Q(i): factors over Q(i), then splits.
    Pieces splitGaussian(const MPoly& f, int v)
    {
        const int unit = m_setup.variables.occurring(f, Kind::ImaginaryUnit).value(0, -1);
        Algebra::GaussianPoly g;
        for (const MPoly& coefficient : MPolys::coefficients(f, v)) {
            Algebra::GaussianRational value;
            for (const auto& [monomial, c] : coefficient.terms()) {
                if (unit >= 0 && MPolys::exponent(monomial, unit))
                    value.im += c;
                else
                    value.re += c;
            }
            g.push_back(value);
        }
        const Algebra::GaussianRational lead = g.back();
        Pieces pieces{Radical(lead.re) + Radical(lead.im) * Radical::imaginaryUnit(), {}};
        const auto rootText = [&](const IntPoly& h, int index) { return RootOf::text(h, name(v), index).toStdString(); };
        for (const auto& [part, multiplicity] : GaussianPolys::squareFree(GaussianPolys::monic(g), m_control)) {
            bool complete = true;
            const std::vector<Algebra::GaussianPoly> factors = GaussianPolys::factorSquareFree(part, m_control, &complete);
            for (std::size_t k = 0; k < factors.size(); ++k) {
                if (!complete && k + 1 == factors.size()) {
                    RadicalPoly unsplit;
                    for (std::size_t e = 0; e < factors[k].size(); ++e) {
                        addTerm(unsplit, MPolys::trimmed(MPolys::withExponent({}, v, int(e))),
                                Radical(factors[k][e].re) + Radical(factors[k][e].im) * Radical::imaginaryUnit());
                    }
                    pieces.pieces.push_back({unsplit, multiplicity, false});
                    continue;
                }
                try {
                    const Algebra::Split split = GaussianPolys::splitIrreducible(factors[k], rootText, m_control);
                    for (const Algebra::SplitFactor& factor : split.factors)
                        pieces.pieces.push_back({fromSplit(factor, v), multiplicity, true});
                } catch (const Algebra::WorkStopped& stopped) {
                    if (stopped.reason == Algebra::StopReason::Cancelled)
                        throw;
                    RadicalPoly unsplit;
                    for (std::size_t e = 0; e < factors[k].size(); ++e) {
                        addTerm(unsplit, MPolys::trimmed(MPolys::withExponent({}, v, int(e))),
                                Radical(factors[k][e].re) + Radical(factors[k][e].im) * Radical::imaginaryUnit());
                    }
                    pieces.pieces.push_back({unsplit, multiplicity, false});
                }
            }
        }
        return pieces;
    }

    // b = r a for a rational r.
    static std::optional<BigRational> ratio(const RadicalPoly& a, const RadicalPoly& b)
    {
        if (a.size() != b.size() || a.empty())
            return std::nullopt;
        const Radical& x = a.begin()->second;
        const Radical& y = b.begin()->second;
        std::optional<BigRational> r;
        if (x.isRational() && y.isRational())
            r = y.rational() / x.rational();
        else if (x.terms().size() == 1 && y.terms().size() == 1 && x.rational().isZero() && y.rational().isZero()
                 && x.terms().front().monomial == y.terms().front().monomial)
            r = y.terms().front().coefficient / x.terms().front().coefficient;
        else if (x == y)
            r = BigRational(1);
        if (!r)
            return std::nullopt;
        for (auto ia = a.begin(), ib = b.begin(); ia != a.end(); ++ia, ++ib) {
            if (ia->first != ib->first || ia->second.scaled(*r) != ib->second)
                return std::nullopt;
        }
        return r;
    }

    // Joins factors that differ by a rational factor.
    void merge()
    {
        std::vector<FactorizeFields::Factor>& factors = m_result.factors;
        for (std::size_t i = 0; i < factors.size(); ++i) {
            for (std::size_t j = i + 1; j < factors.size();) {
                const auto r = ratio(factors[i].polynomial, factors[j].polynomial);
                if (!r) {
                    ++j;
                    continue;
                }
                m_result.unit = m_result.unit * power(Radical(*r), factors[j].multiplicity);
                factors[i].multiplicity += factors[j].multiplicity;
                factors[i].proven = factors[i].proven && factors[j].proven;
                factors.erase(factors.begin() + std::ptrdiff_t(j));
            }
        }
        // A factor with a rational leading coefficient other than its
        // integer form is made monic.
        for (FactorizeFields::Factor& factor : factors) {
            const Radical& lead = factor.polynomial.begin()->second;
            if (lead.isRational() && !lead.rational().isOne() && !Algebra::RadicalPolys::isRational(factor.polynomial)) {
                m_result.unit = m_result.unit * power(lead, factor.multiplicity);
                factor.polynomial = scaled(factor.polynomial, Radical(lead.rational().inverse()));
            }
        }
    }

    const FactorizeFields::Setup& m_setup;
    Algebra::WorkControl& m_control;
    FactorizeFields::Result m_result;
};

int compareValues(const std::complex<long double>& a, const std::complex<long double>& b)
{
    const long double scale = 1e-15L * (1 + std::abs(a) + std::abs(b));
    if (std::abs(a.real() - b.real()) > scale)
        return a.real() < b.real() ? -1 : 1;
    if (std::abs(a.imag() - b.imag()) > scale)
        return a.imag() < b.imag() ? -1 : 1;
    return 0;
}

bool isRealPolynomial(const RadicalPoly& f)
{
    return std::all_of(f.begin(), f.end(), [](const auto& term) { return term.second.isReal(); });
}

} // namespace

Algebra::RadicalExpression FactorizeFields::number(const MPoly& value, const FactorizeReader::Variables& variables)
{
    Radical result;
    for (const auto& [monomial, coefficient] : value.terms()) {
        Radical term(coefficient);
        for (int v = 0; v < int(monomial.size()); ++v) {
            if (monomial[std::size_t(v)])
                term = term * numberPower(variables, v, monomial[std::size_t(v)]);
        }
        result += term;
    }
    return result;
}

FactorizeFields::Result FactorizeFields::factor(const QVector<FactorizeReader::Multiplicand>& multiplicands,
                                                const Setup& setup, Algebra::WorkControl& control)
{
    return Splitter(setup, control).factor(multiplicands);
}

bool FactorizeFields::factorBefore(const Factor& a, const Factor& b)
{
    const int da = Algebra::RadicalPolys::totalDegree(a.polynomial);
    const int db = Algebra::RadicalPolys::totalDegree(b.polynomial);
    if (da != db)
        return da < db;
    // Factors with real coefficients first.
    const bool ra = isRealPolynomial(a.polynomial);
    const bool rb = isRealPolynomial(b.polynomial);
    if (ra != rb)
        return ra;
    auto ia = a.polynomial.begin();
    auto ib = b.polynomial.begin();
    for (; ia != a.polynomial.end() && ib != b.polynomial.end(); ++ia, ++ib) {
        if (ia->first != ib->first)
            return ia->first > ib->first;
        if (ia->second == ib->second)
            continue;
        const int c = compareValues(ia->second.value(), ib->second.value());
        if (c != 0)
            return c < 0;
        return ia->second.text() < ib->second.text();
    }
    return ia == a.polynomial.end() && ib != b.polynomial.end();
}
