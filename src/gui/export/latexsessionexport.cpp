// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/display/resultdisplay.h"

#include "core/format/mathexport.h"
#include "core/format/mathpreviewexpression.h"
#include "core/session/session.h"
#include "core/settings/settings.h"

QString ResultDisplay::exportLatex() const
{
    if (!m_session)
        return {};

    const Settings& settings = *Settings::instance();
    const bool showComments = settings.exportComments != Settings::ExportComments::Hidden;
    const bool commentsAbove = settings.exportComments == Settings::ExportComments::Above;
    const bool showSeparator = settings.exportSeparator == Settings::ExportSeparator::On;

    QString document = QStringLiteral(
        "\\documentclass{article}\n"
        // Older pdfLaTeX versions need this for letters with accents.
        "\\usepackage[utf8]{inputenc}\n"
        "\\usepackage{amsmath}\n"
        "\\usepackage{amssymb}\n"
        "\n");
    if (settings.exportTitle) {
        document += QStringLiteral("\\title{%1}\n\\author{}\n\\date{}\n\n")
            .arg(MathExport::latexText(m_session->name()));
    }
    document += QStringLiteral("\\begin{document}\n");
    if (!settings.exportPageNumbers)
        document += QStringLiteral("\\pagestyle{empty}\n");
    if (settings.exportTitle) {
        document += QStringLiteral("\\maketitle\n");
        // \maketitle sets a page style of its own.
        if (!settings.exportPageNumbers)
            document += QStringLiteral("\\thispagestyle{empty}\n");
    }

    const Evaluator& evaluator = *m_session->evaluator();
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const SessionExportEntry entry = sessionExportEntry(m_session->historyEntryAtRef(index), showComments);
        QStringList blocks;
        for (const QString& comment : entry.comments) {
            const QString note = MathPreview::noteText(comment);
            if (!note.isEmpty())
                blocks.append(MathExport::latexText(note));
        }
        const QString math = MathExport::displayedCalculationLatex(entry.lines, evaluator, settings.exportSingleLine);
        if (!math.isEmpty())
            blocks.insert(commentsAbove ? blocks.size() : 0, math);
        if (showSeparator && !blocks.isEmpty())
            document += QStringLiteral("\n\\par\\addvspace{\\smallskipamount}\\hrule\\nobreak\\smallskip\n");
        for (const QString& block : std::as_const(blocks))
            document += QLatin1Char('\n') + block + QLatin1Char('\n');
    }
    document += QStringLiteral("\n\\end{document}\n");
    return document;
}
