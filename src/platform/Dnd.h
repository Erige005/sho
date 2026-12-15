#pragma once

#include <QString>

// Do Not Disturb while writing. macOS offers no public API to switch Focus,
// so Sho runs two Shortcuts the writer creates once; elsewhere this is a
// no-op.
namespace Dnd {

bool supported();
QString onShortcut();    // "Sho Focus On"
QString offShortcut();   // "Sho Focus Off"
bool shortcutsInstalled();
void set(bool on);
void openShortcutsApp();

}
