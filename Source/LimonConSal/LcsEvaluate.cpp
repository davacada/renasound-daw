#include "LcsMusic.h"

// =============================================================================
//  limón con sal. — listening back before anything is offered
//
//  Every performance (from any provider) is checked part by part:
//    rhythm         onsets on the song's grid (sixteenths, triplets, sextuplets)
//    repetition     bars played again note for note (stricter when improvising or
//                   when the direction asked to avoid repetition)
//    harmony        strong-beat notes belong to the chord (its colours count);
//                   others are in the key or lead by step to a chord tone
//    independence   between the top line and the bass: contrary and oblique motion,
//                   no parallel fifths or octaves
//    playability    per hand: at most five notes and an octave (right hand) or a
//                   tenth (left) at once; one note at a time on wind instruments
//    development    how many different bars, how the register and density move
//    dynamics       how much the velocity varies, bar to bar and note to note
//    compliance     what the direction asked for and against, where it can be measured
//  The scores are 0..1. A performance that falls short is refined: the local
//  musician plays several candidates and keeps the best, and fixes what can be
//  fixed in place (unplayable chords, unresolved clashes, literal repeats).
// =============================================================================
namespace rs::lcs
{

namespace
{
    bool isPianoLike (const Part& p) { return p.instrument == "piano" || p.role == "piano"; }
    bool isWind (const juce::String& i) { return i == "trumpet" || i == "mutedtrumpet" || i == "trombone" || i == "sax"; }
    // how far an onset is from the nearest sixteenth or sextuplet (which covers eighth triplets too)
    double onGrid (double t)
    {
        auto d = [t] (double g) { return std::abs (t / g - std::round (t / g)) * g; };
        return juce::jmin (d (1.0 / 16.0), d (1.0 / 6.0));
    }

    std::map<int, std::vector<const Note*>> byBar (const std::vector<Note>& notes, double bpb)
    {
        std::map<int, std::vector<const Note*>> m;
        for (auto& n : notes) m[(int) std::floor (n.start / bpb + 1.0e-9)].push_back (&n);
        return m;
    }
    juce::String barSignature (const std::vector<const Note*>& v, double barStart, bool relative)
    {
        std::vector<std::pair<int, int>> s;
        const int ref = relative && ! v.empty() ? v.front()->pitch : 0;
        for (auto* n : v) s.push_back ({ (int) std::round ((n->start - barStart) * 48.0), n->pitch - ref });
        std::sort (s.begin(), s.end());
        juce::String out;
        for (auto& [t, p] : s) out << t << "," << p << ";";
        return out;
    }
    // notes starting together (within 0.06 beats): one "moment"
    std::vector<std::vector<const Note*>> moments (const std::vector<Note>& notes)
    {
        std::vector<const Note*> v; for (auto& n : notes) v.push_back (&n);
        std::sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->start < b->start; });
        std::vector<std::vector<const Note*>> out;
        for (auto* n : v)
        {
            if (out.empty() || n->start - out.back().front()->start > 0.06) out.push_back ({});
            out.back().push_back (n);
        }
        return out;
    }
}

juce::var Evaluation::toVar() const
{
    auto* o = new juce::DynamicObject();
    auto r = [] (float x) { return std::round (x * 100.0f) / 100.0f; };
    o->setProperty ("rhythm", r (rhythm)); o->setProperty ("repetition", r (repetition)); o->setProperty ("harmony", r (harmony));
    o->setProperty ("independence", r (independence)); o->setProperty ("playability", r (playability)); o->setProperty ("development", r (development));
    o->setProperty ("dynamics", r (dynamics)); o->setProperty ("compliance", r (compliance)); o->setProperty ("overall", r (overall));
    juce::Array<juce::var> p; for (auto& s : problems) p.add (s);
    o->setProperty ("problems", p);
    return juce::var (o);
}

juce::String Evaluation::summary() const
{
    auto pc = [] (float x) { return juce::String (juce::roundToInt (x * 100)) + "%"; };
    return "rhythm " + pc (rhythm) + ", variety " + pc (repetition) + ", harmony " + pc (harmony) + ", independence " + pc (independence)
           + ", playability " + pc (playability) + ", development " + pc (development) + ", dynamics " + pc (dynamics) + ", direction " + pc (compliance);
}

bool Evaluation::needsRefinement() const
{
    return overall < 0.8f || harmony < 0.6f || playability < 0.75f || compliance < 0.7f || repetition < 0.6f;
}

Evaluation evaluate (const Session& s, const Intent& in, const Part& part, bool improvise, bool humanTiming)
{
    Evaluation e;
    const auto& notes = part.notes;
    if (notes.empty()) { e.overall = 0; e.problems.add ("no notes"); return e; }
    const double bpb = juce::jmax (1, s.beatsPerBar);
    const bool drums = part.role == "drums" || part.instrument == "drums";
    const bool piano = isPianoLike (part);
    const bool lineLike = part.role == "melody" || part.role == "counter" || part.role == "arp" || piano;
    const auto ms = moments (notes);

    // ---- rhythm (a humanised part is meant to be off the grid) ----
    if (! humanTiming)
    {
        int ok = 0;
        for (auto& m : ms) { bool any = false; for (auto* n : m) any = any || onGrid (n->start) < 0.012; ok += any ? 1 : 0; }
        e.rhythm = (float) ok / (float) ms.size();
        if (e.rhythm < 0.9f) e.problems.add (juce::String (juce::roundToInt ((1 - e.rhythm) * 100)) + "% of the onsets are off the grid");
    }
    // ---- repetition ----
    const auto bars = byBar (notes, bpb);
    {
        std::map<juce::String, int> seen;
        int dup = 0, consecutive = 0, total = 0; juce::String prev;
        for (auto& [b, v] : bars)
        {
            if (v.empty()) continue;
            ++total;
            const auto sig = barSignature (v, b * bpb, false);
            if (seen[sig]++ > 0) ++dup;
            if (sig == prev) ++consecutive;
            prev = sig;
        }
        const bool strict = improvise || in.avoids ("technique", "repetition");
        const float allowed = drums ? 1.0f : strict ? 0.04f : lineLike ? 0.3f : 0.7f;
        const float frac = total > 0 ? (float) dup / (float) total : 0.0f;
        e.repetition = juce::jlimit (0.0f, 1.0f, 1.0f - 2.5f * juce::jmax (0.0f, frac - allowed) - (strict && ! drums ? 0.1f * (float) consecutive : 0.0f));
        if (e.repetition < 0.85f) e.problems.add (juce::String (dup) + " of " + juce::String (total) + " bars repeat an earlier bar note for note");
    }
    // ---- harmony ----
    if (! drums)
    {
        int strong = 0, strongOk = 0, all = 0, allOk = 0;
        std::vector<const Note*> sorted; for (auto& n : notes) sorted.push_back (&n);
        std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->start < b->start; });
        for (size_t i = 0; i < sorted.size(); ++i)
        {
            const auto* n = sorted[i];
            const Chord ch = s.chordAt (n->start + 0.01);
            const bool tone = ! ch.valid() || ch.containsColour (n->pitch);
            ++all;
            if (tone || s.key.inScale (n->pitch)) ++allOk;
            if (std::abs (std::fmod (n->start, 1.0)) < 0.02 && n->length >= 0.2)
            {
                ++strong;
                // an appoggiatura or suspension resolving by step to a chord tone counts
                bool resolves = false;
                for (size_t j = i + 1; j < sorted.size() && sorted[j]->start < n->start + 2.0; ++j)
                    if (std::abs (sorted[j]->pitch - n->pitch) <= 2 && sorted[j]->pitch != n->pitch) { resolves = ch.containsColour (sorted[j]->pitch); break; }
                if (tone || resolves) ++strongOk;
            }
        }
        e.harmony = 0.7f * (strong > 0 ? (float) strongOk / (float) strong : 1.0f) + 0.3f * (float) allOk / (float) juce::jmax (1, all);
        if (e.harmony < 0.85f) e.problems.add ("some strong-beat notes clash with the chord");
    }
    // ---- independence (top line against the bass) ----
    if (piano || part.role == "chords" || part.role == "pad")
    {
        int good = 0, moves = 0, parallels = 0;
        int pTop = -1, pBass = -1;
        for (auto& m : ms)
        {
            int top = 0, bot = 127;
            for (auto* n : m) { top = juce::jmax (top, n->pitch); bot = juce::jmin (bot, n->pitch); }
            if (m.size() < 2 && piano) { if (top >= 60) { if (pTop >= 0 && top != pTop) { ++moves; ++good; } pTop = top; } else pBass = bot; continue; }   // oblique: one voice moves
            if (pTop >= 0 && pBass >= 0 && (top != pTop || bot != pBass))
            {
                ++moves;
                const int dt = top - pTop, db = bot - pBass;
                if (dt == 0 || db == 0 || (dt > 0) != (db > 0)) ++good;
                const int iv = mod12 (top - bot), piv = mod12 (pTop - pBass);
                if (dt != 0 && db != 0 && (dt > 0) == (db > 0) && iv == piv && (iv == 7 || iv == 0)) ++parallels;
            }
            pTop = top; pBass = bot;
        }
        e.independence = juce::jlimit (0.0f, 1.0f, (moves > 0 ? 0.35f + 0.65f * (float) good / (float) moves : 1.0f) - 0.03f * (float) parallels);
        if (parallels > 2) e.problems.add (juce::String (parallels) + " parallel fifths or octaves between the outer voices");
    }
    // ---- playability ----
    {
        int bad = 0;
        if (piano)
            for (auto& m : ms)
            {
                std::vector<int> rh, lh;
                for (auto* n : m) (n->pitch > 60 ? rh : lh).push_back (n->pitch);   // the piano composer's split: left hand up to middle C
                auto span = [] (const std::vector<int>& v) { return v.empty() ? 0 : *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end()); };
                if (rh.size() > 5 || span (rh) > 12 || lh.size() > 5 || span (lh) > 16) ++bad;
            }
        else if (isWind (part.instrument))
        {
            std::vector<const Note*> v; for (auto& n : notes) v.push_back (&n);
            std::sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->start < b->start; });
            for (size_t i = 1; i < v.size(); ++i) if (v[i]->start < v[i - 1]->start + v[i - 1]->length - 0.05) ++bad;
        }
        if (auto* inst = findInstrument (part.instrument))
            for (auto& n : notes) if (n.pitch < inst->low || n.pitch > inst->high) ++bad;
        e.playability = juce::jlimit (0.0f, 1.0f, 1.0f - 4.0f * (float) bad / (float) juce::jmax ((size_t) 1, ms.size()));
        if (bad > 0) e.problems.add (juce::String (bad) + " moments that a player couldn't play (stretch, too many notes, or out of range)");
    }
    // ---- development ----
    if (! drums && bars.size() > 2)
    {
        std::set<juce::String> distinct;
        std::vector<float> regs, counts;
        for (auto& [b, v] : bars)
        {
            distinct.insert (barSignature (v, b * bpb, true));
            float sum = 0; for (auto* n : v) sum += (float) n->pitch;
            regs.push_back (sum / (float) v.size()); counts.push_back ((float) v.size());
        }
        const float variety = (float) distinct.size() / (float) bars.size();
        const float regSpan = *std::max_element (regs.begin(), regs.end()) - *std::min_element (regs.begin(), regs.end());
        float mean = 0; for (float x : counts) mean += x; mean /= (float) counts.size();
        float var = 0; for (float x : counts) var += (x - mean) * (x - mean); var /= (float) counts.size();
        const float densMove = mean > 0 ? std::sqrt (var) / mean : 0;
        e.development = juce::jlimit (0.0f, 1.0f, 0.5f * variety + 0.25f * juce::jmin (1.0f, regSpan / 7.0f) + 0.25f * juce::jmin (1.0f, densMove / 0.35f));
        if (! lineLike) e.development = juce::jmax (e.development, 0.75f);   // accompaniment may stay steady
        if (e.development < 0.6f) e.problems.add ("little development: similar bars, register and density throughout");
    }
    // ---- dynamics ----
    {
        float mean = 0; for (auto& n : notes) mean += n.velocity; mean /= (float) notes.size();
        float var = 0; for (auto& n : notes) var += (n.velocity - mean) * (n.velocity - mean); var /= (float) notes.size();
        float lo = 1, hi = 0;
        for (auto& [b, v] : bars) { float m = 0; for (auto* n : v) m += n->velocity; m /= (float) v.size(); lo = juce::jmin (lo, m); hi = juce::jmax (hi, m); }
        e.dynamics = juce::jlimit (0.0f, 1.0f, 0.5f * juce::jmin (1.0f, std::sqrt (var) / 0.08f) + 0.5f * juce::jmin (1.0f, (hi - lo) / 0.15f));
        if (e.dynamics < 0.6f) e.problems.add ("flat dynamics");
    }
    // ---- compliance with the direction (what can be measured) ----
    {
        int checks = 0, passed = 0;
        auto check = [&] (bool ok, const juce::String& what) { ++checks; if (ok) ++passed; else e.problems.add ("direction: " + what); };
        // runs: six or more notes in one direction, by step, quickly
        auto hasRun = [&]
        {
            std::vector<const Note*> v; for (auto& n : notes) if (n.length < 0.3) v.push_back (&n);
            std::sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->start < b->start; });
            int len = 1, dir = 0;
            for (size_t i = 1; i < v.size(); ++i)
            {
                const int d = v[i]->pitch - v[i - 1]->pitch;
                const bool step = std::abs (d) >= 1 && std::abs (d) <= 2 && v[i]->start - v[i - 1]->start <= 0.26;
                if (step && (dir == 0 || (d > 0) == (dir > 0))) { ++len; dir = d; } else { len = 1; dir = 0; }
                if (len >= 6) return true;
            }
            return false;
        };
        // a bar is arpeggiated when four or more notes follow one another (none together) on chord tones
        auto arpBars = [&] (bool lowOnly)
        {
            int arp = 0, n = 0;
            for (auto& [b, v] : bars)
            {
                std::vector<const Note*> w; for (auto* x : v) if (! lowOnly || x->pitch < 60) w.push_back (x);
                if (w.size() < 4) continue;
                ++n;
                std::sort (w.begin(), w.end(), [] (auto* a, auto* c2) { return a->start < c2->start; });
                int seq = 0; for (size_t i = 1; i < w.size(); ++i) if (w[i]->start - w[i - 1]->start > 0.06 && std::abs (w[i]->pitch - w[i - 1]->pitch) >= 3) ++seq;
                if (seq >= 3) ++arp;
            }
            return n > 0 ? (float) arp / (float) n : 0.0f;
        };
        if (in.avoids ("technique", "repetition")) check (e.repetition >= 0.85f, "it still repeats bars");
        if (in.wants ("technique", "runs")) check (hasRun(), "no runs");
        if (in.wants ("technique", "broken-chords")) check (arpBars (piano) >= 0.4f, "few broken chords");
        if (in.wants ("technique", "arpeggio") && ! in.avoids ("technique", "arpeggio")) check (arpBars (false) >= 0.3f, "few arpeggios");
        if (in.avoids ("technique", "arpeggio") && ! in.items.empty()) { bool onlyRep = false; for (auto& i : in.items) if (i.id == "repetition" && i.target == "arpeggio") onlyRep = true; if (! onlyRep) check (arpBars (false) <= 0.25f, "still arpeggiated"); }
        if (in.wants ("technique", "counterpoint")) check (e.independence >= 0.6f, "the voices move together");
        if (in.wants ("technique", "silence"))
        {
            int empty = 0, beats = 0;
            for (double b = part.startBeat; b < part.endBeat; b += 1.0, ++beats)
            {
                bool sounding = false;
                for (auto& n : notes) if (n.start < b + 1.0 && n.start + n.length > b) { sounding = true; break; }
                if (! sounding) ++empty;
            }
            check (beats > 0 && (float) empty / (float) beats >= 0.08f, "hardly any space");
        }
        if (in.avoids ("technique", "block-chords"))
        {
            int blocks = 0; for (auto& m : ms) if (m.size() >= 3) ++blocks;
            check ((float) blocks / (float) ms.size() < 0.2f, "block chords");
        }
        if (in.wants ("technique", "chromatic"))
        {
            int out = 0; for (auto& n : notes) if (! s.key.inScale (n.pitch)) ++out;
            check (out >= 2, "no chromatic notes");
        }
        const auto wantInst = in.first ("instrument");
        if (wantInst.isNotEmpty() && part.instrument != "copy") check (part.instrument == wantInst, "plays " + part.instrument + " instead of " + wantInst);
        for (auto& i : in.items) if (i.kind == "instrument" && i.negative) check (part.instrument != i.id, "plays the " + i.id + " it was asked not to");
        e.compliance = checks > 0 ? (float) passed / (float) checks : 1.0f;
    }
    e.overall = 0.1f * e.rhythm + 0.15f * e.repetition + 0.2f * e.harmony + 0.1f * e.independence + 0.15f * e.playability + 0.1f * e.development + 0.05f * e.dynamics + 0.15f * e.compliance;
    return e;
}

void refineInPlace (const Session& s, const Intent& in, Part& part, bool improvise, juce::StringArray& fixes)
{
    auto& notes = part.notes;
    if (notes.empty() || part.role == "drums") return;
    const bool piano = isPianoLike (part);
    int fixedPlay = 0, fixedHarm = 0, fixedRep = 0;
    // ---- playability: thin out chords a hand can't reach ----
    if (piano)
    {
        std::sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        std::vector<bool> drop (notes.size(), false);
        for (size_t i = 0; i < notes.size();)
        {
            size_t j = i; while (j < notes.size() && notes[j].start - notes[i].start <= 0.06) ++j;
            for (int hand = 0; hand < 2; ++hand)
            {
                std::vector<size_t> h;
                for (size_t k = i; k < j; ++k) if ((notes[k].pitch > 60) == (hand == 0)) h.push_back (k);
                std::sort (h.begin(), h.end(), [&] (size_t a, size_t b) { return notes[a].pitch < notes[b].pitch; });
                const int maxSpan = hand == 0 ? 12 : 16;
                // the right hand keeps its top (the melody), the left its bass
                while (h.size() > 5 || (h.size() > 1 && notes[h.back()].pitch - notes[h.front()].pitch > maxSpan))
                {
                    const size_t victim = hand == 0 ? h.front() : h.back();
                    drop[victim] = true; ++fixedPlay;
                    h.erase (hand == 0 ? h.begin() : h.end() - 1);
                }
            }
            i = j;
        }
        std::vector<Note> kept; for (size_t k = 0; k < notes.size(); ++k) if (! drop[k]) kept.push_back (notes[k]);
        notes = kept;
    }
    if (isWind (part.instrument))
    {
        std::sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        for (size_t i = 0; i + 1 < notes.size(); ++i)
            if (notes[i].start + notes[i].length > notes[i + 1].start) { notes[i].length = juce::jmax (0.05, notes[i + 1].start - notes[i].start - 0.02); ++fixedPlay; }
    }
    if (auto* inst = findInstrument (part.instrument))
        for (auto& n : notes) { while (n.pitch < inst->low) { n.pitch += 12; ++fixedPlay; } while (n.pitch > inst->high) { n.pitch -= 12; ++fixedPlay; } }
    // ---- harmony: a strong-beat note that clashes and doesn't resolve moves to the nearest chord tone ----
    {
        std::sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto& n = notes[i];
            if (std::abs (std::fmod (n.start, 1.0)) >= 0.02 || n.length < 0.2) continue;
            const Chord ch = s.chordAt (n.start + 0.01);
            if (! ch.valid() || ch.containsColour (n.pitch)) continue;
            bool resolves = false;
            for (size_t j = i + 1; j < notes.size() && notes[j].start < n.start + 2.0; ++j)
                if (std::abs (notes[j].pitch - n.pitch) <= 2 && notes[j].pitch != n.pitch) { resolves = ch.containsColour (notes[j].pitch); break; }
            if (resolves || s.key.inScale (n.pitch) && n.length < 0.5) continue;
            n.pitch = nearestChordTone (ch, n.pitch, true, 0, 127);
            ++fixedHarm;
        }
    }
    // ---- repetition (improvising, or asked to avoid it): a bar heard before, note for note, moves its upper notes a step ----
    if (improvise || in.avoids ("technique", "repetition"))
    {
        const double bpb = juce::jmax (1, s.beatsPerBar);
        std::set<juce::String> seen;
        auto bars = byBar (notes, bpb);
        std::set<const Note*> toMove;
        for (auto& [b, v] : bars)
        {
            const auto sig = barSignature (v, b * bpb, false);
            if (! seen.insert (sig).second) for (auto* n : v) if (! piano || n->pitch >= 60) toMove.insert (n);
        }
        for (auto& n : notes)
            if (toMove.count (&n))
            {
                const Chord ch = s.chordAt (n.start + 0.01);
                const auto sc = chordScale (s.key, ch);
                n.pitch = scaleMove (sc, n.pitch, (n.start / bpb) - std::floor (n.start / bpb) < 0.5 ? 1 : -1);
                if (std::abs (std::fmod (n.start, 1.0)) < 0.02) n.pitch = nearestChordTone (ch, n.pitch, true, n.pitch - 3, n.pitch + 3);
                ++fixedRep;
            }
        if (fixedRep > 0) fixedRep = (int) toMove.size();
    }
    if (fixedPlay > 0) fixes.add (juce::String (fixedPlay) + " notes thinned or moved so the hands can play them");
    if (fixedHarm > 0) fixes.add (juce::String (fixedHarm) + " strong-beat clashes moved onto the chord");
    if (fixedRep > 0) fixes.add (juce::String (fixedRep) + " notes in repeated bars moved so no bar comes back note for note");
}

}
