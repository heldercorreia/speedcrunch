// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotcanvas.h"

#include "core/settings/settings.h"
#include "gui/theme/oklchutils.h"
#include "gui/plots/plotpolargrid.h"
#include "gui/plots/plotpolarlabels.h"
#include "gui/plots/plotstrips.h"
#include "gui/plots/plotticks.h"
#include "gui/plots/plottransform.h"
#include "gui/text/scriptedtext.h"

#include <QApplication>
#include <QBackingStore>
#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QFrame>
#include <QHash>
#include <QHelpEvent>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPaintEngine>
#include <QPainter>
#include <QLineF>
#include <QPainterPath>
#include <QPolygonF>
#include <QtMath>

#include <algorithm>
#include <array>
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

// Regions with at least this many points take long enough to paint to hold
// up navigation.
constexpr qsizetype heavyCurvePoints = 6000;
// While the view moves, and until it has stood still this long, such curves
// show as they were painted before. Then they are painted in slices.
constexpr int viewSettleMs = 80;
constexpr int layerSliceMs = 6;
// They are painted anew at once where they would show larger or smaller than
// before by more than this factor, or fill less than this share of the graph.
constexpr double maxPreviewZoom = 2;
constexpr double minPreviewShare = 0.5;
// Smoothing more device pixels than this takes longer than a frame.
constexpr double maxSmoothPixels = 4e6;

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

// How much of the text color grid lines have, from 0 to 255.
constexpr int gridOpacity = 38;
// The contrast of the lines of a polar grid to the background. They stay
// below the axes, which have a contrast of at least 3. Thin lines need more
// contrast where they are brighter than the background.
constexpr double polarLineContrast = 1.6;
constexpr double polarLineContrastInDark = 1.9;
// How much of the text color the labels of a polar grid have, from 0 to 1,
// below those of the axes, unless that leaves them with too little contrast.
constexpr double polarLabelOpacity = 0.8;
constexpr double polarLabelContrast = 4.5;
// The steps in which a ray of a polar grid fades in.
constexpr int polarFadeSteps = 8;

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

// Position measured from each axis minimum, in either pixels or plot coordinates.
QPointF fractionsAt(const QRectF& graph, const std::optional<QPointF>& anchor)
{
    if (!anchor)
        return {0.5, 0.5};
    return {qBound(0.0, (anchor->x() - graph.left()) / graph.width(), 1.0),
            qBound(0.0, (graph.bottom() - anchor->y()) / graph.height(), 1.0)};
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
    // The length of all runs of a contour.
    double travel = 0;
};

// Whether the strokes of a contour cover most of the place where it lies, as
// for many narrow lobes. Dashes that line up then join across neighboring
// strokes into bands that are no part of any of them.
bool crowded(const CurveGeometry& geometry, double width)
{
    constexpr double leastTravel = 4000;
    constexpr double coveredShare = 0.6;
    if (geometry.dense || geometry.travel < leastTravel)
        return false;
    QRectF bounds;
    for (const QPolygonF& run : geometry.runs)
        bounds |= run.boundingRect();
    return geometry.travel * width > coveredShare * bounds.width() * bounds.height();
}

CurveGeometry curveGeometry(const QVector<QPointF>& samples, const PlotTransform& transform, const QRectF& part,
                            double margin, double tolerance)
{
    const QRectF& graph = transform.graph;
    const QRectF area = part.adjusted(-margin, -margin, margin, margin);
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
        if (!clipPlotLine(a, b, area)) {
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

CurveGeometry contourGeometry(const QVector<QPointF>& samples, const PlotTransform& transform, const QRectF& part,
                              double margin, double tolerance)
{
    const QRectF& graph = transform.graph;
    const QRectF area = part.adjusted(-margin, -margin, margin, margin);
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
            if (!clipPlotLine(a, b, area)) {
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
    geometry.travel = travel;
    return geometry;
}

// Anchor each dash to a screen direction close to the line's tangent. Two
// nearby contours then share their dash gaps even if they reach those
// points by different routes. A shift, in dashes and gaps, moves them.
QPainterPath dashedContour(const QPointF* points, qsizetype count, double width, double shift = 0)
{
    constexpr double diagonal = 0.7071067811865475244;
    const QPointF directions[]{{1, 0}, {0, 1}, {diagonal, diagonal}, {diagonal, -diagonal}};
    const double period = 5 * width;
    QPainterPath path;
    for (qsizetype k = 1; k < count; ++k) {
        const QPointF& a = points[k - 1];
        const QPointF& b = points[k];
        double longest = 0;
        QPointF axis;
        for (const QPointF& direction : directions) {
            const double projected = qAbs(QPointF::dotProduct(b - a, direction));
            if (projected > longest) {
                longest = projected;
                axis = direction;
            }
        }
        if (!(longest > 0))
            continue;
        const double first = QPointF::dotProduct(a, axis) + shift * period;
        const double last = QPointF::dotProduct(b, axis) + shift * period;
        const bool forward = first < last;
        const double low = qMin(first, last);
        const double high = qMax(first, last);
        if (!(high > low))
            continue;
        const auto at = [&](double distance) {
            if (distance == first)
                return a;
            if (distance == last)
                return b;
            return a + (b - a) * ((distance - first) / (last - first));
        };
        const int from = int(std::floor(first / period));
        const int to = int(std::floor(last / period));
        const int step = forward ? 1 : -1;
        for (int band = from; band != to + step; band += step) {
            const double start = qMax(low, band * period);
            const double end = qMin(high, band * period + 3 * width);
            if (!(start < end))
                continue;
            const QPointF p = at(forward ? start : end);
            const QPointF q = at(forward ? end : start);
            if (path.isEmpty() || path.currentPosition() != p)
                path.moveTo(p);
            path.lineTo(q);
        }
    }
    return path;
}

// An arrow along a parametric curve, in pixels.
struct Arrow {
    QPointF center;
    QPointF direction;
};

// Places arrows one spacing apart along the drawn runs of a curve, measured
// on screen, so that they spread evenly however fast the parameter moves
// the curve, and never more than a few on a very long curve.
QVector<Arrow> arrowsAlong(const QList<QPolygonF>& runs, double spacing, int maxArrows, double endMargin)
{
    double total = 0;
    QVector<double> lengths;
    lengths.reserve(runs.size());
    for (const QPolygonF& run : runs) {
        double length = 0;
        for (qsizetype k = 1; k < run.size(); ++k)
            length += QLineF(run.at(k - 1), run.at(k)).length();
        lengths.append(length);
        total += length;
    }
    if (!(total > 0))
        return {};
    spacing = qMax(spacing, total / maxArrows);
    QVector<Arrow> arrows;
    double next = spacing / 2;
    double travelled = 0;
    for (qsizetype index = 0; index < runs.size(); ++index) {
        const QPolygonF& run = runs.at(index);
        const double first = travelled + endMargin;
        const double last = travelled + lengths.at(index) - endMargin;
        for (qsizetype k = 1; k < run.size(); ++k) {
            const QPointF a = run.at(k - 1);
            const QPointF b = run.at(k);
            const double length = QLineF(a, b).length();
            if (!(length > 0))
                continue;
            for (; next <= travelled + length; next += spacing) {
                if (endMargin == 0 || (next >= first && next <= last))
                    arrows.append({a + (b - a) * ((next - travelled) / length), (b - a) / length});
            }
            travelled += length;
        }
    }
    return arrows;
}

// A dart that points along the arrow, size pixels long.
QPolygonF arrowHead(const Arrow& arrow, double size)
{
    const QPointF along = arrow.direction * (size / 2);
    const QPointF across = QPointF(-arrow.direction.y(), arrow.direction.x()) * (size * 0.42);
    return QPolygonF({arrow.center + along, arrow.center - along + across, arrow.center - along * 0.4,
                      arrow.center - along - across});
}

// A run without its stretch from its first point, where that point is the
// center of a circle, up to where it leaves the circle.
QPolygonF withoutStretchFrom(const QPolygonF& run, const QPointF& center, double radius)
{
    if (run.isEmpty() || QLineF(run.first(), center).length() > 0.5)
        return run;
    for (qsizetype k = 1; k < run.size(); ++k) {
        if (QLineF(run.at(k), center).length() <= radius)
            continue;
        // Where the segment that leaves the circle crosses it.
        const QPointF a = run.at(k - 1);
        const QPointF d = run.at(k) - a;
        const QPointF f = a - center;
        const double dd = QPointF::dotProduct(d, d);
        const double fd = QPointF::dotProduct(f, d);
        const double discriminant = fd * fd - dd * (QPointF::dotProduct(f, f) - radius * radius);
        const double s = dd > 0 && discriminant >= 0 ? qBound(0.0, (-fd + std::sqrt(discriminant)) / dd, 1.0) : 1.0;
        QPolygonF rest;
        rest.reserve(run.size() - k + 1);
        rest.append(a + s * d);
        rest += run.mid(k);
        return rest;
    }
    return {};
}

// A color over an opaque background at an opacity, as an opaque color.
QColor blended(const QColor& background, const QColor& color, double opacity)
{
    const auto mix = [opacity](float from, float to) { return float(from + (to - from) * opacity); };
    return QColor::fromRgbF(mix(background.redF(), color.redF()), mix(background.greenF(), color.greenF()),
                            mix(background.blueF(), color.blueF()));
}

QPolygonF reversed(QPolygonF run)
{
    std::reverse(run.begin(), run.end());
    return run;
}

}

struct PlotCanvas::PolarGridLayout {
    // What it depends on.
    PlotRange view;
    QRectF graph;
    double devicePixelRatio;
    PlotPolarGridSettings settings;
    char angleUnit;
    char radix;
    QFont font;
    QList<QRectF> occupied;

    // Lines along the axes, drawn as sharp as those of a Cartesian grid,
    // parts of rays that fade in, the faintest first, and other lines.
    QList<QLineF> straightLines;
    std::array<QList<QLineF>, polarFadeSteps> fadingLines;
    QList<QLineF> lines;
    QList<PlotPolarLabels::Label> labels;
};

PlotCanvas::~PlotCanvas() = default;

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
    m_layerTimer.setSingleShot(true);
    connect(&m_layerTimer, &QTimer::timeout, this, &PlotCanvas::continueCurveLayer);
    retranslate();
}

void PlotCanvas::retranslate()
{
    setAccessibleName(tr("Plot"));
    setToolTip(equalAxesActive()
        ? tr("Drag to pan. Scroll to zoom.\n"
             "Click the plot, then use arrows to pan or + and − to zoom.")
        : tr("Drag to pan. Scroll to zoom.\n"
             "Click the plot, then use arrows to pan or + and − to zoom.\n"
             "Scroll over the bottom labels for X or the left labels for Y.\n"
             "Over the plot, hold Shift for X or Alt for Y while scrolling."));
    refreshTraceText();
}

void PlotCanvas::setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_toolTipTheme = theme;
    ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
}

void PlotCanvas::showPlotToolTip(const QString& text, const QPoint& globalPosition, int durationMs)
{
    if (!m_toolTipPopup) {
        m_toolTipPopup = ToolTipStyleUtils::createPopup(this, QStringLiteral("plotToolTip"),
                                                      QStringLiteral("plotToolTipLabel"),
                                                      Qt::PlainText, &m_toolTipLabel, true);
        ToolTipStyleUtils::applyPopupTheme(m_toolTipPopup, m_toolTipLabel, this, m_toolTipTheme);
    }
    ToolTipStyleUtils::showPopup(m_toolTipPopup, m_toolTipLabel, text, this, globalPosition, m_toolTipTheme.cornerRadius);
    m_toolTipTimer.start(durationMs);
}

bool PlotCanvas::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::ShortcutOverride: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (((m_tracing || m_intersectionSelection || m_intersectionHover) && key->key() == Qt::Key_Escape)
            || (m_intersectionsEnabled && key->key() == Qt::Key_Space && !m_intersections.isEmpty())
            || (m_traceSelected && (key->key() == Qt::Key_Left || key->key() == Qt::Key_Right))) {
            event->accept();
            return true;
        }
        break;
    }
    case QEvent::ToolTip: {
        if (m_tracing || inspectedIntersection())
            return true;
        const auto* help = static_cast<QHelpEvent*>(event);
        showPlotToolTip(toolTip(), help->globalPos(), 10000);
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
        if (event->type() == QEvent::Leave) {
            if (m_intersectionsEnabled)
                clearIntersectionHover();
            if (m_tracing)
                emit traceLeft();
        }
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
    else if (event->type() == QEvent::FontChange)
        refreshGraphLayout();
    else if (event->type() == QEvent::PaletteChange)
        emit colorsChanged();
    if (event->type() == QEvent::FontChange || event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange || event->type() == QEvent::LanguageChange) {
        dropCurveLayer();
        updatePlot();
    }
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
    return m_equalGraph ? *m_equalGraph : naturalGraphRect(m_scales, m_view);
}

QRectF PlotCanvas::naturalGraphRect(const PlotScales& scales, const PlotRange& view) const
{
    const QFontMetrics metrics = fontMetrics();
    return graphRectFor(rect(), verticalTicks(view, scales.y, height(), metrics), scales.y,
                        axisMultiplier(scales.y, view.yMin, view.yMax),
                        withinDecade(scales.x, view.xMin, view.xMax), metrics, font());
}

void PlotCanvas::setEqualAxes(bool enabled)
{
    if (m_equalAxes == enabled)
        return;
    m_equalAxes = enabled;
    retranslate();
    const PlotRange oldView = m_view;
    if (equalAxesActive() && !m_equalGraph)
        applyView(m_scales, m_view);
    // Save the preference even if the bounds did not change.
    if (m_view == oldView)
        emit viewChanged();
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
    return setAxes(scales, range, axesState());
}

bool PlotCanvas::setAxes(const PlotScales& scales, const PlotRange& range, const AxesState& from)
{
    if (!validRange(scales, range))
        return false;
    PlotRange view = PlotAxis::forward(scales, range);
    const PlotRange current = PlotAxis::inverse(from.scales, from.view);
    // Bounds that the view shows already keep their transformed values, so
    // that taking them back, as from the Axes & Grid dialog, moves nothing.
    // Others come within the limits, which bounds typed in reach only up to
    // rounding.
    const auto keep = [](bool sameScale, double typed, double shown, double transformed, double& bound) {
        if (!sameScale || typed != shown)
            return false;
        bound = transformed;
        return true;
    };
    const bool sameX = scales.x == from.scales.x;
    const bool keptXMin = keep(sameX, range.xMin, current.xMin, from.view.xMin, view.xMin);
    const bool keptXMax = keep(sameX, range.xMax, current.xMax, from.view.xMax, view.xMax);
    if (!keptXMin || !keptXMax)
        PlotAxis::constrain(PlotAxis::limits(scales.x), view.xMin, view.xMax);
    const bool sameY = scales.y == from.scales.y;
    const bool keptYMin = keep(sameY, range.yMin, current.yMin, from.view.yMin, view.yMin);
    const bool keptYMax = keep(sameY, range.yMax, current.yMax, from.view.yMax, view.yMax);
    if (!keptYMin || !keptYMax)
        PlotAxis::constrain(PlotAxis::limits(scales.y), view.yMin, view.yMax);
    const bool changedX = !keptXMin || !keptXMax;
    const bool changedY = !keptYMin || !keptYMax;
    if (!changedX && !changedY) {
        restoreAxes(from);
        return true;
    }
    std::optional<Qt::Orientation> fixedAxis;
    if (m_equalAxes && scales.canHaveEqualAxes()) {
        // A scale change can supply new bounds by itself. Only bounds that
        // differ from that conversion count as an explicit range edit.
        const auto edited = [](PlotScale scale, bool sameScale, bool changed,
                               const PlotAxis::Bounds& typed, const PlotAxis::Bounds& previous) {
            return sameScale ? changed : !(typed == PlotAxis::boundsFor(scale, previous.minimum, previous.maximum));
        };
        const bool editedX = edited(scales.x, sameX, changedX, {range.xMin, range.xMax}, {current.xMin, current.xMax});
        const bool editedY = edited(scales.y, sameY, changedY, {range.yMin, range.yMax}, {current.yMin, current.yMax});
        if (editedX != editedY)
            fixedAxis = editedX ? Qt::Horizontal : Qt::Vertical;
    }
    applyView(scales, view, fixedAxis);
    return true;
}

PlotCanvas::AxesState PlotCanvas::axesState() const
{
    AxesState state;
    state.scales = m_scales;
    state.view = m_view;
    state.equalGraph = m_equalGraph;
    state.resizeReference = m_resizeReference;
    state.restoredView = m_restoredView;
    state.size = size();
    return state;
}

void PlotCanvas::restoreAxes(const AxesState& state)
{
    if (!state.equalGraph || !isVisible()) {
        applyView(state.scales, state.view);
        m_restoredView = state.restoredView;
        return;
    }
    // Fitting equal axes into the same graph again could round their bounds.
    m_resizeReference = state.resizeReference;
    m_restoredView = state.restoredView;
    setViewport(state.scales, state.view, state.equalGraph, false);
    if (state.size != size())
        refreshGraphLayout();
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

void PlotCanvas::restoreViewState(const QJsonObject& state, bool equalAxes)
{
    const PlotScales scales{scaleFromJson(state.value(xScaleKey())), scaleFromJson(state.value(yScaleKey()))};
    const PlotRange range
        = rangeFromJson(state.value(QStringLiteral("range")).toObject(), PlotAxis::defaultRange(scales));
    // Saved views may predate the current navigation limits, or hold bounds
    // that do not suit their scales.
    const PlotAxis::Bounds x = PlotAxis::boundsFor(scales.x, range.xMin, range.xMax);
    const PlotAxis::Bounds y = PlotAxis::boundsFor(scales.y, range.yMin, range.yMax);
    m_equalAxes = equalAxes;
    m_equalGraph.reset();
    m_resizeReference.reset();
    const PlotRange view = PlotAxis::forward(scales, {x.minimum, x.maximum, y.minimum, y.maximum});
    applyView(scales, view);
    m_restoredView = view;
    retranslate();
}

void PlotCanvas::navigateTo(PlotRange view)
{
    if (!std::isfinite(view.width()) || !std::isfinite(view.height()) || view.width() <= 0 || view.height() <= 0)
        return;
    PlotAxis::constrain(PlotAxis::limits(m_scales.x), view.xMin, view.xMax);
    PlotAxis::constrain(PlotAxis::limits(m_scales.y), view.yMin, view.yMax);
    applyView(m_scales, view);
}

void PlotCanvas::applyView(const PlotScales& scales, const PlotRange& view, std::optional<Qt::Orientation> fixedAxis)
{
    const bool equalAxes = m_equalAxes && scales.canHaveEqualAxes();
    if (scales == m_scales && view == m_view && (!equalAxes || m_equalGraph))
        return;
    if (equalAxes && isVisible()) {
        const auto& limits = PlotAxis::limits(scales.x);
        applyEqualView(scales, view, [&](const QRectF& room) {
            return PlotAxis::equalViewport(limits, view, room, fixedAxis);
        });
    } else {
        setViewport(scales, view);
    }
}

void PlotCanvas::applyEqualView(const PlotScales& scales, const PlotRange& view,
                                const std::function<PlotAxis::Viewport(const QRectF&)>& layout, bool rememberScale)
{
    QRectF room = naturalGraphRect(scales, view);
    PlotAxis::Viewport next = layout(room);
    // Wider labels may need room after the bounds change. Keep the margins
    // already reserved during this pass so a tick change cannot toggle them
    // back and forth. Any labels still too wide can be elided or omitted.
    constexpr int maxLayoutPasses = 4;
    for (int pass = 0; pass < maxLayoutPasses && !next.graph.isEmpty() && !(next.view == view); ++pass) {
        const QRectF adjusted = room.intersected(naturalGraphRect(scales, next.view));
        if (adjusted == room || adjusted.isEmpty())
            break;
        room = adjusted;
        next = layout(room);
    }
    if (next.graph.isEmpty())
        setViewport(scales, rememberScale ? view : m_view, std::nullopt, rememberScale);
    else
        setViewport(scales, next.view, next.graph, rememberScale);
}

void PlotCanvas::setViewport(const PlotScales& scales, const PlotRange& view, std::optional<QRectF> graph,
                             bool rememberScale)
{
    const bool boundsChanged = m_scales != scales || !(m_view == view);
    const bool graphChanged = m_equalGraph != graph;
    const bool wasEqual = equalAxesActive();
    m_scales = scales;
    m_view = view;
    m_equalGraph = graph;
    if (boundsChanged)
        m_viewMoved.start();
    if (rememberScale) {
        m_restoredView.reset();
        m_resizeReference = graph ? std::make_optional(AxesState::ResizeReference{view, graph->width()}) : std::nullopt;
    }
    if (equalAxesActive() != wasEqual)
        retranslate();
    if (boundsChanged || graphChanged) {
        if (m_tracePoint)
            refreshTraceText();
        updatePlot();
    }
    if (boundsChanged)
        emit viewChanged();
    else if (graphChanged)
        emit graphSizeChanged();
}

void PlotCanvas::refreshGraphLayout()
{
    m_traceBackground = {};
    if (!isVisible()) {
        m_equalGraph.reset();
        return;
    }
    if (!equalAxesActive()) {
        m_equalGraph.reset();
        m_resizeReference.reset();
        updatePlot();
        emit graphSizeChanged();
    } else if (m_restoredView) {
        const PlotRange view = *m_restoredView;
        const auto& limits = PlotAxis::limits(m_scales.x);
        applyEqualView(m_scales, view, [&](const QRectF& room) {
            return PlotAxis::equalViewport(limits, view, room, std::nullopt);
        }, false);
    } else if (m_resizeReference) {
        const AxesState::ResizeReference reference = *m_resizeReference;
        const auto& limits = PlotAxis::limits(m_scales.x);
        applyEqualView(m_scales, reference.view, [&](const QRectF& room) {
            return PlotAxis::resizeEqualViewport(limits, reference.view, room, reference.graphWidth);
        }, false);
    } else {
        applyView(m_scales, m_view);
    }
}

void PlotCanvas::resizeEvent(QResizeEvent*)
{
    refreshGraphLayout();
}

void PlotCanvas::showEvent(QShowEvent*)
{
    if (!m_equalGraph)
        refreshGraphLayout();
}

void PlotCanvas::hideEvent(QHideEvent*)
{
    dropCurveLayer();
}

void PlotCanvas::setCurves(QVector<Curve> curves, int focusedStyle)
{
    // A change of how the curves look shows at once. New points for a view
    // can follow the ones before.
    const bool sameLook = m_focusedStyle == focusedStyle
        && std::equal(curves.cbegin(), curves.cend(), m_curves.cbegin(), m_curves.cend(), [](const Curve& a, const Curve& b) {
               return a.style == b.style && a.color == b.color && a.fillOpacity == b.fillOpacity
                   && a.lineWidth == b.lineWidth && a.directionArrows == b.directionArrows;
           });
    m_curves = std::move(curves);
    m_focusedStyle = focusedStyle;
    ++m_curveRevision;
    m_layerBuild.reset();
    qsizetype points = 0;
    for (const Curve& curve : std::as_const(m_curves)) {
        if (curve.areas.isEmpty() && curve.polygons.isEmpty() && curve.dashedSamples.isEmpty())
            continue;
        points += curve.samples.size() + curve.dashedSamples.size() + 4 * curve.areas.size();
        for (const QPolygonF& polygon : curve.polygons)
            points += polygon.size();
    }
    m_heavyCurves = points >= heavyCurvePoints;
    if (!m_heavyCurves || !sameLook)
        dropCurveLayer();
    updatePlot();
}

void PlotCanvas::dropCurveLayer()
{
    m_layerBuild.reset();
    m_curveLayer.reset();
    m_layerTimer.stop();
}

PlotCanvas::LayerKey PlotCanvas::layerKey(const QRectF& graph, double devicePixelRatio) const
{
    return {m_view, m_scales, graph, size(), devicePixelRatio, m_curveRevision};
}

bool PlotCanvas::buildCurveLayer(const LayerKey& key, int timeMs)
{
    if (!m_layerBuild || !(m_layerBuild->layer.key == key)) {
        m_layerBuild = std::make_unique<LayerBuild>();
        m_layerBuild->layer.key = key;
        QImage& image = m_layerBuild->layer.image;
        image = QImage(key.size * key.devicePixelRatio, QImage::Format_ARGB32_Premultiplied);
        if (image.isNull()) {
            m_layerBuild.reset();
            return false;
        }
        image.setDevicePixelRatio(key.devicePixelRatio);
        image.fill(Qt::transparent);
        m_layerBuild->jobs = curveJobs(key.graph, key.graph,
                                       QTransform::fromScale(key.devicePixelRatio, key.devicePixelRatio),
                                       key.devicePixelRatio, &m_layerBuild->layer.bounds);
        // Whole pixels, so that they stay apart from the empty ones around.
        m_layerBuild->layer.bounds = QRectF(m_layerBuild->layer.bounds.toAlignedRect()).intersected(key.graph);
    }
    LayerBuild& build = *m_layerBuild;
    QElapsedTimer elapsed;
    elapsed.start();
    QPainter painter(&build.layer.image);
    painter.setClipRect(key.graph);
    while (build.next < build.jobs.size()) {
        if (timeMs > 0 && elapsed.elapsed() >= timeMs)
            return false;
        build.jobs[build.next++](painter);
    }
    painter.end();
    m_curveLayer = std::move(build.layer);
    m_layerBuild.reset();
    return true;
}

void PlotCanvas::continueCurveLayer()
{
    // The next paint asks again if anything changed since.
    if (!m_wantedLayer || !m_heavyCurves || !isVisible() || m_wantedLayer->revision != m_curveRevision
        || !(m_wantedLayer->view == m_view)) {
        m_layerBuild.reset();
        return;
    }
    // While the view moves, each step would start over.
    const qint64 rest = m_viewMoved.isValid() ? viewSettleMs - m_viewMoved.elapsed() : 0;
    if (rest > 0) {
        m_layerTimer.start(int(rest));
        return;
    }
    if (buildCurveLayer(*m_wantedLayer, layerSliceMs))
        update();
    else if (m_layerBuild)
        m_layerTimer.start(0);
}

void PlotCanvas::paintCurveLayer(QPainter& painter, const QRectF& graph)
{
    const LayerKey key = layerKey(graph, painter.device()->devicePixelRatioF());
    if (!m_curveLayer || !(m_curveLayer->key == key)) {
        m_wantedLayer = key;
        if (paintLayerPreview(painter, key)) {
            if (!m_layerTimer.isActive())
                m_layerTimer.start(0);
            return;
        }
        if (!buildCurveLayer(key, 0)) {
            for (const CurveJob& job : curveJobs(graph, graph, painter.deviceTransform(), key.devicePixelRatio))
                job(painter);
            return;
        }
    }
    m_layerTimer.stop();
    painter.setClipRect(m_curveLayer->bounds, Qt::IntersectClip);
    painter.drawImage(0, 0, m_curveLayer->image);
}

bool PlotCanvas::paintLayerPreview(QPainter& painter, const LayerKey& key) const
{
    if (!m_curveLayer || m_curveLayer->key.scales != key.scales
        || m_curveLayer->key.devicePixelRatio != key.devicePixelRatio) {
        return false;
    }
    const LayerKey& from = m_curveLayer->key;
    // Where the view of the layer lies now.
    const PlotTransform transform{key.view, key.graph};
    const QRectF target = QRectF(QPointF(transform.x(from.view.xMin), transform.y(from.view.yMax)),
                                 QPointF(transform.x(from.view.xMax), transform.y(from.view.yMin)));
    const double xZoom = target.width() / from.graph.width();
    const double yZoom = target.height() / from.graph.height();
    // Enlarged further, the pixels show, and where too little of the graph
    // was painted before, the rest takes as long as all of it.
    const QRectF covered = target.intersected(key.graph);
    if (!(qMax(xZoom, yZoom) <= maxPreviewZoom && qMin(xZoom, yZoom) >= 1 / maxPreviewZoom)
        || covered.width() * covered.height() < minPreviewShare * key.graph.width() * key.graph.height()) {
        return false;
    }
    const QRectF& bounds = m_curveLayer->bounds;
    if (!bounds.isEmpty()) {
        const QRectF place(target.left() + (bounds.left() - from.graph.left()) * xZoom,
                           target.top() + (bounds.top() - from.graph.top()) * yZoom,
                           bounds.width() * xZoom, bounds.height() * yZoom);
        const QRectF source(bounds.topLeft() * from.devicePixelRatio, bounds.size() * from.devicePixelRatio);
        const double pixels = source.width() * source.height();
        painter.setRenderHint(QPainter::SmoothPixmapTransform, pixels <= maxSmoothPixels);
        painter.drawImage(place, m_curveLayer->image, source);
    }
    // The parts of the graph that the layer does not reach.
    const QRectF& graph = key.graph;
    for (const QRectF& part : {QRectF(graph.topLeft(), QPointF(covered.left(), graph.bottom())),
                               QRectF(QPointF(covered.right(), graph.top()), graph.bottomRight()),
                               QRectF(QPointF(covered.left(), graph.top()), covered.topRight()),
                               QRectF(covered.bottomLeft(), QPointF(covered.right(), graph.bottom()))}) {
        if (part.width() < 1 || part.height() < 1)
            continue;
        painter.save();
        painter.setClipRect(part, Qt::IntersectClip);
        for (const CurveJob& job : curveJobs(graph, part, painter.deviceTransform(), key.devicePixelRatio))
            job(painter);
        painter.restore();
    }
    return true;
}

void PlotCanvas::setGrid(Settings::PlotsGrid grid)
{
    m_grid = grid;
    updatePlot();
}

void PlotCanvas::setPolarGridSettings(const PlotPolarGridSettings& settings)
{
    if (m_polarGridSettings == settings)
        return;
    m_polarGridSettings = settings;
    updatePlot();
}

void PlotCanvas::setAngleUnit(char angleUnit)
{
    if (m_angleUnit == angleUnit)
        return;
    m_angleUnit = angleUnit;
    updatePlot();
}

const PlotCanvas::PolarGridLayout& PlotCanvas::polarGridLayout(const QRectF& graph, double devicePixelRatio,
                                                               const QList<QRectF>& occupied)
{
    // Colors are no part of it, since they only matter while drawing.
    const char radix = Settings::instance()->radixCharacter();
    if (m_polarGridLayout && m_polarGridLayout->view == m_view && m_polarGridLayout->graph == graph
        && m_polarGridLayout->devicePixelRatio == devicePixelRatio
        && m_polarGridLayout->settings == m_polarGridSettings && m_polarGridLayout->angleUnit == m_angleUnit
        && m_polarGridLayout->radix == radix && m_polarGridLayout->font == font()
        && m_polarGridLayout->occupied == occupied) {
        return *m_polarGridLayout;
    }
    auto layout = std::make_unique<PolarGridLayout>(PolarGridLayout{
        m_view, graph, devicePixelRatio, m_polarGridSettings, m_angleUnit, radix, font(), occupied, {}, {}, {}, {}});
    const PlotPolarGrid grid(m_polarGridSettings, m_view, graph, devicePixelRatio);
    if (m_polarGridSettings.rays) {
        // The axes through zero show in their own color instead.
        const bool xAxis = m_view.yMin < 0 && m_view.yMax > 0;
        const bool yAxis = m_view.xMin < 0 && m_view.xMax > 0;
        for (const PlotPolarGrid::Ray& ray : grid.rays()) {
            if (ray.horizontal() || ray.vertical()) {
                if (!(ray.horizontal() ? xAxis : yAxis))
                    layout->straightLines.append(ray.line);
                continue;
            }
            const double length = ray.line.length();
            const auto part = [&](QList<QLineF>& lines, double from, double to) {
                from = qMax(0.0, from);
                to = qMin(length, to);
                if (from < to)
                    lines.append(QLineF(ray.line.pointAt(from / length), ray.line.pointAt(to / length)));
            };
            const double step = (ray.fadeEnd - ray.fadeStart) / polarFadeSteps;
            for (int k = 0; k < polarFadeSteps && step > 0; ++k)
                part(layout->fadingLines[k], ray.fadeStart + k * step, ray.fadeStart + (k + 1) * step);
            part(layout->lines, ray.fadeEnd, length);
        }
    }
    if (m_polarGridSettings.circles) {
        // Each line on its own. With more than one device pixel per pixel,
        // Qt takes many times longer to stroke them as one path.
        for (const PlotPolarGrid::Circle& circle : grid.circles()) {
            for (const QPolygonF& arc : circle.arcs) {
                for (qsizetype k = 1; k < arc.size(); ++k)
                    layout->lines.append(QLineF(arc.at(k - 1), arc.at(k)));
            }
        }
    }
    layout->labels = PlotPolarLabels::place(grid, m_polarGridSettings, m_angleUnit, font(), this, occupied);
    m_polarGridLayout = std::move(layout);
    return *m_polarGridLayout;
}

void PlotCanvas::drawPolarGridLines(QPainter& painter, const QRectF& graph, const PolarGridLayout& layout) const
{
    painter.save();
    painter.setClipRect(graph);
    const QColor base = palette().color(QPalette::Base);
    const bool dark = themePolarityForBackground(base) == ThemePolarity::Dark;
    // Opaque, so that lines get no darker where they cross.
    const QColor color = blendForContrast(base, palette().color(QPalette::Text),
                                          dark ? polarLineContrastInDark : polarLineContrast);
    painter.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < polarFadeSteps; ++k) {
        if (layout.fadingLines[k].isEmpty())
            continue;
        PlotPolarGrid::Ray ray;
        ray.fadeEnd = polarFadeSteps;
        painter.setPen(blended(base, color, ray.strengthAt(k + 0.5)));
        painter.drawLines(layout.fadingLines[k]);
    }
    painter.setPen(color);
    painter.drawLines(layout.lines);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.drawLines(layout.straightLines);
    painter.restore();
}

void PlotCanvas::drawPolarGridLabels(QPainter& painter, const PolarGridLayout& layout) const
{
    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    const QColor color = blended(base, text, polarLabelOpacity);
    painter.setPen(colorContrast(base, color) >= polarLabelContrast ? color : text);
    for (const PlotPolarLabels::Label& label : layout.labels) {
        if (label.scripted)
            ScriptedText::drawAt(&painter, label.origin, label.text, font());
        else
            painter.drawText(label.origin, label.text);
    }
}

void PlotCanvas::setToolbarRect(const QRect& rect)
{
    if (m_toolbarRect == rect)
        return;
    m_toolbarRect = rect;
    updatePlot();
}

void PlotCanvas::updatePlot()
{
    m_traceBackground = {};
    update();
}

void PlotCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const double dpr = std::abs(painter.deviceTransform().m11());
    // A picture of the widget always has all detail. Only the screen can
    // wait for it.
    const QPaintEngine* engine = painter.paintEngine();
    const bool onScreen = engine && backingStore() && engine->paintDevice() == backingStore()->paintDevice();
    // Limit the backing store to 64 MiB, and paint pans directly since every
    // step changes the viewport and would immediately invalidate the image.
    if ((m_tracing || m_intersectionsEnabled) && !m_dragging && !(onScreen && m_heavyCurves) && dpr > 0 && width() * double(height()) * dpr * dpr <= 16 * 1024 * 1024) {
        const QSize pixels = size() * dpr;
        if (m_traceBackground.size() != pixels || m_traceBackground.devicePixelRatio() != dpr) {
            m_traceBackground = QPixmap(pixels);
            m_traceBackground.setDevicePixelRatio(dpr);
            QPainter background(&m_traceBackground);
            paintPlot(background, false);
        }
        painter.drawPixmap(0, 0, m_traceBackground);
    } else {
        paintPlot(painter, onScreen);
    }
    if (m_tracePoint && !inspectedIntersection())
        paintTrace(painter, graphRect());
    if (m_intersectionsEnabled)
        paintIntersections(painter, graphRect());
    if (hasFocus() && m_keyboardFocus) {
        painter.setPen(palette().color(QPalette::Highlight));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

void PlotCanvas::paintPlot(QPainter& painter, bool onScreen)
{
    painter.fillRect(rect(), palette().base());
    const QFontMetrics metrics = fontMetrics();
    const QList<PlotTick> yTicks = verticalTicks(m_view, m_scales.y, height(), metrics);
    const QRectF graph = m_equalGraph ? *m_equalGraph
        : graphRectFor(rect(), yTicks, m_scales.y, axisMultiplier(m_scales.y, m_view.yMin, m_view.yMax),
                       withinDecade(m_scales.x, m_view.xMin, m_view.xMax), metrics, font());
    if (graph.isEmpty())
        return;
    const PlotTransform transform{m_view, graph};
    const auto xPixel = [&](double x) { return transform.x(x); };
    const auto yPixel = [&](double y) { return transform.y(y); };
    const QColor text = palette().color(QPalette::Text);
    QColor grid = text;
    grid.setAlpha(gridOpacity);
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
    const QList<AxisLabel> tickLabels = axisLabels(graph, xTicks, yTicks, metrics);
    const PolarGridLayout* polarGrid = nullptr;
    if (m_grid == Settings::PlotsGridPolar && !polarGridSuspended()) {
        QList<QRectF> occupied;
        occupied.reserve(tickLabels.size() + 1);
        for (const AxisLabel& label : tickLabels)
            occupied.append(label.rect);
        if (!m_toolbarRect.isEmpty())
            occupied.append(m_toolbarRect);
        // The painter knows its device pixels also where it draws elsewhere
        // than on the screen of this widget.
        polarGrid = &polarGridLayout(graph, std::abs(painter.deviceTransform().m11()), occupied);
        drawPolarGridLines(painter, graph, *polarGrid);
    } else {
        m_polarGridLayout.reset();
    }
    painter.setPen(text);
    for (const AxisLabel& label : tickLabels) {
        if (label.scripted)
            ScriptedText::drawAt(&painter, label.origin, label.text, font());
        else
            painter.drawText(label.origin, label.text);
    }
    // Behind the curves.
    if (polarGrid)
        drawPolarGridLabels(painter, *polarGrid);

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
    if (onScreen && m_heavyCurves) {
        paintCurveLayer(painter, graph);
    } else {
        for (const CurveJob& job : curveJobs(graph, graph, painter.deviceTransform(), painter.device()->devicePixelRatioF()))
            job(painter);
    }
    painter.restore();
}

std::vector<PlotCanvas::CurveJob> PlotCanvas::curveJobs(const QRectF& graph, const QRectF& part,
                                                        const QTransform& device, double devicePixelRatio,
                                                        QRectF* bounds) const
{
    std::vector<CurveJob> jobs;
    const auto paintsOn = [bounds](const QRectF& rect) {
        if (bounds)
            *bounds |= rect;
    };
    const PlotTransform transform{m_view, graph};
    const QColor background = palette().color(QPalette::Base);
    // Points this close to a straight line, in device pixels, do not change
    // the stroke on screen, but each one adds a join to stroke.
    const double tolerance = 0.05 / devicePixelRatio;
    const auto fillPath = [&](const QPainterPath& path, const QColor& color) {
        if (path.isEmpty())
            return;
        paintsOn(path.controlPointRect().adjusted(-1, -1, 1, 1));
        std::vector<PlotStrips::Strip> strips = PlotStrips::split(path, device, part.adjusted(-1, -1, 1, 1));
        const bool whole = strips.size() == 1;
        for (PlotStrips::Strip& strip : strips) {
            jobs.push_back([path = std::move(strip.path), clip = strip.clip, color, whole](QPainter& painter) {
                // Fill using pixel coverage, including where the path covers
                // only part of a pixel.
                painter.setRenderHint(QPainter::Antialiasing);
                if (whole) {
                    painter.fillPath(path, color);
                    return;
                }
                painter.save();
                painter.setClipRect(clip, Qt::IntersectClip);
                painter.fillPath(path, color);
                painter.restore();
            });
        }
    };
    const auto fillAreas = [&](const Curve& curve) {
        if ((curve.areas.isEmpty() && curve.polygons.isEmpty()) || curve.fillOpacity <= 0)
            return;
        // One path, so that neighboring parts leave no seams.
        const QRectF area = part.adjusted(-1, -1, 1, 1);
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
        fillPath(path, fill);
    };
    const auto drawLines = [&](const QVector<QPointF>& samples, bool contour, bool dashed, QPen pen,
                               QPainterPath& stroke, QList<QPointF>& openPoints) -> CurveGeometry {
        const double margin = pen.widthF() + 1;
        CurveGeometry geometry = contour ? contourGeometry(samples, transform, part, margin, tolerance)
                                         : curveGeometry(samples, transform, part, margin, tolerance);
        // Use Qt's narrow raster line for dense curves instead of smoothing
        // every overlapping edge.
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
        const bool combine = contour && !geometry.dense;
        QPainterPathStroker stroker(pen);
        if (combine && dashed)
            stroker.setDashPattern(Qt::SolidLine);
        // Stroke each run as a few short polylines. Stroking every segment
        // alone costs far more, while the time Qt needs to fill one stroke
        // grows quickly when a long path turns back over itself.
        constexpr qsizetype polylinePoints = 64;
        // Spread evenly, by the golden ratio, the dashes of one edge of a
        // narrow lobe fill the gaps of the next one. An edge ends where the
        // line turns back.
        constexpr double goldenRatioFraction = 0.6180339887498948482;
        const bool spreadDashes = combine && dashed && crowded(geometry, dashUnit);
        int lobeEdges = 0;
        for (const QPolygonF& run : std::as_const(geometry.runs)) {
            double length = 0;
            qsizetype count = 0;
            for (qsizetype start = 0; start + 1 < run.size(); start += count - 1) {
                count = qMin(polylinePoints, run.size() - start);
                const int lobeEdge = lobeEdges;
                for (qsizetype k = start + 1; spreadDashes && k + 1 < start + count; ++k) {
                    if (QPointF::dotProduct(run.at(k) - run.at(k - 1), run.at(k + 1) - run.at(k)) < 0) {
                        count = k - start + 1;
                        ++lobeEdges;
                    }
                }
                if (combine) {
                    QPainterPath line;
                    if (dashed) {
                        const double shift = std::fmod(lobeEdge * goldenRatioFraction, 1.0);
                        line = dashedContour(run.constData() + start, count, dashUnit, shift);
                    } else {
                        line.moveTo(run.at(start));
                        for (qsizetype k = start + 1; k < start + count; ++k)
                            line.lineTo(run.at(k));
                    }
                    stroke.addPath(stroker.createStroke(line));
                } else {
                    if (dashed) {
                        pen.setDashOffset(length / dashUnit);
                        for (qsizetype k = start + 1; k < start + count; ++k)
                            length += QLineF(run.at(k - 1), run.at(k)).length();
                    }
                    paintsOn(graph);
                    jobs.push_back([pen, line = run.mid(start, count), smooth = !geometry.dense](QPainter& painter) {
                        painter.setRenderHint(QPainter::Antialiasing, smooth);
                        painter.setPen(pen);
                        painter.drawPolyline(line);
                    });
                }
            }
        }
        if (geometry.dots.isEmpty())
            return geometry;
        if (dashed) {
            openPoints += geometry.dots;
        } else if (combine) {
            for (const QPointF& dot : std::as_const(geometry.dots))
                stroke.addEllipse(dot, pen.widthF() / 2, pen.widthF() / 2);
        } else {
            // The round cap of the pen gives each dot the width of the curve.
            paintsOn(graph);
            jobs.push_back([pen, dots = geometry.dots, smooth = !geometry.dense](QPainter& painter) {
                painter.setRenderHint(QPainter::Antialiasing, smooth);
                painter.setPen(pen);
                painter.drawPoints(dots.constData(), int(dots.size()));
            });
        }
        return geometry;
    };
    // Arrows and end markers of a parametric curve keep their size on screen
    // at every zoom.
    const auto drawArrows = [&](const CurveGeometry& geometry, const QPen& pen, bool restricted) {
        const double size = 3 * pen.widthF() + 5;
        const QVector<Arrow> arrows = arrowsAlong(geometry.runs, qMax(110.0, 12 * size), 64, restricted ? size / 2 : 0);
        if (arrows.isEmpty())
            return;
        paintsOn(graph);
        jobs.push_back([arrows, size, color = pen.color()](QPainter& painter) {
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            for (const Arrow& arrow : arrows)
                painter.drawPolygon(arrowHead(arrow, size));
            painter.setBrush(Qt::NoBrush);
        });
    };
    const auto drawEndpoints = [&](const Curve& curve, const CurveGeometry& geometry, QPen pen) {
        const double radius = qMax(3.5, 1.5 * pen.widthF() + 1.5);
        struct Marker { QPointF center; bool included; };
        QVector<Marker> markers;
        QMultiHash<QPoint, qsizetype> centers;
        const auto nearby = [&](const QPointF& point) -> qsizetype {
            const QPoint key = point.toPoint();
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    const auto [first, last] = centers.equal_range(key + QPoint(x, y));
                    for (auto item = first; item != last; ++item) {
                        if (QLineF(markers.at(*item).center, point).length() <= 0.75)
                            return *item;
                    }
                }
            }
            return -1;
        };
        const QRectF markerView = graph.adjusted(-radius, -radius, radius, radius);
        const auto append = [&](const Endpoint& endpoint) {
            const QPointF point = transform.toScreen(endpoint.point);
            if (!markerView.contains(point))
                return;
            const qsizetype index = nearby(point);
            if (index >= 0) {
                markers[index].included |= endpoint.included;
            } else {
                centers.insert(point.toPoint(), markers.size());
                markers.append({point, endpoint.included});
            }
        };
        if (curve.startPoint)
            append(*curve.startPoint);
        if (curve.endPoint)
            append(*curve.endPoint);
        for (const Endpoint& endpoint : curve.componentStarts)
            append(endpoint);
        for (const Endpoint& endpoint : curve.componentEnds)
            append(endpoint);
        if (markers.isEmpty())
            return;

        // An open end is hollow where its own run stops. A different part
        // of a trajectory can pass through that same spot.
        QPainterPath others;
        const auto openEnd = [&](const QPointF& point) -> std::optional<QPointF> {
            if (!markerView.contains(point))
                return std::nullopt;
            const qsizetype index = nearby(point);
            if (index >= 0 && !markers.at(index).included)
                return markers.at(index).center;
            return std::nullopt;
        };
        if (std::any_of(markers.cbegin(), markers.cend(), [](const Marker& marker) { return !marker.included; })) {
            for (QPolygonF run : geometry.runs) {
                if (run.size() < 2)
                    continue;
                if (const auto start = openEnd(run.first()))
                    run = withoutStretchFrom(run, *start, radius);
                if (!run.isEmpty()) {
                    if (const auto end = openEnd(run.last()))
                        run = reversed(withoutStretchFrom(reversed(run), *end, radius));
                }
                if (run.size() >= 2)
                    others.addPolygon(run);
            }
        }
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        QPen ring = pen;
        ring.setWidthF(qMax(1.0, pen.widthF() * 0.75));
        paintsOn(graph);
        jobs.push_back([markers, pen, ring, radius, others, background](QPainter& painter) {
            painter.setRenderHint(QPainter::Antialiasing);
            QPainterPath inside;
            inside.setFillRule(Qt::WindingFill);
            painter.setPen(ring);
            painter.setBrush(background);
            for (const Marker& marker : markers) {
                if (!marker.included) {
                    painter.drawEllipse(marker.center, radius, radius);
                    inside.addEllipse(marker.center, radius - ring.widthF() / 2, radius - ring.widthF() / 2);
                }
            }
            if (!others.isEmpty()) {
                painter.save();
                painter.setClipPath(inside, Qt::IntersectClip);
                painter.setPen(pen);
                painter.setBrush(Qt::NoBrush);
                painter.drawPath(others);
                painter.restore();
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(pen.color());
            for (const Marker& marker : markers) {
                if (marker.included)
                    painter.drawEllipse(marker.center, radius, radius);
            }
            painter.setBrush(Qt::NoBrush);
        });
    };
    const auto drawCurve = [&](const Curve& curve) {
        QPen pen = curvePen(curve, palette());
        if (m_curves.size() > 1 && curve.style == m_focusedStyle)
            pen.setWidthF(curve.lineWidth + 1.5);
        QPainterPath stroke;
        stroke.setFillRule(Qt::WindingFill);
        QList<QPointF> openPoints;
        CurveGeometry geometry;
        if (!curve.samples.isEmpty())
            geometry = drawLines(curve.samples, curve.contour, false, pen, stroke, openPoints);
        if (!curve.dashedSamples.isEmpty())
            drawLines(curve.dashedSamples, true, true, pen, stroke, openPoints);
        // Paint overlapping contours once, including overlap between solid
        // and dashed strokes of the same expression.
        // Isolated solutions need enough coverage to stay visible on an axis.
        const double pointRadius = qMax(2.5, pen.widthF());
        for (const QPointF& point : curve.isolatedPoints) {
            const QPointF pixel = transform.toScreen(point);
            if (part.adjusted(-pointRadius, -pointRadius, pointRadius, pointRadius).contains(pixel))
                stroke.addEllipse(pixel, pointRadius, pointRadius);
        }
        fillPath(stroke, pen.color());
        // Arrows mean little on a curve so dense that it fills the graph.
        if (curve.directionArrows && !geometry.dense)
            drawArrows(geometry, pen, curve.restricted);
        drawEndpoints(curve, geometry, pen);
        if (!openPoints.isEmpty()) {
            // Open circles mark points left out of a region.
            QPen ring = pen;
            ring.setWidthF(qMax(1.0, pen.widthF() * 0.75));
            const double radius = qMax(2.5, pen.widthF() * 1.5);
            for (const QPointF& dot : std::as_const(openPoints)) {
                const double reach = radius + ring.widthF();
                paintsOn(QRectF(dot.x() - reach, dot.y() - reach, 2 * reach, 2 * reach));
            }
            jobs.push_back([ring, radius, background, openPoints](QPainter& painter) {
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(ring);
                painter.setBrush(background);
                for (const QPointF& dot : openPoints)
                    painter.drawEllipse(dot, radius, radius);
                painter.setBrush(Qt::NoBrush);
            });
        }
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
    return jobs;
}

QList<PlotCanvas::AxisLabel> PlotCanvas::axisLabels() const
{
    const QFontMetrics metrics = fontMetrics();
    const QList<PlotTick> yTicks = verticalTicks(m_view, m_scales.y, height(), metrics);
    const QRectF graph = graphRect();
    if (graph.isEmpty())
        return {};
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
    if (graph.isEmpty())
        return;
    PlotRange next = view;
    PlotAxis::pan(PlotAxis::limits(m_scales.x), next.xMin, next.xMax, -view.width() * (offset.x() / graph.width()));
    PlotAxis::pan(PlotAxis::limits(m_scales.y), next.yMin, next.yMax, view.height() * (offset.y() / graph.height()));
    if (next == m_view)
        return;
    if (equalAxesActive()) {
        applyEqualView(m_scales, next, [&](const QRectF& room) {
            return PlotAxis::Viewport{next, PlotAxis::graphForEqualSpans(next, room)};
        });
    } else {
        applyView(m_scales, next);
    }
}

void PlotCanvas::zoom(double factor, Qt::KeyboardModifiers modifiers,
                      std::optional<QPointF> anchor)
{
    // Keeps the value under the anchor point at the same place on screen.
    // Without an anchor, the middle of the view stays in place. Each axis
    // zooms in its transformed coordinates, so a logarithmic axis changes
    // how many decades it shows.
    const QRectF graph = graphRect();
    if (graph.isEmpty())
        return;
    if (equalAxesActive()) {
        if (!(modifiers & (Qt::ShiftModifier | Qt::AltModifier)))
            zoomEqual(factor, anchor, graph);
        return;
    }
    const QPointF fraction = fractionsAt(graph, anchor);
    PlotRange view = m_view;
    if (!(modifiers & Qt::ShiftModifier))
        PlotAxis::zoom(PlotAxis::limits(m_scales.y), view.yMin, view.yMax, fraction.y(), factor);
    if (!(modifiers & Qt::AltModifier)) {
        const auto& limits = PlotAxis::limits(m_scales.x);
        const bool changed = PlotAxis::zoom(limits, view.xMin, view.xMax, fraction.x(), factor);
        if (anchor && changed) {
            // The Y labels can change the graph width, so place X with the new graph.
            const QRectF next = naturalGraphRect(m_scales, view);
            if (!next.isEmpty()) {
                const double shift = view.width() * (fraction.x() - fractionsAt(next, anchor).x());
                PlotAxis::pan(limits, view.xMin, view.xMax, shift);
            }
        }
    }
    if (factor < 1 && view == m_view) {
        showPlotToolTip(tr("The axes have reached the plotting precision limit."),
                        mapToGlobal(anchor.value_or(graph.center()).toPoint()), 2500);
    } else {
        navigateTo(view);
    }
}

void PlotCanvas::zoomEqual(double factor, std::optional<QPointF> anchor, const QRectF& graph)
{
    const auto& limits = PlotAxis::limits(m_scales.x);
    const bool zoomingIn = factor < 1;
    factor = PlotAxis::equalZoomFactor(limits, m_view, factor);
    const QPointF fraction = fractionsAt(graph, anchor);
    PlotRange zoomed = m_view;
    PlotAxis::zoom(limits, zoomed.xMin, zoomed.xMax, fraction.x(), factor);
    PlotAxis::zoom(limits, zoomed.yMin, zoomed.yMax, fraction.y(), factor);
    if (zoomed == m_view) {
        if (zoomingIn) {
            showPlotToolTip(tr("The axes have reached the plotting precision limit."),
                            mapToGlobal(anchor.value_or(graph.center()).toPoint()), 2500);
        }
        return;
    }
    applyEqualView(m_scales, zoomed, [&](const QRectF& room) {
        const QRectF nextGraph = PlotAxis::graphForEqualSpans(zoomed, room);
        if (!anchor || nextGraph.isEmpty())
            return PlotAxis::Viewport{zoomed, nextGraph};
        // Keep the original value under the pointer even if the labels
        // moved the graph. The coordinate limits still apply.
        const QPointF nextFraction = fractionsAt(nextGraph, anchor);
        PlotRange view = zoomed;
        PlotAxis::pan(limits, view.xMin, view.xMax, view.width() * (fraction.x() - nextFraction.x()));
        PlotAxis::pan(limits, view.yMin, view.yMax, view.height() * (fraction.y() - nextFraction.y()));
        return PlotAxis::Viewport{view, PlotAxis::graphForEqualSpans(view, room)};
    });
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
    m_tracePressed = m_tracing || m_intersectionsEnabled;
    m_dragging = !m_tracePressed;
    if (m_dragging)
        setCursor(Qt::ClosedHandCursor);
}

void PlotCanvas::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF offset = event->position() - m_dragOrigin;
    if (m_tracePressed && offset.manhattanLength() >= QApplication::startDragDistance()) {
        m_tracePressed = false;
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
    }
    if (m_dragging)
        pan(m_dragView, offset);
    else if (event->buttons() == Qt::NoButton) {
        if (m_intersectionsEnabled && inspectIntersection(event->position(), false))
            return;
        if (!m_tracing)
            return;
        const auto marker = m_traceCandidate ? std::nullopt : traceMarker();
        if (!marker || !traceReadoutRect(*marker).contains(event->position()))
            emit traceMoved(event->position());
    }
}

void PlotCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_tracePressed) {
        m_tracePressed = false;
        const QPointF offset = event->position() - m_dragOrigin;
        if (offset.manhattanLength() >= QApplication::startDragDistance())
            pan(m_dragView, offset);
        else if (graphRect().contains(event->position())) {
            if ((!m_intersectionsEnabled || !inspectIntersection(event->position(), true)) && m_tracing)
                emit traceClicked(event->position());
        }
    }
    if (m_dragging) {
        m_dragging = false;
        setCursor(m_tracing ? Qt::CrossCursor : Qt::OpenHandCursor);
    }
}

void PlotCanvas::keyPressEvent(QKeyEvent* event)
{
    if (m_intersectionsEnabled && inspectionKey(event))
        return;
    if (m_tracing && event->key() == Qt::Key_Escape) {
        emit traceExited();
        return;
    }
    if (m_traceSelected && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) {
        const int distance = event->modifiers().testFlag(Qt::ShiftModifier) ? 25 : 5;
        emit traceStep(event->key() == Qt::Key_Left ? -distance : distance);
        return;
    }
    if ((m_traceSelected || inspectedIntersection()) && (event->key() == Qt::Key_Menu
                           || (event->key() == Qt::Key_F10 && event->modifiers() == Qt::ShiftModifier))) {
        QContextMenuEvent context(QContextMenuEvent::Keyboard, {}, {});
        contextMenuEvent(&context);
        if (context.isAccepted())
            return;
    }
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
