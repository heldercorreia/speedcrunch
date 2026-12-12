// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotswidget.h"

#include <QCheckBox>
#include <QKeyEvent>
#include <QLineF>
#include <QPushButton>

#include <algorithm>
#include <cmath>

PlotTrace::View PlotsWidget::traceView() const
{
    return {m_canvas->view(), m_canvas->graphRect(), m_canvas->scales()};
}

PlotTrace::Geometry PlotsWidget::traceGeometry(const Row& row) const
{
    return {row.style, row.traceRevision, row.traceKind, row.samples, row.dashedSamples, row.traceParameters,
            row.restriction.get()};
}

bool PlotsWidget::canTrace(const Row& row)
{
    return row.visible->isChecked() && row.traceRevision != 0 && (!row.samples.isEmpty() || !row.dashedSamples.isEmpty());
}

const PlotsWidget::Row* PlotsWidget::tracedRow(int style) const
{
    const auto row = std::find_if(m_expressions.cbegin(), m_expressions.cend(),
                                  [style](const Row& row) { return row.style == style; });
    return row != m_expressions.cend() && row->visible->isChecked() ? &*row : nullptr;
}

void PlotsWidget::clearTraceSelection()
{
    m_tracedStyle = -1;
    m_tracePosition.reset();
    m_traceEvaluator.reset();
    m_traceEvaluatorStyle = -1;
    m_traceDisplayed = false;
    m_traceNeedsRefresh = false;
    m_canvas->setTraceSelected(false);
    m_canvas->setTracePoint({});
}

void PlotsWidget::invalidateTrace(const Row* changedRow)
{
    if (!changedRow || changedRow->style == m_traceEvaluatorStyle) {
        m_traceEvaluator.reset();
        m_traceEvaluatorStyle = -1;
    }
    if (!changedRow || changedRow->style == m_tracedStyle) {
        m_traceNeedsRefresh = m_tracePosition.has_value();
        m_traceDisplayed = false;
        m_canvas->setTracePoint({});
    } else if (m_tracedStyle < 0) {
        m_canvas->setTracePoint({});
    }
}

void PlotsWidget::syncTrace()
{
    m_trace->setEnabled(m_trace->isChecked()
        || std::any_of(m_expressions.cbegin(), m_expressions.cend(), canTrace));
    if (!m_trace->isChecked())
        return;

    const Row* row = tracedRow(m_tracedStyle);
    if (!row) {
        if (m_tracedStyle >= 0)
            clearTraceSelection();
        else
            m_canvas->setTracePoint({});
        return;
    }
    const QColor color = row->color.isValid() ? row->color : PlotCanvas::curvePen(row->style, m_canvas->palette()).color();
    if (m_traceDisplayed) {
        m_canvas->setTracePoint(m_tracePosition, color);
        return;
    }
    if (!m_traceNeedsRefresh)
        return;
    if (!canTrace(*row)) {
        if (!row->error.isEmpty()) {
            m_tracePosition.reset();
            m_traceNeedsRefresh = false;
        }
        return;
    }

    auto previous = std::move(m_tracePosition);
    m_tracePosition.reset();
    m_traceNeedsRefresh = false;
    if (!previous || previous->kind != row->traceKind)
        return;

    const PlotTrace::View view = traceView();
    const PlotTrace::Geometry geometry = traceGeometry(*row);
    const auto hit = PlotEquation::implicit(row->traceKind)
        ? PlotTrace::nearest(geometry, view, view.screen(previous->coordinates), PlotTrace::hitRadius)
        : PlotTrace::atParameter(geometry, view, previous->parameter.value_or(previous->coordinates.x()));
    if (hit)
        showTrace(*row, evaluateTrace(*row, view, *hit, QDeadlineTimer(PlotTrace::updateTimeMs)));
}

void PlotsWidget::showTrace(const Row& row, std::optional<PlotTrace::Result> result, bool candidate)
{
    const QColor color = row.color.isValid() ? row.color : PlotCanvas::curvePen(row.style, m_canvas->palette()).color();
    if (!candidate) {
        m_traceDisplayed = result.has_value();
        if (result) {
            m_tracePosition = result;
            m_traceNeedsRefresh = false;
        }
    }
    m_canvas->setTracePoint(std::move(result), color, candidate);
}

void PlotsWidget::tracePointer(const QPointF& point, bool click)
{
    const PlotTrace::View view = traceView();
    const QDeadlineTimer deadline(PlotTrace::updateTimeMs);
    const Row* selected = tracedRow(m_tracedStyle);
    if (!click && selected) {
        if (canTrace(*selected)) {
            const auto geometry = traceGeometry(*selected);
            const bool function = selected->traceKind == PlotEquation::Kind::Function;
            auto hit = PlotTrace::nearest(geometry, view, point, PlotTrace::followRadius,
                                         m_tracePosition ? &*m_tracePosition : nullptr, function);
            if (hit && hit->distance > PlotTrace::hitRadius && m_tracePosition
                && m_tracePosition->revision == selected->traceRevision) {
                const auto& from = m_tracePosition->hit;
                bool connected = from.excluded == hit->excluded && from.run == hit->run;
                if (function) {
                    // A function's search narrows the ordered samples by X,
                    // so its hit doesn't retain the real start of the run.
                    const auto begin = geometry.samples.cbegin();
                    connected = std::none_of(begin + qMin(from.first, hit->first),
                        begin + qMax(from.last, hit->last) + 1,
                        [](const QPointF& point) { return !std::isfinite(point.y()); });
                }
                if (!connected)
                    hit.reset();
            }
            if (hit) {
                auto result = evaluateTrace(*selected, view, *hit, deadline, point);
                if (result && QLineF(point, view.screen(result->coordinates)).length() > PlotTrace::followRadius)
                    result.reset();
                showTrace(*selected, std::move(result));
                return;
            }
        }
        m_traceDisplayed = false;
        m_canvas->setTracePoint({});
        return;
    }

    struct Candidate {
        const Row* row;
        PlotTrace::Hit hit;
    };
    QVector<Candidate> hits;
    for (const Row& row : std::as_const(m_expressions)) {
        if (deadline.hasExpired())
            break;
        if (!canTrace(row))
            continue;
        const auto hit = PlotTrace::nearest(traceGeometry(row), view, point, PlotTrace::hitRadius,
                                            m_tracePosition ? &*m_tracePosition : nullptr);
        if (hit)
            hits.append({&row, *hit});
    }
    std::sort(hits.begin(), hits.end(), [](const Candidate& first, const Candidate& second) {
        if (first.hit.distance != second.hit.distance)
            return first.hit.distance < second.hit.distance;
        return first.row->style < second.row->style;
    });

    // Prefer the selected curve among indistinguishable hits. A click
    // clearly closer to a different curve still switches the selection.
    if (selected && !hits.isEmpty()) {
        const double closest = hits.first().hit.distance;
        const auto same = std::find_if(hits.begin(), hits.end(), [&](const Candidate& candidate) {
            return candidate.row == selected && candidate.hit.distance <= closest + 1;
        });
        if (same != hits.end())
            std::rotate(hits.begin(), same, same + 1);
    }

    for (const Candidate& candidate : std::as_const(hits)) {
        if (deadline.hasExpired())
            break;
        const Row& row = *candidate.row;
        auto result = evaluateTrace(row, view, candidate.hit, deadline, point);
        if (result && row.traceKind == PlotEquation::Kind::Function
            && QLineF(point, view.screen(result->coordinates)).length() > PlotTrace::hitRadius) {
            result = evaluateTrace(row, view, candidate.hit, deadline);
        }
        if (!result || QLineF(point, view.screen(result->coordinates)).length() > PlotTrace::hitRadius)
            continue;
        if (click) {
            m_tracedStyle = row.style;
            m_canvas->setTraceSelected(true);
        }
        showTrace(row, std::move(result), !click);
        return;
    }

    if (click)
        clearTraceSelection();
    else
        m_canvas->setTracePoint({});
}

void PlotsWidget::traceRow(const QWidget* widget)
{
    if (!m_trace->isChecked())
        return;
    const auto row = std::find_if(m_expressions.cbegin(), m_expressions.cend(),
                                  [widget](const Row& row) { return row.widget == widget; });
    if (row == m_expressions.cend() || !canTrace(*row))
        return;

    const PlotTrace::View view = traceView();
    const QPointF previous = m_tracePosition ? view.screen(m_tracePosition->coordinates) : view.graph.center();
    const QPointF seed = view.graph.contains(previous) ? previous : view.graph.center();
    const QDeadlineTimer deadline(PlotTrace::updateTimeMs);
    const auto hit = PlotTrace::nearest(traceGeometry(*row), view, seed, std::hypot(view.graph.width(), view.graph.height()));
    m_tracedStyle = row->style;
    m_tracePosition.reset();
    m_traceNeedsRefresh = false;
    m_canvas->setTraceSelected(true);
    showTrace(*row, hit ? evaluateTrace(*row, view, *hit, deadline, seed) : std::nullopt);
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void PlotsWidget::stepTrace(int pixels)
{
    const Row* row = tracedRow(m_tracedStyle);
    if (!row || !canTrace(*row) || m_traceNeedsRefresh)
        return;
    if (!m_tracePosition) {
        traceRow(row->widget);
        return;
    }

    const PlotTrace::View view = traceView();
    if (!view.graph.contains(view.screen(m_tracePosition->coordinates)))
        return;
    const PlotTrace::Geometry geometry = traceGeometry(*row);
    const QDeadlineTimer deadline(PlotTrace::updateTimeMs);
    std::optional<PlotTrace::Hit> from = m_tracePosition->hit;
    if (m_tracePosition->revision != row->traceRevision) {
        from = PlotEquation::implicit(row->traceKind)
            ? PlotTrace::nearest(geometry, view, view.screen(m_tracePosition->coordinates), PlotTrace::hitRadius)
            : PlotTrace::atParameter(geometry, view, m_tracePosition->parameter.value_or(m_tracePosition->coordinates.x()));
    }
    if (!from)
        return;
    const auto next = PlotTrace::advance(geometry, view, *from, pixels);
    if (!next)
        return;
    if (auto result = evaluateTrace(*row, view, *next, deadline))
        showTrace(*row, std::move(result));
}

void PlotsWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && m_canvas->dismissIntersection()) {
        event->accept();
    } else if (m_trace->isChecked() && event->key() == Qt::Key_Escape) {
        if (m_intersectionButton->isChecked() && m_tracePosition)
            clearTraceSelection();
        else
            m_trace->setChecked(false);
        event->accept();
    } else {
        QWidget::keyPressEvent(event);
    }
}
