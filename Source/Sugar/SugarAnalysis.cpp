#include "SugarAnalysis.h"
#include "../AudioEngine.h"
#include "SugarSandbox.h"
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
struct FrameStore
{
    double frameSeconds = 0;
    struct Track { std::vector<std::array<float, numBands>> band; std::vector<float> gain; };
    std::map<int, Track> tracks;
};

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

    template <typename T> float percentile (std::vector<T> v, int pct)
    {
        if (v.empty()) return -150.0f;
        const size_t k = juce::jlimit<size_t> (0, v.size() - 1, v.size() * (size_t) pct / 100);
        std::nth_element (v.begin(), v.begin() + (long) k, v.end());
        return (float) v[k];
    }

    constexpr int numSixths = 60;   // sixth-octaves from 20 Hz
    inline float sixthLo (int k) { return 20.0f * std::pow (2.0f, k / 6.0f); }

    struct FrameRec { std::array<float, numBands> band; float total = 0, sib = -150, hf = -150, flat = 0; };

    class Meter
    {
    public:
        explicit Meter (double sampleRate) : sr (sampleRate), fft (fftOrder)
        {
            for (int c = 0; c < 2; ++c) kWeighting (sr, shelf[c], hp[c]);
            chunkLen = juce::jmax (1, (int) std::round (sr * 0.1));
            envLen = juce::jmax (1, (int) std::round (sr * 0.01));
            window.resize (fftSize);
            double w2 = 0;
            for (int i = 0; i < fftSize; ++i)
            {
                window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (fftSize - 1));
                w2 += (double) window[(size_t) i] * window[(size_t) i];
            }
            powScale = 2.0 / ((double) fftSize * w2);   // |X|^2 -> mean-square power of the signal in that bin
            midBuf.assign (fftSize, 0.0f); sideBuf.assign (fftSize, 0.0f); work.assign (fftSize * 2, 0.0f);
            ltBin.assign (fftSize / 2 + 1, 0.0); ltSib.assign (fftSize / 2 + 1, 0.0);
            auto bin = [this] (double hz) { return juce::jlimit (1, fftSize / 2, (int) std::floor (hz * fftSize / sr)); };
            for (int b = 0; b < numBands; ++b) { binLo[b] = bin (bandEdges[b]); binHi[b] = juce::jmax (binLo[b], bin (bandEdges[b + 1])); }
            for (int k = 0; k < numSixths; ++k) { sixLo[k] = bin (sixthLo (k)); sixHi[k] = bin (sixthLo (k + 1)); }
            sibLo = bin (5000); sibHi = bin (10000); vLo = bin (300); vHi = bin (4000); flatLo = bin (100); flatHi = bin (10000);
        }

        void setGain (float vol, float pan)
        {
            const float gl = vol * juce::jmin (1.0f, 1.0f - pan), gr = vol * juce::jmin (1.0f, 1.0f + pan);
            gainPow = 0.5f * (gl * gl + gr * gr);
        }

        void push (const float* l, const float* r, int n)
        {
            juce::ScopedNoDenormals noDenormals;   // filters ringing down to nothing after a part stops are very slow otherwise
            for (int i = 0; i < n; ++i)
            {
                const double L = l[i], R = r[i];
                peak = juce::jmax (peak, std::abs (L), std::abs (R));
                sumL += L; sumR += R; ++count;
                const double kl = hp[0].process (shelf[0].process (L)), kr = hp[1].process (shelf[1].process (R));
                cK += kl * kl + kr * kr;
                cRaw += 0.5 * (L * L + R * R);
                sLR += L * R; sLL += L * L; sRR += R * R;
                const double m = 0.5 * (L + R), s = 0.5 * (L - R);
                sMid += m * m; sSide += s * s;
                eSum += m * m;
                if (++eCount == envLen) { env.push_back (db (eSum / envLen)); eSum = 0; eCount = 0; }
                midBuf[(size_t) fill] = (float) m; sideBuf[(size_t) fill] = (float) s;
                if (++fill == fftSize) frame();
                if (++cCount == chunkLen) { chunkK.push_back (cK / chunkLen); chunkRaw.push_back (cRaw / chunkLen); cK = cRaw = 0; cCount = 0; }
            }
        }

        double frameSeconds() const { return hop / sr; }
        const std::vector<FrameRec>& getFrames() const { return frames; }
        const std::vector<float>& getGains() const { return gains; }

        Measure finish (double phraseSeconds) const;

    private:
        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hop = fftSize / 2;
        double sr, powScale = 1;
        juce::dsp::FFT fft;
        std::vector<float> window, midBuf, sideBuf, work;
        int fill = 0;
        int binLo[numBands] {}, binHi[numBands] {}, sixLo[numSixths] {}, sixHi[numSixths] {};
        int sibLo = 0, sibHi = 0, vLo = 0, vHi = 0, flatLo = 0, flatHi = 0;
        std::array<double, numBands> bandPow {}, sidePow {};
        std::vector<double> ltBin, ltSib;
        std::array<int, numSixths> persist {};
        int persistFrames = 0;
        Biquad shelf[2], hp[2];
        int chunkLen = 4410, cCount = 0, envLen = 441, eCount = 0;
        double cK = 0, cRaw = 0, eSum = 0, peak = 0, sumL = 0, sumR = 0;
        juce::int64 count = 0;
        double sLR = 0, sLL = 0, sRR = 0, sMid = 0, sSide = 0;
        float gainPow = 1;
        std::vector<double> chunkK, chunkRaw;
        std::vector<float> env, gains;
        std::vector<FrameRec> frames;

        void transform (const std::vector<float>& src)
        {
            for (int i = 0; i < fftSize; ++i) work[(size_t) i] = src[(size_t) i] * window[(size_t) i];
            std::fill (work.begin() + fftSize, work.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (work.data(), true);
            for (int k = 0; k <= fftSize / 2; ++k) work[(size_t) k] = (float) (powScale * (double) work[(size_t) k] * work[(size_t) k]);
        }

        void slide()
        {
            std::copy (midBuf.begin() + hop, midBuf.end(), midBuf.begin());
            std::copy (sideBuf.begin() + hop, sideBuf.end(), sideBuf.begin());
            fill = fftSize - hop;
        }

        void frame()
        {
            FrameRec fr;
            double em = 0, es = 0;
            for (int i = 0; i < fftSize; ++i) { em += (double) midBuf[(size_t) i] * midBuf[(size_t) i]; es += (double) sideBuf[(size_t) i] * sideBuf[(size_t) i]; }
            if (em + es < 1.0e-12 * fftSize)   // digital silence (most of a stem): nothing to look at
            {
                fr.band.fill (0.0f);
                frames.push_back (fr); gains.push_back (gainPow);
                slide();
                return;
            }
            // the side first (only its long-term bands are kept); a mono part has none
            if (es > 1.0e-9 * em)
            {
                transform (sideBuf);
                for (int b = 0; b < numBands; ++b) { double s = 0; for (int k = binLo[b]; k < binHi[b]; ++k) s += work[(size_t) k]; sidePow[(size_t) b] += s; }
            }
            transform (midBuf);
            const auto* p = work.data();
            for (int b = 0; b < numBands; ++b)
            {
                double s = 0; for (int k = binLo[b]; k < binHi[b]; ++k) s += p[k];
                fr.band[(size_t) b] = (float) s; bandPow[(size_t) b] += s; fr.total += (float) s;
            }
            for (int k = 0; k <= fftSize / 2; ++k) ltBin[(size_t) k] += p[k];
            double s = 0, v = 0;
            for (int k = sibLo; k < sibHi; ++k) s += p[k];
            for (int k = vLo; k < vHi; ++k) v += p[k];
            fr.hf = db (s); fr.sib = db (s) - db (v);
            if (fr.total > 1.0e-7f)
            {
                if (fr.sib > -3.0f) for (int k = juce::jmax (1, (int) (4000.0 * fftSize / sr)); k < sibHi + (sibHi - sibLo) / 4 && k <= fftSize / 2; ++k) ltSib[(size_t) k] += p[k];
                // spectral flatness over 100 Hz..10 kHz: noise is flat (towards 1), notes are peaky (towards 0)
                double lg = 0, ar = 0; int nb = 0;
                for (int k = flatLo; k < flatHi; k += 4) { lg += std::log (p[k] + 1.0e-20); ar += p[k]; ++nb; }
                if (nb > 0 && ar > 0) fr.flat = (float) (std::exp (lg / nb) / (ar / nb));
                // which sixth-octaves stick out of their neighbourhood in this frame (resonances persist, notes move);
                // every other frame is plenty
                if ((frames.size() & 1) == 0)
                {
                float six[numSixths];
                for (int k = 0; k < numSixths; ++k) { double q = 0; for (int j = sixLo[k]; j < juce::jmax (sixLo[k] + 1, sixHi[k]); ++j) q += p[j]; six[k] = db (q / juce::jmax (1, sixHi[k] - sixLo[k])); }
                for (int k = 4; k < numSixths - 4; ++k)
                {
                    float nb8[8]; int c = 0;
                    for (int j = k - 4; j <= k + 4; ++j) if (j != k) nb8[c++] = six[j];
                    std::nth_element (nb8, nb8 + 4, nb8 + 8);
                    if (six[k] - nb8[4] >= 4.0f) ++persist[(size_t) k];
                }
                ++persistFrames;
                }
            }
            frames.push_back (fr);
            gains.push_back (gainPow);
            slide();   // by half a window
        }
    };

    Measure Meter::finish (double phraseSeconds) const
    {
        Measure m;
        m.peakDb = db (peak * peak);
        if (count > 0) m.dcOffsetDb = db (juce::jmax (std::abs (sumL), std::abs (sumR)) / (double) count * juce::jmax (std::abs (sumL), std::abs (sumR)) / (double) count);
        const int nChunks = (int) chunkK.size();
        if (nChunks == 0) return m;
        // activity: 100 ms chunks above -60 dBFS
        std::vector<int> act;
        std::vector<char> isActive ((size_t) nChunks, 0);
        double rawActive = 0;
        for (int i = 0; i < nChunks; ++i) if (db (chunkRaw[(size_t) i]) > -60.0f) { act.push_back (i); rawActive += chunkRaw[(size_t) i]; isActive[(size_t) i] = 1; }
        m.active = (float) act.size() / (float) nChunks;
        double kTotal = 0; for (auto v : chunkK) kTotal += v;
        m.kEnergy = kTotal / nChunks;
        // sections (phrases): plain mean K-weighted level of each phrase
        if (phraseSeconds > 0.5)
        {
            const int per = juce::jmax (1, (int) std::round (phraseSeconds / 0.1));
            for (int i = 0; i < nChunks; i += per)
            {
                double sum = 0; int n = 0;
                for (int k = i; k < juce::jmin (nChunks, i + per); ++k) { sum += chunkK[(size_t) k]; ++n; }
                const float lu = (float) (-0.691 + 10.0 * std::log10 (sum / juce::jmax (1, n) + 1.0e-20));
                m.sections.push_back (lu < -70.0f ? -150.0f : lu);
            }
        }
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
        // short-term (3 s) loudness: the loudest window, and the loudness range (EBU-style: -70 absolute and
        // -20 LU relative gates, 10th to 95th percentile)
        {
            // a part that only plays now and then would read its own entrances and exits as "range":
            // only windows that sound all the way through count (for a whole mix that's nearly all of them)
            std::vector<float> st, all;
            std::vector<int> activeRun ((size_t) nChunks + 1, 0);
            for (int i = 0; i < nChunks; ++i) activeRun[(size_t) i + 1] = activeRun[(size_t) i] + (isActive[(size_t) i] ? 1 : 0);
            for (int i = 0; i + 30 <= nChunks; i += 1)
            {
                double s = 0; for (int k = i; k < i + 30; ++k) s += chunkK[(size_t) k];
                const float lu = (float) (-0.691 + 10.0 * std::log10 (s / 30.0 + 1.0e-20));
                m.shortTermMax = juce::jmax (m.shortTermMax, lu);
                if (activeRun[(size_t) i + 30] - activeRun[(size_t) i] >= 27) all.push_back (lu);
            }
            if (all.size() >= 10)
            {
                double sum = 0; int n = 0;
                for (auto lu : all) if (lu > -70.0f) { sum += std::pow (10.0, lu / 10.0); ++n; }
                if (n > 0)
                {
                    const float rel = (float) (10.0 * std::log10 (sum / n)) - 20.0f;
                    for (auto lu : all) if (lu > -70.0f && lu > rel) st.push_back (lu);
                }
            }
            if (st.size() > 3) m.dynamicRange = m.loudnessRange = percentile (st, 95) - percentile (st, 10);
        }
        // stereo
        m.correlation = (sLL > 1.0e-12 && sRR > 1.0e-12) ? (float) (sLR / std::sqrt (sLL * sRR)) : 1.0f;
        m.width = db (sSide) - db (sMid);
        // spectrum shares and what folding to mono costs per band
        double tot = 0; for (auto v : bandPow) tot += v;
        for (int b = 0; b < numBands; ++b)
        {
            m.bands[b] = tot > 0 ? db (bandPow[(size_t) b] / tot) : -150.0f;
            m.monoLossDb[b] = bandPow[(size_t) b] + sidePow[(size_t) b] > 1.0e-12 ? db (bandPow[(size_t) b] / (bandPow[(size_t) b] + sidePow[(size_t) b])) : 0.0f;
        }
        m.monoLossTotalDb = db (sMid / juce::jmax (1.0e-20, sMid + sSide));
        // levels of the active parts (10 ms)
        {
            std::vector<float> lv;
            for (size_t i = 0; i < env.size(); ++i)
                if (const size_t c = i / 10; c < isActive.size() && isActive[c] && env[i] > -100.0f) lv.push_back (env[i]);   // gaps of digital silence aren't levels
            m.levelP10 = percentile (lv, 10); m.levelP50 = percentile (lv, 50); m.levelP90 = percentile (lv, 90); m.levelP99 = percentile (lv, 99);
        }
        // transients: 10 ms envelope, a hit = a jump of 6 dB or more over the 30 ms before it
        {
            std::vector<float> rises;
            const float floorDb = m.rmsDb - 30.0f;   // below this counts as the floor: no 150 dB "hits" out of silence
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
        }
        // frames that matter: within 40 dB of the loudest
        float maxTotal = 0; for (auto& f : frames) maxTotal = juce::jmax (maxTotal, f.total);
        const float gate = juce::jmax (1.0e-7f, maxTotal * 1.0e-4f);
        {
            std::vector<float> sib, hf;
            std::vector<float> bandLv[numBands];
            for (auto& f : frames)
                if (f.total > gate)
                {
                    sib.push_back (f.sib); hf.push_back (f.hf);
                    for (int b = 0; b < numBands; ++b) bandLv[b].push_back (db (f.band[(size_t) b]));
                }
            if (sib.size() > 10)
            {
                m.sibilanceDb = percentile (sib, 95); m.sibilanceMedianDb = percentile (sib, 50);
                m.sibilantBandP50 = percentile (hf, 50); m.sibilantBandP90 = percentile (hf, 90);
            }
            for (int b = 0; b < numBands; ++b) { m.bandP50[b] = percentile (bandLv[b], 50); m.bandP90[b] = percentile (bandLv[b], 90); }
        }
        auto binHz = [this] (double k) { return (float) (k * sr / fftSize); };
        // sibilant peak
        {
            int best = -1; double bv = 0;
            for (size_t k = 1; k < ltSib.size(); ++k) if (ltSib[k] > bv) { bv = ltSib[k]; best = (int) k; }
            if (best > 0) m.sibilantHz = binHz (best);
        }
        // where the energy lives
        {
            const int k20 = juce::jmax (1, (int) (20.0 * fftSize / sr));
            double total = 0; for (size_t k = (size_t) k20; k < ltBin.size(); ++k) total += ltBin[k];
            double run = 0; bool lowSet = false;
            for (size_t k = (size_t) k20; k < ltBin.size() && total > 0; ++k)
            {
                run += ltBin[k];
                if (! lowSet && run >= 0.01 * total) { m.lowEdgeHz = binHz ((double) k); lowSet = true; }
                if (run >= 0.99 * total) { m.highEdgeHz = binHz ((double) k); break; }
            }
            const int a = juce::jmax (1, (int) (30.0 * fftSize / sr)), z = (int) (200.0 * fftSize / sr);
            int best = -1; double bv = 0;
            for (int k = a; k <= z && k + 1 < (int) ltBin.size(); ++k) if (ltBin[(size_t) k] > bv) { bv = ltBin[(size_t) k]; best = k; }
            if (best > a && total > 0 && bv > 1.0e-4 * total / 200.0)
            {
                const double y0 = std::log (ltBin[(size_t) best - 1] + 1e-30), y1 = std::log (ltBin[(size_t) best] + 1e-30), y2 = std::log (ltBin[(size_t) best + 1] + 1e-30);
                const double den = y0 - 2 * y1 + y2;
                const double off = std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / den) : 0.0;
                m.lowPeakHz = binHz (best + off);
            }
        }
        // resonances: long-term sixth-octaves that stand 5 dB or more over their neighbourhood and stay there
        if (persistFrames > 20)
        {
            float six[numSixths];
            for (int k = 0; k < numSixths; ++k) { double q = 0; for (int j = sixLo[k]; j < juce::jmax (sixLo[k] + 1, sixHi[k]); ++j) q += ltBin[(size_t) j]; six[k] = db (q / juce::jmax (1, sixHi[k] - sixLo[k])); }
            std::vector<Resonance> found;
            for (int k = 4; k < numSixths - 4; ++k)
            {
                const float hz = sixthLo (k) * std::pow (2.0f, 1.0f / 12.0f);
                if (hz < 150.0f || hz > 10000.0f || sixHi[k] - sixLo[k] < 1) continue;
                float nb8[8]; int c = 0;
                for (int j = k - 4; j <= k + 4; ++j) if (j != k) nb8[c++] = six[j];
                std::nth_element (nb8, nb8 + 4, nb8 + 8);
                const float excess = six[k] - nb8[4];
                const float pers = (float) persist[(size_t) k] / (float) persistFrames;
                if (excess >= 5.0f && six[k] >= six[k - 1] && six[k] >= six[k + 1] && pers >= 0.4f)
                {
                    // the exact peak inside the sixth-octave
                    int best = sixLo[k]; double bv = 0;
                    for (int j = sixLo[k]; j < sixHi[k]; ++j) if (ltBin[(size_t) j] > bv) { bv = ltBin[(size_t) j]; best = j; }
                    found.push_back ({ binHz (best), excess, pers });
                }
            }
            std::sort (found.begin(), found.end(), [] (auto& x, auto& y) { return x.excessDb > y.excessDb; });
            if (found.size() > 3) found.resize (3);
            m.resonances = found;
        }
        // noise floor: steady (within 3 dB for half a second), broadband (flat spectrum) and well below the music.
        // Quiet notes are peaky, reverb tails and fades fall, breaths are short: none of them pass.
        {
            std::vector<float> lv ((size_t) nChunks);
            for (int i = 0; i < nChunks; ++i) lv[(size_t) i] = db (chunkRaw[(size_t) i]);
            std::vector<float> nonSilent; for (auto v : lv) if (v > -110.0f) nonSilent.push_back (v);
            const float loud = percentile (nonSilent, 90);
            std::vector<float> floors; int candidates = 0;
            const double framesPerChunk = 0.1 / frameSeconds();
            for (int i = 0; i + 5 <= nChunks; )
            {
                float lo = 1000, hi = -1000; double sum = 0;
                for (int k = i; k < i + 5; ++k) { lo = juce::jmin (lo, lv[(size_t) k]); hi = juce::jmax (hi, lv[(size_t) k]); sum += lv[(size_t) k]; }
                const float mean = (float) (sum / 5.0);
                if (lo > -110.0f && hi - lo <= 3.0f && mean < loud - 20.0f)
                {
                    ++candidates;
                    double fl = 0; int nf = 0;
                    for (int f = (int) (i * framesPerChunk); f < (int) ((i + 5) * framesPerChunk) && f < (int) frames.size(); ++f) { fl += frames[(size_t) f].flat; ++nf; }
                    if (nf > 0 && fl / nf >= 0.2) floors.push_back (mean);
                    i += 5;
                }
                else ++i;
            }
            if (floors.size() >= 3)
            {
                m.noiseFloorDb = percentile (floors, 50);
                m.snrDb = loud - m.noiseFloorDb;
                m.noiseConfidence = juce::jmin (1.0f, (float) floors.size() / 10.0f) * (float) floors.size() / (float) juce::jmax (1, candidates);
            }
        }
        return m;
    }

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

    TrackAnalysis::FxInfo fxInfo (const FxSlot& f)
    {
        TrackAnalysis::FxInfo i;
        i.uid = f.uid; i.type = effectIdentity (f); i.bypassed = f.bypassed;
        i.builtin = f.type.startsWith ("builtin:");
        if (f.processor != nullptr)
        {
            i.name = f.processor->getName();
            if (i.builtin)
                for (auto* p : f.processor->getParameters())
                    if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                        i.params.push_back ({ r->getParameterID(), r->convertFrom0to1 (r->getValue()) });
        }
        else i.name = "(not available on this computer)";
        return i;
    }
}

// -----------------------------------------------------------------------------
bool analyse (AudioEngine& engine, Project& project, SessionAnalysis& out, const std::function<bool (double)>& progress, juce::String& error,
              const TrackTap& alsoTap)
{
    if (engine.isRecording()) { error = "Sugar can't listen while RENASOUND is recording."; return false; }
    const double sr = engine.getSampleRate();
    out = {};
    out.sampleRate = sr;
    out.when = juce::Time::getCurrentTime();
    out.fingerprint = fingerprint (project);

    // the session's layout, copied under the lock
    {
        const juce::ScopedLock sl (project.lock);
        out.projectName = project.file.getFileNameWithoutExtension();
        out.bpm = project.bpm;
        out.beatsPerBar = juce::jlimit (1, 16, project.beatsPerBar);
        out.masterVolume = project.masterVolume;
        for (auto& f : project.masterFx) { out.masterEffects.add (effectIdentity (*f) + (f->bypassed ? " (bypassed)" : "")); out.masterFx.push_back (fxInfo (*f)); }
        for (auto& tp : project.tracks)
        {
            auto& t = *tp;
            TrackAnalysis a;
            a.id = t.id; a.name = t.name;
            a.isSubmix = t.isSubmix; a.isInstrument = t.type == Track::Type::Instrument;
            if (t.instrument != nullptr) a.instrumentType = effectIdentity (*t.instrument);
            else if (t.synth != nullptr) a.instrumentType = "builtin:renasynth";
            for (auto& f : t.fx) { a.effects.add (effectIdentity (*f) + (f->bypassed ? " (bypassed)" : "")); a.effectUids.add (f->uid); a.fx.push_back (fxInfo (*f)); }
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
            int missing = 0;
            // clip names are good hints ("Conga Slap 2.wav", "Lead vox take 3")
            for (auto& c : t.clips)
            {
                if (c->type == Clip::Type::Audio && (c->audio == nullptr || (c->audio->file != juce::File() && ! c->audio->file.existsAsFile()))) ++missing;
                auto hint = c->name.isNotEmpty() ? c->name : (c->audio != nullptr ? c->audio->file.getFileNameWithoutExtension() : juce::String());
                if (hint.isNotEmpty() && ! a.roleReasons.contains ("clip:" + hint) && a.roleReasons.size() < 3) a.roleReasons.add ("clip:" + hint);
            }
            if (missing > 0)
                a.warnings.add (juce::String (missing) + " clip" + (missing > 1 ? "s use" : " uses") + " an audio file that is no longer on disk (Sugar listened to the copy in memory)");
            if (t.type == Track::Type::Audio && ! t.isSubmix && t.clips.empty()) a.warnings.add ("no clips: nothing to listen to");
            for (auto& f : t.fx) if (f->processor == nullptr) a.warnings.add ("effect not available on this computer: " + effectIdentity (*f));
            for (auto& w : a.warnings) out.warnings.add (a.name + ": " + w);
            out.tracks.push_back (std::move (a));
        }
    }
    const double phraseSec = out.phraseBars * out.beatsPerBar * 60.0 / juce::jmax (20.0, out.bpm);

    // one render measures everything
    std::unordered_map<int, std::unique_ptr<Meter>> meters;
    for (auto& a : out.tracks) meters[a.id] = std::make_unique<Meter> (sr);   // all from block 0: their frames line up
    engine.analysisTap = [&meters, sr, &alsoTap] (const Track& t, const juce::AudioBuffer<float>& b, int n, bool, float vol, float pan)
    {
        if (alsoTap) alsoTap (t, b, n, vol, pan);
        auto& m = meters[t.id];
        if (m == nullptr) m = std::make_unique<Meter> (sr);
        m->setGain (vol, pan);
        m->push (b.getReadPointer (0), b.getReadPointer (juce::jmin (1, b.getNumChannels() - 1)), n);
    };
    engine.analysing = true;
    juce::AudioBuffer<float> mix;
    const bool ok = engine.renderMix (mix, 0, true, progress, error);
    engine.analysisTap = nullptr;
    engine.analysing = false;
    if (! ok) return false;

    out.lengthSeconds = mix.getNumSamples() / sr;
    out.frames = std::make_shared<FrameStore>();
    {
        Meter m (sr);
        for (int i = 0; i < mix.getNumSamples(); i += 4096)
        {
            const int n = juce::jmin (4096, mix.getNumSamples() - i);
            m.push (mix.getReadPointer (0) + i, mix.getReadPointer (1) + i, n);
        }
        out.master = m.finish (phraseSec);
        out.master.truePeakDb = truePeakDb (mix);
        out.frames->frameSeconds = m.frameSeconds();
        // the song phrase by phrase: loudness and where the energy is
        const auto& fr = m.getFrames();
        for (size_t s = 0; s < out.master.sections.size(); ++s)
        {
            Section sec;
            sec.startSec = s * phraseSec; sec.endSec = juce::jmin (out.lengthSeconds, (s + 1) * phraseSec);
            sec.loudness = out.master.sections[s];
            std::array<double, numBands> acc {};
            for (size_t f = (size_t) (sec.startSec / m.frameSeconds()); f < fr.size() && f * m.frameSeconds() < sec.endSec; ++f)
                for (int b = 0; b < numBands; ++b) acc[(size_t) b] += fr[f].band[(size_t) b];
            double tot = 0; for (auto v : acc) tot += v;
            for (int b = 0; b < numBands; ++b) sec.bands[b] = tot > 0 ? db (acc[(size_t) b] / tot) : -150.0f;
            out.sections.push_back (sec);
        }
    }
    for (auto& a : out.tracks)
    {
        if (auto it = meters.find (a.id); it != meters.end())
        {
            a.pre = it->second->finish (phraseSec);
            auto& st = out.frames->tracks[a.id];
            for (auto& f : it->second->getFrames()) st.band.push_back (f.band);
            st.gain = it->second->getGains();
        }
        a.postLoudness = a.pre.loudness > -100.0f ? a.pre.loudness + 20.0f * std::log10 (juce::jmax (1.0e-4f, a.volume * a.submixVolume)) : -150.0f;
        if (std::abs (a.pre.dcOffsetDb) < 150.0f && a.pre.dcOffsetDb > -50.0f) out.warnings.add (a.name + ": DC offset (" + juce::String (a.pre.dcOffsetDb, 1) + " dBFS)");
    }
    identifyRoles (out);
    assignPriorities (out);
    relate (out);
    return true;
}

// -----------------------------------------------------------------------------
//  Who covers whom
// -----------------------------------------------------------------------------
void relate (SessionAnalysis& s)
{
    s.masking.clear(); s.kickBass = {}; s.vocal = {};
    if (s.frames == nullptr) return;
    bool anySolo = false; for (auto& t : s.tracks) anySolo = anySolo || t.solo;
    struct Src { const TrackAnalysis* t; const FrameStore::Track* f; float sub; };
    std::vector<Src> src;
    for (auto& t : s.tracks)
    {
        if (t.isSubmix || t.mute || (anySolo && ! t.solo) || t.pre.active < 0.005f) continue;
        auto it = s.frames->tracks.find (t.id);
        if (it == s.frames->tracks.end() || it->second.band.empty()) continue;
        src.push_back ({ &t, &it->second, t.submixVolume * t.submixVolume });
    }
    if (src.empty()) return;
    size_t nFrames = SIZE_MAX; for (auto& x : src) nFrames = juce::jmin (nFrames, x.f->band.size());
    auto post = [&] (const Src& x, size_t f, int b) { return x.f->band[f][(size_t) b] * x.f->gain[f] * x.sub; };

    // ---- masking: two parts, each a real share of the mix in a band, within 6 dB of each other ----
    const size_t n = src.size();
    std::vector<int> hits (n * n * numBands, 0);
    std::vector<double> diffSum (n * n * numBands, 0.0);
    int mixActive = 0;
    std::vector<float> lv (n);
    for (size_t f = 0; f < nFrames; ++f)
    {
        double total = 0;
        for (size_t i = 0; i < n; ++i) for (int b = 0; b < numBands; ++b) total += post (src[i], f, b);
        if (total < 1.0e-7) continue;
        ++mixActive;
        for (int b = 0; b < numBands - 1; ++b)
        {
            double mixB = 0;
            for (size_t i = 0; i < n; ++i) { const double p = post (src[i], f, b); mixB += p; lv[i] = db (p); }
            if (mixB < 1.0e-9) continue;
            const float gate = db (mixB) - 12.0f;
            for (size_t i = 0; i < n; ++i)
            {
                if (lv[i] < gate || lv[i] < -80.0f || src[i].t->pre.bands[b] < -15.0f) continue;
                for (size_t j = i + 1; j < n; ++j)
                {
                    if (lv[j] < gate || lv[j] < -80.0f || src[j].t->pre.bands[b] < -15.0f) continue;
                    const float d = lv[i] - lv[j];
                    if (std::abs (d) > 6.0f) continue;
                    const size_t k = (i * n + j) * numBands + (size_t) b;
                    ++hits[k]; diffSum[k] += d;
                }
            }
        }
    }
    if (mixActive > 0)
    {
        for (size_t i = 0; i < n; ++i)
            for (size_t j = i + 1; j < n; ++j)
                for (int b = 0; b < numBands - 1; ++b)
                {
                    const size_t k = (i * n + j) * numBands + (size_t) b;
                    const float frac = (float) hits[k] / (float) mixActive;
                    if (frac >= 0.08f) s.masking.push_back ({ src[i].t->id, src[j].t->id, b, frac, (float) (diffSum[k] / juce::jmax (1, hits[k])) });
                }
        std::sort (s.masking.begin(), s.masking.end(), [] (auto& x, auto& y) { return x.fraction > y.fraction; });
        if (s.masking.size() > 16) s.masking.resize (16);
    }

    auto pick = [&] (Role r) -> const Src*
    {
        const Src* best = nullptr;
        for (auto& x : src) if (x.t->role == r && (best == nullptr || x.t->postLoudness > best->t->postLoudness)) best = &x;
        return best;
    };

    // ---- kick and bass: is the bass on top of the kick when the kick hits? ----
    {
        const Src* kick = pick (Role::Kick);
        if (kick == nullptr) kick = pick (Role::Drums);
        const Src* bass = pick (Role::Bass);
        if (kick != nullptr && bass != nullptr)
        {
            auto low = [&] (const Src& x, size_t f) { return post (x, f, 0) + post (x, f, 1); };
            std::vector<float> kl; for (size_t f = 0; f < nFrames; ++f) if (low (*kick, f) > 1.0e-9) kl.push_back (db (low (*kick, f)));
            const float med = percentile (kl, 50);
            std::vector<float> diffs;
            for (size_t f = 1; f + 1 < nFrames; ++f)
            {
                const float k0 = db (low (*kick, f));
                if (k0 < med + 3.0f || low (*kick, f) < low (*kick, f - 1) || low (*kick, f) < low (*kick, f + 1)) continue;
                if (low (*bass, f) < 1.0e-8) continue;   // the bass isn't playing at this hit
                diffs.push_back (db (low (*bass, f)) - k0);
            }
            if (diffs.size() >= 4)
            {
                auto& kb = s.kickBass;
                kb.valid = true; kb.kickId = kick->t->id; kb.bassId = bass->t->id;
                kb.kickHz = kick->t->pre.lowPeakHz; kb.bassHz = bass->t->pre.lowPeakHz;
                int over = 0; for (auto d : diffs) if (d > -6.0f) ++over;
                kb.overlap = (float) over / (float) diffs.size();
                kb.bassOverKickDb = percentile (diffs, 50);
            }
        }
    }

    // ---- the lead vocal against everything else, where words are understood (1-8 kHz) ----
    if (const Src* v = pick (Role::LeadVocal))
    {
        std::vector<float> tot; for (size_t f = 0; f < nFrames; ++f) { double t = 0; for (int b = 0; b < numBands; ++b) t += post (*v, f, b); if (t > 1.0e-9) tot.push_back (db (t)); }
        const float gate = percentile (tot, 50) - 10.0f;
        std::vector<float> ratio, toMix;
        for (size_t f = 0; f < nFrames; ++f)
        {
            double vt = 0, vp = 0, rp = 0, all = 0;
            for (int b = 0; b < numBands; ++b) vt += post (*v, f, b);
            if (vt < 1.0e-9 || db (vt) < gate) continue;
            for (int b = 5; b <= 7; ++b) vp += post (*v, f, b);
            for (auto& x : src)
            {
                for (int b = 0; b < numBands; ++b) all += post (x, f, b);
                if (&x != v) for (int b = 5; b <= 7; ++b) rp += post (x, f, b);
            }
            ratio.push_back (db (vp) - db (rp));
            toMix.push_back (db (vt) - db (all));
        }
        if (ratio.size() >= 10)
        {
            auto& vc = s.vocal;
            vc.valid = true; vc.vocalId = v->t->id;
            vc.presenceToRestDb = percentile (ratio, 50);
            int buried = 0; for (auto r : ratio) if (r < -3.0f) ++buried;
            vc.buriedFraction = (float) buried / (float) ratio.size();
            vc.vocalToMixDb = percentile (toMix, 50);
        }
    }
}

void applyRoleOverrides (SessionAnalysis& s, const std::map<int, Role>& overrides)
{
    for (auto& t : s.tracks)
    {
        if (auto it = overrides.find (t.id); it != overrides.end())
        {
            if (! t.roleSetByUser) { t.autoRole = t.role; t.autoConfidence = t.roleConfidence; t.autoReasons = t.roleReasons; }
            t.role = it->second; t.roleConfidence = 1.0f; t.roleSetByUser = true;
            t.roleReasons.clear(); t.roleReasons.add ("set by you");
        }
        else if (t.roleSetByUser)   // the person let Sugar decide again
        {
            t.role = t.autoRole; t.roleConfidence = t.autoConfidence; t.roleReasons = t.autoReasons; t.roleSetByUser = false;
        }
    }
    assignPriorities (s);
    relate (s);
}

// -----------------------------------------------------------------------------
//  Sugar 0.3: what each part is in the song. From the role and a few measurements; a starting point the
//  direction and the person can change (a track the person set keeps what they said).
// -----------------------------------------------------------------------------
void assignPriorities (SessionAnalysis& s)
{
    auto playing = [] (const TrackAnalysis& t) { return ! t.isSubmix && ! t.mute && t.pre.active >= 0.01f && t.pre.loudness > -70.0f; };
    bool vocal = false, lead = false;
    const TrackAnalysis* loudestHarmonic = nullptr;
    for (auto& t : s.tracks)
    {
        if (! playing (t)) continue;
        vocal = vocal || t.role == Role::LeadVocal;
        lead = lead || t.role == Role::Lead;
    }
    auto padLike = [] (const TrackAnalysis& t) { return t.pre.transientDb < 4.0f && t.pre.onsetsPerSecond < 1.5f && t.pre.active > 0.4f; };
    for (auto& t : s.tracks)
        if (playing (t) && t.role == Role::Harmonic && ! padLike (t) && (loudestHarmonic == nullptr || t.pre.loudness + 20 * std::log10 (juce::jmax (1.0e-4f, t.volume)) > loudestHarmonic->pre.loudness + 20 * std::log10 (juce::jmax (1.0e-4f, loudestHarmonic->volume))))
            loudestHarmonic = &t;

    for (auto& t : s.tracks)
    {
        if (t.prioritySetByUser) continue;
        auto& why = t.priorityReasons;
        why.clear();
        Priority p = Priority::Supporting;
        switch (t.role)
        {
            case Role::LeadVocal:    p = Priority::Foreground; why.add ("the lead vocal carries the song"); break;
            case Role::BackingVocal: p = Priority::Supporting; why.add ("backing vocals support the lead"); break;
            case Role::Kick: case Role::Snare: case Role::Drums: case Role::Bass:
                p = Priority::Foundation; why.add (juce::String (roleName (t.role)) + ": part of the groove"); break;
            case Role::HiHat: case Role::Percussion:
                if (t.pre.onsetsPerSecond >= 2.0f && t.pre.transientDb >= 6.0f)
                { p = Priority::Foundation; why.add ("hits " + juce::String (t.pre.onsetsPerSecond, 1) + " times a second with clear attacks: drives the groove"); }
                else { p = Priority::Supporting; why.add ("occasional or soft hits: colour on top of the groove"); }
                break;
            case Role::Lead:
                if (vocal) { p = Priority::Supporting; why.add ("a lead instrument next to a lead vocal: answers it"); }
                else { p = Priority::Foreground; why.add ("the lead instrument, and no lead vocal"); }
                break;
            case Role::Harmonic:
                if (padLike (t)) { p = Priority::Atmospheric; why.add ("sustained and soft-edged (attacks " + juce::String (t.pre.transientDb, 1) + " dB, " + juce::String (t.pre.onsetsPerSecond, 1) + " notes/s): pad-like"); }
                else if (! vocal && ! lead && &t == loudestHarmonic) { p = Priority::Foreground; why.add ("the loudest melodic part, and no vocal or lead instrument"); }
                else { p = Priority::Supporting; why.add ("chords / accompaniment"); }
                break;
            case Role::Fx:           p = Priority::Atmospheric; why.add ("effects and ear candy"); break;
            default:                 p = Priority::Supporting; why.add ("not sure what it is"); break;
        }
        t.priority = p;
    }
}

void applyPriorityOverrides (SessionAnalysis& s, const std::map<int, Priority>& overrides)
{
    for (auto& t : s.tracks) t.prioritySetByUser = false;
    assignPriorities (s);
    for (auto& t : s.tracks)
        if (auto it = overrides.find (t.id); it != overrides.end() && it->second != Priority::Unknown)
        {
            t.priority = it->second; t.prioritySetByUser = true;
            t.priorityReasons.clear(); t.priorityReasons.add ("set by you");
        }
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
            const juce::String word { juce::CharPointer_UTF8 (w) };   // the word lists are UTF-8 ("güiro", "batería")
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
//  JSON ("sugar.analysis/2": everything in /1, plus the 0.2 measurements)
// -----------------------------------------------------------------------------
namespace
{
    juce::var r1 (float v) { return std::isfinite (v) ? juce::var (std::round (v * 10.0f) / 10.0f) : juce::var(); }
    juce::var r3 (float v) { return std::isfinite (v) ? juce::var (std::round (v * 1000.0f) / 1000.0f) : juce::var(); }
    juce::var hz (float v) { return juce::var ((int) std::round (v)); }

    juce::var bandsVar (const float* v)
    {
        auto* o = new juce::DynamicObject();
        for (int b = 0; b < numBands; ++b) o->setProperty (bandName (b), r1 (v[b]));
        return juce::var (o);
    }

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
        o->setProperty ("bandsDb", bandsVar (m.bands));
        // 0.2
        o->setProperty ("shortTermMaxLufs", r1 (m.shortTermMax));
        o->setProperty ("loudnessRangeLu", r1 (m.loudnessRange));
        auto* lv = new juce::DynamicObject();
        lv->setProperty ("p10", r1 (m.levelP10)); lv->setProperty ("p50", r1 (m.levelP50)); lv->setProperty ("p90", r1 (m.levelP90)); lv->setProperty ("p99", r1 (m.levelP99));
        o->setProperty ("levelsDb", juce::var (lv));
        o->setProperty ("dcOffsetDb", r1 (m.dcOffsetDb));
        auto* nz = new juce::DynamicObject();
        nz->setProperty ("floorDb", r1 (m.noiseFloorDb)); nz->setProperty ("snrDb", r1 (m.snrDb)); nz->setProperty ("confidence", r3 (m.noiseConfidence));
        o->setProperty ("noise", juce::var (nz));
        auto* sb = new juce::DynamicObject();
        sb->setProperty ("p95Db", r1 (m.sibilanceDb)); sb->setProperty ("medianDb", r1 (m.sibilanceMedianDb)); sb->setProperty ("peakHz", hz (m.sibilantHz));
        sb->setProperty ("bandP50Db", r1 (m.sibilantBandP50)); sb->setProperty ("bandP90Db", r1 (m.sibilantBandP90));
        o->setProperty ("sibilance", juce::var (sb));
        auto* sp = new juce::DynamicObject();
        sp->setProperty ("lowEdgeHz", hz (m.lowEdgeHz)); sp->setProperty ("highEdgeHz", hz (m.highEdgeHz)); sp->setProperty ("lowPeakHz", hz (m.lowPeakHz));
        sp->setProperty ("bandP50Db", bandsVar (m.bandP50)); sp->setProperty ("bandP90Db", bandsVar (m.bandP90));
        o->setProperty ("spectrum", juce::var (sp));
        juce::Array<juce::var> res;
        for (auto& r : m.resonances)
        {
            auto* x = new juce::DynamicObject();
            x->setProperty ("hz", hz (r.hz)); x->setProperty ("excessDb", r1 (r.excessDb)); x->setProperty ("persistence", r3 (r.persistence));
            res.add (juce::var (x));
        }
        o->setProperty ("resonances", res);
        auto* mono = new juce::DynamicObject();
        mono->setProperty ("totalLossDb", r1 (m.monoLossTotalDb));
        mono->setProperty ("bandLossDb", bandsVar (m.monoLossDb));
        o->setProperty ("mono", juce::var (mono));
        juce::Array<juce::var> secs; for (auto v : m.sections) secs.add (r1 (v));
        o->setProperty ("sectionsLufs", secs);
        return juce::var (o);
    }

    juce::var fxVar (const std::vector<TrackAnalysis::FxInfo>& list)
    {
        juce::Array<juce::var> a;
        for (auto& f : list)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("uid", f.uid); o->setProperty ("type", f.type); o->setProperty ("name", f.name); o->setProperty ("bypassed", f.bypassed);
            if (f.builtin)
            {
                auto* p = new juce::DynamicObject();
                for (auto& [id, v] : f.params) p->setProperty (id, r3 (v));
                o->setProperty ("params", juce::var (p));
            }
            a.add (juce::var (o));
        }
        return a;
    }
}

juce::var SessionAnalysis::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "sugar.analysis/2");
    root->setProperty ("project", projectName);
    root->setProperty ("fingerprint", fingerprint);
    root->setProperty ("bpm", bpm);
    root->setProperty ("beatsPerBar", beatsPerBar);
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
    master->setProperty ("effectDetails", fxVar (masterFx));
    master->setProperty ("output", measureVar (this->master, true));
    root->setProperty ("master", juce::var (master));

    juce::Array<juce::var> secs;
    for (auto& s : sections)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("fromSec", std::round (s.startSec * 10.0) / 10.0); o->setProperty ("toSec", std::round (s.endSec * 10.0) / 10.0);
        o->setProperty ("loudnessLufs", r1 (s.loudness)); o->setProperty ("bandsDb", bandsVar (s.bands));
        secs.add (juce::var (o));
    }
    auto* secRoot = new juce::DynamicObject();
    secRoot->setProperty ("bars", phraseBars);
    secRoot->setProperty ("list", secs);
    root->setProperty ("sections", juce::var (secRoot));

    juce::Array<juce::var> mask;
    for (auto& m : masking)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("a", m.a); o->setProperty ("b", m.b); o->setProperty ("band", bandName (m.band));
        o->setProperty ("fraction", r3 (m.fraction)); o->setProperty ("aOverBDb", r1 (m.levelDiffDb));
        mask.add (juce::var (o));
    }
    root->setProperty ("masking", mask);
    if (kickBass.valid)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("kick", kickBass.kickId); o->setProperty ("bass", kickBass.bassId);
        o->setProperty ("kickHz", hz (kickBass.kickHz)); o->setProperty ("bassHz", hz (kickBass.bassHz));
        o->setProperty ("overlap", r3 (kickBass.overlap)); o->setProperty ("bassOverKickDb", r1 (kickBass.bassOverKickDb));
        root->setProperty ("kickBass", juce::var (o));
    }
    if (vocal.valid)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("track", vocal.vocalId); o->setProperty ("presenceToRestDb", r1 (vocal.presenceToRestDb));
        o->setProperty ("buriedFraction", r3 (vocal.buriedFraction)); o->setProperty ("vocalToMixDb", r1 (vocal.vocalToMixDb));
        root->setProperty ("vocalClarity", juce::var (o));
    }
    root->setProperty ("warnings", juce::var (warnings));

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
        o->setProperty ("effectDetails", fxVar (t.fx));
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
        id->setProperty ("setByUser", t.roleSetByUser);
        id->setProperty ("priority", priorityId (t.priority));
        id->setProperty ("priorityReasons", juce::var (t.priorityReasons));
        id->setProperty ("prioritySetByUser", t.prioritySetByUser);
        o->setProperty ("identification", juce::var (id));
        if (! t.warnings.isEmpty()) o->setProperty ("warnings", juce::var (t.warnings));
        list.add (juce::var (o));
    }
    root->setProperty ("tracks", list);
    return juce::var (root);
}

}
