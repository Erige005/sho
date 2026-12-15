#include "ui/NotePane.h"

#include "model/Project.h"
#include "platform/Platform.h"

#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextDocument>
#include <QVBoxLayout>

GrowingEdit::GrowingEdit(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setProperty("role", "field");
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setTabChangesFocus(true);
    document()->setDocumentMargin(2);
    connect(document(), &QTextDocument::contentsChanged, this, &GrowingEdit::fit);
    fit();
}

QSize GrowingEdit::sizeHint() const
{
    return QSize(400, height());
}

void GrowingEdit::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    fit();
}

void GrowingEdit::fit()
{
    const int lines = qMax(2, int(document()->size().height()));
    const int h = lines * fontMetrics().lineSpacing() + 14;
    if (h != height())
        setFixedHeight(h);
}

NotePane::NotePane(QWidget *parent)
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
    connect(&m_saveTimer, &QTimer::timeout, this, &NotePane::saveNow);
}

void NotePane::setProject(Project *project)
{
    saveNow();
    m_project = project;
    m_id.clear();
}

void NotePane::closeNote()
{
    saveNow();
    m_id.clear();
}

void NotePane::openNote(const QString &id)
{
    if (!m_project)
        return;
    saveNow();
    m_id = id;
    m_kind.clear();
    for (const NoteInfo &n : m_project->notes()) {
        if (n.id == id)
            m_kind = n.kind;
    }
    build();

    m_loading = true;
    const NoteData d = m_project->readNote(id);
    for (auto it = m_lines.begin(); it != m_lines.end(); ++it)
        it.value()->setText(d.value(it.key()));
    for (auto it = m_texts.begin(); it != m_texts.end(); ++it)
        it.value()->setPlainText(d.value(it.key()));
    m_loading = false;
    m_scroll->verticalScrollBar()->setValue(0);
    if (QLineEdit *name = m_lines.value("name"); name && name->text().isEmpty())
        name->setFocus();
}

void NotePane::build()
{
    m_lines.clear();
    m_texts.clear();
    m_card = new QWidget;
    auto *outer = new QHBoxLayout(m_card);
    outer->setContentsMargins(40, 36, 40, 80);
    outer->addStretch(1);
    auto *column = new QWidget(m_card);
    column->setMaximumWidth(640);
    column->setMinimumWidth(320);
    outer->addWidget(column, 6);
    outer->addStretch(1);

    m_cardLayout = new QVBoxLayout(column);
    m_cardLayout->setContentsMargins(0, 0, 0, 0);
    m_cardLayout->setSpacing(6);

    auto *kind = new QLabel(m_kind == "world" ? QStringLiteral("WORLD") : QStringLiteral("CHARACTER"), column);
    kind->setProperty("role", "caps");
    m_cardLayout->addWidget(kind);

    const auto tpl = Project::noteTemplate(m_kind);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(28);
    grid->setVerticalSpacing(4);
    int shortIdx = 0;
    for (const NoteField &f : tpl) {
        if (f.multiline)
            continue;
        auto *edit = new QLineEdit(column);
        if (f.key == "name") {
            edit->setPlaceholderText(QStringLiteral("Name"));
            edit->setStyleSheet(QStringLiteral("font-size: 34px; font-style: italic; border-bottom: none; padding: 2px 0 10px 0;"));
            m_cardLayout->addWidget(edit);
            m_cardLayout->addSpacing(8);
        } else {
            auto *label = new QLabel(f.label.toUpper(), column);
            label->setProperty("role", "caps");
            const int row = (shortIdx / 2) * 2, col = shortIdx % 2;
            grid->addWidget(label, row, col);
            grid->addWidget(edit, row + 1, col);
            ++shortIdx;
        }
        m_lines.insert(f.key, edit);
        connect(edit, &QLineEdit::textEdited, this, &NotePane::scheduleSave);
    }
    m_cardLayout->addLayout(grid);
    m_cardLayout->addSpacing(18);

    for (const NoteField &f : tpl) {
        if (!f.multiline)
            continue;
        auto *label = new QLabel(f.label.toUpper(), column);
        label->setProperty("role", "caps");
        m_cardLayout->addSpacing(10);
        m_cardLayout->addWidget(label);
        auto *edit = new GrowingEdit(column);
        m_cardLayout->addWidget(edit);
        m_texts.insert(f.key, edit);
        connect(edit, &QPlainTextEdit::textChanged, this, &NotePane::scheduleSave);
    }
    m_cardLayout->addStretch(1);
    m_scroll->setWidget(m_card);   // deletes the previous card
}

void NotePane::scheduleSave()
{
    if (!m_loading)
        m_saveTimer.start();
}

void NotePane::saveNow()
{
    m_saveTimer.stop();
    if (!m_project || m_id.isEmpty() || m_lines.isEmpty())
        return;
    NoteData d;
    d.kind = m_kind;
    for (const NoteField &f : Project::noteTemplate(m_kind)) {
        if (f.multiline)
            d.setValue(f.key, m_texts.value(f.key) ? m_texts.value(f.key)->toPlainText() : QString());
        else
            d.setValue(f.key, m_lines.value(f.key) ? m_lines.value(f.key)->text() : QString());
    }
    m_project->writeNote(m_id, d);
}
