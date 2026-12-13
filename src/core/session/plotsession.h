// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_PLOTSESSION_H
#define CORE_PLOTSESSION_H

#include "base/anglemode.h"

#include <QJsonArray>
#include <QJsonObject>

struct PlotSession {
    static constexpr auto schemaId = "https://speedcrunch.org/schemas/plot-v1.schema.json";

    static constexpr double defaultLineWidth = 2;

    QJsonArray expressions;
    QJsonObject view;
    int focusedExpression = 0;
    char angleUnit = AngleMode::Default;

    QJsonObject toJson(const QString& name) const;
    bool fromJson(const QJsonObject& json);
};

#endif
