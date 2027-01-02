// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

// The del(...) statement deletes user functions, variables and units.
// Its arguments are names, not values, so it never reaches the compiler.

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "math/units/units.h"

#include <algorithm>

namespace {

bool isDeleteName(const Token& token)
{
    return token.isIdentifier()
        && token.text().compare(MathDsl::DeleteStatement, Qt::CaseInsensitive) == 0;
}

bool isGroupStart(const Token& token)
{
    return token.asOperator() == Token::AssociationStart
        && token.text() == QString(MathDsl::GroupStart);
}

bool isGroupEnd(const Token& token)
{
    return token.asOperator() == Token::AssociationEnd
        && token.text() == QString(MathDsl::GroupEnd);
}

bool isUnitStart(const Token& token)
{
    return token.asOperator() == Token::AssociationStart
        && token.text() == QString(MathDsl::UnitStart);
}

bool isUnitEnd(const Token& token)
{
    return token.asOperator() == Token::AssociationEnd
        && token.text() == QString(MathDsl::UnitEnd);
}

} // namespace

bool Evaluator::isDeleteStatement(const Tokens& tokens)
{
    // "del = 1" is left to the assignment rules, which reject the name.
    return !tokens.isEmpty() && isDeleteName(tokens.at(0))
        && (tokens.size() < 2 || tokens.at(1).asOperator() != Token::Assignment);
}

bool Evaluator::containsDeleteCall(const Tokens& tokens)
{
    return std::any_of(tokens.cbegin(), tokens.cend(), isDeleteName);
}

bool Evaluator::isUserDefinitionDelete() const
{
    return m_deleteStatement;
}

// Reads del(name; name; ...), del name name ... or del name; name; ... and
// checks that every name can be deleted. Nothing changes until
// applyDeleteStatement() runs, so the live result can show the same errors
// as a real evaluation.
void Evaluator::compileDeleteStatement(const Tokens& tokens, const QString& trailingComment)
{
    m_deleteStatement = true;
    m_deleteTargets.clear();
    m_valid = false;
    m_constants.clear();
    m_codes.clear();
    m_identifiers.clear();
    // Deleting depends on the current symbols, so never reuse this result.
    m_dirty = true;

    if (!m_allowedFunctions.isEmpty() && !m_allowedFunctions.contains(MathDsl::DeleteStatement)) {
        m_error = {EvaluationError::Kind::UnavailableFunction,
                   tr("Function %1 is unavailable in this expression.").arg(MathDsl::DeleteStatement)};
        return;
    }

    const auto usageError = [this]() {
        m_error = tr("usage: del(name<sub>1</sub>; name<sub>2</sub>; ...)");
    };

    if (tokens.size() < 2) {
        usageError();
        return;
    }
    // The parentheses are optional, as in "del x y" or "del x; y".
    const bool parenthesized = isGroupStart(tokens.at(1));

    struct Argument {
        QString name;
        enum class Form { Bare, Variable, Unit } form;
    };
    QVector<Argument> arguments;
    int i = parenthesized ? 2 : 1;
    bool closed = false;
    while (i < tokens.size()) {
        const Token& token = tokens.at(i);
        if (parenthesized && isGroupEnd(token) && arguments.isEmpty()) {
            m_error = tr("del needs at least one name");
            return;
        }
        if (token.isIdentifier() || token.type() == Token::stxVariableIdentifier) {
            // An explicit variable token keeps its @ prefix.
            if (token.isIdentifier())
                arguments.append({token.text(), Argument::Form::Bare});
            else
                arguments.append({token.text().mid(1), Argument::Form::Variable});
            ++i;
        } else if (isUnitStart(token) && i + 2 < tokens.size()
                   && tokens.at(i + 1).isUnitIdentifier() && isUnitEnd(tokens.at(i + 2))) {
            arguments.append({tokens.at(i + 1).text(), Argument::Form::Unit});
            i += 3;
        } else {
            m_error = tr("del accepts only names of user functions, variables and units");
            return;
        }

        if (i >= tokens.size())
            break;
        if (parenthesized && isGroupEnd(tokens.at(i))) {
            closed = true;
            ++i;
            break;
        }
        if (tokens.at(i).asOperator() != Token::ListSeparator) {
            // Without parentheses, spaces can separate the names too.
            if (!parenthesized)
                continue;
            m_error = tr("del accepts only names of user functions, variables and units");
            return;
        }
        ++i;
    }

    if (parenthesized && !closed) {
        usageError();
        return;
    }
    if (!parenthesized && tokens.last().asOperator() == Token::ListSeparator) {
        m_error = tr("del accepts only names of user functions, variables and units");
        return;
    }
    if (i < tokens.size()) {
        m_error = tr("del must be used on its own");
        return;
    }

    const auto globalError = [this](const QString& name) {
        m_error = tr("%1 is a global user definition and cannot be deleted in this session.")
                      .arg(name);
    };
    const auto builtInError = [this](const QString& name) {
        m_error = tr("%1 is built in and cannot be deleted").arg(name);
    };

    QStringList interpretedArguments;
    for (const Argument& argument : std::as_const(arguments)) {
        const QString& name = argument.name;
        DeleteTarget::Kind kind;
        if (argument.form == Argument::Form::Unit) {
            if (!hasUserUnit(name)) {
                if (Units::isBuiltInUnitIdentifier(name))
                    builtInError(name);
                else
                    m_error = tr("%1 is not a user unit").arg(name);
                return;
            }
            kind = DeleteTarget::Kind::Unit;
        } else if (argument.form == Argument::Form::Bare && hasUserFunction(name)) {
            kind = DeleteTarget::Kind::Function;
        } else if (argument.form == Argument::Form::Bare && hasUserUnit(name)) {
            // A bare unit name is enough, unless a user variable has it too.
            if (hasVariable(name) && getVariable(name).type() != Variable::BuiltIn) {
                m_error = tr("%1 is both a user variable and a user unit, "
                             "use @%1 or [%1]").arg(name);
                return;
            }
            kind = DeleteTarget::Kind::Unit;
        } else if (hasVariable(name)) {
            if (getVariable(name).type() == Variable::BuiltIn) {
                builtInError(name);
                return;
            }
            kind = DeleteTarget::Kind::Variable;
        } else if (argument.form == Argument::Form::Bare
                   && (isBuiltInVariable(name) || Units::isBuiltInUnitIdentifier(name))) {
            builtInError(name);
            return;
        } else {
            m_error = argument.form == Argument::Form::Variable
                ? tr("%1 is not a user variable").arg(name)
                : tr("%1 is not a user function, variable or unit").arg(name);
            return;
        }

        if (!m_allowGlobalUserDefinitionsOverride
            && ((kind == DeleteTarget::Kind::Function && isGlobalUserFunction(name))
                || (kind == DeleteTarget::Kind::Variable && isGlobalUserVariable(name))
                || (kind == DeleteTarget::Kind::Unit && isGlobalUserUnit(name)))) {
            globalError(name);
            return;
        }

        m_deleteTargets.append({name, kind});
        switch (argument.form) {
        case Argument::Form::Bare:
            interpretedArguments.append(name);
            break;
        case Argument::Form::Variable:
            interpretedArguments.append(QString(MathDsl::VariablePrefix) + name);
            break;
        case Argument::Form::Unit:
            interpretedArguments.append(MathDsl::UnitStart + name + MathDsl::UnitEnd);
            break;
        }
    }

    m_valid = true;
    m_interpretedExpression = QStringLiteral("%1(%2)").arg(
        MathDsl::DeleteStatement, interpretedArguments.join(MathDsl::FunArgSep));
    if (!trailingComment.isEmpty())
        m_interpretedExpression += QStringLiteral(" ? ") + trailingComment;
    m_interpretedExpressionWithInfinityBounds = m_interpretedExpression;
}

void Evaluator::applyDeleteStatement()
{
    for (const DeleteTarget& target : std::as_const(m_deleteTargets)) {
        switch (target.kind) {
        case DeleteTarget::Kind::Function:
            unsetUserFunction(target.name);
            break;
        case DeleteTarget::Kind::Variable:
            unsetVariable(target.name);
            break;
        case DeleteTarget::Kind::Unit:
            unsetUserUnit(target.name);
            break;
        }
    }
}
