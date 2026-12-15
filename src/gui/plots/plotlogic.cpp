// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotlogic.h"

#include <QVarLengthArray>

#include <cmath>
#include <limits>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
constexpr double never = -std::numeric_limits<double>::infinity();
constexpr PlotLogic::Value unknown{undefined, undefined};

struct Values {
    PlotLogic::Value holds;
    PlotLogic::Value fails;
};

bool isUndefined(const PlotLogic::Value& value)
{
    return std::isnan(value.f);
}

PlotLogic::Value both(const PlotLogic::Value& a, const PlotLogic::Value& b)
{
    // An undefined operand leaves the result undefined, unless the other one
    // is false.
    if (isUndefined(a) || isUndefined(b)) {
        const PlotLogic::Value& known = isUndefined(a) ? b : a;
        return !isUndefined(known) && !PlotLogic::holds(known) ? known : unknown;
    }
    return {qMax(a.f, b.f), qMax(a.strict, b.strict)};
}

PlotLogic::Value either(const PlotLogic::Value& a, const PlotLogic::Value& b)
{
    // An undefined operand leaves the result undefined, unless the other one
    // is true.
    if (isUndefined(a) || isUndefined(b)) {
        const PlotLogic::Value& known = isUndefined(a) ? b : a;
        return !isUndefined(known) && PlotLogic::holds(known) ? known : unknown;
    }
    // Where both operands lie on their boundaries, the point is part of the
    // region if one of them includes it.
    if (a.f < b.f)
        return a;
    if (b.f < a.f)
        return b;
    return {a.f, qMin(a.strict, b.strict)};
}

PlotLogic::Truth all(PlotLogic::Truth a, PlotLogic::Truth b)
{
    using Truth = PlotLogic::Truth;
    if (a == Truth::False || b == Truth::False)
        return Truth::False;
    return a == Truth::True && b == Truth::True ? Truth::True : Truth::Undefined;
}

PlotLogic::Truth any(PlotLogic::Truth a, PlotLogic::Truth b)
{
    using Truth = PlotLogic::Truth;
    if (a == Truth::True || b == Truth::True)
        return Truth::True;
    return a == Truth::False && b == Truth::False ? Truth::False : Truth::Undefined;
}

PlotLogic::Truth negation(PlotLogic::Truth a)
{
    using Truth = PlotLogic::Truth;
    return a == Truth::Undefined ? a : a == Truth::True ? Truth::False : Truth::True;
}

PlotLogic::Truth exclusive(PlotLogic::Truth a, PlotLogic::Truth b)
{
    using Truth = PlotLogic::Truth;
    if (a == Truth::Undefined || b == Truth::Undefined)
        return Truth::Undefined;
    return a != b ? Truth::True : Truth::False;
}

}

PlotLogic PlotLogic::allOf(const QVector<Relation>& relations)
{
    PlotLogic logic;
    logic.relations = relations;
    for (qsizetype k = 0; k < relations.size(); ++k) {
        logic.nodes.append({Op::Comparison, int(k)});
        if (k > 0)
            logic.nodes.append({Op::And, int(logic.nodes.size() - 2), int(logic.nodes.size() - 1)});
    }
    return logic;
}

PlotLogic::Truth PlotLogic::truth(Relation relation, State state)
{
    if (state == State::Undefined)
        return Truth::Undefined;
    switch (relation) {
    case Relation::Less:
        return state == State::Below ? Truth::True : Truth::False;
    case Relation::LessOrEqual:
        return state != State::Above ? Truth::True : Truth::False;
    case Relation::Equal:
        return state == State::On ? Truth::True : Truth::False;
    }
    return Truth::False;
}

PlotLogic::Value PlotLogic::value(const QVector<double>& comparisons) const
{
    if (nodes.isEmpty())
        return unknown;
    QVarLengthArray<Values, 32> values(nodes.size());
    qsizetype k = 0;
    do {
        const Node& node = nodes.at(k);
        switch (node.op) {
        case Op::Comparison: {
            const double u = comparisons.value(node.first, undefined);
            if (std::isnan(u)) {
                values[k] = {unknown, unknown};
            } else if (relations.value(node.first) == Relation::LessOrEqual) {
                values[k] = {{u, never}, {-u, -u}};
            } else {
                // An equation counts as strict: its value, far from zero,
                // never puts a point on a boundary.
                values[k] = {{u, u}, {-u, never}};
            }
            break;
        }
        case Op::Not:
            values[k] = {values.at(node.first).fails, values.at(node.first).holds};
            break;
        case Op::And:
            values[k] = {both(values.at(node.first).holds, values.at(node.second).holds),
                         either(values.at(node.first).fails, values.at(node.second).fails)};
            break;
        case Op::Or:
            values[k] = {either(values.at(node.first).holds, values.at(node.second).holds),
                         both(values.at(node.first).fails, values.at(node.second).fails)};
            break;
        case Op::Xor: {
            const Values& a = values.at(node.first);
            const Values& b = values.at(node.second);
            values[k] = {either(both(a.holds, b.fails), both(a.fails, b.holds)),
                         either(both(a.holds, b.holds), both(a.fails, b.fails))};
            break;
        }
        }
    } while (++k < nodes.size());
    return values.last().holds;
}

PlotLogic::Truth PlotLogic::truth(const QVector<State>& states) const
{
    if (nodes.isEmpty())
        return Truth::Undefined;
    QVarLengthArray<Truth, 64> result(nodes.size());
    qsizetype k = 0;
    do {
        const Node& node = nodes.at(k);
        switch (node.op) {
        case Op::Comparison:
            result[k] = truth(relations.value(node.first), states.value(node.first, State::Undefined));
            break;
        case Op::Not:
            result[k] = negation(result.at(node.first));
            break;
        case Op::And:
            result[k] = all(result.at(node.first), result.at(node.second));
            break;
        case Op::Or:
            result[k] = any(result.at(node.first), result.at(node.second));
            break;
        case Op::Xor:
            result[k] = exclusive(result.at(node.first), result.at(node.second));
            break;
        }
    } while (++k < nodes.size());
    return result.last();
}

PlotLogic::Possibilities PlotLogic::possible(const QVector<Possibilities>& states) const
{
    if (nodes.isEmpty())
        return bit(Truth::Undefined);
    QVarLengthArray<Possibilities, 64> result(nodes.size());
    for (qsizetype k = 0; k < nodes.size(); ++k) {
        const Node& node = nodes.at(k);
        Possibilities out = 0;
        if (node.op == Op::Comparison) {
            const auto mask = states.at(node.first);
            for (const State state : {State::Below, State::On, State::Above, State::Undefined}) {
                if (mask & bit(state))
                    out |= bit(truth(relations.at(node.first), state));
            }
        } else {
            const auto first = result.at(node.first);
            const auto second = node.op == Op::Not ? 0 : result.at(node.second);
            for (const Truth a : {Truth::False, Truth::True, Truth::Undefined}) {
                if (!(first & bit(a)))
                    continue;
                if (node.op == Op::Not) {
                    out |= bit(negation(a));
                } else {
                    for (const Truth b : {Truth::False, Truth::True, Truth::Undefined}) {
                        if (second & bit(b))
                            out |= bit(node.op == Op::And ? all(a, b) : node.op == Op::Or ? any(a, b) : exclusive(a, b));
                    }
                }
            }
        }
        result[k] = out;
    }
    return result.last();
}
