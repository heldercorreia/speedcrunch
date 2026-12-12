// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTINTERSECTIONGEOMETRY_H
#define GUI_PLOTINTERSECTIONGEOMETRY_H

#include "gui/plots/plotintersections.h"

#include <QHash>

namespace PlotIntersections {

// The samplers allow about half a pixel of chord error per curve. Implicit
// contours use cells up to one pixel wide. Allow for both curves' errors.
inline constexpr double candidateMargin = 1.5;
// How far a run of short chords can be from the line between its ends.
inline constexpr double straightness = 0.15;

inline bool sameCoordinates(const QPointF& a, const QPointF& b)
{
    return a.x() == b.x() && a.y() == b.y();
}

struct ChordEnd {
    QPointF point;
    double parameter;
};

struct Segment {
    QPointF a;
    QPointF b;
    QRectF bounds;
    double first;
    double last;
    bool excluded;
    std::optional<double> before;
    std::optional<double> after;
    // Intermediate knots of a short, nearly straight run. Keep these for
    // scalar refinement and final distance checks.
    QVector<ChordEnd> knots = {};

    QVector<Segment> chords() const;
};

double distance(const QPointF& point, const Segment& segment);
bool parallel(const Segment& a, const Segment& b);

struct Approach {
    double first;
    double second;
    double distance;
};

Approach closest(const Segment& a, const Segment& b);

class Geometry {
public:
    bool indexNext(const Curve& curve, const PlotTrace::View& view, const Limits& limits, Notices& notices);
    QVector<int> near(const Segment& segment, int& comparisons, Notices& notices) const;
    // Splits nearby indices into what one numerical search can cover. The
    // pieces of a curve that go along the segment, one after another, form
    // a single run. Any other segment stands alone.
    QVector<QVector<int>> runs(const Segment& segment, const QVector<int>& nearby) const;
    // The chords of a segment that are close enough to one of those nearby,
    // the closest ones first.
    QVector<Segment> chordsNear(const Segment& segment, const QVector<int>& nearby) const;
    const Segment& at(int index) const { return m_segments.at(index); }
    int size() const { return int(m_segments.size()); }

private:
    bool flush(const Limits& limits, Notices& notices);
    bool append(Segment segment, const Limits& limits, Notices& notices);

    std::optional<Segment> m_pending;
    QVector<Segment> m_segments;
    QHash<QPoint, QVector<int>> m_cells;
    qsizetype m_next = 0;
    qsizetype m_unresolved = 0;
    int m_entries = 0;
    bool m_excluded = false;
};

} // namespace PlotIntersections

#endif
