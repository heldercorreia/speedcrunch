// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTEQUATION_H
#define GUI_PLOTEQUATION_H

#include "gui/plots/plotlogic.h"
#include "gui/plots/plotparametric.h"

#include <QString>
#include <QStringList>
#include <QVector>

class Evaluator;

// What a plot row draws. Text without a relation is a function of x, drawn as
// y = f(x). Text with a relation compares two expressions in x and y, as in
// x^2 + y^2 = 1 or y < sin(x), and is drawn from F(x, y) = LHS - RHS. An
// equation with y alone on one side and no y on the other, as in
// y = sin(x), is a function of x too, so it gets the same treatment of poles,
// jumps and domain edges. The relations are =, <, <=, > and >=, also written
// as ≤ and ≥. The shifts << and >> and the arrow -> are no relations.
//
// Every relation has the same boundary, the curve F(x, y) = 0. Inequalities
// can add their own Relation value later and fill the region where F has the
// matching sign around that curve. ImplicitPlotSampler::holds() decides where
// the relation holds, and the areas it finds are filled the same way as the
// areas where an equation holds everywhere, such as all of 0 = 0.
//
// Inequalities can form a chain of any length, as in 0 < x <= y < 2, which
// holds where each operand compares with the next one as their relation
// says. A chain can mix strict and inclusive relations, and relations that
// point either way, as in 0 < x > -1. PlotChain evaluates it. An equation
// has only one =.
//
// Equations, inequalities and chains, the conditions, can be joined with
// and, or and xor, and negated with not, also written as ∧, ∨, ⊻ and ¬, and
// grouped with parentheses at any depth. not binds tightest, then and, xor
// and or, and every relation binds tighter than all of them, so
// x > 0 and not y > 0 or x < -1 means ((x > 0) and (not (y > 0))) or
// (x < -1), and not (x + 1)^2 < 4 means not ((x + 1)^2 < 4). The words are
// always operators: the bitwise functions of the same names are not
// available in plots. A condition cannot be part of a calculation, as in
// sin(x > 0) or 2 * (x > 0).
//
// A pair of coordinates in t, as in (cos(t); sin(t)); 0 <= t <= pi, is a
// parametric curve instead (see PlotParametric), which has no relations of
// its own. So is text that starts with r alone and =, as in r = sin(3*θ),
// a polar curve (see PlotPolar), also where the radius does not use θ, as in
// r = 2, a circle.
struct PlotEquation {
    enum class Kind { Function, Implicit, Parametric, Polar, PolarRegion };
    enum class Relation { Equal, Less, LessOrEqual, Greater, GreaterOrEqual };
    // ChainedEquation is an = with another relation, as in x = y = 1.
    // MissingCondition is and, or, xor or not without a condition where it
    // needs one, as in x > 0 and, or empty parentheses. NotACondition is an
    // expression without a relation where a condition belongs, as in
    // x > 0 and y. MissingOperator is two conditions side by side, as in
    // (x > 0) (y > 0) or (x > 0) + 1. RelationInExpression is a relation in
    // a calculation, as in sin(x > 0). UnmatchedParenthesis is a ) after a
    // condition without a ( before it.
    enum class Error {
        None,
        MissingSide,
        ChainedEquation,
        MissingCondition,
        NotACondition,
        MissingOperator,
        RelationInExpression,
        UnmatchedParenthesis,
        MixedCoordinates
    };
    // A relation between two operands, given by their indices.
    struct Comparison {
        int left;
        int right;
        Relation relation;
    };

    Kind kind = Kind::Function;
    // The first relation.
    Relation relation = Relation::Equal;
    Error error = Error::None;
    // The expression in x of a function, which can keep a comment.
    QString function;
    // The two sides of the first relation, without the comment.
    QString left;
    QString right;
    // All operands of the relations in order, without the comment, and the
    // relation after each operand that has one. One relation has two
    // operands, and a chain such as 0 < x < y < 2 has more. Each condition
    // joined with and, or, xor or not adds its own operands.
    QStringList operands;
    QVector<Relation> relations;
    // Each relation with the operands it compares. In a chain, each operand
    // compares with the next one.
    QVector<Comparison> comparisons;
    // How the comparisons combine, where the text joins conditions with and,
    // or, xor or not, or puts parentheses around one. Empty for a single
    // relation or chain, which holds where all of its comparisons hold.
    PlotLogic logic;
    // The coordinates and the interval of a parametric curve, or the radius
    // and the interval of a polar curve.
    PlotParametric parametric;

    bool hasLogic() const { return !logic.isEmpty(); }
    // A parametric or a polar curve, sampled over its parameter.
    bool curve() const { return kind == Kind::Parametric || kind == Kind::Polar; }
    static bool implicit(Kind kind) { return kind == Kind::Implicit || kind == Kind::PolarRegion; }
    bool implicit() const { return implicit(kind); }
    bool polarRegion() const { return kind == Kind::PolarRegion; }
    bool inequality() const { return relation != Relation::Equal; }
    bool chain() const { return relations.size() > 1; }
    bool strict() const { return strict(relation); }
    QString lower() const { return reversed(relation) ? right : left; }
    QString upper() const { return reversed(relation) ? left : right; }

    // A strict inequality does not include its boundary.
    static bool strict(Relation relation) { return relation == Relation::Less || relation == Relation::Greater; }
    // For > and >=, the sides swap, so that the region has a negative F.
    static bool reversed(Relation relation)
    {
        return relation == Relation::Greater || relation == Relation::GreaterOrEqual;
    }
    // The relation of a comparison once its sides are in order.
    static PlotLogic::Relation logicRelation(Relation relation);

    // Splits the text at its relations, and at and, or, xor, not and the
    // parentheses around conditions, or reads a parametric or polar curve. A
    // comment after the comment sign does not count. The evaluator finds the
    // names in each side.
    // Older saved predicates keep their Cartesian bindings, including
    // when a referenced global variable is currently missing.
    static PlotEquation parse(const QString& text, const Evaluator& evaluator, bool legacyPolarGlobals = false);
    // A parameter restriction uses the same Boolean grammar, with no axis
    // bindings. It also accepts != and chains that include equality.
    static PlotEquation parameterCondition(const QString& text);
    // Whether evaluation failed for a reason independent of x and y.
    static bool invalidEvaluation(const Evaluator& evaluator, const QString& error);
    // The expression that gives F from the two sides, each one already in
    // the form the evaluator takes.
    static QString difference(const QString& left, const QString& right);
};

#endif
