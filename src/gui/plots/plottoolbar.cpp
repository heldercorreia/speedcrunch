// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plottoolbar.h"

#include "gui/theme/oklchutils.h"
#include "gui/plots/plotcanvas.h"

#include <QEvent>
#include <QEnterEvent>
#include <QFocusEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>
#include <utility>

namespace {

constexpr qreal toolbarScale = 0.70;
constexpr int scaled(int pixels) { return int(pixels * toolbarScale + 0.5); }

constexpr int canvasInset = scaled(7);
constexpr int toolbarPadding = scaled(5);
constexpr int buttonWidth = scaled(34);
constexpr int buttonHeight = scaled(29);
constexpr int minimumButtonHeight = scaled(24);
constexpr int maximumIconExtent = scaled(21);
constexpr qreal toolbarOpacity = 0.90;
constexpr qreal toolbarBorderWidth = 1.0;
constexpr auto toolbarBorderColorRole = QPalette::WindowText;
constexpr qreal toolbarBorderOpacity = 0.30;

QColor withOpacity(QColor color, qreal opacity)
{
    color.setAlphaF(opacity);
    return color;
}

void drawToolIcon(QPainter& painter, PlotToolbar::Tool tool)
{
    // All icons use the same 24-by-24 coordinate space, centered at (0, 0).
    switch (tool) {
    case PlotToolbar::FitCurves:
        for (int corner = 0; corner < 4; ++corner) {
            painter.drawLine(QPointF(3, 3), QPointF(8, 8));
            painter.drawPolyline(QPolygonF({{3.5, 8}, {8, 8}, {8, 3.5}}));
            painter.rotate(90);
        }
        break;
    case PlotToolbar::ResetView:
        painter.drawPolyline(QPolygonF({{-10, -1}, {0, -9}, {10, -1}}));
        painter.drawPolyline(QPolygonF({{-8, -2.5}, {-8, 8}, {-2.5, 8}, {-2.5, 2.5},
                                       {2.5, 2.5}, {2.5, 8}, {8, 8}, {8, -2.5}}));
        break;
    case PlotToolbar::EqualAxes:
        painter.drawPolyline(QPolygonF({{-9, -3}, {-6, -6}, {-6, 6}}));
        painter.drawPoint(QPointF(0, -2.5));
        painter.drawPoint(QPointF(0, 2.5));
        painter.drawPolyline(QPolygonF({{3, -3}, {6, -6}, {6, 6}}));
        break;
    case PlotToolbar::Trace: {
        QPainterPath curve(QPointF(-9.5, 6));
        curve.cubicTo(-6, 6, -7, -7, -3.5, -7);
        curve.cubicTo(0.5, -7, -0.5, 7, 3.5, 7);
        curve.cubicTo(7, 7, 6, -4.5, 9.5, -5.5);
        painter.drawPath(curve);
        painter.setBrush(painter.pen().color());
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(0, 0), 2.6, 2.6);
        break;
    }
    case PlotToolbar::Intersections: {
        constexpr qreal radius = 6.5;
        constexpr qreal offset = 4;
        for (qreal x : {-offset, offset})
            painter.drawEllipse(QPointF(x, 0), radius, radius);
        const qreal crossingHeight = std::sqrt(radius * radius - offset * offset);
        painter.setBrush(painter.pen().color());
        painter.setPen(Qt::NoPen);
        for (qreal y : {-crossingHeight, crossingHeight})
            painter.drawEllipse(QPointF(0, y), 2.15, 2.15);
        break;
    }
    case PlotToolbar::AngleUnit:
        painter.drawPolyline(QPolygonF({{5, -8}, {-9, 7}, {10, 7}}));
        painter.drawArc(QRectF(-19, -3, 20, 20), 0, 47 * 16);
        break;
    case PlotToolbar::AxesAndGrid:
        painter.drawRoundedRect(QRectF(-8, -8, 16, 16), 1.8, 1.8);
        for (qreal offset : {-2.67, 2.67}) {
            painter.drawLine(QPointF(offset, -8), QPointF(offset, 8));
            painter.drawLine(QPointF(-8, offset), QPointF(8, offset));
        }
        break;
    }
}

class PlotToolButton : public QPushButton {
public:
    PlotToolButton(PlotToolbar::Tool tool, QWidget* parent)
        : QPushButton(parent), m_tool(tool)
    {
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_MacShowFocusRect, false);
        setAttribute(Qt::WA_Hover);
        setAttribute(Qt::WA_LayoutUsesWidgetRect);
        setFixedWidth(buttonWidth);
        setMinimumHeight(minimumButtonHeight);
        setMaximumHeight(buttonHeight);
    }

    QSize sizeHint() const override { return {buttonWidth, buttonHeight}; }
    QSize minimumSizeHint() const override { return {buttonWidth, minimumButtonHeight}; }

protected:
    void focusInEvent(QFocusEvent* event) override
    {
        if (event->reason() != Qt::ActiveWindowFocusReason)
            m_keyboardFocus = event->reason() == Qt::TabFocusReason
                || event->reason() == Qt::BacktabFocusReason
                || event->reason() == Qt::ShortcutFocusReason;
        QPushButton::focusInEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        m_keyboardFocus = false;
        QPushButton::mousePressEvent(event);
        update();
    }

    void paintEvent(QPaintEvent*) override
    {
        const QPalette& colors = palette();
        const QColor foreground = colors.color(QPalette::WindowText);
        const QColor accent = colors.color(QPalette::Highlight);
        const bool selected = isEnabled() && isChecked();
        QColor ink = selected
            ? legibleForegroundForBackground(accent, colors.color(QPalette::HighlightedText), 4.5)
            : foreground;
        if (!isEnabled())
            ink = withOpacity(foreground, 0.38);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF face = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        constexpr qreal radius = 8;
        QPainterPath button;
        button.addRoundedRect(face, radius, radius);
        if (isChecked()) {
            painter.fillPath(button, selected ? accent : withOpacity(foreground, 0.10));
            painter.strokePath(button, QPen(withOpacity(ink, 0.35)));
        }
        if (isEnabled() && (isDown() || underMouse()))
            painter.fillPath(button, withOpacity(ink, isDown() ? 0.20 : 0.10));
        if (hasFocus() && m_keyboardFocus) {
            const QColor ring = selected ? ink
                : legibleForegroundForBackground(colors.color(QPalette::Window), accent, 3.0);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(ring, 1, Qt::DashLine));
            painter.drawRoundedRect(face.adjusted(2, 2, -2, -2), radius - 2, radius - 2);
        }

        const qreal scale = qMin(maximumIconExtent, height() - 6) / 24.0;
        painter.translate(QRectF(rect()).center());
        painter.scale(scale, scale);
        painter.setPen(QPen(ink, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        drawToolIcon(painter, m_tool);
    }

private:
    PlotToolbar::Tool m_tool;
    bool m_keyboardFocus = false;
};

} // namespace

PlotToolbar::PlotToolbar(PlotCanvas* canvas)
    : QWidget(canvas->parentWidget()), m_canvas(canvas)
{
    setObjectName(QStringLiteral("plotToolbar"));
    setCursor(Qt::ArrowCursor);
    setAttribute(Qt::WA_NoMousePropagation);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(toolbarPadding, toolbarPadding, toolbarPadding, toolbarPadding);
    layout->setSpacing(scaled(2));
    const std::pair<Tool, const char*> tools[] = {
        {FitCurves, "plotFitCurves"},
        {ResetView, "plotResetView"},
        {EqualAxes, "plotEqualAxes"},
        {Trace, "plotTrace"},
        {Intersections, "plotIntersections"},
        {AngleUnit, "plotAngleUnit"},
        {AxesAndGrid, "plotAxisRange"}
    };
    for (const auto& [tool, name] : tools) {
        auto* button = new PlotToolButton(tool, this);
        button->setObjectName(QLatin1String(name));
        button->installEventFilter(this);
        m_buttons[tool] = button;
        layout->addWidget(button);
    }

    m_toolTipTimer.setSingleShot(true);
    connect(&m_toolTipTimer, &QTimer::timeout, this, &PlotToolbar::hideButtonToolTip);

    canvas->setMinimumHeight(qMax(canvas->minimumHeight(), minimumSizeHint().height() + 2 * canvasInset));
    canvas->installEventFilter(this);
    connect(canvas, &PlotCanvas::viewChanged, this, &PlotToolbar::updatePosition);
    connect(canvas, &PlotCanvas::graphSizeChanged, this, &PlotToolbar::updatePosition);
}

void PlotToolbar::updatePosition()
{
    const QRectF graph = m_canvas->graphRect();
    const QRectF room = graph.isEmpty() ? QRectF(m_canvas->rect()) : graph;
    const QSize preferred = sizeHint();
    const int width = preferred.width();
    const int height = qBound(minimumSizeHint().height(), qRound(room.height()) - 2 * canvasInset,
                              preferred.height());
    const int left = layoutDirection() == Qt::RightToLeft
        ? qRound(room.left()) + canvasInset : qRound(room.right()) - canvasInset - width;
    const int top = qRound(room.top()) + canvasInset;
    // Keep every button reachable if there is less room inside the plot frame.
    const int rightmost = qMax(canvasInset, m_canvas->width() - canvasInset - width);
    const int lowest = qMax(canvasInset, m_canvas->height() - canvasInset - height);
    const QRect rectOnCanvas(qBound(canvasInset, left, rightmost), qBound(canvasInset, top, lowest), width, height);
    setGeometry(rectOnCanvas.translated(m_canvas->pos()));
    m_canvas->setToolbarRect(rectOnCanvas);
}

void PlotToolbar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(withOpacity(palette().window().color(), toolbarOpacity));
    painter.setPen(QPen(withOpacity(palette().color(toolbarBorderColorRole), toolbarBorderOpacity),
                        toolbarBorderWidth));
    const qreal inset = toolbarBorderWidth / 2;
    painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), 13, 13);
}

void PlotToolbar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updatePosition();
}

void PlotToolbar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LayoutDirectionChange)
        updatePosition();
}

void PlotToolbar::setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_toolTipTheme = theme;
    ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
}

void PlotToolbar::showButtonToolTip(QWidget* button, const QPoint& globalPosition)
{
    const QString text = button->toolTip();
    if (text.isEmpty())
        return;
    if (!m_toolTipPopup) {
        m_toolTipPopup = ToolTipStyleUtils::createPopup(this, QStringLiteral("plotToolbarToolTip"),
                                                      QStringLiteral("plotToolbarToolTipLabel"),
                                                      Qt::PlainText, &m_toolTipLabel, true);
        ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
    }
    ToolTipStyleUtils::showPopup(m_toolTipPopup, m_toolTipLabel, text, button, globalPosition,
                                m_toolTipTheme.cornerRadius);
    const int duration = button->toolTipDuration();
    m_toolTipTimer.start(duration < 0 ? 10000 : duration);
}

void PlotToolbar::hideButtonToolTip()
{
    m_toolTipTimer.stop();
    if (m_toolTipPopup)
        m_toolTipPopup->hide();
}

bool PlotToolbar::event(QEvent* event)
{
    if (event->type() == QEvent::Hide || event->type() == QEvent::Move
        || event->type() == QEvent::WindowDeactivate) {
        hideButtonToolTip();
    }
    return QWidget::event(event);
}

bool PlotToolbar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_canvas) {
        if (event->type() == QEvent::Move || event->type() == QEvent::Resize)
            updatePosition();
    } else {
        auto* button = static_cast<QWidget*>(watched);
        switch (event->type()) {
        case QEvent::Enter:
            showButtonToolTip(button, static_cast<QEnterEvent*>(event)->globalPosition().toPoint());
            break;
        case QEvent::HoverMove:
            showButtonToolTip(button, button->mapToGlobal(static_cast<QHoverEvent*>(event)->position().toPoint()));
            break;
        case QEvent::ToolTip:
            showButtonToolTip(button, static_cast<QHelpEvent*>(event)->globalPos());
            return true;
        case QEvent::Leave:
        case QEvent::Hide:
        case QEvent::MouseButtonPress:
        case QEvent::KeyPress:
        case QEvent::Wheel:
            hideButtonToolTip();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
