// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "base/anglemode.h"
#include "core/evaluator/evaluator.h"
#include "core/session/sessionhistory.h"
#include "core/settings/settings.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotsampler.h"
#include "gui/plots/plottrace.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QApplication>
#include <QHash>
#include <QLineF>
#include <QSet>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
constexpr double infinity = std::numeric_limits<double>::infinity();
const double pi = std::acos(-1.0);
// Curves on screen must pass this close to every visible point of the
// function, in pixels.
constexpr double coverageTolerancePx = 1;
// Lines and gaps shorter than this, in pixels, do not show under the pen.
constexpr double visibleLengthPx = 1;

double reciprocal(double value)
{
    // The evaluator reports a division by zero as an error.
    return value == 0 ? undefined : 1 / value;
}

QVector<double> multiples(double period, double offset, double from, double to)
{
    QVector<double> points;
    for (double k = std::ceil((from - offset) / period); offset + k * period <= to; ++k)
        points.append(offset + k * period);
    return points;
}

// The first X past an approximate domain edge where the function has a value
// if it has one just after the edge, or none otherwise.
double domainEdge(const std::function<double(double)>& function, double approximate)
{
    const bool definedAfter = !std::isnan(function(approximate + 1e-9 * qMax(1.0, qAbs(approximate))));
    double x = approximate;
    while (!std::isnan(function(x)) == definedAfter)
        x = std::nextafter(x, -infinity);
    while (!std::isnan(function(x)) != definedAfter)
        x = std::nextafter(x, infinity);
    return x;
}

QVector<double> origin(double from, double to)
{
    return from <= 0 && to >= 0 ? QVector<double>{0} : QVector<double>{};
}

QVector<double> nowhere(double, double)
{
    return {};
}

struct Curve {
    QString name;
    // The same function in SpeedCrunch syntax.
    QString expression;
    std::function<double(double)> value;
    // Where the function is not continuous: poles, jumps and domain edges.
    // A point at a break belongs to the part on its right.
    std::function<QVector<double>(double from, double to)> breaks;
    // Where no sampling can follow the curve at this scale, such as waves a
    // few pixels wide.
    std::function<bool(double x, double xScale, double yScale)> unresolvable;
};

const QVector<Curve>& listedCurves()
{
    static const QVector<Curve> curves{
        {QStringLiteral("nested sine"), QStringLiteral("sin(sin(sin(x)))^(cos(pi))"),
         [](double x) { return reciprocal(std::sin(std::sin(std::sin(x)))); },
         [](double from, double to) { return multiples(pi, 0, from, to); }, {}},
        {QStringLiteral("reciprocal"), QStringLiteral("1/x"),
         [](double x) { return reciprocal(x); }, origin, {}},
        {QStringLiteral("reciprocal square"), QStringLiteral("1/x^2"),
         [](double x) { return reciprocal(x * x); }, origin, {}},
        {QStringLiteral("tangent"), QStringLiteral("tan(x)"),
         [](double x) { return std::tan(x); },
         [](double from, double to) { return multiples(pi, pi / 2, from, to); }, {}},
        {QStringLiteral("cosecant"), QStringLiteral("1/sin(x)"),
         [](double x) { return reciprocal(std::sin(x)); },
         [](double from, double to) { return multiples(pi, 0, from, to); }, {}},
        {QStringLiteral("sine of reciprocal"), QStringLiteral("sin(1/x)"),
         [](double x) { return x == 0 ? undefined : std::sin(1 / x); }, origin,
         // Near zero the waves are too narrow for the line between two
         // samples to stay within a pixel of the peaks.
         [](double x, double xScale, double yScale) {
             return 2 * pi * x * x * xScale < 2 * std::sqrt(yScale) + 4;
         }},
        {QStringLiteral("floor"), QStringLiteral("floor(x)"),
         [](double x) { return std::floor(x); },
         [](double from, double to) { return multiples(1, 0, from, to); }, {}},
        {QStringLiteral("square root"), QStringLiteral("sqrt(x)"),
         [](double x) { return x < 0 ? undefined : std::sqrt(x); }, origin, {}},
        {QStringLiteral("exponential"), QStringLiteral("exp(x)"),
         [](double x) { return std::exp(x); }, nowhere, {}},
        {QStringLiteral("steep arctangent"), QStringLiteral("arctan(1000*x)"),
         [](double x) { return std::atan(1000 * x); }, nowhere, {}},
    };
    return curves;
}

double rootOfSine(double x)
{
    const double sine = std::sin(3 * x);
    return sine < 0 ? undefined : std::sqrt(sine);
}

const QVector<Curve>& otherCurves()
{
    static const QVector<Curve> curves{
        // A vertical tangent is steep but continuous.
        {QStringLiteral("cube root"), QStringLiteral("cbrt(x)"),
         [](double x) { return std::cbrt(x); }, nowhere, {}},
        // Jumps between the grid points, after a slope.
        {QStringLiteral("sawtooth"), QStringLiteral("x+0.3-floor(x+0.3)"),
         [](double x) { return x + 0.3 - std::floor(x + 0.3); },
         [](double from, double to) {
             // The first X of each step, as the double sum rounds it.
             QVector<double> points;
             for (double k = std::ceil(from + 0.3); k - 0.3 <= to; ++k) {
                 double x = k - 0.3;
                 while (std::floor(x + 0.3) >= k)
                     x = std::nextafter(x, -infinity);
                 while (std::floor(x + 0.3) < k)
                     x = std::nextafter(x, infinity);
                 points.append(x);
             }
             return points;
         },
         {}},
        // The curve leaves the view at the bottom where its domain ends.
        {QStringLiteral("logarithm"), QStringLiteral("ln(x)"),
         [](double x) { return x <= 0 ? undefined : std::log(x); }, origin, {}},
        // Many domain edges between the grid points, with vertical tangents.
        {QStringLiteral("root of sine"), QStringLiteral("sqrt(sin(3*x))"), rootOfSine,
         [](double from, double to) {
             QVector<double> points = multiples(pi / 3, 0, from, to);
             for (double& point : points)
                 point = domainEdge(rootOfSine, point);
             return points;
         },
         {}},
        // Values far below the smallest double still lie on the axis.
        {QStringLiteral("bell"), QStringLiteral("exp(-x^2)"),
         [](double x) { return std::exp(-x * x); }, nowhere, {}},
    };
    return curves;
}

struct View {
    const char* name;
    double xMin;
    double xMax;
    double yMin;
    double yMax;
};

const View views[] = {
    {"default", -10, 10, -10, 10},
    {"widest", -100, 100, -100, 100},
    {"narrowest", -0.01, 0.01, -0.01, 0.01},
    {"off center", -56, 45, -100, 100},
    {"wide and flat", -100, 100, -2, 2},
    {"narrow and tall", -2, 2, -100, 100},
    {"near poles", 0.5, 3.5, -50, 50},
};

struct GraphSize {
    const char* name;
    double width;
    double height;
};

// The smallest graph the plot canvas allows, a typical dock and a large window.
const GraphSize graphSizes[] = {
    {"small", 120, 100},
    {"medium", 640, 400},
    {"large", 1600, 1000},
};

struct Screen {
    explicit Screen(const PlotSampler::Viewport& view)
        : view(view)
        , xScale(view.width / (view.xMax - view.xMin))
        , yScale(view.height / (view.yMax - view.yMin))
    {}

    QPointF map(const QPointF& point) const
    {
        return {(point.x() - view.xMin) * xScale, qBound(-1e9, (point.y() - view.yMin) * yScale, 1e9)};
    }
    bool inside(const QPointF& screen) const
    {
        return screen.x() >= 0 && screen.x() <= view.width && screen.y() >= 0 && screen.y() <= view.height;
    }
    // The length of the part of a line between two screen points that lies
    // in the view.
    double visibleLength(const QPointF& a, const QPointF& b) const
    {
        double first = 0;
        double last = 1;
        const QPointF delta = b - a;
        const auto keep = [&](double p, double q) {
            if (p == 0)
                return q >= 0;
            const double t = q / p;
            if (p < 0)
                first = qMax(first, t);
            else
                last = qMin(last, t);
            return first <= last;
        };
        if (!keep(-delta.x(), a.x()) || !keep(delta.x(), view.width - a.x())
            || !keep(-delta.y(), a.y()) || !keep(delta.y(), view.height - a.y())) {
            return 0;
        }
        return QLineF(a + first * delta, a + last * delta).length();
    }
    bool crosses(const QPointF& a, const QPointF& b) const
    {
        return visibleLength(a, b) > 0 || inside(a) || inside(b);
    }

    PlotSampler::Viewport view;
    double xScale;
    double yScale;
};

double distanceToLine(const QPointF& point, const QLineF& line)
{
    const QPointF delta = line.p2() - line.p1();
    const double lengthSquared = QPointF::dotProduct(delta, delta);
    const double t = lengthSquared > 0
        ? qBound(0.0, QPointF::dotProduct(point - line.p1(), delta) / lengthSquared, 1.0) : 0.0;
    return QLineF(point, line.p1() + t * delta).length();
}

QString describe(const QPointF& point)
{
    return QStringLiteral("(%1, %2)").arg(point.x(), 0, 'g', 17).arg(point.y(), 0, 'g', 17);
}

struct SampleResult {
    QVector<QPointF> samples;
    qsizetype evaluations = 0;
    qsizetype calls = 0;
    qsizetype gridIntervals = 0;
};

SampleResult sample(const PlotSampler::Viewport& view, const PlotSampler::Function& function,
                    bool refineCurves = true, int stepFactor = 1)
{
    PlotSampler sampler;
    const double step = PlotSampler::gridStepFor(view.xMax - view.xMin) * stepFactor;
    sampler.start(view, step, refineCurves);
    SampleResult result;
    const PlotSampler::Function counted = [&](double x) {
        ++result.calls;
        return function(x);
    };
    while (!sampler.atEnd()) {
        if (!sampler.step(counted))
            break;
    }
    result.evaluations = sampler.evaluations();
    result.gridIntervals = qsizetype(std::ceil(view.xMax / step) - std::floor(view.xMin / step));
    result.samples = sampler.takeSamples();
    return result;
}

// Checks the samples of a curve against the function. Returns a description
// of the first problem, or an empty string.
QString verifySamples(const Curve& curve, const PlotSampler::Viewport& view, const QVector<QPointF>& samples,
                      double valueTolerance, bool checkCoverage)
{
    const Screen screen(view);
    const double span = view.xMax - view.xMin;
    const QVector<double> breaks = curve.breaks(view.xMin - span, view.xMax + span);
    const auto part = [&breaks](double x) {
        return std::upper_bound(breaks.cbegin(), breaks.cend(), x) - breaks.cbegin();
    };
    const auto unresolvable = [&](double x) {
        return curve.unresolvable && curve.unresolvable(x, screen.xScale, screen.yScale);
    };

    // Every sample is a value of the function, in order. Nothing is made up
    // where the function has no value.
    for (qsizetype i = 0; i < samples.size(); ++i) {
        const QPointF& point = samples.at(i);
        // A break may share its position with a neighbor when no double lies
        // between them.
        const bool ordered = i == 0 || point.x() > samples.at(i - 1).x()
            || (point.x() == samples.at(i - 1).x() && (std::isnan(point.y()) || std::isnan(samples.at(i - 1).y())));
        if (!ordered)
            return QStringLiteral("sample %1 at x = %2 is out of order").arg(i).arg(point.x(), 0, 'g', 17);
        if (std::isnan(point.y()))
            continue;
        const double expected = curve.value(point.x());
        if (std::isnan(expected))
            return QStringLiteral("sample %1 lies where the function has no value").arg(describe(point));
        if (unresolvable(point.x()))
            continue;
        const bool matches = std::isinf(point.y())
            ? qAbs(expected) > 1e300 && (expected > 0) == (point.y() > 0)
            : qAbs(point.y() - expected) <= valueTolerance * qMax(1.0, qAbs(expected));
        if (!matches)
            return QStringLiteral("sample %1 differs from %2").arg(describe(point)).arg(expected, 0, 'g', 17);
    }

    // No visible line joins two parts of the curve.
    for (qsizetype i = 1; i < samples.size(); ++i) {
        const QPointF& a = samples.at(i - 1);
        const QPointF& b = samples.at(i);
        if (std::isfinite(a.y()) && std::isfinite(b.y()) && part(a.x()) != part(b.x())
            && screen.visibleLength(screen.map(a), screen.map(b)) > visibleLengthPx) {
            return QStringLiteral("a line from %1 to %2 crosses a discontinuity").arg(describe(a), describe(b));
        }
    }

    // A continuous part has gaps only out of view.
    qsizetype previous = -1;
    for (qsizetype i = 0; i < samples.size(); ++i) {
        if (!std::isfinite(samples.at(i).y()))
            continue;
        if (previous >= 0 && previous + 1 < i) {
            const QPointF& a = samples.at(previous);
            const QPointF& b = samples.at(i);
            if (part(a.x()) == part(b.x()) && !unresolvable(a.x()) && !unresolvable(b.x())
                && screen.visibleLength(screen.map(a), screen.map(b)) > visibleLengthPx) {
                return QStringLiteral("the curve has a gap between %1 and %2").arg(describe(a), describe(b));
            }
        }
        previous = i;
    }

    if (!checkCoverage)
        return {};

    // The lines on screen, for each continuous part.
    QHash<qsizetype, QVector<QLineF>> lines;
    for (qsizetype i = 1; i < samples.size(); ++i) {
        const QPointF& a = samples.at(i - 1);
        const QPointF& b = samples.at(i);
        if (std::isfinite(a.y()) && std::isfinite(b.y()) && part(a.x()) == part(b.x()))
            lines[part(a.x())].append(QLineF(screen.map(a), screen.map(b)));
    }
    const auto distanceToCurve = [&](qsizetype index, const QPointF& point) {
        const QVector<QLineF>& partLines = lines[index];
        auto line = std::lower_bound(partLines.cbegin(), partLines.cend(), point.x() - coverageTolerancePx,
                                     [](const QLineF& line, double x) { return line.p2().x() < x; });
        double nearest = infinity;
        for (; line != partLines.cend() && line->p1().x() <= point.x() + coverageTolerancePx; ++line)
            nearest = qMin(nearest, distanceToLine(point, *line));
        return nearest;
    };

    // Every visible point of the function lies within a pixel of the lines.
    // Probe each part every quarter pixel, closer near its ends, and halve the
    // gaps between probes where the curve moves farther than half a pixel.
    QVector<double> edges{view.xMin};
    for (double point : breaks) {
        if (point >= view.xMin && point <= view.xMax)
            edges.append(point);
    }
    edges.append(view.xMax);
    for (qsizetype k = 0; k + 1 < edges.size(); ++k) {
        const double low = edges.at(k);
        const double high = edges.at(k + 1);
        if (!(low < high))
            continue;
        const qsizetype index = part(low + (high - low) / 2);
        const bool lowBreak = k > 0;
        const bool highBreak = k + 2 < edges.size();
        QVector<double> xs;
        const int count = qMax(1, int(std::ceil((high - low) * screen.xScale / 0.25)));
        // A point at a break belongs to the part on its right.
        for (int i = lowBreak && part(low) != index ? 1 : 0; i <= count - (highBreak ? 1 : 0); ++i)
            xs.append(low + (high - low) * i / count);
        const double quarterPixel = 0.25 / screen.xScale;
        for (int e = 1; e <= 30; ++e) {
            if (lowBreak)
                xs.append(low + std::ldexp(quarterPixel, -e));
            if (highBreak)
                xs.append(high - std::ldexp(quarterPixel, -e));
        }
        std::sort(xs.begin(), xs.end());
        xs.erase(std::unique(xs.begin(), xs.end()), xs.end());

        QVector<QPointF> probes;
        const std::function<void(const QPointF&, const QPointF&, int)> addBetween =
            [&](const QPointF& a, const QPointF& b, int depth) {
                if (depth >= 40 || std::isnan(a.y()) || std::isnan(b.y()) || unresolvable(a.x())
                    || unresolvable(b.x())) {
                    return;
                }
                const QPointF screenA = screen.map(a);
                const QPointF screenB = screen.map(b);
                if (QLineF(screenA, screenB).length() <= 0.5 || !screen.crosses(screenA, screenB))
                    return;
                const double x = a.x() + (b.x() - a.x()) / 2;
                if (!(x > a.x() && x < b.x()))
                    return;
                const QPointF middle(x, curve.value(x));
                addBetween(a, middle, depth + 1);
                probes.append(middle);
                addBetween(middle, b, depth + 1);
            };
        for (qsizetype i = 0; i < xs.size(); ++i) {
            const QPointF point(xs.at(i), curve.value(xs.at(i)));
            if (i > 0)
                addBetween(probes.constLast(), point, 0);
            probes.append(point);
        }

        for (const QPointF& probe : std::as_const(probes)) {
            if (std::isnan(probe.y()) || unresolvable(probe.x()))
                continue;
            const QPointF point = screen.map(probe);
            if (!screen.inside(point))
                continue;
            const double distance = distanceToCurve(index, point);
            if (distance > coverageTolerancePx) {
                return QStringLiteral("the curve passes %1 px from the function at %2")
                    .arg(distance, 0, 'g', 3).arg(describe(probe));
            }
        }
    }
    return {};
}

void addCurveRows(const QVector<Curve>& curves)
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<int>("view");
    QTest::addColumn<int>("size");
    for (int c = 0; c < curves.size(); ++c) {
        for (int v = 0; v < int(std::size(views)); ++v) {
            for (int s = 0; s < int(std::size(graphSizes)); ++s) {
                QTest::addRow("%s, %s, %s", qPrintable(curves.at(c).expression), views[v].name,
                              graphSizes[s].name) << c << v << s;
            }
        }
    }
}

PlotSampler::Viewport viewport(int view, int size)
{
    const View& range = views[view];
    return {range.xMin, range.xMax, range.yMin, range.yMax, graphSizes[size].width, graphSizes[size].height};
}

PlotSampler::Function exactly(const std::function<double(double)>& function)
{
    return [function](double x) { return std::optional<double>(function(x)); };
}

void verifyCurve(const Curve& curve, const PlotSampler::Viewport& view)
{
    const SampleResult full = sample(view, exactly(curve.value));
    QCOMPARE(full.evaluations, full.calls);
    QVERIFY2(full.evaluations <= PlotSampler::maxEvaluations(full.gridIntervals),
             qPrintable(QStringLiteral("%1 evaluations").arg(full.evaluations)));
    // Curves without dense waves stay well below the limit.
    if (!curve.unresolvable) {
        QVERIFY2(full.evaluations <= 4 * (2 * full.gridIntervals + 1),
                 qPrintable(QStringLiteral("%1 evaluations for %2 grid intervals")
                                .arg(full.evaluations).arg(full.gridIntervals)));
    }
    const QString problem = verifySamples(curve, view, full.samples, 0, true);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));

    // The quick first pass uses a coarser grid and only refines poles, jumps
    // and domain edges, which it must still keep apart where its grid can
    // see them. The plots show it only if the finer grid agrees.
    const SampleResult rough = sample(view, exactly(curve.value), false, 4);
    QVERIFY(rough.evaluations <= PlotSampler::maxEvaluations(rough.gridIntervals));
    const double roughStep = 4 * PlotSampler::gridStepFor(view.xMax - view.xMin);
    const QVector<double> breaks = curve.breaks(view.xMin, view.xMax);
    bool separate = true;
    for (qsizetype i = 1; i < breaks.size(); ++i)
        separate = separate && breaks.at(i) - breaks.at(i - 1) > 2 * roughStep;
    if (separate) {
        const QString roughProblem = verifySamples(curve, view, rough.samples, 0, false);
        QVERIFY2(roughProblem.isEmpty(), qPrintable(QStringLiteral("rough pass: ") + roughProblem));
    }
}

class PlotEvaluation {
public:
    explicit PlotEvaluation(const QString& expression)
        : m_scopedContext(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = 'r';
        context.complexOn = false;
        m_scopedContext.apply(context);
        m_evaluator.initializeBuiltInVariables();
        m_evaluator.setExpression(
            m_evaluator.autoFix(expression, Evaluator::ImplicitFunctionArgument::Disabled));
    }

    // Evaluates the expression the way the plots do.
    double operator()(double x)
    {
        m_evaluator.setVariable(QStringLiteral("x"),
                                Quantity(HNumber(QByteArray::number(x, 'g', 17).constData())),
                                Variable::BuiltIn);
        const Quantity result = [this]() {
            const HMath::ScopedWorkingPrecision precision(32);
            return m_evaluator.evalNoAssign();
        }();
        return m_evaluator.error().isEmpty() ? PlotSampler::valueOf(result) : undefined;
    }

private:
    ScopedEvaluationContext m_scopedContext;
    Evaluator m_evaluator;
};

double valueOfExpression(const QString& expression, bool complex = false)
{
    ScopedEvaluationContext scopedContext(*Settings::instance());
    EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
    context.complexOn = complex;
    scopedContext.apply(context);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.setExpression(expression);
    const Quantity result = evaluator.evalNoAssign();
    return evaluator.error().isEmpty() ? PlotSampler::valueOf(result) : undefined;
}

} // namespace

class TestPlotSampler : public QObject {
    Q_OBJECT

private slots:
    void listed_curves_data() { addCurveRows(listedCurves()); }
    void listed_curves();
    void other_curves_data() { addCurveRows(otherCurves()); }
    void other_curves();
    void curves_evaluate_like_the_plots_data();
    void curves_evaluate_like_the_plots();
    void values_beyond_double_range();
    void infinite_values_lie_off_screen();
    void undefined_values_leave_gaps();
    void dense_curves_stay_within_limits_data();
    void dense_curves_stay_within_limits();
    void sampling_stops_with_the_function();
    void views_reuse_grid_points();
    void closely_spaced_samples_remain_distinct();
    void logarithmic_axes_data();
    void logarithmic_axes();
    void logarithmic_axes_spread_samples_over_decades();
    void logarithmic_axes_break_at_discontinuities_data();
    void logarithmic_axes_break_at_discontinuities();
    void logarithmic_axes_reach_the_coordinate_limits_data();
    void logarithmic_axes_reach_the_coordinate_limits();
    void trace_refines_in_screen_space();
    void trace_rejects_jumps_and_unrelated_inequality_edges();
};

void TestPlotSampler::trace_refines_in_screen_space()
{
    Evaluator evaluator;
    const PlotTrace::View view{{-2, 2, -2, 2}, QRectF(0, 0, 900, 200), {}};
    const QVector<QPointF> absent;
    const QVector<double> parameters;
    // The sample chord misses the circle. The trace must project the point
    // onto the equation, including when it has a repeated factor.
    const QVector<QPointF> points{{0.68, 0.73}, {0.73, 0.68}};
    for (const QString& text : {QStringLiteral("x^2 + y^2 = 1"),
                               QStringLiteral("1e400 * (x^2 + y^2 - 1)^2 = 0")}) {
        const PlotEquation equation = PlotEquation::parse(text, evaluator);
        PlotTrace::Expression trace(equation, evaluator, {}, AngleMode::Radian);
        const PlotTrace::Geometry curve{12, 42, equation.kind, points, absent, parameters};
        const auto hit = PlotTrace::nearest(curve, view, view.screen({0.705, 0.705}), PlotTrace::hitRadius);
        QVERIFY(hit);
        const auto result = trace.refine(curve, view, *hit, QDeadlineTimer(100));
        QVERIFY(result);
        QCOMPARE(result->id, 12);
        QCOMPARE(result->revision, 42);
        const QPointF point = result->coordinates;
        QVERIFY(std::abs(std::hypot(point.x(), point.y()) - 1) < 1e-7);
    }
}

void TestPlotSampler::trace_rejects_jumps_and_unrelated_inequality_edges()
{
    Evaluator evaluator;
    const PlotTrace::View view{{-2, 2, -2, 2}, QRectF(0, 0, 400, 400), {}};
    const QVector<QPointF> absent;
    const QVector<double> parameters;
    const QVector<QPointF> apparentEdge{{0, -0.02}, {0, 0.02}};
    for (const QString& text : {QStringLiteral("floor(x) = -0.5"), QStringLiteral("sqrt(x) <= 1")}) {
        const PlotEquation equation = PlotEquation::parse(text, evaluator);
        PlotTrace::Expression trace(equation, evaluator, {}, AngleMode::Radian);
        const PlotTrace::Geometry curve{1, 1, PlotEquation::Kind::Implicit, apparentEdge, absent, parameters};
        const auto hit = PlotTrace::nearest(curve, view, view.screen({0, 0}), PlotTrace::hitRadius);
        QVERIFY(hit);
        QVERIFY(!trace.refine(curve, view, *hit, QDeadlineTimer(100)));
    }
}

void TestPlotSampler::listed_curves()
{
    QFETCH(int, curve);
    QFETCH(int, view);
    QFETCH(int, size);
    verifyCurve(listedCurves().at(curve), viewport(view, size));
}

void TestPlotSampler::other_curves()
{
    QFETCH(int, curve);
    QFETCH(int, view);
    QFETCH(int, size);
    verifyCurve(otherCurves().at(curve), viewport(view, size));
}

void TestPlotSampler::curves_evaluate_like_the_plots_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<int>("view");
    const QVector<Curve> curves = listedCurves() + otherCurves();
    for (int c = 0; c < curves.size(); ++c) {
        for (int v : {0, 1, 6})
            QTest::addRow("%s, %s", qPrintable(curves.at(c).expression), views[v].name) << c << v;
    }
}

void TestPlotSampler::curves_evaluate_like_the_plots()
{
    QFETCH(int, curve);
    QFETCH(int, view);
    const Curve expected = (listedCurves() + otherCurves()).at(curve);
    PlotEvaluation evaluation(expected.expression);
    const PlotSampler::Viewport range = viewport(view, 1);
    const SampleResult result = sample(range, [&](double x) { return std::optional<double>(evaluation(x)); });
    QVERIFY(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals));
    // The plots evaluate with 32 digits. Close to a pole, the last digit of
    // X changes the value much more than the rounding of the result.
    const QString problem = verifySamples(expected, range, result.samples, 1e-6, true);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestPlotSampler::values_beyond_double_range()
{
    QCOMPARE(valueOfExpression(QStringLiteral("2.5")), 2.5);
    QCOMPARE(valueOfExpression(QStringLiteral("-1e300")), -1e300);
    QCOMPARE(valueOfExpression(QStringLiteral("1e400")), infinity);
    QCOMPARE(valueOfExpression(QStringLiteral("-1e400")), -infinity);
    QCOMPARE(valueOfExpression(QStringLiteral("exp(1000)")), infinity);
    QCOMPARE(valueOfExpression(QStringLiteral("1e1000000")), infinity);
    // Just above the largest double.
    QCOMPARE(valueOfExpression(QStringLiteral("1.8e308")), infinity);
    QCOMPARE(valueOfExpression(QStringLiteral("1.7976931348623157e308")), std::numeric_limits<double>::max());

    // Values too small for a double are zero on any scale, with their sign.
    const double tiny = valueOfExpression(QStringLiteral("1e-400"));
    QCOMPARE(tiny, 0.0);
    QVERIFY(!std::signbit(tiny));
    const double negativeTiny = valueOfExpression(QStringLiteral("-exp(-1000)"));
    QCOMPARE(negativeTiny, 0.0);
    QVERIFY(std::signbit(negativeTiny));
    QCOMPARE(valueOfExpression(QStringLiteral("1e-1000000")), 0.0);
    QCOMPARE(valueOfExpression(QStringLiteral("0")), 0.0);
    const double subnormal = valueOfExpression(QStringLiteral("1e-310"));
    QVERIFY(subnormal >= 0 && subnormal < 1e-300);

    // No real value.
    QVERIFY(std::isnan(valueOfExpression(QStringLiteral("sqrt(-1)"))));
    QVERIFY(std::isnan(valueOfExpression(QStringLiteral("sqrt(-4)"), true)));
    QCOMPARE(valueOfExpression(QStringLiteral("sqrt(4)"), true), 2.0);
    QVERIFY(std::isnan(valueOfExpression(QStringLiteral("1/0"))));

    // Values with units have no place on the axes.
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.setExpression(QStringLiteral("2 meter"));
    const Quantity length = evaluator.evalNoAssign();
    QVERIFY2(evaluator.error().isEmpty(), qPrintable(evaluator.error()));
    QVERIFY(!length.isDimensionless());
    QVERIFY(std::isnan(PlotSampler::valueOf(length)));
}

void TestPlotSampler::infinite_values_lie_off_screen()
{
    // Values past the double range on both sides of a sign change, as at a
    // pole that overflows.
    const Curve curve{QStringLiteral("overflowing pole"), {},
                      [](double x) { return x < 0 ? (x > -1e-3 ? -infinity : 1 / x) : (x < 1e-3 ? infinity : 1 / x); },
                      origin, {}};
    for (int v = 0; v < int(std::size(views)); ++v) {
        const PlotSampler::Viewport view = viewport(v, 1);
        const SampleResult result = sample(view, exactly(curve.value));
        QVERIFY(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals));
        const QString problem = verifySamples(curve, view, result.samples, 0, true);
        QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(views[v].name, problem)));
    }

    // A curve that overflows while still rising reaches the top of the view.
    const Curve rising{QStringLiteral("overflow"), {},
                       [](double x) { return x > 1 ? infinity : std::exp(400 * x); }, nowhere, {}};
    const PlotSampler::Viewport view = viewport(0, 1);
    const SampleResult result = sample(view, exactly(rising.value));
    const QString problem = verifySamples(rising, view, result.samples, 0, true);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
}

void TestPlotSampler::undefined_values_leave_gaps()
{
    // A gap between two parts of the domain stays empty, also where it is
    // narrower than a pixel, once a sample lands in it. Grid points lie on
    // multiples of powers of two, such as 0.5.
    for (const double halfWidth : {1.5, 0.03, 1e-6}) {
        const double low = 0.5 - halfWidth;
        const double high = 0.5 + halfWidth;
        const Curve curve{QStringLiteral("gap"), {},
                          [=](double x) { return x > low && x < high ? undefined : x; },
                          [=](double from, double to) {
                              QVector<double> points;
                              if (low >= from && low <= to)
                                  points.append(std::nextafter(low, infinity));
                              if (high >= from && high <= to)
                                  points.append(high);
                              return points;
                          },
                          {}};
        const PlotSampler::Viewport view = viewport(0, 1);
        const SampleResult result = sample(view, exactly(curve.value));
        const QString problem = verifySamples(curve, view, result.samples, 0, false);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        const bool joined = std::any_of(result.samples.cbegin() + 1, result.samples.cend(), [&](const QPointF& b) {
            const QPointF& a = *(&b - 1);
            return std::isfinite(a.y()) && std::isfinite(b.y()) && a.x() <= low && b.x() >= high;
        });
        QVERIFY2(!joined, qPrintable(QStringLiteral("a line spans the gap of width %1").arg(2 * halfWidth)));
    }

    // Nothing is drawn where the function never has a value.
    const SampleResult nothing = sample(viewport(0, 1), exactly([](double) { return undefined; }));
    QVERIFY(std::none_of(nothing.samples.cbegin(), nothing.samples.cend(),
                         [](const QPointF& point) { return std::isfinite(point.y()); }));
    QVERIFY(nothing.evaluations <= 2 * nothing.gridIntervals + 1);
}

void TestPlotSampler::dense_curves_stay_within_limits_data()
{
    QTest::addColumn<int>("curve");
    QTest::newRow("dense waves") << 0;
    QTest::newRow("waves faster near zero") << 1;
    QTest::newRow("noise") << 2;
    QTest::newRow("jumps everywhere") << 3;
    QTest::newRow("holes everywhere") << 4;
}

void TestPlotSampler::dense_curves_stay_within_limits()
{
    QFETCH(int, curve);
    const std::function<double(double)> functions[] = {
        [](double x) { return std::sin(std::sin(std::sin(125 * x))); },
        [](double x) { return x == 0 ? undefined : std::sin(1e6 / x) / x; },
        [](double x) {
            // A fixed pseudo-random value for each X.
            quint64 bits;
            std::memcpy(&bits, &x, sizeof bits);
            bits = (bits ^ (bits >> 31)) * 0x9e3779b97f4a7c15ULL;
            return double(bits >> 11) / double(1ULL << 53) * 200 - 100;
        },
        [](double x) { return std::floor(x * 1000) / 10; },
        [](double x) { return std::fmod(std::abs(x) * 1000, 1) < 0.5 ? x : undefined; },
    };
    for (int v = 0; v < int(std::size(views)); ++v) {
        for (int s = 0; s < int(std::size(graphSizes)); ++s) {
            const PlotSampler::Viewport view = viewport(v, s);
            const SampleResult result = sample(view, exactly(functions[curve]));
            QVERIFY2(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals),
                     qPrintable(QStringLiteral("%1 evaluations in %2").arg(result.evaluations).arg(views[v].name)));
            QCOMPARE(result.evaluations, result.calls);
            for (qsizetype i = 1; i < result.samples.size(); ++i)
                QVERIFY(result.samples.at(i).x() > result.samples.at(i - 1).x());
        }
    }
}

void TestPlotSampler::sampling_stops_with_the_function()
{
    PlotSampler sampler;
    const PlotSampler::Viewport view = viewport(0, 1);
    sampler.start(view, PlotSampler::gridStepFor(view.xMax - view.xMin), true);
    int calls = 0;
    const PlotSampler::Function function = [&](double x) -> std::optional<double> {
        if (++calls > 100)
            return std::nullopt;
        return std::tan(x);
    };
    int steps = 0;
    while (!sampler.atEnd() && sampler.step(function))
        ++steps;
    QVERIFY(!sampler.atEnd());
    QCOMPARE(calls, 101);
    QVERIFY(steps >= 100);
    QCOMPARE(sampler.evaluations(), 100);
}

void TestPlotSampler::views_reuse_grid_points()
{
    // The grid is tied to the X axis. After a pan, or a zoom by a power of
    // two, the points of the grid that stay in view are the same.
    const auto gridPoints = [](const PlotSampler::Viewport& view) {
        QSet<double> points;
        const SampleResult result = sample(view, exactly([](double x) { return x; }));
        for (const QPointF& point : result.samples)
            points.insert(point.x());
        return points;
    };
    const QSet<double> original = gridPoints({-10, 10, -10, 10, 640, 400});
    const QSet<double> panned = gridPoints({-7.3, 12.7, -10, 10, 640, 400});
    const QSet<double> zoomed = gridPoints({-5, 5, -10, 10, 640, 400});
    for (double x : original) {
        if (x >= -7.3 && x <= 10)
            QVERIFY2(panned.contains(x), qPrintable(QString::number(x)));
        if (x >= -5 && x <= 5)
            QVERIFY2(zoomed.contains(x), qPrintable(QString::number(x)));
    }
}

void TestPlotSampler::closely_spaced_samples_remain_distinct()
{
    for (const auto& view : {PlotSampler::Viewport{0, 1e-320, 0, 1e-320, 720, 440},
                             PlotSampler::Viewport{1e12, 1e12 + 1, 1e12, 1e12 + 1, 720, 440}}) {
        const auto result = sample(view, exactly([](double x) { return x; }));
        QVERIFY(result.samples.size() > PlotSampler::minGridIntervals);
        QVERIFY(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals));
        QVERIFY(result.samples.first().x() <= view.xMin);
        QVERIFY(result.samples.last().x() >= view.xMax);
        double last = -infinity;
        for (const QPointF& point : result.samples) {
            QCOMPARE(point.x(), point.y());
            QVERIFY(point.x() > last);
            last = point.x();
        }
    }
}

// What a function looks like on axes with given scales, in transformed
// coordinates.
enum class Shape { Line, Nothing, PositiveLobes, TwoBranches };

void TestPlotSampler::logarithmic_axes_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("xLog");
    QTest::addColumn<bool>("yLog");
    QTest::addColumn<int>("shape");
    QTest::addColumn<double>("slope");
    const auto row = [](const char* expression, bool xLog, bool yLog, Shape shape, double slope = 0) {
        QTest::addRow("%s, %s-%s", expression, xLog ? "log" : "linear", yLog ? "log" : "linear")
            << QString::fromUtf8(expression) << xLog << yLog << int(shape) << slope;
    };
    row("x", false, false, Shape::Line, 1);
    row("x", true, true, Shape::Line, 1);
    row("x^2", true, true, Shape::Line, 2);
    row("x^3", true, true, Shape::Line, 3);
    row("1/x", true, true, Shape::Line, -1);
    row("sqrt(x)", true, true, Shape::Line, 0.5);
    row("10^x", false, true, Shape::Line, 1);
    row("exp(x)", false, true, Shape::Line, std::log10(std::exp(1.0)));
    row("log10(x)", true, false, Shape::Line, 1);
    row("ln(x)", true, false, Shape::Line, std::log(10.0));
    row("-x", true, true, Shape::Nothing);
    row("0", false, true, Shape::Nothing);
    row("1", true, true, Shape::Line, 0);
    row("sin(x)", false, true, Shape::PositiveLobes);
    row("abs(x)", false, true, Shape::TwoBranches);
    row("x^2", false, true, Shape::TwoBranches);
}

void TestPlotSampler::logarithmic_axes()
{
    QFETCH(QString, expression);
    QFETCH(bool, xLog);
    QFETCH(bool, yLog);
    QFETCH(int, shape);
    QFETCH(double, slope);
    const PlotScales scales{xLog ? PlotScale::Log10 : PlotScale::Linear, yLog ? PlotScale::Log10 : PlotScale::Linear};
    const PlotRange view = PlotAxis::forward(scales, PlotAxis::defaultRange(scales));
    const PlotSampler::Viewport viewport{view.xMin, view.xMax, view.yMin, view.yMax, 640, 400};
    PlotEvaluation evaluation(expression);
    // The samples are transformed coordinates, and the expression gets and
    // gives original ones, as in the plots.
    const SampleResult result = sample(viewport, [&](double x) {
        return std::optional<double>(PlotAxis::forward(scales.y, evaluation(PlotAxis::inverse(scales.x, x))));
    });
    QVERIFY(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals));
    QVector<QVector<QPointF>> runs;
    bool broken = true;
    for (const QPointF& point : std::as_const(result.samples)) {
        if (!std::isfinite(point.y())) {
            broken = true;
            continue;
        }
        if (broken)
            runs.append(QVector<QPointF>());
        runs.last().append(point);
        broken = false;
    }
    const auto onLine = [&](const QVector<QPointF>& run) {
        const double offset = run.first().y() - slope * run.first().x();
        for (const QPointF& point : run) {
            if (qAbs(point.y() - (slope * point.x() + offset)) > 1e-9 * (1 + qAbs(point.y())))
                return false;
        }
        return true;
    };
    // An end next to a value the Y axis cannot show leaves the view below.
    const auto leavesBelow = [&](const QPointF& end) { return end.y() < view.yMin; };
    switch (Shape(shape)) {
    case Shape::Line:
        QCOMPARE(runs.size(), 1);
        QVERIFY(runs.first().first().x() <= view.xMin);
        QVERIFY(runs.first().last().x() >= view.xMax);
        QVERIFY(onLine(runs.first()));
        break;
    case Shape::Nothing:
        QVERIFY(runs.isEmpty());
        break;
    case Shape::PositiveLobes: {
        // sin(x) is above zero on four parts of the view from -10 to 10.
        QCOMPARE(runs.size(), 4);
        for (const QVector<QPointF>& run : std::as_const(runs)) {
            for (const QPointF& point : run)
                QVERIFY(std::sin(point.x()) > 0);
            if (run.first().x() > view.xMin)
                QVERIFY(leavesBelow(run.first()));
            if (run.last().x() < view.xMax)
                QVERIFY(leavesBelow(run.last()));
        }
        break;
    }
    case Shape::TwoBranches:
        QCOMPARE(runs.size(), 2);
        QVERIFY(runs.first().last().x() < 0 && leavesBelow(runs.first().last()));
        QVERIFY(runs.last().first().x() > 0 && leavesBelow(runs.last().first()));
        break;
    }
}

void TestPlotSampler::logarithmic_axes_spread_samples_over_decades()
{
    // A logarithmic X axis over 12 decades gets as many samples in each
    // decade, not most of them in the last one.
    const double low = PlotAxis::forward(PlotScale::Log10, 1e-6);
    const double high = PlotAxis::forward(PlotScale::Log10, 1e6);
    const PlotSampler::Viewport view{low, high, -10, 10, 640, 400};
    const SampleResult result = sample(view, [](double x) {
        return std::optional<double>(std::log10(PlotAxis::inverse(PlotScale::Log10, x)));
    });
    QVector<int> perDecade(12);
    for (const QPointF& point : std::as_const(result.samples)) {
        const int decade = int(std::floor(point.x() - low));
        if (decade >= 0 && decade < 12)
            ++perDecade[decade];
    }
    const auto [fewest, most] = std::minmax_element(perDecade.cbegin(), perDecade.cend());
    QVERIFY2(*fewest >= 64 && *most <= *fewest + 2, qPrintable(QString::number(*fewest)));
}

void TestPlotSampler::logarithmic_axes_break_at_discontinuities_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("xLog");
    QTest::addColumn<double>("xMin");
    QTest::addColumn<double>("xMax");
    // Where the curve must not join: poles, places without a value, and
    // places where the value reaches or crosses zero.
    QTest::addColumn<QVector<double>>("breaks");
    const auto row = [](const char* expression, bool xLog, double xMin, double xMax, const QVector<double>& breaks) {
        QTest::addRow("%s, %s X", expression, xLog ? "log" : "linear")
            << QString::fromUtf8(expression) << xLog << xMin << xMax << breaks;
    };
    const auto halfPeriods = [](double offset, double from, double to) {
        QVector<double> points;
        for (double k = std::ceil((from - offset) / (pi / 2)); offset + k * pi / 2 <= to; ++k)
            points.append(offset + k * pi / 2);
        return points;
    };
    for (bool xLog : {false, true}) {
        const double low = xLog ? 0.1 : -10;
        const double high = 10;
        row("1 / (x - 1)", xLog, low, high, {1});
        // tan(x) has a pole at each odd multiple of pi / 2 and crosses zero
        // at each multiple of pi.
        row("tan(x)", xLog, low, high, halfPeriods(0, low, high));
        row("sin(x)", xLog, low, high, multiples(pi, 0, low, high));
        row("abs(x - 1)", xLog, low, high, {1});
        row("(x - 1)^2", xLog, low, high, {1});
        row("ln(x)", xLog, low, high, {0, 1});
    }
}

void TestPlotSampler::logarithmic_axes_break_at_discontinuities()
{
    QFETCH(QString, expression);
    QFETCH(bool, xLog);
    QFETCH(double, xMin);
    QFETCH(double, xMax);
    QFETCH(QVector<double>, breaks);
    const PlotScales scales{xLog ? PlotScale::Log10 : PlotScale::Linear, PlotScale::Log10};
    const PlotRange view = PlotAxis::forward(scales, {xMin, xMax, 0.01, 100});
    const PlotSampler::Viewport viewport{view.xMin, view.xMax, view.yMin, view.yMax, 640, 400};
    PlotEvaluation evaluation(expression);
    const SampleResult result = sample(viewport, [&](double x) {
        return std::optional<double>(PlotAxis::forward(scales.y, evaluation(PlotAxis::inverse(scales.x, x))));
    });
    QVERIFY(result.evaluations <= PlotSampler::maxEvaluations(result.gridIntervals));
    QVector<double> positions;
    for (double point : std::as_const(breaks)) {
        const double position = PlotAxis::forward(scales.x, point);
        if (std::isfinite(position))
            positions.append(position);
    }
    const auto outside = [&](double y) { return y < view.yMin || y > view.yMax; };
    const QVector<QPointF>& samples = result.samples;
    int runs = 0;
    for (qsizetype i = 0; i < samples.size(); ++i) {
        const QPointF& point = samples.at(i);
        if (!std::isfinite(point.y()))
            continue;
        const bool first = i == 0 || !std::isfinite(samples.at(i - 1).y());
        const bool last = i + 1 == samples.size() || !std::isfinite(samples.at(i + 1).y());
        runs += first;
        // A curve that ends inside the chart, at a pole, at the end of its
        // values or at zero, runs past the top or the bottom first.
        if ((first && point.x() > view.xMin) || (last && point.x() < view.xMax)) {
            QVERIFY2(outside(point.y()),
                     qPrintable(QStringLiteral("ends in view at %1, %2").arg(point.x()).arg(point.y())));
        }
        if (last)
            continue;
        // No line that shows crosses a break.
        const QPointF& next = samples.at(i + 1);
        for (double position : std::as_const(positions)) {
            if (point.x() < position && position < next.x()) {
                const bool hidden = (point.y() < view.yMin && next.y() < view.yMin)
                    || (point.y() > view.yMax && next.y() > view.yMax);
                QVERIFY2(hidden, qPrintable(QStringLiteral("joins across %1").arg(position)));
            }
        }
    }
    QVERIFY(runs >= 1);
}

void TestPlotSampler::logarithmic_axes_reach_the_coordinate_limits_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<double>("xMin");
    QTest::addColumn<double>("yMin");
    QTest::addColumn<double>("slope");
    // Four decades from each coordinate limit, with the values in view.
    QTest::newRow("x / 1e-100") << QStringLiteral("x / 1e-100") << 1e-100 << 1.0 << 1.0;
    QTest::newRow("x / 1e100") << QStringLiteral("x / 1e100") << 1e96 << 1e-4 << 1.0;
    QTest::newRow("x near 1e-100") << QStringLiteral("x") << 1e-100 << 1e-100 << 1.0;
    QTest::newRow("x near 1e100") << QStringLiteral("x") << 1e96 << 1e96 << 1.0;
    QTest::newRow("1 / x near 1e-100") << QStringLiteral("1 / x") << 1e-100 << 1e96 << -1.0;
    QTest::newRow("1 / x near 1e100") << QStringLiteral("1 / x") << 1e96 << 1e-100 << -1.0;
}

void TestPlotSampler::logarithmic_axes_reach_the_coordinate_limits()
{
    QFETCH(QString, expression);
    QFETCH(double, xMin);
    QFETCH(double, yMin);
    QFETCH(double, slope);
    const PlotScales scales{PlotScale::Log10, PlotScale::Log10};
    const PlotRange view = PlotAxis::forward(scales, {xMin, xMin * 1e4, yMin, yMin * 1e4});
    const PlotSampler::Viewport viewport{view.xMin, view.xMax, view.yMin, view.yMax, 640, 400};
    PlotEvaluation evaluation(expression);
    const SampleResult result = sample(viewport, [&](double x) {
        return std::optional<double>(PlotAxis::forward(scales.y, evaluation(PlotAxis::inverse(scales.x, x))));
    });
    // One straight line across the whole view, which it crosses from one
    // corner to the other.
    QVERIFY(!result.samples.isEmpty());
    int inView = 0;
    for (const QPointF& point : std::as_const(result.samples)) {
        QVERIFY2(std::isfinite(point.y()), qPrintable(QString::number(point.x(), 'g', 17)));
        const double expected = slope > 0 ? view.yMin + (point.x() - view.xMin) : view.yMax - (point.x() - view.xMin);
        QVERIFY2(qAbs(point.y() - expected) < 1e-9,
                 qPrintable(QStringLiteral("%1, %2").arg(point.x(), 0, 'g', 17).arg(point.y(), 0, 'g', 17)));
        inView += point.x() >= view.xMin && point.x() <= view.xMax;
    }
    QVERIFY(inView >= PlotSampler::minGridIntervals);
}

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->complexNumbers = false;
    TestPlotSampler test;
    return QTest::qExec(&test, argc, argv);
}

#include "testplotsampler.moc"
