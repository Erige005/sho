#include "ui/OutlinePane.h"

#include "model/Project.h"
#include "platform/Platform.h"
#include "ui/NotePane.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

OutlinePane::OutlinePane(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, Platform::titleBarInset(), 0, 0);
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    lay->addWidget(m_scroll);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(800);
    connect(&m_saveTimer, &QTimer::timeout, this, &OutlinePane::saveNow);
}

void OutlinePane::setProject(Project *project)
{
    saveNow();
    m_project = project;
    if (project)
        connect(project, &Project::structureChanged, this, [this] {
            if (isVisible())
                refresh();
        });
}

void OutlinePane::saveNow()
{
    m_saveTimer.stop();
    if (!m_project)
        return;
    if (m_outlineDirty && m_outline)
        m_project->writeOutline(m_outline->toPlainText());
    if (m_synopsisDirty)
        m_project->save();
    m_outlineDirty = m_synopsisDirty = false;
}

void OutlinePane::refresh()
{
    saveNow();
    const int scroll = m_scroll->verticalScrollBar()->value();
    auto *page = new QWidget;
    auto *outer = new QHBoxLayout(page);
    outer->setContentsMargins(40, 36, 40, 80);
    outer->addStretch(1);
    auto *column = new QWidget(page);
    column->setMaximumWidth(760);
    outer->addWidget(column, 8);
    outer->addStretch(1);
    auto *lay = new QVBoxLayout(column);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);

    auto caps = [column](const QString &t) {
        auto *l = new QLabel(t, column);
        l->setProperty("role", "caps");
        return l;
    };

    auto *title = new QLabel(QStringLiteral("Outline"), column);
    title->setProperty("role", "title");
    lay->addWidget(title);
    lay->addSpacing(14);
    lay->addWidget(caps(QStringLiteral("THE SHAPE OF THE STORY")));
    m_outline = new GrowingEdit(column);
    m_outline->setPlaceholderText(QStringLiteral("Premise, turning points, the ending you are writing towards…"));
    if (m_project)
        m_outline->setPlainText(m_project->readOutline());
    connect(m_outline, &QPlainTextEdit::textChanged, this, [this] {
        m_outlineDirty = true;
        m_saveTimer.start();
    });
    lay->addWidget(m_outline);
    lay->addSpacing(30);
    lay->addWidget(caps(QStringLiteral("CHAPTERS")));
    lay->addSpacing(6);

    if (m_project) {
        int n = 0;
        auto addChapter = [&](Entry &e) {
            ++n;
            auto *row = new QWidget(column);
            auto *grid = new QGridLayout(row);
            grid->setContentsMargins(0, 8, 0, 14);
            grid->setHorizontalSpacing(16);
            grid->setVerticalSpacing(2);

            auto *num = new QLabel(QString::number(n), row);
            num->setStyleSheet(QStringLiteral("font-size: 26px; font-style: italic;"));
            num->setAlignment(Qt::AlignRight | Qt::AlignTop);
            num->setFixedWidth(40);
            grid->addWidget(num, 0, 0, 2, 1);

            auto *open = new QPushButton(e.title.isEmpty() ? QStringLiteral("Untitled") : e.title, row);
            open->setProperty("flat", true);
            open->setCursor(Qt::PointingHandCursor);
            open->setStyleSheet(QStringLiteral("font-family: 'EB Garamond'; font-size: 19px; letter-spacing: 0; text-align: left; padding: 0;"));
            const QString id = e.id;
            connect(open, &QPushButton::clicked, this, [this, id] { emit chapterActivated(id); });
            grid->addWidget(open, 0, 1);

            auto *status = new QComboBox(row);
            status->addItems({"idea", "draft", "revised", "final"});
            status->setCurrentText(e.status);
            status->setFocusPolicy(Qt::NoFocus);
            connect(status, &QComboBox::currentTextChanged, this, [this, id](const QString &s) {
                if (Entry *x = m_project->find(id)) {
                    x->status = s;
                    m_project->save();
                }
            });
            grid->addWidget(status, 0, 2, Qt::AlignRight);

            auto *syn = new GrowingEdit(row);
            syn->setPlaceholderText(QStringLiteral("What happens here."));
            syn->setPlainText(e.synopsis);
            connect(syn, &QPlainTextEdit::textChanged, this, [this, id, syn] {
                if (Entry *x = m_project->find(id)) {
                    x->synopsis = syn->toPlainText();
                    m_synopsisDirty = true;
                    m_saveTimer.start();
                }
            });
            grid->addWidget(syn, 1, 1, 1, 2);
            grid->setColumnStretch(1, 1);
            lay->addWidget(row);
        };
        for (Entry &e : m_project->entries()) {
            if (e.type == Entry::Chapter) {
                addChapter(e);
                continue;
            }
            auto *part = caps(e.title.toUpper());
            part->setContentsMargins(56, 18, 0, 4);
            lay->addWidget(part);
            for (Entry &c : e.children)
                addChapter(c);
        }
    }
    lay->addStretch(1);
    m_scroll->setWidget(page);
    m_scroll->verticalScrollBar()->setValue(scroll);
    m_outlineDirty = m_synopsisDirty = false;
}
