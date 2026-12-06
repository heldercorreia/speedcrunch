// SPDX-FileCopyrightText: 2015-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "sessionhistory.h"
#include "core/complexform.h"
#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/settings.h"
#include "core/sessionjsonkeys.h"
#include "core/startupdiagnostics.h"
#include "core/units.h"
#include "math/cmath.h"
#include <QDateTime>

namespace {
Quantity savedHistoryResult(const QJsonObject& json)
{
    StartupDiagnostics::BatchedScope timing("Deserialize saved history result");
    const QJsonValue result = json.value(QLatin1String(SessionJsonKeys::HistoryEntry::Result));
    if (result.isObject())
        return Quantity::deSerialize(result.toObject());
    return Quantity(CMath::nan());
}

// Compares unit names without spaces and without one pair of brackets or
// parentheses around the whole name, as in (m²).
QString comparableUnitName(QString name)
{
    name.remove(QLatin1Char(' '));
    const bool wrapped = name.size() >= 2
        && ((name.front() == MathDsl::GroupStart && name.back() == MathDsl::GroupEnd)
            || (name.front() == MathDsl::UnitStart && name.back() == MathDsl::UnitEnd));
    if (wrapped) {
        const QStringView inner = QStringView(name).mid(1, name.size() - 2);
        if (!inner.contains(MathDsl::GroupStart) && !inner.contains(MathDsl::GroupEnd)
            && !inner.contains(MathDsl::UnitStart) && !inner.contains(MathDsl::UnitEnd))
        {
            return inner.toString();
        }
    }
    return name;
}

// True when a conversion target in the expression gives the unit name. A
// target ends at the end of its group, at a ',' or ';', or at the end of the
// expression. Nested targets, as in a -> b -> c, are named another way and
// never match here.
bool conversionTargetNamesUnit(const QString& expression, const QString& unitName)
{
    const QString wanted = comparableUnitName(unitName);
    const QString asciiArrow = QStringLiteral("->");
    int pos = 0;
    while (pos < expression.size()) {
        int arrowLength = 0;
        if (expression.at(pos) == MathDsl::TransOp)
            arrowLength = 1;
        else if (QStringView(expression).mid(pos).startsWith(asciiArrow))
            arrowLength = asciiArrow.size();
        if (arrowLength == 0) {
            ++pos;
            continue;
        }
        const int start = pos + arrowLength;
        int end = start;
        int depth = 0;
        for (; end < expression.size(); ++end) {
            const QChar ch = expression.at(end);
            if (ch == MathDsl::GroupStart || ch == MathDsl::UnitStart) {
                ++depth;
            } else if (ch == MathDsl::GroupEnd || ch == MathDsl::UnitEnd) {
                if (depth == 0)
                    break;
                --depth;
            } else if (depth == 0 && (ch == QLatin1Char(',') || ch == QLatin1Char(';'))) {
                break;
            }
        }
        const QString target = expression.mid(start, end - start);
        const bool nested = target.contains(MathDsl::TransOp) || target.contains(asciiArrow);
        if (!nested && !target.trimmed().isEmpty()) {
            for (const bool superscriptStyle : {true, false}) {
                if (comparableUnitName(Evaluator::conversionTargetUnitName(target, superscriptStyle)) == wanted)
                    return true;
            }
        }
        pos = start;
    }
    return false;
}

struct ResultSlot {
    bool Settings::* enabled;
    char Settings::* format;
    int Settings::* precision;
    char Settings::* complexForm;

    ResultLineContext read(const Settings& settings) const
    {
        return {settings.*format, settings.*precision, settings.*complexForm};
    }

    void write(Settings& settings, const ResultLineContext& line) const
    {
        settings.*format = line.fmt;
        settings.*precision = line.prec;
        settings.*complexForm = line.cplx;
    }
};

constexpr std::array<ResultSlot, 4> resultSlots {{
    {&Settings::secondaryResultEnabled, &Settings::alternativeResultFormat,
     &Settings::secondaryResultPrecision, &Settings::secondaryResultComplexForm},
    {&Settings::tertiaryResultEnabled, &Settings::tertiaryResultFormat,
     &Settings::tertiaryResultPrecision, &Settings::tertiaryResultComplexForm},
    {&Settings::quaternaryResultEnabled, &Settings::quaternaryResultFormat,
     &Settings::quaternaryResultPrecision, &Settings::quaternaryResultComplexForm},
    {&Settings::quinaryResultEnabled, &Settings::quinaryResultFormat,
     &Settings::quinaryResultPrecision, &Settings::quinaryResultComplexForm}
}};

EvaluationContext mainContext(const Settings& settings)
{
    EvaluationContext ctx;
    ctx.main = {settings.resultFormat, settings.resultPrecision, settings.resultComplexForm};
    ctx.complexOn = settings.complexNumbers;
    ctx.unit = settings.imaginaryUnit;
    ctx.angle = settings.angleUnit;
    ctx.unitExp = settings.unitNegativeExponentStyle;
    ctx.round = settings.resultRoundingMode;
    ctx.prefixScaling = settings.autoScaleUnitPrefixes ? 'y' : 'n';
    ctx.resultUnits = settings.resultUnits;
    ctx.removeTrailingZeroes = settings.removeTrailingZeroes;
    ctx.simplifyExpressions = settings.simplifyResultExpressions;
    return ctx;
}

void writeMainContext(Settings& settings, const EvaluationContext& ctx)
{
    settings.resultFormat = ctx.main.fmt;
    settings.resultPrecision = ctx.main.prec;
    settings.resultComplexForm = ctx.main.cplx;
    settings.complexNumbers = ctx.complexOn;
    settings.imaginaryUnit = ctx.unit;
    settings.angleUnit = ctx.angle;
    settings.unitNegativeExponentStyle = ctx.unitExp;
    settings.resultRoundingMode = ctx.round;
}

QJsonObject serializeResultLineContext(const ResultLineContext& line)
{
    QJsonObject json;
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::Notation)] = QString(QChar(line.fmt));
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::Precision)] = line.prec;
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::ComplexFormat)] = ComplexForm::toString(line.cplx);
    return json;
}

ResultLineContext deserializeResultLineContext(const QJsonObject& json)
{
    ResultLineContext line;
    const QString fmt = json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::Notation)].toString();
    if (fmt.size() == 1)
        line.fmt = fmt.at(0).toLatin1();
    line.prec = json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::Precision)].toInt(-1);
    line.cplx = ComplexForm::fromString(
        json[QLatin1String(SessionJsonKeys::EvaluationContext::Line::ComplexFormat)].toString());
    return line;
}

qint64 currentEditTimestampMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}
}

EvaluationContext EvaluationContext::fromSettings(const Settings& settings)
{
    EvaluationContext context = mainContext(settings);
    if (settings.multipleResultLinesEnabled) {
        for (const ResultSlot& slot : resultSlots) {
            if (settings.*slot.enabled)
                context.extras.append(slot.read(settings));
        }
    }
    return context;
}

ScopedEvaluationContext::ScopedEvaluationContext(Settings& settings)
    : m_settings(settings)
    , m_original(mainContext(settings))
    , m_originalMultipleLines(settings.multipleResultLinesEnabled)
    , m_runtimeComplexMode(DMath::complexMode)
    , m_runtimeImaginaryUnit(CMath::imaginaryUnitSymbol())
    , m_runtimeAngle(Units::runtimeAngleMode())
    , m_runtimePolarAngle(CMath::polarAngleUnit())
    , m_runtimeUnitExponent(runtimeUnitNegativeExponentStyle())
    , m_runtimeRounding(runtimeResultRoundingMode())
{
    // Saved entries pack enabled lines together. Keep all four settings slots.
    for (std::size_t index = 0; index < resultSlots.size(); ++index) {
        const ResultSlot& slot = resultSlots[index];
        m_originalExtras[index] = slot.read(settings);
        m_originalEnabled[index] = settings.*slot.enabled;
    }
}

ScopedEvaluationContext::~ScopedEvaluationContext()
{
    writeMainContext(m_settings, m_original);
    m_settings.multipleResultLinesEnabled = m_originalMultipleLines;
    for (std::size_t index = 0; index < resultSlots.size(); ++index) {
        const ResultSlot& slot = resultSlots[index];
        m_settings.*slot.enabled = m_originalEnabled[index];
        slot.write(m_settings, m_originalExtras[index]);
    }
    DMath::complexMode = m_runtimeComplexMode;
    CMath::setImaginaryUnitSymbol(m_runtimeImaginaryUnit);
    Units::setRuntimeAngleMode(m_runtimeAngle);
    CMath::setPolarAngleUnit(m_runtimePolarAngle);
    setRuntimeUnitNegativeExponentStyle(m_runtimeUnitExponent);
    setRuntimeResultRoundingMode(m_runtimeRounding);
}

void ScopedEvaluationContext::apply(const EvaluationContext& ctx)
{
    writeMainContext(m_settings, ctx);
    m_settings.imaginaryUnit = ctx.unit == 'j' ? 'j' : 'i';
    if (!isValidUnitNegativeExponentStyle(ctx.unitExp))
        m_settings.unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    if (!isValidResultRoundingMode(ctx.round))
        m_settings.resultRoundingMode = Settings::ResultRoundingHalfAwayFromZero;

    m_settings.multipleResultLinesEnabled = !ctx.extras.isEmpty();
    for (qsizetype index = 0; index < qsizetype(resultSlots.size()); ++index) {
        const ResultSlot& slot = resultSlots[index];
        m_settings.*slot.enabled = index < ctx.extras.size();
        if (m_settings.*slot.enabled)
            slot.write(m_settings, ctx.extras.at(index));
    }

    DMath::complexMode = m_settings.complexNumbers;
    CMath::setImaginaryUnitSymbol(m_settings.imaginaryUnit);
    Units::setRuntimeAngleMode(m_settings.angleUnit);
    CMath::setPolarAngleUnit(m_settings.angleUnit);
    setRuntimeUnitNegativeExponentStyle(m_settings.unitNegativeExponentStyle);
    setRuntimeResultRoundingMode(m_settings.resultRoundingMode);
}

void EvaluationContext::serialize(QJsonObject& json) const
{
    QJsonObject lines;
    lines[QLatin1String(SessionJsonKeys::EvaluationContext::MainLine)] = serializeResultLineContext(main);
    QJsonArray extrasArray;
    for (const ResultLineContext& line : extras)
        extrasArray.append(serializeResultLineContext(line));
    lines[QLatin1String(SessionJsonKeys::EvaluationContext::ExtraLines)] = extrasArray;
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Lines)] = lines;

    if (!complexOn)
        json[QLatin1String(SessionJsonKeys::EvaluationContext::Complex)] = QLatin1String(SessionJsonKeys::EvaluationContext::ComplexValues::Off);
    else
        json[QLatin1String(SessionJsonKeys::EvaluationContext::Complex)] =
            (unit == 'j')
            ? QLatin1String(SessionJsonKeys::EvaluationContext::ComplexValues::J)
            : QLatin1String(SessionJsonKeys::EvaluationContext::ComplexValues::I);
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Angle)] = QString(QChar(angle));
    json[QLatin1String(SessionJsonKeys::EvaluationContext::UnitExponentStyle)] = QString(QChar(unitExp));
    json[QLatin1String(SessionJsonKeys::EvaluationContext::Rounding)] = QString(QChar(round));
    if (prefixScaling != 0)
        json[QLatin1String(SessionJsonKeys::EvaluationContext::PrefixScaling)] = prefixScaling == 'y';
    if (isValidResultUnits(resultUnits))
        json[QLatin1String(SessionJsonKeys::EvaluationContext::ResultUnits)] = QString(QChar(resultUnits));
    if (removeTrailingZeroes)
        json[QLatin1String(SessionJsonKeys::EvaluationContext::RemoveTrailingZeroes)] = true;
    if (!simplifyExpressions)
        json[QLatin1String(SessionJsonKeys::EvaluationContext::SimplifyExpressions)] = false;
}

void EvaluationContext::deSerialize(const QJsonObject& json)
{
    *this = EvaluationContext();

    const QJsonObject lines = json[QLatin1String(SessionJsonKeys::EvaluationContext::Lines)].toObject();
    if (lines.contains(QLatin1String(SessionJsonKeys::EvaluationContext::MainLine)))
        main = deserializeResultLineContext(lines[QLatin1String(SessionJsonKeys::EvaluationContext::MainLine)].toObject());
    const QJsonArray extrasArray = lines[QLatin1String(SessionJsonKeys::EvaluationContext::ExtraLines)].toArray();
    for (const QJsonValue& value : extrasArray) {
        if (value.isObject())
            extras.append(deserializeResultLineContext(value.toObject()));
    }
    while (extras.size() > 4)
        extras.removeLast();

    const QString complexText = json[QLatin1String(SessionJsonKeys::EvaluationContext::Complex)].toString();
    if (complexText == QLatin1String(SessionJsonKeys::EvaluationContext::ComplexValues::J)) {
        complexOn = true;
        unit = 'j';
    } else if (complexText == QLatin1String(SessionJsonKeys::EvaluationContext::ComplexValues::I)) {
        complexOn = true;
        unit = 'i';
    } else {
        complexOn = false;
        unit = 'i';
    }

    const QString angleText = json[QLatin1String(SessionJsonKeys::EvaluationContext::Angle)].toString();
    if (angleText.size() == 1)
        angle = angleText.at(0).toLatin1();

    const QString unitExpText = json[QLatin1String(SessionJsonKeys::EvaluationContext::UnitExponentStyle)].toString();
    if (unitExpText.size() == 1)
        unitExp = unitExpText.at(0).toLatin1();
    if (!isValidUnitNegativeExponentStyle(unitExp))
        unitExp = Settings::UnitNegativeExponentSuperscript;

    const QString roundText = json[QLatin1String(SessionJsonKeys::EvaluationContext::Rounding)].toString();
    if (roundText.size() == 1)
        round = roundText.at(0).toLatin1();
    if (!isValidResultRoundingMode(round))
        round = Settings::ResultRoundingHalfAwayFromZero;

    const QJsonValue prefixValue = json.value(QLatin1String(SessionJsonKeys::EvaluationContext::PrefixScaling));
    prefixScaling = prefixValue.isBool() ? (prefixValue.toBool() ? 'y' : 'n') : 0;
    const QString resultUnitsText = json.value(QLatin1String(SessionJsonKeys::EvaluationContext::ResultUnits)).toString();
    resultUnits = resultUnitsText.size() == 1 && isValidResultUnits(resultUnitsText.at(0).toLatin1())
        ? resultUnitsText.at(0).toLatin1() : 0;
    removeTrailingZeroes = json.value(
        QLatin1String(SessionJsonKeys::EvaluationContext::RemoveTrailingZeroes)).toBool(false);
    simplifyExpressions = json.value(
        QLatin1String(SessionJsonKeys::EvaluationContext::SimplifyExpressions)).toBool(true);
}


HistoryEntry::HistoryEntry(const QJsonObject & json)
    : m_result(savedHistoryResult(json))
{
    readSavedFields(json);
}

HistoryEntry::HistoryEntry(const QString & expr, const Quantity & num)
    : m_expr(expr), m_result(num), m_ctx(EvaluationContext::fromSettings(*Settings::instance())),
      m_hasCtx(true), m_editTimestamp(currentEditTimestampMs())
{
}

HistoryEntry::HistoryEntry(const QString & expr, const Quantity & num, const QString& interpretedExpr)
    : m_expr(expr), m_interpretedExpr(interpretedExpr), m_result(num),
      m_ctx(EvaluationContext::fromSettings(*Settings::instance())), m_hasCtx(true), m_editTimestamp(currentEditTimestampMs())
{
}

HistoryEntry::HistoryEntry(const QString & expr, const EvaluationContext& ctx)
    : m_expr(expr), m_result(0), m_ctx(ctx), m_hasCtx(true), m_editTimestamp(currentEditTimestampMs())
{
}

HistoryEntry::HistoryEntry(const QString & expr, const Quantity & num, const QString& interpretedExpr,
                           const EvaluationContext& ctx)
    : m_expr(expr), m_interpretedExpr(interpretedExpr), m_result(num),
      m_ctx(ctx), m_hasCtx(true), m_editTimestamp(currentEditTimestampMs())
{
}

QString HistoryEntry::expr() const
{
    return m_expr;
}

Quantity HistoryEntry::result() const
{
    return m_result;
}

QString HistoryEntry::interpretedExpr() const
{
    return m_interpretedExpr;
}

void HistoryEntry::setExpr(const QString & e)
{
    m_expr = e;
    m_editTimestamp = currentEditTimestampMs();
}

void HistoryEntry::setInterpretedExpr(const QString& e)
{
    m_interpretedExpr = e;
}

void HistoryEntry::setResult(const Quantity & n)
{
    m_result = n;
}

void HistoryEntry::setContext(const EvaluationContext& ctx)
{
    m_ctx = ctx;
    m_editTimestamp = currentEditTimestampMs();
}

void HistoryEntry::setRenderedLines(const QStringList& lines)
{
    m_renderedLines = lines;
    m_displayLines.clear();
    m_displayLinesKey = -1;
}

bool HistoryEntry::cachedDisplayLines(int key, QStringList* lines) const
{
    if (key != m_displayLinesKey)
        return false;
    *lines = m_displayLines;
    return true;
}

void HistoryEntry::setCachedDisplayLines(int key, const QStringList& lines) const
{
    m_displayLines = lines;
    m_displayLinesKey = key;
}

void HistoryEntry::setEditTimestamp(qint64 timestamp)
{
    m_editTimestamp = timestamp;
}

void HistoryEntry::serialize(QJsonObject & json) const
{
    json[QLatin1String(SessionJsonKeys::HistoryEntry::Expression)] = m_expr;
    json[QLatin1String(SessionJsonKeys::HistoryEntry::InterpretedExpression)] = m_interpretedExpr;
    QJsonObject result;
    m_result.serialize(result);
    json[QLatin1String(SessionJsonKeys::HistoryEntry::Result)] = result;
    QJsonObject ctx;
    m_ctx.serialize(ctx);
    // The display unit settings only matter for results with units; leaving
    // them out elsewhere keeps large sessions quick to read.
    if (!m_result.hasUnit() && m_result.isDimensionless()) {
        ctx.remove(QLatin1String(SessionJsonKeys::EvaluationContext::PrefixScaling));
        ctx.remove(QLatin1String(SessionJsonKeys::EvaluationContext::ResultUnits));
    }
    json[QLatin1String(SessionJsonKeys::HistoryEntry::Context)] = ctx;
    json[QLatin1String(SessionJsonKeys::HistoryEntry::EditTimestamp)] = m_editTimestamp;
    if (!m_adjustedExpressionLine.isEmpty())
        json[QLatin1String(SessionJsonKeys::HistoryEntry::AdjustedExpressionLine)] = m_adjustedExpressionLine;
    if (!m_renderedLines.isEmpty()) {
        QJsonArray renderedLines;
        for (const QString& line : m_renderedLines)
            renderedLines.append(line);
        json[QLatin1String(SessionJsonKeys::HistoryEntry::PrintedLines)] = renderedLines;
    }
}

void HistoryEntry::deSerialize(const QJsonObject & json)
{
    m_result = savedHistoryResult(json);
    readSavedFields(json);
}

void HistoryEntry::readSavedFields(const QJsonObject& json)
{
    StartupDiagnostics::BatchedScope timing("Initialize restored history entry");
    m_renderedLines.clear();

    timing.next("Read saved history expressions");
    m_expr = json.value(QLatin1String(SessionJsonKeys::HistoryEntry::Expression)).toString();
    m_interpretedExpr = json.value(QLatin1String(SessionJsonKeys::HistoryEntry::InterpretedExpression)).toString();

    // Results saved by older versions have no explicit-unit mark, and their
    // unit may be an automatic display choice or a conversion target. Only a
    // result whose unit a conversion target in its expression names keeps its
    // unit as written. A conversion elsewhere in the expression does not
    // protect another unit, as in (2000 W -> W) / 1 V. This is a guess from
    // text: when it fails, the result follows the display settings.
    const QJsonObject resultJson = json.value(QLatin1String(SessionJsonKeys::HistoryEntry::Result)).toObject();
    if (m_result.hasUnit() && !resultJson.contains(QLatin1String("unit_explicit"))
        && !resultJson.contains(QLatin1String("unit_origin")))
    {
        const QString& expression = m_interpretedExpr.isEmpty() ? m_expr : m_interpretedExpr;
        m_result.setUnitExplicit(conversionTargetNamesUnit(expression, m_result.unitName()));
    }

    timing.next("Deserialize saved history context");
    m_hasCtx = json.contains(QLatin1String(SessionJsonKeys::HistoryEntry::Context));
    if (m_hasCtx)
        m_ctx.deSerialize(json[QLatin1String(SessionJsonKeys::HistoryEntry::Context)].toObject());
    else
        m_ctx = EvaluationContext();
    timing.next("Read saved history timestamp");
    if (json.contains(QLatin1String(SessionJsonKeys::HistoryEntry::EditTimestamp)))
        m_editTimestamp = json[QLatin1String(SessionJsonKeys::HistoryEntry::EditTimestamp)].toVariant().toLongLong();
    else
        m_editTimestamp = currentEditTimestampMs();

    timing.next("Read saved history display lines");
    m_adjustedExpressionLine = json.value(QLatin1String(SessionJsonKeys::HistoryEntry::AdjustedExpressionLine)).toString();
    if (json.contains(QLatin1String(SessionJsonKeys::HistoryEntry::PrintedLines))) {
        const QJsonArray renderedLines = json[QLatin1String(SessionJsonKeys::HistoryEntry::PrintedLines)].toArray();
        for (const QJsonValue& value : renderedLines) {
            if (value.isString())
                m_renderedLines.append(value.toString());
        }
    }
}

EvaluationContext HistoryEntry::context() const
{
    return m_ctx;
}

const EvaluationContext& HistoryEntry::contextRef() const
{
    return m_ctx;
}

bool HistoryEntry::hasContext() const
{
    return m_hasCtx;
}

QStringList HistoryEntry::renderedLines() const
{
    return m_renderedLines;
}

bool HistoryEntry::hasRenderedLines() const
{
    return !m_renderedLines.isEmpty();
}

qint64 HistoryEntry::editTimestamp() const
{
    return m_editTimestamp;
}
