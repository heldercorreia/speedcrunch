// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotcanvas.h"

#include "base/mathdsl.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFrame>
#include <QLineF>
#include <QMenu>
#include <QPainter>

#include <cmath>

namespace {

constexpr double markerRadius = 4;
constexpr double readoutGap = 9;
constexpr double padding = 6;
constexpr int textFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWrapAnywhere;

}

void PlotCanvas::setTracing(bool enabled)
{
    m_tracing = enabled;
    m_tracePressed = false;
    m_traceBackground = {};
    setMouseTracking(enabled || m_intersectionsEnabled);
    if (!m_dragging)
        setCursor(enabled ? Qt::CrossCursor : Qt::OpenHandCursor);
    if (m_toolTipPopup) {
        m_toolTipTimer.stop();
        m_toolTipPopup->hide();
    }
    refreshTraceText();
    update();
}

void PlotCanvas::setTracePoint(std::optional<PlotTrace::Result> point, QColor color, bool candidate)
{
    if (!m_tracePoint && !point)
        return;
    m_tracePoint = std::move(point);
    m_traceColor = color;
    m_traceCandidate = candidate;
    refreshTraceText();
    update();
}

std::optional<QPointF> PlotCanvas::traceMarker() const
{
    if (!m_tracePoint)
        return std::nullopt;
    const QRectF graph = graphRect();
    const QPointF point = m_tracePoint->coordinates;
    if (!PlotAxis::representable(m_scales.x, point.x()) || !PlotAxis::representable(m_scales.y, point.y()))
        return std::nullopt;
    const QPointF screen = PlotTrace::View{m_view, graph, m_scales}.screen(point);
    return graph.contains(screen) ? std::optional(screen) : std::nullopt;
}

void PlotCanvas::refreshTraceText()
{
    m_traceText.clear();
    if (m_tracePoint && !m_traceCandidate) {
        const PlotTrace::Result& result = *m_tracePoint;
        QStringList lines;
        if (result.parameter) {
            QString parameter = PlotTrace::formatNumber(
                result.preciseParameter.value_or(PlotTrace::number(*result.parameter)), result.parameterError);
            if (result.kind == PlotEquation::Kind::Polar) {
                lines.append(approximate(QString(UnicodeChars::GreekSmallLetterTheta), polarParameter(parameter)));
            } else {
                lines.append(approximate(QStringLiteral("t"), parameter));
            }
        }
        const QPointF error = result.coordinateError;
        if (result.radius)
            lines.append(approximate(QStringLiteral("r"), PlotTrace::formatNumber(*result.radius, std::hypot(error.x(), error.y()))));
        if (result.polarAngle) {
            const double radians = std::atan2(std::hypot(error.x(), error.y()),
                                              std::hypot(result.coordinates.x(), result.coordinates.y()));
            const double unitError = radians * PlotParametric::fullTurn(m_angleUnit).upper
                / PlotParametric::fullTurn(AngleMode::Radian).upper;
            lines.append(approximate(QString(UnicodeChars::GreekSmallLetterTheta),
                                     polarParameter(PlotTrace::formatAngle(*result.polarAngle, m_angleUnit, unitError))));
        } else if (result.kind == PlotEquation::Kind::PolarRegion) {
            lines.append(tr("Angle is undefined at the origin"));
        }
        lines.append(approximate(QStringLiteral("x"), PlotTrace::formatNumber(result.x, error.x())));
        lines.append(approximate(QStringLiteral("y"), PlotTrace::formatNumber(result.y, error.y())));
        if (result.boundaryIncluded == false)
            lines.append(tr("Boundary is excluded"));
        m_traceText = lines.join(u'\n');
    }

    QString description = toolTip();
    if (const auto* point = inspectedIntersection()) {
        description = intersectionReadout(*point);
    } else if (m_tracing) {
        description = tr("Click a curve to trace it. Use Left and Right to move along it, or Escape to exit.");
        if (!m_traceText.isEmpty() && traceMarker())
            description += u'\n' + m_traceText;
    }
    if (accessibleDescription() != description)
        setAccessibleDescription(description);
}

QRectF PlotCanvas::traceReadoutRect(const QPointF& marker) const
{
    return readoutRect(marker, m_traceText);
}

QString PlotCanvas::approximate(const QString& name, const QString& value)
{
    //: A numerical plot readout, for example x ≈ 1.25.
    return tr("%1 %2 %3").arg(name, QString(MathDsl::Approximate), value);
}

QString PlotCanvas::polarParameter(QString value) const
{
    switch (m_angleUnit) {
    case AngleMode::Degree: return value + MathDsl::Deg;
    case AngleMode::Gradian: return tr("%1 gon").arg(value);
    case AngleMode::Turn: return tr("%1 turns").arg(value);
    case AngleMode::Revolution: return tr("%1 rev").arg(value);
    default: return tr("%1 rad").arg(value);
    }
}

QRectF PlotCanvas::readoutRect(const QPointF& marker, const QString& lines, bool allowOverlay) const
{
    if (lines.isEmpty())
        return {};
    const QRectF area = graphRect().adjusted(2, 2, -2, -2);
    const QFontMetricsF metrics(font());
    const QRectF text = metrics.boundingRect(QRectF(0, 0, qMax(0.0, area.width() - 2 * padding), area.height()),
                                              textFlags, lines);
    const double width = std::ceil(text.width()) + 2 * padding;
    const double height = std::ceil(text.height()) + 2 * padding;
    if (width > area.width() || height > area.height())
        return {};

    const auto fits = [&](const QRectF& box) {
        return area.contains(box) && !box.intersects(m_toolbarRect);
    };
    const double top = qBound(area.top(), marker.y() - readoutGap - height, area.bottom() - height);
    for (double left : {marker.x() + readoutGap, marker.x() - readoutGap - width}) {
        const QRectF box(left, top, width, height);
        if (fits(box))
            return box;
    }
    const double left = qBound(area.left(), marker.x() + readoutGap, area.right() - width);
    for (double y : {marker.y() - readoutGap - height, marker.y() + readoutGap}) {
        const QRectF box(left, y, width, height);
        if (fits(box))
            return box;
    }
    const QRectF fallback(left, top, width, height);
    return allowOverlay && fits(fallback) ? fallback : QRectF();
}

void PlotCanvas::paintTrace(QPainter& painter, const QRectF& graph) const
{
    const auto marker = traceMarker();
    if (!marker)
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(graph);

    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    if (!m_traceCandidate) {
        QColor guide = text;
        guide.setAlpha(96);
        painter.setPen(QPen(guide, 1, Qt::DashLine));
        const PlotTransform transform{m_view, graph};
        if (m_scales.x == PlotScale::Linear)
            painter.drawLine(*marker, QPointF(qBound(graph.left(), transform.x(0), graph.right()), marker->y()));
        if (m_scales.y == PlotScale::Linear)
            painter.drawLine(*marker, QPointF(marker->x(), qBound(graph.top(), transform.y(0), graph.bottom())));
    }

    painter.setPen(QPen(base, 2.5));
    painter.setBrush(m_traceCandidate ? base : m_traceColor);
    painter.drawEllipse(*marker, markerRadius, markerRadius);
    painter.setPen(QPen(m_traceCandidate ? m_traceColor : text, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(*marker, markerRadius, markerRadius);

    paintReadout(painter, traceReadoutRect(*marker), m_traceText);
    painter.restore();
}

void PlotCanvas::paintReadout(QPainter& painter, const QRectF& rect, const QString& text) const
{
    if (rect.isEmpty())
        return;
    QColor border = palette().color(QPalette::Text);
    border.setAlpha(120);
    QColor surface = palette().color(QPalette::Base);
    surface.setAlpha(255);
    painter.setPen(border);
    painter.setBrush(surface);
    painter.drawRoundedRect(rect, 4, 4);
    painter.setPen(palette().color(QPalette::Text));
    painter.drawText(rect.adjusted(padding, padding, -padding, -padding), textFlags, text);
}

void PlotCanvas::addCopyAction(QMenu* menu, const QString& label, const QString& value)
{
    QObject::connect(menu->addAction(label), &QAction::triggered, menu, [value]() {
        QApplication::clipboard()->setText(value, QClipboard::Clipboard);
    });
}

QString PlotCanvas::coordinatePair(const QString& x, const QString& y)
{
    return QString(MathDsl::GroupStart) + x + MathDsl::FunArgSep + u' ' + y + MathDsl::GroupEnd;
}

void PlotCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    if (m_intersectionsEnabled && intersectionMenu(event))
        return;
    const auto marker = m_traceCandidate ? std::nullopt : traceMarker();
    if (!marker || (event->reason() != QContextMenuEvent::Keyboard
                    && QLineF(*marker, event->pos()).length() > PlotTrace::hitRadius
                    && !traceReadoutRect(*marker).contains(event->pos()))) {
        event->ignore();
        return;
    }

    const PlotTrace::Result result = *m_tracePoint;
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("plotTraceMenu"));
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    const QString x = PlotTrace::copyNumber(result.x);
    const QString y = PlotTrace::copyNumber(result.y);
    addCopyAction(menu, tr("Copy x"), x);
    addCopyAction(menu, tr("Copy y"), y);
    addCopyAction(menu, tr("Copy Coordinates"), coordinatePair(x, y));
    if (result.parameter) {
        addCopyAction(menu, result.radius ? tr("Copy Angle") : tr("Copy Parameter"),
                      PlotTrace::copyNumber(result.preciseParameter.value_or(PlotTrace::number(*result.parameter))));
    }
    if (result.polarAngle)
        addCopyAction(menu, tr("Copy Angle"), PlotTrace::copyNumber(*result.polarAngle));
    if (result.radius)
        addCopyAction(menu, tr("Copy Radius"), PlotTrace::copyNumber(*result.radius));
    menu->popup(event->reason() == QContextMenuEvent::Keyboard ? mapToGlobal(marker->toPoint()) : event->globalPos());
    event->accept();
}
