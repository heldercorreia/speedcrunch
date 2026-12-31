// SPDX-FileCopyrightText: 2007-2010, 2012-2018, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_MAINWINDOW_H
#define GUI_MAINWINDOW_H

#include "core/settings/settings.h"
#include "gui/input/keypad.h"
#include "gui/input/keybindings.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QPair>
#include <QStringList>

#include <memory>

class AutoHideLabel;
class MainWindowControls;
class MainWindowDockLayout;
class MainWindowWorkspace;
class BitFieldWidget;
template <class Widget> class GenericDock;
class BookDock;
class ExpressionPreviewDock;
class Constants;
class ConstantsWidget;
class Editor;
class Evaluator;
class HistoryEntry;
struct HistoryReplayResult;
class UserFunction;
class FunctionRepo;
class FunctionsWidget;
class HistoryWidget;
class Quantity;
class SettingsDialog;
class ResultDisplay;
class Session;
class UserFunctionListWidget;
class UserUnitListWidget;
class UnitsWidget;
class Variable;
class VariableListWidget;
enum class AutoCalcMessageKind;
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
class VersionCheck;
#endif

class QAbstractItemView;
class QActionGroup;
class QDockWidget;
class QFrame;
class QHBoxLayout;
class QKeyEvent;
class QPlainTextEdit;
class QResizeEvent;
class QSplitter;
class QTabBar;
class QTextEdit;
class QTimer;
class QTranslator;
class QUrl;
class QVBoxLayout;

Q_MOC_INCLUDE("math/quantity.h")

class MainWindow : public QMainWindow {
    Q_OBJECT

    friend class MainWindowControls;
    friend class MainWindowDockLayout;
    friend class MainWindowWorkspace;

public:
    enum class AppearancePreset { Classic, Modern, Hybrid };

    static void initializeApplicationStyle();
    // A minimal window has the default size and shows no docks or keypad.
    enum class WindowLayout { RestoreSaved, Minimal };
    explicit MainWindow(bool restorePreviousSession = true, WindowLayout layout = WindowLayout::RestoreSaved);
    ~MainWindow();
    void showWhenReady();
    void persistSessionAndSettingsForShutdown();
    static MainWindow* primaryWindow();
    static MainWindow* subsequentLaunchWindow();
    static bool sessionRestoreInProgress();
    MainWindow* createNewSessionWindow(bool activate = true);
    void createNewSessionTab();

signals:
    void angleUnitChanged();
    void complexNumbersChanged();
    void colorSchemeChanged();
    void menuAppearanceChanged();
    void languageChanged();
    void radixCharacterChanged();
    void resultFormatChanged();
    void resultPrecisionChanged();
    void resultRoundingModeChanged();
    void syntaxHighlightingChanged();
    void historyChanged();
    void variablesChanged();
    void functionsChanged();
    void unitsChanged();

public slots:
    void setVisible(bool visible) override;
    void copy();

private slots:
    void clearEditor();
    void clearEditorAndBitfield();
    void showActiveEditorValueInBitfield();
    void clearHistory();
    void clearSession();
    void resetAllSettings();
    void showKeyBindingsDialog();
    void showSettingsDialog();
    void editCustomKeypad();
    void copyResultToClipboard();
    void decreaseDisplayFontPointSize();
    void decreaseOpacity();
    void deleteVariables();
    void deleteUserFunctions();
    void evaluateEditorExpression();
    void handleBulkEvaluationStarted();
    void handleBulkEvaluationFinished();
    void handleApplicationFocusChanged(QWidget* previous, QWidget* focused);
    void cancelHistoryEntryEdit();
    void exportJson();
    void exportHtml();
    void exportLatex();
    void exportPdf();
    void exportPlainText();
    void handleAutoCalcQuantityAvailable(const Quantity&);
    void handleCopyAvailable(bool copyAvailable);
    void handleBitsChanged(const QString&);
    void handleKeypadButtonPress(Keypad::Button);
    void handleEditorTextChange();
    void handleEditorEscapePressed();
    void showNewSessionDialog();
    void showNewPrivateSession();
    void convertSessionPrivacy();
    void showNewSessionWindow();
    void showOpenSessionDialog();
    void showDuplicateSessionDialog();
    void showRenameSessionDialog();
    void closeCurrentSession();
    void restoreClosedSessionTab();
    void restoreWindowGeometry(const QByteArray& geometry);
    void restoreWindowLayoutState(const QByteArray& state);
    void restoreWindowKeypadLayout(bool visible, int mode);
    void restoreWindowKeypadZoom(int zoomPercent);
    void restoreWindowUiState(const QJsonObject& window, bool restoreLayout = true);
    void showRestoredWindow(const QByteArray& geometry);
    void cycleFocusForward();
    void cycleFocusBackward();
    void closeCurrentPane();
    void deleteCurrentSession();
    void splitActivePaneLeft();
    void splitActivePaneRight();
    void splitActivePaneUp();
    void splitActivePaneDown();
    void activateNextChild();
    void activatePreviousChild();
    void showLoadedSessionsMenu(const QPoint& globalPos);
    void handleCustomKeypadButtonPress(int action, const QString& text);
    void handleDisplaySelectionChange();
    void handleEditorSelectionChange();
    void closeManual();
    void handleDockWidgetVisibilityChanged(bool visible);
    void hideStateLabel();
    void increaseDisplayFontPointSize();
    void increaseOpacity();
    void insertConstantIntoEditor(const QString&);
    void insertFunctionIntoEditor(const QString&);
    void insertTextIntoEditor(const QString&);
    void insertHistoryExpressionIntoEditor(const QString&);
    void insertVariableIntoEditor(const QString&);
    void insertUserFunctionIntoEditor(const QString&);
    void insertUserUnitIntoEditor(const QString&);
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    void checkForUpdates();
#endif
    void openFeedbackURL();
    void openCommunityURL();
    void openSourceURL();
    void openDonateURL();
    void retranslateText();
    void selectEditorExpression();
    void setAlwaysOnTopEnabled(bool);
    void setAngleModeDegree();
    void setAngleModeRadian();
    void setAngleModeGradian();
    void setAngleModeTurn();
    void setAngleModeRevolution();
    void setAutoAnsEnabled(bool);
    void setAutoCalcEnabled(bool);
    void setAutoCompletionEnabled(bool);
    void setAutoCompletionAcceptWithEnterEnabled(bool);
    void setAutoCompletionBuiltInFunctionsEnabled(bool);
    void setAutoCompletionBuiltInVariablesEnabled(bool);
    void setAutoCompletionBuiltInUnitsEnabled(bool);
    void setAutoCompletionUserFunctionsEnabled(bool);
    void setAutoCompletionUserVariablesEnabled(bool);
    void setAutoCompletionUserUnitsEnabled(bool);
    void setBitfieldVisible(bool);
    void setHistorySizeLimit();
    void setConstantsDockVisible(bool, bool takeFocus = true);
    void setExpressionPreviewDockVisible(bool);
    void newPlotTab();
    void setFormulaBookDockVisible(bool, bool takeFocus = true);
    void setFullScreenEnabled(bool);
    void setFunctionsDockVisible(bool, bool takeFocus = true);
    void setHistoryDockVisible(bool, bool takeFocus = true);
    void setManualDockVisible(bool);
    void setUnitsDockVisible(bool, bool takeFocus = true);
    void setKeypadMode(QAction*);
    void setAppearancePreset(AppearancePreset);
    void setMenuAppearance(QAction*);
    void setSystemColorMode(QAction*);
    void setDockAppearance(QAction*);
    void setStatusBarAppearance(QAction*);
    void setToolTipAppearance(QAction*);
    void setKeypadAppearance(QAction*);
    void applyKeypadAppearance();
    void setEditorDisplayStyle(QAction*);
    void setAlignResultsToBottomEnabled(bool);
    void setInlineResultsEnabled(bool);
    void setCommentsAboveEnabled(bool);
    void setKeypadZoom(QAction*);
    void setKeypadVisible(bool);
    void setLeaveLastExpressionEnabled(bool);
    void setUpDownArrowBehavior(QAction*);
    void setRadixCharacterAutomatic();
    void setRadixCharacter(char);
    void setRadixCharacterComma();
    void setRadixCharacterDot();
    void setRadixCharacterBoth();
    void setResultFormatBinary();
    void setResultFormatCartesian();
    void setResultFormat(char);
    void setResultFormatEngineering();
    void setResultFormatFixed();
    void setResultFormatGeneral();
    void setResultFormatHexadecimal();
    void setImaginaryUnitI();
    void setImaginaryUnitJ();
    void setResultFormatOctal();
    void setResultFormatPolar();
    void setResultFormatTrigonometric();
    void setResultFormatCis();
    void setResultFormatPolarAngle();
    void setResultFormatRational();
    void setResultFormatScientific();
    void setResultFormatSexagesimal();
    void setUnitNegativeExponentStyle(QAction*);
    void setResultPrecision15Digits();
    void setResultPrecision2Digits();
    void setResultPrecision3Digits();
    void setResultPrecision50Digits();
    void setResultPrecision8Digits();
    void setResultPrecisionAutomatic();
    void setResultPrecisionCustom();
    void setResultPrecision(int);
    void setResultRoundingMode(QAction*);
    void setRemoveTrailingZeroesEnabled(bool);
    void setAutoScaleUnitPrefixesEnabled(bool);
    void setResultUnits(QAction*);
    void setMenuBarVisible(bool);
    void setStatusBarVisible(bool);
    void setSyntaxHighlightingEnabled(bool);
    void setInputDigitGroupingEnabled(bool);
    void setAutomaticInputAdjustmentsEnabled(bool);
    void setCursorBlinkingEnabled(bool);
    void setEscapeClearsEditorEnabled(bool);
    void setDigitGroupingIntegerPartOnlyEnabled(bool);
    void setAutoResultToClipboardEnabled(bool);
    void setSkipClearSessionConfirmationEnabled(bool);
    void setSimplifyResultExpressionsEnabled(bool);
    void setHoverHighlightResultsEnabled(bool);
    void setVariablesDockVisible(bool, bool takeFocus = true);
    void setUserFunctionsDockVisible(bool, bool takeFocus = true);
    void setUserUnitsDockVisible(bool, bool takeFocus = true);
    void setWindowPositionSaveEnabled(bool);
    void setOpenPrivateTabOnStartupEnabled(bool);
    void setSubsequentLaunchAction(QAction*);
    void setWidgetsDirection();
    void showAboutDialog();
    void showDiagnosticsDialog();
    void showStateLabel(const QString&);
    void layoutStateLabel();
    void handleAutoCalcMessageAvailable(const QString&, AutoCalcMessageKind);
    void showFontDialog();
    void showLanguageChooserDialog();
    void showManual();
    void showCustomThemeDialog();
    void showContextHelp();
    void showAngleModeContextMenu(const QPoint&);
    void showPrecisionContextMenu(const QPoint&);
    void showKeypadContextMenu(const QPoint&);
    void showResultFormatContextMenu(const QPoint&);
    void showSessionImportDialog();
    void showUserDefinitionsImportDialog();
    void openSessionsFolder();
    void wrapSelection();
    void startHistoryEntryEdit(int index);
    void insertHistoryExpressionAbove(int index);
    void moveHistoryEntry(int index, int direction);
    void editHistoryEntryContext(int index);
    void removeHistoryEntryAt(int index);
    void removeHistoryEntriesAbove(int index);
    void removeHistoryEntriesBelow(int index);

protected:
    bool event(QEvent*) override;
    void closeEvent(QCloseEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;

private:
    friend class StartupLoadTest;
    friend class TestDockLayoutUi;
    friend class TestPlotsUi;
    friend class TestThemesUi;
    Q_DISABLE_COPY(MainWindow)

    enum class DocumentExport { Html, MathMlPrint, MathMlTheme, Latex, Pdf };
    void exportDocument(const ResultDisplay* display, DocumentExport format);
    void exportMathMl(const ResultDisplay* display, bool useCurrentTheme);
    void finishHistoryRewrite(const HistoryReplayResult& replay, int focusIndex);

    // Refreshes the live previews of every window after a display setting change.
    void refreshLivePreviewsInAllWindows();
    void clearTextEditSelection(QPlainTextEdit*);
    void hideCurrentResultPreview();
    // Returns true if the dock has a place in the restored layout.
    bool addTabifiedDock(QDockWidget*, bool takeFocus, Qt::DockWidgetArea = Qt::RightDockWidgetArea);
    void deleteDock(QDockWidget*);
    bool dockIsAloneInArea(QDockWidget*);
    void fitLoneSideDockToColumns(QDockWidget*);
    void shrinkLoneEdgeDockToMinimumHeight(QDockWidget*);
    enum class DockFitStep { ResizeDock, GrowWindow, FinalResizeDock };
    void fitDockToColumns(QDockWidget*, Qt::DockWidgetArea, DockFitStep);
    void createUi();
    void createActionShortcuts();
    void createMenus();
    void createStatusBar();
    void createFixedWidgets();
    void createKeypad();
    void createBitField();
    void createBookDock(bool takeFocus = true);
    void createConstantsDock(bool takeFocus = true);
    void createFunctionsDock(bool takeFocus = true);
    void createUnitsDock(bool takeFocus = true);
    void createHistoryDock(bool takeFocus = true);
    void createVariablesDock(bool takeFocus = true);
    void createUserFunctionsDock(bool takeFocus = true);
    void createUserUnitsDock(bool takeFocus = true);
    void createFixedConnections();
    void connectMenuActions();
    void queueNewTabFromMenu();
    void applySettings(bool initializing = true);
    static QList<QPair<QString, QString>> availableLanguages();
    static bool chooseDisplayFont(QWidget* parent, QFont* font);
    void setSettingsDialogContents(SettingsDialog& dialog);
    void retranslateSettingsDialog();
    void closeSettingsDialog();
    void bindSettingsDialog(SettingsDialog* dialog);
    void retargetSettingsDialog();
    void handOverSettingsDialog();
    void showSettingsPage(const QString& id);
    // The theme and shortcut pages apply their changes to all windows. They
    // must not keep a window, which can close while the Settings dialog stays.
    static void applyColorSchemeToAllWindows();
    static void applyKeyBindingsToAllWindows(const KeyBindings::Overrides& overrides);
    // Saves the custom keypad from the Settings dialog and shows it here.
    void applyCustomKeypad(const Settings::CustomKeypad& keypad);
    QWidget* dialogParent();
    bool confirmAndResetAllSettings();
    void setLanguage(const QString& language);
    void setNumberFormatStyle(Settings::NumberFormatStyle style);
    void setDigitGroupSpacing(Settings::DigitGroupSpacing spacing);
    void setMultiplicationSign(char style);
    void setBitfieldWidth(int width);
    void setDisplayFont(const QFont& chosenFont);
    void applyEditorDisplayStyle();
    void applyResultAlignment();
    void applyInlineResults();
    void applyCommentsAbove();
    void updateAppearancePresetActions();
    void applyToolTipAppearance();
    void applyStateLabelTheme();
    void showStateLabel(const QString&, AutoCalcMessageKind);
    void updateStateResultText();
    void refreshStateResult();
    void checkInitialResultFormat();
    void checkInitialComplexFormat();
    void checkInitialImaginaryUnit();
    void checkInitialResultPrecision();
    void checkInitialLanguage();
    void clearPlot(bool reset);
    void restoreSession(bool restoreHistory = true);
    bool restoreSessionLayout(bool restoreHistory);
    void deleteKeypad(bool deferredDeletion = true);
    void deleteStatusBar();
    void deleteBitField();
    void deleteBookDock();
    void deleteConstantsDock();
    void deleteFunctionsDock();
    void deleteUnitsDock();
    void deleteHistoryDock();
    void deleteVariablesDock();
    void deleteUserFunctionsDock();
    void deleteUserUnitsDock();
    void saveSettings();
    void saveSessionToDefaultPath(Session* session = nullptr);
    void saveSession(QString &fname);
    void finishRestoreSessionLayout(const QJsonObject& layout,
                                    const QJsonObject& window,
                                    const QJsonObject& root,
                                    const QJsonArray& tabs,
                                    const QString& activeSessionName,
                                    bool restoreHistory,
                                    QHash<QString, QJsonObject> sessionJsons,
                                    QHash<QString, QString> unreadSessionFiles,
                                    QHash<QString, QPair<int, int>> viewportAnchors,
                                    QHash<QString, int> scrollValues);
    void deferSessionFile(Session* session, const QString& filePath, bool restoreHistory);
    void openImportedSession(Session* session);
    void activateSession(Session* session);
    void restoreEditorTextFromCurrentSession();
    QAbstractItemView* dockItemViewFocusTarget(QWidget* widget) const;
    QDockWidget* dockWidgetForDescendant(QWidget* widget) const;
    bool isDockWidgetDescendant(QWidget* widget) const;
    bool isDockTextInput(QWidget* widget) const;
    void deactivateActiveEditorForTextInputFocus();
    QList<QWidget*> focusCycleTargets() const;
    bool focusWidgetMatchesCycleTarget(QWidget* focusWidget, QWidget* target) const;
    void prepareDockFocus(QWidget* target);
    void cycleFocusRegion(int direction);
    void splitActivePane(Qt::Orientation orientation, bool insertAfter);
    Session* createUntitledSession(bool activateCreatedSession = true);
    static QHash<QString, Session*> sessionsAcrossWindows(const MainWindow* ignoredWindow = nullptr);
    QString firstAvailableSessionNameAcrossWindows(bool privateSession) const;
    void renameLoadedSession(Session* session, const QString& name);
    void discardClosedSessions();
    void finishStartupSessionRestore(bool restoredSession);
    QString firstAvailableUntitledSessionNameAcrossWindows(const MainWindow* ignoredWindow = nullptr) const;
    void copyWindowPreferencesFrom(const MainWindow* source);
    void addSessionToActivePane(const QString& name);
    void updatePaneLoadedSessionCounts();
    void updatePaneEditorCursorVisibility();
    void updateActiveSessionPaneTabColor();
    void updatePaneTabBars();
    void updateSessionWindowTitle();
    bool focusOpenSession(const QString& name);
    void detachSessionTab(QTabBar* tabBar, const QString& sessionName, const QPoint& globalPos);
    void moveSessionTab(QTabBar* sourceTabBar, QTabBar* targetTabBar, const QString& name, int targetIndex);
    void moveSessionTabToPane(QTabBar* sourceTabBar, ResultDisplay* targetDisplay, const QString& name, const QPoint& panePos);
    void splitPaneWithSession(QTabBar* sourceTabBar, ResultDisplay* targetDisplay, const QString& name, Qt::Orientation orientation, bool insertAfter);
    void rememberClosedSessionTab(ResultDisplay* display, const QString& name);
    void removeSessionTabFromPane(ResultDisplay* display, const QString& name, bool closePaneIfEmpty);
    void removePaneForDisplay(ResultDisplay* display);
    void applyThemeSurfacePalette();
    void restoreWindowThemeBackgrounds();
    void scheduleDockAppearanceRefresh(bool forceNativePolish = false);
    void applyPendingDockAppearance(QDockWidget* dock);
    void applyDockTabBarAppearance();
    void showManualDock();
    void focusManual();
    void openManualPage(const QUrl& url);
    void applyKeypadThemeSurfacePalette();
    void scheduleThemeRuntimeDiagnosticsReport();
    void writeThemeRuntimeDiagnosticsReport();
    void updateSplitterStyleSheet();
    void refreshPaneThemes();
    void saveSessionLayout(bool captureCurrentViewport = true, bool captureEditorState = false);
    void cancelPendingSessionSave();
    void flushPendingSessionSave();
    void updateKeypadModeActionState();
    void setActionsText();
    void updateKeypadDisabledActionText();
    void setStatusBarText();
    void applyStatusBarSelectionState();
    void setStatusBarSelectionActionState(char angleUnit, char resultFormat,
                                          int resultPrecision);
    void syncStatusBarSelectionMenuActionState();
    void syncViewMenuActionState();
    void syncEditMenuActionState();
    void syncSessionMenuActionState();
    void updateStatusBarSectionVisibility();
    void updateColorSchemeActionState();
    QString statusBarAngleUnitValue() const;
    QString statusBarResultPrecisionValue() const;
    QString statusBarResultFormatValue() const;
    void applyUserDefinitions();

    static QTranslator* createTranslator(const QString& langCode);

    void applyKeyBindings();
    QList<KeyBindings::Action> keyBindingDefinitions() const;
    bool matchesKeyBinding(const QString& id, const QKeyEvent* event) const;
    std::unique_ptr<MainWindowControls> m_controls;

    struct {
        QVBoxLayout* root;
        QHBoxLayout* keypad;
    } m_layouts;

    struct {
        QFrame* state;
        QTextEdit* stateText;
        Keypad* keypad = nullptr;
        QWidget* keypadContainer = nullptr;
        QWidget* root;
        BitFieldWidget* bitField = nullptr;
    } m_widgets{};

    std::unique_ptr<MainWindowDockLayout> m_dockLayout;
    std::unique_ptr<MainWindowWorkspace> m_workspace;
    bool m_initializingUi = true;
    bool m_dockAppearanceRefreshPending = false;
    bool m_dockNativePolishPending = false;
    bool m_dockVisibilityRefreshPending = false;

    struct {
        bool autoAns;
    } m_conditions;

    Constants* m_constants;
    Evaluator* m_evaluator;
    FunctionRepo* m_functions;
    Settings* m_settings = nullptr;
    Settings::KeypadMode m_keypadMode;
    int m_keypadZoomPercent;
    QTranslator* m_translator;
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    VersionCheck* m_versionCheck;
#endif
    int m_pendingHistoryEditIndex;
    bool m_shutdownStateSaved;
    bool m_restorePreviousSessionOnStartup;
    WindowLayout m_initialLayout;
    bool m_savedWindowGeometryRestored = false;
    // Startup clock time of the latest native window creation, or -1.
    qint64 m_nativeWindowCreatedNs = -1;
    // Startup clock time of the latest Show event, or -1.
    qint64 m_showEventNs = -1;
    int m_windowGeometryRestoreGeneration = 0;
    bool m_sessionRestorePending = false;
    bool m_notifyingSessionActivation = false;
    bool m_showAfterSessionRestore = false;
    bool m_startupPrivateTabPending = false;
    QTimer* m_deferredSessionSaveTimer;
    bool m_sessionSavePending;
    bool m_bulkEvaluationInProgress;
    bool m_bulkHistoryChanged;
    bool m_bulkVariablesChanged;
    bool m_bulkFunctionsChanged;
    bool m_bulkUnitsChanged;
    bool m_stateShowsCurrentResult = false;
    bool m_currentResultPreviewDismissed = false;
    QString m_lastCurrentResultPreviewMessage;
    QString m_stateResultMarkup;
};

#endif // GUI_MAINWINDOW_H
