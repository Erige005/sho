#include "platform/Platform.h"

#include <QColor>
#include <QGuiApplication>
#include <QWidget>

#import <AppKit/AppKit.h>

static NSWindow *nativeWindow(QWidget *window)
{
    // Only the Cocoa platform has an NSView behind winId (not offscreen, VNC…).
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return nil;
    NSView *view = reinterpret_cast<NSView *>(window->winId());
    return view.window;
}

void Platform::styleWindow(QWidget *window)
{
    NSWindow *w = nativeWindow(window);
    if (!w)
        return;
    w.titlebarAppearsTransparent = YES;
    w.titleVisibility = NSWindowTitleHidden;
}

void Platform::setWindowColor(QWidget *window, const QColor &color, bool dark)
{
    NSWindow *w = nativeWindow(window);
    if (!w)
        return;
    // The transparent title bar shows the window colour: make it the paper.
    w.backgroundColor = [NSColor colorWithSRGBRed:color.redF() green:color.greenF() blue:color.blueF() alpha:1.0];
    w.appearance = [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

int Platform::titleBarInset()
{
    return 0;
}

int Platform::fullScreenMenuInset()
{
    NSScreen *screen = NSScreen.mainScreen;
    const CGFloat h = screen ? NSMaxY(screen.frame) - NSMaxY(screen.visibleFrame) : 0;
    return int(qMax<CGFloat>(37, h)) + 4;
}

long long Platform::windowNumber(QWidget *window)
{
    NSWindow *w = nativeWindow(window);
    return w ? w.windowNumber : 0;
}
