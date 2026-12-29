#include "LcsMusic.h"

// =============================================================================
//  limón con sal. — phrases, motifs and development
//
//  A line is planned as phrases of different lengths (one to four bars, with
//  breaths between them) that follow an intensity curve: the section's energy, the
//  feeling asked for, and a long arch that grows towards a climax and then
//  releases. Each phrase is built from motifs: a new idea, or one from memory,
//  developed (sequence, inversion, retrograde, augmentation, diminution,
//  fragmentation, extension, ornament, displacement, a new rhythm). Notes are
//  placed on the chord's own tones on strong beats, on the chord's scale between,
//  with chromatic approach notes and anticipations of the next chord as
//  Complexity and the direction allow. Density (how many notes) and Complexity
//  (how elaborate) are independent.
// =============================================================================
namespace rs::lcs
{

// -----------------------------------------------------------------------------
//  Intensity
// -----------------------------------------------------------------------------
float Ctx::intensityAt (double beat) const
{
    const float pos = (float) juce::jlimit (0.0, 1.0, (beat - start) / juce::jmax (1.0, end - start));
    // planned by a provider (limon.plan/1)?
    if (! r.intensity.empty())
    {
        const double bar = (beat - start) / juce::jmax (1.0, (double) s.beatsPerBar);
        const auto& k = r.intensity;
        if (bar <= k.front().first) return k.front().second;
        for (size_t i = 0; i + 1 < k.size(); ++i)
            if (bar <= k[i + 1].first)
            {
                const double t = (bar - k[i].first) / juce::jmax (1.0e-6, k[i + 1].first - k[i].first);
                return (float) (k[i].second + t * (k[i + 1].second - k[i].second));
            }
        return k.back().second;
    }
    // a long arch: it grows to a climax about two thirds in, then lets go (stronger when the whole piece is the musician's)
    const bool longForm = dir.intent.wants ("technique", "development") || improvise || style->id == "neoclassical" || dir.part == "piano" || r.part == "piano";
    const float peakAt = 0.68f;
    const float arch = pos < peakAt ? 0.15f + 0.85f * std::pow (pos / peakAt, 1.3f) : 1.0f - 0.72f * std::pow ((pos - peakAt) / (1.0f - peakAt), 1.1f);
    const auto e = emotionAt (beat);
    const float energy = energyAt (beat);
    // a piece that is the musician's own follows its own arch and feeling more than the song's sections
    float v = longForm ? 0.15f * energy + 0.35f * (0.5f + 0.5f * e.arousal) + 0.5f * arch
                       : 0.8f * (0.55f * energy + 0.45f * (0.5f + 0.5f * e.arousal)) + 0.2f * arch;
    v += 0.15f * dir.build * (pos - 0.5f);
    return juce::jlimit (0.05f, 1.0f, v);
}

// -----------------------------------------------------------------------------
//  Harmony helpers
// -----------------------------------------------------------------------------
std::array<int, 7> chordScale (const Key& k, const Chord& ch)
{
    auto sc = k.scale();
    if (! ch.valid()) return sc;
    // every chord tone (and written colour) belongs to the scale: a scale tone a semitone away gives way
    for (int pc : ch.colourPcs())
    {
        bool in = false;
        for (int p : sc) if (p == pc) in = true;
        if (in) continue;
        int best = -1;
        for (int i = 0; i < 7; ++i)
            if (std::abs (mod12 (sc[(size_t) i] - pc + 6) - 6) == 1 && ! ch.containsColour (sc[(size_t) i])) { best = i; break; }
        if (best >= 0) sc[(size_t) best] = pc;
    }
    std::sort (sc.begin(), sc.end());
    return sc;
}

int scaleMove (const std::array<int, 7>& sc, int pitch, int steps)
{
    // nearest scale tone first, then that many steps along the scale
    int p = pitch;
    auto inScale = [&sc] (int q) { for (int s : sc) if (s == mod12 (q)) return true; return false; };
    for (int d = 0; d < 3 && ! inScale (p); ++d) { if (inScale (pitch + d + 1)) { p = pitch + d + 1; break; } if (inScale (pitch - d - 1)) { p = pitch - d - 1; break; } }
    const int dir = steps > 0 ? 1 : -1;
    for (int n = 0; n < std::abs (steps); ++n) { do p += dir; while (! inScale (p) && std::abs (p - pitch) < 40); }
    return juce::jlimit (0, 127, p);
}

int nearestChordTone (const Chord& ch, int near, bool colours, int lo, int hi)
{
    const auto pcs = colours ? ch.colourPcs() : ch.pcs();
    int best = near, bestD = 1000;
    for (int pc : pcs)
    {
        const int p = nearestPitch (pc, near, lo, hi);
        if (std::abs (p - near) < bestD) { bestD = std::abs (p - near); best = p; }
    }
    return best;
}

bool isStrongBeat (double beat, double bpb)
{
    const double inBar = std::fmod (beat, bpb);
    return std::abs (inBar - std::round (inBar)) < 1.0e-6 && (std::round (inBar) == 0.0 || (bpb >= 4 && std::round (inBar) == std::round (bpb / 2)));
}

// -----------------------------------------------------------------------------
//  Motifs
// -----------------------------------------------------------------------------
juce::String Motif::signature() const
{
    juce::String s;
    for (auto& n : notes) s << juce::String (n.at, 3) << ":" << juce::String (n.len, 2) << ":" << n.step << ";";
    return s;
}

Motif MotifMemory::make (Rng& rng, double length, float density, float complexity, float syncopation, const Emotion& e, double grid) const
{
    Motif m; m.length = length; m.origin = "new";
    // the rhythm: onsets on the grid, strong positions likelier, syncopation lifts the in-betweens
    std::vector<double> onsets;
    const int slots = juce::jmax (1, (int) std::round (length / grid));
    const double wanted = juce::jlimit (1.5, (double) slots, density * length);
    for (int i = 0; i < slots; ++i)
    {
        const double t = i * grid;
        const double inBeat = std::fmod (t, 1.0);
        double p = wanted / slots;
        if (inBeat < 1.0e-6) p *= 1.5;                                  // on a beat
        else if (std::abs (inBeat - 0.5) < 1.0e-6) p *= 1.0 + 0.6 * syncopation;
        else p *= 0.55 + 0.7 * syncopation;
        if (i == 0) p = 0.85;                                            // most ideas start on their first beat...
        if (rng.chance (juce::jlimit (0.02, 0.97, p))) onsets.push_back (t);
    }
    if (onsets.empty()) onsets.push_back (0);
    if (onsets.size() == 1 && slots > 2) onsets.push_back (grid * juce::jmax (1, slots / 2));
    // the contour: mostly steps, a leap now and then (followed by a step back), shaped by the feeling
    const float rise = 0.15f * e.valence + 0.1f * e.arousal;
    int step = 0, lastLeap = 0;
    for (size_t i = 0; i < onsets.size(); ++i)
    {
        MNote n;
        n.at = onsets[i];
        const double next = i + 1 < onsets.size() ? onsets[i + 1] : length;
        n.len = (next - n.at) * (0.75 + 0.2 * rng.uni());
        if (i > 0)
        {
            int d;
            if (lastLeap != 0) d = lastLeap > 0 ? -1 : 1;                // gap fill
            else
            {
                const double r = rng.uni();
                const double leapP = 0.12 + 0.25 * complexity;
                d = r < leapP ? (rng.chance (0.5) ? 2 : 3 + rng.below (2)) : (rng.chance (0.08) ? 0 : 1);
                if (rng.uni() > 0.5 + rise) d = -d;
            }
            lastLeap = std::abs (d) >= 3 ? d : 0;
            step += d;
        }
        n.step = step;
        n.accent = n.at < 1.0e-6 ? 0.08f : (std::fmod (n.at, 1.0) < 1.0e-6 ? 0.03f : 0.0f);
        m.notes.push_back (n);
    }
    return m;
}

Motif MotifMemory::develop (const Motif& src, Rng& rng, float complexity, int ops) const
{
    Motif m = src;
    juce::StringArray did;
    for (int k = 0; k < juce::jmax (1, ops); ++k)
    {
        // simpler developments when Complexity is low; transformations when it's high
        const double r = rng.uni();
        const double c = complexity;
        if (r < 0.28 - 0.1 * c)
        {
            const int by = (rng.chance (0.5) ? 1 : -1) * (1 + rng.below (3));
            for (auto& n : m.notes) n.step += by;
            did.add ("sequence");
        }
        else if (r < 0.42)
        {
            const int first = m.notes.empty() ? 0 : m.notes.front().step;
            for (auto& n : m.notes) n.step = first - (n.step - first);
            did.add ("inversion");
        }
        else if (r < 0.52 + 0.04 * c && m.notes.size() > 2)
        {
            std::vector<int> steps; for (auto& n : m.notes) steps.push_back (n.step);
            std::reverse (steps.begin(), steps.end());
            for (size_t i = 0; i < m.notes.size(); ++i) m.notes[i].step = steps[i];
            did.add ("retrograde");
        }
        else if (r < 0.62 && m.notes.size() > 3)
        {
            // fragment: the head (or the tail) of the idea, repeated a step away
            const size_t half = m.notes.size() / 2;
            const bool head = rng.chance (0.6);
            std::vector<MNote> frag (head ? m.notes.begin() : m.notes.begin() + (long) half, head ? m.notes.begin() + (long) half : m.notes.end());
            const double off = frag.front().at, span = (head ? m.notes[half].at : m.length) - off;
            std::vector<MNote> out;
            for (int rep = 0; rep < 2; ++rep)
                for (auto n : frag) { n.at = n.at - off + rep * span; n.step += rep * (rng.chance (0.5) ? 1 : -1); if (n.at < m.length) out.push_back (n); }
            m.notes = out;
            did.add ("fragmentation");
        }
        else if (r < 0.7)
        {
            // a new rhythm for the same contour
            const double grid = m.length / juce::jmax ((size_t) 2, m.notes.size() * 2);
            double t = 0;
            for (auto& n : m.notes) { n.at = t; t += grid * (1 + rng.below (3)); n.len = grid * 1.6; }
            for (auto& n : m.notes) if (n.at >= m.length) n.at = m.length - grid;
            did.add ("new rhythm");
        }
        else if (r < 0.78)
        {
            // ornament: a neighbour note slips in before a long note
            std::vector<MNote> out;
            for (auto& n : m.notes)
            {
                if (n.len >= 0.75 && rng.chance (0.5))
                {
                    MNote g = n; g.len = juce::jmin (0.25, n.len * 0.3); g.step = n.step + (rng.chance (0.5) ? 1 : -1); g.accent = 0;
                    MNote main = n; main.at = n.at + g.len; main.len = n.len - g.len;
                    out.push_back (g); out.push_back (main);
                }
                else out.push_back (n);
            }
            m.notes = out;
            did.add ("ornament");
        }
        else if (r < 0.86)
        {
            // extension: the line carries on the way it was going
            if (m.notes.size() >= 2)
            {
                const int dir = m.notes.back().step >= m.notes[m.notes.size() - 2].step ? 1 : -1;
                double t = m.notes.back().at + juce::jmax (0.25, m.notes.back().len);
                int st = m.notes.back().step;
                std::vector<MNote> add;
                for (int i = 0; i < 2 + rng.below (2) && t < m.length * 1.5; ++i) { st += dir; MNote n; n.at = t; n.len = 0.5; n.step = st; add.push_back (n); t += 0.5; }
                // squeeze the whole into the original length
                const double scale = m.length / juce::jmax (m.length, t);
                for (auto& n : m.notes) { n.at *= scale; n.len *= scale; }
                for (auto& n : add) { n.at *= scale; n.len *= scale; m.notes.push_back (n); }
            }
            did.add ("extension");
        }
        else if (r < 0.93)
        {
            // augmentation or diminution: the same idea, slower or faster
            const bool aug = rng.chance (0.5);
            const double f = aug ? 2.0 : 0.5;
            std::vector<MNote> out;
            for (auto n : m.notes) { n.at *= f; n.len *= f; if (n.at < m.length) out.push_back (n); }
            if (! aug) { const size_t k = out.size(); for (size_t i = 0; i < k; ++i) { auto n = out[i]; n.at += m.length * 0.5; n.step += 1; out.push_back (n); } }
            m.notes = out;
            did.add (aug ? "augmentation" : "diminution");
        }
        else
        {
            // displacement: the idea starts half a beat later
            for (auto& n : m.notes) n.at += 0.5;
            m.notes.erase (std::remove_if (m.notes.begin(), m.notes.end(), [&m] (auto& n) { return n.at >= m.length; }), m.notes.end());
            did.add ("displacement");
        }
        if (m.notes.empty()) m = src;
    }
    // back onto the musical grid (sixteenths, triplets and sextuplets all sit on twelfths of a beat... and sixteenths on quarters)
    for (auto& n : m.notes)
    {
        const double q16 = std::round (n.at * 4.0) / 4.0, q6 = std::round (n.at * 6.0) / 6.0;
        n.at = std::abs (q16 - n.at) <= std::abs (q6 - n.at) ? q16 : q6;
        n.len = juce::jmax (1.0 / 6.0, std::round (n.len * 12.0) / 12.0);
    }
    std::sort (m.notes.begin(), m.notes.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    m.notes.erase (std::unique (m.notes.begin(), m.notes.end(), [] (auto& a, auto& b) { return std::abs (a.at - b.at) < 1.0e-6; }), m.notes.end());
    m.origin = did.joinIntoString (" + ");
    return m;
}

const Motif* MotifMemory::recall (Rng& rng, const juce::String& tag) const
{
    if (items.empty()) return nullptr;
    if (tag.isNotEmpty())
        for (auto& i : items) if (i.tag == tag) return &i.m;
    // recent ideas likelier, the first idea (the theme) always possible
    if (rng.chance (0.3)) return &items.front().m;
    const int n = (int) items.size();
    return &items[(size_t) juce::jmax (0, n - 1 - rng.below (juce::jmin (4, n)))].m;
}

// -----------------------------------------------------------------------------
//  Phrase planning
// -----------------------------------------------------------------------------
std::vector<PhrasePlan> planPhrases (Ctx& c, double from, double to, Rng& rng)
{
    std::vector<PhrasePlan> plan;
    const double bar = c.bar();
    const bool silence = c.dir.intent.wants ("technique", "silence");
    const bool noSilence = c.dir.intent.avoids ("technique", "silence");
    double t = std::floor (from / bar + 1.0e-9) * bar;
    if (t < from - 1.0e-6) t += bar;
    int index = 0;
    std::map<juce::String, int> perSection;
    float peak = 0;
    while (t < to - 1.0e-6)
    {
        const float in = c.intensityAt (t);
        // phrase length: 1 to 4 bars (sometimes 3, rarely 5 as an extension); calmer music takes longer breaths
        static const int lens[] { 1, 2, 2, 3, 4, 4, 5 };
        int bars = lens[rng.below (7)];
        if (in < 0.3f && bars < 2) bars = 2;
        if (c.complexity < 0.3f) bars = bars >= 3 ? 4 : 2;            // simple music: square phrases
        double end = juce::jmin (to, t + bars * bar);
        if (to - end < bar * 0.99 && to - end > 1.0e-6) end = to;      // no leftover scrap
        PhrasePlan p;
        p.start = t; p.end = end; p.intensity = in; p.index = index++;
        const auto* sec = c.s.sectionAt (t);
        const juce::String label = sec != nullptr ? sec->label : juce::String ("-");
        p.section = label + ":" + juce::String (perSection[label]++);
        // the breath at the end: longer when calm, with "space", or at a section's end
        double rest = (0.5 + 1.5 * (1.0 - in)) * (silence ? 1.8 : noSilence ? 0.3 : 1.0);
        if (rng.chance (0.25)) rest += 1.0;
        p.restAfter = juce::jlimit (0.0, (end - t) * 0.5, std::round (rest * 2.0) / 2.0);
        peak = juce::jmax (peak, in);
        plan.push_back (p);
        t = end;
    }
    for (auto& p : plan) p.climax = p.intensity >= peak - 0.04f;
    return plan;
}

// -----------------------------------------------------------------------------
//  Lines
// -----------------------------------------------------------------------------
LineResult composeLine (Ctx& c, double from, double to, const LineOptions& o, const std::vector<PhrasePlan>& plan, MotifMemory& mem)
{
    LineResult out;
    Rng rng (o.seed);
    Range r = o.range; r.low += o.registerShift; r.high += o.registerShift;
    const auto& in = c.dir.intent;
    const bool improvise = c.improvise;
    const bool avoidRepeat = improvise || in.avoids ("technique", "repetition");
    const bool chromatic = in.wants ("technique", "chromatic") || c.dir.tension > 0.2f;
    const bool ornaments = in.wants ("technique", "ornaments");
    const bool runsWanted = o.forPiano && ! in.avoids ("technique", "runs") && (in.wants ("technique", "runs") || c.complexity > 0.55f);
    const float sync = juce::jlimit (0.0f, 1.0f, c.style->syncopation + c.dir.syncopation);
    std::set<juce::String> used;      // bar shapes already played (to keep an improvisation from repeating itself)
    int prevPitch = r.centre() + (int) c.dir.registerShift;
    std::map<juce::String, Motif> sectionTheme;

    for (auto& ph : plan)
    {
        if (ph.end <= from + 1.0e-6 || ph.start >= to - 1.0e-6) continue;
        const double p0 = juce::jmax (from, ph.start), p1 = juce::jmin (to, ph.end) - ph.restAfter;
        if (p1 - p0 < 0.75) continue;
        // a counter-line, or a melody asked to answer the vocal, waits while the voice sings
        if (o.avoidVocal)
        {
            float busy = 0; int n = 0;
            for (double b = p0; b < p1; b += 1.0) { busy += c.s.vocalAt (b); ++n; }
            if (n > 0 && busy / n > 0.6f && rng.chance (0.75)) continue;
        }
        const float inten = ph.intensity;
        // how many notes: Density (and the intensity of the moment); how elaborate: Complexity
        const float dens = juce::jlimit (0.35f, 4.0f, (0.5f + 2.2f * c.density) * (0.55f + 0.9f * inten) * o.densityScale * (o.counter ? 0.6f : 1.0f));
        const double grid = c.complexity > 0.7f && rng.chance (0.3) ? 1.0 / 3.0 : dens > 1.9f ? 0.25 : 0.5;
        // the register follows the intensity: higher as it grows
        const int target = juce::jlimit (r.low + 3, r.high - 3, r.low + (int) ((r.high - r.low) * (0.3f + 0.5f * inten)) + (int) c.dir.registerShift);
        int anchor = (prevPitch * 2 + target) / 3;

        // which idea: new, from memory, or the section's own theme coming back (developed, never verbatim)
        const juce::String theme = ph.section.upToFirstOccurrenceOf (":", false, false) + ":" + ph.section.fromFirstOccurrenceOf (":", false, false);
        double t = p0;
        int slot = 0;
        const double slotLen = juce::jmin (p1 - p0, dens < 1.0f ? 2.0 * c.bar() / 2.0 : c.bar());
        while (t < p1 - 0.25)
        {
            const double len = juce::jmin (slotLen, p1 - t);
            Motif m;
            const bool cadence = t + len >= p1 - 1.0e-6 && slot > 0;
            if (! improvise && slot == 0 && sectionTheme.count (theme))
            {
                m = mem.develop (sectionTheme[theme], rng, c.complexity * 0.5f, 1);   // the theme returns, changed a little
                m.origin = "theme recalled (" + m.origin + ")";
            }
            else if (mem.empty() || (slot == 0 && rng.chance (improvise ? 0.35 : 0.5)) || rng.chance (0.15))
                m = mem.make (rng, len, dens, c.complexity, sync, c.emotionAt (t), grid);
            else if (const auto* src = mem.recall (rng))
            {
                m = mem.develop (*src, rng, c.complexity, 1 + (c.complexity > 0.55f && rng.chance (0.5) ? 1 : 0));
                for (auto& op : juce::StringArray::fromTokens (m.origin, "+", "")) mem.opsUsed[op.trim()]++;
            }
            else m = mem.make (rng, len, dens, c.complexity, sync, c.emotionAt (t), grid);
            m.length = len;
            m.notes.erase (std::remove_if (m.notes.begin(), m.notes.end(), [len] (auto& n) { return n.at >= len - 0.05; }), m.notes.end());
            if (m.notes.empty()) { t += len; ++slot; continue; }
            // a developed idea keeps the density of the moment: long notes divide (a passing note between), extra weak notes go
            {
                const double want = juce::jmax (1.0, (double) dens * len);
                std::sort (m.notes.begin(), m.notes.end(), [] (auto& a, auto& b) { return a.at < b.at; });
                for (int guard = 0; (double) m.notes.size() < want * 0.65 && guard < 24; ++guard)
                {
                    size_t li = 0;
                    for (size_t q = 1; q < m.notes.size(); ++q) if (m.notes[q].len > m.notes[li].len) li = q;
                    if (m.notes[li].len < 0.5) break;
                    MNote a = m.notes[li], b = a;
                    const double half = std::round (a.len / 2.0 / grid) * grid;
                    if (half < grid - 1.0e-6) break;
                    a.len = half; b.at = a.at + half; b.len = m.notes[li].len - half; b.accent = 0;
                    const int nextStep = li + 1 < m.notes.size() ? m.notes[li + 1].step : a.step + (rng.chance (0.5) ? 2 : -2);
                    b.step = a.step + (nextStep > a.step ? 1 : nextStep < a.step ? -1 : (rng.chance (0.5) ? 1 : -1));
                    m.notes[li] = a;
                    m.notes.insert (m.notes.begin() + (long) li + 1, b);
                }
                for (int guard = 0; (double) m.notes.size() > want * 1.6 && m.notes.size() > 2 && guard < 32; ++guard)
                {
                    size_t victim = 0;
                    for (size_t q = 1; q < m.notes.size(); ++q) if (std::fmod (m.notes[q].at, 1.0) > 1.0e-6) { victim = q; if (rng.chance (0.5)) break; }
                    if (victim == 0) break;
                    m.notes[victim - 1].len += m.notes[victim].len;
                    m.notes.erase (m.notes.begin() + (long) victim);
                }
            }
            // an improvisation never plays the same bar shape twice
            if (avoidRepeat)
                for (int tries = 0; tries < 4 && used.count (m.signature()); ++tries) m = mem.develop (m, rng, juce::jmax (0.5f, c.complexity), 1);
            used.insert (m.signature());
            if (slot == 0 && ! sectionTheme.count (theme)) sectionTheme[theme] = m;
            mem.remember (m, slot == 0 ? theme : juce::String());
            if (slot == 0) out.story.add (m.origin);

            // ---- the notes ----
            int localAnchor = anchor;
            for (size_t k = 0; k < m.notes.size(); ++k)
            {
                const auto& mn = m.notes[k];
                const double at = t + mn.at;
                if (at >= p1 - 1.0e-6) break;
                double nlen = juce::jmin (mn.len, p1 - at);
                const Chord ch = c.chordAt (at);
                const auto sc = chordScale (c.s.key, ch);
                int p = scaleMove (sc, localAnchor, mn.step);
                const bool strong = isStrongBeat (at, c.bar()) || (std::fmod (at, 1.0) < 1.0e-6 && nlen >= 0.75) || k == 0;
                const bool colours = c.complexity > 0.35f;
                if (strong)
                {
                    const int raw = p;
                    p = nearestChordTone (ch, p, colours, r.low, r.high);
                    // snapping mustn't flatten a moving line into a repeated note: the next chord tone the way it was going
                    const int stepDir = k > 0 ? mn.step - m.notes[k - 1].step : 0;
                    if (p == prevPitch && stepDir != 0)
                        p = nearestChordTone (ch, prevPitch + (stepDir > 0 ? 3 : -3), colours, stepDir > 0 ? prevPitch + 1 : r.low, stepDir > 0 ? r.high : prevPitch - 1);
                    juce::ignoreUnused (raw);
                }
                // harmonic anticipation: a long note just before a chord change takes the next chord's tone
                {
                    const double next = std::ceil ((at + 1.0e-6) / c.bar()) * c.bar();
                    const Chord nc = c.chordAt (next + 0.01);
                    if (! (nc == ch) && next - at <= 0.5 + 1.0e-6 && at + nlen > next && rng.chance (0.35 + 0.4 * sync))
                        p = nearestChordTone (nc, p, colours, r.low, r.high);
                }
                // chromatic approach: a weak note before a strong chord tone, a semitone away
                if (! strong && chromatic && k + 1 < m.notes.size() && rng.chance (0.25 + 0.35 * c.complexity))
                {
                    const double nextAt = t + m.notes[k + 1].at;
                    const Chord nch = c.chordAt (nextAt);
                    const int targetPitch = nearestChordTone (nch, scaleMove (chordScale (c.s.key, nch), localAnchor, m.notes[k + 1].step), colours, r.low, r.high);
                    p = targetPitch + (p > targetPitch ? 1 : -1);
                }
                // keep it in range by moving the idea, not just the note
                while (p > r.high) { p -= 12; localAnchor -= 7; }
                while (p < r.low) { p += 12; localAnchor += 7; }
                // the end of a phrase rests on the chord (a cadence)
                if (cadence && k + 1 == m.notes.size())
                {
                    p = nearestChordTone (ch, p, false, r.low, r.high);
                    nlen = juce::jmax (nlen, juce::jmin (2.0, p1 - at));
                }
                float vel = (0.48f + 0.42f * inten + mn.accent) * o.velocity;
                // each phrase swells towards its middle and relaxes at its end (more with Expression)
                const float phrasePos = (float) juce::jlimit (0.0, 1.0, (at - p0) / juce::jmax (0.5, p1 - p0));
                vel += (0.06f + 0.16f * c.expression) * (std::sin (juce::MathConstants<float>::pi * phrasePos) - 0.4f);
                vel += 0.12f * c.expression * (float) (p - r.centre()) / (float) juce::jmax (6, r.high - r.low);   // higher, a little louder
                if (isStrongBeat (at, c.bar())) vel += 0.04f;
                Note n; n.pitch = p; n.start = at; n.length = juce::jmax (0.08, nlen * (0.85 + 0.25 * c.dir.articulation)); n.velocity = juce::jlimit (0.12f, 1.0f, vel);
                // a grace note before a long note (ornaments, or now and then when elaborate)
                if (nlen >= 0.75 && (ornaments || (c.complexity > 0.7f && rng.chance (0.12))) && at - 0.125 > p0)
                {
                    Note g; g.pitch = scaleMove (sc, p, 1); g.start = at - 0.0625; g.length = 0.06; g.velocity = n.velocity * 0.7f;
                    out.notes.push_back (g); out.phraseOf.push_back (ph.index);
                }
                out.notes.push_back (n); out.phraseOf.push_back (ph.index);
                prevPitch = p;
            }
            // the next idea starts near where this one ended
            anchor = (prevPitch + target) / 2;
            t += len;
            ++slot;
        }

        // a cascading run into the next phrase (piano right hand): at a climax, or when asked for
        if (runsWanted && ph.restAfter >= 0.5 && (ph.climax || in.wants ("technique", "runs") || rng.chance (0.25 + 0.3 * inten)))
        {
            // every run its own: length, speed, direction, scale or chord tones, where it starts
            const double runEnd = juce::jmin (to, ph.end);
            const double maxLen = juce::jmin (ph.restAfter, inten > 0.6f ? 2.0 : 1.5);
            const double runLen = juce::jmax (0.5, std::round (maxLen * (0.5 + 0.5 * rng.uni()) * 2.0) / 2.0);
            const double runStart = runEnd - runLen;
            const double step = c.complexity > 0.6f && rng.chance (0.6) ? 1.0 / 6.0 : (rng.chance (0.25) ? 1.0 / 3.0 : 0.25);
            const Chord nextCh = c.chordAt (runEnd + 0.01);
            const auto sc = chordScale (c.s.key, nextCh);
            const bool down = rng.chance (0.55);
            const bool chordal = rng.chance (inten > 0.7f ? 0.45 : 0.2);   // a sweep through the chord's tones, not the scale
            const int target = nearestChordTone (nextCh, prevPitch + (down ? -2 : 3) + rng.range (-2, 2), true, r.low, r.high);
            const int n = juce::jmax (3, (int) std::round (runLen / step));
            // work back from where it lands
            std::vector<int> ps { target };
            for (int k2 = 1; k2 < n; ++k2)
            {
                int q = chordal ? nearestChordTone (nextCh, ps.back() + (down ? 3 : -3), true, down ? ps.back() + 1 : 0, down ? 127 : ps.back() - 1) : scaleMove (sc, ps.back(), down ? 1 : -1);
                ps.push_back (juce::jlimit (55, 103, q));
            }
            std::reverse (ps.begin(), ps.end());
            juce::String sig; for (int q : ps) sig << q << ",";
            if (! used.count ("run" + sig))
            {
                used.insert ("run" + sig);
                for (int k2 = 0; k2 < n; ++k2)
                {
                    const double a = runEnd - (n - k2) * step;
                    if (a < p0) continue;
                    Note nt; nt.pitch = ps[(size_t) k2]; nt.start = a; nt.length = step * 0.95;
                    nt.velocity = juce::jlimit (0.2f, 0.95f, 0.36f + 0.3f * inten + 0.12f * (float) k2 / (float) n + (k2 % 3 == 0 ? 0.04f : 0.0f));   // a crescendo into the landing
                    out.notes.push_back (nt); out.phraseOf.push_back (ph.index);
                }
                out.story.add (juce::String (down ? "a descending " : "a rising ") + (chordal ? "sweep" : "run") + " into bar " + juce::String ((int) (runEnd / c.bar()) + 1));
            }
        }
    }
    // no more than two of the same note in a row (the third steps to a neighbouring tone of the chord's scale)
    {
        std::vector<size_t> order (out.notes.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort (order.begin(), order.end(), [&out] (size_t a, size_t b) { return out.notes[a].start < out.notes[b].start; });
        int same = 0, last = -1;
        for (size_t k = 0; k < order.size(); ++k)
        {
            auto& n = out.notes[order[k]];
            if (n.length < 0.2) { last = -1; same = 0; continue; }   // runs and grace notes don't count
            same = n.pitch == last ? same + 1 : 0;
            if (same >= 2)
            {
                const Chord ch = c.chordAt (n.start);
                const int dir = (k % 2 == 0) ? 1 : -1;
                int moved = scaleMove (chordScale (c.s.key, ch), n.pitch, dir);
                if (isStrongBeat (n.start, c.bar()))
                    for (int d = 1; d <= 5; ++d)
                    {
                        const int q = n.pitch + dir * d;
                        if (ch.containsColour (q)) { moved = q; break; }
                    }
                n.pitch = moved;
                same = 0;
            }
            last = n.pitch;
        }
    }
    return out;
}

// -----------------------------------------------------------------------------
//  Arpeggios that develop
// -----------------------------------------------------------------------------
std::vector<Note> composeArp (Ctx& c, double from, double to, const Range& rIn, const PartParams& pp)
{
    std::vector<Note> out;
    Range r = rIn; r.low += pp.registerShift; r.high += pp.registerShift;
    Rng rng (pp.seed);
    const bool avoidRepeat = c.improvise || c.dir.intent.avoids ("technique", "repetition") || c.dir.intent.avoids ("technique", "repetition", "arpeggio");
    juce::String lastShape, lastShape2;
    int top = r.centre();
    for (auto& sp : chordSpans (c, from, to))
    {
        for (double b0 = sp.beat; b0 < sp.beat + sp.length - 1.0e-6; b0 += c.bar())
        {
            const double b1 = juce::jmin (sp.beat + sp.length, b0 + c.bar());
            const float inten = c.intensityAt (b0);
            // the chord's tones (colours when elaborate) spread over one to two and a half octaves
            const auto pcs = c.complexity > 0.4f ? sp.chord.colourPcs() : sp.chord.pcs();
            const int span = 12 + (int) (18.0f * inten * (0.5f + c.density));
            const int base = juce::jlimit (r.low, juce::jmax (r.low, r.high - span), r.low + (int) ((r.high - r.low - span) * (0.2f + 0.4f * inten)));
            std::vector<int> tones;
            for (int p = base; p <= base + span; ++p) for (int pc : pcs) if (mod12 (p) == pc) tones.push_back (p);
            if (tones.size() < 3) continue;
            // the shape and the rate: chosen afresh, never the same as the last two bars when repetition is to be avoided
            static const char* shapes[] { "up", "down", "updown", "downup", "wave", "skip", "walk" };
            const double rate = c.density > 0.65f && inten > 0.45f ? 0.25 : (c.complexity > 0.7f && rng.chance (0.35) ? 1.0 / 3.0 : 0.5);
            juce::String shape;
            for (int tries = 0; tries < 8; ++tries)
            {
                shape = shapes[rng.below (avoidRepeat ? 7 : 4)];
                const auto key = shape + juce::String (rate, 2);
                if (! avoidRepeat || (key != lastShape && key != lastShape2)) break;
            }
            lastShape2 = lastShape; lastShape = shape + juce::String (rate, 2);
            const int n = (int) std::round ((b1 - b0) / rate);
            std::vector<int> idx;
            const int T = (int) tones.size();
            int pos = shape == "down" || shape == "downup" ? T - 1 : 0, dir = shape == "down" || shape == "downup" ? -1 : 1;
            for (int i = 0; i < n; ++i)
            {
                idx.push_back (juce::jlimit (0, T - 1, pos));
                if (shape == "skip") pos += dir * 2;
                else if (shape == "wave") pos += (i % 3 == 2) ? -dir : dir;
                else if (shape == "walk") pos += rng.chance (0.7) ? dir : -dir;
                else pos += dir;
                if (pos >= T || pos < 0)
                {
                    if (shape == "up" || shape == "down") pos = dir > 0 ? 0 : T - 1;
                    else { dir = -dir; pos = juce::jlimit (0, T - 1, pos + 2 * dir); }
                }
            }
            // the top of each sweep sings a slow line of its own (a step at a time)
            for (int i = 0; i < n; ++i)
            {
                const double at = b0 + i * rate;
                int p = tones[(size_t) idx[(size_t) i]];
                const bool peak = idx[(size_t) i] == T - 1;
                if (peak) { const int want = top + (rng.chance (0.5) ? 1 : -1) * rng.below (3); p = nearestChordTone (sp.chord, want, true, base, base + span + 2); top = p; }
                Note nt; nt.pitch = p; nt.start = at;
                nt.length = juce::jmin (b1 - at, rate * (1.5 + 2.0 * juce::jmax (0.0f, c.dir.articulation + 0.3f)));   // let them ring a little (pedal)
                // the sweep breathes: louder towards its top, softer on the way down (more with Expression)
                const float rise = (float) idx[(size_t) i] / (float) juce::jmax (1, T - 1);
                nt.velocity = juce::jlimit (0.15f, 1.0f, (0.38f + 0.35f * inten + (i == 0 ? 0.1f : 0.0f) + (peak ? 0.08f : 0.0f) + (0.05f + 0.15f * c.expression) * (rise - 0.5f)) * pp.velocity);
                out.push_back (nt);
            }
        }
    }
    return out;
}

}
