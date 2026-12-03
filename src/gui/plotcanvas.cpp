// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotcanvas.h"

#include "core/mathdsl.h"
#include "core/settings.h"
#include "gui/oklchutils.h"

#include <QFocusEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPainter>

#include <cmath>
#include <limits>
#include <utility>

namespace {

bool validRange(const PlotRange& range)
{
    return PlotRange::validAxis(range.xMin, range.xMax) && PlotRange::validAxis(range.yMin, range.yMax);
}

QJsonObject rangeToJson(const PlotRange& range)
{
    return {{QStringLiteral("xMin"), range.xMin}, {QStringLiteral("xMax"), range.xMax},
            {QStringLiteral("yMin"), range.yMin}, {QStringLiteral("yMax"), range.yMax}};
}

PlotRange rangeFromJson(const QJsonObject& object, const PlotRange& fallback)
{
    const double invalid = std::numeric_limits<double>::quiet_NaN();
    const PlotRange range{object.value(QStringLiteral("xMin")).toDouble(invalid),
                          object.value(QStringLiteral("xMax")).toDouble(invalid),
                          object.value(QStringLiteral("yMin")).toDouble(invalid),
                          object.value(QStringLiteral("yMax")).toDouble(invalid)};
    return std::isfinite(range.width()) && range.width() > 0
        && std::isfinite(range.height()) && range.height() > 0 ? range : fallback;
}

void constrainAxis(double& minimum, double& maximum)
{
    constexpr double lowerLimit = -PlotRange::AxisLimit;
    constexpr double upperLimit = PlotRange::AxisLimit;
    if (maximum < minimum + PlotRange::MinimumAxisSpan) {
        const double center = minimum + (maximum - minimum) / 2;
        minimum = center - PlotRange::MinimumAxisSpan / 2;
        maximum = minimum + PlotRange::MinimumAxisSpan;
    }
    const double span = maximum - minimum;
    if (span >= upperLimit - lowerLimit) {
        minimum = lowerLimit;
        maximum = upperLimit;
    } else if (minimum < lowerLimit) {
        minimum = lowerLimit;
        maximum = qMin(upperLimit, lowerLimit + span);
    } else if (maximum > upperLimit) {
        minimum = qMax(lowerLimit, upperLimit - span);
        maximum = upperLimit;
    }
}

double tickStep(double span, int count)
{
    const double target = span / count;
    const double magnitude = std::pow(10.0, std::floor(std::log10(target)));
    const double normalized = target / magnitude;
    const double step = normalized <= 1 ? 1 : normalized <= 2 ? 2 : normalized <= 5 ? 5 : 10;
    return step * magnitude;
}

QString tickLabel(double value, char format, int precision)
{
    return QString::number(value == 0 ? 0 : value, format, precision)
        .replace(MathDsl::DotSep, Settings::instance()->radixCharacter() == ','
            ? MathDsl::CommaSep : MathDsl::DotSep);
}

struct Tick {
    double value;
    QString label;
};

QList<Tick> ticks(double minimum, double maximum, int count)
{
    const double step = tickStep(maximum - minimum, count);
    if (!std::isfinite(step) || step <= 0)
        return {};
    const double farthest = qMax(qAbs(minimum), qAbs(maximum));
    const int stepExponent = int(std::floor(std::log10(step)));
    const int magnitude = int(std::floor(std::log10(farthest)));
    const bool fixed = magnitude < 7 && stepExponent >= -6;
    const int precision = fixed ? qMax(0, -stepExponent)
                                : qBound(1, magnitude - stepExponent + 1, 17);
    const double first = std::ceil(minimum / step);
    QList<Tick> result;
    for (int i = 0; i <= count + 1; ++i) {
        const double value = (first + i) * step;
        if (value >= minimum && value <= maximum)
            result.append({value, tickLabel(value, fixed ? 'f' : 'g', precision)});
    }
    return result;
}

QList<Tick> verticalTicks(const PlotRange& range, int height, const QFontMetrics& metrics)
{
    const int graphHeight = height - metrics.height() / 2 - metrics.height() - 11;
    return ticks(range.yMin, range.yMax, qMax(2, graphHeight / (metrics.height() + 6)));
}

}

bool PlotRange::validAxis(double minimum, double maximum)
{
    return minimum >= -AxisLimit && maximum <= AxisLimit && maximum >= minimum + MinimumAxisSpan;
}

PlotCanvas::PlotCanvas(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("plotCanvas"));
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(160, 140);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::OpenHandCursor);
    m_toolTipTimer.setSingleShot(true);
    connect(&m_toolTipTimer, &QTimer::timeout, this, [this]() { m_toolTipPopup->hide(); });
    retranslate();
}

void PlotCanvas::retranslate()
{
    setAccessibleName(tr("Plot"));
    setToolTip(tr("Drag to pan. Scroll to zoom.\n"
                  "Click the plot, then use arrows to pan or + and − to zoom.\n"
                  "Scroll over the bottom labels for X or the left labels for Y.\n"
                  "Over the plot, hold Shift for X or Alt for Y while scrolling."));
    setAccessibleDescription(toolTip());
}

void PlotCanvas::setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_toolTipTheme = theme;
    ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
}

bool PlotCanvas::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::ToolTip: {
        const auto* help = static_cast<QHelpEvent*>(event);
        if (!m_toolTipPopup) {
            m_toolTipPopup = ToolTipStyleUtils::createPopup(this, QStringLiteral("plotToolTip"),
                                                          QStringLiteral("plotToolTipLabel"),
                                                          Qt::PlainText, &m_toolTipLabel, true);
            ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
        }
        ToolTipStyleUtils::showPopup(m_toolTipPopup, m_toolTipLabel, toolTip(),
                                     this, help->globalPos(), m_toolTipTheme.cornerRadius);
        m_toolTipTimer.start(10000);
        return true;
    }
    case QEvent::Hide:
    case QEvent::KeyPress:
    case QEvent::Leave:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseButtonPress:
    case QEvent::Resize:
    case QEvent::Wheel:
    case QEvent::WindowDeactivate:
        if (m_toolTipPopup) {
            m_toolTipPopup->hide();
            m_toolTipTimer.stop();
        }
        break;
    default:
        break;
    }
    return QWidget::event(event);
}

void PlotCanvas::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    else if (event->type() == QEvent::PaletteChange)
        emit colorsChanged();
}

QPen PlotCanvas::curvePen(int style, const QPalette& palette)
{
    const QColor background = palette.color(QPalette::Base);
    const qreal hues[] = {211, 27, 154, 280, 342, 181, 62, 241, 104, 0, 40, 312};
    const int count = int(sizeof(hues) / sizeof(hues[0]));
    const qreal hue = style < count ? hues[style] : std::fmod(style * 137.508, 360.0);
    const QColor preferred = QColor::fromHslF(hue / 360, 0.77,
                                              background.lightnessF() < 0.5 ? 0.68 : 0.34);
    return QPen(legibleForegroundForBackground(background, preferred, 3.5), 2);
}

QRectF PlotCanvas::graphRect() const
{
    const QFontMetrics metrics = fontMetrics();
    int labelWidth = 0;
    for (const Tick& tick : verticalTicks(m_range, height(), metrics))
        labelWidth = qMax(labelWidth, metrics.horizontalAdvance(tick.label));
    const int left = qMin(labelWidth + 9, width() / 3);
    return rect().adjusted(left, metrics.height() / 2 + 3, -7, -metrics.height() - 7);
}

void PlotCanvas::setRange(const PlotRange& range)
{
    if (validRange(range))
        applyView(range);
}

QJsonObject PlotCanvas::viewState() const
{
    if (m_range == PlotRange{})
        return {};
    return {{QStringLiteral("range"), rangeToJson(m_range)}};
}

void PlotCanvas::restoreViewState(const QJsonObject& state)
{
    PlotRange range = rangeFromJson(state.value(QStringLiteral("range")).toObject(), {});
    // Saved views may predate the current navigation limits.
    constrainAxis(range.xMin, range.xMax);
    constrainAxis(range.yMin, range.yMax);
    applyView(validRange(range) ? range : PlotRange{});
}

void PlotCanvas::navigateTo(PlotRange range)
{
    constrainAxis(range.xMin, range.xMax);
    constrainAxis(range.yMin, range.yMax);
    setRange(range);
}

void PlotCanvas::applyView(const PlotRange& range)
{
    if (m_range == range)
        return;

    m_range = range;
    update();
    emit viewChanged();
}

void PlotCanvas::setCurves(QVector<Curve> curves, int focusedStyle)
{
    m_curves = std::move(curves);
    m_focusedStyle = focusedStyle;
    update();
}

void PlotCanvas::setGridVisible(bool visible)
{
    m_gridVisible = visible;
    update();
}

void PlotCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().base());
    const QRectF graph = graphRect();
    const auto xPixel = [&](double x) {
        return graph.left() + graph.width() * qBound(-64.0, (x - m_range.xMin) / m_range.width(), 65.0);
    };
    const auto yPixel = [&](double y) {
        return graph.bottom() - graph.height() * qBound(-64.0, (y - m_range.yMin) / m_range.height(), 65.0);
    };
    const QColor text = palette().color(QPalette::Text);
    QColor grid = text;
    grid.setAlpha(38);
    const QFontMetrics metrics = fontMetrics();
    const int xTicks = qMax(2, int(graph.width()) / 75);
    double rightmostLabel = -5;
    for (const Tick& tick : ticks(m_range.xMin, m_range.xMax, xTicks)) {
        const double x = xPixel(tick.value);
        if (m_gridVisible) {
            painter.setPen(grid);
            painter.drawLine(QPointF(x, graph.top()), QPointF(x, graph.bottom()));
        }
        const int labelWidth = metrics.horizontalAdvance(tick.label);
        const double left = qBound(0.0, x - labelWidth / 2.0, qMax(0.0, width() - 1.0 - labelWidth));
        if (left >= rightmostLabel + 5) {
            painter.setPen(text);
            painter.drawText(QPointF(left, graph.bottom() + metrics.ascent() + 4), tick.label);
            rightmostLabel = left + labelWidth;
        }
    }
    for (const Tick& tick : verticalTicks(m_range, height(), metrics)) {
        const double y = yPixel(tick.value);
        if (m_gridVisible) {
            painter.setPen(grid);
            painter.drawLine(QPointF(graph.left(), y), QPointF(graph.right(), y));
        }
        painter.setPen(text);
        const QString label = metrics.elidedText(tick.label, Qt::ElideLeft, int(graph.left()) - 6);
        painter.drawText(QPointF(graph.left() - metrics.horizontalAdvance(label) - 5,
                                 y + (metrics.ascent() - metrics.descent()) / 2.0), label);
    }

    painter.setPen(legibleForegroundForBackground(palette().color(QPalette::Base),
                                                  palette().color(QPalette::Mid), 3.0));
    painter.drawRect(graph);
    if (m_range.xMin < 0 && m_range.xMax > 0)
        painter.drawLine(QPointF(xPixel(0), graph.top()), QPointF(xPixel(0), graph.bottom()));
    if (m_range.yMin < 0 && m_range.yMax > 0)
        painter.drawLine(QPointF(graph.left(), yPixel(0)), QPointF(graph.right(), yPixel(0)));

    painter.save();
    painter.setClipRect(graph);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto drawCurve = [&](const Curve& curve) {
        // Stroke each segment separately. Qt's stroker can spend seconds
        // joining a single path whose sharp turns overlap at this scale.
        QVector<QLineF> segments;
        segments.reserve(curve.samples.size());
        double verticalTravel = 0;
        const auto visibleY = [&](double y) { return qBound(graph.top(), y, graph.bottom()); };
        // Treat each odd sample as a midpoint. A large jump that fails this
        // check is likely to cross a pole or a gap in the function's domain.
        for (qsizetype i = 2; i < curve.samples.size(); i += 2) {
            const QPointF a = curve.samples.at(i - 2);
            const QPointF mid = curve.samples.at(i - 1);
            const QPointF b = curve.samples.at(i);
            if (b.x() < m_range.xMin || a.x() > m_range.xMax
                || !std::isfinite(a.y()) || !std::isfinite(mid.y()) || !std::isfinite(b.y()))
                continue;
            const double y1 = yPixel(a.y());
            const double ym = yPixel(mid.y());
            const double y2 = yPixel(b.y());
            const bool crossesView = qMin(y1, y2) < graph.top()
                && qMax(y1, y2) > graph.bottom();
            const bool midpointOutsideSegment = mid.y() < qMin(a.y(), b.y())
                || mid.y() > qMax(a.y(), b.y());
            if (crossesView && midpointOutsideSegment)
                continue;
            verticalTravel += qAbs(visibleY(y1) - visibleY(ym)) + qAbs(visibleY(ym) - visibleY(y2));
            const QPointF midpoint(xPixel(mid.x()), ym);
            segments.append(QLineF(QPointF(xPixel(a.x()), y1), midpoint));
            segments.append(QLineF(midpoint, QPointF(xPixel(b.x()), y2)));
        }
        QPen pen = curvePen(curve.style, palette());
        if (m_curves.size() > 1 && curve.style == m_focusedStyle)
            pen.setWidthF(3.5);
        // Dense curves can cover the same pixels hundreds of times. Use Qt's
        // narrow raster line there instead of smoothing every overlapping edge.
        const bool dense = verticalTravel > qMax(graph.width() * 12, graph.height() * 8);
        painter.setRenderHint(QPainter::Antialiasing, !dense);
        pen.setCapStyle(dense ? Qt::FlatCap : Qt::RoundCap);
        if (dense)
            pen.setWidth(0);
        painter.setPen(pen);
        painter.drawLines(segments);
    };
    const Curve* focused = nullptr;
    for (const Curve& curve : m_curves) {
        if (curve.style == m_focusedStyle)
            focused = &curve;
        else
            drawCurve(curve);
    }
    if (focused)
        drawCurve(*focused);
    painter.restore();

    if (hasFocus() && m_keyboardFocus) {
        painter.setPen(palette().color(QPalette::Highlight));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

void PlotCanvas::pan(const PlotRange& range, const QPointF& offset)
{
    const QRectF graph = graphRect();
    const double dx = range.width() * (offset.x() / graph.width());
    const double dy = range.height() * (offset.y() / graph.height());
    navigateTo({range.xMin - dx, range.xMax - dx, range.yMin + dy, range.yMax + dy});
}

void PlotCanvas::zoom(double factor, Qt::KeyboardModifiers modifiers)
{
    const auto scaleAxis = [factor](double& minimum, double& maximum) {
        if (factor < 1 && maximum <= minimum + PlotRange::MinimumAxisSpan)
            return;
        const double center = minimum + (maximum - minimum) / 2;
        minimum = center + (minimum - center) * factor;
        maximum = center + (maximum - center) * factor;
    };
    PlotRange range = m_range;
    if (!(modifiers & Qt::AltModifier))
        scaleAxis(range.xMin, range.xMax);
    if (!(modifiers & Qt::ShiftModifier))
        scaleAxis(range.yMin, range.yMax);
    navigateTo(range);
}

void PlotCanvas::wheelEvent(QWheelEvent* event)
{
    const QRectF graph = graphRect();
    const QPointF position = event->position();
    auto modifiers = event->modifiers();
    const bool xLabels = position.y() > graph.bottom()
        && position.x() >= graph.left() && position.x() <= graph.right();
    const bool yLabels = position.x() < graph.left()
        && position.y() >= graph.top() && position.y() <= graph.bottom();
    if (xLabels)
        modifiers = Qt::ShiftModifier;
    else if (yLabels)
        modifiers = Qt::AltModifier;
    const QPoint delta = event->angleDelta();
    // Some platforms report Shift-wheel as horizontal scrolling.
    const int amount = delta.y() != 0 ? delta.y()
        : (modifiers.testFlag(Qt::ShiftModifier) ? delta.x() : 0);
    if ((!graph.contains(position) && !xLabels && !yLabels) || amount == 0) {
        event->ignore();
        return;
    }
    zoom(std::pow(0.8, amount / 120.0), modifiers);
    event->accept();
}

void PlotCanvas::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    if (event->reason() != Qt::ActiveWindowFocusReason) {
        m_keyboardFocus = event->reason() == Qt::TabFocusReason
            || event->reason() == Qt::BacktabFocusReason
            || event->reason() == Qt::ShortcutFocusReason;
    }
    update();
}

void PlotCanvas::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    if (event->reason() != Qt::ActiveWindowFocusReason)
        m_keyboardFocus = false;
    update();
}

void PlotCanvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !graphRect().contains(event->position())) {
        event->ignore();
        return;
    }
    if (m_keyboardFocus) {
        m_keyboardFocus = false;
        update();
    }
    m_dragRange = m_range;
    m_dragOrigin = event->position();
    m_dragging = true;
    setCursor(Qt::ClosedHandCursor);
}

void PlotCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging)
        pan(m_dragRange, event->position() - m_dragOrigin);
}

void PlotCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
    }
}

void PlotCanvas::keyPressEvent(QKeyEvent* event)
{
    const QRectF graph = graphRect();
    const double dx = graph.width() / 10;
    const double dy = graph.height() / 10;
    switch (event->key()) {
    case Qt::Key_Left: pan(m_range, {dx, 0}); break;
    case Qt::Key_Right: pan(m_range, {-dx, 0}); break;
    case Qt::Key_Up: pan(m_range, {0, dy}); break;
    case Qt::Key_Down: pan(m_range, {0, -dy}); break;
    case Qt::Key_Plus: zoom(0.8, Qt::NoModifier); break;
    case Qt::Key_Minus: zoom(1.25, Qt::NoModifier); break;
    default: QWidget::keyPressEvent(event); break;
    }
}
