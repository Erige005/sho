#include "export/Exporter.h"

#include "editor/ManuscriptDoc.h"
#include "editor/RubyObject.h"
#include "editor/VerticalEditor.h"
#include "editor/VerticalLayout.h"
#include "model/DocFormat.h"
#include "model/Project.h"

#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace Exporter {

namespace {

constexpr int kDpi = 288;

QPageSize pageSizeFor(const QString &size)
{
    if (size == "A4")
        return QPageSize(QPageSize::A4);
    if (size == "6x9")
        return QPageSize(QSizeF(6, 9), QPageSize::Inch, QStringLiteral("6 x 9 in"));
    return QPageSize(QPageSize::A5);
}

double bodyPointsFor(const QString &size)
{
    return size == "A4" ? 12 : size == "6x9" ? 11 : 10.5;
}

void fillDocument(QTextDocument &doc, const QVector<md::Block> &blocks)
{
    QTextCursor c(&doc);
    QTextBlockFormat first;
    first.setProperty(wk::KindProp, blocks.isEmpty() ? int(wk::Para) : blocks.first().kind);
    c.setBlockFormat(first);
    md::insertBlocks(c, blocks);
}

// Print typesetting for the horizontal book, in points.
void typesetForPrint(QTextDocument &doc, const BookStyle &style, double pt, bool titlePageBefore)
{
    QTextCursor c(&doc);
    c.beginEditBlock();
    bool firstH1 = true;
    for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
        const int kind = wk::blockKind(b);
        const QTextBlock prev = b.previous();
        const int pk = prev.isValid() ? wk::blockKind(prev) : -1;
        QTextBlockFormat bf;
        bf.setProperty(wk::KindProp, kind);
        bf.setLineHeight(qBound(115.0, style.lineHeight * 88, 200.0), QTextBlockFormat::ProportionalHeight);
        bf.setAlignment(style.justify ? Qt::AlignJustify : Qt::AlignLeft);
        double scale = 1.0;
        switch (kind) {
        case wk::H1:
            bf.setAlignment(Qt::AlignHCenter);
            bf.setTopMargin(pt * 5);
            bf.setBottomMargin(pt * 2.2);
            if (!firstH1 || titlePageBefore)
                bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
            firstH1 = false;
            scale = 1.5;
            break;
        case wk::H2:
            bf.setAlignment(Qt::AlignHCenter);
            bf.setTopMargin(pt * 1.8);
            bf.setBottomMargin(pt * 0.9);
            scale = 1.2;
            break;
        case wk::H3:
            bf.setAlignment(Qt::AlignLeft);
            bf.setTopMargin(pt * 1.2);
            bf.setBottomMargin(pt * 0.4);
            scale = 1.05;
            break;
        case wk::Scene:
            bf.setAlignment(Qt::AlignHCenter);
            bf.setTopMargin(pt * 0.8);
            bf.setBottomMargin(pt * 0.8);
            break;
        case wk::Quote:
            bf.setLeftMargin(pt * 2);
            bf.setRightMargin(pt * 2);
            bf.setTopMargin(pt * 0.5);
            bf.setBottomMargin(pt * 0.5);
            scale = 0.95;
            break;
        default:
            if (pk == wk::Para || pk == wk::Quote)
                bf.setTextIndent(pt * style.indent);
            break;
        }
        // A part title: a lone H2 right before a chapter heading is not
        // special; parts are marked with a property by the caller.
        if (b.blockFormat().boolProperty(QTextFormat::UserProperty + 50)) {
            bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore | QTextFormat::PageBreak_AlwaysAfter);
            bf.setTopMargin(pt * 12);
            bf.setAlignment(Qt::AlignHCenter);
            bf.setProperty(QTextFormat::UserProperty + 50, true);
            scale = 1.1;
        }
        c.setPosition(b.position());
        c.setBlockFormat(bf);
        c.setPosition(b.position());
        c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        QTextCharFormat cf;
        cf.setFontPointSize(pt * scale);
        if (kind == wk::H1)
            cf.setFontLetterSpacing(103);
        c.mergeCharFormat(cf);
    }
    c.endEditBlock();
}

bool horizontalPdf(const Project &project, const QVector<Chapter> &chapters, QPdfWriter &writer, const Options &opt)
{
    const BookStyle style = project.style();
    const double pt = bodyPointsFor(opt.pageSize);
    QTextDocument doc;
    RubyObject::install(&doc);
    QFont f(style.fontFamily);
    f.setPointSizeF(pt);
    doc.setDefaultFont(f);

    QTextCursor c(&doc);
    bool first = true;
    auto newBlock = [&](const QTextBlockFormat &bf) {
        if (first)
            c.setBlockFormat(bf);
        else
            c.insertBlock(bf, QTextCharFormat());
        first = false;
    };

    if (opt.titlePage) {
        QTextBlockFormat bf;
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(pt * 16);
        newBlock(bf);
        QTextCharFormat tf;
        tf.setFontPointSize(pt * 2.2);
        tf.setFontItalic(true);
        c.insertText(project.title(), tf);
        if (!project.author().isEmpty()) {
            QTextBlockFormat af;
            af.setAlignment(Qt::AlignHCenter);
            af.setTopMargin(pt * 1.5);
            c.insertBlock(af);
            QTextCharFormat cf;
            cf.setFontItalic(true);
            cf.setFontPointSize(pt * 1.1);
            c.insertText(project.author(), cf);
        }
    }

    for (const Chapter &ch : chapters) {
        if (!ch.partTitle.isEmpty()) {
            QTextBlockFormat bf;
            bf.setProperty(wk::KindProp, int(wk::H2));
            bf.setProperty(QTextFormat::UserProperty + 50, true);
            newBlock(bf);
            c.insertText(ch.partTitle.toUpper());
        }
        if (ch.blocks.isEmpty())
            continue;
        QTextBlockFormat bf;
        bf.setProperty(wk::KindProp, ch.blocks.first().kind);
        newBlock(bf);
        md::insertBlocks(c, ch.blocks);
    }

    // Only blocks with a kind get book typesetting; the title page keeps its own.
    typesetForPrint(doc, style, pt, opt.titlePage);
    if (opt.titlePage) {
        // Re-apply the title page look that the pass above normalised.
        QTextBlock t = doc.begin();
        QTextCursor tc(t);
        QTextBlockFormat bf;
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(pt * 16);
        tc.setBlockFormat(bf);
        tc.select(QTextCursor::BlockUnderCursor);
        QTextCharFormat tf;
        tf.setFontPointSize(pt * 2.2);
        tc.mergeCharFormat(tf);
        if (!project.author().isEmpty()) {
            QTextCursor ac(t.next());
            QTextBlockFormat af;
            af.setAlignment(Qt::AlignHCenter);
            af.setTopMargin(pt * 1.5);
            ac.setBlockFormat(af);
        }
    }

    RubyObject::setForcedInk(Qt::black);
    doc.print(&writer);
    RubyObject::setForcedInk(QColor());
    return true;
}

bool verticalPdf(const Project &project, const QVector<Chapter> &chapters, QPdfWriter &writer, const Options &opt)
{
    const BookStyle style = project.style();
    const double pt = bodyPointsFor(opt.pageSize);
    const qreal em = pt * kDpi / 72.0;

    QPainter p;
    if (!p.begin(&writer))
        return false;
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect page = writer.pageLayout().paintRectPixels(kDpi);
    const qreal W = page.width();
    const qreal footer = em * 2.2;
    const qreal H = page.height() - footer;

    VerticalLayout::PaintOptions po;
    po.selStart = po.selEnd = -1;
    po.ink = Qt::black;
    po.dim = Qt::black;

    int pageNo = 0;
    bool needNewPage = false;
    auto newPage = [&] {
        if (needNewPage)
            writer.newPage();
        needNewPage = true;
        ++pageNo;
    };
    auto pageNumber = [&] {
        QFont f(style.verticalFontFamily);
        f.setPixelSize(qRound(em * 0.75));
        p.setFont(f);
        p.setPen(Qt::black);
        p.drawText(QRectF(0, page.height() - footer * 0.7, W, footer * 0.7), Qt::AlignCenter, QString::number(pageNo));
    };
    // A short centred page (title, part) laid out vertically.
    auto centredPage = [&](const QVector<md::Block> &blocks) {
        QTextDocument d;
        fillDocument(d, blocks);
        VerticalLayout lay;
        VerticalLayout::Params params = VerticalEditor::paramsFor(style, H);
        params.em = em;
        params.indent = false;
        lay.build(&d, params);
        newPage();
        lay.paint(&p, QPointF(W / 2 + lay.totalWidth() / 2, 0), QRectF(0, 0, W, H), po);
    };

    if (opt.titlePage) {
        QVector<md::Block> t;
        md::Block h;
        h.kind = wk::H1;
        h.spans.append({project.title(), {}, false, false});
        t << h;
        if (!project.author().isEmpty()) {
            md::Block a;
            a.kind = wk::H3;
            a.spans.append({project.author(), {}, false, false});
            t << a;
        }
        centredPage(t);
    }

    for (const Chapter &ch : chapters) {
        if (!ch.partTitle.isEmpty()) {
            md::Block b;
            b.kind = wk::H2;
            b.spans.append({ch.partTitle, {}, false, false});
            centredPage({b});
        }
        if (ch.blocks.isEmpty())
            continue;
        QTextDocument d;
        fillDocument(d, ch.blocks);
        VerticalLayout lay;
        VerticalLayout::Params params = VerticalEditor::paramsFor(style, H);
        params.em = em;
        lay.build(&d, params);
        const auto &cols = lay.columns();
        int start = 0;
        while (start < cols.size()) {
            int end = start;
            while (end + 1 < cols.size()) {
                const qreal used = cols[end + 1].right + cols[end + 1].width - cols[start].right;
                if (used > W)
                    break;
                ++end;
            }
            newPage();
            lay.paintRange(&p, QPointF(W, 0), start, end, po);
            pageNumber();
            start = end + 1;
        }
    }
    p.end();
    return true;
}

}

bool pdf(const Project &project, const QString &path, const Options &opt, QString *error)
{
    const QVector<Chapter> chapters = compile(project);
    QPdfWriter writer(path);
    writer.setResolution(kDpi);
    writer.setPageSize(pageSizeFor(opt.pageSize));
    writer.setTitle(project.title());
    writer.setCreator(QStringLiteral("Sho"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    writer.setAuthor(project.author());
#endif
    if (project.style().vertical) {
        writer.setPageMargins(QMarginsF(16, 18, 16, 14), QPageLayout::Millimeter);
        if (!verticalPdf(project, chapters, writer, opt)) {
            if (error)
                *error = QStringLiteral("Could not write the PDF.");
            return false;
        }
        return true;
    }
    writer.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
    return horizontalPdf(project, chapters, writer, opt);
}

}
