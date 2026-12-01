// SPDX-FileCopyrightText: 2007-2010, 2013-2017, 2019-2020, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITOR_H
#define GUI_EDITOR_H

#include "core/colorscheme.h"
#include "core/sessionhistory.h"
#include "gui/keybindings.h"

#include <QColor>
#include <QPlainTextEdit>
#include <QTextCharFormat>
#include <memory>
#include <optional>

struct Constant;
class ConstantCompletion;
class EditorCompletion;
class Evaluator;
class Session;
class CNumber;
class SyntaxHighlighter;

class QEvent;
class QAction;
class QFocusEvent;
class QInputMethodEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMimeData;
class QMouseEvent;
class QTimer;
class QTreeWidget;
class QWheelEvent;
class QWidget;
class QResizeEvent;

class Editor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit Editor(QWidget* parent = nullptr);
    ~Editor() override;

    bool isAutoCalcEnabled() const;
    bool isAutoCompletionEnabled() const;
    bool isConstantSearchVisible() const;
    bool reservesCompletionKey(const QKeyEvent* event) const;
    bool isCursorBlinkingEnabled() const { return m_cursorBlinkingEnabled; }
    Evaluator* evaluator() const { return m_evaluator; }
    static Editor* completionMouseSelectionOwner();
    static QString historyExpressionForInput(const QString&);
    void clearHistory();
    QColor cursorColor() const { return m_themePrimaryColor; }
    int cursorPosition() const;
    void dismissCurrentAutoCalc();
    void doBackspace();
    void doDelete();
    char radixChar() const;
    void setAutoCalcEnabled(bool);
    void setAutoCompletionEnabled(bool);
    void setCustomCursorVisible(bool visible);
    void setCursorBlinkingEnabled(bool enabled);
    void setThemePrimaryColor(const QColor& color, bool usePrimaryOutline);
    void setThemePreviewColorScheme(const ColorScheme& scheme);
    void setThemeCompletionColors(const QColor& background,
                                  const QColor& foreground,
                                  const QColor& scrollbarThumb,
                                  const QColor& scrollbarThumbForeground,
                                  const QColor& selectedRow,
                                  const QColor& selectedRowForeground,
                                  const QColor& outline,
                                  int cornerRadius,
                                  const QColor& searchButtonFill = QColor(),
                                  const QColor& searchButtonCross = QColor());
    void setThemeSurfaceColor(const QColor& color, const QColor& outerColor = QColor());
    void setSession(Session* session);
    void setHistoryArrowNavigationEnabled(bool enabled);
    void setCursorPosition(int pos);
    void setText(const QString&);
    void stopAutoCalc();
    void stopAutoComplete(bool restoreFocus = true);
    void wrapSelection();
    QString text() const;
    QStringList matchFragment(const QString&, bool unitContext = false) const;
    QString getKeyword() const;

signals:
    void autoCalcMessageAvailable(const QString&);
    void autoCalcQuantityAvailable(const Quantity&);
    void autoCalcDisabled();
    void controlPageDownPressed();
    void controlPageUpPressed();
    void copySequencePressed();
    void pageDownPressed();
    void pageUpPressed();
    void returnPressed();
    void escapePressed();
    void shiftDownPressed();
    void shiftUpPressed();
    void shiftPageDownPressed();
    void shiftPageUpPressed();
    void bulkEvaluationStarted();
    void bulkEvaluationFinished();
    void constantSearchVisibilityChanged();
    void constantSearchFocusRequested();

public slots:
    void autoCalcSelection(const QString& custom = QString());
    void cancelConstantCompletion();
    void evaluate();
    void decreaseFontPointSize();
    void increaseFontPointSize();
    void insert(const QString&);
    void insertConstant(const QString&);
    void rehighlight();
    void updateHistory();
    void refreshAutoCalc();
    void refreshInputMode();
    void refreshKeyBindings();

protected slots:
    void insertFromMimeData(const QMimeData*) override;
    void autoCalc();
    void autoComplete(const QString&);
    void checkAutoCalc();
    void checkAutoComplete();
    void checkMatching();
    void checkSelectionAutoCalc();
    void doMatchingLeft();
    void doMatchingPar();
    void doMatchingRight();
    void historyBack();
    void historyForward();
    void triggerAutoComplete();
    void triggerEnter();
    void showConstantCompletion();

protected:
    void triggerKeyBinding(const QString& id);
    bool historyKeyBindingEnabled(const QString& id) const;
    void updateHistoryKeyBindings();
    QMap<QString, QAction*> m_keyBindingActions;
    void changeEvent(QEvent*) override;
    bool event(QEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    void inputMethodEvent(QInputMethodEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void scrollContentsBy(int, int) override;
    void doSetTextCursor(const QTextCursor&) override;
    QSize sizeHint() const override;
    void wheelEvent(QWheelEvent*) override;

private:
    Q_DISABLE_COPY(Editor)
    friend class EditorCompletion;

    enum class FragmentMatchMode { Autocomplete, ManualKeyword };
    QStringList matchFragment(const QString& id, bool unitContext, FragmentMatchMode mode) const;

    bool m_isAutoCalcEnabled;
    bool m_inputEditInProgress = false;
    bool m_shouldBlockAutoCompletionOnce = false;
    bool m_isAutoCompletionEnabled;
    EditorCompletion* m_completion;
    QTimer* m_completionTimer;
    QString m_suppressedCompletionText;
    int m_suppressedCompletionPosition = -1;
    ConstantCompletion* m_constantCompletion;
    Evaluator* m_evaluator;
    SyntaxHighlighter* m_highlighter;
    QList<HistoryEntry> m_history;
    QString m_savedCurrentEditor;
    int m_currentHistoryIndex;
    QTimer* m_matchingTimer;
    QTimer* m_cursorBlinkTimer;
    bool m_cursorBlinkingEnabled;
    bool m_customCursorVisible;
    bool m_themedCursorVisible = false;
    bool m_historyArrowNavigationEnabled;
    bool m_canScrollWrappedText = false;
    bool m_updatingWrappedTextHeight = false;
    bool m_mouseSelectionInProgress = false;
    bool m_currentAutoCalcDismissed = false;
    // The last live calculation, without its comment, that ran out of time.
    QString m_tooSlowLiveCalculation;
    bool m_pendingDeadCaretPreedit = false;
    QColor m_themeSurfaceColor;
    QColor m_themeOuterSurfaceColor;
    QColor m_themePrimaryColor;
    QColor m_matchedParenthesisBackgroundColor;
    QColor m_matchedParenthesisForegroundColor;
    QColor m_completionBackgroundColor;
    QColor m_completionForegroundColor;
    QColor m_completionScrollbarThumbColor;
    QColor m_completionScrollbarThumbForegroundColor;
    QColor m_completionSelectedRowColor;
    QColor m_completionSelectedRowForegroundColor;
    QColor m_completionOutlineColor;
    QColor m_completionSearchButtonFill;
    QColor m_completionSearchButtonCross;
    int m_completionCornerRadius = 0;
    std::optional<ColorScheme> m_themePreviewColorScheme;
    bool m_usePrimaryOutline = false;
    std::unique_ptr<Session> m_ownedSession;
    Session* m_session;

    void updateHeightForWrappedText();
    void updateAppearance();
    void updateHeightAndEnsureCursorVisible();
    void showThemedCursorAndRestartBlink();
    void hideThemedCursorAndStopBlink();
    void updateMatchedParenthesisColors();
    QTextCharFormat matchedParenthesisFormat() const;
    bool shouldPaintThemedCursor() const;
    QRect themedCursorRect() const;
};

class EditorCompletion : public QObject {
    Q_OBJECT

public:
    EditorCompletion(Editor*);
    ~EditorCompletion();

    bool eventFilter(QObject*, QEvent*);
    bool isVisible() const;
    bool handleEditorKeyPress(QKeyEvent* event);
    void hideCompletion();
    bool handleEditorWheelEvent(QWheelEvent* event);
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& scrollbarThumb,
                        const QColor& scrollbarThumbForeground,
                        const QColor& selectedRow,
                        const QColor& selectedRowForeground,
                        const QColor& outline,
                        int cornerRadius);
    void showCompletion(const QStringList& choices, const QString& fragment = QString());

signals:
    void selectedCompletion(const QString&);

public slots:
    void doneCompletion();
    void selectItem(const QString&);

private:
    Q_DISABLE_COPY(EditorCompletion)

    Editor* m_editor;
    QTreeWidget* m_popup;
    bool m_popupInteracted = false;
    QColor m_backgroundColor;
    QColor m_foregroundColor;
    QColor m_scrollbarThumbColor;
    QColor m_scrollbarThumbForegroundColor;
    QColor m_selectedRowColor;
    QColor m_selectedRowForegroundColor;
    QColor m_outlineColor;
    int m_cornerRadius = 0;

    bool handleCompletionKey(QKeyEvent* event);
    void applyThemeColors();
    void restoreEditorFocus();
};

class ConstantCompletion : public QObject {
    Q_OBJECT

public:
    ConstantCompletion(Editor*);
    ~ConstantCompletion();

    bool eventFilter(QObject*, QEvent*);
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& scrollbarThumb,
                        const QColor& scrollbarThumbForeground,
                        const QColor& selectedRow,
                        const QColor& selectedRowForeground,
                        const QColor& outline,
                        int cornerRadius,
                        const QColor& searchButtonFill = QColor(),
                        const QColor& searchButtonCross = QColor());
    void showCompletion();
    bool isVisible() const;

signals:
    void canceledCompletion();
    void selectedCompletion(const QString&);
    void visibilityChanged();

public slots:
    void doneCompletion();

private:
    Q_DISABLE_COPY(ConstantCompletion)

    Editor* m_editor;
    QLineEdit* m_search;
    QTreeWidget* m_constantWidget;
    QLabel* m_noMatchLabel;
    QFrame* m_popup;
    QSize m_popupSize;
    bool m_finishing = false;
    QColor m_backgroundColor;
    QColor m_foregroundColor;
    QColor m_scrollbarThumbColor;
    QColor m_scrollbarThumbForegroundColor;
    QColor m_selectedRowColor;
    QColor m_selectedRowForegroundColor;
    QColor m_outlineColor;
    QColor m_searchButtonFill;
    QColor m_searchButtonCross;
    int m_cornerRadius = 0;

    void applyThemeColors();
    void updateSearchClearButton(bool focused);
    void filter();
    void restoreEditorFocus();
};

#endif
