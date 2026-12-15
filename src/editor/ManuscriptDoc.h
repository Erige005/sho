#pragma once

#include "model/Project.h"

#include <QObject>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTimer>

class QTextDocument;
class QTextCursor;

// One chapter open for editing. Owns the QTextDocument shared by the
// horizontal and vertical editors and keeps its look in step with the
// block kinds, so typing never has to think about formatting.
class ManuscriptDoc : public QObject {
    Q_OBJECT
public:
    explicit ManuscriptDoc(QObject *parent = nullptr);

    QTextDocument *document() const { return m_doc; }

    void load(const QString &markdown, const BookStyle &style);
    QString markdown() const;

    BookStyle style() const { return m_style; }
    void setStyle(const BookStyle &style);   // restyles; clears undo

    void setKind(QTextCursor &cursor, int kind);   // for the toolbar
    void insertParagraphBreak(QTextCursor &cursor); // Enter: a heading is followed by body text
    void insertSceneBreak(QTextCursor &cursor);
    void insertRuby(QTextCursor &cursor, const QString &base, const QString &ruby);
    void editRubyAt(int pos, const QString &base, const QString &ruby);

    // Daily count: characters typed today carry wk::WrittenProp.
    static int writingDay();
    QTextCharFormat writtenToday() const;
    void markWritten(int from, int to);                     // inside the caller's edit block
    void restoreWrittenMarks(const QString &baselinePlain);  // after load, from the day's first text
    int wordsWrittenToday() const;
    void undo(QTextCursor *cursor) { m_doc->undo(cursor); }
    void redo(QTextCursor *cursor) { m_doc->redo(cursor); }

    // Brings blocks touching [from, to] (and the next one) in line with their
    // kind. Call inside the caller's edit block so undo stays one step.
    void typesetRange(int from, int to);

    int wordCount() const { return m_words; }
    QString firstHeading() const;
    void setHeading(const QString &title);   // rewrites the chapter title (first H1)

    // Visual props for a block kind, used by the vertical editor and export.
    static double kindScale(int kind);

signals:
    void wordsChanged(int total, int delta);
    void edited();

private:
    void typesetAll();
    bool typesetBlock(QTextCursor &c, const QTextBlock &block);
    QTextBlockFormat blockFormatFor(const QTextBlock &block) const;
    QTextCharFormat visualFormat(int kind, bool cap) const;
    void onContentsChange(int pos, int removed, int added);
    void runFixups();
    void recount();

    QTextDocument *m_doc;
    BookStyle m_style;
    int m_words = 0;
    bool m_fixing = false;
    int m_dirtyFrom = -1;
    int m_dirtyTo = -1;
    QTimer m_countTimer;
};
