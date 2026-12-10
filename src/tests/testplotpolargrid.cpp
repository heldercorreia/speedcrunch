// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/settings.h"
#include "gui/plotpolargrid.h"
#include "gui/plotpolargridsettings.h"
#include "gui/plotpolarlabels.h"
#include "gui/plotticks.h"
#include "math/hmath.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
const double pi = std::acos(-1.0);

using Spacing = PlotPolarGridSettings::Spacing;
using Circle = PlotPolarGrid::Circle;
using Ray = PlotPolarGrid::Ray;
using PlotPolarLabels::Label;

const QRectF squareGraph(40, 10, 400, 400);

PlotPolarGridSettings customRadial(double step)
{
    PlotPolarGridSettings settings;
    settings.radialSpacing = Spacing::Custom;
    settings.radialStep = step;
    return settings;
}

PlotPolarGridSettings customAngular(const PlotTurn& step)
{
    PlotPolarGridSettings settings;
    settings.angularSpacing = Spacing::Custom;
    settings.angularStep = step;
    return settings;
}

// Where a point of the plot lies on the graph.
QPointF pixel(const PlotRange& view, const QRectF& graph, double x, double y)
{
    return {graph.left() + (x - view.xMin) / view.width() * graph.width(),
            graph.bottom() - (y - view.yMin) / view.height() * graph.height()};
}

QPointF pointAt(const PlotRange& view, const QRectF& graph, const QPointF& pixel)
{
    return {view.xMin + (pixel.x() - graph.left()) / graph.width() * view.width(),
            view.yMin + (graph.bottom() - pixel.y()) / graph.height() * view.height()};
}

double distanceToLine(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF delta = b - a;
    const double squared = QPointF::dotProduct(delta, delta);
    const double t = squared > 0 ? qBound(0.0, QPointF::dotProduct(point - a, delta) / squared, 1.0) : 0.0;
    return QLineF(point, a + t * delta).length();
}

double distanceToCircle(const Circle& circle, const QPointF& point)
{
    double nearest = infinity;
    for (const QPolygonF& arc : circle.arcs) {
        for (qsizetype k = 1; k < arc.size(); ++k)
            nearest = qMin(nearest, distanceToLine(point, arc.at(k - 1), arc.at(k)));
    }
    if (!circle.whole.isEmpty()) {
        const QPointF d = point - circle.whole.center();
        const double a = circle.whole.width() / 2;
        const double b = circle.whole.height() / 2;
        // To first order, which is enough this close to it.
        const double value = std::hypot(d.x() / a, d.y() / b);
        const double slope = std::hypot(d.x() / (a * a), d.y() / (b * b)) / value;
        nearest = qMin(nearest, std::abs(value - 1) / slope);
    }
    return nearest;
}

// The views every check of the geometry goes through.
struct View {
    const char* name;
    PlotRange view;
    QRectF graph;
};

const QVector<View>& views()
{
    static const QVector<View> result{
        {"centered", {-10, 10, -10, 10}, squareGraph},
        {"landscape", {-20, 20, -10, 10}, {50, 8, 800, 400}},
        {"portrait", {-5, 5, -10, 10}, {50, 8, 300, 600}},
        {"tiny graph", {-10, 10, -10, 10}, {30, 5, 24, 18}},
        {"stretched on x", {-10, 10, -2, 2}, squareGraph},
        {"stretched on y", {-1, 1, -50, 50}, {12, 8, 640, 300}},
        {"thousandfold stretch", {-1000, 1000, -1, 1}, squareGraph},
        {"origin near the left", {-1, 19, -10, 10}, squareGraph},
        {"origin near the right", {-19, 1, -10, 10}, squareGraph},
        {"origin near the bottom", {-10, 10, -0.5, 19.5}, squareGraph},
        {"origin near the top", {-10, 10, -19.5, 0.5}, squareGraph},
        {"origin on the left side", {0, 20, -10, 10}, squareGraph},
        {"origin on the right side", {-20, 0, -7, 13}, squareGraph},
        {"origin on the bottom", {-4, 16, 0, 20}, squareGraph},
        {"origin in a corner", {0, 20, 0, 20}, squareGraph},
        {"origin in the far corner", {-20, 0, -20, 0}, squareGraph},
        {"origin left of it", {5, 25, -10, 10}, squareGraph},
        {"origin right of it", {-25, -5, -10, 10}, squareGraph},
        {"origin below it", {-10, 10, 5, 25}, squareGraph},
        {"origin above it", {-10, 10, -25, -5}, squareGraph},
        {"first quadrant", {3, 15, 2, 14}, squareGraph},
        {"second quadrant", {-15, -3, 2, 14}, squareGraph},
        {"third quadrant", {-15, -3, -14, -2}, squareGraph},
        {"fourth quadrant", {3, 15, -14, -2}, squareGraph},
        {"far away", {1000, 1010, -700, -690}, squareGraph},
        {"very far away", {1e7, 1e7 + 10, 3e6, 3e6 + 10}, squareGraph},
        {"far away on an axis", {1e6, 1e6 + 20, -10, 10}, squareGraph},
        {"far away and stretched", {1000, 1001, 4000, 4080}, {40, 10, 600, 300}},
        {"close up at the origin", {-1e-12, 1e-12, -1e-12, 1e-12}, squareGraph},
        {"close up elsewhere", {2.5, 2.5000001, 1.2, 1.2000001}, squareGraph},
        {"from far", {-1e12, 1e12, -1e12, 1e12}, squareGraph},
    };
    return result;
}

void addViewRows()
{
    QTest::addColumn<int>("index");
    for (int k = 0; k < views().size(); ++k)
        QTest::newRow(views().at(k).name) << k;
}

QList<PlotPolarGridSettings> someSettings(const PlotRange& view)
{
    const double size = qMax(view.width(), view.height());
    return {PlotPolarGridSettings(),
            customRadial(size / 7),
            customRadial(size * 1e-9),
            customAngular(PlotTurn::fraction(1, 16)),
            customAngular(PlotTurn::fraction(5, 18)),
            customAngular(PlotTurn::approximate(0.0123456789)),
            customAngular(PlotTurn::fraction(1, 3'600'000'000'000))};
}

bool isNiceStep(double step)
{
    const double power = std::pow(10.0, std::floor(std::log10(step) + 1e-9));
    const double first = step / power;
    return qAbs(first - 1) < 1e-9 || qAbs(first - 2) < 1e-9 || qAbs(first - 5) < 1e-9;
}

// Whether a number is a whole multiple of a step, up to rounding.
bool isMultiple(double value, double step)
{
    const double count = value / step;
    return count >= 0.5 && qAbs(count - std::round(count)) <= 1e-12 * count;
}

QFontMetricsF metrics()
{
    return QFontMetricsF(QApplication::font());
}

QList<Label> labelsOf(const PlotPolarGridSettings& settings, const PlotRange& view, const QRectF& graph, char unit = 'r')
{
    return PlotPolarLabels::place(PlotPolarGrid(settings, view, graph), settings, unit, metrics());
}

QStringList texts(const QList<Label>& labels, bool angular)
{
    QStringList result;
    for (const Label& label : labels) {
        if (label.angular == angular)
            result.append(label.text);
    }
    return result;
}

}

class TestPlotPolarGrid : public QObject {
    Q_OBJECT

private slots:
    void init();
    void angles_become_exact_parts_of_a_turn_data();
    void angles_become_exact_parts_of_a_turn();
    void angles_survive_every_change_of_unit();
    void angles_point_in_the_usual_directions();
    void settings_keep_only_what_differs();
    void settings_replace_invalid_values_data();
    void settings_replace_invalid_values();
    void circles_follow_their_radius_data() { addViewRows(); }
    void circles_follow_their_radius();
    void circles_leave_no_part_out_data() { addViewRows(); }
    void circles_leave_no_part_out();
    void circles_stay_exact_far_from_the_origin();
    void rays_start_at_the_origin_data() { addViewRows(); }
    void rays_start_at_the_origin();
    void rays_show_exactly_where_they_cross_the_view_data() { addViewRows(); }
    void rays_show_exactly_where_they_cross_the_view();
    void rays_stay_exact_far_from_the_origin();
    void rays_take_steps_within_one_turn_data();
    void rays_take_steps_within_one_turn();
    void automatic_circles_have_readable_steps_data() { addViewRows(); }
    void automatic_circles_have_readable_steps();
    void automatic_circles_follow_the_zoom();
    void automatic_rays_prefer_thirty_degrees();
    void automatic_rays_follow_the_view();
    void automatic_rays_stay_the_same_during_small_changes();
    void dense_steps_show_a_part_of_their_lines();
    void dense_steps_show_again_closer_up();
    void custom_steps_stay_the_same_during_navigation();
    void extreme_views_keep_the_grid_limited();
    void invalid_views_show_no_grid();
    void numbers_have_no_needless_digits();
    void angles_get_labels_of_their_unit_data();
    void angles_get_labels_of_their_unit();
    void small_steps_leave_only_simple_fractions();
    void angles_become_text_to_edit();
    void labels_stay_inside_and_apart_data() { addViewRows(); }
    void labels_stay_inside_and_apart();
    void labels_lie_at_their_lines_data() { addViewRows(); }
    void labels_lie_at_their_lines();
    void labels_keep_clear_of_other_text();
    void labels_prefer_the_positive_x_axis();
    void labels_do_not_need_the_lines();
    void labels_follow_the_radix_character();
};

void TestPlotPolarGrid::init()
{
    Settings::instance()->setRadixCharacter('.');
}

void TestPlotPolarGrid::angles_become_exact_parts_of_a_turn_data()
{
    QTest::addColumn<HNumber>("angle");
    QTest::addColumn<char>("unit");
    QTest::addColumn<qint64>("numerator");
    QTest::addColumn<qint64>("denominator");
    const HNumber piNumber = HMath::pi();
    const auto row = [](const char* name, const HNumber& angle, char unit, qint64 numerator, qint64 denominator) {
        QTest::newRow(name) << angle << unit << numerator << denominator;
    };
    row("pi/6", piNumber / HNumber(6), 'r', 1, 12);
    row("pi/8", piNumber / HNumber(8), 'r', 1, 16);
    row("2 pi/3", HNumber(2) * piNumber / HNumber(3), 'r', 1, 3);
    row("2 pi", HNumber(2) * piNumber, 'r', 1, 1);
    row("30 degrees", HNumber(30), 'd', 1, 12);
    row("22.5 degrees", HNumber("22.5"), 'd', 1, 16);
    row("100 degrees", HNumber(100), 'd', 5, 18);
    row("a third of a degree", HNumber(1) / HNumber(3), 'd', 1, 1080);
    row("1e-10 degrees", HNumber("1e-10"), 'd', 1, 3'600'000'000'000);
    row("100/3 gradians", HNumber(100) / HNumber(3), 'g', 1, 12);
    row("25 gradians", HNumber(25), 'g', 1, 16);
    row("1/16 turns", HNumber(1) / HNumber(16), 't', 1, 16);
    row("0.1 turns", HNumber("0.1"), 't', 1, 10);
    row("1/12 revolutions", HNumber(1) / HNumber(12), 'v', 1, 12);
    row("three quarters of a turn", HNumber("0.75"), 't', 3, 4);
    // Near a part of π, but not exactly: a denominator of 0 stands for none.
    row("16 digits of pi/6", HNumber("0.5235987755982988"), 'r', 0, 0);
    row("4 digits of pi/6", HNumber("0.5236"), 'r', 0, 0);
    row("1 radian", HNumber(1), 'r', 0, 0);
    row("sqrt 2 degrees", HMath::sqrt(HNumber(2)), 'd', 0, 0);
    row("too small for a fraction", HNumber("1e-30"), 'd', 0, 0);
}

void TestPlotPolarGrid::angles_become_exact_parts_of_a_turn()
{
    QFETCH(HNumber, angle);
    QFETCH(char, unit);
    QFETCH(qint64, numerator);
    QFETCH(qint64, denominator);
    const PlotTurn turn = PlotTurn::fromAngle(angle, unit);
    QCOMPARE(turn.numerator, numerator);
    QCOMPARE(turn.denominator, denominator);
    QCOMPARE(turn.exact(), denominator > 0);
    const double back = turn.inUnit(unit);
    const double expected = HMath::format(angle, HNumber::Format::Scientific() + HNumber::Format::Precision(16)).toDouble();
    QVERIFY(qAbs(back - expected) <= 1e-15 * expected);
    if (denominator > 0)
        QCOMPARE(turn.value, double(numerator) / double(denominator));
}

void TestPlotPolarGrid::angles_survive_every_change_of_unit()
{
    // One eighth of π in radians is the same angle in each unit. Nothing
    // but the text changes, however often the unit does.
    const PlotTurn step = PlotTurn::fromAngle(HMath::pi() / HNumber(8), 'r');
    const QHash<char, QString> expected{{'r', QStringLiteral("π/8")}, {'d', QStringLiteral("22.5")},
                                        {'g', QStringLiteral("25")}, {'t', QStringLiteral("1/16")},
                                        {'v', QStringLiteral("1/16")}};
    PlotPolarGridSettings settings = customAngular(step);
    const PlotPolarGrid before(settings, {-10, 10, -10, 10}, squareGraph);
    for (int round = 0; round < 1000; ++round) {
        for (const char unit : {'r', 'd', 'g', 't', 'v'})
            QCOMPARE(PlotPolarLabels::angleText(settings.angularStep, unit), expected.value(unit));
        settings = PlotPolarGridSettings::fromJson(settings.toJson());
    }
    QVERIFY(settings.angularStep == step);
    const PlotPolarGrid after(settings, {-10, 10, -10, 10}, squareGraph);
    QCOMPARE(after.rays().size(), before.rays().size());
    for (qsizetype k = 0; k < before.rays().size(); ++k)
        QCOMPARE(after.rays().at(k).line, before.rays().at(k).line);
    // An angle that is no fraction keeps its value too.
    settings = customAngular(PlotTurn::fromAngle(HNumber("0.3"), 'r'));
    const double value = settings.angularStep.value;
    for (int round = 0; round < 1000; ++round)
        settings = PlotPolarGridSettings::fromJson(settings.toJson());
    QCOMPARE(settings.angularStep.value, value);
    QCOMPARE(PlotPolarLabels::angleText(settings.angularStep, 'r'), QStringLiteral("0.3"));
}

void TestPlotPolarGrid::angles_point_in_the_usual_directions()
{
    // Zero is along the positive X axis, and angles grow counterclockwise.
    const auto expect = [](const PlotTurn& turn, double cosine, double sine) {
        const auto [c, s] = turn.cosSin();
        QVERIFY(qAbs(c - cosine) < 1e-15 && qAbs(s - sine) < 1e-15);
    };
    expect(PlotTurn::fraction(0, 1), 1, 0);
    expect(PlotTurn::fraction(1, 12), std::sqrt(3) / 2, 0.5);
    expect(PlotTurn::fraction(1, 8), std::sqrt(0.5), std::sqrt(0.5));
    expect(PlotTurn::fraction(-1, 12), std::sqrt(3) / 2, -0.5);
    expect(PlotTurn::approximate(1.0 / 3), -0.5, std::sqrt(3) / 2);
    // Quarter turns are exact, and no zero has a sign.
    const QList<std::pair<double, double>> quarters{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (int k = 0; k < 4; ++k) {
        for (const PlotTurn& turn : {PlotTurn::fraction(k, 4), PlotTurn::approximate(k / 4.0),
                                     PlotTurn::fraction(1, 360).multipliedBy(90 * k)}) {
            const auto [c, s] = turn.cosSin();
            QCOMPARE(c, quarters.at(k).first);
            QCOMPARE(s, quarters.at(k).second);
            QVERIFY(!(c == 0 && std::signbit(c)) && !(s == 0 && std::signbit(s)));
        }
    }
    // Tiny parts of a turn stay exact near each quarter.
    const PlotTurn tiny = PlotTurn::fraction(PlotTurn::maxDenominator / 4 + 1, PlotTurn::maxDenominator);
    const double rest = 2 * pi / double(PlotTurn::maxDenominator);
    const auto [c, s] = tiny.cosSin();
    QVERIFY(qAbs(c + rest) < 1e-15 * rest);
    QCOMPARE(s, 1.0);
    // Fractions are in lowest terms, and products too.
    QCOMPARE(PlotTurn::fraction(6, 72).denominator, 12);
    QVERIFY(PlotTurn::fraction(1, 12).multipliedBy(4) == PlotTurn::fraction(1, 3));
    QVERIFY(PlotTurn::fraction(1, 12) != PlotTurn::approximate(1.0 / 12));
    QVERIFY(!PlotTurn::fraction(1, 0).exact());
}

void TestPlotPolarGrid::settings_keep_only_what_differs()
{
    const PlotPolarGridSettings defaults;
    QVERIFY(defaults.radialSpacing == Spacing::Automatic && defaults.angularSpacing == Spacing::Automatic);
    QVERIFY(defaults.circles && defaults.rays && defaults.radialLabels && defaults.angularLabels);
    QVERIFY(defaults.angularStep == PlotTurn::fraction(1, 12));
    QVERIFY(defaults.toJson().isEmpty());
    QVERIFY(PlotPolarGridSettings::fromJson({}) == defaults);

    const auto roundTrip = [](const PlotPolarGridSettings& settings) {
        const QByteArray json = QJsonDocument(settings.toJson()).toJson();
        return PlotPolarGridSettings::fromJson(QJsonDocument::fromJson(json).object());
    };
    PlotPolarGridSettings settings;
    settings.radialSpacing = Spacing::Custom;
    settings.radialStep = 1.0 / 3;
    settings.radialStepText = QStringLiteral("1/3");
    settings.angularSpacing = Spacing::Custom;
    settings.angularStep = PlotTurn::fraction(5, 18);
    settings.circles = false;
    settings.angularLabels = false;
    QVERIFY(roundTrip(settings) == settings);
    // Steps stay while automatic spacing is in use.
    settings.radialSpacing = Spacing::Automatic;
    settings.angularSpacing = Spacing::Automatic;
    QVERIFY(roundTrip(settings) == settings);
    for (const double step : {1e-300, 1e300, std::numeric_limits<double>::denorm_min(),
                              std::numeric_limits<double>::max(), 0.1, 1e-12}) {
        settings.radialStep = step;
        settings.angularStep = PlotTurn::approximate(qMin(1.0, step));
        QVERIFY(roundTrip(settings) == settings);
    }
    settings = {};
    settings.rays = false;
    settings.radialLabels = false;
    QCOMPARE(settings.toJson().keys(), QStringList({QStringLiteral("radialLabels"), QStringLiteral("rays")}));
    QVERIFY(roundTrip(settings) == settings);
}

void TestPlotPolarGrid::settings_replace_invalid_values_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::newRow("unknown keys") << QByteArray(R"({"color": "red", "origin": [1, 2]})");
    QTest::newRow("unknown spacing") << QByteArray(R"({"radialSpacing": "Personnalisé", "angularSpacing": 1})");
    QTest::newRow("radial step of zero") << QByteArray(R"({"radialSpacing": "custom", "radialStep": 0})");
    QTest::newRow("radial step below zero") << QByteArray(R"({"radialSpacing": "custom", "radialStep": -2})");
    QTest::newRow("radial step as text") << QByteArray(R"({"radialSpacing": "custom", "radialStep": "2"})");
    QTest::newRow("radial step too large") << QByteArray(R"({"radialSpacing": "custom", "radialStep": 1e999})");
    QTest::newRow("angular step of zero") << QByteArray(R"({"angularSpacing": "custom", "angularStep": 0})");
    QTest::newRow("angular step below zero") << QByteArray(R"({"angularSpacing": "custom", "angularStep": -0.1})");
    QTest::newRow("angular step past a turn") << QByteArray(R"({"angularSpacing": "custom", "angularStep": 1.5})");
    QTest::newRow("angular step as a list") << QByteArray(R"({"angularSpacing": "custom", "angularStep": [0.1]})");
    QTest::newRow("fraction past a turn")
        << QByteArray(R"({"angularSpacing": "custom", "angularStepNumerator": 3, "angularStepDenominator": 2,
                          "angularStep": 1.5})");
    QTest::newRow("flags as text") << QByteArray(R"({"circles": "no", "rays": 0, "radialLabels": null})");
}

void TestPlotPolarGrid::settings_replace_invalid_values()
{
    QFETCH(QByteArray, json);
    const PlotPolarGridSettings settings = PlotPolarGridSettings::fromJson(QJsonDocument::fromJson(json).object());
    QVERIFY(settings == PlotPolarGridSettings());
}

void TestPlotPolarGrid::circles_follow_their_radius()
{
    QFETCH(int, index);
    const auto& [name, view, graph] = views().at(index);
    const QRectF area = graph.adjusted(-1.001, -1.001, 1.001, 1.001);
    for (const PlotPolarGridSettings& settings : someSettings(view)) {
        const PlotPolarGrid grid(settings, view, graph);
        QVERIFY(grid.circles().size() <= PlotPolarGrid::maxCircles + 8);
        double previous = 0;
        for (const Circle& circle : grid.circles()) {
            // No circle of radius zero, and none twice.
            QVERIFY(circle.radius > previous);
            previous = circle.radius;
            QVERIFY(isMultiple(circle.radius, grid.radialStep()));
            QCOMPARE(std::round(circle.radius / grid.radialStep()), circle.index);
            // Around the origin, with its radius in each direction.
            if (!circle.whole.isEmpty()) {
                QVERIFY(graph.contains(circle.whole));
                const QPointF center = pixel(view, graph, 0, 0);
                QVERIFY(QLineF(circle.whole.center(), center).length() < 1e-6);
                QVERIFY(qAbs(circle.whole.right() - pixel(view, graph, circle.radius, 0).x()) < 1e-6);
                QVERIFY(qAbs(circle.whole.top() - pixel(view, graph, 0, circle.radius).y()) < 1e-6);
            }
            QVERIFY(circle.whole.isEmpty() != circle.arcs.isEmpty());
            for (const QPolygonF& arc : circle.arcs) {
                QVERIFY(arc.size() >= 2);
                for (qsizetype k = 0; k < arc.size(); ++k) {
                    QVERIFY2(area.contains(arc.at(k)), name);
                    // Points on the lines, and in between. Differences from
                    // the radius as pixels, across the circle.
                    for (const QPointF& probe : {arc.at(k), k > 0 ? (arc.at(k) + arc.at(k - 1)) / 2 : arc.at(k)}) {
                        const QPointF point = pointAt(view, graph, probe);
                        const double radius = std::hypot(point.x(), point.y());
                        const double slope = 1 / std::hypot(point.x() / radius / view.width() * graph.width()
                                                                * std::pow(view.width() / graph.width(), 2),
                                                            point.y() / radius / view.height() * graph.height()
                                                                * std::pow(view.height() / graph.height(), 2));
                        QVERIFY2(qAbs(radius - circle.radius) * slope < 2 * PlotPolarGrid::tolerancePx, name);
                    }
                }
            }
        }
    }
}

void TestPlotPolarGrid::circles_leave_no_part_out()
{
    QFETCH(int, index);
    const char* const name = views().at(index).name;
    const PlotRange& view = views().at(index).view;
    const QRectF& graph = views().at(index).graph;
    for (const PlotPolarGridSettings& settings : someSettings(view)) {
        const PlotPolarGrid grid(settings, view, graph);
        // Every point of the graph on a circle has a line there, so no
        // circle is missing and none has a gap.
        const double nearest = std::hypot(qMax(0.0, qMax(view.xMin, -view.xMax)), qMax(0.0, qMax(view.yMin, -view.yMax)));
        const double farthest = std::hypot(qMax(-view.xMin, view.xMax), qMax(-view.yMin, view.yMax));
        QHash<double, const Circle*> found;
        for (const Circle& circle : grid.circles())
            found.insert(circle.index, &circle);
        for (double k = std::ceil(nearest / grid.radialStep()); k * grid.radialStep() <= farthest; ++k) {
            if (k == 0)
                continue;
            const double radius = k * grid.radialStep();
            // Where the circle crosses lines across the view.
            QList<QPointF> points;
            const auto add = [&](double x, double y) {
                if (x >= view.xMin && x <= view.xMax && y >= view.yMin && y <= view.yMax)
                    points.append({x, y});
            };
            for (int step = 0; step <= 40; ++step) {
                const double x = view.xMin + view.width() * step / 40;
                const double y = view.yMin + view.height() * step / 40;
                if (qAbs(x) < radius) {
                    const double other = std::sqrt((radius - x) * (radius + x));
                    add(x, other);
                    add(x, -other);
                }
                if (qAbs(y) < radius) {
                    const double other = std::sqrt((radius - y) * (radius + y));
                    add(other, y);
                    add(-other, y);
                }
            }
            for (const QPointF& point : std::as_const(points)) {
                QVERIFY2(found.contains(k), name);
                const QPointF place = pixel(view, graph, point.x(), point.y());
                QVERIFY2(distanceToCircle(*found.value(k), place) < 2 * PlotPolarGrid::tolerancePx + 0.01,
                         qPrintable(QStringLiteral("%1, radius %2").arg(QLatin1String(name)).arg(radius)));
            }
        }
    }
}

void TestPlotPolarGrid::circles_stay_exact_far_from_the_origin()
{
    // Around (3, 4) * 1e14, where the radius is exactly 5e14, neighboring
    // doubles are a sixteenth of a unit apart. Circles there are nearly
    // straight lines across the direction (3, 4).
    const PlotRange view{3e14 - 100, 3e14 + 100, 4e14 - 100, 4e14 + 100};
    for (const double step : {20.0, 25.0, 1.0 / 1024, 0.5}) {
        const PlotPolarGrid grid(customRadial(step), view, squareGraph);
        QVERIFY(grid.circles().size() > 5);
        QVERIFY(isMultiple(grid.radialStep(), step));
        for (const Circle& circle : grid.circles()) {
            // 5e14 is a whole multiple of all these steps.
            const double offset = std::fma(circle.index, grid.radialStep(), -5e14);
            QVERIFY(circle.whole.isEmpty());
            QCOMPARE(circle.arcs.size(), 1);
            for (const QPointF& point : circle.arcs.first()) {
                const QPointF units((point.x() - squareGraph.center().x()) / 2, -(point.y() - squareGraph.center().y()) / 2);
                // Pixels are half a unit wide.
                QVERIFY(qAbs(0.6 * units.x() + 0.8 * units.y() - offset) * 2 < 0.06);
            }
        }
    }
    // Close to the limit of doubles, which are an eighth of a unit apart.
    const PlotRange limit{1e15, 1e15 + 200, -100, 100};
    const PlotPolarGrid grid({}, limit, squareGraph);
    QVERIFY(grid.circles().size() >= 5);
    for (const Circle& circle : grid.circles()) {
        for (const QPointF& point : circle.arcs.first())
            QVERIFY(qAbs(point.x() - pixel(limit, squareGraph, circle.radius, 0).x()) < 0.1);
    }
}

void TestPlotPolarGrid::rays_start_at_the_origin()
{
    QFETCH(int, index);
    const auto& [name, view, graph] = views().at(index);
    const QRectF area = graph.adjusted(-1e-6, -1e-6, 1e-6, 1e-6);
    const bool originShown = view.xMin <= 0 && view.xMax >= 0 && view.yMin <= 0 && view.yMax >= 0;
    for (const PlotPolarGridSettings& settings : someSettings(view)) {
        const PlotPolarGrid grid(settings, view, graph);
        QVERIFY(grid.rays().size() <= PlotPolarGrid::maxRays + 8);
        qint64 previous = -1;
        for (const Ray& ray : grid.rays()) {
            // Within one turn, at a whole multiple of the step, none twice.
            QVERIFY(ray.index > previous);
            previous = ray.index;
            QVERIFY(ray.angle.value >= 0 && ray.angle.value < 1);
            QVERIFY(qAbs(ray.angle.value - double(ray.index) * grid.angularStep().value) < 1e-15);
            QCOMPARE(std::make_pair(ray.cosine, ray.sine), ray.angle.cosSin());
            QVERIFY2(area.contains(ray.line.p1()) && area.contains(ray.line.p2()), name);
            QVERIFY(ray.line.length() > 0);
            // Away from the origin, where both ends lie on the half-line.
            if (originShown)
                QVERIFY(QLineF(ray.line.p1(), pixel(view, graph, 0, 0)).length() < 1e-6);
            double previousDistance = -infinity;
            for (const QPointF& end : {ray.line.p1(), ray.line.p2()}) {
                const QPointF point = pointAt(view, graph, end);
                const double along = point.x() * ray.cosine + point.y() * ray.sine;
                // Across the ray, in pixels.
                const double acrossX = (point.x() - along * ray.cosine) / view.width() * graph.width();
                const double acrossY = (point.y() - along * ray.sine) / view.height() * graph.height();
                QVERIFY2(std::hypot(acrossX, acrossY) < 1e-4, name);
                QVERIFY(along > -1e-9 * qMax(view.width(), view.height()));
                QVERIFY(along > previousDistance);
                previousDistance = along;
            }
        }
    }
}

void TestPlotPolarGrid::rays_show_exactly_where_they_cross_the_view()
{
    QFETCH(int, index);
    const char* const name = views().at(index).name;
    const PlotRange& view = views().at(index).view;
    const QRectF& graph = views().at(index).graph;
    for (const PlotPolarGridSettings& settings : someSettings(view)) {
        const PlotPolarGrid grid(settings, view, graph);
        QSet<qint64> shown;
        for (const Ray& ray : grid.rays())
            shown.insert(ray.index);
        // All rays of a step that is not too small to try them all.
        if (grid.angularStep().value < 1e-4)
            continue;
        for (qint64 k = 0; double(k) * grid.angularStep().value < 1 - 1e-12; ++k) {
            const auto [cosine, sine] = grid.angularStep().multipliedBy(k).cosSin();
            // The distances along the ray that the view spans on each axis,
            // in a view somewhat smaller or larger than the real one.
            const auto crosses = [&, cosine = cosine, sine = sine](double margin) {
                double from = 0;
                double to = infinity;
                const auto keep = [&](double rate, double low, double high) {
                    if (rate == 0) {
                        if (low > 0 || high < 0)
                            to = -1;
                        return;
                    }
                    from = qMax(from, qMin(low / rate, high / rate));
                    to = qMin(to, qMax(low / rate, high / rate));
                };
                keep(cosine, view.xMin + margin * view.width(), view.xMax - margin * view.width());
                keep(sine, view.yMin + margin * view.height(), view.yMax - margin * view.height());
                return from < to;
            };
            if (crosses(0.001))
                QVERIFY2(shown.contains(k), name);
            else if (!crosses(-0.001))
                QVERIFY2(!shown.contains(k), name);
        }
    }
}

void TestPlotPolarGrid::rays_stay_exact_far_from_the_origin()
{
    // Along the X axis, the ray at an angle of k steps crosses x = 1e15 at
    // about k steps times 1e15.
    const PlotRange view{1e15, 1e15 + 200, -100, 100};
    const PlotPolarGrid grid({}, view, squareGraph);
    QVERIFY(grid.angularStep().exact());
    QVERIFY(grid.rays().size() >= 3);
    QVERIFY(std::any_of(grid.rays().cbegin(), grid.rays().cend(), [](const Ray& ray) { return ray.horizontal(); }));
    for (const Ray& ray : grid.rays()) {
        const double turns = ray.angle.value > 0.5 ? ray.angle.value - 1 : ray.angle.value;
        const double y = 2 * pi * turns * 1e15;
        QVERIFY(qAbs(ray.line.y1() - pixel(view, squareGraph, 1e15, y).y()) < 0.5);
        QVERIFY(qAbs(ray.line.dy()) < 0.01);
    }
    // A view on the diagonal, where the ray at 45 degrees passes through the
    // middle. Its doubles are a thirtieth of a pixel apart.
    const PlotRange diagonal{1e14 - 100, 1e14 + 100, 1e14 - 100, 1e14 + 100};
    const PlotPolarGrid other(customAngular(PlotTurn::fraction(1, 8)), diagonal, squareGraph);
    QCOMPARE(other.rays().size(), 1);
    const QLineF line = other.rays().first().line;
    QVERIFY(QLineF(line.p1(), squareGraph.bottomLeft()).length() < 0.1);
    QVERIFY(QLineF(line.p2(), squareGraph.topRight()).length() < 0.1);
}

void TestPlotPolarGrid::rays_take_steps_within_one_turn_data()
{
    QTest::addColumn<HNumber>("step");
    QTest::addColumn<char>("unit");
    QTest::addColumn<QList<double>>("degrees");
    QTest::newRow("30 degrees") << HNumber(30) << 'd'
                                << QList<double>{0, 30, 60, 90, 120, 150, 180, 210, 240, 270, 300, 330};
    QTest::newRow("22.5 degrees") << HNumber("22.5") << 'd'
                                  << QList<double>{0, 22.5, 45, 67.5, 90, 112.5, 135, 157.5, 180, 202.5, 225, 247.5,
                                                   270, 292.5, 315, 337.5};
    // A step that does not divide a turn keeps its own multiples.
    QTest::newRow("100 degrees") << HNumber(100) << 'd' << QList<double>{0, 100, 200, 300};
    QTest::newRow("a full turn") << HNumber(360) << 'd' << QList<double>{0};
    QTest::newRow("a full turn in radians") << HNumber(2) * HMath::pi() << 'r' << QList<double>{0};
    QTest::newRow("just under a turn") << HNumber(359) << 'd' << QList<double>{0, 359};
    QTest::newRow("half a turn") << HNumber(1) / HNumber(2) << 't' << QList<double>{0, 180};
    QTest::newRow("50 gradians") << HNumber(50) << 'g' << QList<double>{0, 45, 90, 135, 180, 225, 270, 315};
    QTest::newRow("a third of a turn") << HNumber(1) / HNumber(3) << 'v' << QList<double>{0, 120, 240};
    QTest::newRow("1 radian") << HNumber(1) << 'r'
                              << QList<double>{0, 180 / pi, 360 / pi, 540 / pi, 720 / pi, 900 / pi, 1080 / pi};
}

void TestPlotPolarGrid::rays_take_steps_within_one_turn()
{
    QFETCH(HNumber, step);
    QFETCH(char, unit);
    QFETCH(QList<double>, degrees);
    const PlotPolarGrid grid(customAngular(PlotTurn::fromAngle(step, unit)), {-10, 10, -10, 10}, squareGraph);
    QCOMPARE(grid.rays().size(), degrees.size());
    for (qsizetype k = 0; k < degrees.size(); ++k) {
        const Ray& ray = grid.rays().at(k);
        QVERIFY(qAbs(ray.angle.inUnit('d') - degrees.at(k)) < 1e-10);
        // Counterclockwise on the screen, where Y grows downward, as drawn
        // with equal scales.
        QVERIFY(qAbs(std::remainder(ray.line.angle() - degrees.at(k), 360)) < 1e-6);
    }
    // A third of a turn in a double gives a third multiple that only
    // rounding keeps from a full turn.
    QCOMPARE(PlotPolarGrid(customAngular(PlotTurn::approximate(1.0 / 3)), {-10, 10, -10, 10}, squareGraph).rays().size(),
             3);
    QCOMPARE(PlotPolarGrid(customAngular(PlotTurn::approximate(0.1)), {-10, 10, -10, 10}, squareGraph).rays().size(),
             10);
}

void TestPlotPolarGrid::automatic_circles_have_readable_steps()
{
    QFETCH(int, index);
    const auto& [name, view, graph] = views().at(index);
    const double step = PlotPolarGrid::automaticRadialStep(view, graph);
    QVERIFY2(isNiceStep(step), name);
    const PlotPolarGrid grid({}, view, graph);
    QCOMPARE(grid.radialStep(), step);
    QVERIFY(step * graph.width() / view.width() >= 39.9 || step * graph.height() / view.height() >= 39.9);
    QCOMPARE(PlotPolarGrid::radialStride(step, view, graph), 1.0);
}

void TestPlotPolarGrid::automatic_circles_follow_the_zoom()
{
    // Over thousands of zoom steps, the step changes with the scale, by the
    // next number of 1, 2 and 5 at most, and circles never get crowded.
    double previous = 0;
    int changes = 0;
    for (double size = 1e-150; size < 1e150; size *= 1.25) {
        const PlotRange view{-size, size, -size, size};
        const double step = PlotPolarGrid::automaticRadialStep(view, squareGraph);
        QVERIFY(isNiceStep(step));
        const double px = step / view.width() * squareGraph.width();
        QVERIFY2(px >= 39.9 && px < 101, qPrintable(QString::number(px)));
        if (previous > 0) {
            const double ratio = step / previous;
            QVERIFY(ratio > 0.99 && ratio < 2.51);
            changes += ratio > 1.01;
        }
        previous = step;
    }
    QVERIFY(changes > 500);
    // The step depends on the scale, not on where the view is.
    for (const double offset : {0.0, 3.0, -50.0, 1e4})
        QCOMPARE(PlotPolarGrid::automaticRadialStep({offset - 10, offset + 10, -10, 10}, squareGraph), 2.0);
    // With unequal scales, the axis that shows circles closest together
    // decides, unless the view does not show that direction.
    QCOMPARE(PlotPolarGrid::automaticRadialStep({-1000, 1000, -1, 1}, squareGraph), 200.0);
    QCOMPARE(PlotPolarGrid::automaticRadialStep({-1, 1, -1000, 1000}, squareGraph), 200.0);
    QCOMPARE(PlotPolarGrid::automaticRadialStep({-1, 1, 1e6, 1e6 + 0.9}, {0, 0, 10, 400}), 0.1);
    // Larger graphs show more circles.
    QCOMPARE(PlotPolarGrid::automaticRadialStep({-10, 10, -10, 10}, {0, 0, 1000, 1000}), 1.0);
    QCOMPARE(PlotPolarGrid::automaticRadialStep({-10, 10, -10, 10}, {0, 0, 100, 100}), 10.0);
}

void TestPlotPolarGrid::automatic_rays_prefer_thirty_degrees()
{
    const PlotTurn thirty = PlotTurn::fraction(1, 12);
    for (const QSizeF& size : {QSizeF(200, 200), QSizeF(400, 400), QSizeF(800, 300), QSizeF(300, 900), QSizeF(2000, 1200)}) {
        const QRectF graph(QPointF(40, 8), size);
        // The numbers of the view do not matter, only what it shows.
        for (const double scale : {1e-100, 1e-5, 0.5, 10.0, 1e8, 1e100}) {
            const double x = scale * size.width() / size.height();
            QVERIFY(PlotPolarGrid::automaticAngularStep({-x, x, -scale, scale}, graph) == thirty);
        }
    }
    // Crowded in a small graph.
    const PlotRange view{-10, 10, -10, 10};
    QVERIFY(PlotPolarGrid::automaticAngularStep(view, {0, 0, 100, 100}) == PlotTurn::fraction(1, 8));
    QVERIFY(PlotPolarGrid::automaticAngularStep(view, {0, 0, 50, 50}) == PlotTurn::fraction(1, 4));
    QVERIFY(PlotPolarGrid::automaticAngularStep(view, {0, 0, 5, 5}) == PlotTurn::fraction(1, 4));
}

void TestPlotPolarGrid::automatic_rays_follow_the_view()
{
    // Away from the origin, the view spans fewer angles, and gets smaller
    // steps.
    double previous = 1;
    for (double offset = 0; offset < 1e12; offset = offset * 2 + 5) {
        const PlotRange view{offset - 10, offset + 10, -10, 10};
        const PlotTurn step = PlotPolarGrid::automaticAngularStep(view, squareGraph);
        QVERIFY(step.exact());
        QVERIFY(step.value <= previous);
        previous = step.value;
        const PlotPolarGrid grid({}, view, squareGraph);
        QVERIFY2(grid.rays().size() >= 3 && grid.rays().size() <= 24, qPrintable(QString::number(grid.rays().size())));
        // Never crowded in the middle.
        if (offset > 10)
            QVERIFY(step.value * 2 * pi * offset * 20 >= 31.9);
    }
    QVERIFY(previous < 1e-10);
    // The same part of the plane gets the same rays at any size.
    QCOMPARE(PlotPolarGrid::automaticAngularStep({5, 25, -10, 10}, squareGraph).denominator,
             PlotPolarGrid::automaticAngularStep({0.05, 0.25, -0.1, 0.1}, squareGraph).denominator);
}

void TestPlotPolarGrid::automatic_rays_stay_the_same_during_small_changes()
{
    // Panning and zooming in small steps passes each threshold once.
    const auto changesAlong = [](const std::function<PlotRange(double)>& path) {
        int changes = 0;
        PlotTurn previous = PlotPolarGrid::automaticAngularStep(path(0), squareGraph);
        for (int k = 1; k <= 1000; ++k) {
            const PlotTurn step = PlotPolarGrid::automaticAngularStep(path(k / 1000.0), squareGraph);
            changes += step != previous;
            previous = step;
        }
        return changes;
    };
    // Around the origin, nothing changes.
    QCOMPARE(changesAlong([](double t) { return PlotRange{-10 + 6 * t, 10 + 6 * t, -10 - 3 * t, 10 - 3 * t}; }), 0);
    QCOMPARE(changesAlong([](double t) { return PlotRange{-10 * (1 + t), 10 * (1 + t), -10 * (1 + t), 10 * (1 + t)}; }), 0);
    QVERIFY(changesAlong([](double t) { return PlotRange{-10 + 100 * t, 10 + 100 * t, -10, 10}; }) <= 5);
}

void TestPlotPolarGrid::dense_steps_show_a_part_of_their_lines()
{
    const PlotRange view{-10, 10, -10, 10};
    for (const double step : {1e-20, 1e-12, 1e-6, 0.001, 0.07, 1e-280}) {
        const PlotPolarGridSettings settings = customRadial(step);
        const PlotPolarGrid grid(settings, view, squareGraph);
        // The setting stays, and lines at its multiples remain, at readable
        // distances.
        QCOMPARE(settings.radialStep, step);
        QVERIFY(grid.circles().size() >= 10 && grid.circles().size() <= 60);
        const double stride = grid.radialStep() / step;
        QVERIFY(qAbs(stride - std::round(stride)) <= 1e-12 * stride);
        QVERIFY(grid.radialStep() * 20 >= PlotPolarGrid::minimumLinePx * 0.999);
        for (const Circle& circle : grid.circles())
            QVERIFY(isMultiple(circle.radius, step));
    }
    for (const HNumber& degrees : {HNumber("1e-10"), HNumber("1e-5"), HNumber("0.01"), HNumber("0.7"), HNumber("1e-13")}) {
        const PlotTurn step = PlotTurn::fromAngle(degrees, 'd');
        const PlotPolarGrid grid(customAngular(step), view, squareGraph);
        QVERIFY(grid.rays().size() >= 40 && grid.rays().size() <= PlotPolarGrid::maxRays);
        const double stride = grid.angularStep().value / step.value;
        QVERIFY(stride > 1 && qAbs(stride - std::round(stride)) <= 1e-9 * stride);
        QCOMPARE(grid.rays().first().angle.value, 0.0);
    }
    // Rays that divide a turn evenly still do with some of them left out.
    QCOMPARE(PlotPolarGrid(customAngular(PlotTurn::fraction(1, 36000)), view, squareGraph).angularStep().denominator, 72);
    // Others keep their own angles instead of even ones.
    const PlotTurn odd = PlotTurn::fraction(7, 3600);
    const PlotPolarGrid grid(customAngular(odd), view, squareGraph);
    for (const Ray& ray : grid.rays())
        QCOMPARE(3600 * ray.angle.numerator % (7 * ray.angle.denominator), 0);
}

void TestPlotPolarGrid::dense_steps_show_again_closer_up()
{
    const PlotPolarGridSettings settings = customRadial(0.001);
    QVERIFY(PlotPolarGrid(settings, {-10, 10, -10, 10}, squareGraph).radialStep() > 0.001);
    QCOMPARE(PlotPolarGrid(settings, {-0.01, 0.01, -0.01, 0.01}, squareGraph).radialStep(), 0.001);
    const PlotPolarGridSettings rays = customAngular(PlotTurn::fraction(1, 3600));
    QVERIFY(PlotPolarGrid(rays, {-10, 10, -10, 10}, squareGraph).angularStep().value > 1.0 / 3600);
    QVERIFY(PlotPolarGrid(rays, {1000, 1010, 1000, 1010}, squareGraph).angularStep() == PlotTurn::fraction(1, 3600));
}

void TestPlotPolarGrid::custom_steps_stay_the_same_during_navigation()
{
    PlotPolarGridSettings settings = customRadial(pi);
    settings.angularSpacing = Spacing::Custom;
    settings.angularStep = PlotTurn::fraction(5, 18);
    for (const PlotRange& view : {PlotRange{-10, 10, -10, 10}, PlotRange{-30, 30, -30, 30}, PlotRange{3, 12, 4, 13},
                                  PlotRange{-100, -80, 7, 27}, PlotRange{-20, 20, -5, 5}}) {
        for (const QRectF& graph : {squareGraph, QRectF(0, 0, 300, 700), QRectF(0, 0, 900, 500)}) {
            const PlotPolarGrid grid(settings, view, graph);
            QCOMPARE(grid.radialStep(), pi);
            QVERIFY(grid.angularStep() == PlotTurn::fraction(5, 18));
            for (const Circle& circle : grid.circles())
                QVERIFY(isMultiple(circle.radius, pi));
        }
    }
    // Steps larger than the view show nothing there.
    QVERIFY(PlotPolarGrid(customRadial(1e300), {-10, 10, -10, 10}, squareGraph).circles().isEmpty());
    QVERIFY(PlotPolarGrid(customRadial(15), {-10, 10, -10, 10}, squareGraph).circles().isEmpty());
    QCOMPARE(PlotPolarGrid(customRadial(14), {-10, 10, -10, 10}, squareGraph).circles().size(), 1);
}

void TestPlotPolarGrid::extreme_views_keep_the_grid_limited()
{
    QRandomGenerator random(20261209);
    const auto number = [&](double low, double high) { return low + (high - low) * random.generateDouble(); };
    const auto axis = [&](double& minimum, double& maximum) {
        do {
            const double center = (random.bounded(2) ? 1 : -1) * std::pow(10.0, number(-300, 300)) * random.bounded(2);
            const double span = std::pow(10.0, number(-300, 300));
            minimum = center - span / 2;
            maximum = center + span / 2;
        } while (!PlotRange::validAxis(minimum, maximum));
    };
    for (int round = 0; round < 4000; ++round) {
        PlotRange view;
        axis(view.xMin, view.xMax);
        axis(view.yMin, view.yMax);
        if (random.bounded(2)) {
            // Both axes at scales that go together.
            const double span = view.width();
            const double middle = view.xMin + span * number(-3, 3);
            view.yMin = middle - span / 2;
            view.yMax = middle + span / 2;
            if (!PlotRange::validAxis(view.yMin, view.yMax))
                continue;
        }
        const QRectF graph(number(0, 60), number(0, 20), std::pow(10.0, number(0, 3.6)), std::pow(10.0, number(0, 3.4)));
        PlotPolarGridSettings settings;
        if (random.bounded(2)) {
            settings.radialSpacing = Spacing::Custom;
            settings.radialStep = std::pow(10.0, number(-320, 308));
        }
        if (random.bounded(2)) {
            settings.angularSpacing = Spacing::Custom;
            settings.angularStep = random.bounded(2)
                ? PlotTurn::fraction(1, qint64(std::pow(10.0, number(0, 13))))
                : PlotTurn::approximate(std::pow(10.0, number(-320, 0)));
        }
        const PlotPolarGrid grid(settings, view, graph);
        QVERIFY(grid.circles().size() <= PlotPolarGrid::maxCircles + 8);
        QVERIFY(grid.rays().size() <= PlotPolarGrid::maxRays + 8);
        const QRectF area = graph.adjusted(-1.01, -1.01, 1.01, 1.01);
        qsizetype points = 0;
        for (const Circle& circle : grid.circles()) {
            QVERIFY(std::isfinite(circle.radius) && circle.radius > 0);
            QVERIFY(circle.whole.isEmpty() || graph.contains(circle.whole));
            for (const QPolygonF& arc : circle.arcs) {
                points += arc.size();
                for (const QPointF& point : arc)
                    QVERIFY(area.contains(point));
            }
        }
        QVERIFY(points < 200'000);
        for (const Ray& ray : grid.rays())
            QVERIFY(area.contains(ray.line.p1()) && area.contains(ray.line.p2()));
        const QList<Label> labels = PlotPolarLabels::place(grid, settings, "rdgtv"[random.bounded(5)], metrics());
        QVERIFY(labels.size() <= PlotPolarGrid::maxCircles + PlotPolarGrid::maxRays + 16);
        for (const Label& label : labels)
            QVERIFY(graph.contains(label.rect));
    }
}

void TestPlotPolarGrid::invalid_views_show_no_grid()
{
    const PlotRange view{-10, 10, -10, 10};
    for (const QRectF& graph : {QRectF(), QRectF(0, 0, -5, 10), QRectF(0, 0, 10, 0)}) {
        const PlotPolarGrid grid({}, view, graph);
        QVERIFY(grid.circles().isEmpty() && grid.rays().isEmpty());
        QVERIFY(PlotPolarLabels::place(grid, {}, 'r', metrics()).isEmpty());
    }
    for (const PlotRange& bad : {PlotRange{0, 0, 0, 0}, PlotRange{10, -10, -10, 10}, PlotRange{undefined, 1, 0, 1},
                                 PlotRange{-infinity, infinity, 0, 1}}) {
        const PlotPolarGrid grid({}, bad, squareGraph);
        QVERIFY(grid.circles().isEmpty() && grid.rays().isEmpty());
    }
    // Steps that the settings never hold.
    for (const double step : {0.0, -1.0, undefined, infinity}) {
        const PlotPolarGrid grid(customRadial(step), view, squareGraph);
        QVERIFY(grid.circles().isEmpty());
        QVERIFY(PlotPolarGrid(customAngular(PlotTurn::approximate(step)), view, squareGraph).rays().isEmpty());
    }
}

void TestPlotPolarGrid::numbers_have_no_needless_digits()
{
    QCOMPARE(PlotTicks::valueLabel(1, 0.5), QStringLiteral("1"));
    QCOMPARE(PlotTicks::valueLabel(1.5, 0.5), QStringLiteral("1.5"));
    QCOMPARE(PlotTicks::valueLabel(3 * 0.1, 0.1), QStringLiteral("0.3"));
    QCOMPARE(PlotTicks::valueLabel(100, 20), QStringLiteral("100"));
    QCOMPARE(PlotTicks::valueLabel(pi, pi), QStringLiteral("3.14159"));
    QCOMPARE(PlotTicks::valueLabel(1.0 / 3, 1.0 / 3), QStringLiteral("0.333333"));
    QCOMPARE(PlotTicks::valueLabel(1118033988750.0, 5), QStringLiteral("1118033988750"));
    QCOMPARE(PlotTicks::valueLabel(1234.5675, 0.0025), QStringLiteral("1234.5675"));
    // Small and large numbers in scientific notation, as on the axes.
    QCOMPARE(PlotTicks::valueLabel(2e-12, 1e-12), QStringLiteral("2e-12"));
    QCOMPARE(PlotTicks::valueLabel(5e11, 5e11), QStringLiteral("5e+11"));
    QCOMPARE(PlotTicks::valueLabel(1.5e-300, 5e-301), QStringLiteral("1.5e-300"));
    // No zero has a sign.
    QCOMPARE(PlotTicks::valueLabel(-0.0, 1), QStringLiteral("0"));
    QCOMPARE(PlotTicks::decimalLabel(-0.001, 2), QStringLiteral("0"));
    // Neighbors stay apart.
    for (const double step : {1e-9, 0.00002, 0.5, pi, 2000.0, 1e15}) {
        QString previous;
        for (int k = 1; k < 200; ++k) {
            const QString label = PlotTicks::valueLabel((1000 + k) * step, step);
            QVERIFY2(label != previous, qPrintable(label));
            QVERIFY(qAbs(label.toDouble() - (1000 + k) * step) < 0.1 * step);
            previous = label;
        }
    }
}

void TestPlotPolarGrid::angles_get_labels_of_their_unit_data()
{
    QTest::addColumn<PlotTurn>("step");
    QTest::addColumn<char>("unit");
    QTest::addColumn<QStringList>("expected");
    const PlotTurn thirty = PlotTurn::fraction(1, 12);
    const QString gon = QStringLiteral("%1 gon");
    const auto inGradians = [&](const QStringList& numbers) {
        QStringList labels;
        for (const QString& number : numbers)
            labels.append(gon.arg(number));
        return labels;
    };
    const auto list = [](const char* text) { return QString::fromUtf8(text).split(QLatin1Char(' ')); };
    QTest::newRow("radians") << thirty << 'r' << list("0 π/6 π/3 π/2 2π/3 5π/6 π 7π/6 4π/3 3π/2 5π/3 11π/6");
    QTest::newRow("degrees") << thirty << 'd'
                             << list("0° 30° 60° 90° 120° 150° 180° 210° 240° 270° 300° 330°");
    QTest::newRow("gradians") << thirty << 'g'
                              << inGradians(list("0 33.33 66.67 100 133.33 166.67 200 233.33 266.67 300 333.33 366.67"));
    QTest::newRow("turns") << thirty << 't' << list("0 1/12 1/6 1/4 1/3 5/12 1/2 7/12 2/3 3/4 5/6 11/12");
    QTest::newRow("revolutions") << PlotTurn::fraction(1, 4) << 'v' << list("0 1/4 1/2 3/4");
    QTest::newRow("half degrees") << PlotTurn::fraction(1, 16) << 'd'
                                  << list("0° 22.5° 45° 67.5° 90° 112.5° 135° 157.5° 180° 202.5° 225° 247.5° 270° "
                                          "292.5° 315° 337.5°");
    QTest::newRow("50 gradians") << PlotTurn::fraction(1, 8) << 'g' << inGradians(list("0 50 100 150 200 250 300 350"));
    QTest::newRow("100 degrees") << PlotTurn::fraction(5, 18) << 'd' << list("0° 100° 200° 300°");
    QTest::newRow("100 degrees in radians") << PlotTurn::fraction(5, 18) << 'r' << list("0 5π/9 10π/9 5π/3");
    // Not a simple part of π or of a turn.
    QTest::newRow("1 radian") << PlotTurn::approximate(1 / (2 * pi)) << 'r' << list("0 1 2 3 4 5 6");
    QTest::newRow("near 120 degrees") << PlotTurn::approximate(2.0944 / (2 * pi)) << 'r' << list("0 2.0944 4.1888");
    QTest::newRow("1 radian in turns") << PlotTurn::approximate(1 / (2 * pi)) << 't'
                                       << list("0 0.1592 0.3183 0.4775 0.6366 0.7958 0.9549");
}

void TestPlotPolarGrid::angles_get_labels_of_their_unit()
{
    QFETCH(PlotTurn, step);
    QFETCH(char, unit);
    QFETCH(QStringList, expected);
    const PlotPolarGridSettings settings = customAngular(step);
    const QRectF graph(0, 0, 1200, 1200);
    const PlotPolarGrid grid(settings, {-10, 10, -10, 10}, graph);
    QStringList labels;
    for (const Ray& ray : grid.rays())
        labels.append(PlotPolarLabels::angleLabel(ray.angle, grid.angularStep(), unit));
    QCOMPARE(labels, expected);
    // All of them have room in a large graph, no full turn among them.
    QStringList placed = texts(labelsOf(settings, {-10, 10, -10, 10}, graph, unit), true);
    placed.sort();
    expected.sort();
    QCOMPARE(placed, expected);
}

void TestPlotPolarGrid::small_steps_leave_only_simple_fractions()
{
    const PlotTurn step = PlotTurn::fraction(1, 7200);
    const auto label = [&](qint64 index, char unit) {
        return PlotPolarLabels::angleLabel(step.multipliedBy(index), step, unit);
    };
    QCOMPARE(label(600, 'r'), QStringLiteral("π/6"));
    QCOMPARE(label(1800, 'r'), QStringLiteral("π/2"));
    QCOMPARE(label(700, 'r'), QStringLiteral("0.61087"));
    QCOMPARE(label(701, 'r'), QStringLiteral("0.61174"));
    QCOMPARE(label(600, 't'), QStringLiteral("1/12"));
    QCOMPARE(label(700, 't'), QStringLiteral("0.09722"));
    QCOMPARE(label(701, 'd'), QStringLiteral("35.05°"));
    // Larger steps have fractions only.
    const PlotTurn large = PlotTurn::fraction(1, 72);
    QCOMPARE(PlotPolarLabels::angleLabel(large.multipliedBy(7), large, 'r'), QStringLiteral("7π/36"));
    QCOMPARE(PlotPolarLabels::angleLabel(large.multipliedBy(7), large, 't'), QStringLiteral("7/72"));
}

void TestPlotPolarGrid::angles_become_text_to_edit()
{
    const auto text = [](qint64 numerator, qint64 denominator, char unit) {
        return PlotPolarLabels::angleText(PlotTurn::fraction(numerator, denominator), unit);
    };
    QCOMPARE(text(1, 12, 'r'), QStringLiteral("π/6"));
    QCOMPARE(text(1, 3, 'r'), QStringLiteral("2π/3"));
    QCOMPARE(text(1, 1, 'r'), QStringLiteral("2π"));
    QCOMPARE(text(1, 2, 'r'), QStringLiteral("π"));
    QCOMPARE(text(1, 7200, 'r'), QStringLiteral("π/3600"));
    QCOMPARE(text(1, 12, 'd'), QStringLiteral("30"));
    QCOMPARE(text(1, 16, 'd'), QStringLiteral("22.5"));
    QCOMPARE(text(1, 7, 'd'), QStringLiteral("360/7"));
    QCOMPARE(text(1, 12, 'g'), QStringLiteral("100/3"));
    QCOMPARE(text(1, 16, 'g'), QStringLiteral("25"));
    QCOMPARE(text(1, 12, 't'), QStringLiteral("1/12"));
    QCOMPARE(text(1, 1, 't'), QStringLiteral("1"));
    QCOMPARE(text(5, 18, 'v'), QStringLiteral("5/18"));
    QCOMPARE(PlotPolarLabels::distanceText(0.1), QStringLiteral("0.1"));
    QCOMPARE(PlotPolarLabels::distanceText(1e-12), QStringLiteral("1e-12"));
    Settings::instance()->setRadixCharacter(',');
    QCOMPARE(text(1, 16, 'd'), QStringLiteral("22,5"));
    QCOMPARE(PlotPolarLabels::distanceText(0.1), QStringLiteral("0,1"));
}

void TestPlotPolarGrid::labels_stay_inside_and_apart()
{
    QFETCH(int, index);
    const auto& [name, view, graph] = views().at(index);
    for (const PlotPolarGridSettings& settings : someSettings(view)) {
        for (const char unit : {'r', 'd', 'g', 't', 'v'}) {
            const QList<Label> labels = labelsOf(settings, view, graph, unit);
            QSet<QString> distances;
            QSet<QString> angles;
            for (qsizetype k = 0; k < labels.size(); ++k) {
                const Label& label = labels.at(k);
                QVERIFY2(graph.contains(label.rect), name);
                for (qsizetype other = 0; other < k; ++other)
                    QVERIFY2(!label.rect.intersects(labels.at(other).rect), qPrintable(label.text));
                // Each text once, and no sign below zero.
                QSet<QString>& seen = label.angular ? angles : distances;
                QVERIFY2(!seen.contains(label.text), qPrintable(label.text));
                seen.insert(label.text);
                QVERIFY(!label.text.startsWith(QLatin1Char('-')));
                QVERIFY(label.text != QLatin1String("360°") && label.text != QLatin1String("2π"));
                // No axis runs through it.
                const QPointF origin = pixel(view, graph, 0, 0);
                QVERIFY2(!(label.rect.left() < origin.x() - 0.01 && label.rect.right() > origin.x() + 0.01)
                             && !(label.rect.top() < origin.y() - 0.01 && label.rect.bottom() > origin.y() + 0.01),
                         qPrintable(QLatin1String(name) + QLatin1Char(' ') + label.text));
                // The rectangle holds the text.
                QVERIFY(qAbs(label.rect.width() - metrics().horizontalAdvance(label.text)) < 0.01);
            }
        }
    }
}

void TestPlotPolarGrid::labels_lie_at_their_lines()
{
    QFETCH(int, index);
    const auto& [name, view, graph] = views().at(index);
    const PlotPolarGrid grid({}, view, graph);
    const QList<Label> labels = PlotPolarLabels::place(grid, {}, 'd', metrics());
    for (const Label& label : labels) {
        if (label.angular) {
            const auto ray = std::find_if(grid.rays().cbegin(), grid.rays().cend(), [&](const Ray& candidate) {
                return PlotPolarLabels::angleLabel(candidate.angle, grid.angularStep(), 'd') == label.text;
            });
            QVERIFY(ray != grid.rays().cend());
            // Beside its ray.
            const double reach = std::hypot(label.rect.width(), label.rect.height()) / 2 + 12;
            QVERIFY2(distanceToLine(label.rect.center(), ray->line.p1(), ray->line.p2()) < reach, name);
        } else {
            const auto circle = std::find_if(grid.circles().cbegin(), grid.circles().cend(), [&](const Circle& candidate) {
                return PlotTicks::valueLabel(candidate.radius, grid.radialStep()) == label.text;
            });
            QVERIFY(circle != grid.circles().cend());
            // A corner of the label points at its circle.
            const QRectF near = label.rect.adjusted(-5, -5, 5, 5);
            double nearest = infinity;
            for (const QPointF& corner : {near.topLeft(), near.topRight(), near.bottomLeft(), near.bottomRight()})
                nearest = qMin(nearest, distanceToCircle(*circle, corner));
            QVERIFY2(nearest < 4, qPrintable(QStringLiteral("%1: %2 is %3 away").arg(QLatin1String(name), label.text)
                                                 .arg(nearest)));
        }
    }
    // Views with room for a grid have labels, also without the origin.
    if (graph.width() > 200) {
        QVERIFY2(texts(labels, true).size() >= 2, name);
        QVERIFY2(texts(labels, false).size() >= 2, name);
    }
}

void TestPlotPolarGrid::labels_keep_clear_of_other_text()
{
    const PlotRange view{-10, 10, -10, 10};
    const PlotPolarGrid grid({}, view, squareGraph);
    const QList<Label> before = PlotPolarLabels::place(grid, {}, 'r', metrics());
    QCOMPARE(texts(before, false).mid(0, 4), QStringList({QStringLiteral("2"), QStringLiteral("4"), QStringLiteral("6"),
                                                          QStringLiteral("8")}));
    // Text where the label of 4 would go moves it, and no label is on it.
    const auto four = std::find_if(before.cbegin(), before.cend(),
                                   [](const Label& label) { return label.text == QLatin1String("4"); });
    QVERIFY(four != before.cend());
    const QList<Label> after = PlotPolarLabels::place(grid, {}, 'r', metrics(), {four->rect});
    for (const Label& label : after)
        QVERIFY(!label.rect.intersects(four->rect));
    QVERIFY(texts(after, false).contains(QStringLiteral("4")));
    // With no room at all, there are no labels.
    QVERIFY(PlotPolarLabels::place(grid, {}, 'r', metrics(), {squareGraph}).isEmpty());
}

void TestPlotPolarGrid::labels_prefer_the_positive_x_axis()
{
    const auto distances = [](const PlotRange& view, const QRectF& graph) {
        QList<Label> result;
        for (const Label& label : labelsOf({}, view, graph)) {
            if (!label.angular)
                result.append(label);
        }
        return result;
    };
    for (const PlotRange& view : {PlotRange{-10, 10, -10, 10}, PlotRange{-4, 16, -10, 10}, PlotRange{5, 25, -10, 10}}) {
        const double axis = pixel(view, squareGraph, 0, 0).y();
        const QList<Label> labels = distances(view, squareGraph);
        QVERIFY(labels.size() >= 4);
        // In one line, right below the axis, at their circles.
        for (qsizetype k = 0; k < 4; ++k) {
            QVERIFY(qAbs(labels.at(k).rect.top() - axis) < 6);
            const double x = pixel(view, squareGraph, labels.at(k).text.toDouble(), 0).x();
            QVERIFY(qAbs(labels.at(k).rect.left() - x) < 6);
        }
    }
    // Without it, along the other half of the X axis.
    const PlotRange left{-25, -5, -10, 10};
    const QList<Label> leftLabels = distances(left, squareGraph);
    QVERIFY(leftLabels.size() >= 4);
    for (const Label& label : leftLabels.mid(0, 4))
        QVERIFY(qAbs(label.rect.top() - pixel(left, squareGraph, 0, 0).y()) < 6);
    // Away from both axes, the labels are in line with the origin too.
    const PlotRange quadrant{30, 50, 20, 40};
    const QList<Label> labels = distances(quadrant, squareGraph);
    QVERIFY(labels.size() >= 4);
    QList<double> angles;
    for (const Label& label : labels) {
        const QPointF point = pointAt(quadrant, squareGraph, label.rect.bottomLeft() + QPointF(-4, 4));
        angles.append(std::atan2(point.y(), point.x()));
    }
    QVERIFY(qAbs(angles.at(1) - angles.at(2)) < 0.01);
    // Between two rays there, clear of both.
    const PlotPolarGrid grid({}, quadrant, squareGraph);
    for (const Label& label : labels.mid(2, labels.size() - 4)) {
        for (const Ray& ray : grid.rays())
            QVERIFY(distanceToLine(label.rect.center(), ray.line.p1(), ray.line.p2()) > 5);
    }
}

void TestPlotPolarGrid::labels_do_not_need_the_lines()
{
    const PlotRange view{-10, 10, -10, 10};
    const QList<Label> all = labelsOf({}, view, squareGraph);
    const auto with = [&](bool circles, bool rays, bool radialLabels, bool angularLabels) {
        PlotPolarGridSettings settings;
        settings.circles = circles;
        settings.rays = rays;
        settings.radialLabels = radialLabels;
        settings.angularLabels = angularLabels;
        return labelsOf(settings, view, squareGraph);
    };
    for (const bool circles : {false, true}) {
        for (const bool rays : {false, true}) {
            QCOMPARE(texts(with(circles, rays, true, true), false), texts(all, false));
            QCOMPARE(texts(with(circles, rays, true, true), true), texts(all, true));
            QVERIFY(texts(with(circles, rays, false, true), false).isEmpty());
            QVERIFY(texts(with(circles, rays, true, false), true).isEmpty());
            QVERIFY(with(circles, rays, false, false).isEmpty());
        }
    }
    // And the lines do not need the labels.
    PlotPolarGridSettings lines;
    lines.radialLabels = false;
    lines.angularLabels = false;
    const PlotPolarGrid grid(lines, view, squareGraph);
    const PlotPolarGrid complete({}, view, squareGraph);
    QCOMPARE(grid.circles().size(), complete.circles().size());
    QCOMPARE(grid.rays().size(), complete.rays().size());
    QVERIFY(!grid.rays().isEmpty() && !grid.circles().isEmpty());
}

void TestPlotPolarGrid::labels_follow_the_radix_character()
{
    PlotPolarGridSettings settings = customRadial(2.5);
    settings.angularSpacing = Spacing::Custom;
    settings.angularStep = PlotTurn::fraction(1, 16);
    const PlotRange view{-10, 10, -10, 10};
    QVERIFY(texts(labelsOf(settings, view, squareGraph), false).contains(QStringLiteral("7.5")));
    QVERIFY(texts(labelsOf(settings, view, squareGraph, 'd'), true).contains(QStringLiteral("22.5°")));
    Settings::instance()->setRadixCharacter(',');
    QVERIFY(texts(labelsOf(settings, view, squareGraph), false).contains(QStringLiteral("7,5")));
    QVERIFY(texts(labelsOf(settings, view, squareGraph, 'd'), true).contains(QStringLiteral("22,5°")));
}

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPlotPolarGrid test;
    return QTest::qExec(&test, argc, argv);
}

#include "testplotpolargrid.moc"
