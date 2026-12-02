// =============================================================================
//  RENASOUND effects, fifth set:
//    Flanger       a short sweeping delay that whooshes like a jet; through-zero mode
//    Auto Filter   a resonant filter moved by an LFO, by how loud you play, by a pedal (wah)
//                  or by random steps in time with the song
//    Distortion    seven kinds of drive, on the whole sound or split into three bands
//    Glitch        stutters, reverses, tape stops, chops and pitch jumps in time with the song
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
    void screenBox (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c) { g.setColour (c); g.fillRoundedRectangle (r, 8.0f); gear::bezel (g, r, 8.0f); }
    void splitPanel (juce::Rectangle<int> all, juce::Rectangle<int>& screen, juce::Rectangle<int>& controls, int screenH)
    {
        auto r = all.reduced (20, 12);
        r.removeFromTop (40);
        screen = r.removeFromTop (screenH);
        r.removeFromTop (14);
        controls = r;
    }

    // ---- tempo sync ----
    const juce::StringArray syncNames { "Free", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" };
    double syncBeats (int i)
    {
        static const double beats[] { 0, 16, 8, 4, 2, 1, 0.5, 0.25, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 };
        return beats[juce::jlimit (0, 11, i)];
    }

    // an LFO's phase (0..1): locked to the song while it plays, free otherwise
    struct Lfo
    {
        double phase = 0;
        void advance (double hz, double sr, int n) { phase = std::fmod (phase + hz * n / sr, 1.0); }
    };

    float lfoWave (int shape, double ph, float held)
    {
        switch (shape)
        {
            case 0: return 0.5f - 0.5f * (float) std::cos (ph * juce::MathConstants<double>::twoPi);   // sine, 0..1
            case 1: return (float) (ph < 0.5 ? ph * 2.0 : 2.0 - ph * 2.0);                              // triangle
            case 2: return (float) ph;                                                                  // saw up
            case 3: return (float) (1.0 - ph);                                                          // saw down
            case 4: return ph < 0.5 ? 1.0f : 0.0f;                                                      // square
            default: return held;                                                                       // random steps
        }
    }

    // 4-point cubic read from a circular buffer, `delay` samples behind `writePos`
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

    // zero-delay-feedback state variable filter: low, band and high at once
    struct Svf
    {
        float s1 = 0, s2 = 0;
        void reset() { s1 = s2 = 0; }
        void process (float x, float g, float k, float& lp, float& bp, float& hp)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            hp = (x - (g + k) * s1 - s2) * a1;
            bp = g * hp + s1;
            lp = g * bp + s2;
            s1 = g * hp + bp;
            s2 = g * bp + lp;
        }
    };

    inline float dcBlock (float x, float& xPrev, float& yPrev, float r = 0.995f)
    {
        const float y = x - xPrev + r * yPrev;
        xPrev = x; yPrev = y;
        return y;
    }
}

// =============================================================================
//  FLANGER
// =============================================================================
class FlangerFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    FlangerFx() : BuiltinFx ("flanger", "Flanger", layout()) {}
    double getTailLengthSeconds() const override { return 0.5; }

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("mode", "Mode", { "Classic", "Through-zero" }, 0));
        l.add (floatParam ("rate", "Rate", skewed (0.02f, 10, 0.5f), 0.3f, "Hz"));
        l.add (choiceP ("sync", "Sync", syncNames, 0));
        l.add (floatParam ("depth", "Depth", Range (0, 100), 60, "%"));
        l.add (floatParam ("delay", "Delay", skewed (0.1f, 10, 1.5f), 1.0f, "ms"));
        l.add (floatParam ("feedback", "Feedback", Range (-95, 95), 50, "%"));
        l.add (choiceP ("shape", "Shape", { "Sine", "Triangle" }, 0));
        l.add (floatParam ("stereo", "Stereo", Range (0, 180), 90, "deg"));
        l.add (floatParam ("tone", "Tone", skewed (1000, 20000, 6000), 12000, "Hz"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 50, "%"));
        return l;
    }

    std::atomic<float> liveDelayMs { 1.0f }, liveLfo { 0 };

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& b : buf) { b.assign ((size_t) (sr * 0.05) + 8, 0.0f); }
        for (auto& b : dryBuf) { b.assign ((size_t) (sr * 0.05) + 8, 0.0f); }
        pos = 0; lfo.phase = 0;
        for (auto& v : toneLp) v = 0;
        smoothedDelay[0] = smoothedDelay[1] = -1;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const bool tz = param ("mode") > 0.5f;
        const int sync = (int) param ("sync");
        const float depth = param ("depth") * 0.01f;
        const float base = param ("delay");
        const float fb = param ("feedback") * 0.01f * 0.97f;
        const int shape = (int) param ("shape");
        const double stereo = param ("stereo") / 360.0;
        const float toneK = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (param ("tone"), (float) sr * 0.45f) / (float) sr);
        const float mix = param ("mix") * 0.01f;
        const float sweep = depth * 7.0f;                                    // ms of movement
        const int size = (int) buf[0].size();

        // the LFO: locked to the song when synced and playing
        double hz = param ("rate");
        const auto ppq = getPpq();
        if (sync > 0)
        {
            const double beats = syncBeats (sync);
            hz = getBpm() / 60.0 / beats;
            if (ppq) lfo.phase = std::fmod (*ppq / beats, 1.0);
        }
        const double phStep = hz / sr;

        for (int i = 0; i < n; ++i)
        {
            const double ph0 = lfo.phase;
            lfo.phase += phStep; if (lfo.phase >= 1.0) lfo.phase -= 1.0;
            for (int c = 0; c < chans; ++c)
            {
                const double ph = std::fmod (ph0 + (c == 1 ? stereo : 0.0), 1.0);
                const float w = lfoWave (shape, ph, 0);
                // classic: the delay sweeps up from the base time. Through-zero: the dry path is delayed too, by the middle
                // of the sweep, so the wet passes right through it (and the notches sweep all the way up and vanish)
                float dMs = tz ? base * 0.25f + sweep * w : base + sweep * w;
                float& sm = smoothedDelay[c];
                if (sm < 0) sm = dMs;
                sm += 0.002f * (dMs - sm);
                dMs = sm;
                const double dSamp = juce::jlimit (1.0, (double) size - 4, dMs * 0.001 * sr);
                const float x = b.getSample (c, i);
                const float wet = readCubic (buf[(size_t) c], pos, dSamp);
                toneLp[c] += toneK * (wet - toneLp[c]);
                // feedback, gently saturated so high settings scream rather than blow up
                buf[(size_t) c][(size_t) pos] = x + fb * std::tanh (toneLp[c]);
                dryBuf[(size_t) c][(size_t) pos] = x;
                float dry = x;
                if (tz) dry = readCubic (dryBuf[(size_t) c], pos, juce::jlimit (1.0, (double) size - 4, (base * 0.25f + sweep * 0.5f) * 0.001 * sr));
                const float wetOut = tz ? -toneLp[c] : toneLp[c];          // through-zero: opposite polarity, so they cancel at the crossing
                b.setSample (c, i, dry * (1.0f - mix) + wetOut * mix);
                if (c == 0 && i == n - 1) { liveDelayMs = dMs; liveLfo = w; }
            }
            pos = (pos + 1) % size;
        }
        if (historyTick (n)) pushHistory (liveLfo.load());
        measureOut (b);
    }

    // how loud each frequency comes out right now (for the display)
    double responseAt (double f) const
    {
        const bool tz = param ("mode") > 0.5f;
        const double mix = param ("mix") * 0.01, fb = param ("feedback") * 0.01 * 0.97;
        const double d = liveDelayMs.load() * 0.001;
        const double dDry = tz ? (param ("delay") * 0.25 + param ("depth") * 0.01 * 7.0 * 0.5) * 0.001 : 0.0;
        const double w = juce::MathConstants<double>::twoPi * f;
        const std::complex<double> z (std::cos (-w * d), std::sin (-w * d));
        const std::complex<double> zd (std::cos (-w * dDry), std::sin (-w * dDry));
        const std::complex<double> wet = z / (1.0 - fb * z) * (tz ? -1.0 : 1.0);
        return std::abs ((1.0 - mix) * zd + mix * wet);
    }

private:
    std::array<std::vector<float>, 2> buf, dryBuf;
    int pos = 0;
    Lfo lfo;
    float toneLp[2] {}, smoothedDelay[2] { -1, -1 };
};

class FlangerFace : public EffectFace
{
public:
    explicit FlangerFace (FlangerFx& f)
        : EffectFace (f, gear::skin ("flanger")), fl (f)
    {
        const auto lc = gear::ink ("flanger");
        for (auto [id, name] : { std::pair { "rate", "RATE" }, { "depth", "DEPTH" }, { "delay", "DELAY" }, { "feedback", "FEEDBACK" },
                                 { "stereo", "STEREO" }, { "tone", "TONE" }, { "mix", "MIX" } })
            knob (id, name, lc, 60);
        mode = choice ("mode");
        shape = choice ("shape");
        syncBox.addItemList (syncNames, 1);
        syncBox.onChange = [this] { if (auto* p = fx.state.getParameter ("sync")) p->setValueNotifyingHost (p->convertTo0to1 ((float) syncBox.getSelectedItemIndex())); };
        addAndMakeVisible (syncBox);
        setSize (900, 500);
        startTimerHz (40);
    }
    void timerCallback() override
    {
        if (syncBox.getSelectedItemIndex() != (int) p ("sync")) syncBox.setSelectedItemIndex ((int) p ("sync"), juce::dontSendNotification);
        knobs[0]->setEnabled (p ("sync") < 0.5f);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), "flanger");
        auto a = screen.toFloat();
        screenBox (g, a, juce::Colour (0xff041013));
        auto plot = a.reduced (12, 14);
        // the comb: notches sweeping through the spectrum
        g.setColour (juce::Colour (0xff1d3c42));
        for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) logX (f, plot), plot.getY(), plot.getBottom());
        juce::Path p;
        for (int i = 0; i <= 300; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * i / 300.0f;
            const double f = xToLogF (x, plot);
            const double db = juce::Decibels::gainToDecibels (fl.responseAt (f), -30.0);
            const float y = plot.getCentreY() - (float) juce::jlimit (-30.0, 15.0, db) / 30.0f * plot.getHeight() * 0.5f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xff3fd6e6).withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (6.0f));
        g.setColour (juce::Colour (0xffbff6fc));
        g.strokePath (p, juce::PathStrokeType (1.6f));
        g.setColour (juce::Colour (0xff86b9bf)); g.setFont (theme::font (10.5f, true));
        g.drawText (juce::String (fl.liveDelayMs.load(), 2) + " ms", plot.removeFromTop (14), juce::Justification::topRight);
        g.drawText ("SYNC", syncLabel, juce::Justification::centredRight);
    }
    void resized() override
    {
        juce::Rectangle<int> c;
        splitPanel (getLocalBounds(), screen, c, 200);
        auto top = c.removeFromTop (28);
        mode->setBounds (top.removeFromLeft (260));
        top.removeFromLeft (16);
        shape->setBounds (top.removeFromLeft (200));
        syncBox.setBounds (top.removeFromRight (130));
        syncLabel = top.removeFromRight (50);
        c.removeFromTop (10);
        row (c, 0, 7);
    }
private:
    FlangerFx& fl;
    Switch* mode = nullptr; Switch* shape = nullptr;
    juce::ComboBox syncBox;
    juce::Rectangle<int> screen, syncLabel;
};

// =============================================================================
//  AUTO FILTER / WAH
// =============================================================================
class AutoFilterFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    AutoFilterFx() : BuiltinFx ("autofilter", "Auto Filter", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("source", "Moved by", { "LFO", "Envelope", "Pedal", "Random steps" }, 0));
        l.add (choiceP ("type", "Filter", { "Low-pass", "Band-pass", "High-pass", "Notch", "Wah" }, 0));
        l.add (floatParam ("freq", "Frequency", skewed (30, 15000, 800), 400, "Hz"));
        l.add (floatParam ("range", "Range", Range (-6, 6), 3.5f, "oct"));
        l.add (floatParam ("reso", "Resonance", Range (0, 100), 55, "%"));
        l.add (floatParam ("rate", "Rate", skewed (0.05f, 20, 2), 1.0f, "Hz"));
        l.add (choiceP ("sync", "Sync", syncNames, 5));
        l.add (choiceP ("shape", "Shape", { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" }, 0));
        l.add (floatParam ("stereo", "Stereo", Range (0, 180), 0, "deg"));
        l.add (floatParam ("sens", "Sensitivity", Range (0, 100), 60, "%"));
        l.add (floatParam ("attack", "Attack", skewed (1, 500, 40), 10, "ms"));
        l.add (floatParam ("release", "Release", skewed (10, 2000, 200), 150, "ms"));
        l.add (floatParam ("pedal", "Pedal", Range (0, 100), 50, "%"));
        l.add (floatParam ("glide", "Glide", Range (0, 100), 20, "%"));
        l.add (floatParam ("drive", "Drive", Range (0, 100), 0, "%"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 100, "%"));
        return l;
    }

    std::atomic<float> liveFreq { 400 }, liveMod { 0 };

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        for (auto& f : svf) f.reset();
        for (auto& e : env) e = 0;
        for (auto& m : modSmooth) m = -1;
        lfo.phase = 0; held = 0.5f;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const int src = (int) param ("source"), type = (int) param ("type"), sync = (int) param ("sync"), shape = (int) param ("shape");
        const float base = param ("freq"), range = param ("range"), reso = param ("reso") * 0.01f;
        const double stereo = param ("stereo") / 360.0;
        const float sens = juce::Decibels::decibelsToGain (param ("sens") * 0.4f);
        const float atk = std::exp (-1.0f / (float) (param ("attack") * 0.001 * sr)), rel = std::exp (-1.0f / (float) (param ("release") * 0.001 * sr));
        const float pedal = param ("pedal") * 0.01f;
        // glide: how quickly the filter follows (random steps slide instead of jumping)
        const float glideMs = 1.0f + param ("glide") * 0.01f * (src == 3 ? 250.0f : 60.0f);
        const float glideK = 1.0f - std::exp (-1.0f / (float) (glideMs * 0.001 * sr));
        const float drive = param ("drive") * 0.01f, mix = param ("mix") * 0.01f;

        // wah: a narrow peak around a voice-like range; otherwise the resonance sets the Q
        const float k = type == 4 ? 0.22f + 0.5f * (1.0f - reso) : 2.0f - 1.94f * reso;

        double hz = param ("rate");
        double beats = 0;
        const auto ppq = getPpq();
        if (sync > 0)
        {
            beats = syncBeats (sync);
            hz = getBpm() / 60.0 / beats;
            if (ppq) lfo.phase = std::fmod (*ppq / beats, 1.0);
        }
        const double phStep = hz / sr;

        float lastMod = 0;
        for (int i = 0; i < n; ++i)
        {
            const double ph0 = lfo.phase;
            lfo.phase += phStep;
            if (lfo.phase >= 1.0) { lfo.phase -= 1.0; held = rnd.nextFloat(); ++stepCounter; }
            const long long step = ppq && beats > 0 ? (long long) std::floor (*ppq / beats + (double) i * phStep) : stepCounter;
            float in[2];
            for (int c = 0; c < chans; ++c) in[c] = b.getSample (c, i);
            if (chans == 1) in[1] = in[0];

            // the envelope follower listens to both channels
            const float level = juce::jmax (std::abs (in[0]), std::abs (in[1]));
            for (int c = 0; c < 2; ++c)
            {
                env[c] = level > env[c] ? atk * env[c] + (1 - atk) * level : rel * env[c] + (1 - rel) * level;
            }

            for (int c = 0; c < chans; ++c)
            {
                float m = 0;
                switch (src)
                {
                    case 0: m = lfoWave (shape, std::fmod (ph0 + (c == 1 ? stereo : 0.0), 1.0), held); break;
                    case 1: m = juce::jlimit (0.0f, 1.0f, env[c] * sens); break;
                    case 2: m = pedal; break;
                    default:
                    {
                        // random steps in time: the same steps every time the song plays (seeded by the step number)
                        juce::Random r ((juce::int64) (step * 7919 + 17 + c * (stereo > 0 ? 31 : 0)));
                        m = r.nextFloat();
                        break;
                    }
                }
                float& sm = modSmooth[c];
                if (sm < 0) sm = m;
                sm += glideK * (m - sm);
                const float f = juce::jlimit (20.0f, (float) sr * 0.42f, base * std::pow (2.0f, range * sm));
                if (c == 0) { lastMod = sm; liveFreq = f; }
                const float g = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
                float x = in[c];
                if (drive > 0) { const float dr = 1.0f + drive * 8.0f; x = std::tanh (x * dr) / std::sqrt (dr); }
                float lp, bp, hp;
                svf[(size_t) c].process (x, g, k, lp, bp, hp);
                float y = 0;
                switch (type)
                {
                    case 0: y = lp; break;
                    case 1: y = bp * k; break;              // unity at the centre
                    case 2: y = hp; break;
                    case 3: y = lp + hp; break;
                    default: y = bp * k * 2.2f + x * 0.12f; break;   // wah: the peak, a little dry underneath
                }
                b.setSample (c, i, x * (1.0f - mix) + y * mix);
            }
        }
        liveMod = lastMod;
        if (historyTick (n)) pushHistory (lastMod);
        measureOut (b);
    }

    double responseAt (double f) const
    {
        const double fc = liveFreq.load();
        const int type = (int) param ("type");
        const float reso = param ("reso") * 0.01f;
        const double k = type == 4 ? 0.22 + 0.5 * (1.0 - reso) : 2.0 - 1.94 * reso;
        const std::complex<double> s (0.0, f / fc);
        const std::complex<double> den = s * s + k * s + 1.0;
        switch (type)
        {
            case 0: return std::abs (1.0 / den);
            case 1: return std::abs (k * s / den);
            case 2: return std::abs (s * s / den);
            case 3: return std::abs ((s * s + 1.0) / den);
            default: return std::abs (2.2 * k * s / den + 0.12);
        }
    }

private:
    std::array<Svf, 2> svf;
    float env[2] {}, modSmooth[2] { -1, -1 };
    Lfo lfo;
    float held = 0.5f;
    long long stepCounter = 0;
    juce::Random rnd { 99 };
};

class AutoFilterFace : public EffectFace
{
public:
    explicit AutoFilterFace (AutoFilterFx& f)
        : EffectFace (f, gear::skin ("autofilter")), af (f)
    {
        const auto lc = gear::ink ("autofilter");
        for (auto [id, name] : { std::pair { "freq", "FREQUENCY" }, { "range", "RANGE" }, { "reso", "RESONANCE" }, { "rate", "RATE" },
                                 { "stereo", "STEREO" }, { "glide", "GLIDE" }, { "drive", "DRIVE" }, { "mix", "MIX" },
                                 { "sens", "SENSITIVITY" }, { "attack", "ATTACK" }, { "release", "RELEASE" }, { "pedal", "PEDAL" } })
            knob (id, name, lc, 58);
        source = choice ("source");
        type = choice ("type");
        shape = choice ("shape");
        syncBox.addItemList (syncNames, 1);
        syncBox.onChange = [this] { if (auto* p = fx.state.getParameter ("sync")) p->setValueNotifyingHost (p->convertTo0to1 ((float) syncBox.getSelectedItemIndex())); };
        addAndMakeVisible (syncBox);
        setSize (940, 620);
        startTimerHz (40);
    }
    void timerCallback() override
    {
        if (syncBox.getSelectedItemIndex() != (int) p ("sync")) syncBox.setSelectedItemIndex ((int) p ("sync"), juce::dontSendNotification);
        const int src = (int) p ("source");
        // only what the chosen source uses
        knobs[3]->setEnabled ((src == 0 || src == 3) && p ("sync") < 0.5f);
        knobs[4]->setEnabled (src == 0 || src == 3);
        shape->setEnabled (src == 0);
        syncBox.setEnabled (src == 0 || src == 3);
        for (int i = 8; i <= 10; ++i) knobs[i]->setEnabled (src == 1);
        knobs[11]->setEnabled (src == 2);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), "autofilter");
        auto a = screen.toFloat();
        screenBox (g, a, juce::Colour (0xff0e0803));
        auto plot = a.reduced (12, 14);
        g.setColour (juce::Colour (0xff3d2a1a));
        for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) logX (f, plot), plot.getY(), plot.getBottom());
        juce::Path p;
        for (int i = 0; i <= 260; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * i / 260.0f;
            const double db = juce::Decibels::gainToDecibels (af.responseAt (xToLogF (x, plot)), -36.0);
            const float y = plot.getY() + plot.getHeight() * 0.35f - (float) juce::jlimit (-36.0, 24.0, db) / 36.0f * plot.getHeight() * 0.62f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xffff9c3a).withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (7.0f));
        g.setColour (juce::Colour (0xffffd29e));
        g.strokePath (p, juce::PathStrokeType (1.8f));
        // the movement over time, under the curve
        const int w0 = af.historyPos.load();
        juce::Path h;
        for (int i = 0; i < BuiltinFx::historySize; ++i)
        {
            const float v = af.history[(size_t) ((w0 + i) % BuiltinFx::historySize)].load();
            const float x = plot.getX() + plot.getWidth() * (float) i / (BuiltinFx::historySize - 1);
            const float y = plot.getBottom() - v * plot.getHeight() * 0.25f;
            if (i == 0) h.startNewSubPath (x, y); else h.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xffc7a27e).withAlpha (0.6f));
        g.strokePath (h, juce::PathStrokeType (1.2f));
        g.setColour (juce::Colour (0xffc7a27e)); g.setFont (theme::font (10.5f, true));
        g.drawText (juce::String (juce::roundToInt (af.liveFreq.load())) + " Hz", plot.removeFromTop (14), juce::Justification::topRight);
        g.drawText ("SYNC", syncLabel, juce::Justification::centredRight);
    }
    void resized() override
    {
        juce::Rectangle<int> c;
        splitPanel (getLocalBounds(), screen, c, 160);
        auto top = c.removeFromTop (26);
        source->setBounds (top.removeFromLeft (400));
        top.removeFromLeft (14);
        type->setBounds (top);
        c.removeFromTop (8);
        auto second = c.removeFromTop (26);
        shape->setBounds (second.removeFromLeft (480));
        syncBox.setBounds (second.removeFromRight (130));
        syncLabel = second.removeFromRight (50);
        c.removeFromTop (8);
        auto r1 = c.removeFromTop (c.getHeight() / 2);
        row (r1.withTrimmedBottom (6), 0, 8);
        c.removeFromTop (6);
        row (c.withTrimmedLeft (c.getWidth() / 4).withTrimmedRight (c.getWidth() / 4), 8, 12);
    }
private:
    AutoFilterFx& af;
    Switch* source = nullptr; Switch* type = nullptr; Switch* shape = nullptr;
    juce::ComboBox syncBox;
    juce::Rectangle<int> screen, syncLabel;
};

// =============================================================================
//  DISTORTION
// =============================================================================
class DistortionFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    DistortionFx() : BuiltinFx ("distortion", "Distortion", layout()) {}

    static const juce::StringArray& types()
    {
        static const juce::StringArray t { "Overdrive", "Tube", "Fuzz", "Hard clip", "Rectify", "Fold", "Crush" };
        return t;
    }

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("type", "Type", types(), 0));
        l.add (floatParam ("drive", "Drive", Range (0, 48), 18, "dB"));
        l.add (floatParam ("bias", "Bias", Range (-100, 100), 0, "%"));
        l.add (floatParam ("tone", "Tone", Range (-100, 100), 0, "%"));
        l.add (floatParam ("lowcut", "Low Cut", skewed (20, 1000, 120), 20, "Hz"));
        l.add (choiceP ("bands", "Bands", { "Single", "Multiband" }, 0));
        l.add (floatParam ("xlow", "Low / Mid", skewed (60, 1000, 250), 200, "Hz"));
        l.add (floatParam ("xhigh", "Mid / High", skewed (1000, 10000, 3000), 2500, "Hz"));
        l.add (floatParam ("dlow", "Low Drive", Range (0, 100), 30, "%"));
        l.add (floatParam ("dmid", "Mid Drive", Range (0, 100), 100, "%"));
        l.add (floatParam ("dhigh", "High Drive", Range (0, 100), 60, "%"));
        l.add (floatParam ("output", "Output", Range (-24, 12), 0, "dB"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 100, "%"));
        return l;
    }

    // the curve itself: what an input sample (already driven) becomes
    static float shape (int type, float x, float bias, float crushLevels)
    {
        switch (type)
        {
            case 0: return std::tanh (x + bias) - std::tanh (bias);                                         // overdrive
            case 1:                                                                                          // tube: softer one way than the other
            {
                const float v = x + bias * 0.5f;
                const float y = v >= 0 ? 1.0f - std::exp (-v) : -(1.0f - std::exp (v * 1.4f)) / 1.4f;
                const float b0 = bias * 0.5f >= 0 ? 1.0f - std::exp (-bias * 0.5f) : -(1.0f - std::exp (bias * 0.7f)) / 1.4f;
                return (y - b0) * 1.2f;
            }
            case 2:                                                                                          // fuzz: squares off, a bit gated
            {
                const float v = x * 2.5f + bias;
                return (float) (juce::jlimit (-1.0f, 1.0f, v) * (1.0f - 0.25f * std::exp (-std::abs (v) * 6.0f)));
            }
            case 3: return juce::jlimit (-1.0f, 1.0f, x + bias) - juce::jlimit (-1.0f, 1.0f, bias);          // hard clip
            case 4:                                                                                          // rectify: the negative half folds up
            {
                const float t = std::tanh (x + bias);
                return t >= 0 ? t : -t * (0.35f + 0.65f * (1.0f - std::abs (bias)));
            }
            case 5: return std::sin (juce::MathConstants<float>::halfPi * (x + bias));                     // fold
            default:                                                                                         // crush: fewer levels
            {
                const float t = std::tanh (x + bias);
                return std::round (t * crushLevels) / crushLevels;
            }
        }
    }

    void prepareToPlay (double sr, int block) override
    {
        currentSampleRate = sr;
        for (auto& o : os)
        {
            o = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            o->initProcessing ((size_t) juce::jmax (block, 16));
        }
        const juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (block, 16), 2 };
        for (auto* f : { &lpLow, &hpLow, &lpHigh, &hpHigh, &apLow })
        {
            f->prepare (spec);
        }
        lpLow.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hpLow.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lpHigh.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hpHigh.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        apLow.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        for (auto& band : bandBuf) band.setSize (2, juce::jmax (block, 16));
        dryBuf.setSize (2, juce::jmax (block, 16));
        std::memset (hpState, 0, sizeof (hpState)); std::memset (dcX, 0, sizeof (dcX)); std::memset (dcY, 0, sizeof (dcY));
        std::memset (tilt, 0, sizeof (tilt));
        setLatencySamples (0);
    }
    void releaseResources() override {}

    std::atomic<float> liveIn { 0 };

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        if (chans < 2) return;
        if (n > bandBuf[0].getNumSamples()) prepareToPlay (currentSampleRate, n);
        measureIn (b);
        liveIn = b.getMagnitude (0, n);
        const double sr = currentSampleRate;
        const int type = (int) param ("type");
        const float driveDb = param ("drive");
        const float bias = param ("bias") * 0.01f * 0.6f;
        const float mix = param ("mix") * 0.01f;
        const float crush = std::pow (2.0f, 9.0f - driveDb / 6.0f) ;   // more drive, fewer levels
        const bool multi = param ("bands") > 0.5f;

        for (int c = 0; c < 2; ++c) dryBuf.copyFrom (c, 0, b, juce::jmin (c, chans - 1), 0, n);

        // tighten the low end before it's driven
        const float lcK = (float) std::exp (-juce::MathConstants<double>::twoPi * param ("lowcut") / sr);
        for (int c = 0; c < chans; ++c)
        {
            auto* d = b.getWritePointer (c);
            for (int i = 0; i < n; ++i) { hpState[c] = lcK * hpState[c] + (1 - lcK) * d[i]; d[i] -= hpState[c]; }
        }

        auto drive = [&] (juce::AudioBuffer<float>& buf, int band, float gainDb)
        {
            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) n);
            auto up = os[(size_t) band]->processSamplesUp (block);
            const float g = juce::Decibels::decibelsToGain (gainDb);
            for (size_t c = 0; c < up.getNumChannels(); ++c)
            {
                auto* d = up.getChannelPointer (c);
                for (size_t i = 0; i < up.getNumSamples(); ++i) d[i] = shape (type, d[i] * g, bias, crush);
            }
            os[(size_t) band]->processSamplesDown (block);
            // make up roughly for the drive, so turning it up changes the colour more than the level
            buf.applyGain (0, n, juce::Decibels::decibelsToGain (-gainDb * 0.45f) * (1.0f + 0.25f * juce::jlimit (0.0f, 1.0f, gainDb / 12.0f)));
        };

        if (! multi)
        {
                drive (b, 0, driveDb);
        }
        else
        {
            lpLow.setCutoffFrequency (param ("xlow")); hpLow.setCutoffFrequency (param ("xlow")); apLow.setCutoffFrequency (param ("xhigh"));
            lpHigh.setCutoffFrequency (param ("xhigh")); hpHigh.setCutoffFrequency (param ("xhigh"));
            for (int c = 0; c < 2; ++c)
            {
                const auto* in = b.getReadPointer (juce::jmin (c, chans - 1));
                auto* lo = bandBuf[0].getWritePointer (c); auto* mi = bandBuf[1].getWritePointer (c); auto* hi = bandBuf[2].getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const float x = in[i];
                    const float l = apLow.processSample (c, lpLow.processSample (c, x));   // keep the low band in phase with the others
                    const float rest = hpLow.processSample (c, x);
                    lo[i] = l;
                    mi[i] = lpHigh.processSample (c, rest);
                    hi[i] = hpHigh.processSample (c, rest);
                }
            }
            // each band's drive: its own share of the main drive
            const float share[3] { param ("dlow") * 0.01f, param ("dmid") * 0.01f, param ("dhigh") * 0.01f };
            for (int k = 0; k < 3; ++k) drive (bandBuf[(size_t) k], k, driveDb * share[k]);
            for (int c = 0; c < 2; ++c)
            {
                auto* d = b.getWritePointer (juce::jmin (c, b.getNumChannels() - 1));
                for (int i = 0; i < n; ++i) d[i] = bandBuf[0].getSample (c, i) + bandBuf[1].getSample (c, i) + bandBuf[2].getSample (c, i);
            }
        }

        // after: no DC (bias and rectify make some), the tone tilt, the level and the mix
        const float tone = param ("tone") * 0.01f;
        const float gLow = juce::Decibels::decibelsToGain (-tone * 9.0f), gHigh = juce::Decibels::decibelsToGain (tone * 9.0f);
        const float tk = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 900.0f / (float) sr);
        const float out = juce::Decibels::decibelsToGain (param ("output"));
        for (int c = 0; c < 2; ++c)
        {
            auto* d = b.getWritePointer (c);
            const auto* dry = dryBuf.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                float y = dcBlock (d[i], dcX[c], dcY[c]);
                tilt[c] += tk * (y - tilt[c]);
                y = tilt[c] * gLow + (y - tilt[c]) * gHigh;
                d[i] = dry[i] * (1.0f - mix) + y * out * mix;
            }
        }
        if (historyTick (n)) pushHistory (juce::Decibels::gainToDecibels (b.getMagnitude (0, n), -80.0f));
        measureOut (b);
    }

private:
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os;
    juce::dsp::LinkwitzRileyFilter<float> lpLow, hpLow, lpHigh, hpHigh, apLow;
    std::array<juce::AudioBuffer<float>, 3> bandBuf;
    juce::AudioBuffer<float> dryBuf;
    float hpState[2] {}, dcX[2] {}, dcY[2] {}, tilt[2] {};
};

class DistortionFace : public EffectFace
{
public:
    explicit DistortionFace (DistortionFx& f)
        : EffectFace (f, gear::skin ("distortion")), ds (f)
    {
        const auto lc = gear::ink ("distortion");
        for (auto [id, name] : { std::pair { "drive", "DRIVE" }, { "bias", "BIAS" }, { "tone", "TONE" }, { "lowcut", "LOW CUT" },
                                 { "output", "OUTPUT" }, { "mix", "MIX" },
                                 { "xlow", "LOW | MID" }, { "xhigh", "MID | HIGH" }, { "dlow", "LOW DRIVE" }, { "dmid", "MID DRIVE" }, { "dhigh", "HIGH DRIVE" } })
            knob (id, name, lc, 58);
        type = choice ("type");
        bands = choice ("bands");
        setSize (920, 540);
        startTimerHz (30);
    }
    void timerCallback() override
    {
        const bool multi = p ("bands") > 0.5f;
        for (int i = 6; i < 11; ++i) knobs[i]->setEnabled (multi);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), "distortion");
        auto a = screen.toFloat();
        screenBox (g, a, juce::Colour (0xff0a0606));
        auto plot = a.reduced (14, 12);
        plot = plot.withSizeKeepingCentre (juce::jmin (plot.getWidth(), plot.getHeight() * 1.8f), plot.getHeight());
        // the curve: input level across, output up
        g.setColour (juce::Colour (0xff3a1a18));
        g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
        g.drawVerticalLine ((int) plot.getCentreX(), plot.getY(), plot.getBottom());
        const int type = (int) p ("type");
        const float gdb = p ("drive"), bias = p ("bias") * 0.01f * 0.6f;
        const float gain = juce::Decibels::decibelsToGain (gdb);
        const float crush = std::pow (2.0f, 9.0f - gdb / 6.0f);
        juce::Path curve;
        for (int i = 0; i <= 240; ++i)
        {
            const float xin = -1.0f + 2.0f * i / 240.0f;
            const float y = DistortionFx::shape (type, xin * gain, bias, crush);
            const float px = plot.getX() + plot.getWidth() * i / 240.0f;
            const float py = plot.getCentreY() - juce::jlimit (-1.2f, 1.2f, y) * plot.getHeight() * 0.42f;
            if (i == 0) curve.startNewSubPath (px, py); else curve.lineTo (px, py);
        }
        g.setColour (juce::Colour (0xffff3b30).withAlpha (0.25f));
        g.strokePath (curve, juce::PathStrokeType (8.0f));
        g.setColour (juce::Colour (0xffffb0a8));
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        // where the signal is reaching right now
        const float lvl = juce::jlimit (0.0f, 1.0f, ds.liveIn.load());
        g.setColour (juce::Colour (0xffff3b30).withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float> (plot.getCentreX() - plot.getWidth() * 0.5f * lvl, plot.getY(), plot.getWidth() * lvl, plot.getHeight()));
        g.setColour (juce::Colour (0xffb59d98)); g.setFont (theme::font (10.5f, true));
        g.drawText (DistortionFx::types()[type].toUpperCase() + "   +" + juce::String (juce::roundToInt (gdb)) + " dB", a.reduced (12, 8).toNearestInt(), juce::Justification::topRight);
    }
    void resized() override
    {
        juce::Rectangle<int> c;
        splitPanel (getLocalBounds(), screen, c, 170);
        type->setBounds (c.removeFromTop (28));
        c.removeFromTop (10);
        auto r1 = c.removeFromTop (c.getHeight() / 2);
        row (r1, 0, 6);
        auto r2 = c.reduced (0, 2);
        bands->setBounds (r2.removeFromLeft (170).withSizeKeepingCentre (170, 28));
        r2.removeFromLeft (10);
        row (r2, 6, 11);
    }
private:
    DistortionFx& ds;
    Switch* type = nullptr; Switch* bands = nullptr;
    juce::Rectangle<int> screen;
};

// =============================================================================
//  GLITCH
//  The song is cut into steps (a 1/8 or 1/16 grid). Each step either plays as it is
//  or gets one of the effects, picked by chance - the same choices every time the
//  song plays, so a part sounds the same on every playback until you change the
//  Variation. Everything it does uses the last two seconds of audio it heard.
// =============================================================================
class GlitchFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    GlitchFx() : BuiltinFx ("glitch", "Glitch", layout()) {}
    double getTailLengthSeconds() const override { return 0.2; }

    enum Action { None, Repeat, Reverse, TapeStop, Chop, PitchUp, PitchDown, HalfSpeed, NumActions };
    static const juce::StringArray& actionNames()
    {
        static const juce::StringArray a { "", "Repeat", "Reverse", "Tape stop", "Chop", "Pitch up", "Pitch down", "Half speed" };
        return a;
    }

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (choiceP ("grid", "Grid", { "1/4", "1/8", "1/16" }, 1));
        l.add (floatParam ("chance", "Chance", Range (0, 100), 35, "%"));
        l.add (choiceP ("repeat", "Repeat Length", { "1/4", "1/8", "1/16", "1/32", "1/64", "Mixed" }, 5));
        l.add (floatParam ("prepeat", "Repeat", Range (0, 100), 60, "%"));
        l.add (floatParam ("preverse", "Reverse", Range (0, 100), 30, "%"));
        l.add (floatParam ("ptape", "Tape Stop", Range (0, 100), 20, "%"));
        l.add (floatParam ("pchop", "Chop", Range (0, 100), 30, "%"));
        l.add (floatParam ("ppitch", "Pitch", Range (0, 100), 20, "%"));
        l.add (floatParam ("phalf", "Half Speed", Range (0, 100), 10, "%"));
        l.add (floatParam ("variation", "Variation", Range (1, 100, 1), 1, ""));
        l.add (floatParam ("smooth", "Smooth", Range (0, 100), 30, "%"));
        l.add (floatParam ("mix", "Mix", Range (0, 100), 100, "%"));
        return l;
    }

    double gridBeats() const { const int g = (int) param ("grid"); return g == 0 ? 1.0 : g == 1 ? 0.5 : 0.25; }

    // which effect step `k` gets (and, for repeats, how long the repeated slice is in beats)
    Action actionFor (long long k, double& repeatBeats) const
    {
        juce::Random r ((juce::int64) (k * 104729 + (long long) param ("variation") * 7919 + 3));
        r.nextInt();
        repeatBeats = 0.125;
        if (r.nextFloat() * 100.0f >= param ("chance")) return None;
        const float w[NumActions] { 0, param ("prepeat"), param ("preverse"), param ("ptape"), param ("pchop"),
                                    param ("ppitch") * 0.5f, param ("ppitch") * 0.5f, param ("phalf") };
        float total = 0; for (auto v : w) total += v;
        if (total <= 0) return None;
        float pick = r.nextFloat() * total;
        int a = 1;
        for (; a < NumActions - 1; ++a) { if (pick < w[a]) break; pick -= w[a]; }
        const int rl = (int) param ("repeat");
        static const double lens[] { 1.0, 0.5, 0.25, 0.125, 0.0625 };
        repeatBeats = rl < 5 ? lens[rl] : lens[1 + r.nextInt (4)];
        repeatBeats = juce::jmin (repeatBeats, gridBeats());
        return (Action) a;
    }

    std::atomic<long long> liveStep { -1 };
    std::atomic<int> liveAction { 0 };

    void prepareToPlay (double sr, int) override
    {
        currentSampleRate = sr;
        hist.setSize (2, (int) (sr * 2.5) + 8);
        hist.clear();
        writePos = 0; freePpq = 0; curStep = -1; action = None; wet = 0;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = b.getNumSamples(), chans = juce::jmin (2, b.getNumChannels());
        measureIn (b);
        const double sr = currentSampleRate;
        const double bpm = juce::jlimit (20.0, 400.0, getBpm());
        const double beatsPerSample = bpm / 60.0 / sr;
        const auto ppq = getPpq();
        double beat = ppq ? *ppq : freePpq;
        const double grid = gridBeats();
        const float mix = param ("mix") * 0.01f;
        // fades at every change: short by default, longer when Smooth is up
        const float fadeMs = 1.5f + param ("smooth") * 0.01f * 12.0f;
        const float fadeK = 1.0f - std::exp (-1.0f / (fadeMs * 0.001f * (float) sr));
        const int size = hist.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            // keep everything that comes in
            for (int c = 0; c < 2; ++c) hist.setSample (c, writePos, b.getSample (juce::jmin (c, chans - 1), i));

            const long long step = (long long) std::floor (beat / grid + 1.0e-9);
            if (step != curStep)
            {
                curStep = step;
                action = actionFor (step, repeatBeats);
                stepStartWrite = writePos;
                stepPosSamples = 0;
                stepLen = grid / beatsPerSample;
                sliceLen = juce::jmax (32.0, repeatBeats / beatsPerSample);
                tapeRead = 0;
                liveStep = step; liveAction = (int) action;
            }
            const double t = stepPosSamples;   // samples since the step started

            // where to read from (relative to the step's start), and whether this sample is silent
            double rel = t;
            float gate = 1.0f;
            const bool active = action != None;
            switch (action)
            {
                case Repeat:    rel = std::fmod (t, sliceLen); break;
                case Reverse:   rel = -1.0 - t; break;                                       // the step before, backwards
                case TapeStop:  { const double speed = juce::jmax (0.0, 1.0 - t / stepLen); tapeRead += speed; rel = tapeRead; gate = (float) juce::jmin (1.0, speed * 4.0); break; }
                case Chop:      { const double chop = juce::jmax (16.0, 0.125 / beatsPerSample); gate = std::fmod (t, chop) < chop * 0.5 ? 1.0f : 0.0f; break; }
                case PitchUp:   rel = std::fmod (t * 2.0, sliceLen * 2.0) - sliceLen * 2.0; break;   // the slice before, an octave up
                case PitchDown: rel = std::fmod (t * 0.5, sliceLen) - sliceLen; break;             // the slice before, an octave down
                case HalfSpeed: rel = t * 0.5; break;
                default: break;
            }
            // a tiny fade at each loop point of a repeat, so it doesn't click
            float edge = 1.0f;
            if (action == Repeat || action == PitchUp || action == PitchDown)
            {
                const double span = action == Repeat ? sliceLen : action == PitchUp ? sliceLen * 2.0 : sliceLen;
                const double ph = action == Repeat ? rel : rel + span;
                const double fadeLen = juce::jmin (span * 0.25, sr * 0.003);
                if (ph < fadeLen) edge = (float) (ph / fadeLen);
                else if (span - ph < fadeLen) edge = (float) ((span - ph) / fadeLen);
            }
            const float target = active ? 1.0f : 0.0f;
            wet += fadeK * (target - wet);
            gateSm += fadeK * 2.0f * (gate - gateSm);

            rel = juce::jmax (rel, (double) (2 - size));   // never further back than what's kept
            double rp = stepStartWrite + rel;
            while (rp < 0) rp += size;
            while (rp >= size) rp -= size;
            const int i0 = (int) rp; const float fr = (float) (rp - i0);
            for (int c = 0; c < chans; ++c)
            {
                const float s = hist.getSample (c, i0 % size) * (1 - fr) + hist.getSample (c, (i0 + 1) % size) * fr;
                const float dry = b.getSample (c, i);
                const float glitched = action == Chop ? dry * gateSm : s * edge * gateSm;
                const float y = dry * (1.0f - wet) + glitched * wet;
                b.setSample (c, i, dry * (1.0f - mix) + y * mix);
            }
            writePos = (writePos + 1) % size;
            stepPosSamples += 1.0;
            beat += beatsPerSample;
        }
        if (! ppq) freePpq = beat;
        if (historyTick (n)) pushHistory ((float) action);
        measureOut (b);
    }

private:
    juce::AudioBuffer<float> hist;
    int writePos = 0, stepStartWrite = 0;
    double freePpq = 0, stepPosSamples = 0, stepLen = 1, sliceLen = 1, repeatBeats = 0.125, tapeRead = 0;
    long long curStep = -1;
    Action action = None;
    float wet = 0, gateSm = 1;
};

class GlitchFace : public EffectFace
{
public:
    explicit GlitchFace (GlitchFx& f)
        : EffectFace (f, gear::skin ("glitch")), gl (f)
    {
        const auto lc = gear::ink ("glitch");
        for (auto [id, name] : { std::pair { "chance", "CHANCE" }, { "variation", "VARIATION" }, { "smooth", "SMOOTH" }, { "mix", "MIX" },
                                 { "prepeat", "REPEAT" }, { "preverse", "REVERSE" }, { "ptape", "TAPE STOP" }, { "pchop", "CHOP" },
                                 { "ppitch", "PITCH" }, { "phalf", "HALF SPEED" } })
            knob (id, name, lc, 56);
        grid = choice ("grid");
        repeat = choice ("repeat");
        setSize (940, 560);
        startTimerHz (30);
    }
    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), "glitch");
        g.setColour (juce::Colour (0xffa594c2)); g.setFont (theme::font (10.5f, true));
        g.drawText ("STEPS", gridLabel, juce::Justification::centredLeft);
        g.drawText ("REPEATED SLICE", repeatLabel, juce::Justification::centredLeft);
        auto a = screen.toFloat();
        screenBox (g, a, juce::Colour (0xff05050a));
        // the next 16 steps and what each one does (the same every time the song plays)
        const long long now = juce::jmax (0LL, gl.liveStep.load());
        const long long first = now - (now % 16);
        auto cells = a.reduced (12, 16);
        const float w = cells.getWidth() / 16.0f;
        static const juce::Colour cols[] { juce::Colour (0xff1c1a2a), juce::Colour (0xffff2bd6), juce::Colour (0xff2bd9ff), juce::Colour (0xffffb02b),
                                           juce::Colour (0xff7dff6b), juce::Colour (0xffb36bff), juce::Colour (0xff6b8bff), juce::Colour (0xffff6b6b) };
        for (int k = 0; k < 16; ++k)
        {
            double rb = 0;
            const auto act = gl.actionFor (first + k, rb);
            auto cell = juce::Rectangle<float> (cells.getX() + k * w, cells.getY(), w, cells.getHeight()).reduced (3, 0);
            g.setColour (cols[(int) act].withAlpha (act == GlitchFx::None ? 1.0f : 0.85f));
            g.fillRoundedRectangle (cell, 4.0f);
            if (first + k == now && gl.liveStep.load() >= 0)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (cell.expanded (1.5f), 5.0f, 2.0f);
            }
            if (act != GlitchFx::None)
            {
                g.setColour (juce::Colour (0xff07070d));
                g.setFont (theme::font (10.0f, true));
                g.saveState();
                g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, cell.getCentreX(), cell.getCentreY()));
                g.drawText (GlitchFx::actionNames()[(int) act].toUpperCase(),
                            juce::Rectangle<float> (cell.getHeight(), cell.getWidth()).withCentre (cell.getCentre()), juce::Justification::centred);
                g.restoreState();
            }
        }
    }
    void resized() override
    {
        juce::Rectangle<int> c;
        splitPanel (getLocalBounds(), screen, c, 140);
        auto labels = c.removeFromTop (16);
        gridLabel = labels.removeFromLeft (240);
        labels.removeFromLeft (20);
        repeatLabel = labels;
        auto top = c.removeFromTop (28);
        grid->setBounds (top.removeFromLeft (240));
        top.removeFromLeft (20);
        repeat->setBounds (top);
        c.removeFromTop (12);
        auto r1 = c.removeFromTop (c.getHeight() / 2);
        row (r1.withTrimmedLeft (r1.getWidth() / 6).withTrimmedRight (r1.getWidth() / 6), 0, 4);
        row (c, 4, 10);
    }
private:
    GlitchFx& gl;
    Switch* grid = nullptr; Switch* repeat = nullptr;
    juce::Rectangle<int> screen, gridLabel, repeatLabel;
};

// =============================================================================
std::unique_ptr<BuiltinFx> createFlanger()    { return std::make_unique<FlangerFx>(); }
std::unique_ptr<BuiltinFx> createAutoFilter() { return std::make_unique<AutoFilterFx>(); }
std::unique_ptr<BuiltinFx> createDistortion() { return std::make_unique<DistortionFx>(); }
std::unique_ptr<BuiltinFx> createGlitch()     { return std::make_unique<GlitchFx>(); }

juce::AudioProcessorEditor* createFaceplate5 (BuiltinFx& fx)
{
    if (auto* p = dynamic_cast<FlangerFx*> (&fx))    return new FlangerFace (*p);
    if (auto* p = dynamic_cast<AutoFilterFx*> (&fx)) return new AutoFilterFace (*p);
    if (auto* p = dynamic_cast<DistortionFx*> (&fx)) return new DistortionFace (*p);
    if (auto* p = dynamic_cast<GlitchFx*> (&fx))     return new GlitchFace (*p);
    return nullptr;
}

} // namespace rs
