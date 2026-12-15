#include "core/Fonts.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>

static QStringList s_bundled;

QString Fonts::resourceDir()
{
    const QString app = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        app + "/../Resources",          // macOS bundle
        app,                            // Windows, build tree
        app + "/../share/wriink",       // Linux install
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c + "/fonts"))
            return QDir::cleanPath(c);
    }
    return app;
}

void Fonts::loadBundled()
{
    const QDir dir(resourceDir() + "/fonts");
    const QStringList files = dir.entryList({"*.ttf", "*.otf"}, QDir::Files, QDir::Name);
    for (const QString &f : files) {
        const int id = QFontDatabase::addApplicationFont(dir.filePath(f));
        if (id < 0)
            continue;
        for (const QString &fam : QFontDatabase::applicationFontFamilies(id)) {
            if (!s_bundled.contains(fam))
                s_bundled << fam;
        }
    }
}

QStringList Fonts::bookFamilies()
{
    QStringList out;
    // Preferred order; only those that actually loaded.
    for (const char *f : {"EB Garamond", "Literata", "Shippori Mincho", "Courier Prime"}) {
        if (s_bundled.contains(QString::fromLatin1(f)))
            out << QString::fromLatin1(f);
    }
    for (const QString &f : s_bundled) {
        if (!out.contains(f))
            out << f;
    }
    return out;
}

QStringList Fonts::allFamilies()
{
    QStringList out = bookFamilies();
    for (const QString &f : QFontDatabase::families()) {
        if (f.startsWith('.') || QFontDatabase::isPrivateFamily(f))
            continue;
        if (!out.contains(f))
            out << f;
    }
    return out;
}
