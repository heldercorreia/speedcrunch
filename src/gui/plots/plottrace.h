// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTTRACE_H
#define GUI_PLOTTRACE_H

#include "gui/plots/implicitplotsampler.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotrestriction.h"
#include "gui/plots/plottransform.h"
#include "math/hmath.h"

#include <QDeadlineTimer>
#include <QVector>

#include <memory>
#include <optional>

class Evaluator;
class PlotChain;
class PlotParametricCurve;

namespace PlotTrace {

inline constexpr double hitRadius = 10;
inline constexpr double followRadius = 28;
inline constexpr int updateTimeMs = 14;

struct View {
    PlotRange range;
    QRectF graph;
    PlotScales scales;

    PlotTransform transform() const { return {range, graph}; }
    QPointF coordinates(const QPointF& screen) const;
    QPointF screen(const QPointF& coordinates) const;
};

// The same polylines the canvas draws, before its paint-time simplification.
// NaNs separate runs. Parameters correspond to samples, including breaks.
struct Geometry {
    int id;
    quint64 revision;
    PlotEquation::Kind kind;
    const QVector<QPointF>& samples;
    const QVector<QPointF>& dashed;
    const QVector<double>& parameters;
    const PlotRestriction::Result* restriction = nullptr;

    const QVector<QPointF>& points(bool excluded) const { return excluded ? dashed : samples; }
};

struct Hit {
    qsizetype first;
    qsizetype last;
    qsizetype run;
    double fraction;
    QPointF screen;
    double distance;
    bool excluded;
};

struct Result {
    int id;
    quint64 revision;
    PlotEquation::Kind kind;
    Hit hit;
    QPointF coordinates;
    HNumber x;
    HNumber y;
    std::optional<double> parameter;
    std::optional<HNumber> radius;
    std::optional<bool> boundaryIncluded;
    std::optional<HNumber> polarAngle;
    // Resolution of the numerical search, in logical pixels and in t.
    double pixelError = 0;
    double parameterError = 0;
    QPointF coordinateError = {};
    std::optional<HNumber> preciseParameter;
};

// On a function, atPointerX limits hits to a segment spanning the pointer's
// X coordinate. The caller uses this after selection, even beside a gap.
std::optional<Hit> nearest(const Geometry& curve, const View& view, const QPointF& pointer, double radius,
                           const Result* previous = nullptr, bool atPointerX = false);
std::optional<Hit> atParameter(const Geometry& curve, const View& view, double value);
std::optional<Hit> advance(const Geometry& curve, const View& view, const Hit& from, double pixels);

// Keeps the original expressions compiled across trace updates. Uses the
// plot evaluators with their own scratch variables, even during sampling.
class Expression {
public:
    Expression(const PlotEquation& equation, const Evaluator& source, const QStringList& allowedFunctions,
               char angleUnit);
    ~Expression();

    // A pointer asks for the closest evaluated point in the local interval.
    // Without one, evaluate at the location supplied by navigation.
    std::optional<Result> refine(const Geometry& curve, const View& view, Hit hit,
                                 QDeadlineTimer deadline, std::optional<QPointF> pointer = std::nullopt);

    struct Point {
        QPointF coordinates;
        PlotParametricCurve::Numbers numbers;
    };
    using Field = QVector<ImplicitPlotSampler::WideValue>;
    std::optional<Point> evaluateFunction(const HNumber& x, QDeadlineTimer deadline);
    std::optional<Point> evaluateParametric(const HNumber& parameter, QDeadlineTimer deadline);
    std::optional<Field> evaluateImplicit(const HNumber& x, const HNumber& y, QDeadlineTimer deadline);
    qsizetype comparisonCount() const { return m_constant.size(); }
    bool constantComparison(qsizetype index) const { return m_constant.at(index); }
    bool angularCutComparison(qsizetype index) const { return m_angularCut && index == m_constant.size() - 1; }
    // Checks whether the positive X axis is an actual boundary at x and
    // returns the membership at θ = 0 if it is.
    std::optional<PlotLogic::Truth> angularCutAt(const HNumber& x, QDeadlineTimer deadline);
    bool hasBoundary() const { return m_boundary; }
    // Returns inclusion only when putting the active comparison on the
    // boundary can change the truth of the whole condition.
    PlotLogic::Truth regionAt(const Field& values) const;
    std::optional<bool> boundaryAt(const Field& values, qsizetype comparison) const;

private:
    std::optional<Result> function(const Geometry& curve, const View& view, Hit hit, QDeadlineTimer deadline,
                                   std::optional<QPointF> pointer);
    std::optional<Result> parametric(const Geometry& curve, const View& view, Hit hit, QDeadlineTimer deadline,
                                     std::optional<QPointF> pointer);
    std::optional<Result> implicit(const Geometry& curve, const View& view, Hit hit, QDeadlineTimer deadline);

    std::unique_ptr<Evaluator> m_function;
    std::unique_ptr<PlotParametricCurve> m_parametric;
    std::unique_ptr<PlotChain> m_implicit;
    PlotLogic m_logic;
    QVector<bool> m_constant;
    bool m_boundary = false;
    bool m_angularCut = false;
    char m_angleUnit;
};

HNumber number(double value);
QString formatNumber(const HNumber& value, double uncertainty = 0);
// The same for an angle from zero to below a full turn, in the angle unit,
// which never shows as a full turn.
QString formatAngle(const HNumber& value, char angleUnit, double uncertainty = 0);
QString copyNumber(const HNumber& value);

} // namespace PlotTrace

#endif
