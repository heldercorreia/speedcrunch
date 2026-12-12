// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPARAMETRIC_H
#define GUI_PLOTPARAMETRIC_H

#include "math/hmath.h"

#include <QDeadlineTimer>
#include <QString>
#include <QStringList>

#include <array>
#include <memory>
#include <optional>

class Evaluator;
class Quantity;
struct PlotEquation;

// A parametric curve: a pair of coordinates in the parameter t, with an
// optional interval or Boolean restriction for t after a semicolon.
//
//     (cos(t); sin(t))
//     (t*cos(t); t*sin(t)); 0 <= t <= 6*pi
//     (cos(t); sin(t)); sin(t) > 0.5
//
// The pair starts the text and has exactly one ; outside the parentheses of
// its coordinates, so (max(t; 0); sin(t)) has the coordinates max(t; 0) and
// sin(t). The interval has t alone between two bounds, with < or <=, also
// written as ≤, on each side, or with both signs turned around, as in
// 5 >= t > -5. Its bounds are expressions without t. Without an interval, t
// runs over one full turn of the angle unit, from 0.
//
// Text that starts with a parenthesized group that holds a ; or that is
// followed by one is always a curve, so that mistakes in it get their own
// messages. Other text, also (t) alone, is a function or a condition (see
// PlotEquation).
//
// A polar curve, r = f(θ), is a parametric curve too (see PlotPolar): its
// parameter is the angle θ, and its point at θ is (r cos θ; r sin θ). It has
// the same interval, with θ in place of t, and the same samples.
struct PlotParametric {
    // How the text gives the points of the curve.
    enum class Form {
        // A pair of coordinates in t.
        Pair,
        // A radius in θ, as in r = f(θ).
        Polar,
    };
    enum class Error {
        None,
        // The pair has no ).
        UnclosedPair,
        // A coordinate holds a relation, as in (t; t < 1), which belongs to
        // the interval after the pair.
        RelationInPair,
        // The pair has one coordinate, or more than two.
        CoordinateCount,
        // A coordinate is empty, as in (t;).
        MissingCoordinate,
        // Something other than ; and an interval follows the pair.
        TrailingText,
        // A ; follows the pair without an interval after it.
        MissingDomain,
        // The interval does not have t alone between two bounds, as in t > 0
        // or 0 < 2*t < 1.
        DomainFormat,
        // The signs of the interval point different ways, as in 0 < t > 1.
        DomainDirection,
        // A bound uses t, as in 0 <= t <= t + 1.
        BoundUsesParameter,
        // A coordinate or a bound uses x or y, which are not variables in a
        // curve.
        UsesCoordinateName,
        // A polar curve has nothing after r =.
        MissingRadius,
        // The radius holds a relation, as in r = θ < 1, which belongs to the
        // interval after the ;.
        RelationInRadius,
        // The radius or a bound of a polar curve uses r, the radius that the
        // curve gives.
        UsesRadius,
    };

    // An interval of t in numbers. The interval holds at least one number.
    struct Domain {
        double lower = 0;
        double upper = 0;
        bool lowerIncluded = true;
        bool upperIncluded = true;

        // The first and the last value of t the interval holds, as doubles.
        double first() const;
        double last() const;
    };
    enum class DomainError {
        None,
        // A bound has no value, as for a name that does not exist.
        Calculation,
        // A bound is not a finite real number without a unit.
        NotFinite,
        // The lower bound is greater than the upper one.
        Reversed,
        // The interval holds no number, as 0 < t < 0 does.
        Empty,
    };
    struct DomainResult {
        Domain domain;
        DomainError error = DomainError::None;
        // The error of the evaluator for a calculation error, as plain text.
        QString message;
    };

    Form form = Form::Pair;
    Error error = Error::None;
    // The coordinates of a pair.
    QString x;
    QString y;
    // The radius of a polar curve, the text after r =.
    QString radius;
    // Whether the text gives an interval for its parameter.
    bool explicitDomain = false;
    // The bounds as written, the lower one first, also for > and >=.
    QString lower;
    QString upper;
    bool lowerIncluded = true;
    bool upperIncluded = true;
    std::shared_ptr<const PlotEquation> restriction;

    // The parameter of a pair, t.
    static const QString& parameterName();
    // The parameter of this curve as messages name it: t, or θ for a polar
    // curve.
    const QString& parameter() const;
    // Whether a name is the parameter of this curve. A polar curve has two
    // names for it, θ and theta.
    bool isParameterName(const QString& name) const;
    // The expressions of the curve in the parameter, without the bounds.
    QStringList expressions() const;
    // Reads text without its comment. Returns nothing for text that is not a
    // pair of coordinates.
    static std::optional<PlotParametric> parse(const QString& source, const Evaluator& evaluator);
    // Reads the interval after the ; into the bounds of the curve, with the
    // parameter of its form, or sets an error.
    static void parseDomain(const QString& text, const Evaluator& evaluator, PlotParametric& curve);
    // Whether the expression uses the name, also written with @ or where a
    // unit of the same name could be meant, as t for tonne.
    static bool usesName(const QString& expression, const QString& name, const Evaluator& evaluator);
    // The evaluator spelling of an expression that uses the local parameter.
    QString bindParameter(const QString& expression, const Evaluator& evaluator) const;
    // The binary parameter as a calculator number, keeping guard digits.
    static HNumber number(double parameter);
    // One full turn of the angle unit, from 0, with both ends included.
    static Domain fullTurn(char angleUnit);
    // The interval of fullTurn() as it is written, such as 0 ≤ t ≤ 2π.
    static QString fullTurnText(char angleUnit, const QString& parameter = parameterName());
    // The interval for the parameter: its bounds evaluated by the evaluator,
    // in the context of the caller, or the full turn without an interval.
    DomainResult domain(Evaluator& evaluator, char angleUnit, std::array<HNumber, 2>* bounds = nullptr,
                        QDeadlineTimer deadline = QDeadlineTimer::Forever) const;
};

// Evaluates a curve for a value of its parameter. Each expression has its own
// evaluator, which keeps its compiled expression: both coordinates of a pair,
// or the radius alone of a polar curve, which gives both coordinates from one
// value. The evaluators copy the symbols of the plot and set the parameter
// there, so it hides a variable of the same name and never changes the
// variables of a session or of the global user definitions.
class PlotParametricCurve {
public:
    // Evaluated numbers for tracing. The sampler only needs the plot doubles.
    struct Numbers {
        HNumber x;
        HNumber y;
        std::optional<HNumber> radius;
    };

    struct Sample {
        // The coordinates in original units, as PlotSampler::valueOf() gives
        // them: NaN where a coordinate has no real value.
        double x;
        double y;
        // The first error of a coordinate, from its evaluator.
        QString error;
        // A coordinate above zero too small for a double, which is zero here.
        bool xBelowDoubleRange = false;
        bool yBelowDoubleRange = false;
        // The expression is wrong for every t, as for a name that does not
        // exist or a coordinate with a unit.
        bool invalidExpression = false;
    };

    // An empty list allows all functions, as for Evaluator.
    explicit PlotParametricCurve(const QStringList& allowedFunctions = {});
    ~PlotParametricCurve();

    // Takes the expressions of a curve, with the symbols of the evaluator. A
    // polar curve turns its angles into points in the angle unit, which must
    // be the one that the evaluator uses.
    void setUp(const PlotParametric& curve, const Evaluator& evaluator, char angleUnit);
    // Evaluates both coordinates in the working precision of the caller.
    // Returns nothing if an evaluator stopped at the deadline.
    std::optional<Sample> evaluate(double t, QDeadlineTimer deadline, Numbers* numbers = nullptr);
    std::optional<Sample> evaluate(const HNumber& t, QDeadlineTimer deadline, Numbers& numbers);
    // How many expressions each value of the parameter evaluates.
    int expressionCount() const { return m_form == PlotParametric::Form::Polar ? 1 : 2; }

private:
    std::optional<Sample> evaluatePair(const Quantity& parameter, QDeadlineTimer deadline, Numbers* numbers);
    std::optional<Sample> evaluatePolar(const Quantity& parameter, std::optional<double> plotAngle,
                                       QDeadlineTimer deadline, Numbers* numbers);

    QStringList m_allowedFunctions;
    std::array<std::unique_ptr<Evaluator>, 2> m_evaluators;
    PlotParametric::Form m_form = PlotParametric::Form::Pair;
    char m_angleUnit = 0;
};

#endif
