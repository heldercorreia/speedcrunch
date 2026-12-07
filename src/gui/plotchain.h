// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTCHAIN_H
#define GUI_PLOTCHAIN_H

#include "gui/implicitplotsampler.h"

#include <QDeadlineTimer>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>
#include <vector>

class Evaluator;
class Quantity;
struct PlotEquation;

// Evaluates the relations of a plot row in x and y for the implicit plot
// sampler: one equation or inequality, whose comparison gives F, or an
// inequality chain, such as 0 < x <= y < 2. A chain holds where each
// comparison of an operand with the next one holds, as in (0 < x) and
// (x <= y) and (y < 2), whatever the direction of each relation. Each
// comparison gives lower - upper, with the sides of > and >= swapped, so
// that an inequality holds where that value is negative, or not positive
// for <= and >=. The sampler combines the values of a chain, as
// ImplicitPlotSampler describes.
//
// Each operand has its own evaluator, which keeps its compiled expression,
// so each one is evaluated once for each point. A point is part of the
// region only where every operand has a real value on its own, so sides
// such as sqrt(x) and sqrt(x), whose values are not real for x < 0, never
// cancel there, and only where the value of every comparison is a plain
// number. An infinite operand has no real value, so it leaves the point
// out, while a finite value too large for a double keeps its size here.
class PlotChain {
public:
    // A comparison holds where operand lower minus operand upper is
    // negative, or not positive if it is not strict.
    struct Comparison {
        int lower;
        int upper;
        bool strict;
    };
    struct Sample {
        // The value of each comparison, all with a NaN mantissa where the
        // point is not part of the region for lack of values.
        QVector<ImplicitPlotSampler::WideValue> values;
        // The first error of an operand, from its evaluator.
        QString error;
    };

    // An empty list allows all functions, as for Evaluator.
    explicit PlotChain(const QStringList& allowedFunctions = {});
    ~PlotChain();

    // Takes the operands and relations of the equation, each operand fixed
    // as by the evaluator, and gives each one an evaluator with the symbols
    // of that evaluator, which should already have x and y.
    void setUp(const PlotEquation& equation, Evaluator& evaluator);
    const QVector<Comparison>& comparisons() const { return m_comparisons; }
    // Whether each comparison is strict, for ImplicitPlotSampler::startChain.
    QVector<bool> strict() const;
    // Whether each comparison has the same value at every point, for
    // ImplicitPlotSampler::startChain: where neither operand uses x, y, a
    // user function, whose body could use them, or a random function, or
    // where both operands are the same expression, as in x <= x. Values that
    // only happen to be the same at the points sampled do not count.
    QVector<bool> constant() const;
    qsizetype operandCount() const { return m_operands.size(); }
    // Evaluates each operand once at (x, y), in the working precision of the
    // caller. Returns nothing if an evaluator stopped at the deadline.
    std::optional<Sample> evaluate(double x, double y, QDeadlineTimer deadline);
    // The value of each comparison from the value of each operand.
    QVector<ImplicitPlotSampler::WideValue> values(const QVector<Quantity>& operands) const;

private:
    QStringList m_allowedFunctions;
    QStringList m_operands;
    QVector<Comparison> m_comparisons;
    QVector<bool> m_constant;
    std::vector<std::unique_ptr<Evaluator>> m_evaluators;
};

#endif
