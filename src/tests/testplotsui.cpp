// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mainwindowtesthelpers.h"
#include "core/mathdsl.h"
#include "core/unicodechars.h"
#include "gui/dockappearance.h"
#include "gui/plotcanvas.h"
#include "gui/plotswidget.h"
#include "gui/themeappearance.h"

#include <QDoubleSpinBox>
#include <QCompleter>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QInputMethodEvent>
#include <QScrollArea>
#include <QHelpEvent>
#include <QWheelEvent>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace MainWindowTestHelpers;

#ifdef Q_OS_MACOS
void* createDockTestAutoreleasePool();
void drainDockTestAutoreleasePool(void* pool);
#endif

namespace {

bool plotHasCurveAt(PlotCanvas* canvas, double y)
{
    const QRectF graph = canvas->graphRect();
    const QImage image = canvas->grab().toImage();
    const qreal scale = image.devicePixelRatio();
    const PlotRange range = canvas->range();
    const double fraction = (y - range.yMin) / range.height();
    const QPoint point(qRound(graph.center().x() * scale),
                       qRound((graph.bottom() - fraction * graph.height()) * scale));
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const QColor pixel = image.pixelColor(point + QPoint(dx, dy));
            const int difference = qAbs(pixel.red() - pen.red()) + qAbs(pixel.green() - pen.green())
                + qAbs(pixel.blue() - pen.blue());
            if (difference < 50)
                return true;
        }
    }
    return false;
}

bool plotImageHasCurveNear(PlotCanvas* canvas, const QImage& image, double x, double y)
{
    const QRectF graph = canvas->graphRect();
    const PlotRange range = canvas->range();
    const double scale = image.devicePixelRatio();
    const QPoint point(qRound((graph.left() + (x - range.xMin) / range.width() * graph.width()) * scale),
                       qRound((graph.bottom() - (y - range.yMin) / range.height() * graph.height()) * scale));
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            const QColor pixel = image.pixelColor(point + QPoint(dx, dy));
            const int difference = qAbs(pixel.red() - pen.red()) + qAbs(pixel.green() - pen.green())
                + qAbs(pixel.blue() - pen.blue());
            if (difference < 50)
                return true;
        }
    }
    return false;
}

bool plotHasCurveNear(PlotCanvas* canvas, double x, double y)
{
    return plotImageHasCurveNear(canvas, canvas->grab().toImage(), x, y);
}

} // namespace

class TestPlotsUi : public QObject {
    Q_OBJECT

private slots:
    void init();
#ifdef Q_OS_MACOS
    void cleanup();
#endif
    void plots_use_only_global_user_definitions();
    void plots_keep_curves_when_another_pane_gets_focus();
    void plots_apply_axis_range_only_when_valid();
    void plots_keep_dense_curve_on_reactivation();
    void plots_keep_poles_stable_when_panning();
    void plots_draw_jumps_without_vertical_lines();
    void plots_extend_pole_branches_to_the_edges();
    void plots_clip_steep_lines_at_the_edges();
    void plots_reuse_samples_only_for_the_same_settings();
    void plots_preview_only_curves_the_rough_grid_follows();
    void plots_show_focus_frame_only_for_keyboard_focus();
    void plots_accept_keyboard_on_focus();
    void plots_tooltip_uses_tooltip_appearance();
    void plots_limit_navigation();
    void plots_keyboard_zoom_keeps_center();
    void plots_clear_highlight_when_expression_loses_focus();
    void plots_support_requested_functions();
    void plots_complete_supported_functions_only();
    void plots_use_editor_power_entry_and_show_focus();
    void plots_keep_errors_visible_while_typing();
    void plots_follow_platform_color_mode();
    void plots_restore_hidden_expressions_after_relaunch();
    void plots_render_saved_erfi_at_launch();
    void plots_expression_list_grows_before_scrolling();

#ifdef Q_OS_MACOS
private:
    void* m_autoreleasePool = nullptr;
#endif
};

void TestPlotsUi::init()
{
#ifdef Q_OS_MACOS
    // Release Cocoa objects before the next test creates more windows.
    m_autoreleasePool = createDockTestAutoreleasePool();
#endif
    UiTestFixture::resetSettings();
}

#ifdef Q_OS_MACOS
void TestPlotsUi::cleanup()
{
    drainDockTestAutoreleasePool(m_autoreleasePool);
    m_autoreleasePool = nullptr;
}
#endif

void TestPlotsUi::plots_use_only_global_user_definitions()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString oldDefinitions = guard.settings->startupUserDefinitions;
    const auto restoreDefinitions = qScopeGuard([&]() {
        guard.settings->startupUserDefinitions = oldDefinitions;
        GlobalSymbols::instance().clearUserDefinitionRegistry();
    });
    guard.settings->autoCalc = false;
    guard.settings->startupUserDefinitions = QStringLiteral(
        "globalshift=3\n[globalunit]=2[metre]\nglobalfunc(arg)=arg+4");
    UserDefinitions::saveFrom(guard.settings);

    MainWindow window;
    window.resize(920, 540);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    const auto* evaluator = display->session()->evaluator();
    QVERIFY(evaluator->isGlobalUserVariable(QStringLiteral("globalshift")));
    QVERIFY(evaluator->hasUserFunction(QStringLiteral("globalfunc")));
    QVERIFY(evaluator->hasUserUnit(QStringLiteral("globalunit")));
    const auto evaluate = [editor](const QString& text) {
        editor->setText(text);
        QTest::keyClick(editor, Qt::Key_Return);
    };
    evaluate(QStringLiteral("x=30"));
    evaluate(QStringLiteral("a=-2"));
    evaluate(QStringLiteral("[localunit]=5[metre]"));
    evaluate(QStringLiteral("f(t)=t+4"));
    evaluate(QStringLiteral("7"));

    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("Plots"));
    QVERIFY(action);
    action->trigger();
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
    QVERIFY(dock);
    auto* expression = dock->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = dock->findChild<PlotCanvas*>();
    auto* visible = dock->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
    QVERIFY(expression);
    QVERIFY(canvas);
    QVERIFY(visible);
    expression->setText(QStringLiteral("erf"));
    QTRY_VERIFY(!expression->accessibleDescription().isEmpty());
    QVERIFY(!plotHasCurveAt(canvas, 1));

    // Global variables work, and x is the plot coordinate, not the session x.
    expression->setText(QStringLiteral("x+globalshift"));
    const auto hasCurveAt = [canvas](double y) { return plotHasCurveAt(canvas, y); };
    QTRY_VERIFY(hasCurveAt(3));
    QVERIFY(expression->accessibleDescription().isEmpty());
    QCOMPARE(evaluator->getVariable(QStringLiteral("x")).value(), Quantity(30));
    QCOMPARE(evaluator->getVariable(QStringLiteral("ans")).value(), Quantity(7));
    visible->setChecked(false);
    QVERIFY(!hasCurveAt(3));
    QCOMPARE(expression->text(), QStringLiteral("x+globalshift"));
    visible->setChecked(true);
    QTRY_VERIFY(hasCurveAt(3));

    // Session variables are unknown.
    expression->setText(QStringLiteral("x+a"));
    QTRY_VERIFY(expression->accessibleDescription().contains(QStringLiteral("unknown")));
    QVERIFY(!hasCurveAt(-2));

    // Global units work and session units are unknown.
    expression->setText(QStringLiteral("x+1[globalunit]/[metre]"));
    QTRY_VERIFY(hasCurveAt(2));
    QVERIFY(expression->accessibleDescription().isEmpty());
    expression->setText(QStringLiteral("x+1[localunit]/[metre]"));
    QTRY_VERIFY(expression->accessibleDescription().contains(QStringLiteral("localunit")));
    QVERIFY(!hasCurveAt(5));

    // Plots accept built-in functions only, whether user functions are global or not.
    expression->setText(QStringLiteral("f(x)"));
    QTRY_VERIFY(expression->accessibleDescription().contains(QStringLiteral("Function f")));
    QVERIFY(!hasCurveAt(4));
    expression->setText(QStringLiteral("globalfunc(x)"));
    QTRY_VERIFY(expression->accessibleDescription().contains(QStringLiteral("Function globalfunc")));
    QVERIFY(!hasCurveAt(4));

    // Session changes do not reach the plot.
    expression->setText(QStringLiteral("x+globalshift"));
    QTRY_VERIFY(hasCurveAt(3));
    evaluate(QStringLiteral("globalshift=9"));
    QCOMPARE(evaluator->getVariable(QStringLiteral("globalshift")).value(), Quantity(3));
    evaluate(QStringLiteral("a=8"));
    QTRY_VERIFY(hasCurveAt(3));
    dock->close();
    QVERIFY(dock->isHidden());
    action->trigger();
    QTRY_VERIFY(hasCurveAt(3));
    QCOMPARE(expression->text(), QStringLiteral("x+globalshift"));

    evaluate(QStringLiteral("4"));
    expression->setText(QStringLiteral("x+ans"));
    QTRY_VERIFY(expression->accessibleDescription().contains(QStringLiteral("ans")));
    QVERIFY(!hasCurveAt(4));
    QCOMPARE(evaluator->getVariable(QStringLiteral("ans")).value(), Quantity(4));

    // A steep curve with a turning point in the view still reaches the axis.
    canvas->setRange({-10, 10, -0.01, 0.01});
    expression->setText(QStringLiteral("x^2"));
    QTRY_VERIFY(hasCurveAt(0));
    QVERIFY(expression->accessibleDescription().isEmpty());

    visible->setChecked(false);
    QJsonObject saved;
    display->session()->serialize(saved);
    QVERIFY(!saved.contains(QStringLiteral("plots")));
    QVERIFY(!saved.contains(QStringLiteral("plotView")));
    const QJsonObject settings = QJsonDocument::fromJson(guard.settings->plotsStateJson.toUtf8()).object();
    const QJsonArray rows = settings.value(QStringLiteral("expressions")).toArray();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.first().toObject().value(QStringLiteral("expression")).toString(), QStringLiteral("x^2"));
    QCOMPARE(rows.first().toObject().value(QStringLiteral("visible")), QJsonValue(false));
}

void TestPlotsUi::plots_keep_curves_when_another_pane_gets_focus()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString oldDefinitions = guard.settings->startupUserDefinitions;
    const auto restoreDefinitions = qScopeGuard([&]() {
        guard.settings->startupUserDefinitions = oldDefinitions;
        GlobalSymbols::instance().clearUserDefinitionRegistry();
    });
    guard.settings->autoCalc = false;
    guard.settings->startupUserDefinitions = QStringLiteral("globalshift=3");
    UserDefinitions::saveFrom(guard.settings);
    MainWindow window(false);
    window.resize(1000, 620);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* first = window.findChild<Editor*>();
    QVERIFY(first);
    window.splitActivePane(Qt::Horizontal, true);
    auto otherEditors = window.findChildren<Editor*>();
    QVERIFY(otherEditors.removeOne(first));
    QCOMPARE(otherEditors.size(), 1);
    auto* second = otherEditors.first();

    QTest::mouseClick(first->viewport(), Qt::LeftButton);
    first->setText(QStringLiteral("a=5"));
    QTest::keyClick(first, Qt::Key_Return);
    window.setPlotsDockVisible(true);
    auto* canvas = window.findChild<PlotCanvas*>();
    auto* input = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    input->setText(QStringLiteral("x+globalshift"));
    QTRY_VERIFY(plotHasCurveAt(canvas, 3));

    QTest::mouseClick(second->viewport(), Qt::LeftButton);
    QTRY_VERIFY(focusIsWithin(second));
    QVERIFY(plotHasCurveAt(canvas, 3));
    QTest::qWait(150);
    QVERIFY(plotHasCurveAt(canvas, 3));
    QVERIFY(input->accessibleDescription().isEmpty());

    // The plot follows the second session, which has the same globals.
    second->setText(QStringLiteral("a=8"));
    QTest::keyClick(second, Qt::Key_Return);
    QTRY_VERIFY(plotHasCurveAt(canvas, 3));
    input->setText(QStringLiteral("x+a"));
    QTRY_VERIFY(input->accessibleDescription().contains(QStringLiteral("unknown")));
    QVERIFY(!plotHasCurveAt(canvas, 5));
    QVERIFY(!plotHasCurveAt(canvas, 8));
}

void TestPlotsUi::plots_apply_axis_range_only_when_valid()
{
    MainWindowStateGuard guard;
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("Plots"));
    QVERIFY(action);
    action->trigger();
    auto* canvas = window.findChild<PlotCanvas*>();
    auto* rangeButton = window.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas);
    QVERIFY(rangeButton);

    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        // Close the modal loop even if a check fails.
        const auto close = qScopeGuard([dialog]() {
            if (dialog->isVisible())
                dialog->reject();
        });
        auto* xMin = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"));
        auto* xMax = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"));
        auto* yMin = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMin"));
        auto* yMax = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMax"));
        auto* error = dialog->findChild<QLabel*>(QStringLiteral("plotRangeError"));
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(xMin && xMax && yMin && yMax);
        QVERIFY(error);
        QVERIFY(buttons);
        auto* ok = buttons->button(QDialogButtonBox::Ok);
        QVERIFY(ok);

        for (auto* field : {xMin, xMax, yMin, yMax}) {
            QCOMPARE(field->minimum(), -100.0);
            QCOMPARE(field->maximum(), 100.0);
        }
        xMin->stepUp();
        QCOMPARE(xMin->value(), -9.0);
        xMax->setValue(100);
        xMax->stepUp();
        QCOMPARE(xMax->value(), 100.0);
        QString aboveMaximum = QStringLiteral("101");
        int cursor = aboveMaximum.size();
        QCOMPARE(xMax->validate(aboveMaximum, cursor), QValidator::Invalid);
        yMin->setValue(-100);
        yMin->stepDown();
        QCOMPARE(yMin->value(), -100.0);

        xMin->setValue(20);
        xMax->setValue(10);
        ok->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(error->isVisible());
        QCOMPARE(canvas->range().xMin, -10.0);
        QVERIFY(error->text().startsWith(QStringLiteral("The X")));

        xMax->setValue(40);
        yMin->setValue(yMax->value());
        ok->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(error->text().startsWith(QStringLiteral("The Y")));

        yMin->setValue(-10.125);
        ok->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    rangeButton->click();
    QCOMPARE(canvas->range().xMin, 20.0);
    QCOMPARE(canvas->range().xMax, 40.0);
    QCOMPARE(canvas->range().yMin, -10.125);
    QCOMPARE(canvas->range().yMax, 10.0);

    const auto xAt = [canvas](double pixel) {
        const QRectF graph = canvas->graphRect();
        return canvas->range().xMin + canvas->range().width() * (pixel - graph.left()) / graph.width();
    };
    const auto yAt = [canvas](double pixel) {
        const QRectF graph = canvas->graphRect();
        return canvas->range().yMin + canvas->range().height() * (graph.bottom() - pixel) / graph.height();
    };
    const QPointF mouse = canvas->graphRect().topLeft() + QPointF(12, 12);
    const double mouseX = xAt(mouse.x());
    QWheelEvent zoomX(mouse, canvas->mapToGlobal(mouse), {}, {120, 0}, Qt::NoButton,
                      Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &zoomX);
    QCOMPARE(canvas->range().width(), 16.0);
    QVERIFY(qAbs(xAt(mouse.x()) - mouseX) < 1e-9);
    QCOMPARE(canvas->range().yMin, -10.125);
    QCOMPARE(canvas->range().yMax, 10.0);

    const QRectF graph = canvas->graphRect();
    const QPointF labels(graph.right() - 12, graph.bottom() + 2);
    const double labelsX = xAt(labels.x());
    QWheelEvent zoomLabels(labels, canvas->mapToGlobal(labels), {}, {0, 120}, Qt::NoButton,
                           Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &zoomLabels);
    QCOMPARE(canvas->range().width(), 12.8);
    QVERIFY(qAbs(xAt(labels.x()) - labelsX) < 1e-9);
    QCOMPARE(canvas->range().yMin, -10.125);
    QCOMPARE(canvas->range().yMax, 10.0);

    const QPointF corner = canvas->graphRect().bottomRight() - QPointF(20, 20);
    const QPointF cornerValue(xAt(corner.x()), yAt(corner.y()));
    QWheelEvent zoomBoth(corner, canvas->mapToGlobal(corner), {}, {0, 120}, Qt::NoButton,
                         Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &zoomBoth);
    QVERIFY(qAbs(xAt(corner.x()) - cornerValue.x()) < 1e-9);
    QVERIFY(qAbs(yAt(corner.y()) - cornerValue.y()) < 1e-9);
    QCOMPARE(canvas->range().height(), 20.125 * 0.8);

    const double originalMargin = canvas->graphRect().left();
    canvas->setRange({-10, 10, -1.123456789, 1.123456789});
    QVERIFY(canvas->graphRect().left() < originalMargin + 24);

    auto* grid = window.findChild<QComboBox*>(QStringLiteral("plotGrid"));
    QVERIFY(grid);
    QCOMPARE(grid->count(), 2);
    QCOMPARE(grid->currentData().toInt(), int(Settings::PlotsGridNone));
    const QImage withoutGrid = canvas->grab().toImage();
    grid->setCurrentIndex(grid->findData(int(Settings::PlotsGridCartesian)));
    QVERIFY(canvas->grab().toImage() != withoutGrid);
    QCOMPARE(guard.settings->plotsGrid, Settings::PlotsGridCartesian);
    grid->setCurrentIndex(grid->findData(int(Settings::PlotsGridNone)));
    QCOMPARE(canvas->grab().toImage(), withoutGrid);
    QCOMPARE(guard.settings->plotsGrid, Settings::PlotsGridNone);

    const PlotRange narrow{-2.25e-20, PlotRange::MinimumAxisSpan, -0.01, 0.01};
    canvas->setRange(narrow);
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() { dialog->reject(); });
        auto* xMin = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"));
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(xMin && buttons);
        QCOMPARE(xMin->value(), narrow.xMin);
        buttons->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    rangeButton->click();
    QVERIFY(canvas->range() == narrow);
}

void TestPlotsUi::plots_keep_dense_curve_on_reactivation()
{
    MainWindowStateGuard guard;
    guard.settings->autoCalc = false;
    MainWindow window;
    window.resize(980, 740);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QMetaObject::invokeMethod(&window, "setAngleModeRadian"));
    QVERIFY(QMetaObject::invokeMethod(&window, "setPlotsDockVisible", Q_ARG(bool, true)));

    auto* expression = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = window.findChild<PlotCanvas*>();
    QVERIFY(expression && canvas);
    canvas->setRange({-100, 100, -0.85, 0.9});
    const QImage emptyPlot = canvas->grab().toImage();
    expression->setText(QStringLiteral("sin(sin(sin(125*x)))"));
    expression->setFocus();
    QTRY_VERIFY(canvas->grab().toImage() != emptyPlot);
    QTest::qWait(400); // Let the initial window focus and dock layout settle.
    const QImage original = canvas->grab().toImage();
    const PlotRange range = canvas->range();

    QEvent deactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(&window, &deactivate);
    QEvent activate(QEvent::WindowActivate);
    QCoreApplication::sendEvent(&window, &activate);
    // Activation must leave the existing curve on screen while the window settles.
    QCOMPARE(canvas->grab().toImage(), original);
    QTest::qWait(400); // Include the delayed activation focus restores.
    QCOMPARE(canvas->grab().toImage(), original);
    QCOMPARE(canvas->range().xMin, range.xMin);
    QCOMPARE(canvas->range().xMax, range.xMax);
    QCOMPARE(canvas->range().yMin, range.yMin);
    QCOMPARE(canvas->range().yMax, range.yMax);
}

void TestPlotsUi::plots_keep_poles_stable_when_panning()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{
        {QStringLiteral("expression"), QStringLiteral("sin(sin(sin(x)))^(cos pi)")},
        {QStringLiteral("visible"), true}
    }}, {});
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto hasCurveNear = [canvas](double x, double y) { return plotHasCurveNear(canvas, x, y); };

    const double otherPole = 10 * std::acos(-1.0);
    canvas->setRange({-56, 45, -100, 100});
    QTRY_VERIFY(hasCurveNear(0, 80));
    QVERIFY(hasCurveNear(0, -80));
    QVERIFY(hasCurveNear(otherPole, 80));
    QVERIFY(hasCurveNear(otherPole, -80));

    canvas->setRange({-55.875, 45.125, -100, 100});
    // Wait for the new samples so the assertions cover the recalculated curve.
    QTest::qWait(750);
    QVERIFY(hasCurveNear(0, 80));
    QVERIFY(hasCurveNear(0, -80));
    QVERIFY(hasCurveNear(otherPole, 80));
    QVERIFY(hasCurveNear(otherPole, -80));
}

void TestPlotsUi::plots_draw_jumps_without_vertical_lines()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{
        {QStringLiteral("expression"), QStringLiteral("floor(x)")},
        {QStringLiteral("visible"), true}
    }}, {});
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    const auto hasCurveNear = [canvas](double x, double y) { return plotHasCurveNear(canvas, x, y); };

    // The steps meet the grid points at whole numbers, where one side has the value.
    canvas->setRange({-0.75, 3.25, -1.5, 4.5});
    QTRY_VERIFY(hasCurveNear(0.5, 0) && hasCurveNear(1.5, 1) && hasCurveNear(2.5, 2));
    QTest::qWait(750);
    QVERIFY(hasCurveNear(0.5, 0) && hasCurveNear(1.5, 1) && hasCurveNear(2.5, 2));
    QVERIFY(!hasCurveNear(1, 0.5));
    QVERIFY(!hasCurveNear(2, 1.5));

    input->setText(QStringLiteral("ceil(x)"));
    QTRY_VERIFY(hasCurveNear(0.5, 1) && hasCurveNear(1.5, 2) && !hasCurveNear(1.5, 1));
    QTest::qWait(750);
    QVERIFY(hasCurveNear(0.5, 1) && hasCurveNear(1.5, 2));
    QVERIFY(!hasCurveNear(1, 1.5));
    QVERIFY(!hasCurveNear(2, 2.5));

    // A jump between grid points, after a slope.
    input->setText(QStringLiteral("frac(x+0.3)"));
    QTRY_VERIFY(hasCurveNear(0.2, 0.5) && hasCurveNear(1.2, 0.5) && !hasCurveNear(1.5, 2));
    QTest::qWait(750);
    QVERIFY(hasCurveNear(0.2, 0.5) && hasCurveNear(1.2, 0.5));
    QVERIFY(!hasCurveNear(0.7, 0.5));
    QVERIFY(!hasCurveNear(1.7, 0.5));

    // Very steep continuous curves stay joined, even with a vertical tangent.
    input->setText(QStringLiteral("cbrt(x)"));
    canvas->setRange({-0.01, 0.01, -0.01, 0.01});
    QTRY_VERIFY(hasCurveNear(0, 0.006) && hasCurveNear(0, -0.006));
    QTest::qWait(750);
    QVERIFY(hasCurveNear(0, 0.006) && hasCurveNear(0, -0.006));
    QVERIFY(hasCurveNear(0, 0.001));
    QVERIFY(hasCurveNear(0, 0));
    QVERIFY(hasCurveNear(0, -0.001));
}

void TestPlotsUi::plots_extend_pole_branches_to_the_edges()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{
        {QStringLiteral("expression"), QStringLiteral("tan(x)")},
        {QStringLiteral("visible"), true}
    }}, QJsonObject{{QStringLiteral("range"), QJsonObject{
        {QStringLiteral("xMin"), -1}, {QStringLiteral("xMax"), 4},
        {QStringLiteral("yMin"), -10}, {QStringLiteral("yMax"), 10}
    }}});
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);

    // Both branches reach the edges, and no line joins them across the pole.
    const auto branchesNearPole = [&]() {
        return plotHasCurveNear(canvas, pi / 2 - std::atan(1 / 9.5), 9.5)
            && plotHasCurveNear(canvas, pi / 2 + std::atan(1 / 9.5), -9.5);
    };
    QTRY_VERIFY(branchesNearPole());
    QTest::qWait(750); // Wait for the full pass, which replaces the preview.
    QVERIFY(branchesNearPole());
    QVERIFY(!plotHasCurveNear(canvas, pi / 2, 0));

    // With poles a few pixels apart, each branch still reaches the edge on
    // its side of the pole.
    const auto branchesReachEdges = [&]() {
        const PlotRange range = canvas->range();
        const QImage image = canvas->grab().toImage();
        const double margin = range.height() * 0.03;
        for (double pole = std::ceil((range.xMin - pi / 2) / pi) * pi + pi / 2; pole < range.xMax; pole += pi) {
            if (!plotImageHasCurveNear(canvas, image, pole, range.yMax - margin)
                || !plotImageHasCurveNear(canvas, image, pole, range.yMin + margin)) {
                return false;
            }
        }
        return true;
    };
    canvas->setRange({-100, 100, -100, 100});
    QTRY_VERIFY(branchesReachEdges());
    QTest::qWait(750);
    QVERIFY(branchesReachEdges());

    // Sampling follows the Y range...
    canvas->setRange({-100, 100, -40, 160});
    QTRY_VERIFY(branchesReachEdges());
    QTest::qWait(750);
    QVERIFY(branchesReachEdges());

    // ...and the size of the chart.
    plots.resize(420, 520);
    QTRY_VERIFY(branchesReachEdges());
    QTest::qWait(750);
    QVERIFY(branchesReachEdges());
}

void TestPlotsUi::plots_clip_steep_lines_at_the_edges()
{
    MainWindowStateGuard guard;
    PlotCanvas canvas(nullptr);
    canvas.resize(640, 480);
    canvas.setRange({-10, 10, -10, 10});
    // A line to a value far past the top keeps its direction up to the edge
    // of the chart, where it is nearly vertical.
    canvas.setCurves({{0, {QPointF(-9, -9), QPointF(9, 1e300)}}}, -1);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    QVERIFY(plotHasCurveNear(&canvas, -9, -5));
    QVERIFY(plotHasCurveNear(&canvas, -9, 9));
    QVERIFY(!plotHasCurveNear(&canvas, -8.5, 9));

    // The same holds for values past the double range on the way down.
    canvas.setCurves({{0, {QPointF(-9, 9), QPointF(9, -std::numeric_limits<double>::max())}}}, -1);
    QVERIFY(plotHasCurveNear(&canvas, -9, -9));
    QVERIFY(!plotHasCurveNear(&canvas, -8.5, -9));
}

void TestPlotsUi::plots_reuse_samples_only_for_the_same_settings()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{
        {QStringLiteral("expression"), QStringLiteral("sin(x)")},
        {QStringLiteral("visible"), true}
    }}, QJsonObject{{QStringLiteral("range"), QJsonObject{
        {QStringLiteral("xMin"), -4}, {QStringLiteral("xMax"), 4},
        {QStringLiteral("yMin"), -1.5}, {QStringLiteral("yMax"), 1.5}
    }}});
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto hasCurveNear = [canvas](double x, double y) { return plotHasCurveNear(canvas, x, y); };

    const double pi = std::acos(-1.0);
    QTRY_VERIFY(hasCurveNear(pi / 2, 1));
    QVERIFY(hasCurveNear(-pi / 2, -1));

    // Views that share samples with earlier views still show the whole curve.
    canvas->setRange({-1, 7, -1.5, 1.5});
    QTRY_VERIFY(hasCurveNear(3 * pi / 2, -1));
    QVERIFY(hasCurveNear(pi / 2, 1));
    canvas->setRange({-4, 4, -1.5, 1.5});
    QTRY_VERIFY(hasCurveNear(-pi / 2, -1));
    QVERIFY(hasCurveNear(pi / 2, 1));

    // A new angle unit gives new values at the same X positions.
    plots.setEvaluator(&evaluator, 'd');
    QTRY_VERIFY(hasCurveNear(pi / 2, std::sin(pi / 2 * pi / 180)));
    QVERIFY(!hasCurveNear(pi / 2, 1));
    plots.setEvaluator(&evaluator, 'r');
    QTRY_VERIFY(hasCurveNear(pi / 2, 1));
    QVERIFY(!hasCurveNear(pi / 2, std::sin(pi / 2 * pi / 180)));
}

void TestPlotsUi::plots_preview_only_curves_the_rough_grid_follows()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // Every sample of the rough grid in this view falls on a zero of the
    // curve, while the full grid follows its waves.
    plots.restoreState(QJsonArray{QJsonObject{
        {QStringLiteral("expression"), QStringLiteral("sin(2*pi*x)")},
        {QStringLiteral("visible"), true}
    }}, QJsonObject{{QStringLiteral("range"), QJsonObject{
        {QStringLiteral("xMin"), -100}, {QStringLiteral("xMax"), 100},
        {QStringLiteral("yMin"), -1.5}, {QStringLiteral("yMax"), 1.5}
    }}});
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    plots.setEvaluator(&evaluator, 'r');

    const QList<double> positions{-60.3, -20.7, 20.7, 60.3};
    const auto curveAtAll = [&](double y) {
        return std::all_of(positions.cbegin(), positions.cend(),
                           [&](double x) { return plotHasCurveNear(canvas, x, y); });
    };
    QElapsedTimer timer;
    timer.start();
    bool waves = false;
    while (!waves && timer.elapsed() < 5000) {
        QTest::qWait(1);
        waves = curveAtAll(0.7);
        // A preview from the rough grid alone would be a flat line.
        QVERIFY(waves || !curveAtAll(0));
    }
    QVERIFY(waves);
}

void TestPlotsUi::plots_show_focus_frame_only_for_keyboard_focus()
{
    QWidget host;
    auto* layout = new QVBoxLayout(&host);
    auto* button = new QPushButton(QStringLiteral("Next"), &host);
    auto* canvas = new PlotCanvas(&host);
    layout->addWidget(button);
    layout->addWidget(canvas);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));
    button->setFocus();
    const QImage unfocused = canvas->grab().toImage();

    QWidget::setTabOrder(button, canvas);
    QTest::keyClick(button, Qt::Key_Tab);
    QTRY_VERIFY(canvas->hasFocus());
    QVERIFY(canvas->grab().toImage() != unfocused);

    QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->graphRect().center().toPoint());
    QCOMPARE(canvas->grab().toImage(), unfocused);
}

void TestPlotsUi::plots_accept_keyboard_on_focus()
{
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(UiTestFixture::activateWindow(&window));
    window.setPlotsDockVisible(true);
    auto* canvas = window.findChild<PlotCanvas*>();
    auto* editor = window.findChild<Editor*>();
    QVERIFY(canvas && editor);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QTest::keyClick(editor, Qt::Key_F6);
    QTRY_VERIFY(canvas->hasFocus());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Right);
    QCOMPARE(canvas->range().xMin, -8.0);

    editor->setFocus();
    QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->graphRect().center().toPoint());
    QTest::qWait(70);
    QVERIFY(canvas->hasFocus());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Plus);
    QCOMPARE(canvas->range().width(), 16.0);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Minus);
    QCOMPARE(canvas->range().width(), 20.0);
}

void TestPlotsUi::plots_tooltip_uses_tooltip_appearance()
{
    MainWindowStateGuard guard;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.setPlotsDockVisible(true);
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
    QVERIFY(dock);
    auto* canvas = dock->findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const QPoint point = canvas->graphRect().center().toPoint();
    QHelpEvent help(QEvent::ToolTip, point, canvas->mapToGlobal(point));
    QCoreApplication::sendEvent(canvas, &help);
    auto* popup = canvas->findChild<QFrame*>(QStringLiteral("plotToolTip"));
    auto* label = canvas->findChild<QLabel*>(QStringLiteral("plotToolTipLabel"));
    QVERIFY(popup && popup->isVisible() && label);
    QVERIFY(label->text().contains(QLatin1Char('\n')));
    const auto surfaces = ThemeAppearance::generatedSurfaceColors(guard.settings);
    QCOMPARE(popup->palette().color(QPalette::Window).rgba(),
             ThemeAppearance::popupToolTipTheme(surfaces).background.rgba());

    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(canvas, &leave);
    QVERIFY(!popup->isVisible());

    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    DockAppearance::applyDockAppearance(&window, dock, surfaces);
    QCoreApplication::sendEvent(canvas, &help);
    QVERIFY(popup->isVisible());
    QCOMPARE(popup->palette().color(QPalette::Inactive, QPalette::Window).rgba(),
             ToolTipStyleUtils::nativeToolTipPalette().color(QPalette::Inactive, QPalette::Window).rgba());
}

void TestPlotsUi::plots_keyboard_zoom_keeps_center()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(500, 300);
    // Zooming in makes the Y labels wider, which moves the graph's left edge.
    canvas.setRange({2, 6, 95, 99});
    const double margin = canvas.graphRect().left();
    bool marginChanged = false;
    const auto checkCenter = [&] {
        marginChanged = marginChanged || canvas.graphRect().left() != margin;
        QVERIFY(qAbs((canvas.range().xMin + canvas.range().xMax) / 2 - 4) < 1e-9);
        QVERIFY(qAbs((canvas.range().yMin + canvas.range().yMax) / 2 - 97) < 1e-9);
    };
    for (int i = 0; i < 12; ++i) {
        QTest::keyClick(&canvas, Qt::Key_Plus);
        checkCenter();
        if (QTest::currentTestFailed())
            return;
    }
    QVERIFY(marginChanged);
    for (int i = 0; i < 12; ++i) {
        QTest::keyClick(&canvas, Qt::Key_Minus);
        checkCenter();
        if (QTest::currentTestFailed())
            return;
    }
    QVERIFY(qAbs(canvas.range().width() - 4) < 1e-9);
}

void TestPlotsUi::plots_limit_navigation()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(500, 300);
    const auto scroll = [&canvas](int amount, Qt::KeyboardModifiers modifiers) {
        const QPointF center = canvas.graphRect().center();
        QWheelEvent event(center, canvas.mapToGlobal(center), {}, {0, amount},
                          Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&canvas, &event);
    };

    scroll(-4800, Qt::ShiftModifier);
    QCOMPARE(canvas.range().xMin, -100.0);
    QCOMPARE(canvas.range().xMax, 100.0);
    QCOMPARE(canvas.range().yMin, -10.0);
    QCOMPARE(canvas.range().yMax, 10.0);
    scroll(-4800, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, -100.0);
    QCOMPARE(canvas.range().yMax, 100.0);

    canvas.setRange({});
    scroll(12000, Qt::ShiftModifier);
    QCOMPARE(canvas.range().xMin, -0.01);
    QCOMPARE(canvas.range().xMax, 0.01);
    QCOMPARE(canvas.range().height(), 20.0);
    scroll(12000, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, -0.01);
    QCOMPARE(canvas.range().yMax, 0.01);
    const PlotRange minimumRange = canvas.range();
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY(canvas.range() == minimumRange);
    QTest::keyClick(&canvas, Qt::Key_Minus);
    QVERIFY(canvas.range().width() > minimumRange.width());

    canvas.setRange({90, 100, -100, -90});
    QTest::keyClick(&canvas, Qt::Key_Right);
    QTest::keyClick(&canvas, Qt::Key_Down);
    QCOMPARE(canvas.range().xMin, 90.0);
    QCOMPARE(canvas.range().xMax, 100.0);
    QCOMPARE(canvas.range().yMin, -100.0);
    QCOMPARE(canvas.range().yMax, -90.0);

    canvas.setRange({-10, 10, -20, 90});
    canvas.setRange({-10, 10, -20, 10000});
    QCOMPARE(canvas.range().yMin, -20.0);
    QCOMPARE(canvas.range().yMax, 90.0);
    scroll(-4800, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, -100.0);
    QCOMPARE(canvas.range().yMax, 100.0);
    QCOMPARE(canvas.range().xMin, -10.0);
    QCOMPARE(canvas.range().xMax, 10.0);

    canvas.restoreViewState(QJsonObject{
        {QStringLiteral("range"), QJsonObject{{QStringLiteral("xMin"), -200},
            {QStringLiteral("xMax"), 400}, {QStringLiteral("yMin"), -10}, {QStringLiteral("yMax"), 10}}},
        {QStringLiteral("limits"), QJsonObject{{QStringLiteral("xMin"), -1000},
            {QStringLiteral("xMax"), 1000}, {QStringLiteral("yMin"), -1000}, {QStringLiteral("yMax"), 1000}}}
    });
    QCOMPARE(canvas.range().xMin, -100.0);
    QCOMPARE(canvas.range().xMax, 100.0);

    canvas.setRange({});
    scroll(-4800, Qt::NoModifier);
    QCOMPARE(canvas.range().yMax, 100.0);
}

void TestPlotsUi::plots_clear_highlight_when_expression_loses_focus()
{
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.resize(600, 450);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* add = plots.findChild<QPushButton*>(QStringLiteral("plotAddExpression"));
    auto* grid = plots.findChild<QComboBox*>(QStringLiteral("plotGrid"));
    QVERIFY(canvas && add && grid);
    add->click();
    const auto expressions = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(expressions.size(), 2);

    grid->setFocus();
    QTRY_VERIFY(grid->hasFocus());
    const QImage empty = canvas->grab().toImage();
    expressions.first()->setText(QStringLiteral("1"));
    expressions.last()->setText(QStringLiteral("-1"));
    QTRY_VERIFY(canvas->grab().toImage() != empty);
    QTest::qWait(100);
    const QImage idle = canvas->grab().toImage();
    expressions.first()->setFocus();
    QTRY_VERIFY(expressions.first()->hasFocus());
    QVERIFY(canvas->grab().toImage() != idle);

    grid->setFocus();
    QTRY_VERIFY(grid->hasFocus());
    QCOMPARE(canvas->grab().toImage(), idle);
}

void TestPlotsUi::plots_support_requested_functions()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(500, 300);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    canvas->setRange({0.25, 0.75, -1, 5});
    const QImage empty = canvas->grab().toImage();
    const QStringList functions = QStringLiteral(
        "abs cbrt ceil floor frac int sgn sqrt exp ln log10 log2 sin cos tan cot sec csc "
        "arcsin arccos arctan erf erfc erfi gamma lngamma round roundeven trunc").split(QLatin1Char(' '));
    QStringList allowedExpressions;
    for (const QString& name : functions)
        allowedExpressions.append(name + QStringLiteral("(x)"));
    allowedExpressions << QStringLiteral("SIN x") << QStringLiteral("abs(sin(x))")
                       << QString(UnicodeChars::SquareRoot) + QStringLiteral("(x)");
    for (const QString& expression : allowedExpressions) {
        input->setText(expression);
        QCOMPARE(canvas->grab().toImage(), empty);
        QTRY_VERIFY2(canvas->grab().toImage() != empty, qPrintable(expression));
        QVERIFY(input->accessibleDescription().isEmpty());
    }

    const QList<std::pair<QString, QString>> rejectedExpressions{
        {QStringLiteral("sum(0;1;n)"), QStringLiteral("sum")},
        {QStringLiteral("abs(PROD(1;2;n))"), QStringLiteral("prod")},
        {QStringLiteral("sinh x"), QStringLiteral("sinh")},
        {QStringLiteral("rand()"), QStringLiteral("rand")},
        {QStringLiteral("diff(x^2;x)"), QStringLiteral("diff")},
    };
    for (const auto& [expression, name] : rejectedExpressions) {
        input->setText(expression);
        QTRY_VERIFY2(input->accessibleDescription().contains(QStringLiteral("Function %1").arg(name)),
                     qPrintable(expression + QStringLiteral(" → ") + input->accessibleDescription()));
        QCOMPARE(canvas->grab().toImage(), empty);
    }
}

void TestPlotsUi::plots_complete_supported_functions_only()
{
    MainWindowStateGuard guard;
    guard.settings->autoCompletion = true;
    guard.settings->autoCompletionBuiltInFunctions = true;
    guard.settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.setPlotsDockVisible(true);
    auto* input = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    auto* completion = input->findChild<QCompleter*>();
    QVERIFY(completion);
    input->setFocus();

    QTest::keyClicks(input, QStringLiteral("2+ER"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QStringList choices;
    const auto* model = completion->completionModel();
    const int column = completion->completionColumn();
    for (int row = 0; row < model->rowCount(); ++row) {
        choices.append(model->index(row, column).data().toString());
        QCOMPARE(model->index(row, 0).data().toString(), QStringLiteral("f"));
        QVERIFY(!model->index(row, 2).data().toString().isEmpty());
    }
    const auto theme = ThemeAppearance::completionPopupTheme(
        ThemeAppearance::generatedSurfaceColors(guard.settings), false);
    const QPalette palette = completion->popup()->palette();
    QCOMPARE(palette.color(QPalette::Base).rgba(), theme.background.rgba());
    QCOMPARE(palette.color(QPalette::Highlight).rgba(), theme.selectedRow.rgba());
    QVERIFY(completion->popup()->styleSheet().contains(theme.outline.name()));
    const auto* popup = completion->popup();
    const QRect marker = popup->visualRect(model->index(0, 0));
    const QImage rendered = popup->viewport()->grab().toImage();
    const QPointF selectedBackground(marker.left() + 3, marker.center().y());
    QCOMPARE(rendered.pixelColor((selectedBackground * rendered.devicePixelRatio()).toPoint()).rgba(),
             theme.selectedRow.rgba());
    QCOMPARE(choices, QStringList({QStringLiteral("erf"), QStringLiteral("erfc"), QStringLiteral("erfi")}));
    QTest::keyClick(completion->popup(), Qt::Key_Down);
    QCOMPARE(completion->popup()->currentIndex().siblingAtColumn(column).data().toString(), QStringLiteral("erfc"));
    QTest::keyClick(completion->popup(), Qt::Key_Tab);
    QCOMPARE(input->text(), QStringLiteral("2+erfc()"));
    QCOMPARE(input->cursorPosition(), 7);

    input->clear();
    QTest::keyClicks(input, QStringLiteral("hyp"));
    QVERIFY(!completion->popup()->isVisible());
    input->setText(QStringLiteral("2+s(x)"));
    input->setCursorPosition(3);
    QTest::keyClicks(input, QStringLiteral("i"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QTest::keyClick(completion->popup(), Qt::Key_Return);
    QCOMPARE(input->text(), QStringLiteral("2+sin(x)"));
    QCOMPARE(input->cursorPosition(), 6);

    guard.settings->dockAppearance = Settings::DockAppearanceSystem;
    input->clear();
    QTest::keyClicks(input, QStringLiteral("er"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QVERIFY(completion->popup()->styleSheet().isEmpty());
    QTest::keyClick(completion->popup(), Qt::Key_Escape);
    QVERIFY(!completion->popup()->isVisible());
}

void TestPlotsUi::plots_use_editor_power_entry_and_show_focus()
{
    MainWindowStateGuard guard;
    guard.settings->automaticInputAdjustments = true;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(input && canvas);

    canvas->setFocus();
    const QImage withoutFocus = input->grab().toImage();
    QTest::mouseClick(input, Qt::LeftButton);
    QTRY_VERIFY(input->hasFocus());
    const QImage withFocus = input->grab().toImage();
    // Check an edge of the field, away from the blinking caret.
    const QPoint edge(qRound(withFocus.width() / 2.0), qRound(withFocus.devicePixelRatio()));
    QVERIFY(withFocus.pixel(edge) != withoutFocus.pixel(edge));

    QTest::keyClicks(input, QStringLiteral("x^-23"));
    QCOMPARE(input->text(), QStringLiteral("x") + MathDsl::PowNeg + MathDsl::Pow2 + MathDsl::Pow3);
    QTest::keyClicks(input, QStringLiteral(".5"));
    QCOMPARE(input->text(), QStringLiteral("x^(-23.5)"));

    input->setText(QStringLiteral("x"));
    QInputMethodEvent preedit(QStringLiteral("^"), {});
    QApplication::sendEvent(input, &preedit);
    QInputMethodEvent commit;
    commit.setCommitString(QStringLiteral("2"));
    QApplication::sendEvent(input, &commit);
    QCOMPARE(input->text(), QStringLiteral("x") + MathDsl::Pow2);

    input->setText(QStringLiteral("x"));
    QKeyEvent deadCaret(QEvent::KeyPress, Qt::Key_Dead_Circumflex, Qt::NoModifier);
    QApplication::sendEvent(input, &deadCaret);
    QTest::keyClicks(input, QStringLiteral("2"));
    QCOMPARE(input->text(), QStringLiteral("x") + MathDsl::Pow2);

    input->clear();
    QTest::keyClicks(input, QStringLiteral("x*2-1"));
    const QString normalized = QStringLiteral("x") + MathDsl::MulCrossOp + QLatin1Char('2')
        + MathDsl::SubOp + QLatin1Char('1');
    QCOMPARE(input->text(), normalized);
    input->clear();
    QTest::keyClicks(input, QStringLiteral("x**2"));
    QCOMPARE(input->text(), QStringLiteral("x") + MathDsl::Pow2);

    QInputMethodEvent operators;
    operators.setCommitString(QStringLiteral("*2-1"));
    input->setText(QStringLiteral("x"));
    QApplication::sendEvent(input, &operators);
    QCOMPARE(input->text(), normalized);
    input->setText(QStringLiteral("x ?"));
    QApplication::sendEvent(input, &operators);
    QCOMPARE(input->text(), QStringLiteral("x ?*2-1"));

    guard.settings->automaticInputAdjustments = false;
    input->clear();
    QTest::keyClicks(input, QStringLiteral("x^2*3-1"));
    QCOMPARE(input->text(), QStringLiteral("x^2*3-1"));
    input->setText(QStringLiteral("x"));
    QApplication::sendEvent(input, &operators);
    QCOMPARE(input->text(), QStringLiteral("x*2-1"));
}

void TestPlotsUi::plots_keep_errors_visible_while_typing()
{
    MainWindowStateGuard guard;
    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QMetaObject::invokeMethod(&window, "setPlotsDockVisible", Q_ARG(bool, true)));

    auto* expression = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = window.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    auto* canvas = window.findChild<PlotCanvas*>();
    QVERIFY(expression && error && canvas);

    QCoreApplication::processEvents();
    const QRect chartGeometry = canvas->geometry();
    expression->setText(QStringLiteral("unknownplotname"));
    QTRY_VERIFY(!error->text().isEmpty());
    QVERIFY(error->text().contains(QStringLiteral("unknown function or variable")));
    QCOMPARE(canvas->geometry(), chartGeometry);

    expression->setCursorPosition(expression->text().size());
    QTest::keyClicks(expression, QStringLiteral("s"));
    QVERIFY(error->isVisible());
    QTRY_VERIFY(error->text().contains(QStringLiteral("unknownplotnames")));
    QCOMPARE(canvas->geometry(), chartGeometry);

    expression->setText(QStringLiteral("x"));
    QTRY_VERIFY(error->text().isEmpty());
    QCOMPARE(canvas->geometry(), chartGeometry);
}

void TestPlotsUi::plots_follow_platform_color_mode()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
    QSKIP("Qt cannot override the platform color mode.", );
#else
    if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
        QSKIP("This check uses the native macOS color mode.", );
    MainWindowStateGuard guard;
    guard.settings->dockAppearance = Settings::DockAppearanceSystem;
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("Plots"));
    QVERIFY(action);
    action->trigger();
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
    QVERIFY(dock);
    auto* canvas = dock->findChild<PlotCanvas*>();
    auto* button = dock->findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    auto* scrollBar = dock->findChild<QScrollBar*>();
    QVERIFY(canvas);
    QVERIFY(button);
    QVERIFY(scrollBar);
    const auto setMode = [&](Settings::SystemColorMode mode) {
        QAction choice;
        choice.setData(mode);
        return QMetaObject::invokeMethod(&window, "setSystemColorMode", Q_ARG(QAction*, &choice));
    };
    const auto originalMode = guard.settings->systemColorMode;
    const auto restoreMode = qScopeGuard([&]() { setMode(originalMode); });
    const auto luminance = [](const QColor& color) {
        const auto channel = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF())
            + 0.0722 * channel(color.blueF());
    };
    for (const auto mode : {Settings::SystemColorModeLight, Settings::SystemColorModeDark}) {
        QVERIFY(setMode(mode));
        const bool dark = mode == Settings::SystemColorModeDark;
        QTRY_COMPARE(canvas->palette().color(QPalette::Base).lightness() < 128, dark);
        QTRY_COMPARE(dock->widget()->palette().color(QPalette::Window).lightness() < 128, dark);
        QTRY_COMPARE(button->palette().color(QPalette::Button).lightness() < 128, dark);
        QTRY_COMPARE(scrollBar->palette().color(QPalette::Window).lightness() < 128, dark);
        const double background = luminance(canvas->palette().color(QPalette::Base));
        QSet<QRgb> colors;
        for (int i = 0; i < 12; ++i) {
            const QPen pen = PlotCanvas::curvePen(i, canvas->palette());
            const double ink = luminance(pen.color());
            QVERIFY((qMax(ink, background) + 0.05) / (qMin(ink, background) + 0.05) >= 3);
            QCOMPARE(pen.style(), Qt::SolidLine);
            colors.insert(pen.color().rgb());
        }
        QCOMPARE(colors.size(), 12);
    }
#endif
}

void TestPlotsUi::plots_restore_hidden_expressions_after_relaunch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const auto showPlots = [](MainWindow& window) {
        return QMetaObject::invokeMethod(&window, "setPlotsDockVisible", Q_ARG(bool, true));
    };

    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(showPlots(window));
        auto* dock = window.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
        QVERIFY(dock);
        auto* expression = dock->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
        auto* visible = dock->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
        auto* grid = dock->findChild<QComboBox*>(QStringLiteral("plotGrid"));
        auto* canvas = dock->findChild<PlotCanvas*>();
        QVERIFY(expression && visible && grid && canvas);
        canvas->setRange({-95, 85, -40, 35});
        QTest::keyClick(canvas, Qt::Key_Plus);
        expression->setText(QStringLiteral("sin(x)"));
        visible->setChecked(false);
        QCOMPARE(grid->currentData().toInt(), int(Settings::PlotsGridNone));
        grid->setCurrentIndex(grid->findData(int(Settings::PlotsGridCartesian)));
        dock->close();
        window.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QVERIFY(showPlots(restored));
    auto* dock = restored.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
    QVERIFY(dock);
    const auto expression = [&]() {
        return dock->findChild<QLineEdit*>(QStringLiteral("plotExpression"))->text();
    };
    QTRY_COMPARE(expression(), QStringLiteral("sin(x)"));
    QVERIFY(!dock->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"))->isChecked());
    QCOMPARE(dock->findChild<QComboBox*>(QStringLiteral("plotGrid"))->currentData().toInt(),
             int(Settings::PlotsGridCartesian));
    auto* canvas = dock->findChild<PlotCanvas*>();
    QVERIFY(canvas);
    QCOMPARE(canvas->range().xMin, -77.0);
    QCOMPARE(canvas->range().xMax, 67.0);
    QCOMPARE(canvas->range().yMin, -32.5);
    QCOMPARE(canvas->range().yMax, 27.5);
    QTest::keyClick(canvas, Qt::Key_Minus);
    QCOMPARE(canvas->range().xMin, -95.0);
    QCOMPARE(canvas->range().xMax, 85.0);
}

void TestPlotsUi::plots_render_saved_erfi_at_launch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString expressionText = QStringLiteral("erfi(1e-500000000*x)*1e500000000");
    {
        MainWindow source(false);
        source.show();
        QVERIFY(QTest::qWaitForWindowExposed(&source));
        QVERIFY(QMetaObject::invokeMethod(&source, "setPlotsDockVisible", Q_ARG(bool, true)));
        auto* input = source.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
        QVERIFY(input);
        input->setText(expressionText);
        source.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    auto* canvas = restored.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto hasCurveAtOrigin = [canvas]() {
        const QImage image = canvas->grab().toImage();
        const qreal scale = image.devicePixelRatio();
        const QPointF origin = canvas->graphRect().center() * scale;
        const QPoint center = origin.toPoint();
        const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const QColor pixel = image.pixelColor(center + QPoint(dx, dy));
                const int difference = qAbs(pixel.red() - pen.red()) + qAbs(pixel.green() - pen.green())
                    + qAbs(pixel.blue() - pen.blue());
                if (difference < 50)
                    return true;
            }
        }
        return false;
    };
    QTRY_VERIFY(hasCurveAtOrigin());
    const auto* input = restored.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    QCOMPARE(input->text(), expressionText);
}

void TestPlotsUi::plots_expression_list_grows_before_scrolling()
{
    MainWindowStateGuard guard;
    MainWindow window;
    window.resize(980, 740);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QMetaObject::invokeMethod(&window, "setPlotsDockVisible", Q_ARG(bool, true)));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("PlotsDock"));
    QVERIFY(dock);
    auto* group = dock->findChild<QGroupBox*>();
    auto* scroll = dock->findChild<QScrollArea*>();
    auto* add = dock->findChild<QPushButton*>(QStringLiteral("plotAddExpression"));
    QVERIFY(group && scroll && add);
    auto* first = group->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(first);
    first->setText(QStringLiteral("x"));

    for (int count = 2; count <= 5; ++count) {
        add->click();
        const auto rows = group->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
        QCOMPARE(rows.size(), count);
        QTRY_COMPARE(scroll->verticalScrollBar()->maximum(), 0);
        const auto inView = [scroll](QWidget* input) {
            return scroll->viewport()->rect().contains(
                QRect(input->mapTo(scroll->viewport(), QPoint()), input->size()));
        };
        QTRY_VERIFY(inView(first) && inView(rows.last()));
    }
    QCOMPARE(first->text(), QStringLiteral("x"));

    add->click();
    QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    const auto rows = group->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(rows.size(), 6);
    QTRY_VERIFY(scroll->viewport()->rect().contains(
        QRect(rows.last()->mapTo(scroll->viewport(), QPoint()), rows.last()->size())));
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestPlotsUi>(argc, argv);
}

#include "testplotsui.moc"
