#include "core/Theme.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStandardPaths>
#include <QWidget>

namespace {

// Letter-spacing set through a stylesheet is drawn but not measured, so
// labels get clipped. Spacing is applied to the font instead.
class SpacingPolisher : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *obj, QEvent *e) override
    {
        if (e->type() != QEvent::Polish && e->type() != QEvent::StyleChange)
            return false;
        auto *w = qobject_cast<QWidget *>(obj);
        if (!w)
            return false;
        qreal spacing = 0;
        if (w->property("role").toString() == QLatin1String("caps"))
            spacing = 2.2;
        else if (w->inherits("QAbstractButton") && !w->property("serif").toBool())
            spacing = 0.8;
        if (spacing > 0 && w->font().letterSpacing() != spacing) {
            QFont f = w->font();
            f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
            w->setFont(f);
        }
        return false;
    }
};

QString arrowImage(const QColor &ink, int id)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = QStringLiteral("%1/arrow-%2.png").arg(dir).arg(id);
    QImage img(20, 12, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, 2.2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    QPainterPath path2;
    path2.moveTo(2, 2);
    path2.lineTo(10, 10);
    path2.lineTo(18, 2);
    p.drawPath(path2);
    p.end();
    img.save(path);
    return path;
}

}

static Palette makePalette(Theme::Id id)
{
    Palette p;
    switch (id) {
    case Theme::Night:
        p.bg = QColor("#0f0f0e");
        p.ink = QColor("#e6e3dc");
        p.muted = QColor("#9a968e");
        p.faint = QColor("#5a5853");
        p.rule = QColor("#2e2d2a");
        p.panel = QColor("#141413");
        p.dark = true;
        break;
    case Theme::Ivory:
        p.bg = QColor("#f2ebdd");
        p.ink = QColor("#1d1b17");
        p.muted = QColor("#6e675a");
        p.faint = QColor("#aba294");
        p.rule = QColor("#d9cfbd");
        p.panel = QColor("#ece4d4");
        break;
    case Theme::Paper:
    default:
        p.bg = QColor("#fbfbf9");
        p.ink = QColor("#151515");
        p.muted = QColor("#6b6b68");
        p.faint = QColor("#ababa6");
        p.rule = QColor("#e2e2de");
        p.panel = QColor("#f5f5f2");
        break;
    }
    p.selBg = p.ink;
    p.selInk = p.bg;
    return p;
}

Theme &Theme::instance()
{
    static Theme t;
    return t;
}

Theme::Theme()
    : m_pal(makePalette(Paper))
{
}

QString Theme::name(Id id)
{
    switch (id) {
    case Night: return QStringLiteral("Night");
    case Ivory: return QStringLiteral("Ivory");
    default: return QStringLiteral("Paper");
    }
}

QString Theme::uiSerif() { return QStringLiteral("EB Garamond"); }
QString Theme::uiMono() { return QStringLiteral("Courier Prime"); }

void Theme::setId(Id id)
{
    m_id = id;
    m_pal = makePalette(id);

    QPalette qp;
    qp.setColor(QPalette::Window, m_pal.bg);
    qp.setColor(QPalette::WindowText, m_pal.ink);
    qp.setColor(QPalette::Base, m_pal.bg);
    qp.setColor(QPalette::AlternateBase, m_pal.panel);
    qp.setColor(QPalette::Text, m_pal.ink);
    qp.setColor(QPalette::Button, m_pal.bg);
    qp.setColor(QPalette::ButtonText, m_pal.ink);
    qp.setColor(QPalette::Highlight, m_pal.selBg);
    qp.setColor(QPalette::HighlightedText, m_pal.selInk);
    qp.setColor(QPalette::PlaceholderText, m_pal.faint);
    qp.setColor(QPalette::ToolTipBase, m_pal.ink);
    qp.setColor(QPalette::ToolTipText, m_pal.bg);
    qp.setColor(QPalette::Mid, m_pal.rule);
    qp.setColor(QPalette::Disabled, QPalette::Text, m_pal.faint);
    qp.setColor(QPalette::Disabled, QPalette::WindowText, m_pal.faint);
    qp.setColor(QPalette::Disabled, QPalette::ButtonText, m_pal.faint);
    QApplication::setPalette(qp);
    static bool polisherInstalled = false;
    if (!polisherInstalled) {
        qApp->installEventFilter(new SpacingPolisher(qApp));
        polisherInstalled = true;
    }
    qApp->setStyleSheet(styleSheet());
    emit changed();
}

QString Theme::styleSheet() const
{
    const Palette &p = m_pal;
    QString css = QStringLiteral(R"(
* { outline: none; }
QWidget {
    background: transparent;
    color: %ink;
    font-family: "%serif";
    font-size: 15px;
    selection-background-color: %selBg;
    selection-color: %selInk;
}
QMainWindow, QDialog, #StartScreen, #Workspace { background: %bg; }
QToolTip { background: %ink; color: %bg; border: none; padding: 3px 6px; font-family: "%mono"; font-size: 11px; }

QMenu { background: %bg; border: 1px solid %ink; padding: 4px 0; }
QMenu::item { padding: 4px 22px 4px 18px; }
QMenu::item:selected { background: %ink; color: %bg; }
QMenu::separator { height: 1px; background: %rule; margin: 4px 0; }

QLabel { background: transparent; }
QLabel[role="caps"] { font-family: "%mono"; font-size: 10px; color: %muted; }
QLabel[role="title"] { font-size: 34px; font-style: italic; }
QLabel[role="hint"] { color: %muted; font-style: italic; }

QPushButton, QToolButton {
    background: transparent;
    border: 1px solid %ink;
    border-radius: 0;
    padding: 5px 16px;
    font-family: "%mono";
    font-size: 12px;
}
QPushButton:hover, QToolButton:hover { background: %ink; color: %bg; }
QPushButton:pressed, QToolButton:pressed { background: %muted; color: %bg; }
QPushButton:disabled { border-color: %faint; color: %faint; }
QPushButton[flat="true"], QToolButton[flat="true"] { border: none; padding: 3px 6px; }
QPushButton[flat="true"]:hover { background: transparent; color: %ink; text-decoration: underline; }
QToolButton:checked { background: %ink; color: %bg; }

QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit[role="field"], QTextEdit[role="field"] {
    background: transparent;
    border: none;
    border-bottom: 1px solid %rule;
    padding: 4px 0;
    font-size: 16px;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus,
QPlainTextEdit[role="field"]:focus, QTextEdit[role="field"]:focus { border-bottom: 1px solid %ink; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

QComboBox {
    background: transparent;
    border: none;
    border-bottom: 1px solid %rule;
    padding: 3px 18px 3px 0;
    font-size: 15px;
}
QComboBox:hover { border-bottom: 1px solid %ink; }
QComboBox::drop-down { border: none; width: 14px; }
QComboBox::down-arrow { image: url(%arrow); width: 10px; height: 6px; }
QComboBox QAbstractItemView { background: %bg; border: 1px solid %ink; selection-background-color: %ink; selection-color: %bg; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 11px; height: 11px; border: 1px solid %ink; background: transparent; }
QCheckBox::indicator:checked { background: %ink; }

QSlider::groove:horizontal { height: 1px; background: %rule; }
QSlider::sub-page:horizontal { height: 1px; background: %ink; }
QSlider::handle:horizontal { width: 9px; height: 9px; margin: -4px 0; background: %ink; border: none; }

QScrollBar:vertical { width: 6px; background: transparent; margin: 0; }
QScrollBar::handle:vertical { background: %rule; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: %muted; }
QScrollBar:horizontal { height: 6px; background: transparent; margin: 0; }
QScrollBar::handle:horizontal { background: %rule; min-width: 30px; }
QScrollBar::handle:horizontal:hover { background: %muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QTreeWidget, QListWidget, QTreeView, QListView { background: transparent; border: none; font-size: 16px; }
QTreeWidget::item, QListWidget::item { padding: 3px 2px; border: none; }
QTreeWidget::item:selected, QListWidget::item:selected { background: %ink; color: %bg; }
QTreeWidget::branch { background: transparent; image: none; border-image: none; }

QTabBar::tab { background: transparent; border: none; padding: 4px 12px; font-family: "%mono"; font-size: 11px; color: %muted; }
QTabBar::tab:selected { color: %ink; border-bottom: 1px solid %ink; }
QTabWidget::pane { border: none; }

QProgressBar { border: none; background: %rule; max-height: 1px; min-height: 1px; }
QProgressBar::chunk { background: %ink; }

QTextEdit#Page, QAbstractScrollArea#VPage { background: transparent; border: none; }
#WallHead { background: %panel; border-bottom: 1px solid %rule; }
#Status { background: %bg; padding: 3px 8px; }
#Sidebar { background: %panel; border-right: 1px solid %rule; }
#Toolbar { background: %bg; border-bottom: 1px solid %rule; }
#Popup { background: %bg; border: 1px solid %ink; }
#Rule { background: %rule; }
)");
    css.replace("%selBg", p.selBg.name())
        .replace("%selInk", p.selInk.name())
        .replace("%ink", p.ink.name())
        .replace("%bg", p.bg.name())
        .replace("%muted", p.muted.name())
        .replace("%faint", p.faint.name())
        .replace("%rule", p.rule.name())
        .replace("%panel", p.panel.name())
        .replace("%arrow", arrowImage(p.ink, int(m_id)))
        .replace("%serif", uiSerif())
        .replace("%mono", uiMono());
    return css;
}
