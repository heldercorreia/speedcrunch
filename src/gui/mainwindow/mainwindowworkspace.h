// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOWWORKSPACE_H
#define GUI_MAINWINDOWWORKSPACE_H

#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QStringList>

#include <optional>

class Editor;
class QLineEdit;
class PlotsWidget;
class MainWindow;
class QEvent;
class QObject;
class QPlainTextEdit;
class QSplitter;
class QTabBar;
class QWidget;
class ResultDisplay;
class Session;
class StartupLoadTest;

namespace WorkspaceFocus {

// Native focus transfers can start in one window and finish in another.
struct WindowFocusState {
    QPointer<ResultDisplay> activeDisplay;
    QPointer<Editor> activeEditor;
    bool activatingPane = false;
    int dockTextInputFocusTransferDepth = 0;
    QPointer<QWidget> pendingDockTextInputFocusTarget;
    int pendingDockTextInputGeneration = 0;
    QPointer<QWidget> pendingDockFocusTarget;
    int pendingDockFocusGeneration = 0;
    QPointer<ResultDisplay> pendingTabDisplay;
    QPointer<Editor> pendingTabEditor;
    QPointer<Editor> pendingActivationEditor;
    QPointer<Editor> editorBeforeDeactivate;
    QPointer<QWidget> focusBeforeDeactivate;
    QPointer<QWidget> lastFocusInActiveWindow;
    QPointer<QWidget> pendingActivationFocus;
    int activationGeneration = 0;

    bool dockTextInputFocusTransferInProgress() const;
    int setPendingDockTextInputFocusTarget(QWidget* target);
    int setPendingDockFocusTarget(QWidget* target);
    void cancelWindowActivationRestore();
};

WindowFocusState& windowFocus();

} // namespace WorkspaceFocus

class MainWindowWorkspace {
public:
    explicit MainWindowWorkspace(MainWindow& window) : m_window(window) {}
    ~MainWindowWorkspace();

    QWidget* createEditorDisplayPane(ResultDisplay* display, Editor* editor);
    void showPage(ResultDisplay* display, Session* session);
    void refreshPlots();
    void refreshPlotAppearance();
    QLineEdit* plotInput() const;
    void configureEditorDisplayPane(ResultDisplay* display, Editor* editor);
    void setActiveEditorDisplayPane(ResultDisplay* display, Editor* editor, bool forceEditorFocus = false);
    bool switchPaneToSession(ResultDisplay* display, const QString& name);

    bool filterFocusNavigation(QObject* o, QEvent* e);
    bool filterSplitterEvent(QObject* o, QEvent* e);
    // True consumes the event, false uses the base filter, and nullopt continues.
    std::optional<bool> filterInput(QObject* o, QEvent* e);

    QList<ResultDisplay*> splitPaneDisplays() const;
    QList<Editor*> splitPaneEditors() const;
    QStringList paneSessionNames(ResultDisplay* display) const;
    ResultDisplay* tabBarDisplay(QTabBar* tabBar) const;
    QTabBar* displayTabBar(ResultDisplay* display) const;
    void normalizeSplitContainerTree();
    void captureVisibleSessionViewports();
    void restoreVisibleSessionViewports();
    void captureEditorTextInCurrentSession();

private:
    friend class MainWindow;
    friend class StartupLoadTest;

    void bindActivePane(ResultDisplay* display, Editor* editor, bool preserveCopySource = false);

    MainWindow& m_window;
    // The widget tree owns the panes. The workspace owns the loaded sessions.
    QSplitter* splitContainer = nullptr;
    ResultDisplay* activeDisplay = nullptr;
    Editor* activeEditor = nullptr;
    Session* activeSession = nullptr;
    QPlainTextEdit* copyWidget = nullptr;
    QHash<ResultDisplay*, QString> currentTabs;
    QHash<ResultDisplay*, QStringList> paneTabs;
    QHash<ResultDisplay*, QTabBar*> paneTabBars;
    QHash<QTabBar*, ResultDisplay*> tabBarDisplays;
    QHash<QString, Session*> loadedSessions;
    QHash<Session*, QPointer<PlotsWidget>> plotPages;
    QSet<Session*> pendingPlotSaves;
    QHash<QString, QPair<int, int>> viewportAnchors;
    QHash<QString, int> scrollValues;

    struct ClosedSessionTab {
        QString name;
        QJsonObject sessionJson;
        QString editorText;
        QPointer<ResultDisplay> display;
        int tabIndex = -1;
    };
    QList<ClosedSessionTab> closedSessionTabs;
};

#endif
