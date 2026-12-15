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

QString Dnd::onShortcut() { return QStringLiteral("Wriink Focus On"); }
QString Dnd::offShortcut() { return QStringLiteral("Wriink Focus Off"); }

bool Dnd::shortcutsInstalled()
{
    if (!supported())
        return false;
    QProcess p;
    p.start(QStringLiteral("/usr/bin/shortcuts"), {QStringLiteral("list")});
    if (!p.waitForFinished(5000))
        return false;
    const QStringList names = QString::fromUtf8(p.readAllStandardOutput()).split('\n');
    return names.contains(onShortcut()) && names.contains(offShortcut());
}

void Dnd::set(bool on)
{
    if (!supported())
        return;
    QProcess::startDetached(QStringLiteral("/usr/bin/shortcuts"), {QStringLiteral("run"), on ? onShortcut() : offShortcut()});
}

void Dnd::openShortcutsApp()
{
    if (supported())
        QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-a"), QStringLiteral("Shortcuts")});
}
