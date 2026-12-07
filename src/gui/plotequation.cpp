// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotequation.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"

#include <QVector>

#include <algorithm>

namespace {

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

}

PlotEquation PlotEquation::parse(const QString& text, const Evaluator& evaluator)
{
    PlotEquation equation;
    const QString source = text.section(MathDsl::CommentSep, 0, 0);
    // The relations, at their places in the text.
    struct Found {
        qsizetype at;
        qsizetype length;
        Relation relation;
    };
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
        } else if (ch == MathDsl::Equals) {
            relations.append({k, 1, Relation::Equal});
        } else if (ch == MathDsl::LessOrEqualOp) {
            relations.append({k, 1, Relation::LessOrEqual});
        } else if (ch == MathDsl::GreaterOrEqualOp) {
            relations.append({k, 1, Relation::GreaterOrEqual});
        }
    }
    if (relations.isEmpty()) {
        equation.function = text;
        return equation;
    }

    equation.kind = Kind::Implicit;
    qsizetype start = 0;
    for (const Found& found : std::as_const(relations)) {
        equation.operands.append(source.mid(start, found.at - start).trimmed());
        equation.relations.append(found.relation);
        start = found.at + found.length;
    }
    equation.operands.append(source.mid(start).trimmed());
    equation.relation = equation.relations.first();
    equation.left = equation.operands.at(0);
    equation.right = equation.operands.at(1);
    const bool missing = std::any_of(equation.operands.cbegin(), equation.operands.cend(),
                                     [](const QString& operand) { return operand.isEmpty(); });
    if (equation.chain() && equation.relations.contains(Relation::Equal)) {
        equation.error = Error::ChainedEquation;
    } else if (missing) {
        equation.error = Error::MissingSide;
    } else if (equation.relation != Relation::Equal) {
        // An inequality fills a region, so it never becomes a function.
    } else if (isY(equation.left, evaluator) && !usesY(equation.right, evaluator)) {
        equation.kind = Kind::Function;
        equation.function = equation.right;
    } else if (isY(equation.right, evaluator) && !usesY(equation.left, evaluator)) {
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
