// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/session/plotsession.h"
#include "core/session/sessionjsonkeys.h"

QJsonObject PlotSession::toJson(const QString& name) const
{
    return {
        {QLatin1String(SessionJsonKeys::Schema), QLatin1String(SessionJsonKeys::SchemaDialect)},
        {QLatin1String(SessionJsonKeys::Id), QLatin1String(schemaId)},
        {QLatin1String(SessionJsonKeys::Session), name},
        {QStringLiteral("settings"), QJsonObject{{QStringLiteral("angleUnit"), QString(QChar::fromLatin1(angleUnit))}}},
        {QStringLiteral("expressions"), expressions},
        {QStringLiteral("focusedExpression"), focusedExpression},
        {QStringLiteral("view"), view}
    };
}

bool PlotSession::fromJson(const QJsonObject& json)
{
    const QString angle = json.value(QStringLiteral("settings")).toObject().value(QStringLiteral("angleUnit")).toString();
    const auto rows = json.value(QStringLiteral("expressions"));
    auto entries = rows.toArray();
    const auto chart = json.value(QStringLiteral("view"));
    const int focus = json.value(QStringLiteral("focusedExpression")).toInt(-1);
    if (json.value(QLatin1String(SessionJsonKeys::Schema)).toString() != QLatin1String(SessionJsonKeys::SchemaDialect)
        || json.value(QLatin1String(SessionJsonKeys::Id)).toString() != QLatin1String(schemaId)
        || json.value(QLatin1String(SessionJsonKeys::Session)).toString().trimmed().isEmpty()
        || angle.size() != 1 || !AngleMode::isValid(angle.front().toLatin1())
        || !rows.isArray() || !chart.isObject() || focus < 0 || focus >= qMax(1, entries.size()))
        return false;
    for (int i = 0; i < entries.size(); ++i) {
        auto row = entries.at(i).toObject();
        if (!row.value(QStringLiteral("expression")).isString() || !row.value(QStringLiteral("visible")).isBool())
            return false;
        for (const char* option : {"directionArrows", "startPoint", "endPoint", "polarRegion"}) {
            const auto flag = row.value(QLatin1String(option));
            if (!flag.isUndefined() && !flag.isBool())
                return false;
        }
        const auto opacity = row.value(QStringLiteral("fillOpacity"));
        if (!opacity.isUndefined() && (opacity.toDouble(-1) < 0 || opacity.toDouble() > 1))
            return false;
        const auto width = row.value(QStringLiteral("lineWidth"));
        if (!width.isUndefined() && (width.toDouble(-1) < 0.5 || width.toDouble() > 12))
            return false;
        // Imported plots may explicitly specify the current default.
        if (width.toDouble() == defaultLineWidth) {
            row.remove(QStringLiteral("lineWidth"));
            entries.replace(i, row);
        }
    }
    angleUnit = angle.front().toLatin1();
    expressions = entries;
    view = chart.toObject();
    focusedExpression = focus;
    return true;
}
