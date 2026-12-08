// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotcanvas.h"

#include "core/settings.h"
#include "gui/oklchutils.h"
#include "gui/plotticks.h"
#include "gui/scriptedtext.h"

#include <QFocusEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPainter>
#include <QLineF>
#include <QPainterPath>
#include <QPolygonF>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace {

const QString& xScaleKey()
{
    static const QString key = QStringLiteral("xScale");
    return key;
}

const QString& yScaleKey()
{
    static const QString key = QStringLiteral("yScale");
    return key;
}

const QString& logScaleName()
{
    static const QString name = QStringLiteral("log10");
    return name;
}

// Saved views without a scale, or with one this version does not know, are
// linear.
PlotScale scaleFromJson(const QJsonValue& value)
{
    return value.toString() == logScaleName() ? PlotScale::Log10 : PlotScale::Linear;
}

// Whether bounds in original coordinates suit the scales.
bool validRange(const PlotScales& scales, const PlotRange& range)
{
    using PlotAxis::BoundsError;
    return PlotAxis::checkBounds(scales.x, range.xMin, range.xMax) == BoundsError::None
        && PlotAxis::checkBounds(scales.y, range.yMin, range.yMax) == BoundsError::None;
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

// Labels are at least this many pixels apart along the X axis, and grid
// lines at least this many along both axes.
constexpr int horizontalLabelPx = 75;
constexpr double minimumLinePx = 3;

QList<PlotTick> axisTicks(PlotScale scale, double minimum, double maximum, double lengthPx, int labelPx)
{
    if (scale == PlotScale::Linear)
        return PlotTicks::linear(minimum, maximum, qMax(2, int(lengthPx) / labelPx));
    return PlotTicks::logarithmic(minimum, maximum, lengthPx, labelPx, minimumLinePx);
}

QList<PlotTick> verticalTicks(const PlotRange& view, PlotScale scale, int height, const QFontMetrics& metrics)
{
    const int graphHeight = height - metrics.height() / 2 - metrics.height() - 11;
    return axisTicks(scale, view.yMin, view.yMax, graphHeight, metrics.height() + 6);
}

QList<PlotTick> horizontalTicks(const PlotRange& view, PlotScale scale, double graphWidth)
{
    return axisTicks(scale, view.xMin, view.xMax, graphWidth, horizontalLabelPx);
}

// The width of a label as the canvas draws it: plain text on a linear
// axis, and with raised exponents on a logarithmic one.
int labelWidth(const QString& label, PlotScale scale, const QFontMetrics& metrics, const QFont& font)
{
    if (scale == PlotScale::Linear || label.isEmpty())
        return metrics.horizontalAdvance(label);
    return qCeil(ScriptedText::width(label, font));
}

// The power of ten that the labels of an axis share, as in ×10¹⁰⁰, or none.
QString axisMultiplier(PlotScale scale, double minimum, double maximum)
{
    return scale == PlotScale::Log10 ? PlotTicks::multiplierLabel(PlotTicks::sharedExponent(minimum, maximum))
                                     : QString();
}

// Whether a view of an axis is under a decade on a logarithmic scale, where
// its labels can share a multiplier.
bool withinDecade(PlotScale scale, double minimum, double maximum)
{
    return scale == PlotScale::Log10 && maximum - minimum < 1;
}

// The room right of the graph for the multiplier of the X axis, as wide as
// the widest one, so that panning never changes it.
int xMultiplierRoom(const QFont& font)
{
    return qCeil(ScriptedText::width(PlotTicks::multiplierLabel(-100), font)) + 6;
}

QRectF graphRectFor(const QRect& bounds, const QList<PlotTick>& yTicks, PlotScale yScale, const QString& yMultiplier,
                    bool xWithinDecade, const QFontMetrics& metrics, const QFont& font)
{
    // The column of the Y labels has room for the multiplier at its top.
    int labelWidth = ::labelWidth(yMultiplier, yScale, metrics, font);
    for (const PlotTick& tick : yTicks)
        labelWidth = qMax(labelWidth, ::labelWidth(tick.label, yScale, metrics, font));
    // Labels of a logarithmic axis with an exponent, as in 2.5 × 10⁻¹⁰⁰, can
    // need more of a narrow chart.
    const int left = qMin(labelWidth + 9, bounds.width() / (yScale == PlotScale::Log10 ? 2 : 3));
    const int right = xWithinDecade ? qMax(7, xMultiplierRoom(font)) : 7;
    return bounds.adjusted(left, metrics.height() / 2 + 3, -right, -metrics.height() - 7);
}

// Places transformed coordinates on the graph, linearly on every scale.
struct PlotTransform {
    const PlotRange& view;
    const QRectF& graph;
    // Keeps pixel arithmetic finite. Curves are clipped long before this, so
    // a line keeps its direction up to the edge of the graph.
    static constexpr double limit = 1e6;

    double x(double value) const
    {
        return graph.left() + graph.width() * qBound(-limit, (value - view.xMin) / view.width(), limit);
    }
    double y(double value) const
    {
        return graph.bottom() - graph.height() * qBound(-limit, (value - view.yMin) / view.height(), limit);
    }
};

// Shortens the line from a to b to the part inside the area. Returns false
// if no part of it is inside.
bool clipLine(QPointF& a, QPointF& b, const QRectF& area)
{
    const QPointF start = a;
    const QPointF delta = b - a;
    double first = 0;
    double last = 1;
    // Keeps the part of the line where p * t <= q.
    const auto keep = [&](double p, double q) {
        if (p == 0)
            return q >= 0;
        const double t = q / p;
        if (p < 0) {
            if (t > last)
                return false;
            first = qMax(first, t);
        } else {
            if (t < first)
                return false;
            last = qMin(last, t);
        }
        return true;
    };
    if (!keep(-delta.x(), start.x() - area.left()) || !keep(delta.x(), area.right() - start.x())
        || !keep(-delta.y(), start.y() - area.top()) || !keep(delta.y(), area.bottom() - start.y())) {
        return false;
    }
    if (last < 1)
        b = start + last * delta;
    if (first > 0)
        a = start + first * delta;
    return true;
}

// Drops points that stay within a vertical distance of the line between the
// points that remain. X grows along a run, so this needs a single pass.
void appendSimplified(const QPolygonF& run, double tolerance, QList<QPolygonF>& runs)
{
    if (run.size() < 2)
        return;
    constexpr double infinity = std::numeric_limits<double>::infinity();
    QPolygonF simplified;
    simplified.reserve(run.size());
    QPointF anchor = run.first();
    QPointF last = anchor;
    simplified.append(anchor);
    double lowest = -infinity;
    double highest = infinity;
    for (qsizetype i = 1; i < run.size(); ++i) {
        const QPointF point = run.at(i);
        double dx = point.x() - anchor.x();
        double dy = point.y() - anchor.y();
        if (i > 1 && (dx <= 0 || dy < lowest * dx || dy > highest * dx)) {
            simplified.append(last);
            anchor = last;
            dx = point.x() - anchor.x();
            dy = point.y() - anchor.y();
            lowest = -infinity;
            highest = infinity;
        }
        if (dx > 0) {
            lowest = qMax(lowest, (dy - tolerance) / dx);
            highest = qMin(highest, (dy + tolerance) / dx);
        } else {
            // Keep the next point when two points share an X position.
            lowest = infinity;
            highest = -infinity;
        }
        last = point;
    }
    simplified.append(last);
    runs.append(std::move(simplified));
}

double distanceToSegment(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const QPointF delta = b - a;
    const double lengthSquared = QPointF::dotProduct(delta, delta);
    const double t = lengthSquared > 0 ? qBound(0.0, QPointF::dotProduct(point - a, delta) / lengthSquared, 1.0) : 0.0;
    const QPointF nearest = a + t * delta;
    return std::hypot(point.x() - nearest.x(), point.y() - nearest.y());
}

// Drops points that stay within a distance of the line between the points
// that remain. Contour runs can turn in any direction, so each new point
// checks the points it would replace. Those are at most a fixed number, so
// long straight runs stay fast.
void appendSimplifiedPath(const QPolygonF& run, double tolerance, QList<QPolygonF>& runs)
{
    constexpr qsizetype maxDropped = 64;
    QPolygonF simplified;
    simplified.reserve(run.size());
    simplified.append(run.first());
    qsizetype anchor = 0;
    for (qsizetype k = 2; k < run.size(); ++k) {
        bool fits = k - anchor <= maxDropped;
        for (qsizetype m = anchor + 1; fits && m < k; ++m)
            fits = distanceToSegment(run.at(m), run.at(anchor), run.at(k)) <= tolerance;
        if (!fits) {
            anchor = k - 1;
            simplified.append(run.at(anchor));
        }
    }
    simplified.append(run.last());
    runs.append(std::move(simplified));
}

struct CurveGeometry {
    QList<QPolygonF> runs;
    QList<QPointF> dots;
    bool dense = false;
};

CurveGeometry curveGeometry(const QVector<QPointF>& samples, const PlotTransform& transform,
                            double margin, double tolerance)
{
    const QRectF& graph = transform.graph;
    const QRectF area = graph.adjusted(-margin, -margin, margin, margin);
    CurveGeometry geometry;
    QPolygonF run;
    const auto flush = [&]() {
        appendSimplified(run, tolerance, geometry.runs);
        run.clear();
    };

    double verticalTravel = 0;
    // The sampler puts a value that is not finite between parts of the curve
    // that must stay apart, such as the two sides of a pole or a jump.
    for (qsizetype i = 1; i < samples.size(); ++i) {
        const QPointF& from = samples.at(i - 1);
        const QPointF& to = samples.at(i);
        if (!std::isfinite(from.y()) || !std::isfinite(to.y())) {
            flush();
            continue;
        }
        QPointF a(transform.x(from.x()), transform.y(from.y()));
        QPointF b(transform.x(to.x()), transform.y(to.y()));
        const QPointF end = b;
        if (!clipLine(a, b, area)) {
            flush();
            continue;
        }
        if (run.isEmpty() || run.constLast() != a) {
            flush();
            run.append(a);
        }
        run.append(b);
        verticalTravel += qAbs(b.y() - a.y());
        // The curve leaves the area here, so the next line starts a new run.
        if (b != end)
            flush();
    }
    flush();
    // Dense curves can cover the same pixels hundreds of times.
    geometry.dense = verticalTravel > qMax(graph.width() * 12, graph.height() * 8);
    return geometry;
}

CurveGeometry contourGeometry(const QVector<QPointF>& samples, const PlotTransform& transform,
                              double margin, double tolerance)
{
    const QRectF& graph = transform.graph;
    const QRectF area = graph.adjusted(-margin, -margin, margin, margin);
    CurveGeometry geometry;
    QPolygonF run;
    double travel = 0;
    const auto flush = [&]() {
        if (run.size() >= 2) {
            // A run that never moves, such as an isolated zero found from
            // neighboring samples, is a dot.
            if (std::all_of(run.cbegin(), run.cend(), [&](const QPointF& point) { return point == run.first(); }))
                geometry.dots.append(run.first());
            else
                appendSimplifiedPath(run, tolerance, geometry.runs);
        }
        run.clear();
    };
    const auto toPixels = [&](const QPointF& point) { return QPointF(transform.x(point.x()), transform.y(point.y())); };
    qsizetype start = 0;
    for (qsizetype end = 0; end <= samples.size(); ++end) {
        if (end < samples.size() && std::isfinite(samples.at(end).x()) && std::isfinite(samples.at(end).y()))
            continue;
        // The points from start to end form one polyline.
        if (end - start == 1) {
            const QPointF dot = toPixels(samples.at(start));
            if (area.contains(dot))
                geometry.dots.append(dot);
        }
        for (qsizetype i = start + 1; i < end; ++i) {
            QPointF a = toPixels(samples.at(i - 1));
            QPointF b = toPixels(samples.at(i));
            const QPointF last = b;
            if (!clipLine(a, b, area)) {
                flush();
                continue;
            }
            if (run.isEmpty() || run.constLast() != a) {
                flush();
                run.append(a);
            }
            run.append(b);
            travel += std::hypot(b.x() - a.x(), b.y() - a.y());
            // The curve leaves the area here, so the next line starts a new run.
            if (b != last)
                flush();
        }
        flush();
        start = end + 1;
    }
    // Contours closer than a few pixels on average fill the graph.
    geometry.dense = travel > graph.width() * graph.height() / 4;
    return geometry;
}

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

QPen PlotCanvas::curvePen(const Curve& curve, const QPalette& palette)
{
    QPen pen = curvePen(curve.style, palette);
    if (curve.color.isValid())
        pen.setColor(curve.color);
    pen.setWidthF(curve.lineWidth);
    return pen;
}

QRectF PlotCanvas::graphRect() const
{
    const QFontMetrics metrics = fontMetrics();
    return graphRectFor(rect(), verticalTicks(m_view, m_scales.y, height(), metrics), m_scales.y,
                        axisMultiplier(m_scales.y, m_view.yMin, m_view.yMax),
                        withinDecade(m_scales.x, m_view.xMin, m_view.xMax), metrics, font());
}

PlotRange PlotCanvas::range() const
{
    return PlotAxis::inverse(m_scales, m_view);
}

void PlotCanvas::setRange(const PlotRange& range)
{
    setAxes(m_scales, range);
}

bool PlotCanvas::setAxes(const PlotScales& scales, const PlotRange& range)
{
    if (!validRange(scales, range))
        return false;
    PlotRange view = PlotAxis::forward(scales, range);
    const PlotRange current = this->range();
    // Bounds that the view shows already keep their transformed values, so
    // that taking them back, as from the Axes dialog, moves nothing. Others
    // come within the limits, which bounds typed in reach only up to
    // rounding.
    const auto keep = [](bool sameScale, double typed, double shown, double transformed, double& bound) {
        if (!sameScale || typed != shown)
            return false;
        bound = transformed;
        return true;
    };
    const bool sameX = scales.x == m_scales.x;
    const bool keptXMin = keep(sameX, range.xMin, current.xMin, m_view.xMin, view.xMin);
    const bool keptXMax = keep(sameX, range.xMax, current.xMax, m_view.xMax, view.xMax);
    if (!keptXMin || !keptXMax)
        PlotAxis::constrain(PlotAxis::limits(scales.x), view.xMin, view.xMax);
    const bool sameY = scales.y == m_scales.y;
    const bool keptYMin = keep(sameY, range.yMin, current.yMin, m_view.yMin, view.yMin);
    const bool keptYMax = keep(sameY, range.yMax, current.yMax, m_view.yMax, view.yMax);
    if (!keptYMin || !keptYMax)
        PlotAxis::constrain(PlotAxis::limits(scales.y), view.yMin, view.yMax);
    applyView(scales, view);
    return true;
}

void PlotCanvas::setScales(const PlotScales& scales)
{
    PlotRange view = m_view;
    const PlotRange range = this->range();
    if (scales.x != m_scales.x) {
        const PlotAxis::Bounds bounds = PlotAxis::boundsFor(scales.x, range.xMin, range.xMax);
        view.xMin = PlotAxis::forward(scales.x, bounds.minimum);
        view.xMax = PlotAxis::forward(scales.x, bounds.maximum);
    }
    if (scales.y != m_scales.y) {
        const PlotAxis::Bounds bounds = PlotAxis::boundsFor(scales.y, range.yMin, range.yMax);
        view.yMin = PlotAxis::forward(scales.y, bounds.minimum);
        view.yMax = PlotAxis::forward(scales.y, bounds.maximum);
    }
    applyView(scales, view);
}

void PlotCanvas::resetView()
{
    applyView(m_scales, PlotAxis::forward(m_scales, PlotAxis::defaultRange(m_scales)));
}

QJsonObject PlotCanvas::viewState() const
{
    QJsonObject state;
    if (!(m_view == PlotAxis::forward(m_scales, PlotAxis::defaultRange(m_scales))))
        state.insert(QStringLiteral("range"), rangeToJson(range()));
    if (m_scales.x == PlotScale::Log10)
        state.insert(xScaleKey(), logScaleName());
    if (m_scales.y == PlotScale::Log10)
        state.insert(yScaleKey(), logScaleName());
    return state;
}

void PlotCanvas::restoreViewState(const QJsonObject& state)
{
    const PlotScales scales{scaleFromJson(state.value(xScaleKey())), scaleFromJson(state.value(yScaleKey()))};
    const PlotRange range
        = rangeFromJson(state.value(QStringLiteral("range")).toObject(), PlotAxis::defaultRange(scales));
    // Saved views may predate the current navigation limits, or hold bounds
    // that do not suit their scales.
    const PlotAxis::Bounds x = PlotAxis::boundsFor(scales.x, range.xMin, range.xMax);
    const PlotAxis::Bounds y = PlotAxis::boundsFor(scales.y, range.yMin, range.yMax);
    applyView(scales, PlotAxis::forward(scales, {x.minimum, x.maximum, y.minimum, y.maximum}));
}

void PlotCanvas::navigateTo(PlotRange view)
{
    PlotAxis::constrain(PlotAxis::limits(m_scales.x), view.xMin, view.xMax);
    PlotAxis::constrain(PlotAxis::limits(m_scales.y), view.yMin, view.yMax);
    applyView(m_scales, view);
}

void PlotCanvas::applyView(const PlotScales& scales, const PlotRange& view)
{
    if (m_scales == scales && m_view == view)
        return;

    m_scales = scales;
    m_view = view;
    update();
    emit viewChanged();
}

void PlotCanvas::setCurves(QVector<Curve> curves, int focusedStyle)
{
    m_curves = std::move(curves);
    m_focusedStyle = focusedStyle;
    update();
}

void PlotCanvas::setGrid(Settings::PlotsGrid grid)
{
    m_grid = grid;
    update();
}

void PlotCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().base());
    const QFontMetrics metrics = fontMetrics();
    const QList<PlotTick> yTicks = verticalTicks(m_view, m_scales.y, height(), metrics);
    const QRectF graph = graphRectFor(rect(), yTicks, m_scales.y, axisMultiplier(m_scales.y, m_view.yMin, m_view.yMax),
                                      withinDecade(m_scales.x, m_view.xMin, m_view.xMax), metrics, font());
    const PlotTransform transform{m_view, graph};
    const auto xPixel = [&](double x) { return transform.x(x); };
    const auto yPixel = [&](double y) { return transform.y(y); };
    const QColor text = palette().color(QPalette::Text);
    QColor grid = text;
    grid.setAlpha(38);
    QColor minorGrid = text;
    minorGrid.setAlpha(18);
    const QList<PlotTick> xTicks = horizontalTicks(m_view, m_scales.x, graph.width());
    if (m_grid == Settings::PlotsGridCartesian) {
        for (const PlotTick& tick : xTicks) {
            const double x = xPixel(tick.position);
            painter.setPen(tick.minor ? minorGrid : grid);
            painter.drawLine(QPointF(x, graph.top()), QPointF(x, graph.bottom()));
        }
        for (const PlotTick& tick : yTicks) {
            const double y = yPixel(tick.position);
            painter.setPen(tick.minor ? minorGrid : grid);
            painter.drawLine(QPointF(graph.left(), y), QPointF(graph.right(), y));
        }
    }
    painter.setPen(text);
    for (const AxisLabel& label : axisLabels(graph, xTicks, yTicks, metrics)) {
        if (label.scripted)
            ScriptedText::drawAt(&painter, label.origin, label.text, font());
        else
            painter.drawText(label.origin, label.text);
    }

    painter.setPen(legibleForegroundForBackground(palette().color(QPalette::Base),
                                                  palette().color(QPalette::Mid), 3.0));
    painter.drawRect(graph);
    // An axis through zero shows only where the scale across it has a zero.
    if (m_scales.x == PlotScale::Linear && m_view.xMin < 0 && m_view.xMax > 0)
        painter.drawLine(QPointF(xPixel(0), graph.top()), QPointF(xPixel(0), graph.bottom()));
    if (m_scales.y == PlotScale::Linear && m_view.yMin < 0 && m_view.yMax > 0)
        painter.drawLine(QPointF(graph.left(), yPixel(0)), QPointF(graph.right(), yPixel(0)));

    painter.save();
    painter.setClipRect(graph);
    painter.setRenderHint(QPainter::Antialiasing);
    // Points this close to a straight line, in device pixels, do not change
    // the stroke on screen, but each one adds a join to stroke.
    const double tolerance = 0.05 / painter.device()->devicePixelRatioF();
    const auto fillAreas = [&](const Curve& curve) {
        if ((curve.areas.isEmpty() && curve.polygons.isEmpty()) || curve.fillOpacity <= 0)
            return;
        // One path, so that neighboring parts leave no seams.
        const QRectF area = graph.adjusted(-1, -1, 1, 1);
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        for (const QRectF& rect : curve.areas) {
            const QRectF pixels = QRectF(QPointF(transform.x(rect.left()), transform.y(rect.bottom())),
                                         QPointF(transform.x(rect.right()), transform.y(rect.top())))
                                      .normalized().intersected(area);
            if (!pixels.isEmpty())
                path.addRect(pixels);
        }
        for (const QPolygonF& polygon : curve.polygons) {
            QPolygonF pixels;
            pixels.reserve(polygon.size());
            for (const QPointF& point : polygon)
                pixels.append(QPointF(transform.x(point.x()), transform.y(point.y())));
            if (pixels.boundingRect().intersects(area))
                path.addPolygon(pixels);
        }
        QColor fill = curvePen(curve, palette()).color();
        fill.setAlphaF(qBound(0.0, curve.fillOpacity, 1.0));
        // A region is made of many rectangles and polygons that share edges.
        // Smoothed, each pixel on a shared edge gets its coverage from parts
        // that do not quite add up, which shows as faint seams along the
        // cells near the boundary. Without smoothing, each pixel is either
        // in the region or not. The curve, which stays smooth, covers the
        // stepped edge of the fill.
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.fillPath(path, fill);
    };
    const auto drawLines = [&](const QVector<QPointF>& samples, bool contour, bool dashed, QPen pen) {
        const double margin = pen.widthF() + 1;
        const CurveGeometry geometry = contour ? contourGeometry(samples, transform, margin, tolerance)
                                               : curveGeometry(samples, transform, margin, tolerance);
        // Use Qt's narrow raster line for dense curves instead of smoothing
        // every overlapping edge.
        painter.setRenderHint(QPainter::Antialiasing, !geometry.dense);
        pen.setCapStyle(geometry.dense ? Qt::FlatCap : Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        if (geometry.dense)
            pen.setWidth(0);
        // Dashes of three pen widths, with gaps of two.
        const double dashUnit = qMax(1.0, pen.widthF());
        if (dashed) {
            pen.setDashPattern({3, 2});
            pen.setCapStyle(Qt::FlatCap);
        }
        painter.setPen(pen);
        // Stroke each run as a few short polylines. Stroking every segment
        // alone costs far more, while the time Qt needs to fill one stroke
        // grows quickly when a long path turns back over itself.
        constexpr qsizetype polylinePoints = 64;
        for (const QPolygonF& run : geometry.runs) {
            double length = 0;
            for (qsizetype start = 0; start + 1 < run.size(); start += polylinePoints - 1) {
                const qsizetype count = qMin(polylinePoints, run.size() - start);
                if (dashed) {
                    // Continue the dashes of the polyline before.
                    pen.setDashOffset(length / dashUnit);
                    painter.setPen(pen);
                    for (qsizetype k = start + 1; k < start + count; ++k)
                        length += QLineF(run.at(k - 1), run.at(k)).length();
                }
                painter.drawPolyline(run.constData() + start, int(count));
            }
        }
        if (geometry.dots.isEmpty())
            return;
        if (dashed) {
            // An open circle for a point left out of a region.
            QPen ring = pen;
            ring.setStyle(Qt::SolidLine);
            ring.setWidthF(qMax(1.0, pen.widthF() * 0.75));
            painter.setPen(ring);
            painter.setBrush(palette().base());
            const double radius = qMax(2.5, pen.widthF() * 1.5);
            for (const QPointF& dot : std::as_const(geometry.dots))
                painter.drawEllipse(dot, radius, radius);
            painter.setBrush(Qt::NoBrush);
            return;
        }
        // The round cap of the pen gives each dot the width of the curve.
        painter.drawPoints(geometry.dots.constData(), int(geometry.dots.size()));
    };
    const auto drawCurve = [&](const Curve& curve) {
        QPen pen = curvePen(curve, palette());
        if (m_curves.size() > 1 && curve.style == m_focusedStyle)
            pen.setWidthF(curve.lineWidth + 1.5);
        if (!curve.samples.isEmpty())
            drawLines(curve.samples, curve.contour, false, pen);
        if (!curve.dashedSamples.isEmpty())
            drawLines(curve.dashedSamples, true, true, pen);
    };
    // Areas first, so that no fill covers the lines of another curve.
    const Curve* focused = nullptr;
    for (const Curve& curve : m_curves) {
        if (curve.style == m_focusedStyle)
            focused = &curve;
        else
            fillAreas(curve);
    }
    if (focused)
        fillAreas(*focused);
    for (const Curve& curve : m_curves) {
        if (&curve != focused)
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

QList<PlotCanvas::AxisLabel> PlotCanvas::axisLabels() const
{
    const QFontMetrics metrics = fontMetrics();
    const QList<PlotTick> yTicks = verticalTicks(m_view, m_scales.y, height(), metrics);
    const QRectF graph = graphRectFor(rect(), yTicks, m_scales.y, axisMultiplier(m_scales.y, m_view.yMin, m_view.yMax),
                                      withinDecade(m_scales.x, m_view.xMin, m_view.xMax), metrics, font());
    return axisLabels(graph, horizontalTicks(m_view, m_scales.x, graph.width()), yTicks, metrics);
}

QList<PlotCanvas::AxisLabel> PlotCanvas::axisLabels(const QRectF& graph, const QList<PlotTick>& xTicks,
                                                    const QList<PlotTick>& yTicks, const QFontMetrics& metrics) const
{
    const PlotTransform transform{m_view, graph};
    const double textHeight = metrics.ascent() + metrics.descent();
    const bool xScripted = m_scales.x == PlotScale::Log10;
    const bool yScripted = m_scales.y == PlotScale::Log10;
    QList<AxisLabel> labels;
    // Each multiplier lies beside the graph, clear of the tick labels: the
    // one of the X axis right of its end, above the row of X labels, in the
    // room the graph leaves for it, and the one of the Y axis at the top of
    // the column of Y labels, which tick labels then keep clear of.
    const QString xMultiplier = axisMultiplier(m_scales.x, m_view.xMin, m_view.xMax);
    if (!xMultiplier.isEmpty()) {
        const int multiplierWidth = ::labelWidth(xMultiplier, m_scales.x, metrics, font());
        const QPointF origin(graph.right() + 4, graph.bottom() - metrics.descent());
        labels.append({Qt::Horizontal, xMultiplier, origin,
                       QRectF(origin.x(), origin.y() - metrics.ascent(), multiplierWidth, textHeight), true, true});
    }
    double rightmostLabel = -5;
    for (const PlotTick& tick : xTicks) {
        if (tick.label.isEmpty())
            continue;
        const int labelWidth = ::labelWidth(tick.label, m_scales.x, metrics, font());
        const double left = qBound(0.0, transform.x(tick.position) - labelWidth / 2.0,
                                   qMax(0.0, width() - 1.0 - labelWidth));
        if (left < rightmostLabel + 5)
            continue;
        // A label too wide for the whole chart is left out.
        if (xScripted && left + labelWidth > width())
            continue;
        const QPointF origin(left, graph.bottom() + metrics.ascent() + 4);
        labels.append({Qt::Horizontal, tick.label, origin,
                       QRectF(left, origin.y() - metrics.ascent(), labelWidth, textHeight), xScripted});
        rightmostLabel = left + labelWidth;
    }
    // Labels of a logarithmic axis are closer together where its scale
    // stretches the least. Each one keeps clear of the one below it.
    double lowestLabelTop = std::numeric_limits<double>::infinity();
    double yLabelsTop = 0;
    const QString yMultiplier = axisMultiplier(m_scales.y, m_view.yMin, m_view.yMax);
    if (!yMultiplier.isEmpty()) {
        const int multiplierWidth = ::labelWidth(yMultiplier, m_scales.y, metrics, font());
        const QPointF origin(qMax(0.0, graph.left() - multiplierWidth - 5), metrics.ascent());
        labels.append({Qt::Vertical, yMultiplier, origin, QRectF(origin.x(), 0, multiplierWidth, textHeight), true, true});
        yLabelsTop = textHeight + 2;
    }
    for (const PlotTick& tick : yTicks) {
        if (tick.label.isEmpty())
            continue;
        const double baseline = transform.y(tick.position) + (metrics.ascent() - metrics.descent()) / 2.0;
        if (yScripted) {
            if (baseline + metrics.descent() > lowestLabelTop - 2)
                continue;
            // A label that does not fit beside the chart, at its top or
            // bottom edge, or below the multiplier, is left out rather than
            // cut short.
            const int labelWidth = ::labelWidth(tick.label, m_scales.y, metrics, font());
            if (labelWidth > graph.left() - 6 || baseline - metrics.ascent() < yLabelsTop
                || baseline + metrics.descent() > height()) {
                continue;
            }
            lowestLabelTop = baseline - metrics.ascent();
            const QPointF origin(graph.left() - labelWidth - 5, baseline);
            labels.append({Qt::Vertical, tick.label, origin,
                           QRectF(origin.x(), baseline - metrics.ascent(), labelWidth, textHeight), true});
            continue;
        }
        const QString text = metrics.elidedText(tick.label, Qt::ElideLeft, int(graph.left()) - 6);
        const int labelWidth = metrics.horizontalAdvance(text);
        const QPointF origin(graph.left() - labelWidth - 5, baseline);
        labels.append({Qt::Vertical, text, origin,
                       QRectF(origin.x(), baseline - metrics.ascent(), labelWidth, textHeight)});
    }
    return labels;
}

void PlotCanvas::pan(const PlotRange& view, const QPointF& offset)
{
    const QRectF graph = graphRect();
    PlotRange next = view;
    PlotAxis::pan(PlotAxis::limits(m_scales.x), next.xMin, next.xMax, -view.width() * (offset.x() / graph.width()));
    PlotAxis::pan(PlotAxis::limits(m_scales.y), next.yMin, next.yMax, view.height() * (offset.y() / graph.height()));
    applyView(m_scales, next);
}

void PlotCanvas::zoom(double factor, Qt::KeyboardModifiers modifiers,
                      std::optional<QPointF> anchor)
{
    // Keeps the value under the anchor point at the same place on screen.
    // Without an anchor, the middle of the view stays in place. Each axis
    // zooms in its transformed coordinates, so a logarithmic axis changes
    // how many decades it shows.
    const QRectF graph = graphRect();
    const double xFraction = anchor
        ? qBound(0.0, (anchor->x() - graph.left()) / graph.width(), 1.0) : 0.5;
    const double yFraction = anchor
        ? qBound(0.0, (graph.bottom() - anchor->y()) / graph.height(), 1.0) : 0.5;
    PlotRange view = m_view;
    if (!(modifiers & Qt::ShiftModifier))
        PlotAxis::zoom(PlotAxis::limits(m_scales.y), view.yMin, view.yMax, yFraction, factor);
    if (!(modifiers & Qt::AltModifier)) {
        const double value = view.xMin + view.width() * xFraction;
        PlotAxis::zoom(PlotAxis::limits(m_scales.x), view.xMin, view.xMax, xFraction, factor);
        if (anchor) {
            // The Y labels can change the graph width, so place X with the new graph.
            const QFontMetrics metrics = fontMetrics();
            const QRectF next
                = graphRectFor(rect(), verticalTicks(view, m_scales.y, height(), metrics), m_scales.y,
                               axisMultiplier(m_scales.y, view.yMin, view.yMax),
                               withinDecade(m_scales.x, view.xMin, view.xMax), metrics, font());
            const double nextFraction = qBound(0.0, (anchor->x() - next.left()) / next.width(), 1.0);
            const double width = view.width();
            view.xMin = value - width * nextFraction;
            view.xMax = view.xMin + width;
        }
    }
    navigateTo(view);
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
    zoom(std::pow(0.8, amount / 120.0), modifiers, position);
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
    m_dragView = m_view;
    m_dragOrigin = event->position();
    m_dragging = true;
    setCursor(Qt::ClosedHandCursor);
}

void PlotCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging)
        pan(m_dragView, event->position() - m_dragOrigin);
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
    case Qt::Key_Left: pan(m_view, {dx, 0}); break;
    case Qt::Key_Right: pan(m_view, {-dx, 0}); break;
    case Qt::Key_Up: pan(m_view, {0, dy}); break;
    case Qt::Key_Down: pan(m_view, {0, -dy}); break;
    case Qt::Key_Plus: zoom(0.8, Qt::NoModifier); break;
    case Qt::Key_Minus: zoom(1.25, Qt::NoModifier); break;
    default: QWidget::keyPressEvent(event); break;
    }
}
