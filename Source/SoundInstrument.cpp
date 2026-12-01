#include "SoundInstrument.h"
#include <set>
#include <regex>

namespace rs::soundinst
{

namespace
{
    constexpr double blockSeconds = 0.01;   // the loudness envelope: one value per 10 ms

    float toDb (double v) { return (float) (20.0 * std::log10 (std::max (v, 1.0e-9))); }

    std::vector<float> monoOf (const AudioData& a)
    {
        const int n = a.buffer.getNumSamples();
        std::vector<float> m ((size_t) n);
        const int chans = a.buffer.getNumChannels();
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (int c = 0; c < chans; ++c) s += a.buffer.getSample (c, i);
            m[(size_t) i] = s / (float) juce::jmax (1, chans);
        }
        return m;
    }

    std::vector<float> envelopeDb (const std::vector<float>& x, int block)
    {
        std::vector<float> e;
        for (size_t i = 0; i + (size_t) block <= x.size(); i += (size_t) block)
        {
            double sum = 0;
            for (int k = 0; k < block; ++k) sum += (double) x[i + (size_t) k] * x[i + (size_t) k];
            e.push_back (toDb (std::sqrt (sum / block)));
        }
        return e;
    }

    // ---- a note written in a file name: "Marimba C4", "marimba_C", "Cis2", "F#3", "Eb-1" ----
    void noteFromName (const juce::String& fileName, int& root, int& pitchClass)
    {
        root = pitchClass = -1;
        static const std::regex note ("^([a-g])(#|b|is|es|s)?(-?[0-9])?$", std::regex::icase);
        juce::StringArray tokens;
        juce::String cur;
        for (auto ch : fileName + " ")
        {
            if (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '#' || (ch == '-' && cur.isNotEmpty())) cur += juce::String::charToString (ch);
            else { if (cur.isNotEmpty()) tokens.add (cur); cur.clear(); }
        }
        static const int classes[] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
        for (int t = tokens.size(); --t >= 0;)
        {
            const auto tok = tokens[t].trimCharactersAtEnd ("-");
            if (tok == "a") continue;                            // the word "a"
            std::smatch m;
            const std::string str = tok.toStdString();
            if (! std::regex_match (str, m, note)) continue;
            const int letter = classes[std::tolower (m[1].str()[0]) - 'a'];
            const auto acc = juce::String (m[2].str()).toLowerCase();
            const int alter = acc == "#" || acc == "is" ? 1 : acc.isNotEmpty() ? -1 : 0;
            const int pc = (letter + alter + 12) % 12;
            if (m[3].matched)
            {
                root = (std::stoi (m[3].str()) + 1) * 12 + letter + alter;
                pitchClass = pc;
                return;
            }
            if (pitchClass < 0) pitchClass = pc;
        }
    }

    // ---- the fundamental of a stretch of sound, in Hz (0 = no clear pitch) ----
    double fundamentalHz (const float* x, int n, double sr, bool& clear)
    {
        clear = false;
        if (n < 512) return 0;
        int order = 16;                                  // zero-padded for fine resolution
        while ((1 << order) < n * 2 && order < 18) ++order;
        const int size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buf ((size_t) size * 2, 0.0f);
        for (int i = 0; i < n && i < size; ++i)
            buf[(size_t) i] = x[i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (n - 1)));
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        const int bins = size / 2;
        const double binHz = sr / size;
        const int lo = juce::jmax (2, (int) (25.0 / binHz)), hi = juce::jmin (bins - 2, (int) (5000.0 / binHz));
        std::vector<float> mag ((size_t) bins);
        float top = 0;
        for (int i = 0; i < bins; ++i) { mag[(size_t) i] = buf[(size_t) i]; if (i >= lo && i <= hi) top = juce::jmax (top, mag[(size_t) i]); }
        if (top <= 0) return 0;

        // the peaks of the spectrum
        struct Peak { double hz; float db; };
        std::vector<Peak> peaks;
        for (int i = lo; i <= hi; ++i)
        {
            const float m = mag[(size_t) i];
            if (m < top * 0.01f || m < mag[(size_t) i - 1] || m <= mag[(size_t) i + 1]) continue;
            // parabolic interpolation on the log magnitude
            const double a = std::log (mag[(size_t) i - 1] + 1e-12), b = std::log (m + 1e-12), c = std::log (mag[(size_t) i + 1] + 1e-12);
            const double d = 0.5 * (a - c) / (a - 2 * b + c);
            peaks.push_back ({ (i + (std::isfinite (d) ? d : 0.0)) * binHz, toDb (m / top) });
        }
        if (peaks.empty()) return 0;
        auto strongest = *std::max_element (peaks.begin(), peaks.end(), [] (auto& p, auto& q) { return p.db < q.db; });

        // the strongest peak may be a harmonic: the fundamental is the lowest peak it's a whole multiple of
        double f0 = strongest.hz;
        for (int k = 6; k >= 2; --k)
        {
            const double want = strongest.hz / k;
            if (want < 25) continue;
            for (auto& p : peaks)
                if (std::abs (p.hz - want) < want * 0.025 && p.db > -24.0f)
                {
                    // check it isn't a lone noise peak: at least one more harmonic of it besides the strongest
                    int support = 0;
                    for (int h = 2; h <= 8; ++h)
                        if (h != k) for (auto& q : peaks) if (std::abs (q.hz - p.hz * h) < p.hz * h * 0.02 && q.db > -45.0f) { ++support; break; }
                    if (support >= 2 || (support >= 1 && p.db > -12.0f)) { f0 = p.hz; k = 0; break; }
                }
        }

        // how clearly pitched: the strongest peak against the spectrum's typical level
        std::vector<float> sorted (mag.begin() + lo, mag.begin() + hi);
        std::nth_element (sorted.begin(), sorted.begin() + (long) sorted.size() / 2, sorted.end());
        const float median = sorted[sorted.size() / 2];
        clear = toDb (top / juce::jmax (1.0e-9f, median)) > 30.0f;
        return f0;
    }
}

juce::String noteName (int midi)
{
    return juce::MidiMessage::getMidiNoteName (midi, true, true, 4);
}

juce::File instrumentsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Renasound").getChildFile ("My Instruments");
}

juce::String Analysis::summary() const
{
    if (hits.empty()) return "no notes found";
    std::map<int, int> perNote;
    int unpitched = 0;
    for (auto& h : hits) { if (h.pitched) ++perNote[(int) std::lround (h.midi)]; else ++unpitched; }
    juce::StringArray parts;
    for (auto [note, count] : perNote)
    {
        double cents = 0; int k = 0;
        for (auto& h : hits) if (h.pitched && (int) std::lround (h.midi) == note) { cents += (h.midi - note) * 100.0; ++k; }
        cents /= juce::jmax (1, k);
        juce::String s = (count == 1 ? juce::String ("1 hit of ") : juce::String (count) + " hits of ") + noteName (note);
        if (std::abs (cents) >= 3) s << " (" << (cents > 0 ? "+" : "") << juce::String ((int) std::lround (cents)) << " cents)";
        parts.add (s);
    }
    if (unpitched > 0) parts.add (juce::String (unpitched) + (unpitched == 1 ? " sound" : " sounds") + " without a clear pitch");
    return parts.joinIntoString (", ");
}

Analysis analyse (const AudioData& a, const juce::String& fileName)
{
    Analysis r;
    r.sampleRate = a.sampleRate;
    noteFromName (fileName, r.rootFromName, r.pitchClassFromName);
    const auto x = monoOf (a);
    const int block = juce::jmax (16, (int) (a.sampleRate * blockSeconds));
    const auto env = envelopeDb (x, block);
    if (env.size() < 5) return r;

    // the room noise: the quiet end of the recording's levels (digital silence doesn't count)
    std::vector<float> audible;
    for (auto e : env) if (e > -130.0f) audible.push_back (e);
    if (audible.empty()) return r;
    std::sort (audible.begin(), audible.end());
    const float loudest = audible.back();
    // a recording with no quiet part at all (cut right at the sound): the noise is somewhere below it
    r.noiseDb = juce::jmin (audible[audible.size() / 10], loudest - 45.0f);

    // hits: the level jumps up quickly, well above the noise and not far below the loudest hit
    std::vector<int> onsets;
    const float floorForHit = juce::jmax (r.noiseDb + 18.0f, loudest - 30.0f);
    int lastOnset = -1000;
    for (int i = 1; i < (int) env.size(); ++i)
    {
        float before = env[(size_t) i - 1];
        for (int k = 2; k <= 4 && i - k >= 0; ++k) before = juce::jmin (before, env[(size_t) (i - k)]);
        // look ahead a little for the peak of this attack
        float peak = env[(size_t) i];
        for (int k = 1; k <= 3 && i + k < (int) env.size(); ++k) peak = juce::jmax (peak, env[(size_t) (i + k)]);
        if (peak - before > 12.0f && peak > floorForHit && i - lastOnset > 8)
        {
            onsets.push_back (i);
            lastOnset = i;
        }
    }
    if (onsets.empty())
    {
        // one sound with no clear attack (a pad faded in): the whole loud part
        int first = 0; while (first < (int) env.size() && env[(size_t) first] < floorForHit) ++first;
        if (first < (int) env.size()) onsets.push_back (first);
    }

    for (size_t o = 0; o < onsets.size(); ++o)
    {
        const int b0 = onsets[o];
        const int nextBlock = o + 1 < onsets.size() ? onsets[o + 1] : (int) env.size();
        // the start: the first sample that's a tenth of the attack's peak, with 2 ms before it
        const juce::int64 searchFrom = (juce::int64) juce::jmax (0, b0 - 2) * block;
        const juce::int64 searchTo = juce::jmin ((juce::int64) x.size(), (juce::int64) (b0 + 4) * block);
        float attackPeak = 0;
        for (auto i = searchFrom; i < searchTo; ++i) attackPeak = juce::jmax (attackPeak, std::abs (x[(size_t) i]));
        juce::int64 start = searchFrom;
        for (auto i = searchFrom; i < searchTo; ++i) if (std::abs (x[(size_t) i]) > attackPeak * 0.1f) { start = i; break; }
        start = juce::jmax ((juce::int64) 0, start - (juce::int64) (a.sampleRate * 0.002));
        if (o > 0 && ! r.hits.empty()) start = juce::jmax (start, r.hits.back().end);

        // the end: where it has died away into the noise (or the next hit starts)
        int peakBlock = b0;
        for (int i = b0; i < juce::jmin (nextBlock, b0 + 30); ++i) if (env[(size_t) i] > env[(size_t) peakBlock]) peakBlock = i;
        int endBlock = nextBlock;
        const float quiet = r.noiseDb + 6.0f;
        float lowest = env[(size_t) peakBlock];
        for (int i = peakBlock; i < nextBlock; ++i)
        {
            // died away, then something else (a knock, a breath) before it got quiet: end before that
            lowest = juce::jmin (lowest, env[(size_t) i]);
            if (lowest < env[(size_t) peakBlock] - 30.0f && env[(size_t) i] > lowest + 8.0f) { endBlock = juce::jmax (peakBlock + 1, i - 3); break; }
            bool staysQuiet = true;
            for (int k = 0; k < 10 && i + k < nextBlock; ++k) if (env[(size_t) (i + k)] > quiet) { staysQuiet = false; break; }
            if (staysQuiet) { endBlock = juce::jmin (nextBlock, i + 5); break; }
        }
        juce::int64 end = juce::jmin ((juce::int64) x.size(), (juce::int64) endBlock * block);
        end = juce::jmin (end, start + (juce::int64) (a.sampleRate * 20.0));
        if (end - start < (juce::int64) (a.sampleRate * 0.06)) continue;

        Hit h;
        h.start = start; h.end = end;
        h.sampleRateHint = a.sampleRate;
        float pk = 0;
        for (auto i = start; i < end; ++i) pk = juce::jmax (pk, std::abs (x[(size_t) i]));
        h.peakDb = toDb (pk);

        // the pitch: after the attack's noise (the mallet, the pick), over the steady part
        const double len = (double) (end - start) / a.sampleRate;
        const double from = juce::jmin (0.08, juce::jmax (0.03, len * 0.1));
        const double span = juce::jmin (0.5, len - from - 0.01);
        bool clear = false;
        double hz = 0;
        if (span > 0.04)
            hz = fundamentalHz (x.data() + start + (juce::int64) (from * a.sampleRate), (int) (span * a.sampleRate), a.sampleRate, clear);
        h.pitched = hz > 0 && clear;
        h.midi = h.pitched ? 69.0 + 12.0 * std::log2 (hz / 440.0) : 60.0;

        // the file name says which note: trust it for the octave (the hardest thing to hear right)
        if (h.pitched && r.rootFromName >= 0)
        {
            const int found = (int) std::lround (h.midi);
            if ((found - r.rootFromName + 1200) % 12 == 0) h.midi += r.rootFromName - found;
        }
        if (! h.pitched && r.rootFromName >= 0) { h.midi = r.rootFromName; h.pitched = true; }

        // does it hold its level (an organ, a voice) or die away (marimba, piano, a pluck)?
        const float p = env[(size_t) peakBlock];
        auto levelAt = [&] (double seconds)
        {
            const int i0 = peakBlock + (int) (seconds / blockSeconds), i1 = i0 + 10;
            if (i1 >= endBlock) return -200.0f;
            float s = 0; for (int i = i0; i < i1; ++i) s += env[(size_t) i];
            return s / 10.0f;
        };
        // held: it stays put after the attack (an organ, a voice, a bowed string). A piano with the pedal down
        // still keeps getting softer, so compare a moment after the attack with a second later.
        auto average = [&] (double t0, double t1)
        {
            const int i0 = peakBlock + (int) (t0 / blockSeconds), i1 = peakBlock + (int) (t1 / blockSeconds);
            if (i1 >= endBlock || i1 <= i0) return -200.0f;
            float sum = 0; for (int i = i0; i < i1; ++i) sum += env[(size_t) i];
            return sum / (float) (i1 - i0);
        };
        const float early = average (0.3, 0.8), later = average (1.5, 2.0);
        h.sustained = len > 2.2 && early > p - 8.0f && later > early - 2.5f;
        juce::ignoreUnused (levelAt);
        r.hits.push_back (h);
    }

    // the click of a finger on the key just before the note: a scrap that runs straight into a louder hit
    for (size_t i = 0; i + 1 < r.hits.size();)
    {
        auto& a = r.hits[i];
        const auto& b = r.hits[i + 1];
        if (a.end >= b.start && (double) (a.end - a.start) / a.sampleRateHint < 0.15 && (! a.pitched || b.peakDb > a.peakDb - 3.0f))
            r.hits.erase (r.hits.begin() + (long) i);
        else ++i;
    }

    // stray knocks, thumps and breaths between the notes: far quieter than the real hits, short or off the note
    if (! r.hits.empty())
    {
        std::vector<float> peaks;
        std::map<int, int> classes;
        for (auto& h : r.hits) { peaks.push_back (h.peakDb); if (h.pitched) ++classes[(int) std::lround (h.midi) % 12]; }
        std::sort (peaks.begin(), peaks.end());
        const float median = peaks[peaks.size() / 2];
        int mainClass = -1, most = 0;
        for (auto [c, n] : classes) if (n > most) { most = n; mainClass = c; }
        const float top = peaks.back();
        r.hits.erase (std::remove_if (r.hits.begin(), r.hits.end(), [&] (const Hit& h)
        {
            if (h.peakDb < top - 24.0f) return true;
            const bool quiet = h.peakDb < median - 12.0f;
            const bool shortOne = (double) (h.end - h.start) / h.sampleRateHint < 0.6;
            const bool offNote = ! h.pitched || (mainClass >= 0 && most >= 2 && (int) std::lround (h.midi) % 12 != mainClass);
            return quiet && (shortOne || offNote);
        }), r.hits.end());
    }
    return r;
}

// =============================================================================
namespace
{
    struct Take
    {
        juce::AudioBuffer<float> audio;
        double rate = 48000;
        int root = 60;
        float tuneCents = 0, peakDb = 0;
        bool sustained = false;
        int loopStart = -1, loopEnd = -1;
        double releaseSeconds = 0.3;
        int layer = 0, rr = 0, layers = 1, rrs = 1;
    };

    Take cut (const AudioData& src, const Hit& h, int root, float tuneCents, float noiseDb)
    {
        Take t;
        t.rate = src.sampleRate;
        t.root = root;
        t.tuneCents = tuneCents;
        t.sustained = h.sustained;
        const int n = (int) (h.end - h.start);
        t.audio.setSize (2, n);
        for (int c = 0; c < 2; ++c)
            t.audio.copyFrom (c, 0, src.buffer, juce::jmin (c, src.buffer.getNumChannels() - 1), (int) h.start, n);

        // no DC offset (a gentle 10 Hz high-pass)
        const float k = (float) std::exp (-juce::MathConstants<double>::twoPi * 10.0 / t.rate);
        for (int c = 0; c < 2; ++c)
        {
            auto* d = t.audio.getWritePointer (c);
            float xPrev = 0, yPrev = 0;
            for (int i = 0; i < n; ++i) { const float y = d[i] - xPrev + k * yPrev; xPrev = d[i]; yPrev = y; d[i] = y; }
        }

        // where the tail drops into the noise: there, faded out so it doesn't stop dead
        const int block = juce::jmax (16, (int) (t.rate * blockSeconds));
        int last = n;
        for (int i = n - block; i > block; i -= block)
        {
            double sum = 0;
            for (int s = 0; s < block; ++s) { const float v = 0.5f * (t.audio.getSample (0, i + s) + t.audio.getSample (1, i + s)); sum += (double) v * v; }
            if (toDb (std::sqrt (sum / block)) > noiseDb + 4.0f) { last = juce::jmin (n, i + block * 4); break; }
        }
        t.audio.setSize (2, last, true);
        const int fadeIn = juce::jmin (last / 4, (int) (t.rate * 0.0015));
        const int fadeOut = juce::jmin (last / 3, (int) (t.rate * 0.4));
        for (int c = 0; c < 2; ++c)
        {
            t.audio.applyGainRamp (c, 0, fadeIn, 0.0f, 1.0f);
            auto* d = t.audio.getWritePointer (c);
            for (int i = 0; i < fadeOut; ++i)
            {
                const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i + 1) / (float) fadeOut);
                d[last - fadeOut + i] *= g;
            }
        }
        t.peakDb = toDb (t.audio.getMagnitude (0, last));
        // a sound that dies away rings on for a while after the key comes up, like the real thing
        t.releaseSeconds = juce::jlimit (0.15, 2.5, (double) last / t.rate * 0.6);
        return t;
    }

    // a seamless loop in the steady part of a held sound, the join crossfaded into the sample itself
    void addLoop (Take& t, double hz)
    {
        const int n = t.audio.getNumSamples();
        const int a0 = (int) (t.rate * 0.35), a1 = n - (int) (t.rate * 0.35);
        if (a1 - a0 < (int) (t.rate * 0.4)) return;
        int ls = a0 + (a1 - a0) / 5;
        int le = a1;
        // a whole number of cycles, so the pitch doesn't wobble at the join
        if (hz > 20)
        {
            const double period = t.rate / hz;
            const double cycles = std::floor ((le - ls) / period);
            le = ls + (int) std::lround (cycles * period);
        }
        const int xf = juce::jmin ((int) (t.rate * 0.12), (le - ls) / 3, ls);
        if (xf < 64) return;
        for (int c = 0; c < 2; ++c)
        {
            auto* d = t.audio.getWritePointer (c);
            for (int i = 0; i < xf; ++i)
            {
                const float w = (float) (i + 1) / (float) xf;                       // 0 -> 1 towards the loop end
                const float gOut = std::cos (w * juce::MathConstants<float>::halfPi), gIn = std::sin (w * juce::MathConstants<float>::halfPi);
                d[le - xf + i] = d[le - xf + i] * gOut + d[ls - xf + i] * gIn;     // ends sounding like just before the loop start
            }
        }
        t.loopStart = ls;
        t.loopEnd = le - 1;
        t.audio.setSize (2, juce::jmin (n, le + (int) (t.rate * 0.05)), true);
        t.releaseSeconds = 0.35;
    }
}

Result make (const std::vector<std::pair<AudioDataPtr, Analysis>>& sources, const Options& opt, const juce::File& folderIn)
{
    Result res;
    // every hit, with the note it plays
    struct Item { const AudioData* src; Hit hit; float noise; int root; float cents; };
    std::vector<Item> items;
    for (auto& [audio, an] : sources)
        if (audio != nullptr)
            for (auto& h : an.hits)
            {
                int root = h.pitched ? (int) std::lround (h.midi) : 60;
                float cents = h.pitched ? (float) ((root - h.midi) * 100.0) : 0.0f;   // tune it back onto the note
                if (opt.rootOverride >= 0)
                {
                    // the user says which note it is: keep the fine tuning only if we heard the same note
                    if (root % 12 != opt.rootOverride % 12) cents = 0;
                    root = opt.rootOverride;
                }
                items.push_back ({ audio.get(), h, an.noiseDb, juce::jlimit (0, 127, root), cents });
            }
    if (items.empty()) { res.error = "No notes were found in the sound. It may be too quiet, or almost all noise."; return res; }

    auto folder = folderIn;
    if (! folder.createDirectory()) { res.error = "Couldn't make the folder " + folder.getFullPathName(); return res; }

    // the takes, grouped by note
    std::map<int, std::vector<Take>> byNote;
    for (auto& it : items)
    {
        auto t = cut (*it.src, it.hit, it.root, it.cents, it.noise);
        if (it.hit.sustained) addLoop (t, 440.0 * std::pow (2.0, (it.hit.midi - 69.0) / 12.0));
        byNote[it.root].push_back (std::move (t));
    }

    // per note: soft-to-loud layers when the takes were played at clearly different strengths,
    // else round robins (rotated, so repeated notes don't sound like a machine gun)
    for (auto& [note, takes] : byNote)
    {
        // takes that were stopped early (the key let go, a hand on the bar) next to ones left to ring:
        // keep the ringing ones, so the same key doesn't sometimes cut off by itself
        {
            int longest = 0;
            for (auto& t : takes) longest = juce::jmax (longest, t.audio.getNumSamples());
            std::vector<Take> ringing;
            for (auto& t : takes) if (t.audio.getNumSamples() >= longest * 4 / 10) ringing.push_back (std::move (t));
            res.leftOut += (int) (takes.size() - ringing.size());
            takes = std::move (ringing);
        }
        if (takes.size() > 12) takes.resize (12);
        float lo = 0, hi = -200;
        lo = takes.front().peakDb;
        for (auto& t : takes) { lo = juce::jmin (lo, t.peakDb); hi = juce::jmax (hi, t.peakDb); }
        const bool layered = takes.size() >= 2 && hi - lo > 9.0f;
        if (layered)
        {
            std::sort (takes.begin(), takes.end(), [] (auto& a, auto& b) { return a.peakDb < b.peakDb; });
            const int layers = juce::jmin (3, (int) takes.size());
            std::vector<int> count ((size_t) layers, 0);
            for (size_t i = 0; i < takes.size(); ++i)
            {
                takes[i].layer = (int) (i * (size_t) layers / takes.size());
                takes[i].rr = ++count[(size_t) takes[i].layer];
            }
            for (auto& t : takes) { t.layers = layers; t.rrs = count[(size_t) t.layer]; }
            // the loudest take reaches -1 dBFS, the others keep how much softer they were
            const float gain = juce::Decibels::decibelsToGain (-1.0f - hi);
            for (auto& t : takes) { t.audio.applyGain (gain); t.peakDb += -1.0f - hi; }
        }
        else
        {
            int k = 0;
            for (auto& t : takes)
            {
                t.layers = 1; t.layer = 0; t.rr = ++k; t.rrs = (int) takes.size();
                // the same level for every take
                t.audio.applyGain (juce::Decibels::decibelsToGain (-1.0f - t.peakDb));
                t.peakDb = -1.0f;
            }
        }
        res.layers = juce::jmax (res.layers, layered ? juce::jmin (3, (int) takes.size()) : 1);
        res.takes = juce::jmax (res.takes, (int) takes.size());
    }
    res.notes = (int) byNote.size();

    // the keys each note covers: halfway to the next recorded note, the ends stretched to the edges of the keyboard
    std::vector<int> roots;
    for (auto& [note, takes] : byNote) roots.push_back (note);
    auto rangeOf = [&] (size_t i)
    {
        const int lo = i == 0 ? 0 : (roots[i - 1] + roots[i]) / 2 + 1;
        const int hi = i + 1 == roots.size() ? 127 : (roots[i] + roots[i + 1]) / 2;
        return std::make_pair (lo, hi);
    };

    const auto base = juce::File::createLegalFileName (opt.name.isNotEmpty() ? opt.name : juce::String ("My Instrument"));
    juce::String sfz;
    sfz << "// " << base << ": made by RENASOUND from a recording\n"
        << "// " << res.notes << (res.notes == 1 ? " note" : " notes") << ", " << res.takes << (res.takes == 1 ? " take" : " takes") << " per note\n\n";
    double release = 0.3;
    for (auto& [note, takes] : byNote) for (auto& t : takes) release = juce::jmax (release, t.releaseSeconds);
    sfz << "<global> ampeg_release=" << juce::String (release, 2) << "\n";

    juce::WavAudioFormat wav;
    for (size_t i = 0; i < roots.size(); ++i)
    {
        const auto [lo, hi] = rangeOf (i);
        auto& takes = byNote[roots[i]];
        for (auto& t : takes)
        {
            juce::String fileName = base + " " + noteName (t.root);
            if (t.layers > 1) fileName << " v" << (t.layer + 1);
            if (t.rrs > 1) fileName << " rr" << t.rr;
            fileName << ".wav";
            auto f = folder.getChildFile (fileName);
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            if (os == nullptr) { res.error = "Couldn't write " + f.getFullPathName(); return res; }
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (t.rate).withNumChannels (2).withBitsPerSample (24));
            if (w == nullptr) { res.error = "Couldn't write " + f.getFullPathName(); return res; }
            w->writeFromAudioSampleBuffer (t.audio, 0, t.audio.getNumSamples());
            w.reset();

            const int vLo = t.layers > 1 ? 1 + t.layer * 127 / t.layers : 1;
            const int vHi = t.layers > 1 ? (t.layer + 1) * 127 / t.layers : 127;
            sfz << "<region> sample=" << fileName
                << " lokey=" << lo << " hikey=" << hi << " pitch_keycenter=" << t.root;
            if (std::abs (t.tuneCents) >= 0.5f) sfz << " tune=" << (int) std::lround (t.tuneCents);
            if (t.layers > 1) sfz << " lovel=" << vLo << " hivel=" << vHi;
            if (t.rrs > 1) sfz << " seq_length=" << t.rrs << " seq_position=" << t.rr;
            if (t.loopStart >= 0) sfz << " loop_mode=loop_continuous loop_start=" << t.loopStart << " loop_end=" << t.loopEnd;
            sfz << "\n";
        }
    }
    res.sfz = folder.getChildFile (base + ".sfz");
    if (! res.sfz.replaceWithText (sfz)) { res.error = "Couldn't write " + res.sfz.getFullPathName(); res.sfz = juce::File(); return res; }

    // what was made, in words
    juce::StringArray notes;
    for (int r : roots) notes.add (noteName (r));
    bool anyLoop = false;
    for (auto& [note, takes] : byNote) for (auto& t : takes) anyLoop = anyLoop || t.loopStart >= 0;
    res.description << "Recorded " << (roots.size() == 1 ? "note " : "notes ") << notes.joinIntoString (", ") << ", played across the whole keyboard.";
    if (res.layers > 1) res.description << "\n" << res.layers << " layers: plays softer or louder takes depending on how hard you press the key.";
    else if (res.takes > 1) res.description << "\nThe " << res.takes << " takes take turns, so repeated notes sound natural.";
    if (res.leftOut > 0) res.description << " " << res.leftOut << (res.leftOut == 1 ? " take was" : " takes were") << " left out because they stopped early.";
    res.description << "\n" << (anyLoop ? "Holds for as long as you hold the key (the sound loops seamlessly)."
                                         : "Rings out naturally when you let go of the key.");
    return res;
}

} // namespace rs::soundinst
