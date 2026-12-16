#pragma once

#include <QPointer>
#include <QTimer>
#include <QWidget>

class BookEditor;
class ManuscriptDoc;
class Project;
class QComboBox;
class QGraphicsOpacityEffect;
class QLabel;
class QStackedLayout;
class QToolButton;
class QVariantAnimation;
class Surface;
class VerticalEditor;

// The writing room: background, page, a toolbar that only appears when the
// pointer goes looking for it, and a quiet status line.
class EditorPane : public QWidget {
    Q_OBJECT
public:
    explicit EditorPane(QWidget *parent = nullptr);
    ~EditorPane() override;

    void setProject(Project *project);
    void openChapter(const QString &id);
    void closeChapter();
    QString chapterId() const { return m_chapterId; }
    void saveNow();
    void renameChapter(const QString &title);   // the open chapter

    void setBackground(int id);
    int background() const { return m_background; }
    void setFocusMode(bool on);

    // Session timer (pomodoro-like), minutes.
    void startSession(int minutes);
    void stopSession();
    bool sessionRunning() const { return m_sessionLeft > 0; }

    // Commands, also reachable from the menu bar.
    void toggleBold();
    void toggleItalic();
    void setKind(int kind);
    void insertSceneBreak();
    void insertRuby();
    void toggleVertical();
    void toggleJustify();
    void changeFontSize(int delta);
    void focusEditor();

#ifndef NDEBUG
    void devShowToolbar() { showToolbar(true); }
    void devHideToolbar() { showToolbar(false); }
    void devOpenAtmosphere() { emit soundPanelRequested(mapToGlobal(QPoint(width() - 40, height() - 440))); }
#endif

signals:
    void chapterRetitled(const QString &id, const QString &title);
    void focusModeRequested();
    void soundPanelRequested(const QPoint &globalPos);
    void sessionFinished();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *e) override;

private:
    void buildToolbar();
    void layoutOverlays();
    void showToolbar(bool show);
    void pointerAt(const QPoint &panePos);
    void applyStyle();
    void useSurface(bool vertical);
    void syncToolbar();
    void updateStatus();
    void editRuby(int pos);
    void scheduleSave();
    QString cursorKey() const;
    void updateProgress();
    QString progressKey() const;
    QString progressText() const;
    QString m_baseline;   // chapter text at the start of the writing day
    QString m_lastText;   // page text at the previous count, for a day that starts mid-session

    Project *m_project = nullptr;
    ManuscriptDoc *m_doc = nullptr;
    BookEditor *m_book = nullptr;
    VerticalEditor *m_vert = nullptr;
    Surface *m_surface = nullptr;
    QWidget *m_pageHost = nullptr;
    QStackedLayout *m_stack = nullptr;
    QString m_chapterId;
    QTimer m_saveTimer;
    int m_background = 1;
    bool m_focus = false;

    QWidget *m_toolbar = nullptr;
    QGraphicsOpacityEffect *m_toolbarFx = nullptr;
    QVariantAnimation *m_toolbarAnim = nullptr;
    bool m_toolbarShown = false;
    QTimer m_toolbarHide;
    QComboBox *m_fontBox = nullptr;
    QComboBox *m_sizeBox = nullptr;
    QToolButton *m_bold = nullptr;
    QToolButton *m_italic = nullptr;
    QComboBox *m_styleBox = nullptr;
    QList<QWidget *> m_optionalTools;   // hidden first when space runs out
    QToolButton *m_justify = nullptr;
    QToolButton *m_vertical = nullptr;

    QLabel *m_status = nullptr;
    QLabel *m_empty = nullptr;
    QTimer m_sessionTimer;
    int m_sessionLeft = 0;   // seconds
};
