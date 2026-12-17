// SPDX-FileCopyrightText: 2014, 2016, 2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/docks/manualwidget.h"

#include "core/help/manualserver.h"
#include "gui/theme/oklchutils.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/uiconfig.h"

#include <QApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextFrame>
#include <QVBoxLayout>
#include <QtMath>

namespace {

const QColor DefaultBackground(0xff, 0xff, 0xff);
const QColor DefaultForeground(0x1f, 0x23, 0x28);
const QColor DefaultLink(0x09, 0x69, 0xda);
constexpr qreal TextColumnCharacters = 80;
// The main guide pages need this much to show without a horizontal scroll bar.
constexpr qreal ComfortableColumnCharacters = 68;
constexpr qreal MinimumSideCharacters = 2.5;
constexpr double MinimumTextContrast = 4.5;

const QStringList& syntaxRoles()
{
    static const QStringList roles {
        QStringLiteral("number"), QStringLiteral("function"), QStringLiteral("variable"),
        QStringLiteral("operator"), QStringLiteral("parens"), QStringLiteral("separator"),
        QStringLiteral("unit"), QStringLiteral("result"), QStringLiteral("comment")
    };
    return roles;
}

QColor mixColors(const QColor& color, const QColor& background, double amount)
{
    return QColor::fromRgbF(color.redF() * amount + background.redF() * (1 - amount),
                            color.greenF() * amount + background.greenF() * (1 - amount),
                            color.blueF() * amount + background.blueF() * (1 - amount));
}

void applyPagePalette(QTextBrowser* browser, const ManualWidget::ThemeColors& colors)
{
    const QColor background = colors.background.isValid() ? colors.background : DefaultBackground;
    const QColor foreground = colors.foreground.isValid() ? colors.foreground : DefaultForeground;
    const QColor link = colors.link.isValid() ? colors.link : DefaultLink;
    QPalette palette = browser->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        palette.setColor(group, QPalette::Base, background);
        palette.setColor(group, QPalette::Window, background);
        palette.setColor(group, QPalette::Text, foreground);
        palette.setColor(group, QPalette::WindowText, foreground);
        palette.setColor(group, QPalette::Link,
                         legibleForegroundForBackground(background, link, MinimumTextContrast));
    }
    browser->setPalette(palette);
    browser->viewport()->setPalette(palette);
}

} // namespace

// Keeps the same line at the top when the text wraps again at another width.
class ReadingBrowser : public QTextBrowser {
public:
    // A position in the text survives another width, unlike a scroll value.
    // The default is the start of the page, with its top margin.
    struct Position {
        int character = -1;
        int offset = 0;
    };

    explicit ReadingBrowser(QWidget* parent);

    Position position() const;
    void setPosition(const Position& position);
    void forgetPosition() { m_topLine = QTextCursor(); }
    // Qt scrolls a hidden page to its section only when the page is shown.
    bool waitsForSection() const { return m_waitsForSection; }

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    virtual void updateTextColumn() {}

    template <typename Change> void keepPosition(Change change);

    bool m_waitsForSection = false;

private:
    void scrollToTopLine();

    // Set until the reader scrolls or another text opens.
    QTextCursor m_topLine;
    int m_topLineOffset = 0;
    bool m_keepTopLine = false;
};

ReadingBrowser::ReadingBrowser(QWidget* parent)
    : QTextBrowser(parent)
{
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        if (!m_keepTopLine)
            forgetPosition();
    });
    // Qt lays out long pages in steps, so the position can become reachable later.
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this]() {
        if (!m_keepTopLine && !m_topLine.isNull())
            scrollToTopLine();
    });
}

ReadingBrowser::Position ReadingBrowser::position() const
{
    if (!m_topLine.isNull())
        return {m_topLine.position(), m_topLineOffset};
    if (verticalScrollBar()->value() == 0)
        return {};
    const QTextCursor topLine = cursorForPosition(QPoint(0, 0));
    return {topLine.position(), cursorRect(topLine).top()};
}

void ReadingBrowser::setPosition(const Position& position)
{
    m_waitsForSection = false;
    if (position.character < 0) {
        verticalScrollBar()->setValue(0);
        forgetPosition();
        return;
    }
    m_topLine = QTextCursor(document());
    m_topLine.setPosition(qMin(position.character, document()->characterCount() - 1));
    m_topLineOffset = position.offset;
    scrollToTopLine();
}

void ReadingBrowser::scrollToTopLine()
{
    const QScopedValueRollback<bool> keepTopLine(m_keepTopLine, true);
    QScrollBar* scrollBar = verticalScrollBar();
    scrollBar->setValue(scrollBar->value() + cursorRect(m_topLine).top() - m_topLineOffset);
}

template <typename Change> void ReadingBrowser::keepPosition(Change change)
{
    if (m_waitsForSection) {
        change();
        return;
    }
    const Position before = position();
    {
        const QScopedValueRollback<bool> keepTopLine(m_keepTopLine, true);
        change();
    }
    setPosition(before);
}

void ReadingBrowser::resizeEvent(QResizeEvent* event)
{
    keepPosition([this, event]() {
        QTextBrowser::resizeEvent(event);
        updateTextColumn();
    });
}

void ReadingBrowser::showEvent(QShowEvent* event)
{
    // The first time, Qt scrolls to the waiting section or to the text cursor.
    keepPosition([this, event]() { QTextBrowser::showEvent(event); });
    m_waitsForSection = false;
}

class ManualBrowser : public ReadingBrowser {
public:
    explicit ManualBrowser(QWidget* parent);

    void applyAppFont();
    void applyStyle(const QHash<QString, QString>& variables);

protected:
    QVariant loadResource(int type, const QUrl& name) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void updateTextColumn() override;

private:
    QHash<QString, QString> m_styleVariables;
};

ManualBrowser::ManualBrowser(QWidget* parent)
    : ReadingBrowser(parent)
{
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(0);
    applyAppFont();
    setOpenLinks(false);
    connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (ManualServer::isManualUrl(url))
            setSource(url);
        else
            QDesktopServices::openUrl(url);
    });
    connect(this, &QTextBrowser::sourceChanged, this, [this](const QUrl& url) {
        // A new page resets the margins, which can move the anchor.
        forgetPosition();
        updateTextColumn();
        if (url.hasFragment())
            scrollToAnchor(url.fragment());
        forgetPosition();
        m_waitsForSection = url.hasFragment() && !isVisible();
    });
}

QVariant ManualBrowser::loadResource(int type, const QUrl& name)
{
    QByteArray content = ManualServer::fileData(document()->baseUrl().resolved(name));
    if (type == QTextDocument::StyleSheetResource && !content.isEmpty())
        content = ManualWidget::resolveStyleVariables(QString::fromUtf8(content), m_styleVariables).toUtf8();
    return content;
}

void ManualBrowser::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Back:
    case Qt::Key_Backspace:
        backward();
        break;
    case Qt::Key_Forward:
        forward();
        break;
    case Qt::Key_Home:
        home();
        break;
    default:
        QTextBrowser::keyPressEvent(event);
        return;
    }
    event->accept();
}

void ManualBrowser::applyAppFont()
{
    QFont font = QApplication::font();
    font.setWeight(QFont::Normal);
    font.setItalic(false);
#ifdef Q_OS_MACOS
    // CoreText font smoothing makes the manual's regular text look heavier.
    font.setStyleStrategy(QFont::NoSubpixelAntialias);
#endif
    setFont(font);
    document()->setIndentWidth(QFontMetricsF(font).averageCharWidth() * 3.2);
    updateTextColumn();
}

void ManualBrowser::applyStyle(const QHash<QString, QString>& variables)
{
    if (variables == m_styleVariables)
        return;
    m_styleVariables = variables;
    if (!source().isValid())
        return;
    // Reload the style sheet while keeping the reading position.
    keepPosition([this]() { reload(); });
}

void ManualBrowser::mouseReleaseEvent(QMouseEvent* ev)
{
    if (ev->button() == Qt::BackButton) {
        ev->accept();
        backward();
    }
    else if (ev->button() == Qt::ForwardButton) {
        ev->accept();
        forward();
    }
    else
        QTextBrowser::mouseReleaseEvent(ev);
}

void ManualBrowser::updateTextColumn()
{
    // Keep lines short enough to read in wide docks.
    const QFontMetricsF metrics(font());
    const qreal characterWidth = metrics.averageCharWidth();
    const qreal side = qMax(characterWidth * MinimumSideCharacters,
                            (viewport()->width() - characterWidth * TextColumnCharacters) / 2);
    QTextFrame* root = document()->rootFrame();
    QTextFrameFormat format = root->frameFormat();
    const qreal top = metrics.height();
    const qreal bottom = metrics.height() * 1.5;
    if (format.leftMargin() == side && format.rightMargin() == side
            && format.topMargin() == top && format.bottomMargin() == bottom)
        return;
    format.setLeftMargin(side);
    format.setRightMargin(side);
    format.setTopMargin(top);
    format.setBottomMargin(bottom);
    root->setFrameFormat(format);
}

bool ManualWidget::ThemeColors::operator==(const ThemeColors& other) const
{
    return background == other.background
        && foreground == other.foreground
        && link == other.link
        && exampleBackground == other.exampleBackground
        && exampleForeground == other.exampleForeground
        && syntax == other.syntax;
}

QHash<QString, QString> ManualWidget::styleVariables(const ThemeColors& colors, const QFont& font)
{
    QHash<QString, QString> variables;
    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    variables.insert(QStringLiteral("code-font"), QStringLiteral("'%1'").arg(fixedFont.family()));
    // Monospaced fonts look larger than the text font at the same size.
    variables.insert(QStringLiteral("code-size"), font.pointSizeF() > 0
        ? QString::number(font.pointSizeF() * 0.9, 'f', 1) + QStringLiteral("pt")
        : QString::number(qMax(1, qRound(font.pixelSize() * 0.9))) + QStringLiteral("px"));

    if (!colors.background.isValid() || !colors.foreground.isValid())
        return variables;

    const QColor& background = colors.background;
    const QColor& text = colors.foreground;
    const QColor link = colors.link.isValid()
        ? legibleForegroundForBackground(background, colors.link, MinimumTextContrast) : text;
    const QColor muted =
        legibleForegroundForBackground(background, mixColors(text, background, 0.64), MinimumTextContrast);
    const QColor warning =
        legibleForegroundForBackground(background, QColor(0xd1, 0x24, 0x2f), MinimumTextContrast);
    const auto set = [&variables](const char* name, const QColor& color) {
        variables.insert(QString::fromLatin1(name), color.name());
    };
    set("page-bg", background);
    set("text", text);
    set("muted", muted);
    set("rule", mixColors(text, background, 0.16));
    set("link", link);
    set("chip-bg", mixColors(text, background, 0.085));
    set("signature-bg", mixColors(text, background, 0.05));
    set("note-bg", mixColors(text, background, 0.045));
    set("note-accent", link);
    set("warning-bg", mixColors(warning, background, 0.10));
    set("warning-accent", warning);

    if (!colors.exampleBackground.isValid())
        return variables;
    const QColor exampleText = colors.exampleForeground.isValid()
        ? colors.exampleForeground : aaForegroundForBackground(colors.exampleBackground);
    set("example-bg", colors.exampleBackground);
    set("example-text", exampleText);
    for (const QString& role : syntaxRoles()) {
        const QColor color = colors.syntax.value(role);
        variables.insert(QStringLiteral("sc-") + role,
                         (color.isValid() ? color : exampleText).name());
    }
    return variables;
}

QString ManualWidget::resolveStyleVariables(const QString& styleSheet,
                                            const QHash<QString, QString>& variables)
{
    static const QRegularExpression rootRule(QStringLiteral(R"(:root\s*\{([^}]*)\})"));
    static const QRegularExpression declaration(QStringLiteral(R"(--([A-Za-z0-9-]+)\s*:\s*([^;]+);)"));
    static const QRegularExpression reference(QStringLiteral(R"(var\(\s*--([A-Za-z0-9-]+)\s*\))"));

    QString source = styleSheet;
    QHash<QString, QString> values;
    const QRegularExpressionMatch root = rootRule.match(source);
    if (root.hasMatch()) {
        const QString declarations = root.captured(1);
        for (auto it = declaration.globalMatch(declarations); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            values.insert(match.captured(1), match.captured(2).trimmed());
        }
        source.remove(root.capturedStart(), root.capturedLength());
    }
    for (auto it = variables.cbegin(); it != variables.cend(); ++it)
        values.insert(it.key(), it.value());

    QString resolved;
    resolved.reserve(source.size());
    qsizetype last = 0;
    for (auto it = reference.globalMatch(source); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        resolved += QStringView(source).mid(last, match.capturedStart() - last);
        // Qt ignores a declaration without a value.
        resolved += values.value(match.captured(1));
        last = match.capturedEnd();
    }
    resolved += QStringView(source).mid(last);
    return resolved;
}

ManualWidget::ManualWidget(QWidget* parent)
    : QWidget(parent),
      m_browser(new ManualBrowser(this)),
      m_results(new ReadingBrowser(this)),
      m_pages(new QStackedWidget(this)),
      m_searchField(new ThemedLineEdit(new QWidget(this))),
      m_findBar(new QWidget(this)),
      m_findField(new ThemedLineEdit(m_findBar)),
      m_findPrevious(new QPushButton(m_findBar)),
      m_findNext(new QPushButton(m_findBar)),
      m_findDone(new QPushButton(m_findBar)),
      m_findStatus(new QLabel(m_findBar))
{
    constexpr int rowPadding = 8;
    constexpr int rowSpacing = UiConfig::DockSearchRowVerticalPadding;
    QWidget* searchRow = m_searchField->parentWidget();
    m_searchField->setClearButtonEnabled(true);
    m_searchField->setObjectName(QStringLiteral("manualSearchField"));
    auto* searchLayout = new QHBoxLayout(searchRow);
    searchLayout->setContentsMargins(rowPadding, rowSpacing, rowPadding, rowSpacing);
    searchLayout->addWidget(m_searchField);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(searchRow);

    // Two rows keep the dock usable when it is narrow.
    auto* find = new QGridLayout(m_findBar);
    find->setContentsMargins(rowPadding, 0, rowPadding, rowSpacing);
    find->setSpacing(rowSpacing);
    find->setColumnStretch(2, 1);
    find->addWidget(m_findField, 0, 0, 1, 3);
    find->addWidget(m_findDone, 0, 3);
    find->addWidget(m_findPrevious, 1, 0);
    find->addWidget(m_findNext, 1, 1);
    find->addWidget(m_findStatus, 1, 2, 1, 2);
    m_findField->setClearButtonEnabled(true);
    m_findField->setObjectName(QStringLiteral("manualFindField"));
    m_findStatus->setObjectName(QStringLiteral("manualFindStatus"));
    m_findBar->hide();
    layout->addWidget(m_findBar);

    m_results->setObjectName(QStringLiteral("manualSearchResults"));
    m_results->setFrameShape(QFrame::NoFrame);
    m_results->setOpenLinks(false);
    m_results->document()->setDocumentMargin(16);
    m_pages->addWidget(m_browser);
    m_pages->addWidget(m_results);
    layout->addWidget(m_pages, 1);
    setFocusProxy(m_browser);
    connect(m_pages, &QStackedWidget::currentChanged, this,
            [this]() { setFocusProxy(m_pages->currentWidget()); });

    applyPagePalette(m_browser, m_themeColors);
    applyPagePalette(m_results, m_themeColors);
    m_browser->applyStyle(styleVariables(m_themeColors, m_browser->font()));
    connect(m_browser, &QTextBrowser::sourceChanged, this, &ManualWidget::hideFind);
    connect(m_results, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        openPage(url);
        m_browser->setFocus();
    });
    connect(m_searchField, &QLineEdit::textChanged, this, &ManualWidget::updateSearchResults);
    setTabOrder(m_searchField, m_browser);

    connect(m_findField, &QLineEdit::textChanged, this, [this]() { findInPage(false, true); });
    connect(m_findField, &QLineEdit::returnPressed, this, [this]() { findInPage(false); });
    connect(m_findPrevious, &QPushButton::clicked, this, [this]() { findInPage(true); });
    connect(m_findNext, &QPushButton::clicked, this, [this]() { findInPage(false); });
    connect(m_findDone, &QPushButton::clicked, this, [this]() {
        hideFind();
        m_browser->setFocus();
    });

    openPage(ManualServer::instance()->homePage());
    retranslateText();
}

QTextBrowser* ManualWidget::browser() const
{
    return m_browser;
}

void ManualWidget::setThemeColors(const ThemeColors& colors)
{
    // Restoring a native dock style also resets these palettes.
    applyPagePalette(m_browser, colors);
    applyPagePalette(m_results, colors);
    if (colors == m_themeColors)
        return;
    m_themeColors = colors;
    m_browser->applyStyle(styleVariables(colors, m_browser->font()));
    updateSearchResults();
}

int ManualWidget::missingContentWidth() const
{
    const qreal characterWidth = QFontMetricsF(m_browser->font()).averageCharWidth();
    const int comfortableWidth =
        qCeil(characterWidth * (ComfortableColumnCharacters + 2 * MinimumSideCharacters))
        + m_browser->verticalScrollBar()->sizeHint().width() + 2 * m_browser->frameWidth();
    return qMax(0, comfortableWidth - m_browser->width());
}

void ManualWidget::openPage(const QUrl& url)
{
    if (!ManualServer::isManualUrl(url))
        return;
    m_searchField->clear();
    m_browser->setSource(url);
}

void ManualWidget::reset()
{
    hideFind();
    m_findField->clear();
    openPage(ManualServer::instance()->homePage());
    m_browser->clearHistory();
}

QJsonObject ManualWidget::state() const
{
    const auto toJson = [](const ReadingBrowser* browser) {
        const ReadingBrowser::Position position = browser->position();
        return QJsonArray{position.character, position.offset};
    };
    QJsonObject state{{QStringLiteral("page"), m_browser->source().toString(QUrl::FullyEncoded)}};
    if (!m_browser->waitsForSection())
        state.insert(QStringLiteral("position"), toJson(m_browser));
    if (!m_shownQuery.isEmpty()) {
        state.insert(QStringLiteral("search"), m_searchField->text());
        state.insert(QStringLiteral("resultsPosition"), toJson(m_results));
    }
    return state;
}

void ManualWidget::restoreState(const QJsonObject& state)
{
    const auto restorePosition = [&state](ReadingBrowser* browser, const QString& key) {
        const QJsonArray position = state.value(key).toArray();
        if (position.size() == 2)
            browser->setPosition({position.at(0).toInt(), position.at(1).toInt()});
    };
    const QUrl saved(state.value(QStringLiteral("page")).toString());
    // The page can be missing in this version or in this language.
    const QUrl page = ManualServer::isManualUrl(saved)
        ? ManualServer::instance()->localizedPage(saved) : QUrl();
    if (page.isValid()) {
        openPage(page);
        restorePosition(m_browser, QStringLiteral("position"));
    }
    m_searchField->setText(state.value(QStringLiteral("search")).toString());
    if (!m_shownQuery.isEmpty())
        restorePosition(m_results, QStringLiteral("resultsPosition"));
}

void ManualWidget::searchManual(const QString& query)
{
    m_searchField->setText(query);
}

void ManualWidget::updateSearchResults()
{
    const QString query = m_searchField->text().simplified();
    const bool sameQuery = query == m_shownQuery;
    m_shownQuery = query;
    if (query.isEmpty()) {
        m_pages->setCurrentWidget(m_browser);
        return;
    }
    hideFind();
    const auto results = ManualServer::instance()->search(query);
    QString html;
    if (results.isEmpty()) {
        html = QStringLiteral("<p>%1</p>").arg(tr("No results found.").toHtmlEscaped());
    } else {
        const QString linkColor = m_results->palette().color(QPalette::Link).name();
        for (const auto& result : results) {
            html += QStringLiteral("<p><b><a style=\"color:%1\" href=\"%2\">%3</a></b>")
                .arg(linkColor, result.url.toString(QUrl::FullyEncoded).toHtmlEscaped(),
                     result.title.toHtmlEscaped());
            if (result.page != result.title)
                html += QStringLiteral("<br><small>%1</small>").arg(result.page.toHtmlEscaped());
            if (!result.snippet.isEmpty())
                html += QStringLiteral("<br>%1").arg(result.snippet.toHtmlEscaped());
            html += QStringLiteral("</p>");
        }
    }
    // A new style or language shows the same search again.
    const ReadingBrowser::Position readingPosition = m_results->position();
    m_results->forgetPosition();
    m_results->setHtml(html);
    if (sameQuery)
        m_results->setPosition(readingPosition);
    m_pages->setCurrentWidget(m_results);
}

void ManualWidget::showFind()
{
    m_searchField->clear();
    if (m_findBar->isHidden()) {
        m_findBar->show();
        findInPage(false, true);
    }
    m_findField->setFocus();
    m_findField->selectAll();
}

void ManualWidget::hideFind()
{
    if (m_findBar->isHidden())
        return;
    m_findBar->hide();
    m_findMatch = QTextCursor();
    m_browser->setExtraSelections({});
}

void ManualWidget::findInPage(bool backward, bool restart)
{
    if (m_findBar->isHidden())
        return;
    const QString query = m_findField->text();
    m_findNext->setEnabled(!query.isEmpty());
    m_findPrevious->setEnabled(!query.isEmpty());

    QTextCursor match;
    if (!query.isEmpty()) {
        const QTextCursor start = restart || m_findMatch.isNull()
            ? m_browser->cursorForPosition(QPoint(1, 1)) : m_findMatch;
        const QTextDocument* document = m_browser->document();
        const QTextDocument::FindFlags flags = backward ? QTextDocument::FindBackward
                                                        : QTextDocument::FindFlags{};
        match = document->find(query, start, flags);
        if (match.isNull()) {
            const int wrap = backward ? document->characterCount() - 1 : 0;
            match = document->find(query, wrap, flags);
        }
    }
    m_findStatus->setText(!query.isEmpty() && match.isNull() ? tr("No matches") : QString());
    m_findMatch = match;
    if (match.isNull()) {
        m_browser->setExtraSelections({});
        return;
    }
    QTextEdit::ExtraSelection highlight;
    highlight.cursor = match;
    highlight.format.setBackground(m_browser->palette().brush(QPalette::Highlight));
    highlight.format.setForeground(m_browser->palette().brush(QPalette::HighlightedText));
    m_browser->setExtraSelections({highlight});
    match.setPosition(match.selectionStart());
    m_browser->setTextCursor(match);
    m_browser->ensureCursorVisible();
}

void ManualWidget::retranslateText()
{
    m_searchField->setPlaceholderText(tr("Search"));
    m_searchField->setAccessibleName(tr("Search"));
    m_findField->setPlaceholderText(tr("Find on this page"));
    m_findField->setAccessibleName(tr("Find on this page"));
    m_findPrevious->setText(tr("Previous"));
    m_findNext->setText(tr("Next"));
    m_findDone->setText(tr("Done"));
}

void ManualWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        auto* manual = ManualServer::instance();
        const QUrl current = m_browser->source();
        const QUrl localized = manual->localizedPage(current);
        if (localized != current && localized.isValid()) {
            m_browser->setSource(manual->homePage());
            m_browser->clearHistory();
            if (localized != m_browser->source())
                m_browser->setSource(localized);
        }
        retranslateText();
        updateSearchResults();
    } else if (event->type() == QEvent::ApplicationFontChange) {
        m_browser->applyAppFont();
        m_browser->applyStyle(styleVariables(m_themeColors, m_browser->font()));
    }
}

bool ManualWidget::reservesKey(const QKeyEvent* event)
{
    return event->matches(QKeySequence::Find) || event->matches(QKeySequence::FindNext)
        || event->matches(QKeySequence::FindPrevious) || event->matches(QKeySequence::Copy)
        || event->matches(QKeySequence::SelectAll);
}

bool ManualWidget::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride && reservesKey(static_cast<QKeyEvent*>(event))) {
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void ManualWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Find)) {
        showFind();
    } else if (event->matches(QKeySequence::FindNext)) {
        findInPage(false);
    } else if (event->matches(QKeySequence::FindPrevious)) {
        findInPage(true);
    } else if (event->key() == Qt::Key_Escape) {
        if (!m_findBar->isHidden()) {
            hideFind();
            m_browser->setFocus();
        } else if (!m_searchField->text().isEmpty()) {
            m_searchField->clear();
            m_browser->setFocus();
        } else {
            emit closeRequested();
        }
    } else {
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}
