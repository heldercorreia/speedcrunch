// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotpolarlabels.h"

#include "core/anglemode.h"
#include "core/mathdsl.h"
#include "core/settings.h"
#include "core/unicodechars.h"
#include "gui/plotparametric.h"
#include "gui/plotticks.h"
#include "gui/plottransform.h"

#include <QLocale>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace {

using PlotPolarLabels::Label;

// Between a label and the edge of the graph, between two labels, and between
// a label and its ray.
constexpr double edgePx = 4;
constexpr double gapPx = 5;
constexpr double rayPx = 4;
// A shorter part of a ray gets no label.
constexpr double shortestRayPx = 30;
// Up to this many angles can leave out single labels. More keep to regular
// ones.
constexpr int fewAngles = 12;
// Parts of π and of a turn with larger denominators are decimals. Among
// decimals, where the steps are that small, only simple fractions stay.
constexpr qint64 largestPiDenominator = 180;
constexpr qint64 largestTurnDenominator = 360;
constexpr qint64 simpleDenominator = 12;

// A number with at least this many decimals where the steps need them, and
// more where small steps do.
QString decimalAngle(double value, double step, int decimals)
{
    if (value == 0)
        return QStringLiteral("0");
    if (!(step >= 1e-6))
        return PlotTicks::valueLabel(value, step);
    const int magnitude = qMax(0, int(std::floor(std::log10(qAbs(value)))));
    const int needed = 1 - int(std::floor(std::log10(step)));
    return PlotTicks::decimalLabel(value, qMin(qMax(decimals, needed), std::numeric_limits<double>::digits10 - magnitude));
}

// A fraction in lowest terms, such as 2/3 or 5, or with π as 2π/3 or 5π.
QString fractionText(qint64 numerator, qint64 denominator, const QString& factor = {})
{
    if (numerator == 0)
        return QStringLiteral("0");
    QString text = factor.isEmpty() || numerator != 1 ? QString::number(numerator) : QString();
    text += factor;
    if (denominator != 1)
        text += MathDsl::DivOp + QString::number(denominator);
    return text;
}

// The exact angle as a fraction of a number of units in a full turn.
std::pair<qint64, qint64> inUnits(const PlotTurn& angle, qint64 turn)
{
    const qint64 divisor = std::gcd(turn, angle.denominator);
    const qint64 numerator = angle.numerator * (turn / divisor);
    const qint64 denominator = angle.denominator / divisor;
    const qint64 common = qMax<qint64>(1, std::gcd(numerator, denominator));
    return {numerator / common, denominator / common};
}

// Whether an angle is a readable fraction of a number of units in a full
// turn, at a multiple of a step.
bool readsAsFraction(const PlotTurn& angle, const PlotTurn& step, qint64 turn, qint64 largestDenominator)
{
    if (!angle.exact())
        return false;
    const bool fractions = step.exact() && inUnits(step, turn).second <= largestDenominator;
    return inUnits(angle, turn).second <= (fractions ? largestDenominator : simpleDenominator);
}

// Whether a fraction in lowest terms has a decimal form with few digits.
bool terminates(qint64 denominator)
{
    constexpr qint64 power = 1'000'000'000'000;
    return denominator <= power && power % denominator == 0;
}

class Placer {
public:
    Placer(const PlotPolarGrid& grid, char angleUnit, const QFontMetricsF& metrics, QList<QRectF> occupied)
        : m_grid(grid)
        , m_angleUnit(angleUnit)
        , m_metrics(metrics)
        , m_area(grid.graph().adjusted(edgePx, edgePx, -edgePx, -edgePx))
        , m_origin(grid.pixelAt(0, 1, 0))
        , m_occupied(std::move(occupied))
    { }

    QList<Label> angular()
    {
        struct RayLabel {
            const PlotPolarGrid::Ray* ray;
            QString text;
            int importance;
        };
        QList<RayLabel> rays;
        for (const PlotPolarGrid::Ray& ray : m_grid.rays()) {
            if (ray.line.length() >= shortestRayPx) {
                rays.append({&ray, PlotPolarLabels::angleLabel(ray.angle, m_grid.angularStep(), m_angleUnit),
                             importance(ray.angle)});
            }
        }
        // Where labels collide, quarter turns stay before other angles.
        std::stable_sort(rays.begin(), rays.end(),
                         [](const RayLabel& a, const RayLabel& b) { return a.importance < b.importance; });

        QList<Label> labels;
        for (const qint64 stride : angularStrides()) {
            labels.clear();
            QList<QRectF> taken = m_occupied;
            int wanted = 0;
            int unclear = 0;
            for (const RayLabel& entry : std::as_const(rays)) {
                if (entry.ray->index % stride != 0)
                    continue;
                ++wanted;
                // Another ray across a label makes it unclear which one it
                // belongs to. With a label at every few rays, the label is
                // next to its own.
                bool crossed = false;
                if (const auto rect = besideRay(*entry.ray, sizeOf(entry.text), taken, stride == 1, crossed))
                    append(labels, taken, true, entry.text, *rect);
                else
                    unclear += crossed;
            }
            const bool fewUnclear = 4 * unclear <= wanted;
            if (labels.size() + (fewUnclear ? unclear : 0) == wanted || wanted <= fewAngles)
                break;
        }
        for (const Label& label : std::as_const(labels))
            m_occupied.append(label.rect);
        return labels;
    }

    QList<Label> radial()
    {
        QList<Label> labels;
        const QList<std::pair<double, double>> directions = radialDirections();
        for (const double stride : {1., 2., 5., 10., 20., 50., 100., 200., 500.}) {
            bool crowded = false;
            QList<Label> found = distances(directions, stride, crowded);
            // A few labels that skip some circles say more than one or two.
            if (stride > 1 && found.size() < 3)
                break;
            labels = std::move(found);
            if (!crowded)
                break;
        }
        return labels;
    }

private:
    // 0 for quarter turns, 1 for other multiples of a twelfth of a turn, and
    // 2 for other angles.
    static int importance(const PlotTurn& angle)
    {
        if (!angle.exact())
            return angle.value == 0 ? 0 : 2;
        return 4 * angle.numerator % angle.denominator == 0 ? 0 : 12 * angle.numerator % angle.denominator == 0 ? 1 : 2;
    }

    // Which rays get labels, from all of them to few. Where every quarter
    // turn has a ray, all of these have one at each of them too.
    QList<qint64> angularStrides() const
    {
        const PlotTurn& step = m_grid.angularStep();
        const bool quarters = step.exact() && step.denominator % (4 * step.numerator) == 0;
        const qint64 perQuarter = quarters ? step.denominator / (4 * step.numerator) : 0;
        QList<qint64> strides;
        for (qint64 stride = 1; stride <= PlotPolarGrid::maxRays; ++stride) {
            if (quarters ? perQuarter % stride == 0 : stride <= 6 || stride % 6 == 0)
                strides.append(stride);
        }
        return strides;
    }

    // Where the distances go, the best direction first, so that they line up:
    // the positive X axis where it crosses a good part of the circles in
    // view, or else another axis that does, or the direction that crosses
    // most of them. The others can label the circles left over.
    QList<std::pair<double, double>> radialDirections() const
    {
        QList<std::pair<double, double>> directions{{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        directions += m_grid.viewDirections();
        const auto crossedBy = [this](const std::pair<double, double>& direction) {
            return int(std::count_if(m_grid.circles().cbegin(), m_grid.circles().cend(),
                                     [&](const PlotPolarGrid::Circle& circle) {
                return m_grid.graph().contains(m_grid.pixelAt(circle.radius, direction.first, direction.second));
            }));
        };
        QList<int> crossed;
        for (const auto& direction : std::as_const(directions))
            crossed.append(crossedBy(direction));
        const qsizetype total = m_grid.circles().size();
        if (3 * crossed.first() >= total)
            return directions;
        qsizetype best = 1;
        while (best < 4 && 2 * crossed.at(best) < total)
            ++best;
        if (best == 4) {
            best = std::max_element(crossed.cbegin(), crossed.cend()) - crossed.cbegin();
            // Midway between two rays, the labels are clear of both.
            const auto between = betweenRays(directions.at(best));
            if (4 * crossedBy(between) >= 3 * crossed.at(best))
                directions[best] = between;
        }
        directions.move(best, 0);
        return directions;
    }

    std::pair<double, double> betweenRays(const std::pair<double, double>& direction) const
    {
        const PlotTurn& step = m_grid.angularStep();
        const double turns = std::atan2(direction.second, direction.first) / (2 * std::acos(-1.0));
        const double middle = std::floor((turns < 0 ? turns + 1 : turns) / step.value) + 0.5;
        return step.value > 0 ? PlotTurn::approximate(middle * step.value).cosSin() : direction;
    }

    QSizeF sizeOf(const QString& text) const
    {
        return {m_metrics.horizontalAdvance(text), m_metrics.ascent() + m_metrics.descent()};
    }

    // Whether the X or the Y axis would run through a label.
    bool crossesAxis(const QRectF& rect) const
    {
        return (rect.left() < m_origin.x() && rect.right() > m_origin.x())
            || (rect.top() < m_origin.y() && rect.bottom() > m_origin.y());
    }

    static bool collides(const QRectF& rect, const QList<QRectF>& taken)
    {
        const QRectF room = rect.adjusted(-gapPx, -gapPx, gapPx, gapPx);
        return std::any_of(taken.cbegin(), taken.cend(), [&](const QRectF& other) { return room.intersects(other); });
    }

    void append(QList<Label>& labels, QList<QRectF>& taken, bool angular, const QString& text, const QRectF& rect) const
    {
        labels.append({angular, text, QPointF(rect.left(), rect.top() + m_metrics.ascent()), rect});
        taken.append(rect);
    }

    // As far out along the ray as the graph has room for the label, on the
    // side where angles grow, or on the other one.
    std::optional<QRectF> besideRay(const PlotPolarGrid::Ray& ray, const QSizeF& size, const QList<QRectF>& taken,
                                    bool clearOfRays, bool& crossed) const
    {
        const QRectF centers = m_area.adjusted(size.width() / 2, size.height() / 2, -size.width() / 2,
                                               -size.height() / 2);
        if (centers.width() < 0 || centers.height() < 0)
            return std::nullopt;
        const QPointF along = (ray.line.p2() - ray.line.p1()) / ray.line.length();
        const QPointF side(along.y(), -along.x());
        const double distance = qAbs(side.x()) * size.width() / 2 + qAbs(side.y()) * size.height() / 2 + rayPx;
        for (const double sign : {1, -1}) {
            QPointF from = ray.line.p1() + side * (sign * distance);
            QPointF to = ray.line.p2() + side * (sign * distance);
            if (!clipPlotLine(from, to, centers))
                continue;
            QRectF rect(QPointF(), size);
            rect.moveCenter(to);
            if (crossesAxis(rect) || collides(rect, taken))
                continue;
            if (clearOfRays && crossesOtherRay(rect, ray.index)) {
                crossed = true;
                continue;
            }
            return rect;
        }
        return std::nullopt;
    }

    bool crossesOtherRay(const QRectF& rect, qint64 index) const
    {
        const QList<PlotPolarGrid::Ray>& rays = m_grid.rays();
        return std::any_of(rays.cbegin(), rays.cend(), [&](const PlotPolarGrid::Ray& ray) {
            QPointF from = ray.line.p1();
            QPointF to = ray.line.p2();
            return ray.index != index && clipPlotLine(from, to, rect);
        });
    }

    QList<Label> distances(const QList<std::pair<double, double>>& directions, double stride, bool& crowded) const
    {
        QList<Label> labels;
        QList<QRectF> taken;
        QSet<QString> texts;
        for (const PlotPolarGrid::Circle& circle : m_grid.circles()) {
            if (std::fmod(circle.index, stride) != 0)
                continue;
            const QString text = PlotTicks::valueLabel(circle.radius, m_grid.radialStep());
            if (texts.contains(text))
                continue;
            const QSizeF size = sizeOf(text);
            for (const auto& [cosine, sine] : directions) {
                const QPointF point = m_grid.pixelAt(circle.radius, cosine, sine);
                if (!m_grid.graph().contains(point))
                    continue;
                std::optional<QRectF> rect;
                bool blocked = false;
                // Below and to the right of a point on an axis. Elsewhere,
                // in the corners that the circle does not run through.
                struct Corner {
                    bool right;
                    bool below;
                };
                const std::array<Corner, 4> corners = cosine * sine == 0
                    ? std::array<Corner, 4>{{{true, true}, {false, true}, {true, false}, {false, false}}}
                    : cosine * sine > 0
                    ? std::array<Corner, 4>{{{true, false}, {false, true}, {true, true}, {false, false}}}
                    : std::array<Corner, 4>{{{true, true}, {false, false}, {true, false}, {false, true}}};
                for (const Corner& corner : corners) {
                    const bool usual = corner.right == corners.front().right && corner.below == corners.front().below;
                    const QRectF candidate(QPointF(point.x() + (corner.right ? rayPx : -rayPx - size.width()),
                                                   point.y() + (corner.below ? rayPx : -rayPx - size.height())), size);
                    if (!m_area.contains(candidate) || crossesAxis(candidate) || collides(candidate, m_occupied))
                        continue;
                    if (collides(candidate, taken)) {
                        // Elsewhere, it would not line up with the others.
                        blocked = usual;
                        if (blocked)
                            break;
                        continue;
                    }
                    rect = candidate;
                    break;
                }
                if (blocked) {
                    crowded = true;
                    break;
                }
                if (rect) {
                    append(labels, taken, false, text, *rect);
                    texts.insert(text);
                    break;
                }
            }
        }
        return labels;
    }

    const PlotPolarGrid& m_grid;
    const char m_angleUnit;
    const QFontMetricsF m_metrics;
    const QRectF m_area;
    const QPointF m_origin;
    QList<QRectF> m_occupied;
};

}

namespace PlotPolarLabels {

QString angleLabel(const PlotTurn& angle, const PlotTurn& step, char angleUnit)
{
    const double value = angle.inUnit(angleUnit);
    const double stepValue = step.inUnit(angleUnit);
    switch (angleUnit) {
    case AngleMode::Degree:
        return decimalAngle(value, stepValue, 2) + UnicodeChars::DegreeSign;
    case AngleMode::Gradian:
        return decimalAngle(value, stepValue, 2) + UnicodeChars::NoBreakSpace + QStringLiteral("gon");
    case AngleMode::Turn:
    case AngleMode::Revolution:
        if (readsAsFraction(angle, step, 1, largestTurnDenominator))
            return fractionText(angle.numerator, angle.denominator);
        return decimalAngle(value, stepValue, 4);
    default:
        if (readsAsFraction(angle, step, 2, largestPiDenominator)) {
            const auto [numerator, denominator] = inUnits(angle, 2);
            return fractionText(numerator, denominator, UnicodeChars::Pi);
        }
        return decimalAngle(value, stepValue, 4);
    }
}

QString distanceText(double distance)
{
    const QString text = QString::number(distance, 'g', QLocale::FloatingPointShortest);
    return Settings::instance()->radixCharacter() == ',' ? QString(text).replace(MathDsl::DotSep, MathDsl::CommaSep)
                                                         : text;
}

QString angleText(const PlotTurn& angle, char angleUnit)
{
    if (angle.exact()) {
        switch (angleUnit) {
        case AngleMode::Degree:
        case AngleMode::Gradian: {
            const auto [numerator, denominator]
                = inUnits(angle, qint64(PlotParametric::fullTurn(angleUnit).upper));
            if (denominator > 1 && terminates(denominator))
                return distanceText(double(numerator) / double(denominator));
            return fractionText(numerator, denominator);
        }
        case AngleMode::Turn:
        case AngleMode::Revolution:
            return fractionText(angle.numerator, angle.denominator);
        default: {
            const auto [numerator, denominator] = inUnits(angle, 2);
            return fractionText(numerator, denominator, UnicodeChars::Pi);
        }
        }
    }
    // Without the last digits, which the conversion can round.
    return distanceText(QString::number(angle.inUnit(angleUnit), 'g', std::numeric_limits<double>::digits10).toDouble());
}

QList<Label> place(const PlotPolarGrid& grid, const PlotPolarGridSettings& settings, char angleUnit,
                   const QFontMetricsF& metrics, QList<QRectF> occupied)
{
    Placer placer(grid, angleUnit, metrics, std::move(occupied));
    QList<Label> labels;
    if (settings.angularLabels)
        labels += placer.angular();
    if (settings.radialLabels)
        labels += placer.radial();
    return labels;
}

}
