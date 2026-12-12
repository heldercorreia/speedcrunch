// SPDX-FileCopyrightText: 2007-2010, 2013-2016, 2018, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/settings/settingsstorage.h"
#include "core/settings/settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

#ifdef Q_OS_WIN
# define WIN32_LEAN_AND_MEAN
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# include <windows.h>
# include <shlobj.h>
#endif

namespace {

#if defined(SPEEDCRUNCH_PORTABLE) && !defined(SPEEDCRUNCH_UI_TEST)
QString portableStoragePath()
{
    QDir directory(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    // Keep writable data outside the signed application bundle.
    QDir bundle(directory);
    if (bundle.dirName() == QLatin1String("MacOS")
            && bundle.cdUp() && bundle.dirName() == QLatin1String("Contents")
            && bundle.cdUp() && bundle.dirName().endsWith(QLatin1String(".app"), Qt::CaseInsensitive)) {
        directory = bundle;
        directory.cdUp();
    }
    return directory.filePath(QStringLiteral("SpeedCrunch-data"));
#else
    return directory.absolutePath();
#endif
}

#endif
} // namespace

#ifdef SPEEDCRUNCH_UI_TEST
static QString uiTestStoragePath(const QString& directory)
{
    const QString root = QString::fromUtf8(qgetenv("SPEEDCRUNCH_UI_TEST_STORAGE"));
    if (root.isEmpty())
        qFatal("UI tests must initialize UiTestFixture before accessing settings.");
    return QDir(root).filePath(directory);
}
#endif

QString Settings::getConfigPath()
{
#ifdef SPEEDCRUNCH_UI_TEST
    return uiTestStoragePath(QStringLiteral("config"));
#elif defined(SPEEDCRUNCH_PORTABLE)
    return portableStoragePath();
#elif defined(Q_OS_WIN)
    // On Windows, use AppData/Roaming/SpeedCrunch, the same path as getDataPath.
    return getDataPath();
#else
    // Everywhere else, use `QStandardPaths::ConfigLocation`/SpeedCrunch:
    // * OSX: ~/Library/Preferences/SpeedCrunch
    // * Linux: ~/.config/SpeedCrunch
    return QString("%1/%2").arg(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation),
                                QCoreApplication::applicationName());
#endif
}

QString Settings::getDataPath()
{
#ifdef SPEEDCRUNCH_UI_TEST
    return uiTestStoragePath(QStringLiteral("data"));
#elif defined(SPEEDCRUNCH_PORTABLE)
    return portableStoragePath();
#elif QT_VERSION >= QT_VERSION_CHECK(5, 4, 0)
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#elif defined(Q_OS_WIN)
    // We can't use AppDataLocation, so we simply use the Win32 API to emulate it.
    WCHAR w32path[MAX_PATH];
    HRESULT result = SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, w32path);
    Q_ASSERT(SUCCEEDED(result));
    QString path = QString::fromWCharArray(w32path);
    QString orgName = QCoreApplication::organizationName();
    QString appName = QCoreApplication::applicationName();
    if (!orgName.isEmpty()) {
        path.append('\\');
        path.append(orgName);
    }
    if (!appName.isEmpty()) {
        path.append('\\');
        path.append(appName);
    }
    return QDir::fromNativeSeparators(path);
#else
    // Any non-Windows with Qt < 5.4. Since DataLocation and AppDataLocation are
    // equivalent outside of Windows, that should be fine.
    return QStandardPaths::writableLocation(QStandardPaths::DataLocation);
#endif
}

QString Settings::getCachePath()
{
#ifdef SPEEDCRUNCH_UI_TEST
    return uiTestStoragePath(QStringLiteral("cache"));
#elif defined(SPEEDCRUNCH_PORTABLE)
    return portableStoragePath();
#else
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#endif
}

bool Settings::preparePortableStorage(QString* errorMessage)
{
#if defined(SPEEDCRUNCH_PORTABLE) && defined(Q_OS_MACOS) && !defined(SPEEDCRUNCH_UI_TEST)
    const QString path = portableStoragePath();
    if (!QDir().mkpath(path)) {
        *errorMessage = QObject::tr("Could not create %1.").arg(path);
        return false;
    }

    QTemporaryFile probe(QDir(path).filePath(QStringLiteral(".write-check-XXXXXX")));
    if (!probe.open() || probe.write("1", 1) != 1 || !probe.flush()) {
        *errorMessage = probe.errorString();
        return false;
    }
#else
    Q_UNUSED(errorMessage);
#endif
    return true;
}


QSettings* SettingsStorage::openLegacySettings(const QString& name)
{
#if defined(SPEEDCRUNCH_PORTABLE) || defined(SPEEDCRUNCH_UI_TEST)
    // This is the same as the new path, but let's cut down. UI tests must
    // never copy or remove the user's own legacy settings.
    return new QSettings(Settings::getConfigPath() + "/" + name + ".ini", QSettings::IniFormat);
#else
    return new QSettings(QSettings::NativeFormat, QSettings::UserScope, name, name);
#endif
}
