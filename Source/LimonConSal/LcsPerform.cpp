#include "LcsMusic.h"
#include "LcsProvider.h"

// =============================================================================
//  limón con sal. — the five modes
//
//  Compose     a new part for what the song is missing (or what was asked):
//              bass, chords, pad, arpeggio, melody, a counter-line, drums
//  Interpret   lyrics set to a melody (one note per syllable, stressed syllables on
//              the beats, repeated lines sung the same, questions rising), or a part
//              that follows the emotional journey the direction describes
//  Humanise    a copy of an existing part, played like a person (the original is muted)
//  Variations  three alternatives of an existing part, each a different kind of change
//  Arrange     parts across the song's sections: sparse intros, full choruses,
//              the same music when a section repeats
// =============================================================================
namespace rs::lcs
{

using sugar::Role;

namespace
{
    juce::String roleTitle (const juce::String& role)
    {
        if (role == "bass") return "Bass"; if (role == "chords") return "Chords"; if (role == "pad") return "Pad"; if (role == "arp") return "Arpeggio";
        if (role == "counter") return "Counter-line"; if (role == "drums") return "Percussion"; if (role == "piano") return "Piano (two hands)"; return "Melody";
    }
    juce::String instName (const juce::String& id) { if (auto* i = findInstrument (id)) return i->name; return id; }

    void setupCtx (Ctx& c)
    {
        const auto& r = c.r;
        {
            const auto extra = Intent::fromVar (r.intent);
            c.dir = readDirection (r.direction, extra.empty() ? nullptr : &extra);
        }
        c.style = &styleFor (c.dir.style.isNotEmpty() ? c.dir.style : c.s.genre);
        c.rng = Rng ((juce::uint64) r.seed * 2654435761ULL + 17);
        c.start = r.startBeat;
        c.end = r.endBeat > r.startBeat + 0.5 ? r.endBeat : c.s.lengthBeats;
        if (c.end <= c.start) c.end = c.start + 8.0 * c.s.beatsPerBar;   // an empty song: eight bars
        c.base = r.emotion != "auto" && r.emotion.isNotEmpty() ? emotionByName (r.emotion) : Emotion { 0.1f * c.dir.brightness, 0.0f, "neutral" };
        c.expression = juce::jlimit (0.0f, 1.0f, r.expression + 0.15f * c.dir.dynamics + 0.2f * c.dir.expression);
        c.complexity = juce::jlimit (0.0f, 1.0f, r.complexity + 0.3f * c.dir.complexity);
        c.density = juce::jlimit (0.0f, 1.0f, r.density + 0.3f * c.dir.density);
        c.humanFeel = r.humanFeel;
        c.improvise = r.improvise || c.dir.improvise;
        if (! c.dir.intent.empty()) c.notes.add ("Direction read as: " + c.dir.intent.describe() + ".");
    }

    Part makePart (Ctx& c, const juce::String& role, const juce::String& inst, double from, double to, std::vector<Note> notes, const juce::String& why)
    {
        Part p;
        p.role = role; p.instrument = inst;
        p.preset = inst != "copy" && inst != "drums" ? presetFor (inst, role) : juce::String();
        p.name = role == "piano" ? roleTitle (role) : roleTitle (role) + " (" + instName (inst) + ")";
        p.startBeat = from; p.endBeat = to; p.why = why;
        tidy (notes, from, to + 2.0);   // (Human Feel is applied after listening back: see perform())
        p.notes = std::move (notes);
        return p;
    }

    juce::String bars (const Ctx& c, double a, double b)
    {
        return "bars " + juce::String ((int) std::floor (a / c.bar()) + 1) + "-" + juce::String ((int) std::ceil (b / c.bar()));
    }

    juce::String styleWhy (const Ctx& c)
    {
        juce::String w = c.style->name + " feel";
        if (c.s.groove.source != "none" && c.s.groove.confidence > 0.3f) w << ", locked to the song's " << c.s.groove.source;
        if (c.s.groove.swing8 > 0.53f) w << " (swung " << juce::roundToInt ((c.s.groove.swing8 - 0.5f) / (1.0f / 6.0f) * 100) << "% of the way to triplets)";
        w << ", over " << c.s.key.name();
        return w;
    }

    // ---------------------------------------------------------------- Compose
    Performance compose (Ctx& c)
    {
        Performance perf; perf.mode = Mode::Compose;
        const auto role = choosePart (c);
        const auto inst = chooseInstrument (c, role);
        if (inst == "copy") { perf.notes.add ("Compose writes for a new instrument: pick one (or Automatic)."); return perf; }
        const auto range = rangeFor (inst, role);
        PartParams pp; pp.seed = (juce::uint64) c.r.seed * 7 + 1; pp.density = 0.5f; pp.registerShift = (int) c.dir.registerShift;
        auto notes = playRole (c, role, c.start, c.end, range, pp);
        juce::String why = "A " + roleTitle (role).toLowerCase() + " for " + bars (c, c.start, c.end) + ": " + styleWhy (c) + ".";
        if (role == "counter") why << " It plays where the lead vocal breathes.";
        if (c.s.missing.contains (role == "chords" ? "harmony" : role) && c.r.part == "auto") why << " The song had no " << (role == "chords" ? "harmony" : role) << " part.";
        perf.parts.push_back (makePart (c, role, inst, c.start, c.end, notes, why));
        perf.summary = roleTitle (role) + " on " + instName (inst) + ", " + juce::String ((int) perf.parts.back().notes.size()) + " notes, " + bars (c, c.start, c.end) + ".";
        return perf;
    }

    // ---------------------------------------------------------------- Interpret
    Performance interpretMode (Ctx& c)
    {
        Performance perf; perf.mode = Mode::Interpret;
        if (c.r.lyrics.trim().isNotEmpty())
        {
            bool spanish = false;
            const auto syl = syllabify (c.r.lyrics, &spanish);
            if (syl.empty()) { perf.notes.add ("No words found in the lyrics."); return perf; }
            // the words' own feeling, when no emotion was picked
            if (c.r.emotion == "auto" && c.dir.arc.empty())
            {
                // stanza by stanza: an arc from the words themselves
                std::map<int, juce::String> stanzaText;
                for (auto& s : syl) stanzaText[s.stanza] << s.text.trimCharactersAtEnd ("-") << (s.wordEnd ? " " : "");
                int nStanzas = (int) stanzaText.size();
                for (auto& [k, text] : stanzaText)
                {
                    bool f = false; auto e = emotionOfText (text, &f);
                    if (f) c.dir.arc.push_back ({ nStanzas > 1 ? (float) k / (float) (nStanzas - 1) : 0.0f, e });
                }
                if (! c.dir.arc.empty())
                {
                    juce::StringArray names; for (auto& a : c.dir.arc) names.add (a.second.name);
                    perf.notes.add ("The words feel " + names.joinIntoString (" > ") + ".");
                }
            }
            const juce::String role = c.r.part == "auto" || c.r.part.isEmpty() ? juce::String ("melody") : c.r.part;
            auto inst = chooseInstrument (c, role == "counter" ? "counter" : "melody");
            if (inst == "copy") inst = c.style->melodyInst;
            Range r = rangeFor (inst, "melody");
            r.high = juce::jmin (r.high, r.low + 17);   // a singable span (an octave and a fifth)
            auto notes = singLyrics (c, c.start, c.end, r, syl, perf.notes);
            int lines = 0; for (auto& s : syl) if (s.lineEnd) ++lines;
            Part p = makePart (c, "melody", inst, c.start, c.end, notes, juce::String ("The lyrics (") + juce::String ((int) syl.size()) + " syllables in " + juce::String (lines)
                               + " lines, read as " + (spanish ? "Spanish" : "English") + ") set to a melody over the song's chords: stressed syllables on the beats, a breath at the end of each line, "
                               + "repeated lines sung the same. Each note carries its syllable (the score shows them).");
            p.name = "Melody with lyrics (" + instName (inst) + ")";
            perf.parts.push_back (p);
            perf.summary = "A sung line for the lyrics: " + juce::String ((int) perf.parts.back().notes.size()) + " notes, " + bars (c, c.start, c.end) + ".";
            perf.notes.add ("The local musician reads syllables and stress with simple rules; it doesn't understand meaning, rhyme or metre the way a songwriter does. Edit freely.");
            return perf;
        }
        // no lyrics: a part that follows the emotional journey in the direction
        if (c.dir.arc.empty() && c.r.emotion == "auto")
            perf.notes.add ("No lyrics and no feeling named in the direction: this plays like Compose. Try \"starts tender, then joyful\".");
        auto role = choosePart (c);
        auto inst = chooseInstrument (c, role);
        if (inst == "copy") inst = c.style->melodyInst;
        const auto range = rangeFor (inst, role);
        PartParams pp; pp.seed = (juce::uint64) c.r.seed * 11 + 5; pp.registerShift = (int) c.dir.registerShift;
        auto notes = playRole (c, role, c.start, c.end, range, pp);
        juce::StringArray journey; for (auto& a : c.dir.arc) journey.add (a.second.name);
        perf.parts.push_back (makePart (c, role, inst, c.start, c.end, notes,
                                        "A " + roleTitle (role).toLowerCase() + " that follows the direction" + (journey.isEmpty() ? juce::String() : ": " + journey.joinIntoString (" > "))
                                            + ". Register, density and dynamics move with the feeling; " + styleWhy (c) + "."));
        perf.summary = roleTitle (role) + " on " + instName (inst) + (journey.isEmpty() ? juce::String() : ", " + journey.joinIntoString (" > ")) + ".";
        return perf;
    }

    // ---------------------------------------------------------------- Humanise
    Performance humaniseMode (Ctx& c)
    {
        Performance perf; perf.mode = Mode::Humanise;
        if (c.r.sourceTrackId == 0 || c.r.sourceNotes.empty()) { perf.notes.add ("Pick a MIDI track with notes in this part of the song to humanise."); return perf; }
        const bool drums = looksLikeDrums (c.r.sourceNotes, c.r.sourceInstrument);
        auto notes = humanise (c, c.r.sourceNotes, drums, juce::jmax (0.15f, c.humanFeel), perf.notes);
        const auto* src = c.s.find (c.r.sourceTrackId);
        Part p;
        p.role = drums ? "drums" : "humanised"; p.instrument = "copy"; p.sourceTrackId = c.r.sourceTrackId; p.replacesSource = c.r.replaceSource;
        p.name = (src != nullptr ? src->name : juce::String ("Part")) + " (humanised)";
        p.startBeat = c.start; p.endBeat = c.end;
        p.why = "The same notes, played: timing in the song's groove, dynamics from the bar and the phrase" + juce::String (drums ? ", a laid-back backbeat" : ", chords spread like a strum")
                + ". Human Feel " + juce::String (juce::roundToInt (c.humanFeel * 100)) + "%, Expression " + juce::String (juce::roundToInt (c.expression * 100)) + "%.";
        tidy (notes, c.start, c.end + 1.0);
        p.notes = notes;
        perf.parts.push_back (p);
        double moved = 0; size_t k = 0;
        auto sorted = c.r.sourceNotes; std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        for (; k < std::min (sorted.size(), notes.size()); ++k) moved += std::abs (notes[k].start - sorted[k].start);
        perf.summary = "Humanised " + juce::String ((int) notes.size()) + " notes (timing moved " + juce::String (k > 0 ? moved / (double) k * 60000.0 / c.s.bpm : 0.0, 1) + " ms on average).";
        return perf;
    }

    // ---------------------------------------------------------------- Variations
    Performance variationsMode (Ctx& c)
    {
        Performance perf; perf.mode = Mode::Variations;
        if (c.r.sourceTrackId == 0 || c.r.sourceNotes.empty()) { perf.notes.add ("Pick a MIDI track with notes in this part of the song to vary."); return perf; }
        const bool drums = looksLikeDrums (c.r.sourceNotes, c.r.sourceInstrument);
        const auto* src = c.s.find (c.r.sourceTrackId);
        const int n = juce::jlimit (1, 3, c.r.variations);
        for (int k = 0; k < n; ++k)
        {
            juce::String label; float changed = 0;
            auto notes = vary (c, c.r.sourceNotes, drums, k, c.complexity, label, changed);
            feel (c, notes, drums);
            Part p;
            p.role = drums ? "drums" : "variation"; p.instrument = "copy"; p.sourceTrackId = c.r.sourceTrackId; p.replacesSource = c.r.replaceSource;
            p.alternative = k;
            p.name = (src != nullptr ? src->name : juce::String ("Part")) + " (variation " + juce::String (k + 1) + ", " + label + ")";
            p.startBeat = c.start; p.endBeat = c.end;
            p.why = "Variation " + juce::String (k + 1) + " (" + label + "): " + juce::String (juce::roundToInt (changed * 100)) + "% of the notes changed" + juce::String (drums ? ", the groove kept." : ", kept in the song's harmony.") + " Complexity sets how far it goes.";
            p.notes = notes;
            perf.parts.push_back (p);
        }
        perf.summary = juce::String (n) + " variations of " + (src != nullptr ? src->name : juce::String ("the part")) + ": pick one to hear and add.";
        return perf;
    }

    // ---------------------------------------------------------------- Arrange
    Performance arrangeMode (Ctx& c)
    {
        Performance perf; perf.mode = Mode::Arrange;
        // which parts: the one asked for, or what the song is missing (up to three)
        juce::StringArray roles;
        if (c.r.part != "auto" && c.r.part.isNotEmpty()) roles.add (c.r.part);
        else if (c.r.instrument != "auto" && c.r.instrument != "copy" && findInstrument (c.r.instrument) != nullptr) roles.add (choosePart (c));
        else
        {
            if (c.s.missing.contains ("bass")) roles.add ("bass");
            if (c.s.missing.contains ("harmony")) roles.add ("chords");
            if (c.s.missing.contains ("melody") && c.s.leadVocalId == 0) roles.add ("melody");
            if (roles.isEmpty()) { roles.add ("pad"); roles.add (c.s.leadVocalId != 0 ? "counter" : "arp"); }
            if (roles.size() > 3) roles.removeRange (3, roles.size() - 3);
        }
        // sections inside the region
        std::vector<Section> secs;
        for (auto& s : c.s.sections)
        {
            const double a = juce::jmax (c.start, s.startBeat), b = juce::jmin (c.end, s.endBeat);
            if (b - a >= c.bar() - 1.0e-6) { Section x = s; x.startBeat = a; x.endBeat = b; secs.push_back (x); }
        }
        if (secs.empty()) { Section x; x.startBeat = c.start; x.endBeat = c.end; x.name = "part"; x.label = "A"; x.energy = 0.6f; secs.push_back (x); }
        juce::StringArray plan;
        for (auto& role : roles)
        {
            auto inst = chooseInstrument (c, role);
            if (inst == "copy") inst = role == "bass" ? c.style->bassInst : c.style->chordsInst;
            const auto range = rangeFor (inst, role);
            std::vector<Note> all;
            juce::StringArray where;
            for (auto& s : secs)
            {
                // what this part does in this kind of section
                const float e = s.energy;
                bool plays = true; float density = 0.5f, vel = 1.0f; int reg = 0; juce::String r2 = role;
                if (s.name == "intro") { plays = role == "pad" || role == "chords" || role == "arp"; density = 0.3f; vel = 0.8f; if (role == "chords") r2 = "pad"; }
                else if (s.name == "outro") { plays = role != "melody" && role != "counter"; density = 0.25f; vel = 0.75f; if (role == "chords") r2 = "pad"; }
                else if (s.name == "verse") { density = 0.4f + 0.2f * e; vel = 0.88f; if (role == "counter") density = 0.3f; }
                else if (s.name == "chorus") { density = 0.6f + 0.2f * e; vel = 1.05f; reg = role == "melody" || role == "counter" ? 2 : 0; }
                else if (s.name == "bridge") { density = 0.45f; vel = 0.92f; if (role == "chords") r2 = "pad"; if (role == "counter" && c.s.leadVocalId == 0) r2 = "melody"; }
                else density = 0.35f + 0.35f * e;
                if (! plays) continue;
                PartParams pp;
                pp.density = density; pp.velocity = vel; pp.registerShift = reg + (int) c.dir.registerShift;
                // the same music when a section comes back: the seed follows the section's letter
                pp.seed = (juce::uint64) c.r.seed * 101 + (juce::uint64) (s.label.isEmpty() ? 0 : (int) s.label[0]) * 7919 + (juce::uint64) role.hashCode();
                auto part = playRole (c, r2, s.startBeat, s.endBeat, range, pp);
                all.insert (all.end(), part.begin(), part.end());
                where.add (s.name + " " + s.label + (r2 != role ? " (as " + roleTitle (r2).toLowerCase() + ")" : juce::String()));
            }
            if (all.empty()) continue;
            Part p = makePart (c, role, inst, c.start, c.end, all,
                               roleTitle (role) + " across the song: " + where.joinIntoString (", ") + ". Quiet sections get less, choruses the most; a section that returns gets the same music. " + styleWhy (c) + ".");
            perf.parts.push_back (p);
            plan.add (roleTitle (role) + " on " + instName (inst));
        }
        juce::StringArray secNames; for (auto& s : secs) secNames.add (s.name);
        perf.summary = "An arrangement over " + juce::String ((int) secs.size()) + " sections (" + secNames.joinIntoString (", ") + "): " + plan.joinIntoString (", ") + ".";
        if (c.s.sections.size() <= 1) perf.notes.add ("The song didn't show distinct sections, so the parts play the same way throughout.");
        return perf;
    }
}

namespace
{
    Performance performOnce (const Session& s, const Request& r, Ctx*& keep, std::unique_ptr<Ctx>& owner)
    {
        owner = std::make_unique<Ctx> (s, r);
        auto& c = *owner;
        setupCtx (c);
        keep = &c;
        switch (r.mode)
        {
            case Mode::Compose:    return compose (c);
            case Mode::Interpret:  return interpretMode (c);
            case Mode::Humanise:   return humaniseMode (c);
            case Mode::Variations: return variationsMode (c);
            case Mode::Arrange:    return arrangeMode (c);
        }
        return {};
    }

    float meanScore (const Session& s, const Ctx& c, const Performance& p)
    {
        if (p.parts.empty()) return 0;
        float sum = 0;
        for (auto& part : p.parts) sum += evaluate (s, c.dir.intent, part, c.improvise).overall;
        return sum / (float) p.parts.size();
    }
}

Performance perform (const Session& s, const Request& r)
{
    // Compose, Interpret and Arrange write new music: a few candidates are played and the best one is kept
    const bool writes = r.mode == Mode::Compose || r.mode == Mode::Interpret || r.mode == Mode::Arrange;
    std::unique_ptr<Ctx> best, cur;
    Ctx* c = nullptr;
    Performance perf;
    float bestScore = -1;
    const int candidates = writes ? 4 : 1;
    juce::StringArray tried;
    for (int k = 0; k < candidates; ++k)
    {
        Request rk = r;
        rk.seed = r.seed + (juce::int64) k * 7919;
        auto p = performOnce (s, rk, c, cur);
        const float sc = writes ? meanScore (s, *c, p) : 1.0f;
        if (writes) tried.add (juce::String (juce::roundToInt (sc * 100)) + "%");
        if (sc > bestScore) { bestScore = sc; perf = std::move (p); best = std::move (cur); }
        if (! writes) break;
    }
    Ctx& ctx = *best;
    // listening back: each part is checked, refined when it falls short, then played with Human Feel
    juce::StringArray report;
    const bool humanTiming = r.mode == Mode::Humanise || r.mode == Mode::Variations;
    for (auto& part : perf.parts)
    {
        auto ev = evaluate (s, ctx.dir.intent, part, ctx.improvise, humanTiming);
        // the in-place fixes are always worth doing (they change nothing that's fine)
        {
            juce::StringArray fixes;
            refineInPlace (s, ctx.dir.intent, part, ctx.improvise, fixes);
            if (! fixes.isEmpty())
            {
                ev = evaluate (s, ctx.dir.intent, part, ctx.improvise, humanTiming);
                report.add ("Refined " + part.name + ": " + fixes.joinIntoString ("; ") + ".");
            }
        }
        part.evaluation = ev.toVar();
        report.add ("Listened back to " + part.name + ": " + ev.summary() + (ev.problems.isEmpty() ? juce::String (".") : ". Still: " + ev.problems.joinIntoString ("; ") + "."));
        if (! humanTiming && part.instrument != "copy") feel (ctx, part.notes, part.role == "drums");
    }
    if (writes && candidates > 1) report.insert (0, "Played " + juce::String (candidates) + " takes and kept the best (" + tried.joinIntoString (", ") + ").");
    perf.basedOn = s.fingerprint;
    for (auto& n : ctx.notes) perf.notes.addIfNotAlreadyThere (n);
    for (auto& n : report) perf.notes.add (n);
    return perf;
}

// -----------------------------------------------------------------------------
namespace
{
    class LocalProvider : public Provider
    {
    public:
        juce::String getName() const override { return juce::String (juce::CharPointer_UTF8 ("lim\xc3\xb3n con sal local musician 0.2")); }
        bool isLocal() const override { return true; }
        juce::String perform (const juce::String& sessionJson, const juce::String& requestJson, juce::String& error) override
        {
            juce::var sv, rv;
            if (juce::JSON::parse (sessionJson, sv).failed()) { error = "The session isn't valid JSON."; return {}; }
            if (juce::JSON::parse (requestJson, rv).failed()) { error = "The request isn't valid JSON."; return {}; }
            Session s;
            if (! sessionFromVar (sv, s, error)) return {};
            juce::StringArray problems;
            const auto r = Request::fromVar (rv, problems);
            if (! problems.isEmpty() && rv["schema"].toString() != "limon.request/1") { error = problems[0]; return {}; }
            auto perf = lcs::perform (s, r);
            perf.provider = getName();
            for (auto& p : problems) perf.notes.add (p);
            return perf.toJson();
        }
    };
}

std::unique_ptr<Provider> createLocalProvider() { return std::make_unique<LocalProvider>(); }

}
