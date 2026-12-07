// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTEQUATION_H
#define GUI_PLOTEQUATION_H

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
struct PlotEquation {
    enum class Kind { Function, Implicit };
    enum class Relation { Equal, Less, LessOrEqual, Greater, GreaterOrEqual };
    // ChainedEquation is an = with another relation, as in x = y = 1.
    enum class Error { None, MissingSide, ChainedEquation };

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
    // relation between each operand and the next one. One relation has two
    // operands, and a chain such as 0 < x < y < 2 has more.
    QStringList operands;
    QVector<Relation> relations;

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

    // Splits the text at its relations. A comment after the comment sign
    // does not count. The evaluator finds the names in each side.
    static PlotEquation parse(const QString& text, const Evaluator& evaluator);
    // The expression that gives F from the two sides, each one already in
    // the form the evaluator takes.
    static QString difference(const QString& left, const QString& right);
};

#endif
