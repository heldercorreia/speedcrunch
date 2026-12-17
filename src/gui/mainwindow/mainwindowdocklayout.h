// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOWDOCKLAYOUT_H
#define GUI_MAINWINDOWDOCKLAYOUT_H

#include <QByteArray>
#include <QDeadlineTimer>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QPointer>
#include <QSize>
#include <QStringList>

#include <optional>

class BitFieldWidget;
class BookDock;
class ConstantsWidget;
class ExpressionPreviewDock;
class FunctionsWidget;
class HistoryWidget;
class MainWindow;
class ManualWidget;
class QDockWidget;
class QEvent;
class QObject;
class QResizeEvent;
class QTimer;
class UnitsWidget;
class UserFunctionListWidget;
class UserUnitListWidget;
class VariableListWidget;
template <class Widget> class GenericDock;

class MainWindowDockLayout {
public:
    explicit MainWindowDockLayout(MainWindow& window) : m_window(window) {}

    static constexpr int StateVersion = 1;

    void beforeWindowResize(QObject* o, QEvent* e);
    std::optional<bool> filterDockClose(QObject* o, QEvent* e);

    void applyDockCornerLayout();
    QJsonObject dockColumnOrders() const;
    void restoreDockColumnOrders(const QJsonObject& orders);
    void restoreDockColumnOrder(QDockWidget* dock);
    QJsonObject manualState() const;
    void restoreManualState(const QJsonObject& state);
    QStringList openDockNames() const;
    QStringList configuredOpenDockNames() const;
    void applyOpenDocks(const QStringList& names);
    void restoreWindowLayoutState(const QByteArray& state);
    void restoreDockLayout(const QByteArray& state, const QStringList& names);
    void keepRestoredDockLayoutUntilFinalSize();
    void stopKeepingRestoredDockLayout();

    enum class KeptWindowSize { UndoAnyChange, UndoOlderSizes };
    void keepWindowSize(KeptWindowSize kept);
    bool shouldRestoreKeptWindowSize(const QSize& newSize) const;
    void rememberKeptDockSizes();
    void restoreKeptDockSizes();
    void applyPendingDockSizes();
    void handleWindowResize(QResizeEvent* event);

    struct {
        BookDock* book;
        ExpressionPreviewDock* expressionPreview = nullptr;
        GenericDock<ConstantsWidget>* constants;
        GenericDock<FunctionsWidget>* functions;
        GenericDock<UnitsWidget>* units;
        GenericDock<HistoryWidget>* history;
        GenericDock<VariableListWidget>* variables;
        GenericDock<UserFunctionListWidget>* userFunctions;
        GenericDock<UserUnitListWidget>* userUnits;
        GenericDock<BitFieldWidget>* bitField;
        GenericDock<ManualWidget>* manual;
    } docks{};
    QList<QDockWidget*> allDocks;
    QJsonObject savedColumnOrders;
    // Used until the manual dock opens.
    QJsonObject savedManualState;
    bool hasRestoredLayout = false;
    // Manual text wraps at any width. Choose a readable width only until the
    // dock gets a place in the layout, then keep the width the user sets.
    bool chooseManualWidth = true;
    QTimer* restoreTimer = nullptr;
    QDeadlineTimer restoreDeadline;
    QByteArray layoutAwaitingFinalGeometry;
    // The size the application chose, for example after Reset All Settings or
    // after showing a dock. For a short time, the window system can still send
    // an older size, for example when the window becomes active again after a
    // menu or dialog closes. The window then returns to the kept size.
    QSize keptWindowSize;
    // The sizes the window had before. When this is empty, the window returns
    // to the kept size after any size change from the window system.
    QList<QSize> replacedWindowSizes;
    QDeadlineTimer keptWindowSizeDeadline;
    // The docks squeeze when an older size comes back. Their sizes from just
    // before then return with the kept size, because the main window would
    // otherwise give the regained space to the editor area.
    QList<QPair<QPointer<QDockWidget>, QSize>> keptDockSizes;
    bool keptWindowSizeRestorePending = false;

private:
    MainWindow& m_window;
};

#endif
