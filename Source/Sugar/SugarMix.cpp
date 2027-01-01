#include "SugarLocal.h"

// =============================================================================
//  sugar. — Mix: tone, dynamics and space, decided from measurements
//
//    EQ        kick / bass separation from where each one's low end actually sits,
//              complementary cuts where two parts cover each other (masking),
//              vocal presence when the vocal is buried, a little tonal shaping.
//    Dynamics  compression with attack and release from how often the part hits
//              and the tempo, transient shaping toward the genre's punch, bus
//              compression on submixes of drums or vocals.
//    Space     pans, stereo width on parts that are already stereo, reverb and
//              vocal delay sized by tempo and genre.
//
//  Warmth    tonal balance (low shelves up / highs down), saturation on the bass
//  Intensity how strong compression, transients and corrections are
//  Space     pan spread, width, reverb and delay
//
//  Every part keeps its loudness: when processing changes it, the evaluation sets
//  the fader back (or the effect's own output, when the fader is automated).
// =============================================================================
namespace rs::sugar::local
{

namespace
{
    int priority (Role r)
    {
        switch (r)
        {
            case Role::LeadVocal: return 10; case Role::Kick: return 9; case Role::Snare: return 8; case Role::Bass: return 8;
            case Role::Lead: return 7; case Role::Drums: return 7; case Role::BackingVocal: return 5; case Role::Harmonic: return 4;
            case Role::Percussion: return 3; case Role::HiHat: return 3; case Role::Fx: return 2; default: return 1;
        }
    }

    bool hasReverb (const T& t)   { for (auto& f : t.fx) if (! f.bypassed && (f.type == "builtin:reverb" || f.type == "builtin:shimmer" || f.type == "builtin:spring" || f.type.containsIgnoreCase ("reverb"))) return true; return false; }
    bool hasDelay (const T& t)    { for (auto& f : t.fx) if (! f.bypassed && (f.type == "builtin:delay" || f.type == "builtin:dubdelay" || f.type == "builtin:analogdelay" || f.type.containsIgnoreCase ("delay"))) return true; return false; }
    bool hasDynamics (const T& t) { for (auto& f : t.fx) if (! f.bypassed && (f.type == "builtin:compressor" || f.type == "builtin:buscomp" || f.type == "builtin:multiband" || f.type == "builtin:limiter" || f.type == "builtin:sustainer" || f.type.containsIgnoreCase ("compress"))) return true; return false; }
    bool hasWidth (const T& t)    { for (auto& f : t.fx) if (! f.bypassed && (f.type == "builtin:widener" || f.type == "builtin:chorus" || f.type.containsIgnoreCase ("wide"))) return true; return false; }

    float beatMs (double bpm) { return (float) (60000.0 / juce::jmax (40.0, bpm)); }
}

Plan proposeMix (const S& s, const Knobs& k)
{
    Plan plan;
    plan.mode = Mode::Mix;
    const Genre& g = *k.genre;
    const float strength = 0.5f + 0.7f * k.intensity;
    std::map<int, std::unique_ptr<EqBuilder>> eqs;
    auto eqFor = [&] (const T& t) -> EqBuilder& { auto& e = eqs[t.id]; if (e == nullptr) e = std::make_unique<EqBuilder> (t, -1); return *e; };
    auto ok = [&] (const T* t) { return t != nullptr && t->usable() && ! k.kept (*t); };
    auto may = [&] (const T* t, Proc p) { return ok (t) && k.may (*t, p); };
    auto rule = [&] (const T* t, RuleKind r) { return t != nullptr ? k.intent.find (r, t->role, t->name) : nullptr; };
    // how much a part matters: what it is in the song first, then what kind of part it is
    auto rank = [&] (const T* t)
    {
        int p = 0;
        switch (k.priorityOf (*t)) { case Priority::Foreground: p = 40; break; case Priority::Foundation: p = 30; break; case Priority::Supporting: p = 20; break; case Priority::Atmospheric: p = 10; break; default: p = 15; }
        return p + priority (t->role);
    };
    int eqMoves = 0, comps = 0, punches = 0, spaces = 0, pans = 0, busComps = 0, levels = 0;
    std::map<int, float> raised;   // level-first moves, dB
    auto raise = [&] (const T* t, float db, const juce::String& why)
    {
        if (! may (t, Proc::Level) || t->volAuto || std::abs (db) < 0.5f) return false;
        addTrackVolume (plan, *t, db, why);
        raised[t->id] += db; ++levels;
        return true;
    };

    // ---------------- levels first ----------------
    // Sugar 0.3: a part that is lost because it is simply too quiet for what it is in the song comes up on its
    // fader before anything is cut out of the parts around it.
    const bool levelsDone = k.inFull;   // Full Sugar's Balance stage already set the levels: only what the direction asks
    auto gapOf = [&] (const T* t) { return levelsDone ? 0.0f : levelGap (s, k, *t); };

    // ---------------- EQ ----------------
    // kick and bass, as loud as each other as the genre has them (whether or not they overlap: a bass far under
    // the kick doesn't overlap it, it's simply lost)
    {
        const T* kick = s.kickBass.valid ? s.find (s.kickBass.kickId) : nullptr;
        const T* bass = s.kickBass.valid ? s.find (s.kickBass.bassId) : nullptr;
        for (auto& t : s.tracks)
        {
            if (! t.usable()) continue;
            if (t.role == Role::Kick && (kick == nullptr || t.L > kick->L) && ! s.kickBass.valid) kick = &t;
            if (t.role == Role::Bass && (bass == nullptr || t.L > bass->L) && ! s.kickBass.valid) bass = &t;
        }
        if (kick != nullptr && bass != nullptr)
        {
            if (ok (bass) && ok (kick) && raised.count (bass->id) == 0 && kick->L > -70.0f && bass->L > -70.0f)
            {
                const float usual = usualOffset (Role::Bass, k.priorityOf (*bass), k.genre) - usualOffset (kick->role, k.priorityOf (*kick), k.genre);
                const float now = bass->L - kick->L;
                const float need = usual - now;   // dB the bass is short of the kick, against the genre's usual gap
                if (need >= 2.0f)
                {
                    const float up = juce::jmin (4.0f, need - 0.5f);
                    raise (bass, up, bass->name + ": " + signedDb (up) + ": the bass is " + juce::String (-now, 1) + " LU under the kick, where about " + juce::String (-usual, 1)
                                     + " is usual for " + g.name + "; a quieter bass gets lost under the kick, so it comes up before any EQ.");
                }
            }
        }
    }
    // kick and bass: each gets out of the way of the other's fundamental, when it needs to
    if (s.kickBass.valid && s.kickBass.overlap > 0.35f)
    {
        const T* kick = s.find (s.kickBass.kickId);
        const T* bass = s.find (s.kickBass.bassId);
        const float kHz = s.kickBass.kickHz, bHz = s.kickBass.bassHz;
        const float overlapShare = juce::jmin (1.0f, s.kickBass.overlap / 0.6f);
        bool bassCutOk = may (bass, Proc::Cut) && rule (bass, RuleKind::Weight) == nullptr && (bass == nullptr || raised.count (bass->id) == 0);
        // a bass that is too quiet for what it is: more bass, not less. Against the anchor (the vocal), and against
        // the kick itself: how far apart the two usually sit in this genre is the relationship that makes them
        // both heard (Sugar 0.3; measured as K-weighted loudness, not as hearing)
        if (ok (bass) && raised.count (bass->id) == 0 && gapOf (bass) >= 1.0f)
        {
            const float up = juce::jmin (3.0f, gapOf (bass));
            if (raise (bass, up, bass->name + ": " + signedDb (up) + ": the bass sits " + juce::String (gapOf (bass), 1) + " LU under where a " + priorityName (k.priorityOf (*bass))
                                 + " bass usually sits (K-weighted loudness); more level before any cuts."))
                bassCutOk = false;
        }
        if (ok (bass) && ! bassCutOk && s.kickBass.bassOverKickDb > 0.0f && ! may (bass, Proc::Cut))
            plan.notes.add (bass->name + ": the direction protects the bass's low end, so the kick and bass are separated without cutting the bass.");
        // cut the bass at the kick only when the bass actually covers the kick's hits (it's as loud or louder there)
        if (bassCutOk && kHz >= 35.0f && kHz <= 110.0f && s.kickBass.bassOverKickDb > -1.0f)
        {
            EqBuilder::Band b; b.type = 1; b.freq = kHz; b.q = 1.6f; b.dyn = true;
            b.range = -(1.5f + 2.0f * k.intensity) * overlapShare;
            b.thr = juce::jlimit (-60.0f, 0.0f, detectorLevel (bass->m, kHz, false));
            b.att = 5; b.rel = 90;
            b.why = "the bass is " + signedDb (s.kickBass.bassOverKickDb) + " against the kick when it hits (" + juce::String (juce::roundToInt (s.kickBass.overlap * 100))
                    + "% of hits within 6 dB); a dynamic dip at the kick's " + hzText (kHz) + " only when the bass gets loud there, so its weight stays";
            if (eqFor (*bass).add (b)) ++eqMoves;
        }
        else if (ok (bass) && bassCutOk && s.kickBass.bassOverKickDb <= -1.0f)
            plan.notes.add ("Kick and bass overlap, but the kick is " + signedDb (-s.kickBass.bassOverKickDb) + " over the bass when it hits: no cut in the bass needed.");
        const auto* kickPunch = rule (kick, RuleKind::Punch);
        if (may (kick, Proc::Cut) && kickPunch == nullptr && rule (kick, RuleKind::Weight) == nullptr
            && bHz >= 35.0f && bHz <= 160.0f && (bHz > kHz * 1.25f || bHz < kHz / 1.25f) && kick->role == Role::Kick)
        {
            EqBuilder::Band b; b.type = 1; b.freq = bHz; b.q = 1.6f; b.gain = -(1.0f + 1.0f * k.intensity) * overlapShare;
            b.why = "room for the bass's " + hzText (bHz) + " between kicks";
            if (eqFor (*kick).add (b)) ++eqMoves;
        }
    }
    // masking: the part that matters more comes up if it's too quiet; otherwise the one that matters less makes room
    {
        std::map<int, int> cutsPerTrack;
        for (auto& p : s.masking)
        {
            const T* a = s.find (p.a); const T* b = s.find (p.b);
            if (a == nullptr || b == nullptr) continue;
            bool asked = false;   // the direction says these two fight
            for (auto& r : k.intent.rules)
                if (r.kind == RuleKind::Resolve
                    && ((r.target.matches (a->role, a->name) && (r.other.empty() || r.other.matches (b->role, b->name)))
                        || (r.target.matches (b->role, b->name) && (r.other.empty() || r.other.matches (a->role, a->name)))))
                    asked = true;
            if (p.fraction < (asked ? 0.06f : 0.12f) || p.band < 1 || p.band > 7) continue;
            if (p.band <= 1 && ((a->role == Role::Kick && b->role == Role::Bass) || (a->role == Role::Bass && b->role == Role::Kick))) continue;   // done above
            const int pa = rank (a), pb = rank (b);
            if (pa == pb) continue;
            const T* low = pa < pb ? a : b; const T* high = pa < pb ? b : a;
            if (raised.count (high->id) == 0 && gapOf (high) >= 1.0f)
            {
                const float up = juce::jmin (2.5f, gapOf (high));
                if (raise (high, up, high->name + ": " + signedDb (up) + ": it is covered by " + low->name + " and sits " + juce::String (gapOf (high), 1) + " LU under its usual place; level first."))
                    continue;
            }
            if (! may (low, Proc::Cut) || cutsPerTrack[low->id] >= 3) continue;
            if (low->role == Role::Kick || low->role == Role::Bass) continue;   // their low end is theirs
            EqBuilder::Band band; band.type = 1; band.freq = bandCentre (p.band); band.q = 1.4f;
            band.gain = -juce::jlimit (1.0f, 4.0f, (1.0f + 2.5f * k.intensity) * juce::jmin (1.0f, p.fraction / 0.3f));
            band.why = "it covers the " + juce::String (roleName (high->role)) + " (" + high->name + ", " + priorityName (k.priorityOf (*high)) + ") around " + hzText (band.freq) + " "
                       + juce::String (juce::roundToInt (p.fraction * 100)) + "% of the time" + (asked ? " (you asked to separate them)" : "");
            if (eqFor (*low).add (band)) { ++cutsPerTrack[low->id]; ++eqMoves; }
        }
    }
    // the lead vocal: level first when it's too quiet, presence EQ for what the fader can't do
    if (const T* v = s.lead(); ok (v))
    {
        const auto* pres = rule (v, RuleKind::Presence);
        float up = 0;
        if (gapOf (v) >= 1.0f) up = juce::jmin (3.0f, gapOf (v));
        if (pres != nullptr && ! pres->keepOnly) up = juce::jmax (up, 1.0f);
        if (up > 0 && raise (v, up, v->name + ": " + signedDb (up) + (pres != nullptr && ! pres->keepOnly ? " (you asked for it more present)" : ": the vocal sits under its usual place") + "; level before EQ.")) {}
        else up = 0;
        const bool buried = s.vocal.valid && s.vocal.vocalId == v->id && (s.vocal.presenceToRestDb + up < 0.0f || (s.vocal.buriedFraction > 0.3f && up < 1.0f));
        if ((buried || (pres != nullptr && ! pres->keepOnly)) && may (v, Proc::ToneEq))
        {
            EqBuilder::Band b; b.type = 1; b.freq = v->m.sib95 > 4.0f ? 2200.0f : 3000.0f; b.q = 0.9f;
            b.gain = juce::jlimit (1.0f, 3.0f, 1.0f + 0.5f * -(s.vocal.presenceToRestDb + up)) * strength;
            b.why = "the vocal's 1-8 kHz is " + juce::String (s.vocal.presenceToRestDb, 1) + " dB against everything else there (buried " + juce::String (juce::roundToInt (s.vocal.buriedFraction * 100)) + "% of the time)"
                    + (up > 0 ? ", still short after " + signedDb (up) + " of level" : juce::String());
            if (eqFor (*v).add (b)) ++eqMoves;
        }
        if (k.w < 0.2f && v->m.bands[8] < v->m.bands[6] - 14.0f && may (v, Proc::ToneEq))
        {
            EqBuilder::Band b; b.type = 2; b.freq = 10000.0f; b.q = 0.7f; b.gain = juce::jlimit (0.5f, 2.0f, 1.5f - k.w * 2.0f);
            b.why = "little air above 8 kHz";
            if (eqFor (*v).add (b)) ++eqMoves;
        }
    }
    // other parts the direction wants more present or heavier: level first, then a gentle tone move
    for (auto& t : s.tracks)
    {
        if (! ok (&t) || t.role == Role::LeadVocal) continue;
        if (auto* r = rule (&t, RuleKind::Presence); r != nullptr && ! r->keepOnly)
        {
            if (raised.count (t.id) == 0) raise (&t, 1.5f, t.name + ": +1.5 dB, you asked for it more present; level first.");
            if (may (&t, Proc::ToneEq) && t.role != Role::Kick && t.role != Role::Bass)
            {
                EqBuilder::Band b; b.type = 1; b.freq = 2500.0f; b.q = 0.9f; b.gain = 1.0f + 0.5f * k.intensity;
                b.why = "more presence, as asked";
                if (eqFor (t).add (b)) ++eqMoves;
            }
        }
        if (auto* r = rule (&t, RuleKind::Weight); r != nullptr && ! r->keepOnly && may (&t, Proc::ToneEq))
        {
            EqBuilder::Band b; b.type = 0; b.freq = t.role == Role::Bass || t.role == Role::Kick ? 80.0f : 200.0f; b.q = 0.7f; b.gain = 1.0f + 1.0f * k.intensity;
            b.why = "more weight, as asked (a shelf, not a cut elsewhere)";
            if (eqFor (t).add (b)) ++eqMoves;
        }
    }
    // tonal shaping with Warmth (chords / keys and the lead instrument)
    if (std::abs (k.w) >= 0.25f)
        for (auto& t : s.tracks)
        {
            if (! may (&t, Proc::ToneEq) || (t.role != Role::Harmonic && t.role != Role::Lead)) continue;
            EqBuilder::Band lo; lo.type = 0; lo.freq = 220.0f; lo.q = 0.7f; lo.gain = 1.5f * k.w;
            lo.why = k.w > 0 ? "Warmth: more body" : "Warmth turned down: less low-mid weight";
            EqBuilder::Band hi; hi.type = 2; hi.freq = 8000.0f; hi.q = 0.7f; hi.gain = -1.0f * k.w;
            hi.why = k.w > 0 ? "Warmth: softer top" : "brighter top";
            if (eqFor (t).add (lo)) ++eqMoves;
            if (eqFor (t).add (hi)) ++eqMoves;
        }
    for (auto& [id, e] : eqs) if (auto* t = s.find (id)) e->emit (plan, t->name);

    // ---------------- dynamics ----------------
    const float gc = juce::jmin (1.0f, g.compression + (k.intent.control ? 0.25f : 0.0f));   // "controlled" asks for a little more
    for (auto& t : s.tracks)
    {
        if (! ok (&t)) continue;
        const auto& m = t.m;
        const float spread = m.p90 - m.p10;
        const bool tight = rule (&t, RuleKind::Tight) != nullptr;
        if (! hasDynamics (t) && may (&t, Proc::Dynamics))
        {
            if (t.isVocal())
            {
                const bool lead = t.role == Role::LeadVocal;
                const float ratio = juce::jlimit (1.5f, 6.0f, (lead ? 2.5f : 3.0f) + 1.5f * k.intensity * (0.5f + gc));
                const float below = juce::jlimit (2.0f, 9.0f, (lead ? 3.0f : 4.0f) + 3.0f * k.intensity * (0.5f + gc));   // under the loud phrases (p90)
                const float attack = m.onsets > 3.0f ? 8.0f : 15.0f;
                const float release = juce::jlimit (50.0f, 200.0f, 1000.0f / juce::jmax (1.0f, m.onsets * 2.0f));
                addInsert (plan, t.id, "builtin:compressor", -1,
                           { { "threshold", juce::jlimit (-60.0f, 0.0f, m.p90 - below) }, { "ratio", ratio }, { "attack", attack }, { "release", release }, { "makeup", 0.0f }, { "mix", 100.0f } },
                           t.name + ": holds the " + juce::String (roleName (t.role)) + " steady (" + juce::String (ratio, 1) + ":1 from " + juce::String (below, 1) + " dB under its loud phrases; attack "
                               + juce::String (attack, 0) + " ms keeps the consonants, release " + juce::String (juce::roundToInt (release)) + " ms from its " + juce::String (m.onsets, 1) + " syllables a second).");
                ++comps;
            }
            else if (t.role == Role::Bass && m.p10 > -100.0f && (m.crest > 12.0f || spread > 12.0f))
            {
                const float release = juce::jlimit (60.0f, 250.0f, beatMs (s.bpm) / 2.0f);
                addInsert (plan, t.id, "builtin:compressor", -1,
                           { { "threshold", juce::jlimit (-60.0f, 0.0f, m.p90 - 4.0f) }, { "ratio", 3.0f + k.intensity * (0.5f + gc) }, { "attack", 25.0f }, { "release", release }, { "makeup", 0.0f }, { "mix", 100.0f } },
                           t.name + ": notes jump " + juce::String (spread, 0) + " dB; compression keeps the low end even (25 ms attack lets each note's start through, release "
                               + juce::String (juce::roundToInt (release)) + " ms = an eighth note at " + juce::String (juce::roundToInt (s.bpm)) + " BPM).");
                ++comps;
            }
            else if ((t.role == Role::Harmonic || (tight && t.role != Role::Kick && t.role != Role::Snare)) && m.p10 > -100.0f && spread > (tight ? 10.0f : 20.0f) && (gc >= 0.5f || tight))
            {
                addInsert (plan, t.id, "builtin:compressor", -1,
                           { { "threshold", juce::jlimit (-60.0f, 0.0f, m.p90 - 3.0f) }, { "ratio", 2.0f }, { "attack", 20.0f }, { "release", 150.0f }, { "makeup", 0.0f }, { "mix", 100.0f } },
                           t.name + ": a gentle 2:1 for a part that jumps " + juce::String (spread, 0) + " dB.");
                ++comps;
            }
        }
        // transients: kick and snare toward the genre's punch
        const auto* punchRule = rule (&t, RuleKind::Punch);
        if ((t.role == Role::Kick || t.role == Role::Snare || (punchRule != nullptr && ! punchRule->keepOnly)) && (g.transientTarget > 0.0f || punchRule != nullptr)
            && ! t.hasAny ({ "punch" }) && may (&t, Proc::Transient))
        {
            const float target = juce::jmax (g.transientTarget, 6.0f) + k.punch + (punchRule != nullptr && ! punchRule->keepOnly ? 2.0f : 0.0f);
            const float need = target - m.transient;
            if (need > 1.5f)
            {
                const float attack = juce::jlimit (10.0f, 60.0f, need * 8.0f * (0.5f + g.punch) * strength);
                const float sustain = t.role == Role::Kick && g.punch >= 0.6f ? -10.0f * k.intensity : 0.0f;
                addInsert (plan, t.id, "builtin:punch", -1, { { "attack", attack }, { "sustain", sustain }, { "mix", 100.0f }, { "output", 0.0f } },
                           t.name + ": hits stand " + juce::String (m.transient, 1) + " dB out; " + g.name + " wants about " + juce::String (target, 0) + " dB, so Punch sharpens the attack"
                               + (sustain < 0 ? " and shortens the tail." : "."));
                ++punches;
            }
        }
    }
    // bus compression on submixes that carry drums or vocals
    for (auto& sub : s.tracks)
    {
        if (! sub.isSubmix || sub.mute || sub.m.active < 0.01f || hasDynamics (sub) || k.kept (sub) || ! k.may (sub, Proc::Dynamics)) continue;
        int drums = 0, vox = 0;
        for (auto& t : s.tracks)
            if (t.submixId == sub.id && t.usable())
            {
                if (t.role == Role::Kick || t.role == Role::Snare || t.role == Role::Drums || t.role == Role::Percussion || t.role == Role::HiHat) ++drums;
                if (t.isVocal()) ++vox;
            }
        if (drums < 2 && vox < 2) continue;
        const bool isDrums = drums >= vox;
        addInsert (plan, sub.id, "builtin:buscomp", -1,
                   { { "threshold", juce::jlimit (-40.0f, 0.0f, sub.m.p50 + (isDrums ? 2.0f : 4.0f)) }, { "ratio", isDrums ? 2.0f + 2.0f * k.intensity * gc : 2.0f }, { "attack", isDrums ? 30.0f : 10.0f },
                     { "relrms", 300.0f }, { "schp", isDrums ? 80.0f : 120.0f }, { "knee", 6.0f }, { "makeup", 0.0f }, { "mix", isDrums ? 70.0f : 100.0f } },
                   sub.name + ": glues its " + juce::String (isDrums ? drums : vox) + (isDrums ? " drum parts" : " vocals") + " together"
                       + (isDrums ? " (30 ms attack keeps the hits, 70% mix keeps them natural)." : "."));
        ++busComps;
    }

    // ---------------- space ----------------
    const float sp = k.space;
    // pans (not when Balance already set them in Full Sugar)
    if (! k.inFull)
    {
        for (auto& t : s.tracks)
        {
            if (! may (&t, Proc::Pan) || t.panAuto) continue;
            const bool centre = t.role == Role::LeadVocal || t.role == Role::Kick || t.role == Role::Bass || t.role == Role::Snare;
            if (centre && std::abs (t.pan) > 0.25f)
            {
                addTrackPan (plan, t, std::round (t.pan * 0.5f * 1000.0f) / 1000.0f, t.name + ": halfway back to the centre (the " + juce::String (roleName (t.role)) + " anchors the mix).");
                ++pans;
            }
        }
        if (sp >= 0.2f)
            for (auto r : { Role::BackingVocal, Role::Harmonic, Role::Percussion, Role::HiHat })
            {
                std::vector<const T*> grp;
                for (auto& t : s.tracks) if (ok (&t) && t.role == r) grp.push_back (&t);
                if (grp.size() < 2) continue;
                bool allCentre = true; for (auto* t : grp) allCentre = allCentre && std::abs (t->pan) < 0.08f && ! t->panAuto;
                if (! allCentre) continue;
                const float amount = (0.2f + 0.5f * sp) * (0.6f + 0.6f * g.width);
                for (size_t i = 0; i < grp.size(); ++i)
                {
                    if (grp.size() % 2 == 1 && i == grp.size() - 1) continue;
                    const float step = grp.size() > 2 ? (float) (i / 2 + 1) / (float) ((grp.size() + 1) / 2) : 1.0f;
                    const float p = juce::jlimit (-1.0f, 1.0f, (i % 2 == 0 ? -1.0f : 1.0f) * amount * step);
                    addTrackPan (plan, *grp[i], std::round (p * 1000.0f) / 1000.0f, grp[i]->name + ": " + juce::String ((int) grp.size()) + " " + roleName (r) + " parts all in the middle, spread so each is heard.");
                    ++pans;
                }
            }
    }
    // width on parts that are already stereo
    if (sp > 0.55f && g.width >= 0.5f)
        for (auto& t : s.tracks)
        {
            if (! may (&t, Proc::Width) || hasWidth (t) || (t.role != Role::Harmonic && t.role != Role::BackingVocal && t.role != Role::Fx)) continue;
            if (t.m.width < -20.0f || t.m.monoTotal < -2.0f) continue;   // mono parts get pans; wide ones that already lose in mono stay as they are
            const float width = juce::jlimit (105.0f, 140.0f, 100.0f + (sp - 0.5f) * 80.0f * g.width);
            addInsert (plan, t.id, "builtin:widener", -1, { { "width", width }, { "spread", 0.0f }, { "bassMono", 150.0f }, { "output", 0.0f }, { "guard", 1.0f }, { "monoCheck", 0.0f } },
                       t.name + ": a little wider (" + juce::String (juce::roundToInt (width)) + "%), lows kept mono below 150 Hz and the mono guard on.");
            ++spaces;
        }
    // reverb and delay, sized by the tempo
    {
        const float roomScale = (0.4f + 1.2f * sp) * (0.5f + g.reverb);
        const float beat = beatMs (s.bpm);
        // the parts that gain most from room first; a mix doesn't need a reverb on everything
        std::vector<const T*> order;
        for (auto& t : s.tracks) if (may (&t, Proc::Space) && ! hasReverb (t)) order.push_back (&t);
        std::stable_sort (order.begin(), order.end(), [&] (const T* x, const T* y) { return rank (x) > rank (y); });
        const int maxRooms = juce::roundToInt (4.0f + 8.0f * sp);
        int rooms = 0;
        for (auto* tp : order)
        {
            const T& t = *tp;
            if (rooms >= maxRooms) break;
            if ((t.role == Role::Percussion || t.role == Role::Snare) && sp < 0.65f) continue;
            float base = 0;
            switch (t.role)
            {
                case Role::LeadVocal: base = 10; break; case Role::BackingVocal: base = 16; break; case Role::Harmonic: base = 10; break;
                case Role::Lead: base = 12; break; case Role::Snare: base = 8; break; case Role::Percussion: base = 6; break; case Role::Fx: base = 18; break;
                default: break;
            }
            if (k.priorityOf (t) == Priority::Atmospheric) base = juce::jmax (base, 14.0f);
            const float mix = juce::jlimit (0.0f, 35.0f, base * roomScale);
            if (mix < 4.0f) continue;
            const float size = juce::jlimit (20.0f, 85.0f, 20.0f + 60.0f * g.reverb + 15.0f * (sp - 0.5f));
            const float pre = t.isVocal() ? (float) juce::roundToInt (juce::jlimit (10.0f, 40.0f, beat / 16.0f)) : 10.0f;
            ++rooms;
            addInsert (plan, t.id, "builtin:reverb", -1,
                       { { "size", size }, { "damping", 50.0f }, { "width", t.role == Role::LeadVocal ? 80.0f : 100.0f }, { "predelay", pre }, { "lowcut", t.isVocal() ? 250.0f : 200.0f }, { "mix", mix } },
                       t.name + ": room (" + juce::String (mix, 0) + "% mix, size " + juce::String (size, 0) + ", " + juce::String (juce::roundToInt (pre)) + " ms pre-delay"
                           + (t.isVocal() ? " = a 64th note at " + juce::String (juce::roundToInt (s.bpm)) + " BPM" : juce::String())
                           + ", nothing below " + (t.isVocal() ? "250" : "200") + " Hz so it doesn't muddy).");
            ++spaces;
        }
        if (const T* v = s.lead(); may (v, Proc::Space) && ! hasDelay (*v) && g.delay * sp >= 0.25f)
        {
            const float mix = juce::jlimit (4.0f, 14.0f, 4.0f + 12.0f * g.delay * sp);
            addInsert (plan, v->id, "builtin:delay", -1,
                       { { "sync", 3.0f }, { "feedback", 25.0f }, { "tone", 4000.0f }, { "pingpong", sp > 0.7f ? 1.0f : 0.0f }, { "mix", mix } },
                       v->name + ": a dotted-eighth echo at " + juce::String (mix, 0) + "% (darkened to 4 kHz) for depth behind the words.");
            ++spaces;
        }
    }
    // stereo safety: parts that cancel when folded to mono
    for (auto& t : s.tracks)
        if (t.usable() && t.m.monoTotal < -4.0f)
            plan.notes.add (t.name + ": loses " + juce::String (-t.m.monoTotal, 1) + " dB in mono (its sides are out of phase). Check its stereo effects or the polarity of one channel.");

    // direction: the person's level wishes (Full Sugar's Balance stage does this itself)
    if (! k.inFull)
        for (auto& t : s.tracks)
        {
            if (! may (&t, Proc::Level)) continue;
            const float d = k.wishDb (t);
            if (std::abs (d) >= 0.5f) { addTrackVolume (plan, t, d, t.name + ": " + signedDb (d) + " as asked."); ++levels; }
        }

    plan.summary << "Mix (" << g.name << "): " << levels << " level move" << (levels == 1 ? "" : "s") << " first, " << eqMoves << " EQ move" << (eqMoves == 1 ? "" : "s") << ", " << comps << " compressor" << (comps == 1 ? "" : "s") << ", "
                 << punches << " transient shaper" << (punches == 1 ? "" : "s") << ", " << busComps << " bus compressor" << (busComps == 1 ? "" : "s") << ", "
                 << spaces << " space effect" << (spaces == 1 ? "" : "s") << ", " << pans << " pan" << (pans == 1 ? "" : "s") << ".";
    return plan;
}

}
