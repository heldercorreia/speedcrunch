// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/testgroups.h"
#include "tests/cases/plotintersectioncases.h"

#include "core/evaluator/evaluator.h"
#include "core/session/sessionhistory.h"
#include "core/settings/settings.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotintersectionoverlap.h"
#include "gui/plots/plotintersections.h"
#include "gui/plots/plotlogicsampler.h"
#include "math/quantity.h"

#include <QElapsedTimer>
#include <QTest>

#include <algorithm>
#include <chrono>
#include <cmath>

Q_DECLARE_METATYPE(PlotIntersectionCase)

namespace {

using namespace PlotIntersections;

const QDeadlineTimer unlimited(QDeadlineTimer::Forever);
const double undefined = std::numeric_limits<double>::quiet_NaN();
// How many values the samplers have asked for.
qint64 sampledValues = 0;

PlotTrace::View viewOf(const PlotIntersectionCase& item)
{
    const auto range = item.range;
    return {{PlotAxis::forward(item.scales.x, range.xMin), PlotAxis::forward(item.scales.x, range.xMax),
             PlotAxis::forward(item.scales.y, range.yMin), PlotAxis::forward(item.scales.y, range.yMax)},
            {0, 0, 720, 480}, item.scales};
}

Curve sampleCurve(Evaluator& source, const QString& text, int id, const PlotTrace::View& view, char angle)
{
    HMath::ScopedWorkingPrecision working(PlotSampler::workingPrecision);
    const PlotSampler::Viewport viewport{view.range.xMin, view.range.xMax, view.range.yMin, view.range.yMax,
        view.graph.width(), view.graph.height(),
        PlotAxis::sampleResolution(PlotAxis::limits(view.scales.x), view.range.xMin, view.range.xMax),
        PlotAxis::sampleResolution(PlotAxis::limits(view.scales.y), view.range.yMin, view.range.yMax)};
    Curve row{id, PlotEquation::parse(text, source), {}, {}, {}, {}};
    const PlotEquation& equation = row.equation;
    if (equation.curve()) {
        PlotParametricCurve model;
        model.setUp(equation.parametric, source, angle);
        const auto domain = equation.parametric.domain(source, angle);
        ParametricPlotSampler sampler;
        sampler.start(viewport, domain.domain);
        const auto evaluate = [&](double t) {
            ++sampledValues;
            const auto v = model.evaluate(t, unlimited);
            return QPointF(PlotAxis::forward(view.scales.x, v->x), PlotAxis::forward(view.scales.y, v->y));
        };
        while (!sampler.atEnd())
            sampler.step(evaluate);
        row.samples = sampler.curve(&row.parameters);
    } else if (equation.kind == PlotEquation::Kind::Function) {
        PlotTrace::Expression model(equation, source, {}, angle);
        PlotSampler sampler;
        sampler.start(viewport, PlotSampler::gridStepFor(view.range.width(), PlotSampler::minGridIntervals,
                                                         viewport.xResolution), true);
        const auto evaluate = [&](double x) {
            ++sampledValues;
            const auto value = model.evaluateFunction(PlotTrace::number(PlotAxis::inverse(view.scales.x, x)), unlimited);
            return value ? PlotAxis::forward(view.scales.y, value->coordinates.y()) : undefined;
        };
        while (!sampler.atEnd())
            sampler.step(evaluate);
        row.samples = sampler.takeSamples();
        row.unresolved = sampler.takeUnresolvedIntervals();
    } else {
        PlotChain model;
        source.setVariable(QStringLiteral("x"), Quantity(0), Variable::BuiltIn);
        source.setVariable(QStringLiteral("y"), Quantity(0), Variable::BuiltIn);
        model.setUp(equation, source);
        QVector<PlotLogic::Relation> relations;
        for (const auto& comparison : equation.comparisons)
            relations.append(PlotEquation::logicRelation(comparison.relation));
        QVector<ImplicitPlotSampler::Scale> scales(relations.size());
        const auto evaluate = [&](double x, double y, bool sizes) {
            ++sampledValues;
            auto values = model.evaluate(PlotAxis::inverse(view.scales.x, x), PlotAxis::inverse(view.scales.y, y),
                                         unlimited, sizes);
            ImplicitPlotSampler::Comparisons result{{}, std::move(values->sizes)};
            for (qsizetype i = 0; i < values->values.size(); ++i)
                result.values.append(scales[i](values->values.at(i)));
            return result;
        };
        if (equation.inequality() && !equation.hasLogic()) {
            ImplicitPlotSampler sampler;
            sampler.startChain(viewport, ImplicitPlotSampler::fineCellPx, model.strict(), model.constant());
            while (!sampler.atEnd())
                sampler.stepComparisons(evaluate);
            row.samples = sampler.takeCurve();
            row.dashed = sampler.takeDashedCurve();
        } else {
            PlotLogicSampler sampler;
            sampler.start(viewport, ImplicitPlotSampler::fineCellPx,
                          equation.hasLogic() ? equation.logic : PlotLogic::allOf(relations),
                          model.constant(), model.sameCurves());
            while (!sampler.atEnd())
                sampler.step(evaluate);
            row.samples = sampler.takeCurve();
            row.dashed = sampler.takeDashedCurve();
            row.equalityRegion = !equation.inequality() && !equation.hasLogic()
                && (!sampler.areas().isEmpty() || !sampler.polygons().isEmpty());
        }
    }
    return row;
}

QVector<Curve> sampleCurves(Evaluator& source, const PlotIntersectionCase& item, const PlotTrace::View& view)
{
    QVector<Curve> curves;
    for (qsizetype i = 0; i < item.expressions.size(); ++i)
        curves.append(sampleCurve(source, item.expressions.at(i), int(i), view, item.angle));
    return curves;
}

// Searches with an angle unit and in the given slices.
struct Outcome {
    QVector<Point> points;
    Notices notices;
};

Outcome search(const PlotIntersectionCase& item, Limits limits = {}, int sliceUs = 3000)
{
    ScopedEvaluationContext scoped(*Settings::instance());
    EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
    context.angle = item.angle;
    scoped.apply(context);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto view = viewOf(item);
    Search search(view, sampleCurves(evaluator, item, view), evaluator, {}, item.angle, limits);
    const auto slice = [&] {
        QDeadlineTimer deadline(Qt::PreciseTimer);
        deadline.setPreciseRemainingTime(0, sliceUs * 1000LL, Qt::PreciseTimer);
        return sliceUs > 0 ? deadline : unlimited;
    };
    while (!search.advance(slice())) {}
    return {search.points(), search.notices()};
}

bool hasPoint(const Outcome& outcome, const QPointF& expected, double tolerance = 1e-8)
{
    return std::any_of(outcome.points.cbegin(), outcome.points.cend(),
        [&](const Point& point) { return QLineF(point.coordinates, expected).length() <= tolerance; });
}

bool sameOutcome(const Outcome& a, const Outcome& b)
{
    return a.points.size() == b.points.size() && a.notices.overlap == b.notices.overlap
        && a.notices.reasons == b.notices.reasons && a.notices.precision == b.notices.precision
        && std::all_of(a.points.cbegin(), a.points.cend(), [&](const Point& p) { return hasPoint(b, p.coordinates); });
}

QString show(const QVector<Point>& points)
{
    QStringList text;
    for (const Point& point : points.mid(0, 16)) {
        text.append(QStringLiteral("(%1; %2)").arg(point.coordinates.x(), 0, 'g', 17)
                                             .arg(point.coordinates.y(), 0, 'g', 17));
    }
    if (points.size() > text.size())
        text.append(QStringLiteral("… %1 points").arg(points.size()));
    return text.join(QStringLiteral(", "));
}

} // namespace

class TestPlotIntersections : public QObject {
    Q_OBJECT

private slots:
    void intersections_data();
    SC_TEST_GROUP(search) void intersections();
    void boundedSearch_data();
    SC_TEST_GROUP(search) void boundedSearch();
    void difficultSearch_data();
    SC_TEST_GROUP(search) void difficultSearch();
    SC_TEST_GROUP(search) void skipsUnresolvedGeometry();
    void nearbyCurves_data();
    void nearbyCurves();
    void nearbyCrossings_data();
    void nearbyCrossings();
    void overlapWork_data();
    void overlapWork();
    void sharedArcs_data();
    void sharedArcs();
    void interruptedSearch_data();
    void interruptedSearch();
    void rowOrder_data();
    SC_TEST_GROUP(search) void rowOrder();
    void separatePairs();
    void overlapEvidence();
};

void TestPlotIntersections::intersections_data()
{
    QTest::addColumn<PlotIntersectionCase>("item");
    for (const auto& item : plotIntersectionCases())
        QTest::newRow(item.id) << item;
}

void TestPlotIntersections::intersections()
{
    QFETCH(PlotIntersectionCase, item);
    ScopedEvaluationContext scoped(*Settings::instance());
    EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
    context.angle = item.angle;
    scoped.apply(context);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const auto view = viewOf(item);
    auto curves = sampleCurves(evaluator, item, view);
    Search search(view, std::move(curves), evaluator, {}, item.angle);
    int slices = 0;
    while (!search.advance(QDeadlineTimer(3, Qt::PreciseTimer))) {
        QVERIFY(++slices < 2000);
    }
    const auto& points = search.points();
    const auto notices = search.notices();
    const QString detail = QStringLiteral("%1. Overlap %2, limit %3, precision %4, slices %5")
        .arg(show(points)).arg(notices.overlap).arg(notices.limited).arg(notices.precision).arg(slices);
    if (!item.oscillatory)
        QVERIFY2(points.size() == item.expected.size(), qPrintable(detail));
    QCOMPARE(notices.overlap, item.overlap);
    for (const QPointF& expected : item.expected) {
        const auto matches = [&](const Point& point) {
            const QPointF error = point.coordinates - expected;
            return std::abs(error.x()) <= item.tolerance.x() && std::abs(error.y()) <= item.tolerance.y();
        };
        QVERIFY2(std::any_of(points.cbegin(), points.cend(), matches), qPrintable(detail));
    }
    if (item.oscillatory) {
        for (const Point& point : points) {
            QVERIFY(point.coordinates.x() > 0);
            QVERIFY(point.coordinates.x() <= item.range.xMax);
            const double n = 1 / (std::acos(-1.0) * point.coordinates.x());
            QVERIFY(std::abs(n - std::round(n)) < 1e-7);
        }
    }
    const QLatin1StringView id(item.id);
    if (QString(id).toInt() >= 115)
        QVERIFY2(!notices.limited && !notices.precision, qPrintable(detail));
    for (const char* uncomplicated : {"13", "14", "18", "24", "28a", "39", "40", "84", "85", "86", "87", "88", "89", "90", "95", "96", "97", "98", "99", "100"})
        if (id == QLatin1StringView(uncomplicated))
            QVERIFY2(!notices.limited && !notices.precision, qPrintable(detail));
    if (id.size() == 3 && id >= QLatin1StringView("101") && id <= QLatin1StringView("110")) {
        for (const auto& point : points) {
            const auto boundary = std::find_if(point.members.cbegin(), point.members.cend(),
                                               [](const auto& member) { return member.id == 0; });
            QVERIFY(boundary != point.members.cend());
            QVERIFY(boundary->included);
            const bool edge = std::abs(point.coordinates.x()) < item.tolerance.x();
            const bool excluded = id == QLatin1StringView("103") || (id == QLatin1StringView("104") && !edge)
                || (id == QLatin1StringView("106") && !edge) || (id == QLatin1StringView("107") && edge)
                || (id == QLatin1StringView("109") && !edge);
            QCOMPARE(*boundary->included, !excluded);
            QCOMPARE(boundary->undefinedBoundary, id == QLatin1StringView("107") && edge);
        }
    }
    if (id == QLatin1StringView("114"))
        QVERIFY2(notices.precision && !notices.limited, qPrintable(detail));
    if (id == QLatin1StringView("100"))
        QCOMPARE(points.first().members.size(), 3);
    if (QStringView(u"41") == QLatin1StringView(item.id))
        QCOMPARE(points.first().members.size(), 3);
    if (QStringView(u"30") == QLatin1StringView(item.id) || QStringView(u"31") == QLatin1StringView(item.id)) {
        for (const Point& point : points) {
            const auto boundary = std::find_if(point.members.cbegin(), point.members.cend(),
                                               [](const Member& member) { return member.id == 0; });
            QVERIFY(boundary != point.members.cend());
            QVERIFY(boundary->included.has_value());
            QCOMPARE(*boundary->included, QLatin1StringView(item.id) == QLatin1StringView("30"));
        }
    }
    if (QStringView(u"26") == QLatin1StringView(item.id)) {
        const auto& parameter = points.first().members.first().parameters.first();
        QCOMPARE(PlotSampler::valueOf(Quantity(*parameter.radius)), -2.);
        QVERIFY(std::abs(PlotSampler::valueOf(Quantity(parameter.value)) - std::acos(-1.0) / 6) < 1e-10);
    }
    if (QLatin1StringView(item.id).startsWith(QLatin1StringView("23"))) {
        const double halfTurn = PlotParametric::fullTurn(item.angle).upper / 2;
        const auto negative = std::find_if(points.cbegin(), points.cend(),
            [](const Point& point) { return point.coordinates == QPointF(-1, 0); });
        QVERIFY(negative != points.cend());
        const auto& parameter = negative->members.first().parameters.first();
        QVERIFY(std::abs(PlotSampler::valueOf(Quantity(parameter.value)) / halfTurn - 1) < 1e-14);
        QCOMPARE(PlotSampler::valueOf(Quantity(*parameter.radius)), 1.);
    }
    if (QStringView(u"29a") == QLatin1StringView(item.id)) {
        for (const Point& point : points)
            QVERIFY(point.members.first().parameters.size() >= 2);
    }
}

void TestPlotIntersections::boundedSearch_data()
{
    // A slice is 3 ms, or the given part of the time that sampling takes.
    QTest::addColumn<int>("part");
    QTest::newRow("3 ms") << 0;
    // A slice of a few evaluations often ends right after the last one of a
    // pair. Sampling does the same evaluations on every machine, so a part of
    // its time gives such slices on a fast machine and on a slow one.
    QTest::newRow("short") << 1000;
}

void TestPlotIntersections::boundedSearch()
{
    QFETCH(int, part);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const PlotIntersectionCase item{"", {"y = sin(100*x)", "y = 0", "y = 0.25*x"},
                                    {}, {-2, 2, -1.5, 1.5}};
    const auto view = viewOf(item);
    QElapsedTimer sampling;
    sampling.start();
    const auto curves = sampleCurves(evaluator, item, view);
    const std::chrono::nanoseconds slice = part > 0 ? std::chrono::nanoseconds(sampling.nsecsElapsed() / part)
                                                    : std::chrono::milliseconds(3);
    Limits limits;
    limits.evaluationsPerPair = 30;
    limits.points = 8;
    Search search(view, curves, evaluator, {}, 'r', limits);
    QVERIFY(!search.advance(QDeadlineTimer(0)));
    QVERIFY(search.points().isEmpty());
    while (!search.advance(QDeadlineTimer(slice, Qt::PreciseTimer))) {}
    QVERIFY(search.notices().limited);
    QVERIFY(search.points().size() <= limits.points);
    // An exhausted oscillating pair must leave work for other pairs.
    QVERIFY(std::any_of(search.points().cbegin(), search.points().cend(), [](const Point& point) {
        return point.coordinates == QPointF(0, 0) && std::any_of(point.members.cbegin(), point.members.cend(),
            [](const Member& member) { return member.id == 2; });
    }));
}

void TestPlotIntersections::skipsUnresolvedGeometry()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const PlotIntersectionCase item{"", {"y = x", "y = 0"}, {{0, 0}}};
    const auto view = viewOf(item);
    auto curves = sampleCurves(evaluator, item, view);
    curves.first().unresolved.append({-0.1, 0.1});
    Search search(view, std::move(curves), evaluator, {}, 'r');
    while (!search.advance(QDeadlineTimer(3, Qt::PreciseTimer))) {}
    QVERIFY(search.points().isEmpty());
    QVERIFY(search.notices().limited);
}

void TestPlotIntersections::difficultSearch_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("limitedBudget");
    QTest::newRow("infinite-explicit") << QStringLiteral("y = sin(1/x)") << false;
    QTest::newRow("infinite-explicit-reduced") << QStringLiteral("y = sin(1/x)") << true;
    QTest::newRow("dense-explicit") << QStringLiteral("y = sin(10000*x)") << false;
    QTest::newRow("dense-explicit-reduced") << QStringLiteral("y = sin(10000*x)") << true;
    QTest::newRow("infinite-polar") << QStringLiteral("r = sin(1/theta); 0 < theta <= 1") << false;
    QTest::newRow("infinite-polar-reduced") << QStringLiteral("r = sin(1/theta); 0 < theta <= 1") << true;
}

void TestPlotIntersections::difficultSearch()
{
    QFETCH(QString, expression);
    QFETCH(bool, limitedBudget);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const PlotIntersectionCase item{"", {expression, QStringLiteral("y = 0")}, {}, {-0.3, 0.3, -1.5, 1.5}};
    auto view = viewOf(item);
    auto curves = sampleCurves(evaluator, item, view);
    Limits limits;
    if (limitedBudget)
        limits.evaluationsPerPair = 3;
    Search search(view, std::move(curves), evaluator, {}, 'r', limits);
    while (!search.advance(QDeadlineTimer(3, Qt::PreciseTimer))) {}
    if (limitedBudget || !expression.startsWith(QStringLiteral("r =")))
        QVERIFY(search.notices().limited);
    const double pi = std::acos(-1.0);
    for (const auto& point : search.points()) {
        const double x = point.coordinates.x();
        if (expression.startsWith(QStringLiteral("r ="))) {
            QVERIFY(QLineF(point.coordinates, {}).length() < 1e-8);
        } else {
            const bool reciprocal = expression.contains(QStringLiteral("1/x"));
            QVERIFY(!reciprocal || x != 0);
            const double n = reciprocal ? 1 / (pi * x) : 10000 * x / pi;
            QVERIFY(std::abs(n - std::round(n)) < 1e-6);
        }
    }
}

namespace {

struct NearbyPair {
    const char* name;
    QString first;
    // With %1 for the separation.
    QString second;
};

const char* const separations[] = {"1e-6", "1e-9", "1e-12", "1e-24"};

} // namespace

void TestPlotIntersections::nearbyCurves_data()
{
    QTest::addColumn<QStringList>("expressions");
    const NearbyPair pairs[] = {
        {"explicit", "y = x", "y = x + %1"},
        {"explicit-curved", "y = sin(2*x)", "y = sin(2*x) - %1"},
        {"polar", "r = 1", "r = 1 + %1"},
        {"polar-signed", "r = 1", "r = -1 - %1"},
        {"parametric", "(cos(t); sin(t))", "((1 + %1)*cos(t); (1 + %1)*sin(t))"},
        {"parametric-reversed", "(cos(t); sin(t))", "((1 + %1)*cos(-t); (1 + %1)*sin(-t))"},
        {"polar-parametric", "r = 1", "((1 + %1)*cos(t); (1 + %1)*sin(t))"},
        {"implicit", "x^2 + y^2 = 1", "x^2 + y^2 = (1 + %1)^2"},
        {"implicit-scaled", "x^2 + y^2 = 1", "3*x^2 + 3*y^2 = 3*(1 + %1)^2"},
        {"polar-implicit", "r = 1", "x^2 + y^2 = (1 + %1)^2"},
        {"explicit-implicit", "y = x/2", "x - 2*y = %1"},
        {"explicit-parametric", "y = x^2", "(t; t^2 + %1); -1.5 <= t <= 1.5"},
    };
    for (const NearbyPair& pair : pairs) {
        for (const char* separation : separations) {
            QTest::addRow("%s %s", pair.name, separation)
                << QStringList{pair.first, QString(pair.second).replace(QStringLiteral("%1"), QLatin1StringView(separation))};
        }
    }
}

void TestPlotIntersections::nearbyCurves()
{
    QFETCH(QStringList, expressions);
    const Outcome found = search({"", expressions, {}, {-2, 2, -2, 2}});
    QVERIFY2(found.points.isEmpty(), qPrintable(show(found.points)));
    // They are distinct, however close they are on the chart.
    QVERIFY(!found.notices.overlap);
    QVERIFY(!found.notices.limited && !found.notices.precision);
}

void TestPlotIntersections::nearbyCrossings_data()
{
    QTest::addColumn<QStringList>("expressions");
    QTest::addColumn<QVector<QPointF>>("expected");
    const double h = std::sqrt(3.) / 2;
    const QVector<QPointF> poles{{0, -1}, {0, 1}};
    const struct {
        NearbyPair pair;
        QVector<QPointF> expected;
    } items[] = {
        {{"line", "y = 0", "y = %1*x"}, {{0, 0}}},
        {{"parabola", "y = x", "y = x + %1*(x^2 - 1)"}, {{-1, -1}, {1, 1}}},
        {{"close-roots", "y = x", "y = x + %1*(x - 0.5)*(x - 0.501)"}, {{0.5, 0.5}, {0.501, 0.501}}},
        {{"polar", "r = 1", "r = 1 + %1*cos(theta)"}, poles},
        {{"polar-more", "r = 1", "r = 1 + %1*cos(3*theta)"},
            {{0, 1}, {0, -1}, {h, 0.5}, {h, -0.5}, {-h, 0.5}, {-h, -0.5}}},
        {{"polar-signed", "r = 1", "r = -1 + %1*cos(theta)"}, poles},
        {{"polar-touching", "r = 1", "r = 1 + %1*cos(theta)^2"}, poles},
        {{"parametric", "(cos(t); sin(t))", "((1 + %1*cos(t))*cos(t); (1 + %1*cos(t))*sin(t))"}, poles},
        {{"implicit", "x^2 + y^2 = 1", "x^2 + y^2 = 1 + %1*x"}, poles},
        {{"polar-implicit", "r = 1", "x^2 + y^2 = 1 + %1*x"}, poles},
    };
    for (const auto& item : items) {
        for (const char* separation : separations) {
            QTest::addRow("%s %s", item.pair.name, separation)
                << QStringList{item.pair.first, QString(item.pair.second).replace(QStringLiteral("%1"), QLatin1StringView(separation))}
                << item.expected;
        }
    }
}

void TestPlotIntersections::nearbyCrossings()
{
    QFETCH(QStringList, expressions);
    QFETCH(QVector<QPointF>, expected);
    const Outcome found = search({"", expressions, {}, {-2, 2, -2, 2}});
    QVERIFY2(found.points.size() == expected.size(), qPrintable(show(found.points)));
    // The exact place of a contact this slight takes more digits.
    for (const QPointF& point : std::as_const(expected))
        QVERIFY2(hasPoint(found, point, 1e-7), qPrintable(show(found.points)));
    QVERIFY(!found.notices.overlap);
    QVERIFY(!found.notices.limited && !found.notices.precision);
}

void TestPlotIntersections::overlapWork_data()
{
    QTest::addColumn<QStringList>("expressions");
    QTest::addColumn<bool>("overlap");
    const auto same = [](const char* name, const QStringList& expressions) {
        QTest::newRow(name) << expressions << true;
    };
    same("explicit", {"y = x", "y = 2*x/2"});
    same("implicit", {"x^2 + y^2 = 1", "x^2 + y^2 = 1"});
    same("implicit-scaled", {"x^2 + y^2 = 1", "2*x^2 + 2*y^2 = 2"});
    same("polar-implicit", {"r = 1", "x^2 + y^2 = 1"});
    same("polar-parametric", {"r = 1", "(cos(t); sin(t))"});
    same("polar-signed", {"r = 1", "r = -1"});
    same("parametric-reversed", {"(cos(t); sin(t))", "(cos(-t); sin(-t))"});
    same("parametric-shifted", {"(cos(t); sin(t))", "(cos(t + 2); sin(t + 2))"});
    same("parametric-twice", {"(cos(2*t); sin(2*t))", "(cos(t); sin(t))"});
    same("crossing-itself", {"r = cos(2*theta)", "r = cos(2*theta)"});
    QTest::newRow("near-polar") << QStringList{"r = 1", "r = 1 + 1e-12"} << false;
    QTest::newRow("near-implicit") << QStringList{"x^2 + y^2 = 1", "x^2 + y^2 = 1 + 1e-12"} << false;
}

void TestPlotIntersections::overlapWork()
{
    QFETCH(QStringList, expressions);
    QFETCH(bool, overlap);
    // Windows next to each other used to repeat their work until none of
    // the regular allowance was left. Less than half of it is enough.
    Limits limits;
    limits.evaluationsPerPair = 5500;
    const Outcome found = search({"", expressions, {}, {-2, 2, -2, 2}}, limits);
    QVERIFY2(found.points.isEmpty(), qPrintable(show(found.points)));
    QCOMPARE(found.notices.overlap, overlap);
    QVERIFY(!found.notices.limited && !found.notices.precision);
}

void TestPlotIntersections::sharedArcs_data()
{
    QTest::addColumn<PlotIntersectionCase>("item");
    const PlotRange wide{-1, 4, -2, 2};
    const PlotIntersectionCase items[] = {
        {"one-line-reversed", {"(2 - t; 0); 0 <= t <= 2", "(t; 0); 1 <= t <= 3"}, {}, wide, {1e-8, 1e-8}, true},
        {"faster", {"(t; 0); 0 <= t <= 2", "(t^2; 0); 1 <= t <= sqrt(3)"}, {}, wide, {1e-8, 1e-8}, true},
        {"inside", {"(t; 0); 0 <= t <= 3", "(t; 0); 1 < t < 1.01"}, {}, wide, {1e-8, 1e-8}, true},
        {"open-ends-apart", {"(t; 0); 0 <= t < 1", "(t; 0); 1 < t <= 2"}, {}, wide},
        {"ends-meet", {"(t; 0); 0 <= t <= 1", "(t; 0); 1 <= t <= 2"}, {{1, 0}}, wide},
        {"crossing-too", {"(t; 0); -2 <= t <= 2", "(t^3; max(0; t)*(t^3 - 0.5)); -1.2 <= t <= 1.2"}, {{0.5, 0}},
            {-2, 2, -2, 2}, {1e-8, 1e-8}, true},
        {"third-curve", {"r = 1; 0 <= theta <= pi", "(cos(t); sin(t)); 0 <= t <= 2", "y = x"},
            {{std::sqrt(0.5), std::sqrt(0.5)}}, {-2, 2, -2, 2}, {1e-8, 1e-8}, true},
        {"degrees", {"r = 1", "(cos(t); sin(t))"}, {}, {-2, 2, -2, 2}, {1e-8, 1e-8}, true, false, {}, 'd'},
        {"logarithmic", {"(t; t^2); 1 <= t <= 50", "(t^2; t^4); 2 <= t <= 9"}, {}, {0.5, 100, 0.5, 10000},
            {1e-8, 1e-8}, true, false, {PlotScale::Log10, PlotScale::Log10}},
        {"logarithmic-apart", {"(t; t^2); 1 <= t <= 50", "(t^2; t^4 + 1e-12); 2 <= t <= 9"}, {}, {0.5, 100, 0.5, 10000},
            {1e-8, 1e-8}, false, false, {PlotScale::Log10, PlotScale::Log10}},
        {"zoomed-in", {"r = 1", "r = 1 + 1e-12"}, {}, {1 - 1e-9, 1 + 1e-9, -1e-9, 1e-9}},
        {"zoomed-out", {"r = 1", "r = 1 + 1e-12"}, {}, {-100, 100, -100, 100}},
        {"zoomed-in-same", {"r = 1", "(cos(t); sin(t))"}, {}, {1 - 1e-9, 1 + 1e-9, -1e-9, 1e-9}, {1e-8, 1e-8}, true},
        {"unequal-axes", {"x^2 + y^2 = 1", "x^2 + y^2 = 1 + 1e-12*x"}, {{0, -1}, {0, 1}}, {-20, 20, -1.2, 1.2}},
    };
    for (const auto& item : items)
        QTest::newRow(item.id) << item;
}

void TestPlotIntersections::sharedArcs()
{
    QFETCH(PlotIntersectionCase, item);
    const Outcome found = search(item);
    QVERIFY2(found.points.size() == item.expected.size(), qPrintable(show(found.points)));
    for (const QPointF& point : std::as_const(item.expected))
        QVERIFY2(hasPoint(found, point), qPrintable(show(found.points)));
    QCOMPARE(found.notices.overlap, item.overlap);
    QVERIFY(!found.notices.limited && !found.notices.precision);
}

void TestPlotIntersections::interruptedSearch_data()
{
    QTest::addColumn<QString>("id");
    for (const char* id : {"13", "28a", "50", "85", "98", "116", "122", "123", "124", "131", "133"})
        QTest::newRow(id) << QString::fromLatin1(id);
}

void TestPlotIntersections::interruptedSearch()
{
    QFETCH(QString, id);
    const auto cases = plotIntersectionCases();
    const auto item = std::find_if(cases.cbegin(), cases.cend(),
                                   [&](const auto& value) { return id == QLatin1StringView(value.id); });
    QVERIFY(item != cases.cend());
    // A slice must leave the time for one evaluation, or the search stops
    // because it makes no progress. Sampling does the same evaluations on
    // every machine, so its pace tells how much longer a slow one needs than
    // a fast one, which takes less than 15 µs for a value.
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    sampledValues = 0;
    QElapsedTimer sampling;
    sampling.start();
    sampleCurves(evaluator, *item, viewOf(*item));
    const double valueUs = sampling.nsecsElapsed() / 1e3 / qMax<qint64>(sampledValues, 1);
    const double slower = qMax(1.0, valueUs / 15);
    // A slice can end anywhere without any effect on the result.
    const Outcome whole = search(*item, {}, 0);
    for (int sliceUs : {3000, 700}) {
        const Outcome pieces = search(*item, {}, int(sliceUs * slower));
        QVERIFY2(sameOutcome(whole, pieces), qPrintable(show(whole.points) + u'\n' + show(pieces.points)));
    }
}

void TestPlotIntersections::rowOrder_data()
{
    QTest::addColumn<QStringList>("expressions");
    QTest::newRow("five-mixed") << QStringList{"y = x", "y = -x", "x^2 + y^2 = 4", "(t; t^2); -2 <= t <= 2", "r = 1"};
    QTest::newRow("overlap") << QStringList{"r = 1", "(cos(t); sin(t))", "y = x"};
    QTest::newRow("near") << QStringList{"r = 1", "r = 1 + 1e-12*cos(theta)"};
    QTest::newRow("spiral") << QStringList{"r = 0.2043*theta; 0 <= theta <= 10", "r = 1.613*cos(4*theta)"};
    QTest::newRow("implicit") << QStringList{"x^2 + y^2 = 1", "(x - 1.999)^2 + y^2 = 1", "x*y = 0.1"};
}

void TestPlotIntersections::rowOrder()
{
    QFETCH(QStringList, expressions);
    const PlotIntersectionCase item{"", expressions, {}, {-2.5, 2.5, -2.5, 2.5}};
    PlotIntersectionCase reversed = item;
    std::reverse(reversed.expressions.begin(), reversed.expressions.end());
    const Outcome forward = search(item);
    const Outcome backward = search(reversed);
    QVERIFY(!forward.points.isEmpty());
    QVERIFY2(sameOutcome(forward, backward), qPrintable(show(forward.points) + u'\n' + show(backward.points)));
}

void TestPlotIntersections::separatePairs()
{
    // Pairs that use up their own allowance leave the others theirs.
    Limits limits;
    limits.evaluationsPerPair = 400;
    const Outcome found = search({"", {"y = sin(1/x)", "y = sin(1/x) + 1e-12", "y = 0.9*sin(1/x)", "y = x", "y = 0.5 - x"},
                                  {}, {-1, 1, -1, 1}}, limits);
    QVERIFY(found.notices.limited);
    QVERIFY(hasPoint(found, {0.25, 0.25}));
}

void TestPlotIntersections::overlapEvidence()
{
    const auto arc = [](const char* a, const char* b, const char* c, const char* d) {
        return SharedArc{{HNumber(a), HNumber(b)}, {HNumber(c), HNumber(d)}};
    };
    const auto point = [](std::initializer_list<std::pair<int, const char*>> parameters) {
        Point result{};
        for (const auto& [id, value] : parameters)
            result.members.append({id, {}, {{HNumber(value), {}, 0}}});
        return result;
    };
    Overlaps overlaps(3, 7);
    QVERIFY(!overlaps.covers(0, 0));
    QVERIFY(!overlaps.expected(HNumber(1)));
    QVERIFY(!overlaps.contains(point({{3, "1"}, {7, "1"}})));

    // The second curve goes the other way.
    overlaps.add(arc("1", "2", "9", "8"));
    overlaps.add(arc("4", "5", "6", "5"));
    QVERIFY(overlaps.covers(1, 2));
    QVERIFY(overlaps.covers(4.25, 4.5));
    // Two arcs say nothing about what lies between them.
    QVERIFY(!overlaps.covers(1, 5));
    QVERIFY(!overlaps.covers(2, 4));
    QVERIFY(!overlaps.contains(point({{3, "3"}, {7, "7"}})));
    QVERIFY(overlaps.contains(point({{3, "1.5"}, {7, "20"}})));
    QVERIFY(overlaps.contains(point({{3, "20"}, {7, "8.5"}})));
    // Their ends belong to them, but nothing beyond does.
    QVERIFY(overlaps.contains(point({{3, "2"}, {7, "8"}})));
    QVERIFY(!overlaps.contains(point({{3, "2.00000000001"}, {7, "7.99999999999"}})));
    // Another curve that meets them there still has a point of its own.
    QVERIFY(!overlaps.contains(point({{3, "1.5"}, {5, "1"}, {7, "8.5"}})));
    QVERIFY(!overlaps.contains(point({{3, "1.5"}, {5, "1"}})));
    QCOMPARE(*overlaps.expected(HNumber("2.5")), HNumber("7.5"));
    QCOMPARE(*overlaps.expected(HNumber("3.5")), HNumber("6.5"));

    overlaps.add(arc("2", "4", "8", "6"));
    QVERIFY(overlaps.covers(1, 5));
    QVERIFY(!overlaps.covers(0.5, 5));
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    TestPlotIntersections test;
    return TestGroups::run(test, app.arguments());
}
#include "testplotintersections.moc"
