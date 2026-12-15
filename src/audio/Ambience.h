#pragma once

#include <QObject>
#include <QString>

#include <memory>

class QAudioSink;
class AmbienceGenerator;

// Background sound for writing, synthesised in real time: no recordings to
// ship, nothing that loops audibly. Each source has its own level; the mix
// plays while any level is above zero and sound is switched on.
class Ambience : public QObject {
    Q_OBJECT
public:
    enum Source { Rain = 0, Wind, Fire, Waves, Night, Clock, Hush, SourceCount };

    static Ambience &instance();
    static QString name(int source);

    float level(int source) const;
    void setLevel(int source, float level);
    float master() const;
    void setMaster(float v);

    bool isOn() const { return m_on; }
    void setOn(bool on);

    // A soft bell, used when a writing session ends.
    void chime();

signals:
    void changed();

private:
    Ambience();
    ~Ambience() override;
    void ensureRunning();
    void save() const;

    bool m_on = false;
    QAudioSink *m_sink = nullptr;
    std::unique_ptr<AmbienceGenerator> m_gen;
};
