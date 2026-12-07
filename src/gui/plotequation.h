// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTEQUATION_H
#define GUI_PLOTEQUATION_H

#include <QString>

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
struct PlotEquation {
    enum class Kind { Function, Implicit };
    enum class Relation { Equal, Less, LessOrEqual, Greater, GreaterOrEqual };
    enum class Error { None, MissingSide, ManyRelations };

    Kind kind = Kind::Function;
    Relation relation = Relation::Equal;
    Error error = Error::None;
    // The expression in x of a function, which can keep a comment.
    QString function;
    // The two sides of a relation, without the comment.
    QString left;
    QString right;

    bool inequality() const { return relation != Relation::Equal; }
    // A strict inequality does not include its boundary.
    bool strict() const { return relation == Relation::Less || relation == Relation::Greater; }
    // For > and >=, the sides swap, so that the region has a negative F.
    QString lower() const { return reversed() ? right : left; }
    QString upper() const { return reversed() ? left : right; }

    // Splits the text at its relation. A comment after the comment sign
    // does not count. The evaluator finds the names in each side.
    static PlotEquation parse(const QString& text, const Evaluator& evaluator);
    // The expression that gives F from the two sides, each one already in
    // the form the evaluator takes.
    static QString difference(const QString& left, const QString& right);

private:
    bool reversed() const { return relation == Relation::Greater || relation == Relation::GreaterOrEqual; }
};

#endif
