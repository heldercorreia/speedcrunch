// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator.h"
#include "core/sessionhistory.h"
#include "core/settings.h"
#include "gui/parametricplotsampler.h"
#include "gui/plotaxis.h"
#include "gui/plotequation.h"
#include "gui/plotparametric.h"
#include "gui/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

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
    explicit EvaluationScope(char angle = 'r')
        : m_scope(*Settings::instance())
    {
        EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
        context.angle = angle;
        context.complexOn = false;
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
              const std::function<QPointF(double)>& point)
{
    ParametricPlotSampler sampler;
    sampler.start(view, domain);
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
        constexpr double limit = 1e9;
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
        m_curve.setUp(m_equation.parametric, m_evaluator);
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
    void coordinates_report_errors();
    void basic_curves_data() { addCurveRows(basicCurves()); }
    void basic_curves();
    void complex_curves_data() { addCurveRows(complexCurves()); }
    void complex_curves();
    void discontinuous_curves_data() { addCurveRows(discontinuousCurves()); }
    void discontinuous_curves();
    void high_frequency_curves_data();
    void high_frequency_curves();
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
    QTest::newRow("one bound") << QStringLiteral("(t; t); t >= 0") << CurveError::DomainFormat;
    QTest::newRow("three bounds") << QStringLiteral("(t; t); 0 < t < 1 < 2") << CurveError::DomainFormat;
    QTest::newRow("expression of t") << QStringLiteral("(t; t); 0 <= 2*t <= 1") << CurveError::DomainFormat;
    QTest::newRow("equation") << QStringLiteral("(t; t); t = 1") << CurveError::DomainFormat;
    QTest::newRow("joined conditions") << QStringLiteral("(t; t); t > 0 and t < 1") << CurveError::DomainFormat;
    QTest::newRow("no relation") << QStringLiteral("(t; t); 5") << CurveError::DomainFormat;
    QTest::newRow("mixed directions") << QStringLiteral("(t; t); 0 < t > 1") << CurveError::DomainDirection;
    QTest::newRow("bound uses t") << QStringLiteral("(t; t); 0 <= t <= t+1") << CurveError::BoundUsesParameter;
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
    curve.setUp(equation.parametric, source);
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

void TestParametricPlot::high_frequency_curves_data()
{
    QTest::addColumn<int>("curve");
    QTest::addColumn<PlotRange>("range");
    QTest::newRow("lissajous 100:101") << 0 << PlotRange{-2, 2, -2, 2};
    QTest::newRow("fast sine") << 1 << PlotRange{-0.5, 1.5, -2, 2};
    QTest::newRow("fast circle") << 2 << PlotRange{-2, 2, -2, 2};
    QTest::newRow("fast circle in the default view") << 2 << PlotRange{};
}

void TestParametricPlot::high_frequency_curves()
{
    QFETCH(int, curve);
    QFETCH(PlotRange, range);
    static const QVector<Curve> curves{
        {"lissajous 100:101", [](double t) { return QPointF(std::cos(100 * t), std::sin(101 * t)); }, {0, 2 * pi}},
        {"fast sine", [](double t) { return QPointF(t, std::sin(1000 * t)); }, {0, 1}},
        {"fast circle", [](double t) { return QPointF(std::cos(1000 * t), std::sin(1000 * t)); }, {0, 2 * pi}},
    };
    const Curve& entry = curves.at(curve);
    const PlotSampler::Viewport view = viewport(range);
    const Result result = sample(view, entry.domain, entry.point);
    QVERIFY(result.evaluations <= ParametricPlotSampler::defaultMaxSamples);
    // Repeated turns keep their shape: no point, no short line and no long
    // line across the curve stands for them.
    const QString problem = verify(entry, view, result, result.limited ? 3.0 : 1.5);
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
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
    // Only the quarter in the first quadrant has points.
    for (const auto& sample : result.samples) {
        const bool inside = sample.t > 0 && sample.t < pi / 2;
        QVERIFY2(defined(sample.point) == inside, qPrintable(QString::number(sample.t, 'g', 17)));
    }
    QCOMPARE(std::count_if(result.curve.cbegin(), result.curve.cend(), [](const QPointF& p) { return !defined(p); }),
             qsizetype(1));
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
