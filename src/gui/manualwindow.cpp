// SPDX-FileCopyrightText: 2014, 2016, 2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/manualwindow.h"
#include "gui/oklchutils.h"
#include "core/settings.h"
#include "core/manualserver.h"

#include <QtCore/QEvent>
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QtMath>
#include <QTextDocument>
#include <QTextFrame>
#include <QtHelp/QHelpEngineCore>
#include <QDesktopServices>
#include <QIcon>

namespace {

// Colors used when the main window has not set any. They match the defaults
// in the manual's style sheet.
const QColor DefaultBackground(0xff, 0xff, 0xff);
const QColor DefaultForeground(0x1f, 0x23, 0x28);

// Text column width, in average characters, before the page adds side margins.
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

} // namespace

bool ManualWindow::ThemeColors::operator==(const ThemeColors& other) const
{
    return background == other.background
        && foreground == other.foreground
        && link == other.link
        && exampleBackground == other.exampleBackground
        && exampleForeground == other.exampleForeground
        && syntax == other.syntax;
}

ManualWindow::ManualWindow(QWidget* parent)
    : QTextBrowser(parent), m_scrollUpdated(false)
{
    setWindowFlags(Qt::Window);
    setWindowIcon(QPixmap(":/speedcrunch.png"));
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(0);
    applyAppFont();
    applyThemePalette();
    m_styleVariables = styleVariables(m_themeColors, font());

    //Disable automatic opening of links. We handle them ourselves.
    this->setOpenLinks(false);
    connect(this, SIGNAL(anchorClicked(const QUrl&)), SLOT(handleAnchorClick(const QUrl&)));
    connect(this, SIGNAL(sourceChanged(const QUrl&)), SLOT(handleSourceChanged(const QUrl&)));

    m_server = ManualServer::instance();
    auto homePage = m_server->homePage();
    if (homePage.isValid()) {
        openPage(homePage);
    }
    retranslateText();
}

void ManualWindow::setThemeColors(const ThemeColors& colors)
{
    if (colors == m_themeColors)
        return;
    m_themeColors = colors;
    applyThemePalette();
    reloadStyle();
}

int ManualWindow::preferredWidth() const
{
    const qreal characterWidth = QFontMetricsF(font()).averageCharWidth();
    const int scrollBar = verticalScrollBar()->sizeHint().width();
    return qCeil(characterWidth * (TextColumnCharacters + 2 * MinimumSideCharacters))
        + scrollBar + 2 * frameWidth();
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

void ManualWindow::openPage(const QUrl& url)
{
    setSource(url);
}

void ManualWindow::retranslateText()
{
    QString docTitle = documentTitle();
    if (docTitle.isEmpty())
        setWindowTitle(tr("SpeedCrunch Manual"));
    else
        setWindowTitle(tr("%1 - SpeedCrunch Manual").arg(docTitle));
}


void ManualWindow::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        m_server->ensureCorrectLanguage();
        this->reload();
        retranslateText();
    }
    else
        QTextBrowser::changeEvent(event);
}

bool ManualWindow::event(QEvent* event)
{
    // On macOS, the menu bar would send Close to a calculator window, which
    // would close one of its tabs. Take the key, so it closes the manual.
    if (event->type() == QEvent::ShortcutOverride
            && static_cast<QKeyEvent*>(event)->matches(QKeySequence::Close)) {
        event->accept();
        return true;
    }
    if (event->type() == QEvent::ApplicationFontChange) {
        const bool handled = QTextBrowser::event(event);
        applyAppFont();
        reloadStyle();
        return handled;
    }
    return QTextBrowser::event(event);
}

void ManualWindow::keyPressEvent(QKeyEvent *ev)
{
    if (ev->matches(QKeySequence::Close)) {
        ev->accept();
        close();
        return;
    }
    if(ev->key() == Qt::Key_Escape) {
        ev->accept();
        this->close();
    }
    else if(ev->key() == Qt::Key_Back
            || ev->key() == Qt::Key_Backspace) {
        ev->accept();
        this->backward();
    }
    else if(ev->key() == Qt::Key_Forward) {
        ev->accept();
        this->forward();
    }
    else if(ev->key() == Qt::Key_Home) {
        ev->accept();
        this->home();
    }
    else
        QTextBrowser::keyPressEvent(ev);
}

void ManualWindow::mouseReleaseEvent(QMouseEvent* ev)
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

void ManualWindow::closeEvent(QCloseEvent* event)
{
    emit windowClosed();
    QTextBrowser::closeEvent(event);
}

void ManualWindow::paintEvent(QPaintEvent* e)
{
    /* So the issue and reasoning here is:
     * - When opening the manual window via the context help feature *and it was maximized before*,
     *   it doesn't correctly scroll to the right anchor on the page.
     * - QTextBrowser keeps its scrolling offset in pixels; when the widget is resized, the text on
     *   the page is laid out again and the pixel offset of anchors may change. This means when
     *   resizing the widget, the formerly-scrolled-to anchor may not be at the top anymore.
     * - For maximized windows, the page is loaded first, -- including scrolling the widget to the
     *   anchor -- then there's a resizeEvent that sets the actual, maximized window size. This throws
     *   off the page position.
     * - We work around this here by updating the scroll position on the very first paintEvent, which
     *   happens after the window's maximized state has finally properly registered; late enough to fix
     *   the scrolling.
     *
     * Yes, it's rather hackish.
     */
    if (!m_scrollUpdated && source().isValid()) {
        scrollToAnchor(source().fragment());
        m_scrollUpdated = true;
    }
    QTextBrowser::paintEvent(e);
}

void ManualWindow::resizeEvent(QResizeEvent* event)
{
    QTextBrowser::resizeEvent(event);
    updateTextColumn();
}

void ManualWindow::handleAnchorClick(const QUrl &url)
{
    if (url.scheme() == "qthelp")
        openPage(url);
    else
        QDesktopServices::openUrl(url);
}

void ManualWindow::handleSourceChanged(const QUrl& url)
{
    // A new page resets the margins, which moves the text under an anchor.
    updateTextColumn();
    if (!url.fragment().isEmpty())
        scrollToAnchor(url.fragment());
    // This updates the window title with the new document title.
    retranslateText();
}

QVariant ManualWindow::loadResource(int type, const QUrl &name)
{
    QByteArray ba;
    if (type < 4 && name.scheme()=="qthelp") {
        QUrl url(name);
        if (name.isRelative())
            url = source().resolved(name);
        ba = m_server->fileData(url);
    }
    if (type == QTextDocument::StyleSheetResource && !ba.isEmpty())
        ba = resolveStyleVariables(QString::fromUtf8(ba), m_styleVariables).toUtf8();
    return ba;
}

void ManualWindow::applyAppFont()
{
    // Use the app's family and size, but keep the manual's own weights.
    QFont f = QApplication::font();
    f.setWeight(QFont::Normal);
    f.setItalic(false);
#ifdef Q_OS_MACOS
    // CoreText font smoothing makes regular text look heavier. Use grayscale
    // antialiasing without changing the weight.
    f.setStyleStrategy(QFont::NoSubpixelAntialias);
#endif
    setFont(f);
    const QFontMetricsF metrics(f);
    document()->setIndentWidth(metrics.averageCharWidth() * 3.2);
    updateTextColumn();
}

void ManualWindow::applyThemePalette()
{
    const QColor background = m_themeColors.background.isValid()
        ? m_themeColors.background : DefaultBackground;
    const QColor foreground = m_themeColors.foreground.isValid()
        ? m_themeColors.foreground : DefaultForeground;
    QPalette palette = this->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        palette.setColor(group, QPalette::Base, background);
        palette.setColor(group, QPalette::Window, background);
        palette.setColor(group, QPalette::Text, foreground);
        palette.setColor(group, QPalette::WindowText, foreground);
    }
    setPalette(palette);
    viewport()->setPalette(palette);
}

void ManualWindow::updateTextColumn()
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

void ManualWindow::reloadStyle()
{
    const QHash<QString, QString> variables = styleVariables(m_themeColors, font());
    if (variables == m_styleVariables)
        return;
    m_styleVariables = variables;
    if (!source().isValid())
        return;
    // Qt reads the style sheet again when the page loads again.
    const int scrollPosition = verticalScrollBar()->value();
    const QUrl page = source();
    reload();
    // Keep the reader's place, not the anchor's.
    if (source() == page)
        verticalScrollBar()->setValue(scrollPosition);
}
