#include "model/Stats.h"

#include "model/DocFormat.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

int WordCount::count(const QString &text)
{
    int n = 0;
    bool inWord = false;
    for (QChar c : text) {
        const bool hangul = c.unicode() >= 0xAC00 && c.unicode() <= 0xD7AF;   // Korean counts by spaces
        if (wk::isCjk(c) && !hangul && !c.isSpace() && !c.isPunct()) {
            ++n;
            inWord = false;
        } else if (c.isLetterOrNumber() || c == QChar::ObjectReplacementCharacter) {
            if (!inWord)
                ++n;
            inWord = true;
        } else if (c == '\'' || c == QChar(0x2019) || c == '-') {
            // apostrophes and hyphens stay inside a word
        } else {
            inWord = false;
        }
    }
    return n;
}

Stats &Stats::instance()
{
    static Stats s;
    return s;
}

Stats::Stats()
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(4000);
    connect(&m_saveTimer, &QTimer::timeout, this, &Stats::flush);
    load();
}

QString Stats::path() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/stats.json";
}

void Stats::load()
{
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    m_goal = o.value("goal").toInt(500);
    const QJsonObject days = o.value("days").toObject();
    for (auto it = days.begin(); it != days.end(); ++it) {
        const QDate d = QDate::fromString(it.key(), Qt::ISODate);
        if (d.isValid())
            m_days[d] = it.value().toInt();
    }
}

void Stats::flush()
{
    QJsonObject days;
    for (auto it = m_days.cbegin(); it != m_days.cend(); ++it)
        days[it.key().toString(Qt::ISODate)] = it.value();
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{{"goal", m_goal}, {"days", days}}).toJson(QJsonDocument::Compact));
    f.commit();
}

void Stats::addWords(int words)
{
    if (words <= 0)
        return;
    m_days[QDate::currentDate()] += words;
    m_saveTimer.start();
    emit changed();
}

int Stats::today() const
{
    return m_days.value(QDate::currentDate(), 0);
}

void Stats::setGoal(int g)
{
    m_goal = qMax(1, g);
    flush();
    emit changed();
}

int Stats::streak() const
{
    QDate d = QDate::currentDate();
    if (on(d) < m_goal)
        d = d.addDays(-1);   // today is not over yet
    int n = 0;
    while (on(d) >= m_goal) {
        ++n;
        d = d.addDays(-1);
    }
    return n;
}

int Stats::bestStreak() const
{
    int best = 0, run = 0;
    QDate prev;
    for (auto it = m_days.cbegin(); it != m_days.cend(); ++it) {
        if (it.value() < m_goal) {
            run = 0;
            prev = QDate();
            continue;
        }
        run = (prev.isValid() && prev.addDays(1) == it.key()) ? run + 1 : 1;
        prev = it.key();
        best = qMax(best, run);
    }
    return best;
}

qint64 Stats::total() const
{
    qint64 t = 0;
    for (int v : m_days)
        t += v;
    return t;
}
