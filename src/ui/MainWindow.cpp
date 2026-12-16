#include "ui/MainWindow.h"

#include "audio/Ambience.h"
#include "core/Theme.h"
#include "editor/EditorPane.h"
#include "model/DocFormat.h"
#include "model/Markdown.h"
#include "model/Project.h"
#include "model/Stats.h"
#include "platform/Dnd.h"
#include "platform/Platform.h"
#include "ui/AtmospherePanel.h"
#include "ui/Dialogs.h"
#include "ui/NotePane.h"
#include "ui/OutlinePane.h"
#include "ui/Sidebar.h"
#include "ui/StartScreen.h"
#include "ui/StatsPane.h"
#include "ui/WallPane.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>

MainWindow::MainWindow()
{
    setWindowTitle(QStringLiteral("Sho"));
    setMinimumSize(760, 520);
    setUnifiedTitleAndToolBarOnMac(true);

    m_root = new QStackedWidget(this);
    setCentralWidget(m_root);

    m_start = new StartScreen(m_root);
    m_root->addWidget(m_start);
    connect(m_start, &StartScreen::openRequested, this, &MainWindow::openProject);
    connect(m_start, &StartScreen::newRequested, this, &MainWindow::newProject);
    connect(m_start, &StartScreen::browseRequested, this, &MainWindow::browseProject);

    m_workspace = new QWidget(m_root);
    m_workspace->setObjectName("Workspace");
    m_workspace->setAttribute(Qt::WA_StyledBackground);
    auto *row = new QHBoxLayout(m_workspace);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    m_sidebar = new Sidebar(m_workspace);
    m_sidebar->setFixedWidth(272);
    row->addWidget(m_sidebar);
    m_center = new QStackedWidget(m_workspace);
    row->addWidget(m_center, 1);
    m_root->addWidget(m_workspace);

    m_editor = new EditorPane(m_center);
    m_outline = new OutlinePane(m_center);
    m_notes = new NotePane(m_center);
    m_wall = new WallPane(m_center);
    m_stats = new StatsPane(m_center);
    for (QWidget *w : {static_cast<QWidget *>(m_editor), static_cast<QWidget *>(m_outline), static_cast<QWidget *>(m_notes),
                       static_cast<QWidget *>(m_wall), static_cast<QWidget *>(m_stats)})
        m_center->addWidget(w);

    connect(m_sidebar, &Sidebar::chapterActivated, this, &MainWindow::openChapter);
    connect(m_sidebar, &Sidebar::noteActivated, this, &MainWindow::openNote);
    connect(m_sidebar, &Sidebar::chapterRenameRequested, this, &MainWindow::renameChapter);
    connect(m_sidebar, &Sidebar::chapterRemoved, this, [this](const QString &id) {
        if (m_editor->chapterId() == id)
            m_editor->closeChapter();
    });
    connect(m_sidebar, &Sidebar::noteRemoved, this, [this](const QString &id) {
        if (m_notes->noteId() == id) {
            m_notes->closeNote();
            showView(Editor);
        }
    });
    connect(m_sidebar, &Sidebar::outlineRequested, this, [this] { showView(Outline); });
    connect(m_sidebar, &Sidebar::wallRequested, this, [this] { showView(Wall); });
    connect(m_sidebar, &Sidebar::statsRequested, this, [this] { showView(Stats); });
    connect(m_sidebar, &Sidebar::homeRequested, this, &MainWindow::closeProject);
    connect(m_sidebar, &Sidebar::exportRequested, this, [this] {
        if (!m_project)
            return;
        saveAll();
        ExportDialog(m_project.get(), this).exec();
    });
    connect(m_outline, &OutlinePane::chapterActivated, this, &MainWindow::openChapter);
    connect(m_editor, &EditorPane::chapterRetitled, this, [this] { m_sidebar->rebuild(); });
    connect(m_editor, &EditorPane::focusModeRequested, this, [this] { setFocusMode(!m_focus); });
    connect(m_editor, &EditorPane::soundPanelRequested, this, [this](const QPoint &at) {
        auto *panel = new AtmospherePanel(m_editor->background(), this);
        connect(panel, &AtmospherePanel::backgroundChosen, m_editor, &EditorPane::setBackground);
        panel->popup(at);
    });

    m_capture = new CapturePopup(this);
    m_capture->hide();

    // Esc must always get out of focus mode, whichever widget has the keyboard.
    qApp->installEventFilter(this);

    connect(&Theme::instance(), &Theme::changed, this, [this] {
        QSettings().setValue("look/theme", int(Theme::instance().id()));
        Platform::setWindowColor(this, Theme::pal().bg, Theme::pal().dark);
    });

    buildMenus();
    m_root->setCurrentWidget(m_start);

    QSettings s;
    if (!restoreGeometry(s.value("window/geometry").toByteArray()))
        resize(1280, 820);
}

MainWindow::~MainWindow()
{
    // Child panes outlive the members; let them save while the project still exists.
    m_editor->setProject(nullptr);
    m_notes->setProject(nullptr);
    m_outline->setProject(nullptr);
    m_stats->setProject(nullptr);
    m_sidebar->setProject(nullptr);
}

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    if (!m_styled) {
        Platform::styleWindow(this);
        Platform::setWindowColor(this, Theme::pal().bg, Theme::pal().dark);
        m_styled = true;
    }
}

bool MainWindow::eventFilter(QObject *obj, QEvent *e)
{
    if (m_focus && (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress)) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Escape && ke->modifiers() == Qt::NoModifier && !QApplication::activePopupWidget()
            && !QApplication::activeModalWidget()) {
            if (e->type() == QEvent::KeyPress)
                setFocusMode(false);
            e->accept();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, e);
}

void MainWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange && m_focus && !isFullScreen() && QSettings().value("focus/fullscreen", true).toBool()) {
        // Leaving full screen with the green button also leaves focus mode.
        setFocusMode(false);
    }
}

// ---------------------------------------------------------------- menus

void MainWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    auto projectAction = [this](QMenu *m, const QString &text, const QKeySequence &key, auto slot) {
        QAction *a = m->addAction(text, this, slot);
        if (!key.isEmpty())
            a->setShortcut(key);
        m_projectActions << a;
        return a;
    };

    QMenu *file = bar->addMenu(QStringLiteral("File"));
    file->addAction(QStringLiteral("New Work…"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(QStringLiteral("Open…"), QKeySequence::Open, this, &MainWindow::browseProject);
    m_recentMenu = file->addMenu(QStringLiteral("Open Recent"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);
    file->addSeparator();
    projectAction(file, QStringLiteral("New Chapter"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), [this] {
        const QString after = m_editor->chapterId();
        QString part;
        if (Entry *p = m_project->parentOf(after))
            part = p->id;
        const int n = m_project->chaptersInOrder().size() + 1;
        openChapter(m_project->addChapter(part, after, QStringLiteral("Chapter %1").arg(n)));
    });
    projectAction(file, QStringLiteral("New Character"), {}, [this] { openNote(m_project->addNote("character", QString())); });
    projectAction(file, QStringLiteral("New Place or Thing"), {}, [this] { openNote(m_project->addNote("world", QString())); });
    file->addSeparator();
    projectAction(file, QStringLiteral("Export…"), QKeySequence(Qt::CTRL | Qt::Key_E), [this] {
        saveAll();
        ExportDialog(m_project.get(), this).exec();
    });
    projectAction(file, QStringLiteral("Show Work in Finder"), {}, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_project->dir()));
    });
    projectAction(file, QStringLiteral("Close Work"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W), [this] { closeProject(); });

    QMenu *format = bar->addMenu(QStringLiteral("Format"));
    projectAction(format, QStringLiteral("Bold"), QKeySequence::Bold, [this] { m_editor->toggleBold(); });
    projectAction(format, QStringLiteral("Italic"), QKeySequence::Italic, [this] { m_editor->toggleItalic(); });
    format->addSeparator();
    projectAction(format, QStringLiteral("Body Text"), QKeySequence(Qt::CTRL | Qt::Key_0), [this] { m_editor->setKind(wk::Para); });
    projectAction(format, QStringLiteral("Chapter Heading"), QKeySequence(Qt::CTRL | Qt::Key_1), [this] { m_editor->setKind(wk::H1); });
    projectAction(format, QStringLiteral("Section Heading"), QKeySequence(Qt::CTRL | Qt::Key_2), [this] { m_editor->setKind(wk::H2); });
    projectAction(format, QStringLiteral("Subheading"), QKeySequence(Qt::CTRL | Qt::Key_3), [this] { m_editor->setKind(wk::H3); });
    projectAction(format, QStringLiteral("Quotation"), QKeySequence(Qt::CTRL | Qt::Key_Apostrophe), [this] { m_editor->setKind(wk::Quote); });
    projectAction(format, QStringLiteral("Scene Break"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_8), [this] { m_editor->insertSceneBreak(); });
    projectAction(format, QStringLiteral("Ruby (Furigana)…"), QKeySequence(Qt::CTRL | Qt::Key_R), [this] { m_editor->insertRuby(); });
    format->addSeparator();
    projectAction(format, QStringLiteral("Vertical Writing"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V), [this] { m_editor->toggleVertical(); });
    projectAction(format, QStringLiteral("Justify"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_J), [this] { m_editor->toggleJustify(); });
    projectAction(format, QStringLiteral("Bigger"), QKeySequence(Qt::CTRL | Qt::Key_Equal), [this] { m_editor->changeFontSize(1); });
    projectAction(format, QStringLiteral("Smaller"), QKeySequence(Qt::CTRL | Qt::Key_Minus), [this] { m_editor->changeFontSize(-1); });

    QMenu *view = bar->addMenu(QStringLiteral("View"));
    projectAction(view, QStringLiteral("Manuscript"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_1), [this] { showView(Editor); });
    projectAction(view, QStringLiteral("Outline"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_2), [this] { showView(Outline); });
    projectAction(view, QStringLiteral("The Wall"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_3), [this] { showView(Wall); });
    projectAction(view, QStringLiteral("Statistics"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_4), [this] { showView(Stats); });
    view->addSeparator();
    projectAction(view, QStringLiteral("Toggle Sidebar"), QKeySequence(Qt::CTRL | Qt::Key_Backslash), [this] { toggleSidebar(); });
    projectAction(view, QStringLiteral("Focus Mode"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), [this] { setFocusMode(!m_focus); });
    projectAction(view, QStringLiteral("Atmosphere…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), [this] {
        auto *panel = new AtmospherePanel(m_editor->background(), this);
        connect(panel, &AtmospherePanel::backgroundChosen, m_editor, &EditorPane::setBackground);
        panel->popup(mapToGlobal(QPoint(width() - 40, 60)));
    });
    QMenu *paper = view->addMenu(QStringLiteral("Paper"));
    for (int i = 0; i < 3; ++i)
        paper->addAction(Theme::name(Theme::Id(i)), this, [i] { Theme::instance().setId(Theme::Id(i)); });

    QMenu *write = bar->addMenu(QStringLiteral("Write"));
    projectAction(write, QStringLiteral("Start a Writing Session"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), [this] {
        m_editor->startSession(QSettings().value("session/minutes", 25).toInt());
        showView(Editor);
    });
    projectAction(write, QStringLiteral("End the Session"), {}, [this] { m_editor->stopSession(); });
    write->addSeparator();
    write->addAction(QStringLiteral("Catch an Idea…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I), this, [this] { m_capture->open(); });
    QAction *prefs = write->addAction(QStringLiteral("Preferences…"), QKeySequence::Preferences, this, [this] {
        PreferencesDialog(m_project.get(), this).exec();
    });
    prefs->setMenuRole(QAction::PreferencesRole);

    QMenu *help = bar->addMenu(QStringLiteral("Help"));
    QAction *about = help->addAction(QStringLiteral("About Sho"), this, [this] {
        QMessageBox::about(this, QStringLiteral("Sho"),
                           QStringLiteral("<p style='font-size:22px'><i>Sho</i></p>"
                                          "<p>Version %1. A quiet room for writing novels.</p>"
                                          "<p>Free software under the GNU GPL v3 or later.<br>"
                                          "Fonts: EB Garamond, Literata, Shippori Mincho, Courier Prime (SIL Open Font License).</p>")
                               .arg(QStringLiteral(SHO_VERSION)));
    });
    about->setMenuRole(QAction::AboutRole);
    help->addAction(QStringLiteral("Do Not Disturb Setup…"), this, [this] { DndGuideDialog(this).exec(); });

    for (QAction *a : m_projectActions)
        a->setEnabled(false);
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    for (const QString &d : StartScreen::recent())
        m_recentMenu->addAction(QDir::toNativeSeparators(d).replace(QDir::homePath(), "~"), this, [this, d] { openProject(d); });
    if (m_recentMenu->isEmpty())
        m_recentMenu->addAction(QStringLiteral("Nothing yet"))->setEnabled(false);
}

// ---------------------------------------------------------------- projects

void MainWindow::newProject()
{
    QString title, author;
    const QString dir = askNewWork(this, &title, &author);
    if (dir.isEmpty())
        return;
    QString error;
    auto p = Project::create(dir, title, author, &error);
    if (!p) {
        QMessageBox::warning(this, QStringLiteral("New work"), error);
        return;
    }
    openProject(dir);
}

void MainWindow::browseProject()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Open a work (a folder with sho.json)"),
                                                          QSettings().value("newWorkDir").toString());
    if (!dir.isEmpty())
        openProject(dir);
}

QString MainWindow::lastChapterKey() const
{
    const QByteArray h = QCryptographicHash::hash(m_project->dir().toUtf8(), QCryptographicHash::Md5).toHex().left(10);
    return QStringLiteral("lastChapter/%1").arg(QString::fromLatin1(h));
}

bool MainWindow::openProject(const QString &dir)
{
    QString error;
    auto p = Project::open(dir, &error);
    if (!p) {
        QMessageBox::warning(this, QStringLiteral("Open"), error);
        StartScreen::forget(dir);
        m_start->refresh();
        return false;
    }
    closeProject();
    m_project = std::move(p);
    StartScreen::remember(m_project->dir());
    connect(m_project.get(), &Project::metaChanged, this, &MainWindow::updateTitle);

    m_sidebar->setProject(m_project.get());
    m_editor->setProject(m_project.get());
    m_outline->setProject(m_project.get());
    m_notes->setProject(m_project.get());
    m_stats->setProject(m_project.get());
    for (QAction *a : m_projectActions)
        a->setEnabled(true);
    m_root->setCurrentWidget(m_workspace);
    updateTitle();

    QString last = QSettings().value(lastChapterKey()).toString();
    if (!m_project->find(last)) {
        const auto chapters = m_project->chaptersInOrder();
        last = chapters.isEmpty() ? QString() : chapters.first()->id;
    }
    showView(Editor);
    if (!last.isEmpty())
        openChapter(last);
    return true;
}

void MainWindow::closeProject()
{
    if (!m_project)
        return;
    if (m_focus)
        setFocusMode(false);
    saveAll();
    m_editor->setProject(nullptr);
    m_outline->setProject(nullptr);
    m_notes->setProject(nullptr);
    m_stats->setProject(nullptr);
    m_sidebar->setProject(nullptr);
    m_project.reset();
    for (QAction *a : m_projectActions)
        a->setEnabled(false);
    m_start->refresh();
    m_root->setCurrentWidget(m_start);
    updateTitle();
}

void MainWindow::saveAll()
{
    m_editor->saveNow();
    m_notes->saveNow();
    m_outline->saveNow();
    WallStore::instance().flush();
    Stats::instance().flush();
}

void MainWindow::updateTitle()
{
    setWindowTitle(m_project ? QStringLiteral("%1 — Sho").arg(m_project->title()) : QStringLiteral("Sho"));
}

// ---------------------------------------------------------------- views

void MainWindow::showView(View v)
{
    if (v != Note)
        m_notes->saveNow();
    if (v != Outline)
        m_outline->saveNow();
    if (v != Editor)
        m_editor->saveNow();
    m_view = v;
    switch (v) {
    case Editor:
        m_center->setCurrentWidget(m_editor);
        m_sidebar->selectChapter(m_editor->chapterId());
        m_editor->focusEditor();
        break;
    case Outline:
        m_outline->refresh();
        m_center->setCurrentWidget(m_outline);
        m_sidebar->clearSelection();
        break;
    case Note:
        m_center->setCurrentWidget(m_notes);
        break;
    case Wall:
        m_center->setCurrentWidget(m_wall);
        m_wall->refresh();
        m_sidebar->clearSelection();
        break;
    case Stats:
        m_stats->refresh();
        m_center->setCurrentWidget(m_stats);
        m_sidebar->clearSelection();
        break;
    }
}

void MainWindow::openChapter(const QString &id)
{
    if (!m_project || !m_project->find(id))
        return;
    m_editor->openChapter(id);
    QSettings().setValue(lastChapterKey(), id);
    showView(Editor);
}

void MainWindow::openNote(const QString &id)
{
    if (!m_project)
        return;
    m_notes->openNote(id);
    m_sidebar->selectNote(id);
    showView(Note);
}

void MainWindow::renameChapter(const QString &id, const QString &title)
{
    if (!m_project)
        return;
    if (m_editor->chapterId() == id) {
        m_editor->renameChapter(title);
    } else {
        QVector<md::Block> blocks = md::parse(m_project->readChapter(id));
        md::Block heading;
        heading.kind = wk::H1;
        heading.spans.append({title, {}, false, false});
        bool replaced = false;
        for (md::Block &b : blocks) {
            if (b.kind == wk::H1) {
                b = heading;
                replaced = true;
                break;
            }
        }
        if (!replaced)
            blocks.prepend(heading);
        m_project->writeChapter(id, md::serialize(blocks));
    }
    if (Entry *e = m_project->find(id)) {
        e->title = title;
        m_project->save();
    }
    m_sidebar->rebuild();
}

void MainWindow::toggleSidebar()
{
    m_sidebar->setVisible(!m_sidebar->isVisible());
}

void MainWindow::setFocusMode(bool on)
{
    if (on == m_focus || !m_project)
        return;
    m_focus = on;
    QSettings s;
    if (on) {
        showView(Editor);
        m_sidebarWasVisible = m_sidebar->isVisible();
        m_wasFullScreen = isFullScreen();
        m_sidebar->hide();
        if (s.value("focus/fullscreen", true).toBool() && !m_wasFullScreen)
            showFullScreen();
        if (s.value("focus/dnd", false).toBool())
            Dnd::set(true);
        if (s.value("focus/sound", true).toBool()) {
            bool any = false;
            for (int i = 0; i < Ambience::SourceCount; ++i)
                any |= Ambience::instance().level(i) > 0;
            if (any)
                Ambience::instance().setOn(true);
        }
    } else {
        m_sidebar->setVisible(m_sidebarWasVisible);
        if (isFullScreen() && !m_wasFullScreen)
            showNormal();
        if (s.value("focus/dnd", false).toBool())
            Dnd::set(false);
    }
    m_editor->setFocusMode(on);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_focus)
        setFocusMode(false);
    saveAll();
    QSettings().setValue("window/geometry", saveGeometry());
    QSettings().setValue("session/openProject", m_project ? m_project->dir() : QString());
    Ambience::instance().setOn(false);
    e->accept();
}

#ifndef NDEBUG
void MainWindow::devStep(const QString &step)
{
    const QString arg = step.section(':', 1);
    if (step.startsWith("chapter"))
        openChapter(arg);
    else if (step == "vertical")
        m_editor->toggleVertical();
    else if (step == "outline")
        showView(Outline);
    else if (step == "wall")
        showView(Wall);
    else if (step == "stats")
        showView(Stats);
    else if (step.startsWith("note"))
        openNote(arg);
    else if (step == "focus") {
        m_sidebar->hide();
        m_editor->setFocusMode(true);
    } else if (step == "start")
        closeProject();
    else if (step.startsWith("theme"))
        Theme::instance().setId(Theme::Id(arg.toInt()));
    else if (step.startsWith("bg"))
        m_editor->setBackground(arg.toInt());
    else if (step == "toolbar")
        m_editor->devShowToolbar();
    else if (step == "unfocus") {
        m_editor->setFocusMode(false);
        m_sidebar->show();
    } else if (step == "notoolbar")
        m_editor->devHideToolbar();
    else if (step == "focuson")
        setFocusMode(true);
    else if (step == "esc") {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
        QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : this;
        QApplication::sendEvent(target, &press);
        QApplication::sendEvent(target, &release);
    } else if (step.startsWith("key")) {
        // key:selectall | key:backspace | key:undo, sent to the focused widget
        const QString k = step.section(':', 1);
        QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : this;
        const int key = k == "selectall" ? Qt::Key_A : k == "undo" ? Qt::Key_Z : Qt::Key_Backspace;
        const Qt::KeyboardModifiers mods = k == "backspace" ? Qt::NoModifier : Qt::ControlModifier;
        QKeyEvent press(QEvent::KeyPress, key, mods);
        QKeyEvent release(QEvent::KeyRelease, key, mods);
        QApplication::sendEvent(target, &press);
        QApplication::sendEvent(target, &release);
    } else if (step.startsWith("rename"))
        renameChapter(m_editor->chapterId(), arg);
    else if (step == "save")
        m_editor->saveNow();
    else if (step == "state")
        qInfo("state focus=%d fullscreen=%d sidebar=%d", m_focus, isFullScreen(), m_sidebar->isVisible());
    else if (step == "atmosphere")
        m_editor->devOpenAtmosphere();
    else if (step == "capture")
        m_capture->open();
}
#endif
