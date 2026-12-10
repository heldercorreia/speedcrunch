// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotchain.h"

#include "core/evaluator.h"
#include "gui/plotequation.h"
#include "gui/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QByteArray>

#include <algorithm>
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
        return token.isIdentifier()
            && (token.text() == xName() || token.text() == yName() || evaluator.hasUserFunction(token.text()));
    });
}

// The checks of PlotSampler::valueOf, without turning the value into text
// and back.
bool plainNumber(const Quantity& value)
{
    return !value.isCollection() && !value.isSymbolic() && !value.isNan() && value.isDimensionless()
        && value.isReal() && !value.numericValue().real.isNan();
}

}

PlotChain::PlotChain(const QStringList& allowedFunctions)
    : m_allowedFunctions(allowedFunctions)
{ }

PlotChain::~PlotChain() = default;

void PlotChain::setUp(const PlotEquation& equation, Evaluator& evaluator)
{
    m_operands.clear();
    m_comparisons.clear();
    m_constant.clear();
    for (const QString& operand : equation.operands)
        m_operands.append(evaluator.autoFix(operand, Evaluator::ImplicitFunctionArgument::Disabled));
    QVector<bool> fixed;
    for (const QString& operand : std::as_const(m_operands))
        fixed.append(fixedOperand(operand, evaluator));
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
    return evaluate(coordinate(x), coordinate(y), deadline, withSizes);
}

std::optional<PlotChain::Sample> PlotChain::evaluate(const HNumber& x, const HNumber& y, QDeadlineTimer deadline,
                                                     bool withSizes)
{
    const Quantity xValue(x);
    const Quantity yValue(y);
    QVector<Quantity> values;
    values.reserve(m_operands.size());
    QString error;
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
                error = evaluator.error();
            invalidExpression = invalidExpression || PlotEquation::invalidEvaluation(evaluator, evaluator.error());
            values.append(DMath::nan());
        } else {
            values.append(value);
        }
    }
    return Sample{this->values(values), withSizes ? sizes(values) : QVector<double>(), error, invalidExpression};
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
    for (const Quantity& operand : operands) {
        real.append(!operand.isCollection() && !operand.isSymbolic() && !operand.isInfinite() && !operand.isNan()
                    && operand.isReal());
    }
    QVector<ImplicitPlotSampler::WideValue> result;
    result.reserve(m_comparisons.size());
    for (const Comparison& comparison : m_comparisons) {
        if (!real.at(comparison.lower) || !real.at(comparison.upper)) {
            result.append(none);
            continue;
        }
        const Quantity difference = operands.at(comparison.lower) - operands.at(comparison.upper);
        result.append(plainNumber(difference) ? ImplicitPlotSampler::wideValueOf(difference.numericValue().real) : none);
    }
    return result;
}
