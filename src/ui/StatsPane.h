#pragma once

#include <QWidget>

class Project;
class QLabel;
class QSpinBox;

// Calendar of words written: one square per day, darker for more.
class Heatmap : public QWidget {
    Q_OBJECT
public:
    explicit Heatmap(QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override;
private:
    QRect cellRect(int week, int day) const;
};

class StatsPane : public QWidget {
    Q_OBJECT
public:
    explicit StatsPane(QWidget *parent = nullptr);
    void setProject(Project *project);
    void refresh();

private:
    Project *m_project = nullptr;
    QLabel *m_today = nullptr;
    QLabel *m_streak = nullptr;
    QLabel *m_best = nullptr;
    QLabel *m_total = nullptr;
    QLabel *m_work = nullptr;
    QSpinBox *m_goal = nullptr;
    Heatmap *m_heat = nullptr;
};
