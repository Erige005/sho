#include "core/Fonts.h"
#include "core/Theme.h"
#include "model/Project.h"
#include "platform/Platform.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QScreen>
#include <QSettings>
#include <QStyleFactory>
#include <QTimer>

// The app was called Wriink before; carry its settings, stats and wall over once.
static void migrateFromWriink()
{
    QSettings now;
    if (now.value("migratedFromWriink").toBool())
        return;
    QSettings old(QStringLiteral("Wriink"), QStringLiteral("Wriink"));
    for (const QString &key : old.allKeys()) {
        if (!now.contains(key))
            now.setValue(key, old.value(key));
    }
    const QString newData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString oldData = newData;
    oldData.replace(QStringLiteral("/Sho/Sho"), QStringLiteral("/Wriink/Wriink"));
    if (oldData != newData && QFileInfo::exists(oldData)) {
        QDir().mkpath(newData);
        for (const QString &f : QDir(oldData).entryList({"*.json"}, QDir::Files)) {
            if (!QFileInfo::exists(newData + "/" + f))
                QFile::copy(oldData + "/" + f, newData + "/" + f);
        }
    }
    now.setValue("migratedFromWriink", true);
}

int main(int argc, char **argv)
{
    QApplication::setApplicationName(QStringLiteral("Sho"));
    QApplication::setOrganizationName(QStringLiteral("Sho"));
#ifndef NDEBUG
    // Snapshot runs keep their settings and data apart from real use.
    if (qEnvironmentVariableIsSet("SHO_SNAPSHOT"))
        QApplication::setOrganizationName(QStringLiteral("ShoDev"));
#endif
    QApplication::setApplicationVersion(QStringLiteral(SHO_VERSION));
    QApplication app(argc, argv);
    // One look on every platform; the stylesheet does the rest.
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    migrateFromWriink();
    Fonts::loadBundled();
    QFont ui(Theme::uiSerif());
    ui.setPixelSize(15);
    QApplication::setFont(ui);
    Theme::instance().setId(Theme::Id(QSettings().value("look/theme", 0).toInt()));

    MainWindow w;
    w.show();

    QString dir;
    const QStringList args = QApplication::arguments();
    if (args.size() > 1 && QFileInfo(args.at(1)).isDir())
        dir = args.at(1);
    else
        dir = QSettings().value("session/openProject").toString();
    if (!dir.isEmpty() && Project::isWork(dir))
        w.openProject(dir);

#ifndef NDEBUG
    // SHO_SNAPSHOT=out.png SHO_SNAPSHOT_STEPS="chapter:c2,vertical" renders the window and quits.
    const QString snap = qEnvironmentVariable("SHO_SNAPSHOT");
    if (!snap.isEmpty()) {
        int delay = 400;
        for (const QString &step : qEnvironmentVariable("SHO_SNAPSHOT_STEPS").split(',', Qt::SkipEmptyParts)) {
            QTimer::singleShot(delay, &w, [&w, step] { w.devStep(step.trimmed()); });
            delay += 350;
        }
        QTimer::singleShot(delay + 700, &w, [&w, snap] {
            qInfo("snapshot window %dx%d, screen %dx%d", w.width(), w.height(), w.screen()->availableGeometry().width(),
                  w.screen()->availableGeometry().height());
            w.grab().save(snap);
            qInfo("window-number %lld", Platform::windowNumber(&w));
            if (!qEnvironmentVariableIsSet("SHO_HOLD"))
                QApplication::quit();
        });
    }
#endif

    return QApplication::exec();
}
