// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotpolar.h"

#include "base/anglemode.h"
#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/unicodechars.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotsampler.h"

#include <cmath>
#include <algorithm>
#include <limits>

namespace {

using CurveError = PlotParametric::Error;

const QString& xName()
{
    static const QString name = QStringLiteral("x");
    return name;
}

const QString& yName()
{
    static const QString name = QStringLiteral("y");
    return name;
}

PlotParametric failed(CurveError error)
{
    PlotParametric curve;
    curve.form = PlotParametric::Form::Polar;
    curve.error = error;
    return curve;
}

qsizetype firstNonSpace(QStringView text, qsizetype from = 0)
{
    while (from < text.size() && text.at(from).isSpace())
        ++from;
    return from;
}

// Where the ; after the radius lies in the text after r =, or -1. Only the
// interval can have relations, and the scanner stops at the first one, so
// the ; that ends the radius is always among the tokens.
qsizetype domainSeparator(const QString& text, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(text);
    int depth = 0;
    for (const Token& token : tokens) {
        if (token.type() == Token::stxOpenPar) {
            ++depth;
        } else if (token.type() == Token::stxClosePar) {
            depth = qMax(0, depth - 1);
        } else if (token.type() == Token::stxSep && depth == 0) {
            // A token starts with the spaces before it.
            return qsizetype(token.pos()) + token.size() - 1;
        }
    }
    return -1;
}

// Whether the radius compares values, which only the interval can do.
bool hasRelation(const QString& radius, const Evaluator& evaluator)
{
    const PlotEquation part = PlotEquation::parse(radius, evaluator);
    return part.kind == PlotEquation::Kind::Polar
        || (part.implicit()
            && (!part.relations.isEmpty() || part.error == PlotEquation::Error::RelationInExpression));
}

}

namespace PlotPolar {

const QString& radiusName()
{
    static const QString name = QStringLiteral("r");
    return name;
}

const QString& parameterName()
{
    static const QString name(UnicodeChars::GreekSmallLetterTheta);
    return name;
}

const QString& asciiParameterName()
{
    static const QString name = QStringLiteral("theta");
    return name;
}

bool isParameterName(const QString& name)
{
    return name == parameterName() || name == asciiParameterName();
}

bool isCoordinateName(const QString& name)
{
    return name == radiusName() || isParameterName(name);
}

Coordinates canonical(const HNumber& x, const HNumber& y, char angleUnit, bool needRadius, bool needAngle,
                      const HNumber* squaredRadius)
{
    Coordinates result{HMath::nan(), HMath::nan()};
    if (x.isNan() || y.isNan())
        return result;
    const bool xZero = x.isZero();
    const bool yZero = y.isZero();
    if (needRadius) {
        if (xZero)
            result.radius = HMath::abs(y);
        else if (yZero)
            result.radius = HMath::abs(x);
        // HNumber's exponent range includes the squares of all finite
        // Cartesian coordinates the viewport can pass as doubles.
        else
            result.radius = HMath::sqrt(squaredRadius ? *squaredRadius : x * x + y * y);
    }
    if (!needAngle || (xZero && yZero))
        return result;

    // Work in the first octant before reflecting. The ratio never exceeds
    // one, and axes and diagonals are exact fractions of a full turn.
    struct Angles {
        char unit = 0;
        int digits = 0;
        HNumber full, half, quarter, eighth, tau;
    };
    static thread_local Angles angles;
    const int digits = HMath::workingDigits();
    if (angles.unit != angleUnit || angles.digits != digits) {
        HNumber tau = HMath::pi() * HNumber(2);
        HNumber turn = angleUnit == AngleMode::Radian ? tau
            : HNumber(int(PlotParametric::fullTurn(angleUnit).upper));
        angles = {angleUnit, digits, turn, turn / HNumber(2), turn / HNumber(4), turn / HNumber(8), std::move(tau)};
    }
    if (xZero) {
        result.angle = y.isNegative() ? angles.full - angles.quarter : angles.quarter;
        return result;
    }
    if (yZero) {
        result.angle = x.isNegative() ? angles.half : HNumber(0);
        return result;
    }
    const HNumber ax = HMath::abs(x);
    const HNumber ay = HMath::abs(y);
    HNumber angle;
    if (ax == ay) {
        angle = angles.eighth;
    } else {
        const bool steep = ay > ax;
        angle = HMath::arctan(steep ? ax / ay : ay / ax);
        if (angleUnit != AngleMode::Radian)
            angle = angle * angles.full / angles.tau;
        if (steep)
            angle = angles.quarter - angle;
    }
    if (x.isNegative())
        angle = angles.half - angle;
    if (y.isNegative()) {
        angle = angles.full - angle;
        // A negative ordinate arbitrarily close to the cut still has an
        // angle below the full turn, even if subtraction rounded to it.
        if ((angles.full - angle).isZero())
            angle = angles.full - HMath::scaleByPowerOfTen(angles.full, qMin(-1, 9 - digits));
    }
    result.angle = std::move(angle);
    return result;
}

PlotParametric::Domain viewTurns(const QRectF& rect)
{
    if (rect.contains(QPointF(0, 0)))
        return {0, 1};
    const double full = PlotParametric::fullTurn(AngleMode::Radian).upper;
    std::array<double, 4> corners;
    size_t i = 0;
    for (const QPointF& point : {rect.topLeft(), rect.topRight(), rect.bottomLeft(), rect.bottomRight()}) {
        const double turn = std::atan2(point.y(), point.x()) / full;
        corners[i++] = turn < 0 ? 1 + turn : turn;
    }
    std::sort(corners.begin(), corners.end());
    // Drop the largest gap between rays. It is the only one that faces
    // away from the rectangle.
    PlotParametric::Domain domain{corners.front(), corners.back()};
    double gap = 1 - domain.last() + domain.first();
    for (size_t j = 1; j < corners.size(); ++j) {
        if (corners[j] - corners[j - 1] > gap) {
            gap = corners[j] - corners[j - 1];
            domain = {corners[j], corners[j - 1] + 1};
        }
    }
    return domain;
}

bool startsCurve(QStringView source)
{
    const qsizetype start = firstNonSpace(source);
    const QString& radius = radiusName();
    if (!source.sliced(start).startsWith(radius))
        return false;
    // r must be a whole name, so the next character is a space or the =.
    const qsizetype equals = firstNonSpace(source, start + radius.size());
    return equals < source.size() && source.at(equals) == MathDsl::Equals;
}

std::optional<PlotParametric> parse(const QString& source, const Evaluator& evaluator, bool compound)
{
    if (!startsCurve(source))
        return std::nullopt;
    PlotParametric curve;
    curve.form = PlotParametric::Form::Polar;
    const QString rest = source.mid(source.indexOf(MathDsl::Equals) + 1);
    const qsizetype separator = domainSeparator(rest, evaluator);
    if (compound && separator < 0)
        return std::nullopt;
    curve.radius = (separator < 0 ? rest : rest.left(separator)).trimmed();
    if (curve.radius.isEmpty())
        return failed(CurveError::MissingRadius);
    if (hasRelation(curve.radius, evaluator))
        return failed(CurveError::RelationInRadius);
    if (separator >= 0) {
        const QString domain = rest.mid(separator + 1).trimmed();
        if (domain.isEmpty())
            return failed(CurveError::MissingDomain);
        curve.explicitDomain = true;
        PlotParametric::parseDomain(domain, evaluator, curve);
        if (curve.error != CurveError::None)
            return curve;
    }
    // r is the radius that the curve gives, never a variable of its own.
    for (const QString* part : {&curve.radius, &curve.lower, &curve.upper}) {
        if (PlotParametric::usesName(*part, radiusName(), evaluator)) {
            curve.error = CurveError::UsesRadius;
            return curve;
        }
    }
    // x and y are the coordinates that r and θ give.
    if (PlotParametric::usesName(curve.radius, xName(), evaluator)
        || PlotParametric::usesName(curve.radius, yName(), evaluator)) {
        curve.error = CurveError::UsesCoordinateName;
    }
    return curve;
}

std::pair<double, double> cosSin(double angle, char angleUnit)
{
    if (!std::isfinite(angle)) {
        constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
        return {undefined, undefined};
    }
    if (angleUnit == AngleMode::Radian)
        return {std::cos(angle), std::sin(angle)};
    const double turn = PlotParametric::fullTurn(angleUnit).upper;
    // Take away whole turns and quarter turns in the unit itself, where
    // both are exact, so that the radians left lie within an eighth of a
    // turn and whole quarter turns give exact zeros.
    const double quarter = turn / 4;
    const double reduced = std::fmod(angle, turn);
    const double quarters = std::nearbyint(reduced / quarter);
    const double rest = reduced - quarters * quarter;
    static const double fullTurnRadians = 2 * std::acos(-1.0);
    const double radians = rest * (fullTurnRadians / turn);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    // Adding 0 turns -0 into 0.
    switch ((int(quarters) % 4 + 4) % 4) {
    case 1:
        return {0.0 - s, c};
    case 2:
        return {0.0 - c, 0.0 - s};
    case 3:
        return {s, 0.0 - c};
    default:
        return {c, s};
    }
}

std::pair<HNumber, HNumber> cosSin(const HNumber& angle, char angleUnit)
{
    const HNumber tau = HMath::pi() * HNumber(2);
    const HNumber turn = angleUnit == AngleMode::Radian ? tau
                                                       : HNumber(int(PlotParametric::fullTurn(angleUnit).upper));
    const HNumber quarter = turn / HNumber(4);
    const HNumber count = HMath::round(angle / quarter);
    // Keep exact axis points at quarter turns, including the endpoints
    // of a full turn. Compare before converting the quotient to radians.
    if (count * quarter == angle) {
        const int quadrant = (count - HMath::floor(count / HNumber(4)) * HNumber(4)).toInt();
        constexpr int cosines[] = {1, 0, -1, 0};
        constexpr int sines[] = {0, 1, 0, -1};
        if (quadrant >= 0 && quadrant < 4)
            return {HNumber(cosines[quadrant]), HNumber(sines[quadrant])};
    }
    const HNumber radians = angleUnit == AngleMode::Radian ? angle : angle / turn * tau;
    return {HMath::cos(radians), HMath::sin(radians)};
}

QPointF point(double radius, double cosine, double sine)
{
    // Along an axis, the other coordinate is 0 for any radius, also an
    // infinite one.
    const auto coordinate = [radius](double factor) { return factor == 0 ? 0.0 : radius * factor; };
    return {coordinate(cosine), coordinate(sine)};
}

QPointF pointAt(double radius, double angle, char angleUnit)
{
    const auto [cosine, sine] = cosSin(angle, angleUnit);
    return point(radius, cosine, sine);
}

std::optional<EditorUtils::TextEdit> parameterNameEdit(const QString& text, int position, bool polarRegion)
{
    if (position < 0 || position > text.size())
        return std::nullopt;
    // The whole name before the position. A name cannot start with a digit,
    // so 2theta is 2 times theta.
    int start = position;
    while (start > 0 && Evaluator::isIdentifierContinueChar(text.at(start - 1)))
        --start;
    while (start < position && text.at(start).isDigit())
        ++start;
    if (QStringView(text).sliced(start, position - start) != asciiParameterName())
        return std::nullopt;
    // An explicit variable, a unit and a comment keep their text.
    if ((start > 0 && text.at(start - 1) == MathDsl::VariablePrefix)
        || EditorUtils::isInsideUnmatchedSquareBracketContext(text, start)
        || EditorUtils::isInsideCommentFromQuestionMark(text, start)) {
        return std::nullopt;
    }
    if (!polarRegion && !startsCurve(QStringView(text).left(start)))
        return std::nullopt;
    return EditorUtils::TextEdit{start, position, parameterName()};
}

}
