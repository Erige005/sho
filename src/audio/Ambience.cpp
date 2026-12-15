#include "audio/Ambience.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QSettings>
#include <QTimer>

#include <array>
#include <atomic>
#include <cmath>

namespace {

constexpr double kTau = 6.283185307179586;

struct Rng {
    quint32 s = 0x9E3779B9u;
    float next()   // [-1, 1)
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s) / 2147483648.0f - 1.0f;
    }
    float unit() { return next() * 0.5f + 0.5f; }   // [0, 1)
};

struct Pink {
    float b0 = 0, b1 = 0, b2 = 0;
    float operator()(float w)
    {
        b0 = 0.99765f * b0 + w * 0.0990460f;
        b1 = 0.96300f * b1 + w * 0.2965164f;
        b2 = 0.57000f * b2 + w * 1.0526913f;
        return (b0 + b1 + b2 + w * 0.1848f) * 0.22f;
    }
};

struct Brown {
    float b = 0;
    float operator()(float w)
    {
        b = (b + 0.02f * w) / 1.02f;
        return b * 3.5f;
    }
};

struct OnePole {
    float y = 0;
    float a = 0.1f;
    void set(double fc, double sr) { a = float(1.0 - std::exp(-kTau * fc / sr)); }
    float operator()(float x) { return y += a * (x - y); }
};

struct Svf {   // Chamberlin state-variable filter, band-pass output
    float low = 0, band = 0;
    float operator()(float in, float f, float q)
    {
        low += f * band;
        const float high = in - low - q * band;
        band += f * high;
        return band;
    }
};

// A value drifting towards random targets: slow natural modulation.
struct Drift {
    float value = 0.5f, target = 0.5f;
    int counter = 0;
    float next(Rng &r, int period, float speed)
    {
        if (--counter <= 0) {
            target = r.unit();
            counter = period;
        }
        value += (target - value) * speed;
        return value;
    }
};

struct Drop {
    float amp = 0, freq = 0, phase = 0, env = 0, decay = 0, pan = 0.5f;
};

}

// ------------------------------------------------------------------ generator

class AmbienceGenerator : public QIODevice {
public:
    AmbienceGenerator(int sampleRate, bool floatSamples)
        : m_sr(sampleRate)
        , m_float(floatSamples)
    {
        for (auto &l : levels)
            l.store(0);
        master.store(0.7f);
        m_rainLo.set(400, m_sr);
        m_rainHiL.set(5200, m_sr);
        m_rainHiR.set(5200, m_sr);
        m_rainLoR.set(400, m_sr);
        m_fireRumble.set(180, m_sr);
        m_fireHp.set(1400, m_sr);
        m_hushLp.set(700, m_sr);
        m_nightBed.set(900, m_sr);
        m_clickHp.set(2500, m_sr);
        open(QIODevice::ReadOnly);
    }

    std::array<std::atomic<float>, Ambience::SourceCount> levels;
    std::atomic<float> master;
    std::atomic<bool> chimeRequest{false};
    std::atomic<bool> sourcesOn{false};

    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return (1 << 16) + QIODevice::bytesAvailable(); }

protected:
    qint64 writeData(const char *, qint64) override { return -1; }

    qint64 readData(char *data, qint64 maxlen) override
    {
        const int frameBytes = m_float ? 8 : 4;
        const qint64 frames = maxlen / frameBytes;
        auto *f = reinterpret_cast<float *>(data);
        auto *s = reinterpret_cast<qint16 *>(data);
        for (qint64 i = 0; i < frames; ++i) {
            float l, r;
            renderFrame(l, r);
            if (m_float) {
                f[2 * i] = l;
                f[2 * i + 1] = r;
            } else {
                s[2 * i] = qint16(l * 32000.0f);
                s[2 * i + 1] = qint16(r * 32000.0f);
            }
        }
        return frames * frameBytes;
    }

private:
    void renderFrame(float &outL, float &outR)
    {
        float L = 0, R = 0;
        const bool on = sourcesOn.load(std::memory_order_relaxed);
        for (int k = 0; k < Ambience::SourceCount; ++k)
            m_gain[k] += ((on ? levels[k].load(std::memory_order_relaxed) : 0.0f) - m_gain[k]) * 0.0004f;

        if (m_gain[Ambience::Rain] > 1e-4f) {
            float l, r;
            rain(l, r);
            L += l * m_gain[Ambience::Rain];
            R += r * m_gain[Ambience::Rain];
        }
        if (m_gain[Ambience::Wind] > 1e-4f) {
            const float w = wind() * m_gain[Ambience::Wind];
            L += w;
            R += w;
        }
        if (m_gain[Ambience::Fire] > 1e-4f) {
            const float v = fire() * m_gain[Ambience::Fire];
            L += v;
            R += v;
        }
        if (m_gain[Ambience::Waves] > 1e-4f) {
            float l, r;
            waves(l, r);
            L += l * m_gain[Ambience::Waves];
            R += r * m_gain[Ambience::Waves];
        }
        if (m_gain[Ambience::Night] > 1e-4f) {
            float l, r;
            night(l, r);
            L += l * m_gain[Ambience::Night];
            R += r * m_gain[Ambience::Night];
        }
        if (m_gain[Ambience::Clock] > 1e-4f) {
            const float v = clock() * m_gain[Ambience::Clock];
            L += v;
            R += v;
        }
        if (m_gain[Ambience::Hush] > 1e-4f) {
            const float v = m_hushLp(m_brownHush(m_rng.next())) * 1.6f * m_gain[Ambience::Hush];
            L += v;
            R += v;
        }
        const float bell = chime();
        L += bell;
        R += bell;

        m_master += (master.load(std::memory_order_relaxed) - m_master) * 0.0005f;
        outL = std::tanh(L * m_master);
        outR = std::tanh(R * m_master);
    }

    void rain(float &l, float &r)
    {
        const float pl = m_pinkL(m_rng.next()), pr = m_pinkR(m_rng.next());
        l = (m_rainHiL(pl) - m_rainLo(pl)) * 0.9f;
        r = (m_rainHiR(pr) - m_rainLoR(pr)) * 0.9f;

        if (m_rng.unit() < 55.0f / m_sr) {
            for (Drop &d : m_drops) {
                if (d.env < 1e-3f) {
                    d.amp = 0.04f + m_rng.unit() * m_rng.unit() * 0.22f;
                    d.freq = 1800.0f + m_rng.unit() * 3200.0f;
                    d.phase = 0;
                    d.env = 1;
                    d.decay = std::exp(-1.0f / ((0.002f + m_rng.unit() * 0.008f) * m_sr));
                    d.pan = m_rng.unit();
                    break;
                }
            }
        }
        for (Drop &d : m_drops) {
            if (d.env < 1e-3f)
                continue;
            d.phase += float(kTau) * d.freq / m_sr;
            d.freq *= 1.00008f;
            const float v = std::sin(d.phase) * d.env * d.amp;
            d.env *= d.decay;
            l += v * (1 - d.pan);
            r += v * d.pan;
        }
    }

    float wind()
    {
        const float centre = 220.0f + 620.0f * m_windDrift.next(m_rng, m_sr * 3, 0.00002f);
        const float f = 2.0f * std::sin(float(kTau / 2) * centre / m_sr);
        const float body = m_windSvf(m_brownWind(m_rng.next()), f, 0.45f);
        const float gust = 0.35f + 0.65f * m_gustDrift.next(m_rng, m_sr * 4, 0.00003f);
        return body * gust * 2.6f;
    }

    float fire()
    {
        const float rumble = m_fireRumble(m_brownFire(m_rng.next())) * 1.1f;
        if (m_rng.unit() < 9.0f / m_sr) {
            m_crackleEnv = 0.25f + m_rng.unit() * 0.75f;
            m_crackleDecay = std::exp(-1.0f / ((0.0008f + m_rng.unit() * 0.004f) * m_sr));
        }
        if (m_rng.unit() < 0.7f / m_sr) {
            m_crackleEnv = 1.4f;
            m_crackleDecay = std::exp(-1.0f / (0.012f * m_sr));
        }
        float crackle = 0;
        if (m_crackleEnv > 1e-3f) {
            const float n = m_rng.next() * m_crackleEnv;
            crackle = n - m_fireHp(n);
            m_crackleEnv *= m_crackleDecay;
        }
        return rumble + crackle * 0.5f;
    }

    void waves(float &l, float &r)
    {
        m_wavePhase += 1.0f / (m_wavePeriod * m_sr);
        if (m_wavePhase >= 1.0f) {
            m_wavePhase -= 1.0f;
            m_wavePeriod = 7.0f + m_rng.unit() * 5.0f;
        }
        const float sw = std::sin(float(kTau / 2) * m_wavePhase);
        const float env = sw * sw * (1.2f - m_wavePhase * 0.6f);
        if (++m_waveTick >= 64) {
            m_waveTick = 0;
            m_waveL.set(250 + 2400 * env, m_sr);
            m_waveR.set(260 + 2300 * env, m_sr);
        }
        const float g = 0.15f + 1.1f * env;
        l = m_waveL(m_pinkWL(m_rng.next())) * g * 1.4f;
        r = m_waveR(m_pinkWR(m_rng.next())) * g * 1.4f;
    }

    float cricket(int idx, float carrier, float period)
    {
        float &t = m_cricketT[idx];
        t += 1.0f / m_sr;
        if (t > period)
            t -= period;
        // Three pulses of 18 ms, 36 ms apart.
        const float pulse = 0.036f, width = 0.018f;
        const int n = int(t / pulse);
        if (n >= 3)
            return 0;
        const float u = (t - n * pulse) / width;
        if (u > 1)
            return 0;
        m_cricketPhase[idx] += float(kTau) * carrier / m_sr;
        return std::sin(m_cricketPhase[idx]) * std::sin(float(kTau / 2) * u);
    }

    void night(float &l, float &r)
    {
        const float bed = m_nightBed(m_pinkN(m_rng.next())) * 0.25f;
        const float a = cricket(0, 4400, 0.83f) * 0.06f;
        const float b = cricket(1, 4750, 1.07f) * 0.045f;
        l = bed + a * 0.8f + b * 0.3f;
        r = bed + a * 0.3f + b * 0.8f;
    }

    float clock()
    {
        m_clockT += 1.0f / m_sr;
        if (m_clockT >= 1.0f) {
            m_clockT -= 1.0f;
            m_tock = !m_tock;
            m_clickEnv = 1;
            m_clickPhase = 0;
        }
        if (m_clickEnv < 1e-4f)
            return 0;
        const float noise = m_rng.next();
        const float click = (noise - m_clickHp(noise)) * m_clickEnv;
        m_clickPhase += float(kTau) * (m_tock ? 1900.0f : 2250.0f) / m_sr;
        const float ping = std::sin(m_clickPhase) * m_clickEnv;
        m_clickEnv *= std::exp(-1.0f / (0.004f * m_sr));
        return (click * 0.5f + ping * 0.25f) * 0.9f;
    }

    float chime()
    {
        if (chimeRequest.exchange(false))
            m_bellT = 0;
        if (m_bellT < 0 || m_bellT > 4)
            return 0;
        static const float ratio[] = {1.0f, 2.76f, 5.40f, 8.93f};
        static const float amp[] = {1.0f, 0.45f, 0.22f, 0.1f};
        static const float tau[] = {2.0f, 1.1f, 0.5f, 0.25f};
        float v = 0;
        for (int i = 0; i < 4; ++i)
            v += amp[i] * std::exp(-m_bellT / tau[i]) * std::sin(float(kTau) * 523.25f * ratio[i] * m_bellT);
        m_bellT += 1.0f / m_sr;
        return v * 0.12f;
    }

    const int m_sr;
    const bool m_float;
    Rng m_rng;
    float m_gain[Ambience::SourceCount] = {};
    float m_master = 0.7f;

    Pink m_pinkL, m_pinkR, m_pinkWL, m_pinkWR, m_pinkN;
    Brown m_brownWind, m_brownFire, m_brownHush;
    OnePole m_rainLo, m_rainLoR, m_rainHiL, m_rainHiR, m_fireRumble, m_fireHp, m_hushLp, m_nightBed, m_waveL, m_waveR,
        m_clickHp;
    Svf m_windSvf;
    Drift m_windDrift, m_gustDrift;
    Drop m_drops[24];
    float m_crackleEnv = 0, m_crackleDecay = 0;
    float m_wavePhase = 0, m_wavePeriod = 9;
    int m_waveTick = 0;
    float m_cricketT[2] = {0, 0.4f}, m_cricketPhase[2] = {0, 0};
    float m_clockT = 0, m_clickEnv = 0, m_clickPhase = 0;
    bool m_tock = false;
    float m_bellT = -1;
};

// ------------------------------------------------------------------ Ambience

Ambience &Ambience::instance()
{
    static Ambience a;
    return a;
}

QString Ambience::name(int source)
{
    switch (source) {
    case Rain: return QStringLiteral("Rain");
    case Wind: return QStringLiteral("Wind");
    case Fire: return QStringLiteral("Hearth");
    case Waves: return QStringLiteral("Shore");
    case Night: return QStringLiteral("Crickets");
    case Clock: return QStringLiteral("Clock");
    default: return QStringLiteral("Hush");
    }
}

Ambience::Ambience()
{
    QAudioFormat fmt;
    fmt.setSampleRate(44100);
    fmt.setChannelCount(2);
    fmt.setSampleFormat(QAudioFormat::Float);
    const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    bool useFloat = dev.isFormatSupported(fmt);
    if (!useFloat)
        fmt.setSampleFormat(QAudioFormat::Int16);
    m_gen = std::make_unique<AmbienceGenerator>(fmt.sampleRate(), useFloat);
    m_sink = new QAudioSink(dev, fmt, this);
    m_sink->setBufferSize(fmt.bytesForDuration(150000));

    QSettings s;
    for (int i = 0; i < SourceCount; ++i)
        m_gen->levels[i].store(s.value(QStringLiteral("ambience/%1").arg(i), 0.0).toFloat());
    m_gen->master.store(s.value("ambience/master", 0.7).toFloat());
}

Ambience::~Ambience()
{
    if (m_sink)
        m_sink->stop();
}

float Ambience::level(int source) const
{
    return m_gen->levels[qBound(0, source, SourceCount - 1)].load();
}

void Ambience::setLevel(int source, float level)
{
    m_gen->levels[qBound(0, source, SourceCount - 1)].store(qBound(0.0f, level, 1.0f));
    save();
    emit changed();
}

float Ambience::master() const
{
    return m_gen->master.load();
}

void Ambience::setMaster(float v)
{
    m_gen->master.store(qBound(0.0f, v, 1.0f));
    save();
    emit changed();
}

void Ambience::setOn(bool on)
{
    if (m_on == on)
        return;
    m_on = on;
    m_gen->sourcesOn.store(on);
    if (on) {
        ensureRunning();
    } else {
        // Let the fade-out finish before going quiet.
        QTimer::singleShot(600, this, [this] {
            if (!m_on)
                m_sink->suspend();
        });
    }
    emit changed();
}

void Ambience::ensureRunning()
{
    if (m_sink->state() == QAudio::SuspendedState)
        m_sink->resume();
    else if (m_sink->state() != QAudio::ActiveState && m_sink->state() != QAudio::IdleState)
        m_sink->start(m_gen.get());
}

void Ambience::chime()
{
    ensureRunning();
    m_gen->chimeRequest.store(true);
    if (!m_on) {
        // Play just the bell, then go quiet again.
        QTimer::singleShot(4500, this, [this] {
            if (!m_on)
                m_sink->suspend();
        });
    }
}

void Ambience::save() const
{
    QSettings s;
    for (int i = 0; i < SourceCount; ++i)
        s.setValue(QStringLiteral("ambience/%1").arg(i), double(m_gen->levels[i].load()));
    s.setValue("ambience/master", double(m_gen->master.load()));
}
