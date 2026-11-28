// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/resultdisplay.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/mathexport.h"
#include "core/mathpreviewexpression.h"
#include "core/session.h"

namespace {

// A note without its ? reads as plain text in a document.
QString noteText(const QString& comment)
{
    QString note = comment.trimmed();
    if (note.startsWith(MathDsl::CommentSep))
        note.remove(0, 1);
    return note.trimmed();
}

} // namespace

QString ResultDisplay::exportLatex() const
{
    if (!m_session)
        return {};

    QStringList blocks;
    const Evaluator& evaluator = *m_session->evaluator();
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const HistoryEntry& entry = m_session->historyEntryAtRef(index);
        const QString source = entry.expr();
        const QStringList lines = Evaluator::isCommentOnlyExpression(source)
            ? QStringList{source} : historyLinesForExport(entry);
        const QString math = MathExport::displayedCalculationLatex(lines, evaluator);
        if (!math.isEmpty())
            blocks.append(math);
        for (qsizetype lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
            QString comment = lineIndex == 0 ? MathPreview::commentText(source) : QString();
            if (comment.isEmpty())
                comment = MathPreview::commentText(lines[lineIndex]);
            const QString note = noteText(comment);
            if (!note.isEmpty())
                blocks.append(MathExport::latexText(note));
        }
    }

    QString document = QStringLiteral(
        "\\documentclass{article}\n"
        // Older pdfLaTeX versions need this for letters with accents.
        "\\usepackage[utf8]{inputenc}\n"
        "\\usepackage{amsmath}\n"
        "\\usepackage{amssymb}\n"
        "\n"
        "\\title{%1}\n"
        "\\author{}\n"
        "\\date{}\n"
        "\n"
        "\\begin{document}\n"
        "\\maketitle\n").arg(MathExport::latexText(m_session->name()));
    for (const QString& block : std::as_const(blocks))
        document += QLatin1Char('\n') + block + QLatin1Char('\n');
    document += QStringLiteral("\n\\end{document}\n");
    return document;
}
