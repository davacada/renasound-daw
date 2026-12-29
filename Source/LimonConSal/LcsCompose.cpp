#include "LcsMusic.h"
#include "../FactoryPresets.h"

// =============================================================================
//  limón con sal. — playing parts
//
//  Each part is played over the song's own chords and groove:
//    bass     lands where the kick and the style want it, roots at chord changes,
//             fifths, octaves and approach notes leading into the next chord
//    chords   voicings that move as little as possible from chord to chord, on
//             the style's comping rhythm, sitting in the groove
//    pad      the same voicings held, breathing with the sections
//    arp      chord tones climbing and falling in eighths or sixteenths
//    melody   phrases of two bars built from a motif: chord tones on strong beats,
//             steps between them, leaps answered by steps back, a long note to end,
//             the same music again when a section comes back
//    counter  a second line that plays where the lead vocal breathes
//    drums    the style's pattern with ghost notes and fills (or a percussion
//             layer when the song already has drums)
// =============================================================================
namespace rs::lcs
{

using sugar::Role;

// -----------------------------------------------------------------------------
//  Styles (sixteenth-note weights in a 4/4 bar)
// -----------------------------------------------------------------------------
const Style& styleFor (const juce::String& id)
{
    static const std::vector<Style> styles = []
    {
        std::vector<Style> v;
        auto mk = [] (const char* id, const char* name, std::array<float, 16> bass, std::array<float, 16> comp, float compLen, float bassLen, float mel, float sync, float swing,
                      bool walk, const char* bi, const char* ci, const char* pi, const char* mi, const char* coi, const char* ai)
        { Style s; s.id = id; s.name = name; s.bass = bass; s.comp = comp; s.compLength = compLen; s.bassLength = bassLen; s.melodyDensity = mel; s.syncopation = sync; s.swing = swing;
          s.walking = walk; s.bassInst = bi; s.chordsInst = ci; s.padInst = pi; s.melodyInst = mi; s.counterInst = coi; s.arpInst = ai; return s; };
        //                       1        e     &     a     2     e     &     a     3     e     &     a     4     e     &     a
        v.push_back (mk ("latin", "Latin / Cumbia",
                        { 1.0f, 0.0f, 0.1f, 0.2f, 0.3f, 0.0f, 0.45f, 0.1f, 0.9f, 0.0f, 0.1f, 0.2f, 0.3f, 0.0f, 0.6f, 0.1f },
                        { 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f }, 0.45f, 0.6f, 0.9f, 0.3f, 0.5f, false,
                        "patchbay", "organ", "twin", "trumpet", "trombone", "marimba"));
        v.push_back (mk ("reggaeton", "Reggaeton",
                        { 1.0f, 0.0f, 0.0f, 0.55f, 0.1f, 0.0f, 0.6f, 0.0f, 0.9f, 0.0f, 0.0f, 0.55f, 0.1f, 0.0f, 0.6f, 0.0f },
                        { 1.0f, 0.0f, 0.0f, 0.7f, 0.0f, 0.0f, 0.7f, 0.0f, 0.9f, 0.0f, 0.0f, 0.7f, 0.0f, 0.0f, 0.7f, 0.0f }, 0.7f, 0.85f, 0.8f, 0.5f, 0.5f, false,
                        "acid", "rave", "twin", "sax", "trombone", "prism"));
        v.push_back (mk ("pop", "Pop",
                        { 1.0f, 0.0f, 0.5f, 0.0f, 0.4f, 0.0f, 0.5f, 0.1f, 0.9f, 0.0f, 0.5f, 0.0f, 0.4f, 0.0f, 0.55f, 0.15f },
                        { 1.0f, 0.0f, 0.2f, 0.0f, 0.4f, 0.0f, 0.6f, 0.0f, 0.8f, 0.0f, 0.2f, 0.0f, 0.4f, 0.0f, 0.7f, 0.0f }, 0.85f, 0.85f, 0.8f, 0.3f, 0.5f, false,
                        "patchbay", "epiano", "twin", "sketch", "twin", "prism"));
        v.push_back (mk ("electronic", "Electronic",
                        { 0.3f, 0.0f, 1.0f, 0.0f, 0.3f, 0.0f, 1.0f, 0.0f, 0.3f, 0.0f, 1.0f, 0.0f, 0.3f, 0.0f, 1.0f, 0.2f },
                        { 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f, 0.2f, 0.0f, 1.0f, 0.0f }, 0.5f, 0.6f, 0.9f, 0.4f, 0.5f, false,
                        "acid", "rave", "twin", "rave", "prism", "nightshift"));
        v.push_back (mk ("hiphop", "Hip-hop",
                        { 1.0f, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.3f, 0.6f, 0.2f, 0.0f, 0.7f, 0.0f, 0.1f, 0.0f, 0.3f, 0.2f },
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.2f, 0.0f, 0.6f, 0.0f, 0.3f, 0.0f, 0.3f, 0.0f, 0.2f, 0.0f }, 0.95f, 0.9f, 0.6f, 0.5f, 0.55f, false,
                        "acid", "epiano", "twin", "sketch", "epiano", "prism"));
        v.push_back (mk ("rock", "Rock",
                        { 1.0f, 0.0f, 0.8f, 0.0f, 0.7f, 0.0f, 0.8f, 0.0f, 0.9f, 0.0f, 0.8f, 0.0f, 0.7f, 0.0f, 0.8f, 0.0f },
                        { 1.0f, 0.0f, 0.6f, 0.0f, 0.6f, 0.0f, 0.6f, 0.0f, 0.9f, 0.0f, 0.6f, 0.0f, 0.6f, 0.0f, 0.6f, 0.0f }, 0.8f, 0.8f, 0.8f, 0.2f, 0.5f, false,
                        "patchbay", "organ", "twin", "sketch", "trombone", "prism"));
        v.push_back (mk ("jazz", "Jazz",
                        { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f },
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.9f, 0.0f, 0.3f, 0.0f, 0.4f, 0.0f, 0.2f, 0.0f, 0.5f, 0.0f }, 0.6f, 0.95f, 1.1f, 0.5f, 0.64f, true,
                        "patchbay", "piano", "twin", "sax", "mutedtrumpet", "piano"));
        v.push_back (mk ("folk", "Folk / Acoustic",
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.2f, 0.0f, 0.9f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.3f, 0.0f },
                        { 1.0f, 0.0f, 0.6f, 0.0f, 0.7f, 0.0f, 0.6f, 0.0f, 0.9f, 0.0f, 0.6f, 0.0f, 0.7f, 0.0f, 0.6f, 0.0f }, 0.9f, 0.9f, 0.6f, 0.15f, 0.5f, false,
                        "patchbay", "piano", "ribbon", "trumpet", "trombone", "piano"));
        v.push_back (mk ("neoclassical", "Neoclassical",
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.6f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f }, 0.95f, 0.98f, 0.55f, 0.15f, 0.5f, false,
                        "patchbay", "piano", "twin", "piano", "piano", "piano"));
        v.push_back (mk ("cinematic", "Cinematic",
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f },
                        { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, 0.98f, 0.98f, 0.45f, 0.1f, 0.5f, false,
                        "patchbay", "piano", "twin", "trumpet", "trombone", "prism"));
        return v;
    }();
    for (auto& s : styles) if (s.id == id) return s;
    return styles[2];
}

// -----------------------------------------------------------------------------
//  The context
// -----------------------------------------------------------------------------
Emotion Ctx::emotionAt (double beat) const
{
    const float pos = (float) juce::jlimit (0.0, 1.0, (beat - start) / juce::jmax (1.0, end - start));
    return dir.at (pos, base);
}

float Ctx::energyAt (double beat) const
{
    float e = 0.6f;
    if (auto* sec = s.sectionAt (beat)) e = sec->energy;
    const float pos = (float) juce::jlimit (0.0, 1.0, (beat - start) / juce::jmax (1.0, end - start));
    return juce::jlimit (0.0f, 1.0f, e + dir.build * (pos - 0.5f));
}

Chord Ctx::chordAt (double beat) const
{
    auto c = s.chordAt (beat);
    if (c.valid()) return c;
    Chord tonic; tonic.root = s.key.tonic; tonic.quality = s.key.minor ? Quality::Minor : Quality::Major;
    return tonic;
}

// -----------------------------------------------------------------------------
//  Instruments, ranges, sounds
// -----------------------------------------------------------------------------
Range rangeFor (const juce::String& instrument, const juce::String& role)
{
    Range r;
    if (role == "bass") r = { 28, 55 };
    else if (role == "chords") r = { 50, 79 };
    else if (role == "pad") r = { 48, 81 };
    else if (role == "arp") r = { 55, 88 };
    else if (role == "counter") r = { 50, 74 };
    else if (role == "piano") r = { 24, 100 };
    else r = { 60, 84 };
    if (instrument == "trumpet" || instrument == "mutedtrumpet") r = role == "counter" ? Range { 58, 76 } : Range { 60, 81 };
    else if (instrument == "trombone") r = role == "bass" ? Range { 36, 55 } : Range { 43, 67 };
    else if (instrument == "sax") r = role == "counter" ? Range { 50, 70 } : Range { 56, 79 };
    if (auto* i = findInstrument (instrument)) { r.low = juce::jmax (r.low, i->low); r.high = juce::jmin (r.high, i->high); }
    if (r.high - r.low < 12) r.high = r.low + 12;
    return r;
}

juce::String presetFor (const juce::String& instrument, const juce::String& role)
{
    juce::StringArray want;
    if (role == "bass") want = { "bass", "sub", "low" };
    else if (role == "chords") want = { "keys", "chord", "stab", "comp", "piano", "organ", "clav", "tine", "jazz" };
    else if (role == "pad") want = { "pad", "string", "warm", "choir", "glass", "lush" };
    else if (role == "arp") want = { "pluck", "arp", "bell", "glass" };
    else if (role == "melody" || role == "counter") want = { "lead", "solo", "sing", "classic", "warm", "mellow" };
    const auto& list = factoryPresets (instrument);
    // arpeggiators that play by themselves would double the notes: avoid them unless it's an arpeggio part
    for (auto& w : want)
        for (auto& p : list)
            if (p.name.containsIgnoreCase (w) && (role == "arp" || ! p.name.containsIgnoreCase ("arp"))) return p.name;
    return {};
}

juce::String choosePart (const Ctx& c)
{
    if (c.r.part != "auto" && c.r.part.isNotEmpty()) return c.r.part;
    if (c.dir.part.isNotEmpty() && ! c.dir.intent.avoids ("part", c.dir.part)) return c.dir.part;
    // a piano asked for (or picked) with a neoclassical or improvising direction: both hands
    {
        const auto inst = c.r.instrument != "auto" ? c.r.instrument : c.dir.instrument;
        if (inst == "piano" && (c.style->id == "neoclassical" || c.improvise || c.s.missing.contains ("harmony") || c.dir.intent.wants ("technique", "runs"))) return "piano";
    }
    const auto& miss = c.s.missing;
    if (auto* inst = findInstrument (c.r.instrument != "auto" ? c.r.instrument : c.dir.instrument))
    {
        for (auto& g : inst->goodFor)
            if ((g == "bass" && miss.contains ("bass")) || (g == "chords" && miss.contains ("harmony")) || (g == "melody" && miss.contains ("melody") && c.s.leadVocalId == 0))
                return g;
        if (inst->goodFor[0] == "melody" && c.s.leadVocalId != 0) return "counter";
        return inst->goodFor[0];
    }
    if (miss.contains ("bass")) return "bass";
    if (miss.contains ("harmony")) return "chords";
    if (miss.contains ("melody") && c.s.leadVocalId == 0) return "melody";
    if (c.s.leadVocalId != 0) return "counter";
    if (miss.contains ("drums")) return "drums";
    return "pad";
}

juce::String chooseInstrument (const Ctx& c, const juce::String& role)
{
    if (c.r.instrument != "auto" && findInstrument (c.r.instrument) != nullptr) return c.r.instrument;
    if (c.r.instrument == "copy") return "copy";
    if (auto* i = findInstrument (c.dir.instrument)) { for (auto& g : i->goodFor) if (g == role) return i->id; }
    const auto& st = *c.style;
    if (role == "bass") return st.bassInst;
    if (role == "chords") return st.chordsInst;
    if (role == "pad") return st.padInst;
    if (role == "arp") return st.arpInst;
    if (role == "counter") return st.counterInst;
    if (role == "drums") return "drums";
    if (role == "piano") return "piano";
    return st.melodyInst;
}

// -----------------------------------------------------------------------------
//  Shared helpers
// -----------------------------------------------------------------------------
namespace
{
    float metric (int step16)   // how strong a sixteenth position is in the bar
    {
        if (step16 % 16 == 0) return 1.0f;
        if (step16 % 8 == 0) return 0.85f;
        if (step16 % 4 == 0) return 0.7f;
        if (step16 % 2 == 0) return 0.45f;
        return 0.25f;
    }

    float grooveAt (const std::vector<float>& g, int step) { return g.empty() ? 0.0f : g[(size_t) (step % (int) g.size())]; }

    // chords sounding over [from, to), clipped, with a made-up progression when the song has none
    std::vector<ChordSpan> chordsIn (Ctx& c, double from, double to)
    {
        std::vector<ChordSpan> out;
        for (auto& sp : c.s.chords)
        {
            const double a = juce::jmax (from, sp.beat), b = juce::jmin (to, sp.beat + sp.length);
            if (b - a > 1.0e-6 && sp.chord.valid())
            {
                // a chord the listening wasn't sure of is played as its plain triad (a wrong seventh hurts more than a missing one)
                Chord ch = sp.chord;
                const bool triadStyle = c.style->id == "latin" || c.style->id == "reggaeton" || c.style->id == "rock" || c.style->id == "folk";
                if (! sp.typed && (sp.confidence < 0.4f || (triadStyle && sp.confidence < 0.75f)))
                {
                    if (ch.quality == Quality::Maj7 || ch.quality == Quality::Dom7) ch.quality = Quality::Major;
                    else if (ch.quality == Quality::Min7) ch.quality = Quality::Minor;
                }
                out.push_back ({ a, b - a, ch, sp.confidence, sp.typed });
            }
        }
        // gaps (no chord recognised): the chord before carries on
        std::vector<ChordSpan> filled;
        double t = from;
        for (auto& sp : out)
        {
            if (sp.beat > t + 1.0e-6)
            {
                Chord prev = filled.empty() ? c.chordAt (t) : filled.back().chord;
                filled.push_back ({ t, sp.beat - t, prev, 0.2f, false });
            }
            filled.push_back (sp);
            t = sp.beat + sp.length;
        }
        if (t < to - 1.0e-6)
        {
            if (filled.empty())
            {
                // nothing to follow: a progression in the key, a bar each (pop I-V-vi-IV, minor i-VI-III-VII, jazz ii-V-I-vi)
                const auto dia = diatonicChords (c.s.key);
                std::vector<int> deg = c.s.key.minor ? std::vector<int> { 0, 5, 2, 6 } : c.style->id == "jazz" ? std::vector<int> { 1, 4, 0, 5 }
                                     : c.style->id == "latin" ? std::vector<int> { 0, 3, 4, 0 } : std::vector<int> { 0, 4, 5, 3 };
                const double barLen = c.bar();
                int k = 0;
                for (double b = from; b < to - 1.0e-6; b += barLen, ++k)
                {
                    Chord ch = dia[(size_t) deg[(size_t) k % deg.size()]];
                    if (c.style->id == "jazz") ch.quality = ch.quality == Quality::Major ? (deg[(size_t) k % deg.size()] == 4 ? Quality::Dom7 : Quality::Maj7) : ch.quality == Quality::Minor ? Quality::Min7 : ch.quality;
                    filled.push_back ({ b, juce::jmin (barLen, to - b), ch, 0.0f, false });
                }
                c.notes.addIfNotAlreadyThere ("The song has no chords to follow here, so it plays a progression in " + c.s.key.name() + ".");
            }
            else filled.push_back ({ t, to - t, filled.back().chord, 0.2f, false });
        }
        return filled;
    }

    // close voicings of a chord near the previous one (as little movement as possible)
    std::vector<int> voice (const Chord& ch, const std::vector<int>& prev, const Range& r, int extensions, int voices, Rng& rng)
    {
        std::vector<int> pcs = ch.pcs();
        if (extensions >= 1 && pcs.size() == 3 && ch.quality != Quality::Dim && ch.quality != Quality::Power && ch.quality != Quality::Sus4)
            pcs.push_back (mod12 (ch.root + (ch.quality == Quality::Minor ? 10 : (ch.quality == Quality::Major && rng.chance (0.5) ? 11 : 9))));   // m7, maj7 or 6
        if (extensions >= 2 && pcs.size() < 5) pcs.push_back (mod12 (ch.root + 2));    // the ninth
        while ((int) pcs.size() > voices) pcs.erase (pcs.begin() + (pcs.size() > 3 ? 2 : 1));   // drop the fifth first
        std::vector<int> best; double bestCost = 1e9;
        const int target = prev.empty() ? r.centre() : [&] { int s = 0; for (int p : prev) s += p; return s / (int) prev.size(); }();
        for (size_t inv = 0; inv < pcs.size(); ++inv)
            for (int base = r.low; base <= r.high; base += 1)
            {
                if (mod12 (base) != pcs[inv]) continue;
                std::vector<int> v { base };
                for (size_t k = 1; k < pcs.size(); ++k)
                {
                    int p = v.back() + 1; while (mod12 (p) != pcs[(inv + k) % pcs.size()]) ++p;
                    v.push_back (p);
                }
                if (v.back() > r.high) continue;
                double cost = 0;
                if (! prev.empty()) for (int p : v) { int d = 99; for (int q : prev) d = juce::jmin (d, std::abs (p - q)); cost += d; }
                for (size_t k = 1; k < v.size(); ++k) if (v[k] - v[k - 1] == 1) cost += 4;   // no semitone rubs inside the voicing
                int mean = 0; for (int p : v) mean += p; mean /= (int) v.size();
                cost += 0.35 * std::abs (mean - target) + 0.15 * std::abs (mean - r.centre());
                if (cost < bestCost) { bestCost = cost; best = v; }
            }
        if (best.empty()) for (int pc : pcs) best.push_back (nearestPitch (pc, r.centre(), r.low, r.high));
        return best;
    }

    // `count` steps of a bar from weights (step 0 kept when asked), sorted
    std::vector<int> pickSteps (std::vector<float> w, int count, Rng& rng, bool keepFirst)
    {
        std::vector<int> out;
        for (auto& x : w) x += (float) rng.range (0.0, 0.12);
        if (keepFirst && ! w.empty()) { out.push_back (0); w[0] = -1; }
        while ((int) out.size() < count)
        {
            int bi = -1; float bv = 0.05f;
            for (int i = 0; i < (int) w.size(); ++i) if (w[(size_t) i] > bv) { bv = w[(size_t) i]; bi = i; }
            if (bi < 0) break;
            out.push_back (bi); w[(size_t) bi] = -1;
        }
        std::sort (out.begin(), out.end());
        return out;
    }

    float velocityAt (Ctx& c, double beat, int step16, const PartParams& pp, float base)
    {
        const auto e = c.emotionAt (beat);
        float v = base + 0.12f * (metric (step16) - 0.5f) * (0.5f + c.expression) + 0.08f * e.arousal + 0.12f * c.dir.dynamics + 0.12f * (c.energyAt (beat) - 0.5f) * c.expression;
        return juce::jlimit (0.15f, 1.0f, v * pp.velocity);
    }

    double articulation (Ctx& c, double styleLength)
    {
        return juce::jlimit (0.25, 1.0, styleLength + 0.3 * c.dir.articulation);
    }
}

void tidy (std::vector<Note>& notes, double from, double to, int low, int high)
{
    std::vector<Note> out;
    for (auto n : notes)
    {
        if (n.start < from - 1.0e-6 || n.start >= to) continue;
        n.pitch = juce::jlimit (low, high, n.pitch);
        n.length = juce::jlimit (0.03, 64.0, juce::jmin (n.length, to - n.start + 2.0));
        n.velocity = juce::jlimit (0.05f, 1.0f, n.velocity);
        out.push_back (n);
    }
    std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    // the same pitch can't sound twice at once: shorten the earlier note
    for (size_t i = 0; i < out.size(); ++i)
        for (size_t j = i + 1; j < out.size() && out[j].start < out[i].start + out[i].length; ++j)
            if (out[j].pitch == out[i].pitch) out[i].length = juce::jmax (0.03, out[j].start - out[i].start - 0.01);
    // and exact duplicates go
    out.erase (std::unique (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.pitch == b.pitch && std::abs (a.start - b.start) < 1.0e-4; }), out.end());
    notes = std::move (out);
}

// -----------------------------------------------------------------------------
//  Bass
// -----------------------------------------------------------------------------
std::vector<Note> playBass (Ctx& c, double from, double to, const Range& rIn, const PartParams& pp)
{
    std::vector<Note> out;
    Range r = rIn; r.low += pp.registerShift; r.high += pp.registerShift;
    Rng rng (pp.seed);
    const auto spans = chordsIn (c, from, to);
    const int steps = c.s.beatsPerBar * 4;
    const auto& st = *c.style;
    int prev = nearestPitch (c.chordAt (from).bassPc(), 40, r.low, r.high);
    for (double bar = std::floor (from / c.bar()) * c.bar(); bar < to - 1.0e-6; bar += c.bar())
    {
        const float energy = c.energyAt (bar);
        const float density = juce::jlimit (0.0f, 1.0f, 0.15f + 0.6f * c.density + 0.15f * (energy - 0.5f) + 0.1f * c.emotionAt (bar).arousal) * pp.density * 2.0f;
        const int count = st.walking ? c.s.beatsPerBar : juce::jlimit (1, steps / 2, (int) std::lround (1 + density * 6));
        std::vector<float> w ((size_t) steps);
        for (int s = 0; s < steps; ++s)
            w[(size_t) s] = st.bass[(size_t) (s % 16)] + 0.6f * grooveAt (c.s.groove.kick, s) + 0.15f * grooveAt (c.s.groove.all, s) + 0.2f * c.dir.syncopation * (s % 4 != 0 ? 1.0f : -0.5f);
        // a chord change inside the bar is always played
        std::vector<int> chosen = pickSteps (w, count, rng, true);
        for (auto& sp : spans)
            if (sp.beat > bar + 1.0e-6 && sp.beat < bar + c.bar() - 1.0e-6)
            {
                const int s = (int) std::lround ((sp.beat - bar) * 4);
                if (std::find (chosen.begin(), chosen.end(), s) == chosen.end()) chosen.push_back (s);
            }
        std::sort (chosen.begin(), chosen.end());
        for (size_t i = 0; i < chosen.size(); ++i)
        {
            const double t = bar + chosen[i] * 0.25;
            if (t < from - 1.0e-6 || t >= to) continue;
            const double next = i + 1 < chosen.size() ? bar + chosen[i + 1] * 0.25 : bar + c.bar();
            const Chord ch = c.chordAt (t);
            const Chord nextCh = c.chordAt (next + 0.01);
            const bool change = t < from + 1.0e-6 || std::abs (c.chordAt (t - 0.01).root - ch.root) > 0 || chosen[i] == 0;
            int pc = ch.bassPc();
            if (! change)
            {
                // fifth, octave, third, or a step leading into the next chord's root
                const double roll = rng.uni();
                const bool beforeChange = nextCh.root != ch.root && next - t <= 1.01;
                if (st.walking)
                {
                    const int beatInBar = (int) std::lround (std::fmod (t, c.bar()));
                    if (beforeChange || beatInBar == c.s.beatsPerBar - 1) pc = mod12 (nextCh.bassPc() + (rng.chance (0.5) ? 1 : -1));   // chromatic approach
                    else { auto tones = ch.pcs(); pc = rng.chance (0.6) ? tones[(size_t) rng.below ((int) tones.size())] : (c.s.key.scale()[(size_t) rng.below (7)]); }
                }
                else if (beforeChange && c.complexity > 0.4f && roll < 0.5) pc = c.s.key.inScale (nextCh.bassPc() - 2) ? mod12 (nextCh.bassPc() - 2) : mod12 (nextCh.bassPc() - 1);
                else if (roll < 0.45) pc = mod12 (ch.root + 7);
                else if (roll < 0.6 && c.complexity > 0.5f) pc = ch.pcs().size() > 1 ? ch.pcs()[1] : ch.root;
                else pc = ch.root;
            }
            int p = nearestPitch (pc, prev, r.low, r.high);
            // octave jumps now and then (on the same pitch class), for movement
            if (! change && pc == ch.root && rng.chance (0.2 + 0.2 * c.complexity) && p + 12 <= r.high) p += 12;
            if (change && p > (r.low + r.high) / 2 + 5 && p - 12 >= r.low) p -= 12;   // downbeats sit low
            Note n; n.pitch = p; n.start = t;
            n.length = juce::jmax (0.1, (next - t) * articulation (c, st.bassLength));
            n.velocity = velocityAt (c, t, chosen[i], pp, change ? 0.78f : 0.68f);
            out.push_back (n);
            prev = p;
        }
    }
    tidy (out, from, to, r.low, r.high);
    return out;
}

// -----------------------------------------------------------------------------
//  Chords and pads
// -----------------------------------------------------------------------------
std::vector<Note> playChords (Ctx& c, double from, double to, const Range& rIn, const PartParams& pp, bool sustained)
{
    std::vector<Note> out;
    Range r = rIn; r.low += pp.registerShift; r.high += pp.registerShift;
    Rng rng (pp.seed);
    const auto spans = chordsIn (c, from, to);
    const auto& st = *c.style;
    const int steps = c.s.beatsPerBar * 4;
    std::vector<int> prev;
    // sevenths and ninths: jazz takes them easily, cumbia, reggaeton, rock and folk mostly stay with triads
    const bool triadStyle = c.style->id == "latin" || c.style->id == "reggaeton" || c.style->id == "rock" || c.style->id == "folk";
    const int ext = juce::jmax (0, (int) std::floor (c.complexity * 2.2f + juce::jmax (0.0f, c.dir.tension) + (c.style->id == "jazz" ? 0.8f : 0.0f)) - (triadStyle ? 1 : 0));
    const int voices = sustained ? 4 : (c.complexity > 0.6f ? 4 : 3);
    if (sustained)
    {
        for (auto& sp : spans)
        {
            auto v = voice (sp.chord, prev, r, ext, voices, rng);
            prev = v;
            for (size_t k = 0; k < v.size(); ++k)
            {
                Note n; n.pitch = v[k]; n.start = sp.beat; n.length = juce::jmax (0.25, sp.length * articulation (c, 0.98));
                n.velocity = velocityAt (c, sp.beat, 0, pp, 0.55f) * (k == 0 ? 1.0f : 0.92f);
                out.push_back (n);
            }
        }
        tidy (out, from, to, r.low, r.high);
        return out;
    }
    for (double bar = std::floor (from / c.bar()) * c.bar(); bar < to - 1.0e-6; bar += c.bar())
    {
        const float energy = c.energyAt (bar);
        const float density = juce::jlimit (0.0f, 1.0f, 0.2f + 0.55f * c.density + 0.2f * (energy - 0.5f)) * pp.density * 2.0f;
        int count = juce::jlimit (1, steps / 2, (int) std::lround (1 + density * 5));
        std::vector<float> w ((size_t) steps);
        for (int s = 0; s < steps; ++s)
            w[(size_t) s] = st.comp[(size_t) (s % 16)] + 0.2f * grooveAt (c.s.groove.all, s) + 0.25f * c.dir.syncopation * (s % 4 != 0 ? 1.0f : -0.5f);
        // off-beat styles (cumbia, house) play every off-beat
        int offbeats = 0; for (int s = 2; s < 16; s += 4) if (st.comp[(size_t) s] >= 0.9f) ++offbeats;
        if (offbeats >= 4) count = juce::jmax (count, c.s.beatsPerBar);
        auto chosen = pickSteps (w, count, rng, st.comp[0] >= 0.9f);
        for (auto& sp : spans)
            if (sp.beat > bar + 1.0e-6 && sp.beat < bar + c.bar() - 1.0e-6)
            {
                const int s = (int) std::lround ((sp.beat - bar) * 4);
                if (std::find (chosen.begin(), chosen.end(), s) == chosen.end()) chosen.push_back (s);
            }
        std::sort (chosen.begin(), chosen.end());
        for (size_t i = 0; i < chosen.size(); ++i)
        {
            const double t = bar + chosen[i] * 0.25;
            if (t < from - 1.0e-6 || t >= to) continue;
            const double next = i + 1 < chosen.size() ? bar + chosen[i + 1] * 0.25 : bar + c.bar();
            // anticipations: an off-beat hit just before a chord change plays the new chord
            const Chord ch = c.chordAt (next - t <= 0.5 && c.chordAt (next + 0.01).root != c.chordAt (t).root && chosen[i] % 4 != 0 ? next + 0.01 : t);
            auto v = voice (ch, prev, r, ext, voices, rng);
            prev = v;
            for (size_t k = 0; k < v.size(); ++k)
            {
                Note n; n.pitch = v[k]; n.start = t;
                n.length = juce::jmax (0.1, (next - t) * articulation (c, st.compLength));
                n.velocity = velocityAt (c, t, chosen[i], pp, 0.62f) * (k + 1 == v.size() ? 1.0f : 0.93f);
                out.push_back (n);
            }
        }
    }
    tidy (out, from, to, r.low, r.high);
    return out;
}

// -----------------------------------------------------------------------------
//  Arpeggio
// -----------------------------------------------------------------------------
std::vector<Note> playArp (Ctx& c, double from, double to, const Range& rIn, const PartParams& pp)
{
    std::vector<Note> out;
    Range r = rIn; r.low += pp.registerShift; r.high += pp.registerShift;
    Rng rng (pp.seed);
    const double step = c.density > 0.55f ? 0.25 : 0.5;
    const int pattern = rng.below (3);   // up, up-down, broken
    std::vector<int> prevVoicing;
    int idx = 0, dirn = 1;
    for (auto& sp : chordsIn (c, from, to))
    {
        auto v = voice (sp.chord, prevVoicing, Range { r.low, r.low + 14 }, (int) (c.complexity * 2), 4, rng);
        prevVoicing = v;
        std::vector<int> tones = v;
        for (int p : v) if (p + 12 <= r.high) tones.push_back (p + 12);
        std::sort (tones.begin(), tones.end());
        for (double t = std::ceil (sp.beat / step - 1.0e-6) * step; t < sp.beat + sp.length - 1.0e-6 && t < to; t += step)
        {
            if ((int) tones.size() == 0) break;
            int k = 0;
            if (pattern == 0) k = idx % (int) tones.size();
            else if (pattern == 1)
            {
                k = juce::jlimit (0, (int) tones.size() - 1, idx);
                idx += dirn; if (idx >= (int) tones.size() - 1 || idx <= 0) dirn = -dirn;
            }
            else k = (idx * 2 + (idx % 2 ? 1 : 0)) % (int) tones.size();
            if (pattern != 1) ++idx;
            Note n; n.pitch = tones[(size_t) k]; n.start = t; n.length = step * articulation (c, 0.8);
            n.velocity = velocityAt (c, t, (int) std::lround (std::fmod (t, c.bar()) * 4), pp, 0.6f);
            out.push_back (n);
        }
    }
    tidy (out, from, to, r.low, r.high);
    return out;
}

// -----------------------------------------------------------------------------
//  Melody and counter-line
// -----------------------------------------------------------------------------
namespace
{
    struct MotifNote { double offset, length; int pitch; float velocity; };
    struct Memory { std::map<juce::String, std::vector<MotifNote>> phrases; };

    float shape (int kind, double t)
    {
        switch (kind)
        {
            case 0: return (float) (std::sin (juce::MathConstants<double>::pi * t) - 0.5);   // arch
            case 1: return (float) (t - 0.5);                                               // rising
            case 2: return (float) (0.5 - t);                                               // falling
            default: return (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * t));   // wave
        }
    }

    // the chord tone (or, on weak positions, the scale tone) nearest a target, close to the previous note
    int pickPitch (Ctx& c, const Chord& ch, double t, int prev, float target, bool strong, const Range& r, Rng& rng, bool& leapPending, int& leapDir)
    {
        const auto& key = c.s.key;
        int best = prev; double bestCost = 1e9;
        for (int p = r.low; p <= r.high; ++p)
        {
            const bool ct = ch.contains (p), sc = key.inScale (p) || ch.contains (p);
            if (strong && ! ct) continue;
            if (! strong && ! sc && ! (c.dir.tension > 0.3f && rng.chance (0.15))) continue;
            const int d = std::abs (p - prev);
            double cost = std::abs (p - target) * 0.55;
            cost += d == 0 ? 2.5 : d <= 2 ? 0.0 : d <= 4 ? 0.6 : d <= 7 ? 1.6 : 6.0;   // steps first, small leaps, rarely big ones
            if (leapPending && (p - prev) * leapDir > 0) cost += 3; // after a leap, step back the other way
            if (! strong && ! ct && std::abs (p - prev) > 2) cost += 2;   // passing notes move by step
            cost += rng.range (0.0, 0.8);
            if (cost < bestCost) { bestCost = cost; best = p; }
        }
        leapPending = std::abs (best - prev) > 4;
        leapDir = best > prev ? 1 : -1;
        return best;
    }
}

std::vector<Note> playMelody (Ctx& c, double from, double to, const Range& rIn, const PartParams& pp, bool counter)
{
    std::vector<Note> out;
    Range r = rIn; r.low += pp.registerShift; r.high += pp.registerShift;
    Rng rng (pp.seed);
    const auto& st = *c.style;
    const double phraseLen = 2.0 * c.bar();
    Memory mem;
    std::map<juce::String, int> phraseIndexInSection;
    int prev = r.centre() + (int) c.dir.registerShift;
    const bool avoidVocal = counter || (c.s.leadVocalId != 0 && c.dir.answerVocal);
    std::vector<int> lastRhythm; double lastGrid = 0;
    for (double p0 = std::floor (from / c.bar()) * c.bar(); p0 < to - 1.0e-6; p0 += phraseLen)
    {
        const double p1 = juce::jmin (to, p0 + phraseLen);
        const auto* sec = c.s.sectionAt (p0);
        const juce::String secKey = sec != nullptr ? sec->label + "@" + juce::String (sec->startBeat) : juce::String ("-");
        const int idx = phraseIndexInSection[secKey]++;
        const juce::String memKey = (sec != nullptr ? sec->label : juce::String ("-")) + ":" + juce::String (idx);
        const auto e = c.emotionAt (p0);
        const float energy = c.energyAt (p0);

        // the same section coming back: the same melody, fitted to its chords
        if (auto it = mem.phrases.find (memKey); it != mem.phrases.end() && ! counter)
        {
            bool lp = false; int ld = 1;
            for (auto& m : it->second)
            {
                const double t = p0 + m.offset;
                if (t < from - 1.0e-6 || t >= p1) continue;
                const Chord ch = c.chordAt (t);
                const bool strong = std::abs (std::fmod (m.offset, 1.0)) < 1.0e-6;
                int pitch = m.pitch;
                if ((strong && ! ch.contains (pitch)) || ! (c.s.key.inScale (pitch) || ch.contains (pitch)))
                    pitch = pickPitch (c, ch, t, prev, (float) m.pitch, strong, r, rng, lp, ld);
                Note n; n.pitch = pitch; n.start = t; n.length = m.length; n.velocity = m.velocity * pp.velocity;
                out.push_back (n); prev = pitch;
            }
            continue;
        }

        // ---- a new phrase: rhythm first ----
        const double beats = p1 - p0;
        float density = st.melodyDensity * (0.7f + c.density) * (1.0f + 0.45f * e.arousal) * (0.8f + 0.5f * energy) * pp.density * 2.0f;
        if (counter) density *= 0.55f;
        density = juce::jlimit (0.2f, 3.0f, density);
        const double grid = c.complexity > 0.62f && ! counter ? 0.25 : 0.5;
        const int slots = (int) std::floor ((beats - 1.0) / grid);   // the last beat breathes
        std::vector<float> w ((size_t) juce::jmax (0, slots));
        for (int k = 0; k < slots; ++k)
        {
            const double t = p0 + k * grid;
            const int step16 = (int) std::lround (std::fmod (t, c.bar()) * 4);
            float wt = metric (step16) + (st.syncopation + 0.3f * c.dir.syncopation) * (step16 % 4 != 0 ? 0.5f : 0.0f) + 0.15f * grooveAt (c.s.groove.all, step16);
            if (avoidVocal) wt *= 1.0f - 0.95f * c.s.vocalAt (t);
            w[(size_t) k] = wt;
        }
        const int count = juce::jlimit (counter ? 1 : 2, juce::jmax (2, slots), (int) std::lround (density * beats * 0.9));
        std::vector<int> picks;
        // the answer of a four-bar period keeps the question's rhythm (a motif heard twice), unless the vocal is in the way
        if (idx % 2 == 1 && ! lastRhythm.empty() && std::abs (lastGrid - grid) < 1.0e-6 && ! avoidVocal) picks = lastRhythm;
        else
        {
            picks = pickSteps (w, count, rng, ! avoidVocal || c.s.vocalAt (p0) < 0.3f);
            // a motif likes pairs: a note often brings its neighbour on the next slot
            if (! avoidVocal && c.complexity > 0.3f)
                for (size_t k = 0; k + 1 < picks.size() && (int) picks.size() < slots; ++k)
                    if (picks[k + 1] - picks[k] >= 3 && rng.chance (0.35)) { picks.insert (picks.begin() + (long) k + 1, picks[k] + 1); ++k; }
        }
        lastRhythm = picks; lastGrid = grid;
        if (picks.empty()) continue;
        // the phrase ends on a longer note
        const int contour = e.valence > 0.25f ? (rng.chance (0.6) ? 0 : 1) : e.valence < -0.25f ? (rng.chance (0.6) ? 2 : 0) : rng.below (4);
        const float amp = 4.0f + 5.0f * juce::jmax (0.0f, e.arousal + 0.5f) + 3.0f * c.complexity;
        const float centre = (float) r.centre() + c.dir.registerShift + 2.5f * e.valence + 2.0f * c.dir.brightness - (counter ? 3.0f : 0.0f) + 3.0f * (energy - 0.5f);
        std::vector<MotifNote> motif;
        bool leapPending = false; int leapDir = 1;
        for (size_t k = 0; k < picks.size(); ++k)
        {
            const double t = p0 + picks[k] * grid;
            const double next = k + 1 < picks.size() ? p0 + picks[k + 1] * grid : p1 - (counter ? 0.0 : 0.5);
            const bool last = k + 1 == picks.size();
            const bool strong = std::abs (std::fmod (t, 1.0)) < 1.0e-6 || k == 0 || last;
            const double tt = (t - p0) / beats;
            const Chord ch = c.chordAt (t);
            int pitch;
            if (last)
            {
                // land on the root or third (the tonic at the end of a four-bar period)
                const bool periodEnd = std::fmod (p1 - std::floor (from / c.bar()) * c.bar(), 2.0 * phraseLen) < 1.0e-6;
                std::vector<int> goals { ch.root, ch.pcs().size() > 1 ? ch.pcs()[1] : ch.root };
                if (periodEnd && ch.contains (c.s.key.tonic)) goals = { c.s.key.tonic };
                pitch = prev; int bd = 99;
                for (int g : goals) { const int p = nearestPitch (g, prev, r.low, r.high); if (std::abs (p - prev) < bd) { bd = std::abs (p - prev); pitch = p; } }
            }
            else pitch = pickPitch (c, ch, t, prev, centre + amp * shape (contour, tt), strong, r, rng, leapPending, leapDir);
            const double len = juce::jmax (grid * 0.5, (next - t) * articulation (c, counter ? 0.95 : 0.85));
            float vel = 0.6f + 0.14f * c.expression * (float) std::sin (juce::MathConstants<double>::pi * tt) + 0.08f * e.arousal + 0.1f * c.dir.dynamics
                        + 0.05f * (metric ((int) std::lround (std::fmod (t, c.bar()) * 4)) - 0.5f) + 0.1f * (energy - 0.5f);
            if (counter) vel -= 0.08f;
            vel = juce::jlimit (0.2f, 1.0f, vel);
            motif.push_back ({ t - p0, last ? juce::jmax (len, 1.0) : len, pitch, vel });
            Note n; n.pitch = pitch; n.start = t; n.length = motif.back().length; n.velocity = vel * pp.velocity;
            out.push_back (n);
            prev = pitch;
        }
        mem.phrases[memKey] = motif;
    }
    tidy (out, from, to, r.low, r.high);
    return out;
}

// -----------------------------------------------------------------------------
//  Lyrics: one note per syllable, stressed syllables on the beats
// -----------------------------------------------------------------------------
std::vector<Note> singLyrics (Ctx& c, double from, double to, const Range& r, const std::vector<Syllable>& syl, juce::StringArray& notes)
{
    std::vector<Note> out;
    if (syl.empty()) return out;
    Rng rng ((juce::uint64) c.r.seed * 31 + 7);
    // lines
    struct Line { std::vector<Syllable> s; juce::String text; bool stanzaEnd = false; int stanza = 0; };
    std::vector<Line> lines;
    for (auto& s : syl)
    {
        if (lines.empty() || lines.back().s.empty() || lines.back().s.back().lineEnd) { lines.push_back ({}); lines.back().stanza = s.stanza; }
        lines.back().s.push_back (s);
        lines.back().text << s.text.trimCharactersAtEnd ("-");
        if (s.wordEnd) lines.back().text << " ";
        lines.back().stanzaEnd = s.stanzaEnd;
    }
    struct Remembered { std::vector<double> offsets, lengths; std::vector<int> pitches; double bars = 2; };
    std::map<juce::String, Remembered> memory;
    double cursor = std::ceil (from / c.bar() - 1.0e-6) * c.bar();
    int prev = r.centre(), placed = 0;
    int linesLeftOut = 0;
    for (size_t li = 0; li < lines.size(); ++li)
    {
        auto& L = lines[li];
        const int n = (int) L.s.size();
        const auto key = L.text.toLowerCase().trim();
        const auto e = c.emotionAt (cursor);
        bool found = false;
        const auto lineEmotion = emotionOfText (L.text, &found);
        const Emotion em = found ? Emotion { 0.5f * (e.valence + lineEmotion.valence), 0.5f * (e.arousal + lineEmotion.arousal), lineEmotion.name } : e;
        // how fast the words go: eighths, sixteenths when there are many or Complexity is high
        double grid = c.complexity > 0.65f ? 0.25 : 0.5;
        double bars = 2;
        auto capacity = [&] (double b, double g) { return (int) std::floor ((b * c.bar() - 1.0) / g); };
        if (n > capacity (bars, grid)) { if (grid > 0.25 && n <= capacity (bars, 0.25)) grid = 0.25; else bars = 4; }
        if (n > capacity (bars, grid)) grid = 0.25;
        if (auto it = memory.find (key); it != memory.end()) bars = it->second.bars;
        if (cursor + bars * c.bar() > to + 1.0e-6) { linesLeftOut = (int) (lines.size() - li); break; }
        const double lineStart = cursor;
        std::vector<double> starts ((size_t) n), lengths ((size_t) n);
        std::vector<int> pitches ((size_t) n);
        if (auto it = memory.find (key); it != memory.end() && (int) it->second.offsets.size() == n)
        {
            // a line heard before (a chorus): the same tune
            for (int i = 0; i < n; ++i) { starts[(size_t) i] = lineStart + it->second.offsets[(size_t) i]; lengths[(size_t) i] = it->second.lengths[(size_t) i]; pitches[(size_t) i] = it->second.pitches[(size_t) i]; }
            for (int i = 0; i < n; ++i)
            {
                const Chord ch = c.chordAt (starts[(size_t) i]);
                const bool strong = L.s[(size_t) i].stressed;
                if ((strong && ! ch.contains (pitches[(size_t) i])) || ! (c.s.key.inScale (pitches[(size_t) i]) || ch.contains (pitches[(size_t) i])))
                {
                    bool lp = false; int ld = 1;
                    pitches[(size_t) i] = pickPitch (c, ch, starts[(size_t) i], i > 0 ? pitches[(size_t) i - 1] : prev, (float) pitches[(size_t) i], strong, r, rng, lp, ld);
                }
            }
        }
        else
        {
            // rhythm: stressed syllables on beats, spread over the line; the others between them; leading
            // unstressed syllables are pickups into the first beat
            const double usable = bars * c.bar() - 1.0;
            std::vector<int> stressIdx;
            for (int i = 0; i < n; ++i) if (L.s[(size_t) i].stressed) stressIdx.push_back (i);
            if (stressIdx.empty()) stressIdx.push_back (n - 1);
            const int k = (int) stressIdx.size();
            std::vector<double> stressBeat ((size_t) k);
            // pickups that can't come before the line (the song's start, or the line before) push the line a beat later
            const double earliest = out.empty() ? from : out.back().start + grid;
            const double pushed = juce::jmax (0.0, std::ceil (earliest + stressIdx[0] * grid - lineStart - 1.0e-6));
            for (int j = 0; j < k; ++j)
            {
                double b = pushed + std::round (j * (usable - pushed) / juce::jmax (1, k));
                if (j > 0) b = juce::jmax (b, stressBeat[(size_t) j - 1] + grid * (stressIdx[(size_t) j] - stressIdx[(size_t) j - 1]));
                stressBeat[(size_t) j] = b;
            }
            // place everything
            int lead = stressIdx[0];
            double t = juce::jmax (lineStart - lead * grid, out.empty() ? from : out.back().start + grid);
            for (int i = 0; i < lead; ++i) { starts[(size_t) i] = t; t += grid; }
            for (int j = 0; j < k; ++j)
            {
                const int si = stressIdx[(size_t) j];
                double sb = lineStart + stressBeat[(size_t) j];
                if (sb < t - 1.0e-6) sb = std::ceil (t / grid - 1.0e-6) * grid;
                starts[(size_t) si] = sb;
                const int nextStress = j + 1 < k ? stressIdx[(size_t) j + 1] : n;
                double u = sb + grid;
                for (int i = si + 1; i < nextStress; ++i) { starts[(size_t) i] = u; u += grid; }
                t = u;
            }
            for (int i = 0; i < n; ++i)
            {
                const double next = i + 1 < n ? starts[(size_t) i + 1] : lineStart + bars * c.bar() - 0.5;
                lengths[(size_t) i] = juce::jmax (grid * 0.6, (next - starts[(size_t) i]) * (i + 1 == n ? 0.95 : 0.9));
            }
            // tune: a contour for the line (questions rise at the end, exclamations reach higher)
            const bool question = L.text.containsChar ('?');
            const bool exclaim = L.text.containsChar ('!');
            const int contour = question ? 1 : em.valence > 0.2f ? 0 : em.valence < -0.2f ? 2 : rng.below (4);
            const float amp = 4.0f + 4.0f * juce::jmax (0.0f, em.arousal + 0.5f) + (exclaim ? 3.0f : 0.0f);
            const float centre = (float) r.centre() + 2.0f * em.valence + c.dir.registerShift + (L.stanza % 2 == 1 ? 2.0f : 0.0f);
            bool lp = false; int ld = 1;
            int pv = prev;
            for (int i = 0; i < n; ++i)
            {
                const double tt = n > 1 ? (double) i / (n - 1) : 0.5;
                const Chord ch = c.chordAt (starts[(size_t) i]);
                int p;
                if (i + 1 == n)
                {
                    const bool end = L.stanzaEnd || li + 1 == lines.size();
                    std::vector<int> goals = end && ch.contains (c.s.key.tonic) ? std::vector<int> { c.s.key.tonic } : std::vector<int> { ch.root, ch.pcs().size() > 1 ? ch.pcs()[1] : ch.root };
                    if (question) goals = { ch.pcs().size() > 2 ? ch.pcs()[2] : ch.root, ch.pcs().size() > 1 ? ch.pcs()[1] : ch.root };
                    p = pv; int bd = 99;
                    for (int g : goals) { const int q = nearestPitch (g, pv + (question ? 2 : 0), r.low, r.high); if (std::abs (q - pv) < bd) { bd = std::abs (q - pv); p = q; } }
                }
                else p = pickPitch (c, ch, starts[(size_t) i], pv, centre + amp * shape (contour, tt), L.s[(size_t) i].stressed, r, rng, lp, ld);
                pitches[(size_t) i] = p; pv = p;
            }
            Remembered rem; rem.bars = bars;
            for (int i = 0; i < n; ++i) { rem.offsets.push_back (starts[(size_t) i] - lineStart); rem.lengths.push_back (lengths[(size_t) i]); rem.pitches.push_back (pitches[(size_t) i]); }
            memory[key] = rem;
        }
        for (int i = 0; i < n; ++i)
        {
            Note nt; nt.pitch = pitches[(size_t) i]; nt.start = starts[(size_t) i]; nt.length = lengths[(size_t) i];
            const bool stressed = L.s[(size_t) i].stressed;
            nt.velocity = juce::jlimit (0.25f, 1.0f, 0.6f + (stressed ? 0.12f : 0.0f) * (0.5f + c.expression) + 0.08f * em.arousal + 0.1f * c.dir.dynamics);
            nt.lyric = L.s[(size_t) i].text;
            out.push_back (nt);
            prev = nt.pitch;
        }
        placed += n;
        cursor = lineStart + bars * c.bar();
        // a new verse starts on the next four-bar line
        if (L.stanzaEnd) cursor = std::ceil ((cursor - from) / (4.0 * c.bar()) - 1.0e-6) * 4.0 * c.bar() + from;
    }
    if (linesLeftOut > 0) notes.add (juce::String (linesLeftOut) + " line" + (linesLeftOut == 1 ? " didn't" : "s didn't") + " fit in the chosen part of the song and " + (linesLeftOut == 1 ? "was" : "were") + " left out.");
    juce::ignoreUnused (placed);
    tidy (out, from, to + 4.0, r.low, r.high);
    return out;
}

// -----------------------------------------------------------------------------
//  Drums (General MIDI notes)
// -----------------------------------------------------------------------------
std::vector<Note> playDrums (Ctx& c, double from, double to, const PartParams& pp)
{
    std::vector<Note> out;
    Rng rng (pp.seed);
    const auto id = c.style->id;
    const bool layer = ! c.s.missing.contains ("drums");   // the song has drums: add percussion around them instead
    struct Pat { std::vector<int> kick, snare, hat, open, perc; int snareNote = 38, hatNote = 42, percNote = 70; };
    Pat p;
    if (id == "reggaeton") p = { { 0, 4, 8, 12 }, { 3, 6, 11, 14 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, {}, {}, 38, 42, 70 };
    else if (id == "latin") p = { { 0, 8 }, { 4, 12 }, {}, {}, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, 37, 42, 70 };
    else if (id == "electronic") p = { { 0, 4, 8, 12 }, { 4, 12 }, { 0, 4, 8, 12 }, { 2, 6, 10, 14 }, {}, 39, 42, 70 };
    else if (id == "hiphop") p = { { 0, 7, 10 }, { 4, 12 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, {}, {}, 38, 42, 70 };
    else if (id == "jazz") p = { { 0 }, {}, { 0, 4, 6, 8, 12, 14 }, {}, { 4, 12 }, 38, 51, 44 };
    else if (id == "folk") p = { { 0, 8 }, { 4, 12 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, {}, {}, 37, 42, 70 };
    else if (id == "cinematic") p = { { 0, 8 }, {}, {}, {}, { 0, 6, 8, 14 }, 38, 42, 47 };
    else p = { { 0, 8, 10 }, { 4, 12 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, {}, {}, 38, 42, 70 };
    if (layer)
    {
        // percussion that answers the song's own groove: shaker on the sixteenths, congas where the groove is strong
        p = { {}, {}, {}, {}, {}, 38, 42, 70 };
        for (int s = 0; s < 16; ++s) if (grooveAt (c.s.groove.all, s) < 0.6f || s % 2 == 1) p.perc.push_back (s);
        c.notes.addIfNotAlreadyThere ("The song already has drums: this is a percussion layer around them (shaker and congas).");
    }
    const int steps = c.s.beatsPerBar * 4;
    int barIndex = 0;
    for (double bar = std::floor (from / c.bar()) * c.bar(); bar < to - 1.0e-6; bar += c.bar(), ++barIndex)
    {
        const float energy = c.energyAt (bar);
        const bool fillBar = (barIndex % 4 == 3) && c.complexity > 0.3f;
        auto add = [&] (int pitch, int step, float vel, double len = 0.2)
        {
            if (step >= steps) return;
            const double t = bar + step * 0.25;
            if (t < from - 1.0e-6 || t >= to) return;
            Note n; n.pitch = pitch; n.start = t; n.length = len;
            n.velocity = juce::jlimit (0.1f, 1.0f, (vel + 0.1f * (energy - 0.5f) + 0.1f * c.dir.dynamics) * pp.velocity);
            out.push_back (n);
        };
        for (int s : p.kick) add (36, s, s == 0 ? 0.95f : 0.85f);
        for (int s : p.snare) if (! (fillBar && s >= steps - 4)) add (p.snareNote, s, 0.85f);
        const bool sixteenths = c.density > 0.65f && energy > 0.5f;
        if (! p.hat.empty())
            for (int s = 0; s < steps; s += sixteenths && p.hatNote == 42 ? 1 : 1)
            {
                const bool inPat = std::find (p.hat.begin(), p.hat.end(), s % 16) != p.hat.end();
                if (! inPat && ! (sixteenths && p.hatNote == 42)) continue;
                add (p.hatNote, s, s % 4 == 0 ? 0.7f : (s % 2 == 0 ? 0.55f : 0.38f), 0.1);
            }
        for (int s : p.open) add (46, s, 0.6f, 0.4);
        for (int s : p.perc)
        {
            const float accent = grooveAt (c.s.groove.all, s);
            if (layer && rng.chance (0.25 * (1.0 - c.density))) continue;
            add (p.percNote, s, 0.35f + 0.3f * accent, 0.1);
        }
        if (layer && c.complexity > 0.35f)
            for (int s : { 6, 7, 14 }) if (rng.chance (0.5 + 0.4 * c.complexity)) add (s == 14 ? 63 : 64, s, 0.55f, 0.2);   // conga open / low
        // ghost notes
        if (! layer && c.complexity > 0.45f)
            for (int s = 1; s < steps; s += 2) if (rng.chance (0.12 * c.complexity)) add (38, s, 0.22f, 0.1);
        // a fill into the next phrase
        if (fillBar && ! layer)
        {
            const int toms[] { 50, 48, 47, 45, 43, 41 };
            for (int s = steps - 4; s < steps; ++s) add (rng.chance (0.5) ? 38 : toms[(size_t) rng.below (6)], s, 0.6f + 0.08f * (s - steps + 4));
        }
    }
    tidy (out, from, to, 35, 81);
    return out;
}

std::vector<ChordSpan> chordSpans (Ctx& c, double from, double to) { return chordsIn (c, from, to); }

// melodies and counter-lines: phrases of different lengths, motifs developed from memory (LcsPhrase.cpp)
static std::vector<Note> playLine (Ctx& c, double from, double to, const Range& r, const PartParams& pp, bool counter)
{
    Rng rng (pp.seed * 13 + 3);
    auto plan = planPhrases (c, from, to, rng);
    MotifMemory mem;
    LineOptions o;
    o.range = r; o.counter = counter; o.avoidVocal = counter || (c.s.leadVocalId != 0 && c.dir.answerVocal);
    o.velocity = pp.velocity; o.densityScale = 0.6f + 0.8f * pp.density; o.seed = pp.seed; o.registerShift = pp.registerShift;
    auto res = composeLine (c, from, to, o, plan, mem);
    juce::StringArray ops; for (auto& [op, n] : mem.opsUsed) if (op.isNotEmpty()) ops.add (op);
    if (! ops.isEmpty()) c.notes.addIfNotAlreadyThere ("The melody develops its ideas by " + ops.joinIntoString (", ") + (c.improvise ? "; improvising, no phrase comes back as it was." : "."));
    return res.notes;
}

std::vector<Note> playRole (Ctx& c, const juce::String& role, double from, double to, const Range& r, const PartParams& pp)
{
    if (role == "bass") return playBass (c, from, to, r, pp);
    if (role == "chords") return playChords (c, from, to, r, pp, false);
    if (role == "pad") return playChords (c, from, to, r, pp, true);
    if (role == "arp") return composeArp (c, from, to, r, pp);
    if (role == "counter") return playLine (c, from, to, r, pp, true);
    if (role == "drums") return playDrums (c, from, to, pp);
    if (role == "piano") { juce::StringArray story; auto n = playPiano (c, from, to, pp, story); for (auto& s : story) c.notes.addIfNotAlreadyThere (s); return n; }
    return playLine (c, from, to, r, pp, false);
}

}
