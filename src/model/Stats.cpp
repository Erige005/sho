#include "model/Stats.h"

#include "model/DocFormat.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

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
        } else if (c.isMark() && inWord) {
            // combining accents (Vietnamese typed as base + mark) stay in the word
        } else if (c == '\'' || c == QChar(0x2019) || c == '-') {
            // apostrophes and hyphens stay inside a word
        } else {
            inWord = false;
        }
    }
    return n;
}

namespace {

// Words for Latin-script text, single characters for CJK; markup is skipped.
QStringList tokens(const QString &text)
{
    QStringList out;
    QString word;
    auto flush = [&] {
        if (!word.isEmpty())
            out << word;
        word.clear();
    };
    for (QChar c : text) {
        const bool hangul = c.unicode() >= 0xAC00 && c.unicode() <= 0xD7AF;
        if (wk::isCjk(c) && !hangul && !c.isSpace() && !c.isPunct()) {
            flush();
            out << QString(c);
        } else if (c.isLetterOrNumber() || (c.isMark() && !word.isEmpty())) {
            word += c.toLower();
        } else if ((c == '\'' || c == QChar(0x2019) || c == '-') && !word.isEmpty()) {
            word += c;
        } else {
            flush();
        }
    }
    flush();
    return out;
}

}

int Progress::newWords(const QString &before, const QString &after)
{
    const QStringList a = tokens(before), b = tokens(after);
    // Edits are local: strip what is shared at both ends first.
    int pre = 0;
    while (pre < a.size() && pre < b.size() && a[pre] == b[pre])
        ++pre;
    int suf = 0;
    while (suf < a.size() - pre && suf < b.size() - pre && a[a.size() - 1 - suf] == b[b.size() - 1 - suf])
        ++suf;
    const int n = a.size() - pre - suf, m = b.size() - pre - suf;
    if (m <= 0)
        return 0;
    if (n <= 0)
        return m;
    if (qint64(n) * m <= 4000000) {
        // New words = words of `after` outside the longest common subsequence.
        QVector<int> prev(m + 1, 0), cur(m + 1, 0);
        for (int i = 1; i <= n; ++i) {
            for (int j = 1; j <= m; ++j)
                cur[j] = a[pre + i - 1] == b[pre + j - 1] ? prev[j - 1] + 1 : qMax(prev[j], cur[j - 1]);
            std::swap(prev, cur);
        }
        return m - prev[m];
    }
    // Very large rewrites: compare word counts instead of order.
    QHash<QString, int> have;
    for (int i = pre; i < a.size() - suf; ++i)
        ++have[a[i]];
    int added = 0;
    for (int j = pre; j < b.size() - suf; ++j) {
        int &h = have[b[j]];
        if (h > 0)
            --h;
        else
            ++added;
    }
    return added;
}

QDate Stats::writingDay()
{
    return QDateTime::currentDateTime().addSecs(-6 * 3600).date();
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
    const QJsonObject parts = o.value("parts").toObject();
    m_partsDay = QDate::fromString(o.value("partsDay").toString(), Qt::ISODate);
    for (auto it = parts.begin(); it != parts.end(); ++it)
        m_parts[it.key()] = it.value().toInt();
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
    QJsonObject parts;
    for (auto it = m_parts.cbegin(); it != m_parts.cend(); ++it)
        parts[it.key()] = it.value();
    f.write(QJsonDocument(QJsonObject{{"goal", m_goal},
                                      {"days", days},
                                      {"partsDay", m_partsDay.toString(Qt::ISODate)},
                                      {"parts", parts}})
                .toJson(QJsonDocument::Compact));
    f.commit();
}

void Stats::rollOver()
{
    const QDate day = writingDay();
    if (m_partsDay == day)
        return;
    // A new writing day: yesterday's figure stays as it was.
    m_partsDay = day;
    m_parts.clear();
    QDir dir(baselineDir());
    for (const QString &d : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (d != day.toString(Qt::ISODate))
            QDir(dir.filePath(d)).removeRecursively();
    }
}

QString Stats::baselineDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/baselines";
}

QString Stats::baseline(const QString &key, const QString &current)
{
    rollOver();
    const QString dir = baselineDir() + "/" + m_partsDay.toString(Qt::ISODate);
    const QString file = dir + "/" + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex()) + ".txt";
    QFile f(file);
    if (f.open(QIODevice::ReadOnly))
        return QString::fromUtf8(f.readAll());
    QDir().mkpath(dir);
    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(current.toUtf8());
        out.commit();
    }
    return current;
}

void Stats::setProgress(const QString &key, int words)
{
    rollOver();
    if (m_parts.value(key, -1) == words)
        return;
    m_parts[key] = qMax(0, words);
    int sum = 0;
    for (int v : m_parts)
        sum += v;
    m_days[m_partsDay] = sum;
    m_saveTimer.start();
    emit changed();
}

int Stats::today() const
{
    return m_days.value(writingDay(), 0);
}

void Stats::setGoal(int g)
{
    m_goal = qMax(1, g);
    flush();
    emit changed();
}

int Stats::streak() const
{
    QDate d = writingDay();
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
