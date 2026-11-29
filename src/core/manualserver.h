// SPDX-FileCopyrightText: 2016, 2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_MANUALSERVER_H
#define CORE_MANUALSERVER_H

#include <QJsonObject>
#include <QList>
#include <QUrl>

struct ManualSearchResult {
    QUrl url;
    QString title;
    QString page;
    QString snippet;
};

class ManualServer {
public:
    static ManualServer* instance();
    static bool isManualUrl(const QUrl& url);
    static QByteArray fileData(const QUrl& url);

    QUrl homePage() const;
    QUrl faqPage() const;
    QUrl settingsPage() const;
    QUrl localizedPage(const QUrl& url) const;
    QUrl urlForKeyword(const QString& keyword);
    QList<ManualSearchResult> search(const QString& query, qsizetype limit = -1);

private:
    struct SearchEntry {
        QString target;
        QString title;
        QString page;
        QString text;
    };

    ManualServer() = default;
    Q_DISABLE_COPY(ManualServer)

    void loadSearchIndex(const QString& language);

    QString m_identifierLanguage;
    QJsonObject m_identifiers;
    QString m_searchLanguage;
    QList<SearchEntry> m_searchIndex;
};

#endif // CORE_MANUALSERVER_H
