// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTLOGICSAMPLER_H
#define GUI_PLOTLOGICSAMPLER_H

#include "gui/plots/implicitplotsampler.h"
#include "gui/plots/plotlogic.h"

#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QVector>

// Draws conditions joined with and, or, xor and not, such as
// x^2 + y^2 = 4 and (x > 0 or y > 0), in several passes of the implicit
// plot sampler, each spread over steps of at most one evaluation.
//
// Each equation first takes a pass of its own, which traces its curve as for
// that equation alone, with its poles, jumps and domain edges, and finds
// the areas where it is zero all over, as all of x - x = 0, or the strip of
// floor(x) = 0. An equation can so stand for a point, a curve, an area, the
// whole plane or nothing.
//
// The next pass fills the region where the whole expression holds, with
// its boundary, as ImplicitPlotSampler describes for joined conditions:
// dashed where the region leaves the boundary out, and solid where it keeps
// it. Each equation holds where it is zero in its areas, or in the cells
// that they end in, and nowhere else, so that the region reaches as far as
// the area does. Only the boundaries of the region show, so a comparison
// that bounds nothing, as y > 5 in x > 0 or y > 5 where y > 5 lies inside
// x > 0, draws nothing there. The edges of an area are boundaries of the
// region like any other, at a jump too: floor(x) = 0 keeps x = 0, where
// floor(x) is 0, and leaves x = 1 out.
//
// An equation alone takes these passes too, so that it can fill areas and
// draw their edges, such as the disk of ln(4 - x^2 - y^2) =
// ln(4 - x^2 - y^2) with a dashed circle. Its whole curve shows, solid,
// without evaluating it again, and its grids stay inside the view, as for
// a curve.
//
// At each point of the curve of an equation, the expression is evaluated
// twice: with the equation
// holding, as on the curve, and without it, as just beside it. The curve is
// solid where the expression holds on it but not beside it, as for
// x^2 + y^2 = 4 and x > 0, and dashed where it holds beside it but not on
// it, as for the line left out of x^2 + y^2 < 4 and not y = 0. Elsewhere it
// plays no part. Where another comparison changes along the curve, the parts
// end where its value crosses zero between the points of the curve. A
// comparison within a small share of a pixel of zero counts as on its
// boundary, so that a boundary along the curve, as in y = x and y <= x,
// counts as on it there. A boundary of the region along a part of the curve
// that shows is drawn only as that part, which counts the equation too, so
// x^2 + y^2 <= 4 and not x^2 + y^2 = 4 has a dashed circle.
//
// Where the curves of two equations cross, the expression with both holding
// tells whether that point is a solution. It shows as a dot where nothing
// around it is, as for each point of x^2 + y^2 = 4 and y = x, and as an open
// circle where the point is left out of a curve or a region around it, as
// for x^2 + y^2 = 4 and not y = x.
//
// A comparison with an operand without a real value is undefined, and the
// expression follows three-valued logic, as PlotLogic describes. Only
// points where the whole expression is true are solutions, so not never adds
// points without a value, while x < 0 or sqrt(x) > 2 holds for x < 0.
class PlotLogicSampler {
public:
    using Viewport = ImplicitPlotSampler::Viewport;
    // Gives the value of each comparison at (x, y), NaN where it has none,
    // and the sizes of their operands, or nothing if the function stopped.
    using Function = ImplicitPlotSampler::ComparisonFunction;
    // A comparison closer to zero than this, in pixels, lies on its
    // boundary at a point of the curve of an equation.
    static constexpr double onBoundaryPx = 1.0 / 16;

    // Starts the passes for the expression, with comparisons known to be
    // constant or not. For each comparison, sameCurves gives the first
    // equation with the same curve, or the comparison itself.
    void start(const Viewport& view, double cellPx, const PlotLogic& logic, const QVector<bool>& constant = {},
               const QVector<int>& sameCurves = {}, std::optional<bool> polarLinearAxes = std::nullopt,
               bool checkUneven = false);
    // Lowers the number of evaluations the current pass can make.
    void setEvaluationLimit(qsizetype limit);
    bool atEnd() const { return m_phase == Phase::Done; }
    // Evaluates the next point. Returns false if the function stopped.
    bool step(const Function& function);
    // Evaluations of the current pass of the implicit sampler.
    qsizetype evaluations() const { return m_sampler.evaluations(); }
    // As for ImplicitPlotSampler, for any of the passes.
    bool incomplete() const { return m_incomplete; }
    bool overflow() const { return m_overflow; }
    bool limited() const { return m_limited; }
    bool precisionLimited() const { return m_precisionLimited; }
    bool unresolved() const { return m_unresolved; }
    // Solid lines and dots, as contour polylines.
    const QVector<QPointF>& curve() const { return m_curve; }
    QVector<QPointF> takeCurve();
    // Dashed lines and open circles, as contour polylines.
    const QVector<QPointF>& dashedCurve() const { return m_dashedCurve; }
    QVector<QPointF> takeDashedCurve();
    const QVector<QRectF>& areas() const { return m_areas; }
    QVector<QRectF> takeAreas();
    const QVector<QPolygonF>& polygons() const { return m_polygons; }
    QVector<QPolygonF> takePolygons();

private:
    std::optional<bool> m_polarLinearAxes;
    bool m_checkUneven = false;
    enum class Phase { Curve, Region, Classify, Crossings, Done };
    // How a part of the curve of an equation shows.
    enum class Style { None, Solid, Dashed };

    struct Trace {
        int comparison;
        QVector<QPointF> curve;
        // Where the equation is zero all over, as all of x - x = 0, and the
        // size of the cells that those areas end in.
        QVector<QRectF> areas;
        QSizeF cell;
    };

    struct Crossing {
        int first;
        int second;
        QPointF point;
    };

    void collectFlags();
    // Starts the pass of the next curve, or the pass of the region after the
    // last one.
    void startNextCurve();
    // Starts finding the values along the next curve, or the crossings
    // after the last one.
    void startNextClassification();
    // Where each comparison lies at a point with these values. NaN where a
    // value is missing.
    bool statesOf(const QVector<double>& values, QVector<PlotLogic::State>& states) const;
    // Whether the expression holds with the curves of these equations on
    // their own state, and everything else as the states say.
    bool holdsWith(QVector<PlotLogic::State> states, int first, PlotLogic::State firstState, int second = -1,
                   PlotLogic::State secondState = PlotLogic::State::Above) const;
    Style styleOf(const QVector<PlotLogic::State>& states, int curve) const;
    void addPart(const QPointF& a, const QPointF& b, Style style);
    void endPart();
    void classifyCurve(const Trace& trace);
    // Adds the boundary of the region, without the parts along the curves
    // of equations that show, which give those parts their style.
    void addRegionBoundary();
    void findCrossings();
    void classifyCrossing(const Crossing& crossing, const QVector<double>& values);

    ImplicitPlotSampler m_sampler;
    Viewport m_view{};
    double m_cellPx = ImplicitPlotSampler::fineCellPx;
    PlotLogic m_logic;
    QVector<bool> m_constant;
    QVector<int> m_sameCurves;
    // The scale of each comparison, from the first pass.
    QVector<double> m_scales;
    // The equations that draw a curve, and the one being drawn.
    QVector<int> m_equations;
    qsizetype m_equation = 0;
    Phase m_phase = Phase::Done;
    // The points of the curve being classified, and the values of the
    // comparisons at each point found so far.
    QVector<QPointF> m_points;
    QVector<QVector<double>> m_values;
    QVector<Trace> m_traces;
    QVector<Crossing> m_crossings;
    qsizetype m_index = 0;
    // The part being added, and its style.
    Style m_partStyle = Style::None;
    bool m_incomplete = false;
    bool m_overflow = false;
    bool m_limited = false;
    bool m_precisionLimited = false;
    bool m_unresolved = false;
    QVector<QPointF> m_curve;
    QVector<QPointF> m_dashedCurve;
    // The boundary of the region from the first pass.
    QVector<QPointF> m_regionCurve;
    QVector<QPointF> m_regionDashedCurve;
    QVector<QRectF> m_areas;
    QVector<QPolygonF> m_polygons;
};

#endif
