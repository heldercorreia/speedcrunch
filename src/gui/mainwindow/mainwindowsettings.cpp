// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowdocklayout.h"
#include "gui/mainwindow/mainwindowworkspace.h"

#include "base/multiplicationsign.h"
#include "core/evaluator/evaluator.h"
#include "core/help/manualserver.h"
#include "core/session/userdefinitions.h"
#include "gui/docks/bitfieldwidget.h"
#include "gui/settings/customkeypadpage.h"
#include "gui/editor/editor.h"
#include "gui/settings/fontdialogstyles.h"
#include "gui/settings/keybindingspage.h"
#include "gui/mainwindow/mainwindowregistry.h"
#include "gui/export/pdfsessionexport.h"
#include "gui/mainwindow/windowplatform.h"
#include "gui/display/resultdisplay.h"
#include "gui/settings/resultslotspage.h"
#include "gui/settings/settingsdialog.h"
#include "gui/settings/themesettingspage.h"
#include "gui/settings/userdefinitionspage.h"
#include "math/hmath.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDialog>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QOperatingSystemVersion>
#include <QScrollBar>
#include <QTimer>

#include <algorithm>
#include <type_traits>

using MainWindowRegistry::allMainWindows;
using MainWindowRegistry::lastActiveMainWindow;

namespace {

// The Settings dialog is shared by all windows and shows the settings of the
// window used last.
QPointer<SettingsDialog>& settingsDialogInstance()
{
    static QPointer<SettingsDialog> dialog;
    return dialog;
}

} // namespace

void MainWindow::retranslateSettingsDialog()
{
    // The Settings dialog takes its texts from the menus and the actions. Wait
    // until any change being applied from the dialog has finished.
    if (settingsDialogInstance() != nullptr && settingsDialogInstance()->target() == this) {
        QTimer::singleShot(0, settingsDialogInstance(), [window = QPointer<MainWindow>(this)]() {
            SettingsDialog* dialog = settingsDialogInstance();
            if (window != nullptr && dialog != nullptr && dialog->target() == window)
                window->setSettingsDialogContents(*dialog);
        });
    }
}

void MainWindow::closeSettingsDialog()
{
    // The Settings dialog shows this window. It has no parent on macOS, so
    // it would stay open.
    if (SettingsDialog* dialog = settingsDialogInstance())
        dialog->reject();
}

// The translations as pairs of language name and locale name, in name order.
QList<QPair<QString, QString>> MainWindow::availableLanguages()
{
    QMap<QString, QString> map;

    // List all available translations from the resource files
    QDir localeDir(":/locale/", "*.qm");
    QFileInfoList localeList = localeDir.entryInfoList();
    for (int i = 0; i < localeList.size(); ++i) {
        QFileInfo fileInfo = localeList.at(i);
        QString localeName = fileInfo.baseName();
        QString langName = QLocale(localeName).nativeLanguageName();

        // Kludges for region-specific translations
        if(localeName == "es") langName = QString::fromUtf8("Español (Latinoamérica)");
        if(localeName == "es_ES") langName = QString::fromUtf8("Español (España)");
        if(localeName == "pt_BR") langName = QString::fromUtf8("Português (Brasil)");
        if(localeName == "pt_PT") langName = QString::fromUtf8("Português (Portugal)");

        // The first letter is not always capitalized so force it
        langName[0] = langName[0].toUpper();
        map.insert(langName, localeName);
    }

    QList<QPair<QString, QString>> languages;
    for (auto entry = map.cbegin(); entry != map.cend(); ++entry)
        languages.append({entry.key(), entry.value()});
    return languages;
}

// Returns false when the user cancels.
bool MainWindow::chooseDisplayFont(QWidget* parent, QFont* font)
{
    QFontDialog::FontDialogOptions options;
#if defined(Q_OS_MACOS)
    // QTBUG-151608: macOS 27 breaks the native font panel's OK/Cancel buttons.
    // Revisit this workaround when https://bugreports.qt.io/browse/QTBUG-151608 is fixed upstream.
    if (QOperatingSystemVersion::current()
        >= QOperatingSystemVersion(QOperatingSystemVersion::MacOS, 27)) {
        options |= QFontDialog::DontUseNativeDialog;
    }
#endif
    QFontDialog dialog(parent);
    dialog.setWindowTitle(MainWindow::tr("Editor and Results Font"));
    dialog.setOptions(options);
    FontDialogStyles::install(&dialog, *font);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *font = dialog.selectedFont();
    return true;
}

void MainWindow::showSettingsDialog()
{
    QPointer<SettingsDialog>& dialog = settingsDialogInstance();
    if (dialog == nullptr) {
#if defined(Q_OS_MACOS)
        // On macOS, Qt makes each dialog a panel, and a panel can never become
        // the main window. When another window closes, such as a native
        // file panel, macOS would then bring the calculator window to the
        // front instead of this one. Like the settings windows of other
        // Mac apps, it is a normal window without a parent.
        dialog = new SettingsDialog;
        dialog->setWindowFlags(Qt::Window | Qt::CustomizeWindowHint | Qt::WindowTitleHint
                               | Qt::WindowCloseButtonHint | Qt::WindowMinimizeButtonHint);
#else
        dialog = new SettingsDialog(this);
#endif
        // Closing the Settings dialog never quits SpeedCrunch.
        dialog->setAttribute(Qt::WA_QuitOnClose, false);
        connect(dialog, &QDialog::finished, dialog, [dialog = dialog.data()]() {
            // A new request must not show this dialog while it waits for deletion.
            if (settingsDialogInstance() == dialog)
                settingsDialogInstance() = nullptr;
            dialog->deleteLater();
        });
        connect(dialog, &SettingsDialog::pendingChangesCleared, dialog, []() {
            // No change waits for another window now, so show the window used last.
            if (MainWindow* window = lastActiveMainWindow())
                window->retargetSettingsDialog();
        });
        bindSettingsDialog(dialog);
        if (dialog->parentWidget() == nullptr) {
            // Without a parent, it would open in the middle of the screen.
            dialog->move(geometry().center() - dialog->rect().center());
        }
    } else {
        retargetSettingsDialog();
    }
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::showSettingsPage(const QString& id)
{
    showSettingsDialog();
    if (SettingsDialog* dialog = settingsDialogInstance())
        dialog->showPage(id);
}

void MainWindow::setBitfieldWidth(int width)
{
    if (m_settings->bitfieldWidth == width)
        return;

    m_settings->bitfieldWidth = width;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window && window->m_widgets.bitField)
            window->m_widgets.bitField->setBitWidth(width);
    }
    if (SettingsDialog* dialog = settingsDialogInstance())
        dialog->scheduleRefresh();
}

// Makes the Settings dialog show and change the settings of this window.
void MainWindow::bindSettingsDialog(SettingsDialog* dialog)
{
    if (QObject* previous = dialog->target())
        disconnect(previous, nullptr, dialog, nullptr);
    setSettingsDialogContents(*dialog);
    // Settings can also change from the status bar, menus or shortcuts.
    for (void (MainWindow::*signal)() : {&MainWindow::angleUnitChanged,
                                         &MainWindow::complexNumbersChanged,
                                         &MainWindow::colorSchemeChanged,
                                         &MainWindow::menuAppearanceChanged,
                                         &MainWindow::radixCharacterChanged,
                                         &MainWindow::resultFormatChanged,
                                         &MainWindow::resultPrecisionChanged,
                                         &MainWindow::resultRoundingModeChanged,
                                         &MainWindow::syntaxHighlightingChanged}) {
        connect(this, signal, dialog, &SettingsDialog::scheduleRefresh);
    }
}

void MainWindow::retargetSettingsDialog()
{
    SettingsDialog* dialog = settingsDialogInstance();
    if (dialog == nullptr)
        return;
    if (dialog->target() == this) {
        dialog->setOtherWindowNoteVisible(false);
        return;
    }
    // A change that belongs to one window stays with it until OK, Apply or
    // Cancel. Say so, because the dialog does not show this window.
    if (dialog->hasPendingCurrentWindowChanges()) {
        dialog->setOtherWindowNoteVisible(true);
        return;
    }
    bindSettingsDialog(dialog);
}

// This window closes. Keep the Settings dialog open for the other windows.
void MainWindow::handOverSettingsDialog()
{
    SettingsDialog* dialog = settingsDialogInstance();
    if (dialog == nullptr)
        return;
    MainWindow* next = lastActiveMainWindow();
    if (next == this)
        next = nullptr;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (next == nullptr && window != nullptr && window != this)
            next = window;
    }
    if (next == nullptr)
        return;
    if (dialog->target() == this)
        next->bindSettingsDialog(dialog);
    if (dialog->parentWidget() == this) {
        const QRect geometry = dialog->geometry();
        const bool visible = dialog->isVisible();
        dialog->setParent(next, dialog->windowFlags());
        dialog->setGeometry(geometry);
        if (visible)
            dialog->show();
    }
}

// Dialogs opened from the Settings dialog must stay in front of it.
QWidget* MainWindow::dialogParent()
{
    SettingsDialog* dialog = settingsDialogInstance();
    if (dialog != nullptr && dialog->target() == this && dialog->isActiveWindow())
        return dialog;
    return this;
}

void MainWindow::setSettingsDialogContents(SettingsDialog& dialog)
{
    using Option = SettingsDialog::Option;
    using Kind = SettingsDialog::Option::Kind;
    using Page = SettingsDialog::Page;
    const auto plain = [](const QString& text) { return SettingsDialog::plainText(text); };

    // Labels and check boxes use sentence case, as on every platform, but the
    // menus use title case.

    // A check box for a setting that all windows share.
    const auto toggle = [this, plain](QAction* action, bool Settings::* setting,
                                      const QString& label, bool startsGroup = false) {
        Option option;
        option.kind = Kind::Toggle;
        option.id = action->property("keyBindingId").toString();
        option.label = label;
        // Without a tooltip of its own, an action uses its text.
        if (plain(action->toolTip()) != plain(action->text()))
            option.toolTip = action->toolTip();
        option.startsGroup = startsGroup;
        option.value = [this, setting]() { return QVariant(m_settings->*setting); };
        option.apply = [this, action, setting](const QVariant& value) {
            {
                // Another window can have changed the setting without this action.
                const QSignalBlocker blocker(action);
                action->setChecked(m_settings->*setting);
            }
            action->setChecked(value.toBool());
        };
        return option;
    };
    // A combo box for exclusive actions. The value is the index of an action.
    const auto choice = [plain](const QString& id, const QString& label,
                                const QList<QAction*>& actions, std::function<int()> current) {
        Option option;
        option.kind = Kind::Choice;
        option.id = id;
        option.label = label;
        for (QAction* action : actions)
            option.choices.append(plain(action->text()));
        option.value = [current]() { return QVariant(current()); };
        option.apply = [actions](const QVariant& value) {
            const int index = value.toInt();
            if (index >= 0 && index < actions.size())
                actions.at(index)->trigger();
        };
        return option;
    };
    // A choice whose actions hold the setting's values as their data.
    const auto dataChoice = [choice](const QString& id, const QString& label,
                                     const QList<QAction*>& actions, std::function<int()> current) {
        return choice(id, label, actions, [actions, current]() {
            const int value = current();
            for (int index = 0; index < actions.size(); ++index) {
                if (actions.at(index)->data().toInt() == value)
                    return index;
            }
            return 0;
        });
    };
    // A button that opens a dialog of its own.
    const auto command = [](const QString& id, const QString& label, const QString& buttonText,
                            std::function<void()> run) {
        Option option;
        option.kind = Kind::Command;
        option.id = id;
        option.label = label;
        option.buttonText = buttonText;
        option.run = run;
        return option;
    };

    // General

    const QList<QPair<QString, QString>> languages = availableLanguages();
    Option language;
    language.kind = Kind::Choice;
    language.id = QStringLiteral("language");
    language.label = tr("Language");
    language.choices.append(tr("System Default"));
    for (const auto& entry : languages)
        language.choices.append(entry.first);
    language.value = [this, languages]() {
        for (int index = 0; index < languages.size(); ++index) {
            if (languages.at(index).second == m_settings->language)
                return QVariant(index + 1);
        }
        return QVariant(0);
    };
    language.apply = [this, languages](const QVariant& value) {
        const int index = value.toInt();
        setLanguage(index > 0 && index <= languages.size() ? languages.at(index - 1).second
                                                           : QStringLiteral("C"));
    };

    Option alwaysOnTop;
    alwaysOnTop.kind = Kind::Toggle;
    alwaysOnTop.id = QStringLiteral("settingsBehaviorAlwaysOnTop");
    alwaysOnTop.label = tr("Always on top");
    alwaysOnTop.currentWindowOnly = true;
    alwaysOnTop.value = [this]() {
        return QVariant(m_controls->actions.settingsBehaviorAlwaysOnTop->isChecked());
    };
    alwaysOnTop.apply = [this](const QVariant& value) {
        m_controls->actions.settingsBehaviorAlwaysOnTop->setChecked(value.toBool());
    };

    Option resetAll = command(QStringLiteral("settingsResetAll"), QString(),
                              KeyBindings::plainText(m_controls->actions.settingsResetAll->text()), [this]() {
        if (!confirmAndResetAllSettings())
            return;
        // The pending changes would undo the reset.
        if (SettingsDialog* dialog = settingsDialogInstance())
            dialog->discardPendingChanges();
    });
    resetAll.startsGroup = true;

    Page generalPage{tr("General"), {
        language,
        dataChoice(QStringLiteral("subsequentLaunch"), tr("On subsequent launch"),
                   m_controls->actionGroups.subsequentLaunch->actions(),
                   [this]() { return int(m_settings->subsequentLaunchAction); }),
        toggle(m_controls->actions.settingsOpenPrivateTabOnStartup, &Settings::openPrivateTabOnStartup,
               tr("Open a private tab on startup")),
        toggle(m_controls->actions.settingsBehaviorSaveWindowPositionOnExit, &Settings::windowPositionSave,
               tr("Save window position on exit"))
    }};
    if (!isWaylandPlatform())
        generalPage.options.append(alwaysOnTop);
    generalPage.options.append(resetAll);

    // Numbers & Angles

    Option angle = choice(QStringLiteral("angleUnit"), tr("Angle mode"),
                          m_controls->actionGroups.angle->actions(), [this]() {
        return qMax(0, int(QByteArray("drgtv").indexOf(m_controls->status.selectedAngleUnit)));
    });
    angle.currentWindowOnly = true;
    angle.apply = [this](const QVariant& value) {
        const QList<void (MainWindow::*)()> setters = {
            &MainWindow::setAngleModeDegree, &MainWindow::setAngleModeRadian,
            &MainWindow::setAngleModeGradian, &MainWindow::setAngleModeTurn,
            &MainWindow::setAngleModeRevolution
        };
        const int index = value.toInt();
        if (index >= 0 && index < setters.size())
            (this->*setters.at(index))();
    };

    static const QList<QPair<Settings::NumberFormatStyle, QString>> numberFormats = {
        {Settings::NumberFormatNoGroupingDot, QStringLiteral("1234567.12345")},
        {Settings::NumberFormatNoGroupingComma, QStringLiteral("1234567,12345")},
        {Settings::NumberFormatThreeDigitCommaDot, QStringLiteral("1,234,567.12345")},
        {Settings::NumberFormatThreeDigitDotComma, QStringLiteral("1.234.567,12345")},
        {Settings::NumberFormatThreeDigitSpaceDot, QStringLiteral("1 234 567.12345")},
        {Settings::NumberFormatThreeDigitSpaceComma, QStringLiteral("1 234 567,12345")},
        {Settings::NumberFormatSIDot, QStringLiteral("1 234 567.123 45")},
        {Settings::NumberFormatSIComma, QStringLiteral("1 234 567,123 45")},
        {Settings::NumberFormatThreeDigitCommaDotFraction, QStringLiteral("1,234,567.123,45")},
        {Settings::NumberFormatThreeDigitDotCommaFraction, QStringLiteral("1.234.567,123.45")},
        {Settings::NumberFormatThreeDigitUnderscoreDot, QStringLiteral("1_234_567.12345")},
        {Settings::NumberFormatThreeDigitUnderscoreComma, QStringLiteral("1_234_567,12345")},
        {Settings::NumberFormatThreeDigitUnderscoreDotFraction, QStringLiteral("1_234_567.123_45")},
        {Settings::NumberFormatThreeDigitUnderscoreCommaFraction, QStringLiteral("1_234_567,123_45")},
        {Settings::NumberFormatIndianCommaDot, QStringLiteral("12,34,567.12345")}
    };
    Option numberFormat;
    numberFormat.kind = Kind::Choice;
    numberFormat.id = QStringLiteral("numberFormat");
    numberFormat.label = tr("Number format");
    numberFormat.toolTip = tr("The format of numbers in results, and of digit groups in input.");
    for (const auto& entry : numberFormats)
        numberFormat.choices.append(entry.second);
    numberFormat.value = [this]() {
        for (int index = 0; index < numberFormats.size(); ++index) {
            if (numberFormats.at(index).first == m_settings->numberFormatStyle)
                return QVariant(index);
        }
        return QVariant(0);
    };
    numberFormat.apply = [this](const QVariant& value) {
        const int index = value.toInt();
        if (index >= 0 && index < numberFormats.size())
            setNumberFormatStyle(numberFormats.at(index).first);
    };

    Option decimalSeparator;
    decimalSeparator.kind = Kind::Toggle;
    decimalSeparator.id = QStringLiteral("useSelectedDecimalSeparatorOnly");
    decimalSeparator.label = tr("Use only the selected decimal separator");
    decimalSeparator.toolTip = tr("Require the decimal separator from Number format when you type or paste a calculation. "
                                  "Valid digit grouping is still accepted.");
    decimalSeparator.value = [this]() { return QVariant(m_settings->useSelectedDecimalSeparatorOnly); };
    decimalSeparator.apply = [this](const QVariant& value) {
        m_settings->useSelectedDecimalSeparatorOnly = value.toBool();
        refreshLivePreviewsInAllWindows();
    };

    const QList<QPair<Settings::DigitGroupSpacing, QString>> groupSpacings = {
        {Settings::DigitGroupSpacingSmall, tr("Small Space")},
        {Settings::DigitGroupSpacingMedium, tr("Medium Space")},
        {Settings::DigitGroupSpacingLarge, tr("Large Space")}
    };
    Option groupSpacing;
    groupSpacing.kind = Kind::Choice;
    groupSpacing.id = QStringLiteral("digitGroupSpacing");
    groupSpacing.label = tr("Digit group spacing");
    groupSpacing.toolTip = tr("The width of the spaces between digits, in number formats that use spaces for digit grouping.");
    for (const auto& entry : groupSpacings)
        groupSpacing.choices.append(entry.second);
    groupSpacing.value = [this, groupSpacings]() {
        for (int index = 0; index < groupSpacings.size(); ++index) {
            if (groupSpacings.at(index).first == m_settings->digitGroupSpacing)
                return QVariant(index);
        }
        return QVariant(0);
    };
    groupSpacing.apply = [this, groupSpacings](const QVariant& value) {
        const int index = value.toInt();
        if (index >= 0 && index < groupSpacings.size())
            setDigitGroupSpacing(groupSpacings.at(index).first);
    };
    groupSpacing.enabled = [](const SettingsDialog& dialog) {
        const int index = dialog.value(QStringLiteral("numberFormat")).toInt();
        return index >= 0 && index < numberFormats.size()
            && Settings::isSpaceDigitGrouping(numberFormats.at(index).first);
    };

    static const QList<char> multiplicationSigns = {
        MultiplicationSign::Auto, MultiplicationSign::Dot, MultiplicationSign::Cross
    };
    Option multiplicationSign;
    multiplicationSign.kind = Kind::Choice;
    multiplicationSign.id = QStringLiteral("multiplicationSign");
    multiplicationSign.label = tr("Multiplication sign");
    multiplicationSign.groupTitle = tr("Signs");
    multiplicationSign.toolTip = tr("The sign for multiplication in input, expressions and results. "
                                    "Auto shows × between two numbers, as in 2 × 3, and · "
                                    "elsewhere, as in 2 · x. Units always use ·.");
    multiplicationSign.choices = {tr("Auto"), QString(MathDsl::MulDotOp),
                                  QString(MathDsl::MulCrossOp)};
    multiplicationSign.value = [this]() {
        return QVariant(qMax(0, int(multiplicationSigns.indexOf(m_settings->multiplicationSign))));
    };
    multiplicationSign.apply = [this](const QVariant& value) {
        const int index = value.toInt();
        if (index >= 0 && index < multiplicationSigns.size())
            setMultiplicationSign(multiplicationSigns.at(index));
    };

    // These settings change how numbers are read and written.
    const QString numbersTitle = tr("Numbers & Angles");
    const Page numbersPage{numbersTitle, {numberFormat, decimalSeparator, groupSpacing, angle}};

    // User definitions

    const QString userDefinitionsTitle = tr("User Definitions");
    Page userDefinitionsPage;
    userDefinitionsPage.title = userDefinitionsTitle;
    userDefinitionsPage.id = QStringLiteral("userDefinitions");
    // The editor scrolls itself and should fill the page.
    userDefinitionsPage.scrolls = false;
    userDefinitionsPage.widget = []() -> SettingsPageWidget* { return new UserDefinitionsPage; };
    userDefinitionsPage.bind = [this](SettingsPageWidget* widget) {
        static_cast<UserDefinitionsPage*>(widget)->setBindings(this,
            [this](const QString& text) {
                return m_workspace->activeSession
                    ? UserDefinitions::importInto(*m_workspace->activeSession, text, true, UserDefinitions::ImportMode::Check)
                    : UserDefinitions::ImportResult{};
            },
            [this](const QString& text) {
                m_settings->startupUserDefinitions = text;
                applyUserDefinitions();
                if (UserDefinitions::saveFrom(m_settings))
                    showStateLabel(tr("User definitions saved."));
                else
                    showStateLabel(tr("Can't write to file %1").arg(QDir::toNativeSeparators(UserDefinitions::filePath())));
            });
    };

    // Results

    // The notation and precision of each result line, above the other options.
    Option roundingMode = dataChoice(QStringLiteral("resultRoundingMode"), tr("Rounding mode"),
                                     m_controls->actionGroups.resultRoundingMode->actions(),
                                     [this]() { return int(m_settings->resultRoundingMode); });
    roundingMode.groupTitle = tr("Rounding");
    roundingMode.toolTip = tr("How results are rounded to the shown digits. "
                              "It changes only the display, never a value.");
    Option trailingZeroes = toggle(m_controls->actions.settingsRemoveTrailingZeroes,
                                   &Settings::removeTrailingZeroes, tr("Remove trailing zeroes"));
    trailingZeroes.toolTip = tr("Hide zeroes at the end of the decimal places, "
                                "so 3.140 shows as 3.14 and 12.000 as 12.");
    Option unitNotation = dataChoice(QStringLiteral("unitNegativeExponentStyle"), tr("Unit notation"),
                                     m_controls->actionGroups.unitNegativeExponentStyle->actions(),
                                     [this]() { return int(m_settings->unitNegativeExponentStyle); });
    unitNotation.toolTip = tr("Show units with negative exponents, as in m·s⁻¹, "
                              "or as a fraction, as in m/s.");
    Option prefixScaling = toggle(m_controls->actions.settingsAutoScaleUnitPrefixes,
                                  &Settings::autoScaleUnitPrefixes,
                                  tr("Automatically scale SI prefixes"));
    prefixScaling.toolTip = tr("Show unit results with a readable SI prefix, "
                               "so 2000 W shows as 2 kW. It changes only the display.");
    Option resultUnits = dataChoice(QStringLiteral("resultUnits"), tr("Result units"),
                                    m_controls->actionGroups.resultUnits->actions(),
                                    [this]() { return int(m_settings->resultUnits); });
    resultUnits.toolTip = tr("Show results in SI units, in the units that you typed, "
                             "or in the typed units with the SI form on the next line.");
    Page formatPage{tr("Format"), {roundingMode, trailingZeroes, multiplicationSign}};
    formatPage.id = QStringLiteral("format");
    formatPage.widgetFirst = true;
    formatPage.widgetGroupTitle = tr("Result Lines");
    formatPage.widget = []() -> SettingsPageWidget* { return new ResultSlotsPage; };
    formatPage.bind = [this](SettingsPageWidget* widget) {
        static_cast<ResultSlotsPage*>(widget)->setBindings(
            [this]() {
                // The main line is this window's. The status bar shows it.
                ResultSlots lines = ResultSlotsEditor::fromSettings();
                lines[0].notation = m_controls->status.selectedResultFormat;
                lines[0].precision = m_controls->status.selectedResultPrecision;
                return lines;
            },
            [this](const ResultSlots& resultSlots) {
                ResultSlotsEditor::applyToSettings(resultSlots);
                DMath::complexMode = m_settings->complexNumbers;
                if (m_settings->complexNumbers)
                    m_evaluator->initializeBuiltInVariables();
                m_controls->status.selectedResultFormat = m_settings->resultFormat;
                m_controls->status.selectedResultPrecision = m_settings->resultPrecision;
                setStatusBarText();
                syncStatusBarSelectionMenuActionState();
                // The shared settings hold the active window's main line. Give it back to
                // the window used last, when the Settings dialog showed another one.
                MainWindow* active = lastActiveMainWindow();
                if (active != nullptr && active != this)
                    active->applyStatusBarSelectionState();
                for (const QPointer<MainWindow>& ptr : allMainWindows()) {
                    MainWindow* window = ptr.data();
                    if (window == nullptr)
                        continue;
                    for (Editor* editor : window->m_workspace->splitPaneEditors())
                        editor->refreshAutoCalc();
                }
            },
            [this](bool enabled) {
                m_settings->keepLargeResultsInFixedPoint = enabled;
                refreshLivePreviewsInAllWindows();
            });
    };
    // How results with units look. It never changes a value.
    Page unitsPage{tr("Units"), {unitNotation, resultUnits, prefixScaling}};
    unitsPage.id = QStringLiteral("units");
    const Page complexPage{tr("Complex Numbers"), {
        choice(QStringLiteral("resultComplexForm"), tr("Complex form"),
               m_controls->actionGroups.complexFormat->actions(), [this]() {
            const QList<char> forms = {ComplexForm::Rectangular, ComplexForm::Exponential,
                                       ComplexForm::Trigonometric, ComplexForm::Cis,
                                       ComplexForm::Phasor};
            return qMax(0, int(forms.indexOf(m_settings->resultComplexForm)));
        }),
        choice(QStringLiteral("imaginaryUnit"), tr("Imaginary unit"),
               m_controls->actionGroups.imaginaryUnit->actions(),
               [this]() { return m_settings->imaginaryUnit == 'j' ? 1 : 0; })
    }};
    Option livePreview = toggle(m_controls->actions.settingsBehaviorPartialResults, &Settings::autoCalc,
                                tr("Show live result preview"));
    livePreview.toolTip = tr("Show the result of the expression while you type it, "
                             "before you press Enter.");
    Option simplifyExpressions = toggle(m_controls->actions.settingsBehaviorSimplifyResultExpressions,
                                        &Settings::simplifyResultExpressions,
                                        tr("Simplify displayed expressions"));
    simplifyExpressions.toolTip = tr("Show a simpler form of each expression below it, "
                                     "so 3*y - y also shows as 2·y. It changes only new results, "
                                     "never a value.");
    Option copyResults = toggle(m_controls->actions.settingsBehaviorAutoResultToClipboard,
                                &Settings::autoResultToClipboard,
                                tr("Copy new results automatically"));
    copyResults.toolTip = tr("Put each new result on the clipboard as soon as it is calculated.");
    Option skipClearConfirmation = toggle(m_controls->actions.settingsSkipClearSessionConfirmation,
                                          &Settings::skipClearSessionConfirmation,
                                          tr("Skip clear history confirmation"));
    skipClearConfirmation.toolTip = tr("Clear the history at once, without asking first. "
                                       "A cleared history cannot be restored.");
    Option scrollShadows;
    scrollShadows.kind = Kind::Toggle;
    scrollShadows.id = QStringLiteral("showResultScrollShadows");
    scrollShadows.label = tr("Show scroll edge shadows");
    scrollShadows.toolTip = tr("Fade the top and bottom edges when more calculations are out of view.");
    scrollShadows.value = [this]() { return QVariant(m_settings->showResultScrollShadows); };
    scrollShadows.apply = [this](const QVariant& value) {
        m_settings->showResultScrollShadows = value.toBool();
        m_settings->save();
        for (const QPointer<MainWindow>& window : allMainWindows()) {
            if (!window)
                continue;
            for (ResultDisplay* display : window->m_workspace->splitPaneDisplays())
                display->viewport()->update();
        }
    };
    const Page behaviorPage{tr("Behavior"), {
        livePreview,
        simplifyExpressions,
        copyResults,
        skipClearConfirmation,
        toggle(m_controls->actions.settingsBehaviorSyntaxHighlighting, &Settings::syntaxHighlighting,
               tr("Syntax highlighting")),
        toggle(m_controls->actions.settingsBehaviorHoverHighlightResults, &Settings::hoverHighlightResults,
               tr("Hover highlighting")),
        scrollShadows,
        toggle(m_controls->actions.settingsDisplayAlignResultsToBottom, &Settings::alignResultsToBottom,
               tr("Align results to bottom")),
        toggle(m_controls->actions.settingsDisplayInlineResults, &Settings::inlineResults,
               tr("Show results on one line")),
        toggle(m_controls->actions.settingsDisplayCommentsAbove, &Settings::commentsAbove,
               tr("Comments above calculations"))
    }};

    // Editing

    Option upDownArrows = dataChoice(QStringLiteral("upDownArrowBehavior"),
                                     tr("Up/down arrow history"),
                                     m_controls->actionGroups.upDownArrowBehavior->actions(),
                                     [this]() { return int(m_settings->upDownArrowBehavior); });
    upDownArrows.startsGroup = true;
    const Page inputPage{tr("Input"), {
        toggle(m_controls->actions.settingsEditingAutomaticInputAdjustments, &Settings::automaticInputAdjustments,
               tr("Automatic input adjustments")),
        toggle(m_controls->actions.settingsBehaviorAutoAns, &Settings::autoAns, tr("Auto-insert ans")),
        toggle(m_controls->actions.settingsEditingInputDigitGrouping, &Settings::inputDigitGrouping,
               tr("Group digits in input")),
        toggle(m_controls->actions.settingsEditingCursorBlinking, &Settings::cursorBlinking,
               tr("Blinking cursor")),
        toggle(m_controls->actions.settingsEditingEscapeClearsEditor, &Settings::escapeClearsEditor,
               tr("Escape clears editor")),
        toggle(m_controls->actions.settingsBehaviorLeaveLastExpression, &Settings::leaveLastExpression,
               tr("Keep expression after evaluation")),
        upDownArrows
    }};
    const Page autoCompletionPage{tr("Autocomplete"), {
        toggle(m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter,
               &Settings::autoCompletionAcceptWithEnter, tr("Accept with Enter")),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionBuiltInFunctions,
               &Settings::autoCompletionBuiltInFunctions, tr("Built-in functions"), true),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionBuiltInVariables,
               &Settings::autoCompletionBuiltInVariables, tr("Built-in variables")),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionBuiltInUnits,
               &Settings::autoCompletionBuiltInUnits, tr("Built-in units")),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionUserFunctions,
               &Settings::autoCompletionUserFunctions, tr("User functions"), true),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionUserVariables,
               &Settings::autoCompletionUserVariables, tr("User variables")),
        toggle(m_controls->actions.settingsBehaviorAutoCompletionUserUnits,
               &Settings::autoCompletionUserUnits, tr("User units"))
    }};

    // Keypad

    const QList<QAction*> zoomActions = m_controls->actionGroups.keypadZoom->actions();
    Option keypadZoom = dataChoice(QStringLiteral("keypadZoom"), tr("Zoom"),
                                   zoomActions,
                                   [this]() { return m_keypadZoomPercent; });
    keypadZoom.currentWindowOnly = true;
    // The keypad can be hidden, but it keeps its zoom for the next time it
    // shows. The dialog does not show View > Keypad, so the zoom stays enabled.
    keypadZoom.apply = [this, zoomActions](const QVariant& value) {
        const int index = value.toInt();
        if (index < 0 || index >= zoomActions.size())
            return;
        zoomActions.at(index)->setChecked(true);
        m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
        setKeypadZoom(zoomActions.at(index));
        syncViewMenuActionState();
    };

    const QString keypadTitle = tr("Keypad");
    Page keypadPage{keypadTitle, {keypadZoom}};
    keypadPage.id = QStringLiteral("keypad");
    keypadPage.widgetGroupTitle = tr("Custom Keypad");
    // The table scrolls itself and should fill the page.
    keypadPage.scrolls = false;
    keypadPage.widget = []() -> SettingsPageWidget* { return new CustomKeypadPage; };
    keypadPage.bind = [this](SettingsPageWidget* widget) {
        static_cast<CustomKeypadPage*>(widget)->setApply([this](const Settings::CustomKeypad& keypad) {
            applyCustomKeypad(keypad);
        });
    };

    // Docks

    Option bitfieldWidth;
    bitfieldWidth.kind = Kind::Choice;
    bitfieldWidth.id = QStringLiteral("bitfieldWidth");
    bitfieldWidth.label = tr("Bit width");
    bitfieldWidth.toolTip = tr("The number of bits the Bitfield shows and uses for edits.");
    for (int width : Settings::BitfieldWidths)
        bitfieldWidth.choices.append(BitFieldWidget::tr("%1-bit").arg(width));
    bitfieldWidth.value = [this]() {
        const auto& widths = Settings::BitfieldWidths;
        const auto width = std::find(widths.begin(), widths.end(), m_settings->bitfieldWidth);
        return QVariant(width != widths.end() ? int(width - widths.begin()) : 0);
    };
    bitfieldWidth.apply = [this](const QVariant& value) {
        const int index = value.toInt();
        if (index >= 0 && index < int(Settings::BitfieldWidths.size()))
            setBitfieldWidth(Settings::BitfieldWidths.at(index));
    };
    const Page bitfieldPage{tr("Bitfield"), {bitfieldWidth}};

    // Appearance

    Option font;
    font.kind = Kind::Picker;
    font.id = QStringLiteral("displayFont");
    font.label = tr("Font");
    font.buttonText = tr("Change...");
    font.value = [this]() {
        return QVariant(m_workspace->activeDisplay != nullptr ? m_workspace->activeDisplay->font().toString()
                                                     : m_settings->displayFont);
    };
    font.valueText = [](const QVariant& value) {
        QFont font;
        font.fromString(value.toString());
        // macOS calls its system font ".AppleSystemUIFont". The dot marks a
        // hidden name, which is not meant to be shown.
        const QString family = font.family().startsWith(QLatin1Char('.'))
            ? MainWindow::tr("System Font") : font.family();
        if (font.pointSizeF() <= 0)
            return MainWindow::tr("%1, %2 px").arg(family, QLocale().toString(font.pixelSize()));
        return MainWindow::tr("%1, %2 pt").arg(family, QLocale().toString(font.pointSizeF()));
    };
    // Show the font in itself, at the size of the other texts.
    font.valueFont = [](const QVariant& value) {
        QFont font;
        font.fromString(value.toString());
        QFont shown = QApplication::font();
        shown.setFamilies(font.families().isEmpty() ? QStringList{font.family()} : font.families());
        shown.setStyleName(font.styleName());
        shown.setWeight(font.weight());
        shown.setItalic(font.italic());
        return shown;
    };
    font.pick = [](QWidget* parent, const QVariant& current) -> QVariant {
        QFont font;
        font.fromString(current.toString());
        if (!chooseDisplayFont(parent, &font))
            return QVariant();
        return font.toString();
    };
    font.apply = [this](const QVariant& value) {
        QFont font;
        font.fromString(value.toString());
        setDisplayFont(font);
    };

    Page themePage;
    themePage.title = tr("Theme");
    themePage.id = QStringLiteral("theme");
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    themePage.options.append(dataChoice(QStringLiteral("systemColorMode"), tr("System color mode"),
                                        m_controls->actionGroups.systemColorMode->actions(),
                                        [this]() { return int(m_settings->systemColorMode); }));
#endif
    themePage.options.append(font);
    ThemeSettingsPage::PreviewMetrics previewMetrics;
    if (m_workspace->activeDisplay != nullptr)
        previewMetrics.scrollBarWidth = m_workspace->activeDisplay->verticalScrollBar()->sizeHint().width();
    previewMetrics.editorPadding = m_workspace->activeEditor != nullptr
        ? qBound(0, m_workspace->activeEditor->height() - m_workspace->activeEditor->fontMetrics().lineSpacing(), 60)
        : 46;
    themePage.widget = [previewMetrics]() -> SettingsPageWidget* {
        return new ThemeSettingsPage(previewMetrics, []() { MainWindow::applyColorSchemeToAllWindows(); });
    };

    // The style parts of the presets. The first choice of each is the classic one.
    static constexpr int DockStylePart = 1;
    const QStringList styleParts = {
        QStringLiteral("menuAppearance"), QStringLiteral("dockAppearance"),
        QStringLiteral("statusBarAppearance"), QStringLiteral("toolTipAppearance"),
        QStringLiteral("keypadAppearance"), QStringLiteral("editorDisplayStyle")
    };
    // Classic, Modern, Hybrid or Custom. Hybrid is Classic except for the
    // docks, which are modern.
    const auto presetIndex = [](const QList<int>& parts) {
        bool classicExceptDocks = true;
        bool modernExceptDocks = true;
        for (int part = 0; part < parts.size(); ++part) {
            if (part == DockStylePart)
                continue;
            classicExceptDocks = classicExceptDocks && parts.at(part) == 0;
            modernExceptDocks = modernExceptDocks && parts.at(part) == 1;
        }
        const bool modernDocks = parts.at(DockStylePart) == 1;
        if (classicExceptDocks)
            return modernDocks ? 2 : 0;
        return modernExceptDocks && modernDocks ? 1 : 3;
    };
    Option preset;
    preset.kind = Kind::Choice;
    preset.id = QStringLiteral("appearancePreset");
    preset.label = tr("Style preset");
    for (QAction* action : m_controls->actionGroups.appearancePreset->actions())
        preset.choices.append(plain(action->text()));
    preset.unselectableChoices = {3};
    preset.value = [this, presetIndex]() {
        return QVariant(presetIndex({
            m_settings->menuAppearance == Settings::MenuAppearanceSystem ? 0 : 1,
            m_settings->dockAppearance == Settings::DockAppearanceSystem ? 0 : 1,
            m_settings->statusBarAppearance == Settings::StatusBarAppearanceSystem ? 0 : 1,
            m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem ? 0 : 1,
            m_settings->keypadAppearance == Settings::KeypadAppearanceClassic ? 0 : 1,
            m_settings->editorDisplayStyle == Settings::EditorDisplayClassic ? 0 : 1}));
    };
    // A preset sets the parts, which then apply the changes.
    preset.edited = [styleParts](SettingsDialog* dialog, const QVariant& value) {
        const int index = value.toInt();
        if (index > 2)
            return;
        for (int part = 0; part < styleParts.size(); ++part) {
            const bool modern = index == 1 || (index == 2 && part == DockStylePart);
            dialog->setValue(styleParts.at(part), modern ? 1 : 0);
        }
    };
    const auto updatePreset = [styleParts, presetIndex](SettingsDialog* dialog, const QVariant&) {
        QList<int> parts;
        for (const QString& part : styleParts)
            parts.append(dialog->value(part).toInt());
        dialog->setValue(QStringLiteral("appearancePreset"), presetIndex(parts));
    };
    const auto stylePart = [dataChoice, updatePreset](const QString& id, const QString& label,
                                                      const QList<QAction*>& actions,
                                                      std::function<int()> current) {
        Option option = dataChoice(id, label, actions, current);
        option.edited = updatePreset;
        return option;
    };
    Option menuStyle = stylePart(styleParts.at(0), tr("Menus"), {m_controls->actions.settingsMenuAppearanceSystem, m_controls->actions.settingsMenuAppearanceSpeedCrunch},
        [this]() { return int(m_settings->menuAppearance); });
    menuStyle.startsGroup = true;
    const Page stylePage{tr("Style"), {
        preset,
        menuStyle,
        stylePart(styleParts.at(1), tr("Docks"), {m_controls->actions.settingsDockAppearanceSystem, m_controls->actions.settingsDockAppearanceSpeedCrunch},
                  [this]() { return int(m_settings->dockAppearance); }),
        stylePart(styleParts.at(5), tr("Input and results"), {m_controls->actions.settingsEditorDisplayClassic, m_controls->actions.settingsEditorDisplayModern},
                  [this]() { return int(m_settings->editorDisplayStyle); }),
        stylePart(styleParts.at(2), tr("Status bar"), {m_controls->actions.settingsStatusBarAppearanceSystem,
                   m_controls->actions.settingsStatusBarAppearanceSpeedCrunch},
                  [this]() { return int(m_settings->statusBarAppearance); }),
        stylePart(styleParts.at(3), tr("Tooltips"), {m_controls->actions.settingsToolTipAppearanceSystem,
                   m_controls->actions.settingsToolTipAppearanceSpeedCrunch},
                  [this]() { return int(m_settings->toolTipAppearance); }),
        stylePart(styleParts.at(4), tr("Keypad"), {m_controls->actions.settingsKeypadAppearanceClassic, m_controls->actions.settingsKeypadAppearanceModern},
                  [this]() { return int(m_settings->keypadAppearance); })
    }};

    // Shortcuts

    const QString shortcutsTitle = tr("Shortcuts");
    Page shortcutsPage;
    shortcutsPage.title = shortcutsTitle;
    shortcutsPage.id = QStringLiteral("shortcuts");
    // The list scrolls itself and should fill the page.
    shortcutsPage.scrolls = false;
    const QList<KeyBindings::Action> definitions = keyBindingDefinitions();
    shortcutsPage.widget = [definitions]() -> SettingsPageWidget* {
        auto* page = new KeyBindingsPage(definitions, Settings::instance()->keyBindings);
        page->setSavedOverrides([]() { return Settings::instance()->keyBindings; });
        QObject::connect(page, &KeyBindingsPage::shortcutsApplied, page,
                         [](const KeyBindings::Overrides& overrides) {
            MainWindow::applyKeyBindingsToAllWindows(overrides);
        });
        return page;
    };

    // Export

    const auto exportOption = [this](const QString& id, const QString& label, auto setting,
                                     const QStringList& choices = QStringList(), int firstValue = 0) {
        using Value = std::decay_t<decltype(m_settings->*setting)>;
        Option option;
        option.kind = choices.isEmpty() ? Kind::Toggle : Kind::Choice;
        option.id = id;
        option.label = label;
        option.choices = choices;
        option.value = [this, setting, kind = option.kind, firstValue]() {
            const int index = static_cast<int>(m_settings->*setting) - firstValue;
            return kind == Kind::Toggle ? QVariant(index != 0) : QVariant(index);
        };
        option.apply = [this, setting, firstValue](const QVariant& value) {
            m_settings->*setting = static_cast<Value>(firstValue + value.toInt());
            m_settings->save();
        };
        return option;
    };
    Option exportTitle = exportOption(QStringLiteral("exportTitle"), tr("Show title"), &Settings::exportTitle);
    exportTitle.groupTitle = tr("PDF, MathML, and LaTeX");
    Option exportPageNumbers = exportOption(QStringLiteral("exportPageNumbers"), tr("Show page numbers"),
                                            &Settings::exportPageNumbers);
    exportPageNumbers.groupTitle = tr("PDF and LaTeX");
    const QList<QPageSize::PageSizeId> paperSizes = PdfExport::paperSizes();
    Option paperSize;
    paperSize.kind = Kind::Choice;
    paperSize.id = QStringLiteral("pdfPaperSize");
    paperSize.label = tr("Paper size");
    paperSize.groupTitle = QStringLiteral("PDF");
    for (const QPageSize::PageSizeId id : paperSizes)
        paperSize.choices.append(PdfExport::paperSizeName(id));
    paperSize.value = [this, paperSizes]() {
        return QVariant(qMax(0, int(paperSizes.indexOf(PdfExport::paperSize(m_settings->pdfPageSize)))));
    };
    paperSize.apply = [this, paperSizes](const QVariant& value) {
        const int index = value.toInt();
        if (index < 0 || index >= paperSizes.size())
            return;
        m_settings->pdfPageSize = PdfExport::paperSizeSetting(paperSizes.at(index));
        m_settings->save();
    };
    const Option orientation = exportOption(QStringLiteral("pdfOrientation"), tr("Orientation"),
                                            &Settings::pdfLandscape, {tr("Portrait"), tr("Landscape")});

    const QList<int> resolutions = PdfExport::resolutions();
    Option resolution;
    resolution.kind = Kind::Choice;
    resolution.id = QStringLiteral("pdfResolution");
    resolution.label = tr("Resolution");
    resolution.toolTip = tr("Text and math stay sharp at any resolution. "
                            "A higher resolution places them more exactly.");
    QLocale resolutionLocale;
    resolutionLocale.setNumberOptions(QLocale::OmitGroupSeparator);
    for (const int dotsPerInch : resolutions)
        resolution.choices.append(tr("%1 dpi").arg(resolutionLocale.toString(dotsPerInch)));
    resolution.value = [this, resolutions]() {
        return QVariant(qMax(0, int(resolutions.indexOf(PdfExport::resolution(m_settings->pdfResolution)))));
    };
    resolution.apply = [this, resolutions](const QVariant& value) {
        const int index = value.toInt();
        if (index < 0 || index >= resolutions.size())
            return;
        m_settings->pdfResolution = resolutions.at(index);
        m_settings->save();
    };

    Page exportLayoutPage{tr("Layout"), {
        exportTitle,
        exportOption(QStringLiteral("exportComments"), tr("Comments"), &Settings::exportComments,
                     {tr("Hidden"), tr("Above calculations"), tr("Below calculations")},
                     int(Settings::ExportComments::Hidden)),
        exportOption(QStringLiteral("exportSeparator"), tr("Separator"), &Settings::exportSeparator,
                     {tr("On"), tr("Off")}, int(Settings::ExportSeparator::On)),
        exportOption(QStringLiteral("exportSingleLine"), tr("Calculations"), &Settings::exportSingleLine,
                     {tr("Multiline"), tr("Single line")}),
        exportPageNumbers,
        paperSize,
        orientation,
        resolution
    }};
    exportLayoutPage.id = QStringLiteral("exportLayout");

    SettingsDialog::Contents contents;
    contents.title = tr("Settings");
    contents.sections = {
        {generalPage.title, {generalPage}},
        {numbersTitle, {numbersPage}},
        {userDefinitionsTitle, {userDefinitionsPage}},
        {tr("Results"), {formatPage, unitsPage, complexPage, behaviorPage}},
        {tr("Editing"), {inputPage, autoCompletionPage}},
        {keypadTitle, {keypadPage}},
        {tr("Docks"), {bitfieldPage}},
        {tr("Appearance"), {themePage, stylePage}},
        {tr("Export"), {exportLayoutPage}},
        {shortcutsTitle, {shortcutsPage}}
    };
    contents.showHelp = [this]() {
        openManualPage(ManualServer::instance()->settingsPage());
    };
    dialog.setContents(this, contents);
}
