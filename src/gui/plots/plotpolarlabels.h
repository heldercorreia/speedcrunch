// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPOLARLABELS_H
#define GUI_PLOTPOLARLABELS_H

#include "gui/plots/plotpolargrid.h"

#include <QFont>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

// The labels of a polar grid: distances from the origin at its circles, and
// angles in the angle unit at its rays.
class QPaintDevice;

namespace PlotPolarLabels {

struct Label {
    bool angular = false;
    QString text;
    // Where its baseline starts, and the rectangle the text covers.
    QPointF origin;
    QRectF rect;
    // With exponents drawn as raised digits, as in 1.2 × 10⁻⁶.
    bool scripted = false;
};

// The label of an angle at a multiple of a step: π/6, 30°, 100 gon or 1/12.
// Angles in radians that are no simple part of π are decimals, and so are
// those in turns that are no simple part of a turn.
QString angleLabel(const PlotTurn& angle, const PlotTurn& step, char angleUnit);

// An angle and a distance as calculations that a field can edit. An exact
// angle is written exactly, as 100/3 for a twelfth of a turn in gradians.
QString angleText(const PlotTurn& angle, char angleUnit);
QString distanceText(double distance);

// The labels of the circles of a grid, in order: distances, or parts of π
// where the spacing was typed that way.
QStringList distanceLabels(const PlotPolarGrid& grid, const PlotPolarGridSettings& settings);

// Places the labels inside the graph, clear of each other and of the
// rectangles already in use. Distances go along the positive X axis where the
// view shows it, or else along one other line from the origin, and only for
// the circles that cross that line in view. Angles go beside their rays, near
// the edge of the graph. A label without room is left out. Where there are too many, regular ones remain.
QList<Label> place(const PlotPolarGrid& grid, const PlotPolarGridSettings& settings, char angleUnit,
                   const QFont& font, const QPaintDevice* device = nullptr, QList<QRectF> occupied = {});

}

#endif
