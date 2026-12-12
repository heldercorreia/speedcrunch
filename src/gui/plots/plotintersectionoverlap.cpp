// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotintersectionoverlap.h"

#include "gui/plots/plotintersections.h"
#include "math/quantity.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace PlotIntersections {
namespace {

double asDouble(const HNumber& value)
{
    return PlotSampler::valueOf(Quantity(value));
}

} // namespace

Overlaps::Overlaps(int firstId, int secondId)
    : m_ids{firstId, secondId}
{}

void Overlaps::join(Intervals& intervals, std::pair<double, double> added)
{
    if (added.first > added.second)
        std::swap(added.first, added.second);
    const auto first = std::lower_bound(intervals.begin(), intervals.end(), added.first,
        [](const auto& interval, double value) { return interval.second < value; });
    auto last = first;
    while (last != intervals.end() && last->first <= added.second) {
        added = {qMin(added.first, last->first), qMax(added.second, last->second)};
        ++last;
    }
    intervals.insert(intervals.erase(first, last), added);
}

void Overlaps::add(const SharedArc& arc)
{
    const std::pair first(asDouble(arc.first.first), asDouble(arc.first.second));
    join(m_intervals[0], first);
    join(m_intervals[1], {asDouble(arc.second.first), asDouble(arc.second.second)});
    if (m_arcs.size() == maxArcs)
        m_arcs.removeFirst();
    m_arcs.append({first.first, arc});
}

std::optional<HNumber> Overlaps::expected(const HNumber& parameter) const
{
    if (m_arcs.isEmpty())
        return std::nullopt;
    const double value = asDouble(parameter);
    const auto nearest = std::min_element(m_arcs.cbegin(), m_arcs.cend(), [value](const auto& a, const auto& b) {
        return std::abs(a.first - value) < std::abs(b.first - value);
    });
    const auto& [first, second] = nearest->second;
    const HNumber span = first.second - first.first;
    if (span.isZero())
        return std::nullopt;
    return second.first + (parameter - first.first) * (second.second - second.first) / span;
}

bool Overlaps::covers(double first, double last) const
{
    return std::any_of(m_intervals[0].cbegin(), m_intervals[0].cend(),
        [&](const auto& interval) { return interval.first <= first && interval.second >= last; });
}

bool Overlaps::contains(const Point& point) const
{
    if (m_intervals[0].isEmpty())
        return false;
    bool found = false;
    for (const Member& member : point.members) {
        if (member.id != m_ids[0] && member.id != m_ids[1])
            return false;
        const Intervals& intervals = m_intervals[member.id == m_ids[0] ? 0 : 1];
        for (const Parameter& parameter : member.parameters) {
            const double value = asDouble(parameter.value);
            const double error = parameter.uncertainty + 4 * std::numeric_limits<double>::epsilon() * std::abs(value);
            found |= std::any_of(intervals.cbegin(), intervals.cend(), [&](const auto& interval) {
                return value >= interval.first - error && value <= interval.second + error;
            });
        }
    }
    return found;
}

} // namespace PlotIntersections
