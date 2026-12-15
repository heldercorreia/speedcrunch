// SPDX-FileCopyrightText: 2014, 2016, 2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/help/manualwindow.h"
#include "gui/theme/oklchutils.h"
#include "core/help/manualserver.h"

#include <QApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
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
constexpr qreal MinimumSideCharacters = 2.5;
constexpr int DefaultHeight = 640;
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

void applyPagePalette(QTextBrowser* browser, const ManualWindow::ThemeColors& colors)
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

class ManualBrowser : public QTextBrowser {
public:
    explicit ManualBrowser(QWidget* parent);

    void applyAppFont();
    void applyStyle(const QHash<QString, QString>& variables);

protected:
    QVariant loadResource(int type, const QUrl& name) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateTextColumn();

    bool m_scrollUpdated = false;
    QHash<QString, QString> m_styleVariables;
};

ManualBrowser::ManualBrowser(QWidget* parent)
    : QTextBrowser(parent)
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
        updateTextColumn();
        if (url.hasFragment())
            scrollToAnchor(url.fragment());
    });
}

QVariant ManualBrowser::loadResource(int type, const QUrl& name)
{
    QByteArray content = ManualServer::fileData(document()->baseUrl().resolved(name));
    if (type == QTextDocument::StyleSheetResource && !content.isEmpty())
        content = ManualWindow::resolveStyleVariables(QString::fromUtf8(content), m_styleVariables).toUtf8();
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

void ManualBrowser::paintEvent(QPaintEvent* event)
{
    // The restored window size can move the anchor before the first paint.
    if (!m_scrollUpdated && source().isValid()) {
        scrollToAnchor(source().fragment());
        m_scrollUpdated = true;
    }
    QTextBrowser::paintEvent(event);
}

void ManualBrowser::resizeEvent(QResizeEvent* event)
{
    QTextBrowser::resizeEvent(event);
    updateTextColumn();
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
    // Reload the style sheet while keeping the reader's scroll position.
    const int scrollPosition = verticalScrollBar()->value();
    reload();
    verticalScrollBar()->setValue(scrollPosition);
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
    // Keep lines short enough to read in wide windows.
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

bool ManualWindow::ThemeColors::operator==(const ThemeColors& other) const
{
    return background == other.background
        && foreground == other.foreground
        && link == other.link
        && exampleBackground == other.exampleBackground
        && exampleForeground == other.exampleForeground
        && syntax == other.syntax;
}

QHash<QString, QString> ManualWindow::styleVariables(const ThemeColors& colors, const QFont& font)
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

QString ManualWindow::resolveStyleVariables(const QString& styleSheet,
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

ManualWindow::ManualWindow(QWidget* parent)
    : QWidget(parent, Qt::Window),
      m_browser(new ManualBrowser(this)),
      m_results(new QTextBrowser(this)),
      m_pages(new QStackedWidget(this)),
      m_searchField(new QLineEdit(this)),
      m_searchButton(new QPushButton(this)),
      m_backButton(new QPushButton(this)),
      m_findBar(new QWidget(this)),
      m_findField(new QLineEdit(m_findBar)),
      m_findPrevious(new QPushButton(m_findBar)),
      m_findNext(new QPushButton(m_findBar)),
      m_findDone(new QPushButton(m_findBar)),
      m_findStatus(new QLabel(m_findBar))
{
    setWindowIcon(QIcon(QStringLiteral(":/speedcrunch.png")));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* search = new QHBoxLayout;
    search->setContentsMargins(8, 6, 8, 6);
    search->addWidget(m_searchField, 1);
    search->addWidget(m_searchButton);
    search->addWidget(m_backButton);
    layout->addLayout(search);
    m_backButton->hide();
    m_searchField->setClearButtonEnabled(true);
    m_searchField->setObjectName(QStringLiteral("manualSearchField"));

    auto* find = new QHBoxLayout(m_findBar);
    find->setContentsMargins(8, 0, 8, 6);
    find->addWidget(m_findField, 1);
    find->addWidget(m_findStatus);
    find->addWidget(m_findPrevious);
    find->addWidget(m_findNext);
    find->addWidget(m_findDone);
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
    m_browser->setFocus();

    applyPagePalette(m_browser, m_themeColors);
    applyPagePalette(m_results, m_themeColors);
    m_browser->applyStyle(styleVariables(m_themeColors, m_browser->font()));
    connect(m_browser, &QTextBrowser::sourceChanged, this, [this]() {
        hideFind();
        updateTitle();
    });
    connect(m_results, &QTextBrowser::anchorClicked, this, &ManualWindow::openPage);

    const auto searchManual = [this]() { this->searchManual(m_searchField->text()); };
    connect(m_searchField, &QLineEdit::returnPressed, this, searchManual);
    connect(m_searchButton, &QPushButton::clicked, this, searchManual);
    connect(m_searchField, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_searchButton->setEnabled(!text.trimmed().isEmpty());
        if (text.isEmpty())
            showDocument();
    });
    m_searchButton->setEnabled(false);
    connect(m_backButton, &QPushButton::clicked, this, [this]() {
        showDocument();
        m_browser->setFocus();
    });

    connect(m_findField, &QLineEdit::textChanged, this, [this]() { findInPage(false, true); });
    connect(m_findField, &QLineEdit::returnPressed, this, [this]() { findInPage(false); });
    connect(m_findPrevious, &QPushButton::clicked, this, [this]() { findInPage(true); });
    connect(m_findNext, &QPushButton::clicked, this, [this]() { findInPage(false); });
    connect(m_findDone, &QPushButton::clicked, this, [this]() {
        hideFind();
        m_browser->setFocus();
    });
    new QShortcut(QKeySequence::Find, this, this, &ManualWindow::showFind);
    new QShortcut(QKeySequence::FindNext, this, [this]() { findInPage(false); });
    new QShortcut(QKeySequence::FindPrevious, this, [this]() { findInPage(true); });

    openPage(ManualServer::instance()->homePage());
    retranslateText();
}

QTextBrowser* ManualWindow::browser() const
{
    return m_browser;
}

void ManualWindow::setThemeColors(const ThemeColors& colors)
{
    if (colors == m_themeColors)
        return;
    m_themeColors = colors;
    applyPagePalette(m_browser, colors);
    applyPagePalette(m_results, colors);
    m_browser->applyStyle(styleVariables(colors, m_browser->font()));
    if (m_pages->currentWidget() == m_results)
        searchManual(m_searchField->text());
}

int ManualWindow::preferredWidth() const
{
    const qreal characterWidth = QFontMetricsF(m_browser->font()).averageCharWidth();
    const int scrollBar = m_browser->verticalScrollBar()->sizeHint().width();
    return qCeil(characterWidth * (TextColumnCharacters + 2 * MinimumSideCharacters))
        + scrollBar + 2 * m_browser->frameWidth();
}

QSize ManualWindow::defaultSize() const
{
    int height = DefaultHeight;
    if (const QScreen* currentScreen = screen())
        height = qMin(height, currentScreen->availableGeometry().height() * 85 / 100);
    return QSize(preferredWidth(), height);
}

void ManualWindow::fitToTextColumn()
{
    if (windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen))
        return;
    const int width = preferredWidth();
    if (this->width() > width)
        resize(width, height());
}

void ManualWindow::openPage(const QUrl& url)
{
    if (!ManualServer::isManualUrl(url))
        return;
    showDocument();
    m_browser->setSource(url);
    m_browser->setFocus();
}

void ManualWindow::searchManual(const QString& query)
{
    if (query.trimmed().isEmpty()) {
        showDocument();
        return;
    }
    hideFind();
    m_searchField->setText(query);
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
    m_results->setHtml(html);
    m_pages->setCurrentWidget(m_results);
    m_backButton->show();
    updateTitle();
}

void ManualWindow::showDocument()
{
    m_pages->setCurrentWidget(m_browser);
    m_backButton->hide();
    updateTitle();
}

void ManualWindow::showFind()
{
    showDocument();
    if (m_findBar->isHidden()) {
        m_findBar->show();
        findInPage(false, true);
    }
    m_findField->setFocus();
    m_findField->selectAll();
}

void ManualWindow::hideFind()
{
    if (m_findBar->isHidden())
        return;
    m_findBar->hide();
    m_findMatch = QTextCursor();
    m_browser->setExtraSelections({});
}

void ManualWindow::findInPage(bool backward, bool restart)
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

void ManualWindow::retranslateText()
{
    m_searchField->setPlaceholderText(tr("Search the manual"));
    m_searchField->setAccessibleName(tr("Search the manual"));
    m_searchButton->setText(tr("Search"));
    m_backButton->setText(tr("Back to page"));
    m_findField->setPlaceholderText(tr("Find on this page"));
    m_findField->setAccessibleName(tr("Find on this page"));
    m_findPrevious->setText(tr("Previous"));
    m_findNext->setText(tr("Next"));
    m_findDone->setText(tr("Done"));
    updateTitle();
}

void ManualWindow::updateTitle()
{
    const QString title = m_pages->currentWidget() == m_results ? tr("Search") : m_browser->documentTitle();
    setWindowTitle(title.isEmpty() ? tr("SpeedCrunch Manual") : tr("%1 - SpeedCrunch Manual").arg(title));
}

void ManualWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        auto* manual = ManualServer::instance();
        const QUrl current = m_browser->source();
        const QUrl localized = manual->localizedPage(current);
        const bool showingResults = m_pages->currentWidget() == m_results;
        if (localized != current && localized.isValid()) {
            m_browser->setSource(manual->homePage());
            m_browser->clearHistory();
            if (localized != m_browser->source())
                m_browser->setSource(localized);
        }
        retranslateText();
        if (showingResults)
            searchManual(m_searchField->text());
    } else if (event->type() == QEvent::ApplicationFontChange) {
        m_browser->applyAppFont();
        m_browser->applyStyle(styleVariables(m_themeColors, m_browser->font()));
    }
}

bool ManualWindow::event(QEvent* event)
{
    // The native menu can otherwise send Close to the calculator window.
    if (event->type() == QEvent::ShortcutOverride
        && static_cast<QKeyEvent*>(event)->matches(QKeySequence::Close)) {
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void ManualWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->matches(QKeySequence::Close)) {
        close();
    } else if (event->key() == Qt::Key_Escape) {
        if (!m_findBar->isHidden()) {
            hideFind();
            m_browser->setFocus();
        } else if (m_pages->currentWidget() == m_results) {
            showDocument();
            m_browser->setFocus();
        } else {
            close();
        }
    } else {
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void ManualWindow::closeEvent(QCloseEvent* event)
{
    emit windowClosed();
    QWidget::closeEvent(event);
}
