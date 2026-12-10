// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotpolargrid.h"

#include "gui/plotticks.h"
#include "gui/plottransform.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>
#include <tuple>
#include <utility>

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr double infinity = std::numeric_limits<double>::infinity();
// Automatic spacing leaves at least this much room between circles where
// they are closest, and between rays. In graphs where lines keep a larger
// distance, circles get that many times as much.
constexpr double comfortableCirclePx = 40;
constexpr double comfortableCircleDistances = 1.5;
constexpr double comfortableRayPx = 32;
// How many device pixels the circles, or the rays, of a dense grid may cover.
// Painting takes time in proportion to it, about the same per device pixel
// for every device pixel ratio.
constexpr double maxInk = 500'000;
// Rays at least this far apart, in turns, all start at the origin. Between
// them, more rays start to show where they have the distance from their
// neighbors that lines keep, and show in full this many times as far out.
constexpr double wholeRayTurns = 1.0 / 24;
constexpr double fullyShown = 2;
// How many rays automatic spacing aims for over the angles in view, at least.
constexpr int raysInView = 9;
// Views more than this many of their sizes away from the origin place the
// grid relative to their middle.
constexpr double nearbyViews = 8;
// Bounds the work for views that are extremely distorted.
constexpr int maxArcSteps = 400'000;

// A number as an unevaluated sum, with twice the digits of a double.
struct Wide {
    double high = 0;
    double low = 0;
};

Wide product(double a, double b)
{
    const double high = a * b;
    return {high, std::fma(a, b, -high)};
}

Wide length(double x, double y)
{
    if (std::abs(x) < std::abs(y))
        std::swap(x, y);
    const double high = std::hypot(x, y);
    if (!(high > 0))
        return {};
    const Wide xx = product(x, x);
    const Wide yy = product(y, y);
    const Wide square = product(high, high);
    const double error = ((xx.high - square.high) + yy.high) + ((xx.low - square.low) + yy.low);
    return {high, error / (2 * high)};
}

// a * b - c * d, without the rounding of either product.
double differenceOfProducts(double a, double b, double c, double d)
{
    const Wide second = product(c, d);
    return std::fma(a, b, -second.high) - second.low;
}

double largestCoordinate(const PlotRange& view)
{
    return std::max({std::abs(view.xMin), std::abs(view.xMax), std::abs(view.yMin), std::abs(view.yMax)});
}

PlotRange scaled(const PlotRange& view, int exponent)
{
    return {std::scalbn(view.xMin, exponent), std::scalbn(view.xMax, exponent), std::scalbn(view.yMin, exponent),
            std::scalbn(view.yMax, exponent)};
}

// The coordinate from a minimum to a maximum closest to zero.
double nearestToZero(double minimum, double maximum)
{
    return minimum > 0 ? minimum : maximum < 0 ? maximum : 0;
}

double farthestFromZero(double minimum, double maximum)
{
    return std::abs(minimum) > std::abs(maximum) ? minimum : maximum;
}

QPointF nearestPoint(const PlotRange& view)
{
    return {nearestToZero(view.xMin, view.xMax), nearestToZero(view.yMin, view.yMax)};
}

QPointF farthestPoint(const PlotRange& view)
{
    return {farthestFromZero(view.xMin, view.xMax), farthestFromZero(view.yMin, view.yMax)};
}

QPointF middle(const PlotRange& view)
{
    return {view.xMin + view.width() / 2, view.yMin + view.height() / 2};
}

double lengthOf(const QPointF& point)
{
    return std::hypot(point.x(), point.y());
}

bool usable(const PlotRange& view, const QRectF& graph)
{
    return graph.width() > 0 && graph.height() > 0 && std::isfinite(view.width()) && std::isfinite(view.height())
        && view.width() > 0 && view.height() > 0;
}

// The most units that a pixel stands for along the radii in view, where the
// circles are closest together on the screen.
double unitsPerPixel(const PlotRange& view, const QRectF& graph)
{
    const double x = view.width() / graph.width();
    const double y = view.height() / graph.height();
    const QPointF nearest = nearestPoint(view);
    const QPointF farthest = farthestPoint(view);
    // The radii closest to the axis with more units per pixel.
    const QPointF direction = x >= y ? QPointF(farthest.x(), nearest.y()) : QPointF(nearest.x(), farthest.y());
    const double radius = lengthOf(direction);
    return radius > 0 ? std::hypot(x * (direction.x() / radius), y * (direction.y() / radius)) : qMax(x, y);
}

// The middle of the view as its distance from the origin in pixels.
QPointF middlePixels(const PlotRange& view, const QRectF& graph)
{
    const QPointF center = middle(view);
    return {graph.width() * (center.x() / view.width()), graph.height() * (center.y() / view.height())};
}

// How far the origin lies inside the graph, in pixels, or below zero
// outside of it.
double originDepth(const PlotRange& view, const QRectF& graph)
{
    const QPointF center = middlePixels(view, graph);
    return qMin(graph.width() / 2 - std::abs(center.x()), graph.height() / 2 - std::abs(center.y()));
}

// The order in which a number of evenly spaced places, with 0 among them, fill
// up so that each one is as far as possible from those before it, also from
// the first one after the last.
QVector<int> evenOrder(int count)
{
    QVector<int> order(count, 0);
    QVector<int> room(count);
    for (int place = 0; place < count; ++place)
        room[place] = qMin(place, count - place);
    for (int next = 1; next < count; ++next) {
        const int farthest = int(std::max_element(room.cbegin(), room.cend()) - room.cbegin());
        order[farthest] = next;
        for (int place = 0; place < count; ++place)
            room[place] = qMin(room.at(place), qAbs(place - farthest));
    }
    return order;
}

// How far apart two rays are on the screen for each radian between them: in
// a view around the origin, at its sides, in the direction where they are
// closest or farthest apart, and in other views in the middle.
double raySpread(const PlotRange& view, const QRectF& graph, bool widest)
{
    const QPointF center = middlePixels(view, graph);
    const double distortion = (view.width() / graph.width()) / (view.height() / graph.height());
    const auto spreadAt = [distortion](double x, double y) {
        const double distance = std::hypot(x, y);
        return distance > 0 ? (x * (x / distance)) * distortion + (y * (y / distance)) / distortion : 0.0;
    };
    double spread;
    if (originDepth(view, graph) >= 0) {
        const double x = spreadAt(graph.width() / 2 + std::abs(center.x()), 0);
        const double y = spreadAt(0, graph.height() / 2 + std::abs(center.y()));
        spread = widest ? qMax(x, y) : qMin(x, y);
    } else {
        spread = spreadAt(center.x(), center.y());
        if (widest) {
            for (const double x : {-0.5, 0.5}) {
                for (const double y : {-0.5, 0.5})
                    spread = qMax(spread, spreadAt(center.x() + x * graph.width(), center.y() + y * graph.height()));
            }
        }
    }
    return std::isfinite(spread) ? spread : 0;
}

// The angles in view, seen from the origin, in turns.
struct Sector {
    double start = 0;
    double extent = 1;
};

Sector sectorOf(const PlotRange& original)
{
    if (original.xMin < 0 && original.xMax > 0 && original.yMin < 0 && original.yMax > 0)
        return {};
    const double largest = largestCoordinate(original);
    if (!(largest > 0))
        return {};
    const PlotRange view = scaled(original, -std::ilogb(largest));
    const QPointF center = middle(view);
    double lowest = infinity;
    double highest = -infinity;
    for (const double x : {view.xMin, view.xMax}) {
        for (const double y : {view.yMin, view.yMax}) {
            if (x == 0 && y == 0)
                continue;
            // Relative to the middle, which keeps small angles exact.
            const double across = differenceOfProducts(center.x(), y - center.y(), center.y(), x - center.x());
            const double along = center.x() * x + center.y() * y;
            const double angle = std::atan2(across, along) / (2 * pi);
            lowest = qMin(lowest, angle);
            highest = qMax(highest, angle);
        }
    }
    return {std::atan2(center.y(), center.x()) / (2 * pi) + lowest, highest - lowest};
}

// How the arcs of a circle lie on the graph.
struct ArcFrame {
    QRectF graph;
    // A pixel, and the pixels per unit to the right and upward.
    QPointF pixel;
    double xScale;
    double yScale;
    // The direction from the origin to the point at that pixel, and its
    // distance from the origin.
    QPointF outward;
    double distance;
};

// Follows the parts of a circle that lie in the graph with lines short enough
// to look round. It halves arcs until they are outside of the graph, or
// until no point of an arc is farther from the line between its ends than
// the tolerance. So the work depends on what the graph shows, not on the
// size of the circle.
class ArcTracer {
public:
    // The offset is how much farther from the origin the circle is than the
    // point of the frame. Lines stray from the circle by the tolerance, in
    // pixels, at most.
    ArcTracer(const ArcFrame& frame, double radius, double offset, double tolerance, int& stepsLeft)
        : m_frame(frame)
        , m_area(frame.graph.adjusted(-1, -1, 1, 1))
        , m_radius(radius)
        , m_offset(offset)
        , m_tolerance(tolerance)
        , m_stepsLeft(stepsLeft)
    { }

    QList<QPolygonF> trace()
    {
        // Angles count from the nearest of four directions, starting at the
        // one outward, so that small differences from each stay exact.
        QPointF start = pixelAt(0, -pi / 4);
        for (int quarter = 0; quarter < 4; ++quarter) {
            for (const double from : {-pi / 4, 0.0}) {
                const QPointF end = pixelAt(quarter, from + pi / 4);
                follow(quarter, from, from + pi / 4, start, end);
                start = end;
            }
        }
        return std::move(m_lines);
    }

private:
    // The cosine and the sine of an angle from one of the four directions.
    static QPointF direction(int quarter, double angle)
    {
        const double cosine = std::cos(angle);
        const double sine = std::sin(angle);
        switch (quarter) {
        case 1:
            return {-sine, cosine};
        case 2:
            return {-cosine, -sine};
        case 3:
            return {sine, -cosine};
        default:
            return {cosine, sine};
        }
    }

    // A step outward and one across it, in pixels.
    QPointF pixels(double outward, double across) const
    {
        return {m_frame.xScale * (outward * m_frame.outward.x() - across * m_frame.outward.y()),
                -m_frame.yScale * (outward * m_frame.outward.y() + across * m_frame.outward.x())};
    }

    QPointF pixelAt(int quarter, double angle) const
    {
        const QPointF unit = direction(quarter, angle);
        const double half = std::sin(angle / 2);
        const double outward = quarter == 0 ? m_offset - 2 * m_radius * half * half
                                            : m_radius * unit.x() - m_frame.distance;
        return m_frame.pixel + pixels(outward, m_radius * unit.y());
    }

    void follow(int quarter, double from, double to, const QPointF& start, const QPointF& end)
    {
        if (--m_stepsLeft < 0)
            return;
        const double half = (to - from) / 2;
        const double middle = from + half;
        const QPointF unit = direction(quarter, middle);
        // The arc lies in the triangle between its ends and the point where
        // the tangents there meet.
        const double quarterSine = std::sin(half / 2);
        const double height = 2 * m_radius * quarterSine * quarterSine;
        const QPointF top = pixelAt(quarter, middle);
        const QPointF peak = top + pixels(unit.x(), unit.y()) * (height / std::cos(half));
        if (std::max({start.x(), end.x(), peak.x()}) < m_area.left()
            || std::min({start.x(), end.x(), peak.x()}) > m_area.right()
            || std::max({start.y(), end.y(), peak.y()}) < m_area.top()
            || std::min({start.y(), end.y(), peak.y()}) > m_area.bottom()) {
            return;
        }
        // Cutting a far longer line to the graph would round its ends.
        constexpr double longestPx = 1e5;
        if (lengthOf(pixels(unit.x(), unit.y()) * height) <= m_tolerance
            && lengthOf(end - start) <= longestPx) {
            addLine(start, end);
        } else if (middle > from && middle < to) {
            follow(quarter, from, middle, start, top);
            follow(quarter, middle, to, top, end);
        }
    }

    void addLine(QPointF start, QPointF end)
    {
        if (!clipPlotLine(start, end, m_area))
            return;
        if (m_lines.isEmpty() || m_lines.constLast().constLast() != start)
            m_lines.append(QPolygonF({start}));
        m_lines.last().append(end);
    }

    const ArcFrame& m_frame;
    const QRectF m_area;
    const double m_radius;
    const double m_offset;
    const double m_tolerance;
    int& m_stepsLeft;
    QList<QPolygonF> m_lines;
};

// Convenient steps between rays, the widest first: 90, 45, 30, 15, 10, 5, 2
// and 1 degrees, and then 0.5, 0.2 and 0.1 degrees, and so on. Each one is a
// full turn divided by the number here.
const QVector<qint64>& angularDivisions()
{
    static const QVector<qint64> divisions = []() {
        QVector<qint64> result{4, 8, 12, 24, 36, 72, 180, 360};
        for (qint64 power = 360; power <= PlotTurn::maxDenominator / 10; power *= 10)
            result += {2 * power, 5 * power, 10 * power};
        return result;
    }();
    return divisions;
}

// Which rays of a step are whole numbers of 30 degrees, then of 10, 5, 1, 0.5
// and 0.1 degrees, and so on, as full turns divided by the numbers here. Each
// one divides the next.
const QVector<qint64>& nestedDivisions()
{
    static const QVector<qint64> divisions = []() {
        QVector<qint64> result{12, 36, 72};
        for (qint64 power = 360; power <= PlotTurn::maxDenominator / 2; power *= 10)
            result += {power, 2 * power};
        return result;
    }();
    return divisions;
}

// The order in which the rays of a step appear as there is more room for
// them, as the numbers of steps between them, the largest first, down to 1.
// It depends on nothing but the step, so that rays stay where they are when
// others appear between them.
QVector<qint64> rayLevels(const PlotTurn& step)
{
    QVector<qint64> levels;
    if (step.exact() && step.numerator == 1) {
        // The step divides a full turn. Each level has several times as many
        // rays as the one before, with all of those among them.
        const qint64 rays = step.denominator;
        qint64 reached = 1;
        for (const qint64 division : nestedDivisions()) {
            if (division <= rays && rays % division == 0) {
                levels.append(rays / division);
                reached = division;
            }
        }
        constexpr qint64 largestFactor = 100;
        qint64 rest = rays / reached;
        for (qint64 factor = 2; factor <= largestFactor && rest > 1; ++factor) {
            for (; rest % factor == 0; rest /= factor) {
                reached *= factor;
                levels.append(rays / reached);
            }
        }
        if (rest == 1) {
            if (levels.isEmpty())
                levels.append(1);
            return levels;
        }
        levels.clear();
    }
    // Other steps leave out every second ray, again and again.
    const double rays = qMin(1 / step.value, 4e15);
    for (qint64 stride = qint64(1) << qMax(0, std::ilogb(qMax(1.0, rays))); stride >= 1; stride /= 2)
        levels.append(stride);
    return levels;
}

// The smallest angle between rays, in turns, that leaves a distance between
// them where they are farthest apart on the screen.
double neededAngle(const PlotRange& view, const QRectF& graph, double distance)
{
    const double spread = raySpread(view, graph, true);
    return qBound(sectorOf(view).extent / PlotPolarGrid::maxRays, spread > 0 ? distance / spread / (2 * pi) : 0.25, 0.25);
}

// How many rays after the one at 0 a step has within one turn. A last one
// that only rounding keeps from a full turn does not count.
double lastRay(const PlotTurn& step)
{
    return step.exact() ? double((step.denominator - 1) / step.numerator) : std::floor((1 - 1e-12) / step.value);
}

}

double PlotPolarGrid::Ray::strengthAt(double distance) const
{
    if (distance >= fadeEnd)
        return 1;
    const double share = qMax(0.0, (distance - fadeStart) / (fadeEnd - fadeStart));
    return share * share * (3 - 2 * share);
}

double PlotPolarGrid::lineDistance(const QRectF& graph, double devicePixelRatio)
{
    // Lines this far apart cover the graph's area divided by the distance.
    const double needed = graph.width() * graph.height() * devicePixelRatio * devicePixelRatio / maxInk;
    if (!(needed > minimumLinePx) || !std::isfinite(needed))
        return minimumLinePx;
    // In steps, so that the lines of a graph that changes its size a little
    // stay as they are.
    return minimumLinePx * std::exp2(std::ceil(2 * std::log2(needed / minimumLinePx)) / 2);
}

double PlotPolarGrid::automaticRadialStep(const PlotRange& view, const QRectF& graph, double devicePixelRatio)
{
    if (!usable(view, graph))
        return 1;
    const double distance = qMax(comfortableCirclePx, comfortableCircleDistances * lineDistance(graph, devicePixelRatio));
    return PlotTicks::niceStep(distance * unitsPerPixel(view, graph));
}

PlotTurn PlotPolarGrid::automaticAngularStep(const PlotRange& view, const QRectF& graph)
{
    const QVector<qint64>& divisions = angularDivisions();
    if (!usable(view, graph))
        return PlotTurn::fraction(1, divisions.first());
    // A view around the origin has rays at every 30 degrees. Others see
    // fewer directions, and get smaller steps. A view with the origin close
    // to a side looks much like one with the origin on it.
    const double depth = originDepth(view, graph);
    const double extent = depth >= qMin(graph.width(), graph.height()) / 8 ? 1
        : depth > 0                                                        ? 0.5
                                                                           : sectorOf(view).extent;
    qsizetype k = 0;
    while (k + 1 < divisions.size() && double(divisions.at(k)) * extent < raysInView)
        ++k;
    // Wider steps again where those rays would be too close on the screen.
    const double spread = raySpread(view, graph, false);
    while (k > 0 && (2 * pi / double(divisions.at(k))) * spread < comfortableRayPx)
        --k;
    return PlotTurn::fraction(1, divisions.at(k));
}

double PlotPolarGrid::radialStride(double step, const PlotRange& view, const QRectF& graph, double devicePixelRatio)
{
    if (!usable(view, graph) || !(step > 0))
        return 1;
    const double range = lengthOf(farthestPoint(view)) - lengthOf(nearestPoint(view));
    const double needed
        = qMax(lineDistance(graph, devicePixelRatio) * unitsPerPixel(view, graph), range / maxCircles) / step;
    return needed > 1 ? PlotTicks::niceStep(needed) : 1;
}

qint64 PlotPolarGrid::angularStride(const PlotTurn& step, const PlotRange& view, const QRectF& graph,
                                    double devicePixelRatio)
{
    if (!usable(view, graph) || !(step.value > 0))
        return 1;
    const double needed = neededAngle(view, graph, lineDistance(graph, devicePixelRatio));
    const QVector<qint64> levels = rayLevels(step);
    // The widest steps stay where even they are close.
    for (qsizetype k = levels.size() - 1; k > 0; --k) {
        // Some rays of a level can have more room than the level as a whole,
        // such as the second of four rays between two others.
        const double room = levels.at(k - 1) >= 3 * levels.at(k) ? 2 : 1;
        if (room * double(levels.at(k)) * step.value >= needed)
            return levels.at(k);
    }
    return levels.constFirst();
}

PlotPolarGrid::PlotPolarGrid(const PlotPolarGridSettings& settings, const PlotRange& view, const QRectF& graph,
                             double devicePixelRatio)
    : m_graph(graph)
    , m_devicePixelRatio(qBound(0.25, devicePixelRatio, 16.0))
{
    const double largest = largestCoordinate(view);
    if (!usable(view, graph) || !(largest > 0))
        return;
    m_exponent = -std::ilogb(largest);
    m_view = scaled(view, m_exponent);
    m_xScale = graph.width() / m_view.width();
    m_yScale = graph.height() / m_view.height();
    // No number can place the lines of a view this distorted.
    if (!std::isfinite(m_xScale) || !std::isfinite(m_yScale))
        return;
    m_valid = true;
    const QPointF center = middle(m_view);
    if (std::abs(center.x()) > nearbyViews * m_view.width() || std::abs(center.y()) > nearbyViews * m_view.height())
        m_reference = center;
    const PlotTransform transform{m_view, m_graph};
    m_referencePixel = {transform.x(m_reference.x()), transform.y(m_reference.y())};

    using Spacing = PlotPolarGridSettings::Spacing;
    const double radialStep = settings.radialSpacing == Spacing::Custom
        ? settings.radialStep : automaticRadialStep(view, graph, m_devicePixelRatio);
    m_radialStride = radialStride(radialStep, view, graph, m_devicePixelRatio);
    m_radialStep = m_radialStride * radialStep;
    if (settings.circles || settings.radialLabels)
        addCircles(radialStep, settings.circles);

    const PlotTurn angularStep = settings.angularSpacing == Spacing::Custom ? settings.angularStep
                                                                            : automaticAngularStep(view, graph);
    const qint64 stride = angularStride(angularStep, view, graph, m_devicePixelRatio);
    m_angularStep = angularStep.multipliedBy(stride);
    if (settings.rays || settings.angularLabels)
        addRays(angularStep, stride);
}

QPointF PlotPolarGrid::pixelNear(double x, double y) const
{
    return m_referencePixel + QPointF(m_xScale * x, -m_yScale * y);
}

QPointF PlotPolarGrid::pixelAt(double radius, double cosine, double sine) const
{
    const double length = std::scalbn(radius, m_exponent);
    return pixelNear(length * cosine - m_reference.x(), length * sine - m_reference.y());
}

QList<std::pair<double, double>> PlotPolarGrid::viewDirections() const
{
    if (!m_valid)
        return {};
    QList<QPointF> points;
    for (const double x : {m_view.xMax, m_view.xMin}) {
        for (const double y : {m_view.yMax, m_view.yMin})
            points.append({x, y});
    }
    std::stable_sort(points.begin(), points.end(),
                     [](const QPointF& a, const QPointF& b) { return lengthOf(a) > lengthOf(b); });
    points.prepend(middle(m_view));
    QList<std::pair<double, double>> directions;
    for (const QPointF& point : std::as_const(points)) {
        const double length = lengthOf(point);
        if (length > 0)
            directions.append({point.x() / length, point.y() / length});
    }
    return directions;
}

void PlotPolarGrid::addCircles(double step, bool withArcs)
{
    const Wide base = product(m_radialStride, std::scalbn(step, m_exponent));
    // Steps too small for the numbers of this view have no exact multiples.
    if (!(base.high > 1e-290) || !std::isfinite(base.high))
        return;
    const QPointF nearest = nearestPoint(m_view);
    const QPointF farthest = farthestPoint(m_view);
    const double first = qMax(1.0, std::floor(lengthOf(nearest) / base.high) - 1);
    const double last = std::ceil(lengthOf(farthest) / base.high) + 1;
    if (!(last < 9e15) || last - first > maxCircles + 8)
        return;

    // Radii count from the one of the reference point, so that differences
    // far smaller than the radii stay exact.
    const Wide reference = length(m_reference.x(), m_reference.y());
    const auto beyondReference = [&](const QPointF& point) {
        const QPointF difference = point - m_reference;
        const QPointF sum = point + m_reference;
        const double lengths = lengthOf(point) + reference.high;
        return lengths > 0 ? QPointF::dotProduct(difference, sum / lengths) : 0.0;
    };
    const double lowest = beyondReference(nearest);
    const double highest = beyondReference(farthest);
    const QPointF outward = reference.high > 0 ? m_reference / reference.high : QPointF(1, 0);
    const ArcFrame frame{m_graph, m_referencePixel, m_xScale, m_yScale, outward, reference.high};
    int stepsLeft = maxArcSteps;
    for (double index = first; index <= last; ++index) {
        const Wide radius = product(index, base.high);
        const double offset = (radius.high - reference.high) + (radius.low - reference.low + index * base.low);
        if (offset < lowest || offset > highest)
            continue;
        Circle circle;
        circle.radius = index * m_radialStep;
        circle.index = index;
        if (withArcs) {
            circle.arcs = ArcTracer(frame, radius.high, offset, tolerancePx / m_devicePixelRatio, stepsLeft).trace();
            if (circle.arcs.isEmpty())
                continue;
        }
        m_circles.append(std::move(circle));
    }
}

void PlotPolarGrid::addRays(const PlotTurn& step, qint64 stride)
{
    const double drawnStep = m_angularStep.value;
    if (!std::isfinite(drawnStep) || !(drawnStep > 0))
        return;
    // Past this, the numbers of the rays are not exact.
    double last = lastRay(m_angularStep);
    if (!(last < 9e15))
        last = 0;
    QList<qint64> indices;
    const auto addIndices = [&](double from, double to) {
        from = qMax(0.0, from);
        to = qMin(last, to);
        // Some levels have rays that are left out below.
        if (to - from > 4 * maxRays)
            return;
        for (double index = from; index <= to; ++index)
            indices.append(qint64(index));
    };
    const Sector sector = sectorOf(m_view);
    if (sector.extent >= 1) {
        addIndices(0, last);
    } else {
        // The angles in view can reach across the one at 0.
        for (const double turn : {-1, 0, 1}) {
            addIndices(std::floor((sector.start + turn) / drawnStep) - 1,
                       std::ceil((sector.start + turn + sector.extent) / drawnStep) + 1);
        }
        std::sort(indices.begin(), indices.end());
        indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    }

    // Rays that matter more come first: those of wider levels, and within a
    // level, those that divide the space between wider ones most evenly.
    struct Candidate {
        qint64 index;
        qsizetype level;
        int order;
    };
    struct Level {
        qint64 stride;
        // The order of the rays from one of the level before to the next.
        QVector<int> order;
    };
    QList<Level> levels;
    const auto addLevel = [&](qint64 levelStride) {
        const double before = levels.isEmpty() ? std::ceil(1 / drawnStep) : double(levels.constLast().stride);
        levels.append({levelStride, evenOrder(int(qBound(1.0, before / double(levelStride), 100.0)))});
    };
    for (const qint64 levelStride : rayLevels(step)) {
        if (levelStride % stride == 0)
            addLevel(levelStride / stride);
    }
    if (levels.isEmpty() || levels.constLast().stride != 1)
        addLevel(1);
    QList<Candidate> candidates;
    candidates.reserve(indices.size());
    for (const qint64 index : std::as_const(indices)) {
        qsizetype level = 0;
        while (index % levels.at(level).stride != 0)
            ++level;
        const QVector<int>& order = levels.at(level).order;
        candidates.append({index, level, order.at((index / levels.at(level).stride) % order.size())});
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        return a.level != b.level ? a.level < b.level : a.order < b.order;
    });

    const double distance = lineDistance(m_graph, m_devicePixelRatio);
    const double needed = neededAngle(m_view, m_graph, distance);
    const double left = m_view.xMin - m_reference.x();
    const double right = m_view.xMax - m_reference.x();
    const double bottom = m_view.yMin - m_reference.y();
    const double top = m_view.yMax - m_reference.y();
    // The angles of the rays so far, in turns.
    std::set<double> taken;
    for (const Candidate& candidate : std::as_const(candidates)) {
        Ray ray;
        ray.index = candidate.index;
        ray.angle = m_angularStep.multipliedBy(candidate.index);
        const double turns = ray.angle.value;
        double room = 1;
        if (!taken.empty()) {
            const auto next = taken.lower_bound(turns);
            const double after = next != taken.end() ? *next : *taken.begin() + 1;
            const double before = next != taken.begin() ? *std::prev(next) : *taken.rbegin() - 1;
            room = qMin(after - turns, turns - before);
        }
        // Up to rounding.
        const bool whole = room > wholeRayTurns * (1 - 1e-9);
        const bool tooClose = !whole && room < needed * (1 - 1e-9);
        if (!tooClose)
            taken.insert(turns);

        std::tie(ray.cosine, ray.sine) = ray.angle.cosSin();
        // Points of the ray, by their distance along it from the point that
        // is closest to the reference point.
        const double aside = differenceOfProducts(m_reference.y(), ray.cosine, m_reference.x(), ray.sine);
        const double origin = -(m_reference.x() * ray.cosine + m_reference.y() * ray.sine);
        const QPointF foot(aside * ray.sine, -aside * ray.cosine);
        double start = origin;
        double full = origin;
        if (!whole) {
            // Where the ray is far enough from its neighbors on the screen.
            const double length
                = distance / (2 * pi * room) * std::hypot(ray.cosine / m_yScale, ray.sine / m_xScale);
            start += length;
            full += fullyShown * length;
        }
        double from = origin;
        double to = infinity;
        const auto keep = [&](double rate, double start, double low, double high) {
            if (rate == 0)
                return start >= low && start <= high;
            const double a = (low - start) / rate;
            const double b = (high - start) / rate;
            from = qMax(from, qMin(a, b));
            to = qMin(to, qMax(a, b));
            return from < to;
        };
        if (!keep(ray.cosine, foot.x(), left, right) || !keep(ray.sine, foot.y(), bottom, top))
            continue;
        from = qMax(from, start);
        if (tooClose || !(from < to)) {
            m_hiddenRays.append(ray.index);
            continue;
        }
        ray.line = QLineF(pixelNear(foot.x() + from * ray.cosine, foot.y() + from * ray.sine),
                          pixelNear(foot.x() + to * ray.cosine, foot.y() + to * ray.sine));
        if (!std::isfinite(ray.line.length()))
            continue;
        if (full > from) {
            const double pixels = std::hypot(m_xScale * ray.cosine, m_yScale * ray.sine);
            ray.fadeStart = (start - from) * pixels;
            ray.fadeEnd = (full - from) * pixels;
        }
        m_rays.append(std::move(ray));
    }
    std::sort(m_rays.begin(), m_rays.end(), [](const Ray& a, const Ray& b) { return a.index < b.index; });
}
