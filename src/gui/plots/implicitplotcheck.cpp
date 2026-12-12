// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/implicitplotsampler.h"

#include <QVarLengthArray>

#include <algorithm>
#include <cmath>
#include <limits>

// Checks what a pass traced. The lines and fills of a cell come from samples
// at its corners and along its edges, so they hold only where nothing happens
// between those samples. Where F keeps changing however small the cells get,
// as toward the cut in r < abs(sin(1/θ)), the samples fall wherever they
// happen to fall, and neighboring cells with the same signs join into shapes
// that the relation does not have.
//
// The check looks at the cells of the first grid, called tiles here, with
// cells whose samples change as much from one to the next as across the
// whole cell. Some more samples in each tile, at places that no grid
// reaches, tell whether the tile holds what its cells say. One that
// contradicts them sends the check on to the four quarters of the tile, down
// to the cells that fail, and to the tiles around it, also where they look
// smooth, as they do where the grid fell in step with F. Jumps, poles and
// edges of the domain have uneven samples too, but the cells along them hold
// what their samples say, so they pass.

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
// Samples change abruptly where a second difference is more than this share
// of the range of the samples around the cell. It is zero for a plane, and as
// large as the range itself across a jump.
constexpr double unevenShare = 0.5;
// The probes of a tile or a part of it, along each axis and in all.
constexpr int probeColumns = 2;
constexpr int probeRows = 4;
constexpr int probeCount = probeColumns * probeRows;
// This many probes of them that contradict the cells show that the cells
// mean nothing there. Fewer leave it to its quarters.
constexpr int contradictions = 3;
// Closer to the traced boundary than this, in pixels, a point may lie on
// either side of it, as far as the lines on screen can tell.
constexpr double boundaryPx = 0.5;
// In cells this small all points are that close, and a detail that no line
// could show can contradict a few of them. The check then stops at parts of
// four by four cells.
constexpr double smallCellPx = ImplicitPlotSampler::fineCellPx * (1 + 1e-9);
constexpr int smallCellLevels = 2;
// Without the budget for more probes, what a tile holds stays unknown, and so
// does what the tiles up to this far around it hold.
constexpr int uncheckedRings = 4;
// A cell with this many neighbors out of eight that failed the check has no
// part of a boundary that goes on past it.
constexpr int chanceNeighbors = 5;
// Neither does a group of at most this many cells next to some that failed.
constexpr qsizetype maxIslandCells = 12;
// In larger cells, a line must have the region on one side only, this many
// pixels away.
constexpr double outlinePx = 0.75;
// Points around a single point that shows on its own, this many cells away.
constexpr int touchProbes = 6;
constexpr double touchReach = 0.75;

// Numbers from 0 to 1 that look random, but depend only on the part checked,
// so that the same view keeps the same result.
double probeHash(qint64 i, qint64 j, int level, int probe)
{
    quint64 x = quint64(i) * 0x9e3779b97f4a7c15ULL ^ quint64(j) * 0xc2b2ae3d27d4eb4fULL
        ^ quint64(64 * level + probe + 1) * 0x165667b19e3779f9ULL;
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return double(x >> 11) * 0x1.0p-53;
}

}

bool ImplicitPlotSampler::uneven(const Cell& cell) const
{
    const qint64 i = cell.i;
    const qint64 j = cell.j;
    const Point corners[4] = {at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)};
    // The samples next to the cell along both rows, then along both columns.
    const Point outer[8] = {at(i - 1, j), at(i + 2, j), at(i - 1, j + 1), at(i + 2, j + 1),
                            at(i, j - 1), at(i, j + 2), at(i + 1, j - 1), at(i + 1, j + 2)};
    // The ends of those rows and columns among the corners.
    constexpr int ends[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};
    const auto unevenValues = [&](auto&& valueAt) {
        double low = std::numeric_limits<double>::infinity();
        double high = -low;
        double corner[4];
        for (int k = 0; k < 4; ++k) {
            corner[k] = valueAt(corners[k]);
            if (!std::isfinite(corner[k]))
                return true;
            low = qMin(low, corner[k]);
            high = qMax(high, corner[k]);
        }
        double bend = qAbs(corner[0] - corner[1] - corner[2] + corner[3]);
        for (int line = 0; line < 4; ++line) {
            const double a = corner[ends[line][0]];
            const double b = corner[ends[line][1]];
            for (int side = 0; side < 2; ++side) {
                const Point& place = outer[2 * line + side];
                if (!m_values.contains(place))
                    continue;
                const double beyond = valueAt(place);
                if (!std::isfinite(beyond))
                    return true;
                low = qMin(low, beyond);
                high = qMax(high, beyond);
                bend = qMax(bend, qAbs(side == 0 ? beyond - 2 * a + b : a - 2 * b + beyond));
            }
        }
        return bend > unevenShare * (high - low);
    };
    if (m_chainStrict.isEmpty())
        return unevenValues([this](const Point& point) { return m_values.value(point, undefined); });
    for (qsizetype k = 0; k < m_chainStrict.size(); ++k) {
        if (!m_chainConstant.at(k) && unevenValues([this, k](const Point& point) {
                return m_logicValues.value(point).value(k, undefined);
            })) {
            return true;
        }
    }
    return false;
}

bool ImplicitPlotSampler::tracedInside(const Point& point, int* areaLevel) const
{
    if (areaLevel)
        *areaLevel = -1;
    const Cell cell{qint64(std::floor(point.x / m_xStep)), qint64(std::floor(point.y / m_yStep))};
    if (m_region != Region::Zero) {
        for (int level = qMin(m_level, int(m_areaCells.size()) - 1); level >= 0; --level) {
            if (m_areaCells.at(level).contains({cell.i >> (m_level - level), cell.j >> (m_level - level)})) {
                if (areaLevel)
                    *areaLevel = level;
                return true;
            }
        }
    }
    const qsizetype index = m_tracedIndex.value(cell, -1);
    if (index < 0)
        return m_region == Region::Zero && inside(at(cell.i, cell.j), known(cell.i, cell.j));
    const qsizetype first = index > 0 ? m_tracedEnds.at(index - 1).polygons : 0;
    const qsizetype end = m_tracedEnds.at(index).polygons;
    for (qsizetype k = first; k < end; ++k) {
        if (m_polygons.at(k).containsPoint(QPointF(point.x, point.y), Qt::WindingFill))
            return true;
    }
    // Without a crossing, the whole cell lies on one side of the curve of an
    // equation.
    return first == end && m_region == Region::Zero && inside(at(cell.i, cell.j), known(cell.i, cell.j));
}

bool ImplicitPlotSampler::isUnresolved(const Cell& cell) const
{
    return m_failedCells.contains(cell);
}

bool ImplicitPlotSampler::smallCells() const
{
    return qMax(m_view.xPixels(m_xStep), m_view.yPixels(m_yStep)) <= smallCellPx;
}

void ImplicitPlotSampler::startCheck()
{
    m_tracedIndex.reserve(m_cells.size());
    for (qsizetype k = 0; k < m_cells.size(); ++k) {
        const Cell& cell = m_cells.at(k);
        m_tracedIndex.insert(cell, k);
        // Where an equation is zero all over, its pass draws no line. Next
        // to a point without a value, its sides say nothing.
        const bool skipped = m_region == Region::Zero
            && ((m_level < m_areaCells.size() && m_areaCells.at(m_level).contains(cell))
                || std::isnan(known(cell.i, cell.j)) || std::isnan(known(cell.i + 1, cell.j))
                || std::isnan(known(cell.i, cell.j + 1)) || std::isnan(known(cell.i + 1, cell.j + 1)));
        const Cell tile{cell.i >> m_level, cell.j >> m_level};
        if (!skipped && !m_checkedTiles.contains(tile) && uneven(cell)) {
            m_checkedTiles.insert(tile);
            m_checks.append(CellCheck{0, tile});
        }
    }
}

bool ImplicitPlotSampler::checkCell(const CellCheck& check)
{
    const double xStep = std::ldexp(m_xBaseStep, -check.level);
    const double yStep = std::ldexp(m_yBaseStep, -check.level);
    const Point start{double(check.cell.i) * xStep, double(check.cell.j) * yStep};
    const double xNear = boundaryPx / m_view.xPixels(1);
    const double yNear = boundaryPx / m_view.yPixels(1);
    const bool small = smallCells();
    // The tiles around this one, also where their samples look smooth.
    const auto queueNeighbors = [&](int unchecked) {
        for (qint64 b = -1; b <= 1; ++b) {
            for (qint64 a = -1; a <= 1; ++a) {
                const Cell tile{(check.cell.i >> check.level) + a, (check.cell.j >> check.level) + b};
                if (tile.i < m_i0 || tile.i >= m_i1 || tile.j < m_j0 || tile.j >= m_j1 || m_checkedTiles.contains(tile))
                    continue;
                m_checkedTiles.insert(tile);
                m_checks.append(CellCheck{0, tile, unchecked});
            }
        }
    };
    // Any earlier probes have their values, so a retry gets to the next one.
    int count = 0;
    QVarLengthArray<Cell, probeCount> areas;
    QVarLengthArray<int, probeCount> areaLevels;
    for (int probe = 0; probe < probeCount && count < contradictions; ++probe) {
        const double u = (probe % probeColumns + probeHash(check.cell.i, check.cell.j, check.level, 2 * probe)) / probeColumns;
        const double v = (probe / probeColumns + probeHash(check.cell.i, check.cell.j, check.level, 2 * probe + 1)) / probeRows;
        const Point point{start.x + u * xStep, start.y + v * yStep};
        if (budgetSpent() && !m_values.contains(point)) {
            // Nothing tells whether the cells hold what their few samples
            // suggest, or how far around that goes on.
            failCells(check);
            if (check.unchecked < uncheckedRings)
                queueNeighbors(check.unchecked + 1);
            return true;
        }
        const std::optional<double> f = value(point);
        if (!f)
            return false;
        int areaLevel = -1;
        const bool traced = tracedInside(point, &areaLevel);
        if (inside(point, *f) == traced)
            continue;
        bool close = false;
        // Both sides of the traced boundary are close enough.
        for (const auto& [dx, dy] : {std::pair(1.0, 0.0), std::pair(-1.0, 0.0), std::pair(0.0, 1.0),
                                     std::pair(0.0, -1.0), std::pair(0.7, 0.7), std::pair(-0.7, 0.7),
                                     std::pair(0.7, -0.7), std::pair(-0.7, -0.7)}) {
            if (small || close)
                break;
            close = tracedInside({point.x + dx * xNear, point.y + dy * yNear}) != traced;
        }
        if (close)
            continue;
        ++count;
        // It says enough about a filled cell larger than the last ones.
        if (areaLevel >= 0 && (!small || areaLevel < m_level)) {
            const int shift = m_level - areaLevel;
            areas.append({qint64(std::floor(point.x / m_xStep)) >> shift, qint64(std::floor(point.y / m_yStep)) >> shift});
            areaLevels.append(areaLevel);
        }
    }
    if (count == 0)
        return true;
    for (qsizetype k = 0; k < areas.size(); ++k) {
        m_areaCells[areaLevels.at(k)].remove(areas.at(k));
        m_unresolved = true;
    }
    const int lastLevel = small ? qMax(0, m_level - smallCellLevels) : m_level;
    if (count >= contradictions || (!small && check.level >= lastLevel)) {
        failCells(check);
    } else if (check.level < lastLevel) {
        for (qint64 b = 0; b <= 1; ++b) {
            for (qint64 a = 0; a <= 1; ++a)
                m_partChecks.append(CellCheck{check.level + 1, {2 * check.cell.i + a, 2 * check.cell.j + b}, check.unchecked});
        }
    } else {
        return true;
    }
    queueNeighbors(check.unchecked);
    return true;
}

void ImplicitPlotSampler::failCells(const CellCheck& check)
{
    m_unresolved = true;
    // The cells of this part, and the filled cells in it or around it.
    for (int level = 0; level < check.level && level < m_areaCells.size(); ++level)
        m_areaCells[level].remove({check.cell.i >> (check.level - level), check.cell.j >> (check.level - level)});
    for (int level = check.level; level <= m_level; ++level) {
        const qint64 side = qint64(1) << (level - check.level);
        for (qint64 b = 0; b < side; ++b) {
            for (qint64 a = 0; a < side; ++a) {
                const Cell cell{check.cell.i * side + a, check.cell.j * side + b};
                if (level < m_areaCells.size())
                    m_areaCells[level].remove(cell);
                if (level == m_level)
                    m_failedCells.insert(cell);
            }
        }
    }
}

void ImplicitPlotSampler::findIslands()
{
    const auto unresolved = [this](const Cell& cell) { return m_failedCells.contains(cell); };
    constexpr int neighborCount = 8;
    constexpr qint64 neighbors[neighborCount][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    // A cell among cells that failed passed by chance.
    QVector<Cell> frontier(m_failedCells.cbegin(), m_failedCells.cend());
    while (!frontier.isEmpty()) {
        const Cell cell = frontier.takeLast();
        for (const auto& [di, dj] : neighbors) {
            const Cell next{cell.i + di, cell.j + dj};
            if (!m_tracedIndex.contains(next) || unresolved(next))
                continue;
            int count = 0;
            for (const auto& [ni, nj] : neighbors)
                count += unresolved({next.i + ni, next.j + nj});
            if (count >= chanceNeighbors) {
                failCells(CellCheck{m_level, next, 0});
                frontier.append(next);
            }
        }
    }
    // So did a few cells on their own next to some that failed. Elsewhere,
    // they need a check of their own.
    m_islands.clear();
    QSet<Cell> seen;
    for (const Cell& start : std::as_const(m_cells)) {
        if (seen.contains(start) || unresolved(start))
            continue;
        QVector<Cell> island{start};
        seen.insert(start);
        bool bordering = false;
        for (qsizetype k = 0; k < island.size(); ++k) {
            for (const auto& [di, dj] : neighbors) {
                const Cell next{island.at(k).i + di, island.at(k).j + dj};
                if (unresolved(next))
                    bordering = true;
                else if (m_tracedIndex.contains(next) && !seen.contains(next)) {
                    seen.insert(next);
                    island.append(next);
                }
            }
        }
        if (island.size() > maxIslandCells)
            continue;
        if (!bordering) {
            m_islands.append(std::move(island));
            continue;
        }
        for (const Cell& cell : std::as_const(island))
            failCells(CellCheck{m_level, cell, 0});
    }
}

bool ImplicitPlotSampler::checkIsland(const QVector<Cell>& island)
{
    if (m_region == Region::Zero || std::none_of(island.cbegin(), island.cend(), [this](const Cell& cell) {
            return uneven(cell);
        })) {
        return true;
    }
    // Each filled part should be filled in its middle.
    int count = 0;
    int agree = 0;
    for (const Cell& cell : island) {
        const qsizetype index = m_tracedIndex.value(cell);
        for (qsizetype k = index > 0 ? m_tracedEnds.at(index - 1).polygons : 0; k < m_tracedEnds.at(index).polygons; ++k) {
            const QPolygonF& polygon = m_polygons.at(k);
            Point middle{0, 0};
            for (const QPointF& point : polygon) {
                middle.x += point.x() / double(polygon.size());
                middle.y += point.y() / double(polygon.size());
            }
            std::optional<double> f;
            if (!budgetSpent() || m_values.contains(middle)) {
                f = value(middle);
                if (!f)
                    return false;
            }
            ++count;
            agree += f && inside(middle, *f);
        }
    }
    if (2 * agree < count) {
        for (const Cell& cell : island)
            failCells(CellCheck{m_level, cell, 0});
    }
    return true;
}

bool ImplicitPlotSampler::checkOutline(qsizetype index)
{
    // A line of a region has the region on one side of it.
    const Cell cell = m_cells.at(index);
    if (m_region == Region::Zero || m_failedCells.contains(cell) || !uneven(cell))
        return true;
    for (qsizetype k = index > 0 ? m_tracedEnds.at(index - 1).segments : 0; k < m_tracedEnds.at(index).segments; ++k) {
        const Segment& segment = m_segments.at(k);
        // Across the line on screen, in plot coordinates.
        const double dx = m_view.xPixels(segment.pb.x() - segment.pa.x());
        const double dy = m_view.yPixels(segment.pb.y() - segment.pa.y());
        const double length = std::hypot(dx, dy);
        if (!(length > 0))
            continue;
        const double xAcross = -dy / length * outlinePx / m_view.xPixels(1);
        const double yAcross = dx / length * outlinePx / m_view.yPixels(1);
        const QPointF middle = (segment.pa + segment.pb) / 2;
        bool sides[2];
        for (int side = 0; side < 2; ++side) {
            const int sign = side == 0 ? 1 : -1;
            const Point point{middle.x() + sign * xAcross, middle.y() + sign * yAcross};
            std::optional<double> f;
            if (!budgetSpent() || m_values.contains(point)) {
                f = value(point);
                if (!f)
                    return false;
            } else {
                failCells(CellCheck{m_level, cell, 0});
                return true;
            }
            sides[side] = inside(point, *f);
        }
        if (sides[0] == sides[1]) {
            failCells(CellCheck{m_level, cell, 0});
            return true;
        }
    }
    return true;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::checkTouch(const Cell& candidate, const Point& point, bool strict)
{
    // Around a point left out of a region, the region holds, and around a
    // point on its own, it does not.
    for (int probe = 0; probe < touchProbes; ++probe) {
        const double angle = 2 * std::acos(-1.0) * (probe + probeHash(candidate.i, candidate.j, m_level, probe)) / touchProbes;
        const Point near{point.x + touchReach * std::cos(angle) * m_xStep, point.y + touchReach * std::sin(angle) * m_yStep};
        if (budgetSpent() && !m_values.contains(near))
            return Status::None;
        const std::optional<double> f = value(near);
        if (!f)
            return Status::NeedValue;
        if (holds(near, *f) != strict)
            return Status::None;
    }
    return Status::Found;
}

void ImplicitPlotSampler::finishCheck()
{
    const auto unresolved = [this](const Cell& cell) { return m_failedCells.contains(cell); };
    if (m_unresolved) {
        m_limited = true;
        QVector<QPolygonF> polygons;
        QVector<Segment> segments;
        TracedEnd start{0, 0};
        for (qsizetype k = 0; k < m_cells.size(); ++k) {
            const TracedEnd end = m_tracedEnds.at(k);
            if (!unresolved(m_cells.at(k))) {
                for (qsizetype p = start.polygons; p < end.polygons; ++p)
                    polygons.append(std::move(m_polygons[p]));
                for (qsizetype s = start.segments; s < end.segments; ++s)
                    segments.append(m_segments.at(s));
            }
            start = end;
        }
        m_polygons = std::move(polygons);
        m_segments = std::move(segments);
    }
    // An equation only needed its sides for the check.
    if (m_region == Region::Zero)
        m_polygons.clear();
    m_tracedEnds.clear();
    m_tracedIndex.clear();
    m_checks.clear();
    m_partChecks.clear();
    m_checkedTiles.clear();
    m_islands.clear();
}
