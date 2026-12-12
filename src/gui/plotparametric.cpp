// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotparametric.h"

#include "core/anglemode.h"
#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/unicodechars.h"
#include "gui/plotequation.h"
#include "gui/plotpolar.h"
#include "gui/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QTextDocumentFragment>
#include <QHash>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace {

using Error = PlotParametric::Error;

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
// A bound is a short calculation. One that takes longer is not worth the
// wait while typing.
constexpr int boundTimeLimitMs = 200;

const QString& xName()
{
    static const QString name = QStringLiteral("x");
    return name;
}

const QString& yName()
{
    static const QString name = QStringLiteral("y");
    return name;
}

// A name as the evaluator reads it, without the @ of an explicit variable.
QString nameOf(const Token& token)
{
    const QString text = token.text();
    return token.isExplicitVariable() && text.startsWith(MathDsl::VariablePrefix) ? text.mid(1) : text;
}

// Whether a token is a name, also written with @ or where a unit of the same
// name could be meant, as t for tonne.
bool isNameToken(const Token& token)
{
    return token.isIdentifier() || token.isExplicitVariable() || token.isBareUnitIdentifier();
}

bool isParameter(const QString& expression, const PlotParametric& curve, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(expression);
    return tokens.size() == 1 && isNameToken(tokens.first()) && curve.isParameterName(nameOf(tokens.first()));
}

// Where the character of a token of one character lies. A token starts with
// the spaces before it.
qsizetype characterOf(const Token& token)
{
    return qsizetype(token.pos()) + token.size() - 1;
}

// The value of t with more digits than the working precision, so that the
// expressions see the very value that the sampler and the polar conversion
// use. The shortest digits that only round to t can lie farther from a pole
// than t by a large share, as 1.5707963267948968 does for the double next to
// π/2, where they gave tan(θ) an eighth off and moved points of r = tan(θ)
// sideways, far past the view.
HNumber plotParameter(double t)
{
    static_assert(PlotSampler::workingPrecision < 36);
    char digits[64];
    char* const end = std::to_chars(digits, digits + sizeof digits - 1, t, std::chars_format::general, 36).ptr;
    *end = '\0';
    return HNumber(digits);
}

// Writes each name of the parameter as @ and its main name, the explicit
// variable, so that 2t is twice the parameter, never two tonnes, and needs no
// choice between the two, and theta is θ, so that one variable holds the
// angle of a polar curve.
QString withExplicitParameter(const QString& expression, const PlotParametric& curve, const Evaluator& evaluator)
{
    const QString& main = curve.parameter();
    QString result = expression;
    const Tokens tokens = evaluator.scan(expression);
    for (qsizetype k = tokens.size() - 1; k >= 0; --k) {
        const Token& token = tokens.at(k);
        if (!isNameToken(token) || token.isUnitVariableFactor())
            continue;
        const QString name = nameOf(token);
        if (!curve.isParameterName(name) || (token.isExplicitVariable() && name == main))
            continue;
        const qsizetype at = qsizetype(token.pos()) + token.size() - name.size();
        if (at < 0 || QStringView(result).sliced(at, name.size()) != name)
            continue;
        result.replace(at, name.size(), main);
        if (!token.isExplicitVariable())
            result.insert(at, MathDsl::VariablePrefix);
    }
    return result;
}

PlotParametric failed(Error error)
{
    PlotParametric curve;
    curve.error = error;
    return curve;
}

// Only comparisons reachable through conjunctions can bound the whole
// search. Leave the comparisons in the predicate, including any extra bounds.
void inferDomain(const PlotEquation& condition, const Evaluator& evaluator, PlotParametric& curve)
{
    QVector<bool> unconditional(condition.comparisons.size(), false);
    QVector<int> pending{int(condition.logic.nodes.size() - 1)};
    while (!pending.isEmpty()) {
        const auto& node = condition.logic.nodes.at(pending.takeLast());
        if (node.op == PlotLogic::Op::And) {
            pending.append(node.first);
            pending.append(node.second);
        } else if (node.op == PlotLogic::Op::Comparison) {
            unconditional[node.first] = true;
        }
    }
    struct Bound { QString text; bool included = true; int parameter = -1; };
    Bound lower;
    Bound upper;
    QHash<int, Bound> lowers;
    QHash<int, Bound> uppers;
    for (qsizetype k = 0; k < condition.comparisons.size(); ++k) {
        const auto& comparison = condition.comparisons.at(k);
        if (!unconditional.at(k) || comparison.relation == PlotEquation::Relation::Equal)
            continue;
        const bool reversed = PlotEquation::reversed(comparison.relation);
        const int left = reversed ? comparison.right : comparison.left;
        const int right = reversed ? comparison.left : comparison.right;
        const auto bound = [&](int sideIndex, int parameter) -> Bound {
            const QString& side = condition.operands.at(sideIndex);
            if (!isParameter(condition.operands.at(parameter), curve, evaluator)
                || PlotParametric::usesName(side, curve.parameter(), evaluator)
                || Evaluator::expressionUsesRandomFunction(side, &evaluator)) {
                return {};
            }
            const Tokens tokens = evaluator.scan(side);
            if (std::any_of(tokens.cbegin(), tokens.cend(), [&](const Token& token) {
                    return isNameToken(token) && evaluator.hasUserFunction(nameOf(token));
                })) {
                return {};
            }
            return {side, !PlotEquation::strict(comparison.relation), parameter};
        };
        const Bound low = bound(left, right);
        const Bound high = bound(right, left);
        if (low.parameter >= 0) {
            lowers.insert(low.parameter, low);
            if (lower.parameter < 0)
                lower = low;
            if (const auto other = uppers.constFind(low.parameter); other != uppers.constEnd()) {
                lower = low;
                upper = *other;
                break;
            }
        }
        if (high.parameter >= 0) {
            uppers.insert(high.parameter, high);
            if (upper.parameter < 0)
                upper = high;
            if (const auto other = lowers.constFind(high.parameter); other != lowers.constEnd()) {
                lower = *other;
                upper = high;
                break;
            }
        }
    }
    if (!lower.text.isEmpty() && !upper.text.isEmpty()) {
        curve.explicitDomain = true;
        curve.lower = lower.text;
        curve.upper = upper.text;
        curve.lowerIncluded = lower.included;
        curve.upperIncluded = upper.included;
    }
}

}

const QString& PlotParametric::parameterName()
{
    static const QString name = QStringLiteral("t");
    return name;
}

const QString& PlotParametric::parameter() const
{
    return form == Form::Polar ? PlotPolar::parameterName() : parameterName();
}

bool PlotParametric::isParameterName(const QString& name) const
{
    return form == Form::Polar ? PlotPolar::isParameterName(name) : name == parameterName();
}

QStringList PlotParametric::expressions() const
{
    return form == Form::Polar ? QStringList{radius} : QStringList{x, y};
}

bool PlotParametric::usesName(const QString& expression, const QString& name, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(expression);
    return std::any_of(tokens.cbegin(), tokens.cend(),
                       [&](const Token& token) { return isNameToken(token) && nameOf(token) == name; });
}

QString PlotParametric::bindParameter(const QString& expression, const Evaluator& evaluator) const
{
    return withExplicitParameter(expression, *this, evaluator);
}

HNumber PlotParametric::number(double parameter)
{
    return plotParameter(parameter);
}

// PlotEquation finds the relations of the interval, as for an inequality
// chain.
void PlotParametric::parseDomain(const QString& text, const Evaluator& evaluator, PlotParametric& curve)
{
    using Relation = PlotEquation::Relation;
    const PlotEquation chain = PlotEquation::parse(text, evaluator);
    // The usual curve checks below diagnose a coordinate in an interval
    // bound. Only the syntax of the comparisons matters here.
    const bool syntaxError = chain.error != PlotEquation::Error::None
        && chain.error != PlotEquation::Error::MixedCoordinates;
    if (!chain.implicit() || syntaxError || chain.hasLogic()
        || chain.relations.size() != 2 || chain.operands.size() != 3
        || chain.relations.contains(Relation::Equal) || !isParameter(chain.operands.at(1), curve, evaluator)) {
        curve.error = Error::DomainFormat;
        return;
    }
    const Relation first = chain.relations.at(0);
    const Relation second = chain.relations.at(1);
    if (PlotEquation::reversed(first) != PlotEquation::reversed(second)) {
        curve.error = Error::DomainDirection;
        return;
    }
    // In b >= t > a, a is the lower bound and the sign next to it decides
    // whether the interval includes it.
    const bool reversed = PlotEquation::reversed(first);
    curve.lower = chain.operands.at(reversed ? 2 : 0);
    curve.upper = chain.operands.at(reversed ? 0 : 2);
    curve.lowerIncluded = !PlotEquation::strict(reversed ? second : first);
    curve.upperIncluded = !PlotEquation::strict(reversed ? first : second);
    const QStringList parameterNames = curve.form == Form::Polar
        ? QStringList{PlotPolar::parameterName(), PlotPolar::asciiParameterName()}
        : QStringList{parameterName()};
    for (const QString* bound : {&curve.lower, &curve.upper}) {
        for (const QString& name : parameterNames) {
            if (usesName(*bound, name, evaluator)) {
                curve.error = Error::BoundUsesParameter;
                return;
            }
        }
    }
    for (const QString* bound : {&curve.lower, &curve.upper}) {
        if (usesName(*bound, xName(), evaluator) || usesName(*bound, yName(), evaluator)) {
            curve.error = Error::UsesCoordinateName;
            return;
        }
    }
}

std::optional<PlotParametric> PlotParametric::parse(const QString& source, const Evaluator& evaluator)
{
    // Only an expression that starts with ( can be a curve, so other text
    // costs no scan.
    const qsizetype start = std::find_if(source.cbegin(), source.cend(), [](QChar ch) { return !ch.isSpace(); })
        - source.cbegin();
    if (start >= source.size() || source.at(start) != MathDsl::GroupStart)
        return std::nullopt;

    // The scanner reads the pair, its separators and the parentheses inside
    // it. It stops at a relation, which only the interval after the pair can
    // have, so the end of the pair is always among the tokens.
    const Tokens tokens = evaluator.scan(source);
    if (tokens.isEmpty() || tokens.first().type() != Token::stxOpenPar
        || characterOf(tokens.first()) != start) {
        return std::nullopt;
    }
    int depth = 0;
    qsizetype close = -1;
    QVector<qsizetype> separators;
    for (qsizetype k = 0; k < tokens.size() && close < 0; ++k) {
        const Token& token = tokens.at(k);
        if (token.type() == Token::stxOpenPar) {
            ++depth;
        } else if (token.type() == Token::stxClosePar) {
            if (--depth == 0)
                close = k;
        } else if (token.type() == Token::stxSep && depth == 1) {
            separators.append(k);
        }
    }
    if (close < 0) {
        // A group without its ) is a curve only if it already has a ;.
        if (separators.isEmpty())
            return std::nullopt;
        // The scanner stops at a relation, which no coordinate can have.
        if (!tokens.valid()) {
            const Token& last = tokens.constLast();
            qsizetype at = qsizetype(last.pos()) + last.size();
            while (at < source.size() && source.at(at).isSpace())
                ++at;
            const QChar next = at < source.size() ? source.at(at) : QChar();
            if (next == MathDsl::LessThanOp || next == MathDsl::GreaterThanOp || next == MathDsl::LessOrEqualOp
                || next == MathDsl::GreaterOrEqualOp) {
                return failed(Error::RelationInPair);
            }
        }
        return failed(Error::UnclosedPair);
    }

    const qsizetype closeAt = characterOf(tokens.at(close));
    if (tokens.at(close).text() != QString(MathDsl::GroupEnd))
        return separators.isEmpty() ? std::nullopt : std::optional<PlotParametric>(failed(Error::UnclosedPair));
    const QString rest = source.mid(closeAt + 1).trimmed();
    const bool domainFollows = rest.startsWith(MathDsl::FunArgSep);
    // A group without a ; directly inside or after it, as in (x + 1) * 2 or
    // (t), is no curve.
    if (separators.isEmpty() && !domainFollows)
        return std::nullopt;
    if (separators.size() != 1)
        return failed(Error::CoordinateCount);

    PlotParametric curve;
    const qsizetype separatorAt = characterOf(tokens.at(separators.first()));
    curve.x = source.mid(start + 1, separatorAt - start - 1).trimmed();
    curve.y = source.mid(separatorAt + 1, closeAt - separatorAt - 1).trimmed();
    if (curve.x.isEmpty() || curve.y.isEmpty())
        return failed(Error::MissingCoordinate);
    // PlotEquation finds relations in the coordinates as in any expression.
    for (const QString* coordinate : {&curve.x, &curve.y}) {
        const PlotEquation part = PlotEquation::parse(*coordinate, evaluator);
        if (part.implicit() && !part.relations.isEmpty())
            return failed(Error::RelationInPair);
    }
    if (!rest.isEmpty()) {
        if (!domainFollows)
            return failed(Error::TrailingText);
        const QString domain = rest.mid(1).trimmed();
        if (domain.isEmpty())
            return failed(Error::MissingDomain);
        PlotParametric interval;
        parseDomain(domain, evaluator, interval);
        if (interval.error == Error::None || interval.error == Error::UsesCoordinateName) {
            curve.explicitDomain = true;
            curve.lower = interval.lower;
            curve.upper = interval.upper;
            curve.lowerIncluded = interval.lowerIncluded;
            curve.upperIncluded = interval.upperIncluded;
            curve.error = interval.error;
        } else {
            auto condition = PlotEquation::parameterCondition(domain);
            if (condition.error != PlotEquation::Error::None || condition.logic.isEmpty())
                return failed(Error::DomainFormat);
            inferDomain(condition, evaluator, curve);
            curve.restriction = std::make_shared<const PlotEquation>(std::move(condition));
        }
    }
    // In a curve, x and y are the coordinates that the pair gives.
    for (const QString* coordinate : {&curve.x, &curve.y}) {
        if (usesName(*coordinate, xName(), evaluator) || usesName(*coordinate, yName(), evaluator)) {
            curve.error = Error::UsesCoordinateName;
            return curve;
        }
    }
    return curve;
}

double PlotParametric::Domain::first() const
{
    return lowerIncluded ? lower : std::nextafter(lower, std::numeric_limits<double>::infinity());
}

double PlotParametric::Domain::last() const
{
    return upperIncluded ? upper : std::nextafter(upper, -std::numeric_limits<double>::infinity());
}

PlotParametric::Domain PlotParametric::fullTurn(char angleUnit)
{
    switch (angleUnit) {
    case AngleMode::Degree:
        return {0, 360};
    case AngleMode::Gradian:
        return {0, 400};
    case AngleMode::Turn:
    case AngleMode::Revolution:
        return {0, 1};
    default:
        return {0, 2 * std::acos(-1.0)};
    }
}

QString PlotParametric::fullTurnText(char angleUnit, const QString& parameter)
{
    QString upper;
    switch (angleUnit) {
    case AngleMode::Degree:
        upper = QStringLiteral("360");
        break;
    case AngleMode::Gradian:
        upper = QStringLiteral("400");
        break;
    case AngleMode::Turn:
    case AngleMode::Revolution:
        upper = QStringLiteral("1");
        break;
    default:
        upper = QStringLiteral("2") + UnicodeChars::Pi;
        break;
    }
    const QString lessOrEqual = QStringLiteral(" ") + MathDsl::LessOrEqualOp + QStringLiteral(" ");
    return QStringLiteral("0") + lessOrEqual + parameter + lessOrEqual + upper;
}

PlotParametric::DomainResult PlotParametric::domain(Evaluator& evaluator, char angleUnit,
                                                    std::array<HNumber, 2>* bounds, QDeadlineTimer deadline) const
{
    DomainResult result;
    if (!explicitDomain) {
        result.domain = fullTurn(angleUnit);
        if (bounds)
            *bounds = {HNumber(0), angleUnit == AngleMode::Radian ? HMath::pi() * HNumber(2)
                                                                 : HNumber(int(result.domain.upper))};
        return result;
    }
    double values[2];
    const QString* expressions[] = {&lower, &upper};
    for (int k = 0; k < 2; ++k) {
        evaluator.setExpression(evaluator.autoFix(*expressions[k], Evaluator::ImplicitFunctionArgument::Disabled));
        evaluator.setTimeLimit(qMin(deadline, QDeadlineTimer(boundTimeLimitMs)));
        const Quantity value = [&evaluator, bounds]() {
            if (bounds)
                return evaluator.evalNoAssign();
            const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
            return evaluator.evalNoAssign();
        }();
        const QString error = evaluator.error();
        if (evaluator.stoppedForTimeLimit() || !error.isEmpty()) {
            result.error = DomainError::Calculation;
            result.message = QTextDocumentFragment::fromHtml(error).toPlainText();
            return result;
        }
        values[k] = PlotSampler::valueOf(value);
        if (bounds && std::isfinite(values[k]))
            (*bounds)[k] = value.numericValue().real;
        if (!std::isfinite(values[k])) {
            result.error = DomainError::NotFinite;
            return result;
        }
    }
    result.domain = {values[0], values[1], lowerIncluded, upperIncluded};
    if (values[0] > values[1])
        result.error = DomainError::Reversed;
    else if (!(result.domain.first() <= result.domain.last()))
        result.error = DomainError::Empty;
    return result;
}

PlotParametricCurve::PlotParametricCurve(const QStringList& allowedFunctions)
    : m_allowedFunctions(allowedFunctions)
{ }

PlotParametricCurve::~PlotParametricCurve() = default;

void PlotParametricCurve::setUp(const PlotParametric& curve, const Evaluator& evaluator, char angleUnit)
{
    m_form = curve.form;
    m_angleUnit = angleUnit;
    const QStringList expressions = curve.expressions();
    for (qsizetype k = 0; k < expressions.size(); ++k) {
        if (!m_evaluators[k])
            m_evaluators[k] = std::make_unique<Evaluator>(m_allowedFunctions);
        Evaluator& expression = *m_evaluators[k];
        expression.copySymbolContextFrom(evaluator);
        expression.setVariable(curve.parameter(), Quantity(0), Variable::BuiltIn);
        expression.setExpression(expression.autoFix(curve.bindParameter(expressions.at(k), expression),
                                                    Evaluator::ImplicitFunctionArgument::Disabled));
    }
}

namespace {

// Whether a value is a real number without a unit above zero, too small
// for a double.
bool belowDoubleRange(const Quantity& value, double number)
{
    return number == 0 && !std::signbit(number) && !value.isCollection() && value.isDimensionless() && value.isReal()
        && value.numericValue().real.isPositive();
}

bool invalidValue(const Evaluator& evaluator, const QString& error, const Quantity& value)
{
    return PlotEquation::invalidEvaluation(evaluator, error) || value.isCollection()
        || (error.isEmpty() && !value.isNan() && !value.isDimensionless());
}

}

std::optional<PlotParametricCurve::Sample> PlotParametricCurve::evaluate(double t, QDeadlineTimer deadline,
                                                                      Numbers* numbers)
{
    const Quantity parameter(PlotParametric::number(t));
    return m_form == PlotParametric::Form::Polar ? evaluatePolar(parameter, t, deadline, numbers)
                                                 : evaluatePair(parameter, deadline, numbers);
}

std::optional<PlotParametricCurve::Sample> PlotParametricCurve::evaluate(const HNumber& t, QDeadlineTimer deadline,
                                                                       Numbers& numbers)
{
    const Quantity parameter(t);
    return m_form == PlotParametric::Form::Polar ? evaluatePolar(parameter, {}, deadline, &numbers)
                                                 : evaluatePair(parameter, deadline, &numbers);
}

std::optional<PlotParametricCurve::Sample> PlotParametricCurve::evaluatePair(const Quantity& parameter,
                                                                          QDeadlineTimer deadline, Numbers* numbers)
{
    Sample sample{undefined, undefined};
    double* values[] = {&sample.x, &sample.y};
    bool* belowRange[] = {&sample.xBelowDoubleRange, &sample.yBelowDoubleRange};
    for (size_t k = 0; k < m_evaluators.size(); ++k) {
        Evaluator& evaluator = *m_evaluators[k];
        evaluator.setVariable(PlotParametric::parameterName(), parameter, Variable::BuiltIn);
        evaluator.setTimeLimit(deadline);
        const Quantity value = evaluator.evalNoAssign();
        if (evaluator.stoppedForTimeLimit())
            return std::nullopt;
        const QString error = evaluator.error();
        if (error.isEmpty()) {
            *values[k] = PlotSampler::valueOf(value);
            *belowRange[k] = belowDoubleRange(value, *values[k]);
            if (numbers && std::isfinite(*values[k]))
                (k == 0 ? numbers->x : numbers->y) = value.numericValue().real;
        } else if (sample.error.isEmpty()) {
            sample.error = error;
        }
        sample.invalidExpression = sample.invalidExpression || invalidValue(evaluator, error, value);
    }
    return sample;
}

std::optional<PlotParametricCurve::Sample> PlotParametricCurve::evaluatePolar(const Quantity& parameter,
    std::optional<double> plotAngle, QDeadlineTimer deadline, Numbers* numbers)
{
    Sample sample{undefined, undefined};
    // One value of the radius gives both coordinates.
    Evaluator& evaluator = *m_evaluators[0];
    evaluator.setVariable(PlotPolar::parameterName(), parameter, Variable::BuiltIn);
    evaluator.setTimeLimit(deadline);
    const Quantity value = evaluator.evalNoAssign();
    if (evaluator.stoppedForTimeLimit())
        return std::nullopt;
    const QString error = evaluator.error();
    sample.invalidExpression = invalidValue(evaluator, error, value);
    if (!error.isEmpty()) {
        sample.error = error;
        return sample;
    }
    const double radius = PlotSampler::valueOf(value);
    if (std::isnan(radius))
        return sample;
    const HNumber& exact = value.numericValue().real;
    if (!plotAngle) {
        const auto [cosine, sine] = PlotPolar::cosSin(parameter.numericValue().real, m_angleUnit);
        numbers->radius = exact;
        numbers->x = exact * cosine;
        numbers->y = exact * sine;
        sample.x = PlotSampler::valueOf(Quantity(numbers->x));
        sample.y = PlotSampler::valueOf(Quantity(numbers->y));
        return sample;
    }
    const auto [cosine, sine] = PlotPolar::cosSin(*plotAngle, m_angleUnit);
    const QPointF point = PlotPolar::point(radius, cosine, sine);
    sample.x = point.x();
    sample.y = point.y();
    // A coordinate that is zero here can still lie on one side of the axis,
    // where the radius, or its product with the cosine or sine, is too small
    // for a double.
    if (numbers && std::isfinite(radius)) {
        numbers->radius = exact;
        // Use the conversion's precision for Cartesian values. Retain a
        // nonzero product that rounded to zero in the plot's doubles.
        numbers->x = sample.x == 0 ? exact * PlotParametric::number(cosine) : PlotParametric::number(sample.x);
        numbers->y = sample.y == 0 ? exact * PlotParametric::number(sine) : PlotParametric::number(sample.y);
    }
    const int radiusSign = radius != 0 ? (radius > 0 ? 1 : -1)
        : !value.isReal() || !value.isDimensionless() ? 0
        : exact.isPositive()                           ? 1
        : exact.isNegative()                           ? -1
                                                       : 0;
    const auto sign = [](double number) { return number > 0 ? 1 : number < 0 ? -1 : 0; };
    sample.xBelowDoubleRange = sample.x == 0 && radiusSign * sign(cosine) > 0;
    sample.yBelowDoubleRange = sample.y == 0 && radiusSign * sign(sine) > 0;
    return sample;
}
