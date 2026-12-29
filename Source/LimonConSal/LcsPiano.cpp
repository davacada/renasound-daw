#include "LcsMusic.h"

// =============================================================================
//  limón con sal. — the two-handed piano
//
//  The left hand chooses a texture bar by bar from the intensity of the moment and
//  what the direction asks for:
//    calm      a bass note with an open fifth or tenth, held like a pedal
//    flowing   broken chords in eighths (bass, fifth, tenth...), each bar's path new
//    moving    sixteenth sweeps over an octave and a half, up and back
//    climax    wide sweeps over two octaves and more, the bass doubled in octaves
//    block     chords on the beats (when asked, or when broken chords are refused)
//  The right hand plays the melody from the phrase composer (motifs, development,
//  cadences, runs into the next phrase) with an inner voice under it (thirds and
//  sixths on long notes, or an independent line in contrary motion), rolled chords
//  at phrase openings when it's intense, and octaves at the climax.
//  Notes are held as a sustain pedal would hold them, until the harmony moves.
//  The hands stay playable: no more than five notes and an octave (right hand) or a
//  tenth (left hand) at once.
// =============================================================================
namespace rs::lcs
{

namespace
{
    struct Bar { double start, end; Chord chord; Chord next; float intensity; };

    // the left hand's tones for a broken chord: bass, fifth, then the upper tones (third and colours an octave up)
    // the left hand stays at or below middle C, the right hand above it (the split the checks use too)
    constexpr int lhTop = 60, rhBottom = 61;

    std::vector<int> brokenTones (const Chord& ch, int bassPitch, int span, bool colours)
    {
        std::vector<int> t { bassPitch };
        std::vector<int> pcs = colours ? ch.colourPcs() : ch.pcs();
        for (int p = bassPitch + 5; p <= juce::jmin (lhTop, bassPitch + span); ++p)
            for (int pc : pcs)
                if (mod12 (p) == pc && p - t.back() >= 3) { t.push_back (p); break; }
        return t;
    }
}

std::vector<Note> playPiano (Ctx& c, double from, double to, const PartParams& pp, juce::StringArray& story)
{
    std::vector<Note> out;
    Rng rng (pp.seed * 31 + 7);
    const auto& in = c.dir.intent;
    const bool avoidRepeat = c.improvise || in.avoids ("technique", "repetition");
    const bool noBroken = in.avoids ("technique", "arpeggio") || in.avoids ("technique", "broken-chords");
    const bool blocks = in.wants ("technique", "block-chords") || noBroken;
    const bool counterpoint = in.wants ("technique", "counterpoint") || c.complexity > 0.6f;
    const bool octaves = in.wants ("technique", "octaves") && ! in.avoids ("technique", "octaves");
    const bool colours = c.complexity > 0.3f;

    // ---- the plan and the right hand's melody ----
    auto plan = planPhrases (c, from, to, rng);
    MotifMemory mem;
    LineOptions o;
    o.range = { 64 + (int) c.dir.registerShift, 88 + (int) c.dir.registerShift };   // (runs may climb higher)
    o.forPiano = true; o.seed = pp.seed * 3 + 1; o.densityScale = 0.8f * (0.6f + 0.8f * pp.density); o.velocity = pp.velocity;
    auto line = composeLine (c, from, to, o, plan, mem);

    // ---- the bars ----
    std::vector<Bar> bars;
    for (auto& sp : chordSpans (c, from, to))
        for (double b0 = sp.beat; b0 < sp.beat + sp.length - 1.0e-6; b0 += c.bar())
        {
            const double b1 = juce::jmin (sp.beat + sp.length, std::floor (b0 / c.bar() + 1.0 + 1.0e-9) * c.bar());
            bars.push_back ({ b0, b1, sp.chord, c.chordAt (b1 + 0.01), c.intensityAt (b0) });
            b0 = b1 - c.bar();   // (the loop adds a bar)
        }

    // ---- left hand ----
    juce::StringArray textures;
    juce::String lastPath, lastPath2;
    int lastBass = 40;
    for (size_t bi = 0; bi < bars.size(); ++bi)
    {
        const auto& b = bars[bi];
        const double len = b.end - b.start;
        if (len < 0.25) continue;
        const float i = b.intensity;
        // the bass: the chord's bass note in the low octave, moving as little as it can
        int bass = nearestPitch (b.chord.bassPc(), lastBass, 31, 50);
        lastBass = bass;
        juce::String tex = blocks && (noBroken || rng.chance (0.5)) ? "block" : i < 0.3f ? "calm" : i < 0.55f ? "flowing" : i < 0.8f ? "moving" : "climax";
        textures.add (tex);
        auto add = [&] (int p, double at, double l, float v) { if (at < b.end - 1.0e-6 && at >= from - 1.0e-6) { Note n; n.pitch = juce::jlimit (21, 108, p); n.start = at; n.length = juce::jmax (0.05, l); n.velocity = juce::jlimit (0.12f, 0.95f, v * pp.velocity); out.push_back (n); } };
        const float vBass = 0.42f + 0.35f * i, vUp = 0.3f + 0.3f * i;
        if (tex == "calm")
        {
            // a bass note and an open fifth or tenth, slightly rolled; sometimes a soft answer on the third beat
            add (bass, b.start, len, vBass);
            const int upper = rng.chance (0.5) ? bass + 7 : nearestChordTone (b.chord, bass + 15, false, bass + 12, juce::jmin (lhTop, bass + 17));
            add (juce::jmin (upper, lhTop), b.start + 0.06, len - 0.06, vUp);
            if (len >= 3 && rng.chance (0.45)) add (juce::jmin (lhTop, nearestChordTone (b.chord, bass + 19, colours, bass + 14, juce::jmin (lhTop, bass + 24))), b.start + 2, len - 2, vUp * 0.9f);
            continue;
        }
        if (tex == "block")
        {
            add (bass, b.start, len, vBass);
            auto chordTones = brokenTones (b.chord, bass + 12, 11, colours);
            for (double at = b.start; at < b.end - 1.0e-6; at += (i > 0.6f ? 1.0 : 2.0))
                for (size_t k = 0; k < juce::jmin ((size_t) 4, chordTones.size()); ++k) add (chordTones[k], at + 0.015 * (double) k, juce::jmin (1.9, b.end - at), vUp);
            continue;
        }
        // broken chords and sweeps: a new path each bar when repetition is to be avoided
        const int span = tex == "flowing" ? 19 : tex == "moving" ? 24 : 31;
        auto tones = brokenTones (b.chord, bass, span, colours);
        if (tones.size() < 3) tones = { bass, bass + 7, bass + 12 };
        const double rate = tex == "flowing" ? (c.density > 0.6f ? 0.25 : 0.5) : (tex == "climax" && c.complexity > 0.65f ? 1.0 / 6.0 : 0.25);
        static const char* paths[] { "rise", "risefall", "wave", "skip", "turn" };
        juce::String path;
        for (int tries = 0; tries < 8; ++tries)
        {
            path = paths[rng.below (5)];
            if (! avoidRepeat || (path != lastPath && path != lastPath2)) break;
        }
        lastPath2 = lastPath; lastPath = path;
        const int n = (int) std::round (len / rate);
        const int T = (int) tones.size();
        int pos = 0, dir = 1;
        for (int k = 0; k < n; ++k)
        {
            const double at = b.start + k * rate;
            const int p = tones[(size_t) juce::jlimit (0, T - 1, pos)];
            // held like a pedal: the bass for the bar, the rest for a beat or two
            const double hold = pos == 0 ? b.end - at : juce::jmin (b.end - at, rate * (tex == "flowing" ? 3.0 : 2.0));
            float v = (pos == 0 ? vBass : vUp) + (k == 0 ? 0.06f : 0.0f) + (pos == T - 1 ? 0.04f : 0.0f);
            add (p, at, hold, v);
            if (tex == "climax" && k == 0) add (bass - 12 >= 24 ? bass - 12 : bass, at, b.end - at, vBass);   // octave bass at the climax
            // the path
            if (path == "rise") { pos += 1; if (pos >= T) pos = 1; }
            else if (path == "risefall") { pos += dir; if (pos >= T - 1 || pos <= 0) dir = -dir; }
            else if (path == "wave") { pos += (k % 3 == 2) ? -1 : 1; if (pos >= T) pos = T - 2; if (pos < 0) pos = 1; }
            else if (path == "skip") { pos += 2; if (pos >= T) pos = (pos % 2 == 0) ? 1 : 0; }
            else { pos += (k % 4 == 3) ? -2 : 1; if (pos >= T) pos = T - 3; if (pos < 0) pos = 0; }
            pos = juce::jlimit (0, T - 1, pos);
        }
    }

    // ---- right hand: the melody, an inner voice, rolled chords, octaves ----
    int inner = 64;
    int lastMel = 76;
    for (size_t k = 0; k < line.notes.size(); ++k)
    {
        auto m = line.notes[k];
        out.push_back (m);
        const float i = c.intensityAt (m.start);
        const Chord ch = c.chordAt (m.start);
        const bool strong = isStrongBeat (m.start, c.bar());
        // the opening of an intense phrase: a rolled chord under the melody (within an octave)
        const bool phraseStart = k == 0 || line.phraseOf[k] != line.phraseOf[k - 1];
        if (phraseStart && i > 0.5f && m.length >= 0.75)
        {
            int below = m.pitch;
            for (int v = 0; v < (i > 0.75f ? 3 : 2); ++v)
            {
                below = nearestChordTone (ch, below - 3, colours, m.pitch - 12, below - 2);
                if (below <= m.pitch - 12 || below < rhBottom || mod12 (below) == mod12 (m.pitch)) break;
                Note x = m; x.pitch = below; x.start = m.start - 0.03 * (v + 1); x.velocity = m.velocity * 0.7f; out.push_back (x);
            }
        }
        // an inner voice: thirds and sixths on long notes, or its own line in contrary motion
        else if (m.length >= 0.75 && strong && m.pitch - 3 >= rhBottom)
        {
            // the candidates: chord tones a third to a sixth below the melody, never its octave
            std::vector<int> cands;
            for (int q = m.pitch - 9; q <= m.pitch - 3; ++q)
                if (q >= rhBottom && mod12 (q) != mod12 (m.pitch) && (colours ? ch.containsColour (q) : ch.contains (q))) cands.push_back (q);
            int p = -1;
            if (! cands.empty())
            {
                // in contrary motion to the melody (counterpoint), or simply the nearest third or sixth
                const int dirMel = m.pitch - lastMel;
                const int want = counterpoint ? inner + (dirMel > 0 ? -2 : dirMel < 0 ? 2 : 0) : m.pitch - (rng.chance (0.5) ? 3 : 8);
                p = cands.front();
                for (int q : cands) if (std::abs (q - want) < std::abs (p - want)) p = q;
            }
            if (p > 0)
            {
                Note x = m; x.pitch = p; x.start = m.start + 0.02; x.velocity = m.velocity * 0.62f; x.length = m.length * 0.95;
                out.push_back (x);
                inner = p;
            }
        }
        // octaves at the climax
        if ((octaves || (i > 0.85f && c.complexity > 0.55f && ! in.avoids ("technique", "octaves"))) && strong && m.pitch - 12 >= 55)
        {
            Note x = m; x.pitch = m.pitch - 12; x.velocity = m.velocity * 0.8f; out.push_back (x);
        }
        lastMel = m.pitch;
    }

    // ---- the end: the last chord, held ----
    if (! bars.empty())
    {
        const auto& last = bars.back();
        const double at = juce::jmax (last.start, to - juce::jmin (4.0, to - last.start));
        const bool hasEnd = std::any_of (out.begin(), out.end(), [&] (const Note& n) { return n.start >= to - 0.5 && n.pitch >= 60; });
        if (! hasEnd && to - at >= 1.0)
        {
            const int top = nearestChordTone (last.chord, lastMel, false, 64, 84);
            for (int p : { top, nearestChordTone (last.chord, top - 4, true, top - 9, top - 3) })
            { Note x; x.pitch = p; x.start = to - 2.0; x.length = 2.0; x.velocity = 0.4f; out.push_back (x); }
        }
    }

    // ---- the story ----
    {
        juce::StringArray parts;
        juce::String cur; int startBar = 0;
        auto flush = [&] (int endBar)
        {
            if (cur.isEmpty()) return;
            const auto label = cur == "calm" ? "a held bass with open fifths and tenths" : cur == "flowing" ? "flowing broken chords" : cur == "moving" ? "sixteenth sweeps"
                             : cur == "climax" ? "wide sweeps with octave bass" : "block chords";
            parts.add ("bars " + juce::String (startBar + 1) + "-" + juce::String (endBar) + " " + label);
        };
        for (int k = 0; k < textures.size(); ++k)
            if (textures[k] != cur) { flush ((int) (bars[(size_t) k].start / c.bar())); cur = textures[k]; startBar = (int) (bars[(size_t) k].start / c.bar()); }
        flush ((int) std::ceil (to / c.bar()));
        story.add ("Left hand: " + parts.joinIntoString ("; ") + ".");
        juce::StringArray ops;
        for (auto& [op, n] : mem.opsUsed) if (op.isNotEmpty()) ops.add (op + (n > 1 ? " x" + juce::String (n) : juce::String()));
        story.add ("Right hand: a melody in " + juce::String ((int) plan.size()) + " phrases of different lengths, developed by " + (ops.isEmpty() ? juce::String ("new ideas") : ops.joinIntoString (", "))
                   + (counterpoint ? ", with an inner voice in contrary motion" : ", with thirds and sixths under its long notes") + ".");
        for (auto& s : line.story) if (s.contains ("run")) { story.add ("Runs: " + s + "."); break; }
    }
    return out;
}

}
