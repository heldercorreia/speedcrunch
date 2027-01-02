// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "core/session/userdefinitions.h"

#include "core/evaluator/evaluator.h"
#include "core/evaluator/expressionoperators.h"
#include "core/session/session.h"
#include "core/settings/settings.h"
#include "base/startupdiagnostics.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTextStream>

#include <utility>

namespace {

struct AssignmentTarget {
    QString identifier;
    bool isFunction = false;
    bool isUnit = false;
    bool valid = false;
};

void splitAssignmentDescription(QString& expression, QString& description)
{
    const qsizetype equalsPos = expression.indexOf(MathDsl::Equals);
    if (equalsPos < 0)
        return;

    int depth = 0;
    for (qsizetype i = equalsPos + 1; i < expression.size(); ++i) {
        const QChar ch = expression.at(i);
        if (ch == MathDsl::GroupStart) {
            ++depth;
        } else if (ch == MathDsl::GroupEnd && depth > 0) {
            --depth;
        } else if (ch == MathDsl::CommentSep && depth == 0) {
            description = expression.mid(i + 1).trimmed();
            expression = expression.left(i).trimmed();
            return;
        }
    }
}

AssignmentTarget assignmentTargetFromExpression(const Evaluator& evaluator, const QString& expression)
{
    AssignmentTarget target;
    const Tokens tokens = evaluator.scan(expression);

    if (!tokens.valid())
        return target;

    if (tokens.count() > 2
        && tokens.at(0).isIdentifier()
        && tokens.at(1).asOperator() == Token::Assignment)
    {
        target.identifier = tokens.at(0).text();
        target.valid = true;
        return target;
    }

    if (tokens.count() > 4
        && tokens.at(0).asOperator() == Token::AssociationStart
        && tokens.at(0).text() == QString(MathDsl::UnitStart)
        && tokens.at(1).isUnitIdentifier()
        && tokens.at(2).asOperator() == Token::AssociationEnd
        && tokens.at(2).text() == QString(MathDsl::UnitEnd)
        && tokens.at(3).asOperator() == Token::Assignment)
    {
        target.identifier = tokens.at(1).text();
        target.isUnit = true;
        target.valid = true;
        return target;
    }

    if (tokens.count() > 2
        && tokens.at(0).isIdentifier()
        && tokens.at(1).asOperator() == Token::AssociationStart
        && tokens.at(1).text() == QString(MathDsl::GroupStart))
    {
        bool assignFunc = false;
        int t = 0;

        if (tokens.count() > 4
            && tokens.at(2).asOperator() == Token::AssociationEnd
            && tokens.at(2).text() == QString(MathDsl::GroupEnd))
        {
            t = 3;
            if (tokens.at(3).asOperator() == Token::Assignment)
                assignFunc = true;
        } else {
            for (t = 2; t + 1 < tokens.count(); t += 2) {
                if (!tokens.at(t).isIdentifier())
                    break;

                if (tokens.at(t + 1).asOperator() == Token::AssociationEnd
                    && tokens.at(t + 1).text() == QString(MathDsl::GroupEnd)) {
                    t += 2;
                    if (t < tokens.count()
                        && tokens.at(t).asOperator() == Token::Assignment)
                    {
                        assignFunc = true;
                    }
                    break;
                } else if (tokens.at(t + 1).asOperator() != Token::ListSeparator) {
                    break;
                }
            }
        }

        if (assignFunc) {
            target.identifier = tokens.at(0).text();
            target.isFunction = true;
            target.valid = true;
        }
    }

    return target;
}

QString globalDescription(const QString& description, const QString& fallback, const QString& tag)
{
    const QString text = description.isEmpty() ? fallback : description;
    if (text.isEmpty())
        return tag;
    if (text.contains(tag))
        return text;
    return text + QLatin1Char(' ') + UnicodeChars::MiddleDot + QLatin1Char(' ') + tag;
}

UserDefinitions::ImportResult importDefinitions(Evaluator& evaluator, const QString& text,
                                                bool overwriteExisting)
{
    const QString globalVariableTag = QCoreApplication::translate("MainWindow", "Global User Variable");
    const QString globalFunctionTag = QCoreApplication::translate("MainWindow", "Global User Function");
    const QString globalUnitTag = QCoreApplication::translate("MainWindow", "Global User Unit");
    UserDefinitions::ImportResult result;

    evaluator.initializeBuiltInVariables();
    evaluator.setAllowGlobalUserDefinitionsOverride(true);
    const auto restoreOverride = qScopeGuard([&]() {
        evaluator.setAllowGlobalUserDefinitionsOverride(false);
    });

    const QList<Variable> existingVariables = evaluator.getUserDefinedVariables();
    for (const Variable& variable : existingVariables) {
        if (variable.description().contains(globalVariableTag))
            evaluator.unsetVariable(variable.identifier());
    }

    const QList<UserFunction> existingFunctions = evaluator.getUserFunctions();
    for (const UserFunction& function : existingFunctions) {
        if (function.description().contains(globalFunctionTag))
            evaluator.unsetUserFunction(function.name());
    }

    const QList<UserUnit> existingUnits = evaluator.getUserUnits();
    for (const UserUnit& unit : existingUnits) {
        if (unit.description().contains(globalUnitTag))
            evaluator.unsetUserUnit(unit.name());
    }

    evaluator.clearGlobalUserDefinitionRegistry();

    QString inputText = text;
    QTextStream stream(&inputText, QIODevice::ReadOnly);
    int lineNumber = 0;
    while (!stream.atEnd()) {
        const QString rawLine = stream.readLine();
        ++lineNumber;
        const QString normalizedExpression =
            ExpressionOperators::normalizeExpressionOperators(rawLine).trimmed();
        if (normalizedExpression.isEmpty())
            continue;

        QString expression = evaluator.autoFix(normalizedExpression);
        if (expression.isEmpty() || Evaluator::isCommentOnlyExpression(expression))
            continue;
        QString explicitDescription;
        splitAssignmentDescription(expression, explicitDescription);

        const AssignmentTarget target = assignmentTargetFromExpression(evaluator, expression);
        if (!target.valid) {
            result.ignoredLineNumbers.append(lineNumber);
            continue;
        }

        const bool hasExistingVariable = evaluator.hasVariable(target.identifier);
        const bool hasExistingUserVariable =
            hasExistingVariable && !evaluator.isBuiltInVariable(target.identifier);
        const bool hasExistingUserFunction =
            evaluator.hasUserFunction(target.identifier);
        bool hasExistingUserUnit =
            evaluator.hasUserUnit(target.identifier);
        if (hasExistingUserUnit) {
            const UserUnit* existingUnit = evaluator.getUserUnit(target.identifier);
            if (!existingUnit || existingUnit->value().isZero()) {
                evaluator.unsetUserUnit(target.identifier);
                hasExistingUserUnit = false;
            }
        }

        if (!overwriteExisting && (hasExistingVariable || hasExistingUserFunction || hasExistingUserUnit)) {
            result.ignoredLineNumbers.append(lineNumber);
            continue;
        }

        Variable previousVariable;
        UserFunction previousFunction;
        UserUnit previousUnit;
        if (hasExistingUserVariable)
            previousVariable = evaluator.getVariable(target.identifier);
        if (hasExistingUserFunction)
            previousFunction = *evaluator.symbolContext().functions().get(target.identifier);
        if (hasExistingUserUnit && evaluator.getUserUnit(target.identifier))
            previousUnit = *evaluator.getUserUnit(target.identifier);

        if (overwriteExisting) {
            if (target.isFunction && hasExistingUserVariable) {
                evaluator.unsetVariable(target.identifier);
            }
            if (target.isFunction && hasExistingUserFunction) {
                evaluator.unsetUserFunction(target.identifier);
            } else if (!target.isFunction && !target.isUnit && hasExistingUserFunction) {
                evaluator.unsetUserFunction(target.identifier);
            } else if (!target.isFunction && !target.isUnit && hasExistingUserVariable) {
                evaluator.unsetVariable(target.identifier);
            } else if (target.isUnit) {
                if (hasExistingUserVariable)
                    evaluator.unsetVariable(target.identifier);
                if (hasExistingUserFunction)
                    evaluator.unsetUserFunction(target.identifier);
                if (hasExistingUserUnit)
                    evaluator.unsetUserUnit(target.identifier);
            }
        }

        evaluator.setExpression(expression);
        evaluator.setAllowGlobalUserDefinitionsOverride(true);
        evaluator.eval();

        bool importSucceeded = false;
        if (evaluator.error().isEmpty()) {
            if (target.isFunction) {
                importSucceeded = evaluator.hasUserFunction(target.identifier);
            } else if (target.isUnit) {
                importSucceeded = evaluator.hasUserUnit(target.identifier);
            } else if (evaluator.hasVariable(target.identifier)
                       && !evaluator.isBuiltInVariable(target.identifier))
            {
                const Variable importedVariable = evaluator.getVariable(target.identifier);
                importSucceeded = !importedVariable.value().isNan();
            }
        }

        if (!importSucceeded) {
            if (target.isFunction) {
                if (evaluator.hasUserFunction(target.identifier))
                    evaluator.unsetUserFunction(target.identifier);
            } else if (target.isUnit) {
                if (evaluator.hasUserUnit(target.identifier))
                    evaluator.unsetUserUnit(target.identifier);
            } else if (evaluator.hasVariable(target.identifier)
                       && !evaluator.isBuiltInVariable(target.identifier))
            {
                evaluator.unsetVariable(target.identifier);
            }

            if (hasExistingUserVariable) {
                evaluator.setVariable(
                    previousVariable.identifier(),
                    previousVariable.value(),
                    previousVariable.type(),
                    previousVariable.description(),
                    previousVariable.formattedValue());
            }
            if (hasExistingUserFunction)
                evaluator.setUserFunction(previousFunction);
            if (hasExistingUserUnit)
                evaluator.setUserUnit(previousUnit);

            result.ignoredLineNumbers.append(lineNumber);
            continue;
        }

        if (target.isFunction) {
            UserFunction function = *evaluator.symbolContext().functions().get(target.identifier);
            function.setDescription(globalDescription(explicitDescription, function.description(), globalFunctionTag));
            evaluator.setUserFunction(function);
            evaluator.registerGlobalUserFunction(target.identifier);
        } else if (target.isUnit) {
            UserUnit unit = *evaluator.getUserUnit(target.identifier);
            unit.setDescription(globalDescription(explicitDescription, unit.description(), globalUnitTag));
            evaluator.setUserUnit(unit);
            evaluator.registerGlobalUserUnit(target.identifier);
        } else {
            const Variable variable = evaluator.getVariable(target.identifier);
            const QString description = globalDescription(explicitDescription, variable.description(), globalVariableTag);
            evaluator.setVariable(variable.identifier(), variable.value(), variable.type(),
                                  description, variable.formattedValue());
            evaluator.registerGlobalUserVariable(target.identifier);
        }

        if (target.isFunction)
            ++result.functions;
        else if (target.isUnit)
            ++result.units;
        else
            ++result.variables;
    }

    return result;
}

} // namespace

UserDefinitions::ImportResult UserDefinitions::importInto(Session& session, const QString& text,
                                                         bool overwriteExisting, ImportMode mode)
{
    Evaluator& evaluator = *session.evaluator();
    if (mode == ImportMode::Apply)
        return importDefinitions(evaluator, text, overwriteExisting);

    Evaluator preview;
    preview.copySymbolContextFrom(evaluator);
    // The preview has its own symbols but still uses the shared registry.
    GlobalSymbols& globals = evaluator.symbolContext().globals();
    auto savedNames = globals.userDefinitionNames();
    const auto restoreGlobals = qScopeGuard([&]() {
        globals.restoreUserDefinitionNames(std::move(savedNames));
    });
    return importDefinitions(preview, text, overwriteExisting);
}


QString UserDefinitions::filePath()
{
    return Settings::getDataPath() + QStringLiteral("/definitions.json");
}

void UserDefinitions::loadInto(Settings* settings)
{
    StartupDiagnostics::Scope timing("Load global definitions");
    if (!settings)
        return;

    settings->startupUserDefinitions.clear();

    QFile file(filePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return;

    const QJsonObject json = doc.object();
    QStringList definitionLines;
    const QJsonValue startupDefinitionsValue = json.value(
        QLatin1String(UserDefinitions::kStartupDefinitionsJsonKey));
    if (startupDefinitionsValue.isArray()) {
        const QJsonArray definitionsArray = startupDefinitionsValue.toArray();
        for (const QJsonValue& value : definitionsArray) {
            if (value.isString())
                definitionLines.append(value.toString());
        }
    } else if (startupDefinitionsValue.isString()) {
        // Accept legacy string format if present.
        definitionLines = startupDefinitionsValue.toString().split(QLatin1Char('\n'));
    }
    settings->startupUserDefinitions = definitionLines.join(QLatin1Char('\n'));
}

bool UserDefinitions::saveFrom(const Settings* settings)
{
    if (!settings)
        return false;

    const QString path = filePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;

    QJsonObject json;
    QJsonArray definitionsArray;
    const QStringList definitionLines = settings->startupUserDefinitions.split(QLatin1Char('\n'));
    for (const QString& line : definitionLines) {
        if (!line.trimmed().isEmpty())
            definitionsArray.append(line);
    }
    json[QLatin1String(UserDefinitions::kStartupDefinitionsJsonKey)] = definitionsArray;
    const QByteArray data = QJsonDocument(json).toJson(QJsonDocument::Indented);
    return file.write(data) == data.size() && file.commit();
}
