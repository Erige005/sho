#include "platform/Dnd.h"

#include <QProcess>
#include <QStringList>

bool Dnd::supported()
{
#ifdef Q_OS_MACOS
    return true;
#else
    return false;
#endif
}

QString Dnd::onShortcut() { return QStringLiteral("Sho Focus On"); }
QString Dnd::offShortcut() { return QStringLiteral("Sho Focus Off"); }

static QStringList installedShortcuts()
{
    QProcess p;
    p.start(QStringLiteral("/usr/bin/shortcuts"), {QStringLiteral("list")});
    if (!p.waitForFinished(5000))
        return {};
    return QString::fromUtf8(p.readAllStandardOutput()).split('\n');
}

// Shortcuts made before the app was renamed from Wriink still count.
static QString pick(const QString &name, const QString &legacy)
{
    static const QStringList names = installedShortcuts();
    return !names.contains(name) && names.contains(legacy) ? legacy : name;
}

bool Dnd::shortcutsInstalled()
{
    if (!supported())
        return false;
    const QStringList names = installedShortcuts();
    return (names.contains(onShortcut()) && names.contains(offShortcut()))
        || (names.contains(QStringLiteral("Wriink Focus On")) && names.contains(QStringLiteral("Wriink Focus Off")));
}

void Dnd::set(bool on)
{
    if (!supported())
        return;
    QProcess::startDetached(QStringLiteral("/usr/bin/shortcuts"), {QStringLiteral("run"), on ? pick(onShortcut(), QStringLiteral("Wriink Focus On"))
                                                                                      : pick(offShortcut(), QStringLiteral("Wriink Focus Off"))});
}

void Dnd::openShortcutsApp()
{
    if (supported())
        QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-a"), QStringLiteral("Shortcuts")});
}
