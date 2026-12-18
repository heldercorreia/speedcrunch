// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/testgroups.h"
#include "tests/ui/mainwindowtesthelpers.h"
#include "base/mathdsl.h"
#include "core/session/sessionstore.h"
#include "base/unicodechars.h"
#include "gui/docks/dockappearance.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/theme/oklchutils.h"
#include "gui/plots/plotcanvas.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotpolargrid.h"
#include "gui/plots/plotpolarlabels.h"
#include "gui/plots/plotsampler.h"
#include "gui/plots/plotstrips.h"
#include "gui/plots/plotswidget.h"
#include "gui/text/scriptedtext.h"
#include "gui/theme/themeappearance.h"

#include <QDoubleSpinBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QTreeWidget>
#include <QClipboard>
#include <QCompleter>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QLineF>
#include <QTimer>
#include <QGroupBox>
#include <QInputMethodEvent>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QHelpEvent>
#include <QEnterEvent>
#include <QHoverEvent>
#include <QWheelEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMouseEvent>
#include <QSet>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTextLayout>
#include <QToolButton>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

using namespace MainWindowTestHelpers;

#ifdef Q_OS_MACOS
void* createDockTestAutoreleasePool();
void drainDockTestAutoreleasePool(void* pool);
#endif

namespace {

// Sampling can take much longer on a slow machine, such as a CI runner, and
// about four times longer with a Debug build. A wait ends as soon as sampling
// does.
constexpr int samplingWaitMs = 60000 * PlotSampler::timeScale;

// Most other waits also wait for sampling. The default wait of Qt suits an
// optimized build, so a Debug build waits that much longer.
constexpr int defaultWaitMs = 5000 * PlotSampler::timeScale;
#undef QTRY_VERIFY
#define QTRY_VERIFY(expr) QTRY_VERIFY_WITH_TIMEOUT(expr, defaultWaitMs)
#undef QTRY_VERIFY2
#define QTRY_VERIFY2(expr, messageExpression) QTRY_VERIFY2_WITH_TIMEOUT(expr, messageExpression, defaultWaitMs)
#undef QTRY_COMPARE
#define QTRY_COMPARE(expr, expected) QTRY_COMPARE_WITH_TIMEOUT(expr, expected, defaultWaitMs)

// Where a point in original coordinates lies on the graph, on the scales of
// the canvas.
QPointF plotPixel(PlotCanvas* canvas, double x, double y)
{
    const QRectF graph = canvas->graphRect();
    const PlotRange view = canvas->view();
    const PlotScales scales = canvas->scales();
    return {graph.left() + (PlotAxis::forward(scales.x, x) - view.xMin) / view.width() * graph.width(),
            graph.bottom() - (PlotAxis::forward(scales.y, y) - view.yMin) / view.height() * graph.height()};
}

QPointF plotCenter(const PlotRange& view)
{
    return {view.xMin + view.width() / 2, view.yMin + view.height() / 2};
}

bool hasEqualAxes(const PlotCanvas& canvas)
{
    const QRectF graph = canvas.graphRect();
    const PlotRange view = canvas.view();
    return !graph.isEmpty() && std::abs((graph.width() / graph.height()) / (view.width() / view.height()) - 1) < 1e-10;
}

void scrollPlot(PlotCanvas* canvas, const QPointF& point, int amount, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QWheelEvent event(point, canvas->mapToGlobal(point), {}, {0, amount}, Qt::NoButton, modifiers,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &event);
}

bool plotHasCurveAt(PlotCanvas* canvas, double y)
{
    const QRectF graph = canvas->graphRect();
    const QImage image = canvas->grab().toImage();
    const qreal scale = image.devicePixelRatio();
    const QPoint point(qRound(graph.center().x() * scale),
                       qRound(plotPixel(canvas, canvas->range().xMin, y).y() * scale));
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

bool plotImageHasCurveNear(PlotCanvas* canvas, const QImage& image, double x, double y, int style = 0,
                           int tolerance = 50)
{
    const QPointF position = plotPixel(canvas, x, y);
    const double scale = image.devicePixelRatio();
    const QPoint point(qRound(position.x() * scale), qRound(position.y() * scale));
    const QColor pen = PlotCanvas::curvePen(style, canvas->palette()).color();
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            const QColor pixel = image.pixelColor(point + QPoint(dx, dy));
            const int difference = qAbs(pixel.red() - pen.red()) + qAbs(pixel.green() - pen.green())
                + qAbs(pixel.blue() - pen.blue());
            if (difference < tolerance)
                return true;
        }
    }
    return false;
}

// How far the pixel at a point of the plot lies from the background toward
// the fill of an area, from 0 for none to 1 for the full fill.
double plotImageFillAt(PlotCanvas* canvas, const QImage& image, double x, double y, int dxPixels = 0)
{
    const QPointF position = plotPixel(canvas, x, y);
    const double scale = image.devicePixelRatio();
    const QPoint point(qRound(position.x() * scale) + dxPixels, qRound(position.y() * scale));
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor pixel = image.pixelColor(point);
    const auto distance = [](const QColor& a, const QColor& b) {
        return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue());
    };
    // The canvas fills areas with the pen color at 30 percent.
    const QColor fill = QColor::fromRgbF(0.7 * base.redF() + 0.3 * pen.redF(), 0.7 * base.greenF() + 0.3 * pen.greenF(),
                                         0.7 * base.blueF() + 0.3 * pen.blueF());
    return double(distance(pixel, base)) / qMax(1, distance(fill, base));
}

// The pixel of the image at a point of the plot.
QColor plotImageColorAt(PlotCanvas* canvas, const QImage& image, double x, double y)
{
    const QPointF pixel = plotPixel(canvas, x, y);
    const double scale = image.devicePixelRatio();
    return image.pixelColor(qRound(pixel.x() * scale), qRound(pixel.y() * scale));
}

bool colorsMatch(const QColor& a, const QColor& b, int tolerance = 40)
{
    return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) < tolerance;
}

// A color drawn over the background at an opacity.
QColor blended(const QColor& background, const QColor& color, double opacity)
{
    return QColor::fromRgbF((1 - opacity) * background.redF() + opacity * color.redF(),
                            (1 - opacity) * background.greenF() + opacity * color.greenF(),
                            (1 - opacity) * background.blueF() + opacity * color.blueF());
}

// The share of points along x = constant, from yFrom to yTo, where the
// pixel has the color.
double plotImageShareAlongX(PlotCanvas* canvas, const QImage& image, double x, double yFrom, double yTo,
                            const QColor& color)
{
    int matching = 0;
    constexpr int points = 200;
    const double scale = image.devicePixelRatio();
    for (int k = 0; k < points; ++k) {
        // A crisp line snaps to the pixels, so it can lie up to half a pixel
        // to either side of its place.
        const QPointF pixel = plotPixel(canvas, x, yFrom + (yTo - yFrom) * k / (points - 1)) * scale;
        const int row = qRound(pixel.y());
        matching += colorsMatch(image.pixelColor(qFloor(pixel.x()), row), color, 60)
            || colorsMatch(image.pixelColor(qCeil(pixel.x()), row), color, 60);
    }
    return double(matching) / points;
}

bool plotHasCurveNear(PlotCanvas* canvas, double x, double y)
{
    return plotImageHasCurveNear(canvas, canvas->grab().toImage(), x, y);
}

// A single point is a dot as wide as a curve. With one device pixel to a
// pixel, it can lie on a pixel corner, so that each pixel gets only most of
// its color.
bool plotHasDotNear(PlotCanvas* canvas, double x, double y)
{
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const int contrast = qAbs(pen.red() - base.red()) + qAbs(pen.green() - base.green())
        + qAbs(pen.blue() - base.blue());
    return plotImageHasCurveNear(canvas, canvas->grab().toImage(), x, y, 0, contrast / 2);
}

// A label of a logarithmic axis with its superscript exponent written after
// ^, as in 2.5 × 10^3.
QString plainLabel(const QString& label)
{
    QString result;
    bool exponent = false;
    for (const QChar c : label) {
        if (MathDsl::isSuperscriptPowerChar(c)) {
            if (!exponent)
                result += QLatin1Char('^');
            exponent = true;
            result += c == MathDsl::PowNeg ? QLatin1Char('-') : MathDsl::superscriptDigitToAscii(c);
        } else {
            exponent = false;
            result += c == UnicodeChars::NarrowNoBreakSpace ? QLatin1Char(' ') : c;
        }
    }
    return result;
}

// The value an axis label shows, or NaN.
double labelValue(const QString& label)
{
    QString text = plainLabel(label).replace(QLatin1Char(','), QLatin1Char('.'));
    const qsizetype power = text.indexOf(QLatin1String("10^"));
    if (power >= 0) {
        QString coefficient = text.left(power).remove(QString(MathDsl::MulCrossOp)).trimmed();
        if (coefficient.isEmpty())
            coefficient = QStringLiteral("1");
        text = coefficient + QLatin1Char('e') + text.mid(power + 3);
    }
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok ? value : std::numeric_limits<double>::quiet_NaN();
}

QJsonArray plotRows(const QStringList& expressions)
{
    QJsonArray rows;
    for (const QString& expression : expressions)
        rows.append(QJsonObject{{QStringLiteral("expression"), expression}, {QStringLiteral("visible"), true}});
    return rows;
}

QJsonObject plotView(double xMin, double xMax, double yMin, double yMax, const PlotScales& scales = {})
{
    QJsonObject view{{QStringLiteral("range"), QJsonObject{{QStringLiteral("xMin"), xMin}, {QStringLiteral("xMax"), xMax},
                                                           {QStringLiteral("yMin"), yMin}, {QStringLiteral("yMax"), yMax}}}};
    if (scales.x == PlotScale::Log10)
        view.insert(QStringLiteral("xScale"), QStringLiteral("log10"));
    if (scales.y == PlotScale::Log10)
        view.insert(QStringLiteral("yScale"), QStringLiteral("log10"));
    return view;
}

QJsonObject independentPlotView(double xMin, double xMax, double yMin, double yMax, const PlotScales& scales = {})
{
    auto view = plotView(xMin, xMax, yMin, yMax, scales);
    view.insert(QStringLiteral("equalAxes"), false);
    return view;
}

void useIndependentAxes(QWidget& widget)
{
    auto* equal = widget.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(equal);
    equal->setChecked(false);
}

// The share of points along a path where the pixel has the color. The path
// gives points in original coordinates for t from 0 to 1.
// A pixel across the path from the point counts too, so that a line at a
// fraction of a pixel matches, but none along it, so that gaps still show.
double plotImageShareAlong(PlotCanvas* canvas, const QImage& image, const std::function<QPointF(double)>& path,
                           const QColor& color)
{
    int matching = 0;
    constexpr int points = 200;
    const double scale = image.devicePixelRatio();
    const auto pixelAt = [&](double t) {
        const QPointF point = path(t);
        return plotPixel(canvas, point.x(), point.y()) * scale;
    };
    const QPointF direction = pixelAt(1) - pixelAt(0);
    const double length = std::hypot(direction.x(), direction.y());
    const QPointF normal = length > 0 ? QPointF(-direction.y(), direction.x()) / length : QPointF();
    for (int k = 0; k < points; ++k) {
        const QPointF pixel = pixelAt(double(k) / (points - 1));
        bool found = false;
        for (int offset = -1; offset <= 1 && !found; ++offset) {
            const QPointF probe = pixel + offset * normal;
            found = colorsMatch(image.pixelColor(qRound(probe.x()), qRound(probe.y())), color, 60);
        }
        matching += found;
    }
    return double(matching) / points;
}

// A line between two points that is straight in transformed coordinates.
std::function<QPointF(double)> plotLine(PlotCanvas* canvas, const QPointF& from, const QPointF& to)
{
    const PlotScales scales = canvas->scales();
    const QPointF a(PlotAxis::forward(scales.x, from.x()), PlotAxis::forward(scales.y, from.y()));
    const QPointF b(PlotAxis::forward(scales.x, to.x()), PlotAxis::forward(scales.y, to.y()));
    return [scales, a, b](double t) {
        const QPointF point = a + t * (b - a);
        return QPointF(PlotAxis::inverse(scales.x, point.x()), PlotAxis::inverse(scales.y, point.y()));
    };
}

// The share of the pixels along a line of the image, from a to b in device
// independent pixels, with the color.
double imageShareAlongPixels(const QImage& image, const QPointF& a, const QPointF& b, const QColor& color)
{
    int matching = 0;
    constexpr int points = 200;
    const double scale = image.devicePixelRatio();
    for (int k = 0; k < points; ++k) {
        const QPointF point = (a + double(k) / (points - 1) * (b - a)) * scale;
        matching += colorsMatch(image.pixelColor(qRound(point.x()), qRound(point.y())), color, 60);
    }
    return double(matching) / points;
}

// The share of the visible points along a path, for t from 0 to 1, where a
// pixel close by has the color of a curve style.
double plotImageCurveShare(PlotCanvas* canvas, const QImage& image, const std::function<QPointF(double)>& path,
                           int style = 0, int points = 240)
{
    const QColor pen = PlotCanvas::curvePen(style, canvas->palette()).color();
    const QRectF graph = canvas->graphRect().adjusted(3, 3, -3, -3);
    const double scale = image.devicePixelRatio();
    int counted = 0;
    int matching = 0;
    for (int k = 0; k < points; ++k) {
        const QPointF point = path(double(k) / (points - 1));
        const QPointF pixel = plotPixel(canvas, point.x(), point.y());
        if (!graph.contains(pixel))
            continue;
        ++counted;
        bool found = false;
        for (int dy = -1; dy <= 1 && !found; ++dy) {
            for (int dx = -1; dx <= 1 && !found; ++dx) {
                found = colorsMatch(image.pixelColor(qRound(pixel.x() * scale) + dx, qRound(pixel.y() * scale) + dy),
                                    pen, 60);
            }
        }
        matching += found;
    }
    return counted > 0 ? double(matching) / counted : 0;
}

// The number of pixels inside the graph with the color of a curve style.
int plotImagePenPixels(PlotCanvas* canvas, const QImage& image, int style = 0)
{
    const QRectF graph = canvas->graphRect().adjusted(2, 2, -2, -2);
    const double scale = image.devicePixelRatio();
    const QColor pen = PlotCanvas::curvePen(style, canvas->palette()).color();
    int count = 0;
    for (int y = qCeil(graph.top() * scale); y < qFloor(graph.bottom() * scale); ++y) {
        for (int x = qCeil(graph.left() * scale); x < qFloor(graph.right() * scale); ++x)
            count += colorsMatch(image.pixelColor(x, y), pen, 50);
    }
    return count;
}

// Whether any pixel inside the graph has the color of a curve style.
bool plotImageHasPenColor(PlotCanvas* canvas, const QImage& image, int style = 0)
{
    const QRectF graph = canvas->graphRect().adjusted(2, 2, -2, -2);
    const double scale = image.devicePixelRatio();
    const QColor pen = PlotCanvas::curvePen(style, canvas->palette()).color();
    for (int y = qCeil(graph.top() * scale); y < qFloor(graph.bottom() * scale); ++y) {
        for (int x = qCeil(graph.left() * scale); x < qFloor(graph.right() * scale); ++x) {
            if (colorsMatch(image.pixelColor(x, y), pen, 50))
                return true;
        }
    }
    return false;
}

// The share of the visible points along a path, for t from 0 to 1, where a
// pixel close by is at least nearly half as far from the background as the
// lines of a grid. Below zero where the graph shows none of the path.
double plotImageGridShare(PlotCanvas* canvas, const QImage& image, const std::function<QPointF(double)>& path)
{
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor grid = blended(base, canvas->palette().color(QPalette::Text), 38 / 255.0);
    const int needed = (qAbs(grid.red() - base.red()) + qAbs(grid.green() - base.green())
                        + qAbs(grid.blue() - base.blue())) * 2 / 5;
    const QRectF graph = canvas->graphRect().adjusted(3, 3, -3, -3);
    const double scale = image.devicePixelRatio();
    int counted = 0;
    int matching = 0;
    constexpr int points = 600;
    for (int k = 0; k < points; ++k) {
        const QPointF point = path(double(k) / (points - 1));
        const QPointF pixel = plotPixel(canvas, point.x(), point.y());
        if (!graph.contains(pixel))
            continue;
        ++counted;
        bool found = false;
        for (int dy = -1; dy <= 1 && !found; ++dy) {
            for (int dx = -1; dx <= 1 && !found; ++dx) {
                // The pixel that covers the point is the one to its upper
                // left.
                const QColor color = image.pixelColor(qFloor(pixel.x() * scale) + dx, qFloor(pixel.y() * scale) + dy);
                found = qAbs(color.red() - base.red()) + qAbs(color.green() - base.green())
                        + qAbs(color.blue() - base.blue()) >= needed;
            }
        }
        matching += found;
    }
    return counted > 0 ? double(matching) / counted : -1;
}

// An expression of each kind.
QStringList gridExpressions()
{
    return {QStringLiteral("y = sin(x)"), QStringLiteral("x^2 + y^2 = 4"), QStringLiteral("x^2 + y^2 <= 4"),
            QStringLiteral("(cos(t); sin(2*t))"), QStringLiteral("r = 1 + cos(θ)")};
}

// Opens the Axes & Grid dialog of the plots for the actions, and closes it
// again if they did not.
void withAxesDialog(QWidget& plots, const std::function<void(QDialog*)>& actions)
{
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(axes);
    QTimer::singleShot(0, &plots, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() {
            if (dialog->isVisible())
                dialog->reject();
        });
        actions(dialog);
    });
    axes->click();
}

// Chooses a grid in the Axes & Grid dialog of the plots.
void chooseGrid(QWidget& plots, Settings::PlotsGrid choice)
{
    withAxesDialog(plots, [choice](QDialog* dialog) {
        auto* grid = dialog->findChild<QComboBox*>(QStringLiteral("plotGrid"));
        QVERIFY(grid);
        grid->setCurrentIndex(grid->findData(int(choice)));
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
}

} // namespace

class TestPlotsUi : public QObject {
    Q_OBJECT

private slots:
    void init();
#ifdef Q_OS_MACOS
    void cleanup();
#endif
    void plot_import_validates_settings_and_preserves_custom_widths();
    void plot_tab_restores_angle_rows_and_focus();
    void plot_and_calculation_can_share_a_name();
    void legacy_calculation_and_plot_restore_in_separate_panes();
    void plot_moves_between_panes_and_windows();
    void plot_new_tab_button_clear_and_reset();
    void plots_use_only_global_user_definitions();
    void plots_keep_samples_when_opening_tabs();
    void plots_keep_curves_when_another_pane_gets_focus();
    void plots_apply_axis_range_only_when_valid();
    void plots_accept_the_smallest_axis_spans();
    void plots_show_both_boundaries_in_the_narrowest_view();
    void plots_keep_dense_curve_on_reactivation();
    SC_TEST_GROUP(equations) void plots_keep_poles_stable_when_panning();
    SC_TEST_GROUP(equations) void plots_draw_jumps_without_vertical_lines();
    SC_TEST_GROUP(equations) void plots_extend_pole_branches_to_the_edges();
    SC_TEST_GROUP(equations) void plots_clip_steep_lines_at_the_edges();
    SC_TEST_GROUP(equations) void plots_draw_contours_in_any_direction();
    SC_TEST_GROUP(equations) void plots_draw_equations_in_x_and_y();
    SC_TEST_GROUP(equations) void plots_draw_equations_without_false_lines();
    SC_TEST_GROUP(equations) void plots_keep_axis_scales_for_equations();
    SC_TEST_GROUP(equations) void plots_explain_equations_without_points();
    SC_TEST_GROUP(equations) void plots_fill_areas_where_equations_always_hold();
    SC_TEST_GROUP(equations) void plots_finish_slow_equations_with_bigger_cells();
    SC_TEST_GROUP(equations) void plots_note_when_equations_reach_the_sampling_limit();
    SC_TEST_GROUP(regions) void plots_fill_inequalities_with_dashed_or_solid_boundaries();
    SC_TEST_GROUP(regions) void plots_fill_inequalities_only_where_defined();
    SC_TEST_GROUP(regions) void plots_draw_several_inequalities();
    SC_TEST_GROUP(regions) void plots_fill_inequality_chains();
    SC_TEST_GROUP(regions) void plots_keep_narrow_boundaries_during_navigation();
    SC_TEST_GROUP(regions) void plots_use_coverage_for_narrow_regions_and_overlapping_strokes();
    SC_TEST_GROUP(regions) void plots_draw_several_inequality_chains();
    SC_TEST_GROUP(regions) void plots_fill_joined_conditions();
    SC_TEST_GROUP(regions) void plots_explain_wrong_joined_conditions();
    SC_TEST_GROUP(regions) void plots_draw_solution_sets_of_any_kind();
    SC_TEST_GROUP(regions) void plots_keep_the_domain_of_identical_sides();
    void plots_set_curve_color_and_fill_opacity();
    void plots_show_only_smooth_boundaries_at_no_opacity();
    void plots_keep_curve_colors_when_the_tab_opens_again();
    void plots_keep_their_own_state_in_each_window();
    void plots_set_curve_line_thickness();
    void plots_keep_global_y_for_functions();
    SC_TEST_GROUP(equations) void plots_reuse_samples_only_for_the_same_settings();
    SC_TEST_GROUP(equations) void plots_preview_only_curves_the_rough_grid_follows();
    void plots_show_focus_frame_only_for_keyboard_focus();
    void plot_toolbar_focus_tracks_keyboard_navigation();
    void plots_accept_keyboard_on_focus();
    void plots_hover_does_not_show_navigation_help();
    void plots_toolbar_tooltip_follows_appearance_and_pointer();
    void plots_expression_tooltips_show_at_once_in_theme();
    SC_TEST_GROUP(axes) void plots_toolbar_background_shows_chart();
    SC_TEST_GROUP(axes) void plots_limit_navigation();
    SC_TEST_GROUP(axes) void plots_keyboard_zoom_keeps_center();
    SC_TEST_GROUP(axes) void plots_toggle_equal_axes();
    SC_TEST_GROUP(axes) void plots_navigate_equal_axes();
    SC_TEST_GROUP(axes) void plots_keep_equal_scaling_near_the_smallest_span();
    SC_TEST_GROUP(axes) void plots_resize_equal_axes();
    void plots_edit_one_equal_axis();
    SC_TEST_GROUP(axes) void plots_fit_and_reset_equal_axes();
    SC_TEST_GROUP(axes) void plots_suspend_equal_axes_for_mixed_scales();
    void plots_keep_equal_axes_after_relaunch_data();
    void plots_keep_equal_axes_after_relaunch();
    void plots_keep_the_view_through_relaunches();
    SC_TEST_GROUP(axes) void plots_fit_a_restored_view_after_layout();
    void plots_render_equal_axis_geometry_data();
    SC_TEST_GROUP(axes) void plots_render_equal_axis_geometry();
    void plots_clear_highlight_when_expression_loses_focus();
    SC_TEST_GROUP(equations) void plots_support_requested_functions();
    void plots_complete_supported_functions_only();
    void plots_use_editor_power_entry_and_show_focus();
    void plots_expression_box_fits_text();
    void plots_page_uses_result_background();
    void plots_turn_typed_relations_into_signs();
    void plots_keep_errors_visible_while_typing();
    void plots_keep_errors_readable_across_appearance_presets();
    void plots_show_the_message_of_the_focused_expression();
    void plots_follow_platform_color_mode();
    void plots_restore_hidden_expressions_after_relaunch();
    void plots_render_saved_erfi_at_launch();
    void plots_expression_list_grows_before_scrolling();
    void plots_add_expression_below_focused_row_data();
    void plots_add_expression_below_focused_row();
    void plots_move_expression_rows();
    void plots_move_focus_between_rows_with_arrows();
    void plots_scroll_while_dragging_expressions();
    SC_TEST_GROUP(axes) void plots_draw_functions_on_logarithmic_axes();
    SC_TEST_GROUP(axes) void plots_draw_relations_on_logarithmic_axes();
    SC_TEST_GROUP(axes) void plots_draw_logarithmic_grids();
    SC_TEST_GROUP(axes) void plots_navigate_logarithmic_axes();
    void plots_switch_axis_scales_in_the_axes_dialog();
    void plots_keep_axis_scales_after_relaunch();
    SC_TEST_GROUP(axes) void plots_restore_invalid_axis_scales_safely();
    void plots_keep_the_view_when_axes_are_accepted_unchanged();
    SC_TEST_GROUP(axes) void plots_lay_out_axis_labels_without_overlaps();
    SC_TEST_GROUP(axes) void plots_draw_geometry_near_the_coordinate_limits();
    SC_TEST_GROUP(axes) void plots_explain_only_values_a_logarithmic_axis_cannot_show();
    SC_TEST_GROUP(axes) void plots_change_one_axis_scale_at_a_time();
    SC_TEST_GROUP(axes) void plots_draw_cartesian_grids_on_every_scale();
    SC_TEST_GROUP(axes) void plots_label_logarithmic_axes_with_powers_of_ten();
    SC_TEST_GROUP(axes) void plots_share_a_power_of_ten_within_a_decade();
    void fit_curves_on_linear_axes_data();
    SC_TEST_GROUP(axes) void fit_curves_on_linear_axes();
    void fit_curves_on_logarithmic_axes_data();
    SC_TEST_GROUP(axes) void fit_curves_on_logarithmic_axes();
    SC_TEST_GROUP(axes) void fit_curves_combines_only_enabled_valid_rows();
    SC_TEST_GROUP(axes) void fit_curves_can_be_cancelled();
    SC_TEST_GROUP(curves) void plots_draw_parametric_curves();
    SC_TEST_GROUP(curves) void plots_draw_parametric_curves_without_false_lines();
    void plots_mix_parametric_curves_with_other_expressions();
    SC_TEST_GROUP(curves) void plots_explain_wrong_parametric_curves();
    void plots_complete_the_curve_parameter();
    void plots_show_parametric_endpoints_and_arrows();
    void plots_keep_parametric_curves_after_relaunch();
    SC_TEST_GROUP(curves) void plots_follow_the_angle_unit_for_parametric_curves();
    SC_TEST_GROUP(curves) void plots_keep_the_curve_parameter_local();
    SC_TEST_GROUP(curves) void plots_navigate_parametric_curves();
    SC_TEST_GROUP(curves) void plots_draw_endless_turns_without_false_lines();
    void fit_curves_with_parametric_curves_data();
    SC_TEST_GROUP(curves) void fit_curves_with_parametric_curves();
    SC_TEST_GROUP(curves) void plots_draw_polar_curves();
    void plots_mix_polar_curves_with_other_expressions();
    SC_TEST_GROUP(curves) void plots_explain_wrong_polar_curves();
    void plots_complete_polar_names();
    void plots_turn_typed_theta_into_unicode();
    void plots_show_polar_endpoints_and_arrows();
    void plots_keep_polar_curves_after_relaunch();
    SC_TEST_GROUP(curves) void plots_follow_the_angle_unit_for_polar_curves();
    SC_TEST_GROUP(curves) void plots_keep_the_polar_angle_local();
    SC_TEST_GROUP(curves) void plots_navigate_polar_curves();
    SC_TEST_GROUP(curves) void plots_note_the_sampling_limit_of_polar_curves();
    SC_TEST_GROUP(curves) void plots_draw_tangent_polar_curves_without_false_notes();
    void fit_curves_with_polar_curves_data();
    SC_TEST_GROUP(curves) void fit_curves_with_polar_curves();
    void plots_choose_polar_grids();
    void plots_keep_curves_on_every_grid_data();
    SC_TEST_GROUP(curves) void plots_keep_curves_on_every_grid();
    void plots_draw_polar_grids_data();
    SC_TEST_GROUP(curves) void plots_draw_polar_grids();
    void plots_draw_polar_grids_in_contrast_data();
    SC_TEST_GROUP(curves) void plots_draw_polar_grids_in_contrast();
    SC_TEST_GROUP(curves) void plots_lay_out_polar_grids_only_after_changes();
    void plots_label_polar_grids_in_pi();
    void plots_suspend_polar_grids_on_logarithmic_axes();
    void plots_keep_polar_grids_after_relaunch();
    SC_TEST_GROUP(curves) void plots_restore_polar_grids_safely();
    void plots_edit_polar_grids_in_the_axes_dialog();
    void plots_show_axes_and_grid_changes_at_once();
    void plots_revert_axes_and_grid_changes_data();
    void plots_revert_axes_and_grid_changes();
    void plots_keep_a_fitted_view_when_axes_changes_are_canceled();
    void plots_follow_the_angle_unit_in_polar_grids();
    SC_TEST_GROUP(curves) void plots_navigate_polar_grids();
    void plots_intersections_inspect_and_copy();
    SC_TEST_GROUP(intersections) void plots_intersections_with_axes();
    SC_TEST_GROUP(intersections) void plots_intersections_recalculate();
    SC_TEST_GROUP(intersections) void plots_intersections_navigation_and_state();
    SC_TEST_GROUP(intersections) void plots_intersections_overlap_and_dismiss();
    SC_TEST_GROUP(intersections) void plots_intersections_cancel();
    void plots_intersections_format_small_numbers();
    SC_TEST_GROUP(intersections) void plots_intersections_follow_overlap_changes();
    SC_TEST_GROUP(intersections) void plots_intersections_survive_rapid_changes();
    SC_TEST_GROUP(intersections) void plots_intersections_publish_only_changes();
    void plots_trace_values_data();
    void plots_trace_values();
    SC_TEST_GROUP(intersections) void plots_trace_selection_and_navigation();
    void plots_trace_copy_and_expression_changes();
    void plots_trace_copies_parameters();
    SC_TEST_GROUP(intersections) void plots_trace_preserves_parameter_branches();
    SC_TEST_GROUP(intersections) void plots_trace_skips_gaps_and_filled_regions();
    SC_TEST_GROUP(intersections) void plots_trace_scales_and_formats();
    SC_TEST_GROUP(intersections) void plots_polar_regions_find_thin_boundaries();
    SC_TEST_GROUP(intersections) void plots_restricted_trace_intersections_and_fit();
    SC_TEST_GROUP(intersections) void plots_restricted_outside_the_default_turn();
    SC_TEST_GROUP(intersections) void plots_restricted_empty_and_unresolved();
    SC_TEST_GROUP(intersections) void plots_restricted_endpoints_and_persistence();
    SC_TEST_GROUP(intersections) void plots_cancel_restricted_sampling();
    SC_TEST_GROUP(intersections) void plots_polar_regions_trace_and_intersect();
    void plots_polar_region_trace_reference_data();
    SC_TEST_GROUP(intersections) void plots_polar_region_trace_reference();
    SC_TEST_GROUP(intersections) void plots_polar_region_intersections_keep_boundary_status();
    SC_TEST_GROUP(intersections) void plots_polar_regions_keep_saved_globals_and_appearance();
    SC_TEST_GROUP(intersections) void plots_polar_regions_follow_high_frequency_boundaries();
    void plots_polar_regions_leave_unresolved_parts_open_data();
    SC_TEST_GROUP(polarRegions) void plots_polar_regions_leave_unresolved_parts_open();
    void fit_curves_shows_whole_polar_regions_data();
    SC_TEST_GROUP(polarRegions) void fit_curves_shows_whole_polar_regions();
    void plots_fill_large_paths_in_strips_data();
    SC_TEST_GROUP(intersections) void plots_fill_large_paths_in_strips();
    SC_TEST_GROUP(intersections) void plots_navigate_dense_regions_smoothly();
    SC_TEST_GROUP(intersections) void plots_spread_the_dashes_of_crowded_lobes();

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

void TestPlotsUi::plot_import_validates_settings_and_preserves_custom_widths()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    PlotSession plot;
    plot.angleUnit = AngleMode::Turn;
    plot.expressions = {
        QJsonObject{{QStringLiteral("expression"), QStringLiteral("x")}, {QStringLiteral("visible"), true},
                    {QStringLiteral("lineWidth"), PlotCanvas::defaultLineWidth}},
        QJsonObject{{QStringLiteral("expression"), QStringLiteral("2x")}, {QStringLiteral("visible"), false},
                    {QStringLiteral("lineWidth"), 4}}
    };
    plot.focusedExpression = 1;
    const auto json = plot.toJson(QStringLiteral("Lines"));
    const auto path = storage.directory.filePath(QStringLiteral("import.json"));
    writeFile(path, QJsonDocument(json).toJson());
    auto imported = std::make_unique<Session>();
    QVERIFY(imported->deSerialize(SessionStore::readSessionFile(path).json, false));

    MainWindow window(false);
    window.openImportedSession(imported.release());
    const auto saved = SessionStore::readSessionFile(SessionStore::sessionFilePath(QStringLiteral("plots/Lines")));
    QCOMPARE(saved.error, SessionStore::ReadError::None);
    QVERIFY(Session::isValidJson(saved.json));
    const auto rows = saved.json.value(QStringLiteral("expressions")).toArray();
    QCOMPARE(rows.size(), 2);
    QVERIFY(!rows.first().toObject().contains(QStringLiteral("lineWidth")));
    QCOMPARE(rows.last(), plot.expressions.last());
    auto* plots = window.findChild<PlotsWidget*>();
    QVERIFY(plots);
    QCOMPARE(plots->focusedExpression(), 1);
    QCOMPARE(plots->expressions(), rows);
    auto invalid = json;
    invalid.insert(QStringLiteral("focusedExpression"), 2);
    QVERIFY(!Session::isValidJson(invalid));
    invalid = json;
    invalid.insert(QStringLiteral("settings"), QJsonObject{{QStringLiteral("angleUnit"), QStringLiteral("?")}});
    QVERIFY(!Session::isValidJson(invalid));
    Session session(*window.findChild<ResultDisplay*>()->session());
    QVERIFY(!session.deSerialize(invalid, false));
    QCOMPARE(session.plot().angleUnit, AngleMode::Turn);
}

void TestPlotsUi::plot_tab_restores_angle_rows_and_focus()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const auto path = QDir(Settings::getDataPath()).filePath(QStringLiteral("plots/Plots-1.json"));
    {
        MainWindow window(false);
        window.show();
        QVERIFY(UiTestFixture::activateWindow(&window));
        window.setAngleModeRadian();
        window.newPlotTab();
        auto* display = window.findChild<ResultDisplay*>();
        auto* tabs = tabBarForDisplay(display);
        QCOMPARE(tabs->count(), 2);
        QCOMPARE(tabs->tabText(1), QStringLiteral("Plots-1"));
        auto* plots = window.findChild<PlotsWidget*>();
        QVERIFY(plots);
        auto* angle = plots->findChild<QPushButton*>(QStringLiteral("plotAngleUnit"));
        QVERIFY(angle);
        QTimer::singleShot(0, &window, []() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto* units = dialog->findChild<QComboBox*>();
            if (units)
                units->setCurrentIndex(units->findData(int(AngleMode::Degree)));
            dialog->accept();
        });
        angle->click();
        QVERIFY(UiTestFixture::activateWindow(&window));
        QTRY_VERIFY(window.isActiveWindow());
        QCOMPARE(display->session()->plot().angleUnit, AngleMode::Degree);
        QCOMPARE(guard.settings->angleUnit, AngleMode::Radian);
        plots->currentExpression()->setText(QStringLiteral("sin(90)"));
        QTRY_VERIFY(plotHasCurveAt(plots->m_canvas, 1));
        QTest::keyClick(plots->currentExpression(), Qt::Key_Return);
        QTRY_VERIFY(plots->currentExpression()->hasFocus());
        QTest::keyClick(plots->currentExpression(), Qt::Key_Return);
        QTRY_VERIFY(plots->currentExpression()->hasFocus());
        plots->currentExpression()->setText(QStringLiteral("x+"));
        const auto inputs = plots->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
        QCOMPARE(inputs.size(), 3);
        inputs.at(1)->setFocus();
        QTRY_COMPARE(plots->focusedExpression(), 1);
        window.newPlotTab();
        QCOMPARE(display->session()->name(), QStringLiteral("Plots-2"));
        QCOMPARE(display->session()->plot().angleUnit, AngleMode::Radian);
        window.closeCurrentSession();
        tabs->setCurrentIndex(0);
        window.closeCurrentSession();
        QCOMPARE(tabs->count(), 1);
        QVERIFY(display->session()->isPlot());
        window.persistSessionAndSettingsForShutdown();
    }
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    QCOMPARE(json.value(QStringLiteral("$id")).toString(), QLatin1String(PlotSession::schemaId));
    QVERIFY(!json.contains(QStringLiteral("history")));
    QCOMPARE(json.value(QStringLiteral("focusedExpression")).toInt(), 1);
    const auto rows = json.value(QStringLiteral("expressions")).toArray();
    QCOMPARE(rows.size(), 3);
    QVERIFY(!rows.first().toObject().contains(QStringLiteral("lineWidth")));
    QCOMPARE(rows.last().toObject().value(QStringLiteral("expression")).toString(), QStringLiteral("x+"));
    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(UiTestFixture::activateWindow(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* plots = restored.findChild<PlotsWidget*>();
    QCOMPARE(plots->expressions(), rows);
    QTRY_VERIFY(plots->currentExpression()->hasFocus());
    QCOMPARE(plots->focusedExpression(), 1);
    auto* display = restored.findChild<ResultDisplay*>();
    QCOMPARE(tabBarForDisplay(display)->count(), 1);
    QCOMPARE(display->session()->plot().angleUnit, AngleMode::Degree);
    QTRY_VERIFY(plotHasCurveAt(plots->m_canvas, 1));
}

void TestPlotsUi::plot_and_calculation_can_share_a_name()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    MainWindow window(false);
    window.show();
    QVERIFY(UiTestFixture::activateWindow(&window));
    auto* display = window.findChild<ResultDisplay*>();
    auto* tabs = tabBarForDisplay(display);
    const QString name = display->session()->name();
    auto* editor = window.findChild<Editor*>();
    editor->setText(QStringLiteral("2+3"));
    QTest::keyClick(editor, Qt::Key_Return);
    window.newPlotTab();
    window.findChild<PlotsWidget*>()->currentExpression()->setText(QStringLiteral("x^2"));
    const auto enterName = [&window](const QString& name) {
        QTimer::singleShot(0, &window, [name]() {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->setTextValue(name);
            dialog->accept();
        });
    };
    enterName(name);
    window.showRenameSessionDialog();
    QCOMPARE(tabs->tabText(0), tabs->tabText(1));
    QCOMPARE(tabs->count(), 2);
    QVERIFY(!window.m_controls->actions.sessionConvertPrivacy->isVisible());
    window.convertSessionPrivacy();
    QVERIFY(!display->session()->isPrivate());
    enterName(QStringLiteral("Copy"));
    window.showDuplicateSessionDialog();
    QCOMPARE(display->session()->name(), QStringLiteral("Copy"));
    QCOMPARE(display->session()->plot().expressions, plotRows({QStringLiteral("x^2")}));
    window.closeCurrentSession();
    tabs->setCurrentIndex(1);
    window.closeCurrentSession();
    QCOMPARE(display->session()->historySize(), 1);
    QVERIFY(window.m_controls->actions.sessionConvertPrivacy->isVisible());
    QTimer::singleShot(0, &window, [name]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() { if (dialog->isVisible()) dialog->reject(); });
        auto* list = dialog->findChild<QTreeWidget*>();
        auto* filter = dialog->findChild<QComboBox*>();
        auto* search = dialog->findChild<QLineEdit*>();
        QVERIFY(list && filter && search);
        search->setText(name);
        const auto matches = list->findItems(name, Qt::MatchExactly);
        QCOMPARE(matches.size(), 2);
        filter->setCurrentIndex(2);
        QVERIFY(matches.first()->isHidden() != matches.last()->isHidden());
        dialog->accept();
    });
    window.showOpenSessionDialog();
    QVERIFY(display->session()->isPlot());
    QCOMPARE(display->session()->name(), name);
    QCOMPARE(display->session()->plot().expressions, plotRows({QStringLiteral("x^2")}));
    window.focusOpenSession(SessionKey::make(name));
    QVERIFY(!display->session()->isPlot());
    QCOMPARE(display->session()->historySize(), 1);
    tabs->setCurrentIndex(1);
    QTimer::singleShot(0, &window, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    window.deleteCurrentSession();
    QVERIFY(!QFileInfo::exists(SessionStore::sessionFilePath(SessionKey::make(name, true))));
    QVERIFY(QFileInfo::exists(storage.path(name)));
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(display->session()->historySize(), 1);
}

void TestPlotsUi::legacy_calculation_and_plot_restore_in_separate_panes()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    // Before plots, even a name starting with "plots/" identified a calculation.
    const auto name = QStringLiteral("plots/Plots-1");
    const auto path = storage.path(QStringLiteral("plots_Plots-1"));
    QVERIFY(SessionStore::ensureSessionsPath());
    writeFile(path, QJsonDocument(sessionJson(name)).toJson());
    guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("scheme"), 1},
        {QStringLiteral("kind"), QStringLiteral("session-layout")},
        {QStringLiteral("windows"), QJsonArray{startupSessionWindow(name, QStringLiteral("old"))}}
    }).toJson());
    {
        MainWindow window;
        window.showWhenReady();
        QTRY_VERIFY(window.isVisible());
        auto* display = window.findChild<ResultDisplay*>();
        QCOMPARE(display->session()->name(), name);
        QCOMPARE(display->session()->historySize(), 1);
        QCOMPARE(editorForDisplay(display)->text(), QStringLiteral("saved draft"));
        window.newPlotTab();
        QCOMPARE(display->session()->key(), name);
        auto* plot = window.findChild<PlotsWidget*>();
        plot->currentExpression()->setText(QStringLiteral("x+1"));
        window.splitPaneWithSession(tabBarForDisplay(display), display, name, Qt::Horizontal, true);
        QCOMPARE(display->session()->name(), name);
        QVERIFY(!display->session()->isPlot());
        window.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.showWhenReady();
    QTRY_VERIFY(restored.isVisible());
    const auto displays = restored.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    auto* plot = restored.findChild<PlotsWidget*>();
    QVERIFY(plot && plot->isVisible());
    QCOMPARE(plot->currentExpression()->text(), QStringLiteral("x+1"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(plot->m_canvas, 0, 1), samplingWaitMs);
    for (auto* display : displays) {
        if (display->session()->isPlot()) {
            QCOMPARE(display->session()->name(), QStringLiteral("Plots-1"));
        } else {
            QCOMPARE(display->session()->name(), name);
            QCOMPARE(display->session()->historySize(), 1);
            QCOMPARE(editorForDisplay(display)->text(), QStringLiteral("saved draft"));
        }
    }
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    QCOMPARE(json.value(QStringLiteral("$id")), sessionJson(name).value(QStringLiteral("$id")));
    QCOMPARE(json.value(QStringLiteral("session")).toString(), name);
    QVERIFY(!json.contains(QStringLiteral("expressions")));
}

void TestPlotsUi::plot_moves_between_panes_and_windows()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    MainWindow first(false);
    first.resize(1050, 680);
    first.show();
    QVERIFY(UiTestFixture::activateWindow(&first));
    first.newPlotTab();
    auto* display = first.findChild<ResultDisplay*>();
    auto* tabs = tabBarForDisplay(display);
    auto* plots = first.findChild<PlotsWidget*>();
    plots->currentExpression()->setText(QStringLiteral("x+2"));
    const auto key = display->session()->key();
    first.splitPaneWithSession(tabs, display, key, Qt::Horizontal, true);
    auto displays = first.findChildren<ResultDisplay*>();
    QVERIFY(displays.removeOne(display));
    QCOMPARE(displays.size(), 1);
    QVERIFY(!display->session()->isPlot());
    auto* other = displays.first();
    QCOMPARE(other->session()->key(), key);
    QVERIFY(plots->isVisible());
    first.insertTextIntoEditor(QStringLiteral("0"));
    QCOMPARE(plots->currentExpression()->text(), QStringLiteral("x+20"));

    // Zooming or resizing a plot can change its view while the other pane
    // still has keyboard focus. Its own file must receive the new view.
    QVERIFY(first.focusOpenSession(display->session()->key()));
    plots->m_canvas->setRange({-3, 7, -5, 5});
    const auto viewSaved = [&]() {
        QJsonObject json;
        return SessionStore::readValidSessionJson(SessionStore::sessionFilePath(key), &json, true)
            && json.value(QStringLiteral("view")).toObject() == plots->viewState();
    };
    QTRY_VERIFY(viewSaved());

    MainWindow second(false);
    second.show();
    QVERIFY(UiTestFixture::activateWindow(&second));
    auto* target = second.findChild<ResultDisplay*>();
    second.moveSessionTab(tabBarForDisplay(other), tabBarForDisplay(target), key, 1);
    QCOMPARE(target->session()->key(), key);
    auto* moved = second.findChild<PlotsWidget*>();
    QVERIFY(moved && moved->isVisible());
    QCOMPARE(moved->currentExpression()->text(), QStringLiteral("x+20"));
    QCOMPARE(tabs->count(), 1);
    QVERIFY(!display->session()->isPlot());
    QVERIFY(first.focusOpenSession(key));
    QCOMPARE(target->session()->key(), key);
}

void TestPlotsUi::plot_new_tab_button_clear_and_reset()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    MainWindow window(false);
    window.show();
    QVERIFY(UiTestFixture::activateWindow(&window));
    window.showNewSessionDialog();
    auto* add = window.findChild<QToolButton*>(QStringLiteral("NewSessionButton"));
    QVERIFY(add && add->isVisible() && !add->menu());
    auto* display = window.findChild<ResultDisplay*>();
    add->click();
    QCOMPARE(tabBarForDisplay(display)->count(), 3);
    QVERIFY(!display->session()->isPlot());
    window.m_controls->actions.sessionNewPlot->trigger();
    QTRY_VERIFY(display->session()->isPlot());
    auto* plots = window.findChild<PlotsWidget*>();
    chooseGrid(*plots, Settings::PlotsGridCartesian);
    window.handleKeypadButtonPress(Keypad::KeyPi);
    QCOMPARE(plots->currentExpression()->text(), QStringLiteral("pi"));
    plots->currentExpression()->selectAll();
    QVERIFY(window.m_controls->actions.editCut->isEnabled());
    window.m_controls->actions.editCut->trigger();
    QVERIFY(plots->currentExpression()->text().isEmpty());
    window.m_controls->actions.editUndo->trigger();
    QCOMPARE(plots->currentExpression()->text(), QStringLiteral("pi"));
    guard.settings->skipClearSessionConfirmation = true;
    window.m_controls->actions.sessionClear->trigger();
    QVERIFY(plots->currentExpression()->text().isEmpty());
    QCOMPARE(plots->m_canvas->grid(), Settings::PlotsGridCartesian);
    QTimer::singleShot(0, &window, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    window.clearSession();
    QCOMPARE(plots->m_canvas->grid(), Settings::PlotsGridNone);
}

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

    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("New Plot Tab"));
    QVERIFY(action);
    action->trigger();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* expression = page->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = page->findChild<PlotCanvas*>();
    auto* visible = page->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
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
    auto* tabs = tabBarForDisplay(display);
    tabs->setCurrentIndex(0);
    evaluate(QStringLiteral("globalshift=9"));
    QCOMPARE(evaluator->getVariable(QStringLiteral("globalshift")).value(), Quantity(3));
    evaluate(QStringLiteral("a=8"));
    evaluate(QStringLiteral("4"));
    tabs->setCurrentIndex(1);
    QTRY_VERIFY(hasCurveAt(3));
    QCOMPARE(expression->text(), QStringLiteral("x+globalshift"));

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
    const QJsonArray rows = display->session()->plot().expressions;
    tabs->setCurrentIndex(0);
    display->session()->serialize(saved);
    QVERIFY(!saved.contains(QStringLiteral("plots")));
    QVERIFY(!saved.contains(QStringLiteral("plotView")));
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.first().toObject().value(QStringLiteral("expression")).toString(), QStringLiteral("x^2"));
    QCOMPARE(rows.first().toObject().value(QStringLiteral("visible")), QJsonValue(false));
}

void TestPlotsUi::plots_keep_samples_when_opening_tabs()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString oldDefinitions = guard.settings->startupUserDefinitions;
    const auto restoreDefinitions = qScopeGuard([&]() {
        guard.settings->startupUserDefinitions = oldDefinitions;
        GlobalSymbols::instance().clearUserDefinitionRegistry();
    });
    guard.settings->startupUserDefinitions = QStringLiteral("globalshift=3");
    UserDefinitions::saveFrom(guard.settings);

    MainWindow window;
    window.resize(920, 540);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* plots = window.findChild<PlotsWidget*>();
    auto* editor = window.findChild<Editor*>();
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(plots && editor && display);
    auto* tabs = tabBarForDisplay(display);
    auto* input = plots->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(tabs && input && sessionMenu);
    auto* newTab = directMenuActionWithText(sessionMenu, QStringLiteral("New &Tab"));
    QVERIFY(newTab);

    tabs->setCurrentIndex(0);
    editor->setText(QStringLiteral("localshift=10"));
    QTest::keyClick(editor, Qt::Key_Return);
    tabs->setCurrentIndex(1);
    input->setText(QStringLiteral("x+globalshift"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots->samplingPending(), samplingWaitMs);
    QVERIFY(plotHasCurveAt(plots->m_canvas, 3));
    const quint32 pass = plots->m_samplingPass;
    const int firstTab = tabs->currentIndex();
    const int tabCount = tabs->count();
    newTab->trigger();
    QTRY_COMPARE(tabs->count(), tabCount + 1);
    QVERIFY(tabs->currentIndex() != firstTab);
    QVERIFY(plotHasCurveAt(plots->m_canvas, 3));
    QCOMPARE(plots->m_samplingPass, pass);

    tabs->setCurrentIndex(firstTab);
    QCoreApplication::processEvents();
    QVERIFY(plotHasCurveAt(plots->m_canvas, 3));
    QCOMPARE(plots->m_samplingPass, pass);

    Session savedSession;
    savedSession.setName(QStringLiteral("Saved plot session"));
    QJsonObject saved;
    savedSession.serialize(saved);
    QCOMPARE(SessionStore::writeSessionJsonToFile(saved, SessionStore::sessionFilePath(savedSession.name())),
             SessionStore::WriteResult::Saved);
    QTimer::singleShot(0, &window, [&window, &savedSession]() {
        auto* dialog = window.findChild<QDialog*>();
        if (!dialog)
            return;
        auto* list = dialog->findChild<QTreeWidget*>();
        const auto items = list ? list->findItems(savedSession.name(), Qt::MatchExactly) : QList<QTreeWidgetItem*>{};
        if (items.isEmpty()) {
            dialog->reject();
            return;
        }
        list->setCurrentItem(items.first());
        dialog->accept();
    });
    window.showOpenSessionDialog();
    QCOMPARE(display->session()->name(), savedSession.name());
    QVERIFY(plotHasCurveAt(plots->m_canvas, 3));
    QCOMPARE(plots->m_samplingPass, pass);

    guard.settings->startupUserDefinitions = QStringLiteral("globalshift=5");
    window.applyUserDefinitions();
    tabs->setCurrentIndex(firstTab);
    QTRY_VERIFY_WITH_TIMEOUT(!plots->samplingPending(), samplingWaitMs);
    QVERIFY(plotHasCurveAt(plots->m_canvas, 5));
    QVERIFY(plots->m_samplingPass != pass);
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
    window.newPlotTab();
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

    // The plot ignores local definitions in the second session.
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
    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("New Plot Tab"));
    QVERIFY(action);
    action->trigger();
    auto* canvas = window.findChild<PlotCanvas*>();
    auto* rangeButton = window.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas);
    QVERIFY(rangeButton);
    useIndependentAxes(window);
    canvas->resetView();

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

        xMin->stepUp();
        QCOMPARE(xMin->value(), -9.0);
        const auto& limits = PlotAxis::linearLimits;
        xMax->setValue(limits.highestCoordinate);
        xMax->stepUp();
        QCOMPARE(xMax->value(), limits.highestCoordinate);
        yMin->setValue(limits.lowestCoordinate);
        yMin->stepDown();
        QCOMPARE(yMin->value(), limits.lowestCoordinate);

        xMin->setValue(20);
        xMax->setValue(10);
        const PlotRange lastValid = canvas->range();
        xMax->setValue(5);
        ok->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(error->isVisible());
        QVERIFY(canvas->range() == lastValid);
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

    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
    // The dialog handles events, so let the page finish its layout first.
    QTest::qWait(100);
    const QImage withoutGrid = canvas->grab().toImage();
    chooseGrid(window, Settings::PlotsGridCartesian);
    QVERIFY(canvas->grab().toImage() != withoutGrid);
    const auto savedView = [&]() {
        return window.findChild<ResultDisplay*>()->session()->plot().view;
    };
    QCOMPARE(savedView().value(QStringLiteral("grid")).toString(), QStringLiteral("cartesian"));
    chooseGrid(window, Settings::PlotsGridNone);
    QCOMPARE(canvas->grab().toImage(), withoutGrid);
    QVERIFY(!savedView().contains(QStringLiteral("grid")));

    const PlotRange narrow{-2.25e-20, 0.02, -0.01, 0.01};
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

void TestPlotsUi::plots_accept_the_smallest_axis_spans()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState({}, independentPlotView(-10, 10, -10, 10));
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas && axes);
    const auto edit = [&](const char* low, const char* high, const QString& expectedError = {}) {
        QTimer::singleShot(0, &plots, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]() { if (dialog->isVisible()) dialog->reject(); });
            for (const auto& bound : {std::pair{"plotXMin", low}, std::pair{"plotXMax", high}}) {
                auto* field = dialog->findChild<QDoubleSpinBox*>(QLatin1String(bound.first));
                QVERIFY(field);
                auto* input = field->findChild<QLineEdit*>();
                QVERIFY(input);
                input->setFocus();
                input->selectAll();
                QTest::keyClicks(input, QLatin1String(bound.second));
                QCOMPARE(input->text(), QLatin1String(bound.second));
            }
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            QCOMPARE(dialog->result(), expectedError.isEmpty() ? int(QDialog::Accepted) : int(QDialog::Rejected));
            if (!expectedError.isEmpty()) {
                QVERIFY(dialog->isVisible());
                QCOMPARE(dialog->findChild<QLabel*>(QStringLiteral("plotRangeError"))->text(), expectedError);
            }
        });
        axes->click();
    };
    struct Range {
        const char* low;
        const char* high;
        double minimum;
        double maximum;
    };
    const Range ranges[]{{"-0.01", "0.01", -0.01, 0.01}, {"-1e-2", "1.5e-2", -0.01, 0.015},
                         {"5", "5.02", 5, 5.02}, {"99.98", "100", 99.98, 100}, {"-100", "-99.98", -100, -99.98},
                         {"5e-324", "2e-2", std::numeric_limits<double>::denorm_min(), 0.02}};
    for (const Range& range : ranges) {
        edit(range.low, range.high);
        QCOMPARE(canvas->range().xMin, range.minimum);
        QCOMPARE(canvas->range().xMax, range.maximum);
    }
    const PlotRange tiny = canvas->range();
    const QString narrow = QStringLiteral("The X maximum must be at least 0.02 greater than the minimum.");
    edit("-0.01", "0.009", narrow);
    edit("0", "1e-12", narrow);
    edit("99", "99.00000000000001", narrow);
    const QString outside = QStringLiteral("The X bounds are outside the supported range of -100 to 100.");
    edit("-10", "100.5", outside);
    edit("-1e3", "0", outside);
    edit("1e12", "1.000000000001e12", outside);
    edit("1e400", "2", QStringLiteral("Enter finite numbers for the X bounds."));
    QVERIFY(canvas->range() == tiny);
    // Applying the displayed subnormal bound a second time keeps its exact value.
    QTimer::singleShot(0, &plots, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() { if (dialog->isVisible()) dialog->reject(); });
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    axes->click();
    QVERIFY(canvas->range() == tiny);
}

void TestPlotsUi::plots_show_both_boundaries_in_the_narrowest_view()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("1 < x^2 + y^2 < 1.005")}), independentPlotView(-10, 10, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && axes && message);
    QTimer::singleShot(0, &plots, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto close = qScopeGuard([dialog]() { if (dialog->isVisible()) dialog->reject(); });
        for (const auto& bound : {std::pair{"plotXMin", "0.99"}, std::pair{"plotXMax", "1.01"},
                                  std::pair{"plotYMin", "-0.01"}, std::pair{"plotYMax", "0.01"}}) {
            auto* field = dialog->findChild<QDoubleSpinBox*>(QLatin1String(bound.first));
            QVERIFY(field);
            auto* input = field->findChild<QLineEdit*>();
            QVERIFY(input);
            input->setFocus();
            input->selectAll();
            QTest::keyClicks(input, QLatin1String(bound.second));
        }
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    axes->click();
    QVERIFY((canvas->range() == PlotRange{0.99, 1.01, -0.01, 0.01}));

    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const auto rendered = [&]() {
        const QImage image = canvas->grab().toImage();
        for (const double x : {1.0, std::sqrt(1.005)}) {
            const auto line = plotLine(canvas, {x, -0.005}, {x, 0.005});
            const double ink = plotImageShareAlong(canvas, image, line, pen);
            if (!(ink > 0.3 && ink < 0.8))
                return false;
        }
        const double inside = plotImageFillAt(canvas, image, 1.00125, 0.0045);
        const double outside = plotImageFillAt(canvas, image, 1.005, 0.0045);
        return inside > 0.85 && inside < 1.15 && outside < 0.1;
    };
    QTRY_VERIFY(rendered());
    QVERIFY(message->text().isEmpty());
    plots.resize(530, 720);
    QTRY_VERIFY(rendered());
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(equal);
    equal->click();
    QVERIFY(hasEqualAxes(*canvas));
    QTRY_VERIFY(rendered());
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
    QVERIFY(QMetaObject::invokeMethod(&window, "newPlotTab"));

    auto* expression = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = window.findChild<PlotCanvas*>();
    QVERIFY(expression && canvas);
    canvas->setRange({-100, 100, -0.85, 0.9});
    const QImage emptyPlot = canvas->grab().toImage();
    expression->setText(QStringLiteral("sin(sin(sin(125*x)))"));
    expression->setFocus();
    QTRY_VERIFY(canvas->grab().toImage() != emptyPlot);
    // A slow machine can still be refining the first curve.
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    QTRY_VERIFY_WITH_TIMEOUT(!page->samplingPending(), samplingWaitMs);
    QTest::qWait(400); // Let the initial window focus and page layout settle.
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
    }}, independentPlotView(-10, 10, -10, 10));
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

    const quint32 pass = plots.m_samplingPass;
    canvas->setRange({-55.875, 45.125, -100, 100});
    QVERIFY(plots.m_samplingPass != pass);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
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
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(hasCurveNear(0.5, 0) && hasCurveNear(1.5, 1) && hasCurveNear(2.5, 2));
    QVERIFY(!hasCurveNear(1, 0.5));
    QVERIFY(!hasCurveNear(2, 1.5));

    input->setText(QStringLiteral("ceil(x)"));
    QTRY_VERIFY(hasCurveNear(0.5, 1) && hasCurveNear(1.5, 2) && !hasCurveNear(1.5, 1));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(hasCurveNear(0.5, 1) && hasCurveNear(1.5, 2));
    QVERIFY(!hasCurveNear(1, 1.5));
    QVERIFY(!hasCurveNear(2, 2.5));

    // A jump between grid points, after a slope.
    input->setText(QStringLiteral("frac(x+0.3)"));
    QTRY_VERIFY(hasCurveNear(0.2, 0.5) && hasCurveNear(1.2, 0.5) && !hasCurveNear(1.5, 2));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(hasCurveNear(0.2, 0.5) && hasCurveNear(1.2, 0.5));
    QVERIFY(!hasCurveNear(0.7, 0.5));
    QVERIFY(!hasCurveNear(1.7, 0.5));

    // Very steep continuous curves stay joined, even with a vertical tangent.
    input->setText(QStringLiteral("cbrt(x)"));
    canvas->setRange({-0.01, 0.01, -0.01, 0.01});
    QTRY_VERIFY(hasCurveNear(0, 0.006) && hasCurveNear(0, -0.006));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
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
    QTRY_VERIFY_WITH_TIMEOUT(branchesNearPole(), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(branchesNearPole());
    QVERIFY(!plotHasCurveNear(canvas, pi / 2, 0));

    // With poles a few pixels apart, each branch still reaches the edge on
    // its side of the pole.
    const auto branchesReachEdges = [&]() {
        const PlotRange range = canvas->range();
        const QImage image = canvas->grab().toImage();
        const double margin = range.height() * 0.03;
        // The chart keeps its aspect, so a pole can fall right at a side,
        // where the branch beyond it has no room.
        const double room = 4 * range.width() / canvas->graphRect().width();
        for (double pole = std::ceil((range.xMin - pi / 2) / pi) * pi + pi / 2; pole < range.xMax; pole += pi) {
            if (pole - range.xMin < room || range.xMax - pole < room)
                continue;
            if (!plotImageHasCurveNear(canvas, image, pole, range.yMax - margin)
                || !plotImageHasCurveNear(canvas, image, pole, range.yMin + margin)) {
                return false;
            }
        }
        return true;
    };
    canvas->setRange({-100, 100, -100, 100});
    QTRY_VERIFY_WITH_TIMEOUT(branchesReachEdges(), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(branchesReachEdges());

    // Sampling follows the Y range...
    QVERIFY(canvas->setAxes({}, {-100, 100, -40, 100}));
    QTRY_VERIFY(branchesReachEdges());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(branchesReachEdges());

    // ...and the size of the chart.
    plots.resize(420, 520);
    QTRY_VERIFY(branchesReachEdges());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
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

void TestPlotsUi::plots_draw_contours_in_any_direction()
{
    MainWindowStateGuard guard;
    PlotCanvas canvas(nullptr);
    canvas.resize(640, 480);
    canvas.setRange({-10, 10, -10, 10});
    const double gap = std::numeric_limits<double>::quiet_NaN();
    // A vertical line, a dot, and a closed square that goes back to the left.
    canvas.setCurves({{0,
                       {QPointF(2, -5), QPointF(2, 5), QPointF(gap, gap), QPointF(-3, 4), QPointF(gap, gap),
                        QPointF(-8, -8), QPointF(-4, -8), QPointF(-4, -4), QPointF(-8, -4), QPointF(-8, -8),
                        QPointF(gap, gap)},
                       true}},
                     -1);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    const QImage image = canvas.grab().toImage();
    QVERIFY(plotImageHasCurveNear(&canvas, image, 2, 0));
    QVERIFY(plotImageHasCurveNear(&canvas, image, 2, 4.5));
    QVERIFY(plotImageHasCurveNear(&canvas, image, -3, 4));
    QVERIFY(!plotImageHasCurveNear(&canvas, image, -3, 3));
    QVERIFY(plotImageHasCurveNear(&canvas, image, -6, -4));
    QVERIFY(plotImageHasCurveNear(&canvas, image, -8, -6));
    QVERIFY(!plotImageHasCurveNear(&canvas, image, -6, -6));
    // The polylines stay apart.
    QVERIFY(!plotImageHasCurveNear(&canvas, image, 0, 0));
    QVERIFY(!plotImageHasCurveNear(&canvas, image, -0.5, 4.5));
}

void TestPlotsUi::plots_draw_equations_in_x_and_y()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x^2 + y^2 = 1"), QStringLiteral("x = 3"),
                                 QStringLiteral("x * y = 1")}),
                       plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    // The fields take functions and equations alike, without a label.
    for (const QLabel* label : plots.findChildren<QLabel*>())
        QVERIFY2(!label->text().contains(MathDsl::Equals), qPrintable(label->text()));

    const double d = std::sqrt(0.5);
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        // A closed curve with two values of y for each x.
        return plotImageHasCurveNear(canvas, image, 1, 0) && plotImageHasCurveNear(canvas, image, 0, 1)
            && plotImageHasCurveNear(canvas, image, -1, 0) && plotImageHasCurveNear(canvas, image, 0, -1)
            && plotImageHasCurveNear(canvas, image, d, d) && plotImageHasCurveNear(canvas, image, -d, -d)
            // A vertical line.
            && plotImageHasCurveNear(canvas, image, 3, -3.5, 1) && plotImageHasCurveNear(canvas, image, 3, 0, 1)
            && plotImageHasCurveNear(canvas, image, 3, 3.5, 1)
            // Two branches.
            && plotImageHasCurveNear(canvas, image, 2, 0.5, 2) && plotImageHasCurveNear(canvas, image, 0.5, 2, 2)
            && plotImageHasCurveNear(canvas, image, -2, -0.5, 2) && plotImageHasCurveNear(canvas, image, -0.5, -2, 2);
    };
    QTRY_VERIFY(drawn());
    // Wait for the full pass, which replaces the preview.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(drawn());
    const QImage image = canvas->grab().toImage();
    QVERIFY(!plotImageHasCurveNear(canvas, image, 0, 0));
    QVERIFY(!plotImageHasCurveNear(canvas, image, 0.5, 0));
    QVERIFY(!plotImageHasCurveNear(canvas, image, 2.5, 0, 1));
    QVERIFY(!plotImageHasCurveNear(canvas, image, 1, -1, 2));
    QVERIFY(!plotImageHasCurveNear(canvas, image, -1, 1, 2));
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
}

void TestPlotsUi::plots_draw_equations_without_false_lines()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // F changes sign at the poles of tan without a zero there.
    plots.restoreState(plotRows({QStringLiteral("tan(x) - y = 0")}), independentPlotView(-1, 4, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    const auto hasCurveNear = [canvas](double x, double y) { return plotHasCurveNear(canvas, x, y); };
    const double pi = std::acos(-1.0);

    const auto branches = [&]() {
        return hasCurveNear(pi / 2 - std::atan(1 / 9.0), 9) && hasCurveNear(pi / 2 + std::atan(1 / 9.0), -9)
            && hasCurveNear(0, 0) && hasCurveNear(pi, 0);
    };
    QTRY_VERIFY(branches());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(branches());
    QVERIFY(!hasCurveNear(pi / 2, 0));
    QVERIFY(!hasCurveNear(pi / 2, 5));
    QVERIFY(!hasCurveNear(pi / 2, -5));

    // Jumps of F along whole values of x.
    canvas->setRange({-0.75, 3.25, -1.5, 4.5});
    input->setText(QStringLiteral("floor(x) - y = 0"));
    const auto steps = [&]() { return hasCurveNear(0.5, 0) && hasCurveNear(1.5, 1) && hasCurveNear(2.5, 2); };
    QTRY_VERIFY(steps());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(steps());
    QVERIFY(!hasCurveNear(1, 0.5));
    QVERIFY(!hasCurveNear(2, 1.5));

    // A curve that crosses itself.
    canvas->setRange({-2, 2, -2, 2});
    input->setText(QStringLiteral("x^2 = y^2"));
    const auto crossing = [&]() {
        return hasCurveNear(0, 0) && hasCurveNear(1, 1) && hasCurveNear(-1, 1) && hasCurveNear(1, -1)
            && hasCurveNear(-1, -1);
    };
    QTRY_VERIFY(crossing());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(crossing());
    QVERIFY(!hasCurveNear(1, 0));
    QVERIFY(!hasCurveNear(0, 1));

    // Zeros without a sign change.
    input->setText(QStringLiteral("(x^2 + y^2 - 1)^2 = 0"));
    const auto circle = [&]() {
        return hasCurveNear(1, 0) && hasCurveNear(0, 1) && hasCurveNear(-1, 0) && hasCurveNear(0, -1);
    };
    QTRY_VERIFY(circle());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(circle());
    QVERIFY(!hasCurveNear(0, 0));
    QVERIFY(input->accessibleDescription().isEmpty());
}

void TestPlotsUi::plots_keep_axis_scales_for_equations()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x^2 / 9 + y^2 / 4 = 1")}), plotView(-4, 4, -2.5, 2.5));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto ellipse = [&]() {
        const QImage image = canvas->grab().toImage();
        return plotImageHasCurveNear(canvas, image, 3, 0) && plotImageHasCurveNear(canvas, image, -3, 0)
            && plotImageHasCurveNear(canvas, image, 0, 2) && plotImageHasCurveNear(canvas, image, 0, -2)
            && plotImageHasCurveNear(canvas, image, 1.5, std::sqrt(3.0));
    };
    QTRY_VERIFY(ellipse());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(ellipse());
    QVERIFY(!plotHasCurveNear(canvas, 1.5, 1));
    QVERIFY(!plotHasCurveNear(canvas, 2, 2));

    // The same equation in a view with the other scale.
    canvas->setRange({-8, 8, -2.1, 2.1});
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 0, 2) && plotHasCurveNear(canvas, 3, 0), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plotHasCurveNear(canvas, 0, 2) && plotHasCurveNear(canvas, 3, 0) && plotHasCurveNear(canvas, -3, 0));
    QVERIFY(!plotHasCurveNear(canvas, 0, 1));
}

void TestPlotsUi::plots_explain_equations_without_points()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && error);
    canvas->setRange({-4, 4, -4, 4});
    const QImage empty = canvas->grab().toImage();

    const QList<std::pair<QString, QString>> messages{
        {QStringLiteral("x^2 + y^2 = -1"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("1 = 0"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("1/x = 0"), QStringLiteral("No solution detected in the visible range.")},
        // Small values are not zero.
        {QStringLiteral("1e-30 = 0"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("x^2 + y^2 + 1e-30 = 0"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("exp(-1000) = 0"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("x = y = 1"), QStringLiteral("Enter = only once and without <, <=, > or >=. Only inequalities form chains.")},
        {QStringLiteral("0 < x = 1"), QStringLiteral("Enter = only once and without <, <=, > or >=. Only inequalities form chains.")},
        {QStringLiteral("x^2 + y^2 ="), QStringLiteral("Enter an expression on both sides of the sign.")},
        {QStringLiteral(">= y"), QStringLiteral("Enter an expression on both sides of the sign.")},
        {QStringLiteral("0 < x <"), QStringLiteral("Enter an expression on both sides of each sign.")},
        {QStringLiteral("< x ≤ 1"), QStringLiteral("Enter an expression on both sides of each sign.")},
        {QStringLiteral("1 < x <= 1"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("0 < y < nosuchname"), QStringLiteral("unknown")},
        {QStringLiteral("x^2 + y^2 < 0"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("x^2 + z^2 = 1"), QStringLiteral("unknown")},
    };
    for (const auto& [expression, message] : messages) {
        input->setText(expression);
        QTRY_VERIFY2(error->text().contains(message), qPrintable(expression + QStringLiteral(" → ") + error->text()));
        QCOMPARE(input->accessibleDescription(), error->text());
        QCOMPARE(canvas->grab().toImage(), empty);
    }

    // With y alone on one side, the equation is a function of x.
    input->setText(QStringLiteral("y = x^2 - 1"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 0, -1) && plotHasCurveNear(canvas, 1.5, 1.25), samplingWaitMs);
    QVERIFY(error->text().isEmpty());
    input->setText(QStringLiteral("sin(x) = y"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, std::acos(-1.0) / 2, 1), samplingWaitMs);
    QVERIFY(error->text().isEmpty());
}

void TestPlotsUi::plots_fill_areas_where_equations_always_hold()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && error);
    canvas->setRange({-4, 4, -4, 4});
    const auto filled = [&](const QImage& image, double x, double y) {
        return qAbs(plotImageFillAt(canvas, image, x, y) - 1) < 0.25;
    };

    // Every point solves 0 = 0.
    input->setText(QStringLiteral("0 = 0"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QImage image = canvas->grab().toImage();
    for (const QPointF& point : {QPointF(2.37, 1.53), QPointF(-2.63, -1.47),
                                QPointF(1.29, -3.13), QPointF(-3.31, 2.71)})
        QVERIFY2(filled(image, point.x(), point.y()), qPrintable(QStringLiteral("%1, %2").arg(point.x()).arg(point.y())));
    QVERIFY(error->text().isEmpty());

    // Every point except those where x = 0.5, which have no value.
    input->setText(QStringLiteral("(x - 0.5)/(x - 0.5) = 1"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(filled(image, 0.13, 2.37) && filled(image, 0.87, 2.37)
            && filled(image, -2.63, -1.47) && filled(image, 2.29, -3.13));
    QVERIFY(error->text().isEmpty());
    // The line x = 0.5 is left out of the area: the fill reaches it from
    // both sides, and a dashed line marks it.
    const int reach = 4 * int(std::ceil(image.devicePixelRatio()));
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    for (double y : {-2.63, 1.47, 3.13}) {
        for (const int dx : {-reach, reach}) {
            const double fill = plotImageFillAt(canvas, image, 0.5, y, dx);
            QVERIFY2(qAbs(fill - 1) < 0.25, qPrintable(QStringLiteral("%1 at y = %2, %3").arg(fill).arg(y).arg(dx)));
        }
        // Check a stretch of the boundary so it does not matter where a dash starts.
        const double share = plotImageShareAlongX(canvas, image, 0.5, y - 0.4, y + 0.4, pen);
        QVERIFY2(share > 0.3 && share < 0.8,
                 qPrintable(QStringLiteral("%1 at y = %2").arg(share).arg(y)));
    }
}

void TestPlotsUi::plots_finish_slow_equations_with_bigger_cells()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(420, 440);
    const auto equation = [](int terms) -> QString {
        QString text = QStringLiteral("sin(3x) + sin(3y) = 0 * (0");
        for (int k = 0; k < terms; ++k)
            text += QStringLiteral(" + erf(x + %1)").arg(k % 16);
        return text + QLatin1Char(')');
    };
    // Choose the number of terms so that a value takes about 0.15 ms on this
    // machine. The smallest cells then do not fit in the time limit of the
    // pass, while the bigger ones need less than half of it. With a fixed
    // number of terms, a slow machine has no time for the bigger cells either.
    constexpr double valueNs = 150000.0 * PlotSampler::timeScale;
    constexpr int timedTerms = 16;
    constexpr int timedValues = 101;
    double timedNs = 0;
    {
        Evaluator source;
        source.initializeBuiltInVariables();
        for (const char* name : {"x", "y"})
            source.setVariable(QLatin1String(name), Quantity(0), Variable::BuiltIn);
        PlotChain chain;
        chain.setUp(PlotEquation::parse(equation(timedTerms), source), source);
        const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
        // The first value also computes constants that later values reuse.
        QVERIFY(chain.evaluate(0, 0, QDeadlineTimer(QDeadlineTimer::Forever)));
        QElapsedTimer timer;
        timer.start();
        for (int k = 0; k < timedValues; ++k)
            QVERIFY(chain.evaluate(-10 + 0.2 * k, 1, QDeadlineTimer(QDeadlineTimer::Forever)));
        timedNs = double(timer.nsecsElapsed()) / timedValues;
    }
    const int terms = int(qBound(1.0, timedTerms * valueNs / timedNs, 64.0));
    plots.restoreState(plotRows({equation(terms)}), plotView(-10, 10, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* error = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && error);
    // Lines y = -x + 2 pi k / 3 and y = x + pi / 3 + 2 pi k / 3.
    const double third = std::acos(-1.0) / 3;
    // Bigger cells bend the lines a little, the more the slower the
    // machine, so look a few pixels around each point.
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const auto lineNear = [&](const QImage& image, double x, double y) {
        const QPoint center = (plotPixel(canvas, x, y) * image.devicePixelRatio()).toPoint();
        for (int dy = -6; dy <= 6; ++dy) {
            for (int dx = -6; dx <= 6; ++dx) {
                const QColor color = image.pixelColor(center + QPoint(dx, dy));
                if (qAbs(color.red() - pen.red()) + qAbs(color.green() - pen.green())
                        + qAbs(color.blue() - pen.blue()) < 50) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        return lineNear(image, 1, -1) && lineNear(image, -3, 3 + 2 * third) && lineNear(image, 2, 2 + third)
            && lineNear(image, -4, -4 + 3 * third);
    };
    // The full pass ends after 4 seconds of evaluations, with bigger cells
    // and a note instead of an error. The time limit counts only the
    // evaluations, so a slow machine takes longer in all. Checking the
    // image only at the end leaves all the time to sampling.
    QVERIFY(QTest::qWaitFor([&]() { return !plots.samplingPending(); }, 2 * samplingWaitMs));
    QVERIFY(drawn());
    QCOMPARE(error->text(), QStringLiteral("Sampling limit reached. Some curve details may be missing."));
}

void TestPlotsUi::plots_note_when_equations_reach_the_sampling_limit()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("sin(x) + sin(y) = 0")}), independentPlotView(-100, 100, -100, 100));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && message && input);
    const QString note = QStringLiteral("Sampling limit reached. Some curve details may be missing.");
    // So many crossings that the cells cannot get as small as a pixel. The
    // curve shows, with a note.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(message->text(), note);
    QCOMPARE(input->accessibleDescription(), note);
    // A point of the line y = -x.
    QVERIFY(plotImageHasCurveNear(canvas, canvas->grab().toImage(), 20.3, -20.3));

    // The focused row shows its own message.
    QTest::keyClick(input, Qt::Key_Return);
    QLineEdit* second = nullptr;
    for (QLineEdit* field : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"))) {
        if (field != input)
            second = field;
    }
    QVERIFY(second);
    QTRY_VERIFY(second->hasFocus());
    QVERIFY(message->text().isEmpty());
    second->setText(QStringLiteral("x = y = 1"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QString error = QStringLiteral("Enter = only once and without <, <=, > or >=. Only inequalities form chains.");
    QCOMPARE(message->text(), error);
    QCOMPARE(second->accessibleDescription(), error);
    QCOMPARE(input->accessibleDescription(), note);
    second->clear();
    QTRY_VERIFY_WITH_TIMEOUT(message->text().isEmpty(), samplingWaitMs);
    input->setFocus();
    QTRY_COMPARE(message->text(), note);

    // At this zoom, only the branch y = -x is in view.
    canvas->setRange({-1, 1, -1, 1});
    QVERIFY(plots.samplingPending());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY2(message->text().isEmpty(), qPrintable(message->text()));
    QVERIFY(input->accessibleDescription().isEmpty());
    QVERIFY(plotImageHasCurveNear(canvas, canvas->grab().toImage(), 0.5, -0.5));
}

void TestPlotsUi::plots_fill_inequalities_with_dashed_or_solid_boundaries()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x < 1")}), plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const auto filled = [&](const QImage& image) {
        return colorsMatch(plotImageColorAt(canvas, image, -2.37, 1.31), fill)
            && colorsMatch(plotImageColorAt(canvas, image, 0.63, -2.71), fill)
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, 1.31), base)
            && colorsMatch(plotImageColorAt(canvas, image, 1.37, -2.71), base);
    };
    // The region of a strict inequality has a dashed boundary, which is not
    // part of it.
    QTRY_VERIFY(filled(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QImage image = canvas->grab().toImage();
    QVERIFY(filled(image));
    const double dashed = plotImageShareAlongX(canvas, image, 1, -3.3, 3.3, pen);
    QVERIFY2(dashed > 0.3 && dashed < 0.8, qPrintable(QString::number(dashed)));
    QVERIFY(message->text().isEmpty());

    // An inclusive inequality has a solid boundary.
    input->setText(QStringLiteral("x <= 1"));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageShareAlongX(canvas, canvas->grab().toImage(), 1, -3.3, 3.3, pen) > 0.9, samplingWaitMs);
    QVERIFY(filled(canvas->grab().toImage()));

    // Greater than fills the other side.
    input->setText(QStringLiteral("1 > x"));
    QTRY_VERIFY(filled(canvas->grab().toImage()));
    input->setText(QStringLiteral("x >= 1"));
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), 2.37, 1.31), fill));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31), base));

    // A point left out of a region is an open circle, and a point that is
    // all of the region is a dot.
    input->setText(QStringLiteral("x^2 + y^2 > 0"));
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31), fill));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    // The ring has a radius of 3 pixels.
    const double unitsPerPixel = canvas->range().width() / canvas->graphRect().width();
    int ring = 0;
    for (int angle = 0; angle < 360; angle += 15) {
        const double radians = angle * std::acos(-1.0) / 180;
        ring += colorsMatch(plotImageColorAt(canvas, image, 3 * unitsPerPixel * std::cos(radians),
                                             3 * unitsPerPixel * std::sin(radians)), pen, 120);
    }
    QVERIFY2(ring >= 8, qPrintable(QString::number(ring)));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, 0, 0), base));
    input->setText(QStringLiteral("x^2 + y^2 <= 0"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasDotNear(canvas, 0, 0), samplingWaitMs);
    QVERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31), base));
}

void TestPlotsUi::plots_fill_inequalities_only_where_defined()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("y < sqrt(x)")}), plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    // sqrt(x) has no value left of the Y axis, so neither has the region.
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), 2.37, -2.13), fill));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QImage image = canvas->grab().toImage();
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, 0.13, -0.53), fill));
    for (const QPointF& point : {QPointF(-2.37, -2.13), QPointF(-0.13, -3.53), QPointF(-3.21, 1.13)})
        QVERIFY2(colorsMatch(plotImageColorAt(canvas, image, point.x(), point.y()), base), qPrintable(QString::number(point.x())));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, 2.37, 2.13), base));

    // Across a pole, the regions on both sides end at it, with a dashed
    // line where the region changes there, since the pole has no value.
    input->setText(QStringLiteral("y > 1/x"));
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), 0.21, 3.71), base));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, -0.07, 3.71), fill));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, 0.07, -3.71), base));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, -0.07, -3.71), fill));
    const double dashed = plotImageShareAlongX(canvas, image, 0, -3.3, 3.3, pen);
    QVERIFY2(dashed > 0.3 && dashed < 0.8, qPrintable(QString::number(dashed)));
}

void TestPlotsUi::plots_draw_several_inequalities()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x < 1"), QStringLiteral("y < 1")}), plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor first = blended(base, PlotCanvas::curvePen(0, canvas->palette()).color(), PlotCanvas::defaultFillOpacity);
    const QColor second = blended(base, PlotCanvas::curvePen(1, canvas->palette()).color(), PlotCanvas::defaultFillOpacity);
    const QColor both = blended(first, PlotCanvas::curvePen(1, canvas->palette()).color(), PlotCanvas::defaultFillOpacity);
    // Each region has its own color, and both show where they overlap.
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        return colorsMatch(plotImageColorAt(canvas, image, -2.37, 2.31), first)
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, -2.31), second)
            && colorsMatch(plotImageColorAt(canvas, image, -2.37, -2.31), both)
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, 2.31), base);
    };
    QTRY_VERIFY(drawn());

    // Colors and opacities of their own blend the same way.
    const QColor red(255, 0, 0);
    const QColor blue(0, 0, 255);
    QJsonArray rows{QJsonObject{{QStringLiteral("expression"), QStringLiteral("x < 1")},
                                {QStringLiteral("visible"), true},
                                {QStringLiteral("color"), red.name()},
                                {QStringLiteral("fillOpacity"), 0.5}},
                    QJsonObject{{QStringLiteral("expression"), QStringLiteral("y < 1")},
                                {QStringLiteral("visible"), true},
                                {QStringLiteral("color"), blue.name()},
                                {QStringLiteral("fillOpacity"), 0.2}}};
    plots.restoreState(rows, plotView(-4, 4, -4, 4));
    const auto colored = [&]() {
        const QImage image = canvas->grab().toImage();
        return colorsMatch(plotImageColorAt(canvas, image, -2.37, 2.31), blended(base, red, 0.5))
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, -2.31), blended(base, blue, 0.2))
            && colorsMatch(plotImageColorAt(canvas, image, -2.37, -2.31), blended(blended(base, red, 0.5), blue, 0.2))
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, 2.31), base);
    };
    QTRY_VERIFY(colored());
}

void TestPlotsUi::plots_fill_inequality_chains()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("-1 < x <= 1")}), independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const auto at = [&](const QImage& image, double x, double y) { return plotImageColorAt(canvas, image, x, y); };
    // A chain fills where all of its comparisons hold.
    const auto strip = [&](const QImage& image) {
        return colorsMatch(at(image, 0.37, 1.31), fill) && colorsMatch(at(image, -0.63, -2.71), fill)
            && colorsMatch(at(image, -2.37, 1.31), base) && colorsMatch(at(image, 2.37, -2.71), base);
    };
    // The boundary of the strict comparison is dashed, and the other solid.
    const auto styled = [&](const QImage& image) {
        const auto boundary = [&](double x) {
            return plotImageShareAlong(canvas, image, plotLine(canvas, {x, -3.3}, {x, 3.3}), pen);
        };
        const double dashed = boundary(-1);
        return dashed > 0.3 && dashed < 0.8 && boundary(1) > 0.9;
    };
    QTRY_VERIFY(strip(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QImage image = canvas->grab().toImage();
    QVERIFY(strip(image));
    QVERIFY(styled(image));
    QVERIFY(message->text().isEmpty());

    // The same with the relations reversed, in Unicode.
    input->setText(QStringLiteral("1 ≥ x > -1"));
    QTRY_VERIFY(strip(canvas->grab().toImage()) && styled(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // A solid inner and a dashed outer circle.
    input->setText(QStringLiteral("1 ≤ x^2 + y^2 < 4"));
    // Points along a circle, each with a pixel of slack across the curve,
    // since a curved stroke has smooth edges. Gaps between dashes still
    // count.
    const double unitsPerPixel = canvas->range().width() / canvas->graphRect().width();
    const auto shareAlongCircle = [&](const QImage& image, double radius) {
        int matching = 0;
        constexpr int points = 360;
        for (int k = 0; k < points; ++k) {
            const double angle = 2 * std::acos(-1.0) * k / points;
            bool found = false;
            for (double slack : {0.0, -0.5, 0.5, -1.0, 1.0}) {
                const double r = radius + slack * unitsPerPixel;
                found = found || colorsMatch(at(image, r * std::cos(angle), r * std::sin(angle)), pen, 60);
            }
            matching += found;
        }
        return double(matching) / points;
    };
    const auto annulus = [&](const QImage& image) {
        return colorsMatch(at(image, 1.03, 1.03), fill) && colorsMatch(at(image, 0.13, 0.21), base)
            && colorsMatch(at(image, 2.03, 2.03), base);
    };
    QTRY_VERIFY(annulus(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(annulus(image));
    QVERIFY2(shareAlongCircle(image, 1) > 0.9, qPrintable(QString::number(shareAlongCircle(image, 1))));
    const double outer = shareAlongCircle(image, 2);
    QVERIFY2(outer > 0.3 && outer < 0.8, qPrintable(QString::number(outer)));

    // Only the parts that bound the region show: here x > 0 alone.
    input->setText(QStringLiteral("0 < x > -1"));
    QTRY_VERIFY(colorsMatch(at(canvas->grab().toImage(), -0.53, 1.31), base));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(colorsMatch(at(image, 0.53, 1.31), fill));
    QVERIFY(!plotImageHasCurveNear(canvas, image, -1, 0.5) && !plotImageHasCurveNear(canvas, image, -1, -2.5));
    const double remainingEdge = plotImageShareAlongX(canvas, image, 0, -3.3, 3.3, pen);
    QVERIFY2(remainingEdge > 0.3 && remainingEdge < 0.8, qPrintable(QString::number(remainingEdge)));

    // A comparison zero everywhere holds everywhere for <=, so this strip
    // keeps its dashed edges.
    input->setText(QStringLiteral("0 < x <= x < 1"));
    // The share of points along a line where it has the pen color, with a
    // pixel of slack across it, since edges along an axis lie on top of it.
    // Gaps between dashes still count.
    const auto shareAlong = [&](const QImage& image, const QPointF& from, const QPointF& to) {
        const QPointF along = to - from;
        const QPointF across = QPointF(-along.y(), along.x()) / std::hypot(along.x(), along.y()) * unitsPerPixel;
        int matching = 0;
        constexpr int points = 200;
        for (int k = 0; k < points; ++k) {
            const QPointF point = from + along * (double(k) / (points - 1));
            bool found = false;
            for (double slack : {0.0, -0.5, 0.5, -1.0, 1.0}) {
                const QPointF probe = point + across * slack;
                found = found || colorsMatch(at(image, probe.x(), probe.y()), pen, 60);
            }
            matching += found;
        }
        return double(matching) / points;
    };
    const auto dashedAlong = [&](const QImage& image, const QPointF& from, const QPointF& to) {
        const double share = shareAlong(image, from, to);
        return share > 0.3 && share < 0.8;
    };
    const auto openStrip = [&](const QImage& image) {
        const double left = shareAlong(image, {0, -3.3}, {0, 3.3});
        const double right = shareAlong(image, {1, -3.3}, {1, 3.3});
        return colorsMatch(at(image, 0.53, 1.31), fill) && colorsMatch(at(image, -0.53, 1.31), base)
            && colorsMatch(at(image, 1.53, 1.31), base) && left > 0.3 && left < 0.8 && right > 0.3 && right < 0.8;
    };
    QTRY_VERIFY(openStrip(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // A comparison far larger than the other keeps its size, and its edge.
    input->setText(QStringLiteral("0 < x < 1e400*y"));
    const auto quadrant = [&](const QImage& image) {
        return colorsMatch(at(image, 1.37, 1.31), fill) && colorsMatch(at(image, 1.37, -1.31), base)
            && colorsMatch(at(image, -1.37, 1.31), base) && dashedAlong(image, {0.3, 0}, {3.3, 0})
            && dashedAlong(image, {0, 0.3}, {0, 3.3});
    };
    QTRY_VERIFY(quadrant(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(quadrant(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // A chain that holds only on a line draws that line, solid, and one
    // that leaves it out draws nothing.
    input->setText(QStringLiteral("1 <= x <= 1"));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageShareAlongX(canvas, canvas->grab().toImage(), 1, -3.3, 3.3, pen) > 0.9, samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(colorsMatch(at(image, 0.37, 1.31), base) && colorsMatch(at(image, 2.37, 1.31), base));
    QVERIFY(message->text().isEmpty());
    input->setText(QStringLiteral("1 < x <= 1"));
    QTRY_COMPARE(message->text(), QStringLiteral("No solution detected in the visible range."));
    QVERIFY(!plotImageHasCurveNear(canvas, canvas->grab().toImage(), 1, 0.5));
}

void TestPlotsUi::plots_fill_joined_conditions()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(x > 0 and y > 0) or (x < 0 and y < 0)")}), plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const auto at = [&](const QImage& image, double x, double y) { return plotImageColorAt(canvas, image, x, y); };
    // Two opposite quadrants.
    const auto quadrants = [&](const QImage& image) {
        return colorsMatch(at(image, 1.37, 1.31), fill) && colorsMatch(at(image, -1.37, -1.31), fill)
            && colorsMatch(at(image, -1.37, 1.31), base) && colorsMatch(at(image, 1.37, -1.31), base);
    };
    QTRY_VERIFY(quadrants(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(quadrants(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // A disk with a square hole, whose edge the region keeps.
    input->setText(QStringLiteral("x^2 + y^2 < 9 and not (-1 < x < 1 and -1 < y < 1)"));
    const auto holed = [&](const QImage& image) {
        return colorsMatch(at(image, 2.03, 0.37), fill) && colorsMatch(at(image, 0.13, 0.21), base)
            && colorsMatch(at(image, 3.03, 3.03), base) && colorsMatch(at(image, -0.37, -2.03), fill);
    };
    QTRY_VERIFY(holed(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QImage image = canvas->grab().toImage();
    QVERIFY(holed(image));
    QVERIFY(plotImageShareAlongX(canvas, image, 1, -0.8, 0.8, pen) > 0.9);
    QVERIFY(message->text().isEmpty());

    // Only the arcs of the circle in those quadrants.
    input->setText(QStringLiteral("x^2 + y^2 = 4 and ((x > 0 and y > 0) or (x < 0 and y < 0))"));
    const double root = std::sqrt(2.0);
    const auto arcs = [&](const QImage& image) {
        return plotImageHasCurveNear(canvas, image, root, root) && plotImageHasCurveNear(canvas, image, -root, -root)
            && !plotImageHasCurveNear(canvas, image, -root, root) && !plotImageHasCurveNear(canvas, image, root, -root)
            && colorsMatch(at(image, 0.37, 0.41), base);
    };
    QTRY_VERIFY(arcs(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(arcs(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // not applies to the whole inequality after it, so this is x >= 1.
    input->setText(QStringLiteral("not (x) < 1"));
    const auto right = [&](const QImage& image) {
        return colorsMatch(at(image, 2.03, 0.37), fill) && colorsMatch(at(image, 0.37, 0.53), base)
            && plotImageShareAlongX(canvas, image, 1, -3.3, 3.3, pen) > 0.9;
    };
    QTRY_VERIFY(right(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());

    // Two curves that only cross.
    input->setText(QStringLiteral("x^2 + y^2 = 4 and y = x"));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageHasCurveNear(canvas, canvas->grab().toImage(), root, root), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    image = canvas->grab().toImage();
    QVERIFY(plotImageHasCurveNear(canvas, image, -root, -root));
    QVERIFY(!plotImageHasCurveNear(canvas, image, 0, 2) && !plotImageHasCurveNear(canvas, image, 0.5, 0.5));
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_explain_wrong_joined_conditions()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && error);
    canvas->setRange({-4, 4, -4, 4});
    const QImage empty = canvas->grab().toImage();
    const QString missing = QStringLiteral("Enter an equation or inequality on both sides of and, or and xor, "
                                           "after not, and in each pair of parentheses.");
    const QString notCondition
        = QStringLiteral("Use and, or, xor and not only with equations and inequalities, such as x > 0 and y < 1.");
    const QList<std::pair<QString, QString>> messages{
        {QStringLiteral("x > 0 and"), missing},
        {QStringLiteral("or y < 1"), missing},
        {QStringLiteral("not"), missing},
        {QStringLiteral("x > 0 and y"), notCondition},
        {QStringLiteral("x and y"), notCondition},
        {QStringLiteral("(x > 0) (y > 0)"), QStringLiteral("Join equations and inequalities with and, or or xor.")},
        {QStringLiteral("sin(x > 0) < 1"),
         QStringLiteral("Use <, >, = and the other signs only between expressions, not inside a function or a "
                        "calculation.")},
        {QStringLiteral("(x > 0)) or y < 0"), QStringLiteral("Remove the ) that has no matching (.")},
        {QStringLiteral("x > 0 or y = x = 1"),
         QStringLiteral("Enter = only once and without <, <=, > or >=. Only inequalities form chains.")},
        {QStringLiteral("x > 0 and < 1"), QStringLiteral("Enter an expression on both sides of each sign.")},
        {QStringLiteral("x > 0 and y < 0 and x < -1"), QStringLiteral("No solution detected in the visible range.")},
        {QStringLiteral("x > 0 and y < nosuchname"), QStringLiteral("unknown")},
    };
    for (const auto& [expression, message] : messages) {
        input->setText(expression);
        QTRY_VERIFY2(error->text().contains(message), qPrintable(expression + QStringLiteral(" → ") + error->text()));
        QCOMPARE(input->accessibleDescription(), error->text());
        QCOMPARE(canvas->grab().toImage(), empty);
    }
}

void TestPlotsUi::plots_draw_solution_sets_of_any_kind()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x - x = 0 and x^2 + y^2 < 4")}), independentPlotView(-6, 6, -6, 6));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const auto at = [&](const QImage& image, double x, double y) { return plotImageColorAt(canvas, image, x, y); };
    // Slow machines can need longer for a full pass.
    const auto settled = [&](const std::function<bool(const QImage&)>& check) {
        if (!QTest::qWaitFor([&]() { return check(canvas->grab().toImage()); }, samplingWaitMs))
            return false;
        if (!QTest::qWaitFor([&]() { return !plots.samplingPending(); }, samplingWaitMs))
            return false;
        return check(canvas->grab().toImage());
    };

    // An equation that holds everywhere leaves the disk.
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.37, 0.41), fill) && colorsMatch(at(image, 3.03, 3.03), base);
    }));
    QVERIFY(message->text().isEmpty());

    // An equation that holds on a strip.
    input->setText(QStringLiteral("floor(x) = 0 and 0 < y < 2"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.53, 1.03), fill) && colorsMatch(at(image, 1.53, 1.03), base)
            && colorsMatch(at(image, -0.53, 1.03), base) && colorsMatch(at(image, 0.53, 3.03), base);
    }));
    QVERIFY(message->text().isEmpty());

    // The whole plane, without a line along the zeros of F.
    input->setText(QStringLiteral("-(y-x)^2 <= 0"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.53, 1.03), fill) && colorsMatch(at(image, -2.53, 3.03), fill)
            && !plotImageHasCurveNear(canvas, image, 1.5, 1.5) && !plotImageHasCurveNear(canvas, image, -2, -2);
    }));
    QVERIFY(message->text().isEmpty());
    input->setText(QStringLiteral("x - x = 0"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.53, 1.03), fill) && colorsMatch(at(image, -5.53, -5.03), fill);
    }));
    QVERIFY(message->text().isEmpty());

    // sqrt(x) has no value for x < 0, where x < 0 alone decides.
    input->setText(QStringLiteral("x < 0 or sqrt(x) > 2"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, -2.03, 1.03), fill) && colorsMatch(at(image, 5.03, 1.03), fill)
            && colorsMatch(at(image, 2.03, 1.03), base);
    }));
    QVERIFY(message->text().isEmpty());

    // Not adds no points without a value, and both edges are solid.
    input->setText(QStringLiteral("not (sqrt(x) > 2)"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 2.03, 1.03), fill) && colorsMatch(at(image, -2.03, 1.03), base)
            && colorsMatch(at(image, 5.03, 1.03), base) && plotImageShareAlongX(canvas, image, 0, -5, 5, pen) > 0.9
            && plotImageShareAlongX(canvas, image, 4, -5, 5, pen) > 0.9;
    }));
    QVERIFY(message->text().isEmpty());

    // Nothing at all.
    input->setText(QStringLiteral("x < 0 and sqrt(x) > 2"));
    QTRY_COMPARE(message->text(), QStringLiteral("No solution detected in the visible range."));
    input->setText(QStringLiteral("x - x = 1"));
    QTRY_COMPARE(message->text(), QStringLiteral("No solution detected in the visible range."));

    // An equation that holds where both sides have a value fills that area,
    // with a solid edge where the edge keeps a value, as sqrt(0), and a
    // dashed one where it does not, as ln(0).
    const auto solid = [&](const QImage& image, double x) {
        return plotImageShareAlongX(canvas, image, x, -5, 5, pen) > 0.9;
    };
    const auto dashed = [&](const QImage& image, double x) {
        const double share = plotImageShareAlongX(canvas, image, x, -5, 5, pen);
        return share > 0.3 && share < 0.85;
    };
    input->setText(QStringLiteral("sqrt(x) = sqrt(x)"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 2.03, 1.03), fill) && colorsMatch(at(image, -2.03, 1.03), base)
            && solid(image, 0);
    }));
    input->setText(QStringLiteral("ln(x) = ln(x)"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 2.03, 1.03), fill) && colorsMatch(at(image, -2.03, 1.03), base)
            && dashed(image, 0);
    }));
    QVERIFY(message->text().isEmpty());

    // The edges of an area at jumps: floor(x) is 0 at x = 0 and 1 at x = 1.
    input->setText(QStringLiteral("floor(x) = 0"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.53, 1.03), fill) && colorsMatch(at(image, -0.53, 1.03), base)
            && colorsMatch(at(image, 1.53, 1.03), base) && solid(image, 0) && dashed(image, 1);
    }));

    // A line without a value, left out on both sides.
    input->setText(QStringLiteral("x/x = 1"));
    QVERIFY(settled([&](const QImage& image) {
        return colorsMatch(at(image, 0.13, 1.03), fill) && colorsMatch(at(image, -0.13, 1.03), fill)
            && dashed(image, 0);
    }));
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_keep_narrow_boundaries_during_navigation()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 580);
    plots.restoreState(plotRows({QStringLiteral("x^2 < y^2 < x^2 + 1")}),
                       independentPlotView(-90, 90, -100, 100));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const auto arm = [&](const QImage& image, double slope, double from, double to) {
        const auto line = plotLine(canvas, {from, slope * from}, {to, slope * to});
        const double share = plotImageShareAlong(canvas, image, line, pen);
        return share > 0.25 && share < 0.9;
    };
    const auto allArms = [&]() {
        const QImage image = canvas->grab().toImage();
        return arm(image, 1, -88, -67) && arm(image, -1, -88, -67)
            && arm(image, 1, 67, 88) && arm(image, -1, 67, 88);
    };
    QTRY_VERIFY(allArms());
    QVERIFY(message->text().isEmpty());

    // Pan and resize to a part of the upper arm that was outside the view.
    canvas->navigateTo({70, 100, 66, 104});
    plots.resize(530, 720);
    QTRY_VERIFY(arm(canvas->grab().toImage(), 1, 91, 99));
    QVERIFY(message->text().isEmpty());

    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    QVERIFY(canvas->setAxes(logLog, {0.5, 100, 0.5, 100}));
    QTRY_VERIFY(arm(canvas->grab().toImage(), 1, 20, 90));
    const PlotRange before = canvas->range();
    scrollPlot(canvas, plotPixel(canvas, 20, 20), 120);
    QVERIFY(canvas->range().width() < before.width());
    QTRY_VERIFY(arm(canvas->grab().toImage(), 1, 11, 30));
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_use_coverage_for_narrow_regions_and_overlapping_strokes()
{
    PlotCanvas canvas(nullptr);
    canvas.setGrid(Settings::PlotsGridNone);
    canvas.resize(540, 380);
    canvas.setRange({1, 5, 1, 5});
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    const QRectF graph = canvas.graphRect();
    const QImage empty = canvas.grab().toImage();
    const double dpr = empty.devicePixelRatio();
    const QPoint pixel(int(graph.center().x() * dpr), int(graph.center().y() * dpr));
    const double unitsPerDevicePixel = canvas.range().width() / (graph.width() * dpr);
    const double x = canvas.range().xMin + ((pixel.x() + 0.5) / dpr - graph.left()) * canvas.range().width()
        / graph.width();
    const QColor base = empty.pixelColor(pixel);

    // Cover a quarter of a pixel with the fill and leave the neighboring
    // pixels uncovered. There is no stroke to hide the fill.
    PlotCanvas::Curve curve{0, {}, true};
    curve.color = QColor(187, 39, 67);
    curve.fillOpacity = 0.6;
    const double halfWidth = unitsPerDevicePixel / 8;
    curve.polygons = {QPolygonF(QRectF(x - halfWidth, 2, 2 * halfWidth, 2))};
    canvas.setCurves({curve}, -1);
    const QImage filled = canvas.grab().toImage();
    const QColor coverage = filled.pixelColor(pixel);
    QVERIFY(colorsMatch(coverage, blended(base, curve.color, 0.15), 20));
    QVERIFY(!colorsMatch(coverage, base, 20));
    QCOMPARE(filled.pixelColor(pixel + QPoint(1, 0)), empty.pixelColor(pixel + QPoint(1, 0)));

    // Two close strokes of the same expression share coverage. A translucent
    // color makes a second paint over their overlap easy to detect.
    curve.polygons.clear();
    curve.color.setAlpha(96);
    curve.lineWidth = 3;
    const double missing = std::numeric_limits<double>::quiet_NaN();
    const auto stroke = [&](double at) {
        return QVector<QPointF>{{at, 2}, {at, 4}, {missing, missing}};
    };
    curve.dashedSamples = stroke(x);
    canvas.setCurves({curve}, -1);
    const QImage single = canvas.grab().toImage();
    curve.dashedSamples += stroke(x + unitsPerDevicePixel / 16);
    canvas.setCurves({curve}, -1);
    const QImage doubleStroke = canvas.grab().toImage();
    int dashes = 0;
    int gaps = 0;
    for (int dy = -int(24 * dpr); dy <= int(24 * dpr); ++dy) {
        const QPoint at = pixel + QPoint(0, dy);
        const QColor before = single.pixelColor(at);
        QVERIFY(colorsMatch(doubleStroke.pixelColor(at), before, 6));
        dashes += colorsMatch(before, blended(base, curve.color, curve.color.alphaF()), 12);
        gaps += colorsMatch(before, base, 12);
    }
    QVERIFY(dashes > 8 && gaps > 8);
}

void TestPlotsUi::plots_draw_several_inequality_chains()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // Each chain has its own color, fill opacity and line thickness.
    const QColor red(255, 0, 0);
    const QColor blue(0, 0, 255);
    QJsonArray rows{QJsonObject{{QStringLiteral("expression"), QStringLiteral("-3 < x <= 1")},
                                {QStringLiteral("visible"), true},
                                {QStringLiteral("color"), red.name()},
                                {QStringLiteral("fillOpacity"), 0.5}},
                    QJsonObject{{QStringLiteral("expression"), QStringLiteral("3 ≥ y > -1")},
                                {QStringLiteral("visible"), true},
                                {QStringLiteral("color"), blue.name()},
                                {QStringLiteral("fillOpacity"), 0.2},
                                {QStringLiteral("lineWidth"), 4.0}}};
    plots.restoreState(rows, independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const auto colored = [&]() {
        const QImage image = canvas->grab().toImage();
        return colorsMatch(plotImageColorAt(canvas, image, -2.37, -2.31), blended(base, red, 0.5))
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, 2.31), blended(base, blue, 0.2))
            && colorsMatch(plotImageColorAt(canvas, image, -2.37, 2.31), blended(blended(base, red, 0.5), blue, 0.2))
            && colorsMatch(plotImageColorAt(canvas, image, 2.37, -2.31), base)
            && colorsMatch(plotImageColorAt(canvas, image, -3.63, 0.31), blended(base, blue, 0.2));
    };
    QTRY_VERIFY(colored());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(colored());
    QVERIFY(message->text().isEmpty());
    // The solid line y = 3 is about twice as thick as the solid line x = 1.
    const QImage image = canvas->grab().toImage();
    const QRectF graph = canvas->graphRect();
    const double scale = image.devicePixelRatio();
    const auto pixels = [&](const QColor& color, bool alongX, double at, double across) {
        int count = 0;
        for (int offset = -12; offset <= 12; ++offset) {
            const double x = alongX ? at : across;
            const double y = alongX ? across : at;
            const QPoint point(qRound((graph.left() + (x + 4) / 8 * graph.width()) * scale) + (alongX ? offset : 0),
                               qRound((graph.bottom() - (y + 4) / 8 * graph.height()) * scale) + (alongX ? 0 : offset));
            count += colorsMatch(image.pixelColor(point), color, 80);
        }
        return count / scale;
    };
    const double thin = pixels(red, true, 1, 0.37);
    const double thick = pixels(blue, false, 3, 0.37);
    QVERIFY2(thin >= 1 && thick >= 1.5 * thin, qPrintable(QStringLiteral("%1 and %2").arg(thin).arg(thick)));
}

void TestPlotsUi::plots_keep_the_domain_of_identical_sides()
{
    MainWindowStateGuard guard;
    // With complex numbers, sqrt(x) - sqrt(x) is a real zero for x < 0 too,
    // but neither side has a real value there.
    Settings* settings = Settings::instance();
    const QScopedValueRollback<bool> complexNumbers(settings->complexNumbers, true);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("sqrt(x) <= sqrt(x)")}), independentPlotView(-3, 5, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const auto at = [&](const QImage& image, double x, double y) { return plotImageColorAt(canvas, image, x, y); };
    // Filled right of the Y axis only.
    const auto rightHalf = [&](const QImage& image) {
        return colorsMatch(at(image, 1.37, 1.31), fill) && colorsMatch(at(image, 3.63, -2.71), fill)
            && colorsMatch(at(image, -1.37, 1.31), base) && colorsMatch(at(image, -2.63, -2.71), base);
    };
    for (const char* text : {"sqrt(x) <= sqrt(x)", "ln(x) <= ln(x)", "sqrt(x) = sqrt(x)"}) {
        input->setText(QString::fromUtf8(text));
        QTRY_VERIFY2(rightHalf(canvas->grab().toImage()), text);
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        QVERIFY2(rightHalf(canvas->grab().toImage()), text);
        QVERIFY2(message->text().isEmpty(), text);
    }
    // 1/x has a value on both sides, except on the Y axis.
    input->setText(QStringLiteral("1/x <= 1/x"));
    const auto bothHalves = [&](const QImage& image) {
        return colorsMatch(at(image, 1.37, 1.31), fill) && colorsMatch(at(image, -1.37, 1.31), fill);
    };
    QTRY_VERIFY(bothHalves(canvas->grab().toImage()));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(bothHalves(canvas->grab().toImage()));
    // In a chain, the same holds, with a solid edge where sqrt(x) = 2.
    input->setText(QStringLiteral("sqrt(x) <= sqrt(x) <= 2"));
    const auto strip = [&](const QImage& image) {
        return colorsMatch(at(image, 1.37, 1.31), fill) && colorsMatch(at(image, 3.63, -2.71), fill)
            && colorsMatch(at(image, -1.37, 1.31), base) && colorsMatch(at(image, 4.53, 1.31), base)
            && plotImageShareAlongX(canvas, image, 4, -3.3, 3.3, pen) > 0.9;
    };
    QTRY_VERIFY(strip(canvas->grab().toImage()));
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_set_curve_color_and_fill_opacity()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QJsonArray rows{QJsonObject{{QStringLiteral("expression"), QStringLiteral("x <= 1")},
                                {QStringLiteral("visible"), true},
                                {QStringLiteral("color"), QStringLiteral("#ff0000")},
                                {QStringLiteral("fillOpacity"), 0.6}}};
    plots.restoreState(rows, plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* swatch = plots.findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
    QVERIFY(canvas && swatch && swatch->menu());
    QCOMPARE(swatch->accessibleName(), QStringLiteral("Color of expression 1"));
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor red(255, 0, 0);
    // The saved color and opacity, for the boundary and the region.
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31), blended(base, red, 0.6)));
    QVERIFY(plotImageShareAlongX(canvas, canvas->grab().toImage(), 1, -3.3, 3.3, red) > 0.9);

    QMenu* menu = swatch->menu();
    auto* reset = menu->findChild<QAction*>(QStringLiteral("plotResetAppearance"));
    auto* opacities = menu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"));
    auto* widths = menu->findChild<QMenu*>(QStringLiteral("plotLineWidthMenu"));
    QVERIFY(reset && opacities && widths);
    QCOMPARE(reset->text(), QStringLiteral("Reset to Defaults"));
    emit menu->aboutToShow();
    QVERIFY(reset->isEnabled());
    QAction* sixty = nullptr;
    QAction* twenty = nullptr;
    for (QAction* action : opacities->actions()) {
        if (action->data().toInt() == 20)
            twenty = action;
        if (action->isChecked())
            sixty = action;
    }
    // 60 percent is no choice of the menu, so none is checked.
    QVERIFY(twenty && !sixty);
    QCOMPARE(twenty->text(), QStringLiteral("20%"));

    QSignalSpy changed(&plots, &PlotsWidget::expressionsChanged);
    twenty->trigger();
    QCOMPARE(changed.count(), 1);
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("fillOpacity")).toDouble(), 0.2);
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31), blended(base, red, 0.2)));

    for (QAction* action : widths->actions()) {
        if (action->data().toInt() == 6)
            action->trigger();
    }
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("lineWidth")).toDouble(), 6.0);

    // The default color, opacity and thickness come back, and are not saved.
    changed.clear();
    reset->trigger();
    QCOMPARE(changed.count(), 1);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31),
                            blended(base, pen, PlotCanvas::defaultFillOpacity)));
    const QJsonObject saved = plots.expressions().at(0).toObject();
    QVERIFY(!saved.contains(QStringLiteral("color")));
    QVERIFY(!saved.contains(QStringLiteral("fillOpacity")));
    QVERIFY(!saved.contains(QStringLiteral("lineWidth")));
    emit menu->aboutToShow();
    QVERIFY(!reset->isEnabled());
    for (QAction* action : opacities->actions())
        QCOMPARE(action->isChecked(), action->data().toInt() == 30);
    for (QAction* action : widths->actions())
        QCOMPARE(action->isChecked(), action->data().toInt() == 2);

    // Any setting off its default enables the entry again.
    for (QAction* action : widths->actions()) {
        if (action->data().toInt() == 3)
            action->trigger();
    }
    emit menu->aboutToShow();
    QVERIFY(reset->isEnabled());
}

void TestPlotsUi::plots_show_only_smooth_boundaries_at_no_opacity()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{{QStringLiteral("expression"), QStringLiteral("y <= x / 3")},
                                              {QStringLiteral("visible"), true},
                                              {QStringLiteral("fillOpacity"), 0.0}}},
                       plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* swatch = plots.findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
    QVERIFY(canvas && swatch);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    // The boundary shows, and the region below it has no fill.
    QTRY_VERIFY_WITH_TIMEOUT(plotImageHasCurveNear(canvas, canvas->grab().toImage(), 1.5, 0.5), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage image = canvas->grab().toImage();
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, 2.37, -2.31), base));
    QVERIFY(colorsMatch(plotImageColorAt(canvas, image, -1.37, -2.31), base));
    // The line stays smooth: its edges have pixels between the two colors.
    const double unitsPerPixel = canvas->range().height() / canvas->graphRect().height();
    int between = 0;
    int samples = 0;
    for (double x = -3; x <= 3; x += 0.1) {
        for (double offset = -2.5; offset <= 2.5; offset += 0.5) {
            const QColor color = plotImageColorAt(canvas, image, x, x / 3 + offset * unitsPerPixel);
            ++samples;
            between += !colorsMatch(color, base, 30) && !colorsMatch(color, pen, 30);
        }
    }
    QVERIFY2(between * 10 > samples, qPrintable(QStringLiteral("%1 of %2").arg(between).arg(samples)));

    // The menu offers no fill.
    QMenu* menu = swatch->menu();
    auto* opacities = menu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"));
    QVERIFY(opacities);
    emit menu->aboutToShow();
    QAction* checked = nullptr;
    for (QAction* action : opacities->actions()) {
        if (action->isChecked())
            checked = action;
    }
    QVERIFY(checked);
    QCOMPARE(checked->data().toInt(), 0);
    QCOMPARE(checked->text(), QStringLiteral("0%"));
    QCOMPARE(opacities->actions().size(), 7);
}

void TestPlotsUi::plots_keep_curve_colors_when_the_tab_opens_again()
{
    MainWindowStateGuard guard;
    MainWindow window;
    const QJsonObject saved = QJsonObject{
        {QStringLiteral("expressions"), QJsonArray{QJsonObject{{QStringLiteral("expression"), QStringLiteral("x < 1")},
                                                               {QStringLiteral("visible"), true},
                                                               {QStringLiteral("color"), QStringLiteral("#00a000")},
                                                               {QStringLiteral("fillOpacity"), 0.7}}}}};
    window.resize(920, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("New Plot Tab"));
    QVERIFY(action);
    action->trigger();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* plots = page;
    auto* canvas = plots->findChild<PlotCanvas*>();
    QVERIFY(plots && canvas);
    plots->restoreState(saved.value(QStringLiteral("expressions")).toArray(), {});
    QJsonObject row = plots->expressions().at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("color")).toString(), QStringLiteral("#00a000"));
    QCOMPARE(row.value(QStringLiteral("fillOpacity")).toDouble(), 0.7);
    const QColor base = canvas->palette().color(QPalette::Base);
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2.37, 1.31),
                            blended(base, QColor(0, 0xa0, 0), 0.7)));

    // Reopening the closed tab restores the changed opacity.
    auto* swatch = page->findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
    auto* opacities = swatch->menu()->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"));
    for (QAction* opacity : opacities->actions()) {
        if (opacity->data().toInt() == 20)
            opacity->trigger();
    }
    row = window.findChild<ResultDisplay*>()->session()->plot().expressions.at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("color")).toString(), QStringLiteral("#00a000"));
    QCOMPARE(row.value(QStringLiteral("fillOpacity")).toDouble(), 0.2);
    window.closeCurrentSession();
    window.restoreClosedSessionTab();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    plots = window.findChild<PlotsWidget*>();
    QVERIFY(plots);
    row = plots->expressions().at(0).toObject();
    QCOMPARE(row.value(QStringLiteral("color")).toString(), QStringLiteral("#00a000"));
    QCOMPARE(row.value(QStringLiteral("fillOpacity")).toDouble(), 0.2);
}

void TestPlotsUi::plots_keep_their_own_state_in_each_window()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const auto plotsOf = [](MainWindow& window) {
        return window.findChild<PlotsWidget*>();
    };
    const auto opacityOf = [](PlotsWidget* plots) {
        return plots->expressions().at(0).toObject().value(QStringLiteral("fillOpacity")).toDouble(
            PlotCanvas::defaultFillOpacity);
    };
    const auto appendExpression = [](PlotsWidget* plots, const QString& text) {
        QTest::keyClick(plots->currentExpression(), Qt::Key_Return);
        plots->findChildren<QLineEdit*>(QStringLiteral("plotExpression")).last()->setText(text);
    };
    QJsonArray firstRows;
    QJsonArray secondRows;
    {
        MainWindow first(false);
        MainWindow second(false);
        first.newPlotTab();
        second.newPlotTab();
        PlotsWidget* firstPlots = plotsOf(first);
        PlotsWidget* secondPlots = plotsOf(second);
        QVERIFY(firstPlots && secondPlots && firstPlots != secondPlots);

        // Rows, colors, view and grid of one window do not reach the other.
        firstPlots->findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("x < 1"));
        secondPlots->findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("x^2"));
        auto* swatch = firstPlots->findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
        for (QAction* opacity : swatch->menu()->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"))->actions()) {
            if (opacity->data().toInt() == 70)
                opacity->trigger();
        }
        chooseGrid(*firstPlots, Settings::PlotsGridCartesian);
        secondPlots->findChild<PlotCanvas*>()->setRange({-5, 5, -5, 5});
        QCOMPARE(firstPlots->expressions().at(0).toObject().value(QStringLiteral("expression")).toString(),
                 QStringLiteral("x < 1"));
        QCOMPARE(secondPlots->expressions().at(0).toObject().value(QStringLiteral("expression")).toString(),
                 QStringLiteral("x^2"));
        QCOMPARE(opacityOf(firstPlots), 0.7);
        QCOMPARE(opacityOf(secondPlots), PlotCanvas::defaultFillOpacity);
        QCOMPARE(int(secondPlots->findChild<PlotCanvas*>()->grid()), int(Settings::PlotsGridNone));
        QVERIFY(firstPlots->findChild<PlotCanvas*>()->range() == PlotRange{});

        appendExpression(firstPlots, QStringLiteral("x + 1"));
        appendExpression(secondPlots, QStringLiteral("x - 1"));
        const QJsonArray originalFirst = firstPlots->expressions();
        const QJsonArray originalSecond = secondPlots->expressions();
        firstRows = {originalFirst.at(1), originalFirst.at(0)};
        secondRows = {originalSecond.at(1), originalSecond.at(0)};
        QTest::keyClick(firstPlots->findChild<QToolButton*>(QStringLiteral("plotMoveExpression")), Qt::Key_Down, Qt::AltModifier);
        QCOMPARE(firstPlots->expressions(), firstRows);
        QCOMPARE(secondPlots->expressions(), originalSecond);
        QTest::keyClick(secondPlots->findChildren<QToolButton*>(QStringLiteral("plotMoveExpression")).last(), Qt::Key_Up, Qt::AltModifier);
        QCOMPARE(secondPlots->expressions(), secondRows);
        QCOMPARE(firstPlots->expressions(), firstRows);

        second.closeCurrentSession();
        second.restoreClosedSessionTab();
        QCOMPARE(second.findChild<ResultDisplay*>()->session()->plot().expressions, secondRows);
        first.persistSessionAndSettingsForShutdown();
    }

    // Each window gets its own plots back.
    guard.settings->sessionLayoutJson.clear();
    guard.settings->load();
    QJsonObject layout = QJsonDocument::fromJson(guard.settings->sessionLayoutJson.toUtf8()).object();
    const QJsonArray windows = layout.value(QStringLiteral("windows")).toArray();
    QCOMPARE(windows.size(), 2);
    const auto selectWindow = [&](int index) {
        const QJsonObject record = windows.at(index).toObject();
        layout.insert(QStringLiteral("windows"), QJsonArray{record});
        layout.insert(QStringLiteral("activeWindow"), record.value(QStringLiteral("id")));
        guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(layout).toJson(QJsonDocument::Compact));
    };
    selectWindow(0);
    MainWindow restoredFirst;
    selectWindow(1);
    MainWindow restoredSecond;
    QTRY_VERIFY(plotsOf(restoredSecond));
    QTRY_VERIFY(plotsOf(restoredFirst));
    PlotsWidget* firstPlots = plotsOf(restoredFirst);
    PlotsWidget* secondPlots = plotsOf(restoredSecond);
    QVERIFY(firstPlots && secondPlots);
    QCOMPARE(firstPlots->expressions(), firstRows);
    QCOMPARE(int(firstPlots->findChild<PlotCanvas*>()->grid()), int(Settings::PlotsGridCartesian));
    QVERIFY(firstPlots->findChild<PlotCanvas*>()->range() == PlotRange{});
    QCOMPARE(secondPlots->expressions(), secondRows);
    QCOMPARE(int(secondPlots->findChild<PlotCanvas*>()->grid()), int(Settings::PlotsGridNone));
    QVERIFY(secondPlots->findChild<PlotCanvas*>()->range() == PlotRange({-5, 5, -5, 5}));

    // A new window starts without plots.
    const std::unique_ptr<MainWindow> third(restoredFirst.createNewSessionWindow(false));
    QVERIFY(third);
    QVERIFY(!plotsOf(*third));
}

void TestPlotsUi::plots_set_curve_line_thickness()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(QJsonArray{QJsonObject{{QStringLiteral("expression"), QStringLiteral("y <= 1")},
                                              {QStringLiteral("visible"), true},
                                              {QStringLiteral("fillOpacity"), 0.0}}},
                       plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* swatch = plots.findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
    QVERIFY(canvas && swatch);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor base = canvas->palette().color(QPalette::Base);
    const auto distanceFromBase = [&](const QColor& color) {
        return qAbs(color.red() - base.red()) + qAbs(color.green() - base.green()) + qAbs(color.blue() - base.blue());
    };
    const int solidLine = distanceFromBase(pen);
    QVERIFY(solidLine > 0);
    // Include partial coverage when the line falls between pixel rows.
    const auto thickness = [&]() {
        const QImage image = canvas->grab().toImage();
        const QRectF graph = canvas->graphRect();
        const double scale = image.devicePixelRatio();
        const int column = qRound((graph.left() + graph.width() * 0.37) * scale);
        const double lineY = graph.top() + graph.height() * 3 / 8;
        int coverage = 0;
        for (int row = qRound((lineY - 10) * scale); row <= qRound((lineY + 10) * scale); ++row)
            coverage += distanceFromBase(image.pixelColor(column, row));
        return coverage / (solidLine * scale);
    };
    QTRY_VERIFY(thickness() >= 1);
    const double normal = thickness();

    QMenu* menu = swatch->menu();
    auto* widths = menu->findChild<QMenu*>(QStringLiteral("plotLineWidthMenu"));
    QVERIFY(widths);
    QCOMPARE(widths->title(), QStringLiteral("Line Thickness"));
    emit menu->aboutToShow();
    QStringList labels;
    QAction* checked = nullptr;
    QAction* widest = nullptr;
    QAction* thinnest = nullptr;
    for (QAction* action : widths->actions()) {
        labels.append(action->text());
        if (action->isChecked())
            checked = action;
        if (action->data().toInt() == 6)
            widest = action;
        if (action->data().toInt() == 1)
            thinnest = action;
    }
    QCOMPARE(labels, QStringList({QStringLiteral("1 px"), QStringLiteral("2 px"), QStringLiteral("3 px"),
                                  QStringLiteral("4 px"), QStringLiteral("6 px")}));
    QVERIFY(checked && widest && thinnest);
    QCOMPARE(checked->data().toInt(), 2);

    // A wider line, saved with the row.
    QSignalSpy changed(&plots, &PlotsWidget::expressionsChanged);
    widest->trigger();
    QCOMPARE(changed.count(), 1);
    QTRY_VERIFY(thickness() >= normal + 3);
    const QJsonArray saved = plots.expressions();
    QCOMPARE(saved.at(0).toObject().value(QStringLiteral("lineWidth")).toDouble(), 6.0);
    thinnest->trigger();
    QTRY_VERIFY(thickness() < normal);

    // It comes back with the saved rows, and the default is not saved.
    plots.restoreState(saved, plotView(-4, 4, -4, 4));
    QTRY_VERIFY(thickness() >= normal + 3);
    emit plots.findChild<QToolButton*>(QStringLiteral("plotCurveColor"))->menu()->aboutToShow();
    const QList<QAction*> restored = plots.findChild<QMenu*>(QStringLiteral("plotLineWidthMenu"))->actions();
    for (QAction* action : restored)
        QCOMPARE(action->isChecked(), action->data().toInt() == 6);
    for (QAction* action : restored) {
        if (action->data().toInt() == 2)
            action->trigger();
    }
    QVERIFY(!plots.expressions().at(0).toObject().contains(QStringLiteral("lineWidth")));
}

void TestPlotsUi::plots_keep_global_y_for_functions()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString oldDefinitions = guard.settings->startupUserDefinitions;
    const auto restoreDefinitions = qScopeGuard([&]() {
        guard.settings->startupUserDefinitions = oldDefinitions;
        GlobalSymbols::instance().clearUserDefinitionRegistry();
    });
    guard.settings->startupUserDefinitions = QStringLiteral("y=2");
    UserDefinitions::saveFrom(guard.settings);
    MainWindow window(false);
    window.resize(1000, 720);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* plots = window.findChild<PlotsWidget*>();
    auto* canvas = window.findChild<PlotCanvas*>();
    QVERIFY(plots && canvas);
    canvas->setRange({-4, 4, -4, 4});
    plots->restoreState(plotRows({QStringLiteral("x + y"), QStringLiteral("x^2 + y^2 = 1")}),
                        independentPlotView(-4, 4, -4, 4));
    // The function uses the global y, and the equation its own coordinate.
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        return plotImageHasCurveNear(canvas, image, 1, 3) && plotImageHasCurveNear(canvas, image, -3, -1)
            && plotImageHasCurveNear(canvas, image, 0, -1, 1) && plotImageHasCurveNear(canvas, image, 1, 0, 1);
    };
    QTRY_VERIFY(drawn());
    // Sample both again after the equation set its own y.
    const quint32 pass = plots->m_samplingPass;
    canvas->setRange({-4.5, 3.5, -4, 4});
    QVERIFY(plots->m_samplingPass != pass);
    QTRY_VERIFY_WITH_TIMEOUT(!plots->samplingPending(), samplingWaitMs);
    QVERIFY(drawn());
    QVERIFY(!plotHasCurveNear(canvas, 1, 1));
    const auto* evaluator = window.findChild<ResultDisplay*>()->session()->evaluator();
    QCOMPARE(evaluator->getVariable(QStringLiteral("y")).value(), Quantity(2));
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
    // Focus moves with Tab only in the active window.
    if (!UiTestFixture::activateWindow(&host))
        return;
    button->setFocus();
    const QImage unfocused = canvas->grab().toImage();

    QWidget::setTabOrder(button, canvas);
    QTest::keyClick(button, Qt::Key_Tab);
    QTRY_VERIFY(canvas->hasFocus());
    QVERIFY(canvas->grab().toImage() != unfocused);

    QTest::mouseDClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->graphRect().center().toPoint());
    QCOMPARE(canvas->grab().toImage(), unfocused);
}

void TestPlotsUi::plot_toolbar_focus_tracks_keyboard_navigation()
{
    // Without Full Keyboard Access on macOS, Tab skips buttons.
    if (QGuiApplication::styleHints()->tabFocusBehavior() != Qt::TabFocusAllControls)
        QSKIP("Tab does not move to buttons in this desktop session.", );
    PlotsWidget plots(nullptr);
    plots.show();
    QVERIFY(UiTestFixture::activateWindow(&plots));
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(reset && equal);
    reset->setFocus();
    QTRY_VERIFY(reset->hasFocus());
    const auto normal = equal->grab().toImage();
    QTest::keyClick(reset, Qt::Key_Tab);
    QTRY_VERIFY(equal->hasFocus());
    QVERIFY(equal->grab().toImage() != normal);
    QTest::mouseClick(equal, Qt::LeftButton);
    QTest::mouseClick(equal, Qt::LeftButton);
    const auto clicked = equal->grab().toImage();
    reset->setFocus();
    QCOMPARE(clicked, equal->grab().toImage());
}

void TestPlotsUi::plots_accept_keyboard_on_focus()
{
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(UiTestFixture::activateWindow(&window));
    window.newPlotTab();
    auto* canvas = window.findChild<PlotCanvas*>();
    auto* editor = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && editor);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QTest::keyClick(editor, Qt::Key_F6);
    QTRY_VERIFY(canvas->hasFocus());
    const PlotRange initial = canvas->view();
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Right);
    QCOMPARE(canvas->view().xMin, initial.xMin + initial.width() / 10);

    editor->setFocus();
    QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->graphRect().center().toPoint());
    QTest::qWait(70);
    QVERIFY(canvas->hasFocus());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Plus);
    QCOMPARE(canvas->view().width(), initial.width() * 0.8);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Minus);
    QCOMPARE(canvas->view().width(), initial.width());
}

void TestPlotsUi::plots_hover_does_not_show_navigation_help()
{
    MainWindowStateGuard guard;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* canvas = page->findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const QPoint point = canvas->graphRect().center().toPoint();
    QHelpEvent help(QEvent::ToolTip, point, canvas->mapToGlobal(point));
    QCoreApplication::sendEvent(canvas, &help);
    auto* popup = canvas->findChild<QFrame*>(QStringLiteral("plotToolTip"));
    QVERIFY(!popup || !popup->isVisible());
    QVERIFY(canvas->toolTip().isEmpty());
}

void TestPlotsUi::plots_toolbar_tooltip_follows_appearance_and_pointer()
{
    MainWindowStateGuard guard;
    guard.settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* reset = page->findChild<QPushButton*>(QStringLiteral("plotResetView"));
    auto* equal = page->findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(reset && equal);

    const auto enterButton = [](QPushButton* button) {
        const QPoint point = button->rect().center();
        const QPoint cursor = button->mapToGlobal(point);
        QEnterEvent enter(point, button->mapTo(button->window(), point), cursor);
        QCoreApplication::sendEvent(button, &enter);
        return cursor;
    };
    const QPoint cursor = enterButton(reset);
    auto* popup = page->findChild<QFrame*>(QStringLiteral("plotToolbarToolTip"));
    auto* label = page->findChild<QLabel*>(QStringLiteral("plotToolbarToolTipLabel"));
    QVERIFY(popup && popup->isVisible() && label);
    QCOMPARE(label->text(), reset->toolTip());
    const auto surfaces = ThemeAppearance::generatedSurfaceColors(guard.settings);
    QCOMPARE(popup->palette().color(QPalette::Window).rgba(),
             ThemeAppearance::popupToolTipTheme(surfaces).background.rgba());
    QVERIFY(!popup->frameGeometry().contains(cursor));

    const QPoint moved = reset->rect().center() + QPoint(3, 2);
    const QPoint movedCursor = reset->mapToGlobal(moved);
    QHoverEvent hover(QEvent::HoverMove, moved, movedCursor, reset->rect().center());
    QCoreApplication::sendEvent(reset, &hover);
    QCOMPARE(popup->pos(), ToolTipStyleUtils::constrainedPopupPosition(reset, movedCursor, popup->size()));

    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(reset, &leave);
    QVERIFY(!popup->isVisible());

    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    DockAppearance::applyPlotAppearance(page, surfaces);
    const QPoint equalCursor = enterButton(equal);
    QVERIFY(popup->isVisible());
    QCOMPARE(label->text(), equal->toolTip());
    QCOMPARE(popup->palette().color(QPalette::Inactive, QPalette::Window).rgba(),
             ToolTipStyleUtils::nativeToolTipPalette().color(QPalette::Inactive, QPalette::Window).rgba());
    QVERIFY(!popup->frameGeometry().contains(equalCursor));
    QTest::mouseClick(equal, Qt::LeftButton);
    QVERIFY(!popup->isVisible());
}

void TestPlotsUi::plots_expression_tooltips_show_at_once_in_theme()
{
    MainWindowStateGuard guard;
    guard.settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* input = page->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = page->findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(input && message);
    input->setText(QStringLiteral("cos(x) and 0<x<5"));
    QTRY_VERIFY_WITH_TIMEOUT(message->isVisible(), samplingWaitMs);
    const QString error = message->text();
    QVERIFY2(error.contains(QStringLiteral("x > 0 and y < 1")), qPrintable(error));

    const auto enter = [](QWidget* widget) {
        const QPoint point = widget->rect().center();
        QEnterEvent event(point, widget->mapTo(widget->window(), point), widget->mapToGlobal(point));
        QCoreApplication::sendEvent(widget, &event);
    };
    const auto leave = [](QWidget* widget) {
        QEvent event(QEvent::Leave);
        QCoreApplication::sendEvent(widget, &event);
    };
    const auto surfaces = ThemeAppearance::generatedSurfaceColors(guard.settings);
    QList<QWidget*> widgets{message};
    for (QWidget* control : input->parentWidget()->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
        if (!control->toolTip().isEmpty())
            widgets.append(control);
    }
    // The message, and the five controls of the row.
    QCOMPARE(widgets.size(), 6);
    QVERIFY(widgets.contains(input));
    for (QWidget* widget : std::as_const(widgets)) {
        // No wait: the tooltip must not depend on the delay of the system.
        enter(widget);
        auto* popup = page->findChild<QFrame*>(QStringLiteral("plotExpressionToolTip"));
        auto* label = page->findChild<QLabel*>(QStringLiteral("plotExpressionToolTipLabel"));
        QVERIFY(popup && popup->isVisible() && label);
        const bool showsError = widget == input || widget == message;
        QCOMPARE(label->text(), showsError ? error : widget->toolTip());
        QCOMPARE(popup->palette().color(QPalette::Window).rgba(),
                 ThemeAppearance::popupToolTipTheme(surfaces).background.rgba());
        // A long message wraps, and all of it fits.
        QCOMPARE(label->height() >= 2 * label->fontMetrics().lineSpacing(), showsError);
        QVERIFY(label->height() >= label->heightForWidth(label->width()));

        QHelpEvent help(QEvent::ToolTip, widget->rect().center(), widget->mapToGlobal(widget->rect().center()));
        QCoreApplication::sendEvent(widget, &help);
        QVERIFY(!QToolTip::isVisible());
        leave(widget);
        QVERIFY(!popup->isVisible());
    }

    // The tooltip goes away while typing, and with the message.
    auto* popup = page->findChild<QFrame*>(QStringLiteral("plotExpressionToolTip"));
    enter(input);
    QVERIFY(popup->isVisible());
    QTest::keyClick(input, Qt::Key_End);
    QVERIFY(!popup->isVisible());
    enter(input);
    QVERIFY(popup->isVisible());
    input->setText(QStringLiteral("cos(x)"));
    QTRY_VERIFY_WITH_TIMEOUT(input->toolTip().isEmpty(), samplingWaitMs);
    QVERIFY(!popup->isVisible());
    enter(input);
    QVERIFY(!popup->isVisible());
}

void TestPlotsUi::plots_toolbar_background_shows_chart()
{
    PlotsWidget plots(nullptr);
    plots.resize(600, 450);
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* toolbar = plots.findChild<QWidget*>(QStringLiteral("plotToolbar"));
    QVERIFY(canvas && toolbar);

    QPalette toolbarColors = toolbar->palette();
    const QColor toolbarBackground(128, 128, 128);
    toolbarColors.setColor(QPalette::Window, toolbarBackground);
    toolbar->setPalette(toolbarColors);
    const QPoint padding = toolbar->mapTo(&plots, QPoint(toolbar->width() / 2, 3));
    const auto sampleOver = [&](const QColor& chartBackground) {
        QPalette chartColors = canvas->palette();
        chartColors.setColor(QPalette::Base, chartBackground);
        canvas->setPalette(chartColors);
        const QImage image = plots.grab().toImage();
        return image.pixelColor(padding * image.devicePixelRatio()).lightness();
    };

    const int overDark = sampleOver(Qt::black);
    const int overLight = sampleOver(Qt::white);
    QVERIFY(overDark > 0 && overDark < toolbarBackground.lightness());
    QVERIFY(overLight > toolbarBackground.lightness() && overLight < 255);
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

    const auto& limits = PlotAxis::linearLimits;
    scroll(-600000, Qt::ShiftModifier);
    QCOMPARE(canvas.range().xMin, limits.lowest);
    QCOMPARE(canvas.range().xMax, limits.highest);
    QCOMPARE(canvas.range().yMin, -10.0);
    QCOMPARE(canvas.range().yMax, 10.0);
    scroll(-600000, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, limits.lowest);
    QCOMPARE(canvas.range().yMax, limits.highest);

    canvas.setRange({});
    scroll(12000, Qt::ShiftModifier);
    QCOMPARE(canvas.range().xMin, -0.01);
    QCOMPARE(canvas.range().xMax, 0.01);
    QCOMPARE(canvas.range().height(), 20.0);
    scroll(12000, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, -0.01);
    QCOMPARE(canvas.range().yMax, 0.01);
    scroll(600000, Qt::NoModifier);
    const PlotRange minimumRange = canvas.range();
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY(canvas.range() == minimumRange);
    QTest::keyClick(&canvas, Qt::Key_Minus);
    QVERIFY(canvas.range().width() > minimumRange.width());

    const double extent = limits.highest / 2;
    canvas.setRange({extent, limits.highest, limits.lowest, -extent});
    QTest::keyClick(&canvas, Qt::Key_Right);
    QTest::keyClick(&canvas, Qt::Key_Down);
    QCOMPARE(canvas.range().xMin, extent);
    QCOMPARE(canvas.range().xMax, limits.highest);
    QCOMPARE(canvas.range().yMin, limits.lowest);
    QCOMPARE(canvas.range().yMax, -extent);

    canvas.setRange({-10, 10, -20, 90});
    // Bounds past the limits change nothing.
    canvas.setRange({-10, 10, -20, 10000});
    QCOMPARE(canvas.range().yMin, -20.0);
    QCOMPARE(canvas.range().yMax, 90.0);
    scroll(-600000, Qt::AltModifier);
    QCOMPARE(canvas.range().yMin, limits.lowest);
    QCOMPARE(canvas.range().yMax, limits.highest);
    QCOMPARE(canvas.range().xMin, -10.0);
    QCOMPARE(canvas.range().xMax, 10.0);

    canvas.restoreViewState(QJsonObject{
        {QStringLiteral("range"), QJsonObject{{QStringLiteral("xMin"), -200},
            {QStringLiteral("xMax"), 400}, {QStringLiteral("yMin"), -10}, {QStringLiteral("yMax"), 10}}},
        {QStringLiteral("limits"), QJsonObject{{QStringLiteral("xMin"), -1000},
            {QStringLiteral("xMax"), 1000}, {QStringLiteral("yMin"), -1000}, {QStringLiteral("yMax"), 1000}}}
    });
    QCOMPARE(canvas.range().xMin, limits.lowest);
    QCOMPARE(canvas.range().xMax, limits.highest);

    // Zooming out in many small steps stops at the limits too, and zooming
    // back in to the default span ends near the origin.
    const PlotRange widest{limits.lowest, limits.highest, limits.lowest, limits.highest};
    canvas.setRange({});
    for (int k = 0; k < 400; ++k)
        scroll(-40, Qt::NoModifier);
    QVERIFY(canvas.range() == widest);
    QTest::keyClick(&canvas, Qt::Key_Minus);
    QVERIFY(canvas.range() == widest);
    for (int k = 0; k < 31; ++k)
        scroll(40, Qt::NoModifier);
    QVERIFY(qAbs(canvas.range().width() - 20) < 0.1);
    QVERIFY(plotCenter(canvas.range()).manhattanLength() < 2);
}

void TestPlotsUi::plots_toggle_equal_axes()
{
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.resize(760, 450);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(canvas && equal && equal->isEnabled() && equal->isChecked());
    QVERIFY(hasEqualAxes(*canvas));

    const PlotRange before = canvas->view();
    const QRectF graphBefore = canvas->graphRect();
    equal->click();
    QVERIFY(!equal->isChecked());
    QVERIFY(canvas->view() == before);
    QCOMPARE(canvas->graphRect(), graphBefore);
    const PlotRange independent{4, 20, -14, 6};
    canvas->setRange(independent);
    QVERIFY(canvas->view() == independent);
    QVERIFY(!hasEqualAxes(*canvas));

    QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
    equal->click();
    QCOMPARE(changes.size(), 1);
    QVERIFY(hasEqualAxes(*canvas));
    const PlotRange expanded = canvas->view();
    QVERIFY(expanded.xMin <= independent.xMin && expanded.xMax >= independent.xMax);
    QVERIFY(expanded.yMin <= independent.yMin && expanded.yMax >= independent.yMax);
    QVERIFY((plotCenter(expanded) - plotCenter(independent)).manhattanLength() < 1e-12);
    equal->click();
    equal->click();
    QVERIFY(canvas->view() == expanded);
    QVERIFY(hasEqualAxes(*canvas));
}

void TestPlotsUi::plots_navigate_equal_axes()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(680, 380);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    canvas.setRange({-5, 15, 70, 90});
    canvas.setEqualAxes(true);
    const PlotRange before = canvas.view();
    const QRectF graph = canvas.graphRect();
    QVERIFY(hasEqualAxes(canvas));

    for (Qt::KeyboardModifier modifier : {Qt::ShiftModifier, Qt::AltModifier})
        scrollPlot(&canvas, graph.center(), 120, modifier);
    scrollPlot(&canvas, {graph.center().x(), graph.bottom() + 2}, 120);
    scrollPlot(&canvas, {graph.left() - 2, graph.center().y()}, 120);
    QVERIFY(canvas.view() == before);

    const QPointF coordinate(9, 86);
    const QPointF anchor = plotPixel(&canvas, coordinate.x(), coordinate.y());
    scrollPlot(&canvas, anchor, 120);
    QVERIFY(hasEqualAxes(canvas));
    QVERIFY((plotPixel(&canvas, coordinate.x(), coordinate.y()) - anchor).manhattanLength() < 1e-8);
    QVERIFY(std::abs(canvas.view().width() / before.width() - 0.8) < 1e-12);
    QVERIFY(std::abs(canvas.view().height() / before.height() - 0.8) < 1e-12);

    const QPointF center = plotCenter(canvas.view());
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY((plotCenter(canvas.view()) - center).manhattanLength() < 1e-10);
    QVERIFY(hasEqualAxes(canvas));
    const PlotRange zoomed = canvas.view();
    QTest::keyClick(&canvas, Qt::Key_Right);
    QVERIFY(plotCenter(canvas.view()).x() > center.x());
    const QPoint dragPoint = canvas.graphRect().center().toPoint();
    QTest::mousePress(&canvas, Qt::LeftButton, Qt::NoModifier, dragPoint);
    QTest::mouseMove(&canvas, dragPoint + QPoint(14, 11));
    QTest::mouseRelease(&canvas, Qt::LeftButton, Qt::NoModifier, dragPoint + QPoint(14, 11));
    QVERIFY(plotCenter(canvas.view()).y() > center.y());
    QVERIFY(std::abs(canvas.view().width() - zoomed.width()) < 1e-12);
    QVERIFY(std::abs(canvas.view().height() - zoomed.height()) < 1e-12);
    QVERIFY(hasEqualAxes(canvas));

    scrollPlot(&canvas, canvas.graphRect().center(), 120000);
    const auto minimum = canvas.view();
    QVERIFY(std::abs(qMin(minimum.width(), minimum.height()) - PlotAxis::linearLimits.minimumSpan) < 1e-12);
    QVERIFY(PlotRange::validAxis(minimum.xMin, minimum.xMax));
    QVERIFY(PlotRange::validAxis(minimum.yMin, minimum.yMax));
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY(canvas.view() == minimum);
    QVERIFY(hasEqualAxes(canvas));
    scrollPlot(&canvas, canvas.graphRect().center(), -600000);
    const auto maximum = canvas.view();
    QCOMPARE(qMax(maximum.width(), maximum.height()), PlotAxis::linearLimits.maximumSpan);
    QTest::keyClick(&canvas, Qt::Key_Minus);
    QVERIFY(canvas.view() == maximum);
    QVERIFY(hasEqualAxes(canvas));
}

void TestPlotsUi::plots_keep_equal_scaling_near_the_smallest_span()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(690, 540);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    for (const PlotRange& range : {PlotRange{0, 0.06, 0, 0.06}, PlotRange{99.94, 100, 99.94, 100}}) {
        canvas.setEqualAxes(false);
        QVERIFY(canvas.setAxes({}, range));
        canvas.setEqualAxes(true);
        QVERIFY(hasEqualAxes(canvas));
        const auto initial = canvas.range();
        scrollPlot(&canvas, canvas.graphRect().center() + QPointF(27, -30), 480);
        QVERIFY(canvas.range().width() < initial.width());
        QVERIFY(hasEqualAxes(canvas));
        QTest::keyClick(&canvas, Qt::Key_Right);
        QVERIFY(hasEqualAxes(canvas));
        canvas.resize(430, 680);
        QVERIFY(hasEqualAxes(canvas));
        const auto view = canvas.view();
        QVERIFY(PlotRange::validAxis(view.xMin, view.xMax));
        QVERIFY(PlotRange::validAxis(view.yMin, view.yMax));
        canvas.resetView();
        QVERIFY(hasEqualAxes(canvas));
        QVERIFY(canvas.range().width() >= 20);
    }
}

void TestPlotsUi::plots_resize_equal_axes()
{
    QWidget host;
    host.resize(800, 700);
    PlotCanvas canvas(&host);
    canvas.resize(720, 400);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));
    canvas.setRange({2, 14, -9, 3});
    canvas.setEqualAxes(true);
    const QPointF center = plotCenter(canvas.view());
    const double unitsPerPixel = canvas.view().width() / canvas.graphRect().width();
    const auto checkViewport = [&]() {
        QVERIFY(hasEqualAxes(canvas));
        QVERIFY((plotCenter(canvas.view()) - center).manhattanLength() < 1e-10);
        QVERIFY(std::abs(canvas.view().width() - canvas.graphRect().width() * unitsPerPixel) < 1e-10);
        QVERIFY(std::abs(canvas.view().height() - canvas.graphRect().height() * unitsPerPixel) < 1e-10);
    };
    checkViewport();
    canvas.resize(430, 620);
    checkViewport();
    const PlotRange tall = canvas.view();
    for (int i = 0; i < 20; ++i) {
        canvas.resize(760, 380);
        checkViewport();
        canvas.resize(430, 620);
        QVERIFY(canvas.view() == tall);
    }

    const QRectF beforeFont = canvas.graphRect();
    QFont font = canvas.font();
    font.setPixelSize(canvas.fontMetrics().height() * 2);
    canvas.setFont(font);
    QVERIFY(canvas.graphRect().size() != beforeFont.size());
    checkViewport();

    const PlotRange beforeEmpty = canvas.view();
    canvas.setMinimumSize(0, 0);
    canvas.resize(10, 10);
    QVERIFY(canvas.graphRect().isEmpty());
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY(canvas.view() == beforeEmpty);
    canvas.resize(430, 620);
    QVERIFY(canvas.view() == beforeEmpty);
    checkViewport();
}

void TestPlotsUi::plots_edit_one_equal_axis()
{
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.resize(750, 480);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas && axes);
    canvas->setRange({-6, 14, -2, 18});
    const auto editBounds = [&](const QList<std::pair<const char*, double>>& edits) {
        QTimer::singleShot(0, &plots, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]() { if (dialog->isVisible()) dialog->reject(); });
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(buttons);
            for (const auto& [name, value] : edits) {
                auto* field = dialog->findChild<QDoubleSpinBox*>(QLatin1String(name));
                QVERIFY(field);
                field->setValue(value);
            }
            buttons->button(QDialogButtonBox::Ok)->click();
            QCOMPARE(dialog->result(), int(QDialog::Accepted));
        });
        axes->click();
    };
    const double yCenter = plotCenter(canvas->view()).y();
    editBounds({{"plotXMin", 2}, {"plotXMax", 10}});
    QCOMPARE(canvas->view().xMin, 2.0);
    QCOMPARE(canvas->view().xMax, 10.0);
    QCOMPARE(plotCenter(canvas->view()).y(), yCenter);
    QVERIFY(hasEqualAxes(*canvas));

    editBounds({{"plotYMin", -15}, {"plotYMax", 5}});
    QCOMPARE(canvas->view().yMin, -15.0);
    QCOMPARE(canvas->view().yMax, 5.0);
    QCOMPARE(plotCenter(canvas->view()).x(), 6.0);
    QVERIFY(hasEqualAxes(*canvas));

    editBounds({{"plotXMin", -10}, {"plotXMax", 10}, {"plotYMin", -10}, {"plotYMax", 10}});
    const PlotRange edited = canvas->view();
    QVERIFY(edited.xMin <= -10 && edited.xMax >= 10 && edited.yMin <= -10 && edited.yMax >= 10);
    QVERIFY(hasEqualAxes(*canvas));
    editBounds({});
    QVERIFY(canvas->view() == edited);
    const PlotRange beforeInvalid = canvas->view();
    canvas->setRange({0, std::numeric_limits<double>::infinity(), -5, 5});
    QVERIFY(canvas->view() == beforeInvalid);
}

void TestPlotsUi::plots_fit_and_reset_equal_axes()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(740, 410);
    plots.restoreState(plotRows({QStringLiteral("(x-3)^2+(y+2)^2=25")}), plotView(-8, 8, -8, 8));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && equal && reset && fit);
    QTRY_VERIFY(fit->isEnabled());
    QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    QCOMPARE(changes.size(), 1);
    const auto fitted = canvas->view();
    QVERIFY(fitted.xMin < -2.4 && fitted.xMax > 8.4);
    QVERIFY(fitted.yMin < -7.4 && fitted.yMax > 3.4);
    QVERIFY(hasEqualAxes(*canvas));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 8, -2), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 3, -7), samplingWaitMs);

    reset->click();
    QVERIFY(equal->isChecked() && hasEqualAxes(*canvas));
    const auto full = canvas->view();
    QVERIFY(full.xMin <= -10 && full.xMax >= 10 && full.yMin <= -10 && full.yMax >= 10);
    QVERIFY(plotCenter(full).manhattanLength() < 1e-12);
    equal->click();
    reset->click();
    QVERIFY(!equal->isChecked());
    QVERIFY(canvas->view() == PlotRange{});
}

void TestPlotsUi::plots_suspend_equal_axes_for_mixed_scales()
{
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.resize(740, 420);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(canvas && equal);
    const PlotScales logarithmic{PlotScale::Log10, PlotScale::Log10};
    for (const PlotScales mixed : {PlotScales{PlotScale::Linear, PlotScale::Log10},
                                   PlotScales{PlotScale::Log10, PlotScale::Linear}}) {
        canvas->setScales(mixed);
        QVERIFY(!equal->isEnabled() && equal->isChecked());
        const auto before = canvas->view();
        scrollPlot(canvas, canvas->graphRect().center(), 120, Qt::ShiftModifier);
        QVERIFY(canvas->view().width() < before.width());
        QCOMPARE(canvas->view().yMin, before.yMin);
        QCOMPARE(canvas->view().yMax, before.yMax);
        canvas->setScales(logarithmic);
        QVERIFY(equal->isEnabled() && equal->isChecked() && hasEqualAxes(*canvas));
        canvas->resetView();
        QVERIFY(equal->isChecked() && hasEqualAxes(*canvas));
        const QPointF a = plotPixel(canvas, 0.1, 0.1);
        const QPointF b = plotPixel(canvas, 1, 1);
        QVERIFY(std::abs((b.x() - a.x()) - (a.y() - b.y())) < 1e-10);
        const PlotRange reset = canvas->view();
        scrollPlot(canvas, a, 120);
        QVERIFY((plotPixel(canvas, 0.1, 0.1) - a).manhattanLength() < 1e-8);
        QCOMPARE(canvas->view().width(), reset.width() * 0.8);
        QCOMPARE(canvas->view().height(), reset.height() * 0.8);
        QVERIFY(hasEqualAxes(*canvas));
    }
}

void TestPlotsUi::plots_keep_equal_axes_after_relaunch_data()
{
    QTest::addColumn<bool>("checked");
    QTest::newRow("off") << false;
    QTest::newRow("on") << true;
}

void TestPlotsUi::plots_keep_equal_axes_after_relaunch()
{
    QFETCH(bool, checked);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* equal = window.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
        auto* canvas = window.findChild<PlotCanvas*>();
        QVERIFY(canvas && equal && equal->isChecked());
        equal->click();
        if (checked)
            equal->click();
        canvas->setScales({PlotScale::Log10, PlotScale::Linear});
        window.persistSessionAndSettingsForShutdown();
    }
    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    QTRY_VERIFY(restored.findChild<PlotCanvas*>());
    auto* canvas = restored.findChild<PlotCanvas*>();
    auto* equal = restored.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(equal);
    QTRY_VERIFY(!equal->isEnabled());
    QCOMPARE(equal->isChecked(), checked);
    canvas->setScales({});
    QVERIFY(equal->isEnabled());
    QCOMPARE(equal->isChecked(), checked);
    if (checked) {
        QTRY_VERIFY(hasEqualAxes(*canvas));
    } else {
        canvas->resetView();
        QVERIFY(canvas->view() == PlotRange{});
    }
}

void TestPlotsUi::plots_keep_the_view_through_relaunches()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    QList<PlotRange> ranges;
    QList<QJsonObject> saved;
    for (int launch = 0; launch < 4; ++launch) {
        if (launch > 0)
            guard.settings->load();
        MainWindow window(launch == 0 ? false : true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        if (launch == 0) {
            QVERIFY(QMetaObject::invokeMethod(&window, "newPlotTab"));
            window.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r = sin(2θ)"));
            chooseGrid(window, Settings::PlotsGridPolar);
        }
        QTRY_VERIFY(window.findChild<PlotCanvas*>());
        QTest::qWait(300);
        auto* canvas = window.findChild<PlotCanvas*>();
        ranges.append(canvas->range());
        saved.append(window.findChild<ResultDisplay*>()->session()->plot().view);
        window.persistSessionAndSettingsForShutdown();
    }
    // The first launch saves the view of its own layout, which the next
    // launches show as it is.
    for (int launch = 2; launch < ranges.size(); ++launch) {
        QVERIFY(ranges.at(launch) == ranges.at(1));
        QCOMPARE(saved.at(launch), saved.at(1));
    }
    QVERIFY(ranges.at(1).width() < 1.1 * ranges.first().width());
}

void TestPlotsUi::plots_fit_a_restored_view_after_layout()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(160, 90);
    canvas.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    // A window lays out its docks after it restores them, so the chart
    // can start much smaller than it ends.
    canvas.restoreViewState(plotView(-10, 10, -10, 10), true);
    const auto fits = [&]() {
        const PlotRange range = canvas.range();
        const bool contains = range.xMin <= -10 && range.xMax >= 10 && range.yMin <= -10 && range.yMax >= 10;
        const bool tight = qMin(range.width(), range.height()) < 20 + 1e-9;
        return contains && tight && hasEqualAxes(canvas);
    };
    QVERIFY(fits());
    for (const QSize size : {QSize(600, 600), QSize(900, 400), QSize(300, 700)}) {
        canvas.resize(size);
        QCoreApplication::processEvents();
        QVERIFY(fits());
    }
    // Once the view moves, the chart keeps its scale through layout changes.
    QTest::keyClick(&canvas, Qt::Key_Left);
    const double scale = canvas.graphRect().width() / canvas.view().width();
    canvas.resize(500, 500);
    QCoreApplication::processEvents();
    QVERIFY(qAbs(canvas.graphRect().width() / canvas.view().width() / scale - 1) < 1e-9);
}

void TestPlotsUi::plots_render_equal_axis_geometry_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QList<QPointF>>("edge");
    QTest::addColumn<QList<QPointF>>("region");
    const auto add = [](const char* name, const char* expression, const QList<QPointF>& edge,
                        const QList<QPointF>& region = {}) {
        QTest::newRow(name) << QString::fromLatin1(expression) << edge << region;
    };
    add("circle", "x^2 + y^2 = 25", {{5, 0}, {-5, 0}, {0, 5}, {0, -5}, {3, 4}});
    add("diamond", "abs(x) + abs(y) = 5", {{5, 0}, {-5, 0}, {0, 5}, {0, -5}, {3, 2}});
    add("disk", "x^2 + y^2 <= 25", {{5, 0}, {0, 5}}, {{1, 1}, {5, 5}});
    add("rising line", "y = x", {{-4, -4}, {0, 0}, {4, 4}});
    add("falling line", "y = -x", {{-4, 4}, {0, 0}, {4, -4}});
    add("semicircle", "y = sqrt(25 - x^2)", {{-4, 3}, {0, 5}, {4, 3}});
    add("chain", "sin(x) <= cos(y) < x + y", {}, {{2.4, 0.2}, {-3, 0.2}});
}

void TestPlotsUi::plots_render_equal_axis_geometry()
{
    QFETCH(QString, expression);
    QFETCH(QList<QPointF>, edge);
    QFETCH(QList<QPointF>, region);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(760, 440);
    plots.restoreState(plotRows({expression}), plotView(-8, 8, -8, 8));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas && hasEqualAxes(*canvas));
    const auto geometryDrawn = [&]() {
        const QImage image = canvas->grab().toImage();
        for (const QPointF& point : edge) {
            if (!plotImageHasCurveNear(canvas, image, point.x(), point.y()))
                return false;
        }
        return region.isEmpty() || (plotImageFillAt(canvas, image, region[0].x(), region[0].y()) > 0.7
                                    && plotImageFillAt(canvas, image, region[1].x(), region[1].y()) < 0.2);
    };
    QTRY_VERIFY_WITH_TIMEOUT(geometryDrawn(), samplingWaitMs);
}

void TestPlotsUi::plots_clear_highlight_when_expression_loses_focus()
{
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.resize(600, 450);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(UiTestFixture::activateWindow(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas && axes);
    QTest::keyClick(plots.currentExpression(), Qt::Key_Return);
    const auto expressions = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(expressions.size(), 2);

    axes->setFocus();
    QTRY_VERIFY(axes->hasFocus());
    const QImage empty = canvas->grab().toImage();
    expressions.first()->setText(QStringLiteral("1"));
    expressions.last()->setText(QStringLiteral("-1"));
    QTRY_VERIFY(canvas->grab().toImage() != empty);
    QTest::qWait(100);
    const QImage idle = canvas->grab().toImage();
    expressions.first()->setFocus();
    QTRY_VERIFY(expressions.first()->hasFocus());
    QVERIFY(canvas->grab().toImage() != idle);

    axes->setFocus();
    QTRY_VERIFY(axes->hasFocus());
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
    window.newPlotTab();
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

void TestPlotsUi::plots_turn_typed_relations_into_signs()
{
    MainWindowStateGuard guard;
    guard.settings->automaticInputAdjustments = true;
    Evaluator evaluator;
    PlotsWidget plots(nullptr);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    input->setFocus();
    QTRY_VERIFY(input->hasFocus());
    const QString lessOrEqual(MathDsl::LessOrEqualOp);
    const QString greaterOrEqual(MathDsl::GreaterOrEqualOp);

    QTest::keyClicks(input, QStringLiteral("y<=x"));
    QCOMPARE(input->text(), QStringLiteral("y") + lessOrEqual + QStringLiteral("x"));
    input->clear();
    QTest::keyClicks(input, QStringLiteral("x^2 >= 1"));
    QCOMPARE(input->text(), QStringLiteral("x² ") + greaterOrEqual + QStringLiteral(" 1"));
    // Input methods commit text the same way.
    input->setText(QStringLiteral("y>"));
    QInputMethodEvent commit;
    commit.setCommitString(QStringLiteral("="));
    QApplication::sendEvent(input, &commit);
    QCOMPARE(input->text(), QStringLiteral("y") + greaterOrEqual);

    // Not after a shift, apart from the sign, or in a comment.
    for (const QString& text : {QStringLiteral("x<<="), QStringLiteral("x>>="), QStringLiteral("x< ="),
                                QStringLiteral("x ? a<=")}) {
        input->clear();
        QTest::keyClicks(input, text);
        QCOMPARE(input->text(), text);
    }
    // Only with automatic input adjustments.
    guard.settings->automaticInputAdjustments = false;
    input->clear();
    QTest::keyClicks(input, QStringLiteral("y<=x"));
    QCOMPARE(input->text(), QStringLiteral("y<=x"));
}

void TestPlotsUi::plots_expression_box_fits_text()
{
    MainWindowStateGuard guard;
    guard.settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* input = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    QVERIFY(!input->styleSheet().isEmpty());
    input->setText(QStringLiteral("y=cos(x)"));
    QTest::mouseClick(input, Qt::LeftButton);
    QTRY_VERIFY(input->hasFocus());
    // The theme pads the field. Its row must grow, so that letters like y
    // keep their lower part.
    QTRY_COMPARE(input->height(), input->sizeHint().height());
}

void TestPlotsUi::plots_page_uses_result_background()
{
    MainWindowStateGuard guard;
    guard.settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.newPlotTab();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* canvas = page->findChild<PlotCanvas*>();
    auto* group = page->findChild<QGroupBox*>();
    QVERIFY(canvas && group);
    // A plot page is a session page, so it uses the result display color.
    const QColor background = ThemeAppearance::generatedSurfaceColors(guard.settings).result.background;
    QCOMPARE(page->palette().color(QPalette::Window).rgba(), background.rgba());
    QCOMPARE(canvas->palette().color(QPalette::Base).rgba(), background.rgba());
    QCOMPARE(group->palette().color(QPalette::Window).rgba(), background.rgba());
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
    QVERIFY(QMetaObject::invokeMethod(&window, "newPlotTab"));

    auto* expression = window.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = window.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    auto* canvas = window.findChild<PlotCanvas*>();
    QVERIFY(expression && error && canvas);

    // Wait for the styled field to give its row the final height.
    QTRY_COMPARE(expression->height(), expression->sizeHint().height());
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

void TestPlotsUi::plots_keep_errors_readable_across_appearance_presets()
{
    MainWindowStateGuard guard;
    const QScopedValueRollback<Settings::KeypadAppearance> keypad(guard.settings->keypadAppearance);
    const QScopedValueRollback<Settings::EditorDisplayStyle> display(guard.settings->editorDisplayStyle);
    guard.settings->colorScheme = QStringLiteral("One Dark");
    const QPalette originalPalette = QApplication::palette();
    const QPalette originalLabelPalette = QApplication::palette("QLabel");
    const auto restorePalette = qScopeGuard([&] {
        QApplication::setPalette(originalPalette);
        QApplication::setPalette(originalLabelPalette, "QLabel");
    });
    MainWindow window(false);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // A desktop theme can supply different palettes for panels and labels.
    const QColor darkBackground(QStringLiteral("#252931"));
    QPalette systemPalette = originalPalette;
    systemPalette.setColor(QPalette::Window, darkBackground);
    systemPalette.setColor(QPalette::WindowText, Qt::white);
    QApplication::setPalette(systemPalette);
    QPalette labelPalette = systemPalette;
    labelPalette.setColor(QPalette::WindowText, Qt::black);
    QApplication::setPalette(labelPalette, "QLabel");

    window.newPlotTab();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* expression = page->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = page->findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(expression && error);
    expression->setText(QStringLiteral("sin xd"));
    QTRY_VERIFY(error->isVisible());

    const auto actions = window.findChildren<QAction*>();
    for (const QString& preset : {QStringLiteral("Modern"), QStringLiteral("Classic"),
                                  QStringLiteral("Hybrid"), QStringLiteral("Modern")}) {
        const QString actionId = QStringLiteral("settingsAppearancePreset") + preset;
        const auto action = std::find_if(actions.begin(), actions.end(), [&](QAction* candidate) {
            return candidate->property("keyBindingId").toString() == actionId;
        });
        QVERIFY(action != actions.end());
        (*action)->trigger();
        QCoreApplication::processEvents();

        QVERIFY(error->isVisible());
        QWidget* panel = error->parentWidget();
        const QImage image = panel->grab().toImage();
        const QRect labelRect = QRectF(error->geometry().topLeft() * image.devicePixelRatio(),
                                       error->size() * image.devicePixelRatio()).toAlignedRect();
        const QColor background = image.pixelColor(labelRect.right(), labelRect.center().y());
        if (preset == QStringLiteral("Classic"))
            QCOMPARE(background.rgb(), darkBackground.rgb());
        double contrast = 1.0;
        for (int y = labelRect.top(); y <= labelRect.bottom(); ++y) {
            for (int x = labelRect.left(); x < labelRect.center().x(); ++x)
                contrast = qMax(contrast, colorContrast(background, image.pixelColor(x, y)));
        }
        QVERIFY2(contrast >= 4.5, qPrintable(preset));
    }
}

void TestPlotsUi::plots_show_the_message_of_the_focused_expression()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.restoreState(plotRows({QStringLiteral("nosuchname(x)"), QStringLiteral("x^2")}),
                       independentPlotView(-10, 10, -10, 10));
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    const auto inputs = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* error = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QCOMPARE(inputs.size(), 2);
    QVERIFY(error && canvas);
    QLineEdit* broken = inputs.at(0)->text().startsWith(QStringLiteral("nosuch")) ? inputs.at(0) : inputs.at(1);
    QLineEdit* valid = broken == inputs.at(0) ? inputs.at(1) : inputs.at(0);

    broken->setFocus();
    QTRY_VERIFY(error->text().contains(QStringLiteral("nosuchname")));
    // Another box without an error clears the message.
    valid->setFocus();
    QTRY_VERIFY(valid->hasFocus());
    QVERIFY(error->text().isEmpty());
    QVERIFY(!error->isVisible());
    // A box with an error shows its own message.
    valid->setText(QStringLiteral("x^2 + nosuchvalue"));
    QTRY_VERIFY(error->text().contains(QStringLiteral("nosuchvalue")));
    broken->setFocus();
    QTRY_VERIFY(error->text().contains(QStringLiteral("nosuchname")));
    QVERIFY(!error->text().contains(QStringLiteral("nosuchvalue")));
    // Away from the boxes, the message of any row shows.
    valid->setText(QStringLiteral("x^2"));
    canvas->setFocus();
    QTRY_VERIFY(canvas->hasFocus());
    QTRY_VERIFY(error->text().contains(QStringLiteral("nosuchname")));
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
    auto* view = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(view);
    auto* action = directMenuActionWithText(view, QStringLiteral("New Plot Tab"));
    QVERIFY(action);
    action->trigger();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* canvas = page->findChild<PlotCanvas*>();
    auto* button = page->findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    auto* scrollBar = page->findChild<QScrollBar*>();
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
        QTRY_COMPARE(page->palette().color(QPalette::Window).lightness() < 128, dark);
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

    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* page = window.findChild<PlotsWidget*>();
        QVERIFY(page);
        auto* expression = page->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
        auto* visible = page->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
        auto* canvas = page->findChild<PlotCanvas*>();
        QVERIFY(expression && visible && canvas);
        useIndependentAxes(*page);
        canvas->setRange({-95, 85, -40, 35});
        QTest::keyClick(canvas, Qt::Key_Plus);
        expression->setText(QStringLiteral("sin(x)"));
        visible->setChecked(false);
        QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
        chooseGrid(*page, Settings::PlotsGridCartesian);
        window.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* page = restored.findChild<PlotsWidget*>();
    QVERIFY(page);
    const auto expression = [&]() {
        return page->findChild<QLineEdit*>(QStringLiteral("plotExpression"))->text();
    };
    QTRY_COMPARE(expression(), QStringLiteral("sin(x)"));
    QVERIFY(!page->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"))->isChecked());
    QCOMPARE(int(page->findChild<PlotCanvas*>()->grid()), int(Settings::PlotsGridCartesian));
    auto* canvas = page->findChild<PlotCanvas*>();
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
        QVERIFY(QMetaObject::invokeMethod(&source, "newPlotTab"));
        auto* input = source.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
        QVERIFY(input);
        input->setText(expressionText);
        source.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotCanvas*>());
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
    QVERIFY(QMetaObject::invokeMethod(&window, "newPlotTab"));
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* group = page->findChild<QGroupBox*>();
    auto* scroll = page->findChild<QScrollArea*>();
    QVERIFY(group && scroll);
    auto* first = group->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(first);
    first->setText(QStringLiteral("x"));

    for (int count = 2; count <= 5; ++count) {
        QTest::keyClick(page->currentExpression(), Qt::Key_Return);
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

    QTest::keyClick(page->currentExpression(), Qt::Key_Return);
    QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    const auto rows = group->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(rows.size(), 6);
    QTRY_VERIFY(scroll->viewport()->rect().contains(
        QRect(rows.last()->mapTo(scroll->viewport(), QPoint()), rows.last()->size())));
}

void TestPlotsUi::plots_add_expression_below_focused_row_data()
{
    QTest::addColumn<bool>("split");
    QTest::newRow("single") << false;
    QTest::newRow("split") << true;
}

void TestPlotsUi::plots_add_expression_below_focused_row()
{
    QFETCH(bool, split);

    MainWindowStateGuard guard;
    MainWindow window;
    window.resize(980, 740);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QMetaObject::invokeMethod(&window, "newPlotTab"));
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    if (split)
        window.splitActivePane(Qt::Horizontal, true);
    auto* plots = page;
    QVERIFY(plots);
    QStringList expressions{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"),
                            QStringLiteral("4"), QStringLiteral("5"), QStringLiteral("6")};
    plots->restoreState(plotRows(expressions), {});
    QWidget* host = plots->window();
    QVERIFY(QTest::qWaitForWindowExposed(host));
    QVERIFY(UiTestFixture::activateWindow(host));

    auto* canvas = plots->findChild<PlotCanvas*>();
    auto* group = plots->findChild<QGroupBox*>();
    auto* scroll = plots->findChild<QScrollArea*>();
    const auto inputs = plots->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && group && scroll);
    QCOMPARE(inputs.size(), expressions.size());
    const auto click = [host](QWidget* widget, const QPoint& position) {
        QTest::mouseClick(host->windowHandle(), Qt::LeftButton, Qt::NoModifier, widget->mapTo(host, position));
    };
    const auto inputInView = [scroll](QLineEdit* input) {
        return scroll->viewport()->rect().contains(
            QRect(input->mapTo(scroll->viewport(), QPoint()), input->size()));
    };

    // Click the plot body first to activate its pane.
    click(group, QPoint(2, 2));
    QTest::qWait(60);
    click(inputs.at(1), inputs.at(1)->rect().center());
    QTRY_VERIFY(inputs.at(1)->hasFocus());
    QTest::keyClick(inputs.at(1), Qt::Key_Return);
    const auto afterInsert = plots->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(afterInsert.size(), inputs.size() + 1);
    auto* inserted = afterInsert.last();
    QVERIFY(inserted->text().isEmpty());
    QTRY_VERIFY(inputInView(inserted));
    QTRY_VERIFY(inputs.at(1)->mapTo(scroll->widget(), QPoint()).y()
            < inserted->mapTo(scroll->widget(), QPoint()).y());
    QVERIFY(inserted->mapTo(scroll->widget(), QPoint()).y()
            < inputs.at(2)->mapTo(scroll->widget(), QPoint()).y());
    QTest::qWait(60);
    QVERIFY(inserted->hasFocus());
    QTest::keyClicks(inserted, "7");
    expressions.insert(2, QStringLiteral("7"));
    QCOMPARE(plots->expressions(), plotRows(expressions));

    click(canvas, canvas->graphRect().center().toPoint());
    QTRY_VERIFY(canvas->hasFocus());
    inputs.last()->setFocus();
    QTest::keyClick(inputs.last(), Qt::Key_Enter);
    const auto afterAppend = plots->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(afterAppend.size(), inputs.size() + 2);
    auto* appended = afterAppend.last();
    QVERIFY(appended->text().isEmpty());
    QTRY_VERIFY(inputInView(appended));
    QTRY_VERIFY(inputs.last()->mapTo(scroll->widget(), QPoint()).y()
            < appended->mapTo(scroll->widget(), QPoint()).y());
    QTest::qWait(60);
    QVERIFY(appended->hasFocus());
    QTest::keyClicks(appended, "8");
    expressions.append(QStringLiteral("8"));
    QCOMPARE(plots->expressions(), plotRows(expressions));
}

void TestPlotsUi::plots_move_expression_rows()
{
    PlotsWidget plots(nullptr);
    plots.resize(600, 480);
    QJsonArray rows = plotRows({QStringLiteral("x"), QStringLiteral("x < 1"), QStringLiteral("x^2")});
    QJsonObject styled = rows.at(1).toObject();
    styled.insert(QStringLiteral("visible"), false);
    styled.insert(QStringLiteral("color"), QStringLiteral("#106080"));
    styled.insert(QStringLiteral("fillOpacity"), 0.7);
    styled.insert(QStringLiteral("lineWidth"), 3);
    rows.replace(1, styled);
    plots.restoreState(rows, {});
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    QVERIFY(UiTestFixture::activateWindow(&plots));

    const auto handles = plots.findChildren<QToolButton*>(QStringLiteral("plotMoveExpression"));
    QCOMPARE(handles.size(), 3);
    auto* first = handles.at(0);
    auto* second = handles.at(1);
    auto* third = handles.at(2);
    const auto handleY = [&plots](QWidget* handle) { return handle->mapTo(&plots, QPoint()).y(); };
    QVERIFY(handleY(first) < handleY(second));
    QSignalSpy changes(&plots, &PlotsWidget::expressionsChanged);
    auto* window = plots.windowHandle();
    const QPoint start = second->mapTo(&plots, second->rect().center());
    const QPoint end = first->mapTo(&plots, first->rect().center() - QPoint(0, 4));

    // Escape cancels a drag, even if the pointer is over a valid drop spot.
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    QTest::keyClick(second, Qt::Key_Escape);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(plots.expressions(), rows);
    QCOMPARE(changes.size(), 0);

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(plots.expressions(), (QJsonArray{styled, rows.at(0), rows.at(2)}));
    QCOMPARE(changes.size(), 1);
    QVERIFY(handleY(second) < handleY(first) && handleY(first) < handleY(third));
    QCOMPARE(plots.findChild<PlotCanvas*>()->nextInFocusChain(), second);

    second->setFocus(Qt::TabFocusReason);
    QTest::keyClick(second, Qt::Key_Down, Qt::AltModifier);
    QCOMPARE(plots.expressions(), rows);
    QCOMPARE(changes.size(), 2);
    QVERIFY(handleY(first) < handleY(second) && handleY(second) < handleY(third));
    QCOMPARE(plots.findChild<PlotCanvas*>()->nextInFocusChain(), first);
}

void TestPlotsUi::plots_move_focus_between_rows_with_arrows()
{
    PlotsWidget plots(nullptr);
    plots.resize(600, 560);
    const QJsonArray rows = plotRows({QStringLiteral("x"), QStringLiteral("x + 1"), QStringLiteral("x + 2")});
    plots.restoreState(rows, {});
    plots.show();
    QVERIFY(UiTestFixture::activateWindow(&plots));

    for (const QString& name : {QStringLiteral("plotMoveExpression"), QStringLiteral("plotCurveVisible"),
                                QStringLiteral("plotCurveColor"), QStringLiteral("plotExpression"),
                                QStringLiteral("plotRemoveExpression")}) {
        auto controls = plots.findChildren<QWidget*>(name);
        QCOMPARE(controls.size(), 3);
        std::sort(controls.begin(), controls.end(), [&plots](QWidget* a, QWidget* b) {
            return a->mapTo(&plots, QPoint()).y() < b->mapTo(&plots, QPoint()).y();
        });
        controls.first()->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY2(controls.first()->hasFocus(), qPrintable(name));
        // Down moves to the same control below, and stops at the last row.
        QTest::keyClick(controls.first(), Qt::Key_Down);
        QVERIFY2(controls.at(1)->hasFocus(), qPrintable(name));
        QTest::keyClick(controls.at(1), Qt::Key_Down);
        QVERIFY2(controls.at(2)->hasFocus(), qPrintable(name));
        QTest::keyClick(controls.at(2), Qt::Key_Down);
        QVERIFY2(controls.at(2)->hasFocus(), qPrintable(name));
        QTest::keyClick(controls.at(2), Qt::Key_Up);
        QVERIFY2(controls.at(1)->hasFocus(), qPrintable(name));
        QTest::keyClick(controls.at(1), Qt::Key_Up);
        QVERIFY2(controls.first()->hasFocus(), qPrintable(name));
        QTest::keyClick(controls.first(), Qt::Key_Up);
        QVERIFY2(controls.first()->hasFocus(), qPrintable(name));
    }
    // Moving the focus changes no row.
    QCOMPARE(plots.expressions(), rows);

    // A field keeps its cursor and text.
    auto* field = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).first();
    field->setFocus();
    QTRY_VERIFY(field->hasFocus());
    field->setCursorPosition(1);
    QTest::keyClick(field, Qt::Key_Down);
    QVERIFY(!field->hasFocus());
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Up);
    QVERIFY(field->hasFocus());
    QCOMPARE(field->cursorPosition(), 1);
    QVERIFY(!field->hasSelectedText());
}

void TestPlotsUi::plots_scroll_while_dragging_expressions()
{
    PlotsWidget plots(nullptr);
    plots.resize(600, 560);
    QStringList expressions;
    for (int i = 0; i < 9; ++i)
        expressions.append(QStringLiteral("x + %1").arg(i));
    const QJsonArray original = plotRows(expressions);
    plots.restoreState(original, {});
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));

    auto* handle = plots.findChild<QToolButton*>(QStringLiteral("plotMoveExpression"));
    auto* scroll = plots.findChild<QScrollArea*>();
    QVERIFY(handle && scroll);
    auto* bar = scroll->verticalScrollBar();
    QTRY_VERIFY(bar->maximum() > 0);
    bar->setValue(bar->minimum());
    auto* viewport = scroll->viewport();
    auto* window = plots.windowHandle();
    const QPoint center = handle->rect().center();
    const QPoint start = handle->mapTo(&plots, center);
    const QPoint edge = viewport->mapTo(&plots, QPoint(handle->mapTo(viewport, center).x(), viewport->height() - 3));
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, edge);
    QTRY_COMPARE(bar->value(), bar->maximum());
    QCOMPARE(plots.expressions(), original);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, edge);

    QJsonArray reordered = original;
    reordered.append(reordered.takeAt(0));
    QCOMPARE(plots.expressions(), reordered);
    QVERIFY(viewport->rect().contains(handle->mapTo(viewport, center)));
}

void TestPlotsUi::fit_curves_on_linear_axes_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QList<double>>("start");
    QTest::addColumn<QList<double>>("expected");
    QTest::addColumn<double>("tolerance");
    const double pi = std::acos(-1.0);
    const QList<double> distant{20, 24, 25, 29};
    const QList<double> narrow{-2, 2, -3, 3};
    const QList<double> standard{-10, 10, -10, 10};
    const double pole = std::numeric_limits<double>::quiet_NaN();
    const auto add = [](const char* name, const char* text, const QList<double>& start, const QList<double>& target,
                        double tolerance = 0.02) {
        QTest::newRow(name) << QString::fromLatin1(text) << start << target << tolerance;
    };
    add("sine", "sin(x)", distant, {-2.2 * pi, 2.2 * pi, -1.1, 1.1});
    add("scaled sine", "y = sin(2*x+1)", distant, {-1.1 * pi, 1.1 * pi, -1.1, 1.1});
    add("square", "x^2", {-2, 3, 2, 5}, {-2, 3, -0.45, 9.45});
    add("exponential", "exp(x)", narrow, {-2, 2, -0.22735, 7.75174});
    add("exponential beyond axis limit", "exp(x)", standard, {-10, 10, -5, 100});
    add("jump outside axis limits", "200*sgn(x-0.31)", narrow, narrow);
    add("narrow function", "2*x", {-0.01, 0.02, -1, 1}, {-0.01, 0.02, -0.023, 0.043}, 1e-5);
    add("narrow offset", "x", {99, 99.05, -10, 10}, {99, 99.05, 98.9975, 99.0525}, 1e-4);
    add("function below the smallest span", "x/1e6", standard, {-10, 10, -0.01, 0.01}, 1e-9);
    add("periods below the smallest span", "sin(1000*x)", distant, {-0.01, 0.01, -1.1, 1.1});
    add("domain below the smallest span", "sqrt(1e-6-x^2)", {-0.01, 0.01, -1, 1}, {-0.01, 0.01, -0.0095, 0.0105}, 1e-4);
    add("reciprocal", "1/x", standard, {-10, 10, pole, pole});
    add("shifted reciprocal", "1/(x-0.31)", standard, {-10, 10, pole, pole});
    add("same-sign pole", "1/(x-0.31)^2", standard, {-10, 10, pole, pole});
    add("tangent", "tan(x)", distant, {-1.1 * pi, 1.1 * pi, pole, pole});
    add("finite domain", "sqrt(4-x^2)", distant, {-2.2, 2.2, -0.1, 2.1});
    add("inverse sine", "arcsin(x)", distant, {-1.1, 1.1, -0.55 * pi, 0.55 * pi});
    add("steep finite peak", "90*exp(-4000*(x-0.31)^2)", narrow, {-2, 2, -4.5, 94.5}, 0.8);
    add("circle", "x^2+y^2=4", distant, {-2.2, 2.2, -2.2, 2.2}, 0.04);
    add("off-center circle", "(x-30)^2+(y+20)^2=4", narrow, {27.8, 32.2, -22.2, -17.8}, 0.07);
    add("disk", "x^2+y^2<4", distant, {-2.2, 2.2, -2.2, 2.2}, 0.06);
    add("exterior", "x^2+y^2>4", distant, {-2.2, 2.2, -2.2, 2.2}, 0.06);
    add("disconnected", "((x+5)^2+y^2-1)*((x-7)^2+(y-2)^2-4)=0", distant, {-6.75, 9.75, -1.25, 4.25}, 0.12);
    add("closed loop beside an open line", "x*((x-8)^2+y^2-1)=0", narrow, {-0.45, 9.45, -3, 3}, 0.12);
    add("limited graph", "y = x and -2 <= x <= 2", distant, {-2.2, 2.2, -2.2, 2.2}, 0.1);
    add("hyperbola", "x*y=1", standard, standard);
    add("unbounded tangent contour", "x^2+y^2=2*x*y", narrow, narrow);
    add("horizontal line", "y=5", narrow, {-2, 2, 4.5, 5.5});
    add("vertical line", "x=5", narrow, {4.5, 5.5, -3, 3});
    add("point", "x^2+y^2=0", distant, {-0.5, 0.5, -0.5, 0.5});
    add("no solution", "x^2+y^2=-1", distant, distant);
    add("whole plane", "x-x=0", distant, distant);
    add("inequality always holds", "x^2+y^2>-1", distant, distant);
}

void TestPlotsUi::fit_curves_on_linear_axes()
{
    QFETCH(QString, expression);
    QFETCH(QList<double>, start);
    QFETCH(QList<double>, expected);
    QFETCH(double, tolerance);
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(600, 500);
    plots.restoreState(plotRows({expression}), independentPlotView(start.at(0), start.at(1), start.at(2), start.at(3)));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && fit);
    QTRY_VERIFY(fit->isEnabled());
    QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
    fit->click();
    QVERIFY(!fit->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted = canvas->view();
    const QList<double> actual{fitted.xMin, fitted.xMax, fitted.yMin, fitted.yMax};
    const QByteArray bounds = QStringLiteral("Bounds [%1, %2] x [%3, %4]")
        .arg(fitted.xMin).arg(fitted.xMax).arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    for (qsizetype i = 0; i < actual.size(); ++i) {
        if (std::isfinite(expected.at(i)))
            QVERIFY2(std::abs(actual.at(i) - expected.at(i)) <= tolerance, bounds.constData());
    }
    if (std::isnan(expected.at(2)))
        QVERIFY2(fitted.yMin >= -20 && fitted.yMax <= 20 && fitted.height() > 0.25, bounds.constData());
    QCOMPARE(changes.size(), start == expected ? 0 : 1);
    fit->click();
    QVERIFY(fit->isEnabled());
    QVERIFY(canvas->view() == fitted);
}

void TestPlotsUi::fit_curves_on_logarithmic_axes_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("logX");
    QTest::addColumn<bool>("logY");
    QTest::addColumn<double>("xMin");
    QTest::addColumn<double>("xMax");
    QTest::addColumn<double>("yLow");
    QTest::addColumn<double>("yHigh");
    QTest::addColumn<QList<double>>("fittedX");
    const double exponent = std::log10(4.0);
    const auto add = [](const char* name, const char* text, bool logX, bool logY, double xMin, double xMax,
                        double yLow, double yHigh, const QList<double>& fittedX = {}) {
        QTest::newRow(name) << QString::fromLatin1(text) << logX << logY << xMin << xMax << yLow << yHigh << fittedX;
    };
    add("linear-linear", "x", false, false, 1, 4, 0.85, 4.15);
    add("log-linear", "x", true, false, 1, 4, 0.85, 4.15);
    add("linear-log", "x", false, true, 1, 4, -0.05 * exponent, 1.05 * exponent);
    add("log-log", "x", true, true, 1, 4, -0.05 * exponent, 1.05 * exponent);
    add("near lower limit", "x", true, true, 1e-100, 1e-96, -100, -95.8);
    add("near upper limit", "x", true, true, 1e96, 1e100, 95.8, 100);
    add("clip span", "10^(8*x)", false, true, -10, 10, 68.6, 80.6);
    add("logarithm ignores nonpositive values", "floor(x)", false, true, -2, 3.8,
        -0.05 * std::log10(3.0), 1.05 * std::log10(3.0));
    add("equation in log-log", "log10(x)^2 + log10(y)^2 = 4", true, true, 10, 40, -2.2, 2.2, {-2.2, 2.2});
    const double halfPi = std::acos(-1.0) / 2;
    add("finite domain on log X", "arcsin(x)", true, false, 10, 40, -0.05 * halfPi, 1.05 * halfPi, {-11.4, 0.6});
}

void TestPlotsUi::fit_curves_on_logarithmic_axes()
{
    QFETCH(QString, expression);
    QFETCH(bool, logX);
    QFETCH(bool, logY);
    QFETCH(double, xMin);
    QFETCH(double, xMax);
    QFETCH(double, yLow);
    QFETCH(double, yHigh);
    QFETCH(QList<double>, fittedX);
    const PlotScales scales{logX ? PlotScale::Log10 : PlotScale::Linear, logY ? PlotScale::Log10 : PlotScale::Linear};
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    // Both layouts need to leave room for the chart and its controls.
    const QSize size = logX ? QSize(330, 620) : QSize(740, 330);
    plots.resize(size);
    plots.restoreState(plotRows({expression}), independentPlotView(xMin, xMax, logY ? 0.01 : -10, logY ? 100 : 10, scales));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && fit);
    QVERIFY(plots.rect().contains(QRect(fit->mapTo(&plots, QPoint()), fit->size())));
    QVERIFY(canvas->graphRect().height() > 30);
    QCOMPARE(plots.size(), size);
    QTRY_VERIFY(fit->isEnabled());
    const PlotRange before = canvas->view();
    QTest::mouseClick(fit, Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted = canvas->view();
    const PlotRange original = canvas->range();
    QVERIFY(canvas->scales() == scales);
    QCOMPARE(PlotAxis::checkBounds(scales.x, original.xMin, original.xMax), PlotAxis::BoundsError::None);
    QCOMPARE(PlotAxis::checkBounds(scales.y, original.yMin, original.yMax), PlotAxis::BoundsError::None);
    if (fittedX.isEmpty()) {
        QCOMPARE(fitted.xMin, before.xMin);
        QCOMPARE(fitted.xMax, before.xMax);
    } else {
        QVERIFY(std::abs(fitted.xMin - fittedX.at(0)) < 0.03);
        QVERIFY(std::abs(fitted.xMax - fittedX.at(1)) < 0.03);
    }
    const QByteArray bounds = QStringLiteral("Y bounds [%1, %2]").arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    QVERIFY2(std::abs(fitted.yMin - yLow) < 0.03, bounds.constData());
    QVERIFY2(std::abs(fitted.yMax - yHigh) < 0.03, bounds.constData());
}

void TestPlotsUi::fit_curves_combines_only_enabled_valid_rows()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(620, 560);
    const QJsonObject view = independentPlotView(-8, 8, -8, 8);
    QJsonArray rows = plotRows({QStringLiteral("otherName + x"), QStringLiteral("x * / 2"),
                               QStringLiteral("sin(x;2)"), QStringLiteral("y = 40")});
    QJsonObject disabled = rows.last().toObject();
    disabled.insert(QStringLiteral("visible"), false);
    rows.replace(3, disabled);
    plots.restoreState(rows, view);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && fit && message);
    const auto edits = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(edits.size(), 4);
    QTRY_VERIFY(!edits.at(2)->toolTip().isEmpty());
    QVERIFY(!fit->isEnabled());

    rows.append(QJsonObject{{QStringLiteral("expression"), QStringLiteral("y = 5")},
                            {QStringLiteral("color"), QStringLiteral("#47b6d2")}});
    rows.append(QJsonObject{{QStringLiteral("expression"), QStringLiteral("x^2/16 - 3")}});
    QJsonObject withGrid = view;
    withGrid.insert(QStringLiteral("grid"), QStringLiteral("cartesian"));
    plots.restoreState(rows, withGrid);
    const QJsonArray expressions = plots.expressions();
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted{-8, 8, -3.4, 5.4};
    QVERIFY(canvas->view() == fitted);
    QCOMPARE(plots.expressions(), expressions);
    QCOMPARE(plots.viewState().value(QStringLiteral("grid")), QStringLiteral("cartesian"));

    // The result is the same when the renderer already has samples for the
    // starting view, and Reset View still restores the default axes.
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    QVERIFY(reset);
    QTest::mouseClick(reset, Qt::LeftButton);
    QVERIFY(canvas->view() == PlotRange{});
    plots.resize(360, 650);
    canvas->setRange({-8, 8, -8, 8});
    const auto horizontal = plotLine(canvas, {-4, 5}, {4, 5});
    QTRY_VERIFY_WITH_TIMEOUT(plotImageShareAlong(canvas, canvas->grab().toImage(), horizontal, QColor("#47b6d2")) > 0.9, samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(plotImageHasCurveNear(canvas, canvas->grab().toImage(), 2, -2.75, 5), samplingWaitMs);
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    QVERIFY(canvas->view() == fitted);
}

void TestPlotsUi::fit_curves_can_be_cancelled()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(620, 560);
    plots.restoreState(plotRows({QStringLiteral("sin(13*x)+sin(17*y)=1/3")}), independentPlotView(-3, 4, -5, 6));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    auto* edit = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && fit && edit);
    QTRY_VERIFY(fit->isEnabled());
    QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
    fit->click();
    QVERIFY(!fit->isEnabled());
    bool editedDuringFit = false;
    QTimer::singleShot(0, &plots, [&]() {
        editedDuringFit = !fit->isEnabled();
        edit->setText(QStringLiteral("y = 2"));
    });
    QTRY_VERIFY(fit->isEnabled());
    QVERIFY(editedDuringFit);
    QCOMPARE(changes.size(), 0);

    fit->click();
    QVERIFY(!fit->isEnabled());
    const PlotRange manual{1, 4, -2, 2};
    canvas->setRange(manual);
    QVERIFY(fit->isEnabled());
    QTest::qWait(50);
    QVERIFY(canvas->view() == manual);
    QCOMPARE(changes.size(), 1);

    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted{1, 4, 1.5, 2.5};
    QVERIFY(canvas->view() == fitted);
    QCOMPARE(changes.size(), 2);

    edit->setText(QStringLiteral("sin(10*x)"));
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    plots.setEvaluator(&evaluator, 'd');
    QTRY_VERIFY(fit->isEnabled());
    QVERIFY(canvas->view() == fitted);
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    QCOMPARE(canvas->view().xMin, -39.6);
    QCOMPARE(canvas->view().xMax, 39.6);
    QCOMPARE(canvas->view().yMin, -1.1);
    QCOMPARE(canvas->view().yMax, 1.1);
}

void TestPlotsUi::plots_draw_functions_on_logarithmic_axes()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    const PlotScales semiLogY{PlotScale::Linear, PlotScale::Log10};
    plots.restoreState(plotRows({QStringLiteral("x^2"), QStringLiteral("1/x")}), plotView(0.01, 100, 0.01, 100, logLog));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    QVERIFY(canvas->scales() == logLog);
    // Each curve is a straight line in its own color.
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        for (double x : {0.13, 0.3, 1.0, 3.0, 9.0}) {
            if (!plotImageHasCurveNear(canvas, image, x, x * x, 0) || !plotImageHasCurveNear(canvas, image, x, 1 / x, 1))
                return false;
        }
        return !plotImageHasCurveNear(canvas, image, 3, 1, 0) && !plotImageHasCurveNear(canvas, image, 0.3, 10, 1);
    };
    QTRY_VERIFY(drawn());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(drawn());
    QVERIFY(message->text().isEmpty());

    // Values the Y axis cannot show leave no curve, with a note why.
    plots.restoreState(plotRows({QStringLiteral("-x")}), plotView(0.01, 100, 0.01, 100, logLog));
    QTRY_COMPARE(message->text(), QStringLiteral("The logarithmic Y axis shows only values above 0."));
    QVERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage()));

    // A curve that crosses zero shows its parts above it, each one reaching
    // the bottom edge, with nothing between them.
    plots.restoreState(plotRows({QStringLiteral("x^2"), QStringLiteral("sin(x)")}), plotView(-10, 10, 0.01, 100, semiLogY));
    const auto branches = [&]() {
        const QImage image = canvas->grab().toImage();
        return plotImageHasCurveNear(canvas, image, -3, 9, 0) && plotImageHasCurveNear(canvas, image, 3, 9, 0)
            && plotImageHasCurveNear(canvas, image, -0.1, 0.01, 0) && plotImageHasCurveNear(canvas, image, 0.1, 0.01, 0)
            && plotImageHasCurveNear(canvas, image, std::acos(-1.0) / 2, 1, 1)
            && plotImageHasCurveNear(canvas, image, -3 * std::acos(-1.0) / 2, 1, 1);
    };
    QTRY_VERIFY(branches());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage image = canvas->grab().toImage();
    QVERIFY(branches());
    // Where sin(x) is negative, nothing shows: no absolute values, no line
    // along the edge.
    const QColor second = PlotCanvas::curvePen(1, canvas->palette()).color();
    for (double x : {-1.6, -0.8, 3.9, 4.7})
        QCOMPARE(plotImageShareAlong(canvas, image, plotLine(canvas, {x, 0.0105}, {x, 95}), second), 0.0);
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_draw_relations_on_logarithmic_axes()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const QString noSolution = QStringLiteral("No solution detected in the visible range.");
    const QString belowZero = QStringLiteral("The logarithmic Y axis shows only values above 0.");

    enum class Line { Solid, Dashed, Nothing };
    struct Path {
        std::function<QPointF(double)> points;
        Line line;
    };
    struct Case {
        QString expression;
        PlotScales scales;
        PlotRange range;
        QVector<QPointF> curve;
        QVector<QPointF> filled;
        QVector<QPointF> empty;
        // Paths in original coordinates, straight in transformed ones.
        QVector<std::pair<QPointF, QPointF>> solid;
        QVector<std::pair<QPointF, QPointF>> dashed;
        QString message;
        // Whether the region reaches the left and bottom edges of the view,
        // which must draw no boundary there.
        bool clippedAtEdges = false;
    };
    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    const PlotScales logX{PlotScale::Log10, PlotScale::Linear};
    const PlotScales logY{PlotScale::Linear, PlotScale::Log10};
    const PlotRange logLogRange{0.01, 100, 0.01, 100};
    const PlotRange logXRange{0.01, 1000, -10, 10};
    const PlotRange logYRange{-10, 10, 0.01, 100};
    const double root2 = std::sqrt(2.0);
    const QVector<QPointF> square{{0.13, 0.0169}, {0.3, 0.09}, {1, 1}, {3, 9}, {7, 49}};
    const QVector<QPointF> offSquare{{3, 1}, {0.3, 1}, {0.05, 50}};
    const QVector<QPointF> hyperbola{{0.02, 50}, {0.1, 10}, {1, 1}, {20, 0.05}};
    const QVector<QPointF> offHyperbola{{0.1, 0.1}, {10, 10}};
    const QVector<QPointF> arc{{root2, root2}, {1.9, std::sqrt(4 - 3.61)}, {0.05, std::sqrt(4 - 0.0025)},
                               {1, std::sqrt(3.0)}};
    const std::pair<QPointF, QPointF> descending{{0.05, 20}, {20, 0.05}};
    const QVector<Case> cases{
        // Equations.
        {QStringLiteral("x*y = 1"), logLog, logLogRange, hyperbola, {}, offHyperbola},
        {QStringLiteral("x^2+y^2 = 4"), logLog, logLogRange, arc, {}, {{0.5, 0.5}, {5, 5}}},
        {QStringLiteral("x = 0"), logX, logXRange, {}, {}, {}, {}, {}, noSolution},
        // y = f(x) is a function, whose values the Y axis cannot show.
        {QStringLiteral("y = 0"), logY, logYRange, {}, {}, {}, {}, {}, belowZero},
        {QStringLiteral("x = -1"), logX, logXRange, {}, {}, {}, {}, {}, noSolution},
        {QStringLiteral("y = -1"), logY, logYRange, {}, {}, {}, {}, {}, belowZero},
        {QStringLiteral("0 = y + 1"), logY, logYRange, {}, {}, {}, {}, {}, noSolution},
        {QStringLiteral("x = 1"), logLog, logLogRange, {}, {}, {{2, 1}, {0.5, 1}}, {{{1, 0.02}, {1, 50}}}},
        {QStringLiteral("y = 1"), logLog, logLogRange, {}, {}, {{1, 2}, {1, 0.5}}, {{{0.02, 1}, {50, 1}}}},
        // An isolated point on a sample of the grid.
        {QStringLiteral("(x - 1)^2 + (y - 1)^2 = 0"), logLog, logLogRange, {{1, 1}}, {}, {{2, 2}, {0.5, 0.5}}},
        // Equivalent forms draw the same curve.
        {QStringLiteral("x^2"), logLog, logLogRange, square, {}, offSquare},
        {QStringLiteral("y = x^2"), logLog, logLogRange, square, {}, offSquare},
        {QStringLiteral("log10(y) = 2*log10(x)"), logLog, logLogRange, square, {}, offSquare},
        {QStringLiteral("y = 1/x"), logLog, logLogRange, hyperbola, {}, offHyperbola},
        {QStringLiteral("sqrt(4-x^2)"), logLog, logLogRange, arc, {}, {{0.5, 0.5}, {5, 5}}},
        // Regions, clipped to the view without lines along its edges.
        {QStringLiteral("x^2+y^2 < 4"), logLog, logLogRange, {}, {{0.5, 0.5}, {0.02, 1}, {1, 0.02}},
         {{3, 3}, {0.02, 5}, {5, 0.02}}, {}, {}, {}, true},
        {QStringLiteral("x^2+y^2 <= 4"), logLog, logLogRange, {}, {{0.5, 0.5}, {0.02, 1}, {1, 0.02}},
         {{3, 3}, {0.02, 5}, {5, 0.02}}, {}, {}, {}, true},
        {QStringLiteral("1 < x < 100"), logX, logXRange, {}, {{10, 3.3}, {2, 5}, {50, -7}}, {{0.5, 3.3}, {500, 3.3}}, {},
         {{{1, -8}, {1, 8}}, {{100, -8}, {100, 8}}}},
        {QStringLiteral("1 <= x <= 100"), logX, logXRange, {}, {{10, 3.3}, {2, 5}}, {{0.5, 3.3}, {500, 3.3}},
         {{{1, -8}, {1, 8}}, {{100, -8}, {100, 8}}}},
        {QStringLiteral("1 < x <= 100"), logX, logXRange, {}, {{10, 3.3}, {2, 5}}, {{0.5, 3.3}, {500, 3.3}},
         {{{100, -8}, {100, 8}}}, {{{1, -8}, {1, 8}}}},
        {QStringLiteral("x*y > 1"), logLog, logLogRange, {}, {{10, 10}, {0.5, 50}}, {{0.1, 0.1}, {0.02, 5}}, {},
         {descending}},
        {QStringLiteral("x*y >= 1"), logLog, logLogRange, {}, {{10, 10}, {0.5, 50}}, {{0.1, 0.1}, {0.02, 5}},
         {descending}},
        {QStringLiteral("x < 0 or x > 10"), logX, logXRange, {}, {{50, 3.3}, {500, -5}}, {{5, 3.3}, {0.05, 3.3}}, {},
         {{{10, -8}, {10, 8}}}},
        {QStringLiteral("x > 0 and y > 0"), logLog, logLogRange, {}, {{0.02, 0.02}, {1, 1}, {50, 50}, {0.02, 50}},
         {}, {}, {}, {}, true},
        {QStringLiteral("x <= 0"), logX, logXRange, {}, {}, {{1, 3.3}, {0.05, 5}}, {}, {}, noSolution},
        {QStringLiteral("0 = 0"), logLog, logLogRange, {}, {{0.02, 0.02}, {1, 1}, {50, 50}}, {}, {}, {}, {}, true},
        {QStringLiteral("1 = 0"), logLog, logLogRange, {}, {}, {{0.02, 0.02}, {1, 1}, {50, 50}}, {}, {}, noSolution},
    };

    // An isolated point can cover just part of each pixel it touches.
    const int pointTolerance = (qAbs(pen.red() - base.red()) + qAbs(pen.green() - base.green())
                                + qAbs(pen.blue() - base.blue())) / 3;
    for (const Case& test : cases) {
        const char* name = qPrintable(test.expression);
        plots.restoreState(plotRows({test.expression}), independentPlotView(test.range.xMin, test.range.xMax,
                                                                           test.range.yMin, test.range.yMax, test.scales));
        QVERIFY2(canvas->scales() == test.scales, name);
        QString problem;
        const auto matches = [&](const QImage& image) {
            problem.clear();
            const int tolerance = test.curve.size() == 1 ? pointTolerance : 50;
            for (const QPointF& point : test.curve) {
                if (!plotImageHasCurveNear(canvas, image, point.x(), point.y(), 0, tolerance))
                    problem = QStringLiteral("no curve at %1, %2").arg(point.x()).arg(point.y());
            }
            for (const QPointF& point : test.filled) {
                if (!colorsMatch(plotImageColorAt(canvas, image, point.x(), point.y()), fill))
                    problem = QStringLiteral("no fill at %1, %2").arg(point.x()).arg(point.y());
            }
            for (const QPointF& point : test.empty) {
                if (!colorsMatch(plotImageColorAt(canvas, image, point.x(), point.y()), base))
                    problem = QStringLiteral("not empty at %1, %2").arg(point.x()).arg(point.y());
            }
            for (const auto& [from, to] : test.solid) {
                const double share = plotImageShareAlong(canvas, image, plotLine(canvas, from, to), pen);
                if (share <= 0.9)
                    problem = QStringLiteral("solid line from %1, %2 covers %3").arg(from.x()).arg(from.y()).arg(share);
            }
            for (const auto& [from, to] : test.dashed) {
                const double share = plotImageShareAlong(canvas, image, plotLine(canvas, from, to), pen);
                if (share < 0.3 || share > 0.8)
                    problem = QStringLiteral("dashed line from %1, %2 covers %3").arg(from.x()).arg(from.y()).arg(share);
            }
            if (test.clippedAtEdges) {
                const QRectF graph = canvas->graphRect();
                const double left = imageShareAlongPixels(image, graph.topLeft() + QPointF(1.5, 4),
                                                          graph.bottomLeft() + QPointF(1.5, -4), pen);
                const double bottom = imageShareAlongPixels(image, graph.bottomLeft() + QPointF(4, -1.5),
                                                            graph.bottomRight() + QPointF(-4, -1.5), pen);
                if (left > 0.02 || bottom > 0.02)
                    problem = QStringLiteral("lines along the edges: %1 %2").arg(left).arg(bottom);
            }
            if (message->text() != test.message)
                problem = QStringLiteral("message: ") + message->text();
            if (test.curve.isEmpty() && test.solid.isEmpty() && test.dashed.isEmpty() && test.clippedAtEdges == false
                && test.filled.isEmpty() && plotImageHasPenColor(canvas, image)) {
                problem = QStringLiteral("draws a curve");
            }
            return problem.isEmpty();
        };
        QTRY_VERIFY2(matches(canvas->grab().toImage()), qPrintable(test.expression + QStringLiteral(": ") + problem));
        // The full pass keeps what the first one showed.
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        QVERIFY2(matches(canvas->grab().toImage()), qPrintable(test.expression + QStringLiteral(": ") + problem));
        Q_UNUSED(name);
    }
}

void TestPlotsUi::plots_draw_logarithmic_grids()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(640, 420);
    canvas.setGrid(Settings::PlotsGridCartesian);
    // The part of the view above zero, four decades below its maximum.
    canvas.setScales({PlotScale::Log10, PlotScale::Linear});
    QVERIFY((canvas.range() == PlotRange{std::pow(10.0, -3), 10, -10, 10}));
    canvas.resetView();
    QVERIFY((canvas.range() == PlotRange{0.01, 100, -10, 10}));
    const QColor base = canvas.palette().color(QPalette::Base);
    const QColor text = canvas.palette().color(QPalette::Text);
    const auto distance = [](const QColor& a, const QColor& b) {
        return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue());
    };
    // How far the pixel within a pixel of a point that differs most from
    // the background lies toward the text color, from 0 to 1.
    const auto lineStrength = [&](const QImage& image, double x, double y) {
        const QPointF pixel = plotPixel(&canvas, x, y) * image.devicePixelRatio();
        double strongest = 0;
        // A crisp line snaps to the pixels, so it can lie in the row above
        // or below its place.
        for (const int row : {qFloor(pixel.y()), qCeil(pixel.y())}) {
            for (int dx = -2; dx <= 2; ++dx) {
                const QColor color = image.pixelColor(qRound(pixel.x()) + dx, row);
                strongest = qMax(strongest, double(distance(color, base)) / qMax(1, distance(text, base)));
            }
        }
        return strongest;
    };
    const auto check = [&]() {
        const QImage image = canvas.grab().toImage();
        // Lines at each decade, fainter ones at 2 to 9 times each power,
        // and none between them. Linear Y has its own lines.
        QVERIFY(lineStrength(image, 0.1, 3.3) > 0.1);
        QVERIFY(lineStrength(image, 1, 3.3) > 0.1);
        const double minor = lineStrength(image, 0.3, 3.3);
        QVERIFY(minor > 0.03 && minor < lineStrength(image, 1, 3.3));
        QVERIFY(lineStrength(image, 0.25, 3.3) < 0.02);
        QVERIFY(lineStrength(image, 0.25, 4) > 0.1);
    };
    check();
    // The vertical axis through x = 0 has no place on a logarithmic X axis.
    // The horizontal one stays.
    const QColor axis = legibleForegroundForBackground(base, canvas.palette().color(QPalette::Mid), 3.0);
    // Whether the axis color lies within a pixel of a point.
    const auto axisNear = [&](const QImage& image, double x, double y) {
        const QPointF pixel = plotPixel(&canvas, x, y) * image.devicePixelRatio();
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (colorsMatch(image.pixelColor(qRound(pixel.x()) + dx, qRound(pixel.y()) + dy), axis))
                    return true;
            }
        }
        return false;
    };
    canvas.setGrid(Settings::PlotsGridNone);
    QImage image = canvas.grab().toImage();
    QVERIFY(axisNear(image, 2.5, 0));
    QVERIFY(!axisNear(image, 1, 3.3));
    // A linear X axis with a logarithmic Y axis shows only the vertical one.
    canvas.setScales({PlotScale::Linear, PlotScale::Log10});
    canvas.resetView();
    QVERIFY((canvas.range() == PlotRange{-10, 10, 0.01, 100}));
    image = canvas.grab().toImage();
    QVERIFY(axisNear(image, 0, 3.3));
    QVERIFY(!axisNear(image, 2.5, 1));
    canvas.setScales({PlotScale::Log10, PlotScale::Log10});
    image = canvas.grab().toImage();
    QVERIFY(!axisNear(image, 1, 3.3));
    QVERIFY(!axisNear(image, 2.5, 1));

    // The lines follow the decades after panning, zooming and resizing.
    canvas.setScales({PlotScale::Log10, PlotScale::Linear});
    canvas.resetView();
    canvas.setGrid(Settings::PlotsGridCartesian);
    QTest::keyClick(&canvas, Qt::Key_Left);
    QTest::keyClick(&canvas, Qt::Key_Left);
    QTest::keyClick(&canvas, Qt::Key_Plus);
    QVERIFY(canvas.range().xMin < 0.005 && canvas.range().xMax > 1);
    check();
    canvas.resize(900, 300);
    check();
}

void TestPlotsUi::plots_navigate_logarithmic_axes()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(500, 300);
    canvas.setScales({PlotScale::Log10, PlotScale::Log10});
    canvas.resetView();
    QVERIFY((canvas.range() == PlotRange{0.01, 100, 0.01, 100}));
    const auto valueAt = [&canvas](const QPointF& pixel) {
        const QRectF graph = canvas.graphRect();
        const PlotRange view = canvas.view();
        return QPointF(std::pow(10.0, view.xMin + view.width() * (pixel.x() - graph.left()) / graph.width()),
                       std::pow(10.0, view.yMin + view.height() * (graph.bottom() - pixel.y()) / graph.height()));
    };
    const auto scroll = [&canvas](const QPointF& position, int amount, Qt::KeyboardModifiers modifiers) {
        QWheelEvent event(position, canvas.mapToGlobal(position), {}, {0, amount}, Qt::NoButton, modifiers,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(&canvas, &event);
    };
    const auto decades = [&canvas]() { return QPointF(canvas.view().width(), canvas.view().height()); };

    // Zooming keeps the original coordinate under the pointer, on both axes.
    const QPointF mouse = canvas.graphRect().topLeft() + QPointF(70, 40);
    const QPointF before = valueAt(mouse);
    scroll(mouse, 120, Qt::NoModifier);
    QVERIFY(qAbs(valueAt(mouse).x() / before.x() - 1) < 1e-9);
    QVERIFY(qAbs(valueAt(mouse).y() / before.y() - 1) < 1e-9);
    QVERIFY(qAbs(decades().x() - 4 * 0.8) < 1e-12);
    QVERIFY(qAbs(decades().y() - 4 * 0.8) < 1e-12);
    // Zooming out again returns to the same view.
    scroll(mouse, -120, Qt::NoModifier);
    QVERIFY(qAbs(canvas.range().xMin / 0.01 - 1) < 1e-9);
    QVERIFY(qAbs(canvas.range().yMax / 100 - 1) < 1e-9);

    // Each axis zooms on its own.
    scroll(mouse, 240, Qt::ShiftModifier);
    QVERIFY(qAbs(decades().x() - 4 * 0.64) < 1e-12);
    QVERIFY(qAbs(decades().y() - 4) < 1e-12);
    scroll(mouse, 240, Qt::AltModifier);
    QVERIFY(qAbs(decades().y() - 4 * 0.64) < 1e-12);

    // Panning multiplies both bounds by the same factor.
    const PlotRange start = canvas.range();
    QTest::keyClick(&canvas, Qt::Key_Left);
    const double factor = canvas.range().xMin / start.xMin;
    QVERIFY(factor < 1);
    QVERIFY(qAbs(canvas.range().xMax / start.xMax / factor - 1) < 1e-12);
    QVERIFY(qAbs(canvas.range().xMax / canvas.range().xMin / (start.xMax / start.xMin) - 1) < 1e-12);
    QCOMPARE(canvas.range().yMin, start.yMin);

    // Zooming stops at 0.01 and 12 decades.
    scroll(mouse, 120000, Qt::NoModifier);
    QVERIFY(qAbs(decades().x() - 0.01) < 1e-12);
    QVERIFY(qAbs(decades().y() - 0.01) < 1e-12);
    const PlotRange narrowest = canvas.view();
    QCOMPARE(PlotAxis::checkTransformedBounds(PlotAxis::logLimits, narrowest.xMin, narrowest.xMax),
             PlotAxis::BoundsError::None);
    scroll(canvas.graphRect().center(), 1200, Qt::NoModifier);
    QVERIFY(canvas.view() == narrowest);
    scroll(canvas.graphRect().center(), -120000, Qt::NoModifier);
    QVERIFY(qAbs(decades().x() - 12) < 1e-12);
    QVERIFY(qAbs(decades().y() - 12) < 1e-12);

    // Panning stops at 1e100 and keeps the span.
    for (int k = 0; k < 200; ++k)
        QTest::keyClick(&canvas, Qt::Key_Right);
    QCOMPARE(canvas.range().xMax, 1e100);
    QVERIFY(qAbs(decades().x() - 12) < 1e-12);
    for (int k = 0; k < 200; ++k)
        QTest::keyClick(&canvas, Qt::Key_Down);
    QVERIFY(qAbs(canvas.range().yMin / 1e-100 - 1) < 1e-12);
    QVERIFY(qAbs(decades().y() - 12) < 1e-12);
    // Dragging past the limit stays there, and back moves at once.
    const QPointF center = canvas.graphRect().center();
    QTest::mousePress(&canvas, Qt::LeftButton, {}, center.toPoint());
    QTest::mouseMove(&canvas, (center - QPointF(150, 0)).toPoint());
    QCOMPARE(canvas.range().xMax, 1e100);
    QTest::mouseMove(&canvas, (center + QPointF(50, 0)).toPoint());
    QVERIFY(canvas.range().xMax < 1e100);
    QTest::mouseRelease(&canvas, Qt::LeftButton, {}, (center + QPointF(50, 0)).toPoint());

    // Reset View keeps the scales.
    canvas.resetView();
    QVERIFY((canvas.scales() == PlotScales{PlotScale::Log10, PlotScale::Log10}));
    QVERIFY((canvas.range() == PlotRange{0.01, 100, 0.01, 100}));

    // Mixed scales keep the limits of each axis.
    canvas.setScales({PlotScale::Linear, PlotScale::Log10});
    QVERIFY((canvas.range() == PlotRange{0.01, 100, 0.01, 100}));
    scroll(canvas.graphRect().center(), -12000, Qt::NoModifier);
    QCOMPARE(canvas.range().xMin, -100.0);
    QCOMPARE(canvas.range().xMax, 100.0);
    QVERIFY(qAbs(decades().y() - 12) < 1e-12);
    scroll(canvas.graphRect().center(), 12000, Qt::NoModifier);
    QVERIFY(qAbs(canvas.range().width() - 0.02) < 1e-12);
    QVERIFY(qAbs(decades().y() - 0.01) < 1e-12);

    // A new scale keeps the other axis as it is.
    canvas.setRange({-10, 10, 0.5, 20});
    canvas.setScales({PlotScale::Log10, PlotScale::Log10});
    QVERIFY(qAbs(canvas.range().xMin / 0.001 - 1) < 1e-12);
    QCOMPARE(canvas.range().xMax, 10.0);
    QCOMPARE(canvas.range().yMin, 0.5);
    QCOMPARE(canvas.range().yMax, 20.0);
    canvas.setScales({});
    QVERIFY(qAbs(canvas.range().xMin - 0.001) < 1e-15);
    QCOMPARE(canvas.range().xMax, 10.0);
    // Bounds that do not suit the scales change nothing.
    canvas.setScales({PlotScale::Log10, PlotScale::Linear});
    const PlotRange kept = canvas.range();
    canvas.setRange({-1, 10, -10, 10});
    QVERIFY(canvas.range() == kept);
    QVERIFY(!canvas.setAxes({PlotScale::Log10, PlotScale::Log10}, {1, 10, 1e-7, 1e6}));
    QVERIFY(canvas.range() == kept);
    QVERIFY(canvas.setAxes({PlotScale::Log10, PlotScale::Log10}, {1, 10, 1e-6, 1e6}));
    QVERIFY((canvas.range() == PlotRange{1, 10, 1e-6, 1e6}));
}

void TestPlotsUi::plots_switch_axis_scales_in_the_axes_dialog()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    QVERIFY(canvas && axes && reset);
    useIndependentAxes(plots);
    reset->click();

    const auto withDialog = [&](const std::function<void(QDialog*)>& actions) {
        QTimer::singleShot(0, &plots, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]() {
                if (dialog->isVisible())
                    dialog->reject();
            });
            actions(dialog);
        });
        axes->click();
    };
    withDialog([&](QDialog* dialog) {
        QCOMPARE(dialog->windowTitle(), QStringLiteral("Axes & Grid"));
        auto* xScale = dialog->findChild<QComboBox*>(QStringLiteral("plotXScale"));
        auto* yScale = dialog->findChild<QComboBox*>(QStringLiteral("plotYScale"));
        auto* xMin = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"));
        auto* xMax = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"));
        auto* error = dialog->findChild<QLabel*>(QStringLiteral("plotRangeError"));
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(xScale && yScale && xMin && xMax && error && buttons);
        QCOMPARE(xScale->currentData().toInt(), int(PlotScale::Linear));
        QCOMPARE(yScale->currentData().toInt(), int(PlotScale::Linear));
        QCOMPARE(xScale->itemText(1), QStringLiteral("Logarithmic"));
        // A logarithmic axis shows the part of the view above zero.
        xScale->setCurrentIndex(xScale->findData(int(PlotScale::Log10)));
        QVERIFY(qAbs(xMin->value() - 0.001) < 1e-15);
        QCOMPARE(xMax->value(), 10.0);
        // Bounds can be typed in scientific notation.
        QString partial = QStringLiteral("1e");
        int position = int(partial.size());
        QCOMPARE(xMin->validate(partial, position), QValidator::Intermediate);
        partial = QStringLiteral("1e-");
        QCOMPARE(xMin->validate(partial, position), QValidator::Intermediate);
        partial = QStringLiteral("1e-50");
        QCOMPARE(xMin->validate(partial, position), QValidator::Acceptable);
        partial = QStringLiteral("-1");
        QCOMPARE(xMin->validate(partial, position), QValidator::Acceptable);
        // A step changes a logarithmic bound by a decade.
        xMax->stepUp();
        QCOMPARE(xMax->value(), 100.0);
        // Bounds that do not suit the scale give a reason.
        xMin->setValue(-1);
        buttons->button(QDialogButtonBox::Ok)->click();
        QVERIFY(dialog->isVisible());
        QCOMPARE(error->text(),
                 QStringLiteral("On a logarithmic scale, the X bounds must be above 0."));
        xMin->setValue(5);
        xMax->setValue(5.05);
        buttons->button(QDialogButtonBox::Ok)->click();
        QVERIFY(dialog->isVisible());
        QCOMPARE(error->text(),
                 QStringLiteral("On a logarithmic scale, the X maximum must be at least 1.023293 times the minimum."));
        xMin->setValue(1e-7);
        xMax->setValue(1e6);
        buttons->button(QDialogButtonBox::Ok)->click();
        QVERIFY(dialog->isVisible());
        QCOMPARE(error->text(),
                 QStringLiteral("On a logarithmic scale, the X maximum can be at most 1e+12 times the minimum."));
        // Back on the scale of the view, the axis shows its bounds again.
        xScale->setCurrentIndex(xScale->findData(int(PlotScale::Linear)));
        QCOMPARE(xMin->value(), -10.0);
        QCOMPARE(xMax->value(), 10.0);
        QVERIFY(error->isHidden());
        xScale->setCurrentIndex(xScale->findData(int(PlotScale::Log10)));
        xMin->setValue(0.01);
        xMax->setValue(1000);
        buttons->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    QVERIFY((canvas->scales() == PlotScales{PlotScale::Log10, PlotScale::Linear}));
    QVERIFY((canvas->range() == PlotRange{0.01, 1000, -10, 10}));
    QCOMPARE(plots.viewState().value(QStringLiteral("xScale")).toString(), QStringLiteral("log10"));
    QVERIFY(!plots.viewState().contains(QStringLiteral("yScale")));

    // Reset View keeps the scales.
    reset->click();
    QVERIFY((canvas->scales() == PlotScales{PlotScale::Log10, PlotScale::Linear}));
    QVERIFY((canvas->range() == PlotRange{0.01, 100, -10, 10}));

    // Restore Defaults returns both axes to linear scales and default bounds.
    withDialog([&](QDialog* dialog) {
        auto* xScale = dialog->findChild<QComboBox*>(QStringLiteral("plotXScale"));
        auto* yScale = dialog->findChild<QComboBox*>(QStringLiteral("plotYScale"));
        auto* yMin = dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMin"));
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(xScale && yScale && yMin && buttons);
        QCOMPARE(xScale->currentData().toInt(), int(PlotScale::Log10));
        yScale->setCurrentIndex(yScale->findData(int(PlotScale::Log10)));
        buttons->button(QDialogButtonBox::RestoreDefaults)->click();
        QCOMPARE(xScale->currentData().toInt(), int(PlotScale::Linear));
        QCOMPARE(yScale->currentData().toInt(), int(PlotScale::Linear));
        QCOMPARE(yMin->value(), -10.0);
        buttons->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    QVERIFY(canvas->scales() == PlotScales{});
    QVERIFY(canvas->range() == PlotRange{});
    QVERIFY(!plots.viewState().contains(QStringLiteral("range")));
}

void TestPlotsUi::plots_keep_axis_scales_after_relaunch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;

    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* page = window.findChild<PlotsWidget*>();
        QVERIFY(page);
        auto* canvas = page->findChild<PlotCanvas*>();
        auto* expression = page->findChild<QLineEdit*>(QStringLiteral("plotExpression"));
        QVERIFY(canvas && expression);
        expression->setText(QStringLiteral("x^2"));
        canvas->setScales({PlotScale::Linear, PlotScale::Log10});
        canvas->setRange({-5, 5, 1e-3, 1e5});
        QTest::keyClick(canvas, Qt::Key_Plus);
        const QJsonObject view = window.findChild<ResultDisplay*>()->session()->plot().view;
        QCOMPARE(view.value(QStringLiteral("yScale")).toString(), QStringLiteral("log10"));
        QVERIFY(!view.contains(QStringLiteral("xScale")));
        window.persistSessionAndSettingsForShutdown();
    }

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* page = restored.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* canvas = page->findChild<PlotCanvas*>();
    QVERIFY(canvas);
    QTRY_COMPARE(page->findChild<QLineEdit*>(QStringLiteral("plotExpression"))->text(), QStringLiteral("x^2"));
    QVERIFY((canvas->scales() == PlotScales{PlotScale::Linear, PlotScale::Log10}));
    // The key zoomed into 6.4 of the 8 decades, around their middle.
    QCOMPARE(canvas->range().xMin, -4.0);
    QVERIFY(qAbs(canvas->range().yMin / std::pow(10.0, -2.2) - 1) < 1e-12);
    QVERIFY(qAbs(canvas->range().yMax / std::pow(10.0, 4.2) - 1) < 1e-12);
    QTest::keyClick(canvas, Qt::Key_Minus);
    QVERIFY(qAbs(canvas->range().yMin / 1e-3 - 1) < 1e-12);
    QVERIFY(qAbs(canvas->range().yMax / 1e5 - 1) < 1e-12);
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 3, 9), samplingWaitMs);
}

void TestPlotsUi::plots_restore_invalid_axis_scales_safely()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(500, 300);
    const auto restore = [&canvas](const QJsonObject& state) {
        canvas.restoreViewState(state);
        const PlotRange range = canvas.range();
        return std::make_pair(canvas.scales(), range);
    };
    const auto range = [](double xMin, double xMax, double yMin, double yMax) {
        return QJsonObject{{QStringLiteral("xMin"), xMin}, {QStringLiteral("xMax"), xMax},
                           {QStringLiteral("yMin"), yMin}, {QStringLiteral("yMax"), yMax}};
    };
    // Unknown scales are linear.
    auto [scales, bounds] = restore({{QStringLiteral("xScale"), QStringLiteral("log2")},
                                     {QStringLiteral("yScale"), 3}});
    QVERIFY(scales == PlotScales{});
    QVERIFY(bounds == PlotRange{});
    // A logarithmic scale without a range shows its default bounds.
    std::tie(scales, bounds) = restore({{QStringLiteral("xScale"), QStringLiteral("log10")}});
    QVERIFY((scales == PlotScales{PlotScale::Log10, PlotScale::Linear}));
    QVERIFY((bounds == PlotRange{0.01, 100, -10, 10}));
    // Bounds that do not suit the scale give the part above zero, or the
    // default bounds.
    std::tie(scales, bounds) = restore({{QStringLiteral("xScale"), QStringLiteral("log10")},
                                        {QStringLiteral("yScale"), QStringLiteral("log10")},
                                        {QStringLiteral("range"), range(-5, 10, -10, -1)}});
    QVERIFY((scales == PlotScales{PlotScale::Log10, PlotScale::Log10}));
    QVERIFY(qAbs(bounds.xMin / 1e-3 - 1) < 1e-12);
    QCOMPARE(bounds.xMax, 10.0);
    QVERIFY((PlotAxis::Bounds{bounds.yMin, bounds.yMax} == PlotAxis::Bounds{0.01, 100}));
    // Bounds past the limits come back within them.
    std::tie(scales, bounds) = restore({{QStringLiteral("yScale"), QStringLiteral("log10")},
                                        {QStringLiteral("range"), range(-10, 10, 1e-130, 1e-125)}});
    QCOMPARE(bounds.yMin, 1e-100);
    QVERIFY(qAbs(bounds.yMax / 1e-95 - 1) < 1e-12);
    std::tie(scales, bounds) = restore({{QStringLiteral("yScale"), QStringLiteral("log10")},
                                        {QStringLiteral("range"), range(-10, 10, 1e-20, 1e20)}});
    QVERIFY(qAbs(std::log10(bounds.yMax) - std::log10(bounds.yMin) - 12) < 1e-9);
    // The saved state round-trips.
    canvas.setScales({PlotScale::Log10, PlotScale::Log10});
    canvas.setRange({3e-7, 2e4, 0.5, 70});
    const QJsonObject saved = canvas.viewState();
    canvas.restoreViewState({});
    QVERIFY(canvas.scales() == PlotScales{});
    canvas.restoreViewState(saved);
    QVERIFY((canvas.scales() == PlotScales{PlotScale::Log10, PlotScale::Log10}));
    QVERIFY(qAbs(canvas.range().xMin / 3e-7 - 1) < 1e-14);
    QVERIFY(qAbs(canvas.range().yMax / 70 - 1) < 1e-14);
}

void TestPlotsUi::plots_keep_the_view_when_axes_are_accepted_unchanged()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* axes = plots.findChild<QPushButton*>(QStringLiteral("plotAxisRange"));
    QVERIFY(canvas && axes);
    useIndependentAxes(plots);
    const auto scroll = [canvas](int amount, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        // Off center, so that the bounds are not round numbers.
        const QPointF position = canvas->graphRect().topLeft() + QPointF(83.37, 61.21);
        QWheelEvent event(position, canvas->mapToGlobal(position), {}, {0, amount}, Qt::NoButton, modifiers,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas, &event);
    };
    const auto acceptDialog = [&](const std::function<void(QDialog*)>& edit = {}) {
        QTimer::singleShot(0, &plots, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]() {
                if (dialog->isVisible())
                    dialog->reject();
            });
            if (edit) {
                edit(dialog);
            } else {
                // The fields show every digit of the bounds.
                const PlotRange range = canvas->range();
                const double bounds[] = {range.xMin, range.xMax, range.yMin, range.yMax};
                const char* names[] = {"plotXMin", "plotXMax", "plotYMin", "plotYMax"};
                for (int k = 0; k < 4; ++k) {
                    auto* field = dialog->findChild<QDoubleSpinBox*>(QLatin1String(names[k]));
                    field->interpretText();
                    QVERIFY2(field->value() == bounds[k],
                             qPrintable(field->text() + QStringLiteral(" for ") + QString::number(bounds[k], 'g', 17)));
                    QCOMPARE(field->valueFromText(field->text()), bounds[k]);
                }
            }
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            QCOMPARE(dialog->result(), int(QDialog::Accepted));
        });
        axes->click();
    };
    struct View {
        const char* name;
        std::function<void()> reach;
    };
    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    const QVector<View> views{
        {"narrowest logarithmic", [&]() {
             canvas->setScales(logLog);
             canvas->resetView();
             scroll(12000);
         }},
        {"widest logarithmic", [&]() { scroll(-12000); }},
        {"near 1e-100", [&]() {
             QVERIFY(canvas->setAxes(logLog, {1e-100, 1e-96, 1e-100, 1e-91}));
             scroll(120);
             QTest::keyClick(canvas, Qt::Key_Left);
             QTest::keyClick(canvas, Qt::Key_Down);
         }},
        {"near 1e100", [&]() {
             QVERIFY(canvas->setAxes(logLog, {1e96, 1e100, 1e91, 1e100}));
             scroll(120);
             QTest::keyClick(canvas, Qt::Key_Right);
             QTest::keyClick(canvas, Qt::Key_Up);
         }},
        {"narrowest near 1e100", [&]() { scroll(12000); }},
        {"linear X, logarithmic Y", [&]() {
             canvas->setScales({PlotScale::Linear, PlotScale::Log10});
             QVERIFY(canvas->setAxes({PlotScale::Linear, PlotScale::Log10}, {-3.3, 7.1, 2e-5, 3e3}));
             scroll(240);
         }},
        {"logarithmic X, linear Y", [&]() {
             QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Linear}, {3e-7, 2e2, -0.0123, 0.0177}));
             scroll(360);
         }},
        {"linear at the limits", [&]() {
             QVERIFY(canvas->setAxes({}, {-100, 100, -0.01, 0.01}));
             scroll(-120, Qt::ShiftModifier);
         }},
    };
    for (const View& view : views) {
        view.reach();
        const PlotScales scales = canvas->scales();
        const PlotRange before = canvas->view();
        QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
        acceptDialog();
        QVERIFY2(canvas->scales() == scales, view.name);
        QVERIFY2(canvas->view() == before,
                 qPrintable(QStringLiteral("%1: %2 %3 -> %4 %5").arg(QLatin1String(view.name))
                                .arg(before.xMin, 0, 'g', 17).arg(before.yMax, 0, 'g', 17)
                                .arg(canvas->view().xMin, 0, 'g', 17).arg(canvas->view().yMax, 0, 'g', 17)));
        QVERIFY2(changes.isEmpty(), view.name);
    }

    // Bounds typed close to the smallest span stay as they are.
    canvas->setScales(logLog);
    acceptDialog([](QDialog* dialog) {
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"))->setValue(0.98856);
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"))->setValue(1.01159);
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMin"))->setValue(1e-6);
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMax"))->setValue(1e6);
    });
    QCOMPARE(canvas->view().xMin, std::log10(0.98856));
    QCOMPARE(canvas->view().xMax, std::log10(1.01159));
    QCOMPARE(canvas->view().yMin, -6.0);
    QCOMPARE(canvas->view().yMax, 6.0);
    // The bounds shown then stay valid.
    const PlotRange shown = canvas->range();
    QCOMPARE(PlotAxis::checkBounds(PlotScale::Log10, shown.xMin, shown.xMax), PlotAxis::BoundsError::None);
    // At the highest coordinate.
    acceptDialog([](QDialog* dialog) {
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"))->setValue(1e88);
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"))->setValue(1e100);
    });
    QCOMPARE(canvas->view().xMax, 100.0);
    QCOMPARE(canvas->view().xMin, 88.0);
    QCOMPARE(canvas->range().xMax, 1e100);
}

void TestPlotsUi::plots_lay_out_axis_labels_without_overlaps()
{
    PlotCanvas canvas(nullptr);
    const QVector<QSize> sizes{{170, 620}, {160, 140}, {240, 900}, {900, 180}, {520, 400}};
    // Views of a logarithmic axis: decades shown, from the lowest
    // coordinate, the middle and the highest coordinate.
    const QVector<double> spans{0.01, 0.05, 0.3, 0.9, 1.5, 4, 8, 12};
    QStringList allProblems;
    QString problem;
    const QColor base = canvas.palette().color(QPalette::Base);
    const auto check = [&](const QString& name) {
        const QList<PlotCanvas::AxisLabel> labels = canvas.axisLabels();
        const QRectF bounds = canvas.rect();
        // Everything drawn beside the chart lies within a label, so each
        // label rectangle holds all of its text, exponents included.
        const QImage image = canvas.grab().toImage();
        const double scale = image.devicePixelRatio();
        const QRectF graph = canvas.graphRect().adjusted(-1.5, -1.5, 1.5, 1.5);
        for (int y = 0; y < image.height() && problem.isEmpty(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QPointF point((x + 0.5) / scale, (y + 0.5) / scale);
                if (graph.contains(point) || colorsMatch(image.pixelColor(x, y), base, 60))
                    continue;
                // Hinting can move a glyph a pixel along its line, as on
                // Windows, and antialiasing adds one more. Labels lie at
                // least 5 pixels apart.
                const bool inLabel = std::any_of(labels.cbegin(), labels.cend(), [&](const PlotCanvas::AxisLabel& label) {
                    return label.rect.adjusted(-2, -1, 2, 1).contains(point);
                });
                if (!inLabel) {
                    problem = name + QStringLiteral(": ink outside the labels at %1, %2").arg(point.x()).arg(point.y());
                    const auto nearest = std::min_element(labels.cbegin(), labels.cend(),
                        [&](const PlotCanvas::AxisLabel& a, const PlotCanvas::AxisLabel& b) {
                            return QLineF(a.rect.center(), point).length() < QLineF(b.rect.center(), point).length();
                        });
                    if (nearest != labels.cend()) {
                        const QRectF rect = nearest->rect;
                        problem += QStringLiteral(", next to %1 at %2, %3 to %4, %5")
                                       .arg(nearest->text).arg(rect.left()).arg(rect.top())
                                       .arg(rect.right()).arg(rect.bottom());
                    }
                    break;
                }
            }
        }
        for (Qt::Orientation axis : {Qt::Horizontal, Qt::Vertical}) {
            QList<PlotCanvas::AxisLabel> ofAxis;
            for (const PlotCanvas::AxisLabel& label : labels) {
                if (label.axis == axis)
                    ofAxis.append(label);
            }
            const bool logarithmic = (axis == Qt::Horizontal ? canvas.scales().x : canvas.scales().y) == PlotScale::Log10;
            const QString where = name + (axis == Qt::Horizontal ? QStringLiteral(" X") : QStringLiteral(" Y"));
            // Within a decade, the axis shows its multiplier once, beside the
            // graph: at the right end of the X labels, or at the top of the
            // Y labels.
            const PlotRange view = canvas.view();
            const int shared = !logarithmic ? 0
                : axis == Qt::Horizontal    ? PlotTicks::sharedExponent(view.xMin, view.xMax)
                                            : PlotTicks::sharedExponent(view.yMin, view.yMax);
            const QRectF graphRect = canvas.graphRect();
            qsizetype multipliers = 0;
            for (const PlotCanvas::AxisLabel& label : std::as_const(ofAxis)) {
                if (!label.multiplier)
                    continue;
                ++multipliers;
                if (label.text != PlotTicks::multiplierLabel(shared) || !label.scripted)
                    problem = where + QStringLiteral(": multiplier ") + plainLabel(label.text);
                if (label.rect.intersects(graphRect))
                    problem = where + QStringLiteral(": multiplier over the graph");
                if (axis == Qt::Horizontal
                    && (label.rect.left() < graphRect.right() || label.rect.bottom() > graphRect.bottom() + 1
                        || label.rect.right() > bounds.right())) {
                    problem = where + QStringLiteral(": multiplier not at the right end");
                }
                if (axis == Qt::Vertical && (label.rect.top() > 1 || label.rect.right() > graphRect.left()))
                    problem = where + QStringLiteral(": multiplier not at the top");
            }
            if (multipliers != (shared != 0 ? 1 : 0))
                problem = where + QStringLiteral(": %1 multipliers for 10^%2").arg(multipliers).arg(shared);
            // A short axis can have room for one label only.
            const double length = axis == Qt::Horizontal ? graphRect.width() : graphRect.height();
            if (logarithmic && ofAxis.size() - multipliers < (length >= 150 ? 2 : 1))
                problem = where + QStringLiteral(": %1 labels").arg(ofAxis.size() - multipliers);
            QSet<QString> texts;
            for (qsizetype i = 0; i < ofAxis.size(); ++i) {
                const PlotCanvas::AxisLabel& label = ofAxis.at(i);
                if (texts.contains(label.text))
                    problem = where + QStringLiteral(": twice ") + label.text;
                texts.insert(label.text);
                if (label.rect.left() < 0 || label.rect.right() > bounds.right() + 1 || label.rect.top() < 0
                    || label.rect.bottom() > bounds.bottom() + 1) {
                    problem = where + QStringLiteral(": outside ") + label.text;
                }
                // Labels of a logarithmic axis are whole, measured with their
                // raised exponents.
                if (logarithmic
                    && (!label.scripted || label.text.contains(QChar(0x2026))
                        || label.rect.width() < ScriptedText::width(label.text, canvas.font()) - 0.5)) {
                    problem = where + QStringLiteral(": not whole ") + label.text;
                }
                if (!logarithmic && label.scripted)
                    problem = where + QStringLiteral(": scripted on a linear axis");
                if (logarithmic && (label.text.startsWith(QLatin1Char('-')) || label.text == QLatin1String("0")))
                    problem = where + QStringLiteral(": not above zero ") + label.text;
                for (qsizetype j = i + 1; j < ofAxis.size(); ++j) {
                    if (label.rect.intersects(ofAxis.at(j).rect))
                        problem = where + QStringLiteral(": ") + label.text + QStringLiteral(" overlaps ")
                            + ofAxis.at(j).text;
                }
            }
        }
        return problem.isEmpty();
    };
    for (const QSize& size : sizes) {
        canvas.resize(size);
        for (const PlotScales& scales : {PlotScales{}, PlotScales{PlotScale::Log10, PlotScale::Linear},
                                         PlotScales{PlotScale::Linear, PlotScale::Log10},
                                         PlotScales{PlotScale::Log10, PlotScale::Log10}}) {
            canvas.setScales(scales);
            canvas.resetView();
            QVERIFY2(check(QStringLiteral("%1x%2 default").arg(size.width()).arg(size.height())), qPrintable(problem));
            for (double span : spans) {
                for (double start : {-100.0, -span / 2, 100 - span, 37.3}) {
                    PlotRange view = PlotAxis::forward(scales, canvas.range());
                    const auto place = [&](PlotScale scale, double& minimum, double& maximum) {
                        if (scale == PlotScale::Log10) {
                            minimum = start;
                            maximum = start + span;
                        }
                    };
                    place(scales.x, view.xMin, view.xMax);
                    place(scales.y, view.yMin, view.yMax);
                    QVERIFY(canvas.setAxes(scales, PlotAxis::inverse(scales, view)));
                    const QString name = QStringLiteral("%1x%2, %3 decades from %4")
                                             .arg(size.width()).arg(size.height()).arg(span).arg(start);
                    if (!check(name)) {
                        allProblems.append(problem);
                        problem.clear();
                    }
                }
            }
        }
    }
    QVERIFY2(allProblems.isEmpty(), qPrintable(allProblems.join(QLatin1Char('\n'))));
}

void TestPlotsUi::plots_draw_geometry_near_the_coordinate_limits()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QColor base = canvas->palette().color(QPalette::Base);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor fill = blended(base, pen, PlotCanvas::defaultFillOpacity);
    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    const PlotScales logX{PlotScale::Log10, PlotScale::Linear};
    const PlotRange low{1e-100, 1e-96, 1e-100, 1e-96};
    const PlotRange high{1e96, 1e100, 1e96, 1e100};

    struct Case {
        QString expression;
        PlotScales scales;
        PlotRange range;
        QVector<QPointF> curve;
        QVector<QPointF> filled;
        QVector<QPointF> empty;
        QVector<std::pair<QPointF, QPointF>> solid;
        QVector<std::pair<QPointF, QPointF>> dashed;
    };
    const QVector<Case> cases{
        {QStringLiteral("x / 1e-100"), logLog, {1e-100, 1e-96, 1, 1e4}, {{2e-100, 2}, {1e-98, 100}, {5e-97, 5000}},
         {}, {{1e-98, 10}, {1e-98, 1000}}},
        {QStringLiteral("x / 1e100"), logLog, {1e96, 1e100, 1e-4, 1}, {{2e96, 2e-4}, {1e98, 0.01}, {5e99, 0.5}},
         {}, {{1e98, 0.1}, {1e98, 0.001}}},
        {QStringLiteral("y = x"), logLog, low, {{2e-100, 2e-100}, {1e-98, 1e-98}, {5e-97, 5e-97}}, {},
         {{1e-98, 1e-97}, {1e-97, 1e-98}}},
        {QStringLiteral("y = x"), logLog, high, {{2e96, 2e96}, {1e98, 1e98}, {5e99, 5e99}}, {},
         {{1e98, 1e97}, {1e97, 1e98}}},
        {QStringLiteral("x - y = 0"), logLog, low, {{2e-100, 2e-100}, {1e-98, 1e-98}, {5e-97, 5e-97}}, {},
         {{1e-98, 1e-97}}},
        {QStringLiteral("x - y = 0"), logLog, high, {{2e96, 2e96}, {1e98, 1e98}, {5e99, 5e99}}, {}, {{1e98, 1e97}}},
        {QStringLiteral("x * y = 1"), logLog, {1e-100, 1e-96, 1e96, 1e100},
         {{2e-100, 5e99}, {1e-98, 1e98}, {5e-97, 2e96}}, {}, {{1e-98, 1e97}, {1e-97, 1e98}}},
        {QStringLiteral("x * y = 1"), logLog, {1e96, 1e100, 1e-100, 1e-96},
         {{2e96, 5e-97}, {1e98, 1e-98}, {5e99, 2e-100}}, {}, {{1e98, 1e-97}}},
        {QStringLiteral("1e-99 < x < 1e-98"), logX, {1e-100, 1e-96, -10, 10}, {}, {{3e-99, 3.3}, {6e-99, -5}},
         {{3e-100, 3.3}, {3e-98, 3.3}}, {}, {{{1e-99, -8}, {1e-99, 8}}, {{1e-98, -8}, {1e-98, 8}}}},
        {QStringLiteral("1e98 < x < 1e99"), logX, {1e96, 1e100, -10, 10}, {}, {{3e98, 3.3}, {6e98, -5}},
         {{3e97, 3.3}, {3e99, 3.3}}, {}, {{{1e98, -8}, {1e98, 8}}, {{1e99, -8}, {1e99, 8}}}},
        {QStringLiteral("1e98 <= x <= 1e99"), logX, {1e96, 1e100, -10, 10}, {}, {{3e98, 3.3}}, {{3e99, 3.3}},
         {{{1e98, -8}, {1e98, 8}}, {{1e99, -8}, {1e99, 8}}}},
    };
    QString problem;
    const auto matches = [&](const Case& test) {
        const QImage image = canvas->grab().toImage();
        problem.clear();
        for (const QPointF& point : test.curve) {
            if (!plotImageHasCurveNear(canvas, image, point.x(), point.y()))
                problem = QStringLiteral("no curve at %1, %2").arg(point.x()).arg(point.y());
        }
        for (const QPointF& point : test.filled) {
            if (!colorsMatch(plotImageColorAt(canvas, image, point.x(), point.y()), fill))
                problem = QStringLiteral("no fill at %1, %2").arg(point.x()).arg(point.y());
        }
        for (const QPointF& point : test.empty) {
            if (!colorsMatch(plotImageColorAt(canvas, image, point.x(), point.y()), base))
                problem = QStringLiteral("not empty at %1, %2").arg(point.x()).arg(point.y());
        }
        for (const auto& [from, to] : test.solid) {
            const double share = plotImageShareAlong(canvas, image, plotLine(canvas, from, to), pen);
            if (share <= 0.9)
                problem = QStringLiteral("solid line at %1 covers %2").arg(from.x()).arg(share);
        }
        for (const auto& [from, to] : test.dashed) {
            const double share = plotImageShareAlong(canvas, image, plotLine(canvas, from, to), pen);
            if (share < 0.3 || share > 0.8)
                problem = QStringLiteral("dashed line at %1 covers %2").arg(from.x()).arg(share);
        }
        if (!message->text().isEmpty())
            problem = QStringLiteral("message: ") + message->text();
        return problem.isEmpty();
    };
    // Each label of a decade lies at its own place on the axis.
    const auto labelsInPlace = [&]() {
        for (const PlotCanvas::AxisLabel& label : canvas->axisLabels()) {
            const double value = labelValue(label.text);
            const PlotScale scale = label.axis == Qt::Horizontal ? canvas->scales().x : canvas->scales().y;
            if (std::isnan(value) || (scale == PlotScale::Log10 && !(value > 0)))
                return false;
            const QPointF pixel = label.axis == Qt::Horizontal ? plotPixel(canvas, value, canvas->range().yMin)
                                                               : plotPixel(canvas, canvas->range().xMin, value);
            const bool clamped = label.rect.left() <= 0 || label.rect.right() >= canvas->width() - 1.5;
            if (label.axis == Qt::Horizontal && !clamped && qAbs(label.rect.center().x() - pixel.x()) > 1)
                return false;
            if (label.axis == Qt::Vertical && qAbs(label.rect.center().y() - pixel.y()) > 2)
                return false;
        }
        return true;
    };
    for (const Case& test : cases) {
        plots.restoreState(plotRows({test.expression}),
                           plotView(test.range.xMin, test.range.xMax, test.range.yMin, test.range.yMax, test.scales));
        const QString name = test.expression + QStringLiteral(" from %1").arg(test.range.xMin);
        QVERIFY2((canvas->range() == test.range), qPrintable(name));
        QTRY_VERIFY2(matches(test), qPrintable(name + QStringLiteral(": ") + problem));
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        QVERIFY2(matches(test), qPrintable(name + QStringLiteral(": ") + problem));
        QVERIFY2(labelsInPlace(), qPrintable(name));
        QStringList labels;
        for (const PlotCanvas::AxisLabel& label : canvas->axisLabels()) {
            if (label.axis == Qt::Horizontal)
                labels.append(plainLabel(label.text));
        }
        const QString first = test.range.xMin < 1 ? QStringLiteral("10^-100") : QStringLiteral("10^96");
        const QString last = test.range.xMin < 1 ? QStringLiteral("10^-96") : QStringLiteral("10^100");
        QVERIFY2(labels.contains(first) && labels.contains(last), qPrintable(name + labels.join(QLatin1Char(' '))));
    }

    // Navigation at the limits keeps the geometry in place.
    const Case& lowLine = cases.at(2);
    plots.restoreState(plotRows({lowLine.expression}), plotView(1e-100, 1e-96, 1e-100, 1e-96, logLog));
    QTRY_VERIFY2(matches(lowLine), qPrintable(problem));
    const PlotRange atLimit = canvas->view();
    QTest::keyClick(canvas, Qt::Key_Left);
    QTest::keyClick(canvas, Qt::Key_Down);
    QVERIFY(canvas->view() == atLimit);
    const QPointF anchor = plotPixel(canvas, 1e-98, 1e-98);
    QWheelEvent zoomIn(anchor, canvas->mapToGlobal(anchor), {}, {0, 360}, Qt::NoButton, Qt::NoModifier,
                       Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &zoomIn);
    QVERIFY(canvas->view().width() < atLimit.width());
    QVERIFY((plotPixel(canvas, 1e-98, 1e-98) - anchor).manhattanLength() < 1e-6);
    const Case zoomed{lowLine.expression, logLog, canvas->range(), {{1e-98, 1e-98}, {1.3e-98, 1.3e-98}}, {},
                      {{1e-98, 1.5e-98}}};
    QTRY_VERIFY2(matches(zoomed), qPrintable(problem));
    for (int k = 0; k < 10; ++k) {
        QTest::keyClick(canvas, Qt::Key_Left);
        QTest::keyClick(canvas, Qt::Key_Down);
    }
    QCOMPARE(canvas->range().xMin, 1e-100);
    QCOMPARE(canvas->range().yMin, 1e-100);
    QVERIFY(qAbs(canvas->view().width() - atLimit.width() * 0.512) < 1e-12);
    const Case panned{lowLine.expression, logLog, canvas->range(), {{2e-100, 2e-100}}, {}, {}};
    QTRY_VERIFY2(matches(panned), qPrintable(problem));
    QVERIFY(labelsInPlace());
}

void TestPlotsUi::plots_explain_only_values_a_logarithmic_axis_cannot_show()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QString belowZero = QStringLiteral("The logarithmic Y axis shows only values above 0.");
    const PlotScales logY{PlotScale::Linear, PlotScale::Log10};
    const auto show = [&](const QString& expression) {
        plots.restoreState(plotRows({expression}), plotView(-10, 10, 0.01, 100, logY));
    };
    // Values that exist but are never above zero.
    for (const QString& expression : {QStringLiteral("0"), QStringLiteral("-x^2"), QStringLiteral("-sqrt(x)"),
                                      QStringLiteral("-abs(sin(x)) - 1")}) {
        show(expression);
        QTRY_COMPARE(message->text(), belowZero);
    }
    // Other reasons keep their own messages.
    show(QStringLiteral("sqrt(-1 - x^2)"));
    QTRY_COMPARE(message->text(), QStringLiteral("No finite real values in this range."));
    show(QStringLiteral("nosuchfunction(x)"));
    QTRY_VERIFY(!message->text().isEmpty());
    QVERIFY(message->text() != belowZero);
    const QString nameError = message->text();
    show(QStringLiteral("x + nosuchvariable"));
    QTRY_VERIFY(!message->text().isEmpty() && message->text() != nameError);
    QVERIFY(message->text() != belowZero);
    // A slow function that runs out of time says so, also where its values
    // are below zero.
    QString slow = QStringLiteral("-2");
    for (int k = 0; k < 80; ++k)
        slow += QStringLiteral(" - erf(x + %1)").arg(k);
    show(slow);
    QTRY_COMPARE_WITH_TIMEOUT(message->text(), QStringLiteral("This expression takes too long to plot."),
                              samplingWaitMs);
    // A value above zero too small for a double lies below the view, without
    // a message.
    show(QStringLiteral("exp(-1000)"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(message->text().isEmpty());
    QVERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage()));
    // A function with some values above zero shows them.
    show(QStringLiteral("x"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 5, 5), samplingWaitMs);
    QVERIFY(message->text().isEmpty());
    // On a linear Y axis, the same values show.
    plots.restoreState(plotRows({QStringLiteral("-x^2")}), plotView(-10, 10, -10, 10));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 2, -4), samplingWaitMs);
    QVERIFY(message->text().isEmpty());
}

void TestPlotsUi::plots_change_one_axis_scale_at_a_time()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(500, 300);
    QVERIFY(canvas.setAxes({}, {-3.7, 8.1, -0.37, 91.3}));
    // Every change of one scale keeps the other axis exactly as it is.
    const QVector<PlotScales> steps{{PlotScale::Log10, PlotScale::Linear}, {PlotScale::Log10, PlotScale::Log10},
                                    {PlotScale::Linear, PlotScale::Log10}, {PlotScale::Linear, PlotScale::Linear},
                                    {PlotScale::Linear, PlotScale::Log10}, {PlotScale::Log10, PlotScale::Log10},
                                    {PlotScale::Log10, PlotScale::Linear}, {}};
    for (const PlotScales& scales : steps) {
        const PlotScales before = canvas.scales();
        const PlotRange view = canvas.view();
        canvas.setScales(scales);
        QVERIFY(canvas.scales() == scales);
        if (scales.x == before.x)
            QVERIFY(canvas.view().xMin == view.xMin && canvas.view().xMax == view.xMax);
        if (scales.y == before.y)
            QVERIFY(canvas.view().yMin == view.yMin && canvas.view().yMax == view.yMax);
        // The new view suits the scales.
        const PlotRange range = canvas.range();
        QCOMPARE(PlotAxis::checkBounds(scales.x, range.xMin, range.xMax), PlotAxis::BoundsError::None);
        QCOMPARE(PlotAxis::checkBounds(scales.y, range.yMin, range.yMax), PlotAxis::BoundsError::None);
        // Reset View keeps the scales.
        const PlotRange kept = canvas.view();
        canvas.resetView();
        QVERIFY(canvas.scales() == scales);
        QVERIFY(canvas.range() == PlotAxis::defaultRange(scales));
        QVERIFY(canvas.setAxes(scales, PlotAxis::inverse(scales, kept)));
    }
    // From the default view, a logarithmic X axis shows the part above zero.
    canvas.resetView();
    canvas.setScales({PlotScale::Log10, PlotScale::Linear});
    QVERIFY(qAbs(canvas.range().xMin / 0.001 - 1) < 1e-12);
    QCOMPARE(canvas.range().xMax, 10.0);
    QCOMPARE(canvas.range().yMin, -10.0);
    QCOMPARE(canvas.range().yMax, 10.0);
}

void TestPlotsUi::plots_draw_cartesian_grids_on_every_scale()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    // None and Cartesian suit every scale.
    for (const PlotScales& scales : {PlotScales{}, PlotScales{PlotScale::Log10, PlotScale::Linear},
                                     PlotScales{PlotScale::Linear, PlotScale::Log10},
                                     PlotScales{PlotScale::Log10, PlotScale::Log10}}) {
        QJsonObject view = plotView(1, 2, 1, 2, scales);
        view.remove(QStringLiteral("range"));
        view.insert(QStringLiteral("grid"), QStringLiteral("cartesian"));
        plots.restoreState({}, view);
        QVERIFY(canvas->scales() == scales);
        QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridCartesian));
        QCOMPARE(plots.viewState().value(QStringLiteral("grid")).toString(), QStringLiteral("cartesian"));
        const QImage withGrid = canvas->grab().toImage();
        chooseGrid(plots, Settings::PlotsGridNone);
        QVERIFY(canvas->grab().toImage() != withGrid);
    }
    // A saved grid this version does not have shows none, whatever the
    // scales.
    QJsonObject view = plotView(0.01, 100, 0.01, 100, {PlotScale::Log10, PlotScale::Log10});
    view.insert(QStringLiteral("grid"), QStringLiteral("hexagonal"));
    plots.restoreState({}, view);
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
    QVERIFY(!plots.viewState().contains(QStringLiteral("grid")));
}

void TestPlotsUi::plots_label_logarithmic_axes_with_powers_of_ten()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(520, 400);
    const auto labelsOf = [&canvas](Qt::Orientation axis) {
        QStringList texts;
        for (const PlotCanvas::AxisLabel& label : canvas.axisLabels()) {
            if (label.axis == axis)
                texts.append(plainLabel(label.text));
        }
        return texts;
    };
    const auto scriptedOn = [&canvas](Qt::Orientation axis) {
        bool all = true;
        for (const PlotCanvas::AxisLabel& label : canvas.axisLabels()) {
            if (label.axis == axis)
                all = all && label.scripted;
        }
        return all;
    };
    canvas.resetView();
    const QStringList linearX = labelsOf(Qt::Horizontal);
    const QStringList linearY = labelsOf(Qt::Vertical);
    QVERIFY(linearX.contains(QStringLiteral("-10")) && linearY.contains(QStringLiteral("0")));
    QVERIFY(!scriptedOn(Qt::Horizontal) && !scriptedOn(Qt::Vertical));
    const QStringList decades{QStringLiteral("10^-2"), QStringLiteral("10^-1"), QStringLiteral("1"),
                              QStringLiteral("10^1"), QStringLiteral("10^2")};
    // Each logarithmic axis gets powers of ten, and a linear axis keeps its
    // labels as they were.
    canvas.setScales({PlotScale::Log10, PlotScale::Linear});
    canvas.resetView();
    QCOMPARE(labelsOf(Qt::Horizontal), decades);
    QCOMPARE(labelsOf(Qt::Vertical), linearY);
    QVERIFY(scriptedOn(Qt::Horizontal) && !scriptedOn(Qt::Vertical));
    canvas.setScales({PlotScale::Linear, PlotScale::Log10});
    canvas.resetView();
    QCOMPARE(labelsOf(Qt::Horizontal), linearX);
    QVERIFY(!scriptedOn(Qt::Horizontal) && scriptedOn(Qt::Vertical));
    for (const QString& label : labelsOf(Qt::Vertical))
        QVERIFY2(label == QLatin1String("1") || label.contains(QLatin1String("10^")) || label.size() == 1,
                 qPrintable(label));
    canvas.setScales({PlotScale::Log10, PlotScale::Log10});
    canvas.resetView();
    QCOMPARE(labelsOf(Qt::Horizontal), decades);
    QVERIFY(scriptedOn(Qt::Horizontal) && scriptedOn(Qt::Vertical));

    // At the widest view, labels skip decades in the same notation.
    QVERIFY(canvas.setAxes(canvas.scales(), {1e-100, 1e-88, 1e88, 1e100}));
    for (Qt::Orientation axis : {Qt::Horizontal, Qt::Vertical}) {
        const QStringList labels = labelsOf(axis);
        QVERIFY2(labels.size() >= 2, qPrintable(labels.join(QLatin1Char(' '))));
        for (const QString& label : labels)
            QVERIFY2(label.startsWith(QLatin1String("10^")), qPrintable(label));
    }
    // At the narrowest view, coefficients of one power of ten for each axis
    // tell the labels apart.
    QVERIFY(canvas.setAxes(canvas.scales(), {std::pow(10.0, -100), std::pow(10.0, -99.99), std::pow(10.0, 99.99), 1e100}));
    for (Qt::Orientation axis : {Qt::Horizontal, Qt::Vertical}) {
        const QStringList labels = labelsOf(axis);
        QVERIFY2(labels.size() >= 3, qPrintable(labels.join(QLatin1Char(' '))));
        QCOMPARE(QSet<QString>(labels.cbegin(), labels.cend()).size(), labels.size());
        QCOMPARE(labels.count(axis == Qt::Horizontal ? QStringLiteral("×10^-100") : QStringLiteral("×10^100")), 1);
        for (const QString& label : labels) {
            if (!label.startsWith(QString(MathDsl::MulCrossOp))) {
                QVERIFY2(!label.contains(QLatin1String("10^")), qPrintable(label));
                QVERIFY(labelValue(label) > 0);
            }
        }
    }
}

void TestPlotsUi::plots_share_a_power_of_ten_within_a_decade()
{
    PlotCanvas canvas(nullptr);
    canvas.resize(520, 400);
    canvas.setGrid(Settings::PlotsGridCartesian);
    const PlotScales logLog{PlotScale::Log10, PlotScale::Log10};
    canvas.setScales(logLog);
    // The labels of an axis, and its multiplier, with exponents after ^.
    const auto labelsOf = [&canvas](Qt::Orientation axis, QString* multiplier = nullptr) {
        QStringList texts;
        for (const PlotCanvas::AxisLabel& label : canvas.axisLabels()) {
            if (label.axis != axis)
                continue;
            if (label.multiplier && multiplier)
                *multiplier = plainLabel(label.text);
            else if (!label.multiplier)
                texts.append(plainLabel(label.text));
        }
        return texts;
    };
    // Each coefficient times the multiplier lies where its label is.
    const auto labelsInPlace = [&canvas]() {
        const PlotRange view = canvas.view();
        for (const PlotCanvas::AxisLabel& label : canvas.axisLabels()) {
            if (label.multiplier)
                continue;
            const bool x = label.axis == Qt::Horizontal;
            const double coefficient = labelValue(label.text);
            const PlotScale scale = x ? canvas.scales().x : canvas.scales().y;
            const int shared = scale == PlotScale::Linear ? 0
                : x ? PlotTicks::sharedExponent(view.xMin, view.xMax)
                    : PlotTicks::sharedExponent(view.yMin, view.yMax);
            const double value = coefficient * std::pow(10.0, shared);
            const QPointF pixel = x ? plotPixel(&canvas, value, canvas.range().yMin)
                                    : plotPixel(&canvas, canvas.range().xMin, value);
            const bool clamped = label.rect.left() <= 0 || label.rect.right() >= canvas.width() - 1.5;
            if (x && !clamped && qAbs(label.rect.center().x() - pixel.x()) > 1)
                return false;
            if (!x && qAbs(label.rect.center().y() - pixel.y()) > 2)
                return false;
        }
        return true;
    };
    // Near both coordinate limits, four tenths of a decade.
    QVERIFY(canvas.setAxes(logLog, {std::pow(10.0, 99.6), 1e100, 1e-100, std::pow(10.0, -99.6)}));
    QString xMultiplier;
    QString yMultiplier;
    QStringList xLabels = labelsOf(Qt::Horizontal, &xMultiplier);
    const QStringList yLabels = labelsOf(Qt::Vertical, &yMultiplier);
    QCOMPARE(xMultiplier, QStringLiteral("×10^100"));
    QCOMPARE(yMultiplier, QStringLiteral("×10^-100"));
    QVERIFY2(xLabels.size() >= 3 && yLabels.size() >= 3, qPrintable(xLabels.join(QLatin1Char(' '))));
    for (const QString& label : xLabels + yLabels)
        QVERIFY2(!label.contains(QLatin1Char('^')) && labelValue(label) > 0, qPrintable(label));
    QVERIFY(labelsInPlace());

    // Zooming out to a decade brings back powers of ten, and zooming in
    // again the multiplier.
    QVERIFY(canvas.setAxes(logLog, {std::pow(10.0, 0.15), std::pow(10.0, 0.95), std::pow(10.0, 0.15),
                                    std::pow(10.0, 0.95)}));
    xMultiplier.clear();
    labelsOf(Qt::Horizontal, &xMultiplier);
    QCOMPARE(xMultiplier, QStringLiteral("×10^1"));
    const auto scroll = [&canvas](int amount) {
        const QPointF position = canvas.graphRect().center();
        QWheelEvent event(position, canvas.mapToGlobal(position), {}, {0, amount}, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(&canvas, &event);
    };
    scroll(-120);
    QVERIFY(qAbs(canvas.view().width() - 1) < 1e-12);
    xMultiplier.clear();
    xLabels = labelsOf(Qt::Horizontal, &xMultiplier);
    QVERIFY(xMultiplier.isEmpty());
    QVERIFY2(xLabels.contains(QStringLiteral("10^1")) || xLabels.contains(QStringLiteral("1")),
             qPrintable(xLabels.join(QLatin1Char(' '))));
    scroll(120);
    labelsOf(Qt::Horizontal, &xMultiplier);
    QCOMPARE(xMultiplier, QStringLiteral("×10^1"));
    QVERIFY(labelsInPlace());

    // Panning changes the multiplier only where the middle of the view
    // passes half a decade, and the same view always shows the same labels.
    QVERIFY(canvas.setAxes(logLog, {std::pow(10.0, 0.05), std::pow(10.0, 0.45), 0.5, 2}));
    xMultiplier.clear();
    labelsOf(Qt::Horizontal, &xMultiplier);
    QVERIFY(xMultiplier.isEmpty());
    int switches = 0;
    QString last = xMultiplier;
    // Each step moves the view by a tenth of its 0.4 decades, so the middle
    // goes from 0.25 to 0.57 decades.
    for (int k = 0; k < 8; ++k) {
        QTest::keyClick(&canvas, Qt::Key_Right);
        QString now;
        labelsOf(Qt::Horizontal, &now);
        switches += now != last;
        last = now;
        QVERIFY(labelsInPlace());
    }
    QCOMPARE(switches, 1);
    QCOMPARE(last, QStringLiteral("×10^1"));
    const PlotRange reached = canvas.view();
    const QList<PlotCanvas::AxisLabel> labels = canvas.axisLabels();
    PlotCanvas other(nullptr);
    other.resize(canvas.size());
    // The exact view, without the rounding of original coordinates.
    other.applyView(logLog, reached);
    QVERIFY(other.view() == reached);
    const QList<PlotCanvas::AxisLabel> fresh = other.axisLabels();
    QCOMPARE(fresh.size(), labels.size());
    for (qsizetype k = 0; k < labels.size(); ++k) {
        QCOMPARE(fresh.at(k).text, labels.at(k).text);
        QCOMPARE(fresh.at(k).rect, labels.at(k).rect);
    }

    // Resizing keeps the multipliers beside the graph.
    QVERIFY(canvas.setAxes(logLog, {std::pow(10.0, 99.6), 1e100, 1e-100, std::pow(10.0, -99.6)}));
    for (const QSize& size : {QSize(230, 640), QSize(900, 180), QSize(160, 140)}) {
        canvas.resize(size);
        xMultiplier.clear();
        yMultiplier.clear();
        labelsOf(Qt::Horizontal, &xMultiplier);
        labelsOf(Qt::Vertical, &yMultiplier);
        QCOMPARE(xMultiplier, QStringLiteral("×10^100"));
        QCOMPARE(yMultiplier, QStringLiteral("×10^-100"));
        QVERIFY(labelsInPlace());
    }

    // A linear axis keeps its labels, beside a logarithmic one.
    canvas.resize(520, 400);
    canvas.setScales({PlotScale::Linear, PlotScale::Log10});
    canvas.resetView();
    const QStringList linear = labelsOf(Qt::Horizontal);
    QVERIFY(canvas.setAxes({PlotScale::Linear, PlotScale::Log10}, {-10, 10, 1e98, std::pow(10.0, 98.3)}));
    xMultiplier.clear();
    yMultiplier.clear();
    QCOMPARE(labelsOf(Qt::Horizontal, &xMultiplier), linear);
    labelsOf(Qt::Vertical, &yMultiplier);
    QVERIFY(xMultiplier.isEmpty());
    QCOMPARE(yMultiplier, QStringLiteral("×10^98"));
    QVERIFY(labelsInPlace());
}

void TestPlotsUi::plots_draw_parametric_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(cos(t); sin(t))"), QStringLiteral("(3*cos(t); 2*sin(t))"),
                                 QStringLiteral("(t; t^2); -5 <= t <= 5"), QStringLiteral("(2; t); -5 <= t <= 5"),
                                 QStringLiteral("(t; 3); -5 <= t <= 5"), QStringLiteral("(2*t; 3*t); 0 <= t <= 1")}),
                       independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    const QList<std::pair<int, std::function<QPointF(double)>>> paths{
        {0, [&](double s) { return QPointF(std::cos(2 * pi * s), std::sin(2 * pi * s)); }},
        {1, [&](double s) { return QPointF(3 * std::cos(2 * pi * s), 2 * std::sin(2 * pi * s)); }},
        {2, [](double s) { return QPointF(4 * s - 2, (4 * s - 2) * (4 * s - 2)); }},
        {3, [](double s) { return QPointF(2, 8 * s - 4); }},
        {4, [](double s) { return QPointF(8 * s - 4, 3); }},
        {5, [](double s) { return QPointF(2 * s, 3 * s); }},
    };
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        return std::all_of(paths.cbegin(), paths.cend(), [&](const auto& path) {
            return plotImageCurveShare(canvas, image, path.second, path.first) > 0.85;
        });
    };
    QTRY_VERIFY_WITH_TIMEOUT(drawn(), samplingWaitMs);
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
    const QImage image = canvas->grab().toImage();
    // Each curve covers only its interval of t: the segment stops at (2, 3)
    // and the circle has no line to its starting point.
    QVERIFY(!plotImageHasCurveNear(canvas, image, 2.6, 3.9, 5));
    QVERIFY(!plotImageHasCurveNear(canvas, image, 0.5, 0, 0));

    // A constant pair is a single point.
    plots.restoreState(plotRows({QStringLiteral("(2; 3)")}), independentPlotView(-4, 4, -4, 4));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasDotNear(canvas, 2, 3), samplingWaitMs);
    QVERIFY(!plotHasCurveNear(canvas, 2.4, 3));
    QVERIFY(!plotHasCurveNear(canvas, 2, 2.6));
    QVERIFY(plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->accessibleDescription().isEmpty());
}

void TestPlotsUi::plots_draw_parametric_curves_without_false_lines()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(t; 1/t); -1 <= t <= 1")}), independentPlotView(-2, 2, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const auto hasCurveNear = [canvas](double x, double y) { return plotHasCurveNear(canvas, x, y); };
    const auto shareAlong = [&](const QPointF& from, const QPointF& to) {
        return plotImageShareAlong(canvas, canvas->grab().toImage(), plotLine(canvas, from, to), pen);
    };

    // A pole: both branches run to the edge, and no line joins them.
    const auto branches = [&]() {
        return hasCurveNear(0.5, 2) && hasCurveNear(-0.5, -2) && hasCurveNear(0.125, 8) && hasCurveNear(-0.125, -8);
    };
    QTRY_VERIFY(branches());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(branches());
    QVERIFY(shareAlong({0, -6}, {0, 6}) < 0.05);

    const QList<std::pair<QString, PlotRange>> cases{
        {QStringLiteral("(1/t; t); -1 <= t <= 1"), {-10, 10, -2, 2}},
        {QStringLiteral("(tan(t); t); -pi <= t <= pi"), {-10, 10, -4, 4}},
        {QStringLiteral("(floor(t); t); -3 <= t <= 3"), {-4, 4, -4, 4}},
    };
    for (const auto& [text, range] : cases) {
        canvas->setRange(range);
        input->setText(text);
        QTRY_VERIFY2(input->accessibleDescription().isEmpty() && plotImageHasPenColor(canvas, canvas->grab().toImage()),
                     qPrintable(text + QStringLiteral(" → ") + input->accessibleDescription()));
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    }
    // The last case: steps without lines across the jumps.
    QTRY_VERIFY(hasCurveNear(-2, -1.5) && hasCurveNear(0, 0.5) && hasCurveNear(2, 2.5));
    for (int k = -2; k <= 2; ++k)
        QVERIFY2(shareAlong({k - 0.8, double(k)}, {k - 0.2, double(k)}) < 0.05, qPrintable(QString::number(k)));

    // Tangent: no lines along the asymptotes at ±π/2.
    canvas->setRange({-10, 10, -4, 4});
    input->setText(QStringLiteral("(tan(t); t); -pi <= t <= pi"));
    const double pi = std::acos(-1.0);
    QTRY_VERIFY(hasCurveNear(5, std::atan(5.0)) && hasCurveNear(-5, -std::atan(5.0)));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(shareAlong({-8, pi / 2}, {8, pi / 2}) < 0.2);
    QVERIFY(shareAlong({-8, -pi / 2}, {8, -pi / 2}) < 0.2);

    // Domain edges: the curve stops where its points end.
    canvas->setRange({-3, 3, -2, 3});
    input->setText(QStringLiteral("(sqrt(t); t); -1 <= t <= 1"));
    QTRY_VERIFY(hasCurveNear(std::sqrt(0.5), 0.5) && hasCurveNear(0.1, 0.01));
    QVERIFY(!hasCurveNear(0, -0.5));
    input->setText(QStringLiteral("(ln(t); t); -1 <= t <= 2"));
    QTRY_VERIFY(hasCurveNear(0, 1) && hasCurveNear(std::log(2.0), 2) && hasCurveNear(-2, std::exp(-2.0)));
    QVERIFY(!hasCurveNear(1, -0.5));
    QVERIFY(input->accessibleDescription().isEmpty());
}

void TestPlotsUi::plots_mix_parametric_curves_with_other_expressions()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 700);
    plots.restoreState(plotRows({QStringLiteral("y = x"), QStringLiteral("x^2 + y^2 = 1"),
                                 QStringLiteral("x^2 + y^2 <= 4"), QStringLiteral("(cos(t); sin(t))"),
                                 QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi")}),
                       independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    // The list has no title, but it keeps its name for screen readers.
    QCOMPARE(plots.findChild<QGroupBox*>()->accessibleName(), QStringLiteral("Expressions"));
    const double pi = std::acos(-1.0);
    const auto circle = [&](double radius) {
        return [radius, pi](double s) { return QPointF(radius * std::cos(2 * pi * s), radius * std::sin(2 * pi * s)); };
    };
    const auto drawn = [&](int circleStyle) {
        const QImage image = canvas->grab().toImage();
        return plotImageHasCurveNear(canvas, image, 3, 3, 0) && plotImageHasCurveNear(canvas, image, 0, -2, 2)
            && plotImageHasCurveNear(canvas, image, -pi, 0, 4)
            && plotImageHasCurveNear(canvas, image, 2.5 * std::cos(2.5), 2.5 * std::sin(2.5), 4)
            && plotImageCurveShare(canvas, image, circle(1), circleStyle) > 0.85;
    };
    // The parametric circle comes after the equation, so it shows on top.
    QTRY_VERIFY_WITH_TIMEOUT(drawn(3), samplingWaitMs);
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));

    // Hiding the curve shows the equation below it.
    const auto visible = plots.findChildren<QCheckBox*>(QStringLiteral("plotCurveVisible"));
    QCOMPARE(visible.size(), 5);
    visible.at(3)->setChecked(false);
    QTRY_VERIFY(drawn(1));
    visible.at(3)->setChecked(true);
    QTRY_VERIFY(drawn(3));

    // Moving the curve above the equation puts the equation on top, and the
    // curve keeps its color.
    const auto handles = plots.findChildren<QToolButton*>(QStringLiteral("plotMoveExpression"));
    QToolButton* handle = handles.at(3);
    handle->setFocus();
    QTest::keyClick(handle, Qt::Key_Up, Qt::AltModifier);
    QTest::keyClick(handle, Qt::Key_Up, Qt::AltModifier);
    QTRY_VERIFY(drawn(1));
    QCOMPARE(plots.expressions().at(1).toObject().value(QStringLiteral("expression")).toString(),
             QStringLiteral("(cos(t); sin(t))"));

    // Fit Curves takes in the spiral, which reaches farthest.
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(fit);
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted = canvas->view();
    const QByteArray bounds = QStringLiteral("Bounds [%1, %2] x [%3, %4]")
        .arg(fitted.xMin).arg(fitted.xMax).arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    QVERIFY2(fitted.xMin < -15.7 && fitted.xMax > 18.8 && fitted.yMin < -17.2 && fitted.yMax > 14.1, bounds.constData());
    QVERIFY2(fitted.width() < 1.25 * 34.6 && fitted.height() < 1.25 * 31.4, bounds.constData());
}

void TestPlotsUi::plots_explain_wrong_parametric_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    QVERIFY(input->placeholderText().contains(QStringLiteral("(cos(t); sin(t))")));
    const QImage empty = canvas->grab().toImage();
    const QList<std::pair<QString, QString>> cases{
        {QStringLiteral("(t)"), QStringLiteral("Use t only in a curve")},
        {QStringLiteral("(t; t; t)"), QStringLiteral("exactly two coordinates")},
        {QStringLiteral("(t;)"), QStringLiteral("for each coordinate")},
        {QStringLiteral("(;t)"), QStringLiteral("for each coordinate")},
        {QStringLiteral("(cos(t); sin(t)"), QStringLiteral("Close the pair")},
        {QStringLiteral("(t; t < 1)"), QStringLiteral("condition for t after the pair")},
        {QStringLiteral("(t; t) + 1"), QStringLiteral("use ; before an interval or a condition")},
        {QStringLiteral("(t; t);"), QStringLiteral("Enter an interval or a condition for t")},
        {QStringLiteral("(t; t); t >"), QStringLiteral("complete condition")},
        {QStringLiteral("(t; t); t > 1 and"), QStringLiteral("complete condition")},
        {QStringLiteral("(t; t); 5 <= t <= 0"), QStringLiteral("lower bound")},
        {QStringLiteral("(t; t); 0 < t < 0"), QStringLiteral("empty")},
        {QStringLiteral("(t; t); 0 <= t <= inf"), QStringLiteral("has no value")},
        {QStringLiteral("(t; t); 0 <= t <= 1e400"), QStringLiteral("finite real numbers")},
        {QStringLiteral("(x; t)"), QStringLiteral("not x or y")},
        {QStringLiteral("(nothere(t); t)"), QStringLiteral("nothere")},
        {QStringLiteral("(t [meter]; t)"), QStringLiteral("without units")},
        {QStringLiteral("(sqrt(t - 9); t); 0 <= t <= 1"), QStringLiteral("no finite real points")},
    };
    for (const auto& [text, expected] : cases) {
        input->setText(text);
        QTRY_VERIFY2(input->accessibleDescription().contains(expected),
                     qPrintable(text + QStringLiteral(" → ") + input->accessibleDescription()));
        QCOMPARE(message->text(), input->accessibleDescription());
        QCOMPARE(canvas->grab().toImage(), empty);
    }
    // Valid expressions that look like a pair keep working.
    canvas->setRange({-4, 4, -4, 4});
    for (const QString& text : {QStringLiteral("(x + 1)*(x - 1)"), QStringLiteral("max(x; 0)"),
                                QStringLiteral("(x - 1)^2 + y^2 = 1")}) {
        input->setText(text);
        QTRY_VERIFY2(plotImageHasPenColor(canvas, canvas->grab().toImage()), qPrintable(text));
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
    }
}

void TestPlotsUi::plots_complete_the_curve_parameter()
{
    MainWindowStateGuard guard;
    guard.settings->autoCompletion = true;
    guard.settings->autoCompletionBuiltInFunctions = true;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    auto* completion = input->findChild<QCompleter*>();
    QVERIFY(completion);
    input->setFocus();
    const auto choices = [&]() {
        QStringList names;
        const auto* model = completion->completionModel();
        for (int row = 0; row < model->rowCount(); ++row)
            names.append(model->index(row, completion->completionColumn()).data().toString());
        return names;
    };

    // In a curve, t comes first, marked as a variable, and takes no
    // parentheses.
    QTest::keyClicks(input, QStringLiteral("(t"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QCOMPARE(choices().value(0), QStringLiteral("t"));
    QVERIFY(choices().contains(QStringLiteral("tan")));
    const auto* model = completion->completionModel();
    QCOMPARE(model->index(0, 0).data().toString(), QStringLiteral("x"));
    QCOMPARE(model->index(0, 2).data().toString(), QStringLiteral("Parameter of the curve"));
    QTest::keyClick(completion->popup(), Qt::Key_Tab);
    QCOMPARE(input->text(), QStringLiteral("(t"));
    QTest::keyClicks(input, QStringLiteral("; s"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QTest::keyClick(completion->popup(), Qt::Key_Escape);
    QTest::keyClicks(input, QStringLiteral("in(t"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QCOMPARE(choices().value(0), QStringLiteral("t"));
    QTest::keyClick(completion->popup(), Qt::Key_Escape);

    // Outside a curve, t is no name to complete.
    input->clear();
    QTest::keyClicks(input, QStringLiteral("x+t"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QVERIFY(!choices().contains(QStringLiteral("t")));
    QVERIFY(choices().contains(QStringLiteral("tan")));
    QTest::keyClick(completion->popup(), Qt::Key_Escape);
}

void TestPlotsUi::plots_show_parametric_endpoints_and_arrows()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(t; t^2/4); -2 <= t < 2"), QStringLiteral("y < x - 3")}),
                       independentPlotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto swatches = plots.findChildren<QToolButton*>(QStringLiteral("plotCurveColor"));
    QCOMPARE(swatches.size(), 2);
    QMenu* menu = swatches.at(0)->menu();
    auto* arrows = menu->findChild<QAction*>(QStringLiteral("plotDirectionArrows"));
    auto* start = menu->findChild<QAction*>(QStringLiteral("plotStartPoint"));
    auto* end = menu->findChild<QAction*>(QStringLiteral("plotEndPoint"));
    auto* opacity = menu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"));
    auto* reset = menu->findChild<QAction*>(QStringLiteral("plotResetAppearance"));
    QVERIFY(arrows && start && end && opacity && reset);
    QCOMPARE(arrows->text(), QStringLiteral("Show Direction Arrows"));
    QCOMPARE(start->text(), QStringLiteral("Show Start Point"));
    QCOMPARE(end->text(), QStringLiteral("Show End Point"));

    // A curve fills no region and has a direction and ends; an inequality
    // has a fill and neither.
    emit menu->aboutToShow();
    QVERIFY(!opacity->menuAction()->isVisible());
    QVERIFY(arrows->isVisible() && start->isVisible() && end->isVisible());
    QVERIFY(!arrows->isChecked() && !start->isChecked() && !end->isChecked());
    QMenu* otherMenu = swatches.at(1)->menu();
    emit otherMenu->aboutToShow();
    QVERIFY(otherMenu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"))->menuAction()->isVisible());
    QVERIFY(!otherMenu->findChild<QAction*>(QStringLiteral("plotDirectionArrows"))->isVisible());

    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor base = canvas->palette().color(QPalette::Base);
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 0, 0), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage plain = canvas->grab().toImage();
    QVERIFY(!plots.expressions().at(0).toObject().contains(QStringLiteral("startPoint")));

    // Markers: filled where the interval includes the end, open where not.
    QSignalSpy changed(&plots, &PlotsWidget::expressionsChanged);
    start->trigger();
    end->trigger();
    QCOMPARE(changed.count(), 2);
    const QJsonObject saved = plots.expressions().at(0).toObject();
    QCOMPARE(saved.value(QStringLiteral("startPoint")), QJsonValue(true));
    QCOMPARE(saved.value(QStringLiteral("endPoint")), QJsonValue(true));
    QVERIFY(!saved.contains(QStringLiteral("directionArrows")));
    const auto markers = [&](const QImage& image) {
        return colorsMatch(plotImageColorAt(canvas, image, -2, 1), pen)
            && colorsMatch(plotImageColorAt(canvas, image, 2, 1), base);
    };
    QTRY_VERIFY(markers(canvas->grab().toImage()));
    // The same markers at twice the pixel density.
    QImage dense(canvas->size() * 2, QImage::Format_ARGB32_Premultiplied);
    dense.setDevicePixelRatio(2);
    dense.fill(Qt::transparent);
    canvas->render(&dense);
    QVERIFY(markers(dense));

    // Arrows point along the curve, at the same size on screen.
    const int before = plotImagePenPixels(canvas, canvas->grab().toImage());
    arrows->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(plotImagePenPixels(canvas, canvas->grab().toImage()) > before + 40, samplingWaitMs);
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("directionArrows")), QJsonValue(true));
    const int arrowPixels = plotImagePenPixels(canvas, canvas->grab().toImage()) - plotImagePenPixels(canvas, plain);
    canvas->setRange({-30, 30, -30, 30});
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2, 1), pen));
    canvas->setRange({-3, 3, -3, 3});
    QTRY_COMPARE(plotImagePenPixels(canvas, canvas->grab().toImage()) - plotImagePenPixels(canvas, plain), arrowPixels);

    // An open end where the curve passes again at another t keeps that
    // point of the curve.
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))
        ->setText(QStringLiteral("(sin(t); 0.5*sin(2*t)); 0 < t < 2*pi"));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 1, 0) && plotHasCurveNear(canvas, -1, 0), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), 0, 0), pen));

    // Reset to Defaults turns all of them off.
    emit menu->aboutToShow();
    QVERIFY(reset->isEnabled());
    reset->trigger();
    const QJsonObject cleared = plots.expressions().at(0).toObject();
    for (const char* key : {"directionArrows", "startPoint", "endPoint"})
        QVERIFY(!cleared.contains(QLatin1String(key)));
    emit menu->aboutToShow();
    QVERIFY(!arrows->isChecked() && !start->isChecked() && !end->isChecked());
}

void TestPlotsUi::plots_keep_parametric_curves_after_relaunch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    QJsonArray rows = plotRows({QStringLiteral("y = x"), QStringLiteral("x^2 + y^2 <= 4"),
                                QStringLiteral("(cos(t); sin(t))"),
                                QStringLiteral("(t*cos(t); t*sin(t)); 0 <= t <= 6*pi")});
    QJsonObject curve = rows.at(3).toObject();
    curve.insert(QStringLiteral("color"), QStringLiteral("#2080c0"));
    curve.insert(QStringLiteral("startPoint"), true);
    curve.insert(QStringLiteral("visible"), false);
    rows.replace(3, curve);
    QJsonArray saved;
    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* plots = window.findChild<PlotsWidget*>();
        QVERIFY(plots);
        plots->restoreState(rows, independentPlotView(-4, 4, -4, 4));
        emit plots->viewChanged();
        // A change of the options saves the rows from the plots.
        QMenu* menu = plots->findChildren<QToolButton*>(QStringLiteral("plotCurveColor")).at(2)->menu();
        emit menu->aboutToShow();
        menu->findChild<QAction*>(QStringLiteral("plotDirectionArrows"))->trigger();
        saved = window.findChild<ResultDisplay*>()->session()->plot().expressions;
        QCOMPARE(saved.size(), 4);
        window.persistSessionAndSettingsForShutdown();
    }
    // The text keeps whether the interval is the default one or its own.
    QCOMPARE(saved.at(2).toObject().value(QStringLiteral("expression")).toString(), QStringLiteral("(cos(t); sin(t))"));
    QCOMPARE(saved.at(2).toObject().value(QStringLiteral("directionArrows")), QJsonValue(true));
    QCOMPARE(saved.at(3).toObject(), curve);

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* plots = restored.findChild<PlotsWidget*>();
    auto* canvas = restored.findChild<PlotCanvas*>();
    QVERIFY(plots && canvas);
    QTRY_COMPARE(plots->expressions(), saved);
    const double pi = std::acos(-1.0);
    QTRY_VERIFY_WITH_TIMEOUT(plotImageCurveShare(canvas, canvas->grab().toImage(), [pi](double s) {
        return QPointF(std::cos(2 * pi * s), std::sin(2 * pi * s));
    }, 2) > 0.85, 15000);
    QVERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage(), 3));
}

void TestPlotsUi::plots_follow_the_angle_unit_for_parametric_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(cos(t); sin(t))"), QStringLiteral("(2*cos(t); 2*sin(t)); 0 <= t <= 90")}),
                       independentPlotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    const auto inputs = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && inputs.size() == 2);
    const double pi = std::acos(-1.0);
    const auto fullCircle = [&]() {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [pi](double s) {
            return QPointF(std::cos(2 * pi * s), std::sin(2 * pi * s));
        }) > 0.9;
    };
    const auto arcShare = [&](double from, double to) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [&](double s) {
            const double angle = from + (to - from) * s;
            return QPointF(2 * std::cos(angle), 2 * std::sin(angle));
        }, 1);
    };
    const QList<std::pair<char, QString>> units{{'r', QStringLiteral("0 ≤ t ≤ 2π")}, {'d', QStringLiteral("0 ≤ t ≤ 360")},
                                                {'g', QStringLiteral("0 ≤ t ≤ 400")}, {'t', QStringLiteral("0 ≤ t ≤ 1")}};
    for (const auto& [angle, domain] : units) {
        plots.setEvaluator(&evaluator, angle);
        // The default interval is one full turn of each unit.
        QTRY_VERIFY2(fullCircle() && inputs.at(0)->toolTip().contains(domain), qPrintable(QString(QChar(angle))));
        QVERIFY(inputs.at(0)->accessibleDescription().isEmpty());
        QVERIFY(!inputs.at(1)->toolTip().contains(QStringLiteral("full turn")));
        if (angle == 'd') {
            // Its own interval of 90 is a quarter turn in degrees.
            QTRY_VERIFY(arcShare(0.1, pi / 2 - 0.1) > 0.9);
            QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
            QVERIFY(arcShare(pi / 2 + 0.2, 2 * pi - 0.2) < 0.1);
        } else if (angle == 'r') {
            // The same 90 is about 14 turns in radians, never converted.
            QTRY_VERIFY(arcShare(0, 2 * pi) > 0.9);
        }
    }
}

void TestPlotsUi::plots_keep_the_curve_parameter_local()
{
    MainWindowStateGuard guard;
    const auto restoreDefinitions = qScopeGuard([]() { GlobalSymbols::instance().clearUserDefinitionRegistry(); });
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.registerGlobalUserVariable(QStringLiteral("t"));
    evaluator.registerGlobalUserVariable(QStringLiteral("radius"));
    evaluator.setVariable(QStringLiteral("t"), Quantity(3));
    evaluator.setVariable(QStringLiteral("radius"), Quantity(1));
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(radius*cos(t); radius*sin(t))"), QStringLiteral("x + t")}),
                       independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    const auto circle = [&](double radius) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [&](double s) {
            return QPointF(radius * std::cos(2 * pi * s), radius * std::sin(2 * pi * s));
        }) > 0.85;
    };
    // The curve has its own t, and a function of x uses the global one.
    QTRY_VERIFY(circle(1) && plotImageHasCurveNear(canvas, canvas->grab().toImage(), -2, 1, 1));
    QCOMPARE(evaluator.getVariable(QStringLiteral("t")).value(), Quantity(3));

    // A new value of a variable the curve uses draws it again.
    evaluator.setVariable(QStringLiteral("radius"), Quantity(2));
    plots.setEvaluator(&evaluator, 'r');
    QTRY_VERIFY(circle(2));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(!circle(1));
    QCOMPARE(evaluator.getVariable(QStringLiteral("t")).value(), Quantity(3));
}

void TestPlotsUi::plots_navigate_parametric_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(cos(t); sin(t))")}), plotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && input);
    const QJsonArray expressions = plots.expressions();
    const double pi = std::acos(-1.0);
    const auto arc = [&](double from, double to) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [&](double s) {
            const double angle = from + (to - from) * s;
            return QPointF(std::cos(angle), std::sin(angle));
        }) > 0.85;
    };
    const auto circle = [&]() { return arc(0, 2 * pi); };
    QTRY_VERIFY(circle());
    QVERIFY(hasEqualAxes(*canvas));

    // Zoom in around a point of the curve, which stays under the pointer.
    const QPointF anchor = plotPixel(canvas, 1, 0);
    scrollPlot(canvas, anchor, 480);
    QVERIFY(std::hypot(plotPixel(canvas, 1, 0).x() - anchor.x(), plotPixel(canvas, 1, 0).y() - anchor.y()) < 1);
    QTRY_VERIFY(arc(-0.3, 0.3));

    // Extreme views: a line through (1, 0), and a circle of a few pixels.
    canvas->setRange({0.99, 1.01, -0.01, 0.01});
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 1, 0) && plotHasCurveNear(canvas, 1, 0.006), samplingWaitMs);
    canvas->setRange({-100, 100, -100, 100});
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 1, 0) && plotHasCurveNear(canvas, -1, 0), samplingWaitMs);

    // Pan by dragging.
    canvas->setRange({-3, 3, -3, 3});
    QTRY_VERIFY(circle());
    const QPointF from = canvas->graphRect().center();
    QTest::mousePress(canvas, Qt::LeftButton, {}, from.toPoint());
    QTest::mouseMove(canvas, (from + QPointF(80, -40)).toPoint());
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, (from + QPointF(80, -40)).toPoint());
    QTRY_VERIFY(circle());

    // Portrait and landscape.
    for (const QSize& size : {QSize(360, 760), QSize(980, 420), QSize(690, 640)}) {
        plots.resize(size);
        QTRY_VERIFY2(circle(), qPrintable(QStringLiteral("%1x%2").arg(size.width()).arg(size.height())));
    }

    // Reset View, 1:1 and the grid change neither the curve nor its text.
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(reset && equal);
    reset->click();
    QTRY_VERIFY(circle());
    equal->setChecked(false);
    canvas->setRange({-2, 2, -5, 5});
    QTRY_VERIFY(circle());
    equal->setChecked(true);
    QVERIFY(hasEqualAxes(*canvas));
    QTRY_VERIFY(circle());
    chooseGrid(plots, Settings::PlotsGridCartesian);
    QTRY_VERIFY(circle());
    QCOMPARE(plots.expressions(), expressions);

    // Logarithmic axes show only the quarter with both coordinates above 0,
    // without lines to the other quarters.
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {0.01, 10, 0.01, 10}));
    QTRY_VERIFY(arc(0.2, pi / 2 - 0.2));
    QVERIFY(input->accessibleDescription().isEmpty());
    QVERIFY(canvas->setAxes({PlotScale::Linear, PlotScale::Log10}, {-3, 3, 0.01, 10}));
    QTRY_VERIFY(arc(0.1, pi - 0.1));
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Linear}, {0.01, 10, -3, 3}));
    QTRY_VERIFY(arc(-pi / 2 + 0.1, pi / 2 - 0.1));
    // A curve without points above 0 explains why it shows nothing.
    input->setText(QStringLiteral("(-1 - cos(t); sin(t))"));
    QTRY_VERIFY(input->accessibleDescription().contains(QStringLiteral("logarithmic X axis")));
}

void TestPlotsUi::plots_draw_endless_turns_without_false_lines()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // Each point lies on the unit circle, which the curve goes around
    // without end as t gets to 0. Where it could not follow the turns, the
    // plot showed a ring and lines across the circle in some views.
    plots.restoreState(plotRows({QStringLiteral("(sin(1/t); cos(1/t)); 0 < t <= 1")}), plotView(-10, 10, -10, 10));
    // The event loop keeps running while the curve samples.
    QElapsedTimer clock;
    qint64 last = 0;
    qint64 longest = 0;
    QTimer ticker;
    ticker.setInterval(5);
    QObject::connect(&ticker, &QTimer::timeout, &plots, [&]() {
        const qint64 now = clock.elapsed();
        longest = qMax(longest, now - last);
        last = now;
    });
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    QVERIFY(hasEqualAxes(*canvas));
    const QString note = QStringLiteral("Sampling limit reached. Some curve details may be missing.");
    clock.start();
    ticker.start();
    QTRY_COMPARE_WITH_TIMEOUT(message->text(), note, samplingWaitMs);
    ticker.stop();
    QVERIFY2(longest < 500, qPrintable(QStringLiteral("%1 ms without events").arg(longest)));

    // No pixel of the curve lies off the circle, at any time: no ring and no
    // line across it, also while a new view samples. And in the end, the
    // circle shows all around, as far as the view shows it.
    const double pi = std::acos(-1.0);
    const auto offCircle = [&](const QImage& image) -> QString {
        const QPen pen = PlotCanvas::curvePen(0, canvas->palette());
        const QRectF graph = canvas->graphRect().adjusted(2, 2, -2, -2);
        const double scale = image.devicePixelRatio();
        const QPointF center = plotPixel(canvas, 0, 0);
        const double radius = plotPixel(canvas, 1, 0).x() - center.x();
        const double allowed = pen.widthF() / 2 + 1.5;
        for (int y = qCeil(graph.top() * scale); y < qFloor(graph.bottom() * scale); ++y) {
            for (int x = qCeil(graph.left() * scale); x < qFloor(graph.right() * scale); ++x) {
                if (!colorsMatch(image.pixelColor(x, y), pen.color(), 60))
                    continue;
                const QPointF pixel((x + 0.5) / scale, (y + 0.5) / scale);
                const double off = std::abs(QLineF(center, pixel).length() - radius);
                if (off > allowed)
                    return QStringLiteral("a pixel of the curve lies %1 px off the circle").arg(off);
            }
        }
        return {};
    };
    const auto around = [&](const QImage& image) {
        return plotImageCurveShare(canvas, image, [pi](double s) {
            return QPointF(std::cos(2 * pi * s), std::sin(2 * pi * s));
        }, 0, 720);
    };
    const auto check = [&]() -> QString {
        QElapsedTimer waited;
        waited.start();
        for (;;) {
            const QImage image = canvas->grab().toImage();
            const QString problem = offCircle(image);
            if (!problem.isEmpty())
                return problem;
            const double shown = around(image);
            if (shown >= 0.95 && message->text() == note)
                return {};
            if (waited.elapsed() > 20000)
                return QStringLiteral("the circle shows only %1 of the way around").arg(shown);
            QTest::qWait(50);
        }
    };
    QString problem = check();
    QVERIFY2(problem.isEmpty(), qPrintable(problem));

    // The views around the one reported, closer and farther, by small steps
    // and large ones, a view that cuts the circle, and one so close that the
    // circle is a line.
    const QList<PlotRange> views{{-9.5, 9.5, -9.5, 9.5}, {-9, 9, -9, 9}, {-10.5, 10.5, -10.5, 10.5},
                                 {-12, 12, -12, 12}, {-3, 3, -3, 3}, {0.4, 1.4, -0.5, 0.5},
                                 {0.99, 1.01, -0.01, 0.01}, {-10, 10, -10, 10}};
    for (const PlotRange& range : views) {
        QVERIFY(canvas->setAxes({}, range));
        problem = check();
        QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("%1 to %2: ").arg(range.xMin).arg(range.xMax) + problem));
    }
    // After the last pass, too.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage final = canvas->grab().toImage();
    QVERIFY2(offCircle(final).isEmpty(), qPrintable(offCircle(final)));
    QVERIFY(around(final) >= 0.95);
    QCOMPARE(message->text(), note);
}

void TestPlotsUi::fit_curves_with_parametric_curves_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QList<double>>("expected");
    QTest::addColumn<double>("tolerance");
    const double pi = std::acos(-1.0);
    const double pole = std::numeric_limits<double>::quiet_NaN();
    const auto add = [](const char* name, const char* text, const QList<double>& target, double tolerance = 0.03) {
        QTest::newRow(name) << QString::fromUtf8(text) << target << tolerance;
    };
    add("circle", "(cos(t); sin(t))", {-1.1, 1.1, -1.1, 1.1});
    add("ellipse", "(3*cos(t); 2*sin(t))", {-3.3, 3.3, -2.2, 2.2});
    add("parabola", "(t; t^2); -2 <= t <= 2", {-2.2, 2.2, -0.2, 4.2});
    add("cycloid", "(t-sin(t); 1-cos(t)); 0 <= t <= 4*pi", {-0.2 * pi, 4.2 * pi, -0.1, 2.1});
    add("astroid", "(cos(t)^3; sin(t)^3)", {-1.1, 1.1, -1.1, 1.1});
    add("extrema between samples", "(sin(3*t); sin(2*t))", {-1.1, 1.1, -1.1, 1.1}, 0.01);
    add("vertical segment", "(2; t); -5 <= t <= 5", {1.5, 2.5, -5.5, 5.5});
    add("point", "(2; 3)", {1.5, 2.5, 2.5, 3.5});
    add("open interval", "(t; t^2); -2 < t < 2", {-2.2, 2.2, -0.2, 4.2});
    add("pole", "(t; 1/t); -1 <= t <= 1", {-1.1, 1.1, pole, pole});
    add("horizontal pole", "(tan(t); t); -pi <= t <= pi", {pole, pole, -1.1 * pi, 1.1 * pi});
    add("pole at an open end", "(t; 1/t); 0 < t <= 1", {-0.05, 1.05, pole, pole});
}

void TestPlotsUi::fit_curves_with_parametric_curves()
{
    QFETCH(QString, expression);
    QFETCH(QList<double>, expected);
    QFETCH(double, tolerance);
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(600, 500);
    plots.restoreState(plotRows({expression}), independentPlotView(20, 24, 25, 29));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && fit);
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted = canvas->view();
    const QList<double> actual{fitted.xMin, fitted.xMax, fitted.yMin, fitted.yMax};
    const QByteArray bounds = QStringLiteral("Bounds [%1, %2] x [%3, %4]")
        .arg(fitted.xMin).arg(fitted.xMax).arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    for (qsizetype i = 0; i < actual.size(); ++i) {
        if (std::isfinite(expected.at(i)))
            QVERIFY2(std::abs(actual.at(i) - expected.at(i)) <= tolerance, bounds.constData());
    }
    // Near a pole the view leaves out the extreme values.
    if (std::isnan(expected.at(0)))
        QVERIFY2(fitted.xMin >= -20 && fitted.xMax <= 20 && fitted.width() > 0.25, bounds.constData());
    if (std::isnan(expected.at(2)))
        QVERIFY2(fitted.yMin >= -20 && fitted.yMax <= 20 && fitted.height() > 0.25, bounds.constData());
    // The interval of the curve stays as it is.
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("expression")).toString(), expression);
}

void TestPlotsUi::plots_draw_polar_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("r = 1"), QStringLiteral("r = 2*cos(θ)"), QStringLiteral("r = 1 + cos(θ)"),
                                 QStringLiteral("r = -3; 0 <= θ <= pi/2")}),
                       independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    const auto polar = [pi](std::function<double(double)> radius, double from = 0, double to = 2) {
        return [=](double s) {
            const double angle = pi * (from + (to - from) * s);
            return QPointF(radius(angle) * std::cos(angle), radius(angle) * std::sin(angle));
        };
    };
    const QList<std::pair<int, std::function<QPointF(double)>>> paths{
        {0, polar([](double) { return 1.0; })},
        {1, polar([](double t) { return 2 * std::cos(t); })},
        {2, polar([](double t) { return 1 + std::cos(t); })},
        // A negative radius lies on the other side of the origin.
        {3, polar([](double) { return -3.0; }, 0, 0.5)},
    };
    const auto drawn = [&]() {
        const QImage image = canvas->grab().toImage();
        return std::all_of(paths.cbegin(), paths.cend(), [&](const auto& path) {
            return plotImageCurveShare(canvas, image, path.second, path.first) > 0.85;
        });
    };
    QTRY_VERIFY_WITH_TIMEOUT(drawn(), samplingWaitMs);
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
    // The arc of r = -3 covers only its interval, in the third quadrant.
    const QImage image = canvas->grab().toImage();
    QVERIFY(plotImageCurveShare(canvas, image, polar([](double) { return 3.0; }, 0.1, 0.9), 3) < 0.05);

    // A rose of three petals, through the origin.
    plots.restoreState(plotRows({QStringLiteral("r = cos(3*θ)")}), plotView(-1.5, 1.5, -1.5, 1.5));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageCurveShare(canvas, canvas->grab().toImage(), polar([](double t) { return std::cos(3 * t); }))
                > 0.9, 15000);

    // r = 0 is a single point.
    plots.restoreState(plotRows({QStringLiteral("r = 0")}), independentPlotView(-4, 4, -4, 4));
    QTRY_VERIFY_WITH_TIMEOUT(plotHasDotNear(canvas, 0, 0), samplingWaitMs);
    QVERIFY(!plotHasCurveNear(canvas, 0.4, 0));
    QVERIFY(!plotHasCurveNear(canvas, 0, -0.4));
    QVERIFY(plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->accessibleDescription().isEmpty());
}

void TestPlotsUi::plots_mix_polar_curves_with_other_expressions()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 760);
    const QStringList texts{QStringLiteral("y = x"), QStringLiteral("y = sin(x)"), QStringLiteral("x^2 + y^2 = 4"),
                            QStringLiteral("x^2 + y^2 <= 1"), QStringLiteral("(cos(t); sin(t))"),
                            QStringLiteral("r = 1 + cos(θ)"), QStringLiteral("r = θ; 0 <= θ <= 4*pi")};
    plots.restoreState(plotRows(texts), independentPlotView(-6, 6, -6, 6));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    const auto cardioid = [pi](double s) {
        const double angle = 2 * pi * s;
        return QPointF((1 + std::cos(angle)) * std::cos(angle), (1 + std::cos(angle)) * std::sin(angle));
    };
    // The part of the spiral in view.
    const auto spiral = [pi](double s) {
        const double angle = 1.8 * pi * s;
        return QPointF(angle * std::cos(angle), angle * std::sin(angle));
    };
    const auto drawn = [&](int cardioidStyle) {
        const QImage image = canvas->grab().toImage();
        return plotImageHasCurveNear(canvas, image, 5, 5, 0) && plotImageHasCurveNear(canvas, image, -pi / 2, -1, 1)
            && plotImageHasCurveNear(canvas, image, 0, -2, 2) && plotImageCurveShare(canvas, image, spiral, 6) > 0.85
            && plotImageCurveShare(canvas, image, cardioid, cardioidStyle) > 0.85;
    };
    QTRY_VERIFY_WITH_TIMEOUT(drawn(5), samplingWaitMs);
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));

    // Each row keeps its own visibility, order, and appearance.
    const auto visible = plots.findChildren<QCheckBox*>(QStringLiteral("plotCurveVisible"));
    QCOMPARE(visible.size(), 7);
    visible.at(5)->setChecked(false);
    QTRY_VERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage(), 5));
    QVERIFY(plotImageCurveShare(canvas, canvas->grab().toImage(), spiral, 6) > 0.85);
    visible.at(5)->setChecked(true);
    QTRY_VERIFY(drawn(5));
    const auto handles = plots.findChildren<QToolButton*>(QStringLiteral("plotMoveExpression"));
    handles.at(5)->setFocus();
    QTest::keyClick(handles.at(5), Qt::Key_Up, Qt::AltModifier);
    QCOMPARE(plots.expressions().at(4).toObject().value(QStringLiteral("expression")).toString(),
             QStringLiteral("r = 1 + cos(θ)"));
    QTRY_VERIFY(drawn(5));

    // Fit Curves takes in every enabled row: the spiral reaches farthest.
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(fit);
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    double low = 0;
    double high = 0;
    double bottom = 0;
    double top = 0;
    for (int k = 0; k <= 4000; ++k) {
        const double angle = 4 * pi * k / 4000;
        low = qMin(low, angle * std::cos(angle));
        high = qMax(high, angle * std::cos(angle));
        bottom = qMin(bottom, angle * std::sin(angle));
        top = qMax(top, angle * std::sin(angle));
    }
    const PlotRange fitted = canvas->view();
    const QByteArray bounds = QStringLiteral("Bounds [%1, %2] x [%3, %4]")
        .arg(fitted.xMin).arg(fitted.xMax).arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    QVERIFY2(fitted.xMin <= low && fitted.xMax >= high && fitted.yMin <= bottom && fitted.yMax >= top,
             bounds.constData());

    // Removing a row leaves the others, and restoring the rows restores
    // every kind as it was.
    const QJsonArray saved = plots.expressions();
    QCOMPARE(saved.size(), 7);
    QToolButton* removeCardioid = nullptr;
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"))) {
        if (input->text() != QStringLiteral("r = 1 + cos(θ)"))
            continue;
        for (QToolButton* button : input->parentWidget()->findChildren<QToolButton*>()) {
            if (button->text() == QStringLiteral("×"))
                removeCardioid = button;
        }
    }
    QVERIFY(removeCardioid);
    removeCardioid->click();
    QTRY_COMPARE(plots.expressions().size(), qsizetype(6));
    QTRY_VERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage(), 5));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageCurveShare(canvas, canvas->grab().toImage(), spiral, 6) > 0.85, samplingWaitMs);
    QVERIFY(plotImageHasCurveNear(canvas, canvas->grab().toImage(), 0, -2, 2));
    plots.restoreState(saved, independentPlotView(-6, 6, -6, 6));
    QCOMPARE(plots.expressions(), saved);
    QTRY_VERIFY_WITH_TIMEOUT(drawn(4), samplingWaitMs);
}

void TestPlotsUi::plots_explain_wrong_polar_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && input && message);
    QVERIFY(input->placeholderText().contains(QStringLiteral("r = sin(3θ)")));
    const QImage empty = canvas->grab().toImage();
    const QList<std::pair<QString, QString>> cases{
        {QStringLiteral("r ="), QStringLiteral("Enter an expression in θ after r =")},
        {QStringLiteral("r = θ;"), QStringLiteral("Enter an interval for θ")},
        {QStringLiteral("r = θ < 1"), QStringLiteral("The radius cannot compare values")},
        {QStringLiteral("r = θ; θ > 0"), QStringLiteral("as a ≤ θ ≤ b")},
        {QStringLiteral("r = θ; 0 < θ > 1"), QStringLiteral("interval for θ the same way")},
        {QStringLiteral("r = θ; 5 <= θ <= 0"), QStringLiteral("lower bound of θ")},
        {QStringLiteral("r = 2; pi/2 < θ <= pi/2"), QStringLiteral("interval for θ is empty")},
        {QStringLiteral("r = θ; 0 <= θ <= θ+1"), QStringLiteral("cannot use θ")},
        {QStringLiteral("r = θ; 0 <= θ <= inf"), QStringLiteral("interval for θ has no value")},
        {QStringLiteral("r = θ; 0 <= θ <= 1e400"), QStringLiteral("interval for θ must be finite real numbers")},
        {QStringLiteral("r = r + 1"), QStringLiteral("cannot use r after its =")},
        {QStringLiteral("r = x"), QStringLiteral("not x or y, in a polar curve")},
        {QStringLiteral("r = nothere(θ)"), QStringLiteral("nothere")},
        {QStringLiteral("r = θ [meter]"), QStringLiteral("radius that is a number without a unit")},
        {QStringLiteral("r = sqrt(cos(θ) - 2)"), QStringLiteral("no finite real points for θ")},
        {QStringLiteral("r = t"), QStringLiteral("Use t only in a curve")},
        // Forms that are no polar curve say what one is.
        {QStringLiteral("x^2 + r^2 < 4"), QStringLiteral("Use x and y or r and θ")},
        {QStringLiteral("r^2 = cos(2*θ)"), QStringLiteral("Use r in a polar curve or inequality")},
        {QStringLiteral("2 = r"), QStringLiteral("Use r in a polar curve or inequality")},
        {QStringLiteral("θ = pi/4"), QStringLiteral("Use θ in a polar curve or inequality")},
        {QStringLiteral("y = theta*x"), QStringLiteral("Use theta in a polar curve or inequality")},
        {QStringLiteral("(θ; 1)"), QStringLiteral("Use θ in a polar curve or inequality")},
    };
    for (const auto& [text, expected] : cases) {
        input->setText(text);
        QTRY_VERIFY2(input->accessibleDescription().contains(expected),
                     qPrintable(text + QStringLiteral(" → ") + input->accessibleDescription()));
        QCOMPARE(message->text(), input->accessibleDescription());
        QCOMPARE(canvas->grab().toImage(), empty);
    }
    // The tooltip names the interval that a polar curve takes by default.
    canvas->setRange({-4, 4, -4, 4});
    input->setText(QStringLiteral("r = 2"));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageHasPenColor(canvas, canvas->grab().toImage()), samplingWaitMs);
    // The row keeps its message until it finishes sampling, while the curve
    // can show before then.
    QTRY_VERIFY_WITH_TIMEOUT(input->accessibleDescription().isEmpty(), samplingWaitMs);
    QVERIFY2(input->toolTip().contains(QStringLiteral("θ runs over 0 ≤ θ ≤ 2π")), qPrintable(input->toolTip()));
    input->setText(QStringLiteral("r = 2; 0 <= θ <= pi"));
    QTRY_VERIFY(input->toolTip().isEmpty());
}

void TestPlotsUi::plots_complete_polar_names()
{
    MainWindowStateGuard guard;
    guard.settings->autoCompletion = true;
    guard.settings->autoCompletionBuiltInFunctions = true;
    guard.settings->automaticInputAdjustments = true;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    auto* completion = input->findChild<QCompleter*>();
    QVERIFY(completion);
    input->setFocus();
    const auto choices = [&]() {
        QStringList names;
        const auto* model = completion->completionModel();
        for (int row = 0; row < model->rowCount(); ++row)
            names.append(model->index(row, completion->completionColumn()).data().toString());
        return names;
    };
    const auto* model = completion->completionModel();

    // r starts a polar curve, ahead of round and roundeven.
    QTest::keyClicks(input, QStringLiteral("r"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QCOMPARE(choices().value(0), QStringLiteral("r"));
    QVERIFY(choices().contains(QStringLiteral("round")));
    QCOMPARE(model->index(0, 0).data().toString(), QStringLiteral("x"));
    QCOMPARE(model->index(0, 2).data().toString(), QStringLiteral("Radius of a polar curve"));
    QTest::keyClick(completion->popup(), Qt::Key_Tab);
    QCOMPARE(input->text(), QStringLiteral("r"));

    // In a polar curve, θ comes first for th, as θ, without parentheses.
    QTest::keyClicks(input, QStringLiteral(" = sin(th"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QCOMPARE(choices().value(0), QStringLiteral("θ"));
    QCOMPARE(model->index(0, 2).data().toString(), QStringLiteral("Angle of the polar curve"));
    QTest::keyClick(completion->popup(), Qt::Key_Tab);
    QCOMPARE(input->text(), QStringLiteral("r = sin(θ"));
    // Only at the start: r is no name to complete elsewhere.
    QTest::keyClicks(input, QStringLiteral(") + r"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QVERIFY(!choices().contains(QStringLiteral("r")));
    QTest::keyClick(completion->popup(), Qt::Key_Escape);

    // Without automatic input adjustments, the same choice is theta.
    guard.settings->automaticInputAdjustments = false;
    input->setText(QStringLiteral("r = "));
    QTest::keyClicks(input, QStringLiteral("the"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QCOMPARE(choices().value(0), QStringLiteral("theta"));
    QTest::keyClick(completion->popup(), Qt::Key_Tab);
    QCOMPARE(input->text(), QStringLiteral("r = theta"));

    // Outside a polar curve, θ is no name to complete, and neither is t.
    guard.settings->automaticInputAdjustments = true;
    input->clear();
    QTest::keyClicks(input, QStringLiteral("x+th"));
    QVERIFY(!completion->popup()->isVisible() || !choices().contains(QStringLiteral("θ")));
    input->clear();
    QTest::keyClicks(input, QStringLiteral("r = t"));
    QTRY_VERIFY(completion->popup()->isVisible());
    QVERIFY(!choices().contains(QStringLiteral("t")));
    QVERIFY(choices().contains(QStringLiteral("θ")));
    QTest::keyClick(completion->popup(), Qt::Key_Escape);
}

void TestPlotsUi::plots_turn_typed_theta_into_unicode()
{
    MainWindowStateGuard guard;
    guard.settings->automaticInputAdjustments = true;
    guard.settings->autoCompletion = false;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(input && canvas);
    input->setFocus();
    QTRY_VERIFY(input->hasFocus());
    const auto typed = [&](const QString& keys) {
        input->clear();
        QTest::keyClicks(input, keys);
        return input->text();
    };

    // The font of the field shows θ, with a fallback font where it has to.
    QTextLayout layout(QStringLiteral("θ"), input->font());
    layout.beginLayout();
    layout.createLine();
    layout.endLayout();
    const QList<QGlyphRun> runs = layout.glyphRuns();
    QVERIFY(!runs.isEmpty());
    for (const QGlyphRun& run : runs) {
        const QVector<quint32> glyphs = run.glyphIndexes();
        QVERIFY(!glyphs.isEmpty() && !glyphs.contains(0));
    }

    // A whole theta becomes θ once typing goes on past it, wherever it is.
    QCOMPARE(typed(QStringLiteral("r = sin(theta)")), QStringLiteral("r = sin(θ)"));
    QCOMPARE(typed(QStringLiteral("r = theta + sin(theta)")), QStringLiteral("r = θ + sin(θ)"));
    QCOMPARE(typed(QStringLiteral("r = max(sin(theta); 1)")), QStringLiteral("r = max(sin(θ); 1)"));
    QCOMPARE(typed(QStringLiteral("r = theta; 0 < theta < 1")), QStringLiteral("r = θ; 0 < θ < 1"));
    QCOMPARE(typed(QStringLiteral("r = 2theta ")), QStringLiteral("r = 2θ "));
    // Until then, the name may still grow.
    QCOMPARE(typed(QStringLiteral("r = theta")), QStringLiteral("r = theta"));
    QTest::keyClick(input, Qt::Key_Space);
    QCOMPARE(input->text(), QStringLiteral("r = θ "));
    // Longer names keep their text, and so does theta outside a polar curve.
    for (const QString& text : {QStringLiteral("r = theta1 + mytheta + thetaValue + theta_max "),
                                QStringLiteral("y = theta + 1"), QStringLiteral("r = 1 ? theta + 1"),
                                QStringLiteral("r = @theta + 1")}) {
        QCOMPARE(typed(text), text);
    }

    // In the middle of the text, the cursor stays after what was typed.
    input->setText(QStringLiteral("r = sin() + 1"));
    input->setCursorPosition(8);
    QTest::keyClicks(input, QStringLiteral("2theta-1"));
    QCOMPARE(input->text(), QStringLiteral("r = sin(2θ") + MathDsl::SubOp + QStringLiteral("1) + 1"));
    QCOMPARE(input->cursorPosition(), 12);
    // Typing over a selection after theta.
    input->setText(QStringLiteral("r = thetaabc"));
    input->setSelection(9, 3);
    QTest::keyClick(input, Qt::Key_ParenRight);
    QCOMPARE(input->text(), QStringLiteral("r = θ)"));
    QCOMPARE(input->cursorPosition(), 6);

    // Undo takes back the change with the character that made it, and redo
    // brings it back.
    QCOMPARE(typed(QStringLiteral("r = sin(theta)")), QStringLiteral("r = sin(θ)"));
    input->undo();
    QCOMPARE(input->text(), QStringLiteral("r = sin(theta"));
    input->redo();
    QCOMPARE(input->text(), QStringLiteral("r = sin(θ)"));

    // Input methods: nothing changes while composing, and a commit that goes
    // on past theta finishes it.
    input->setText(QStringLiteral("r = "));
    QInputMethodEvent composing(QStringLiteral("theta"), {});
    QApplication::sendEvent(input, &composing);
    QCOMPARE(input->text(), QStringLiteral("r = "));
    QInputMethodEvent commitName;
    commitName.setCommitString(QStringLiteral("theta"));
    QApplication::sendEvent(input, &commitName);
    QCOMPARE(input->text(), QStringLiteral("r = theta"));
    QInputMethodEvent commitEnd;
    commitEnd.setCommitString(QStringLiteral(")"));
    QApplication::sendEvent(input, &commitEnd);
    QCOMPARE(input->text(), QStringLiteral("r = θ)"));

    // Pasted text keeps its spelling, as for the other adjustments of the
    // field, such as <=.
    QApplication::clipboard()->setText(QStringLiteral("r = sin(theta); 0 <= theta <= pi"));
    input->clear();
    input->paste();
    QCOMPARE(input->text(), QStringLiteral("r = sin(theta); 0 <= theta <= pi"));

    // Only with automatic input adjustments, and both spellings draw the
    // same curve.
    guard.settings->automaticInputAdjustments = false;
    QCOMPARE(typed(QStringLiteral("r = sin(theta); 0 <= theta <= 2*pi")),
             QStringLiteral("r = sin(theta); 0 <= theta <= 2*pi"));
    canvas->setRange({-1, 1, -0.5, 1.5});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage ascii = canvas->grab().toImage();
    QVERIFY(plotImageHasPenColor(canvas, ascii));
    QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
    input->setText(QStringLiteral("r = sin(θ); 0 <= θ <= 2*pi"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(canvas->grab().toImage(), ascii);

    // Restored text keeps its spelling too.
    guard.settings->automaticInputAdjustments = true;
    plots.restoreState(plotRows({QStringLiteral("r = sin(theta)")}), independentPlotView(-1, 1, -0.5, 1.5));
    auto* restored = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QTRY_VERIFY_WITH_TIMEOUT(plotImageHasPenColor(canvas, canvas->grab().toImage()), samplingWaitMs);
    QCOMPARE(restored->text(), QStringLiteral("r = sin(theta)"));
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("expression")).toString(),
             QStringLiteral("r = sin(theta)"));
}

void TestPlotsUi::plots_show_polar_endpoints_and_arrows()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("r = 2; 0 <= θ < pi"), QStringLiteral("x^2 + y^2 <= 1")}),
                       independentPlotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto swatches = plots.findChildren<QToolButton*>(QStringLiteral("plotCurveColor"));
    QMenu* menu = swatches.at(0)->menu();
    auto* arrows = menu->findChild<QAction*>(QStringLiteral("plotDirectionArrows"));
    auto* start = menu->findChild<QAction*>(QStringLiteral("plotStartPoint"));
    auto* end = menu->findChild<QAction*>(QStringLiteral("plotEndPoint"));
    auto* opacity = menu->findChild<QMenu*>(QStringLiteral("plotFillOpacityMenu"));
    QVERIFY(arrows && start && end && opacity);
    // A polar curve has the options of a parametric curve.
    emit menu->aboutToShow();
    QVERIFY(!opacity->menuAction()->isVisible());
    QVERIFY(arrows->isVisible() && start->isVisible() && end->isVisible());
    // Also while its text has a mistake.
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r ="));
    emit menu->aboutToShow();
    QVERIFY(arrows->isVisible());
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r = 2; 0 <= θ < pi"));

    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor base = canvas->palette().color(QPalette::Base);
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 0, 2), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const QImage plain = canvas->grab().toImage();
    // A filled start at θ = 0, (2, 0), and an open end at θ = π, (-2, 0).
    start->trigger();
    end->trigger();
    const auto markers = [&](const QImage& image) {
        return colorsMatch(plotImageColorAt(canvas, image, 2, 0), pen)
            && colorsMatch(plotImageColorAt(canvas, image, -2, 0), base);
    };
    QTRY_VERIFY(markers(canvas->grab().toImage()));
    const QJsonObject saved = plots.expressions().at(0).toObject();
    QCOMPARE(saved.value(QStringLiteral("startPoint")), QJsonValue(true));
    QCOMPARE(saved.value(QStringLiteral("endPoint")), QJsonValue(true));
    // Arrows along the curve.
    const int before = plotImagePenPixels(canvas, canvas->grab().toImage());
    arrows->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(plotImagePenPixels(canvas, canvas->grab().toImage()) > before + 40, samplingWaitMs);
    QVERIFY(plotImagePenPixels(canvas, plain) < before);
    // A negative radius keeps the ends where θ puts them: r = -2 starts at
    // (-2, 0) and ends at (2, 0).
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r = -2; 0 <= θ < pi"));
    QTRY_VERIFY(colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), -2, 0), pen)
                && colorsMatch(plotImageColorAt(canvas, canvas->grab().toImage(), 2, 0), base)
                && plotHasCurveNear(canvas, 0, -2));
}

void TestPlotsUi::plots_keep_polar_curves_after_relaunch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    QJsonArray rows = plotRows({QStringLiteral("y = x"), QStringLiteral("x^2 + y^2 <= 4"), QStringLiteral("(cos(t); sin(t))"),
                                QStringLiteral("r = 3"), QStringLiteral("r = theta; 0 <= theta <= 4*pi")});
    QJsonObject curve = rows.at(4).toObject();
    curve.insert(QStringLiteral("color"), QStringLiteral("#2080c0"));
    curve.insert(QStringLiteral("startPoint"), true);
    curve.insert(QStringLiteral("lineWidth"), 3.0);
    curve.insert(QStringLiteral("visible"), false);
    rows.replace(4, curve);
    const QJsonObject region{{QStringLiteral("expression"), QStringLiteral("r <= 2 and θ <= pi/4")},
                             {QStringLiteral("polarRegion"), true},
                             {QStringLiteral("visible"), true},
                             {QStringLiteral("color"), QStringLiteral("#965019")},
                             {QStringLiteral("fillOpacity"), 0.45}};
    rows.append(region);
    QJsonArray saved;
    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* plots = window.findChild<PlotsWidget*>();
        QVERIFY(plots);
        plots->restoreState(rows, independentPlotView(-4, 4, -4, 4));
        emit plots->viewChanged();
        QMenu* menu = plots->findChildren<QToolButton*>(QStringLiteral("plotCurveColor")).at(3)->menu();
        emit menu->aboutToShow();
        menu->findChild<QAction*>(QStringLiteral("plotEndPoint"))->trigger();
        saved = window.findChild<ResultDisplay*>()->session()->plot().expressions;
        QCOMPARE(saved.size(), 6);
        window.persistSessionAndSettingsForShutdown();
    }
    // The text stays as written, with theta, and the options stay.
    QCOMPARE(saved.at(3).toObject().value(QStringLiteral("expression")).toString(), QStringLiteral("r = 3"));
    QCOMPARE(saved.at(3).toObject().value(QStringLiteral("endPoint")), QJsonValue(true));
    QCOMPARE(saved.at(4).toObject(), curve);
    QCOMPARE(saved.at(5).toObject(), region);

    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* plots = restored.findChild<PlotsWidget*>();
    auto* canvas = restored.findChild<PlotCanvas*>();
    QVERIFY(plots && canvas);
    QTRY_COMPARE(plots->expressions(), saved);
    const double pi = std::acos(-1.0);
    QTRY_VERIFY_WITH_TIMEOUT(plotImageCurveShare(canvas, canvas->grab().toImage(), [pi](double s) {
        return QPointF(3 * std::cos(2 * pi * s), 3 * std::sin(2 * pi * s));
    }, 3) > 0.85, 15000);
    QVERIFY(!plotImageHasPenColor(canvas, canvas->grab().toImage(), 4));
    QTRY_VERIFY(std::any_of(canvas->m_curves.cbegin(), canvas->m_curves.cend(), [](const auto& visible) {
        return visible.style == 5 && visible.color == QColor(QStringLiteral("#965019"))
            && visible.fillOpacity == 0.45 && (!visible.areas.isEmpty() || !visible.polygons.isEmpty());
    }));
}

void TestPlotsUi::plots_follow_the_angle_unit_for_polar_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("r = 1"), QStringLiteral("r = 2; 0 <= θ <= 90"),
                                 QStringLiteral("r = 2.5*cos(3*θ)")}),
                       independentPlotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    const auto inputs = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && inputs.size() == 3);
    const double pi = std::acos(-1.0);
    const auto share = [&](int style, std::function<double(double)> radius, double from, double to) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [&](double s) {
            const double angle = from + (to - from) * s;
            return QPointF(radius(angle) * std::cos(angle), radius(angle) * std::sin(angle));
        }, style);
    };
    const auto circle = [&]() { return share(0, [](double) { return 1.0; }, 0, 2 * pi) > 0.9; };
    // Away from the circle of radius 2, where the arc is.
    const auto rose = [&]() {
        return share(2, [](double t) { return 2.5 * std::cos(3 * t); }, 0.05, pi / 3 - 0.05) > 0.85;
    };
    const QList<std::pair<char, QString>> units{{'r', QStringLiteral("0 ≤ θ ≤ 2π")}, {'d', QStringLiteral("0 ≤ θ ≤ 360")},
                                                {'g', QStringLiteral("0 ≤ θ ≤ 400")}, {'t', QStringLiteral("0 ≤ θ ≤ 1")}};
    for (const auto& [angle, domain] : units) {
        plots.setEvaluator(&evaluator, angle);
        // One full turn of each unit, and the same rose in every unit.
        QTRY_VERIFY2(circle() && rose() && inputs.at(0)->toolTip().contains(domain), qPrintable(QString(QChar(angle))));
        QVERIFY(inputs.at(0)->accessibleDescription().isEmpty());
        if (angle == 'd') {
            // Its own interval of 90 is a quarter turn in degrees.
            QTRY_VERIFY(share(1, [](double) { return 2.0; }, 0.1, pi / 2 - 0.1) > 0.9);
            QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
            QVERIFY(share(1, [](double) { return 2.0; }, pi / 2 + 0.2, 2 * pi - 0.2) < 0.1);
        } else if (angle == 'r') {
            // The same 90 is about 14 turns in radians, never converted.
            QTRY_VERIFY(share(1, [](double) { return 2.0; }, 0, 2 * pi) > 0.9);
        }
    }
    // A change of the unit while a pass runs draws the curve of the last
    // unit.
    plots.setEvaluator(&evaluator, 'd');
    QCoreApplication::processEvents();
    plots.setEvaluator(&evaluator, 'r');
    QTRY_VERIFY(share(1, [](double) { return 2.0; }, 0, 2 * pi) > 0.9 && circle() && rose());
    QTRY_VERIFY(inputs.at(0)->toolTip().contains(QStringLiteral("2π")));
}

void TestPlotsUi::plots_keep_the_polar_angle_local()
{
    MainWindowStateGuard guard;
    const auto restoreDefinitions = qScopeGuard([]() { GlobalSymbols::instance().clearUserDefinitionRegistry(); });
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    for (const QString& name : {QStringLiteral("θ"), QStringLiteral("theta"), QStringLiteral("radius")})
        evaluator.registerGlobalUserVariable(name);
    evaluator.setVariable(QStringLiteral("θ"), Quantity(3));
    evaluator.setVariable(QStringLiteral("theta"), Quantity(-2));
    evaluator.setVariable(QStringLiteral("radius"), Quantity(1));
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("r = radius + 0*θ + 0*theta"), QStringLiteral("x + θ"),
                                 QStringLiteral("(t; theta)")}),
                       independentPlotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    const auto circle = [&](double radius) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(), [&](double s) {
            return QPointF(radius * std::cos(2 * pi * s), radius * std::sin(2 * pi * s));
        }) > 0.85;
    };
    // The polar curve has its own angle; the others use the global θ and
    // theta.
    QTRY_VERIFY(circle(1) && plotImageHasCurveNear(canvas, canvas->grab().toImage(), -2, 1, 1)
                && plotImageHasCurveNear(canvas, canvas->grab().toImage(), 3, -2, 2));
    for (const QLineEdit* input : plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
        QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(input->accessibleDescription()));
    QCOMPARE(evaluator.getVariable(QStringLiteral("θ")).value(), Quantity(3));
    QCOMPARE(evaluator.getVariable(QStringLiteral("theta")).value(), Quantity(-2));

    // A new value of a variable the curve uses draws it again.
    evaluator.setVariable(QStringLiteral("radius"), Quantity(2));
    plots.setEvaluator(&evaluator, 'r');
    QTRY_VERIFY(circle(2));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(!circle(1));
    QCOMPARE(evaluator.getVariable(QStringLiteral("θ")).value(), Quantity(3));
}

void TestPlotsUi::plots_navigate_polar_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // A polar curve changes neither 1:1 nor the grid.
    plots.restoreState(plotRows({QStringLiteral("r = 1 + cos(θ)")}), independentPlotView(-3, 3, -3, 3));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    QVERIFY(canvas && input && equal && reset);
    const QJsonArray expressions = plots.expressions();
    const QJsonObject view = plots.viewState();
    const double pi = std::acos(-1.0);
    const auto cardioid = [](double angle) {
        return QPointF((1 + std::cos(angle)) * std::cos(angle), (1 + std::cos(angle)) * std::sin(angle));
    };
    const auto arc = [&](double from, double to) {
        return plotImageCurveShare(canvas, canvas->grab().toImage(),
                                   [&](double s) { return cardioid(from + (to - from) * s); }) > 0.85;
    };
    const auto whole = [&]() { return arc(0, 2 * pi); };
    QTRY_VERIFY(whole());
    QVERIFY(!equal->isChecked());
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
    QCOMPARE(plots.viewState(), view);

    // Zoom in around a point of the curve, which stays under the pointer.
    const QPointF anchor = plotPixel(canvas, 2, 0);
    scrollPlot(canvas, anchor, 480);
    QVERIFY(QLineF(plotPixel(canvas, 2, 0), anchor).length() < 1);
    QTRY_VERIFY(arc(-0.3, 0.3));
    // Extreme views: a line through (2, 0), and a cardioid of a few pixels.
    canvas->setRange({1.99, 2.01, -0.01, 0.01});
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 2, 0) && plotHasCurveNear(canvas, 2, 0.006), samplingWaitMs);
    canvas->setRange({-100, 100, -100, 100});
    QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 2, 0) && plotHasCurveNear(canvas, 0, 0), samplingWaitMs);
    // Pan by dragging, and resize.
    canvas->setRange({-3, 3, -3, 3});
    QTRY_VERIFY(whole());
    const QPointF from = canvas->graphRect().center();
    QTest::mousePress(canvas, Qt::LeftButton, {}, from.toPoint());
    QTest::mouseMove(canvas, (from + QPointF(60, -30)).toPoint());
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, (from + QPointF(60, -30)).toPoint());
    QTRY_VERIFY(whole());
    for (const QSize& size : {QSize(360, 760), QSize(980, 420), QSize(690, 640)}) {
        plots.resize(size);
        QTRY_VERIFY2(whole(), qPrintable(QStringLiteral("%1x%2").arg(size.width()).arg(size.height())));
    }
    // Unequal scales, 1:1, the grid and Reset View.
    canvas->setRange({-1, 3, -6, 6});
    QTRY_VERIFY(whole());
    equal->setChecked(true);
    QVERIFY(hasEqualAxes(*canvas));
    QTRY_VERIFY(whole());
    chooseGrid(plots, Settings::PlotsGridCartesian);
    QTRY_VERIFY(whole());
    reset->click();
    QTRY_VERIFY(whole());
    QCOMPARE(plots.expressions(), expressions);

    // Logarithmic axes show the points of the curve above 0 on each axis:
    // they transform x and y, never r or θ.
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {0.01, 10, 0.01, 10}));
    QTRY_VERIFY(arc(0.2, pi / 2 - 0.2));
    QVERIFY(input->accessibleDescription().isEmpty());
    QVERIFY(canvas->setAxes({PlotScale::Linear, PlotScale::Log10}, {-3, 3, 0.01, 10}));
    QTRY_VERIFY(arc(0.1, pi - 0.1));
    input->setText(QStringLiteral("r = -1 - cos(θ); 0 <= θ <= pi"));
    QTRY_VERIFY(input->accessibleDescription().contains(QStringLiteral("logarithmic Y axis")));
}

void TestPlotsUi::plots_note_the_sampling_limit_of_polar_curves()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    // The radius runs between 1 and 3 without end as θ gets close to 0, so
    // the points fill the segment from 1 to 3 on the X axis, and no line
    // may cross the disk of radius 1 inside the curve.
    plots.restoreState(plotRows({QStringLiteral("r = 2 + sin(1/θ); 0 < θ <= 1")}), plotView(-4, 4, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QString note = QStringLiteral("Sampling limit reached. Some curve details may be missing.");
    QTRY_COMPARE_WITH_TIMEOUT(message->text(), note, samplingWaitMs);
    const auto strayPixels = [&](const QImage& image) {
        const QPen pen = PlotCanvas::curvePen(0, canvas->palette());
        const QRectF graph = canvas->graphRect().adjusted(2, 2, -2, -2);
        const double scale = image.devicePixelRatio();
        const QPointF center = plotPixel(canvas, 0, 0);
        const double unit = plotPixel(canvas, 1, 0).x() - center.x();
        const double allowed = pen.widthF() / 2 + 1.5;
        int count = 0;
        for (int y = qCeil(graph.top() * scale); y < qFloor(graph.bottom() * scale); ++y) {
            for (int x = qCeil(graph.left() * scale); x < qFloor(graph.right() * scale); ++x) {
                if (!colorsMatch(image.pixelColor(x, y), pen.color(), 60))
                    continue;
                const double radius = QLineF(center, QPointF((x + 0.5) / scale, (y + 0.5) / scale)).length();
                count += radius < unit - allowed || radius > 3 * unit + allowed;
            }
        }
        return count;
    };
    for (const PlotRange& range : {PlotRange{-4, 4, -4, 4}, PlotRange{-3.5, 3.5, -3.5, 3.5}, PlotRange{0.5, 3.5, -1.5, 1.5}}) {
        canvas->setRange(range);
        QTest::qWait(200);
        QCOMPARE(strayPixels(canvas->grab().toImage()), 0);
        QTRY_COMPARE_WITH_TIMEOUT(message->text(), note, samplingWaitMs);
        QCOMPARE(strayPixels(canvas->grab().toImage()), 0);
    }
}

void TestPlotsUi::plots_draw_tangent_polar_curves_without_false_notes()
{
    // The views of the visual validation of r = tan(θ): the branches show
    // without lines across the poles and without a note, in every angle
    // unit, as for the same curve as a pair. The polar curve used to say
    // that plotting precision limits the detail, where nothing in view was
    // missing.
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(600, 700);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    struct View {
        PlotRange range;
        // An angle in radians whose point shows in the view.
        double angle;
    };
    const QList<View> views{{{-4.341269841269841, 4.341269841269841, -4, 4}, 0.5236},
                            {{-43.650793650793645, 43.650793650793645, -40, 40}, 1.5375},
                            {{-0.2673611111111111, 0.2673611111111111, -0.25, 0.25}, 0.2}};
    for (const char angle : {'r', 'd'}) {
        plots.setEvaluator(&evaluator, angle);
        for (const View& view : views) {
            for (const QString& text : {QStringLiteral("r = tan(θ)"), QStringLiteral("(sin(t); sin(t)*tan(t))")}) {
                plots.restoreState(plotRows({text}), plotView(view.range.xMin, view.range.xMax, view.range.yMin,
                                                              view.range.yMax));
                auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
                const QString label = QStringLiteral("%1 in %2 on [%3, %4]").arg(text, QString(QChar(angle)))
                                          .arg(view.range.xMin).arg(view.range.xMax);
                const double x = std::sin(view.angle);
                const double y = std::sin(view.angle) * std::tan(view.angle);
                QTRY_VERIFY2(plotHasCurveNear(canvas, x, y) && plotHasCurveNear(canvas, -x, y), qPrintable(label));
                // Wait past the end of the pass, where its note would show.
                QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
                QVERIFY2(message->text().isEmpty(), qPrintable(label + QStringLiteral(": ") + message->text()));
                QVERIFY2(input->accessibleDescription().isEmpty(), qPrintable(label));
                // No line along the top or the bottom edge across a pole.
                // Stay a few pixels away from the branches, which can be
                // less than a pixel past 0.9 x in a wide view.
                const PlotRange shown = canvas->view();
                const double reach = qMin(0.9 * x, x - 4 * shown.width() / canvas->graphRect().width());
                for (const double edge : {shown.yMax - shown.height() / 50, shown.yMin + shown.height() / 50}) {
                    const double share = plotImageShareAlong(canvas, canvas->grab().toImage(),
                                                             plotLine(canvas, {-reach, edge}, {reach, edge}), pen);
                    QVERIFY2(share < 0.05, qPrintable(label + QStringLiteral(": %1 at y = %2").arg(share).arg(edge)));
                }
            }
        }
    }
}

void TestPlotsUi::fit_curves_with_polar_curves_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QList<double>>("expected");
    QTest::addColumn<double>("tolerance");
    const double pole = std::numeric_limits<double>::quiet_NaN();
    const auto add = [](const char* name, const char* text, const QList<double>& target, double tolerance = 0.03) {
        QTest::newRow(name) << QString::fromUtf8(text) << target << tolerance;
    };
    // The points of the curve, 5% wider on each side.
    add("circle", "r = 2", {-2.2, 2.2, -2.2, 2.2});
    add("negative circle", "r = -2", {-2.2, 2.2, -2.2, 2.2});
    add("shifted circle", "r = 2*cos(θ)", {-0.1, 2.1, -1.1, 1.1});
    add("cardioid", "r = 1 + cos(θ)", {-0.3625, 2.1125, -1.429, 1.429});
    add("quarter arc", "r = 2; 0 <= θ <= pi/2", {-0.1, 2.1, -0.1, 2.1});
    add("point", "r = 0", {-0.5, 0.5, -0.5, 0.5});
    add("pole", "r = 1/θ; 0 < θ <= 2*pi", {pole, pole, pole, pole});
}

void TestPlotsUi::fit_curves_with_polar_curves()
{
    QFETCH(QString, expression);
    QFETCH(QList<double>, expected);
    QFETCH(double, tolerance);
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(600, 500);
    plots.restoreState(plotRows({expression}), independentPlotView(20, 24, 25, 29));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && fit);
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(fit->isEnabled(), samplingWaitMs);
    const PlotRange fitted = canvas->view();
    const QList<double> actual{fitted.xMin, fitted.xMax, fitted.yMin, fitted.yMax};
    const QByteArray bounds = QStringLiteral("Bounds [%1, %2] x [%3, %4]")
        .arg(fitted.xMin).arg(fitted.xMax).arg(fitted.yMin).arg(fitted.yMax).toLatin1();
    for (qsizetype i = 0; i < actual.size(); ++i) {
        if (std::isfinite(expected.at(i)))
            QVERIFY2(std::abs(actual.at(i) - expected.at(i)) <= tolerance, bounds.constData());
    }
    if (std::isnan(expected.at(0)))
        QVERIFY2(fitted.width() < 40 && fitted.height() < 40 && fitted.width() > 0.25, bounds.constData());
    // The interval of θ stays as it is.
    QCOMPARE(plots.expressions().at(0).toObject().value(QStringLiteral("expression")).toString(), expression);
}

void TestPlotsUi::plots_choose_polar_grids()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows(gridExpressions()), independentPlotView(-5, 5, -4, 4));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    withAxesDialog(plots, [](QDialog* dialog) {
        auto* grid = dialog->findChild<QComboBox*>(QStringLiteral("plotGrid"));
        QVERIFY(grid);
        QCOMPARE(grid->count(), 3);
        QCOMPARE(grid->itemText(2), QStringLiteral("Polar"));
    });
    // A polar curve does not choose a grid.
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
    QTRY_COMPARE_WITH_TIMEOUT(canvas->m_curves.size(), 5, samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"))->isEnabled(), samplingWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const quint32 pass = plots.m_samplingPass;

    const PlotRange view = canvas->view();
    const QJsonArray expressions = plots.expressions();
    QList<const QPointF*> samples;
    for (const PlotCanvas::Curve& curve : std::as_const(canvas->m_curves))
        samples.append(curve.samples.constData());
    QSignalSpy changes(&plots, &PlotsWidget::viewChanged);
    const QList<std::pair<Settings::PlotsGrid, QJsonValue>> grids{
        {Settings::PlotsGridPolar, QStringLiteral("polar")}, {Settings::PlotsGridCartesian, QStringLiteral("cartesian")},
        {Settings::PlotsGridPolar, QStringLiteral("polar")}, {Settings::PlotsGridNone, QJsonValue::Undefined},
        {Settings::PlotsGridPolar, QStringLiteral("polar")}};
    QImage previous = canvas->grab().toImage();
    for (int round = 0; round < 4; ++round) {
        for (const auto& [choice, name] : grids) {
            if (choice == int(canvas->grid()))
                continue;
            changes.clear();
            chooseGrid(plots, choice);
            QCOMPARE(changes.size(), 1);
            QCOMPARE(plots.viewState().value(QStringLiteral("grid")), name);
            QVERIFY(canvas->view() == view);
            QCOMPARE(plots.expressions(), expressions);
            const QImage image = canvas->grab().toImage();
            QVERIFY(image != previous);
            previous = image;
        }
    }
    // The curves are the very same samples, so nothing sampled them again.
    QCOMPARE(plots.m_samplingPass, pass);
    QCOMPARE(canvas->m_curves.size(), samples.size());
    for (qsizetype k = 0; k < samples.size(); ++k)
        QVERIFY(canvas->m_curves.at(k).samples.constData() == samples.at(k));

    // Expressions come and go without changing the grid.
    QTest::keyClick(plots.currentExpression(), Qt::Key_Return);
    auto inputs = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    inputs.last()->setText(QStringLiteral("r = 3"));
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridPolar));
    chooseGrid(plots, Settings::PlotsGridCartesian);
    inputs.last()->setText(QStringLiteral("r = θ"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridCartesian));
}

void TestPlotsUi::plots_keep_curves_on_every_grid_data()
{
    QTest::addColumn<QStringList>("expressions");
    for (const QString& expression : gridExpressions())
        QTest::newRow(qPrintable(expression)) << QStringList{expression};
    QTest::newRow("all of them") << gridExpressions();
}

void TestPlotsUi::plots_keep_curves_on_every_grid()
{
    QFETCH(QStringList, expressions);
    MainWindowStateGuard guard;
    struct Geometry {
        QVector<QPointF> samples;
        QVector<QPointF> dashed;
        QVector<QRectF> areas;
        QVector<QPolygonF> polygons;
    };
    const auto geometry = [&](const QString& grid) {
        QList<Geometry> result;
        Evaluator evaluator;
        evaluator.initializeBuiltInVariables();
        PlotsWidget plots(nullptr);
        plots.resize(690, 640);
        QJsonObject view = plotView(-5, 5, -4, 4);
        if (!grid.isEmpty())
            view.insert(QStringLiteral("grid"), grid);
        plots.restoreState(plotRows(expressions), view);
        plots.setEvaluator(&evaluator, 'r');
        plots.show();
        auto* canvas = plots.findChild<PlotCanvas*>();
        auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
        const bool ready = QTest::qWaitFor([&]() {
            return !plots.samplingPending() && canvas->m_curves.size() == expressions.size() && fit->isEnabled();
        }, samplingWaitMs);
        if (ready) {
            for (const PlotCanvas::Curve& curve : std::as_const(canvas->m_curves))
                result.append({curve.samples, curve.dashedSamples, curve.areas, curve.polygons});
        }
        return result;
    };
    const auto identical = [](const QVector<QPointF>& a, const QVector<QPointF>& b) {
        return std::equal(a.cbegin(), a.cend(), b.cbegin(), b.cend(), [](const QPointF& p, const QPointF& q) {
            const auto same = [](double x, double y) { return x == y || (std::isnan(x) && std::isnan(y)); };
            return same(p.x(), q.x()) && same(p.y(), q.y());
        });
    };
    const QList<Geometry> plain = geometry({});
    QCOMPARE(plain.size(), expressions.size());
    for (const QString& grid : {QStringLiteral("cartesian"), QStringLiteral("polar")}) {
        const QList<Geometry> withGrid = geometry(grid);
        QCOMPARE(withGrid.size(), plain.size());
        for (qsizetype k = 0; k < plain.size(); ++k) {
            QVERIFY(!plain.at(k).samples.isEmpty());
            QVERIFY(identical(withGrid.at(k).samples, plain.at(k).samples));
            QVERIFY(identical(withGrid.at(k).dashed, plain.at(k).dashed));
            QCOMPARE(withGrid.at(k).areas, plain.at(k).areas);
            QCOMPARE(withGrid.at(k).polygons, plain.at(k).polygons);
        }
    }
}

void TestPlotsUi::plots_draw_polar_grids_data()
{
    QTest::addColumn<QJsonObject>("view");
    QTest::addColumn<QColor>("base");
    QTest::addColumn<QColor>("text");
    const QColor white(Qt::white);
    const QColor black(Qt::black);
    const auto row = [&](const char* name, const QJsonObject& view, const QColor& base, const QColor& text) {
        QTest::newRow(name) << view << base << text;
    };
    row("equal scales", plotView(-10, 10, -10, 10), white, black);
    row("unequal scales", independentPlotView(-10, 10, -4, 4), white, black);
    row("origin outside", plotView(6, 26, -10, 10), white, black);
    row("first quadrant", plotView(4, 14, 3, 13), white, black);
    row("dark colors", plotView(-10, 10, -10, 10), QColor(30, 32, 34), QColor(225, 225, 220));
}

void TestPlotsUi::plots_draw_polar_grids()
{
    QFETCH(QJsonObject, view);
    QFETCH(QColor, base);
    QFETCH(QColor, text);
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QPalette palette = plots.palette();
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::Text, text);
    plots.setPalette(palette);
    plots.setEvaluator(&evaluator, 'r');
    view.insert(QStringLiteral("grid"), QStringLiteral("polar"));
    const auto show = [&](QJsonObject polarGrid) {
        polarGrid.insert(QStringLiteral("radialSpacing"), QStringLiteral("custom"));
        polarGrid.insert(QStringLiteral("radialStep"), 2.5);
        polarGrid.insert(QStringLiteral("angularSpacing"), QStringLiteral("custom"));
        polarGrid.insert(QStringLiteral("angularStepNumerator"), 1);
        polarGrid.insert(QStringLiteral("angularStepDenominator"), 16);
        view.insert(QStringLiteral("polarGrid"), polarGrid);
        plots.restoreState({}, view);
    };
    show({});
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const double pi = std::acos(-1.0);
    // The shares of circles and rays that the image shows, and of the lines
    // halfway between them.
    const auto shares = [&](const QImage& image, double radiusOffset, double angleOffset) {
        double circles = 0;
        double rays = 0;
        int circleCount = 0;
        int rayCount = 0;
        for (int k = 1; k <= 12; ++k) {
            const double radius = 2.5 * (k + radiusOffset);
            const double share = plotImageGridShare(canvas, image, [&](double t) {
                return QPointF(radius * std::cos(2 * pi * t), radius * std::sin(2 * pi * t));
            });
            circles += qMax(0.0, share);
            circleCount += share >= 0;
        }
        for (int k = 0; k < 16; ++k) {
            const double angle = 2 * pi * (k + angleOffset) / 16;
            const double share = plotImageGridShare(canvas, image, [&](double t) {
                return QPointF(30 * t * std::cos(angle), 30 * t * std::sin(angle));
            });
            rays += qMax(0.0, share);
            rayCount += share >= 0;
        }
        return std::pair(circles / qMax(1, circleCount), rays / qMax(1, rayCount));
    };
    const QJsonObject noLabels{{QStringLiteral("radialLabels"), false}, {QStringLiteral("angularLabels"), false}};
    const auto with = [&](std::initializer_list<const char*> hidden) {
        QJsonObject object = noLabels;
        for (const char* key : hidden)
            object.insert(QLatin1String(key), false);
        return object;
    };
    // At the size of the screen, and with twice as many pixels.
    for (const double scale : {1.0, 2.0}) {
        const auto image = [&]() {
            QImage result(canvas->size() * scale, QImage::Format_ARGB32_Premultiplied);
            result.setDevicePixelRatio(scale);
            canvas->render(&result);
            return result;
        };
        show(with({}));
        auto on = shares(image(), 0, 0);
        QVERIFY2(on.first > 0.97 && on.second > 0.97, qPrintable(QStringLiteral("%1 %2").arg(on.first).arg(on.second)));
        const auto between = shares(image(), 0.5, 0.5);
        QVERIFY2(between.first < 0.45 && between.second < 0.45,
                 qPrintable(QStringLiteral("%1 %2").arg(between.first).arg(between.second)));
        // Circles and rays hide on their own. The axes stay.
        show(with({"circles"}));
        on = shares(image(), 0, 0);
        QVERIFY(on.first < 0.45 && on.second > 0.97);
        show(with({"rays"}));
        on = shares(image(), 0, 0);
        QVERIFY(on.first > 0.97 && on.second < 0.5);
    }
    show(with({}));
    const QImage lines = canvas->grab().toImage();
    // Labels show and hide on their own too.
    const auto labelTexts = [&](bool angular) {
        QStringList result;
        const PlotPolarGrid grid(canvas->polarGridSettings(), canvas->view(), canvas->graphRect());
        for (const PlotPolarLabels::Label& label :
             PlotPolarLabels::place(grid, canvas->polarGridSettings(), 'r', canvas->font(), canvas)) {
            if (label.angular == angular)
                result.append(label.text);
        }
        return result;
    };
    show({});
    const QImage all = canvas->grab().toImage();
    QVERIFY(all != lines);
    QVERIFY(!labelTexts(true).isEmpty() && !labelTexts(false).isEmpty());
    show({{QStringLiteral("radialLabels"), false}});
    const QImage angles = canvas->grab().toImage();
    QVERIFY(angles != all && angles != lines);
    QVERIFY(!labelTexts(true).isEmpty() && labelTexts(false).isEmpty());
    show({{QStringLiteral("angularLabels"), false}});
    const QImage distances = canvas->grab().toImage();
    QVERIFY(distances != all && distances != lines && distances != angles);
    // Labels show only with their lines.
    show({{QStringLiteral("circles"), false}});
    QVERIFY(!labelTexts(true).isEmpty() && labelTexts(false).isEmpty());
    show({{QStringLiteral("rays"), false}});
    QVERIFY(labelTexts(true).isEmpty() && !labelTexts(false).isEmpty());
    show({{QStringLiteral("angularLabels"), false}});
    // Nothing else of the chart changes outside of the graph.
    const QRect graph = canvas->graphRect().adjusted(-1, -1, 1, 1).toAlignedRect();
    const auto withoutGraph = [&](QImage image) {
        QPainter painter(&image);
        painter.fillRect(graph, Qt::black);
        return image;
    };
    chooseGrid(plots, Settings::PlotsGridNone);
    QCOMPARE(withoutGraph(canvas->grab().toImage()), withoutGraph(all));
}

void TestPlotsUi::plots_draw_polar_grids_in_contrast_data()
{
    QTest::addColumn<QColor>("base");
    QTest::addColumn<QColor>("text");
    const auto row = [](const char* name, const char* base, const char* text) {
        QTest::newRow(name) << QColor(QLatin1String(base)) << QColor(QLatin1String(text));
    };
    row("white", "#ffffff", "#000000");
    row("light", "#dcdddc", "#1f2328");
    row("light with little contrast", "#fdf6e3", "#586e75");
    row("dark", "#383b44", "#abb2bf");
    row("darker", "#16181c", "#e6e6e6");
    row("black", "#000000", "#ffffff");
    row("in color", "#002b36", "#93a1a1");
}

void TestPlotsUi::plots_draw_polar_grids_in_contrast()
{
    QFETCH(QColor, base);
    QFETCH(QColor, text);
    MainWindowStateGuard guard;
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QPalette palette = plots.palette();
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::Text, text);
    plots.setPalette(palette);
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    // The colors in the graph away from the axes, and how many pixels have
    // each one.
    const auto colors = [&](const char* polarGrid) {
        QJsonObject view = plotView(-10, 10, -10, 10);
        view.insert(QStringLiteral("grid"), QStringLiteral("polar"));
        view.insert(QStringLiteral("polarGrid"), QJsonDocument::fromJson(polarGrid).object());
        plots.restoreState({}, view);
        QImage image(canvas->size() * 2, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(2);
        canvas->render(&image);
        const QRectF graph = canvas->graphRect().adjusted(3, 3, -3, -3);
        const QPointF origin = plotPixel(canvas, 0, 0);
        QHash<QRgb, int> counts;
        for (double y = graph.top(); y < graph.bottom(); y += 0.5) {
            for (double x = graph.left(); x < graph.right(); x += 0.5) {
                if (qAbs(x - origin.x()) > 3 && qAbs(y - origin.y()) > 3)
                    ++counts[image.pixel(qFloor(2 * x), qFloor(2 * y))];
            }
        }
        counts.remove(base.rgb());
        return counts;
    };
    // The lines have one color in most of their pixels, the same for
    // circles and rays.
    const auto lineContrast = [&](const char* polarGrid) {
        const QHash<QRgb, int> counts = colors(polarGrid);
        const auto most = std::max_element(counts.cbegin(), counts.cend());
        return colorContrast(QColor(most.key()), base);
    };
    const double circles = lineContrast(R"({"rays": false, "radialLabels": false, "angularLabels": false})");
    const double rays = lineContrast(R"({"circles": false, "radialLabels": false, "angularLabels": false,
                                         "angularSpacing": "custom", "angularStep": 0.15})");
    QVERIFY2(circles > 1.5 && circles < 2.2, qPrintable(QString::number(circles)));
    QVERIFY2(qAbs(rays - circles) < 0.05, qPrintable(QString::number(rays)));
    // The labels stand out from them, and less than those of the axes. They
    // show only with their lines, which have less contrast.
    double labels = 1;
    const QHash<QRgb, int> labelColors = colors("{}");
    for (auto it = labelColors.cbegin(); it != labelColors.cend(); ++it)
        labels = qMax(labels, colorContrast(QColor(it.key()), base));
    const double ticks = colorContrast(text, base);
    QVERIFY2(labels >= qMin(4.0, ticks - 0.2) && labels > 1.8 * circles, qPrintable(QString::number(labels)));
    QVERIFY(labels <= ticks + 0.01);
    if (ticks > 6)
        QVERIFY(labels < ticks);
    // Curves and the axes stand out more than the lines.
    for (int style = 0; style < 4; ++style)
        QVERIFY(colorContrast(PlotCanvas::curvePen(style, canvas->palette()).color(), base) > 1.4 * circles);
    const QImage image = canvas->grab().toImage();
    const QPointF axis = plotPixel(canvas, 0, 5.3);
    QVERIFY(colorContrast(image.pixelColor(qFloor(axis.x() * image.devicePixelRatio()),
                                           qFloor(axis.y() * image.devicePixelRatio())), base) > 1.3 * circles);
}

void TestPlotsUi::plots_lay_out_polar_grids_only_after_changes()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState({}, independentPlotView(-10, 10, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto layout = [&](double ratio = 1) -> const void* {
        QImage image(canvas->size() * ratio, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        canvas->render(&image);
        return canvas->m_polarGridLayout.get();
    };
    QVERIFY(!layout());
    chooseGrid(plots, Settings::PlotsGridPolar);
    const void* current = layout();
    QVERIFY(current);
    // Painting again, also with other curves or colors, reuses it.
    const auto kept = [&]() { return layout() == current; };
    QVERIFY(kept());
    canvas->setCurves({{0, {{-5, 0}, {5, 5}}}}, -1);
    QVERIFY(kept());
    QPalette palette = plots.palette();
    palette.setColor(QPalette::Base, Qt::black);
    palette.setColor(QPalette::Text, Qt::white);
    plots.setPalette(palette);
    QVERIFY(kept());
    // The new colors show, so nothing old is drawn.
    QImage dark(canvas->size(), QImage::Format_ARGB32_Premultiplied);
    canvas->render(&dark);
    QCOMPARE(dark.pixelColor(canvas->graphRect().center().toPoint() + QPoint(17, 9)).lightness() < 100, true);
    // Whatever it depends on makes a new one.
    const auto renewed = [&](double ratio = 1) {
        const void* next = layout(ratio);
        const bool changed = next && next != current;
        current = next;
        return changed && layout(ratio) == current;
    };
    canvas->setRange({-9, 11, -10, 10});
    QVERIFY(renewed());
    canvas->setAngleUnit('d');
    QVERIFY(renewed());
    PlotPolarGridSettings settings = canvas->polarGridSettings();
    settings.rays = false;
    canvas->setPolarGridSettings(settings);
    QVERIFY(renewed());
    // Without handling events, since painting on the screen would make more
    // of them.
    canvas->resize(canvas->size() + QSize(10, 20));
    QVERIFY(renewed());
    QVERIFY(renewed(2));
    QVERIFY(renewed(1));
    QFont font = canvas->font();
    font.setPointSizeF(font.pointSizeF() + 3);
    canvas->setFont(font);
    QVERIFY(renewed());
    guard.settings->setRadixCharacter(',');
    QVERIFY(renewed());
    // There is only one, and none without a polar grid.
    canvas->setScales({PlotScale::Log10, PlotScale::Linear});
    QVERIFY(!layout());
    canvas->setScales({});
    QVERIFY(layout());
    chooseGrid(plots, Settings::PlotsGridCartesian);
    QVERIFY(!layout());
}

void TestPlotsUi::plots_label_polar_grids_in_pi()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QJsonObject view = plotView(-10, 10, -10, 10);
    view.insert(QStringLiteral("grid"), QStringLiteral("polar"));
    plots.restoreState({}, view);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const auto type = [&](const QString& text) {
        withAxesDialog(plots, [&](QDialog* dialog) {
            dialog->findChild<QComboBox*>(QStringLiteral("plotRadialSpacing"))->setCurrentIndex(1);
            dialog->findChild<QLineEdit*>(QStringLiteral("plotRadialStep"))->setText(text);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
    };
    const auto labels = [](const PlotCanvas* shown) {
        const PlotPolarGridSettings& settings = shown->polarGridSettings();
        return PlotPolarLabels::distanceLabels(PlotPolarGrid(settings, shown->view(), shown->graphRect()), settings).mid(0, 3);
    };
    const QStringList expected{QStringLiteral("2π/3"), QStringLiteral("4π/3"), QStringLiteral("2π")};
    type(QStringLiteral("2π/3"));
    QCOMPARE(labels(canvas), expected);
    // In every angle unit, since distances are no angles.
    for (const char unit : {'d', 'g', 't', 'v', 'r'}) {
        plots.setEvaluator(&evaluator, unit);
        QCOMPARE(labels(canvas), expected);
    }
    // The calculation comes back with a saved view.
    PlotsWidget restored(nullptr);
    restored.resize(690, 640);
    restored.restoreState({}, QJsonDocument::fromJson(QJsonDocument(plots.viewState()).toJson()).object());
    restored.setEvaluator(&evaluator, 'r');
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QCOMPARE(labels(restored.findChild<PlotCanvas*>()), expected);
    // A decimal stays one, however close it is.
    type(QStringLiteral("2.0943951023931953"));
    QCOMPARE(labels(canvas).constFirst(), QStringLiteral("2.09"));
    // Views saved without the calculation show its number.
    QJsonObject old = plots.viewState();
    old.insert(QStringLiteral("polarGrid"), QJsonObject{{QStringLiteral("radialSpacing"), QStringLiteral("custom")},
                                                        {QStringLiteral("radialStep"), std::acos(-1.0)}});
    plots.restoreState({}, old);
    QCOMPARE(labels(canvas), QStringList({QStringLiteral("3.14"), QStringLiteral("6.28"), QStringLiteral("9.42")}));
}

void TestPlotsUi::plots_suspend_polar_grids_on_logarithmic_axes()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QJsonObject view = independentPlotView(0.5, 20, 0.5, 20);
    const QJsonObject polarGrid{{QStringLiteral("radialSpacing"), QStringLiteral("custom")},
                                {QStringLiteral("radialStep"), 3.0}};
    view.insert(QStringLiteral("grid"), QStringLiteral("polar"));
    view.insert(QStringLiteral("polarGrid"), polarGrid);
    plots.restoreState(plotRows({QStringLiteral("r = 5")}), view);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(canvas && message && input);
    const QString reason = QStringLiteral("Polar grid requires linear axes.");
    const auto gridToolTip = [&]() {
        QString toolTip;
        withAxesDialog(plots, [&](QDialog* dialog) {
            auto* grid = dialog->findChild<QComboBox*>(QStringLiteral("plotGrid"));
            QCOMPARE(grid->accessibleDescription(), grid->toolTip());
            toolTip = grid->toolTip();
        });
        return toolTip;
    };
    QVERIFY(message->text().isEmpty() && gridToolTip().isEmpty());
    for (const PlotScales& scales : {PlotScales{PlotScale::Log10, PlotScale::Linear},
                                     PlotScales{PlotScale::Linear, PlotScale::Log10},
                                     PlotScales{PlotScale::Log10, PlotScale::Log10}}) {
        canvas->setScales(scales);
        QVERIFY(canvas->polarGridSuspended());
        QCOMPARE(message->text(), reason);
        QCOMPARE(gridToolTip(), reason);
        // The choice and its settings stay, and no other grid shows.
        QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridPolar));
        QCOMPARE(plots.viewState().value(QStringLiteral("grid")).toString(), QStringLiteral("polar"));
        QCOMPARE(plots.viewState().value(QStringLiteral("polarGrid")).toObject(), polarGrid);
        QVERIFY(canvas->scales() == scales);
        // Polar curves still draw where the scales show them.
        QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 3, 4), samplingWaitMs);
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        const QImage suspended = canvas->grab().toImage();
        canvas->setGrid(Settings::PlotsGridNone);
        QCOMPARE(canvas->grab().toImage(), suspended);
        canvas->setGrid(Settings::PlotsGridPolar);
        // With another grid, there is nothing to explain.
        chooseGrid(plots, Settings::PlotsGridCartesian);
        QVERIFY(message->text().isEmpty() && gridToolTip().isEmpty());
        chooseGrid(plots, Settings::PlotsGridPolar);
        QCOMPARE(message->text(), reason);
        // The grid comes back with linear axes.
        canvas->setScales({});
        QVERIFY(!canvas->polarGridSuspended());
        QVERIFY(message->text().isEmpty() && gridToolTip().isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(plotHasCurveNear(canvas, 3, 4), samplingWaitMs);
        QCOMPARE(canvas->polarGridSettings().radialStep, 3.0);
        QVERIFY(plotImageGridShare(canvas, canvas->grab().toImage(), [](double t) {
            return QPointF(9 * std::cos(t), 9 * std::sin(t));
        }) > 0.9);
    }
    // The message of an expression comes first.
    canvas->setScales({PlotScale::Log10, PlotScale::Linear});
    input->setText(QStringLiteral("sin("));
    QTRY_VERIFY(!message->text().isEmpty() && message->text() != reason);
    input->setText(QStringLiteral("r = 5"));
    QTRY_COMPARE(message->text(), reason);
    // A saved view is suspended from the start.
    plots.restoreState({}, plots.viewState());
    QCOMPARE(message->text(), reason);
    QCOMPARE(canvas->polarGridSettings().radialStep, 3.0);
}

void TestPlotsUi::plots_keep_polar_grids_after_relaunch()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    PlotPolarGridSettings settings;
    settings.radialSpacing = PlotPolarGridSettings::Spacing::Custom;
    settings.radialStep = 1.0 / 3;
    settings.radialStepText = QStringLiteral("1/3");
    settings.angularSpacing = PlotPolarGridSettings::Spacing::Custom;
    settings.angularStep = PlotTurn::fraction(5, 18);
    settings.rays = false;
    settings.angularLabels = false;
    {
        MainWindow window(false);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.newPlotTab();
        auto* plots = window.findChild<PlotsWidget*>();
        QVERIFY(plots);
        // The default is no grid, and nothing about one is saved.
        QVERIFY(!plots->viewState().contains(QStringLiteral("grid")));
        QVERIFY(!plots->viewState().contains(QStringLiteral("polarGrid")));
        chooseGrid(window, Settings::PlotsGridPolar);
        QCOMPARE(window.findChild<ResultDisplay*>()->session()->plot().view, plots->viewState());
        QJsonObject view = plots->viewState();
        view.insert(QStringLiteral("polarGrid"), settings.toJson());
        plots->restoreState({}, view);
        emit plots->viewChanged();
        window.persistSessionAndSettingsForShutdown();
    }
    guard.settings->load();
    MainWindow restored;
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    QTRY_VERIFY(restored.findChild<PlotsWidget*>());
    auto* canvas = restored.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    QTRY_COMPARE(int(canvas->grid()), int(Settings::PlotsGridPolar));
    QVERIFY(canvas->polarGridSettings() == settings);
    // The settings stay through a grid change and a tab close.
    chooseGrid(restored, Settings::PlotsGridCartesian);
    restored.closeCurrentSession();
    restored.restoreClosedSessionTab();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* page = restored.findChild<PlotsWidget*>();
    QVERIFY(page);
    canvas = page->findChild<PlotCanvas*>();
    QVERIFY(canvas);
    QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridCartesian));
    QVERIFY(canvas->polarGridSettings() == settings);
}

void TestPlotsUi::plots_restore_polar_grids_safely()
{
    MainWindowStateGuard guard;
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    const PlotPolarGridSettings defaults;
    const auto restore = [&](const QByteArray& json) {
        plots.restoreState({}, QJsonDocument::fromJson(json).object());
        return int(canvas->grid());
    };
    // Views saved before there was a polar grid.
    QCOMPARE(restore("{}"), int(Settings::PlotsGridNone));
    QCOMPARE(restore(R"({"grid": "cartesian"})"), int(Settings::PlotsGridCartesian));
    QVERIFY(canvas->polarGridSettings() == defaults);
    QCOMPARE(plots.viewState(), QJsonObject({{QStringLiteral("grid"), QStringLiteral("cartesian")}}));
    // Names are no translations, numbers or other text.
    for (const char* name : {"\"Polar\"", "\"Polaire\"", "2", "true", "[\"polar\"]", "\"hexagonal\""})
        QCOMPARE(restore(QByteArray("{\"grid\": ") + name + "}"), int(Settings::PlotsGridNone));
    QCOMPARE(restore(R"({"grid": "polar"})"), int(Settings::PlotsGridPolar));
    // Wrong settings of the grid become the defaults, and the grid stays.
    for (const char* settings : {"1", "\"custom\"", "[]", "null", "{\"radialSpacing\": \"custom\", \"radialStep\": -1}",
                                 "{\"angularSpacing\": \"custom\", \"angularStep\": 7}"}) {
        QCOMPARE(restore(QByteArray("{\"grid\": \"polar\", \"polarGrid\": ") + settings + "}"),
                 int(Settings::PlotsGridPolar));
        QVERIFY(canvas->polarGridSettings() == defaults);
    }
    // Settings also restore without the grid, and the next view replaces
    // them all.
    QCOMPARE(restore(R"({"polarGrid": {"radialStep": 4, "circles": false}})"), int(Settings::PlotsGridNone));
    QCOMPARE(canvas->polarGridSettings().radialStep, 4.0);
    QVERIFY(!canvas->polarGridSettings().circles);
    QCOMPARE(restore(R"({"grid": "polar"})"), int(Settings::PlotsGridPolar));
    QVERIFY(canvas->polarGridSettings() == defaults);
}

void TestPlotsUi::plots_edit_polar_grids_in_the_axes_dialog()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    QJsonObject saved = plotView(-7, 9, -6, 8);
    saved.insert(QStringLiteral("grid"), QStringLiteral("polar"));
    plots.restoreState(plotRows({QStringLiteral("x^2")}), saved);
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    using Spacing = PlotPolarGridSettings::Spacing;
    struct Fields {
        explicit Fields(QDialog* dialog)
            : radialSpacing(dialog->findChild<QComboBox*>(QStringLiteral("plotRadialSpacing")))
            , radialStep(dialog->findChild<QLineEdit*>(QStringLiteral("plotRadialStep")))
            , angularSpacing(dialog->findChild<QComboBox*>(QStringLiteral("plotAngularSpacing")))
            , angularStep(dialog->findChild<QLineEdit*>(QStringLiteral("plotAngularStep")))
            , error(dialog->findChild<QLabel*>(QStringLiteral("plotRangeError")))
            , buttons(dialog->findChild<QDialogButtonBox*>())
        {
            for (const char* name : {"plotRadialCircles", "plotAngularRays", "plotRadialLabels", "plotAngularLabels"})
                flags.append(dialog->findChild<QCheckBox*>(QLatin1String(name)));
        }
        bool complete() const
        {
            return radialSpacing && radialStep && angularSpacing && angularStep && error && buttons
                && !flags.contains(nullptr);
        }
        void click(QDialogButtonBox::StandardButton button) const { buttons->button(button)->click(); }
        static void choose(QComboBox* field, Spacing spacing) { field->setCurrentIndex(field->findData(int(spacing))); }

        QComboBox* radialSpacing;
        QLineEdit* radialStep;
        QComboBox* angularSpacing;
        QLineEdit* angularStep;
        QList<QCheckBox*> flags;
        QLabel* error;
        QDialogButtonBox* buttons;
    };
    const PlotRange view = canvas->view();
    const PlotPolarGridSettings defaults;

    // The fields start with the defaults, and each step needs its own custom
    // spacing.
    bool checked = false;
    withAxesDialog(plots, [&](QDialog* dialog) {
        const Fields fields(dialog);
        QVERIFY(fields.complete());
        QVERIFY(dialog->findChild<QGroupBox*>(QStringLiteral("plotPolarGridFields"))->title()
                == QLatin1String("Polar Grid"));
        QCOMPARE(fields.radialSpacing->currentText(), QStringLiteral("Automatic"));
        QCOMPARE(fields.radialSpacing->itemText(1), QStringLiteral("Custom"));
        QCOMPARE(fields.angularSpacing->currentText(), QStringLiteral("Automatic"));
        QVERIFY(!fields.radialStep->isEnabled() && !fields.angularStep->isEnabled());
        QCOMPARE(fields.radialStep->text(), QStringLiteral("1"));
        QCOMPARE(fields.angularStep->text(), QStringLiteral("π/6"));
        QStringList names;
        for (const QCheckBox* flag : fields.flags) {
            QVERIFY(flag->isChecked());
            names.append(flag->text());
        }
        QCOMPARE(names, QStringList({QStringLiteral("Radial circles"), QStringLiteral("Angular rays"),
                                     QStringLiteral("Radial labels"), QStringLiteral("Angular labels")}));
        Fields::choose(fields.radialSpacing, Spacing::Custom);
        QVERIFY(fields.radialStep->isEnabled() && !fields.angularStep->isEnabled());
        Fields::choose(fields.angularSpacing, Spacing::Custom);
        QVERIFY(fields.angularStep->isEnabled());
        Fields::choose(fields.radialSpacing, Spacing::Automatic);
        QVERIFY(!fields.radialStep->isEnabled());
        // Every field has a name for screen readers, and Tab visits them in
        // order.
        for (const QWidget* field : QList<QWidget*>{fields.radialSpacing, fields.radialStep, fields.angularSpacing,
                                                    fields.angularStep}) {
            QVERIFY(!field->accessibleName().isEmpty());
        }
        QVERIFY(!fields.radialStep->toolTip().isEmpty() && !fields.angularStep->toolTip().isEmpty());
        QStringList order;
        const QWidget* const start = dialog->findChild<QWidget*>(QStringLiteral("plotYMax"));
        for (const QWidget* next = start->nextInFocusChain(); next != start; next = next->nextInFocusChain()) {
            if (next->objectName().startsWith(QLatin1String("plot")) && next->focusPolicy() != Qt::NoFocus
                && next->window() == dialog)
                order.append(next->objectName());
        }
        QCOMPARE(order.takeFirst(), QStringLiteral("plotGrid"));
        QCOMPARE(order.mid(0, 8), QStringList({QStringLiteral("plotRadialSpacing"), QStringLiteral("plotRadialStep"),
                                               QStringLiteral("plotAngularSpacing"), QStringLiteral("plotAngularStep"),
                                               QStringLiteral("plotRadialCircles"), QStringLiteral("plotAngularRays"),
                                               QStringLiteral("plotRadialLabels"), QStringLiteral("plotAngularLabels")}));
        // Labels go with their lines.
        for (const int lines : {0, 1}) {
            QCheckBox* labels = fields.flags.at(lines + 2);
            fields.flags.at(lines)->setChecked(false);
            QVERIFY(!labels->isEnabled() && labels->isChecked());
            fields.flags.at(lines)->setChecked(true);
            QVERIFY(labels->isEnabled());
        }
        fields.flags.at(0)->setChecked(false);
        QVERIFY(!fields.flags.at(2)->isEnabled());
        checked = true;
        fields.click(QDialogButtonBox::Cancel);
    });
    QVERIFY(checked);
    QVERIFY(canvas->polarGridSettings() == defaults);

    // Labels of hidden lines stay off when the dialog opens again, as after a
    // relaunch.
    PlotPolarGridSettings hidden;
    hidden.circles = false;
    hidden.rays = false;
    QJsonObject withoutLines = plots.viewState();
    withoutLines.insert(QStringLiteral("polarGrid"), hidden.toJson());
    PlotsWidget relaunched(nullptr);
    relaunched.resize(690, 640);
    relaunched.restoreState(plotRows({QStringLiteral("x^2")}), withoutLines);
    relaunched.setEvaluator(&evaluator, 'r');
    relaunched.show();
    QVERIFY(QTest::qWaitForWindowExposed(&relaunched));
    checked = false;
    withAxesDialog(relaunched, [&](QDialog* dialog) {
        const Fields fields(dialog);
        QVERIFY(!fields.flags.at(0)->isChecked() && !fields.flags.at(1)->isChecked());
        QVERIFY(!fields.flags.at(2)->isEnabled() && !fields.flags.at(3)->isEnabled());
        QVERIFY(fields.flags.at(2)->isChecked() && fields.flags.at(3)->isChecked());
        fields.click(QDialogButtonBox::RestoreDefaults);
        QVERIFY(fields.flags.at(2)->isEnabled() && fields.flags.at(3)->isEnabled());
        checked = true;
    });
    QVERIFY(checked);
    QVERIFY(relaunched.findChild<PlotCanvas*>()->polarGridSettings() == hidden);
    relaunched.hide();

    // The fields of the grid leave the view as it is. Focus changes can
    // rebuild the list of curves, so the samples show that nothing sampled
    // them again.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const quint32 pass = plots.m_samplingPass;
    QCOMPARE(canvas->m_curves.size(), 1);
    const QPointF* samples = canvas->m_curves.first().samples.constData();
    QSignalSpy changes(&plots, &PlotsWidget::viewChanged);
    withAxesDialog(plots, [&](QDialog* dialog) {
        const Fields fields(dialog);
        Fields::choose(fields.radialSpacing, Spacing::Custom);
        fields.radialStep->setText(QStringLiteral("1/3"));
        Fields::choose(fields.angularSpacing, Spacing::Custom);
        fields.angularStep->setText(QStringLiteral("π/8"));
        fields.flags.at(1)->setChecked(false);
        fields.flags.at(2)->setChecked(false);
        // The plot shows every change at once, and OK changes nothing more.
        const PlotPolarGridSettings shown = canvas->polarGridSettings();
        QVERIFY(shown.radialSpacing == Spacing::Custom && shown.angularSpacing == Spacing::Custom);
        QCOMPARE(shown.radialStep, 1.0 / 3);
        QVERIFY(!shown.rays && !shown.radialLabels);
        const qsizetype changesBefore = changes.size();
        fields.click(QDialogButtonBox::Ok);
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
        QCOMPARE(changes.size(), changesBefore);
    });
    QVERIFY(canvas->view() == view);
    QCOMPARE(plots.m_samplingPass, pass);
    QCOMPARE(canvas->m_curves.size(), 1);
    QVERIFY(canvas->m_curves.first().samples.constData() == samples);
    PlotPolarGridSettings settings = canvas->polarGridSettings();
    QVERIFY(settings.radialSpacing == Spacing::Custom && settings.angularSpacing == Spacing::Custom);
    QCOMPARE(settings.radialStep, 1.0 / 3);
    QVERIFY(settings.angularStep == PlotTurn::fraction(1, 16));
    QVERIFY(settings.circles && !settings.rays && !settings.radialLabels && settings.angularLabels);
    QVERIFY(PlotPolarGridSettings::fromJson(plots.viewState().value(QStringLiteral("polarGrid")).toObject()) == settings);

    // The dialog shows what it applied. Accepting it again changes nothing.
    changes.clear();
    withAxesDialog(plots, [&](QDialog* dialog) {
        const Fields fields(dialog);
        QCOMPARE(fields.radialStep->text(), QStringLiteral("1/3"));
        QCOMPARE(fields.angularStep->text(), QStringLiteral("π/8"));
        QVERIFY(!fields.flags.at(1)->isChecked());
        fields.click(QDialogButtonBox::Ok);
    });
    QCOMPARE(changes.size(), 0);
    QVERIFY(canvas->polarGridSettings() == settings);

    // Switching grids keeps the settings.
    for (const auto choice : {Settings::PlotsGridCartesian, Settings::PlotsGridNone, Settings::PlotsGridPolar}) {
        chooseGrid(plots, choice);
        QVERIFY(canvas->polarGridSettings() == settings);
    }

    // Steps that cannot be used give an error and keep the dialog open.
    const QStringList wrong{QStringLiteral("0"), QStringLiteral("-2"), QStringLiteral("1/0"), QStringLiteral("i"),
                            QStringLiteral("1e400"), QStringLiteral("1e-400"), QString(), QStringLiteral("sin("),
                            QStringLiteral("x"), QStringLiteral("a = 2"), QStringLiteral("1 < 2"), QStringLiteral("2[m]"),
                            QStringLiteral("(1; 2)")};
    for (const QString& text : wrong) {
        for (const bool radial : {true, false}) {
            bool refused = false;
            withAxesDialog(plots, [&](QDialog* dialog) {
                const Fields fields(dialog);
                QLineEdit* field = radial ? fields.radialStep : fields.angularStep;
                field->setText(text);
                fields.click(QDialogButtonBox::Ok);
                QVERIFY(dialog->isVisible() && fields.error->isVisible());
                QVERIFY2(fields.error->text().startsWith(radial ? QStringLiteral("The radial step")
                                                                : QStringLiteral("The angular step")),
                         qPrintable(fields.error->text()));
                QVERIFY(dialog->focusWidget() == field);
                refused = true;
            });
            QVERIFY2(refused, qPrintable(text));
            QVERIFY(canvas->polarGridSettings() == settings);
        }
    }
    // An angle past a full turn is too large, and a full turn is not.
    withAxesDialog(plots, [&](QDialog* dialog) {
        const Fields fields(dialog);
        fields.angularStep->setText(QStringLiteral("2π + 0.001"));
        fields.click(QDialogButtonBox::Ok);
        QVERIFY(dialog->isVisible());
        QVERIFY(fields.error->text().contains(QStringLiteral("2π")));
        fields.angularStep->setText(QStringLiteral("2π"));
        fields.click(QDialogButtonBox::Ok);
    });
    QVERIFY(canvas->polarGridSettings().angularStep == PlotTurn::fraction(1, 1));
    // Very large and small steps are fine.
    for (const auto& [text, value] : {std::pair("1e12", 1e12), std::pair("1e-12", 1e-12), std::pair("π", std::acos(-1.0)),
                                      std::pair("1e300", 1e300), std::pair("sqrt(2)", std::sqrt(2.0))}) {
        withAxesDialog(plots, [&, text = text](QDialog* dialog) {
            const Fields fields(dialog);
            fields.radialStep->setText(QString::fromUtf8(text));
            fields.click(QDialogButtonBox::Ok);
        });
        QCOMPARE(canvas->polarGridSettings().radialStep, value);
    }
    // With automatic spacing, a wrong step does not matter, and the last
    // good one stays.
    settings = canvas->polarGridSettings();
    withAxesDialog(plots, [&](QDialog* dialog) {
        const Fields fields(dialog);
        fields.radialStep->setText(QStringLiteral("-1"));
        Fields::choose(fields.radialSpacing, Spacing::Automatic);
        fields.click(QDialogButtonBox::Ok);
        QCOMPARE(dialog->result(), int(QDialog::Accepted));
    });
    QVERIFY(canvas->polarGridSettings().radialSpacing == Spacing::Automatic);
    QCOMPARE(canvas->polarGridSettings().radialStep, settings.radialStep);

    // The defaults show at once, and stay only with OK.
    settings = canvas->polarGridSettings();
    for (const auto button : {QDialogButtonBox::Cancel, QDialogButtonBox::Ok}) {
        withAxesDialog(plots, [&](QDialog* dialog) {
            const Fields fields(dialog);
            fields.click(QDialogButtonBox::RestoreDefaults);
            QCOMPARE(fields.angularStep->text(), QStringLiteral("π/6"));
            QVERIFY(!fields.angularStep->isEnabled());
            QVERIFY(canvas->polarGridSettings() == defaults);
            QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridNone));
            fields.click(button);
        });
        const bool accepted = button == QDialogButtonBox::Ok;
        QVERIFY(canvas->polarGridSettings() == (accepted ? defaults : settings));
        QCOMPARE(int(canvas->grid()), int(accepted ? Settings::PlotsGridNone : Settings::PlotsGridPolar));
    }
}

void TestPlotsUi::plots_show_axes_and_grid_changes_at_once()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("x")}), independentPlotView(1, 9, 1, 9));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* message = plots.findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && message);
    bool done = false;
    withAxesDialog(plots, [&](QDialog* dialog) {
        const auto choose = [&](const char* name, int value) {
            auto* field = dialog->findChild<QComboBox*>(QLatin1String(name));
            field->setCurrentIndex(field->findData(value));
        };
        const auto type = [&](const char* name, const char* text) {
            auto* input = dialog->findChild<QDoubleSpinBox*>(QLatin1String(name))->findChild<QLineEdit*>();
            input->setFocus();
            input->selectAll();
            QTest::keyClicks(input, QLatin1String(text));
        };
        auto* grid = dialog->findChild<QComboBox*>(QStringLiteral("plotGrid"));
        auto* error = dialog->findChild<QLabel*>(QStringLiteral("plotRangeError"));
        auto* polarFields = dialog->findChild<QGroupBox*>(QStringLiteral("plotPolarGridFields"));
        // The fields of the axes and of the grid each have a group, and the
        // polar grid is a part of the grid.
        auto* axesGroup = dialog->findChild<QGroupBox*>(QStringLiteral("plotAxesGroup"));
        auto* gridGroup = dialog->findChild<QGroupBox*>(QStringLiteral("plotGridGroup"));
        QVERIFY(axesGroup && gridGroup);
        QCOMPARE(axesGroup->title(), QStringLiteral("Axes"));
        QCOMPARE(gridGroup->title(), QStringLiteral("Grid"));
        for (const char* name : {"plotXScale", "plotYScale", "plotXMin", "plotXMax", "plotYMin", "plotYMax"})
            QVERIFY(axesGroup->isAncestorOf(dialog->findChild<QWidget*>(QLatin1String(name))));
        QVERIFY(gridGroup->isAncestorOf(grid) && gridGroup->isAncestorOf(polarFields));
        QCOMPARE(grid->accessibleName(), QStringLiteral("Grid"));
        QVERIFY(axesGroup->geometry().bottom() < gridGroup->geometry().top());
        // The settings of the polar grid show only with it.
        QVERIFY(polarFields->isHidden());
        choose("plotGrid", int(Settings::PlotsGridCartesian));
        QVERIFY(polarFields->isHidden());
        choose("plotGrid", int(Settings::PlotsGridPolar));
        QVERIFY(polarFields->isVisible());
        const int tall = dialog->height();
        choose("plotGrid", int(Settings::PlotsGridNone));
        QVERIFY(polarFields->isHidden() && dialog->height() < tall);
        // A larger dialog keeps the fields together, and only the bounds
        // grow.
        choose("plotGrid", int(Settings::PlotsGridPolar));
        const auto positions = [&]() {
            QList<QRect> rects;
            for (const char* name : {"plotXScale", "plotYScale", "plotGrid", "plotRadialSpacing"})
                rects.append(dialog->findChild<QWidget*>(QLatin1String(name))->geometry());
            return rects;
        };
        const QList<QRect> compact = positions();
        const int boundsWidth = dialog->findChild<QWidget*>(QStringLiteral("plotXMin"))->width();
        dialog->resize(dialog->size() * 1.6);
        QTRY_VERIFY(dialog->findChild<QWidget*>(QStringLiteral("plotXMin"))->width() > boundsWidth);
        QCOMPARE(positions(), compact);
        dialog->adjustSize();

        // Bounds apply with each key, without leaving the field. Others leave
        // the view as it is and say nothing until OK.
        type("plotXMax", "25");
        QVERIFY((canvas->range() == PlotRange{1, 25, 1, 9}));
        QVERIFY(plotHasCurveNear(canvas, 5, 5) || QTest::qWaitFor([&]() { return plotHasCurveNear(canvas, 5, 5); }, defaultWaitMs));
        type("plotXMax", "-");
        QVERIFY((canvas->range() == PlotRange{1, 25, 1, 9}));
        type("plotXMax", "-3");
        QVERIFY((canvas->range() == PlotRange{1, 25, 1, 9}));
        QVERIFY(error->isHidden());
        // The other axis and the grid still apply.
        type("plotYMin", "4");
        QVERIFY((canvas->range() == PlotRange{1, 25, 4, 9}));
        choose("plotGrid", int(Settings::PlotsGridPolar));
        QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridPolar));
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"))->setValue(20);
        QVERIFY((canvas->range() == PlotRange{1, 20, 4, 9}));
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"))->stepUp();
        QCOMPARE(canvas->range().xMax, dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMax"))->value());
        QVERIFY(canvas->range().xMax > 20);

        // So do the scales, with their note on the polar grid.
        choose("plotYScale", int(PlotScale::Log10));
        QVERIFY((canvas->scales() == PlotScales{PlotScale::Linear, PlotScale::Log10}));
        QVERIFY(!message->text().isEmpty());
        QCOMPARE(grid->toolTip(), message->text());
        choose("plotYScale", int(PlotScale::Linear));
        QVERIFY(canvas->scales() == PlotScales{});
        QVERIFY(message->text().isEmpty() && grid->toolTip().isEmpty());

        // The parts of the polar grid apply on their own. A wrong step keeps
        // the last good one.
        auto* step = dialog->findChild<QLineEdit*>(QStringLiteral("plotRadialStep"));
        dialog->findChild<QComboBox*>(QStringLiteral("plotRadialSpacing"))->setCurrentIndex(1);
        step->setText(QStringLiteral("5/2"));
        QCOMPARE(canvas->polarGridSettings().radialStep, 2.5);
        step->setText(QStringLiteral("-5"));
        dialog->findChild<QCheckBox*>(QStringLiteral("plotAngularRays"))->setChecked(false);
        QCOMPARE(canvas->polarGridSettings().radialStep, 2.5);
        QVERIFY(!canvas->polarGridSettings().rays);
        done = true;
    });
    QVERIFY(done);
    QVERIFY((canvas->range() == PlotRange{1, 9, 1, 9}));

    // With equal axes, the fields of the other axis follow the view, until
    // someone edits them.
    plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"))->setChecked(true);
    done = false;
    withAxesDialog(plots, [&](QDialog* dialog) {
        const auto field = [&](const char* name) { return dialog->findChild<QDoubleSpinBox*>(QLatin1String(name)); };
        for (const double bound : {30.0, 12.0}) {
            field("plotXMin")->setValue(-bound);
            field("plotXMax")->setValue(bound);
            const PlotRange range = canvas->range();
            QCOMPARE(range.xMin, -bound);
            QCOMPARE(range.xMax, bound);
            QVERIFY(hasEqualAxes(*canvas));
            QCOMPARE(field("plotYMin")->value(), range.yMin);
            QCOMPARE(field("plotYMax")->value(), range.yMax);
        }
        field("plotYMax")->setValue(80);
        QCOMPARE(field("plotXMax")->value(), 12.0);
        QVERIFY(canvas->range().yMax >= 80 && hasEqualAxes(*canvas));
        done = true;
    });
    QVERIFY(done);
}

void TestPlotsUi::plots_revert_axes_and_grid_changes_data()
{
    QTest::addColumn<bool>("equal");
    QTest::addColumn<bool>("escape");
    QTest::newRow("equal axes, Cancel") << true << false;
    QTest::newRow("equal axes, Escape") << true << true;
    QTest::newRow("independent axes, Cancel") << false << false;
    QTest::newRow("independent axes, Escape") << false << true;
}

void TestPlotsUi::plots_revert_axes_and_grid_changes()
{
    QFETCH(bool, equal);
    QFETCH(bool, escape);
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    // Equal axes follow the size of the plots. A child keeps the size that
    // the test gives it, while a Wayland compositor can resize a window.
    QWidget host;
    host.resize(900, 800);
    PlotsWidget plots(&host);
    plots.resize(690, 640);
    QJsonObject saved = equal ? plotView(-3.7, 9.1, -5, 8.3) : independentPlotView(-3.7, 9.1, -5, 8.3);
    saved.insert(QStringLiteral("grid"), QStringLiteral("cartesian"));
    saved.insert(QStringLiteral("polarGrid"), QJsonObject{{QStringLiteral("radialSpacing"), QStringLiteral("custom")},
                                                          {QStringLiteral("radialStep"), 3.0}});
    plots.restoreState(plotRows({QStringLiteral("x^2")}), saved);
    plots.setEvaluator(&evaluator, 'r');
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* equalAxes = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(canvas && equalAxes);
    scrollPlot(canvas, plotPixel(canvas, 1.3, 2.1), 70);
    plots.resize(660, 700);
    QCoreApplication::processEvents();
    const PlotRange view = canvas->view();
    const QRectF graph = canvas->graphRect();
    const QJsonObject state = plots.viewState();
    const PlotPolarGridSettings polarGrid = canvas->polarGridSettings();
    // The view that a window of another size shows.
    const auto resized = [&]() {
        const QSize size = plots.size();
        plots.resize(800, 520);
        QCoreApplication::processEvents();
        const PlotRange other = canvas->view();
        plots.resize(size);
        QCoreApplication::processEvents();
        return other;
    };
    const PlotRange other = resized();
    QVERIFY(canvas->view() == view);

    QSignalSpy changes(&plots, &PlotsWidget::viewChanged);
    QJsonObject lastSaved = state;
    connect(&plots, &PlotsWidget::viewChanged, &plots, [&]() { lastSaved = plots.viewState(); });
    using Edit = std::function<void(QDialog*)>;
    const auto index = [](const char* name, int choice) {
        return Edit([name, choice](QDialog* dialog) {
            dialog->findChild<QComboBox*>(QLatin1String(name))->setCurrentIndex(choice);
        });
    };
    const QList<Edit> edits{
        [](QDialog* dialog) { dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"))->setValue(-40); },
        [](QDialog* dialog) { dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotYMax"))->stepUp(); },
        index("plotXScale", 1),
        index("plotYScale", 1),
        index("plotGrid", 0),
        index("plotGrid", 2),
        index("plotRadialSpacing", 0),
        [](QDialog* dialog) { dialog->findChild<QLineEdit*>(QStringLiteral("plotRadialStep"))->setText(QStringLiteral("4")); },
        index("plotAngularSpacing", 1),
        [](QDialog* dialog) { dialog->findChild<QCheckBox*>(QStringLiteral("plotRadialCircles"))->click(); },
        [](QDialog* dialog) {
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::RestoreDefaults)->click();
        }};
    const auto cancel = [&](const QList<Edit>& some, bool changesEach) {
        bool changed = false;
        withAxesDialog(plots, [&](QDialog* dialog) {
            for (const Edit& edit : some) {
                const QJsonObject before = plots.viewState();
                edit(dialog);
                QVERIFY(!changesEach || plots.viewState() != before);
            }
            changed = true;
            if (escape)
                QTest::keyClick(dialog, Qt::Key_Escape);
            else
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
            QCOMPARE(dialog->result(), int(QDialog::Rejected));
        });
        QVERIFY(changed);
        QVERIFY(canvas->view() == view);
        QVERIFY(canvas->scales() == PlotScales{});
        QCOMPARE(canvas->graphRect(), graph);
        QCOMPARE(int(canvas->grid()), int(Settings::PlotsGridCartesian));
        QVERIFY(canvas->polarGridSettings() == polarGrid);
        QCOMPARE(plots.viewState(), state);
        // What was saved last is the same.
        QCOMPARE(lastSaved, state);
        QVERIFY(equalAxes->isEnabled());
        QCOMPARE(equalAxes->isChecked(), equal);
    };
    for (const Edit& edit : edits) {
        changes.clear();
        cancel({edit}, true);
        QVERIFY(!changes.isEmpty());
    }
    cancel(edits, false);
    // Equal axes keep their scale through the next resize as well.
    QVERIFY(resized() == other);
    QVERIFY(canvas->view() == view);
    // Without changes, nothing happens.
    changes.clear();
    cancel({}, false);
    QVERIFY(changes.isEmpty());
}

void TestPlotsUi::plots_keep_a_fitted_view_when_axes_changes_are_canceled()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("(x-3)^2+(y+2)^2=25")}), plotView(-8, 8, -8, 8));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(canvas && fit);
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(plots.m_viewFitted, samplingWaitMs);
    const PlotRange fitted = canvas->view();
    withAxesDialog(plots, [&](QDialog* dialog) {
        dialog->findChild<QDoubleSpinBox*>(QStringLiteral("plotXMin"))->setValue(-40);
        QVERIFY(!plots.m_viewFitted);
    });
    QVERIFY(canvas->view() == fitted);
    QVERIFY(plots.m_viewFitted);
}

void TestPlotsUi::plots_follow_the_angle_unit_in_polar_grids()
{
    MainWindowStateGuard guard;
    guard.settings->setRadixCharacter('.');
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.setEvaluator(&evaluator, 'd');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    QVERIFY(canvas);
    chooseGrid(plots, Settings::PlotsGridPolar);
    const auto angularStep = [](QDialog* dialog) { return dialog->findChild<QLineEdit*>(QStringLiteral("plotAngularStep")); };
    // An eighth of a right angle, typed in degrees.
    withAxesDialog(plots, [&](QDialog* dialog) {
        auto* spacing = dialog->findChild<QComboBox*>(QStringLiteral("plotAngularSpacing"));
        spacing->setCurrentIndex(1);
        QVERIFY(angularStep(dialog)->toolTip().contains(QStringLiteral("degrees")));
        angularStep(dialog)->setText(QStringLiteral("11.25"));
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
    const PlotTurn step = canvas->polarGridSettings().angularStep;
    QVERIFY(step == PlotTurn::fraction(1, 32));
    const QList<std::pair<char, QString>> units{{'r', QStringLiteral("π/16")}, {'d', QStringLiteral("11.25")},
                                                {'g', QStringLiteral("12.5")}, {'t', QStringLiteral("1/32")},
                                                {'v', QStringLiteral("1/32")}};
    QImage lines;
    QHash<char, QImage> labels;
    for (int round = 0; round < 3; ++round) {
        for (const auto& [unit, text] : units) {
            plots.setEvaluator(&evaluator, unit);
            // The same angle in another unit. Accepting it changes nothing.
            withAxesDialog(plots, [&, text = text](QDialog* dialog) {
                QCOMPARE(angularStep(dialog)->text(), text);
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            QVERIFY(canvas->polarGridSettings().angularStep == step);
            // The labels change, and the lines do not.
            const QImage withLabels = canvas->grab().toImage();
            if (labels.contains(unit))
                QCOMPARE(withLabels, labels.value(unit));
            labels.insert(unit, withLabels);
            PlotPolarGridSettings settings = canvas->polarGridSettings();
            const PlotPolarGridSettings before = settings;
            settings.angularLabels = false;
            canvas->setPolarGridSettings(settings);
            const QImage image = canvas->grab().toImage();
            if (lines.isNull())
                lines = image;
            QCOMPARE(image, lines);
            canvas->setPolarGridSettings(before);
        }
    }
    QVERIFY(labels.value('r') != labels.value('d') && labels.value('d') != labels.value('g')
            && labels.value('g') != labels.value('t') && labels.value('r') != labels.value('t'));
    QCOMPARE(labels.value('t'), labels.value('v'));
}

void TestPlotsUi::plots_navigate_polar_grids()
{
    MainWindowStateGuard guard;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    PlotsWidget plots(nullptr);
    plots.resize(690, 640);
    plots.restoreState(plotRows({QStringLiteral("r = 2")}), plotView(-10, 10, -10, 10));
    plots.setEvaluator(&evaluator, 'r');
    plots.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    auto* canvas = plots.findChild<PlotCanvas*>();
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    auto* reset = plots.findChild<QPushButton*>(QStringLiteral("plotResetView"));
    QVERIFY(canvas && fit && reset);
    PlotPolarGridSettings settings;
    settings.radialSpacing = PlotPolarGridSettings::Spacing::Custom;
    settings.radialStep = 1.5;
    canvas->setPolarGridSettings(settings);

    // Fit Curves and Reset View lead to the same views with every grid.
    QList<PlotRange> fitted;
    QList<PlotRange> defaults;
    for (const auto choice : {Settings::PlotsGridNone, Settings::PlotsGridCartesian, Settings::PlotsGridPolar}) {
        chooseGrid(plots, choice);
        QTRY_VERIFY(fit->isEnabled());
        fit->click();
        QTRY_VERIFY(canvas->view().height() < 6);
        QTRY_VERIFY(fit->isEnabled());
        fitted.append(canvas->view());
        reset->click();
        defaults.append(canvas->view());
        QCOMPARE(int(canvas->grid()), int(choice));
        QVERIFY(canvas->polarGridSettings() == settings);
    }
    for (int k = 1; k < 3; ++k)
        QVERIFY(fitted.at(k) == fitted.first() && defaults.at(k) == defaults.first());

    // The grid stays around the origin while the view moves.
    const auto circleShows = [&](double radius) {
        return plotImageGridShare(canvas, canvas->grab().toImage(), [radius](double t) {
            return QPointF(radius * std::cos(6.2831853 * t), radius * std::sin(6.2831853 * t));
        }) > 0.9;
    };
    QVERIFY(circleShows(4.5) && circleShows(9));
    for (const int key : {Qt::Key_Left, Qt::Key_Down, Qt::Key_Left, Qt::Key_Plus, Qt::Key_Up, Qt::Key_Minus, Qt::Key_Minus}) {
        QTest::keyClick(canvas, static_cast<Qt::Key>(key));
        QVERIFY(circleShows(4.5) && circleShows(9));
    }
    const QPointF pointer = plotPixel(canvas, 3, 2);
    scrollPlot(canvas, pointer, 240);
    const QPointF after = plotPixel(canvas, 3, 2);
    QVERIFY(QLineF(after, pointer).length() < 1);
    QVERIFY(circleShows(4.5));
    plots.resize(500, 760);
    QCoreApplication::processEvents();
    QVERIFY(circleShows(4.5));
    QVERIFY(hasEqualAxes(*canvas));
    auto* equal = plots.findChild<QPushButton*>(QStringLiteral("plotEqualAxes"));
    QVERIFY(equal->isChecked());
    // Choosing the grid leaves 1:1 as it is, on or off.
    for (const bool enabled : {false, true}) {
        equal->setChecked(enabled);
        for (const auto choice : {Settings::PlotsGridNone, Settings::PlotsGridPolar}) {
            chooseGrid(plots, choice);
            QCOMPARE(equal->isChecked(), enabled);
        }
    }
    QVERIFY(canvas->polarGridSettings() == settings);
}

namespace {

struct TracePlot : PlotsWidget {
    TracePlot(const QStringList& expressions, char angle = AngleMode::Radian,
              const PlotRange& range = {-4, 4, -4, 4}, const PlotScales& scales = {})
        : PlotsWidget(nullptr)
        , canvas(findChild<PlotCanvas*>())
        , toggle(findChild<QPushButton*>(QStringLiteral("plotTrace")))
    {
        calculator.initializeBuiltInVariables();
        QJsonArray rows;
        for (const QString& expression : expressions) {
            QJsonObject row{{QStringLiteral("expression"), expression}};
            if (PlotEquation::parse(expression, calculator).polarRegion())
                row.insert(QStringLiteral("polarRegion"), true);
            rows.append(row);
        }
        restoreState(rows, QJsonObject{{QStringLiteral("equalAxes"), false}});
        setEvaluator(&calculator, angle);
        resize(820, 630);
        show();
        // Without this, a test could pass in a view that it did not ask for.
        QVERIFY(canvas->setAxes(scales, range));
    }

    void mouse(QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons held)
    {
        QMouseEvent event(type, point, canvas->mapToGlobal(point), button, held, Qt::NoModifier);
        QApplication::sendEvent(canvas, &event);
    }

    void click(double x, double y)
    {
        const QPointF point = plotPixel(canvas, x, y);
        mouse(QEvent::MouseButtonPress, point, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, point, Qt::LeftButton, Qt::NoButton);
    }

    // Clicks until the trace is as expected. A click gives up after a few
    // milliseconds, so a busy machine can miss one. QTRY_VERIFY would click
    // again after a hit, and fail if it missed that time.
    bool clickUntil(double x, double y, const std::function<bool()>& reached, int timeoutMs = defaultWaitMs)
    {
        return QTest::qWaitFor([&] { click(x, y); return reached(); }, timeoutMs);
    }

    void hover(double x, double y)
    {
        mouse(QEvent::MouseMove, plotPixel(canvas, x, y), Qt::NoButton, Qt::NoButton);
    }

    Evaluator calculator;
    PlotCanvas* canvas;
    QPushButton* toggle;
};

// Where rows meet each other, and not just an axis.
QVector<PlotIntersections::Point> betweenCurves(QVector<PlotIntersections::Point> points)
{
    points.removeIf([](const auto& point) {
        return std::count_if(point.members.cbegin(), point.members.cend(),
            [](const auto& member) { return member.id >= 0; }) < 2;
    });
    return points;
}

bool anyOffAxes(const QVector<PlotIntersections::Point>& points)
{
    return std::any_of(points.cbegin(), points.cend(), [](const auto& point) {
        return std::none_of(point.members.cbegin(), point.members.cend(),
            [](const auto& member) { return member.id < 0; });
    });
}

} // namespace

void TestPlotsUi::plots_restricted_trace_intersections_and_fit()
{
    TracePlot plots({QStringLiteral("(t; t^2); -4 <= t <= 4 and 1 < t^2 <= 9"),
                     QStringLiteral("y = 4"), QStringLiteral("y = 1")}, AngleMode::Radian, {-4, 4, -1, 11});
    auto* canvas = plots.canvas;
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plots.toggle->isEnabled());
    plots.toggle->setChecked(true);
    plots.click(-1.5, 2.25);
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
    QVERIFY(std::abs(*canvas->m_tracePoint->parameter + 1.5) < 1e-4);
    for (int i = 0; i < 80; ++i) {
        QTest::keyClick(canvas, Qt::Key_Right);
        QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
        QVERIFY(*canvas->m_tracePoint->parameter < -1);
    }
    QVERIFY(*canvas->m_tracePoint->parameter > -1.02);
    plots.toggle->setChecked(false);

    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    QVERIFY(intersections);
    intersections->setChecked(true);
    QTRY_VERIFY(!plots.m_intersectionSearch);
    const auto found = betweenCurves(plots.canvas->m_intersections);
    QCOMPARE(found.size(), 2);
    for (const auto& point : found) {
        QVERIFY(std::abs(std::abs(point.coordinates.x()) - 2) < 1e-7);
        QVERIFY(std::abs(point.coordinates.y() - 4) < 1e-7);
    }

    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QVERIFY(fit);
    plots.restoreState(plotRows({QStringLiteral("(t; t^2); -5 <= t <= 5 and t^2 = 4")}),
                       independentPlotView(-6, 6, -2, 10));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QTRY_VERIFY(fit->isEnabled());
    QVERIFY(plotHasCurveNear(canvas, -2, 4));
    QVERIFY(plotHasCurveNear(canvas, 2, 4));
    QVERIFY(!plotHasCurveNear(canvas, 0, 4));
    plots.toggle->setChecked(true);
    plots.click(2, 4);
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
    QCOMPARE(*canvas->m_tracePoint->parameter, 2.0);
    plots.toggle->setChecked(false);
    fit->click();
    QTRY_VERIFY(!plots.m_fit);
    const PlotRange fitted = canvas->view();
    QVERIFY(fitted.xMin < -2 && fitted.xMax > 2 && fitted.width() < 5);
    QVERIFY(fitted.yMin < 4 && fitted.yMax > 4 && fitted.height() < 3);

    plots.restoreState(plotRows({QStringLiteral("(cos(t); sin(t)); sin(t) = 0")}),
                       independentPlotView(-2, 2, -2, 2));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plotHasCurveNear(canvas, -1, 0));
    QVERIFY(plotHasCurveNear(canvas, 1, 0));
    QVERIFY(!plotHasCurveNear(canvas, 0.5, 0));
    QVERIFY(plotImagePenPixels(canvas, canvas->grab().toImage()) > 16);
}

void TestPlotsUi::plots_restricted_endpoints_and_persistence()
{
    const QString expression = QStringLiteral("(t; t^2); -4 <= t <= 4 and (-3 < t <= -2 or 2 <= t < 3)");
    TracePlot plots({expression}, AngleMode::Radian, {-4, 4, -1, 11});
    auto* canvas = plots.canvas;
    auto* swatch = plots.findChild<QToolButton*>(QStringLiteral("plotCurveColor"));
    QVERIFY(swatch);
    auto* menu = swatch->menu();
    QVERIFY(menu);
    auto* start = menu->findChild<QAction*>(QStringLiteral("plotStartPoint"));
    auto* end = menu->findChild<QAction*>(QStringLiteral("plotEndPoint"));
    auto* arrows = menu->findChild<QAction*>(QStringLiteral("plotDirectionArrows"));
    QVERIFY(start && end && arrows);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    emit menu->aboutToShow();
    QVERIFY(!start->isChecked() && !end->isChecked());
    QCOMPARE(canvas->m_curves.size(), 1);
    QVERIFY(canvas->m_curves.first().componentStarts.isEmpty());
    QVERIFY(canvas->m_curves.first().componentEnds.isEmpty());

    const QColor pen = PlotCanvas::curvePen(0, canvas->palette()).color();
    const QColor base = canvas->palette().color(QPalette::Base);
    QCOMPARE(canvas->m_curves.first().samples.count(QPointF(0, 0)), 0);
    QVERIFY(!plotHasCurveNear(canvas, 0, 0));
    const auto markers = [&](PlotCanvas* target, const QImage& image) {
        return colorsMatch(plotImageColorAt(target, image, -3, 9), base)
            && colorsMatch(plotImageColorAt(target, image, -2, 4), pen)
            && colorsMatch(plotImageColorAt(target, image, 2, 4), pen)
            && colorsMatch(plotImageColorAt(target, image, 3, 9), base);
    };
    start->trigger();
    end->trigger();
    QTRY_VERIFY(markers(canvas, canvas->grab().toImage()));
    const int pixels = plotImagePenPixels(canvas, canvas->grab().toImage());
    arrows->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(plotImagePenPixels(canvas, canvas->grab().toImage()) > pixels + 30, samplingWaitMs);
    QVERIFY(!plotHasCurveNear(canvas, 0, 4));

    TracePlot restored({});
    restored.restoreState(plots.expressions(), plots.viewState());
    QTRY_VERIFY_WITH_TIMEOUT(!restored.samplingPending(), samplingWaitMs);
    QCOMPARE(restored.expressions(), plots.expressions());
    QCOMPARE(restored.canvas->m_curves.size(), 1);
    QImage dense(restored.canvas->size() * 2, QImage::Format_ARGB32_Premultiplied);
    dense.setDevicePixelRatio(2);
    dense.fill(Qt::transparent);
    restored.canvas->render(&dense);
    QVERIFY(markers(restored.canvas, dense));
    QVERIFY(restored.canvas->m_curves.first().directionArrows);
}

void TestPlotsUi::plots_restricted_outside_the_default_turn()
{
    const QString expression = QStringLiteral("(t; t); (10 < t <= 11) or (20 < t <= 22) or t = 26");
    const QStringList rows{expression, QStringLiteral("y = 11"), QStringLiteral("y = 20"), QStringLiteral("y = 26")};
    TracePlot plots(rows, AngleMode::Radian, {8, 28, 8, 28});
    auto* canvas = plots.canvas;
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plotHasCurveNear(canvas, 10.5, 10.5));
    QVERIFY(plotHasCurveNear(canvas, 21, 21));
    QVERIFY(!plotHasCurveNear(canvas, 16, 16));
    plots.toggle->setChecked(true);
    plots.click(10.5, 10.5);
    for (int i = 0; i < 80; ++i)
        QTest::keyClick(canvas, Qt::Key_Right);
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
    QVERIFY(*canvas->m_tracePoint->parameter <= 11 && *canvas->m_tracePoint->parameter > 10.9);
    plots.click(21, 21);
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
    QVERIFY(std::abs(*canvas->m_tracePoint->parameter - 21) < 1e-4);
    plots.toggle->setChecked(false);

    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    QVERIFY(intersections);
    intersections->setChecked(true);
    QTRY_VERIFY(!plots.m_intersectionSearch);
    QCOMPARE(canvas->m_intersections.size(), 2);
    for (const auto& point : std::as_const(canvas->m_intersections))
        QVERIFY(point.coordinates == QPointF(11, 11) || point.coordinates == QPointF(26, 26));

    plots.restoreState(plotRows({expression}), independentPlotView(-2, 2, -2, 2));
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QTRY_VERIFY(fit && fit->isEnabled());
    fit->click();
    QTRY_VERIFY_WITH_TIMEOUT(!plots.m_fit && !plots.samplingPending(), samplingWaitMs);
    const auto fitted = canvas->range();
    QVERIFY(fitted.xMin < 10 && fitted.xMax > 26 && fitted.width() < 19);
    QVERIFY(fitted.yMin < 10 && fitted.yMax > 26 && fitted.height() < 19);
}

void TestPlotsUi::plots_restricted_empty_and_unresolved()
{
    TracePlot plots({QStringLiteral("(t; t); -5 <= t <= -2 and 2 <= t <= 5")});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.m_expressions.first().error, QStringLiteral("The condition includes no points in the parameter interval."));
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    input->setText(QStringLiteral("(t; t); 0 <= t <= 2 and gamma(t) > 0"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.m_expressions.first().error, QStringLiteral("The condition could not be resolved in the parameter interval."));
    input->setText(QStringLiteral("(t; t); 0 <= t <= 2 and (t < 1 or gamma(t) > 0)"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.m_expressions.first().note, QStringLiteral("Some parts of the condition could not be resolved."));
    QVERIFY(plotHasCurveNear(plots.canvas, 0.5, 0.5));
    QVERIFY(!plotHasCurveNear(plots.canvas, 1.5, 1.5));
}

void TestPlotsUi::plots_cancel_restricted_sampling()
{
    TracePlot plots({QStringLiteral("(t; t^2); -1 <= t <= 1 and sin(1e14*t) > 0")},
                    AngleMode::Radian, {-2, 2, -2, 2});
    const quint32 generation = plots.m_samplingPass;
    plots.sampleNextBatch();
    auto* input = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    QVERIFY(input);
    input->setText(QStringLiteral("(cos(t); sin(t)); sin(t) > 0.5"));
    plots.canvas->setRange({-1.2, 1.2, -1.2, 1.2});
    QVERIFY(plots.m_samplingPass > generation);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    QVERIFY(plotHasCurveNear(plots.canvas, 0, 1));
    QVERIFY(!plotHasCurveNear(plots.canvas, 0, 0));
    const auto& points = plots.canvas->m_curves.first().samples;
    for (const QPointF& point : points) {
        if (std::isfinite(point.y())) {
            QVERIFY(point.y() >= 0.5 - 1e-12);
            QVERIFY(std::abs(std::hypot(point.x(), point.y()) - 1) < 1e-12);
        }
    }
}

void TestPlotsUi::plots_polar_regions_find_thin_boundaries()
{
    TracePlot plots({QStringLiteral("1 < r < 1.000000000001")});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    const auto& annulus = plots.canvas->m_curves.first();
    QVERIFY(annulus.samples.isEmpty());
    QVERIFY(!annulus.dashedSamples.isEmpty());
    QList<double> radii;
    for (const QPointF& point : annulus.dashedSamples) {
        if (point.y() == 0 && point.x() > 0) {
            if (radii.isEmpty() || std::abs(radii.last() - point.x()) > 1e-14)
                radii.append(point.x());
        }
    }
    std::sort(radii.begin(), radii.end());
    QCOMPARE(radii.size(), 2);
    QVERIFY(std::abs(radii.first() - 1) < 1e-14);
    QVERIFY(std::abs(radii.last() - 1.000000000001) < 1e-14);

    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r < 2 and 1 < θ < 1.000001"));
    plots.canvas->setRange({-2.4, 2.4, -2.4, 2.4});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    const auto& band = plots.canvas->m_curves.first().dashedSamples;
    const double x = std::cos(1.0);
    const double lower = x * std::tan(1.0);
    const double upper = x * std::tan(1.000001);
    bool crossesLower = false;
    bool crossesUpper = false;
    for (qsizetype i = 1; i < band.size(); ++i) {
        const QPointF a = band.at(i - 1);
        const QPointF b = band.at(i);
        if ((a.x() < x && b.x() > x) || (a.x() > x && b.x() < x)) {
            const double y = a.y() + (x - a.x()) / (b.x() - a.x()) * (b.y() - a.y());
            crossesLower |= std::abs(y - lower) < (upper - lower) / 4;
            crossesUpper |= std::abs(y - upper) < (upper - lower) / 4;
        }
    }
    QVERIFY(crossesLower && crossesUpper);

    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(
        QStringLiteral("r <= 2 and (θ >= 7*pi/4 or θ <= pi/4)"));
    plots.canvas->setRange({-3, 3, -3, 3});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    const auto& sector = plots.canvas->m_curves.first();
    const auto awayFromCut = [](const QPointF& point) {
        return !(point.x() > 0.25 && point.x() < 1.9 && std::abs(point.y()) < 1e-7);
    };
    QVERIFY(std::all_of(sector.samples.cbegin(), sector.samples.cend(), awayFromCut));
    QVERIFY(std::all_of(sector.dashedSamples.cbegin(), sector.dashedSamples.cend(), awayFromCut));
    QVERIFY(sector.dashedSamples.contains(QPointF(0, 0)));

    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("1 < r < 3"));
    plots.canvas->setRange({-4, 4, -4, 4});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    const auto& filled = plots.canvas->m_curves.first();
    double area = 0;
    for (const QRectF& rect : filled.areas)
        area += rect.width() * rect.height();
    for (const QPolygonF& polygon : filled.polygons) {
        double twiceArea = 0;
        for (qsizetype i = 0; i < polygon.size(); ++i) {
            const QPointF a = polygon.at(i);
            const QPointF b = polygon.at((i + 1) % polygon.size());
            twiceArea += a.x() * b.y() - b.x() * a.y();
        }
        area += std::abs(twiceArea) / 2;
    }
    QVERIFY(std::abs(area - 8 * std::acos(-1.0)) < 0.03);
}

void TestPlotsUi::plots_polar_regions_trace_and_intersect()
{
    TracePlot plots({QStringLiteral("r < 2 and θ <= 90"), QStringLiteral("y = 1")}, AngleMode::Degree);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    plots.toggle->setChecked(true);
    plots.click(1.3, 0);
    QVERIFY(plots.canvas->m_tracePoint);
    const auto trace = *plots.canvas->m_tracePoint;
    QVERIFY(trace.radius && trace.polarAngle);
    QCOMPARE(trace.coordinates.y(), 0.0);
    QCOMPARE(*trace.polarAngle, HNumber(0));
    QCOMPARE(trace.boundaryIncluded, std::optional(true));
    QVERIFY(plots.canvas->m_traceText.contains(QStringLiteral("0°")));
    plots.click(0, 0);
    QVERIFY(plots.canvas->m_tracePoint);
    QVERIFY(!plots.canvas->m_tracePoint->polarAngle);
    QCOMPARE(plots.canvas->m_tracePoint->coordinates, QPointF(0, 0));
    QCOMPARE(plots.canvas->m_tracePoint->boundaryIncluded, std::optional(false));
    plots.toggle->setChecked(false);

    plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"))->setChecked(true);
    QTRY_VERIFY(!plots.m_intersectionSearch);
    const auto intersections = betweenCurves(plots.canvas->m_intersections);
    QCOMPARE(intersections.size(), 2);
    bool foundCircle = false;
    bool foundRay = false;
    for (const auto& point : intersections) {
        QCOMPARE(point.coordinates.y(), 1.0);
        const auto member = std::find_if(point.members.cbegin(), point.members.cend(),
                                         [](const auto& item) { return item.id == 0; });
        QVERIFY(member != point.members.cend());
        if (std::abs(point.coordinates.x() - std::sqrt(3.0)) < 1e-10) {
            QCOMPARE(member->included, std::optional(false));
            foundCircle = true;
        } else if (std::abs(point.coordinates.x()) < 1e-10) {
            QCOMPARE(member->included, std::optional(true));
            foundRay = true;
        }
    }
    QVERIFY(foundCircle && foundRay);
}

void TestPlotsUi::plots_polar_region_trace_reference_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QPointF>("target");
    QTest::addColumn<QRectF>("viewport");
    QTest::addColumn<char>("angleMode");
    QTest::addColumn<bool>("included");
    const QRectF usual(-3.6, -3.4, 7.2, 6.8);
    const auto at = [&](const char* name, const char* text, const QPointF& point, bool included,
                        const QRectF& rect, char mode = AngleMode::Radian) {
        QTest::newRow(name) << QString::fromUtf8(text) << point << rect << mode << included;
    };
    at("closed disc", "r <= 2", {1.2, -1.6}, true, usual);
    at("open disc", "r < 2", {1.2, -1.6}, false, usual, AngleMode::Degree);
    at("disconnected", "r <= 1 or 2 < r < 3", {0.6, -0.8}, true, usual, AngleMode::Gradian);
    at("thin annulus", "1 < r < 1.001", {1.001, 0}, false, QRectF(0.99, -0.01, 0.02, 0.02), AngleMode::Turn);
    at("narrow sector", "r < 2 and 0 < θ < 0.001", {1, std::tan(0.001)}, false, QRectF(0.96, -0.01, 0.08, 0.02));
    at("junction", "r <= 2 and θ <= 0.25", {0, 2}, true, usual, AngleMode::Revolution);
    at("undefined at the cut", "r < 1/θ", {1.4, 0}, false, usual);
    at("away from the singularity", "r < 1/θ", {std::cos(0.7)/0.7, std::sin(0.7)/0.7}, false, usual);
}

void TestPlotsUi::plots_polar_region_trace_reference()
{
    QFETCH(QString, expression);
    QFETCH(QPointF, target);
    QFETCH(QRectF, viewport);
    QFETCH(char, angleMode);
    QFETCH(bool, included);
    TracePlot plots({expression}, angleMode, {viewport.left(), viewport.right(), viewport.top(), viewport.bottom()});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && plots.toggle->isEnabled(), samplingWaitMs);
    plots.toggle->setChecked(true);
    plots.click(target.x(), target.y());
    QVERIFY(plots.canvas->m_tracePoint);
    const auto& result = *plots.canvas->m_tracePoint;
    QVERIFY(result.radius && result.polarAngle);
    QCOMPARE(result.boundaryIncluded, std::optional(included));
    const double tolerance = qMin(3e-5, qMin(viewport.width(), viewport.height()) * 1e-3);
    QVERIFY(QLineF(target, result.coordinates).length() < tolerance);
    const double fullTurn = 2 * std::acos(-1.0);
    const double units = angleMode == AngleMode::Degree ? 360 : angleMode == AngleMode::Gradian ? 400
        : angleMode == AngleMode::Radian ? fullTurn : 1;
    const double r = PlotTrace::copyNumber(*result.radius).toDouble();
    const double angle = PlotTrace::copyNumber(*result.polarAngle).toDouble();
    const HNumber exactTurn = angleMode == AngleMode::Radian ? HMath::pi() * HNumber(2) : HNumber(int(units));
    QVERIFY(r >= 0 && *result.polarAngle >= HNumber(0) && *result.polarAngle < exactTurn);
    QVERIFY(qAbs(r - std::hypot(result.coordinates.x(), result.coordinates.y())) < 1e-12);
    const double t = angle * fullTurn / units;
    QVERIFY(QLineF(result.coordinates, QPointF(r * std::cos(t), r * std::sin(t))).length() < 1e-12);
    if (expression == QStringLiteral("r <= 2") || expression == QStringLiteral("r < 2")) {
        TracePlot cartesian({included ? QStringLiteral("x^2 + y^2 <= 4") : QStringLiteral("x^2 + y^2 < 4")});
        QTRY_VERIFY_WITH_TIMEOUT(!cartesian.samplingPending(), samplingWaitMs);
        cartesian.toggle->setChecked(true);
        cartesian.click(target.x(), target.y());
        QVERIFY(cartesian.canvas->m_tracePoint);
        QCOMPARE(cartesian.canvas->m_tracePoint->boundaryIncluded, result.boundaryIncluded);
        QVERIFY(QLineF(cartesian.canvas->m_tracePoint->coordinates, result.coordinates).length() < tolerance);
    }
}

void TestPlotsUi::plots_polar_region_intersections_keep_boundary_status()
{
    struct Crossing {
        QString region;
        QString curve;
        PlotRange view;
        QVector<QPointF> points;
        QVector<bool> included;
        bool undefined = false;
    };
    const PlotRange usual{-3.6, 3.6, -3.4, 3.4};
    const double height = 1.999;
    const double nearX = std::sqrt((2 - height) * (2 + height));
    const auto cases = {
        Crossing{QStringLiteral("r <= 2"), QStringLiteral("y = 2"), usual, {{0, 2}}, {true}},
        Crossing{QStringLiteral("θ < pi/4"), QStringLiteral("x = 1"), usual, {{1, 0}, {1, 1}}, {true, false}},
        Crossing{QStringLiteral("r < 1/θ"), QStringLiteral("x = 1"), {0.72, 1.29, -0.16, 0.19},
                 {{1, 0}}, {false}, true},
        Crossing{QStringLiteral("r <= 2"), QStringLiteral("y = 1.999"), {-0.28, 0.28, 1.991, 2.011},
                 {{-nearX, height}, {nearX, height}}, {true, true}},
    };
    for (const auto& test : cases) {
        TracePlot plots({test.region, test.curve}, AngleMode::Radian, test.view);
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"))->setChecked(true);
        QTRY_VERIFY(!plots.m_intersectionSearch);
        const auto found = betweenCurves(plots.canvas->m_intersections);
        QCOMPARE(found.size(), test.points.size());
        for (qsizetype i = 0; i < test.points.size(); ++i) {
            const auto marker = std::find_if(found.cbegin(), found.cend(), [&](const auto& item) {
                return QLineF(item.coordinates, test.points.at(i)).length() < 1e-8;
            });
            QVERIFY(marker != found.cend());
            const auto member = std::find_if(marker->members.cbegin(), marker->members.cend(),
                                             [](const auto& item) { return item.id == 0; });
            QVERIFY(member != marker->members.cend());
            QCOMPARE(member->included, std::optional(test.included.at(i)));
            QCOMPARE(member->undefinedBoundary, test.undefined);
        }
        QVERIFY(plots.m_intersectionMessage->text().isEmpty());
    }
}

void TestPlotsUi::plots_polar_regions_keep_saved_globals_and_appearance()
{
    MainWindowStateGuard guard;
    TracePlot plots({});
    plots.calculator.setVariable(QStringLiteral("r"), Quantity(3));
    plots.calculator.registerGlobalUserVariable(QStringLiteral("r"));
    plots.setEvaluator(&plots.calculator, AngleMode::Radian);
    QJsonObject legacy{{QStringLiteral("expression"), QStringLiteral("r <= 2")}};
    QJsonObject local = legacy;
    local.insert(QStringLiteral("polarRegion"), true);
    local.insert(QStringLiteral("color"), QStringLiteral("#67438b"));
    local.insert(QStringLiteral("fillOpacity"), 0.45);
    QJsonObject hidden = local;
    hidden.insert(QStringLiteral("expression"), QStringLiteral("r < 1"));
    hidden.insert(QStringLiteral("visible"), false);
    plots.restoreState(QJsonArray{legacy, local, hidden}, independentPlotView(-4, 4, -4, 4));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    const auto& curve = plots.canvas->m_curves.first();
    QCOMPARE(curve.style, 1);
    QCOMPARE(curve.color, QColor(QStringLiteral("#67438b")));
    QCOMPARE(curve.fillOpacity, 0.45);
    QCOMPARE(plots.calculator.getVariable(QStringLiteral("r")).value(), Quantity(3));
    const auto saved = plots.expressions();
    QVERIFY(!saved.at(0).toObject().contains(QStringLiteral("polarRegion")));
    QVERIFY(saved.at(1).toObject().value(QStringLiteral("polarRegion")).toBool());
    QVERIFY(!saved.at(2).toObject().value(QStringLiteral("visible")).toBool());
    plots.restoreState(saved, plots.viewState());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.expressions(), saved);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    QCOMPARE(plots.canvas->m_curves.first().style, 1);

    auto* legacyEdit = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    legacyEdit->selectAll();
    QTest::keyClicks(legacyEdit, QStringLiteral("r < 2"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 2);
    legacyEdit->undo();
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(legacyEdit->text(), QStringLiteral("r <= 2"));
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    legacyEdit->redo();
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 2);
    legacyEdit->undo();
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);

    plots.calculator.setAllowGlobalUserDefinitionsOverride(true);
    plots.calculator.unsetVariable(QStringLiteral("r"));
    plots.setEvaluator(&plots.calculator, AngleMode::Radian);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    QCOMPARE(plots.parseRow(plots.m_expressions.at(0)).kind, PlotEquation::Kind::Implicit);
    QVERIFY(!plots.m_expressions.at(0).error.isEmpty());
    QCOMPARE(plots.parseRow(plots.m_expressions.at(1)).kind, PlotEquation::Kind::PolarRegion);

    auto duplicated = plots.expressions();
    duplicated.append(duplicated.at(1));
    plots.restoreState(duplicated, plots.viewState());
    for (const QString& name : {QStringLiteral("r"), QStringLiteral("theta"), QStringLiteral("θ"),
                               QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("other")}) {
        plots.calculator.registerGlobalUserVariable(name);
        plots.calculator.setVariable(name, Quantity(1));
    }
    plots.setEvaluator(&plots.calculator, AngleMode::Degree);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.parseRow(plots.m_expressions.at(0)).kind, PlotEquation::Kind::Implicit);
    QVERIFY(plots.m_expressions.at(0).error.isEmpty());
    QCOMPARE(plots.parseRow(plots.m_expressions.last()).kind, PlotEquation::Kind::PolarRegion);
    QCOMPARE(plots.expressions(), duplicated);
    plots.setEvaluator(nullptr, AngleMode::Degree);
    QCOMPARE(plots.expressions(), duplicated);
    plots.setEvaluator(&plots.calculator, AngleMode::Degree);
    plots.calculator.setVariable(QStringLiteral("r"), Quantity(3));
    plots.calculator.setVariable(QStringLiteral("theta"), Quantity(90));
    plots.setEvaluator(&plots.calculator, AngleMode::Degree);
    QCOMPARE(plots.expressions(), duplicated);
    legacyEdit = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    legacyEdit->setText(QStringLiteral("x <= @r and y < @theta"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(!plots.expressions().first().toObject().contains(QStringLiteral("polarRegion")));
    QVERIFY(plots.m_expressions.first().error.isEmpty());
    legacyEdit->setText(QStringLiteral("r <= @r and θ <= @theta"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plots.expressions().first().toObject().value(QStringLiteral("polarRegion")).toBool());
    QVERIFY(plots.m_expressions.first().error.isEmpty());
}

void TestPlotsUi::plots_polar_regions_follow_high_frequency_boundaries()
{
    const double pi = std::acos(-1.0);
    const QString rose = QStringLiteral("r < abs(sin(100*theta))");
    TracePlot plots({rose}, AngleMode::Radian, {-2.4, 2.4, -2.4, 2.4});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QCOMPARE(plots.canvas->m_curves.size(), 1);
    QVERIFY2(plots.m_expressions.first().note.isEmpty(), qPrintable(plots.m_expressions.first().note));
    const auto covered = [&](double r, double theta) {
        const QPointF point(r * std::cos(theta), r * std::sin(theta));
        const auto& curve = plots.canvas->m_curves.first();
        return std::any_of(curve.areas.cbegin(), curve.areas.cend(),
                           [&](const QRectF& rect) { return rect.contains(point); })
            || std::any_of(curve.polygons.cbegin(), curve.polygons.cend(),
                           [&](const QPolygonF& polygon) { return polygon.containsPoint(point, Qt::WindingFill); });
    };
    for (int lobe = 0; lobe < 200; ++lobe) {
        QVERIFY(covered(0.9, (lobe + 0.5) * pi / 100));
        QVERIFY(!covered(0.9, lobe * pi / 100));
        QVERIFY(covered(0.035, (lobe + 0.5) * pi / 100));
        QVERIFY(!covered(0.035, lobe * pi / 100));
    }
    // The old Cartesian pass left this part of a near-origin lobe out.
    QVERIFY(covered(std::hypot(-0.025411764705882245, 0.019764705882352906),
                    std::atan2(0.019764705882352906, -0.025411764705882245)));

    plots.canvas->setRange({-0.085, 0.085, -0.078, 0.078});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY2(plots.m_expressions.first().note.isEmpty(), qPrintable(plots.m_expressions.first().note));
    for (int lobe = 0; lobe < 200; ++lobe) {
        QVERIFY(covered(0.065, (lobe + 0.5) * pi / 100));
        QVERIFY(!covered(0.065, lobe * pi / 100));
    }

    const auto interior = plots.canvas->m_curves.first().polygons;
    for (int step = 0; step < 6; ++step) {
        const double x = step * 0.04;
        plots.canvas->setRange({-2.4 + x, 2.4 + x, -2.4 - x, 2.4 - x});
        plots.sampleNextBatch();
    }
    auto* editor = plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"));
    editor->setText(QStringLiteral("r < 1/2"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(plots.canvas->m_curves.size() == 1 && plots.canvas->m_curves.first().polygons != interior);
    QVERIFY(covered(0.3, 1));
    QVERIFY(!covered(0.9, 1));
}

namespace {

// Waits for the curves without the pauses of QTRY_VERIFY between slices.
bool waitForCurves(const std::function<bool()>& pending)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (pending() && elapsed.elapsed() < samplingWaitMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return !pending();
}

}

void TestPlotsUi::plots_polar_regions_leave_unresolved_parts_open_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<int>("bound");
    QTest::addColumn<bool>("endless");
    const auto row = [](const char* expression, int bound, bool endless) {
        QTest::newRow(expression) << QString::fromUtf8(expression) << bound << endless;
    };
    row("r < abs(sin(1/θ))", 0, true);
    row("r <= abs(sin(1/θ))", 0, true);
    row("r < abs(cos(1/θ))", 1, true);
    row("r < abs(sin(10/θ))", 2, true);
    row("r < abs(sin(1/θ^2))", 3, true);
    row("r < abs(sin(1/(θ - pi)))", 4, true);
    row("r < 1/θ", 5, false);
    row("r < 1/(θ - pi)", 6, false);
    row("r < sqrt(cos(θ))", 7, false);
    row("r < abs(sin(100*θ))", 8, false);
    row("r < abs(sin(1000*θ))", 9, false);
    // The same bound in conditions that rays alone do not draw.
    row("r < abs(sin(1/θ)) and θ < pi", 10, true);
    row("0.2 < r < abs(sin(1/θ))", 11, true);
}

void TestPlotsUi::plots_polar_regions_leave_unresolved_parts_open()
{
    QFETCH(QString, expression);
    QFETCH(int, bound);
    QFETCH(bool, endless);
    const double pi = std::acos(-1.0);
    const auto holds = [&](double x, double y) {
        const double r = std::hypot(x, y);
        const double angle = std::atan2(y, x);
        const double t = angle < 0 ? angle + 2 * pi : angle;
        if (r == 0)
            return false;
        switch (bound) {
        case 0:
            return t != 0 && r < std::abs(std::sin(1 / t));
        case 1:
            return t != 0 && r < std::abs(std::cos(1 / t));
        case 2:
            return t != 0 && r < std::abs(std::sin(10 / t));
        case 3:
            return t != 0 && r < std::abs(std::sin(1 / (t * t)));
        case 4:
            return t != pi && r < std::abs(std::sin(1 / (t - pi)));
        case 5:
            return t != 0 && r < 1 / t;
        case 6:
            return t != pi && r < 1 / (t - pi);
        case 7:
            return std::cos(t) >= 0 && r < std::sqrt(std::cos(t));
        case 8:
            return r < std::abs(std::sin(100 * t));
        case 9:
            return r < std::abs(std::sin(1000 * t));
        case 10:
            return t != 0 && r < std::abs(std::sin(1 / t)) && t < pi;
        default:
            return t != 0 && r > 0.2 && r < std::abs(std::sin(1 / t));
        }
    };
    TracePlot plots({expression}, AngleMode::Radian, {-2.4, 2.4, -2.4, 2.4});
    // A small chart has a small budget.
    plots.resize(480, 520);
    plots.canvas->setRange({-2.4, 2.4, -2.4, 2.4});
    const auto check = [&](bool noteExpected) {
        const PlotRange view = plots.canvas->view();
        const QRectF graph = plots.canvas->graphRect();
        const double xPixel = view.width() / graph.width();
        const double yPixel = view.height() / graph.height();
        const auto& row = plots.m_expressions.constFirst();
        QHash<int, QVector<qsizetype>> columns;
        for (qsizetype k = 0; k < row.polygons.size(); ++k) {
            const QRectF bounds = row.polygons.at(k).boundingRect();
            const int first = qMax(0, int((bounds.left() - view.xMin) / xPixel / 8));
            const int last = qMin(int(graph.width() / 8), int((bounds.right() - view.xMin) / xPixel / 8));
            for (int column = first; column <= last; ++column)
                columns[column].append(k);
        }
        const auto filled = [&](const QPointF& point) {
            const QVector<qsizetype> candidates = columns.value(int((point.x() - view.xMin) / xPixel / 8));
            return std::any_of(row.areas.cbegin(), row.areas.cend(), [&](const QRectF& area) { return area.contains(point); })
                || std::any_of(candidates.cbegin(), candidates.cend(), [&](qsizetype k) {
                       return row.polygons.at(k).containsPoint(point, Qt::WindingFill);
                   });
        };
        int wrong = 0;
        int shown = 0;
        int inside = 0;
        for (int j = 0; j < 40; ++j) {
            for (int i = 0; i < 60; ++i) {
                const double x = view.xMin + (i + 0.43) / 60 * view.width();
                const double y = view.yMin + (j + 0.57) / 40 * view.height();
                const bool truth = holds(x, y);
                // Leave out points that a stroke along the boundary hides.
                bool clear = true;
                for (int k = 0; k < 24 && clear; ++k) {
                    for (const double reach : {0.25, 0.5, 0.75, 1.0}) {
                        const double angle = 2 * pi * k / 24;
                        clear = clear && holds(x + reach * xPixel * std::cos(angle), y + reach * yPixel * std::sin(angle)) == truth;
                    }
                }
                if (!clear)
                    continue;
                const bool fill = filled({x, y});
                wrong += fill && !truth;
                inside += truth;
                shown += fill && truth;
            }
        }
        const QByteArray message = QByteArray::number(wrong) + " wrong, " + QByteArray::number(shown) + " of "
            + QByteArray::number(inside) + " in view " + QByteArray::number(view.xMin);
        QVERIFY2(wrong <= 3, message);
        // Where rays tell the bound, all that a pixel can show is there.
        if (bound < 9)
            QVERIFY2(shown >= 0.85 * inside, message);
        if (noteExpected)
            QVERIFY2(!row.note.isEmpty(), message);
        QVERIFY(row.error.isEmpty() || inside == 0);
    };
    QVERIFY(waitForCurves([&] { return plots.samplingPending(); }));
    check(endless);
    const PlotRange cut = bound == 4 || bound == 6 ? PlotRange{-0.92, -0.46, -0.021, 0.021} : PlotRange{0.46, 0.92, -0.008, 0.021};
    QVector<PlotRange> views{cut, {-0.085, 0.085, -0.078, 0.078}, cut};
    if (bound == 0)
        views << PlotRange{-0.4, 1.1, -0.06, 0.05} << PlotRange{0.3, 0.9, 0.2, 0.8} << PlotRange{0.69, 0.71, 0.0009, 0.0209};
    for (qsizetype k = 0; k < views.size(); ++k) {
        QVERIFY(plots.canvas->setAxes({}, views.at(k)));
        // Back in the first view, with the values of the first pass, and
        // without them.
        if (k == 2 && bound % 2)
            plots.clearSampleCaches();
        QVERIFY(waitForCurves([&] { return plots.samplingPending(); }));
        check(endless && views.at(k) == cut);
        if (QTest::currentTestFailed())
            return;
    }
}

void TestPlotsUi::fit_curves_shows_whole_polar_regions_data()
{
    QTest::addColumn<PlotRange>("view");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("equal");
    const QSize landscape(820, 630);
    QTest::newRow("default") << PlotRange{-10, 10, -10, 10} << landscape << false;
    QTest::newRow("close") << PlotRange{0.05, 0.07, 0.01, 0.03} << landscape << false;
    QTest::newRow("far") << PlotRange{-100, 100, -75, 75} << landscape << false;
    QTest::newRow("part") << PlotRange{-2.4, 2.4, -2.4, 2.4} << landscape << false;
    QTest::newRow("outside") << PlotRange{20, 30, 20, 30} << landscape << false;
    QTest::newRow("equal axes") << PlotRange{-2.4, 2.4, -2.4, 2.4} << landscape << true;
    QTest::newRow("portrait") << PlotRange{-2.4, 2.4, -2.4, 2.4} << QSize(460, 880) << false;
    QTest::newRow("portrait, equal axes") << PlotRange{-2.4, 2.4, -2.4, 2.4} << QSize(460, 880) << true;
}

void TestPlotsUi::fit_curves_shows_whole_polar_regions()
{
    QFETCH(PlotRange, view);
    QFETCH(QSize, size);
    QFETCH(bool, equal);
    const double pi = std::acos(-1.0);
    TracePlot plots({QStringLiteral("r < abs(sin(100*θ))")}, AngleMode::Radian, view);
    plots.resize(size);
    plots.canvas->setEqualAxes(equal);
    QVERIFY(plots.canvas->setAxes({}, view));
    QVERIFY(waitForCurves([&] { return plots.samplingPending(); }));
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QVERIFY(waitForCurves([&] { return plots.m_fit != nullptr; }));
    const PlotRange fitted = plots.canvas->view();
    for (int lobe = 0; lobe < 200; ++lobe) {
        const double angle = (lobe + 0.5) * pi / 100;
        const QPointF tip(std::cos(angle), std::sin(angle));
        QVERIFY2(tip.x() > fitted.xMin && tip.x() < fitted.xMax && tip.y() > fitted.yMin && tip.y() < fitted.yMax,
                 qPrintable(QStringLiteral("%1 in %2 to %3, %4 to %5").arg(lobe).arg(fitted.xMin).arg(fitted.xMax)
                                .arg(fitted.yMin).arg(fitted.yMax)));
    }
    if (equal) {
        QVERIFY(hasEqualAxes(*plots.canvas));
    } else {
        // Five percent on each side, as for any other curve.
        const double reach = 1.1 * std::cos(pi / 200);
        for (const double edge : {-fitted.xMin, fitted.xMax, -fitted.yMin, fitted.yMax})
            QVERIFY2(std::abs(edge - reach) < 2e-3, qPrintable(QString::number(edge)));
    }
    // Fitting again from close by gives the same view, and from there none.
    QVERIFY(waitForCurves([&] { return plots.samplingPending(); }));
    plots.canvas->navigateTo({fitted.xMin + 0.4, fitted.xMax + 0.1, fitted.yMin, fitted.yMax});
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QVERIFY(waitForCurves([&] { return plots.m_fit != nullptr; }));
    const PlotRange again = plots.canvas->view();
    for (const auto& [a, b] : {std::pair(again.xMin, fitted.xMin), std::pair(again.xMax, fitted.xMax),
                               std::pair(again.yMin, fitted.yMin), std::pair(again.yMax, fitted.yMax)}) {
        QVERIFY(std::abs(a - b) < 1e-9);
    }
}

void TestPlotsUi::plots_fill_large_paths_in_strips_data()
{
    QTest::addColumn<double>("ratio");
    QTest::addColumn<QPointF>("offset");
    for (const double ratio : {1.0, 1.25, 1.5, 2.0, 3.0}) {
        QTest::addRow("%g", ratio) << ratio << QPointF(0, 0);
        QTest::addRow("%g, moved", ratio) << ratio << QPointF(7, 5);
    }
}

void TestPlotsUi::plots_fill_large_paths_in_strips()
{
    QFETCH(double, ratio);
    QFETCH(QPointF, offset);
    const double pi = std::acos(-1.0);
    const QSize size(300, 220);
    // A region with many lobes, the stroke around it, with rounded joins, and
    // many small parts, some of them past the edges.
    QPolygonF rose;
    for (int k = 0; k <= 9000; ++k) {
        const double angle = 2 * pi * k / 9000;
        const double radius = 170 * std::abs(std::sin(60 * angle));
        rose.append(QPointF(150 + radius * std::cos(angle), 110 - radius * std::sin(angle)));
    }
    QPainterPath region;
    region.setFillRule(Qt::WindingFill);
    region.addPolygon(rose);
    QPainterPath outline;
    outline.addPolygon(rose);
    QPainterPathStroker stroker;
    stroker.setWidth(2);
    stroker.setJoinStyle(Qt::RoundJoin);
    QPainterPath stroke;
    stroke.setFillRule(Qt::WindingFill);
    stroke.addPath(stroker.createStroke(outline));
    QPainterPath parts;
    parts.setFillRule(Qt::WindingFill);
    for (int k = 0; k < 900; ++k) {
        parts.addEllipse(QPointF(std::fmod(k * 37.7, 330) - 15, std::fmod(k * 23.3, 250) - 15), 4 + k % 7, 3 + k % 5);
        parts.addRect(std::fmod(k * 11.9, 300), std::fmod(k * 7.1, 220), 5, 0.4);
    }
    const QRectF visible(4.5, 6, 280, 205);
    for (const QPainterPath& path : {region, stroke, parts}) {
        QVERIFY(path.elementCount() >= PlotStrips::minElements);
        for (const QColor& color : {QColor(20, 90, 160), QColor(20, 90, 160, 76)}) {
            QImage images[2];
            for (int k = 0; k < 2; ++k) {
                images[k] = QImage(size * ratio, QImage::Format_ARGB32_Premultiplied);
                images[k].setDevicePixelRatio(ratio);
                images[k].fill(Qt::white);
                QPainter painter(&images[k]);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.translate(offset);
                painter.setClipRect(visible);
                if (k == 0) {
                    painter.fillPath(path, color);
                    continue;
                }
                const auto strips = PlotStrips::split(path, painter.deviceTransform(), visible);
                QVERIFY(strips.size() > 4);
                for (const PlotStrips::Strip& strip : strips) {
                    painter.save();
                    painter.setClipRect(strip.clip, Qt::IntersectClip);
                    painter.fillPath(strip.path, color);
                    painter.restore();
                }
            }
            QCOMPARE(images[1], images[0]);
        }
    }
    // With few edges in each row, strips would only take longer.
    QPolygonF circle;
    for (int k = 0; k <= 4000; ++k) {
        const double angle = 2 * pi * k / 4000;
        circle.append(QPointF(150 + 90 * std::cos(angle), 110 + 90 * std::sin(angle)));
    }
    QPainterPath disc;
    disc.addPolygon(circle);
    QVERIFY(disc.elementCount() >= PlotStrips::minElements);
    QCOMPARE(PlotStrips::split(disc, QTransform::fromScale(ratio, ratio), visible).size(), size_t(1));
    // Long straight edges, as between the parts of a region around the
    // origin, can round to the next shade.
    QPainterPath spokes;
    spokes.setFillRule(Qt::WindingFill);
    for (int k = 0; k < 700; ++k) {
        const double angle = 2 * pi * k / 700;
        spokes.addPolygon(QPolygonF({QPointF(150, 110), QPointF(150 + 170 * std::cos(angle), 110 + 170 * std::sin(angle)),
                                     QPointF(150 + 170 * std::cos(angle + 0.004), 110 + 170 * std::sin(angle + 0.004))}));
    }
    QImage pictures[2];
    const QColor spokesColor(20, 90, 160);
    for (int k = 0; k < 2; ++k) {
        pictures[k] = QImage(size * ratio, QImage::Format_ARGB32_Premultiplied);
        pictures[k].setDevicePixelRatio(ratio);
        pictures[k].fill(Qt::white);
        QPainter painter(&pictures[k]);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(offset);
        painter.setClipRect(visible);
        if (k == 0) {
            painter.fillPath(spokes, spokesColor);
            continue;
        }
        const auto strips = PlotStrips::split(spokes, painter.deviceTransform(), visible);
        for (const PlotStrips::Strip& strip : strips) {
            painter.save();
            painter.setClipRect(strip.clip, Qt::IntersectClip);
            painter.fillPath(strip.path, spokesColor);
            painter.restore();
        }
    }
    for (int y = 0; y < pictures[0].height(); ++y) {
        for (int x = 0; x < pictures[0].width(); ++x) {
            const QColor a = pictures[0].pixelColor(x, y);
            const QColor b = pictures[1].pixelColor(x, y);
            // Next to the origin, hundreds of edges round in one pixel.
            const QPointF place = QPointF(x, y) / ratio - offset - QPointF(150, 110);
            const int tolerance = std::hypot(place.x(), place.y()) < 8 ? 40 : 12;
            QVERIFY2(qAbs(a.red() - b.red()) <= tolerance, qPrintable(QStringLiteral("%1 %2 %3 %4").arg(x).arg(y).arg(a.red()).arg(b.red())));
        }
    }

    // A small path stays whole, and nothing shows of one out of sight.
    QPainterPath small;
    small.addRect(10, 10, 50, 50);
    QCOMPARE(PlotStrips::split(small, QTransform::fromScale(ratio, ratio), visible).size(), size_t(1));
    QVERIFY(PlotStrips::split(region.translated(900, 0), QTransform::fromScale(ratio, ratio), visible).empty());
}

void TestPlotsUi::plots_navigate_dense_regions_smoothly()
{
    TracePlot plots({QStringLiteral("r < abs(sin(100*θ))")}, AngleMode::Radian, {-2.4, 2.4, -2.4, 2.4});
    PlotCanvas* canvas = plots.canvas;
    QVERIFY(QTest::qWaitForWindowExposed(&plots));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    QVERIFY(canvas->m_heavyCurves);
    const auto painted = [canvas] {
        return canvas->m_curveLayer && canvas->m_curveLayer->key.view == canvas->view()
            && canvas->m_curveLayer->key.revision == canvas->m_curveRevision;
    };
    // Only a window on the screen paints the layer. KWin on a virtual screen
    // with QPainter compositing stops sending frames, and Qt then takes the
    // window as hidden.
    if (!QTest::qWaitFor(painted, 15000) && !(plots.windowHandle() && plots.windowHandle()->isExposed()))
        QSKIP("The compositor stopped showing the window.", );
    QVERIFY(painted());
    const auto picture = [canvas](bool onScreen, QImage::Format format = QImage::Format_RGB32) {
        const double ratio = canvas->devicePixelRatioF();
        QImage image(canvas->size() * ratio, format);
        image.setDevicePixelRatio(ratio);
        QPainter painter(&image);
        canvas->paintPlot(painter, onScreen);
        return image;
    };
    const auto largestDifference = [](const QImage& a, const QImage& b) {
        int largest = 0;
        for (int y = 0; y < a.height(); ++y) {
            for (int x = 0; x < a.width(); ++x) {
                const QRgb p = a.pixel(x, y);
                const QRgb q = b.pixel(x, y);
                largest = qMax(largest, qMax(qMax(qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q))), qAbs(qBlue(p) - qBlue(q))));
            }
        }
        return largest;
    };
    // The layer only rounds colors another time.
    QVERIFY(largestDifference(picture(true), picture(false)) <= 3);

    // While the view moves, the layer of the first view stands in for it. A
    // picture of the widget still has all detail.
    const PlotRange first = canvas->view();
    for (int step = 1; step <= 8; ++step) {
        const double x = step * 0.03;
        canvas->navigateTo({-2.4 + x, 2.4 - x / 2, -2.4 + x / 3, 2.4 - x});
        canvas->repaint();
        QVERIFY(canvas->m_curveLayer);
        QVERIFY(canvas->m_curveLayer->key.view == first);
        QVERIFY(!canvas->m_layerBuild);
    }
    // Text painted for a widget can have subpixel antialiasing, as with
    // Ubuntu's font settings, so only the graph is compared.
    const QImage grabbed = canvas->grab().toImage();
    const double ratio = grabbed.devicePixelRatio();
    const QRectF graph = canvas->graphRect();
    const QRect pixels = QRectF(graph.topLeft() * ratio, graph.size() * ratio).toAlignedRect();
    QVERIFY(largestDifference(grabbed.copy(pixels), picture(false, grabbed.format()).copy(pixels)) <= 1);
    // It settles by itself.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && painted(), samplingWaitMs);
    QVERIFY(!canvas->m_layerBuild);
    QVERIFY(largestDifference(picture(true), picture(false)) <= 3);
    // Trace follows the outline, not the picture of it.
    plots.toggle->setChecked(true);
    const double angle = std::acos(-1.0) / 200;
    plots.click(std::cos(angle), std::sin(angle));
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->radius);
    QVERIFY(std::abs(PlotTrace::copyNumber(*canvas->m_tracePoint->radius).toDouble()
                     - std::abs(std::sin(100 * PlotTrace::copyNumber(*canvas->m_tracePoint->polarAngle).toDouble()))) < 1e-3);
    QTRY_VERIFY(painted());
    plots.toggle->setChecked(false);

    // Far from the layer, nothing stale stands in for the region.
    canvas->navigateTo({0.6, 1.1, -0.2, 0.3});
    canvas->repaint();
    QVERIFY(!canvas->m_curveLayer || !canvas->m_heavyCurves || canvas->m_curveLayer->key.view == canvas->view());
    canvas->navigateTo(first);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && painted(), samplingWaitMs);

    // Another look shows at once, and a region that is quick to paint needs
    // no layer. Neither does one out of sight.
    plots.setRowAppearance(plots.m_expressions.constFirst().widget, QColor(200, 30, 90), 0.5, 1);
    canvas->repaint();
    QVERIFY(painted());
    QVERIFY(largestDifference(picture(true), picture(false)) <= 3);
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r < 1"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !canvas->m_heavyCurves, samplingWaitMs);
    QVERIFY(!canvas->m_curveLayer && !canvas->m_layerBuild);
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("r < abs(sin(100*θ))"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && painted(), samplingWaitMs);
    plots.hide();
    QVERIFY(!canvas->m_curveLayer && !canvas->m_layerBuild);
}

void TestPlotsUi::plots_spread_the_dashes_of_crowded_lobes()
{
    TracePlot plots({QStringLiteral("r < abs(sin(100*θ))")}, AngleMode::Radian, {-2.4, 2.4, -2.4, 2.4});
    plots.m_expressions.first().fillOpacity = 0;
    QVERIFY(waitForCurves([&] { return plots.samplingPending(); }));
    const double pi = std::acos(-1.0);
    const QImage image = plots.canvas->grab().toImage();
    const QColor color = PlotCanvas::curvePen(plots.canvas->m_curves.constFirst(), plots.canvas->palette()).color();
    // Across a few lobes next to each other, the share that strokes cover
    // changes little along the radius. Dashes that line up leave bands.
    for (int bearing = 0; bearing < 16; ++bearing) {
        double least = 1;
        double most = 0;
        for (double radius = 0.6; radius < 0.85; radius += 0.004) {
            constexpr int samples = 80;
            double share = 0;
            for (int k = 0; k < samples; ++k) {
                const double angle = bearing * pi / 8 + 0.1 + (double(k) / samples - 0.5) * 0.16;
                const QPointF at = plotPixel(plots.canvas, radius * std::cos(angle), radius * std::sin(angle)) * image.devicePixelRatio();
                share += colorsMatch(image.pixelColor(at.toPoint()), color, 60);
            }
            least = qMin(least, share / samples);
            most = qMax(most, share / samples);
        }
        QVERIFY2(most - least < 0.75, qPrintable(QStringLiteral("%1 to %2 at %3").arg(least).arg(most).arg(bearing)));
    }

    // Two boundaries close together still share their gaps.
    plots.findChild<QLineEdit*>(QStringLiteral("plotExpression"))->setText(QStringLiteral("1.999 < r < 2"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.canvas->m_curves.isEmpty(), samplingWaitMs);
    const QImage ring = plots.canvas->grab().toImage();
    int stroked = 0;
    for (int k = 0; k < 2000; ++k) {
        const double angle = 2 * pi * k / 2000;
        const QPointF at = plotPixel(plots.canvas, 2 * std::cos(angle), 2 * std::sin(angle)) * ring.devicePixelRatio();
        stroked += colorsMatch(ring.pixelColor(at.toPoint()), color, 60);
    }
    QVERIFY2(stroked > 900 && stroked < 1600, qPrintable(QString::number(stroked)));
}

void TestPlotsUi::plots_trace_values_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QPointF>("target");
    QTest::addColumn<double>("parameter");
    QTest::addColumn<double>("radius");
    QTest::addColumn<int>("boundary");
    QTest::addColumn<char>("angle");
    const double none = std::numeric_limits<double>::quiet_NaN();

    const auto at = [&](const char* name, const char* text, double x, double y, int boundary = -1) {
        QTest::newRow(name) << QString::fromUtf8(text) << QPointF(x, y) << none << none << boundary << AngleMode::Radian;
    };
    at("identity", "y = x", 0.53, 0.53);
    at("square", "y = x^2", -1.32, 1.32 * 1.32);
    at("sine", "y = sin(x)", 0.73, std::sin(0.73));
    at("absolute", "y = abs(x)", -1.24, 1.24);
    at("square-root", "y = sqrt(x)", 0.9, std::sqrt(0.9));
    at("reciprocal", "y = 1/x", 0.71, 1 / 0.71);
    at("tangent", "y = tan(x)", 0.32, std::tan(0.32));
    at("floor", "y = floor(x)", 0.93, 0);
    at("exponential", "y = exp(x)", 0.2, std::exp(0.2));
    at("logarithm", "y = ln(x)", 1.5, std::log(1.5));
    at("reciprocal-sine", "y = sin(1/x)", 0.87, std::sin(1 / 0.87));
    at("unit-circle", "x^2 + y^2 = 1", 0.6, 0.8);
    at("circle", "x^2 + y^2 = 4", 1.2, 1.6);
    at("vertical-line", "x = 2", 2, 0.61);
    at("horizontal-line", "y = -3", 1.01, -3);
    at("crossing", "x^2 - y^2 = 0", 0.02, 0.02);
    at("hyperbola", "x*y = 1", -1, -1);
    at("cusp", "y^2 = x^3", 0.36, 0.216);
    at("isolated-zero", "x^2 + y^2 = 0", 0, 0);
    at("repeated-factor", "(x^2 + y^2 - 1)^2 = 0", 0.6, 0.8);
    at("disconnected-inner", "(x^2 + y^2 - 1)*(x^2 + y^2 - 4) = 0", 0.6, 0.8);
    at("disconnected-outer", "(x^2 + y^2 - 1)*(x^2 + y^2 - 4) = 0", 1.2, 1.6);
    at("included-circle", "x^2 + y^2 <= 4", 1.2, 1.6, 1);
    at("excluded-circle", "x^2 + y^2 < 4", 1.2, 1.6, 0);
    at("annulus-inner", "1 < x^2 + y^2 < 4", 0.6, 0.8, 0);
    at("annulus-outer", "1 < x^2 + y^2 < 4", 1.2, 1.6, 0);
    at("strip-lower", "x^2 < y^2 < x^2 + 1", 0.61, 0.61, 0);
    at("strip-upper", "x^2 < y^2 < x^2 + 1", 0.61, std::hypot(0.61, 1), 0);
    at("half-circle", "x^2 + y^2 <= 4 and x >= 0", 1.2, 1.6, 1);
    at("half-circle-edge", "x^2 + y^2 <= 4 and x >= 0", 0, 0.8, 1);

    const double pi = std::acos(-1.0);
    const auto pair = [&](const char* name, const char* text, double t, double x, double y) {
        QTest::newRow(name) << QString::fromUtf8(text) << QPointF(x, y) << t << none << -1 << AngleMode::Radian;
    };
    pair("parametric-circle", "(cos(t); sin(t)); 0 <= t <= 2*pi", 0.78, std::cos(0.78), std::sin(0.78));
    pair("parametric-crossing", "(cos(t); sin(2*t)); 0 <= t <= 2*pi", 2.45, std::cos(2.45), std::sin(4.9));
    pair("parametric-negative", "(t; t^2); -2 <= t <= 2", -0.7, -0.7, 0.49);
    pair("parametric-descending", "(t; t^2); 2 >= t > -2", -0.7, -0.7, 0.49);
    pair("parametric-pole", "(t; 1/t); -2 <= t <= 2", -0.8, -0.8, -1.25);
    pair("parametric-jump", "(floor(t); t); -3 <= t <= 3", 0.56, 0, 0.56);
    pair("parametric-oscillation", "(sin(1/t); cos(1/t)); 0 < t <= 1",
         none, std::sin(1 / 0.74), std::cos(1 / 0.74));
    pair("parametric-repeated", "(cos(1000*t); sin(1000*t)); 0 <= t <= 2*pi",
         none, std::cos(0.52), std::sin(0.52));
    pair("parametric-point", "(2; 3); 0 <= t <= 1", 0, 2, 3);

    const auto polar = [&](const char* name, const char* text, double t, double r,
                           char angle = AngleMode::Radian, double radians = 0, bool ambiguous = false) {
        if (angle == AngleMode::Radian)
            radians = t;
        QTest::newRow(name) << QString::fromUtf8(text) << QPointF(r * std::cos(radians), r * std::sin(radians))
                            << (ambiguous ? none : t) << (ambiguous ? none : r) << -1 << angle;
    };
    polar("polar-point", "r = 0", 0, 0);
    polar("polar-circle", "r = 2", 0.8, 2);
    polar("polar-negative", "r = -2", 0.8, -2);
    polar("polar-offset-circle", "r = 2*cos(θ)", 0.57, 2*std::cos(0.57), AngleMode::Radian, 0, true);
    polar("polar-three-petals", "r = cos(3*θ)", 0.32, std::cos(0.96), AngleMode::Radian, 0, true);
    polar("polar-eight-petals", "r = sin(4*θ)", 0.33, std::sin(1.32));
    polar("polar-cardioid", "r = 1 + cos(θ)", 0.62, 1 + std::cos(0.62));
    polar("polar-loop", "r = 1 + 2*cos(θ)", 0.6, 1 + 2*std::cos(0.6));
    polar("polar-spiral", "r = θ; 0 <= θ <= 6*pi", 3.2, 3.2);
    polar("polar-negative-domain", "r = -2; 0 <= θ <= pi/2", 0.41, -2);
    polar("polar-restricted", "r = sqrt(cos(θ))", 0.68, std::sqrt(std::cos(0.68)));
    polar("polar-pole", "r = tan(θ)", 0.42, std::tan(0.42));
    polar("polar-infinite-radius", "r = 1/(1 - cos(θ))", 1.4, 1 / (1 - std::cos(1.4)));
    polar("polar-oscillation", "r = sin(1/θ); 0 < θ <= 1", 0.72, std::sin(1 / 0.72));
    polar("degrees", "r = -2", 45, -2, AngleMode::Degree, pi/4);
    polar("gradians", "r = -2", 50, -2, AngleMode::Gradian, pi/4);
    polar("turns", "r = -2", 0.125, -2, AngleMode::Turn, pi/4);
    polar("revolutions", "r = -2", 0.125, -2, AngleMode::Revolution, pi/4);
}

void TestPlotsUi::plots_trace_values()
{
    QFETCH(QString, expression);
    QFETCH(QPointF, target);
    QFETCH(double, parameter);
    QFETCH(double, radius);
    QFETCH(int, boundary);
    QFETCH(char, angle);
    TracePlot plots({expression}, angle);
    // Trace is available while a curve is still filling in. A click can then
    // hit the end of a partial curve before it reaches the test point.
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && plots.toggle->isEnabled(), samplingWaitMs);
    plots.toggle->setChecked(true);
    QVERIFY(plots.clickUntil(target.x(), target.y(), [&] { return plots.canvas->m_tracePoint.has_value(); }, 9000));
    const auto& result = *plots.canvas->m_tracePoint;
    QVERIFY2(QLineF(target, result.coordinates).length() < 3e-5,
             qPrintable(QStringLiteral("Trace reached (%1; %2)").arg(result.coordinates.x(), 0, 'g', 15)
                                                             .arg(result.coordinates.y(), 0, 'g', 15)));
    if (std::isfinite(parameter)) {
        QVERIFY(result.parameter);
        QVERIFY(std::abs(*result.parameter - parameter) < 3e-5);
    }
    if (std::isfinite(radius)) {
        QVERIFY(result.radius);
        QVERIFY(std::abs(PlotTrace::copyNumber(*result.radius).toDouble() - radius) < 3e-5);
    }
    if (boundary >= 0)
        QCOMPARE(result.boundaryIncluded, std::optional(boundary != 0));
    const auto marker = plots.canvas->traceMarker();
    QVERIFY(marker);
    const QRectF readout = plots.canvas->traceReadoutRect(*marker);
    QVERIFY(!readout.isEmpty() && plots.canvas->graphRect().contains(readout));
    QVERIFY(!readout.contains(*marker));
}

void TestPlotsUi::plots_trace_selection_and_navigation()
{
    TracePlot plots({QStringLiteral("y = 0"), QStringLiteral("y = x"), QStringLiteral("y = x")});
    auto* canvas = plots.canvas;
    QTRY_COMPARE(canvas->m_curves.size(), 3);
    QVERIFY(!plots.toggle->isChecked());
    const PlotRange original = canvas->view();
    QSignalSpy changes(canvas, &PlotCanvas::viewChanged);
    plots.toggle->setChecked(true);
    QCOMPARE(changes.count(), 0);
    QVERIFY(canvas->view() == original);

    plots.hover(-1, -1);
    QVERIFY(canvas->m_traceCandidate);
    plots.click(-1, -1);
    QVERIFY(canvas->m_tracePoint && !canvas->m_traceCandidate);
    QCOMPARE(canvas->m_tracePoint->id, 1);
    plots.hover(0, 0);
    QCOMPARE(canvas->m_tracePoint->id, 1);

    auto* swatchMenu = plots.findChildren<QToolButton*>(QStringLiteral("plotCurveColor")).last()->menu();
    QMetaObject::invokeMethod(swatchMenu, "aboutToShow");
    auto* traceRow = swatchMenu->findChild<QAction*>(QStringLiteral("plotTraceExpression"));
    QVERIFY(traceRow && traceRow->isVisible());
    traceRow->trigger();
    QCOMPARE(canvas->m_tracePoint->id, 2);

    const double start = canvas->m_tracePoint->coordinates.x();
    QTest::keyClick(canvas, Qt::Key_Right);
    const double step = canvas->m_tracePoint->coordinates.x() - start;
    QVERIFY(step > 0);
    QTest::keyClick(canvas, Qt::Key_Left, Qt::ShiftModifier);
    QVERIFY(canvas->m_tracePoint->coordinates.x() < start - 2 * step);
    QVERIFY(canvas->view() == original);

    const QPointF from = canvas->graphRect().center();
    plots.mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    plots.mouse(QEvent::MouseMove, from + QPointF(80, 60), Qt::NoButton, Qt::LeftButton);
    plots.mouse(QEvent::MouseButtonRelease, from + QPointF(80, 60), Qt::LeftButton, Qt::NoButton);
    QVERIFY(!(canvas->view() == original));
    QCOMPARE(canvas->m_tracePoint->id, 2);

    const QPointF saved = canvas->m_tracePoint->coordinates;
    scrollPlot(canvas, plotPixel(canvas, saved.x(), saved.y()), 120);
    const PlotRange zoomed = canvas->range();
    canvas->setRange({10, 15, 10, 15});
    QVERIFY(!canvas->traceMarker() && canvas->m_traceSelected);
    canvas->setRange(zoomed);
    QCOMPARE(canvas->m_tracePoint->coordinates, saved);
    QVERIFY(canvas->traceMarker());
    plots.resize(510, 700);
    QCoreApplication::processEvents();
    QCOMPARE(canvas->m_tracePoint->coordinates, saved);
    QVERIFY(canvas->traceMarker());

    QVERIFY(plots.clickUntil(-0.9, 0, [&] { return canvas->m_tracePoint && canvas->m_tracePoint->id == 0; }));
    plots.click(-0.9, 1.2);
    QVERIFY(!canvas->m_traceSelected && plots.toggle->isChecked());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!plots.toggle->isChecked());
    QVERIFY(!canvas->m_tracePoint);
}

void TestPlotsUi::plots_trace_copy_and_expression_changes()
{
    TracePlot plots({QStringLiteral("y = sin(x)"), QStringLiteral("y = 0")});
    auto* canvas = plots.canvas;
    QTRY_COMPARE(canvas->m_curves.size(), 2);
    plots.toggle->setChecked(true);
    plots.click(1.2, std::sin(1.2));
    QVERIFY(canvas->m_tracePoint);
    auto marker = canvas->traceMarker();
    QVERIFY(marker);
    const QPointF readout = canvas->traceReadoutRect(*marker).center();
    QContextMenuEvent context(QContextMenuEvent::Mouse, readout.toPoint(), canvas->mapToGlobal(readout.toPoint()));
    QApplication::sendEvent(canvas, &context);
    QMenu* menu = canvas->findChild<QMenu*>(QStringLiteral("plotTraceMenu"));
    QVERIFY(menu);
    QAction* coordinates = directMenuActionWithText(menu, QStringLiteral("Copy Coordinates"));
    QVERIFY(coordinates);
    plots.calculator.setVariable(QStringLiteral("ans"), Quantity(123), Variable::BuiltIn);
    for (const auto& entry : {std::pair{QStringLiteral("Copy x"), 1.2},
                              std::pair{QStringLiteral("Copy y"), std::sin(1.2)}}) {
        QAction* action = directMenuActionWithText(menu, entry.first);
        QVERIFY(action);
        action->trigger();
        QVERIFY(std::abs(QApplication::clipboard()->text().toDouble() - entry.second) < 1e-14);
    }
    coordinates->trigger();
    const QString text = QApplication::clipboard()->text();
    QVERIFY(text.startsWith(MathDsl::GroupStart) && text.endsWith(MathDsl::GroupEnd));
    const QStringList pair = text.mid(1, text.size() - 2).split(MathDsl::FunArgSep);
    QCOMPARE(pair.size(), 2);
    QVERIFY(std::abs(pair.at(0).toDouble() - 1.2) < 1e-14);
    QVERIFY(std::abs(pair.at(1).toDouble() - std::sin(1.2)) < 1e-14);
    QCOMPARE(plots.calculator.getVariable(QStringLiteral("ans")).value(), Quantity(123));
    menu->hide();

    const auto handles = plots.findChildren<QToolButton*>(QStringLiteral("plotMoveExpression"));
    QTest::keyClick(handles.last(), Qt::Key_Up, Qt::AltModifier);
    QCOMPARE(canvas->m_tracePoint->id, 0);
    plots.setEvaluator(&plots.calculator, AngleMode::Degree);
    QTRY_VERIFY(canvas->m_tracePoint && std::abs(canvas->m_tracePoint->coordinates.y() - std::sin(1.2 * std::acos(-1.0)/180)) < 1e-13);

    auto* expression = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).first();
    expression->setText(QStringLiteral("y = 2*x"));
    QTRY_VERIFY(canvas->m_tracePoint && std::abs(canvas->m_tracePoint->coordinates.y() - 2.4) < 1e-13);
    expression->setText(QStringLiteral("some_undefined_plot_name"));
    QTRY_VERIFY(!expression->accessibleDescription().isEmpty());
    QVERIFY(!canvas->m_tracePoint);
    expression->setText(QStringLiteral("y = x"));
    QVERIFY(plots.clickUntil(0.8, 0.8, [&] { return canvas->m_tracePoint && canvas->m_tracePoint->id == 0; }));
    expression->parentWidget()->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"))->setChecked(false);
    QVERIFY(!canvas->m_tracePoint && !canvas->m_traceSelected);
    expression->parentWidget()->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"))->setChecked(true);
    QVERIFY(plots.clickUntil(0.8, 0.8, [&] { return canvas->m_tracePoint && canvas->m_tracePoint->id == 0; }));
    const auto buttons = expression->parentWidget()->findChildren<QToolButton*>();
    const auto remove = std::find_if(buttons.begin(), buttons.end(),
                                     [](const QToolButton* button) { return button->toolTip() == QStringLiteral("Remove expression"); });
    QVERIFY(remove != buttons.end());
    (*remove)->click();
    QVERIFY(!canvas->m_traceSelected);
}

void TestPlotsUi::plots_trace_copies_parameters()
{
    for (bool polar : {false, true}) {
        TracePlot plots({polar ? QStringLiteral("r = -2") : QStringLiteral("(t; t^2); -2 <= t < 2")},
                        polar ? AngleMode::Degree : AngleMode::Radian);
        const double parameter = polar ? 45 : 0.625;
        const QPointF point = polar ? QPointF(-std::sqrt(2.0), -std::sqrt(2.0))
                                    : QPointF(parameter, parameter * parameter);
        // The samples of the view before setAxes() can put the trace a few
        // pixels away from the click.
        QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
        QVERIFY(plots.toggle->isEnabled());
        plots.toggle->setChecked(true);
        QVERIFY(plots.clickUntil(point.x(), point.y(), [&] { return plots.canvas->m_tracePoint.has_value(); }));
        QTest::keyClick(plots.canvas, Qt::Key_F10, Qt::ShiftModifier);
        QMenu* menu = plots.canvas->findChild<QMenu*>(QStringLiteral("plotTraceMenu"));
        QVERIFY(menu);
        QAction* action = directMenuActionWithText(menu, polar ? QStringLiteral("Copy Angle") : QStringLiteral("Copy Parameter"));
        QVERIFY(action);
        action->trigger();
        QVERIFY(std::abs(QApplication::clipboard()->text().toDouble() - parameter) < 1e-5);
        if (polar) {
            QAction* radius = directMenuActionWithText(menu, QStringLiteral("Copy Radius"));
            QVERIFY(radius);
            radius->trigger();
            QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("-2"));
        }
        menu->hide();
    }
}

void TestPlotsUi::plots_trace_preserves_parameter_branches()
{
    const double pi = std::acos(-1.0);
    TracePlot plots({QStringLiteral("(cos(t); sin(2*t)); 0 <= t <= 2*pi")});
    auto* canvas = plots.canvas;
    QTRY_VERIFY(plots.toggle->isEnabled());
    plots.toggle->setChecked(true);
    const double t = 5;
    QVERIFY(plots.clickUntil(std::cos(t), std::sin(2*t), [&] {
        return canvas->m_tracePoint && canvas->m_tracePoint->parameter
            && std::abs(*canvas->m_tracePoint->parameter - t) < 2e-5;
    }));
    QCOMPARE_GT(*canvas->m_tracePoint->parameter, pi);
    plots.hover(0, 0);
    QVERIFY(canvas->m_tracePoint && canvas->m_tracePoint->parameter);
    QVERIFY(std::abs(*canvas->m_tracePoint->parameter - 1.5 * pi) < 2e-5);
    QTest::keyClick(canvas, Qt::Key_Right);
    QVERIFY(*canvas->m_tracePoint->parameter > 1.5 * pi);

    const PlotRange view = canvas->view();
    plots.toggle->setChecked(false);
    QVERIFY(canvas->view() == view);
    QVERIFY(!canvas->m_tracePoint);
}

void TestPlotsUi::plots_trace_skips_gaps_and_filled_regions()
{
    for (const QString& expression : {QStringLiteral("y = 1/x"), QStringLiteral("(t; 1/t); -2 <= t <= 2"),
                                       QStringLiteral("y = floor(x)"), QStringLiteral("(floor(t); t); -3 <= t <= 3")}) {
        TracePlot plots({expression}, AngleMode::Radian, {-4, 4, -2, 2});
        QTRY_VERIFY(plots.toggle->isEnabled());
        plots.toggle->setChecked(true);
        const bool parametric = expression.startsWith(MathDsl::GroupStart);
        const bool floor = expression.contains(QStringLiteral("floor"));
        const QPointF onCurve = floor ? (parametric ? QPointF(0, 0.1) : QPointF(0.7, 0)) : QPointF(0.8, 1.25);
        QVERIFY(plots.clickUntil(onCurve.x(), onCurve.y(), [&] { return plots.canvas->m_tracePoint.has_value(); }));
        if (floor && parametric)
            plots.hover(-0.5, 0);
        else if (floor)
            plots.hover(0, -0.5);
        else
            plots.hover(0, 0);
        QVERIFY2(!plots.canvas->m_tracePoint, qPrintable(expression));
        QVERIFY(plots.canvas->m_traceSelected);
    }

    TracePlot filled({QStringLiteral("x - x = 0"), QStringLiteral("-(y - x)^2 <= 0")});
    QTRY_COMPARE(filled.canvas->m_curves.size(), 2);
    QVERIFY(!filled.toggle->isEnabled());

    TracePlot annulus({QStringLiteral("1 < x^2 + y^2 < 4")});
    QTRY_VERIFY(annulus.toggle->isEnabled());
    annulus.toggle->setChecked(true);
    annulus.click(0, 1.5);
    QVERIFY(!annulus.canvas->m_tracePoint);
    annulus.click(0, 2);
    QVERIFY(annulus.canvas->m_tracePoint);
    QCOMPARE(annulus.canvas->m_tracePoint->boundaryIncluded, std::optional(false));
    annulus.canvas->setRange({-0.8, 0.8, 1.25, 1.75});
    QTRY_VERIFY(!annulus.canvas->traceMarker());
    annulus.click(0, 1.7);
    QVERIFY(!annulus.canvas->m_tracePoint);
}

void TestPlotsUi::plots_trace_scales_and_formats()
{
    Settings* settings = Settings::instance();
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingComma;
    settings->applyNumberFormatStyle();
    settings->resultPrecision = 3;
    TracePlot plots({QStringLiteral("y = x^2")}, AngleMode::Radian, {0.1, 10, 0.01, 100},
                    {PlotScale::Log10, PlotScale::Log10});
    auto* canvas = plots.canvas;
    QTRY_VERIFY(plots.toggle->isEnabled());
    plots.toggle->setChecked(true);
    const double x = 3.1254;
    plots.click(x, x*x);
    QVERIFY(canvas->m_tracePoint && canvas->traceMarker());
    const QPointF point = canvas->m_tracePoint->coordinates;
    QVERIFY(QLineF(point, QPointF(x, x*x)).length() < 1e-12);
    QVERIFY(canvas->m_traceText.contains(QStringLiteral("3,125")));
    const QString copy = PlotTrace::copyNumber(canvas->m_tracePoint->x);
    QVERIFY(copy.contains(MathDsl::CommaSep));
    plots.calculator.setExpression(plots.calculator.autoFix(copy));
    QVERIFY(std::abs(PlotSampler::valueOf(plots.calculator.evalNoAssign()) - x) < 1e-14);

    for (Settings::PlotsGrid type : {Settings::PlotsGridCartesian, Settings::PlotsGridPolar, Settings::PlotsGridNone}) {
        chooseGrid(plots, type);
        QCOMPARE(canvas->m_tracePoint->coordinates, point);
    }
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QTRY_VERIFY(fit->isEnabled());
    QCOMPARE(canvas->m_tracePoint->coordinates, point);
    plots.findChild<QPushButton*>(QStringLiteral("plotResetView"))->click();
    QCOMPARE(canvas->m_tracePoint->coordinates, point);
    QVERIFY(canvas->traceMarker());

    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {1e-14, 2e-14, 1e-28, 4e-28}));
    QVERIFY(plots.clickUntil(1.26e-14, 1.5876e-28, [&] { return canvas->m_tracePoint.has_value(); }));
    QVERIFY(std::abs(canvas->m_tracePoint->coordinates.y() / 1.5876e-28 - 1) < 1e-14);
    QVERIFY(canvas->m_traceText.contains(QStringLiteral("1,588e") + UnicodeChars::MinusSign + QStringLiteral("28")));
}

void TestPlotsUi::plots_intersections_inspect_and_copy()
{
    TracePlot plots({QStringLiteral("r = -2; 0 <= theta <= 90"), QStringLiteral("y = -1"),
                     QStringLiteral("y = -1 + x + sqrt(3)")}, AngleMode::Degree);
    auto* canvas = plots.canvas;
    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    QVERIFY(intersections && !intersections->isChecked());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    const PlotRange before = canvas->view();
    const QImage ordinary = canvas->grab().toImage();

    intersections->click();
    QTRY_VERIFY_WITH_TIMEOUT(!plots.m_intersectionSearch, samplingWaitMs);
    QVERIFY(canvas->view() == before);
    QVERIFY(!canvas->m_intersections.isEmpty());
    const auto at = std::find_if(canvas->m_intersections.cbegin(), canvas->m_intersections.cend(), [](const auto& p) {
        return QLineF(p.coordinates, {-std::sqrt(3.), -1}).length() < 1e-8;
    });
    QVERIFY(at != canvas->m_intersections.cend());
    QCOMPARE(at->members.size(), 3);
    const QImage marked = canvas->grab().toImage();
    QVERIFY(marked != ordinary);
    const double x = -std::sqrt(3.);
    plots.hover(x, -1);
    QVERIFY(canvas->m_intersectionHover);
    QVERIFY(!canvas->m_intersectionSelection);
    QVERIFY(canvas->accessibleDescription().contains(QStringLiteral("30°")));
    QVERIFY(canvas->accessibleDescription().contains(QStringLiteral("Curve 3")));
    QVector<QColor> colors;
    canvas->intersectionReadout(*canvas->m_intersectionHover, &colors);
    QCOMPARE(std::count_if(colors.cbegin(), colors.cend(), [](const QColor& c) { return c.isValid(); }), 3);

    plots.toggle->setChecked(true);
    plots.click(x, -1);
    QVERIFY(canvas->m_intersectionSelection);
    QVERIFY(!canvas->m_tracePoint);
    plots.hover(-3, 2);
    QVERIFY(canvas->m_intersectionSelection);
    QTest::keyClick(canvas, Qt::Key_F10, Qt::ShiftModifier);
    QMenu* menu = canvas->findChild<QMenu*>(QStringLiteral("plotIntersectionMenu"));
    QVERIFY(menu);
    for (const auto& entry : {std::pair{QStringLiteral("Copy x"), x},
                             std::pair{QStringLiteral("Copy y"), -1.},
                             std::pair{QStringLiteral("Copy Angle for Curve 1"), 30.},
                             std::pair{QStringLiteral("Copy Radius for Curve 1"), -2.}}) {
        QAction* action = directMenuActionWithText(menu, entry.first);
        QVERIFY(action);
        action->trigger();
        bool ok = false;
        const double value = QApplication::clipboard()->text().toDouble(&ok);
        QVERIFY(ok && std::abs(value - entry.second) < 1e-11);
    }
    QAction* coordinates = directMenuActionWithText(menu, QStringLiteral("Copy Coordinates"));
    QVERIFY(coordinates);
    coordinates->trigger();
    const QString pair = QApplication::clipboard()->text();
    QVERIFY(pair.startsWith(u'(') && pair.endsWith(QStringLiteral("; -1)")));
    QAction* all = directMenuActionWithText(menu, QStringLiteral("Copy All Values"));
    QVERIFY(all);
    all->trigger();
    QVERIFY(QApplication::clipboard()->text().startsWith(pair));
    menu->hide();

    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!canvas->m_intersectionSelection);
    QVERIFY(plots.toggle->isChecked() && intersections->isChecked());
    plots.click(-3, -1);
    QVERIFY(canvas->m_tracePoint);
    plots.toggle->setChecked(false);
    intersections->click();
    QVERIFY(canvas->m_intersections.isEmpty());
    QVERIFY(plots.m_intersectionMessage->text().isEmpty());
    QCOMPARE(canvas->grab().toImage(), ordinary);
}

void TestPlotsUi::plots_intersections_with_axes()
{
    TracePlot plots({QStringLiteral("y = x^2 - 1")});
    auto* canvas = plots.canvas;
    const auto settled = [&] { return !plots.samplingPending() && !plots.m_intersectionSearch; };
    const auto at = [&](double x, double y) {
        return std::any_of(canvas->m_intersections.cbegin(), canvas->m_intersections.cend(),
            [&](const auto& point) { return QLineF(point.coordinates, {x, y}).length() < 1e-9; });
    };
    // One curve is enough.
    plots.m_intersectionButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 3, samplingWaitMs);
    QVERIFY(at(-1, 0) && at(1, 0) && at(0, -1));
    QVERIFY(plots.m_intersectionMessage->text().isEmpty());

    // The readout names the axis after the curve.
    plots.click(1, 0);
    QVERIFY(canvas->m_intersectionSelection);
    QStringList lines = canvas->intersectionReadout(*canvas->m_intersectionSelection).split(u'\n');
    QCOMPARE(lines.mid(3), QStringList({QStringLiteral("Curve 1"), QStringLiteral("X axis")}));
    QVector<QColor> colors;
    canvas->intersectionReadout(*canvas->m_intersectionSelection, &colors);
    QCOMPARE(std::count_if(colors.cbegin(), colors.cend(), [](const QColor& color) { return color.isValid(); }), 2);
    QVERIFY(canvas->accessibleDescription().contains(QStringLiteral("X axis")));
    QTest::keyClick(canvas, Qt::Key_F10, Qt::ShiftModifier);
    QMenu* menu = canvas->findChild<QMenu*>(QStringLiteral("plotIntersectionMenu"));
    QVERIFY(menu);
    QAction* all = directMenuActionWithText(menu, QStringLiteral("Copy All Values"));
    QVERIFY(all);
    all->trigger();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("(1; 0)\nCurve 1\nX axis"));
    menu->hide();
    plots.click(0, -1);
    QVERIFY(canvas->m_intersectionSelection);
    lines = canvas->intersectionReadout(*canvas->m_intersectionSelection).split(u'\n');
    QCOMPARE(lines.mid(3), QStringList({QStringLiteral("Curve 1"), QStringLiteral("Y axis")}));

    // An edit moves them, and another curve adds its own.
    auto* row = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).last();
    row->setText(QStringLiteral("y = x - 2"));
    QVERIFY(canvas->m_intersections.isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 2, samplingWaitMs);
    QVERIFY(at(2, 0) && at(0, -2));
    plots.addExpression(false, QStringLiteral("x^2 + y^2 = 4"));
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 4, samplingWaitMs);
    QVERIFY(at(2, 0) && at(-2, 0) && at(0, 2) && at(0, -2));
    QCOMPARE(betweenCurves(plots.canvas->m_intersections).size(), 2);

    // Only the axes in the view count, and a logarithmic scale has no zero.
    canvas->setRange({1, 5, -3, 3});
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 1, samplingWaitMs);
    QVERIFY(at(2, 0));
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Linear}, {0.1, 10, -3, 3}));
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 1, samplingWaitMs);
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {0.1, 10, 0.1, 10}));
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.isEmpty(), samplingWaitMs);

    // The edge of a half-plane along an axis reports no overlap or limit.
    QVERIFY(canvas->setAxes({}, {-4, 4, -4, 4}));
    plots.restoreState(plotRows({QStringLiteral("y > 0")}), plots.viewState());
    QTRY_VERIFY_WITH_TIMEOUT(settled() && canvas->m_intersections.size() == 1, samplingWaitMs);
    QVERIFY(at(0, 0));
    QVERIFY(plots.m_intersectionMessage->text().isEmpty());

    // At the pole, the radius is zero. Each dot is next to its own line, also
    // at the end of a long readout.
    plots.restoreState(plotRows({QStringLiteral("y = sin(x)"), QStringLiteral("r = 2*cos(theta)")}), plots.viewState());
    QTRY_VERIFY_WITH_TIMEOUT(settled() && at(0, 0) && at(2, 0), samplingWaitMs);
    plots.click(0, 0);
    QVERIFY(canvas->m_intersectionSelection);
    const QString readout = canvas->intersectionReadout(*canvas->m_intersectionSelection, &colors);
    lines = readout.split(u'\n');
    QCOMPARE(lines.count(canvas->approximate(QStringLiteral("r"), QStringLiteral("0"))), 2);
    QCOMPARE(lines.size(), colors.size());
    QCOMPARE(lines.mid(lines.size() - 2), QStringList({QStringLiteral("     X axis"), QStringLiteral("     Y axis")}));
    const QImage image = canvas->grab().toImage();
    const QRectF box = canvas->readoutRect(plotPixel(canvas, 0, 0), readout, true);
    QVERIFY(!box.isEmpty());
    constexpr double padding = 6;
    const double lineHeight = (box.height() - 2 * padding) / double(lines.size());
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (!colors.at(i).isValid())
            continue;
        const QPointF dot(box.left() + padding + 3, box.top() + padding + (double(i) + 0.5) * lineHeight);
        QCOMPARE(image.pixelColor((dot * image.devicePixelRatio()).toPoint()).rgb(), colors.at(i).rgb());
    }

    plots.m_intersectionButton->click();
    QVERIFY(canvas->m_intersections.isEmpty());
}

void TestPlotsUi::plots_intersections_recalculate()
{
    TracePlot plots({QStringLiteral("y = x"), QStringLiteral("y = a")});
    auto* canvas = plots.canvas;
    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    plots.calculator.setVariable(QStringLiteral("a"), Quantity(1), Variable::UserDefined);
    plots.calculator.registerGlobalUserVariable(QStringLiteral("a"));
    plots.calculator.setAllowGlobalUserDefinitionsOverride(true);
    plots.setEvaluator(&plots.calculator, AngleMode::Radian);
    intersections->click();
    const auto at = [&](double value) {
        const auto found = betweenCurves(plots.canvas->m_intersections);
        return found.size() == 1 && QLineF(found.first().coordinates, {value, value}).length() < 1e-9;
    };
    QTRY_VERIFY(at(1));
    plots.click(1, 1);
    QVERIFY(canvas->m_intersectionSelection);
    plots.calculator.setVariable(QStringLiteral("a"), Quantity(2), Variable::UserDefined);
    plots.setEvaluator(&plots.calculator, AngleMode::Radian);
    QVERIFY(canvas->m_intersections.isEmpty());
    QVERIFY(!canvas->m_intersectionSelection);
    QTRY_VERIFY(at(2));

    auto* row = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).last();
    auto* visible = row->parentWidget()->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
    visible->setChecked(false);
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.m_intersectionSearch, samplingWaitMs);
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
    visible->setChecked(true);
    QTRY_VERIFY(at(2));
    row->setText(QStringLiteral("y = 0"));
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
    QTRY_VERIFY(at(0));
    plots.removeExpression(row->parentWidget());
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.m_intersectionSearch, samplingWaitMs);
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
}

void TestPlotsUi::plots_intersections_navigation_and_state()
{
    TracePlot plots({QStringLiteral("y = x"), QStringLiteral("y = 1/x")});
    auto* canvas = plots.canvas;
    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    intersections->click();
    QTRY_COMPARE(betweenCurves(plots.canvas->m_intersections).size(), 2);
    plots.click(1, 1);
    QVERIFY(canvas->m_intersectionSelection);
    const auto original = *canvas->m_intersectionSelection;
    scrollPlot(canvas, plotPixel(canvas, 1, 1), 120);
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.m_intersectionSearch, samplingWaitMs);
    QVERIFY(canvas->inspectedIntersection());
    QCOMPARE(canvas->m_intersectionSelection->x, original.x);
    canvas->setRange({2, 6, 2, 6});
    QVERIFY(!canvas->inspectedIntersection());
    QVERIFY(canvas->m_intersectionSelection);
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {0.01, 100, 0.01, 100}));
    QTRY_COMPARE(canvas->m_intersections.size(), 1);
    QVERIFY(canvas->inspectedIntersection());
    QCOMPARE(canvas->m_intersectionSelection->y, original.y);

    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.m_intersectionSearch, samplingWaitMs);
    const quint32 pass = plots.m_samplingPass;
    chooseGrid(plots, Settings::PlotsGridPolar);
    QCOMPARE(plots.m_samplingPass, pass);
    QVERIFY(!plots.m_intersectionSearch);
    QVERIFY(plots.findChild<QPushButton*>(QStringLiteral("plotResetView"))->isEnabled());
    plots.findChild<QPushButton*>(QStringLiteral("plotResetView"))->click();
    QVERIFY(intersections->isChecked());
    auto* fit = plots.findChild<QPushButton*>(QStringLiteral("plotFitCurves"));
    QTRY_VERIFY(fit->isEnabled());
    fit->click();
    QVERIFY(intersections->isChecked());

    TracePlot restored({});
    restored.restoreState(plots.expressions(), plots.viewState());
    auto* restoredButton = restored.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    QVERIFY(restoredButton->isChecked());
    QTRY_COMPARE(betweenCurves(restored.canvas->m_intersections).size(), 1);
}

void TestPlotsUi::plots_intersections_overlap_and_dismiss()
{
    TracePlot plots({QStringLiteral("y = x^2"), QStringLiteral("y = 1e-12")});
    auto* canvas = plots.canvas;
    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    intersections->click();
    // Where the curves meet, and where each one meets an axis.
    QTRY_COMPARE(canvas->m_intersections.size(), 4);
    QCOMPARE(betweenCurves(plots.canvas->m_intersections).size(), 2);
    // QPointF would compare them as equal.
    QVector<std::pair<double, double>> selected;
    for (int i = 0; i < 5; ++i) {
        plots.click(0, 0);
        QVERIFY(canvas->m_intersectionSelection);
        const QPointF point = canvas->m_intersectionSelection->coordinates;
        QCOMPARE(selected.indexOf(std::pair(point.x(), point.y())), i == 4 ? 0 : -1);
        selected.append({point.x(), point.y()});
    }
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(!canvas->inspectedIntersection());
    QTest::keyClick(canvas, Qt::Key_Space);
    QVERIFY(canvas->inspectedIntersection());

    auto* row = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).last();
    row->setText(QStringLiteral("y = x*x"));
    QTRY_VERIFY_WITH_TIMEOUT(plots.m_intersectionNotices.overlap, samplingWaitMs);
    QVERIFY(!anyOffAxes(canvas->m_intersections));
    QVERIFY(plots.m_intersectionMessage->isVisible());
    intersections->click();
    QVERIFY(!plots.m_intersectionMessage->isVisible());
    QVERIFY(!canvas->inspectedIntersection());
}

void TestPlotsUi::plots_intersections_cancel()
{
    TracePlot plots({QStringLiteral("y = sin(100*x)"), QStringLiteral("y = 0"), QStringLiteral("y = x/5")});
    auto* canvas = plots.canvas;
    auto* intersections = plots.findChild<QPushButton*>(QStringLiteral("plotIntersections"));
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    intersections->click();
    QVERIFY(plots.m_intersectionSearch);
    plots.advanceIntersections();
    if (plots.m_intersectionSearch)
        QVERIFY(plots.m_intersectionTimer.isActive());
    intersections->click();
    QVERIFY(!plots.m_intersectionSearch && !plots.m_intersectionTimer.isActive());
    QVERIFY(canvas->m_intersections.isEmpty());

    intersections->click();
    QVERIFY(plots.m_intersectionSearch);
    plots.hide();
    QVERIFY(!plots.m_intersectionSearch && !plots.m_intersectionTimer.isActive());
    plots.show();
    QTRY_VERIFY(plots.m_intersectionSearch || !canvas->m_intersections.isEmpty());
    intersections->click();

    intersections->click();
    QVERIFY(plots.m_intersectionSearch);
    auto* row = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).first();
    row->setText(QStringLiteral("y = 7"));
    QVERIFY(!plots.m_intersectionSearch && !plots.m_intersectionTimer.isActive());
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending() && !plots.m_intersectionSearch, samplingWaitMs);
    QCOMPARE(canvas->m_intersections.size(), 1);
    QCOMPARE(canvas->m_intersections.first().coordinates, QPointF(0, 0));
}

void TestPlotsUi::plots_intersections_format_small_numbers()
{
    auto* settings = Settings::instance();
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingComma;
    settings->applyNumberFormatStyle();
    settings->resultPrecision = 3;
    TracePlot plots({QStringLiteral("y = x^2"), QStringLiteral("y = 1,5625e-28")},
                    AngleMode::Radian, {1e-14, 2e-14, 1e-28, 4e-28}, {PlotScale::Log10, PlotScale::Log10});
    auto* canvas = plots.canvas;
    plots.m_intersectionButton->click();
    QTRY_COMPARE(canvas->m_intersections.size(), 1);
    plots.click(1.25e-14, 1.5625e-28);
    QVERIFY(canvas->inspectedIntersection());
    QVERIFY(canvas->accessibleDescription().contains(QStringLiteral("1,563e") + UnicodeChars::MinusSign + u"28"));
    QTest::keyClick(canvas, Qt::Key_F10, Qt::ShiftModifier);
    QMenu* menu = canvas->findChild<QMenu*>(QStringLiteral("plotIntersectionMenu"));
    QVERIFY(menu);
    QAction* coordinates = directMenuActionWithText(menu, QStringLiteral("Copy y"));
    QVERIFY(coordinates);
    coordinates->trigger();
    const QString value = QApplication::clipboard()->text();
    QVERIFY(value.contains(MathDsl::CommaSep));
    plots.calculator.setExpression(plots.calculator.autoFix(value));
    QVERIFY(std::abs(PlotSampler::valueOf(plots.calculator.evalNoAssign()) / 1.5625e-28 - 1) < 1e-12);
    menu->hide();
}

void TestPlotsUi::plots_intersections_follow_overlap_changes()
{
    TracePlot plots({QStringLiteral("r = a"), QStringLiteral("(cos(t); sin(t))")}, AngleMode::Radian, {-2, 2, -2, 2});
    auto* canvas = plots.canvas;
    auto* intersections = plots.m_intersectionButton;
    plots.calculator.registerGlobalUserVariable(QStringLiteral("a"));
    plots.calculator.setAllowGlobalUserDefinitionsOverride(true);
    const auto setRadius = [&](const char* value) {
        plots.calculator.setVariable(QStringLiteral("a"), Quantity(HNumber(value)), Variable::UserDefined);
        plots.setEvaluator(&plots.calculator, AngleMode::Radian);
    };
    const auto settled = [&] { return !plots.samplingPending() && !plots.m_intersectionSearch; };
    const auto message = [&] { return plots.m_intersectionMessage->text(); };
    const auto overlaps = [&] {
        return settled() && plots.m_intersectionNotices.overlap && plots.m_intersectionNotices.reasons == 0
            && !anyOffAxes(canvas->m_intersections) && message() == QStringLiteral("Some curves overlap.");
    };
    const auto quiet = [&](qsizetype markers = 0) {
        return settled() && !plots.m_intersectionNotices.overlap && plots.m_intersectionNotices.reasons == 0
            && betweenCurves(canvas->m_intersections).size() == markers && message().isEmpty();
    };
    const auto cleared = [&] {
        return !plots.m_intersectionNotices.overlap && message().isEmpty() && !anyOffAxes(canvas->m_intersections);
    };
    setRadius("1");
    intersections->click();
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);

    // A change that no chart can show ends the overlap.
    setRadius("1.000000000001");
    QVERIFY(cleared());
    QTRY_VERIFY_WITH_TIMEOUT(quiet(), samplingWaitMs);
    setRadius("1");
    QVERIFY(cleared());
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);

    const auto rows = plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    auto* visible = rows.last()->parentWidget()->findChild<QCheckBox*>(QStringLiteral("plotCurveVisible"));
    visible->setChecked(false);
    QVERIFY(cleared());
    QTRY_VERIFY_WITH_TIMEOUT(quiet(), samplingWaitMs);
    visible->setChecked(true);
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);

    // The grid only changes what is behind the curves.
    for (const auto mode : {Settings::PlotsGridPolar, Settings::PlotsGridNone, Settings::PlotsGridCartesian}) {
        chooseGrid(plots, mode);
        QVERIFY(overlaps());
    }
    for (const PlotRange& range : {PlotRange{-1.5, 2.5, -2, 2}, PlotRange{0.99, 1.01, -0.01, 0.01},
                                   PlotRange{-20, 20, -20, 20}, PlotRange{-20, 20, -1.2, 1.2}}) {
        canvas->setRange(range);
        QVERIFY(cleared());
        QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);
    }
    for (const QSize size : {QSize(420, 900), QSize(1100, 460), QSize(820, 630)}) {
        plots.resize(size);
        QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);
    }
    canvas->setRange({2, 3, 2, 3});
    QTRY_VERIFY_WITH_TIMEOUT(quiet(), samplingWaitMs);
    QVERIFY(canvas->setAxes({PlotScale::Log10, PlotScale::Log10}, {0.1, 10, 0.1, 10}));
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);
    QVERIFY(canvas->setAxes({}, {-2, 2, -2, 2}));
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);

    plots.toggle->setChecked(true);
    plots.click(std::sqrt(0.5), std::sqrt(0.5));
    QVERIFY(canvas->m_tracePoint);
    QVERIFY(overlaps());
    for (int i = 0; i < 3; ++i) {
        intersections->click();
        QVERIFY(cleared());
        QVERIFY(!plots.m_intersectionSearch);
        intersections->click();
        QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);
    }

    rows.last()->setText(QStringLiteral("(cos(t); sin(t) + 0.5)"));
    QVERIFY(cleared());
    QTRY_VERIFY_WITH_TIMEOUT(quiet(2), samplingWaitMs);
    rows.last()->setText(QStringLiteral("(cos(-t); sin(-t))"));
    QVERIFY(cleared());
    QTRY_VERIFY_WITH_TIMEOUT(overlaps(), samplingWaitMs);
}

void TestPlotsUi::plots_intersections_survive_rapid_changes()
{
    const QStringList expressions{QStringLiteral("r = 1"), QStringLiteral("r = 1 + 1e-12*cos(theta)"),
                                  QStringLiteral("(cos(t); sin(t)); 0 <= t <= 1"), QStringLiteral("y = x")};
    TracePlot plots(expressions);
    auto* canvas = plots.canvas;
    plots.m_intersectionButton->click();
    const auto settled = [&] { return !plots.samplingPending() && !plots.m_intersectionSearch; };
    // Every kind of step of the search gets interrupted.
    for (int i = 0; i < 40; ++i) {
        const double half = 1.2 + 0.1 * (i % 13);
        const double shift = 0.05 * (i % 7);
        canvas->setRange({-half + shift, half + shift, -half, half});
        QElapsedTimer waited;
        waited.start();
        while (waited.elapsed() < i * 3 && !settled())
            QTest::qWait(1);
        if (i % 9 == 4) {
            plots.m_intersectionButton->click();
            QVERIFY(!plots.m_intersectionSearch && canvas->m_intersections.isEmpty());
            plots.m_intersectionButton->click();
        }
    }
    canvas->setRange({-2, 2, -2, 2});
    QTRY_VERIFY_WITH_TIMEOUT(settled(), samplingWaitMs);

    TracePlot fresh(expressions, AngleMode::Radian, {-2, 2, -2, 2});
    fresh.m_intersectionButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(!fresh.samplingPending() && !fresh.m_intersectionSearch, samplingWaitMs);
    QVERIFY(fresh.m_intersectionNotices.overlap);
    QCOMPARE(plots.m_intersectionNotices.overlap, fresh.m_intersectionNotices.overlap);
    QCOMPARE(plots.m_intersectionNotices.reasons, fresh.m_intersectionNotices.reasons);
    // The poles, where the first two meet, and where the line crosses each.
    // The first two also cross the horizontal axis twice, and the line once.
    QCOMPARE(fresh.canvas->m_intersections.size(), 11);
    QCOMPARE(canvas->m_intersections.size(), 11);
    for (const auto& point : std::as_const(canvas->m_intersections)) {
        QVERIFY(std::any_of(fresh.canvas->m_intersections.cbegin(), fresh.canvas->m_intersections.cend(),
            [&](const auto& other) { return QLineF(point.coordinates, other.coordinates).length() < 1e-14; }));
    }
}

void TestPlotsUi::plots_intersections_publish_only_changes()
{
    struct Paints : QObject {
        int count = 0;
        bool eventFilter(QObject*, QEvent* event) override
        {
            count += event->type() == QEvent::Paint;
            return false;
        }
    };
    // Two curves too close to tell apart take a long search, without a find.
    // They only meet the axes.
    TracePlot plots({QStringLiteral("x^2 + y^2 = 1"), QStringLiteral("x^2 + y^2 = 1 + 1e-12")},
                    AngleMode::Radian, {-2, 2, -2, 2});
    QTRY_VERIFY_WITH_TIMEOUT(!plots.samplingPending(), samplingWaitMs);
    auto* canvas = plots.canvas;
    plots.m_intersectionButton->click();
    QVERIFY(plots.m_intersectionSearch);
    plots.m_intersectionTimer.stop();
    QTest::qWait(50);
    Paints paints;
    canvas->installEventFilter(&paints);
    int slices = 0;
    int changes = 0;
    while (plots.m_intersectionSearch && slices < 2000) {
        const qsizetype markers = canvas->m_intersections.size();
        plots.advanceIntersections();
        plots.m_intersectionTimer.stop();
        ++slices;
        changes += canvas->m_intersections.size() != markers;
        QCoreApplication::sendPostedEvents();
    }
    QVERIFY(!plots.m_intersectionSearch);
    QVERIFY(slices - changes > 3);
    QTest::qWait(50);
    QVERIFY2(paints.count <= changes + 2, qPrintable(QStringLiteral("%1 paints in %2 slices, %3 with changes")
                                                         .arg(paints.count).arg(slices).arg(changes)));
    QVERIFY(betweenCurves(plots.canvas->m_intersections).isEmpty());
    canvas->removeEventFilter(&paints);

    plots.findChildren<QLineEdit*>(QStringLiteral("plotExpression")).last()->setText(QStringLiteral("y = x"));
    QTRY_COMPARE_WITH_TIMEOUT(betweenCurves(plots.canvas->m_intersections).size(), 2, samplingWaitMs);
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestPlotsUi>(argc, argv);
}

#include "testplotsui.moc"
