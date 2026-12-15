#pragma once

#include <QDialog>
#include <QFrame>

class Project;
class QPlainTextEdit;

// Settings for the writing room and for the open work's page.
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    PreferencesDialog(Project *project, QWidget *parent = nullptr);
};

// One-time guide for creating the two Do Not Disturb shortcuts.
class DndGuideDialog : public QDialog {
    Q_OBJECT
public:
    explicit DndGuideDialog(QWidget *parent = nullptr);
};

// Choose a format and options, then a file.
class ExportDialog : public QDialog {
    Q_OBJECT
public:
    ExportDialog(Project *project, QWidget *parent = nullptr);
};

// Asks for title, author and a folder for a new work. Returns the folder.
QString askNewWork(QWidget *parent, QString *title, QString *author);

// A slip of paper for catching an idea without leaving the page.
class CapturePopup : public QFrame {
    Q_OBJECT
public:
    explicit CapturePopup(QWidget *parent);
    void open();
protected:
    bool eventFilter(QObject *obj, QEvent *e) override;
private:
    QPlainTextEdit *m_edit;
};
