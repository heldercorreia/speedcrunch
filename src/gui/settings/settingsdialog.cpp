// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/settings/settingsdialog.h"

#include "base/unicodechars.h"
#include "gui/input/keybindings.h"
#include "gui/theme/oklchutils.h"
#include "gui/theme/uiconfig.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <optional>
#include <utility>

namespace {

QStringList searchWords(const QString& text)
{
    return text.simplified().split(UnicodeChars::Space, Qt::SkipEmptyParts);
}

bool containsAllWords(const QString& text, const QStringList& words)
{
    for (const QString& word : words) {
        if (!text.contains(word, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

bool containsAnyWord(const QString& text, const QStringList& words)
{
    for (const QString& word : words) {
        if (text.contains(word, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// Labels, check boxes, buttons and tabs would take "&" as a mnemonic mark.
QString withoutMnemonics(const QString& text)
{
    return QString(text).replace(QLatin1Char('&'), QLatin1String("&&"));
}

QString optionText(const SettingsDialog::Option& option)
{
    QStringList parts = {option.label, option.toolTip, option.buttonText};
    parts.append(option.choices);
    return SettingsDialog::plainText(parts.join(UnicodeChars::Space));
}

// Marks a widget that matches the search. The bold text keeps the mark clear
// without its color.
void setHighlighted(QWidget* widget, bool highlighted)
{
    if (widget == nullptr)
        return;
    if (!highlighted) {
        widget->setAutoFillBackground(false);
        widget->setPalette(QPalette());
        widget->setFont(QFont());
        return;
    }
    QPalette palette = widget->parentWidget() ? widget->parentWidget()->palette() : widget->palette();
    palette.setColor(QPalette::Window, palette.color(QPalette::Highlight));
    palette.setColor(QPalette::WindowText, palette.color(QPalette::HighlightedText));
    widget->setPalette(palette);
    widget->setAutoFillBackground(true);
    QFont font = widget->parentWidget() ? widget->parentWidget()->font() : widget->font();
    font.setBold(true);
    widget->setFont(font);
}

// Dimmer than normal text, but still easy to read.
QColor hintTextColor(const QPalette& palette)
{
    const QColor background = palette.color(QPalette::Window);
    const QColor text = palette.color(QPalette::WindowText);
    const QColor mixed = QColor::fromRgbF((text.redF() * 2 + background.redF()) / 3,
                                          (text.greenF() * 2 + background.greenF()) / 3,
                                          (text.blueF() * 2 + background.blueF()) / 3);
    return legibleForegroundForBackground(background, mixed, UiConfig::HintTextMinimumContrast);
}

} // namespace

bool SettingsPageWidget::matchesSearch(const QString& text, const QStringList& words,
                                       const QString& context)
{
    return !words.isEmpty() && containsAnyWord(text, words)
        && containsAllWords(context + UnicodeChars::Space + text, words);
}

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , m_search(new QLineEdit(this))
    , m_sectionList(new QListWidget(this))
    , m_otherWindowNote(new QLabel(this))
    , m_sectionTitle(new QLabel(this))
    , m_sectionPages(new QStackedWidget(this))
    , m_noMatches(new QWidget(this))
    , m_buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply
                                     | QDialogButtonBox::Cancel | QDialogButtonBox::Help, this))
{
    setObjectName(QStringLiteral("SettingsDialog"));
    // The theme and shortcut pages need this room.
    resize(960, 640);
    setMinimumSize(640, 420);

    m_search->setObjectName(QStringLiteral("SettingsSearch"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    m_sectionList->setObjectName(QStringLiteral("SettingsSections"));
    m_sectionList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_otherWindowNote->setObjectName(QStringLiteral("SettingsOtherWindowNote"));
    m_otherWindowNote->setWordWrap(true);
    m_otherWindowNote->setFrameShape(QFrame::StyledPanel);
    m_otherWindowNote->setMargin(style()->pixelMetric(QStyle::PM_LayoutTopMargin) / 2);
    m_otherWindowNote->hide();
    m_sectionTitle->setObjectName(QStringLiteral("SettingsSectionTitle"));
    QFont titleFont = m_sectionTitle->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.3);
    m_sectionTitle->setFont(titleFont);
    m_sectionPages->setObjectName(QStringLiteral("SettingsPages"));
    m_sectionPages->addWidget(m_noMatches);
    m_buttons->setObjectName(QStringLiteral("SettingsButtons"));
    for (QAbstractButton* button : m_buttons->buttons()) {
        if (auto* pushButton = qobject_cast<QPushButton*>(button))
            pushButton->setAutoDefault(false);
    }
    // The search field handles Return itself, so it does not close the dialog.
    m_buttons->button(QDialogButtonBox::Ok)->setDefault(true);

    auto* left = new QVBoxLayout;
    left->addWidget(m_search);
    left->addWidget(m_sectionList, 1);
    auto* right = new QVBoxLayout;
    right->addWidget(m_sectionTitle);
    right->addWidget(m_sectionPages, 1);
    auto* body = new QHBoxLayout;
    body->addLayout(left);
    body->addLayout(right, 1);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_otherWindowNote);
    layout->addLayout(body, 1);
    layout->addWidget(m_buttons);

    connect(m_search, &QLineEdit::textChanged, this, &SettingsDialog::applySearch);
    connect(m_sectionList, &QListWidget::currentRowChanged, this, &SettingsDialog::selectSection);
    connect(m_buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked,
            this, &SettingsDialog::apply);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    connect(m_buttons, &QDialogButtonBox::helpRequested, this, [this]() {
        if (m_contents.showHelp)
            m_contents.showHelp();
    });
    // The search field has no label, so give it the usual Find shortcut.
    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        m_search->setFocus(Qt::ShortcutFocusReason);
        m_search->selectAll();
    });

    retranslateFixedTexts();
    updateButtons();
}

QLabel* SettingsDialog::createCurrentWindowHint(QWidget* parent, const QList<QWidget*>& controls)
{
    auto* hint = new QLabel(tr("Current window only"), parent);
    hint->setObjectName(QStringLiteral("SettingsCurrentWindowHint"));
    const QString explanation = currentWindowExplanation();
    hint->setToolTip(explanation);
    // Screen readers do not read the hint next to the controls.
    for (QWidget* control : controls)
        control->setAccessibleDescription(explanation);
    return hint;
}

QString SettingsDialog::currentWindowExplanation()
{
    return tr("Only the current window uses this setting. Other windows keep their own.");
}

QLabel* SettingsDialog::createFootnote(const QString& text, QWidget* parent)
{
    auto* footnote = new QLabel(text, parent);
    footnote->setObjectName(QStringLiteral("SettingsFootnote"));
    footnote->setWordWrap(true);
    return footnote;
}

QString SettingsDialog::plainText(const QString& menuText)
{
    QString text = KeyBindings::plainText(menuText).trimmed();
    if (text.endsWith(QLatin1String("...")))
        text.chop(3);
    else if (text.endsWith(UnicodeChars::HorizontalEllipsis))
        text.chop(1);
    return text.trimmed();
}

void SettingsDialog::setContents(QObject* target, const Contents& contents)
{
    const bool targetChanged = m_target != target;
    if (targetChanged) {
        // Drop the changes that belong to the previous window.
        for (const Section& section : std::as_const(m_contents.sections)) {
            for (const Page& page : section.pages) {
                for (const Option& option : page.options) {
                    if (option.currentWindowOnly)
                        m_pending.remove(option.id);
                }
            }
        }
        if (m_target)
            disconnect(m_target, &QObject::destroyed, this, &SettingsDialog::closeForDestroyedTarget);
        m_target = target;
        // The options call into the target, so they cannot outlive it.
        if (target)
            connect(target, &QObject::destroyed, this, &SettingsDialog::closeForDestroyedTarget);
        setOtherWindowNoteVisible(false);
    }

    QStringList shape;
    for (const Section& section : contents.sections) {
        shape.append(section.title);
        for (const Page& page : section.pages) {
            shape.append(page.title + UnicodeChars::Space + page.id);
            for (const Option& option : page.options)
                shape.append(option.id + UnicodeChars::Space + optionText(option));
        }
    }
    m_contents = contents;
    // Pending values of options that no longer exist cannot be applied.
    for (auto pending = m_pending.begin(); pending != m_pending.end();) {
        if (findOption(pending.key()) == nullptr)
            pending = m_pending.erase(pending);
        else
            ++pending;
    }
    retranslateFixedTexts();
    if (shape != m_shape) {
        m_shape = shape;
        rebuild();
        return;
    }
    // Keep the page widgets and their pending changes, but give them what
    // they need from the window that the dialog shows now.
    for (const PageWidget& page : std::as_const(m_pageWidgets)) {
        const auto& bind = m_contents.sections.at(page.section).pages.at(page.page).bind;
        if (!page.widget)
            continue;
        if (bind)
            bind(page.widget);
        if (targetChanged)
            page.widget->targetChanged();
    }
    refresh();
}

QObject* SettingsDialog::target() const
{
    return m_target;
}

const SettingsDialog::Option* SettingsDialog::findOption(const QString& id) const
{
    for (const Section& section : m_contents.sections) {
        for (const Page& page : section.pages) {
            for (const Option& option : page.options) {
                if (option.id == id)
                    return &option;
            }
        }
    }
    return nullptr;
}

bool SettingsDialog::isModified(const Option& option) const
{
    if (!m_target || !option.apply || !option.value)
        return false;
    const auto pending = m_pending.constFind(option.id);
    return pending != m_pending.cend() && *pending != option.value();
}

bool SettingsDialog::hasPendingChanges() const
{
    if (!m_target)
        return false;
    if (hasPendingCurrentWindowChanges())
        return true;
    for (const Section& section : m_contents.sections) {
        for (const Page& page : section.pages) {
            for (const Option& option : page.options) {
                if (isModified(option))
                    return true;
            }
        }
    }
    for (const PageWidget& page : m_pageWidgets) {
        if (page.widget && page.widget->hasPendingChanges())
            return true;
    }
    return false;
}

bool SettingsDialog::hasPendingCurrentWindowChanges() const
{
    for (const Section& section : m_contents.sections) {
        for (const Page& page : section.pages) {
            for (const Option& option : page.options) {
                if (option.currentWindowOnly && isModified(option))
                    return true;
            }
        }
    }
    for (const PageWidget& page : m_pageWidgets) {
        if (page.widget && page.widget->hasPendingCurrentWindowChanges())
            return true;
    }
    return false;
}

QVariant SettingsDialog::value(const QString& id) const
{
    const auto pending = m_pending.constFind(id);
    if (pending != m_pending.cend())
        return *pending;
    const Option* option = findOption(id);
    if (option == nullptr || !option->value || !m_target)
        return QVariant();
    return option->value();
}

void SettingsDialog::setValue(const QString& id, const QVariant& value)
{
    editValue(id, value, false);
}

void SettingsDialog::editValue(const QString& id, const QVariant& value, bool runEdited)
{
    const Option* option = findOption(id);
    if (option == nullptr || !m_target)
        return;
    m_pending.insert(id, value);
    if (runEdited && option->edited) {
        // Copy it, because the function can replace the contents.
        const auto edited = option->edited;
        edited(this, value);
    }
    // Other options can depend on this value, for example to be enabled.
    {
        const QScopedValueRollback<bool> updating(m_updating, true);
        for (const Section& section : std::as_const(m_contents.sections)) {
            for (const Page& page : section.pages) {
                for (const Option& other : page.options)
                    updateOption(other);
            }
        }
    }
    updatePageWidgets();
    updateButtons();
}

void SettingsDialog::refresh()
{
    m_refreshScheduled = false;
    if (!m_target)
        return;
    {
        const QScopedValueRollback<bool> updating(m_updating, true);
        for (const Section& section : std::as_const(m_contents.sections)) {
            for (const Page& page : section.pages) {
                for (const Option& option : page.options)
                    updateOption(option);
            }
        }
        for (const PageWidget& page : std::as_const(m_pageWidgets)) {
            if (page.widget)
                page.widget->refresh();
        }
    }
    updatePageWidgets();
    updateButtons();
}

void SettingsDialog::scheduleRefresh()
{
    if (m_refreshScheduled)
        return;
    m_refreshScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_refreshScheduled)
            refresh();
    });
}

void SettingsDialog::updateOption(const Option& option)
{
    const auto found = m_widgets.constFind(option.id);
    if (found == m_widgets.cend())
        return;
    const OptionWidgets& widgets = *found;
    const QVariant current = value(option.id);
    switch (option.kind) {
    case Option::Kind::Toggle: {
        const QSignalBlocker blocker(widgets.check);
        widgets.check->setChecked(current.toBool());
        break;
    }
    case Option::Kind::Choice: {
        const QSignalBlocker blocker(widgets.combo);
        widgets.combo->setCurrentIndex(current.toInt());
        break;
    }
    case Option::Kind::Picker:
    case Option::Kind::Command:
        if (widgets.valueLabel != nullptr) {
            widgets.valueLabel->setText(option.valueText ? option.valueText(current) : QString());
            if (option.valueFont)
                widgets.valueLabel->setFont(option.valueFont(current));
        }
        break;
    }
    const bool enabled = !option.enabled || option.enabled(*this);
    if (widgets.label != nullptr)
        widgets.label->setEnabled(enabled);
    widgets.field->setEnabled(enabled);
}

void SettingsDialog::updatePageWidgets()
{
    for (const PageWidget& page : std::as_const(m_pageWidgets)) {
        if (page.widget)
            page.widget->updateFromDialog(*this);
    }
}

void SettingsDialog::updateHintColors()
{
    // Page widgets make hints too.
    auto hints = findChildren<QLabel*>(QStringLiteral("SettingsCurrentWindowHint"));
    hints += findChildren<QLabel*>(QStringLiteral("SettingsFootnote"));
    for (QLabel* hint : std::as_const(hints)) {
        QPalette palette = hint->parentWidget()->palette();
        palette.setColor(QPalette::WindowText, hintTextColor(palette));
        hint->setPalette(palette);
    }
}

void SettingsDialog::updateButtons()
{
    m_buttons->button(QDialogButtonBox::Apply)->setEnabled(hasPendingChanges());
    m_buttons->button(QDialogButtonBox::Help)->setVisible(bool(m_contents.showHelp));
}

void SettingsDialog::apply()
{
    if (!m_target) {
        m_pending.clear();
        return;
    }
    // Collect the changes first. Applying one can replace the contents.
    QList<std::pair<std::function<void(const QVariant&)>, QVariant>> changes;
    for (const Section& section : std::as_const(m_contents.sections)) {
        for (const Page& page : section.pages) {
            for (const Option& option : page.options) {
                if (isModified(option))
                    changes.append({option.apply, m_pending.value(option.id)});
            }
        }
    }
    const QList<PageWidget> pages = m_pageWidgets;
    m_pending.clear();
    const QPointer<SettingsDialog> guard(this);
    for (const auto& change : std::as_const(changes)) {
        change.first(change.second);
        if (!guard)
            return;
    }
    // Show the first page that keeps its changes, so the user sees why.
    std::optional<std::pair<int, int>> failedPage;
    for (const PageWidget& page : std::as_const(pages)) {
        if (page.widget && page.widget->hasPendingChanges() && !page.widget->applyChanges()
                && !failedPage) {
            failedPage = std::make_pair(page.section, page.page);
        }
        if (!guard)
            return;
    }
    refresh();
    if (failedPage)
        showPosition(failedPage->first, failedPage->second);
    if (!hasPendingChanges())
        emit pendingChangesCleared();
}

void SettingsDialog::accept()
{
    const QPointer<SettingsDialog> guard(this);
    apply();
    // A page can keep changes it could not apply, such as a shortcut conflict.
    if (guard && !hasPendingChanges())
        QDialog::accept();
}

void SettingsDialog::reject()
{
    m_pending.clear();
    for (const PageWidget& page : std::as_const(m_pageWidgets)) {
        if (page.widget)
            page.widget->discardChanges();
    }
    QDialog::reject();
}

void SettingsDialog::closeForDestroyedTarget()
{
    // Discard callbacks read the target window, which has lost its controls.
    m_target.clear();
    m_pending.clear();
    QDialog::reject();
}

void SettingsDialog::discardPendingChanges()
{
    m_pending.clear();
    for (const PageWidget& page : std::as_const(m_pageWidgets)) {
        if (page.widget)
            page.widget->discardChanges();
    }
    refresh();
    emit pendingChangesCleared();
}

bool SettingsDialog::confirmClose()
{
    if (!hasPendingChanges())
        return true;
    QMessageBox box(QMessageBox::Question, windowTitle(), tr("Apply the changes before closing?"),
                    QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.setDefaultButton(QMessageBox::Apply);
    box.setEscapeButton(QMessageBox::Cancel);
    const QPointer<SettingsDialog> guard(this);
    const int answer = box.exec();
    if (!guard || answer == QMessageBox::Cancel)
        return false;
    if (answer == QMessageBox::Apply) {
        apply();
        if (!guard)
            return false;
        return !hasPendingChanges();
    }
    return true;
}

void SettingsDialog::setOtherWindowNoteVisible(bool visible)
{
    m_otherWindowNote->setVisible(visible);
}

bool SettingsDialog::isOtherWindowNoteVisible() const
{
    return !m_otherWindowNote->isHidden();
}

void SettingsDialog::retranslateFixedTexts()
{
    setWindowTitle(m_contents.title.isEmpty() ? tr("Settings") : m_contents.title);
    m_search->setPlaceholderText(tr("Search"));
    m_search->setAccessibleName(tr("Search settings"));
    m_otherWindowNote->setText(
        tr("These settings belong to another SpeedCrunch window, which has changes waiting. "
           "Apply or cancel them to see the settings of the window you used last."));
    if (m_sectionList->currentRow() < 0)
        m_sectionTitle->setText(tr("No matching settings"));
}

void SettingsDialog::rebuild()
{
    const int previousSection = qMax(0, m_sectionList->currentRow());
    const int previousTab = previousSection < m_tabs.size()
        ? m_tabs.at(previousSection)->currentIndex() : 0;

    {
        const QSignalBlocker blocker(m_sectionList);
        m_sectionList->clear();
    }
    for (QTabWidget* tabs : std::as_const(m_tabs)) {
        m_sectionPages->removeWidget(tabs);
        tabs->deleteLater();
    }
    m_tabs.clear();
    m_widgets.clear();
    m_positions.clear();
    m_pageWidgets.clear();

    for (int sectionIndex = 0; sectionIndex < m_contents.sections.size(); ++sectionIndex) {
        const Section& section = m_contents.sections.at(sectionIndex);
        auto* item = new QListWidgetItem(section.title);
        item->setSizeHint(QSize(0, m_sectionList->fontMetrics().height() * 2));
        m_sectionList->addItem(item);
        auto* tabs = new QTabWidget(m_sectionPages);
        tabs->setObjectName(QStringLiteral("SettingsTabs"));
        // A section with one page of the same name shows no tab, so the name
        // shows only once. A page with a name of its own shows its tab.
        const bool ownPageName = section.pages.size() == 1
            && withoutMnemonics(section.pages.constFirst().title) != withoutMnemonics(section.title);
        tabs->setTabBarAutoHide(!ownPageName);
        for (int pageIndex = 0; pageIndex < section.pages.size(); ++pageIndex)
            tabs->addTab(createPage(sectionIndex, pageIndex),
                         withoutMnemonics(section.pages.at(pageIndex).title));
        m_sectionPages->insertWidget(sectionIndex, tabs);
        m_tabs.append(tabs);
    }

    // Fit the list to the longest section title, with room for the frame.
    const int frame = m_sectionList->frameWidth() * 2;
    const int scrollBar = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, m_sectionList);
    const int listWidth = qMax(180, m_sectionList->sizeHintForColumn(0) + frame + scrollBar);
    m_sectionList->setFixedWidth(listWidth);
    m_search->setFixedWidth(listWidth);

    if (!m_tabs.isEmpty()) {
        const int section = qMin(previousSection, m_tabs.size() - 1);
        m_tabs.at(section)->setCurrentIndex(qMin(previousTab, m_tabs.at(section)->count() - 1));
        m_sectionList->setCurrentRow(section);
    }
    updateHintColors();
    applySearch();
    refresh();
}

QWidget* SettingsDialog::createPage(int sectionIndex, int pageIndex)
{
    const Page& page = m_contents.sections.at(sectionIndex).pages.at(pageIndex);
    auto* content = new QWidget;
    auto* contentLayout = new QVBoxLayout(content);
    const int groupSpacing = style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing) * 2;

    SettingsPageWidget* pageWidget = nullptr;
    if (page.widget) {
        pageWidget = page.widget();
        pageWidget->setParent(content);
        connect(pageWidget, &SettingsPageWidget::pendingChangesChanged,
                this, &SettingsDialog::updateButtons);
        connect(pageWidget, &SettingsPageWidget::showRequested, this,
                [this, sectionIndex, pageIndex]() { showPosition(sectionIndex, pageIndex); });
        m_pageWidgets.append({sectionIndex, pageIndex, pageWidget});
        if (page.bind)
            page.bind(pageWidget);
    }
    // The widget itself, or the group around it.
    QWidget* pageBlock = pageWidget;
    if (pageWidget != nullptr && !page.widgetGroupTitle.isEmpty()) {
        auto* group = new QGroupBox(withoutMnemonics(page.widgetGroupTitle), content);
        auto* groupLayout = new QVBoxLayout(group);
        groupLayout->addWidget(pageWidget);
        pageBlock = group;
    }
    if (pageWidget != nullptr && page.widgetFirst) {
        contentLayout->addWidget(pageBlock, page.scrolls ? 0 : 1);
        if (!page.options.isEmpty())
            contentLayout->addSpacing(groupSpacing);
    }
    QFormLayout* form = nullptr;
    for (int optionIndex = 0; optionIndex < page.options.size(); ++optionIndex) {
        const Option& option = page.options.at(optionIndex);
        if (form == nullptr || !option.groupTitle.isEmpty()) {
            form = new QFormLayout;
            form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
            if (option.groupTitle.isEmpty()) {
                contentLayout->addLayout(form);
            } else {
                auto* group = new QGroupBox(withoutMnemonics(option.groupTitle), content);
                group->setLayout(form);
                contentLayout->addWidget(group);
            }
        }
        m_positions.insert(option.id, {sectionIndex, pageIndex, optionIndex});
        OptionWidgets widgets;
        auto* field = new QWidget(form->parentWidget());
        auto* fieldLayout = new QHBoxLayout(field);
        fieldLayout->setContentsMargins(0, 0, 0, 0);
        widgets.field = field;
        QWidget* focusTarget = nullptr;
        const QString id = option.id;

        switch (option.kind) {
        case Option::Kind::Toggle: {
            widgets.check = new QCheckBox(withoutMnemonics(option.label), field);
            widgets.check->setToolTip(option.toolTip);
            // The macOS style lays a check box out smaller than it draws, which
            // would cut the end of its text inside the field.
            widgets.check->setAttribute(Qt::WA_LayoutUsesWidgetRect);
            connect(widgets.check, &QCheckBox::toggled, this, [this, id](bool checked) {
                if (!m_updating)
                    editValue(id, checked, true);
            });
            fieldLayout->addWidget(widgets.check);
            focusTarget = widgets.check;
            break;
        }
        case Option::Kind::Choice: {
            widgets.combo = new QComboBox(field);
            widgets.combo->addItems(option.choices);
            widgets.combo->setToolTip(option.toolTip);
            if (auto* model = qobject_cast<QStandardItemModel*>(widgets.combo->model())) {
                for (int index : option.unselectableChoices) {
                    if (QStandardItem* item = model->item(index))
                        item->setEnabled(false);
                }
            }
            connect(widgets.combo, &QComboBox::currentIndexChanged, this, [this, id](int index) {
                if (!m_updating && index >= 0)
                    editValue(id, index, true);
            });
            fieldLayout->addWidget(widgets.combo);
            focusTarget = widgets.combo;
            break;
        }
        case Option::Kind::Picker:
        case Option::Kind::Command: {
            if (option.valueText) {
                widgets.valueLabel = new QLabel(field);
                widgets.valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
                fieldLayout->addWidget(widgets.valueLabel);
            }
            widgets.button = new QPushButton(withoutMnemonics(option.buttonText), field);
            widgets.button->setToolTip(option.toolTip);
            widgets.button->setAutoDefault(false);
            if (option.kind == Option::Kind::Picker) {
                connect(widgets.button, &QPushButton::clicked, this, [this, id]() {
                    const Option* option = findOption(id);
                    if (option == nullptr || !option->pick || !m_target)
                        return;
                    const auto pick = option->pick;
                    const QPointer<SettingsDialog> guard(this);
                    const QVariant picked = pick(this, value(id));
                    if (guard && picked.isValid())
                        editValue(id, picked, true);
                });
            } else {
                connect(widgets.button, &QPushButton::clicked, this, [this, id]() {
                    const Option* option = findOption(id);
                    if (option == nullptr || !option->run || !m_target)
                        return;
                    const auto run = option->run;
                    const QPointer<SettingsDialog> guard(this);
                    run();
                    // The dialog can change other settings too.
                    if (guard)
                        refresh();
                });
            }
            fieldLayout->addWidget(widgets.button);
            focusTarget = widgets.button;
            break;
        }
        }

        if (option.currentWindowOnly) {
            fieldLayout->addSpacing(style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing));
            fieldLayout->addWidget(createCurrentWindowHint(field, {focusTarget}));
        }
        fieldLayout->addStretch();

        if (option.startsGroup && form->rowCount() > 0)
            form->addItem(new QSpacerItem(0, groupSpacing, QSizePolicy::Minimum, QSizePolicy::Fixed));
        if (option.kind == Option::Kind::Toggle || option.label.isEmpty()) {
            // Without a label, check boxes and buttons line up with the fields.
            form->addRow(QString(), field);
        } else {
            widgets.label = new QLabel(tr("%1:").arg(withoutMnemonics(option.label)), form->parentWidget());
            widgets.label->setToolTip(option.toolTip);
            widgets.label->setBuddy(focusTarget);
            form->addRow(widgets.label, field);
        }
        m_widgets.insert(option.id, widgets);
    }

    if (pageWidget != nullptr && !page.widgetFirst) {
        if (!page.options.isEmpty())
            contentLayout->addSpacing(groupSpacing);
        contentLayout->addWidget(pageBlock, page.scrolls ? 0 : 1);
    }
    if (page.scrolls)
        contentLayout->addStretch();

    if (page.widget && !page.scrolls)
        return content;

    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(content);
    // Show the tab page background, not a plain window color.
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    return scroll;
}

void SettingsDialog::selectSection(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        m_sectionPages->setCurrentWidget(m_noMatches);
        m_sectionTitle->setText(tr("No matching settings"));
        return;
    }
    m_sectionPages->setCurrentIndex(index);
    m_sectionTitle->setText(m_contents.sections.at(index).title);
}

void SettingsDialog::applySearch()
{
    const QStringList words = searchWords(m_search->text());
    m_matches.clear();
    int firstVisibleSection = -1;
    for (int sectionIndex = 0; sectionIndex < m_contents.sections.size(); ++sectionIndex) {
        const Section& section = m_contents.sections.at(sectionIndex);
        QTabWidget* tabs = m_tabs.value(sectionIndex);
        if (tabs == nullptr)
            continue;
        int firstVisiblePage = -1;
        for (int pageIndex = 0; pageIndex < section.pages.size(); ++pageIndex) {
            const Page& page = section.pages.at(pageIndex);
            const QString pageText = section.title + UnicodeChars::Space + page.title;
            const bool pageTextMatches = !words.isEmpty() && containsAllWords(pageText, words);
            bool pageMatches = words.isEmpty() || pageTextMatches;
            QString optionContext = pageText;
            for (const Option& option : page.options) {
                if (!option.groupTitle.isEmpty()) {
                    optionContext = pageText + UnicodeChars::Space + option.groupTitle;
                    pageMatches |= !words.isEmpty() && containsAllWords(optionContext, words);
                }
                const bool matches = SettingsPageWidget::matchesSearch(optionText(option), words, optionContext);
                const OptionWidgets widgets = m_widgets.value(option.id);
                setHighlighted(widgets.label ? static_cast<QWidget*>(widgets.label)
                                             : widgets.check, matches);
                if (matches) {
                    m_matches.append(option.id);
                    pageMatches = true;
                }
            }
            for (const PageWidget& pageWidget : std::as_const(m_pageWidgets)) {
                if (pageWidget.section != sectionIndex || pageWidget.page != pageIndex
                        || !pageWidget.widget) {
                    continue;
                }
                // Show the whole page when its title matches.
                if (pageTextMatches || words.isEmpty())
                    pageWidget.widget->search({}, pageText);
                else if (pageWidget.widget->search(words, pageText))
                    pageMatches = true;
            }
            tabs->setTabVisible(pageIndex, pageMatches);
            if (pageMatches && firstVisiblePage < 0)
                firstVisiblePage = pageIndex;
        }
        const bool sectionVisible = firstVisiblePage >= 0;
        m_sectionList->item(sectionIndex)->setHidden(!sectionVisible);
        if (sectionVisible && !tabs->isTabVisible(tabs->currentIndex()))
            tabs->setCurrentIndex(firstVisiblePage);
        if (sectionVisible && firstVisibleSection < 0)
            firstVisibleSection = sectionIndex;
    }

    const int current = m_sectionList->currentRow();
    if (current >= 0 && !m_sectionList->item(current)->isHidden()) {
        selectSection(current);
    } else if (firstVisibleSection >= 0) {
        m_sectionList->setCurrentRow(firstVisibleSection);
    } else {
        const QSignalBlocker blocker(m_sectionList);
        m_sectionList->setCurrentRow(-1);
        selectSection(-1);
    }
}

void SettingsDialog::focusFirstMatch()
{
    const int section = m_sectionList->currentRow();
    if (section < 0 || section >= m_tabs.size())
        return;
    const int page = m_tabs.at(section)->currentIndex();
    for (const QString& id : std::as_const(m_matches)) {
        const OptionPosition position = m_positions.value(id);
        if (position.section != section || position.page != page)
            continue;
        const OptionWidgets widgets = m_widgets.value(id);
        QWidget* target = widgets.check ? static_cast<QWidget*>(widgets.check)
            : widgets.combo ? static_cast<QWidget*>(widgets.combo)
            : widgets.button;
        if (target != nullptr && target->isEnabled()) {
            target->setFocus(Qt::OtherFocusReason);
            return;
        }
    }
    for (const PageWidget& pageWidget : std::as_const(m_pageWidgets)) {
        if (pageWidget.section == section && pageWidget.page == page && pageWidget.widget) {
            pageWidget.widget->focusFirstMatch();
            return;
        }
    }
}

void SettingsDialog::showPosition(int section, int page)
{
    if (section < 0 || section >= m_tabs.size())
        return;
    if (m_sectionList->item(section)->isHidden() || !m_tabs.at(section)->isTabVisible(page))
        m_search->clear();
    m_sectionList->setCurrentRow(section);
    m_tabs.at(section)->setCurrentIndex(page);
}

void SettingsDialog::showOption(const QString& id)
{
    const auto position = m_positions.constFind(id);
    if (position != m_positions.cend())
        showPosition(position->section, position->page);
}

void SettingsDialog::showPage(const QString& id)
{
    for (int section = 0; section < m_contents.sections.size(); ++section) {
        const QList<Page>& pages = m_contents.sections.at(section).pages;
        for (int page = 0; page < pages.size(); ++page) {
            if (!id.isEmpty() && pages.at(page).id == id) {
                showPosition(section, page);
                return;
            }
        }
    }
}

bool SettingsDialog::event(QEvent* event)
{
    switch (event->type()) {
    case QEvent::WindowActivate:
        // Another window may have changed a setting while this dialog was inactive.
        refresh();
        break;
    case QEvent::ShortcutOverride:
        // On macOS, the menu bar would send Close to the window that this dialog
        // shows. Take the key, so it closes this dialog instead.
        if (static_cast<QKeyEvent*>(event)->matches(QKeySequence::Close)) {
            event->accept();
            return true;
        }
        break;
    default:
        break;
    }
    return QDialog::event(event);
}

void SettingsDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateFixedTexts();
    else if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        updateHintColors();
    QDialog::changeEvent(event);
}

void SettingsDialog::closeEvent(QCloseEvent* event)
{
    // Only ask when the user closes the window. The application closes it too,
    // for example when it quits.
    if (event->spontaneous() && !confirmClose()) {
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

void SettingsDialog::keyPressEvent(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Close)) {
        event->accept();
        if (confirmClose())
            reject();
        return;
    }
    QDialog::keyPressEvent(event);
}

bool SettingsDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            focusFirstMatch();
            return true;
        }
        // Escape clears the search first, as in other search fields. Only an
        // empty search lets it cancel the dialog.
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier
                && !m_search->text().isEmpty()) {
            m_search->clear();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
