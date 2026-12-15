#include "export/Exporter.h"

#include "export/Zip.h"
#include "model/DocFormat.h"
#include "model/Project.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QUuid>

namespace Exporter {

QVector<Chapter> compile(const Project &project)
{
    QVector<Chapter> out;
    for (const Entry &e : project.entries()) {
        if (e.type == Entry::Chapter) {
            out.append({QString(), md::parse(project.readChapter(e.id))});
            continue;
        }
        bool first = true;
        for (const Entry &c : e.children) {
            out.append({first ? e.title : QString(), md::parse(project.readChapter(c.id))});
            first = false;
        }
        if (e.children.isEmpty())
            out.append({e.title, {}});
    }
    return out;
}

QString language(const QVector<Chapter> &chapters)
{
    int kana = 0, han = 0, hangul = 0, viet = 0, letters = 0;
    static const QString vietOnly = QStringLiteral("ăâđêôơưĂÂĐÊÔƠƯạảấầẩẫậắằẳẵặẹẻẽếềểễệỉịọỏốồổỗộớờởỡợụủứừửữựỳỵỷỹ");
    for (const Chapter &c : chapters) {
        for (const md::Block &b : c.blocks) {
            for (QChar ch : b.plain()) {
                const ushort u = ch.unicode();
                if ((u >= 0x3040 && u <= 0x30FF))
                    ++kana;
                else if (wk::isKanji(ch))
                    ++han;
                else if (u >= 0xAC00 && u <= 0xD7AF)
                    ++hangul;
                else if (vietOnly.contains(ch))
                    ++viet;
                if (ch.isLetter())
                    ++letters;
            }
        }
    }
    if (kana > 20)
        return QStringLiteral("ja");
    if (hangul > 20)
        return QStringLiteral("ko");
    if (han > 20 && han > letters / 3)
        return QStringLiteral("zh");
    if (viet > 10 && viet * 30 > letters)
        return QStringLiteral("vi");
    return QStringLiteral("en");
}

static QString esc(QString s)
{
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;").replace('"', "&quot;");
    return s;
}

static QString headingText(const QVector<md::Block> &blocks, int fallbackNo)
{
    for (const md::Block &b : blocks) {
        if (b.kind == wk::H1)
            return b.plain().trimmed();
    }
    return QStringLiteral("Chapter %1").arg(fallbackNo);
}

// ---------------------------------------------------------------- EPUB

static QString htmlSpans(const QVector<md::Span> &spans)
{
    QString out;
    for (const md::Span &s : spans) {
        QString t = s.ruby.isEmpty() ? esc(s.text) : QStringLiteral("<ruby>%1<rt>%2</rt></ruby>").arg(esc(s.text), esc(s.ruby));
        if (s.italic)
            t = "<em>" + t + "</em>";
        if (s.bold)
            t = "<strong>" + t + "</strong>";
        out += t;
    }
    return out;
}

static QString xhtml(const QString &lang, const QString &title, const QString &body, bool vertical)
{
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE html>\n"
               "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\" xml:lang=\"%1\" lang=\"%1\"%4>\n"
               "<head>\n<meta charset=\"UTF-8\"/>\n<title>%2</title>\n<link rel=\"stylesheet\" type=\"text/css\" href=\"style.css\"/>\n</head>\n"
               "<body>\n%3</body>\n</html>\n")
        .arg(lang, esc(title), body, vertical ? QStringLiteral(" class=\"vrtl\"") : QString());
}

static QString chapterBody(const QVector<md::Block> &blocks, bool vertical)
{
    QString out;
    int prev = -1;
    bool inQuote = false;
    for (const md::Block &b : blocks) {
        if (inQuote && b.kind != wk::Quote) {
            out += "</blockquote>\n";
            inQuote = false;
        }
        switch (b.kind) {
        case wk::H1: out += "<h1>" + htmlSpans(b.spans) + "</h1>\n"; break;
        case wk::H2: out += "<h2>" + htmlSpans(b.spans) + "</h2>\n"; break;
        case wk::H3: out += "<h3>" + htmlSpans(b.spans) + "</h3>\n"; break;
        case wk::Scene:
            out += vertical ? QStringLiteral("<p class=\"scene\">◇</p>\n") : QStringLiteral("<p class=\"scene\">*&#160;&#160;&#160;*&#160;&#160;&#160;*</p>\n");
            break;
        case wk::Quote:
            if (!inQuote) {
                out += "<blockquote>\n";
                inQuote = true;
            }
            out += "<p>" + htmlSpans(b.spans) + "</p>\n";
            break;
        default:
            if (b.spans.isEmpty())
                out += "<p class=\"blank\"><br/></p>\n";
            else if (prev != wk::Para && prev != wk::Quote)
                out += "<p class=\"first\">" + htmlSpans(b.spans) + "</p>\n";
            else
                out += "<p>" + htmlSpans(b.spans) + "</p>\n";
        }
        prev = b.kind;
    }
    if (inQuote)
        out += "</blockquote>\n";
    return out;
}

bool epub(const Project &project, const QString &path, const Options &opt, QString *error)
{
    const BookStyle style = project.style();
    const QVector<Chapter> chapters = compile(project);
    const QString lang = language(chapters);
    const bool vertical = style.vertical;
    const QString title = project.title().isEmpty() ? QStringLiteral("Untitled") : project.title();

    ZipWriter zip;
    zip.add("mimetype", "application/epub+zip", false);
    zip.add("META-INF/container.xml",
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
            "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles>\n"
            "</container>\n");

    QString css = QStringLiteral(
        "body { font-family: serif; line-height: 1.65; margin: 0 4%; }\n"
        "p { margin: 0; text-indent: %1em; text-align: %2; }\n"
        "p.first, p.scene, p.blank, blockquote p { text-indent: 0; }\n"
        "h1 { text-align: center; font-weight: normal; font-size: 1.5em; letter-spacing: 0.06em; margin: 3em 0 1.5em; }\n"
        "h2 { text-align: center; font-weight: normal; font-size: 1.2em; margin: 1.8em 0 0.9em; }\n"
        "h3 { font-weight: normal; font-style: italic; font-size: 1.05em; margin: 1.2em 0 0.4em; }\n"
        "p.scene { text-align: center; margin: 0.9em 0; }\n"
        "blockquote { margin: 0.6em 2em; }\n"
        "rt { font-size: 0.5em; }\n"
        ".titlepage { text-align: center; }\n"
        ".titlepage h1 { margin-top: 35%; font-size: 2.1em; font-style: italic; letter-spacing: 0; }\n"
        ".titlepage p { text-align: center; text-indent: 0; font-style: italic; }\n"
        "h1.part { margin-top: 40%; font-size: 1.1em; letter-spacing: 0.2em; text-transform: uppercase; }\n")
                      .arg(style.indent > 0 ? (vertical ? 1.0 : style.indent) : 0)
                      .arg(style.justify ? "justify" : "left");
    if (vertical) {
        css += QStringLiteral(
            "html.vrtl { writing-mode: vertical-rl; -webkit-writing-mode: vertical-rl; -epub-writing-mode: vertical-rl; }\n"
            "html.vrtl body { margin: 4% 0; }\n"
            "html.vrtl h1 { margin: 0 1.5em 0 2em; }\n"
            "html.vrtl .titlepage h1, html.vrtl h1.part { margin: 0 30% 0 0; }\n");
    }
    zip.add("OEBPS/style.css", css.toUtf8());

    QStringList manifest, spine, nav;
    if (opt.titlePage) {
        QString body = QStringLiteral("<section class=\"titlepage\" epub:type=\"titlepage\">\n<h1>%1</h1>\n").arg(esc(title));
        if (!project.author().isEmpty())
            body += QStringLiteral("<p>%1</p>\n").arg(esc(project.author()));
        body += "</section>\n";
        zip.add("OEBPS/title.xhtml", xhtml(lang, title, body, vertical).toUtf8());
        manifest << "<item id=\"titlepage\" href=\"title.xhtml\" media-type=\"application/xhtml+xml\"/>";
        spine << "<itemref idref=\"titlepage\"/>";
    }

    int n = 0, partNo = 0, chapterNo = 0;
    for (const Chapter &c : chapters) {
        if (!c.partTitle.isEmpty()) {
            const QString id = QStringLiteral("part%1").arg(++partNo);
            zip.add("OEBPS/" + id + ".xhtml",
                    xhtml(lang, c.partTitle, "<section epub:type=\"part\"><h1 class=\"part\">" + esc(c.partTitle) + "</h1></section>\n", vertical).toUtf8());
            manifest << QStringLiteral("<item id=\"%1\" href=\"%1.xhtml\" media-type=\"application/xhtml+xml\"/>").arg(id);
            spine << QStringLiteral("<itemref idref=\"%1\"/>").arg(id);
            nav << QStringLiteral("<li><a href=\"%1.xhtml\">%2</a></li>").arg(id, esc(c.partTitle));
        }
        if (c.blocks.isEmpty())
            continue;
        const QString id = QStringLiteral("ch%1").arg(++n, 3, 10, QLatin1Char('0'));
        const QString heading = headingText(c.blocks, ++chapterNo);
        zip.add("OEBPS/" + id + ".xhtml",
                xhtml(lang, heading, "<section epub:type=\"chapter\">\n" + chapterBody(c.blocks, vertical) + "</section>\n", vertical).toUtf8());
        manifest << QStringLiteral("<item id=\"%1\" href=\"%1.xhtml\" media-type=\"application/xhtml+xml\"/>").arg(id);
        spine << QStringLiteral("<itemref idref=\"%1\"/>").arg(id);
        nav << QStringLiteral("<li><a href=\"%1.xhtml\">%2</a></li>").arg(id, esc(heading));
    }

    zip.add("OEBPS/nav.xhtml",
            xhtml(lang, title, "<nav epub:type=\"toc\" id=\"toc\">\n<h1>" + esc(title) + "</h1>\n<ol>\n" + nav.join('\n') + "\n</ol>\n</nav>\n", false).toUtf8());

    const QUuid uid = QUuid::createUuidV5(QUuid("6ba7b811-9dad-11d1-80b4-00c04fd430c8"), project.dir());
    const QString opf = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"bookid\" xml:lang=\"%1\">\n"
        "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
        "<dc:identifier id=\"bookid\">urn:uuid:%2</dc:identifier>\n"
        "<dc:title>%3</dc:title>\n"
        "<dc:creator>%4</dc:creator>\n"
        "<dc:language>%1</dc:language>\n"
        "<meta property=\"dcterms:modified\">%5</meta>\n"
        "<meta name=\"generator\" content=\"Wriink\"/>\n"
        "</metadata>\n"
        "<manifest>\n"
        "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n"
        "<item id=\"css\" href=\"style.css\" media-type=\"text/css\"/>\n"
        "%6\n"
        "</manifest>\n"
        "<spine%7>\n%8\n</spine>\n"
        "</package>\n")
                            .arg(lang, uid.toString(QUuid::WithoutBraces), esc(title), esc(project.author()),
                                 QDateTime::currentDateTimeUtc().toString("yyyy-MM-ddThh:mm:ssZ"), manifest.join('\n'),
                                 vertical ? QStringLiteral(" page-progression-direction=\"rtl\"") : QString(), spine.join('\n'));
    zip.add("OEBPS/content.opf", opf.toUtf8());
    return zip.save(path, error);
}

// ---------------------------------------------------------------- DOCX

struct PageSpec {
    int w, h, margin;   // twips
    double bodyPt;
};

static PageSpec pageSpec(const QString &size)
{
    if (size == "A4")
        return {11906, 16838, 1440, 12};
    if (size == "6x9")
        return {8640, 12960, 1080, 11};
    return {8391, 11906, 1020, 10.5};
}

static QString wText(const QString &t)
{
    return QStringLiteral("<w:t xml:space=\"preserve\">%1</w:t>").arg(esc(t));
}

static QString wRuns(const QVector<md::Span> &spans, int bodyHalf, const QString &lang)
{
    QString out;
    for (const md::Span &s : spans) {
        QString rpr;
        if (s.bold)
            rpr += "<w:b/>";
        if (s.italic)
            rpr += "<w:i/>";
        const QString rPr = rpr.isEmpty() ? QString() : "<w:rPr>" + rpr + "</w:rPr>";
        if (s.ruby.isEmpty()) {
            out += "<w:r>" + rPr + wText(s.text) + "</w:r>";
            continue;
        }
        const int rubyHalf = qMax(8, bodyHalf / 2);
        out += QStringLiteral(
                   "<w:r>%1<w:ruby><w:rubyPr><w:rubyAlign w:val=\"distributeSpace\"/><w:hps w:val=\"%2\"/>"
                   "<w:hpsRaise w:val=\"%3\"/><w:hpsBaseText w:val=\"%4\"/><w:lid w:val=\"%5\"/></w:rubyPr>"
                   "<w:rt><w:r><w:rPr><w:sz w:val=\"%2\"/></w:rPr>%6</w:r></w:rt>"
                   "<w:rubyBase><w:r>%1%7</w:r></w:rubyBase></w:ruby></w:r>")
                   .arg(rPr)
                   .arg(rubyHalf)
                   .arg(bodyHalf - 2)
                   .arg(bodyHalf)
                   .arg(lang == "ja" ? QStringLiteral("ja-JP") : lang, wText(s.ruby), wText(s.text));
    }
    return out;
}

static QString wPara(const QString &style, const QString &runs)
{
    return QStringLiteral("<w:p><w:pPr><w:pStyle w:val=\"%1\"/></w:pPr>%2</w:p>\n").arg(style, runs);
}

bool docx(const Project &project, const QString &path, const Options &opt, QString *error)
{
    const BookStyle style = project.style();
    const QVector<Chapter> chapters = compile(project);
    const QString lang = language(chapters);
    const PageSpec page = pageSpec(opt.pageSize);
    const int bodyHalf = qRound(page.bodyPt * 2);
    const QString font = style.vertical ? style.verticalFontFamily : style.fontFamily;
    const int indentTw = qRound(page.bodyPt * 20 * (style.vertical ? 1.0 : style.indent));
    const QString title = project.title().isEmpty() ? QStringLiteral("Untitled") : project.title();
    const QString langTag = lang == "ja" ? "ja-JP" : lang == "vi" ? "vi-VN" : lang == "zh" ? "zh-CN" : lang == "ko" ? "ko-KR" : "en-GB";

    QString body;
    if (opt.titlePage) {
        body += wPara("Title", "<w:r>" + wText(title) + "</w:r>");
        if (!project.author().isEmpty())
            body += wPara("Author", "<w:r>" + wText(project.author()) + "</w:r>");
    }
    bool firstChapter = true;
    for (const Chapter &c : chapters) {
        if (!c.partTitle.isEmpty())
            body += wPara("Part", "<w:r>" + wText(c.partTitle) + "</w:r>");
        int prev = -1;
        bool headingSeen = false;
        for (const md::Block &b : c.blocks) {
            const QString runs = wRuns(b.spans, bodyHalf, lang);
            switch (b.kind) {
            case wk::H1:
                // The first heading after the title page still needs its own page.
                body += wPara((!headingSeen && (opt.titlePage || !firstChapter)) ? "Heading1" : "Heading1NoBreak", runs);
                headingSeen = true;
                break;
            case wk::H2: body += wPara("Heading2", runs); break;
            case wk::H3: body += wPara("Heading3", runs); break;
            case wk::Scene: body += wPara("Scene", "<w:r>" + wText(style.vertical ? "◇" : "*   *   *") + "</w:r>"); break;
            case wk::Quote: body += wPara("Quote", runs); break;
            default:
                body += wPara((prev != wk::Para && prev != wk::Quote) || b.spans.isEmpty() ? "FirstParagraph" : "Normal", runs);
            }
            prev = b.kind;
        }
        firstChapter = false;
    }

    const QString sect = QStringLiteral(
                             "<w:sectPr><w:footerReference w:type=\"default\" r:id=\"rIdFooter\"/>"
                             "<w:pgSz w:w=\"%1\" w:h=\"%2\"/>"
                             "<w:pgMar w:top=\"%3\" w:right=\"%3\" w:bottom=\"%3\" w:left=\"%3\" w:header=\"567\" w:footer=\"567\" w:gutter=\"0\"/>"
                             "%4<w:titlePg/></w:sectPr>")
                             .arg(page.w)
                             .arg(page.h)
                             .arg(page.margin)
                             .arg(style.vertical ? QStringLiteral("<w:textDirection w:val=\"tbRl\"/>") : QString());

    const QString document = QStringLiteral(
                                 "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                                 "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
                                 "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">\n"
                                 "<w:body>\n%1%2</w:body>\n</w:document>\n")
                                 .arg(body, sect);

    const QString jc = style.justify ? "both" : "left";
    auto pstyle = [&](const QString &id, const QString &name, const QString &ppr, const QString &rpr,
                      const QString &next = QString()) {
        return QStringLiteral("<w:style w:type=\"paragraph\" w:styleId=\"%1\"><w:name w:val=\"%2\"/><w:basedOn w:val=\"Normal\"/>%3"
                              "<w:pPr>%4</w:pPr><w:rPr>%5</w:rPr></w:style>\n")
            .arg(id, name, next.isEmpty() ? QString() : "<w:next w:val=\"" + next + "\"/>", ppr, rpr);
    };
    const int h1 = qRound(bodyHalf * 1.5), h2 = qRound(bodyHalf * 1.2), h3 = qRound(bodyHalf * 1.05);
    QString styles = QStringLiteral(
                         "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                         "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
                         "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"%1\" w:hAnsi=\"%1\" w:eastAsia=\"%1\" w:cs=\"%1\"/>"
                         "<w:sz w:val=\"%2\"/><w:szCs w:val=\"%2\"/><w:lang w:val=\"%3\" w:eastAsia=\"ja-JP\"/></w:rPr></w:rPrDefault>"
                         "<w:pPrDefault><w:pPr><w:spacing w:after=\"0\" w:line=\"%4\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>\n"
                         "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/>"
                         "<w:pPr><w:ind w:firstLine=\"%5\"/><w:jc w:val=\"%6\"/></w:pPr></w:style>\n")
                         .arg(font)
                         .arg(bodyHalf)
                         .arg(langTag)
                         .arg(qRound(240 * qBound(1.0, style.lineHeight * 0.85, 2.0)))
                         .arg(indentTw)
                         .arg(jc);
    styles += pstyle("FirstParagraph", "First Paragraph", "<w:ind w:firstLine=\"0\"/>", "");
    styles += pstyle("Title", "Title", "<w:spacing w:before=\"3600\" w:after=\"240\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/>",
                     QStringLiteral("<w:i/><w:sz w:val=\"%1\"/>").arg(bodyHalf * 2));
    styles += pstyle("Author", "Author", "<w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/>", "<w:i/>");
    styles += pstyle("Part", "Part", "<w:pageBreakBefore/><w:spacing w:before=\"3600\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/><w:outlineLvl w:val=\"0\"/>",
                     "<w:caps/><w:spacing w:val=\"40\"/>");
    styles += pstyle("Heading1", "heading 1", "<w:keepNext/><w:pageBreakBefore/><w:spacing w:before=\"1440\" w:after=\"480\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/><w:outlineLvl w:val=\"0\"/>",
                     QStringLiteral("<w:spacing w:val=\"20\"/><w:sz w:val=\"%1\"/>").arg(h1), "FirstParagraph");
    styles += pstyle("Heading1NoBreak", "heading 1 (no break)", "<w:keepNext/><w:spacing w:before=\"1440\" w:after=\"480\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/><w:outlineLvl w:val=\"0\"/>",
                     QStringLiteral("<w:spacing w:val=\"20\"/><w:sz w:val=\"%1\"/>").arg(h1), "FirstParagraph");
    styles += pstyle("Heading2", "heading 2", "<w:keepNext/><w:spacing w:before=\"480\" w:after=\"240\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/><w:outlineLvl w:val=\"1\"/>",
                     QStringLiteral("<w:sz w:val=\"%1\"/>").arg(h2), "FirstParagraph");
    styles += pstyle("Heading3", "heading 3", "<w:keepNext/><w:spacing w:before=\"320\" w:after=\"120\"/><w:ind w:firstLine=\"0\"/><w:outlineLvl w:val=\"2\"/>",
                     QStringLiteral("<w:i/><w:sz w:val=\"%1\"/>").arg(h3), "FirstParagraph");
    styles += pstyle("Scene", "Scene Break", "<w:spacing w:before=\"240\" w:after=\"240\"/><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/>", "", "FirstParagraph");
    styles += pstyle("Quote", "Quote", "<w:spacing w:before=\"120\" w:after=\"120\"/><w:ind w:left=\"720\" w:right=\"720\" w:firstLine=\"0\"/>", "");
    styles += "<w:style w:type=\"paragraph\" w:styleId=\"Footer\"><w:name w:val=\"footer\"/><w:basedOn w:val=\"Normal\"/>"
              "<w:pPr><w:ind w:firstLine=\"0\"/><w:jc w:val=\"center\"/></w:pPr></w:style>\n";
    styles += "</w:styles>\n";

    const QString footer = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<w:ftr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
        "<w:p><w:pPr><w:pStyle w:val=\"Footer\"/></w:pPr>"
        "<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText xml:space=\"preserve\"> PAGE </w:instrText></w:r>"
        "<w:r><w:fldChar w:fldCharType=\"separate\"/></w:r><w:r><w:t>1</w:t></w:r><w:r><w:fldChar w:fldCharType=\"end\"/></w:r>"
        "</w:p></w:ftr>\n");

    const QString core = QStringLiteral(
                             "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                             "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
                             "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" "
                             "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
                             "<dc:title>%1</dc:title><dc:creator>%2</dc:creator>"
                             "<dcterms:created xsi:type=\"dcterms:W3CDTF\">%3</dcterms:created></cp:coreProperties>\n")
                             .arg(esc(title), esc(project.author()), QDateTime::currentDateTimeUtc().toString("yyyy-MM-ddThh:mm:ssZ"));

    ZipWriter zip;
    zip.add("[Content_Types].xml",
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
            "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
            "<Override PartName=\"/word/footer1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml\"/>"
            "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
            "</Types>\n");
    zip.add("_rels/.rels",
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
            "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
            "</Relationships>\n");
    zip.add("word/_rels/document.xml.rels",
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rIdStyles\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
            "<Relationship Id=\"rIdFooter\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer\" Target=\"footer1.xml\"/>"
            "</Relationships>\n");
    zip.add("word/document.xml", document.toUtf8());
    zip.add("word/styles.xml", styles.toUtf8());
    zip.add("word/footer1.xml", footer.toUtf8());
    zip.add("docProps/core.xml", core.toUtf8());
    return zip.save(path, error);
}

}
