#pragma once

#include <QStringList>

namespace Fonts {

// Registers the bundled OFL fonts. Call once after QApplication exists.
void loadBundled();

// Families offered first in the font picker (bundled ones that loaded).
QStringList bookFamilies();

// Every family installed on the system plus the bundled ones.
QStringList allFamilies();

// Folder that holds bundled resources (fonts/, licenses/) for this platform.
QString resourceDir();

}
