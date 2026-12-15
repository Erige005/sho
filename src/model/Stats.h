#pragma once

#include <QDate>
#include <QMap>
#include <QObject>
#include <QTimer>

namespace WordCount {
// Latin-script words count once each; every CJK character counts as one,
// the way Japanese and Chinese manuscripts are measured.
int count(const QString &text);
}

// Words written per day across every work. Only additions count, so
// rewriting a paragraph does not punish the day's total.
class Stats : public QObject {
    Q_OBJECT
public:
    static Stats &instance();

    void addWords(int words);
    int today() const;
    int on(const QDate &d) const { return m_days.value(d, 0); }
    int goal() const { return m_goal; }
    void setGoal(int g);
    int streak() const;       // consecutive days meeting the goal, ending today or yesterday
    int bestStreak() const;
    qint64 total() const;
    const QMap<QDate, int> &days() const { return m_days; }

    void flush();

signals:
    void changed();

private:
    Stats();
    void load();
    QString path() const;

    QMap<QDate, int> m_days;
    int m_goal = 500;
    QTimer m_saveTimer;
};
