// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTCANVAS_H
#define GUI_PLOTCANVAS_H

#include "core/settings.h"
#include "gui/tooltipstyleutils.h"

#include <QPen>
#include <QPointF>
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

    struct Curve {
        int style;
        QVector<QPointF> samples;
    };

    static QPen curvePen(int style, const QPalette& palette);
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
