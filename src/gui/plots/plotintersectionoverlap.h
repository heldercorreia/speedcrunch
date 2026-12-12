// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTINTERSECTIONOVERLAP_H
#define GUI_PLOTINTERSECTIONOVERLAP_H

#include "math/hmath.h"

#include <QVector>

#include <optional>
#include <utility>

namespace PlotIntersections {

struct Point;

// A piece of two parameterized curves where evaluations in calculator
// precision agree, from its one end to the other. The parameters of the
// first curve ascend. Those of the second descend if it goes the other way.
struct SharedArc {
    std::pair<HNumber, HNumber> first;
    std::pair<HNumber, HNumber> second;
};

// What one search has verified about the overlap of one pair of curves. It
// says nothing about the parameters between or beyond its arcs, and ends
// with the search, so it never outlives its curves, view or samples.
class Overlaps {
public:
    Overlaps(int firstId, int secondId);

    void add(const SharedArc& arc);
    // Whether the arcs hold all of an interval of the first curve.
    bool covers(double first, double last) const;
    // Whether a point of these two curves alone is on an arc. The curves
    // meet all along there, so the point does not stand on its own.
    bool contains(const Point& point) const;
    // Where the second curve would be at a parameter of the first, if an
    // arc nearby went on in the same way. A place to start looking, which
    // does not say that the curves overlap there.
    std::optional<HNumber> expected(const HNumber& parameter) const;

private:
    // Disjoint and ascending. Adjacent windows have an end in common, so
    // a long arc stays one interval.
    using Intervals = QVector<std::pair<double, double>>;

    static void join(Intervals& intervals, std::pair<double, double> added);

    int m_ids[2];
    Intervals m_intervals[2];
    // The latest few, enough to follow a curve that goes around again.
    static constexpr qsizetype maxArcs = 16;
    QVector<std::pair<double, SharedArc>> m_arcs;
};

} // namespace PlotIntersections

#endif
