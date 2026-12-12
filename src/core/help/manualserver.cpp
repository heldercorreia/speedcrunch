// SPDX-FileCopyrightText: 2016, 2021-2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/help/manualserver.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>

#include <algorithm>
#include <utility>

namespace {

const auto FallbackLanguage = QLatin1String("en_US");

QUrl languageRoot(const QString& language)
{
    return QUrl(QStringLiteral("qrc:/manual/%1/").arg(language));
}

QString resourcePath(const QUrl& url)
{
    return QStringLiteral(":") + url.path();
}

QString manualLanguage()
{
    QString requested = Settings::instance()->language;
    if (requested == QLatin1String("C"))
        requested = QLocale().name();
    QStringList candidates{requested};
    candidates += QLocale(QLocale(requested).language()).uiLanguages();
    for (QString& language : candidates) {
        language.replace(u'-', u'_');
        const QUrl home = languageRoot(language).resolved(QUrl(QStringLiteral("introduction.html")));
        if (QFile::exists(resourcePath(home)))
            return language;
    }
    return FallbackLanguage;
}

QUrl manualPage(const QUrl& target)
{
    const QString language = manualLanguage();
    const QUrl page = languageRoot(language).resolved(target);
    if (QFile::exists(resourcePath(page)))
        return page;
    if (language != FallbackLanguage) {
        const QUrl fallback = languageRoot(FallbackLanguage).resolved(target);
        if (QFile::exists(resourcePath(fallback)))
            return fallback;
    }
    return {};
}

QJsonDocument readIndex(const QString& language, const QString& fileName)
{
    const QUrl url = languageRoot(language).resolved(QUrl(fileName));
    return QJsonDocument::fromJson(ManualServer::fileData(url));
}

qsizetype findTerm(const QString& text, const QString& term)
{
    qsizetype position = text.indexOf(term, 0, Qt::CaseInsensitive);
    while (position > 0 && text.at(position - 1).isLetterOrNumber())
        position = text.indexOf(term, position + 1, Qt::CaseInsensitive);
    return position;
}

int searchRank(const QString& title, const QString& page, const QString& text,
               const QString& phrase, const QStringList& terms)
{
    const qsizetype arguments = title.indexOf(u'(');
    if (title.compare(phrase, Qt::CaseInsensitive) == 0
        || (arguments > 0 && QStringView(title).first(arguments).compare(phrase, Qt::CaseInsensitive) == 0))
        return 4;
    if (findTerm(title, phrase) >= 0)
        return 3;
    if (findTerm(text, phrase) >= 0)
        return 2;

    bool matchesEntry = false;
    for (const QString& term : terms) {
        if (findTerm(title, term) >= 0 || findTerm(text, term) >= 0)
            matchesEntry = true;
        else if (findTerm(page, term) < 0)
            return -1;
    }
    return matchesEntry ? 1 : -1;
}

QString searchSnippet(const QString& text, const QString& phrase, const QStringList& terms)
{
    constexpr qsizetype SnippetLength = 150;
    if (text.size() <= SnippetLength)
        return text;

    qsizetype hit = findTerm(text, phrase);
    if (hit < 0) {
        for (const QString& term : terms) {
            hit = findTerm(text, term);
            if (hit >= 0)
                break;
        }
    }
    qsizetype start = qMax<qsizetype>(0, hit - 35);
    if (start > 0) {
        const qsizetype word = text.indexOf(u' ', start);
        if (word >= 0 && word < hit)
            start = word + 1;
    }
    qsizetype end = start + SnippetLength;
    if (end < text.size()) {
        const qsizetype word = text.lastIndexOf(u' ', end);
        if (word > hit && word > start)
            end = word;
    }
    QString snippet = text.mid(start, end - start);
    if (start > 0)
        snippet.prepend(UnicodeChars::HorizontalEllipsis);
    if (end < text.size())
        snippet.append(UnicodeChars::HorizontalEllipsis);
    return snippet;
}

} // namespace

ManualServer* ManualServer::instance()
{
    static ManualServer server;
    return &server;
}

bool ManualServer::isManualUrl(const QUrl& url)
{
    return url.scheme() == QLatin1String("qrc") && url.host().isEmpty()
        && url.adjusted(QUrl::NormalizePathSegments).path().startsWith(QLatin1String("/manual/"));
}

QByteArray ManualServer::fileData(const QUrl& url)
{
    if (!isManualUrl(url))
        return {};
    QFile file(resourcePath(url));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QUrl ManualServer::homePage() const
{
    return manualPage(QUrl(QStringLiteral("introduction.html#index-0")));
}

QUrl ManualServer::faqPage() const
{
    return manualPage(QUrl(QStringLiteral("faq.html")));
}

QUrl ManualServer::settingsPage() const
{
    return manualPage(QUrl(QStringLiteral("userguide/interface.html#settings")));
}

QUrl ManualServer::localizedPage(const QUrl& url) const
{
    if (!isManualUrl(url))
        return homePage();
    QUrl target(url.path(QUrl::FullyEncoded).section(u'/', 3));
    target.setFragment(url.fragment());
    return manualPage(target);
}

QUrl ManualServer::urlForKeyword(const QString& keyword)
{
    if (keyword.isEmpty())
        return {};
    const QString language = manualLanguage();
    if (m_identifierLanguage != language) {
        m_identifiers = readIndex(language, QStringLiteral("identifiers.json")).object();
        m_identifierLanguage = language;
    }
    QString target = m_identifiers.value(QStringLiteral("constant.") + keyword).toString();
    if (target.isEmpty())
        target = m_identifiers.value(QStringLiteral("function.") + keyword).toString();
    return target.isEmpty() ? QUrl{} : manualPage(QUrl(target));
}

void ManualServer::loadSearchIndex(const QString& language)
{
    if (m_searchLanguage == language)
        return;
    const QJsonArray entries = readIndex(language, QStringLiteral("search.json")).array();
    m_searchIndex.clear();
    m_searchIndex.reserve(entries.size());
    for (const QJsonValue& value : entries) {
        const QJsonObject entry = value.toObject();
        m_searchIndex.append({entry.value(QStringLiteral("target")).toString(),
                              entry.value(QStringLiteral("title")).toString(),
                              entry.value(QStringLiteral("page")).toString(),
                              entry.value(QStringLiteral("text")).toString()});
    }
    m_searchLanguage = language;
}

QList<ManualSearchResult> ManualServer::search(const QString& query, qsizetype limit)
{
    QString phrase = query.simplified();
    if (phrase.endsWith(QLatin1String("()")) && !phrase.contains(u' '))
        phrase.chop(2);
    if (phrase.isEmpty() || limit == 0)
        return {};

    const QString language = manualLanguage();
    loadSearchIndex(language);
    const QStringList terms = phrase.split(u' ');
    struct Match {
        const SearchEntry* entry;
        int rank;
    };
    QList<Match> matches;
    for (const SearchEntry& entry : std::as_const(m_searchIndex)) {
        const int rank = searchRank(entry.title, entry.page, entry.text, phrase, terms);
        if (rank >= 0)
            matches.append({&entry, rank});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const Match& a, const Match& b) {
        return a.rank > b.rank;
    });
    if (limit > 0 && matches.size() > limit)
        matches.resize(limit);

    const QUrl root = languageRoot(language);
    QList<ManualSearchResult> results;
    results.reserve(matches.size());
    for (const Match& match : std::as_const(matches)) {
        const SearchEntry& entry = *match.entry;
        results.append({root.resolved(QUrl(entry.target)), entry.title, entry.page,
                        searchSnippet(entry.text, phrase, terms)});
    }
    return results;
}
