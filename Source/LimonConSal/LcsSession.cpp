#include "LcsSession.h"
#include "../Sugar/SugarGenre.h"

namespace rs::lcs
{

using sugar::Role;

// -----------------------------------------------------------------------------
//  What one render hears, per track
// -----------------------------------------------------------------------------
struct SongNote { int pitch; double start, length; float velocity; };
struct MidiTrackData { std::vector<SongNote> notes; bool drums = false; };

struct RawListening
{
    static constexpr int envHop = 256;
    double sampleRate = 44100, bpm = 120;
    std::vector<rs::TempoChange> tempoChanges;   // the song's later tempos
    rs::TempoMap tempo() const { return { bpm, &tempoChanges }; }
    struct Track
    {
        bool audio = false;
        std::vector<std::array<float, 12>> chroma, bass;   // per beat (audio tracks)
        std::vector<float> beatEnergy;                     // per beat, mean square
        std::vector<float> envFull, envLow, envHigh;       // mean square per 256 samples (audio tracks)
        float gain = 1;                                    // the fader (power), for weighting
    };
    std::map<int, Track> tracks;
    std::map<int, MidiTrackData> midi;   // MIDI parts: their notes, exactly
    std::map<double, juce::String> typed; // chord symbols typed in the score
};

namespace
{
    inline float dbp (double p) { return (float) (10.0 * std::log10 (p + 1.0e-20)); }

    // pitch content of an audio track, beat by beat: 16384-point FFT every 4096 samples (fine enough for bass notes)
    class ChromaListener
    {
    public:
        ChromaListener (double sr, rs::TempoMap tempo, RawListening::Track& t) : rate (sr), tmap (tempo), out (t), fft (14)
        {
            window.resize (size); buf.assign (size, 0.0f); work.assign (size * 2, 0.0f);
            for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (size - 1));
            binPc.assign (size / 2 + 1, -1); binW.assign (size / 2 + 1, 0.0f); binBass.assign (size / 2 + 1, false);
            for (int k = 1; k <= size / 2; ++k)
            {
                const double f = k * rate / size;
                if (f < 38.0 || f > 4200.0) continue;
                const double p = 69.0 + 12.0 * std::log2 (f / 440.0);
                const double frac = std::abs (p - std::round (p));
                if (frac > 0.35) continue;                          // between two semitones: says nothing
                binPc[(size_t) k] = mod12 ((int) std::lround (p));
                binW[(size_t) k] = (float) ((1.0 - frac / 0.35) * (f > 2000.0 ? 0.5 : 1.0));
                binBass[(size_t) k] = f < 220.0;
            }
            lpA = (float) std::exp (-juce::MathConstants<double>::twoPi * 150.0 / rate);
            hpA = (float) std::exp (-juce::MathConstants<double>::twoPi * 3000.0 / rate);
        }

        void push (const float* l, const float* r, int n, bool analyseFrames)
        {
            juce::ScopedNoDenormals nd;
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (l[i] + r[i]);
                // envelopes (every track): full band, lows (kick, bass), highs (hats, snare crack)
                lp = m + lpA * (lp - m);
                const float hpIn = m - hpPrev; hpPrev = m; hp = hpIn + hpA * hp;   // simple one-pole high-pass
                eF += m * m; eL += lp * lp; eH += hp * hp;
                if (++eN == RawListening::envHop)
                {
                    out.envFull.push_back (eF / eN); out.envLow.push_back (eL / eN); out.envHigh.push_back (eH / eN);
                    eF = eL = eH = 0; eN = 0;
                }
                // per-beat energy
                const double beat = tmap.constant() ? (double) pos * tmap.bpm / 60.0 / rate : tmap.beatAt ((double) pos / rate);
                const size_t b = (size_t) beat;
                if (b >= beatSum.size()) { beatSum.resize (b + 1, 0.0); beatCount.resize (b + 1, 0); }
                beatSum[b] += m * m; ++beatCount[b];
                ++pos;
                if (! analyseFrames) continue;
                buf[(size_t) fill] = m;
                if (++fill == size) frame();
            }
        }

        void finish()
        {
            out.beatEnergy.resize (beatSum.size());
            for (size_t b = 0; b < beatSum.size(); ++b) out.beatEnergy[b] = beatCount[b] > 0 ? (float) (beatSum[b] / beatCount[b]) : 0.0f;
            out.chroma.resize (std::max (out.chroma.size(), beatSum.size()));
            out.bass.resize (out.chroma.size());
        }

    private:
        static constexpr int size = 1 << 14, hop = size / 4;
        double rate;
        rs::TempoMap tmap;
        RawListening::Track& out;
        juce::dsp::FFT fft;
        std::vector<float> window, buf, work, binW;
        std::vector<int> binPc;
        std::vector<bool> binBass;
        std::vector<double> prefix;
        int fill = 0;
        juce::int64 pos = 0, frames = 0;
        float lp = 0, hp = 0, hpPrev = 0, lpA = 0, hpA = 0;
        double eF = 0, eL = 0, eH = 0; int eN = 0;
        std::vector<double> beatSum; std::vector<int> beatCount;

        void frame()
        {
            double e = 0;
            for (auto v : buf) e += (double) v * v;
            if (e > 1.0e-9 * size)
            {
                for (int i = 0; i < size; ++i) work[(size_t) i] = buf[(size_t) i] * window[(size_t) i];
                std::fill (work.begin() + size, work.end(), 0.0f);
                fft.performFrequencyOnlyForwardTransform (work.data(), true);
                // whitening: each bin against the average of its neighbourhood (an octave-ish wide), so the
                // instrument's tone colour doesn't decide which notes win
                const int nb = size / 2;
                prefix.assign ((size_t) nb + 2, 0.0);
                for (int k = 0; k <= nb; ++k) prefix[(size_t) k + 1] = prefix[(size_t) k] + work[(size_t) k];
                auto mag = [&] (double f)
                {
                    const int k = (int) std::lround (f * size / rate);
                    if (k < 1 || k >= nb) return 0.0;
                    const int w = juce::jmax (4, k / 6);
                    const int a = juce::jmax (1, k - w), b = juce::jmin (nb, k + w);
                    const double avg = (prefix[(size_t) b + 1] - prefix[(size_t) a]) / (b - a + 1);
                    const double peak = juce::jmax (work[(size_t) k - 1], work[(size_t) k], work[(size_t) k + 1]);
                    return juce::jmax (0.0, peak - 1.3 * avg);
                };
                // pitch salience: a note is the sum of its first five harmonics, so a bass's strong third harmonic
                // (a fifth up) doesn't read as a chord tone of its own
                std::array<float, 12> c {}, bs {};
                for (int p = 28; p <= 96; ++p)
                {
                    const double f0 = 440.0 * std::pow (2.0, (p - 69) / 12.0);
                    double sal = 0, wgt = 1.0;
                    for (int h = 1; h <= 5; ++h, wgt *= 0.75) { if (f0 * h > 5000.0) break; sal += wgt * mag (f0 * h); }
                    // a note an octave below with the same harmonics explains this one better: don't count it twice
                    if (p >= 40) { const double fl = f0 * 0.5; double lower = 0; double w2 = 1.0; for (int h = 1; h <= 3; ++h, w2 *= 0.75) lower += w2 * mag (fl * h); if (lower > sal * 1.2) sal *= 0.5; }
                    if (sal <= 0) continue;
                    const float v = (float) std::sqrt (sal);
                    c[(size_t) mod12 (p)] += v;
                    if (p < 52) bs[(size_t) mod12 (p)] += v;
                }
                // the frame's centre, in beats
                const double centre = tmap.beatAt ((double) (frames * hop + size / 2) / rate);
                const size_t b = (size_t) centre;
                if (b >= out.chroma.size()) { out.chroma.resize (b + 1); out.bass.resize (b + 1); }
                for (int i = 0; i < 12; ++i) { out.chroma[b][(size_t) i] += c[(size_t) i]; out.bass[b][(size_t) i] += bs[(size_t) i]; }
            }
            ++frames;
            std::copy (buf.begin() + hop, buf.end(), buf.begin());
            fill = size - hop;
        }
    };

    bool isPercussive (Role r) { return r == Role::Kick || r == Role::Snare || r == Role::Drums || r == Role::HiHat || r == Role::Percussion; }

    bool looksLikeDrumNotes (const std::vector<MidiNote>& notes)
    {
        if (notes.size() < 8) return false;
        int drumish = 0, shortOnes = 0;
        for (auto& n : notes) { if (n.pitch >= 35 && n.pitch <= 59) ++drumish; if (n.length <= 0.3) ++shortOnes; }
        return drumish > (int) notes.size() * 9 / 10 && shortOnes > (int) notes.size() * 7 / 10;
    }

    template <typename T> float pct (std::vector<T> v, int p)
    {
        if (v.empty()) return 0;
        const size_t k = juce::jlimit<size_t> (0, v.size() - 1, v.size() * (size_t) p / 100);
        std::nth_element (v.begin(), v.begin() + (long) k, v.end());
        return (float) v[k];
    }

    // ---- MIDI notes of a track, in song beats (clip mutes and trims respected) ----
    std::vector<SongNote> songNotes (const rs::Track& t)
    {
        std::vector<SongNote> out;
        for (auto& c : t.clips)
        {
            if (c->type != Clip::Type::Midi || c->muted) continue;
            for (auto& n : c->notes)
            {
                if (n.start < 0 || n.start >= c->lengthBeats) continue;
                out.push_back ({ n.pitch, c->startBeat + n.start, juce::jmin (n.length, c->lengthBeats - n.start), n.velocity });
            }
        }
        std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        return out;
    }

}

// -----------------------------------------------------------------------------
Chord Session::chordAt (double beat) const
{
    if (auto* s = spanAt (beat)) return s->chord;
    return {};
}

const ChordSpan* Session::spanAt (double beat) const
{
    for (auto& c : chords) if (beat >= c.beat - 1.0e-6 && beat < c.beat + c.length - 1.0e-6) return &c;
    return chords.empty() ? nullptr : (beat < chords.front().beat ? &chords.front() : &chords.back());
}

const Section* Session::sectionAt (double beat) const
{
    for (auto& s : sections) if (beat >= s.startBeat && beat < s.endBeat) return &s;
    return sections.empty() ? nullptr : &sections.back();
}

// -----------------------------------------------------------------------------
//  Harmony, groove, structure from what was heard
// -----------------------------------------------------------------------------
namespace
{
    struct Ctx
    {
        Session& s;
        const RawListening& raw;
        const std::map<int, MidiTrackData>& midi;
    };

    void harmony (Ctx& x)
    {
        auto& s = x.s;
        const int nBeats = (int) std::ceil (s.lengthBeats);
        if (nBeats <= 0) return;
        std::vector<std::array<double, 12>> ch ((size_t) nBeats), bs ((size_t) nBeats);
        std::vector<double> en ((size_t) nBeats, 0.0);
        for (auto& tm : s.tracks)
        {
            if (! tm.pitched || tm.mute || tm.isSubmix) continue;
            const float w = tm.role == Role::LeadVocal || tm.role == Role::BackingVocal ? 0.5f : tm.role == Role::Unknown ? 0.6f : 1.0f;
            if (tm.isMidi)
            {
                auto it = x.midi.find (tm.id);
                if (it == x.midi.end()) continue;
                // each note adds to the beats it sounds in, by how long it sounds there; low notes count as bass
                for (auto& n : it->second.notes)
                    for (int b = (int) std::floor (n.start); b < nBeats && b < n.start + n.length; ++b)
                    {
                        if (b < 0) continue;
                        const double overlap = juce::jmin ((double) b + 1, n.start + n.length) - juce::jmax ((double) b, n.start);
                        if (overlap <= 0) continue;
                        const double amt = overlap * (0.4 + n.velocity) * w;
                        ch[(size_t) b][(size_t) mod12 (n.pitch)] += amt;
                        if (n.pitch < 52 || tm.role == Role::Bass) bs[(size_t) b][(size_t) mod12 (n.pitch)] += amt * (tm.role == Role::Bass ? 2.0 : 1.0);
                        en[(size_t) b] += amt;
                    }
            }
            else
            {
                auto it = x.raw.tracks.find (tm.id);
                if (it == x.raw.tracks.end()) continue;
                const auto& rt = it->second;
                // each audio part normalised to its own strongest beat, then weighted by its role
                double mx = 1.0e-12;
                for (auto& c : rt.chroma) for (auto v : c) mx = juce::jmax (mx, (double) v);
                for (int b = 0; b < nBeats && b < (int) rt.chroma.size(); ++b)
                    for (int i = 0; i < 12; ++i)
                    {
                        const double v = rt.chroma[(size_t) b][(size_t) i] / mx * w;
                        ch[(size_t) b][(size_t) i] += v;
                        bs[(size_t) b][(size_t) i] += rt.bass[(size_t) b][(size_t) i] / mx * w * (tm.role == Role::Bass ? 2.0 : 0.6);
                        en[(size_t) b] += v;
                    }
            }
        }
        s.beatChroma.assign ((size_t) nBeats, {});
        std::array<double, 12> total {};
        for (int b = 0; b < nBeats; ++b)
            for (int i = 0; i < 12; ++i) { s.beatChroma[(size_t) b][(size_t) i] = (float) ch[(size_t) b][(size_t) i]; total[(size_t) i] += ch[(size_t) b][(size_t) i]; }
        s.key = estimateKey (total, &s.keyConfidence);

        // ---- chords: windows of half a bar (or a bar), Viterbi over chord templates ----
        const int win = s.beatsPerBar % 2 == 0 && s.beatsPerBar >= 4 ? s.beatsPerBar / 2 : s.beatsPerBar;
        const int nWin = (nBeats + win - 1) / win;
        const Quality qs[] { Quality::Major, Quality::Minor, Quality::Dom7, Quality::Maj7, Quality::Min7, Quality::Dim, Quality::Sus4 };
        const int nQ = 7, nStates = 12 * nQ + 1;   // last state: no chord
        std::vector<std::array<double, 12>> tmpl ((size_t) nStates - 1);
        for (int r = 0; r < 12; ++r)
            for (int q = 0; q < nQ; ++q)
            {
                auto& t = tmpl[(size_t) (r * nQ + q)];
                t.fill (0.0);
                const auto iv = qualityIntervals (qs[q]);
                for (size_t k = 0; k < iv.size(); ++k) t[(size_t) mod12 (r + iv[k])] = k == 0 ? 1.0 : k == 3 ? 0.7 : 0.85;
                double n2 = 0; for (auto v : t) n2 += v * v; n2 = std::sqrt (n2);
                for (auto& v : t) v /= n2;
            }
        std::vector<double> winEnergy ((size_t) nWin, 0.0);
        for (int w = 0; w < nWin; ++w) for (int b = w * win; b < juce::jmin (nBeats, (w + 1) * win); ++b) winEnergy[(size_t) w] += en[(size_t) b];
        std::vector<double> sortedE = winEnergy; std::sort (sortedE.begin(), sortedE.end());
        const double medE = sortedE.empty() ? 0.0 : sortedE[sortedE.size() / 2];
        std::vector<std::vector<double>> score ((size_t) nWin, std::vector<double> ((size_t) nStates, 0.0));
        for (int w = 0; w < nWin; ++w)
        {
            std::array<double, 12> c {}, bb {};
            for (int b = w * win; b < juce::jmin (nBeats, (w + 1) * win); ++b) for (int i = 0; i < 12; ++i) { c[(size_t) i] += ch[(size_t) b][(size_t) i]; bb[(size_t) i] += bs[(size_t) b][(size_t) i]; }
            double n2 = 0, bmax = 0; for (auto v : c) n2 += v * v; n2 = std::sqrt (n2);
            for (auto v : bb) bmax = juce::jmax (bmax, v);
            const bool silent = winEnergy[(size_t) w] < 0.03 * medE || n2 <= 0;
            for (int st = 0; st < nStates - 1; ++st)
            {
                const int r = st / nQ, q = st % nQ;
                double cos = 0;
                if (n2 > 0) for (int i = 0; i < 12; ++i) cos += c[(size_t) i] / n2 * tmpl[(size_t) st][(size_t) i];
                double sc = cos + (bmax > 0 ? 0.3 * bb[(size_t) r] / bmax : 0.0);
                Chord cd; cd.root = r; cd.quality = qs[q];
                bool diatonic = true; for (int pc : cd.pcs()) diatonic = diatonic && s.key.inScale (pc);
                if (diatonic) sc += 0.05;
                if (q >= 2 && q <= 4) sc -= 0.03;   // a triad unless the seventh is really there
                if (q >= 5) sc -= 0.05;
                score[(size_t) w][(size_t) st] = silent ? sc - 1.0 : sc;
            }
            score[(size_t) w][(size_t) nStates - 1] = silent ? 1.0 : 0.2;
        }
        const double change = 0.12;
        std::vector<std::vector<int>> back ((size_t) nWin, std::vector<int> ((size_t) nStates, 0));
        std::vector<double> prev ((size_t) nStates), cur ((size_t) nStates);
        for (int st = 0; st < nStates; ++st) prev[(size_t) st] = score[0][(size_t) st];
        for (int w = 1; w < nWin; ++w)
        {
            int bestPrev = 0; for (int st = 1; st < nStates; ++st) if (prev[(size_t) st] > prev[(size_t) bestPrev]) bestPrev = st;
            for (int st = 0; st < nStates; ++st)
            {
                const double stay = prev[(size_t) st], move = prev[(size_t) bestPrev] - change;
                cur[(size_t) st] = (stay >= move ? stay : move) + score[(size_t) w][(size_t) st];
                back[(size_t) w][(size_t) st] = stay >= move ? st : bestPrev;
            }
            std::swap (prev, cur);
        }
        std::vector<int> path ((size_t) nWin);
        int st = 0; for (int i = 1; i < nStates; ++i) if (prev[(size_t) i] > prev[(size_t) st]) st = i;
        for (int w = nWin - 1; w >= 0; --w) { path[(size_t) w] = st; st = back[(size_t) w][(size_t) st]; }

        s.chords.clear();
        // how long a typed symbol usually lasts (the median distance between them; a bar when there's only one)
        double typedSpacing = s.beatsPerBar;
        if (x.raw.typed.size() > 1)
        {
            std::vector<double> gaps;
            for (auto it = x.raw.typed.begin(); std::next (it) != x.raw.typed.end(); ++it) gaps.push_back (std::next (it)->first - it->first);
            std::nth_element (gaps.begin(), gaps.begin() + (long) gaps.size() / 2, gaps.end());
            typedSpacing = juce::jmax (1.0, gaps[gaps.size() / 2]);
        }
        for (int w = 0; w < nWin; ++w)
        {
            const int p = path[(size_t) w];
            Chord cd;
            if (p < nStates - 1) { cd.root = p / nQ; cd.quality = qs[p % nQ]; }
            // the bass note, when it's another chord tone (inversions)
            std::array<double, 12> bb {};
            for (int b = w * win; b < juce::jmin (nBeats, (w + 1) * win); ++b) for (int i = 0; i < 12; ++i) bb[(size_t) i] += bs[(size_t) b][(size_t) i];
            int bassPc = 0; for (int i = 1; i < 12; ++i) if (bb[(size_t) i] > bb[(size_t) bassPc]) bassPc = i;
            double bTot = 0; for (auto v : bb) bTot += v;
            if (cd.valid() && bTot > 0 && bb[(size_t) bassPc] > 0.65 * bTot && bb[(size_t) cd.root] < 0.15 * bTot && bassPc != cd.root && cd.contains (bassPc)) cd.bass = bassPc;
            // a chord symbol typed in the score is the truth ("-" means "no chord here"), and it lasts until the next
            // one, as on a chord chart (after the last one: for as long as the symbols usually last)
            bool typed = false;
            if (! x.raw.typed.empty())
            {
                auto it = x.raw.typed.upper_bound ((double) (w + 1) * win - 1.0e-6);
                if (it != x.raw.typed.begin())
                {
                    --it;
                    const bool isLast = std::next (it) == x.raw.typed.end();
                    if (! isLast || (double) w * win < it->first + typedSpacing - 1.0e-6)
                    {
                        cd = it->second.trim() == "-" ? Chord() : parseChord (it->second);
                        typed = true;
                    }
                }
            }
            // confidence: the chosen chord against the best other
            double best = score[(size_t) w][(size_t) p], other = -10;
            for (int k = 0; k < nStates; ++k) if (k != p) other = juce::jmax (other, score[(size_t) w][(size_t) k]);
            const float conf = typed ? 1.0f : (float) juce::jlimit (0.0, 1.0, (best - other) * 5.0 + 0.3);
            if (typed)
            {
                if (! s.chords.empty() && s.chords.back().typed && s.chords.back().chord == cd) s.chords.back().length += win;
                else s.chords.push_back ({ (double) w * win, (double) win, cd, conf, true });
                continue;
            }
            if (! s.chords.empty() && s.chords.back().chord == cd && ! s.chords.back().typed)
            {
                auto& last = s.chords.back();
                last.confidence = (last.confidence * (float) (last.length / win) + conf) / (float) (last.length / win + 1);
                last.length += win;
            }
            else s.chords.push_back ({ (double) w * win, (double) win, cd, conf, false });
        }
        if (! s.chords.empty()) s.chords.back().length = juce::jmax (0.0, s.lengthBeats - s.chords.back().beat);

        // relative major / minor (C major and A minor share their notes): the chords decide. The tonic chord is the
        // one songs start phrases on and end on, and sit on longest.
        {
            Key rel = s.key; rel.minor = ! s.key.minor; rel.tonic = mod12 (s.key.tonic + (s.key.minor ? 3 : -3));
            auto tonicWeight = [&s] (const Key& k)
            {
                double w = 0;
                for (size_t i = 0; i < s.chords.size(); ++i)
                {
                    const auto& c = s.chords[i];
                    if (! c.chord.valid() || c.chord.root != k.tonic || isMinorish (c.chord.quality) != k.minor) continue;
                    w += c.length;
                    if (i == 0) w += 8;
                    if (i + 1 == s.chords.size()) w += 8;
                    if (std::fmod (c.beat, 4.0 * s.beatsPerBar) < 0.01) w += 2;   // starts a 4-bar phrase
                }
                return w;
            };
            const double a = tonicWeight (s.key), b = tonicWeight (rel);
            if (b > a * 1.25) { s.key = rel; s.keyConfidence *= 0.8f; }
        }
    }

    // ---- groove: where hits land in the bar, how strong, how swung ----
    void groove (Ctx& x)
    {
        auto& s = x.s; auto& g = s.groove;
        g = {};
        g.stepsPerBar = s.beatsPerBar * 4;
        const int steps = g.stepsPerBar;
        g.all.assign ((size_t) steps, 0); g.kick.assign ((size_t) steps, 0); g.snare.assign ((size_t) steps, 0); g.hat.assign ((size_t) steps, 0);
        const double bar = s.beatsPerBar;
        const int bars = (int) std::ceil (s.lengthBeats / bar);
        if (bars <= 0) return;
        std::vector<double> swing8, swing16;
        int sources = 0;
        double totalHits = 0;
        // drum MIDI: exact
        for (auto& [id, md] : x.midi)
        {
            auto* tm = s.find (id);
            if (! md.drums || tm == nullptr || tm->mute) continue;
            ++sources; g.source = "drum MIDI";
            for (auto& n : md.notes)
            {
                const double inBar = std::fmod (n.start, bar);
                const int step = (int) std::lround (inBar * 4) % steps;
                const float v = 0.3f + n.velocity;
                g.all[(size_t) step] += v;
                if (n.pitch == 35 || n.pitch == 36) g.kick[(size_t) step] += v;
                else if (n.pitch == 38 || n.pitch == 40 || n.pitch == 37 || n.pitch == 39) g.snare[(size_t) step] += v;
                else if (n.pitch == 42 || n.pitch == 44 || n.pitch == 46 || n.pitch == 51 || n.pitch == 53) g.hat[(size_t) step] += v;
                totalHits += 1;
                const double inBeat = std::fmod (n.start, 1.0);
                if (inBeat > 0.3 && inBeat < 0.8) swing8.push_back (inBeat);
                if (inBeat > 0.15 && inBeat < 0.4) swing16.push_back (inBeat * 2.0);
            }
        }
        // drum audio: onsets of the full band, the lows (kick) and the highs (hats, snare crack)
        const double hopSec = RawListening::envHop / x.raw.sampleRate, beatSec = 60.0 / s.bpm;
        for (auto& tm : s.tracks)
        {
            if (tm.isMidi || tm.mute || tm.isSubmix || ! isPercussive (tm.role)) continue;
            auto it = x.raw.tracks.find (tm.id);
            if (it == x.raw.tracks.end() || it->second.envFull.size() < 10) continue;
            const auto& rt = it->second;
            ++sources; if (g.source.isEmpty()) g.source = "drum audio";
            auto onsets = [] (const std::vector<float>& env)
            {
                // rises in level, measured from a floor 35 dB under the part's loud moments (silence wobbling is no hit)
                const float floorDb = dbp (pct (env, 95)) - 35.0f;
                // the level over the next ~12 ms against the ~17 ms before (noise flickers, hits jump)
                std::vector<float> o (env.size(), 0.0f);
                for (size_t i = 4; i + 1 < env.size(); ++i)
                {
                    const float now = juce::jmax (floorDb, dbp (0.5 * (env[i] + env[i + 1])));
                    const float before = juce::jmax (floorDb, dbp ((env[i - 2] + env[i - 3] + env[i - 4]) / 3.0));
                    o[i] = juce::jmax (0.0f, now - before);
                }
                // only the start of a rise counts
                for (size_t i = o.size(); i-- > 1;) if (o[i - 1] >= o[i] && o[i] > 0) o[i] = 0;
                return o;
            };
            const auto oF = onsets (rt.envFull), oL = onsets (rt.envLow), oH = onsets (rt.envHigh);
            auto threshold = [] (const std::vector<float>& o) { std::vector<float> r; for (auto v : o) if (v > 0) r.push_back (v); return juce::jmax (6.0f, pct (r, 90) * 0.4f); };
            const float thr = threshold (oF), thrH = threshold (oH);
            // what kind of hit: the share of low (under 150 Hz) and high (over 3 kHz) energy just after it
            auto share = [&] (double sec, const std::vector<float>& band)
            {
                const int a = (int) std::floor (sec / hopSec), b = a + juce::jmax (2, (int) std::lround (0.04 / hopSec));
                double eb = 0, ef = 0;
                for (int i = juce::jmax (0, a); i < b && i < (int) rt.envFull.size(); ++i) { eb += band[(size_t) i]; ef += rt.envFull[(size_t) i]; }
                return ef > 0 ? eb / ef : 0.0;
            };
            auto at = [&] (const std::vector<float>& o, double sec, double before, double after, double* where = nullptr)
            {
                const int a = (int) std::floor ((sec - before) / hopSec), b = (int) std::ceil ((sec + after) / hopSec);
                float best = 0; int bi = -1;
                for (int i = juce::jmax (0, a); i <= b && i < (int) o.size(); ++i) if (o[(size_t) i] > best) { best = o[(size_t) i]; bi = i; }
                if (where != nullptr && bi >= 0) *where = bi * hopSec;
                return best;
            };
            for (int b = 0; b < bars; ++b)
                for (int st = 0; st < steps; ++st)
                {
                    const double sec = x.raw.tempo().secondsAt (b * bar + st * 0.25);
                    // the off-beat eighth may be swung late: look up to a triplet's worth after it
                    const bool offEighth = st % 4 == 2;
                    const double after = offEighth ? juce::jmax (0.03, 0.17 * beatSec) : 0.03;
                    const float f = at (oF, sec, 0.02, after);
                    // hats can hide under the kick's level: they're found in the highs on their own
                    const bool highHit = (tm.role == Role::Drums || tm.role == Role::Percussion || tm.role == Role::HiHat) && at (oH, sec, 0.02, after) >= thrH;
                    if (f < thr && ! highHit) continue;
                    if (f < thr) { g.hat[(size_t) st] += 1.0f; g.all[(size_t) st] += 0.5f; continue; }
                    g.all[(size_t) st] += 1.0f;
                    totalHits += 1;
                    const double low = share (sec, rt.envLow), high = share (sec, rt.envHigh);
                    const bool mixed = tm.role == Role::Drums || tm.role == Role::Percussion;
                    const bool kickish = tm.role == Role::Kick || (mixed && low > 0.45);
                    const bool hatish = tm.role == Role::HiHat || (mixed && ! kickish && high > 0.35 && low < 0.1);
                    const bool snareish = tm.role == Role::Snare || (tm.role == Role::Drums && ! kickish && ! hatish);
                    juce::ignoreUnused (oL, oH);
                    if (kickish) g.kick[(size_t) st] += 1.0f;
                    if (snareish) g.snare[(size_t) st] += 1.0f;
                    if (hatish) g.hat[(size_t) st] += 1.0f;
                }
            // swing: where the off-beat eighths and sixteenths really land
            for (int beat = 0; beat < (int) s.lengthBeats - 1; ++beat)
            {
                const double b0 = x.raw.tempo().secondsAt (beat), beatSec = 60.0 / x.raw.tempo().bpmAt (beat);
                double w8 = 0, w16 = 0;
                // (a hit on the last sixteenth, as in a dembow, is not swing: only up to a triplet eighth counts)
                if (at (oF, b0 + 0.5 * beatSec, 0.08 * beatSec, 0.18 * beatSec, &w8) >= thr || at (oH, b0 + 0.5 * beatSec, 0.08 * beatSec, 0.18 * beatSec, &w8) >= thrH)
                    swing8.push_back ((w8 - b0) / beatSec);
                if (at (oF, b0 + 0.25 * beatSec, 0.04 * beatSec, 0.09 * beatSec, &w16) >= thr || at (oH, b0 + 0.25 * beatSec, 0.04 * beatSec, 0.09 * beatSec, &w16) >= thrH)
                    swing16.push_back ((w16 - b0) / beatSec * 2.0);
            }
        }
        if (sources == 0) { g.source = "none"; g.confidence = 0; }
        auto norm = [] (std::vector<float>& v) { float mx = 0; for (auto x : v) mx = juce::jmax (mx, x); if (mx > 0) for (auto& x : v) x /= mx; };
        norm (g.all); norm (g.kick); norm (g.snare); norm (g.hat);
        const double beats = juce::jmax (1.0, s.lengthBeats);
        if (swing8.size() >= 8 && swing8.size() >= 0.25 * beats) g.swing8 = juce::jlimit (0.45f, 0.75f, pct (swing8, 50));
        if (swing16.size() >= 8 && swing16.size() >= 0.3 * beats) g.swing16 = juce::jlimit (0.45f, 0.75f, pct (swing16, 50));
        g.onsetsPerBeat = (float) (totalHits / juce::jmax (1.0, s.lengthBeats) / juce::jmax (1, sources));
        if (sources > 0) g.confidence = (float) juce::jlimit (0.0, 1.0, totalHits / (bars * 4.0));
    }

    // ---- structure: 4-bar phrases, alike or not ----
    void structure (Ctx& x)
    {
        auto& s = x.s;
        s.sections.clear();
        const double phrase = 4.0 * s.beatsPerBar;
        const int n = (int) std::ceil (s.lengthBeats / phrase);
        if (n <= 0) return;
        struct F { std::array<double, 12> chroma {}; std::vector<double> act; double energy = 0; };
        std::vector<F> f ((size_t) n);
        std::vector<const TrackMusic*> parts;
        for (auto& t : s.tracks) if (! t.isSubmix && ! t.mute && ! t.activity.empty()) parts.push_back (&t);
        for (int p = 0; p < n; ++p)
        {
            auto& ff = f[(size_t) p];
            ff.act.assign (parts.size(), 0.0);
            const int b0 = (int) (p * phrase), b1 = juce::jmin ((int) std::ceil (s.lengthBeats), (int) ((p + 1) * phrase));
            for (int b = b0; b < b1; ++b)
            {
                if (b < (int) s.beatChroma.size()) for (int i = 0; i < 12; ++i) ff.chroma[(size_t) i] += s.beatChroma[(size_t) b][(size_t) i];
                for (size_t k = 0; k < parts.size(); ++k) if (b < (int) parts[k]->activity.size()) ff.act[k] += parts[k]->activity[(size_t) b] / juce::jmax (1, b1 - b0);
            }
            for (size_t k = 0; k < parts.size(); ++k) ff.energy += ff.act[k];
        }
        auto sim = [&] (const F& a, const F& b)
        {
            double ab = 0, aa = 0, bb = 0;
            for (int i = 0; i < 12; ++i) { ab += a.chroma[(size_t) i] * b.chroma[(size_t) i]; aa += a.chroma[(size_t) i] * a.chroma[(size_t) i]; bb += b.chroma[(size_t) i] * b.chroma[(size_t) i]; }
            const double c = aa > 0 && bb > 0 ? ab / std::sqrt (aa * bb) : (aa == bb ? 1.0 : 0.0);
            double num = 0, den = 0;
            for (size_t k = 0; k < a.act.size(); ++k) { const bool ia = a.act[k] > 0.15, ib = b.act[k] > 0.15; num += (ia && ib) ? 1 : 0; den += (ia || ib) ? 1 : 0; }
            const double j = den > 0 ? num / den : 1.0;
            return 0.55 * c + 0.45 * j;
        };
        std::vector<int> label ((size_t) n, -1);
        int next = 0;
        for (int p = 0; p < n; ++p)
        {
            // the most alike earlier phrase, if alike enough
            double best = 0; int bq = -1;
            for (int q = 0; q < p; ++q) { const double v = sim (f[(size_t) p], f[(size_t) q]); if (v > best) { best = v; bq = q; } }
            if (bq >= 0 && best > 0.82) label[(size_t) p] = label[(size_t) bq];
            if (label[(size_t) p] < 0) label[(size_t) p] = next++;
        }
        double emax = 1.0e-9, emin = 1.0e9;
        for (auto& ff : f) { emax = juce::jmax (emax, ff.energy); emin = juce::jmin (emin, ff.energy); }
        // runs of the same label are one section
        for (int p = 0; p < n; )
        {
            int q = p; double e = 0;
            while (q < n && label[(size_t) q] == label[(size_t) p]) { e += f[(size_t) q].energy; ++q; }
            Section sec;
            sec.startBeat = p * phrase; sec.endBeat = juce::jmin (s.lengthBeats, q * phrase);
            sec.label = juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (25, label[(size_t) p])));
            sec.energy = (float) juce::jlimit (0.0, 1.0, (e / (q - p) - emin) / juce::jmax (1.0e-9, emax - emin));
            s.sections.push_back (sec);
            p = q;
        }
        // a short, near-silent tail (reverb dying away) belongs to the section before it
        while (s.sections.size() > 1 && s.sections.back().endBeat - s.sections.back().startBeat < phrase * 0.99 && s.sections.back().energy < 0.15f)
        {
            s.sections[s.sections.size() - 2].endBeat = s.sections.back().endBeat;
            s.sections.pop_back();
        }
        // names: the loudest repeated music is the chorus, other repeated music verses, quiet unique ends intro / outro
        std::map<juce::String, int> count; std::map<juce::String, float> energy;
        for (auto& sec : s.sections) { ++count[sec.label]; energy[sec.label] = juce::jmax (energy[sec.label], sec.energy); }
        juce::String chorus; float ce = -1;
        for (auto& [l, c] : count) if (c >= 2 && energy[l] > ce) { ce = energy[l]; chorus = l; }
        for (size_t i = 0; i < s.sections.size(); ++i)
        {
            auto& sec = s.sections[i];
            const bool repeated = count[sec.label] >= 2;
            if (sec.label == chorus && sec.energy >= 0.5f) sec.name = "chorus";
            else if (i == 0 && ! repeated && sec.energy < 0.6f && s.sections.size() > 2) sec.name = "intro";
            else if (i + 1 == s.sections.size() && ! repeated && sec.energy < 0.6f && s.sections.size() > 2) sec.name = "outro";
            else if (repeated) sec.name = "verse";
            else sec.name = i > 0 && i + 1 < s.sections.size() && ! chorus.isEmpty() ? "bridge" : "section";
        }
    }

    void missingParts (Session& s)
    {
        bool bass = false, harmony = false, melody = false, drums = false;
        for (auto& t : s.tracks)
        {
            if (t.mute || t.isSubmix || t.activity.empty()) continue;
            if (t.role == Role::Bass) bass = true;
            if (t.role == Role::Harmonic) harmony = true;
            if (t.role == Role::LeadVocal || t.role == Role::Lead) melody = true;
            if (isPercussive (t.role)) drums = true;
        }
        s.missing.clear();
        if (! bass) s.missing.add ("bass");
        if (! harmony) s.missing.add ("harmony");
        if (! melody) s.missing.add ("melody");
        if (! drums) s.missing.add ("drums");
    }
}

// -----------------------------------------------------------------------------
bool analyseSession (AudioEngine& engine, Project& project, Session& s, const std::function<bool (double, const juce::String&)>& progress, juce::String& error)
{
    s = {};
    auto raw = std::make_shared<RawListening>();
    raw->sampleRate = engine.getSampleRate();
    std::map<int, MidiTrackData> midi;
    {
        const juce::ScopedLock sl (project.lock);
        s.bpm = juce::jmax (20.0, project.bpm);
        s.beatsPerBar = juce::jlimit (1, 16, project.beatsPerBar);
        s.lengthBeats = project.getEndBeat();
        for (auto& t : project.tracks)
        {
            if (t->type != rs::Track::Type::Instrument) continue;
            MidiTrackData md;
            md.notes = songNotes (*t);
            std::vector<MidiNote> plain; for (auto& n : md.notes) { MidiNote m; m.pitch = n.pitch; m.length = n.length; plain.push_back (m); }
            md.drums = (t->instrument != nullptr && (t->instrument->type == "builtin:drums" || t->instrument->type == "builtin:kick")) || looksLikeDrumNotes (plain);
            midi[t->id] = std::move (md);
        }
    }
    raw->bpm = s.bpm;
    { const juce::ScopedLock sl (project.lock); raw->tempoChanges = project.tempoChanges; }
    raw->midi = midi;
    { const juce::ScopedLock sl (project.lock); raw->typed = project.chordSymbols; }
    if (s.lengthBeats <= 0) { error = "The project is empty."; return false; }

    std::map<int, std::unique_ptr<ChromaListener>> listeners;
    {
        const juce::ScopedLock sl (project.lock);
        for (auto& t : project.tracks) { raw->tracks[t->id].audio = t->type == rs::Track::Type::Audio; }
        for (auto& t : project.tracks)
            listeners[t->id] = std::make_unique<ChromaListener> (raw->sampleRate, raw->tempo(), raw->tracks[t->id]);
    }
    auto tap = [&listeners, raw] (const rs::Track& t, const juce::AudioBuffer<float>& b, int n, float vol, float)
    {
        auto it = listeners.find (t.id);
        if (it == listeners.end()) return;
        raw->tracks[t.id].gain = vol * vol;
        it->second->push (b.getReadPointer (0), b.getReadPointer (juce::jmin (1, b.getNumChannels() - 1)), n, t.type == rs::Track::Type::Audio && ! t.isSubmix);
    };
    const auto pr = [&progress] (double x) { return progress == nullptr || progress (x * 0.9, x < 0.5 ? "ANALYSING SESSION" : "FINDING THE GROOVE"); };
    if (! sugar::analyse (engine, project, s.sugar, pr, error, tap)) return false;
    for (auto& [id, l] : listeners) l->finish();
    if (progress && ! progress (0.92, "FINDING THE GROOVE")) { error = "Cancelled."; return false; }
    s.raw = raw;
    s.project = s.sugar.projectName;
    s.fingerprint = s.sugar.fingerprint;
    s.sampleRate = raw->sampleRate;

    // the parts, with what their notes say
    for (auto& a : s.sugar.tracks)
    {
        TrackMusic tm;
        tm.id = a.id; tm.name = a.name; tm.instrument = a.instrumentType; tm.role = a.role; tm.mute = a.mute; tm.isSubmix = a.isSubmix;
        tm.isMidi = a.isInstrument;
        if (auto it = midi.find (a.id); it != midi.end())
        {
            const auto& md = it->second;
            tm.isDrums = md.drums;
            // a drum instrument is the drums whatever the track is called ("Drums: 808" is not an 808 bass)
            if (md.drums && ! md.notes.empty() && ! isPercussive (tm.role)) tm.role = sugar::Role::Drums;
            tm.notes = (int) md.notes.size();
            if (! md.notes.empty())
            {
                std::vector<int> pitches; std::vector<float> vels; std::vector<double> offs; double sounding = 0;
                std::vector<float> hist ((size_t) s.beatsPerBar * 4, 0.0f);
                for (auto& n : md.notes)
                {
                    pitches.push_back (n.pitch); vels.push_back (n.velocity); sounding += n.length;
                    const double q = std::round (n.start * 4.0) / 4.0;
                    offs.push_back (std::abs (n.start - q) * 60000.0 / s.bpm);
                    hist[(size_t) ((int) std::lround (std::fmod (n.start, (double) s.beatsPerBar) * 4.0) % (s.beatsPerBar * 4))] += 1;
                }
                tm.lowPitch = *std::min_element (pitches.begin(), pitches.end());
                tm.highPitch = *std::max_element (pitches.begin(), pitches.end());
                tm.medianPitch = (int) pct (pitches, 50);
                double vm = 0; for (auto v : vels) vm += v; vm /= vels.size();
                double vs = 0; for (auto v : vels) vs += (v - vm) * (v - vm); vs = std::sqrt (vs / vels.size());
                tm.velocityMean = (float) vm; tm.velocitySd = (float) vs;
                tm.timingMs = pct (offs, 50);
                tm.firstBeat = md.notes.front().start;
                for (auto& n : md.notes) tm.lastBeat = juce::jmax (tm.lastBeat, n.start + n.length);
                const double span = juce::jmax (1.0, tm.lastBeat - tm.firstBeat);
                tm.notesPerBeat = (float) (md.notes.size() / span);
                tm.polyphony = (float) (sounding / span);
                // how much of the time between note starts each note fills
                double fill = 0; int k = 0;
                for (size_t i = 0; i + 1 < md.notes.size(); ++i) { const double gap = md.notes[i + 1].start - md.notes[i].start; if (gap > 0.05) { fill += juce::jmin (1.0, md.notes[i].length / gap); ++k; } }
                tm.legato = k > 0 ? (float) (fill / k) : 1.0f;
                float hm = 0; for (auto v : hist) hm = juce::jmax (hm, v);
                if (hm > 0) for (auto& v : hist) v /= hm;
                tm.stepHistogram = hist;
            }
            tm.pitched = ! tm.isDrums && tm.notes > 0;
        }
        else
            tm.pitched = ! isPercussive (a.role) && a.role != Role::Fx && ! a.isSubmix;
        // activity per beat: loudness relative to the part's own loudest beat
        if (auto it = raw->tracks.find (a.id); it != raw->tracks.end() && ! it->second.beatEnergy.empty())
        {
            const auto& e = it->second.beatEnergy;
            float mx = 0; for (auto v : e) mx = juce::jmax (mx, v);
            tm.activity.resize (e.size());
            for (size_t b = 0; b < e.size(); ++b) tm.activity[b] = mx > 0 ? juce::jlimit (0.0f, 1.0f, 1.0f + dbp (e[b] / mx) / 40.0f) : 0.0f;
            for (size_t b = 0; b < e.size(); ++b) if (tm.activity[b] > 0.1f) { if (tm.firstBeat == 0 && b > 0 && tm.notes == 0) tm.firstBeat = (double) b; tm.lastBeat = juce::jmax (tm.lastBeat, (double) b + 1); }
        }
        s.tracks.push_back (std::move (tm));
    }
    understand (s);
    // the genre Sugar would pick, as a starting point for style
    {
        juce::StringArray reasons;
        const auto& g = sugar::guessGenre (s.sugar.toVar(), reasons);
        s.genre = g.id; s.genreName = g.name; s.genreReasons = reasons;
    }
    for (auto& w : s.sugar.warnings) s.warnings.add (w);
    if (progress) progress (1.0, "FINDING THE GROOVE");
    return true;
}

void understand (Session& s)
{
    // roles from Sugar's view (the person may have corrected them there)
    for (auto& tm : s.tracks)
        if (auto* a = s.sugar.find (tm.id))
        {
            tm.role = a->role;
            // a drum instrument is the drums whatever the track is called ("Drums: 808" is not an 808 bass)
            if (tm.isDrums && tm.notes > 0 && ! isPercussive (tm.role)) tm.role = Role::Drums;
            if (! tm.isMidi) tm.pitched = ! isPercussive (a->role) && a->role != Role::Fx && ! a->isSubmix;
        }
    if (s.raw == nullptr) return;
    Ctx x { s, *s.raw, s.raw->midi };
    harmony (x);
    groove (x);
    structure (x);
    missingParts (s);
    s.leadVocalId = 0;
    for (auto& t : s.tracks) if (t.role == Role::LeadVocal && ! t.mute) { s.leadVocalId = t.id; break; }
    s.vocalBusy.assign ((size_t) std::ceil (s.lengthBeats), 0.0f);
    if (auto* v = s.find (s.leadVocalId))
        for (size_t b = 0; b < s.vocalBusy.size() && b < v->activity.size(); ++b) s.vocalBusy[b] = v->activity[b] > 0.55f ? juce::jlimit (0.0f, 1.0f, (v->activity[b] - 0.55f) / 0.3f) : 0.0f;
}

}

// -----------------------------------------------------------------------------
//  JSON
// -----------------------------------------------------------------------------
namespace rs::lcs
{
namespace
{
    juce::var r2 (double v) { return std::isfinite (v) ? juce::var (std::round (v * 100.0) / 100.0) : juce::var(); }
    juce::String digits (const std::vector<float>& v)   // 0..1 per beat as one digit each
    {
        juce::String s; s.preallocateBytes (v.size() + 1);
        for (auto x : v) s << juce::String::charToString ((juce::juce_wchar) ('0' + juce::jlimit (0, 9, (int) std::lround (x * 9.0f))));
        return s;
    }
    std::vector<float> undigits (const juce::String& s)
    {
        std::vector<float> v;
        for (auto c : s) if (c >= '0' && c <= '9') v.push_back ((float) (c - '0') / 9.0f);
        return v;
    }
    juce::var arr (const std::vector<float>& v) { juce::Array<juce::var> a; for (auto x : v) a.add (r2 (x)); return a; }
    std::vector<float> unarr (const juce::var& v) { std::vector<float> o; if (auto* a = v.getArray()) for (auto& x : *a) o.push_back ((float) (double) x); return o; }
    juce::var chordVar (const Chord& c, bool flats)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("symbol", c.name (flats));
        if (c.valid()) { o->setProperty ("root", c.root); o->setProperty ("quality", qualitySuffix (c.quality)); o->setProperty ("bass", c.bassPc()); }
        return juce::var (o);
    }
}

juce::var Session::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "limon.session/1");
    root->setProperty ("project", project);
    root->setProperty ("fingerprint", fingerprint);
    root->setProperty ("bpm", bpm);
    root->setProperty ("beatsPerBar", beatsPerBar);
    root->setProperty ("lengthBeats", r2 (lengthBeats));
    auto* k = new juce::DynamicObject();
    k->setProperty ("tonic", key.tonic); k->setProperty ("minor", key.minor); k->setProperty ("name", key.name()); k->setProperty ("confidence", r2 (keyConfidence));
    root->setProperty ("key", juce::var (k));
    juce::Array<juce::var> ch;
    for (auto& c : chords)
    {
        auto v = chordVar (c.chord, key.flatsPreferred());
        v.getDynamicObject()->setProperty ("beat", r2 (c.beat));
        v.getDynamicObject()->setProperty ("length", r2 (c.length));
        v.getDynamicObject()->setProperty ("confidence", r2 (c.confidence));
        if (c.typed) v.getDynamicObject()->setProperty ("typed", true);
        ch.add (v);
    }
    root->setProperty ("chords", ch);
    auto* g = new juce::DynamicObject();
    g->setProperty ("stepsPerBar", groove.stepsPerBar);
    g->setProperty ("all", arr (groove.all)); g->setProperty ("kick", arr (groove.kick)); g->setProperty ("snare", arr (groove.snare)); g->setProperty ("hat", arr (groove.hat));
    g->setProperty ("swing8", r2 (groove.swing8)); g->setProperty ("swing16", r2 (groove.swing16));
    g->setProperty ("onsetsPerBeat", r2 (groove.onsetsPerBeat)); g->setProperty ("confidence", r2 (groove.confidence)); g->setProperty ("source", groove.source);
    root->setProperty ("groove", juce::var (g));
    juce::Array<juce::var> secs;
    for (auto& sc : sections)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("startBeat", r2 (sc.startBeat)); o->setProperty ("endBeat", r2 (sc.endBeat));
        o->setProperty ("label", sc.label); o->setProperty ("name", sc.name); o->setProperty ("energy", r2 (sc.energy));
        secs.add (juce::var (o));
    }
    root->setProperty ("sections", secs);
    juce::Array<juce::var> tr;
    for (auto& t : tracks)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", t.id); o->setProperty ("name", t.name); o->setProperty ("role", sugar::roleId (t.role));
        o->setProperty ("kind", t.isSubmix ? "submix" : t.isMidi ? (t.isDrums ? "drum-midi" : "midi") : "audio");
        if (t.instrument.isNotEmpty()) o->setProperty ("instrument", t.instrument);
        o->setProperty ("mute", t.mute); o->setProperty ("pitched", t.pitched);
        o->setProperty ("firstBeat", r2 (t.firstBeat)); o->setProperty ("lastBeat", r2 (t.lastBeat));
        if (t.isMidi && t.notes > 0)
        {
            auto* m = new juce::DynamicObject();
            m->setProperty ("notes", t.notes); m->setProperty ("lowPitch", t.lowPitch); m->setProperty ("highPitch", t.highPitch); m->setProperty ("medianPitch", t.medianPitch);
            m->setProperty ("notesPerBeat", r2 (t.notesPerBeat)); m->setProperty ("polyphony", r2 (t.polyphony));
            m->setProperty ("velocityMean", r2 (t.velocityMean)); m->setProperty ("velocitySd", r2 (t.velocitySd));
            m->setProperty ("timingMs", r2 (t.timingMs)); m->setProperty ("legato", r2 (t.legato)); m->setProperty ("stepHistogram", arr (t.stepHistogram));
            o->setProperty ("midi", juce::var (m));
        }
        o->setProperty ("activity", digits (t.activity));
        tr.add (juce::var (o));
    }
    root->setProperty ("tracks", tr);
    root->setProperty ("leadVocal", leadVocalId);
    root->setProperty ("vocalBusy", digits (vocalBusy));
    auto* gn = new juce::DynamicObject();
    gn->setProperty ("id", genre); gn->setProperty ("name", genreName); gn->setProperty ("reasons", juce::var (genreReasons));
    root->setProperty ("genre", juce::var (gn));
    root->setProperty ("missing", juce::var (missing));
    root->setProperty ("warnings", juce::var (warnings));
    return juce::var (root);
}

bool sessionFromVar (const juce::var& v, Session& s, juce::String& error)
{
    if (v["schema"].toString() != "limon.session/1") { error = "Not a limon.session/1 analysis."; return false; }
    s = {};
    s.project = v["project"].toString(); s.fingerprint = v["fingerprint"].toString();
    s.bpm = juce::jlimit (20.0, 400.0, (double) v["bpm"]); s.beatsPerBar = juce::jlimit (1, 16, (int) v["beatsPerBar"]);
    s.lengthBeats = juce::jlimit (0.0, 100000.0, (double) v["lengthBeats"]);
    s.key.tonic = mod12 ((int) v["key"]["tonic"]); s.key.minor = (bool) v["key"]["minor"]; s.keyConfidence = (float) (double) v["key"]["confidence"];
    if (auto* a = v["chords"].getArray())
        for (auto& c : *a)
        {
            ChordSpan sp; sp.beat = (double) c["beat"]; sp.length = (double) c["length"]; sp.confidence = (float) (double) c["confidence"]; sp.typed = (bool) c["typed"];
            sp.chord = parseChord (c["symbol"].toString());
            if (sp.length > 0 && s.chords.size() < 20000) s.chords.push_back (sp);
        }
    const auto& g = v["groove"];
    s.groove.stepsPerBar = juce::jlimit (1, 64, (int) g["stepsPerBar"]);
    s.groove.all = unarr (g["all"]); s.groove.kick = unarr (g["kick"]); s.groove.snare = unarr (g["snare"]); s.groove.hat = unarr (g["hat"]);
    for (auto* x : { &s.groove.all, &s.groove.kick, &s.groove.snare, &s.groove.hat }) x->resize ((size_t) s.groove.stepsPerBar, 0.0f);
    s.groove.swing8 = juce::jlimit (0.45f, 0.75f, (float) (double) g["swing8"]); s.groove.swing16 = juce::jlimit (0.45f, 0.75f, (float) (double) g["swing16"]);
    s.groove.onsetsPerBeat = (float) (double) g["onsetsPerBeat"]; s.groove.confidence = (float) (double) g["confidence"]; s.groove.source = g["source"].toString();
    if (auto* a = v["sections"].getArray())
        for (auto& x : *a) s.sections.push_back ({ (double) x["startBeat"], (double) x["endBeat"], x["label"].toString(), x["name"].toString(), (float) (double) x["energy"] });
    if (auto* a = v["tracks"].getArray())
        for (auto& x : *a)
        {
            TrackMusic t;
            t.id = (int) x["id"]; t.name = x["name"].toString(); t.role = sugar::roleFromId (x["role"].toString()); t.instrument = x["instrument"].toString();
            const auto kind = x["kind"].toString();
            t.isSubmix = kind == "submix"; t.isMidi = kind == "midi" || kind == "drum-midi"; t.isDrums = kind == "drum-midi";
            t.mute = (bool) x["mute"]; t.pitched = (bool) x["pitched"]; t.firstBeat = (double) x["firstBeat"]; t.lastBeat = (double) x["lastBeat"];
            const auto& m = x["midi"];
            if (m.isObject())
            {
                t.notes = (int) m["notes"]; t.lowPitch = (int) m["lowPitch"]; t.highPitch = (int) m["highPitch"]; t.medianPitch = (int) m["medianPitch"];
                t.notesPerBeat = (float) (double) m["notesPerBeat"]; t.polyphony = (float) (double) m["polyphony"];
                t.velocityMean = (float) (double) m["velocityMean"]; t.velocitySd = (float) (double) m["velocitySd"];
                t.timingMs = (float) (double) m["timingMs"]; t.legato = (float) (double) m["legato"]; t.stepHistogram = unarr (m["stepHistogram"]);
            }
            t.activity = undigits (x["activity"].toString());
            s.tracks.push_back (t);
        }
    s.leadVocalId = (int) v["leadVocal"];
    s.vocalBusy = undigits (v["vocalBusy"].toString());
    s.genre = v["genre"]["id"].toString(); s.genreName = v["genre"]["name"].toString();
    if (auto* a = v["genre"]["reasons"].getArray()) for (auto& x : *a) s.genreReasons.add (x.toString());
    if (auto* a = v["missing"].getArray()) for (auto& x : *a) s.missing.add (x.toString());
    return true;
}

}
