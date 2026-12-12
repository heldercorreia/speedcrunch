// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotswidget.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>

#include <algorithm>

void PlotsWidget::setIntersectionMode(bool enabled)
{
    m_canvas->setIntersectionMode(enabled);
    if (enabled) {
        syncIntersectionLabels();
        startIntersections();
    } else {
        m_intersections.clear();
        m_restartIntersections = false;
        cancelIntersections();
    }
    if (!m_restoring)
        emit viewChanged();
}

void PlotsWidget::hideEvent(QHideEvent* event)
{
    if (m_intersectionSearch) {
        cancelIntersections();
        m_restartIntersections = true;
    }
    QWidget::hideEvent(event);
}

void PlotsWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_restartIntersections)
        resumeSampling();
}

void PlotsWidget::cancelIntersections()
{
    m_intersectionTimer.stop();
    m_intersectionSearch.reset();
    m_intersectionNotices = {};
    const auto view = traceView();
    m_intersections.removeIf([&](const auto& point) { return !PlotIntersections::visible(view, point); });
    m_canvas->setIntersections(m_intersections);
    updateIntersectionMessage();
}

void PlotsWidget::invalidateIntersections(std::optional<int> row)
{
    if (!m_intersectionButton->isChecked())
        return;
    if (row) {
        m_intersections.removeIf([&](const auto& point) {
            return std::any_of(point.members.cbegin(), point.members.cend(),
                [&](const auto& member) { return member.id == *row; });
        });
    } else {
        m_intersections.clear();
    }
    m_canvas->invalidateIntersectionSelection(row);
    cancelIntersections();
}

void PlotsWidget::syncIntersectionLabels()
{
    QVector<PlotCanvas::IntersectionLabel> labels;
    for (qsizetype i = 0; i < m_expressions.size(); ++i) {
        const Row& row = m_expressions.at(i);
        if (row.visible->isChecked())
            labels.append({row.style, int(i + 1), row.color});
    }
    m_canvas->setIntersectionLabels(std::move(labels));
}

void PlotsWidget::updateIntersectionMessage()
{
    QStringList messages;
    using PlotIntersections::Limit;
    const bool sampling = m_intersectionNotices.has(Limit::Sampling);
    const bool detectionLimit = m_intersectionNotices.reasons & ~unsigned(Limit::Sampling);
    if (detectionLimit)
        messages.append(tr("Intersection detection limit reached. Some intersections may be missing."));
    if (sampling)
        messages.append(tr("Incomplete curve sampling can hide some intersections."));
    if (m_intersectionNotices.precision)
        messages.append(tr("Numerical precision limits intersection detection in this view."));
    if (m_intersectionNotices.overlap)
        messages.append(tr("Some curves overlap."));
    QString message = messages.value(0);
    if (m_intersectionNotices.overlap && detectionLimit)
        message = tr("Some curves overlap. Intersection limit reached.");
    else if (m_intersectionNotices.overlap && sampling)
        message = tr("Some curves overlap. Curve sampling was incomplete.");
    else if (m_intersectionNotices.overlap && m_intersectionNotices.precision)
        message = tr("Some curves overlap. Intersection precision is limited.");
    const QString detail = messages.join(u'\n');
    if (m_intersectionMessage->text() == message && m_intersectionMessage->toolTip() == detail)
        return;
    m_intersectionMessage->setText(message);
    m_intersectionMessage->setToolTip(detail);
    m_intersectionMessage->setAccessibleDescription(detail);
    m_intersectionMessage->setVisible(!messages.isEmpty());
}
