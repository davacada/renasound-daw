// =============================================================================
//  PRISM: a wave-designer synth
//    The sound is built from four pure partials (A, B, C, D): how loud each is,
//    which harmonic it sits on (or between), and its phase. Stack up to four
//    detuned copies, shape them, then a filter with its own envelope, a pitch
//    envelope, three LFOs (vibrato, filter, tremolo), and chorus, delay and
//    reverb. Partials above what the sample rate can hold fade out, so high
//    notes stay clean.
// =============================================================================
#include "Effects.h"
#include "DspHelpers.h"
#include "UI/Faceplate.h"
#include "UI/GearKit.h"

namespace rs
{

using namespace facekit;

namespace
{
    std::unique_ptr<juce::AudioParameterChoice> choiceP (const char* id, const char* name, const juce::StringArray& items, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def);
    }

    // a sine table: four partials x stack x voices would be a lot of std::sin
    struct SineTable
    {
        static constexpr int size = 4096;
        float v[size + 1];
        SineTable() { for (int i = 0; i <= size; ++i) v[i] = (float) std::sin (juce::MathConstants<double>::twoPi * i / size); }
        inline float at (double phase) const   // phase in cycles
        {
            const double p = (phase - std::floor (phase)) * size;
            const int i = (int) p;
            const float f = (float) (p - i);
            return v[i] + f * (v[i + 1] - v[i]);
        }
    };
    const SineTable& sine() { static const SineTable t; return t; }

    struct Adsr
    {
        enum Stage { Idle, Attack, Decay, Sustain, Release } stage = Idle;
        float level = 0;
        void on() { stage = Attack; }
        void off() { if (stage != Idle) stage = Release; }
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

    const juce::StringArray delayNames { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
    double delayBeats (int i) { static const double b[] { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 }; return b[juce::jlimit (0, 5, i)]; }
}

class PrismFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    static constexpr int maxVoices = 16;
    PrismFx() : BuiltinFx ("prism", "Prism", layout()) {}
    bool acceptsMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 6.0; }

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        const char* L[] { "a", "b", "c", "d" };
        const float defGain[] { 100, 45, 20, 0 }, defRatio[] { 1, 2, 3, 5 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String p (L[k]), P = p.toUpperCase();
            l.add (floatParam (p + "gain", P + " Gain", Range (0, 100), defGain[k], "%"));
            l.add (floatParam (p + "ratio", P + " Harmonic", Range (0.5f, 16, 0.01f), defRatio[k], ""));
            l.add (floatParam (p + "phase", P + " Phase", Range (0, 360), 0, "deg"));
        }
        l.add (floatParam ("shape", "Shape", Range (0, 100), 0, "%"));          // folds the wave: more harmonics
        l.add (floatParam ("stack", "Stack", Range (1, 4, 1), 1, ""));
        l.add (floatParam ("spread", "Detune", Range (0, 50), 10, "ct"));
        l.add (floatParam ("width", "Width", Range (0, 100), 60, "%"));
        l.add (floatParam ("octave", "Octave", Range (-2, 2, 1), 0, ""));
        l.add (floatParam ("penv", "Pitch Env", Range (-24, 24), 0, "st"));
        l.add (floatParam ("pdecay", "Pitch Decay", skewed (5, 2000, 120), 120, "ms"));
        l.add (choiceP ("ftype", "Filter", { "Low-pass", "Band-pass", "High-pass" }, 0));
        l.add (floatParam ("cutoff", "Cutoff", skewed (40, 20000, 2000), 9000, "Hz"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 15, "%"));
        l.add (floatParam ("fenv", "Filter Env", Range (-100, 100), 0, "%"));
        l.add (floatParam ("fkey", "Key Track", Range (0, 100), 40, "%"));
        l.add (floatParam ("fa", "F Attack", skewed (0.5f, 5000, 300), 5, "ms"));
        l.add (floatParam ("fd", "F Decay", skewed (5, 5000, 400), 400, "ms"));
        l.add (floatParam ("fs", "F Sustain", Range (0, 100), 30, "%"));
        l.add (floatParam ("fr", "F Release", skewed (5, 8000, 500), 400, "ms"));
        l.add (floatParam ("aa", "Attack", skewed (0.5f, 5000, 300), 3, "ms"));
        l.add (floatParam ("ad", "Decay", skewed (5, 5000, 400), 500, "ms"));
        l.add (floatParam ("as", "Sustain", Range (0, 100), 80, "%"));
        l.add (floatParam ("ar", "Release", skewed (5, 8000, 500), 350, "ms"));
        l.add (floatParam ("vibrate", "Vibrato Rate", skewed (0.1f, 12, 4), 5, "Hz"));
        l.add (floatParam ("vibdepth", "Vibrato", Range (0, 100), 0, "ct"));
        l.add (floatParam ("wobrate", "Filter LFO Rate", skewed (0.05f, 12, 2), 0.5f, "Hz"));
        l.add (floatParam ("wobdepth", "Filter LFO", Range (0, 100), 0, "%"));
        l.add (floatParam ("tremrate", "Tremolo Rate", skewed (0.1f, 15, 4), 4, "Hz"));
        l.add (floatParam ("tremdepth", "Tremolo", Range (0, 100), 0, "%"));
        l.add (floatParam ("glide", "Glide", skewed (0, 1000, 120), 0, "ms"));
        l.add (floatParam ("velocity", "Velocity", Range (0, 100), 60, "%"));
        l.add (floatParam ("chorus", "Chorus", Range (0, 100), 20, "%"));
        l.add (floatParam ("dlymix", "Delay", Range (0, 100), 0, "%"));
        l.add (choiceP ("dlytime", "Delay Time", delayNames, 2));
        l.add (floatParam ("dlyfb", "Delay Feedback", Range (0, 90), 35, "%"));
        l.add (floatParam ("revmix", "Reverb", Range (0, 100), 15, "%"));
        l.add (floatParam ("revsize", "Room", Range (0, 100), 60, "%"));
        l.add (floatParam ("volume", "Volume", Range (-36, 6), -8, "dB"));
        return l;
    }

    // the designed wave, for the faceplate (one cycle, 256 points)
    std::array<float, 256> waveShape() const
    {
        std::array<float, 256> w {};
        float peak = 1.0e-6f;
        for (int i = 0; i < 256; ++i)
        {
            float x = 0;
            for (int k = 0; k < 4; ++k) x += gain (k) * std::sin (juce::MathConstants<float>::twoPi * (ratio (k) * i / 256.0f + phase (k)));
            w[(size_t) i] = x;
            peak = juce::jmax (peak, std::abs (x));
        }
        const float sh = param ("shape") * 0.01f;
        for (auto& v : w) { v /= peak; if (sh > 0) v = std::sin (v * (1.0f + sh * 4.0f) * juce::MathConstants<float>::halfPi) ; }
        return w;
    }
    std::atomic<float> liveLevel { 0 };

    void prepareToPlay (double sr, int block) override
    {
        currentSampleRate = sr;
        for (auto& v : voices) v = {};
        chorusBuf[0].assign ((size_t) (sr * 0.05) + 4, 0.0f);
        chorusBuf[1].assign ((size_t) (sr * 0.05) + 4, 0.0f);
        delayBuf[0].assign ((size_t) (sr * 3.0) + 4, 0.0f);
        delayBuf[1].assign ((size_t) (sr * 3.0) + 4, 0.0f);
        cPos = dPos = 0;
        reverb.setSampleRate (sr);
        reverb.reset();
        juce::ignoreUnused (block);
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buffer.getNumSamples();
        buffer.clear();
        if (buffer.getNumChannels() < 2) return;
        const double sr = currentSampleRate;
        const auto& tab = sine();

        float g[4], r[4], ph[4];
        float gsum = 0;
        for (int k = 0; k < 4; ++k) { g[k] = gain (k); r[k] = ratio (k); ph[k] = phase (k); gsum += g[k]; }
        const float norm = 1.0f / juce::jmax (0.3f, gsum);
        const float shape = param ("shape") * 0.01f;
        const int stack = juce::jlimit (1, 4, (int) param ("stack"));
        const float spread = param ("spread"), width = param ("width") * 0.01f;
        const float oct = std::pow (2.0f, param ("octave"));
        const float penv = param ("penv"), pdecay = param ("pdecay");
        const int ftype = (int) param ("ftype");
        const float cutoff = param ("cutoff"), k = 1.4142f * (1.0f - 0.95f * param ("reso") * 0.01f);
        const float fenv = param ("fenv") * 0.01f, fkey = param ("fkey") * 0.01f;
        const float fa = param ("fa"), fd = param ("fd"), fs = param ("fs") * 0.01f, fr = param ("fr");
        const float aa = param ("aa"), ad = param ("ad"), as = param ("as") * 0.01f, ar = param ("ar");
        const float vib = param ("vibdepth"), wob = param ("wobdepth") * 0.01f, trem = param ("tremdepth") * 0.01f;
        const double vibInc = param ("vibrate") / sr, wobInc = param ("wobrate") / sr, tremInc = param ("tremrate") / sr;
        const float glideMs = param ("glide"), velAmt = param ("velocity") * 0.01f;
        const float vol = juce::Decibels::decibelsToGain (param ("volume"));
        const float glideK = glideMs < 1 ? 1.0f : 1.0f - std::exp (-1.0f / (glideMs * 0.001f * (float) sr));

        auto it = midi.cbegin();
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            while (it != midi.cend() && (*it).samplePosition <= i)
            {
                const auto m = (*it).getMessage();
                if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff()) noteOff (m.getNoteNumber());
                else if (m.isControllerOfType (64)) { pedal = m.getControllerValue() >= 64; if (! pedal) for (auto& v : voices) if (v.held && ! v.keyDown) { v.held = false; v.amp.off(); v.filt.off(); } }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) { v.amp.off(); v.filt.off(); }
                ++it;
            }
            vibPh += vibInc; if (vibPh >= 1) vibPh -= 1;
            wobPh += wobInc; if (wobPh >= 1) wobPh -= 1;
            tremPh += tremInc; if (tremPh >= 1) tremPh -= 1;
            const float vibMul = std::pow (2.0f, vib / 1200.0f * tab.at (vibPh));
            const float wobOct = wob * 3.0f * tab.at (wobPh);
            const float tremG = 1.0f - trem * (0.5f + 0.5f * tab.at (tremPh));

            float L = 0, R = 0;
            for (auto& v : voices)
            {
                if (v.amp.stage == Adsr::Idle) continue;
                v.freq += glideK * (v.target - v.freq);
                const float a = v.amp.next (aa, ad, as, ar, sr);
                const float fe = v.filt.next (fa, fd, fs, fr, sr);
                v.pitchEnv *= v.pitchK;
                const double base = v.freq * oct * vibMul * std::pow (2.0, penv * v.pitchEnv / 12.0);
                float sl = 0, sr2 = 0;
                for (int s = 0; s < stack; ++s)
                {
                    const double det = stack == 1 ? 1.0 : std::pow (2.0, spread * ((double) s / (stack - 1) - 0.5) / 1200.0 * 2.0);
                    const double f0 = base * det;
                    float x = 0;
                    for (int q = 0; q < 4; ++q)
                    {
                        if (g[q] <= 0.0001f) continue;
                        const double fq = f0 * r[q];
                        if (fq > sr * 0.45) continue;            // above what the sample rate can hold
                        v.ph[s][q] += fq / sr;
                        if (v.ph[s][q] >= 1.0) v.ph[s][q] -= std::floor (v.ph[s][q]);
                        x += g[q] * tab.at (v.ph[s][q] + ph[q]);
                    }
                    x *= norm;
                    if (shape > 0) x = tab.at (x * (1.0f + shape * 4.0f) * 0.25);   // folding: sin of the wave
                    const float pan = stack == 1 ? 0.5f : 0.5f + width * ((float) s / (stack - 1) - 0.5f);
                    sl += x * (1.0f - pan) * 1.4f;
                    sr2 += x * pan * 1.4f;
                }
                sl /= std::sqrt ((float) stack); sr2 /= std::sqrt ((float) stack);
                // the filter, per voice
                if (--v.coefCount <= 0)
                {
                    v.coefCount = 16;
                    const float keyMul = std::pow ((float) (v.freq / 261.63), fkey);
                    const float fc = juce::jlimit (30.0f, (float) sr * 0.45f, cutoff * keyMul * std::pow (2.0f, fenv * 6.0f * fe + wobOct));
                    const float gg = std::tan (juce::MathConstants<float>::pi * fc / (float) sr);
                    v.a1 = 1.0f / (1.0f + gg * (gg + k)); v.a2 = gg * v.a1; v.a3 = gg * v.a2;
                }
                float out[2] { sl, sr2 };
                for (int c = 0; c < 2; ++c)
                {
                    const float x = out[c];
                    const float v3 = x - v.z[c][1], v1 = v.a1 * v.z[c][0] + v.a2 * v3, v2 = v.z[c][1] + v.a2 * v.z[c][0] + v.a3 * v3;
                    v.z[c][0] = 2 * v1 - v.z[c][0]; v.z[c][1] = 2 * v2 - v.z[c][1];
                    out[c] = ftype == 0 ? v2 : ftype == 1 ? v1 * k : x - k * v1 - v2;
                }
                const float vg = a * (1.0f - velAmt + velAmt * v.vel);
                L += out[0] * vg; R += out[1] * vg;
            }
            L *= tremG * 0.5f; R *= tremG * 0.5f;
            buffer.setSample (0, i, L);
            buffer.setSample (1, i, R);
            peak = juce::jmax (peak, std::abs (L), std::abs (R));
        }
        effects (buffer, n);
        buffer.applyGain (vol);
        liveLevel = peak;
        measureOut (buffer);
    }

private:
    struct Voice
    {
        int note = -1;
        double freq = 440, target = 440;
        float vel = 1, pitchEnv = 0, pitchK = 0.999f;
        bool keyDown = false, held = false;
        Adsr amp, filt;
        double ph[4][4] {};
        float z[2][2] {}, a1 = 1, a2 = 0, a3 = 0;
        int coefCount = 0;
        juce::int64 age = 0;
    };
    std::array<Voice, maxVoices> voices;
    juce::int64 ageCounter = 0;
    double vibPh = 0, wobPh = 0, tremPh = 0, chPh = 0;
    bool pedal = false;
    double lastFreq = 0;
    std::vector<float> chorusBuf[2], delayBuf[2];
    int cPos = 0, dPos = 0;
    float dlyLp[2] {};
    juce::Reverb reverb;

    float gain (int k) const  { static const char* id[] { "again", "bgain", "cgain", "dgain" }; return param (id[k]) * 0.01f; }
    float ratio (int k) const { static const char* id[] { "aratio", "bratio", "cratio", "dratio" }; return param (id[k]); }
    float phase (int k) const { static const char* id[] { "aphase", "bphase", "cphase", "dphase" }; return param (id[k]) / 360.0f; }

    void noteOn (int note, float vel)
    {
        const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        Voice* v = nullptr;
        for (auto& x : voices) if (x.note == note && x.amp.stage != Adsr::Idle) { v = &x; break; }   // retrigger
        if (v == nullptr) for (auto& x : voices) if (x.amp.stage == Adsr::Idle) { v = &x; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }   // steal the oldest
        const bool glide = param ("glide") >= 1 && lastFreq > 0;
        v->note = note;
        v->target = f;
        v->freq = glide ? lastFreq : f;
        lastFreq = f;
        v->vel = vel;
        v->keyDown = true;
        v->held = false;
        v->age = ++ageCounter;
        v->pitchEnv = 1.0f;
        v->pitchK = (float) std::exp (-4.6 / juce::jmax (1.0, param ("pdecay") * 0.001 * currentSampleRate));
        if (v->amp.stage == Adsr::Idle) { for (auto& a : v->ph) for (auto& p : a) p = 0; v->z[0][0] = v->z[0][1] = v->z[1][0] = v->z[1][1] = 0; }
        v->amp.on();
        v->filt.on();
    }
    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.note == note && v.keyDown)
            {
                v.keyDown = false;
                if (pedal) v.held = true;
                else { v.amp.off(); v.filt.off(); }
            }
    }

    void effects (juce::AudioBuffer<float>& b, int n)
    {
        const double sr = currentSampleRate;
        // chorus: two slowly moving taps
        const float ch = param ("chorus") * 0.01f;
        if (ch > 0.001f)
        {
            const int size = (int) chorusBuf[0].size();
            for (int i = 0; i < n; ++i)
            {
                chPh += 0.6 / sr; if (chPh >= 1) chPh -= 1;
                for (int c = 0; c < 2; ++c)
                {
                    const float x = b.getSample (c, i);
                    chorusBuf[c][(size_t) cPos] = x;
                    const double d = (7.0 + 3.5 * std::sin (juce::MathConstants<double>::twoPi * (chPh + c * 0.25))) * 0.001 * sr;
                    double rp = cPos - d; while (rp < 0) rp += size;
                    const int i0 = (int) rp; const float f = (float) (rp - i0);
                    const float y = chorusBuf[c][(size_t) i0] + f * (chorusBuf[c][(size_t) ((i0 + 1) % size)] - chorusBuf[c][(size_t) i0]);
                    b.setSample (c, i, x * (1.0f - 0.35f * ch) + y * 0.7f * ch);
                }
                cPos = (cPos + 1) % size;
            }
        }
        // delay, in time with the song, ping-ponging
        const float dm = param ("dlymix") * 0.01f;
        if (dm > 0.001f)
        {
            const int size = (int) delayBuf[0].size();
            const int d = juce::jlimit (1, size - 1, (int) (delayBeats ((int) param ("dlytime")) * 60.0 / getBpm() * sr));
            const float fb = param ("dlyfb") * 0.01f, lk = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 4000.0f / (float) sr);
            for (int i = 0; i < n; ++i)
            {
                const int rp = (dPos - d + size) % size;
                const float yl = delayBuf[0][(size_t) rp], yr = delayBuf[1][(size_t) rp];
                const float xl = b.getSample (0, i), xr = b.getSample (1, i);
                dlyLp[0] += lk * (yr - dlyLp[0]); dlyLp[1] += lk * (yl - dlyLp[1]);
                delayBuf[0][(size_t) dPos] = 0.5f * (xl + xr) + dlyLp[0] * fb;   // left feeds right feeds left
                delayBuf[1][(size_t) dPos] = dlyLp[1] * fb;
                b.setSample (0, i, xl + yl * dm);
                b.setSample (1, i, xr + yr * dm);
                dPos = (dPos + 1) % size;
            }
        }
        // reverb
        const float rm = param ("revmix") * 0.01f;
        if (rm > 0.001f)
        {
            juce::Reverb::Parameters p;
            p.roomSize = 0.3f + 0.69f * param ("revsize") * 0.01f;
            p.damping = 0.45f;
            p.wetLevel = rm * 0.6f;
            p.dryLevel = 1.0f - rm * 0.35f;
            p.width = 1.0f;
            reverb.setParameters (p);
            reverb.processStereo (b.getWritePointer (0), b.getWritePointer (1), n);
        }
    }
};

// =============================================================================
//  The faceplate: the wave you designed, live, above the knobs
// =============================================================================
class PrismFace : public EffectFace
{
public:
    explicit PrismFace (PrismFx& f) : EffectFace (f, gear::skin ("prism")), pr (f)
    {
        const auto lc = gear::ink ("prism");
        const std::vector<std::pair<const char*, const char*>> ids {
            { "again", "A GAIN" }, { "aratio", "A HARM" }, { "aphase", "A PHASE" },
            { "bgain", "B GAIN" }, { "bratio", "B HARM" }, { "bphase", "B PHASE" },
            { "cgain", "C GAIN" }, { "cratio", "C HARM" }, { "cphase", "C PHASE" },
            { "dgain", "D GAIN" }, { "dratio", "D HARM" }, { "dphase", "D PHASE" },                  // 0..11: design
            { "shape", "SHAPE" }, { "stack", "STACK" }, { "spread", "DETUNE" }, { "width", "WIDTH" },
            { "octave", "OCTAVE" }, { "glide", "GLIDE" },                                             // 12..17: voice
            { "cutoff", "CUTOFF" }, { "reso", "RES" }, { "fenv", "ENV" }, { "fkey", "KEY" },
            { "fa", "A" }, { "fd", "D" }, { "fs", "S" }, { "fr", "R" },                               // 18..25: filter
            { "aa", "A" }, { "ad", "D" }, { "as", "S" }, { "ar", "R" }, { "velocity", "VEL" }, { "volume", "VOLUME" },   // 26..31: amp
            { "penv", "PITCH ENV" }, { "pdecay", "P DECAY" }, { "vibrate", "VIB RATE" }, { "vibdepth", "VIBRATO" },
            { "wobrate", "FLT RATE" }, { "wobdepth", "FLT LFO" }, { "tremrate", "TRM RATE" }, { "tremdepth", "TREMOLO" },  // 32..39: motion
            { "chorus", "CHORUS" }, { "dlymix", "DELAY" }, { "dlyfb", "FEEDBACK" }, { "revmix", "REVERB" }, { "revsize", "ROOM" } };  // 40..44: fx
        for (auto& [id, name] : ids) knob (id, name, lc, 52);
        ftype = choice ("ftype");
        dlyBox.addItemList (delayNames, 1);
        dlyBox.setSelectedItemIndex ((int) p ("dlytime"), juce::dontSendNotification);
        dlyBox.onChange = [this] { if (auto* q = fx.state.getParameter ("dlytime")) q->setValueNotifyingHost (q->convertTo0to1 ((float) dlyBox.getSelectedItemIndex())); };
        addAndMakeVisible (dlyBox);
        setSize (1180, 556);
        startTimerHz (30);
    }
    void timerCallback() override
    {
        if (dlyBox.getSelectedItemIndex() != (int) p ("dlytime")) dlyBox.setSelectedItemIndex ((int) p ("dlytime"), juce::dontSendNotification);
        repaint (screen);
    }

    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), "prism");
        const auto& sp = gear::spec ("prism");
        // the wave
        auto a = screen.toFloat();
        g.setColour (juce::Colour (0xff04121a));
        g.fillRoundedRectangle (a, 8.0f);
        auto plot = a.reduced (14, 12);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
        const auto w = pr.waveShape();
        const float lvl = juce::jlimit (0.0f, 1.0f, pr.liveLevel.load() * 2.0f);
        for (int copy = 0; copy < 3; ++copy)
        {
            juce::Path p;
            const float off = copy * 0.08f;
            for (int i = 0; i < 2 * 256; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * i / 511.0f;
                const float y = plot.getCentreY() - w[(size_t) ((i + (int) (off * 256)) % 256)] * plot.getHeight() * 0.42f * (copy == 0 ? 1.0f : 0.8f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (sp.accent.withAlpha (copy == 0 ? 0.25f + 0.5f * lvl : 0.12f));
            g.strokePath (p, juce::PathStrokeType (copy == 0 ? 6.0f : 2.0f));
            if (copy == 0) { g.setColour (sp.accent.brighter (0.5f)); g.strokePath (p, juce::PathStrokeType (1.8f)); }
        }
        // the four partials as bars
        const juce::Colour cols[] { juce::Colour (0xffff6b6b), juce::Colour (0xff7cf29a), juce::Colour (0xff6bb8ff), juce::Colour (0xfff5d96b) };
        auto bars = plot.removeFromRight (120).withTrimmedTop (plot.getHeight() * 0.1f);
        for (int k = 0; k < 4; ++k)
        {
            static const char* gid[] { "again", "bgain", "cgain", "dgain" };
            const float gv = pr.param (gid[k]) * 0.01f;
            auto col = bars.removeFromLeft (30).reduced (6, 0);
            g.setColour (cols[k].withAlpha (0.25f));
            g.fillRect (col);
            g.setColour (cols[k]);
            g.fillRect (col.withTop (col.getBottom() - col.getHeight() * gv));
            g.setFont (theme::font (11.0f, true));
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + k)), col.withY (col.getBottom() + 2).withHeight (12).expanded (4, 0), juce::Justification::centred);
        }
        gear::bezel (g, a, 8.0f);
        // section titles
        g.setColour (gear::ink ("prism"));
        g.setFont (theme::font (11.5f, true));
        for (auto& [r, t] : titles) g.drawText (t, r, juce::Justification::centredLeft);
        g.setColour (gear::ink ("prism").withAlpha (0.25f));
        for (auto& [r, t] : titles) g.drawHorizontalLine (r.getBottom(), (float) r.getX() + juce::GlyphArrangement::getStringWidth (theme::font (11.5f, true), t) + 8, (float) r.getRight());
    }

    void resized() override
    {
        titles.clear();
        auto r = getLocalBounds().reduced (20, 12);
        r.removeFromTop (40);
        auto top = r.removeFromTop (190);
        screen = top.removeFromLeft (440);
        top.removeFromLeft (16);
        // design: 4 rows of 3 knobs
        section (top.removeFromTop (16), "DESIGN  -  FOUR PARTIALS");
        auto design = top;
        const int dw = design.getWidth() / 2;
        auto colA = design.removeFromLeft (dw), colB = design;
        auto rowH = colA.getHeight() / 2;
        auto placeRow = [this] (juce::Rectangle<int> area, int from, int count)
        {
            const int w = area.getWidth() / count;
            for (int i = 0; i < count; ++i) knobs[from + i]->setBounds (area.removeFromLeft (w).reduced (2, 0));
        };
        placeRow (colA.removeFromTop (rowH), 0, 3);
        placeRow (colA, 3, 3);
        placeRow (colB.removeFromTop (rowH), 6, 3);
        placeRow (colB, 9, 3);
        r.removeFromTop (10);

        auto row2 = r.removeFromTop (130);
        r.removeFromTop (8);
        auto row3 = r.removeFromTop (130);
        // row 2: voice | filter
        auto voice = row2.removeFromLeft (row2.getWidth() * 6 / 14);
        section (voice.removeFromTop (16), "VOICE");
        placeRow (voice.reduced (0, 4), 12, 6);
        row2.removeFromLeft (14);
        auto filt = row2;
        auto ft = filt.removeFromTop (16);
        section (ft.removeFromLeft (ft.getWidth() - 270), "FILTER");
        ftype->setBounds (ft.removeFromRight (260).withHeight (22));
        placeRow (filt.reduced (0, 6), 18, 8);
        // row 3: amp | motion | fx
        auto amp = row3.removeFromLeft (row3.getWidth() * 6 / 19);
        section (amp.removeFromTop (16), "AMP");
        placeRow (amp.reduced (0, 4), 26, 6);
        row3.removeFromLeft (14);
        auto motion = row3.removeFromLeft (row3.getWidth() * 8 / 13);
        section (motion.removeFromTop (16), "PITCH ENV  /  LFOS");
        placeRow (motion.reduced (0, 4), 32, 8);
        row3.removeFromLeft (14);
        auto fx = row3;
        auto fxt = fx.removeFromTop (16);
        section (fxt.removeFromLeft (fxt.getWidth() - 130), "FX");
        dlyBox.setBounds (fxt.removeFromRight (124).withHeight (20).translated (0, -3));
        placeRow (fx.reduced (0, 4), 40, 5);
    }

private:
    PrismFx& pr;
    Switch* ftype = nullptr;
    juce::ComboBox dlyBox;
    juce::Rectangle<int> screen;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> titles;
    void section (juce::Rectangle<int> r, const juce::String& t) { titles.push_back ({ r, t }); }
};

std::unique_ptr<BuiltinFx> createPrism() { return std::make_unique<PrismFx>(); }

juce::AudioProcessorEditor* createFaceplatePrism (BuiltinFx& fx)
{
    if (auto* p = dynamic_cast<PrismFx*> (&fx)) return new PrismFace (*p);
    return nullptr;
}

} // namespace rs
