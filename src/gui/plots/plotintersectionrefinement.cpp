// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotintersectionrefinement.h"

#include "gui/plots/plotsampler.h"
#include "math/quantity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <tuple>

namespace PlotIntersections {
namespace {

using Value = ImplicitPlotSampler::WideValue;
using Evaluated = PlotTrace::Expression::Point;
using Field = PlotTrace::Expression::Field;
using SampleAt = std::function<Value(double)>;

const Value undefined{std::numeric_limits<double>::quiet_NaN(), 0};
constexpr double fractionTolerance = 8 * std::numeric_limits<double>::epsilon();
constexpr double tangentResidual = 1e-24;
constexpr double crossingResidual = 1e-11;
constexpr double targetErrorPx = 0.1;
constexpr int maxProbes = 768;

bool finite(Value value)
{
    return std::isfinite(value.mantissa);
}

bool zero(Value value)
{
    return value.mantissa == 0;
}

bool opposite(Value a, Value b)
{
    return finite(a) && finite(b) && a.mantissa != 0 && b.mantissa != 0
        && std::signbit(a.mantissa) != std::signbit(b.mantissa);
}

double scaled(Value value, int exponent)
{
    if (!finite(value) || zero(value))
        return value.mantissa;
    const auto difference = qint64(value.exponent) - exponent;
    return value.mantissa * std::pow(10., qBound(-300LL, difference, 300LL));
}

int exponentOf(Value value)
{
    return finite(value) && !zero(value) ? value.exponent : std::numeric_limits<int>::min();
}

double relativeTo(Value value, Value reference)
{
    return std::abs(scaled(value, reference.exponent) / reference.mantissa);
}

bool smaller(Value a, Value b)
{
    return zero(a) ? !zero(b) : !zero(b) && relativeTo(a, b) < 1;
}

double asDouble(const HNumber& value)
{
    return PlotSampler::valueOf(Quantity(value));
}

Value difference(const HNumber& a, const HNumber& b)
{
    return ImplicitPlotSampler::wideValueOf(a - b);
}

double length(const QPointF& point)
{
    return std::hypot(point.x(), point.y());
}

struct Interval {
    HNumber first;
    HNumber last;
    HNumber span;

    Interval(HNumber a, HNumber b) : first(std::move(a)), last(std::move(b)), span(last - first) {}

    HNumber at(const HNumber& t) const
    {
        if (t <= HNumber(0))
            return first;
        if (t >= HNumber(1))
            return last;
        // Anchor at the nearer end. This also keeps detail near zero when
        // the other end has a large coordinate.
        return t < HNumber("0.5") ? first + span * t : last - span * (HNumber(1) - t);
    }
    HNumber at(double t) const { return at(PlotTrace::number(t)); }

};

struct Sample {
    double t;
    Value value;
};

struct Root {
    double t;
    double uncertainty;
    bool touching = false;
};

std::optional<Root> bisect(const SampleAt& at, Sample left, Sample right)
{
    const Value leftReference = left.value;
    const Value rightReference = right.value;
    const Value reference = smaller(left.value, right.value) ? right.value : left.value;
    const auto converged = [&](Value a, Value b) {
        return relativeTo(a, leftReference) < 0.0625 && relativeTo(b, rightReference) < 0.0625;
    };
    for (int step = 0; step < 80; ++step) {
        const double width = right.t - left.t;
        const Sample& best = smaller(left.value, right.value) ? left : right;
        if (width <= fractionTolerance) {
            if (converged(left.value, right.value) && relativeTo(best.value, reference) < crossingResidual)
                return Root{best.t, width};
            break;
        }
        const int exponent = qMax(exponentOf(left.value), exponentOf(right.value));
        const double a = scaled(left.value, exponent);
        const double b = scaled(right.value, exponent);
        const double fraction = a / (a - b);
        const bool useSecant = step < 4 || (fraction >= 0.2 && fraction <= 0.8);
        const double t = left.t + width * (useSecant ? fraction : 0.5);
        const double probe = t > left.t && t < right.t ? t : left.t + width / 2;
        const Value value = at(probe);
        if (!finite(value))
            break;
        if (zero(value))
            return Root{probe, 0};

        // Certify a narrow sign bracket before accepting a fast secant.
        if (step < 8 && relativeTo(value, reference) < 1e-13) {
            const double radius = qMax(fractionTolerance, width * 1e-13);
            const double lo = qMax(left.t, probe - radius);
            const double hi = qMin(right.t, probe + radius);
            const Value low = at(lo);
            const Value high = at(hi);
            if (zero(low))
                return Root{lo, 0};
            if (zero(high))
                return Root{hi, 0};
            if (opposite(low, high) && converged(low, high))
                return Root{probe, hi - lo};
        }
        if (opposite(left.value, value))
            right = {probe, value};
        else
            left = {probe, value};
    }
    return std::nullopt;
}

// Minimize the signed field, so a dip through zero gives two brackets
// even when all of the original samples had the same sign.
Sample minimum(const SampleAt& at, Sample left, Sample center, Sample right)
{
    const int exponent = qMax(exponentOf(left.value), exponentOf(right.value));
    const double sign = std::signbit(left.value.mantissa) ? -1 : 1;
    const auto score = [&](Sample sample) { return sign * scaled(sample.value, exponent); };
    Sample best = center;
    Sample previous = left;
    Sample older = right;
    double movement = right.t - left.t;
    const double outer = qMax(score(left), score(right));
    for (int iteration = 0; iteration < 72; ++iteration) {
        const double width = right.t - left.t;
        if (width <= 4 * fractionTolerance)
            break;
        // Two brackets are enough. And a dozen steps get far closer to zero
        // than this, if there is one.
        if (score(best) < 0 || (iteration >= 12 && score(best) > 1e-3 * outer))
            break;
        const double a = best.t - previous.t;
        const double b = best.t - older.t;
        const double p = a * (score(best) - score(older));
        const double q = b * (score(best) - score(previous));
        const double divisor = 2 * (p - q);
        const double offset = divisor == 0 ? 0 : (b * p - a * q) / divisor;
        double t = best.t + offset;
        if (!(t > left.t + fractionTolerance && t < right.t - fractionTolerance)
            || std::abs(offset) >= movement / 2 || std::abs(offset) < fractionTolerance) {
            const double edge = best.t - left.t > right.t - best.t ? left.t : right.t;
            t = best.t + 0.3819660112501051 * (edge - best.t);
        }
        if (t == best.t)
            break;
        const Sample next{t, at(t)};
        if (!finite(next.value))
            break;
        movement = std::abs(t - best.t);
        if (score(next) < score(best)) {
            if (t < best.t)
                right = best;
            else
                left = best;
            older = previous;
            previous = best;
            best = next;
        } else {
            if (t < best.t)
                left = next;
            else
                right = next;
            if (score(next) < score(previous) || previous.t == best.t) {
                older = previous;
                previous = next;
            } else if (score(next) < score(older) || older.t == previous.t) {
                older = next;
            }
        }
    }
    return best;
}

enum class Contact { Unclear, Apart, Together };

// How two curves compare along a window, from their signed difference at
// a number of positions in it. Curves that stay apart show a difference of
// one sign that barely changes. Near a crossing or a tangency it changes
// a lot, however small it is, so those stay unclear.
Contact contactAlong(qsizetype positions, const std::function<Value(qsizetype)>& differenceAt)
{
    std::optional<Value> least;
    std::optional<Value> most;
    bool together = false;
    for (qsizetype i = 0; i < positions; ++i) {
        // Start from both ends, where most crossings show.
        const Value value = differenceAt(i == 0 ? 0 : i == 1 ? positions - 1 : i - 1);
        if (!finite(value))
            return Contact::Unclear;
        if (zero(value)) {
            if (least)
                return Contact::Unclear;
            together = true;
            continue;
        }
        if (together || (least && opposite(*least, value)))
            return Contact::Unclear;
        if (!least || smaller(value, *least))
            least = value;
        if (!most || smaller(*most, value))
            most = value;
        if (relativeTo(*most, *least) > 1.5)
            return Contact::Unclear;
    }
    return together ? Contact::Together : least ? Contact::Apart : Contact::Unclear;
}

struct ScalarRoots {
    QVector<Root> points;
    bool overlap = false;
};

ScalarRoots scalarRoots(const SampleAt& at, bool hasSpan)
{
    ScalarRoots roots;
    const Sample left{0, at(0)};
    if (!hasSpan) {
        if (zero(left.value))
            roots.points.append({0, 0});
        return roots;
    }
    const Sample center{0.5, at(0.5)};
    const Sample right{1, at(1)};
    const Sample samples[] = {left, center, right};
    if (zero(left.value) && zero(center.value) && zero(right.value)
        && zero(at(0.25)) && zero(at(0.75))) {
        roots.overlap = true;
        return roots;
    }
    for (const Sample& sample : samples) {
        if (!zero(sample.value))
            continue;
        // An edge of a coincident interval is not an isolated intersection.
        const double spacing = 0.03125;
        const auto alongOverlap = [&](double direction) {
            const double t = sample.t + direction * spacing;
            const double u = t + direction * spacing;
            return t >= 0 && t <= 1 && u >= 0 && u <= 1 && zero(at(t)) && zero(at(u));
        };
        if (alongOverlap(-1) || alongOverlap(1))
            roots.overlap = true;
        else
            roots.points.append({sample.t, 0});
    }
    for (size_t i = 1; i < std::size(samples); ++i) {
        if (opposite(samples[i - 1].value, samples[i].value)) {
            if (const auto root = bisect(at, samples[i - 1], samples[i]))
                roots.points.append(*root);
        }
    }

    if (!roots.points.isEmpty() || roots.overlap || !finite(left.value) || !finite(center.value)
        || !finite(right.value) || opposite(left.value, right.value) || opposite(left.value, center.value)) {
        return roots;
    }
    if (contactAlong(std::size(samples), [&](qsizetype i) { return samples[i].value; }) == Contact::Apart)
        return roots;
    const int exponent = qMax(exponentOf(left.value), exponentOf(right.value));
    const double a = scaled(left.value, exponent);
    const double b = scaled(center.value, exponent);
    const double c = scaled(right.value, exponent);
    const double sign = std::signbit(a) ? -1 : 1;
    const double bend = (a - b) + (c - b);
    if (!(sign * bend > 0))
        return roots;
    const double vertex = 0.5 + (a - c) / (4 * bend);
    if (!(smaller(center.value, left.value) && smaller(center.value, right.value))
        && !(vertex > 0 && vertex < 1)) {
        return roots;
    }

    Sample seed = center;
    if (vertex > 0 && vertex < 1 && vertex != center.t) {
        const Value value = at(vertex);
        if (!finite(value))
            return roots;
        if (opposite(value, left.value) || smaller(value, center.value))
            seed = {vertex, value};
    }
    if (!opposite(seed.value, left.value) && !smaller(seed.value, left.value)
        && !smaller(seed.value, right.value)) {
        return roots;
    }
    // When the fitted vertex is already on the opposite side, use it to
    // bracket both roots. Otherwise refine the location of the extremum.
    const Sample bottom = opposite(seed.value, left.value) || zero(seed.value) ? seed
                                                                              : minimum(at, left, seed, right);
    if (opposite(left.value, bottom.value) && opposite(bottom.value, right.value)) {
        if (const auto root = bisect(at, left, bottom))
            roots.points.append(*root);
        if (const auto root = bisect(at, bottom, right))
            roots.points.append(*root);
    } else {
        const Value reference = smaller(left.value, right.value) ? left.value : right.value;
        if (zero(bottom.value) || relativeTo(bottom.value, reference) < tangentResidual)
            roots.points.append({bottom.t, 8 * fractionTolerance, true});
    }
    return roots;
}

// Two curves that go along each other, over positions from 0 to 1.
struct Comparison {
    QVector<Root> roots;
    QVector<std::pair<double, double>> shared;
    bool overlap = false;
};

// Takes their signed difference in pixels. A rough one has the right sign.
// A difference up to noise could be roundoff. The ends of a shared arc only
// matter for curves with parameters, which other pieces can meet again.
Comparison compareAlong(const SampleAt& roughDifferenceAt, const SampleAt& differenceAt, double noise, bool findEnds)
{
    Comparison result;
    constexpr double positions[] = {0.125, 0.375, 0.625, 0.875};
    const auto contact = contactAlong(std::size(positions), [&](qsizetype i) { return roughDifferenceAt(positions[i]); });
    if (contact == Contact::Apart)
        return result;
    const auto negligible = [&](double t) {
        const Value value = differenceAt(t);
        return finite(value) && std::abs(scaled(value, 0)) <= noise;
    };
    if ((contact == Contact::Together || std::all_of(std::begin(positions), std::end(positions), negligible))
        && (!findEnds || (negligible(0) && negligible(1)))) {
        result.overlap = true;
        result.shared.append({0, 1});
        return result;
    }

    for (int quarter = 0; quarter < 4; ++quarter) {
        const auto at = [quarter](double t) { return (quarter + t) / 4; };
        const ScalarRoots found = scalarRoots([&](double t) { return differenceAt(at(t)); }, true);
        for (const Root& root : found.points)
            result.roots.append({at(root.t), root.uncertainty / 4, root.touching});
        if (found.overlap) {
            result.overlap = true;
            if (negligible(at(0)) && negligible(at(0.5)) && negligible(at(1)))
                result.shared.append({at(0), at(1)});
        }
    }
    // The end of a shared arc is not an isolated intersection.
    result.roots.removeIf([&](const Root& root) {
        return std::any_of(result.shared.cbegin(), result.shared.cend(),
            [&](const auto& arc) { return root.t >= arc.first && root.t <= arc.second; });
    });
    return result;
}

// A small distance between the curves is insufficient at a minimum.
// Continue in calculator precision to distinguish a zero from a positive
// minimum that was smaller than the double-precision search could resolve.
std::optional<HNumber> verifyTouch(const std::function<Value(const HNumber&)>& valueAt,
                                  const Interval& interval, const Root& root)
{
    HNumber at = interval.at(root.t);
    const HNumber roundingWidth = HMath::abs(interval.span) * PlotTrace::number(root.uncertainty);
    for (const char* fraction : {"1e-4", "1e-8", "1e-12", "1e-16", "1e-20", "1e-24", "1e-28"}) {
        const Value center = valueAt(at);
        if (zero(center))
            return at;
        const HNumber step = HMath::abs(interval.span) * HNumber(fraction);
        if (!finite(center) || at - step < interval.first || at + step > interval.last)
            continue;
        const Value left = valueAt(at - step);
        const Value right = valueAt(at + step);
        if (!finite(left) || !finite(right))
            return std::nullopt;
        const int exponent = qMax(exponentOf(left), qMax(exponentOf(center), exponentOf(right)));
        const double a = scaled(left, exponent);
        const double b = scaled(center, exponent);
        const double c = scaled(right, exponent);
        const double offset = (a - c) / (2 * ((a - b) + (c - b)));
        if (std::abs(offset) <= 1) {
            const HNumber next = at + step * PlotTrace::number(offset);
            if (const Value checked = valueAt(next); finite(checked) && smaller(checked, center))
                at = next;
        }
    }
    // Rounding to a number of digits never gives zero.
    const HNumber origin(0);
    if (origin >= interval.first && origin <= interval.last
        && HMath::abs(at) <= roundingWidth && zero(valueAt(origin))) {
        return origin;
    }
    const double coordinate = asDouble(at);
    if (std::isfinite(coordinate)) {
        const HNumber rounded(QByteArray::number(coordinate, 'g', 15).constData());
        if (rounded >= interval.first && rounded <= interval.last
            && HMath::abs(rounded - at) <= roundingWidth && zero(valueAt(rounded))) {
            return rounded;
        }
    }
    if (zero(valueAt(at)))
        return at;
    return std::nullopt;
}

using PairValue = std::array<Value, 2>;
struct Location {
    HNumber u;
    HNumber v;

    explicit Location(QPointF seed) : u(PlotTrace::number(seed.x())), v(PlotTrace::number(seed.y())) {}
    Location(HNumber u, HNumber v) : u(std::move(u)), v(std::move(v)) {}
};

using System = std::function<PairValue(const Location&)>;

bool finite(const PairValue& values)
{
    return finite(values[0]) && finite(values[1]);
}

struct Jacobian {
    QPointF du;
    QPointF dv;
    std::array<int, 2> scale;
};

// Differences are taken on the normalized, local variables. Each field
// is independently scaled by the magnitude of its variation.
std::optional<Jacobian> derivative(const System& system, const Location& at, double h)
{
    const HNumber delta = PlotTrace::number(h);
    const HNumber u0 = qMax(HNumber(0), at.u - delta);
    const HNumber u1 = qMin(HNumber(1), at.u + delta);
    const HNumber v0 = qMax(HNumber(0), at.v - delta);
    const HNumber v1 = qMin(HNumber(1), at.v + delta);
    const auto left = system({u0, at.v});
    const auto right = system({u1, at.v});
    const auto down = system({at.u, v0});
    const auto up = system({at.u, v1});
    if (!finite(left) || !finite(right) || !finite(down) || !finite(up))
        return std::nullopt;
    const double uWidth = asDouble(u1 - u0);
    const double vWidth = asDouble(v1 - v0);
    Jacobian jacobian;
    for (size_t i = 0; i < 2; ++i) {
        int exponent = qMax(qMax(exponentOf(left[i]), exponentOf(right[i])),
                            qMax(exponentOf(down[i]), exponentOf(up[i])));
        if (exponent == std::numeric_limits<int>::min())
            exponent = 0;
        jacobian.scale[i] = exponent;
        const double du = (scaled(right[i], exponent) - scaled(left[i], exponent)) / uWidth;
        const double dv = (scaled(up[i], exponent) - scaled(down[i], exponent)) / vWidth;
        if (i == 0) {
            jacobian.du.setX(du);
            jacobian.dv.setX(dv);
        } else {
            jacobian.du.setY(du);
            jacobian.dv.setY(dv);
        }
    }
    return jacobian;
}

QPointF scaled(const PairValue& values, const Jacobian& jacobian)
{
    return {scaled(values[0], jacobian.scale[0]), scaled(values[1], jacobian.scale[1])};
}

struct SystemRoot {
    Location at;
    double uncertainty;
    bool singular;
};

// Where a Newton search stands when a slice ends. Going through all of its
// steps again would leave less time for new ones in each slice.
struct Descent {
    Location at;
    double lastStep = 1;
    int iteration = 0;
    bool finished = false;
    std::optional<SystemRoot> root = {};

    explicit Descent(const Location& seed) : at(seed) {}
};

std::optional<SystemRoot> newton(const System& system, Descent& descent)
{
    Location& at = descent.at;
    double& lastStep = descent.lastStep;
    for (; descent.iteration < 56; ++descent.iteration) {
        const PairValue values = system(at);
        if (!finite(values))
            return std::nullopt;
        const double h = qBound(1e-8, lastStep / 16, 1e-3);
        const auto jacobian = derivative(system, at, h);
        if (!jacobian)
            return std::nullopt;
        const QPointF du = jacobian->du;
        const QPointF dv = jacobian->dv;
        const auto cross = [](QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); };
        const double determinant = cross(du, dv);
        const double norm = QPointF::dotProduct(du, du) + QPointF::dotProduct(dv, dv);
        const double relative = std::abs(determinant) / qMax(std::numeric_limits<double>::min(), norm);
        const QPointF residual = scaled(values, *jacobian);
        const double error = length(residual);
        if (zero(values[0]) && zero(values[1]))
            return SystemRoot{at, fractionTolerance, relative < 1e-7};
        if (relative < 1e-17)
            return std::nullopt;
        const QPointF move{-cross(residual, dv) / determinant, -cross(du, residual) / determinant};
        const double size = length(move);
        const double fieldError = qMax(std::abs(residual.x()) / qMax(std::abs(du.x()), std::abs(dv.x())),
                                       std::abs(residual.y()) / qMax(std::abs(du.y()), std::abs(dv.y())));
        if (size <= 1e-13 && fieldError <= (relative < 1e-7 ? 1e-24 : 1e-14)
            && ((at.u > HNumber(0) && at.u < HNumber(1) && at.v > HNumber(0) && at.v < HNumber(1))
                || fieldError <= 1e-29)) {
            return SystemRoot{at, qMax(relative < 1e-7 ? 2e-13 : fractionTolerance, 4 * size), relative < 1e-7};
        }
        bool improved = false;
        for (double damping = qMin(1., 0.4 / size); damping >= 1. / 128; damping /= 2) {
            const Location next{qBound(HNumber(0), at.u + PlotTrace::number(damping * move.x()), HNumber(1)),
                                qBound(HNumber(0), at.v + PlotTrace::number(damping * move.y()), HNumber(1))};
            if (next.u == at.u && next.v == at.v)
                break;
            const auto checked = system(next);
            // Steps that stop at the edge of the search improve less and
            // less when the root is in the next window, or in none.
            if (finite(checked) && length(scaled(checked, *jacobian)) < (1 - damping / 8) * error) {
                lastStep = std::hypot(asDouble(next.u - at.u), asDouble(next.v - at.v));
                at = next;
                improved = true;
                break;
            }
        }
        if (!improved)
            return std::nullopt;
    }
    return std::nullopt;
}

struct Projection {
    bool adjustU;
    size_t field;
    double slope;
    int scale;
};

std::optional<Projection> projectionAt(const System& system, const Location& seed)
{
    const auto d = derivative(system, seed, 0.001);
    if (!d)
        return std::nullopt;
    const bool adjustU = length(d->du) >= length(d->dv);
    const QPointF column = adjustU ? d->du : d->dv;
    const size_t field = std::abs(column.x()) >= std::abs(column.y()) ? 0 : 1;
    const double slope = field == 0 ? column.x() : column.y();
    if (slope == 0)
        return std::nullopt;
    return Projection{adjustU, field, slope, d->scale[field]};
}

std::optional<Location> project(const std::function<Value(const Location&)>& field, Location at,
                                const Projection& projection, double tolerance = 1e-34)
{
    HNumber& across = projection.adjustU ? at.u : at.v;
    double slope = projection.slope;
    HNumber previous = across;
    double last = 0;
    for (int step = 0; step < 16; ++step) {
        const auto residual = field(at);
        if (!finite(residual))
            break;
        const double value = scaled(residual, projection.scale);
        if (zero(residual) || std::abs(value / projection.slope) <= tolerance)
            return at;
        if (step > 0) {
            const double moved = asDouble(across - previous);
            if (moved != 0 && value != last)
                slope = (value - last) / moved;
        }
        const double correction = value / slope;
        if (!std::isfinite(correction) || std::abs(correction) > 0.6)
            break;
        const HNumber next = qBound(HNumber(0), across - PlotTrace::number(correction), HNumber(1));
        if (next == across)
            break;
        previous = across;
        last = value;
        across = next;
    }
    return std::nullopt;
}

std::optional<PlotLogic::Truth> membership(const Model& model, const Field& field, qsizetype comparison,
                                           const HNumber& x, QDeadlineTimer deadline)
{
    using Truth = PlotLogic::Truth;
    if (!model.expression.hasBoundary())
        return Truth::True;
    if (model.expression.angularCutComparison(comparison))
        return model.expression.angularCutAt(x, deadline);
    if (const auto included = model.expression.boundaryAt(field, comparison))
        return *included ? Truth::True : Truth::False;
    return std::nullopt;
}

bool onAngularCut(const PlotTrace::View& view, const Segment& segment)
{
    if (view.scales.y != PlotScale::Linear)
        return false;
    const double cut = view.transform().toScreen(QPointF(view.range.xMin, 0)).y();
    return std::abs(segment.a.y() - cut) <= 1e-6 && std::abs(segment.b.y() - cut) <= 1e-6
        && view.coordinates(QPointF(qMax(segment.a.x(), segment.b.x()), cut)).x() > 0;
}

bool inView(const PlotTrace::View& view, const QPointF& point)
{
    return PlotAxis::representable(view.scales.x, point.x()) && PlotAxis::representable(view.scales.y, point.y())
        && view.graph.contains(view.screen(point));
}

bool onSegment(const Model& model, const Segment& segment, const PlotTrace::View& view, const QPointF& point)
{
    if (model.curve.equation.kind == PlotEquation::Kind::Function) {
        const double x = point.x();
        if (x < segment.first || x > segment.last)
            return false;
    }
    return distance(view.screen(point), segment) <= candidateMargin;
}

Point makePoint(const Evaluated& point)
{
    return {point.coordinates, point.numbers.x, point.numbers.y, {}, {}};
}

Member memberAt(const Model& model, const Evaluated& point, HNumber parameter, double uncertainty)
{
    Member member{model.curve.id, {}, {}};
    if (model.curve.equation.curve())
        member.parameters.append({std::move(parameter), point.numbers.radius, uncertainty});
    return member;
}

// Signed, as pixels go down where values go up.
QPointF unitsPerPixel(const PlotTrace::View& view, const QPointF& coordinates)
{
    const auto unit = [](PlotScale scale, double perPixel, double value) {
        return scale == PlotScale::Linear ? perPixel : perPixel * std::abs(value) * std::log(10.);
    };
    return {unit(view.scales.x, view.range.width() / view.graph.width(), coordinates.x()),
            -unit(view.scales.y, view.range.height() / view.graph.height(), coordinates.y())};
}

// Part of a curve by the pixel coordinate in which it advances.
struct Track {
    bool vertical;
    // Both ascend, but the parameter can descend.
    QVector<double> pixels;
    QVector<double> parameters;

    double pixel(const QPointF& screen) const { return vertical ? screen.y() : screen.x(); }
    const HNumber& along(const Evaluated& point) const { return vertical ? point.numbers.y : point.numbers.x; }
    const HNumber& across(const Evaluated& point) const { return vertical ? point.numbers.x : point.numbers.y; }
    double along(const QPointF& point) const { return vertical ? point.y() : point.x(); }
    double across(const QPointF& point) const { return vertical ? point.x() : point.y(); }

    // Returns nothing for pieces that turn back.
    static std::optional<Track> over(const QVector<Segment>& segments, bool vertical)
    {
        Track track{vertical, {}, {}};
        for (const Segment& segment : segments) {
            for (const Segment& chord : segment.chords()) {
                if (track.pixels.isEmpty()) {
                    track.pixels.append(track.pixel(chord.a));
                    track.parameters.append(chord.first);
                }
                track.pixels.append(track.pixel(chord.b));
                track.parameters.append(chord.last);
            }
        }
        if (track.pixels.constFirst() > track.pixels.constLast()) {
            std::reverse(track.pixels.begin(), track.pixels.end());
            std::reverse(track.parameters.begin(), track.parameters.end());
        }
        const bool finite = std::all_of(track.parameters.cbegin(), track.parameters.cend(),
                                        [](double value) { return std::isfinite(value); });
        if (!finite || std::adjacent_find(track.pixels.cbegin(), track.pixels.cend(), std::greater_equal<double>())
                           != track.pixels.cend()) {
            return std::nullopt;
        }
        return track;
    }
};

// Where a curve crosses the line across a window at one position along it,
// and how far the other curve is from there in pixels.
struct Crosscut {
    HNumber across;
    double difference;
};

using Crosscuts = std::map<double, Crosscut>;

// Somewhere to look for a crosscut between two others.
std::optional<HNumber> interpolated(const Crosscuts& cuts, double t)
{
    const auto next = cuts.upper_bound(t);
    if (next == cuts.cbegin() || next == cuts.cend())
        return std::nullopt;
    const auto previous = std::prev(next);
    const HNumber& from = previous->second.across;
    return from + (next->second.across - from)
        * PlotTrace::number((t - previous->first) / (next->first - previous->first));
}

void boundUncertainty(Point& point, const Evaluated& low, const Evaluated& high)
{
    point.uncertainty = {qMax(std::abs(asDouble(low.numbers.x - point.x)), std::abs(asDouble(high.numbers.x - point.x))),
                         qMax(std::abs(asDouble(low.numbers.y - point.y)), std::abs(asDouble(high.numbers.y - point.y)))};
}

} // namespace

HNumber Model::parameter(double value) const
{
    if (curve.restriction)
        return curve.restriction->parameter(value);
    if (curve.equation.curve()) {
        if (value == domain.lower && domain.lowerIncluded)
            return bounds[0];
        if (value == domain.upper && domain.upperIncluded)
            return bounds[1];
    }
    return PlotTrace::number(value);
}

struct Refinement::Probes {
    // A default HNumber is NaN, which has no order, so it can't be in a key.
    std::map<std::tuple<int, HNumber>, std::optional<Evaluated>> points;
    std::map<std::tuple<int, HNumber, HNumber>, std::optional<Field>> fields;
    QDeadlineTimer deadline;
    int* evaluations = nullptr;
    qsizetype evaluated = 0;
    bool limited = false;
    bool windowChecked = false;
    QVector<Segment> chords;
    qsizetype nextChord = 0;
    // The values of each comparison along the chord that the deadline
    // stopped. The next slice searches it again from the start, and these
    // values make that quick.
    std::map<std::pair<qsizetype, double>, Value> chordValues;
    Refined accumulated;
    // What one search has found so far, for each pair of comparisons of two
    // implicit curves. Every slice builds on the same numbers.
    struct Progress {
        Crosscuts rough;
        Crosscuts accurate;
        // How the first field changes across the window, and how much the
        // second one changes in a pixel.
        std::optional<Projection> projection;
        std::optional<Value> reference;
        std::optional<Descent> descent;
    };
    std::map<std::pair<qsizetype, qsizetype>, Progress> progress;

    bool available()
    {
        if (*evaluations <= 0 || points.size() + fields.size() >= maxProbes) {
            limited = true;
            return false;
        }
        if (deadline.hasExpired())
            return false;
        --*evaluations;
        return true;
    }

    // A value that the deadline may have cut short is not kept, and the next
    // slice evaluates it again. It does not count then, so that the last
    // evaluation of a pair does not get lost with what the pair found.
    bool keep()
    {
        if (!deadline.hasExpired())
            return true;
        ++*evaluations;
        return false;
    }

    std::optional<Evaluated> point(const Model& model, const HNumber& t)
    {
        const bool parametric = model.curve.equation.curve();
        if (model.curve.restriction ? !model.curve.restriction->contains(t)
            : parametric && (t < model.bounds[0] || t > model.bounds[1]
            || (t == model.bounds[0] && !model.domain.lowerIncluded)
            || (t == model.bounds[1] && !model.domain.upperIncluded))) {
            return std::nullopt;
        }
        const std::tuple key{model.curve.id, t};
        const auto cached = points.find(key);
        if (cached != points.end())
            return cached->second;
        if (!available())
            return std::nullopt;
        const auto value = parametric ? model.expression.evaluateParametric(t, deadline)
                                      : model.expression.evaluateFunction(t, deadline);
        if (!keep())
            return value;
        points.emplace(key, value);
        ++evaluated;
        return value;
    }

    std::optional<Field> field(const Model& model, const HNumber& x, const HNumber& y)
    {
        const std::tuple key{model.curve.id, x, y};
        const auto cached = fields.find(key);
        if (cached != fields.end())
            return cached->second;
        if (!available())
            return std::nullopt;
        const auto value = model.expression.evaluateImplicit(x, y, deadline);
        if (!keep())
            return value;
        fields.emplace(key, value);
        ++evaluated;
        return value;
    }

    // Compares the curves at the ends and the original knots of a window,
    // the positions that the sampler placed, before its chords are searched
    // one by one.
    Contact windowContact(const PlotTrace::View& view, const Model& a, const Segment& segment,
                          const Model& b, const Geometry& geometry, const QVector<int>& nearby)
    {
        if (segment.knots.isEmpty())
            return Contact::Unclear;
        QVector<HNumber> stops{a.parameter(segment.first)};
        for (const ChordEnd& knot : segment.knots)
            stops.append(a.parameter(knot.parameter));
        stops.append(a.parameter(segment.last));
        const auto nearB = [&](const HNumber& t) {
            const auto p = point(a, t);
            return p && std::any_of(nearby.cbegin(), nearby.cend(),
                [&](int index) { return onSegment(b, geometry.at(index), view, p->coordinates); });
        };
        bool apart = true;
        bool together = false;
        bool noValues = false;
        const qsizetype comparisons = b.implicit() ? b.expression.comparisonCount() : 1;
        for (qsizetype i = 0; i < comparisons; ++i) {
            if (b.implicit() && b.expression.constantComparison(i))
                continue;
            if (b.expression.angularCutComparison(i) && std::none_of(nearby.cbegin(), nearby.cend(),
                [&](int index) { return onAngularCut(view, geometry.at(index)); })) {
                continue;
            }
            const auto valueAt = [&](qsizetype k) {
                const auto p = point(a, stops.at(k));
                if (!p)
                    return undefined;
                if (b.implicit()) {
                    const auto values = field(b, p->numbers.x, p->numbers.y);
                    return values ? values->at(i) : undefined;
                }
                const auto other = point(b, p->numbers.x);
                return other ? difference(p->numbers.y, other->numbers.y) : undefined;
            };
            const auto contact = contactAlong(stops.size(), valueAt);
            if (contact == Contact::Together && std::all_of(stops.cbegin(), stops.cend(), nearB)) {
                if (!b.expression.hasBoundary())
                    return Contact::Together;
                // The other comparisons of a region can still cross here.
                if (alongEdge(view, b, i, geometry, nearby, point(a, stops.at(stops.size() / 2)))) {
                    together = true;
                    continue;
                }
            }
            if (contact == Contact::Unclear && b.expression.hasBoundary()) {
                bool missing = true;
                for (qsizetype k = 0; k < stops.size() && missing; ++k)
                    missing = !finite(valueAt(k));
                if (missing) {
                    noValues = true;
                    continue;
                }
            }
            apart &= contact == Contact::Apart;
        }
        // Next to an edge that goes along the window, a comparison without
        // values has no crossing to find, as in r < 1/θ where θ is zero. That
        // takes values that are undefined, and not just out of reach.
        if (!apart || (noValues && (!together || limited || deadline.hasExpired())))
            return Contact::Unclear;
        return together ? Contact::Together : Contact::Apart;
    }

    // Whether a zero of a comparison is on the edge of the region, and not
    // just in an area where the comparison is zero all over.
    bool alongEdge(const PlotTrace::View& view, const Model& region, qsizetype comparison, const Geometry& geometry,
                   const QVector<int>& nearby, const std::optional<Evaluated>& point)
    {
        if (!point)
            return false;
        const auto values = field(region, point->numbers.x, point->numbers.y);
        return values && membership(region, *values, comparison, point->numbers.x, deadline)
            && leavesZeroField(view, region, comparison, geometry, nearby, *point);
    }

    bool leavesZeroField(const PlotTrace::View& view, const Model& model, qsizetype comparison,
                         const Geometry& geometry, const QVector<int>& nearby, const Evaluated& point)
    {
        return std::any_of(nearby.cbegin(), nearby.cend(), [&](int index) {
            const Segment& boundary = geometry.at(index);
            return onSegment(model, boundary, view, point.coordinates)
                && leavesZeroField(view, model, comparison, boundary, point);
        });
    }

    bool leavesZeroField(const PlotTrace::View& view, const Model& model, qsizetype comparison,
                         const Segment& boundary, const Evaluated& point)
    {
        const QPointF tangent = boundary.b - boundary.a;
        const double size = length(tangent);
        if (size == 0)
            return true;
        const QPointF screen = view.screen(point.coordinates);
        const QPointF normal(-tangent.y() / size, tangent.x() / size);
        for (double offset : {-1e-4, 1e-4}) {
            const QPointF coordinates = view.coordinates(screen + offset * normal);
            if (!std::isfinite(coordinates.x()) || !std::isfinite(coordinates.y()))
                return false;
            const auto checked = field(model, PlotTrace::number(coordinates.x()), PlotTrace::number(coordinates.y()));
            if (!checked || !finite(checked->at(comparison)) || zero(checked->at(comparison)))
                return false;
        }
        return true;
    }

    // Follow a transition in membership of the complete region. Only use
    // this fallback for a crossing of an accepted boundary neighborhood.
    // A one-sided contact and an uncertain end of a parameter interval
    // need a stronger witness than a membership bracket provides.
    void regionCrossings(const PlotTrace::View& view, const Model& a, const Segment& chord, const Model& b,
                         const Geometry& geometry, const QVector<int>& nearby, const Interval& span,
                         Refined& result)
    {
        if (sameCoordinates(chord.a, chord.b)
            || std::none_of(nearby.cbegin(), nearby.cend(), [&](int i) {
                   return !parallel(chord, geometry.at(i)) && closest(chord, geometry.at(i)).distance < 0.4;
               })) {
            return;
        }

        using Truth = PlotLogic::Truth;
        const auto truthAt = [&](const HNumber& t) -> std::optional<Truth> {
            const auto candidate = point(a, t);
            if (!candidate)
                return std::nullopt;
            const auto values = field(b, candidate->numbers.x, candidate->numbers.y);
            return values ? std::optional(b.expression.regionAt(*values)) : std::nullopt;
        };
        const double stops[]{0, 0.5, 1};
        for (size_t i = 1; i < std::size(stops) && !deadline.hasExpired(); ++i) {
            double left = stops[i - 1];
            double right = stops[i];
            const auto low = truthAt(span.at(left));
            const auto high = truthAt(span.at(right));
            if (!low || !high || (*low == Truth::True) == (*high == Truth::True))
                continue;
            bool valid = true;
            for (int step = 0; step < 52 && right - left > fractionTolerance; ++step) {
                const double middle = (left + right) / 2;
                const auto truth = truthAt(span.at(middle));
                if (!truth) {
                    valid = false;
                    break;
                }
                if ((*truth == Truth::True) == (*low == Truth::True))
                    left = middle;
                else
                    right = middle;
            }
            if (!valid)
                continue;
            const HNumber middle = span.at((left + right) / 2);
            const auto lowPoint = point(a, span.at(left));
            const auto highPoint = point(a, span.at(right));
            const auto middlePoint = point(a, middle);
            if (!lowPoint || !highPoint || !middlePoint
                || length(view.screen(lowPoint->coordinates) - view.screen(highPoint->coordinates)) > targetErrorPx
                || !inView(view, middlePoint->coordinates)) {
                continue;
            }
            Point approximate = makePoint(*middlePoint);
            boundUncertainty(approximate, *lowPoint, *highPoint);
            if (std::any_of(result.points.cbegin(), result.points.cend(),
                           [&](const Point& p) { return samePoint(p, approximate); })) {
                continue;
            }

            // The plotted contour and the membership bracket locate the
            // transition. Inclusion itself needs an exact witness inside
            // that bracket, independent of the last bisection direction.
            const double value = asDouble(middle);
            const HNumber lowBound = span.at(left);
            const HNumber highBound = span.at(right);
            const HNumber integral = HMath::round(middle);
            const HNumber witness = integral >= lowBound && integral <= highBound ? integral
                : HNumber(QByteArray::number(value, 'g', 15).constData());
            if (!std::isfinite(value) || witness < lowBound || witness > highBound) {
                result.precision = true;
                continue;
            }
            // A rounded parameter inside the bracket might lie on one
            // side of a jump. Require the transition to persist immediately
            // around the proposed witness, at evaluator precision.
            const HNumber delta = HMath::abs(span.span) * HNumber("1e-26");
            const auto before = truthAt(witness - delta);
            const auto after = truthAt(witness + delta);
            if (!before || !after || (*before == Truth::True) == (*after == Truth::True)) {
                if (!deadline.hasExpired())
                    result.precision = true;
                continue;
            }
            const auto p = point(a, witness);
            const auto member = truthAt(witness);
            if (!p || !member || !inView(view, p->coordinates)
                || !std::any_of(nearby.cbegin(), nearby.cend(),
                    [&](int index) { return onSegment(b, geometry.at(index), view, p->coordinates); })) {
                continue;
            }
            Point candidate = makePoint(*p);
            boundUncertainty(candidate, *lowPoint, *highPoint);
            candidate.members.append(memberAt(a, *p, witness, std::abs(asDouble(span.span)) * (right - left)));
            candidate.members.append({b.curve.id, *member == Truth::True, {}, *member == Truth::Undefined});
            result.points.append(std::move(candidate));
        }
    }

    Refined scalar(const PlotTrace::View& view, const Model& a, const Segment& segment,
                   const Model& b, const Geometry& geometry, const QVector<int>& nearby)
    {
        Refined result;
        if (!std::isfinite(segment.first) || !std::isfinite(segment.last))
            return result;
        const Interval span(a.parameter(segment.first), a.parameter(segment.last));
        const auto pointAt = [&](double t) { return point(a, span.at(t)); };
        const auto nearB = [&](const QPointF& p) {
            return std::any_of(nearby.cbegin(), nearby.cend(),
                [&](int index) { return onSegment(b, geometry.at(index), view, p); });
        };
        const bool region = b.implicit() && b.expression.hasBoundary();
        const auto continuousField = [&](const Evaluated& p, qsizetype i) {
            return leavesZeroField(view, b, i, geometry, nearby, p);
        };
        const qsizetype comparisons = b.implicit() ? b.expression.comparisonCount() : 1;
        for (qsizetype i = 0; i < comparisons && !deadline.hasExpired(); ++i) {
            if (b.implicit() && b.expression.constantComparison(i))
                continue;
            if (b.expression.angularCutComparison(i) && std::none_of(nearby.cbegin(), nearby.cend(),
                [&](int index) { return onAngularCut(view, geometry.at(index)); })) {
                continue;
            }
            const auto valueAt = [&](const std::optional<Evaluated>& p) {
                if (!p)
                    return undefined;
                if (b.implicit()) {
                    const auto values = field(b, p->numbers.x, p->numbers.y);
                    return values ? values->at(i) : undefined;
                }
                const auto other = point(b, p->numbers.x);
                return other ? difference(p->numbers.y, other->numbers.y) : undefined;
            };
            const auto evaluate = [&](double t) {
                if (!std::isfinite(t))
                    return valueAt(pointAt(t));
                const auto known = chordValues.find({i, t});
                if (known != chordValues.end())
                    return known->second;
                const Value value = valueAt(pointAt(t));
                if (!deadline.hasExpired() && !limited)
                    chordValues.emplace(std::pair{i, t}, value);
                return value;
            };

            ScalarRoots roots = scalarRoots(evaluate, !sameCoordinates(segment.a, segment.b));
            if (b.implicit() && !roots.overlap && !sameCoordinates(segment.a, segment.b))
                checkImplicitOverlap(view, segment, pointAt, evaluate, b, i, roots);
            if (roots.overlap) {
                const auto middle = pointAt(0.5);
                if (middle && nearB(middle->coordinates)) {
                    const auto values = b.implicit() ? field(b, middle->numbers.x, middle->numbers.y) : std::nullopt;
                    if (!b.implicit() || (values && membership(b, *values, i, middle->numbers.x, deadline)
                        && (!region || continuousField(*middle, i)))) {
                        result.overlap = true;
                    }
                }
            }

            for (const Root& root : roots.points) {
                HNumber parameter = span.at(root.t);
                if (root.touching) {
                    const auto verified = verifyTouch(
                        [&](const HNumber& t) { return valueAt(point(a, t)); }, span, root);
                    if (!verified) {
                        result.precision = true;
                        continue;
                    }
                    parameter = *verified;
                }
                const auto p = point(a, parameter);
                if (!p || !inView(view, p->coordinates) || !nearB(p->coordinates)
                    || !onSegment(a, segment, view, p->coordinates)) {
                    continue;
                }

                // A zero of the continuous extension is still undefined at
                // a removable hole. Check the represented abscissa too.
                const HNumber x = PlotTrace::number(p->coordinates.x());
                if (a.curve.equation.kind == PlotEquation::Kind::Function && !point(a, x))
                    continue;

                const auto adjacent = root.t == 0 ? segment.before
                    : root.t == 1                  ? segment.after : std::nullopt;
                if (adjacent) {
                    const HNumber delta = a.parameter(*adjacent) - parameter;
                    const auto first = point(a, parameter + delta * HNumber("0.125"));
                    const auto second = point(a, parameter + delta * HNumber("0.25"));
                    if (first && second && !sameCoordinates(p->coordinates, second->coordinates)
                        && nearB(first->coordinates) && nearB(second->coordinates)
                        && zero(valueAt(first)) && zero(valueAt(second))
                        && (!region || continuousField(*p, i))) {
                        result.overlap = true;
                        continue;
                    }
                }

                Point candidate = makePoint(*p);
                candidate.members.append(memberAt(a, *p, parameter, std::abs(asDouble(span.span)) * root.uncertainty));
                Member other{b.curve.id, {}, {}};
                if (b.implicit()) {
                    const auto values = field(b, p->numbers.x, p->numbers.y);
                    if (!values)
                        continue;
                    const auto included = membership(b, *values, i, p->numbers.x, deadline);
                    if (!included || (region && zero(values->at(i)) && !continuousField(*p, i)))
                        continue;
                    if (region) {
                        other.included = *included == PlotLogic::Truth::True;
                        other.undefinedBoundary = *included == PlotLogic::Truth::Undefined;
                    }
                } else {
                    if (!point(b, x))
                        continue;
                    // Use the independently evaluated ordinate of the second
                    // curve. It is often better conditioned than the first.
                    const auto secondPoint = point(b, p->numbers.x);
                    if (!secondPoint)
                        continue;
                    candidate.y = secondPoint->numbers.y;
                    candidate.coordinates.setY(secondPoint->coordinates.y());
                }
                candidate.members.append(std::move(other));
                if (root.uncertainty > 0) {
                    const auto low = pointAt(root.t - root.uncertainty);
                    const auto high = pointAt(root.t + root.uncertainty);
                    if (!low || !high || length(view.screen(low->coordinates) - view.screen(high->coordinates)) > targetErrorPx) {
                        result.precision = true;
                        continue;
                    }
                    boundUncertainty(candidate, *low, *high);
                    // The ordinate can come from the second curve, which is
                    // off by as much as the two differ.
                    candidate.uncertainty.ry() += std::abs(asDouble(candidate.y - p->numbers.y));
                } else if (limited && (root.t == 0 || root.t == 0.5 || root.t == 1)) {
                    // Without the values around this position, it is unknown
                    // whether the curves only meet there or overlap.
                    continue;
                }
                result.points.append(std::move(candidate));
            }
        }
        if (region && result.points.isEmpty() && !result.overlap)
            regionCrossings(view, a, segment, b, geometry, nearby, span, result);
        return result;
    }

    void checkImplicitOverlap(const PlotTrace::View& view, const Segment& segment,
                              const std::function<std::optional<Evaluated>(double)>& pointAt,
                              const SampleAt& evaluate, const Model& b, qsizetype comparison, ScalarRoots& roots)
    {
        // A curved parameterization can introduce roundoff in an exact
        // implicit equation. Compare across independent positions, with
        // a transverse probe giving the local scale of the field.
        const Value center = evaluate(0.5);
        const Value first = evaluate(0);
        const Value last = evaluate(1);
        if (!finite(center) || !finite(first) || !finite(last))
            return;
        // A field with appreciable variation along the segment is tested
        // for its individual roots by the scalar search.
        const int exponent = qMax(exponentOf(center), qMax(exponentOf(first), exponentOf(last)));
        if ((!zero(center) && center.exponent < exponent - 8)
            || (!zero(first) && first.exponent < exponent - 8)
            || (!zero(last) && last.exponent < exponent - 8)) {
            return;
        }
        const auto middle = pointAt(0.5);
        const QPointF tangent = segment.b - segment.a;
        const double size = length(tangent);
        if (!middle || size < 0.02)
            return;
        const QPointF pixel = view.screen(middle->coordinates) + QPointF(-tangent.y(), tangent.x()) / size;
        const QPointF off = view.coordinates(pixel);
        if (!std::isfinite(off.x()) || !std::isfinite(off.y()))
            return;
        const auto referenceValues = field(b, PlotTrace::number(off.x()), PlotTrace::number(off.y()));
        if (!referenceValues)
            return;
        const Value reference = referenceValues->at(comparison);
        const auto agrees = [&](Value value) {
            return finite(value) && relativeTo(value, reference) < 1e-34;
        };
        if (finite(reference) && !zero(reference) && agrees(center) && agrees(first) && agrees(last)
            && agrees(evaluate(0.25)) && agrees(evaluate(0.75))) {
            roots.overlap = true;
            roots.points.clear();
        }
    }

    std::optional<SystemRoot> descend(const System& system, const Location& seed, qsizetype i = 0, qsizetype j = 0)
    {
        auto& descent = progress[{i, j}].descent;
        if (!descent)
            descent.emplace(seed);
        if (!descent->finished) {
            descent->root = newton(system, *descent);
            descent->finished = limited || !deadline.hasExpired();
        }
        return descent->root;
    }

    // Test a low-rank system at other positions. Fix one local coordinate
    // and solve the stronger equation for the perpendicular coordinate.
    // Agreement at separated positions is evidence of a shared arc.
    bool sharedArc(const System& system, const Location& seed)
    {
        const auto initial = derivative(system, seed, 0.001);
        const auto projection = projectionAt(system, seed);
        if (!initial || !projection)
            return false;
        const auto agrees = [&](const PairValue& v) {
            return finite(v) && length(scaled(v, *initial)) <= 1e-32;
        };
        const auto component = [&](const Location& at) { return system(at)[projection->field]; };
        const auto aligned = project(component, seed, *projection);
        if (!aligned || !agrees(system(*aligned)))
            return false;
        int verified = 0;
        for (double offset : {-0.20, 0.20, -0.10, 0.10, -0.025, 0.025, -0.01, 0.01}) {
            if (deadline.hasExpired())
                return false;
            Location next = *aligned;
            HNumber& along = projection->adjustU ? next.v : next.u;
            along += PlotTrace::number(offset);
            if (along < HNumber(0) || along > HNumber(1))
                continue;
            const auto checked = project(component, next, *projection);
            if (checked && agrees(system(*checked)) && ++verified >= 2)
                return true;
        }
        return false;
    }

    struct Match {
        HNumber parameter;
        Evaluated point;
    };

    // The point of a curve at a coordinate. The seed and a pixel position
    // only give somewhere to start.
    std::optional<Match> pointAlong(const Model& model, const Track& track, const HNumber& target, double pixel,
                                    double unitsPerPixel, const std::optional<HNumber>& seed,
                                    const std::function<bool(double missedPx, const Evaluated&)>& close)
    {
        const auto upper = std::upper_bound(track.pixels.cbegin() + 1, track.pixels.cend() - 1, pixel);
        const qsizetype i = upper - track.pixels.cbegin();
        const double step = track.parameters.at(i) - track.parameters.at(i - 1);
        const double slope = step / (track.pixels.at(i) - track.pixels.at(i - 1));
        const double estimate = track.parameters.at(i - 1) + slope * (pixel - track.pixels.at(i - 1));
        const auto [least, most] = std::minmax(track.parameters.constFirst(), track.parameters.constLast());
        const HNumber low = model.parameter(least);
        const HNumber high = model.parameter(most);
        HNumber t = seed && *seed >= low && *seed <= high && std::abs(asDouble(*seed) - estimate) <= std::abs(step)
            ? *seed : qBound(low, PlotTrace::number(estimate), high);
        const HNumber unit = PlotTrace::number(unitsPerPixel);
        HNumber previous;
        double before = 0;
        for (int iteration = 0; iteration < 24; ++iteration) {
            const auto p = point(model, t);
            if (!p)
                return std::nullopt;
            const double missed = asDouble((target - track.along(*p)) / unit);
            if (missed == 0 || close(missed, *p))
                return Match{t, *p};
            const double perPixel = iteration == 0 ? slope : asDouble(t - previous) / (before - missed);
            const double correction = missed * perPixel;
            if (!std::isfinite(correction))
                return std::nullopt;
            const HNumber next = qBound(low, t + PlotTrace::number(correction), high);
            if (next == t)
                return std::nullopt;
            previous = t;
            before = missed;
            t = next;
        }
        return std::nullopt;
    }

    // Compares a window with a run of the other curve along it. Both advance
    // in the same direction there, so the first gives a coordinate, and the
    // second has a point at that coordinate. Their distance across is a
    // function with a root wherever the curves meet. Evaluating it finds
    // out about the whole window at once, without a search from each pair
    // of their neighboring pieces. Returns nothing if it cannot tell.
    std::optional<Refined> alongRun(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                                    const Geometry& geometry, const QVector<int>& run, const Overlaps& known)
    {
        const QPointF chord = sa.b - sa.a;
        const bool vertical = std::abs(chord.y()) > std::abs(chord.x());
        QVector<Segment> others;
        for (int index : run)
            others.append(geometry.at(index));
        const auto trackA = Track::over({sa}, vertical);
        const auto trackB = Track::over(others, vertical);
        if (!trackA || !trackB)
            return std::nullopt;

        HNumber first = a.parameter(sa.first);
        HNumber last = a.parameter(sa.last);
        const auto middle = point(a, Interval(first, last).at(0.5));
        if (!middle)
            return std::nullopt;
        const QPointF units = unitsPerPixel(view, middle->coordinates);
        const double alongUnit = trackA->along(units);
        const HNumber acrossUnit = PlotTrace::number(trackA->across(units));
        // Subtraction gives zero for numbers that agree in 40 digits.
        const double roundoff = 1e-40 * (std::abs(middle->coordinates.x() / units.x())
                                         + std::abs(middle->coordinates.y() / units.y()));
        if (!std::isfinite(roundoff) || alongUnit == 0 || acrossUnit.isZero())
            return std::nullopt;

        // Keep the part of the window that the run goes along.
        const bool ascending = trackA->parameters.constFirst() < trackA->parameters.constLast();
        for (const bool end : {false, true}) {
            const double pixel = end ? trackB->pixels.constLast() : trackB->pixels.constFirst();
            const double beyond = end ? pixel - trackA->pixels.constLast() : trackA->pixels.constFirst() - pixel;
            if (beyond > 0.01)
                continue;
            const HNumber edge = b.parameter(end ? trackB->parameters.constLast() : trackB->parameters.constFirst());
            const HNumber other = b.parameter(end ? trackB->parameters.constFirst() : trackB->parameters.constLast());
            auto p = point(b, edge);
            // The domain can leave out its end.
            if (!p)
                p = point(b, edge + (other - edge) * HNumber("1e-30"));
            const auto match = p ? pointAlong(a, *trackA, trackB->along(*p), pixel, alongUnit, {},
                                              [&](double missed, const Evaluated&) { return std::abs(missed) <= roundoff; })
                                 : std::nullopt;
            if (match)
                (end == ascending ? last : first) = match->parameter;
            else if (beyond < -0.01)
                return std::nullopt;
        }
        if (last <= first)
            return std::nullopt;

        // Nothing below may build on the ends of an unfinished slice.
        if (deadline.hasExpired())
            return std::nullopt;

        const Interval common(first, last);
        Progress& found = progress[{0, 0}];
        const auto crosscutAt = [&](double t, bool accurate) -> std::optional<Crosscut> {
            const HNumber parameter = common.at(t);
            const auto p = point(a, parameter);
            if (!p)
                return std::nullopt;
            const auto differenceTo = [&](const Evaluated& q) {
                return asDouble((trackA->across(*p) - trackA->across(q)) / acrossUnit);
            };
            auto seed = known.expected(parameter);
            if (!seed)
                seed = interpolated(accurate ? found.accurate : found.rough, t);
            // An error along the curves hardly changes the distance across,
            // so a wide gap settles its sign early.
            const double accuracy = accurate ? 1e-8 : 1e-2;
            const auto match = pointAlong(b, *trackB, trackA->along(*p), trackA->pixel(view.screen(p->coordinates)),
                alongUnit, seed.value_or(parameter), [&](double missed, const Evaluated& q) {
                    return std::abs(missed) <= qMax(roundoff, accuracy * std::abs(differenceTo(q)));
                });
            if (!match)
                return std::nullopt;
            const double difference = differenceTo(match->point);
            return Crosscut{match->parameter, std::abs(difference) <= roundoff ? 0 : difference};
        };
        bool complete = true;
        const auto differenceAt = [&](double t, bool accurate) -> Value {
            Crosscuts& cuts = accurate ? found.accurate : found.rough;
            auto cut = cuts.find(t);
            if (cut == cuts.end()) {
                const auto added = crosscutAt(t, accurate);
                if (!added) {
                    complete = false;
                    return undefined;
                }
                cut = cuts.insert({t, *added}).first;
            }
            return {cut->second.difference, 0};
        };
        const Comparison comparison = compareAlong([&](double t) { return differenceAt(t, false); },
            [&](double t) { return differenceAt(t, true); }, qMax(roundoff, 1e-34), true);
        if (!complete && comparison.roots.isEmpty() && !comparison.overlap)
            return std::nullopt;

        const Crosscuts& cuts = found.accurate;
        Refined result;
        result.overlap = comparison.overlap;
        for (const auto& [start, end] : comparison.shared) {
            result.shared.append({{common.at(start), common.at(end)},
                                  {cuts.at(start).across, cuts.at(end).across}});
        }
        for (const Root& root : comparison.roots) {
            // Where curves touch, their distance says little about where.
            const double uncertainty = root.touching ? qMax(root.uncertainty, 2e-13) : root.uncertainty;
            const HNumber parameter = common.at(root.t);
            const HNumber& other = cuts.at(root.t).across;
            const auto p = point(a, parameter);
            const auto q = point(b, other);
            if (!p || !q || !inView(view, p->coordinates) || !onSegment(a, sa, view, p->coordinates)
                || length(view.screen(p->coordinates) - view.screen(q->coordinates)) > targetErrorPx) {
                continue;
            }
            Point candidate = makePoint(*p);
            candidate.members.append(memberAt(a, *p, parameter, std::abs(asDouble(common.span)) * uncertainty));
            const double perPixel = std::abs((trackB->parameters.constLast() - trackB->parameters.constFirst())
                                             / (trackB->pixels.constLast() - trackB->pixels.constFirst()));
            const double pixels = trackA->pixels.constLast() - trackA->pixels.constFirst();
            candidate.members.append(memberAt(b, *q, other, perPixel * pixels * uncertainty));
            const auto low = point(a, common.at(root.t - uncertainty));
            const auto high = point(a, common.at(root.t + uncertainty));
            if (low && high)
                boundUncertainty(candidate, *low, *high);
            candidate.uncertainty.setX(qMax(candidate.uncertainty.x(), std::abs(asDouble(p->numbers.x - q->numbers.x))));
            candidate.uncertainty.setY(qMax(candidate.uncertainty.y(), std::abs(asDouble(p->numbers.y - q->numbers.y))));
            result.points.append(std::move(candidate));
        }
        return result;
    }

    Refined parametricPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                           const Geometry& geometry, const QVector<int>& run, const Overlaps& known)
    {
        if (std::any_of(run.cbegin(), run.cend(), [&](int index) { return parallel(sa, geometry.at(index)); })) {
            if (auto result = alongRun(view, a, sa, b, geometry, run, known))
                return *std::move(result);
        }
        if (run.size() == 1)
            return parametricPair(view, a, sa, b, geometry.at(run.constFirst()));
        Refined result;
        result.split = true;
        return result;
    }

    Refined parametricPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                           const Segment& sb)
    {
        Refined result;
        if (!(std::isfinite(sa.first) && std::isfinite(sa.last) && std::isfinite(sb.first) && std::isfinite(sb.last)))
            return result;
        const Approach approach = closest(sa, sb);
        const Interval u(a.parameter(sa.first), a.parameter(sa.last));
        const Interval v(b.parameter(sb.first), b.parameter(sb.last));
        const System system = [&](const Location& t) -> PairValue {
            const auto p = point(a, u.at(t.u));
            const auto q = point(b, v.at(t.v));
            if (!p || !q)
                return {undefined, undefined};
            return {difference(p->numbers.x, q->numbers.x), difference(p->numbers.y, q->numbers.y)};
        };
        const Location seed(QPointF(approach.first, approach.second));
        auto root = descend(system, seed);
        if (root && root->singular && parallel(sa, sb) && sharedArc(system, root->at)) {
            result.overlap = true;
            return result;
        }
        if (!root && (sameCoordinates(sa.a, sa.b) || sameCoordinates(sb.a, sb.b))) {
            const bool fixedA = sameCoordinates(sa.a, sa.b);
            const QPointF chord = fixedA ? sb.b - sb.a : sa.b - sa.a;
            const size_t component = std::abs(chord.x()) >= std::abs(chord.y()) ? 0 : 1;
            const auto values = [&](double t) { return system(Location(fixedA ? QPointF(0, t) : QPointF(t, 0))); };
            const auto roots = scalarRoots([&](double t) { return values(t)[component]; }, chord != QPointF());
            for (const Root& scalar : roots.points) {
                const auto residual = values(scalar.t);
                if (zero(residual[0]) && zero(residual[1])) {
                    root = SystemRoot{Location(fixedA ? QPointF(0, scalar.t) : QPointF(scalar.t, 0)), scalar.uncertainty, false};
                    break;
                }
            }
        }
        if (!root)
            return result;
        const HNumber t = u.at(root->at.u);
        const HNumber w = v.at(root->at.v);
        const auto p = point(a, t);
        const auto q = point(b, w);
        if (!p || !q || !inView(view, p->coordinates) || !inView(view, q->coordinates)
            || !onSegment(a, sa, view, p->coordinates) || !onSegment(b, sb, view, q->coordinates)
            || length(view.screen(p->coordinates) - view.screen(q->coordinates)) > targetErrorPx) {
            return result;
        }
        Point candidate = makePoint(*p);
        candidate.members.append(memberAt(a, *p, t, std::abs(asDouble(u.span)) * root->uncertainty));
        candidate.members.append(memberAt(b, *q, w, std::abs(asDouble(v.span)) * root->uncertainty));
        const auto low = point(a, u.at(root->at.u - PlotTrace::number(root->uncertainty)));
        const auto high = point(a, u.at(root->at.u + PlotTrace::number(root->uncertainty)));
        if (low && high)
            boundUncertainty(candidate, *low, *high);
        candidate.uncertainty.setX(qMax(candidate.uncertainty.x(), std::abs(asDouble(p->numbers.x - q->numbers.x))));
        candidate.uncertainty.setY(qMax(candidate.uncertainty.y(), std::abs(asDouble(p->numbers.y - q->numbers.y))));
        result.points.append(std::move(candidate));
        return result;
    }

    struct Contour {
        struct Meeting {
            HNumber x;
            HNumber y;
            double uncertainty;
        };
        QVector<Meeting> meetings;
        bool overlap = false;
    };

    // Follows one implicit curve along a window. At each position, a search
    // across the window finds the curve, and the field of the other one
    // tells their distance there. Returns nothing if it loses the curve.
    std::optional<Contour> alongContour(const PlotTrace::View& view, const Model& a, qsizetype i, const Segment& sa,
                                        const Model& b, qsizetype j)
    {
        const QPointF chord = sa.b - sa.a;
        const bool vertical = std::abs(chord.y()) > std::abs(chord.x());
        QVector<QPointF> path{sa.a};
        for (const ChordEnd& knot : sa.knots)
            path.append(knot.point);
        path.append(sa.b);
        const auto along = [vertical](const QPointF& p) { return vertical ? p.y() : p.x(); };
        const auto across = [vertical](const QPointF& p) { return vertical ? p.x() : p.y(); };
        if (along(path.constFirst()) > along(path.constLast()))
            std::reverse(path.begin(), path.end());
        if (std::adjacent_find(path.cbegin(), path.cend(), [&](const QPointF& p, const QPointF& q) {
                return along(p) >= along(q);
            }) != path.cend()) {
            return std::nullopt;
        }

        // The first coordinate goes along the window, and the second one
        // across it, from one side of the margin around it to the other.
        constexpr double band = 2 * candidateMargin;
        const auto coordinates = [&](const Location& at) -> std::pair<HNumber, HNumber> {
            const double start = along(path.constFirst());
            const double position = start + asDouble(at.u) * (along(path.constLast()) - start);
            const auto next = std::find_if(path.cbegin() + 1, path.cend() - 1,
                                           [&](const QPointF& p) { return along(p) >= position; });
            const QPointF from = *(next - 1);
            const double fraction = qBound(0., (position - along(from)) / (along(*next) - along(from)), 1.);
            const double center = across(from) + fraction * (across(*next) - across(from));
            const QPointF middle = view.coordinates(vertical ? QPointF(center, position) : QPointF(position, center));
            const HNumber offset = (at.v - HNumber("0.5"))
                * PlotTrace::number(band * across(unitsPerPixel(view, middle)));
            const HNumber x = PlotTrace::number(middle.x());
            const HNumber y = PlotTrace::number(middle.y());
            return vertical ? std::pair(x + offset, y) : std::pair(x, y + offset);
        };
        const auto valueOf = [&](const Model& model, qsizetype comparison, const Location& at) {
            const auto [x, y] = coordinates(at);
            const auto values = field(model, x, y);
            return values ? values->at(comparison) : undefined;
        };
        const std::function<Value(const Location&)> followed = [&](const Location& at) { return valueOf(a, i, at); };
        const auto other = [&](const Location& at) { return valueOf(b, j, at); };

        // Subtraction gives zero for numbers that agree in 40 digits, and
        // finding the curve leaves an error.
        const QPointF midpoint = view.coordinates((sa.a + sa.b) / 2);
        const QPointF units = unitsPerPixel(view, midpoint);
        const double roundoff = 4e-40 * (std::abs(midpoint.x() / units.x()) + std::abs(midpoint.y() / units.y()));
        const double noise = qMax(1e-33, roundoff);
        if (!std::isfinite(noise))
            return std::nullopt;

        Progress& found = progress[{i, j}];
        const auto crosscutAt = [&](double t, bool accurate) -> std::optional<Crosscut> {
            const Location middle(QPointF(t, 0.5));
            if (!found.projection) {
                constexpr double step = 1. / 64;
                const Value low = followed(middle);
                const Value high = followed(Location(QPointF(t, 0.5 + step)));
                const int exponent = qMax(exponentOf(low), exponentOf(high));
                const double slope = (scaled(high, exponent) - scaled(low, exponent)) / step;
                if (!std::isfinite(slope) || slope == 0)
                    return std::nullopt;
                found.projection = Projection{false, 0, slope, exponent};
            }
            const Crosscuts& cuts = accurate ? found.accurate : found.rough;
            auto at = project(followed, {middle.u, interpolated(cuts, t).value_or(middle.v)}, *found.projection);
            if (!at)
                return std::nullopt;
            if (!found.reference) {
                const Value value = other({at->u, at->v + PlotTrace::number(1 / band)});
                if (!finite(value) || zero(value))
                    return std::nullopt;
                found.reference = value;
            }
            const auto differenceAt = [&](const Location& location) {
                return scaled(other(location), found.reference->exponent) / found.reference->mantissa;
            };
            double difference = differenceAt(*at);
            // The search for the curve stopped close to it. Where the other
            // one is as close, it has to go on.
            if (accurate && std::abs(difference) < 1e-26) {
                at = project(followed, *at, *found.projection, 1e-42);
                if (!at)
                    return std::nullopt;
                difference = differenceAt(*at);
            }
            if (!std::isfinite(difference))
                return std::nullopt;
            return Crosscut{at->v, std::abs(difference) <= (accurate ? roundoff : noise) ? 0 : difference};
        };
        bool complete = true;
        const auto differenceAt = [&](double t, bool accurate) -> Value {
            Crosscuts& cuts = accurate ? found.accurate : found.rough;
            auto cut = cuts.find(t);
            if (cut == cuts.end()) {
                const auto added = crosscutAt(t, accurate);
                if (!added) {
                    complete = false;
                    return undefined;
                }
                cut = cuts.insert({t, *added}).first;
            }
            return {cut->second.difference, 0};
        };
        const Comparison comparison = compareAlong([&](double t) { return differenceAt(t, false); },
            [&](double t) { return differenceAt(t, true); }, noise, false);
        if (!complete && comparison.roots.isEmpty() && !comparison.overlap)
            return std::nullopt;
        Contour result;
        result.overlap = comparison.overlap;
        for (const Root& root : comparison.roots) {
            const auto [x, y] = coordinates({PlotTrace::number(root.t), found.accurate.at(root.t).across});
            result.meetings.append({x, y, qMax(root.uncertainty, 2e-13)});
        }
        return result;
    }

    Refined implicitPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                         const Geometry& geometry, const QVector<int>& run)
    {
        Refined result;
        const bool along = std::any_of(run.cbegin(), run.cend(),
                                       [&](int index) { return parallel(sa, geometry.at(index)); });
        const auto nearB = [&](const QPointF& p) {
            return std::any_of(run.cbegin(), run.cend(),
                [&](int index) { return onSegment(b, geometry.at(index), view, p); });
        };
        const auto add = [&](const HNumber& x, const HNumber& ordinate, const QPointF& error, qsizetype i, qsizetype j) {
            const bool cut = a.expression.angularCutComparison(i) || b.expression.angularCutComparison(j);
            const HNumber y = cut ? HNumber(0) : ordinate;
            const QPointF coordinates(asDouble(x), asDouble(y));
            if (!inView(view, coordinates) || !onSegment(a, sa, view, coordinates) || !nearB(coordinates))
                return;
            const auto p = field(a, x, y);
            const auto q = field(b, x, y);
            if (!p || !q)
                return;
            const auto cutA = cut ? a.expression.angularCutAt(x, deadline) : std::nullopt;
            const auto cutB = cut ? b.expression.angularCutAt(x, deadline) : std::nullopt;
            const auto includedA = cutA ? cutA : membership(a, *p, i, x, deadline);
            const auto includedB = cutB ? cutB : membership(b, *q, j, x, deadline);
            if (!includedA || !includedB)
                return;
            if (cutA && cutB) {
                // Where both boundaries continue along the cut from this
                // point, it belongs to a shared arc, including at the end.
                const HNumber step = HMath::scaleByPowerOfTen(x, -18);
                for (const HNumber& neighbor : {x - step, x + step}) {
                    if (a.expression.angularCutAt(neighbor, deadline) && b.expression.angularCutAt(neighbor, deadline)) {
                        result.overlap = true;
                        return;
                    }
                }
            }
            const auto member = [](const Model& model, PlotLogic::Truth truth) -> Member {
                return {model.curve.id, model.expression.hasBoundary() ? std::optional(truth == PlotLogic::Truth::True)
                                                                       : std::nullopt,
                        {}, truth == PlotLogic::Truth::Undefined};
            };
            QVector<Member> members{member(a, *includedA), member(b, *includedB)};
            result.points.append({coordinates, x, y, error, std::move(members)});
        };
        for (qsizetype i = 0; i < a.expression.comparisonCount() && !deadline.hasExpired(); ++i) {
            if (a.expression.constantComparison(i) || (a.expression.angularCutComparison(i) && !onAngularCut(view, sa)))
                continue;
            for (qsizetype j = 0; j < b.expression.comparisonCount() && !deadline.hasExpired(); ++j) {
                if (b.expression.constantComparison(j))
                    continue;
                if (b.expression.angularCutComparison(j) && std::none_of(run.cbegin(), run.cend(),
                    [&](int index) { return onAngularCut(view, geometry.at(index)); })) {
                    continue;
                }
                if (const auto contour = along ? alongContour(view, a, i, sa, b, j) : std::nullopt) {
                    result.overlap |= contour->overlap;
                    for (const auto& meeting : contour->meetings) {
                        const QPointF unit = unitsPerPixel(view, QPointF(asDouble(meeting.x), asDouble(meeting.y)));
                        const double pixels = length(sa.b - sa.a) * meeting.uncertainty;
                        add(meeting.x, meeting.y, QPointF(std::abs(unit.x()), std::abs(unit.y())) * pixels, i, j);
                    }
                    continue;
                }
                if (run.size() > 1) {
                    result.split = true;
                    return result;
                }
                result.overlap |= implicitPair(view, a, sa, b, geometry.at(run.constFirst()), i, j, add, result);
            }
        }
        return result;
    }

    using AddRoot = std::function<void(const HNumber& x, const HNumber& y, const QPointF& error, qsizetype i, qsizetype j)>;

    // Returns whether the curves overlap there.
    bool implicitPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b, const Segment& sb,
                      qsizetype i, qsizetype j, const AddRoot& add, Refined& result)
    {
        const Approach approach = closest(sa, sb);
        const QRectF search = sa.bounds.adjusted(-candidateMargin, -candidateMargin, candidateMargin, candidateMargin)
            .intersected(sb.bounds.adjusted(-candidateMargin, -candidateMargin, candidateMargin, candidateMargin))
            .intersected(view.graph);
        if (search.isEmpty())
            return false;
        const QPointF lower = view.coordinates(search.bottomLeft());
        const QPointF upper = view.coordinates(search.topRight());
        if (!std::isfinite(lower.x()) || !std::isfinite(lower.y()) || !std::isfinite(upper.x()) || !std::isfinite(upper.y())
            || lower.x() == upper.x() || lower.y() == upper.y()) {
            result.precision = true;
            return false;
        }
        const Interval x(PlotTrace::number(lower.x()), PlotTrace::number(upper.x()));
        const Interval y(PlotTrace::number(lower.y()), PlotTrace::number(upper.y()));
        const QPointF pixel = ((sa.a + approach.first * (sa.b - sa.a)) + (sb.a + approach.second * (sb.b - sb.a))) / 2;
        const QPointF initial = view.coordinates(pixel);
        const Location seed(QPointF(qBound(0., (initial.x() - lower.x()) / (upper.x() - lower.x()), 1.),
                                     qBound(0., (initial.y() - lower.y()) / (upper.y() - lower.y()), 1.)));
        const System system = [&](const Location& t) -> PairValue {
            const auto p = field(a, x.at(t.u), y.at(t.v));
            const auto q = field(b, x.at(t.u), y.at(t.v));
            return {p ? p->at(i) : undefined, q ? q->at(j) : undefined};
        };
        const auto root = descend(system, seed, i, j);
        if ((!root || root->singular) && sharedArc(system, root ? root->at : seed))
            return true;
        if (root) {
            add(x.at(root->at.u), y.at(root->at.v),
                QPointF(std::abs(asDouble(x.span)), std::abs(asDouble(y.span))) * root->uncertainty, i, j);
        }
        return false;
    }
};

Refinement::Refinement()
    : m_probes(std::make_unique<Probes>())
{}

Refinement::~Refinement() = default;

qsizetype Refinement::evaluations() const
{
    return m_probes->evaluated;
}

std::optional<Refined> Refinement::advance(const PlotTrace::View& view, const Model& a, const Segment& segment,
                                          const Model& b, const Geometry& geometry, const QVector<int>& nearby,
                                          const Overlaps& known, QDeadlineTimer deadline, int& evaluations)
{
    m_probes->deadline = deadline;
    m_probes->evaluations = &evaluations;
    Refined result;
    if (a.implicit()) {
        result = m_probes->implicitPair(view, a, segment, b, geometry, nearby);
    } else if (b.curve.equation.curve()) {
        result = m_probes->parametricPair(view, a, segment, b, geometry, nearby, known);
    } else {
        auto& probes = *m_probes;
        if (!probes.windowChecked) {
            const Contact contact = probes.windowContact(view, a, segment, b, geometry, nearby);
            if (contact != Contact::Unclear) {
                result.overlap = contact == Contact::Together;
                return result;
            }
            if (deadline.hasExpired())
                return std::nullopt;
            probes.windowChecked = true;
            probes.chords = geometry.chordsNear(segment, nearby);
        }
        while (probes.nextChord < probes.chords.size()) {
            if (deadline.hasExpired())
                return std::nullopt;
            const auto checked = probes.scalar(view, a, probes.chords.at(probes.nextChord), b, geometry, nearby);
            if (deadline.hasExpired() && !probes.limited)
                return std::nullopt;
            probes.accumulated.points += checked.points;
            probes.accumulated.overlap |= checked.overlap;
            probes.accumulated.precision |= checked.precision;
            probes.accumulated.limited |= probes.limited;
            ++probes.nextChord;
            probes.chordValues.clear();
            if (probes.points.size() + probes.fields.size() > maxProbes / 4) {
                probes.points.clear();
                probes.fields.clear();
            }
            probes.limited = false;
        }
        return std::move(probes.accumulated);
    }
    if (deadline.hasExpired() && !m_probes->limited)
        return std::nullopt;
    // The searches of a split run start afresh.
    result.limited = m_probes->limited && !result.split;
    return result;
}

} // namespace PlotIntersections
