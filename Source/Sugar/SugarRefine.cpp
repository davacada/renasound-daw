#include "SugarLocal.h"

// =============================================================================
//  sugar. — evaluation: one round of "it measured like this, so change that"
//
//  Every mode: parts that were processed keep the loudness they were meant to
//  have (the fader, or the effect's own output when the fader is automated).
//  Clean: de-essers and levellers that did too little or too much.
//  Mix: a vocal still buried, kick and bass still on top of each other.
//  Master: the loudness target, the true-peak ceiling, and the dynamics guard
//  that stops short of the target rather than flattening the song.
// =============================================================================
namespace rs::sugar::local
{

namespace
{
    FxInsert* findInsert (Plan& p, int trackId, const juce::String& type)
    {
        for (auto& f : p.inserts) if (f.trackId == trackId && f.type == type) return &f;
        return nullptr;
    }
    float* paramOf (FxInsert& f, const juce::String& id)
    {
        for (auto& kv : f.params) if (kv.first == id) return &kv.second;
        return nullptr;
    }
    void setParam (FxInsert& f, const juce::String& id, float v)
    {
        if (auto* x = paramOf (f, id)) *x = v; else f.params.push_back ({ id, v });
    }
    ParamChange* findParam (Plan& p, int fxUid, const juce::String& id)
    {
        for (auto& c : p.params) if (c.fxUid == fxUid && c.param == id) return &c;
        return nullptr;
    }
    TrackChange* trackChange (Plan& p, int id) { for (auto& c : p.tracks) if (c.trackId == id) return &c; return nullptr; }

    bool touched (const Plan& p, int id)
    {
        for (auto& f : p.inserts) if (f.trackId == id) return true;
        for (auto& c : p.params) if (c.trackId == id) return true;
        for (auto& c : p.tracks) if (c.trackId == id && c.volume) return true;
        return false;
    }
}

bool refine (Plan& plan, const S& before, const S& after, const Knobs& k, int iteration, juce::StringArray& notes)
{
    bool changed = false;
    const juce::String round = "Round " + juce::String (iteration + 1) + ": ";

    // where each part was meant to land (fixed the first time, from the plan as the engine made it)
    if (! plan.intentSet)
    {
        for (auto& t : before.tracks)
        {
            if (! touched (plan, t.id) || ! t.usable()) continue;
            float intent = 0;
            if (auto* c = trackChange (plan, t.id); c != nullptr && c->volume) intent = gainToDb (*c->volume / juce::jmax (1.0e-5f, t.vol));
            plan.intentDb[t.id] = intent;
        }
        plan.intentSet = true;
    }

    if (plan.mode != Mode::Master)
    {
        // ---- loudness of each processed part ----
        for (auto& [id, intent] : plan.intentDb)
        {
            const T* b = before.find (id); const T* a = after.find (id);
            if (b == nullptr || a == nullptr || a->L < -70.0f) continue;
            const float dev = (b->L + intent) - a->L;
            if (std::abs (dev) <= 0.5f) continue;
            // Clean: a narrow cut that takes several dB off the whole part wasn't a resonance, it was the part itself
            if (plan.mode == Mode::Clean && dev > 3.0f)
                if (auto* eq = findInsert (plan, id, "builtin:dyneq"))
                {
                    bool undone = false;
                    for (int n = 1; n <= 6; ++n)
                    {
                        auto* q = paramOf (*eq, "q" + juce::String (n)); auto* on = paramOf (*eq, "on" + juce::String (n)); auto* fr = paramOf (*eq, "freq" + juce::String (n));
                        if (q == nullptr || *q < 4.0f || (on != nullptr && *on < 0.5f)) continue;
                        setParam (*eq, "on" + juce::String (n), 0.0f);
                        notes.add (round + b->name + ": the narrow cut at " + hzText (fr ? *fr : 0.0f) + " took " + juce::String (dev, 1) + " dB off the whole part: that peak is the part itself, so it's left alone.");
                        plan.notes.addIfNotAlreadyThere (b->name + ": the peak at " + hzText (fr ? *fr : 0.0f) + " looked like a resonance but is most of the sound; Clean left it.");
                        undone = changed = true;
                    }
                    if (undone) continue;   // measure again before touching the fader
                }
            if (! b->volAuto && k.may (*b, Proc::Level))
            {
                auto* c = trackChange (plan, id);
                const float now = c != nullptr && c->volume ? *c->volume : b->vol;
                float want = now * dbToGain (dev);
                want = juce::jlimit (b->vol * dbToGain (-12.0f), b->vol * dbToGain (12.0f), want);
                const float nv = juce::jlimit (0.0f, 1.5f, want);
                // a fader at its top: the rest from the effect Sugar added
                if (want > 1.5f + 1.0e-3f)
                    if (auto* comp = findInsert (plan, id, "builtin:compressor"))
                    {
                        auto* mk = paramOf (*comp, "makeup");
                        const float add = gainToDb (want / 1.5f);
                        setParam (*comp, "makeup", juce::jlimit (0.0f, 24.0f, (mk ? *mk : 0.0f) + add));
                        notes.add (round + b->name + ": fader at its top; compressor makeup +" + juce::String (add, 1) + " dB.");
                        changed = true;
                    }
                if (std::abs (gainToDb (nv / juce::jmax (1.0e-5f, now))) < 0.2f) continue;
                if (c == nullptr) { TrackChange tc; tc.trackId = id; plan.tracks.push_back (tc); c = &plan.tracks.back(); }
                const bool first = ! c->volume.has_value();
                c->volume = nv;
                if (first) c->why = (c->why.isEmpty() ? juce::String() : c->why + " ") + b->name + ": the fader keeps its level where it was meant to be after processing.";
                notes.add (round + b->name + " measured " + signedDb (-dev) + " off; fader " + signedDb (dev) + ".");
                changed = true;
            }
            else if (auto* comp = findInsert (plan, id, "builtin:compressor"))
            {
                auto* mk = paramOf (*comp, "makeup");
                const float v = juce::jlimit (0.0f, 24.0f, (mk ? *mk : 0.0f) + dev);
                setParam (*comp, "makeup", v);
                notes.add (round + b->name + (b->volAuto ? " (automated fader)" : " (level kept as asked)") + ": compressor makeup " + juce::String (v, 1) + " dB.");
                changed = true;
            }
            else if (auto* eq = findInsert (plan, id, "builtin:dyneq"))
            {
                auto* o = paramOf (*eq, "output");
                setParam (*eq, "output", juce::jlimit (-18.0f, 18.0f, (o ? *o : 0.0f) + dev));
                notes.add (round + b->name + (b->volAuto ? " (automated fader)" : " (level kept as asked)") + ": EQ output " + signedDb (dev) + ".");
                changed = true;
            }
        }
    }

    if (plan.mode == Mode::Clean)
    {
        for (auto& f : plan.inserts)
        {
            const T* b = before.find (f.trackId); const T* a = after.find (f.trackId);
            if (b == nullptr || a == nullptr) continue;
            if (f.type == "builtin:deesser")
            {
                const float reduced = b->m.sib95 - a->m.sib95;
                auto* thr = paramOf (f, "threshold");
                if (thr == nullptr) continue;
                const float limit = (b->role == Role::LeadVocal ? 3.0f : 1.0f) + (1.0f - k.intensity) * 2.0f;
                if (a->m.sib95 > limit + 2.0f && reduced < 3.0f && *thr > -47.0f) { *thr -= 3.0f; notes.add (round + b->name + ": still sibilant (" + juce::String (a->m.sib95, 1) + " dB); De-esser threshold down 3 dB."); changed = true; }
                else if (reduced > 10.0f && *thr < -3.0f) { *thr += 3.0f; notes.add (round + b->name + ": de-essed by " + juce::String (reduced, 1) + " dB, more than needed (lisp risk); threshold up 3 dB."); changed = true; }
            }
            if (f.type == "builtin:compressor")
            {
                auto* thr = paramOf (f, "threshold");
                if (thr != nullptr && a->m.lra > b->m.lra - 1.0f && a->m.lra > 7.0f && *thr > -57.0f)
                { *thr -= 3.0f; notes.add (round + b->name + ": level still wanders " + juce::String (a->m.lra, 1) + " LU; compressor threshold down 3 dB."); changed = true; }
            }
        }
    }

    if (plan.mode == Mode::Mix)
    {
        // a lead vocal that's still buried comes up (at most 3 dB over the plan)
        if (before.vocal.valid && after.vocal.valid && after.vocal.presenceToRestDb < -1.0f)
            if (auto it = plan.intentDb.find (after.vocal.vocalId); it != plan.intentDb.end() && it->second < 3.0f)
            {
                it->second += 1.0f;
                notes.add (round + "the vocal is still " + juce::String (-after.vocal.presenceToRestDb, 1) + " dB under the rest where words live; +1 dB.");
                changed = true;
            }
        // kick and bass still on top of each other: level first when the bass is now too quiet for what it is, a deeper
        // (dynamic) dip at the kick only when the bass still covers the kick's hits
        const T* bassAfter = after.find (before.kickBass.bassId);
        const bool bassLow = bassAfter != nullptr && ! k.inFull && levelGap (after, k, *bassAfter) >= 1.0f;
        if (before.kickBass.valid && after.kickBass.valid && bassLow && k.may (*bassAfter, Proc::Level))
            if (auto it = plan.intentDb.find (bassAfter->id); it == plan.intentDb.end() || it->second < 3.0f)
            {
                const float up = juce::jmin (1.5f, levelGap (after, k, *bassAfter));
                plan.intentDb[bassAfter->id] += up;
                notes.add (round + bassAfter->name + " measured " + juce::String (levelGap (after, k, *bassAfter), 1) + " LU under its window: " + signedDb (up) + " (level, not EQ).");
                changed = true;
            }
        if (before.kickBass.valid && after.kickBass.valid && ! bassLow && after.kickBass.overlap > 0.35f && after.kickBass.overlap > before.kickBass.overlap - 0.1f
            && after.kickBass.bassOverKickDb > -1.0f)
            if (auto* eq = findInsert (plan, before.kickBass.bassId, "builtin:dyneq"))
                for (int n = 1; n <= 6; ++n)
                {
                    auto* fr = paramOf (*eq, "freq" + juce::String (n));
                    const bool dyn = paramOf (*eq, "dyn" + juce::String (n)) != nullptr && *paramOf (*eq, "dyn" + juce::String (n)) > 0.5f;
                    auto* g = paramOf (*eq, (dyn ? "range" : "gain") + juce::String (n));
                    if (fr == nullptr || g == nullptr || std::abs (*fr - before.kickBass.kickHz) > 2.0f) continue;
                    if (*g <= -4.5f)
                    {
                        plan.notes.addIfNotAlreadyThere ("Kick and bass still share the low end on most hits. EQ has done what it should without thinning the bass; Unmask's sidechain (coming in the next stage) separates them in time instead.");
                        break;
                    }
                    *g = juce::jmax (-4.5f, *g - 1.0f);
                    eq->why << " Deepened to " << signedDb (*g) << " after measuring.";
                    notes.add (round + "kick and bass still overlap on " + juce::String (juce::roundToInt (after.kickBass.overlap * 100)) + "% of hits; bass dip at " + hzText (*fr) + " now " + signedDb (*g) + ".");
                    changed = true;
                    break;
                }
    }

    // headroom for every mode but Master: true peaks no higher than they were (and under -1 dBTP if they were)
    const float tpLimit = plan.mode == Mode::Balance ? -1.0f : juce::jmax (-1.0f, before.master.truePeak);
    if (plan.mode != Mode::Master && after.master.truePeak > tpLimit + 0.2f && after.master.loudness > -70.0f)
    {
        const float mv = plan.master.volume ? *plan.master.volume : before.masterVolume;
        const float nv = juce::jlimit (0.0f, 1.5f, mv * dbToGain (tpLimit - 0.3f - after.master.truePeak));
        if (std::abs (gainToDb (nv / juce::jmax (0.01f, mv))) >= 0.2f)
        {
            plan.master.volume = nv;
            plan.master.why = tpLimit <= -1.0f ? "The master fader keeps the true peaks under -1 dBTP (it measured " + juce::String (after.master.truePeak, 1) + " dBTP with the changes)."
                                               : "The master fader keeps the true peaks where they were (" + juce::String (before.master.truePeak, 1) + " dBTP; Master mode deals with them).";
            notes.add (round + "true peak " + juce::String (after.master.truePeak, 1) + " dBTP; master fader " + signedDb (gainToDb (nv / juce::jmax (0.01f, mv))) + ".");
            changed = true;
        }
    }

    if (plan.mode == Mode::Master)
    {
        const auto& b = before.master; const auto& a = after.master;
        // which control sets the loudness: our limiter, or the one that was already there
        float* gain = nullptr; float* ceiling = nullptr;
        if (auto* lim = findInsert (plan, -1, "builtin:limiter")) { gain = paramOf (*lim, "gain"); ceiling = paramOf (*lim, "ceiling"); }
        else for (auto& c : plan.params) { if (c.trackId == -1 && c.param == "gain") gain = &c.value; if (c.trackId == -1 && c.param == "ceiling") ceiling = &c.value; }

        // 1. the ceiling holds
        if (ceiling != nullptr && a.truePeak > k.ceiling + 0.1f && *ceiling > -11.5f)
        {
            *ceiling = juce::jmax (-12.0f, *ceiling - (a.truePeak - k.ceiling) - 0.1f);
            notes.add (round + "true peak " + juce::String (a.truePeak, 2) + " dBTP over the " + juce::String (k.ceiling, 1) + " ceiling; limiter ceiling " + juce::String (*ceiling, 2) + ".");
            changed = true;
        }
        // 2. dynamics guard: how much of the song's peak-to-average the master may take away
        const float allowed = 3.0f + 4.0f * k.intensity + (k.targetPreset == "loud" ? 1.0f : 0.0f);
        const float crestLoss = b.crest - a.crest;
        if (gain != nullptr && crestLoss > allowed + 0.5f && *gain > 0.0f)
        {
            const float back = juce::jmin (*gain, crestLoss - allowed);
            *gain -= back;
            plan.targetCapped = true;
            for (int i = plan.notes.size(); --i >= 0;) if (plan.notes[i].startsWith ("Master stops")) plan.notes.remove (i);
            plan.notes.add ("Master stops about " + juce::String (juce::jmax (0.0f, k.targetLufs - (a.loudness - back)), 1) + " LU short of " + juce::String (k.targetLufs, 0)
                            + " LUFS: getting there would take more limiting than this Intensity allows (the peaks would lose over " + juce::String (allowed, 1)
                            + " dB against the mix). Raise Intensity, or pick a lower target, to change that.");
            notes.add (round + "the limiter took " + juce::String (crestLoss, 1) + " dB of the song's peaks (the limit at this Intensity is " + juce::String (allowed, 1) + "); gain back by " + juce::String (back, 1) + " dB.");
            changed = true;
        }
        // 3. the target
        else if (gain != nullptr && ! plan.targetCapped && std::abs (k.targetLufs - a.loudness) > 0.3f)
        {
            const float step = k.targetLufs - a.loudness;
            const float ng = juce::jlimit (0.0f, 24.0f, *gain + step);
            if (std::abs (ng - *gain) >= 0.1f)
            {
                *gain = ng;
                notes.add (round + "measured " + juce::String (a.loudness, 1) + " LUFS against " + juce::String (k.targetLufs, 1) + "; limiter gain " + juce::String (ng, 1) + " dB.");
                changed = true;
            }
            else if (a.loudness > k.targetLufs + 0.3f)
            {
                const float mv = plan.master.volume ? *plan.master.volume : before.masterVolume;
                plan.master.volume = juce::jlimit (0.0f, 1.5f, mv * dbToGain (step));
                plan.master.why = "The master fader sets the final level to the target.";
                changed = true;
            }
        }
        if (gain != nullptr)
            if (auto* lim = findInsert (plan, -1, "builtin:limiter"))
                lim->why = "Master: true-peak limiter, " + signedDb (*gain) + " toward " + juce::String (k.targetLufs, 0) + " LUFS (" + k.targetPreset + "), ceiling "
                           + juce::String (ceiling != nullptr ? *ceiling : k.ceiling, 1) + " dBTP (set by measuring the result).";
        {
            if (b.lra > 4.0f && a.lra < 0.5f * b.lra)
                plan.notes.addIfNotAlreadyThere ("Master: the loudness range went from " + juce::String (b.lra, 1) + " to " + juce::String (a.lra, 1) + " LU; the song's quiet and loud parts are now much closer.");
        }
    }
    return changed;
}

}
