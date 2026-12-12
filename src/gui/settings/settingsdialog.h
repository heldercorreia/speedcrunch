// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_SETTINGSDIALOG_H
#define GUI_SETTINGSDIALOG_H

#include <QDialog>
#include <QFont>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QStringList>
#include <QVariant>

#include <functional>

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDialogButtonBox;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTabWidget;

class SettingsDialog;

// A page part with widgets of its own, such as the list of themes. Like the
// options, its changes wait for OK or Apply.
class SettingsPageWidget : public QWidget {
    Q_OBJECT

public:
    using QWidget::QWidget;

    virtual bool hasPendingChanges() const = 0;
    // Pending changes to settings that belong to the window that the dialog
    // shows. They keep the dialog on that window until OK, Apply or Cancel.
    virtual bool hasPendingCurrentWindowChanges() const { return false; }
    // Returns false when the changes cannot be applied. The dialog then stays
    // open and shows the page.
    virtual bool applyChanges() = 0;
    virtual void discardChanges() = 0;
    // Reads the current settings again. Pending changes stay.
    virtual void refresh() {}
    // The dialog shows another window now. Its page bindings already changed.
    // Pending changes to that window's settings must go.
    virtual void targetChanged() {}
    // Runs after a value on the dialog changes, so the page can follow it.
    virtual void updateFromDialog(const SettingsDialog& dialog) { Q_UNUSED(dialog); }
    // Shows only the parts that match the search and returns whether any part
    // matches. The words of the context, such as the page title, can match
    // too, but each part must match at least one word itself. Without words,
    // all parts show and the function returns false.
    virtual bool search(const QStringList& words, const QString& context)
    {
        Q_UNUSED(words);
        Q_UNUSED(context);
        return false;
    }
    virtual void focusFirstMatch() {}

    // True when all words are in the context and the text, and at least one
    // word is in the text itself.
    static bool matchesSearch(const QString& text, const QStringList& words, const QString& context);

signals:
    void pendingChangesChanged();
    // Asks the dialog to show the page, for example before the page explains
    // why it cannot apply its changes.
    void showRequested();
};

// Settings in sections with tabs, below a search field. Changes wait for OK or
// Apply. Each option brings the functions that read and apply its value, so the
// dialog can show the settings of any window.
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    struct Option {
        enum class Kind {
            Toggle, // A check box. The value is a bool.
            Choice, // A combo box. The value is the index of the choice.
            Picker, // A button that asks for a new value, such as a font.
            Command // A button that opens a dialog, which applies its changes itself.
        };

        Kind kind = Kind::Toggle;
        QString id;
        QString label;
        QString toolTip;
        // Each window has its own value. The dialog shows the current window's value.
        bool currentWindowOnly = false;
        // Adds space above the option, to separate it from the options above.
        bool startsGroup = false;
        // Starts a named group for this option and the ones below it.
        QString groupTitle;
        QStringList choices;
        // Choices that only describe a state, such as a custom mix of styles.
        QList<int> unselectableChoices;
        QString buttonText;
        std::function<QVariant()> value;
        std::function<QString(const QVariant&)> valueText;
        // The font of the value text, to show a font in itself.
        std::function<QFont(const QVariant&)> valueFont;
        // Empty for a value that only follows other options.
        std::function<void(const QVariant&)> apply;
        // Returns an invalid value when the user cancels.
        std::function<QVariant(QWidget* parent, const QVariant& current)> pick;
        std::function<void()> run;
        // Can read the pending values of other options.
        std::function<bool(const SettingsDialog&)> enabled;
        // Runs after the user changes the value, to update related options.
        std::function<void(SettingsDialog*, const QVariant&)> edited;
    };

    struct Page {
        QString title;
        QList<Option> options;
        // Finds the page for showPage().
        QString id;
        // Shows below the options.
        std::function<SettingsPageWidget*()> widget;
        // Gives the widget what it needs from the window that the dialog
        // shows. Runs after the widget is made, and again when the dialog
        // shows another window.
        std::function<void(SettingsPageWidget*)> bind;
        // Shows the widget above the options instead.
        bool widgetFirst = false;
        // Shows the widget in a named group, like the groups of options.
        QString widgetGroupTitle;
        // A page widget with scroll bars of its own fills the page instead.
        bool scrolls = true;
    };

    struct Section {
        QString title;
        QList<Page> pages;
    };

    struct Contents {
        QString title;
        QList<Section> sections;
        std::function<void()> showHelp;
    };

    explicit SettingsDialog(QWidget* parent = nullptr);

    // Shows the settings of target. Pending changes to settings that all windows
    // share stay. Pending changes that belong only to another window are dropped.
    void setContents(QObject* target, const Contents& contents);
    QObject* target() const;
    bool hasPendingChanges() const;
    bool hasPendingCurrentWindowChanges() const;
    // The pending value, or the current value when the option has no change.
    QVariant value(const QString& id) const;
    // Changes a value as the user would, but without its edited function.
    void setValue(const QString& id, const QVariant& value);
    // Reads the current values again and keeps the pending changes.
    void refresh();
    // Refreshes once, after the current event.
    void scheduleRefresh();
    void showOption(const QString& id);
    void showPage(const QString& id);
    // Says that the dialog keeps showing another window, because that window
    // has changes waiting.
    void setOtherWindowNoteVisible(bool visible);
    bool isOtherWindowNoteVisible() const;

    // Menu text without the mnemonic marks and the trailing ellipsis.
    static QString plainText(const QString& menuText);
    // A hint that says that only the current window uses a setting. The
    // dialog keeps its color readable.
    static QLabel* createCurrentWindowHint(QWidget* parent, const QList<QWidget*>& controls);
    // The tooltip of a current window hint.
    static QString currentWindowExplanation();
    // A note in the hint color, for the bottom of a group.
    static QLabel* createFootnote(const QString& text, QWidget* parent);

public slots:
    void apply();
    void accept() override;
    void reject() override;
    // Drops all pending changes, for example after the settings were reset.
    void discardPendingChanges();

signals:
    // After Apply, or after the pending changes were dropped without closing.
    void pendingChangesCleared();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct OptionWidgets {
        QLabel* label = nullptr;
        QCheckBox* check = nullptr;
        QComboBox* combo = nullptr;
        QLabel* valueLabel = nullptr;
        QPushButton* button = nullptr;
        QWidget* field = nullptr;
    };

    struct OptionPosition {
        int section = 0;
        int page = 0;
        int option = 0;
    };

    struct PageWidget {
        int section = 0;
        int page = 0;
        QPointer<SettingsPageWidget> widget;
    };

    const Option* findOption(const QString& id) const;
    void closeForDestroyedTarget();
    bool isModified(const Option& option) const;
    void rebuild();
    void retranslateFixedTexts();
    QWidget* createPage(int sectionIndex, int pageIndex);
    void editValue(const QString& id, const QVariant& value, bool runEdited);
    void updateOption(const Option& option);
    void updatePageWidgets();
    void updateHintColors();
    void updateButtons();
    void applySearch();
    void selectSection(int index);
    void focusFirstMatch();
    void showPosition(int section, int page);
    // Asks what to do with pending changes. Returns false to keep the dialog open.
    bool confirmClose();

    QPointer<QObject> m_target;
    Contents m_contents;
    QStringList m_shape;
    QHash<QString, QVariant> m_pending;
    QHash<QString, OptionPosition> m_positions;
    QHash<QString, OptionWidgets> m_widgets;
    QList<PageWidget> m_pageWidgets;
    QStringList m_matches;
    bool m_updating = false;
    bool m_refreshScheduled = false;

    QLineEdit* m_search;
    QListWidget* m_sectionList;
    QLabel* m_otherWindowNote;
    QLabel* m_sectionTitle;
    QStackedWidget* m_sectionPages;
    QWidget* m_noMatches;
    QList<QTabWidget*> m_tabs;
    QDialogButtonBox* m_buttons;
};

#endif // GUI_SETTINGSDIALOG_H
