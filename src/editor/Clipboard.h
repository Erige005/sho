#pragma once

class QMimeData;
class QTextCursor;
class ManuscriptDoc;

namespace Clipboard {

// Selection as plain text (ruby keeps its 《》 reading) plus Sho Markdown,
// so formatting survives a copy between chapters.
QMimeData *fromSelection(const QTextCursor &cursor);

// Pastes Sho Markdown when present, otherwise plain text, one paragraph
// per line. Foreign rich text is deliberately ignored.
void paste(ManuscriptDoc *doc, QTextCursor &cursor, const QMimeData *mime);

}
