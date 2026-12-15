#pragma once

#include "model/Project.h"

#include <QTextCursor>

class QWidget;

// What the editor pane needs from a writing surface, horizontal or vertical.
class Surface {
public:
    virtual ~Surface() = default;
    virtual QWidget *widget() = 0;
    virtual QTextCursor textCursor() const = 0;
    virtual void setTextCursor(const QTextCursor &c) = 0;
    virtual void applyStyle(const BookStyle &style) = 0;
    virtual void setFocusDim(bool on) = 0;
    virtual void setTypewriter(bool on) = 0;
    virtual void revealCaret() = 0;
    // Applies to the selection, or to what is typed next when nothing is selected.
    virtual void mergeCharFormat(const QTextCharFormat &f) = 0;
};
