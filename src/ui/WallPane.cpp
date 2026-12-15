#include "ui/WallPane.h"

#include "core/Theme.h"
#include "platform/Platform.h"

#include <QDir>

#include <algorithm>

#include <QFile>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTextDocument>
#include <QUuid>
#include <QVBoxLayout>

// ---------------------------------------------------------------- store

WallStore &WallStore::instance()
{
    static WallStore s;
    return s;
}

WallStore::WallStore()
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(600);
    connect(&m_saveTimer, &QTimer::timeout, this, &WallStore::flush);

    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value("notes").toArray()) {
        const QJsonObject o = v.toObject();
        WallNote n;
        n.id = o.value("id").toString();
        n.pos = QPointF(o.value("x").toDouble(), o.value("y").toDouble());
        n.width = o.value("w").toDouble(220);
        n.text = o.value("text").toString();
        n.tone = o.value("tone").toInt();
        n.angle = o.value("angle").toDouble();
        m_notes.append(n);
    }
}

QString WallStore::path() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/wall.json";
}

WallNote *WallStore::find(const QString &id)
{
    for (WallNote &n : m_notes) {
        if (n.id == id)
            return &n;
    }
    return nullptr;
}

QString WallStore::add(const QString &text, QPointF pos)
{
    WallNote n;
    n.id = QUuid::createUuid().toString(QUuid::Id128).left(12);
    n.text = text;
    n.angle = (QRandomGenerator::global()->generateDouble() - 0.5) * 4.0;
    if (qIsNaN(pos.x())) {
        if (m_notes.isEmpty()) {
            pos = QPointF(0, 0);
        } else {
            const WallNote &last = m_notes.back();
            pos = last.pos + QPointF(last.width + 34, 0);
            if (m_notes.size() % 5 == 0)
                pos = QPointF(m_notes.front().pos.x(), last.pos.y() + 220);
        }
    }
    n.pos = pos;
    m_notes.append(n);
    touch();
    emit changed();
    return n.id;
}

void WallStore::remove(const QString &id)
{
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes[i].id == id) {
            m_notes.removeAt(i);
            touch();
            return;
        }
    }
}

void WallStore::touch()
{
    m_saveTimer.start();
}

void WallStore::flush()
{
    m_saveTimer.stop();
    QJsonArray arr;
    for (const WallNote &n : m_notes) {
        arr.append(QJsonObject{{"id", n.id}, {"x", n.pos.x()}, {"y", n.pos.y()}, {"w", n.width},
                               {"text", n.text}, {"tone", n.tone}, {"angle", n.angle}});
    }
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{{"notes", arr}}).toJson(QJsonDocument::Indented));
    f.commit();
}

// ---------------------------------------------------------------- items

namespace {

constexpr qreal kPad = 16;

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

QColor toneFill(int tone)
{
    const Palette &p = Theme::pal();
    static const double t[] = {0.0, 0.09, 0.24, 0.9};
    QColor paper = p.dark ? mix(p.bg, p.ink, 0.06) : QColor(Qt::white);
    if (!p.dark && Theme::instance().id() == Theme::Ivory)
        paper = QColor("#fbf6ec");
    return mix(paper, p.ink, t[qBound(0, tone, 3)]);
}

QColor toneInk(int tone)
{
    const Palette &p = Theme::pal();
    return tone == 3 ? p.bg : p.ink;
}

class NoteText : public QGraphicsTextItem {
public:
    using QGraphicsTextItem::QGraphicsTextItem;
protected:
    void focusOutEvent(QFocusEvent *e) override
    {
        QGraphicsTextItem::focusOutEvent(e);
        setTextInteractionFlags(Qt::NoTextInteraction);
        QTextCursor c = textCursor();
        c.clearSelection();
        setTextCursor(c);
    }
};

}

class NoteItem : public QGraphicsObject {
public:
    explicit NoteItem(const WallNote &n)
        : m_id(n.id)
        , m_width(n.width)
        , m_tone(n.tone)
    {
        setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
        setCursor(Qt::OpenHandCursor);
        m_text = new NoteText(this);
        QFont f(Theme::uiMono());
        f.setPixelSize(14);
        m_text->setFont(f);
        m_text->setTextWidth(m_width - kPad * 2);
        m_text->setPos(kPad, kPad + 6);
        m_text->setPlainText(n.text);
        m_text->setDefaultTextColor(toneInk(m_tone));
        QObject::connect(m_text->document(), &QTextDocument::contentsChanged, this, [this] {
            prepareGeometryChange();
            if (WallNote *s = WallStore::instance().find(m_id)) {
                s->text = m_text->toPlainText();
                WallStore::instance().touch();
            }
        });
        setPos(n.pos);
        setRotation(n.angle);
    }

    QString id() const { return m_id; }
    bool editing() const { return m_text->textInteractionFlags() & Qt::TextEditorInteraction; }

    void startEditing()
    {
        m_text->setTextInteractionFlags(Qt::TextEditorInteraction);
        m_text->setFocus();
        QTextCursor c = m_text->textCursor();
        c.movePosition(QTextCursor::End);
        m_text->setTextCursor(c);
    }

    void setTone(int tone)
    {
        m_tone = tone;
        m_text->setDefaultTextColor(toneInk(tone));
        if (WallNote *s = WallStore::instance().find(m_id)) {
            s->tone = tone;
            WallStore::instance().touch();
        }
        update();
    }

    qreal height() const { return qMax<qreal>(130, m_text->boundingRect().height() + kPad * 2 + 6); }

    QRectF boundingRect() const override { return QRectF(-4, -12, m_width + 12, height() + 18); }

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        const Palette &pal = Theme::pal();
        const QRectF r(0, 0, m_width, height());
        p->setRenderHint(QPainter::Antialiasing);

        QColor shadow = pal.ink;
        shadow.setAlphaF(pal.dark ? 0.35 : 0.10);
        p->fillRect(r.translated(3, 4), shadow);
        p->fillRect(r, toneFill(m_tone));
        p->setPen(QPen(isSelected() ? pal.ink : pal.rule, 1));
        p->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));

        // A strip of tape holding it up.
        p->save();
        p->translate(r.center().x(), 1);
        p->rotate(-4 + (qHash(m_id) % 7));
        QColor tape = pal.dark ? QColor(255, 255, 255) : QColor(0, 0, 0);
        tape.setAlphaF(pal.dark ? 0.10 : 0.07);
        p->fillRect(QRectF(-34, -10, 68, 20), tape);
        p->restore();
    }

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
    {
        if (change == ItemPositionHasChanged) {
            if (WallNote *s = WallStore::instance().find(m_id)) {
                s->pos = pos();
                WallStore::instance().touch();
            }
        }
        return QGraphicsObject::itemChange(change, value);
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *) override { startEditing(); }

    void mousePressEvent(QGraphicsSceneMouseEvent *e) override
    {
        setZValue(++s_z);
        setCursor(Qt::ClosedHandCursor);
        QGraphicsObject::mousePressEvent(e);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override
    {
        setCursor(Qt::OpenHandCursor);
        QGraphicsObject::mouseReleaseEvent(e);
    }

private:
    static inline qreal s_z = 1;
    QString m_id;
    qreal m_width;
    int m_tone;
    NoteText *m_text;
};

// ---------------------------------------------------------------- view

WallView::WallView(QWidget *parent)
    : QGraphicsView(parent)
    , m_scene(new QGraphicsScene(this))
{
    setScene(m_scene);
    m_scene->setSceneRect(-6000, -6000, 12000, 12000);
    setFrameShape(QFrame::NoFrame);
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->grabGesture(Qt::PinchGesture);
    connect(&WallStore::instance(), &WallStore::changed, this, [this] {
        if (isVisible())
            rebuild();
    });
    connect(&Theme::instance(), &Theme::changed, this, &WallView::rebuild);
}

void WallView::rebuild()
{
    m_rebuilding = true;
    m_scene->clear();
    for (const WallNote &n : WallStore::instance().notes())
        m_scene->addItem(new NoteItem(n));
    m_rebuilding = false;
    viewport()->update();
}

void WallView::centerOnNotes()
{
    const QRectF r = m_scene->itemsBoundingRect();
    centerOn(r.isNull() ? QPointF(0, 0) : r.center());
}

void WallView::addNoteAt(const QPointF &scenePos)
{
    const QString id = WallStore::instance().add(QString(), scenePos - QPointF(110, 20));
    for (QGraphicsItem *it : m_scene->items()) {
        if (auto *n = dynamic_cast<NoteItem *>(it); n && n->id() == id) {
            m_scene->clearSelection();
            n->setSelected(true);
            n->startEditing();
        }
    }
}

void WallView::drawBackground(QPainter *p, const QRectF &rect)
{
    const Palette &pal = Theme::pal();
    p->fillRect(rect, pal.panel);
    const qreal step = 28;
    QColor dot = pal.rule;
    p->setPen(Qt::NoPen);
    p->setBrush(dot);
    const qreal left = std::floor(rect.left() / step) * step;
    const qreal top = std::floor(rect.top() / step) * step;
    if (transform().m11() < 0.35)
        return;
    for (qreal y = top; y < rect.bottom(); y += step) {
        for (qreal x = left; x < rect.right(); x += step)
            p->drawEllipse(QPointF(x, y), 1.0, 1.0);
    }
}

void WallView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (!itemAt(e->position().toPoint())) {
        addNoteAt(mapToScene(e->position().toPoint()));
        return;
    }
    QGraphicsView::mouseDoubleClickEvent(e);
}

void WallView::zoomBy(qreal factor)
{
    const qreal current = transform().m11();
    const qreal next = qBound(0.25, current * factor, 2.5);
    scale(next / current, next / current);
}

void WallView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        zoomBy(e->angleDelta().y() > 0 ? 1.1 : 1 / 1.1);
        e->accept();
        return;
    }
    QGraphicsView::wheelEvent(e);
}

bool WallView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::NativeGesture) {
        auto *g = static_cast<QNativeGestureEvent *>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {
            zoomBy(1 + g->value());
            return true;
        }
    }
    return QGraphicsView::viewportEvent(e);
}

void WallView::keyPressEvent(QKeyEvent *e)
{
    const bool editing = std::any_of(m_scene->selectedItems().cbegin(), m_scene->selectedItems().cend(), [](QGraphicsItem *it) {
        auto *n = dynamic_cast<NoteItem *>(it);
        return n && n->editing();
    });
    if (!editing && (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)) {
        for (QGraphicsItem *it : m_scene->selectedItems()) {
            if (auto *n = dynamic_cast<NoteItem *>(it)) {
                WallStore::instance().remove(n->id());
                m_scene->removeItem(n);
                n->deleteLater();
            }
        }
        return;
    }
    if (editing && e->key() == Qt::Key_Escape) {
        m_scene->setFocusItem(nullptr);
        return;
    }
    QGraphicsView::keyPressEvent(e);
}

void WallView::contextMenuEvent(QContextMenuEvent *e)
{
    QGraphicsItem *hit = itemAt(e->pos());
    NoteItem *note = nullptr;
    for (QGraphicsItem *it = hit; it; it = it->parentItem()) {
        if ((note = dynamic_cast<NoteItem *>(it)))
            break;
    }
    QMenu menu(this);
    if (!note) {
        const QPointF at = mapToScene(e->pos());
        menu.addAction(QStringLiteral("Pin a note here"), this, [this, at] { addNoteAt(at); });
        menu.exec(e->globalPos());
        return;
    }
    menu.addAction(QStringLiteral("Edit"), this, [note] { note->startEditing(); });
    QMenu *tone = menu.addMenu(QStringLiteral("Paper"));
    const QStringList tones = {QStringLiteral("White"), QStringLiteral("Grey"), QStringLiteral("Charcoal"), QStringLiteral("Ink")};
    for (int i = 0; i < tones.size(); ++i)
        tone->addAction(tones[i], this, [note, i] { note->setTone(i); });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Take down"), this, [this, note] {
        WallStore::instance().remove(note->id());
        m_scene->removeItem(note);
        note->deleteLater();
    });
    menu.exec(e->globalPos());
}

// ---------------------------------------------------------------- pane

WallPane::WallPane(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    m_view = new WallView(this);
    m_head = new QWidget(this);
    m_head->setObjectName("WallHead");
    m_head->setAttribute(Qt::WA_StyledBackground);
    lay->addWidget(m_head);
    lay->addWidget(m_view, 1);
    auto *row = new QHBoxLayout(m_head);
    row->setContentsMargins(28, Platform::titleBarInset() + 14, 28, 16);
    auto *col = new QVBoxLayout;
    auto *title = new QLabel(QStringLiteral("The Wall"), m_head);
    title->setProperty("role", "title");
    auto *hint = new QLabel(QStringLiteral("Double-click anywhere to pin an idea. Shared by every work."), m_head);
    hint->setProperty("role", "hint");
    col->addWidget(title);
    col->addWidget(hint);
    row->addLayout(col);
    row->addStretch(1);
    auto *gather = new QPushButton(QStringLiteral("Gather"), m_head);
    gather->setToolTip(QStringLiteral("Bring every note into view"));
    gather->setFocusPolicy(Qt::NoFocus);
    connect(gather, &QPushButton::clicked, this, [this] { m_view->centerOnNotes(); });
    auto *add = new QPushButton(QStringLiteral("+ Note"), m_head);
    add->setFocusPolicy(Qt::NoFocus);
    connect(add, &QPushButton::clicked, this,
            [this] { m_view->addNoteAt(m_view->mapToScene(m_view->viewport()->rect().center())); });
    row->addWidget(gather, 0, Qt::AlignTop);
    row->addWidget(add, 0, Qt::AlignTop);
}

void WallPane::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
}

void WallPane::refresh()
{
    m_view->rebuild();
    m_view->centerOnNotes();
    m_view->setFocus();
}
