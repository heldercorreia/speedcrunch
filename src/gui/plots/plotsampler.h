// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTSAMPLER_H
#define GUI_PLOTSAMPLER_H

#include <QPointF>
#include <QVector>

#include <functional>
#include <limits>
#include <optional>
#include <utility>

class Quantity;

// Samples a curve for a plot view. Each step evaluates at most one point, so
// the caller can spread the work over several event loop passes.
//
// The samples start on a grid tied to the X axis, so panning and zooming by
// powers of two reuse earlier values. Intervals wider than half a pixel are
// split where the line between their samples would miss the curve by more
// than half a pixel. Poles are followed until both branches leave the view,
// jumps until the gap is far narrower than a pixel, and domain edges until
// the curve stops moving on screen or leaves the view. All of this happens
// only where it shows, within a fixed number of evaluations per pass.
//
// The result keeps every value as the function gave it. A NaN in the result
// separates two parts of the curve that must not be joined.
class PlotSampler {
public:
    struct Viewport {
        double xMin;
        double xMax;
        double yMin;
        double yMax;
        // Size of the graph area in pixels.
        double width;
        double height;
        // A scale can require more space between samples than the spacing
        // of the transformed double values alone.
        double xResolution = 0;
        double yResolution = 0;

        double xPixels(double distance) const { return (distance / (xMax - xMin)) * width; }
        double yPixels(double distance) const { return (distance / (yMax - yMin)) * height; }
    };

    // Gives a finite value, an infinity for a real value beyond the double
    // range, or NaN where the function has no real value. Returns no value to
    // stop sampling, for example after a time limit.
    using Function = std::function<std::optional<double>(double x)>;

    // The grid has at least this many intervals across the view, and fewer
    // than twice as many. That gives more than one sample per pixel in most
    // views.
    static constexpr int minGridIntervals = 768;
    static constexpr int workingPrecision = 32;
    // The time limits of plots suit an optimized build. A Debug build does
    // the same work about four times slower, so it gets that much more time,
    // and plots the same.
#ifdef QT_DEBUG
    static constexpr int timeScale = 4;
#else
    static constexpr int timeScale = 1;
#endif
    // Largest power of two that fits the given number of steps in the
    // span, or the next power of two above the minimum step if needed.
    static double gridStepFor(double span, int intervals = minGridIntervals, double minimumStep = 0);
    static double coordinateSpacing(double minimum, double maximum);
    // Converts an evaluator result to the value the sampler expects.
    static double valueOf(const Quantity& result);

    // refineCurves adds samples where the curve bends. Without it, only
    // poles, jumps and domain edges get extra samples.
    void start(const Viewport& view, double gridStep, bool refineCurves);
    bool atEnd() const;
    // Evaluates the next point. Returns false if the function stopped.
    bool step(const Function& function);

    double gridStep() const { return m_step; }
    const QVector<QPointF>& samples() const { return m_samples; }
    QVector<QPointF> takeSamples();
    // Intervals drawn with the best samples found when a refinement could
    // not finish. Consumers that need validated chords skip these ranges.
    using UnresolvedIntervals = QVector<std::pair<double, double>>;
    UnresolvedIntervals takeUnresolvedIntervals();
    qsizetype evaluations() const { return m_evaluations; }

    // Extra evaluations a pass can make for each grid interval, on average.
    // A coarse grid gets as many as the finest one, because it has the same
    // poles and jumps.
    static constexpr int averageRefinements = 8;
    // The most evaluations a pass with this many grid intervals can make.
    static constexpr qsizetype maxEvaluations(qsizetype gridIntervals)
    {
        return 2 * gridIntervals + 1
            + averageRefinements * (gridIntervals > minGridIntervals ? gridIntervals : minGridIntervals);
    }

private:
    struct Interval {
        QPointF left;
        QPointF right;
        // Pixel change across the interval this one was split from, if that
        // looked like a jump. NaN otherwise.
        double jumpChange;
        // How far the defined end of a domain edge moved, in pixels, the
        // last time it moved. NaN until known.
        double edgeMovement;
        int depth;
        // The ends already show all that this interval can.
        bool settled = false;
    };

    double screenX(double x) const;
    double screenY(double y) const;
    bool visible(double screenY) const;
    bool canSplit(const Interval& interval) const;
    void append(const QPointF& point);
    void appendBreak(double x);
    void appendWithBreak(const QPointF& left, const QPointF& middle, const QPointF& right,
                         bool middleOnLeft);
    void split(const Interval& interval, const QPointF& middle, double jumpChange,
               double leftMovement = std::numeric_limits<double>::quiet_NaN(),
               double rightMovement = std::numeric_limits<double>::quiet_NaN(),
               bool settleDefinedSide = false);
    void skip(const Interval& interval);
    bool process(const Interval& interval, const Function& function);

    Viewport m_view{};
    double m_step = 0;
    double m_index = 0;
    double m_lastIndex = 0;
    bool m_refineCurves = true;
    bool m_started = false;
    QPointF m_gridLeft;
    QVector<Interval> m_pending;
    QVector<QPointF> m_samples;
    UnresolvedIntervals m_unresolved;
    qsizetype m_evaluations = 0;
    qsizetype m_refinementBudget = 0;
    int m_intervalEvaluations = 0;
};

#endif
