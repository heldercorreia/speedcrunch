// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOWCONTROLS_H
#define GUI_MAINWINDOWCONTROLS_H

#include <QMap>
#include <QString>
#include <QVector>

class MainWindow;
class QAction;
class QActionGroup;
class QEvent;
class QObject;
class QLabel;
class QMenu;
class QPushButton;
class QStatusBar;
class QWidget;

namespace ThemeAppearance {
struct GeneratedThemeSurfaces;
}

class MainWindowControls {
public:
    explicit MainWindowControls(MainWindow& window) : m_window(window) {}

    bool filterConfiguredShortcut(QObject* o, QEvent* e);
    bool filterStatusControl(QObject* o, QEvent* e);

    void createActions();
    void createActionGroups();
    void setMenusText();
    static void applyStatusBarAppearance(QStatusBar* bar,
                                         const ThemeAppearance::GeneratedThemeSurfaces& surfaces);

    // Qt parents keep the controls in this window's shortcut and menu scopes.
    QMap<QString, QAction*> keyBindingActions;

    struct {
        QAction* sessionOpen;
        QAction* sessionRename;
        QAction* sessionClone;
        QAction* sessionClear;
        QAction* sessionClose;
        QAction* sessionReopen;
        QAction* sessionNewTab;
        QAction* sessionNewPrivate;
        QAction* sessionConvertPrivacy;
        QAction* sessionNewWindow;
        QAction* sessionOpenSessionsFolder;
        QAction* sessionImport;
        QAction* sessionImportUserDefinitions;
        QAction* sessionExportJson;
        QAction* sessionExportHtml;
        QAction* sessionExportMathMlPrint;
        QAction* sessionExportMathMlTheme;
        QAction* sessionExportLatex;
        QAction* sessionExportPdf;
        QAction* sessionExportPlainText;
        QAction* sessionQuit;
        QAction* editUndo;
        QAction* editRedo;
        QAction* editCut;
        QAction* editCopy;
        QAction* editCopyLastResult;
        QAction* editPaste;
        QAction* editSelectExpression;
        QAction* editInsertFunction;
        QAction* editInsertVariable;
        QAction* editDeleteVariable;
        QAction* editInsertUserFunction;
        QAction* editDeleteUserFunction;
        QAction* editClearExpression;
        QAction* editClearHistory;
        QAction* editWrapSelection;
        QAction* viewKeypadDisabled;
        QAction* viewKeypadBasicWide;
        QAction* viewKeypadScientificWide;
        QAction* viewKeypadScientificNarrow;
        QAction* viewKeypadCustom;
        QAction* viewKeypadZoom50;
        QAction* viewKeypadZoom75;
        QAction* viewKeypadZoom100;
        QAction* viewKeypadZoom150;
        QAction* viewKeypadZoom200;
        QAction* viewFormulaBook;
        QAction* viewExpressionPreview;
        QAction* viewPlots;
        QAction* viewConstants;
        QAction* viewFunctions;
        QAction* viewUnits;
        QAction* viewVariables;
        QAction* viewUserFunctions;
        QAction* viewUserUnits;
        QAction* viewHistory;
        QAction* viewStatusBar;
        QAction* viewMenuBar;
        QAction* viewFullScreenMode;
        QAction* viewBitfield;
        QAction* viewSplitLeft;
        QAction* viewSplitRight;
        QAction* viewSplitUp;
        QAction* viewSplitDown;
        QAction* viewClosePane;
        QAction* settingsResultFormatGeneral;
        QAction* settingsResultFormatFixed;
        QAction* settingsResultFormatEngineering;
        QAction* settingsResultFormatScientific;
        QAction* settingsResultFormatRational;
        QAction* settingsResultFormatAutoPrecision;
        QAction* settingsResultFormat0Digits;
        QAction* settingsResultFormat2Digits;
        QAction* settingsResultFormat3Digits;
        QAction* settingsResultFormat8Digits;
        QAction* settingsResultFormat15Digits;
        QAction* settingsResultFormat50Digits;
        QAction* settingsResultFormatCustomDigits;
        QAction* settingsResultRoundingHalfAwayFromZero;
        QAction* settingsRemoveTrailingZeroes;
        QAction* settingsAutoScaleUnitPrefixes;
        QAction* settingsResultUnitsSi;
        QAction* settingsResultUnitsTyped;
        QAction* settingsResultUnitsBoth;
        QAction* settingsResultRoundingHalfEven;
        QAction* settingsResultRoundingTowardZero;
        QAction* settingsResultRoundingTowardPositiveInfinity;
        QAction* settingsResultRoundingTowardNegativeInfinity;
        QAction* settingsResultFormatBinary;
        QAction* settingsResultFormatOctal;
        QAction* settingsResultFormatCartesian;
        QAction* settingsResultFormatPolar;
        QAction* settingsResultFormatTrigonometric;
        QAction* settingsResultFormatCis;
        QAction* settingsResultFormatPolarAngle;
        QAction* settingsImaginaryUnitI;
        QAction* settingsImaginaryUnitJ;
        QAction* settingsResultFormatHexadecimal;
        QAction* settingsResultFormatSexagesimal;
        QAction* settingsUnitNegativeExponentSuperscript;
        QAction* settingsUnitNegativeExponentFraction;
        QAction* settingsAngleUnitRadian;
        QAction* settingsAngleUnitDegree;
        QAction* settingsAngleUnitGradian;
        QAction* settingsAngleUnitTurn;
        QAction* settingsAngleUnitRevolution;
        QAction* settingsBehaviorSaveWindowPositionOnExit;
        QAction* settingsBehaviorPartialResults;
        QAction* settingsBehaviorAutoCompletion;
        QAction* settingsBehaviorAutoCompletionAcceptWithEnter;
        QAction* settingsBehaviorAutoCompletionBuiltInFunctions;
        QAction* settingsBehaviorAutoCompletionBuiltInVariables;
        QAction* settingsBehaviorAutoCompletionLongFormUnits;
        QAction* settingsBehaviorAutoCompletionUserFunctions;
        QAction* settingsBehaviorAutoCompletionUserVariables;
        QAction* settingsBehaviorSyntaxHighlighting;
        QAction* settingsEditingInputDigitGrouping;
        QAction* settingsEditingAutomaticInputAdjustments;
        QAction* settingsEditingCursorBlinking;
        QAction* settingsEditingEscapeClearsEditor;
        QAction* settingsBehaviorHoverHighlightResults;
        QAction* settingsDisplayAlignResultsToBottom;
        QAction* settingsDisplayInlineResults;
        QAction* settingsDisplayCommentsAbove;
        QAction* settingsBehaviorDigitGroupingNone;
        QAction* settingsBehaviorDigitGroupingOneSpace;
        QAction* settingsBehaviorDigitGroupingTwoSpaces;
        QAction* settingsBehaviorDigitGroupingThreeSpaces;
        QAction* settingsBehaviorDigitGroupingIntegerPartOnly;
        QAction* settingsBehaviorAutoAns;
        QAction* settingsBehaviorLeaveLastExpression;
        QAction* settingsResetAll;
        QAction* settingsDialog;
        QAction* settingsKeyBindings;
        QAction* settingsCustomKeypad;
        QAction* settingsBehaviorUpDownArrowNever;
        QAction* settingsBehaviorUpDownArrowAlways;
        QAction* settingsBehaviorUpDownArrowSingleLineOnly;
        QAction* settingsBehaviorAlwaysOnTop;
        QAction* settingsOpenPrivateTabOnStartup;
        QAction* settingsLaunchActivate;
        QAction* settingsLaunchNewWindow;
        QAction* settingsLaunchNewTab;
        QAction* settingsBehaviorAutoResultToClipboard;
        QAction* settingsSkipClearSessionConfirmation;
        QAction* settingsBehaviorSimplifyResultExpressions;
        QAction* settingsBehaviorHistorySizeLimit;
        QAction* settingsRadixCharBoth;
        QAction* settingsDisplayZoomIn;
        QAction* settingsDisplayZoomOut;
        QAction* settingsDisplayFont;
        QAction* settingsDisplayColorSchemeCustom;
        QAction* settingsAppearancePresetClassic;
        QAction* settingsAppearancePresetModern;
        QAction* settingsAppearancePresetHybrid;
        QAction* settingsAppearancePresetCustom;
        QAction* settingsSystemColorModeFollowSystem;
        QAction* settingsSystemColorModeLight;
        QAction* settingsSystemColorModeDark;
        QAction* settingsMenuAppearanceSystem;
        QAction* settingsMenuAppearanceSpeedCrunch;
        QAction* settingsDockAppearanceSystem;
        QAction* settingsDockAppearanceSpeedCrunch;
        QAction* settingsStatusBarAppearanceSystem;
        QAction* settingsStatusBarAppearanceSpeedCrunch;
        QAction* settingsToolTipAppearanceSystem;
        QAction* settingsToolTipAppearanceSpeedCrunch;
        QAction* settingsManualAppearanceSystem;
        QAction* settingsManualAppearanceSpeedCrunch;
        QAction* settingsKeypadAppearanceClassic;
        QAction* settingsKeypadAppearanceModern;
        QAction* settingsEditorDisplayClassic;
        QAction* settingsEditorDisplayModern;
        QVector<QAction*> settingsDisplayColorSchemes;
        QAction* settingsRadixCharDefault;
        QAction* settingsRadixCharDot;
        QAction* settingsRadixCharComma;
        QAction* settingsLanguage;
        QAction* helpManual;
        QAction* helpFaq;
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
        QAction* helpUpdates;
#endif
        QAction* helpFeedback;
        QAction* helpCommunity;
        QAction* helpSource;
        QAction* helpDonate;
        QAction* helpAbout;
        QAction* helpDiagnostics;
        QAction* contextHelp;
        QAction* navigationNextTab;
        QAction* navigationPreviousTab;
        QAction* navigationNextFocus;
        QAction* navigationPreviousFocus;
    } actions{};

    struct {
        QActionGroup* angle;
        QActionGroup* colorScheme;
        QActionGroup* appearancePreset;
        QActionGroup* menuAppearance;
        QActionGroup* systemColorMode;
        QActionGroup* dockAppearance;
        QActionGroup* statusBarAppearance;
        QActionGroup* toolTipAppearance;
        QActionGroup* manualAppearance;
        QActionGroup* keypadAppearance;
        QActionGroup* editorDisplayStyle;
        QActionGroup* digits;
        QActionGroup* resultRoundingMode;
        QActionGroup* resultFormat;
        QActionGroup* complexFormat;
        QActionGroup* imaginaryUnit;
        QActionGroup* radixChar;
        QActionGroup* digitGrouping;
        QActionGroup* upDownArrowBehavior;
        QActionGroup* subsequentLaunch;
        QActionGroup* keypad;
        QActionGroup* keypadZoom;
        QActionGroup* unitNegativeExponentStyle;
        QActionGroup* resultUnits;
    } actionGroups{};

    struct {
        QMenu* angleUnit;
        QMenu* colorScheme;
        QMenu* decimal;
        QMenu* digitGrouping;
        QMenu* edit;
        QMenu* resultFormat;
        QMenu* inputFormat;
        QMenu* help;
        QMenu* precision;
        QMenu* radixChar;
        QMenu* session;
        QMenu* sessionExport;
        QMenu* sessionExportMathMl;
        QMenu* view;
        QMenu* split;
        QMenu* keypad;
        QMenu* keypadZoom;
    } menus{};

    struct {
        QWidget* angleUnitSection;
        QLabel* angleUnitLabel;
        QPushButton* angleUnit;
        QWidget* resultFormatSection;
        QLabel* resultFormatLabel;
        QPushButton* resultFormat;
        QLabel* resultPrecisionSeparator;
        QWidget* resultPrecisionSection;
        QLabel* resultPrecisionLabel;
        QPushButton* resultPrecision;
        QLabel* angleUnitSeparator;
        // Settings holds the active evaluator state; these values are the
        // independent, persistent selection owned by this window.
        char selectedAngleUnit = 'd';
        char selectedResultFormat = 'g';
        int selectedResultPrecision = -1;
    } status{};

private:
    QAction* createKeyBindingAction(const QString& id);

    MainWindow& m_window;
};

#endif
