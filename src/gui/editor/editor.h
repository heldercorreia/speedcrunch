// SPDX-FileCopyrightText: 2007-2010, 2013-2017, 2019-2020, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITOR_H
#define GUI_EDITOR_H


#include <QColor>
#include <QMap>
#include <QPlainTextEdit>
#include <memory>

Q_MOC_INCLUDE("math/quantity.h")

class ColorScheme;
class ConstantCompletion;
class Quantity;
class QTextCharFormat;
struct EditorCompletionTheme;
class EditorCompletion;
struct EditorLivePreview;
struct EditorHistoryNavigation;
class Evaluator;
class Session;
class SyntaxHighlighter;

class QEvent;
class QAction;
class QFocusEvent;
class QInputMethodEvent;
class QKeyEvent;
class QMimeData;
class QMouseEvent;
class QTimer;
class QWheelEvent;
class QWidget;
class QResizeEvent;

enum class AutoCalcMessageKind { Status, CurrentResult, SelectionResult };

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
    // The last value calculated from the text, or nullptr.
    const Quantity* liveQuantity() const;
    void setLiveQuantity(const Quantity& quantity);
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
    void toggleUnitBrackets();
    QString text() const;
    QStringList matchFragment(const QString&, bool unitContext = false) const;
    QString getKeyword() const;

signals:
    void autoCalcMessageAvailable(const QString&, AutoCalcMessageKind kind = AutoCalcMessageKind::Status);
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
    bool viewportEvent(QEvent*) override;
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
    void insertCompletion(const QString&, bool unit);
    Q_DISABLE_COPY(Editor)

    bool dispatchKeyShortcut(QKeyEvent* event);
    bool dispatchNavigationKey(QKeyEvent* event);
    void handleDeadCircumflex(QKeyEvent* event, bool squareBracketContext);

    // A key press as the handlers below see it. They run in order, and each
    // returns true when it has dealt with the key.
    struct TypedKey {
        QKeyEvent* event;
        int key;
        int cursorPosition;
        QString normalizedText;
        bool printable;
        bool squareBracketContext;
        bool rightOfOpeningSquareBracket;
        bool plus;
    };
    bool rejectTypedKey(const TypedKey& typed);
    bool typeSuperscriptExponent(const TypedKey& typed);
    bool typeTilde(const TypedKey& typed);
    bool typePlus(const TypedKey& typed);
    bool typeCaret(const TypedKey& typed);
    bool typeInsideUnit(const TypedKey& typed);
    bool typeParenthesis(const TypedKey& typed);
    bool typeRadixSeparator(const TypedKey& typed);
    bool applyOperatorRules(const TypedKey& typed);
    bool typeUnitStart(const TypedKey& typed);
    bool typeText(const TypedKey& typed);
    void typeAsterisk(const TypedKey& typed);
    void typePlusOrEquals(const TypedKey& typed);
    void moveCursorHorizontally(QKeyEvent* event);
    friend class EditorCompletion;

    enum class FragmentMatchMode { Autocomplete, ManualKeyword };
    QStringList matchFragment(const QString& id, bool unitContext, FragmentMatchMode mode) const;

    void connectLivePreview();
    void clearLivePreviewTimeout();
    void resetHistoryNavigation();
    std::unique_ptr<EditorLivePreview> m_livePreview;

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
    std::unique_ptr<EditorHistoryNavigation> m_historyNavigation;
    QTimer* m_matchingTimer;
    QTimer* m_cursorBlinkTimer;
    bool m_cursorBlinkingEnabled;
    bool m_customCursorVisible;
    bool m_themedCursorVisible = false;
    bool m_historyArrowNavigationEnabled;
    bool m_canScrollWrappedText = false;
    bool m_updatingWrappedTextHeight = false;
    // The last live calculation, without its comment, that ran out of time.
    bool m_pendingDeadCaretPreedit = false;
    QColor m_themeSurfaceColor;
    QColor m_themeOuterSurfaceColor;
    QColor m_themePrimaryColor;
    QColor m_matchedParenthesisBackgroundColor;
    QColor m_matchedParenthesisForegroundColor;
    std::unique_ptr<EditorCompletionTheme> m_completionTheme;
    std::unique_ptr<ColorScheme> m_themePreviewColorScheme;
    bool m_usePrimaryOutline = false;
    std::unique_ptr<Session> m_ownedSession;
    Session* m_session;

    void configureEditorLayout();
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

#endif
