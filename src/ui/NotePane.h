#pragma once

#include <QHash>
#include <QPlainTextEdit>
#include <QTimer>
#include <QWidget>

class Project;
class QLabel;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

// A plain text field that grows with its content instead of scrolling.
class GrowingEdit : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit GrowingEdit(QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void resizeEvent(QResizeEvent *e) override;
private:
    void fit();
};

// Character or world card: short facts at the top, longer prose below.
class NotePane : public QWidget {
    Q_OBJECT
public:
    explicit NotePane(QWidget *parent = nullptr);

    void setProject(Project *project);
    void openNote(const QString &id);
    void closeNote();
    QString noteId() const { return m_id; }
    void saveNow();

private:
    void build();
    void scheduleSave();

    Project *m_project = nullptr;
    QString m_id;
    QString m_kind;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_card = nullptr;
    QVBoxLayout *m_cardLayout = nullptr;
    QHash<QString, QLineEdit *> m_lines;
    QHash<QString, GrowingEdit *> m_texts;
    QTimer m_saveTimer;
    bool m_loading = false;
};
