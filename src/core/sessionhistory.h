// SPDX-FileCopyrightText: 2015-2016, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later



#ifndef CORE_SESSIONHISTORY_H
#define CORE_SESSIONHISTORY_H

#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QList>
#include <QVector>
#include <QtGlobal>

#include <array>

#include "core/complexform.h"
#include "math/quantity.h"

class Settings;

struct ResultLineContext
{
    char fmt = 'g';
    int prec = -1;
    char cplx = ComplexForm::Default;
};

struct EvaluationContext
{
    ResultLineContext main;
    QVector<ResultLineContext> extras;
    bool complexOn = false;
    char unit = 'i';
    char angle = 'r';
    char unitExp = 's';
    char round = 'a';
    // The automatic SI prefix setting that the stored lines were rendered
    // with: 'y', 'n', or 0 when unknown (entries from older versions). It is
    // a display setting, so applying a context never changes it.
    char prefixScaling = 0;
    // The result units setting of the stored lines (Settings::ResultUnits),
    // or 0 when unknown. Also a display setting that is never applied.
    char resultUnits = 0;
    // Whether the stored lines were rendered without trailing zeroes. Also a
    // display setting that is never applied. Older entries have false.
    bool removeTrailingZeroes = false;
    // Whether the stored lines were rendered with simplified expressions.
    // Also a display setting that is never applied. Older entries have true,
    // the default setting.
    bool simplifyExpressions = true;

    static EvaluationContext fromSettings(const Settings& settings);
    void serialize(QJsonObject& json) const;
    void deSerialize(const QJsonObject& json);
};

class ScopedEvaluationContext
{
public:
    explicit ScopedEvaluationContext(Settings& settings);
    ~ScopedEvaluationContext();
    void apply(const EvaluationContext& context);

private:
    Q_DISABLE_COPY_MOVE(ScopedEvaluationContext)

    Settings& m_settings;
    EvaluationContext m_original;
    std::array<ResultLineContext, 4> m_originalExtras;
    std::array<bool, 4> m_originalEnabled;
    bool m_originalMultipleLines;
    bool m_runtimeComplexMode;
    QChar m_runtimeImaginaryUnit;
    char m_runtimeAngle;
    char m_runtimePolarAngle;
    char m_runtimeUnitExponent;
    char m_runtimeRounding;
};

class HistoryEntry
{
private:
    QString m_expr;
    QString m_interpretedExpr;
    Quantity m_result;
    EvaluationContext m_ctx;
    bool m_hasCtx = false;
    QStringList m_renderedLines;
    QString m_adjustedExpressionLine;
    qint64 m_editTimestamp = 0;
    // Lines rendered again for display settings that differ from the stored
    // lines. Not saved; the key is the display settings they were made for.
    mutable QStringList m_displayLines;
    mutable int m_displayLinesKey = -1;
    void readSavedFields(const QJsonObject& json);
public:
    HistoryEntry() : m_expr(""), m_result(0) {}
    HistoryEntry(const QJsonObject & json);
    HistoryEntry(const QString & expr, const Quantity & num);
    HistoryEntry(const QString & expr, const Quantity & num, const QString& interpretedExpr);
    HistoryEntry(const QString & expr, const EvaluationContext& ctx);
    HistoryEntry(const QString & expr, const Quantity & num, const QString& interpretedExpr, const EvaluationContext& ctx);
    HistoryEntry(const HistoryEntry & other)
        : m_expr(other.m_expr), m_interpretedExpr(other.m_interpretedExpr),
          m_result(other.m_result), m_ctx(other.m_ctx), m_hasCtx(other.m_hasCtx),
          m_renderedLines(other.m_renderedLines), m_adjustedExpressionLine(other.m_adjustedExpressionLine),
          m_editTimestamp(other.m_editTimestamp) {}
    HistoryEntry& operator=(const HistoryEntry& other) = default;    

    void setExpr(const QString & e);
    void setInterpretedExpr(const QString& e);
    void setResult(const Quantity & n);
    void setContext(const EvaluationContext& ctx);
    void setRenderedLines(const QStringList& lines);
    void setAdjustedExpressionLine(const QString& line) { m_adjustedExpressionLine = line; }
    void setEditTimestamp(qint64 timestamp);

    QString expr() const;
    QString interpretedExpr() const;
    Quantity result() const;
    EvaluationContext context() const;
    const EvaluationContext& contextRef() const;
    bool hasContext() const;
    QStringList renderedLines() const;
    const QString& adjustedExpressionLine() const { return m_adjustedExpressionLine; }
    bool hasRenderedLines() const;
    // A cache for lines rendered again under other display settings.
    bool cachedDisplayLines(int key, QStringList* lines) const;
    void setCachedDisplayLines(int key, const QStringList& lines) const;
    qint64 editTimestamp() const;

    void serialize(QJsonObject & json) const;
    void deSerialize(const QJsonObject & json);
};

#endif // CORE_SESSIONHISTORY_H
