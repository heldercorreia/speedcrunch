// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/evaluator.h"
#include "core/session/sessionhistory.h"
#include "core/settings/settings.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotparametric.h"
#include "gui/plots/plotrestriction.h"
#include "gui/plots/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QLineF>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <utility>

namespace {

using Domain = PlotParametric::Domain;
using CurveError = PlotParametric::Error;
using DomainError = PlotParametric::DomainError;

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
const double pi = std::acos(-1.0);

const QStringList& plotFunctions()
{
    static const QStringList functions = QStringLiteral(
        "abs cbrt ceil floor frac int sgn sqrt exp ln log10 log2 sin cos tan cot sec csc "
        "arcsin arccos arctan arctan2 erf erfc erfi gamma lngamma max min round roundeven trunc")
                                             .split(QLatin1Char(' '));
    return functions;
}

// The plots evaluate with the settings of a session, and so do these tests.
class EvaluationScope {
public:
    explicit EvaluationScope(char angle = 'r', bool complex = false)
        : m_scope(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = angle;
        context.complexOn = complex;
        m_scope.apply(context);
    }

private:
    ScopedEvaluationContext m_scope;
};

PlotParametric::DomainResult domainOf(const QString& text, char angle = 'r')
{
    EvaluationScope scope(angle);
    Evaluator evaluator(plotFunctions());
    evaluator.initializeBuiltInVariables();
    const PlotEquation equation = PlotEquation::parse(text, evaluator);
    return equation.parametric.domain(evaluator, angle);
}

// A curve with its points in exact doubles, in original coordinates.
struct Curve {
    const char* name;
    std::function<QPointF(double)> point;
    Domain domain;
    // Values of t where the curve has a jump or a pole.
    QVector<double> breaks = {};
};

QPointF reciprocalPoint(double t, bool swap)
{
    const double value = t == 0 ? undefined : 1 / t;
    return swap ? QPointF(value, t) : QPointF(t, value);
}

const QVector<Curve>& basicCurves()
{
    static const QVector<Curve> curves{
        {"circle", [](double t) { return QPointF(std::cos(t), std::sin(t)); }, {0, 2 * pi}},
        {"ellipse", [](double t) { return QPointF(3 * std::cos(t), 2 * std::sin(t)); }, {0, 2 * pi}},
        {"parabola", [](double t) { return QPointF(t, t * t); }, {-5, 5}},
        {"vertical line", [](double t) { return QPointF(2, t); }, {-5, 5}},
        {"horizontal line", [](double t) { return QPointF(t, 3); }, {-5, 5}},
        {"diagonal line", [](double t) { return QPointF(2 * t, 3 * t); }, {0, 1}},
    };
    return curves;
}

const QVector<Curve>& complexCurves()
{
    static const QVector<Curve> curves{
        {"lissajous", [](double t) { return QPointF(std::sin(3 * t), std::sin(2 * t)); }, {0, 2 * pi}},
        {"figure eight", [](double t) { return QPointF(std::sin(t), std::sin(2 * t)); }, {0, 2 * pi}},
        {"astroid", [](double t) { return QPointF(std::pow(std::cos(t), 3), std::pow(std::sin(t), 3)); }, {0, 2 * pi}},
        {"spiral", [](double t) { return QPointF(t * std::cos(t), t * std::sin(t)); }, {0, 6 * pi}},
        {"cycloid", [](double t) { return QPointF(t - std::sin(t), 1 - std::cos(t)); }, {0, 4 * pi}},
        {"cardioid",
         [](double t) { return QPointF((1 + std::cos(t)) * std::cos(t), (1 + std::cos(t)) * std::sin(t)); },
         {0, 2 * pi}},
    };
    return curves;
}

const QVector<Curve>& discontinuousCurves()
{
    static const QVector<Curve> curves{
        {"reciprocal", [](double t) { return reciprocalPoint(t, false); }, {-1, 1}, {0}},
        {"swapped reciprocal", [](double t) { return reciprocalPoint(t, true); }, {-1, 1}, {0}},
        {"tangent", [](double t) { return QPointF(std::tan(t), t); }, {-pi, pi}, {-pi / 2, pi / 2}},
        {"square root", [](double t) { return QPointF(t < 0 ? undefined : std::sqrt(t), t); }, {-1, 1}},
        {"logarithm", [](double t) { return QPointF(t <= 0 ? undefined : std::log(t), t); }, {-1, 2}},
        {"floor", [](double t) { return QPointF(std::floor(t), t); }, {-3, 3}, {-2, -1, 0, 1, 2, 3}},
    };
    return curves;
}

struct Result {
    QVector<ParametricPlotSampler::Sample> samples;
    QVector<QPointF> curve;
    std::optional<ParametricPlotSampler::Endpoint> start;
    std::optional<ParametricPlotSampler::Endpoint> end;
    qsizetype evaluations = 0;
    bool limited = false;
    bool precisionLimited = false;
};

PlotSampler::Viewport viewport(const PlotRange& range, double width = 640, double height = 640)
{
    return {range.xMin, range.xMax, range.yMin, range.yMax, width, height,
            PlotAxis::sampleResolution(PlotAxis::linearLimits, range.xMin, range.xMax),
            PlotAxis::sampleResolution(PlotAxis::linearLimits, range.yMin, range.yMax)};
}

Result sample(const PlotSampler::Viewport& view, const Domain& domain,
              const std::function<QPointF(double)>& point,
              const ParametricPlotSampler::Limits& limits = ParametricPlotSampler::Limits())
{
    ParametricPlotSampler sampler;
    sampler.start(view, domain, limits);
    while (!sampler.atEnd()) {
        if (!sampler.step([&](double t) { return std::optional<QPointF>(point(t)); }))
            break;
    }
    return {sampler.samples(), sampler.curve(), sampler.startPoint(), sampler.endPoint(), sampler.evaluations(),
            sampler.limited(), sampler.precisionLimited()};
}

struct Screen {
    const PlotSampler::Viewport& view;

    QPointF operator()(const QPointF& point) const
    {
        const double x = (point.x() - view.xMin) / (view.xMax - view.xMin) * view.width;
        const double y = (view.yMax - point.y()) / (view.yMax - view.yMin) * view.height;
        constexpr double limit = 1e15;
        return {qBound(-limit, x, limit), qBound(-limit, y, limit)};
    }
    bool visible(const QPointF& pixel, double margin = 0) const
    {
        return pixel.x() >= -margin && pixel.x() <= view.width + margin && pixel.y() >= -margin
            && pixel.y() <= view.height + margin;
    }
};

double distanceToSegment(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF delta = b - a;
    const double lengthSquared = QPointF::dotProduct(delta, delta);
    const double s = lengthSquared > 0 ? qBound(0.0, QPointF::dotProduct(point - a, delta) / lengthSquared, 1.0) : 0.0;
    const QPointF nearest = a + s * delta;
    return std::hypot(point.x() - nearest.x(), point.y() - nearest.y());
}

bool defined(const QPointF& point)
{
    return !std::isnan(point.x()) && !std::isnan(point.y());
}

bool tracedIntervalsMatch(const Result& result, const QVector<double>& parameters)
{
    if (parameters.size() != result.curve.size())
        return false;
    auto sample = result.samples.cbegin();
    for (qsizetype i = 0; i < parameters.size(); ++i) {
        const double t = parameters.at(i);
        if (std::isnan(t)) {
            if (defined(result.curve.at(i)))
                return false;
            continue;
        }
        sample = std::lower_bound(sample, result.samples.cend(), t,
                                  [](const ParametricPlotSampler::Sample& point, double value) { return point.t < value; });
        if (sample == result.samples.cend() || sample->t != t || sample->point != result.curve.at(i))
            return false;
        if (i > 0 && !std::isnan(parameters.at(i - 1))
            && (sample == result.samples.cbegin() || (sample - 1)->t != parameters.at(i - 1) || (sample - 1)->breakAfter)) {
            return false;
        }
    }
    return true;
}

bool nearBreak(const Curve& curve, double a, double b)
{
    return std::any_of(curve.breaks.cbegin(), curve.breaks.cend(), [&](double t) { return t >= a && t <= b; });
}

// Checks the sampled curve against the exact one, in pixels. Every visible
// point of the exact curve lies near the drawn line between the samples
// around it, and every drawn line that is longer than a few pixels follows
// the exact curve, so that no line joins two parts of the curve that the
// curve itself does not join. Returns the first problem.
QString verify(const Curve& curve, const PlotSampler::Viewport& view, const Result& result,
               double tolerancePx = 1.5)
{
    const Screen screen{view};
    const auto& samples = result.samples;
    if (samples.isEmpty())
        return QStringLiteral("no samples");
    if (samples.first().t != curve.domain.first() || samples.last().t != curve.domain.last())
        return QStringLiteral("samples do not span the interval");
    for (qsizetype i = 1; i < samples.size(); ++i) {
        if (!(samples.at(i).t > samples.at(i - 1).t))
            return QStringLiteral("samples out of order at %1").arg(i);
    }
    // Every visible exact point lies near the line of its interval.
    constexpr int checks = 20000;
    for (int k = 0; k <= checks; ++k) {
        const double t = curve.domain.first() + (curve.domain.last() - curve.domain.first()) * k / checks;
        const QPointF exact = curve.point(t);
        if (!defined(exact) || !std::isfinite(exact.x()) || !std::isfinite(exact.y()))
            continue;
        const QPointF pixel = screen(exact);
        if (!screen.visible(pixel))
            continue;
        const auto after = std::upper_bound(samples.cbegin(), samples.cend(), t,
                                            [](double value, const auto& sample) { return value < sample.t; });
        const qsizetype i = qMax<qsizetype>(0, (after - samples.cbegin()) - 1);
        const auto& left = samples.at(i);
        if (left.t == t)
            continue;
        if (i + 1 >= samples.size())
            continue;
        const auto& right = samples.at(i + 1);
        if (nearBreak(curve, left.t, right.t))
            continue;
        double distance = std::numeric_limits<double>::infinity();
        if (defined(left.point) && defined(right.point) && !left.breakAfter)
            distance = distanceToSegment(pixel, screen(left.point), screen(right.point));
        else if (!defined(left.point) || !defined(right.point))
            continue;
        // A pass that ran out of samples leaves out what it could not
        // follow. One that did not leaves out nothing that shows.
        else if (left.unresolved && (result.limited || result.precisionLimited))
            continue;
        if (distance > tolerancePx) {
            return QStringLiteral("t = %1 at (%2, %3) lies %4 px from the curve")
                .arg(t, 0, 'g', 17).arg(exact.x()).arg(exact.y()).arg(distance);
        }
    }
    // Every long visible line follows the exact curve.
    for (qsizetype i = 0; i + 1 < samples.size(); ++i) {
        const auto& left = samples.at(i);
        const auto& right = samples.at(i + 1);
        if (left.breakAfter || !defined(left.point) || !defined(right.point))
            continue;
        const QPointF a = screen(left.point);
        const QPointF b = screen(right.point);
        if (std::hypot(b.x() - a.x(), b.y() - a.y()) < 4)
            continue;
        for (int part = 1; part < 8; ++part) {
            const QPointF along = a + (b - a) * (part / 8.0);
            if (!screen.visible(along))
                continue;
            double nearest = std::numeric_limits<double>::infinity();
            constexpr int subsamples = 256;
            for (int k = 0; k <= subsamples; ++k) {
                const QPointF exact = curve.point(left.t + (right.t - left.t) * k / subsamples);
                if (defined(exact))
                    nearest = qMin(nearest, std::hypot(screen(exact).x() - along.x(), screen(exact).y() - along.y()));
            }
            if (nearest > 2 * tolerancePx) {
                return QStringLiteral("the line from t = %1 to %2 leaves the curve by %3 px")
                    .arg(left.t, 0, 'g', 17).arg(right.t, 0, 'g', 17).arg(nearest);
            }
        }
    }
    return {};
}

void addCurveRows(const QVector<Curve>& curves)
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<PlotRange>("range");
    const PlotRange views[] = {{-10, 10, -10, 10}, {-2.5, 2.5, -2.5, 2.5}, {-0.6, 0.4, 0.3, 1.3}};
    const char* names[] = {"default", "close", "zoomed"};
    for (int c = 0; c < curves.size(); ++c) {
        for (int v = 0; v < 3; ++v)
            QTest::addRow("%s, %s view", curves.at(c).name, names[v]) << c << views[v];
    }
}

// Whether the box around a line meets a rectangle. A line along an axis has
// an empty box, which QRectF::intersects() never finds.
bool boxMeets(const QRectF& bounds, const QPointF& a, const QPointF& b)
{
    return qMax(a.x(), b.x()) >= bounds.left() && qMin(a.x(), b.x()) <= bounds.right()
        && qMax(a.y(), b.y()) >= bounds.top() && qMin(a.y(), b.y()) <= bounds.bottom();
}

// How far a pixel lies outside the view.
double distanceToView(const PlotSampler::Viewport& view, const QPointF& pixel)
{
    const double dx = qMax(0.0, qMax(-pixel.x(), pixel.x() - view.width));
    const double dy = qMax(0.0, qMax(-pixel.y(), pixel.y() - view.height));
    return std::hypot(dx, dy);
}

// What a contour draws: its lines, and its polylines of a single point,
// which draw dots.
struct Drawn {
    QVector<QLineF> lines;
    QVector<QPointF> dots;
};

Drawn drawn(const QVector<QPointF>& contour)
{
    Drawn result;
    qsizetype runStart = 0;
    for (qsizetype i = 0; i < contour.size(); ++i) {
        if (defined(contour.at(i))) {
            if (i + 1 < contour.size() && defined(contour.at(i + 1)))
                result.lines.append({contour.at(i), contour.at(i + 1)});
            continue;
        }
        if (i - runStart == 1)
            result.dots.append(contour.at(runStart));
        runStart = i + 1;
    }
    return result;
}

// The polylines of a contour that have a point in the view.
int visibleRuns(const PlotSampler::Viewport& view, const QVector<QPointF>& contour)
{
    const Screen screen{view};
    int runs = 0;
    bool seen = false;
    for (const QPointF& point : contour) {
        if (!defined(point)) {
            runs += seen;
            seen = false;
        } else {
            seen = seen || screen.visible(screen(point));
        }
    }
    return runs;
}

// The distance from a point of the screen to the curve that a test expects,
// in pixels, and where known, the farthest distance along a line.
struct Reference {
    std::function<double(const QPointF& pixel)> distance;
    std::function<double(const QPointF& a, const QPointF& b)> line = {};

    double operator()(const QPointF& pixel) const { return distance(pixel); }
};

// The distance from a point to the ellipse x²/a² + y²/b² = 1, after
// D. Eberly, "Distance from a Point to an Ellipse, an Ellipsoid, or a
// Hyperellipsoid".
double ellipseDistance(QPointF point, double a, double b)
{
    double y0 = std::abs(point.x());
    double y1 = std::abs(point.y());
    double e0 = a;
    double e1 = b;
    if (e0 < e1) {
        std::swap(e0, e1);
        std::swap(y0, y1);
    }
    if (y1 > 0) {
        if (y0 > 0) {
            const double z0 = y0 / e0;
            const double z1 = y1 / e1;
            const double g = z0 * z0 + z1 * z1 - 1;
            if (g == 0)
                return 0;
            const double r0 = (e0 / e1) * (e0 / e1);
            double s0 = z1 - 1;
            double s1 = g < 0 ? 0 : std::hypot(r0 * z0, z1) - 1;
            double s = 0;
            for (int i = 0; i < 200; ++i) {
                s = s0 / 2 + s1 / 2;
                if (s == s0 || s == s1)
                    break;
                const double n0 = r0 * z0 / (s + r0);
                const double n1 = z1 / (s + 1);
                const double value = n0 * n0 + n1 * n1 - 1;
                if (value > 0)
                    s0 = s;
                else if (value < 0)
                    s1 = s;
                else
                    break;
            }
            return std::hypot(r0 * y0 / (s + r0) - y0, y1 / (s + 1) - y1);
        }
        return std::abs(y1 - e1);
    }
    const double numerator = e0 * y0;
    const double denominator = e0 * e0 - e1 * e1;
    if (numerator < denominator) {
        const double share = numerator / denominator;
        return std::hypot(e0 * share - y0, e1 * std::sqrt(1 - share * share));
    }
    return std::abs(y0 - e0);
}

// The unit circle, which is an ellipse on axes with different scales.
Reference unitCircle(const PlotSampler::Viewport& view)
{
    const Screen screen{view};
    const QPointF center = screen({0, 0});
    const double a = view.width / (view.xMax - view.xMin);
    double b = view.height / (view.yMax - view.yMin);
    // Spans of the same size can differ in their last bits.
    const bool round = std::abs(a - b) <= 1e-9 * a;
    if (round)
        b = a;
    Reference reference{[center, a, b](const QPointF& pixel) {
        const QPointF offset = pixel - center;
        if (a == b)
            return std::abs(std::hypot(offset.x(), offset.y()) - a);
        return ellipseDistance(offset, a, b);
    }};
    if (round) {
        // The radial error: at the ends, and at the point of the line
        // closest to the center, where a line across the circle strays
        // farthest inside.
        reference.line = [center, a](const QPointF& p, const QPointF& q) {
            const double atEnds = qMax(std::abs(QLineF(center, p).length() - a), std::abs(QLineF(center, q).length() - a));
            return qMax(atEnds, a - distanceToSegment(center, p, q));
        };
        return reference;
    }
    // Both ends of a drawn line lie on the ellipse, so the line lies inside
    // it, where the distance to the ellipse along the line has a single
    // maximum. Where the line is short, the ellipse bends at most as much as
    // a circle with its tightest radius, which bounds that maximum.
    const double tightest = qMin(a, b) * qMin(a, b) / qMax(a, b);
    reference.line = [center, a, b, tightest](const QPointF& p, const QPointF& q) {
        const double length = QLineF(p, q).length();
        const double atEnds = qMax(ellipseDistance(p - center, a, b), ellipseDistance(q - center, a, b));
        if (length <= 2 * tightest) {
            const double bulge = tightest - std::sqrt(tightest * tightest - length * length / 4);
            if (bulge <= ParametricPlotSampler::tolerance / 2)
                return atEnds + bulge;
        }
        double low = 0;
        double high = 1;
        for (int i = 0; i < 80; ++i) {
            const double m1 = low + (high - low) / 3;
            const double m2 = high - (high - low) / 3;
            if (ellipseDistance(p + (q - p) * m1 - center, a, b) < ellipseDistance(p + (q - p) * m2 - center, a, b))
                low = m1;
            else
                high = m2;
        }
        return qMax(atEnds, ellipseDistance(p + (q - p) * (low / 2 + high / 2) - center, a, b));
    };
    return reference;
}

// The spiral (t cos(1/t); t sin(1/t)) for t from 0 to 1, on axes with the
// same scale. Its turns are nearly circles, so the turn that crosses the
// ray from the origin through a point closest to it is close to the nearest
// point of the curve; a short search along t finds that point.
Reference reciprocalSpiral(const PlotSampler::Viewport& view)
{
    const Screen screen{view};
    const double scale = view.width / (view.xMax - view.xMin);
    const QPointF origin = screen({0, 0});
    const auto at = [screen](double t) { return screen({t * std::cos(1 / t), t * std::sin(1 / t)}); };
    return Reference{[=](const QPointF& pixel) {
        const QPointF offset = pixel - origin;
        const double radius = std::hypot(offset.x(), offset.y()) / scale;
        // The Y axis of the screen points down.
        const double angle = std::atan2(-offset.y(), offset.x());
        double best = std::hypot(pixel.x() - at(1).x(), pixel.y() - at(1).y());
        if (radius * scale <= ParametricPlotSampler::tolerance)
            return qMin(best, radius * scale);
        const double turn = std::round((1 / radius - angle) / (2 * pi));
        for (double k = turn - 1; k <= turn + 1; ++k) {
            const double phase = angle + 2 * pi * k;
            if (phase < 1)
                continue;
            const double t = 1 / phase;
            // Within a quarter turn either way, the distance along t has a
            // single minimum.
            double low = 1 / (phase + pi / 2);
            double high = phase - pi / 2 > 1 ? 1 / (phase - pi / 2) : 1.0;
            for (int i = 0; i < 100; ++i) {
                const double m1 = low + (high - low) / 3;
                const double m2 = high - (high - low) / 3;
                const QPointF p1 = at(m1);
                const QPointF p2 = at(m2);
                if (std::hypot(pixel.x() - p1.x(), pixel.y() - p1.y())
                    < std::hypot(pixel.x() - p2.x(), pixel.y() - p2.y())) {
                    high = m2;
                } else {
                    low = m1;
                }
            }
            const QPointF nearest = at(low / 2 + high / 2);
            best = qMin(best, std::hypot(pixel.x() - nearest.x(), pixel.y() - nearest.y()));
            best = qMin(best, std::abs(radius - t) * scale);
        }
        return best;
    }};
}

// The graph of sin(1/u) for u from 0 to 1, as (u; sin(1/u)), or as
// (sin(1/u); u) when transposed. Beside a point, the graph reaches every
// height from -1 to 1 within a period of sin(1/u), so the distance is at
// most the length of a period across; where that is long, a search along u
// finds the nearest point.
Reference reciprocalSine(const PlotSampler::Viewport& view, bool transposed)
{
    const Screen screen{view};
    const double scaleX = view.width / (view.xMax - view.xMin);
    const double scaleY = view.height / (view.yMax - view.yMin);
    const double across = transposed ? scaleY : scaleX;
    const double along = transposed ? scaleX : scaleY;
    const auto at = [=](double u) {
        return transposed ? screen({std::sin(1 / u), u}) : screen({u, std::sin(1 / u)});
    };
    return Reference{[=](const QPointF& pixel) {
        const QPointF point(view.xMin + pixel.x() / scaleX, view.yMax - pixel.y() / scaleY);
        const double u = transposed ? point.y() : point.x();
        const double v = transposed ? point.x() : point.y();
        const double clamped = qBound(1e-300, u, 1.0);
        double best = std::hypot((u - clamped) * across, (v - std::sin(1 / clamped)) * along);
        // The next full period to the right reaches every height.
        if (std::abs(v) <= 1 && 2 * pi * clamped < 0.5) {
            const double period = 2 * pi * clamped * clamped / (1 - 2 * pi * clamped);
            if (clamped + period <= 1)
                best = qMin(best, std::abs(u - clamped) * across + period * across);
        }
        if (best <= ParametricPlotSampler::tolerance / 4)
            return best;
        const double reach = best / across;
        const double low = qMax(1e-300, u - reach);
        const double high = qMin(1.0, u + reach);
        if (!(low < high))
            return best;
        constexpr int steps = 4096;
        double nearestU = low;
        for (int k = 0; k <= steps; ++k) {
            const double w = low + (high - low) * k / steps;
            const QPointF p = at(w);
            const double distance = std::hypot(pixel.x() - p.x(), pixel.y() - p.y());
            if (distance < best) {
                best = distance;
                nearestU = w;
            }
        }
        // Closer between the samples next to the nearest one.
        double a = qMax(low, nearestU - (high - low) / steps);
        double b = qMin(high, nearestU + (high - low) / steps);
        for (int i = 0; i < 60; ++i) {
            const double m1 = a + (b - a) / 3;
            const double m2 = b - (b - a) / 3;
            const QPointF p1 = at(m1);
            const QPointF p2 = at(m2);
            if (std::hypot(pixel.x() - p1.x(), pixel.y() - p1.y()) < std::hypot(pixel.x() - p2.x(), pixel.y() - p2.y()))
                b = m2;
            else
                a = m1;
        }
        const QPointF p = at(a / 2 + b / 2);
        return qMin(best, std::hypot(pixel.x() - p.x(), pixel.y() - p.y()));
    }};
}

// The farthest that any drawn line lies from the curve on screen, all along
// each line, and where.
struct Deviation {
    double pixels = 0;
    QPointF where;
};

// A drawn line, with the values of t of its ends.
struct DrawnLine {
    QLineF line;
    double from;
    double to;
};

// The lines that a pass draws, from its samples. Checks that they are the
// lines of its contour.
QVector<DrawnLine> drawnLines(const Result& result, QString* problem)
{
    QVector<DrawnLine> lines;
    for (qsizetype i = 0; i + 1 < result.samples.size(); ++i) {
        const auto& left = result.samples.at(i);
        const auto& right = result.samples.at(i + 1);
        if (defined(left.point) && defined(right.point) && !left.breakAfter)
            lines.append({{left.point, right.point}, left.t, right.t});
    }
    const Drawn geometry = drawn(result.curve);
    bool same = geometry.lines.size() == lines.size();
    for (qsizetype i = 0; same && i < lines.size(); ++i)
        same = geometry.lines.at(i) == lines.at(i).line;
    if (!same && problem)
        *problem = QStringLiteral("the contour has other lines than the samples");
    return lines;
}

// Measures each line against the curve between its ends first, which is
// cheap: every point of the line has a point of that part of the curve
// close by. Only a line that strays from that part is measured against all
// of the curve, all along.
Deviation deviation(const PlotSampler::Viewport& view, const QVector<DrawnLine>& lines,
                    const std::function<QPointF(double)>& point, const Reference& reference)
{
    const Screen screen{view};
    Deviation worst;
    const auto toView = [&](const QPointF& pixel) {
        return QPointF(view.xMin + pixel.x() / view.width * (view.xMax - view.xMin),
                       view.yMax - pixel.y() / view.height * (view.yMax - view.yMin));
    };
    for (const DrawnLine& drawnLine : lines) {
        const QPointF a = screen(drawnLine.line.p1());
        const QPointF b = screen(drawnLine.line.p2());
        if (reference.line) {
            const double distance = reference.line(a, b);
            if (distance > worst.pixels)
                worst = {distance, toView((a + b) / 2)};
            continue;
        }
        const double length = std::hypot(b.x() - a.x(), b.y() - a.y());
        // Both ends lie on the curve, so no point of a short line lies
        // farther from it than half the line.
        if (length <= 2 * ParametricPlotSampler::tolerance)
            continue;
        // Points of the curve between the ends, a quarter pixel apart. A
        // part of the curve much longer than the line does not follow it.
        QVector<QPointF> arc{a};
        double t = drawnLine.from;
        double step = (drawnLine.to - drawnLine.from) / 16;
        const qsizetype most = qMin(qsizetype(16384), qsizetype(length * 16) + 64);
        while (t < drawnLine.to && arc.size() < most) {
            double next = qMin(drawnLine.to, t + step);
            QPointF there = screen(point(next));
            while (QLineF(arc.constLast(), there).length() > 0.25 && next - t > (drawnLine.to - drawnLine.from) * 1e-12) {
                next = t + (next - t) / 2;
                there = screen(point(next));
            }
            arc.append(there);
            step = 2 * (next - t);
            t = next;
        }
        // Every point of the line is as close to some point of the arc as
        // the widest gap between their places along the line allows.
        const QPointF direction = (b - a) / length;
        QVector<double> along{0, length};
        double off = 0;
        for (const QPointF& p : arc) {
            const double s = QPointF::dotProduct(p - a, direction);
            if (s < 0 || s > length)
                continue;
            along.append(s);
            off = qMax(off, std::abs(direction.x() * (p.y() - a.y()) - direction.y() * (p.x() - a.x())));
        }
        std::sort(along.begin(), along.end());
        double gap = 0;
        for (qsizetype i = 1; i < along.size(); ++i)
            gap = qMax(gap, along.at(i) - along.at(i - 1));
        const double bound = arc.size() < most ? std::hypot(gap / 2, off) : std::numeric_limits<double>::infinity();
        if (bound <= ParametricPlotSampler::tolerance) {
            if (bound > worst.pixels)
                worst = {bound, toView((a + b) / 2)};
            continue;
        }
        // All of the curve, a quarter pixel apart along the line.
        const int steps = qBound(1, int(std::ceil(length * 4)), 1 << 16);
        for (int k = 0; k <= steps; ++k) {
            const QPointF pixel = a + (b - a) * (double(k) / steps);
            const double distance = reference(pixel);
            if (distance > worst.pixels)
                worst = {distance, toView(pixel)};
        }
    }
    return worst;
}

// The share of the visible points of the expected curve that a drawn line
// or dot passes within a pixel and a half of.
double coverage(const PlotSampler::Viewport& view, const Drawn& geometry, const QVector<QPointF>& expected)
{
    const Screen screen{view};
    const int width = int(std::ceil(view.width)) + 1;
    const int height = int(std::ceil(view.height)) + 1;
    QVector<bool> covered(width * height, false);
    const auto mark = [&](const QPointF& pixel) {
        const int x = int(std::floor(pixel.x()));
        const int y = int(std::floor(pixel.y()));
        if (x >= 0 && x < width && y >= 0 && y < height)
            covered[y * width + x] = true;
    };
    for (const QPointF& dot : geometry.dots)
        mark(screen(dot));
    for (const QLineF& line : geometry.lines) {
        const QPointF a = screen(line.p1());
        const QPointF b = screen(line.p2());
        if (!boxMeets(QRectF(-2, -2, view.width + 4, view.height + 4), a, b))
            continue;
        const int steps = qBound(1, int(std::ceil(QLineF(a, b).length() * 4)), 1 << 20);
        for (int k = 0; k <= steps; ++k)
            mark(a + (b - a) * (double(k) / steps));
    }
    int counted = 0;
    int found = 0;
    for (const QPointF& point : expected) {
        const QPointF pixel = screen(point);
        if (!screen.visible(pixel, -2))
            continue;
        ++counted;
        const int x = int(std::floor(pixel.x()));
        const int y = int(std::floor(pixel.y()));
        bool hit = false;
        for (int dy = -1; dy <= 1 && !hit; ++dy) {
            for (int dx = -1; dx <= 1 && !hit; ++dx) {
                const int cx = x + dx;
                const int cy = y + dy;
                hit = cx >= 0 && cx < width && cy >= 0 && cy < height && covered.at(cy * width + cx);
            }
        }
        found += hit;
    }
    return counted > 0 ? double(found) / counted : 1;
}

// Points of a curve no more than about half a pixel apart on screen, where
// it shows. Away from the view, a step can be as long as the way back to it.
QVector<QPointF> densePoints(const PlotSampler::Viewport& view, const std::function<QPointF(double)>& point,
                             double from, double to)
{
    const Screen screen{view};
    QVector<QPointF> result;
    double t = from;
    double step = (to - from) / 1024;
    result.append(point(t));
    while (t < to && result.size() < 4000000) {
        const QPointF here = screen(result.constLast());
        const double reach = qMax(0.5, distanceToView(view, here) / 2);
        double next = qMin(to, t + step);
        QPointF there = screen(point(next));
        while (std::hypot(there.x() - here.x(), there.y() - here.y()) > reach && next - t > (to - from) * 1e-15) {
            next = t + (next - t) / 2;
            there = screen(point(next));
        }
        result.append(point(next));
        step = 2 * (next - t);
        t = next;
    }
    return result;
}

QVector<QPointF> circlePoints(const PlotSampler::Viewport& view)
{
    return densePoints(view, [](double angle) { return QPointF(std::cos(angle), std::sin(angle)); }, 0, 2 * pi);
}

// Whether every interval that shows and has no line between samples that
// are far apart on screen made the sampler report its limit.
bool limitsReported(const PlotSampler::Viewport& view, const Result& result)
{
    const Screen screen{view};
    for (qsizetype i = 0; i + 1 < result.samples.size(); ++i) {
        const auto& left = result.samples.at(i);
        if (!left.unresolved)
            continue;
        const QPointF a = screen(left.point);
        const QPointF b = screen(result.samples.at(i + 1).point);
        const bool shows = QLineF(a, b).length() > ParametricPlotSampler::tolerance
            && boxMeets(QRectF(-4, -4, view.width + 8, view.height + 8), a, b);
        if (shows && !result.limited && !result.precisionLimited)
            return false;
    }
    return true;
}

struct OscillatingCurve {
    const char* name;
    std::function<QPointF(double)> point;
    // Gives the reference shape for a view.
    std::function<Reference(const PlotSampler::Viewport&)> reference;
    // Gives the points of the curve that a view can show apart, which all
    // need lines close by.
    std::function<QVector<QPointF>(const PlotSampler::Viewport&)> resolvable;
};

const QVector<OscillatingCurve>& oscillatingCurves()
{
    // The turns of these curves get closer without end as t gets to 0, so
    // only those that a view can show apart need to show.
    const auto spiralFrom = [](const PlotSampler::Viewport& view) {
        // Turns at least four pixels apart.
        const double scale = view.width / (view.xMax - view.xMin);
        return std::sqrt(4 / (2 * pi * scale));
    };
    const auto sineFrom = [](double scale) {
        // Periods at least four pixels across.
        return std::sqrt(4 / (2 * pi * scale));
    };
    static const QVector<OscillatingCurve> curves{
        {"sin(1/t); cos(1/t)", [](double t) { return QPointF(std::sin(1 / t), std::cos(1 / t)); }, unitCircle,
         circlePoints},
        {"cos(1/t); sin(1/t)", [](double t) { return QPointF(std::cos(1 / t), std::sin(1 / t)); }, unitCircle,
         circlePoints},
        {"cos(1/t^2); sin(1/t^2)", [](double t) { return QPointF(std::cos(1 / (t * t)), std::sin(1 / (t * t))); },
         unitCircle, circlePoints},
        {"t; sin(1/t)", [](double t) { return QPointF(t, std::sin(1 / t)); },
         [](const PlotSampler::Viewport& view) { return reciprocalSine(view, false); },
         [=](const PlotSampler::Viewport& view) {
             const double from = sineFrom(view.width / (view.xMax - view.xMin));
             return densePoints(view, [](double t) { return QPointF(t, std::sin(1 / t)); }, from, 1);
         }},
        {"sin(1/t); t", [](double t) { return QPointF(std::sin(1 / t), t); },
         [](const PlotSampler::Viewport& view) { return reciprocalSine(view, true); },
         [=](const PlotSampler::Viewport& view) {
             const double from = sineFrom(view.height / (view.yMax - view.yMin));
             return densePoints(view, [](double t) { return QPointF(std::sin(1 / t), t); }, from, 1);
         }},
        {"t*cos(1/t); t*sin(1/t)", [](double t) { return QPointF(t * std::cos(1 / t), t * std::sin(1 / t)); },
         reciprocalSpiral,
         [=](const PlotSampler::Viewport& view) {
             return densePoints(view, [](double t) { return QPointF(t * std::cos(1 / t), t * std::sin(1 / t)); },
                                spiralFrom(view), 1);
         }},
    };
    return curves;
}

const Domain oscillatingDomain{0, 1, false, true};

// Checks what a pass draws of an oscillating curve: every drawn line lies
// within the tolerance of the curve on screen, all along, the parts of the
// curve that the view can show apart have lines, and intervals left out
// made the pass report its limit. Returns the first problem.
QString checkOscillating(const OscillatingCurve& curve, const PlotSampler::Viewport& view, const Result& result,
                         double minCoverage = 0.99)
{
    QString problem;
    const QVector<DrawnLine> lines = drawnLines(result, &problem);
    if (!problem.isEmpty())
        return problem;
    const Drawn geometry = drawn(result.curve);
    const Deviation worst = deviation(view, lines, curve.point, curve.reference(view));
    if (worst.pixels > ParametricPlotSampler::tolerance + 1e-9) {
        return QStringLiteral("a line lies %1 px from the curve at (%2, %3)")
            .arg(worst.pixels).arg(worst.where.x(), 0, 'g', 17).arg(worst.where.y(), 0, 'g', 17);
    }
    const double covered = coverage(view, geometry, curve.resolvable(view));
    if (covered < minCoverage)
        return QStringLiteral("lines cover only %1 of the curve").arg(covered);
    if (!limitsReported(view, result))
        return QStringLiteral("parts are left out without a sampling limit");
    return {};
}

// A function that keeps its values by t, as the plots do, and counts the
// values it had to evaluate.
class CachedCurve {
public:
    explicit CachedCurve(std::function<QPointF(double)> point)
        : m_point(std::move(point))
    { }

    QPointF operator()(double t)
    {
        const auto found = m_values.constFind(t);
        if (found != m_values.constEnd())
            return *found;
        ++m_evaluated;
        return *m_values.insert(t, m_point(t));
    }
    qsizetype takeEvaluated() { return std::exchange(m_evaluated, 0); }

private:
    std::function<QPointF(double)> m_point;
    QHash<double, QPointF> m_values;
    qsizetype m_evaluated = 0;
};

// Evaluates a curve as the plots do.
class CurveEvaluation {
public:
    explicit CurveEvaluation(const QString& text, char angle = 'r')
        : m_scope(angle)
        , m_evaluator(plotFunctions())
        , m_curve(plotFunctions())
    {
        m_evaluator.initializeBuiltInVariables();
        m_equation = PlotEquation::parse(text, m_evaluator);
        m_curve.setUp(m_equation.parametric, m_evaluator, angle);
    }

    const PlotParametric& parametric() const { return m_equation.parametric; }
    Evaluator& evaluator() { return m_evaluator; }
    std::optional<PlotParametricCurve::Sample> operator()(double t)
    {
        const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
        return m_curve.evaluate(t, QDeadlineTimer(QDeadlineTimer::Forever));
    }
    QPointF point(double t)
    {
        const auto value = (*this)(t);
        return value ? QPointF(value->x, value->y) : QPointF(undefined, undefined);
    }

private:
    EvaluationScope m_scope;
    Evaluator m_evaluator;
    PlotEquation m_equation;
    PlotParametricCurve m_curve;
};

} // namespace

Q_DECLARE_METATYPE(PlotRange)
Q_DECLARE_METATYPE(QSize)
Q_DECLARE_METATYPE(PlotParametric::Error)
Q_DECLARE_METATYPE(PlotParametric::DomainError)

class TestParametricPlot : public QObject {
    Q_OBJECT

private slots:
    void parse_curves_data();
    void parse_curves();
    void parse_rejects_malformed_curves_data();
    void parse_rejects_malformed_curves();
    void parse_leaves_other_expressions_data();
    void parse_leaves_other_expressions();
    void default_domain_follows_the_angle_unit_data();
    void default_domain_follows_the_angle_unit();
    void domain_bounds_are_calculated_data();
    void domain_bounds_are_calculated();
    void domain_bounds_are_checked_data();
    void domain_bounds_are_checked();
    void parameter_is_local_to_the_curve();
    void conditional_domains_data();
    void conditional_domains();
    void conditional_angle_units_data();
    void conditional_angle_units();
    void conditional_endpoints_and_gaps();
    void conditional_inferred_domains_and_diagnostics();
    void conditional_oscillation_and_cancellation();
    void conditional_global_names_and_functions();
    void conditional_random_intervals();
    void coordinates_report_errors();
    void basic_curves_data() { addCurveRows(basicCurves()); }
    void basic_curves();
    void complex_curves_data() { addCurveRows(complexCurves()); }
    void complex_curves();
    void discontinuous_curves_data() { addCurveRows(discontinuousCurves()); }
    void discontinuous_curves();
    void high_frequency_curves_data();
    void high_frequency_curves();
    void oscillating_curves_data();
    void oscillating_curves();
    void oscillating_curve_as_the_plots_evaluate_it();
    void long_lines_and_crossings_stay_data();
    void long_lines_and_crossings_stay();
    void views_keep_the_curve();
    void limits_leave_out_what_they_cannot_follow_data();
    void limits_leave_out_what_they_cannot_follow();
    void stopped_passes_draw_only_what_they_followed();
    void degenerate_curves();
    void endpoints_follow_the_interval_data();
    void endpoints_follow_the_interval();
    void endpoint_points_elsewhere_on_the_curve_stay();
    void grid_is_the_same_for_every_view();
    void sampling_stops_with_the_function();
    void logarithmic_axes_leave_gaps();
    void curves_evaluate_like_the_plots_data();
    void curves_evaluate_like_the_plots();
    void full_turn_closes_the_circle_in_every_angle_unit_data();
    void full_turn_closes_the_circle_in_every_angle_unit();
};

void TestParametricPlot::parse_curves_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("x");
    QTest::addColumn<QString>("y");
    QTest::addColumn<bool>("explicitDomain");
    QTest::addColumn<QString>("lower");
    QTest::addColumn<QString>("upper");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    const auto add = [](const char* name, const QString& text, const QString& x, const QString& y,
                        const QString& lower = {}, const QString& upper = {}, bool lowerIncluded = true,
                        bool upperIncluded = true) {
        QTest::newRow(name) << text << x << y << !lower.isEmpty() << lower << upper << lowerIncluded << upperIncluded;
    };
    add("circle", QStringLiteral("(cos(t); sin(t))"), QStringLiteral("cos(t)"), QStringLiteral("sin(t)"));
    add("spaces", QStringLiteral("  ( cos(t) ;  sin(t) )  "), QStringLiteral("cos(t)"), QStringLiteral("sin(t)"));
    add("ellipse", QStringLiteral("(3*cos(t); 2*sin(t))"), QStringLiteral("3*cos(t)"), QStringLiteral("2*sin(t)"));
    add("ascii domain", QStringLiteral("(cos(t); sin(t)); 0 <= t <= 2*pi"), QStringLiteral("cos(t)"),
        QStringLiteral("sin(t)"), QStringLiteral("0"), QStringLiteral("2*pi"));
    add("unicode domain", QStringLiteral("(cos(t); sin(t)); 0 ≤ t ≤ 2π"), QStringLiteral("cos(t)"),
        QStringLiteral("sin(t)"), QStringLiteral("0"), QStringLiteral("2π"));
    add("spiral", QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi"), QStringLiteral("t*cos(t)"),
        QStringLiteral("t*sin(t)"), QStringLiteral("0"), QStringLiteral("6*pi"));
    add("parabola", QStringLiteral("(t; t^2); -5 <= t <= 5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"));
    add("open", QStringLiteral("(t; t^2); -5 < t < 5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), false, false);
    add("half open above", QStringLiteral("(t; t^2); -5 <= t < 5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), true, false);
    add("half open below", QStringLiteral("(t; t^2); -5 < t <= 5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), false, true);
    add("reversed", QStringLiteral("(t; t^2); 5 >= t >= -5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"));
    add("reversed open", QStringLiteral("(t; t^2); 5 > t > -5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), false, false);
    add("reversed open above", QStringLiteral("(t; t^2); 5 > t >= -5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), true, false);
    add("reversed open below", QStringLiteral("(t; t^2); 5 >= t > -5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"), false, true);
    add("unicode reversed", QStringLiteral("(t; t^2); 5 ≥ t ≥ -5"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("-5"), QStringLiteral("5"));
    add("scientific", QStringLiteral("(t; t^2); 0 <= t <= 1e-12"), QStringLiteral("t"), QStringLiteral("t^2"),
        QStringLiteral("0"), QStringLiteral("1e-12"));
    add("nested max", QStringLiteral("(max(t; 0); sin(t)); -pi <= t <= pi"), QStringLiteral("max(t; 0)"),
        QStringLiteral("sin(t)"), QStringLiteral("-pi"), QStringLiteral("pi"));
    add("nested min and max", QStringLiteral("(min(t; 1); max(t; -1))"), QStringLiteral("min(t; 1)"),
        QStringLiteral("max(t; -1)"));
    add("nested atan2", QStringLiteral("(atan2(sin(t); cos(t)); t)"), QStringLiteral("atan2(sin(t); cos(t))"),
        QStringLiteral("t"));
    add("constant", QStringLiteral("(2; 3)"), QStringLiteral("2"), QStringLiteral("3"));
    add("comment", QStringLiteral("(t; 1) ? horizontal"), QStringLiteral("t"), QStringLiteral("1"));
    add("decimal comma", QStringLiteral("(1,5*t; t)"), QStringLiteral("1,5*t"), QStringLiteral("t"));
}

void TestParametricPlot::parse_curves()
{
    QFETCH(QString, text);
    QFETCH(QString, x);
    QFETCH(QString, y);
    QFETCH(bool, explicitDomain);
    QFETCH(QString, lower);
    QFETCH(QString, upper);
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    Evaluator evaluator(plotFunctions());
    const PlotEquation equation = PlotEquation::parse(text, evaluator);
    QCOMPARE(equation.kind, PlotEquation::Kind::Parametric);
    const PlotParametric& curve = equation.parametric;
    QCOMPARE(curve.error, CurveError::None);
    QCOMPARE(curve.x, x);
    QCOMPARE(curve.y, y);
    QCOMPARE(curve.explicitDomain, explicitDomain);
    if (explicitDomain) {
        QCOMPARE(curve.lower, lower);
        QCOMPARE(curve.upper, upper);
        QCOMPARE(curve.lowerIncluded, lowerIncluded);
        QCOMPARE(curve.upperIncluded, upperIncluded);
    }
}

void TestParametricPlot::parse_rejects_malformed_curves_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotParametric::Error>("error");
    QTest::newRow("one coordinate before a domain") << QStringLiteral("(t); 0 <= t <= 1") << CurveError::CoordinateCount;
    QTest::newRow("three coordinates") << QStringLiteral("(t; t; t)") << CurveError::CoordinateCount;
    QTest::newRow("missing y") << QStringLiteral("(t;)") << CurveError::MissingCoordinate;
    QTest::newRow("missing x") << QStringLiteral("(;t)") << CurveError::MissingCoordinate;
    QTest::newRow("blank y") << QStringLiteral("(t;  )") << CurveError::MissingCoordinate;
    QTest::newRow("unclosed") << QStringLiteral("(cos(t); sin(t)") << CurveError::UnclosedPair;
    QTest::newRow("relation in a coordinate") << QStringLiteral("(t; t < 1)") << CurveError::RelationInPair;
    QTest::newRow("unicode relation in a coordinate") << QStringLiteral("(t; t ≥ 1); 0 <= t <= 1")
                                                      << CurveError::RelationInPair;
    QTest::newRow("equation in a coordinate") << QStringLiteral("(t = 1; t)") << CurveError::RelationInPair;
    QTest::newRow("calculation") << QStringLiteral("(t; t) + 1") << CurveError::TrailingText;
    QTest::newRow("missing domain") << QStringLiteral("(t; t);") << CurveError::MissingDomain;
    QTest::newRow("no relation") << QStringLiteral("(t; t); 5") << CurveError::DomainFormat;
    QTest::newRow("missing comparison operand") << QStringLiteral("(t; t); t >") << CurveError::DomainFormat;
    QTest::newRow("missing Boolean operand") << QStringLiteral("(t; t); t > 0 or") << CurveError::DomainFormat;
    QTest::newRow("condition inside a calculation") << QStringLiteral("(t; t); sin(t < 2) > 0")
                                                    << CurveError::DomainFormat;
    QTest::newRow("coordinate uses x") << QStringLiteral("(x; t)") << CurveError::UsesCoordinateName;
    QTest::newRow("coordinate uses y") << QStringLiteral("(t; 2*y)") << CurveError::UsesCoordinateName;
    QTest::newRow("bound uses x") << QStringLiteral("(t; t); 0 <= t <= x") << CurveError::UsesCoordinateName;
}

void TestParametricPlot::parse_rejects_malformed_curves()
{
    QFETCH(QString, text);
    QFETCH(PlotParametric::Error, error);
    Evaluator evaluator(plotFunctions());
    const PlotEquation equation = PlotEquation::parse(text, evaluator);
    QCOMPARE(equation.kind, PlotEquation::Kind::Parametric);
    QCOMPARE(equation.parametric.error, error);
}

void TestParametricPlot::parse_leaves_other_expressions_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("kind");
    const int function = int(PlotEquation::Kind::Function);
    const int implicit = int(PlotEquation::Kind::Implicit);
    QTest::newRow("group alone") << QStringLiteral("(t)") << function;
    QTest::newRow("groups") << QStringLiteral("(x + 1)*(x - 1)") << function;
    QTest::newRow("function with arguments") << QStringLiteral("max(x; 1)") << function;
    QTest::newRow("group with a call") << QStringLiteral("(max(x; 1))") << function;
    QTest::newRow("group with arguments inside") << QStringLiteral("(max(x; 1) + min(x; 2))*2") << function;
    QTest::newRow("wrong function arguments") << QStringLiteral("sin(x; 2)") << function;
    QTest::newRow("shifted circle") << QStringLiteral("(x - 1)^2 + y^2 = 1") << implicit;
    QTest::newRow("joined groups") << QStringLiteral("(x > 0) and (y > 0)") << implicit;
    QTest::newRow("group in an inequality") << QStringLiteral("(x + 1) <= y") << implicit;
    QTest::newRow("chain") << QStringLiteral("-1 < x <= 1") << implicit;
    QTest::newRow("explicit function") << QStringLiteral("y = (x + 1)^2") << function;
    QTest::newRow("pair in a calculation") << QStringLiteral("2*(t; t)") << function;
}

void TestParametricPlot::parse_leaves_other_expressions()
{
    QFETCH(QString, text);
    QFETCH(int, kind);
    Evaluator evaluator(plotFunctions());
    QCOMPARE(int(PlotEquation::parse(text, evaluator).kind), kind);
}

void TestParametricPlot::default_domain_follows_the_angle_unit_data()
{
    QTest::addColumn<char>("angle");
    QTest::addColumn<double>("upper");
    QTest::addColumn<QString>("text");
    QTest::newRow("radians") << 'r' << 2 * pi << QStringLiteral("0 ≤ t ≤ 2π");
    QTest::newRow("degrees") << 'd' << 360.0 << QStringLiteral("0 ≤ t ≤ 360");
    QTest::newRow("gradians") << 'g' << 400.0 << QStringLiteral("0 ≤ t ≤ 400");
    QTest::newRow("turns") << 't' << 1.0 << QStringLiteral("0 ≤ t ≤ 1");
    QTest::newRow("revolutions") << 'v' << 1.0 << QStringLiteral("0 ≤ t ≤ 1");
}

void TestParametricPlot::default_domain_follows_the_angle_unit()
{
    QFETCH(char, angle);
    QFETCH(double, upper);
    QFETCH(QString, text);
    const PlotParametric::DomainResult result = domainOf(QStringLiteral("(cos(t); sin(t))"), angle);
    QCOMPARE(result.error, DomainError::None);
    QCOMPARE(result.domain.lower, 0.0);
    QCOMPARE(result.domain.upper, upper);
    QVERIFY(result.domain.lowerIncluded && result.domain.upperIncluded);
    QCOMPARE(PlotParametric::fullTurnText(angle), text);
}

void TestParametricPlot::domain_bounds_are_calculated_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<char>("angle");
    QTest::addColumn<double>("lower");
    QTest::addColumn<double>("upper");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    QTest::newRow("closed") << QStringLiteral("(t; t^2); -5 <= t <= 5") << 'r' << -5.0 << 5.0 << true << true;
    QTest::newRow("open") << QStringLiteral("(t; t^2); -5 < t < 5") << 'r' << -5.0 << 5.0 << false << false;
    QTest::newRow("reversed") << QStringLiteral("(t; t^2); 5 >= t > -5") << 'r' << -5.0 << 5.0 << false << true;
    QTest::newRow("expressions") << QStringLiteral("(t; t^2); -pi <= t <= 2*pi") << 'r' << -pi << 2 * pi << true
                                 << true;
    QTest::newRow("unicode pi") << QStringLiteral("(t; t^2); 0 ≤ t ≤ 2π") << 'r' << 0.0 << 2 * pi << true << true;
    QTest::newRow("single point") << QStringLiteral("(t; t^2); 0 <= t <= 0") << 'r' << 0.0 << 0.0 << true << true;
    QTest::newRow("tiny") << QStringLiteral("(t; t^2); 0 <= t <= 1e-12") << 'r' << 0.0 << 1e-12 << true << true;
    QTest::newRow("functions") << QStringLiteral("(t; t); sqrt(4) <= t <= exp(1)") << 'r' << 2.0 << std::exp(1.0)
                               << true << true;
    // Explicit bounds keep their values in every angle unit, and functions
    // of angles follow it.
    QTest::newRow("degrees keep numbers") << QStringLiteral("(t; t); 0 <= t <= 2*pi") << 'd' << 0.0 << 2 * pi << true
                                          << true;
    QTest::newRow("degrees for angles") << QStringLiteral("(t; t); 0 <= t <= arcsin(1)") << 'd' << 0.0 << 90.0
                                        << true << true;
}

void TestParametricPlot::domain_bounds_are_calculated()
{
    QFETCH(QString, text);
    QFETCH(char, angle);
    QFETCH(double, lower);
    QFETCH(double, upper);
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    const PlotParametric::DomainResult result = domainOf(text, angle);
    QCOMPARE(result.error, DomainError::None);
    QCOMPARE(result.domain.lower, lower);
    QVERIFY2(qAbs(result.domain.upper - upper) <= 1e-15 * qMax(1.0, qAbs(upper)),
             qPrintable(QString::number(result.domain.upper, 'g', 17)));
    QCOMPARE(result.domain.lowerIncluded, lowerIncluded);
    QCOMPARE(result.domain.upperIncluded, upperIncluded);
}

void TestParametricPlot::domain_bounds_are_checked_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotParametric::DomainError>("error");
    QTest::newRow("reversed") << QStringLiteral("(t; t); 5 <= t <= 0") << DomainError::Reversed;
    QTest::newRow("empty open") << QStringLiteral("(t; t); 0 < t < 0") << DomainError::Empty;
    QTest::newRow("empty half open") << QStringLiteral("(t; t); 1 <= t < 1") << DomainError::Empty;
    QTest::newRow("infinity name") << QStringLiteral("(t; t); 0 <= t <= inf") << DomainError::Calculation;
    QTest::newRow("infinity sign") << QStringLiteral("(t; t); 0 <= t <= ∞") << DomainError::Calculation;
    QTest::newRow("past the doubles") << QStringLiteral("(t; t); 0 <= t <= 1e400") << DomainError::NotFinite;
    QTest::newRow("complex") << QStringLiteral("(t; t); 0 <= t <= sqrt(-1)") << DomainError::Calculation;
    QTest::newRow("unit") << QStringLiteral("(t; t); 0 <= t <= 1 [meter]") << DomainError::NotFinite;
    QTest::newRow("unknown name") << QStringLiteral("(t; t); 0 <= t <= nothere") << DomainError::Calculation;
}

void TestParametricPlot::domain_bounds_are_checked()
{
    QFETCH(QString, text);
    QFETCH(PlotParametric::DomainError, error);
    QCOMPARE(domainOf(text).error, error);
}

void TestParametricPlot::parameter_is_local_to_the_curve()
{
    EvaluationScope scope;
    Evaluator source(plotFunctions());
    source.initializeBuiltInVariables();
    source.setVariable(QStringLiteral("t"), Quantity(5));
    source.setVariable(QStringLiteral("a"), Quantity(3));
    const PlotEquation equation = PlotEquation::parse(QStringLiteral("(a*t; 2t)"), source);
    QCOMPARE(equation.parametric.error, CurveError::None);
    PlotParametricCurve curve(plotFunctions());
    curve.setUp(equation.parametric, source, 'r');
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    const auto sample = curve.evaluate(1.5, QDeadlineTimer(QDeadlineTimer::Forever));
    QVERIFY(sample);
    QVERIFY2(sample->error.isEmpty(), qPrintable(sample->error));
    // t is the parameter, never the variable of the same name nor tonnes,
    // and other variables keep their values.
    QCOMPARE(sample->x, 4.5);
    QCOMPARE(sample->y, 3.0);
    QCOMPARE(source.getVariable(QStringLiteral("t")).value(), Quantity(5));
    // Another value of t gives other points from the same expressions.
    const auto other = curve.evaluate(-2, QDeadlineTimer(QDeadlineTimer::Forever));
    QVERIFY(other);
    QCOMPARE(other->x, -6.0);
    QCOMPARE(other->y, -4.0);
    QCOMPARE(source.getVariable(QStringLiteral("t")).value(), Quantity(5));
}

void TestParametricPlot::coordinates_report_errors()
{
    {
        CurveEvaluation curve(QStringLiteral("(sqrt(t); ln(t))"));
        const auto inside = curve(4);
        QVERIFY(inside);
        QCOMPARE(inside->x, 2.0);
        QVERIFY(!inside->invalidExpression);
        // Values without a real value leave gaps, but the expression stays
        // valid.
        const auto outside = curve(-1);
        QVERIFY(outside);
        QVERIFY(std::isnan(outside->x));
        QVERIFY(std::isnan(outside->y));
        QVERIFY(!outside->invalidExpression);
    }
    {
        CurveEvaluation curve(QStringLiteral("(nothere(t); t)"));
        const auto sample = curve(1);
        QVERIFY(sample);
        QVERIFY(sample->invalidExpression);
        QVERIFY(!sample->error.isEmpty());
    }
    {
        CurveEvaluation curve(QStringLiteral("(t [meter]; t)"));
        const auto sample = curve(1);
        QVERIFY(sample);
        QVERIFY(sample->invalidExpression);
        QVERIFY(std::isnan(sample->x));
    }
    {
        CurveEvaluation curve(QStringLiteral("(exp(-1000*t); 1)"));
        const auto sample = curve(1);
        QVERIFY(sample);
        QCOMPARE(sample->x, 0.0);
        QVERIFY(sample->xBelowDoubleRange);
        QVERIFY(!sample->yBelowDoubleRange);
    }
}

void TestParametricPlot::basic_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    const Curve& entry = basicCurves().at(curve);
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    const QString problem = verify(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QVERIFY(!result.limited);
    QVERIFY(!result.precisionLimited);
}

void TestParametricPlot::complex_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    const Curve& entry = complexCurves().at(curve);
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    const QString problem = verify(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QVERIFY(!result.limited);
    QVERIFY(!result.precisionLimited);
}

void TestParametricPlot::discontinuous_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    const Curve& entry = discontinuousCurves().at(curve);
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    const QString problem = verify(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QVERIFY(!result.limited);
    QVERIFY(!result.precisionLimited);
    // No line crosses a jump or a pole where it shows.
    const Screen screen{view};
    for (qsizetype i = 0; i + 1 < result.samples.size(); ++i) {
        const auto& left = result.samples.at(i);
        const auto& right = result.samples.at(i + 1);
        if (!nearBreak(entry, left.t, right.t) || left.breakAfter || !defined(left.point) || !defined(right.point))
            continue;
        const QPointF a = screen(left.point);
        const QPointF b = screen(right.point);
        const double visibleLength = std::hypot(b.x() - a.x(), b.y() - a.y());
        const bool shows = screen.visible(a, 4) || screen.visible(b, 4)
            || (qMin(a.y(), b.y()) < 0 && qMax(a.y(), b.y()) > view.height && a.x() > 0 && a.x() < view.width)
            || (qMin(a.x(), b.x()) < 0 && qMax(a.x(), b.x()) > view.width && a.y() > 0 && a.y() < view.height);
        QVERIFY2(!shows || visibleLength < 1,
                 qPrintable(QStringLiteral("a line joins t = %1 and %2").arg(left.t, 0, 'g', 17).arg(right.t, 0, 'g', 17)));
    }
}

namespace {

struct FastCurve {
    Curve curve;
    // The curve goes around the unit circle.
    bool circle = false;
};

const QVector<FastCurve>& fastCurves()
{
    const auto lissajous = [](double a, double b) {
        return [a, b](double t) { return QPointF(std::cos(a * t), std::sin(b * t)); };
    };
    static const QVector<FastCurve> curves{
        {{"lissajous 100:101", lissajous(100, 101), {0, 2 * pi}}},
        {{"fast sine", [](double t) { return QPointF(t, std::sin(1000 * t)); }, {0, 1}}},
        {{"fast circle", lissajous(1000, 1000), {0, 2 * pi}}, true},
        {{"circle 1024", lissajous(1024, 1024), {0, 2 * pi}}, true},
        {{"lissajous 1024:1025", lissajous(1024, 1025), {0, 2 * pi}}},
        {{"circle 4096", lissajous(4096, 4096), {0, 2 * pi}}, true},
        {{"lissajous 4096:4097", lissajous(4096, 4097), {0, 2 * pi}}},
        {{"circle 8192", lissajous(8192, 8192), {0, 2 * pi}}, true},
    };
    return curves;
}

}

void TestParametricPlot::high_frequency_curves_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<PlotRange>("range");
    QTest::newRow("lissajous 100:101") << 0 << PlotRange{-2, 2, -2, 2};
    QTest::newRow("fast sine") << 1 << PlotRange{-0.5, 1.5, -2, 2};
    QTest::newRow("fast circle") << 2 << PlotRange{-2, 2, -2, 2};
    QTest::newRow("fast circle in the default view") << 2 << PlotRange{};
    for (int curve = 3; curve < fastCurves().size(); ++curve) {
        QTest::addRow("%s", fastCurves().at(curve).curve.name) << curve << PlotRange{-2, 2, -2, 2};
        QTest::addRow("%s in the default view", fastCurves().at(curve).curve.name) << curve << PlotRange{};
    }
}

void TestParametricPlot::high_frequency_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    const FastCurve& fast = fastCurves().at(curve);
    const Curve& entry = fast.curve;
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    QVERIFY(result.evaluations <= ParametricPlotSampler::defaultMaxSamples);
    // Repeated turns keep their shape: no point, no short line and no long
    // line across the curve stands for them. A pass that runs out of
    // samples leaves out turns, but draws no line it did not follow.
    const QString problem = verify(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QVERIFY(limitsReported(view, result));
    const Drawn geometry = drawn(result.curve);
    if (fast.circle) {
        const Deviation worst = deviation(view, drawnLines(result, nullptr), entry.point, unitCircle(view));
        QVERIFY2(worst.pixels <= ParametricPlotSampler::tolerance, qPrintable(QString::number(worst.pixels)));
        QVERIFY(coverage(view, geometry, circlePoints(view)) >= 0.99);
    }
    // Lines, not dots, stand for the turns, and they show the curve where
    // the turns that were left out pass again.
    QVERIFY2(geometry.dots.size() < geometry.lines.size() / 20,
             qPrintable(QStringLiteral("%1 dots, %2 lines").arg(geometry.dots.size()).arg(geometry.lines.size())));
    const QVector<QPointF> exact = densePoints(view, entry.point, entry.domain.first(), entry.domain.last());
    const double covered = coverage(view, geometry, exact);
    QVERIFY2(covered >= (result.limited ? 0.9 : 0.99), qPrintable(QString::number(covered)));
    QRectF bounds;
    for (const QPointF& point : result.curve) {
        if (defined(point))
            bounds = bounds.united(QRectF(point, QSizeF(1e-9, 1e-9)));
    }
    QRectF expected;
    for (int k = 0; k <= 200000; ++k) {
        const double t = entry.domain.lower + (entry.domain.upper - entry.domain.lower) * k / 200000;
        expected = expected.united(QRectF(entry.point(t), QSizeF(1e-9, 1e-9)));
    }
    QVERIFY2(qAbs(bounds.left() - expected.left()) < 0.02 && qAbs(bounds.right() - expected.right()) < 0.02
                 && qAbs(bounds.top() - expected.top()) < 0.02 && qAbs(bounds.bottom() - expected.bottom()) < 0.02,
             qPrintable(QStringLiteral("bounds %1 %2 %3 %4").arg(bounds.left()).arg(bounds.right())
                            .arg(bounds.top()).arg(bounds.bottom())));
}

void TestParametricPlot::oscillating_curves_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<PlotRange>("range");
    QTest::addColumn<QSize>("size");
    const QList<std::tuple<const char*, PlotRange, QSize>> views{
        {"default view", {}, {640, 640}},
        {"slightly closer", {-9.5, 9.5, -9.5, 9.5}, {640, 640}},
        {"close", {-1.5, 1.5, -1.5, 1.5}, {640, 640}},
        {"clipped", {0.4, 1.4, -0.5, 0.5}, {640, 640}},
        {"unequal axes", {-3, 3, -1.25, 1.25}, {640, 480}},
    };
    for (int curve = 0; curve < oscillatingCurves().size(); ++curve) {
        for (const auto& [name, range, size] : views) {
            // The spiral is checked on axes with the same scale.
            if (QByteArray(oscillatingCurves().at(curve).name).startsWith("t*cos") && QByteArray(name) == "unequal axes")
                continue;
            QTest::addRow("%s, %s", oscillatingCurves().at(curve).name, name) << curve << range << size;
        }
    }
}

void TestParametricPlot::oscillating_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    QFETCH(QSize, size);
    const OscillatingCurve& entry = oscillatingCurves().at(curve);
    const PlotSampler::Viewport view = viewport(range, size.width(), size.height());
    QElapsedTimer timer;
    timer.start();
    const Result result = sample(view, oscillatingDomain, entry.point);
    QVERIFY(result.evaluations <= ParametricPlotSampler::defaultMaxSamples);
    QVERIFY(timer.elapsed() < 5000);
    const QString problem = checkOscillating(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    // Each of these but the spiral turns or swings without end near t = 0.
    // Where that shows, the pass cannot follow all of it.
    const bool endless = curve < 3 || (curve == 3 && range.xMin < 0 && range.xMax > 0)
        || (curve == 4 && range.yMin < 0 && range.yMax > 0);
    if (endless)
        QVERIFY(result.limited || result.precisionLimited);
    // Away from 0, t = 1/(2π + 1) to 1 already goes all around the unit
    // circle, and nothing of it is left out.
    if (curve == 0 && range.xMin < -1.5 && range.yMin < -1.5) {
        for (const auto& sample : result.samples) {
            if (sample.t >= 1 / (2 * pi + 1) && sample.t < 1)
                QVERIFY2(!sample.breakAfter, qPrintable(QString::number(sample.t, 'g', 17)));
        }
    }
}

void TestParametricPlot::oscillating_curve_as_the_plots_evaluate_it()
{
    // The view where the plots showed a ring and lines across the circle,
    // and a view a little closer, where they did not.
    CurveEvaluation evaluation(QStringLiteral("(sin(1/t); cos(1/t)); 0 < t <= 1"));
    QCOMPARE(evaluation.parametric().error, CurveError::None);
    const PlotParametric::DomainResult domain = evaluation.parametric().domain(evaluation.evaluator(), 'r');
    QCOMPARE(domain.error, DomainError::None);
    QVERIFY(!domain.domain.lowerIncluded && domain.domain.upperIncluded);
    const OscillatingCurve& entry = oscillatingCurves().at(0);
    for (const PlotRange& range : {PlotRange{}, PlotRange{-9, 9, -9, 9}}) {
        const PlotSampler::Viewport view = viewport(range, 690, 640);
        const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
        const QString problem = checkOscillating(entry, view, result);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QVERIFY(result.limited);
    }
}

void TestParametricPlot::long_lines_and_crossings_stay_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<PlotRange>("range");
    const char* names[] = {"diagonal", "vertical", "figure eight", "lissajous 3:2"};
    for (int curve = 0; curve < 4; ++curve) {
        QTest::addRow("%s, default view", names[curve]) << curve << PlotRange{};
        QTest::addRow("%s, close", names[curve]) << curve << PlotRange{-1.5, 2.5, -2, 2};
        QTest::addRow("%s, unequal axes", names[curve]) << curve << PlotRange{-4, 4, -1.2, 1.2};
    }
}

void TestParametricPlot::long_lines_and_crossings_stay()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    static const QVector<Curve> curves{
        {"diagonal", [](double t) { return QPointF(t, t); }, {-100, 100}},
        {"vertical", [](double t) { return QPointF(2, t); }, {-100, 100}},
        {"figure eight", [](double t) { return QPointF(std::sin(t), std::sin(2 * t)); }, {0, 2 * pi}},
        {"lissajous 3:2", [](double t) { return QPointF(std::sin(3 * t), std::sin(2 * t)); }, {0, 2 * pi}},
    };
    const Curve& entry = curves.at(curve);
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    QVERIFY(!result.limited);
    QVERIFY(!result.precisionLimited);
    const QString problem = verify(entry, view, result);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    // Each shows as one line without a break, through every crossing.
    QCOMPARE(visibleRuns(view, result.curve), 1);
    const Drawn geometry = drawn(result.curve);
    const Screen screen{view};
    QVERIFY(std::none_of(geometry.dots.cbegin(), geometry.dots.cend(),
                         [&](const QPointF& dot) { return screen.visible(screen(dot), 4); }));
    const QVector<QPointF> exact = densePoints(view, entry.point, entry.domain.first(), entry.domain.last());
    QCOMPARE(coverage(view, geometry, exact), 1.0);
    // A straight line whose grid is fine enough on screen needs no samples
    // past the grid and its inner samples.
    if (curve < 2 && range == PlotRange{})
        QCOMPARE(result.evaluations, qsizetype(2 * ParametricPlotSampler::defaultGridIntervals + 1));
}

void TestParametricPlot::views_keep_the_curve()
{
    // One cache of values for all views, as the plots keep it, so later
    // views reuse what earlier ones evaluated.
    const OscillatingCurve& entry = oscillatingCurves().at(0);
    CachedCurve cached(entry.point);
    struct View {
        QString name;
        PlotRange range;
        QSize size;
    };
    QVector<View> views;
    const auto square = [](double cx, double cy, double half) {
        return PlotRange{cx - half, cx + half, cy - half, cy + half};
    };
    // Zooming in and out by small steps.
    for (double half = 16; half > 0.75; half *= 0.93)
        views.append({QStringLiteral("zoom %1").arg(half), square(0, 0, half), {640, 640}});
    for (double half = 0.8; half < 16; half *= 1.17)
        views.append({QStringLiteral("zoom out %1").arg(half), square(0.05, -0.03, half), {640, 640}});
    // Views that cut the circle.
    views.append({QStringLiteral("right side"), square(1, 0, 0.5), {640, 640}});
    views.append({QStringLiteral("upper right"), square(0.6, 0.8, 0.3), {640, 640}});
    views.append({QStringLiteral("bottom"), square(0, -1, 0.1), {640, 640}});
    // Extreme views: the circle as a line, and as a dot.
    views.append({QStringLiteral("near (1, 0)"), square(1, 0, 1e-7), {640, 640}});
    views.append({QStringLiteral("very near (0, 1)"), square(0, 1, 1e-12), {640, 640}});
    views.append({QStringLiteral("far out"), square(0, 0, 1e5), {640, 640}});
    // Panning in small steps.
    for (int k = 0; k <= 12; ++k) {
        const double s = k / 12.0;
        views.append({QStringLiteral("pan %1").arg(k), square(-1.5 + 3 * s, 0.5 * s, 1.2), {640, 640}});
    }
    // Portrait and landscape, with the same scale on both axes or not.
    views.append({QStringLiteral("portrait"), {-2, 2, -5, 5}, {360, 900}});
    views.append({QStringLiteral("landscape"), {-5, 5, -2, 2}, {900, 360}});
    views.append({QStringLiteral("tall units"), {-2, 2, -6, 6}, {640, 640}});
    views.append({QStringLiteral("wide units"), {-6, 6, -1.5, 1.5}, {640, 640}});

    QHash<QString, QVector<QPointF>> drawnBefore;
    for (int cycle = 0; cycle < 2; ++cycle) {
        for (const View& view : views) {
            const PlotSampler::Viewport viewport = ::viewport(view.range, view.size.width(), view.size.height());
            const Result result = sample(viewport, oscillatingDomain, [&](double t) { return cached(t); });
            const qsizetype evaluated = cached.takeEvaluated();
            const QString problem = checkOscillating(entry, viewport, result);
            QVERIFY2(problem.isEmpty(), qPrintable(view.name + QStringLiteral(": ") + problem));
            if (cycle == 0) {
                drawnBefore.insert(view.name, result.curve);
                continue;
            }
            // The same view draws the same, from values kept since, and so
            // does a pass that starts without any.
            QVERIFY2(evaluated == 0, qPrintable(view.name));
            QVERIFY2(result.curve.size() == drawnBefore.value(view.name).size()
                         && std::equal(result.curve.cbegin(), result.curve.cend(), drawnBefore.value(view.name).cbegin(),
                                       [](const QPointF& a, const QPointF& b) {
                                           return (a == b) || (!defined(a) && !defined(b));
                                       }),
                     qPrintable(view.name));
        }
    }
    const PlotSampler::Viewport first = viewport(views.first().range);
    const Result cold = sample(first, oscillatingDomain, entry.point);
    QCOMPARE(cold.curve.size(), drawnBefore.value(views.first().name).size());
}

void TestParametricPlot::limits_leave_out_what_they_cannot_follow_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<int>("maxSamples");
    QTest::addColumn<int>("maxDepth");
    QTest::addColumn<double>("minInterval");
    QTest::addColumn<double>("minCoverage");
    using Limits = ParametricPlotSampler::Limits;
    const int grid = ParametricPlotSampler::defaultGridIntervals;
    const int samples = int(Limits().maxSamples);
    const int depth = Limits().maxDepth;
    const QList<std::tuple<const char*, int, int, double, double>> limits{
        {"grid only", grid + 1, depth, 0.0, 0.0},
        {"grid and middles", 2 * grid + 1, depth, 0.0, 0.0},
        {"4096 samples", 4096, depth, 0.0, 0.99},
        {"16384 samples", 16384, depth, 0.0, 0.99},
        {"no splits", samples, 0, 0.0, 0.0},
        {"1 level", samples, 1, 0.0, 0.0},
        {"3 levels", samples, 3, 0.0, 0.9},
        {"10 levels", samples, 10, 0.0, 0.99},
        {"t to 1e-2", samples, depth, 1e-2, 0.0},
        {"t to 1e-5", samples, depth, 1e-5, 0.99},
    };
    // The first curve of each kind: it goes around the circle, swings up
    // and down, and turns in a spiral.
    for (int curve : {0, 3, 5}) {
        for (const auto& [name, maxSamples, maxDepth, minInterval, minCoverage] : limits) {
            QTest::addRow("%s, %s", oscillatingCurves().at(curve).name, name)
                << curve << maxSamples << maxDepth << minInterval << minCoverage;
        }
    }
}

void TestParametricPlot::limits_leave_out_what_they_cannot_follow()
{
    QFETCH(int, curve);
    QFETCH(int, maxSamples);
    QFETCH(int, maxDepth);
    QFETCH(double, minInterval);
    QFETCH(double, minCoverage);
    const OscillatingCurve& entry = oscillatingCurves().at(curve);
    const PlotSampler::Viewport view = viewport({-1.5, 1.5, -1.5, 1.5});
    ParametricPlotSampler::Limits limits;
    limits.maxSamples = maxSamples;
    limits.maxDepth = maxDepth;
    limits.minInterval = minInterval;
    ParametricPlotSampler sampler;
    sampler.start(view, oscillatingDomain, limits);
    qsizetype steps = 0;
    while (!sampler.atEnd()) {
        QVERIFY(sampler.step([&](double t) { return std::optional<QPointF>(entry.point(t)); }));
        // Each step evaluates once, or decides about an interval at once.
        QVERIFY(++steps <= 4 * qsizetype(maxSamples));
    }
    QVERIFY(sampler.evaluations() <= maxSamples);
    QVector<double> parameters;
    const Result result{sampler.samples(), sampler.curve(&parameters), sampler.startPoint(), sampler.endPoint(),
                        sampler.evaluations(), sampler.limited(), sampler.precisionLimited()};
    QVERIFY(tracedIntervalsMatch(result, parameters));
    // What shows follows the curve, the parts that the limits allowed to
    // follow show, and the sampling limit shows where they did not.
    const QString problem = checkOscillating(entry, view, result, minCoverage);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    // The circle and the swings of the sine go on without end in the view,
    // and the sampling limit shows, for the limit that the pass reached. The
    // spiral can end in fewer samples than the pass may take.
    if (curve != 5)
        QVERIFY(minInterval > 0 ? result.precisionLimited : result.limited);
}

void TestParametricPlot::stopped_passes_draw_only_what_they_followed()
{
    // A pass stopped by its time limit shows what it has so far: lines it
    // followed, and nothing it had yet to follow.
    for (int curve : {0, 5}) {
        const OscillatingCurve& entry = oscillatingCurves().at(curve);
        const PlotSampler::Viewport view = viewport({-1.5, 1.5, -1.5, 1.5});
        for (int calls : {700, 1500, 3000, 12000}) {
            ParametricPlotSampler sampler;
            sampler.start(view, oscillatingDomain);
            int count = 0;
            const auto stopping = [&](double t) -> std::optional<QPointF> {
                if (++count > calls)
                    return std::nullopt;
                return entry.point(t);
            };
            while (!sampler.atEnd() && sampler.step(stopping)) { }
            QCOMPARE(sampler.atEnd(), count <= calls);
            QVector<double> parameters;
            const Result result{sampler.samples(), sampler.curve(&parameters), {}, {}, sampler.evaluations(), false, false};
            QVERIFY(tracedIntervalsMatch(result, parameters));
            QString problem;
            const QVector<DrawnLine> lines = drawnLines(result, &problem);
            QVERIFY2(problem.isEmpty(), qPrintable(problem));
            const Deviation worst = deviation(view, lines, entry.point, entry.reference(view));
            QVERIFY2(worst.pixels <= ParametricPlotSampler::tolerance,
                     qPrintable(QStringLiteral("%1 after %2 values: %3 px").arg(entry.name).arg(calls).arg(worst.pixels)));
        }
    }
}

void TestParametricPlot::degenerate_curves()
{
    const PlotSampler::Viewport view = viewport({});
    // A constant pair is one point, drawn as a dot.
    const Result point = sample(view, {0, 2 * pi}, [](double) { return QPointF(2, 3); });
    QVERIFY(!point.curve.isEmpty());
    for (const QPointF& sample : point.curve)
        QVERIFY(!defined(sample) || sample == QPointF(2, 3));
    // The grid and the middle of each of its intervals, nothing more.
    QCOMPARE(point.evaluations, qsizetype(2 * ParametricPlotSampler::defaultGridIntervals + 1));
    QVERIFY(point.start && point.end);
    QCOMPARE(point.start->point, QPointF(2, 3));
    // A single value of t is a single sample.
    const Result single = sample(view, {0, 0}, [](double t) { return QPointF(t, t * t); });
    QCOMPARE(single.evaluations, qsizetype(1));
    QCOMPARE(single.curve.size(), qsizetype(2));
    QCOMPARE(single.curve.first(), QPointF(0, 0));
    QVERIFY(single.start && single.end);
    // A tiny interval still has its own grid.
    const Result tiny = sample(view, {0, 1e-12}, [](double t) { return QPointF(t, t * t); });
    QVERIFY(tiny.evaluations > 1);
    QCOMPARE(tiny.samples.last().t, 1e-12);
    // A curve without points gives nothing to draw.
    const Result none = sample(view, {0, 1}, [](double) { return QPointF(undefined, undefined); });
    QVERIFY(none.curve.isEmpty());
    QVERIFY(!none.start && !none.end);
}

void TestParametricPlot::endpoints_follow_the_interval_data()
{
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    QTest::newRow("closed") << true << true;
    QTest::newRow("open") << false << false;
    QTest::newRow("open above") << true << false;
    QTest::newRow("open below") << false << true;
}

void TestParametricPlot::endpoints_follow_the_interval()
{
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    const PlotSampler::Viewport view = viewport({});
    const Domain domain{-2, 2, lowerIncluded, upperIncluded};
    QVector<double> evaluated;
    const Result result = sample(view, domain, [&](double t) {
        evaluated.append(t);
        return QPointF(t, t * t);
    });
    // An excluded end is never evaluated as a point of the curve.
    QCOMPARE(evaluated.contains(-2.0), lowerIncluded);
    QCOMPARE(evaluated.contains(2.0), upperIncluded);
    QVERIFY(std::all_of(evaluated.cbegin(), evaluated.cend(), [](double t) { return t >= -2 && t <= 2; }));
    QVERIFY(result.start && result.end);
    QCOMPARE(result.start->included, lowerIncluded);
    QCOMPARE(result.end->included, upperIncluded);
    QVERIFY(qAbs(result.start->point.x() + 2) < 1e-12 && qAbs(result.start->point.y() - 4) < 1e-12);
    QVERIFY(qAbs(result.end->point.x() - 2) < 1e-12 && qAbs(result.end->point.y() - 4) < 1e-12);
    // The curve runs from one end to the other in the order of t.
    QCOMPARE(result.curve.first(), result.start->point);
    QCOMPARE(result.curve.at(result.curve.size() - 2), result.end->point);
    // An end without a point has no marker.
    const Result undefinedEnd = sample(view, {0, 1}, [](double t) {
        return t == 0 ? QPointF(undefined, undefined) : QPointF(t, 1 / t);
    });
    QVERIFY(!undefinedEnd.start);
    QVERIFY(undefinedEnd.end);
}

void TestParametricPlot::endpoint_points_elsewhere_on_the_curve_stay()
{
    // Both ends of an open circle lie at (1, 0), which no other value of t
    // reaches, and the end of an open sine reaches 0 again in the middle.
    const PlotSampler::Viewport view = viewport({-2, 2, -2, 2});
    const Result result = sample(view, {0, 2 * pi, false, false},
                                 [](double t) { return QPointF(std::sin(t), 0.5 * std::sin(2 * t)); });
    QVERIFY(result.start && result.end);
    QVERIFY(!result.start->included && !result.end->included);
    // The curve passes through the origin at t = π, so its points there
    // remain part of one unbroken line.
    QCOMPARE(std::count_if(result.curve.cbegin(), result.curve.cend(), [](const QPointF& p) { return !defined(p); }),
             qsizetype(1));
    const auto nearOrigin = std::any_of(result.samples.cbegin(), result.samples.cend(), [](const auto& sample) {
        return qAbs(sample.t - pi) < 0.01 && std::hypot(sample.point.x(), sample.point.y()) < 0.02;
    });
    QVERIFY(nearOrigin);
}

void TestParametricPlot::grid_is_the_same_for_every_view()
{
    // The grid does not depend on the view, so a pan or zoom reuses its
    // values, and only the extra samples change.
    const auto circle = [](double t) { return QPointF(std::cos(t), std::sin(t)); };
    QVector<double> first;
    QVector<double> second;
    sample(viewport({-10, 10, -10, 10}), {0, 2 * pi}, [&](double t) {
        first.append(t);
        return circle(t);
    });
    sample(viewport({3, 4, 5, 6}, 400, 300), {0, 2 * pi}, [&](double t) {
        second.append(t);
        return circle(t);
    });
    const qsizetype grid = ParametricPlotSampler::defaultGridIntervals + 1;
    QVERIFY(first.size() >= grid && second.size() >= grid);
    QCOMPARE(first.mid(0, grid), second.mid(0, grid));
    // The grid is irregular, but stays in order within the interval.
    for (qsizetype i = 1; i < grid; ++i)
        QVERIFY(first.at(i) > first.at(i - 1));
    QCOMPARE(first.first(), 0.0);
    QCOMPARE(first.at(grid - 1), 2 * pi);
}

void TestParametricPlot::sampling_stops_with_the_function()
{
    ParametricPlotSampler sampler;
    sampler.start(viewport({}), {0, 2 * pi});
    int calls = 0;
    const auto stopping = [&](double t) -> std::optional<QPointF> {
        if (++calls > 100)
            return std::nullopt;
        return QPointF(std::cos(t), std::sin(t));
    };
    while (sampler.step(stopping)) { }
    QVERIFY(!sampler.atEnd());
    QCOMPARE(sampler.evaluations(), qsizetype(100));
    // The part sampled so far is still available, without its end.
    QVERIFY(sampler.startPoint());
    QVERIFY(!sampler.endPoint());
    QCOMPARE(sampler.samples().size(), qsizetype(100));
}

void TestParametricPlot::logarithmic_axes_leave_gaps()
{
    // On logarithmic axes the samplers get transformed coordinates, with NaN
    // where a coordinate is not above zero.
    const PlotSampler::Viewport view = viewport({-2, 2, -2, 2});
    const auto logPoint = [](double t) {
        const QPointF point(std::cos(t), std::sin(t));
        return QPointF(PlotAxis::forward(PlotScale::Log10, point.x()), PlotAxis::forward(PlotScale::Log10, point.y()));
    };
    const Result result = sample(view, {0, 2 * pi}, logPoint);
    // Only the quarter in the first quadrant has points, and it shows as one
    // line. Toward its ends, a coordinate runs off toward -∞ far from the
    // view, where no lines were needed.
    for (const auto& sample : result.samples) {
        const bool inside = sample.t > 0 && sample.t < pi / 2;
        QVERIFY2(defined(sample.point) == inside, qPrintable(QString::number(sample.t, 'g', 17)));
    }
    QCOMPARE(visibleRuns(view, result.curve), 1);
}

void TestParametricPlot::curves_evaluate_like_the_plots_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotRange>("range");
    QTest::newRow("circle") << QStringLiteral("(cos(t); sin(t))") << PlotRange{-2, 2, -2, 2};
    QTest::newRow("spiral") << QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi") << PlotRange{};
    QTest::newRow("nested arguments") << QStringLiteral("(max(t; 0); sin(t)); -pi <= t <= pi")
                                      << PlotRange{-4, 4, -2, 2};
    QTest::newRow("min and max") << QStringLiteral("(min(t; 1); max(t; -1))") << PlotRange{-2, 8, -2, 8};
    QTest::newRow("two arguments") << QStringLiteral("(arctan2(cos(t); sin(t)); t)") << PlotRange{-4, 4, -1, 7};
    QTest::newRow("reciprocal") << QStringLiteral("(t; 1/t); -1 <= t <= 1") << PlotRange{-2, 2, -10, 10};
    QTest::newRow("floor") << QStringLiteral("(floor(t); t); -3 <= t <= 3") << PlotRange{-4, 4, -4, 4};
}

void TestParametricPlot::curves_evaluate_like_the_plots()
{
    QFETCH(QString, text);
    QFETCH(PlotRange, range);
    CurveEvaluation evaluation(text);
    QCOMPARE(evaluation.parametric().error, CurveError::None);
    const PlotParametric::DomainResult domain = evaluation.parametric().domain(evaluation.evaluator(), 'r');
    QCOMPARE(domain.error, DomainError::None);
    const Curve curve{"expression", [&](double t) { return evaluation.point(t); }, domain.domain};
    const PlotSampler::Viewport view = viewport(range);
    QElapsedTimer timer;
    timer.start();
    const Result result = sample(view, domain.domain, curve.point);
    const qint64 elapsed = timer.elapsed();
    QVERIFY(result.evaluations > ParametricPlotSampler::defaultGridIntervals);
    qInfo("%s: %lld samples in %lld ms", qPrintable(text), qlonglong(result.evaluations), qlonglong(elapsed));
    QVERIFY(!result.limited);
    QVERIFY(!result.precisionLimited);
    // Exact doubles and 32 digits agree far within a pixel.
    QVERIFY(!result.curve.isEmpty());
    for (const auto& sample : result.samples) {
        if (!defined(sample.point))
            continue;
        const QPointF again = evaluation.point(sample.t);
        QCOMPARE(again, sample.point);
    }
}

void TestParametricPlot::full_turn_closes_the_circle_in_every_angle_unit_data()
{
    QTest::addColumn<char>("angle");
    QTest::newRow("radians") << 'r';
    QTest::newRow("degrees") << 'd';
    QTest::newRow("gradians") << 'g';
    QTest::newRow("turns") << 't';
}

void TestParametricPlot::full_turn_closes_the_circle_in_every_angle_unit()
{
    QFETCH(char, angle);
    CurveEvaluation evaluation(QStringLiteral("(cos(t); sin(t))"), angle);
    const PlotParametric::DomainResult domain = evaluation.parametric().domain(evaluation.evaluator(), angle);
    QCOMPARE(domain.error, DomainError::None);
    const PlotSampler::Viewport view = viewport({-2, 2, -2, 2});
    const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
    QVERIFY(result.start && result.end);
    QVERIFY(std::hypot(result.start->point.x() - 1, result.start->point.y()) < 1e-12);
    QVERIFY(std::hypot(result.end->point.x() - 1, result.end->point.y()) < 1e-12);
    // Every direction of the unit circle has a sample close by.
    for (int degrees = 0; degrees < 360; degrees += 5) {
        const double angleRadians = degrees * pi / 180;
        const QPointF target(std::cos(angleRadians), std::sin(angleRadians));
        const bool covered = std::any_of(result.samples.cbegin(), result.samples.cend(), [&](const auto& sample) {
            return std::hypot(sample.point.x() - target.x(), sample.point.y() - target.y()) < 0.01;
        });
        QVERIFY2(covered, qPrintable(QString::number(degrees)));
    }
    QCOMPARE(std::count_if(result.curve.cbegin(), result.curve.cend(), [](const QPointF& p) { return !defined(p); }),
             qsizetype(1));
}


namespace {

struct Restricted {
    Domain domain;
    PlotRestriction::Result result;
};

std::optional<Restricted> restrictCurve(const QString& text, Evaluator& evaluator, char angle = 'r')
{
    const PlotEquation equation = PlotEquation::parse(text, evaluator);
    if (equation.kind != PlotEquation::Kind::Parametric || equation.parametric.error != CurveError::None
        || !equation.parametric.restriction) {
        return std::nullopt;
    }
    std::array<HNumber, 2> bounds;
    const auto domain = equation.parametric.domain(evaluator, angle, &bounds);
    if (domain.error != DomainError::None)
        return std::nullopt;
    PlotRestriction restriction(equation.parametric, domain.domain, bounds, evaluator, plotFunctions(), angle);
    while (!restriction.atEnd()) {
        if (!restriction.step(QDeadlineTimer(100)))
            return std::nullopt;
    }
    return Restricted{domain.domain, restriction.takeResult()};
}

bool accepts(const PlotRestriction::Result& result, double t)
{
    return std::any_of(result.pieces.cbegin(), result.pieces.cend(), [&](const auto& piece) {
        return t >= piece.domain.first() && t <= piece.domain.last();
    });
}

QString checkIntervals(const PlotRestriction::Result& result, const QList<QPointF>& exact, double tolerance)
{
    for (const auto& piece : result.pieces) {
        const double lo = piece.domain.first();
        const double hi = piece.domain.last();
        if (std::none_of(exact.cbegin(), exact.cend(), [&](const QPointF& interval) {
                return lo >= interval.x() - tolerance && hi <= interval.y() + tolerance;
            })) {
            return QStringLiteral("Unexpected interval [%1, %2]").arg(lo, 0, 'g', 17).arg(hi, 0, 'g', 17);
        }
    }
    for (const QPointF& interval : exact) {
        const double lo = interval.x();
        const double hi = interval.y();
        if (lo == hi) {
            if (std::none_of(result.pieces.cbegin(), result.pieces.cend(), [&](const auto& piece) {
                    return piece.domain.first() == piece.domain.last()
                        && std::abs(piece.domain.first() - lo) <= tolerance;
                })) {
                return QStringLiteral("Missing point at %1").arg(lo, 0, 'g', 17);
            }
            continue;
        }
        for (int i = 1; i < 50; ++i) {
            const double t = std::fma(hi - lo, double(i) / 50, lo);
            if (!accepts(result, t))
                return QStringLiteral("Missing parameter %1").arg(t, 0, 'g', 17);
        }
        const auto first = std::find_if(result.pieces.cbegin(), result.pieces.cend(), [&](const auto& piece) {
            return std::abs(piece.domain.first() - lo) <= tolerance;
        });
        const auto last = std::find_if(result.pieces.cbegin(), result.pieces.cend(), [&](const auto& piece) {
            return std::abs(piece.domain.last() - hi) <= tolerance;
        });
        if (first == result.pieces.cend() || last == result.pieces.cend())
            return QStringLiteral("Missing boundary of [%1, %2]").arg(lo, 0, 'g', 17).arg(hi, 0, 'g', 17);
    }
    return {};
}

} // namespace

void TestParametricPlot::conditional_domains_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QList<QPointF>>("expected");
    const auto circle = [](const char* name, const char* predicate, QList<QPointF> expected) {
        QTest::newRow(name) << (QStringLiteral("(cos(t); sin(t)); ") + QString::fromUtf8(predicate)) << expected;
    };
    const auto parabola = [](const char* name, const char* predicate, QList<QPointF> expected) {
        QTest::newRow(name) << (QStringLiteral("(t; t^2); ") + QString::fromUtf8(predicate)) << expected;
    };
    circle("strict", "sin(t) > 0.5", {{pi / 6, 5 * pi / 6}});
    circle("inclusive", "sin(t) >= 0.5", {{pi / 6, 5 * pi / 6}});
    circle("compound", "cos(t) > 0 and sin(t) < 0.8", {{0, std::asin(0.8)}, {1.5 * pi, 2 * pi}});
    circle("chain", "-0.5 < cos(t) < 0.5", {{pi / 3, 2 * pi / 3}, {4 * pi / 3, 5 * pi / 3}});
    circle("or", "cos(t) > 0 or sin(t) > 0", {{0, pi}, {1.5 * pi, 2 * pi}});
    circle("not", "not (sin(t) < 0)", {{0, pi}, {2 * pi, 2 * pi}});
    circle("nested", "not (cos(t) > 0 and sin(t) > 0)", {{0, 0}, {pi / 2, 2 * pi}});
    circle("product", "sin(t) * cos(t) > 0", {{0, pi / 2}, {pi, 3 * pi / 2}});
    parabola("outside", "-5 <= t <= 5 and t^2 > 4", {{-5, -2}, {2, 5}});
    parabola("inside", "-5 <= t <= 5 and t^2 <= 4", {{-2, 2}});
    QTest::newRow("spiral") << QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 8*pi and cos(t) > 0")
        << QList<QPointF>{{0, pi / 2}, {1.5 * pi, 2.5 * pi}, {3.5 * pi, 4.5 * pi},
                          {5.5 * pi, 6.5 * pi}, {7.5 * pi, 8 * pi}};
    circle("narrow peak", "sin(t) > 0.999999", {{std::asin(0.999999), pi - std::asin(0.999999)}});
    circle("narrow chain", "0.1 < sin(t) < 0.100001",
           {{std::asin(0.1), std::asin(0.100001)}, {pi - std::asin(0.100001), pi - std::asin(0.1)}});
    parabola("narrow interior", "0 <= t <= 1 and abs(t - 0.5) < 1e-6", {{0.5 - 1e-6, 0.5 + 1e-6}});
    parabola("narrow exclusion", "0 <= t <= 1 and abs(t - 0.5333) >= 1e-6", {{0, 0.533299}, {0.533301, 1}});
    circle("equality", "sin(t) = 0", {{0, 0}, {pi, pi}, {2 * pi, 2 * pi}});
    circle("tangential extremum", "sin(t) = 1", {{pi / 2, pi / 2}});
    circle("two functions equal", "sin(t) = cos(t)", {{pi / 4, pi / 4}, {5 * pi / 4, 5 * pi / 4}});
    parabola("squared equals constant", "-5 <= t <= 5 and t^2 = 4", {{-2, -2}, {2, 2}});
    parabola("touching inequality", "-5 <= t <= 5 and (t - 1)^2 <= 0", {{1, 1}});
    parabola("one-point hole", "0 <= t <= 2 and (t - 1)^2 > 0", {{0, 1}, {1, 2}});
    parabola("no equality near miss", "0 <= t <= 2 and (t - 1)^2 + 1e-25 = 0", {});
    circle("always true", "1 < 2", {{0, 2 * pi}});
    circle("always false", "1 > 2", {});
    circle("identity", "t - t = 0", {{0, 2 * pi}});
    circle("negated identity", "t - t != 0", {});
    parabola("continuous equality", "0 <= t <= 2 and floor(t) = 0", {{0, 1}});
    parabola("round-even equality", "-2 <= t <= 2 and roundeven(t) = 0", {{-0.5, 0.5}});
    parabola("variable real power", "1 <= t <= 3 and t^t >= 4", {{2, 3}});
    parabola("unicode not equal", "0 <= t <= 2 and t \u2260 1", {{0, 1}, {1, 2}});
    parabola("mixed comparison", "0 <= t = 0.4 < 1", {{0.4, 0.4}});
    parabola("xor", "0 <= t <= 3 and ((t < 2) xor (t > 1))", {{0, 1}, {2, 3}});
    for (int cycles : {20, 100, 200}) {
        QList<QPointF> expected;
        for (int k = 0; k < cycles; ++k)
            expected.append({2 * pi * k / cycles, pi * (2 * k + 1) / cycles});
        QTest::newRow(qPrintable(QStringLiteral("frequency-%1").arg(cycles)))
            << QStringLiteral("(cos(t); sin(t)); sin(%1*t) > 0").arg(cycles) << expected;
    }
    circle("predicate pole", "1/sin(t) > 0", {{0, pi}});
    circle("non-real predicate", "sqrt(sin(t)) > 0.5", {{std::asin(0.25), pi - std::asin(0.25)}});
    circle("logarithm domain", "ln(sin(t)) < -1", {{0, std::asin(std::exp(-1))}, {pi - std::asin(std::exp(-1)), pi}});
    circle("later revolution", "0 <= t <= 4*pi and t > 2*pi", {{2 * pi, 4 * pi}});
    circle("first revolution", "0 <= t <= 4*pi and t < 2*pi", {{0, 2 * pi}});
    parabola("disjoint intervals", "(0 <= t <= 1) or (2 <= t <= 3)", {{0, 1}, {2, 3}});
    parabola("not does not narrow domain", "not (1 <= t <= 2)", {{0, 1}, {2, 2 * pi}});
    parabola("explicit outside not", "0 <= t <= 5 and not (1 <= t <= 2)", {{0, 1}, {2, 5}});
    parabola("separate bounds past default", "t >= 11 and t <= 12", {{11, 12}});
    parabola("explicit interval after an extra bound", "t > 12 and 0 <= t <= 2", {});
    parabola("undefined stays undefined under not", "0 <= t <= 1 and not (sqrt(-t) < 0)", {{0, 0}});
    parabola("true or undefined", "0 <= t <= 1 and (t >= 0 or sqrt(-t-1) = 0)", {{0, 1}});
    parabola("intersect chains", "-5 <= t <= 5 and -2 <= t <= 2", {{-2, 2}});
    parabola("intersect swapped chains", "-2 <= t <= 2 and -5 <= t <= 5", {{-2, 2}});
    parabola("intersect separate bounds", "t >= -5 and t <= 5 and t >= -2 and t <= 2", {{-2, 2}});
    parabola("parenthesized sides", "(-2) <= (t) and ((2) >= t)", {{-2, 2}});
    parabola("disjoint outside default", "(10 <= t <= 12) or (20 <= t <= 22)", {{10, 12}, {20, 22}});
    parabola("overlap joins once", "(0 <= t <= 2) or (1 <= t <= 3)", {{0, 3}});
    parabola("both sides of zero", "(-20 <= t <= -10) or (10 <= t <= 20)", {{-20, -10}, {10, 20}});
    parabola("wide gap", "(0 <= t <= 1) or (1e9 <= t <= 1e9 + 1)", {{0, 1}, {1e9, 1e9 + 1}});
    parabola("negated disjunction", "not (t < -2 or t > 2)", {{-2, 2}});
    parabola("negated conjunction", "not (t >= -2 and t <= 2)", {{2, 2 * pi}});
    parabola("nested with hole", "-10 <= t <= 10 and (t < -2 or t > 2)", {{-10, -2}, {2, 10}});
    parabola("nested with nonlinear bound", "(-10 <= t <= -5 or 5 <= t <= 10) and t^2 < 64",
              {{-8, -5}, {5, 8}});
    parabola("overlapping xor", "(0 <= t <= 5) xor (3 <= t <= 8)", {{0, 3}, {5, 8}});
    parabola("undefined or left", "-2 <= t <= 2 and (t < 0 or sqrt(t) > 0.5)", {{-2, 0}, {0.25, 2}});
    parabola("undefined or right", "(sqrt(t) > 0.5 or t < 0) and -2 <= t <= 2", {{-2, 0}, {0.25, 2}});
    parabola("undefined and", "-2 <= t <= 2 and (sqrt(t) > 0.5 and t >= 0)", {{0.25, 2}});
    parabola("undefined under negation", "-2 <= t <= 2 and not (sqrt(t) > 0.5)", {{0, 0.25}});
    parabola("contradictory chains", "-5 <= t <= -2 and 2 <= t <= 5", {});
    parabola("contradictory strict comparisons", "t > 5 and t < 2", {});
}

void TestParametricPlot::conditional_domains()
{
    QFETCH(QString, text);
    QFETCH(QList<QPointF>, expected);
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto restricted = restrictCurve(text, evaluator);
    QVERIFY2(restricted, qPrintable(text));
    const auto& result = restricted->result;
    const QString problem = checkIntervals(result, expected, 3e-9);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    if (text.contains(QStringLiteral("sin(200*t)")) || text.contains(QStringLiteral("narrow")))
        QVERIFY(!result.limited);
    QVERIFY(result.error.isEmpty());
}

void TestParametricPlot::conditional_angle_units_data()
{
    QTest::addColumn<char>("angle");
    QTest::addColumn<double>("fullTurn");
    QTest::newRow("radians") << 'r' << 2 * pi;
    QTest::newRow("degrees") << 'd' << 360.0;
    QTest::newRow("gradians") << 'g' << 400.0;
    QTest::newRow("turns") << 't' << 1.0;
    QTest::newRow("revolutions") << 'v' << 1.0;
}

void TestParametricPlot::conditional_angle_units()
{
    QFETCH(char, angle);
    QFETCH(double, fullTurn);
    EvaluationScope scope(angle);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto restricted = restrictCurve(QStringLiteral("(cos(t); sin(t)); sin(t) > 0.5"), evaluator, angle);
    QVERIFY(restricted);
    QCOMPARE(restricted->domain.upper, fullTurn);
    const QString problem = checkIntervals(restricted->result, {{fullTurn / 12, 5 * fullTurn / 12}}, fullTurn * 1e-10);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestParametricPlot::conditional_endpoints_and_gaps()
{
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto restricted = restrictCurve(QStringLiteral("(t; t^2); -4 <= t <= 4 and (-3 < t <= -2 or 2 < t <= 3)"),
                                         evaluator);
    QVERIFY(restricted);
    const auto& result = restricted->result;
    QList<QPointF> edges;
    for (const auto& piece : result.pieces) {
        if (piece.domain.first() == piece.domain.last())
            continue;
        QVERIFY(piece.start);
        QVERIFY(piece.end);
        QVERIFY(!piece.start->included);
        QVERIFY(piece.end->included);
        edges.append({PlotSampler::valueOf(Quantity(piece.start->parameter)),
                      PlotSampler::valueOf(Quantity(piece.end->parameter))});
    }
    QCOMPARE(edges, (QList<QPointF>{{-3, -2}, {2, 3}}));
    QVERIFY(!result.contains(HNumber(-3)));
    QVERIFY(result.contains(HNumber(-2)));
    QVERIFY(!result.contains(HNumber(2)));
    QVERIFY(result.contains(HNumber(3)));

    ParametricPlotSampler sampler;
    sampler.startRestricted(viewport({-5, 5, -1, 10}), result.searchHalfWidth, result.domains(), {});
    while (!sampler.atEnd())
        QVERIFY(sampler.step([](double t) { return std::optional(QPointF(t, t * t)); }));
    QVector<double> parameters;
    const auto points = sampler.curve(&parameters);
    QCOMPARE(points.size(), parameters.size());
    for (qsizetype k = 1; k < parameters.size(); ++k) {
        const double a = parameters.at(k - 1);
        const double b = parameters.at(k);
        if (std::isfinite(a) && std::isfinite(b))
            QVERIFY((a > -3 && b <= -2) || (a > 2 && b <= 3));
    }

    const auto exact = restrictCurve(QStringLiteral("(t; t^2); t = 0.1"), evaluator);
    QVERIFY(exact);
    QCOMPARE(exact->result.pieces.size(), 1);
    QVERIFY(exact->result.parameter(0.1) == HNumber("0.1"));
    QVERIFY(exact->result.contains(HNumber("0.1")));
    QVERIFY(!exact->result.contains(PlotParametric::number(0.1)));

    const auto plateau = restrictCurve(QStringLiteral("(t; t^2); -1 <= t <= 2 and floor(t) = 0"), evaluator);
    QVERIFY(plateau);
    QVERIFY(!plateau->result.limited);
    const auto span = std::find_if(plateau->result.pieces.cbegin(), plateau->result.pieces.cend(),
                                   [](const auto& part) { return part.domain.first() < part.domain.last(); });
    QVERIFY(span != plateau->result.pieces.cend());
    QVERIFY(span->start && span->start->included && span->start->parameter == HNumber(0));
    QVERIFY(span->end && !span->end->included && span->end->parameter == HNumber(1));
    QVERIFY(!plateau->result.contains(HNumber(1)));
}

void TestParametricPlot::conditional_oscillation_and_cancellation()
{
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const QString text = QStringLiteral("(t; t^2); -1 <= t <= 1 and sin(1/t) > 0");
    const auto equation = PlotEquation::parse(text, evaluator);
    QVERIFY(equation.parametric.restriction);
    const auto domain = equation.parametric.domain(evaluator, 'r').domain;
    PlotRestriction incomplete(equation.parametric, domain, {HNumber(-1), HNumber(1)}, evaluator, plotFunctions(), 'r');
    QVERIFY(!incomplete.step(QDeadlineTimer(0)));
    QVERIFY(!incomplete.atEnd());
    QVERIFY(incomplete.step(QDeadlineTimer(100)));
    QVERIFY(!incomplete.atEnd());

    const auto restricted = restrictCurve(text, evaluator);
    QVERIFY(restricted);
    const auto& result = restricted->result;
    QVERIFY(result.limited);
    QVERIFY(accepts(result, -0.25));
    QVERIFY(accepts(result, 0.5));
    QVERIFY(!accepts(result, 0));
    for (const auto& piece : result.pieces) {
        const double lo = piece.domain.first();
        const double hi = piece.domain.last();
        QVERIFY(lo * hi > 0);
        for (int i = 1; i < 10; ++i) {
            const double t = lo + (hi - lo) * i / 10;
            QVERIFY2(std::sin(1 / t) >= -1e-9, qPrintable(QString::number(t, 'g', 17)));
        }
    }
}

void TestParametricPlot::conditional_inferred_domains_and_diagnostics()
{
    EvaluationScope scope('r', true);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    using Kind = PlotRestriction::SearchDomain;
    const auto empty = restrictCurve(QStringLiteral("(t; t); 1 <= t and t < 1"), evaluator);
    QVERIFY(empty && empty->result.searchDomain == Kind::Empty);
    QVERIFY(!empty->result.limited && empty->result.pieces.isEmpty() && empty->result.error.isEmpty());
    QCOMPARE(domainOf(QStringLiteral("(t; t); 1 < t <= 1")).error, DomainError::Empty);

    const auto finite = restrictCurve(QStringLiteral("(t; t); (0 <= t <= 1) or (1e9 <= t <= 1e9 + 1)"),
                                      evaluator);
    QVERIFY(finite && finite->result.searchDomain == Kind::Finite);
    QCOMPARE(finite->result.searchIntervals.size(), 2);
    QCOMPARE(finite->result.searchHalfWidth, 1.0);
    QVERIFY(finite->result.contains(HNumber("1000000000.5")));
    QVERIFY(!finite->result.contains(HNumber(10)));

    const auto bound = restrictCurve(QStringLiteral("(t; t); t >= 0.3 and t < 1"), evaluator);
    QVERIFY(bound && bound->result.contains(HNumber("0.3")));
    QVERIFY(!bound->result.contains(HNumber("0.29999999999999999")));
    QVERIFY(!bound->result.contains(HNumber(1)));
    const auto fallback = restrictCurve(QStringLiteral("(t; t); 1 = 1"), evaluator);
    QVERIFY(fallback && fallback->result.searchDomain == Kind::Default);
    QVERIFY(fallback->result.contains(HMath::pi() * HNumber(2)));

    const auto unsupported = restrictCurve(QStringLiteral("(t; t); 1 <= t <= 2 and ((-t)^0.5)^2 < 0"),
                                           evaluator);
    QVERIFY(unsupported && unsupported->result.limited && unsupported->result.pieces.isEmpty());
    QVERIFY(unsupported->result.unresolvedIntervals > 0);
    const auto partial = restrictCurve(QStringLiteral("(t; t); 1 <= t <= 3 and (t < 2 or gamma(t) > 0)"),
                                       evaluator);
    QVERIFY(partial && partial->result.limited && partial->result.contains(HNumber("1.5")));
    QVERIFY(!partial->result.contains(HNumber("2.5")));
    QVERIFY(partial->result.pieces.last().end == std::nullopt);
    const auto invalid = restrictCurve(QStringLiteral("(t; t); @missing > 0"), evaluator);
    QVERIFY(invalid && !invalid->result.error.isEmpty());

    const auto close = restrictCurve(QStringLiteral("(t; t); 0 <= t <= 1 and "
        "(t-0.25)*(t-0.25000000001)*(t-0.25000000002) < 0"), evaluator);
    QVERIFY(close && close->result.limited);
    QVERIFY(!close->result.contains(HNumber("0.250000000005")));
    const auto collapsed = restrictCurve(QStringLiteral("(t; t); t > 10 and t < 10 + 3e-15"), evaluator);
    QVERIFY(collapsed && collapsed->result.limited);
}

void TestParametricPlot::conditional_global_names_and_functions()
{
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.setVariable(QStringLiteral("t"), Quantity(15));
    evaluator.setVariable(QStringLiteral("shift"), Quantity(2));
    evaluator.setExpression(QStringLiteral("plotmask(arg) = (arg - shift)^2"));
    evaluator.eval();
    QVERIFY2(evaluator.hasUserFunction(QStringLiteral("plotmask")), qPrintable(evaluator.error()));
    const auto allowed = restrictCurve(QStringLiteral("(@t; t^2); 0 <= t <= 5 and plotmask(t) < 1"), evaluator);
    QVERIFY(allowed);
    const QString problem = checkIntervals(allowed->result, {{1, 3}}, 1e-9);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QCOMPARE(evaluator.getVariable(QStringLiteral("t")).value(), Quantity(15));

    evaluator.setExpression(QStringLiteral("plotblocked(arg) = sum(1; 2; arg+n)"));
    evaluator.eval();
    QVERIFY2(evaluator.hasUserFunction(QStringLiteral("plotblocked")), qPrintable(evaluator.error()));
    const auto rejected = restrictCurve(QStringLiteral("(t; t); plotblocked(t) > -10"), evaluator);
    QVERIFY(rejected);
    QVERIFY(rejected->result.pieces.isEmpty());
    QVERIFY(rejected->result.error.contains(QStringLiteral("sum")));
}

void TestParametricPlot::conditional_random_intervals()
{
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    std::mt19937 engine(17391);
    std::uniform_int_distribution<int> offset(50000, 1950000);
    std::uniform_int_distribution<int> radius(2, 30000);
    for (int i = 0; i < 48; ++i) {
        const int center = offset(engine);
        const int half = radius(engine);
        const bool inside = i % 2 == 0;
        const QString expression = QStringLiteral("(t; t^2); 0 <= t <= 2 and abs(1000000*t - %1) %2 %3")
            .arg(center).arg(inside ? QLatin1String("<") : QLatin1String(">")).arg(half);
        const auto restricted = restrictCurve(expression, evaluator);
        QVERIFY(restricted);
        const double left = (center - half) / 1000000.0;
        const double right = (center + half) / 1000000.0;
        const QList<QPointF> expected = inside ? QList<QPointF>{{left, right}} : QList<QPointF>{{0, left}, {right, 2}};
        const QString problem = checkIntervals(restricted->result, expected, 1e-9);
        QVERIFY2(problem.isEmpty(), qPrintable(expression + QStringLiteral("   ") + problem));
        QCOMPARE(accepts(restricted->result, center / 1000000.0), inside);
    }
}

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->complexNumbers = false;
    TestParametricPlot test;
    return QTest::qExec(&test, argc, argv);
}

#include "testparametricplot.moc"
