#pragma once

#include <QString>
#include <QVector>

class QTextDocument;
class QTextCursor;

// The small Markdown dialect Wriink writes. Files stay readable anywhere:
//   # / ## / ###   headings          * * *   scene break
//   > text         quotation         <br>    empty paragraph
//   *italic*  **bold**  ***both***
//   ｜漢字《かんじ》 or 漢字《かんじ》  ruby (furigana), the web-novel convention
// One paragraph per line; blank lines separate.
namespace md {

struct Span {
    QString text;       // for ruby: the base
    QString ruby;       // non-empty => ruby span
    bool italic = false;
    bool bold = false;
};

struct Block {
    int kind = 0;       // wk::BlockKind
    QVector<Span> spans;
    QString plain() const;
};

QVector<Block> parse(const QString &markdown);
QString serialize(const QVector<Block> &blocks);

QVector<Block> fromDocument(const QTextDocument *doc);
QVector<Block> fromCursorSelection(const QTextCursor &cursor);

// Fills doc (cleared first) without touching the undo stack.
void load(QTextDocument *doc, const QString &markdown);
QString save(const QTextDocument *doc);

// Inserts blocks at the cursor; the first block merges into the current one.
void insertBlocks(QTextCursor &cursor, const QVector<Block> &blocks);

// Only inline syntax (emphasis and ruby) for one line of text.
QVector<Span> parseInline(const QString &line);

}
