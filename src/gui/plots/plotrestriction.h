// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTRESTRICTION_H
#define GUI_PLOTRESTRICTION_H

#include "gui/plots/plotparametric.h"

#include <QHash>
#include <QVector>

class PlotRestriction {
public:
    struct Boundary {
        HNumber parameter;
        bool included;
    };
    struct Piece {
        PlotParametric::Domain domain;
        std::optional<Boundary> start;
        std::optional<Boundary> end;
    };
    enum class SearchDomain { Default, Finite, Empty };
    struct SearchInterval {
        Boundary start;
        Boundary end;
    };
    struct Result {
        SearchDomain searchDomain = SearchDomain::Default;
        // The inferred search range, including the default turn when needed.
        QVector<SearchInterval> searchIntervals;
        QVector<Piece> pieces;
        // An isolated root, or an included boundary, can have a calculator
        // parameter between two doubles. Its double is the geometry's key.
        QHash<double, HNumber> anchors;
        QString error;
        bool limited = false;
        // Counts search cells and boundary windows left unresolved.
        qsizetype unresolvedIntervals = 0;
        // Add half widths so even a range across the double limits fits.
        double searchHalfWidth = 0;
        qsizetype samplingCost = 0;

        QVector<PlotParametric::Domain> domains() const;
        bool contains(const HNumber& t) const;
        HNumber parameter(double t) const;
    };

    PlotRestriction(const PlotParametric& curve, const PlotParametric::Domain& domain,
                    const std::array<HNumber, 2>& bounds, const Evaluator& evaluator,
                    const QStringList& allowedFunctions, char angleUnit);
    ~PlotRestriction();

    // Each step handles an operand, condition node, interval or boundary.
    // The owner can stop between steps and keep the proved parts.
    bool step(QDeadlineTimer deadline);
    bool atEnd() const;
    void finishPartial();
    Result takeResult();

private:
    class State;
    std::unique_ptr<State> m_state;
};

#endif
