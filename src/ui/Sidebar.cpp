#include "ui/Sidebar.h"

#include "core/Theme.h"
#include "model/Project.h"
#include "platform/Platform.h"

#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

enum { IdRole = Qt::UserRole, TypeRole = Qt::UserRole + 1 };

QString roman(int n)
{
    static const QPair<int, const char *> table[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"},
                                                     {90, "XC"},  {50, "L"},   {40, "XL"}, {10, "X"},   {9, "IX"},
                                                     {5, "V"},    {4, "IV"},   {1, "I"}};
    QString out;
    for (const auto &[v, s] : table) {
        while (n >= v) {
            out += QLatin1String(s);
            n -= v;
        }
    }
    return out;
}

QString statusMark(const QString &status)
{
    if (status == "idea") return QStringLiteral("○");
    if (status == "revised") return QStringLiteral("◑");
    if (status == "final") return QStringLiteral("●");
    return QStringLiteral("◔");
}

bool confirm(QWidget *parent, const QString &text)
{
    QMessageBox box(parent);
    box.setWindowModality(Qt::WindowModal);
    box.setText(text);
    box.setInformativeText(QStringLiteral("It moves to the .trash folder inside the work, so it can be recovered."));
    box.setStandardButtons(QMessageBox::Cancel | QMessageBox::Ok);
    box.button(QMessageBox::Ok)->setText(QStringLiteral("Remove"));
    box.setDefaultButton(QMessageBox::Cancel);
    return box.exec() == QMessageBox::Ok;
}

}

void ManuscriptTree::dropEvent(QDropEvent *e)
{
    QTreeWidget::dropEvent(e);
    // Parts never nest: lift any part that landed inside another.
    for (int i = 0; i < topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = topLevelItem(i);
        for (int j = top->childCount() - 1; j >= 0; --j) {
            if (top->child(j)->data(0, TypeRole).toInt() == Entry::Part) {
                QTreeWidgetItem *part = top->takeChild(j);
                insertTopLevelItem(i + 1, part);
            }
        }
    }
    emit reordered();
}

Sidebar::Sidebar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("Sidebar");
    setAttribute(Qt::WA_StyledBackground);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(20, Platform::titleBarInset() + 18, 14, 16);
    lay->setSpacing(4);

    auto *home = new QPushButton(QStringLiteral("‹  ALL WORKS"), this);
    home->setProperty("flat", true);
    home->setFocusPolicy(Qt::NoFocus);
    home->setCursor(Qt::PointingHandCursor);
    home->setToolTip(QStringLiteral("Close this work  ⌘⇧W"));
    home->setStyleSheet(QStringLiteral("text-align: left; padding: 0 0 10px 0; font-size: 10px;"));
    connect(home, &QPushButton::clicked, this, &Sidebar::homeRequested);
    lay->addWidget(home, 0, Qt::AlignLeft);

    m_title = new QLabel(this);
    m_title->setWordWrap(true);
    m_title->setStyleSheet(QStringLiteral("font-size: 22px; font-style: italic;"));
    // The title leads back to the list of works.
    m_title->setCursor(Qt::PointingHandCursor);
    m_title->setToolTip(QStringLiteral("Back to all works  ⌘⇧W"));
    m_title->installEventFilter(this);
    lay->addWidget(m_title);
    m_author = new QLabel(this);
    m_author->setProperty("role", "hint");
    lay->addWidget(m_author);
    lay->addSpacing(18);

    lay->addWidget(sectionHeader(QStringLiteral("MANUSCRIPT"), [this] {
        QMenu menu(this);
        menu.addAction(QStringLiteral("New chapter"), this, [this] { newChapter(QString()); });
        menu.addAction(QStringLiteral("New part"), this, [this] {
            if (!m_project)
                return;
            bool ok = false;
            const QString t = QInputDialog::getText(window(), QStringLiteral("New part"), QStringLiteral("Name"),
                                                    QLineEdit::Normal, QStringLiteral("Part"), &ok);
            if (ok && !t.trimmed().isEmpty())
                m_project->addPart(QString(), t.trimmed());
        });
        menu.exec(QCursor::pos());
    }));

    m_tree = new ManuscriptTree(this);
    m_tree->setColumnCount(2);
    m_tree->header()->hide();
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_tree->header()->resizeSection(1, 22);
    m_tree->setIndentation(14);
    m_tree->setRootIsDecorated(false);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setDefaultDropAction(Qt::MoveAction);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setFocusPolicy(Qt::NoFocus);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
        if (item->data(0, TypeRole).toInt() == Entry::Chapter)
            emit chapterActivated(item->data(0, IdRole).toString());
        else
            item->setExpanded(!item->isExpanded());
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this, &Sidebar::treeMenu);
    connect(m_tree, &ManuscriptTree::reordered, this, &Sidebar::syncOrderFromTree);
    lay->addWidget(m_tree, 1);
    lay->addSpacing(10);

    auto makeList = [this](const QString &kind) {
        auto *list = new QListWidget(this);
        list->setFocusPolicy(Qt::NoFocus);
        list->setContextMenuPolicy(Qt::CustomContextMenu);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        connect(list, &QListWidget::itemClicked, this,
                [this](QListWidgetItem *it) { emit noteActivated(it->data(IdRole).toString()); });
        connect(list, &QWidget::customContextMenuRequested, this, [this, list](const QPoint &p) { noteMenu(list, p); });
        Q_UNUSED(kind);
        return list;
    };

    lay->addWidget(sectionHeader(QStringLiteral("CHARACTERS"), [this] { newNote("character"); }));
    m_characters = makeList("character");
    lay->addWidget(m_characters);
    lay->addSpacing(10);
    lay->addWidget(sectionHeader(QStringLiteral("WORLD"), [this] { newNote("world"); }));
    m_world = makeList("world");
    lay->addWidget(m_world);
    lay->addSpacing(12);

    auto *rule = new QWidget(this);
    rule->setObjectName("Rule");
    rule->setFixedHeight(1);
    lay->addWidget(rule);
    lay->addSpacing(8);

    auto *links = new QHBoxLayout;
    links->setSpacing(2);
    auto link = [this, links](const QString &text, void (Sidebar::*sig)()) {
        auto *b = new QPushButton(text, this);
        b->setProperty("flat", true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, sig);
        links->addWidget(b);
    };
    link(QStringLiteral("Outline"), &Sidebar::outlineRequested);
    link(QStringLiteral("Wall"), &Sidebar::wallRequested);
    link(QStringLiteral("Stats"), &Sidebar::statsRequested);
    link(QStringLiteral("Export"), &Sidebar::exportRequested);
    links->addStretch(1);
    lay->addLayout(links);
}

bool Sidebar::eventFilter(QObject *obj, QEvent *e)
{
    if (obj == m_title && e->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && m_title->rect().contains(static_cast<QMouseEvent *>(e)->position().toPoint())) {
        emit homeRequested();
        return true;
    }
    return QWidget::eventFilter(obj, e);
}

QWidget *Sidebar::sectionHeader(const QString &title, const std::function<void()> &onAdd)
{
    auto *w = new QWidget(this);
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 2);
    auto *label = new QLabel(title, w);
    label->setProperty("role", "caps");
    row->addWidget(label);
    row->addStretch(1);
    auto *add = new QToolButton(w);
    add->setText(QStringLiteral("+"));
    add->setProperty("flat", true);
    add->setFocusPolicy(Qt::NoFocus);
    add->setCursor(Qt::PointingHandCursor);
    add->setToolTip(QStringLiteral("Add"));
    connect(add, &QToolButton::clicked, w, onAdd);
    row->addWidget(add);
    return w;
}

void Sidebar::setProject(Project *project)
{
    m_project = project;
    if (project) {
        connect(project, &Project::structureChanged, this, &Sidebar::rebuildTree);
        connect(project, &Project::notesChanged, this, &Sidebar::rebuildNotes);
        connect(project, &Project::metaChanged, this, &Sidebar::rebuild);
    }
    rebuild();
}

void Sidebar::rebuild()
{
    m_title->setText(m_project ? m_project->title() : QString());
    m_author->setText(m_project ? m_project->author() : QString());
    m_author->setVisible(m_project && !m_project->author().isEmpty());
    rebuildTree();
    rebuildNotes();
}

void Sidebar::rebuildTree()
{
    QString selected;
    if (auto *cur = m_tree->currentItem())
        selected = cur->data(0, IdRole).toString();
    m_tree->clear();
    if (!m_project)
        return;

    int chapterNo = 0, partNo = 0;
    auto chapterItem = [&](const Entry &e) {
        auto *it = new QTreeWidgetItem;
        ++chapterNo;
        it->setText(0, QStringLiteral("%1    %2").arg(chapterNo).arg(e.title.isEmpty() ? QStringLiteral("Untitled") : e.title));
        it->setText(1, statusMark(e.status));
        it->setToolTip(1, e.status);
        it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        it->setForeground(1, Theme::pal().muted);
        it->setData(0, IdRole, e.id);
        it->setData(0, TypeRole, int(Entry::Chapter));
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        return it;
    };
    for (const Entry &e : m_project->entries()) {
        if (e.type == Entry::Chapter) {
            m_tree->addTopLevelItem(chapterItem(e));
            continue;
        }
        auto *part = new QTreeWidgetItem;
        part->setText(0, QStringLiteral("%1  ·  %2").arg(roman(++partNo), e.title.toUpper()));
        QFont f(Theme::uiMono());
        f.setPixelSize(11);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
        part->setFont(0, f);
        part->setData(0, IdRole, e.id);
        part->setData(0, TypeRole, int(Entry::Part));
        part->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        m_tree->addTopLevelItem(part);
        for (const Entry &c : e.children)
            part->addChild(chapterItem(c));
        part->setExpanded(true);
    }
    if (!selected.isEmpty())
        selectChapter(selected);
}

void Sidebar::rebuildNotes()
{
    m_characters->clear();
    m_world->clear();
    if (!m_project)
        return;
    for (const NoteInfo &n : m_project->notes()) {
        auto *it = new QListWidgetItem(n.name.isEmpty() ? QStringLiteral("Unnamed") : n.name);
        it->setData(IdRole, n.id);
        (n.kind == "world" ? m_world : m_characters)->addItem(it);
    }
    // Notes take only the room they need; the manuscript gets the rest.
    for (QListWidget *list : {m_characters, m_world}) {
        const int row = list->count() ? list->sizeHintForRow(0) : 28;
        list->setFixedHeight(qBound(row, row * list->count() + 4, row * 6 + 4));
    }
}

void Sidebar::selectChapter(const QString &id)
{
    m_characters->clearSelection();
    m_world->clearSelection();
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, IdRole).toString() == id) {
            m_tree->setCurrentItem(*it);
            return;
        }
        ++it;
    }
}

void Sidebar::selectNote(const QString &id)
{
    m_tree->clearSelection();
    m_tree->setCurrentItem(nullptr);
    for (QListWidget *list : {m_characters, m_world}) {
        list->clearSelection();
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->data(IdRole).toString() == id)
                list->setCurrentRow(i);
        }
    }
}

void Sidebar::clearSelection()
{
    m_tree->clearSelection();
    m_tree->setCurrentItem(nullptr);
    m_characters->clearSelection();
    m_world->clearSelection();
}

void Sidebar::syncOrderFromTree()
{
    if (!m_project)
        return;
    QVector<Entry> out;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = m_tree->topLevelItem(i);
        const Entry *src = m_project->find(top->data(0, IdRole).toString());
        if (!src)
            continue;
        Entry e = *src;
        if (e.type == Entry::Part) {
            e.children.clear();
            for (int j = 0; j < top->childCount(); ++j) {
                if (const Entry *c = m_project->find(top->child(j)->data(0, IdRole).toString()))
                    e.children.append(*c);
            }
        }
        out.append(e);
    }
    m_project->setEntries(out);
}

void Sidebar::newChapter(const QString &afterId)
{
    if (!m_project)
        return;
    bool ok = false;
    const int n = m_project->chaptersInOrder().size() + 1;
    const QString t = QInputDialog::getText(window(), QStringLiteral("New chapter"), QStringLiteral("Title"),
                                            QLineEdit::Normal, QStringLiteral("Chapter %1").arg(n), &ok);
    if (!ok)
        return;
    QString partId;
    if (Entry *e = m_project->find(afterId); e && e->type == Entry::Part)
        partId = afterId;
    const QString id = m_project->addChapter(partId, afterId, t.trimmed().isEmpty() ? QStringLiteral("Untitled") : t.trimmed());
    emit chapterActivated(id);
}

void Sidebar::newNote(const QString &kind)
{
    if (!m_project)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(window(), kind == "world" ? QStringLiteral("New place or thing") : QStringLiteral("New character"),
                                               QStringLiteral("Name"), QLineEdit::Normal, QString(), &ok);
    if (!ok)
        return;
    const QString id = m_project->addNote(kind, name.trimmed());
    emit noteActivated(id);
}

void Sidebar::treeMenu(const QPoint &pos)
{
    if (!m_project)
        return;
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    QMenu menu(this);
    if (!item) {
        menu.addAction(QStringLiteral("New chapter"), this, [this] { newChapter(QString()); });
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
        return;
    }
    const QString id = item->data(0, IdRole).toString();
    Entry *e = m_project->find(id);
    if (!e)
        return;

    menu.addAction(QStringLiteral("Rename…"), this, [this, id, e] {
        bool ok = false;
        const QString t = QInputDialog::getText(window(), QStringLiteral("Rename"), QStringLiteral("Title"),
                                                QLineEdit::Normal, e->title, &ok);
        if (!ok || t.trimmed().isEmpty())
            return;
        if (e->type == Entry::Part) {
            e->title = t.trimmed();
            m_project->save();
            rebuildTree();
        } else {
            emit chapterRenameRequested(id, t.trimmed());
        }
    });
    if (e->type == Entry::Chapter) {
        QMenu *status = menu.addMenu(QStringLiteral("Status"));
        for (const QString &s : {QStringLiteral("idea"), QStringLiteral("draft"), QStringLiteral("revised"), QStringLiteral("final")}) {
            QAction *a = status->addAction(statusMark(s) + "  " + s.left(1).toUpper() + s.mid(1));
            a->setCheckable(true);
            a->setChecked(e->status == s);
            connect(a, &QAction::triggered, this, [this, e, s] {
                e->status = s;
                m_project->save();
                rebuildTree();
            });
        }
    }
    menu.addAction(e->type == Entry::Part ? QStringLiteral("New chapter in this part") : QStringLiteral("New chapter after"),
                   this, [this, id] { newChapter(id); });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Remove…"), this, [this, id, e] {
        const QString what = e->type == Entry::Part ? QStringLiteral("the part “%1” and its chapters").arg(e->title)
                                                    : QStringLiteral("“%1”").arg(e->title);
        if (!confirm(window(), QStringLiteral("Remove %1?").arg(what)))
            return;
        QStringList removed;
        if (e->type == Entry::Part) {
            for (const Entry &c : e->children)
                removed << c.id;
        } else {
            removed << id;
        }
        m_project->remove(id);
        for (const QString &r : removed)
            emit chapterRemoved(r);
    });
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void Sidebar::noteMenu(QListWidget *list, const QPoint &pos)
{
    QListWidgetItem *item = list->itemAt(pos);
    if (!item || !m_project)
        return;
    const QString id = item->data(IdRole).toString();
    QMenu menu(this);
    menu.addAction(QStringLiteral("Remove…"), this, [this, id, item] {
        if (!confirm(window(), QStringLiteral("Remove “%1”?").arg(item->text())))
            return;
        m_project->removeNote(id);
        emit noteRemoved(id);
    });
    menu.exec(list->viewport()->mapToGlobal(pos));
}
