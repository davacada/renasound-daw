// =============================================================================
//  RENASOUND's character synths, each its own instrument with its own voice:
//    Twin 80     two full analog layers per note (upper and lower), PWM, high-
//                and low-pass, ring mod, sub, vintage drift, ensemble, delay, reverb
//    Nightshift  three oscillators and a stacked unison, an arpeggiator and a
//                16-step filter sequencer in time with the song, decimator,
//                chorus, phaser, delay, reverb
//    Sketch      three oscillators that morph through eight drawn waves, each
//                with its own tone, bits and crush; two LFOs; delay and reverb
//    Rave        three oscillators with supersaw and FM, a 24 dB filter, a mod
//                envelope, and a full FX rack: gate, chorus, phaser, flanger,
//                drive, two-time delay, reverb, EQ
//    Patchbay    a semi-modular voice: two VCOs (32' to 2'), noise, VCF, two
//                envelopes, LFO, sample & hold, and six patch cables
//    Ribbon      chords that glide: every voice slides to the nearest note of
//                the next chord, drawn as ribbons of light, with the chord named
// =============================================================================
#include "SynthKit.h"
#include "UI/SynthFace.h"

namespace rs
{

namespace kit
{
const juce::StringArray& syncNames()
{
    static const juce::StringArray s { "1/32", "1/16 triplet", "1/16", "1/8 triplet", "1/16 dotted", "1/8", "1/4 triplet", "1/8 dotted", "1/4", "1/4 dotted", "1/2", "1 bar", "2 bars", "4 bars" };
    return s;
}
double syncBeats (int i)
{
    static const double b[] { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0, 4.0, 8.0, 16.0 };
    return b[juce::jlimit (0, 13, i)];
}
const juce::StringArray& waveNames()    { static const juce::StringArray w { "Sine", "Triangle", "Saw", "Square", "Noise" }; return w; }
const juce::StringArray& lfoWaveNames() { static const juce::StringArray w { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" }; return w; }
}

using namespace kit;

namespace
{
    // the shared skeleton: MIDI in, sustain pedal, the block cut into pieces between events
    class CharacterSynth : public BuiltinFx
    {
    public:
        using BuiltinFx::processBlock;
        CharacterSynth (const juce::String& id, const juce::String& name, APVTS::ParameterLayout l) : BuiltinFx (id, name, std::move (l)) {}
        bool acceptsMidi() const override { return true; }
        double getTailLengthSeconds() const override { return 8.0; }
        void releaseResources() override {}

        std::atomic<float> liveLevel { 0 };

        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            const int n = b.getNumSamples();
            b.clear();
            if (b.getNumChannels() < 2) return;
            beginBlock (n);
            int pos = 0;
            for (const auto meta : midi)
            {
                const int at = juce::jlimit (0, n, meta.samplePosition);
                if (at > pos) { render (b, pos, at); pos = at; }
                const auto m = meta.getMessage();
                if (m.isNoteOn()) { sustained[(size_t) m.getNoteNumber()] = false; noteOn (m.getNoteNumber(), m.getFloatVelocity()); }
                else if (m.isNoteOff())
                {
                    if (pedal) sustained[(size_t) m.getNoteNumber()] = true;
                    else noteOff (m.getNoteNumber());
                }
                else if (m.isControllerOfType (64))
                {
                    pedal = m.getControllerValue() >= 64;
                    if (! pedal) for (int k = 0; k < 128; ++k) if (sustained[(size_t) k]) { sustained[(size_t) k] = false; noteOff (k); }
                }
                else if (m.isControllerOfType (1)) modWheel = m.getControllerValue() / 127.0f;
                else if (m.isAllNotesOff() || m.isAllSoundOff()) { allNotesOff(); sustained.fill (false); }
            }
            if (pos < n) render (b, pos, n);
            effects (b, n);
            b.applyGain (juce::Decibels::decibelsToGain (param ("volume")));
            liveLevel = b.getMagnitude (0, n);
            measureOut (b);
            if (historyTick (n)) pushHistory (liveLevel.load());
        }

    protected:
        bool pedal = false;
        float modWheel = 0;
        std::array<bool, 128> sustained {};
        juce::int64 ageCounter = 0;
        double lastFreq = 0;
        virtual void beginBlock (int) {}
        virtual void noteOn (int note, float vel) = 0;
        virtual void noteOff (int note) = 0;
        virtual void allNotesOff() { for (int k = 0; k < 128; ++k) noteOff (k); }   // stop, or the end of a loop
        virtual void render (juce::AudioBuffer<float>&, int from, int to) = 0;
        virtual void effects (juce::AudioBuffer<float>&, int) {}
        float glideK (float ms) const { return ms < 1.0f ? 1.0f : 1.0f - std::exp (-1.0f / (ms * 0.001f * (float) currentSampleRate)); }
        double beatsToSec (double beats) const { return beats * 60.0 / juce::jmax (20.0, getBpm()); }
    };

    void addAdsr (APVTS::ParameterLayout& l, const juce::String& p, const juce::String& name, float a, float d, float s, float r)
    {
        l.add (floatParam (p + "a", name + " Attack", skewed (0.5f, 8000, 300), a, "ms"));
        l.add (floatParam (p + "d", name + " Decay", skewed (5, 8000, 500), d, "ms"));
        l.add (floatParam (p + "s", name + " Sustain", Range (0, 100), s, "%"));
        l.add (floatParam (p + "r", name + " Release", skewed (5, 10000, 600), r, "ms"));
    }

    // a small drawing helper for screens: a wave in a box
    void drawWave (juce::Graphics& g, juce::Rectangle<float> r, std::function<float (float)> fn, juce::Colour c, float thick = 1.8f)
    {
        juce::Path p;
        for (int i = 0; i <= 200; ++i)
        {
            const float x = r.getX() + r.getWidth() * i / 200.0f;
            const float y = r.getCentreY() - juce::jlimit (-1.2f, 1.2f, fn (i / 200.0f)) * r.getHeight() * 0.42f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (thick * 3.0f));
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (thick));
    }
}

// =============================================================================
//  TWIN 80
// =============================================================================
class TwinFx : public CharacterSynth
{
public:
    TwinFx() : CharacterSynth ("twin", "Twin 80", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        for (auto p : { juce::String ("u"), juce::String ("l") })
        {
            const bool up = p == "u";
            const juce::String N = up ? "Upper" : "Lower";
            l.add (choiceP (p + "on", N + " Layer", { "Off", "On" }, 1));
            l.add (floatParam (p + "saw", N + " Saw", Range (0, 100), up ? 80 : 0, "%"));
            l.add (floatParam (p + "sqr", N + " Pulse", Range (0, 100), up ? 0 : 80, "%"));
            l.add (floatParam (p + "pw", N + " Pulse Width", Range (5, 95), 50, "%"));
            l.add (floatParam (p + "pwm", N + " PWM", Range (0, 100), up ? 0 : 35, "%"));
            l.add (floatParam (p + "noise", N + " Noise", Range (0, 100), 0, "%"));
            l.add (floatParam (p + "oct", N + " Octave", Range (-2, 2, 1), 0, ""));
            l.add (floatParam (p + "det", N + " Detune", Range (-50, 50), up ? 6 : -6, "ct"));
            l.add (floatParam (p + "hpf", N + " High-pass", skewed (20, 2000, 150), 20, "Hz"));
            l.add (floatParam (p + "lpf", N + " Low-pass", skewed (40, 20000, 1500), 3000, "Hz"));
            l.add (floatParam (p + "res", N + " Resonance", Range (0, 100), 20, "%"));
            l.add (floatParam (p + "fenv", N + " Filter Env", Range (-100, 100), 30, "%"));
            l.add (floatParam (p + "key", N + " Key Track", Range (0, 100), 50, "%"));
            addAdsr (l, p + "f", N + " Filter", 5, 600, 40, 600);
            addAdsr (l, p + "v", N + " Amp", 5, 600, 85, 600);
            l.add (floatParam (p + "level", N + " Level", Range (0, 100), 75, "%"));
            l.add (floatParam (p + "pan", N + " Pan", Range (-100, 100), up ? -20 : 20, ""));
        }
        l.add (floatParam ("ring", "Ring Mod", Range (0, 100), 0, "%"));
        l.add (floatParam ("sub", "Sub Osc", Range (0, 100), 0, "%"));
        l.add (floatParam ("lforate", "LFO Rate", skewed (0.05f, 15, 2), 3, "Hz"));
        l.add (floatParam ("vib", "Vibrato", Range (0, 100), 0, "ct"));
        l.add (floatParam ("drift", "Drift", Range (0, 100), 30, "%"));
        l.add (floatParam ("glide", "Glide", skewed (0, 1500, 150), 0, "ms"));
        l.add (floatParam ("ensemble", "Ensemble", Range (0, 100), 45, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 0, "%"));
        l.add (choiceP ("dlytime", "Delay Time", syncNames(), 5));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 90), 35, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 20, "%"));
        l.add (floatParam ("revsize", "Reverb Size", Range (0, 100), 65, "%"));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 50, "%"));
        l.add (floatParam ("voices", "Voices", Range (1, 16, 1), 12, ""));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -10, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) v = {};
        chorus.prepare (sr); delay.prepare (sr); room.prepare (sr);
    }

private:
    struct Layer
    {
        Osc saw, sqr, noise; Svf hp, lp; Adsr f, v;
    };
    struct Voice
    {
        int note = -1; double freq = 440, target = 440; float vel = 1; juce::int64 age = 0;
        Layer L[2]; Osc sub; Adsr amp;   // amp: alive while either layer sounds
        float drift = 0, driftTarget = 0; int driftCount = 0; juce::Random rnd;
        double lfoPh = 0;
    };
    std::array<Voice, 16> voices;
    Chorus chorus; Delay delay; Room room;
    struct LayerP { bool on; float saw, sqr, pw, pwm, noise, mult, hpf, lpf, res, fenv, key, fa, fd, fs, fr, va, vd, vs, vr, level, pan; };
    LayerP lp[2] {};
    float ring = 0, sub = 0, lfoRate = 3, vib = 0, drift = 0, glideMs = 0, vel = 0.5f;

    void beginBlock (int) override
    {
        const char* pre[] { "u", "l" };
        for (int i = 0; i < 2; ++i)
        {
            const juce::String p (pre[i]);
            auto P = [&] (const char* s) { return param ((p + s).toRawUTF8()); };
            auto& x = lp[i];
            x.on = P ("on") > 0.5f; x.saw = P ("saw") * 0.01f; x.sqr = P ("sqr") * 0.01f; x.pw = P ("pw") * 0.01f; x.pwm = P ("pwm") * 0.01f;
            x.noise = P ("noise") * 0.01f; x.mult = std::pow (2.0f, P ("oct") + P ("det") / 1200.0f);
            x.hpf = P ("hpf"); x.lpf = P ("lpf"); x.res = P ("res") * 0.01f; x.fenv = P ("fenv") * 0.01f; x.key = P ("key") * 0.01f;
            x.fa = P ("fa"); x.fd = P ("fd"); x.fs = P ("fs") * 0.01f; x.fr = P ("fr");
            x.va = P ("va"); x.vd = P ("vd"); x.vs = P ("vs") * 0.01f; x.vr = P ("vr");
            x.level = P ("level") * 0.01f; x.pan = P ("pan") * 0.01f;
        }
        ring = param ("ring") * 0.01f; sub = param ("sub") * 0.01f; lfoRate = param ("lforate"); vib = param ("vib");
        drift = param ("drift") * 0.01f; glideMs = param ("glide"); vel = param ("velocity") * 0.01f;
    }

    void noteOn (int note, float velocity) override
    {
        auto& v = allocateVoice (voices, note, ageCounter, (int) param ("voices"));
        const double f = midiHz (note);
        v.freq = glideMs >= 1 && lastFreq > 0 ? lastFreq : f;
        v.target = f; lastFreq = f;
        v.note = note; v.vel = velocity;
        for (auto& L : v.L) { L.f.on(); L.v.on(); }
        v.amp.on();
    }
    void noteOff (int note) override
    {
        for (auto& v : voices) if (v.note == note && v.amp.active()) { for (auto& L : v.L) { L.f.off(); L.v.off(); } v.amp.off(); }
    }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        const float gk = glideK (glideMs);
        for (auto& v : voices)
        {
            if (! v.amp.active()) continue;
            for (int i = from; i < to; ++i)
            {
                v.freq += gk * (v.target - v.freq);
                // vintage drift: each voice wanders a little on its own
                if (--v.driftCount <= 0) { v.driftCount = (int) (sr * 0.05); v.driftTarget = (v.rnd.nextFloat() * 2 - 1) * drift * 9.0f; }
                v.drift += 0.0005f * (v.driftTarget - v.drift);
                v.lfoPh += lfoRate / sr; if (v.lfoPh >= 1) v.lfoPh -= 1;
                const float lfo = (float) std::sin (juce::MathConstants<double>::twoPi * v.lfoPh);
                const double base = v.freq * std::pow (2.0, (v.drift + vib * lfo) / 1200.0);
                float out[2] {}, raw[2] {};
                bool any = false;
                for (int k = 0; k < 2; ++k)
                {
                    const auto& p = lp[k];
                    auto& L = v.L[k];
                    if (! p.on) { L.v.stage = Adsr::Idle; continue; }
                    const float fe = L.f.next (p.fa, p.fd, p.fs, p.fr, sr);
                    const float ae = L.v.next (p.va, p.vd, p.vs, p.vr, sr);
                    if (! L.v.active()) continue;
                    any = true;
                    const double f = base * p.mult;
                    const float pw = juce::jlimit (0.05f, 0.95f, p.pw + p.pwm * 0.4f * lfo);
                    float x = p.saw * L.saw.next (Saw, f, sr) + p.sqr * L.sqr.next (Square, f, sr, pw) + p.noise * L.noise.next (Noise, f, sr);
                    raw[k] = x;
                    if (((i - from) & 15) == 0)
                    {
                        const float keyMul = std::pow ((float) (v.freq / 261.63), p.key);
                        L.hp.set (p.hpf, 0.1f, sr);
                        L.lp.set (p.lpf * keyMul * std::pow (2.0f, p.fenv * 6.0f * fe), p.res, sr);
                    }
                    x = L.lp.process (L.hp.process (x, 2), 0);
                    out[k] = x * ae * p.level;
                }
                if (! any) { v.amp.stage = Adsr::Idle; break; }
                float mono = 0;
                if (ring > 0) mono += ring * raw[0] * raw[1] * 0.8f * juce::jmax (v.L[0].v.level, v.L[1].v.level);
                if (sub > 0) mono += sub * 0.6f * v.sub.next (Square, base * 0.5 * lp[1].mult, sr) * v.L[1].v.level;
                const float g = (1.0f - vel + vel * v.vel) * 0.45f;
                const float panU = (lp[0].pan + 1) * 0.5f, panL = (lp[1].pan + 1) * 0.5f;
                b.addSample (0, i, g * (out[0] * (1 - panU) + out[1] * (1 - panL) + mono * 0.5f));
                b.addSample (1, i, g * (out[0] * panU + out[1] * panL + mono * 0.5f));
            }
        }
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        chorus.process (b, n, sr, param ("ensemble") * 0.01f, 0.8f, 0.5f);
        const double d = beatsToSec (syncBeats ((int) param ("dlytime")));
        delay.process (b, n, sr, param ("dlymix") * 0.01f, d, d * 1.5, param ("dlyfb") * 0.01f, true, 4000.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f, 0.5f);
    }
};

// =============================================================================
//  NIGHTSHIFT
// =============================================================================
class NightshiftFx : public CharacterSynth
{
public:
    NightshiftFx() : CharacterSynth ("nightshift", "Nightshift", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        for (int k = 1; k <= 3; ++k)
        {
            const juce::String p = "o" + juce::String (k), N = "Osc " + juce::String (k);
            l.add (choiceP (p + "wave", N + " Wave", waveNames(), k == 3 ? 3 : 2));
            l.add (floatParam (p + "oct", N + " Octave", Range (-3, 3, 1), k == 2 ? 1 : k == 3 ? -1 : 0, ""));
            l.add (floatParam (p + "semi", N + " Semi", Range (-12, 12, 1), 0, "st"));
            l.add (floatParam (p + "fine", N + " Fine", Range (-100, 100), k == 2 ? 7 : 0, "ct"));
            l.add (floatParam (p + "level", N + " Level", Range (0, 100), k == 1 ? 80 : k == 2 ? 45 : 30, "%"));
        }
        l.add (floatParam ("unison", "Unison", Range (1, 7, 1), 3, ""));
        l.add (floatParam ("detune", "Detune", Range (0, 100), 25, "%"));
        l.add (floatParam ("width", "Width", Range (0, 100), 70, "%"));
        l.add (choiceP ("mono", "Play Mode", { "Poly", "Mono", "Legato" }, 0));
        l.add (floatParam ("glide", "Glide", skewed (0, 2000, 200), 0, "ms"));
        l.add (floatParam ("penv", "Pitch Env", Range (-24, 24, 1), 0, "st"));
        l.add (floatParam ("ptime", "Pitch Env Time", skewed (1, 4000, 300), 150, "ms"));
        l.add (choiceP ("ftype", "Filter", { "Low 24", "Low 12", "Band", "High" }, 0));
        l.add (floatParam ("cutoff", "Cutoff", skewed (40, 20000, 1500), 2200, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 35, "%"));
        l.add (floatParam ("key", "Key Track", Range (0, 100), 40, "%"));
        l.add (floatParam ("fenv", "Filter Env", Range (-100, 100), 40, "%"));
        addAdsr (l, "f", "Filter", 1, 250, 20, 200);
        addAdsr (l, "a", "Amp", 1, 300, 70, 220);
        l.add (choiceP ("lfowave", "LFO Wave", lfoWaveNames(), 0));
        l.add (choiceP ("lfosync", "LFO Rate", syncNames(), 8));
        l.add (floatParam ("lfodepth", "LFO Depth", Range (0, 100), 0, "%"));
        l.add (choiceP ("lfodest", "LFO Target", { "Cutoff", "Pitch", "Volume", "Pan" }, 0));
        l.add (choiceP ("arp", "Arpeggio", { "Off", "Up", "Down", "Up-Down", "Random", "As played" }, 1));
        l.add (choiceP ("arprate", "Arp Rate", { "1/8", "1/16", "1/16 triplet", "1/32" }, 1));
        l.add (floatParam ("arpoct", "Arp Octaves", Range (1, 4, 1), 2, ""));
        l.add (floatParam ("arpgate", "Arp Gate", Range (5, 100), 55, "%"));
        l.add (floatParam ("swing", "Swing", Range (0, 60), 0, "%"));
        l.add (floatParam ("seqdepth", "Step Filter", Range (0, 100), 50, "%"));
        l.add (choiceP ("seqdest", "Steps Control", { "Filter", "Volume" }, 0));
        const float defSteps[16] { 90, 30, 60, 20, 80, 40, 55, 15, 95, 35, 65, 25, 75, 45, 50, 10 };
        for (int s = 1; s <= 16; ++s) l.add (floatParam ("st" + juce::String (s), "Step " + juce::String (s), Range (0, 100), defSteps[s - 1], "%"));
        l.add (floatParam ("decibits", "Decimator Bits", Range (1, 16), 16, ""));
        l.add (floatParam ("decimix", "Decimator", Range (0, 100), 0, "%"));
        l.add (floatParam ("chorus", "Chorus", Range (0, 100), 20, "%"));
        l.add (floatParam ("phaser", "Phaser", Range (0, 100), 0, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 30, "%"));
        l.add (choiceP ("dlytime", "Delay Time", syncNames(), 7));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 90), 40, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 20, "%"));
        l.add (floatParam ("revsize", "Reverb Size", Range (0, 100), 70, "%"));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 40, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -10, "dB"));
        return l;
    }

    std::atomic<int> liveStep { -1 };

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) v = {};
        chorus.prepare (sr); delay.prepare (sr); room.prepare (sr);
        held.clear(); arpIndex = 0; stepClock = 0; lastStepInt = -1;
    }

private:
    struct Voice
    {
        int note = -1; double freq = 440, curFreq = 440; float vel = 1; juce::int64 age = 0;
        double pAge = 0;   // samples since the pitch envelope started
        std::array<std::array<Osc, 7>, 3> osc; Svf f1, f2, f1r, f2r; Adsr amp, fenv;
        int gateLeft = -1;   // arp notes end by themselves
    };
    std::array<Voice, 16> voices;
    std::vector<int> held;          // keys down, in the order played
    std::vector<int> order;         // the arp's current note order
    int arpIndex = 0, lastStepInt = -1, arpDir = 1;
    double stepClock = 0;
    Lfo lfo;
    Chorus chorus; Phaser phaser; Delay delay; Room room; Crusher crusher;
    juce::Random rnd;
    float seqOct = 0, seqGain = 1, seqGainNow = 1;

    int playMode() const { return (int) param ("mono"); }   // 0 poly, 1 mono, 2 legato
    void startVoice (int note, float vel, int gateSamples)
    {
        const int mode = playMode();
        if (mode == 0)
        {
            auto& v = allocateVoice (voices, note, ageCounter, 16);
            const bool fresh = ! v.amp.active();
            v.note = note; v.freq = midiHz (note); v.vel = vel;
            if (fresh || param ("glide") < 1.0f) v.curFreq = v.freq;
            if (fresh) randomisePhases (v);
            v.amp.on(); v.fenv.on(); v.pAge = 0;
            v.gateLeft = gateSamples;
            return;
        }
        // mono / legato: one voice that slides from note to note
        auto& v = voices[0];
        for (size_t i = 1; i < voices.size(); ++i) if (voices[i].amp.active()) stopVoice (voices[i]);
        const bool sounding = v.amp.active() && v.amp.stage != Adsr::Release;
        if (! v.amp.active()) { v.curFreq = midiHz (note); randomisePhases (v); }
        v.note = note; v.freq = midiHz (note); v.vel = vel; v.gateLeft = gateSamples;
        if (param ("glide") < 1.0f) v.curFreq = v.freq;
        if (mode == 1 || ! sounding) { v.amp.on(); v.fenv.on(); v.pAge = 0; }
    }
    void stopVoice (Voice& v) { v.amp.off(); v.fenv.off(); }
    // unison copies start at different points of the wave, so a big stack doesn't spike on the attack
    void randomisePhases (Voice& v) { for (auto& o3 : v.osc) for (size_t u = 0; u < o3.size(); ++u) o3[u].phase = u == 0 ? 0.0 : rnd.nextDouble(); }

    bool arpOn() const { return param ("arp") > 0.5f; }

    void noteOn (int note, float vel) override
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        lastVel = vel;
        if (! arpOn()) startVoice (note, vel, -1);
    }
    void noteOff (int note) override
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        if (arpOn()) return;
        if (playMode() != 0 && voices[0].note == note && ! held.empty())
        {
            // mono: fall back to the key still held, without a new attack
            auto& v = voices[0];
            v.note = held.back(); v.freq = midiHz (v.note);
            if (param ("glide") < 1.0f) v.curFreq = v.freq;
            return;
        }
        for (auto& v : voices) if (v.note == note && v.amp.active() && v.gateLeft < 0) stopVoice (v);
    }
    float lastVel = 0.8f;

    void buildOrder()
    {
        order.clear();
        const int mode = (int) param ("arp");
        std::vector<int> base = held;
        if (mode != 5) std::sort (base.begin(), base.end());
        const int octs = (int) param ("arpoct");
        for (int o = 0; o < octs; ++o) for (int n : base) if (n + 12 * o < 128) order.push_back (n + 12 * o);
        if (mode == 2) std::reverse (order.begin(), order.end());
    }

    double stepBeats() const { static const double r[] { 0.5, 0.25, 1.0 / 6.0, 0.125 }; return r[juce::jlimit (0, 3, (int) param ("arprate"))]; }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        // ---- the clock: steps in time with the song (or free when stopped) ----
        const double beatsPerSample = getBpm() / 60.0 / sr;
        const double sb = stepBeats();
        if (auto ppq = getPpq(); ppq && from == 0) stepClock = *ppq / sb;
        const float swing = param ("swing") * 0.01f;
        const bool arp = arpOn();
        const int unison = (int) param ("unison");
        const float det = param ("detune") * 0.01f, width = param ("width") * 0.01f;
        const int ftype = (int) param ("ftype");
        const float cutoff = param ("cutoff"), reso = param ("reso") * 0.01f, key = param ("key") * 0.01f, fenvAmt = param ("fenv") * 0.01f;
        const float fa = param ("fa"), fd = param ("fd"), fs = param ("fs") * 0.01f, fr = param ("fr");
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        const float lfoDepth = param ("lfodepth") * 0.01f;
        const int lfoDest = (int) param ("lfodest");
        const bool seqVol = param ("seqdest") > 0.5f;
        const float glideCoef = glideK (param ("glide"));
        const float penv = param ("penv"), pTimeS = (float) (param ("ptime") * 0.001 * sr);
        double uniMul[7];
        for (int u = 0; u < unison; ++u)
        {
            const float pos = unison == 1 ? 0.0f : (float) u / (unison - 1) - 0.5f;
            uniMul[u] = std::pow (2.0, det * 0.5 * pos / 12.0 * 1.2);
        }
        const double lfoHz = getBpm() / 60.0 / syncBeats ((int) param ("lfosync"));
        const int lfoWave = (int) param ("lfowave");
        const float seqDepth = param ("seqdepth") * 0.01f;
        const float velAmt = param ("velocity") * 0.01f;
        int wave[3]; float mult[3], lev[3];
        for (int k = 0; k < 3; ++k)
        {
            const juce::String p = "o" + juce::String (k + 1);
            wave[k] = (int) param ((p + "wave").toRawUTF8());
            mult[k] = std::pow (2.0f, param ((p + "oct").toRawUTF8()) + param ((p + "semi").toRawUTF8()) / 12.0f + param ((p + "fine").toRawUTF8()) / 1200.0f);
            lev[k] = param ((p + "level").toRawUTF8()) * 0.01f;
        }
        const int gateSamples = (int) (sb * 60.0 / getBpm() * sr * param ("arpgate") * 0.01f);

        for (int i = from; i < to; ++i)
        {
            stepClock += beatsPerSample / sb;
            // swing pushes every second step later
            const double s = stepClock - ((((int) std::floor (stepClock)) & 1) ? swing * 0.5 : 0.0);
            const int stepInt = (int) std::floor (s);
            if (stepInt != lastStepInt)
            {
                lastStepInt = stepInt;
                const int st = ((stepInt % 16) + 16) % 16;
                liveStep = st;
                const float stepV = param (("st" + juce::String (st + 1)).toRawUTF8()) * 0.01f;
                seqOct = seqVol ? 0.0f : seqDepth * 5.0f * (stepV - 0.5f);
                seqGain = seqVol ? 1.0f - seqDepth * (1.0f - stepV) : 1.0f;
                if (arp && ! held.empty())
                {
                    buildOrder();
                    const int mode = (int) param ("arp");
                    int idx;
                    if (mode == 4) idx = rnd.nextInt ((int) order.size());
                    else if (mode == 3)
                    {
                        if (order.size() > 1) { arpIndex += arpDir; if (arpIndex >= (int) order.size() - 1 || arpIndex <= 0) arpDir = -arpDir; }
                        idx = juce::jlimit (0, (int) order.size() - 1, arpIndex);
                    }
                    else idx = arpIndex++ % (int) order.size();
                    startVoice (order[(size_t) idx], lastVel, juce::jmax (1, gateSamples));
                }
            }
            const float lfoV = lfo.next (lfoWave, lfoHz, sr);
            seqGainNow += (seqGain - seqGainNow) * 0.006f;   // steps as a volume gate, without clicks
            const float lfoCut = lfoDest == 0 ? lfoDepth * 3.0f * lfoV : 0.0f;
            const float lfoSemis = lfoDest == 1 ? lfoDepth * 12.0f * lfoV : 0.0f;
            const float lfoGain = lfoDest == 2 ? 1.0f - lfoDepth * (0.5f - 0.5f * lfoV) : 1.0f;
            const float lfoPan = lfoDest == 3 ? lfoDepth * lfoV : 0.0f;
            float L = 0, R = 0;
            for (auto& v : voices)
            {
                if (! v.amp.active()) continue;
                if (v.gateLeft > 0 && --v.gateLeft == 0) stopVoice (v);
                const float ae = v.amp.next (aa, ad, as, ar, sr), fe = v.fenv.next (fa, fd, fs, fr, sr);
                v.curFreq += (v.freq - v.curFreq) * glideCoef;
                float semis = lfoSemis;
                if (penv != 0.0f && v.pAge < pTimeS) { const float t = 1.0f - (float) v.pAge / pTimeS; semis += penv * t * t; }
                v.pAge += 1.0;
                const double baseF = v.curFreq * (semis != 0.0f ? std::pow (2.0, semis / 12.0) : 1.0);
                float sl = 0, sr2 = 0;
                for (int k = 0; k < 3; ++k)
                {
                    if (lev[k] <= 0.001f) continue;
                    for (int u = 0; u < unison; ++u)
                    {
                        const float pos = unison == 1 ? 0.0f : (float) u / (unison - 1) - 0.5f;
                        const double f = baseF * mult[k] * uniMul[u];
                        const float x = v.osc[(size_t) k][(size_t) u].next (wave[k], f, sr) * lev[k];
                        const float pan = 0.5f + width * pos;
                        sl += x * (1 - pan); sr2 += x * pan;
                    }
                }
                const float norm = 1.0f / std::sqrt ((float) unison);
                if ((i & 15) == 0 || i == from)
                {
                    const float fc = cutoff * std::pow ((float) (v.curFreq / 261.63), key) * std::pow (2.0f, fenvAmt * 6.0f * fe + lfoCut + seqOct);
                    v.f1.set (fc, reso, sr); v.f2.set (fc, reso * 0.5f, sr); v.f1r.set (fc, reso, sr); v.f2r.set (fc, reso * 0.5f, sr);
                }
                const int mode = ftype == 2 ? 1 : ftype == 3 ? 2 : 0;
                float yl = v.f1.process (sl * norm, mode), yr = v.f1r.process (sr2 * norm, mode);
                if (ftype == 0) { yl = v.f2.process (yl, 0); yr = v.f2r.process (yr, 0); }
                const float g = ae * (1.0f - velAmt + velAmt * v.vel) * 0.5f;
                L += yl * g; R += yr * g;
            }
            const float out = seqGainNow * lfoGain;
            b.addSample (0, i, L * out * (1.0f - juce::jmax (0.0f, lfoPan)));
            b.addSample (1, i, R * out * (1.0f + juce::jmin (0.0f, lfoPan)));
        }
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        crusher.process (b, n, sr, param ("decimix") * 0.01f, param ("decibits"), (float) sr * 0.5f);
        chorus.process (b, n, sr, param ("chorus") * 0.01f);
        phaser.process (b, n, sr, param ("phaser") * 0.01f, 0.3f, 0.8f, 0.6f);
        const double d = beatsToSec (syncBeats ((int) param ("dlytime")));
        delay.process (b, n, sr, param ("dlymix") * 0.01f, d, d, param ("dlyfb") * 0.01f, true, 5000.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f);
    }
};

// =============================================================================
//  SKETCH
// =============================================================================
namespace
{
    const WaveBank& sketchBank()
    {
        static const WaveBank bank = []
        {
            WaveBank b;
            std::vector<std::vector<std::pair<float, float>>> shapes;
            auto make = [] (std::function<std::pair<float, float> (int)> fn) { std::vector<std::pair<float, float>> h; for (int k = 1; k <= 512; ++k) h.push_back (fn (k)); return h; };
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { k == 1 ? 1.0f : 0.0f, 0.0f }; }));                                    // Sine
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { k % 2 ? 1.0f / (k * k) * (((k / 2) % 2) ? -1.0f : 1.0f) : 0.0f, 0.0f }; }));   // Round (triangle)
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { 1.0f / k, 0.0f }; }));                                                // Saw
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { k % 2 ? 1.0f / k : 0.0f, 0.0f }; }));                                // Square
            shapes.push_back (make ([] (int k) { const float a[] { 1, 0.5f, 0.7f, 0.1f, 0.35f, 0.25f, 0.05f, 0.2f }; return std::pair<float, float> { k <= 8 ? a[k - 1] : 0.15f / k, k * 0.137f }; }));   // Scribble
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { k % 2 ? 1.0f / std::sqrt ((float) k) * (k > 1 ? 0.6f : 1.0f) : 0.0f, k % 4 == 3 ? 0.5f : 0.0f }; }));   // Hollow
            shapes.push_back (make ([] (int k) { const float a[] { 1, 0, 0.6f, 0, 0.4f, 0.5f, 0, 0.3f }; return std::pair<float, float> { k <= 8 ? a[k - 1] : 0.0f, 0.25f }; }));   // Bumps
            shapes.push_back (make ([] (int k) { return std::pair<float, float> { 1.0f / std::sqrt ((float) k), 0.0f }; }));                           // Buzz
            b.build (shapes);
            return b;
        }();
        return bank;
    }
    const juce::StringArray sketchShapeNames { "Sine", "Round", "Saw", "Square", "Scribble", "Hollow", "Bumps", "Buzz" };
}

class SketchFx : public CharacterSynth
{
public:
    SketchFx() : CharacterSynth ("sketch", "Sketch", layout()) { sketchBank(); }

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        for (int k = 1; k <= 3; ++k)
        {
            const juce::String p = "o" + juce::String (k), N = "Osc " + juce::String (k);
            l.add (floatParam (p + "shape", N + " Shape", Range (0, 7), k == 1 ? 2 : k == 2 ? 4 : 3, ""));
            l.add (floatParam (p + "oct", N + " Octave", Range (-3, 3, 1), k == 3 ? -1 : 0, ""));
            l.add (floatParam (p + "det", N + " Detune", Range (-50, 50), k == 2 ? 8 : 0, "ct"));
            l.add (floatParam (p + "vol", N + " Volume", Range (0, 100), k == 1 ? 80 : k == 2 ? 50 : 35, "%"));
            l.add (floatParam (p + "cut", N + " Tone", skewed (200, 20000, 3000), 20000, "Hz"));
            l.add (floatParam (p + "bits", N + " Bits", Range (1, 16), 16, ""));
            l.add (floatParam (p + "crush", N + " Crush", Range (0, 100), 0, "%"));
        }
        l.add (choiceP ("ftype", "Filter", { "Low-pass", "High-pass", "Band-pass", "Peak" }, 0));
        l.add (floatParam ("cutoff", "Cutoff", skewed (40, 20000, 1500), 3500, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 25, "%"));
        l.add (floatParam ("trk", "Key Track", Range (0, 100), 50, "%"));
        l.add (floatParam ("fenv", "Filter Env", Range (-100, 100), 30, "%"));
        addAdsr (l, "f", "Filter", 5, 400, 40, 400);
        addAdsr (l, "a", "Amp", 3, 400, 80, 350);
        for (int k = 1; k <= 2; ++k)
        {
            const juce::String p = "l" + juce::String (k), N = "LFO " + juce::String (k);
            l.add (choiceP (p + "wave", N + " Wave", lfoWaveNames(), 0));
            l.add (floatParam (p + "rate", N + " Speed", skewed (0.05f, 20, 2), k == 1 ? 5 : 0.4f, "Hz"));
            l.add (floatParam (p + "depth", N + " Depth", Range (0, 100), 0, "%"));
            l.add (choiceP (p + "dest", N + " To", { "Pitch", "Filter", "Shape", "Volume", "Pan" }, k == 1 ? 0 : 2));
        }
        l.add (floatParam ("glide", "Glide", skewed (0, 1500, 150), 0, "ms"));
        l.add (floatParam ("voices", "Voices", Range (1, 16, 1), 9, ""));
        l.add (floatParam ("enhance", "Enhance", Range (0, 100), 40, "%"));
        l.add (choiceP ("dlytime", "Delay Time", syncNames(), 7));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 90), 35, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 0, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 15, "%"));
        l.add (floatParam ("revsize", "Room", Range (0, 100), 55, "%"));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 50, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -10, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) v = {};
        delay.prepare (sr); room.prepare (sr);
        haas.assign ((size_t) (sr * 0.03) + 4, 0.0f); hpos = 0;
    }

private:
    struct Voice
    {
        int note = -1; double freq = 440, target = 440; float vel = 1; juce::int64 age = 0;
        double ph[3] {}; float tone[3] {}, held[3] {}; double crushAcc[3] {};
        Svf f; Adsr amp, fenv; Lfo l1, l2; float pan = 0.5f;
    };
    std::array<Voice, 16> voices;
    Delay delay; Room room;
    std::vector<float> haas; int hpos = 0;

    void noteOn (int note, float vel) override
    {
        auto& v = allocateVoice (voices, note, ageCounter, (int) param ("voices"));
        const double f = midiHz (note);
        v.freq = param ("glide") >= 1 && lastFreq > 0 ? lastFreq : f;
        v.target = f; lastFreq = f; v.note = note; v.vel = vel;
        v.pan = 0.5f + (juce::Random::getSystemRandom().nextFloat() - 0.5f) * param ("enhance") * 0.006f;
        v.amp.on(); v.fenv.on();
    }
    void noteOff (int note) override { for (auto& v : voices) if (v.note == note && v.amp.active()) { v.amp.off(); v.fenv.off(); } }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        const auto& bank = sketchBank();
        float shape[3], mult[3], vol[3], toneK[3], bitsQ[3], crush[3];
        for (int k = 0; k < 3; ++k)
        {
            const juce::String p = "o" + juce::String (k + 1);
            shape[k] = param ((p + "shape").toRawUTF8());
            mult[k] = std::pow (2.0f, param ((p + "oct").toRawUTF8()) + param ((p + "det").toRawUTF8()) / 1200.0f);
            vol[k] = param ((p + "vol").toRawUTF8()) * 0.01f;
            toneK[k] = onePoleK (param ((p + "cut").toRawUTF8()), sr);
            const float bits = param ((p + "bits").toRawUTF8());
            bitsQ[k] = bits >= 15.9f ? 0.0f : std::pow (2.0f, bits - 1.0f);
            crush[k] = param ((p + "crush").toRawUTF8()) * 0.01f;
        }
        const int ftype = (int) param ("ftype");
        const float cutoff = param ("cutoff"), reso = param ("reso") * 0.01f, trk = param ("trk") * 0.01f, fenvAmt = param ("fenv") * 0.01f;
        const float fa = param ("fa"), fd = param ("fd"), fs = param ("fs") * 0.01f, fr = param ("fr");
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        int lw[2], ldst[2]; float lrate[2], ldep[2];
        for (int k = 0; k < 2; ++k)
        {
            const juce::String p = "l" + juce::String (k + 1);
            lw[k] = (int) param ((p + "wave").toRawUTF8()); lrate[k] = param ((p + "rate").toRawUTF8());
            ldep[k] = param ((p + "depth").toRawUTF8()) * 0.01f; ldst[k] = (int) param ((p + "dest").toRawUTF8());
        }
        const float gk = glideK (param ("glide")), velAmt = param ("velocity") * 0.01f;
        for (auto& v : voices)
        {
            if (! v.amp.active()) continue;
            for (int i = from; i < to; ++i)
            {
                v.freq += gk * (v.target - v.freq);
                float mod[5] {};   // pitch, filter, shape, volume, pan
                mod[ldst[0]] += ldep[0] * v.l1.next (lw[0], lrate[0], sr);
                mod[ldst[1]] += ldep[1] * v.l2.next (lw[1], lrate[1], sr);
                const float ae = v.amp.next (aa, ad, as, ar, sr), fe = v.fenv.next (fa, fd, fs, fr, sr);
                const double base = v.freq * std::pow (2.0, mod[0] * 0.5);   // up to half an octave of wobble
                float x = 0;
                for (int k = 0; k < 3; ++k)
                {
                    if (vol[k] <= 0.001f) continue;
                    const double f = base * mult[k];
                    v.ph[k] += f / sr; if (v.ph[k] >= 1) v.ph[k] -= std::floor (v.ph[k]);
                    float s = bank.morph (juce::jlimit (0.0f, 7.0f, shape[k] + mod[2] * 3.0f), f, v.ph[k]);
                    v.tone[k] += toneK[k] * (s - v.tone[k]);
                    s = v.tone[k];
                    if (bitsQ[k] > 0) s = std::round (s * bitsQ[k]) / bitsQ[k];
                    if (crush[k] > 0.001f)
                    {
                        v.crushAcc[k] += std::pow (0.02, (double) crush[k]);
                        if (v.crushAcc[k] >= 1.0) { v.crushAcc[k] -= 1.0; v.held[k] = s; }
                        s = v.held[k];
                    }
                    x += s * vol[k];
                }
                if ((i & 15) == 0 || i == from)
                    v.f.set (cutoff * std::pow ((float) (v.freq / 261.63), trk) * std::pow (2.0f, fenvAmt * 6.0f * fe + mod[1] * 3.0f), reso, sr);
                const int mode = ftype == 0 ? 0 : ftype == 1 ? 2 : 1;
                float y = v.f.process (x, mode);
                if (ftype == 3) y = x + y;   // peak: the band boosted on top of the full sound
                const float g = ae * (1.0f - velAmt + velAmt * v.vel) * (1.0f + mod[3]) * 0.4f;
                const float pan = juce::jlimit (0.0f, 1.0f, v.pan + mod[4] * 0.5f);
                b.addSample (0, i, y * g * (1 - pan) * 1.4f);
                b.addSample (1, i, y * g * pan * 1.4f);
            }
        }
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        // enhance: a touch of time between the sides
        const float enh = param ("enhance") * 0.01f;
        if (enh > 0.01f && ! haas.empty())
        {
            const int size = (int) haas.size(), d = juce::jlimit (1, size - 1, (int) (enh * 0.012 * sr));
            for (int i = 0; i < n; ++i)
            {
                haas[(size_t) hpos] = b.getSample (1, i);
                b.setSample (1, i, haas[(size_t) ((hpos - d + size) % size)]);
                hpos = (hpos + 1) % size;
            }
        }
        const double d = beatsToSec (syncBeats ((int) param ("dlytime")));
        delay.process (b, n, sr, param ("dlymix") * 0.01f, d, d, param ("dlyfb") * 0.01f, false, 6000.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f);
    }
};

// =============================================================================
//  RAVE
// =============================================================================
class RaveFx : public CharacterSynth
{
public:
    RaveFx() : CharacterSynth ("rave", "Rave", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        for (int k = 1; k <= 3; ++k)
        {
            const juce::String p = "o" + juce::String (k), N = "Osc " + juce::String (k);
            l.add (choiceP (p + "wave", N + " Wave", { "Sine", "Saw", "Square", "Triangle", "Supersaw" }, k == 3 ? 2 : 4));
            l.add (floatParam (p + "oct", N + " Octave", Range (-3, 3, 1), k == 2 ? 1 : k == 3 ? -2 : 0, ""));
            l.add (floatParam (p + "semi", N + " Semi", Range (-12, 12, 1), 0, "st"));
            l.add (floatParam (p + "fine", N + " Fine", Range (-100, 100), 0, "ct"));
            l.add (floatParam (p + "level", N + " Level", Range (0, 100), k == 1 ? 80 : 45, "%"));
        }
        l.add (floatParam ("fm", "FM 2 > 1", Range (0, 100), 0, "%"));
        l.add (floatParam ("unison", "Supersaw Voices", Range (1, 9, 1), 7, ""));
        l.add (floatParam ("detune", "Detune", Range (0, 100), 35, "%"));
        l.add (floatParam ("width", "Width", Range (0, 100), 85, "%"));
        l.add (choiceP ("ftype", "Filter", { "Low 24", "Low 12", "High", "Band" }, 0));
        l.add (floatParam ("cutoff", "Cutoff", skewed (40, 20000, 1500), 6000, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 15, "%"));
        l.add (floatParam ("key", "Key Track", Range (0, 100), 30, "%"));
        l.add (floatParam ("fenv", "Mod Env", Range (-100, 100), 20, "%"));
        addAdsr (l, "m", "Mod", 1, 300, 50, 300);
        addAdsr (l, "a", "Amp", 3, 300, 85, 350);
        l.add (choiceP ("lfosync", "LFO Rate", syncNames(), 5));
        l.add (floatParam ("lfodepth", "LFO Depth", Range (0, 100), 0, "%"));
        l.add (choiceP ("lfodest", "LFO To", { "Cutoff", "Pitch", "Volume", "Detune" }, 0));
        l.add (floatParam ("gate", "Gater", Range (0, 100), 0, "%"));
        l.add (choiceP ("gaterate", "Gate Rate", { "1/8", "1/16", "1/32" }, 1));
        l.add (choiceP ("gatepat", "Gate Pattern", { "Straight", "Offbeat", "Trance 1", "Trance 2", "Stutter" }, 2));
        l.add (floatParam ("chorus", "Chorus", Range (0, 100), 0, "%"));
        l.add (floatParam ("phaser", "Phaser", Range (0, 100), 0, "%"));
        l.add (floatParam ("flanger", "Flanger", Range (0, 100), 0, "%"));
        l.add (floatParam ("drive", "Drive", Range (0, 100), 0, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 30, "%"));
        l.add (choiceP ("dlyl", "Delay Left", syncNames(), 5));
        l.add (choiceP ("dlyr", "Delay Right", syncNames(), 7));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 90), 40, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 25, "%"));
        l.add (floatParam ("revsize", "Reverb Size", Range (0, 100), 85, "%"));
        l.add (floatParam ("revdamp", "Reverb Damp", Range (0, 100), 40, "%"));
        l.add (floatParam ("eqlow", "EQ Low", Range (-12, 12), 0, "dB"));
        l.add (floatParam ("eqhigh", "EQ High", Range (-12, 12), 0, "dB"));
        l.add (floatParam ("glide", "Glide", skewed (0, 1500, 150), 0, "ms"));
        l.add (floatParam ("voices", "Voices", Range (1, 16, 1), 12, ""));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 30, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -12, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) { v = {}; for (auto& o : v.saws) for (auto& s : o) s.phase = juce::Random::getSystemRandom().nextDouble(); }
        chorus.prepare (sr); flanger.prepare (sr); delay.prepare (sr); room.prepare (sr);
        gatePhase = 0;
    }

private:
    struct Voice
    {
        int note = -1; double freq = 440, target = 440; float vel = 1; juce::int64 age = 0;
        std::array<Osc, 3> osc; std::array<std::array<Osc, 9>, 3> saws; Svf fl[2], fl2[2]; Adsr amp, menv;
    };
    std::array<Voice, 16> voices;
    Lfo lfo;
    Chorus chorus; Phaser phaser; Flanger flanger; Delay delay; Room room; Gater gater; Eq3 eq;
    double gatePhase = 0;

    void noteOn (int note, float vel) override
    {
        auto& v = allocateVoice (voices, note, ageCounter, (int) param ("voices"));
        const double f = midiHz (note);
        v.freq = param ("glide") >= 1 && lastFreq > 0 ? lastFreq : f;
        v.target = f; lastFreq = f; v.note = note; v.vel = vel;
        v.amp.on(); v.menv.on();
    }
    void noteOff (int note) override { for (auto& v : voices) if (v.note == note && v.amp.active()) { v.amp.off(); v.menv.off(); } }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        int wave[3]; float mult[3], lev[3];
        for (int k = 0; k < 3; ++k)
        {
            const juce::String p = "o" + juce::String (k + 1);
            wave[k] = (int) param ((p + "wave").toRawUTF8());
            mult[k] = std::pow (2.0f, param ((p + "oct").toRawUTF8()) + param ((p + "semi").toRawUTF8()) / 12.0f + param ((p + "fine").toRawUTF8()) / 1200.0f);
            lev[k] = param ((p + "level").toRawUTF8()) * 0.01f;
        }
        const float fm = param ("fm") * 0.01f;
        const int uni = (int) param ("unison");
        const float det = param ("detune") * 0.01f, width = param ("width") * 0.01f;
        const int ftype = (int) param ("ftype");
        const float cutoff = param ("cutoff"), reso = param ("reso") * 0.01f, key = param ("key") * 0.01f, menvAmt = param ("fenv") * 0.01f;
        const float ma = param ("ma"), md = param ("md"), ms = param ("ms") * 0.01f, mr = param ("mr");
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        const double lfoHz = getBpm() / 60.0 / syncBeats ((int) param ("lfosync"));
        const float lfoDepth = param ("lfodepth") * 0.01f; const int lfoDest = (int) param ("lfodest");
        const float gk = glideK (param ("glide")), velAmt = param ("velocity") * 0.01f;
        // the classic supersaw spread: uneven offsets, the middle one strongest
        static const float spread[9] { 0.0f, -0.11f, 0.11f, -0.06f, 0.06f, -0.03f, 0.03f, -0.015f, 0.015f };
        for (int i = from; i < to; ++i)
        {
            const float lv = lfo.next (LTriangle, lfoHz, sr) * lfoDepth;
            float L = 0, R = 0;
            for (auto& v : voices)
            {
                if (! v.amp.active()) continue;
                v.freq += gk * (v.target - v.freq);
                const float ae = v.amp.next (aa, ad, as, ar, sr), me = v.menv.next (ma, md, ms, mr, sr);
                const double base = v.freq * (lfoDest == 1 ? std::pow (2.0, lv * 0.25) : 1.0);
                float sl = 0, srr = 0;
                // osc 2 first: it can frequency-modulate osc 1
                float o2 = 0;
                for (int k : { 1, 0, 2 })
                {
                    if (lev[k] <= 0.001f && ! (k == 1 && fm > 0)) continue;
                    const double f = base * mult[k];
                    if (wave[k] == 4)
                    {
                        const float d = det * (lfoDest == 3 ? juce::jlimit (0.0f, 1.0f, 1.0f + lv) : 1.0f);
                        float xl = 0, xr = 0;
                        for (int u = 0; u < uni; ++u)
                        {
                            const float x = v.saws[(size_t) k][(size_t) u].next (Saw, f * (1.0 + spread[u] * d), sr) * (u == 0 ? 1.0f : 0.8f);
                            const float pan = 0.5f + width * (u == 0 ? 0.0f : (u % 2 ? -0.5f : 0.5f) * (1.0f - (float) (u - 1) / 9.0f));
                            xl += x * (1 - pan); xr += x * pan;
                        }
                        const float norm = 1.6f / std::sqrt ((float) uni);
                        if (k == 1) o2 = (xl + xr) * 0.5f * norm;
                        sl += xl * norm * lev[k]; srr += xr * norm * lev[k];
                    }
                    else
                    {
                        static const int map[] { Sine, Saw, Square, Triangle };
                        double ff = f;
                        if (k == 0 && fm > 0) ff = f * (1.0 + fm * 2.0 * o2);
                        const float x = v.osc[(size_t) k].next (map[wave[k]], ff, sr);
                        if (k == 1) o2 = x;
                        sl += x * lev[k] * 0.7f; srr += x * lev[k] * 0.7f;
                    }
                }
                if ((i & 15) == 0 || i == from)
                {
                    const float fc = cutoff * std::pow ((float) (v.freq / 261.63), key) * std::pow (2.0f, menvAmt * 6.0f * me + (lfoDest == 0 ? lv * 3.0f : 0.0f));
                    for (int c = 0; c < 2; ++c) { v.fl[c].set (fc, reso, sr); v.fl2[c].set (fc, reso * 0.4f, sr); }
                }
                const int mode = ftype == 2 ? 2 : ftype == 3 ? 1 : 0;
                float yl = v.fl[0].process (sl, mode), yr = v.fl[1].process (srr, mode);
                if (ftype == 0) { yl = v.fl2[0].process (yl, 0); yr = v.fl2[1].process (yr, 0); }
                const float g = ae * (1.0f - velAmt + velAmt * v.vel) * (lfoDest == 2 ? 1.0f + lv * 0.5f : 1.0f) * 0.35f;
                L += yl * g; R += yr * g;
            }
            b.addSample (0, i, L);
            b.addSample (1, i, R);
        }
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        static const juce::uint32 patterns[] { 0xffff, 0xaaaa, 0xb6db, 0xdb6d, 0x0f0f };
        static const double rates[] { 0.5, 0.25, 0.125 };
        gater.process (b, n, sr, param ("gate") * 0.01f, rates[(int) param ("gaterate")], getBpm(), getPpq(), gatePhase, patterns[(int) param ("gatepat")], 0.6f);
        chorus.process (b, n, sr, param ("chorus") * 0.01f);
        phaser.process (b, n, sr, param ("phaser") * 0.01f);
        flanger.process (b, n, sr, param ("flanger") * 0.01f);
        const float drive = param ("drive") * 0.01f;
        if (drive > 0.001f)
        {
            const float gIn = 1.0f + drive * 8.0f, gOut = 1.0f / std::sqrt (gIn);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, fastTanh (b.getSample (c, i) * gIn) * gOut);
        }
        delay.process (b, n, sr, param ("dlymix") * 0.01f, beatsToSec (syncBeats ((int) param ("dlyl"))), beatsToSec (syncBeats ((int) param ("dlyr"))),
                       param ("dlyfb") * 0.01f, false, 6000.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f, param ("revdamp") * 0.01f);
        eq.process (b, n, sr, param ("eqlow"), param ("eqhigh"));
    }
};

// =============================================================================
//  PATCHBAY
// =============================================================================
namespace
{
    const juce::StringArray patchSources { "Off", "LFO", "Sample & Hold", "Env 1", "Env 2", "VCO 2", "Noise", "Velocity", "Mod wheel", "Key" };
    const juce::StringArray patchDests { "VCO 1 pitch", "VCO 2 pitch", "Pulse width", "Cutoff", "Resonance", "VCA", "LFO rate", "Pan" };
    const juce::StringArray footage { "32'", "16'", "8'", "4'", "2'" };
}

class PatchbayFx : public CharacterSynth
{
public:
    static constexpr int numCables = 6;
    PatchbayFx() : CharacterSynth ("patchbay", "Patchbay", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("v1wave", "VCO 1 Wave", { "Saw", "Square", "Triangle", "Sine" }, 1));
        l.add (choiceP ("v1range", "VCO 1 Range", footage, 2));
        l.add (floatParam ("v1pw", "VCO 1 Pulse Width", Range (5, 95), 50, "%"));
        l.add (choiceP ("v2wave", "VCO 2 Wave", { "Saw", "Square", "Triangle", "Sine" }, 0));
        l.add (choiceP ("v2range", "VCO 2 Range", footage, 2));
        l.add (floatParam ("v2det", "VCO 2 Detune", Range (-100, 100), 7, "ct"));
        l.add (choiceP ("v2sync", "VCO 2 Sync", { "Free", "Sync to 1" }, 0));
        l.add (floatParam ("mix1", "Mix VCO 1", Range (0, 100), 80, "%"));
        l.add (floatParam ("mix2", "Mix VCO 2", Range (0, 100), 0, "%"));
        l.add (floatParam ("mixnoise", "Mix Noise", Range (0, 100), 0, "%"));
        l.add (choiceP ("vcftype", "VCF", { "Low", "Band", "High" }, 0));
        l.add (floatParam ("cutoff", "Cutoff", skewed (30, 18000, 1000), 48, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 45, "%"));
        l.add (floatParam ("drive", "Drive", Range (0, 100), 30, "%"));
        addAdsr (l, "e1", "Env 1", 2, 350, 30, 300);
        l.add (floatParam ("e1amt", "Env 1 > Cutoff", Range (-100, 100), 5, "%"));
        addAdsr (l, "e2", "Env 2", 110, 420, 10, 90);
        l.add (choiceP ("lfowave", "LFO Wave", lfoWaveNames(), 1));
        l.add (floatParam ("lforate", "LFO Rate", skewed (0.05f, 30, 3), 2, "Hz"));
        for (int c = 1; c <= numCables; ++c)
        {
            const juce::String p = "c" + juce::String (c), N = "Cable " + juce::String (c);
            l.add (choiceP (p + "src", N + " From", patchSources, c == 1 ? 1 : c == 2 ? 7 : 0));
            l.add (choiceP (p + "dst", N + " To", patchDests, c == 1 ? 2 : c == 2 ? 3 : 0));
            l.add (floatParam (p + "amt", N + " Amount", Range (-100, 100), 0, "%"));
        }
        l.add (floatParam ("glide", "Glide", skewed (0, 1500, 150), 0, "ms"));
        l.add (floatParam ("voices", "Voices", Range (1, 10, 1), 1, ""));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 40, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), 2, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) v = {};
    }

private:
    struct Voice
    {
        int note = -1; double freq = 440, target = 440; float vel = 1; juce::int64 age = 0;
        Osc v1, v2, noise; Svf f, f2; Adsr amp, e1; Lfo lfo; float sh = 0;
        float noteLevel() const { return amp.level; }
    };
    std::array<Voice, 10> voices;

    void noteOn (int note, float vel) override
    {
        auto& v = allocateVoice (voices, note, ageCounter, (int) param ("voices"));
        const double f = midiHz (note);
        v.freq = param ("glide") >= 1 && lastFreq > 0 ? lastFreq : f;
        v.target = f; lastFreq = f; v.note = note; v.vel = vel;
        v.amp.on(); v.e1.on();
    }
    void noteOff (int note) override { for (auto& v : voices) if (v.note == note && v.amp.active()) { v.amp.off(); v.e1.off(); } }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        static const int wmap[] { Saw, Square, Triangle, Sine };
        const int w1 = wmap[(int) param ("v1wave")], w2 = wmap[(int) param ("v2wave")];
        const float r1 = std::pow (2.0f, (float) ((int) param ("v1range") - 2)), r2 = std::pow (2.0f, (float) ((int) param ("v2range") - 2) + param ("v2det") / 1200.0f);
        const bool sync = param ("v2sync") > 0.5f;
        const float pw = param ("v1pw") * 0.01f, m1 = param ("mix1") * 0.01f, m2 = param ("mix2") * 0.01f, mn = param ("mixnoise") * 0.01f;
        const int vtype = (int) param ("vcftype");
        const float cutoff = param ("cutoff"), reso = param ("reso") * 0.01f, drive = param ("drive") * 0.01f, e1amt = param ("e1amt") * 0.01f;
        const float e1a = param ("e1a"), e1d = param ("e1d"), e1s = param ("e1s") * 0.01f, e1r = param ("e1r");
        const float e2a = param ("e2a"), e2d = param ("e2d"), e2s = param ("e2s") * 0.01f, e2r = param ("e2r");
        const int lw = (int) param ("lfowave"); const float lrate = param ("lforate");
        int src[numCables], dst[numCables]; float amt[numCables];
        for (int c = 0; c < numCables; ++c)
        {
            const juce::String p = "c" + juce::String (c + 1);
            src[c] = (int) param ((p + "src").toRawUTF8()); dst[c] = (int) param ((p + "dst").toRawUTF8()); amt[c] = param ((p + "amt").toRawUTF8()) * 0.01f;
        }
        const float gk = glideK (param ("glide")), velAmt = param ("velocity") * 0.01f;
        for (auto& v : voices)
        {
            if (! v.amp.active()) continue;
            for (int i = from; i < to; ++i)
            {
                v.freq += gk * (v.target - v.freq);
                const float e2 = v.amp.next (e2a, e2d, e2s, e2r, sr), e1 = v.e1.next (e1a, e1d, e1s, e1r, sr);
                // the patch: what each cable carries, summed at each destination
                float in[8] {};
                float lfoRateMod = 0;
                for (int c = 0; c < numCables; ++c) if (src[c] > 0 && dst[c] == 6) lfoRateMod += amt[c];
                const float lfoV = v.lfo.next (lw, lrate * std::pow (4.0f, lfoRateMod), sr);
                v.sh = v.lfo.held;   // sample & hold: a new random value each LFO cycle
                const float noiseV = v.noise.next (Noise, 1, sr);
                const float vco2Now = v.v2.phase < 0.5 ? 1.0f : -1.0f;   // the patchable VCO 2 output, as a square
                for (int c = 0; c < numCables; ++c)
                {
                    float s = 0;
                    switch (src[c])
                    {
                        case 1: s = lfoV; break;
                        case 2: s = v.sh; break;
                        case 3: s = e1; break;
                        case 4: s = e2; break;
                        case 5: s = vco2Now; break;
                        case 6: s = noiseV; break;
                        case 7: s = v.vel; break;
                        case 8: s = modWheel; break;
                        case 9: s = (float) ((v.freq / 261.63) - 1.0); break;
                        default: continue;
                    }
                    in[dst[c]] += s * amt[c];
                }
                const double f1 = v.freq * r1 * std::pow (2.0, in[0]), f2 = v.freq * r2 * std::pow (2.0, in[1]);
                const double before = v.v1.phase;
                const float a = v.v1.next (w1, f1, sr, juce::jlimit (0.05f, 0.95f, pw + in[2] * 0.45f));
                if (sync && v.v1.phase < before) v.v2.phase = 0;   // osc 1 wrapped: restart osc 2
                const float bb = v.v2.next (w2, f2, sr, 0.5f);
                float x = a * m1 + bb * m2 + noiseV * mn;
                if ((i & 15) == 0 || i == from)
                {
                    const float fc = cutoff * std::pow (2.0f, e1amt * 6.0f * e1 + in[3] * 4.0f);
                    v.f.set (fc, juce::jlimit (0.0f, 1.0f, reso + in[4]), sr);
                    v.f2.set (fc, 0.0f, sr);
                }
                x = v.f.process (fastTanh (x * (1.0f + drive * 3.0f)) / (1.0f + drive), vtype == 0 ? 0 : vtype == 1 ? 1 : 2);
                if (vtype == 0) x = v.f2.process (x, 0);   // the low-pass is a steep 24 dB one, like a modular's ladder
                const float g = juce::jmax (0.0f, e2 * (1.0f + in[5])) * (1.0f - velAmt + velAmt * v.vel) * 0.9f;
                const float pan = juce::jlimit (0.0f, 1.0f, 0.5f + in[7] * 0.5f);
                b.addSample (0, i, x * g * (1 - pan) * 1.4f);
                b.addSample (1, i, x * g * pan * 1.4f);
            }
        }
    }
};

// =============================================================================
//  Faceplates
// =============================================================================
namespace
{
    juce::Rectangle<float> G (float x, float y, float w, float h) { return { x, y, w, h }; }
    const juce::Colour cableColours[] { juce::Colour (0xffff4f3a), juce::Colour (0xff3ad1ff), juce::Colour (0xffffd23a),
                                        juce::Colour (0xff59e36b), juce::Colour (0xffc77bff), juce::Colour (0xffff8ad8) };

    juce::AudioProcessorEditor* twinFace (BuiltinFx& fx)
    {
        using R = FaceSection::Role;
        std::vector<FaceSection> s;
        auto layer = [&s] (const char* p, const juce::String& name, float y)
        {
            const juce::String P (p);
            auto id = [&] (const char* x) { return internId (P + x); };
            s.push_back (FaceSection { name + "  /  OSC", G (0, y, 7, 4.1f), { { id ("saw"), "SAW" }, { id ("sqr"), "PULSE" }, { id ("pw"), "PW" }, { id ("noise"), "NOISE" } },
                                       { id ("on") }, {}, 1 }.as (R::Sound).extra ({ { id ("pwm"), "PWM" }, { id ("oct"), "OCT" }, { id ("det"), "DETUNE" } }));
            s.push_back (FaceSection { name + "  /  FILTER", G (7, y, 7, 4.1f), { { id ("fenv"), "ENV" }, { id ("key"), "KEY" } }, {}, {}, 2 }
                             .filter (id ("lpf"), id ("res"), nullptr, id ("hpf")).share (0.7f));
            s.push_back (FaceSection { name + "  /  FILTER ENV", G (14, y, 4.5f, 4.1f) }.envelope (id ("fa"), id ("fd"), id ("fs"), id ("fr")));
            s.push_back (FaceSection { name + "  /  AMP", G (18.5f, y, 5.5f, 4.1f), { { id ("level"), "LEVEL" }, { id ("pan"), "PAN" } }, {}, {}, 2 }
                             .envelope (id ("va"), id ("vd"), id ("vs"), id ("vr")).share (0.66f));
        };
        layer ("u", "UPPER", 3.6f);
        layer ("l", "LOWER", 7.7f);
        s.push_back (FaceSection { "VOICE", G (0, 11.8f, 7, 4.2f), { { "ring", "RING" }, { "sub", "SUB" }, { "drift", "DRIFT" }, { "glide", "GLIDE" } } }
                         .as (R::Motion).extra ({ { "lforate", "LFO" }, { "vib", "VIBRATO" }, { "velocity", "VEL" }, { "voices", "VOICES" } }));
        s.push_back (FaceSection { "ENSEMBLE  /  DELAY  /  REVERB", G (7, 11.8f, 12, 4.2f), { { "ensemble", "ENSEMBLE" }, { "dlymix", "DELAY" }, { "revmix", "REVERB" }, { "revsize", "SIZE" } },
                                   {}, { "dlytime" }, 1 }.as (R::Effects).extra ({ { "dlyfb", "FEEDBACK" } }));
        s.push_back (FaceSection { "OUTPUT", G (19, 11.8f, 5, 4.2f), { { "volume", "VOLUME" } } });
        auto paint = [] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
        {
            // the two layers' waves, warm amber over smoked glass
            auto half = r.removeFromLeft (r.getWidth() * 0.72f);
            for (int k = 0; k < 2; ++k)
            {
                const char* p = k == 0 ? "u" : "l";
                auto P = [&] (const char* s) { return f.param ((juce::String (p) + s).toRawUTF8()); };
                const float saw = P ("saw") * 0.01f, sqr = P ("sqr") * 0.01f, pw = P ("pw") * 0.01f;
                const bool on = P ("on") > 0.5f;
                auto lane = half.removeFromTop (half.getHeight() / (2 - k)).reduced (0, 3);
                g.setColour (juce::Colour (0xffffc07a).withAlpha (0.5f)); g.setFont (theme::font (10.0f, true));
                g.drawText (k == 0 ? "UPPER" : "LOWER", lane.removeFromLeft (54), juce::Justification::centredLeft);
                drawWave (g, lane, [=] (float t) { const float ph = std::fmod (t * 2.0f, 1.0f); return on ? (saw * (2 * ph - 1) + sqr * (ph < pw ? 1.0f : -1.0f)) * 0.8f : 0.0f; },
                          k == 0 ? juce::Colour (0xffffa94d) : juce::Colour (0xffff6f3c));
            }
            // a vintage VU
            const float lvl = juce::jlimit (0.0f, 1.0f, std::sqrt (dynamic_cast<CharacterSynth&> (f).liveLevel.load()) * 1.3f);
            auto vu = r.reduced (10, 4);
            g.setColour (juce::Colour (0xfff2e3c6)); g.fillRoundedRectangle (vu, 6.0f);
            const auto c = juce::Point<float> (vu.getCentreX(), vu.getBottom() - 6);
            const float ang = juce::MathConstants<float>::pi * (1.25f + 0.5f * lvl);
            g.setColour (juce::Colour (0xff2a2622));
            g.drawLine (juce::Line<float> (c, c + juce::Point<float> (std::cos (ang), std::sin (ang)) * vu.getHeight() * 0.85f), 1.6f);
            g.setFont (theme::font (9.0f, true)); g.drawText ("VU", vu.removeFromTop (16), juce::Justification::centred);
        };
        return new SynthFace (fx, "twin", s, G (0, 0, 24, 3.6f), paint, 1240, 780);
    }

    juce::AudioProcessorEditor* nightshiftFace (NightshiftFx& fx)
    {
        using R = FaceSection::Role;
        auto osc = [] (int k, float x)
        {
            const juce::String p = "o" + juce::String (k);
            auto id = [&] (const char* s) { return internId (p + s); };
            return FaceSection { "OSC " + juce::String (k), G (x, 4.2f, 4.5f, 4), { { id ("oct"), "OCT" }, { id ("level"), "LEVEL" } }, {}, { id ("wave") }, 1 }
                       .as (R::Sound).extra ({ { id ("semi"), "SEMI" }, { id ("fine"), "FINE" } });
        };
        std::vector<FaceSection> s {
            osc (1, 0), osc (2, 4.5f), osc (3, 9),
            FaceSection { "VOICE", G (13.5f, 4.2f, 5, 4), { { "unison", "UNISON" }, { "detune", "DETUNE" }, { "width", "WIDTH" } }, {}, { "mono" }, 1 }
                .as (R::Sound).extra ({ { "glide", "GLIDE" }, { "penv", "BEND" }, { "ptime", "BEND TIME" } }),
            FaceSection { "LFO", G (18.5f, 4.2f, 5.5f, 4), { { "lfodepth", "DEPTH" } }, {}, { "lfowave", "lfosync", "lfodest" }, 1 }.as (R::Motion),
            FaceSection { "FILTER", G (0, 8.2f, 9, 4), { { "key", "KEY" }, { "fenv", "ENV" } }, { "ftype" }, {}, 1 }.filter ("cutoff", "reso", "ftype").share (0.6f),
            FaceSection { "FILTER ENV", G (9, 8.2f, 5, 4) }.envelope ("fa", "fd", "fs", "fr"),
            FaceSection { "AMP", G (14, 8.2f, 4.5f, 4) }.envelope ("aa", "ad", "as", "ar"),
            FaceSection { "ARPEGGIO", G (18.5f, 8.2f, 5.5f, 4), { { "arpoct", "OCTAVES" }, { "arpgate", "GATE" }, { "swing", "SWING" } }, {}, { "arp", "arprate" }, 1 }.as (R::Motion).onOff ("arp"),
            FaceSection { "STEPS  /  LO-FI", G (0, 12.2f, 7, 3.8f), { { "seqdepth", "STEPS" }, { "decibits", "BITS" }, { "decimix", "DECIMATE" } }, { "seqdest" }, {}, 1 }.as (R::Motion),
            FaceSection { "FX", G (7, 12.2f, 12, 3.8f), { { "chorus", "CHORUS" }, { "phaser", "PHASER" }, { "dlymix", "DELAY" }, { "revmix", "REVERB" } }, {}, { "dlytime" }, 1 }
                .as (R::Effects).extra ({ { "dlyfb", "FEEDBACK" }, { "revsize", "SIZE" } }),
            FaceSection { "OUTPUT", G (19, 12.2f, 5, 3.8f), { { "velocity", "VEL" }, { "volume", "VOLUME" } } } };
        auto* raw = &fx;
        auto paint = [raw] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
        {
            // sixteen glowing steps: the filter sequence, the playing one lit
            const int live = raw->liveStep.load();
            const float w = r.getWidth() / 16.0f;
            for (int s = 0; s < 16; ++s)
            {
                auto col = juce::Rectangle<float> (r.getX() + s * w, r.getY(), w, r.getHeight()).reduced (3, 2);
                const float v = f.param (("st" + juce::String (s + 1)).toRawUTF8()) * 0.01f;
                g.setColour (juce::Colour (0xff12204a)); g.fillRoundedRectangle (col, 3.0f);
                auto bar = col.withTop (col.getBottom() - col.getHeight() * v);
                const bool on = s == live;
                g.setColour (on ? juce::Colour (0xff9fd0ff) : juce::Colour (0xff3d7bff).withAlpha (0.75f));
                g.fillRoundedRectangle (bar, 3.0f);
                if (on) { g.setColour (juce::Colour (0xff9fd0ff).withAlpha (0.3f)); g.fillRoundedRectangle (bar.expanded (3), 5.0f); }
            }
            g.setColour (juce::Colour (0xffbcd6ff).withAlpha (0.8f)); g.setFont (theme::font (10.0f, true));
            g.drawText (f.param ("seqdest") > 0.5f ? "STEP GATE  -  DRAW THE STEPS WITH THE MOUSE" : "STEP FILTER  -  DRAW THE STEPS WITH THE MOUSE",
                        r.removeFromTop (12), juce::Justification::topLeft);
        };
        auto* face = new SynthFace (fx, "nightshift", s, G (0, 0, 24, 4.2f), paint, 1240, 780);
        face->onScreenDrag = [] (BuiltinFx& f, juce::Point<float> at)
        {
            const int step = juce::jlimit (0, 15, (int) (at.x * 16.0f));
            if (auto* q = f.state.getParameter (internId ("st" + juce::String (step + 1)))) q->setValueNotifyingHost (1.0f - at.y);
        };
        return face;
    }

    juce::AudioProcessorEditor* sketchFace (BuiltinFx& fx)
    {
        using R = FaceSection::Role;
        auto osc = [] (int k, float x)
        {
            const juce::String p = "o" + juce::String (k);
            auto id = [&] (const char* s) { return internId (p + s); };
            return FaceSection { "OSCILLATOR " + juce::String (k), G (x, 4.2f, 8, 4), { { id ("shape"), "SHAPE" }, { id ("vol"), "VOL" }, { id ("cut"), "TONE" } } }
                       .as (R::Sound).extra ({ { id ("oct"), "OCT" }, { id ("det"), "DET" }, { id ("bits"), "BITS" }, { id ("crush"), "CRUSH" } });
        };
        auto lfo = [] (int k, float x)
        {
            const juce::String p = "l" + juce::String (k);
            auto id = [&] (const char* s) { return internId (p + s); };
            return FaceSection { "LFO " + juce::String (k), G (x, 12.2f, 5, 3.8f), { { id ("rate"), "SPEED" }, { id ("depth"), "DEPTH" } }, {}, { id ("wave"), id ("dest") }, 1 }.as (R::Motion);
        };
        std::vector<FaceSection> s {
            osc (1, 0), osc (2, 8), osc (3, 16),
            FaceSection { "FILTER", G (0, 8.2f, 10, 4), { { "trk", "TRK" }, { "fenv", "ENV" } }, { "ftype" }, {}, 1 }.filter ("cutoff", "reso", "ftype").share (0.6f),
            FaceSection { "FILTER ENV", G (10, 8.2f, 5, 4) }.envelope ("fa", "fd", "fs", "fr"),
            FaceSection { "MAIN ENVELOPE", G (15, 8.2f, 5, 4) }.envelope ("aa", "ad", "as", "ar"),
            FaceSection { "PLAY", G (20, 8.2f, 4, 4), { { "glide", "GLIDE" }, { "voices", "VOICES" }, { "velocity", "VEL" } } },
            lfo (1, 0), lfo (2, 5),
            FaceSection { "STEREO  /  DELAY  /  REVERB", G (10, 12.2f, 10, 3.8f), { { "enhance", "ENHANCE" }, { "dlymix", "DELAY" }, { "revmix", "REVERB" } }, {}, { "dlytime" }, 1 }
                .as (R::Effects).extra ({ { "dlyfb", "FEED" }, { "revsize", "ROOM" } }),
            FaceSection { "OUTPUT", G (20, 12.2f, 4, 3.8f), { { "volume", "VOLUME" } } } };
        auto paint = [] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
        {
            // three hand-drawn waves on paper, in pencil
            g.setColour (juce::Colour (0xfff4efe2)); g.fillRect (r.expanded (10, 8));
            g.setColour (juce::Colour (0xff9fb8d8).withAlpha (0.35f));
            for (float y = r.getY(); y < r.getBottom(); y += 9) g.drawHorizontalLine ((int) y, r.getX() - 10, r.getRight() + 10);
            const auto& bank = sketchBank();
            const float w = r.getWidth() / 3.0f;
            const juce::Colour ink[] { juce::Colour (0xff2f6bff), juce::Colour (0xffe0482a), juce::Colour (0xff2a8a4a) };
            for (int k = 0; k < 3; ++k)
            {
                const float shape = f.param (("o" + juce::String (k + 1) + "shape").toRawUTF8());
                auto box = juce::Rectangle<float> (r.getX() + k * w, r.getY(), w, r.getHeight()).reduced (12, 10);
                juce::Path p;
                juce::Random jit (k * 31 + 7);
                for (int i = 0; i <= 160; ++i)
                {
                    const float t = i / 160.0f;
                    const float y = box.getCentreY() - bank.morph (shape, 100.0, t) * box.getHeight() * 0.4f + (jit.nextFloat() - 0.5f) * 1.2f;
                    const float x = box.getX() + t * box.getWidth();
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                g.setColour (ink[k]); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::italic)));
                const int si = juce::jlimit (0, 7, (int) std::round (shape));
                g.drawText (juce::String (k + 1) + "  " + sketchShapeNames[si], box.removeFromTop (14), juce::Justification::topLeft);
            }
        };
        return new SynthFace (fx, "sketch", s, G (0, 0, 24, 4.2f), paint, 1240, 780);
    }

    juce::AudioProcessorEditor* raveFace (BuiltinFx& fx)
    {
        using R = FaceSection::Role;
        auto osc = [] (int k, float x)
        {
            const juce::String p = "o" + juce::String (k);
            auto id = [&] (const char* s) { return internId (p + s); };
            return FaceSection { "OSC " + juce::String (k), G (x, 4, 5, 4), { { id ("oct"), "OCT" }, { id ("level"), "LEVEL" } }, {}, { id ("wave") }, 1 }
                       .as (R::Sound).extra ({ { id ("semi"), "SEMI" }, { id ("fine"), "FINE" } });
        };
        std::vector<FaceSection> s {
            osc (1, 0), osc (2, 5), osc (3, 10),
            FaceSection { "SUPERSAW  /  FM", G (15, 4, 9, 4), { { "unison", "VOICES" }, { "detune", "DETUNE" }, { "width", "WIDTH" }, { "fm", "FM 2>1" } } }
                .as (R::Sound).extra ({ { "glide", "GLIDE" } }),
            FaceSection { "FILTER", G (0, 8, 9, 4), { { "key", "KEY" }, { "fenv", "MOD ENV" } }, { "ftype" }, {}, 1 }.filter ("cutoff", "reso", "ftype").share (0.6f),
            FaceSection { "MOD ENV", G (9, 8, 5, 4) }.envelope ("ma", "md", "ms", "mr"),
            FaceSection { "AMP ENV", G (14, 8, 4.5f, 4) }.envelope ("aa", "ad", "as", "ar"),
            FaceSection { "LFO", G (18.5f, 8, 5.5f, 4), { { "lfodepth", "DEPTH" } }, {}, { "lfosync", "lfodest" }, 1 }.as (R::Motion),
            FaceSection { "GATER", G (0, 12, 6, 4), { { "gate", "DEPTH" } }, {}, { "gaterate", "gatepat" }, 1 }.as (R::Motion),
            FaceSection { "FX RACK", G (6, 12, 14, 4), { { "chorus", "CHORUS" }, { "drive", "DRIVE" }, { "dlymix", "DELAY" }, { "revmix", "REVERB" } }, {}, { "dlyl", "dlyr" }, 1 }
                .as (R::Effects).extra ({ { "phaser", "PHASER" }, { "flanger", "FLANGER" }, { "dlyfb", "FEEDBACK" }, { "revsize", "SIZE" }, { "revdamp", "DAMP" },
                                          { "eqlow", "LOW" }, { "eqhigh", "HIGH" } }),
            FaceSection { "OUTPUT", G (20, 12, 4, 4), { { "volume", "VOLUME" } } } };
        auto paint = [] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
        {
            // the supersaw spread, and the FX chain lighting up
            auto left = r.removeFromLeft (r.getWidth() * 0.45f);
            const int uni = (int) f.param ("unison");
            const float det = f.param ("detune") * 0.01f;
            static const float spread[9] { 0.0f, -0.11f, 0.11f, -0.06f, 0.06f, -0.03f, 0.03f, -0.015f, 0.015f };
            for (int u = 0; u < uni; ++u)
            {
                const float x = left.getCentreX() + spread[u] * det * left.getWidth() * 3.5f;
                g.setColour (juce::Colour (0xff2f8cff).withAlpha (u == 0 ? 0.95f : 0.55f));
                g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, left.getHeight() * (u == 0 ? 0.9f : 0.7f)).withCentre ({ x, left.getCentreY() }), 2.0f);
            }
            g.setColour (juce::Colour (0xff9fc8ff)); g.setFont (theme::font (10.0f, true));
            g.drawText ("SUPERSAW x" + juce::String (uni), left.removeFromTop (12), juce::Justification::topLeft);
            const char* names[] { "GATE", "CHORUS", "PHASER", "FLANGER", "DRIVE", "DELAY", "REVERB", "EQ" };
            const float vals[] { f.param ("gate"), f.param ("chorus"), f.param ("phaser"), f.param ("flanger"), f.param ("drive"), f.param ("dlymix"), f.param ("revmix"),
                                 std::abs (f.param ("eqlow")) + std::abs (f.param ("eqhigh")) };
            const float bw = r.getWidth() / 4.0f, bh = r.getHeight() / 2.0f;
            for (int k = 0; k < 8; ++k)
            {
                auto box = juce::Rectangle<float> (r.getX() + (k % 4) * bw, r.getY() + (k / 4) * bh, bw, bh).reduced (4);
                const bool on = vals[k] > 0.5f;
                g.setColour (on ? juce::Colour (0xff2f8cff) : juce::Colour (0xff1a2638));
                g.fillRoundedRectangle (box, 4.0f);
                g.setColour (on ? juce::Colours::white : juce::Colour (0xff5a6b84));
                g.drawText (names[k], box, juce::Justification::centred);
            }
        };
        return new SynthFace (fx, "rave", s, G (0, 0, 24, 4), paint, 1240, 780);
    }

    juce::AudioProcessorEditor* patchbayFace (BuiltinFx& fx)
    {
        using R = FaceSection::Role;
        std::vector<FaceSection> s {
            FaceSection { "VCO 1", G (0, 3.6f, 5, 3.5f), { { "v1pw", "PULSE W" } }, {}, { "v1wave", "v1range" }, 1 }.as (R::Sound),
            FaceSection { "VCO 2", G (5, 3.6f, 7, 3.5f), { { "v2det", "DETUNE" } }, {}, { "v2wave", "v2range", "v2sync" }, 1 }.as (R::Sound),
            FaceSection { "MIXER", G (12, 3.6f, 5, 3.5f), { { "mix1", "VCO 1" }, { "mix2", "VCO 2" }, { "mixnoise", "NOISE" } } }.as (R::Sound),
            FaceSection { "VCF", G (17, 3.6f, 7, 3.5f), { { "drive", "DRIVE" } }, { "vcftype" }, {}, 1 }.filter ("cutoff", "reso", "vcftype").share (0.72f),
            FaceSection { "ENV 1  (VCF)", G (0, 7.1f, 8, 3.7f), { { "e1amt", "AMOUNT" } } }.envelope ("e1a", "e1d", "e1s", "e1r").share (0.74f),
            FaceSection { "ENV 2  (VCA)", G (8, 7.1f, 6, 3.7f) }.envelope ("e2a", "e2d", "e2s", "e2r"),
            FaceSection { "LFO  /  S&H", G (14, 7.1f, 4, 3.7f), { { "lforate", "RATE" } }, {}, { "lfowave" }, 1 }.as (R::Motion),
            FaceSection { "PLAY", G (18, 7.1f, 6, 3.7f), { { "glide", "GLIDE" }, { "voices", "VOICES" }, { "velocity", "VEL" }, { "volume", "VOLUME" } } } };
        for (int c = 1; c <= PatchbayFx::numCables; ++c)
        {
            const juce::String p = "c" + juce::String (c);
            auto id = [&] (const char* x) { return internId (p + x); };
            const float x = (float) ((c - 1) % 3) * 8.0f, y = 10.8f + (float) ((c - 1) / 3) * 2.6f;
            s.push_back (FaceSection { "CABLE " + juce::String (c), G (x, y, 8, 2.6f), { { id ("amt"), "AMOUNT" } }, {}, { id ("src"), id ("dst") }, 1 }
                             .as (R::Motion).colour (cableColours[c - 1]));
        }
        auto paint = [] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
        {
            // the panel's jacks, and the cables you've patched hanging between them
            g.setColour (juce::Colour (0xff2b2b2b)); g.fillRect (r.expanded (10, 8));
            const int nSrc = patchSources.size() - 1, nDst = patchDests.size();
            auto srcRow = r.removeFromTop (r.getHeight() * 0.3f), dstRow = r.removeFromBottom (r.getHeight() * 0.43f);
            auto jack = [&] (juce::Rectangle<float> row, int i, int count) { return juce::Point<float> (row.getX() + row.getWidth() * (i + 0.5f) / count, row.getCentreY()); };
            g.setFont (theme::font (9.0f, true));
            for (int i = 0; i < nSrc; ++i)
            {
                const auto p = jack (srcRow, i, nSrc);
                g.setColour (juce::Colour (0xff111111)); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (p));
                g.setColour (juce::Colour (0xffc9ccd0)); g.drawEllipse (juce::Rectangle<float> (14, 14).withCentre (p), 2.0f);
                g.drawText (patchSources[i + 1].toUpperCase(), juce::Rectangle<float> (90, 10).withCentre (p.translated (0, -13)), juce::Justification::centred);
            }
            for (int i = 0; i < nDst; ++i)
            {
                const auto p = jack (dstRow, i, nDst);
                g.setColour (juce::Colour (0xff111111)); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (p));
                g.setColour (juce::Colour (0xffc9ccd0)); g.drawEllipse (juce::Rectangle<float> (14, 14).withCentre (p), 2.0f);
                g.drawText (patchDests[i].toUpperCase(), juce::Rectangle<float> (110, 10).withCentre (p.translated (0, 13)), juce::Justification::centred);
            }
            for (int c = 0; c < PatchbayFx::numCables; ++c)
            {
                const juce::String p = "c" + juce::String (c + 1);
                const int s = (int) f.param ((p + "src").toRawUTF8()), d = (int) f.param ((p + "dst").toRawUTF8());
                const float a = f.param ((p + "amt").toRawUTF8()) * 0.01f;
                if (s <= 0) continue;
                const auto p0 = jack (srcRow, s - 1, nSrc), p1 = jack (dstRow, d, nDst);
                juce::Path path;
                path.startNewSubPath (p0);
                const float sag = 30.0f + 25.0f * (float) c;
                path.cubicTo (p0.translated (0, sag), p1.translated (0, sag * 0.6f), p1);
                g.setColour (juce::Colours::black.withAlpha (0.4f)); g.strokePath (path, juce::PathStrokeType (5.0f + 3.0f * std::abs (a)), juce::AffineTransform::translation (2, 3));
                g.setColour (cableColours[c].withAlpha (0.35f + 0.65f * std::abs (a)));
                g.strokePath (path, juce::PathStrokeType (3.0f + 3.0f * std::abs (a), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (p0)); g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (p1));
            }
        };
        return new SynthFace (fx, "patchbay", s, G (0, 0, 24, 3.6f), paint, 1240, 880);
    }
}

// =============================================================================
//  RIBBON: chords that glide. Play one chord, then the next: every voice slides
//  from its note to a note of the new chord, taking the shortest way, so the
//  harmony morphs instead of jumping. A chord with more notes splits voices off
//  their neighbours; a chord with fewer folds voices into the nearest note.
//  The screen draws each voice as a ribbon of light through time, and names
//  the chord you're holding.
// =============================================================================
namespace
{
class RibbonFx : public CharacterSynth
{
public:
    static constexpr int maxVoices = 8;

    RibbonFx() : CharacterSynth ("ribbon", "Ribbon", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        // the glide
        l.add (floatParam ("glide", "Glide Time", skewed (10, 4000, 400), 380, "ms"));
        l.add (choiceP ("curve", "Glide Shape", { "Smooth", "Even", "Quick" }, 0));
        l.add (floatParam ("window", "Chord Window", Range (0, 150), 45, "ms"));
        l.add (choiceP ("hold", "Hold Chord", { "Let go", "Hold chord" }, 0));
        l.add (choiceP ("leading", "Voice Leading", { "Shortest", "Nearest note" }, 0));
        l.add (floatParam ("drift", "Drift", Range (0, 100), 15, "%"));
        // the sound
        l.add (choiceP ("wave", "Wave", { "Saw", "Square", "Triangle", "Sine", "Organ", "Glass", "Reed" }, 0));
        l.add (floatParam ("sub", "Sub", Range (0, 100), 20, "%"));
        l.add (floatParam ("unison", "Unison", Range (1, 5, 1), 3, ""));
        l.add (floatParam ("detune", "Detune", Range (0, 100), 25, "%"));
        l.add (floatParam ("width", "Width", Range (0, 100), 70, "%"));
        l.add (floatParam ("vib", "Vibrato", Range (0, 100), 10, "%"));
        l.add (floatParam ("vibrate", "Vibrato Rate", Range (0.5f, 9.0f), 5.0f, "Hz"));
        l.add (floatParam ("cutoff", "Cutoff", skewed (60, 18000, 1500), 3200, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 12, "%"));
        l.add (floatParam ("key", "Key Follow", Range (0, 100), 40, "%"));
        addAdsr (l, "a", "Amp", 120, 800, 85, 900);
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 30, "%"));
        // effects
        l.add (floatParam ("chorus", "Chorus", Range (0, 100), 30, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 15, "%"));
        l.add (choiceP ("dlytime", "Delay Time", syncNames(), 7));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 95), 35, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 35, "%"));
        l.add (floatParam ("revsize", "Reverb Size", Range (0, 100), 75, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -6, "dB"));
        return l;
    }

    // ---- what the screen reads (written by the audio thread) ----
    std::array<std::atomic<float>, maxVoices> livePitch {}, liveAmp {};
    std::array<std::atomic<int>, maxVoices> liveTarget {};
    // the ribbons' history, kept by the screen (message thread only)
    struct History { std::array<std::array<float, 260>, maxVoices> pitch {}, amp {}; int head = 0; double last = 0; } history;

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        chorus.prepare (sr); delay.prepare (sr); room.prepare (sr);
        for (auto& v : voices) v = Voice();
        for (auto& t : liveTarget) t = -1;
    }

private:
    struct Voice
    {
        double pitch = 60, from = 60, to = 60;   // in semitones (MIDI note numbers, fractional while gliding)
        double t = 1.0, step = 0.0;              // glide progress 0..1 and how much per sample
        int note = -1;                           // the key it belongs to now (-1 = folding away)
        float vel = 0.8f, pan = 0.0f;
        double driftPh = 0, driftTarget = 0, driftNow = 0;
        std::array<double, 5> ph {};
        double subPh = 0;
        Svf f;
        Adsr amp;
        bool sounding() const { return amp.active(); }
    };
    std::array<Voice, maxVoices> voices;
    std::vector<int> held;
    int windowLeft = -1;      // samples until the notes pressed so far count as one chord
    float pendingVel = 0.8f;
    double vibPh = 0;
    juce::Random rnd;
    Chorus chorus; Delay delay; Room room;

    double glideSamples() const { return juce::jmax (1.0, param ("glide") * 0.001 * currentSampleRate); }

    void noteOn (int note, float vel) override
    {
        if (std::find (held.begin(), held.end(), note) == held.end()) held.push_back (note);
        pendingVel = vel;
        if (windowLeft < 0) windowLeft = (int) (param ("window") * 0.001 * currentSampleRate);
        if (windowLeft == 0) { windowLeft = -1; changeChord(); }
    }

    void noteOff (int note) override
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        if (param ("hold") > 0.5f) return;   // held chords ring on until the next one
        // a released key lets its voice fade (the next chord still picks fading voices up and glides them)
        for (auto& v : voices) if (v.note == note && v.sounding()) { v.amp.off(); v.note = -1; }
    }

    void allNotesOff() override
    {
        // the transport stopped, or a loop jumped back: everything lets go, held chords too
        held.clear();
        windowLeft = -1;
        for (auto& v : voices) if (v.sounding()) { v.amp.off(); v.note = -1; }
    }

    // Minimal total movement, keeping the voices in order: choose which of the longer list pair with the shorter one.
    static std::vector<int> pairUp (const std::vector<double>& shortList, const std::vector<double>& longList)
    {
        const int k = (int) shortList.size(), m = (int) longList.size();
        std::vector<std::vector<double>> cost ((size_t) k + 1, std::vector<double> ((size_t) m + 1, 1.0e18));
        for (int j = 0; j <= m; ++j) cost[0][(size_t) j] = 0;
        for (int i = 1; i <= k; ++i)
            for (int j = i; j <= m; ++j)
                cost[(size_t) i][(size_t) j] = juce::jmin (cost[(size_t) i][(size_t) j - 1],
                                                           cost[(size_t) i - 1][(size_t) j - 1] + std::abs (shortList[(size_t) i - 1] - longList[(size_t) j - 1]));
        std::vector<int> pick ((size_t) k, 0);
        for (int i = k, j = m; i > 0; )
        {
            if (j > i && cost[(size_t) i][(size_t) j] == cost[(size_t) i][(size_t) j - 1]) { --j; continue; }
            pick[(size_t) i - 1] = j - 1; --i; --j;
        }
        return pick;
    }

    void glideTo (Voice& v, double target)
    {
        v.from = v.pitch; v.to = target; v.t = 0.0;
        v.step = 1.0 / glideSamples();
    }

    void changeChord()
    {
        std::vector<int> chord = held;
        std::sort (chord.begin(), chord.end());
        if ((int) chord.size() > maxVoices) chord.erase (chord.begin(), chord.end() - maxVoices);   // keep the top notes
        if (chord.empty())
        {
            // every key was let go before the chord was gathered (a quick stab): let the voices fade unless holding
            if (param ("hold") < 0.5f) for (auto& v : voices) if (v.sounding() && v.note >= 0) { v.amp.off(); v.note = -1; }
            return;
        }

        // the voices still heard (fading ones too: they come back to life and glide)
        std::vector<int> old;
        for (int i = 0; i < maxVoices; ++i) if (voices[(size_t) i].sounding() && voices[(size_t) i].amp.level > 0.02f) old.push_back (i);
        std::sort (old.begin(), old.end(), [this] (int a, int b) { return voices[(size_t) a].pitch < voices[(size_t) b].pitch; });

        std::vector<double> oldP, newP;
        for (int i : old) oldP.push_back (voices[(size_t) i].pitch);
        for (int n : chord) newP.push_back ((double) n);
        const bool nearest = param ("leading") > 0.5f;

        std::vector<int> voiceFor (chord.size(), -1);   // which voice plays each new note
        std::vector<bool> oldUsed (old.size(), false);
        if (! old.empty())
        {
            if (nearest)
            {
                // each new note takes the closest free voice (lines may cross)
                std::vector<std::tuple<double, int, int>> pairs;
                for (int j = 0; j < (int) chord.size(); ++j)
                    for (int i = 0; i < (int) old.size(); ++i) pairs.push_back ({ std::abs (oldP[(size_t) i] - newP[(size_t) j]), i, j });
                std::sort (pairs.begin(), pairs.end());
                for (auto& [d, i, j] : pairs)
                    if (! oldUsed[(size_t) i] && voiceFor[(size_t) j] < 0) { oldUsed[(size_t) i] = true; voiceFor[(size_t) j] = old[(size_t) i]; }
            }
            else if (old.size() <= chord.size())
            {
                const auto pick = pairUp (oldP, newP);
                for (size_t i = 0; i < old.size(); ++i) { voiceFor[(size_t) pick[i]] = old[i]; oldUsed[i] = true; }
            }
            else
            {
                const auto pick = pairUp (newP, oldP);
                for (size_t j = 0; j < chord.size(); ++j) { voiceFor[j] = old[(size_t) pick[j]]; oldUsed[(size_t) pick[j]] = true; }
            }
        }

        const float width = param ("width") * 0.01f;
        for (size_t j = 0; j < chord.size(); ++j)
        {
            const double target = newP[j];
            const float pan = chord.size() > 1 ? width * ((float) j / (float) (chord.size() - 1) * 2.0f - 1.0f) * 0.8f : 0.0f;
            if (voiceFor[j] >= 0)
            {
                auto& v = voices[(size_t) voiceFor[j]];
                glideTo (v, target);
                v.note = chord[j]; v.pan = pan;
                if (v.amp.stage == Adsr::Release) v.amp.stage = Adsr::Attack;   // a fading voice swells back
                continue;
            }
            // a new voice: split off the nearest voice still heard, or start right on its note
            Voice* fresh = nullptr;
            for (auto& v : voices) if (! v.sounding()) { fresh = &v; break; }
            if (fresh == nullptr) continue;
            fresh->f.reset();
            fresh->amp = Adsr();
            fresh->vel = pendingVel; fresh->pan = pan; fresh->note = chord[j];
            for (auto& p : fresh->ph) p = rnd.nextDouble();
            double start = target;
            if (! oldP.empty())
            {
                double best = 1.0e9;
                for (double p : oldP) if (std::abs (p - target) < best) { best = std::abs (p - target); start = p; }
            }
            fresh->pitch = start;
            if (start != target) glideTo (*fresh, target); else { fresh->from = fresh->to = target; fresh->t = 1.0; }
            fresh->amp.on();
        }
        // voices the new chord doesn't need fold into its nearest note and fade
        for (size_t i = 0; i < old.size(); ++i)
            if (! oldUsed[i])
            {
                auto& v = voices[(size_t) old[i]];
                double best = 1.0e9, to = v.pitch;
                for (double p : newP) if (std::abs (p - v.pitch) < best) { best = std::abs (p - v.pitch); to = p; }
                glideTo (v, to);
                v.note = -1;
                v.amp.off();
            }
    }

    float shape (double t) const
    {
        const int c = (int) param ("curve");
        const float x = (float) juce::jlimit (0.0, 1.0, t);
        if (c == 1) return x;
        if (c == 2) return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x);
        return x * x * (3.0f - 2.0f * x);
    }

    static float wave (int w, double ph, double dt)
    {
        const double tp = juce::MathConstants<double>::twoPi;
        switch (w)
        {
            case 0: return (float) (2.0 * ph - 1.0) - polyBlep (ph, dt);
            case 1:
            {
                float v = ph < 0.5 ? 1.0f : -1.0f;
                v += polyBlep (ph, dt);
                double t2 = ph - 0.5; if (t2 < 0) t2 += 1.0;
                return v - polyBlep (t2, dt);
            }
            case 2: return (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
            case 3: return (float) std::sin (tp * ph);
            case 4: return (float) (0.62 * std::sin (tp * ph) + 0.31 * std::sin (2 * tp * ph) + 0.22 * std::sin (3 * tp * ph) + 0.12 * std::sin (4 * tp * ph));
            case 5: return (float) (0.75 * std::sin (tp * ph) + 0.3 * std::sin (3.01 * tp * ph) + 0.18 * std::sin (5.02 * tp * ph));
            case 6: { const double s = std::sin (tp * ph); return (float) (std::tanh (2.2 * s + 0.6 * std::sin (2 * tp * ph)) * 0.8); }
            default: return 0.0f;
        }
    }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        const int w = (int) param ("wave"), unison = (int) param ("unison");
        const float det = param ("detune") * 0.01f, sub = param ("sub") * 0.01f;
        const float cutoff = param ("cutoff"), reso = param ("reso") * 0.01f, key = param ("key") * 0.01f;
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        const float vibDepth = param ("vib") * 0.01f * 0.35f, vibHz = param ("vibrate"), drift = param ("drift") * 0.01f;
        const float velAmt = param ("velocity") * 0.01f;
        double uni[5]; float uniPan[5];
        for (int u = 0; u < unison; ++u)
        {
            const float pos = unison == 1 ? 0.0f : (float) u / (unison - 1) - 0.5f;
            uni[u] = std::pow (2.0, det * 0.45 * pos / 12.0);
            uniPan[u] = pos;
        }
        const float uniGain = 1.0f / std::sqrt ((float) unison);

        for (int i = from; i < to; ++i)
        {
            if (windowLeft > 0 && --windowLeft == 0) { windowLeft = -1; changeChord(); }
            vibPh += vibHz / sr; if (vibPh >= 1.0) vibPh -= 1.0;
            const float vib = vibDepth * (float) std::sin (juce::MathConstants<double>::twoPi * vibPh);
            float L = 0, R = 0;
            for (auto& v : voices)
            {
                if (! v.sounding()) continue;
                if (v.t < 1.0) { v.t += v.step; v.pitch = v.from + (v.to - v.from) * shape (v.t); }
                else v.pitch = v.to;
                // a slow wander, like real players never quite holding still
                v.driftPh += 1.0 / sr;
                if (v.driftPh > 0.7) { v.driftPh = 0; v.driftTarget = (rnd.nextDouble() - 0.5) * 0.16 * drift; }
                v.driftNow += (v.driftTarget - v.driftNow) * 0.00005;
                const double hz = 440.0 * std::pow (2.0, (v.pitch + vib + v.driftNow - 69.0) / 12.0);
                const float env = v.amp.next (aa, ad, as, ar, sr);
                float sl = 0, srr = 0;
                for (int u = 0; u < unison; ++u)
                {
                    const double dt = juce::jlimit (0.0, 0.49, hz * uni[u] / sr);
                    const float s = wave (w, v.ph[(size_t) u], dt);
                    v.ph[(size_t) u] += dt; if (v.ph[(size_t) u] >= 1.0) v.ph[(size_t) u] -= 1.0;
                    sl += s * (0.5f - 0.5f * uniPan[u]); srr += s * (0.5f + 0.5f * uniPan[u]);
                }
                float x = (sl + srr) * 0.5f;
                v.subPh += hz * 0.5 / sr; if (v.subPh >= 1.0) v.subPh -= 1.0;
                const float subS = (float) std::sin (juce::MathConstants<double>::twoPi * v.subPh) * sub;
                if ((i & 15) == 0 || i == from)
                    v.f.set (cutoff * std::pow ((float) (hz / 261.63), key) * (0.6f + 0.4f * env), reso, sr);
                const float y = v.f.process (x * uniGain + subS, 0);
                const float side = (sl - srr) * uniGain * 0.5f;
                const float g = env * (1.0f - velAmt + velAmt * v.vel) * 0.22f;
                L += (y * (1.0f - v.pan * 0.5f) + side) * g;
                R += (y * (1.0f + v.pan * 0.5f) - side) * g;
            }
            b.addSample (0, i, L);
            b.addSample (1, i, R);
        }
        for (int k = 0; k < maxVoices; ++k)
        {
            auto& v = voices[(size_t) k];
            livePitch[(size_t) k] = (float) v.pitch;
            liveAmp[(size_t) k] = v.sounding() ? v.amp.level : 0.0f;
            liveTarget[(size_t) k] = v.sounding() && v.note >= 0 ? v.note : -1;
        }
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        chorus.process (b, n, sr, param ("chorus") * 0.01f, 0.6f, 0.45f);
        const double d = beatsToSec (syncBeats ((int) param ("dlytime")));
        delay.process (b, n, sr, param ("dlymix") * 0.01f, d, d * 1.5, param ("dlyfb") * 0.01f, true, 4500.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f, 0.5f);
    }
};

// ---- naming the chord on the screen ----
juce::String chordName (std::vector<int> notes)
{
    static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    if (notes.empty()) return {};
    std::sort (notes.begin(), notes.end());
    int pcs = 0;
    for (int n : notes) pcs |= 1 << (n % 12);
    const int bass = notes.front() % 12;
    if (notes.size() == 1 || juce::BigInteger (pcs).countNumberOfSetBits() == 1) return names[bass];
    struct T { const char* suffix; std::vector<int> iv; };
    static const std::vector<T> types {
        { "maj9", { 0, 4, 7, 11, 2 } }, { "m9", { 0, 3, 7, 10, 2 } }, { "9", { 0, 4, 7, 10, 2 } }, { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } },
        { "7", { 0, 4, 7, 10 } }, { "m7b5", { 0, 3, 6, 10 } }, { "dim7", { 0, 3, 6, 9 } }, { "m(maj7)", { 0, 3, 7, 11 } }, { "6", { 0, 4, 7, 9 } },
        { "m6", { 0, 3, 7, 9 } }, { "add9", { 0, 4, 7, 2 } }, { "m(add9)", { 0, 3, 7, 2 } }, { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } },
        { "sus4", { 0, 5, 7 } }, { "sus2", { 0, 2, 7 } }, { "dim", { 0, 3, 6 } }, { "aug", { 0, 4, 8 } }, { "5", { 0, 7 } },
        { "maj7(no5)", { 0, 4, 11 } }, { "7(no5)", { 0, 4, 10 } }, { "m7(no5)", { 0, 3, 10 } } };
    juce::String best; int bestScore = -1000;
    for (int root = 0; root < 12; ++root)
        for (auto& t : types)
        {
            int mask = 0;
            for (int iv : t.iv) mask |= 1 << ((root + iv) % 12);
            if ((mask & pcs) != pcs) continue;                       // the chord has notes this type doesn't
            const int missing = juce::BigInteger (mask & ~pcs).countNumberOfSetBits();
            if (missing > 1) continue;
            int score = (int) t.iv.size() * 2 - missing * 5 + (root == bass ? 4 : 0) - (int) std::strlen (t.suffix) / 4;
            if (score > bestScore)
            {
                bestScore = score;
                best = juce::String (names[root]) + t.suffix + (root != bass ? juce::String ("/") + names[bass] : juce::String());
            }
        }
    if (best.isEmpty()) { best = names[bass]; best << " (" << (int) notes.size() << " notes)"; }
    return best;
}

juce::String noteName (int n)
{
    static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}

juce::AudioProcessorEditor* ribbonFace (RibbonFx& fx)
{
    using R = FaceSection::Role;
    std::vector<FaceSection> s {
        FaceSection { "GLIDE", G (0, 7.2f, 8, 4.4f), { { "glide", "TIME" }, { "window", "CHORD WINDOW" } }, { "curve", "hold" }, {}, 1 }
            .as (R::Motion).extra ({ { "drift", "DRIFT" } }),
        FaceSection { "SOUND", G (8, 7.2f, 8, 4.4f), { { "sub", "SUB" }, { "unison", "UNISON" }, { "detune", "DETUNE" }, { "width", "WIDTH" } }, {}, { "wave", "leading" }, 1 }
            .as (R::Sound).extra ({ { "vib", "VIBRATO" }, { "vibrate", "VIB RATE" }, { "velocity", "VELOCITY" } }),
        FaceSection { "FILTER", G (16, 7.2f, 8, 4.4f), { { "key", "KEY" } }, {}, {}, 1 }.filter ("cutoff", "reso").share (0.72f),
        FaceSection { "AMP", G (0, 11.6f, 8, 4.4f) }.envelope ("aa", "ad", "as", "ar"),
        FaceSection { "CHORUS  /  DELAY  /  REVERB", G (8, 11.6f, 11, 4.4f), { { "chorus", "CHORUS" }, { "dlymix", "DELAY" }, { "revmix", "REVERB" }, { "revsize", "SIZE" } },
                      {}, { "dlytime" }, 1 }.as (R::Effects).extra ({ { "dlyfb", "FEEDBACK" } }),
        FaceSection { "OUTPUT", G (19, 11.6f, 5, 4.4f), { { "volume", "VOLUME" } } } };

    auto* raw = &fx;
    auto paint = [raw] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx&)
    {
        auto& h = raw->history;
        const int len = (int) h.pitch[0].size();
        // a new column of history about 30 times a second
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - h.last > 28.0)
        {
            h.last = now;
            h.head = (h.head + 1) % len;
            for (int v = 0; v < RibbonFx::maxVoices; ++v)
            {
                h.pitch[(size_t) v][(size_t) h.head] = raw->livePitch[(size_t) v].load();
                h.amp[(size_t) v][(size_t) h.head] = raw->liveAmp[(size_t) v].load();
            }
        }

        // the night behind the ribbons
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff120a24), r.getX(), r.getY(), juce::Colour (0xff050b1a), r.getX(), r.getBottom(), false));
        g.fillRect (r.expanded (10, 8));

        // which notes to show: around the voices that are playing
        float lo = 1e9f, hi = -1e9f;
        for (int v = 0; v < RibbonFx::maxVoices; ++v)
            for (int k = 0; k < len; ++k)
                if (h.amp[(size_t) v][(size_t) k] > 0.01f) { lo = juce::jmin (lo, h.pitch[(size_t) v][(size_t) k]); hi = juce::jmax (hi, h.pitch[(size_t) v][(size_t) k]); }
        if (lo > hi) { lo = 48; hi = 72; }
        const float mid = 0.5f * (lo + hi), span = juce::jmax (18.0f, hi - lo + 8.0f);
        const auto plot = r.withTrimmedLeft (120).withTrimmedRight (60);
        auto yOf = [&] (float p) { return plot.getCentreY() - (p - mid) / span * plot.getHeight(); };
        const float nowX = plot.getRight();

        // octave lines
        g.setFont (theme::font (10.0f, true));
        for (int n = (int) (mid - span) / 12 * 12; n <= mid + span; n += 12)
        {
            const float y = yOf ((float) n);
            if (y < plot.getY() || y > plot.getBottom()) continue;
            g.setColour (juce::Colours::white.withAlpha (0.06f)); g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (juce::Colours::white.withAlpha (0.25f)); g.drawText (noteName (n), juce::Rectangle<float> (plot.getX() - 34, y - 6, 30, 12), juce::Justification::centredRight);
        }
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawVerticalLine ((int) nowX, plot.getY(), plot.getBottom());

        // the ribbons: brightest where they're loud, a glow underneath
        static const juce::Colour hues[] { juce::Colour (0xffff5d8f), juce::Colour (0xffffb347), juce::Colour (0xfff9f871), juce::Colour (0xff6ff2b6),
                                           juce::Colour (0xff59d2ff), juce::Colour (0xff8f8bff), juce::Colour (0xffd77bff), juce::Colour (0xffffffff) };
        std::vector<std::pair<float, int>> order;   // colour by pitch, so the lowest is always the same colour
        for (int v = 0; v < RibbonFx::maxVoices; ++v) order.push_back ({ h.pitch[(size_t) v][(size_t) h.head], v });
        std::sort (order.begin(), order.end());
        for (int rank = 0; rank < RibbonFx::maxVoices; ++rank)
        {
            const int v = order[(size_t) rank].second;
            const auto col = hues[rank];
            for (int pass = 0; pass < 2; ++pass)
            {
                juce::Path p; bool open = false;
                float maxAmp = 0;
                for (int k = 0; k < len; ++k)
                {
                    const int idx = (h.head - (len - 1 - k) + len * 2) % len;
                    const float a = h.amp[(size_t) v][(size_t) idx];
                    const float x = plot.getX() + plot.getWidth() * k / (float) (len - 1);
                    const float y = yOf (h.pitch[(size_t) v][(size_t) idx]);
                    if (a < 0.01f) { open = false; continue; }
                    maxAmp = juce::jmax (maxAmp, a);
                    if (! open) { p.startNewSubPath (x, y); open = true; } else p.lineTo (x, y);
                }
                if (maxAmp <= 0) break;
                if (pass == 0) { g.setColour (col.withAlpha (0.16f)); g.strokePath (p, juce::PathStrokeType (9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
                else           { g.setColour (col.withAlpha (0.9f));  g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            }
            // where it is now, with its note
            const float a = raw->liveAmp[(size_t) v].load();
            if (a > 0.01f)
            {
                const float y = yOf (raw->livePitch[(size_t) v].load());
                g.setColour (col.withAlpha (0.35f)); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre ({ nowX, y }));
                g.setColour (col); g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre ({ nowX, y }));
                const int target = raw->liveTarget[(size_t) v].load();
                if (target >= 0)
                {
                    g.setFont (theme::font (11.0f, true));
                    g.drawText (noteName (target), juce::Rectangle<float> (nowX + 10, y - 7, 46, 14), juce::Justification::centredLeft);
                }
            }
        }

        // the chord's name, big
        std::vector<int> chord;
        for (int v = 0; v < RibbonFx::maxVoices; ++v) if (const int t = raw->liveTarget[(size_t) v].load(); t >= 0) chord.push_back (t);
        const auto name = chordName (chord);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (theme::font (34.0f, true));
        g.drawText (name.isNotEmpty() ? name : juce::String ("-"), r.withWidth (240).withHeight (44).translated (2, 0), juce::Justification::topLeft);
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.setFont (theme::font (10.0f, true));
        g.drawText ("PLAY A CHORD, THEN THE NEXT", r.withWidth (240).withTrimmedTop (44).withHeight (14).translated (3, 0), juce::Justification::topLeft);
    };
    return new SynthFace (fx, "ribbon", s, G (0, 0, 24, 7.2f), paint, 1240, 820);
}
}

// =============================================================================
//  HORNS: trombone, trumpet, muted trumpet and sax. One breath model for all four:
//  a band-limited buzz whose brightness follows how hard the note is blown, the
//  horn's own body resonances on top, a scoop into each note, a fall at the end,
//  breath noise, growl, a vibrato that comes in late, and mutes for the brass.
// =============================================================================
namespace
{
class HornFx : public CharacterSynth
{
public:
    enum Kind { Trombone, Trumpet, MutedTrumpet, Sax };
    static constexpr int maxVoices = 6;

    static const char* idOf (Kind k)   { return k == Trombone ? "trombone" : k == Trumpet ? "trumpet" : k == MutedTrumpet ? "mutedtrumpet" : "sax"; }
    static const char* nameOf (Kind k) { return k == Trombone ? "Trombone" : k == Trumpet ? "Trumpet" : k == MutedTrumpet ? "Muted Trumpet" : "Sax"; }

    explicit HornFx (Kind k) : CharacterSynth (idOf (k), nameOf (k), layout (k)), kind (k) {}

    static APVTS::ParameterLayout layout (Kind k)
    {
        const bool sax = k == Sax, bone = k == Trombone, muted = k == MutedTrumpet;
        APVTS::ParameterLayout l;
        // the breath
        l.add (floatParam ("bright", "Brightness", Range (0, 100), bone ? 55 : sax ? 50 : muted ? 45 : 70, "%"));
        l.add (floatParam ("dynamics", "Dynamics", Range (0, 100), 70, "%"));
        l.add (floatParam ("breath", "Breath Noise", Range (0, 100), sax ? 30 : muted ? 22 : 12, "%"));
        l.add (floatParam ("growl", "Growl", Range (0, 100), 0, "%"));
        l.add (floatParam ("body", "Body", Range (0, 100), sax ? 70 : 60, "%"));
        l.add (floatParam ("size", "Horn Size", Range (-100, 100), 0, "%"));
        // articulation
        l.add (floatParam ("scoop", "Scoop", Range (0, 100), bone ? 35 : sax ? 30 : 20, "%"));
        l.add (floatParam ("bite", "Bite", Range (0, 100), bone ? 45 : sax ? 25 : 50, "%"));
        l.add (floatParam ("fall", "Fall", Range (0, 100), 0, "%"));
        l.add (floatParam ("glide", "Legato Glide", skewed (0, 800, 120), bone ? 70 : 35, "ms"));
        // vibrato
        l.add (floatParam ("vib", "Vibrato", Range (0, 100), k == Trumpet ? 45 : sax ? 30 : muted ? 8 : 15, "%"));
        l.add (floatParam ("vibrate", "Vibrato Rate", Range (2.0f, 9.0f), k == Trumpet ? 6.2f : 5.3f, "Hz"));
        l.add (floatParam ("vibdelay", "Vibrato Delay", Range (0, 1000), 250, "ms"));
        // mute (brass)
        l.add (choiceP ("mute", "Mute", { "Open", "Harmon", "Cup", "Plunger" }, muted ? 1 : 0));
        // players
        l.add (floatParam ("voices", "Players", Range (1, (float) maxVoices, 1), 1, ""));
        l.add (floatParam ("spread", "Section Spread", Range (0, 100), 35, "%"));
        addAdsr (l, "a", "Amp", sax ? 25 : 18, 300, 85, bone ? 140 : 110);
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 55, "%"));
        // the room
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 0, "%"));
        l.add (choiceP ("dlytime", "Delay Time", syncNames(), 7));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 95), 30, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 22, "%"));
        l.add (floatParam ("revsize", "Reverb Size", Range (0, 100), 55, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), 0, "dB"));
        return l;
    }

    const Kind kind;
    // what the screen reads
    std::atomic<float> liveTone { 0.5f }, livePress { 0 }, liveNote { -1 }, liveCents { 0 };

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        delay.prepare (sr); room.prepare (sr);
        for (auto& v : voices) v = Voice();
        held.clear();
    }

private:
    struct Voice
    {
        int note = -1; float vel = 0.8f; juce::int64 age = 0;
        double pitch = 60, target = 60, ph = 0, vibPh = 0, growlPh = 0;
        int since = 0, wait = 0;       // samples since the note started; samples before it speaks (a section's players aren't exact)
        float press = 0, detune = 0, pan = 0, fallSemis = 0, wah = 0;
        bool releasing = false;
        juce::uint32 seed = 1;
        Svf f1, f2, f3, hp, lp, nf, m1, m2, m3;
        float dcX = 0, dcY = 0;
        Adsr amp;
        float noteLevel() const { return amp.level; }
        float noise() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    };
    std::array<Voice, maxVoices> voices;
    std::vector<int> held;     // keys down, in order: a solo horn goes back to the last one still held
    juce::Random rnd;
    Delay delay; Room room;

    bool solo() const { return param ("voices") < 1.5f; }

    void start (Voice& v, int note, float vel, bool legato)
    {
        v.note = note; v.vel = vel; v.target = note;
        v.releasing = false; v.fallSemis = 0;
        if (! legato)
        {
            v.pitch = note; v.since = 0; v.press = 0; v.wah = 0;
            v.amp = {}; v.amp.on();
            v.seed = (juce::uint32) rnd.nextInt() | 1u;
            for (auto* f : { &v.f1, &v.f2, &v.f3, &v.hp, &v.lp, &v.nf, &v.m1, &v.m2, &v.m3 }) f->reset();
            v.dcX = v.dcY = 0;
        }
    }

    void noteOn (int note, float vel) override
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        if (solo())
        {
            auto& v = voices[0];
            const bool legato = v.amp.active() && ! v.releasing;
            start (v, note, legato ? juce::jmax (vel, v.vel * 0.9f) : vel, legato);
            v.detune = 0; v.pan = 0; v.wait = 0;
            return;
        }
        auto& v = allocateVoice (voices, note, ageCounter, (int) param ("voices"));
        const float spread = param ("spread") * 0.01f;
        start (v, note, vel, false);
        // a section: every player a little off in pitch, time and place
        v.detune = (rnd.nextFloat() * 2 - 1) * 14.0f * spread;
        v.wait = (int) (rnd.nextFloat() * 0.028 * spread * currentSampleRate);
        v.pan = (rnd.nextFloat() * 2 - 1) * 0.7f * spread;
    }

    void noteOff (int note) override
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        if (solo())
        {
            auto& v = voices[0];
            if (v.note != note || ! v.amp.active()) return;
            if (! held.empty()) { start (v, held.back(), v.vel, true); return; }   // slur back to the key still down
            v.amp.off(); v.releasing = true;
            return;
        }
        for (auto& v : voices) if (v.note == note && v.amp.active() && ! v.releasing) { v.amp.off(); v.releasing = true; }
    }

    void allNotesOff() override
    {
        held.clear();
        for (auto& v : voices) if (v.amp.active()) { v.amp.off(); v.releasing = true; }
    }

    struct Shape { float aSoft, aLoud, hpHz, lpHz; std::array<float, 3> fHz, fGain; float fQ; };
    Shape shape() const
    {
        switch (kind)
        {
            case Trombone: return { 0.42f, 0.80f,  55.0f, 5200.0f, { 520.0f, 1150.0f, 2400.0f }, { 0.9f, 0.55f, 0.25f }, 0.55f };
            case Sax:      return { 0.50f, 0.84f,  80.0f, 7500.0f, { 560.0f, 1500.0f, 2900.0f }, { 0.8f, 0.7f, 0.45f }, 0.62f };
            default:       return { 0.55f, 0.88f, 300.0f, 9500.0f, { 1150.0f, 2300.0f, 4200.0f }, { 0.8f, 0.75f, 0.35f }, 0.55f };
        }
    }

    void render (juce::AudioBuffer<float>& b, int from, int to) override
    {
        const double sr = currentSampleRate;
        const auto sh = shape();
        const float bright = param ("bright") * 0.01f, dynAmt = param ("dynamics") * 0.01f, breath = param ("breath") * 0.01f;
        const float growl = param ("growl") * 0.01f, body = param ("body") * 0.01f, size = std::pow (2.0f, -param ("size") * 0.006f);
        const float scoop = param ("scoop") * 0.01f, bite = param ("bite") * 0.01f, fall = param ("fall") * 0.01f;
        const float vib = param ("vib") * 0.01f, vibRate = param ("vibrate"), vibDelay = param ("vibdelay") * 0.001f;
        const int mute = kind == Sax ? 0 : (int) param ("mute");
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        const float velAmt = param ("velocity") * 0.01f;
        const float gk = glideK (param ("glide"));
        const float pressK = 1.0f - std::exp (-1.0f / (0.012f * (float) sr));
        const float scoopTau = 0.045f * (float) sr, biteTau = 0.06f * (float) sr;
        const float twoPi = juce::MathConstants<float>::twoPi;
        float toneShown = 0, pressShown = 0; int noteShown = -1; float centsShown = 0;

        for (auto& v : voices)
        {
            if (! v.amp.active()) continue;
            int i = from;
            if (v.wait > 0) { const int skip = juce::jmin (v.wait, to - from); v.wait -= skip; i += skip; }
            float a = 0.5f, c1 = 0, c2 = 0, c3 = 0;
            int N = 1;
            for (; i < to; ++i)
            {
                const float env = v.amp.next (aa, ad, as, ar, sr);
                if (! v.amp.active()) break;
                v.press += pressK * (env - v.press);
                v.pitch += gk * (v.target - v.pitch);
                const float t = (float) v.since++;

                // pitch: a scoop up into the note, the vibrato coming in late, a fall away at the end
                float cents = -scoop * 140.0f * std::exp (-t / scoopTau) + v.detune;
                const float vibIn = juce::jlimit (0.0f, 1.0f, (t / (float) sr - vibDelay) / 0.35f);
                v.vibPh += vibRate / sr; if (v.vibPh >= 1) v.vibPh -= 1;
                cents += (vib * 38.0f * vibIn + modWheel * 25.0f) * std::sin (twoPi * (float) v.vibPh);
                if (v.releasing && fall > 0) v.fallSemis += fall * 14.0f / (float) sr * (1.0f + v.fallSemis * 2.0f);
                const double note = v.pitch + cents / 100.0 - v.fallSemis;
                const double hz = midiHz (note);

                // how hard it's blown sets how bright it is; the start of a note bites
                const float vel = 1.0f - velAmt + velAmt * v.vel;
                const float biteNow = bite * std::exp (-t / biteTau);
                const float dyn = juce::jlimit (0.0f, 1.0f, v.press * (1.0f - dynAmt + dynAmt * vel) + biteNow * 0.5f);
                if ((i & 15) == 0 || i == from)
                {
                    const float tone = juce::jlimit (0.05f, 0.95f, 0.6f * bright + 0.4f * dyn);
                    a = juce::jlimit (0.1f, 0.955f, sh.aSoft + (sh.aLoud - sh.aSoft) * tone + (bright - 0.5f) * 0.25f);
                    N = juce::jlimit (1, 80, (int) (sr * 0.45 / hz));
                    toneShown = juce::jmax (toneShown, a);
                    // the horn's body, sized
                    v.f1.set (sh.fHz[0] * size, sh.fQ, sr); v.f2.set (sh.fHz[1] * size, sh.fQ, sr); v.f3.set (sh.fHz[2] * size, sh.fQ, sr);
                    v.hp.set (sh.hpHz * size, 0.0f, sr);
                    v.lp.set (juce::jmin (sh.lpHz * (0.3f + 0.6f * dyn + 0.6f * bright), 18000.0f), 0.1f, sr);
                    v.nf.set (sh.fHz[1] * 1.6f * size, 0.3f, sr);
                    c1 = sh.fGain[0]; c2 = sh.fGain[1]; c3 = sh.fGain[2];
                    // mutes
                    if (mute == 1) { v.m1.set (1750, 0.86f, sr); v.m2.set (3500, 0.7f, sr); v.m3.set (900, 0.0f, sr); }
                    else if (mute == 2) { v.m1.set (1050, 0.55f, sr); v.m3.set (1900, 0.1f, sr); }
                    else if (mute == 3)
                    {
                        // the plunger opens as the note speaks (doo-wah), or by the mod wheel
                        v.wah += (juce::jlimit (0.0f, 1.0f, juce::jmax (modWheel, t / (0.18f * (float) sr))) - v.wah) * 0.2f;
                        v.m1.set (500.0f * std::pow (7.0f, v.wah), 0.6f, sr);
                    }
                }
                // the buzz: harmonics 1..N falling off by a, band-limited (a closed form, not N oscillators)
                v.ph += hz / sr; if (v.ph >= 1) v.ph -= 1;
                const double th = juce::MathConstants<double>::twoPi * v.ph;
                const double aN = std::pow ((double) a, (double) N);
                const double den = 1.0 - 2.0 * a * std::cos (th) + (double) a * a;
                float x = (float) ((std::sin (th) - aN * (std::sin ((N + 1) * th) - a * std::sin (N * th))) / juce::jmax (1.0e-9, den)) * (1.0f - a);
                // lips pushed harder: more edge (and even harmonics on a reed)
                const float drive = 1.0f + 2.2f * dyn * (0.4f + bright);
                x = kind == Sax ? fastTanh (x * drive + 0.25f) - fastTanh (0.25f) : fastTanh (x * drive);
                x /= juce::jmax (0.6f, fastTanh (drive));
                // growl: the throat buzzing with the note
                if (growl > 0)
                {
                    v.growlPh += (28.0 + 6.0 * v.noise()) / sr; if (v.growlPh >= 1) v.growlPh -= 1;
                    x *= 1.0f + growl * (0.55f * std::sin (twoPi * (float) v.growlPh) + 0.25f * v.noise());
                }
                // breath through the horn
                const float n = v.nf.process (v.noise(), 1) * breath * (0.25f + 0.75f * v.press) * (1.0f + 3.0f * biteNow);
                x += n * 0.6f;
                // the body
                float y = x * (1.0f - body * 0.6f) + body * 1.4f * (c1 * v.f1.process (x, 1) + c2 * v.f2.process (x, 1) + c3 * v.f3.process (x, 1));
                y = v.hp.process (y, 2);
                y = v.lp.process (y, 0);
                if (mute == 1) y = 1.6f * v.m1.process (y, 1) + 0.5f * v.m2.process (y, 1) + 0.12f * v.m3.process (y, 2);
                else if (mute == 2) y = 0.9f * v.m3.process (y, 0) + 0.6f * v.m1.process (y, 1);
                else if (mute == 3) y = v.m1.process (y, 0) * 1.1f;
                // DC away
                const float dc = y - v.dcX + 0.995f * v.dcY; v.dcX = y; v.dcY = dc; y = dc;

                const float g = env * (0.35f + 0.65f * vel) * 0.12f * (mute == 1 ? 1.4f : 1.0f);
                b.addSample (0, i, y * g * (1.0f - juce::jmax (0.0f, v.pan)));
                b.addSample (1, i, y * g * (1.0f + juce::jmin (0.0f, v.pan)));
                if (v.press > pressShown) { pressShown = v.press; noteShown = v.note; centsShown = (float) (note - v.note) * 100.0f; }
            }
        }
        liveTone = toneShown; livePress = pressShown; liveNote = (float) noteShown; liveCents = centsShown;
    }

    void effects (juce::AudioBuffer<float>& b, int n) override
    {
        const double sr = currentSampleRate;
        const double d = beatsToSec (syncBeats ((int) param ("dlytime")));
        delay.process (b, n, sr, param ("dlymix") * 0.01f, d, d * 1.5, param ("dlyfb") * 0.01f, true, 5000.0f);
        room.process (b, n, param ("revmix") * 0.01f, param ("revsize") * 0.01f, 0.5f);
    }
};

juce::AudioProcessorEditor* hornFace (HornFx& fx)
{
    using R = FaceSection::Role;
    const bool sax = fx.kind == HornFx::Sax;
    std::vector<FaceSection> s {
        FaceSection { "BREATH", G (0, 6.4f, 9, 4.6f), { { "bright", "BRIGHT" }, { "dynamics", "DYNAMICS" }, { "breath", "BREATH" }, { "growl", "GROWL" } } }
            .as (R::Sound).extra ({ { "body", "BODY" }, { "size", "HORN SIZE" } }),
        FaceSection { "ATTACK  /  RELEASE", G (9, 6.4f, 9, 4.6f), { { "scoop", "SCOOP" }, { "bite", "BITE" }, { "fall", "FALL" }, { "glide", "GLIDE" } } }.as (R::Motion),
        FaceSection { "VIBRATO", G (18, 6.4f, 6, 4.6f), { { "vib", "DEPTH" }, { "vibrate", "RATE" } } }.as (R::Motion).extra ({ { "vibdelay", "DELAY" } }),
        FaceSection { "AMP", G (0, 11.0f, 6, 4.6f) }.envelope ("aa", "ad", "as", "ar"),
        FaceSection { "SECTION", G (6, 11.0f, 5, 4.6f), { { "voices", "PLAYERS" }, { "spread", "SPREAD" } } }.as (R::Sound),
        FaceSection { "ROOM  /  DELAY", G (11, 11.0f, 8, 4.6f), { { "revmix", "REVERB" }, { "revsize", "SIZE" }, { "dlymix", "DELAY" } }, {}, { "dlytime" }, 1 }
            .as (R::Effects).extra ({ { "dlyfb", "FEEDBACK" } }),
        FaceSection { "OUTPUT", G (19, 11.0f, 5, 4.6f), { { "velocity", "VEL" }, { "volume", "VOLUME" } } } };
    if (! sax)   // brass get their mutes on the screen row
    {
        s[2].grid = G (18, 6.4f, 6, 4.6f);
        s.push_back (FaceSection { "MUTE", G (18, 0, 6, 6.4f), {}, { "mute" }, {}, 1 }.as (R::Sound));
    }

    auto* raw = &fx;
    auto paint = [raw, sax] (juce::Graphics& g, juce::Rectangle<float> r, BuiltinFx& f)
    {
        const auto accent = gear::spec (raw->getFxId()).accent;
        const float a = raw->liveTone.load(), press = raw->livePress.load();
        const int note = (int) raw->liveNote.load();
        // the harmonics as they are now: the louder it's blown, the further up they reach
        auto bars = r.reduced (14, 10);
        bars.removeFromRight (bars.getWidth() * 0.32f);
        auto label = bars.removeFromBottom (16);
        const int H = 24;
        const float bw = bars.getWidth() / H;
        const int mute = sax ? 0 : (int) f.param ("mute");
        for (int h = 1; h <= H; ++h)
        {
            float amp = press <= 0.001f ? 0.0f : press * std::pow (a, (float) (h - 1));
            if (mute == 1) amp *= h < 3 ? 0.3f : 1.2f;
            const float hgt = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (amp + 1.0e-4f) + 48.0f) / 48.0f) * bars.getHeight();
            auto bar = juce::Rectangle<float> (bars.getX() + (h - 1) * bw + 1.5f, bars.getBottom() - hgt, bw - 3.0f, hgt);
            g.setColour (accent.withAlpha (0.18f + 0.8f * (1.0f - (float) h / H)));
            g.fillRoundedRectangle (bar, 2.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.setFont (theme::font (10.0f, true));
        g.drawText ("HARMONICS  -  BLOW HARDER (VELOCITY) FOR A BRIGHTER HORN", label, juce::Justification::centredLeft);

        // a big note name and how far off it is right now (scoops, vibrato, falls)
        auto right = r.reduced (10).removeFromRight (r.getWidth() * 0.3f);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (theme::font (40.0f, true));
        g.drawText (note >= 0 ? noteName (note) : juce::String ("-"), right.removeFromTop (54), juce::Justification::centred);
        const float cents = juce::jlimit (-100.0f, 100.0f, raw->liveCents.load());
        auto meter = right.removeFromTop (18).reduced (8, 6);
        g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRoundedRectangle (meter, 3.0f);
        g.setColour (accent);
        const float cx = meter.getCentreX() + cents / 100.0f * meter.getWidth() * 0.5f;
        g.fillRoundedRectangle (juce::Rectangle<float> (6, meter.getHeight() + 6).withCentre ({ cx, meter.getCentreY() }), 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.4f)); g.setFont (theme::font (9.0f, true));
        g.drawText ("PITCH BEND OF THE PLAYER", right.removeFromTop (14), juce::Justification::centred);
        // breath gauge
        auto gauge = right.removeFromTop (22).reduced (8, 6);
        g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRoundedRectangle (gauge, 3.0f);
        g.setColour (accent.withAlpha (0.9f)); g.fillRoundedRectangle (gauge.withWidth (gauge.getWidth() * juce::jlimit (0.0f, 1.0f, press)), 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText ("BREATH", right.removeFromTop (14), juce::Justification::centred);
    };
    return new SynthFace (fx, fx.getFxId(), s, sax ? G (0, 0, 24, 6.4f) : G (0, 0, 18, 6.4f), paint, 1240, 820);
}
}

// =============================================================================
std::unique_ptr<BuiltinFx> createTwin()       { return std::make_unique<TwinFx>(); }
std::unique_ptr<BuiltinFx> createNightshift() { return std::make_unique<NightshiftFx>(); }
std::unique_ptr<BuiltinFx> createSketch()     { return std::make_unique<SketchFx>(); }
std::unique_ptr<BuiltinFx> createRave()       { return std::make_unique<RaveFx>(); }
std::unique_ptr<BuiltinFx> createPatchbay()   { return std::make_unique<PatchbayFx>(); }
std::unique_ptr<BuiltinFx> createRibbon()     { return std::make_unique<RibbonFx>(); }
std::unique_ptr<BuiltinFx> createTrombone()   { return std::make_unique<HornFx> (HornFx::Trombone); }
std::unique_ptr<BuiltinFx> createTrumpet()    { return std::make_unique<HornFx> (HornFx::Trumpet); }
std::unique_ptr<BuiltinFx> createMutedTrumpet() { return std::make_unique<HornFx> (HornFx::MutedTrumpet); }
std::unique_ptr<BuiltinFx> createSax()        { return std::make_unique<HornFx> (HornFx::Sax); }

juce::AudioProcessorEditor* createFaceplateCharacters (BuiltinFx& fx)
{
    if (dynamic_cast<TwinFx*> (&fx)) return twinFace (fx);
    if (auto* n = dynamic_cast<NightshiftFx*> (&fx)) return nightshiftFace (*n);
    if (dynamic_cast<SketchFx*> (&fx)) return sketchFace (fx);
    if (dynamic_cast<RaveFx*> (&fx)) return raveFace (fx);
    if (dynamic_cast<PatchbayFx*> (&fx)) return patchbayFace (fx);
    if (auto* r = dynamic_cast<RibbonFx*> (&fx)) return ribbonFace (*r);
    if (auto* h = dynamic_cast<HornFx*> (&fx)) return hornFace (*h);
    return nullptr;
}

} // namespace rs
