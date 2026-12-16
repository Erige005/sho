#pragma once

#include <QTreeWidget>
#include <QWidget>

class Project;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QTreeWidgetItem;

// Manuscript tree that only accepts sensible drops: chapters may live in a
// part or at the top level; parts never nest.
class ManuscriptTree : public QTreeWidget {
    Q_OBJECT
public:
    using QTreeWidget::QTreeWidget;
signals:
    void reordered();
protected:
    void dropEvent(QDropEvent *e) override;
};

class Sidebar : public QWidget {
    Q_OBJECT
public:
    explicit Sidebar(QWidget *parent = nullptr);

    void setProject(Project *project);
    void selectChapter(const QString &id);
    void selectNote(const QString &id);
    void clearSelection();
    void rebuild();

signals:
    void chapterActivated(const QString &id);
    void chapterRenameRequested(const QString &id, const QString &title);
    void chapterRemoved(const QString &id);
    void noteActivated(const QString &id);
    void noteRemoved(const QString &id);
    void outlineRequested();
    void wallRequested();
    void statsRequested();
    void exportRequested();
    void homeRequested();   // the work's title was clicked

protected:
    bool eventFilter(QObject *obj, QEvent *e) override;

private:
    void rebuildTree();
    void rebuildNotes();
    void syncOrderFromTree();
    void treeMenu(const QPoint &pos);
    void noteMenu(QListWidget *list, const QPoint &pos);
    void newChapter(const QString &afterId);
    void newNote(const QString &kind);
    QWidget *sectionHeader(const QString &title, const std::function<void()> &onAdd);

    Project *m_project = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_author = nullptr;
    ManuscriptTree *m_tree = nullptr;
    QListWidget *m_characters = nullptr;
    QListWidget *m_world = nullptr;
};
