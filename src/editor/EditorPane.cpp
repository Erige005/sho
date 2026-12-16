#include "editor/EditorPane.h"

#include "audio/Ambience.h"
#include "core/Fonts.h"
#include "core/Theme.h"
#include "editor/BookEditor.h"
#include "editor/ManuscriptDoc.h"
#include "editor/VerticalEditor.h"
#include "model/DocFormat.h"
#include "model/Markdown.h"
#include "model/Project.h"
#include "model/Stats.h"
#include "platform/Platform.h"
#include "ui/Backgrounds.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStackedLayout>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextDocument>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace {

constexpr int kToolbarHeight = 46;

QToolButton *textButton(const QString &text, const QString &tip, QWidget *parent, bool checkable = false)
{
    auto *b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setProperty("flat", true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QWidget *separator(QWidget *parent)
{
    auto *s = new QWidget(parent);
    s->setObjectName("Rule");
    s->setFixedSize(1, 16);
    return s;
}

// Asks for a ruby reading. Returns false on cancel.
bool askRuby(QWidget *parent, QString &base, QString &ruby)
{
    QDialog d(parent, Qt::Sheet);
    d.setWindowTitle(QStringLiteral("Ruby"));
    auto *lay = new QVBoxLayout(&d);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(14);
    auto *caps = new QLabel(QStringLiteral("RUBY  ·  FURIGANA"), &d);
    caps->setProperty("role", "caps");
    lay->addWidget(caps);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    form->setHorizontalSpacing(18);
    auto *baseEdit = new QLineEdit(base, &d);
    baseEdit->setPlaceholderText(QStringLiteral("漢字"));
    auto *rubyEdit = new QLineEdit(ruby, &d);
    rubyEdit->setPlaceholderText(QStringLiteral("かんじ"));
    rubyEdit->setMinimumWidth(240);
    form->addRow(QStringLiteral("Text"), baseEdit);
    form->addRow(QStringLiteral("Reading"), rubyEdit);
    lay->addLayout(form);
    auto *hint = new QLabel(QStringLiteral("Leave the reading empty to remove it."), &d);
    hint->setProperty("role", "hint");
    lay->addWidget(hint);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Apply"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    lay->addWidget(buttons);
    (base.isEmpty() ? baseEdit : rubyEdit)->setFocus();
    if (d.exec() != QDialog::Accepted)
        return false;
    base = baseEdit->text().trimmed();
    ruby = rubyEdit->text().trimmed();
    return !base.isEmpty();
}

}

EditorPane::EditorPane(QWidget *parent)
    : QWidget(parent)
    , m_doc(new ManuscriptDoc(this))
{
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);

    m_pageHost = new QWidget(this);
    m_stack = new QStackedLayout(m_pageHost);
    m_stack->setContentsMargins(0, 0, 0, 0);

    m_book = new BookEditor(m_pageHost);
    m_book->setManuscript(m_doc);
    m_vert = new VerticalEditor(m_pageHost);
    m_vert->setManuscript(m_doc);
    m_stack->addWidget(m_book);
    m_stack->addWidget(m_vert);
    m_surface = m_book;

    for (QWidget *w : {static_cast<QWidget *>(m_book->viewport()), static_cast<QWidget *>(m_vert->viewport())}) {
        w->setMouseTracking(true);
        w->installEventFilter(this);
    }
    m_book->installEventFilter(this);
    m_vert->installEventFilter(this);

    connect(m_book, &QTextEdit::cursorPositionChanged, this, &EditorPane::syncToolbar);
    connect(m_book, &QTextEdit::currentCharFormatChanged, this, &EditorPane::syncToolbar);
    connect(m_vert, &VerticalEditor::cursorPositionChanged, this, &EditorPane::syncToolbar);
    connect(m_book, &BookEditor::rubyEditRequested, this, &EditorPane::editRuby);
    connect(m_book, &BookEditor::preeditChanged, this, &EditorPane::updateStatus);
    connect(m_vert, &VerticalEditor::preeditChanged, this, &EditorPane::updateStatus);
    connect(m_vert, &VerticalEditor::rubyEditRequested, this, &EditorPane::editRuby);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1200);
    connect(&m_saveTimer, &QTimer::timeout, this, &EditorPane::saveNow);
    connect(m_doc, &ManuscriptDoc::edited, this, &EditorPane::scheduleSave);
    connect(m_doc, &ManuscriptDoc::wordsChanged, this, [this](int, int delta) {
        if (delta != 0)
            updateProgress();
        updateStatus();
    });
    connect(&Stats::instance(), &Stats::changed, this, &EditorPane::updateStatus);

    m_status = new QLabel(this);
    m_status->setObjectName("Status");
    m_status->setProperty("role", "caps");
    m_status->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_empty = new QLabel(QStringLiteral("Choose a chapter on the left, or begin a new one."), this);
    m_empty->setProperty("role", "hint");
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet(QStringLiteral("font-size: 20px;"));

    m_sessionTimer.setInterval(1000);
    connect(&m_sessionTimer, &QTimer::timeout, this, [this] {
        if (--m_sessionLeft <= 0) {
            m_sessionLeft = 0;
            m_sessionTimer.stop();
            Ambience::instance().chime();
            emit sessionFinished();
        }
        updateStatus();
    });

    buildToolbar();


    m_toolbarHide.setSingleShot(true);
    m_toolbarHide.setInterval(900);
    connect(&m_toolbarHide, &QTimer::timeout, this, [this] { showToolbar(false); });

    connect(&Theme::instance(), &Theme::changed, this, [this] {
        update();
        m_book->viewport()->update();
        m_vert->viewport()->update();
    });

    m_background = QSettings().value("look/background", int(Backgrounds::Grain)).toInt();
    m_pageHost->hide();
    updateStatus();
}

EditorPane::~EditorPane()
{
    saveNow();
}

// ---------------------------------------------------------------- toolbar

void EditorPane::buildToolbar()
{
    m_toolbar = new QWidget(this);
    m_toolbar->setObjectName("Toolbar");
    m_toolbar->setAttribute(Qt::WA_StyledBackground);
    m_toolbar->installEventFilter(this);
    m_toolbarFx = new QGraphicsOpacityEffect(m_toolbar);
    m_toolbarFx->setOpacity(0);
    m_toolbar->setGraphicsEffect(m_toolbarFx);
    m_toolbar->hide();

    m_toolbarAnim = new QVariantAnimation(this);
    m_toolbarAnim->setDuration(160);
    connect(m_toolbarAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_toolbarFx->setOpacity(v.toReal());
    });
    connect(m_toolbarAnim, &QVariantAnimation::finished, this, [this] {
        if (!m_toolbarShown)
            m_toolbar->hide();
    });

    auto *row = new QHBoxLayout(m_toolbar);
    row->setContentsMargins(20, 0, 20, 0);
    row->setSpacing(6);

    m_fontBox = new QComboBox(m_toolbar);
    m_fontBox->setFocusPolicy(Qt::NoFocus);
    m_fontBox->addItems(Fonts::allFamilies());
    m_fontBox->setMaxVisibleItems(18);
    // Size by a typical name, not by the longest family installed.
    m_fontBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_fontBox->setMinimumContentsLength(14);
    m_fontBox->setToolTip(QStringLiteral("Typeface"));
    connect(m_fontBox, &QComboBox::textActivated, this, [this](const QString &family) {
        if (!m_project)
            return;
        BookStyle s = m_project->style();
        (s.vertical ? s.verticalFontFamily : s.fontFamily) = family;
        m_project->setStyle(s);
        focusEditor();
    });
    row->addWidget(m_fontBox);

    m_sizeBox = new QComboBox(m_toolbar);
    m_sizeBox->setFocusPolicy(Qt::NoFocus);
    for (int s : {13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 24, 26, 28, 32, 36})
        m_sizeBox->addItem(QString::number(s));
    m_sizeBox->setToolTip(QStringLiteral("Size"));
    connect(m_sizeBox, &QComboBox::textActivated, this, [this](const QString &t) {
        if (!m_project)
            return;
        BookStyle s = m_project->style();
        s.fontSize = t.toDouble();
        m_project->setStyle(s);
        focusEditor();
    });
    row->addWidget(m_sizeBox);
    row->addSpacing(8);
    row->addWidget(separator(m_toolbar));

    m_bold = textButton(QStringLiteral("B"), QStringLiteral("Bold  ⌘B"), m_toolbar, true);
    m_bold->setStyleSheet(QStringLiteral("font-family: '%1'; font-weight: bold; font-size: 16px;").arg(Theme::uiSerif()));
    connect(m_bold, &QToolButton::clicked, this, &EditorPane::toggleBold);
    row->addWidget(m_bold);
    m_italic = textButton(QStringLiteral("I"), QStringLiteral("Italic  ⌘I"), m_toolbar, true);
    m_italic->setStyleSheet(QStringLiteral("font-family: '%1'; font-style: italic; font-size: 16px;").arg(Theme::uiSerif()));
    connect(m_italic, &QToolButton::clicked, this, &EditorPane::toggleItalic);
    row->addWidget(m_italic);
    row->addWidget(separator(m_toolbar));

    m_styleBox = new QComboBox(m_toolbar);
    m_styleBox->setFocusPolicy(Qt::NoFocus);
    m_styleBox->setToolTip(QStringLiteral("Paragraph style  ⌘0–⌘3"));
    m_styleBox->addItem(QStringLiteral("Body text"), int(wk::Para));
    m_styleBox->addItem(QStringLiteral("Chapter heading"), int(wk::H1));
    m_styleBox->addItem(QStringLiteral("Section heading"), int(wk::H2));
    m_styleBox->addItem(QStringLiteral("Subheading"), int(wk::H3));
    m_styleBox->addItem(QStringLiteral("Quotation"), int(wk::Quote));
    m_styleBox->setMinimumWidth(150);
    connect(m_styleBox, &QComboBox::activated, this, [this](int i) { setKind(m_styleBox->itemData(i).toInt()); });
    row->addWidget(m_styleBox);
    row->addWidget(separator(m_toolbar));

    auto *scene = textButton(QStringLiteral("⁂"), QStringLiteral("Scene break  ⌘⇧8"), m_toolbar);
    connect(scene, &QToolButton::clicked, this, &EditorPane::insertSceneBreak);
    row->addWidget(scene);
    auto *ruby = textButton(QStringLiteral("Ruby"), QStringLiteral("Ruby / furigana  ⌘R"), m_toolbar);
    connect(ruby, &QToolButton::clicked, this, &EditorPane::insertRuby);
    row->addWidget(ruby);
    row->addWidget(separator(m_toolbar));

    m_justify = textButton(QStringLiteral("Justify"), QStringLiteral("Justified or ragged right"), m_toolbar, true);
    connect(m_justify, &QToolButton::clicked, this, &EditorPane::toggleJustify);
    row->addWidget(m_justify);
    m_vertical = textButton(QStringLiteral("縦"), QStringLiteral("Vertical writing  ⌘⇧V"), m_toolbar, true);
    connect(m_vertical, &QToolButton::clicked, this, &EditorPane::toggleVertical);
    row->addWidget(m_vertical);

    row->addStretch(1);

    auto *sound = textButton(QStringLiteral("Sound"), QStringLiteral("Ambient sound"), m_toolbar);
    connect(sound, &QToolButton::clicked, this, [this, sound] {
        emit soundPanelRequested(sound->mapToGlobal(QPoint(0, sound->height() + 6)));
    });
    row->addWidget(sound);
    auto *focus = textButton(QStringLiteral("Focus"), QStringLiteral("Focus mode  ⌘⇧F"), m_toolbar);
    connect(focus, &QToolButton::clicked, this, &EditorPane::focusModeRequested);
    row->addWidget(focus);
    m_optionalTools = {m_justify, m_fontBox, focus, sound};
}

void EditorPane::showToolbar(bool show)
{
    if (show == m_toolbarShown || (show && m_focus && !m_pageHost->isVisible()))
        return;
    m_toolbarShown = show;
    if (show) {
        layoutOverlays();   // full screen may have come or gone since the last resize
        m_toolbar->show();
        m_toolbar->raise();
        syncToolbar();
    }
    m_toolbarAnim->stop();
    m_toolbarAnim->setStartValue(m_toolbarFx->opacity());
    m_toolbarAnim->setEndValue(show ? 1.0 : 0.0);
    m_toolbarAnim->start();
}

void EditorPane::pointerAt(const QPoint &p)
{
    const int zone = m_toolbar->geometry().bottom() + 12;
    if (p.y() <= zone && m_pageHost->isVisible()) {
        m_toolbarHide.stop();
        showToolbar(true);
    } else if (m_toolbarShown && !m_toolbar->underMouse() && !m_fontBox->view()->isVisible()
               && !m_sizeBox->view()->isVisible()) {
        if (!m_toolbarHide.isActive())
            m_toolbarHide.start();
    }

    // In focus mode the status line appears only when looked for.
    if (m_focus)
        m_status->setVisible(p.y() > height() - 48);
}

bool EditorPane::eventFilter(QObject *obj, QEvent *e)
{
    switch (e->type()) {
    case QEvent::MouseMove: {
        auto *w = qobject_cast<QWidget *>(obj);
        if (w && w != m_toolbar)
            pointerAt(w->mapTo(this, static_cast<QMouseEvent *>(e)->position().toPoint()));
        break;
    }
    case QEvent::Enter:
        if (obj == m_toolbar)
            m_toolbarHide.stop();
        break;
    case QEvent::Leave:
        if (obj == m_toolbar && m_toolbarShown)
            m_toolbarHide.start();
        break;
    case QEvent::KeyPress:
        // Typing puts the chrome away.
        if (obj == m_book || obj == m_vert) {
            auto *ke = static_cast<QKeyEvent *>(e);
            if (!(ke->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) && m_toolbarShown)
                showToolbar(false);
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(obj, e);
}

void EditorPane::syncToolbar()
{
    if (!m_toolbarShown || !m_project)
        return;
    const QTextCursor c = m_surface->textCursor();
    const QTextCharFormat f = m_surface == m_book ? m_book->currentCharFormat() : c.charFormat();
    m_bold->setChecked(f.fontWeight() >= QFont::DemiBold);
    m_italic->setChecked(f.fontItalic());
    const int kind = wk::blockKind(c.block());
    const int idx = m_styleBox->findData(kind);
    m_styleBox->setCurrentIndex(idx >= 0 ? idx : 0);
    const BookStyle s = m_project->style();
    m_fontBox->setCurrentText(s.vertical ? s.verticalFontFamily : s.fontFamily);
    m_sizeBox->setCurrentText(QString::number(qRound(s.fontSize)));
    m_justify->setChecked(s.justify);
    m_justify->setEnabled(!s.vertical);
    m_vertical->setChecked(s.vertical);
}

// ---------------------------------------------------------------- layout

void EditorPane::layoutOverlays()
{
    // In full screen the menu bar slides down over the top edge when the
    // pointer goes there; keep the toolbar just below it.
    const int inset = Platform::titleBarInset() + (window()->isFullScreen() ? Platform::fullScreenMenuInset() : 0);
    // Leave room for the window buttons when the pane touches the window's left edge.
    const bool atLeft = mapTo(window(), QPoint(0, 0)).x() < 40;
    m_toolbar->setGeometry(0, 0, width(), kToolbarHeight + inset);
    const int left = atLeft && inset ? 84 : 20;
    if (auto *lay = qobject_cast<QHBoxLayout *>(m_toolbar->layout()))
        lay->setContentsMargins(left, inset, 20, 0);
    // Drop the least needed tools until the rest fit (all stay in the menus).
    for (QWidget *w : m_optionalTools)
        w->setVisible(true);
    for (QWidget *w : m_optionalTools) {
        if (m_toolbar->layout()->sizeHint().width() + left <= width())
            break;
        w->setVisible(false);
    }
    m_pageHost->setGeometry(0, inset, width(), height() - inset);
    m_status->adjustSize();
    m_status->move(width() - m_status->width() - 14, height() - m_status->height() - 8);
    m_empty->setGeometry(rect());
}

void EditorPane::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    layoutOverlays();
}

void EditorPane::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Backgrounds::paint(&p, rect(), m_background);
    if (m_background != Backgrounds::Plain && m_project && m_pageHost->isVisible() && !m_project->style().vertical) {
        const int w = m_project->style().pageWidth;
        Backgrounds::paintVeil(&p, QRectF((width() - w) / 2.0, 0, w, height()), rect());
    }
}

void EditorPane::setBackground(int id)
{
    m_background = id;
    QSettings().setValue("look/background", id);
    update();
}

void EditorPane::setFocusMode(bool on)
{
    m_focus = on;
    QSettings s;
    m_surface->setFocusDim(on && s.value("focus/dim", true).toBool());
    m_surface->setTypewriter(on && s.value("focus/typewriter", true).toBool());
    m_status->setVisible(!on);
    if (on)
        showToolbar(false);
    focusEditor();
}

// ---------------------------------------------------------------- project

void EditorPane::setProject(Project *project)
{
    closeChapter();
    m_project = project;
    if (project)
        connect(project, &Project::styleChanged, this, &EditorPane::applyStyle);
}

QString EditorPane::cursorKey() const
{
    const QByteArray h = QCryptographicHash::hash(m_project->dir().toUtf8(), QCryptographicHash::Md5).toHex().left(10);
    return QStringLiteral("cursor/%1/%2").arg(QString::fromLatin1(h), m_chapterId);
}

void EditorPane::openChapter(const QString &id)
{
    if (!m_project || id == m_chapterId)
        return;
    saveNow();
    m_chapterId = id;
    const BookStyle style = m_project->style();
    const QString text = m_project->readChapter(id);
    m_doc->load(text, style);
    m_lastText = progressText();
    m_baseline = Stats::instance().baseline(progressKey(), m_lastText);
    m_doc->restoreWrittenMarks(m_baseline);
    m_book->applyStyle(style);
    m_vert->applyStyle(style);
    useSurface(style.vertical);

    QTextCursor c(m_doc->document());
    const int saved = QSettings().value(cursorKey(), -1).toInt();
    c.setPosition(saved >= 0 ? qMin(saved, m_doc->document()->characterCount() - 1)
                             : m_doc->document()->characterCount() - 1);
    m_surface->setTextCursor(c);
    m_surface->setFocusDim(m_focus && QSettings().value("focus/dim", true).toBool());
    m_surface->setTypewriter(m_focus && QSettings().value("focus/typewriter", true).toBool());

    m_empty->hide();
    m_pageHost->show();
    layoutOverlays();
    update();
    updateStatus();
    focusEditor();
}

// The words on the page, without Markdown marks (an empty page is not "<br>").
QString EditorPane::progressText() const
{
    QStringList lines;
    for (const md::Block &b : md::fromDocument(m_doc->document()))
        lines << b.plain();
    return lines.join('\n');
}

QString EditorPane::progressKey() const
{
    return m_project->dir() + "#" + m_chapterId;
}

void EditorPane::updateProgress()
{
    if (!m_project || m_chapterId.isEmpty())
        return;
    // Re-read the baseline: it changes when a new writing day begins.
    const QString text = progressText();
    // If 6 am passed while the chapter was open, the new day starts from the
    // text as it was before this edit, not after it.
    const QString baseline = Stats::instance().baseline(progressKey(), m_lastText.isNull() ? text : m_lastText);
    m_lastText = text;
    if (baseline != m_baseline) {
        // A new writing day began while the chapter was open.
        m_baseline = baseline;
    }
    Stats::instance().setProgress(progressKey(), m_doc->wordsWrittenToday());
}

void EditorPane::closeChapter()
{
    saveNow();
    m_chapterId.clear();
    m_pageHost->hide();
    m_empty->show();
    showToolbar(false);
    update();
    updateStatus();
}

void EditorPane::scheduleSave()
{
    if (!m_chapterId.isEmpty())
        m_saveTimer.start();
}

void EditorPane::saveNow()
{
    m_saveTimer.stop();
    if (!m_project || m_chapterId.isEmpty())
        return;
    QSettings().setValue(cursorKey(), m_surface->textCursor().position());
    if (!m_doc->document()->isModified())
        return;
    if (!m_project->writeChapter(m_chapterId, m_doc->markdown()))
        return;
    m_doc->document()->setModified(false);

    const QString title = m_doc->firstHeading();
    if (Entry *e = m_project->find(m_chapterId); e && !title.isEmpty() && e->title != title) {
        e->title = title;
        m_project->save();
        emit chapterRetitled(m_chapterId, title);
    }
}

void EditorPane::renameChapter(const QString &title)
{
    if (m_chapterId.isEmpty())
        return;
    m_doc->setHeading(title);
    saveNow();
}

void EditorPane::applyStyle()
{
    if (!m_project)
        return;
    const BookStyle style = m_project->style();
    const int pos = m_surface->textCursor().position();
    if (!m_chapterId.isEmpty())
        m_doc->setStyle(style);
    m_book->applyStyle(style);
    m_vert->applyStyle(style);
    useSurface(style.vertical);
    QTextCursor c(m_doc->document());
    c.setPosition(qMin(pos, m_doc->document()->characterCount() - 1));
    m_surface->setTextCursor(c);
    syncToolbar();
    update();
}

void EditorPane::useSurface(bool vertical)
{
    Surface *next = vertical ? static_cast<Surface *>(m_vert) : static_cast<Surface *>(m_book);
    if (next == m_surface)
        return;
    const int pos = m_surface->textCursor().position();
    m_surface->setFocusDim(false);
    m_surface->setTypewriter(false);
    m_stack->setCurrentWidget(next->widget());
    m_surface = next;
    QTextCursor c(m_doc->document());
    c.setPosition(qMin(pos, m_doc->document()->characterCount() - 1));
    m_surface->setTextCursor(c);
    QSettings s;
    m_surface->setFocusDim(m_focus && s.value("focus/dim", true).toBool());
    m_surface->setTypewriter(m_focus && s.value("focus/typewriter", true).toBool());
    focusEditor();
}

void EditorPane::focusEditor()
{
    if (m_pageHost->isVisible())
        m_surface->widget()->setFocus();
}

void EditorPane::updateStatus()
{
    QStringList parts;
    if (!m_chapterId.isEmpty()) {
        // Include the word an input method (Telex, kana…) is still composing,
        // so the count matches what is on the page.
        const QString pre = m_surface == m_book ? m_book->preedit() : m_vert->preedit();
        parts << QLocale().toString(m_doc->wordCount() + WordCount::count(pre)) + QStringLiteral(" words");
    }
    const Stats &st = Stats::instance();
    parts << QStringLiteral("today %1 / %2").arg(QLocale().toString(st.today()), QLocale().toString(st.goal()));
    if (m_sessionLeft > 0)
        parts << QStringLiteral("%1:%2").arg(m_sessionLeft / 60).arg(m_sessionLeft % 60, 2, 10, QLatin1Char('0'));
    m_status->setText(parts.join(QStringLiteral("   ·   ")).toUpper());
    m_status->adjustSize();
    m_status->move(width() - m_status->width() - 14, height() - m_status->height() - 8);
}

// ---------------------------------------------------------------- session

void EditorPane::startSession(int minutes)
{
    m_sessionLeft = qMax(1, minutes) * 60;
    m_sessionTimer.start();
    updateStatus();
}

void EditorPane::stopSession()
{
    m_sessionLeft = 0;
    m_sessionTimer.stop();
    updateStatus();
}

// ---------------------------------------------------------------- commands

void EditorPane::toggleBold()
{
    if (m_chapterId.isEmpty())
        return;
    const QTextCharFormat cur = m_surface == m_book ? m_book->currentCharFormat() : m_surface->textCursor().charFormat();
    QTextCharFormat f;
    f.setFontWeight(cur.fontWeight() >= QFont::DemiBold ? QFont::Normal : QFont::Bold);
    m_surface->mergeCharFormat(f);
    syncToolbar();
}

void EditorPane::toggleItalic()
{
    if (m_chapterId.isEmpty())
        return;
    const QTextCharFormat cur = m_surface == m_book ? m_book->currentCharFormat() : m_surface->textCursor().charFormat();
    QTextCharFormat f;
    f.setFontItalic(!cur.fontItalic());
    m_surface->mergeCharFormat(f);
    syncToolbar();
}

void EditorPane::setKind(int kind)
{
    if (m_chapterId.isEmpty())
        return;
    QTextCursor c = m_surface->textCursor();
    m_doc->setKind(c, kind);
    focusEditor();
    syncToolbar();
}

void EditorPane::insertSceneBreak()
{
    if (m_chapterId.isEmpty())
        return;
    QTextCursor c = m_surface->textCursor();
    m_doc->insertSceneBreak(c);
    m_surface->setTextCursor(c);
    focusEditor();
}

void EditorPane::insertRuby()
{
    if (m_chapterId.isEmpty())
        return;
    QTextCursor c = m_surface->textCursor();
    QString base = c.selectedText();
    if (base.contains(QChar::ObjectReplacementCharacter) || base.contains(QChar::ParagraphSeparator))
        base.clear();
    QString ruby;
    if (!askRuby(window(), base, ruby))
        return;
    m_doc->insertRuby(c, base, ruby);
    m_surface->setTextCursor(c);
    focusEditor();
}

void EditorPane::editRuby(int pos)
{
    QTextCursor c(m_doc->document());
    c.setPosition(pos);
    c.setPosition(pos + 1, QTextCursor::KeepAnchor);
    const QTextCharFormat f = c.charFormat();
    QString base = f.stringProperty(wk::RubyBaseProp);
    QString ruby = f.stringProperty(wk::RubyTextProp);
    if (!askRuby(window(), base, ruby))
        return;
    m_doc->editRubyAt(pos, base, ruby);
    focusEditor();
}

void EditorPane::toggleVertical()
{
    if (!m_project)
        return;
    BookStyle s = m_project->style();
    s.vertical = !s.vertical;
    m_project->setStyle(s);
}

void EditorPane::toggleJustify()
{
    if (!m_project)
        return;
    BookStyle s = m_project->style();
    s.justify = !s.justify;
    m_project->setStyle(s);
}

void EditorPane::changeFontSize(int delta)
{
    if (!m_project)
        return;
    BookStyle s = m_project->style();
    s.fontSize = qBound(12.0, s.fontSize + delta, 40.0);
    m_project->setStyle(s);
}
