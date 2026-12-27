#include "SugarAnalysis.h"
#include "../AudioEngine.h"
#include <unordered_map>

namespace rs::sugar
{

// -----------------------------------------------------------------------------
const char* roleId (Role r)
{
    switch (r)
    {
        case Role::LeadVocal:    return "leadVocal";
        case Role::BackingVocal: return "backingVocal";
        case Role::Kick:         return "kick";
        case Role::Snare:        return "snare";
        case Role::Drums:        return "drums";
        case Role::Percussion:   return "percussion";
        case Role::HiHat:        return "hihat";
        case Role::Bass:         return "bass";
        case Role::Harmonic:     return "harmonic";
        case Role::Lead:         return "leadInstrument";
        case Role::Fx:           return "fx";
        default:                 return "unknown";
    }
}

Role roleFromId (const juce::String& s)
{
    for (auto r : { Role::LeadVocal, Role::BackingVocal, Role::Kick, Role::Snare, Role::Drums, Role::Percussion, Role::HiHat,
                    Role::Bass, Role::Harmonic, Role::Lead, Role::Fx })
        if (s == roleId (r)) return r;
    return Role::Unknown;
}

const char* roleName (Role r)
{
    switch (r)
    {
        case Role::LeadVocal:    return "lead vocal";
        case Role::BackingVocal: return "backing vocal";
        case Role::Kick:         return "kick";
        case Role::Snare:        return "snare";
        case Role::Drums:        return "drums";
        case Role::Percussion:   return "percussion";
        case Role::HiHat:        return "hats";
        case Role::Bass:         return "bass";
        case Role::Harmonic:     return "chords / keys";
        case Role::Lead:         return "lead instrument";
        case Role::Fx:           return "effects / throws";
        default:                 return "unidentified";
    }
}

// -----------------------------------------------------------------------------
//  A streaming meter: everything Sugar measures, without keeping the audio
// -----------------------------------------------------------------------------
namespace
{
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    // BS.1770 K-weighting at any rate: a high shelf, then a high-pass
    void kWeighting (double sr, Biquad& shelf, Biquad& hp)
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2.0 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0; shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr), a0 = 1.0 + K / Q + K * K;
            hp.b0 = 1; hp.b1 = -2; hp.b2 = 1; hp.a1 = 2.0 * (K * K - 1.0) / a0; hp.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    inline float db (double power) { return (float) (10.0 * std::log10 (power + 1.0e-20)); }

    class Meter
    {
    public:
        explicit Meter (double sampleRate) : sr (sampleRate), fft (fftOrder)
        {
            for (int c = 0; c < 2; ++c) kWeighting (sr, shelf[c], hp[c]);
            chunkLen = juce::jmax (1, (int) std::round (sr * 0.1));
            envLen = juce::jmax (1, (int) std::round (sr * 0.01));
            window.resize (fftSize);
            for (int i = 0; i < fftSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (fftSize - 1));
            fftIn.assign (fftSize * 2, 0.0f);
            for (int b = 0; b < numBands; ++b)
            {
                binLo[b] = juce::jlimit (1, fftSize / 2, (int) std::floor (bandEdges[b] * fftSize / sr));
                binHi[b] = juce::jlimit (binLo[b], fftSize / 2, (int) std::floor (bandEdges[b + 1] * fftSize / sr));
            }
        }

        void push (const float* l, const float* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const double L = l[i], R = r[i];
                peak = juce::jmax (peak, std::abs (L), std::abs (R));
                const double kl = hp[0].process (shelf[0].process (L)), kr = hp[1].process (shelf[1].process (R));
                cK += kl * kl + kr * kr;
                cRaw += 0.5 * (L * L + R * R);
                sLR += L * R; sLL += L * L; sRR += R * R;
                const double m = 0.5 * (L + R), s = 0.5 * (L - R);
                sMid += m * m; sSide += s * s;
                eSum += m * m;
                if (++eCount == envLen) { env.push_back (db (eSum / envLen)); eSum = 0; eCount = 0; }
                fftIn[(size_t) fftFill++] = (float) m;
                if (fftFill == fftSize) spectrumFrame();
                if (++cCount == chunkLen) { chunkK.push_back (cK / chunkLen); chunkRaw.push_back (cRaw / chunkLen); cK = cRaw = 0; cCount = 0; }
            }
        }

        Measure finish() const
        {
            Measure m;
            m.peakDb = db (peak * peak);
            const int nChunks = (int) chunkK.size();
            if (nChunks == 0) return m;
            // activity: 100 ms chunks above -60 dBFS
            std::vector<int> act;
            double rawActive = 0;
            for (int i = 0; i < nChunks; ++i) if (db (chunkRaw[(size_t) i]) > -60.0f) { act.push_back (i); rawActive += chunkRaw[(size_t) i]; }
            m.active = (float) act.size() / (float) nChunks;
            double kTotal = 0; for (auto v : chunkK) kTotal += v;
            m.kEnergy = kTotal / nChunks;
            if (act.empty()) return m;
            m.rmsDb = db (rawActive / (double) act.size());
            m.crestDb = m.peakDb - m.rmsDb;
            // gated loudness from 400 ms blocks (4 chunks, 75 % overlap)
            std::vector<double> blocks;
            for (int i = 0; i + 4 <= nChunks; ++i) blocks.push_back ((chunkK[(size_t) i] + chunkK[(size_t) i + 1] + chunkK[(size_t) i + 2] + chunkK[(size_t) i + 3]) / 4.0);
            auto gated = [&blocks] (double thresholdLufs, double& meanOut)
            {
                double s = 0; int n = 0;
                for (auto z : blocks) if (-0.691 + 10.0 * std::log10 (z + 1.0e-20) > thresholdLufs) { s += z; ++n; }
                meanOut = n > 0 ? s / n : 0; return n;
            };
            double abs70 = 0;
            if (gated (-70.0, abs70) > 0)
            {
                const double rel = -0.691 + 10.0 * std::log10 (abs70) - 10.0;
                double g = 0;
                if (gated (rel, g) > 0) m.loudness = (float) (-0.691 + 10.0 * std::log10 (g));
            }
            // dynamic range: short-term (3 s) loudness of the active parts, 95th minus 10th percentile
            std::vector<float> st;
            for (int i = 0; i + 30 <= nChunks; i += 5)
            {
                double s = 0; for (int k = i; k < i + 30; ++k) s += chunkK[(size_t) k];
                const float lu = (float) (-0.691 + 10.0 * std::log10 (s / 30.0 + 1.0e-20));
                if (lu > m.loudness - 20.0f) st.push_back (lu);
            }
            if (st.size() > 3)
            {
                std::sort (st.begin(), st.end());
                m.dynamicRange = st[(size_t) (st.size() * 95 / 100)] - st[(size_t) (st.size() * 10 / 100)];
            }
            // stereo
            m.correlation = (sLL > 1.0e-12 && sRR > 1.0e-12) ? (float) (sLR / std::sqrt (sLL * sRR)) : 1.0f;
            m.width = db (sSide) - db (sMid);
            // spectrum shares
            double tot = 0; for (auto v : bandPow) tot += v;
            for (int b = 0; b < numBands; ++b) m.bands[b] = tot > 0 ? db (bandPow[(size_t) b] / tot) : -150.0f;
            // transients: 10 ms envelope, a hit = a jump of 6 dB or more over the 30 ms before it
            std::vector<float> rises;
            // levels below the floor count as the floor, so a note starting out of silence isn't a 150 dB "hit"
            const float floorDb = m.rmsDb - 30.0f;
            auto e = [&] (size_t i) { return juce::jmax (env[i], floorDb); };
            for (size_t i = 4; i < env.size(); ++i)
            {
                const float before = juce::jmin (e (i - 1), e (i - 2), e (i - 3));
                const float earlier = juce::jmin (e (i - 2), e (i - 3), e (i - 4));
                if (e (i) > floorDb + 6.0f && e (i) - before > 6.0f && e (i - 1) - earlier <= 6.0f)
                    rises.push_back (juce::jmin (40.0f, e (i) - before));
            }
            if (! rises.empty())
            {
                std::sort (rises.begin(), rises.end());
                m.transientDb = rises[rises.size() / 2];
                m.onsetsPerSecond = (float) rises.size() / juce::jmax (0.1f, (float) act.size() * 0.1f);
            }
            return m;
        }

        float bandPowRatio (int b) const { double t = 0; for (auto v : bandPow) t += v; return t > 0 ? (float) (bandPow[(size_t) b] / t) : 0.0f; }

    private:
        static constexpr int fftOrder = 11, fftSize = 1 << fftOrder;
        double sr;
        juce::dsp::FFT fft;
        std::vector<float> window, fftIn;
        int fftFill = 0;
        int binLo[numBands] {}, binHi[numBands] {};
        std::array<double, numBands> bandPow {};
        Biquad shelf[2], hp[2];
        int chunkLen = 4410, cCount = 0, envLen = 441, eCount = 0;
        double cK = 0, cRaw = 0, eSum = 0, peak = 0;
        double sLR = 0, sLL = 0, sRR = 0, sMid = 0, sSide = 0;
        std::vector<double> chunkK, chunkRaw;
        std::vector<float> env;

        void spectrumFrame()
        {
            for (int i = 0; i < fftSize; ++i) fftIn[(size_t) i] *= window[(size_t) i];
            std::fill (fftIn.begin() + fftSize, fftIn.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (fftIn.data(), true);
            for (int b = 0; b < numBands; ++b)
                for (int k = binLo[b]; k < binHi[b]; ++k) bandPow[(size_t) b] += (double) fftIn[(size_t) k] * fftIn[(size_t) k];
            fftFill = 0;
        }
    };

    // true peak of a finished buffer: 4x oversampled with a windowed-sinc interpolator
    float truePeakDb (const juce::AudioBuffer<float>& b)
    {
        constexpr int taps = 16, os = 4;
        float coeffs[os][taps];
        for (int p = 0; p < os; ++p)
            for (int k = 0; k < taps; ++k)
            {
                const double x = (k - taps / 2 + 1) - (double) p / os;
                const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                const double w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / (taps / 2));
                coeffs[p][k] = (float) (sinc * w);
            }
        float peak = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            const float* d = b.getReadPointer (c);
            const int n = b.getNumSamples();
            for (int i = taps; i < n - taps; ++i)
            {
                if (std::abs (d[i]) < peak * 0.7f && std::abs (d[i + 1]) < peak * 0.7f) continue;   // nowhere near the peak
                for (int p = 0; p < os; ++p)
                {
                    float s = 0;
                    for (int k = 0; k < taps; ++k) s += coeffs[p][k] * d[i - taps / 2 + 1 + k];
                    peak = juce::jmax (peak, std::abs (s));
                }
            }
        }
        return 20.0f * std::log10 (peak + 1.0e-9f);
    }

    juce::String effectIdentity (const FxSlot& f)
    {
        return f.type == "plugin" ? "plugin:" + f.plugin.name : f.type;
    }
}

// -----------------------------------------------------------------------------
bool analyse (AudioEngine& engine, Project& project, SessionAnalysis& out, const std::function<bool (double)>& progress, juce::String& error)
{
    if (engine.isRecording()) { error = "Sugar can't listen while RENASOUND is recording."; return false; }
    const double sr = engine.getSampleRate();
    out = {};
    out.sampleRate = sr;
    out.when = juce::Time::getCurrentTime();

    // the session's layout, copied under the lock
    {
        const juce::ScopedLock sl (project.lock);
        out.projectName = project.file.getFileNameWithoutExtension();
        out.bpm = project.bpm;
        out.masterVolume = project.masterVolume;
        for (auto& f : project.masterFx) out.masterEffects.add (effectIdentity (*f) + (f->bypassed ? " (bypassed)" : ""));
        for (auto& tp : project.tracks)
        {
            auto& t = *tp;
            TrackAnalysis a;
            a.id = t.id; a.name = t.name;
            a.isSubmix = t.isSubmix; a.isInstrument = t.type == Track::Type::Instrument;
            if (t.instrument != nullptr) a.instrumentType = effectIdentity (*t.instrument);
            else if (t.synth != nullptr) a.instrumentType = "builtin:renasynth";
            for (auto& f : t.fx) { a.effects.add (effectIdentity (*f) + (f->bypassed ? " (bypassed)" : "")); a.effectUids.add (f->uid); }
            a.volume = t.volume; a.pan = t.pan; a.mute = t.mute; a.solo = t.solo;
            a.submixId = t.submixId;
            if (auto s = project.submixOf (t)) a.submixVolume = s->volume;
            for (auto& lane : t.automation)
            {
                if (lane.points.empty()) continue;
                if (lane.kind == AutomationLane::Kind::Volume) a.volumeAutomated = true;
                else if (lane.kind == AutomationLane::Kind::Pan) a.panAutomated = true;
                else a.automatedParams.add (lane.getId());
            }
            a.numClips = (int) t.clips.size();
            // clip names are good hints ("Conga Slap 2.wav", "Lead vox take 3")
            for (auto& c : t.clips)
            {
                auto hint = c->name.isNotEmpty() ? c->name : (c->audio != nullptr ? c->audio->file.getFileNameWithoutExtension() : juce::String());
                if (hint.isNotEmpty() && ! a.roleReasons.contains ("clip:" + hint) && a.roleReasons.size() < 3) a.roleReasons.add ("clip:" + hint);
            }
            out.tracks.push_back (std::move (a));
        }
    }

    // one render measures everything
    std::unordered_map<int, std::unique_ptr<Meter>> meters;
    engine.analysisTap = [&meters, sr] (const Track& t, const juce::AudioBuffer<float>& b, int n, bool)
    {
        auto& m = meters[t.id];
        if (m == nullptr) m = std::make_unique<Meter> (sr);
        m->push (b.getReadPointer (0), b.getReadPointer (juce::jmin (1, b.getNumChannels() - 1)), n);
    };
    engine.analysing = true;
    juce::AudioBuffer<float> mix;
    const bool ok = engine.renderMix (mix, 0, true, progress, error);
    engine.analysisTap = nullptr;
    engine.analysing = false;
    if (! ok) return false;

    out.lengthSeconds = mix.getNumSamples() / sr;
    {
        Meter m (sr);
        for (int i = 0; i < mix.getNumSamples(); i += 4096)
        {
            const int n = juce::jmin (4096, mix.getNumSamples() - i);
            m.push (mix.getReadPointer (0) + i, mix.getReadPointer (1) + i, n);
        }
        out.master = m.finish();
        out.master.truePeakDb = truePeakDb (mix);
    }
    for (auto& a : out.tracks)
    {
        if (auto it = meters.find (a.id); it != meters.end()) a.pre = it->second->finish();
        a.postLoudness = a.pre.loudness > -100.0f ? a.pre.loudness + 20.0f * std::log10 (juce::jmax (1.0e-4f, a.volume * a.submixVolume)) : -150.0f;
    }
    identifyRoles (out);
    return true;
}

// -----------------------------------------------------------------------------
//  Who's who: names first, then instruments and effects, then the sound itself
// -----------------------------------------------------------------------------
void identifyRoles (SessionAnalysis& s)
{
    auto has = [] (const juce::String& text, std::initializer_list<const char*> words)
    {
        for (auto* w : words)
        {
            const juce::String word (w);
            // whole word, or the start of one ("vocals", "kicks")
            for (int i = text.indexOf (word); i >= 0; i = text.indexOf (i + 1, word))
            {
                const bool startOk = i == 0 || ! juce::CharacterFunctions::isLetter (text[i - 1]);
                if (startOk) return true;
            }
        }
        return false;
    };

    for (auto& t : s.tracks)
    {
        auto& reasons = t.roleReasons;
        juce::String clipHints;
        for (auto& r : reasons) if (r.startsWith ("clip:")) clipHints << " " << r.substring (5);
        reasons.clear();
        if (t.isSubmix) { t.role = Role::Unknown; t.roleConfidence = 0; reasons.add ("submix: balanced through its tracks"); continue; }
        if (t.pre.active < 0.005f) { t.role = Role::Unknown; t.roleConfidence = 0; reasons.add ("silent in this song"); continue; }

        const auto name = (t.name + " " + clipHints).toLowerCase();
        const auto fx = t.effects.joinIntoString (" ").toLowerCase();
        const auto inst = t.instrumentType.toLowerCase();
        Role r = Role::Unknown; float conf = 0;
        auto set = [&] (Role role, float c, const juce::String& why) { if (c > conf) { r = role; conf = c; reasons.add (why); } };

        // ---- names ----
        if (has (name, { "bgv", "backing", "back vox", "harmony", "harm", "coro", "choir", "double", "dbl", "adlib", "ad-lib", "ad lib", "ooh", "aah" }))
            set (Role::BackingVocal, 0.85f, "name says backing vocal");
        else if (has (name, { "lead vox", "lead vocal", "main vox", "voz principal", "vox", "vocal", "voc", "voz", "voice", "rap", "verse", "hook", "sing" }))
            set (Role::LeadVocal, 0.8f, "name says vocal");
        if (has (name, { "kick", "bombo", "kik", "bd " })) set (Role::Kick, 0.9f, "name says kick");
        if (has (name, { "snare", "caja", "clap", "rim", "sd " })) set (Role::Snare, 0.9f, "name says snare / clap");
        if (has (name, { "hat", "hh", "hihat", "hi-hat", "shaker", "tamb", "ride", "cymbal", "crash", "maraca" })) set (Role::HiHat, 0.85f, "name says hats / shaker");
        if (has (name, { "perc", "conga", "bongo", "timbal", "guiro", "güiro", "cowbell", "clave", "tom", "hands", "found", "thud", "slap", "knock" }))
            set (Role::Percussion, 0.8f, "name says percussion");
        if (has (name, { "drum", "beat", "bateria", "batería", "kit", "loop", "dembow", "reggaeton" })) set (Role::Drums, 0.75f, "name says drums");
        if (has (name, { "bass", "bajo", "808", "sub" })) set (Role::Bass, 0.9f, "name says bass");
        if (has (name, { "guitar", "guitarra", "gtr", "piano", "keys", "rhodes", "organ", "pad", "synth", "string", "chord", "uke", "ukulele", "ukilele",
                         "cuatro", "tres", "acorde", "ribbon", "arp", "pluck", "marimba", "bell" }))
            set (Role::Harmonic, 0.75f, "name says chords / keys / guitar");
        if (has (name, { "trumpet", "trompeta", "sax", "trombone", "brass", "horn", "flute", "flauta", "lead", "solo", "melody", "melodia", "violin", "accordion", "acordeon" })
            && r != Role::LeadVocal && r != Role::BackingVocal)
            set (Role::Lead, 0.7f, "name says lead instrument");
        if (has (name, { "fx", "sfx", "riser", "impact", "sweep", "noise", "throw", "reverse" })) set (Role::Fx, 0.8f, "name says effects");

        // ---- instruments ----
        if (inst == "builtin:drums" && conf < 0.75f) set (Role::Drums, 0.7f, "a drum machine");
        if ((inst.contains ("trumpet") || inst.contains ("sax") || inst.contains ("trombone")) && conf < 0.7f) set (Role::Lead, 0.75f, "a horn instrument");

        // ---- the sound ----
        const auto& m = t.pre;
        const float low = 10.0f * std::log10 (std::pow (10.0f, m.bands[0] / 10.0f) + std::pow (10.0f, m.bands[1] / 10.0f) + 1.0e-12f);
        const float vocalBand = 10.0f * std::log10 (std::pow (10.0f, m.bands[3] / 10.0f) + std::pow (10.0f, m.bands[4] / 10.0f)
                                                   + std::pow (10.0f, m.bands[5] / 10.0f) + std::pow (10.0f, m.bands[6] / 10.0f) + 1.0e-12f);
        const bool vocalChain = fx.contains ("autotune") || fx.contains ("deesser") || fx.contains ("vocal");
        // a voice: syllables (several onsets a second), dynamic, little sub, real presence between 2 and 8 kHz
        const float presence = juce::jmax (m.bands[5], m.bands[6], m.bands[7]);
        const bool voiceLike = m.onsetsPerSecond >= 2.5f && m.crestDb >= 13.0f && m.bands[0] < -8.0f && presence > -26.0f && low < -2.5f;
        const bool recordedTake = clipHints.containsIgnoreCase ("take ");
        const bool throwChain = (fx.contains ("delay") || fx.contains ("dubdelay")) && ! fx.contains ("eq");

        if (r == Role::Drums && low > -2.0f && m.transientDb > 8.0f) { r = Role::Kick; reasons.add ("drums that are nearly all low end: the kick"); }
        if (r == Role::Drums && low < -12.0f && m.bands[7] > -12.0f) { r = Role::HiHat; reasons.add ("drums that are nearly all highs: hats"); }

        if (conf < 0.6f)
        {
            if (low > -2.0f)
            {
                if (m.transientDb > 9.0f && m.onsetsPerSecond > 0.8f) set (Role::Kick, 0.55f, "low end that hits like a kick");
                else set (Role::Bass, 0.55f, "steady low end like a bass");
            }
            else if (vocalChain && (voiceLike || vocalBand > -6.0f)) set (Role::LeadVocal, 0.65f, "vocal effects (auto-tune / de-esser) on a voice-like sound");
            else if (voiceLike) set (Role::LeadVocal, recordedTake ? 0.6f : 0.5f, juce::String ("sounds like a voice (syllables, presence, no sub)") + (recordedTake ? ", recorded as a take" : ""));
            else if (m.transientDb > 12.0f && m.onsetsPerSecond > 1.0f) set (Role::Percussion, 0.5f, "short sharp hits");
            else set (Role::Harmonic, 0.3f, "sustained musical sound");
        }
        if ((r == Role::LeadVocal || r == Role::BackingVocal) && throwChain && m.active < 0.3f)
        {
            r = Role::Fx; conf = juce::jmax (conf, 0.6f); reasons.add ("short vocal phrases through delays: vocal throws");
        }
        t.role = r; t.roleConfidence = conf;
    }

    // ---- one lead vocal: the most present vocal; other vocals back it up ----
    TrackAnalysis* lead = nullptr; float bestScore = -1.0e9f;
    for (auto& t : s.tracks)
    {
        if (t.role != Role::LeadVocal || t.mute) continue;
        float score = t.postLoudness + 10.0f * std::log10 (juce::jmax (0.01f, t.pre.active)) + (t.name.toLowerCase().contains ("lead") ? 6.0f : 0.0f)
                      + (t.pre.width < -12.0f ? 2.0f : 0.0f);   // a lead is usually one mono voice
        if (std::abs (t.pan) > 0.3f) score -= 6.0f;   // the lead sits in the middle
        if (score > bestScore) { bestScore = score; lead = &t; }
    }
    for (auto& t : s.tracks)
        if (t.role == Role::LeadVocal && &t != lead)
        {
            t.role = Role::BackingVocal;
            t.roleReasons.add (lead != nullptr ? "another vocal is more present: " + lead->name : juce::String ("muted vocal"));
        }
    if (lead != nullptr) lead->roleReasons.add ("the most present vocal: the lead");
}

// -----------------------------------------------------------------------------
//  JSON ("sugar.analysis/1")
// -----------------------------------------------------------------------------
namespace
{
    juce::var r1 (float v) { return std::isfinite (v) ? juce::var (std::round (v * 10.0f) / 10.0f) : juce::var(); }
    juce::var r3 (float v) { return std::isfinite (v) ? juce::var (std::round (v * 1000.0f) / 1000.0f) : juce::var(); }

    juce::var measureVar (const Measure& m, bool withTruePeak)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("loudnessLufs", r1 (m.loudness));
        o->setProperty ("peakDb", r1 (m.peakDb));
        if (withTruePeak) o->setProperty ("truePeakDb", r1 (m.truePeakDb));
        o->setProperty ("rmsDb", r1 (m.rmsDb));
        o->setProperty ("crestDb", r1 (m.crestDb));
        o->setProperty ("dynamicRangeLu", r1 (m.dynamicRange));
        o->setProperty ("active", r3 (m.active));
        o->setProperty ("correlation", r3 (m.correlation));
        o->setProperty ("sideToMidDb", r1 (m.width));
        o->setProperty ("transientDb", r1 (m.transientDb));
        o->setProperty ("onsetsPerSecond", r1 (m.onsetsPerSecond));
        auto* bands = new juce::DynamicObject();
        for (int b = 0; b < numBands; ++b) bands->setProperty (bandName (b), r1 (m.bands[b]));
        o->setProperty ("bandsDb", juce::var (bands));
        return juce::var (o);
    }
}

juce::var SessionAnalysis::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "sugar.analysis/1");
    root->setProperty ("project", projectName);
    root->setProperty ("bpm", bpm);
    root->setProperty ("lengthSeconds", std::round (lengthSeconds * 10.0) / 10.0);
    root->setProperty ("sampleRate", sampleRate);
    juce::Array<juce::var> bandsInfo;
    for (int b = 0; b < numBands; ++b)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", bandName (b)); o->setProperty ("fromHz", bandEdges[b]); o->setProperty ("toHz", bandEdges[b + 1]);
        bandsInfo.add (juce::var (o));
    }
    root->setProperty ("bands", bandsInfo);

    auto* master = new juce::DynamicObject();
    master->setProperty ("volume", r3 (masterVolume));
    master->setProperty ("effects", juce::var (masterEffects));
    master->setProperty ("output", measureVar (this->master, true));
    root->setProperty ("master", juce::var (master));

    juce::Array<juce::var> list;
    for (auto& t : tracks)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", t.id);
        o->setProperty ("name", t.name);
        o->setProperty ("kind", t.isSubmix ? "submix" : t.isInstrument ? "instrument" : "audio");
        if (t.instrumentType.isNotEmpty()) o->setProperty ("instrument", t.instrumentType);
        o->setProperty ("effects", juce::var (t.effects));
        juce::Array<juce::var> uids; for (int u : t.effectUids) uids.add (u);
        o->setProperty ("effectUids", uids);
        o->setProperty ("volume", r3 (t.volume));
        o->setProperty ("volumeDb", r1 (20.0f * std::log10 (juce::jmax (1.0e-5f, t.volume))));
        o->setProperty ("pan", r3 (t.pan));
        o->setProperty ("mute", t.mute);
        o->setProperty ("solo", t.solo);
        o->setProperty ("submixId", t.submixId);
        auto* autoObj = new juce::DynamicObject();
        autoObj->setProperty ("volume", t.volumeAutomated);
        autoObj->setProperty ("pan", t.panAutomated);
        autoObj->setProperty ("other", juce::var (t.automatedParams));
        o->setProperty ("automation", juce::var (autoObj));
        o->setProperty ("clips", t.numClips);
        o->setProperty ("preFader", measureVar (t.pre, false));
        o->setProperty ("postFaderLoudnessLufs", r1 (t.postLoudness));
        auto* id = new juce::DynamicObject();
        id->setProperty ("role", roleId (t.role));
        id->setProperty ("confidence", r3 (t.roleConfidence));
        id->setProperty ("reasons", juce::var (t.roleReasons));
        o->setProperty ("identification", juce::var (id));
        list.add (juce::var (o));
    }
    root->setProperty ("tracks", list);
    return juce::var (root);
}

}
