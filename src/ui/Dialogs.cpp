#include "ui/Dialogs.h"

#include "export/Exporter.h"
#include "model/Project.h"
#include "platform/Dnd.h"
#include "ui/WallPane.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QLabel *caps(const QString &t, QWidget *parent)
{
    auto *l = new QLabel(t, parent);
    l->setProperty("role", "caps");
    return l;
}

QLabel *hint(const QString &t, QWidget *parent)
{
    auto *l = new QLabel(t, parent);
    l->setProperty("role", "hint");
    l->setWordWrap(true);
    return l;
}

QCheckBox *settingBox(const QString &text, const QString &key, bool def, QWidget *parent)
{
    auto *b = new QCheckBox(text, parent);
    b->setChecked(QSettings().value(key, def).toBool());
    QObject::connect(b, &QCheckBox::toggled, parent, [key](bool on) { QSettings().setValue(key, on); });
    return b;
}

}

// ---------------------------------------------------------------- preferences

PreferencesDialog::PreferencesDialog(Project *project, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Preferences"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(34, 28, 34, 24);
    lay->setSpacing(8);

    lay->addWidget(caps(QStringLiteral("FOCUS MODE"), this));
    lay->addWidget(settingBox(QStringLiteral("Fade everything but the paragraph being written"), "focus/dim", true, this));
    lay->addWidget(settingBox(QStringLiteral("Keep the line in the middle of the screen"), "focus/typewriter", true, this));
    lay->addWidget(settingBox(QStringLiteral("Go full screen"), "focus/fullscreen", true, this));
    lay->addWidget(settingBox(QStringLiteral("Play the ambient sound"), "focus/sound", true, this));

    if (Dnd::supported()) {
        auto *row = new QHBoxLayout;
        row->addWidget(settingBox(QStringLiteral("Turn on Do Not Disturb"), "focus/dnd", false, this));
        auto *setup = new QPushButton(QStringLiteral("Set up…"), this);
        setup->setProperty("flat", true);
        connect(setup, &QPushButton::clicked, this, [this] { DndGuideDialog(this).exec(); });
        row->addWidget(setup);
        row->addStretch(1);
        lay->addLayout(row);
    }

    auto *session = new QHBoxLayout;
    session->addWidget(new QLabel(QStringLiteral("A writing session lasts"), this));
    auto *minutes = new QSpinBox(this);
    minutes->setRange(5, 180);
    minutes->setButtonSymbols(QAbstractSpinBox::NoButtons);
    minutes->setFixedWidth(48);
    minutes->setValue(QSettings().value("session/minutes", 25).toInt());
    connect(minutes, &QSpinBox::valueChanged, this, [](int v) { QSettings().setValue("session/minutes", v); });
    session->addWidget(minutes);
    session->addWidget(new QLabel(QStringLiteral("minutes"), this));
    session->addStretch(1);
    lay->addLayout(session);

    if (project) {
        lay->addSpacing(22);
        lay->addWidget(caps(QStringLiteral("THIS WORK"), this));
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(24);
        form->setVerticalSpacing(10);
        form->setLabelAlignment(Qt::AlignLeft);

        auto *title = new QLineEdit(project->title(), this);
        connect(title, &QLineEdit::editingFinished, this, [project, title] {
            if (title->text().trimmed() != project->title())
                project->setTitle(title->text().trimmed());
        });
        form->addRow(QStringLiteral("Title"), title);
        auto *author = new QLineEdit(project->author(), this);
        connect(author, &QLineEdit::editingFinished, this, [project, author] {
            if (author->text().trimmed() != project->author())
                project->setAuthor(author->text().trimmed());
        });
        form->addRow(QStringLiteral("Author"), author);

        auto number = [this, project](double value, double min, double max, double step, int decimals,
                                      const std::function<void(BookStyle &, double)> &apply) {
            auto *s = new QDoubleSpinBox(this);
            s->setRange(min, max);
            s->setSingleStep(step);
            s->setDecimals(decimals);
            s->setValue(value);
            s->setButtonSymbols(QAbstractSpinBox::NoButtons);
            s->setFixedWidth(70);
            connect(s, &QDoubleSpinBox::editingFinished, this, [project, s, apply] {
                BookStyle st = project->style();
                apply(st, s->value());
                project->setStyle(st);
            });
            return s;
        };
        const BookStyle st = project->style();
        form->addRow(QStringLiteral("Line spacing"), number(st.lineHeight, 1.1, 2.6, 0.05, 2, [](BookStyle &s, double v) { s.lineHeight = v; }));
        form->addRow(QStringLiteral("First-line indent (em)"), number(st.indent, 0, 4, 0.25, 2, [](BookStyle &s, double v) { s.indent = v; }));
        form->addRow(QStringLiteral("Space between paragraphs (em)"), number(st.paragraphSpacing, 0, 2, 0.1, 1, [](BookStyle &s, double v) { s.paragraphSpacing = v; }));
        form->addRow(QStringLiteral("Line length (px)"), number(st.pageWidth, 420, 1100, 20, 0, [](BookStyle &s, double v) { s.pageWidth = int(v); }));
        auto *cap = new QCheckBox(QStringLiteral("Enlarge the first letter of a chapter"), this);
        cap->setChecked(st.raisedCap);
        connect(cap, &QCheckBox::toggled, this, [project](bool on) {
            BookStyle s = project->style();
            s.raisedCap = on;
            project->setStyle(s);
        });
        form->addRow(QString(), cap);
        lay->addLayout(form);
    }

    lay->addSpacing(16);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    lay->addWidget(buttons);
}

// ---------------------------------------------------------------- DND guide

DndGuideDialog::DndGuideDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Do Not Disturb"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(34, 28, 34, 24);
    lay->setSpacing(10);
    lay->addWidget(caps(QStringLiteral("DO NOT DISTURB, ONCE"), this));
    lay->addWidget(hint(QStringLiteral("macOS lets apps switch Focus only through Shortcuts. Make these two once, and Wriink will run them as you enter and leave focus mode."), this));
    auto *steps = new QLabel(this);
    steps->setTextFormat(Qt::RichText);
    steps->setWordWrap(true);
    steps->setText(QStringLiteral(
        "<ol style='margin-left:-20px; line-height:150%'>"
        "<li>Open <b>Shortcuts</b> and make a new shortcut.</li>"
        "<li>Add the action <b>Set Focus</b>. Choose <b>Do Not Disturb</b>, <b>Turn On</b>, <b>Until Turned Off</b>.</li>"
        "<li>Name it exactly <b>%1</b>.</li>"
        "<li>Make a second one with <b>Set Focus → Do Not Disturb → Turn Off</b>, named <b>%2</b>.</li>"
        "</ol>")
                       .arg(Dnd::onShortcut(), Dnd::offShortcut()));
    steps->setMinimumWidth(440);
    lay->addWidget(steps);

    auto *status = hint(QString(), this);
    lay->addWidget(status);

    auto *row = new QHBoxLayout;
    auto *open = new QPushButton(QStringLiteral("Open Shortcuts"), this);
    connect(open, &QPushButton::clicked, this, [] { Dnd::openShortcutsApp(); });
    auto *check = new QPushButton(QStringLiteral("Check"), this);
    connect(check, &QPushButton::clicked, this, [status] {
        status->setText(Dnd::shortcutsInstalled() ? QStringLiteral("Both shortcuts found. Focus mode will silence notifications.")
                                                  : QStringLiteral("Not found yet. Names must match exactly."));
    });
    auto *done = new QPushButton(QStringLiteral("Done"), this);
    connect(done, &QPushButton::clicked, this, &QDialog::accept);
    row->addWidget(open);
    row->addWidget(check);
    row->addStretch(1);
    row->addWidget(done);
    lay->addLayout(row);
}

// ---------------------------------------------------------------- export

ExportDialog::ExportDialog(Project *project, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Export"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(34, 28, 34, 24);
    lay->setSpacing(8);
    lay->addWidget(caps(QStringLiteral("EXPORT"), this));
    auto *title = new QLabel(project->title(), this);
    title->setProperty("role", "title");
    lay->addWidget(title);
    lay->addSpacing(10);

    auto *group = new QButtonGroup(this);
    const QList<QPair<QString, QString>> formats = {
        {QStringLiteral("EPUB"), QStringLiteral("For e-readers and web-novel sites.")},
        {QStringLiteral("PDF"), QStringLiteral("A typeset book, ready to print or share.")},
        {QStringLiteral("Word (.docx)"), QStringLiteral("For editors, publishers and contests.")},
    };
    const int last = QSettings().value("export/format", 0).toInt();
    for (int i = 0; i < formats.size(); ++i) {
        auto *r = new QRadioButton(formats[i].first, this);
        r->setChecked(i == last);
        group->addButton(r, i);
        lay->addWidget(r);
        auto *h = hint(formats[i].second, this);
        h->setContentsMargins(24, 0, 0, 6);
        lay->addWidget(h);
    }
    lay->addSpacing(8);

    auto *form = new QFormLayout;
    auto *size = new QComboBox(this);
    size->addItem(QStringLiteral("A5 — paperback"), "A5");
    size->addItem(QStringLiteral("6 × 9 in — trade"), "6x9");
    size->addItem(QStringLiteral("A4 — manuscript"), "A4");
    size->setCurrentIndex(size->findData(QSettings().value("export/page", "A5")));
    form->addRow(QStringLiteral("Page"), size);
    auto *titlePage = new QCheckBox(QStringLiteral("Begin with a title page"), this);
    titlePage->setChecked(QSettings().value("export/titlePage", true).toBool());
    form->addRow(QString(), titlePage);
    lay->addLayout(form);
    auto syncSize = [group, size] { size->setEnabled(group->checkedId() != 0); };
    connect(group, &QButtonGroup::idClicked, this, syncSize);
    syncSize();

    lay->addSpacing(14);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto *go = buttons->addButton(QStringLiteral("Export…"), QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(go, &QPushButton::clicked, this, [this, project, group, size, titlePage] {
        const int fmt = group->checkedId();
        const QString ext = fmt == 0 ? "epub" : fmt == 1 ? "pdf" : "docx";
        QSettings s;
        s.setValue("export/format", fmt);
        s.setValue("export/page", size->currentData());
        s.setValue("export/titlePage", titlePage->isChecked());

        QString base = project->title().isEmpty() ? QStringLiteral("Untitled") : project->title();
        base.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), "-");
        const QString dir = s.value("export/dir", QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).toString();
        const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export"), dir + "/" + base + "." + ext,
                                                          QStringLiteral("%1 (*.%2)").arg(ext.toUpper(), ext));
        if (path.isEmpty())
            return;
        s.setValue("export/dir", QFileInfo(path).absolutePath());

        Exporter::Options opt;
        opt.titlePage = titlePage->isChecked();
        opt.pageSize = size->currentData().toString();
        QString error;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool ok = fmt == 0 ? Exporter::epub(*project, path, opt, &error)
                      : fmt == 1 ? Exporter::pdf(*project, path, opt, &error)
                                 : Exporter::docx(*project, path, opt, &error);
        QApplication::restoreOverrideCursor();
        if (!ok) {
            QMessageBox::warning(this, QStringLiteral("Export"), QStringLiteral("Export failed. %1").arg(error));
            return;
        }
        QMessageBox box(this);
        box.setText(QStringLiteral("Exported."));
        box.setInformativeText(QDir::toNativeSeparators(path));
        QPushButton *show = box.addButton(QStringLiteral("Show in folder"), QMessageBox::ActionRole);
        box.addButton(QMessageBox::Ok);
        box.exec();
        if (box.clickedButton() == show)
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        accept();
    });
    lay->addWidget(buttons);
}

// ---------------------------------------------------------------- new work

QString askNewWork(QWidget *parent, QString *titleOut, QString *authorOut)
{
    QDialog d(parent);
    d.setWindowTitle(QStringLiteral("New work"));
    auto *lay = new QVBoxLayout(&d);
    lay->setContentsMargins(34, 28, 34, 24);
    lay->setSpacing(10);
    lay->addWidget(caps(QStringLiteral("A NEW WORK"), &d));
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(20);
    auto *title = new QLineEdit(&d);
    title->setPlaceholderText(QStringLiteral("Working title"));
    title->setMinimumWidth(320);
    auto *author = new QLineEdit(QSettings().value("author").toString(), &d);
    author->setPlaceholderText(QStringLiteral("Your name or pen name"));
    form->addRow(QStringLiteral("Title"), title);
    form->addRow(QStringLiteral("Author"), author);
    QString location = QSettings().value("newWorkDir", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Wriink").toString();
    auto *where = new QPushButton(QDir::toNativeSeparators(location).replace(QDir::homePath(), "~"), &d);
    where->setProperty("flat", true);
    QObject::connect(where, &QPushButton::clicked, &d, [&] {
        const QString dir = QFileDialog::getExistingDirectory(&d, QStringLiteral("Where should it live?"), location);
        if (!dir.isEmpty()) {
            location = dir;
            where->setText(QDir::toNativeSeparators(dir).replace(QDir::homePath(), "~"));
        }
    });
    form->addRow(QStringLiteral("Folder"), where);
    lay->addLayout(form);
    lay->addWidget(hint(QStringLiteral("The work is a folder of plain Markdown files, readable by any editor and friendly to git."), &d));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &d);
    buttons->addButton(QStringLiteral("Begin"), QDialogButtonBox::AcceptRole);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    lay->addWidget(buttons);
    title->setFocus();
    if (d.exec() != QDialog::Accepted)
        return {};
    QString t = title->text().trimmed();
    if (t.isEmpty())
        t = QStringLiteral("Untitled");
    QString folder = t;
    folder.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), "-");
    QString path = QDir(location).filePath(folder);
    for (int i = 2; QFileInfo::exists(path + "/wriink.json"); ++i)
        path = QDir(location).filePath(QStringLiteral("%1 %2").arg(folder).arg(i));
    QSettings().setValue("newWorkDir", location);
    QSettings().setValue("author", author->text().trimmed());
    *titleOut = t;
    *authorOut = author->text().trimmed();
    return path;
}

// ---------------------------------------------------------------- capture

CapturePopup::CapturePopup(QWidget *parent)
    : QFrame(parent, Qt::Popup)
{
    setObjectName("Popup");
    setAttribute(Qt::WA_StyledBackground);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(22, 18, 22, 16);
    lay->setSpacing(8);
    lay->addWidget(caps(QStringLiteral("AN IDEA"), this));
    m_edit = new QPlainTextEdit(this);
    m_edit->setProperty("role", "field");
    m_edit->setPlaceholderText(QStringLiteral("Catch it before it goes…"));
    m_edit->setFixedSize(380, 110);
    m_edit->installEventFilter(this);
    lay->addWidget(m_edit);
    lay->addWidget(caps(QStringLiteral("↩ PIN TO THE WALL    ⇧↩ NEW LINE    ESC LET IT GO"), this));
}

void CapturePopup::open()
{
    m_edit->clear();
    adjustSize();
    const QWidget *w = parentWidget()->window();
    move(w->mapToGlobal(QPoint((w->width() - width()) / 2, w->height() / 5)));
    show();
    m_edit->setFocus();
}

bool CapturePopup::eventFilter(QObject *obj, QEvent *e)
{
    if (obj == m_edit && e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && !(ke->modifiers() & Qt::ShiftModifier)) {
            const QString text = m_edit->toPlainText().trimmed();
            if (!text.isEmpty())
                WallStore::instance().add(text);
            hide();
            return true;
        }
        if (ke->key() == Qt::Key_Escape) {
            hide();
            return true;
        }
    }
    return QFrame::eventFilter(obj, e);
}
