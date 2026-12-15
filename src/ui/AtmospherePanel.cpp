#include "ui/AtmospherePanel.h"

#include "audio/Ambience.h"
#include "core/Theme.h"
#include "ui/Backgrounds.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

AtmospherePanel::AtmospherePanel(int background, QWidget *parent)
    : QFrame(parent, Qt::Popup)
{
    setObjectName("Popup");
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_StyledBackground);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 22);
    lay->setSpacing(8);

    auto caps = [this](const QString &t) {
        auto *l = new QLabel(t, this);
        l->setProperty("role", "caps");
        return l;
    };

    // Sound
    auto *soundHead = new QHBoxLayout;
    soundHead->addWidget(caps(QStringLiteral("SOUND")));
    soundHead->addStretch(1);
    m_play = new QPushButton(this);
    m_play->setFocusPolicy(Qt::NoFocus);
    auto syncPlay = [this] { m_play->setText(Ambience::instance().isOn() ? QStringLiteral("Pause") : QStringLiteral("Play")); };
    syncPlay();
    connect(m_play, &QPushButton::clicked, this, [syncPlay] {
        Ambience::instance().setOn(!Ambience::instance().isOn());
        syncPlay();
    });
    soundHead->addWidget(m_play);
    lay->addLayout(soundHead);
    lay->addSpacing(4);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(10);
    auto slider = [this](float value, auto onChange) {
        auto *s = new QSlider(Qt::Horizontal, this);
        s->setRange(0, 100);
        s->setValue(qRound(value * 100));
        s->setFixedWidth(170);
        s->setFocusPolicy(Qt::NoFocus);
        connect(s, &QSlider::valueChanged, this, [onChange](int v) { onChange(v / 100.0f); });
        return s;
    };
    for (int i = 0; i < Ambience::SourceCount; ++i) {
        grid->addWidget(new QLabel(Ambience::name(i), this), i, 0);
        grid->addWidget(slider(Ambience::instance().level(i), [i](float v) {
            Ambience::instance().setLevel(i, v);
            if (v > 0 && !Ambience::instance().isOn())
                Ambience::instance().setOn(true);
        }), i, 1);
    }
    auto *masterLabel = new QLabel(QStringLiteral("Volume"), this);
    masterLabel->setProperty("role", "hint");
    grid->addWidget(masterLabel, Ambience::SourceCount, 0);
    grid->addWidget(slider(Ambience::instance().master(), [](float v) { Ambience::instance().setMaster(v); }),
                    Ambience::SourceCount, 1);
    lay->addLayout(grid);
    connect(&Ambience::instance(), &Ambience::changed, this, syncPlay);

    lay->addSpacing(16);
    lay->addWidget(caps(QStringLiteral("BACKGROUND")));
    auto *bgGrid = new QGridLayout;
    bgGrid->setSpacing(4);
    auto *bgGroup = new QButtonGroup(this);
    for (int i = 0; i < Backgrounds::Count; ++i) {
        auto *b = new QToolButton(this);
        b->setText(Backgrounds::name(i));
        b->setCheckable(true);
        b->setChecked(i == background);
        b->setProperty("flat", true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        bgGroup->addButton(b, i);
        bgGrid->addWidget(b, i / 2, i % 2);
    }
    connect(bgGroup, &QButtonGroup::idClicked, this, &AtmospherePanel::backgroundChosen);
    lay->addLayout(bgGrid);

    lay->addSpacing(16);
    lay->addWidget(caps(QStringLiteral("PAPER")));
    auto *themeRow = new QHBoxLayout;
    themeRow->setSpacing(4);
    auto *themeGroup = new QButtonGroup(this);
    for (int i = 0; i < 3; ++i) {
        auto *b = new QToolButton(this);
        b->setText(Theme::name(Theme::Id(i)));
        b->setCheckable(true);
        b->setChecked(Theme::instance().id() == i);
        b->setProperty("flat", true);
        b->setFocusPolicy(Qt::NoFocus);
        themeGroup->addButton(b, i);
        themeRow->addWidget(b);
    }
    themeRow->addStretch(1);
    connect(themeGroup, &QButtonGroup::idClicked, this, [](int id) { Theme::instance().setId(Theme::Id(id)); });
    lay->addLayout(themeRow);
}

void AtmospherePanel::popup(const QPoint &globalPos)
{
    adjustSize();
    QPoint p = globalPos - QPoint(width() - 60, 0);
    if (QScreen *s = screen()) {
        const QRect avail = s->availableGeometry();
        p.setX(qBound(avail.left() + 8, p.x(), avail.right() - width() - 8));
        p.setY(qBound(avail.top() + 8, p.y(), avail.bottom() - height() - 8));
    }
    move(p);
    show();
}
