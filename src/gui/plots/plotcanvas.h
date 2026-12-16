// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTCANVAS_H
#define GUI_PLOTCANVAS_H

#include "base/anglemode.h"
#include "core/session/plotsession.h"
#include "core/settings/settings.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotintersections.h"
#include "gui/plots/plotpolargridsettings.h"
#include "gui/plots/plotticks.h"
#include "gui/plots/plottrace.h"
#include "gui/theme/tooltipstyleutils.h"

#include <QElapsedTimer>
#include <QImage>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTimer>
#include <QTransform>
#include <QVector>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QJsonObject;
class QMenu;

class PlotCanvas : public QWidget {
    Q_OBJECT

public:
    explicit PlotCanvas(QWidget* parent);
    ~PlotCanvas() override;

    // Areas show the curves and the grid through them.
    static constexpr double defaultFillOpacity = 0.3;
    // The width of a curve, in pixels. A focused curve is wider.
    static constexpr double defaultLineWidth = PlotSession::defaultLineWidth;

    // An end of a parametric curve: filled where the interval of its
    // parameter includes it, and open where it does not.
    struct Endpoint {
        QPointF point;
        bool included = true;
    };

    // All points, rectangles and polygons of a curve are in the transformed
    // coordinates of the scales of the view.
    struct Curve {
        int style;
        // For a graph, points with growing X, with a NaN Y between parts that
        // must not be joined. For a contour, polylines in any direction, each
        // followed by a point with NaN coordinates. A contour polyline with a
        // single point draws a dot.
        QVector<QPointF> samples;
        bool contour = false;
        // Rectangles and polygons in plot coordinates, filled with the curve
        // color at the fill opacity, where a relation holds: an equation such
        // as 0 = 0, or an inequality such as y < sin(x).
        QVector<QRectF> areas;
        QVector<QPolygonF> polygons;
        // The color of the curve, or the color of its style if not valid.
        QColor color = {};
        double fillOpacity = defaultFillOpacity;
        double lineWidth = defaultLineWidth;
        // Contour polylines drawn dashed, for the parts of the boundary of an
        // inequality that are not part of its region, as for y < sin(x), and
        // open circles for its single points left out. The samples draw the
        // other parts.
        QVector<QPointF> dashedSamples;
        // For a parametric curve, whose contour polylines follow its
        // parameter: arrows along the curve that point the way the parameter
        // grows, and markers at the ends of the curve.
        bool directionArrows = false;
        std::optional<Endpoint> startPoint;
        std::optional<Endpoint> endPoint;
        QVector<Endpoint> componentStarts;
        QVector<Endpoint> componentEnds;
        bool restricted = false;
        QVector<QPointF> isolatedPoints;
    };

    // What the axes show, to change it from there or to restore it.
    class AxesState {
        friend class PlotCanvas;
        struct ResizeReference {
            PlotRange view;
            double graphWidth;
        };
        PlotScales scales;
        PlotRange view;
        std::optional<QRectF> equalGraph;
        std::optional<ResizeReference> resizeReference;
        std::optional<PlotRange> restoredView;
        QSize size;
    };

    static QPen curvePen(int style, const QPalette& palette);
    // The pen of a curve, in its own color and width.
    static QPen curvePen(const Curve& curve, const QPalette& palette);
    // The bounds of the view in original coordinates, as the axes show them.
    PlotRange range() const;
    // The bounds of the view in transformed coordinates, where the curves
    // lie. The same as the range on linear axes.
    PlotRange view() const { return m_view; }
    PlotScales scales() const { return m_scales; }
    QRectF graphRect() const;
    void setEqualAxes(bool enabled);
    // Shows the bounds, in original coordinates, if they suit the scales.
    void setRange(const PlotRange& range);
    // Changes the scales of the axes. An axis that changes its scale takes
    // the bounds PlotAxis::boundsFor() gives. The other axis keeps its view.
    void setScales(const PlotScales& scales);
    // Shows the bounds with the scales, if they suit them. Returns whether
    // it did.
    bool setAxes(const PlotScales& scales, const PlotRange& range);
    // The same, as a change of the axes as they were.
    bool setAxes(const PlotScales& scales, const PlotRange& range, const AxesState& from);
    AxesState axesState() const;
    void restoreAxes(const AxesState& state);
    // Applies a navigation change in transformed coordinates.
    void navigateTo(PlotRange view);
    // Shows the default bounds of the scales.
    void resetView();
    QJsonObject viewState() const;
    void restoreViewState(const QJsonObject& state, bool equalAxes = false);
    void refreshGraphLayout();
    void setCurves(QVector<Curve> curves, int focusedStyle);
    Settings::PlotsGrid grid() const { return m_grid; }
    void setGrid(Settings::PlotsGrid grid);
    const PlotPolarGridSettings& polarGridSettings() const { return m_polarGridSettings; }
    void setPolarGridSettings(const PlotPolarGridSettings& settings);
    // The angle unit of the labels of the polar grid.
    void setAngleUnit(char angleUnit);
    // Whether the polar grid is chosen, but not shown, since circles around
    // the origin need linear axes.
    bool polarGridSuspended() const { return m_grid == Settings::PlotsGridPolar && !m_scales.linear(); }
    // The toolbar's bounds in canvas coordinates.
    void setToolbarRect(const QRect& rect);
    void setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme);
    void setTracing(bool enabled);
    struct IntersectionLabel {
        int id;
        int row;
        QColor color;
    };
    void setIntersectionMode(bool enabled);
    void setIntersections(QVector<PlotIntersections::Point> points);
    void setIntersectionLabels(QVector<IntersectionLabel> labels);
    void invalidateIntersectionSelection(std::optional<int> style);
    bool dismissIntersection();

    void setTraceSelected(bool selected) { m_traceSelected = selected; }
    void setTracePoint(std::optional<PlotTrace::Result> point, QColor color = {}, bool candidate = false);

signals:
    void viewChanged();
    void graphSizeChanged();
    void colorsChanged();
    void traceMoved(const QPointF& point);
    void traceClicked(const QPointF& point);
    void traceLeft();
    void traceStep(int pixels);
    void traceExited();
    void intersectionSelected();

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    friend class TestPlotsUi;

    // An axis label as the canvas draws it: its text, where its baseline
    // starts, and the rectangle the text covers.
    struct AxisLabel {
        Qt::Orientation axis;
        QString text;
        QPointF origin;
        QRectF rect;
        // With exponents drawn as raised digits, on a logarithmic axis.
        bool scripted = false;
        // The power of ten that the other labels of the axis share, as in
        // ×10¹⁰⁰, which they show coefficients of.
        bool multiplier = false;
    };
    // The labels of both axes, without two labels of one axis overlapping.
    // A label of a logarithmic axis that does not fit is left out, never
    // cut short.
    QList<AxisLabel> axisLabels() const;
    QList<AxisLabel> axisLabels(const QRectF& graph, const QList<PlotTick>& xTicks, const QList<PlotTick>& yTicks,
                                const QFontMetrics& metrics) const;
    // The lines and labels of the polar grid, ready to draw.
    struct PolarGridLayout;
    const PolarGridLayout& polarGridLayout(const QRectF& graph, double devicePixelRatio,
                                           const QList<QRectF>& occupied);
    void drawPolarGridLines(QPainter& painter, const QRectF& graph, const PolarGridLayout& layout) const;
    void drawPolarGridLabels(QPainter& painter, const PolarGridLayout& layout) const;
    bool equalAxesActive() const { return m_equalAxes && m_scales.canHaveEqualAxes(); }
    QRectF naturalGraphRect(const PlotScales& scales, const PlotRange& view) const;
    void applyView(const PlotScales& scales, const PlotRange& view,
                   std::optional<Qt::Orientation> fixedAxis = std::nullopt);
    void applyEqualView(const PlotScales& scales, const PlotRange& view,
                        const std::function<PlotAxis::Viewport(const QRectF&)>& layout, bool rememberScale = true);
    void setViewport(const PlotScales& scales, const PlotRange& view,
                     std::optional<QRectF> graph = std::nullopt, bool rememberScale = true);
    void pan(const PlotRange& view, const QPointF& offset);
    void zoom(double factor, Qt::KeyboardModifiers modifiers,
              std::optional<QPointF> anchor = std::nullopt);
    void zoomEqual(double factor, std::optional<QPointF> anchor, const QRectF& graph);
    void showPlotToolTip(const QString& text, const QPoint& globalPosition, int durationMs);
    void retranslate();
    void updatePlot();
    // On the screen, large curves can show as they were painted for another
    // view, until they are painted for this one.
    void paintPlot(QPainter& painter, bool onScreen);
    // Paints a part of the curves, whatever the painter last painted.
    using CurveJob = std::function<void(QPainter&)>;
    // The steps that paint the curves, for a painter with this device
    // transform, where they show in this part of the graph. Bounds, if given,
    // grows to hold all that they paint.
    std::vector<CurveJob> curveJobs(const QRectF& graph, const QRectF& part, const QTransform& device,
                                    double devicePixelRatio, QRectF* bounds = nullptr) const;
    struct LayerKey {
        PlotRange view;
        PlotScales scales;
        QRectF graph;
        QSize size;
        double devicePixelRatio;
        quint64 revision;

        bool operator==(const LayerKey& other) const
        {
            return view == other.view && scales == other.scales && graph == other.graph && size == other.size
                && devicePixelRatio == other.devicePixelRatio && revision == other.revision;
        }
    };
    // The curves alone, as painted for a view.
    struct CurveLayer {
        LayerKey key;
        QImage image;
        // Where the image has anything.
        QRectF bounds;
    };
    struct LayerBuild {
        CurveLayer layer;
        std::vector<CurveJob> jobs;
        size_t next = 0;
    };
    LayerKey layerKey(const QRectF& graph, double devicePixelRatio) const;
    void paintCurveLayer(QPainter& painter, const QRectF& graph);
    // Paints the layer where its view lies in the current one, and the rest
    // of the graph as it is. Returns false, without painting anything, where
    // that would not look right.
    bool paintLayerPreview(QPainter& painter, const LayerKey& key) const;
    // Goes on painting the layer, for this long or to its end. Returns
    // whether that is done.
    bool buildCurveLayer(const LayerKey& key, int timeMs);
    void continueCurveLayer();
    void dropCurveLayer();
    std::optional<QPointF> traceMarker() const;
    QRectF traceReadoutRect(const QPointF& marker) const;
    QRectF readoutRect(const QPointF& marker, const QString& text, bool allowOverlay = false) const;
    void paintReadout(QPainter& painter, const QRectF& rect, const QString& text) const;
    QString polarParameter(QString value) const;
    static QString approximate(const QString& name, const QString& value);
    static void addCopyAction(QMenu* menu, const QString& label, const QString& value);
    static QString coordinatePair(const QString& x, const QString& y);
    const PlotIntersections::Point* inspectedIntersection() const;
    QVector<int> intersectionsAt(const QPointF& position) const;
    bool inspectIntersection(const QPointF& position, bool select);
    bool inspectionKey(QKeyEvent* event);
    bool intersectionMenu(QContextMenuEvent* event);
    QString intersectionReadout(const PlotIntersections::Point& point, QVector<QColor>* colors = nullptr) const;
    static QStringList intersectedAxes(const PlotIntersections::Point& point);
    QColor axisColor() const;
    void paintIntersections(QPainter& painter, const QRectF& graph) const;
    void clearIntersectionHover();
    void refreshTraceText();
    void paintTrace(QPainter& painter, const QRectF& graph) const;

    PlotScales m_scales;
    // In transformed coordinates, so that navigation keeps steps of the
    // same size on the screen without rounding through the original ones.
    PlotRange m_view;
    bool m_equalAxes = false;
    // Keep the drawn rectangle through deactivation, until the view or layout changes.
    std::optional<QRectF> m_equalGraph;
    // Reuse the same center and scale through a series of layout changes.
    std::optional<AxesState::ResizeReference> m_resizeReference;
    // A restored view, which each layout fits until someone moves the view.
    // The first layouts can be far smaller than the last, and keeping their
    // scale would show far more than was saved.
    std::optional<PlotRange> m_restoredView;
    QVector<Curve> m_curves;
    quint64 m_curveRevision = 0;
    // Painting the curves takes long enough to notice.
    bool m_heavyCurves = false;
    std::optional<CurveLayer> m_curveLayer;
    std::unique_ptr<LayerBuild> m_layerBuild;
    // The layer that the last paint needed.
    std::optional<LayerKey> m_wantedLayer;
    QTimer m_layerTimer;
    QElapsedTimer m_viewMoved;
    PlotRange m_dragView;
    QPointF m_dragOrigin;
    bool m_dragging = false;
    bool m_tracePressed = false;
    bool m_tracing = false;
    bool m_traceSelected = false;
    bool m_traceCandidate = false;
    std::optional<PlotTrace::Result> m_tracePoint;
    QColor m_traceColor;
    QString m_traceText;
    QRect m_toolbarRect;
    // Trace updates repaint the overlay more often than the chart changes.
    QPixmap m_traceBackground;
    bool m_intersectionsEnabled = false;
    mutable QPixmap m_intersectionRing;
    mutable qint64 m_intersectionRingPalette = 0;
    QVector<PlotIntersections::Point> m_intersections;
    QVector<IntersectionLabel> m_intersectionLabels;
    std::optional<PlotIntersections::Point> m_intersectionSelection;
    std::optional<PlotIntersections::Point> m_intersectionHover;
    bool m_keyboardFocus = false;
    Settings::PlotsGrid m_grid = Settings::PlotsGridNone;
    PlotPolarGridSettings m_polarGridSettings;
    char m_angleUnit = AngleMode::Default;
    // Kept until something it depends on changes, while a polar grid shows.
    std::unique_ptr<PolarGridLayout> m_polarGridLayout;
    int m_focusedStyle = -1;
    ToolTipStyleUtils::PopupTheme m_toolTipTheme;
    QFrame* m_toolTipPopup = nullptr;
    QLabel* m_toolTipLabel = nullptr;
    QTimer m_toolTipTimer;
};

#endif
