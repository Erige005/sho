#pragma once

#include "editor/Surface.h"

#include <QTextEdit>
#include <QVariantAnimation>

class ManuscriptDoc;

// Horizontal page: QTextEdit with a book measure, typewriter scrolling and
// paragraph focus. Everything visual about the text itself comes from
// ManuscriptDoc's typesetting.
class BookEditor : public QTextEdit, public Surface {
    Q_OBJECT
public:
    explicit BookEditor(QWidget *parent = nullptr);

    void setManuscript(ManuscriptDoc *doc);

    QWidget *widget() override { return this; }
    QTextCursor textCursor() const override { return QTextEdit::textCursor(); }
    void setTextCursor(const QTextCursor &c) override;
    void applyStyle(const BookStyle &style) override;
    void setFocusDim(bool on) override;
    void setTypewriter(bool on) override;
    void revealCaret() override;
    void mergeCharFormat(const QTextCharFormat &f) override { mergeCurrentCharFormat(f); }

    QString preedit() const { return m_preedit; }

signals:
    void rubyEditRequested(int pos);
    void preeditChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    QMimeData *createMimeDataFromSelection() const override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
    void inputMethodEvent(QInputMethodEvent *e) override;

private:
    void updateMargins();
    void replaceSelection(const QString &text);
    void cleanCharFormat();

    ManuscriptDoc *m_doc = nullptr;
    int m_pageWidth = 660;
    bool m_dim = false;
    bool m_typewriter = false;
    QString m_preedit;   // word an input method is still composing
    QVariantAnimation m_scrollAnim;
};
