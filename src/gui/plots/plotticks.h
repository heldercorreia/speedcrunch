// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTTICKS_H
#define GUI_PLOTTICKS_H

#include "gui/plots/plotaxis.h"

#include <QList>
#include <QString>

// A place on an axis of a plot where the grid draws a line, with a label or
// without one.
struct PlotTick {
    // The coordinate, original and transformed.
    double value;
    double position;
    // Empty for a line without a label. On a logarithmic axis, it can end
    // with an exponent in superscript characters, as in 2.5 × 10³, which
    // the canvas draws as raised digits.
    QString label;
    // A fainter line, such as at 2 to 9 times a power of ten between the
    // decades of a logarithmic axis.
    bool minor = false;
};

// Chooses the ticks of one axis. Each axis gets its own, so the two axes of
// a plot need not have matching steps, or the same scale.
namespace PlotTicks {

// The smallest step of 1, 2 or 5 times a power of ten that is at least the
// target.
double niceStep(double target);

// A number with at most this many decimals and no needless zeros, with the
// radix character of the axes.
QString decimalLabel(double value, int decimals);

// Labels of values above zero at whole multiples of a step, all in the same
// notation: plain, or as on a logarithmic axis, as in 1.2 × 10⁻⁶, where that
// is shorter. They show all digits of a step with few of them, such as
// 0.125. With other steps, such as 1/3, they have just enough decimals for
// values within the given share of a step.
class StepLabels {
public:
    StepLabels(double step, double largest, double accuracy = 0.01);

    QString label(double value) const;
    int decimals() const { return m_decimals; }
    // Whether the labels show all digits of the step.
    bool exact() const { return m_exact; }

private:
    int m_decimals = 0;
    bool m_exact = false;
    bool m_scientific = false;
};

// Ticks of a linear axis, all labeled: steps of 1, 2 or 5 times a power of
// ten, at least the span divided by count apart.
QList<PlotTick> linear(double minimum, double maximum, int count);

// Ticks of a logarithmic axis between transformed bounds, along an axis
// lengthPx long, with labels at least labelPx apart and grid lines at least
// linePx apart. Over a decade or more, labels go at powers of ten, skipping
// decades where they would be too close, or also at 2 and 5, or at 2 to 9
// times them, where there is room. Unlabeled lines mark the decades in
// between, and 2 to 9 times each power of ten where there is room. Under a
// decade, labels go at steps of 1, 2 or 5 times a power of ten, as on a
// linear axis, small enough for at least two labels. Labels show original
// coordinates as powers of ten: 10⁻³, 1 and 10², and 2 × 10⁻³ or 2.5 × 10³
// between them. Under a decade, they show coefficients of the power of ten
// that sharedExponent() gives, such as 0.998 and 1 for ×10¹⁰⁰, with just
// enough digits to tell neighboring labels apart.
QList<PlotTick> logarithmic(double minimum, double maximum, double lengthPx, double labelPx, double linePx);

// The exponent of the power of ten that the labels of a logarithmic axis
// share, between transformed bounds less than a decade apart: the nearest
// whole number to the logarithm of the geometric middle of the view. Zero
// for wider views, and where the labels need no multiplier. It depends on
// the view alone, so a view always gets the same labels.
int sharedExponent(double minimum, double maximum);

// The multiplier that a shared exponent adds to its axis, as in ×10¹⁰⁰, or
// none for zero.
QString multiplierLabel(int exponent);

}

#endif
