// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"

#include <QBitArray>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace {

bool isInAlias(const Token& token)
{
    return token.isIdentifier()
        && token.text().compare(MathDsl::TransOpAl1, Qt::CaseInsensitive) == 0;
}

bool canEndOperand(const Token& token)
{
    return token.isOperand() || token.asOperator() == Token::AssociationEnd
        || token.asOperator() == Token::Factorial || token.asOperator() == Token::Percent;
}

bool canStartTarget(const Token& token)
{
    return token.isOperand()
        || (token.asOperator() == Token::AssociationStart
            && token.text() != QString(MathDsl::ListStart));
}

bool canTakeBareSuffix(const Token& token)
{
    return token.isNumber() || token.text() == QString(MathDsl::GroupEnd);
}

bool hasSpaceBefore(const Token& token, QStringView source)
{
    const int start = token.pos() + token.size() - token.text().size();
    return start > 0 && source.at(start - 1).isSpace();
}

int groupEnd(const Tokens& tokens, int start, QChar open, QChar close)
{
    const QString openText(open), closeText(close);
    int depth = 1;
    for (int i = start + 1; i < tokens.size(); ++i) {
        const QString text = tokens.at(i).text();
        if (text == openText)
            ++depth;
        else if (text == closeText && --depth == 0)
            return i + 1;
    }
    return start;
}

int unitPowerEnd(const Tokens& tokens, int end)
{
    while (end + 1 < tokens.size()
           && tokens.at(end).asOperator() == Token::Exponentiation) {
        int exponent = end + 1;
        const auto sign = tokens.at(exponent).asOperator();
        if (sign == Token::Addition || sign == Token::Subtraction)
            ++exponent;
        if (exponent >= tokens.size())
            break;
        if (tokens.at(exponent).text() == QString(MathDsl::GroupStart)) {
            const int close = groupEnd(tokens, exponent, MathDsl::GroupStart, MathDsl::GroupEnd);
            if (close == exponent)
                break;
            end = close;
        } else if (tokens.at(exponent).isNumber() || tokens.at(exponent).isExplicitVariable()) {
            end = exponent + 1;
        } else {
            break;
        }
    }
    return end;
}

class UnitSuffixReader
{
public:
    UnitSuffixReader(const Tokens& tokens, QStringView source, std::function<bool(int)> isUnitName)
        : m_tokens(tokens), m_source(source), m_isUnitName(std::move(isUnitName))
    {}

    int readProduct(int start, Tokens& result, int depth = 0) const
    {
        int end = readFactor(start, result, depth, depth > 0);
        if (end == start)
            return start;

        while (end < m_tokens.size()) {
            const Token& separator = m_tokens.at(end);
            const auto operation = separator.asOperator();
            const bool explicitProduct = operation == Token::Multiplication || operation == Token::Division;
            if (!explicitProduct && !hasSpaceBefore(separator, m_source))
                break;
            const int factorStart = end + (explicitProduct ? 1 : 0);
            Tokens factor;
            const int factorEnd = readFactor(factorStart, factor, depth, explicitProduct || depth > 0);
            if (factorEnd == factorStart)
                break;
            result.append(explicitProduct
                ? separator : Token(Token::stxOperator, QString(MathDsl::MulOpAl1), separator.pos(), 0));
            result += factor;
            end = factorEnd;
        }
        return end;
    }

private:
    int readFactor(int start, Tokens& result, int depth, bool acceptsBracket) const
    {
        if (start >= m_tokens.size())
            return start;

        const Token& first = m_tokens.at(start);
        int end = start + 1;
        if (first.text() == QString(MathDsl::GroupStart)) {
            // Only a group made of unit factors belongs to the suffix.
            if (depth == 64)
                return start;
            Tokens contents;
            const int close = readProduct(end, contents, depth + 1);
            if (close == end || close >= m_tokens.size()
                || m_tokens.at(close).text() != QString(MathDsl::GroupEnd)) {
                return start;
            }
            result.append(first);
            result += contents;
            result.append(m_tokens.at(close));
            end = close + 1;
        } else if (acceptsBracket && first.text() == QString(MathDsl::UnitStart)) {
            end = groupEnd(m_tokens, start, MathDsl::UnitStart, MathDsl::UnitEnd);
            if (end == start)
                return start;
            for (int i = start; i < end; ++i)
                result.append(m_tokens.at(i));
        } else if (m_isUnitName(start)) {
            result.append(Token(Token::stxBareUnitIdentifier, first.text(), first.pos(), first.size()));
        } else if (depth > 0 && first.isExplicitVariable()) {
            result.append(Token(Token::stxUnitVariableFactor, first.text(), first.pos(), first.size()));
        } else {
            return start;
        }
        const int powerEnd = unitPowerEnd(m_tokens, end);
        for (int i = end; i < powerEnd; ++i)
            result.append(m_tokens.at(i));
        return powerEnd;
    }

    const Tokens& m_tokens;
    QStringView m_source;
    std::function<bool(int)> m_isUnitName;
};

Token explicitUnit(const Token& token)
{
    return Token(Token::stxUnitIdentifier, token.text(), token.pos(), token.size());
}

Tokens syntaxWithUnitChoices(const Tokens& tokens, const QList<int>& candidates,
                             const QBitArray& variables)
{
    QSet<int> variableTokens;
    for (int i = 0; i < candidates.size(); ++i) {
        if (variables.testBit(i))
            variableTokens.insert(candidates.at(i));
    }
    const auto isVariableFactor = [&](int i) {
        return tokens.at(i).isUnitVariableFactor() || variableTokens.contains(i);
    };

    Tokens result;
    result.reserve(tokens.size());
    const QString unitStart(MathDsl::UnitStart);
    const QString unitEnd(MathDsl::UnitEnd);
    for (int i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens.at(i);
        if (token.text() != unitStart || token.size() != 0) {
            result.append(token.isBareUnitIdentifier() ? explicitUnit(token) : token);
            continue;
        }

        const int end = groupEnd(tokens, i, MathDsl::UnitStart, MathDsl::UnitEnd) - 1;
        int variableFactor = i + 1;
        int depth = 0;
        int firstVariable = i + 1;
        for (; firstVariable < end; ++firstVariable) {
            if (isVariableFactor(firstVariable))
                break;
            const auto operation = tokens.at(firstVariable).asOperator();
            if (operation == Token::AssociationStart)
                ++depth;
            else if (operation == Token::AssociationEnd)
                --depth;
            else if (depth == 0 && (operation == Token::Multiplication || operation == Token::Division))
                variableFactor = firstVariable + 1;
        }
        if (firstVariable >= end) {
            result.append(token);
            continue;
        }

        // Keep the units before a variable attached. From that variable
        // on, use ordinary expression operators and explicit references.
        // For example, 60 km/h becomes 60[km]/@h when h is a variable.
        if (variableFactor > i + 1) {
            const int separator = variableFactor - 1;
            for (; i < separator; ++i) {
                const Token& prefix = tokens.at(i);
                result.append(prefix.isBareUnitIdentifier() ? explicitUnit(prefix) : prefix);
            }
            result.append(Token(Token::stxClosePar, unitEnd, tokens.at(i).pos(), 0));
        } else {
            result.append(Token(Token::stxOperator, QString(MathDsl::MulOpAl1), token.pos(), 0));
            ++i;
        }
        for (; i < end; ++i) {
            const Token& factor = tokens.at(i);
            if (isVariableFactor(i)) {
                const QString name = factor.isExplicitVariable()
                    ? factor.text() : MathDsl::VariablePrefix + factor.text();
                result.append(Token(Token::stxVariableIdentifier, name, factor.pos(), factor.size()));
            } else if (factor.isBareUnitIdentifier()) {
                result.append(Token(Token::stxOpenPar, unitStart, factor.pos(), 1));
                result.append(explicitUnit(factor));
                result.append(Token(Token::stxClosePar, unitEnd, factor.pos() + factor.size(), 0));
            } else {
                result.append(factor);
            }
        }
    }
    return result;
}

} // namespace

void Evaluator::classifyConversionAliases(Tokens& tokens, QStringView source)
{
    for (int i = 1; i + 1 < tokens.size(); ++i) {
        const Token& alias = tokens.at(i);
        const Token& previous = tokens.at(i - 1);
        const Token& next = tokens.at(i + 1);
        if (!isInAlias(alias) || !canEndOperand(previous))
            continue;
        const bool signedTarget = !canTakeBareSuffix(previous)
            && (next.asOperator() == Token::Addition || next.asOperator() == Token::Subtraction)
            && i + 2 < tokens.size() && canStartTarget(tokens.at(i + 2));
        if (!canStartTarget(next) && !signedTarget)
            continue;

        // An attached "in" is inches. In "1 in in km", the second "in"
        // is the operator. Uppercase "IN" is only an operator or a name.
        if (alias.text() == MathDsl::TransOpAl1 && canTakeBareSuffix(previous)
            && (!hasSpaceBefore(alias, source)
                || (isInAlias(next) && i + 2 < tokens.size() && canStartTarget(tokens.at(i + 2)))))
        {
            continue;
        }
        tokens[i] = Token(Token::stxOperator, alias.text(), alias.pos(), alias.size());
    }
}

bool Evaluator::resolveConversionTargets(Tokens& tokens)
{
    struct Group {
        bool insideTarget = false;
        bool startsTarget = false;
    };
    QList<Group> groups(1);
    bool valid = true;
    for (int i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens.at(i);
        const Token::Operator op = token.asOperator();
        Group& group = groups.last();
        // An ungrouped addition or subtraction ends a completed conversion.
        if (op == Token::ListSeparator
            || ((op == Token::Addition || op == Token::Subtraction)
                && i > 0 && canEndOperand(tokens.at(i - 1))))
        {
            group.startsTarget = false;
        }

        const bool insideTarget = group.insideTarget || group.startsTarget;
        if (op == Token::AssociationStart) {
            groups.append({insideTarget, false});
        } else if (op == Token::AssociationEnd) {
            if (groups.size() > 1)
                groups.removeLast();
        } else if (op == Token::UnitConversion) {
            group.startsTarget = true;
        } else if (insideTarget && token.isExplicitVariable()) {
            valid = false;
        } else if (insideTarget && (token.isIdentifier() || token.isBareUnitIdentifier())) {
            tokens[i] = Token(Token::stxUnitIdentifier, token.text(), token.pos(), token.size());
        }
    }
    return valid;
}

Tokens Evaluator::expandBareUnitSuffixes(const Tokens& tokens, QStringView source) const
{
    const auto isUnitName = [&](int i) {
        if (i >= tokens.size() || !tokens.at(i).isIdentifier())
            return false;
        const QString name = tokens.at(i).text();
        if (i + 1 < tokens.size() && tokens.at(i + 1).text() == QString(MathDsl::GroupStart)
            && (hasUserFunction(name) || FunctionRepo::instance()->find(name))) {
            return false;
        }
        return tryGetAnyUnitQuantity(name, nullptr);
    };
    const UnitSuffixReader suffixReader(tokens, source, isUnitName);

    Tokens result;
    result.reserve(tokens.size());
    result.setValid(tokens.valid());
    int bracketDepth = 0;
    for (int i = 0; i < tokens.size();) {
        const Token& token = tokens.at(i);
        Tokens suffix;
        const int end = bracketDepth == 0 && i > 0 && canTakeBareSuffix(tokens.at(i - 1))
            ? suffixReader.readProduct(i, suffix) : i;
        if (end == i) {
            if (token.text() == QString(MathDsl::UnitStart))
                ++bracketDepth;
            else if (token.text() == QString(MathDsl::UnitEnd))
                --bracketDepth;
            result.append(token);
            ++i;
            continue;
        }

        // Feed the existing parser a unit block so bare and bracketed units
        // share attachment, precedence and quantity arithmetic.
        result.append(Token(Token::stxOpenPar, QString(MathDsl::UnitStart), token.pos(), 0));
        result += suffix;
        i = end;
        const Token& last = tokens.at(i - 1);
        result.append(Token(Token::stxClosePar, QString(MathDsl::UnitEnd), last.pos() + last.size(), 0));
    }
    return result;
}

QString Evaluator::UnitAmbiguity::message() const
{
    return Evaluator::tr("'%1' can be a unit or variable. Use '[%1]' or '@%1' to resolve ambiguity.")
        .arg(name);
}

Tokens Evaluator::resolveUnitSyntax(const Tokens& scanned, QStringView source,
                                   bool* validConversionTargets) const
{
    Tokens tokens = expandBareUnitSuffixes(scanned, source);
    const bool valid = resolveConversionTargets(tokens);
    if (validConversionTargets)
        *validConversionTargets = valid;
    return tokens;
}

QList<int> Evaluator::bareUnitCandidates(const Tokens& tokens, const QStringList& arguments) const
{
    QList<int> candidates;
    for (int i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens.at(i);
        if (token.isBareUnitIdentifier()
            && (hasVariable(token.text()) || arguments.contains(token.text()))) {
            candidates.append(i);
        }
    }
    return candidates;
}

bool Evaluator::chooseBareUnitSyntax(Tokens& tokens, const QString& source)
{
    const QList<int> candidates = m_skipUserFunctionDryRun
        ? QList<int>() : bareUnitCandidates(tokens, m_assignArg);
    if (candidates.isEmpty()) {
        if (std::any_of(tokens.cbegin(), tokens.cend(), [](const Token& token) {
            return token.isUnitVariableFactor();
        })) {
            tokens = syntaxWithUnitChoices(tokens, candidates, {});
        }
        return true;
    }

    const auto reportAmbiguity = [&](const QList<int>& unresolved) {
        m_unresolvedBareUnits = unresolved;
        const QString name = tokens.at(candidates.at(unresolved.first())).text();
        m_error = UnitAmbiguity{0, 0, name}.message();
        return false;
    };
    const bool usesFunctionArgument = std::any_of(candidates.cbegin(), candidates.cend(), [&](int i) {
        return m_assignArg.contains(tokens.at(i).text());
    });
    if (usesFunctionArgument) {
        QList<int> unresolved;
        for (int i = 0; i < candidates.size(); ++i)
            unresolved.append(i);
        return reportAmbiguity(unresolved);
    }

    Evaluator trial(m_allowedFunctions);
    trial.copySymbolContextFrom(*this);
    trial.m_assignArg = m_assignArg;
    trial.m_assignFunc = m_assignFunc;
    trial.m_expression = m_expression;
    trial.m_functionsInUse = m_functionsInUse;
    // Keep an unlimited calculation responsive when many choices need testing.
    constexpr int resolutionTimeLimitMs = 1000;
    trial.setTimeLimit(std::min(m_timeLimit, QDeadlineTimer(resolutionTimeLimitMs)));

    std::optional<QBitArray> winner;
    QBitArray differences(candidates.size());
    const auto tryChoice = [&](const QBitArray& choice) {
        if (trial.shouldStopForTimeLimit())
            return;
        trial.compileUnitSyntax(syntaxWithUnitChoices(tokens, candidates, choice), source, true);
        if (!trial.m_valid)
            return;

        Quantity result;
        FunctionRepo::withPreservedRandomState([&] {
            result = trial.exec(trial.m_codes, trial.m_constants, trial.m_identifiers);
        });
        if (trial.stoppedForTimeLimit() || !trial.error().isEmpty()
            || (result.isNan() && !m_assignFunc)) {
            return;
        }
        if (!winner)
            winner = choice;
        else
            differences |= *winner ^ choice;
    };

    // Testing both uniform choices first can resolve every ambiguity at once.
    const QBitArray allUnits(candidates.size());
    tryChoice(allUnits);
    tryChoice(~allUnits);
    QBitArray choice = allUnits;
    while (differences.count(false) > 0 && !trial.shouldStopForTimeLimit()) {
        qsizetype i = 0;
        while (i < choice.size() && choice.testBit(i))
            choice.clearBit(i++);
        if (i == choice.size())
            break;
        choice.setBit(i);
        if (choice.count(false) == 0)
            break;
        tryChoice(choice);
    }
    if (trial.stoppedForTimeLimit()) {
        m_stoppedForTimeLimit = m_timeLimit.hasExpired();
        m_error = tr("calculation limit exceeded");
        return false;
    }

    QList<int> unresolved;
    for (int i = 0; i < candidates.size(); ++i) {
        if (differences.testBit(i))
            unresolved.append(i);
    }
    if (!unresolved.isEmpty())
        return reportAmbiguity(unresolved);

    // When both spellings fail, use the normal error from the unit form.
    tokens = syntaxWithUnitChoices(tokens, candidates, winner.value_or(allUnits));
    return true;
}

QList<Evaluator::UnitAmbiguity> Evaluator::bareUnitAmbiguities(const QString& source) const
{
    const Tokens scanned = scan(source);
    const Tokens tokens = resolveUnitSyntax(scanned, source);
    QStringList arguments;
    functionAssignmentBody(scanned, &arguments);
    const QList<int> candidates = bareUnitCandidates(tokens, arguments);
    if (candidates.isEmpty())
        return {};

    Evaluator trial;
    trial.copySymbolContextFrom(*this);
    trial.setTimeLimit(QDeadlineTimer(50));
    trial.setExpression(trial.autoFix(source));
    FunctionRepo::withPreservedRandomState([&] { trial.evalNoAssign(); });

    QList<UnitAmbiguity> ambiguities;
    for (int i : std::as_const(trial.m_unresolvedBareUnits)) {
        if (i >= candidates.size())
            continue;
        const Token& token = tokens.at(candidates.at(i));
        const int length = token.text().size();
        ambiguities.append({token.pos() + token.size() - length, length, token.text()});
    }
    return ambiguities;
}
