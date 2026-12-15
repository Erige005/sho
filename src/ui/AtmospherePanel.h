#pragma once

#include <QFrame>

class QPushButton;

// Popup for everything around the words: sound, background, paper.
class AtmospherePanel : public QFrame {
    Q_OBJECT
public:
    explicit AtmospherePanel(int background, QWidget *parent = nullptr);
    void popup(const QPoint &globalPos);

signals:
    void backgroundChosen(int id);

private:
    QPushButton *m_play = nullptr;
};
