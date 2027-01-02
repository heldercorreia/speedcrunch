// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTCHAIN_H
#define GUI_PLOTCHAIN_H

#include "core/evaluator/evaluationerror.h"
#include "base/anglemode.h"
#include "gui/plots/implicitplotsampler.h"
#include "gui/plots/plotpolar.h"
#include "math/quantity.h"

#include <QDeadlineTimer>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>
#include <tuple>
#include <vector>

class Evaluator;
class Quantity;
struct PlotEquation;

// Evaluates the relations of a plot row in x and y for the implicit plot
// sampler: one equation or inequality, whose comparison gives F, an
// inequality chain, such as 0 < x <= y < 2, or all the comparisons of
// conditions joined with and, or, xor or not. A chain holds where each
// comparison of an operand with the next one holds, as in (0 < x) and
// (x <= y) and (y < 2), whatever the direction of each relation. Each
// comparison gives lower - upper, with the sides of > and >= swapped, so
// that an inequality holds where that value is negative, or not positive
// for <= and >=. The sampler combines the values of a chain, as
// ImplicitPlotSampler describes.
//
// Each operand has its own evaluator, which keeps its compiled expression,
// so each one is evaluated once for each point. A comparison has a value
// only where both of its operands have a real value on their own, so sides
// such as sqrt(x) and sqrt(x), whose values are not real for x < 0, never
// cancel there, and only where its difference is a plain number. An
// infinite operand has no real value, while a finite value too large for a
// double keeps its size here. A comparison without a value is undefined,
// and the others keep their values, so that joined conditions can follow
// three-valued logic (see PlotLogic). A chain holds only where all of its
// comparisons hold, so it needs every operand anyway. Each comparison also
// gives the size of its larger operand, which tells the sampler whether it
// has no value at the edge of its domain.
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
        // The value of each comparison, with a NaN mantissa where an
        // operand of that comparison has no real value.
        QVector<ImplicitPlotSampler::WideValue> values;
        // The size of the larger operand of each comparison, infinite past
        // the range of a double, and NaN where the comparison has no value.
        // Empty unless asked for.
        QVector<double> sizes;
        // The first error of an operand, from its evaluator.
        EvaluationError error;
        bool invalidExpression = false;
    };

    // An empty list allows all functions, as for Evaluator.
    explicit PlotChain(const QStringList& allowedFunctions = {});
    ~PlotChain();

    // Takes the operands and relations of the equation, each operand fixed
    // as by the evaluator, and gives each one an evaluator with the symbols
    // of that evaluator, which should already have x and y.
    void setUp(const PlotEquation& equation, Evaluator& evaluator, char angleUnit = AngleMode::Radian);
    const QVector<Comparison>& comparisons() const { return m_comparisons; }
    // Whether each comparison is strict, for ImplicitPlotSampler::startChain.
    QVector<bool> strict() const;
    // Whether each comparison has the same value at every point, for
    // ImplicitPlotSampler::startChain: where neither operand uses x, y, a
    // user function, whose body could use them, or a random function, or
    // where both operands are the same expression, as in x <= x. Values that
    // only happen to be the same at the points sampled do not count.
    QVector<bool> constant() const;
    // For each comparison, the first equation with the same two sides, in
    // either order, so that each curve is drawn once. Itself for the first
    // one, and for every inequality.
    const QVector<int>& sameCurves() const { return m_sameCurves; }
    qsizetype operandCount() const { return m_operands.size(); }
    bool usesPolarRadius() const { return m_usesRadius; }
    bool usesPolarAngle() const { return m_usesAngle; }
    // For r < f(θ) and r <= f(θ), including a constant bound, the upper
    // operand supplies the extent along a ray.
    bool hasRadialBound() const { return m_radialBound >= 0; }
    std::optional<double> radialBoundAt(double turn, QDeadlineTimer deadline, HNumber* precise = nullptr);
    // Whether each comparison of a polar region compares r alone with
    // something that does not use r, or does not use r at all, so that the
    // values along a ray tell where on it the conditions hold.
    bool hasReach() const { return m_hasReach; }
    // The evaluations that a ray takes.
    qsizetype reachCost() const;
    // Where the conditions hold along a ray, without the origin.
    struct Reach {
        bool holds = false;
        bool invalidExpression = false;
        // The closest and the farthest place that holds, or the edge of a
        // part that does, where farthest can be infinite.
        double nearest = 0;
        double farthest = 0;
        // The states of the comparisons that do not use r.
        QVector<PlotLogic::State> angular;
    };
    // The reach along the ray at this share of a full turn, or nothing if an
    // evaluator stopped at the deadline.
    std::optional<Reach> reachAt(double turn, const PlotLogic& logic, QDeadlineTimer deadline);
    // Evaluates the operands at polar coordinates, with the angle as a share
    // of a full turn.
    std::optional<Sample> evaluateAt(double turn, double radius, QDeadlineTimer deadline, bool withSizes = false);
    // Evaluates each operand once at (x, y), in the working precision of the
    // caller, with the sizes of the operands if asked for. Returns nothing
    // if an evaluator stopped at the deadline.
    std::optional<Sample> evaluate(double x, double y, QDeadlineTimer deadline, bool withSizes = false);
    std::optional<Sample> evaluate(const HNumber& x, const HNumber& y, QDeadlineTimer deadline,
                                   bool withSizes = false);
    // The value of each comparison from the value of each operand.
    QVector<ImplicitPlotSampler::WideValue> values(const QVector<Quantity>& operands) const;
    // The size of the larger operand of each comparison.
    QVector<double> sizes(const QVector<Quantity>& operands) const;
    // The unscaled comparison for a parameter boundary. The same real and
    // dimension checks apply as for the implicit sampler.
    static std::optional<HNumber> difference(const Quantity& lower, const Quantity& upper);

private:
    friend class TestPolarPlot;
    enum Coordinate : unsigned { Radius = 1, Theta = 2, AsciiTheta = 4 };
    struct Operand {
        unsigned coordinates = 0;
        unsigned direct = 0;
        qsizetype duplicate = -1;
        bool fixed = false;
        bool repeatable = true;
        std::optional<Quantity> value;
    };
    struct AxisValue {
        HNumber coordinate;
        HNumber square;
    };
    using Context = std::tuple<int, char, char, bool, char, char, char>;
    void updateContext();
    AxisValue axisValue(double coordinate, QHash<double, AxisValue>& cache);
    HNumber angleAt(double turn) const;
    // The value of each operand at the point, or nothing if an evaluator
    // stopped at the deadline.
    std::optional<QVector<Quantity>> polarOperands(const PlotPolar::Coordinates& point, QDeadlineTimer deadline,
                                                   EvaluationError& error, bool& invalid);
    std::optional<Sample> evaluatePolar(const PlotPolar::Coordinates& point, QDeadlineTimer deadline, bool withSizes);

    QStringList m_allowedFunctions;
    QStringList m_operands;
    QVector<Comparison> m_comparisons;
    QVector<bool> m_constant;
    QVector<int> m_sameCurves;
    std::vector<std::unique_ptr<Evaluator>> m_evaluators;
    QVector<Operand> m_polarOperands;
    QHash<double, AxisValue> m_xValues;
    QHash<double, AxisValue> m_yValues;
    std::optional<Context> m_context;
    unsigned m_bindings = 0;
    qsizetype m_radialBound = -1;
    char m_angleUnit = AngleMode::Radian;
    bool m_polarRegion = false;
    bool m_usesRadius = false;
    bool m_usesAngle = false;
    bool m_hasReach = false;
};

#endif
