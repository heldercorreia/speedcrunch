// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotchain.h"

#include "core/evaluator/evaluator.h"
#include "core/settings/settings.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotpolar.h"
#include "gui/plots/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QByteArray>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();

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

// As the plots set x and y, so that the same point gives the same values.
HNumber coordinate(double value)
{
    return HNumber(QByteArray::number(value, 'g', 17).constData());
}

// Whether an operand has the same value at every point.
bool fixedOperand(const QString& operand, const Evaluator& evaluator)
{
    if (Evaluator::expressionUsesRandomFunction(operand, &evaluator))
        return false;
    const Tokens tokens = evaluator.scan(operand);
    return std::none_of(tokens.cbegin(), tokens.cend(), [&](const Token& token) {
        if (!token.isIdentifier())
            return false;
        const QString name = token.text();
        return evaluator.hasUserFunction(name) || name == xName() || name == yName();
    });
}

// The checks of PlotSampler::valueOf, without turning the value into text
// and back.
bool plainNumber(const Quantity& value)
{
    return !value.isCollection() && !value.isSymbolic() && !value.isNan() && value.isDimensionless()
        && value.isReal() && !value.numericValue().real.isNan();
}

bool realOperand(const Quantity& operand)
{
    return !operand.isCollection() && !operand.isSymbolic() && !operand.isInfinite() && !operand.isNan()
        && operand.isReal();
}

}

PlotChain::PlotChain(const QStringList& allowedFunctions)
    : m_allowedFunctions(allowedFunctions)
{ }

PlotChain::~PlotChain() = default;

void PlotChain::setUp(const PlotEquation& equation, Evaluator& evaluator, char angleUnit)
{
    m_polarRegion = equation.polarRegion();
    m_angleUnit = angleUnit;
    m_usesRadius = false;
    m_usesAngle = false;
    m_bindings = 0;
    m_radialBound = -1;
    m_hasReach = false;
    m_context.reset();
    m_xValues.clear();
    m_yValues.clear();
    m_polarOperands.clear();
    m_operands.clear();
    m_comparisons.clear();
    m_constant.clear();
    for (const QString& operand : equation.operands)
        m_operands.append(evaluator.autoFix(operand, Evaluator::ImplicitFunctionArgument::Disabled));
    QVector<bool> fixed;
    QHash<QString, qsizetype> reusable;
    for (const QString& operand : std::as_const(m_operands)) {
        if (!m_polarRegion) {
            fixed.append(fixedOperand(operand, evaluator));
            continue;
        }
        const auto coordinateOf = [](const Token& token) -> unsigned {
            if (!token.isIdentifier() && !token.isBareUnitIdentifier())
                return 0;
            const QString name = token.text();
            if (name == PlotPolar::radiusName())
                return Radius;
            if (name == PlotPolar::parameterName())
                return Theta;
            return name == PlotPolar::asciiParameterName() ? AsciiTheta : 0u;
        };
        Operand plan;
        const Tokens tokens = evaluator.scan(operand);
        for (const Token& token : tokens)
            plan.coordinates |= coordinateOf(token);
        if (tokens.valid() && tokens.size() == 1)
            plan.direct = coordinateOf(tokens.first());
        const bool random = Evaluator::expressionUsesRandomFunction(operand, &evaluator);
        plan.repeatable = !random;
        plan.fixed = tokens.valid() && !plan.coordinates && !random;
        if (!random) {
            plan.duplicate = reusable.value(operand, -1);
            if (plan.duplicate < 0)
                reusable.insert(operand, m_polarOperands.size());
        }
        if (!plan.direct)
            m_bindings |= plan.coordinates;
        m_usesRadius |= (plan.coordinates & Radius) != 0;
        m_usesAngle |= (plan.coordinates & (Theta | AsciiTheta)) != 0;
        fixed.append(plan.fixed);
        m_polarOperands.append(std::move(plan));
    }
    for (const PlotEquation::Comparison& comparison : equation.comparisons) {
        const PlotEquation::Relation relation = comparison.relation;
        const int first = comparison.left;
        const int second = comparison.right;
        if (PlotEquation::reversed(relation))
            m_comparisons.append({second, first, PlotEquation::strict(relation)});
        else
            m_comparisons.append({first, second, PlotEquation::strict(relation)});
        // The same expression gives the same value, so their difference is
        // zero everywhere.
        const bool same = m_operands.at(first) == m_operands.at(second)
            && !Evaluator::expressionUsesRandomFunction(m_operands.at(first), &evaluator);
        m_constant.append((fixed.at(first) && fixed.at(second)) || same);
    }
    m_hasReach = m_polarRegion && std::all_of(m_comparisons.cbegin(), m_comparisons.cend(), [this](const Comparison& comparison) {
        const Operand& lower = m_polarOperands.at(comparison.lower);
        const Operand& upper = m_polarOperands.at(comparison.upper);
        const bool lowerUses = lower.coordinates & Radius;
        const bool upperUses = upper.coordinates & Radius;
        return lower.repeatable && upper.repeatable && (!lowerUses || !upperUses)
            && (!lowerUses || lower.direct == Radius) && (!upperUses || upper.direct == Radius);
    });
    if (m_polarRegion && equation.inequality() && !equation.hasLogic() && m_comparisons.size() == 1) {
        const Comparison& comparison = m_comparisons.constFirst();
        const Operand& upper = m_polarOperands.at(comparison.upper);
        if (m_polarOperands.at(comparison.lower).direct == Radius
            && !(upper.coordinates & Radius) && upper.repeatable) {
            m_radialBound = comparison.upper;
        }
    }
    // Equations with the same two sides, in either order, have one curve.
    m_sameCurves.clear();
    for (qsizetype k = 0; k < equation.comparisons.size(); ++k) {
        m_sameCurves.append(int(k));
        if (equation.comparisons.at(k).relation != PlotEquation::Relation::Equal)
            continue;
        const QString& lower = m_operands.at(m_comparisons.at(k).lower);
        const QString& upper = m_operands.at(m_comparisons.at(k).upper);
        for (qsizetype other = 0; other < k; ++other) {
            const QString& otherLower = m_operands.at(m_comparisons.at(other).lower);
            const QString& otherUpper = m_operands.at(m_comparisons.at(other).upper);
            const bool sameSides
                = (otherLower == lower && otherUpper == upper) || (otherLower == upper && otherUpper == lower);
            if (equation.comparisons.at(other).relation == PlotEquation::Relation::Equal && sameSides) {
                m_sameCurves[k] = m_sameCurves.at(other);
                break;
            }
        }
    }
    while (m_evaluators.size() < size_t(m_operands.size()))
        m_evaluators.push_back(std::make_unique<Evaluator>(m_allowedFunctions));
    for (qsizetype k = 0; k < m_operands.size(); ++k) {
        m_evaluators[size_t(k)]->copySymbolContextFrom(evaluator);
        m_evaluators[size_t(k)]->setExpression(m_operands.at(k));
    }
}

QVector<bool> PlotChain::strict() const
{
    QVector<bool> result;
    result.reserve(m_comparisons.size());
    for (const Comparison& comparison : m_comparisons)
        result.append(comparison.strict);
    return result;
}

QVector<bool> PlotChain::constant() const
{
    return m_constant;
}

std::optional<PlotChain::Sample> PlotChain::evaluate(double x, double y, QDeadlineTimer deadline, bool withSizes)
{
    if (m_polarRegion) {
        updateContext();
        const AxisValue xValue = axisValue(x, m_xValues);
        const AxisValue yValue = axisValue(y, m_yValues);
        const HNumber squared = m_usesRadius ? xValue.square + yValue.square : HNumber();
        const auto point = PlotPolar::canonical(xValue.coordinate, yValue.coordinate, m_angleUnit, m_usesRadius,
                                                m_usesAngle, &squared);
        return evaluatePolar(point, deadline, withSizes);
    }
    return evaluate(coordinate(x), coordinate(y), deadline, withSizes);
}

std::optional<PlotChain::Sample> PlotChain::evaluate(const HNumber& x, const HNumber& y, QDeadlineTimer deadline,
                                                     bool withSizes)
{
    if (m_polarRegion) {
        updateContext();
        return evaluatePolar(PlotPolar::canonical(x, y, m_angleUnit, m_usesRadius, m_usesAngle), deadline, withSizes);
    }
    const Quantity xValue(x);
    const Quantity yValue(y);
    QVector<Quantity> values;
    values.reserve(m_operands.size());
    EvaluationError error;
    bool invalidExpression = false;
    for (qsizetype k = 0; k < m_operands.size(); ++k) {
        Evaluator& evaluator = *m_evaluators[size_t(k)];
        evaluator.setVariable(xName(), xValue, Variable::BuiltIn);
        evaluator.setVariable(yName(), yValue, Variable::BuiltIn);
        evaluator.setTimeLimit(deadline);
        const Quantity value = evaluator.evalNoAssign();
        if (evaluator.stoppedForTimeLimit())
            return std::nullopt;
        // Without this operand, only the comparisons that use it have no
        // value. The others can still decide the expression.
        if (!evaluator.error().isEmpty()) {
            if (error.isEmpty())
                error = evaluator.evaluationError();
            invalidExpression = invalidExpression || PlotEquation::invalidEvaluation(evaluator);
            values.append(DMath::nan());
        } else {
            values.append(value);
        }
    }
    return Sample{this->values(values), withSizes ? sizes(values) : QVector<double>(), error, invalidExpression};
}

void PlotChain::updateContext()
{
    const Settings& settings = *Settings::instance();
    const Context current{HMath::workingDigits(), settings.angleUnit, settings.imaginaryUnit, settings.complexNumbers,
                          settings.radixCharacter(), settings.resultRoundingMode, settings.resultUnits};
    if (m_context && *m_context == current)
        return;
    m_context = current;
    for (Operand& operand : m_polarOperands)
        operand.value.reset();
    m_xValues.clear();
    m_yValues.clear();
}

PlotChain::AxisValue PlotChain::axisValue(double value, QHash<double, AxisValue>& cache)
{
    if (!std::isfinite(value))
        return {HMath::nan(), HMath::nan()};
    const auto found = cache.constFind(value);
    if (found != cache.constEnd())
        return *found;
    HNumber number = coordinate(value);
    const HNumber square = m_usesRadius ? number * number : HNumber();
    AxisValue result{std::move(number), square};
    // The grid reuses abscissae and ordinates, even where points are new.
    // Keep a small cache per axis. The first entries are the common grid.
    if (cache.size() < 1024)
        cache.insert(value, result);
    return result;
}

HNumber PlotChain::angleAt(double turn) const
{
    // The evaluator and the direction use the same binary fraction of a full
    // turn. Keep more decimal digits than the plot's working precision.
    char text[64];
    *std::to_chars(text, text + sizeof text - 1, turn, std::chars_format::general, 36).ptr = '\0';
    const HNumber full = m_angleUnit == AngleMode::Radian ? HMath::pi() * HNumber(2)
        : HNumber(int(PlotParametric::fullTurn(m_angleUnit).upper));
    return HNumber(text) * full;
}

std::optional<double> PlotChain::radialBoundAt(double turn, QDeadlineTimer deadline, HNumber* precise)
{
    updateContext();
    Operand& bound = m_polarOperands[m_radialBound];
    const auto toRadius = [precise](const Quantity& value) {
        const double radius = PlotSampler::valueOf(value);
        if (precise && std::isfinite(radius))
            *precise = value.numericValue().real;
        return radius;
    };
    if (bound.value)
        return toRadius(*bound.value);
    QHash<QString, Quantity> local;
    if (bound.coordinates) {
        const Quantity angle(angleAt(turn));
        if (bound.direct)
            return toRadius(angle);
        if (bound.coordinates & Theta)
            local.insert(PlotPolar::parameterName(), angle);
        if (bound.coordinates & AsciiTheta)
            local.insert(PlotPolar::asciiParameterName(), angle);
    }
    Evaluator& evaluator = *m_evaluators[size_t(m_radialBound)];
    evaluator.setTimeLimit(deadline);
    const Quantity value = evaluator.evalNoAssign(local.isEmpty() ? nullptr : &local);
    if (evaluator.stoppedForTimeLimit() || !evaluator.error().isEmpty())
        return std::nullopt;
    if (bound.fixed)
        bound.value = value;
    return toRadius(value);
}

std::optional<QVector<Quantity>> PlotChain::polarOperands(const PlotPolar::Coordinates& point, QDeadlineTimer deadline,
                                                          EvaluationError& error, bool& invalid)
{
    const Quantity radius(point.radius);
    const Quantity angle(point.angle);
    QHash<QString, Quantity> local;
    if (m_bindings & Radius)
        local.insert(PlotPolar::radiusName(), radius);
    if (m_bindings & Theta)
        local.insert(PlotPolar::parameterName(), angle);
    if (m_bindings & AsciiTheta)
        local.insert(PlotPolar::asciiParameterName(), angle);
    QVector<Quantity> operands;
    operands.reserve(m_polarOperands.size());
    for (qsizetype k = 0; k < m_polarOperands.size(); ++k) {
        Operand& plan = m_polarOperands[k];
        if (plan.duplicate >= 0) {
            const Quantity value = operands.at(plan.duplicate);
            operands.append(value);
        } else if (plan.direct) {
            operands.append(plan.direct == Radius ? radius : angle);
        } else if (plan.value) {
            operands.append(*plan.value);
        } else {
            Evaluator& evaluator = *m_evaluators[size_t(k)];
            evaluator.setTimeLimit(deadline);
            Quantity value = evaluator.evalNoAssign(local.isEmpty() ? nullptr : &local);
            if (evaluator.stoppedForTimeLimit())
                return std::nullopt;
            if (evaluator.error().isEmpty()) {
                if (plan.fixed)
                    plan.value = value;
                operands.append(std::move(value));
            } else {
                if (error.isEmpty())
                    error = evaluator.evaluationError();
                invalid |= PlotEquation::invalidEvaluation(evaluator);
                operands.append(DMath::nan());
            }
        }
    }
    return operands;
}

std::optional<PlotChain::Sample> PlotChain::evaluatePolar(const PlotPolar::Coordinates& point, QDeadlineTimer deadline,
                                                          bool withSizes)
{
    EvaluationError error;
    bool invalid = false;
    const auto operands = polarOperands(point, deadline, error, invalid);
    if (!operands)
        return std::nullopt;
    return Sample{values(*operands), withSizes ? sizes(*operands) : QVector<double>(), error, invalid};
}

std::optional<PlotChain::Sample> PlotChain::evaluateAt(double turn, double radius, QDeadlineTimer deadline, bool withSizes)
{
    updateContext();
    return evaluatePolar({coordinate(radius), angleAt(turn)}, deadline, withSizes);
}

qsizetype PlotChain::reachCost() const
{
    return qMax(qsizetype(1), std::count_if(m_polarOperands.cbegin(), m_polarOperands.cend(), [](const Operand& plan) {
        return !plan.direct && !plan.fixed && plan.duplicate < 0;
    }));
}

std::optional<PlotChain::Reach> PlotChain::reachAt(double turn, const PlotLogic& logic, QDeadlineTimer deadline)
{
    using State = PlotLogic::State;
    updateContext();
    EvaluationError error;
    Reach reach;
    // Any radius does, since nothing else uses it.
    const auto operands = polarOperands({HNumber(1), angleAt(turn)}, deadline, error, reach.invalidExpression);
    if (!operands)
        return std::nullopt;
    const QVector<ImplicitPlotSampler::WideValue> differences = values(*operands);
    // Along the ray, a comparison with r changes only where r reaches the
    // other side, and any other one never does.
    struct Bound {
        qsizetype comparison;
        double radius;
        // Whether r is the lower side.
        bool lower;
    };
    QVector<State> states(m_comparisons.size(), State::Undefined);
    QVector<Bound> bounds;
    QVector<double> radii;
    for (qsizetype k = 0; k < m_comparisons.size(); ++k) {
        const Comparison& comparison = m_comparisons.at(k);
        const bool lower = m_polarOperands.at(comparison.lower).direct == Radius;
        if (!lower && m_polarOperands.at(comparison.upper).direct != Radius) {
            const double value = differences.at(k).mantissa;
            if (!std::isnan(value))
                states[k] = value < 0 ? State::Below : value > 0 ? State::Above : State::On;
            reach.angular.append(states.at(k));
            continue;
        }
        const Quantity& other = operands->at(lower ? comparison.upper : comparison.lower);
        // As for a difference, infinity is no value.
        const double radius = other.isInfinite() ? undefined : PlotSampler::valueOf(other);
        if (std::isnan(radius))
            continue;
        bounds.append({k, radius, lower});
        if (radius > 0 && std::isfinite(radius))
            radii.append(radius);
    }
    std::sort(radii.begin(), radii.end());
    radii.erase(std::unique(radii.begin(), radii.end()), radii.end());
    const auto holdsAt = [&](double radius, bool past) {
        // At the radius, or anywhere between it and the next one.
        for (const Bound& bound : std::as_const(bounds)) {
            const State side = bound.radius > radius ? State::Below : bound.radius < radius || past ? State::Above : State::On;
            states[bound.comparison] = bound.lower || side == State::On ? side
                : side == State::Below                                  ? State::Above
                                                                        : State::Below;
        }
        return logic.holds(states);
    };
    const auto add = [&](double from, double to) {
        reach.nearest = reach.holds ? qMin(reach.nearest, from) : from;
        reach.farthest = reach.holds ? qMax(reach.farthest, to) : to;
        reach.holds = true;
    };
    double start = 0;
    for (qsizetype i = 0; i <= radii.size(); ++i) {
        const double end = i < radii.size() ? radii.at(i) : std::numeric_limits<double>::infinity();
        if (holdsAt(start, true))
            add(start, end);
        if (i < radii.size() && holdsAt(end, false))
            add(end, end);
        start = end;
    }
    return reach;
}

QVector<double> PlotChain::sizes(const QVector<Quantity>& operands) const
{
    QVector<double> result(m_comparisons.size(), undefined);
    if (operands.size() != m_operands.size())
        return result;
    for (qsizetype k = 0; k < m_comparisons.size(); ++k) {
        const Quantity& lower = operands.at(m_comparisons.at(k).lower);
        const Quantity& upper = operands.at(m_comparisons.at(k).upper);
        if (!plainNumber(lower) || !plainNumber(upper))
            continue;
        const HNumber first = HMath::abs(lower.numericValue().real);
        const HNumber second = HMath::abs(upper.numericValue().real);
        result[k] = PlotSampler::valueOf(Quantity(first > second ? first : second));
    }
    return result;
}

QVector<ImplicitPlotSampler::WideValue> PlotChain::values(const QVector<Quantity>& operands) const
{
    const ImplicitPlotSampler::WideValue none{undefined, 0};
    if (operands.size() != m_operands.size())
        return QVector<ImplicitPlotSampler::WideValue>(m_comparisons.size(), none);
    // An infinite value is symbolic, so it has no real value either.
    QVector<bool> real;
    real.reserve(operands.size());
    for (const Quantity& operand : operands)
        real.append(realOperand(operand));
    QVector<ImplicitPlotSampler::WideValue> result;
    result.reserve(m_comparisons.size());
    for (const Comparison& comparison : m_comparisons) {
        if (!real.at(comparison.lower) || !real.at(comparison.upper)) {
            result.append(none);
            continue;
        }
        const Quantity& lower = operands.at(comparison.lower);
        const Quantity& upper = operands.at(comparison.upper);
        if (m_polarRegion) {
            const auto* a = lower.unitlessReal();
            const auto* b = upper.unitlessReal();
            if (a && b) {
                result.append(ImplicitPlotSampler::wideValueOf(*a - *b));
                continue;
            }
        }
        const Quantity difference = lower - upper;
        result.append(plainNumber(difference) ? ImplicitPlotSampler::wideValueOf(difference.numericValue().real) : none);
    }
    return result;
}

std::optional<HNumber> PlotChain::difference(const Quantity& lower, const Quantity& upper)
{
    if (!realOperand(lower) || !realOperand(upper))
        return std::nullopt;
    if (const auto* a = lower.unitlessReal()) {
        if (const auto* b = upper.unitlessReal())
            return *a - *b;
    }
    const Quantity difference = lower - upper;
    return plainNumber(difference) ? std::optional(difference.numericValue().real) : std::nullopt;
}
