// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTINTERSECTIONREFINEMENT_H
#define GUI_PLOTINTERSECTIONREFINEMENT_H

#include "gui/plotintersectiongeometry.h"

namespace PlotIntersections {

struct Model {
    const Curve& curve;
    PlotTrace::Expression& expression;
    PlotParametric::Domain domain;
    std::array<HNumber, 2> bounds;

    bool implicit() const { return curve.equation.kind == PlotEquation::Kind::Implicit; }
    HNumber parameter(double value) const;
};

struct Refined {
    QVector<Point> points;
    bool overlap = false;
    bool precision = false;
    bool limited = false;
};

// One local search. Probe values are kept when a slice yields, so the
// numerical search can resume without repeating expensive evaluations.
class Refinement {
public:
    Refinement();
    ~Refinement();
    qsizetype completedChords() const;
    std::optional<Refined> advance(const PlotTrace::View& view, const Model& a, const Segment& segment,
                                   const Model& b, const Geometry& geometry, const QVector<int>& nearby,
                                   QDeadlineTimer deadline, int& evaluations);

private:
    struct Probes;
    std::unique_ptr<Probes> m_probes;
};

} // namespace PlotIntersections

#endif
