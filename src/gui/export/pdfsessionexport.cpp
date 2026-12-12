// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/export/pdfsessionexport.h"

#include "core/format/mathpreviewexpression.h"
#include "core/session/session.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"
#include "gui/display/mathpreviewlayout.h"
#include "gui/display/resultdisplay.h"

#include <QApplication>
#include <QLocale>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>
#include <QTextLayout>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

namespace {

constexpr int DefaultResolution = 300;
// The math layout keeps small scripts readable on screens, so they cannot get
// smaller than a few pixels. Laying out math at least this large keeps the
// sizes right at low resolutions too.
constexpr int MinimumMathPixels = 32;

// Sizes in points, which are 1/72 inch.
constexpr qreal MarginPoints = 54;
constexpr qreal TitlePoints = 16;
constexpr qreal MathPoints = 12;
constexpr qreal TextPoints = 10;
constexpr qreal PageNumberPoints = 9;
constexpr qreal TitleGapPoints = 10;
constexpr qreal EntryPaddingPoints = 8;
constexpr qreal PartGapPoints = 4;
constexpr qreal RulePoints = 0.5;

const QColor& inkColor()
{
    static const QColor color(Qt::black);
    return color;
}

const QColor& ruleColor()
{
    static const QColor color(0xc0, 0xc0, 0xc0);
    return color;
}

const QColor& pageNumberColor()
{
    static const QColor color(0x60, 0x60, 0x60);
    return color;
}

// Something that must stay on one page, such as a calculation or a line of
// text. A piece without a paint function is space.
struct Piece
{
    qreal height = 0;
    std::function<void(QPainter&, const QPointF& topLeft, qreal width)> paint;
};

Piece space(qreal height)
{
    return {height, {}};
}

// Lines of text, wrapped to the width of the page. Each line is a piece, so
// that long text can go on to the next page.
std::vector<Piece> textPieces(const QString& text, const QFont& font, QPaintDevice* device, qreal width)
{
    QString content = text;
    content.replace(QLatin1Char('\n'), QChar::LineSeparator);
    auto layout = std::make_shared<QTextLayout>(content, font, device);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    // Comments can be written in any direction.
    option.setTextDirection(Qt::LayoutDirectionAuto);
    layout->setTextOption(option);
    layout->beginLayout();
    qreal y = 0;
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        line.setLineWidth(width);
        line.setPosition(QPointF(0, y));
        y += line.height();
    }
    layout->endLayout();

    std::vector<Piece> pieces;
    for (int index = 0; index < layout->lineCount(); ++index) {
        pieces.push_back({layout->lineAt(index).height(),
                          [layout, index](QPainter& painter, const QPointF& topLeft, qreal) {
            const QTextLine line = layout->lineAt(index);
            line.draw(&painter, topLeft - QPointF(0, line.y()));
        }});
    }
    return pieces;
}

// Math that is too large for the page is made smaller to fit.
Piece mathPiece(std::shared_ptr<const MathPreview::Layout> layout, qreal scale, qreal maxWidth,
                qreal maxHeight)
{
    const QSizeF size = layout->size();
    scale = std::min({scale, maxWidth / size.width(), maxHeight / size.height()});
    return {size.height() * scale, [layout, scale](QPainter& painter, const QPointF& topLeft, qreal) {
        painter.save();
        painter.translate(topLeft);
        painter.scale(scale, scale);
        layout->paint(painter, QPointF());
        painter.restore();
    }};
}

Piece rulePiece(qreal thickness)
{
    return {thickness, [thickness](QPainter& painter, const QPointF& topLeft, qreal width) {
        painter.save();
        painter.setPen(QPen(ruleColor(), thickness, Qt::SolidLine, Qt::FlatCap));
        const qreal y = topLeft.y() + thickness / 2;
        painter.drawLine(QPointF(topLeft.x(), y), QPointF(topLeft.x() + width, y));
        painter.restore();
    }};
}

// Puts pieces one below the other and starts a new page when a piece does
// not fit. Page numbers go in the bottom margin.
class Pages
{
public:
    Pages(QPdfWriter& writer, QPainter& painter, bool showPageNumbers)
        : m_writer(writer)
        , m_painter(painter)
        , m_showPageNumbers(showPageNumbers)
        , m_margin(points(MarginPoints))
        , m_top(m_margin)
        , m_bottom(writer.height() - m_margin)
        , m_y(m_top)
    {
    }

    qreal points(qreal value) const { return value * m_writer.resolution() / 72; }
    qreal width() const { return m_writer.width() - 2 * m_margin; }
    qreal height() const { return m_bottom - m_top; }

    void place(const Piece& piece)
    {
        if (!piece.paint) {
            // Space at the top of a page is dropped.
            if (m_y > m_top)
                m_y += piece.height;
            return;
        }
        if (m_y > m_top && m_y + piece.height > m_bottom)
            newPage();
        piece.paint(m_painter, QPointF(m_margin, m_y), width());
        m_y += piece.height;
    }

    // Keeps the pieces on one page when they fit on a page.
    void placeTogether(const std::vector<Piece>& pieces)
    {
        qreal total = 0;
        for (const Piece& piece : pieces)
            total += piece.height;
        if (total <= height() && m_y > m_top && m_y + total > m_bottom)
            newPage();
        for (const Piece& piece : pieces)
            place(piece);
    }

    bool finish()
    {
        paintPageNumber();
        return m_painter.end();
    }

private:
    void newPage()
    {
        paintPageNumber();
        m_writer.newPage();
        ++m_page;
        m_y = m_top;
    }

    void paintPageNumber()
    {
        if (!m_showPageNumbers)
            return;
        QFont font = QApplication::font();
        font.setPointSizeF(PageNumberPoints);
        m_painter.save();
        m_painter.setFont(font);
        m_painter.setPen(pageNumberColor());
        const QRectF margin(0, m_bottom, m_writer.width(), m_writer.height() - m_bottom);
        m_painter.drawText(margin, Qt::AlignCenter, QLocale().toString(m_page));
        m_painter.restore();
    }

    QPdfWriter& m_writer;
    QPainter& m_painter;
    const bool m_showPageNumbers;
    const qreal m_margin;
    const qreal m_top;
    const qreal m_bottom;
    qreal m_y;
    int m_page = 1;
};

} // namespace

namespace PdfExport {

QList<QPageSize::PageSizeId> paperSizes()
{
    return {QPageSize::A3, QPageSize::A4, QPageSize::A5,
            QPageSize::Letter, QPageSize::Legal, QPageSize::Tabloid};
}

QString paperSizeName(QPageSize::PageSizeId id)
{
    const QSizeF size = QPageSize::definitionSize(id);
    const QLocale locale;
    const QString dimensions = locale.toString(size.width()) + UnicodeChars::Space
        + UnicodeChars::MultiplicationSign + UnicodeChars::Space + locale.toString(size.height());
    if (QPageSize::definitionUnits(id) == QPageSize::Inch)
        return QCoreApplication::translate("PdfExport", "%1 (%2 in)").arg(QPageSize::name(id), dimensions);
    return QCoreApplication::translate("PdfExport", "%1 (%2 mm)").arg(QPageSize::name(id), dimensions);
}

QPageSize::PageSizeId paperSize(const QString& setting)
{
    for (const QPageSize::PageSizeId id : paperSizes()) {
        if (QPageSize::key(id) == setting)
            return id;
    }
    return QLocale::system().measurementSystem() == QLocale::ImperialUSSystem ? QPageSize::Letter
                                                                               : QPageSize::A4;
}

QString paperSizeSetting(QPageSize::PageSizeId id)
{
    return QPageSize::key(id);
}

QList<int> resolutions()
{
    return {72, 96, 150, DefaultResolution, 600, 1200};
}

int resolution(int setting)
{
    return resolutions().contains(setting) ? setting : DefaultResolution;
}

} // namespace PdfExport

bool ResultDisplay::exportPdf(QIODevice* device, const QPageSize& pageSize,
                              QPageLayout::Orientation orientation, int resolution) const
{
    if (!m_session || device == nullptr || !device->isWritable())
        return false;

    const Settings& settings = *Settings::instance();
    const bool showComments = settings.exportComments != Settings::ExportComments::Hidden;
    const bool commentsAbove = settings.exportComments == Settings::ExportComments::Above;
    const bool showSeparator = settings.exportSeparator == Settings::ExportSeparator::On;
    const auto mathLines = settings.exportSingleLine
        ? MathPreview::Layout::Lines::InlineCalculation : MathPreview::Layout::Lines::Calculation;

    QPdfWriter writer(device);
    writer.setResolution(resolution);
    // The export draws its own margins, so that the page numbers can go into
    // the bottom one.
    if (!writer.setPageLayout(QPageLayout(pageSize, orientation, QMarginsF())))
        return false;
    writer.setTitle(m_session->name());
    writer.setCreator(QStringLiteral("SpeedCrunch " SPEEDCRUNCH_VERSION));

    QPainter painter;
    if (!painter.begin(&writer))
        return false;
    painter.setPen(inkColor());
    Pages pages(writer, painter, settings.exportPageNumbers);

    if (settings.exportTitle) {
        QFont titleFont = QApplication::font();
        titleFont.setPointSizeF(TitlePoints);
        titleFont.setBold(true);
        for (const Piece& piece : textPieces(m_session->name(), titleFont, &writer, pages.width()))
            pages.place(piece);
        pages.place(space(pages.points(TitleGapPoints)));
    }

    QFont textFont = QApplication::font();
    textFont.setPointSizeF(TextPoints);
    const QFont fallback = QApplication::font();
    const qreal mathPixels = pages.points(MathPoints);
    const int layoutPixels = std::max(MinimumMathPixels, qRound(mathPixels));
    const qreal mathScale = mathPixels / layoutPixels;
    const Evaluator& evaluator = *m_session->evaluator();
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const SessionExportEntry entry = sessionExportEntry(m_session->historyEntryAtRef(index), showComments);
        std::vector<std::vector<Piece>> parts;
        for (const QString& comment : entry.comments) {
            const QString note = MathPreview::noteText(comment);
            if (!note.isEmpty())
                parts.push_back(textPieces(note, textFont, &writer, pages.width()));
        }
        auto math = std::make_shared<const MathPreview::Layout>(
            entry.lines, evaluator, fallback, layoutPixels, mathLines);
        if (!math->size().isEmpty()) {
            parts.insert(commentsAbove ? parts.end() : parts.begin(),
                         std::vector<Piece>{mathPiece(math, mathScale, pages.width(), pages.height())});
        }
        if (parts.empty())
            continue;

        std::vector<Piece> pieces;
        if (showSeparator)
            pieces.push_back(rulePiece(pages.points(RulePoints)));
        pieces.push_back(space(pages.points(EntryPaddingPoints)));
        for (const std::vector<Piece>& part : parts) {
            if (&part != &parts.front())
                pieces.push_back(space(pages.points(PartGapPoints)));
            pieces.insert(pieces.end(), part.begin(), part.end());
        }
        pieces.push_back(space(pages.points(EntryPaddingPoints)));
        pages.placeTogether(pieces);
    }
    return pages.finish();
}
