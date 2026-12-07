// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTCANVAS_H
#define GUI_PLOTCANVAS_H

#include "core/settings.h"
#include "gui/tooltipstyleutils.h"

#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <optional>

class QJsonObject;

struct PlotRange {
    static constexpr double AxisLimit = 100;
    static constexpr double MinimumAxisSpan = 0.02;
    double xMin = -10;
    double xMax = 10;
    double yMin = -10;
    double yMax = 10;

    static bool validAxis(double minimum, double maximum);
    double width() const { return xMax - xMin; }
    double height() const { return yMax - yMin; }
    bool operator==(const PlotRange& other) const
    {
        return xMin == other.xMin && xMax == other.xMax && yMin == other.yMin && yMax == other.yMax;
    }
};

class PlotCanvas : public QWidget {
    Q_OBJECT

public:
    explicit PlotCanvas(QWidget* parent);

    // Areas show the curves and the grid through them.
    static constexpr double defaultFillOpacity = 0.3;
    // The width of a curve, in pixels. A focused curve is wider.
    static constexpr double defaultLineWidth = 2;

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
        // A boundary that is not part of the region, as of y < sin(x), is
        // dashed, and its single points are open.
        bool dashed = false;
        // Contour polylines drawn dashed in any case, for the parts of the
        // boundary of a chain such as -1 < x <= 1 that are not part of its
        // region, while the samples draw the other parts.
        QVector<QPointF> dashedSamples;
    };

    static QPen curvePen(int style, const QPalette& palette);
    // The pen of a curve, in its own color and width.
    static QPen curvePen(const Curve& curve, const QPalette& palette);
    PlotRange range() const { return m_range; }
    QRectF graphRect() const;
    void setRange(const PlotRange& range);
    QJsonObject viewState() const;
    void restoreViewState(const QJsonObject& state);
    void setCurves(QVector<Curve> curves, int focusedStyle);
    void setGrid(Settings::PlotsGrid grid);
    void setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme);

signals:
    void viewChanged();
    void colorsChanged();

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent*) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    void applyView(const PlotRange& range);
    void navigateTo(PlotRange range);
    void pan(const PlotRange& range, const QPointF& offset);
    void zoom(double factor, Qt::KeyboardModifiers modifiers,
              std::optional<QPointF> anchor = std::nullopt);
    void retranslate();

    PlotRange m_range;
    QVector<Curve> m_curves;
    PlotRange m_dragRange;
    QPointF m_dragOrigin;
    bool m_dragging = false;
    bool m_keyboardFocus = false;
    Settings::PlotsGrid m_grid = Settings::PlotsGridNone;
    int m_focusedStyle = -1;
    ToolTipStyleUtils::PopupTheme m_toolTipTheme;
    QFrame* m_toolTipPopup = nullptr;
    QLabel* m_toolTipLabel = nullptr;
    QTimer m_toolTipTimer;
};

#endif
