// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTFIT_H
#define GUI_PLOTFIT_H

#include "gui/plots/plotaxis.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotrestriction.h"

#include <QPointF>

#include <functional>
#include <memory>
#include <optional>

class Evaluator;

// Finds a view in transformed coordinates as a series of short steps. It
// uses its own evaluators so rendering can continue between steps.
class PlotFit {
public:
    struct Cache {
        // The renderer's samples, in original coordinates, with the same
        // expression, symbols and working precision as the fit.
        std::function<std::optional<double>(double)> function;
        std::function<std::optional<PlotChain::Sample>(double, double, bool)> relation;
        // The point of a parametric curve at t.
        std::function<std::optional<QPointF>(double)> parametric;
    };

    PlotFit(const PlotRange& view, const PlotScales& scales, char angle, const Evaluator& source,
            const QStringList& functions, qsizetype rowCount);
    ~PlotFit();

    void startRow(const QString& text, bool legacyPolarGlobals = false,
                  std::shared_ptr<const PlotRestriction::Result> restriction = {});
    // At most one sample is requested. Returns false when the row is done.
    bool step(const Cache& cache);
    std::optional<PlotRange> fittedView() const;
    // Whether the search could not tell how far a polar region reaches, so
    // that parts of it can lie outside the fitted view.
    bool uncertain() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};

#endif
