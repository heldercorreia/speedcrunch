// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTLOGIC_H
#define GUI_PLOTLOGIC_H

#include <QVector>

// A Boolean expression of comparisons for a plot row, such as
// (x > 0 and y > 0) or x < -1. Each comparison has a value at each point,
// and holds where that value is negative for Less, not positive for
// LessOrEqual, or zero for Equal. The nodes come after the nodes they use,
// and the last one is the whole expression, so that all work goes from the
// first node to the last one, without recursion at any depth.
//
// For the implicit plot sampler, the expression gives two values at each
// point, F and S, as an inequality chain does (see ImplicitPlotSampler).
// The point is part of the region where F < 0, or where F = 0 and S < 0.
// With values that measure the distance to each boundary, F = 0 is the
// boundary of the region, and it is left out where S = F. A comparison with
// value u gives F = u, and S = u if it is strict, or minus infinity if it
// is not. "and" takes the largest F and the largest S of its operands. "or"
// takes the smallest F, and the smallest S of the operands with that F.
// Each node also gives the values of its negation: -u, with the other
// strictness, for a comparison, and the other rule for "and" and "or", as
// De Morgan's laws say. So "not" only swaps the two, and "xor" and any depth
// of nesting need no rewriting.
//
// A comparison with an operand without a real value is undefined, and the
// expression follows strong Kleene logic: "and" is false if one operand is
// false, even where another is undefined, "or" is true if one operand is
// true, "not" keeps an undefined operand undefined, and "xor" is undefined
// if an operand is. The value of an undefined comparison, and of an
// undefined result, is NaN. A false or true result keeps the values of the
// operands that decide it.
//
// The caller gives an equation a value that is far from zero, on the side
// that tells whether it holds there, and draws its curve apart (see
// PlotLogicSampler).
struct PlotLogic {
    enum class Op : quint8 { Comparison, Not, And, Or, Xor };
    enum class Relation : quint8 { Less, LessOrEqual, Equal };
    // Where a point lies for a comparison: where its value is negative, zero
    // or positive, or nowhere, where it has no value.
    enum class State : quint8 { Below, On, Above, Undefined };
    enum class Truth : quint8 { False, True, Undefined };
    using Possibilities = quint8;
    static constexpr Possibilities bit(State state) { return 1 << unsigned(state); }
    static constexpr Possibilities bit(Truth truth) { return 1 << unsigned(truth); }

    struct Node {
        Op op = Op::Comparison;
        // The index of the comparison, or the nodes this one uses. Not uses
        // only the first.
        int first = -1;
        int second = -1;
    };

    struct Value {
        double f;
        double strict;
    };

    // The relation of each comparison.
    QVector<Relation> relations;
    QVector<Node> nodes;

    bool isEmpty() const { return nodes.isEmpty(); }
    // The expression that holds where all of these comparisons hold, as a
    // single relation or an inequality chain does.
    static PlotLogic allOf(const QVector<Relation>& relations);
    static Truth truth(Relation relation, State state);
    // Whether F and S put a point in the region.
    static bool holds(const Value& value) { return value.f < 0 || (value.f == 0 && value.strict < 0); }
    // F and S from the value of each comparison, NaN where a comparison has
    // none. Both are NaN where the expression is undefined.
    Value value(const QVector<double>& comparisons) const;
    // The truth of the expression where each comparison is in the given
    // state.
    Truth truth(const QVector<State>& states) const;
    // The possible results when each comparison can have several states
    // across an interval. Correlated states may leave extra possibilities.
    Possibilities possible(const QVector<Possibilities>& states) const;
    bool holds(const QVector<State>& states) const { return truth(states) == Truth::True; }
};

#endif
