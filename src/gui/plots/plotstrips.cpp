// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotstrips.h"

#include <QVector>

#include <algorithm>
#include <cmath>

namespace {

// In device pixels. Narrower strips have shorter lists, but more of them
// share an edge.
constexpr double minStripPx = 16;
// Strips have about this many pixels with edges in each row. With fewer, the
// lists are short enough, and more strips only take longer.
constexpr double edgesPerRow = 8;
// Lines longer than this only keep their part in the strip, and this much
// on either side.
constexpr double longLinePx = 64;
constexpr double cutMarginPx = 2;

// How far the edges of a path run along the axes, which is close to the number
// of pixels that they touch.
double travel(const QPainterPath& path)
{
    double result = 0;
    QPointF last;
    for (int k = 0; k < path.elementCount(); ++k) {
        const QPainterPath::Element element = path.elementAt(k);
        if (!element.isMoveTo())
            result += (QPointF(element) - last).manhattanLength();
        last = element;
    }
    return result;
}

struct Builder {
    QPainterPath path;
    // Where the path is, and where its current part starts.
    QPointF at;
    QPointF start;
    // The part of the original path that this strip got last.
    int part = -1;
};

}

std::vector<PlotStrips::Strip> PlotStrips::split(const QPainterPath& path, const QTransform& device,
                                                 const QRectF& visible)
{
    std::vector<Strip> result;
    const QRectF bounds = path.controlPointRect();
    // The edges of a path can lie outside the rectangle of its points by
    // rounding alone.
    const QRectF shown = bounds.adjusted(-1, -1, 1, 1).intersected(visible);
    if (shown.isEmpty())
        return result;
    const double scale = device.m11();
    const double offset = device.dx();
    const double first = std::floor(shown.left() * scale + offset);
    const double last = std::ceil(shown.right() * scale + offset);
    int count = 1;
    double stripPx = 0;
    if (path.elementCount() >= minElements && device.type() <= QTransform::TxScale && scale > 0
        && std::isfinite(bounds.width()) && std::isfinite(bounds.height())) {
        const double strips = travel(path) / shown.height() / edgesPerRow;
        stripPx = std::max(minStripPx, std::ceil((last - first) / strips));
        count = int(std::ceil((last - first) / stripPx));
    }
    if (count <= 1) {
        result.push_back({path, visible});
        return result;
    }
    const auto edge = [&](int strip) { return (first + strip * stripPx - offset) / scale; };
    const double pixel = 1 / scale;
    std::vector<Builder> builders(static_cast<size_t>(count));
    QVector<int> touched;
    int part = 0;

    // Goes on from where the strip left the path, all on one side of it.
    const auto bridge = [&](Builder& builder, int strip, const QPointF& to) {
        if (builder.at == to)
            return;
        const bool before = to.x() < edge(strip) + stripPx * pixel / 2;
        const double x = before ? edge(strip) - pixel : edge(strip + 1) + pixel;
        builder.path.lineTo(x, builder.at.y());
        builder.path.lineTo(x, to.y());
        builder.path.lineTo(to);
    };
    const auto addEdge = [&](const QPointF& from, const QPointF* control1, const QPointF* control2, const QPointF& to) {
        double low = std::min(from.x(), to.x());
        double high = std::max(from.x(), to.x());
        if (control1) {
            low = std::min({low, control1->x(), control2->x()});
            high = std::max({high, control1->x(), control2->x()});
        }
        // An edge next to a strip counts as touching it too.
        constexpr double margin = 1e-3;
        const double lowStrip = std::floor((low * scale + offset - first) / stripPx - margin);
        const double highStrip = std::floor((high * scale + offset - first) / stripPx + margin);
        if (highStrip < 0 || lowStrip >= count)
            return;
        const int begin = int(std::max(0.0, lowStrip));
        const int end = int(std::min(double(count - 1), highStrip));
        const bool longLine = !control1 && (high - low) * scale > longLinePx;
        for (int strip = begin; strip <= end; ++strip) {
            QPointF start = from;
            QPointF stop = to;
            if (longLine) {
                // Its parts far from the strip would fill the lists again.
                const double left = edge(strip) - cutMarginPx * pixel;
                const double right = edge(strip + 1) + cutMarginPx * pixel;
                const auto at = [&](double x) {
                    return QPointF(x, from.y() + (to.y() - from.y()) * ((x - from.x()) / (to.x() - from.x())));
                };
                const auto cut = [&](const QPointF& point) {
                    return point.x() < left ? at(left) : point.x() > right ? at(right) : point;
                };
                start = cut(from);
                stop = cut(to);
            }
            Builder& builder = builders[size_t(strip)];
            if (builder.part != part) {
                builder.part = part;
                builder.start = start;
                builder.path.moveTo(start);
                touched.append(strip);
            } else {
                bridge(builder, strip, start);
            }
            if (control1)
                builder.path.cubicTo(*control1, *control2, stop);
            else
                builder.path.lineTo(stop);
            builder.at = stop;
        }
    };
    QPointF partStart;
    QPointF current;
    const auto endPart = [&] {
        if (current != partStart)
            addEdge(current, nullptr, nullptr, partStart);
        for (const int strip : std::as_const(touched)) {
            Builder& builder = builders[size_t(strip)];
            bridge(builder, strip, builder.start);
            builder.path.closeSubpath();
        }
        touched.clear();
        ++part;
    };
    for (int k = 0; k < path.elementCount(); ++k) {
        const QPainterPath::Element element = path.elementAt(k);
        if (element.isMoveTo()) {
            endPart();
            partStart = element;
            current = element;
        } else if (element.isLineTo()) {
            if (QPointF(element) != current)
                addEdge(current, nullptr, nullptr, element);
            current = element;
        } else {
            const QPointF control1 = element;
            const QPointF control2 = path.elementAt(k + 1);
            const QPointF to = path.elementAt(k + 2);
            addEdge(current, &control1, &control2, to);
            current = to;
            k += 2;
        }
    }
    endPart();
    for (int strip = 0; strip < count; ++strip) {
        Builder& builder = builders[size_t(strip)];
        if (builder.path.isEmpty())
            continue;
        builder.path.setFillRule(path.fillRule());
        result.push_back({std::move(builder.path),
                          QRectF(QPointF(edge(strip), visible.top()), QPointF(edge(strip + 1), visible.bottom()))});
    }
    return result;
}
