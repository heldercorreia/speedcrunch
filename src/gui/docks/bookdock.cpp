// SPDX-FileCopyrightText: 2008-2015, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/docks/bookdock.h"

#include "core/help/book.h"
#include "core/evaluator/evaluator.h"
#include "core/settings/settings.h"
#include "base/mathdsl.h"
#include "gui/docks/bookgeometrydiagrams.h"
#include "gui/editor/editorutils.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/oklchutils.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/uiconfig.h"

#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QPalette>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

namespace {

constexpr QStringView diagramPrefix = u"book-diagram:geometry/";
constexpr int diagramObjectType = QTextFormat::UserObject;

class GeometryDiagramRenderer : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    explicit GeometryDiagramRenderer(QTextBrowser* browser) : QObject(browser) {}

    QSizeF intrinsicSize(QTextDocument* document, int, const QTextFormat&) override
    {
        const QFontMetricsF metrics(document->defaultFont(), document->documentLayout()->paintDevice());
        return BookGeometryDiagrams::canvasSize * (metrics.height() / 16);
    }

    void drawObject(QPainter* painter, const QRectF& rect, QTextDocument*, int,
                    const QTextFormat& format) override
    {
        const auto* browser = static_cast<QTextBrowser*>(parent());
        const QString name = format.stringProperty(QTextFormat::ImageName);
        const QPalette& palette = browser->palette();
        BookGeometryDiagrams::draw(*painter, rect, QStringView(name).mid(diagramPrefix.size()),
                                   palette.color(QPalette::Text), palette.color(QPalette::Base));
    }
};

void setGeometryDiagramFormat(QTextDocument* document)
{
    // The HTML image gives the diagram a place and a text description.
    QTextCursor cursor = document->find(QString(QChar::ObjectReplacementCharacter));
    if (cursor.isNull())
        return;

    QTextCharFormat format = cursor.charFormat();
    if (format.stringProperty(QTextFormat::ImageName).startsWith(diagramPrefix)) {
        format.setObjectType(diagramObjectType);
        cursor.setCharFormat(format);
    }
}

QString toSuperscriptDigits(const QString& text)
{
    QString out;
    out.reserve(text.size());

    for (const QChar ch : text) {
        const QChar superscript = MathDsl::asciiDigitToSuperscript(ch);
        out += superscript.isNull() ? ch : superscript;
    }

    return out;
}

QString formatFormulaForEditorInsertion(const QString& text)
{
    QString formatted = text;

    // Convert exponent forms such as ^2 or ^(12) to superscripts.
    static const QRegularExpression s_powerPattern(
        QStringLiteral(R"(\^(?:\(([0-9]+)\)|([0-9]+)))"));
    int offset = 0;
    auto it = s_powerPattern.globalMatch(formatted);
    while (it.hasNext()) {
        const auto match = it.next();
        const QString exponentDigits = match.captured(1).isEmpty()
            ? match.captured(2)
            : match.captured(1);
        const QString superscript = toSuperscriptDigits(exponentDigits);
        const int start = match.capturedStart(0) + offset;
        const int length = match.capturedLength(0);
        formatted.replace(start, length, superscript);
        offset += superscript.size() - length;
    }

    // Use regular spaces around the main binary operators.
    const QString ms(MathDsl::AddWrap);
    const QString replacement = ms + QStringLiteral("\\1") + ms;
    static const QRegularExpression s_binaryOps(
        QStringLiteral(R"(\s*([=+\-−·×/*])\s*)"));
    formatted.replace(s_binaryOps, replacement);

    return formatted;
}

} // namespace

void TextBrowser::changeEvent(QEvent* event)
{
    QTextBrowser::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::ApplicationPaletteChange
        || event->type() == QEvent::StyleChange) {
        emit paletteStyleChanged();
    }
}

BookDock::BookDock(QWidget* parent)
    : DockWidget(parent)
    , m_book(new Book(this))
{
    QWidget* widget = new QWidget(this);
    QWidget* searchRow = new QWidget(widget);
    m_search = new ThemedLineEdit(searchRow);
    m_search->setClearButtonEnabled(true);

    constexpr int rowPadding = 8;
    QHBoxLayout* searchLayout = new QHBoxLayout(searchRow);
    searchLayout->setContentsMargins(rowPadding, UiConfig::DockSearchRowVerticalPadding,
                                     rowPadding, UiConfig::DockSearchRowVerticalPadding);
    searchLayout->addWidget(m_search);

    QVBoxLayout* bookLayout = new QVBoxLayout(widget);
    bookLayout->setContentsMargins(0, 0, 0, 0);
    bookLayout->setSpacing(0);

    m_browser = new TextBrowser(widget);
    m_browser->document()->documentLayout()->registerHandler(
        diagramObjectType, new GeometryDiagramRenderer(m_browser));
    m_browser->setFrameShape(QFrame::NoFrame);
    m_browser->setLineWrapMode(QTextEdit::NoWrap);
    m_browser->setOpenLinks(false);
    m_browser->setOpenExternalLinks(false);
    m_browser->setAutoFillBackground(true);
    m_browser->setMouseTracking(true);
    m_browser->viewport()->setMouseTracking(true);
    m_browser->viewport()->setAttribute(Qt::WA_Hover);
    m_browser->installEventFilter(this);
    m_browser->viewport()->installEventFilter(this);
    m_browser->horizontalScrollBar()->installEventFilter(this);
    m_browser->verticalScrollBar()->installEventFilter(this);
    searchRow->installEventFilter(this);
    widget->installEventFilter(this);
    installEventFilter(this);
    connect(m_browser->horizontalScrollBar(), &QScrollBar::valueChanged, this, &BookDock::hideToolTip);
    connect(m_browser->verticalScrollBar(), &QScrollBar::valueChanged, this, &BookDock::hideToolTip);
    updatePaletteStyle();

    connect(m_browser, SIGNAL(anchorClicked(const QUrl&)), SLOT(handleAnchorClick(const QUrl&)));
    connect(m_browser, SIGNAL(paletteStyleChanged()), SLOT(schedulePaletteStyleRefresh()));
    connect(m_search, &QLineEdit::textChanged, this, &BookDock::updateSearchResults);

    bookLayout->addWidget(searchRow);
    bookLayout->addWidget(m_browser);
    setTabOrder(m_search, m_browser);
    setWidget(widget);

    retranslateText();
    openPage(QUrl("index"));
}

void BookDock::setContentSurfaceColors(const QColor& background, const QColor& foreground)
{
    if (m_contentBackground == background && m_contentForeground == foreground)
        return;

    m_contentBackground = background;
    m_contentForeground = foreground;
    schedulePaletteStyleRefresh();
}

void BookDock::setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_toolTipTheme = theme;
    ToolTipStyleUtils::applyPopupTheme(m_toolTip, m_toolTipLabel, m_browser, m_toolTipTheme);
}

bool BookDock::eventFilter(QObject* watched, QEvent* event)
{
    QWidget* viewport = m_browser->viewport();
    const bool onBrowser = watched == m_browser || watched == viewport;
    const auto viewportPosition = [&](const QPoint& pos) {
        return watched == viewport ? pos : viewport->mapFrom(m_browser, pos);
    };
    if (event->type() == QEvent::MouseButtonPress) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton
            && (!onBrowser || m_browser->anchorAt(viewportPosition(mouse->pos())).isEmpty())) {
            m_search->setFocus(Qt::MouseFocusReason);
        }
    }

    if (!onBrowser)
        return DockWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::ToolTip: {
        const auto* help = static_cast<QHelpEvent*>(event);
        updateToolTip(viewportPosition(help->pos()), help->globalPos());
        return true;
    }
    case QEvent::MouseMove: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        updateToolTip(viewportPosition(mouse->position().toPoint()), mouse->globalPosition().toPoint());
        break;
    }
    case QEvent::HoverMove: {
        const auto* hover = static_cast<QHoverEvent*>(event);
        const QPoint pos = viewportPosition(hover->position().toPoint());
        updateToolTip(pos, viewport->mapToGlobal(pos));
        break;
    }
    case QEvent::Hide:
    case QEvent::KeyPress:
    case QEvent::Leave:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseButtonPress:
    case QEvent::Resize:
    case QEvent::Wheel:
        hideToolTip();
        break;
    default:
        break;
    }
    return DockWidget::eventFilter(watched, event);
}

void BookDock::updateToolTip(const QPoint& viewportPos, const QPoint& globalPos)
{
    if (!m_browser->viewport()->rect().contains(viewportPos)) {
        hideToolTip();
        return;
    }

    // The document hit test uses content coordinates, including when scrolled in RTL.
    const QScrollBar* horizontal = m_browser->horizontalScrollBar();
    const int xOffset = m_browser->isRightToLeft()
        ? horizontal->maximum() - horizontal->value() : horizontal->value();
    const QPoint documentPos = viewportPos + QPoint(xOffset, m_browser->verticalScrollBar()->value());
    const QString tip = m_browser->document()->documentLayout()
        ->formatAt(documentPos).toCharFormat().toolTip();
    if (tip.isEmpty()) {
        hideToolTip();
        return;
    }

    if (m_toolTip == nullptr) {
        m_toolTip = ToolTipStyleUtils::createPopup(this, QStringLiteral("bookToolTip"),
                                                  QStringLiteral("bookToolTipLabel"),
                                                  Qt::PlainText, &m_toolTipLabel);
        ToolTipStyleUtils::applyPopupTheme(m_toolTip, m_toolTipLabel, m_browser, m_toolTipTheme);
    }
    ToolTipStyleUtils::showPopup(m_toolTip, m_toolTipLabel, tip, m_browser, globalPos,
                                 m_toolTipTheme.cornerRadius);
}

void BookDock::hideToolTip()
{
    if (m_toolTip != nullptr)
        m_toolTip->hide();
}

void BookDock::handleAnchorClick(const QUrl& url)
{
    if (url.scheme() == QLatin1String("function")) {
        emit functionSelected(url.path());
    } else if (url.toString().startsWith("formula:")) {
#if QT_VERSION >= QT_VERSION_CHECK(5,0,0)
        QString expression = url.toString(QUrl::DecodeReserved).mid(8);
#else
        QString expression = url.toString().mid(8);
#endif
        expression = EditorUtils::normalizeExpressionOperatorsForEditorInput(expression);

        Evaluator* evaluator = Evaluator::instance();
        evaluator->setExpression(expression);
        if (evaluator->isValid()) {
            const QString interpreted = evaluator->interpretedExpression();
            if (!interpreted.isEmpty())
                expression = Evaluator::formatInterpretedExpressionForDisplay(interpreted, evaluator);
        }

        expression.replace(MathDsl::MulCrossOp, MathDsl::MulDotOp);
        expression = formatFormulaForEditorInsertion(expression);
        emit expressionSelected(expression);
    } else
        openPage(url);
}

void BookDock::openPage(const QUrl& url)
{
    const QString page = url.toString().isEmpty() ? QStringLiteral("index") : url.toString();
    const QString content = m_book->getPageContent(page);
    if (content.isNull())
        return;

    // Signals stay on so that QLineEdit hides its clear button.
    m_clearingSearch = true;
    m_search->clear();
    m_clearingSearch = false;
    m_currentPage = page;
    m_pageContent = content;
    refreshCurrentPage();
}

void BookDock::updateSearchResults()
{
    if (m_clearingSearch)
        return;
    const QString query = m_search->text().simplified();
    m_pageContent = query.isEmpty() ? m_book->getCurrentPageContent() : m_book->searchResultsPage(query);
    refreshCurrentPage();
}

void BookDock::retranslateText()
{
    setWindowTitle(tr("Formula Book"));
    m_search->setPlaceholderText(tr("Search"));
    m_search->setAccessibleName(tr("Search"));
    m_book->invalidateSearchIndex();
    updateSearchResults();
}

void BookDock::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateText();
    } else if (event->type() == QEvent::PaletteChange
               || event->type() == QEvent::ApplicationPaletteChange
               || event->type() == QEvent::StyleChange) {
        schedulePaletteStyleRefresh();
    } else {
        QDockWidget::changeEvent(event);
    }
}

QString BookDock::currentPage() const
{
    return m_currentPage.isEmpty() ? QStringLiteral("index") : m_currentPage;
}

int BookDock::missingContentWidth() const
{
    // Pages do not wrap, so their widest line sets the width they need.
    const QAbstractTextDocumentLayout* layout = m_browser->document()->documentLayout();
    const int contentWidth = qCeil(layout->documentSize().width());
    return qMax(0, contentWidth - m_browser->viewport()->width());
}

void BookDock::schedulePaletteStyleRefresh()
{
    if (m_refreshingPaletteStyle || m_paletteStyleRefreshPending)
        return;

    // Parent polishing sends several palette and style events in one pass.
    // Render the current page once after those changes settle.
    m_paletteStyleRefreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_paletteStyleRefreshPending = false;
        refreshCurrentPage();
    });
}

void BookDock::refreshCurrentPage()
{
    if (m_refreshingPaletteStyle)
        return;

    QScopedValueRollback<bool> refreshing(m_refreshingPaletteStyle, true);
    updatePaletteStyle();
    if (m_pageContent.isNull())
        return;

    const QString styledContent = applyPaletteStyle(m_pageContent);
    if (styledContent == m_styledContent)
        return;
    hideToolTip();
    m_styledContent = styledContent;
    m_browser->setHtml(styledContent);
    setGeometryDiagramFormat(m_browser->document());
}

QString BookDock::applyPaletteStyle(const QString& content) const
{
    const QPalette palette = m_browser->palette();
    const QColor background = palette.color(QPalette::Base);
    const QColor foreground = palette.color(QPalette::Text);
    const bool system = Settings::instance()->dockAppearance == Settings::DockAppearanceSystem;
    const QColor formulaLink = system ? palette.color(QPalette::Link)
        : aaForegroundForBackground(background, palette.color(QPalette::Link));
    const QColor sectionLink = system ? formulaLink
        : generateSecondaryLinkFromBackground(background, formulaLink);
    const QString sectionLinkName =
        sectionLink.isValid() ? sectionLink.name() : foreground.name();
    QString styledContent = content;
    styledContent.replace(QStringLiteral("background-color: #ffffff;"),
                          QStringLiteral("background-color: %1;").arg(background.name()));
    styledContent.replace(QStringLiteral("color: #000000;"),
                          QStringLiteral("color: %1;").arg(foreground.name()));
    styledContent.replace(QStringLiteral("color: #555;"),
                          QStringLiteral("color: %1;").arg(sectionLinkName));
    styledContent.replace(QStringLiteral("color: SteelBlue;"),
                          QStringLiteral("color: %1;").arg(formulaLink.name()));
    return styledContent;
}

void BookDock::updatePaletteStyle()
{
    QPalette palette = Settings::instance()->dockAppearance == Settings::DockAppearanceSystem
        ? MenuStyle::systemPalette(m_browser) : this->palette();
    palette.setColor(QPalette::Base,
                     m_contentBackground.isValid()
                         ? m_contentBackground
                         : palette.color(QPalette::Window));
    palette.setColor(QPalette::Text,
                     m_contentForeground.isValid()
                         ? m_contentForeground
                         : palette.color(QPalette::WindowText));
    m_browser->setPalette(palette);
    m_browser->viewport()->setPalette(palette);
}

#include "bookdock.moc"
