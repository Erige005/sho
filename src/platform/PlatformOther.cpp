#include "platform/Platform.h"

#include <QtGlobal>

#ifndef Q_OS_MACOS
void Platform::styleWindow(QWidget *) {}
void Platform::setWindowColor(QWidget *, const QColor &, bool) {}
int Platform::titleBarInset() { return 0; }
int Platform::fullScreenMenuInset() { return 0; }
long long Platform::windowNumber(QWidget *) { return 0; }
#endif
