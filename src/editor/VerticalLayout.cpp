#include "editor/VerticalLayout.h"

#include "editor/ManuscriptDoc.h"
#include "model/DocFormat.h"

#include <QPainter>
#include <QTextBlock>
#include <QTextBoundaryFinder>
#include <QTextDocument>
#include <QTextFragment>

// Characters that must not open a column (行頭禁則) and may hang below it.
static bool noStart(const QString &g)
{
    static const QString set = QStringLiteral("、。，．,.」』）】〉》〕］｝！？!?ゃゅょっぁぃぅぇぉャュョッァィゥェォヵヶー…‥・：；");
    return g.size() == 1 && set.contains(g[0]);
}

// Characters that must not close a column (行末禁則).
static bool noEnd(const QString &g)
{
    static const QString set = QStringLiteral("「『（【〈《〔［｛");
    return g.size() == 1 && set.contains(g[0]);
}

bool VerticalLayout::shouldRotate(const QString &g)
{
    if (g.isEmpty())
        return false;
    const ushort u = g[0].unicode();
    if (g[0].isHighSurrogate())
        return false;   // emoji and rare ideographs stay upright
    if (u >= 0x1100 && u <= 0x11FF)
        return false;
    if (u == 0x2026 || u == 0x2025)
        return false;   // … ‥ use the font's vertical forms
    return u < 0x2E80;
}

int VerticalLayout::fontFor(qreal em, bool italic, bool bold, bool upright)
{
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(em).arg(italic).arg(bold).arg(upright);
    if (auto it = m_fontIndex.constFind(key); it != m_fontIndex.constEnd())
        return *it;
    QFont f(m_params.family);
    f.setPixelSize(qMax(4, qRound(em)));
    f.setItalic(italic);
    f.setBold(bold);
    if (upright) {
        f.setFeature(QFont::Tag("vert"), 1);
        f.setFeature(QFont::Tag("vrt2"), 1);
    }
    m_fonts.push_back({f, QFontMetricsF(f), em, upright});
    const int idx = int(m_fonts.size()) - 1;
    m_fontIndex.insert(key, idx);
    return idx;
}

void VerticalLayout::build(const QTextDocument *doc, const Params &params, int preeditPos, const QString &preedit)
{
    if (params.family != m_params.family || params.em != m_params.em) {
        m_fonts.clear();
        m_fontIndex.clear();
    }
    m_params = params;
    m_columns.clear();

    const qreal H = qMax<qreal>(params.columnHeight, params.em * 4);
    qreal right = 0;

    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const int kind = wk::blockKind(b);
        const qreal em = params.em * ManuscriptDoc::kindScale(kind);
        const qreal colW = em * params.lineHeight;

        if (kind == wk::H1 && b.previous().isValid())
            right += colW * 1.5;   // a chapter heading stands apart

        // Cells for the whole block.
        QVector<Cell> cells;
        auto addPreedit = [&] {
            QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, preedit);
            int s = 0;
            while (bf.toNextBoundary() != -1) {
                const QString g = preedit.mid(s, bf.position() - s);
                s = bf.position();
                Cell c;
                c.pos = -1;
                c.text = g;
                c.rotated = shouldRotate(g);
                c.font = fontFor(em, false, false, !c.rotated);
                c.advance = c.rotated ? m_fonts[c.font].fm.horizontalAdvance(g) : em;
                cells.append(c);
            }
        };

        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            const QTextCharFormat f = frag.charFormat();
            const bool italic = f.fontItalic();
            const bool bold = f.fontWeight() >= QFont::DemiBold;
            if (wk::isRubyFormat(f)) {
                for (int i = 0; i < frag.length(); ++i) {
                    if (!preedit.isEmpty() && preeditPos == frag.position() + i)
                        addPreedit();
                    Cell c;
                    c.pos = frag.position() + i;
                    c.text = f.stringProperty(wk::RubyBaseProp);
                    c.ruby = f.stringProperty(wk::RubyTextProp);
                    c.font = fontFor(em, italic, bold, true);
                    c.advance = em * qMax(1, int(c.text.size()));
                    cells.append(c);
                }
                continue;
            }
            const QString text = frag.text();
            QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, text);
            int s = 0;
            while (bf.toNextBoundary() != -1) {
                const int e = bf.position();
                if (!preedit.isEmpty() && preeditPos == frag.position() + s)
                    addPreedit();
                Cell c;
                c.pos = frag.position() + s;
                c.len = e - s;
                c.text = text.mid(s, e - s);
                if (c.text == QString(QChar::LineSeparator))
                    c.text = QStringLiteral(" ");
                if (kind == wk::Scene) {
                    // One ◇ stands for the break; the rest of the marker takes no room.
                    const bool first = frag.position() + s == b.position();
                    c.text = first ? QStringLiteral("◇") : QString();
                }
                c.rotated = shouldRotate(c.text);
                c.font = fontFor(em, italic, bold, !c.rotated);
                c.advance = c.rotated ? m_fonts[c.font].fm.horizontalAdvance(c.text) : em;
                if (kind == wk::Scene && c.text.isEmpty())
                    c.advance = 0;
                cells.append(c);
                s = e;
            }
        }
        const int blockEnd = b.position() + b.length() - 1;
        if (!preedit.isEmpty() && preeditPos == blockEnd)
            addPreedit();

        // Where each column of this block starts.
        qreal firstTop = 0, restTop = 0;
        switch (kind) {
        case wk::H1: firstTop = restTop = em * 2; break;
        case wk::H2: firstTop = restTop = em * 2; break;
        case wk::H3: firstTop = restTop = em; break;
        case wk::Quote: firstTop = restTop = params.em * 2; break;
        case wk::Scene: firstTop = restTop = em * 3; break;
        default: {
            const QTextBlock prev = b.previous();
            const int pk = prev.isValid() ? wk::blockKind(prev) : -1;
            const bool startsWithBracket = !cells.isEmpty() && noEnd(cells.first().text);
            firstTop = (params.indent && (pk == wk::Para || pk == wk::Quote) && !startsWithBracket) ? em : 0;
            restTop = 0;
        }
        }

        Column col;
        col.block = b.blockNumber();
        col.kind = kind;
        col.em = em;
        col.width = colW;
        col.right = right;
        col.start = b.position();
        qreal y = firstTop;

        auto finish = [&](bool last) {
            col.lastOfBlock = last;
            col.end = last ? blockEnd : col.start;
            for (const Cell &c : col.cells) {
                if (c.pos >= 0)
                    col.end = last ? blockEnd : c.pos + c.len;
            }
            m_columns.append(col);
        };

        for (int i = 0; i < cells.size(); ++i) {
            Cell c = cells[i];
            const bool full = y + c.advance > H + 0.5;
            bool wrap = full && !col.cells.isEmpty();
            if (wrap && noStart(c.text) && c.advance <= em && y <= H + 0.5) {
                wrap = false;   // ぶら下げ: let it hang below the column
            }
            if (!wrap && !col.cells.isEmpty() && noEnd(c.text) && y + c.advance + em > H + 0.5)
                wrap = true;
            if (wrap) {
                finish(false);
                right += colW;
                col = Column();
                col.block = b.blockNumber();
                col.kind = kind;
                col.em = em;
                col.width = colW;
                col.right = right;
                col.start = c.pos >= 0 ? c.pos : (i + 1 < cells.size() && cells[i + 1].pos >= 0 ? cells[i + 1].pos : blockEnd);
                y = restTop;
            }
            c.y = y;
            y += c.advance;
            col.cells.append(c);
        }
        finish(true);
        right += colW;
    }
    m_total = right;
}

int VerticalLayout::columnIndexOf(int pos) const
{
    int idx = 0;
    for (int i = 0; i < m_columns.size(); ++i) {
        if (m_columns[i].start <= pos)
            idx = i;
        else
            break;
    }
    // A caret at the very end of a wrapped column belongs to the top of the
    // next one, since that column starts at the same position.
    return idx;
}

QRectF VerticalLayout::caretRect(int pos) const
{
    if (m_columns.isEmpty())
        return QRectF(-m_params.em, 0, m_params.em, 2);
    const Column &col = m_columns[columnIndexOf(pos)];
    qreal y = -1;
    qreal topIfEmpty = 0;
    for (const Cell &c : col.cells) {
        if (c.pos == pos) {
            y = c.y;
            break;
        }
    }
    if (y < 0) {
        if (!col.cells.isEmpty())
            y = col.cells.back().y + col.cells.back().advance;
        else
            y = topIfEmpty;
    }
    const qreal cx = col.centerX();
    return QRectF(cx - col.em * 0.55, y - 1, col.em * 1.1, 2);
}

int VerticalLayout::hitInColumn(int ci, qreal y) const
{
    const Column &col = m_columns[qBound(0, ci, int(m_columns.size()) - 1)];
    for (const Cell &c : col.cells) {
        if (c.pos < 0)
            continue;
        if (y < c.y + c.advance / 2)
            return c.pos;
    }
    return col.end;
}

int VerticalLayout::hitTest(const QPointF &pt) const
{
    if (m_columns.isEmpty())
        return 0;
    int best = 0;
    qreal bestDist = 1e18;
    for (int i = 0; i < m_columns.size(); ++i) {
        const Column &c = m_columns[i];
        const qreal l = -(c.right + c.width), r = -c.right;
        const qreal d = pt.x() < l ? l - pt.x() : pt.x() > r ? pt.x() - r : 0;
        if (d < bestDist) {
            bestDist = d;
            best = i;
            if (d == 0)
                break;
        }
    }
    return hitInColumn(best, pt.y());
}

void VerticalLayout::paintColumn(QPainter *p, const Column &col, const QPointF &origin, const PaintOptions &opt) const
{
    const qreal cx = origin.x() + col.centerX();
    const bool dimmed = opt.focusBlock >= 0 && col.block != opt.focusBlock;
    const QColor ink = dimmed ? opt.dim : opt.ink;

    for (const Cell &c : col.cells) {
        const FontEntry &fe = m_fonts[c.font];
        const qreal top = origin.y() + c.y;
        const bool selected = c.pos >= 0 && c.pos >= opt.selStart && c.pos < opt.selEnd;
        if (selected)
            p->fillRect(QRectF(cx - col.em * 0.62, top, col.em * 1.24, c.advance), opt.selBg);
        p->setPen(selected ? opt.selInk : ink);
        p->setFont(fe.font);

        if (!c.ruby.isEmpty()) {
            for (int i = 0; i < c.text.size(); ++i) {
                const QString ch = c.text.mid(i, 1);
                p->drawText(QPointF(cx - fe.fm.horizontalAdvance(ch) / 2, top + i * fe.em + fe.em * 0.88), ch);
            }
            QFont rf = fe.font;
            rf.setPixelSize(qMax(4, qRound(fe.em / 2)));
            rf.setItalic(false);
            const QFontMetricsF rm(rf);
            p->setFont(rf);
            const qreal rem = fe.em / 2;
            const int n = c.ruby.size();
            const qreal slot = n * rem <= c.advance ? c.advance / n : rem * qMin<qreal>(1, c.advance / (n * rem));
            const qreal start = n * rem <= c.advance ? top : top + (c.advance - slot * n) / 2;
            const qreal rcx = cx + fe.em / 2 + rem / 2 + 1;
            for (int i = 0; i < n; ++i) {
                const QString ch = c.ruby.mid(i, 1);
                const qreal cellTop = start + slot * i + (slot - rem) / 2;
                p->drawText(QPointF(rcx - rm.horizontalAdvance(ch) / 2, cellTop + rem * 0.88), ch);
            }
            continue;
        }

        if (c.rotated) {
            const qreal ox = cx - (fe.fm.ascent() - fe.fm.descent()) / 2;
            p->save();
            p->translate(ox, top);
            p->rotate(90);
            p->drawText(QPointF(0, 0), c.text);
            p->restore();
        } else {
            p->drawText(QPointF(cx - fe.fm.horizontalAdvance(c.text) / 2, top + fe.em * 0.88), c.text);
        }

        if (c.pos < 0) {
            // Pre-edit (IME composition): underline on the left, as macOS does.
            p->save();
            p->setPen(QPen(opt.ink, 1));
            const qreal x = cx - col.em * 0.62;
            p->drawLine(QPointF(x, top + 1), QPointF(x, top + c.advance - 1));
            p->restore();
        }
    }
}

void VerticalLayout::paint(QPainter *p, const QPointF &origin, const QRectF &visible, const PaintOptions &opt) const
{
    const qreal H = m_params.columnHeight;
    for (const Column &col : m_columns) {
        QRectF r = col.rect(H + col.em * 2).translated(origin);
        if (r.right() < visible.left() - col.width || r.left() > visible.right() + col.width)
            continue;
        paintColumn(p, col, origin, opt);
    }
}

void VerticalLayout::paintRange(QPainter *p, const QPointF &origin, int first, int last, const PaintOptions &opt) const
{
    if (first < 0 || first >= m_columns.size())
        return;
    const qreal shift = m_columns[first].right;
    const QPointF o(origin.x() + shift, origin.y());
    for (int i = first; i <= last && i < m_columns.size(); ++i)
        paintColumn(p, m_columns[i], o, opt);
}
