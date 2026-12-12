// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTTRANSFORM_H
#define GUI_PLOTTRANSFORM_H

#include "gui/plots/plotaxis.h"

#include <QPointF>
#include <QRectF>

// Places transformed coordinates on the graph, linearly on every scale.
struct PlotTransform {
    const PlotRange& view;
    const QRectF& graph;
    // Keeps pixel arithmetic finite. Curves are clipped long before this, so
    // a line keeps its direction up to the edge of the graph.
    static constexpr double limit = 1e6;

    double x(double value) const
    {
        return graph.left() + graph.width() * qBound(-limit, (value - view.xMin) / view.width(), limit);
    }
    double y(double value) const
    {
        return graph.bottom() - graph.height() * qBound(-limit, (value - view.yMin) / view.height(), limit);
    }

    QPointF toScreen(const QPointF& point) const { return {x(point.x()), y(point.y())}; }

    QPointF fromScreen(const QPointF& point) const
    {
        return {std::fma((point.x() - graph.left()) / graph.width(), view.width(), view.xMin),
                std::fma((graph.bottom() - point.y()) / graph.height(), view.height(), view.yMin)};
    }
};

// Shortens the line from a to b to the part inside the area. Returns false
// if no part of it is inside.
inline bool clipPlotLine(QPointF& a, QPointF& b, const QRectF& area)
{
    const QPointF start = a;
    const QPointF delta = b - a;
    double first = 0;
    double last = 1;
    // Keeps the part of the line where p * t <= q.
    const auto keep = [&](double p, double q) {
        if (p == 0)
            return q >= 0;
        const double t = q / p;
        if (p < 0) {
            if (t > last)
                return false;
            first = qMax(first, t);
        } else {
            if (t < first)
                return false;
            last = qMin(last, t);
        }
        return true;
    };
    if (!keep(-delta.x(), start.x() - area.left()) || !keep(delta.x(), area.right() - start.x())
        || !keep(-delta.y(), start.y() - area.top()) || !keep(delta.y(), area.bottom() - start.y())) {
        return false;
    }
    if (last < 1)
        b = start + last * delta;
    if (first > 0)
        a = start + first * delta;
    return true;
}

#endif
