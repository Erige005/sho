#pragma once

#include <QGraphicsView>
#include <QObject>
#include <QPointF>
#include <QTimer>
#include <QVector>
#include <QWidget>

// Ideas pinned to one wall shared by every work, kept in the app's data
// folder as wall.json.
struct WallNote {
    QString id;
    QPointF pos;
    qreal width = 220;
    QString text;
    int tone = 0;      // 0 paper, 1 grey, 2 charcoal, 3 ink
    qreal angle = 0;
};

class WallStore : public QObject {
    Q_OBJECT
public:
    static WallStore &instance();
    QVector<WallNote> &notes() { return m_notes; }
    WallNote *find(const QString &id);
    QString add(const QString &text, QPointF pos = QPointF(qQNaN(), qQNaN()));
    void remove(const QString &id);
    void touch();   // schedule a save
    void flush();

signals:
    void changed();   // notes added from outside the wall view

private:
    WallStore();
    QString path() const;
    QVector<WallNote> m_notes;
    QTimer m_saveTimer;
};

class NoteItem;

class WallView : public QGraphicsView {
    Q_OBJECT
public:
    explicit WallView(QWidget *parent = nullptr);
    void rebuild();
    void addNoteAt(const QPointF &scenePos);
    void centerOnNotes();

protected:
    void drawBackground(QPainter *p, const QRectF &rect) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    bool viewportEvent(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    void zoomBy(qreal factor);
    QGraphicsScene *m_scene;
    bool m_rebuilding = false;
};

class WallPane : public QWidget {
    Q_OBJECT
public:
    explicit WallPane(QWidget *parent = nullptr);
    void refresh();

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    WallView *m_view;
    QWidget *m_head;
};
