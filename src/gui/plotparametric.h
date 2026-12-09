// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPARAMETRIC_H
#define GUI_PLOTPARAMETRIC_H

#include <QDeadlineTimer>
#include <QString>
#include <QStringList>

#include <array>
#include <memory>
#include <optional>

class Evaluator;

// A parametric curve: a pair of coordinates in the parameter t, with an
// optional interval for t after a semicolon.
//
//     (cos(t); sin(t))
//     (t*cos(t); t*sin(t)); 0 <= t <= 6*pi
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
struct PlotParametric {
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

    Error error = Error::None;
    QString x;
    QString y;
    // Whether the text gives an interval for t.
    bool explicitDomain = false;
    // The bounds as written, the lower one first, also for > and >=.
    QString lower;
    QString upper;
    bool lowerIncluded = true;
    bool upperIncluded = true;

    static const QString& parameterName();
    // Reads text without its comment. Returns nothing for text that is not a
    // curve.
    static std::optional<PlotParametric> parse(const QString& source, const Evaluator& evaluator);
    // One full turn of the angle unit, from 0, with both ends included.
    static Domain fullTurn(char angleUnit);
    // The interval of fullTurn() as it is written, such as 0 ≤ t ≤ 2π.
    static QString fullTurnText(char angleUnit);
    // The interval for t: its bounds evaluated by the evaluator, in the
    // context of the caller, or the full turn without an interval.
    DomainResult domain(Evaluator& evaluator, char angleUnit) const;
};

// Evaluates both coordinates of a curve for a value of t. Each coordinate has
// its own evaluator, which keeps its compiled expression. The evaluators copy
// the symbols of the plot and set t there, so t hides a variable of the same
// name and never changes the variables of a session or of the global user
// definitions.
class PlotParametricCurve {
public:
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

    // Takes the coordinates of a curve, with the symbols of the evaluator.
    void setUp(const PlotParametric& curve, const Evaluator& evaluator);
    // Evaluates both coordinates in the working precision of the caller.
    // Returns nothing if an evaluator stopped at the deadline.
    std::optional<Sample> evaluate(double t, QDeadlineTimer deadline);

private:
    QStringList m_allowedFunctions;
    std::array<std::unique_ptr<Evaluator>, 2> m_evaluators;
};

#endif
