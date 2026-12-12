// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/testgroups.h"
#include "core/evaluator/evaluator.h"
#include "core/session/sessionhistory.h"
#include "core/settings/settings.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotfit.h"
#include "gui/plots/plotparametric.h"
#include "gui/plots/plotpolar.h"
#include "gui/plots/plotsampler.h"
#include "gui/plots/plottrace.h"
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
#include <tuple>
#include <utility>

namespace {

using Domain = PlotParametric::Domain;
using CurveError = PlotParametric::Error;
using DomainError = PlotParametric::DomainError;
using Kind = PlotEquation::Kind;

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
const double pi = std::acos(-1.0);
const QString theta = QStringLiteral("θ");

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

double fullTurn(char angle)
{
    return PlotParametric::fullTurn(angle).upper;
}

// Evaluates a curve as the plots do. Only one evaluation with another angle
// unit may be alive at a time, as each one sets the angle unit of the app.
class CurveEvaluation {
public:
    explicit CurveEvaluation(const QString& text, char angle = 'r', bool complex = false)
        : m_scope(angle, complex)
        , m_angle(angle)
        , m_evaluator(plotFunctions())
        , m_curve(plotFunctions())
    {
        m_evaluator.initializeBuiltInVariables();
        m_equation = PlotEquation::parse(text, m_evaluator);
        m_curve.setUp(m_equation.parametric, m_evaluator, angle);
    }

    const PlotEquation& equation() const { return m_equation; }
    const PlotParametric& curve() const { return m_equation.parametric; }
    PlotParametric::DomainResult domain() { return curve().domain(m_evaluator, m_angle); }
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
    int expressionCount() const { return m_curve.expressionCount(); }

private:
    EvaluationScope m_scope;
    char m_angle;
    Evaluator m_evaluator;
    PlotEquation m_equation;
    PlotParametricCurve m_curve;
};

PlotEquation parsed(const QString& text)
{
    Evaluator evaluator(plotFunctions());
    evaluator.initializeBuiltInVariables();
    return PlotEquation::parse(text, evaluator);
}

PlotSampler::Viewport viewport(const PlotRange& range, double width = 640, double height = 640)
{
    return {range.xMin, range.xMax, range.yMin, range.yMax, width, height,
            PlotAxis::sampleResolution(PlotAxis::linearLimits, range.xMin, range.xMax),
            PlotAxis::sampleResolution(PlotAxis::linearLimits, range.yMin, range.yMax)};
}

struct Screen {
    PlotSampler::Viewport view;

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

bool defined(const QPointF& point)
{
    return !std::isnan(point.x()) && !std::isnan(point.y());
}

bool finite(const QPointF& point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}

double distanceToSegment(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF delta = b - a;
    const double lengthSquared = QPointF::dotProduct(delta, delta);
    const double s = lengthSquared > 0 ? qBound(0.0, QPointF::dotProduct(point - a, delta) / lengthSquared, 1.0) : 0.0;
    const QPointF nearest = a + s * delta;
    return std::hypot(point.x() - nearest.x(), point.y() - nearest.y());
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

using PointFunction = std::function<QPointF(double)>;

// Samples a curve. The pass stops after stopAfter evaluations, as a pass
// that runs out of time does.
Result sample(const PlotSampler::Viewport& view, const Domain& domain, const PointFunction& point,
              const ParametricPlotSampler::Limits& limits = ParametricPlotSampler::Limits(),
              qsizetype stopAfter = std::numeric_limits<qsizetype>::max())
{
    ParametricPlotSampler sampler;
    sampler.start(view, domain, limits);
    qsizetype evaluated = 0;
    while (!sampler.atEnd()) {
        const bool more = sampler.step([&](double t) -> std::optional<QPointF> {
            if (evaluated >= stopAfter)
                return std::nullopt;
            ++evaluated;
            return point(t);
        });
        if (!more)
            break;
    }
    return {sampler.samples(), sampler.curve(), sampler.startPoint(), sampler.endPoint(), sampler.evaluations(),
            sampler.limited(), sampler.precisionLimited()};
}

// A function that keeps its points by t, as the plots do, and counts the
// values that it had to evaluate.
class CachedCurve {
public:
    explicit CachedCurve(PointFunction point)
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
    PointFunction m_point;
    QHash<double, QPointF> m_values;
    qsizetype m_evaluated = 0;
};

// A drawn line, with the values of t of its ends.
struct DrawnLine {
    QLineF line;
    double from;
    double to;
};

QVector<DrawnLine> drawnLines(const Result& result)
{
    QVector<DrawnLine> lines;
    for (qsizetype i = 0; i + 1 < result.samples.size(); ++i) {
        const auto& left = result.samples.at(i);
        const auto& right = result.samples.at(i + 1);
        if (defined(left.point) && defined(right.point) && !left.breakAfter)
            lines.append({{left.point, right.point}, left.t, right.t});
    }
    return lines;
}

// Whether two contours are the same, with their separators.
bool sameContour(const QVector<QPointF>& a, const QVector<QPointF>& b)
{
    return a.size() == b.size() && std::equal(a.cbegin(), a.cend(), b.cbegin(), [](const QPointF& p, const QPointF& q) {
        return defined(p) ? p.x() == q.x() && p.y() == q.y() : !defined(q);
    });
}

// The polylines of a contour, each of them its points.
QVector<QVector<QPointF>> polylines(const QVector<QPointF>& contour)
{
    QVector<QVector<QPointF>> result(1);
    for (const QPointF& point : contour) {
        if (defined(point))
            result.last().append(point);
        else if (!result.last().isEmpty())
            result.append(QVector<QPointF>());
    }
    if (result.last().isEmpty())
        result.removeLast();
    return result;
}

// Checks the lines that the contour draws against the samples: the same
// lines, and no others.
bool contourMatchesSamples(const Result& result)
{
    QVector<QLineF> fromContour;
    for (const QVector<QPointF>& line : polylines(result.curve)) {
        for (qsizetype i = 0; i + 1 < line.size(); ++i)
            fromContour.append({line.at(i), line.at(i + 1)});
    }
    const QVector<DrawnLine> lines = drawnLines(result);
    if (fromContour.size() != lines.size())
        return false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        // The contour keeps far points finite.
        const QLineF& a = fromContour.at(i);
        const QLineF& b = lines.at(i).line;
        if (finite(b.p1()) && finite(b.p2()) && a != b)
            return false;
    }
    return true;
}

// The exact curve between two values of t on screen, with points at most a
// quarter of a pixel apart, except across a jump, where halving the
// interval stops at the precision of doubles. Points without a value are
// NaN.
QVector<QPointF> arcPixels(const Screen& screen, const PointFunction& exact, double from, double to,
                           qsizetype maxPoints = 1 << 16)
{
    QVector<QPointF> result{screen(exact(from))};
    struct Part {
        double a;
        double b;
        QPointF pb;
        int depth;
    };
    QVector<Part> stack{{from, to, screen(exact(to)), 0}};
    while (!stack.isEmpty() && result.size() < maxPoints) {
        const Part part = stack.takeLast();
        const QPointF pa = result.constLast();
        const double middle = part.a / 2 + part.b / 2;
        const bool split = part.depth < 48 && middle > part.a && middle < part.b
            && (!defined(pa) || !defined(part.pb) || QLineF(pa, part.pb).length() > 0.25);
        if (!split) {
            result.append(part.pb);
            continue;
        }
        const QPointF pm = screen(exact(middle));
        stack.append({middle, part.b, part.pb, part.depth + 1});
        stack.append({part.a, middle, pm, part.depth + 1});
    }
    return result;
}

// How far a drawn line strays from the exact curve between the values of t
// of its ends, in pixels: the curve from the line, and the line from the
// curve. Only the parts in view count. A line across a value of t without a
// point strays without end.
struct Stray {
    double pixels = 0;
    QString where;
    // How far drawn lines stray from the curve between their ends, which is
    // geometry that the curve does not have. pixels also counts how far the
    // curve strays from its lines, which is detail that they miss.
    double offCurve = 0;
    QString offCurveWhere;
};

Stray strayOf(const Screen& screen, const DrawnLine& line, const PointFunction& exact)
{
    const QPointF a = screen(line.line.p1());
    const QPointF b = screen(line.line.p2());
    if (!screen.visible(a, 1e6) && !screen.visible(b, 1e6))
        return {};
    const QVector<QPointF> arc = arcPixels(screen, exact, line.from, line.to);
    Stray worst;
    const auto note = [&](double distance, const QPointF& pixel, bool offCurve) {
        if (distance <= worst.pixels && (!offCurve || distance <= worst.offCurve))
            return;
        const QString where = QStringLiteral("%1 between t = %2 and %3 at (%4, %5) px")
                                  .arg(offCurve ? QStringLiteral("line off the curve") : QStringLiteral("curve off the line"))
                                  .arg(line.from, 0, 'g', 17).arg(line.to, 0, 'g', 17).arg(pixel.x()).arg(pixel.y());
        if (distance > worst.pixels) {
            worst.pixels = distance;
            worst.where = where;
        }
        if (offCurve && distance > worst.offCurve) {
            worst.offCurve = distance;
            worst.offCurveWhere = where;
        }
    };
    for (const QPointF& point : arc) {
        if (!defined(point)) {
            note(std::numeric_limits<double>::infinity(), a, true);
            worst.where = worst.offCurveWhere = QStringLiteral("a line across values of t without a point, from t = %1 to %2")
                                                    .arg(line.from, 0, 'g', 17).arg(line.to, 0, 'g', 17);
            return worst;
        }
        if (screen.visible(point, 2))
            note(distanceToSegment(point, a, b), point, false);
    }
    const double length = QLineF(a, b).length();
    const int steps = qBound(1, int(std::ceil(length * 4)), 1 << 14);
    const auto nearestOf = [&arc](const QPointF& along) {
        double nearest = std::numeric_limits<double>::infinity();
        for (const QPointF& point : arc)
            nearest = qMin(nearest, QLineF(point, along).length());
        return nearest;
    };
    // A short line and arc compare all their points.
    if (qsizetype(steps) * arc.size() <= 1 << 16) {
        for (int k = 0; k <= steps; ++k) {
            const QPointF along = a + (b - a) * (double(k) / steps);
            if (screen.visible(along, 2))
                note(nearestOf(along), along, true);
        }
        return worst;
    }
    // Else the points of the arc by the pixel they lie in, so that each
    // point of the line looks only at the points close by.
    QHash<quint64, QVector<QPointF>> cells;
    const auto cellOf = [](double x, double y) {
        return (quint64(quint32(qint32(std::floor(x)))) << 32) | quint32(qint32(std::floor(y)));
    };
    for (const QPointF& point : arc) {
        if (screen.visible(point, 4))
            cells[cellOf(point.x(), point.y())].append(point);
    }
    for (int k = 0; k <= steps; ++k) {
        const QPointF along = a + (b - a) * (double(k) / steps);
        if (!screen.visible(along, 2))
            continue;
        double nearest = std::numeric_limits<double>::infinity();
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                const auto found = cells.constFind(cellOf(along.x() + dx, along.y() + dy));
                if (found == cells.constEnd())
                    continue;
                for (const QPointF& point : *found)
                    nearest = qMin(nearest, QLineF(point, along).length());
            }
        }
        // Past the pixels around it, only how far matters.
        if (nearest > 1)
            nearest = nearestOf(along);
        note(nearest, along, true);
    }
    return worst;
}

// The farthest that a drawn line strays from the curve between its ends.
Stray stray(const PlotSampler::Viewport& view, const Result& result, const PointFunction& exact)
{
    const Screen screen{view};
    Stray worst;
    for (const DrawnLine& line : drawnLines(result)) {
        const Stray one = strayOf(screen, line, exact);
        if (one.pixels > worst.pixels) {
            worst.pixels = one.pixels;
            worst.where = one.where;
        }
        if (one.offCurve > worst.offCurve) {
            worst.offCurve = one.offCurve;
            worst.offCurveWhere = one.offCurveWhere;
        }
    }
    return worst;
}

// Points of a curve no more than about a quarter of a pixel apart on
// screen, where it shows.
QVector<QPointF> densePoints(const PlotSampler::Viewport& view, const PointFunction& point, double from, double to)
{
    const Screen screen{view};
    QVector<QPointF> result;
    const int intervals = 4096;
    for (int i = 0; i < intervals; ++i) {
        const double a = from + (to - from) * i / intervals;
        const double b = i + 1 == intervals ? to : from + (to - from) * (i + 1) / intervals;
        QVector<QPointF> arc = arcPixels(screen, point, a, b, 4096);
        if (i > 0)
            arc.removeFirst();
        result += arc;
    }
    return result;
}

// The share of the visible points of the exact curve, given in pixels, that
// a drawn line or dot passes within a pixel and a half of.
double coverage(const PlotSampler::Viewport& view, const Result& result, const QVector<QPointF>& expected)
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
    for (const QVector<QPointF>& line : polylines(result.curve)) {
        if (line.size() == 1)
            mark(screen(line.first()));
        for (qsizetype i = 0; i + 1 < line.size(); ++i) {
            const QPointF a = screen(line.at(i));
            const QPointF b = screen(line.at(i + 1));
            const int steps = qBound(1, int(std::ceil(QLineF(a, b).length() * 4)), 1 << 16);
            for (int k = 0; k <= steps; ++k)
                mark(a + (b - a) * (double(k) / steps));
        }
    }
    int counted = 0;
    int found = 0;
    for (const QPointF& pixel : expected) {
        if (!defined(pixel) || !screen.visible(pixel, -2))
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

// Whether every interval in view that has no line between samples far
// apart on screen made the sampler report its limit.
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
            && qMax(a.x(), b.x()) >= -4 && qMin(a.x(), b.x()) <= view.width + 4 && qMax(a.y(), b.y()) >= -4
            && qMin(a.y(), b.y()) <= view.height + 4;
        if (shows && !result.limited && !result.precisionLimited)
            return false;
    }
    return true;
}

// The exact polar curve r(θ) with θ in radians.
PointFunction polarPoint(std::function<double(double)> radius)
{
    return [radius = std::move(radius)](double angle) {
        const double r = radius(angle);
        return std::isnan(r) ? QPointF(undefined, undefined) : QPointF(r * std::cos(angle), r * std::sin(angle));
    };
}

// The same curve with θ in another angle unit.
PointFunction inUnit(const PointFunction& radians, char angle)
{
    const double scale = 2 * pi / fullTurn(angle);
    return [radians, scale](double t) { return radians(t * scale); };
}

// A polar curve, its exact points, and a view that shows it.
struct PolarCase {
    const char* name;
    QString text;
    std::function<double(double)> radius;
    PlotRange range;
};

const QVector<PolarCase>& basicCases()
{
    static const QVector<PolarCase> cases{
        {"r = 1", QStringLiteral("r = 1"), [](double) { return 1.0; }, {-1.5, 1.5, -1.5, 1.5}},
        {"r = 2", QStringLiteral("r = 2"), [](double) { return 2.0; }, {-3, 3, -3, 3}},
        {"r = -2", QStringLiteral("r = -2"), [](double) { return -2.0; }, {-3, 3, -3, 3}},
        {"r = cos(θ)", QStringLiteral("r = cos(θ)"), [](double t) { return std::cos(t); }, {-0.5, 1.5, -1, 1}},
        {"r = sin(θ)", QStringLiteral("r = sin(θ)"), [](double t) { return std::sin(t); }, {-1, 1, -0.5, 1.5}},
        {"r = 2*cos(θ)", QStringLiteral("r = 2*cos(θ)"), [](double t) { return 2 * std::cos(t); }, {-1, 3, -2, 2}},
        {"r = 2*sin(θ)", QStringLiteral("r = 2*sin(θ)"), [](double t) { return 2 * std::sin(t); }, {-2, 2, -1, 3}},
    };
    return cases;
}

const QVector<PolarCase>& shapeCases()
{
    const PlotRange rose{-1.25, 1.25, -1.25, 1.25};
    const PlotRange limacon{-4, 4, -4, 4};
    static const QVector<PolarCase> cases{
        {"sin(2θ)", QStringLiteral("r = sin(2*θ)"), [](double t) { return std::sin(2 * t); }, rose},
        {"cos(3θ)", QStringLiteral("r = cos(3*θ)"), [](double t) { return std::cos(3 * t); }, rose},
        {"sin(4θ)", QStringLiteral("r = sin(4*θ)"), [](double t) { return std::sin(4 * t); }, rose},
        {"cos(5θ)", QStringLiteral("r = cos(5*θ)"), [](double t) { return std::cos(5 * t); }, rose},
        {"sin(10θ)", QStringLiteral("r = sin(10*θ)"), [](double t) { return std::sin(10 * t); }, rose},
        {"1 + cos(θ)", QStringLiteral("r = 1 + cos(θ)"), [](double t) { return 1 + std::cos(t); }, limacon},
        {"1 - cos(θ)", QStringLiteral("r = 1 - cos(θ)"), [](double t) { return 1 - std::cos(t); }, limacon},
        {"1 + sin(θ)", QStringLiteral("r = 1 + sin(θ)"), [](double t) { return 1 + std::sin(t); }, limacon},
        {"1 - sin(θ)", QStringLiteral("r = 1 - sin(θ)"), [](double t) { return 1 - std::sin(t); }, limacon},
        {"1 + 2cos(θ)", QStringLiteral("r = 1 + 2*cos(θ)"), [](double t) { return 1 + 2 * std::cos(t); }, limacon},
        {"2 + cos(θ)", QStringLiteral("r = 2 + cos(θ)"), [](double t) { return 2 + std::cos(t); }, limacon},
        {"3 + cos(θ)", QStringLiteral("r = 3 + cos(θ)"), [](double t) { return 3 + std::cos(t); }, {-5, 5, -5, 5}},
        {"spiral", QStringLiteral("r = θ; 0 <= θ <= 6*pi"), [](double t) { return t; }, {-20, 20, -20, 20}},
        {"two-sided spiral", QStringLiteral("r = θ; -2*pi <= θ <= 2*pi"), [](double t) { return t; },
         {-7, 7, -7, 7}},
        {"slow spiral", QStringLiteral("r = 0.2*θ; 0 <= θ <= 10*pi"), [](double t) { return 0.2 * t; },
         {-7, 7, -7, 7}},
        {"logarithmic spiral", QStringLiteral("r = exp(0.1*θ); -4*pi <= θ <= 4*pi"),
         [](double t) { return std::exp(0.1 * t); }, {-4, 4, -4, 4}},
        {"root spiral", QStringLiteral("r = sqrt(θ); 0 <= θ <= 8*pi"),
         [](double t) { return t < 0 ? undefined : std::sqrt(t); }, {-6, 6, -6, 6}},
        {"hyperbolic spiral", QStringLiteral("r = 1/θ; 0 < θ <= 8*pi"), [](double t) { return 1 / t; },
         {-1, 1, -0.5, 1.5}},
    };
    return cases;
}

const QVector<PolarCase>& discontinuousCases()
{
    static const QVector<PolarCase> cases{
        {"1/θ", QStringLiteral("r = 1/θ; -pi <= θ <= pi"), [](double t) { return t == 0 ? undefined : 1 / t; },
         {-5, 5, -3, 3}},
        {"tan(θ)", QStringLiteral("r = tan(θ)"), [](double t) { return std::tan(t); }, {-5, 5, -5, 5}},
        {"sqrt(cos(θ))", QStringLiteral("r = sqrt(cos(θ))"),
         [](double t) { return std::cos(t) < 0 ? undefined : std::sqrt(std::cos(t)); }, {-1.5, 1.5, -1.5, 1.5}},
        {"ln(θ)", QStringLiteral("r = ln(θ); 0 < θ <= 2*pi"), [](double t) { return std::log(t); }, {-4, 4, -4, 4}},
        {"floor(θ)", QStringLiteral("r = floor(θ)"), [](double t) { return std::floor(t); }, {-7, 7, -7, 7}},
        {"1/(1 - cos(θ))", QStringLiteral("r = 1/(1 - cos(θ))"),
         [](double t) { return std::cos(t) == 1 ? undefined : 1 / (1 - std::cos(t)); }, {-10, 10, -10, 10}},
    };
    return cases;
}

void addCaseRows(const QVector<PolarCase>& cases)
{
    QTest::addColumn<int>("index");
    for (int i = 0; i < cases.size(); ++i)
        QTest::newRow(cases.at(i).name) << i;
}

// The polylines of a curve on screen with at least one point in view.
int visibleRuns(const PlotSampler::Viewport& view, const QVector<QPointF>& contour)
{
    const Screen screen{view};
    int runs = 0;
    for (const QVector<QPointF>& line : polylines(contour)) {
        runs += std::any_of(line.cbegin(), line.cend(),
                            [&](const QPointF& point) { return screen.visible(screen(point)); });
    }
    return runs;
}

// The directions of the tips of a rose with radius 1, counted where the
// drawn curve comes close to the radius.
int petalTips(const QVector<QPointF>& contour)
{
    QVector<double> angles;
    for (const QPointF& point : contour) {
        if (defined(point) && std::hypot(point.x(), point.y()) >= 0.97)
            angles.append(std::atan2(point.y(), point.x()));
    }
    if (angles.isEmpty())
        return 0;
    std::sort(angles.begin(), angles.end());
    int clusters = 0;
    for (qsizetype i = 0; i < angles.size(); ++i) {
        const double previous = i == 0 ? angles.constLast() - 2 * pi : angles.at(i - 1);
        clusters += angles.at(i) - previous > 0.15;
    }
    return qMax(1, clusters);
}

// Whether the curve turns counterclockwise around the origin between every
// two samples away from it.
QString turnsCounterclockwise(const Result& result, double minRadius)
{
    for (qsizetype i = 0; i + 1 < result.samples.size(); ++i) {
        const QPointF a = result.samples.at(i).point;
        const QPointF b = result.samples.at(i + 1).point;
        if (!finite(a) || !finite(b) || std::hypot(a.x(), a.y()) < minRadius || std::hypot(b.x(), b.y()) < minRadius)
            continue;
        const double cross = a.x() * b.y() - a.y() * b.x();
        const double dot = a.x() * b.x() + a.y() * b.y();
        // Samples this close together turn by far less than a quarter turn,
        // except where the curve passes the origin, as the radius changes
        // its sign.
        if (dot <= 0)
            continue;
        if (std::atan2(cross, dot) < -1e-9) {
            return QStringLiteral("turns clockwise from t = %1 to %2")
                .arg(result.samples.at(i).t, 0, 'g', 17).arg(result.samples.at(i + 1).t, 0, 'g', 17);
        }
    }
    return {};
}

// The distance on screen from a pixel to a circle, also on axes with
// different scales, where the circle is an ellipse with axes along them.
double circleDistance(const PlotSampler::Viewport& view, const QPointF& center, double radius, const QPointF& pixel)
{
    const Screen screen{view};
    const QPointF c = screen(center);
    const double a = radius * view.width / (view.xMax - view.xMin);
    const double b = radius * view.height / (view.yMax - view.yMin);
    const QPointF offset = pixel - c;
    if (std::abs(a - b) <= 1e-9 * a)
        return std::abs(std::hypot(offset.x(), offset.y()) - a);
    // The nearest point of the ellipse, by its angle.
    double best = std::numeric_limits<double>::infinity();
    double bestAngle = 0;
    for (int k = 0; k < 720; ++k) {
        const double angle = 2 * pi * k / 720;
        const double d = std::hypot(offset.x() - a * std::cos(angle), offset.y() - b * std::sin(angle));
        if (d < best) {
            best = d;
            bestAngle = angle;
        }
    }
    double low = bestAngle - 2 * pi / 720;
    double high = bestAngle + 2 * pi / 720;
    for (int i = 0; i < 80; ++i) {
        const double m1 = low + (high - low) / 3;
        const double m2 = high - (high - low) / 3;
        const auto at = [&](double angle) {
            return std::hypot(offset.x() - a * std::cos(angle), offset.y() - b * std::sin(angle));
        };
        if (at(m1) < at(m2))
            high = m2;
        else
            low = m1;
    }
    return qMin(best, std::hypot(offset.x() - a * std::cos(low), offset.y() - b * std::sin(low)));
}

// The farthest that any point of a drawn line lies from a circle, in pixels.
double circleStray(const PlotSampler::Viewport& view, const Result& result, const QPointF& center, double radius)
{
    const Screen screen{view};
    double worst = 0;
    for (const DrawnLine& line : drawnLines(result)) {
        const QPointF a = screen(line.line.p1());
        const QPointF b = screen(line.line.p2());
        const int steps = qBound(1, int(std::ceil(QLineF(a, b).length() * 4)), 1 << 14);
        for (int k = 0; k <= steps; ++k) {
            const QPointF along = a + (b - a) * (double(k) / steps);
            if (screen.visible(along, 2))
                worst = qMax(worst, circleDistance(view, center, radius, along));
        }
    }
    return worst;
}

// Runs a fit of one expression, as Fit Curves does.
std::optional<PlotRange> fitted(const QString& text, const PlotRange& view = {20, 24, 25, 29}, char angle = 'r')
{
    EvaluationScope scope(angle);
    Evaluator source;
    source.initializeBuiltInVariables();
    PlotFit fit(view, {}, angle, source, plotFunctions(), 1);
    fit.startRow(text);
    while (fit.step({})) { }
    return fit.fittedView();
}

// The views of the visual validation of r = tan(θ), 20a to 20c, with the
// sizes of their graphs.
struct CapturedView {
    const char* name;
    PlotRange range;
    QSizeF size;
};

const QVector<CapturedView>& tangentViews()
{
    static const QVector<CapturedView> views{
        {"20a", {-4.341269841269841, 4.341269841269841, -4, 4}, {547, 504}},
        {"20b", {-43.650793650793645, 43.650793650793645, -40, 40}, {550, 504}},
        {"20c", {-0.2673611111111111, 0.2673611111111111, -0.25, 0.25}, {539, 504}},
    };
    return views;
}

const QString& tangentPolar()
{
    static const QString text = QStringLiteral("r = tan(θ)");
    return text;
}

const QString& tangentPair()
{
    static const QString text = QStringLiteral("(sin(t); sin(t)*tan(t))");
    return text;
}

QString rangeText(const PlotRange& range)
{
    return QStringLiteral("[%1, %2] x [%3, %4]").arg(range.xMin).arg(range.xMax).arg(range.yMin).arg(range.yMax);
}

} // namespace

Q_DECLARE_METATYPE(PlotRange)
Q_DECLARE_METATYPE(PlotParametric::Error)
Q_DECLARE_METATYPE(PlotParametric::DomainError)

class TestPolarPlot : public QObject {
    Q_OBJECT

private slots:
    void parse_polar_curves_data();
    SC_TEST_GROUP(regions) void parse_polar_curves();
    void parse_rejects_malformed_polar_curves_data();
    SC_TEST_GROUP(regions) void parse_rejects_malformed_polar_curves();
    void parse_leaves_other_expressions_data();
    SC_TEST_GROUP(regions) void parse_leaves_other_expressions();
    SC_TEST_GROUP(regions) void polar_region_membership();
    SC_TEST_GROUP(regions) void polar_region_scope();
    SC_TEST_GROUP(regions) void polar_region_dependencies_and_reuse();
    SC_TEST_GROUP(regions) void fit_uses_the_extent_of_polar_regions();
    void fit_finds_bounded_polar_regions_from_any_view_data();
    SC_TEST_GROUP(regions) void fit_finds_bounded_polar_regions_from_any_view();
    SC_TEST_GROUP(regions) void fit_keeps_the_view_rules_of_unbounded_polar_regions();
    void rays_tell_how_far_conditions_hold_data();
    SC_TEST_GROUP(regions) void rays_tell_how_far_conditions_hold();
    SC_TEST_GROUP(regions) void polar_comparisons_match_other_comparisons();
    void trace_angles_stay_below_a_full_turn_data();
    SC_TEST_GROUP(regions) void trace_angles_stay_below_a_full_turn();
    SC_TEST_GROUP(regions) void ascii_and_unicode_angles_are_the_same();
    void default_domain_follows_the_angle_unit_data();
    SC_TEST_GROUP(regions) void default_domain_follows_the_angle_unit();
    void domain_bounds_are_calculated_data();
    SC_TEST_GROUP(regions) void domain_bounds_are_calculated();
    void domain_bounds_are_checked_data();
    SC_TEST_GROUP(regions) void domain_bounds_are_checked();
    SC_TEST_GROUP(regions) void angle_is_local_to_the_curve();
    SC_TEST_GROUP(regions) void polar_and_parametric_curves_keep_their_own_parameters();
    SC_TEST_GROUP(regions) void radius_is_no_variable();
    void directions_follow_the_angle_unit_data();
    SC_TEST_GROUP(regions) void directions_follow_the_angle_unit();
    SC_TEST_GROUP(regions) void radius_values_and_errors();
    SC_TEST_GROUP(regions) void radius_is_evaluated_once_per_angle();
    void basic_geometry_data() { addCaseRows(basicCases()); }
    void basic_geometry();
    void circles_on_other_views_data();
    void circles_on_other_views();
    void zero_radius_is_a_point();
    void shapes_follow_the_curve_data() { addCaseRows(shapeCases()); }
    void shapes_follow_the_curve();
    void rose_petals_data();
    void rose_petals();
    void cardioids_and_limacons();
    void spirals_turn_with_the_angle();
    void restricted_domains();
    void discontinuities_have_no_false_lines_data() { addCaseRows(discontinuousCases()); }
    void discontinuities_have_no_false_lines();
    void extreme_oscillation_data();
    SC_TEST_GROUP(regions) void extreme_oscillation();
    void angle_units_draw_the_same_rose_data();
    void angle_units_draw_the_same_rose();
    void polar_matches_parametric_data();
    void polar_matches_parametric();
    void views_keep_the_curve();
    void interrupted_passes_draw_only_what_they_followed();
    void logarithmic_axes_take_the_transformed_points();
    void fit_uses_the_points_of_the_curve_data();
    void fit_uses_the_points_of_the_curve();
    void theta_becomes_unicode_as_typing_goes_on_data();
    void theta_becomes_unicode_as_typing_goes_on();
    void performance_of_polar_and_parametric_curves_data();
    void performance_of_polar_and_parametric_curves();
    void tangent_views_match_the_parametric_curve_data();
    void tangent_views_match_the_parametric_curve();
    void angles_next_to_poles_give_one_point_data();
    void angles_next_to_poles_give_one_point();
    void tangent_has_no_false_notes_while_zooming_and_panning();
    void genuine_precision_limits_are_still_reported();
    SC_TEST_GROUP(regions) void sampling_budget_exhaustion_is_still_reported();
    void undefined_and_infinite_radii_keep_their_diagnostics();
};

void TestPolarPlot::parse_polar_curves_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("radius");
    QTest::addColumn<QString>("lower");
    QTest::addColumn<QString>("upper");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    const auto add = [](const char* name, const char* text, const char* radius, const char* lower = "",
                        const char* upper = "", bool lowerIncluded = true, bool upperIncluded = true) {
        QTest::newRow(name) << QString::fromUtf8(text) << QString::fromUtf8(radius) << QString::fromUtf8(lower)
                            << QString::fromUtf8(upper) << lowerIncluded << upperIncluded;
    };
    add("constant", "r = 2", "2");
    add("zero", "r = 0", "0");
    add("negative", "r = -2", "-2");
    add("rose", "r = sin(3*θ)", "sin(3*θ)");
    add("cardioid", "r = 1 + cos(θ)", "1 + cos(θ)");
    add("global variable", "r = a*cos(θ)", "a*cos(θ)");
    add("no spaces", "r=2", "2");
    add("spaces", "   r   =   sin(θ)  ", "sin(θ)");
    add("ascii angle", "r = sin(theta)", "sin(theta)");
    add("ascii domain", "r = θ; 0 <= θ <= 4*pi", "θ", "0", "4*pi");
    add("unicode domain", "r = θ; 0 ≤ θ ≤ 4π", "θ", "0", "4π");
    add("negative bound", "r = exp(0.1*θ); -4*pi <= θ <= 4*pi", "exp(0.1*θ)", "-4*pi", "4*pi");
    add("ascii names", "r = theta; 0 <= theta <= 2*pi", "theta", "0", "2*pi");
    add("descending", "r = θ; 4*pi >= θ >= 0", "θ", "0", "4*pi");
    add("strict lower", "r = θ; 0 < θ <= 4*pi", "θ", "0", "4*pi", false, true);
    add("strict both", "r = 2; 0 < θ < pi", "2", "0", "pi", false, false);
    add("descending strict upper", "r = θ; 4*pi > θ >= 0", "θ", "0", "4*pi", true, false);
    add("single point", "r = 2; pi/2 <= θ <= pi/2", "2", "pi/2", "pi/2");
    add("nested arguments", "r = max(θ; 1)", "max(θ; 1)");
    add("nested arguments and domain", "r = max(θ; 1); 0 <= θ <= 1", "max(θ; 1)", "0", "1");
    add("comment", "r = 2 ? a circle", "2");
    add("decimal comma", "r = 1,5", "1,5");
}

void TestPolarPlot::parse_polar_curves()
{
    QFETCH(QString, text);
    QFETCH(QString, radius);
    QFETCH(QString, lower);
    QFETCH(QString, upper);
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    const PlotEquation equation = parsed(text);
    QCOMPARE(equation.kind, Kind::Polar);
    QVERIFY(equation.curve());
    const PlotParametric& curve = equation.parametric;
    QCOMPARE(curve.form, PlotParametric::Form::Polar);
    QCOMPARE(curve.error, CurveError::None);
    QCOMPARE(curve.radius, radius);
    QCOMPARE(curve.parameter(), theta);
    QCOMPARE(curve.explicitDomain, !lower.isEmpty());
    if (curve.explicitDomain) {
        QCOMPARE(curve.lower, lower);
        QCOMPARE(curve.upper, upper);
        QCOMPARE(curve.lowerIncluded, lowerIncluded);
        QCOMPARE(curve.upperIncluded, upperIncluded);
    }
}

void TestPolarPlot::parse_rejects_malformed_polar_curves_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotParametric::Error>("error");
    const auto add = [](const char* text, CurveError error) { QTest::newRow(text) << QString::fromUtf8(text) << error; };
    add("r =", CurveError::MissingRadius);
    add("r =   ", CurveError::MissingRadius);
    add("r = ; 0 <= θ <= 1", CurveError::MissingRadius);
    add("r = θ;", CurveError::MissingDomain);
    add("r = θ;   ", CurveError::MissingDomain);
    add("r = θ < 1", CurveError::RelationInRadius);
    add("r = θ = 1", CurveError::RelationInRadius);
    add("r = θ ≥ 1; 0 <= θ <= 1", CurveError::RelationInRadius);
    add("r = r = 1", CurveError::RelationInRadius);
    add("r = max(θ < 1; 2)", CurveError::RelationInRadius);
    add("r = θ; θ > 0", CurveError::DomainFormat);
    add("r = θ; 0 < θ < 1 < 2", CurveError::DomainFormat);
    add("r = θ; 0 <= 2*θ <= 1", CurveError::DomainFormat);
    add("r = θ; 0 <= t <= 1", CurveError::DomainFormat);
    add("r = θ; θ = 1", CurveError::DomainFormat);
    add("r = θ; θ > 0 and θ < 1", CurveError::DomainFormat);
    add("r = θ; 5", CurveError::DomainFormat);
    add("r = θ; 0 < θ > 1", CurveError::DomainDirection);
    add("r = θ; 0 <= θ <= θ + 1", CurveError::BoundUsesParameter);
    add("r = θ; 0 <= θ <= theta", CurveError::BoundUsesParameter);
    add("r = θ; theta <= θ <= 1", CurveError::BoundUsesParameter);
    add("r = r + θ", CurveError::UsesRadius);
    add("r = 2*r", CurveError::UsesRadius);
    add("r = 2; 0 <= θ <= r", CurveError::UsesRadius);
    add("r = x", CurveError::UsesCoordinateName);
    add("r = θ*y", CurveError::UsesCoordinateName);
    add("r = θ; 0 <= θ <= x", CurveError::UsesCoordinateName);
}

void TestPolarPlot::parse_rejects_malformed_polar_curves()
{
    QFETCH(QString, text);
    QFETCH(PlotParametric::Error, error);
    const PlotEquation equation = parsed(text);
    // Mistakes in a polar curve get its own messages.
    QCOMPARE(equation.kind, Kind::Polar);
    QCOMPARE(equation.parametric.form, PlotParametric::Form::Polar);
    QCOMPARE(equation.parametric.error, error);
}

void TestPolarPlot::parse_leaves_other_expressions_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("kind");
    const auto add = [](const char* text, Kind kind) { QTest::newRow(text) << QString::fromUtf8(text) << int(kind); };
    add("y = sin(x)", Kind::Function);
    add("sin(x)", Kind::Function);
    add("x = 2", Kind::Implicit);
    add("x^2 + y^2 = 4", Kind::Implicit);
    add("x^2 + y^2 <= 4", Kind::Implicit);
    add("(cos(t); sin(t))", Kind::Parametric);
    add("(2; 3)", Kind::Parametric);
    add("r < 2", Kind::PolarRegion);
    add("r <= sin(θ)", Kind::PolarRegion);
    add("2 > r", Kind::PolarRegion);
    add("3 >= r > 1", Kind::PolarRegion);
    add("r = 0 or θ < pi/4", Kind::PolarRegion);
    add("θ < pi/4", Kind::PolarRegion);
    add("r < 2 ∧ theta ≥ pi", Kind::PolarRegion);
    add("rr < 2 ? r", Kind::Implicit);
    add("@r < 2", Kind::Implicit);
    add("r^2 = cos(2*θ)", Kind::Implicit);
    add("2 = r", Kind::Implicit);
    add("θ = pi/4", Kind::Implicit);
    add("theta = r", Kind::Implicit);
    add("y = r*x", Kind::Function);
    add("sin(θ)", Kind::Function);
    add("theta", Kind::Function);
    add("r", Kind::Function);
    add("rr = 2", Kind::Implicit);
    add("r2 = θ", Kind::Implicit);
    add("R = 2", Kind::Implicit);
    add("x*r = 1", Kind::Implicit);
    add("(r; θ)", Kind::Parametric);
    add("? r = 2", Kind::Function);
}

void TestPolarPlot::parse_leaves_other_expressions()
{
    QFETCH(QString, text);
    QFETCH(int, kind);
    QCOMPARE(int(parsed(text).kind), kind);
}

void TestPolarPlot::polar_region_membership()
{
    using Truth = PlotLogic::Truth;
    using State = PlotLogic::State;
    struct Probe {
        const char* text;
        const char* x;
        const char* y;
        Truth expected;
    };
    const Probe probes[] = {
        {"r < 2", "2", "0", Truth::False},
        {"r ≤ 2", "2", "0", Truth::True},
        {"r ≤ 2", "-1.2", "1.6", Truth::True},
        {"r < 2", "-1.2", "1.6", Truth::False},
        {"r ≤ 2", "-1.200000000001", "1.6", Truth::False},
        {"r ≤ 2", "-1.199999999999", "1.6", Truth::True},
        {"1 < r < 1.000000000001", "1.0000000000005", "0", Truth::True},
        {"1 < r < 1.000000000001", "1", "0", Truth::False},
        {"3 >= r > 1", "-3", "0", Truth::True},
        {"r < -2", "0", "0", Truth::False},
        {"r <= 0", "0", "0", Truth::True},
        {"r > 0", "0", "0", Truth::False},
        {"sqrt(r) <= 2", "0", "4", Truth::True},
        {"exp(-r) > 0.1", "0", "2", Truth::True},
        {"r <= 2 and 0 <= θ <= pi/2", "0", "1", Truth::True},
        {"r <= 2 and 0 <= θ <= pi/2", "-1e-22", "1", Truth::False},
        {"r <= 2 and 0 <= θ <= pi/2", "0", "0", Truth::Undefined},
        {"θ < pi/4", "1", "0", Truth::True},
        {"θ < pi/4", "1", "-1e-22", Truth::False},
        {"θ < pi/4", "1", "1e-22", Truth::True},
        {"θ < pi/4", "1", "1", Truth::False},
        {"theta <= pi/4", "1", "1", Truth::True},
        {"θ < 2*pi", "1e300", "-1e-300", Truth::True},
        {"θ < 4*pi", "1", "-1", Truth::True},
        {"7*pi/4 < θ < pi/4", "1", "-1", Truth::False},
        {"θ >= 7*pi/4 or θ <= pi/4", "1", "-1e-22", Truth::True},
        {"θ < 0", "1", "0", Truth::False},
        {"r = 0 or θ < pi/4", "0", "0", Truth::True},
        {"r < 0 and θ < pi/4", "0", "0", Truth::False},
        {"not (r <= 2 and θ <= pi/2)", "0", "0", Truth::Undefined},
        {"r <= 1 + cos(θ)", "-0.1", "0", Truth::False},
        {"r <= 1 + cos(θ)", "0", "1", Truth::True},
        {"r <= cos(3*θ)", "-0.5", "0", Truth::False},
        {"r*sin(θ) > 1", "7", "2", Truth::True},
        {"r*cos(θ) < 2", "3", "7", Truth::False},
        {"r < sqrt(cos(θ))", "-1", "0", Truth::Undefined},
        {"r < ln(θ)", "1", "0", Truth::Undefined},
        {"r < 1/θ", "1", "0", Truth::Undefined},
        {"r < sqrt(-1) or r <= 1", "0.5", "0", Truth::True},
        {"r < sqrt(-1) or r <= 1", "1.5", "0", Truth::Undefined},
        {"r < 2 or r <= 2", "2", "0", Truth::True},
        {"r < 2 and r <= 2", "2", "0", Truth::False},
        {"r <= 3 and θ = pi/4", "1", "1", Truth::True},
        {"r = 2 and θ <= pi/2", "2", "0", Truth::True},
        {"r < 1e301", "9e300", "9e300", Truth::False},
        {"r < 2e-280", "-1e-280", "1e-280", Truth::True},
    };
    EvaluationScope scope;
    Evaluator evaluator(plotFunctions());
    evaluator.initializeBuiltInVariables();
    PlotChain chain(plotFunctions());
    const auto at = [&](const char* text, const char* x, const char* y, char unit = AngleMode::Radian) {
        const auto equation = PlotEquation::parse(QString::fromUtf8(text), evaluator);
        chain.setUp(equation, evaluator, unit);
        const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
        const auto values = chain.evaluate(HNumber(x), HNumber(y), QDeadlineTimer(QDeadlineTimer::Forever));
        QVector<PlotLogic::Relation> relations;
        QVector<State> states;
        for (const auto& comparison : equation.comparisons)
            relations.append(PlotEquation::logicRelation(comparison.relation));
        for (const auto& value : values->values) {
            states.append(std::isnan(value.mantissa) ? State::Undefined : value.mantissa == 0 ? State::On
                : value.mantissa < 0 ? State::Below : State::Above);
        }
        return (equation.hasLogic() ? equation.logic : PlotLogic::allOf(relations)).truth(states);
    };
    for (const Probe& probe : probes) {
        QVERIFY2(at(probe.text, probe.x, probe.y) == probe.expected,
                 qPrintable(QStringLiteral("%1 at (%2, %3)").arg(QString::fromUtf8(probe.text),
                     QString::fromLatin1(probe.x), QString::fromLatin1(probe.y))));
    }
    for (const auto& [unit, text] : {std::pair{AngleMode::Degree, "θ <= 90"},
                                    std::pair{AngleMode::Gradian, "θ <= 100"},
                                    std::pair{AngleMode::Turn, "θ <= 0.25"},
                                    std::pair{AngleMode::Revolution, "θ <= 0.25"}}) {
        QCOMPARE(at(text, "0", "1", unit), Truth::True);
        QCOMPARE(at(text, "-1e-22", "1", unit), Truth::False);
        QCOMPARE(at(text, "1", "-1e-22", unit), Truth::False);
    }
}

void TestPolarPlot::polar_region_scope()
{
    EvaluationScope scope;
    Evaluator evaluator(plotFunctions());
    evaluator.initializeBuiltInVariables();
    QCOMPARE(PlotEquation::parse(QStringLiteral("x^2 + r^2 < 4"), evaluator).error,
             PlotEquation::Error::MixedCoordinates);
    QCOMPARE(PlotEquation::parse(QStringLiteral("y < sin(θ)"), evaluator).error,
             PlotEquation::Error::MixedCoordinates);
    evaluator.setVariable(QStringLiteral("r"), Quantity(2));
    evaluator.setVariable(QStringLiteral("theta"), Quantity(12));
    evaluator.setVariable(theta, Quantity(14));
    QCOMPARE(PlotEquation::parse(QStringLiteral("x^2 + r^2 < 4"), evaluator).kind, Kind::Implicit);
    QCOMPARE(PlotEquation::parse(QStringLiteral("y < sin(theta)"), evaluator).error, PlotEquation::Error::None);
    QCOMPARE(PlotEquation::parse(QStringLiteral("y < @theta + @θ"), evaluator).kind, Kind::Implicit);
    QCOMPARE(PlotEquation::parse(QStringLiteral("r < 3"), evaluator, true).kind, Kind::Implicit);
    QCOMPARE(PlotEquation::parse(QStringLiteral("r < 3"), evaluator).kind, Kind::PolarRegion);
    const auto equation = PlotEquation::parse(QStringLiteral("r < @r and θ = theta and @θ > @theta"), evaluator);
    QCOMPARE(equation.kind, Kind::PolarRegion);
    PlotChain chain(plotFunctions());
    chain.setUp(equation, evaluator);
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    const auto evaluated = chain.evaluate(1, 0, QDeadlineTimer(QDeadlineTimer::Forever));
    QVERIFY(evaluated && !evaluated->invalidExpression);
    QCOMPARE(equation.logic.truth({PlotLogic::State::Below, PlotLogic::State::On, PlotLogic::State::Below}),
             PlotLogic::Truth::True);
    QCOMPARE(evaluated->values.size(), 3);
    QCOMPARE(evaluated->values.at(0).mantissa, -1.0);
    QCOMPARE(evaluated->values.at(1).mantissa, 0.0);
    QCOMPARE(evaluated->values.at(2).mantissa, -2.0);
    QCOMPARE(evaluator.getVariable(QStringLiteral("r")).value(), Quantity(2));
    QCOMPARE(evaluator.getVariable(theta).value(), Quantity(14));
}

void TestPolarPlot::fit_uses_the_extent_of_polar_regions()
{
    struct Fit {
        const char* text;
        PlotRange extent;
    };
    const Fit cases[] = {
        {"r <= 2", {-2, 2, -2, 2}},
        {"1 <= r <= 3", {-3, 3, -3, 3}},
        {"r <= 2 and 0 <= θ <= pi/4", {0, 2, 0, std::sqrt(2.0)}},
        {"r <= 1 + cos(θ)", {-0.25, 2, -3 * std::sqrt(3.0) / 4, 3 * std::sqrt(3.0) / 4}},
    };
    for (const Fit& c : cases) {
        const auto view = fitted(QString::fromUtf8(c.text), {-4, 4, -4, 4});
        QVERIFY2(view, c.text);
        const double xPadding = c.extent.width() * 0.05;
        const double yPadding = c.extent.height() * 0.05;
        QVERIFY2(std::abs(view->xMin - (c.extent.xMin - xPadding)) < 0.06, c.text);
        QVERIFY2(std::abs(view->xMax - (c.extent.xMax + xPadding)) < 0.06, c.text);
        QVERIFY2(std::abs(view->yMin - (c.extent.yMin - yPadding)) < 0.06, c.text);
        QVERIFY2(std::abs(view->yMax - (c.extent.yMax + yPadding)) < 0.06, c.text);
    }
    QVERIFY(!fitted(QStringLiteral("r < 0"), {-4, 4, -4, 4}));
    QVERIFY(!fitted(QStringLiteral("θ <= pi/4"), {-4, 4, -4, 4}));
}

void TestPolarPlot::fit_finds_bounded_polar_regions_from_any_view_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotRange>("extent");
    const auto row = [](const char* text, const PlotRange& extent) {
        QTest::newRow(text) << QString::fromUtf8(text) << extent;
    };
    const double root2 = std::sqrt(2.0);
    const double root3 = std::sqrt(3.0);
    // The tips of a rose next to the axes.
    const auto rose = [](int petals) {
        const double tip = std::cos(pi / (2 * petals));
        return PlotRange{-tip, tip, -tip, tip};
    };
    row("r < 2", {-2, 2, -2, 2});
    row("1 < r < 2", {-2, 2, -2, 2});
    row("r < 1 + cos(θ)", {-0.25, 2, -3 * root3 / 4, 3 * root3 / 4});
    row("r < abs(sin(3*θ))", {-root3 * 0.50807, root3 * 0.50807, -1, 1});
    row("r < abs(sin(100*θ))", rose(100));
    row("r <= abs(sin(1000*θ))", rose(1000));
    row("r < 2*cos(θ)", {0, 2, -1, 1});
    row("r < sqrt(cos(θ))", {0, 1, -0.62040323, 0.62040323});
    row("r < 2 and pi/4 < θ < pi/2", {0, root2, 0, 2});
    row("1 < r < 2 and pi/4 < θ < pi/2", {0, root2, 1 / root2, 2});
    // Away from the Y axis, the inner arc is the closest part to it.
    row("1 < r < 2 and 3*pi/4 < θ < 5*pi/4", {-2, -1 / root2, -root2, root2});
    // Apart, or far narrower than the space between two rays.
    row("r < 2 and (θ < 0.2 or 3 < θ < 3.1)", {2 * std::cos(3.1), 2, 0, 2 * std::sin(0.2)});
    row("1.5 < r < 2 and 1 < θ < 1.000000001", {1.5 * std::cos(1), 2 * std::cos(1), 1.5 * std::sin(1), 2 * std::sin(1)});
    row("1 < r < 1.000001", {-1, 1, -1, 1});
    row("r < 1 or 2 < r < 3", {-3, 3, -3, 3});
    row("r < 3 and not (r < 1)", {-3, 3, -3, 3});
    row("r < 2 xor r < 1", {-2, 2, -2, 2});
    row("r = 2 and θ < pi", {-2, 2, 0, 2});
    // Only positive radii count.
    row("r <= cos(3*θ)", {-0.56250, 1, -root3 * 0.50807, root3 * 0.50807});
    row("r < ln(θ)", {-1.18288, 1.83788, -1.56343, 0.63975});
    // Conditions that a single ray cannot answer.
    row("r^2 < 4", {-2, 2, -2, 2});
    row("r^2 < cos(2*θ)", {-1, 1, -0.35355339, 0.35355339});
    row("r*cos(θ) < 1 and r < 3", {-3, 1, -3, 3});
}

void TestPolarPlot::fit_finds_bounded_polar_regions_from_any_view()
{
    QFETCH(QString, text);
    QFETCH(PlotRange, extent);
    const double xPadding = 0.05 * extent.width();
    const double yPadding = 0.05 * extent.height();
    std::optional<PlotRange> first;
    for (const PlotRange& view : {PlotRange{-10, 10, -10, 10}, PlotRange{0.09, 0.11, 0.02, 0.04},
                                  PlotRange{-5000, 5000, -5000, 5000}, PlotRange{0.5, 4, -3, 3},
                                  PlotRange{30, 50, 30, 45}, PlotRange{-9, -0.2, 0.3, 1.3}}) {
        const auto result = fitted(text, view);
        QVERIFY(result);
        const QByteArray message = (rangeText(view) + QStringLiteral(" gives ") + rangeText(*result)).toUtf8();
        for (const auto& [found, expected, size] : {
                 std::tuple{result->xMin, extent.xMin - xPadding, extent.width()},
                 std::tuple{result->xMax, extent.xMax + xPadding, extent.width()},
                 std::tuple{result->yMin, extent.yMin - yPadding, extent.height()},
                 std::tuple{result->yMax, extent.yMax + yPadding, extent.height()}}) {
            QVERIFY2(std::abs(found - expected) < 0.005 * size, message);
        }
        // The same region gives the same view.
        if (!first)
            first = result;
        QVERIFY2(*result == *first, message);
    }
    // Again from there, nothing changes.
    QVERIFY(!fitted(text, *first));
}

void TestPolarPlot::fit_keeps_the_view_rules_of_unbounded_polar_regions()
{
    EvaluationScope scope;
    Evaluator source;
    source.initializeBuiltInVariables();
    for (const char* text : {"r > 2", "θ < pi/4", "r < 1/θ", "r < tan(θ)", "r < 1/(θ - pi)", "r*sin(θ) > 1", "r >= 0"}) {
        PlotFit fit({-4, 4, -4, 4}, {}, 'r', source, plotFunctions(), 1);
        fit.startRow(QString::fromUtf8(text));
        while (fit.step({})) { }
        // None of them has an extent to fit, so the view keeps its size or
        // takes the size of one of the searches of the plane.
        const PlotRange view = fit.fittedView().value_or(PlotRange{-4, 4, -4, 4});
        QVERIFY2(view.width() <= 210 && view.height() <= 210, text);
        QVERIFY2(!fit.uncertain(), text);
    }
    // Too little of the budget for each row leaves the extent uncertain.
    PlotFit crowded({-4, 4, -4, 4}, {}, 'r', source, plotFunctions(), 2000);
    crowded.startRow(QStringLiteral("r < abs(sin(100*θ))"));
    while (crowded.step({})) { }
    QVERIFY(crowded.uncertain());
}

void TestPolarPlot::rays_tell_how_far_conditions_hold_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<double>("turn");
    QTest::addColumn<bool>("holds");
    QTest::addColumn<double>("nearest");
    QTest::addColumn<double>("farthest");
    const double infinity = std::numeric_limits<double>::infinity();
    const auto row = [](const char* text, double turn, bool holds, double nearest = 0, double farthest = 0) {
        QTest::addRow("%s at %g", text, turn) << QString::fromUtf8(text) << turn << holds << nearest << farthest;
    };
    row("r < 2", 0.3, true, 0, 2);
    row("2 > r", 0.3, true, 0, 2);
    row("r > 2", 0.3, true, 2, infinity);
    row("1 < r <= 3", 0, true, 1, 3);
    row("r < 1 or 2 < r < 3", 0.9, true, 0, 3);
    row("r < 1 and r > 2", 0.1, false);
    row("not (r < 1)", 0.1, true, 1, infinity);
    row("r = 2", 0.1, true, 2, 2);
    row("r = 2 or r < 1", 0.1, true, 0, 2);
    row("r < 1 xor r < 2", 0.1, true, 1, 2);
    row("r < -1", 0.1, false);
    row("r > -1", 0.1, true, 0, infinity);
    row("r <= 0", 0.1, false);
    row("r < cos(3*θ)", 0, true, 0, 1);
    row("r < cos(3*θ)", 0.2, false);
    row("r < 1/θ", 0, false);
    row("r < sqrt(cos(θ))", 0.5, false);
    row("r < sqrt(cos(θ)) or r < 1", 0.5, true, 0, 1);
    row("θ < pi/4", 0.1, true, 0, infinity);
    row("θ < pi/4", 0.2, false);
    row("r < 2 and θ < pi/4", 0.1, true, 0, 2);
    row("r < 2 and θ <= pi/2", 0.25, true, 0, 2);
    row("r < 2 and θ < pi/2", 0.25, false);
    row("r < 1e400", 0.25, true, 0, infinity);
}

void TestPolarPlot::rays_tell_how_far_conditions_hold()
{
    QFETCH(QString, text);
    QFETCH(double, turn);
    QFETCH(bool, holds);
    QFETCH(double, nearest);
    QFETCH(double, farthest);
    EvaluationScope scope;
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotEquation equation = PlotEquation::parse(text, evaluator);
    QVERIFY(equation.error == PlotEquation::Error::None);
    if (!equation.polarRegion())
        equation.kind = Kind::PolarRegion;
    if (equation.comparisons.isEmpty()) {
        // A lone equation is a curve, but can be a part of a region.
        equation = PlotEquation::parse(QStringLiteral("(%1)").arg(text), evaluator);
        QVERIFY(!equation.comparisons.isEmpty());
        equation.kind = Kind::PolarRegion;
    }
    PlotChain chain(plotFunctions());
    chain.setUp(equation, evaluator);
    QVERIFY(chain.hasReach());
    QVector<PlotLogic::Relation> relations;
    for (const PlotEquation::Comparison& comparison : std::as_const(equation.comparisons))
        relations.append(PlotEquation::logicRelation(comparison.relation));
    const PlotLogic logic = equation.hasLogic() ? equation.logic : PlotLogic::allOf(relations);
    const auto reach = chain.reachAt(turn, logic, QDeadlineTimer(QDeadlineTimer::Forever));
    QVERIFY(reach);
    QCOMPARE(reach->holds, holds);
    if (holds) {
        QCOMPARE(reach->nearest, nearest);
        QCOMPARE(reach->farthest, farthest);
    }
    // A comparison that uses the radius in any other way needs more than one
    // ray.
    for (const char* other : {"r^2 < 4", "r*sin(θ) > 1", "r < 2 and r + θ < 3", "sin(r) < 0.5", "r < rand()"}) {
        chain.setUp(PlotEquation::parse(QString::fromUtf8(other), evaluator), evaluator);
        QVERIFY2(!chain.hasReach(), other);
    }
}

void TestPolarPlot::polar_comparisons_match_other_comparisons()
{
    // Polar regions compare plain real numbers without the checks for units
    // and dimensions, which must not change any result.
    EvaluationScope scope('r', true);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotChain polar;
    PlotChain plane;
    polar.setUp(PlotEquation::parse(QStringLiteral("r < θ"), evaluator), evaluator);
    QVERIFY(polar.m_polarRegion);
    plane.setUp(PlotEquation::parse(QStringLiteral("x < y"), evaluator), evaluator);
    QVERIFY(!plane.m_polarRegion);
    QVector<Quantity> values{DMath::nan()};
    for (const char* text : {"0", "1", "-1", "1 + 1e-28", "1 + 1e-31", "1 + 1e-33", "1 - 1e-40", "1/3", "1/3 + 1e-45", "2/3",
                             "1e-300", "-1e-300", "1e-5000", "1e300", "1e400", "-1e400", "1e5000", "1e400 + 1", "pi",
                             "pi + 1e-30", "sqrt(2)^2", "2", "1+2i", "1e-60*i", "sqrt(-1)", "3[metre]", "300[centimetre]",
                             "2[second]", "1[radian]", "50[percent]", "0[metre]", "[1; 2]", "infinity", "-infinity"}) {
        evaluator.setExpression(QString::fromUtf8(text));
        const Quantity value = evaluator.evalNoAssign();
        values.append(evaluator.error().isEmpty() ? value : DMath::nan());
    }
    for (const int digits : {16, 32, 48, 81}) {
        const HMath::ScopedWorkingPrecision precision(digits);
        for (qsizetype i = 0; i < values.size(); ++i) {
            for (qsizetype j = 0; j < values.size(); ++j) {
                const QVector<Quantity> operands{values.at(i), values.at(j)};
                const auto fast = polar.values(operands).constFirst();
                const auto full = plane.values(operands).constFirst();
                const QByteArray message = QByteArray::number(i) + " and " + QByteArray::number(j);
                QCOMPARE(std::isnan(fast.mantissa), std::isnan(full.mantissa));
                if (!std::isnan(full.mantissa)) {
                    QVERIFY2(fast.mantissa == full.mantissa && fast.exponent == full.exponent, message);
                    // The order of the two sides only changes the sign.
                    const auto reversed = polar.values({values.at(j), values.at(i)}).constFirst();
                    QVERIFY2(reversed.mantissa == -fast.mantissa && reversed.exponent == fast.exponent, message);
                }
                QCOMPARE(values.at(i).unitlessReal() != nullptr,
                         !values.at(i).isCollection() && !values.at(i).isSymbolic() && !values.at(i).hasUnit()
                             && values.at(i).isReal() && !values.at(i).isNan() && values.at(i).getDimension().isEmpty());
            }
        }
    }
    // A difference far below either value is none, as anywhere else.
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    evaluator.setExpression(QStringLiteral("1 + 1e-31"));
    const Quantity close = evaluator.evalNoAssign();
    QCOMPARE(polar.values({close, Quantity(1)}).constFirst().mantissa, 0.0);
}

void TestPolarPlot::trace_angles_stay_below_a_full_turn_data()
{
    QTest::addColumn<char>("unit");
    QTest::addColumn<QString>("full");
    QTest::newRow("radians") << AngleMode::Radian << QString();
    QTest::newRow("degrees") << AngleMode::Degree << QStringLiteral("360");
    QTest::newRow("gradians") << AngleMode::Gradian << QStringLiteral("400");
    QTest::newRow("turns") << AngleMode::Turn << QStringLiteral("1");
    QTest::newRow("revolutions") << AngleMode::Revolution << QStringLiteral("1");
}

void TestPolarPlot::trace_angles_stay_below_a_full_turn()
{
    QFETCH(char, unit);
    QFETCH(QString, full);
    const HNumber turn = full.isEmpty() ? HMath::pi() * HNumber(2) : HNumber(full.toLatin1().constData());
    Settings* settings = Settings::instance();
    const char radix = settings->radixCharacter();
    for (const char* distance : {"1e-3", "1e-5", "1e-7", "1e-8", "2e-9", "1e-9", "1e-11", "1e-13", "1e-15", "1e-20", "1e-28"}) {
        const HNumber angle = turn - HNumber(distance);
        for (const double uncertainty : {0.0, 1e-12, 1e-6, 1e-3}) {
            const QString text = PlotTrace::formatAngle(angle, unit, uncertainty);
            QString digits = text;
            digits.replace(QLatin1Char(','), QLatin1Char('.'));
            const HNumber shown(digits.toLatin1().constData());
            QVERIFY2(!shown.isNan() && shown < turn && !shown.isNegative(), qPrintable(text));
            // Where nothing had to change, nothing did.
            const QString plain = PlotTrace::formatNumber(angle, uncertainty);
            QString plainDigits = plain;
            plainDigits.replace(QLatin1Char(','), QLatin1Char('.'));
            if (HNumber(plainDigits.toLatin1().constData()) < turn)
                QCOMPARE(text, plain);
        }
    }
    QCOMPARE(settings->radixCharacter(), radix);
    for (const char* other : {"0", "0.25", "0.5", "1e-9", "0.123456789"}) {
        QCOMPARE(PlotTrace::formatAngle(HNumber(other), unit, 1e-9), PlotTrace::formatNumber(HNumber(other), 1e-9));
    }
    // The full turn itself is no normalized angle, so it shows as it is.
    QCOMPARE(PlotTrace::formatAngle(turn, unit), PlotTrace::formatNumber(turn));
    if (unit == AngleMode::Degree) {
        QCOMPARE(PlotTrace::formatAngle(turn - HNumber("1e-10"), unit), QStringLiteral("359.9999999999"));
        QCOMPARE(PlotTrace::formatAngle(turn - HNumber("1e-25"), unit), QStringLiteral("359.99999999999999"));
        // Copies keep every digit.
        const HNumber angle = turn - HNumber("1e-25");
        QCOMPARE(HNumber(PlotTrace::copyNumber(angle).toLatin1().constData()), angle);
    }
}

void TestPolarPlot::polar_region_dependencies_and_reuse()
{
    EvaluationScope scope;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.setVariable(QStringLiteral("r"), Quantity(2));
    evaluator.setVariable(QStringLiteral("theta"), Quantity(4));
    evaluator.setExpression(QStringLiteral("shift(a) = a + @theta"));
    evaluator.eval();
    QVERIFY(evaluator.error().isEmpty());
    PlotChain chain;
    const auto set = [&](const char* text) {
        chain.setUp(PlotEquation::parse(QString::fromUtf8(text), evaluator), evaluator);
    };
    const QDeadlineTimer deadline(QDeadlineTimer::Forever);
    set("r < @r and not (r < 1 or r > 3)");
    QVERIFY(chain.usesPolarRadius());
    QVERIFY(!chain.usesPolarAngle());
    auto sample = chain.evaluate(1, 0, deadline);
    QVERIFY(sample && sample->values.first().mantissa < 0);
    QCOMPARE(chain.m_xValues.size(), 1);
    QCOMPARE(chain.m_yValues.size(), 1);
    QVERIFY(chain.m_polarOperands.at(1).value.has_value());
    sample = chain.evaluate(1, 1, deadline);
    QVERIFY(sample && sample->values.first().mantissa < 0);
    QCOMPARE(chain.m_xValues.size(), 1);
    QCOMPARE(chain.m_yValues.size(), 2);
    QCOMPARE(chain.m_polarOperands.at(2).duplicate, 0);
    chain.evaluate(std::numeric_limits<double>::quiet_NaN(), 1, deadline);
    QCOMPARE(chain.m_xValues.size(), 1);

    evaluator.setVariable(QStringLiteral("r"), Quantity(1));
    set("r < @r");
    QCOMPARE(chain.m_xValues.size(), 0);
    sample = chain.evaluate(1, 0, deadline);
    QVERIFY(sample);
    QCOMPARE(sample->values.first().mantissa, 0.0);

    set("shift(θ) < 5");
    QVERIFY(!chain.usesPolarRadius());
    QVERIFY(chain.usesPolarAngle());
    sample = chain.evaluate(1, 0, deadline);
    QVERIFY(sample && sample->values.first().mantissa < 0);
    sample = chain.evaluate(0, 1, deadline);
    QVERIFY(sample && sample->values.first().mantissa > 0);
    QVERIFY(chain.m_xValues.value(1).square.isNan());

    set("r < 2 + sin(theta)");
    QVERIFY(chain.usesPolarRadius() && chain.usesPolarAngle());
    QVERIFY(chain.hasRadialBound());
    const auto peak = chain.radialBoundAt(0.25, deadline);
    QVERIFY(peak);
    QCOMPARE(*peak, 3.0);
    set("r < 2 + sin(theta + r)");
    QVERIFY(!chain.hasRadialBound());

    set("r < 2 + sin(90)");
    const auto radians = chain.evaluate(3, 0, deadline);
    QVERIFY(radians && radians->values.first().mantissa > 0);
    {
        EvaluationScope degrees(AngleMode::Degree);
        const auto degreeValue = chain.evaluate(3, 0, deadline);
        QVERIFY(degreeValue);
        QCOMPARE(degreeValue->values.first().mantissa, 0.0);
    }
}

void TestPolarPlot::ascii_and_unicode_angles_are_the_same()
{
    // Both names, also mixed in one curve, give the same points in every
    // angle unit, and the same interval.
    for (const char angle : {'r', 'd', 'g', 't'}) {
        const double turn = fullTurn(angle);
        QVector<QPointF> ascii;
        QVector<QPointF> unicode;
        QVector<QPointF> mixed;
        PlotParametric::DomainResult asciiDomain;
        PlotParametric::DomainResult unicodeDomain;
        const auto collect = [&](const QString& text, QVector<QPointF>& points, PlotParametric::DomainResult* domain) {
            CurveEvaluation evaluation(text, angle);
            QCOMPARE(evaluation.curve().error, CurveError::None);
            if (domain)
                *domain = evaluation.domain();
            for (int k = 0; k <= 64; ++k)
                points.append(evaluation.point(turn * k / 64));
        };
        collect(QStringLiteral("r = sin(theta) + theta; 0 <= theta <= 2*pi"), ascii, &asciiDomain);
        collect(QStringLiteral("r = sin(θ) + θ; 0 <= θ <= 2*pi"), unicode, &unicodeDomain);
        collect(QStringLiteral("r = sin(θ) + theta; 0 <= theta <= 2*pi"), mixed, nullptr);
        QCOMPARE(ascii, unicode);
        QCOMPARE(mixed, unicode);
        QCOMPARE(asciiDomain.error, DomainError::None);
        QCOMPARE(asciiDomain.domain.upper, unicodeDomain.domain.upper);
    }
    // An explicit variable and implicit products name the angle too.
    CurveEvaluation explicitName(QStringLiteral("r = 2*@theta + @θ"));
    CurveEvaluation product(QStringLiteral("r = 2θ + θ"));
    for (double t : {0.25, 1.0, -2.5})
        QCOMPARE(explicitName.point(t), product.point(t));
}

void TestPolarPlot::default_domain_follows_the_angle_unit_data()
{
    QTest::addColumn<char>("angle");
    QTest::addColumn<double>("upper");
    QTest::addColumn<QString>("text");
    QTest::newRow("radians") << 'r' << 2 * pi << QStringLiteral("0 ≤ θ ≤ 2π");
    QTest::newRow("degrees") << 'd' << 360.0 << QStringLiteral("0 ≤ θ ≤ 360");
    QTest::newRow("gradians") << 'g' << 400.0 << QStringLiteral("0 ≤ θ ≤ 400");
    QTest::newRow("turns") << 't' << 1.0 << QStringLiteral("0 ≤ θ ≤ 1");
    QTest::newRow("revolutions") << 'v' << 1.0 << QStringLiteral("0 ≤ θ ≤ 1");
}

void TestPolarPlot::default_domain_follows_the_angle_unit()
{
    QFETCH(char, angle);
    QFETCH(double, upper);
    QFETCH(QString, text);
    CurveEvaluation evaluation(QStringLiteral("r = cos(3*θ)"), angle);
    const PlotParametric::DomainResult result = evaluation.domain();
    QCOMPARE(result.error, DomainError::None);
    QCOMPARE(result.domain.lower, 0.0);
    QCOMPARE(result.domain.upper, upper);
    QVERIFY(result.domain.lowerIncluded && result.domain.upperIncluded);
    QCOMPARE(PlotParametric::fullTurnText(angle, evaluation.curve().parameter()), text);
}

void TestPolarPlot::domain_bounds_are_calculated_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<char>("angle");
    QTest::addColumn<double>("lower");
    QTest::addColumn<double>("upper");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    QTest::newRow("negative") << QStringLiteral("r = θ; -2*pi <= θ <= 2*pi") << 'r' << -2 * pi << 2 * pi << true << true;
    QTest::newRow("many turns") << QStringLiteral("r = θ; 0 <= θ <= 20*pi") << 'r' << 0.0 << 20 * pi << true << true;
    QTest::newRow("open") << QStringLiteral("r = 2; 0 < θ < pi") << 'r' << 0.0 << pi << false << false;
    QTest::newRow("single point") << QStringLiteral("r = 2; pi/2 <= θ <= pi/2") << 'r' << pi / 2 << pi / 2 << true
                                  << true;
    QTest::newRow("descending") << QStringLiteral("r = θ; 4*pi > θ >= 0") << 'r' << 0.0 << 4 * pi << true << false;
    QTest::newRow("unicode") << QStringLiteral("r = θ; 0 ≤ θ ≤ 4π") << 'r' << 0.0 << 4 * pi << true << true;
    // Explicit bounds keep their values in every angle unit, and functions
    // of angles follow it.
    QTest::newRow("degrees keep numbers") << QStringLiteral("r = θ; 0 <= θ <= 2*pi") << 'd' << 0.0 << 2 * pi << true
                                          << true;
    QTest::newRow("degrees for angles") << QStringLiteral("r = θ; 0 <= θ <= arcsin(1)") << 'd' << 0.0 << 90.0 << true
                                        << true;
    QTest::newRow("gradians for angles") << QStringLiteral("r = θ; 0 <= θ <= arccos(-1)") << 'g' << 0.0 << 200.0
                                         << true << true;
    QTest::newRow("turns for angles") << QStringLiteral("r = θ; 0 <= θ <= arccos(-1)") << 't' << 0.0 << 0.5 << true
                                      << true;
}

void TestPolarPlot::domain_bounds_are_calculated()
{
    QFETCH(QString, text);
    QFETCH(char, angle);
    QFETCH(double, lower);
    QFETCH(double, upper);
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    CurveEvaluation evaluation(text, angle);
    const PlotParametric::DomainResult result = evaluation.domain();
    QCOMPARE(result.error, DomainError::None);
    QVERIFY2(qAbs(result.domain.lower - lower) <= 1e-15 * qMax(1.0, qAbs(lower)),
             qPrintable(QString::number(result.domain.lower, 'g', 17)));
    QVERIFY2(qAbs(result.domain.upper - upper) <= 1e-15 * qMax(1.0, qAbs(upper)),
             qPrintable(QString::number(result.domain.upper, 'g', 17)));
    QCOMPARE(result.domain.lowerIncluded, lowerIncluded);
    QCOMPARE(result.domain.upperIncluded, upperIncluded);
}

void TestPolarPlot::domain_bounds_are_checked_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<PlotParametric::DomainError>("error");
    QTest::newRow("reversed") << QStringLiteral("r = θ; 5 <= θ <= 0") << DomainError::Reversed;
    QTest::newRow("empty open point") << QStringLiteral("r = 2; pi/2 < θ <= pi/2") << DomainError::Empty;
    QTest::newRow("empty open") << QStringLiteral("r = 2; 0 < θ < 0") << DomainError::Empty;
    QTest::newRow("infinity") << QStringLiteral("r = θ; 0 <= θ <= inf") << DomainError::Calculation;
    QTest::newRow("past the doubles") << QStringLiteral("r = θ; 0 <= θ <= 1e400") << DomainError::NotFinite;
    QTest::newRow("complex") << QStringLiteral("r = θ; 0 <= θ <= sqrt(-1)") << DomainError::Calculation;
    QTest::newRow("unit") << QStringLiteral("r = θ; 0 <= θ <= 1 [meter]") << DomainError::NotFinite;
    QTest::newRow("unknown name") << QStringLiteral("r = θ; 0 <= θ <= nothere") << DomainError::Calculation;
}

void TestPolarPlot::domain_bounds_are_checked()
{
    QFETCH(QString, text);
    QFETCH(PlotParametric::DomainError, error);
    CurveEvaluation evaluation(text);
    QCOMPARE(evaluation.curve().error, CurveError::None);
    QCOMPARE(evaluation.domain().error, error);
}

void TestPolarPlot::angle_is_local_to_the_curve()
{
    EvaluationScope scope;
    Evaluator source(plotFunctions());
    source.initializeBuiltInVariables();
    source.setVariable(theta, Quantity(5));
    source.setVariable(QStringLiteral("theta"), Quantity(7));
    source.setVariable(QStringLiteral("a"), Quantity(3));
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    for (const QString& text : {QStringLiteral("r = a*θ"), QStringLiteral("r = a*theta"), QStringLiteral("r = 3θ"),
                                QStringLiteral("r = 3theta"), QStringLiteral("r = a*@θ")}) {
        const PlotEquation equation = PlotEquation::parse(text, source);
        QCOMPARE(equation.parametric.error, CurveError::None);
        PlotParametricCurve curve(plotFunctions());
        curve.setUp(equation.parametric, source, 'r');
        for (double angle : {0.5, -2.0}) {
            const auto sample = curve.evaluate(angle, QDeadlineTimer(QDeadlineTimer::Forever));
            QVERIFY(sample);
            QVERIFY2(sample->error.isEmpty(), qPrintable(sample->error));
            // θ and theta are the angle, never the variables of the same
            // names, and a keeps its value.
            QCOMPARE(sample->x, 3 * angle * std::cos(angle));
            QCOMPARE(sample->y, 3 * angle * std::sin(angle));
        }
    }
    // The bounds see the variables, but not the angle.
    const PlotEquation bounded = PlotEquation::parse(QStringLiteral("r = 1; 0 <= θ <= a"), source);
    QCOMPARE(bounded.parametric.domain(source, 'r').domain.upper, 3.0);
    // Evaluation never changes the variables.
    QCOMPARE(source.getVariable(theta).value(), Quantity(5));
    QCOMPARE(source.getVariable(QStringLiteral("theta")).value(), Quantity(7));
    QCOMPARE(source.getVariable(QStringLiteral("a")).value(), Quantity(3));
    QVERIFY(!source.hasVariable(QStringLiteral("r")));
}

void TestPolarPlot::polar_and_parametric_curves_keep_their_own_parameters()
{
    EvaluationScope scope;
    Evaluator source(plotFunctions());
    source.initializeBuiltInVariables();
    const PlotEquation polar = PlotEquation::parse(QStringLiteral("r = 2*θ"), source);
    const PlotEquation pair = PlotEquation::parse(QStringLiteral("(t; 3*t)"), source);
    const PlotEquation other = PlotEquation::parse(QStringLiteral("r = 1 + θ"), source);
    PlotParametricCurve polarCurve(plotFunctions());
    PlotParametricCurve pairCurve(plotFunctions());
    PlotParametricCurve otherCurve(plotFunctions());
    polarCurve.setUp(polar.parametric, source, 'r');
    pairCurve.setUp(pair.parametric, source, 'r');
    otherCurve.setUp(other.parametric, source, 'r');
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    const QDeadlineTimer noLimit(QDeadlineTimer::Forever);
    // Interleaved evaluations do not see each other's parameters.
    for (int round = 0; round < 3; ++round) {
        const auto p = polarCurve.evaluate(1, noLimit);
        const auto q = pairCurve.evaluate(4, noLimit);
        const auto o = otherCurve.evaluate(0, noLimit);
        QVERIFY(p && q && o);
        QCOMPARE(p->x, 2 * std::cos(1.0));
        QCOMPARE(q->x, 4.0);
        QCOMPARE(q->y, 12.0);
        QCOMPARE(o->x, 1.0);
        QCOMPARE(o->y, 0.0);
    }
    // The plots set up one evaluator for each row in turn, of any kind.
    PlotParametricCurve shared(plotFunctions());
    shared.setUp(pair.parametric, source, 'r');
    QCOMPARE(shared.evaluate(2, noLimit)->y, 6.0);
    shared.setUp(polar.parametric, source, 'r');
    QCOMPARE(shared.expressionCount(), 1);
    QCOMPARE(shared.evaluate(pi / 2, noLimit)->y, pi);
    shared.setUp(pair.parametric, source, 'r');
    QCOMPARE(shared.expressionCount(), 2);
    QCOMPARE(shared.evaluate(2, noLimit)->y, 6.0);
}

void TestPolarPlot::radius_is_no_variable()
{
    // A global variable r changes nothing about r = f(θ): r is the radius,
    // and the curve cannot use the variable.
    Evaluator source(plotFunctions());
    source.initializeBuiltInVariables();
    source.setVariable(QStringLiteral("r"), Quantity(3));
    const PlotEquation circle = PlotEquation::parse(QStringLiteral("r = 2"), source);
    QCOMPARE(circle.kind, Kind::Polar);
    QCOMPARE(circle.parametric.error, CurveError::None);
    QCOMPARE(PlotEquation::parse(QStringLiteral("r = r"), source).parametric.error, CurveError::UsesRadius);
    QCOMPARE(PlotEquation::parse(QStringLiteral("r = 1; 0 <= θ <= r"), source).parametric.error,
             CurveError::UsesRadius);
    // Other expressions use the variable as usual.
    QCOMPARE(PlotEquation::parse(QStringLiteral("x^2 + y^2 = r^2"), source).kind, Kind::Implicit);
    QCOMPARE(source.getVariable(QStringLiteral("r")).value(), Quantity(3));
}

void TestPolarPlot::directions_follow_the_angle_unit_data()
{
    QTest::addColumn<char>("angle");
    QTest::newRow("radians") << 'r';
    QTest::newRow("degrees") << 'd';
    QTest::newRow("gradians") << 'g';
    QTest::newRow("turns") << 't';
    QTest::newRow("revolutions") << 'v';
}

void TestPolarPlot::directions_follow_the_angle_unit()
{
    QFETCH(char, angle);
    const double turn = fullTurn(angle);
    const double quarter = turn / 4;
    // 0 along +X, counterclockwise for positive angles, clockwise for
    // negative ones, exact at whole quarter turns except in radians.
    const double exactness = angle == 'r' ? 1e-15 : 0;
    const QList<std::pair<double, QPointF>> directions{
        {0, {1, 0}}, {quarter, {0, 1}}, {2 * quarter, {-1, 0}}, {3 * quarter, {0, -1}}, {turn, {1, 0}},
        {-quarter, {0, -1}}, {-2 * quarter, {-1, 0}}, {5 * quarter, {0, 1}}, {-7 * quarter, {0, 1}},
        {1000 * turn + quarter, {0, 1}}};
    for (const auto& [value, expected] : directions) {
        const auto [cosine, sine] = PlotPolar::cosSin(value, angle);
        QVERIFY2(std::abs(cosine - expected.x()) <= exactness * 1000 && std::abs(sine - expected.y()) <= exactness * 1000,
                 qPrintable(QStringLiteral("%1: (%2, %3)").arg(value).arg(cosine, 0, 'g', 17).arg(sine, 0, 'g', 17)));
        // No negative zeros, which a logarithmic axis would not tell apart.
        if (angle != 'r') {
            QVERIFY(!(cosine == 0 && std::signbit(cosine)));
            QVERIFY(!(sine == 0 && std::signbit(sine)));
        }
    }
    // Between quarter turns, the same direction as in radians.
    for (int k = -50; k <= 50; ++k) {
        const double fraction = k / 17.0;
        const auto [cosine, sine] = PlotPolar::cosSin(fraction * turn, angle);
        QVERIFY(std::abs(cosine - std::cos(2 * pi * fraction)) < 1e-14);
        QVERIFY(std::abs(sine - std::sin(2 * pi * fraction)) < 1e-14);
    }
    // A negative radius points the other way, and an infinite one along an
    // axis keeps the other coordinate at 0.
    QCOMPARE(PlotPolar::pointAt(-2, 0, angle), QPointF(-2, 0));
    if (angle != 'r') {
        QCOMPARE(PlotPolar::pointAt(-2, quarter, angle), QPointF(0, -2));
        const QPointF far = PlotPolar::pointAt(std::numeric_limits<double>::infinity(), quarter, angle);
        QVERIFY(far.x() == 0 && std::isinf(far.y()) && far.y() > 0);
    }
    QVERIFY(std::isnan(PlotPolar::cosSin(undefined, angle).first));
    QVERIFY(std::isnan(PlotPolar::cosSin(std::numeric_limits<double>::infinity(), angle).second));

    // The plots give the same points in every unit for the same share of a
    // turn.
    QVector<QPointF> points;
    {
        CurveEvaluation evaluation(QStringLiteral("r = cos(3*θ) + sin(θ)"), angle);
        for (int k = 0; k <= 48; ++k)
            points.append(evaluation.point(turn * k / 48));
    }
    CurveEvaluation radians(QStringLiteral("r = cos(3*θ) + sin(θ)"), 'r');
    for (int k = 0; k <= 48; ++k) {
        const QPointF expected = radians.point(2 * pi * k / 48);
        QVERIFY2(QLineF(points.at(k), expected).length() < 1e-14,
                 qPrintable(QStringLiteral("%1/48 of a turn").arg(k)));
    }
}

void TestPolarPlot::radius_values_and_errors()
{
    {
        CurveEvaluation curve(QStringLiteral("r = -2"));
        const auto sample = curve(0);
        QVERIFY(sample && sample->error.isEmpty() && !sample->invalidExpression);
        QCOMPARE(QPointF(sample->x, sample->y), QPointF(-2, 0));
    }
    {
        CurveEvaluation curve(QStringLiteral("r = 0"));
        const auto sample = curve(1.25);
        QVERIFY(sample);
        QCOMPARE(QPointF(sample->x, sample->y), QPointF(0, 0));
        QVERIFY(!sample->xBelowDoubleRange && !sample->yBelowDoubleRange);
    }
    // No real value leaves a gap, but the expression stays valid, also with
    // complex numbers on.
    for (const bool complex : {false, true}) {
        CurveEvaluation curve(QStringLiteral("r = sqrt(cos(θ))"), 'r', complex);
        const auto inside = curve(0);
        QVERIFY(inside);
        QCOMPARE(inside->x, 1.0);
        const auto outside = curve(pi);
        QVERIFY(outside);
        QVERIFY(std::isnan(outside->x) && std::isnan(outside->y));
        QVERIFY(!outside->invalidExpression);
    }
    {
        CurveEvaluation curve(QStringLiteral("r = 1/θ"));
        const auto pole = curve(0);
        QVERIFY(pole);
        QVERIFY(std::isnan(pole->x));
        QVERIFY(!pole->invalidExpression);
    }
    // Mistakes that no angle can fix.
    for (const QString& text : {QStringLiteral("r = nothere(θ)"), QStringLiteral("r = θ [meter]"),
                                QStringLiteral("r = t"), QStringLiteral("r = sin(θ; 2)")}) {
        CurveEvaluation curve(text);
        QCOMPARE(curve.curve().error, CurveError::None);
        const auto sample = curve(1);
        QVERIFY(sample);
        QVERIFY2(sample->invalidExpression, qPrintable(text));
        QVERIFY(std::isnan(sample->x));
    }
    // A radius above zero too small for a double lies on the side of the
    // angle, also where the radius is below zero.
    {
        CurveEvaluation curve(QStringLiteral("r = exp(-1000)"), 'd');
        const auto east = curve(0);
        QVERIFY(east->xBelowDoubleRange && !east->yBelowDoubleRange);
        const auto north = curve(90);
        QVERIFY(!north->xBelowDoubleRange && north->yBelowDoubleRange);
        const auto west = curve(180);
        QVERIFY(!west->xBelowDoubleRange && !west->yBelowDoubleRange);
        const auto northeast = curve(45);
        QVERIFY(northeast->xBelowDoubleRange && northeast->yBelowDoubleRange);
    }
    {
        CurveEvaluation curve(QStringLiteral("r = -exp(-1000)"), 'd');
        const auto west = curve(180);
        QVERIFY(west->xBelowDoubleRange && !west->yBelowDoubleRange);
    }
    // A radius past the doubles is a point far past the view.
    {
        CurveEvaluation curve(QStringLiteral("r = exp(1000)"), 'd');
        const auto east = curve(0);
        QVERIFY(std::isinf(east->x) && east->x > 0);
        QCOMPARE(east->y, 0.0);
    }
}

void TestPolarPlot::radius_is_evaluated_once_per_angle()
{
    CurveEvaluation polar(QStringLiteral("r = 1 + cos(θ)"));
    CurveEvaluation pair(QStringLiteral("((1 + cos(t))*cos(t); (1 + cos(t))*sin(t))"));
    QCOMPARE(polar.expressionCount(), 1);
    QCOMPARE(pair.expressionCount(), 2);
}

void TestPolarPlot::basic_geometry()
{
    QFETCH(int, index);
    const PolarCase& entry = basicCases().at(index);
    CurveEvaluation evaluation(entry.text);
    QCOMPARE(evaluation.curve().error, CurveError::None);
    const auto domain = evaluation.domain();
    QCOMPARE(domain.error, DomainError::None);
    const PlotSampler::Viewport view = viewport(entry.range);
    const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
    QVERIFY(contourMatchesSamples(result));
    QVERIFY(!result.limited && !result.precisionLimited);
    // Each of these is a circle through its samples.
    const QPointF center = QPointF(0, 0) + (entry.radius(0) == entry.radius(1) ? QPointF(0, 0)
                                                : QPointF(entry.radius(0) / 2, entry.radius(pi / 2) / 2));
    const double radius = entry.radius(0) == entry.radius(1) ? std::abs(entry.radius(0))
                                                             : std::hypot(center.x(), center.y());
    for (const auto& s : result.samples) {
        QVERIFY2(std::abs(QLineF(s.point, center).length() - radius) < 1e-12,
                 qPrintable(QString::number(s.t, 'g', 17)));
    }
    // The lines stay within the tolerance of the circle all along, not only
    // at the samples, and of the curve between their ends.
    const double off = circleStray(view, result, center, radius);
    QVERIFY2(off <= ParametricPlotSampler::tolerance + 1e-6, qPrintable(QString::number(off)));
    const Stray worst = stray(view, result, polarPoint(entry.radius));
    QVERIFY2(worst.pixels <= 0.75, qPrintable(QString::number(worst.pixels) + QStringLiteral(": ") + worst.where));
    const double covered = coverage(view, result, densePoints(view, polarPoint(entry.radius), 0, 2 * pi));
    QVERIFY2(covered >= 0.999, qPrintable(QString::number(covered)));
    // One full turn: one polyline, from the start back to it, or around a
    // circle through the origin twice for r = cos(θ) and r = sin(θ).
    QCOMPARE(polylines(result.curve).size(), qsizetype(1));
    QVERIFY(result.start && result.end);
    QVERIFY(QLineF(result.start->point, result.end->point).length() < 1e-12);
}

void TestPolarPlot::circles_on_other_views_data()
{
    QTest::addColumn<PlotRange>("range");
    QTest::addColumn<QSize>("size");
    QTest::newRow("default") << PlotRange{} << QSize(640, 640);
    QTest::newRow("unequal scales") << PlotRange{-3, 3, -1.5, 1.5} << QSize(640, 640);
    QTest::newRow("unequal tall") << PlotRange{-2, 2, -6, 6} << QSize(640, 480);
    QTest::newRow("portrait") << PlotRange{-2, 2, -4, 4} << QSize(320, 640);
    QTest::newRow("landscape") << PlotRange{-4, 4, -2, 2} << QSize(800, 400);
    QTest::newRow("partly clipped") << PlotRange{1, 3, -1, 1} << QSize(640, 640);
    QTest::newRow("close") << PlotRange{1.999, 2.001, -0.001, 0.001} << QSize(640, 640);
    QTest::newRow("extreme close") << PlotRange{2 - 1e-9, 2 + 1e-9, -1e-9, 1e-9} << QSize(640, 640);
    QTest::newRow("far") << PlotRange{-1e6, 1e6, -1e6, 1e6} << QSize(640, 640);
}

void TestPolarPlot::circles_on_other_views()
{
    QFETCH(PlotRange, range);
    QFETCH(QSize, size);
    CurveEvaluation evaluation(QStringLiteral("r = -2"));
    const PlotSampler::Viewport view = viewport(range, size.width(), size.height());
    const Result result = sample(view, evaluation.domain().domain, [&](double t) { return evaluation.point(t); });
    QVERIFY(!result.limited && !result.precisionLimited);
    const double off = circleStray(view, result, {0, 0}, 2);
    QVERIFY2(off <= ParametricPlotSampler::tolerance + 1e-6, qPrintable(QString::number(off)));
    const PointFunction exact = polarPoint([](double) { return -2.0; });
    const double covered = coverage(view, result, densePoints(view, exact, 0, 2 * pi));
    QVERIFY2(covered >= 0.999, qPrintable(QString::number(covered)));
}

void TestPolarPlot::zero_radius_is_a_point()
{
    CurveEvaluation evaluation(QStringLiteral("r = 0"));
    const PlotSampler::Viewport view = viewport({-2, 2, -2, 2});
    const Result result = sample(view, evaluation.domain().domain, [&](double t) { return evaluation.point(t); });
    // A single place: every point of the curve is the origin, drawn as one
    // polyline whose lines have no length, which shows as a dot.
    QVERIFY(!result.curve.isEmpty());
    for (const QPointF& point : result.curve)
        QVERIFY(!defined(point) || point == QPointF(0, 0));
    QCOMPARE(polylines(result.curve).size(), qsizetype(1));
    QVERIFY(result.start && result.end);
    QCOMPARE(result.start->point, QPointF(0, 0));
    QVERIFY(!result.limited);
    // A single angle gives a single sample.
    CurveEvaluation single(QStringLiteral("r = 2; pi/2 <= θ <= pi/2"));
    const auto domain = single.domain();
    QCOMPARE(domain.error, DomainError::None);
    const Result point = sample(view, domain.domain, [&](double t) { return single.point(t); });
    QCOMPARE(point.evaluations, qsizetype(1));
    QCOMPARE(polylines(point.curve).size(), qsizetype(1));
    QCOMPARE(polylines(point.curve).first().size(), qsizetype(1));
    QVERIFY(QLineF(point.curve.first(), QPointF(0, 2)).length() < 1e-15);
    QVERIFY(point.start && point.end && point.start->included && point.end->included);
}

void TestPolarPlot::shapes_follow_the_curve()
{
    QFETCH(int, index);
    const PolarCase& entry = shapeCases().at(index);
    CurveEvaluation evaluation(entry.text);
    QCOMPARE(evaluation.curve().error, CurveError::None);
    const auto domain = evaluation.domain();
    QCOMPARE(domain.error, DomainError::None);
    const PointFunction exact = polarPoint(entry.radius);
    for (const auto& [range, size] : {std::pair{entry.range, QSize(640, 640)}, std::pair{PlotRange{}, QSize(640, 480)},
                                      std::pair{PlotRange{entry.range.xMin, entry.range.xMax, entry.range.yMin / 2,
                                                          entry.range.yMax / 2},
                                                QSize(640, 640)}}) {
        const PlotSampler::Viewport view = viewport(range, size.width(), size.height());
        const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
        QVERIFY(contourMatchesSamples(result));
        QVERIFY2(!result.limited && !result.precisionLimited, qPrintable(rangeText(range)));
        const Stray worst = stray(view, result, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(rangeText(range) + QStringLiteral(": %1 px, ").arg(worst.pixels)
                                                  + worst.where));
        const double covered
            = coverage(view, result, densePoints(view, exact, domain.domain.first(), domain.domain.last()));
        QVERIFY2(covered >= 0.995, qPrintable(rangeText(range) + QStringLiteral(": %1").arg(covered)));
    }
}

void TestPolarPlot::rose_petals_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("petals");
    QTest::newRow("sin(2θ)") << QStringLiteral("r = sin(2*θ)") << 4;
    QTest::newRow("cos(3θ)") << QStringLiteral("r = cos(3*θ)") << 3;
    QTest::newRow("sin(4θ)") << QStringLiteral("r = sin(4*θ)") << 8;
    QTest::newRow("cos(5θ)") << QStringLiteral("r = cos(5*θ)") << 5;
    QTest::newRow("sin(10θ)") << QStringLiteral("r = sin(10*θ)") << 20;
}

void TestPolarPlot::rose_petals()
{
    QFETCH(QString, text);
    QFETCH(int, petals);
    CurveEvaluation evaluation(text);
    const PlotSampler::Viewport view = viewport({-1.25, 1.25, -1.25, 1.25});
    const Result result = sample(view, evaluation.domain().domain, [&](double t) { return evaluation.point(t); });
    QCOMPARE(petalTips(result.curve), petals);
    // The tips reach the radius 1, and the lines pass the origin between
    // them, at least once for each petal.
    double farthest = 0;
    for (const auto& s : result.samples)
        farthest = qMax(farthest, std::hypot(s.point.x(), s.point.y()));
    int crossings = 0;
    bool near = false;
    for (const DrawnLine& line : drawnLines(result)) {
        const bool close = distanceToSegment({0, 0}, line.line.p1(), line.line.p2()) < 1e-3;
        crossings += close && !near;
        near = close;
    }
    QVERIFY2(farthest > 1 - 1e-4 && farthest <= 1 + 1e-12, qPrintable(QString::number(farthest, 'g', 17)));
    QVERIFY2(crossings >= petals, qPrintable(QString::number(crossings)));
    // The petals are alike: mirrored across the X axis.
    for (const auto& s : result.samples) {
        const QPointF mirrored = evaluation.point(-s.t);
        const bool same = QLineF(mirrored, QPointF(s.point.x(), -s.point.y())).length() < 1e-12
            || QLineF(mirrored, QPointF(-s.point.x(), s.point.y())).length() < 1e-12;
        QVERIFY2(same, qPrintable(QString::number(s.t, 'g', 17)));
    }
}

void TestPolarPlot::cardioids_and_limacons()
{
    struct Expected {
        QString text;
        QPointF farthest;
        // Where the curve has its point closest to the origin.
        QPointF nearest;
        // A point of an inner loop, or none.
        std::optional<QPointF> loop;
    };
    const QList<Expected> cases{
        {QStringLiteral("r = 1 + cos(θ)"), {2, 0}, {0, 0}, {}},
        {QStringLiteral("r = 1 - cos(θ)"), {-2, 0}, {0, 0}, {}},
        {QStringLiteral("r = 1 + sin(θ)"), {0, 2}, {0, 0}, {}},
        {QStringLiteral("r = 1 - sin(θ)"), {0, -2}, {0, 0}, {}},
        // The inner loop has r < 0 and reaches (1, 0) at θ = π.
        {QStringLiteral("r = 1 + 2*cos(θ)"), {3, 0}, {0, 0}, QPointF(1, 0)},
        {QStringLiteral("r = 2 + cos(θ)"), {3, 0}, {-1, 0}, {}},
        {QStringLiteral("r = 3 + cos(θ)"), {4, 0}, {-2, 0}, {}},
    };
    for (const Expected& expected : cases) {
        CurveEvaluation evaluation(expected.text);
        const PlotSampler::Viewport view = viewport({-4.5, 4.5, -4.5, 4.5});
        const Result result = sample(view, evaluation.domain().domain, [&](double t) { return evaluation.point(t); });
        QPointF farthest;
        QPointF nearest(1e9, 1e9);
        bool loop = false;
        for (const auto& s : result.samples) {
            if (std::hypot(s.point.x(), s.point.y()) > std::hypot(farthest.x(), farthest.y()))
                farthest = s.point;
            if (std::hypot(s.point.x(), s.point.y()) < std::hypot(nearest.x(), nearest.y()))
                nearest = s.point;
            loop = loop || (expected.loop && QLineF(s.point, *expected.loop).length() < 0.05);
        }
        // Within the spacing of the samples there.
        QVERIFY2(QLineF(farthest, expected.farthest).length() < 0.05, qPrintable(expected.text));
        QVERIFY2(QLineF(nearest, expected.nearest).length() < 0.05, qPrintable(expected.text));
        QCOMPARE(loop, expected.loop.has_value());
        // A cusp or a loop through the origin is no break: one polyline.
        QCOMPARE(polylines(result.curve).size(), qsizetype(1));
    }
}

void TestPolarPlot::spirals_turn_with_the_angle()
{
    // Direction follows the angle, never the radius: also where the radius
    // is below zero, the point turns counterclockwise as θ grows.
    for (const QString& text : {QStringLiteral("r = θ; 0 <= θ <= 6*pi"), QStringLiteral("r = θ; -2*pi <= θ <= 2*pi"),
                                QStringLiteral("r = -2"), QStringLiteral("r = exp(0.1*θ); -4*pi <= θ <= 4*pi"),
                                QStringLiteral("r = -θ; 0 <= θ <= 4*pi")}) {
        CurveEvaluation evaluation(text);
        const PlotSampler::Viewport view = viewport({-15, 15, -15, 15});
        const Result result = sample(view, evaluation.domain().domain, [&](double t) { return evaluation.point(t); });
        const QString problem = turnsCounterclockwise(result, 1e-6);
        QVERIFY2(problem.isEmpty(), qPrintable(text + QStringLiteral(": ") + problem));
        // The samples, and so the arrows along them, follow θ.
        for (qsizetype i = 1; i < result.samples.size(); ++i)
            QVERIFY(result.samples.at(i).t > result.samples.at(i - 1).t);
    }
    // r = θ for θ below zero lies on the other side of the origin.
    CurveEvaluation twoSided(QStringLiteral("r = θ; -2*pi <= θ <= 2*pi"));
    QVERIFY(QLineF(twoSided.point(-pi / 2), QPointF(0, pi / 2)).length() < 1e-12);
    QVERIFY(QLineF(twoSided.point(pi / 2), QPointF(0, pi / 2)).length() < 1e-12);
    // r = 1/θ runs off to the right along y = 1 as θ gets close to 0. Its
    // open start has no limit, so it gets no marker, as for the same curve
    // as a pair.
    CurveEvaluation hyperbolic(QStringLiteral("r = 1/θ; 0 < θ <= 8*pi"));
    const Result result = sample(viewport({-1, 3, -0.5, 1.5}), hyperbolic.domain().domain,
                                 [&](double t) { return hyperbolic.point(t); });
    QVERIFY(!result.start);
    const QPointF early = hyperbolic.point(1e-6);
    QVERIFY(early.x() > 1e5 && std::abs(early.y() - 1) < 1e-6);
    QVERIFY(result.end && result.end->included);
    QVERIFY(QLineF(result.end->point, QPointF(1 / (8 * pi), 0)).length() < 1e-12);
}

void TestPolarPlot::restricted_domains()
{
    const PlotSampler::Viewport view = viewport({-3, 3, -3, 3});
    struct Expected {
        QString text;
        QPointF start;
        bool startIncluded;
        QPointF end;
        bool endIncluded;
        // Where every sample lies.
        std::function<bool(const QPointF&)> inside;
    };
    const QList<Expected> cases{
        {QStringLiteral("r = 2; 0 <= θ <= pi/2"), {2, 0}, true, {0, 2}, true,
         [](const QPointF& p) { return p.x() >= -1e-12 && p.y() >= -1e-12; }},
        {QStringLiteral("r = 2; 0 < θ < pi"), {2, 0}, false, {-2, 0}, false,
         [](const QPointF& p) { return p.y() > 0; }},
        {QStringLiteral("r = 2; -pi <= θ <= 0"), {-2, 0}, true, {2, 0}, true,
         [](const QPointF& p) { return p.y() <= 1e-12; }},
        {QStringLiteral("r = 2; 0 <= θ <= 4*pi"), {2, 0}, true, {2, 0}, true, [](const QPointF&) { return true; }},
        {QStringLiteral("r = -2; 0 <= θ <= pi/2"), {-2, 0}, true, {0, -2}, true,
         [](const QPointF& p) { return p.x() <= 1e-12 && p.y() <= 1e-12; }},
    };
    for (const Expected& expected : cases) {
        CurveEvaluation evaluation(expected.text);
        const auto domain = evaluation.domain();
        QCOMPARE(domain.error, DomainError::None);
        const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
        QVERIFY2(result.start && result.end, qPrintable(expected.text));
        QVERIFY2(QLineF(result.start->point, expected.start).length() < 1e-12, qPrintable(expected.text));
        QVERIFY2(QLineF(result.end->point, expected.end).length() < 1e-12, qPrintable(expected.text));
        QCOMPARE(result.start->included, expected.startIncluded);
        QCOMPARE(result.end->included, expected.endIncluded);
        for (const auto& s : result.samples)
            QVERIFY2(expected.inside(s.point), qPrintable(expected.text));
        QCOMPARE(polylines(result.curve).size(), qsizetype(1));
        QVERIFY2(turnsCounterclockwise(result, 1).isEmpty(), qPrintable(expected.text));
        const double off = circleStray(view, result, {0, 0}, 2);
        QVERIFY(off <= ParametricPlotSampler::tolerance + 1e-6);
    }
    // An open end is never evaluated.
    CurveEvaluation open(QStringLiteral("r = 2; 0 < θ < pi"));
    QVector<double> evaluated;
    sample(view, open.domain().domain, [&](double t) {
        evaluated.append(t);
        return open.point(t);
    });
    QVERIFY(!evaluated.contains(0.0));
    QVERIFY(std::all_of(evaluated.cbegin(), evaluated.cend(), [](double t) { return t > 0 && t < pi; }));
}

void TestPolarPlot::discontinuities_have_no_false_lines()
{
    QFETCH(int, index);
    const PolarCase& entry = discontinuousCases().at(index);
    CurveEvaluation evaluation(entry.text);
    QCOMPARE(evaluation.curve().error, CurveError::None);
    const auto domain = evaluation.domain();
    QCOMPARE(domain.error, DomainError::None);
    const PointFunction exact = polarPoint(entry.radius);
    for (const PlotRange& range : {entry.range, PlotRange{entry.range.xMin / 4, entry.range.xMax / 4,
                                                          entry.range.yMin / 4, entry.range.yMax / 4}}) {
        const PlotSampler::Viewport view = viewport(range);
        const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
        QVERIFY(contourMatchesSamples(result));
        // No line crosses a pole, a jump or angles without a point: each one
        // follows the curve between its ends, on screen.
        const Stray worst = stray(view, result, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(rangeText(range) + QStringLiteral(": %1 px, ").arg(worst.pixels)
                                                  + worst.where));
        QVERIFY2(limitsReported(view, result), qPrintable(rangeText(range)));
        // The curve shows where it has points.
        const double covered
            = coverage(view, result, densePoints(view, exact, domain.domain.first(), domain.domain.last()));
        QVERIFY2(covered >= 0.98 || result.limited, qPrintable(rangeText(range) + QStringLiteral(": %1").arg(covered)));
    }
}

void TestPolarPlot::extreme_oscillation_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<double>("lower");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<double>("upper");
    QTest::addColumn<int>("shape");
    QTest::newRow("sin(100θ)") << QStringLiteral("r = sin(100*θ)") << 0.0 << true << 2 * pi << 0;
    QTest::newRow("cos(1024θ)") << QStringLiteral("r = cos(1024*θ)") << 0.0 << true << 2 * pi << 1;
    QTest::newRow("sin(4096θ)") << QStringLiteral("r = sin(4096*θ)") << 0.0 << true << 2 * pi << 2;
    QTest::newRow("sin(1/θ)") << QStringLiteral("r = sin(1/θ); 0 < θ <= 1") << 0.0 << false << 1.0 << 3;
    QTest::newRow("cos(1/θ^2)") << QStringLiteral("r = cos(1/θ^2); 0 < θ <= 1") << 0.0 << false << 1.0 << 4;
    QTest::newRow("θ sin(1/θ)") << QStringLiteral("r = θ*sin(1/θ); 0 < θ <= 1") << 0.0 << false << 1.0 << 5;
}

void TestPolarPlot::extreme_oscillation()
{
    QFETCH(QString, text);
    QFETCH(double, lower);
    QFETCH(bool, lowerIncluded);
    QFETCH(double, upper);
    QFETCH(int, shape);
    const std::function<double(double)> shapes[] = {
        [](double t) { return std::sin(100 * t); },     [](double t) { return std::cos(1024 * t); },
        [](double t) { return std::sin(4096 * t); },    [](double t) { return std::sin(1 / t); },
        [](double t) { return std::cos(1 / (t * t)); }, [](double t) { return t * std::sin(1 / t); },
    };
    const std::function<double(double)>& radius = shapes[shape];
    const PointFunction exact = polarPoint(radius);
    CurveEvaluation evaluation(text);
    const auto domain = evaluation.domain();
    QCOMPARE(domain.error, DomainError::None);
    QCOMPARE(domain.domain.lower, lower);
    QCOMPARE(domain.domain.upper, upper);
    QCOMPARE(domain.domain.lowerIncluded, lowerIncluded);
    // The plots evaluate the curve with a small budget as with exact doubles.
    {
        const PlotSampler::Viewport view = viewport({-1.25, 1.25, -1.25, 1.25});
        const ParametricPlotSampler::Limits limit{256, 4096, 64, 0};
        const Result plots = sample(view, domain.domain, [&](double t) { return evaluation.point(t); }, limit);
        const Result doubles = sample(view, domain.domain, exact, limit);
        QCOMPARE(plots.evaluations, doubles.evaluations);
        const Stray worst = stray(view, plots, exact);
        QVERIFY2(worst.offCurve <= 0.75, qPrintable(QStringLiteral("%1 px, ").arg(worst.offCurve) + worst.offCurveWhere));
        QVERIFY(limitsReported(view, plots));
    }
    CachedCurve cached(exact);
    // The full budget, deliberately small ones, and a shallow depth, on
    // views that show the turns apart and on one that cannot.
    const ParametricPlotSampler::Limits full;
    const ParametricPlotSampler::Limits fewSamples{256, 4096, 64, 0};
    const ParametricPlotSampler::Limits gridOnly{1024, 1200, 64, 0};
    const ParametricPlotSampler::Limits shallow{1024, 1 << 16, 6, 0};
    const QList<std::pair<PlotRange, QList<ParametricPlotSampler::Limits>>> runs{
        {{-1.25, 1.25, -1.25, 1.25}, {full, fewSamples, gridOnly, shallow}},
        {{0.3, 0.6, 0.1, 0.4}, {full, fewSamples, shallow}},
        {{-10, 10, -10, 10}, {fewSamples, gridOnly}},
    };
    for (const auto& [range, limits] : runs) {
        const PlotSampler::Viewport view = viewport(range);
        for (const ParametricPlotSampler::Limits& limit : limits) {
            const Result result = sample(view, domain.domain, [&](double t) { return cached(t); }, limit);
            const QString label = rangeText(range) + QStringLiteral(" with %1 samples, depth %2")
                                                           .arg(limit.maxSamples).arg(limit.maxDepth);
            QVERIFY(contourMatchesSamples(result));
            QVERIFY(result.evaluations <= qMax<qsizetype>(limit.maxSamples, limit.gridIntervals + 1));
            // Reliable, if not complete: every line lies on the curve
            // between its ends, and what is left out says so. Where the view
            // cannot show the turns apart, as for a rose of thousands of
            // petals in a few pixels, a short line on the curve can still
            // miss a turn that other turns cover.
            const Stray worst = stray(view, result, exact);
            QVERIFY2(worst.offCurve <= 0.75, qPrintable(label + QStringLiteral(": %1 px, ").arg(worst.offCurve)
                                                        + worst.offCurveWhere));
            QVERIFY2(limitsReported(view, result), qPrintable(label));
        }
    }
}

void TestPolarPlot::angle_units_draw_the_same_rose_data()
{
    QTest::addColumn<char>("angle");
    QTest::addColumn<QString>("text");
    QTest::newRow("radians") << 'r' << QStringLiteral("r = cos(3*θ); 0 <= θ <= 2*pi");
    QTest::newRow("degrees") << 'd' << QStringLiteral("r = cos(3*θ); 0 <= θ <= 360");
    QTest::newRow("gradians") << 'g' << QStringLiteral("r = cos(3*θ); 0 <= θ <= 400");
    QTest::newRow("turns") << 't' << QStringLiteral("r = cos(3*θ); 0 <= θ <= 1");
    QTest::newRow("radians, default") << 'r' << QStringLiteral("r = cos(3*θ)");
    QTest::newRow("degrees, default") << 'd' << QStringLiteral("r = cos(3*θ)");
    QTest::newRow("gradians, default") << 'g' << QStringLiteral("r = cos(3*θ)");
    QTest::newRow("turns, default") << 't' << QStringLiteral("r = cos(3*θ)");
}

void TestPolarPlot::angle_units_draw_the_same_rose()
{
    QFETCH(char, angle);
    QFETCH(QString, text);
    CurveEvaluation evaluation(text, angle);
    const auto domain = evaluation.domain();
    QCOMPARE(domain.error, DomainError::None);
    QCOMPARE(domain.domain.upper, fullTurn(angle));
    const PlotSampler::Viewport view = viewport({-1.25, 1.25, -1.25, 1.25});
    const Result result = sample(view, domain.domain, [&](double t) { return evaluation.point(t); });
    QVERIFY(!result.limited);
    // The same three petals as in radians, all along the lines.
    QCOMPARE(petalTips(result.curve), 3);
    const PointFunction exact = inUnit(polarPoint([](double t) { return std::cos(3 * t); }), angle);
    const Stray worst = stray(view, result, exact);
    QVERIFY2(worst.pixels <= 0.75, qPrintable(QStringLiteral("%1 px, ").arg(worst.pixels) + worst.where));
    const double covered = coverage(view, result, densePoints(view, exact, 0, fullTurn(angle)));
    QVERIFY2(covered >= 0.999, qPrintable(QString::number(covered)));
    QVERIFY(result.start && result.end);
    QVERIFY(QLineF(result.start->point, QPointF(1, 0)).length() < 1e-12);
    QVERIFY(QLineF(result.end->point, QPointF(1, 0)).length() < 1e-12);
    // The same number of samples in every unit, within a few.
    CurveEvaluation radians(QStringLiteral("r = cos(3*θ)"), 'r');
    const Result reference = sample(view, radians.domain().domain, [&](double t) { return radians.point(t); });
    QVERIFY2(qAbs(result.evaluations - reference.evaluations) <= reference.evaluations / 20,
             qPrintable(QStringLiteral("%1 and %2").arg(result.evaluations).arg(reference.evaluations)));
}

void TestPolarPlot::polar_matches_parametric_data()
{
    QTest::addColumn<QString>("polar");
    QTest::addColumn<QString>("parametric");
    QTest::addColumn<PlotRange>("range");
    QTest::addColumn<int>("shape");
    QTest::newRow("circle") << QStringLiteral("r = 2") << QStringLiteral("(2*cos(t); 2*sin(t))") << PlotRange{-3, 3, -3, 3}
                            << 0;
    QTest::newRow("cardioid") << QStringLiteral("r = 1 + cos(θ)")
                              << QStringLiteral("((1 + cos(t))*cos(t); (1 + cos(t))*sin(t))") << PlotRange{-1, 3, -2, 2}
                              << 1;
    QTest::newRow("spiral") << QStringLiteral("r = θ; 0 <= θ <= 6*pi")
                            << QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi") << PlotRange{-20, 20, -20, 20}
                            << 2;
    QTest::newRow("rose") << QStringLiteral("r = sin(3*θ)") << QStringLiteral("(sin(3*t)*cos(t); sin(3*t)*sin(t))")
                          << PlotRange{-1.25, 1.25, -1.25, 1.25} << 3;
    QTest::newRow("open spiral") << QStringLiteral("r = 1/θ; 0 < θ <= 8*pi")
                                 << QStringLiteral("(cos(t)/t; sin(t)/t); 0 < t <= 8*pi") << PlotRange{-1, 1, -0.5, 1.5}
                                 << 4;
    QTest::newRow("pole") << QStringLiteral("r = 1/θ; -pi <= θ <= pi")
                          << QStringLiteral("(cos(t)/t; sin(t)/t); -pi <= t <= pi") << PlotRange{-5, 5, -3, 3} << 4;
}

void TestPolarPlot::polar_matches_parametric()
{
    QFETCH(QString, polar);
    QFETCH(QString, parametric);
    QFETCH(PlotRange, range);
    QFETCH(int, shape);
    const std::function<double(double)> shapes[] = {
        [](double) { return 2.0; }, [](double t) { return 1 + std::cos(t); }, [](double t) { return t; },
        [](double t) { return std::sin(3 * t); }, [](double t) { return t == 0 ? undefined : 1 / t; },
    };
    const PointFunction exact = polarPoint(shapes[shape]);
    CurveEvaluation polarCurve(polar);
    CurveEvaluation pairCurve(parametric);
    QCOMPARE(polarCurve.equation().kind, Kind::Polar);
    QCOMPARE(pairCurve.equation().kind, Kind::Parametric);
    // The same interval.
    const auto polarDomain = polarCurve.domain();
    const auto pairDomain = pairCurve.domain();
    QCOMPARE(polarDomain.error, DomainError::None);
    QCOMPARE(polarDomain.domain.lower, pairDomain.domain.lower);
    QCOMPARE(polarDomain.domain.upper, pairDomain.domain.upper);
    QCOMPARE(polarDomain.domain.lowerIncluded, pairDomain.domain.lowerIncluded);
    QCOMPARE(polarDomain.domain.upperIncluded, pairDomain.domain.upperIncluded);
    // The same points, within the precision of doubles.
    const Domain& domain = polarDomain.domain;
    for (int k = 0; k <= 1000; ++k) {
        const double t = domain.first() + (domain.last() - domain.first()) * k / 1000;
        const QPointF a = polarCurve.point(t);
        const QPointF b = pairCurve.point(t);
        QCOMPARE(defined(a), defined(b));
        if (defined(a))
            QVERIFY2(QLineF(a, b).length() <= 1e-13 * qMax(1.0, std::hypot(b.x(), b.y())), qPrintable(QString::number(t)));
    }
    // The same geometry, ends and direction on each view, within the
    // tolerance of the sampler, without the same samples.
    for (const PlotRange& view : {range, PlotRange{range.xMin / 3, range.xMax / 3, range.yMin / 3, range.yMax / 3},
                                  PlotRange{range.xMin, range.xMax, range.yMin / 2, range.yMax / 2}}) {
        const PlotSampler::Viewport port = viewport(view);
        const Result a = sample(port, domain, [&](double t) { return polarCurve.point(t); });
        const Result b = sample(port, domain, [&](double t) { return pairCurve.point(t); });
        QCOMPARE(a.start.has_value(), b.start.has_value());
        QCOMPARE(a.end.has_value(), b.end.has_value());
        if (a.start) {
            QVERIFY(QLineF(a.start->point, b.start->point).length() <= 1e-12 * qMax(1.0, std::hypot(b.start->point.x(), b.start->point.y())));
            QCOMPARE(a.start->included, b.start->included);
        }
        if (a.end) {
            QVERIFY(QLineF(a.end->point, b.end->point).length() <= 1e-12);
            QCOMPARE(a.end->included, b.end->included);
        }
        // Both passes follow the same curve, whose points both evaluate
        // within the precision of doubles, as checked above.
        const Stray worst = stray(port, a, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(rangeText(view) + QStringLiteral(": %1 px, ").arg(worst.pixels)
                                                  + worst.where));
        const Stray back = stray(port, b, exact);
        QVERIFY2(back.pixels <= 0.75, qPrintable(rangeText(view) + QStringLiteral(": %1 px, ").arg(back.pixels)));
        QCOMPARE(a.limited, b.limited);
        QCOMPARE(visibleRuns(port, a.curve), visibleRuns(port, b.curve));
        QVERIFY2(qAbs(a.evaluations - b.evaluations) <= qMax<qsizetype>(64, b.evaluations / 10),
                 qPrintable(QStringLiteral("%1 and %2 samples").arg(a.evaluations).arg(b.evaluations)));
    }
    // Fit Curves gives the same view.
    const std::optional<PlotRange> fitPolar = fitted(polar);
    const std::optional<PlotRange> fitPair = fitted(parametric);
    QVERIFY(fitPolar && fitPair);
    const double scale = qMax(fitPair->width(), fitPair->height());
    for (const auto& [x, y] : {std::pair{fitPolar->xMin, fitPair->xMin}, std::pair{fitPolar->xMax, fitPair->xMax},
                               std::pair{fitPolar->yMin, fitPair->yMin}, std::pair{fitPolar->yMax, fitPair->yMax}}) {
        QVERIFY2(std::abs(x - y) <= 0.01 * scale, qPrintable(rangeText(*fitPolar) + QStringLiteral(" and ")
                                                              + rangeText(*fitPair)));
    }
}

void TestPolarPlot::views_keep_the_curve()
{
    // A cardioid through a series of views: zoom in and out step by step,
    // pan, resize, change the scales, and come back. Each view reuses the
    // values of the views before, and each one draws only lines that
    // follow the curve.
    CurveEvaluation evaluation(QStringLiteral("r = 1 + cos(θ)"));
    const Domain domain = evaluation.domain().domain;
    const PointFunction exact = polarPoint([](double t) { return 1 + std::cos(t); });
    CachedCurve cached([&](double t) { return evaluation.point(t); });
    QList<std::pair<PlotRange, QSize>> views;
    for (int zoom = 0; zoom <= 12; ++zoom) {
        const double half = 3 / std::pow(1.5, zoom);
        views.append({{1.5 - half, 1.5 + half, 1.299 - half, 1.299 + half}, QSize(640, 640)});
    }
    for (int step = 0; step <= 10; ++step)
        views.append({{-3 + 0.3 * step, 3 + 0.3 * step, -3, 3}, QSize(640, 640)});
    views.append({{-3, 3, -3, 3}, QSize(360, 760)});
    views.append({{-3, 3, -3, 3}, QSize(980, 420)});
    views.append({{-3, 3, -1, 1}, QSize(640, 640)});
    views.append({{2 - 1e-7, 2 + 1e-7, -1e-7, 1e-7}, QSize(640, 640)});
    views.append({{-1e6, 1e6, -1e6, 1e6}, QSize(640, 640)});
    views.append({{-3, 3, -3, 3}, QSize(640, 640)});
    QVector<Result> first;
    for (const auto& [range, size] : views) {
        const PlotSampler::Viewport view = viewport(range, size.width(), size.height());
        const Result result = sample(view, domain, [&](double t) { return cached(t); });
        cached.takeEvaluated();
        const QString label = rangeText(range) + QStringLiteral(" at %1x%2").arg(size.width()).arg(size.height());
        QVERIFY2(!result.limited && !result.precisionLimited, qPrintable(label));
        const Stray worst = stray(view, result, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(label + QStringLiteral(": %1 px, ").arg(worst.pixels) + worst.where));
        const double covered = coverage(view, result, densePoints(view, exact, 0, 2 * pi));
        QVERIFY2(covered >= 0.995, qPrintable(label + QStringLiteral(": %1").arg(covered)));
        first.append(result);
    }
    // A warm cache gives the same pass as a cold one, from far fewer
    // evaluations.
    const auto& [range, size] = views.at(5);
    const PlotSampler::Viewport view = viewport(range, size.width(), size.height());
    CachedCurve cold([&](double t) { return evaluation.point(t); });
    const Result coldResult = sample(view, domain, [&](double t) { return cold(t); });
    const qsizetype coldEvaluations = cold.takeEvaluated();
    const Result warmResult = sample(view, domain, [&](double t) { return cold(t); });
    QCOMPARE(cold.takeEvaluated(), qsizetype(0));
    QVERIFY(sameContour(warmResult.curve, coldResult.curve));
    QVERIFY(sameContour(coldResult.curve, first.at(5).curve));
    QVERIFY(coldEvaluations > 0);
}

void TestPolarPlot::interrupted_passes_draw_only_what_they_followed()
{
    CurveEvaluation evaluation(QStringLiteral("r = cos(1024*θ)"));
    const Domain domain = evaluation.domain().domain;
    const PointFunction exact = polarPoint([](double t) { return std::cos(1024 * t); });
    const PlotSampler::Viewport view = viewport({-1.25, 1.25, -1.25, 1.25});
    CachedCurve cached([&](double t) { return evaluation.point(t); });
    for (const qsizetype stop : {qsizetype(500), qsizetype(1025), qsizetype(3000), qsizetype(20000)}) {
        const Result result = sample(view, domain, [&](double t) { return cached(t); }, {}, stop);
        QVERIFY(result.evaluations <= stop);
        QVERIFY(contourMatchesSamples(result));
        const Stray worst = stray(view, result, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(QStringLiteral("after %1: %2 px, ").arg(stop).arg(worst.pixels)
                                                  + worst.where));
        // The end point waits for the end of the grid.
        if (stop <= ParametricPlotSampler::defaultGridIntervals)
            QVERIFY(!result.end);
    }
}

void TestPolarPlot::logarithmic_axes_take_the_transformed_points()
{
    // The axes transform the points of the curve, never the radius or the
    // angle: a circle shows only its quarter with both coordinates above 0,
    // and r = -2 only the quarter where θ is between π and 3π/2.
    const PlotSampler::Viewport view = viewport({-2, 1, -2, 1});
    for (const auto& [text, from, to] : {std::tuple{QStringLiteral("r = 2"), 0.0, pi / 2},
                                         std::tuple{QStringLiteral("r = -2"), pi, 3 * pi / 2}}) {
        CurveEvaluation evaluation(text);
        const auto logPoint = [&](double t) {
            const QPointF point = evaluation.point(t);
            return QPointF(PlotAxis::forward(PlotScale::Log10, point.x()), PlotAxis::forward(PlotScale::Log10, point.y()));
        };
        const Result result = sample(view, evaluation.domain().domain, logPoint);
        for (const auto& s : result.samples) {
            const bool inside = s.t > from && s.t < to;
            QVERIFY2(defined(s.point) == inside, qPrintable(text + QStringLiteral(" at %1").arg(s.t, 0, 'g', 17)));
        }
        QCOMPARE(visibleRuns(view, result.curve), 1);
        // The lines follow the transformed arc.
        const Stray worst = stray(view, result, logPoint);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(text + QStringLiteral(": %1 px, ").arg(worst.pixels) + worst.where));
    }
}

void TestPolarPlot::fit_uses_the_points_of_the_curve_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<char>("angle");
    QTest::addColumn<QList<double>>("expected");
    QTest::addColumn<double>("tolerance");
    const double pole = std::numeric_limits<double>::quiet_NaN();
    const auto add = [](const char* name, const char* text, char angle, const QList<double>& expected,
                        double tolerance = 0.03) {
        QTest::newRow(name) << QString::fromUtf8(text) << angle << expected << tolerance;
    };
    // Bounds of the points, 5% wider on each side: never the radius or the
    // interval of θ.
    add("circle", "r = 2", 'r', {-2.2, 2.2, -2.2, 2.2});
    add("negative circle", "r = -2", 'r', {-2.2, 2.2, -2.2, 2.2});
    add("circle in degrees", "r = 2", 'd', {-2.2, 2.2, -2.2, 2.2});
    add("circle in turns", "r = 2", 't', {-2.2, 2.2, -2.2, 2.2});
    add("cos circle", "r = cos(θ)", 'r', {-0.05, 1.05, -0.55, 0.55});
    add("cardioid", "r = 1 + cos(θ)", 'r', {-0.25 - 0.1125, 2 + 0.1125, -1.299 - 0.13, 1.299 + 0.13}, 0.02);
    add("quarter arc", "r = 2; 0 <= θ <= pi/2", 'r', {-0.1, 2.1, -0.1, 2.1});
    add("arc in degrees", "r = 2; 0 <= θ <= 90", 'd', {-0.1, 2.1, -0.1, 2.1});
    add("point", "r = 0", 'r', {-0.5, 0.5, -0.5, 0.5});
    add("single angle", "r = 2; pi/2 <= θ <= pi/2", 'r', {-0.5, 0.5, 1.5, 2.5});
    // The petals of sin(2θ) reach 4/(3√3) along each axis.
    const double petal = 4 / (3 * std::sqrt(3.0));
    add("rose", "r = sin(2*θ)", 'r', {-1.1 * petal, 1.1 * petal, -1.1 * petal, 1.1 * petal}, 0.01);
    add("pole", "r = 1/θ; 0 < θ <= 2*pi", 'r', {pole, pole, pole, pole});
}

void TestPolarPlot::fit_uses_the_points_of_the_curve()
{
    QFETCH(QString, text);
    QFETCH(char, angle);
    QFETCH(QList<double>, expected);
    QFETCH(double, tolerance);
    const std::optional<PlotRange> result = fitted(text, {20, 24, 25, 29}, angle);
    QVERIFY(result);
    const QList<double> actual{result->xMin, result->xMax, result->yMin, result->yMax};
    for (qsizetype i = 0; i < actual.size(); ++i) {
        if (std::isfinite(expected.at(i)))
            QVERIFY2(std::abs(actual.at(i) - expected.at(i)) <= tolerance, qPrintable(rangeText(*result)));
    }
    // Near a pole, the extreme values stay out.
    if (std::isnan(expected.at(0)))
        QVERIFY2(result->width() < 40 && result->height() < 40 && result->width() > 0.25, qPrintable(rangeText(*result)));
}

void TestPolarPlot::theta_becomes_unicode_as_typing_goes_on_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("position");
    QTest::addColumn<QString>("expected");
    const auto add = [](const char* name, const char* text, int position, const char* expected) {
        QTest::newRow(name) << QString::fromUtf8(text) << position << QString::fromUtf8(expected);
    };
    add("argument", "r = sin(theta", 13, "r = sin(θ");
    add("alone", "r = theta", 9, "r = θ");
    add("product with a number", "r = 2theta", 10, "r = 2θ");
    add("bound", "r = θ; 0 <= theta", 17, "r = θ; 0 <= θ");
    add("nested", "r = max(sin(theta", 17, "r = max(sin(θ");
    add("in the middle", "r = theta + 1", 9, "r = θ + 1");
    // Longer names, other expressions, units, comments and explicit
    // variables keep their text.
    add("theta1", "r = theta1", 10, "");
    add("theta_max", "r = theta_max", 13, "");
    add("mytheta", "r = mytheta", 11, "");
    add("thetaValue", "r = thetaValue", 14, "");
    // A separator typed after theta splits the longer name.
    add("split off a longer name", "r = thetaValue", 9, "r = θValue");
    add("x2theta", "r = x2theta", 11, "");
    add("not polar", "y = theta", 9, "");
    add("not yet polar", "theta", 5, "");
    add("unit", "r = [theta", 10, "");
    add("comment", "r = 1 ? theta", 13, "");
    add("explicit variable", "r = @theta", 10, "");
    add("other name", "r = beta", 8, "");
}

void TestPolarPlot::theta_becomes_unicode_as_typing_goes_on()
{
    QFETCH(QString, text);
    QFETCH(int, position);
    QFETCH(QString, expected);
    const std::optional<EditorUtils::TextEdit> edit = PlotPolar::parameterNameEdit(text, position);
    QCOMPARE(edit.has_value(), !expected.isEmpty());
    if (edit) {
        QCOMPARE(edit->end, position);
        QString result = text;
        result.replace(edit->start, edit->end - edit->start, edit->text);
        QCOMPARE(result, expected);
    }
}

void TestPolarPlot::performance_of_polar_and_parametric_curves_data()
{
    QTest::addColumn<QString>("polar");
    QTest::addColumn<QString>("parametric");
    QTest::addColumn<PlotRange>("range");
    QTest::newRow("cardioid") << QStringLiteral("r = 1 + cos(θ)")
                              << QStringLiteral("((1 + cos(t))*cos(t); (1 + cos(t))*sin(t))") << PlotRange{-3, 3, -3, 3};
    QTest::newRow("rose") << QStringLiteral("r = sin(3*θ)") << QStringLiteral("(sin(3*t)*cos(t); sin(3*t)*sin(t))")
                          << PlotRange{-1.25, 1.25, -1.25, 1.25};
    QTest::newRow("spiral") << QStringLiteral("r = θ; 0 <= θ <= 6*pi")
                            << QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi") << PlotRange{-20, 20, -20, 20};
    QTest::newRow("sin(100θ)") << QStringLiteral("r = sin(100*θ)")
                               << QStringLiteral("(sin(100*t)*cos(t); sin(100*t)*sin(t))")
                               << PlotRange{-1.25, 1.25, -1.25, 1.25};
    QTest::newRow("cos(1024θ)") << QStringLiteral("r = cos(1024*θ)")
                                << QStringLiteral("(cos(1024*t)*cos(t); cos(1024*t)*sin(t))")
                                << PlotRange{-1.25, 1.25, -1.25, 1.25};
}

void TestPolarPlot::performance_of_polar_and_parametric_curves()
{
    QFETCH(QString, polar);
    QFETCH(QString, parametric);
    QFETCH(PlotRange, range);
    const PlotSampler::Viewport view = viewport(range);
    const auto measure = [&](const QString& text, qsizetype& evaluations, double& milliseconds) {
        CurveEvaluation evaluation(text);
        const Domain domain = evaluation.domain().domain;
        QElapsedTimer timer;
        timer.start();
        const Result result = sample(view, domain, [&](double t) { return evaluation.point(t); });
        milliseconds = timer.nsecsElapsed() / 1e6;
        evaluations = result.evaluations;
        QVERIFY(evaluations <= ParametricPlotSampler::defaultMaxSamples);
    };
    qsizetype polarSamples = 0;
    qsizetype pairSamples = 0;
    double polarMs = 0;
    double pairMs = 0;
    measure(polar, polarSamples, polarMs);
    measure(parametric, pairSamples, pairMs);
    qInfo("%s: %lld samples in %.1f ms (%.2f µs each); parametric: %lld samples in %.1f ms (%.2f µs each)",
          qPrintable(polar), qlonglong(polarSamples), polarMs, 1000 * polarMs / polarSamples, qlonglong(pairSamples),
          pairMs, 1000 * pairMs / pairSamples);
    // Within a tenth of the samples of the same curve as a pair.
    QVERIFY2(qAbs(polarSamples - pairSamples) <= qMax<qsizetype>(64, pairSamples / 10),
             qPrintable(QStringLiteral("%1 and %2").arg(polarSamples).arg(pairSamples)));
}

void TestPolarPlot::tangent_views_match_the_parametric_curve_data()
{
    QTest::addColumn<int>("view");
    QTest::addColumn<char>("angle");
    for (int v = 0; v < tangentViews().size(); ++v) {
        for (const char angle : {'r', 'd', 'g', 't'})
            QTest::addRow("%s, %c", tangentViews().at(v).name, angle) << v << angle;
    }
}

void TestPolarPlot::tangent_views_match_the_parametric_curve()
{
    QFETCH(int, view);
    QFETCH(char, angle);
    const CapturedView& captured = tangentViews().at(view);
    const PlotSampler::Viewport port = viewport(captured.range, captured.size.width(), captured.size.height());
    const PointFunction exact = inUnit(polarPoint([](double t) { return std::tan(t); }), angle);
    CurveEvaluation polarCurve(tangentPolar(), angle);
    CurveEvaluation pairCurve(tangentPair(), angle);
    const Domain domain = polarCurve.domain().domain;
    QCOMPARE(domain.upper, fullTurn(angle));
    const Result polar = sample(port, domain, [&](double t) { return polarCurve.point(t); });
    const Result pair = sample(port, domain, [&](double t) { return pairCurve.point(t); });
    // Nothing in view is unresolved, so neither form has a note, and the
    // polar curve has the same diagnostics as the pair.
    QVERIFY2(!polar.precisionLimited && !polar.limited, captured.name);
    QCOMPARE(polar.precisionLimited, pair.precisionLimited);
    QCOMPARE(polar.limited, pair.limited);
    // The same geometry: each line follows the curve between its ends, so no
    // line crosses a pole, and both show the same branches.
    QVERIFY(contourMatchesSamples(polar));
    for (const Result* result : {&polar, &pair}) {
        const Stray worst = stray(port, *result, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(QStringLiteral("%1 px, ").arg(worst.pixels) + worst.where));
    }
    QCOMPARE(visibleRuns(port, polar.curve), visibleRuns(port, pair.curve));
    const double covered = coverage(port, polar, densePoints(port, exact, 0, fullTurn(angle)));
    QVERIFY2(covered >= 0.99, qPrintable(QString::number(covered)));
}

void TestPolarPlot::angles_next_to_poles_give_one_point_data()
{
    QTest::addColumn<char>("angle");
    QTest::newRow("radians") << 'r';
    QTest::newRow("degrees") << 'd';
    QTest::newRow("gradians") << 'g';
    QTest::newRow("turns") << 't';
}

void TestPolarPlot::angles_next_to_poles_give_one_point()
{
    // The radius and the direction come from the same angle, the double that
    // the sampler asked for, even where the radius changes by a large share
    // from one double to the next: the polar points match those of the pair,
    // whose coordinates use one angle too. The shortest digits of the double
    // next to π/2 used to give tan(θ) for another angle, and x = 0.89
    // instead of 1.
    QFETCH(char, angle);
    const double turn = fullTurn(angle);
    CurveEvaluation polarCurve(tangentPolar(), angle);
    CurveEvaluation pairCurve(tangentPair(), angle);
    for (const double pole : {turn / 4, 3 * turn / 4}) {
        double t = std::nextafter(std::nextafter(std::nextafter(pole, 0.0), 0.0), 0.0);
        for (int k = 0; k < 7; ++k, t = std::nextafter(t, turn)) {
            const QPointF a = polarCurve.point(t);
            const QPointF b = pairCurve.point(t);
            const QString label = QStringLiteral("t = %1: (%2, %3) and (%4, %5)")
                                      .arg(t, 0, 'g', 17).arg(a.x(), 0, 'g', 17).arg(a.y(), 0, 'g', 17)
                                      .arg(b.x(), 0, 'g', 17).arg(b.y(), 0, 'g', 17);
            // An exact quarter turn has no tangent.
            QVERIFY2(defined(a) == defined(b), qPrintable(label));
            if (!defined(b))
                continue;
            QVERIFY2(std::abs(a.x() - b.x()) <= 1e-12 && std::abs(a.y() - b.y()) <= 1e-12 * std::abs(b.y()),
                     qPrintable(label));
            QVERIFY2(std::abs(std::abs(a.x()) - 1) <= 1e-12, qPrintable(label));
        }
    }
}

void TestPolarPlot::tangent_has_no_false_notes_while_zooming_and_panning()
{
    // Zooming through the views of 20a to 20c and past them, on equal and
    // unequal scales, and panning up a branch toward its pole and back, with
    // the values of earlier views reused as the plots do.
    CurveEvaluation polarCurve(tangentPolar());
    CurveEvaluation pairCurve(tangentPair());
    const Domain domain = polarCurve.domain().domain;
    const PointFunction exact = polarPoint([](double t) { return std::tan(t); });
    CachedCurve polarCache([&](double t) { return polarCurve.point(t); });
    CachedCurve pairCache([&](double t) { return pairCurve.point(t); });
    const QSizeF size(539, 504);
    const double aspect = size.width() / size.height();
    QList<PlotRange> views;
    for (int k = 0; k <= 18; ++k) {
        const double half = 0.2 * std::pow(1.3, k);
        views.append({-half * aspect, half * aspect, -half, half});
    }
    for (int k = 0; k <= 18; k += 3) {
        const double half = 0.2 * std::pow(1.3, k);
        views.append({-half, half, -4 * half, 4 * half});
        views.append({-4 * half, 4 * half, -half, half});
    }
    QVector<double> heights{0, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
    for (double height : heights)
        views.append({0.9 - aspect, 0.9 + aspect, height - 1, height + 1});
    std::reverse(heights.begin(), heights.end());
    for (double height : heights)
        views.append({0.9 - aspect, 0.9 + aspect, height - 1, height + 1});
    for (const PlotRange& range : views) {
        const PlotSampler::Viewport port = viewport(range, size.width(), size.height());
        const Result polar = sample(port, domain, [&](double t) { return polarCache(t); });
        const Result pair = sample(port, domain, [&](double t) { return pairCache(t); });
        const QString label = rangeText(range);
        QVERIFY2(!polar.precisionLimited && !polar.limited, qPrintable(label));
        QCOMPARE(polar.precisionLimited, pair.precisionLimited);
        QCOMPARE(polar.limited, pair.limited);
        const Stray worst = stray(port, polar, exact);
        QVERIFY2(worst.pixels <= 0.75, qPrintable(label + QStringLiteral(": %1 px, ").arg(worst.pixels) + worst.where));
    }
    // A cold and a warm cache give the same pass and the same diagnostics.
    const CapturedView& captured = tangentViews().at(2);
    const PlotSampler::Viewport port = viewport(captured.range, captured.size.width(), captured.size.height());
    CachedCurve cold([&](double t) { return polarCurve.point(t); });
    const Result first = sample(port, domain, [&](double t) { return cold(t); });
    QVERIFY(cold.takeEvaluated() > 0);
    const Result again = sample(port, domain, [&](double t) { return cold(t); });
    QCOMPARE(cold.takeEvaluated(), qsizetype(0));
    const Result warm = sample(port, domain, [&](double t) { return polarCache(t); });
    QVERIFY(sameContour(first.curve, again.curve));
    QVERIFY(sameContour(first.curve, warm.curve));
    for (const Result* result : {&first, &again, &warm})
        QVERIFY(!result->precisionLimited && !result->limited);
}

void TestPolarPlot::genuine_precision_limits_are_still_reported()
{
    // So close that neighbouring doubles of θ lie many pixels apart, the
    // curve cannot be followed in view, and both forms say so. A narrow
    // interval leaves the pass its samples, which a full turn would spend on
    // the rest of the curve, far past this view.
    CurveEvaluation polarCurve(QStringLiteral("r = 1 + θ; 1 - 1e-13 <= θ <= 1 + 1e-13"));
    CurveEvaluation pairCurve(QStringLiteral("((1 + t)*cos(t); (1 + t)*sin(t)); 1 - 1e-13 <= t <= 1 + 1e-13"));
    const Domain domain = polarCurve.domain().domain;
    const QPointF at(2 * std::cos(1.0), 2 * std::sin(1.0));
    const double half = 1e-15;
    const PlotSampler::Viewport port = viewport({at.x() - half, at.x() + half, at.y() - half, at.y() + half});
    const Result polar = sample(port, domain, [&](double t) { return polarCurve.point(t); });
    const Result pair = sample(port, domain, [&](double t) { return pairCurve.point(t); });
    QVERIFY(polar.precisionLimited && !polar.limited);
    QVERIFY(pair.precisionLimited && !pair.limited);
    QVERIFY(contourMatchesSamples(polar));
    // So does a pass whose intervals cannot get shorter, in a view that
    // shows the turns apart.
    CurveEvaluation reciprocal(QStringLiteral("r = sin(1/θ); 0 < θ <= 1"));
    const PlotSampler::Viewport rose = viewport({-1.25, 1.25, -1.25, 1.25});
    const Result shortest = sample(rose, reciprocal.domain().domain, [&](double t) { return reciprocal.point(t); },
                                   {1024, 1 << 16, 64, 1e-4});
    QVERIFY(shortest.precisionLimited);
    QVERIFY(limitsReported(rose, shortest));
    const Stray worst = stray(rose, shortest, polarPoint([](double t) { return std::sin(1 / t); }));
    QVERIFY2(worst.offCurve <= 0.75, qPrintable(QStringLiteral("%1 px, ").arg(worst.offCurve) + worst.offCurveWhere));
}

void TestPolarPlot::sampling_budget_exhaustion_is_still_reported()
{
    // r = sin(1/θ) turns without end as θ gets close to 0: in the views of
    // the validation captures 19 and 23a to 23c, the pass runs out of samples
    // and says so, as the parametric form does.
    const QList<std::pair<PlotRange, QSizeF>> views{
        {{-1.0999967943506568, 1.0999868943837463, -0.7822475988605488, 1.2748800061898022}, {539, 504}},
        {{-0.65119047619047621, 0.65119047619047621, -0.6, 0.6}, {539, 504}},
        {{-0.052678571428571429, 0.052678571428571429, -0.05, 0.05}, {539, 504}},
    };
    CurveEvaluation polarCurve(QStringLiteral("r = sin(1/θ); 0 < θ <= 1"));
    CurveEvaluation pairCurve(QStringLiteral("(sin(1/t)*cos(t); sin(1/t)*sin(t)); 0 < t <= 1"));
    const Domain domain = polarCurve.domain().domain;
    CachedCurve polarCache([&](double t) { return polarCurve.point(t); });
    CachedCurve pairCache([&](double t) { return pairCurve.point(t); });
    for (const auto& [range, size] : views) {
        const PlotSampler::Viewport port = viewport(range, size.width(), size.height());
        const Result polar = sample(port, domain, [&](double t) { return polarCache(t); });
        const Result pair = sample(port, domain, [&](double t) { return pairCache(t); });
        QVERIFY2(polar.limited, qPrintable(rangeText(range)));
        QCOMPARE(polar.limited, pair.limited);
        QVERIFY(limitsReported(port, polar));
        QCOMPARE(polar.evaluations, ParametricPlotSampler::defaultMaxSamples);
    }
    // A small budget runs out on a fast rose too, and a large one does not.
    CurveEvaluation rose(QStringLiteral("r = cos(1024*θ)"));
    const PlotSampler::Viewport port = viewport({-1.25, 1.25, -1.25, 1.25});
    const Result small = sample(port, rose.domain().domain, [&](double t) { return rose.point(t); }, {256, 4096, 64, 0});
    QVERIFY(small.limited);
    QVERIFY(limitsReported(port, small));
    CurveEvaluation slow(QStringLiteral("r = cos(3*θ)"));
    const Result enough = sample(port, slow.domain().domain, [&](double t) { return slow.point(t); });
    QVERIFY(!enough.limited && !enough.precisionLimited);
}

void TestPolarPlot::undefined_and_infinite_radii_keep_their_diagnostics()
{
    // Angles without a radius leave gaps without lines across them, with
    // the diagnostics of the parametric form: none where the curve shows in
    // full, and the sampling limit for r = 1/θ, whose asymptote y = 1 runs
    // through the view on both sides of its pole, as it does for the pair.
    struct Undefined {
        QString polar;
        QString pair;
        char angle;
        PlotRange range;
        std::function<double(double)> radius;
        bool limited;
    };
    const QList<Undefined> cases{
        {QStringLiteral("r = 1/θ; -pi <= θ <= pi"), QStringLiteral("(cos(t)/t; sin(t)/t); -pi <= t <= pi"), 'r',
         {-5, 5, -3, 3}, [](double t) { return t == 0 ? undefined : 1 / t; }, true},
        {QStringLiteral("r = 1/θ; 0 < θ <= pi"), QStringLiteral("(cos(t)/t; sin(t)/t); 0 < t <= pi"), 'r',
         {-1, 5, -1, 2}, [](double t) { return 1 / t; }, false},
        {QStringLiteral("r = sqrt(cos(θ))"), QStringLiteral("(sqrt(cos(t))*cos(t); sqrt(cos(t))*sin(t))"), 'r',
         {-1.5, 1.5, -1.5, 1.5}, [](double t) { return std::cos(t) < 0 ? undefined : std::sqrt(std::cos(t)); }, false},
        {tangentPolar(), tangentPair(), 'd', {-4, 4, -4, 4}, [](double t) { return std::tan(t); }, false},
    };
    for (const Undefined& item : cases) {
        CurveEvaluation polarCurve(item.polar, item.angle);
        CurveEvaluation pairCurve(item.pair, item.angle);
        const PlotSampler::Viewport port = viewport(item.range);
        const Domain domain = polarCurve.domain().domain;
        const Result polar = sample(port, domain, [&](double t) { return polarCurve.point(t); });
        const Result pair = sample(port, domain, [&](double t) { return pairCurve.point(t); });
        QVERIFY2(!polar.precisionLimited && polar.limited == item.limited, qPrintable(item.polar));
        QCOMPARE(polar.precisionLimited, pair.precisionLimited);
        QCOMPARE(polar.limited, pair.limited);
        QVERIFY(limitsReported(port, polar));
        const Stray worst = stray(port, polar, inUnit(polarPoint(item.radius), item.angle));
        QVERIFY2(worst.pixels <= 0.75,
                 qPrintable(item.polar + QStringLiteral(": %1 px, ").arg(worst.pixels) + worst.where));
    }
    // An exact quarter turn has no tangent, in degrees, gradians and turns.
    for (const char angle : {'d', 'g', 't'}) {
        CurveEvaluation curve(tangentPolar(), angle);
        const double turn = fullTurn(angle);
        for (const double pole : {turn / 4, 3 * turn / 4}) {
            const auto sample = curve(pole);
            QVERIFY(sample);
            QVERIFY(std::isnan(sample->x) && std::isnan(sample->y));
            QVERIFY(!sample->invalidExpression);
        }
    }
    // A radius past the doubles lies past every view: nothing shows, and the
    // pass reports nothing that could show.
    CurveEvaluation far(QStringLiteral("r = exp(1000)"));
    const PlotSampler::Viewport port = viewport({-10, 10, -10, 10});
    const Result result = sample(port, far.domain().domain, [&](double t) { return far.point(t); });
    for (const QVector<QPointF>& line : polylines(result.curve)) {
        for (const QPointF& point : line)
            QVERIFY(!Screen{port}.visible(Screen{port}(point), 4));
    }
    QVERIFY(!result.precisionLimited && !result.limited);
}

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->complexNumbers = false;
    TestPolarPlot test;
    return TestGroups::run(test, app.arguments());
}

#include "testpolarplot.moc"
