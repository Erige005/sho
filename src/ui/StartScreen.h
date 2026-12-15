#pragma once

#include <QWidget>

class QVBoxLayout;

// First thing on launch: begin a work, open one, or return to a recent one.
class StartScreen : public QWidget {
    Q_OBJECT
public:
    explicit StartScreen(QWidget *parent = nullptr);
    void refresh();

    static QStringList recent();
    static void remember(const QString &dir);
    static void forget(const QString &dir);

signals:
    void openRequested(const QString &dir);
    void newRequested();
    void browseRequested();

private:
    QVBoxLayout *m_recent = nullptr;
};
