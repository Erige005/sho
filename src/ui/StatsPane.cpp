#include "ui/StatsPane.h"

#include "core/Theme.h"
#include "model/Project.h"
#include "model/Stats.h"
#include "platform/Platform.h"

#include <QDate>
#include <QGridLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QSpinBox>
#include <QToolTip>
#include <QVBoxLayout>

namespace {
constexpr int kWeeks = 30;
constexpr int kCell = 13;
constexpr int kGap = 3;

QDate gridStart()
{
    const QDate today = QDate::currentDate();
    // Columns are weeks starting on Monday; the last column holds today.
    return today.addDays(-(today.dayOfWeek() - 1) - (kWeeks - 1) * 7);
}
}

Heatmap::Heatmap(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setMinimumSize(sizeHint());
}

QSize Heatmap::sizeHint() const
{
    return QSize(28 + kWeeks * (kCell + kGap), 20 + 7 * (kCell + kGap));
}

QRect Heatmap::cellRect(int week, int day) const
{
    return QRect(28 + week * (kCell + kGap), 20 + day * (kCell + kGap), kCell, kCell);
}

void Heatmap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Palette &pal = Theme::pal();
    const Stats &st = Stats::instance();
    const QDate start = gridStart();
    const QDate today = QDate::currentDate();
    const int goal = qMax(1, st.goal());

    QFont f(Theme::uiMono());
    f.setPixelSize(9);
    p.setFont(f);
    p.setPen(pal.muted);
    const char *days[] = {"M", "", "W", "", "F", "", ""};
    for (int d = 0; d < 7; ++d)
        p.drawText(QRect(0, cellRect(0, d).top(), 20, kCell), Qt::AlignVCenter, QLatin1String(days[d]));

    int lastMonth = -1, lastLabel = -10;
    for (int w = 0; w < kWeeks; ++w) {
        const QDate first = start.addDays(w * 7);
        if (first.month() != lastMonth && w - lastLabel >= 3) {
            lastMonth = first.month();
            lastLabel = w;
            p.setPen(pal.muted);
            p.drawText(QPoint(cellRect(w, 0).left(), 10), QLocale(QLocale::English).monthName(first.month(), QLocale::ShortFormat).toUpper());
        }
        for (int d = 0; d < 7; ++d) {
            const QDate day = start.addDays(w * 7 + d);
            const QRect r = cellRect(w, d);
            if (day > today)
                continue;
            const int words = st.on(day);
            if (words <= 0) {
                p.setPen(QPen(pal.rule, 1));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(0, 0, -1, -1));
                continue;
            }
            const double t = qMin(1.0, double(words) / goal);
            QColor c = pal.ink;
            c.setAlphaF(0.18 + 0.82 * t);
            p.fillRect(r, c);
            if (words >= goal) {
                // A tiny notch marks days that met the goal.
                p.fillRect(QRect(r.right() - 3, r.top(), 4, 4), pal.bg);
            }
        }
    }
}

bool Heatmap::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const QDate start = gridStart();
        for (int w = 0; w < kWeeks; ++w) {
            for (int d = 0; d < 7; ++d) {
                if (cellRect(w, d).contains(he->pos())) {
                    const QDate day = start.addDays(w * 7 + d);
                    QToolTip::showText(he->globalPos(), QStringLiteral("%1 · %2 words").arg(
                        QLocale(QLocale::English).toString(day, "d MMM yyyy"),
                        QLocale().toString(Stats::instance().on(day))));
                    return true;
                }
            }
        }
        QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}

StatsPane::StatsPane(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(40, Platform::titleBarInset() + 36, 40, 40);
    outer->addStretch(1);
    auto *col = new QWidget(this);
    col->setMaximumWidth(760);
    outer->addWidget(col, 8);
    outer->addStretch(1);
    auto *lay = new QVBoxLayout(col);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("Statistics"), col);
    title->setProperty("role", "title");
    lay->addWidget(title);
    lay->addSpacing(24);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(48);
    grid->setVerticalSpacing(2);
    auto figure = [&](int column, const QString &caption) {
        auto *cap = new QLabel(caption, col);
        cap->setProperty("role", "caps");
        auto *num = new QLabel(col);
        num->setStyleSheet(QStringLiteral("font-size: 44px;"));
        grid->addWidget(num, 0, column);
        grid->addWidget(cap, 1, column);
        return num;
    };
    m_today = figure(0, QStringLiteral("WORDS TODAY"));
    m_streak = figure(1, QStringLiteral("DAY STREAK"));
    m_best = figure(2, QStringLiteral("LONGEST STREAK"));
    m_total = figure(3, QStringLiteral("WORDS IN ALL"));
    grid->setColumnStretch(4, 1);
    lay->addLayout(grid);
    lay->addSpacing(30);

    auto *goalRow = new QHBoxLayout;
    auto *goalCap = new QLabel(QStringLiteral("DAILY GOAL"), col);
    goalCap->setProperty("role", "caps");
    m_goal = new QSpinBox(col);
    m_goal->setRange(50, 20000);
    m_goal->setSingleStep(50);
    m_goal->setFixedWidth(90);
    m_goal->setButtonSymbols(QAbstractSpinBox::NoButtons);
    connect(m_goal, &QSpinBox::editingFinished, this, [this] {
        Stats::instance().setGoal(m_goal->value());
        refresh();
    });
    goalRow->addWidget(goalCap);
    goalRow->addSpacing(14);
    goalRow->addWidget(m_goal);
    auto *goalUnit = new QLabel(QStringLiteral("words a day"), col);
    goalUnit->setProperty("role", "hint");
    goalRow->addWidget(goalUnit);
    goalRow->addStretch(1);
    lay->addLayout(goalRow);
    lay->addSpacing(28);

    auto *heatCap = new QLabel(QStringLiteral("THE LAST THIRTY WEEKS"), col);
    heatCap->setProperty("role", "caps");
    lay->addWidget(heatCap);
    lay->addSpacing(8);
    m_heat = new Heatmap(col);
    lay->addWidget(m_heat);
    lay->addSpacing(30);

    m_work = new QLabel(col);
    m_work->setProperty("role", "hint");
    m_work->setWordWrap(true);
    lay->addWidget(m_work);
    lay->addStretch(1);

    connect(&Stats::instance(), &Stats::changed, this, [this] {
        if (isVisible())
            refresh();
    });
}

void StatsPane::setProject(Project *project)
{
    m_project = project;
}

void StatsPane::refresh()
{
    const Stats &st = Stats::instance();
    const QLocale loc;
    m_today->setText(loc.toString(st.today()));
    m_streak->setText(loc.toString(st.streak()));
    m_best->setText(loc.toString(st.bestStreak()));
    m_total->setText(loc.toString(st.total()));
    m_goal->setValue(st.goal());
    m_heat->update();

    if (m_project) {
        int words = 0, chapters = 0;
        for (const Entry *e : m_project->chaptersInOrder()) {
            words += WordCount::count(m_project->readChapter(e->id));
            ++chapters;
        }
        m_work->setText(QStringLiteral("“%1” holds %2 words across %3 chapters.")
                            .arg(m_project->title(), loc.toString(words), loc.toString(chapters)));
    } else {
        m_work->clear();
    }
}
