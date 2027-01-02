// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotequation.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "gui/plots/plotpolar.h"

#include <QVector>

#include <algorithm>
#include <optional>

namespace {

using Relation = PlotEquation::Relation;
using Error = PlotEquation::Error;

const QString& yName()
{
    static const QString name = QStringLiteral("y");
    return name;
}

bool usesY(const QString& side, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(side);
    return std::any_of(tokens.cbegin(), tokens.cend(), [](const Token& token) {
        return token.isIdentifier() && token.text() == yName();
    });
}

bool isY(const QString& side, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(side);
    return tokens.size() == 1 && tokens.first().isIdentifier() && tokens.first().text() == yName();
}

// A relation at its place in the text.
struct Found {
    qsizetype at;
    qsizetype length;
    Relation relation;
    bool negated = false;
};

QVector<Found> findRelations(const QString& source, bool parameterCondition)
{
    QVector<Found> relations;
    for (qsizetype k = 0; k < source.size(); ++k) {
        const QChar ch = source.at(k);
        const QChar next = k + 1 < source.size() ? source.at(k + 1) : QChar();
        const bool orEqual = next == MathDsl::Equals;
        if (ch == MathDsl::LessThanOp || ch == MathDsl::GreaterThanOp) {
            // A shift, << or >>.
            if (next == ch) {
                ++k;
                continue;
            }
            // The arrow of a unit conversion, also with spaces in it.
            if (ch == MathDsl::GreaterThanOp) {
                const QString before = source.left(k).trimmed();
                if (before.endsWith(MathDsl::SubOpAl1) || before.endsWith(MathDsl::SubOp))
                    continue;
            }
            const bool less = ch == MathDsl::LessThanOp;
            relations.append({k, orEqual ? 2 : 1,
                              less ? (orEqual ? Relation::LessOrEqual : Relation::Less)
                                   : (orEqual ? Relation::GreaterOrEqual : Relation::Greater)});
            k += orEqual ? 1 : 0;
        } else if (parameterCondition && ch == MathDsl::FactorOp && orEqual) {
            relations.append({k++, 2, Relation::Equal, true});
        } else if (parameterCondition && ch == MathDsl::NotEqualOp) {
            relations.append({k, 1, Relation::Equal, true});
        } else if (ch == MathDsl::Equals) {
            relations.append({k, 1, Relation::Equal});
        } else if (ch == MathDsl::LessOrEqualOp) {
            relations.append({k, 1, Relation::LessOrEqual});
        } else if (ch == MathDsl::GreaterOrEqualOp) {
            relations.append({k, 1, Relation::GreaterOrEqual});
        }
    }
    return relations;
}

// Reads the conditions of a plot row and how they combine, from left to
// right, with an explicit stack instead of recursion, so that no depth of
// parentheses can exhaust the call stack.
class Parser {
public:
    Parser(const QString& source, PlotEquation& equation, bool parameterCondition = false)
        : m_source(source)
        , m_size(source.size())
        , m_equation(equation)
        , m_relations(findRelations(source, parameterCondition))
        , m_relationAt(source.size(), -1)
        , m_match(source.size(), -1)
        , m_hasRelation(source.size(), false)
        , m_parameterCondition(parameterCondition)
    {
        for (qsizetype k = 0; k < m_relations.size(); ++k)
            m_relationAt[m_relations.at(k).at] = int(k);
        matchParentheses();
    }

    bool hasRelations() const { return !m_relations.isEmpty(); }
    // Whether an operator joins or negates conditions anywhere in the text,
    // even inside other parentheses.
    bool hasOperators() const
    {
        for (qsizetype k = 0; k < m_size; ++k) {
            if (operatorAt(k))
                return true;
        }
        return false;
    }

    void run();

private:
    enum class Type { Open, Not, And, Xor, Or };
    struct Operator {
        Type type;
        qsizetype length;
    };

    static int precedence(Type type)
    {
        switch (type) {
        case Type::Not:
            return 4;
        case Type::And:
            return 3;
        case Type::Xor:
            return 2;
        case Type::Or:
            return 1;
        default:
            return 0;
        }
    }

    void matchParentheses();
    bool wordAt(qsizetype k, const QString& word) const;
    std::optional<Operator> operatorAt(qsizetype k) const;
    bool fail(Error error)
    {
        if (m_equation.error == Error::None)
            m_equation.error = error;
        return false;
    }
    // Splits a condition at its relations, adds its operands and
    // comparisons, and gives it a node.
    bool addAtom(qsizetype start, qsizetype end);
    void apply(Type type);

    const QString& m_source;
    const qsizetype m_size;
    PlotEquation& m_equation;
    const QVector<Found> m_relations;
    // The relation that starts at each place, or -1.
    QVector<int> m_relationAt;
    // The matching parenthesis of each one, -1 where a ) has none, and the
    // end of the text where a ( has none, as the evaluator closes it there.
    QVector<qsizetype> m_match;
    // Whether parentheses that start at a place hold a relation.
    QVector<bool> m_hasRelation;
    bool m_parameterCondition;
    // The nodes waiting for an operator, and the operators and open
    // parentheses waiting for their operands.
    QVector<int> m_operands;
    QVector<Type> m_operators;
    // How many conditions the text has.
    int m_atoms = 0;
};

void Parser::matchParentheses()
{
    QVector<qsizetype> open;
    for (qsizetype k = 0; k < m_size; ++k) {
        const QChar ch = m_source.at(k);
        if (ch == MathDsl::GroupStart) {
            open.append(k);
            m_match[k] = m_size;
        } else if (ch == MathDsl::GroupEnd && !open.isEmpty()) {
            const qsizetype start = open.takeLast();
            m_match[start] = k;
            m_match[k] = start;
            if (m_hasRelation.at(start) && !open.isEmpty())
                m_hasRelation[open.constLast()] = true;
        } else if (m_relationAt.at(k) >= 0 && !open.isEmpty()) {
            m_hasRelation[open.constLast()] = true;
        }
    }
    // Parentheses closed at the end of the text.
    for (qsizetype k = open.size() - 1; k > 0; --k) {
        if (m_hasRelation.at(open.at(k)))
            m_hasRelation[open.at(k - 1)] = true;
    }
}

bool Parser::wordAt(qsizetype k, const QString& word) const
{
    const qsizetype end = k + word.size();
    return end <= m_size && QStringView(m_source).sliced(k, word.size()) == word
        && (k == 0 || !Evaluator::isIdentifierContinueChar(m_source.at(k - 1)))
        && (end == m_size || !Evaluator::isIdentifierContinueChar(m_source.at(end)));
}

std::optional<Parser::Operator> Parser::operatorAt(qsizetype k) const
{
    const QChar ch = m_source.at(k);
    if (ch == MathDsl::AndOp)
        return Operator{Type::And, 1};
    if (ch == MathDsl::OrOp)
        return Operator{Type::Or, 1};
    if (ch == MathDsl::XorOp)
        return Operator{Type::Xor, 1};
    if (ch == MathDsl::NotOp)
        return Operator{Type::Not, 1};
    const std::pair<const QString*, Type> words[] = {{&MathDsl::AndWord, Type::And},
                                                     {&MathDsl::OrWord, Type::Or},
                                                     {&MathDsl::XorWord, Type::Xor},
                                                     {&MathDsl::NotWord, Type::Not}};
    // The bitwise functions of these names are not available in plots, so
    // the words are always operators there.
    for (const auto& [word, type] : words) {
        if (wordAt(k, *word))
            return Operator{type, word->size()};
    }
    return std::nullopt;
}

bool Parser::addAtom(qsizetype start, qsizetype end)
{
    // The relations of the condition, outside any parentheses in it.
    QVector<Found> found;
    int depth = 0;
    for (qsizetype k = start; k < end; ++k) {
        const QChar ch = m_source.at(k);
        if (ch == MathDsl::GroupStart) {
            ++depth;
        } else if (ch == MathDsl::GroupEnd) {
            depth = qMax(0, depth - 1);
        } else if (m_relationAt.at(k) >= 0) {
            if (depth > 0)
                return fail(Error::RelationInExpression);
            found.append(m_relations.at(m_relationAt.at(k)));
        }
    }
    if (found.isEmpty())
        return fail(Error::NotACondition);
    const int first = int(m_equation.operands.size());
    QVector<Relation> relations;
    qsizetype from = start;
    for (const Found& relation : std::as_const(found)) {
        m_equation.operands.append(m_source.mid(from, relation.at - from).trimmed());
        relations.append(relation.relation);
        from = relation.at + relation.length;
    }
    m_equation.operands.append(m_source.mid(from, end - from).trimmed());
    m_equation.relations.append(relations);
    if (!m_parameterCondition && relations.size() > 1 && relations.contains(Relation::Equal))
        return fail(Error::ChainedEquation);
    for (qsizetype k = first; k < m_equation.operands.size(); ++k) {
        if (m_equation.operands.at(k).isEmpty())
            return fail(Error::MissingSide);
    }
    // A chain holds where each comparison holds.
    PlotLogic& logic = m_equation.logic;
    int node = -1;
    for (qsizetype k = 0; k < relations.size(); ++k) {
        const int comparison = int(m_equation.comparisons.size());
        m_equation.comparisons.append({first + int(k), first + int(k) + 1, relations.at(k)});
        logic.relations.append(PlotEquation::logicRelation(relations.at(k)));
        logic.nodes.append({PlotLogic::Op::Comparison, comparison, -1});
        if (found.at(k).negated)
            logic.nodes.append({PlotLogic::Op::Not, int(logic.nodes.size() - 1), -1});
        if (node >= 0)
            logic.nodes.append({PlotLogic::Op::And, node, int(logic.nodes.size() - 1)});
        node = int(logic.nodes.size() - 1);
    }
    m_operands.append(node);
    ++m_atoms;
    return true;
}

void Parser::apply(Type type)
{
    PlotLogic& logic = m_equation.logic;
    const int second = m_operands.takeLast();
    if (type == Type::Not) {
        logic.nodes.append({PlotLogic::Op::Not, second, -1});
    } else {
        const int first = m_operands.takeLast();
        const PlotLogic::Op op = type == Type::And ? PlotLogic::Op::And
            : type == Type::Xor                    ? PlotLogic::Op::Xor
                                                   : PlotLogic::Op::Or;
        logic.nodes.append({op, first, second});
    }
    m_operands.append(int(logic.nodes.size() - 1));
}

void Parser::run()
{
    qsizetype k = 0;
    bool expectCondition = true;
    int open = 0;
    bool operators = false;
    while (true) {
        while (k < m_size && m_source.at(k).isSpace())
            ++k;
        if (k >= m_size) {
            if (expectCondition) {
                fail(Error::MissingCondition);
                return;
            }
            break;
        }
        const QChar ch = m_source.at(k);
        const std::optional<Operator> op = operatorAt(k);
        if (expectCondition) {
            if (op) {
                if (op->type != Type::Not) {
                    fail(Error::MissingCondition);
                    return;
                }
                m_operators.append(Type::Not);
                operators = true;
                k += op->length;
                continue;
            }
            if (ch == MathDsl::GroupStart && m_hasRelation.at(k)) {
                m_operators.append(Type::Open);
                ++open;
                ++k;
                continue;
            }
            if (ch == MathDsl::GroupEnd) {
                fail(Error::MissingCondition);
                return;
            }
            // A condition runs up to an operator or the ) of its group,
            // outside any parentheses of its own.
            const qsizetype start = k;
            int depth = 0;
            while (k < m_size) {
                const QChar c = m_source.at(k);
                if (depth == 0 && ((c == MathDsl::GroupEnd && m_match.at(k) >= 0) || operatorAt(k)))
                    break;
                if (c == MathDsl::GroupStart)
                    ++depth;
                else if (c == MathDsl::GroupEnd && depth > 0)
                    --depth;
                ++k;
            }
            if (!addAtom(start, k))
                return;
            expectCondition = false;
            continue;
        }
        if (ch == MathDsl::GroupEnd) {
            if (open == 0 || m_match.at(k) < 0) {
                fail(Error::UnmatchedParenthesis);
                return;
            }
            while (m_operators.constLast() != Type::Open)
                apply(m_operators.takeLast());
            m_operators.removeLast();
            --open;
            ++k;
            continue;
        }
        if (!op || op->type == Type::Not) {
            fail(Error::MissingOperator);
            return;
        }
        while (!m_operators.isEmpty() && m_operators.constLast() != Type::Open
               && precedence(m_operators.constLast()) >= precedence(op->type)) {
            apply(m_operators.takeLast());
        }
        m_operators.append(op->type);
        operators = true;
        expectCondition = true;
        k += op->length;
    }
    // Groups still open close at the end of the text.
    while (!m_operators.isEmpty()) {
        const Type type = m_operators.takeLast();
        if (type != Type::Open)
            apply(type);
    }
    // One condition, also in parentheses, is a relation or a chain.
    if (!m_parameterCondition && !operators && m_atoms == 1)
        m_equation.logic = {};
}

}

PlotEquation PlotEquation::parameterCondition(const QString& text)
{
    PlotEquation result;
    result.kind = Kind::Implicit;
    Parser parser(text, result, true);
    parser.run();
    return result;
}

PlotLogic::Relation PlotEquation::logicRelation(Relation relation)
{
    switch (relation) {
    case Relation::Less:
    case Relation::Greater:
        return PlotLogic::Relation::Less;
    case Relation::LessOrEqual:
    case Relation::GreaterOrEqual:
        return PlotLogic::Relation::LessOrEqual;
    case Relation::Equal:
        return PlotLogic::Relation::Equal;
    }
    return PlotLogic::Relation::Equal;
}

PlotEquation PlotEquation::parse(const QString& text, const Evaluator& evaluator, bool legacyPolarGlobals)
{
    PlotEquation equation;
    const QString source = text.section(MathDsl::CommentSep, 0, 0);
    if (std::optional<PlotParametric> curve = PlotParametric::parse(source, evaluator)) {
        equation.kind = Kind::Parametric;
        equation.parametric = std::move(*curve);
        return equation;
    }
    Parser parser(source, equation);
    if (PlotPolar::startsCurve(source)) {
        if (auto curve = PlotPolar::parse(source, evaluator, parser.hasOperators())) {
            equation.kind = Kind::Polar;
            equation.parametric = std::move(*curve);
            return equation;
        }
    }
    if (!parser.hasRelations() && !parser.hasOperators()) {
        equation.function = text;
        return equation;
    }

    equation.kind = Kind::Implicit;
    parser.run();
    if (!equation.relations.isEmpty()) {
        equation.relation = equation.relations.first();
        equation.left = equation.operands.at(0);
        equation.right = equation.operands.at(1);
    }
    if (equation.hasLogic() || equation.inequality()) {
        bool cartesian = false;
        bool polar = false;
        bool missingGlobal = false;
        for (const QString& operand : std::as_const(equation.operands)) {
            for (const Token& token : evaluator.scan(operand)) {
                if (!token.isIdentifier() && !token.isBareUnitIdentifier())
                    continue;
                const QString name = token.text();
                if (name == QLatin1String("x") || name == yName()) {
                    cartesian = true;
                } else if (PlotPolar::isCoordinateName(name)) {
                    polar = true;
                    missingGlobal |= !evaluator.hasVariable(name);
                }
            }
        }
        // A predicate in x or y can still use global constants. A predicate
        // with only bare polar coordinates binds them locally.
        if (polar && !cartesian && !legacyPolarGlobals)
            equation.kind = Kind::PolarRegion;
        else if (polar && cartesian && missingGlobal && equation.error == Error::None)
            equation.error = Error::MixedCoordinates;
    } else if (equation.error == Error::None && isY(equation.left, evaluator) && !usesY(equation.right, evaluator)) {
        equation.kind = Kind::Function;
        equation.function = equation.right;
    } else if (equation.error == Error::None && isY(equation.right, evaluator) && !usesY(equation.left, evaluator)) {
        equation.kind = Kind::Function;
        equation.function = equation.left;
    }
    return equation;
}

QString PlotEquation::difference(const QString& left, const QString& right)
{
    // Keep each side whole, so that "x = 1 - y" gives x - (1 - y).
    return MathDsl::GroupStart + left + MathDsl::GroupEnd + MathDsl::SubOp
        + MathDsl::GroupStart + right + MathDsl::GroupEnd;
}

bool PlotEquation::invalidEvaluation(const Evaluator& evaluator)
{
    using Kind = EvaluationError::Kind;
    const Kind kind = evaluator.evaluationError().kind();
    return kind != Kind::None && (kind == Kind::UnknownName || kind == Kind::WrongArgumentCount
                                  || evaluator.interpretedExpression().isEmpty());
}
