#pragma once

#include "editor/Surface.h"
#include "editor/VerticalLayout.h"

#include <QAbstractScrollArea>
#include <QTimer>
#include <QVariantAnimation>

class ManuscriptDoc;

// Editable tategaki page. Works directly on the shared QTextDocument
// through a QTextCursor; only layout, painting and input are its own.
class VerticalEditor : public QAbstractScrollArea, public Surface {
    Q_OBJECT
public:
    explicit VerticalEditor(QWidget *parent = nullptr);

    void setManuscript(ManuscriptDoc *doc);

    QWidget *widget() override { return this; }
    QTextCursor textCursor() const override { return m_cursor; }
    void setTextCursor(const QTextCursor &c) override;
    void applyStyle(const BookStyle &style) override;
    void setFocusDim(bool on) override;
    void setTypewriter(bool on) override;
    void revealCaret() override;
    void mergeCharFormat(const QTextCharFormat &f) override;

    // For paged export.
    static VerticalLayout::Params paramsFor(const BookStyle &style, qreal columnHeight);

    QString preedit() const { return m_preedit; }

signals:
    void cursorPositionChanged();
    void preeditChanged();
    void rubyEditRequested(int pos);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    void scrollContentsBy(int dx, int dy) override;
    bool viewportEvent(QEvent *e) override;

private:
    void ensureLayout() const;
    void invalidate();
    QPointF origin() const;
    QPointF toContent(const QPointF &view) const;
    QRectF caretViewRect() const;
    void updateScrollRange();
    void moveCursor(QTextCursor::MoveOperation op, bool select);
    void moveColumn(int delta, bool select);
    void afterMove();
    void afterEdit();
    void insertText(const QString &text);

    ManuscriptDoc *m_doc = nullptr;
    QTextCursor m_cursor;
    BookStyle m_style;
    mutable VerticalLayout m_layout;
    mutable bool m_dirty = true;
    QString m_preedit;
    bool m_dim = false;
    bool m_typewriter = false;
    bool m_caretOn = true;
    QTimer m_blink;
    qreal m_goalY = -1;   // remembered y when moving across columns
    QVariantAnimation m_scrollAnim;
    int m_marginTop = 72;
    int m_marginBottom = 72;
    int m_marginSide = 72;
};
