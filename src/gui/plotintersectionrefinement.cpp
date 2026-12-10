// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotintersectionrefinement.h"

#include "gui/plotsampler.h"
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
    for (int iteration = 0; iteration < 72; ++iteration) {
        const double width = right.t - left.t;
        if (width <= 4 * fractionTolerance)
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

std::optional<SystemRoot> newton(const System& system, const Location& seed)
{
    Location at = seed;
    double lastStep = 1;
    for (int iteration = 0; iteration < 56; ++iteration) {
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
            if (finite(checked) && length(scaled(checked, *jacobian)) < error) {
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

std::optional<Location> project(const std::function<Value(const Location&)>& field, Location at, const Projection& projection)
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
        if (zero(residual) || std::abs(value / projection.slope) <= 1e-34)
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

bool parallel(const Segment& a, const Segment& b)
{
    const QPointF u = a.b - a.a;
    const QPointF v = b.b - b.a;
    return std::abs(u.x() * v.y() - u.y() * v.x()) <= 0.12 * length(u) * length(v);
}

QVector<SystemRoot> tangentSystem(const System& system, const Location& seed,
                                 const std::function<Value(const Location&, size_t)>& component)
{
    const auto projection = projectionAt(system, seed);
    if (!projection)
        return {};
    std::map<double, std::optional<Location>> locations;
    const auto residual = [&](double t) {
        auto [it, added] = locations.try_emplace(t);
        if (added) {
            Location fixed = seed;
            if (it != locations.begin()) {
                const auto previous = std::prev(it);
                if (previous->second)
                    fixed = *previous->second;
            }
            const auto next = std::next(it);
            if (next != locations.end() && next->second
                && (it == locations.begin() || next->first - t < t - std::prev(it)->first)) {
                fixed = *next->second;
            }
            (projection->adjustU ? fixed.v : fixed.u) = PlotTrace::number(t);
            it->second = project([&](const Location& at) { return component(at, projection->field); },
                                 std::move(fixed), *projection);
        }
        return it->second ? component(*it->second, 1 - projection->field) : undefined;
    };
    QVector<SystemRoot> results;
    const auto roots = scalarRoots(residual, true);
    for (const Root& root : roots.points) {
        if (locations.at(root.t))
            results.append({*locations.at(root.t), qMax(root.uncertainty, 2e-13), true});
    }
    return results;
}

std::optional<bool> inclusion(const Model& model, const Field& field, qsizetype comparison)
{
    if (!model.expression.hasBoundary())
        return true;
    return model.expression.boundaryAt(field, comparison);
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

void boundUncertainty(Point& point, const Evaluated& low, const Evaluated& high)
{
    point.uncertainty = {qMax(std::abs(asDouble(low.numbers.x - point.x)), std::abs(asDouble(high.numbers.x - point.x))),
                         qMax(std::abs(asDouble(low.numbers.y - point.y)), std::abs(asDouble(high.numbers.y - point.y)))};
}

} // namespace

HNumber Model::parameter(double value) const
{
    if (curve.equation.curve()) {
        if (value == domain.lower && domain.lowerIncluded)
            return bounds[0];
        if (value == domain.upper && domain.upperIncluded)
            return bounds[1];
    }
    return PlotTrace::number(value);
}

struct Refinement::Probes {
    using Key = std::tuple<int, HNumber, HNumber>;
    std::map<Key, std::optional<Evaluated>> points;
    std::map<Key, std::optional<Field>> fields;
    QDeadlineTimer deadline;
    int* evaluations = nullptr;
    bool limited = false;
    bool overlapChecked = false;
    QVector<Segment> chords;
    qsizetype nextChord = 0;
    Refined accumulated;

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

    std::optional<Evaluated> point(const Model& model, const HNumber& t)
    {
        const bool parametric = model.curve.equation.curve();
        if (parametric && (t < model.bounds[0] || t > model.bounds[1]
            || (t == model.bounds[0] && !model.domain.lowerIncluded)
            || (t == model.bounds[1] && !model.domain.upperIncluded))) {
            return std::nullopt;
        }
        const Key key{model.curve.id, t, HNumber()};
        const auto cached = points.find(key);
        if (cached != points.end())
            return cached->second;
        if (!available())
            return std::nullopt;
        const auto value = parametric ? model.expression.evaluateParametric(t, deadline)
                                      : model.expression.evaluateFunction(t, deadline);
        if (!deadline.hasExpired())
            points.emplace(key, value);
        return value;
    }

    std::optional<Field> field(const Model& model, const HNumber& x, const HNumber& y)
    {
        const Key key{model.curve.id, x, y};
        const auto cached = fields.find(key);
        if (cached != fields.end())
            return cached->second;
        if (!available())
            return std::nullopt;
        const auto value = model.expression.evaluateImplicit(x, y, deadline);
        if (!deadline.hasExpired())
            fields.emplace(key, value);
        return value;
    }

    bool overlapWindow(const PlotTrace::View& view, const Model& a, const Segment& segment,
                       const Model& b, const Geometry& geometry, const QVector<int>& nearby)
    {
        if (segment.knots.isEmpty() || b.expression.hasBoundary())
            return false;
        const qsizetype comparisons = b.implicit() ? b.curve.equation.comparisons.size() : 1;
        const auto chords = segment.chords();
        for (qsizetype i = 0; i < comparisons; ++i) {
            if (b.implicit() && b.expression.constantComparison(i))
                continue;
            const auto matches = [&](const HNumber& t) {
                const auto p = point(a, t);
                if (!p)
                    return false;
                Value value;
                if (b.implicit()) {
                    const auto checked = field(b, p->numbers.x, p->numbers.y);
                    if (!checked)
                        return false;
                    value = checked->at(i);
                } else {
                    const auto checked = point(b, p->numbers.x);
                    if (!checked)
                        return false;
                    value = difference(p->numbers.y, checked->numbers.y);
                }
                return zero(value) && std::any_of(nearby.cbegin(), nearby.cend(),
                    [&](int index) { return onSegment(b, geometry.at(index), view, p->coordinates); });
            };
            const Interval span(a.parameter(segment.first), a.parameter(segment.last));
            if (!matches(span.at(0.5)) || !matches(span.at(0.25)) || !matches(span.at(0.75))
                || !matches(span.first)) {
                continue;
            }
            // Check every original knot and the middle of every chord.
            // A nonzero interval goes through the full scalar search.
            if (std::all_of(chords.cbegin(), chords.cend(), [&](const Segment& chord) {
                    const Interval step(a.parameter(chord.first), a.parameter(chord.last));
                    return matches(step.last) && matches(step.at(0.5));
                })) {
                return true;
            }
        }
        return false;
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
            return std::any_of(nearby.cbegin(), nearby.cend(), [&](int k) {
                const auto& boundary = geometry.at(k);
                return onSegment(b, boundary, view, p.coordinates)
                    && leavesZeroField(view, b, i, boundary, p);
            });
        };
        const qsizetype comparisons = b.implicit() ? b.curve.equation.comparisons.size() : 1;
        for (qsizetype i = 0; i < comparisons && !deadline.hasExpired(); ++i) {
            if (b.implicit() && b.expression.constantComparison(i))
                continue;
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
            const auto evaluate = [&](double t) { return valueAt(pointAt(t)); };

            ScalarRoots roots = scalarRoots(evaluate, !sameCoordinates(segment.a, segment.b));
            if (b.implicit() && !roots.overlap && !sameCoordinates(segment.a, segment.b))
                checkImplicitOverlap(view, segment, pointAt, evaluate, b, i, roots);
            if (roots.overlap) {
                const auto middle = pointAt(0.5);
                if (middle && nearB(middle->coordinates)) {
                    const auto values = b.implicit() ? field(b, middle->numbers.x, middle->numbers.y) : std::nullopt;
                    if (!b.implicit() || (values && inclusion(b, *values, i)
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
                    const auto included = inclusion(b, *values, i);
                    if (!included || (region && zero(values->at(i)) && !continuousField(*p, i)))
                        continue;
                    if (region)
                        other.included = included;
                } else {
                    if (!point(b, x))
                        continue;
                    // Use the independently evaluated ordinate of the second
                    // curve. It is often better conditioned than the first.
                    const auto evaluated = point(b, p->numbers.x);
                    if (!evaluated)
                        continue;
                    candidate.y = evaluated->numbers.y;
                    candidate.coordinates.setY(evaluated->coordinates.y());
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

    bool sharedParameterArc(const Model& a, const Interval& u, const Model& b, const Interval& v,
                            const PlotTrace::View& view)
    {
        const Interval common(qMax(u.first, v.first), qMin(u.last, v.last));
        if (common.span <= HNumber(0))
            return false;
        HNumber limit("1e-41");
        // Compare both coordinates with the same mathematical parameter.
        // Scale each field separately, including on highly unequal axes.
        const auto agree = [&](double t) {
            const HNumber parameter = common.at(t);
            const auto p = point(a, parameter);
            const auto q = point(b, parameter);
            if (!p || !q)
                return false;
            const auto same = [&](const HNumber& x, const HNumber& y) {
                const HNumber scale = qMax(HMath::abs(x), HMath::abs(y));
                return x == y || HMath::abs(x - y) <= scale * limit;
            };
            return same(p->numbers.x, q->numbers.x) && same(p->numbers.y, q->numbers.y);
        };
        if (!agree(0.5) || !agree(0.25) || !agree(0.75) || !agree(0.125) || !agree(0.875))
            return false;
        const auto first = point(a, common.at(0.125));
        const auto last = point(a, common.at(0.875));
        return first && last && length(view.screen(first->coordinates) - view.screen(last->coordinates)) > 0.02;
    }

    Refined parametricPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                           const Segment& sb, const Approach& approach)
    {
        Refined result;
        if (!(std::isfinite(sa.first) && std::isfinite(sa.last) && std::isfinite(sb.first) && std::isfinite(sb.last)))
            return result;
        const Interval u(a.parameter(sa.first), a.parameter(sa.last));
        const Interval v(b.parameter(sb.first), b.parameter(sb.last));
        if (parallel(sa, sb) && sharedParameterArc(a, u, b, v, view)) {
            result.overlap = true;
            return result;
        }
        const System system = [&](const Location& t) -> PairValue {
            const auto p = point(a, u.at(t.u));
            const auto q = point(b, v.at(t.v));
            if (!p || !q)
                return {undefined, undefined};
            return {difference(p->numbers.x, q->numbers.x), difference(p->numbers.y, q->numbers.y)};
        };
        if (parallel(sa, sb)) {
            // The nearest points of parallel chords are often their ends.
            // Start the overlap check inside the part they share, where
            // the projection can follow the arc in either direction.
            const QPointF delta = sa.b - sa.a;
            const double squared = QPointF::dotProduct(delta, delta);
            const QPointF other = sb.b - sb.a;
            const double otherSquared = QPointF::dotProduct(other, other);
            if (squared > 0 && otherSquared > 0) {
                const double first = QPointF::dotProduct(sb.a - sa.a, delta) / squared;
                const double last = QPointF::dotProduct(sb.b - sa.a, delta) / squared;
                const double lo = qMax(0., qMin(first, last));
                const double hi = qMin(1., qMax(first, last));
                if (lo < hi) {
                    const double along = (lo + hi) / 2;
                    const double across = QPointF::dotProduct(sa.a + along * delta - sb.a, other) / otherSquared;
                    if (sharedArc(system, Location(QPointF(along, qBound(0., across, 1.))))) {
                        result.overlap = true;
                        return result;
                    }
                }
            }
        }
        const Location seed(QPointF(approach.first, approach.second));
        auto root = newton(system, seed);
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

    Refined implicitPair(const PlotTrace::View& view, const Model& a, const Segment& sa, const Model& b,
                          const Segment& sb, const Approach& approach)
    {
        Refined result;
        const QRectF search = sa.bounds.adjusted(-candidateMargin, -candidateMargin, candidateMargin, candidateMargin)
            .intersected(sb.bounds.adjusted(-candidateMargin, -candidateMargin, candidateMargin, candidateMargin))
            .intersected(view.graph);
        if (search.isEmpty())
            return result;
        const QPointF lower = view.coordinates(search.bottomLeft());
        const QPointF upper = view.coordinates(search.topRight());
        if (!std::isfinite(lower.x()) || !std::isfinite(lower.y()) || !std::isfinite(upper.x()) || !std::isfinite(upper.y())
            || lower.x() == upper.x() || lower.y() == upper.y()) {
            result.precision = true;
            return result;
        }
        const Interval x(PlotTrace::number(lower.x()), PlotTrace::number(upper.x()));
        const Interval y(PlotTrace::number(lower.y()), PlotTrace::number(upper.y()));
        const QPointF pixel = ((sa.a + approach.first * (sa.b - sa.a)) + (sb.a + approach.second * (sb.b - sb.a))) / 2;
        const QPointF initial = view.coordinates(pixel);
        const Location seed(QPointF(qBound(0., (initial.x() - lower.x()) / (upper.x() - lower.x()), 1.),
                                     qBound(0., (initial.y() - lower.y()) / (upper.y() - lower.y()), 1.)));
        for (qsizetype i = 0; i < a.curve.equation.comparisons.size() && !deadline.hasExpired(); ++i) {
            if (a.expression.constantComparison(i))
                continue;
            for (qsizetype j = 0; j < b.curve.equation.comparisons.size() && !deadline.hasExpired(); ++j) {
                if (b.expression.constantComparison(j))
                    continue;
                const auto component = [&](const Location& t, size_t index) {
                    const auto values = field(index == 0 ? a : b, x.at(t.u), y.at(t.v));
                    return values ? values->at(index == 0 ? i : j) : undefined;
                };
                const System system = [&](const Location& t) -> PairValue {
                    return {component(t, 0), component(t, 1)};
                };
                QVector<SystemRoot> roots;
                if (parallel(sa, sb))
                    roots = tangentSystem(system, seed, component);
                if (roots.isEmpty()) {
                    if (const auto root = newton(system, seed))
                        roots.append(*root);
                }
                if ((roots.isEmpty() || roots.first().singular)
                    && sharedArc(system, roots.isEmpty() ? seed : roots.first().at)) {
                    result.overlap = true;
                    continue;
                }
                for (const auto& root : roots) {
                    const HNumber u = x.at(root.at.u);
                    const HNumber v = y.at(root.at.v);
                    const QPointF coordinates(asDouble(u), asDouble(v));
                    if (!inView(view, coordinates) || !onSegment(a, sa, view, coordinates)
                        || !onSegment(b, sb, view, coordinates)) {
                        continue;
                    }
                    const auto p = field(a, u, v);
                    const auto q = field(b, u, v);
                    if (!p || !q)
                        continue;
                    const auto includedA = inclusion(a, *p, i);
                    const auto includedB = inclusion(b, *q, j);
                    if (!includedA || !includedB)
                        continue;
                    const QPointF error(std::abs(asDouble(x.span)) * root.uncertainty,
                                        std::abs(asDouble(y.span)) * root.uncertainty);
                    QVector<Member> members{{a.curve.id, a.expression.hasBoundary() ? includedA : std::nullopt, {}},
                                             {b.curve.id, b.expression.hasBoundary() ? includedB : std::nullopt, {}}};
                    result.points.append({coordinates, u, v, error, std::move(members)});
                }
            }
        }
        return result;
    }
};

Refinement::Refinement()
    : m_probes(std::make_unique<Probes>())
{}

Refinement::~Refinement() = default;

qsizetype Refinement::completedChords() const
{
    return m_probes->nextChord;
}

std::optional<Refined> Refinement::advance(const PlotTrace::View& view, const Model& a, const Segment& segment,
                                          const Model& b, const Geometry& geometry, const QVector<int>& nearby,
                                          QDeadlineTimer deadline, int& evaluations)
{
    m_probes->deadline = deadline;
    m_probes->evaluations = &evaluations;
    Refined result;
    if (a.implicit() || b.curve.equation.curve()) {
        if (!nearby.isEmpty()) {
            const Segment& other = geometry.at(nearby.first());
            const Approach approach = closest(segment, other);
            result = a.implicit() ? m_probes->implicitPair(view, a, segment, b, other, approach)
                                  : m_probes->parametricPair(view, a, segment, b, other, approach);
        }
    } else {
        auto& probes = *m_probes;
        if (!probes.overlapChecked) {
            if (probes.overlapWindow(view, a, segment, b, geometry, nearby)) {
                result.overlap = true;
                return result;
            }
            if (deadline.hasExpired())
                return std::nullopt;
            probes.overlapChecked = true;
            probes.chords = segment.chords();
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
    result.limited = m_probes->limited;
    return result;
}

} // namespace PlotIntersections
