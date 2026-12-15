#include "model/Project.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSaveFile>

static const char *kProjectFile = "sho.json";
static const char *kLegacyProjectFile = "wriink.json";   // name before the app became Sho

static bool writeText(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(text.toUtf8());
    return f.commit();
}

static QString readText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

// ------------------------------------------------------------- BookStyle

QJsonObject BookStyle::toJson() const
{
    return {
        {"fontFamily", fontFamily},
        {"verticalFontFamily", verticalFontFamily},
        {"fontSize", fontSize},
        {"lineHeight", lineHeight},
        {"justify", justify},
        {"indent", indent},
        {"paragraphSpacing", paragraphSpacing},
        {"raisedCap", raisedCap},
        {"pageWidth", pageWidth},
        {"vertical", vertical},
    };
}

BookStyle BookStyle::fromJson(const QJsonObject &o)
{
    BookStyle s;
    s.fontFamily = o.value("fontFamily").toString(s.fontFamily);
    s.verticalFontFamily = o.value("verticalFontFamily").toString(s.verticalFontFamily);
    s.fontSize = o.value("fontSize").toDouble(s.fontSize);
    s.lineHeight = o.value("lineHeight").toDouble(s.lineHeight);
    s.justify = o.value("justify").toBool(s.justify);
    s.indent = o.value("indent").toDouble(s.indent);
    s.paragraphSpacing = o.value("paragraphSpacing").toDouble(s.paragraphSpacing);
    s.raisedCap = o.value("raisedCap").toBool(s.raisedCap);
    s.pageWidth = o.value("pageWidth").toInt(s.pageWidth);
    s.vertical = o.value("vertical").toBool(s.vertical);
    return s;
}

// -------------------------------------------------------------- NoteData

QString NoteData::value(const QString &key) const
{
    for (const auto &kv : fields) {
        if (kv.first == key)
            return kv.second;
    }
    return {};
}

void NoteData::setValue(const QString &key, const QString &v)
{
    for (auto &kv : fields) {
        if (kv.first == key) {
            kv.second = v;
            return;
        }
    }
    fields.append({key, v});
}

QVector<NoteField> Project::noteTemplate(const QString &kind)
{
    if (kind == QLatin1String("world")) {
        return {
            {"name", "Name", false},
            {"category", "Category", false},
            {"description", "Description", true},
            {"details", "Details", true},
            {"notes", "Notes", true},
        };
    }
    return {
        {"name", "Name", false},
        {"aliases", "Also known as", false},
        {"role", "Role", false},
        {"age", "Age", false},
        {"appearance", "Appearance", true},
        {"personality", "Personality", true},
        {"background", "Background", true},
        {"desire", "Wants & fears", true},
        {"relationships", "Relationships", true},
        {"notes", "Notes", true},
    };
}

QString NoteFile::serialize(const NoteData &d)
{
    QString out = QStringLiteral("---\nkind: %1\n").arg(d.kind);
    const auto tpl = Project::noteTemplate(d.kind);
    for (const NoteField &f : tpl) {
        if (!f.multiline)
            out += f.key + ": " + d.value(f.key).simplified() + '\n';
    }
    out += QStringLiteral("---\n");
    for (const NoteField &f : tpl) {
        if (!f.multiline)
            continue;
        const QString v = d.value(f.key).trimmed();
        if (v.isEmpty())
            continue;
        out += "\n## " + f.label + "\n\n" + v + '\n';
    }
    return out;
}

NoteData NoteFile::parse(const QString &text, const QString &kind)
{
    NoteData d;
    d.kind = kind;
    const auto tpl = Project::noteTemplate(kind);
    for (const NoteField &f : tpl)
        d.fields.append({f.key, QString()});

    QStringList lines = text.split('\n');
    int i = 0;
    if (!lines.isEmpty() && lines.first().trimmed() == "---") {
        for (i = 1; i < lines.size(); ++i) {
            const QString l = lines[i];
            if (l.trimmed() == "---") {
                ++i;
                break;
            }
            const int colon = l.indexOf(':');
            if (colon <= 0)
                continue;
            const QString key = l.left(colon).trimmed();
            const QString val = l.mid(colon + 1).trimmed();
            if (key == "kind")
                d.kind = val;
            else
                d.setValue(key, val);
        }
    }

    QString currentKey = QStringLiteral("notes");
    QString buf;
    QString extra;
    auto commit = [&] {
        const QString v = buf.trimmed();
        if (!v.isEmpty()) {
            const QString prev = d.value(currentKey);
            d.setValue(currentKey, prev.isEmpty() ? v : prev + "\n\n" + v);
        }
        buf.clear();
    };
    for (; i < lines.size(); ++i) {
        const QString l = lines[i];
        if (l.startsWith("## ")) {
            commit();
            const QString label = l.mid(3).trimmed();
            currentKey = QStringLiteral("notes");
            bool known = false;
            for (const NoteField &f : tpl) {
                if (f.label.compare(label, Qt::CaseInsensitive) == 0 || f.key.compare(label, Qt::CaseInsensitive) == 0) {
                    currentKey = f.key;
                    known = true;
                    break;
                }
            }
            if (!known)
                buf += "## " + label + "\n";
            continue;
        }
        buf += l + '\n';
    }
    commit();
    return d;
}

// --------------------------------------------------------------- Project

std::unique_ptr<Project> Project::create(const QString &dir, const QString &title, const QString &author, QString *error)
{
    QDir d(dir);
    if (!d.mkpath(".")) {
        if (error)
            *error = QStringLiteral("Cannot create the folder.");
        return nullptr;
    }
    if (isWork(d.absolutePath())) {
        if (error)
            *error = QStringLiteral("A work already lives in this folder.");
        return nullptr;
    }
    std::unique_ptr<Project> p(new Project);
    p->m_dir = d.absolutePath();
    p->m_title = title;
    p->m_author = author;
    p->addChapter(QString(), QString(), QStringLiteral("Chapter One"));
    p->writeOutline(QString());
    if (!p->save()) {
        if (error)
            *error = QStringLiteral("Cannot write to the folder.");
        return nullptr;
    }
    return p;
}

std::unique_ptr<Project> Project::open(const QString &dir, QString *error)
{
    std::unique_ptr<Project> p(new Project);
    p->m_dir = QDir(dir).absolutePath();
    if (!p->load(error))
        return nullptr;
    return p;
}

static Entry entryFromJson(const QJsonObject &o)
{
    Entry e;
    e.type = o.value("type").toString() == "part" ? Entry::Part : Entry::Chapter;
    e.id = o.value("id").toString();
    e.title = o.value("title").toString();
    e.file = o.value("file").toString();
    e.status = o.value("status").toString("draft");
    e.synopsis = o.value("synopsis").toString();
    for (const QJsonValue &c : o.value("children").toArray())
        e.children.append(entryFromJson(c.toObject()));
    return e;
}

static QJsonObject entryToJson(const Entry &e)
{
    QJsonObject o{{"type", e.type == Entry::Part ? "part" : "chapter"}, {"id", e.id}, {"title", e.title}};
    if (e.type == Entry::Chapter) {
        o["file"] = e.file;
        o["status"] = e.status;
        o["synopsis"] = e.synopsis;
    } else {
        QJsonArray children;
        for (const Entry &c : e.children)
            children.append(entryToJson(c));
        o["children"] = children;
    }
    return o;
}

bool Project::isWork(const QString &dir)
{
    return QFileInfo::exists(QDir(dir).filePath(kProjectFile)) || QFileInfo::exists(QDir(dir).filePath(kLegacyProjectFile));
}

bool Project::load(QString *error)
{
    QFile f(absPath(QFileInfo::exists(absPath(kProjectFile)) ? kProjectFile : kLegacyProjectFile));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("No sho.json in this folder.");
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("sho.json is damaged: ") + pe.errorString();
        return false;
    }
    const QJsonObject o = doc.object();
    m_title = o.value("title").toString();
    m_author = o.value("author").toString();
    m_style = BookStyle::fromJson(o.value("style").toObject());
    m_entries.clear();
    for (const QJsonValue &v : o.value("manuscript").toArray())
        m_entries.append(entryFromJson(v.toObject()));
    m_notes.clear();
    for (const QJsonValue &v : o.value("notes").toArray()) {
        const QJsonObject n = v.toObject();
        m_notes.append({n.value("id").toString(), n.value("kind").toString(), n.value("file").toString(), n.value("name").toString()});
    }
    return true;
}

bool Project::save()
{
    QJsonArray manuscript;
    for (const Entry &e : m_entries)
        manuscript.append(entryToJson(e));
    QJsonArray notes;
    for (const NoteInfo &n : m_notes)
        notes.append(QJsonObject{{"id", n.id}, {"kind", n.kind}, {"file", n.file}, {"name", n.name}});
    const QJsonObject o{
        {"format", 1},
        {"app", "Sho"},
        {"title", m_title},
        {"author", m_author},
        {"style", m_style.toJson()},
        {"manuscript", manuscript},
        {"notes", notes},
    };
    return writeText(absPath(kProjectFile), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Indented)));
}

QString Project::absPath(const QString &rel) const
{
    return QDir(m_dir).filePath(rel);
}

QString Project::newId(const QString &prefix) const
{
    for (;;) {
        const QString id = prefix + QString::number(QRandomGenerator::global()->bounded(0x100000, 0xFFFFFF), 16);
        bool clash = false;
        for (const NoteInfo &n : m_notes)
            clash |= n.id == id;
        if (!clash && !const_cast<Project *>(this)->find(id))
            return id;
    }
}

void Project::setTitle(const QString &t)
{
    m_title = t;
    save();
    emit metaChanged();
}

void Project::setAuthor(const QString &a)
{
    m_author = a;
    save();
    emit metaChanged();
}

void Project::setStyle(const BookStyle &s)
{
    m_style = s;
    save();
    emit styleChanged();
}

Entry *Project::find(const QString &id)
{
    for (Entry &e : m_entries) {
        if (e.id == id)
            return &e;
        for (Entry &c : e.children) {
            if (c.id == id)
                return &c;
        }
    }
    return nullptr;
}

Entry *Project::parentOf(const QString &id)
{
    for (Entry &e : m_entries) {
        for (Entry &c : e.children) {
            if (c.id == id)
                return &e;
        }
    }
    return nullptr;
}

QVector<const Entry *> Project::chaptersInOrder() const
{
    QVector<const Entry *> out;
    for (const Entry &e : m_entries) {
        if (e.type == Entry::Chapter)
            out << &e;
        for (const Entry &c : e.children)
            out << &c;
    }
    return out;
}

QString Project::addChapter(const QString &partId, const QString &afterId, const QString &title)
{
    Entry e;
    e.type = Entry::Chapter;
    e.id = newId("c");
    e.title = title;
    e.file = "chapters/" + e.id + ".md";
    e.status = "draft";
    writeText(absPath(e.file), "# " + title + "\n");

    QVector<Entry> *list = &m_entries;
    if (Entry *part = find(partId); part && part->type == Entry::Part)
        list = &part->children;
    else if (Entry *parent = parentOf(afterId))
        list = &parent->children;

    int at = list->size();
    for (int i = 0; i < list->size(); ++i) {
        if ((*list)[i].id == afterId)
            at = i + 1;
    }
    list->insert(at, e);
    save();
    emit structureChanged();
    return e.id;
}

QString Project::addPart(const QString &afterId, const QString &title)
{
    Entry e;
    e.type = Entry::Part;
    e.id = newId("p");
    e.title = title;
    int at = m_entries.size();
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].id == afterId)
            at = i + 1;
    }
    m_entries.insert(at, e);
    save();
    emit structureChanged();
    return e.id;
}

void Project::remove(const QString &id)
{
    // Files go to .trash/ rather than disappearing; writing is precious.
    auto trash = [this](const Entry &e) {
        if (e.file.isEmpty())
            return;
        QDir(m_dir).mkpath(".trash");
        const QString target = absPath(".trash/" + QFileInfo(e.file).fileName());
        QFile::remove(target);
        QFile::rename(absPath(e.file), target);
    };
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].id == id) {
            trash(m_entries[i]);
            for (const Entry &c : m_entries[i].children)
                trash(c);
            m_entries.removeAt(i);
            save();
            emit structureChanged();
            return;
        }
        auto &children = m_entries[i].children;
        for (int j = 0; j < children.size(); ++j) {
            if (children[j].id == id) {
                trash(children[j]);
                children.removeAt(j);
                save();
                emit structureChanged();
                return;
            }
        }
    }
}

void Project::setEntries(const QVector<Entry> &entries)
{
    m_entries = entries;
    save();
    emit structureChanged();
}

QString Project::readChapter(const QString &id) const
{
    if (Entry *e = const_cast<Project *>(this)->find(id))
        return readText(absPath(e->file));
    return {};
}

bool Project::writeChapter(const QString &id, const QString &markdown)
{
    Entry *e = find(id);
    if (!e)
        return false;
    return writeText(absPath(e->file), markdown);
}

QString Project::addNote(const QString &kind, const QString &name)
{
    NoteInfo n{newId("n"), kind, QString(), name};
    n.file = "notes/" + n.id + ".md";
    NoteData d;
    d.kind = kind;
    d.setValue("name", name);
    writeText(absPath(n.file), NoteFile::serialize(d));
    m_notes.append(n);
    save();
    emit notesChanged();
    return n.id;
}

void Project::removeNote(const QString &id)
{
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes[i].id == id) {
            QDir(m_dir).mkpath(".trash");
            const QString target = absPath(".trash/" + QFileInfo(m_notes[i].file).fileName());
            QFile::remove(target);
            QFile::rename(absPath(m_notes[i].file), target);
            m_notes.removeAt(i);
            save();
            emit notesChanged();
            return;
        }
    }
}

NoteData Project::readNote(const QString &id) const
{
    for (const NoteInfo &n : m_notes) {
        if (n.id == id)
            return NoteFile::parse(readText(absPath(n.file)), n.kind);
    }
    return {};
}

bool Project::writeNote(const QString &id, const NoteData &data)
{
    for (NoteInfo &n : m_notes) {
        if (n.id != id)
            continue;
        const bool ok = writeText(absPath(n.file), NoteFile::serialize(data));
        const QString name = data.value("name");
        if (name != n.name) {
            n.name = name;
            save();
            emit notesChanged();
        }
        return ok;
    }
    return false;
}

QString Project::readOutline() const
{
    return readText(absPath("outline.md"));
}

bool Project::writeOutline(const QString &text)
{
    return writeText(absPath("outline.md"), text);
}
