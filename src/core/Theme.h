#pragma once

#include <QColor>
#include <QObject>
#include <QString>

// Three monochrome themes. No accent colour anywhere: emphasis is done with
// weight, italics, rules and inversion, the way a printed page does it.
struct Palette {
    QColor bg;      // page / window
    QColor ink;     // body text
    QColor muted;   // secondary text
    QColor faint;   // hints, disabled
    QColor rule;    // hairlines
    QColor panel;   // sidebar, popups (a breath off bg)
    QColor selBg;   // selection = inverted
    QColor selInk;
    bool dark = false;
};

class Theme : public QObject {
    Q_OBJECT
public:
    enum Id { Paper = 0, Night = 1, Ivory = 2 };

    static Theme &instance();
    static const Palette &pal() { return instance().m_pal; }
    static QString name(Id id);

    Id id() const { return m_id; }
    void setId(Id id);

    QString styleSheet() const;

    static QString uiSerif();   // EB Garamond
    static QString uiMono();    // Courier Prime

signals:
    void changed();

private:
    Theme();
    Id m_id = Paper;
    Palette m_pal;
};
