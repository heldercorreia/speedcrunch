// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/testgroups.h"
#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "core/session/sessionhistory.h"
#include "core/settings/settings.h"
#include "gui/plots/implicitplotsampler.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotlogic.h"
#include "gui/plots/plotlogicsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"
#include "tests/offscreenplatform.h"

#include <QApplication>
#include <QHash>
#include <QSet>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace {

using Viewport = ImplicitPlotSampler::Viewport;

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
const double pi = std::acos(-1.0);

// Every point the sampler gives must lie this close to the curve, in pixels.
constexpr double accuracyTolerancePx = 0.5;
// Every visible point of the curve must lie this close to what the sampler
// gives, in pixels. The pen is 2 pixels wide.
constexpr double coverageTolerancePx = 1;
// Points of the curve are sampled this far apart, in pixels.
constexpr double curveSpacingPx = 0.2;

double reciprocal(double value)
{
    // The evaluator reports a division by zero as an error.
    return value == 0 ? undefined : 1 / value;
}

// Points of the true curve inside an area of the plane, at most the given
// distance apart in X and Y.
using CurvePoints = std::function<QVector<QPointF>(const QRectF& area, double dx, double dy)>;

struct Equation {
    QString name;
    // The same equation in SpeedCrunch syntax.
    QString expression;
    std::function<double(double, double)> f;
    CurvePoints points;
    // Points of the curve that the sampler may leave out, such as the last
    // pixel before an edge of the domain or a jump.
    std::function<bool(double x, double y, double xScale, double yScale)> mayMiss;
    // F does not change sign at its zeros. Small cells find them all, but
    // bigger cells for very long curves may leave some out.
    bool withoutSignChange = false;
};

// Points of a parametric curve, with steps small enough for both axes.
QVector<QPointF> parametric(const std::function<QPointF(double)>& curve, double from, double to,
                            const QRectF& area, double dx, double dy)
{
    QVector<QPointF> points;
    double t = from;
    while (t <= to) {
        const QPointF point = curve(t);
        const bool inside = area.contains(point);
        if (inside)
            points.append(point);
        // Step so that neither coordinate moves more than its spacing. Far
        // outside the area, as next to a pole, bigger steps do.
        const double h = 1e-7 * qMax(1.0, qAbs(t));
        const QPointF ahead = curve(t + h);
        const double speed = qMax(qAbs(ahead.x() - point.x()) / dx, qAbs(ahead.y() - point.y()) / dy) / h;
        const double minStep = inside ? 0 : (to - from) / 200000;
        t += speed > 0 ? qBound(minStep, 1.0 / speed, (to - from) / 16) : (to - from) / 4096;
    }
    return points;
}

QVector<QPointF> graphOf(const std::function<double(double)>& y, const QRectF& area, double dx, double dy)
{
    return parametric([&](double x) { return QPointF(x, y(x)); }, area.left(), area.right(), area, dx, dy);
}

QVector<QPointF> lineX(double x, const QRectF& area, double dy)
{
    QVector<QPointF> points;
    if (x < area.left() || x > area.right())
        return points;
    for (double y = area.top(); y <= area.bottom(); y += dy)
        points.append(QPointF(x, y));
    return points;
}

QVector<QPointF> nothing(const QRectF&, double, double)
{
    return {};
}

const QVector<Equation>& requestedEquations()
{
    static const QVector<Equation> equations{
        {QStringLiteral("circle"), QStringLiteral("x^2 + y^2 = 1"),
         [](double x, double y) { return x * x + y * y - 1; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(std::cos(t), std::sin(t)); }, 0, 2 * pi, area, dx, dy);
         }, {}},
        {QStringLiteral("ellipse"), QStringLiteral("x^2 / 9 + y^2 / 4 = 1"),
         [](double x, double y) { return x * x / 9 + y * y / 4 - 1; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(3 * std::cos(t), 2 * std::sin(t)); }, 0, 2 * pi,
                               area, dx, dy);
         }, {}},
        {QStringLiteral("hyperbola"), QStringLiteral("x^2 - y^2 = 1"),
         [](double x, double y) { return x * x - y * y - 1; },
         [](const QRectF& area, double dx, double dy) {
             const double s = std::asinh(150.0);
             return parametric([](double t) { return QPointF(std::cosh(t), std::sinh(t)); }, -s, s, area, dx, dy)
                 + parametric([](double t) { return QPointF(-std::cosh(t), std::sinh(t)); }, -s, s, area, dx, dy);
         }, {}},
        {QStringLiteral("rectangular hyperbola"), QStringLiteral("x * y = 1"),
         [](double x, double y) { return x * y - 1; },
         [](const QRectF& area, double dx, double dy) {
             const double s = std::log(150.0);
             return parametric([](double t) { return QPointF(std::exp(t), std::exp(-t)); }, -s, s, area, dx, dy)
                 + parametric([](double t) { return QPointF(-std::exp(t), -std::exp(-t)); }, -s, s, area, dx, dy);
         }, {}},
        {QStringLiteral("vertical line"), QStringLiteral("x = 3"),
         [](double x, double) { return x - 3; },
         [](const QRectF& area, double, double dy) { return lineX(3, area, dy); }, {}},
        {QStringLiteral("sines"), QStringLiteral("sin(x) + sin(y) = 0"),
         [](double x, double y) { return std::sin(x) + std::sin(y); },
         [](const QRectF& area, double dx, double dy) {
             // y = -x + 2 pi k and y = x + pi + 2 pi k.
             QVector<QPointF> points;
             const double reach = qMax(qAbs(area.left()), qAbs(area.right()))
                 + qMax(qAbs(area.top()), qAbs(area.bottom()));
             for (double k = -std::ceil(reach / (2 * pi)) - 1; k <= std::ceil(reach / (2 * pi)) + 1; ++k) {
                 points += graphOf([k](double x) { return -x + 2 * pi * k; }, area, dx, dy);
                 points += graphOf([k](double x) { return x + pi + 2 * pi * k; }, area, dx, dy);
             }
             return points;
         }, {}},
    };
    return equations;
}

const QVector<Equation>& otherEquations()
{
    static const QVector<Equation> equations{
        // Crosses itself at the origin, where F has a saddle.
        {QStringLiteral("lemniscate"), QStringLiteral("(x^2 + y^2)^2 = 2 * (x^2 - y^2)"),
         [](double x, double y) { return (x * x + y * y) * (x * x + y * y) - 2 * (x * x - y * y); },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) {
                 const double d = 1 + std::sin(t) * std::sin(t);
                 return QPointF(std::sqrt(2.0) * std::cos(t) / d, std::sqrt(2.0) * std::sin(t) * std::cos(t) / d);
             }, 0, 2 * pi, area, dx, dy);
         }, {}},
        // Both axes, through the samples on them, and crossing at a sample.
        {QStringLiteral("axes"), QStringLiteral("x * y = 0"),
         [](double x, double y) { return x * y; },
         [](const QRectF& area, double dx, double dy) {
             return lineX(0, area, dy) + graphOf([](double) { return 0.0; }, area, dx, dy);
         }, {}},
        // Corners on the axes, where F has no derivative.
        {QStringLiteral("diamond"), QStringLiteral("abs(x) + abs(y) = 1"),
         [](double x, double y) { return std::abs(x) + std::abs(y) - 1; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) {
                 const double side = std::floor(t);
                 const double s = t - side;
                 const QPointF corners[5] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 0}};
                 const int k = qBound(0, int(side), 3);
                 return corners[k] + (corners[k + 1] - corners[k]) * s;
             }, 0, 4, area, dx, dy);
         }, {}},
        {QStringLiteral("crossing lines"), QStringLiteral("x^2 = y^2"),
         [](double x, double y) { return x * x - y * y; },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return x; }, area, dx, dy)
                 + graphOf([](double x) { return -x; }, area, dx, dy);
         }, {}},
        {QStringLiteral("off-grid vertical line"), QStringLiteral("x = 3.1"),
         [](double x, double) { return x - 3.1; },
         [](const QRectF& area, double, double dy) { return lineX(3.1, area, dy); }, {}},
        {QStringLiteral("parabola"), QStringLiteral("y = x^2"),
         [](double x, double y) { return y - x * x; },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return x * x; }, area, dx, dy);
         }, {}},
        // A vertical tangent at the origin, where F changes like a cube root
        // along the X axis.
        {QStringLiteral("cube root"), QStringLiteral("cbrt(x) = y"),
         [](double x, double y) { return std::cbrt(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(t * t * t, t); }, -10, 10, area, dx, dy);
         }, {}},
        // Poles of F along x = pi/2 + k pi, where it changes sign without a
        // zero.
        {QStringLiteral("tangent"), QStringLiteral("tan(x) = y"),
         [](double x, double y) { return std::tan(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return std::tan(x); }, area, dx, dy);
         },
         [](double x, double, double xScale, double) {
             // Within a pixel of a pole, the zero and the pole share the
             // edges of the smallest cells.
             return qAbs(std::remainder(x - pi / 2, pi)) * xScale < 1.5;
         }},
        // The same curve with other rounding near the poles, as another
        // tan() gives. A cell with a pole and a zero keeps the zero.
        {QStringLiteral("tangent from sine and cosine"), QStringLiteral("sin(x)/cos(x) = y"),
         [](double x, double y) { return std::sin(x) / std::cos(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return std::tan(x); }, area, dx, dy);
         },
         [](double x, double, double xScale, double) {
             return qAbs(std::remainder(x - pi / 2, pi)) * xScale < 1.5;
         }},
        {QStringLiteral("reciprocal"), QStringLiteral("1/x = y"),
         [](double x, double y) { return reciprocal(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             const double s = std::log(150.0);
             return parametric([](double t) { return QPointF(std::exp(t), std::exp(-t)); }, -s, s, area, dx, dy)
                 + parametric([](double t) { return QPointF(-std::exp(t), -std::exp(-t)); }, -s, s, area, dx, dy);
         }, {}},
        // Jumps of F along whole values of x.
        {QStringLiteral("floor"), QStringLiteral("floor(x) = y"),
         [](double x, double y) { return std::floor(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return std::floor(x); }, area, dx, dy);
         },
         [](double x, double, double xScale, double) {
             // Each step ends at the jump.
             return (std::ceil(x) - x) * xScale < 1.5 || (x - std::floor(x)) * xScale < 1.5;
         }},
        // A domain edge at x = 0, where the curve ends.
        {QStringLiteral("square root"), QStringLiteral("sqrt(x) = y"),
         [](double x, double y) { return x < 0 ? undefined : std::sqrt(x) - y; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(t * t, t); }, 0, 15, area, dx, dy);
         },
         [](double x, double, double xScale, double) { return x * xScale < 1.5; }},
        // Zeros without a sign change.
        {QStringLiteral("double line"), QStringLiteral("(y - x)^2 = 0"),
         [](double x, double y) { return (y - x) * (y - x); },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return x; }, area, dx, dy);
         }, {}, true},
        {QStringLiteral("off-grid double line"), QStringLiteral("(y - 0.3 * x - 0.123)^2 = 0"),
         [](double x, double y) { return (y - 0.3 * x - 0.123) * (y - 0.3 * x - 0.123); },
         [](const QRectF& area, double dx, double dy) {
             return graphOf([](double x) { return 0.3 * x + 0.123; }, area, dx, dy);
         }, {}, true},
        {QStringLiteral("double circle"), QStringLiteral("(x^2 + y^2 - 4)^2 = 0"),
         [](double x, double y) { return (x * x + y * y - 4) * (x * x + y * y - 4); },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(2 * std::cos(t), 2 * std::sin(t)); }, 0, 2 * pi,
                               area, dx, dy);
         }, {}, true},
        // The same curve as x^2 + y^2 = 1.
        {QStringLiteral("double unit circle"), QStringLiteral("(x^2 + y^2 - 1)^2 = 0"),
         [](double x, double y) { return (x * x + y * y - 1) * (x * x + y * y - 1); },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(std::cos(t), std::sin(t)); }, 0, 2 * pi, area, dx, dy);
         }, {}, true},
        {QStringLiteral("isolated point"), QStringLiteral("x^2 + y^2 = 0"),
         [](double x, double y) { return x * x + y * y; },
         [](const QRectF& area, double, double) {
             return area.contains(QPointF(0, 0)) ? QVector<QPointF>{QPointF(0, 0)} : QVector<QPointF>{};
         }, {}, true},
        {QStringLiteral("off-grid isolated points"), QStringLiteral("sin(x)^2 + sin(y)^2 = 0"),
         [](double x, double y) { return std::sin(x) * std::sin(x) + std::sin(y) * std::sin(y); },
         [](const QRectF& area, double, double) {
             QVector<QPointF> points;
             for (double i = std::ceil(area.left() / pi); i * pi <= area.right(); ++i) {
                 for (double j = std::ceil(area.top() / pi); j * pi <= area.bottom(); ++j)
                     points.append(QPointF(i * pi, j * pi));
             }
             return points;
         }, {}, true},
        // A loop much smaller than a pixel in most views.
        {QStringLiteral("tiny circle"), QStringLiteral("(x - 0.3)^2 + (y + 0.2)^2 = 0.0004"),
         [](double x, double y) { return (x - 0.3) * (x - 0.3) + (y + 0.2) * (y + 0.2) - 0.0004; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(0.3 + 0.02 * std::cos(t), -0.2 + 0.02 * std::sin(t)); },
                               0, 2 * pi, area, dx, dy);
         }, {}},
        // Equations without solutions, also where F comes close to zero, jumps
        // over it or changes sign at a pole.
        {QStringLiteral("near miss"), QStringLiteral("x^2 + y^2 + 0.0001 = 0"),
         [](double x, double y) { return x * x + y * y + 0.0001; }, nothing, {}},
        {QStringLiteral("minimum above zero"), QStringLiteral("x^2 + y^2 = -1"),
         [](double x, double y) { return x * x + y * y + 1; }, nothing, {}},
        {QStringLiteral("false equation"), QStringLiteral("1 = 0"),
         [](double, double) { return 1.0; }, nothing, {}},
        {QStringLiteral("jump over zero"), QStringLiteral("floor(x) = 0.5"),
         [](double x, double) { return std::floor(x) - 0.5; }, nothing, {}},
        {QStringLiteral("pole without zero"), QStringLiteral("1/x = 0"),
         [](double x, double) { return reciprocal(x); }, nothing, {}},
        {QStringLiteral("no real values"), QStringLiteral("sqrt(-1 - x^2) = y"),
         [](double, double) { return undefined; }, nothing, {}},
    };
    return equations;
}

struct View {
    const char* name;
    double xMin;
    double xMax;
    double yMin;
    double yMax;
};

const View views[] = {
    {"default view", -10, 10, -10, 10},
    {"zoomed in", -1.6, 1.6, -1.25, 1.25},
    {"offset", -3.3, 6.7, -4.1, 2.9},
    {"widest", -100, 100, -100, 100},
    // X and Y with different scales.
    {"stretched", -10, 10, -2.5, 2.5},
};

struct GraphSize {
    const char* name;
    double width;
    double height;
};

const GraphSize graphSizes[] = {
    {"640x400", 640, 400},
    {"300x500", 300, 500},
};

Viewport viewport(int view, int size)
{
    const View& range = views[view];
    return {range.xMin, range.xMax, range.yMin, range.yMax, graphSizes[size].width, graphSizes[size].height};
}

struct SampleResult {
    QVector<QPointF> curve;
    qsizetype evaluations = 0;
    qsizetype calls = 0;
    QSizeF cellSize;
    bool hasValue = false;
    bool incomplete = false;
    bool limited = false;
    bool overflow = false;
    QVector<QRectF> areas;
    QVector<QPolygonF> polygons;
    // For Region::Mixed, the parts of the boundary that are not part of the
    // region.
    QVector<QPointF> dashedCurve;
};

// The whole boundary of a region: the parts that are part of it, and the
// parts left out.
QVector<QPointF> boundaryOf(const SampleResult& result)
{
    return result.curve + result.dashedCurve;
}

void collect(ImplicitPlotSampler& sampler, SampleResult& result)
{
    result.evaluations = sampler.evaluations();
    result.cellSize = sampler.cellSize();
    result.hasValue = sampler.hasValue();
    result.incomplete = sampler.incomplete();
    result.limited = sampler.limited();
    result.curve = sampler.takeCurve();
    result.dashedCurve = sampler.takeDashedCurve();
    result.areas = sampler.takeAreas();
    result.polygons = sampler.takePolygons();
    result.overflow = sampler.overflow();
}

SampleResult sample(const Viewport& view, const ImplicitPlotSampler::Function& function,
                    double cellPx = ImplicitPlotSampler::fineCellPx, qsizetype limit = -1,
                    ImplicitPlotSampler::Region region = ImplicitPlotSampler::Region::Zero)
{
    ImplicitPlotSampler sampler;
    sampler.start(view, cellPx, region);
    if (limit >= 0)
        sampler.setEvaluationLimit(limit);
    SampleResult result;
    const ImplicitPlotSampler::Function counted = [&](double x, double y) {
        ++result.calls;
        return function(x, y);
    };
    while (!sampler.atEnd())
        sampler.step(counted);
    collect(sampler, result);
    return result;
}

// A pass for a chain with comparisons that are strict or not, and constant
// or not.
SampleResult sampleChain(const Viewport& view, const ImplicitPlotSampler::ChainFunction& function,
                         const QVector<bool>& strict, qsizetype limit = -1, const QVector<bool>& constant = {})
{
    ImplicitPlotSampler sampler;
    sampler.startChain(view, ImplicitPlotSampler::fineCellPx, strict, constant);
    if (limit >= 0)
        sampler.setEvaluationLimit(limit);
    SampleResult result;
    const ImplicitPlotSampler::ChainFunction counted = [&](double x, double y) {
        ++result.calls;
        return function(x, y);
    };
    while (!sampler.atEnd())
        sampler.stepChain(counted);
    collect(sampler, result);
    return result;
}

// A pass with the sizes of the operands, as the plots run it: for one
// relation, or for a chain where strict is not empty.
SampleResult sampleComparisons(const Viewport& view, const ImplicitPlotSampler::ComparisonFunction& function,
                               ImplicitPlotSampler::Region region, const QVector<bool>& strict = {},
                               qsizetype limit = -1, const QVector<bool>& constant = {})
{
    ImplicitPlotSampler sampler;
    if (strict.isEmpty())
        sampler.start(view, ImplicitPlotSampler::fineCellPx, region);
    else
        sampler.startChain(view, ImplicitPlotSampler::fineCellPx, strict, constant);
    if (limit >= 0)
        sampler.setEvaluationLimit(limit);
    SampleResult result;
    const ImplicitPlotSampler::ComparisonFunction counted = [&](double x, double y, bool sizes) {
        ++result.calls;
        return function(x, y, sizes);
    };
    while (!sampler.atEnd())
        sampler.stepComparisons(counted);
    collect(sampler, result);
    return result;
}

ImplicitPlotSampler::Function exactly(const std::function<double(double, double)>& f)
{
    return [f](double x, double y) { return std::optional<double>(f(x, y)); };
}

// Points in pixels, found by their neighborhood.
class PointIndex {
public:
    PointIndex(const Viewport& view, double cellPx)
        : m_view(view)
        , m_xScale(view.width / (view.xMax - view.xMin))
        , m_yScale(view.height / (view.yMax - view.yMin))
        , m_cellPx(cellPx)
    { }

    QPointF toPixels(const QPointF& point) const
    {
        return {(point.x() - m_view.xMin) * m_xScale, (m_view.yMax - point.y()) * m_yScale};
    }

    void insert(const QPointF& point)
    {
        const QPointF pixel = toPixels(point);
        m_cells[key(pixel)].append(pixel);
    }

    // Adds points along the line from a to b, at most a quarter pixel apart.
    void insertLine(const QPointF& a, const QPointF& b)
    {
        const QPointF pa = toPixels(a);
        const QPointF pb = toPixels(b);
        const int steps = qMax(1, int(std::ceil(std::hypot(pb.x() - pa.x(), pb.y() - pa.y()) * 4)));
        if (steps > 100000)
            return;
        for (int k = 0; k <= steps; ++k) {
            const QPointF pixel = pa + (pb - pa) * (double(k) / steps);
            m_cells[key(pixel)].append(pixel);
        }
    }

    // Distance in pixels to the nearest point, if it is within one cell.
    double distance(const QPointF& point) const
    {
        const QPointF pixel = toPixels(point);
        const auto [cx, cy] = key(pixel);
        double best = std::numeric_limits<double>::infinity();
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto found = m_cells.constFind({cx + dx, cy + dy});
                if (found == m_cells.constEnd())
                    continue;
                for (const QPointF& other : *found)
                    best = qMin(best, std::hypot(other.x() - pixel.x(), other.y() - pixel.y()));
            }
        }
        return best;
    }

    double xScale() const { return m_xScale; }
    double yScale() const { return m_yScale; }

private:
    std::pair<qint64, qint64> key(const QPointF& pixel) const
    {
        return {qint64(std::floor(pixel.x() / m_cellPx)), qint64(std::floor(pixel.y() / m_cellPx))};
    }

    Viewport m_view;
    double m_xScale;
    double m_yScale;
    double m_cellPx;
    QHash<std::pair<qint64, qint64>, QVector<QPointF>> m_cells;
};

QVector<QVector<QPointF>> polylines(const QVector<QPointF>& curve)
{
    QVector<QVector<QPointF>> result;
    QVector<QPointF> current;
    for (const QPointF& point : curve) {
        if (std::isnan(point.x()) || std::isnan(point.y())) {
            if (!current.isEmpty())
                result.append(std::exchange(current, {}));
        } else {
            current.append(point);
        }
    }
    if (!current.isEmpty())
        result.append(current);
    return result;
}

QString describe(const QPointF& point)
{
    return QStringLiteral("(%1, %2)").arg(point.x(), 0, 'g', 10).arg(point.y(), 0, 'g', 10);
}

// Checks that the curve the sampler gives and the true curve lie within the
// tolerances of each other, inside the view. Returns a description of the
// first problem found.
QString verifyCurve(const Equation& equation, const Viewport& view, const QVector<QPointF>& curve,
                    double accuracyPx, double coveragePx)
{
    const double xScale = view.width / (view.xMax - view.xMin);
    const double yScale = view.height / (view.yMax - view.yMin);
    // The true curve, also a little past the view, where the cells of the
    // sampler reach.
    const double marginPx = 40;
    const QRectF area(QPointF(view.xMin - marginPx / xScale, view.yMin - marginPx / yScale),
                      QPointF(view.xMax + marginPx / xScale, view.yMax + marginPx / yScale));
    const QVector<QPointF> truth = equation.points(area, curveSpacingPx / xScale, curveSpacingPx / yScale);
    const double indexCellPx = qMax(accuracyPx, std::isfinite(coveragePx) ? coveragePx : 0) + 0.5;
    PointIndex truthIndex(view, indexCellPx);
    for (const QPointF& point : truth)
        truthIndex.insert(point);
    PointIndex curveIndex(view, indexCellPx);
    const QRectF visible(QPointF(view.xMin, view.yMin), QPointF(view.xMax, view.yMax));
    const auto inView = [&](const QPointF& point) {
        return visible.adjusted(-2 / xScale, -2 / yScale, 2 / xScale, 2 / yScale).contains(point);
    };
    const auto accurate = [&](const QPointF& point, const char* what) -> QString {
        if (!inView(point))
            return {};
        const double distance = truthIndex.distance(point);
        if (distance <= accuracyPx)
            return {};
        return QStringLiteral("%1 %2 lies %3 px from the curve").arg(QLatin1String(what), describe(point))
            .arg(distance, 0, 'g', 3);
    };
    for (const QVector<QPointF>& line : polylines(curve)) {
        if (line.size() == 1)
            curveIndex.insert(line.first());
        for (qsizetype i = 0; i < line.size(); ++i) {
            if (const QString problem = accurate(line.at(i), "point"); !problem.isEmpty())
                return problem;
            if (i == 0)
                continue;
            const QPointF a = line.at(i - 1);
            const QPointF b = line.at(i);
            curveIndex.insertLine(a, b);
            // The line between two points must follow the curve too, also
            // across poles and jumps.
            for (double t : {0.25, 0.5, 0.75}) {
                if (const QString problem = accurate(a + (b - a) * t, "line through"); !problem.isEmpty())
                    return problem + QStringLiteral(" between %1 and %2").arg(describe(a), describe(b));
            }
        }
    }
    const QRectF covered = visible.adjusted(2 / xScale, 2 / yScale, -2 / xScale, -2 / yScale);
    for (const QPointF& point : truth) {
        if (!covered.contains(point) || (equation.mayMiss && equation.mayMiss(point.x(), point.y(), xScale, yScale)))
            continue;
        const double distance = curveIndex.distance(point);
        if (distance > coveragePx) {
            return QStringLiteral("the curve misses %1 by %2 px").arg(describe(point))
                .arg(distance, 0, 'g', 3);
        }
    }
    return {};
}

void addEquationRows(const QVector<Equation>& equations)
{
    QTest::addColumn<int>("equation");
    QTest::addColumn<int>("view");
    QTest::addColumn<int>("size");
    for (int e = 0; e < equations.size(); ++e) {
        for (int v = 0; v < int(std::size(views)); ++v) {
            for (int s = 0; s < int(std::size(graphSizes)); ++s) {
                QTest::addRow("%s, %s, %s", qPrintable(equations.at(e).expression), views[v].name,
                              graphSizes[s].name) << e << v << s;
            }
        }
    }
}

void verifyEquation(const Equation& equation, const Viewport& view)
{
    const SampleResult full = sample(view, exactly(equation.f));
    QCOMPARE(full.evaluations, full.calls);
    QVERIFY2(full.evaluations <= ImplicitPlotSampler::maxEvaluations(view.width, view.height),
             qPrintable(QStringLiteral("%1 evaluations").arg(full.evaluations)));
    QVERIFY(full.areas.isEmpty());
    // Cells end up at most a pixel wide and high, unless the curve is so
    // long that a pass cannot sample all of it that closely.
    const bool fine = full.cellSize.width() <= ImplicitPlotSampler::fineCellPx
        && full.cellSize.height() <= ImplicitPlotSampler::fineCellPx;
    const double cell = qMax(full.cellSize.width(), full.cellSize.height());
    const double accuracy = fine ? accuracyTolerancePx : cell / 2;
    // Where two parts of the curve share a cell, as where it crosses itself,
    // a line through the cell can cut a corner.
    const double coverage = fine ? coverageTolerancePx : cell + coverageTolerancePx;
    const bool covered = fine || !equation.withoutSignChange;
    // Every place the curve could be was checked, except where bigger cells
    // leave too many zeros without a sign change to follow.
    QVERIFY(!covered || !full.incomplete);
    // Cells stay more than twice as big as a pixel only where the curve
    // needs more evaluations than a pass can make.
    QCOMPARE(full.limited, cell > 2 * ImplicitPlotSampler::fineCellPx && !full.curve.isEmpty());
    const QString problem = verifyCurve(equation, view, full.curve, accuracy,
                                        covered ? coverage : std::numeric_limits<double>::infinity());
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

class PlotEvaluation {
public:
    explicit PlotEvaluation(const QString& text, bool complex = false)
        : m_scopedContext(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = 'r';
        context.complexOn = complex;
        m_scopedContext.apply(context);
        m_evaluator.initializeBuiltInVariables();
        for (const char* name : {"x", "y"})
            m_evaluator.setVariable(QLatin1String(name), Quantity(0), Variable::BuiltIn);
        const PlotEquation equation = PlotEquation::parse(text, m_evaluator);
        // As the plots do, F is lower - upper, with the sides of > and >=
        // swapped, and each side evaluated on its own.
        m_chain.setUp(equation, m_evaluator);
        using Region = ImplicitPlotSampler::Region;
        m_region = !equation.inequality() ? Region::Zero : equation.strict() ? Region::Negative : Region::NotPositive;
    }

    ImplicitPlotSampler::Region region() const { return m_region; }

    // F with its size kept, as the plots evaluate it.
    ImplicitPlotSampler::WideValue wide(double x, double y)
    {
        const HMath::ScopedWorkingPrecision precision(32);
        const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever);
        return sample->values.value(0, {undefined, 0});
    }

    // F as a double, without the scale of a pass.
    double value(double x, double y)
    {
        const ImplicitPlotSampler::WideValue result = wide(x, y);
        return result.mantissa * std::pow(10.0, result.exponent);
    }

    // F as the plots give it to the sampler, scaled for one pass.
    double operator()(double x, double y) { return m_scale(wide(x, y)); }
    ImplicitPlotSampler::Function pass()
    {
        m_scale = {};
        return [this](double x, double y) { return std::optional<double>((*this)(x, y)); };
    }
    // The same with the sizes of the operands.
    ImplicitPlotSampler::ComparisonFunction comparisonPass()
    {
        m_scale = {};
        return [this](double x, double y, bool sizes) {
            const HMath::ScopedWorkingPrecision precision(32);
            const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever, sizes);
            return std::optional<ImplicitPlotSampler::Comparisons>(
                {{m_scale(sample->values.value(0, {undefined, 0}))}, sample->sizes});
        };
    }

private:
    ScopedEvaluationContext m_scopedContext;
    Evaluator m_evaluator;
    PlotChain m_chain;
    ImplicitPlotSampler::Region m_region = ImplicitPlotSampler::Region::Zero;
    ImplicitPlotSampler::Scale m_scale;
};

// An inequality chain, or one inequality, evaluated and sampled as the plots
// do: a chain with PlotChain, and one inequality with PlotEvaluation.
class ChainEvaluation {
public:
    explicit ChainEvaluation(const QString& text, bool complex = false)
        : m_scopedContext(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = 'r';
        context.complexOn = complex;
        m_scopedContext.apply(context);
        m_evaluator.initializeBuiltInVariables();
        for (const char* name : {"x", "y"})
            m_evaluator.setVariable(QLatin1String(name), Quantity(0), Variable::BuiltIn);
        m_equation = PlotEquation::parse(text, m_evaluator);
        if (m_equation.chain())
            m_chain.setUp(m_equation, m_evaluator);
        else
            m_single.emplace(text, complex);
    }

    const PlotEquation& equation() const { return m_equation; }
    ImplicitPlotSampler::Region region() const
    {
        if (m_single)
            return m_single->region();
        ImplicitPlotSampler sampler;
        sampler.startChain({-1, 1, -1, 1, 16, 16}, ImplicitPlotSampler::fineCellPx, m_chain.strict());
        return sampler.region();
    }
    PlotChain& chain() { return m_chain; }

    // The value of each comparison, as a double.
    QVector<double> values(double x, double y)
    {
        const HMath::ScopedWorkingPrecision precision(32);
        const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever);
        QVector<double> result;
        for (const ImplicitPlotSampler::WideValue& value : sample->values)
            result.append(value.mantissa * std::pow(10.0, value.exponent));
        return result;
    }

    // A pass of the sampler, with the values scaled as the plots scale them,
    // and the sizes of the operands.
    SampleResult sample(const Viewport& view, qsizetype limit = -1)
    {
        if (m_single)
            return sampleComparisons(view, m_single->comparisonPass(), region(), {}, limit);
        // Each comparison against its own first value, as the plots do.
        m_scales = QVector<ImplicitPlotSampler::Scale>(m_chain.comparisons().size());
        return sampleComparisons(view, [this](double x, double y, bool sizes) {
            const HMath::ScopedWorkingPrecision precision(32);
            const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever, sizes);
            ImplicitPlotSampler::Comparisons result{{}, sample->sizes};
            for (qsizetype k = 0; k < sample->values.size(); ++k)
                result.values.append(m_scales[k](sample->values.at(k)));
            return std::optional<ImplicitPlotSampler::Comparisons>(result);
        }, region(), m_chain.strict(), limit, m_chain.constant());
    }

    // The boundary as the plots draw it: dashed where it is not part of the
    // region, and solid where it is.
    static QVector<QPointF> dashed(const SampleResult& result, ImplicitPlotSampler::Region)
    {
        return result.dashedCurve;
    }
    static QVector<QPointF> solid(const SampleResult& result, ImplicitPlotSampler::Region)
    {
        return result.curve;
    }

private:
    ScopedEvaluationContext m_scopedContext;
    Evaluator m_evaluator;
    PlotEquation m_equation;
    PlotChain m_chain;
    std::optional<PlotEvaluation> m_single;
    QVector<ImplicitPlotSampler::Scale> m_scales;
};

} // namespace

class TestImplicitPlotSampler : public QObject {
    Q_OBJECT

private slots:
    SC_TEST_GROUP(equations) void equations_split_at_the_relation();
    SC_TEST_GROUP(equations) void chains_split_at_each_relation();
    SC_TEST_GROUP(equations) void chains_combine_their_comparisons();
    SC_TEST_GROUP(equations) void chains_keep_what_holds_when_normalized();
    void requested_equations_data() { addEquationRows(requestedEquations()); }
    SC_TEST_GROUP(equations) void requested_equations();
    void other_equations_data() { addEquationRows(otherEquations()); }
    SC_TEST_GROUP(equations) void other_equations();
    void equations_evaluate_like_the_plots_data();
    SC_TEST_GROUP(equations) void equations_evaluate_like_the_plots();
    SC_TEST_GROUP(equations) void closed_curves_stay_closed();
    void areas_fill_where_f_is_always_zero_data();
    SC_TEST_GROUP(equations) void areas_fill_where_f_is_always_zero();
    SC_TEST_GROUP(equations) void crossings_stay_joined_in_bigger_cells();
    SC_TEST_GROUP(equations) void evaluation_limits_end_with_bigger_cells();
    SC_TEST_GROUP(equations) void zeros_do_not_depend_on_scale();
    void inequalities_fill_their_regions_data();
    SC_TEST_GROUP(equations) void inequalities_fill_their_regions();
    void uneven_cells_fill_only_what_their_samples_tell_data();
    SC_TEST_GROUP(equations) void uneven_cells_fill_only_what_their_samples_tell();
    void smooth_cells_need_no_check_data();
    SC_TEST_GROUP(equations) void smooth_cells_need_no_check();
    SC_TEST_GROUP(equations) void values_too_large_draw_no_false_lines();
    void inequalities_follow_their_relation_data();
    SC_TEST_GROUP(equations) void inequalities_follow_their_relation();
    SC_TEST_GROUP(equations) void equivalent_relations_draw_the_same();
    SC_TEST_GROUP(equations) void small_values_are_no_solutions();
    SC_TEST_GROUP(equations) void rough_passes_follow_the_curve();
    SC_TEST_GROUP(chains) void dense_curves_stay_within_limits();
    SC_TEST_GROUP(chains) void sampling_stops_with_the_function();
    SC_TEST_GROUP(chains) void views_reuse_grid_points();
    void chains_hold_where_every_comparison_holds_data();
    SC_TEST_GROUP(chains) void chains_hold_where_every_comparison_holds();
    SC_TEST_GROUP(chains) void chains_draw_like_their_equivalents();
    SC_TEST_GROUP(chains) void chains_stay_within_evaluation_limits();
    SC_TEST_GROUP(chains) void boundary_lines_stay_whole();
    void identical_sides_keep_their_domain_data();
    SC_TEST_GROUP(chains) void identical_sides_keep_their_domain();
    void conditions_split_at_and_or_xor_and_not();
    void conditions_nest_at_any_depth();
    void logic_values_match_the_truth_of_the_expression();
    void conditions_hold_where_the_expression_holds_data();
    void conditions_hold_where_the_expression_holds();
    void narrow_chains_reach_the_viewport_edges_data();
    SC_TEST_GROUP(chains) void narrow_chains_reach_the_viewport_edges();
    void narrow_closed_region_between_samples();
    void narrow_boundaries_report_evaluation_limits();
    void narrow_boolean_regions_keep_only_their_boundaries();
    void conditions_draw_like_their_equivalents();
    void conditions_draw_the_parts_of_equations_that_count();
    void equations_intersect_in_a_microscopic_view();
    void conditions_stay_within_evaluation_limits();
    void solution_sets_draw_across_views_data();
    SC_TEST_GROUP(solutions) void solution_sets_draw_across_views();
    void unknown_memberships_draw_no_line_data();
    void unknown_memberships_draw_no_line();
    void three_valued_logic_decides_with_undefined_operands();
};

void TestImplicitPlotSampler::equations_split_at_the_relation()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto parse = [&](const QString& text) { return PlotEquation::parse(text, evaluator); };
    PlotEquation equation = parse(QStringLiteral("sin(x) ? wave"));
    QCOMPARE(equation.kind, PlotEquation::Kind::Function);
    QCOMPARE(equation.error, PlotEquation::Error::None);
    QCOMPARE(equation.function, QStringLiteral("sin(x) ? wave"));

    equation = parse(QStringLiteral(" x^2 + y^2 = 1 "));
    QCOMPARE(equation.kind, PlotEquation::Kind::Implicit);
    QCOMPARE(equation.relation, PlotEquation::Relation::Equal);
    QCOMPARE(equation.error, PlotEquation::Error::None);
    QCOMPARE(equation.left, QStringLiteral("x^2 + y^2"));
    QCOMPARE(equation.right, QStringLiteral("1"));

    // A comment may contain an equals sign.
    QCOMPARE(parse(QStringLiteral("x*y ? a=1")).kind, PlotEquation::Kind::Function);
    equation = parse(QStringLiteral("x = 3 ? line, x = 3"));
    QCOMPARE(equation.kind, PlotEquation::Kind::Implicit);
    QCOMPARE(equation.error, PlotEquation::Error::None);
    QCOMPARE(equation.right, QStringLiteral("3"));

    QCOMPARE(parse(QStringLiteral("x = y = 1")).error, PlotEquation::Error::ChainedEquation);
    QCOMPARE(parse(QStringLiteral("x == 1")).error, PlotEquation::Error::ChainedEquation);
    QCOMPARE(parse(QStringLiteral("= 1")).error, PlotEquation::Error::MissingSide);
    QCOMPARE(parse(QStringLiteral("x^2 = ")).error, PlotEquation::Error::MissingSide);

    // With y alone on one side, the other side is a function of x.
    equation = parse(QStringLiteral("y = sin(x) ? wave"));
    QCOMPARE(equation.kind, PlotEquation::Kind::Function);
    QCOMPARE(equation.function, QStringLiteral("sin(x)"));
    equation = parse(QStringLiteral("1/x = y"));
    QCOMPARE(equation.kind, PlotEquation::Kind::Function);
    QCOMPARE(equation.function, QStringLiteral("1/x"));
    equation = parse(QStringLiteral("x = y"));
    QCOMPARE(equation.kind, PlotEquation::Kind::Function);
    QCOMPARE(equation.function, QStringLiteral("x"));
    for (const QString& text : {QStringLiteral("y = x*y"), QStringLiteral("2y = x"), QStringLiteral("y^2 = x"),
                                QStringLiteral("y = sin(y) + x"), QStringLiteral("y = y")}) {
        QVERIFY2(parse(text).kind == PlotEquation::Kind::Implicit, qPrintable(text));
    }
    // Other names that start with y are not y.
    QCOMPARE(parse(QStringLiteral("y = yd")).kind, PlotEquation::Kind::Function);

    // Inequalities, which never become functions of x. For > and >=, the
    // sides swap, so that the region has a negative F.
    struct Relation {
        QString text;
        PlotEquation::Relation relation;
        bool strict;
        QString lower;
        QString upper;
    };
    using R = PlotEquation::Relation;
    const Relation relations[] = {
        {QStringLiteral("y < sin(x)"), R::Less, true, QStringLiteral("y"), QStringLiteral("sin(x)")},
        {QStringLiteral("y <= sin(x)"), R::LessOrEqual, false, QStringLiteral("y"), QStringLiteral("sin(x)")},
        {QStringLiteral("y > sin(x)"), R::Greater, true, QStringLiteral("sin(x)"), QStringLiteral("y")},
        {QStringLiteral("y >= sin(x)"), R::GreaterOrEqual, false, QStringLiteral("sin(x)"), QStringLiteral("y")},
        {QStringLiteral("x^2 + y^2 ≤ 1"), R::LessOrEqual, false, QStringLiteral("x^2 + y^2"), QStringLiteral("1")},
        {QStringLiteral("x ≥ y"), R::GreaterOrEqual, false, QStringLiteral("y"), QStringLiteral("x")},
        // Shifts and the arrow of a unit conversion are no relations.
        {QStringLiteral("x << 2 < y >> 1"), R::Less, true, QStringLiteral("x << 2"), QStringLiteral("y >> 1")},
        {QStringLiteral("y > x -> 1"), R::Greater, true, QStringLiteral("x -> 1"), QStringLiteral("y")},
        {QStringLiteral("y > x - > 1"), R::Greater, true, QStringLiteral("x - > 1"), QStringLiteral("y")},
        // A comment may contain a relation.
        {QStringLiteral("y < 1 ? x > 2"), R::Less, true, QStringLiteral("y"), QStringLiteral("1")},
    };
    for (const Relation& expected : relations) {
        const PlotEquation inequality = parse(expected.text);
        QVERIFY2(inequality.kind == PlotEquation::Kind::Implicit && inequality.error == PlotEquation::Error::None,
                 qPrintable(expected.text));
        QVERIFY(inequality.inequality());
        QCOMPARE(inequality.relation, expected.relation);
        QCOMPARE(inequality.strict(), expected.strict);
        QCOMPARE(inequality.lower(), expected.lower);
        QCOMPARE(inequality.upper(), expected.upper);
    }
    QVERIFY(!parse(QStringLiteral("x << 2")).inequality());
    QCOMPARE(parse(QStringLiteral("x << 2")).kind, PlotEquation::Kind::Function);
    QVERIFY(parse(QStringLiteral("0 < x < 1")).chain());
    QCOMPARE(parse(QStringLiteral("0 < x < 1")).error, PlotEquation::Error::None);
    QCOMPARE(parse(QStringLiteral("x <= y = 1")).error, PlotEquation::Error::ChainedEquation);
    QCOMPARE(parse(QStringLiteral("x =< y")).error, PlotEquation::Error::ChainedEquation);
    QCOMPARE(parse(QStringLiteral("< y")).error, PlotEquation::Error::MissingSide);
    QCOMPARE(parse(QStringLiteral("x >=")).error, PlotEquation::Error::MissingSide);
    // y alone on one side of an equation is still a function of x.
    QCOMPARE(parse(QStringLiteral("y = x << 1")).kind, PlotEquation::Kind::Function);

    // Each side stays whole.
    QCOMPARE(PlotEquation::difference(QStringLiteral("x"), QStringLiteral("1-y")),
             QStringLiteral("(x)") + MathDsl::SubOp + QStringLiteral("(1-y)"));
    PlotEvaluation evaluation(QStringLiteral("x = 1 - y"));
    QCOMPARE(evaluation.value(2, 3), 4.0);
    PlotEvaluation sum(QStringLiteral("x^2 + y^2 = 1"));
    QCOMPARE(sum.value(3, 4), 24.0);
    PlotEvaluation greater(QStringLiteral("x^2 + y^2 > 1"));
    QCOMPARE(greater.value(3, 4), -24.0);
}

void TestImplicitPlotSampler::chains_split_at_each_relation()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto parse = [&](const QString& text) { return PlotEquation::parse(text, evaluator); };
    using R = PlotEquation::Relation;
    struct Chain {
        QString text;
        QStringList operands;
        QVector<R> relations;
    };
    // Chains of any length, with strict and inclusive relations that point
    // either way, written in ASCII or Unicode, also in one chain.
    const Chain chains[] = {
        {QStringLiteral("-1 < x < 1"), {QStringLiteral("-1"), QStringLiteral("x"), QStringLiteral("1")},
         {R::Less, R::Less}},
        {QStringLiteral("0 < x < y < x+y < 2*y < 10"),
         {QStringLiteral("0"), QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("x+y"), QStringLiteral("2*y"),
          QStringLiteral("10")},
         {R::Less, R::Less, R::Less, R::Less, R::Less}},
        {QStringLiteral("-1 <= x ≤ 1"), {QStringLiteral("-1"), QStringLiteral("x"), QStringLiteral("1")},
         {R::LessOrEqual, R::LessOrEqual}},
        {QStringLiteral("4 >= x^2+y^2 ≥ 1"), {QStringLiteral("4"), QStringLiteral("x^2+y^2"), QStringLiteral("1")},
         {R::GreaterOrEqual, R::GreaterOrEqual}},
        {QStringLiteral("1 ≤ x^2+y^2 < 4"), {QStringLiteral("1"), QStringLiteral("x^2+y^2"), QStringLiteral("4")},
         {R::LessOrEqual, R::Less}},
        {QStringLiteral("0 < x > -1"), {QStringLiteral("0"), QStringLiteral("x"), QStringLiteral("-1")},
         {R::Less, R::Greater}},
        {QStringLiteral("-1 < x ≥ -2"), {QStringLiteral("-1"), QStringLiteral("x"), QStringLiteral("-2")},
         {R::Less, R::GreaterOrEqual}},
        {QStringLiteral("0<=x<=0<=y<=0"),
         {QStringLiteral("0"), QStringLiteral("x"), QStringLiteral("0"), QStringLiteral("y"), QStringLiteral("0")},
         {R::LessOrEqual, R::LessOrEqual, R::LessOrEqual, R::LessOrEqual}},
        // Shifts, the conversion arrow and the comment are no relations.
        {QStringLiteral("0 < x << 1 <= y >> 2 > x -> 1 ? a < b"),
         {QStringLiteral("0"), QStringLiteral("x << 1"), QStringLiteral("y >> 2"), QStringLiteral("x -> 1")},
         {R::Less, R::LessOrEqual, R::Greater}},
    };
    for (const Chain& expected : chains) {
        const PlotEquation chain = parse(expected.text);
        QVERIFY2(chain.kind == PlotEquation::Kind::Implicit && chain.error == PlotEquation::Error::None,
                 qPrintable(expected.text));
        QVERIFY(chain.chain());
        QVERIFY(chain.inequality());
        QCOMPARE(chain.operands, expected.operands);
        QCOMPARE(chain.relations, expected.relations);
        QCOMPARE(chain.relation, expected.relations.first());
        QCOMPARE(chain.left, expected.operands.at(0));
        QCOMPARE(chain.right, expected.operands.at(1));
    }
    // One relation has two operands, as before.
    const PlotEquation single = parse(QStringLiteral("y < sin(x)"));
    QVERIFY(!single.chain());
    QCOMPARE(single.operands, QStringList({QStringLiteral("y"), QStringLiteral("sin(x)")}));
    QCOMPARE(single.relations, QVector<R>({R::Less}));

    // An operand is missing, anywhere in the chain.
    for (const char* text : {"< x < 1", "0 < < 1", "0 < x <", "0 <= x ≤ ≥ 1", "0 < x < y <  ? z"}) {
        const PlotEquation chain = parse(QString::fromUtf8(text));
        QVERIFY2(chain.chain() && chain.error == PlotEquation::Error::MissingSide, text);
    }
    // Only inequalities form chains.
    for (const char* text : {"0 < x = 1", "x = y < 1", "x = y = 1", "0 <= x == 1", "x =< y", "= x <"})
        QVERIFY2(parse(QString::fromUtf8(text)).error == PlotEquation::Error::ChainedEquation, text);
}

void TestImplicitPlotSampler::chains_combine_their_comparisons()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    // The sides of > and >= swap, so that each comparison holds where its
    // value is negative, or not positive.
    PlotChain chain;
    chain.setUp(PlotEquation::parse(QStringLiteral("a < b <= c > d"), evaluator), evaluator);
    QCOMPARE(chain.operandCount(), 4);
    QCOMPARE(chain.comparisons().size(), 3);
    const PlotChain::Comparison expected[] = {{0, 1, true}, {1, 2, false}, {3, 2, true}};
    for (int k = 0; k < 3; ++k) {
        QCOMPARE(chain.comparisons().at(k).lower, expected[k].lower);
        QCOMPARE(chain.comparisons().at(k).upper, expected[k].upper);
        QCOMPARE(chain.comparisons().at(k).strict, expected[k].strict);
    }
    QCOMPARE(chain.strict(), QVector<bool>({true, false, true}));
    QCOMPARE(chain.constant(), QVector<bool>({true, true, true}));
    // Constant only from the expressions: without x or y, or with the same
    // expression on both sides, and never with a random function.
    PlotChain mixed;
    mixed.setUp(PlotEquation::parse(QStringLiteral("0 < x <= x < 1 < 2 > y <= rand() <= rand() < 3"), evaluator),
                evaluator);
    QCOMPARE(mixed.constant(), QVector<bool>({false, true, false, true, false, false, false, false}));
    const auto value = [](const ImplicitPlotSampler::WideValue& wide) {
        return wide.mantissa * std::pow(10.0, wide.exponent);
    };
    const QVector<ImplicitPlotSampler::WideValue> values
        = chain.values({Quantity(1), Quantity(5), Quantity(3), Quantity(7)});
    QCOMPARE(values.size(), 3);
    QCOMPARE(value(values.at(0)), -4.0);
    QCOMPARE(value(values.at(1)), 2.0);
    QCOMPARE(value(values.at(2)), 4.0);
    // Values keep their size past the range of a double.
    const QVector<ImplicitPlotSampler::WideValue> tiny = chain.values(
        {Quantity(HNumber("1e-400")), Quantity(HNumber("2e-400")), Quantity(HNumber("3e-400")), Quantity(0)});
    QCOMPARE(tiny.at(0).mantissa, -1.0);
    QCOMPARE(tiny.at(0).exponent, -400);
    // A comparison needs a real value on each of its sides, and a plain
    // number as their difference. Without one, only the comparisons with
    // that operand have no value.
    const auto undefinedValues = [&](const QVector<ImplicitPlotSampler::WideValue>& values,
                                     const QVector<double>& expected) {
        if (values.size() != expected.size())
            return false;
        for (qsizetype k = 0; k < values.size(); ++k) {
            if (std::isnan(expected.at(k)) ? !std::isnan(values.at(k).mantissa) : value(values.at(k)) != expected.at(k))
                return false;
        }
        return true;
    };
    const Quantity complex(CNumber(HNumber(1), HNumber(1)));
    QVERIFY(undefinedValues(chain.values({Quantity(1), complex, complex, Quantity(0)}), {undefined, undefined, undefined}));
    QVERIFY(undefinedValues(chain.values({Quantity(1), Quantity(2), Quantity(HMath::nan()), Quantity(0)}),
                            {-1, undefined, undefined}));
    QVERIFY(undefinedValues(chain.values({Quantity(1), Quantity(2)}), {undefined, undefined, undefined}));
    // An infinite operand has no real value. A finite one too large for a
    // double keeps its size, also through the scale of its comparison.
    QVERIFY(undefinedValues(chain.values({Quantity(1), Quantity::infinity(), Quantity(3), Quantity(0)}),
                            {undefined, undefined, -3}));
    QVERIFY(undefinedValues(chain.values({Quantity(1), -Quantity::infinity(), Quantity(3), Quantity(0)}),
                            {undefined, undefined, -3}));
    const QVector<ImplicitPlotSampler::WideValue> huge = chain.values(
        {Quantity(HNumber("1e400")), Quantity(HNumber("3e400")), Quantity(HNumber("4e400")), Quantity(0)});
    QCOMPARE(huge.at(0).mantissa, -2.0);
    QCOMPARE(huge.at(0).exponent, 400);
    ImplicitPlotSampler::Scale scale;
    QCOMPARE(scale(huge.at(0)), -2.0);
    QCOMPARE(scale(huge.at(1)), -1.0);

    // The sampler fills where all comparisons hold: where all are strict,
    // where none is, or both.
    using Region = ImplicitPlotSampler::Region;
    const auto regionOf = [](const QVector<bool>& strict) {
        ImplicitPlotSampler sampler;
        sampler.startChain({-1, 1, -1, 1, 16, 16}, ImplicitPlotSampler::fineCellPx, strict);
        return sampler.region();
    };
    QCOMPARE(regionOf({true, true, true}), Region::Negative);
    QCOMPARE(regionOf({false, false}), Region::NotPositive);
    QCOMPARE(regionOf({true, false, true}), Region::Mixed);

    // The plots evaluate each operand once, with the coordinates.
    ChainEvaluation triangle(QStringLiteral("0 < x < y < 2"));
    QCOMPARE(triangle.values(0.5, 1), QVector<double>({-0.5, -0.5, -1}));
    // Without a value for an operand, only its comparisons have none.
    ChainEvaluation root(QStringLiteral("0 < y < sqrt(x)"));
    QCOMPARE(root.values(-1, 0.5).value(0), -0.5);
    QVERIFY(std::isnan(root.values(-1, 0.5).value(1)));
    QCOMPARE(root.values(4, 1), QVector<double>({-1, -1}));
    ChainEvaluation unknown(QStringLiteral("0 < y < nosuchname"));
    const std::optional<PlotChain::Sample> sample = unknown.chain().evaluate(1, 1, QDeadlineTimer::Forever);
    QVERIFY(sample);
    QCOMPARE(sample->values.value(0).mantissa, -1.0);
    QVERIFY(std::isnan(sample->values.value(1).mantissa));
    QVERIFY(!sample->error.isEmpty());
}

void TestImplicitPlotSampler::requested_equations()
{
    QFETCH(int, equation);
    QFETCH(int, view);
    QFETCH(int, size);
    verifyEquation(requestedEquations().at(equation), viewport(view, size));
}

void TestImplicitPlotSampler::other_equations()
{
    QFETCH(int, equation);
    QFETCH(int, view);
    QFETCH(int, size);
    verifyEquation(otherEquations().at(equation), viewport(view, size));
}

void TestImplicitPlotSampler::equations_evaluate_like_the_plots_data()
{
    QTest::addColumn<int>("equation");
    const QVector<Equation> equations = requestedEquations() + otherEquations();
    for (int e = 0; e < equations.size(); ++e)
        QTest::addRow("%s", qPrintable(equations.at(e).expression)) << e;
}

void TestImplicitPlotSampler::equations_evaluate_like_the_plots()
{
    QFETCH(int, equation);
    const Equation expected = (requestedEquations() + otherEquations()).at(equation);
    PlotEvaluation evaluation(expected.expression);
    // The expression gives the same F as the test.
    for (const QPointF& point : {QPointF(0.3, -0.7), QPointF(2.5, 1.25), QPointF(-4.1, 3.3)}) {
        const double want = expected.f(point.x(), point.y());
        const double got = evaluation.value(point.x(), point.y());
        if (std::isnan(want)) {
            QVERIFY2(std::isnan(got), qPrintable(describe(point)));
        } else {
            QVERIFY2(qAbs(got - want) <= 1e-12 * qMax(1.0, qAbs(want)),
                     qPrintable(QStringLiteral("%1 at %2, expected %3").arg(got).arg(describe(point)).arg(want)));
        }
    }
    // The plots sample the evaluator. Close to a pole, the last digit of X
    // changes F much more than the rounding of the result.
    const Viewport view{-4, 4, -2.5, 2.5, 320, 200};
    const SampleResult result = sample(view, evaluation.pass());
    QVERIFY(result.evaluations <= ImplicitPlotSampler::maxEvaluations(view.width, view.height));
    const QString problem = verifyCurve(expected, view, result.curve, accuracyTolerancePx, coverageTolerancePx);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QCOMPARE(result.hasValue, expected.expression != QStringLiteral("sqrt(-1 - x^2) = y"));
}

void TestImplicitPlotSampler::closed_curves_stay_closed()
{
    // A closed curve inside the view is one polyline that ends where it
    // starts, even when cells of the curve pass through samples.
    for (const QString& name : {QStringLiteral("circle"), QStringLiteral("ellipse")}) {
        const auto equation = std::find_if(requestedEquations().cbegin(), requestedEquations().cend(),
                                           [&](const Equation& e) { return e.name == name; });
        for (const Viewport& view : {Viewport{-10, 10, -10, 10, 640, 400}, Viewport{-4, 4, -3, 3, 640, 480}}) {
            const SampleResult result = sample(view, exactly(equation->f));
            const QVector<QVector<QPointF>> lines = polylines(result.curve);
            QCOMPARE(lines.size(), 1);
            QVERIFY(lines.first().size() > 16);
            QCOMPARE(lines.first().first(), lines.first().last());
        }
    }
    // Two branches, each in one piece.
    const SampleResult hyperbola = sample({-10, 10, -10, 10, 640, 400},
                                          exactly([](double x, double y) { return x * y - 1; }));
    QCOMPARE(polylines(hyperbola.curve).size(), 2);
}

void TestImplicitPlotSampler::areas_fill_where_f_is_always_zero_data()
{
    QTest::addColumn<int>("view");
    QTest::addColumn<int>("size");
    for (int v = 0; v < int(std::size(views)); ++v) {
        for (int s = 0; s < int(std::size(graphSizes)); ++s)
            QTest::addRow("%s, %s", views[v].name, graphSizes[s].name) << v << s;
    }
}

void TestImplicitPlotSampler::areas_fill_where_f_is_always_zero()
{
    QFETCH(int, view);
    QFETCH(int, size);
    const Viewport range = viewport(view, size);
    struct Area {
        const char* expression;
        std::function<double(double, double)> f;
        // Where the equation holds.
        std::function<bool(double, double)> holds;
        // Distance along X to the nearest edge of the area, if any.
        std::function<double(double)> edge;
    };
    const auto none = [](double) { return std::numeric_limits<double>::infinity(); };
    const Area areas[] = {
        {"0 = 0", [](double, double) { return 0.0; }, [](double, double) { return true; }, none},
        // Everywhere except along x = 0, where F has no value.
        {"x/x = 1", [](double x, double) { return x == 0 ? undefined : x / x - 1; },
         [](double x, double) { return x != 0; }, [](double x) { return qAbs(x); }},
        // A half plane, without a sign change at its edge.
        {"max(x; 0) = 0", [](double x, double) { return qMax(x, 0.0); }, [](double x, double) { return x <= 0; },
         [](double x) { return qAbs(x); }},
        // A strip, with a sign change at one edge and a jump at the other.
        {"floor(x) = 0", [](double x, double) { return std::floor(x); },
         [](double x, double) { return x >= 0 && x < 1; }, [](double x) { return qMin(qAbs(x), qAbs(x - 1)); }},
        {"1 = 0", [](double, double) { return 1.0; }, [](double, double) { return false; }, none},
    };
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    for (const Area& area : areas) {
        const SampleResult result = sample(range, exactly(area.f));
        const QString name = QLatin1String(area.expression);
        QVERIFY2(result.evaluations <= ImplicitPlotSampler::maxEvaluations(range.width, range.height),
                 qPrintable(name));
        QVERIFY2(!result.incomplete, qPrintable(name));
        // The edges of an area draw no lines.
        QVERIFY2(result.curve.isEmpty(), qPrintable(name));
        const auto covered = [&](double x, double y) {
            return std::any_of(result.areas.cbegin(), result.areas.cend(), [&](const QRectF& rect) {
                return x >= rect.left() && x <= rect.right() && y >= rect.top() && y <= rect.bottom();
            });
        };
        // Points more than two pixels from an edge of the area are filled
        // inside it and left empty outside.
        constexpr double marginPx = 2;
        for (double py = 0.5; py < range.height; py += 3) {
            for (double px = 0.5; px < range.width; px += 3) {
                const double x = range.xMin + px / xScale;
                const double y = range.yMax - py / yScale;
                if (area.edge(x) * xScale <= marginPx)
                    continue;
                QVERIFY2(covered(x, y) == area.holds(x, y),
                         qPrintable(QStringLiteral("%1 at %2").arg(name, describe(QPointF(x, y)))));
            }
        }
        // Points without a value stay empty.
        if (name == QLatin1String("x/x = 1") && range.xMin < 0 && range.xMax > 0) {
            for (double y : {range.yMin, 0.0, range.yMax, (range.yMin + 3 * range.yMax) / 4})
                QVERIFY2(!covered(0, y), qPrintable(describe(QPointF(0, y))));
        }
    }
    // An area takes about one more sample for each cell of the first grid.
    const SampleResult everywhere = sample(range, exactly([](double, double) { return 0.0; }));
    const double cells = std::ceil(2 * range.width / ImplicitPlotSampler::baseCellPx + 3)
        * std::ceil(2 * range.height / ImplicitPlotSampler::baseCellPx + 3);
    QVERIFY2(everywhere.evaluations <= 2 * cells, qPrintable(QString::number(everywhere.evaluations)));
}

void TestImplicitPlotSampler::crossings_stay_joined_in_bigger_cells()
{
    // So many crossings that the cells stay bigger than a pixel. Each one
    // joins the four branches where they meet, so the curve passes through
    // every crossing instead of bending away from it.
    struct Grid {
        double a;
        Viewport view;
        qsizetype limit;
    };
    const Grid grids[] = {
        {1, {-40, 40, -40, 40, 640, 400}, -1},
        {1, {-40, 40, -40, 40, 300, 500}, -1},
        {3, {-10, 10, -10, 14, 372, 446}, 9000},
    };
    for (const Grid& grid : grids) {
        const double a = grid.a;
        const Viewport& view = grid.view;
        const SampleResult result = sample(view, exactly([a](double x, double y) { return std::sin(a * x) + std::sin(a * y); }),
                                           ImplicitPlotSampler::fineCellPx, grid.limit);
        const double cell = qMax(result.cellSize.width(), result.cellSize.height());
        QVERIFY(cell > ImplicitPlotSampler::fineCellPx);
        QVERIFY(!result.incomplete);
        QVERIFY(result.limited);
        const PointIndex index(view, cell);
        PointIndex curve(view, cell);
        for (const QVector<QPointF>& line : polylines(result.curve)) {
            for (qsizetype i = 1; i < line.size(); ++i)
                curve.insertLine(line.at(i - 1), line.at(i));
        }
        // The lines y = -x + 2 pi k / a and y = x + pi / a + 2 pi m / a
        // cross at odd multiples of pi / (2 a).
        const double xMargin = 8 / index.xScale();
        const double yMargin = 8 / index.yScale();
        int crossings = 0;
        for (int k = -100; k <= 100; ++k) {
            for (int m = -100; m <= 100; ++m) {
                const QPointF point((2 * pi * (k - m) - pi) / (2 * a), (2 * pi * (k + m) + pi) / (2 * a));
                if (point.x() < view.xMin + xMargin || point.x() > view.xMax - xMargin
                    || point.y() < view.yMin + yMargin || point.y() > view.yMax - yMargin) {
                    continue;
                }
                ++crossings;
                const double distance = curve.distance(point);
                QVERIFY2(distance <= cell / 4, qPrintable(QStringLiteral("%1 px from %2 with cells of %3 px")
                                                              .arg(distance).arg(describe(point)).arg(cell)));
            }
        }
        QVERIFY(crossings > 100);
    }
}

void TestImplicitPlotSampler::evaluation_limits_end_with_bigger_cells()
{
    const Viewport view = viewport(0, 0);
    const Equation& sines = requestedEquations().last();
    const SampleResult free = sample(view, exactly(sines.f));
    // A lower limit, as for an F that is slow to evaluate, ends with bigger
    // cells that still follow the curve, and checks every place it could be.
    for (const qsizetype limit : {qsizetype(6000), qsizetype(12000), free.evaluations / 2}) {
        const SampleResult result = sample(view, exactly(sines.f), ImplicitPlotSampler::fineCellPx, limit);
        QVERIFY2(result.evaluations <= limit, qPrintable(QStringLiteral("%1 of %2").arg(result.evaluations).arg(limit)));
        QVERIFY(!result.incomplete);
        const double cell = qMax(result.cellSize.width(), result.cellSize.height());
        QVERIFY(cell > ImplicitPlotSampler::fineCellPx);
        const QString problem = verifyCurve(sines, view, result.curve, cell / 2, cell + coverageTolerancePx);
        QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("limit %1: %2").arg(limit).arg(problem)));
    }

    // A limit lowered during the pass stops splitting cells, and leaves
    // samples for the crossings.
    ImplicitPlotSampler sampler;
    sampler.start(view);
    qsizetype calls = 0;
    const ImplicitPlotSampler::Function counted = [&](double x, double y) {
        if (++calls == 4000)
            sampler.setEvaluationLimit(8000);
        return std::optional<double>(sines.f(x, y));
    };
    while (!sampler.atEnd())
        sampler.step(counted);
    QVERIFY2(sampler.evaluations() <= 8000, qPrintable(QString::number(sampler.evaluations())));
    QVERIFY(!sampler.incomplete());
    const double cell = qMax(sampler.cellSize().width(), sampler.cellSize().height());
    QString problem = verifyCurve(sines, view, sampler.takeCurve(), cell / 2, cell + coverageTolerancePx);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));

    // Without samples left for the crossings, the pass says that it is
    // incomplete and still draws no false lines.
    const SampleResult starved = sample(view, exactly(sines.f), ImplicitPlotSampler::fineCellPx, 0);
    QVERIFY(starved.incomplete);
    problem = verifyCurve(sines, view, starved.curve, accuracyTolerancePx, std::numeric_limits<double>::infinity());
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestImplicitPlotSampler::zeros_do_not_depend_on_scale()
{
    // Multiplying F by a constant other than zero changes no solution. Each
    // group gives the same points, through the evaluator of the plots. A
    // negative constant swaps the signs, and a zero counts as positive, so
    // it gives the same curve, only not in the same order.
    const QStringList groups[] = {
        {QStringLiteral("x^2 + y^2 = 1"), QStringLiteral("1e-30 * (x^2 + y^2 - 1) = 0"),
         QStringLiteral("1e30 * (x^2 + y^2 - 1) = 0")},
        {QStringLiteral("(x^2 + y^2 - 4)^2 = 0"), QStringLiteral("1e-30 * (x^2 + y^2 - 4)^2 = 0"),
         QStringLiteral("1e30 * (x^2 + y^2 - 4)^2 = 0")},
        {QStringLiteral("x^2 + y^2 = 0"), QStringLiteral("1e-30 * (x^2 + y^2) = 0"),
         QStringLiteral("1e30 * (x^2 + y^2) = 0")},
        {QStringLiteral("sin(x) + sin(y) = 0"), QStringLiteral("1e-30 * (sin(x) + sin(y)) = 0"),
         QStringLiteral("1e30 * (sin(x) + sin(y)) = 0")},
    };
    const QStringList negated[] = {
        {QStringLiteral("x^2 + y^2 = 1"), QStringLiteral("-1e30 * (x^2 + y^2 - 1) = 0")},
        {QStringLiteral("sin(x) + sin(y) = 0"), QStringLiteral("-1e-30 * (sin(x) + sin(y)) = 0")},
        {QStringLiteral("x^2 + y^2 = 0"), QStringLiteral("-1e30 * (x^2 + y^2) = 0")},
    };
    for (const Viewport& view : {Viewport{-10, 10, -10, 10, 640, 400}, Viewport{-2.6, 3.4, -2.2, 1.8, 300, 500}}) {
        const double xScale = view.width / (view.xMax - view.xMin);
        const double yScale = view.height / (view.yMax - view.yMin);
        for (const QStringList& group : groups) {
            QVector<QVector<QPointF>> expected;
            for (const QString& text : group) {
                PlotEvaluation evaluation(text);
                const SampleResult result = sample(view, [&](double x, double y) {
                    return std::optional<double>(evaluation(x, y));
                });
                QVERIFY2(!result.incomplete && result.areas.isEmpty(), qPrintable(text));
                const QVector<QVector<QPointF>> lines = polylines(result.curve);
                QVERIFY2(!lines.isEmpty(), qPrintable(text));
                if (expected.isEmpty()) {
                    expected = lines;
                    continue;
                }
                QVERIFY2(lines.size() == expected.size(),
                         qPrintable(QStringLiteral("%1: %2 lines, not %3").arg(text).arg(lines.size()).arg(expected.size())));
                for (qsizetype k = 0; k < lines.size(); ++k) {
                    QVERIFY2(lines.at(k).size() == expected.at(k).size(), qPrintable(text));
                    for (qsizetype p = 0; p < lines.at(k).size(); ++p) {
                        const QPointF delta = lines.at(k).at(p) - expected.at(k).at(p);
                        QVERIFY2(qAbs(delta.x()) * xScale < 1e-6 && qAbs(delta.y()) * yScale < 1e-6,
                                 qPrintable(QStringLiteral("%1 at %2").arg(text, describe(lines.at(k).at(p)))));
                    }
                }
            }
        }
        for (const QStringList& pair : negated) {
            // Each curve lies within the accuracy of the sampler of the other.
            QVector<QPointF> curves[2];
            for (int k = 0; k < 2; ++k) {
                PlotEvaluation evaluation(pair.at(k));
                curves[k] = sample(view, [&](double x, double y) {
                    return std::optional<double>(evaluation(x, y));
                }).curve;
                QVERIFY2(!curves[k].isEmpty(), qPrintable(pair.at(k)));
            }
            for (int k = 0; k < 2; ++k) {
                PointIndex other(view, 1);
                for (const QVector<QPointF>& line : polylines(curves[1 - k])) {
                    other.insert(line.first());
                    for (qsizetype p = 1; p < line.size(); ++p)
                        other.insertLine(line.at(p - 1), line.at(p));
                }
                for (const QVector<QPointF>& line : polylines(curves[k])) {
                    for (const QPointF& point : line) {
                        QVERIFY2(other.distance(point) <= accuracyTolerancePx,
                                 qPrintable(QStringLiteral("%1 at %2 is %3 px away").arg(pair.at(k), describe(point))
                                                .arg(other.distance(point))));
                    }
                }
            }
        }
    }
}

void TestImplicitPlotSampler::small_values_are_no_solutions()
{
    // Values that come close to zero, or are too small for a double, solve
    // nothing. Only a minimum that keeps falling toward zero is a solution.
    const QString expressions[] = {
        QStringLiteral("1e-30 = 0"),
        QStringLiteral("x^2 + y^2 + 1e-30 = 0"),
        QStringLiteral("exp(-1000) = 0"),
        QStringLiteral("x^2 + y^2 + exp(-1000) = 0"),
        QStringLiteral("(x - 5)^2 + (y - 5)^2 + 1e-20 = 0"),
        QStringLiteral("(y - x)^2 + 1e-24 = 0"),
    };
    for (const Viewport& view : {Viewport{-10, 10, -10, 10, 640, 400}, Viewport{-100, 100, -100, 100, 300, 500},
                                 Viewport{-0.001, 0.001, -0.001, 0.001, 640, 400}}) {
        for (const QString& text : expressions) {
            PlotEvaluation evaluation(text);
            const SampleResult result = sample(view, [&](double x, double y) {
                return std::optional<double>(evaluation(x, y));
            });
            const QString name = QStringLiteral("%1 in %2").arg(text).arg(view.xMax);
            QVERIFY2(result.hasValue, qPrintable(name));
            QVERIFY2(!result.incomplete, qPrintable(name));
            QVERIFY2(result.areas.isEmpty(), qPrintable(name));
            QVERIFY2(result.curve.isEmpty(),
                     qPrintable(name + QStringLiteral(" draws ") + describe(result.curve.value(0))));
        }
    }
    // The same minimum without the small value is a solution.
    for (const QString& text : {QStringLiteral("(x - 5)^2 + (y - 5)^2 = 0"), QStringLiteral("(y - x)^2 = 0")}) {
        PlotEvaluation evaluation(text);
        const SampleResult result = sample({-10, 10, -10, 10, 640, 400}, [&](double x, double y) {
            return std::optional<double>(evaluation(x, y));
        });
        QVERIFY2(!result.curve.isEmpty(), qPrintable(text));
    }
}

// The areas and polygons of a pass, filled black on white, one pixel for
// each pixel of the view.
QImage fillImage(const Viewport& view, const SampleResult& result)
{
    QImage image(int(view.width), int(view.height), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    const double xScale = view.width / (view.xMax - view.xMin);
    const double yScale = view.height / (view.yMax - view.yMin);
    painter.setTransform(QTransform(xScale, 0, 0, -yScale, -view.xMin * xScale, view.yMax * yScale));
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const QRectF& rect : result.areas)
        path.addRect(rect);
    for (const QPolygonF& polygon : result.polygons)
        path.addPolygon(polygon);
    painter.fillPath(path, Qt::black);
    return image;
}

void TestImplicitPlotSampler::inequalities_fill_their_regions_data()
{
    QTest::addColumn<int>("view");
    QTest::addColumn<int>("size");
    for (int v = 0; v < int(std::size(views)); ++v) {
        for (int s = 0; s < int(std::size(graphSizes)); ++s)
            QTest::addRow("%s, %s", views[v].name, graphSizes[s].name) << v << s;
    }
}

void TestImplicitPlotSampler::inequalities_fill_their_regions()
{
    QFETCH(int, view);
    QFETCH(int, size);
    const Viewport range = viewport(view, size);
    using Region = ImplicitPlotSampler::Region;
    struct Inequality {
        const char* text;
        // F, with the sides swapped for > and >=, so that the region has a
        // negative F, or one that is not positive.
        std::function<double(double, double)> f;
        Region region;
        std::function<bool(double, double)> holds;
        // Whether the boundary shows a curve.
        bool curve;
        // Distance along X, in pixels, to a line without values, next to
        // which the region stays empty for a cell.
        std::function<double(double x, double xScale)> gap = {};
    };
    const auto hyperbolic = [](double x, double y) { return x * y >= 1; };
    const Inequality inequalities[] = {
        {"x^2 + y^2 < 4", [](double x, double y) { return x * x + y * y - 4; }, Region::Negative,
         [](double x, double y) { return x * x + y * y < 4; }, true},
        {"y > sin(x)", [](double x, double y) { return std::sin(x) - y; }, Region::Negative,
         [](double x, double y) { return y > std::sin(x); }, true},
        {"x * y >= 1", [](double x, double y) { return 1 - x * y; }, Region::NotPositive, hyperbolic, true},
        // The region ends where sqrt(x) has no value.
        {"y < sqrt(x)", [](double x, double y) { return x < 0 ? undefined : y - std::sqrt(x); },
         Region::Negative, [](double x, double y) { return x >= 0 && y < std::sqrt(x); }, true},
        // A pole, across which F changes sign and the region changes too.
        {"y < 1/x", [](double x, double y) { return y - reciprocal(x); }, Region::Negative,
         [](double x, double y) { return x != 0 && y < 1 / x; }, true,
         [](double x, double xScale) { return qAbs(x) * xScale; }},
        // F is zero on a whole strip, which lies inside for <=, and jumps
        // where the region ends.
        {"floor(x) <= 0", [](double x, double) { return std::floor(x); }, Region::NotPositive,
         [](double x, double) { return x < 1; }, range.xMin < 1 && range.xMax > 1},
        {"sin(x) + sin(y) > 0", [](double x, double y) { return -std::sin(x) - std::sin(y); }, Region::Negative,
         [](double x, double y) { return std::sin(x) + std::sin(y) > 0; }, true},
        {"0 <= 0", [](double, double) { return 0.0; }, Region::NotPositive, [](double, double) { return true; },
         false},
        {"1 < 0", [](double, double) { return 1.0; }, Region::Negative, [](double, double) { return false; }, false},
        // Zeros without a sign change: a line left out of the plane, a line
        // that is all of the region, and no region at all.
        {"-(y - x)^2 < 0", [](double x, double y) { return -(y - x) * (y - x); }, Region::Negative,
         [](double x, double y) { return x != y; }, true},
        {"(y - x)^2 <= 0", [](double x, double y) { return (y - x) * (y - x); }, Region::NotPositive,
         [](double, double) { return false; }, true},
        {"(y - x)^2 < 0", [](double x, double y) { return (y - x) * (y - x); }, Region::Negative,
         [](double, double) { return false; }, false},
        {"x^2 + y^2 > 0", [](double x, double y) { return -(x * x + y * y); }, Region::Negative,
         [](double x, double y) { return x != 0 || y != 0; }, range.xMin < 0 && range.xMax > 0},
    };
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    for (const Inequality& inequality : inequalities) {
        const QString name = QLatin1String(inequality.text);
        const SampleResult result = sample(range, exactly(inequality.f), ImplicitPlotSampler::fineCellPx, -1,
                                           inequality.region);
        QVERIFY2(result.evaluations <= ImplicitPlotSampler::maxEvaluations(range.width, range.height),
                 qPrintable(name));
        QVERIFY2(!result.incomplete, qPrintable(name));
        QVERIFY2(boundaryOf(result).isEmpty() != inequality.curve, qPrintable(name));
        // A strict inequality leaves its whole boundary out, and an inclusive
        // one keeps it, apart from where F jumps past zero, as floor(x) does
        // at x = 1, where it is 1.
        if (inequality.region == Region::NotPositive) {
            for (const QPointF& point : result.dashedCurve) {
                const bool jump = name == QLatin1String("floor(x) <= 0") && qAbs(point.x() - 1) * xScale < 0.5;
                QVERIFY2(std::isnan(point.x()) || jump, qPrintable(name + QStringLiteral(" at ") + describe(point)));
            }
        }
        // Pixels more than two pixels from the boundary are filled inside
        // the region and empty outside it, or more than a cell where cells
        // stay bigger.
        const QImage image = fillImage(range, result);
        const double cell = qMax(result.cellSize.width(), result.cellSize.height());
        const double marginPx = result.limited ? cell + 1 : 2;
        for (int py = 0; py < image.height(); py += 2) {
            for (int px = 0; px < image.width(); px += 2) {
                const double x = range.xMin + (px + 0.5) / xScale;
                const double y = range.yMax - (py + 0.5) / yScale;
                const bool inside = inequality.holds(x, y);
                bool clear = !inequality.gap || inequality.gap(x, xScale) > marginPx + ImplicitPlotSampler::baseCellPx;
                for (int k = 0; k < 8 && clear; ++k) {
                    const double angle = k * pi / 4;
                    clear = inequality.holds(x + marginPx * std::cos(angle) / xScale,
                                             y + marginPx * std::sin(angle) / yScale) == inside;
                }
                if (!clear)
                    continue;
                QVERIFY2((qGray(image.pixel(px, py)) < 128) == inside,
                         qPrintable(QStringLiteral("%1 at %2 should be %3").arg(name, describe(QPointF(x, y)))
                                        .arg(inside ? QStringLiteral("filled") : QStringLiteral("empty"))));
            }
        }
    }
    // The boundary follows the curve of the equation as closely.
    for (const Equation& equation : requestedEquations()) {
        for (const Region region : {Region::Negative, Region::NotPositive}) {
            const SampleResult boundary = sample(range, exactly(equation.f), ImplicitPlotSampler::fineCellPx, -1,
                                                 region);
            const double cell = qMax(boundary.cellSize.width(), boundary.cellSize.height());
            const bool fine = cell <= ImplicitPlotSampler::fineCellPx;
            QVERIFY(region == Region::Negative ? boundary.curve.isEmpty() : boundary.dashedCurve.isEmpty());
            const QString problem = verifyCurve(equation, range, boundaryOf(boundary), fine ? accuracyTolerancePx : cell / 2,
                                                fine ? coverageTolerancePx : cell + coverageTolerancePx);
            QVERIFY2(problem.isEmpty(), qPrintable(equation.expression + QStringLiteral(": ") + problem));
        }
    }
}

namespace {

// The angle of a point, from zero to below a full turn.
double turnAngle(double x, double y)
{
    const double angle = std::atan2(y, x);
    return angle < 0 ? angle + 2 * pi : angle;
}

struct PolarBound {
    const char* name;
    // Negative where the region lies, NaN where nothing does.
    std::function<double(double x, double y)> f;
};

const QVector<PolarBound>& unevenBounds()
{
    static const QVector<PolarBound> bounds{
        {"abs(sin(1/θ))", [](double x, double y) {
             const double t = turnAngle(x, y);
             return t == 0 ? undefined : std::hypot(x, y) - std::abs(std::sin(1 / t));
         }},
        {"abs(sin(1/(θ - π)))", [](double x, double y) {
             const double t = turnAngle(x, y) - pi;
             return t == 0 ? undefined : std::hypot(x, y) - std::abs(std::sin(1 / t));
         }},
        {"outside abs(sin(1/θ))", [](double x, double y) {
             const double t = turnAngle(x, y);
             return t == 0 ? undefined : std::abs(std::sin(1 / t)) - std::hypot(x, y);
         }},
        {"abs(sin(100*θ))", [](double x, double y) {
             return std::hypot(x, y) - std::abs(std::sin(100 * turnAngle(x, y)));
         }},
    };
    return bounds;
}

bool fills(const ImplicitPlotSampler& sampler, const QPointF& point)
{
    return std::any_of(sampler.areas().cbegin(), sampler.areas().cend(),
                       [&](const QRectF& rect) { return rect.contains(point); })
        || std::any_of(sampler.polygons().cbegin(), sampler.polygons().cend(), [&](const QPolygonF& polygon) {
               return polygon.boundingRect().contains(point) && polygon.containsPoint(point, Qt::WindingFill);
           });
}

}

void TestImplicitPlotSampler::uneven_cells_fill_only_what_their_samples_tell_data()
{
    QTest::addColumn<int>("bound");
    QTest::addColumn<QRectF>("area");
    QTest::addColumn<int>("limit");
    const auto rows = [](int bound, const char* name, const QRectF& area) {
        // The whole budget, and parts of it, which leave cells unchecked.
        for (const int limit : {200000, 30000, 12000, 8000})
            QTest::addRow("%s, %s, %d samples", unevenBounds().at(bound).name, name, limit) << bound << area << limit;
    };
    const QRectF cut(QPointF(0.46, -0.008), QPointF(0.92, 0.021));
    const QRectF closer(QPointF(0.69, 0.0009), QPointF(0.71, 0.0021));
    const QRectF full(QPointF(-2.4, -2.4), QPointF(2.4, 2.4));
    const QRectF across(QPointF(-0.4, -0.06), QPointF(1.1, 0.05));
    rows(0, "cut", cut);
    rows(0, "closer", closer);
    rows(0, "full", full);
    rows(0, "across", across);
    rows(1, "cut", QRectF(QPointF(-0.92, -0.021), QPointF(-0.46, 0.021)));
    rows(2, "cut", cut);
    rows(2, "across", across);
    rows(3, "across", across);
    rows(3, "origin", QRectF(QPointF(-0.17, -0.16), QPointF(0.17, 0.16)));
}

void TestImplicitPlotSampler::uneven_cells_fill_only_what_their_samples_tell()
{
    QFETCH(int, bound);
    QFETCH(QRectF, area);
    QFETCH(int, limit);
    const auto& f = unevenBounds().at(bound).f;
    const QSizeF size(734, 457);
    const ImplicitPlotSampler::Viewport view{area.left(), area.right(), area.top(), area.bottom(), size.width(), size.height()};
    const ImplicitPlotSampler::Function function = [&](double x, double y) { return std::optional(f(x, y)); };
    const auto run = [&](bool check) {
        auto sampler = std::make_unique<ImplicitPlotSampler>();
        sampler->start(view, ImplicitPlotSampler::fineCellPx, ImplicitPlotSampler::Region::Negative);
        sampler->setPolarAngles(true);
        if (check)
            sampler->checkUnevenCells();
        sampler->setEvaluationLimit(limit);
        while (!sampler->atEnd()) {
            if (!sampler->step(function))
                break;
        }
        return sampler;
    };
    const auto sampler = run(true);
    QVERIFY(sampler->atEnd());
    QVERIFY(sampler->unresolved());
    QVERIFY(sampler->limited());
    QVERIFY(sampler->evaluations() <= limit + 8);

    // Points farther from the boundary than a stroke shows must lie on the
    // side that the fill says. The others can lie on either side.
    const double xPixel = area.width() / size.width();
    const double yPixel = area.height() / size.height();
    const auto holds = [&](double x, double y) { return f(x, y) < 0; };
    const auto count = [&](const ImplicitPlotSampler& result, int& wrong, int& shown, int& inside) {
        wrong = shown = inside = 0;
        constexpr int columns = 90;
        constexpr int rows = 70;
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < columns; ++i) {
                const double x = area.left() + (i + 0.37) / columns * area.width();
                const double y = area.top() + (j + 0.61) / rows * area.height();
                const bool truth = holds(x, y);
                bool clear = true;
                for (int k = 0; k < 24 && clear; ++k) {
                    const double angle = 2 * pi * k / 24;
                    for (const double reach : {0.25, 0.5, 0.75, 1.0})
                        clear = clear && holds(x + reach * xPixel * std::cos(angle), y + reach * yPixel * std::sin(angle)) == truth;
                }
                if (!clear)
                    continue;
                const bool filled = fills(result, {x, y});
                wrong += filled && !truth;
                inside += truth;
                shown += filled && truth;
            }
        }
    };
    int wrong = 0;
    int shown = 0;
    int inside = 0;
    count(*sampler, wrong, shown, inside);
    // A tenth of a percent of the points is far below what the samples
    // alone get wrong near the cut.
    QVERIFY2(wrong <= 6, qPrintable(QStringLiteral("%1 wrong, %2 of %3 shown").arg(wrong).arg(shown).arg(inside)));

    // The same view gives the same result.
    const auto again = run(true);
    QCOMPARE(again->areas(), sampler->areas());
    QCOMPARE(again->polygons(), sampler->polygons());
    QCOMPARE(again->evaluations(), sampler->evaluations());
}

void TestImplicitPlotSampler::smooth_cells_need_no_check_data()
{
    QTest::addColumn<int>("shape");
    QTest::newRow("circle") << 0;
    QTest::newRow("jump") << 1;
    QTest::newRow("pole") << 2;
    QTest::newRow("domain edge") << 3;
    QTest::newRow("lobes") << 4;
    QTest::newRow("tiny circle") << 5;
    QTest::newRow("excluded point") << 6;
    QTest::newRow("cusp") << 7;
    QTest::newRow("half plane at the cut") << 8;
}

void TestImplicitPlotSampler::smooth_cells_need_no_check()
{
    QFETCH(int, shape);
    const ImplicitPlotSampler::Function function = [shape](double x, double y) -> std::optional<double> {
        const double r = std::hypot(x, y);
        switch (shape) {
        case 0:
            return r - 2;
        case 1:
            return r - 1 - std::floor(turnAngle(x, y));
        case 2:
            return r - reciprocal(turnAngle(x, y) - 1);
        case 3:
            return std::cos(turnAngle(x, y)) < 0 ? undefined : r - std::sqrt(std::cos(turnAngle(x, y)));
        case 4:
            return r - 2 * std::cos(3 * turnAngle(x, y));
        case 5:
            return r - 0.02;
        case 6:
            return -r;
        case 7:
            return std::sqrt(std::abs(x)) - std::sqrt(std::abs(y));
        default:
            return turnAngle(x, y) - 1;
        }
    };
    const auto run = [&](bool check) {
        auto sampler = std::make_unique<ImplicitPlotSampler>();
        sampler->start({-3.1, 3.2, -2.9, 3.3, 640, 480}, ImplicitPlotSampler::fineCellPx, ImplicitPlotSampler::Region::Negative);
        sampler->setPolarAngles(true);
        if (check)
            sampler->checkUnevenCells();
        while (!sampler->atEnd())
            sampler->step(function);
        return sampler;
    };
    const auto plain = run(false);
    const auto checked = run(true);
    QVERIFY(!checked->unresolved());
    QCOMPARE(checked->limited(), plain->limited());
    QCOMPARE(checked->curve().size(), plain->curve().size());
    QCOMPARE(checked->dashedCurve().size(), plain->dashedCurve().size());
    QCOMPARE(checked->areas(), plain->areas());
    QCOMPARE(checked->polygons(), plain->polygons());
}

void TestImplicitPlotSampler::values_too_large_draw_no_false_lines()
{
    // Values past the range of a double keep their sign but not their size.
    const double infinity = std::numeric_limits<double>::infinity();
    const Viewport view = viewport(0, 0);
    const double xScale = view.width / (view.xMax - view.xMin);
    // exp(1/x) + y = 0: F jumps from y to an overflow at x = 0, with no zero
    // there. Elsewhere it has finite zeros where exp(1/x) = -y.
    const auto jump = [](double x, double y) {
        if (x == 0)
            return undefined;
        const double e = 1 / x;
        return (e > 700 ? std::numeric_limits<double>::infinity() : std::exp(e)) + y;
    };
    SampleResult result = sample(view, exactly(jump));
    QVERIFY(!result.incomplete);
    for (const QVector<QPointF>& line : polylines(result.curve)) {
        for (qsizetype k = 1; k < line.size(); ++k) {
            // No line runs along x = 0, where F jumps.
            const QPointF a = line.at(k - 1);
            const QPointF b = line.at(k);
            QVERIFY2(!(qAbs(a.x()) * xScale < 0.5 && qAbs(b.x()) * xScale < 0.5 && a != b),
                     qPrintable(describe(a) + QStringLiteral(" to ") + describe(b)));
        }
        // Points of the curve solve the equation, as far as a double tells.
        for (const QPointF& point : line) {
            if (point.x() > 0.002)
                QVERIFY2(qAbs(std::exp(1 / point.x()) + point.y()) < 0.05 * qMax(1.0, qAbs(point.y())),
                         qPrintable(describe(point)));
        }
    }
    QVERIFY(!result.curve.isEmpty());

    // A minimum next to values that overflow is no zero.
    result = sample(view, exactly([](double x, double y) {
        const double e = 1e6 * (x * x + y * y);
        return e > 700 ? std::numeric_limits<double>::infinity() : std::exp(e);
    }));
    QVERIFY(result.curve.isEmpty());

    // F with only its sign left, as for 1e400 * (x^2 + y^2 - 1) = 0, cannot
    // tell a zero from a pole. It draws no line, and says so.
    result = sample(view, exactly([infinity](double x, double y) {
        const double f = x * x + y * y - 1;
        return f == 0 ? 0.0 : std::copysign(infinity, f);
    }));
    QVERIFY(result.overflow);
    for (const QVector<QPointF>& line : polylines(result.curve))
        QVERIFY2(line.size() == 1, qPrintable(describe(line.first())));
    // The evaluator keeps the size of values past the range of a double, and
    // never turns one into an infinity or a zero.
    PlotEvaluation large(QStringLiteral("1e400 * (x^2 + y^2 - 1) = 0"));
    ImplicitPlotSampler::WideValue wide = large.wide(0.5, 0.5);
    QCOMPARE(wide.mantissa, -5.0);
    QCOMPARE(wide.exponent, 399);
    wide = large.wide(1, 0);
    QCOMPARE(wide.mantissa, 0.0);
    wide = PlotEvaluation(QStringLiteral("1e-400 * (x^2 + y^2 - 1) = 0")).wide(2, 0.5);
    QCOMPARE(wide.mantissa, 3.25);
    QCOMPARE(wide.exponent, -400);
    QVERIFY(std::isnan(PlotEvaluation(QStringLiteral("sqrt(x) = y")).wide(-1, 0).mantissa));
    // Values more than about 600 powers of ten apart in one view keep only
    // their sign. Lines are left out rather than drawn wrong.
    PlotEvaluation spread(QStringLiteral("exp(1000 * x) * (x^2 + y^2 - 1) = 0"));
    result = sample({-3, 3, -2, 2, 360, 240}, spread.pass());
    QVERIFY(result.overflow);
    for (const QVector<QPointF>& line : polylines(result.curve)) {
        for (const QPointF& point : line)
            QVERIFY2(qAbs(point.x() * point.x() + point.y() * point.y() - 1) < 0.05, qPrintable(describe(point)));
    }

    // One pass divides all values by the power of ten of the first one.
    ImplicitPlotSampler::Scale scale;
    QCOMPARE(scale({0, 0}), 0.0);
    QCOMPARE(scale({-5, 399}), -5.0);
    QCOMPARE(scale({3, 401}), 300.0);
    QCOMPARE(scale({2, 100}), 2e-299);
    QCOMPARE(scale({7, 800}), infinity);
    QCOMPARE(scale({-7, 800}), -infinity);
    QCOMPARE(scale({4, -400}), std::numeric_limits<double>::denorm_min());
    QCOMPARE(scale({-4, -400}), -std::numeric_limits<double>::denorm_min());
    QVERIFY(std::isnan(scale({undefined, 0})));
}

void TestImplicitPlotSampler::inequalities_follow_their_relation_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("view");
    const char* rows[] = {"x^2+y^2<1", "x^2+y^2<=1", "x^2+y^2>1", "x^2+y^2>=1", "x^2+y^2<=0", "x^2+y^2<0",
                          "x^2+y^2>0", "x^2+y^2>=0", "x^2<1", "x^2>=1", "x/x>0", "y<sqrt(x)", "y>1/x", "0<1",
                          "1<0", "0<=0", "0<0"};
    for (int r = 0; r < int(std::size(rows)); ++r) {
        for (int v = 0; v < 2; ++v)
            QTest::addRow("%s, %s", rows[r], v == 0 ? "same scales" : "own scales") << r << v;
    }
}

void TestImplicitPlotSampler::inequalities_follow_their_relation()
{
    QFETCH(int, row);
    QFETCH(int, view);
    // The second view has much more pixels for each unit of Y than of X.
    const Viewport range = view == 0 ? Viewport{-3, 3, -2, 2, 360, 240} : Viewport{-3, 3, -1, 1, 240, 360};
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    enum class Boundary { None, Origin, Curve };
    const auto circle = requestedEquations().first();
    const Equation lines{QStringLiteral("x = ±1"), {}, {}, [](const QRectF& area, double, double dy) {
        return lineX(1, area, dy) + lineX(-1, area, dy);
    }, {}};
    // The region of y < sqrt(x) ends at the edge of the domain too, along
    // x = 0 below the origin.
    const Equation root{QStringLiteral("y = sqrt(x)"), {}, {}, [](const QRectF& area, double dx, double dy) {
        QVector<QPointF> points = parametric([](double t) { return QPointF(t * t, t); }, 0, 10, area, dx, dy);
        for (const QPointF& point : lineX(0, area, dy)) {
            if (point.y() <= 0)
                points.append(point);
        }
        return points;
    }, [](double x, double, double xScale, double) { return x * xScale < 1.5; }};
    const auto hyperbola = std::find_if(otherEquations().cbegin(), otherEquations().cend(),
                                        [](const Equation& e) { return e.name == QLatin1String("reciprocal"); });
    // The line without values bounds the region where it holds on both
    // sides, as for x/x > 0, and where it holds on one side only, as at the
    // pole of 1/x for y > 1/x.
    const Equation axisLine{QStringLiteral("x = 0"), {}, {}, [](const QRectF& area, double, double dy) {
        return lineX(0, area, dy);
    }, {}};
    const Equation hyperbolaAndAxis{QStringLiteral("y = 1/x and x = 0"), {}, {},
                                    [&](const QRectF& area, double dx, double dy) {
                                        return hyperbola->points(area, dx, dy) + lineX(0, area, dy);
                                    },
                                    {}};
    struct Expected {
        const char* text;
        std::function<bool(double, double)> holds;
        Boundary boundary;
        const Equation* curve;
        // Distance along X, in pixels, to a line without values.
        std::function<double(double x)> gap;
    };
    const auto none = [](double, double) { return false; };
    const auto all = [](double, double) { return true; };
    const auto disk = [](double x, double y) { return x * x + y * y < 1; };
    const auto outside = [](double x, double y) { return x * x + y * y > 1; };
    const Expected table[] = {
        {"x^2+y^2<1", disk, Boundary::Curve, &circle, {}},
        {"x^2+y^2<=1", disk, Boundary::Curve, &circle, {}},
        {"x^2+y^2>1", outside, Boundary::Curve, &circle, {}},
        {"x^2+y^2>=1", outside, Boundary::Curve, &circle, {}},
        {"x^2+y^2<=0", none, Boundary::Origin, nullptr, {}},
        {"x^2+y^2<0", none, Boundary::None, nullptr, {}},
        {"x^2+y^2>0", all, Boundary::Origin, nullptr, {}},
        {"x^2+y^2>=0", all, Boundary::None, nullptr, {}},
        {"x^2<1", [](double x, double) { return qAbs(x) < 1; }, Boundary::Curve, &lines, {}},
        {"x^2>=1", [](double x, double) { return qAbs(x) > 1; }, Boundary::Curve, &lines, {}},
        {"x/x>0", [](double x, double) { return x != 0; }, Boundary::Curve, &axisLine, {}},
        {"y<sqrt(x)", [](double x, double y) { return x >= 0 && y < std::sqrt(x); }, Boundary::Curve, &root, {}},
        {"y>1/x", [](double x, double y) { return x != 0 && y > 1 / x; }, Boundary::Curve, &hyperbolaAndAxis, {}},
        {"0<1", all, Boundary::None, nullptr, {}},
        {"1<0", none, Boundary::None, nullptr, {}},
        {"0<=0", all, Boundary::None, nullptr, {}},
        {"0<0", none, Boundary::None, nullptr, {}},
    };
    const Expected& expected = table[row];
    const QString name = QLatin1String(expected.text);
    PlotEvaluation evaluation(name);
    const SampleResult result = sampleComparisons(range, evaluation.comparisonPass(), evaluation.region());
    QVERIFY(!result.incomplete);
    QVERIFY(!result.limited);
    QVERIFY(!result.overflow);

    // The region, away from its boundary.
    const QImage image = fillImage(range, result);
    constexpr double marginPx = 2;
    for (int py = 0; py < image.height(); py += 2) {
        for (int px = 0; px < image.width(); px += 2) {
            const double x = range.xMin + (px + 0.5) / xScale;
            const double y = range.yMax - (py + 0.5) / yScale;
            if (expected.gap && expected.gap(x) <= marginPx + ImplicitPlotSampler::baseCellPx)
                continue;
            const bool inside = expected.holds(x, y);
            bool clear = true;
            for (int k = 0; k < 8 && clear; ++k) {
                clear = expected.holds(x + marginPx * std::cos(k * pi / 4) / xScale,
                                       y + marginPx * std::sin(k * pi / 4) / yScale) == inside;
            }
            if (clear) {
                QVERIFY2((qGray(image.pixel(px, py)) < 128) == inside,
                         qPrintable(QStringLiteral("%1 at %2").arg(name, describe(QPointF(x, y)))));
            }
        }
    }

    // The boundary, dashed where it is not part of the region: all of it
    // for < and >, apart from where the domain ends below the origin for
    // y < sqrt(x), and none of it for <= and >=.
    const QVector<QPointF> boundary = boundaryOf(result);
    const QVector<QVector<QPointF>> lines_ = polylines(boundary);
    if (name.contains(QLatin1Char('='))) {
        QVERIFY2(result.dashedCurve.isEmpty(), qPrintable(describe(result.dashedCurve.value(0))));
    } else {
        for (const QPointF& point : result.curve) {
            QVERIFY2(std::isnan(point.x())
                         || (name == QLatin1String("y<sqrt(x)") && qAbs(point.x()) * xScale < 1
                             && point.y() * yScale < 1),
                     qPrintable(describe(point)));
        }
    }
    switch (expected.boundary) {
    case Boundary::None:
        QVERIFY2(boundary.isEmpty(), qPrintable(describe(boundary.value(0))));
        break;
    case Boundary::Origin:
        QCOMPARE(lines_.size(), 1);
        QCOMPARE(lines_.first().size(), 1);
        QVERIFY(qAbs(lines_.first().first().x()) * xScale < 0.5 && qAbs(lines_.first().first().y()) * yScale < 0.5);
        break;
    case Boundary::Curve: {
        const QString problem = verifyCurve(*expected.curve, range, boundary, accuracyTolerancePx,
                                            coverageTolerancePx);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        break;
    }
    }
}

void TestImplicitPlotSampler::equivalent_relations_draw_the_same()
{
    // Each pair has the same solutions: with the sides swapped, multiplied
    // by a positive factor, or by a negative one with the relation turned,
    // also past the range of a double.
    const std::pair<const char*, const char*> pairs[] = {
        {"x^2+y^2<1", "1>x^2+y^2"},
        {"x^2+y^2<1", "3*(x^2+y^2)<3"},
        {"x^2+y^2<1", "-2*(x^2+y^2)>-2"},
        {"x^2+y^2<=1", "1e400*(x^2+y^2)<=1e400"},
        {"x^2+y^2>=1", "1e-400*(x^2+y^2-1)>=0"},
        {"x^2+y^2>1", "-1e400*(x^2+y^2-1)<0"},
        {"y>=sin(x)", "-5*y<=-5*sin(x)"},
        {"y>sin(x)", "sin(x)<y"},
        {"x^2+y^2=1", "1e400*(x^2+y^2-1)=0"},
        {"x^2+y^2=1", "1e-400*(x^2+y^2-1)=0"},
        {"x^2+y^2=0", "1e-400*(x^2+y^2)=0"},
    };
    for (const Viewport& view : {Viewport{-3, 3, -2, 2, 360, 240}, Viewport{-3, 3, -1, 1, 240, 360}}) {
        for (const auto& [first, second] : pairs) {
            SampleResult results[2];
            const char* texts[2] = {first, second};
            for (int k = 0; k < 2; ++k) {
                PlotEvaluation evaluation{QString::fromLatin1(texts[k])};
                results[k] = sample(view, evaluation.pass(), ImplicitPlotSampler::fineCellPx, -1, evaluation.region());
                QVERIFY2(!results[k].incomplete && !results[k].overflow, texts[k]);
            }
            const QString name = QStringLiteral("%1 and %2").arg(QLatin1String(first), QLatin1String(second));
            // Each curve lies within the accuracy of the sampler of the other.
            PointIndex curves[2] = {PointIndex(view, 1), PointIndex(view, 1)};
            for (int k = 0; k < 2; ++k) {
                for (const QVector<QPointF>& line : polylines(results[k].curve)) {
                    curves[k].insert(line.first());
                    for (qsizetype p = 1; p < line.size(); ++p)
                        curves[k].insertLine(line.at(p - 1), line.at(p));
                }
            }
            for (int k = 0; k < 2; ++k) {
                QCOMPARE(results[k].curve.isEmpty(), results[1 - k].curve.isEmpty());
                for (const QVector<QPointF>& line : polylines(results[k].curve)) {
                    for (const QPointF& point : line) {
                        QVERIFY2(curves[1 - k].distance(point) <= accuracyTolerancePx,
                                 qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                    }
                }
            }
            // The regions differ at most in pixels on the boundary.
            const QImage images[2] = {fillImage(view, results[0]), fillImage(view, results[1])};
            const double xScale = view.width / (view.xMax - view.xMin);
            const double yScale = view.height / (view.yMax - view.yMin);
            for (int py = 0; py < images[0].height(); ++py) {
                for (int px = 0; px < images[0].width(); ++px) {
                    if (images[0].pixel(px, py) == images[1].pixel(px, py))
                        continue;
                    const QPointF point(view.xMin + (px + 0.5) / xScale, view.yMax - (py + 0.5) / yScale);
                    QVERIFY2(curves[0].distance(point) <= 1.5,
                             qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                }
            }
        }
    }
}

void TestImplicitPlotSampler::rough_passes_follow_the_curve()
{
    // The rough pass stops at bigger cells, but the same grid, so the full
    // pass reuses its values.
    for (const Equation& equation : requestedEquations()) {
        for (int v : {0, 1, 4}) {
            const Viewport view = viewport(v, 0);
            const SampleResult rough = sample(view, exactly(equation.f), ImplicitPlotSampler::roughCellPx);
            QVERIFY(rough.cellSize.width() <= ImplicitPlotSampler::roughCellPx);
            QVERIFY(rough.cellSize.height() <= ImplicitPlotSampler::roughCellPx);
            // Where both branches of a crossing pass through the same cell,
            // its corners can all have the same sign. The gap stays within
            // the cell.
            const QString problem = verifyCurve(equation, view, rough.curve, 2, ImplicitPlotSampler::roughCellPx);
            QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("%1, %2: %3")
                                                       .arg(equation.expression, QLatin1String(views[v].name), problem)));
            QSet<QPair<double, double>> roughPoints;
            ImplicitPlotSampler sampler;
            sampler.start(view, ImplicitPlotSampler::roughCellPx);
            const ImplicitPlotSampler::Function record = [&](double x, double y) {
                roughPoints.insert({x, y});
                return std::optional<double>(equation.f(x, y));
            };
            while (!sampler.atEnd())
                sampler.step(record);
            qsizetype reused = 0;
            ImplicitPlotSampler full;
            full.start(view);
            const ImplicitPlotSampler::Function check = [&](double x, double y) {
                reused += roughPoints.contains({x, y});
                return std::optional<double>(equation.f(x, y));
            };
            while (!full.atEnd())
                full.step(check);
            QVERIFY2(reused * 10 >= roughPoints.size() * 9,
                     qPrintable(QStringLiteral("%1 of %2 reused").arg(reused).arg(roughPoints.size())));
        }
    }
}

void TestImplicitPlotSampler::dense_curves_stay_within_limits()
{
    const std::function<double(double, double)> functions[] = {
        [](double x, double y) { return std::sin(5 * x) + std::sin(5 * y); },
        [](double x, double y) { return std::sin(x * y); },
        [](double x, double y) { return std::tan(x * y); },
        [](double x, double y) { return std::floor(10 * x) - std::floor(10 * y) + 0.5; },
        [](double x, double y) {
            // A fixed pseudo-random value for each point.
            quint64 bits = qHash(ImplicitPlotSampler::Point{x, y}, 7);
            bits = (bits ^ (bits >> 31)) * 0x9e3779b97f4a7c15ULL;
            return double(bits >> 11) / double(1ULL << 53) - 0.5;
        },
        [](double x, double y) { return std::fmod(std::abs(x * y) * 100, 1) < 0.5 ? x - y : undefined; },
    };
    for (const auto& function : functions) {
        for (int v = 0; v < int(std::size(views)); ++v) {
            for (int s = 0; s < int(std::size(graphSizes)); ++s) {
                const Viewport view = viewport(v, s);
                const SampleResult result = sample(view, exactly(function));
                QVERIFY2(result.evaluations <= ImplicitPlotSampler::maxEvaluations(view.width, view.height),
                         qPrintable(QStringLiteral("%1 evaluations in %2").arg(result.evaluations)
                                        .arg(QLatin1String(views[v].name))));
                QCOMPARE(result.evaluations, result.calls);
            }
        }
    }
}

void TestImplicitPlotSampler::sampling_stops_with_the_function()
{
    ImplicitPlotSampler sampler;
    sampler.start({-10, 10, -10, 10, 640, 400});
    int calls = 0;
    const ImplicitPlotSampler::Function function = [&](double x, double y) -> std::optional<double> {
        if (++calls > 100)
            return std::nullopt;
        return x * x + y * y - 1;
    };
    int steps = 0;
    while (!sampler.atEnd() && sampler.step(function))
        ++steps;
    QVERIFY(!sampler.atEnd());
    QCOMPARE(calls, 101);
    QCOMPARE(steps, 100);
    QCOMPARE(sampler.evaluations(), 100);
}

void TestImplicitPlotSampler::views_reuse_grid_points()
{
    // The grid is tied to the axes. After a pan, or a zoom by a power of
    // two, the points of the first grid that stay in view are the same.
    const auto gridPoints = [](const Viewport& view) {
        QSet<QPair<double, double>> points;
        ImplicitPlotSampler sampler;
        sampler.start(view);
        const ImplicitPlotSampler::Function record = [&](double x, double y) {
            points.insert({x, y});
            return std::optional<double>(x - y);
        };
        while (!sampler.atEnd())
            sampler.step(record);
        return points;
    };
    const QSet<QPair<double, double>> original = gridPoints({-10, 10, -10, 10, 640, 400});
    const QSet<QPair<double, double>> panned = gridPoints({-7.3, 12.7, -8.9, 11.1, 640, 400});
    const QSet<QPair<double, double>> zoomed = gridPoints({-5, 5, -5, 5, 640, 400});
    const double xStep = PlotSampler::gridStepFor(20, 640 / 16);
    const double yStep = PlotSampler::gridStepFor(20, 400 / 16);
    for (const auto& [x, y] : original) {
        // Points of the first grid.
        if (std::fmod(x, xStep) != 0 || std::fmod(y, yStep) != 0)
            continue;
        if (x >= -7.3 && x <= 10 && y >= -8.9 && y <= 10)
            QVERIFY2(panned.contains({x, y}), qPrintable(describe(QPointF(x, y))));
        if (x >= -5 && x <= 5 && y >= -5 && y <= 5)
            QVERIFY2(zoomed.contains({x, y}), qPrintable(describe(QPointF(x, y))));
    }
}

namespace {

// What a chain should show: where it holds, and where its boundary is
// dashed. holds() is exact, so a boundary lies where it changes.
struct ChainRow {
    const char* text;
    std::function<bool(double, double)> holds;
    std::function<bool(double, double)> dashed;
    // Lines and points of the boundary where holds() shows no change, as a
    // line that is all of the region or a line left out of it.
    CurvePoints lines = {};
    // Corners, near which the boundary may cut across a cell or change its
    // style a cell early.
    QVector<QPointF> corners = {};
    // Places where the boundary may stay undrawn, such as next to points
    // without a value.
    std::function<bool(double x, double y, double xScale, double yScale)> mayMiss = {};
};

const QVector<ChainRow>& chainRows()
{
    const auto none = [](double, double) { return false; };
    const auto all = [](double, double) { return true; };
    const auto radius2 = [](double x, double y) { return x * x + y * y; };
    static const QVector<ChainRow> rows = {
        {"-1 < x < 1", [](double x, double) { return -1 < x && x < 1; }, all},
        {"-1 < x <= 1", [](double x, double) { return -1 < x && x <= 1; }, [](double x, double) { return x < 0; }},
        {"0 <= y <= x^2", [](double x, double y) { return 0 <= y && y <= x * x; }, none, {}, {{0, 0}}},
        {"x^2 <= y <= 4", [](double x, double y) { return x * x <= y && y <= 4; }, none, {}, {{-2, 4}, {2, 4}}},
        {"1 < x^2+y^2 < 4", [=](double x, double y) { return 1 < radius2(x, y) && radius2(x, y) < 4; }, all},
        {"4 >= x^2+y^2 >= 1", [=](double x, double y) { return 4 >= radius2(x, y) && radius2(x, y) >= 1; }, none},
        {"1 ≤ x^2+y^2 < 4", [=](double x, double y) { return 1 <= radius2(x, y) && radius2(x, y) < 4; },
         [=](double x, double y) { return radius2(x, y) > 2.5; }},
        {"1 <= x <= 1", none, none, [](const QRectF& area, double, double dy) { return lineX(1, area, dy); }},
        {"1 < x <= 1", none, none},
        {"2 < x < 1", none, all},
        {"0 < 1 < 2", all, all},
        {"0 < 1 > 2", none, all},
        {"-1 < 1/x < 1", [](double x, double) { return x != 0 && -1 < 1 / x && 1 / x < 1; }, all},
        {"0 < y < sqrt(x)", [](double x, double y) { return x >= 0 && 0 < y && y < std::sqrt(x); }, all, {}, {{0, 0}},
         [](double x, double, double xScale, double) { return x * xScale < 2; }},
        {"0 < x < y < 2", [](double x, double y) { return 0 < x && x < y && y < 2; }, all, {},
         {{0, 0}, {0, 2}, {2, 2}}},
        {"0 < x < y < x+y < 5", [](double x, double y) { return 0 < x && x < y && y < x + y && x + y < 5; }, all,
         {}, {{0, 0}, {0, 5}, {2.5, 2.5}}},
        {"0 < x > -1", [](double x, double) { return 0 < x && x > -1; }, all},
        {"0 <= y >= x^2", [](double x, double y) { return 0 <= y && y >= x * x; }, none},
        {"-1 < x ≥ -2", [](double x, double) { return -1 < x && x >= -2; }, all},
        {"0 <= x <= 0 <= y <= 0", none, none, [](const QRectF&, double, double) {
            return QVector<QPointF>{{0, 0}};
        }},
        {"0.3 <= x <= 0.3 < y <= 0.3", none, none},
        // A single point between the samples, where corners along both axes
        // meet, can go unnoticed. If it shows, it is in the right place.
        {"0.3 <= x <= 0.3 <= y <= 0.3", none, none,
         [](const QRectF&, double, double) { return QVector<QPointF>{{0.3, 0.3}}; }, {},
         [](double x, double y, double, double) { return qAbs(x - 0.3) < 0.1 && qAbs(y - 0.3) < 0.1; }},
        // More than four relations.
        {"0 < x < y < x+y < 2*y < 10", [](double x, double y) { return 0 < x && x < y && y < 5; }, all, {},
         {{0, 0}, {0, 5}, {5, 5}}},
        {"-2.5 <= x < y <= 1.5 > x - 1 >= -3", [](double x, double y) { return x >= -2 && x < y && y <= 1.5; },
         [](double x, double y) { return qAbs(y - x) / std::sqrt(2.0) < qMin(qAbs(x + 2), qAbs(y - 1.5)); }, {},
         {{-2, -2}, {-2, 1.5}, {1.5, 1.5}}},
        // Comparisons that bound nothing draw nothing.
        {"4 >= x^2+y^2 < 9", [=](double x, double y) { return radius2(x, y) <= 4; }, none},
        // Comparisons that never change, true or false, and ones that are
        // zero everywhere, which hold everywhere for <= and nowhere for <.
        {"0 < x < 1 < 2", [](double x, double) { return 0 < x && x < 1; }, all},
        {"0 < x < 1 > 2", none, all},
        {"0 <= x <= 1 <= x", none, none, [](const QRectF& area, double, double dy) { return lineX(1, area, dy); }},
        {"0 <= x <= 1 < x", none, none},
        {"0 < x <= x < 1", [](double x, double) { return 0 < x && x < 1; }, all},
        {"0 < x < x < 1", none, all},
        {"0 <= x^2+y^2 <= 0", none, none, [](const QRectF&, double, double) { return QVector<QPointF>{{0, 0}}; }},
        // Comparisons of very different sizes, past the range of a double.
        // 1e-400 * y is too small for a double, so the predicates spell out
        // the line x = 0, which holds above the X axis.
        {"-1 < x < 1e-400*y", [](double x, double y) { return -1 < x && (x < 0 || (x == 0 && y > 0)); }, all},
        {"0 < x < 1e400*y", [](double x, double y) { return 0 < x && y > 0; }, all, {}, {{0, 0}}},
        // Lines between the samples. Where a strict comparison is zero too,
        // or as good as zero, the line is left out.
        {"1.3 <= x <= 1.3", none, none, [](const QRectF& area, double, double dy) { return lineX(1.3, area, dy); }},
        {"1.3 < x <= 1.3", none, none},
        {"1.3 <= x < 1.3", none, none},
        {"(x - 1.3)^2 > 0 >= abs(x - 1.3)", none, none},
        {"abs(x - 1.3) <= 0 < y + 20", none, none,
         [](const QRectF& area, double, double dy) { return lineX(1.3, area, dy); }},
        // Where a strict and an inclusive comparison have the same boundary,
        // it is dashed.
        {"x < 1 >= x", [](double x, double) { return x < 1; }, all},
        // A strict comparison that leaves a line out of the region.
        {"0 < (y - x)^2 <= 4", [](double x, double y) { return x != y && (y - x) * (y - x) <= 4; },
         [](double x, double y) { return qAbs(y - x) < 1; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(t, t); }, -10, 10, area, dx, dy);
         }},
    };
    return rows;
}

// Points of polylines and the lines between them, at most a quarter pixel
// apart.
void insertPolylines(PointIndex& index, const QVector<QPointF>& curve)
{
    for (const QVector<QPointF>& line : polylines(curve)) {
        index.insert(line.first());
        for (qsizetype k = 1; k < line.size(); ++k)
            index.insertLine(line.at(k - 1), line.at(k));
    }
}

// Checks the region and the boundary of a pass against what is expected:
// the fill away from the boundary, every drawn point near the boundary with
// the expected style, and the boundary drawn everywhere. Returns a
// description of the first problem found.
QString verifyRegion(const QString& name, const ChainRow& expected, const Viewport& range,
                     const SampleResult& result, const QVector<QPointF>& solid, const QVector<QPointF>& dashed)
{
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    // The region, away from its boundary.
    const QImage image = fillImage(range, result);
    constexpr double marginPx = 2;
    const auto around = [&](double x, double y, double radiusPx, int count) {
        // Whether holds() changes within the radius.
        const bool center = expected.holds(x, y);
        for (int k = 0; k < count; ++k) {
            const double angle = 2 * pi * k / count;
            if (expected.holds(x + radiusPx * std::cos(angle) / xScale, y + radiusPx * std::sin(angle) / yScale)
                != center) {
                return true;
            }
        }
        return false;
    };
    for (int py = 0; py < image.height(); py += 2) {
        for (int px = 0; px < image.width(); px += 2) {
            const double x = range.xMin + (px + 0.5) / xScale;
            const double y = range.yMax - (py + 0.5) / yScale;
            if (around(x, y, marginPx, 8))
                continue;
            if ((qGray(image.pixel(px, py)) < 128) != expected.holds(x, y))
                return QStringLiteral("%1 at %2").arg(name, describe(QPointF(x, y)));
        }
    }

    // The boundary, dashed where it is not part of the region.
    PointIndex drawn(range, 2);
    insertPolylines(drawn, dashed);
    insertPolylines(drawn, solid);
    const QRectF area(QPointF(range.xMin - 1, range.yMin - 1), QPointF(range.xMax + 1, range.yMax + 1));
    const QVector<QPointF> lines = expected.lines ? expected.lines(area, 0.2 / xScale, 0.2 / yScale)
                                                  : QVector<QPointF>();
    PointIndex linePoints(range, 2);
    for (const QPointF& point : lines)
        linePoints.insert(point);
    const auto nearCorner = [&](const QPointF& point) {
        return std::any_of(expected.corners.cbegin(), expected.corners.cend(), [&](const QPointF& corner) {
            return std::hypot((point.x() - corner.x()) * xScale, (point.y() - corner.y()) * yScale) < 3;
        });
    };
    const QRectF visible(QPointF(range.xMin, range.yMin), QPointF(range.xMax, range.yMax));
    const QRectF inView = visible.adjusted(-2 / xScale, -2 / yScale, 2 / xScale, 2 / yScale);
    // Every point drawn, and every line between two of them, lies within
    // about a pixel of the boundary, also across poles and gaps in the
    // domain, with the style of that part.
    const auto check = [&](const QPointF& point, bool isDashed) -> QString {
        if (!inView.contains(point))
            return {};
        if (!around(point.x(), point.y(), 1, 16) && linePoints.distance(point) > 1)
            return QStringLiteral("%1 lies off the boundary").arg(describe(point));
        if (!nearCorner(point) && expected.dashed(point.x(), point.y()) != isDashed) {
            return QStringLiteral("%1 should be %2").arg(describe(point))
                .arg(isDashed ? QStringLiteral("solid") : QStringLiteral("dashed"));
        }
        return {};
    };
    for (const bool isDashed : {false, true}) {
        for (const QVector<QPointF>& line : polylines(isDashed ? dashed : solid)) {
            for (qsizetype k = 0; k < line.size(); ++k) {
                QString problem = check(line.at(k), isDashed);
                for (double t : {0.25, 0.5, 0.75}) {
                    if (problem.isEmpty() && k > 0)
                        problem = check(line.at(k - 1) + (line.at(k) - line.at(k - 1)) * t, isDashed);
                }
                if (!problem.isEmpty())
                    return name + QStringLiteral(": ") + problem;
            }
        }
    }
    // The boundary is drawn everywhere.
    const QRectF covered = visible.adjusted(3 / xScale, 3 / yScale, -3 / xScale, -3 / yScale);
    const auto missed = [&](const QPointF& point) {
        return !covered.contains(point) || nearCorner(point)
            || (expected.mayMiss && expected.mayMiss(point.x(), point.y(), xScale, yScale));
    };
    for (int py = 0; py < int(range.height); py += 2) {
        for (int px = 0; px < int(range.width); px += 2) {
            const QPointF point(range.xMin + (px + 0.5) / xScale, range.yMax - (py + 0.5) / yScale);
            if (missed(point) || !around(point.x(), point.y(), 0.5, 16))
                continue;
            if (drawn.distance(point) > 1.5)
                return QStringLiteral("%1 misses %2").arg(name, describe(point));
        }
    }
    for (const QPointF& point : lines) {
        if (!missed(point) && drawn.distance(point) > 1.5)
            return QStringLiteral("%1 misses %2").arg(name, describe(point));
    }
    return {};
}

}

void TestImplicitPlotSampler::chains_hold_where_every_comparison_holds_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("view");
    for (int r = 0; r < chainRows().size(); ++r) {
        for (int v = 0; v < 2; ++v)
            QTest::addRow("%s, %s", chainRows().at(r).text, v == 0 ? "same scales" : "own scales") << r << v;
    }
}

void TestImplicitPlotSampler::chains_hold_where_every_comparison_holds()
{
    QFETCH(int, row);
    QFETCH(int, view);
    const ChainRow& expected = chainRows().at(row);
    const QString name = QString::fromUtf8(expected.text);
    // The second view has much more pixels for each unit of Y than of X.
    const Viewport range = view == 0 ? Viewport{-3, 3, -2, 2, 360, 240} : Viewport{-3, 3, -1, 1, 240, 360};
    ChainEvaluation evaluation(name);
    QVERIFY(evaluation.equation().chain());
    QCOMPARE(evaluation.equation().error, PlotEquation::Error::None);
    const ImplicitPlotSampler::Region region = evaluation.region();
    const SampleResult result = evaluation.sample(range);
    QCOMPARE(result.evaluations, result.calls);
    QVERIFY(result.evaluations <= ImplicitPlotSampler::maxEvaluations(range.width, range.height));
    QVERIFY(!result.incomplete);
    QVERIFY(!result.limited);
    QVERIFY(!result.overflow);

    const QVector<QPointF> dashed = ChainEvaluation::dashed(result, region);
    const QVector<QPointF> solid = ChainEvaluation::solid(result, region);
    const QString problem = verifyRegion(name, expected, range, result, solid, dashed);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestImplicitPlotSampler::chains_draw_like_their_equivalents()
{
    // Each pair has the same region and boundary: with the operands and
    // relations reversed, ASCII and Unicode relations, a chain and one
    // inequality, and comparisons multiplied by positive factors, also past
    // the range of a double and each by its own factor.
    const std::pair<const char*, const char*> pairs[] = {
        {"-1 < x < 1", "1 > x > -1"},
        {"-1 <= x ≤ 1", "-1 ≤ x <= 1"},
        {"-1 <= x <= 1", "1 ≥ x ≥ -1"},
        {"1 ≤ x^2+y^2 < 4", "4 > x^2+y^2 >= 1"},
        {"0 < x <= y < 2", "2 > y ≥ x > 0"},
        {"0 < x > -1", "x > 0"},
        {"0 <= y >= x^2", "y >= x^2"},
        {"-1 < x ≥ -2", "x > -1"},
        {"0 < x < y < x+y < 5", "0 < x < y < 5 - x"},
        {"-1 < x < 1", "-1e400 < 1e400*x < 1e400"},
        {"-1 < x <= 1", "-1e-400 < 1e-400*x <= 1e-400"},
        {"1 < x^2+y^2 <= 4", "1e300 < 1e300*(x^2+y^2) <= 4e300"},
        {"0 < x <= x + 1 - y", "0 < 1e-20*x <= 1e20*(1 - y)"},
        {"0 < x < x + y", "0 < x < 1e10*y"},
        {"0 < x < x + y", "0 < x < 1e400*y"},
        {"-1 < x < 0", "-1 < x < 1e-400*y"},
        {"0 < x < 1", "0 < x <= x < 1"},
        {"0 < x < 1", "0 < x < 1 < 2"},
        {"1.3 <= x <= 1.3", "1.3e300 <= 1e300*x <= 1.3e300"},
    };
    for (const Viewport& view : {Viewport{-3, 3, -2, 2, 360, 240}, Viewport{-3, 3, -1, 1, 240, 360}}) {
        for (const auto& [first, second] : pairs) {
            SampleResult results[2];
            ImplicitPlotSampler::Region regions[2];
            const char* texts[2] = {first, second};
            for (int k = 0; k < 2; ++k) {
                ChainEvaluation evaluation(QString::fromUtf8(texts[k]));
                regions[k] = evaluation.region();
                results[k] = evaluation.sample(view);
                QVERIFY2(!results[k].incomplete && !results[k].overflow, texts[k]);
                QCOMPARE(results[k].evaluations, results[k].calls);
            }
            const QString name = QStringLiteral("%1 and %2").arg(QString::fromUtf8(first), QString::fromUtf8(second));
            // Each dashed part lies within the accuracy of the sampler of a
            // dashed part of the other, and each solid part of a solid one.
            for (const bool isDashed : {false, true}) {
                QVector<QPointF> curves[2];
                PointIndex indexes[2] = {PointIndex(view, 1), PointIndex(view, 1)};
                for (int k = 0; k < 2; ++k) {
                    curves[k] = isDashed ? ChainEvaluation::dashed(results[k], regions[k])
                                         : ChainEvaluation::solid(results[k], regions[k]);
                    insertPolylines(indexes[k], curves[k]);
                }
                for (int k = 0; k < 2; ++k) {
                    QVERIFY2(curves[k].isEmpty() == curves[1 - k].isEmpty(), qPrintable(name));
                    for (const QVector<QPointF>& line : polylines(curves[k])) {
                        for (const QPointF& point : line) {
                            // The second form of x <= x + 1 - y has its
                            // boundary 1e-40 * x below y = 1, so it joins the
                            // sides at the corner across the last cell.
                            const bool corner = QLatin1String(second) == QLatin1String("0 < 1e-20*x <= 1e20*(1 - y)")
                                && std::hypot(point.x() * view.width / (view.xMax - view.xMin),
                                              (point.y() - 1) * view.height / (view.yMax - view.yMin)) < 2;
                            QVERIFY2(indexes[1 - k].distance(point) <= (corner ? 1 : accuracyTolerancePx),
                                     qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                        }
                    }
                }
            }
            // The regions differ at most in pixels on the boundary.
            PointIndex boundary(view, 2);
            insertPolylines(boundary, results[0].curve);
            insertPolylines(boundary, results[0].dashedCurve);
            const QImage images[2] = {fillImage(view, results[0]), fillImage(view, results[1])};
            const double xScale = view.width / (view.xMax - view.xMin);
            const double yScale = view.height / (view.yMax - view.yMin);
            for (int py = 0; py < images[0].height(); ++py) {
                for (int px = 0; px < images[0].width(); ++px) {
                    if (images[0].pixel(px, py) == images[1].pixel(px, py))
                        continue;
                    const QPointF point(view.xMin + (px + 0.5) / xScale, view.yMax - (py + 0.5) / yScale);
                    QVERIFY2(boundary.distance(point) <= 1.5,
                             qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                }
            }
        }
    }
}

void TestImplicitPlotSampler::chains_stay_within_evaluation_limits()
{
    // Each point counts once, however many operands the chain has, and a
    // lower limit ends with bigger cells that still show the region.
    const Viewport view = viewport(0, 0);
    for (const char* text : {"1 ≤ x^2+y^2 < 4", "0 < x < y < x+y < 2*y < 10", "-2.5 <= x < y <= 1.5 > x - 1 >= -3",
                             "sin(x) < y <= cos(x) + 1"}) {
        ChainEvaluation evaluation(QString::fromUtf8(text));
        const SampleResult free = evaluation.sample(view);
        QVERIFY2(free.evaluations <= ImplicitPlotSampler::maxEvaluations(view.width, view.height), text);
        QCOMPARE(free.evaluations, free.calls);
        QVERIFY2(!free.incomplete, text);
        for (const qsizetype limit : {qsizetype(6000), free.evaluations / 2}) {
            const SampleResult result = evaluation.sample(view, limit);
            QVERIFY2(result.evaluations <= limit,
                     qPrintable(QStringLiteral("%1: %2 of %3").arg(QString::fromUtf8(text)).arg(result.evaluations)
                                    .arg(limit)));
            QCOMPARE(result.evaluations, result.calls);
            QVERIFY2(qMax(result.cellSize.width(), result.cellSize.height()) > ImplicitPlotSampler::fineCellPx, text);
            QVERIFY2(!result.curve.isEmpty() || !result.dashedCurve.isEmpty(), text);
            QVERIFY2(!result.areas.isEmpty(), text);
        }
    }
}

void TestImplicitPlotSampler::boundary_lines_stay_whole()
{
    // A line through samples where F is zero, with the region on both sides
    // of it, is one polyline, drawn once, so that its dashes run on along
    // it: one inequality, a chain, and a line along the grid or across it.
    struct Line {
        const char* text;
        double length;
    };
    const double diagonal = 4 * std::sqrt(2.0);
    for (const Line& line : {Line{"-(y - x)^2 < 0", diagonal}, Line{"0 < (y - x)^2 <= 4", diagonal},
                             Line{"0 < x^2", 4}, Line{"0 < x^2 <= 4", 4}, Line{"-(y - x)^2 = 0", diagonal}}) {
        for (const Viewport& view : {Viewport{-1, 3, -1, 3, 250, 250}, Viewport{-1, 3, -1, 3, 240, 360}}) {
            ChainEvaluation evaluation(QString::fromUtf8(line.text));
            const SampleResult result = evaluation.sample(view);
            const ImplicitPlotSampler::Region region = evaluation.region();
            const QVector<QPointF> curve = region == ImplicitPlotSampler::Region::Zero
                ? result.curve : ChainEvaluation::dashed(result, region);
            const auto onLine = [&](const QPointF& point) {
                return QString::fromUtf8(line.text).contains(QLatin1String("y - x")) ? qAbs(point.y() - point.x()) < 0.01
                                                                                      : qAbs(point.x()) < 0.01;
            };
            // The length in the view: the grid of a region reaches a cell
            // past it.
            const QRectF visible(QPointF(view.xMin, view.yMin), QPointF(view.xMax, view.yMax));
            int pieces = 0;
            double length = 0;
            for (const QVector<QPointF>& polyline : polylines(curve)) {
                if (!onLine(polyline.first()))
                    continue;
                ++pieces;
                for (qsizetype k = 1; k < polyline.size(); ++k) {
                    if (visible.adjusted(-1e-9, -1e-9, 1e-9, 1e-9)
                            .contains((polyline.at(k - 1) + polyline.at(k)) / 2)) {
                        length += QLineF(polyline.at(k - 1), polyline.at(k)).length();
                    }
                }
            }
            const QString name = QStringLiteral("%1 in %2x%3").arg(QString::fromUtf8(line.text)).arg(view.width)
                                     .arg(view.height);
            QVERIFY2(pieces >= 1 && pieces <= 2, qPrintable(name + QStringLiteral(": %1 pieces").arg(pieces)));
            QVERIFY2(length > 0.95 * line.length && length < 1.05 * line.length,
                     qPrintable(name + QStringLiteral(": length %1").arg(length)));
        }
    }
}

void TestImplicitPlotSampler::chains_keep_what_holds_when_normalized()
{
    // Dividing a comparison by its scale never changes whether it holds:
    // zero stays zero, and other values keep their sign, also where the
    // quotient is too small or too large for a double. A comparison that
    // does not change, with a scale of zero, keeps only whether it holds,
    // without a division.
    const double tiny = std::numeric_limits<double>::denorm_min();
    const double infinity = std::numeric_limits<double>::infinity();
    const double values[] = {0.0, -0.0, 1.0, -1.0, tiny, -tiny, 1e-300, -1e-300, 1e300, -1e300, infinity, -infinity};
    const double scales[] = {1.0, 1e-300, 1e300, tiny, 0.0, -1.0, infinity, std::nan("")};
    const auto holds = [](double value, bool strict) { return strict ? value < 0 : value <= 0; };
    for (const double value : values) {
        for (const double scale : scales) {
            for (const bool strict : {false, true}) {
                const double normalized = ImplicitPlotSampler::normalizeComparison(value, scale, strict);
                const QString name = QStringLiteral("%1 / %2, %3").arg(value).arg(scale)
                                         .arg(strict ? QStringLiteral("strict") : QStringLiteral("inclusive"));
                QVERIFY2(!std::isnan(normalized), qPrintable(name));
                QVERIFY2(holds(normalized, strict) == holds(value, strict), qPrintable(name));
                if (scale > 0 && std::isfinite(scale)) {
                    QVERIFY2((normalized == 0) == (value == 0), qPrintable(name));
                    QVERIFY2((normalized < 0) == (value < 0), qPrintable(name));
                    QVERIFY2(std::isfinite(normalized) == std::isfinite(value), qPrintable(name));
                } else {
                    QCOMPARE(qAbs(normalized), ImplicitPlotSampler::flatComparisonPx);
                }
            }
        }
    }
    QVERIFY(std::isnan(ImplicitPlotSampler::normalizeComparison(std::nan(""), 1, true)));
    QVERIFY(std::isnan(ImplicitPlotSampler::normalizeComparison(std::nan(""), 0, false)));
    QCOMPARE(ImplicitPlotSampler::normalizeComparison(-6, 2, true), -3.0);
    QCOMPARE(ImplicitPlotSampler::normalizeComparison(tiny, 4, false), tiny);
    QCOMPARE(ImplicitPlotSampler::normalizeComparison(-1e300, 1e-300, true), -std::numeric_limits<double>::max());
    QCOMPARE(ImplicitPlotSampler::normalizeComparison(infinity, 1e300, true), infinity);

    // A chain holds at the same points after the sampler sizes its
    // comparisons, also with comparisons that never change or are zero
    // everywhere, or values past the range of a double.
    const Viewport view{-3, 3, -2, 2, 360, 240};
    const double xScale = view.width / (view.xMax - view.xMin);
    const double yScale = view.height / (view.yMax - view.yMin);
    struct Chain {
        QVector<bool> strict;
        std::function<QVector<double>(double, double)> values;
        QVector<bool> constant = {};
    };
    // Steps of the first grid, where x - round(x / step) * step is zero,
    // although it changes in between.
    const double step = PlotSampler::gridStepFor(view.xMax - view.xMin, int(std::ceil(view.width / 16)));
    const auto sawtooth = [step](double x) { return x - std::round(x / step) * step; };
    const Chain chains[] = {
        {{true, true, true}, [](double x, double) { return QVector<double>{-x, x - 1, -1}; }, {false, false, true}},
        {{true, false, true}, [](double x, double) { return QVector<double>{-x, 0, x - 1}; }, {false, true, false}},
        {{true, true, true}, [](double x, double) { return QVector<double>{-x, 0, x - 1}; }, {false, true, false}},
        {{true, true, true}, [](double x, double) { return QVector<double>{-x, x - 1, -1}; }},
        {{false, false, false}, [](double x, double) { return QVector<double>{-x, x - 1, 1 - x}; }},
        {{true, true}, [=](double x, double y) { return QVector<double>{-x, x * 1e-300 - y * 1e300}; }},
        {{false, true}, [=](double x, double y) { return QVector<double>{y - 1, x == 0 ? tiny : x}; }},
        {{true, false}, [=](double x, double y) { return QVector<double>{sawtooth(x), y - 1}; }},
    };
    for (const Chain& chain : chains) {
        const SampleResult result = sampleChain(view, [&](double x, double y) {
            return std::optional<QVector<double>>(chain.values(x, y));
        }, chain.strict, -1, chain.constant);
        const QImage image = fillImage(view, result);
        for (int py = 0; py < image.height(); py += 3) {
            for (int px = 0; px < image.width(); px += 3) {
                const double x = view.xMin + (px + 0.5) / xScale;
                const double y = view.yMax - (py + 0.5) / yScale;
                const auto chainHolds = [&](double cx, double cy) {
                    const QVector<double> values = chain.values(cx, cy);
                    for (qsizetype k = 0; k < values.size(); ++k) {
                        if (!holds(values.at(k), chain.strict.at(k)))
                            return false;
                    }
                    return true;
                };
                bool clear = true;
                for (int k = 0; k < 8 && clear; ++k) {
                    clear = chainHolds(x + 2 * std::cos(k * pi / 4) / xScale, y + 2 * std::sin(k * pi / 4) / yScale)
                        == chainHolds(x, y);
                }
                if (clear) {
                    QVERIFY2((qGray(image.pixel(px, py)) < 128) == chainHolds(x, y),
                             qPrintable(describe(QPointF(x, y))));
                }
            }
        }
    }

    // A comparison whose samples on the first grid are all zero is no
    // constant: it keeps its shape between them, so its boundary shows, on
    // the lines where it crosses zero.
    const SampleResult saw = sampleChain(view, [&](double x, double y) {
        return std::optional<QVector<double>>(QVector<double>{sawtooth(x), y - 1});
    }, {true, false});
    int onSteps = 0;
    for (const QVector<QPointF>& line : polylines(saw.dashedCurve)) {
        for (const QPointF& point : line) {
            if (point.y() < 0.9 && qAbs(sawtooth(point.x())) * xScale < 0.5)
                ++onSteps;
        }
    }
    QVERIFY2(onSteps > 100, qPrintable(QString::number(onSteps)));
}

void TestImplicitPlotSampler::identical_sides_keep_their_domain_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<bool>("complex");
    QTest::addColumn<int>("view");
    const char* rows[] = {"1/x <= 1/x", "sqrt(x) <= sqrt(x)", "ln(x) <= ln(x)", "sqrt(x) <= sqrt(x) <= 2"};
    for (int r = 0; r < int(std::size(rows)); ++r) {
        for (const bool complex : {false, true}) {
            for (int v = 0; v < 2; ++v) {
                QTest::addRow("%s, %s, %s", rows[r], complex ? "complex" : "real", v == 0 ? "same scales" : "own scales")
                    << r << complex << v;
            }
        }
    }
}

void TestImplicitPlotSampler::identical_sides_keep_their_domain()
{
    QFETCH(int, row);
    QFETCH(bool, complex);
    QFETCH(int, view);
    // Sides that are the same expression are zero apart only where they have
    // real values, also where their values are not real but cancel, as with
    // complex numbers, and also in a chain, where the comparison of the same
    // expression counts as constant.
    struct Row {
        const char* text;
        std::function<bool(double)> holds;
        // The vertical lines of the boundary: solid where the region keeps
        // them, and dashed where it leaves them out.
        QVector<double> solid;
        QVector<double> dashed;
    };
    // The edge of the domain bounds the region, with the edge included
    // where the samples there have a value, as sqrt(0), and left out where
    // they do not, as ln(0). The single line without a value of 1/x is left
    // out of the region on both sides of it.
    const Row rows[] = {
        {"1/x <= 1/x", [](double x) { return x != 0; }, {}, {0}},
        {"sqrt(x) <= sqrt(x)", [](double x) { return x >= 0; }, {0}, {}},
        {"ln(x) <= ln(x)", [](double x) { return x > 0; }, {}, {0}},
        {"sqrt(x) <= sqrt(x) <= 2", [](double x) { return x >= 0 && x <= 4; }, {0, 4}, {}},
    };
    const Row& expected = rows[row];
    const QString name = QString::fromUtf8(expected.text);
    const Viewport range = view == 0 ? Viewport{-3, 5, -2, 2, 400, 200} : Viewport{-3, 5, -1, 1, 240, 360};
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    ChainEvaluation evaluation(name, complex);
    const ImplicitPlotSampler::Region region = evaluation.region();
    QCOMPARE(region, ImplicitPlotSampler::Region::NotPositive);
    // Each side or operand needs a value of its own, never just their
    // difference: none where one side has no real value.
    const double outside = expected.holds(-1) ? 0 : -1;
    if (evaluation.equation().chain()) {
        const QVector<double> values = evaluation.values(outside, 0.5);
        QVERIFY(!values.isEmpty() && std::all_of(values.cbegin(), values.cend(), [](double v) { return std::isnan(v); }));
    } else {
        QVERIFY(std::isnan(PlotEvaluation(name, complex).value(outside, 0.5)));
    }
    const SampleResult result = evaluation.sample(range);
    QVERIFY(result.hasValue);
    QVERIFY(!result.incomplete);

    // The region, away from the Y axis, where the domain ends or has a gap,
    // and from the line of the boundary. Nothing fills left of the axis.
    const QImage image = fillImage(range, result);
    constexpr double marginPx = 2;
    for (int py = 0; py < image.height(); py += 2) {
        for (int px = 0; px < image.width(); px += 2) {
            const double x = range.xMin + (px + 0.5) / xScale;
            const double y = range.yMax - (py + 0.5) / yScale;
            if (qAbs(x) * xScale <= marginPx + ImplicitPlotSampler::baseCellPx
                || (expected.solid.contains(4) && qAbs(x - 4) * xScale <= marginPx)) {
                continue;
            }
            QVERIFY2((qGray(image.pixel(px, py)) < 128) == expected.holds(x),
                     qPrintable(QStringLiteral("%1 at %2").arg(name, describe(QPointF(x, y)))));
        }
    }

    // Each line all along, with its style, and nothing else.
    for (const bool isDashed : {false, true}) {
        const QVector<QPointF> curve = isDashed ? ChainEvaluation::dashed(result, region)
                                                : ChainEvaluation::solid(result, region);
        const QVector<double>& lines = isDashed ? expected.dashed : expected.solid;
        QCOMPARE(curve.isEmpty(), lines.isEmpty());
        for (const QPointF& point : curve) {
            if (!std::isfinite(point.x()) || point.y() < range.yMin || point.y() > range.yMax)
                continue;
            const bool onLine = std::any_of(lines.cbegin(), lines.cend(),
                                            [&](double x) { return qAbs(point.x() - x) * xScale < 0.5; });
            QVERIFY2(onLine, qPrintable(describe(point)));
        }
        PointIndex drawn(range, 2);
        insertPolylines(drawn, curve);
        for (const double x : lines) {
            for (double y = range.yMin + 3 / yScale; y < range.yMax - 3 / yScale; y += 2 / yScale)
                QVERIFY2(drawn.distance(QPointF(x, y)) <= 1, qPrintable(describe(QPointF(x, y))));
        }
    }
}

namespace {

// Conditions joined with and, or, xor and not, evaluated and sampled as the
// plots do.
class LogicEvaluation {
public:
    explicit LogicEvaluation(const QString& text, bool complex = false)
        : m_scopedContext(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = 'r';
        context.complexOn = complex;
        m_scopedContext.apply(context);
        m_evaluator.initializeBuiltInVariables();
        for (const char* name : {"x", "y"})
            m_evaluator.setVariable(QLatin1String(name), Quantity(0), Variable::BuiltIn);
        m_equation = PlotEquation::parse(text, m_evaluator);
        m_chain.setUp(m_equation, m_evaluator);
        // An equation alone takes the passes of joined conditions, as in the
        // plots.
        m_logic = m_equation.hasLogic() || m_equation.chain() || m_equation.inequality()
            ? m_equation.logic
            : PlotLogic::allOf({PlotLogic::Relation::Equal});
    }

    const PlotEquation& equation() const { return m_equation; }
    // Whether the plots draw the row with these passes.
    bool usesLogic() const { return !m_logic.isEmpty(); }

    // Whether the expression is true at (x, y), from the sign of each
    // comparison, in three-valued logic.
    bool holds(double x, double y)
    {
        const HMath::ScopedWorkingPrecision precision(32);
        const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever);
        QVector<PlotLogic::State> states;
        for (const ImplicitPlotSampler::WideValue& value : sample->values) {
            states.append(std::isnan(value.mantissa) ? PlotLogic::State::Undefined
                              : value.mantissa < 0   ? PlotLogic::State::Below
                              : value.mantissa > 0   ? PlotLogic::State::Above
                                                     : PlotLogic::State::On);
        }
        return m_logic.holds(states);
    }

    // All the passes, with the values scaled as the plots scale them. The
    // evaluations count every call.
    SampleResult sample(const Viewport& view, double cellPx = ImplicitPlotSampler::fineCellPx)
    {
        m_scales = QVector<ImplicitPlotSampler::Scale>(m_chain.comparisons().size());
        PlotLogicSampler sampler;
        sampler.start(view, cellPx, m_logic, m_chain.constant(), m_chain.sameCurves());
        SampleResult result;
        const PlotLogicSampler::Function function = [&](double x, double y, bool sizes) {
            ++result.calls;
            const HMath::ScopedWorkingPrecision precision(32);
            const std::optional<PlotChain::Sample> sample = m_chain.evaluate(x, y, QDeadlineTimer::Forever, sizes);
            ImplicitPlotSampler::Comparisons comparisons{{}, sample->sizes};
            for (qsizetype k = 0; k < sample->values.size(); ++k)
                comparisons.values.append(m_scales[k](sample->values.at(k)));
            return std::optional<ImplicitPlotSampler::Comparisons>(comparisons);
        };
        while (!sampler.atEnd())
            sampler.step(function);
        result.evaluations = result.calls;
        result.incomplete = sampler.incomplete();
        result.limited = sampler.limited();
        result.overflow = sampler.overflow();
        result.curve = sampler.takeCurve();
        result.dashedCurve = sampler.takeDashedCurve();
        result.areas = sampler.takeAreas();
        result.polygons = sampler.takePolygons();
        return result;
    }

private:
    ScopedEvaluationContext m_scopedContext;
    Evaluator m_evaluator;
    PlotEquation m_equation;
    PlotLogic m_logic;
    PlotChain m_chain;
    QVector<ImplicitPlotSampler::Scale> m_scales;
};

// What a plot row draws, by the path the plots take for its text: joined
// conditions, or a relation or chain alone.
struct Drawn {
    SampleResult result;
    QVector<QPointF> solid;
    QVector<QPointF> dashed;
};

Drawn drawLikeThePlots(const QString& text, const Viewport& view)
{
    Drawn drawn;
    LogicEvaluation logic(text);
    if (logic.usesLogic()) {
        drawn.result = logic.sample(view);
        drawn.solid = drawn.result.curve;
        drawn.dashed = drawn.result.dashedCurve;
        return drawn;
    }
    ChainEvaluation chain(text);
    const ImplicitPlotSampler::Region region = chain.region();
    drawn.result = chain.sample(view);
    if (region == ImplicitPlotSampler::Region::Zero) {
        drawn.solid = drawn.result.curve;
    } else {
        drawn.solid = ChainEvaluation::solid(drawn.result, region);
        drawn.dashed = ChainEvaluation::dashed(drawn.result, region);
    }
    return drawn;
}

// The truth of each comparison, as states for PlotLogic::holds().
QVector<PlotLogic::State> statesFor(const PlotEquation& equation, const QVector<bool>& truth)
{
    QVector<PlotLogic::State> states;
    for (qsizetype k = 0; k < truth.size(); ++k) {
        const bool equal = equation.logic.relations.value(k) == PlotLogic::Relation::Equal;
        states.append(truth.at(k) ? (equal ? PlotLogic::State::On : PlotLogic::State::Below)
                                  : PlotLogic::State::Above);
    }
    return states;
}

double radius(double x, double y)
{
    return std::hypot(x, y);
}

// Rows of joined conditions, which fill regions and draw their boundaries.
// The boundary is dashed where the region leaves it out.
const QVector<ChainRow>& logicRows()
{
    const auto all = [](double, double) { return true; };
    static const QVector<ChainRow> rows = {
        {"(x > 0 and y > 0) or (x < 0 and y < 0)", [](double x, double y) { return (x > 0 && y > 0) || (x < 0 && y < 0); },
         all, {}, {{0, 0}}},
        {"1 < x^2 + y^2 < 4 and not (x > 0 and y > 0)",
         [](double x, double y) { return 1 < x * x + y * y && x * x + y * y < 4 && !(x > 0 && y > 0); },
         // The circles are dashed, and the sides of the quadrant, which not
         // keeps, solid.
         [](double x, double y) {
             const double side = qMin(y > 0 ? qAbs(x) : qInf(), x > 0 ? qAbs(y) : qInf());
             return qMin(qAbs(radius(x, y) - 1), qAbs(radius(x, y) - 2)) < side;
         },
         {}, {{0, 1}, {0, 2}, {1, 0}, {2, 0}}},
        {"x^2 + y^2 < 9 and not (-1 < x < 1 and -1 < y < 1)",
         [](double x, double y) { return x * x + y * y < 9 && !(-1 < x && x < 1 && -1 < y && y < 1); },
         [](double x, double y) { return qAbs(radius(x, y) - 3) < qAbs(qMax(qAbs(x), qAbs(y)) - 1); }, {},
         {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}}},
        {"((x - 2)^2 + y^2 < 4 or (x + 2)^2 + y^2 < 4) and -1 < y < 1",
         [](double x, double y) {
             return ((x - 2) * (x - 2) + y * y < 4 || (x + 2) * (x + 2) + y * y < 4) && -1 < y && y < 1;
         },
         all, {},
         {{2 - std::sqrt(3.0), 1}, {2 - std::sqrt(3.0), -1}, {std::sqrt(3.0) - 2, 1}, {std::sqrt(3.0) - 2, -1},
          {2 + std::sqrt(3.0), 1}, {2 + std::sqrt(3.0), -1}, {-2 - std::sqrt(3.0), 1}, {-2 - std::sqrt(3.0), -1},
          {0, 0}}},
        {"x^2 + y^2 <= 9 and not ((x^2 + y^2 < 1) or ((x > 0 and y > 0) and not (x + y > 2)))",
         [](double x, double y) {
             const double r2 = x * x + y * y;
             return r2 <= 9 && !(r2 < 1 || (x > 0 && y > 0 && !(x + y > 2)));
         },
         // Only the side x + y = 2, which the hole keeps, is dashed.
         [](double x, double y) {
             const double r = radius(x, y);
             return x > 0 && y > 0
                 && qAbs(x + y - 2) / std::sqrt(2.0) < qMin(qMin(qAbs(r - 3), qAbs(r - 1)), qMin(qAbs(x), qAbs(y)));
         },
         {}, {{0, 1}, {1, 0}, {0, 2}, {2, 0}}},
        {"not (not (x^2 + y^2 < 4))", [](double x, double y) { return x * x + y * y < 4; }, all},
        {"x^2 + y^2 < 4 xor y > 0", [](double x, double y) { return (x * x + y * y < 4) != (y > 0); },
         // Each boundary is part of the region where the other condition
         // holds.
         [](double x, double y) { return qAbs(radius(x, y) - 2) < qAbs(y) ? y < 0 : qAbs(x) > 2; }, {},
         {{-2, 0}, {2, 0}}},
        {"x > 0 and y > 0 or x < -1", [](double x, double y) { return (x > 0 && y > 0) || x < -1; }, all, {},
         {{0, 0}}},
        // The boundaries inside the region bound nothing.
        {"x > 0 or (x > 1 and y > 1)", [](double x, double) { return x > 0; }, all},
        {"(x^2 + y^2 < 1 or (x - 2.5)^2 + y^2 < 1) and not x^2 + y^2 < 0.25",
         [](double x, double y) {
             return (x * x + y * y < 1 || (x - 2.5) * (x - 2.5) + y * y < 1) && !(x * x + y * y < 0.25);
         },
         [](double x, double y) {
             return qMin(qAbs(radius(x, y) - 1), qAbs(radius(x - 2.5, y) - 1)) < qAbs(radius(x, y) - 0.5);
         }},
        // A line left out of the region, and one inside it.
        {"x < 1 or x > 1", [](double x, double) { return x != 1; }, all,
         [](const QRectF& area, double, double dy) { return lineX(1, area, dy); }},
        {"x <= 1 or x >= 1", all, all},
        {"x < 1 or x >= 1", all, all},
        // Not adds no points without a value. The edge of the domain bounds
        // the region, and sqrt(0) has a value, so the region keeps it. Near
        // the origin the region is thinner than a pixel.
        {"not (y < sqrt(x))", [](double x, double y) { return x >= 0 && y >= std::sqrt(x); },
         [](double, double) { return false; },
         [](const QRectF& area, double dx, double dy) {
             return parametric([](double t) { return QPointF(t * t, t); }, 0, 2.1, area, dx, dy);
         },
         {{0, 0}},
         [](double x, double, double xScale, double) { return x * xScale < 2; }},
    };
    return rows;
}

// The solution sets of equations, inequalities and joined conditions, also
// where an equation holds on an area or nowhere, where a zero of F bounds
// nothing, where an operand has no value, and where an operand has a pole
// or a jump. The style of each boundary comes from the solution set alone:
// solid where it is part of it, and dashed where it is not.
const QVector<ChainRow>& solutionSetRows()
{
    const auto all = [](double, double) { return true; };
    const auto none = [](double, double) { return false; };
    const CurvePoints diagonal = [](const QRectF& area, double dx, double dy) {
        return parametric([](double t) { return QPointF(t, t); }, -100, 100, area, dx, dy);
    };
    const auto origin = [](const QRectF& area, double, double) {
        return area.contains(QPointF(0, 0)) ? QVector<QPointF>{QPointF(0, 0)} : QVector<QPointF>();
    };
    // Edges whose membership the samples cannot tell, which draw no line.
    const auto nearLine = [](double x, double, double xScale, double) { return qAbs(x - 0.3) * xScale < 2; };
    const auto nearCircle = [](double x, double y, double xScale, double yScale) {
        return qAbs(std::hypot(x, y) - 2) * qMin(xScale, yScale) < 2;
    };
    QVector<QPointF> stepCorners;
    for (int n = -25; n <= 25; ++n)
        stepCorners += {QPointF(n, n), QPointF(n, n - 1)};
    // Where a jump lies between the samples, the samples cannot tell which
    // side its points belong to, so its line may stay undrawn.
    const auto nearJumps = [](double first, double second) {
        return [first, second](double x, double, double xScale, double) {
            return qAbs(x - first) * xScale < 2 || qAbs(x - second) * xScale < 2;
        };
    };
    static const QVector<ChainRow> rows = {
        // An equation that holds everywhere, in joined conditions.
        {"x - x = 0 and x^2 + y^2 < 4", [](double x, double y) { return x * x + y * y < 4; }, all},
        // One that holds on a strip, which keeps x = 0, where floor(x) is 0,
        // and leaves x = 1 out.
        {"floor(x) = 0 and 0 < y < 2", [](double x, double y) { return x >= 0 && x < 1 && y > 0 && y < 2; },
         [](double x, double y) { return qAbs(x) >= qMin(qMin(qAbs(x - 1), qAbs(y)), qAbs(y - 2)); }, {},
         {{0, 0}, {0, 2}, {1, 0}, {1, 2}}},
        {"floor(x) = 0", [](double x, double) { return x >= 0 && x < 1; }, [](double x, double) { return x > 0.5; }},
        // The same between the samples.
        {"floor(x - 0.3) = 0", [](double x, double) { return x >= 0.3 && x < 1.3; },
         [](double x, double) { return x > 0.8; }, {}, {}, nearJumps(0.3, 1.3)},
        // Equations alone: the whole plane, nothing, or one point.
        {"x - x = 0", all, all},
        {"0 = 0", all, all},
        {"x - x = 1", none, all},
        {"x^2 + y^2 = 0", none, none, origin},
        // An equation that holds where its sides have a value. The edge of
        // the domain is left out where the sides grow without bound toward
        // it, as ln(x) does, also between the samples, which the samples
        // suggest but cannot prove. On a sample, it is part of the region
        // where the sides have a value, as sqrt(0). Between the samples,
        // sides that settle at a value could still have none at the edge,
        // so such an edge draws no line, as a known limit of the samples.
        // sqrt(x - 0.3) = sqrt(x - 0.3) keeps x = 0.3, and
        // sqrt(x - 0.3)/sqrt(x - 0.3) = 1 does not: their solutions differ,
        // though the samples cannot show it.
        {"ln(4-x^2-y^2) = ln(4-x^2-y^2)", [](double x, double y) { return x * x + y * y < 4; }, all},
        {"sqrt(4-x^2-y^2) = sqrt(4-x^2-y^2)", [](double x, double y) { return x * x + y * y <= 4; }, none, {},
         {}, nearCircle},
        {"ln(x) = ln(x)", [](double x, double) { return x > 0; }, all},
        {"sqrt(x) = sqrt(x)", [](double x, double) { return x >= 0; }, none},
        {"ln(x - 0.3) = ln(x - 0.3)", [](double x, double) { return x > 0.3; }, all},
        {"sqrt(x - 0.3) = sqrt(x - 0.3)", [](double x, double) { return x >= 0.3; }, none, {}, {}, nearLine},
        {"sqrt(x - 0.3)/sqrt(x - 0.3) = 1", [](double x, double) { return x > 0.3; }, all, {}, {}, nearLine},
        // A line without a value, left out of the region on both sides, on
        // the samples. Between them, it goes unnoticed.
        {"x/x = 1", [](double x, double) { return x != 0; }, all,
         [](const QRectF& area, double, double dy) { return lineX(0, area, dy); }},
        {"sin(x)/x = sin(x)/x", [](double x, double) { return x != 0; }, all,
         [](const QRectF& area, double, double dy) { return lineX(0, area, dy); }},
        {"(x - 0.3)/(x - 0.3) = 1", [](double x, double) { return x != 0.3; }, all,
         [](const QRectF& area, double, double dy) { return lineX(0.3, area, dy); }, {}, nearLine},
        // A zero of F without a change of the solutions bounds nothing.
        {"-(y-x)^2 <= 0", all, all},
        {"(y-x)^2 >= 0", all, all},
        {"(y-x)^2 > 0", [](double x, double y) { return x != y; }, all, diagonal},
        {"(y-x)^2 <= 0", none, none, diagonal},
        {"x <= 1 or x >= 1", all, all},
        {"x < 1 or x >= 1", all, all},
        // A point left out of the plane: an open circle.
        {"x^2 + y^2 > 0", [](double x, double y) { return x != 0 || y != 0; }, all, origin},
        // Three-valued logic: sqrt(x) has no value for x < 0.
        {"x < 0 or sqrt(x) > 2", [](double x, double) { return x < 0 || x > 4; }, all},
        {"x < 0 or sqrt(x) >= 0", all, all},
        {"not (sqrt(x) > 2)", [](double x, double) { return x >= 0 && x <= 4; }, none},
        {"not (ln(x) > 0)", [](double x, double) { return x > 0 && x <= 1; }, [](double x, double) { return x < 0.5; }},
        {"not (ln(x - 0.3) > 0)", [](double x, double) { return x > 0.3 && x <= 1.3; },
         [](double x, double) { return x < 0.8; }},
        {"x < 0 and sqrt(x) > 2", none, all},
        {"x >= 0 and sqrt(x) < 2", [](double x, double) { return x >= 0 && x < 4; },
         [](double x, double) { return x > 2; }},
        // The points on the sides of the steps of floor(x) take the value of
        // the next step: part of the region below the steps, and left out
        // above them. The tops of the steps are left out of both.
        {"y < floor(x)", [](double x, double y) { return y < std::floor(x); },
         [](double x, double y) { return qAbs(y - std::floor(x)) < qAbs(x - std::round(x)); }, {}, stepCorners},
        {"y > floor(x)", [](double x, double y) { return y > std::floor(x); }, all, {}, stepCorners},
        // A pole bounds the region where the region changes across it, and
        // has no value itself, also between the samples.
        {"1/x > 0", [](double x, double) { return x > 0; }, all},
        {"1/(x - 0.3) > 0", [](double x, double) { return x > 0.3; }, all},
        {"y < 1/x", [](double x, double y) { return x != 0 && y < 1 / x; }, all},
    };
    return rows;
}

// Views at several places, sizes and scales.
struct SolutionView {
    const char* name;
    Viewport view;
};

const SolutionView solutionViews[] = {
    {"centered", {-5, 5, -5, 5, 400, 400}},
    {"zoomed in", {-0.6, 4.6, -0.7, 2.6, 520, 330}},
    {"offset", {-6.3, 3.7, -2.9, 4.1, 300, 500}},
    {"zoomed out", {-20, 20, -12, 12, 640, 400}},
    {"stretched", {-5, 5, -1.25, 2.75, 640, 300}},
};
}

void TestImplicitPlotSampler::conditions_split_at_and_or_xor_and_not()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto parse = [&](const QString& text) { return PlotEquation::parse(text, evaluator); };
    using Truth = std::function<bool(const QVector<bool>&)>;
    struct Expected {
        const char* text;
        int comparisons;
        Truth holds;
    };
    // not binds tightest, then and, xor and or, and parentheses override
    // them. Each word has a symbol as well.
    const Expected expressions[] = {
        {"x < 1 and y < 1 or x > 2", 3, [](const QVector<bool>& c) { return (c[0] && c[1]) || c[2]; }},
        {"x < 1 or y < 1 and x > 2", 3, [](const QVector<bool>& c) { return c[0] || (c[1] && c[2]); }},
        {"(x < 1 or y < 1) and x > 2", 3, [](const QVector<bool>& c) { return (c[0] || c[1]) && c[2]; }},
        {"x < 1 or (y < 1 and x > 2)", 3, [](const QVector<bool>& c) { return c[0] || (c[1] && c[2]); }},
        {"not x < 1 and y < 1", 2, [](const QVector<bool>& c) { return !c[0] && c[1]; }},
        {"not (x < 1 and y < 1)", 2, [](const QVector<bool>& c) { return !(c[0] && c[1]); }},
        {"x < 1 xor y < 1 or x > 2", 3, [](const QVector<bool>& c) { return (c[0] != c[1]) || c[2]; }},
        {"x < 1 or y < 1 xor x > 2", 3, [](const QVector<bool>& c) { return c[0] || (c[1] != c[2]); }},
        {"x < 1 and y < 1 xor x > 2", 3, [](const QVector<bool>& c) { return (c[0] && c[1]) != c[2]; }},
        {"x < 1 xor y < 1 and x > 2", 3, [](const QVector<bool>& c) { return c[0] != (c[1] && c[2]); }},
        {"x < 1 ∧ y < 1 ∨ ¬ x > 2", 3, [](const QVector<bool>& c) { return (c[0] && c[1]) || !c[2]; }},
        {"x < 1 ⊻ y < 1", 2, [](const QVector<bool>& c) { return c[0] != c[1]; }},
        {"¬(x<1∨y<1)∧x>2", 3, [](const QVector<bool>& c) { return !(c[0] || c[1]) && c[2]; }},
        {"not not x < 1 or y < 1", 2, [](const QVector<bool>& c) { return c[0] || c[1]; }},
        {"not not not x < 1", 1, [](const QVector<bool>& c) { return !c[0]; }},
        {"not(x < 1)", 1, [](const QVector<bool>& c) { return !c[0]; }},
        {"-1 < x < 1 and y >= 0", 3, [](const QVector<bool>& c) { return c[0] && c[1] && c[2]; }},
        {"x^2 + y^2 = 4 and ((x > 0 and y > 0) or (x < 0 and y < 0))", 5,
         [](const QVector<bool>& c) { return c[0] && ((c[1] && c[2]) || (c[3] && c[4])); }},
        {"x < 1 and (y < 1 or (x > 2 and (y > 2 or (x = y))))", 5,
         [](const QVector<bool>& c) { return c[0] && (c[1] || (c[2] && (c[3] || c[4]))); }},
        // Words need no spaces next to parentheses, and lines may break.
        {"(x<1)and(y<1)or(x>2)", 3, [](const QVector<bool>& c) { return (c[0] && c[1]) || c[2]; }},
        {"x^2 + y^2 <= 9 and not (\n    (x^2 + y^2 < 1) or\n    ((x > 0 and y > 0) and not (x + y > 2))\n)", 5,
         [](const QVector<bool>& c) { return c[0] && !(c[1] || ((c[2] && c[3]) && !c[4])); }},
        // Groups still open close at the end, as in other expressions.
        {"(x < 1 and (y < 1 or x > 2", 3, [](const QVector<bool>& c) { return c[0] && (c[1] || c[2]); }},
        // A comment does not count.
        {"x < 1 and y < 1 ? or x > 2", 2, [](const QVector<bool>& c) { return c[0] && c[1]; }},
    };
    for (const Expected& expected : expressions) {
        const PlotEquation equation = parse(QString::fromUtf8(expected.text));
        QVERIFY2(equation.kind == PlotEquation::Kind::Implicit && equation.error == PlotEquation::Error::None,
                 expected.text);
        QVERIFY2(equation.hasLogic(), expected.text);
        QCOMPARE(equation.comparisons.size(), qsizetype(expected.comparisons));
        QCOMPARE(equation.logic.relations.size(), qsizetype(expected.comparisons));
        // Every combination of the truth of the comparisons.
        for (int bits = 0; bits < (1 << expected.comparisons); ++bits) {
            QVector<bool> truth;
            for (int k = 0; k < expected.comparisons; ++k)
                truth.append((bits >> k) & 1);
            QVERIFY2(equation.logic.holds(statesFor(equation, truth)) == expected.holds(truth),
                     qPrintable(QStringLiteral("%1 with %2").arg(QString::fromUtf8(expected.text)).arg(bits)));
        }
    }

    // The operands and comparisons of each condition.
    const PlotEquation joined = parse(QStringLiteral("-1 < x <= 1 or y > sin(x)"));
    QCOMPARE(joined.operands, QStringList({QStringLiteral("-1"), QStringLiteral("x"), QStringLiteral("1"),
                                           QStringLiteral("y"), QStringLiteral("sin(x)")}));
    using R = PlotEquation::Relation;
    QCOMPARE(joined.relations, QVector<R>({R::Less, R::LessOrEqual, R::Greater}));
    QCOMPARE(joined.comparisons.size(), 3);
    QCOMPARE(joined.comparisons.at(1).left, 1);
    QCOMPARE(joined.comparisons.at(1).right, 2);
    QCOMPARE(joined.comparisons.at(2).left, 3);
    QCOMPARE(joined.comparisons.at(2).right, 4);
    using L = PlotLogic::Relation;
    QCOMPARE(joined.logic.relations, QVector<L>({L::Less, L::LessOrEqual, L::Less}));

    // One condition in parentheses is a relation or a chain, as without
    // them, also an equation of y alone.
    const PlotEquation grouped = parse(QStringLiteral("((-1 < x < 1))"));
    QVERIFY(!grouped.hasLogic());
    QCOMPARE(grouped.error, PlotEquation::Error::None);
    QVERIFY(grouped.chain());
    QCOMPARE(grouped.operands, QStringList({QStringLiteral("-1"), QStringLiteral("x"), QStringLiteral("1")}));
    QCOMPARE(parse(QStringLiteral("(y = sin(x))")).kind, PlotEquation::Kind::Function);
    QCOMPARE(parse(QStringLiteral("(x^2 + y^2 < 4)")).operands,
             QStringList({QStringLiteral("x^2 + y^2"), QStringLiteral("4")}));

    // The words are always operators, also before parentheses without a
    // relation in them, which then group an operand.
    QCOMPARE(parse(QStringLiteral("x < 1 and not (x) < 2")).operands,
             QStringList({QStringLiteral("x"), QStringLiteral("1"), QStringLiteral("(x)"), QStringLiteral("2")}));
    const PlotEquation negatedGroup = parse(QStringLiteral("not (x + 1)^2 < 4"));
    QVERIFY(negatedGroup.hasLogic());
    QCOMPARE(negatedGroup.operands, QStringList({QStringLiteral("(x + 1)^2"), QStringLiteral("4")}));
    QVERIFY(!negatedGroup.logic.holds({PlotLogic::State::Below}));
    const PlotEquation spaced = parse(QStringLiteral("(x - 2)^2 + y^2 < 4 or (x + 2)^2 + y^2 < 4"));
    QVERIFY(spaced.hasLogic());
    QCOMPARE(spaced.operands, QStringList({QStringLiteral("(x - 2)^2 + y^2"), QStringLiteral("4"),
                                           QStringLiteral("(x + 2)^2 + y^2"), QStringLiteral("4")}));
    // A word within a name is no operator.
    QCOMPARE(parse(QStringLiteral("band < x_or")).operands,
             QStringList({QStringLiteral("band"), QStringLiteral("x_or")}));
    QVERIFY(!parse(QStringLiteral("android > notable")).hasLogic());
    // A ) without a ( in a single condition stays with its operand, as
    // before.
    QCOMPARE(parse(QStringLiteral("x < 1)")).operands, QStringList({QStringLiteral("x"), QStringLiteral("1)")}));

    // Equations that hold on an area or nowhere parse as equations, alone
    // and joined.
    for (const char* text : {"x - x = 0", "x - x = 1", "x^2 + y^2 = 0"}) {
        const PlotEquation equation = parse(QString::fromUtf8(text));
        QVERIFY2(equation.kind == PlotEquation::Kind::Implicit && !equation.inequality() && !equation.hasLogic(),
                 text);
    }
    const PlotEquation areaJoined = parse(QStringLiteral("floor(x) = 0 and 0 < y < 2"));
    QVERIFY(areaJoined.hasLogic());
    QCOMPARE(areaJoined.logic.relations,
             QVector<PlotLogic::Relation>({PlotLogic::Relation::Equal, PlotLogic::Relation::Less,
                                           PlotLogic::Relation::Less}));

    // What is wrong, with the first problem in the text.
    using E = PlotEquation::Error;
    const std::pair<const char*, E> errors[] = {
        {"x > 0 and", E::MissingCondition},
        {"and x > 0", E::MissingCondition},
        {"x > 0 and or y < 1", E::MissingCondition},
        {"not", E::MissingCondition},
        {"x > 0 and y + 1", E::NotACondition},
        {"x > 0 and ()", E::NotACondition},
        {"x > 0 or (y)", E::NotACondition},
        {"and(x; 3) < y", E::MissingCondition},
        {"y < 2 xor(x; 1)", E::NotACondition},
        {"not(x)", E::NotACondition},
        {"(x > 0 or ) and y < 1", E::MissingCondition},
        {"x > 0 ∧", E::MissingCondition},
        {"x > 0 and y", E::NotACondition},
        {"x and y", E::NotACondition},
        {"not x", E::NotACondition},
        {"(x + 1) or y < 1", E::NotACondition},
        {"(x > 0) (y > 0)", E::MissingOperator},
        {"(x > 0) + 1 < 2", E::MissingOperator},
        {"x > 0 not y > 0", E::MissingOperator},
        {"sin(x > 0) < 1", E::RelationInExpression},
        {"2 * (x > 1) < 3 or y > 0", E::RelationInExpression},
        {"(x > 0)) or y < 0", E::UnmatchedParenthesis},
        {"x > 0 and y = x = 1", E::ChainedEquation},
        {"x > 0 or < 1", E::MissingSide},
        {"x = y = 1 and", E::ChainedEquation},
    };
    for (const auto& [text, error] : errors) {
        const PlotEquation equation = parse(QString::fromUtf8(text));
        QCOMPARE(equation.kind, PlotEquation::Kind::Implicit);
        QVERIFY2(equation.error == error, qPrintable(QStringLiteral("%1 gives %2").arg(QString::fromUtf8(text))
                                                         .arg(int(equation.error))));
    }
}

void TestImplicitPlotSampler::conditions_nest_at_any_depth()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto parse = [&](const QString& text) { return PlotEquation::parse(text, evaluator); };
    // Far deeper than any call stack could follow with recursion.
    constexpr int depth = 100000;
    const QString inner = QStringLiteral("x < 1");
    const PlotEquation groups = parse(QString(depth, QLatin1Char('(')) + inner + QString(depth, QLatin1Char(')')));
    QCOMPARE(groups.error, PlotEquation::Error::None);
    QVERIFY(!groups.hasLogic());
    QCOMPARE(groups.operands, QStringList({QStringLiteral("x"), QStringLiteral("1")}));
    QString negations;
    for (int k = 0; k < depth; ++k)
        negations += QStringLiteral("not (");
    const PlotEquation negated = parse(negations + inner + QString(depth, QLatin1Char(')')));
    QCOMPARE(negated.error, PlotEquation::Error::None);
    QCOMPARE(negated.logic.nodes.size(), qsizetype(depth + 1));
    QCOMPARE(negated.logic.holds({PlotLogic::State::Below}), depth % 2 == 0);
    QCOMPARE(negated.logic.holds({PlotLogic::State::Above}), depth % 2 != 0);
    // Alternating and and or, each one in the parentheses of the next one.
    QString nested = inner;
    for (int k = 0; k < 2000; ++k)
        nested = QStringLiteral("(%1 %2 x < 1)").arg(nested, k % 2 ? QStringLiteral("or") : QStringLiteral("and"));
    const PlotEquation alternating = parse(nested);
    QCOMPARE(alternating.error, PlotEquation::Error::None);
    QCOMPARE(alternating.comparisons.size(), 2001);
    QVector<PlotLogic::State> below(2001, PlotLogic::State::Below);
    QVERIFY(alternating.logic.holds(below));
    below[0] = PlotLogic::State::Above;
    // ((A and B) or C) ... with A false still holds through the last or.
    QVERIFY(alternating.logic.holds(below));
    QVector<double> values(2001, -1);
    QVERIFY(alternating.logic.value(values).f < 0);

    // A deep expression still plots, and the same as without the nesting.
    QString deep = QStringLiteral("x^2 + y^2 < 4");
    for (int k = 0; k < 500; ++k)
        deep = QStringLiteral("not (not (%1))").arg(deep);
    const Viewport view{-3, 3, -3, 3, 240, 240};
    const SampleResult nestedResult = LogicEvaluation(deep).sample(view);
    const Drawn plain = drawLikeThePlots(QStringLiteral("x^2 + y^2 < 4"), view);
    const QImage images[2] = {fillImage(view, nestedResult), fillImage(view, plain.result)};
    PointIndex boundary(view, 2);
    insertPolylines(boundary, plain.dashed);
    const double xScale = view.width / (view.xMax - view.xMin);
    const double yScale = view.height / (view.yMax - view.yMin);
    for (int py = 0; py < images[0].height(); ++py) {
        for (int px = 0; px < images[0].width(); ++px) {
            const QPointF point(view.xMin + (px + 0.5) / xScale, view.yMax - (py + 0.5) / yScale);
            if (images[0].pixel(px, py) != images[1].pixel(px, py))
                QVERIFY2(boundary.distance(point) <= 1.5, qPrintable(describe(point)));
        }
    }
    QVERIFY(nestedResult.curve.isEmpty());
    QVERIFY(!nestedResult.dashedCurve.isEmpty());
}

void TestImplicitPlotSampler::logic_values_match_the_truth_of_the_expression()
{
    using State = PlotLogic::State;
    using Truth = PlotLogic::Truth;
    const PlotLogic empty;
    const auto emptyValue = empty.value({});
    QVERIFY(std::isnan(emptyValue.f));
    QVERIFY(std::isnan(emptyValue.strict));
    QCOMPARE(empty.truth(QVector<State>{}), Truth::Undefined);

    const PlotLogic single = PlotLogic::allOf({PlotLogic::Relation::LessOrEqual});
    QVERIFY(PlotLogic::holds(single.value({0})));
    QCOMPARE(single.truth({State::On}), Truth::True);
    QVERIFY(!PlotLogic::holds(single.value({1})));
    QCOMPARE(single.truth({State::Above}), Truth::False);

    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    // F and S say exactly where the expression holds, also on boundaries,
    // where some comparisons are zero, for every combination of signs and
    // of comparisons without a value. Both are NaN exactly where the
    // expression is undefined in three-valued logic.
    const char* texts[] = {
        "x < 1 and y <= 1",
        "x < 1 or y <= 1",
        "not (x < 1 or y <= 1)",
        "x < 1 xor y <= 1",
        "not (x <= 1 xor y < 1) and x = 0",
        "(x < 1 or y <= 1) and not (x <= 2 and y < 2) or x = y",
        "x < 1 xor y < 1 xor x <= 2",
        "not not not x <= 1",
        "-1 < x <= 1 or not (0 <= y < 1)",
        "x = 0 or y = 0 or x <= y",
        "(x < 1 or x >= 1) and (y <= 1 or y > 1)",
        "not ((x < 1 xor y <= 2) or (x <= 3 and not y < 4))",
    };
    for (const char* text : texts) {
        const PlotEquation equation = PlotEquation::parse(QString::fromUtf8(text), evaluator);
        QVERIFY2(equation.error == PlotEquation::Error::None && equation.hasLogic(), text);
        const qsizetype count = equation.logic.relations.size();
        int combinations = 1;
        for (qsizetype k = 0; k < count; ++k)
            combinations *= 4;
        for (int combination = 0; combination < combinations; ++combination) {
            QVector<double> values;
            QVector<PlotLogic::State> states;
            int digits = combination;
            for (qsizetype k = 0; k < count; ++k) {
                const int digit = digits % 4;
                digits /= 4;
                const int sign = digit - 1;
                if (digit == 3) {
                    values.append(undefined);
                    states.append(PlotLogic::State::Undefined);
                } else if (equation.logic.relations.at(k) == PlotLogic::Relation::Equal) {
                    // The sampler gives an equation a value far from zero, on
                    // the side that tells whether it holds.
                    values.append(sign == 0 ? -1 : 1);
                    states.append(sign == 0 ? PlotLogic::State::On : PlotLogic::State::Above);
                } else {
                    values.append(sign);
                    states.append(sign < 0 ? PlotLogic::State::Below
                                  : sign > 0 ? PlotLogic::State::Above
                                             : PlotLogic::State::On);
                }
            }
            const PlotLogic::Value value = equation.logic.value(values);
            const PlotLogic::Truth truth = equation.logic.truth(states);
            const QString name = QStringLiteral("%1 with %2").arg(QString::fromUtf8(text)).arg(combination);
            QVERIFY2(std::isnan(value.f) == (truth == PlotLogic::Truth::Undefined), qPrintable(name));
            QVERIFY2(std::isnan(value.f) || value.strict <= value.f, qPrintable(name));
            QVERIFY2(PlotLogic::holds(value) == (truth == PlotLogic::Truth::True), qPrintable(name));
        }
    }
}

void TestImplicitPlotSampler::conditions_hold_where_the_expression_holds_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("view");
    for (int r = 0; r < logicRows().size(); ++r) {
        for (int v = 0; v < 2; ++v)
            QTest::addRow("%s, %s", logicRows().at(r).text, v == 0 ? "same scales" : "own scales") << r << v;
    }
}

void TestImplicitPlotSampler::conditions_hold_where_the_expression_holds()
{
    QFETCH(int, row);
    QFETCH(int, view);
    const ChainRow& expected = logicRows().at(row);
    const QString name = QString::fromUtf8(expected.text);
    // The second view has twice as many pixels for each unit of Y as of X.
    const Viewport range = view == 0 ? Viewport{-4, 4, -4, 4, 320, 320} : Viewport{-4, 4, -3.2, 3.2, 240, 384};
    LogicEvaluation evaluation(name);
    QCOMPARE(evaluation.equation().error, PlotEquation::Error::None);
    QVERIFY(evaluation.equation().hasLogic());
    const SampleResult result = evaluation.sample(range);
    // Without equations, one pass.
    QVERIFY(result.evaluations <= ImplicitPlotSampler::maxEvaluations(range.width, range.height));
    QVERIFY(!result.incomplete);
    QVERIFY(!result.limited);
    QVERIFY(!result.overflow);
    const QString problem = verifyRegion(name, expected, range, result, result.curve, result.dashedCurve);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestImplicitPlotSampler::narrow_chains_reach_the_viewport_edges_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("shape");
    QTest::addColumn<double>("gap");
    QTest::addColumn<bool>("lowerIncluded");
    QTest::addColumn<bool>("upperIncluded");
    QTest::addColumn<int>("viewIndex");
    const auto add = [](const char* text, const char* shape, double gap, bool lower = false, bool upper = false) {
        for (int view = 0; view < 3; ++view)
            QTest::addRow("%s, view %d", text, view) << QString::fromLatin1(text) << QString::fromLatin1(shape)
                                                    << gap << lower << upper << view;
    };
    add("x^2 < y^2 < x^2 + 1", "hyperbola", 1);
    add("x^2 <= y^2 <= x^2 + 1", "hyperbola", 1, true, true);
    add("x^2 < y^2 <= x^2 + 1", "hyperbola", 1, false, true);
    add("x^2 <= y^2 < x^2 + 1", "hyperbola", 1, true);
    add("x^2 < y^2 < x^2 + 0.01", "hyperbola", 0.01);
    add("x^2 < y^2 < x^2 + 0.000001", "hyperbola", 0.000001);
    add("0 < y - x < 0.01", "diagonal", 0.01);
    add("0 < y - x^2 < 0.01", "parabola", 0.01);
    add("x^2 < y and y - x^2 + (y - x^2)^2 < 0.000001", "parabola", 0.000001);
    add("0 < y - sin(x) < 0.01", "sine", 0.01);
    add("1 < x^2 + y^2 < 1.01", "ring", 0.01);
    add("1 < x^2 + y^2 < 1.000001", "ring", 0.000001);
    add("0 < x < 0.000001", "vertical", 0.000001);
    add("0 < y < 0.000001", "horizontal", 0.000001);
    add("(x^2 < y^2) and (y^2 < x^2 + 0.000001)", "hyperbola", 0.000001);
    add("(y <= x) xor (y <= x + 0.000001)", "diagonal", 0.000001, false, true);
}

namespace {

// Intersect a polyline with a horizontal or vertical slice. A half-open
// test counts a crossing at a shared vertex just once.
QVector<double> slice(const QVector<QPointF>& points, double at, bool vertical)
{
    QVector<double> hits;
    const auto along = [vertical](const QPointF& point) { return vertical ? point.x() : point.y(); };
    const auto across = [vertical](const QPointF& point) { return vertical ? point.y() : point.x(); };
    for (qsizetype k = 1; k < points.size(); ++k) {
        const QPointF& a = points.at(k - 1);
        const QPointF& b = points.at(k);
        if (std::isfinite(a.x()) && std::isfinite(b.x()) && (along(a) < at) != (along(b) < at)) {
            const double t = (at - along(a)) / (along(b) - along(a));
            hits.append(across(a) + t * (across(b) - across(a)));
        }
    }
    return hits;
}

double filledWidth(const SampleResult& result, double at, bool vertical)
{
    double width = 0;
    for (const QRectF& rect : result.areas) {
        const double lo = vertical ? rect.left() : rect.top();
        const double hi = vertical ? rect.right() : rect.bottom();
        if (lo < at && at <= hi)
            width += vertical ? rect.height() : rect.width();
    }
    for (QPolygonF polygon : result.polygons) {
        polygon.append(polygon.first());
        const QVector<double> hits = slice(polygon, at, vertical);
        if (hits.size() < 2)
            continue;
        const auto [low, high] = std::minmax_element(hits.cbegin(), hits.cend());
        width += *high - *low;
    }
    return width;
}

}

void TestImplicitPlotSampler::narrow_chains_reach_the_viewport_edges()
{
    QFETCH(QString, expression);
    QFETCH(QString, shape);
    QFETCH(double, gap);
    QFETCH(bool, lowerIncluded);
    QFETCH(bool, upperIncluded);
    QFETCH(int, viewIndex);

    const Viewport wide[] = {{-90, 90, -100, 100, 520, 390}, {-51.25, 82.75, -100, 98, 315, 410},
                            {-17.6, 25.1, -32, 29, 810, 490}};
    const Viewport close[] = {{-2.29, 2.71, -2.41, 5.41, 270, 320}, {-1.6, 1.8, -1.9, 3.8, 620, 320},
                             {-1.91, 1.73, -2.5, 6, 360, 710}};
    const bool hyperbola = shape == QLatin1String("hyperbola");
    const bool ring = shape == QLatin1String("ring");
    const bool verticalLine = shape == QLatin1String("vertical");
    const Viewport& view = (hyperbola || (ring && viewIndex == 1) ? wide : close)[viewIndex];
    const bool vertical = !verticalLine;
    const double tolerance = 0.85 * (vertical ? (view.yMax - view.yMin) / view.height
                                              : (view.xMax - view.xMin) / view.width);
    const Drawn drawn = drawLikeThePlots(expression, view);
    QVERIFY(!drawn.result.incomplete);
    QVERIFY(!drawn.result.overflow);
    const auto sides = [=](double lower, double upper) {
        return QVector<std::pair<double, bool>>{{lower, lowerIncluded}, {upper, upperIncluded}};
    };
    QVector<double> slices;
    if (ring) {
        slices = {-0.738, -0.417, -0.162, 0.112, 0.43, 0.716};
        // Both thin rings must close, even in the zoomed-out view.
        int loops = 0;
        for (const QVector<QPointF>& line : polylines(drawn.dashed))
            loops += line.size() > 2 && line.first() == line.last();
        QCOMPARE(loops, 2);
    } else if (hyperbola) {
        slices = {view.xMin, view.xMin + 0.068, view.xMin * 0.829, -2.894, 4.369,
                  view.xMax * 0.802, view.xMax - 0.135, view.xMax};
    } else {
        const double lo = vertical ? view.xMin : view.yMin;
        const double hi = vertical ? view.xMax : view.yMax;
        for (const double t : {0.037, 0.124, 0.237, 0.309, 0.466, 0.612, 0.738, 0.905, 0.955})
            slices.append(lo + t * (hi - lo));
    }
    for (const double at : std::as_const(slices)) {
        QVector<std::pair<double, bool>> expected;
        double width = gap;
        if (hyperbola || ring) {
            const double inner = hyperbola ? qAbs(at) : std::sqrt(1 - at * at);
            const double outer = std::sqrt(inner * inner + gap);
            width = gap / (inner + outer);
            expected = {{-outer, upperIncluded}, {-inner, lowerIncluded}, {inner, lowerIncluded},
                        {outer, upperIncluded}};
        } else if (shape == QLatin1String("diagonal")) {
            expected = sides(at, at + gap);
        } else if (shape == QLatin1String("parabola")) {
            expected = sides(at * at, at * at + gap);
        } else if (shape == QLatin1String("sine")) {
            expected = sides(std::sin(at), std::sin(at) + gap);
        } else {
            expected = sides(0, gap);
        }
        const double visibleLo = vertical ? view.yMin : view.xMin;
        const double visibleHi = vertical ? view.yMax : view.xMax;
        if (expected.first().first <= visibleLo || expected.last().first >= visibleHi)
            continue;
        QVector<std::pair<double, bool>> found;
        for (const double hit : slice(drawn.solid, at, vertical))
            found.append({hit, true});
        for (const double hit : slice(drawn.dashed, at, vertical))
            found.append({hit, false});
        std::sort(found.begin(), found.end());
        const QString location = QStringLiteral("slice at %1").arg(at, 0, 'g', 12);
        QVERIFY2(found.size() == expected.size(), qPrintable(QStringLiteral("%1 has %2 crossings, expected %3")
                                                              .arg(location).arg(found.size()).arg(expected.size())));
        for (qsizetype k = 0; k < expected.size(); ++k) {
            QVERIFY2(qAbs(found.at(k).first - expected.at(k).first) < tolerance, qPrintable(location));
            QCOMPARE(found.at(k).second, expected.at(k).second);
        }
        // The contour geometry and the independently filled area have a
        // positive width on every slice. Both stay on the scale of the
        // true width, even many orders of magnitude below one pixel.
        for (qsizetype k = 0; k < found.size(); k += 2) {
            const double ratio = (found.at(k + 1).first - found.at(k).first) / width;
            QVERIFY2(ratio > 0.5 && ratio < 2.0, qPrintable(QStringLiteral("%1, outline ratio %2").arg(location).arg(ratio)));
        }
        const double ratio = filledWidth(drawn.result, at, vertical) / (width * expected.size() / 2);
        QVERIFY2(ratio > 0.5 && ratio < 2.0, qPrintable(QStringLiteral("%1, fill ratio %2").arg(location).arg(ratio)));
    }
    QVERIFY(!drawn.result.limited);
}

void TestImplicitPlotSampler::narrow_closed_region_between_samples()
{
    // Both circles are within one pixel, around the center of a cell. All
    // of the corners are outside both circles, as is the center of the ring.
    const Viewport view{-2, 2, -2, 2, 256, 256};
    const Drawn drawn = drawLikeThePlots(
        QStringLiteral("0.000004 < (x - 0.0078125)^2 + (y - 0.0078125)^2 < 0.00000401"), view);
    QVERIFY(!drawn.result.incomplete && !drawn.result.limited);
    const auto lines = polylines(drawn.dashed);
    QCOMPARE(lines.size(), 2);
    for (const QVector<QPointF>& line : lines) {
        QVERIFY(line.size() > 2);
        QCOMPARE(line.first(), line.last());
    }
    QCOMPARE(slice(drawn.dashed, 0.008, true).size(), 4);
    QVERIFY(filledWidth(drawn.result, 0.008, true) > 0);
}

void TestImplicitPlotSampler::narrow_boundaries_report_evaluation_limits()
{
    const Viewport view{-90, 90, -100, 100, 520, 390};
    constexpr qsizetype limit = 2000;
    ChainEvaluation evaluation(QStringLiteral("x^2 < y^2 < x^2 + 0.000001"));
    const SampleResult result = evaluation.sample(view, limit);
    QVERIFY(result.evaluations <= limit);
    QVERIFY(result.limited || result.incomplete);
}

void TestImplicitPlotSampler::narrow_boolean_regions_keep_only_their_boundaries()
{
    const Viewport view{-3.1, 4.2, -2.3, 5.7, 250, 420};
    const double y = 0.217;
    for (const auto& test : {std::pair{"x > 0 or x > 1", 0.0}, std::pair{"x > 0 and x > 1", 1.0}}) {
        const Drawn drawn = drawLikeThePlots(QString::fromLatin1(test.first), view);
        QVERIFY(drawn.solid.isEmpty());
        const QVector<double> lines = slice(drawn.dashed, y, false);
        QCOMPARE(lines.size(), 1);
        QVERIFY(qAbs(lines.first() - test.second) < 0.001);
    }
    const Drawn empty = drawLikeThePlots(QStringLiteral("x > 0 and x < 0"), view);
    QVERIFY(empty.solid.isEmpty() && empty.dashed.isEmpty() && empty.result.polygons.isEmpty()
            && empty.result.areas.isEmpty());
    const Drawn full = drawLikeThePlots(QStringLiteral("x > 0 or x <= 0"), view);
    QVERIFY(full.solid.isEmpty() && full.dashed.isEmpty());
    QVERIFY(filledWidth(full.result, y, false) >= view.xMax - view.xMin);
    const Drawn scaled = drawLikeThePlots(QStringLiteral("x > 0.3 or 3*x <= 0.9"), view);
    QVERIFY(scaled.solid.isEmpty() && scaled.dashed.isEmpty());
    QVERIFY(filledWidth(scaled.result, y, false) >= view.xMax - view.xMin);

    const Drawn restricted = drawLikeThePlots(QStringLiteral("0 < y - x < 0.000001 and sqrt(x + 1) >= 0"), view);
    QVERIFY(!restricted.result.incomplete);
    QCOMPARE(slice(restricted.dashed, 0.335, true).size(), 2);
    QCOMPARE(slice(restricted.dashed, -1.124, true).size(), 0);
    QCOMPARE(filledWidth(restricted.result, -1.124, true), 0.0);
}

void TestImplicitPlotSampler::conditions_draw_like_their_equivalents()
{
    // Each pair has the same region and boundary: by De Morgan's laws, with
    // double negation, a chain and its comparisons joined with and, words
    // and symbols, and the order that precedence gives with explicit
    // parentheses.
    const std::pair<const char*, const char*> pairs[] = {
        {"not (x > 0 and y > 0)", "x <= 0 or y <= 0"},
        {"not (x > 0 or y > 0)", "x <= 0 and y <= 0"},
        {"not (x^2 + y^2 < 4)", "x^2 + y^2 >= 4"},
        {"not (not (x^2 + y^2 < 4))", "x^2 + y^2 < 4"},
        {"x > -1 and x < 1", "-1 < x < 1"},
        {"x >= -1 and x < 1 and y > 0", "-1 <= x < 1 and 0 < y"},
        {"x < 1 xor y < 1", "(x < 1 and y >= 1) or (x >= 1 and y < 1)"},
        {"not (x < 1 xor y < 1)", "(x < 1 and y < 1) or (x >= 1 and y >= 1)"},
        {"x > 0 ∧ y > 0", "x > 0 and y > 0"},
        {"¬(x > 0 ∨ y > 0)", "x <= 0 and y <= 0"},
        {"x > 0 and y > 0 or x < -1", "(x > 0 and y > 0) or x < -1"},
        {"x < -1 or x > 0 and y > 0", "x < -1 or (x > 0 and y > 0)"},
        {"not x > 0 and y > 0", "(not x > 0) and y > 0"},
        {"x^2 + y^2 < 4 and y > 0 or x^2 + y^2 < 4 and y <= 0", "x^2 + y^2 < 4"},
        {"x^2 + y^2 = 4 and x > 0", "x > 0 and x^2 + y^2 = 4"},
        {"x^2 + y^2 = 4 or x^2 + y^2 = 4", "x^2 + y^2 = 4"},
        {"x^2 + y^2 = 4 or y^2 + x^2 = 4 and x > 0", "x^2 + y^2 = 4"},
        {"x = 1 and 0 < 1", "x = 1"},
        // Equations with areas, zeros that bound nothing, and operands
        // without a value.
        {"x - x = 0 and x^2 + y^2 < 4", "x^2 + y^2 < 4"},
        {"-(y-x)^2 <= 0", "(y-x)^2 >= 0"},
        {"(y-x)^2 >= 0", "x - x = 0"},
        {"x <= 1 or x >= 1", "0 = 0"},
        {"x < 0 or sqrt(x) >= 0", "x - x = 0"},
        {"x < 0 or sqrt(x) > 2", "x < 0 or x > 4"},
        {"not (sqrt(x) > 2)", "0 <= x <= 4"},
        {"x >= 0 and sqrt(x) < 2", "0 <= x < 4"},
        {"x < 0 and sqrt(x) > 2", "x < 0 and x > 4"},
        // Edges of the domain, jumps and poles, with the style the solution
        // set gives them, on the samples and between them.
        {"ln(4-x^2-y^2) = ln(4-x^2-y^2)", "x^2 + y^2 < 4"},
        {"ln(x) = ln(x)", "x > 0"},
        {"sqrt(x) = sqrt(x)", "x >= 0"},
        {"ln(x - 0.3) = ln(x - 0.3)", "x > 0.3"},
        {"sin(x)/x = sin(x)/x", "x < 0 or x > 0"},
        {"not (ln(x) > 0)", "0 < x <= 1"},
        {"not (ln(x - 0.3) > 0)", "0.3 < x <= 1.3"},
        {"floor(x) = 0", "0 <= x < 1"},
        {"floor(x) = 0 and 0 < y < 2", "0 <= x < 1 and 0 < y < 2"},
        {"x/x = 1", "x < 0 or x > 0"},
        {"1/x > 0", "x > 0"},
        {"1/(x - 0.3) > 0", "x > 0.3"},
        {"x < 1 or x >= 1", "0 = 0"},
    };
    const Viewport viewports[] = {{-3, 3, -3, 3, 240, 240}, {-3, 3, -1.5, 1.5, 200, 300}};
    for (const Viewport& view : viewports) {
        const QRectF visible(QPointF(view.xMin, view.yMin), QPointF(view.xMax, view.yMax));
        for (const auto& [first, second] : pairs) {
            const char* texts[2] = {first, second};
            Drawn drawn[2];
            for (int k = 0; k < 2; ++k) {
                drawn[k] = drawLikeThePlots(QString::fromUtf8(texts[k]), view);
                QVERIFY2(!drawn[k].result.incomplete && !drawn[k].result.overflow, texts[k]);
            }
            const QString name = QStringLiteral("%1 and %2").arg(QString::fromUtf8(first), QString::fromUtf8(second));
            // Each dashed part lies within the accuracy of the sampler of a
            // dashed part of the other, and each solid part of a solid one.
            for (const bool isDashed : {false, true}) {
                PointIndex indexes[2] = {PointIndex(view, 1), PointIndex(view, 1)};
                for (int k = 0; k < 2; ++k)
                    insertPolylines(indexes[k], isDashed ? drawn[k].dashed : drawn[k].solid);
                for (int k = 0; k < 2; ++k) {
                    const QVector<QPointF>& curve = isDashed ? drawn[k].dashed : drawn[k].solid;
                    const QVector<QPointF>& other = isDashed ? drawn[1 - k].dashed : drawn[1 - k].solid;
                    QVERIFY2(curve.isEmpty() == other.isEmpty(), qPrintable(name));
                    for (const QVector<QPointF>& line : polylines(curve)) {
                        for (const QPointF& point : line) {
                            // The grid of a region reaches a cell past the
                            // view, and that of an equation alone does not.
                            if (!visible.contains(point))
                                continue;
                            QVERIFY2(indexes[1 - k].distance(point) <= 1,
                                     qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                        }
                    }
                }
            }
            // The regions differ at most in pixels on the boundary.
            PointIndex boundary(view, 2);
            insertPolylines(boundary, drawn[0].solid);
            insertPolylines(boundary, drawn[0].dashed);
            const QImage images[2] = {fillImage(view, drawn[0].result), fillImage(view, drawn[1].result)};
            const double xScale = view.width / (view.xMax - view.xMin);
            const double yScale = view.height / (view.yMax - view.yMin);
            for (int py = 0; py < images[0].height(); ++py) {
                for (int px = 0; px < images[0].width(); ++px) {
                    if (images[0].pixel(px, py) == images[1].pixel(px, py))
                        continue;
                    const QPointF point(view.xMin + (px + 0.5) / xScale, view.yMax - (py + 0.5) / yScale);
                    QVERIFY2(boundary.distance(point) <= 1.5,
                             qPrintable(QStringLiteral("%1 at %2").arg(name, describe(point))));
                }
            }
        }
    }
}

void TestImplicitPlotSampler::conditions_draw_the_parts_of_equations_that_count()
{
    const Viewport view{-3, 3, -3, 3, 300, 300};
    const double scale = view.width / (view.xMax - view.xMin);
    const auto onCircle = [&](const QPointF& point, double r) { return qAbs(radius(point.x(), point.y()) - r) * scale; };
    const auto points = [](const QVector<QPointF>& curve) {
        QVector<QPointF> result;
        for (const QVector<QPointF>& line : polylines(curve))
            result += line;
        return result;
    };
    const auto covers = [&](const QVector<QPointF>& curve, const QPointF& point) {
        PointIndex index(view, 2);
        insertPolylines(index, curve);
        return index.distance(point) <= 1.5;
    };
    const auto filled = [&](const SampleResult& result, double x, double y) {
        const QImage image = fillImage(view, result);
        return qGray(image.pixel(int((x - view.xMin) * scale), int((view.yMax - y) * scale))) < 128;
    };
    const auto circlePoint = [](double r, double degrees) {
        const double angle = degrees * pi / 180;
        return QPointF(r * std::cos(angle), r * std::sin(angle));
    };

    {
        // Only the arcs where x and y have the same sign, solid, with no
        // region.
        LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 = 4 and ((x > 0 and y > 0) or (x < 0 and y < 0))"));
        const SampleResult result = evaluation.sample(view);
        QVERIFY(!result.incomplete && !result.limited && !result.overflow);
        QVERIFY(result.areas.isEmpty() && result.polygons.isEmpty());
        QVERIFY2(result.dashedCurve.isEmpty(), qPrintable(describe(result.dashedCurve.value(0))));
        for (const QPointF& point : points(result.curve)) {
            QVERIFY2(onCircle(point, 2) < 0.5, qPrintable(describe(point)));
            QVERIFY2(point.x() * point.y() > -1.0 / scale, qPrintable(describe(point)));
        }
        for (double degrees = 3; degrees < 360; degrees += 6) {
            const QPointF point = circlePoint(2, degrees);
            const double offset = std::fmod(degrees, 90);
            if (offset < 2 || offset > 88)
                continue;
            const bool expected = (degrees < 90) || (degrees > 180 && degrees < 270);
            QVERIFY2(covers(result.curve, point) == expected, qPrintable(describe(point)));
        }
    }
    {
        // A line left out of a disk: dashed, as is the circle.
        LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 < 4 and not (y = 0)"));
        const SampleResult result = evaluation.sample(view);
        QVERIFY(result.curve.isEmpty());
        QVERIFY(filled(result, 0.5, 1) && filled(result, -1, -0.5) && !filled(result, 2.5, 1));
        for (double x = -1.9; x <= 1.9; x += 0.1)
            QVERIFY2(covers(result.dashedCurve, QPointF(x, 0)), qPrintable(describe(QPointF(x, 0))));
        QVERIFY(!covers(result.dashedCurve, QPointF(2.5, 0)) && !covers(result.dashedCurve, QPointF(-2.5, 0)));
        QVERIFY(covers(result.dashedCurve, circlePoint(2, 60)));
    }
    {
        // The crossings of two curves, as dots.
        LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 = 4 and y = x"));
        const SampleResult result = evaluation.sample(view);
        const QVector<QVector<QPointF>> lines = polylines(result.curve);
        QCOMPARE(lines.size(), 2);
        for (const QVector<QPointF>& line : lines) {
            QCOMPARE(line.size(), 1);
            QVERIFY2(qAbs(qAbs(line.first().x()) - std::sqrt(2.0)) * scale < 0.5, qPrintable(describe(line.first())));
            QVERIFY2(qAbs(line.first().y() - line.first().x()) * scale < 0.5, qPrintable(describe(line.first())));
        }
        QVERIFY(result.dashedCurve.isEmpty());
    }
    {
        // A circle without those crossings, as open circles on it.
        LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 = 4 and not y = x"));
        const SampleResult result = evaluation.sample(view);
        for (double degrees = 0; degrees < 360; degrees += 10)
            QVERIFY2(covers(result.curve, circlePoint(2, degrees)), qPrintable(QString::number(degrees)));
        const QVector<QVector<QPointF>> rings = polylines(result.dashedCurve);
        QCOMPARE(rings.size(), 2);
        for (const QVector<QPointF>& ring : rings) {
            QCOMPARE(ring.size(), 1);
            QVERIFY2(qAbs(qAbs(ring.first().x()) - std::sqrt(2.0)) * scale < 0.5, qPrintable(describe(ring.first())));
        }
    }
    {
        // Both axes, without marks where they cross.
        LogicEvaluation evaluation(QStringLiteral("x = 0 or y = 0"));
        const SampleResult result = evaluation.sample(view);
        QVERIFY(result.dashedCurve.isEmpty());
        for (double t = -2.9; t <= 2.9; t += 0.2) {
            QVERIFY(covers(result.curve, QPointF(t, 0)));
            QVERIFY(covers(result.curve, QPointF(0, t)));
        }
        for (const QPointF& point : points(result.curve))
            QVERIFY2(qMin(qAbs(point.x()), qAbs(point.y())) * scale < 0.5, qPrintable(describe(point)));
    }
    {
        // A boundary along the curve counts as on it.
        const SampleResult kept = LogicEvaluation(QStringLiteral("y = x and y <= x")).sample(view);
        QVERIFY(kept.dashedCurve.isEmpty());
        for (double t = -2.9; t <= 2.9; t += 0.1)
            QVERIFY2(covers(kept.curve, QPointF(t, t)), qPrintable(describe(QPointF(t, t))));
        const SampleResult none = LogicEvaluation(QStringLiteral("y = x and y < x")).sample(view);
        QVERIFY(none.curve.isEmpty() && none.dashedCurve.isEmpty() && none.areas.isEmpty() && none.polygons.isEmpty());
        // A region with the curve as its own boundary keeps it.
        const SampleResult closed = LogicEvaluation(QStringLiteral("x^2 + y^2 = 4 or x^2 + y^2 < 4")).sample(view);
        QVERIFY(filled(closed, 0.5, 0.5) && !filled(closed, 2.5, 0.5));
        for (double degrees = 0; degrees < 360; degrees += 10)
            QVERIFY2(covers(closed.curve, circlePoint(2, degrees)), qPrintable(QString::number(degrees)));
        QVERIFY2(closed.dashedCurve.isEmpty(), qPrintable(describe(closed.dashedCurve.value(0))));
        // And one that leaves it out of its own boundary.
        const SampleResult open = LogicEvaluation(QStringLiteral("x^2 + y^2 <= 4 and not x^2 + y^2 = 4")).sample(view);
        QVERIFY(filled(open, 0.5, 0.5) && !filled(open, 2.5, 0.5));
        for (double degrees = 0; degrees < 360; degrees += 10)
            QVERIFY2(covers(open.dashedCurve, circlePoint(2, degrees)), qPrintable(QString::number(degrees)));
        QVERIFY2(open.curve.isEmpty(), qPrintable(describe(open.curve.value(0))));
    }
    {
        // Everything but the circle.
        LogicEvaluation evaluation(QStringLiteral("not (x^2 + y^2 = 4)"));
        const SampleResult result = evaluation.sample(view);
        QVERIFY(filled(result, 0, 0) && filled(result, 2.5, 2.5) && filled(result, -2.9, 2.9));
        QVERIFY(result.curve.isEmpty());
        for (double degrees = 0; degrees < 360; degrees += 10)
            QVERIFY2(covers(result.dashedCurve, circlePoint(2, degrees)), qPrintable(QString::number(degrees)));
    }
    {
        // Without a value, not adds no points: sqrt(x) has none for x < 0.
        LogicEvaluation evaluation(QStringLiteral("not (y = sqrt(x))"));
        const SampleResult result = evaluation.sample(view);
        QVERIFY(!filled(result, -1, 1) && !filled(result, -2, -2));
        QVERIFY(filled(result, 1, -1) && filled(result, 1, 2));
        for (double x = 0.5; x < 2.9; x += 0.2)
            QVERIFY2(covers(result.dashedCurve, QPointF(x, std::sqrt(x))), qPrintable(QString::number(x)));
        // The region keeps the edge of the domain, where sqrt(0) has a value.
        for (const QPointF& point : points(result.curve))
            QVERIFY2(qAbs(point.x()) * scale < 1, qPrintable(describe(point)));
        QVERIFY(covers(result.curve, QPointF(0, 1.5)) && covers(result.curve, QPointF(0, -1.5)));
    }
    {
        // A semicircle ends where the other condition does.
        LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 = 4 and x >= 0"));
        const SampleResult result = evaluation.sample(view);
        for (const QPointF& point : points(result.curve))
            QVERIFY2(point.x() > -0.5 / scale, qPrintable(describe(point)));
        QVERIFY(covers(result.curve, circlePoint(2, 89)) && covers(result.curve, circlePoint(2, -89)));
        QVERIFY(!covers(result.curve, circlePoint(2, 95)) && !covers(result.curve, circlePoint(2, 180)));
    }
}

void TestImplicitPlotSampler::equations_intersect_in_a_microscopic_view()
{
    // The lines intersect even when a cross product in plot coordinates
    // would underflow. There is one solution and no area to fill.
    const Viewport view{-1e-200, 1e-200, -2e-200, 2e-200, 390, 320};
    const Drawn drawn = drawLikeThePlots(QStringLiteral("x = y and x = -y"), view);
    QVERIFY(!drawn.result.incomplete);
    QCOMPARE(polylines(drawn.solid), QVector<QVector<QPointF>>{{QPointF(0, 0)}});
    QVERIFY(drawn.dashed.isEmpty() && drawn.result.areas.isEmpty() && drawn.result.polygons.isEmpty());
}

void TestImplicitPlotSampler::conditions_stay_within_evaluation_limits()
{
    const Viewport view{-3, 3, -2, 2, 360, 240};
    const qsizetype limit = ImplicitPlotSampler::maxEvaluations(view.width, view.height);
    // One pass for the region, one for each curve, and one evaluation for
    // each point of a curve and each crossing. The passes share their
    // grid, so the plots find most values of the later passes in their
    // cache.
    LogicEvaluation evaluation(QStringLiteral("x^2 + y^2 = 4 and not (y = x) or (x > 0 and y > 0)"));
    const SampleResult result = evaluation.sample(view);
    QVERIFY(!result.incomplete);
    QVERIFY2(result.calls <= 3 * limit, qPrintable(QString::number(result.calls)));
    // The rough pass takes far fewer.
    const SampleResult rough = evaluation.sample(view, ImplicitPlotSampler::roughCellPx);
    QVERIFY2(rough.calls < result.calls / 2, qPrintable(QStringLiteral("%1 %2").arg(rough.calls).arg(result.calls)));
}


void TestImplicitPlotSampler::solution_sets_draw_across_views_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("view");
    for (int r = 0; r < solutionSetRows().size(); ++r) {
        for (int v = 0; v < int(std::size(solutionViews)); ++v)
            QTest::addRow("%s, %s", solutionSetRows().at(r).text, solutionViews[v].name) << r << v;
    }
}

void TestImplicitPlotSampler::solution_sets_draw_across_views()
{
    QFETCH(int, row);
    QFETCH(int, view);
    const ChainRow& expected = solutionSetRows().at(row);
    const QString name = QString::fromUtf8(expected.text);
    const Viewport& range = solutionViews[view].view;
    const Drawn drawn = drawLikeThePlots(name, range);
    QVERIFY(!drawn.result.incomplete);
    QVERIFY(!drawn.result.overflow);
    const QString problem = verifyRegion(name, expected, range, drawn.result, drawn.solid, drawn.dashed);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestImplicitPlotSampler::unknown_memberships_draw_no_line_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("view");
    for (const char* text : {"sqrt(x - 0.3) = sqrt(x - 0.3)", "sqrt(x - 0.3)/sqrt(x - 0.3) = 1",
                             "(x - 0.3)/(x - 0.3) = 1", "sqrt(4-x^2-y^2) = sqrt(4-x^2-y^2)",
                             "floor(x - 0.3) = 0"}) {
        for (int v = 0; v < int(std::size(solutionViews)); ++v)
            QTest::addRow("%s, %s", text, solutionViews[v].name) << QString::fromUtf8(text) << v;
    }
}

void TestImplicitPlotSampler::unknown_memberships_draw_no_line()
{
    QFETCH(QString, text);
    QFETCH(int, view);
    // Between the samples, sides that settle at a value at the edge of the
    // domain could still have none there, as sqrt(x - 0.3)/sqrt(x - 0.3)
    // has none at x = 0.3, and a jump could have either value. A line there
    // would claim what the samples cannot tell, so none shows. Only where
    // the edge lies on a sample, as at the four points of the circle on the
    // axes, does the sample tell.
    const Viewport& range = solutionViews[view].view;
    const double xScale = range.width / (range.xMax - range.xMin);
    const double yScale = range.height / (range.yMax - range.yMin);
    const Drawn drawn = drawLikeThePlots(text, range);
    QVERIFY(!drawn.result.incomplete);
    const QRectF visible(QPointF(range.xMin, range.yMin), QPointF(range.xMax, range.yMax));
    const bool circle = text.startsWith(QLatin1String("sqrt(4"));
    const bool floor = text.startsWith(QLatin1String("floor"));
    const auto unknown = [&](const QPointF& point) {
        if (circle) {
            const bool onAxis = std::hypot(point.x() * xScale, (point.y() - 2) * yScale) < 2
                || std::hypot(point.x() * xScale, (point.y() + 2) * yScale) < 2
                || std::hypot((point.x() - 2) * xScale, point.y() * yScale) < 2
                || std::hypot((point.x() + 2) * xScale, point.y() * yScale) < 2;
            return !onAxis && qAbs(std::hypot(point.x(), point.y()) - 2) * qMin(xScale, yScale) < 2;
        }
        if (floor)
            return qAbs(point.x() - 0.3) * xScale < 2 || qAbs(point.x() - 1.3) * xScale < 2;
        return qAbs(point.x() - 0.3) * xScale < 2;
    };
    for (const QVector<QPointF>* curve : {&drawn.solid, &drawn.dashed}) {
        for (const QVector<QPointF>& line : polylines(*curve)) {
            for (const QPointF& point : line) {
                QVERIFY2(!visible.contains(point) || !unknown(point), qPrintable(describe(point)));
            }
        }
    }
}

void TestImplicitPlotSampler::three_valued_logic_decides_with_undefined_operands()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    using Truth = PlotLogic::Truth;
    using State = PlotLogic::State;
    const PlotEquation both = PlotEquation::parse(QStringLiteral("x < 0 and y < 0"), evaluator);
    const PlotEquation either = PlotEquation::parse(QStringLiteral("x < 0 or y < 0"), evaluator);
    const PlotEquation exclusive = PlotEquation::parse(QStringLiteral("x < 0 xor y < 0"), evaluator);
    const PlotEquation negated = PlotEquation::parse(QStringLiteral("not x < 0"), evaluator);
    // The truth tables of strong Kleene logic, with T, F and U in order.
    const State states[3] = {State::Below, State::Above, State::Undefined};
    const Truth andTable[3][3] = {{Truth::True, Truth::False, Truth::Undefined},
                                  {Truth::False, Truth::False, Truth::False},
                                  {Truth::Undefined, Truth::False, Truth::Undefined}};
    const Truth orTable[3][3] = {{Truth::True, Truth::True, Truth::True},
                                 {Truth::True, Truth::False, Truth::Undefined},
                                 {Truth::True, Truth::Undefined, Truth::Undefined}};
    const Truth xorTable[3][3] = {{Truth::False, Truth::True, Truth::Undefined},
                                  {Truth::True, Truth::False, Truth::Undefined},
                                  {Truth::Undefined, Truth::Undefined, Truth::Undefined}};
    const Truth notTable[3] = {Truth::False, Truth::True, Truth::Undefined};
    for (int a = 0; a < 3; ++a) {
        QCOMPARE(negated.logic.truth({states[a]}), notTable[a]);
        for (int b = 0; b < 3; ++b) {
            QCOMPARE(both.logic.truth({states[a], states[b]}), andTable[a][b]);
            QCOMPARE(either.logic.truth({states[a], states[b]}), orTable[a][b]);
            QCOMPARE(exclusive.logic.truth({states[a], states[b]}), xorTable[a][b]);
        }
    }

    // The plots evaluate each operand on its own, so a comparison without a
    // value leaves the others theirs, and the expression can still decide.
    LogicEvaluation left(QStringLiteral("x < 0 or sqrt(x) > 2"));
    QVERIFY(left.holds(-1, 0));
    QVERIFY(!left.holds(1, 0));
    QVERIFY(left.holds(9, 0));
    LogicEvaluation all(QStringLiteral("x < 0 or sqrt(x) >= 0"));
    for (const double x : {-3.0, -0.5, 0.0, 0.5, 3.0})
        QVERIFY(all.holds(x, 0));
    LogicEvaluation within(QStringLiteral("not (sqrt(x) > 2)"));
    QVERIFY(!within.holds(-1, 0));
    QVERIFY(within.holds(0, 0) && within.holds(4, 0));
    QVERIFY(!within.holds(5, 0));
    LogicEvaluation never(QStringLiteral("x < 0 and sqrt(x) > 2"));
    for (const double x : {-9.0, -1.0, 0.0, 1.0, 9.0})
        QVERIFY(!never.holds(x, 0));
    LogicEvaluation upTo(QStringLiteral("x >= 0 and sqrt(x) < 2"));
    QVERIFY(!upTo.holds(-1, 0) && upTo.holds(0, 0) && upTo.holds(3.9, 0) && !upTo.holds(4, 0));

    // A chain holds only where all of its comparisons do, so it is false
    // where one fails, and undefined where none fails but one has no value.
    ChainEvaluation chain(QStringLiteral("0 < y < sqrt(x)"));
    const QVector<double> undefinedSecond = chain.values(-1, 0.5);
    QCOMPARE(undefinedSecond.value(0), -0.5);
    QVERIFY(std::isnan(undefinedSecond.value(1)));
}



int main(int argc, char** argv)
{
    TestPlatform::useOffscreenByDefault();
    QApplication app(argc, argv);
    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->complexNumbers = false;
    TestImplicitPlotSampler test;
    return TestGroups::run(test, app.arguments());
}

#include "testimplicitplotsampler.moc"
