// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plottrace.h"

#include <algorithm>
#include <cmath>

namespace PlotTrace {

QPointF View::coordinates(const QPointF& screen) const
{
    const QPointF point = transform().fromScreen(screen);
    return {PlotAxis::inverse(scales.x, point.x()), PlotAxis::inverse(scales.y, point.y())};
}

QPointF View::screen(const QPointF& coordinates) const
{
    return transform().toScreen({PlotAxis::forward(scales.x, coordinates.x()),
                                 PlotAxis::forward(scales.y, coordinates.y())});
}

namespace {

bool finite(const QPointF& point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}

double length(const QPointF& point)
{
    return std::hypot(point.x(), point.y());
}

double fractionAt(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF delta = b - a;
    const double squared = QPointF::dotProduct(delta, delta);
    return squared == 0 ? 0 : qBound(0.0, QPointF::dotProduct(point - a, delta) / squared, 1.0);
}

// A small allowance covers differences between the mathematical curve and
// chords. At a crossing or retraced section, keep the current run or t.
constexpr double branchTolerance = 0.75;

}

std::optional<Hit> nearest(const Geometry& curve, const View& view, const QPointF& pointer, double radius,
                           const Result* previous, bool atPointerX)
{
    if (view.graph.isEmpty() || !view.graph.contains(pointer))
        return std::nullopt;

    const PlotTransform transform = view.transform();
    const QRectF search = QRectF(pointer - QPointF(radius, radius), QSizeF(radius * 2, radius * 2));
    const bool function = curve.kind == PlotEquation::Kind::Function;
    const double x = transform.fromScreen(pointer).x();
    std::optional<Hit> closest;
    std::optional<Hit> sameBranch;
    double branchDistance = 0;
    for (bool excluded : {false, true}) {
        const auto& points = curve.points(excluded);
        qsizetype begin = 0;
        qsizetype end = points.size();
        if (function && end > 1) {
            // Function samples are ordered by X, also across NaN breaks.
            const double lower = atPointerX ? x : transform.fromScreen(search.topLeft()).x();
            const double upper = atPointerX ? x : transform.fromScreen(search.bottomRight()).x();
            const auto before = [](const QPointF& p, double u) { return p.x() < u; };
            begin = qMax<qsizetype>(0, std::lower_bound(points.begin(), points.end(), lower, before) - points.begin() - 1);
            end = qMin(end, std::lower_bound(points.begin() + begin, points.end(), upper, before) - points.begin() + 2);
        }

        qsizetype run = begin;
        QPointF a;
        for (qsizetype i = begin; i < end; ++i) {
            if (!finite(points.at(i))) {
                run = i + 1;
                continue;
            }

            const QPointF b = transform.toScreen(points.at(i));
            const bool dot = i == run;
            const QPointF first = dot ? b : a;
            a = b;
            if (dot && (function || (i + 1 < end && finite(points.at(i + 1)))))
                continue;
            const qsizetype left = dot ? i : i - 1;
            if (atPointerX && (x < points.at(left).x() || x > points.at(i).x()))
                continue;
            if (qMin(first.x(), b.x()) > search.right() || qMax(first.x(), b.x()) < search.left()
                || qMin(first.y(), b.y()) > search.bottom() || qMax(first.y(), b.y()) < search.top()) {
                continue;
            }

            // Clip the chord itself. Fill polygons and their edges never
            // enter this search.
            QPointF start = first;
            QPointF stop = b;
            if (!clipPlotLine(start, stop, view.graph))
                continue;
            const QPointF point = start + fractionAt(pointer, start, stop) * (stop - start);
            const QPointF delta = point - pointer;
            const double squared = QPointF::dotProduct(delta, delta);
            if (squared > radius * radius)
                continue;
            const Hit hit{left, i, run, fractionAt(point, first, b), point, std::sqrt(squared), excluded};
            if (!closest || hit.distance < closest->distance)
                closest = hit;

            if (!previous || previous->id != curve.id)
                continue;
            // A segment end pointing toward a nearer part of the same run
            // is not a second candidate at a crossing. Consider the local
            // minima before using the previous parameter to break a tie.
            if (hit.fraction == 0 && left > run
                && QPointF::dotProduct(delta, first - transform.toScreen(points.at(left - 1))) > 0) {
                continue;
            }
            if (hit.fraction == 1 && i + 1 < points.size() && finite(points.at(i + 1))
                && QPointF::dotProduct(delta, transform.toScreen(points.at(i + 1)) - b) < 0) {
                continue;
            }
            double continuity;
            if (!excluded && previous->parameter && curve.parameters.size() == points.size()) {
                const double t = *previous->parameter;
                continuity = qMax(0.0, qMax(curve.parameters.at(left) - t, t - curve.parameters.at(i)));
            } else if (curve.revision == previous->revision && excluded == previous->hit.excluded) {
                continuity = qAbs(static_cast<double>(left - previous->hit.first));
                if (hit.run != previous->hit.run)
                    continue;
            } else {
                continue;
            }
            if (!sameBranch || hit.distance < sameBranch->distance - branchTolerance
                || (hit.distance <= sameBranch->distance + branchTolerance && continuity < branchDistance)) {
                sameBranch = hit;
                branchDistance = continuity;
            }
        }
    }
    if (sameBranch && sameBranch->distance <= closest->distance + branchTolerance)
        return sameBranch;
    return closest;
}

std::optional<Hit> atParameter(const Geometry& curve, const View& view, double value)
{
    if (view.graph.isEmpty())
        return std::nullopt;

    const bool function = curve.kind == PlotEquation::Kind::Function;
    const double parameter = function ? PlotAxis::forward(view.scales.x, value) : value;
    if (!std::isfinite(parameter) || (!function && curve.parameters.size() != curve.samples.size()))
        return std::nullopt;
    const auto at = [&](qsizetype i) { return function ? curve.samples.at(i).x() : curve.parameters.at(i); };
    const PlotTransform transform = view.transform();
    qsizetype run = 0;
    for (qsizetype i = 0; i < curve.samples.size(); ++i) {
        if (!finite(curve.samples.at(i))) {
            run = i + 1;
            continue;
        }
        const qsizetype first = i == run ? i : i - 1;
        if (parameter < at(first) || parameter > at(i))
            continue;
        // Prefer a segment over its initial vertex for keyboard movement.
        if (i == run && i + 1 < curve.samples.size() && finite(curve.samples.at(i + 1)))
            continue;
        const double span = at(i) - at(first);
        const double fraction = span > 0 ? (parameter - at(first)) / span : 0;
        const QPointF a = transform.toScreen(curve.samples.at(first));
        const QPointF b = transform.toScreen(curve.samples.at(i));
        const QPointF point = a + fraction * (b - a);
        if (view.graph.contains(point))
            return Hit{first, i, run, fraction, point, 0, false};
    }
    return std::nullopt;
}

std::optional<Hit> advance(const Geometry& curve, const View& view, const Hit& from, double pixels)
{
    const PlotTransform transform = view.transform();
    const auto& points = curve.points(from.excluded);
    Hit hit = from;
    double remaining = std::abs(pixels);
    const bool forward = pixels > 0;
    // Extremely dense curves can traverse many samples in one keyboard step.
    // Use a bounded walk and stop at the first break, including junctions
    // where the renderer could not join an unambiguous contour.
    for (int step = 0; step < 512; ++step) {
        const QPointF a = transform.toScreen(points.at(hit.first));
        const QPointF b = transform.toScreen(points.at(hit.last));
        const double span = length(b - a);
        const double distance = span * (forward ? 1 - hit.fraction : hit.fraction);
        if (span > 0 && distance > remaining) {
            hit.fraction += (forward ? remaining : -remaining) / span;
            break;
        }
        hit.fraction = forward ? 1 : 0;
        remaining -= distance;
        const qsizetype next = forward ? hit.last + 1 : hit.first - 1;
        if (next < 0 || next >= points.size() || !finite(points.at(next)))
            break;
        if (forward) {
            hit.first = hit.last;
            hit.last = next;
            hit.fraction = 0;
        } else {
            hit.last = hit.first;
            hit.first = next;
            hit.fraction = 1;
        }
        // A constant curve still has a useful parameter to step through.
        if (span == 0 && (curve.kind == PlotEquation::Kind::Parametric || curve.kind == PlotEquation::Kind::Polar))
            break;
    }
    const QPointF a = transform.toScreen(points.at(hit.first));
    const QPointF b = transform.toScreen(points.at(hit.last));
    hit.screen = a + hit.fraction * (b - a);
    hit.distance = 0;
    if (!view.graph.contains(hit.screen))
        return std::nullopt;
    return hit;
}

} // namespace PlotTrace
