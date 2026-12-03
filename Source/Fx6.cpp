// =============================================================================
//  RENASOUND effects, sixth set: GUITAR & BASS pedals
//    Tremolo        the amp's pulse: sine, triangle, square or harmonic (lows and highs in turn), pan in stereo
//    Vibe           a photocell phaser: four uneven stages and a throbbing lamp, chorus or vibrato
//    Octaver        one and two octaves below (tracked from the note you play) and one above
//    Pitch Shifter  bend with a pedal, add a harmony a set interval away, or a detuned double
//    Spring Reverb  the drip and boing of an amp's spring tank
//    Sustainer      a squeeze-box compressor for long, even notes
//    Acoustic       an electric guitar made to sound like an acoustic: body, top and 12-string
//    Bass Driver    a bass DI with drive, blend and a three-band EQ
//    Analog Delay   dark, warm repeats that wobble and run away
//    Swell          fades every note in, like a violin or a volume pedal
//    Graphic EQ     seven bands for guitar and bass
// =============================================================================
#include "Effects.h"
#include "DspHelpers.h"
#include "UI/Faceplate.h"
#include "UI/GearKit.h"
#include <complex>

namespace rs
{

using namespace facekit;

namespace
{
    std::unique_ptr<juce::AudioParameterChoice> choiceP (const char* id, const char* name, const juce::StringArray& items, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def);
    }

    const juce::StringArray syncNames { "Free", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" };
    double syncBeats (int i)
    {
        static const double beats[] { 0, 16, 8, 4, 2, 1, 0.5, 0.25, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 };
        return beats[juce::jlimit (0, 11, i)];
    }

    inline float onePoleK (float hz, double sr) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (hz, (float) sr * 0.45f) / (float) sr); }
    inline float dbGain (float db) { return std::pow (10.0f, db / 20.0f); }

    inline float readCubic (const std::vector<float>& buf, int writePos, double delay)
    {
        const int size = (int) buf.size();
        double rp = writePos - delay;
        while (rp < 0) rp += size;
        const int i1 = (int) rp;
        const float f = (float) (rp - i1);
        const float y0 = buf[(size_t) ((i1 - 1 + size) % size)], y1 = buf[(size_t) (i1 % size)],
                    y2 = buf[(size_t) ((i1 + 1) % size)], y3 = buf[(size_t) ((i1 + 2) % size)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    // how loud a biquad is at f
    double biquadMag (const BiquadCoefs& c, double f, double sr)
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2 * w);
        return std::abs ((c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2));
    }

    // the LFO rate: free in Hz, or locked to the song
    struct SyncedLfo
    {
        double phase = 0;
        double step (BuiltinFx& fx, double hz, int sync, double sr, std::optional<double> ppq, double bpm)
        {
            if (sync > 0)
            {
                const double beats = syncBeats (sync);
                hz = bpm / 60.0 / beats;
                if (ppq) phase = std::fmod (*ppq / beats, 1.0);
            }
            juce::ignoreUnused (fx);
            return hz / sr;
        }
    };

    // a granular pitch shifter: two overlapping read heads sliding through a short delay
    struct Shifter
    {
        std::vector<float> buf;
        int pos = 0;
        double p = 0;
        void prepare (double sr) { buf.assign ((size_t) (sr * 0.25) + 8, 0.0f); pos = 0; p = 0; }
        float process (float x, double ratio, double winSamples)
        {
            buf[(size_t) pos] = x;
            p += (1.0 - ratio) / winSamples;
            p -= std::floor (p);
            const double p2 = std::fmod (p + 0.5, 1.0);
            const float g1 = (float) std::sin (juce::MathConstants<double>::pi * p);
            const float g2 = (float) std::sin (juce::MathConstants<double>::pi * p2);
            const float out = readCubic (buf, pos, 2.0 + p * winSamples) * g1 * g1 + readCubic (buf, pos, 2.0 + p2 * winSamples) * g2 * g2;
            pos = (pos + 1) % (int) buf.size();
            return out;
        }
    };
}

// =============================================================================
//  TREMOLO
// =============================================================================
class TremoloFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    TremoloFx() : BuiltinFx ("tremolo", "Tremolo", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("shape", "Shape", { "Sine", "Triangle", "Square", "Harmonic" }, 0));
        l.add (floatParam ("rate", "Rate", skewed (0.1f, 20, 4), 5, "Hz"));
        l.add (choiceP ("sync", "Sync", syncNames, 0));
        l.add (floatParam ("depth", "Depth", Range (0, 100), 60, "%"));
        l.add (floatParam ("stereo", "Stereo", Range (0, 180), 0, "deg"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; lfo.phase = 0; lp[0] = lp[1] = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const int shape = (int) param ("shape");
        const float depth = param ("depth") * 0.01f, lvl = dbGain (param ("level"));
        const double st = param ("stereo") / 360.0;
        const double dph = lfo.step (*this, param ("rate"), (int) param ("sync"), currentSampleRate, getPpq(), getBpm());
        const float k = onePoleK (700.0f, currentSampleRate);
        float w0 = 0;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < chans; ++c)
            {
                const double ph = std::fmod (lfo.phase + (c == 1 ? st : 0.0), 1.0);
                float w;
                switch (shape)
                {
                    case 1:  w = (float) (ph < 0.5 ? ph * 2 : 2 - ph * 2); break;
                    case 2:  w = 0.5f + 0.5f * std::tanh (6.0f * (float) std::sin (ph * juce::MathConstants<double>::twoPi)); break;
                    default: w = 0.5f - 0.5f * (float) std::cos (ph * juce::MathConstants<double>::twoPi); break;
                }
                const float x = b.getSample (c, i);
                float y;
                if (shape == 3)
                {
                    lp[c] += k * (x - lp[c]);
                    const float hi = x - lp[c];
                    y = lp[c] * (1.0f - depth * w) + hi * (1.0f - depth * (1.0f - w));
                }
                else y = x * (1.0f - depth * w);
                b.setSample (c, i, y * lvl);
                if (c == 0) w0 = w;
            }
            lfo.phase += dph; if (lfo.phase >= 1.0) lfo.phase -= 1.0;
        }
        if (historyTick (n)) pushHistory (1.0f - depth * w0);
        measureOut (b);
    }
private:
    SyncedLfo lfo;
    float lp[2] {};
};

// =============================================================================
//  VIBE (photocell phaser)
// =============================================================================
class VibeFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    VibeFx() : BuiltinFx ("vibe", "Vibe", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("mode", "Mode", { "Chorus", "Vibrato" }, 0));
        l.add (floatParam ("rate", "Speed", skewed (0.2f, 12, 3), 2, "Hz"));
        l.add (choiceP ("sync", "Sync", syncNames, 0));
        l.add (floatParam ("intensity", "Intensity", Range (0, 100), 70, "%"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr; lfo.phase = 0; cell = 0.5f;
        for (auto& ch : z) for (auto& v : ch) v = 0;
    }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const bool vib = param ("mode") > 0.5f;
        const float inten = param ("intensity") * 0.01f, lvl = dbGain (param ("level"));
        const double dph = lfo.step (*this, param ("rate"), (int) param ("sync"), currentSampleRate, getPpq(), getBpm());
        static const float base[4] { 90.0f, 280.0f, 1000.0f, 3200.0f };
        const float up = onePoleK (40.0f, currentSampleRate), down = onePoleK (12.0f, currentSampleRate);
        float a[4] {};
        for (int i = 0; i < n; ++i)
        {
            // the lamp follows the LFO; the photocell lags behind, quicker to brighten than to darken
            const float lamp = 0.5f - 0.5f * (float) std::cos (lfo.phase * juce::MathConstants<double>::twoPi);
            cell += (lamp > cell ? up : down) * (lamp - cell);
            lfo.phase += dph; if (lfo.phase >= 1.0) lfo.phase -= 1.0;
            if ((i & 15) == 0)
                for (int s = 0; s < 4; ++s)
                {
                    const float f = base[s] * std::pow (2.0f, inten * 2.4f * (std::pow (cell, 1.6f) - 0.4f));
                    const float t = std::tan (juce::MathConstants<float>::pi * juce::jmin (f, (float) currentSampleRate * 0.45f) / (float) currentSampleRate);
                    a[s] = (t - 1.0f) / (t + 1.0f);
                }
            for (int c = 0; c < chans; ++c)
            {
                const float x = b.getSample (c, i);
                float y = x;
                for (int s = 0; s < 4; ++s)
                {
                    const float o = a[s] * y + z[c][s];
                    z[c][s] = y - a[s] * o;
                    y = o;
                }
                y *= 1.0f - 0.15f * inten * cell;   // the throb
                b.setSample (c, i, (vib ? y : 0.5f * (x + y)) * lvl * (vib ? 1.0f : 1.2f));
            }
        }
        if (historyTick (n)) pushHistory (cell);
        measureOut (b);
    }
private:
    SyncedLfo lfo;
    float cell = 0.5f;
    float z[2][4] {};
};

// =============================================================================
//  OCTAVER
// =============================================================================
class OctaverFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    OctaverFx() : BuiltinFx ("octaver", "Octaver", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (floatParam ("dry", "Direct", Range (0, 100), 100, "%"));
        l.add (floatParam ("sub1", "Oct -1", Range (0, 100), 70, "%"));
        l.add (floatParam ("sub2", "Oct -2", Range (0, 100), 0, "%"));
        l.add (floatParam ("up", "Oct +1", Range (0, 100), 0, "%"));
        l.add (floatParam ("tone", "Tone", skewed (100, 3000, 600), 700, "Hz"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; for (auto& s : st) s = {}; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const float dry = param ("dry") * 0.01f, s1 = param ("sub1") * 0.01f, s2 = param ("sub2") * 0.01f, upA = param ("up") * 0.015f;
        const float lvl = dbGain (param ("level"));
        const float kTrack = onePoleK (450.0f, sr), kTone = onePoleK (param ("tone"), sr), kDc = onePoleK (80.0f, sr);
        const float att = onePoleK (300.0f, sr), rel = onePoleK (12.0f, sr);
        for (int c = 0; c < chans; ++c)
        {
            auto& s = st[c];
            for (int i = 0; i < n; ++i)
            {
                const float x = b.getSample (c, i);
                // follow the note: a smoothed copy, and how loud it is
                s.t1 += kTrack * (x - s.t1);
                s.t2 += kTrack * (s.t1 - s.t2);
                const float ax = std::abs (x);
                s.env += (ax > s.env ? att : rel) * (ax - s.env);
                const float te = std::abs (s.t2);
                s.tenv += (te > s.tenv ? att : rel) * (te - s.tenv);
                const float h = 0.15f * s.tenv;
                // a flip-flop that changes on every upward crossing: half the frequency; another on that: a quarter
                if (! s.high && s.t2 > h)
                {
                    s.high = true;
                    s.ff1 = -s.ff1;
                    if (s.ff1 > 0) s.ff2 = -s.ff2;
                }
                else if (s.high && s.t2 < -h) s.high = false;
                float sub = s1 * s.ff1 * s.env + s2 * s.ff2 * s.env;
                s.l1 += kTone * (sub - s.l1);
                s.l2 += kTone * (s.l1 - s.l2);
                // an octave up: the wave folded at zero
                s.dc += kDc * (ax - s.dc);
                const float upSig = (ax - s.dc) * upA;
                b.setSample (c, i, (dry * x + s.l2 + upSig) * lvl);
            }
        }
        if (historyTick (n)) pushHistory (st[0].ff1 > 0 ? 0.8f : 0.2f);
        measureOut (b);
    }
private:
    struct St { float t1 = 0, t2 = 0, env = 0, tenv = 0, l1 = 0, l2 = 0, dc = 0, ff1 = 1, ff2 = 1; bool high = false; };
    St st[2];
};

// =============================================================================
//  PITCH SHIFTER: bend, harmony, detune
// =============================================================================
class PitchPedalFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    PitchPedalFx() : BuiltinFx ("pitchpedal", "Pitch Shifter", layout()) {}
    double getTailLengthSeconds() const override { return 0.1; }
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("mode", "Mode", { "Bend", "Harmony", "Detune" }, 1));
        l.add (floatParam ("pitch", "Interval", Range (-24, 24, 1), 12, "st"));
        l.add (floatParam ("pedal", "Pedal", Range (0, 100), 100, "%"));
        l.add (floatParam ("detune", "Detune", Range (0, 50), 12, "ct"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 50, "%"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; for (auto& s : sh) s.prepare (sr); semis = -1000; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const int mode = (int) param ("mode");
        const float mix = param ("mix") * 0.01f, lvl = dbGain (param ("level"));
        const float target = mode == 0 ? param ("pitch") * param ("pedal") * 0.01f : param ("pitch");
        if (semis < -999) semis = target;
        const double win = currentSampleRate * (mode == 2 ? 0.025 : 0.045);
        const float glide = onePoleK (6.0f, currentSampleRate);
        const float cents = param ("detune");
        for (int i = 0; i < n; ++i)
        {
            semis += glide * (target - semis);
            for (int c = 0; c < chans; ++c)
            {
                const float x = b.getSample (c, i);
                float y;
                if (mode == 2)
                {
                    const double r = std::pow (2.0, (c == 0 ? cents : -cents) / 1200.0);
                    y = x * (1.0f - 0.5f * mix) + sh[c].process (x, r, win) * mix;
                }
                else
                {
                    const float s = sh[c].process (x, std::pow (2.0, semis / 12.0), win);
                    y = mode == 0 ? s : x + s * mix;
                }
                b.setSample (c, i, y * lvl);
            }
        }
        if (historyTick (n)) pushHistory (0.5f + semis / 48.0f);
        measureOut (b);
    }
private:
    Shifter sh[2];
    float semis = -1000;
};

// =============================================================================
//  SPRING REVERB
// =============================================================================
class SpringFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    SpringFx() : BuiltinFx ("spring", "Spring Reverb", layout()) {}
    double getTailLengthSeconds() const override { return 6.0; }
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (floatParam ("dwell", "Dwell", Range (0, 100), 50, "%"));
        l.add (floatParam ("decay", "Decay", skewed (0.5f, 6, 2), 2.5f, "s"));
        l.add (floatParam ("tension", "Tension", Range (0, 100), 50, "%"));
        l.add (floatParam ("tone", "Tone", skewed (1500, 10000, 4000), 4500, "Hz"));
        l.add (floatParam ("drip", "Drip", Range (0, 100), 40, "%"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 35, "%"));
        return l;
    }
    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& s : sp) { s.buf.assign ((size_t) (sr * 0.08) + 8, 0.0f); s = Spring { s.buf }; }
        pos = 0; lfo = 0;
    }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const float dwell = 0.5f + param ("dwell") * 0.03f, mix = param ("mix") * 0.01f, drip = param ("drip") * 0.025f;
        const float tension = param ("tension") * 0.01f;
        const float apA = 0.5f + tension * 0.25f;                          // more tension: more chirp
        const float baseMs = 26.0f + (1.0f - tension) * 14.0f;
        const float kTone = onePoleK (param ("tone"), sr), kPre = onePoleK (250.0f, sr), kDrip = onePoleK (1500.0f, sr);
        const float decay = param ("decay");
        const int size = (int) sp[0].buf.size();
        float lvl = 0;
        for (int i = 0; i < n; ++i)
        {
            lfo += 0.7 / sr; if (lfo >= 1.0) lfo -= 1.0;
            for (int c = 0; c < chans; ++c)
            {
                auto& s = sp[c];
                const float x = b.getSample (c, i);
                s.pre += kPre * (x - s.pre);
                const float in = std::tanh ((x - s.pre) * dwell);           // the driver coil, pushed by the dwell
                const float ms = baseMs + (c == 1 ? 3.1f : 0.0f) + 0.3f * (float) std::sin (lfo * juce::MathConstants<double>::twoPi + c);
                const double d = juce::jlimit (2.0, (double) size - 4, ms * 0.001 * sr);
                const float fb = std::pow (10.0f, -3.0f * ms * 0.001f / decay);
                float y = readCubic (s.buf, pos, d);
                // the spring: dispersion (the chirp), losses in the highs
                float v = in + y * fb;
                for (int k = 0; k < 12; ++k)
                {
                    const float o = -apA * v + s.ap[k];
                    s.ap[k] = v + apA * o;
                    v = o;
                }
                s.lp += kTone * (v - s.lp);
                s.buf[(size_t) pos] = s.lp;
                s.dr += kDrip * (y - s.dr);
                const float wet = y + drip * (y - s.dr);
                b.setSample (c, i, x * (1.0f - mix) + wet * mix * 0.8f);
                if (c == 0) lvl = juce::jmax (lvl, std::abs (wet));
            }
            pos = (pos + 1) % size;
        }
        if (historyTick (n)) pushHistory (juce::jmin (1.0f, lvl));
        measureOut (b);
    }
private:
    struct Spring
    {
        std::vector<float> buf;
        float ap[12] {}, lp = 0, pre = 0, dr = 0;
    };
    Spring sp[2];
    int pos = 0;
    double lfo = 0;
};

// =============================================================================
//  SUSTAINER (compressor pedal)
// =============================================================================
class SustainerFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    SustainerFx() : BuiltinFx ("sustainer", "Sustainer", layout()) { meterLabel = "Squeeze"; }
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("attack", "Attack", { "Fast", "Slow" }, 0));
        l.add (floatParam ("sustain", "Sustain", Range (0, 100), 50, "%"));
        l.add (floatParam ("tone", "Tone", Range (-100, 100), 0, "%"));
        l.add (floatParam ("blend", "Blend", Range (0, 100), 100, "%"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; env = 0; gr = 0; lp[0] = lp[1] = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const float thr = -10.0f - param ("sustain") * 0.4f, ratio = 8.0f;
        const float makeup = -thr * (1.0f - 1.0f / ratio) * 0.4f;
        const float att = onePoleK (param ("attack") > 0.5f ? 25.0f : 400.0f, sr), rel = onePoleK (4.0f, sr), sm = onePoleK (200.0f, sr);
        const float t = param ("tone") * 0.01f, blend = param ("blend") * 0.01f, lvl = dbGain (param ("level"));
        const float kSplit = onePoleK (1000.0f, sr);
        const float loG = 1.0f - juce::jmax (0.0f, t) * 0.5f, hiG = 1.0f + t * 0.8f;
        for (int i = 0; i < n; ++i)
        {
            float peak = 0;
            for (int c = 0; c < chans; ++c) peak = juce::jmax (peak, std::abs (b.getSample (c, i)));
            env += (peak > env ? att : rel) * (peak - env);
            const float eDb = juce::Decibels::gainToDecibels (env, -100.0f);
            const float want = eDb > thr ? (thr + (eDb - thr) / ratio) - eDb : 0.0f;
            gr += sm * (want - gr);
            const float g = dbGain (gr + makeup);
            for (int c = 0; c < chans; ++c)
            {
                const float x = b.getSample (c, i);
                lp[c] += kSplit * (x - lp[c]);
                const float shaped = lp[c] * loG + (x - lp[c]) * juce::jmax (0.0f, hiG);
                b.setSample (c, i, (x * (1.0f - blend) + shaped * g * blend) * lvl);
            }
        }
        meterValue = -gr;
        if (historyTick (n)) pushHistory (juce::jlimit (0.0f, 1.0f, -gr / 30.0f));
        measureOut (b);
    }
private:
    float env = 0, gr = 0, lp[2] {};
};

// =============================================================================
//  ACOUSTIC (electric to acoustic)
// =============================================================================
class AcousticFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    AcousticFx() : BuiltinFx ("acoustic", "Acoustic", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("body", "Body", { "Dreadnought", "Jumbo", "Small body", "Nylon", "12-string" }, 0));
        l.add (floatParam ("size", "Size", Range (-100, 100), 0, "%"));
        l.add (floatParam ("reso", "Body", Range (0, 100), 60, "%"));
        l.add (floatParam ("top", "Top", Range (-100, 100), 0, "%"));
        l.add (floatParam ("stereo", "Stereo", Range (0, 100), 30, "%"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 100, "%"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& f : flt) f.reset();
        for (auto& s : oct) s.prepare (sr);
        haas.assign ((size_t) (sr * 0.03) + 8, 0.0f); hpos = 0;
        lastKey = {};
        flt[0].c.b0 = 1.0;
        updateFilters();
    }
    void releaseResources() override {}

    bool hasResponseCurve() const override { return true; }
    double getMagnitudeForFrequency (double f) const override
    {
        double m = 1;
        for (auto& b : flt) m *= biquadMag (b.c, f, currentSampleRate);
        return m;
    }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        updateFilters();
        const int body = (int) param ("body");
        const float mix = param ("mix") * 0.01f, lvl = dbGain (param ("level"));
        const double haasD = juce::jmax (1.0, param ("stereo") * 0.004 * 0.001 * currentSampleRate * 4.0);
        const int hs = (int) haas.size();
        for (int i = 0; i < n; ++i)
        {
            float outs[2] {};
            for (int c = 0; c < chans; ++c)
            {
                const float x = b.getSample (c, i);
                float y = x;
                for (auto& f : flt) y = f.process (y, c);
                if (body == 4) y += 0.35f * oct[c].process (y, 2.0, currentSampleRate * 0.03);   // the octave strings
                outs[c] = y;
            }
            // a little space between the sides, like a pair of mics
            if (chans == 2)
            {
                haas[(size_t) hpos] = outs[1];
                outs[1] = readCubic (haas, hpos, haasD);
                hpos = (hpos + 1) % hs;
            }
            for (int c = 0; c < chans; ++c) b.setSample (c, i, (b.getSample (c, i) * (1.0f - mix) + outs[c] * mix) * lvl);
        }
        measureOut (b);
    }
private:
    std::array<Biquad, 6> flt;
    Shifter oct[2];
    std::vector<float> haas;
    int hpos = 0;
    std::array<float, 4> lastKey {};

    void updateFilters()
    {
        const std::array<float, 4> key { param ("body"), param ("size"), param ("reso"), param ("top") };
        if (key == lastKey && flt[0].c.b0 != 1.0) return;
        lastKey = key;
        struct B { double f1, f2, fs, top, lp; };
        static const B bodies[] { { 100, 210, 650, 2, 14000 }, { 88, 180, 550, 1, 14000 }, { 140, 260, 800, 3, 15000 },
                                  { 110, 220, 700, -4, 7500 }, { 105, 215, 650, 4, 16000 } };
        const auto& bd = bodies[juce::jlimit (0, 4, (int) key[0])];
        const double scale = std::pow (2.0, -key[1] / 100.0 * 0.5);
        const double r = key[2] / 100.0, sr = currentSampleRate;
        using T = BiquadCoefs::Type;
        flt[0].c = BiquadCoefs::make (T::HighPass, sr, 60, 0.7, 0);
        flt[1].c = BiquadCoefs::make (T::Peak, sr, bd.f1 * scale, 2.2, r * 9.0);
        flt[2].c = BiquadCoefs::make (T::Peak, sr, bd.f2 * scale, 2.0, r * 6.0);
        flt[3].c = BiquadCoefs::make (T::Peak, sr, bd.fs * scale, 0.9, -r * 7.0);
        flt[4].c = BiquadCoefs::make (T::HighShelf, sr, 3500, 0.7, bd.top + key[3] * 0.06);
        flt[5].c = BiquadCoefs::make (T::LowPass, sr, bd.lp, 0.7, 0);
    }
};

// =============================================================================
//  BASS DRIVER
// =============================================================================
class BassDriverFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    BassDriverFx() : BuiltinFx ("bassdriver", "Bass Driver", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (floatParam ("drive", "Drive", Range (0, 100), 35, "%"));
        l.add (floatParam ("blend", "Blend", Range (0, 100), 70, "%"));
        l.add (floatParam ("bass", "Bass", Range (-12, 12), 3, "dB"));
        l.add (floatParam ("mid", "Mid", Range (-12, 12), 0, "dB"));
        l.add (floatParam ("midfreq", "Mid Freq", skewed (200, 3000, 800), 800, "Hz"));
        l.add (floatParam ("treble", "Treble", Range (-12, 12), 2, "dB"));
        l.add (floatParam ("presence", "Presence", Range (0, 100), 30, "%"));
        l.add (floatParam ("level", "Level", Range (-24, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; for (auto& f : flt) f.reset(); lastKey = {}; lastKey[5] = -1; updateFilters(); }
    void releaseResources() override {}
    bool hasResponseCurve() const override { return true; }
    double getMagnitudeForFrequency (double f) const override
    {
        double m = 1;
        for (size_t k = 3; k < flt.size(); ++k) m *= biquadMag (flt[k].c, f, currentSampleRate);
        return m;
    }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        updateFilters();
        const float drive = param ("drive") * 0.01f, blend = param ("blend") * 0.01f, lvl = dbGain (param ("level"));
        const float g = dbGain (drive * 36.0f);
        const float comp = 1.0f / (1.0f + drive * 1.5f);
        const float bias = 0.15f, tb = std::tanh (bias);
        float driven = 0;
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < n; ++i)
            {
                float x = flt[0].process (b.getSample (c, i), c);
                float y = (std::tanh (g * x + bias) - tb) * comp * 0.8f;
                y = flt[1].process (y, c);   // the speaker
                y = flt[2].process (y, c);   // presence
                float o = x * (1.0f - blend) + y * blend;
                for (size_t k = 3; k < flt.size(); ++k) o = flt[k].process (o, c);
                b.setSample (c, i, o * lvl);
                if (c == 0) driven = juce::jmax (driven, std::abs (y));
            }
        if (historyTick (n)) pushHistory (juce::jmin (1.0f, driven));
        measureOut (b);
    }
private:
    std::array<Biquad, 6> flt;
    std::array<float, 6> lastKey {};
    void updateFilters()
    {
        const std::array<float, 6> key { param ("bass"), param ("mid"), param ("midfreq"), param ("treble"), param ("presence"), 1 };
        if (key == lastKey) return;
        lastKey = key;
        using T = BiquadCoefs::Type;
        const double sr = currentSampleRate;
        flt[0].c = BiquadCoefs::make (T::HighPass, sr, 30, 0.7, 0);
        flt[1].c = BiquadCoefs::make (T::LowPass, sr, 3500 + key[4] * 30.0, 0.8, 0);
        flt[2].c = BiquadCoefs::make (T::Peak, sr, 3000, 1.0, key[4] * 0.08);
        flt[3].c = BiquadCoefs::make (T::LowShelf, sr, 100, 0.7, key[0]);
        flt[4].c = BiquadCoefs::make (T::Peak, sr, key[2], 0.9, key[1]);
        flt[5].c = BiquadCoefs::make (T::HighShelf, sr, 2500, 0.7, key[3]);
    }
};

// =============================================================================
//  ANALOG DELAY
// =============================================================================
class AnalogDelayFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    AnalogDelayFx() : BuiltinFx ("analogdelay", "Analog Delay", layout()) {}
    double getTailLengthSeconds() const override { return 8.0; }
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (floatParam ("time", "Time", skewed (20, 1200, 300), 350, "ms"));
        l.add (choiceP ("sync", "Sync", syncNames, 0));
        l.add (floatParam ("repeats", "Repeats", Range (0, 110), 40, "%"));
        l.add (floatParam ("tone", "Tone", skewed (800, 8000, 2500), 2800, "Hz"));
        l.add (floatParam ("mod", "Mod", Range (0, 100), 25, "%"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 35, "%"));
        return l;
    }
    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : buf) v.assign ((size_t) (sr * 2.6) + 8, 0.0f);
        pos = 0; lfo = 0; smoothed = -1;
        for (auto& s : st) s = {};
    }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const int sync = (int) param ("sync");
        double ms = param ("time");
        if (sync > 0) ms = juce::jmin (2400.0, syncBeats (sync) * 60.0 / getBpm() * 1000.0);
        const float fb = param ("repeats") * 0.01f, mix = param ("mix") * 0.01f;
        const float modMs = param ("mod") * 0.01f * 2.5f;
        const float kTone = onePoleK (param ("tone"), sr), kHp = onePoleK (120.0f, sr);
        const int size = (int) buf[0].size();
        float lvl = 0;
        if (smoothed < 0) smoothed = ms;
        for (int i = 0; i < n; ++i)
        {
            smoothed += 0.0004 * (ms - smoothed);   // turning the time knob glides the pitch, like the real thing
            lfo += 0.6 / sr; if (lfo >= 1.0) lfo -= 1.0;
            for (int c = 0; c < chans; ++c)
            {
                auto& s = st[c];
                const double m = modMs * std::sin ((lfo + c * 0.25) * juce::MathConstants<double>::twoPi);
                const double d = juce::jlimit (2.0, (double) size - 4, (smoothed + m) * 0.001 * sr);
                const float x = b.getSample (c, i);
                const float y = readCubic (buf[(size_t) c], pos, d);
                s.l1 += kTone * (y - s.l1);
                s.l2 += kTone * (s.l1 - s.l2);
                s.hp += kHp * (s.l2 - s.hp);
                const float wet = s.l2 - s.hp;
                buf[(size_t) c][(size_t) pos] = x + std::tanh (wet * fb * 1.05f);
                b.setSample (c, i, x + wet * mix * 1.3f);
                if (c == 0) lvl = juce::jmax (lvl, std::abs (wet));
            }
            pos = (pos + 1) % size;
        }
        if (historyTick (n)) pushHistory (juce::jmin (1.0f, lvl));
        measureOut (b);
    }
private:
    std::array<std::vector<float>, 2> buf;
    struct St { float l1 = 0, l2 = 0, hp = 0; };
    St st[2];
    int pos = 0;
    double lfo = 0, smoothed = -1;
};

// =============================================================================
//  SWELL (auto volume)
// =============================================================================
class SwellFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    SwellFx() : BuiltinFx ("swell", "Swell", layout()) {}
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (floatParam ("sens", "Threshold", Range (-60, -10), -40, "dB"));
        l.add (floatParam ("rise", "Rise", skewed (20, 3000, 400), 400, "ms"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 100, "%"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; env = 0; g = 0; quiet = true; quietFor = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const float thr = param ("sens"), mix = param ("mix") * 0.01f;
        const float step = 1.0f / (float) (param ("rise") * 0.001 * sr);
        const float att = onePoleK (500.0f, sr), rel = onePoleK (30.0f, sr), fade = onePoleK (20.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            float peak = 0;
            for (int c = 0; c < chans; ++c) peak = juce::jmax (peak, std::abs (b.getSample (c, i)));
            env += (peak > env ? att : rel) * (peak - env);
            const float eDb = juce::Decibels::gainToDecibels (env, -100.0f);
            // a new note after a pause starts from silence and rises
            if (eDb > thr) { if (quiet) { quiet = false; g = juce::jmin (g, 0.02f); } quietFor = 0; }
            else if (eDb < thr - 6.0f && ++quietFor > (int) (sr * 0.04)) quiet = true;
            if (quiet) g -= fade * g;
            else g = juce::jmin (1.0f, g + step);
            const float gg = g * g * (3.0f - 2.0f * g);   // an S-curve, so the swell feels natural
            for (int c = 0; c < chans; ++c)
            {
                const float x = b.getSample (c, i);
                b.setSample (c, i, x * (1.0f - mix) + x * gg * mix);
            }
        }
        if (historyTick (n)) pushHistory (g);
        measureOut (b);
    }
private:
    float env = 0, g = 0;
    bool quiet = true;
    int quietFor = 0;
};

// =============================================================================
//  GRAPHIC EQ (seven bands)
// =============================================================================
class GuitarEqFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    GuitarEqFx() : BuiltinFx ("guitareq", "Graphic EQ", layout()) {}
    static constexpr double freqs[7] { 100, 200, 400, 800, 1600, 3200, 6400 };
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        static const char* ids[7] { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
        static const char* names[7] { "100", "200", "400", "800", "1.6k", "3.2k", "6.4k" };
        for (int k = 0; k < 7; ++k) l.add (floatParam (ids[k], names[k], Range (-15, 15), 0, "dB"));
        l.add (floatParam ("level", "Level", Range (-12, 12), 0, "dB"));
        return l;
    }
    void prepareToPlay (double sr, int) override { currentSampleRate = sr; for (auto& f : flt) f.reset(); lastKey = {}; lastKey[0] = 99; update(); }
    void releaseResources() override {}
    bool hasResponseCurve() const override { return true; }
    double getMagnitudeForFrequency (double f) const override
    {
        double m = 1;
        for (auto& b : flt) m *= biquadMag (b.c, f, currentSampleRate);
        return m;
    }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        update();
        const float lvl = dbGain (param ("level"));
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < n; ++i)
            {
                float y = b.getSample (c, i);
                for (auto& f : flt) y = f.process (y, c);
                b.setSample (c, i, y * lvl);
            }
        measureOut (b);
    }
private:
    std::array<Biquad, 7> flt;
    std::array<float, 7> lastKey {};
    void update()
    {
        std::array<float, 7> key;
        static const char* ids[7] { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
        for (int k = 0; k < 7; ++k) key[(size_t) k] = param (ids[k]);
        if (key == lastKey) return;
        lastKey = key;
        for (int k = 0; k < 7; ++k) flt[(size_t) k].c = BiquadCoefs::make (BiquadCoefs::Type::Peak, currentSampleRate, freqs[k], 1.1, key[(size_t) k]);
    }
};

// =============================================================================
//  One faceplate for all the pedals: a little screen, switches, knobs
// =============================================================================
class PedalFace : public EffectFace
{
public:
    struct Layout
    {
        std::vector<std::pair<const char*, const char*>> knobs;
        std::vector<const char*> switches;
        const char* combo = nullptr;       // a long choice (tempo sync) in a drop-down
        const char* screenLabel = "";
        int width = 860;
    };

    PedalFace (BuiltinFx& f, Layout l)
        : EffectFace (f, gear::skin (f.getFxId())), lay (std::move (l)), id (f.getFxId())
    {
        const auto lc = gear::ink (id);
        for (auto& [k, name] : lay.knobs) knob (k, name, lc, 60);
        for (auto* s : lay.switches) sw.push_back (choice (s));
        if (lay.combo != nullptr)
        {
            if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (fx.state.getParameter (lay.combo)))
                comboBox.addItemList (cp->choices, 1);
            comboBox.onChange = [this]
            {
                if (auto* p = fx.state.getParameter (lay.combo)) p->setValueNotifyingHost (p->convertTo0to1 ((float) comboBox.getSelectedItemIndex()));
            };
            comboBox.setSelectedItemIndex ((int) p (lay.combo), juce::dontSendNotification);
            addAndMakeVisible (comboBox);
        }
        const int rows = (int) lay.knobs.size() > 7 ? 2 : 1;
        setSize (lay.width, 40 + 12 + 150 + 14 + (lay.switches.empty() && lay.combo == nullptr ? 0 : 40) + rows * (rows > 1 ? 124 : 110) + 12);
        startTimerHz (30);
    }

    void timerCallback() override
    {
        if (lay.combo != nullptr)
        {
            const int v = (int) p (lay.combo);
            if (comboBox.getSelectedItemIndex() != v) comboBox.setSelectedItemIndex (v, juce::dontSendNotification);
            for (int i = 0; i < (int) lay.knobs.size(); ++i)
                if (juce::String (lay.knobs[(size_t) i].first) == "rate" || juce::String (lay.knobs[(size_t) i].first) == "time")
                    knobs[i]->setEnabled (v == 0);
        }
        repaint (screen);
    }

    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), id);
        const auto& sp = gear::spec (id);
        auto a = screen.toFloat();
        g.setColour (juce::Colour (0xff07090b));
        g.fillRoundedRectangle (a, 8.0f);
        auto plot = a.reduced (12, 12);
        const auto glow = sp.accent.getPerceivedBrightness() < 0.35f ? juce::Colour (0xff9fe8ff) : sp.accent;
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (int k = 1; k < 4; ++k) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * k / 4), plot.getX(), plot.getRight());

        juce::Path path;
        if (fx.hasResponseCurve())
        {
            for (double fr : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) logX (fr, plot), plot.getY(), plot.getBottom());
            for (int i = 0; i <= 240; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * i / 240.0f;
                const double db = juce::Decibels::gainToDecibels (fx.getMagnitudeForFrequency (xToLogF (x, plot)), -40.0);
                const float y = plot.getCentreY() - (float) juce::jlimit (-18.0, 18.0, db) / 18.0f * plot.getHeight() * 0.5f;
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
        }
        else
        {
            const int start = fx.historyPos.load();
            for (int i = 0; i < BuiltinFx::historySize; ++i)
            {
                const float v = juce::jlimit (0.0f, 1.0f, fx.history[(size_t) ((start + i) % BuiltinFx::historySize)].load());
                const float x = plot.getX() + plot.getWidth() * i / (float) (BuiltinFx::historySize - 1);
                const float y = plot.getBottom() - v * plot.getHeight();
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
        }
        g.setColour (glow.withAlpha (0.22f));
        g.strokePath (path, juce::PathStrokeType (6.0f));
        g.setColour (glow.brighter (0.4f));
        g.strokePath (path, juce::PathStrokeType (1.8f));
        g.setColour (glow.withAlpha (0.7f));
        g.setFont (theme::font (10.5f, true));
        g.drawText (lay.screenLabel, plot.toNearestInt().removeFromTop (14), juce::Justification::topLeft);
        gear::bezel (g, a, 8.0f);
        if (lay.combo != nullptr)
        {
            g.setColour (gear::ink (id));
            g.setFont (theme::font (11.0f, true));
            g.drawText ("SYNC", comboBox.getBounds().translated (-58, 0).withWidth (50), juce::Justification::centredRight);
        }
        // the footswitch LED
        gear::led (g, { (float) getWidth() - 36.0f, 28.0f }, sp.accent.getPerceivedBrightness() < 0.35f ? juce::Colour (0xffff3b30) : sp.accent,
                   fx.inputDb.load() > -60.0f, 11.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 12);
        r.removeFromTop (40);
        screen = r.removeFromTop (150);
        r.removeFromTop (14);
        if (! sw.empty() || lay.combo != nullptr)
        {
            auto top = r.removeFromTop (28);
            for (auto* s : sw) { s->setBounds (top.removeFromLeft (juce::jmin (90 * s->getNumChildComponents(), 420))); top.removeFromLeft (16); }
            if (lay.combo != nullptr) comboBox.setBounds (top.removeFromRight (140));
            r.removeFromTop (12);
        }
        const int nk = (int) lay.knobs.size();
        if (nk > 7)
        {
            const int half = (nk + 1) / 2;
            row (r.removeFromTop (r.getHeight() / 2), 0, half);
            row (r, half, nk);
        }
        else row (r, 0, nk);
    }

private:
    Layout lay;
    juce::String id;
    std::vector<Switch*> sw;
    juce::ComboBox comboBox;
    juce::Rectangle<int> screen;
};

// =============================================================================
std::unique_ptr<BuiltinFx> createTremolo()     { return std::make_unique<TremoloFx>(); }
std::unique_ptr<BuiltinFx> createVibe()        { return std::make_unique<VibeFx>(); }
std::unique_ptr<BuiltinFx> createOctaver()     { return std::make_unique<OctaverFx>(); }
std::unique_ptr<BuiltinFx> createPitchPedal()  { return std::make_unique<PitchPedalFx>(); }
std::unique_ptr<BuiltinFx> createSpring()      { return std::make_unique<SpringFx>(); }
std::unique_ptr<BuiltinFx> createSustainer()   { return std::make_unique<SustainerFx>(); }
std::unique_ptr<BuiltinFx> createAcoustic()    { return std::make_unique<AcousticFx>(); }
std::unique_ptr<BuiltinFx> createBassDriver()  { return std::make_unique<BassDriverFx>(); }
std::unique_ptr<BuiltinFx> createAnalogDelay() { return std::make_unique<AnalogDelayFx>(); }
std::unique_ptr<BuiltinFx> createSwell()       { return std::make_unique<SwellFx>(); }
std::unique_ptr<BuiltinFx> createGuitarEq()    { return std::make_unique<GuitarEqFx>(); }

juce::AudioProcessorEditor* createFaceplate6 (BuiltinFx& fx)
{
    using L = PedalFace::Layout;
    const auto id = fx.getFxId();
    if (id == "tremolo")
        return new PedalFace (fx, L { { { "rate", "RATE" }, { "depth", "DEPTH" }, { "stereo", "STEREO" }, { "level", "LEVEL" } }, { "shape" }, "sync", "VOLUME" });
    if (id == "vibe")
        return new PedalFace (fx, L { { { "rate", "SPEED" }, { "intensity", "INTENSITY" }, { "level", "VOLUME" } }, { "mode" }, "sync", "PHOTOCELL" });
    if (id == "octaver")
        return new PedalFace (fx, L { { { "dry", "DIRECT" }, { "sub1", "OCT -1" }, { "sub2", "OCT -2" }, { "up", "OCT +1" }, { "tone", "TONE" }, { "level", "LEVEL" } }, {}, nullptr, "OCTAVE DIVIDER" });
    if (id == "pitchpedal")
        return new PedalFace (fx, L { { { "pitch", "INTERVAL" }, { "pedal", "PEDAL" }, { "detune", "DETUNE" }, { "mix", "MIX" }, { "level", "LEVEL" } }, { "mode" }, nullptr, "PITCH" });
    if (id == "spring")
        return new PedalFace (fx, L { { { "dwell", "DWELL" }, { "decay", "DECAY" }, { "tension", "TENSION" }, { "tone", "TONE" }, { "drip", "DRIP" }, { "mix", "MIX" } }, {}, nullptr, "SPRING TANK" });
    if (id == "sustainer")
        return new PedalFace (fx, L { { { "sustain", "SUSTAIN" }, { "tone", "TONE" }, { "blend", "BLEND" }, { "level", "LEVEL" } }, { "attack" }, nullptr, "SQUEEZE" });
    if (id == "acoustic")
        return new PedalFace (fx, L { { { "size", "SIZE" }, { "reso", "BODY" }, { "top", "TOP" }, { "stereo", "STEREO" }, { "mix", "MIX" }, { "level", "LEVEL" } }, { "body" }, nullptr, "BODY", 900 });
    if (id == "bassdriver")
        return new PedalFace (fx, L { { { "drive", "DRIVE" }, { "blend", "BLEND" }, { "presence", "PRESENCE" }, { "level", "LEVEL" },
                                        { "bass", "BASS" }, { "mid", "MID" }, { "midfreq", "MID FREQ" }, { "treble", "TREBLE" } }, {}, nullptr, "EQ" });
    if (id == "analogdelay")
        return new PedalFace (fx, L { { { "time", "TIME" }, { "repeats", "REPEATS" }, { "tone", "TONE" }, { "mod", "MOD" }, { "mix", "MIX" } }, {}, "sync", "ECHOES" });
    if (id == "swell")
        return new PedalFace (fx, L { { { "sens", "THRESHOLD" }, { "rise", "RISE" }, { "mix", "MIX" } }, {}, nullptr, "VOLUME", 760 });
    if (id == "guitareq")
        return new PedalFace (fx, L { { { "b1", "100" }, { "b2", "200" }, { "b3", "400" }, { "b4", "800" }, { "b5", "1.6K" }, { "b6", "3.2K" }, { "b7", "6.4K" }, { "level", "LEVEL" } }, {}, nullptr, "EQ", 900 });
    return nullptr;
}

} // namespace rs
