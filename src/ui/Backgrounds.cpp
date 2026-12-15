#include "ui/Backgrounds.h"

#include "core/Theme.h"

#include <QHash>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QtMath>

namespace {

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

// Smooth value noise, enough for ink washes.
struct Noise {
    explicit Noise(quint32 seed)
    {
        QRandomGenerator g(seed);
        for (int i = 0; i < 256; ++i)
            perm[i] = i;
        for (int i = 255; i > 0; --i)
            std::swap(perm[i], perm[g.bounded(i + 1)]);
        for (int i = 0; i < 256; ++i)
            val[i] = g.generateDouble();
    }
    double lattice(int x, int y) const { return val[perm[(perm[x & 255] + y) & 255]]; }
    double at(double x, double y) const
    {
        const int xi = int(std::floor(x)), yi = int(std::floor(y));
        const double fx = x - xi, fy = y - yi;
        const double sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
        const double a = lattice(xi, yi), b = lattice(xi + 1, yi);
        const double c = lattice(xi, yi + 1), d = lattice(xi + 1, yi + 1);
        return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
    }
    double fbm(double x, double y) const
    {
        double s = 0, amp = 0.5, f = 1;
        for (int o = 0; o < 5; ++o) {
            s += amp * at(x * f, y * f);
            f *= 2.03;
            amp *= 0.5;
        }
        return s;
    }
    int perm[256];
    double val[256];
};

QImage grainTile(const Palette &pal, bool laid)
{
    QImage img(256, 256, QImage::Format_RGB32);
    QRandomGenerator g(7);
    const int amp = pal.dark ? 7 : 6;
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int d = int(g.bounded(2 * amp + 1)) - amp;
            if (laid) {
                if (y % 4 == 0)
                    d -= pal.dark ? -2 : 3;
                if (x % 128 == 0)
                    d -= pal.dark ? -3 : 5;
            }
            const QColor c = pal.bg;
            line[x] = qRgb(qBound(0, c.red() + d, 255), qBound(0, c.green() + d, 255), qBound(0, c.blue() + d, 255));
        }
    }
    return img;
}

QImage washImage(const QSize &size, const Palette &pal)
{
    const QSize small(qMax(1, size.width() / 4), qMax(1, size.height() / 4));
    QImage img(small, QImage::Format_RGB32);
    Noise n(42);
    for (int y = 0; y < small.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const double v = n.fbm(x / 90.0, y / 90.0);
            const double t = qBound(0.0, (v - 0.42) * 0.22, 0.09);
            line[x] = mix(pal.bg, pal.ink, t).rgb();
        }
    }
    return img.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QImage rainImage(const QSize &size, const Palette &pal)
{
    QImage img(size, QImage::Format_RGB32);
    img.fill(pal.bg);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QRandomGenerator g(11);
    const int streaks = size.width() * size.height() / 2600;
    for (int i = 0; i < streaks; ++i) {
        const qreal x = g.bounded(size.width());
        const qreal y = g.bounded(size.height());
        const qreal len = 14 + g.bounded(60);
        QColor c = pal.ink;
        c.setAlphaF(0.025 + g.generateDouble() * 0.05);
        p.setPen(QPen(c, 0.8));
        p.drawLine(QPointF(x, y), QPointF(x - len * 0.08, y + len));
    }
    for (int i = 0; i < streaks / 3; ++i) {
        const qreal x = g.bounded(size.width());
        const qreal y = g.bounded(size.height());
        const qreal r = 1 + g.generateDouble() * 2.5;
        QColor c = pal.ink;
        c.setAlphaF(0.05);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(x, y), r * 0.8, r);
    }
    return img;
}

QImage starsImage(const QSize &size, const Palette &pal)
{
    QImage img(size, QImage::Format_RGB32);
    img.fill(pal.bg);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QRandomGenerator g(23);
    const int count = size.width() * size.height() / 1800;
    for (int i = 0; i < count; ++i) {
        QColor c = pal.ink;
        const double m = g.generateDouble();
        c.setAlphaF(0.05 + m * m * m * (pal.dark ? 0.5 : 0.25));
        p.setBrush(c);
        const qreal r = 0.4 + m * m * 1.2;
        p.drawEllipse(QPointF(g.bounded(size.width()), g.bounded(size.height())), r, r);
    }
    return img;
}

QImage halftoneImage(const QSize &size, const Palette &pal)
{
    QImage img(size, QImage::Format_RGB32);
    img.fill(pal.bg);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QColor c = pal.ink;
    c.setAlphaF(0.075);
    p.setBrush(c);
    const qreal step = 9;
    for (qreal y = 0; y < size.height() + step; y += step) {
        const double t = 1.0 - y / size.height();
        const qreal r = qMax(0.0, t * t * step * 0.42);
        if (r < 0.25)
            continue;
        const qreal off = (int(y / step) % 2) ? step / 2 : 0;
        for (qreal x = off; x < size.width() + step; x += step)
            p.drawEllipse(QPointF(x, y), r, r);
    }
    return img;
}

struct Cache {
    int id = -1;
    int theme = -1;
    QSize size;
    QPixmap pix;
};

}

QString Backgrounds::name(int id)
{
    switch (id) {
    case Grain: return QStringLiteral("Paper grain");
    case Laid: return QStringLiteral("Laid paper");
    case Wash: return QStringLiteral("Ink wash");
    case Rain: return QStringLiteral("Rain on glass");
    case Stars: return QStringLiteral("Night sky");
    case Halftone: return QStringLiteral("Halftone");
    default: return QStringLiteral("Plain");
    }
}

QStringList Backgrounds::names()
{
    QStringList out;
    for (int i = 0; i < Count; ++i)
        out << name(i);
    return out;
}

void Backgrounds::paint(QPainter *p, const QRect &rect, int id)
{
    const Palette &pal = Theme::pal();
    static Cache cache;
    const int theme = int(Theme::instance().id());

    if (id == Plain || id < 0 || id >= Count) {
        p->fillRect(rect, pal.bg);
        return;
    }
    if (id == Grain || id == Laid) {
        if (cache.id != id || cache.theme != theme) {
            cache.pix = QPixmap::fromImage(grainTile(pal, id == Laid));
            cache.id = id;
            cache.theme = theme;
            cache.size = QSize();
        }
        p->drawTiledPixmap(rect, cache.pix);
        return;
    }
    // Sized images are regenerated only when the area grows noticeably.
    const bool stale = cache.id != id || cache.theme != theme || cache.size.width() < rect.width()
        || cache.size.height() < rect.height();
    if (stale) {
        const QSize size(qMax(rect.width(), 800) + 200, qMax(rect.height(), 600) + 200);
        QImage img;
        switch (id) {
        case Wash: img = washImage(size, pal); break;
        case Rain: img = rainImage(size, pal); break;
        case Stars: img = starsImage(size, pal); break;
        default: img = halftoneImage(size, pal); break;
        }
        cache.pix = QPixmap::fromImage(img);
        cache.id = id;
        cache.theme = theme;
        cache.size = size;
    }
    p->drawPixmap(rect.topLeft(), cache.pix, QRect(QPoint(0, 0), rect.size()));
}

void Backgrounds::paintVeil(QPainter *p, const QRectF &column, const QRect &bounds)
{
    const Palette &pal = Theme::pal();
    const qreal feather = 90;
    QRectF r = column.adjusted(-feather, 0, feather, 0);
    r.setTop(bounds.top());
    r.setBottom(bounds.bottom());
    QLinearGradient g(r.left(), 0, r.right(), 0);
    QColor solid = pal.bg;
    solid.setAlphaF(0.82);
    QColor clear = pal.bg;
    clear.setAlphaF(0);
    const qreal f = feather / r.width();
    g.setColorAt(0, clear);
    g.setColorAt(f, solid);
    g.setColorAt(1 - f, solid);
    g.setColorAt(1, clear);
    p->fillRect(r, g);
}
