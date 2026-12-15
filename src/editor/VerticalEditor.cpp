#include "editor/VerticalEditor.h"

#include "core/Theme.h"
#include "editor/Clipboard.h"
#include "editor/ManuscriptDoc.h"
#include "model/DocFormat.h"

#include <QApplication>
#include <QClipboard>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>

VerticalEditor::VerticalEditor(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setObjectName("VPage");
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled);
    viewport()->setAttribute(Qt::WA_InputMethodEnabled);
    viewport()->setAutoFillBackground(false);
    viewport()->setCursor(Qt::IBeamCursor);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    horizontalScrollBar()->setInvertedAppearance(true);

    m_blink.setInterval(530);
    connect(&m_blink, &QTimer::timeout, this, [this] {
        m_caretOn = !m_caretOn;
        viewport()->update();
    });

    m_scrollAnim.setDuration(160);
    m_scrollAnim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_scrollAnim, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &v) { horizontalScrollBar()->setValue(v.toInt()); });
}

VerticalLayout::Params VerticalEditor::paramsFor(const BookStyle &style, qreal columnHeight)
{
    VerticalLayout::Params p;
    p.family = style.verticalFontFamily;
    p.em = style.fontSize;
    p.lineHeight = qMax(1.6, style.lineHeight + 0.1);
    p.columnHeight = columnHeight;
    p.indent = style.indent > 0;
    return p;
}

void VerticalEditor::setManuscript(ManuscriptDoc *doc)
{
    m_doc = doc;
    m_cursor = QTextCursor(doc->document());
    connect(doc->document(), &QTextDocument::contentsChanged, this, &VerticalEditor::invalidate);
    invalidate();
}

void VerticalEditor::setTextCursor(const QTextCursor &c)
{
    m_cursor = c;
    m_goalY = -1;
    afterMove();
}

void VerticalEditor::applyStyle(const BookStyle &style)
{
    m_style = style;
    invalidate();
}

void VerticalEditor::setFocusDim(bool on)
{
    m_dim = on;
    viewport()->update();
}

void VerticalEditor::setTypewriter(bool on)
{
    m_typewriter = on;
    revealCaret();
}

void VerticalEditor::mergeCharFormat(const QTextCharFormat &f)
{
    m_cursor.mergeCharFormat(f);
    invalidate();
}

void VerticalEditor::invalidate()
{
    m_dirty = true;
    viewport()->update();
}

void VerticalEditor::ensureLayout() const
{
    if (!m_dirty || !m_doc)
        return;
    auto *self = const_cast<VerticalEditor *>(this);
    const qreal H = viewport()->height() - m_marginTop - m_marginBottom;
    const int preeditPos = m_preedit.isEmpty() ? -1 : m_cursor.position();
    m_layout.build(m_doc->document(), paramsFor(m_style, H), preeditPos, m_preedit);
    m_dirty = false;
    self->updateScrollRange();
}

void VerticalEditor::updateScrollRange()
{
    const int max = qMax(0, int(m_layout.totalWidth() + m_marginSide * 2 - viewport()->width()));
    horizontalScrollBar()->setRange(0, max);
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setSingleStep(int(m_style.fontSize * 2));
}

QPointF VerticalEditor::origin() const
{
    return QPointF(viewport()->width() - m_marginSide + horizontalScrollBar()->value(), m_marginTop);
}

QPointF VerticalEditor::toContent(const QPointF &view) const
{
    return view - origin();
}

QRectF VerticalEditor::caretViewRect() const
{
    ensureLayout();
    return m_layout.caretRect(m_cursor.position()).translated(origin());
}

void VerticalEditor::revealCaret()
{
    ensureLayout();
    const QRectF r = caretViewRect();
    const int W = viewport()->width();
    const int value = horizontalScrollBar()->value();
    int target = value;
    if (m_typewriter) {
        target = value + int(W / 2 - r.center().x());
    } else if (r.left() < m_marginSide / 2) {
        target = value + int(m_marginSide - r.left());
    } else if (r.right() > W - m_marginSide / 2) {
        target = value - int(r.right() - (W - m_marginSide));
    }
    target = qBound(horizontalScrollBar()->minimum(), target, horizontalScrollBar()->maximum());
    if (target == value)
        return;
    if (m_typewriter) {
        m_scrollAnim.stop();
        m_scrollAnim.setStartValue(value);
        m_scrollAnim.setEndValue(target);
        m_scrollAnim.start();
    } else {
        horizontalScrollBar()->setValue(target);
    }
}

void VerticalEditor::scrollContentsBy(int, int)
{
    viewport()->update();
}

bool VerticalEditor::viewportEvent(QEvent *e)
{
    return QAbstractScrollArea::viewportEvent(e);
}

void VerticalEditor::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    m_dirty = true;
    ensureLayout();
}

// ---------------------------------------------------------------- painting

void VerticalEditor::paintEvent(QPaintEvent *)
{
    if (!m_doc)
        return;
    ensureLayout();
    QPainter p(viewport());
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    const Palette &pal = Theme::pal();
    VerticalLayout::PaintOptions opt;
    opt.selStart = m_cursor.selectionStart();
    opt.selEnd = m_cursor.selectionEnd();
    opt.focusBlock = m_dim ? m_cursor.block().blockNumber() : -1;
    opt.ink = pal.ink;
    opt.selBg = pal.selBg;
    opt.selInk = pal.selInk;
    QColor dim = pal.ink;
    dim.setAlphaF(0.22);
    opt.dim = dim;

    m_layout.paint(&p, origin(), viewport()->rect(), opt);

    if (hasFocus() && m_caretOn && !m_cursor.hasSelection())
        p.fillRect(caretViewRect(), pal.ink);
}

// ------------------------------------------------------------------- input

void VerticalEditor::afterMove()
{
    revealCaret();
    m_caretOn = true;
    if (hasFocus())
        m_blink.start();
    viewport()->update();
    emit cursorPositionChanged();
}

void VerticalEditor::afterEdit()
{
    m_dirty = true;
    m_goalY = -1;
    afterMove();
}

void VerticalEditor::moveCursor(QTextCursor::MoveOperation op, bool select)
{
    m_cursor.movePosition(op, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    m_goalY = -1;
    afterMove();
}

void VerticalEditor::moveColumn(int delta, bool select)
{
    ensureLayout();
    const auto &cols = m_layout.columns();
    if (cols.isEmpty())
        return;
    const int ci = m_layout.columnIndexOf(m_cursor.position());
    const qreal y = m_goalY >= 0 ? m_goalY : m_layout.caretRect(m_cursor.position()).top() + 1;
    const int target = ci + delta;
    int pos;
    if (target < 0)
        pos = 0;
    else if (target >= cols.size())
        pos = m_doc->document()->characterCount() - 1;
    else
        pos = m_layout.hitInColumn(target, y);
    m_cursor.setPosition(pos, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    m_goalY = y;
    afterMove();
}

void VerticalEditor::insertText(const QString &text)
{
    m_cursor.beginEditBlock();
    if (m_cursor.hasSelection())
        m_cursor.removeSelectedText();
    QTextCharFormat f = m_cursor.charFormat();
    if (wk::isRubyFormat(f)) {
        QTextCharFormat plain;
        plain.setFontItalic(f.fontItalic());
        plain.setFontWeight(f.fontWeight());
        f = plain;
    }
    f.setProperty(wk::WrittenProp, ManuscriptDoc::writingDay());
    m_cursor.setCharFormat(f);
    m_cursor.insertText(text);
    m_cursor.endEditBlock();
    afterEdit();
}

void VerticalEditor::keyPressEvent(QKeyEvent *e)
{
    if (!m_doc)
        return;
    QTextDocument *doc = m_doc->document();
    const bool shift = e->modifiers() & Qt::ShiftModifier;

    if (e == QKeySequence::Undo) { m_doc->undo(&m_cursor); afterEdit(); return; }
    if (e == QKeySequence::Redo) { m_doc->redo(&m_cursor); afterEdit(); return; }
    if (e == QKeySequence::SelectAll) { m_cursor.select(QTextCursor::Document); afterMove(); return; }
    if (e == QKeySequence::Copy || e == QKeySequence::Cut) {
        if (m_cursor.hasSelection()) {
            QApplication::clipboard()->setMimeData(Clipboard::fromSelection(m_cursor));
            if (e == QKeySequence::Cut) {
                m_cursor.removeSelectedText();
                afterEdit();
            }
        }
        return;
    }
    if (e == QKeySequence::Paste) {
        Clipboard::paste(m_doc, m_cursor, QApplication::clipboard()->mimeData());
        afterEdit();
        return;
    }

    switch (e->key()) {
    case Qt::Key_Up:
        if (e->modifiers() & Qt::ControlModifier)
            moveCursor(QTextCursor::StartOfBlock, shift);
        else
            moveCursor(QTextCursor::PreviousCharacter, shift);
        return;
    case Qt::Key_Down:
        if (e->modifiers() & Qt::ControlModifier)
            moveCursor(QTextCursor::EndOfBlock, shift);
        else
            moveCursor(QTextCursor::NextCharacter, shift);
        return;
    case Qt::Key_Left:
        moveColumn(+1, shift);
        return;
    case Qt::Key_Right:
        moveColumn(-1, shift);
        return;
    case Qt::Key_Home: {
        ensureLayout();
        const auto &col = m_layout.columns().value(m_layout.columnIndexOf(m_cursor.position()));
        m_cursor.setPosition(col.start, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        afterMove();
        return;
    }
    case Qt::Key_End: {
        ensureLayout();
        const auto &col = m_layout.columns().value(m_layout.columnIndexOf(m_cursor.position()));
        m_cursor.setPosition(col.end, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        afterMove();
        return;
    }
    case Qt::Key_PageDown:
        moveColumn(qMax(1, int(viewport()->width() / (m_style.fontSize * 1.8))), shift);
        return;
    case Qt::Key_PageUp:
        moveColumn(-qMax(1, int(viewport()->width() / (m_style.fontSize * 1.8))), shift);
        return;
    case Qt::Key_Backspace:
        if (!m_cursor.hasSelection() && (e->modifiers() & Qt::AltModifier))
            m_cursor.movePosition(QTextCursor::PreviousWord, QTextCursor::KeepAnchor);
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        else
            m_cursor.deletePreviousChar();
        afterEdit();
        return;
    case Qt::Key_Delete:
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        else
            m_cursor.deleteChar();
        afterEdit();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        m_cursor.beginEditBlock();
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        m_doc->insertParagraphBreak(m_cursor);
        m_cursor.endEditBlock();
        afterEdit();
        return;
    case Qt::Key_Escape:
        if (m_cursor.hasSelection()) {
            m_cursor.clearSelection();
            afterMove();
            return;
        }
        break;
    default:
        break;
    }

    const QString text = e->text();
    const bool command = e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
    if (!command && !text.isEmpty()) {
        bool printable = true;
        for (QChar c : text)
            printable &= c.isPrint() || c == QChar(0x3000);
        if (printable) {
            insertText(text == "\t" ? QStringLiteral("　") : text);
            return;
        }
    }
    QAbstractScrollArea::keyPressEvent(e);
}

void VerticalEditor::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    setFocus();
    ensureLayout();
    const int pos = m_layout.hitTest(toContent(e->position()));
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    m_cursor.setPosition(pos, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    m_goalY = -1;
    afterMove();
}

void VerticalEditor::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton))
        return;
    ensureLayout();
    const int pos = m_layout.hitTest(toContent(e->position()));
    m_cursor.setPosition(pos, QTextCursor::KeepAnchor);
    afterMove();
}

void VerticalEditor::mouseReleaseEvent(QMouseEvent *)
{
    if (m_cursor.hasSelection())
        QApplication::clipboard()->setMimeData(Clipboard::fromSelection(m_cursor), QClipboard::Selection);
}

void VerticalEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
    ensureLayout();
    const int pos = m_layout.hitTest(toContent(e->position()));
    for (int p : {pos, pos - 1}) {
        if (p < 0)
            continue;
        QTextCursor c(m_doc->document());
        c.setPosition(p);
        c.setPosition(p + 1, QTextCursor::KeepAnchor);
        if (wk::isRubyFormat(c.charFormat()) && c.selectedText() == QString(QChar::ObjectReplacementCharacter)) {
            emit rubyEditRequested(p);
            return;
        }
    }
    m_cursor.setPosition(pos);
    m_cursor.select(QTextCursor::WordUnderCursor);
    afterMove();
}

void VerticalEditor::wheelEvent(QWheelEvent *e)
{
    QPoint d = e->pixelDelta();
    if (d.isNull())
        d = e->angleDelta() / 2;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + d.x() - d.y());
    e->accept();
}

void VerticalEditor::focusInEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusInEvent(e);
    m_caretOn = true;
    m_blink.start();
    viewport()->update();
}

void VerticalEditor::focusOutEvent(QFocusEvent *e)
{
    QAbstractScrollArea::focusOutEvent(e);
    m_blink.stop();
    viewport()->update();
}

void VerticalEditor::inputMethodEvent(QInputMethodEvent *e)
{
    if (!m_doc)
        return;
    const QString commit = e->commitString();
    if (!commit.isEmpty() || e->replacementLength() > 0) {
        m_cursor.beginEditBlock();
        if (e->replacementLength() > 0) {
            const int p = m_cursor.position() + e->replacementStart();
            m_cursor.setPosition(p);
            m_cursor.setPosition(p + e->replacementLength(), QTextCursor::KeepAnchor);
        }
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        QTextCharFormat f = wk::isRubyFormat(m_cursor.charFormat()) ? QTextCharFormat() : m_cursor.charFormat();
        f.setProperty(wk::WrittenProp, ManuscriptDoc::writingDay());
        m_cursor.setCharFormat(f);
        m_cursor.insertText(commit);
        m_cursor.endEditBlock();
    }
    const QString pre = e->preeditString();
    if (!pre.isEmpty() && m_cursor.hasSelection())
        m_cursor.removeSelectedText();
    const bool changed = m_preedit != pre;
    m_preedit = pre;
    e->accept();
    if (changed)
        emit preeditChanged();
    afterEdit();
}

QVariant VerticalEditor::inputMethodQuery(Qt::InputMethodQuery q) const
{
    const QTextBlock block = m_cursor.block();
    switch (q) {
    case Qt::ImEnabled:
        return true;
    case Qt::ImCursorRectangle:
        return caretViewRect().translated(viewport()->pos()).toAlignedRect();
    case Qt::ImFont: {
        QFont f(m_style.verticalFontFamily);
        f.setPixelSize(qRound(m_style.fontSize));
        return f;
    }
    case Qt::ImCursorPosition:
        return m_cursor.position() - block.position();
    case Qt::ImAnchorPosition:
        return qBound(0, m_cursor.anchor() - block.position(), block.length() - 1);
    case Qt::ImSurroundingText:
        return block.text();
    case Qt::ImCurrentSelection:
        return m_cursor.selectedText();
    case Qt::ImAbsolutePosition:
        return m_cursor.position();
    case Qt::ImHints:
        return int(Qt::ImhMultiLine);
    case Qt::ImReadOnly:
        return false;
    default:
        return QAbstractScrollArea::inputMethodQuery(q);
    }
}
