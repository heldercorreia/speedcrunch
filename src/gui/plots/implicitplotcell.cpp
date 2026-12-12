// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/implicitplotsampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

namespace {

using Point = ImplicitPlotSampler::Point;
using State = PlotLogic::State;
constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
// Even in a complex expression, only a few lines normally meet in a cell.
// Bound the size of the local arrangement when many of them do.
constexpr qsizetype maxCellCrossings = 12;

struct Sample {
    Point point;
    QVector<double> values;
    int corner = -1;
};

using Roots = QVector<std::pair<qsizetype, Point>>;

struct Triangle {
    std::array<Sample, 3> samples;
    std::array<Roots, 3> roots;
};

bool earlier(const Point& a, const Point& b)
{
    return std::tie(a.x, a.y) < std::tie(b.x, b.y);
}

bool opposite(double a, double b)
{
    return (a < 0 && b > 0) || (a > 0 && b < 0);
}

State stateOf(double value)
{
    if (std::isnan(value))
        return State::Undefined;
    return value < 0 ? State::Below : value > 0 ? State::Above : State::On;
}

bool straddles(double low, double high)
{
    return low <= 0 && high >= 0 && low != high;
}

bool crosses(const std::array<double, 4>& values)
{
    if (std::any_of(values.cbegin(), values.cend(), [](double value) { return !std::isfinite(value); }))
        return false;
    const auto [low, high] = std::minmax_element(values.cbegin(), values.cend());
    return straddles(*low, *high);
}

Point between(const Point& a, const Point& b, double t)
{
    return {std::fma(b.x - a.x, t, a.x), std::fma(b.y - a.y, t, a.y)};
}

Point interpolateZero(const Point& a, double fa, const Point& b, double fb)
{
    const double scale = qMax(qAbs(fa), qAbs(fb));
    const double left = qAbs(fb) / scale;
    const double right = qAbs(fa) / scale;
    return right <= left ? between(a, b, right / (left + right)) : between(b, a, left / (left + right));
}

const Point* rootOf(const Roots& roots, qsizetype comparison)
{
    const auto root = std::find_if(roots.cbegin(), roots.cend(),
                                   [comparison](const auto& entry) { return entry.first == comparison; });
    return root == roots.cend() ? nullptr : &root->second;
}

// Measure a point on an edge from either end without subtracting nearly
// equal fractions. Use the axis with the larger change for the projection.
double fractionAlong(const Point& a, const Point& b, const Point& point)
{
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    return qAbs(dx) > qAbs(dy) ? (point.x - a.x) / dx : (point.y - a.y) / dy;
}

// Interpolate every comparison at the same zero. Computing the weighted
// sum with its rounding error keeps nearly coincident comparisons ordered.
Sample zeroBetween(const Sample& first, const Sample& second, qsizetype comparison, const Triangle* triangle = nullptr)
{
    const bool ordered = earlier(first.point, second.point);
    const Sample& a = ordered ? first : second;
    const Sample& b = ordered ? second : first;
    const double left = qAbs(b.values.at(comparison));
    const double right = qAbs(a.values.at(comparison));
    const double sum = left + right;
    Sample zero{right <= left ? between(a.point, b.point, right / sum) : between(b.point, a.point, left / sum),
                QVector<double>(a.values.size())};
    for (qsizetype k = 0; k < zero.values.size(); ++k) {
        const double product = b.values.at(k) * right;
        const double error = std::fma(b.values.at(k), right, -product);
        zero.values[k] = (std::fma(a.values.at(k), left, product) + error) / sum;
    }
    if (triangle && a.corner >= 0 && b.corner >= 0) {
        const int edge = (a.corner + 1) % 3 == b.corner ? a.corner : b.corner;
        const Roots& roots = triangle->roots[edge];
        if (const Point* root = rootOf(roots, comparison))
            zero.point = *root;
        for (const auto& [other, root] : roots) {
            // These roots were resolved on one shared edge. Use their
            // measured order even if the fitted fields incur roundoff.
            const double distance = qAbs(b.point.x - a.point.x) > qAbs(b.point.y - a.point.y)
                ? (zero.point.x - root.x) / (b.point.x - a.point.x)
                : (zero.point.y - root.y) / (b.point.y - a.point.y);
            zero.values[other] = distance * (b.values.at(other) - a.values.at(other));
        }
    }
    zero.values[comparison] = 0;
    return zero;
}

// A refined crossing changes the line through the triangle. Fit a new
// affine field through both of its edge crossings. Keep their exact points
// as well, so neighboring triangles join at the same coordinate.
void fitCrossings(Triangle& triangle, const QVector<qsizetype>& candidates)
{
    if (std::all_of(triangle.roots.cbegin(), triangle.roots.cend(), [](const Roots& roots) { return roots.isEmpty(); }))
        return;
    auto& samples = triangle.samples;
    for (const qsizetype k : candidates) {
        int edges[2];
        int count = 0;
        bool refined = false;
        for (int i = 0; i < 3; ++i) {
            if (opposite(samples[i].values.at(k), samples[(i + 1) % 3].values.at(k))) {
                edges[count++] = i;
                refined |= rootOf(triangle.roots[i], k) != nullptr;
            }
        }
        if (!refined)
            continue;
        Point points[2];
        for (int i = 0; i < count; ++i) {
            const int edge = edges[i];
            if (const Point* point = rootOf(triangle.roots[edge], k)) {
                points[i] = *point;
            } else {
                points[i] = zeroBetween(samples[edge], samples[(edge + 1) % 3], k).point;
                triangle.roots[edge].append({k, points[i]});
            }
        }
        if (count == 1) {
            Sample& a = samples[edges[0]];
            Sample& b = samples[(edges[0] + 1) % 3];
            a.values[k] = std::copysign(fractionAlong(a.point, b.point, points[0]), a.values.at(k));
            b.values[k] = std::copysign(fractionAlong(b.point, a.point, points[0]), b.values.at(k));
            continue;
        }
        const int center = (edges[0] + 1) % 3 == edges[1] ? edges[1] : edges[0];
        Sample& a = samples[center];
        Sample& b = samples[center == edges[0] ? (center + 1) % 3 : edges[0]];
        Sample& c = samples[3 - a.corner - b.corner];
        const double t = fractionAlong(a.point, b.point, points[0]);
        const double u = fractionAlong(a.point, c.point, points[1]);
        const double scale = qMax(t, u);
        if (scale == 0)
            continue;
        a.values[k] = std::copysign((t / scale) * u, a.values.at(k));
        b.values[k] = std::copysign(fractionAlong(b.point, a.point, points[0]) * (u / scale), b.values.at(k));
        c.values[k] = std::copysign(fractionAlong(c.point, a.point, points[1]) * (t / scale), c.values.at(k));
    }
}

// The region is constant in each open face of the triangle. Clip the faces
// by one comparison at a time, keeping both sides until all comparisons
// can be evaluated. A face can be much thinner than a pixel.
void fillTriangle(const Triangle& triangle, const PlotLogic& logic, QVector<QPolygonF>& polygons)
{
    struct Face {
        QVector<Sample> samples;
        QVector<State> states;
    };
    const qsizetype count = logic.relations.size();
    QVector<Face> faces{{{triangle.samples[0], triangle.samples[1], triangle.samples[2]}, QVector<State>(count)}};
    for (qsizetype k = 0; k < count; ++k) {
        const qsizetype faceCount = faces.size();
        for (qsizetype f = 0; f < faceCount; ++f) {
            Face& face = faces[f];
            bool below = false;
            bool above = false;
            for (const Sample& sample : std::as_const(face.samples)) {
                below |= sample.values.at(k) < 0;
                above |= sample.values.at(k) > 0;
            }
            if (!below || !above) {
                face.states[k] = below ? State::Below : above ? State::Above : stateOf(face.samples.first().values.at(k));
                continue;
            }

            QVector<Sample> lower;
            QVector<Sample> upper;
            const Sample* previous = &face.samples.constLast();
            for (const Sample& sample : std::as_const(face.samples)) {
                const double value = sample.values.at(k);
                if (opposite(previous->values.at(k), value)) {
                    const Sample crossing = zeroBetween(*previous, sample, k, &triangle);
                    lower.append(crossing);
                    upper.append(crossing);
                }
                if (value <= 0)
                    lower.append(sample);
                if (value >= 0)
                    upper.append(sample);
                previous = &sample;
            }
            face.samples = std::move(lower);
            face.states[k] = State::Below;
            QVector<State> states = face.states;
            states[k] = State::Above;
            faces.append({std::move(upper), std::move(states)});
        }
    }
    for (const Face& face : std::as_const(faces)) {
        if (face.samples.size() < 3 || !logic.holds(face.states))
            continue;
        QPolygonF polygon;
        polygon.reserve(face.samples.size());
        for (const Sample& sample : face.samples)
            polygon.append(QPointF(sample.point.x, sample.point.y));
        polygons.append(std::move(polygon));
    }
}

// March each comparison through the triangle. Split its segment where
// another comparison changes sign. Within each part, the states on and to
// either side of the segment determine its visibility and style.
template<class AddSegment>
void traceTriangle(const Triangle& triangle, const PlotLogic& logic, const QVector<qsizetype>& candidates,
                   const AddSegment& addSegment)
{
    const qsizetype count = logic.relations.size();
    QVector<State> on(count), below(count), above(count);
    QVector<double> cuts;
    for (const qsizetype k : candidates) {
        std::array<Sample, 2> ends;
        int size = 0;
        int reference = -1;
        for (int j = 0; j < 3; ++j) {
            if (triangle.samples[j].values.at(k) != 0)
                reference = j;
        }
        if (reference < 0)
            continue;
        for (int j = 0; j < 3 && size < 2; ++j) {
            const Sample& a = triangle.samples[j];
            const Sample& b = triangle.samples[(j + 1) % 3];
            if (a.values.at(k) == 0)
                ends[size++] = a;
            else if (opposite(a.values.at(k), b.values.at(k)))
                ends[size++] = zeroBetween(a, b, k, &triangle);
        }
        if (size != 2 || ends[0].point == ends[1].point)
            continue;

        const Sample& a = ends[0];
        const Sample& b = ends[1];
        cuts = {0, 1};
        bool duplicate = false;
        for (const qsizetype other : candidates) {
            const double u = a.values.at(other);
            const double v = b.values.at(other);
            // Coincident contours have one segment with all their states
            // changed together. A constant zero has no contour.
            duplicate |= other < k && u == 0 && v == 0 && triangle.samples[reference].values.at(other) != 0;
            if (opposite(u, v))
                cuts.append(qAbs(u) / (qAbs(u) + qAbs(v)));
        }
        if (duplicate)
            continue;
        std::sort(cuts.begin(), cuts.end());
        enum class Style { Hidden, Solid, Dashed };
        Style previous = Style::Hidden;
        double start = 0;
        const auto emitPart = [&](double end) {
            if (previous != Style::Hidden) {
                addSegment(start == 0 ? a.point : between(a.point, b.point, start),
                           end == 1 ? b.point : between(a.point, b.point, end), k, previous == Style::Solid);
            }
        };
        for (qsizetype j = 1; j < cuts.size(); ++j) {
            const double lo = cuts.at(j - 1);
            const double hi = cuts.at(j);
            if (!(lo < hi))
                continue;
            const double t = (lo + hi) / 2;
            for (qsizetype other = 0; other < count; ++other) {
                const double u = a.values.at(other);
                const double v = b.values.at(other);
                if (u == 0 && v == 0) {
                    on[other] = State::On;
                    const double away = triangle.samples[reference].values.at(other);
                    const bool reversed = opposite(triangle.samples[reference].values.at(k), away);
                    below[other] = away == 0 ? State::On : reversed ? State::Above : State::Below;
                    above[other] = away == 0 ? State::On : reversed ? State::Below : State::Above;
                } else {
                    // The segment was split at every zero. Use the sign on
                    // the relevant side of that cut, even between very close cuts.
                    const double at = opposite(u, v) ? (t < qAbs(u) / (qAbs(u) + qAbs(v)) ? u : v) : u != 0 ? u : v;
                    on[other] = below[other] = above[other] = stateOf(at);
                }
            }
            const bool included = logic.holds(on);
            const bool shows = included != logic.holds(below) || included != logic.holds(above);
            const Style style = !shows ? Style::Hidden : included ? Style::Solid : Style::Dashed;
            if (style != previous) {
                emitPart(lo);
                start = lo;
                previous = style;
            }
        }
        emitPart(1);
    }
}

}

bool ImplicitPlotSampler::hasComparisonCrossing(const Point points[4]) const
{
    if (m_chainStrict.size() < 2)
        return false;
    const QVector<double> values[4] = {comparisonsAt(points[0]), comparisonsAt(points[1]),
                                      comparisonsAt(points[2]), comparisonsAt(points[3])};
    for (qsizetype k = 0; k < m_chainStrict.size(); ++k) {
        if (m_chainConstant.at(k) || m_truth.relations.at(k) == PlotLogic::Relation::Equal)
            continue;
        if (crosses({values[0].value(k, undefined), values[1].value(k, undefined),
                     values[2].value(k, undefined), values[3].value(k, undefined)}))
            return comparisonsCanChangeRegion(points, values);
    }
    return false;
}

bool ImplicitPlotSampler::comparisonsCanChangeRegion(const Point points[4], const QVector<double> values[4]) const
{
    QVector<State> states(m_truth.relations.size());
    for (qsizetype k = 0; k < states.size(); ++k) {
        const auto at = [&](int i) {
            const double value = values[i].value(k, undefined);
            if (m_truth.relations.at(k) == PlotLogic::Relation::Equal && !std::isnan(value))
                return logicValue(k, value, points[i]) < 0 ? State::On : State::Above;
            return stateOf(value);
        };
        states[k] = at(0);
        for (int i = 1; i < 4; ++i) {
            if (at(i) != states.at(k)) {
                states[k] = State::Undefined;
                break;
            }
        }
    }
    // Unknown states also stand for comparisons that can change here. A
    // known truth value is decided by the other comparisons, for example
    // x > 0 already decides x > 0 or x > 1 in the cells around x = 1.
    return m_truth.truth(states) == PlotLogic::Truth::Undefined;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::comparisonEdge(Point a, Point b, bool perimeter, bool closedInside,
                                                                ComparisonRoots& roots)
{
    if (earlier(b, a))
        std::swap(a, b);
    if (a == b)
        return Status::Found;
    const auto key = std::make_pair(a, b);
    const auto cached = m_comparisonEdges.constFind(key);
    if (cached != m_comparisonEdges.constEnd()) {
        if (!*cached)
            return Status::Jump;
        roots = **cached;
        return Status::Found;
    }
    const QVector<double> first = comparisonsAt(a);
    const QVector<double> last = comparisonsAt(b);
    if (first.size() != m_chainStrict.size() || last.size() != m_chainStrict.size())
        return Status::Jump;
    QVector<qsizetype> cuts;
    for (qsizetype k = 0; k < m_chainStrict.size(); ++k) {
        if (!m_chainConstant.at(k) && m_truth.relations.at(k) != PlotLogic::Relation::Equal
            && std::isfinite(first.at(k)) && std::isfinite(last.at(k))
            && straddles(qMin(first.at(k), last.at(k)), qMax(first.at(k), last.at(k)))) {
            cuts.append(k);
        }
    }
    if (cuts.isEmpty() || (!perimeter && cuts.size() < 2))
        return Status::Found;

    // The existing contour probes tell a sign change through a zero from
    // a jump, pole or gap in the domain.
    const double width = std::hypot(m_view.xPixels(b.x - a.x), m_view.yPixels(b.y - a.y));
    for (const qsizetype k : std::as_const(cuts)) {
        if ((first.at(k) < 0) == (last.at(k) < 0))
            continue;
        Point crossing{}, outside{};
        std::optional<Membership> membership;
        const Status status = findCrossing(a, first.at(k), b, last.at(k), width, crossing, outside,
                                           membership, false, false, k);
        if (status == Status::NeedValue)
            return status;
        if (status != Status::Found) {
            m_comparisonEdges.insert(key, std::nullopt);
            return Status::Jump;
        }
        // In a larger cell, a line through the values at its corners can
        // miss a curved boundary by more than a pixel.
        if (m_checkUneven && cuts.size() == 1 && !smallCells() && opposite(first.at(k), last.at(k))
            && !(crossing == a) && !(crossing == b)) {
            roots.append({k, crossing});
        }
    }
    if (cuts.size() < 2) {
        m_comparisonEdges.insert(key, roots);
        return Status::Found;
    }

    const Point middle{a.x + (b.x - a.x) / 2, a.y + (b.y - a.y) / 2};
    if (!affordable(middle))
        return Status::Jump;
    if (!value(middle))
        return Status::NeedValue;
    const QVector<double> centers = comparisonsAt(middle);
    if (centers.size() != first.size())
        return Status::Jump;
    struct Estimate {
        double root;
        double midpoint;
    };
    QVector<Estimate> estimates;
    bool refine = false;
    constexpr double roundoff = 16 * std::numeric_limits<double>::epsilon();
    for (const qsizetype k : std::as_const(cuts)) {
        const double scale = qMax(qAbs(first.at(k)), qAbs(last.at(k)));
        const double lo = first.at(k) / scale;
        const double hi = last.at(k) / scale;
        const double mid = centers.at(k) / scale;
        if (!std::isfinite(mid)) {
            m_comparisonEdges.insert(key, std::nullopt);
            return Status::Jump;
        }
        const Estimate estimate{lo / (lo - hi), (mid - lo) / (hi - lo)};
        for (const Estimate& other : std::as_const(estimates)) {
            const double separation = qAbs(estimate.root - other.root);
            // Similar fields can use one linear approximation even when
            // their roots are very close. Different curvature can reverse
            // their order. For an angular band, the same curvature can
            // shift both rays by more than the width of the band.
            const double angularBend = qMax(qAbs(estimate.midpoint - 0.5), qAbs(other.midpoint - 0.5));
            refine |= separation < 0.25 && (closedInside
                || qAbs(estimate.midpoint - other.midpoint) > separation / 8 + roundoff
                || (m_polarAngles && separation < 1.0 / 64 && angularBend > separation / 8 + roundoff));
        }
        estimates.append(estimate);
    }
    if (refine) {
        constexpr int maxRootProbes = 12;
        const double xSpan = qAbs(b.x - a.x);
        const double ySpan = qAbs(b.y - a.y);
        const double coordinateScale = xSpan > ySpan ? qMax(qAbs(a.x), qAbs(b.x)) : qMax(qAbs(a.y), qAbs(b.y));
        const double precision = roundoff * qMax(1.0, coordinateScale / qMax(xSpan, ySpan));
        for (const qsizetype k : std::as_const(cuts)) {
            Point lo = a;
            Point hi = b;
            double fa = first.at(k);
            double fb = last.at(k);
            const double tolerance = precision * qMax(qAbs(fa), qAbs(fb));
            Point root = interpolateZero(lo, fa, hi, fb);
            Point previous = qAbs(fa) < qAbs(fb) ? lo : hi;
            double previousValue = qAbs(fa) < qAbs(fb) ? fa : fb;
            for (int probe = 0; probe < maxRootProbes && !(root == lo || root == hi); ++probe) {
                if (!affordable(root))
                    return Status::Jump;
                if (!value(root))
                    return Status::NeedValue;
                const double f = comparisonsAt(root).value(k, undefined);
                if (!std::isfinite(f)) {
                    m_comparisonEdges.insert(key, std::nullopt);
                    return Status::Jump;
                }
                if (qAbs(f) <= tolerance)
                    break;
                const double t = f / (f - previousValue);
                const Point next = between(root, previous, t);
                previous = root;
                previousValue = f;
                if ((f < 0) == (fa < 0)) {
                    lo = root;
                    fa = f;
                } else {
                    hi = root;
                    fb = f;
                }
                const double place = fractionAlong(lo, hi, next);
                root = place >= 0 && place <= 1 ? next : interpolateZero(lo, fa, hi, fb);
                if (qAbs(fractionAlong(a, b, root) - fractionAlong(a, b, previous)) <= precision)
                    break;
                if (probe == maxRootProbes - 1)
                    m_limited = true;
            }
            // Endpoints that are themselves zeros already have their exact
            // coordinates in the triangle.
            if (opposite(first.at(k), last.at(k)))
                roots.append({k, root});
        }
    }
    m_comparisonEdges.insert(key, roots);
    return Status::Found;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::traceComparisonCell(const Cell& cell, const Point corners[4])
{
    const qsizetype count = m_chainStrict.size();
    if (count < 2)
        return Status::None;
    std::array<Sample, 5> samples;
    QVector<double> values[4];
    for (int i = 0; i < 4; ++i) {
        values[i] = comparisonsAt(corners[i]);
        if (values[i].size() != count)
            return Status::None;
        samples[i] = {corners[i], values[i]};
    }
    QVector<qsizetype> candidates;
    qsizetype varying = 0;
    for (qsizetype k = 0; k < count; ++k) {
        if (m_chainConstant.at(k) || m_truth.relations.at(k) == PlotLogic::Relation::Equal)
            continue;
        ++varying;
        if (crosses({samples[0].values.value(k, undefined), samples[1].values.value(k, undefined),
                     samples[2].values.value(k, undefined), samples[3].values.value(k, undefined)})) {
            candidates.append(k);
        }
    }
    const bool closedInside = candidates.isEmpty();
    if (closedInside) {
        if (varying < 2)
            return Status::None;
        // An enclosed region can cross none of the edges. Probe the center
        // if the neighboring samples show enough bend to reach a zero.
        const qint64 i = cell.i;
        const qint64 j = cell.j;
        const QVector<double> left = comparisonsAt(at(i - 1, j));
        const QVector<double> right = comparisonsAt(at(i + 2, j + 1));
        const QVector<double> bottom = comparisonsAt(at(i, j - 1));
        const QVector<double> top = comparisonsAt(at(i + 1, j + 2));
        const auto magnitude = [](double value) { return std::isfinite(value) ? qAbs(value) : 0.0; };
        bool near = false;
        for (qsizetype k = 0; k < count && !near; ++k) {
            if (m_chainConstant.at(k) || m_truth.relations.at(k) == PlotLogic::Relation::Equal)
                continue;
            const double a = values[0].at(k);
            const double b = values[1].at(k);
            const double c = values[2].at(k);
            const double d = values[3].at(k);
            const double x = qMax(magnitude(left.value(k, undefined) - 2 * a + b),
                                  magnitude(right.value(k, undefined) - 2 * c + d));
            const double y = qMax(magnitude(bottom.value(k, undefined) - 2 * a + d),
                                  magnitude(top.value(k, undefined) - 2 * c + b));
            const double nearest = qMin(qMin(qAbs(a), qAbs(b)), qMin(qAbs(c), qAbs(d)));
            near = nearest <= x + y;
        }
        if (!near)
            return Status::None;
    } else if (!comparisonsCanChangeRegion(corners, values)) {
        return Status::None;
    }
    if (candidates.size() > maxCellCrossings) {
        m_limited = true;
        return Status::None;
    }

    const Point center{xAt(cell.i) + m_xStep / 2, yAt(cell.j) + m_yStep / 2};
    bool simple = candidates.size() == 1 && !m_truth.relations.contains(PlotLogic::Relation::Equal);
    if (simple) {
        const qsizetype k = candidates.first();
        int crossedEdges = 0;
        for (int i = 0; i < 4; ++i) {
            const double a = values[i].at(k);
            const double b = values[(i + 1) % 4].at(k);
            crossedEdges += straddles(qMin(a, b), qMax(a, b));
        }
        simple = crossedEdges == 2;
    }
    if (simple) {
        // A single contour between two edges needs no center probe to
        // find which edges it joins.
        samples[4] = {center, QVector<double>(count)};
        for (qsizetype k = 0; k < count; ++k) {
            samples[4].values[k] = values[0].at(k) / 4 + values[1].at(k) / 4 + values[2].at(k) / 4
                + values[3].at(k) / 4;
        }
    } else {
        if (!affordable(center))
            return Status::None;
        if (!value(center))
            return Status::NeedValue;
        samples[4] = {center, comparisonsAt(center)};
    }
    if (samples[4].values.size() != count)
        return Status::None;

    // Keep the existing domain and jump handling when the smooth model is
    // unsuitable. Check the edges with the same probes used for equations.
    for (qsizetype k = 0; k < count; ++k) {
        const bool equation = m_truth.relations.at(k) == PlotLogic::Relation::Equal;
        const bool missing = std::isnan(samples[4].values.at(k));
        double largest = 0;
        for (Sample& sample : samples) {
            double& v = sample.values[k];
            if (std::isnan(v) != missing || std::isinf(v))
                return Status::None;
            if (equation && !missing)
                v = logicValue(k, v, sample.point) < 0 ? 0 : 1;
            if (equation && v != samples[0].values.at(k) && !missing)
                return Status::None;
            if (!missing)
                largest = qMax(largest, qAbs(v));
        }
        if (largest == 0)
            continue;
        // A shared power of two prevents overflow in interpolation without
        // rounding similar values to a common absolute tolerance.
        const double scale = std::scalbn(1.0, std::ilogb(largest));
        for (Sample& sample : samples)
            sample.values[k] = normalizeComparison(sample.values.at(k), scale, false);

        if (equation || m_chainConstant.at(k) || candidates.contains(k))
            continue;
        if ((samples[4].values.at(k) < 0 && samples[0].values.at(k) >= 0)
            || (samples[4].values.at(k) > 0 && samples[0].values.at(k) <= 0)) {
            candidates.append(k);
        }
    }
    if (candidates.isEmpty())
        return Status::None;
    if (candidates.size() > maxCellCrossings) {
        m_limited = true;
        return Status::None;
    }

    std::array<ComparisonRoots, 4> perimeter;
    std::array<ComparisonRoots, 4> spokes;
    for (int i = 0; i < 4; ++i) {
        const Status edge = comparisonEdge(corners[i], corners[(i + 1) % 4], true, false, perimeter[i]);
        if (edge != Status::Found)
            return edge == Status::NeedValue ? edge : Status::None;
        if (!simple) {
            const Status spoke = comparisonEdge(corners[i], center, false, closedInside, spokes[i]);
            if (spoke != Status::Found)
                return spoke == Status::NeedValue ? spoke : Status::None;
        }
    }

    struct Part {
        Point a;
        Point b;
        qsizetype comparison;
        bool included;
    };
    QVector<Part> parts;
    const auto collect = [&](const Point& a, const Point& b, qsizetype comparison, bool included) {
        if (!(a == b))
            parts.append({a, b, comparison, included});
    };
    std::array<Triangle, 4> triangles;
    for (int i = 0; i < 4; ++i) {
        const int next = (i + 1) % 4;
        Triangle& triangle = triangles[i];
        triangle = {{samples[i], samples[next], samples[4]}, {perimeter[i], spokes[next], spokes[i]}};
        for (int corner = 0; corner < 3; ++corner)
            triangle.samples[corner].corner = corner;
        fitCrossings(triangle, candidates);
        traceTriangle(triangle, m_truth, candidates, collect);
    }
    if (parts.isEmpty())
        return Status::None;
    const auto vertexAt = [&](const Point& point, qsizetype comparison) {
        for (int i = 0; i < 4; ++i) {
            if (point == corners[i])
                m_segmentSamples.insert({cell.i + (i == 1 || i == 2), cell.j + (i >= 2)});
        }
        // Reuse vertices on shared edges, including when several crossings
        // fit on one edge. The comparison is part of the key so even two
        // crossings that round to the same coordinate stay separate.
        const auto key = std::make_pair(point, comparison);
        const auto found = m_comparisonVertices.constFind(key);
        if (found != m_comparisonVertices.constEnd())
            return Vertex{*found, 0, Vertex::Comparison};
        const qsizetype index = m_comparisonVertices.size();
        m_comparisonVertices.insert(key, index);
        return Vertex{index, 0, Vertex::Comparison};
    };
    for (const Part& part : std::as_const(parts)) {
        addSegment(vertexAt(part.a, part.comparison), QPointF(part.a.x, part.a.y),
                   vertexAt(part.b, part.comparison), QPointF(part.b.x, part.b.y),
                   part.included ? Membership::Included : Membership::Excluded);
    }
    for (const Triangle& triangle : triangles)
        fillTriangle(triangle, m_truth, m_polygons);
    m_comparisonCells.insert(cell);
    return Status::Found;
}
