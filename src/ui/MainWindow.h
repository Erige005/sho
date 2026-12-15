#pragma once

#include <QMainWindow>

#include <memory>

class CapturePopup;
class EditorPane;
class NotePane;
class OutlinePane;
class Project;
class QMenu;
class QStackedWidget;
class Sidebar;
class StartScreen;
class StatsPane;
class WallPane;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    bool openProject(const QString &dir);

#ifndef NDEBUG
    // Development hook: drive the UI from WRIINK_SNAPSHOT_STEPS for screenshots.
    void devStep(const QString &step);
#endif

protected:
    void closeEvent(QCloseEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void changeEvent(QEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *e) override;

private:
    enum View { Editor, Outline, Note, Wall, Stats };

    void buildMenus();
    void newProject();
    void browseProject();
    void closeProject();
    void showView(View v);
    void openChapter(const QString &id);
    void openNote(const QString &id);
    void renameChapter(const QString &id, const QString &title);
    void setFocusMode(bool on);
    void toggleSidebar();
    void saveAll();
    void rebuildRecentMenu();
    void updateTitle();
    QString lastChapterKey() const;

    std::unique_ptr<Project> m_project;
    QStackedWidget *m_root = nullptr;
    StartScreen *m_start = nullptr;
    QWidget *m_workspace = nullptr;
    Sidebar *m_sidebar = nullptr;
    QStackedWidget *m_center = nullptr;
    EditorPane *m_editor = nullptr;
    OutlinePane *m_outline = nullptr;
    NotePane *m_notes = nullptr;
    WallPane *m_wall = nullptr;
    StatsPane *m_stats = nullptr;
    CapturePopup *m_capture = nullptr;
    QMenu *m_recentMenu = nullptr;
    QList<QAction *> m_projectActions;
    View m_view = Editor;
    bool m_focus = false;
    bool m_wasFullScreen = false;
    bool m_sidebarWasVisible = true;
    bool m_styled = false;
};
