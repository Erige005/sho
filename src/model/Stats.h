#pragma once

#include <QDate>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVector>

namespace WordCount {
// Latin-script words count once each; every CJK character counts as one,
// the way Japanese and Chinese manuscripts are measured.
int count(const QString &text);
}

namespace Progress {
struct Token {
    QString word;
    int start = 0;
    int end = 0;   // exclusive
};
// Words for Latin-script text, single characters for CJK; markup is skipped.
QVector<Token> tokenize(const QString &text);
// Indices of `after` that fall outside a longest common subsequence with `before`.
QVector<int> unmatched(const QStringList &before, const QStringList &after);
// Words (CJK: characters) present in `after` that `before` does not have.
int newWords(const QString &before, const QString &after);
}

// Words written per writing day across every work. A day runs from 6 am to
// 6 am. It counts what was written that day and is still there; cutting
// older text does not lower it, and once the day is over it stays fixed.
class Stats : public QObject {
    Q_OBJECT
public:
    static Stats &instance();
    static QDate writingDay();   // the date of (now - 6 h)

    // Text of a chapter as it stood when the writing day began; recorded the
    // first time it is asked for in that day.
    QString baseline(const QString &key, const QString &current);
    // Today's new words for one chapter (keys are per project and chapter).
    void setProgress(const QString &key, int words);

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

    void rollOver();
    QString baselineDir() const;

    QMap<QDate, int> m_days;
    QDate m_partsDay;                 // writing day the parts below belong to
    QMap<QString, int> m_parts;       // chapter key -> new words today
    int m_goal = 500;
    QTimer m_saveTimer;
};
