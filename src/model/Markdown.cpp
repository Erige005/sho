#include "model/Markdown.h"

#include "model/DocFormat.h"

#include <QFont>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

namespace md {

QString Block::plain() const
{
    QString s;
    for (const Span &sp : spans)
        s += sp.text;
    return s;
}

// ---------------------------------------------------------------- parsing

static bool hasLaterStar(const QString &line, int from)
{
    for (int i = from; i < line.size(); ++i) {
        if (line[i] == '\\') {
            ++i;
            continue;
        }
        if (line[i] == '*')
            return true;
    }
    return false;
}

QVector<Span> parseInline(const QString &line)
{
    QVector<Span> out;
    QString buf;
    bool italic = false, bold = false;
    const int n = line.size();

    auto flush = [&] {
        if (!buf.isEmpty()) {
            Span s;
            s.text = buf;
            s.italic = italic;
            s.bold = bold;
            out.append(s);
            buf.clear();
        }
    };
    auto pushRuby = [&](const QString &base, const QString &ruby) {
        flush();
        Span s;
        s.text = base;
        s.ruby = ruby;
        s.italic = italic;
        s.bold = bold;
        out.append(s);
    };

    for (int i = 0; i < n;) {
        const QChar c = line[i];

        if (c == '\\' && i + 1 < n) {
            buf += line[i + 1];
            i += 2;
            continue;
        }

        if (c == '*') {
            int k = 0;
            while (i + k < n && line[i + k] == '*')
                ++k;
            const int take = qMin(k, 3);
            const bool opening = (take == 1 && !italic) || (take == 2 && !bold) || (take == 3 && !(italic && bold));
            if (opening && !hasLaterStar(line, i + take)) {
                buf += QString(take, '*');
                i += take;
                continue;
            }
            flush();
            if (take == 3) {
                italic = !italic;
                bold = !bold;
            } else if (take == 2) {
                bold = !bold;
            } else {
                italic = !italic;
            }
            i += take;
            continue;
        }

        if (c == QChar(0xFF5C) || c == '|') {
            const int open = line.indexOf(QChar(0x300A), i + 1);
            const int close = open > 0 ? line.indexOf(QChar(0x300B), open + 1) : -1;
            if (open > i + 1 && close > open + 1 && open - i <= 60) {
                pushRuby(line.mid(i + 1, open - i - 1), line.mid(open + 1, close - open - 1));
                i = close + 1;
                continue;
            }
            buf += c;
            ++i;
            continue;
        }

        if (c == QChar(0x300A)) {
            const int close = line.indexOf(QChar(0x300B), i + 1);
            int k = buf.size();
            while (k > 0 && wk::isKanji(buf[k - 1]))
                --k;
            if (close > i + 1 && k < buf.size()) {
                const QString base = buf.mid(k);
                buf.truncate(k);
                pushRuby(base, line.mid(i + 1, close - i - 1));
                i = close + 1;
                continue;
            }
            buf += c;
            ++i;
            continue;
        }

        buf += c;
        ++i;
    }
    flush();
    return out;
}

static const QRegularExpression &sceneRe()
{
    static const QRegularExpression re(QStringLiteral("^\\s*(?:(?:[*\\-_]\\s*){3,}|[⁂◇◆＊※]{1,3}(?:\\s*[⁂◇◆＊※]){0,2})\\s*$"));
    return re;
}

static const QRegularExpression &headingRe()
{
    static const QRegularExpression re(QStringLiteral("^ {0,3}(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    return re;
}

static Block parseLine(const QString &line)
{
    Block b;
    const QString t = line.trimmed();
    if (t == "<br>" || t == "<br/>" || t == "<br />")
        return b;
    if (sceneRe().match(line).hasMatch()) {
        b.kind = wk::Scene;
        return b;
    }
    if (const auto m = headingRe().match(line); m.hasMatch()) {
        const int level = m.captured(1).size();
        b.kind = level == 1 ? wk::H1 : level == 2 ? wk::H2 : wk::H3;
        b.spans = parseInline(m.captured(2));
        return b;
    }
    if (line.startsWith('>')) {
        b.kind = wk::Quote;
        QString rest = line.mid(1);
        if (rest.startsWith(' '))
            rest.remove(0, 1);
        b.spans = parseInline(rest);
        return b;
    }
    b.spans = parseInline(line);
    return b;
}

QVector<Block> parse(const QString &markdown)
{
    QVector<Block> out;
    QString text = markdown;
    text.replace("\r\n", "\n").replace('\r', '\n');
    const QStringList lines = text.split('\n');

    int blanks = 0;
    bool any = false;
    for (const QString &raw : lines) {
        QString line = raw;
        while (!line.isEmpty() && (line.back() == ' ' || line.back() == '\t'))
            line.chop(1);
        if (line.isEmpty()) {
            ++blanks;
            continue;
        }
        if (any) {
            for (int i = 1; i < blanks; ++i)
                out.append(Block());
        }
        blanks = 0;
        any = true;
        out.append(parseLine(line));
    }
    return out;
}

// ------------------------------------------------------------ serializing

static QString escapeText(const QString &s)
{
    QString o;
    o.reserve(s.size());
    for (QChar c : s) {
        if (c == '\\' || c == '*' || c == '|' || c == QChar(0xFF5C) || c == QChar(0x300A))
            o += '\\';
        if (c == QChar::LineSeparator || c == QChar::ParagraphSeparator || c == '\n')
            c = ' ';
        o += c;
    }
    return o;
}

static QString serializeInline(const QVector<Span> &spans)
{
    // Merge neighbours with identical emphasis so markers stay sparse.
    QVector<Span> merged;
    for (const Span &s : spans) {
        if (s.text.isEmpty())
            continue;
        if (!merged.isEmpty() && s.ruby.isEmpty() && merged.back().ruby.isEmpty()
            && merged.back().italic == s.italic && merged.back().bold == s.bold) {
            merged.back().text += s.text;
        } else {
            merged.append(s);
        }
    }

    QString out;
    for (const Span &s : merged) {
        QString core = s.ruby.isEmpty()
            ? escapeText(s.text)
            : QString(QChar(0xFF5C)) + escapeText(s.text) + QChar(0x300A) + escapeText(s.ruby) + QChar(0x300B);
        const QString m = s.bold && s.italic ? QStringLiteral("***") : s.bold ? QStringLiteral("**") : s.italic ? QStringLiteral("*") : QString();
        // Markers hugging whitespace are fragile in other readers; keep the
        // whitespace outside the markers.
        if (!m.isEmpty()) {
            int lead = 0, trail = 0;
            while (lead < core.size() && core[lead].isSpace())
                ++lead;
            while (trail < core.size() - lead && core[core.size() - 1 - trail].isSpace())
                ++trail;
            core = core.left(lead) + m + core.mid(lead, core.size() - lead - trail) + m + core.right(trail);
        }
        out += core;
    }
    return out;
}

QString serialize(const QVector<Block> &blocks)
{
    QStringList lines;
    for (const Block &b : blocks) {
        if (b.kind == wk::Scene) {
            lines << QStringLiteral("* * *");
            continue;
        }
        const QString body = serializeInline(b.spans);
        switch (b.kind) {
        case wk::H1: lines << "# " + body; break;
        case wk::H2: lines << "## " + body; break;
        case wk::H3: lines << "### " + body; break;
        case wk::Quote: lines << (body.isEmpty() ? QStringLiteral(">") : "> " + body); break;
        default:
            if (body.trimmed().isEmpty()) {
                lines << (body.isEmpty() ? QStringLiteral("<br>") : body);
            } else if (body.startsWith('#') || body.startsWith('>') || sceneRe().match(body).hasMatch()
                       || body.startsWith("<br")) {
                lines << "\\" + body;
            } else {
                lines << body;
            }
        }
    }
    return lines.join(QStringLiteral("\n\n")) + '\n';
}

// ---------------------------------------------------------- QTextDocument

static QVector<Block> blocksInRange(const QTextDocument *doc, int from, int to)
{
    QVector<Block> out;
    for (QTextBlock tb = doc->findBlock(from); tb.isValid() && tb.position() <= to; tb = tb.next()) {
        Block b;
        b.kind = wk::blockKind(tb);
        for (auto it = tb.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid())
                continue;
            const int fs = qMax(frag.position(), from);
            const int fe = qMin(frag.position() + frag.length(), to);
            if (fe <= fs)
                continue;
            const QTextCharFormat f = frag.charFormat();
            const QString text = frag.text().mid(fs - frag.position(), fe - fs);
            if (wk::isRubyFormat(f)) {
                for (int i = 0; i < text.size(); ++i) {
                    Span s;
                    s.text = f.stringProperty(wk::RubyBaseProp);
                    s.ruby = f.stringProperty(wk::RubyTextProp);
                    s.italic = f.fontItalic();
                    s.bold = f.fontWeight() >= QFont::DemiBold;
                    b.spans.append(s);
                }
                continue;
            }
            Span s;
            s.text = text;
            s.text.replace(QChar::LineSeparator, ' ');
            s.italic = f.fontItalic();
            s.bold = f.fontWeight() >= QFont::DemiBold;
            b.spans.append(s);
        }
        out.append(b);
    }
    return out;
}

QVector<Block> fromDocument(const QTextDocument *doc)
{
    return blocksInRange(doc, 0, doc->characterCount());
}

QVector<Block> fromCursorSelection(const QTextCursor &cursor)
{
    if (!cursor.hasSelection())
        return {};
    return blocksInRange(cursor.document(), cursor.selectionStart(), cursor.selectionEnd());
}

static QTextCharFormat formatFor(const Span &s)
{
    QTextCharFormat f;
    if (!s.ruby.isEmpty()) {
        f.setObjectType(wk::RubyObjectType);
        f.setProperty(wk::RubyBaseProp, s.text);
        f.setProperty(wk::RubyTextProp, s.ruby);
        f.setVerticalAlignment(QTextCharFormat::AlignBaseline);
    }
    f.setFontItalic(s.italic);
    f.setFontWeight(s.bold ? QFont::Bold : QFont::Normal);
    return f;
}

static void insertSpans(QTextCursor &c, const QVector<Span> &spans)
{
    for (const Span &s : spans) {
        if (s.ruby.isEmpty())
            c.insertText(s.text, formatFor(s));
        else
            c.insertText(QString(QChar::ObjectReplacementCharacter), formatFor(s));
    }
}

static QTextBlockFormat blockFormatFor(int kind)
{
    QTextBlockFormat bf;
    bf.setProperty(wk::KindProp, kind);
    return bf;
}

void insertBlocks(QTextCursor &c, const QVector<Block> &blocks)
{
    bool first = true;
    for (const Block &b : blocks) {
        if (!first)
            c.insertBlock(blockFormatFor(b.kind), QTextCharFormat());
        else if (b.kind != wk::Para)
            c.mergeBlockFormat(blockFormatFor(b.kind));
        first = false;
        if (b.kind == wk::Scene)
            c.insertText(wk::sceneBreakText(), QTextCharFormat());
        else
            insertSpans(c, b.spans);
    }
}

void load(QTextDocument *doc, const QString &markdown)
{
    const QVector<Block> blocks = parse(markdown);
    doc->setUndoRedoEnabled(false);
    doc->clear();
    QTextCursor c(doc);
    c.setBlockFormat(blockFormatFor(blocks.isEmpty() ? wk::Para : blocks.first().kind));
    insertBlocks(c, blocks);
    doc->setUndoRedoEnabled(true);
    doc->setModified(false);
}

QString save(const QTextDocument *doc)
{
    return serialize(fromDocument(doc));
}

}
