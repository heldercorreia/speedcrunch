// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotchain.h"

#include "core/evaluator.h"
#include "gui/plotequation.h"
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
Quantity coordinate(double value)
{
    return Quantity(HNumber(QByteArray::number(value, 'g', 17).constData()));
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
    for (qsizetype k = 0; k < equation.relations.size(); ++k) {
        const PlotEquation::Relation relation = equation.relations.at(k);
        const int first = int(k);
        const int second = int(k + 1);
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

std::optional<PlotChain::Sample> PlotChain::evaluate(double x, double y, QDeadlineTimer deadline)
{
    const Quantity xValue = coordinate(x);
    const Quantity yValue = coordinate(y);
    QVector<Quantity> values;
    values.reserve(m_operands.size());
    for (qsizetype k = 0; k < m_operands.size(); ++k) {
        Evaluator& evaluator = *m_evaluators[size_t(k)];
        evaluator.setVariable(xName(), xValue, Variable::BuiltIn);
        evaluator.setVariable(yName(), yValue, Variable::BuiltIn);
        evaluator.setTimeLimit(deadline);
        values.append(evaluator.evalNoAssign());
        if (evaluator.stoppedForTimeLimit())
            return std::nullopt;
        // Without this operand, the point is not part of the region, so the
        // others need no value.
        if (!evaluator.error().isEmpty()) {
            return Sample{QVector<ImplicitPlotSampler::WideValue>(m_comparisons.size(), {undefined, 0}),
                          evaluator.error()};
        }
    }
    return Sample{this->values(values), {}};
}

QVector<ImplicitPlotSampler::WideValue> PlotChain::values(const QVector<Quantity>& operands) const
{
    const QVector<ImplicitPlotSampler::WideValue> outside(m_comparisons.size(), {undefined, 0});
    if (operands.size() != m_operands.size())
        return outside;
    // An infinite value is symbolic, so it has no real value either.
    for (const Quantity& operand : operands) {
        if (operand.isCollection() || operand.isSymbolic() || operand.isInfinite() || operand.isNan()
            || !operand.isReal()) {
            return outside;
        }
    }
    QVector<ImplicitPlotSampler::WideValue> result;
    result.reserve(m_comparisons.size());
    for (const Comparison& comparison : m_comparisons) {
        const Quantity difference = operands.at(comparison.lower) - operands.at(comparison.upper);
        if (!plainNumber(difference))
            return outside;
        result.append(ImplicitPlotSampler::wideValueOf(difference.numericValue().real));
        if (std::isnan(result.constLast().mantissa))
            return outside;
    }
    return result;
}
