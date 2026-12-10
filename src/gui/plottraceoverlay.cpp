// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotcanvas.h"

#include "core/mathdsl.h"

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
    setMouseTracking(enabled);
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
        const auto line = [](const QString& name, const QString& value) {
            //: A trace value, for example x ≈ 1.25.
            return tr("%1 %2 %3").arg(name, QString(MathDsl::Approximate), value);
        };
        QStringList lines;
        if (result.parameter) {
            QString parameter = PlotTrace::formatNumber(PlotTrace::number(*result.parameter), result.parameterError);
            if (result.kind == PlotEquation::Kind::Polar) {
                switch (m_angleUnit) {
                case AngleMode::Degree: parameter += MathDsl::Deg; break;
                case AngleMode::Gradian: parameter = tr("%1 gon").arg(parameter); break;
                case AngleMode::Turn: parameter = tr("%1 turns").arg(parameter); break;
                case AngleMode::Revolution: parameter = tr("%1 rev").arg(parameter); break;
                default: parameter = tr("%1 rad").arg(parameter); break;
                }
                lines.append(line(QString(UnicodeChars::GreekSmallLetterTheta), parameter));
            } else {
                lines.append(line(QStringLiteral("t"), parameter));
            }
        }
        const QPointF error = result.coordinateError;
        if (result.radius)
            lines.append(line(QStringLiteral("r"), PlotTrace::formatNumber(*result.radius, std::hypot(error.x(), error.y()))));
        lines.append(line(QStringLiteral("x"), PlotTrace::formatNumber(result.x, error.x())));
        lines.append(line(QStringLiteral("y"), PlotTrace::formatNumber(result.y, error.y())));
        if (result.boundaryIncluded == false)
            lines.append(tr("Boundary is excluded"));
        m_traceText = lines.join(u'\n');
    }

    QString description = toolTip();
    if (m_tracing) {
        description = tr("Click a curve to trace it. Use Left and Right to move along it, or Escape to exit.");
        if (!m_traceText.isEmpty() && traceMarker())
            description += u'\n' + m_traceText;
    }
    if (accessibleDescription() != description)
        setAccessibleDescription(description);
}

QRectF PlotCanvas::traceReadoutRect(const QPointF& marker) const
{
    if (m_traceText.isEmpty())
        return {};
    const QRectF area = graphRect().adjusted(2, 2, -2, -2);
    const QFontMetricsF metrics(font());
    const QRectF text = metrics.boundingRect(QRectF(0, 0, qMax(0.0, area.width() - 2 * padding), area.height()),
                                              textFlags, m_traceText);
    const double width = std::ceil(text.width()) + 2 * padding;
    const double height = std::ceil(text.height()) + 2 * padding;
    if (width > area.width() || height > area.height())
        return {};

    const double top = qBound(area.top(), marker.y() - readoutGap - height, area.bottom() - height);
    for (double left : {marker.x() + readoutGap, marker.x() - readoutGap - width}) {
        const QRectF box(left, top, width, height);
        if (area.contains(box))
            return box;
    }
    const double left = qBound(area.left(), marker.x() + readoutGap, area.right() - width);
    for (double y : {marker.y() - readoutGap - height, marker.y() + readoutGap}) {
        const QRectF box(left, y, width, height);
        if (area.contains(box))
            return box;
    }
    return {};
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

    const QRectF readout = traceReadoutRect(*marker);
    if (!readout.isEmpty()) {
        QColor border = text;
        border.setAlpha(120);
        QColor surface = base;
        surface.setAlpha(255);
        painter.setPen(border);
        painter.setBrush(surface);
        painter.drawRoundedRect(readout, 4, 4);
        painter.setPen(text);
        painter.drawText(readout.adjusted(padding, padding, -padding, -padding), textFlags, m_traceText);
    }
    painter.restore();
}

void PlotCanvas::contextMenuEvent(QContextMenuEvent* event)
{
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
    const auto add = [menu](const QString& label, const QString& value) {
        QObject::connect(menu->addAction(label), &QAction::triggered, menu, [value]() {
            QApplication::clipboard()->setText(value, QClipboard::Clipboard);
        });
    };
    const QString x = PlotTrace::copyNumber(result.x);
    const QString y = PlotTrace::copyNumber(result.y);
    add(tr("Copy x"), x);
    add(tr("Copy y"), y);
    add(tr("Copy Coordinates"), QString(MathDsl::GroupStart) + x + MathDsl::FunArgSep + u' ' + y + MathDsl::GroupEnd);
    if (result.parameter) {
        add(result.radius ? tr("Copy Angle") : tr("Copy Parameter"),
            PlotTrace::copyNumber(PlotTrace::number(*result.parameter)));
    }
    if (result.radius)
        add(tr("Copy Radius"), PlotTrace::copyNumber(*result.radius));
    menu->popup(event->reason() == QContextMenuEvent::Keyboard ? mapToGlobal(marker->toPoint()) : event->globalPos());
    event->accept();
}
