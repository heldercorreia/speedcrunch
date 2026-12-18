// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotcanvas.h"

#include "base/mathdsl.h"

#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QFrame>
#include <QKeyEvent>
#include <QLineF>
#include <QMenu>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace {

constexpr double radius = 4;
constexpr double activeRadius = 6;
constexpr double hitRadius = 8;
constexpr double padding = 6;
constexpr int ringSize = 12;

HNumber reliableCoordinate(const HNumber& value, double uncertainty)
{
    if (uncertainty > 0 && std::isfinite(uncertainty) && HMath::abs(value) <= PlotTrace::number(uncertainty))
        return HNumber(0);
    return value;
}

// The radius at the pole is zero, without the roundoff that is left in it.
HNumber reliableRadius(const HNumber& polarRadius, const HNumber& x, const HNumber& y)
{
    return x.isZero() && y.isZero() ? HNumber(0) : polarRadius;
}

QString copied(const HNumber& value, double uncertainty = 0)
{
    if (value.isZero())
        return QStringLiteral("0");
    const int exponent = value.decimalExponent();
    const int digits = uncertainty > 0 && std::isfinite(uncertainty)
        ? qBound(1, exponent - int(std::ceil(std::log10(uncertainty))) + 1, 16) : 16;
    HNumber::Format format = HNumber::Format::Scientific() + HNumber::Format::Precision(digits - 1);
    format.removeTrailingZeroes = true;
    const QByteArray text = HMath::format(value, format).toLatin1();
    return PlotTrace::copyNumber(HNumber(text.constData()));
}

} // namespace

void PlotCanvas::setIntersectionMode(bool enabled)
{
    m_intersectionsEnabled = enabled;
    setMouseTracking(enabled || m_tracing);
    if (!enabled) {
        m_intersections.clear();
        m_intersectionRing = {};
        m_intersectionLabels.clear();
        m_intersectionSelection.reset();
        m_intersectionHover.reset();
        if (!m_tracing)
            m_traceBackground = {};
    }
    refreshTraceText();
    update();
}

void PlotCanvas::setIntersections(QVector<PlotIntersections::Point> points)
{
    m_intersections = std::move(points);
    for (auto* point : {&m_intersectionSelection, &m_intersectionHover}) {
        if (!*point)
            continue;
        const auto match = std::find_if(m_intersections.cbegin(), m_intersections.cend(),
            [&](const auto& value) { return PlotIntersections::samePoint(value, **point); });
        if (match != m_intersections.cend())
            **point = *match;
        else if (point == &m_intersectionHover)
            point->reset();
    }
    refreshTraceText();
    update();
}

void PlotCanvas::setIntersectionLabels(QVector<IntersectionLabel> labels)
{
    m_intersectionLabels = std::move(labels);
    if (inspectedIntersection()) {
        refreshTraceText();
        update();
    }
}

void PlotCanvas::invalidateIntersectionSelection(std::optional<int> style)
{
    for (auto* point : {&m_intersectionSelection, &m_intersectionHover}) {
        if (*point && (!style || std::any_of((*point)->members.cbegin(), (*point)->members.cend(),
                [&](const auto& member) { return member.id == *style; }))) {
            point->reset();
        }
    }
}

bool PlotCanvas::dismissIntersection()
{
    if (!m_intersectionSelection && !m_intersectionHover)
        return false;
    m_intersectionSelection.reset();
    m_intersectionHover.reset();
    refreshTraceText();
    update();
    return true;
}

void PlotCanvas::clearIntersectionHover()
{
    if (!m_intersectionHover)
        return;
    m_intersectionHover.reset();
    refreshTraceText();
    update();
}

const PlotIntersections::Point* PlotCanvas::inspectedIntersection() const
{
    if (!m_intersectionSelection && !m_intersectionHover)
        return nullptr;
    const PlotTrace::View view{m_view, graphRect(), m_scales};
    if (m_intersectionSelection && PlotIntersections::visible(view, *m_intersectionSelection))
        return &*m_intersectionSelection;
    if (m_intersectionHover && PlotIntersections::visible(view, *m_intersectionHover))
        return &*m_intersectionHover;
    return nullptr;
}

QVector<int> PlotCanvas::intersectionsAt(const QPointF& position) const
{
    const PlotTrace::View view{m_view, graphRect(), m_scales};
    QVector<std::pair<double, int>> hits;
    if (view.graph.contains(position)) {
        for (int i = 0; i < m_intersections.size(); ++i) {
            const auto& point = m_intersections.at(i);
            if (!PlotIntersections::visible(view, point))
                continue;
            const double distance = QLineF(view.screen(point.coordinates), position).length();
            if (distance <= hitRadius)
                hits.append({distance, i});
        }
    }
    std::sort(hits.begin(), hits.end());
    QVector<int> indices;
    indices.reserve(hits.size());
    for (const auto& hit : std::as_const(hits))
        indices.append(hit.second);
    return indices;
}

bool PlotCanvas::inspectIntersection(const QPointF& position, bool select)
{
    if (!select && m_intersectionSelection
        && PlotIntersections::visible({m_view, graphRect(), m_scales}, *m_intersectionSelection)) {
        return true;
    }
    const auto hits = intersectionsAt(position);
    if (hits.isEmpty()) {
        if (select)
            dismissIntersection();
        else
            clearIntersectionHover();
        return false;
    }

    qsizetype next = 0;
    if (select && m_intersectionSelection) {
        const auto previous = std::find_if(hits.cbegin(), hits.cend(), [&](int index) {
            return PlotIntersections::samePoint(m_intersections.at(index), *m_intersectionSelection);
        });
        if (previous != hits.cend())
            next = (previous - hits.cbegin() + 1) % hits.size();
    }
    const auto& point = m_intersections.at(hits.at(next));
    auto& inspection = select ? m_intersectionSelection : m_intersectionHover;
    if (!select && inspection && PlotIntersections::samePoint(*inspection, point))
        return true;
    inspection = point;
    if (select) {
        m_intersectionHover.reset();
        emit intersectionSelected();
    }
    if (m_toolTipPopup) {
        m_toolTipTimer.stop();
        m_toolTipPopup->hide();
    }
    refreshTraceText();
    update();
    return true;
}

bool PlotCanvas::inspectionKey(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
        return dismissIntersection();
    if (event->key() != Qt::Key_Space || m_intersections.isEmpty())
        return false;
    const PlotTrace::View view{m_view, graphRect(), m_scales};
    qsizetype current = -1;
    if (m_intersectionSelection) {
        const auto it = std::find_if(m_intersections.cbegin(), m_intersections.cend(), [&](const auto& point) {
            return PlotIntersections::samePoint(point, *m_intersectionSelection);
        });
        if (it != m_intersections.cend())
            current = it - m_intersections.cbegin();
    }
    const int step = event->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1;
    for (qsizetype i = 0; i < m_intersections.size(); ++i) {
        current = (m_intersections.size() + current + step) % m_intersections.size();
        const auto& point = m_intersections.at(current);
        if (!PlotIntersections::visible(view, point))
            continue;
        m_intersectionHover.reset();
        m_intersectionSelection = point;
        emit intersectionSelected();
        refreshTraceText();
        update();
        return true;
    }
    return false;
}

QString PlotCanvas::intersectionReadout(const PlotIntersections::Point& point, QVector<QColor>* colors) const
{
    const HNumber x = reliableCoordinate(point.x, point.uncertainty.x());
    const HNumber y = reliableCoordinate(point.y, point.uncertainty.y());
    QStringList lines{tr("Intersection"),
                      approximate(QStringLiteral("x"), PlotTrace::formatNumber(x, point.uncertainty.x())),
                      approximate(QStringLiteral("y"), PlotTrace::formatNumber(y, point.uncertainty.y()))};
    if (colors)
        colors->resize(lines.size());
    for (const auto& label : m_intersectionLabels) {
        const auto found = std::find_if(point.members.cbegin(), point.members.cend(),
            [&](const auto& member) { return member.id == label.id; });
        if (found == point.members.cend())
            continue;
        lines.append((colors ? QStringLiteral("     ") : QString()) + tr("Curve %1").arg(label.row));
        if (colors)
            colors->append(label.color.isValid() ? label.color : curvePen(label.id, palette()).color());
        for (const auto& parameter : found->parameters) {
            const QString value = PlotTrace::formatNumber(parameter.value, parameter.uncertainty);
            if (parameter.radius) {
                lines.append(approximate(QString(UnicodeChars::GreekSmallLetterTheta), polarParameter(value)));
                lines.append(approximate(QStringLiteral("r"), PlotTrace::formatNumber(
                    reliableRadius(*parameter.radius, x, y),
                    std::hypot(point.uncertainty.x(), point.uncertainty.y()))));
            } else {
                lines.append(approximate(QStringLiteral("t"), value));
            }
        }
        if (found->undefinedBoundary)
            lines.append(tr("Undefined boundary point"));
        else if (found->included)
            lines.append(*found->included ? tr("Included boundary point") : tr("Excluded boundary point"));
        if (colors)
            colors->resize(lines.size());
    }
    for (const QString& axis : intersectedAxes(point)) {
        lines.append((colors ? QStringLiteral("     ") : QString()) + axis);
        if (colors)
            colors->append(axisColor());
    }
    return lines.join(u'\n');
}

QStringList PlotCanvas::intersectedAxes(const PlotIntersections::Point& point)
{
    QStringList axes;
    for (const auto& [id, name] : {std::pair(PlotIntersections::xAxisId, tr("X axis")),
                                   std::pair(PlotIntersections::yAxisId, tr("Y axis"))}) {
        if (std::any_of(point.members.cbegin(), point.members.cend(),
                [id = id](const auto& member) { return member.id == id; })) {
            axes.append(name);
        }
    }
    return axes;
}

void PlotCanvas::paintIntersections(QPainter& painter, const QRectF& graph) const
{
    const PlotTrace::View view{m_view, graph, m_scales};
    const auto* inspected = inspectedIntersection();
    if (m_intersections.isEmpty() && !inspected)
        return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(graph);
    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    const double dpr = painter.device()->devicePixelRatioF();
    const qint64 paletteKey = palette().cacheKey();
    if (m_intersectionRing.isNull() || m_intersectionRingPalette != paletteKey
        || m_intersectionRing.devicePixelRatio() != dpr) {
        m_intersectionRingPalette = paletteKey;
        m_intersectionRing = QPixmap(QSize(ringSize, ringSize) * dpr);
        m_intersectionRing.setDevicePixelRatio(dpr);
        m_intersectionRing.fill(Qt::transparent);
        const QPointF center = QPointF(m_intersectionRing.width(), m_intersectionRing.height()) / (2 * dpr);
        QPainter ring(&m_intersectionRing);
        ring.setRenderHint(QPainter::Antialiasing);
        ring.setBrush(Qt::NoBrush);
        ring.setPen(QPen(base, 3));
        ring.drawEllipse(center, radius, radius);
        ring.setPen(QPen(text, 1));
        ring.drawEllipse(center, radius, radius);
    }
    const QPointF center = QPointF(m_intersectionRing.width(), m_intersectionRing.height()) / (2 * dpr);
    for (const auto& point : m_intersections) {
        if (PlotIntersections::visible(view, point))
            painter.drawPixmap(view.screen(point.coordinates) - center, m_intersectionRing);
    }
    if (inspected) {
        const QPointF marker = view.screen(inspected->coordinates);
        painter.setBrush(base);
        painter.setPen(QPen(text, 1.5));
        painter.drawEllipse(marker, activeRadius, activeRadius);

        QVector<QColor> colors;
        QString readout = intersectionReadout(*inspected, &colors);
        QRectF box = readoutRect(marker, readout, true);
        if (box.isEmpty()) {
            const QStringList lines = readout.split(u'\n');
            const int available = int((graph.height() - 2 * padding - 4) / QFontMetricsF(font()).lineSpacing());
            if (available >= 3 && available < lines.size()) {
                readout = lines.mid(0, available - 1).join(u'\n') + u'\n' + UnicodeChars::HorizontalEllipsis;
                colors.resize(available - 1);
                box = readoutRect(marker, readout, true);
            }
        }
        paintReadout(painter, box, readout);
        if (!box.isEmpty()) {
            const QFontMetricsF metrics(font());
            const QStringList lines = readout.split(u'\n');
            painter.setPen(Qt::NoPen);
            for (qsizetype i = 0; i < lines.size(); ++i) {
                const QColor color = colors.value(i);
                if (!color.isValid())
                    continue;
                // Lines together can be taller than the sum of their heights.
                const double bottom = metrics.boundingRect(QRectF(0, 0, box.width() - 2 * padding, box.height()),
                    Qt::AlignLeft | Qt::AlignTop | Qt::TextWrapAnywhere, lines.mid(0, i + 1).join(u'\n')).height();
                painter.setBrush(color);
                painter.drawEllipse(QPointF(box.left() + padding + 3,
                                            box.top() + padding + bottom - metrics.height() / 2), 3, 3);
            }
        }
    }
    painter.restore();
}

bool PlotCanvas::intersectionMenu(QContextMenuEvent* event)
{
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    const auto* point = inspectedIntersection();
    const PlotTrace::View view{m_view, graphRect(), m_scales};
    if (!keyboard) {
        const auto hits = intersectionsAt(event->pos());
        if (!hits.isEmpty() && (!point || QLineF(view.screen(point->coordinates), event->pos()).length() > hitRadius)) {
            m_intersectionSelection = m_intersections.at(hits.first());
            m_intersectionHover.reset();
            emit intersectionSelected();
            point = &*m_intersectionSelection;
            refreshTraceText();
            update();
        } else if (hits.isEmpty() && (!point || !readoutRect(view.screen(point->coordinates),
                    intersectionReadout(*point), true).contains(event->pos()))) {
            return false;
        }
    }
    if (!point)
        return false;

    const HNumber xValue = reliableCoordinate(point->x, point->uncertainty.x());
    const HNumber yValue = reliableCoordinate(point->y, point->uncertainty.y());
    const QString x = copied(xValue, point->uncertainty.x());
    const QString y = copied(yValue, point->uncertainty.y());
    const QString coordinates = coordinatePair(x, y);
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("plotIntersectionMenu"));
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    addCopyAction(menu, tr("Copy x"), x);
    addCopyAction(menu, tr("Copy y"), y);
    addCopyAction(menu, tr("Copy Coordinates"), coordinates);

    QStringList all{coordinates};
    for (const auto& label : m_intersectionLabels) {
        const auto found = std::find_if(point->members.cbegin(), point->members.cend(),
            [&](const auto& member) { return member.id == label.id; });
        if (found == point->members.cend())
            continue;
        all.append(tr("Curve %1").arg(label.row));
        for (const auto& parameter : found->parameters) {
            const QString value = copied(parameter.value, parameter.uncertainty);
            const QString name = parameter.radius ? QString(UnicodeChars::GreekSmallLetterTheta) : QStringLiteral("t");
            all.append(approximate(name, parameter.radius ? polarParameter(value) : value));
            addCopyAction(menu, parameter.radius ? tr("Copy Angle for Curve %1").arg(label.row)
                                                : tr("Copy Parameter for Curve %1").arg(label.row), value);
            if (parameter.radius) {
                const QString r = copied(reliableRadius(*parameter.radius, xValue, yValue),
                                         std::hypot(point->uncertainty.x(), point->uncertainty.y()));
                all.append(approximate(QStringLiteral("r"), r));
                addCopyAction(menu, tr("Copy Radius for Curve %1").arg(label.row), r);
            }
        }
        if (found->undefinedBoundary)
            all.append(tr("Undefined boundary point"));
        else if (found->included)
            all.append(*found->included ? tr("Included boundary point") : tr("Excluded boundary point"));
    }
    all.append(intersectedAxes(*point));
    menu->addSeparator();
    addCopyAction(menu, tr("Copy All Values"), all.join(u'\n'));
    const QPointF marker = view.screen(point->coordinates);
    menu->popup(keyboard ? mapToGlobal(marker.toPoint()) : event->globalPos());
    event->accept();
    return true;
}
