// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPOLAR_H
#define GUI_PLOTPOLAR_H

#include "gui/editor/editorutils.h"
#include "gui/plots/plotparametric.h"

#include <QPointF>
#include <QRectF>
#include <QString>

#include <optional>
#include <utility>

class Evaluator;

// A polar curve: the radius r as an expression in the angle θ, with an
// optional interval for θ after a semicolon.
//
//     r = 1 + cos(θ)
//     r = θ; 0 <= θ <= 4*pi
//
// The text starts with r alone and =, and is always a polar curve then, so
// that mistakes in it get their own messages, also where the radius does not
// use θ, as in r = 2, a circle. The radius runs up to the first ; outside its
// parentheses, so r = max(θ; 1) has the radius max(θ; 1). The interval after
// that ; is the interval of a pair (see PlotParametric), with θ in place of
// t. Without an interval, θ runs over one full turn of the angle unit.
//
// θ and theta name the same angle, which belongs to the curve: it hides
// global variables of both names. r is the radius that the curve gives, so
// the radius and the bounds cannot use r, even where a global variable r
// exists. They cannot use x or y either. Other text with r, θ or theta, as
// r < 2 or θ = 1, is no polar curve.
//
// The point at θ is (r cos θ; r sin θ), with θ in the angle unit: 0 along the
// X axis, and positive angles counterclockwise. A negative radius gives the
// point on the other side of the origin.
namespace PlotPolar {

// r.
const QString& radiusName();
// θ.
const QString& parameterName();
// theta, which means θ.
const QString& asciiParameterName();
bool isParameterName(const QString& name);
bool isCoordinateName(const QString& name);

struct Coordinates {
    HNumber radius;
    // At the origin the angle is undefined.
    HNumber angle;
};

// Canonical coordinates of a region sample, in the caller's working
// precision. Either coordinate can be skipped if the predicate needs
// only the other one.
Coordinates canonical(const HNumber& x, const HNumber& y, char angleUnit,
                      bool needRadius = true, bool needAngle = true, const HNumber* squaredRadius = nullptr);
// The smallest continuous interval of turns covering the directions from
// the origin to a rectangle. It can extend past one turn.
PlotParametric::Domain viewTurns(const QRectF& rect);

// Whether the text starts with r alone and = after it, as a polar curve does.
bool startsCurve(QStringView source);
// Reads text without its comment. Returns nothing for text that is not a
// polar curve.
std::optional<PlotParametric> parse(const QString& source, const Evaluator& evaluator, bool compound = false);

// The cosine and the sine of an angle in the angle unit. Whole quarter turns
// in degrees, gradians and turns give exact values.
std::pair<double, double> cosSin(double angle, char angleUnit);
std::pair<HNumber, HNumber> cosSin(const HNumber& angle, char angleUnit);
// The point at a radius in the direction with this cosine and sine. An
// infinite radius gives a point far past the view, also along an axis.
QPointF point(double radius, double cosine, double sine);
// The point at a radius and an angle in the angle unit.
QPointF pointAt(double radius, double angle, char angleUnit);

// The edit that turns the name theta just before position into θ, as
// typing goes on past it in a polar curve. Returns nothing where theta is no
// whole name there, as in theta1 or mytheta, or outside a polar curve.
std::optional<EditorUtils::TextEdit> parameterNameEdit(const QString& text, int position, bool polarRegion = false);

}

#endif
