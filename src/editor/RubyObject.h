#pragma once

#include <QColor>
#include <QObject>
#include <QTextObjectInterface>

class QTextDocument;

// Draws ruby (furigana) above its base in horizontal text. The object is a
// single U+FFFC in the document; base and reading live in its format.
class RubyObject : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
public:
    explicit RubyObject(QObject *parent = nullptr);

    QSizeF intrinsicSize(QTextDocument *doc, int posInDocument, const QTextFormat &format) override;
    void drawObject(QPainter *painter, const QRectF &rect, QTextDocument *doc, int posInDocument,
                    const QTextFormat &format) override;

    static void install(QTextDocument *doc);
    // Printing ignores the screen theme; an invalid colour restores it.
    static void setForcedInk(const QColor &c);
};
