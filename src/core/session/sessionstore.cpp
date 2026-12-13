// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/session/sessionstore.h"

#include "core/session/session.h"
#include "core/session/sessionjsonkeys.h"
#include "core/settings/settings.h"
#include "base/startupdiagnostics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace SessionStore {
namespace {

bool directoryIsEmpty(const QString& path)
{
    const QDir dir(path);
    return !dir.exists()
        || dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty();
}

FileReadResult validateHeader(const QJsonDocument& doc, bool allowPlot = false)
{
    if (!doc.isObject())
        return {{}, ReadError::NotAnObject, {}};

    QJsonObject json = doc.object();
    if (json.contains(QLatin1String("scheme")))
        return {{}, ReadError::ObsoleteFormat, {}};

    const QJsonValue schema = json.value(QLatin1String(SessionJsonKeys::Schema));
    if (!schema.isString())
        return {{}, ReadError::MissingSchema, {}};
    if (schema.toString() != QLatin1String(SessionJsonKeys::SchemaDialect))
        return {{}, ReadError::UnsupportedSchema, schema.toString()};

    const QJsonValue schemaId = json.value(QLatin1String(SessionJsonKeys::Id));
    if (!schemaId.isString())
        return {{}, ReadError::MissingId, {}};
    if (schemaId.toString() != QLatin1String(SessionJsonKeys::SchemaId)
        && !(allowPlot && schemaId.toString() == QLatin1String(PlotSession::schemaId)))
        return {{}, ReadError::UnsupportedId, schemaId.toString()};

    return {std::move(json), ReadError::None, {}};
}

QMutex& asyncSessionIoMutex()
{
    static QMutex mutex;
    return mutex;
}

QString savePath(const QString& filePath)
{
    return QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
}

class SaveOrder {
public:
    struct Ticket {
        QString path;
        quint64 generation;
    };

    Ticket begin(const QString& filePath);
    bool isCurrent(const Ticket& ticket);
    void discard(const Ticket& ticket);
    bool commit(const Ticket& ticket, QSaveFile& file);
    bool remove(const QString& filePath);

private:
    QMutex m_mutex;
    QHash<QString, quint64> m_pending;
    quint64 m_nextGeneration = 0;
};

SaveOrder& saveOrder()
{
    static SaveOrder order;
    return order;
}

QList<QThread*>& asyncSessionIoThreads()
{
    static QList<QThread*> threads;
    return threads;
}

void unregisterAsyncSessionIoThread(QThread* thread)
{
    QMutexLocker locker(&asyncSessionIoMutex());
    asyncSessionIoThreads().removeAll(thread);
}

template <class Snapshot>
WriteResult writeAtomic(const QString& filePath, const SaveOrder::Ticket& ticket,
                        const Snapshot& snapshot,
                        QJsonDocument::JsonFormat format = QJsonDocument::Compact)
{
    SaveOrder& order = saveOrder();
    if (!order.isCurrent(ticket))
        return WriteResult::WriteFailed;

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        order.discard(ticket);
        return WriteResult::OpenFailed;
    }
    const QByteArray data = QJsonDocument(snapshot()).toJson(format);
    if (file.write(data) != data.size()) {
        order.discard(ticket);
        return WriteResult::WriteFailed;
    }
    return order.commit(ticket, file) ? WriteResult::Saved : WriteResult::WriteFailed;
}

SaveOrder::Ticket SaveOrder::begin(const QString& filePath)
{
    const QString path = savePath(filePath);
    QMutexLocker locker(&m_mutex);
    const quint64 generation = ++m_nextGeneration;
    m_pending.insert(path, generation);
    return {path, generation};
}

bool SaveOrder::isCurrent(const Ticket& ticket)
{
    QMutexLocker locker(&m_mutex);
    return m_pending.value(ticket.path) == ticket.generation;
}

void SaveOrder::discard(const Ticket& ticket)
{
    QMutexLocker locker(&m_mutex);
    if (m_pending.value(ticket.path) == ticket.generation)
        m_pending.remove(ticket.path);
}

bool SaveOrder::commit(const Ticket& ticket, QSaveFile& file)
{
    // Keep the order check and file replacement under the same lock.
    QMutexLocker locker(&m_mutex);
    if (m_pending.value(ticket.path) != ticket.generation)
        return false;
    m_pending.remove(ticket.path);
    return file.commit();
}

bool SaveOrder::remove(const QString& filePath)
{
    const QString path = savePath(filePath);
    QMutexLocker locker(&m_mutex);
    if (!QFile::remove(filePath) && QFileInfo::exists(filePath))
        return false;
    m_pending.remove(path);
    return true;
}

} // namespace

QString sessionsPath()
{
    return QDir(Settings::getDataPath()).filePath(QStringLiteral("sessions"));
}

QString plotsPath()
{
    return QDir(Settings::getDataPath()).filePath(QStringLiteral("plots"));
}

bool ensureSessionsPath()
{
    QDir dir;
    return dir.mkpath(sessionsPath());
}

QString normalizedSessionName(QString name)
{
    name = name.trimmed();
    return name.isEmpty()
        ? QLatin1String(SessionJsonKeys::SessionValueMain)
        : name;
}

QString sessionFileBaseName(QString sessionName)
{
    sessionName = normalizedSessionName(sessionName);

    QString safeName;
    safeName.reserve(sessionName.size());
    for (const QChar ch : sessionName) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_') || ch == QLatin1Char(' '))
            safeName.append(ch);
        else
            safeName.append(QLatin1Char('_'));
    }

    const QString trimmedSafeName = safeName.trimmed();
    return trimmedSafeName.isEmpty()
        ? QLatin1String(SessionJsonKeys::SessionValueMain)
        : trimmedSafeName;
}

QString sessionFileName(const QString& sessionName)
{
    return sessionFileBaseName(sessionName) + QLatin1String(".json");
}

QString savedSessionFilePath(const QString& key, const QString& fileName)
{
    const QDir folder(SessionKey::isPlot(key) ? plotsPath() : sessionsPath());
    return folder.filePath(fileName.isEmpty() ? sessionFileName(SessionKey::name(key)) : QFileInfo(fileName).fileName());
}

QString sessionFilePath(const QString& key)
{
    QDir().mkpath(SessionKey::isPlot(key) ? plotsPath() : sessionsPath());
    return savedSessionFilePath(key, QString());
}

bool sessionFileExists(const QString& filePath)
{
    return QFileInfo::exists(filePath);
}

bool removeSessionFile(const QString& filePath)
{
    return saveOrder().remove(filePath);
}

bool sameSessionFile(const QString& firstPath, const QString& secondPath)
{
    return QFileInfo(firstPath) == QFileInfo(secondPath);
}

bool loadedSessionNameExists(const QHash<QString, Session*>& sessions, const QString& name)
{
    for (const QString& existingName : sessions.keys()) {
        if (existingName.compare(name, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString firstAvailableUntitledSessionName(const QHash<QString, Session*>& sessions)
{
    for (int number = 1; number < (std::numeric_limits<int>::max)(); ++number) {
        const QString name = QStringLiteral("Untitled-%1").arg(number);
        if (!loadedSessionNameExists(sessions, name) && !QFileInfo::exists(sessionFilePath(name)))
            return name;
    }

    return QStringLiteral("Untitled");
}

QString firstAvailableImportedSessionName(const QString& preferredName, const QHash<QString, Session*>& sessions, bool plot)
{
    const QString baseName = normalizedSessionName(preferredName);
    const auto isAvailable = [&sessions, plot](const QString& title) {
        const QString name = SessionKey::make(title, plot);
        return !loadedSessionNameExists(sessions, name) && !QFileInfo::exists(sessionFilePath(name));
    };

    if (isAvailable(baseName))
        return baseName;

    for (int number = 2; number < (std::numeric_limits<int>::max)(); ++number) {
        const QString candidate = QStringLiteral("%1 (%2)").arg(baseName).arg(number);
        if (isAvailable(candidate))
            return candidate;
    }

    return firstAvailableUntitledSessionName(sessions);
}

int untitledSessionNumber(const QString& name)
{
    static const QString prefix = QStringLiteral("Untitled-");
    if (!name.startsWith(prefix, Qt::CaseInsensitive))
        return -1;

    bool ok = false;
    const int number = name.mid(prefix.size()).toInt(&ok);
    return ok && number > 0 ? number : -1;
}

void migrateLegacyHistoryIfNeeded()
{
    const QDir dataDir(Settings::getDataPath());
    const QString legacyPath = dataDir.filePath(QStringLiteral("history.json"));
    QFile legacyFile(legacyPath);
    if (!legacyFile.exists())
        return;

    const QString sessionDirPath = sessionsPath();
    const QFileInfo sessionDirInfo(sessionDirPath);
    const bool shouldMigrate = !sessionDirInfo.exists()
        || (sessionDirInfo.isDir() && directoryIsEmpty(sessionDirPath));
    if (!shouldMigrate)
        return;

    if (!legacyFile.open(QIODevice::ReadOnly))
        return;

    const QByteArray data = legacyFile.readAll();
    legacyFile.close();
    FileReadResult result = validateHeader(QJsonDocument::fromJson(data));
    if (result.error != ReadError::None)
        return;

    if (!ensureSessionsPath())
        return;

    QJsonObject sessionJson = std::move(result.json);
    const QHash<QString, Session*> loadedSessions;
    const QString sessionName = firstAvailableUntitledSessionName(loadedSessions);
    sessionJson[QLatin1String(SessionJsonKeys::Session)] = sessionName;
    if (!Session::isValidJson(sessionJson))
        return;

    if (writeSessionJsonToFile(sessionJson, sessionFilePath(sessionName)) == WriteResult::Saved)
        legacyFile.remove();
}

FileReadResult readSessionFile(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {{}, ReadError::OpenFailed, {}};

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return {{}, ReadError::InvalidJson, parseError.errorString()};

    FileReadResult result = validateHeader(doc, true);
    if (result.error != ReadError::None)
        return result;

    const QJsonValue name = result.json.value(QLatin1String(SessionJsonKeys::Session));
    if (!name.isString())
        return {{}, ReadError::MissingName, {}};
    if (name.toString().trimmed().isEmpty())
        return {{}, ReadError::EmptyName, {}};
    return result;
}

bool readValidSessionJson(const QString& filePath, QJsonObject* json, bool plot)
{
    FileReadResult result = readSessionFile(filePath);
    if (result.error != ReadError::None)
        return false;
    const auto id = result.json.value(QLatin1String(SessionJsonKeys::Id)).toString();
    if (plot != (id == QLatin1String(PlotSession::schemaId)) || (plot && !Session::isValidJson(result.json)))
        return false;
    if (json != nullptr)
        *json = std::move(result.json);
    return true;
}

QList<Entry> savedSessions()
{
    migrateLegacyHistoryIfNeeded();
    ensureSessionsPath();

    QList<Entry> entries;

    for (bool plot : {false, true}) {
        const QDir dir(plot ? plotsPath() : sessionsPath());
        const auto files = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files | QDir::Readable,
                                             QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& file : files) {
            QJsonObject json;
            if (!readValidSessionJson(file.absoluteFilePath(), &json, plot))
                continue;
            const QString name = normalizedSessionName(json.value(QLatin1String(SessionJsonKeys::Session)).toString());
            entries.append({SessionKey::make(name, plot), file.lastModified(), std::move(json)});
        }
    }
    return entries;
}

ReadFilesResult readSessionFiles(const QList<File>& files, const QStringList& shownNames,
                                 bool restoreHistory)
{
    ReadFilesResult result;
    // Each file is independent, so read and parse them on several
    // threads. Large sessions spend most of their restore time here.
    const int specCount = int(files.size());
    std::vector<QJsonObject> parsedJsons(specCount);
    std::vector<char> validJsons(specCount, 0);
    std::vector<char> readJsons(specCount, 0);
    const auto readSpecs = [&files, &parsedJsons, &validJsons, &readJsons, restoreHistory](const QList<int>& specs) {
        if (specs.isEmpty())
            return;
        std::atomic_int nextSpec{0};
        const int count = int(specs.size());
        const auto readNext = [&]() {
            for (int i = nextSpec++; i < count; i = nextSpec++) {
                StartupDiagnostics::Scope fileTiming("Read and parse session JSON");
                const int spec = specs.at(i);
                readJsons[spec] = 1;
                const File& file = files.at(spec);
                QJsonObject& json = parsedJsons[spec];
                const bool plot = SessionKey::isPlot(file.name);
                if (!readValidSessionJson(file.path, &json, plot))
                    continue;
                if (!restoreHistory)
                    json.remove(QLatin1String(SessionJsonKeys::History));
                json.insert(QLatin1String(SessionJsonKeys::Session), SessionKey::name(file.name));
                validJsons[spec] = plot || Session::isValidJson(json);
            }
        };
        // A few readers give most of the gain. More threads mostly contend
        // for the allocator and slow the UI thread, so leave one core for it.
        const int readerCount = qBound(1, qMin(QThread::idealThreadCount() - 1, 4), count);
        std::vector<std::unique_ptr<QThread>> readers;
        for (int i = 1; i < readerCount; ++i) {
            readers.emplace_back(QThread::create(readNext));
            readers.back()->start();
        }
        readNext();
        for (const auto& reader : readers)
            reader->wait();
    };

    QList<int> shownSpecs;
    QList<int> hiddenSpecs;
    for (int i = 0; i < specCount; ++i) {
        if (SessionKey::isPlot(files.at(i).name) || shownNames.contains(files.at(i).name, Qt::CaseInsensitive))
            shownSpecs.append(i);
        else
            hiddenSpecs.append(i);
    }
    readSpecs(shownSpecs);
    // A pane whose selected file cannot be restored shows another of its tabs
    // instead, so read them all as before.
    const bool shownFilesValid = std::all_of(shownSpecs.cbegin(), shownSpecs.cend(),
                                             [&validJsons](int i) { return validJsons[i] != 0; });
    if (!shownFilesValid)
        readSpecs(hiddenSpecs);

    for (int i = 0; i < specCount; ++i) {
        const File& spec = files.at(i);
        if (!readJsons[i]) {
            result.unread.insert(spec.name, spec.path);
        } else if (validJsons[i]) {
            result.json.insert(spec.name, parsedJsons[i]);
        }
    }
    return result;
}

WriteResult writeSessionJsonToFile(const QJsonObject& json, const QString& filePath)
{
    const auto ticket = saveOrder().begin(filePath);
    return writeAtomic(filePath, ticket, [&json]() { return json; });
}

bool exportSessionJson(const QString& filePath, const std::function<QJsonObject()>& snapshot)
{
    const auto ticket = saveOrder().begin(filePath);
    return writeAtomic(filePath, ticket, snapshot, QJsonDocument::Indented) == WriteResult::Saved;
}

void startFileWorker(std::function<void()> work)
{
    QThread* thread = QThread::create(std::move(work));
    {
        QMutexLocker locker(&asyncSessionIoMutex());
        asyncSessionIoThreads().append(thread);
    }
    QObject::connect(thread, &QThread::finished, thread, [thread]() {
        unregisterAsyncSessionIoThread(thread);
        thread->deleteLater();
    });
    thread->start();
}

void saveSessionAsync(QJsonObject json, const QString& filePath)
{
    const auto ticket = saveOrder().begin(filePath);
    startFileWorker([json = std::move(json), filePath, ticket]() {
        writeAtomic(filePath, ticket, [&json]() { return json; });
    });
}

void waitForAsyncSessionIo()
{
    while (true) {
        QList<QThread*> threads;
        {
            QMutexLocker locker(&asyncSessionIoMutex());
            threads = asyncSessionIoThreads();
        }
        if (threads.isEmpty())
            return;

        for (QThread* thread : threads) {
            if (thread != nullptr) {
                thread->wait();
                unregisterAsyncSessionIoThread(thread);
            }
        }
    }
}

} // namespace SessionStore
