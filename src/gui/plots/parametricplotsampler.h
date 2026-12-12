// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PARAMETRICPLOTSAMPLER_H
#define GUI_PARAMETRICPLOTSAMPLER_H

#include "gui/plots/plotparametric.h"
#include "gui/plots/plotsampler.h"

#include <QPointF>
#include <QVector>

#include <functional>
#include <limits>
#include <optional>
#include <vector>

// Samples a parametric curve over the interval of its parameter for a plot
// view. Each step evaluates at most one value of t, so the caller can spread
// the work over several event loop passes.
//
// Unlike a function of x, a curve is sampled over its parameter, never over
// the visible range: the view only decides where the curve needs more
// samples. The samples start on a grid of the interval, which is slightly
// irregular, so that a curve whose period matches the grid cannot collapse
// into a few points. Each interval between two samples is split near its
// middle, at a place that depends only on its ends, so that splitting again
// and again cannot fall in step with a curve either. The values of t are
// the same for every view, so a caller that keeps values by t reuses them
// after a pan, a zoom or a resize.
//
// A line joins two samples only where the test of the interval they came
// from passed: its inner sample lies within half a pixel of the line between
// its ends, does not run past them and back, and has not left nearly all of
// the change to one half, as at a jump. A single inner sample vouches only
// for a short line: the halves of a long one need tests of their own. An
// interval that fails is split again. One that cannot be split, because the
// pass is out of samples, deep enough or at the precision of doubles, gets
// no line, however close together its ends lie: between them the curve is
// unknown, and a line could cross places that the curve never reaches. A
// line that keeps its length on screen while the interval of t shrinks as
// far as it can crosses a jump or a pole, and gets no line either.
//
// An interval whose inner sample strays far for its size, as across many
// turns, looks rough: the curve between its samples may reach any place
// that it reaches elsewhere, and its parts stay rough for a few levels.
// Their halves get tests even where their own samples lie off the view, and
// a test that passes among them needs one more level to confirm that the
// samples did not fall into line by chance.
//
// The intervals of the grid get their inner sample first, so every part of
// the interval of t gets a look. After that, the sampler splits first the
// intervals that need the fewest further levels to pass, as estimated from
// their depth and their size on screen. An interval that keeps its size
// level after level, as where a curve turns around without end, falls
// further behind each time, so a pass that runs out of samples has followed
// all of the curve that it could follow cheaply, instead of a little of
// everything.
//
// It follows the edges of the domain, where the curve stops having points,
// until they leave the view or stop moving. None of this can guarantee that
// it finds every detail between two samples, but it does not draw a line
// that no test vouched for.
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
        // No line joins this sample to the next one: across a jump or a
        // pole, or where the curve between them is unknown.
        bool breakAfter = false;
        // The line is missing because the pass could not follow the curve
        // between the two samples, within its limits or the view.
        bool unresolved = false;
        bool clipped = false;
    };

    // Lines closer than this many pixels to the curve look the same as the
    // curve.
    static constexpr double tolerance = 0.5;
    static constexpr int defaultGridIntervals = 1024;
    // At most this many values of t for one pass, the grid included.
    static constexpr qsizetype defaultMaxSamples = 64 * 1024;
    // Levels of splitting below the grid.
    static constexpr int defaultMaxDepth = 64;

    struct Limits {
        int gridIntervals = defaultGridIntervals;
        qsizetype maxSamples = defaultMaxSamples;
        int maxDepth = defaultMaxDepth;
        // Intervals of t this short or shorter are not split, as if no
        // double lay between their ends.
        double minInterval = 0;
        // A radial envelope bounds fill along each ray. Check interpolation
        // at the actual parameter and keep the whole outline, including
        // points outside the view whose rays can still cross it.
        bool radialEnvelope = false;
        // A circle enclosing the whole view, used to cap far-away rays.
        double radialClip = 0;
        // A circle inside which nothing of the view lies. Rays that end in
        // it need no more detail. Zero if the view holds the origin.
        double radialNear = 0;
        // Rays this much of t apart or less lie within a small part of a
        // pixel of each other. Between them, the line along the rays can be
        // as long as it needs to be.
        double closeRays = 0;
    };

    void start(const Viewport& view, const Domain& domain);
    void start(const Viewport& view, const Domain& domain, const Limits& limits);
    // Sample the accepted parts of a parameter domain in one pass. Each
    // piece starts a new polyline even if the two ends lie at the same point.
    void startRestricted(const Viewport& view, double searchHalfWidth, const QVector<Domain>& pieces,
                         const Limits& limits);
    bool atEnd() const { return m_phase == Phase::Done; }
    // Evaluates the next value of t. Returns false if the function stopped.
    bool step(const Function& function);

    // The curve as polylines in the order of t, each followed by a point with
    // NaN coordinates, as PlotCanvas draws a contour. A polyline with a
    // single point draws a dot. Before the end, the part sampled so far.
    // parameters, when supplied, gets the t of each point and NaN at breaks.
    QVector<QPointF> curve(QVector<double>* parameters = nullptr) const;
    // The values of t sampled so far, in order, with their points.
    QVector<Sample> samples() const;
    // The points at the ends of the interval, where the curve has them.
    std::optional<Endpoint> startPoint() const;
    std::optional<Endpoint> endPoint() const;
    // Some visible intervals still needed samples when the pass ran out of
    // them or reached its deepest level.
    bool limited() const { return m_limited; }
    // Some visible intervals needed samples where no double lies between
    // their ends.
    bool precisionLimited() const { return m_precisionLimited; }
    qsizetype evaluations() const { return m_evaluations; }

private:
    enum class Phase { Grid, Refine, Done };
    enum class Limit { Samples, Depth, Precision };
    // What happens between a sample and the next one.
    struct Gap {
        // Waiting for its inner sample.
        bool active = false;
        // No line joins the two samples, across a jump or a pole.
        bool broken = false;
        // The test of the interval that this one came from passed, so a
        // line can join its ends.
        bool validated = false;
        int depth = 0;
        // How many levels in a row the line between the ends has kept its
        // length on screen, as across a jump.
        int stagnant = 0;
        // The length of that line in pixels, inside the view.
        double chord = std::numeric_limits<double>::quiet_NaN();
        // How far the curve between the samples may stray from that line,
        // in pixels: as far as the inner sample of the interval it came
        // from did from its line.
        double reach = 0;
        // For how many more levels the curve between the samples may stray
        // anywhere, after an interval it came from looked rough.
        int rough = 0;
        // The length on screen of the line across the interval it came from.
        double parentLength = 0;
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
        // So far from the view that the pixel had to move closer, so it
        // cannot stand for the point in a test.
        bool far = false;
        double radius = 0;
        Gap gap;
        // The node with the next value of t, or -1 for the last one.
        qsizetype next = -1;
    };
    // An interval waiting for its inner sample, by the node at its start.
    struct Pending {
        double priority;
        double t;
        qsizetype node;
    };

    Node node(double t, const QPointF& point) const;
    double gridValue(int index) const;
    bool visible(const QPointF& pixel) const;
    // Whether the box around a and b, grown by a margin, meets the view.
    bool visible(const QPointF& a, const QPointF& b, double margin = 0) const;
    double clippedLength(QPointF a, QPointF b) const;
    // The state of an interval between two samples that has not been split.
    Gap freshGap(const Node& left, const Node& right, int depth) const;
    // Decides about the halves of an interval after its inner sample.
    // Returns whether the interval looked rough.
    bool split(const Node& left, const Node& middle, const Node& right, Gap& leftGap, Gap& rightGap) const;
    // Grows the box around the points sampled so far.
    void include(const Node& sample);
    // Whether the curve may reach the view, as far as its samples tell.
    bool curveVisible() const;
    // Queues the interval that starts at this node, if it waits for a sample.
    void schedule(qsizetype index);
    // Decides about an interval that needs samples it cannot get.
    void settle(qsizetype index, Limit limit);
    void finishGrid();
    // Whether a line joins this node to the next one.
    bool joined(const Node& left) const;
    // Whether the curve between this node and the next one is unknown.
    bool unresolved(const Node& left) const;

    Viewport m_view{};
    Domain m_domain{};
    Limits m_limits{};
    Phase m_phase = Phase::Done;
    int m_gridIndex = 0;
    struct Grid {
        Domain domain;
        int intervals;
    };
    QVector<Grid> m_grids;
    qsizetype m_grid = 0;
    // All samples in the order they were taken, linked in the order of t.
    // The first one has the lowest value of t, and the last one of the grid
    // the highest.
    QVector<Node> m_nodes;
    qsizetype m_last = -1;
    // The box around all points sampled so far, in pixels.
    QPointF m_low;
    QPointF m_high;
    // A heap of the intervals that wait for a sample, the most urgent first.
    std::vector<Pending> m_pending;
    qsizetype m_evaluations = 0;
    // The last interval of the grid tested looked rough. The grid gets its
    // tests in the order of t, so this is the one before.
    bool m_roughBefore = false;
    bool m_limited = false;
    bool m_precisionLimited = false;
};

#endif
