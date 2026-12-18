// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowdocklayout.h"
#include "gui/mainwindow/mainwindowworkspace.h"

#include "core/evaluator/functions.h"
#include "core/session/session.h"
#include "base/startupdiagnostics.h"
#include "base/unicodechars.h"
#include "gui/docks/bookdock.h"
#include "gui/editor/editor.h"
#include "gui/docks/expressionpreviewdock.h"
#include "gui/docks/genericdock.h"
#include "gui/docks/manualwidget.h"
#include "gui/help/machelpmenu.h"
#include "gui/mainwindow/mainwindowregistry.h"
#include "gui/theme/menustyleutils.h"
#include "gui/text/uilanguagefont.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QOperatingSystemVersion>
#include <QStatusBar>
#include <QTranslator>

using MainWindowRegistry::activeMainWindowForMenuAction;
using MainWindowRegistry::allMainWindows;
using MainWindowRegistry::lastActiveMainWindow;

namespace {

#if defined(Q_OS_MACOS)
// Qt names the items of the macOS application menu itself, with the names of
// older macOS versions, such as Preferences. Qt translates them only with its
// own translations, which SpeedCrunch does not load. This gives the items the
// names of the current macOS, translated with the rest of SpeedCrunch.
class MacApplicationMenuTranslator : public QTranslator {
public:
    using QTranslator::QTranslator;

    void retranslate()
    {
        // Settings has been the name since macOS 13.
        const char* settingsText =
            QOperatingSystemVersion::current() >= QOperatingSystemVersion::MacOSVentura
            ? QT_TRANSLATE_NOOP("MacApplicationMenu", "Settings...")
            : QT_TRANSLATE_NOOP("MacApplicationMenu", "Preferences...");
        const std::pair<const char*, const char*> texts[] = {
            {"About %1", QT_TRANSLATE_NOOP("MacApplicationMenu", "About %1")},
            {"Preferences...", settingsText},
            {"Services", QT_TRANSLATE_NOOP("MacApplicationMenu", "Services")},
            {"Hide %1", QT_TRANSLATE_NOOP("MacApplicationMenu", "Hide %1")},
            {"Hide Others", QT_TRANSLATE_NOOP("MacApplicationMenu", "Hide Others")},
            {"Show All", QT_TRANSLATE_NOOP("MacApplicationMenu", "Show All")},
            {"Quit %1", QT_TRANSLATE_NOOP("MacApplicationMenu", "Quit %1")}
        };
        m_texts.clear();
        for (const auto& [qtText, text] : texts) {
            m_texts.insert(QByteArray(qtText), QCoreApplication::translate("MacApplicationMenu", text)
                .replace(QLatin1String("..."), UnicodeChars::HorizontalEllipsis));
        }
    }

    QString translate(const char* context, const char* sourceText, const char* disambiguation,
                      int n) const override
    {
        Q_UNUSED(disambiguation);
        Q_UNUSED(n);
        if (qstrcmp(context, "MAC_APPLICATION_MENU") != 0)
            return QString();
        return m_texts.value(QByteArray(sourceText));
    }

    bool isEmpty() const override
    {
        return false;
    }

private:
    QHash<QByteArray, QString> m_texts;
};
#endif

} // namespace

void MainWindow::retranslateText()
{
    StartupDiagnostics::Scope timing("Load translations and translate UI");
    UiLanguageFont::apply(m_settings->language);
    QTranslator* tr = 0;
    tr = createTranslator(m_settings->language);
    if (tr) {
        if (m_translator) {
            qApp->removeTranslator(m_translator);
            m_translator->deleteLater();
        }

        qApp->installTranslator(tr);
        m_translator = tr;
        const QString translationLanguage = tr->language().isEmpty()
            ? QFileInfo(tr->filePath()).completeBaseName() : tr->language();
        qApp->setProperty("speedcrunchTranslationLanguage", tr->isEmpty()
                          ? QStringLiteral("English (fallback)") : translationLanguage);
    } else {
        qApp->removeTranslator(m_translator);
        m_translator = 0;
    }
#if defined(Q_OS_MACOS)
    static MacApplicationMenuTranslator* applicationMenuTranslator = nullptr;
    if (applicationMenuTranslator == nullptr) {
        applicationMenuTranslator = new MacApplicationMenuTranslator(qApp);
        qApp->installTranslator(applicationMenuTranslator);
    }
    applicationMenuTranslator->retranslate();
#endif

    FunctionRepo::instance()->retranslateText();
    m_controls->setMenusText();
    setActionsText();
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        if (MainWindow* window = ptr.data())
            window->setStatusBarText();
    }
    setWidgetsDirection();
    retranslateSettingsDialog();
}

void MainWindow::createMenus()
{
    StartupDiagnostics::Scope timing("Create menus");
    QMenuBar* bar;
    {
        StartupDiagnostics::Scope menuBarTiming("Create menu bar");
        bar = menuBar();
    }
    StartupDiagnostics::Scope contents("Populate application menus");
    m_controls->menus.session = new QMenu("", this);
    bar->addMenu(m_controls->menus.session);
    m_controls->menus.session->addAction(m_controls->actions.sessionNewTab);
    m_controls->menus.session->addAction(m_controls->actions.sessionNewPlot);
    m_controls->menus.session->addAction(m_controls->actions.sessionNewPrivate);
    m_controls->menus.session->addAction(m_controls->actions.sessionNewWindow);
    m_controls->menus.session->addSeparator();
    m_controls->menus.session->addAction(m_controls->actions.sessionOpen);
    m_controls->menus.session->addAction(m_controls->actions.sessionRename);
    m_controls->menus.session->addAction(m_controls->actions.sessionClone);
    m_controls->menus.session->addAction(m_controls->actions.sessionConvertPrivacy);
    m_controls->menus.session->addAction(m_controls->actions.editClearHistory);
    m_controls->menus.session->addSeparator();
    m_controls->menus.session->addAction(m_controls->actions.sessionImport);
    m_controls->menus.sessionExport = m_controls->menus.session->addMenu("");
    m_controls->menus.sessionExport->addAction(m_controls->actions.sessionExportJson);
    m_controls->menus.sessionExport->addAction(m_controls->actions.sessionExportPlainText);
    m_controls->menus.sessionExport->addAction(m_controls->actions.sessionExportHtml);
    m_controls->menus.sessionExportMathMl = m_controls->menus.sessionExport->addMenu("");
    m_controls->menus.sessionExportMathMl->addAction(m_controls->actions.sessionExportMathMlPrint);
    m_controls->menus.sessionExportMathMl->addAction(m_controls->actions.sessionExportMathMlTheme);
    m_controls->menus.sessionExport->addAction(m_controls->actions.sessionExportLatex);
    m_controls->menus.sessionExport->addAction(m_controls->actions.sessionExportPdf);
    m_controls->menus.session->addAction(m_controls->actions.sessionOpenSessionsFolder);
    m_controls->menus.session->addSeparator();
    m_controls->menus.session->addAction(m_controls->actions.settingsBehaviorHistorySizeLimit);
    m_controls->menus.session->addSeparator();
    m_controls->menus.session->addAction(m_controls->actions.sessionClose);
    m_controls->menus.session->addAction(m_controls->actions.sessionReopen);
    m_controls->menus.session->addSeparator();
    m_controls->menus.session->addAction(m_controls->actions.sessionQuit);
    connect(m_controls->menus.session, &QMenu::aboutToShow, this, [this]() {
        syncSessionMenuActionState();
    });

    m_controls->menus.edit = new QMenu("", this);
    bar->addMenu(m_controls->menus.edit);
    m_controls->menus.edit->addAction(m_controls->actions.editUndo);
    m_controls->menus.edit->addAction(m_controls->actions.editRedo);
    m_controls->menus.edit->addSeparator();
    m_controls->menus.edit->addAction(m_controls->actions.editCut);
    m_controls->menus.edit->addAction(m_controls->actions.editCopy);
    m_controls->menus.edit->addAction(m_controls->actions.editPaste);
    m_controls->menus.edit->addAction(m_controls->actions.editCopyLastResult);
    m_controls->menus.edit->addSeparator();
    m_controls->menus.edit->addAction(m_controls->actions.editSelectExpression);
    m_controls->menus.edit->addAction(m_controls->actions.editWrapSelection);
    m_controls->menus.edit->addAction(m_controls->actions.editToggleUnitBrackets);
    m_controls->menus.edit->addAction(m_controls->actions.editClearExpression);
    m_controls->menus.edit->addSeparator();
    m_controls->menus.edit->addAction(m_controls->actions.sessionClear);
    // On macOS, Qt moves Settings... to the application menu.
#if !defined(Q_OS_MACOS)
    m_controls->menus.edit->addSeparator();
#endif
    m_controls->menus.edit->addAction(m_controls->actions.settingsDialog);
    connect(m_controls->menus.edit, &QMenu::aboutToShow, this, &MainWindow::syncEditMenuActionState);

    m_controls->menus.view = new QMenu("", this);
    bar->addMenu(m_controls->menus.view);
    m_controls->menus.keypad = m_controls->menus.view->addMenu("");
    m_controls->menus.keypad->addAction(m_controls->actions.viewKeypadDisabled);
    m_controls->menus.keypad->addAction(m_controls->actions.viewKeypadBasicWide);
    m_controls->menus.keypad->addAction(m_controls->actions.viewKeypadScientificWide);
    m_controls->menus.keypad->addAction(m_controls->actions.viewKeypadScientificNarrow);
    m_controls->menus.keypad->addAction(m_controls->actions.viewKeypadCustom);
    m_controls->menus.view->addAction(m_controls->actions.viewStatusBar);
    m_controls->menus.view->addSeparator();
    // The status bar shows this popup. The Settings dialog has the angle mode too.
    m_controls->menus.angleUnit = new QMenu("", this);
    m_controls->menus.angleUnit->addAction(m_controls->actions.settingsAngleUnitDegree);
    m_controls->menus.angleUnit->addAction(m_controls->actions.settingsAngleUnitRadian);
    m_controls->menus.angleUnit->addAction(m_controls->actions.settingsAngleUnitGradian);
    m_controls->menus.angleUnit->addAction(m_controls->actions.settingsAngleUnitTurn);
    m_controls->menus.angleUnit->addAction(m_controls->actions.settingsAngleUnitRevolution);
    m_controls->menus.view->addAction(m_controls->actions.viewFormulaBook);
    m_controls->menus.view->addAction(m_controls->actions.viewConstants);
    m_controls->menus.view->addAction(m_controls->actions.viewFunctions);
    m_controls->menus.view->addAction(m_controls->actions.viewUnits);
    m_controls->menus.view->addAction(m_controls->actions.viewManual);
    m_controls->menus.view->addSeparator();
    m_controls->menus.view->addAction(m_controls->actions.viewVariables);
    m_controls->menus.view->addAction(m_controls->actions.viewUserFunctions);
    m_controls->menus.view->addAction(m_controls->actions.viewUserUnits);
    m_controls->menus.view->addSeparator();
    m_controls->menus.view->addAction(m_controls->actions.viewHistory);
    m_controls->menus.view->addAction(m_controls->actions.viewBitfield);
    m_controls->menus.view->addAction(m_controls->actions.viewExpressionPreview);
    m_controls->menus.view->addSeparator();
    m_controls->menus.split = m_controls->menus.view->addMenu("");
    m_controls->menus.split->addAction(m_controls->actions.viewSplitLeft);
    m_controls->menus.split->addAction(m_controls->actions.viewSplitRight);
    m_controls->menus.split->addAction(m_controls->actions.viewSplitUp);
    m_controls->menus.split->addAction(m_controls->actions.viewSplitDown);
    m_controls->menus.view->addAction(m_controls->actions.viewClosePane);
    m_controls->menus.view->addSeparator();
    m_controls->menus.view->addAction(m_controls->actions.settingsDisplayZoomIn);
    m_controls->menus.view->addAction(m_controls->actions.settingsDisplayZoomOut);
#if !defined(Q_OS_MACOS)
    m_controls->menus.view->addSeparator();
    m_controls->menus.view->addAction(m_controls->actions.viewMenuBar);
    m_controls->menus.view->addAction(m_controls->actions.viewFullScreenMode);
#endif
    // These menus are popups of the keypad and of the status bar.
    m_controls->menus.keypadZoom = new QMenu("", this);
    m_controls->menus.keypadZoom->setObjectName(QStringLiteral("KeypadZoomMenu"));
    m_controls->menus.keypadZoom->addAction(m_controls->actions.viewKeypadZoom50);
    m_controls->menus.keypadZoom->addAction(m_controls->actions.viewKeypadZoom75);
    m_controls->menus.keypadZoom->addAction(m_controls->actions.viewKeypadZoom100);
    m_controls->menus.keypadZoom->addAction(m_controls->actions.viewKeypadZoom150);
    m_controls->menus.keypadZoom->addAction(m_controls->actions.viewKeypadZoom200);

    m_controls->menus.resultFormat = new QMenu("", this);
    m_controls->menus.decimal = m_controls->menus.resultFormat->addMenu("");
    m_controls->menus.decimal->addAction(m_controls->actions.settingsResultFormatGeneral);
    m_controls->menus.decimal->addAction(m_controls->actions.settingsResultFormatFixed);
    m_controls->menus.decimal->addAction(m_controls->actions.settingsResultFormatEngineering);
    m_controls->menus.decimal->addAction(m_controls->actions.settingsResultFormatScientific);
    m_controls->menus.resultFormat->addAction(m_controls->actions.settingsResultFormatRational);
    m_controls->menus.resultFormat->addAction(m_controls->actions.settingsResultFormatBinary);
    m_controls->menus.resultFormat->addAction(m_controls->actions.settingsResultFormatOctal);
    m_controls->menus.resultFormat->addAction(m_controls->actions.settingsResultFormatHexadecimal);
    m_controls->menus.resultFormat->addAction(m_controls->actions.settingsResultFormatSexagesimal);

    m_controls->menus.precision = new QMenu("", this);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormatAutoPrecision);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat0Digits);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat2Digits);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat3Digits);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat8Digits);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat15Digits);
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormat50Digits);
    m_controls->menus.precision->addSeparator();
    m_controls->menus.precision->addAction(m_controls->actions.settingsResultFormatCustomDigits);

    m_controls->menus.help = new QMenu("", this);
    bar->addMenu(m_controls->menus.help);
    m_controls->menus.help->addAction(m_controls->actions.helpFaq);
    m_controls->menus.help->addAction(m_controls->actions.helpManual);
    m_controls->menus.help->addAction(m_controls->actions.contextHelp);
    m_controls->menus.help->addSeparator();
    m_controls->menus.help->addAction(m_controls->actions.helpCommunity);
    m_controls->menus.help->addAction(m_controls->actions.helpFeedback);
    m_controls->menus.help->addAction(m_controls->actions.helpSource);
    m_controls->menus.help->addAction(m_controls->actions.helpDonate);
    m_controls->menus.help->addSeparator();
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    m_controls->menus.help->addAction(m_controls->actions.helpUpdates);
#endif
    m_controls->menus.help->addAction(m_controls->actions.helpDiagnostics);
    m_controls->menus.help->addAction(m_controls->actions.helpAbout);

#ifdef Q_OS_MACOS
    MacHelpMenu::install(
        m_controls->menus.help,
        [](const QUrl& url) {
            if (auto* window = activeMainWindowForMenuAction(lastActiveMainWindow()))
                window->openManualPage(url);
        },
        [](const QString& query) {
            if (auto* window = activeMainWindowForMenuAction(lastActiveMainWindow())) {
                window->showManual();
                window->m_dockLayout->docks.manual->widget()->searchManual(query);
            }
        });
#endif

    addActions(bar->actions());
}

void MainWindowControls::setMenusText()
{
    MenuStyle::setTitle(menus.session, MainWindow::tr("&Session"));
    MenuStyle::setTitle(menus.sessionExport, MainWindow::tr("&Export"));
    MenuStyle::setTitle(menus.sessionExportMathMl, MainWindow::tr("&MathML"));
    MenuStyle::setTitle(menus.edit, MainWindow::tr("&Edit"));
    MenuStyle::setTitle(menus.view, MainWindow::tr("&View"));
    MenuStyle::setTitle(menus.keypad, MainWindow::tr("&Keypad"));
    MenuStyle::setTitle(menus.split, MainWindow::tr("S&plit"));
    MenuStyle::setTitle(menus.keypadZoom, MainWindow::tr("&Zoom"));
    MenuStyle::setTitle(menus.resultFormat, MainWindow::tr("&Notation"));
    MenuStyle::setTitle(menus.decimal, MainWindow::tr("&Decimal"));
    MenuStyle::setTitle(menus.precision, MainWindow::tr("&Precision"));
    MenuStyle::setTitle(menus.angleUnit, MainWindow::tr("Angle &Mode"));
    MenuStyle::setTitle(menus.help, MainWindow::tr("&Help"));
}

void MainWindow::syncEditMenuActionState()
{
    MainWindow* target = activeMainWindowForMenuAction(this);
    // Focus can change while a window's child widgets are being destroyed.
    if (!allMainWindows().contains(QPointer<MainWindow>(target)))
        return;
    Editor* editor = target->m_workspace->activeEditor;
    if (editor == nullptr)
        return;

    const bool dockInput = target->isDockTextInput(QApplication::focusWidget());
    QLineEdit* input = target->m_workspace->plotInput();
    const bool editing = !(input ? input->isReadOnly() : editor->isReadOnly()) && !dockInput;
    const bool canCopy = target->m_workspace->copyWidget != nullptr
        && target->m_workspace->copyWidget->textCursor().hasSelection()
        && !dockInput;
    const QMimeData* clipboardData = QApplication::clipboard()->mimeData();
    const bool canPaste = editing && clipboardData != nullptr && clipboardData->hasText();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window == nullptr || window->m_workspace->activeEditor == nullptr)
            continue;
        window->m_controls->actions.editUndo->setEnabled(editing && (input ? input->isUndoAvailable() : editor->document()->isUndoAvailable()));
        window->m_controls->actions.editRedo->setEnabled(editing && (input ? input->isRedoAvailable() : editor->document()->isRedoAvailable()));
        window->m_controls->actions.editCut->setEnabled(editing && (input ? input->hasSelectedText() : editor->textCursor().hasSelection()));
        window->m_controls->actions.editCopy->setEnabled(input ? editing && input->hasSelectedText() : canCopy);
        window->m_controls->actions.editPaste->setEnabled(canPaste);
        window->m_controls->actions.editToggleUnitBrackets->setEnabled(editing && !input);
    }
}

void MainWindow::syncSessionMenuActionState()
{
    MainWindow* target = activeMainWindowForMenuAction(this);
    if (!allMainWindows().contains(QPointer<MainWindow>(target)))
        return;
    const bool canClose = target->m_workspace->activeSession != nullptr;
    const bool canReopen = !target->m_workspace->closedSessionTabs.isEmpty();
    const QString privacyLabel = canClose && target->m_workspace->activeSession->isPrivate()
        ? tr("Keep") : tr("Make Private...");
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window == nullptr || window->m_controls->actions.sessionClose == nullptr)
            continue;
        window->m_controls->actions.sessionClose->setEnabled(canClose);
        window->m_controls->actions.sessionReopen->setEnabled(canReopen);
        auto& actions = window->m_controls->actions;
        const bool plot = canClose && target->m_workspace->activeSession->isPlot();
        actions.sessionConvertPrivacy->setText(privacyLabel);
        actions.sessionConvertPrivacy->setVisible(!plot);
        actions.sessionOpenSessionsFolder->setText(plot ? tr("Open Plots &Folder") : tr("Open Sessions &Folder"));
        actions.sessionClear->setText(plot ? tr("Clear Expressions") : tr("Clear &History"));
        actions.settingsBehaviorHistorySizeLimit->setEnabled(!plot);
        actions.editCopyLastResult->setEnabled(!plot);
        for (auto* action : {actions.sessionExportPlainText, actions.sessionExportHtml, actions.sessionExportLatex,
                             actions.sessionExportPdf, actions.sessionExportMathMlPrint, actions.sessionExportMathMlTheme})
            action->setEnabled(!plot);
        if (window->m_controls->menus.sessionExportMathMl)
            window->m_controls->menus.sessionExportMathMl->menuAction()->setEnabled(!plot);
    }
}

void MainWindow::syncViewMenuActionState()
{
    QStatusBar* existingStatusBar =
        findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly);
    const bool statusBarVisible =
        existingStatusBar != nullptr && !existingStatusBar->isHidden();
    const auto dockIsVisible = [](const QDockWidget* dock) {
        return dock != nullptr && !dock->isHidden();
    };
    const bool formulaBookVisible = dockIsVisible(m_dockLayout->docks.book);
    const bool expressionPreviewVisible = dockIsVisible(m_dockLayout->docks.expressionPreview);
    const bool constantsVisible = dockIsVisible(m_dockLayout->docks.constants);
    const bool functionsVisible = dockIsVisible(m_dockLayout->docks.functions);
    const bool unitsVisible = dockIsVisible(m_dockLayout->docks.units);
    const bool historyVisible = dockIsVisible(m_dockLayout->docks.history);
    const bool variablesVisible = dockIsVisible(m_dockLayout->docks.variables);
    const bool userFunctionsVisible = dockIsVisible(m_dockLayout->docks.userFunctions);
    const bool userUnitsVisible = dockIsVisible(m_dockLayout->docks.userUnits);
    const bool bitfieldVisible = dockIsVisible(m_dockLayout->docks.bitField);
    const bool manualVisible = dockIsVisible(m_dockLayout->docks.manual);
    const Settings::KeypadMode keypadMode = m_widgets.keypad != nullptr
        ? m_keypadMode
        : Settings::KeypadModeDisabled;
    const int keypadZoomPercent = m_keypadZoomPercent;
    const bool keypadZoomEnabled = keypadMode != Settings::KeypadModeDisabled;
    const bool menuBarVisible = menuBar() != nullptr && !menuBar()->isHidden();
    const bool fullScreenEnabled = isFullScreen();

    // Qt can reuse any window's QAction for the native application menu. Mirror
    // the active window's complete View state into every action copy while
    // leaving the inactive windows' widgets untouched.
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* window = ptr.data();
        if (window == nullptr)
            continue;

        const auto setChecked = [](QAction* action, bool checked) {
            if (action == nullptr)
                return;
            action->setChecked(checked);
        };
        setChecked(window->m_controls->actions.viewFormulaBook, formulaBookVisible);
        setChecked(window->m_controls->actions.viewExpressionPreview, expressionPreviewVisible);
        setChecked(window->m_controls->actions.viewConstants, constantsVisible);
        setChecked(window->m_controls->actions.viewFunctions, functionsVisible);
        setChecked(window->m_controls->actions.viewUnits, unitsVisible);
        setChecked(window->m_controls->actions.viewHistory, historyVisible);
        setChecked(window->m_controls->actions.viewVariables, variablesVisible);
        setChecked(window->m_controls->actions.viewUserFunctions, userFunctionsVisible);
        setChecked(window->m_controls->actions.viewUserUnits, userUnitsVisible);
        setChecked(window->m_controls->actions.viewBitfield, bitfieldVisible);
        setChecked(window->m_controls->actions.viewManual, manualVisible);
        setChecked(window->m_controls->actions.viewStatusBar, statusBarVisible);
        setChecked(window->m_controls->actions.viewMenuBar, menuBarVisible);
        setChecked(window->m_controls->actions.viewFullScreenMode, fullScreenEnabled);
        window->m_controls->menus.keypadZoom->setEnabled(keypadZoomEnabled);

        switch (keypadMode) {
        case Settings::KeypadModeBasicWide:
            setChecked(window->m_controls->actions.viewKeypadBasicWide, true);
            break;
        case Settings::KeypadModeScientificWide:
            setChecked(window->m_controls->actions.viewKeypadScientificWide, true);
            break;
        case Settings::KeypadModeScientificNarrow:
            setChecked(window->m_controls->actions.viewKeypadScientificNarrow, true);
            break;
        case Settings::KeypadModeCustom:
            setChecked(window->m_controls->actions.viewKeypadCustom, true);
            break;
        case Settings::KeypadModeDisabled:
        default:
            setChecked(window->m_controls->actions.viewKeypadDisabled, true);
            break;
        }
        switch (keypadZoomPercent) {
        case 50:
            setChecked(window->m_controls->actions.viewKeypadZoom50, true);
            break;
        case 75:
            setChecked(window->m_controls->actions.viewKeypadZoom75, true);
            break;
        case 150:
            setChecked(window->m_controls->actions.viewKeypadZoom150, true);
            break;
        case 200:
            setChecked(window->m_controls->actions.viewKeypadZoom200, true);
            break;
        case 100:
        default:
            setChecked(window->m_controls->actions.viewKeypadZoom100, true);
            break;
        }
        window->updateKeypadDisabledActionText();
    }
}

void MainWindow::setMenuBarVisible(bool b)
{
    menuBar()->setVisible(b);
    m_settings->menuBarVisible = b;
}

void MainWindow::showKeypadContextMenu(const QPoint& point)
{
    if (!m_widgets.keypad)
        return;
    QMenu menu(this);
    menu.addActions(m_controls->menus.keypad->actions());
    menu.addSeparator();
    menu.addAction(m_controls->actions.settingsCustomKeypad);
    menu.addSeparator();
    menu.addMenu(m_controls->menus.keypadZoom);
    MenuStyle::apply(&menu);
    menu.exec(m_widgets.keypad->mapToGlobal(point));
}
