#pragma once
#include "Effects.h"
#include "DspHelpers.h"

// =============================================================================
//  SYNTH KIT: building blocks shared by RENASOUND's character synths
//  (Twin 80, Nightshift, Sketch, Rave, Patchbay): oscillators, filters,
//  envelopes, LFOs, band-limited wavetables, voice handling and an FX rack.
// =============================================================================

namespace rs::kit
{

inline float fastTanh (float x) { x = juce::jlimit (-3.0f, 3.0f, x); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }
inline float midiHz (double note) { return (float) (440.0 * std::pow (2.0, (note - 69.0) / 12.0)); }
inline float onePoleK (float hz, double sr) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (hz, (float) sr * 0.45f) / (float) sr); }

inline std::unique_ptr<juce::AudioParameterChoice> choiceP (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def);
}

const juce::StringArray& syncNames();   // "1/32" ... "4 bars"
double syncBeats (int index);

// ---- oscillators ----
inline float polyBlep (double t, double dt)
{
    if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

enum Wave { Sine, Triangle, Saw, Square, Noise };
const juce::StringArray& waveNames();   // Sine, Triangle, Saw, Square, Noise

struct Osc
{
    double phase = 0;
    float triState = 0;
    juce::uint32 seed = 12345;
    // wave: Wave; pw: 0.05..0.95 (square)
    float next (int wave, double freq, double sr, float pw = 0.5f)
    {
        const double dt = juce::jlimit (0.0, 0.49, freq / sr);
        const double t = phase;
        phase += dt; if (phase >= 1.0) phase -= 1.0;
        switch (wave)
        {
            case Sine:     return (float) std::sin (juce::MathConstants<double>::twoPi * t);
            case Saw:      return (float) (2.0 * t - 1.0) - polyBlep (t, dt);
            case Square:
            {
                float v = t < pw ? 1.0f : -1.0f;
                v += polyBlep (t, dt);
                double t2 = t - pw; if (t2 < 0) t2 += 1.0;
                v -= polyBlep (t2, dt);
                return v;
            }
            case Triangle:
            {
                float sq = t < 0.5 ? 1.0f : -1.0f;
                sq += polyBlep (t, dt);
                double t2 = t + 0.5; if (t2 >= 1.0) t2 -= 1.0;
                sq -= polyBlep (t2, dt);
                triState = (float) (dt * 4.0) * sq + (1.0f - (float) dt * 0.5f) * triState;   // leaky integrator
                return triState;
            }
            default:
            {
                seed = seed * 1664525u + 1013904223u;
                return (float) (seed >> 8) / 8388608.0f - 1.0f;
            }
        }
    }
};

// ---- band-limited wavetables: shapes made of harmonics, a table per octave so nothing aliases ----
struct WaveBank
{
    static constexpr int size = 2048, octaves = 11;
    int numShapes = 0;
    std::vector<std::vector<float>> tables;   // [shape * octaves + oct][size + 1]
    // each shape: harmonic amplitudes (index 1..) and phases (0..1)
    void build (const std::vector<std::vector<std::pair<float, float>>>& shapes)
    {
        numShapes = (int) shapes.size();
        tables.assign ((size_t) numShapes * octaves, std::vector<float> (size + 1, 0.0f));
        for (int s = 0; s < numShapes; ++s)
            for (int o = 0; o < octaves; ++o)
            {
                // octave o: the base note is up to 20 Hz * 2^(o+1); keep harmonics under ~20 kHz
                const int maxH = juce::jmax (1, (int) (20000.0 / (20.0 * std::pow (2.0, o + 1))));
                auto& t = tables[(size_t) (s * octaves + o)];
                float peak = 1.0e-6f;
                for (int i = 0; i < size; ++i)
                {
                    double x = 0;
                    const auto& h = shapes[(size_t) s];
                    for (int k = 0; k < (int) h.size() && k + 1 <= maxH; ++k)
                        if (h[(size_t) k].first != 0.0f)
                            x += h[(size_t) k].first * std::sin (juce::MathConstants<double>::twoPi * ((k + 1) * (double) i / size + h[(size_t) k].second));
                    t[(size_t) i] = (float) x;
                    peak = juce::jmax (peak, std::abs ((float) x));
                }
                for (auto& v : t) v /= peak;
                t[size] = t[0];
            }
    }
    float read (int shape, int oct, double phase) const
    {
        const auto& t = tables[(size_t) (juce::jlimit (0, numShapes - 1, shape) * octaves + juce::jlimit (0, octaves - 1, oct))];
        const double p = (phase - std::floor (phase)) * size;
        const int i = (int) p;
        const float f = (float) (p - i);
        return t[(size_t) i] + f * (t[(size_t) i + 1] - t[(size_t) i]);
    }
    // morph: 0 .. numShapes-1, continuous
    float morph (float pos, double freq, double phase) const
    {
        const int oct = juce::jlimit (0, octaves - 1, (int) std::floor (std::log2 (juce::jmax (20.0, freq) / 20.0)));
        const int a = juce::jlimit (0, numShapes - 1, (int) pos), b = juce::jmin (numShapes - 1, a + 1);
        const float f = juce::jlimit (0.0f, 1.0f, pos - (float) a);
        const float va = read (a, oct, phase);
        return f < 1.0e-4f ? va : va + f * (read (b, oct, phase) - va);
    }
};

// ---- filters ----
// state-variable (TPT): low, band, high and notch from one stage; two in series for 24 dB
struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1.4f;
    void reset() { ic1 = ic2 = 0; }
    void set (float hz, float reso01, double sr)
    {
        const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) sr * 0.45f, hz) / (float) sr);
        k = 2.0f * (1.0f - 0.97f * juce::jlimit (0.0f, 1.0f, reso01));
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    // mode: 0 low, 1 band, 2 high, 3 notch
    float process (float x, int mode)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        switch (mode)
        {
            case 0: return v2;
            case 1: return v1 * k;
            case 2: return x - k * v1 - v2;
            default: return x - k * v1;
        }
    }
};

// ---- envelopes and LFOs ----
struct Adsr
{
    enum Stage { Idle, Attack, Decay, Sustain, Release } stage = Idle;
    float level = 0;
    void on() { stage = Attack; }
    void off() { if (stage != Idle) stage = Release; }
    bool active() const { return stage != Idle; }
    // times in ms, sustain 0..1
    float next (float a, float d, float s, float r, double sr)
    {
        switch (stage)
        {
            case Attack:  level += (float) (1.0 / juce::jmax (1.0, a * 0.001 * sr)); if (level >= 1.0f) { level = 1.0f; stage = Decay; } break;
            case Decay:   level = s + (level - s) * (float) std::exp (-4.6 / juce::jmax (1.0, d * 0.001 * sr)); if (std::abs (level - s) < 1.0e-4f) stage = Sustain; break;
            case Sustain: level = s; break;
            case Release: level *= (float) std::exp (-4.6 / juce::jmax (1.0, r * 0.001 * sr)); if (level < 1.0e-4f) { level = 0; stage = Idle; } break;
            case Idle:    level = 0; break;
        }
        return level;
    }
};

enum LfoWave { LSine, LTriangle, LSawUp, LSawDown, LSquare, LRandom };
const juce::StringArray& lfoWaveNames();
struct Lfo
{
    double phase = 0;
    float held = 0, prevHeld = 0;
    juce::Random rnd;
    // bipolar -1..1
    float next (int wave, double hz, double sr)
    {
        phase += hz / sr;
        if (phase >= 1.0) { phase -= std::floor (phase); prevHeld = held; held = rnd.nextFloat() * 2.0f - 1.0f; }
        switch (wave)
        {
            case LSine:     return (float) std::sin (juce::MathConstants<double>::twoPi * phase);
            case LTriangle: return (float) (phase < 0.5 ? phase * 4.0 - 1.0 : 3.0 - phase * 4.0);
            case LSawUp:    return (float) (phase * 2.0 - 1.0);
            case LSawDown:  return (float) (1.0 - phase * 2.0);
            case LSquare:   return phase < 0.5 ? 1.0f : -1.0f;
            default:        return held;
        }
    }
};

// ---- voices: which voice plays a new note ----
template <typename V, size_t N>
V& allocateVoice (std::array<V, N>& voices, int note, juce::int64& ageCounter, int maxPoly)
{
    const int limit = juce::jlimit (1, (int) N, maxPoly);
    for (int i = 0; i < limit; ++i) if (voices[(size_t) i].note == note && voices[(size_t) i].amp.active()) { voices[(size_t) i].age = ++ageCounter; return voices[(size_t) i]; }
    for (int i = 0; i < limit; ++i) if (! voices[(size_t) i].amp.active()) { voices[(size_t) i].age = ++ageCounter; return voices[(size_t) i]; }
    int oldest = 0;
    for (int i = 1; i < limit; ++i) if (voices[(size_t) i].age < voices[(size_t) oldest].age) oldest = i;
    voices[(size_t) oldest].age = ++ageCounter;
    return voices[(size_t) oldest];
}

// ---- the FX rack ----
struct Chorus   // two moving taps per side; "ensemble" style when deep
{
    std::vector<float> buf[2];
    int pos = 0;
    double ph = 0;
    void prepare (double sr) { for (auto& b : buf) b.assign ((size_t) (sr * 0.06) + 4, 0.0f); pos = 0; }
    void process (juce::AudioBuffer<float>& b, int n, double sr, float mix, float depth = 0.5f, float rate = 0.6f)
    {
        if (mix < 0.001f || buf[0].empty()) return;
        const int size = (int) buf[0].size();
        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr; if (ph >= 1) ph -= 1;
            for (int c = 0; c < 2; ++c)
            {
                const float x = b.getSample (c, i);
                buf[c][(size_t) pos] = x;
                float y = 0;
                for (int tap = 0; tap < 2; ++tap)
                {
                    const double d = (8.0 + (2.0 + 6.0 * depth) * std::sin (juce::MathConstants<double>::twoPi * (ph + c * 0.25 + tap * 0.5))) * 0.001 * sr;
                    double rp = pos - d; while (rp < 0) rp += size;
                    const int i0 = (int) rp; const float f = (float) (rp - i0);
                    y += buf[c][(size_t) i0] + f * (buf[c][(size_t) ((i0 + 1) % size)] - buf[c][(size_t) i0]);
                }
                b.setSample (c, i, x * (1.0f - 0.4f * mix) + y * 0.4f * mix);
            }
            pos = (pos + 1) % size;
        }
    }
};

struct Phaser
{
    float z[2][6] {};
    double ph = 0;
    float fb[2] {};
    void process (juce::AudioBuffer<float>& b, int n, double sr, float mix, float rate = 0.4f, float depth = 0.7f, float feedback = 0.5f)
    {
        if (mix < 0.001f) return;
        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr; if (ph >= 1) ph -= 1;
            const float sweep = 0.5f + 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * ph);
            const float f = 200.0f * std::pow (2.0f, depth * 4.5f * sweep);
            const float t = std::tan (juce::MathConstants<float>::pi * juce::jmin (f, (float) sr * 0.45f) / (float) sr);
            const float a = (t - 1.0f) / (t + 1.0f);
            for (int c = 0; c < 2; ++c)
            {
                const float x = b.getSample (c, i);
                float y = x + fb[c] * feedback;
                for (int s = 0; s < 6; ++s) { const float o = a * y + z[c][s]; z[c][s] = y - a * o; y = o; }
                fb[c] = y;
                b.setSample (c, i, x * (1.0f - 0.5f * mix) + y * 0.5f * mix);
            }
        }
    }
};

struct Flanger
{
    std::vector<float> buf[2];
    int pos = 0;
    double ph = 0;
    void prepare (double sr) { for (auto& b : buf) b.assign ((size_t) (sr * 0.02) + 4, 0.0f); pos = 0; }
    void process (juce::AudioBuffer<float>& b, int n, double sr, float mix, float rate = 0.2f, float feedback = 0.6f)
    {
        if (mix < 0.001f || buf[0].empty()) return;
        const int size = (int) buf[0].size();
        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr; if (ph >= 1) ph -= 1;
            for (int c = 0; c < 2; ++c)
            {
                const double d = (0.6 + 5.0 * (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * (ph + c * 0.25)))) * 0.001 * sr;
                double rp = pos - d; while (rp < 0) rp += size;
                const int i0 = (int) rp; const float f = (float) (rp - i0);
                const float y = buf[c][(size_t) i0] + f * (buf[c][(size_t) ((i0 + 1) % size)] - buf[c][(size_t) i0]);
                const float x = b.getSample (c, i);
                buf[c][(size_t) pos] = x + fastTanh (y * feedback);
                b.setSample (c, i, x * (1.0f - 0.5f * mix) + y * 0.5f * mix);
            }
            pos = (pos + 1) % size;
        }
    }
};

struct Delay   // tempo delay, separate left / right times, darkened repeats
{
    std::vector<float> buf[2];
    int pos = 0;
    float lp[2] {};
    void prepare (double sr) { for (auto& b : buf) b.assign ((size_t) (sr * 4.0) + 4, 0.0f); pos = 0; lp[0] = lp[1] = 0; }
    void process (juce::AudioBuffer<float>& b, int n, double sr, float mix, double secL, double secR, float feedback, bool pingPong = false, float tone = 5000.0f)
    {
        if (mix < 0.001f || buf[0].empty()) return;
        const int size = (int) buf[0].size();
        const int dl = juce::jlimit (1, size - 1, (int) (secL * sr)), dr = juce::jlimit (1, size - 1, (int) (secR * sr));
        const float k = onePoleK (tone, sr);
        for (int i = 0; i < n; ++i)
        {
            const float yl = buf[0][(size_t) ((pos - dl + size) % size)], yr = buf[1][(size_t) ((pos - dr + size) % size)];
            lp[0] += k * (yl - lp[0]); lp[1] += k * (yr - lp[1]);
            const float xl = b.getSample (0, i), xr = b.getSample (1, i);
            if (pingPong) { buf[0][(size_t) pos] = 0.5f * (xl + xr) + lp[1] * feedback; buf[1][(size_t) pos] = lp[0] * feedback; }
            else          { buf[0][(size_t) pos] = xl + lp[0] * feedback; buf[1][(size_t) pos] = xr + lp[1] * feedback; }
            b.setSample (0, i, xl + yl * mix);
            b.setSample (1, i, xr + yr * mix);
            pos = (pos + 1) % size;
        }
    }
};

struct Room
{
    juce::Reverb rev;
    void prepare (double sr) { rev.setSampleRate (sr); rev.reset(); }
    void process (juce::AudioBuffer<float>& b, int n, float mix, float size, float damp = 0.45f, float width = 1.0f)
    {
        if (mix < 0.001f) return;
        juce::Reverb::Parameters p;
        p.roomSize = juce::jlimit (0.0f, 1.0f, 0.3f + 0.69f * size);
        p.damping = damp; p.wetLevel = mix * 0.6f; p.dryLevel = 1.0f - mix * 0.35f; p.width = width;
        rev.setParameters (p);
        rev.processStereo (b.getWritePointer (0), b.getWritePointer (1), n);
    }
};

struct Crusher   // fewer bits, a lower sample rate
{
    float held[2] {};
    double acc = 0;
    void process (juce::AudioBuffer<float>& b, int n, double sr, float mix, float bits, float rateHz)
    {
        if (mix < 0.001f) return;
        const float q = std::pow (2.0f, juce::jlimit (1.0f, 16.0f, bits) - 1.0f);
        const double step = juce::jlimit (0.0, 1.0, rateHz / sr);
        for (int i = 0; i < n; ++i)
        {
            acc += step;
            const bool take = acc >= 1.0;
            if (take) acc -= 1.0;
            for (int c = 0; c < 2; ++c)
            {
                const float x = b.getSample (c, i);
                if (take) held[c] = std::round (x * q) / q;
                b.setSample (c, i, x * (1.0f - mix) + held[c] * mix);
            }
        }
    }
};

struct Gater     // rhythmic chops in time with the song
{
    float g = 1;
    void process (juce::AudioBuffer<float>& b, int n, double sr, float depth, double beatsPerStep, double bpm, std::optional<double> ppq,
                  double& freePhase, juce::uint32 pattern = 0xffff, float duty = 0.5f)
    {
        if (depth < 0.001f) return;
        const double stepsPerSample = bpm / 60.0 / beatsPerStep / sr;
        double stepPos = ppq ? *ppq / beatsPerStep : freePhase;
        const float k = onePoleK (300.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const double s = stepPos + i * stepsPerSample;
            const int step = (int) std::floor (s) & 15;
            const double within = s - std::floor (s);
            const bool open = ((pattern >> step) & 1u) != 0 && within < duty;
            g += k * ((open ? 1.0f : 1.0f - depth) - g);
            for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * g);
        }
        freePhase = stepPos + n * stepsPerSample;
    }
};

struct Eq3       // low and high shelves around a fixed mid
{
    Biquad lo, hi;
    float lastLo = 99, lastHi = 99;
    void process (juce::AudioBuffer<float>& b, int n, double sr, float lowDb, float highDb)
    {
        if (std::abs (lowDb) < 0.05f && std::abs (highDb) < 0.05f) return;
        if (lowDb != lastLo)  { lo.c = BiquadCoefs::make (BiquadCoefs::Type::LowShelf, sr, 200, 0.7, lowDb); lastLo = lowDb; }
        if (highDb != lastHi) { hi.c = BiquadCoefs::make (BiquadCoefs::Type::HighShelf, sr, 4000, 0.7, highDb); lastHi = highDb; }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) b.setSample (c, i, hi.process (lo.process (b.getSample (c, i), c), c));
    }
};

} // namespace rs::kit
