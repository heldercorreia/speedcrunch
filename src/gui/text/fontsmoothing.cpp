// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/text/fontsmoothing.h"
#include "gui/text/uilanguagefont.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QByteArray>
#include <QList>
#include <QPair>
#include <QTextStream>
#include <QTimer>

#include <windows.h>

namespace FontSmoothing {

namespace {

// PreferAntialias asks for antialiasing even when the system turns it off.
constexpr int AntialiasFlags = QFont::NoAntialias | QFont::NoSubpixelAntialias | QFont::PreferAntialias;

struct State {
    Mode launch = Mode::Platform;
    Mode applied = Mode::Platform;
    bool launched = false;
    bool changedFonts = false; // Whether a mode other than Platform was applied.
};

State& state()
{
    static State instance;
    return instance;
}

// Settings changes reach every top-level window, so one change can arrive
// several times. Read the setting once, after the messages.
class SettingChangeFilter : public QAbstractNativeEventFilter {
public:
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr*) override
    {
        if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG")
            return false;
        const MSG* msg = static_cast<const MSG*>(message);
        if (msg->message != WM_SETTINGCHANGE || m_pending)
            return false;
        m_pending = true;
        QTimer::singleShot(0, qApp, [this]() {
            m_pending = false;
            applyToApplication();
        });
        return false;
    }

private:
    bool m_pending = false;
};

} // namespace

Mode modeFor(bool smoothingEnabled, unsigned smoothingType)
{
    if (!smoothingEnabled)
        return Mode::Off;
    // FE_FONTSMOOTHINGCLEARTYPE. Windows reports FE_FONTSMOOTHINGSTANDARD (1)
    // for grayscale antialiasing.
    return smoothingType == 2 ? Mode::ClearType : Mode::Grayscale;
}

Mode systemMode()
{
    BOOL enabled = TRUE;
    UINT type = 0;
    if (!SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &enabled, 0)
        || !SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0))
        return Mode::Platform;
    return modeFor(enabled != FALSE, type);
}

Mode launchMode()
{
    return state().launch;
}

Mode appliedMode()
{
    return state().applied;
}

QFont::StyleStrategy strategyFor(Mode mode, QFont::StyleStrategy strategy)
{
    int result = strategy & ~AntialiasFlags;
    if (mode == Mode::Off)
        result |= QFont::NoAntialias;
    else if (mode == Mode::Grayscale)
        result |= QFont::NoSubpixelAntialias;
    return QFont::StyleStrategy(result);
}

QFont withMode(QFont font, Mode mode)
{
    font.setStyleStrategy(strategyFor(mode, font.styleStrategy()));
    // setStyleStrategy() marks the strategy as chosen for this font. Clear
    // that, so fonts resolved against this one still take their parent's.
    font.setResolveMask(font.resolveMask() & ~uint(QFont::StyleStrategyResolved));
    return font;
}

QFont followingSystem(const QFont& font)
{
    return withMode(font, Mode::Platform);
}

bool applyToApplication(Mode mode)
{
    State& s = state();
    if (!s.launched) {
        s.launched = true;
        s.launch = mode;
    }
    s.applied = mode;
    // Leave the platform fonts alone, unless this app changed them before.
    if (mode == Mode::Platform && !s.changedFonts)
        return false;
    if (!qobject_cast<QApplication*>(QCoreApplication::instance()))
        return false;
    if (mode != Mode::Platform)
        s.changedFonts = true;

    const auto differs = [mode](const QFont& font) {
        return font.styleStrategy() != strategyFor(mode, font.styleStrategy());
    };
    // Read the class fonts first. Setting the application font clears them.
    const QFont applicationFont = QApplication::font();
    bool changed = differs(applicationFont);
    QList<QPair<QByteArray, QFont>> classFonts;
    for (const QByteArray& name : UiLanguageFont::Detail::widgetClasses()) {
        const QFont font = QApplication::font(name.constData());
        if (font == applicationFont)
            continue;
        classFonts.append({name, font});
        changed = changed || differs(font);
    }
    if (!changed)
        return false;

    QApplication::setFont(withMode(applicationFont, mode));
    for (const auto& classFont : classFonts)
        QApplication::setFont(withMode(classFont.second, mode), classFont.first.constData());
    UiLanguageFont::Detail::updateWidgetFonts();
    return true;
}

bool applyToApplication()
{
    return applyToApplication(systemMode());
}

void followSystemChanges()
{
    static SettingChangeFilter* filter = nullptr;
    if (filter != nullptr || qApp == nullptr)
        return;
    filter = new SettingChangeFilter;
    qApp->installNativeEventFilter(filter);
}

QString name(Mode mode)
{
    switch (mode) {
    case Mode::ClearType:
        return QStringLiteral("ClearType");
    case Mode::Grayscale:
        return QStringLiteral("Grayscale");
    case Mode::Off:
        return QStringLiteral("Off");
    case Mode::Platform:
        break;
    }
    return QStringLiteral("Unknown");
}

QString diagnostics()
{
    QString result;
    QTextStream out(&result);
    out << "Font smoothing (system / at launch): " << name(systemMode()) << " / "
        << name(launchMode()) << '\n';
    const int flags = QApplication::font().styleStrategy() & AntialiasFlags;
    out << "Font antialiasing: "
        << ((flags & QFont::NoAntialias) ? "none"
            : (flags & QFont::NoSubpixelAntialias) ? "grayscale" : "default") << '\n';
    return result;
}

} // namespace FontSmoothing
