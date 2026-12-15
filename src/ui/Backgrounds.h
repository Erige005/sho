#pragma once

#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>

class QPainter;

// Monochrome atmospheres painted behind the page, generated from code so
// nothing has to be licensed or shipped. All stay quiet enough to write on.
namespace Backgrounds {

enum Id { Plain = 0, Grain, Laid, Wash, Rain, Stars, Halftone, Count };

QString name(int id);
QStringList names();

// Paints background `id` over rect; caches what it can.
void paint(QPainter *p, const QRect &rect, int id);

// Soft clean band under the text column so the texture never fights it.
void paintVeil(QPainter *p, const QRectF &column, const QRect &bounds);

}
