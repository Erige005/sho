#include "editor/Clipboard.h"

#include "editor/ManuscriptDoc.h"
#include "model/DocFormat.h"
#include "model/Markdown.h"

#include <QMimeData>
#include <QTextCursor>

static const char *kMime = "application/x-sho-markdown";

QMimeData *Clipboard::fromSelection(const QTextCursor &cursor)
{
    auto *mime = new QMimeData;
    const QVector<md::Block> blocks = md::fromCursorSelection(cursor);
    QStringList lines;
    for (const md::Block &b : blocks) {
        QString line;
        for (const md::Span &s : b.spans)
            line += s.ruby.isEmpty() ? s.text : QString(QChar(0xFF5C)) + s.text + QChar(0x300A) + s.ruby + QChar(0x300B);
        lines << (b.kind == wk::Scene ? QStringLiteral("* * *") : line);
    }
    mime->setText(lines.join('\n'));
    mime->setData(kMime, md::serialize(blocks).toUtf8());
    return mime;
}

void Clipboard::paste(ManuscriptDoc *doc, QTextCursor &cursor, const QMimeData *mime)
{
    if (!mime)
        return;
    QVector<md::Block> blocks;
    if (mime->hasFormat(kMime)) {
        blocks = md::parse(QString::fromUtf8(mime->data(kMime)));
    } else if (mime->hasText()) {
        QString text = mime->text();
        text.replace("\r\n", "\n").replace('\r', '\n').replace(QChar::LineSeparator, '\n').replace(QChar::ParagraphSeparator, '\n');
        for (const QString &line : text.split('\n')) {
            md::Block b;
            md::Span s;
            s.text = line;
            if (!line.isEmpty())
                b.spans.append(s);
            blocks.append(b);
        }
    }
    if (blocks.isEmpty())
        return;
    cursor.beginEditBlock();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    const int from = cursor.position();
    md::insertBlocks(cursor, blocks);
    if (doc) {
        doc->markWritten(from, cursor.position());
        doc->typesetRange(from, cursor.position());
    }
    cursor.endEditBlock();
}
