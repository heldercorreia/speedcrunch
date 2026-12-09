// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotparametric.h"

#include "core/anglemode.h"
#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/unicodechars.h"
#include "gui/plotequation.h"
#include "gui/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <QByteArray>
#include <QTextDocumentFragment>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

using Error = PlotParametric::Error;

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
// A bound is a short calculation. One that takes longer is not worth the
// wait while typing.
constexpr int boundTimeLimitMs = 200;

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

// A name as the evaluator reads it, also written with @ or where a unit of
// the same name could be meant, as t for tonne.
bool isName(const Token& token, const QString& name)
{
    return (token.isIdentifier() || token.isExplicitVariable() || token.isBareUnitIdentifier())
        && token.text() == name;
}

bool usesName(const QString& expression, const QString& name, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(expression);
    return std::any_of(tokens.cbegin(), tokens.cend(), [&](const Token& token) { return isName(token, name); });
}

bool isParameter(const QString& expression, const Evaluator& evaluator)
{
    const Tokens tokens = evaluator.scan(expression);
    return tokens.size() == 1 && isName(tokens.first(), PlotParametric::parameterName());
}

// Where the character of a token of one character lies. A token starts with
// the spaces before it.
qsizetype characterOf(const Token& token)
{
    return qsizetype(token.pos()) + token.size() - 1;
}

// As the plots set x and y, so that the same value of t gives the same
// coordinates everywhere.
Quantity parameterValue(double t)
{
    return Quantity(HNumber(QByteArray::number(t, 'g', 17).constData()));
}

// Writes each t as @t, the explicit variable, so that 2t is twice the
// parameter, never two tonnes, and needs no choice between the two.
QString withExplicitParameter(const QString& expression, const Evaluator& evaluator)
{
    const QString& name = PlotParametric::parameterName();
    QString result = expression;
    const Tokens tokens = evaluator.scan(expression);
    for (qsizetype k = tokens.size() - 1; k >= 0; --k) {
        const Token& token = tokens.at(k);
        if (!(token.isIdentifier() || token.isBareUnitIdentifier()) || token.text() != name)
            continue;
        const qsizetype at = qsizetype(token.pos()) + token.size() - name.size();
        if (at >= 0 && QStringView(result).sliced(at, name.size()) == name)
            result.insert(at, MathDsl::VariablePrefix);
    }
    return result;
}

PlotParametric failed(Error error)
{
    PlotParametric curve;
    curve.error = error;
    return curve;
}

// Reads the interval after the pair. PlotEquation finds its relations, as for
// an inequality chain.
void parseDomain(const QString& text, const Evaluator& evaluator, PlotParametric& curve)
{
    using Relation = PlotEquation::Relation;
    const PlotEquation chain = PlotEquation::parse(text, evaluator);
    if (chain.kind != PlotEquation::Kind::Implicit || chain.error != PlotEquation::Error::None || chain.hasLogic()
        || chain.relations.size() != 2 || chain.operands.size() != 3
        || chain.relations.contains(Relation::Equal) || !isParameter(chain.operands.at(1), evaluator)) {
        curve.error = Error::DomainFormat;
        return;
    }
    const Relation first = chain.relations.at(0);
    const Relation second = chain.relations.at(1);
    if (PlotEquation::reversed(first) != PlotEquation::reversed(second)) {
        curve.error = Error::DomainDirection;
        return;
    }
    // In b >= t > a, a is the lower bound and the sign next to it decides
    // whether the interval includes it.
    const bool reversed = PlotEquation::reversed(first);
    curve.lower = chain.operands.at(reversed ? 2 : 0);
    curve.upper = chain.operands.at(reversed ? 0 : 2);
    curve.lowerIncluded = !PlotEquation::strict(reversed ? second : first);
    curve.upperIncluded = !PlotEquation::strict(reversed ? first : second);
    for (const QString* bound : {&curve.lower, &curve.upper}) {
        if (usesName(*bound, PlotParametric::parameterName(), evaluator)) {
            curve.error = Error::BoundUsesParameter;
            return;
        }
    }
    for (const QString* bound : {&curve.lower, &curve.upper}) {
        if (usesName(*bound, xName(), evaluator) || usesName(*bound, yName(), evaluator)) {
            curve.error = Error::UsesCoordinateName;
            return;
        }
    }
}

}

const QString& PlotParametric::parameterName()
{
    static const QString name = QStringLiteral("t");
    return name;
}

std::optional<PlotParametric> PlotParametric::parse(const QString& source, const Evaluator& evaluator)
{
    // Only an expression that starts with ( can be a curve, so other text
    // costs no scan.
    const qsizetype start = std::find_if(source.cbegin(), source.cend(), [](QChar ch) { return !ch.isSpace(); })
        - source.cbegin();
    if (start >= source.size() || source.at(start) != MathDsl::GroupStart)
        return std::nullopt;

    // The scanner reads the pair, its separators and the parentheses inside
    // it. It stops at a relation, which only the interval after the pair can
    // have, so the end of the pair is always among the tokens.
    const Tokens tokens = evaluator.scan(source);
    if (tokens.isEmpty() || tokens.first().type() != Token::stxOpenPar
        || characterOf(tokens.first()) != start) {
        return std::nullopt;
    }
    int depth = 0;
    qsizetype close = -1;
    QVector<qsizetype> separators;
    for (qsizetype k = 0; k < tokens.size() && close < 0; ++k) {
        const Token& token = tokens.at(k);
        if (token.type() == Token::stxOpenPar) {
            ++depth;
        } else if (token.type() == Token::stxClosePar) {
            if (--depth == 0)
                close = k;
        } else if (token.type() == Token::stxSep && depth == 1) {
            separators.append(k);
        }
    }
    if (close < 0) {
        // A group without its ) is a curve only if it already has a ;.
        if (separators.isEmpty())
            return std::nullopt;
        // The scanner stops at a relation, which no coordinate can have.
        if (!tokens.valid()) {
            const Token& last = tokens.constLast();
            qsizetype at = qsizetype(last.pos()) + last.size();
            while (at < source.size() && source.at(at).isSpace())
                ++at;
            const QChar next = at < source.size() ? source.at(at) : QChar();
            if (next == MathDsl::LessThanOp || next == MathDsl::GreaterThanOp || next == MathDsl::LessOrEqualOp
                || next == MathDsl::GreaterOrEqualOp) {
                return failed(Error::RelationInPair);
            }
        }
        return failed(Error::UnclosedPair);
    }

    const qsizetype closeAt = characterOf(tokens.at(close));
    if (tokens.at(close).text() != QString(MathDsl::GroupEnd))
        return separators.isEmpty() ? std::nullopt : std::optional<PlotParametric>(failed(Error::UnclosedPair));
    const QString rest = source.mid(closeAt + 1).trimmed();
    const bool domainFollows = rest.startsWith(MathDsl::FunArgSep);
    // A group without a ; directly inside or after it, as in (x + 1) * 2 or
    // (t), is no curve.
    if (separators.isEmpty() && !domainFollows)
        return std::nullopt;
    if (separators.size() != 1)
        return failed(Error::CoordinateCount);

    PlotParametric curve;
    const qsizetype separatorAt = characterOf(tokens.at(separators.first()));
    curve.x = source.mid(start + 1, separatorAt - start - 1).trimmed();
    curve.y = source.mid(separatorAt + 1, closeAt - separatorAt - 1).trimmed();
    if (curve.x.isEmpty() || curve.y.isEmpty())
        return failed(Error::MissingCoordinate);
    // PlotEquation finds relations in the coordinates as in any expression.
    for (const QString* coordinate : {&curve.x, &curve.y}) {
        const PlotEquation part = PlotEquation::parse(*coordinate, evaluator);
        if (part.kind == PlotEquation::Kind::Implicit && !part.relations.isEmpty())
            return failed(Error::RelationInPair);
    }
    if (!rest.isEmpty()) {
        if (!domainFollows)
            return failed(Error::TrailingText);
        const QString domain = rest.mid(1).trimmed();
        if (domain.isEmpty())
            return failed(Error::MissingDomain);
        curve.explicitDomain = true;
        parseDomain(domain, evaluator, curve);
        if (curve.error != Error::None)
            return curve;
    }
    // In a curve, x and y are the coordinates that the pair gives.
    for (const QString* coordinate : {&curve.x, &curve.y}) {
        if (usesName(*coordinate, xName(), evaluator) || usesName(*coordinate, yName(), evaluator)) {
            curve.error = Error::UsesCoordinateName;
            return curve;
        }
    }
    return curve;
}

double PlotParametric::Domain::first() const
{
    return lowerIncluded ? lower : std::nextafter(lower, std::numeric_limits<double>::infinity());
}

double PlotParametric::Domain::last() const
{
    return upperIncluded ? upper : std::nextafter(upper, -std::numeric_limits<double>::infinity());
}

PlotParametric::Domain PlotParametric::fullTurn(char angleUnit)
{
    switch (angleUnit) {
    case AngleMode::Degree:
        return {0, 360};
    case AngleMode::Gradian:
        return {0, 400};
    case AngleMode::Turn:
    case AngleMode::Revolution:
        return {0, 1};
    default:
        return {0, 2 * std::acos(-1.0)};
    }
}

QString PlotParametric::fullTurnText(char angleUnit)
{
    QString upper;
    switch (angleUnit) {
    case AngleMode::Degree:
        upper = QStringLiteral("360");
        break;
    case AngleMode::Gradian:
        upper = QStringLiteral("400");
        break;
    case AngleMode::Turn:
    case AngleMode::Revolution:
        upper = QStringLiteral("1");
        break;
    default:
        upper = QStringLiteral("2") + UnicodeChars::Pi;
        break;
    }
    const QString lessOrEqual = QStringLiteral(" ") + MathDsl::LessOrEqualOp + QStringLiteral(" ");
    return QStringLiteral("0") + lessOrEqual + parameterName() + lessOrEqual + upper;
}

PlotParametric::DomainResult PlotParametric::domain(Evaluator& evaluator, char angleUnit) const
{
    DomainResult result;
    if (!explicitDomain) {
        result.domain = fullTurn(angleUnit);
        return result;
    }
    double values[2];
    const QString* bounds[] = {&lower, &upper};
    for (int k = 0; k < 2; ++k) {
        evaluator.setExpression(evaluator.autoFix(*bounds[k], Evaluator::ImplicitFunctionArgument::Disabled));
        evaluator.setTimeLimit(QDeadlineTimer(boundTimeLimitMs));
        const Quantity value = [&evaluator]() {
            const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
            return evaluator.evalNoAssign();
        }();
        const QString error = evaluator.error();
        if (evaluator.stoppedForTimeLimit() || !error.isEmpty()) {
            result.error = DomainError::Calculation;
            result.message = QTextDocumentFragment::fromHtml(error).toPlainText();
            return result;
        }
        values[k] = PlotSampler::valueOf(value);
        if (!std::isfinite(values[k])) {
            result.error = DomainError::NotFinite;
            return result;
        }
    }
    result.domain = {values[0], values[1], lowerIncluded, upperIncluded};
    if (values[0] > values[1])
        result.error = DomainError::Reversed;
    else if (!(result.domain.first() <= result.domain.last()))
        result.error = DomainError::Empty;
    return result;
}

PlotParametricCurve::PlotParametricCurve(const QStringList& allowedFunctions)
    : m_allowedFunctions(allowedFunctions)
{ }

PlotParametricCurve::~PlotParametricCurve() = default;

void PlotParametricCurve::setUp(const PlotParametric& curve, const Evaluator& evaluator)
{
    const QString* coordinates[] = {&curve.x, &curve.y};
    for (size_t k = 0; k < m_evaluators.size(); ++k) {
        if (!m_evaluators[k])
            m_evaluators[k] = std::make_unique<Evaluator>(m_allowedFunctions);
        Evaluator& coordinate = *m_evaluators[k];
        coordinate.copySymbolContextFrom(evaluator);
        coordinate.setVariable(PlotParametric::parameterName(), Quantity(0), Variable::BuiltIn);
        coordinate.setExpression(coordinate.autoFix(withExplicitParameter(*coordinates[k], coordinate),
                                                    Evaluator::ImplicitFunctionArgument::Disabled));
    }
}

std::optional<PlotParametricCurve::Sample> PlotParametricCurve::evaluate(double t, QDeadlineTimer deadline)
{
    Sample sample{undefined, undefined};
    const Quantity parameter = parameterValue(t);
    double* values[] = {&sample.x, &sample.y};
    bool* belowDoubleRange[] = {&sample.xBelowDoubleRange, &sample.yBelowDoubleRange};
    for (size_t k = 0; k < m_evaluators.size(); ++k) {
        Evaluator& evaluator = *m_evaluators[k];
        evaluator.setVariable(PlotParametric::parameterName(), parameter, Variable::BuiltIn);
        evaluator.setTimeLimit(deadline);
        const Quantity value = evaluator.evalNoAssign();
        if (evaluator.stoppedForTimeLimit())
            return std::nullopt;
        const QString error = evaluator.error();
        if (error.isEmpty()) {
            *values[k] = PlotSampler::valueOf(value);
            *belowDoubleRange[k] = *values[k] == 0 && !std::signbit(*values[k]) && !value.isCollection()
                && value.isDimensionless() && value.isReal() && value.numericValue().real.isPositive();
        } else if (sample.error.isEmpty()) {
            sample.error = error;
        }
        sample.invalidExpression = sample.invalidExpression || PlotEquation::invalidEvaluation(evaluator, error)
            || value.isCollection() || (error.isEmpty() && !value.isNan() && !value.isDimensionless());
    }
    return sample;
}
