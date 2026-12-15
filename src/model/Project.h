#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

#include <memory>

// Typesetting choices for one work. They describe how the page looks; they
// never leak into the Markdown.
struct BookStyle {
    QString fontFamily = QStringLiteral("EB Garamond");
    QString verticalFontFamily = QStringLiteral("Shippori Mincho");
    double fontSize = 19;          // points
    double lineHeight = 1.65;      // multiple of font size
    bool justify = true;
    double indent = 1.5;           // first-line indent, em
    double paragraphSpacing = 0;   // em
    bool raisedCap = true;         // enlarged first letter of a chapter
    int pageWidth = 660;           // measure in px
    bool vertical = false;         // tategaki

    QJsonObject toJson() const;
    static BookStyle fromJson(const QJsonObject &o);
};

struct Entry {
    enum Type { Part, Chapter };
    Type type = Chapter;
    QString id;
    QString title;      // parts: their name; chapters: cached first heading
    QString file;       // chapters only, relative to the project folder
    QString status;     // idea | draft | revised | final
    QString synopsis;
    QVector<Entry> children;   // parts only
};

struct NoteInfo {
    QString id;
    QString kind;       // character | world
    QString file;
    QString name;
};

// Field layout of a note card. Short fields live in front matter, long ones
// as ## sections, so the file reads naturally in any editor.
struct NoteField {
    QString key;
    QString label;
    bool multiline;
};

struct NoteData {
    QString kind;
    QVector<QPair<QString, QString>> fields;   // key -> value, in template order
    QString value(const QString &key) const;
    void setValue(const QString &key, const QString &v);
};

class Project : public QObject {
    Q_OBJECT
public:
    static std::unique_ptr<Project> create(const QString &dir, const QString &title, const QString &author, QString *error);
    static std::unique_ptr<Project> open(const QString &dir, QString *error);
    // True if dir holds a work (sho.json, or wriink.json from before the rename).
    static bool isWork(const QString &dir);

    QString dir() const { return m_dir; }
    QString title() const { return m_title; }
    QString author() const { return m_author; }
    void setTitle(const QString &t);
    void setAuthor(const QString &a);

    BookStyle style() const { return m_style; }
    void setStyle(const BookStyle &s);

    // Manuscript tree
    QVector<Entry> &entries() { return m_entries; }
    const QVector<Entry> &entries() const { return m_entries; }
    Entry *find(const QString &id);
    Entry *parentOf(const QString &id);
    QVector<const Entry *> chaptersInOrder() const;
    QString addChapter(const QString &partId, const QString &afterId, const QString &title);
    QString addPart(const QString &afterId, const QString &title);
    void remove(const QString &id);
    void setEntries(const QVector<Entry> &entries);   // after drag & drop

    QString readChapter(const QString &id) const;
    bool writeChapter(const QString &id, const QString &markdown);

    // Notes (characters, world)
    const QVector<NoteInfo> &notes() const { return m_notes; }
    QString addNote(const QString &kind, const QString &name);
    void removeNote(const QString &id);
    NoteData readNote(const QString &id) const;
    bool writeNote(const QString &id, const NoteData &data);
    static QVector<NoteField> noteTemplate(const QString &kind);

    QString readOutline() const;
    bool writeOutline(const QString &text);

    bool save();

signals:
    void structureChanged();
    void notesChanged();
    void styleChanged();
    void metaChanged();

private:
    Project() = default;
    QString newId(const QString &prefix) const;
    bool load(QString *error);
    QString absPath(const QString &rel) const;

    QString m_dir;
    QString m_title;
    QString m_author;
    BookStyle m_style;
    QVector<Entry> m_entries;
    QVector<NoteInfo> m_notes;
};

namespace NoteFile {
QString serialize(const NoteData &d);
NoteData parse(const QString &text, const QString &kind);
}
