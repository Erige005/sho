#pragma once

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QRectF>
#include <QString>
#include <QVector>

#include <vector>

class QPainter;
class QTextDocument;

// Tategaki layout of a QTextDocument: columns run top to bottom and stack
// right to left. Content coordinates put the origin at the top-right corner
// of the text, so every column has a negative x.
class VerticalLayout {
public:
    struct Params {
        QString family = QStringLiteral("Shippori Mincho");
        qreal em = 20;            // body glyph size, px
        qreal lineHeight = 1.75;  // column pitch as a multiple of em
        qreal columnHeight = 600; // px available per column
        bool indent = true;       // one-character indent on paragraphs
    };

    struct Cell {
        int pos = -1;          // document position; -1 for pre-edit text
        int len = 1;
        QString text;          // grapheme, or the base of a ruby
        QString ruby;
        qreal y = 0;
        qreal advance = 0;
        bool rotated = false;
        int font = 0;
    };

    struct Column {
        int block = 0;
        int kind = 0;
        qreal right = 0;   // distance of the right edge from the content origin
        qreal width = 0;
        qreal em = 0;
        int start = 0;
        int end = 0;
        bool lastOfBlock = false;
        QVector<Cell> cells;
        QRectF rect(qreal height) const { return QRectF(-(right + width), 0, width, height); }
        qreal centerX() const { return -(right + width) + width * 0.44; }
    };

    struct PaintOptions {
        int selStart = 0;
        int selEnd = 0;
        int focusBlock = -1;     // others are dimmed when >= 0
        QColor ink, selBg, selInk, dim;
    };

    void build(const QTextDocument *doc, const Params &params, int preeditPos = -1, const QString &preedit = QString());

    const QVector<Column> &columns() const { return m_columns; }
    qreal totalWidth() const { return m_total; }
    qreal columnHeight() const { return m_params.columnHeight; }

    int columnIndexOf(int pos) const;
    QRectF caretRect(int pos) const;
    int hitTest(const QPointF &content) const;
    int hitInColumn(int column, qreal y) const;

    // Paints columns whose content rect intersects visible; origin maps the
    // content origin into painter coordinates.
    void paint(QPainter *p, const QPointF &origin, const QRectF &visible, const PaintOptions &opt) const;
    // Same, restricted to columns [first, last] and shifted so that column
    // `first` starts at the right edge (used for paged output).
    void paintRange(QPainter *p, const QPointF &origin, int first, int last, const PaintOptions &opt) const;

    static bool shouldRotate(const QString &grapheme);

private:
    struct FontEntry {
        QFont font;
        QFontMetricsF fm;
        qreal em;
        bool upright;
    };
    int fontFor(qreal em, bool italic, bool bold, bool upright);
    void paintColumn(QPainter *p, const Column &col, const QPointF &origin, const PaintOptions &opt) const;

    Params m_params;
    QVector<Column> m_columns;
    qreal m_total = 0;
    std::vector<FontEntry> m_fonts;
    QHash<QString, int> m_fontIndex;
};
