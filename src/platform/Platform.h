#pragma once

class QColor;
class QWidget;

namespace Platform {
// Blends the title bar into the window on macOS; no-op elsewhere.
void styleWindow(QWidget *window);
// Colours the title bar to match the page (macOS).
void setWindowColor(QWidget *window, const QColor &color, bool dark);
// Height to keep clear at the top for the traffic lights (0 off macOS).
int titleBarInset();
// Room the menu bar takes when it slides over a full-screen window (macOS).
int fullScreenMenuInset();
// Native window number (CGWindowID on macOS), 0 elsewhere. For tooling.
long long windowNumber(QWidget *window);
}
