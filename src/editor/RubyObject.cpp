#include "editor/RubyObject.h"

#include "core/Theme.h"
#include "model/DocFormat.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextDocument>

RubyObject::RubyObject(QObject *parent)
    : QObject(parent)
{
}

static QColor s_forcedInk;

void RubyObject::setForcedInk(const QColor &c)
{
    s_forcedInk = c;
}

void RubyObject::install(QTextDocument *doc)
{
    doc->documentLayout()->registerHandler(wk::RubyObjectType, new RubyObject(doc));
}

static QFont baseFont(QTextDocument *doc, const QTextFormat &format)
{
    return format.toCharFormat().font().resolve(doc->defaultFont());
}

static QFont rubyFont(const QFont &base)
{
    QFont f = base;
    f.setItalic(false);
    if (base.pixelSize() > 0)
        f.setPixelSize(qMax(6, base.pixelSize() / 2));
    else
        f.setPointSizeF(base.pointSizeF() / 2);
    return f;
}

// Metrics must come from the device the layout targets (screen or printer).
static QPaintDevice *device(QTextDocument *doc)
{
    return doc->documentLayout()->paintDevice();
}

QSizeF RubyObject::intrinsicSize(QTextDocument *doc, int, const QTextFormat &format)
{
    const QFont bf = baseFont(doc, format);
    const QFontMetricsF bm(bf, device(doc));
    const QFontMetricsF rm(rubyFont(bf), device(doc));
    const QString base = format.stringProperty(wk::RubyBaseProp);
    const QString ruby = format.stringProperty(wk::RubyTextProp);
    const qreal w = qMax(bm.horizontalAdvance(base), rm.horizontalAdvance(ruby));
    return QSizeF(w, bm.ascent() + bm.descent() + rm.ascent() + rm.descent() * 0.4);
}

void RubyObject::drawObject(QPainter *p, const QRectF &rect, QTextDocument *doc, int, const QTextFormat &format)
{
    const QFont bf = baseFont(doc, format);
    const QFont rf = rubyFont(bf);
    const QFontMetricsF bm(bf, device(doc));
    const QFontMetricsF rm(rf, device(doc));
    const QString base = format.stringProperty(wk::RubyBaseProp);
    const QString ruby = format.stringProperty(wk::RubyTextProp);

    p->save();
    p->setPen(s_forcedInk.isValid() ? s_forcedInk : Theme::pal().ink);

    const qreal baseline = rect.bottom() - bm.descent();
    const qreal bw = bm.horizontalAdvance(base);
    p->setFont(bf);
    p->drawText(QPointF(rect.left() + (rect.width() - bw) / 2, baseline), base);

    // Spread the reading over the base when it is shorter (mono-ruby feel).
    p->setFont(rf);
    const qreal rubyBaseline = baseline - bm.ascent() - rm.descent() * 0.4;
    const qreal rw = rm.horizontalAdvance(ruby);
    if (ruby.size() > 1 && rw < rect.width() * 0.8) {
        const qreal slot = rect.width() / ruby.size();
        for (int i = 0; i < ruby.size(); ++i) {
            const QString ch = ruby.mid(i, 1);
            const qreal cw = rm.horizontalAdvance(ch);
            p->drawText(QPointF(rect.left() + slot * i + (slot - cw) / 2, rubyBaseline), ch);
        }
    } else {
        p->drawText(QPointF(rect.left() + (rect.width() - rw) / 2, rubyBaseline), ruby);
    }
    p->restore();
}
