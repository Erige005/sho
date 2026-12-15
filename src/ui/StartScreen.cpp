#include "ui/StartScreen.h"

#include "core/Theme.h"
#include "model/Project.h"

#include <QDir>
#include <QFontMetrics>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

QStringList StartScreen::recent()
{
    QStringList out;
    for (const QString &d : QSettings().value("recent").toStringList()) {
        if (Project::isWork(d))
            out << d;
    }
    return out;
}

void StartScreen::remember(const QString &dir)
{
    QStringList list = QSettings().value("recent").toStringList();
    list.removeAll(dir);
    list.prepend(dir);
    while (list.size() > 8)
        list.removeLast();
    QSettings().setValue("recent", list);
}

void StartScreen::forget(const QString &dir)
{
    QStringList list = QSettings().value("recent").toStringList();
    list.removeAll(dir);
    QSettings().setValue("recent", list);
}

StartScreen::StartScreen(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("StartScreen");
    setAttribute(Qt::WA_StyledBackground);

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(60, 60, 60, 60);
    outer->addStretch(2);

    auto *left = new QVBoxLayout;
    left->setSpacing(0);
    left->addStretch(3);
    auto *mark = new QLabel(QStringLiteral("Sho"), this);
    mark->setStyleSheet(QStringLiteral("font-size: 76px; font-style: italic;"));
    left->addWidget(mark);
    auto *tag = new QLabel(QStringLiteral("A QUIET ROOM FOR WRITING"), this);
    tag->setProperty("role", "caps");
    left->addWidget(tag);
    left->addSpacing(40);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    auto *newBtn = new QPushButton(QStringLiteral("Begin a new work"), this);
    connect(newBtn, &QPushButton::clicked, this, &StartScreen::newRequested);
    auto *openBtn = new QPushButton(QStringLiteral("Open…"), this);
    connect(openBtn, &QPushButton::clicked, this, &StartScreen::browseRequested);
    buttons->addWidget(newBtn);
    buttons->addWidget(openBtn);
    buttons->addStretch(1);
    left->addLayout(buttons);
    left->addStretch(4);
    outer->addLayout(left, 5);

    outer->addSpacing(80);
    auto *rule = new QWidget(this);
    rule->setObjectName("Rule");
    rule->setFixedWidth(1);
    outer->addWidget(rule);
    outer->addSpacing(50);

    auto *right = new QVBoxLayout;
    right->addStretch(3);
    auto *recentCap = new QLabel(QStringLiteral("RECENT"), this);
    recentCap->setProperty("role", "caps");
    right->addWidget(recentCap);
    right->addSpacing(10);
    m_recent = new QVBoxLayout;
    m_recent->setSpacing(10);
    right->addLayout(m_recent);
    right->addStretch(4);
    outer->addLayout(right, 4);
    outer->addStretch(2);

    refresh();
}

void StartScreen::refresh()
{
    while (QLayoutItem *it = m_recent->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    const QStringList dirs = recent();
    if (dirs.isEmpty()) {
        auto *none = new QLabel(QStringLiteral("Nothing yet. Every book starts empty."), this);
        none->setProperty("role", "hint");
        m_recent->addWidget(none);
        return;
    }
    for (const QString &d : dirs) {
        QFile f(QFileInfo::exists(d + "/sho.json") ? d + "/sho.json" : d + "/wriink.json");
        QString title = QFileInfo(d).fileName();
        if (f.open(QIODevice::ReadOnly)) {
            const QString t = QJsonDocument::fromJson(f.readAll()).object().value("title").toString();
            if (!t.isEmpty())
                title = t;
        }
        auto *b = new QPushButton(this);
        b->setProperty("flat", true);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(QDir::toNativeSeparators(d));
        b->setText(title);
        b->setStyleSheet(QStringLiteral("font-family: '%1'; font-size: 22px; letter-spacing: 0; text-align: left; padding: 0;").arg(Theme::uiSerif()));
        connect(b, &QPushButton::clicked, this, [this, d] { emit openRequested(d); });
        m_recent->addWidget(b);
        const QString full = QDir::toNativeSeparators(QDir(d).absolutePath()).replace(QDir::homePath(), "~");
        auto *path = new QLabel(this);
        path->setProperty("role", "caps");
        path->setToolTip(full);
        path->setText(QFontMetrics(path->font()).elidedText(full, Qt::ElideMiddle, 300));
        m_recent->addWidget(path);
        m_recent->addSpacing(6);
    }
}
