#include "SugarPlan.h"
#include "../AudioEngine.h"
#include "../Effects.h"
#include "SugarSandbox.h"

namespace rs::sugar
{

const char* modeId (Mode m)
{
    switch (m) { case Mode::Clean: return "clean"; case Mode::Mix: return "mix"; case Mode::Master: return "master"; case Mode::Full: return "full"; default: return "balance"; }
}

juce::var Settings::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("mode", modeId (mode));
    o->setProperty ("warmth", warmth);
    o->setProperty ("intensity", intensity);
    o->setProperty ("space", space);
    o->setProperty ("direction", direction);
    o->setProperty ("allowAutomatedChanges", allowAutomatedChanges);
    o->setProperty ("genre", genre);
    o->setProperty ("masterTarget", masterTarget);
    o->setProperty ("customLufs", customLufs);
    o->setProperty ("ceilingDbtp", ceilingDbtp);
    o->setProperty ("iterations", iterations);
    if (! priorities.empty())
    {
        auto* pr = new juce::DynamicObject();
        for (auto& [id, p] : priorities) pr->setProperty (juce::String (id), p);
        o->setProperty ("priorities", juce::var (pr));
    }
    return juce::var (o);
}

// -----------------------------------------------------------------------------
//  JSON in and out
// -----------------------------------------------------------------------------
namespace
{
    constexpr int maxInstructions = 512;
    constexpr int maxTextLength = 400;

    // text from outside: printable, short
    juce::String clean (const juce::var& v)
    {
        auto s = v.toString().substring (0, maxTextLength);
        juce::String out;
        for (auto c : s) if (c >= 32 || c == '\n') out << juce::String::charToString (c);
        return out.trim();
    }

    bool number (const juce::var& v, float& out)
    {
        if (! (v.isDouble() || v.isInt() || v.isInt64())) return false;
        const double d = (double) v;
        if (! std::isfinite (d)) return false;
        out = (float) d; return true;
    }

    // a track reference: a number, or "master"
    bool trackRef (const juce::var& v, int& out)
    {
        if (v.isString() && v.toString() == "master") { out = -1; return true; }
        if (v.isInt() || v.isInt64() || (v.isDouble() && std::floor ((double) v) == (double) v)) { out = (int) v; return true; }
        return false;
    }

    juce::var trackRefVar (int id) { return id == -1 ? juce::var ("master") : juce::var (id); }
}

juce::var Plan::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "sugar.instructions/1");
    root->setProperty ("provider", provider);
    root->setProperty ("mode", modeId (mode));
    root->setProperty ("summary", summary);
    if (basedOn.isNotEmpty()) root->setProperty ("basedOn", basedOn);
    if (! notes.isEmpty()) root->setProperty ("notes", juce::var (notes));
    if (intentSet || targetCapped)
    {
        // evaluation state, so a provider can pick up where its last round left off (optional; anything may ignore it)
        auto* st = new juce::DynamicObject();
        auto* in = new juce::DynamicObject();
        for (auto& [id, db] : intentDb) in->setProperty (juce::String (id), db);
        st->setProperty ("intentDb", juce::var (in));
        st->setProperty ("intentSet", intentSet);
        st->setProperty ("targetCapped", targetCapped);
        root->setProperty ("state", juce::var (st));
    }
    juce::Array<juce::var> ids, tr, ins, par;
    for (auto& r : identification)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("trackId", r.trackId); o->setProperty ("role", r.role); o->setProperty ("why", r.why);
        ids.add (juce::var (o));
    }
    for (auto& t : tracks)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("trackId", t.trackId);
        if (t.volume) o->setProperty ("volume", std::round (*t.volume * 10000.0f) / 10000.0f);
        if (t.pan) o->setProperty ("pan", std::round (*t.pan * 1000.0f) / 1000.0f);
        o->setProperty ("why", t.why);
        tr.add (juce::var (o));
    }
    for (auto& f : inserts)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("trackId", trackRefVar (f.trackId));
        o->setProperty ("type", f.type); o->setProperty ("position", f.position);
        auto* p = new juce::DynamicObject(); for (auto& kv : f.params) p->setProperty (kv.first, kv.second);
        o->setProperty ("params", juce::var (p)); o->setProperty ("why", f.why);
        ins.add (juce::var (o));
    }
    for (auto& p : params)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("trackId", trackRefVar (p.trackId)); o->setProperty ("fxUid", p.fxUid);
        o->setProperty ("param", p.param); o->setProperty ("value", p.value); o->setProperty ("why", p.why);
        par.add (juce::var (o));
    }
    root->setProperty ("identification", ids);
    root->setProperty ("tracks", tr);
    root->setProperty ("effects", ins);
    root->setProperty ("parameters", par);
    if (master.volume)
    {
        auto* m = new juce::DynamicObject(); m->setProperty ("volume", std::round (*master.volume * 10000.0f) / 10000.0f); m->setProperty ("why", master.why);
        root->setProperty ("master", juce::var (m));
    }
    return juce::var (root);
}

Plan Plan::fromJson (const juce::String& json, juce::StringArray& problems)
{
    juce::var v;
    const auto r = juce::JSON::parse (json, v);
    if (r.failed()) { problems.add ("Not valid JSON: " + r.getErrorMessage()); return {}; }
    return fromVar (v, problems);
}

Plan Plan::fromVar (const juce::var& v, juce::StringArray& problems)
{
    Plan p;
    if (! v.isObject()) { problems.add ("The instructions must be a JSON object."); return p; }
    if (v["schema"].toString() != "sugar.instructions/1") { problems.add ("Unknown schema \"" + clean (v["schema"]) + "\" (expected sugar.instructions/1)."); return p; }
    p.provider = clean (v["provider"]);
    p.summary = clean (v["summary"]);
    const auto m = v["mode"].toString();
    p.mode = m == "clean" ? Mode::Clean : m == "mix" ? Mode::Mix : m == "master" ? Mode::Master : m == "full" ? Mode::Full : Mode::Balance;
    p.basedOn = v["basedOn"].toString().substring (0, 64);
    if (auto* n = v["notes"].getArray()) for (auto& x : *n) if (p.notes.size() < 32) p.notes.add (clean (x));
    if (auto st = v["state"]; st.isObject())
    {
        if (auto* in = st["intentDb"].getDynamicObject())
            for (auto& kv : in->getProperties())
            {
                float x = 0;
                if (kv.name.toString().containsOnly ("-0123456789") && number (kv.value, x) && std::abs (x) <= 48.0f && p.intentDb.size() < 512)
                    p.intentDb[kv.name.toString().getIntValue()] = x;
            }
        p.intentSet = (bool) st["intentSet"];
        p.targetCapped = (bool) st["targetCapped"];
    }
    int budget = maxInstructions;

    if (auto* a = v["identification"].getArray())
        for (auto& e : *a)
        {
            int id = 0;
            if (! trackRef (e["trackId"], id) || id < 0) { problems.add ("identification: bad trackId"); continue; }
            p.identification.push_back ({ id, clean (e["role"]), clean (e["why"]) });
        }
    if (auto* a = v["tracks"].getArray())
        for (auto& e : *a)
        {
            if (--budget < 0) { problems.add ("Too many instructions; the rest were ignored."); break; }
            TrackChange c;
            if (! trackRef (e["trackId"], c.trackId) || c.trackId < 0) { problems.add ("tracks: bad trackId"); continue; }
            float f;
            if (e.hasProperty ("volume")) { if (number (e["volume"], f)) c.volume = f; else { problems.add ("tracks: volume is not a number"); continue; } }
            else if (e.hasProperty ("volumeChangeDb")) { if (number (e["volumeChangeDb"], f) && std::abs (f) <= 48.0f) { c.volume = f; c.volumeIsChangeDb = true; } else { problems.add ("tracks: volumeChangeDb must be a number within +-48"); continue; } }
            if (e.hasProperty ("pan")) { if (number (e["pan"], f)) c.pan = f; else { problems.add ("tracks: pan is not a number"); continue; } }
            if (! c.volume && ! c.pan) { problems.add ("tracks: nothing to change for track " + juce::String (c.trackId)); continue; }
            c.why = clean (e["why"]);
            p.tracks.push_back (c);
        }
    if (auto* a = v["effects"].getArray())
        for (auto& e : *a)
        {
            if (--budget < 0) { problems.add ("Too many instructions; the rest were ignored."); break; }
            FxInsert f;
            if (! trackRef (e["trackId"], f.trackId)) { problems.add ("effects: bad trackId"); continue; }
            f.type = e["type"].toString().substring (0, 64);
            float pos = -1;
            if (e.hasProperty ("position") && ! number (e["position"], pos)) { problems.add ("effects: position is not a number"); continue; }
            f.position = (int) pos;
            bool ok = true;
            if (auto* obj = e["params"].getDynamicObject())
                for (auto& kv : obj->getProperties())
                {
                    float x;
                    if (! number (kv.value, x)) { problems.add ("effects: parameter " + kv.name.toString() + " is not a number"); ok = false; break; }
                    f.params.push_back ({ kv.name.toString().substring (0, 64), x });
                }
            if (! ok) continue;
            f.why = clean (e["why"]);
            p.inserts.push_back (f);
        }
    if (auto* a = v["parameters"].getArray())
        for (auto& e : *a)
        {
            if (--budget < 0) { problems.add ("Too many instructions; the rest were ignored."); break; }
            ParamChange c;
            float uid = 0;
            if (! trackRef (e["trackId"], c.trackId) || ! number (e["fxUid"], uid) || ! number (e["value"], c.value)) { problems.add ("parameters: needs trackId, fxUid and a numeric value"); continue; }
            c.fxUid = (int) uid;
            c.param = e["param"].toString().substring (0, 64);
            c.why = clean (e["why"]);
            p.params.push_back (c);
        }
    if (auto mv = v["master"]; mv.isObject())
    {
        float f;
        if (mv.hasProperty ("volume")) { if (number (mv["volume"], f)) p.master.volume = f; else problems.add ("master: volume is not a number"); }
        p.master.why = clean (mv["why"]);
    }
    return p;
}

// -----------------------------------------------------------------------------
//  Validation
// -----------------------------------------------------------------------------
namespace
{
    bool laneAutomated (const Track& t, AutomationLane::Kind kind, int fxUid = 0, int paramIndex = -1)
    {
        for (auto& l : t.automation)
            if (! l.points.empty() && l.kind == kind && (kind != AutomationLane::Kind::Effect || (l.fxUid == fxUid && l.paramIndex == paramIndex)))
                return true;
        return false;
    }

    juce::RangedAudioParameter* builtinParam (FxSlot& slot, const juce::String& id, int* indexOut = nullptr)
    {
        auto* b = dynamic_cast<BuiltinFx*> (slot.processor.get());
        if (b == nullptr) return nullptr;
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (b->state.getParameter (id));
        if (p != nullptr && indexOut != nullptr) *indexOut = p->getParameterIndex();
        return p;
    }

    bool knownBuiltinEffect (const juce::String& type)
    {
        if (! type.startsWith ("builtin:")) return false;
        const auto id = type.fromFirstOccurrenceOf ("builtin:", false, false);
        for (auto& i : getBuiltinFxList()) if (i.id == id) return true;
        return false;
    }
}

Validation validate (const Plan& plan, Project& project, const AudioEngine& engine, const Settings& settings)
{
    Validation v;
    v.accepted.provider = plan.provider; v.accepted.summary = plan.summary; v.accepted.mode = plan.mode;
    v.accepted.identification = plan.identification;
    v.accepted.notes = plan.notes;
    v.accepted.basedOn = plan.basedOn;
    if (engine.isRecording()) { v.rejected.add ("RENASOUND is recording: nothing can be changed now."); return v; }
    if (plan.basedOn.isNotEmpty() && plan.basedOn != fingerprint (project))
    {
        v.rejected.add ("These instructions were made for a different version of this project (it has changed since Sugar listened, "
                        "or they belong to another project). Nothing was applied: let Sugar listen again.");
        return v;
    }

    const juce::ScopedLock sl (project.lock);
    std::set<int> seenTracks;
    for (auto c : plan.tracks)
    {
        auto t = project.findTrack (c.trackId);
        if (t == nullptr) { v.rejected.add ("No track " + juce::String (c.trackId) + "."); continue; }
        c.trackName = t->name;
        if (seenTracks.count (c.trackId)) { v.rejected.add (t->name + ": more than one change for the same track; the first was kept."); continue; }
        if (t->mute) { v.rejected.add (t->name + " is muted: left as it is."); continue; }
        c.fromVolume = t->volume; c.fromPan = t->pan;
        if (c.volume)
        {
            if (c.volumeIsChangeDb) { c.volume = t->volume * std::pow (10.0f, *c.volume / 20.0f); c.volumeIsChangeDb = false; }
            const float target = *c.volume;
            if (! (target >= 0.0f && target <= 1.5f)) { v.rejected.add (t->name + ": volume " + juce::String (target, 3) + " is outside 0..1.5."); c.volume.reset(); }
            else if (laneAutomated (*t, AutomationLane::Kind::Volume) && ! settings.allowAutomatedChanges) { v.rejected.add (t->name + ": its volume is automated, so it was left alone."); c.volume.reset(); }
            else if (std::abs (target - t->volume) < 1.0e-4f) c.volume.reset();
        }
        if (c.pan)
        {
            if (! (*c.pan >= -1.0f && *c.pan <= 1.0f)) { v.rejected.add (t->name + ": pan " + juce::String (*c.pan, 2) + " is outside -1..1."); c.pan.reset(); }
            else if (laneAutomated (*t, AutomationLane::Kind::Pan) && ! settings.allowAutomatedChanges) { v.rejected.add (t->name + ": its pan is automated, so it was left alone."); c.pan.reset(); }
            else if (std::abs (*c.pan - t->pan) < 1.0e-3f) c.pan.reset();
        }
        if (! c.volume && ! c.pan) continue;
        seenTracks.insert (c.trackId);
        v.accepted.tracks.push_back (c);
    }

    std::map<int, int> insertsPerTrack;
    for (auto f : plan.inserts)
    {
        if (++insertsPerTrack[f.trackId] > (f.trackId == -1 ? 6 : 5)) { v.rejected.add ("Too many new effects for one " + juce::String (f.trackId == -1 ? "master" : "track") + " in one go: " + f.type + " was left out."); continue; }
        if (! knownBuiltinEffect (f.type)) { v.rejected.add ("Effect \"" + f.type + "\" isn't a RENASOUND built-in effect: only those can be added."); continue; }
        auto* chain = project.getFxChain (f.trackId);
        auto t = f.trackId == -1 ? TrackPtr() : project.findTrack (f.trackId);
        if (chain == nullptr || (f.trackId != -1 && t == nullptr)) { v.rejected.add ("No track " + juce::String (f.trackId) + " for " + f.type + "."); continue; }
        if (t != nullptr && t->mute) { v.rejected.add (t->name + " is muted: no effect added."); continue; }
        f.trackName = f.trackId == -1 ? juce::String ("Master") : t->name;
        if (f.position < -1 || f.position > (int) chain->size()) f.position = -1;   // never in front of a position that doesn't exist
        // check the parameters on a scratch copy of the effect
        auto probe = createBuiltinFx (f.type.fromFirstOccurrenceOf ("builtin:", false, false));
        if (probe == nullptr) { v.rejected.add ("Effect " + f.type + " couldn't be made."); continue; }
        bool ok = true;
        for (auto& kv : f.params)
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (probe->state.getParameter (kv.first));
            if (p == nullptr) { v.rejected.add (f.type + " has no parameter \"" + kv.first + "\"."); ok = false; break; }
            const auto& r = p->getNormalisableRange();
            if (kv.second < r.start - 1.0e-4f || kv.second > r.end + 1.0e-4f)
            { v.rejected.add (f.type + ": " + kv.first + " = " + juce::String (kv.second) + " is outside " + juce::String (r.start) + ".." + juce::String (r.end) + "."); ok = false; break; }
        }
        if (! ok) continue;
        v.accepted.inserts.push_back (f);
    }

    std::set<std::pair<int, juce::String>> seenParams;
    for (auto c : plan.params)
    {
        if (! seenParams.insert ({ c.fxUid, c.param }).second) { v.rejected.add ("Parameter " + c.param + " of effect " + juce::String (c.fxUid) + " was changed twice; the first was kept."); continue; }
        auto t = c.trackId == -1 ? TrackPtr() : project.findTrack (c.trackId);
        auto* chain = project.getFxChain (c.trackId);
        if (chain == nullptr || (c.trackId != -1 && t == nullptr)) { v.rejected.add ("No track " + juce::String (c.trackId) + " for a parameter change."); continue; }
        FxSlot* slot = nullptr;
        for (auto& f : *chain) if (f->uid == c.fxUid) slot = f.get();
        if (slot == nullptr) { v.rejected.add ("No effect " + juce::String (c.fxUid) + " on " + (t ? t->name : juce::String ("the master")) + "."); continue; }
        if (! slot->type.startsWith ("builtin:")) { v.rejected.add (slot->getName() + " is a plugin: Sugar only adjusts built-in effects."); continue; }
        int index = -1;
        auto* p = builtinParam (*slot, c.param, &index);
        if (p == nullptr) { v.rejected.add (slot->getName() + " has no parameter \"" + c.param + "\"."); continue; }
        const auto& r = p->getNormalisableRange();
        if (c.value < r.start - 1.0e-4f || c.value > r.end + 1.0e-4f) { v.rejected.add (slot->getName() + ": " + c.param + " = " + juce::String (c.value) + " is out of range."); continue; }
        const Track* owner = t != nullptr ? t.get() : project.master.get();
        if (owner != nullptr && laneAutomated (*owner, AutomationLane::Kind::Effect, c.fxUid, index) && ! settings.allowAutomatedChanges)
        { v.rejected.add (slot->getName() + " " + c.param + " is automated, so it was left alone."); continue; }
        if (t != nullptr && t->mute) { v.rejected.add (t->name + " is muted: left as it is."); continue; }
        c.trackName = t ? t->name : juce::String ("Master"); c.fxName = slot->getName();
        c.fromValue = p->convertFrom0to1 (p->getValue());
        v.accepted.params.push_back (c);
    }

    if (plan.master.volume)
    {
        const float mv = *plan.master.volume;
        const bool automated = project.master != nullptr && laneAutomated (*project.master, AutomationLane::Kind::Volume);
        if (! (mv >= 0.0f && mv <= 1.5f)) v.rejected.add ("Master volume " + juce::String (mv, 3) + " is outside 0..1.5.");
        else if (automated && ! settings.allowAutomatedChanges) v.rejected.add ("The master volume is automated, so it was left alone.");
        else if (std::abs (mv - project.masterVolume) > 1.0e-4f)
        {
            v.accepted.master = plan.master;
            v.accepted.master.fromVolume = project.masterVolume;
        }
    }
    return v;
}

// -----------------------------------------------------------------------------
//  Applying, A/B and undo
// -----------------------------------------------------------------------------
bool Applier::apply (const Plan& plan, Project& project, AudioEngine& engine, juce::String& error)
{
    if (engine.isRecording()) { error = "RENASOUND is recording: Sugar will wait."; return false; }
    if (plan.empty()) { error = "Nothing to apply."; return false; }
    items.clear();
    insertedUids.assign (plan.inserts.size(), 0);
    project.beginEdit();   // one undo step for everything Sugar does

    // effects are made outside the lock (making one can take a moment)
    struct Made { const FxInsert* ins; FxPtr slot; };
    std::vector<Made> made;
    for (auto& f : plan.inserts)
    {
        juce::String err;
        auto slot = project.createFx ? project.createFx (f.type, nullptr, err) : FxPtr();
        if (slot == nullptr) continue;
        if (auto* b = dynamic_cast<BuiltinFx*> (slot->processor.get()))
            for (auto& kv : f.params)
                if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (b->state.getParameter (kv.first)))
                    p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
        made.push_back ({ &f, slot });
    }

    {
        const juce::ScopedLock sl (project.lock);
        for (auto& c : plan.tracks)
            if (auto t = project.findTrack (c.trackId))
            {
                if (c.volume) { items.push_back ({ Item::Volume, t->id, 0, {}, t->volume, *c.volume }); t->volume = *c.volume; }
                if (c.pan)    { items.push_back ({ Item::Pan, t->id, 0, {}, t->pan, *c.pan });          t->pan = *c.pan; }
            }
        for (auto& c : plan.params)
            if (auto* chain = project.getFxChain (c.trackId))
                for (auto& f : *chain)
                    if (f->uid == c.fxUid)
                        if (auto* b = dynamic_cast<BuiltinFx*> (f->processor.get()))
                            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (b->state.getParameter (c.param)))
                            {
                                items.push_back ({ Item::Param, c.trackId, c.fxUid, c.param, p->convertFrom0to1 (p->getValue()), c.value });
                                p->setValueNotifyingHost (p->convertTo0to1 (c.value));
                            }
        if (plan.master.volume)
        {
            items.push_back ({ Item::MasterVolume, -1, 0, {}, project.masterVolume, *plan.master.volume });
            project.masterVolume = *plan.master.volume;
        }
    }
    for (auto& m : made)
    {
        insertedUids[(size_t) (m.ins - plan.inserts.data())] = m.slot->uid;
        project.addFx (m.ins->trackId, m.slot, m.ins->position);
        items.push_back ({ Item::Insert, m.ins->trackId, m.slot->uid, {}, 0.0f, 1.0f });
    }
    project.changed();
    applied = true; showingB = true;
    serialAfter = project.editSerial;
    return true;
}

bool Applier::current (const Item& it, Project& p, float& now) const
{
    switch (it.kind)
    {
        case Item::Volume: if (auto t = p.findTrack (it.trackId)) { now = t->volume; return true; } return false;
        case Item::Pan:    if (auto t = p.findTrack (it.trackId)) { now = t->pan; return true; } return false;
        case Item::MasterVolume: now = p.masterVolume; return true;
        case Item::Param:
        case Item::Insert:
            if (auto* chain = p.getFxChain (it.trackId))
                for (auto& f : *chain)
                    if (f->uid == it.fxUid)
                    {
                        if (it.kind == Item::Insert) { now = f->bypassed ? 0.0f : 1.0f; return true; }
                        if (auto* b = dynamic_cast<BuiltinFx*> (f->processor.get()))
                            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (b->state.getParameter (it.param))) { now = prm->convertFrom0to1 (prm->getValue()); return true; }
                    }
            return false;
    }
    return false;
}

void Applier::set (const Item& it, Project& p, float v)
{
    switch (it.kind)
    {
        case Item::Volume: if (auto t = p.findTrack (it.trackId)) t->volume = v; break;
        case Item::Pan:    if (auto t = p.findTrack (it.trackId)) t->pan = v; break;
        case Item::MasterVolume: p.masterVolume = v; break;
        case Item::Param:
        case Item::Insert:
            if (auto* chain = p.getFxChain (it.trackId))
                for (auto& f : *chain)
                    if (f->uid == it.fxUid)
                    {
                        if (it.kind == Item::Insert) f->bypassed = v < 0.5f;
                        else if (auto* b = dynamic_cast<BuiltinFx*> (f->processor.get()))
                            if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (b->state.getParameter (it.param)))
                                prm->setValueNotifyingHost (prm->convertTo0to1 (v));
                    }
            break;
    }
}

void Applier::showB (bool b, Project& p)
{
    if (! applied || b == showingB) return;
    {
        const juce::ScopedLock sl (p.lock);
        std::vector<Item> kept;
        for (auto& it : items)
        {
            float now = 0;
            if (! current (it, p, now)) continue;                                  // gone (track or effect deleted)
            const float expected = showingB ? it.after : it.before;
            if (std::abs (now - expected) > 1.0e-4f) continue;                     // changed by hand since: leave it
            set (it, p, b ? it.after : it.before);
            kept.push_back (it);
        }
        items.swap (kept);
    }
    showingB = b;
    p.dirty = true;
    p.sendChangeMessage();
}

bool Applier::undo (Project& p)
{
    if (! canUndo (p)) return false;
    if (! showingB) showB (true, p);   // the undo step restores the state from before Sugar either way
    p.undo();
    forget();
    return true;
}

}
