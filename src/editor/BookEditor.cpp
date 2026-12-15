#include "editor/BookEditor.h"

#include "core/Theme.h"
#include "editor/Clipboard.h"
#include "editor/ManuscriptDoc.h"
#include "model/DocFormat.h"

#include <QAbstractTextDocumentLayout>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QLinearGradient>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTimer>

BookEditor::BookEditor(QWidget *parent)
    : QTextEdit(parent)
{
    setObjectName("Page");
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setTabChangesFocus(false);
    setCursorWidth(2);
    viewport()->setAutoFillBackground(false);

    m_scrollAnim.setDuration(140);
    m_scrollAnim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_scrollAnim, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &v) { verticalScrollBar()->setValue(v.toInt()); });

    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        cleanCharFormat();
        if (m_typewriter)
            revealCaret();
        if (m_dim)
            viewport()->update();
    });
}

void BookEditor::setManuscript(ManuscriptDoc *doc)
{
    m_doc = doc;
    setDocument(doc->document());
    // After an undo that restores whole blocks, Qt can leave the first
    // restored block without a layout (0 lines), so the chapter heading is
    // in the text but not on the page. Relayout what a large change touched.
    connect(doc->document(), &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
        if (removed <= 1 && added <= 1)
            return;
        QTimer::singleShot(0, this, [this, pos, added] {
            QTextDocument *d = document();
            const int end = qMin(pos + added, d->characterCount() - 1);
            const int from = d->findBlock(qMax(0, pos)).position();
            d->markContentsDirty(from, qMax(1, end - from));
            viewport()->update();
        });
    });
}

void BookEditor::setTextCursor(const QTextCursor &c)
{
    QTextEdit::setTextCursor(c);
    revealCaret();
}

void BookEditor::applyStyle(const BookStyle &style)
{
    m_pageWidth = style.pageWidth;
    updateMargins();
}

void BookEditor::setFocusDim(bool on)
{
    m_dim = on;
    viewport()->update();
}

void BookEditor::setTypewriter(bool on)
{
    m_typewriter = on;
    revealCaret();
}

void BookEditor::revealCaret()
{
    if (!m_typewriter) {
        ensureCursorVisible();
        return;
    }
    QScrollBar *sb = verticalScrollBar();
    const int target = qBound(sb->minimum(), sb->value() + cursorRect().center().y() - viewport()->height() * 9 / 20,
                              sb->maximum());
    if (qAbs(target - sb->value()) < 2)
        return;
    m_scrollAnim.stop();
    m_scrollAnim.setStartValue(sb->value());
    m_scrollAnim.setEndValue(target);
    m_scrollAnim.start();
}

void BookEditor::updateMargins()
{
    const int side = qMax(28, (width() - m_pageWidth) / 2);
    setViewportMargins(side, 0, side, 0);
}

void BookEditor::resizeEvent(QResizeEvent *e)
{
    updateMargins();
    QTextEdit::resizeEvent(e);
}

void BookEditor::cleanCharFormat()
{
    const QTextCharFormat f = currentCharFormat();
    if (wk::isRubyFormat(f)) {
        QTextCharFormat plain;
        plain.setFontItalic(f.fontItalic());
        plain.setFontWeight(f.fontWeight());
        plain.setProperty(wk::WrittenProp, ManuscriptDoc::writingDay());
        setCurrentCharFormat(plain);
        return;
    }
    // What is typed next is written today. With a selection this would
    // change the selected text, so that case is marked after the edit.
    if (m_doc && !textCursor().hasSelection() && f.intProperty(wk::WrittenProp) != ManuscriptDoc::writingDay())
        mergeCurrentCharFormat(m_doc->writtenToday());
}

void BookEditor::paintEvent(QPaintEvent *e)
{
    QTextEdit::paintEvent(e);
    {
        // Lines dissolve at the edges instead of being cut.
        QPainter p(viewport());
        const int fade = 36;
        QColor solid = Theme::pal().bg;
        QColor clear = solid;
        clear.setAlphaF(0);
        solid.setAlphaF(0.9);
        QLinearGradient top(0, 0, 0, fade);
        top.setColorAt(0, solid);
        top.setColorAt(1, clear);
        p.fillRect(QRect(0, 0, viewport()->width(), fade), top);
        const int h = viewport()->height();
        QLinearGradient bottom(0, h - fade, 0, h);
        bottom.setColorAt(0, clear);
        bottom.setColorAt(1, solid);
        p.fillRect(QRect(0, h - fade, viewport()->width(), fade), bottom);
    }
    if (!m_dim)
        return;
    // Wash everything but the paragraph being written.
    const QRectF block = document()->documentLayout()->blockBoundingRect(textCursor().block())
                             .translated(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
    QRegion rest(viewport()->rect());
    rest -= QRegion(block.toAlignedRect().adjusted(-4, -2, 4, 2));
    QColor veil = Theme::pal().bg;
    veil.setAlphaF(0.74);
    QPainter p(viewport());
    p.setClipRegion(rest);
    p.fillRect(viewport()->rect(), veil);
}

void BookEditor::keyPressEvent(QKeyEvent *e)
{
    // Typing over a selection: clear it first so the replacement carries the
    // written-today mark, all in one undo step.
    const bool typing = !e->text().isEmpty() && e->text().at(0).isPrint()
        && !(e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier));
    if (m_doc && typing && textCursor().hasSelection()) {
        replaceSelection(e->text());
        return;
    }
    if (m_doc && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) {
        QTextCursor c = textCursor();
        c.beginEditBlock();
        if (c.hasSelection())
            c.removeSelectedText();
        m_doc->insertParagraphBreak(c);
        c.endEditBlock();
        QTextEdit::setTextCursor(c);
        revealCaret();
        return;
    }
    if (e->key() == Qt::Key_Tab && e->modifiers() == Qt::NoModifier) {
        // Indents are typeset, never typed; a tab is swallowed quietly.
        return;
    }
    QTextEdit::keyPressEvent(e);
}

void BookEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int pos = cursorForPosition(e->position().toPoint()).position();
    for (int p : {pos, pos - 1}) {
        if (p < 0)
            continue;
        QTextCursor c(document());
        c.setPosition(p);
        c.setPosition(p + 1, QTextCursor::KeepAnchor);
        if (wk::isRubyFormat(c.charFormat()) && c.selectedText() == QString(QChar::ObjectReplacementCharacter)) {
            emit rubyEditRequested(p);
            return;
        }
    }
    QTextEdit::mouseDoubleClickEvent(e);
}

QMimeData *BookEditor::createMimeDataFromSelection() const
{
    return Clipboard::fromSelection(QTextEdit::textCursor());
}

bool BookEditor::canInsertFromMimeData(const QMimeData *source) const
{
    return source->hasText() || source->hasFormat("application/x-sho-markdown");
}

void BookEditor::insertFromMimeData(const QMimeData *source)
{
    QTextCursor c = QTextEdit::textCursor();
    Clipboard::paste(m_doc, c, source);
    QTextEdit::setTextCursor(c);
    ensureCursorVisible();
}

// Typing over a selection: the replacement carries the written-today mark
// and the whole change is one undo step.
void BookEditor::replaceSelection(const QString &text)
{
    QTextCursor c = textCursor();
    c.beginEditBlock();
    c.removeSelectedText();
    QTextCharFormat f = c.charFormat();
    if (wk::isRubyFormat(f)) {
        QTextCharFormat plain;
        plain.setFontItalic(f.fontItalic());
        plain.setFontWeight(f.fontWeight());
        f = plain;
    }
    f.setProperty(wk::WrittenProp, ManuscriptDoc::writingDay());
    c.insertText(text, f);
    c.endEditBlock();
    QTextEdit::setTextCursor(c);
    ensureCursorVisible();
}

void BookEditor::inputMethodEvent(QInputMethodEvent *e)
{
    if (m_doc && !e->commitString().isEmpty() && e->preeditString().isEmpty() && e->replacementLength() == 0
        && textCursor().hasSelection()) {
        replaceSelection(e->commitString());
        e->accept();
    } else {
        cleanCharFormat();
        QTextEdit::inputMethodEvent(e);
    }
    if (e->preeditString() != m_preedit) {
        m_preedit = e->preeditString();
        emit preeditChanged();
    }
}
