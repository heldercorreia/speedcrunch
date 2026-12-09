// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PARAMETRICPLOTSAMPLER_H
#define GUI_PARAMETRICPLOTSAMPLER_H

#include "gui/plotparametric.h"
#include "gui/plotsampler.h"

#include <QPointF>
#include <QVector>

#include <functional>
#include <limits>
#include <optional>

// Samples a parametric curve over the interval of its parameter for a plot
// view. Each step evaluates at most one value of t, so the caller can spread
// the work over several event loop passes.
//
// Unlike a function of x, a curve is sampled over its parameter, never over
// the visible range: the view only decides where the curve needs more
// samples. The samples start on a grid of the interval, which is slightly
// irregular, so that a curve whose period matches the grid cannot collapse
// into a few points. The grid is the same for every view, so a caller that
// keeps values by t reuses all of them after a pan, a zoom or a resize.
//
// The sampler then splits the intervals between neighboring samples, all of
// them one level at a time, so that a pass that runs out of samples still has
// the same detail everywhere. It splits an interval of the visible part of
// the curve where the middle sample lies more than half a pixel from the line
// between its ends, where that line is long on screen, and where nearly all
// of the change lies in one half, as at a jump. A line that keeps its length
// on screen while the interval of t shrinks crosses a jump or a pole, so no
// line joins its ends. It follows the edges of the domain, where the curve
// stops having points, until they leave the view or stop moving. None of
// this can guarantee that it finds every detail between two samples, but the
// grid is dense enough for loops, cusps and many repeated turns.
//
// Coordinates are transformed, as the samplers of the other expressions take
// them. A NaN coordinate marks a value of t without a point that the axes can
// show, and an infinite one a point far past the view.
class ParametricPlotSampler {
public:
    using Viewport = PlotSampler::Viewport;
    using Domain = PlotParametric::Domain;
    // Gives the point of the curve at t. Returns no value to stop sampling,
    // for example after a time limit.
    using Function = std::function<std::optional<QPointF>(double t)>;

    struct Endpoint {
        QPointF point;
        bool included = true;
    };
    struct Sample {
        double t;
        QPointF point;
        // No line joins this sample to the next one, across a jump or a pole.
        bool breakAfter = false;
    };

    static constexpr int defaultGridIntervals = 1024;
    // At most this many values of t for one pass, the grid included.
    static constexpr qsizetype defaultMaxSamples = 64 * 1024;

    void start(const Viewport& view, const Domain& domain, int gridIntervals = defaultGridIntervals,
               qsizetype maxSamples = defaultMaxSamples);
    bool atEnd() const { return m_phase == Phase::Done; }
    // Evaluates the next value of t. Returns false if the function stopped.
    bool step(const Function& function);

    // The curve as polylines in the order of t, each followed by a point with
    // NaN coordinates, as PlotCanvas draws a contour. A polyline with a
    // single point draws a dot. Before the end, the part sampled so far.
    QVector<QPointF> curve() const;
    // The values of t sampled so far, in order, with their points.
    QVector<Sample> samples() const;
    // The points at the ends of the interval, where the curve has them.
    std::optional<Endpoint> startPoint() const;
    std::optional<Endpoint> endPoint() const;
    // Some intervals still needed samples when the pass ran out of them.
    bool limited() const { return m_limited; }
    // Some intervals needed samples where no double lies between their ends.
    bool precisionLimited() const { return m_precisionLimited; }
    qsizetype evaluations() const { return m_evaluations; }

private:
    enum class Phase { Grid, Refine, Done };
    // What happens between a sample and the next one.
    struct Gap {
        // Evaluate the middle of this interval on the next level.
        bool active = false;
        // No line joins the two samples.
        bool broken = false;
        int depth = 0;
        // How many levels in a row the line between the ends has kept its
        // length on screen, as across a jump.
        int stagnant = 0;
        // The length of that line in pixels, inside the view.
        double chord = std::numeric_limits<double>::quiet_NaN();
        // How far the defined end of a domain edge moved, in pixels, the
        // last time it moved. NaN until known.
        double edgeMovement = std::numeric_limits<double>::quiet_NaN();
    };
    struct Node {
        double t;
        QPointF point;
        // In pixels of the graph, kept finite for huge values.
        QPointF pixel;
        bool defined;
        Gap gap;
    };

    Node node(double t, const QPointF& point) const;
    double gridValue(int index) const;
    bool visible(const QPointF& pixel) const;
    bool visible(const QPointF& a, const QPointF& b) const;
    double clippedLength(QPointF a, QPointF b) const;
    // The state of an interval between two samples that has not been split.
    Gap freshGap(const Node& left, const Node& right, int depth) const;
    void split(const Node& left, const Node& middle, const Node& right, Gap& leftGap, Gap& rightGap) const;
    // Decides about an interval that needs samples it cannot get: because no
    // double lies between its ends or it is deep enough, or else because the
    // pass is out of samples.
    void settle(Gap& gap, bool bothDefined, bool precision);
    void finishGrid();
    void finishLevel();
    // The samples of the pass so far, in order.
    QVector<Node> nodes() const;

    Viewport m_view{};
    Domain m_domain{};
    Phase m_phase = Phase::Done;
    int m_gridIntervals = defaultGridIntervals;
    int m_gridIndex = 0;
    qsizetype m_maxSamples = defaultMaxSamples;
    // The samples of this level, and the next level built from them. All
    // samples before m_nodes[m_index] are already in m_next.
    QVector<Node> m_nodes;
    QVector<Node> m_next;
    qsizetype m_index = 0;
    bool m_nextActive = false;
    qsizetype m_evaluations = 0;
    bool m_limited = false;
    bool m_precisionLimited = false;
};

#endif
