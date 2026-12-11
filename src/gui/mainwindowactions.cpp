// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow.h"
#include "gui/mainwindowcontrols.h"
#include "gui/mainwindowdocklayout.h"
#include "gui/mainwindowworkspace.h"

#include "core/colorscheme.h"
#include "core/manualserver.h"
#include "core/session.h"
#include "core/startupdiagnostics.h"
#include "gui/bookdock.h"
#include "gui/editor.h"
#include "gui/expressionpreviewdock.h"
#include "gui/genericdock.h"
#include "gui/mainwindowregistry.h"
#include "gui/platformactivation.h"
#include "gui/themeappearance.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QMenu>
#include <QSignalBlocker>
#include <QUrl>

using MainWindowRegistry::activeMainWindowForMenuAction;
using ThemeAppearance::colorSchemeDisplayName;

QAction* MainWindowControls::createKeyBindingAction(const QString& id)
{
    auto* action = new QAction(&m_window);
    action->setProperty("keyBindingId", id);
    if (KeyBindings::isConfigurable(id))
        keyBindingActions.insert(id, action);
    return action;
}

void MainWindowControls::createActions()
{
    StartupDiagnostics::Scope timing("Create actions");
    actions.sessionExportHtml = createKeyBindingAction(QStringLiteral("sessionExportHtml"));
    actions.sessionExportMathMlPrint = new QAction(&m_window);
    actions.sessionExportMathMlTheme = new QAction(&m_window);
    actions.sessionExportLatex = new QAction(&m_window);
    actions.sessionExportPdf = new QAction(&m_window);
    actions.sessionExportJson = createKeyBindingAction(QStringLiteral("sessionExportJson"));
    actions.sessionExportPlainText = createKeyBindingAction(QStringLiteral("sessionExportPlainText"));
    actions.sessionImport = createKeyBindingAction(QStringLiteral("sessionImport"));
    actions.sessionImportUserDefinitions = createKeyBindingAction(QStringLiteral("sessionImportUserDefinitions"));
    actions.sessionNewTab = createKeyBindingAction(QStringLiteral("sessionNewTab"));
    actions.sessionNewPrivate = createKeyBindingAction(QStringLiteral("sessionNewPrivate"));
    actions.sessionConvertPrivacy = createKeyBindingAction(QStringLiteral("sessionConvertPrivacy"));
    actions.sessionNewWindow = createKeyBindingAction(QStringLiteral("sessionNewWindow"));
    actions.sessionOpen = createKeyBindingAction(QStringLiteral("sessionOpen"));
    actions.sessionRename = createKeyBindingAction(QStringLiteral("sessionRename"));
    actions.sessionClone = createKeyBindingAction(QStringLiteral("sessionClone"));
    actions.sessionClear = createKeyBindingAction(QStringLiteral("sessionClear"));
    actions.sessionClear->setObjectName(QStringLiteral("ClearSessionAction"));
    actions.sessionClose = createKeyBindingAction(QStringLiteral("sessionClose"));
    actions.sessionReopen = createKeyBindingAction(QStringLiteral("sessionReopen"));
    actions.sessionOpenSessionsFolder = createKeyBindingAction(QStringLiteral("sessionOpenSessionsFolder"));
    actions.sessionQuit = createKeyBindingAction(QStringLiteral("sessionQuit"));
    actions.editUndo = createKeyBindingAction(QStringLiteral("editUndo"));
    actions.editRedo = createKeyBindingAction(QStringLiteral("editRedo"));
    actions.editCut = createKeyBindingAction(QStringLiteral("editCut"));
    actions.editClearExpression = createKeyBindingAction(QStringLiteral("editClearExpression"));
    actions.editClearHistory = createKeyBindingAction(QStringLiteral("editClearHistory"));
    actions.editCopyLastResult = createKeyBindingAction(QStringLiteral("editCopyLastResult"));
    actions.editCopy = createKeyBindingAction(QStringLiteral("editCopy"));
    actions.editPaste = createKeyBindingAction(QStringLiteral("editPaste"));
    actions.editSelectExpression = createKeyBindingAction(QStringLiteral("editSelectExpression"));
    actions.editWrapSelection = createKeyBindingAction(QStringLiteral("editWrapSelection"));
    actions.viewConstants = createKeyBindingAction(QStringLiteral("viewConstants"));
    actions.viewFullScreenMode = createKeyBindingAction(QStringLiteral("viewFullScreenMode"));
    actions.viewFunctions = createKeyBindingAction(QStringLiteral("viewFunctions"));
    actions.viewUnits = createKeyBindingAction(QStringLiteral("viewUnits"));
    actions.viewHistory = createKeyBindingAction(QStringLiteral("viewHistory"));
    actions.viewKeypadDisabled = createKeyBindingAction(QStringLiteral("viewKeypadDisabled"));
    actions.viewKeypadBasicWide = createKeyBindingAction(QStringLiteral("viewKeypadBasicWide"));
    actions.viewKeypadScientificWide = createKeyBindingAction(QStringLiteral("viewKeypadScientificWide"));
    actions.viewKeypadScientificNarrow = createKeyBindingAction(QStringLiteral("viewKeypadScientificNarrow"));
    actions.viewKeypadCustom = createKeyBindingAction(QStringLiteral("viewKeypadCustom"));
    actions.viewKeypadZoom50 = createKeyBindingAction(QStringLiteral("viewKeypadZoom50"));
    actions.viewKeypadZoom75 = createKeyBindingAction(QStringLiteral("viewKeypadZoom75"));
    actions.viewKeypadZoom100 = createKeyBindingAction(QStringLiteral("viewKeypadZoom100"));
    actions.viewKeypadZoom150 = createKeyBindingAction(QStringLiteral("viewKeypadZoom150"));
    actions.viewKeypadZoom200 = createKeyBindingAction(QStringLiteral("viewKeypadZoom200"));
    actions.viewFormulaBook = createKeyBindingAction(QStringLiteral("viewFormulaBook"));
    actions.viewExpressionPreview = createKeyBindingAction(QStringLiteral("viewExpressionPreview"));
    actions.viewPlots = createKeyBindingAction(QStringLiteral("viewPlots"));
    actions.viewStatusBar = createKeyBindingAction(QStringLiteral("viewStatusBar"));
    actions.viewMenuBar = createKeyBindingAction(QStringLiteral("viewMenuBar"));
    actions.viewVariables = createKeyBindingAction(QStringLiteral("viewVariables"));
    actions.viewBitfield = createKeyBindingAction(QStringLiteral("viewBitfield"));
    actions.viewSplitLeft = createKeyBindingAction(QStringLiteral("viewSplitLeft"));
    actions.viewSplitRight = createKeyBindingAction(QStringLiteral("viewSplitRight"));
    actions.viewSplitUp = createKeyBindingAction(QStringLiteral("viewSplitUp"));
    actions.viewSplitDown = createKeyBindingAction(QStringLiteral("viewSplitDown"));
    actions.viewClosePane = createKeyBindingAction(QStringLiteral("viewClosePane"));
    actions.viewUserFunctions = createKeyBindingAction(QStringLiteral("viewUserFunctions"));
    actions.viewUserUnits = createKeyBindingAction(QStringLiteral("viewUserUnits"));
    actions.settingsAngleUnitDegree = createKeyBindingAction(QStringLiteral("settingsAngleUnitDegree"));
    actions.settingsAngleUnitRadian = createKeyBindingAction(QStringLiteral("settingsAngleUnitRadian"));
    actions.settingsAngleUnitGradian = createKeyBindingAction(QStringLiteral("settingsAngleUnitGradian"));
    actions.settingsAngleUnitTurn = createKeyBindingAction(QStringLiteral("settingsAngleUnitTurn"));
    actions.settingsAngleUnitRevolution = createKeyBindingAction(QStringLiteral("settingsAngleUnitRevolution"));
    actions.settingsBehaviorAlwaysOnTop = createKeyBindingAction(QStringLiteral("settingsBehaviorAlwaysOnTop"));
    actions.settingsOpenPrivateTabOnStartup = createKeyBindingAction(QStringLiteral("settingsOpenPrivateTabOnStartup"));
    actions.settingsLaunchActivate = createKeyBindingAction(QStringLiteral("settingsLaunchActivate"));
    actions.settingsLaunchNewWindow = createKeyBindingAction(QStringLiteral("settingsLaunchNewWindow"));
    actions.settingsLaunchNewTab = createKeyBindingAction(QStringLiteral("settingsLaunchNewTab"));
    actions.settingsLaunchActivate->setObjectName(QStringLiteral("SubsequentLaunchActivateAction"));
    actions.settingsLaunchNewWindow->setObjectName(QStringLiteral("SubsequentLaunchNewWindowAction"));
    actions.settingsLaunchNewTab->setObjectName(QStringLiteral("SubsequentLaunchNewTabAction"));
    for (QAction* action : {actions.settingsLaunchActivate, actions.settingsLaunchNewWindow,
                            actions.settingsLaunchNewTab})
        action->setCheckable(true);
    actions.settingsLaunchActivate->setData(Settings::ActivateExistingWindow);
    actions.settingsLaunchNewWindow->setData(Settings::OpenNewWindow);
    actions.settingsLaunchNewTab->setData(Settings::OpenNewTab);
    actions.settingsBehaviorAutoAns = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoAns"));
    actions.settingsBehaviorAutoCompletion = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletion"));
    actions.settingsBehaviorAutoCompletionAcceptWithEnter = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionAcceptWithEnter"));
    actions.settingsBehaviorAutoCompletionAcceptWithEnter->setObjectName(QStringLiteral("AutoCompletionAcceptWithEnterAction"));
    actions.settingsBehaviorAutoCompletionBuiltInFunctions = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionBuiltInFunctions"));
    actions.settingsBehaviorAutoCompletionBuiltInVariables = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionBuiltInVariables"));
    actions.settingsBehaviorAutoCompletionLongFormUnits = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionLongFormUnits"));
    actions.settingsBehaviorAutoCompletionUserFunctions = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionUserFunctions"));
    actions.settingsBehaviorAutoCompletionUserVariables = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoCompletionUserVariables"));
    actions.settingsBehaviorLeaveLastExpression = createKeyBindingAction(QStringLiteral("settingsBehaviorLeaveLastExpression"));
    actions.settingsResetAll = createKeyBindingAction(QStringLiteral("settingsResetAll"));
    actions.settingsResetAll->setObjectName(QStringLiteral("ResetAllSettingsAction"));
    actions.settingsDialog = createKeyBindingAction(QStringLiteral("settingsDialog"));
    actions.settingsDialog->setObjectName(QStringLiteral("SettingsDialogAction"));
    // macOS shows it as Settings in the application menu.
    actions.settingsDialog->setMenuRole(QAction::PreferencesRole);
    actions.settingsKeyBindings = createKeyBindingAction(QStringLiteral("settingsKeyBindings"));
    actions.settingsCustomKeypad = createKeyBindingAction(QStringLiteral("settingsCustomKeypad"));
    actions.settingsCustomKeypad->setObjectName(QStringLiteral("EditCustomKeypadAction"));
    actions.settingsDisplayZoomIn = createKeyBindingAction(QStringLiteral("settingsDisplayZoomIn"));
    actions.settingsDisplayZoomOut = createKeyBindingAction(QStringLiteral("settingsDisplayZoomOut"));
    actions.navigationNextTab = createKeyBindingAction(QStringLiteral("navigationNextTab"));
    actions.navigationPreviousTab = createKeyBindingAction(QStringLiteral("navigationPreviousTab"));
    actions.navigationNextFocus = createKeyBindingAction(QStringLiteral("navigationNextFocus"));
    actions.navigationPreviousFocus = createKeyBindingAction(QStringLiteral("navigationPreviousFocus"));
    actions.settingsBehaviorUpDownArrowNever = createKeyBindingAction(QStringLiteral("settingsBehaviorUpDownArrowNever"));
    actions.settingsBehaviorUpDownArrowAlways = createKeyBindingAction(QStringLiteral("settingsBehaviorUpDownArrowAlways"));
    actions.settingsBehaviorUpDownArrowSingleLineOnly = createKeyBindingAction(QStringLiteral("settingsBehaviorUpDownArrowSingleLineOnly"));
    actions.settingsBehaviorPartialResults = createKeyBindingAction(QStringLiteral("settingsBehaviorPartialResults"));
    actions.settingsBehaviorSaveWindowPositionOnExit = createKeyBindingAction(QStringLiteral("settingsBehaviorSaveWindowPositionOnExit"));
    actions.settingsBehaviorSyntaxHighlighting = createKeyBindingAction(QStringLiteral("settingsBehaviorSyntaxHighlighting"));
    actions.settingsEditingInputDigitGrouping = createKeyBindingAction(QStringLiteral("settingsEditingInputDigitGrouping"));
    actions.settingsEditingAutomaticInputAdjustments = createKeyBindingAction(QStringLiteral("settingsEditingAutomaticInputAdjustments"));
    actions.settingsEditingAutomaticInputAdjustments->setObjectName(QStringLiteral("AutomaticInputAdjustmentsAction"));
    actions.settingsEditingInputDigitGrouping->setObjectName(QStringLiteral("InputDigitGroupingAction"));
    actions.settingsEditingCursorBlinking = createKeyBindingAction(QStringLiteral("settingsEditingCursorBlinking"));
    actions.settingsEditingCursorBlinking->setObjectName(QStringLiteral("CursorBlinkingAction"));
    actions.settingsEditingEscapeClearsEditor = createKeyBindingAction(QStringLiteral("settingsEditingEscapeClearsEditor"));
    actions.settingsEditingEscapeClearsEditor->setObjectName(QStringLiteral("EscapeClearsEditorAction"));
    actions.settingsBehaviorHoverHighlightResults = createKeyBindingAction(QStringLiteral("settingsBehaviorHoverHighlightResults"));
    actions.settingsDisplayAlignResultsToBottom = createKeyBindingAction(QStringLiteral("settingsDisplayAlignResultsToBottom"));
    actions.settingsDisplayAlignResultsToBottom->setObjectName(QStringLiteral("AlignResultsToBottomAction"));
    actions.settingsDisplayInlineResults = createKeyBindingAction(QStringLiteral("settingsDisplayInlineResults"));
    actions.settingsDisplayInlineResults->setObjectName(QStringLiteral("InlineResultsAction"));
    actions.settingsDisplayCommentsAbove = createKeyBindingAction(QStringLiteral("settingsDisplayCommentsAbove"));
    actions.settingsDisplayCommentsAbove->setObjectName(QStringLiteral("CommentsAboveAction"));
    actions.settingsBehaviorDigitGroupingNone = createKeyBindingAction(QStringLiteral("settingsBehaviorDigitGroupingNone"));
    actions.settingsBehaviorDigitGroupingOneSpace = createKeyBindingAction(QStringLiteral("settingsBehaviorDigitGroupingOneSpace"));
    actions.settingsBehaviorDigitGroupingTwoSpaces = createKeyBindingAction(QStringLiteral("settingsBehaviorDigitGroupingTwoSpaces"));
    actions.settingsBehaviorDigitGroupingThreeSpaces = createKeyBindingAction(QStringLiteral("settingsBehaviorDigitGroupingThreeSpaces"));
    actions.settingsBehaviorDigitGroupingIntegerPartOnly = createKeyBindingAction(QStringLiteral("settingsBehaviorDigitGroupingIntegerPartOnly"));
    actions.settingsBehaviorAutoResultToClipboard = createKeyBindingAction(QStringLiteral("settingsBehaviorAutoResultToClipboard"));
    actions.settingsSkipClearSessionConfirmation = createKeyBindingAction(QStringLiteral("settingsSkipClearSessionConfirmation"));
    actions.settingsSkipClearSessionConfirmation->setObjectName(QStringLiteral("SkipClearSessionConfirmationAction"));
    actions.settingsBehaviorSimplifyResultExpressions = createKeyBindingAction(QStringLiteral("settingsBehaviorSimplifyResultExpressions"));
    actions.settingsBehaviorHistorySizeLimit = createKeyBindingAction(QStringLiteral("settingsBehaviorHistorySizeLimit"));
    actions.settingsDisplayFont = createKeyBindingAction(QStringLiteral("settingsDisplayFont"));
    actions.settingsDisplayColorSchemeCustom = createKeyBindingAction(QStringLiteral("settingsDisplayColorSchemeCustom"));
    actions.settingsAppearancePresetClassic = createKeyBindingAction(QStringLiteral("settingsAppearancePresetClassic"));
    actions.settingsAppearancePresetModern = createKeyBindingAction(QStringLiteral("settingsAppearancePresetModern"));
    actions.settingsAppearancePresetHybrid = createKeyBindingAction(QStringLiteral("settingsAppearancePresetHybrid"));
    actions.settingsAppearancePresetCustom = createKeyBindingAction(QStringLiteral("settingsAppearancePresetCustom"));
    for (QAction* action : {actions.settingsAppearancePresetClassic,
                            actions.settingsAppearancePresetModern,
                            actions.settingsAppearancePresetHybrid,
                            actions.settingsAppearancePresetCustom})
        action->setCheckable(true);
    actions.settingsAppearancePresetCustom->setEnabled(false);
    actions.settingsSystemColorModeFollowSystem = createKeyBindingAction(QStringLiteral("settingsSystemColorModeFollowSystem"));
    actions.settingsSystemColorModeFollowSystem->setCheckable(true);
    actions.settingsSystemColorModeFollowSystem->setData(Settings::SystemColorModeFollowSystem);
    actions.settingsSystemColorModeLight = createKeyBindingAction(QStringLiteral("settingsSystemColorModeLight"));
    actions.settingsSystemColorModeLight->setCheckable(true);
    actions.settingsSystemColorModeLight->setData(Settings::SystemColorModeLight);
    actions.settingsSystemColorModeDark = createKeyBindingAction(QStringLiteral("settingsSystemColorModeDark"));
    actions.settingsSystemColorModeDark->setCheckable(true);
    actions.settingsSystemColorModeDark->setData(Settings::SystemColorModeDark);
    actions.settingsMenuAppearanceSystem = createKeyBindingAction(QStringLiteral("settingsMenuAppearanceSystem"));
    actions.settingsMenuAppearanceSpeedCrunch = createKeyBindingAction(QStringLiteral("settingsMenuAppearanceSpeedCrunch"));
    actions.settingsMenuAppearanceSystem->setCheckable(true);
    actions.settingsMenuAppearanceSystem->setData(Settings::MenuAppearanceSystem);
    actions.settingsMenuAppearanceSpeedCrunch->setCheckable(true);
    actions.settingsMenuAppearanceSpeedCrunch->setData(Settings::MenuAppearanceSpeedCrunch);
    actions.settingsDockAppearanceSystem = createKeyBindingAction(QStringLiteral("settingsDockAppearanceSystem"));
    actions.settingsDockAppearanceSpeedCrunch = createKeyBindingAction(QStringLiteral("settingsDockAppearanceSpeedCrunch"));
    actions.settingsDockAppearanceSystem->setCheckable(true);
    actions.settingsDockAppearanceSystem->setData(Settings::DockAppearanceSystem);
    actions.settingsDockAppearanceSpeedCrunch->setCheckable(true);
    actions.settingsDockAppearanceSpeedCrunch->setData(Settings::DockAppearanceSpeedCrunch);
    actions.settingsStatusBarAppearanceSystem = createKeyBindingAction(QStringLiteral("settingsStatusBarAppearanceSystem"));
    actions.settingsStatusBarAppearanceSpeedCrunch = createKeyBindingAction(QStringLiteral("settingsStatusBarAppearanceSpeedCrunch"));
    actions.settingsStatusBarAppearanceSystem->setCheckable(true);
    actions.settingsStatusBarAppearanceSystem->setData(Settings::StatusBarAppearanceSystem);
    actions.settingsStatusBarAppearanceSpeedCrunch->setCheckable(true);
    actions.settingsStatusBarAppearanceSpeedCrunch->setData(Settings::StatusBarAppearanceSpeedCrunch);
    actions.settingsToolTipAppearanceSystem = createKeyBindingAction(QStringLiteral("settingsToolTipAppearanceSystem"));
    actions.settingsToolTipAppearanceSpeedCrunch = createKeyBindingAction(QStringLiteral("settingsToolTipAppearanceSpeedCrunch"));
    actions.settingsToolTipAppearanceSystem->setCheckable(true);
    actions.settingsToolTipAppearanceSystem->setData(Settings::ToolTipAppearanceSystem);
    actions.settingsToolTipAppearanceSpeedCrunch->setCheckable(true);
    actions.settingsToolTipAppearanceSpeedCrunch->setData(Settings::ToolTipAppearanceSpeedCrunch);
    actions.settingsManualAppearanceSystem = createKeyBindingAction(QStringLiteral("settingsManualAppearanceSystem"));
    actions.settingsManualAppearanceSpeedCrunch = createKeyBindingAction(QStringLiteral("settingsManualAppearanceSpeedCrunch"));
    actions.settingsManualAppearanceSystem->setCheckable(true);
    actions.settingsManualAppearanceSystem->setData(Settings::ManualAppearanceSystem);
    actions.settingsManualAppearanceSpeedCrunch->setCheckable(true);
    actions.settingsManualAppearanceSpeedCrunch->setData(Settings::ManualAppearanceSpeedCrunch);
    actions.settingsKeypadAppearanceClassic = createKeyBindingAction(QStringLiteral("settingsKeypadAppearanceClassic"));
    actions.settingsKeypadAppearanceClassic->setCheckable(true);
    actions.settingsKeypadAppearanceClassic->setData(Settings::KeypadAppearanceClassic);
    actions.settingsKeypadAppearanceModern = createKeyBindingAction(QStringLiteral("settingsKeypadAppearanceModern"));
    actions.settingsKeypadAppearanceModern->setCheckable(true);
    actions.settingsKeypadAppearanceModern->setData(Settings::KeypadAppearanceModern);
    actions.settingsEditorDisplayClassic = createKeyBindingAction(QStringLiteral("settingsEditorDisplayClassic"));
    actions.settingsEditorDisplayClassic->setCheckable(true);
    actions.settingsEditorDisplayClassic->setData(Settings::EditorDisplayClassic);
    actions.settingsEditorDisplayModern = createKeyBindingAction(QStringLiteral("settingsEditorDisplayModern"));
    actions.settingsEditorDisplayModern->setCheckable(true);
    actions.settingsEditorDisplayModern->setData(Settings::EditorDisplayModern);
    actions.settingsLanguage = createKeyBindingAction(QStringLiteral("settingsLanguage"));
    actions.settingsRadixCharComma = createKeyBindingAction(QStringLiteral("settingsRadixCharComma"));
    actions.settingsRadixCharDefault = createKeyBindingAction(QStringLiteral("settingsRadixCharDefault"));
    actions.settingsRadixCharDot = createKeyBindingAction(QStringLiteral("settingsRadixCharDot"));
    actions.settingsRadixCharBoth = createKeyBindingAction(QStringLiteral("settingsRadixCharBoth"));
    actions.settingsResultFormat0Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat0Digits"));
    actions.settingsResultFormat15Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat15Digits"));
    actions.settingsResultFormat2Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat2Digits"));
    actions.settingsResultFormat3Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat3Digits"));
    actions.settingsResultFormat50Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat50Digits"));
    actions.settingsResultFormat8Digits = createKeyBindingAction(QStringLiteral("settingsResultFormat8Digits"));
    actions.settingsResultFormatCustomDigits = createKeyBindingAction(QStringLiteral("settingsResultFormatCustomDigits"));
    actions.settingsResultRoundingHalfAwayFromZero = createKeyBindingAction(QStringLiteral("settingsResultRoundingHalfAwayFromZero"));
    actions.settingsResultRoundingHalfEven = createKeyBindingAction(QStringLiteral("settingsResultRoundingHalfEven"));
    actions.settingsResultRoundingTowardZero = createKeyBindingAction(QStringLiteral("settingsResultRoundingTowardZero"));
    actions.settingsResultRoundingTowardPositiveInfinity = createKeyBindingAction(QStringLiteral("settingsResultRoundingTowardPositiveInfinity"));
    actions.settingsResultRoundingTowardNegativeInfinity = createKeyBindingAction(QStringLiteral("settingsResultRoundingTowardNegativeInfinity"));
    actions.settingsResultFormatAutoPrecision = createKeyBindingAction(QStringLiteral("settingsResultFormatAutoPrecision"));
    actions.settingsResultFormatBinary = createKeyBindingAction(QStringLiteral("settingsResultFormatBinary"));
    actions.settingsResultFormatEngineering = createKeyBindingAction(QStringLiteral("settingsResultFormatEngineering"));
    actions.settingsRemoveTrailingZeroes = createKeyBindingAction(QStringLiteral("settingsRemoveTrailingZeroes"));
    actions.settingsRemoveTrailingZeroes->setObjectName(QStringLiteral("RemoveTrailingZeroesAction"));
    actions.settingsRemoveTrailingZeroes->setCheckable(true);
    actions.settingsAutoScaleUnitPrefixes = createKeyBindingAction(QStringLiteral("settingsAutoScaleUnitPrefixes"));
    actions.settingsAutoScaleUnitPrefixes->setObjectName(QStringLiteral("AutoScaleUnitPrefixesAction"));
    actions.settingsAutoScaleUnitPrefixes->setCheckable(true);
    const auto createResultUnitsAction = [&](const char* id, const char* objectName,
                                             Settings::ResultUnits mode) {
        QAction* action = createKeyBindingAction(QString::fromLatin1(id));
        action->setObjectName(QString::fromLatin1(objectName));
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
        return action;
    };
    actions.settingsResultUnitsSi = createResultUnitsAction(
        "settingsResultUnitsSi", "ResultUnitsSiAction", Settings::ResultUnitsSi);
    actions.settingsResultUnitsTyped = createResultUnitsAction(
        "settingsResultUnitsTyped", "ResultUnitsTypedAction", Settings::ResultUnitsTyped);
    actions.settingsResultUnitsBoth = createResultUnitsAction(
        "settingsResultUnitsBoth", "ResultUnitsBothAction", Settings::ResultUnitsBoth);
    actions.settingsResultFormatFixed = createKeyBindingAction(QStringLiteral("settingsResultFormatFixed"));
    actions.settingsResultFormatGeneral = createKeyBindingAction(QStringLiteral("settingsResultFormatGeneral"));
    actions.settingsResultFormatHexadecimal = createKeyBindingAction(QStringLiteral("settingsResultFormatHexadecimal"));
    actions.settingsResultFormatOctal = createKeyBindingAction(QStringLiteral("settingsResultFormatOctal"));
    actions.settingsResultFormatRational = createKeyBindingAction(QStringLiteral("settingsResultFormatRational"));
    actions.settingsResultFormatScientific = createKeyBindingAction(QStringLiteral("settingsResultFormatScientific"));
    actions.settingsResultFormatCartesian = createKeyBindingAction(QStringLiteral("settingsResultFormatCartesian"));
    actions.settingsResultFormatPolar = createKeyBindingAction(QStringLiteral("settingsResultFormatPolar"));
    actions.settingsResultFormatTrigonometric = createKeyBindingAction(QStringLiteral("settingsResultFormatTrigonometric"));
    actions.settingsResultFormatCis = createKeyBindingAction(QStringLiteral("settingsResultFormatCis"));
    actions.settingsResultFormatPolarAngle = createKeyBindingAction(QStringLiteral("settingsResultFormatPolarAngle"));
    actions.settingsImaginaryUnitI = createKeyBindingAction(QStringLiteral("settingsImaginaryUnitI"));
    actions.settingsImaginaryUnitJ = createKeyBindingAction(QStringLiteral("settingsImaginaryUnitJ"));
    actions.settingsResultFormatSexagesimal = createKeyBindingAction(QStringLiteral("settingsResultFormatSexagesimal"));
    actions.settingsUnitNegativeExponentSuperscript = createKeyBindingAction(QStringLiteral("settingsUnitNegativeExponentSuperscript"));
    actions.settingsUnitNegativeExponentFraction = createKeyBindingAction(QStringLiteral("settingsUnitNegativeExponentFraction"));
    actions.helpManual = createKeyBindingAction(QStringLiteral("helpManual"));
    actions.helpFaq = new QAction(&m_window);
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    actions.helpUpdates = createKeyBindingAction(QStringLiteral("helpUpdates"));
#endif
    actions.helpFeedback = createKeyBindingAction(QStringLiteral("helpFeedback"));
    actions.helpCommunity = createKeyBindingAction(QStringLiteral("helpCommunity"));
    actions.helpSource = createKeyBindingAction(QStringLiteral("helpSource"));
    actions.helpDonate = createKeyBindingAction(QStringLiteral("helpDonate"));
    actions.helpAbout = createKeyBindingAction(QStringLiteral("helpAbout"));
    actions.helpDiagnostics = createKeyBindingAction(QStringLiteral("helpDiagnostics"));
    actions.helpDiagnostics->setObjectName(QStringLiteral("AppDiagnosticsAction"));
    actions.helpDiagnostics->setMenuRole(QAction::NoRole);
    actions.contextHelp = createKeyBindingAction(QStringLiteral("contextHelp"));

    actions.settingsAngleUnitDegree->setCheckable(true);
    actions.settingsAngleUnitRadian->setCheckable(true);
    actions.settingsAngleUnitGradian->setCheckable(true);
    actions.settingsAngleUnitTurn->setCheckable(true);
    actions.settingsAngleUnitRevolution->setCheckable(true);
    actions.settingsBehaviorAlwaysOnTop->setCheckable(true);
    actions.settingsOpenPrivateTabOnStartup->setCheckable(true);
    actions.settingsBehaviorAutoAns->setCheckable(true);
    actions.settingsBehaviorAutoCompletion->setCheckable(true);
    actions.settingsBehaviorAutoCompletionAcceptWithEnter->setCheckable(true);
    actions.settingsBehaviorAutoCompletionBuiltInFunctions->setCheckable(true);
    actions.settingsBehaviorAutoCompletionBuiltInVariables->setCheckable(true);
    actions.settingsBehaviorAutoCompletionLongFormUnits->setCheckable(true);
    actions.settingsBehaviorAutoCompletionUserFunctions->setCheckable(true);
    actions.settingsBehaviorAutoCompletionUserVariables->setCheckable(true);
    actions.settingsBehaviorLeaveLastExpression->setCheckable(true);
    actions.settingsBehaviorUpDownArrowNever->setCheckable(true);
    actions.settingsBehaviorUpDownArrowNever->setData(Settings::UpDownArrowBehaviorNever);
    actions.settingsBehaviorUpDownArrowAlways->setCheckable(true);
    actions.settingsBehaviorUpDownArrowAlways->setData(Settings::UpDownArrowBehaviorAlways);
    actions.settingsBehaviorUpDownArrowSingleLineOnly->setCheckable(true);
    actions.settingsBehaviorUpDownArrowSingleLineOnly->setData(Settings::UpDownArrowBehaviorSingleLineOnly);
    actions.settingsBehaviorPartialResults->setCheckable(true);
    actions.settingsBehaviorSaveWindowPositionOnExit->setCheckable(true);
    actions.settingsBehaviorSyntaxHighlighting->setCheckable(true);
    actions.settingsEditingInputDigitGrouping->setCheckable(true);
    actions.settingsEditingAutomaticInputAdjustments->setCheckable(true);
    actions.settingsEditingCursorBlinking->setCheckable(true);
    actions.settingsEditingEscapeClearsEditor->setCheckable(true);
    actions.settingsBehaviorHoverHighlightResults->setCheckable(true);
    actions.settingsDisplayAlignResultsToBottom->setCheckable(true);
    actions.settingsDisplayInlineResults->setCheckable(true);
    actions.settingsDisplayCommentsAbove->setCheckable(true);
    actions.settingsBehaviorDigitGroupingNone->setCheckable(true);
    actions.settingsBehaviorDigitGroupingNone->setData(0);
    actions.settingsBehaviorDigitGroupingOneSpace->setCheckable(true);
    actions.settingsBehaviorDigitGroupingOneSpace->setData(1);
    actions.settingsBehaviorDigitGroupingTwoSpaces->setCheckable(true);
    actions.settingsBehaviorDigitGroupingTwoSpaces->setData(2);
    actions.settingsBehaviorDigitGroupingThreeSpaces->setCheckable(true);
    actions.settingsBehaviorDigitGroupingThreeSpaces->setData(3);
    actions.settingsBehaviorDigitGroupingIntegerPartOnly->setCheckable(true);
    actions.settingsBehaviorAutoResultToClipboard->setCheckable(true);
    actions.settingsSkipClearSessionConfirmation->setCheckable(true);
    actions.settingsBehaviorSimplifyResultExpressions->setCheckable(true);
    actions.settingsRadixCharComma->setCheckable(true);
    actions.settingsRadixCharDefault->setCheckable(true);
    actions.settingsRadixCharDot->setCheckable(true);
    actions.settingsRadixCharBoth->setCheckable(true);
    actions.settingsResultFormat0Digits->setCheckable(true);
    actions.settingsResultFormat15Digits->setCheckable(true);
    actions.settingsResultFormat2Digits->setCheckable(true);
    actions.settingsResultFormat3Digits->setCheckable(true);
    actions.settingsResultFormat50Digits->setCheckable(true);
    actions.settingsResultFormat8Digits->setCheckable(true);
    actions.settingsResultFormatCustomDigits->setCheckable(true);
    actions.settingsResultRoundingHalfAwayFromZero->setCheckable(true);
    actions.settingsResultRoundingHalfAwayFromZero->setData(Settings::ResultRoundingHalfAwayFromZero);
    actions.settingsResultRoundingHalfEven->setCheckable(true);
    actions.settingsResultRoundingHalfEven->setData(Settings::ResultRoundingHalfEven);
    actions.settingsResultRoundingTowardZero->setCheckable(true);
    actions.settingsResultRoundingTowardZero->setData(Settings::ResultRoundingTowardZero);
    actions.settingsResultRoundingTowardPositiveInfinity->setCheckable(true);
    actions.settingsResultRoundingTowardPositiveInfinity->setData(Settings::ResultRoundingTowardPositiveInfinity);
    actions.settingsResultRoundingTowardNegativeInfinity->setCheckable(true);
    actions.settingsResultRoundingTowardNegativeInfinity->setData(Settings::ResultRoundingTowardNegativeInfinity);
    actions.settingsResultFormatAutoPrecision->setCheckable(true);
    actions.settingsResultFormatBinary->setCheckable(true);
    actions.settingsResultFormatCartesian->setCheckable(true);
    actions.settingsResultFormatEngineering->setCheckable(true);
    actions.settingsResultFormatFixed->setCheckable(true);
    actions.settingsResultFormatGeneral->setCheckable(true);
    actions.settingsResultFormatHexadecimal->setCheckable(true);
    actions.settingsResultFormatOctal->setCheckable(true);
    actions.settingsResultFormatPolar->setCheckable(true);
    actions.settingsResultFormatTrigonometric->setCheckable(true);
    actions.settingsResultFormatCis->setCheckable(true);
    actions.settingsResultFormatPolarAngle->setCheckable(true);
    actions.settingsImaginaryUnitI->setCheckable(true);
    actions.settingsImaginaryUnitJ->setCheckable(true);
    actions.settingsResultFormatRational->setCheckable(true);
    actions.settingsResultFormatScientific->setCheckable(true);
    actions.settingsResultFormatSexagesimal->setCheckable(true);
    actions.settingsUnitNegativeExponentSuperscript->setCheckable(true);
    actions.settingsUnitNegativeExponentSuperscript->setData(
        static_cast<int>(Settings::UnitNegativeExponentSuperscript));
    actions.settingsUnitNegativeExponentFraction->setCheckable(true);
    actions.settingsUnitNegativeExponentFraction->setData(
        static_cast<int>(Settings::UnitNegativeExponentFraction));
    actions.viewConstants->setCheckable(true);
    actions.viewFullScreenMode->setCheckable(true);
    actions.viewFunctions->setCheckable(true);
    actions.viewUnits->setCheckable(true);
    actions.viewHistory->setCheckable(true);
    actions.viewKeypadDisabled->setCheckable(true);
    actions.viewKeypadDisabled->setData(Settings::KeypadModeDisabled);
    actions.viewKeypadBasicWide->setCheckable(true);
    actions.viewKeypadBasicWide->setData(Settings::KeypadModeBasicWide);
    actions.viewKeypadScientificWide->setCheckable(true);
    actions.viewKeypadScientificWide->setData(Settings::KeypadModeScientificWide);
    actions.viewKeypadScientificNarrow->setCheckable(true);
    actions.viewKeypadScientificNarrow->setData(Settings::KeypadModeScientificNarrow);
    actions.viewKeypadCustom->setCheckable(true);
    actions.viewKeypadCustom->setData(Settings::KeypadModeCustom);
    actions.viewKeypadZoom50->setCheckable(true);
    actions.viewKeypadZoom50->setData(50);
    actions.viewKeypadZoom75->setCheckable(true);
    actions.viewKeypadZoom75->setData(75);
    actions.viewKeypadZoom100->setCheckable(true);
    actions.viewKeypadZoom100->setData(100);
    actions.viewKeypadZoom150->setCheckable(true);
    actions.viewKeypadZoom150->setData(150);
    actions.viewKeypadZoom200->setCheckable(true);
    actions.viewKeypadZoom200->setData(200);
    actions.viewFormulaBook->setCheckable(true);
    actions.viewExpressionPreview->setCheckable(true);
    actions.viewPlots->setCheckable(true);
    actions.viewStatusBar->setCheckable(true);
    actions.viewMenuBar->setCheckable(true);
    actions.viewVariables->setCheckable(true);
    actions.viewBitfield->setCheckable(true);
    actions.viewUserFunctions->setCheckable(true);
    actions.viewUserUnits->setCheckable(true);

    const auto schemes = ColorScheme::enumerate(); // TODO: use qAsConst().
    for (auto& colorScheme : schemes) {
        auto action = new QAction(&m_window);
        action->setCheckable(true);
        action->setText(colorSchemeDisplayName(colorScheme));
        action->setData(colorScheme);
        actions.settingsDisplayColorSchemes.append(action);
    }
}

void MainWindowControls::createActionGroups()
{
    actionGroups.subsequentLaunch = new QActionGroup(&m_window);
    actionGroups.subsequentLaunch->setObjectName(QStringLiteral("SubsequentLaunchActions"));
    actionGroups.subsequentLaunch->addAction(actions.settingsLaunchActivate);
    actionGroups.subsequentLaunch->addAction(actions.settingsLaunchNewWindow);
    actionGroups.subsequentLaunch->addAction(actions.settingsLaunchNewTab);
    StartupDiagnostics::Scope timing("Create action groups");
    actionGroups.resultFormat = new QActionGroup(&m_window);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatBinary);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatGeneral);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatFixed);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatEngineering);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatScientific);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatRational);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatOctal);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatHexadecimal);
    actionGroups.resultFormat->addAction(actions.settingsResultFormatSexagesimal);


    actionGroups.complexFormat = new QActionGroup(&m_window);
    actionGroups.complexFormat->addAction(actions.settingsResultFormatCartesian);
    actionGroups.complexFormat->addAction(actions.settingsResultFormatPolar);
    actionGroups.complexFormat->addAction(actions.settingsResultFormatTrigonometric);
    actionGroups.complexFormat->addAction(actions.settingsResultFormatCis);
    actionGroups.complexFormat->addAction(actions.settingsResultFormatPolarAngle);

    actionGroups.imaginaryUnit = new QActionGroup(&m_window);
    actionGroups.imaginaryUnit->addAction(actions.settingsImaginaryUnitI);
    actionGroups.imaginaryUnit->addAction(actions.settingsImaginaryUnitJ);

    actionGroups.radixChar = new QActionGroup(&m_window);
    actionGroups.radixChar->addAction(actions.settingsRadixCharDefault);
    actionGroups.radixChar->addAction(actions.settingsRadixCharDot);
    actionGroups.radixChar->addAction(actions.settingsRadixCharComma);
    actionGroups.radixChar->addAction(actions.settingsRadixCharBoth);

    actionGroups.digits = new QActionGroup(&m_window);
    actionGroups.digits->addAction(actions.settingsResultFormatAutoPrecision);
    actionGroups.digits->addAction(actions.settingsResultFormat0Digits);
    actionGroups.digits->addAction(actions.settingsResultFormat2Digits);
    actionGroups.digits->addAction(actions.settingsResultFormat3Digits);
    actionGroups.digits->addAction(actions.settingsResultFormat8Digits);
    actionGroups.digits->addAction(actions.settingsResultFormat15Digits);
    actionGroups.digits->addAction(actions.settingsResultFormat50Digits);
    actionGroups.digits->addAction(actions.settingsResultFormatCustomDigits);

    actionGroups.resultRoundingMode = new QActionGroup(&m_window);
    actionGroups.resultRoundingMode->addAction(actions.settingsResultRoundingHalfAwayFromZero);
    actionGroups.resultRoundingMode->addAction(actions.settingsResultRoundingHalfEven);
    actionGroups.resultRoundingMode->addAction(actions.settingsResultRoundingTowardZero);
    actionGroups.resultRoundingMode->addAction(actions.settingsResultRoundingTowardPositiveInfinity);
    actionGroups.resultRoundingMode->addAction(actions.settingsResultRoundingTowardNegativeInfinity);

    actionGroups.angle = new QActionGroup(&m_window);
    actionGroups.angle->addAction(actions.settingsAngleUnitDegree);
    actionGroups.angle->addAction(actions.settingsAngleUnitRadian);
    actionGroups.angle->addAction(actions.settingsAngleUnitGradian);
    actionGroups.angle->addAction(actions.settingsAngleUnitTurn);
    actionGroups.angle->addAction(actions.settingsAngleUnitRevolution);

    actionGroups.colorScheme = new QActionGroup(&m_window);
    actionGroups.appearancePreset = new QActionGroup(&m_window);
    actionGroups.appearancePreset->setObjectName(QStringLiteral("AppearancePresetActions"));
    actionGroups.appearancePreset->addAction(actions.settingsAppearancePresetClassic);
    actionGroups.appearancePreset->addAction(actions.settingsAppearancePresetModern);
    actionGroups.appearancePreset->addAction(actions.settingsAppearancePresetHybrid);
    actionGroups.appearancePreset->addAction(actions.settingsAppearancePresetCustom);
    actionGroups.systemColorMode = new QActionGroup(&m_window);
    actionGroups.systemColorMode->setObjectName(QStringLiteral("SystemColorModeActions"));
    actionGroups.systemColorMode->addAction(actions.settingsSystemColorModeFollowSystem);
    actionGroups.systemColorMode->addAction(actions.settingsSystemColorModeLight);
    actionGroups.systemColorMode->addAction(actions.settingsSystemColorModeDark);
    actionGroups.menuAppearance = new QActionGroup(&m_window);
    actionGroups.menuAppearance->setObjectName(QStringLiteral("MenuAppearanceActions"));
    actionGroups.menuAppearance->addAction(actions.settingsMenuAppearanceSystem);
    actionGroups.menuAppearance->addAction(actions.settingsMenuAppearanceSpeedCrunch);
    actionGroups.dockAppearance = new QActionGroup(&m_window);
    actionGroups.dockAppearance->setObjectName(QStringLiteral("DockAppearanceActions"));
    actionGroups.dockAppearance->addAction(actions.settingsDockAppearanceSystem);
    actionGroups.dockAppearance->addAction(actions.settingsDockAppearanceSpeedCrunch);
    actionGroups.statusBarAppearance = new QActionGroup(&m_window);
    actionGroups.statusBarAppearance->setObjectName(QStringLiteral("StatusBarAppearanceActions"));
    actionGroups.statusBarAppearance->addAction(actions.settingsStatusBarAppearanceSystem);
    actionGroups.statusBarAppearance->addAction(actions.settingsStatusBarAppearanceSpeedCrunch);
    actionGroups.toolTipAppearance = new QActionGroup(&m_window);
    actionGroups.toolTipAppearance->setObjectName(QStringLiteral("ToolTipAppearanceActions"));
    actionGroups.toolTipAppearance->addAction(actions.settingsToolTipAppearanceSystem);
    actionGroups.toolTipAppearance->addAction(actions.settingsToolTipAppearanceSpeedCrunch);
    actionGroups.manualAppearance = new QActionGroup(&m_window);
    actionGroups.manualAppearance->setObjectName(QStringLiteral("ManualAppearanceActions"));
    actionGroups.manualAppearance->addAction(actions.settingsManualAppearanceSystem);
    actionGroups.manualAppearance->addAction(actions.settingsManualAppearanceSpeedCrunch);
    actionGroups.keypadAppearance = new QActionGroup(&m_window);
    actionGroups.keypadAppearance->setObjectName(QStringLiteral("KeypadAppearanceActions"));
    actionGroups.keypadAppearance->addAction(actions.settingsKeypadAppearanceClassic);
    actionGroups.keypadAppearance->addAction(actions.settingsKeypadAppearanceModern);
    actionGroups.editorDisplayStyle = new QActionGroup(&m_window);
    actionGroups.editorDisplayStyle->setObjectName(QStringLiteral("EditorDisplayStyleActions"));
    actionGroups.editorDisplayStyle->addAction(actions.settingsEditorDisplayClassic);
    actionGroups.editorDisplayStyle->addAction(actions.settingsEditorDisplayModern);
    const auto schemes = actions.settingsDisplayColorSchemes;
    for (auto& action : schemes)
        actionGroups.colorScheme->addAction(action);

    actionGroups.digitGrouping = new QActionGroup(&m_window);
    actionGroups.digitGrouping->addAction(actions.settingsBehaviorDigitGroupingNone);
    actionGroups.digitGrouping->addAction(actions.settingsBehaviorDigitGroupingOneSpace);
    actionGroups.digitGrouping->addAction(actions.settingsBehaviorDigitGroupingTwoSpaces);
    actionGroups.digitGrouping->addAction(actions.settingsBehaviorDigitGroupingThreeSpaces);

    actionGroups.upDownArrowBehavior = new QActionGroup(&m_window);
    actionGroups.upDownArrowBehavior->addAction(actions.settingsBehaviorUpDownArrowNever);
    actionGroups.upDownArrowBehavior->addAction(actions.settingsBehaviorUpDownArrowAlways);
    actionGroups.upDownArrowBehavior->addAction(actions.settingsBehaviorUpDownArrowSingleLineOnly);

    actionGroups.keypad = new QActionGroup(&m_window);
    actionGroups.keypad->addAction(actions.viewKeypadDisabled);
    actionGroups.keypad->addAction(actions.viewKeypadBasicWide);
    actionGroups.keypad->addAction(actions.viewKeypadScientificWide);
    actionGroups.keypad->addAction(actions.viewKeypadScientificNarrow);
    actionGroups.keypad->addAction(actions.viewKeypadCustom);

    actionGroups.keypadZoom = new QActionGroup(&m_window);
    actionGroups.keypadZoom->addAction(actions.viewKeypadZoom50);
    actionGroups.keypadZoom->addAction(actions.viewKeypadZoom75);
    actionGroups.keypadZoom->addAction(actions.viewKeypadZoom100);
    actionGroups.keypadZoom->addAction(actions.viewKeypadZoom150);
    actionGroups.keypadZoom->addAction(actions.viewKeypadZoom200);

    actionGroups.unitNegativeExponentStyle = new QActionGroup(&m_window);
    actionGroups.unitNegativeExponentStyle->addAction(
        actions.settingsUnitNegativeExponentSuperscript);
    actionGroups.unitNegativeExponentStyle->addAction(
        actions.settingsUnitNegativeExponentFraction);

    actionGroups.resultUnits = new QActionGroup(&m_window);
    actionGroups.resultUnits->addAction(actions.settingsResultUnitsSi);
    actionGroups.resultUnits->addAction(actions.settingsResultUnitsTyped);
    actionGroups.resultUnits->addAction(actions.settingsResultUnitsBoth);
}

void MainWindow::setActionsText()
{
    m_controls->actions.sessionExportHtml->setText(QStringLiteral("&HTML"));
    m_controls->actions.sessionExportMathMlPrint->setText(MainWindow::tr("&Print-friendly"));
    m_controls->actions.sessionExportMathMlTheme->setText(MainWindow::tr("&Current Theme"));
    m_controls->actions.sessionExportLatex->setText(QStringLiteral("&LaTeX"));
    m_controls->actions.sessionExportPdf->setText(QStringLiteral("&PDF"));
    m_controls->actions.sessionExportJson->setText(QStringLiteral("JSON"));
    m_controls->actions.sessionExportPlainText->setText(MainWindow::tr("Plain &text"));
    m_controls->actions.sessionImport->setText(MainWindow::tr("&Import..."));
    m_controls->actions.sessionImportUserDefinitions->setText(MainWindow::tr("User &Definitions..."));
    m_controls->actions.sessionNewTab->setText(MainWindow::tr("New &Tab"));
    m_controls->actions.sessionNewPrivate->setText(MainWindow::tr("New &Private Tab"));
    m_controls->actions.sessionConvertPrivacy->setText(m_workspace->activeSession && m_workspace->activeSession->isPrivate()
        ? MainWindow::tr("Keep") : MainWindow::tr("Make Private..."));
    m_controls->actions.sessionNewWindow->setText(MainWindow::tr("New &Window"));
    m_controls->actions.sessionOpen->setText(MainWindow::tr("&Open..."));
    m_controls->actions.sessionRename->setText(MainWindow::tr("&Rename..."));
    m_controls->actions.sessionClone->setText(MainWindow::tr("Clo&ne..."));
    m_controls->actions.sessionClear->setText(MainWindow::tr("Clear &History"));
    m_controls->actions.sessionClose->setText(MainWindow::tr("&Close Tab"));
    m_controls->actions.sessionReopen->setText(MainWindow::tr("Reopen Clo&sed Tab"));
    m_controls->actions.sessionOpenSessionsFolder->setText(MainWindow::tr("Open Sessions &Folder"));
    m_controls->actions.sessionQuit->setText(MainWindow::tr("&Quit"));

    m_controls->actions.editClearExpression->setText(MainWindow::tr("Clear E&xpression"));
    m_controls->actions.editUndo->setText(MainWindow::tr("&Undo"));
    m_controls->actions.editRedo->setText(MainWindow::tr("&Redo"));
    m_controls->actions.editCut->setText(MainWindow::tr("Cu&t"));
    m_controls->actions.editClearHistory->setText(MainWindow::tr("R&eset"));
    m_controls->actions.editCopyLastResult->setText(MainWindow::tr("Copy &Last Result"));
    m_controls->actions.editCopy->setText(MainWindow::tr("&Copy"));
    m_controls->actions.editPaste->setText(MainWindow::tr("&Paste"));
    m_controls->actions.editSelectExpression->setText(MainWindow::tr("&Select Expression"));
    m_controls->actions.editWrapSelection->setText(MainWindow::tr("&Wrap in Parentheses"));

    m_controls->actions.viewConstants->setText(MainWindow::tr("&Constants"));
    m_controls->actions.viewFullScreenMode->setText(MainWindow::tr("Full Scr&een Mode"));
    m_controls->actions.viewFunctions->setText(MainWindow::tr("&Functions"));
    m_controls->actions.viewUnits->setText(MainWindow::tr("Uni&ts"));
    m_controls->actions.viewHistory->setText(MainWindow::tr("&History"));
    updateKeypadDisabledActionText();
    m_controls->actions.viewKeypadBasicWide->setText(MainWindow::tr("&Basic"));
    m_controls->actions.viewKeypadScientificWide->setText(MainWindow::tr("&Scientific (wide)"));
    m_controls->actions.viewKeypadScientificNarrow->setText(MainWindow::tr("Scientific (narrow)"));
    m_controls->actions.viewKeypadCustom->setText(MainWindow::tr("&Custom"));
    m_controls->actions.viewKeypadZoom50->setText(QStringLiteral("50%"));
    m_controls->actions.viewKeypadZoom75->setText(QStringLiteral("75%"));
    m_controls->actions.viewKeypadZoom100->setText(QStringLiteral("100%"));
    m_controls->actions.viewKeypadZoom150->setText(QStringLiteral("150%"));
    m_controls->actions.viewKeypadZoom200->setText(QStringLiteral("200%"));
    m_controls->actions.viewFormulaBook->setText(MainWindow::tr("Formula &Book"));
    m_controls->actions.viewExpressionPreview->setText(MainWindow::tr("&Expression Preview"));
    m_controls->actions.viewPlots->setText(MainWindow::tr("Plots"));
    m_controls->actions.viewStatusBar->setText(MainWindow::tr("&Status Bar"));
    m_controls->actions.viewMenuBar->setText(MainWindow::tr("Main &Menu"));
    m_controls->actions.viewVariables->setText(MainWindow::tr("User &Variables"));
    m_controls->actions.viewBitfield->setText(MainWindow::tr("Bitfield"));
    m_controls->actions.viewSplitLeft->setText(MainWindow::tr("&Left"));
    m_controls->actions.viewSplitRight->setText(MainWindow::tr("&Right"));
    m_controls->actions.viewSplitUp->setText(MainWindow::tr("&Up"));
    m_controls->actions.viewSplitDown->setText(MainWindow::tr("&Down"));
    m_controls->actions.viewClosePane->setText(MainWindow::tr("Close Pa&ne"));
    m_controls->actions.viewUserFunctions->setText(MainWindow::tr("Use&r Functions"));
    m_controls->actions.viewUserUnits->setText(MainWindow::tr("User &Units"));

    m_controls->actions.settingsAngleUnitDegree->setText(MainWindow::tr("&Degree"));
    m_controls->actions.settingsAngleUnitRadian->setText(MainWindow::tr("&Radian"));
    m_controls->actions.settingsAngleUnitGradian->setText(MainWindow::tr("&Gradian"));
    m_controls->actions.settingsAngleUnitTurn->setText(MainWindow::tr("&Turn"));
    m_controls->actions.settingsAngleUnitRevolution->setText(MainWindow::tr("Re&volution"));
    m_controls->actions.settingsBehaviorAlwaysOnTop->setText(MainWindow::tr("Always on &Top"));
    m_controls->actions.settingsBehaviorAutoAns->setText(MainWindow::tr("Auto-Insert a&ns"));
    m_controls->actions.settingsBehaviorAutoAns->setToolTip(MainWindow::tr("If a new expression starts with +, -, *, or /, SpeedCrunch inserts \"ans\" first."));
    m_controls->actions.settingsBehaviorAutoAns->setStatusTip(MainWindow::tr("If a new expression starts with +, -, *, or /, SpeedCrunch inserts \"ans\" first."));
    m_controls->actions.settingsBehaviorAutoCompletion->setText(MainWindow::tr("Automatic &Completion"));
    m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter->setText(MainWindow::tr("&Accept with Enter"));
    m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter->setToolTip(MainWindow::tr("Accept the current autocomplete suggestion with Enter without first selecting it with the arrow keys."));
    m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter->setStatusTip(m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter->toolTip());
    m_controls->actions.settingsBehaviorAutoCompletionBuiltInFunctions->setText(MainWindow::tr("&Built-in Functions"));
    m_controls->actions.settingsBehaviorAutoCompletionBuiltInVariables->setText(MainWindow::tr("Built-in &Variables"));
    m_controls->actions.settingsBehaviorAutoCompletionLongFormUnits->setText(MainWindow::tr("&Units"));
    m_controls->actions.settingsBehaviorAutoCompletionUserFunctions->setText(MainWindow::tr("User &Functions"));
    m_controls->actions.settingsBehaviorAutoCompletionUserVariables->setText(MainWindow::tr("User Va&riables"));
    m_controls->actions.settingsBehaviorPartialResults->setText(MainWindow::tr("Show Live Result &Preview"));
    m_controls->actions.settingsBehaviorSaveWindowPositionOnExit->setText(MainWindow::tr("Save &Window Position on Exit"));
    m_controls->actions.settingsOpenPrivateTabOnStartup->setText(MainWindow::tr("Open a Private Tab on Startup"));
    m_controls->actions.settingsLaunchActivate->setText(MainWindow::tr("Activate Existing Window"));
    m_controls->actions.settingsLaunchNewWindow->setText(MainWindow::tr("Open New Window"));
    m_controls->actions.settingsLaunchNewTab->setText(MainWindow::tr("Open New Tab"));
    m_controls->actions.settingsOpenPrivateTabOnStartup->setToolTip(MainWindow::tr("Open and focus a new private tab whenever SpeedCrunch starts."));
    m_controls->actions.settingsOpenPrivateTabOnStartup->setStatusTip(m_controls->actions.settingsOpenPrivateTabOnStartup->toolTip());
    m_controls->actions.settingsBehaviorSyntaxHighlighting->setText(MainWindow::tr("Syntax &Highlighting"));
    m_controls->actions.settingsEditingInputDigitGrouping->setText(MainWindow::tr("Group Digits in &Input"));
    m_controls->actions.settingsEditingAutomaticInputAdjustments->setText(MainWindow::tr("Automatic Input &Adjustments"));
    m_controls->actions.settingsEditingAutomaticInputAdjustments->setToolTip(MainWindow::tr("Automatically adjust operators, spacing, brackets, and powers, and restrict input to valid characters."));
    m_controls->actions.settingsEditingInputDigitGrouping->setToolTip(MainWindow::tr("Group input digits using the selected number format."));
    m_controls->actions.settingsEditingCursorBlinking->setText(MainWindow::tr("&Blinking Cursor"));
    m_controls->actions.settingsEditingCursorBlinking->setToolTip(MainWindow::tr("Blink the cursor in the expression editor."));
    m_controls->actions.settingsEditingEscapeClearsEditor->setText(MainWindow::tr("&Escape Clears Editor"));
    m_controls->actions.settingsEditingEscapeClearsEditor->setToolTip(MainWindow::tr("Clear the focused expression editor with Escape after dismissing any popup or preview."));
    m_controls->actions.settingsBehaviorHoverHighlightResults->setText(MainWindow::tr("Hover Highlighting"));
    m_controls->actions.settingsDisplayAlignResultsToBottom->setText(MainWindow::tr("Align Results to &Bottom"));
    m_controls->actions.settingsDisplayInlineResults->setText(MainWindow::tr("Show Results on O&ne Line"));
    m_controls->actions.settingsDisplayInlineResults->setToolTip(MainWindow::tr(
        "In history, show the expression and its results on the same line. "
        "Live previews also show all result formats on one line. Long lines still wrap."));
    m_controls->actions.settingsDisplayCommentsAbove->setText(MainWindow::tr("Comments &Above Calculations"));
    m_controls->actions.settingsBehaviorDigitGroupingNone->setText(MainWindow::tr("Disabled"));
    m_controls->actions.settingsBehaviorDigitGroupingOneSpace->setText(MainWindow::tr("Small Space"));
    m_controls->actions.settingsBehaviorDigitGroupingTwoSpaces->setText(MainWindow::tr("Medium Space"));
    m_controls->actions.settingsBehaviorDigitGroupingThreeSpaces->setText(MainWindow::tr("Large Space"));
    m_controls->actions.settingsBehaviorDigitGroupingIntegerPartOnly->setText(MainWindow::tr("Group Integer Part Only"));
    m_controls->actions.settingsBehaviorLeaveLastExpression->setText(MainWindow::tr("Keep Expression After Evaluation"));
    m_controls->actions.settingsBehaviorLeaveLastExpression->setToolTip(MainWindow::tr("After pressing Enter, keep the entered expression selected in the editor."));
    m_controls->actions.settingsBehaviorLeaveLastExpression->setStatusTip(MainWindow::tr("After pressing Enter, keep the entered expression selected in the editor."));
    m_controls->actions.settingsBehaviorUpDownArrowNever->setText(MainWindow::tr("Never"));
    m_controls->actions.settingsBehaviorUpDownArrowAlways->setText(MainWindow::tr("Always"));
    m_controls->actions.settingsBehaviorUpDownArrowSingleLineOnly->setText(MainWindow::tr("Only for Single-Line Expressions"));
    m_controls->actions.settingsBehaviorAutoResultToClipboard->setText(MainWindow::tr("Copy New Results Automatically"));
    m_controls->actions.settingsSkipClearSessionConfirmation->setText(MainWindow::tr("Skip Clear History Confirmation"));
    m_controls->actions.settingsBehaviorSimplifyResultExpressions->setText(MainWindow::tr("Simplify Displayed Expressions"));
    m_controls->actions.settingsBehaviorHistorySizeLimit->setText(MainWindow::tr("History Size &Limit..."));
    m_controls->actions.settingsRadixCharComma->setText(MainWindow::tr("&Comma"));
    m_controls->actions.settingsRadixCharDefault->setText(MainWindow::tr("&System Default"));
    m_controls->actions.settingsRadixCharDot->setText(MainWindow::tr("&Dot"));
    m_controls->actions.settingsRadixCharBoth->setText(MainWindow::tr("Dot &And Comma"));
    m_controls->actions.settingsResultFormat0Digits->setText(MainWindow::tr("&0 Digits"));
    m_controls->actions.settingsResultFormat15Digits->setText(MainWindow::tr("&15 Digits"));
    m_controls->actions.settingsResultFormat2Digits->setText(MainWindow::tr("&2 Digits"));
    m_controls->actions.settingsResultFormat3Digits->setText(MainWindow::tr("&3 Digits"));
    m_controls->actions.settingsResultFormat50Digits->setText(MainWindow::tr("&50 Digits"));
    m_controls->actions.settingsResultFormat8Digits->setText(MainWindow::tr("&8 Digits"));
    m_controls->actions.settingsResultFormatCustomDigits->setText(MainWindow::tr("&Custom..."));
    m_controls->actions.settingsRemoveTrailingZeroes->setText(MainWindow::tr("Remove Trailing &Zeroes"));
    m_controls->actions.settingsAutoScaleUnitPrefixes->setText(
        MainWindow::tr("Automatically Scale SI &Prefixes"));
    m_controls->actions.settingsResultUnitsSi->setText(MainWindow::tr("&SI"));
    m_controls->actions.settingsResultUnitsTyped->setText(MainWindow::tr("As &Typed"));
    m_controls->actions.settingsResultUnitsBoth->setText(MainWindow::tr("As Typed &and SI"));
    m_controls->actions.settingsResultRoundingHalfAwayFromZero->setText(
        MainWindow::tr("Nearest, Half &Away (round)"));
    m_controls->actions.settingsResultRoundingHalfEven->setText(
        MainWindow::tr("Nearest, Half &Even (roundeven)"));
    m_controls->actions.settingsResultRoundingTowardZero->setText(MainWindow::tr("Toward &Zero (trunc)"));
    m_controls->actions.settingsResultRoundingTowardPositiveInfinity->setText(
        MainWindow::tr("Round Up (&ceil)"));
    m_controls->actions.settingsResultRoundingTowardNegativeInfinity->setText(
        MainWindow::tr("Round Down (&floor)"));
    m_controls->actions.settingsResultFormatAutoPrecision->setText(MainWindow::tr("&Automatic"));
    m_controls->actions.settingsResultFormatGeneral->setText(MainWindow::tr("&Automatic"));
    m_controls->actions.settingsResultFormatFixed->setText(MainWindow::tr("&Fixed-Point"));
    m_controls->actions.settingsResultFormatEngineering->setText(MainWindow::tr("&Engineering"));
    m_controls->actions.settingsResultFormatScientific->setText(MainWindow::tr("&Scientific"));
    m_controls->actions.settingsResultFormatRational->setText(MainWindow::tr("&Rational"));
    m_controls->actions.settingsResultFormatBinary->setText(MainWindow::tr("&Binary"));
    m_controls->actions.settingsResultFormatOctal->setText(MainWindow::tr("&Octal"));
    m_controls->actions.settingsResultFormatHexadecimal->setText(MainWindow::tr("&Hexadecimal"));
    m_controls->actions.settingsResultFormatSexagesimal->setText(MainWindow::tr("&Sexagesimal"));
    m_controls->actions.settingsUnitNegativeExponentSuperscript->setText(
        MainWindow::tr("&Exponential (m·s⁻¹)"));
    m_controls->actions.settingsUnitNegativeExponentFraction->setText(
        MainWindow::tr("&Fractional (m/s)"));
    m_controls->actions.settingsResultFormatCartesian->setText(MainWindow::tr("&Rectangular"));
    m_controls->actions.settingsResultFormatPolar->setText(MainWindow::tr("Exponential"));
    m_controls->actions.settingsResultFormatTrigonometric->setText(MainWindow::tr("Trigonometric"));
    m_controls->actions.settingsResultFormatCis->setText(QStringLiteral("Cis"));
    m_controls->actions.settingsResultFormatPolarAngle->setText(MainWindow::tr("Phasor"));
    m_controls->actions.settingsImaginaryUnitI->setText(QStringLiteral("&i"));
    m_controls->actions.settingsImaginaryUnitJ->setText(QStringLiteral("&j"));
    m_controls->actions.settingsDisplayFont->setText(MainWindow::tr("&Font..."));
    m_controls->actions.settingsResetAll->setText(MainWindow::tr("Reset All Settings..."));
    m_controls->actions.settingsDialog->setText(MainWindow::tr("&Settings..."));
    m_controls->actions.settingsKeyBindings->setText(MainWindow::tr("&Keyboard Shortcuts..."));
    m_controls->actions.settingsCustomKeypad->setText(MainWindow::tr("Edit &Custom Keypad..."));
    m_controls->actions.settingsDisplayZoomIn->setText(MainWindow::tr("Zoom &In"));
    m_controls->actions.settingsDisplayZoomOut->setText(MainWindow::tr("Zoom &Out"));
    m_controls->actions.navigationNextTab->setText(MainWindow::tr("Next Session Tab or Pane"));
    m_controls->actions.navigationPreviousTab->setText(MainWindow::tr("Previous Session Tab or Pane"));
    m_controls->actions.navigationNextFocus->setText(MainWindow::tr("Focus Next Control"));
    m_controls->actions.navigationPreviousFocus->setText(MainWindow::tr("Focus Previous Control"));
    m_controls->actions.settingsDisplayColorSchemeCustom->setText(MainWindow::tr("&Theme..."));
    m_controls->actions.settingsAppearancePresetClassic->setText(MainWindow::tr("&Classic"));
    m_controls->actions.settingsAppearancePresetClassic->setStatusTip(
        MainWindow::tr("Use an appearance similar to SpeedCrunch 0.12"));
    m_controls->actions.settingsAppearancePresetModern->setText(MainWindow::tr("&Modern"));
    m_controls->actions.settingsAppearancePresetModern->setStatusTip(
        MainWindow::tr("Use the SpeedCrunch theme in all parts of the window"));
    m_controls->actions.settingsAppearancePresetHybrid->setText(MainWindow::tr("&Hybrid"));
    m_controls->actions.settingsAppearancePresetHybrid->setStatusTip(
        MainWindow::tr("Use the Classic appearance with SpeedCrunch-themed docks"));
    m_controls->actions.settingsAppearancePresetCustom->setText(MainWindow::tr("C&ustom"));
    m_controls->actions.settingsSystemColorModeFollowSystem->setText(MainWindow::tr("&Follow System"));
    m_controls->actions.settingsSystemColorModeLight->setText(MainWindow::tr("&Light"));
    m_controls->actions.settingsSystemColorModeDark->setText(MainWindow::tr("&Dark"));
    m_controls->actions.settingsMenuAppearanceSystem->setText(MainWindow::tr("&System"));
    m_controls->actions.settingsMenuAppearanceSpeedCrunch->setText(MainWindow::tr("SpeedCrunch &Theme"));
    m_controls->actions.settingsDockAppearanceSystem->setText(MainWindow::tr("&System"));
    m_controls->actions.settingsDockAppearanceSpeedCrunch->setText(MainWindow::tr("SpeedCrunch &Theme"));
    m_controls->actions.settingsStatusBarAppearanceSystem->setText(MainWindow::tr("&System"));
    m_controls->actions.settingsStatusBarAppearanceSpeedCrunch->setText(MainWindow::tr("SpeedCrunch &Theme"));
    m_controls->actions.settingsToolTipAppearanceSystem->setText(MainWindow::tr("&System"));
    m_controls->actions.settingsToolTipAppearanceSpeedCrunch->setText(MainWindow::tr("SpeedCrunch &Theme"));
    m_controls->actions.settingsManualAppearanceSystem->setText(MainWindow::tr("&System"));
    m_controls->actions.settingsManualAppearanceSpeedCrunch->setText(MainWindow::tr("SpeedCrunch &Theme"));
    m_controls->actions.settingsKeypadAppearanceClassic->setText(MainWindow::tr("&Classic"));
    m_controls->actions.settingsKeypadAppearanceModern->setText(MainWindow::tr("&Modern"));
    m_controls->actions.settingsEditorDisplayClassic->setText(MainWindow::tr("&Classic"));
    m_controls->actions.settingsEditorDisplayModern->setText(MainWindow::tr("&Modern"));
    m_controls->actions.settingsLanguage->setText(MainWindow::tr("&Language..."));

    m_controls->actions.helpManual->setText(MainWindow::tr("User &Manual"));
    m_controls->actions.helpFaq->setText(MainWindow::tr("FA&Q"));
    m_controls->actions.contextHelp->setText(MainWindow::tr("Context Help"));
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    m_controls->actions.helpUpdates->setText(MainWindow::tr("Check for &Updates"));
#endif
    m_controls->actions.helpFeedback->setText(MainWindow::tr("Issues and &Feedback"));
    m_controls->actions.helpCommunity->setText(MainWindow::tr("Community"));
    m_controls->actions.helpSource->setText(MainWindow::tr("Source Code"));
    m_controls->actions.helpDonate->setText(MainWindow::tr("&Donate"));
    m_controls->actions.helpAbout->setText(MainWindow::tr("&About SpeedCrunch"));
    m_controls->actions.helpDiagnostics->setText(MainWindow::tr("App Diag&nostics"));
}

void MainWindow::updateColorSchemeActionState()
{
    const auto schemes = m_controls->actions.settingsDisplayColorSchemes;
    bool colorSchemeMatched = false;
    for (auto& action : schemes) {
        const bool matches = m_settings->colorScheme == action->data().toString();
        action->setChecked(matches);
        colorSchemeMatched = colorSchemeMatched || matches;
    }
    m_controls->actions.settingsDisplayColorSchemeCustom->setChecked(!colorSchemeMatched
                                                           && m_settings->colorScheme == QLatin1String("Custom"));
}

void MainWindow::updateAppearancePresetActions()
{
    // Classic and Hybrid differ in the docks and the user manual.
    const bool classicExceptDocks = m_settings->menuAppearance == Settings::MenuAppearanceSystem
        && m_settings->statusBarAppearance == Settings::StatusBarAppearanceSystem
        && m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem
        && m_settings->keypadAppearance == Settings::KeypadAppearanceClassic
        && m_settings->editorDisplayStyle == Settings::EditorDisplayClassic;
    const bool modernExceptDocks = m_settings->menuAppearance == Settings::MenuAppearanceSpeedCrunch
        && m_settings->statusBarAppearance == Settings::StatusBarAppearanceSpeedCrunch
        && m_settings->toolTipAppearance == Settings::ToolTipAppearanceSpeedCrunch
        && m_settings->keypadAppearance == Settings::KeypadAppearanceModern
        && m_settings->editorDisplayStyle == Settings::EditorDisplayModern;
    const bool systemDocks = m_settings->dockAppearance == Settings::DockAppearanceSystem;
    const bool systemManual = m_settings->manualAppearance == Settings::ManualAppearanceSystem;
    const bool classic = classicExceptDocks && systemDocks && systemManual;
    const bool modern = modernExceptDocks && !systemDocks && !systemManual;
    const bool hybrid = classicExceptDocks && !systemDocks && !systemManual;
    m_controls->actions.settingsAppearancePresetClassic->setChecked(classic);
    m_controls->actions.settingsAppearancePresetModern->setChecked(modern);
    m_controls->actions.settingsAppearancePresetHybrid->setChecked(hybrid);
    m_controls->actions.settingsAppearancePresetCustom->setChecked(!classic && !modern && !hybrid);
}

void MainWindow::updateKeypadDisabledActionText()
{
    if (m_controls->actions.viewKeypadDisabled->isChecked())
        m_controls->actions.viewKeypadDisabled->setText(MainWindow::tr("&Disabled"));
    else
        m_controls->actions.viewKeypadDisabled->setText(MainWindow::tr("&Disable"));
}

void MainWindow::updateKeypadModeActionState()
{
    const QSignalBlocker keypadBlocker(m_controls->actionGroups.keypad);
    switch (m_keypadMode) {
    case Settings::KeypadModeBasicWide:
        m_controls->actions.viewKeypadBasicWide->setChecked(true);
        break;
    case Settings::KeypadModeScientificWide:
        m_controls->actions.viewKeypadScientificWide->setChecked(true);
        break;
    case Settings::KeypadModeScientificNarrow:
        m_controls->actions.viewKeypadScientificNarrow->setChecked(true);
        break;
    case Settings::KeypadModeCustom:
        m_controls->actions.viewKeypadCustom->setChecked(true);
        break;
    case Settings::KeypadModeDisabled:
    default:
        m_controls->actions.viewKeypadDisabled->setChecked(true);
        break;
    }
}

void MainWindow::connectMenuActions()
{
    connect(m_controls->actionGroups.menuAppearance, &QActionGroup::triggered,
            this, &MainWindow::setMenuAppearance);
    connect(m_controls->actions.settingsAppearancePresetClassic, &QAction::triggered,
            this, [this]() { setAppearancePreset(AppearancePreset::Classic); });
    connect(m_controls->actions.settingsAppearancePresetModern, &QAction::triggered,
            this, [this]() { setAppearancePreset(AppearancePreset::Modern); });
    connect(m_controls->actions.settingsAppearancePresetHybrid, &QAction::triggered,
            this, [this]() { setAppearancePreset(AppearancePreset::Hybrid); });
    connect(m_controls->actionGroups.systemColorMode, &QActionGroup::triggered,
            this, &MainWindow::setSystemColorMode);
    connect(m_controls->actionGroups.dockAppearance, &QActionGroup::triggered,
            this, &MainWindow::setDockAppearance);
    connect(m_controls->actionGroups.statusBarAppearance, &QActionGroup::triggered,
            this, &MainWindow::setStatusBarAppearance);
    connect(m_controls->actionGroups.toolTipAppearance, &QActionGroup::triggered,
            this, &MainWindow::setToolTipAppearance);
    connect(m_controls->actionGroups.manualAppearance, &QActionGroup::triggered,
            this, &MainWindow::setManualAppearance);
    connect(m_controls->actionGroups.keypadAppearance, &QActionGroup::triggered,
            this, &MainWindow::setKeypadAppearance);
    connect(m_controls->actionGroups.editorDisplayStyle, &QActionGroup::triggered,
            this, &MainWindow::setEditorDisplayStyle);
    connect(this, &MainWindow::syntaxHighlightingChanged, this, &MainWindow::refreshPaneThemes);

    connect(m_controls->actions.sessionExportJson, SIGNAL(triggered()), SLOT(exportJson()));
    connect(m_controls->actions.sessionExportHtml, SIGNAL(triggered()), SLOT(exportHtml()));
    connect(m_controls->actions.sessionExportMathMlPrint, &QAction::triggered, this, [this]() {
        MainWindow* window = activeMainWindowForMenuAction(this);
        window->exportMathMl(window->m_workspace->activeDisplay, false);
    });
    connect(m_controls->actions.sessionExportMathMlTheme, &QAction::triggered, this, [this]() {
        MainWindow* window = activeMainWindowForMenuAction(this);
        window->exportMathMl(window->m_workspace->activeDisplay, true);
    });
    connect(m_controls->actions.sessionExportLatex, &QAction::triggered, this, [this]() {
        activeMainWindowForMenuAction(this)->exportLatex();
    });
    connect(m_controls->actions.sessionExportPdf, &QAction::triggered, this, [this]() {
        activeMainWindowForMenuAction(this)->exportPdf();
    });
    connect(m_controls->actions.sessionExportPlainText, SIGNAL(triggered()), SLOT(exportPlainText()));
    connect(m_controls->actions.sessionImport, SIGNAL(triggered()), SLOT(showSessionImportDialog()));
    connect(m_controls->actions.sessionImportUserDefinitions, &QAction::triggered,
            this, &MainWindow::showUserDefinitionsImportDialog);
    connect(m_controls->actions.sessionNewTab, &QAction::triggered, this, &MainWindow::queueNewTabFromMenu);
    connect(m_controls->actions.sessionNewWindow, SIGNAL(triggered()), SLOT(showNewSessionWindow()));
    connect(m_controls->actions.sessionNewPrivate, &QAction::triggered, this, [this]() {
        activeMainWindowForMenuAction(this)->showNewPrivateSession();
    });
    connect(m_controls->actions.sessionConvertPrivacy, &QAction::triggered, this, [this]() {
        activeMainWindowForMenuAction(this)->convertSessionPrivacy();
    });
    const auto connectWindowAction = [this](QAction* action, void (MainWindow::*operation)()) {
        connect(action, &QAction::triggered, this, [this, operation]() {
            (activeMainWindowForMenuAction(this)->*operation)();
        });
    };
    connectWindowAction(m_controls->actions.sessionOpen, &MainWindow::showOpenSessionDialog);
    connectWindowAction(m_controls->actions.sessionRename, &MainWindow::showRenameSessionDialog);
    connectWindowAction(m_controls->actions.sessionClone, &MainWindow::showDuplicateSessionDialog);
    connectWindowAction(m_controls->actions.sessionClear, &MainWindow::clearHistory);
    connectWindowAction(m_controls->actions.sessionClose, &MainWindow::closeCurrentSession);
    connect(m_controls->actions.sessionReopen, &QAction::triggered, this, [this]() {
        MainWindow* target = activeMainWindowForMenuAction(this);
        QTimer::singleShot(0, target, &MainWindow::restoreClosedSessionTab);
    });
    connect(m_controls->actions.sessionOpenSessionsFolder, SIGNAL(triggered()), SLOT(openSessionsFolder()));
    connect(m_controls->actions.sessionQuit, &QAction::triggered, qApp, &QCoreApplication::quit);

    connectWindowAction(m_controls->actions.editClearExpression, &MainWindow::clearEditorAndBitfield);
    connectWindowAction(m_controls->actions.editClearHistory, &MainWindow::clearSession);
    connectWindowAction(m_controls->actions.editCopyLastResult, &MainWindow::copyResultToClipboard);
    connectWindowAction(m_controls->actions.editCopy, &MainWindow::copy);
    connectWindowAction(m_controls->actions.editSelectExpression, &MainWindow::selectEditorExpression);
    connectWindowAction(m_controls->actions.editWrapSelection, &MainWindow::wrapSelection);
    const auto connectEditorAction = [this](QAction* action, void (QPlainTextEdit::*operation)()) {
        connect(action, &QAction::triggered, this, [this, operation]() {
            MainWindow* target = activeMainWindowForMenuAction(this);
            if (target->m_workspace->activeEditor != nullptr)
                (target->m_workspace->activeEditor->*operation)();
            target->syncEditMenuActionState();
        });
    };
    connectEditorAction(m_controls->actions.editUndo, &QPlainTextEdit::undo);
    connectEditorAction(m_controls->actions.editRedo, &QPlainTextEdit::redo);
    connectEditorAction(m_controls->actions.editCut, &QPlainTextEdit::cut);
    connectEditorAction(m_controls->actions.editPaste, &QPlainTextEdit::paste);
    connectWindowAction(m_controls->actions.viewSplitLeft, &MainWindow::splitActivePaneLeft);
    connectWindowAction(m_controls->actions.viewSplitRight, &MainWindow::splitActivePaneRight);
    connectWindowAction(m_controls->actions.viewSplitUp, &MainWindow::splitActivePaneUp);
    connectWindowAction(m_controls->actions.viewSplitDown, &MainWindow::splitActivePaneDown);
    connectWindowAction(m_controls->actions.viewClosePane, &MainWindow::closeCurrentPane);
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::syncEditMenuActionState);

    connect(m_controls->actions.viewFullScreenMode, &QAction::triggered, this, [this](bool enabled) {
        MainWindow* targetWindow = activeMainWindowForMenuAction(this);
        targetWindow->setFullScreenEnabled(enabled);
        targetWindow->syncViewMenuActionState();
    });
    // Showing a panel can make the window larger, and the window system can
    // then send the old size, so keep the new size for a short time.
    const auto connectViewToggleToActiveWindow =
        [this](QAction* action, auto apply) {
            connect(action, &QAction::triggered, this, [this, apply](bool checked) {
                MainWindow* targetWindow = activeMainWindowForMenuAction(this);
                targetWindow->m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
                apply(targetWindow, checked);
                targetWindow->syncViewMenuActionState();
            });
        };
    connect(m_controls->actionGroups.keypad, &QActionGroup::triggered, this,
            [this](QAction* action) {
                MainWindow* targetWindow = activeMainWindowForMenuAction(this);
                targetWindow->m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
                targetWindow->setKeypadMode(action);
                targetWindow->syncViewMenuActionState();
            });
    connect(m_controls->actions.viewKeypadDisabled, &QAction::toggled,
            this, [this](bool) {
                updateKeypadDisabledActionText();
            });
    connect(m_controls->actionGroups.keypadZoom, &QActionGroup::triggered, this,
            [this](QAction* action) {
                MainWindow* targetWindow = activeMainWindowForMenuAction(this);
                targetWindow->m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
                targetWindow->setKeypadZoom(action);
                targetWindow->syncViewMenuActionState();
            });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewStatusBar,
        [](MainWindow* window, bool visible) { window->setStatusBarVisible(visible); });
#if !defined(Q_OS_MACOS)
    connectViewToggleToActiveWindow(
        m_controls->actions.viewMenuBar,
        [](MainWindow* window, bool visible) { window->setMenuBarVisible(visible); });
#endif
    connectViewToggleToActiveWindow(
        m_controls->actions.viewBitfield,
        [](MainWindow* window, bool visible) {
            window->setBitfieldVisible(visible);
            if (visible)
                window->shrinkLoneEdgeDockToMinimumHeight(window->m_dockLayout->docks.bitField);
        });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewConstants,
        [](MainWindow* window, bool visible) {
            window->setConstantsDockVisible(visible);
            if (visible)
                window->fitLoneSideDockToColumns(window->m_dockLayout->docks.constants);
        });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewFunctions,
        [](MainWindow* window, bool visible) {
            window->setFunctionsDockVisible(visible);
            if (visible)
                window->fitLoneSideDockToColumns(window->m_dockLayout->docks.functions);
        });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewUnits,
        [](MainWindow* window, bool visible) {
            window->setUnitsDockVisible(visible);
            if (visible)
                window->fitLoneSideDockToColumns(window->m_dockLayout->docks.units);
        });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewHistory,
        [](MainWindow* window, bool visible) { window->setHistoryDockVisible(visible); });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewFormulaBook,
        [](MainWindow* window, bool visible) {
            window->setFormulaBookDockVisible(visible);
            if (visible)
                window->fitLoneSideDockToColumns(window->m_dockLayout->docks.book);
        });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewExpressionPreview,
        [](MainWindow* window, bool visible) { window->setExpressionPreviewDockVisible(visible); });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewPlots,
        [](MainWindow* window, bool visible) { window->setPlotsDockVisible(visible); });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewVariables,
        [](MainWindow* window, bool visible) { window->setVariablesDockVisible(visible); });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewUserFunctions,
        [](MainWindow* window, bool visible) { window->setUserFunctionsDockVisible(visible); });
    connectViewToggleToActiveWindow(
        m_controls->actions.viewUserUnits,
        [](MainWindow* window, bool visible) { window->setUserUnitsDockVisible(visible); });
    connect(m_controls->menus.view, &QMenu::aboutToShow, this, [this]() {
        activeMainWindowForMenuAction(this)->syncViewMenuActionState();
    });

    const auto connectToActiveWindow =
        [this](QAction* action, void (MainWindow::*handler)()) {
            connect(action, &QAction::triggered, this, [this, handler]() {
                MainWindow* targetWindow = activeMainWindowForMenuAction(this);
                (targetWindow->*handler)();
            });
        };
    connectToActiveWindow(m_controls->actions.settingsAngleUnitDegree, &MainWindow::setAngleModeDegree);
    connectToActiveWindow(m_controls->actions.settingsAngleUnitRadian, &MainWindow::setAngleModeRadian);
    connectToActiveWindow(m_controls->actions.settingsAngleUnitGradian, &MainWindow::setAngleModeGradian);
    connectToActiveWindow(m_controls->actions.settingsAngleUnitTurn, &MainWindow::setAngleModeTurn);
    connectToActiveWindow(m_controls->actions.settingsAngleUnitRevolution, &MainWindow::setAngleModeRevolution);

    if (!isWaylandPlatform())
        connect(m_controls->actions.settingsBehaviorAlwaysOnTop, SIGNAL(toggled(bool)), SLOT(setAlwaysOnTopEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletion, SIGNAL(toggled(bool)), SLOT(setAutoCompletionEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter, &QAction::toggled,
            this, &MainWindow::setAutoCompletionAcceptWithEnterEnabled);
    connect(m_controls->actions.settingsBehaviorAutoCompletionBuiltInFunctions, SIGNAL(toggled(bool)), SLOT(setAutoCompletionBuiltInFunctionsEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletionBuiltInVariables, SIGNAL(toggled(bool)), SLOT(setAutoCompletionBuiltInVariablesEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletionLongFormUnits, SIGNAL(toggled(bool)), SLOT(setAutoCompletionLongFormUnitsEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletionUserFunctions, SIGNAL(toggled(bool)), SLOT(setAutoCompletionUserFunctionsEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoCompletionUserVariables, SIGNAL(toggled(bool)), SLOT(setAutoCompletionUserVariablesEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorAutoAns, SIGNAL(toggled(bool)), SLOT(setAutoAnsEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorPartialResults, SIGNAL(toggled(bool)), SLOT(setAutoCalcEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorHistorySizeLimit, SIGNAL(triggered()), SLOT(setHistorySizeLimit()));
    connect(m_controls->actions.settingsBehaviorSaveWindowPositionOnExit, SIGNAL(toggled(bool)), SLOT(setWindowPositionSaveEnabled(bool)));
    connect(m_controls->actions.settingsOpenPrivateTabOnStartup, &QAction::toggled,
            this, &MainWindow::setOpenPrivateTabOnStartupEnabled);
    connect(m_controls->actionGroups.subsequentLaunch, &QActionGroup::triggered,
            this, &MainWindow::setSubsequentLaunchAction);
    connect(m_controls->actions.settingsBehaviorSyntaxHighlighting, SIGNAL(toggled(bool)), SLOT(setSyntaxHighlightingEnabled(bool)));
    connect(m_controls->actions.settingsEditingInputDigitGrouping, &QAction::toggled,
            this, &MainWindow::setInputDigitGroupingEnabled);
    connect(m_controls->actions.settingsEditingAutomaticInputAdjustments, &QAction::toggled,
            this, &MainWindow::setAutomaticInputAdjustmentsEnabled);
    connect(m_controls->actions.settingsEditingCursorBlinking, &QAction::toggled,
            this, &MainWindow::setCursorBlinkingEnabled);
    connect(m_controls->actions.settingsEditingEscapeClearsEditor, &QAction::toggled,
            this, &MainWindow::setEscapeClearsEditorEnabled);
    connect(m_controls->actions.settingsBehaviorHoverHighlightResults, SIGNAL(toggled(bool)), SLOT(setHoverHighlightResultsEnabled(bool)));
    connect(m_controls->actions.settingsDisplayAlignResultsToBottom, &QAction::toggled,
            this, &MainWindow::setAlignResultsToBottomEnabled);
    connect(m_controls->actions.settingsDisplayInlineResults, &QAction::toggled,
            this, &MainWindow::setInlineResultsEnabled);
    connect(m_controls->actions.settingsDisplayCommentsAbove, &QAction::toggled,
            this, &MainWindow::setCommentsAboveEnabled);
    connect(m_controls->actionGroups.digitGrouping, SIGNAL(triggered(QAction*)), SLOT(setDigitGrouping(QAction*)));
    connect(m_controls->actions.settingsBehaviorDigitGroupingIntegerPartOnly, SIGNAL(toggled(bool)), SLOT(setDigitGroupingIntegerPartOnlyEnabled(bool)));
    connect(m_controls->actions.settingsBehaviorLeaveLastExpression, SIGNAL(toggled(bool)), SLOT(setLeaveLastExpressionEnabled(bool)));
    connect(m_controls->actionGroups.upDownArrowBehavior, SIGNAL(triggered(QAction*)), SLOT(setUpDownArrowBehavior(QAction*)));
    connect(m_controls->actions.settingsBehaviorAutoResultToClipboard, SIGNAL(toggled(bool)), SLOT(setAutoResultToClipboardEnabled(bool)));
    connect(m_controls->actions.settingsSkipClearSessionConfirmation, &QAction::toggled,
            this, &MainWindow::setSkipClearSessionConfirmationEnabled);
    connect(m_controls->actions.settingsBehaviorSimplifyResultExpressions, SIGNAL(toggled(bool)), SLOT(setSimplifyResultExpressionsEnabled(bool)));
    connect(m_controls->actions.settingsRadixCharComma, SIGNAL(triggered()), SLOT(setRadixCharacterComma()));
    connect(m_controls->actions.settingsRadixCharDefault, SIGNAL(triggered()), SLOT(setRadixCharacterAutomatic()));
    connect(m_controls->actions.settingsRadixCharDot, SIGNAL(triggered()), SLOT(setRadixCharacterDot()));
    connect(m_controls->actions.settingsRadixCharBoth, SIGNAL(triggered()), SLOT(setRadixCharacterBoth()));

    connect(m_controls->actions.settingsResultFormat0Digits, &QAction::triggered, this, [this]() {
        activeMainWindowForMenuAction(this)->setResultPrecision(0);
    });
    connectToActiveWindow(m_controls->actions.settingsResultFormat15Digits, &MainWindow::setResultPrecision15Digits);
    connectToActiveWindow(m_controls->actions.settingsResultFormat2Digits, &MainWindow::setResultPrecision2Digits);
    connectToActiveWindow(m_controls->actions.settingsResultFormat3Digits, &MainWindow::setResultPrecision3Digits);
    connectToActiveWindow(m_controls->actions.settingsResultFormat50Digits, &MainWindow::setResultPrecision50Digits);
    connectToActiveWindow(m_controls->actions.settingsResultFormat8Digits, &MainWindow::setResultPrecision8Digits);
    connectToActiveWindow(m_controls->actions.settingsResultFormatCustomDigits, &MainWindow::setResultPrecisionCustom);
    connectToActiveWindow(m_controls->actions.settingsResultFormatAutoPrecision, &MainWindow::setResultPrecisionAutomatic);
    connectToActiveWindow(m_controls->actions.settingsResultFormatBinary, &MainWindow::setResultFormatBinary);
    connect(m_controls->actions.settingsResultFormatCartesian, SIGNAL(triggered()), SLOT(setResultFormatCartesian()));
    connectToActiveWindow(m_controls->actions.settingsResultFormatEngineering, &MainWindow::setResultFormatEngineering);
    connectToActiveWindow(m_controls->actions.settingsResultFormatFixed, &MainWindow::setResultFormatFixed);
    connectToActiveWindow(m_controls->actions.settingsResultFormatGeneral, &MainWindow::setResultFormatGeneral);
    connectToActiveWindow(m_controls->actions.settingsResultFormatHexadecimal, &MainWindow::setResultFormatHexadecimal);
    connect(m_controls->actions.settingsImaginaryUnitI, SIGNAL(triggered()), SLOT(setImaginaryUnitI()));
    connect(m_controls->actions.settingsImaginaryUnitJ, SIGNAL(triggered()), SLOT(setImaginaryUnitJ()));
    connectToActiveWindow(m_controls->actions.settingsResultFormatOctal, &MainWindow::setResultFormatOctal);
    connect(m_controls->actions.settingsResultFormatPolar, SIGNAL(triggered()), SLOT(setResultFormatPolar()));
    connect(m_controls->actions.settingsResultFormatTrigonometric, SIGNAL(triggered()), SLOT(setResultFormatTrigonometric()));
    connect(m_controls->actions.settingsResultFormatCis, SIGNAL(triggered()), SLOT(setResultFormatCis()));
    connect(m_controls->actions.settingsResultFormatPolarAngle, SIGNAL(triggered()), SLOT(setResultFormatPolarAngle()));
    connectToActiveWindow(m_controls->actions.settingsResultFormatRational, &MainWindow::setResultFormatRational);
    connectToActiveWindow(m_controls->actions.settingsResultFormatSexagesimal, &MainWindow::setResultFormatSexagesimal);
    connectToActiveWindow(m_controls->actions.settingsResultFormatScientific, &MainWindow::setResultFormatScientific);
    connect(m_controls->actionGroups.unitNegativeExponentStyle, SIGNAL(triggered(QAction*)),
            SLOT(setUnitNegativeExponentStyle(QAction*)));
    connect(m_controls->actionGroups.resultRoundingMode, SIGNAL(triggered(QAction*)),
            SLOT(setResultRoundingMode(QAction*)));
    connect(m_controls->actions.settingsRemoveTrailingZeroes, &QAction::toggled,
            this, &MainWindow::setRemoveTrailingZeroesEnabled);
    connect(m_controls->actions.settingsAutoScaleUnitPrefixes, &QAction::toggled,
            this, &MainWindow::setAutoScaleUnitPrefixesEnabled);
    connect(m_controls->actionGroups.resultUnits, &QActionGroup::triggered,
            this, &MainWindow::setResultUnits);

    connect(m_controls->actions.settingsLanguage, SIGNAL(triggered()), SLOT(showLanguageChooserDialog()));
    connectToActiveWindow(m_controls->actions.settingsResetAll, &MainWindow::resetAllSettings);
    connectToActiveWindow(m_controls->actions.settingsDialog, &MainWindow::showSettingsDialog);
    connectToActiveWindow(m_controls->actions.settingsKeyBindings, &MainWindow::showKeyBindingsDialog);
    connectToActiveWindow(m_controls->actions.settingsCustomKeypad, &MainWindow::editCustomKeypad);
    connectToActiveWindow(m_controls->actions.settingsDisplayZoomIn, &MainWindow::increaseDisplayFontPointSize);
    connectToActiveWindow(m_controls->actions.settingsDisplayZoomOut, &MainWindow::decreaseDisplayFontPointSize);

    connect(m_controls->actions.helpManual, SIGNAL(triggered()), SLOT(showManualWindow()));
    connect(m_controls->actions.helpFaq, &QAction::triggered, this, [this]() {
        openManualPage(ManualServer::instance()->faqPage());
    });
    connect(m_controls->actions.contextHelp, SIGNAL(triggered()), SLOT(showContextHelp()));
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    connect(m_controls->actions.helpUpdates, SIGNAL(triggered()), SLOT(checkForUpdates()));
#endif
    connect(m_controls->actions.helpFeedback, SIGNAL(triggered()), SLOT(openFeedbackURL()));
    connect(m_controls->actions.helpCommunity, SIGNAL(triggered()), SLOT(openCommunityURL()));
    connect(m_controls->actions.helpSource, SIGNAL(triggered()), SLOT(openSourceURL()));
    connect(m_controls->actions.helpDonate, SIGNAL(triggered()), SLOT(openDonateURL()));
    connect(m_controls->actions.helpAbout, SIGNAL(triggered()), SLOT(showAboutDialog()));
    connect(m_controls->actions.helpDiagnostics, &QAction::triggered, this, &MainWindow::showDiagnosticsDialog);
}
