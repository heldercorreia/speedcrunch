// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTRESTRICTION_H
#define GUI_PLOTRESTRICTION_H

#include "gui/plotparametric.h"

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
    struct Result {
        QVector<Piece> pieces;
        // An isolated root, or an included boundary, can have a calculator
        // parameter between two doubles. Its double is the geometry's key.
        QHash<double, HNumber> anchors;
        QString error;
        bool limited = false;
        qsizetype samplingCost = 0;

        QVector<PlotParametric::Domain> domains() const;
        bool contains(const HNumber& t) const;
        HNumber parameter(double t) const;
    };

    PlotRestriction(const PlotParametric& curve, const PlotParametric::Domain& domain,
                    const std::array<HNumber, 2>& bounds, const Evaluator& evaluator,
                    const QStringList& allowedFunctions, char angleUnit);
    ~PlotRestriction();

    // Each call compiles an operand, checks a parameter interval, or
    // resolves one boundary. The owner can stop between calls.
    bool step(QDeadlineTimer deadline);
    bool atEnd() const;
    Result takeResult();

private:
    class State;
    std::unique_ptr<State> m_state;
};

#endif
