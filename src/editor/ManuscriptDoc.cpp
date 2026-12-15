#include "editor/ManuscriptDoc.h"

#include "editor/RubyObject.h"
#include "model/DocFormat.h"
#include "model/Markdown.h"
#include "model/Stats.h"

#include <QGuiApplication>
#include <QScreen>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextFrame>

#include <algorithm>

ManuscriptDoc::ManuscriptDoc(QObject *parent)
    : QObject(parent)
    , m_doc(new QTextDocument(this))
{
    RubyObject::install(m_doc);
    m_doc->setUndoRedoEnabled(true);
    connect(m_doc, &QTextDocument::contentsChange, this, &ManuscriptDoc::onContentsChange);

    m_countTimer.setSingleShot(true);
    m_countTimer.setInterval(500);
    connect(&m_countTimer, &QTimer::timeout, this, &ManuscriptDoc::recount);
}

double ManuscriptDoc::kindScale(int kind)
{
    switch (kind) {
    case wk::H1: return 1.5;
    case wk::H2: return 1.22;
    case wk::H3: return 1.06;
    case wk::Quote: return 0.94;
    default: return 1.0;
    }
}

static QFont bodyFont(const BookStyle &s)
{
    QFont f(s.fontFamily);
    f.setPixelSize(qRound(s.fontSize));
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

void ManuscriptDoc::load(const QString &markdown, const BookStyle &style)
{
    m_fixing = true;
    m_style = style;
    m_doc->setDefaultFont(bodyFont(style));
    md::load(m_doc, markdown);

    m_doc->setUndoRedoEnabled(false);
    // Breathing room above and enough below that the last line can sit in
    // the middle of the screen (typewriter mode).
    const QScreen *screen = QGuiApplication::primaryScreen();
    const int screenH = screen ? screen->availableGeometry().height() : 900;
    QTextFrameFormat ff = m_doc->rootFrame()->frameFormat();
    ff.setLeftMargin(0);
    ff.setRightMargin(0);
    ff.setTopMargin(72);
    ff.setBottomMargin(screenH * 0.5);
    m_doc->rootFrame()->setFrameFormat(ff);
    typesetAll();
    m_doc->setUndoRedoEnabled(true);
    m_doc->setModified(false);
    m_fixing = false;
    m_dirtyFrom = m_dirtyTo = -1;

    m_words = WordCount::count(m_doc->toPlainText());
    emit wordsChanged(m_words, 0);
}

QString ManuscriptDoc::markdown() const
{
    return md::save(m_doc);
}

void ManuscriptDoc::setStyle(const BookStyle &style)
{
    m_style = style;
    m_fixing = true;
    m_doc->setDefaultFont(bodyFont(style));
    m_doc->setUndoRedoEnabled(false);
    typesetAll();
    m_doc->setUndoRedoEnabled(true);
    m_fixing = false;
}

QString ManuscriptDoc::firstHeading() const
{
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        if (wk::blockKind(b) != wk::H1)
            continue;
        QString t;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat f = it.fragment().charFormat();
            if (wk::isRubyFormat(f))
                t += f.stringProperty(wk::RubyBaseProp).repeated(it.fragment().length());
            else
                t += it.fragment().text();
        }
        return t.trimmed();
    }
    return {};
}

void ManuscriptDoc::setHeading(const QString &title)
{
    QTextCursor c(m_doc);
    c.beginEditBlock();
    QTextBlock h1;
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        if (wk::blockKind(b) == wk::H1) {
            h1 = b;
            break;
        }
    }
    if (h1.isValid()) {
        c.setPosition(h1.position());
        c.setPosition(h1.position() + h1.length() - 1, QTextCursor::KeepAnchor);
        c.insertText(title, QTextCharFormat());
    } else {
        QTextBlockFormat bf;
        bf.setProperty(wk::KindProp, int(wk::H1));
        c.movePosition(QTextCursor::Start);
        c.insertBlock();
        c.movePosition(QTextCursor::Start);
        c.setBlockFormat(bf);
        c.insertText(title, QTextCharFormat());
    }
    c.endEditBlock();
}

// ------------------------------------------------------------ typesetting

QTextBlockFormat ManuscriptDoc::blockFormatFor(const QTextBlock &block) const
{
    const int kind = wk::blockKind(block);
    const QTextBlock prev = block.previous();
    const int prevKind = prev.isValid() ? wk::blockKind(prev) : -1;
    const double fs = m_style.fontSize;

    QTextBlockFormat bf;
    bf.setProperty(wk::KindProp, kind);
    bf.setLeftMargin(0);
    bf.setRightMargin(0);
    bf.setTopMargin(0);
    bf.setBottomMargin(0);
    bf.setTextIndent(0);
    bf.setLineHeight(fs * m_style.lineHeight, QTextBlockFormat::MinimumHeight);
    const Qt::Alignment bodyAlign = m_style.justify ? Qt::AlignJustify : Qt::AlignLeft;

    switch (kind) {
    case wk::H1:
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(prev.isValid() ? fs * 3 : 0);
        bf.setBottomMargin(fs * 1.6);
        bf.setLineHeight(fs * 1.5 * 1.35, QTextBlockFormat::MinimumHeight);
        break;
    case wk::H2:
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(prev.isValid() ? fs * 1.8 : 0);
        bf.setBottomMargin(fs * 0.9);
        break;
    case wk::H3:
        bf.setAlignment(Qt::AlignLeft);
        bf.setTopMargin(prev.isValid() ? fs * 1.2 : 0);
        bf.setBottomMargin(fs * 0.4);
        break;
    case wk::Scene:
        bf.setAlignment(Qt::AlignHCenter);
        bf.setTopMargin(fs * 0.8);
        bf.setBottomMargin(fs * 0.8);
        break;
    case wk::Quote:
        bf.setAlignment(bodyAlign);
        bf.setLeftMargin(fs * 2);
        bf.setRightMargin(fs * 2);
        bf.setTopMargin(fs * 0.5);
        bf.setBottomMargin(fs * 0.5);
        break;
    default:
        bf.setAlignment(bodyAlign);
        // Book convention: no indent straight after a heading or a break.
        if (prevKind == wk::Para || prevKind == wk::Quote)
            bf.setTextIndent(fs * m_style.indent);
        bf.setBottomMargin(fs * m_style.paragraphSpacing);
        break;
    }
    return bf;
}

QTextCharFormat ManuscriptDoc::visualFormat(int kind, bool cap) const
{
    const double fs = m_style.fontSize;
    QTextCharFormat f;
    f.setProperty(QTextFormat::FontPixelSize, qRound(cap ? fs * 2.4 : fs * kindScale(kind)));
    f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
    f.setFontLetterSpacing(kind == wk::H1 ? fs * 0.06 : kind == wk::H2 ? fs * 0.03 : kind == wk::Scene ? fs * 0.1 : 0);
    return f;
}

static bool sameBlockFormat(const QTextBlockFormat &a, const QTextBlockFormat &b)
{
    return a.intProperty(wk::KindProp) == b.intProperty(wk::KindProp) && a.alignment() == b.alignment()
        && qFuzzyCompare(a.textIndent() + 1, b.textIndent() + 1) && qFuzzyCompare(a.topMargin() + 1, b.topMargin() + 1)
        && qFuzzyCompare(a.bottomMargin() + 1, b.bottomMargin() + 1)
        && qFuzzyCompare(a.leftMargin() + 1, b.leftMargin() + 1)
        && qFuzzyCompare(a.rightMargin() + 1, b.rightMargin() + 1)
        && qFuzzyCompare(a.lineHeight() + 1, b.lineHeight() + 1) && a.lineHeightType() == b.lineHeightType();
}

static bool sameVisual(const QTextCharFormat &a, const QTextCharFormat &b)
{
    return a.intProperty(QTextFormat::FontPixelSize) == b.intProperty(QTextFormat::FontPixelSize)
        && qFuzzyCompare(a.fontLetterSpacing() + 1, b.fontLetterSpacing() + 1);
}

bool ManuscriptDoc::typesetBlock(QTextCursor &c, const QTextBlock &block)
{
    bool changed = false;
    const QTextBlockFormat want = blockFormatFor(block);
    if (!sameBlockFormat(block.blockFormat(), want)) {
        c.setPosition(block.position());
        c.setBlockFormat(want);
        changed = true;
    }

    const int kind = wk::blockKind(block);
    const QTextBlock prev = block.previous();
    // A raised initial suits alphabetic text only; never a ruby or a CJK character.
    const QString text = block.text();
    const bool capBlock = m_style.raisedCap && kind == wk::Para && prev.isValid() && wk::blockKind(prev) == wk::H1
        && !text.isEmpty() && text.at(0).isLetter() && !wk::isCjk(text.at(0));
    const QTextCharFormat normal = visualFormat(kind, false);
    const QTextCharFormat cap = visualFormat(kind, true);

    struct Range { int from, to; bool cap; };
    QVector<Range> fixes;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment frag = it.fragment();
        int from = frag.position();
        const int to = frag.position() + frag.length();
        if (capBlock && from == block.position()) {
            if (!sameVisual(frag.charFormat(), cap))
                fixes.append({from, from + 1, true});
            ++from;
            if (from >= to)
                continue;
            if (!sameVisual(frag.charFormat(), normal) || frag.length() > 1) {
                // The rest of the first fragment shares the cap's format; give it the body size.
                fixes.append({from, to, false});
            }
            continue;
        }
        if (!sameVisual(frag.charFormat(), normal))
            fixes.append({from, to, false});
    }
    for (const Range &r : fixes) {
        c.setPosition(r.from);
        c.setPosition(r.to, QTextCursor::KeepAnchor);
        c.mergeCharFormat(r.cap ? cap : normal);
        changed = true;
    }
    if (!sameVisual(block.charFormat(), normal)) {
        c.setPosition(block.position());
        c.mergeBlockCharFormat(normal);
        changed = true;
    }
    return changed;
}

void ManuscriptDoc::typesetAll()
{
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next())
        typesetBlock(c, b);
    c.endEditBlock();
}

void ManuscriptDoc::onContentsChange(int pos, int removed, int added)
{
    Q_UNUSED(removed);
    if (m_fixing)
        return;
    const bool pending = m_dirtyFrom >= 0;
    m_dirtyFrom = pending ? qMin(m_dirtyFrom, pos) : pos;
    m_dirtyTo = pending ? qMax(m_dirtyTo, pos + added) : pos + added;
    if (!pending)
        QTimer::singleShot(0, this, &ManuscriptDoc::runFixups);
    m_countTimer.start();
    emit edited();
}

void ManuscriptDoc::typesetRange(int from, int to)
{
    const bool wasFixing = m_fixing;
    m_fixing = true;
    QTextCursor c(m_doc);
    QTextBlock b = m_doc->findBlock(qBound(0, from, m_doc->characterCount() - 1));
    const QTextBlock last = m_doc->findBlock(qBound(0, to, m_doc->characterCount() - 1)).next();
    while (b.isValid()) {
        typesetBlock(c, b);
        if (b == last)
            break;
        b = b.next();
    }
    m_fixing = wasFixing;
}

void ManuscriptDoc::runFixups()
{
    if (m_dirtyFrom < 0)
        return;
    const int from = qBound(0, m_dirtyFrom, m_doc->characterCount() - 1);
    const int to = qBound(0, m_dirtyTo, m_doc->characterCount() - 1);
    m_dirtyFrom = m_dirtyTo = -1;

    m_fixing = true;
    QTextCursor c(m_doc);
    c.joinPreviousEditBlock();
    QTextBlock b = m_doc->findBlock(from);
    const QTextBlock last = m_doc->findBlock(to).next();   // indent depends on the previous block
    while (b.isValid()) {
        typesetBlock(c, b);
        if (b == last)
            break;
        b = b.next();
    }
    c.endEditBlock();
    m_fixing = false;
}

void ManuscriptDoc::recount()
{
    const int words = WordCount::count(m_doc->toPlainText());
    const int delta = words - m_words;
    m_words = words;
    emit wordsChanged(words, delta);
}

// ----------------------------------------------------------- daily count

int ManuscriptDoc::writingDay()
{
    return int(Stats::writingDay().toJulianDay());
}

QTextCharFormat ManuscriptDoc::writtenToday() const
{
    QTextCharFormat f;
    f.setProperty(wk::WrittenProp, writingDay());
    return f;
}

void ManuscriptDoc::markWritten(int from, int to)
{
    const int day = writingDay();
    from = qBound(0, from, m_doc->characterCount() - 1);
    to = qBound(0, to, m_doc->characterCount() - 1);
    if (to <= from)
        return;
    // Only touch fragments that lack the mark, so plain typing adds no
    // format changes to the undo history.
    QVector<QPair<int, int>> todo;
    for (QTextBlock b = m_doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            const int s = qMax(from, f.position()), e = qMin(to, f.position() + f.length());
            if (e > s && f.charFormat().intProperty(wk::WrittenProp) != day)
                todo.append({s, e});
        }
    }
    const bool wasFixing = m_fixing;
    m_fixing = true;
    for (const auto &r : todo) {
        QTextCursor c(m_doc);
        c.setPosition(r.first);
        c.setPosition(r.second, QTextCursor::KeepAnchor);
        c.mergeCharFormat(writtenToday());
    }
    m_fixing = wasFixing;
}

void ManuscriptDoc::restoreWrittenMarks(const QString &baselinePlain)
{
    // After a restart the marks are gone (Markdown does not keep them):
    // words not in the day's first text are taken as written today.
    QStringList before, after;
    for (const Progress::Token &t : Progress::tokenize(baselinePlain))
        before << t.word;
    const QString plain = m_doc->toPlainText();
    const QVector<Progress::Token> toks = Progress::tokenize(plain);
    for (const Progress::Token &t : toks)
        after << t.word;
    const QVector<int> fresh = Progress::unmatched(before, after);
    if (fresh.isEmpty())
        return;
    m_fixing = true;
    m_doc->setUndoRedoEnabled(false);
    for (int i : fresh)
        markWritten(toks[i].start, toks[i].end);
    m_doc->setUndoRedoEnabled(true);
    m_doc->setModified(false);
    m_fixing = false;
}

int ManuscriptDoc::wordsWrittenToday() const
{
    const int day = writingDay();
    QVector<bool> fresh(m_doc->characterCount(), false);
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (f.charFormat().intProperty(wk::WrittenProp) == day)
                std::fill(fresh.begin() + f.position(), fresh.begin() + f.position() + f.length(), true);
        }
    }
    int n = 0;
    for (const Progress::Token &t : Progress::tokenize(m_doc->toPlainText())) {
        for (int i = t.start; i < t.end; ++i) {
            if (fresh.value(i)) {
                ++n;
                break;
            }
        }
    }
    return n;
}

// ------------------------------------------------------------- commands

void ManuscriptDoc::setKind(QTextCursor &cursor, int kind)
{
    QTextCursor c(cursor);
    c.beginEditBlock();
    QTextBlock b = m_doc->findBlock(cursor.selectionStart());
    const QTextBlock end = m_doc->findBlock(cursor.selectionEnd());
    m_fixing = true;
    for (;;) {
        QTextCursor bc(b);
        QTextBlockFormat bf = b.blockFormat();
        bf.setProperty(wk::KindProp, kind);
        bc.setBlockFormat(bf);
        typesetBlock(bc, b);
        if (b.next().isValid())
            typesetBlock(bc, b.next());
        if (b == end || !b.next().isValid())
            break;
        b = b.next();
    }
    m_fixing = false;
    c.endEditBlock();
}

void ManuscriptDoc::insertParagraphBreak(QTextCursor &cursor)
{
    cursor.beginEditBlock();
    const int from = cursor.block().position();
    const int kind = wk::blockKind(cursor.block());
    if (kind != wk::Para && kind != wk::Quote && !cursor.hasSelection() && cursor.atBlockEnd()) {
        QTextBlockFormat para;
        para.setProperty(wk::KindProp, int(wk::Para));
        QTextCharFormat plain = writtenToday();
        cursor.insertBlock(para, plain);
        cursor.setCharFormat(plain);
    } else {
        QTextCharFormat cf = cursor.charFormat();
        if (wk::isRubyFormat(cf)) {
            QTextCharFormat plain;
            plain.setFontItalic(cf.fontItalic());
            plain.setFontWeight(cf.fontWeight());
            cf = plain;
        }
        cf.setProperty(wk::WrittenProp, writingDay());
        cursor.insertBlock(cursor.blockFormat(), cf);
    }
    typesetRange(from, cursor.position());
    cursor.endEditBlock();
}

void ManuscriptDoc::insertSceneBreak(QTextCursor &cursor)
{
    QTextBlockFormat scene;
    scene.setProperty(wk::KindProp, int(wk::Scene));
    QTextBlockFormat para;
    para.setProperty(wk::KindProp, int(wk::Para));

    cursor.beginEditBlock();
    if (cursor.block().length() > 1) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock(scene, QTextCharFormat());
    } else {
        cursor.setBlockFormat(scene);
    }
    const int from = cursor.block().position();
    cursor.insertText(wk::sceneBreakText(), QTextCharFormat());
    cursor.insertBlock(para, writtenToday());
    typesetRange(from, cursor.position());
    cursor.endEditBlock();
}

static QTextCharFormat rubyFormat(const QTextCharFormat &around, const QString &base, const QString &ruby)
{
    QTextCharFormat f;
    f.setObjectType(wk::RubyObjectType);
    f.setProperty(wk::RubyBaseProp, base);
    f.setProperty(wk::RubyTextProp, ruby);
    f.setVerticalAlignment(QTextCharFormat::AlignBaseline);
    f.setFontItalic(around.fontItalic());
    f.setFontWeight(around.fontWeight());
    if (around.hasProperty(QTextFormat::FontPixelSize))
        f.setProperty(QTextFormat::FontPixelSize, around.property(QTextFormat::FontPixelSize));
    return f;
}

void ManuscriptDoc::insertRuby(QTextCursor &cursor, const QString &base, const QString &ruby)
{
    if (base.isEmpty())
        return;
    cursor.beginEditBlock();
    if (ruby.isEmpty())
        cursor.insertText(base);
    else
        cursor.insertText(QString(QChar::ObjectReplacementCharacter), rubyFormat(cursor.charFormat(), base, ruby));
    // Typing after the ruby must not continue inside the object format.
    QTextCharFormat plain;
    plain.setFontItalic(cursor.charFormat().fontItalic());
    plain.setFontWeight(cursor.charFormat().fontWeight());
    cursor.setCharFormat(plain);
    markWritten(cursor.position() - 1, cursor.position());
    typesetRange(cursor.block().position(), cursor.position());
    cursor.endEditBlock();
}

void ManuscriptDoc::editRubyAt(int pos, const QString &base, const QString &ruby)
{
    QTextCursor c(m_doc);
    c.setPosition(pos);
    c.setPosition(pos + 1, QTextCursor::KeepAnchor);
    const QTextCharFormat old = c.charFormat();
    if (!wk::isRubyFormat(old))
        return;
    c.beginEditBlock();
    if (ruby.isEmpty() || base.isEmpty()) {
        QTextCharFormat plain;
        plain.setFontItalic(old.fontItalic());
        plain.setFontWeight(old.fontWeight());
        c.insertText(base.isEmpty() ? old.stringProperty(wk::RubyBaseProp) : base, plain);
    } else {
        c.insertText(QString(QChar::ObjectReplacementCharacter), rubyFormat(old, base, ruby));
    }
    typesetRange(pos, pos + 1);
    c.endEditBlock();
}
