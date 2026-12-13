// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_SESSIONSTORE_H
#define CORE_SESSIONSTORE_H

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QStringList>

#include <functional>

class Session;

namespace SessionStore {

enum class ReadError {
    None,
    OpenFailed,
    InvalidJson,
    NotAnObject,
    ObsoleteFormat,
    MissingSchema,
    UnsupportedSchema,
    MissingId,
    UnsupportedId,
    MissingName,
    EmptyName
};

struct FileReadResult {
    QJsonObject json;
    ReadError error = ReadError::None;
    QString detail;
};

struct Entry {
    QString key;
    QDateTime modified;
    QJsonObject json;
};

struct File {
    QString name;
    QString path;
};

struct ReadFilesResult {
    QHash<QString, QJsonObject> json;
    QHash<QString, QString> unread;
};

enum class WriteResult { Saved, OpenFailed, WriteFailed };

QString sessionsPath();
QString plotsPath();
bool ensureSessionsPath();
QString normalizedSessionName(QString name);
QString sessionFileBaseName(QString sessionName);
QString sessionFileName(const QString& sessionName);
QString sessionFilePath(const QString& sessionName);
QString savedSessionFilePath(const QString& sessionName, const QString& fileName);
bool sessionFileExists(const QString& filePath);
bool removeSessionFile(const QString& filePath);
bool sameSessionFile(const QString& firstPath, const QString& secondPath);

bool loadedSessionNameExists(const QHash<QString, Session*>& sessions, const QString& name);
QString firstAvailableUntitledSessionName(const QHash<QString, Session*>& sessions);
QString firstAvailableImportedSessionName(const QString& preferredName,
                                          const QHash<QString, Session*>& sessions, bool plot = false);
int untitledSessionNumber(const QString& name);

void migrateLegacyHistoryIfNeeded();
FileReadResult readSessionFile(const QString& filePath);
bool readValidSessionJson(const QString& filePath, QJsonObject* json, bool plot = false);
QList<Entry> savedSessions();
ReadFilesResult readSessionFiles(const QList<File>& files, const QStringList& shownNames,
                                 bool restoreHistory);

WriteResult writeSessionJsonToFile(const QJsonObject& json, const QString& filePath);
bool exportSessionJson(const QString& filePath, const std::function<QJsonObject()>& snapshot);
void saveSessionAsync(QJsonObject json, const QString& filePath);
void startFileWorker(std::function<void()> work);
void waitForAsyncSessionIo();

} // namespace SessionStore

#endif
