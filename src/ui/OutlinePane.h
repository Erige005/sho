#pragma once

#include <QTimer>
#include <QWidget>

class GrowingEdit;
class Project;
class QScrollArea;

// The plan of the book: a free outline on top, then every chapter with its
// status and a few lines of synopsis.
class OutlinePane : public QWidget {
    Q_OBJECT
public:
    explicit OutlinePane(QWidget *parent = nullptr);

    void setProject(Project *project);
    void refresh();
    void saveNow();

signals:
    void chapterActivated(const QString &id);

private:
    Project *m_project = nullptr;
    QScrollArea *m_scroll = nullptr;
    GrowingEdit *m_outline = nullptr;
    QTimer m_saveTimer;
    bool m_outlineDirty = false;
    bool m_synopsisDirty = false;
};
