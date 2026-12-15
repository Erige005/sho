#include "core/Fonts.h"
#include "core/Theme.h"
#include "platform/Platform.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QFileInfo>
#include <QScreen>
#include <QSettings>
#include <QStyleFactory>
#include <QTimer>

int main(int argc, char **argv)
{
    QApplication::setApplicationName(QStringLiteral("Wriink"));
    QApplication::setOrganizationName(QStringLiteral("Wriink"));
#ifndef NDEBUG
    // Snapshot runs keep their settings and data apart from real use.
    if (qEnvironmentVariableIsSet("WRIINK_SNAPSHOT"))
        QApplication::setOrganizationName(QStringLiteral("WriinkDev"));
#endif
    QApplication::setApplicationVersion(QStringLiteral(WRIINK_VERSION));
    QApplication app(argc, argv);
    // One look on every platform; the stylesheet does the rest.
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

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
    if (!dir.isEmpty() && QFileInfo::exists(dir + "/wriink.json"))
        w.openProject(dir);

#ifndef NDEBUG
    // WRIINK_SNAPSHOT=out.png WRIINK_SNAPSHOT_STEPS="chapter:c2,vertical" renders the window and quits.
    const QString snap = qEnvironmentVariable("WRIINK_SNAPSHOT");
    if (!snap.isEmpty()) {
        int delay = 400;
        for (const QString &step : qEnvironmentVariable("WRIINK_SNAPSHOT_STEPS").split(',', Qt::SkipEmptyParts)) {
            QTimer::singleShot(delay, &w, [&w, step] { w.devStep(step.trimmed()); });
            delay += 350;
        }
        QTimer::singleShot(delay + 700, &w, [&w, snap] {
            qInfo("snapshot window %dx%d, screen %dx%d", w.width(), w.height(), w.screen()->availableGeometry().width(),
                  w.screen()->availableGeometry().height());
            w.grab().save(snap);
            qInfo("window-number %lld", Platform::windowNumber(&w));
            if (!qEnvironmentVariableIsSet("WRIINK_HOLD"))
                QApplication::quit();
        });
    }
#endif

    return QApplication::exec();
}
