#pragma once

#include <QString>

// Do Not Disturb while writing. macOS offers no public API to switch Focus,
// so Wriink runs two Shortcuts the writer creates once; elsewhere this is a
// no-op.
namespace Dnd {

bool supported();
QString onShortcut();    // "Wriink Focus On"
QString offShortcut();   // "Wriink Focus Off"
bool shortcutsInstalled();
void set(bool on);
void openShortcutsApp();

}
