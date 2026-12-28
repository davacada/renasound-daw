#include "LcsEngine.h"

// =============================================================================
//  limón con sal. — working on a part that already exists
//
//  Humanise: timing that sits in the song's groove (its swing, a laid-back
//  backbeat, a slow drift rather than random jitter, chords spread like a strum),
//  dynamics from where a note falls in the bar and in its phrase, slightly varied
//  lengths. Parts already played by a person get less.
//
//  Variations: three different kinds, each kept in the song's harmony:
//    rhythmic   the same notes, moved: anticipations, split and merged notes
//    melodic    the same rhythm, other notes: neighbours and chord tones, a turned contour
//    developed  bar by bar: sequences, fragments, passing notes, an octave at the peak
//  Chord parts get new voicings and comping instead; drums get new hats, kicks, ghosts and fills.
// =============================================================================
namespace rs::lcs
{

bool looksLikeDrums (const std::vector<Note>& notes, const juce::String& instrument)
{
    if (instrument == "builtin:drums" || instrument == "drums") return true;
    if (notes.size() < 8) return false;
    int drumish = 0, shortOnes = 0;
    for (auto& n : notes) { if (n.pitch >= 35 && n.pitch <= 59) ++drumish; if (n.length <= 0.3) ++shortOnes; }
    return drumish > (int) notes.size() * 9 / 10 && shortOnes > (int) notes.size() * 7 / 10;
}

namespace
{
    double msToBeats (const Ctx& c, double ms) { return ms / 1000.0 * c.s.bpm / 60.0; }

    // notes that start together (within 25 ms) are one chord
    std::vector<std::vector<size_t>> groups (const Ctx& c, const std::vector<Note>& n)
    {
        std::vector<std::vector<size_t>> g;
        const double tol = msToBeats (c, 25.0);
        for (size_t i = 0; i < n.size(); ++i)
        {
            if (! g.empty() && std::abs (n[i].start - n[g.back().front()].start) <= tol) g.back().push_back (i);
            else g.push_back ({ i });
        }
        return g;
    }

    float medianTimingMs (const Ctx& c, const std::vector<Note>& n)
    {
        std::vector<double> d;
        for (auto& x : n) { const double q = std::round (x.start * 4.0) / 4.0; d.push_back (std::abs (x.start - q) * 60000.0 / c.s.bpm); }
        if (d.empty()) return 0;
        std::nth_element (d.begin(), d.begin() + (long) d.size() / 2, d.end());
        return (float) d[d.size() / 2];
    }

    bool isOffEighth (double beat) { const double f = beat - std::floor (beat); return std::abs (f - 0.5) < 0.06; }
}

std::vector<Note> humanise (Ctx& c, const std::vector<Note>& src, bool drums, float amount, juce::StringArray& notes)
{
    std::vector<Note> n = src;
    std::sort (n.begin(), n.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    if (n.empty()) return n;
    Rng rng ((juce::uint64) c.r.seed * 977 + 13);
    const float already = medianTimingMs (c, n);
    if (already > 8.0f)
    {
        amount *= 0.5f;
        notes.add ("This part already moves around the grid (about " + juce::String (already, 0) + " ms): it gets half the usual amount.");
    }
    const double maxShift = msToBeats (c, 3.0 + 14.0 * amount);
    // swing: the song's, unless the direction says otherwise
    double swing = c.dir.swing < 0 ? 0.5 : c.dir.swing > 0 ? 0.62 : c.s.groove.swing8;
    if (swing > 0.53) notes.add ("Off-beat eighths move toward the song's swing (" + juce::String (juce::roundToInt ((swing - 0.5) / (1.0 / 6.0) * 100)) + "% of the way to triplets).");
    const double swingAmount = juce::jlimit (0.0, 1.0, 0.3 + 0.7 * (double) amount);
    // a slow drift (the band breathing together), not white noise
    double drift = 0;
    double meanVel = 0; for (auto& x : n) meanVel += x.velocity; meanVel /= (double) n.size();
    // phrases: a gap of a beat or more starts a new one
    std::vector<double> phraseStart (n.size(), n.front().start), phraseEnd (n.size(), n.back().start);
    {
        size_t a = 0;
        for (size_t i = 1; i <= n.size(); ++i)
            if (i == n.size() || n[i].start - (n[i - 1].start + n[i - 1].length) >= 1.0)
            {
                for (size_t k = a; k < i; ++k) { phraseStart[k] = n[a].start; phraseEnd[k] = n[i - 1].start; }
                a = i;
            }
    }
    const auto gs = groups (c, n);
    int g = 0;
    for (auto& grp : gs)
    {
        drift = juce::jlimit (-maxShift, maxShift, drift * 0.92 + rng.gauss() * maxShift * 0.15);
        const double t0 = n[grp.front()].start;
        double shift = drift + rng.gauss() * maxShift * 0.35;
        if (swing > 0.53 && isOffEighth (t0)) shift += (swing - 0.5) * swingAmount;
        if (drums)
        {
            const int pitch = n[grp.front()].pitch;
            if (pitch == 38 || pitch == 40 || pitch == 37 || pitch == 39) shift += msToBeats (c, 6.0 * amount);   // a laid-back backbeat
            if (pitch == 35 || pitch == 36) shift *= 0.5;                                                     // the kick stays put
        }
        // strum: a chord's notes spread a little, low to high (high to low on off-beats)
        const bool down = std::abs (t0 - std::round (t0)) < 0.01;
        std::vector<size_t> order = grp;
        std::sort (order.begin(), order.end(), [&n, down] (size_t a, size_t b) { return down ? n[a].pitch < n[b].pitch : n[a].pitch > n[b].pitch; });
        const double spread = drums ? 0.0 : msToBeats (c, (4.0 + 14.0 * amount) / (double) std::max<size_t> (1, order.size() - 1));
        for (size_t k = 0; k < order.size(); ++k)
        {
            auto& x = n[order[k]];
            x.start = juce::jmax (c.start, x.start + shift + (order.size() > 1 ? spread * (double) k : 0.0));
            // dynamics: where it falls in the bar and in its phrase
            const double inBar = std::fmod (t0, c.bar());
            const int step = (int) std::lround (inBar * 4.0);
            const float metricAccent = step == 0 ? 0.08f : step % 8 == 0 ? 0.05f : step % 4 == 0 ? 0.03f : step % 2 == 0 ? -0.01f : -0.05f;
            const double ph = phraseEnd[order[k]] > phraseStart[order[k]] ? (t0 - phraseStart[order[k]]) / (phraseEnd[order[k]] - phraseStart[order[k]]) : 0.5;
            const float arc = (float) std::sin (juce::MathConstants<double>::pi * ph) - 0.5f;
            float v = (float) (0.5 * x.velocity + 0.5 * meanVel) + metricAccent * (0.6f + c.expression) + 0.07f * arc * c.expression + (float) rng.gauss() * 0.035f * (0.4f + amount);
            if (drums && (x.pitch == 42 || x.pitch == 44)) v += (step % 2 == 0 ? 0.06f : -0.08f) * (0.5f + amount);   // hats lean on the beat
            x.velocity = juce::jlimit (0.08f, 1.0f, v);
            if (! drums) x.length = juce::jmax (0.05, x.length * (1.0 + rng.gauss() * 0.04 * amount));
        }
        ++g;
    }
    tidy (n, c.start, c.end + 1.0);
    return n;
}

void feel (Ctx& c, std::vector<Note>& n, bool drums)
{
    if (c.humanFeel <= 0.02f || n.empty()) return;
    juce::StringArray ignore;
    n = humanise (c, n, drums, c.humanFeel * 0.6f, ignore);
}

// -----------------------------------------------------------------------------
std::vector<Note> vary (Ctx& c, const std::vector<Note>& srcIn, bool drums, int kind, float distance, juce::String& label, float& changed)
{
    std::vector<Note> src = srcIn;
    std::sort (src.begin(), src.end(), [] (auto& a, auto& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    std::vector<Note> out;
    Rng rng ((juce::uint64) c.r.seed * 131 + (juce::uint64) kind * 7919 + 3);
    const double p = 0.15 + 0.6 * distance;
    int moved = 0;
    const auto gs = groups (c, src);
    double poly = 0; for (auto& g : gs) poly += (double) g.size(); poly /= (double) std::max<size_t> (1, gs.size());
    const bool chordal = ! drums && poly > 1.6;
    auto fitToHarmony = [&] (int pitch, double t, bool strong)
    {
        const Chord ch = c.chordAt (t);
        if (strong && ! ch.contains (pitch)) { int best = pitch, bd = 99; for (int pc : ch.pcs()) { const int q = nearestPitch (pc, pitch); if (std::abs (q - pitch) < bd) { bd = std::abs (q - pitch); best = q; } } return best; }
        if (! c.s.key.inScale (pitch) && ! ch.contains (pitch)) return pitch + (c.s.key.inScale (pitch + 1) ? 1 : -1);
        return pitch;
    };
    if (drums)
    {
        label = kind == 0 ? "new hats" : kind == 1 ? "busier kick" : "ghost notes and fills";
        for (auto& n : src)
        {
            auto x = n;
            const double inBeat = x.start - std::floor (x.start);
            if (kind == 0 && (x.pitch == 42 || x.pitch == 44) && rng.chance (p))
            {
                if (rng.chance (0.3)) { x.pitch = 46; x.length = 0.4; }   // open
                else { auto y = x; y.start += 0.25; y.velocity *= 0.7f; out.push_back (y); }   // a sixteenth after
                ++moved;
            }
            if (kind == 1 && (x.pitch == 35 || x.pitch == 36) && rng.chance (p * 0.6))
            {
                auto y = x; y.start += rng.chance (0.5) ? 0.75 : 0.5; y.velocity *= 0.85f;
                if (c.s.groove.snare.empty() || c.s.groove.snare[(size_t) ((int) std::lround (std::fmod (y.start, c.bar()) * 4) % (int) c.s.groove.snare.size())] < 0.5f) { out.push_back (y); ++moved; }
            }
            juce::ignoreUnused (inBeat);
            out.push_back (x);
        }
        if (kind == 2)
        {
            const double lastBar = std::floor ((src.empty() ? c.end : src.back().start) / c.bar()) * c.bar();
            for (double bar = std::floor (c.start / c.bar()) * c.bar(); bar < c.end; bar += c.bar())
            {
                for (int s = 1; s < c.s.beatsPerBar * 4; s += 2) if (rng.chance (p * 0.25)) { Note g; g.pitch = 38; g.start = bar + s * 0.25; g.length = 0.1; g.velocity = 0.22f; out.push_back (g); ++moved; }
                const int barIdx = (int) std::lround ((bar - std::floor (c.start / c.bar()) * c.bar()) / c.bar());
                if (barIdx % 4 == 3 || bar == lastBar)
                {
                    const int toms[] { 50, 48, 47, 45, 43 };
                    for (int s = c.s.beatsPerBar * 4 - 4; s < c.s.beatsPerBar * 4; ++s) { Note f; f.pitch = toms[(size_t) rng.below (5)]; f.start = bar + s * 0.25; f.length = 0.2; f.velocity = 0.6f + 0.05f * (float) (s % 4); out.push_back (f); ++moved; }
                    out.erase (std::remove_if (out.begin(), out.end(), [&] (const Note& x) { return (x.pitch == 38 || x.pitch == 42) && x.start >= bar + c.bar() - 1.0 && x.start < bar + c.bar() && x.velocity > 0.3f; }), out.end());
                }
            }
        }
    }
    else if (chordal)
    {
        label = kind == 0 ? "new voicings" : kind == 1 ? "new comping rhythm" : "voicings and rhythm";
        // chord by chord: same chords (from the part itself), new spacing and/or rhythm
        std::vector<int> prev;
        for (size_t gi = 0; gi < gs.size(); ++gi)
        {
            const auto& g = gs[gi];
            std::vector<int> pcs; for (auto i : g) pcs.push_back (mod12 (src[i].pitch));
            std::sort (pcs.begin(), pcs.end()); pcs.erase (std::unique (pcs.begin(), pcs.end()), pcs.end());
            int lo = 127, hi = 0; for (auto i : g) { lo = juce::jmin (lo, src[i].pitch); hi = juce::jmax (hi, src[i].pitch); }
            double t = src[g.front()].start, len = src[g.front()].length;
            const float vel = src[g.front()].velocity;
            std::vector<int> v;
            if (kind != 1 && rng.chance (p + 0.3))
            {
                // another inversion of the same notes, near the last chord
                const int target = prev.empty() ? (lo + hi) / 2 : prev[prev.size() / 2];
                int bestRot = 0; double bestCost = 1e9;
                for (size_t rot = 0; rot < pcs.size(); ++rot)
                {
                    std::vector<int> cand { nearestPitch (pcs[rot], target - 5, lo - 7, hi + 7) };
                    for (size_t k = 1; k < pcs.size(); ++k) { int q = cand.back() + 1; while (mod12 (q) != pcs[(rot + k) % pcs.size()]) ++q; cand.push_back (q); }
                    double cost = 0; for (int q : cand) { int d = 99; for (int pq : prev) d = juce::jmin (d, std::abs (q - pq)); cost += prev.empty() ? std::abs (q - target) : d; }
                    if (cost < bestCost) { bestCost = cost; bestRot = (int) rot; v = cand; }
                }
                juce::ignoreUnused (bestRot);
                if (c.complexity > 0.6f && rng.chance (0.4)) { const Chord ch = c.chordAt (t); v.push_back (nearestPitch (ch.root + 2, v.back() + 2, v.back(), v.back() + 12)); }   // a ninth on top
                ++moved;
            }
            else for (auto i : g) v.push_back (src[i].pitch);
            prev = v;
            if (kind != 0 && rng.chance (p) && len >= 0.5)
            {
                // the hit split: on the beat and an anticipation of the next
                const double half = std::round (len * 2.0) / 4.0;
                for (int q : v) { Note a; a.pitch = q; a.start = t; a.length = half * 0.9; a.velocity = vel; out.push_back (a); Note b = a; b.start = t + half + 0.25 * (rng.chance (0.5) ? 1 : 0); b.velocity = vel * 0.85f; out.push_back (b); }
                ++moved;
            }
            else for (int q : v) { Note a; a.pitch = q; a.start = t; a.length = len; a.velocity = vel; out.push_back (a); }
        }
    }
    else
    {
        label = kind == 0 ? "rhythmic" : kind == 1 ? "melodic" : "developed";
        bool invert = kind == 1 && distance > 0.6f;
        const double mid = src.empty() ? 0 : src[src.size() / 2].start;
        int pivot = src.empty() ? 60 : src[src.size() / 2].pitch;
        for (size_t i = 0; i < src.size(); ++i)
        {
            auto x = src[i];
            const bool strong = std::abs (x.start - std::round (x.start)) < 0.02;
            const bool phraseEdge = i == 0 || i + 1 == src.size() || (i + 1 < src.size() && src[i + 1].start - (x.start + x.length) >= 1.0);
            if (kind == 0 && ! phraseEdge && rng.chance (p))
            {
                // anticipate by an eighth (or a sixteenth), or split a long note
                if (x.length >= 1.0 && rng.chance (0.4)) { auto y = x; x.length *= 0.5; y.start = x.start + x.length; y.length = x.length; y.velocity *= 0.85f; out.push_back (y); }
                else { const double a = rng.chance (0.5) ? 0.5 : 0.25; if (i == 0 || x.start - a > src[i - 1].start + 0.1) { x.start -= a; x.length += a; } }
                x.pitch = fitToHarmony (x.pitch, x.start, std::abs (x.start - std::round (x.start)) < 0.02);
                ++moved;
            }
            else if (kind == 1 && ! phraseEdge && rng.chance (p))
            {
                if (invert && x.start > mid) x.pitch = pivot - (x.pitch - pivot);
                else
                {
                    const int dirn = rng.chance (0.5) ? 1 : -1;
                    x.pitch = scaleStep (c.s.key, x.pitch, dirn);
                    if (rng.chance (0.3)) x.pitch = scaleStep (c.s.key, x.pitch, dirn);
                }
                x.pitch = fitToHarmony (x.pitch, x.start, strong);
                ++moved;
            }
            else if (kind == 2)
            {
                // passing notes between notes a third or more apart
                if (i + 1 < src.size() && rng.chance (p * 0.6) && std::abs (src[i + 1].pitch - x.pitch) >= 3 && src[i + 1].start - x.start >= 0.5)
                {
                    auto y = x;
                    y.start = x.start + (src[i + 1].start - x.start) * 0.5; y.length = (src[i + 1].start - y.start) * 0.9; x.length = (y.start - x.start) * 0.95;
                    y.pitch = fitToHarmony (scaleStep (c.s.key, x.pitch, src[i + 1].pitch > x.pitch ? 1 : -1), y.start, false); y.velocity *= 0.85f;
                    out.push_back (y); ++moved;
                }
                // the phrase's peak an octave up, now and then
                if (! phraseEdge && rng.chance (p * 0.25) && x.pitch + 12 <= 96) { int peak = 0; for (auto& s : src) peak = juce::jmax (peak, s.pitch); if (x.pitch == peak) { x.pitch += 12; ++moved; } }
                // a bar's motif sequenced to the next chord (bar 2 of each pair)
                const int barIdx = (int) std::floor ((x.start - c.start) / c.bar());
                if (barIdx % 2 == 1 && rng.chance (p))
                {
                    const Chord here = c.chordAt (x.start), before = c.chordAt (x.start - c.bar());
                    if (here.root != before.root) { x.pitch = fitToHarmony (x.pitch, x.start, strong); ++moved; }
                }
            }
            out.push_back (x);
        }
        juce::ignoreUnused (pivot);
    }
    changed = src.empty() ? 0.0f : juce::jlimit (0.0f, 1.0f, (float) moved / (float) src.size());
    tidy (out, c.start, c.end + 1.0);
    return out;
}

}
