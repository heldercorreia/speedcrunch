// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTRESTRICTIONRANGE_H
#define GUI_PLOTRESTRICTIONRANGE_H

#include "core/evaluator/evaluator.h"
#include "gui/plots/plotlogic.h"

#include <limits>

// Bounds the values of compiled predicate operands over an interval of t.
// A range can rule out a comparison state or show that it holds throughout.
// The calculator still decides point values and verifies boundary candidates.
class PlotRestrictionRange {
public:
    struct Range {
        double low = -std::numeric_limits<double>::infinity();
        double high = std::numeric_limits<double>::infinity();
        bool maybeUndefined = true;
        bool continuous = false;
        bool known = false;
        bool maybeComplex = false;

        bool empty() const { return low > high; }
        bool constant() const { return !maybeUndefined && low == high; }
        PlotLogic::Possibilities states() const;
    };

    explicit PlotRestrictionRange(char angleUnit);
    // Operand zero is the parameter. -1 denotes an instruction this analysis
    // cannot bound. A constant can be supplied directly by the calculator.
    int constant(const Quantity& value);
    int undefined();
    int compile(const Evaluator& evaluator);
    void evaluate(double first, double last);
    Range difference(int left, int right) const;
    // Candidates for a root of a simple comparison, including tangencies
    // at powers, absolute values and trig extrema.
    QVector<double> rootHints(int left, int right, double first, double last) const;
    // At most one zero of sin or cos against 0 or ±1 fits in this window.
    bool uniqueWaveRoot(int left, int right) const;
    QVector<HNumber> jumpHints(int operand, double first, double last) const;

private:
    enum class Op {
        Parameter, Constant, Add, Subtract, Multiply, Divide, Negate, Power,
        Abs, Sqrt, Cbrt, Exp, Ln, Log2, Log10, Sin, Cos, Tan, Asin, Acos, Atan,
        Floor, Ceil, Trunc, Round, RoundEven, Sign, Frac, Min, Max, Erf, Erfc
    };
    struct Affine {
        double slope;
        double offset;
    };
    struct Node {
        Op op;
        int left = -1;
        int right = -1;
        Range value = {};
        std::optional<Affine> line = {};
        std::optional<HNumber> exact = {};
    };

    int add(Op op, int left, int right = -1);
    int compile(const Evaluator& evaluator, const Evaluator::CompiledExpression& program,
                const QHash<QString, int>& arguments, int depth);
    int call(const Evaluator& evaluator, const QString& name, const QVector<int>& arguments, int depth);
    Range value(int index) const;
    Range apply(const Node& node) const;
    void appendHints(QVector<double>& hints, int expression, double target,
                     double first, double last, int depth = 0) const;
    bool appendAffine(QVector<double>& hints, Affine line, double target, double first, double last) const;
    HNumber linearAt(int expression, const HNumber& t) const;

    QVector<Node> m_nodes;
    QVector<Range> m_values;
    double m_toRadians;
    bool m_complex;
};

#endif
