// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "plotintersectioncases.h"

#include "core/evaluator.h"
#include "core/sessionhistory.h"
#include "core/settings.h"
#include "gui/parametricplotsampler.h"
#include "gui/plotchain.h"
#include "gui/plotintersections.h"
#include "gui/plotlogicsampler.h"
#include "math/quantity.h"

#include <QTest>

#include <algorithm>
#include <cmath>

Q_DECLARE_METATYPE(PlotIntersectionCase)

namespace {

using namespace PlotIntersections;

const QDeadlineTimer unlimited(QDeadlineTimer::Forever);
const double undefined = std::numeric_limits<double>::quiet_NaN();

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
    void intersections();
    void boundedSearch();
    void difficultSearch_data();
    void difficultSearch();
    void skipsUnresolvedGeometry();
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
    for (const char* uncomplicated : {"13", "14", "18", "24", "39", "40", "84", "85", "86", "87", "88", "89", "90", "95", "96", "97", "99", "100"})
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

void TestPlotIntersections::boundedSearch()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const PlotIntersectionCase item{"", {"y = sin(100*x)", "y = 0", "y = 0.25*x"},
                                    {}, {-2, 2, -1.5, 1.5}};
    const auto view = viewOf(item);
    const auto curves = sampleCurves(evaluator, item, view);
    Limits limits;
    limits.evaluationsPerPair = 30;
    limits.points = 8;
    Search search(view, curves, evaluator, {}, 'r', limits);
    QVERIFY(!search.advance(QDeadlineTimer(0)));
    QVERIFY(search.points().isEmpty());
    while (!search.advance(QDeadlineTimer(3, Qt::PreciseTimer))) {}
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

QTEST_GUILESS_MAIN(TestPlotIntersections)
#include "testplotintersections.moc"
