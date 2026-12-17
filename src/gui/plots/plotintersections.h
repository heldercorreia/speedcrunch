// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTINTERSECTIONS_H
#define GUI_PLOTINTERSECTIONS_H

#include "gui/plots/plottrace.h"
#include "gui/plots/plotsampler.h"

namespace PlotIntersections {

// The axes are members too, with these ids. Those of the rows start at zero.
inline constexpr int xAxisId = -1;
inline constexpr int yAxisId = -2;
// The search runs in short slices, so that the window stays responsive. A
// slice must leave the time for one evaluation, or the search gives up.
inline constexpr int sliceMs = 3 * PlotSampler::timeScale;

struct Parameter {
    HNumber value;
    std::optional<HNumber> radius;
    double uncertainty = 0;
};

struct Member {
    int id;
    std::optional<bool> included;
    QVector<Parameter> parameters;
    bool undefinedBoundary = false;
};

struct Point {
    QPointF coordinates;
    HNumber x;
    HNumber y;
    QPointF uncertainty;
    QVector<Member> members;
};

bool samePoint(const Point& a, const Point& b);
// Returns whether the point changed.
bool mergeMembers(Point& point, const Point& other);
bool visible(const PlotTrace::View& view, const Point& point);

struct Curve {
    int id;
    PlotEquation equation;
    // In axis coordinates, before paint-time clipping and simplification.
    QVector<QPointF> samples;
    QVector<QPointF> dashed;
    QVector<double> parameters;
    PlotSampler::UnresolvedIntervals unresolved;
    bool equalityRegion = false;
    std::shared_ptr<const PlotRestriction::Result> restriction;
};

// The lines y = 0 and x = 0, where a linear scale shows them.
enum class Axes { Ignore, Include };

struct Limits {
    // Pairs of rows. Each row can also meet both axes.
    int pairs = 256;
    int segmentsPerCurve = 24000;
    int spatialEntriesPerCurve = 96000;
    int comparisonsPerPair = 180000;
    int evaluationsPerPair = 12000;
    int points = 512;
};

enum class Limit : unsigned {
    Geometry = 1u << 0,
    Candidates = 1u << 1,
    Evaluations = 1u << 2,
    Refinement = 1u << 3,
    Sampling = 1u << 4,
    Points = 1u << 5,
};

struct Notices {
    bool overlap = false;
    bool limited = false;
    bool precision = false;
    unsigned reasons = 0;

    void reached(Limit limit)
    {
        limited = true;
        reasons |= unsigned(limit);
    }
    bool has(Limit limit) const { return (reasons & unsigned(limit)) != 0; }
};

// A search owns the geometry of one sampling generation. Destroy it to
// cancel. Each advance runs on the evaluator's thread in its plot context.
class Search {
public:
    Search(PlotTrace::View view, QVector<Curve> curves, const Evaluator& source,
           QStringList allowedFunctions, char angleUnit, Limits limits = {}, QVector<Point> previous = {},
           Axes axes = Axes::Ignore);
    ~Search();
    bool advance(QDeadlineTimer deadline);
    const QVector<Point>& points() const;
    // Whether the points have changed since the last call.
    bool takeChanges();
    Notices notices() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace PlotIntersections

#endif
