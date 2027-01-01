#include "SugarLocal.h"

namespace rs::sugar::local
{

namespace
{
    float num (const juce::var& v, float fallback)
    {
        if (v.isDouble() || v.isInt() || v.isInt64()) { const double d = (double) v; return std::isfinite (d) ? (float) d : fallback; }
        return fallback;
    }

    void bandsFrom (const juce::var& o, float* out, float fallback)
    {
        for (int b = 0; b < numBands; ++b) out[b] = num (o[juce::Identifier (bandName (b))], fallback);
    }

    M measureFrom (const juce::var& v)
    {
        M m;
        m.loudness = num (v["loudnessLufs"], -150); m.peak = num (v["peakDb"], -150); m.truePeak = num (v["truePeakDb"], m.peak);
        m.rms = num (v["rmsDb"], -150); m.crest = num (v["crestDb"], 0); m.dr = num (v["dynamicRangeLu"], 0);
        m.lra = num (v["loudnessRangeLu"], m.dr); m.stMax = num (v["shortTermMaxLufs"], -150);
        m.active = num (v["active"], 0); m.correlation = num (v["correlation"], 1); m.width = num (v["sideToMidDb"], -150);
        m.transient = num (v["transientDb"], 0); m.onsets = num (v["onsetsPerSecond"], 0);
        bandsFrom (v["bandsDb"], m.bands, -150);
        const auto& lv = v["levelsDb"];
        m.p10 = num (lv["p10"], -150); m.p50 = num (lv["p50"], -150); m.p90 = num (lv["p90"], -150); m.p99 = num (lv["p99"], -150);
        m.dc = num (v["dcOffsetDb"], -150);
        const auto& nz = v["noise"];
        m.noiseFloor = num (nz["floorDb"], -150); m.snr = num (nz["snrDb"], 0); m.noiseConf = num (nz["confidence"], 0);
        const auto& sb = v["sibilance"];
        m.sib95 = num (sb["p95Db"], -150); m.sibMed = num (sb["medianDb"], -150); m.sibHz = num (sb["peakHz"], 0);
        m.sibP50 = num (sb["bandP50Db"], -150); m.sibP90 = num (sb["bandP90Db"], -150);
        const auto& sp = v["spectrum"];
        m.lowEdge = num (sp["lowEdgeHz"], 0); m.highEdge = num (sp["highEdgeHz"], 0); m.lowPeak = num (sp["lowPeakHz"], 0);
        bandsFrom (sp["bandP50Db"], m.bandP50, -150); bandsFrom (sp["bandP90Db"], m.bandP90, -150);
        bandsFrom (v["mono"]["bandLossDb"], m.monoLoss, 0); m.monoTotal = num (v["mono"]["totalLossDb"], 0);
        if (auto* r = v["resonances"].getArray())
            for (auto& x : *r) m.res.push_back ({ num (x["hz"], 0), num (x["excessDb"], 0), num (x["persistence"], 0) });
        if (auto* s = v["sectionsLufs"].getArray()) for (auto& x : *s) m.sections.push_back (num (x, -150));
        return m;
    }

    std::vector<Fx> fxFrom (const juce::var& list)
    {
        std::vector<Fx> out;
        if (auto* a = list.getArray())
            for (auto& e : *a)
            {
                Fx f;
                f.uid = (int) num (e["uid"], 0); f.type = e["type"].toString(); f.bypassed = (bool) e["bypassed"];
                f.builtin = f.type.startsWith ("builtin:");
                if (auto* o = e["params"].getDynamicObject())
                    for (auto& kv : o->getProperties()) f.params[kv.name.toString()] = num (kv.value, 0);
                out.push_back (f);
            }
        return out;
    }
}

bool parse (const juce::var& a, S& s, juce::String& error)
{
    const auto schema = a["schema"].toString();
    if (schema != "sugar.analysis/1" && schema != "sugar.analysis/2") { error = "Sugar couldn't read the analysis (schema \"" + schema + "\")."; return false; }
    s.project = a["project"].toString(); s.fingerprint = a["fingerprint"].toString();
    s.bpm = num (a["bpm"], 120); s.length = num (a["lengthSeconds"], 0); s.beatsPerBar = (int) num (a["beatsPerBar"], 4);
    s.masterVolume = num (a["master"]["volume"], 1);
    s.master = measureFrom (a["master"]["output"]);
    s.masterFx = fxFrom (a["master"]["effectDetails"]);
    if (auto* arr = a["tracks"].getArray())
        for (auto& v : *arr)
        {
            T t;
            t.id = (int) num (v["id"], 0); t.name = v["name"].toString(); t.kind = v["kind"].toString(); t.instrument = v["instrument"].toString();
            t.role = roleFromId (v["identification"]["role"].toString());
            t.conf = num (v["identification"]["confidence"], 0); t.setByUser = (bool) v["identification"]["setByUser"];
            t.prio = priorityFromId (v["identification"]["priority"].toString());
            t.L = num (v["postFaderLoudnessLufs"], -150);
            t.vol = num (v["volume"], 1); t.pan = num (v["pan"], 0);
            t.volAuto = (bool) v["automation"]["volume"]; t.panAuto = (bool) v["automation"]["pan"];
            if (auto* o = v["automation"]["other"].getArray()) for (auto& x : *o) t.automatedOther.add (x.toString());
            t.mute = (bool) v["mute"]; t.solo = (bool) v["solo"]; t.isSubmix = t.kind == "submix";
            t.submixId = (int) num (v["submixId"], 0);
            t.m = measureFrom (v["preFader"]);
            t.fx = fxFrom (v["effectDetails"]);
            s.tracks.push_back (t);
        }
    if (auto* arr = a["masking"].getArray())
        for (auto& v : *arr)
        {
            MaskingPair p; p.a = (int) num (v["a"], 0); p.b = (int) num (v["b"], 0);
            for (int b = 0; b < numBands; ++b) if (v["band"].toString() == bandName (b)) p.band = b;
            p.fraction = num (v["fraction"], 0); p.levelDiffDb = num (v["aOverBDb"], 0);
            s.masking.push_back (p);
        }
    if (const auto& kb = a["kickBass"]; kb.isObject())
    {
        s.kickBass.valid = true; s.kickBass.kickId = (int) num (kb["kick"], 0); s.kickBass.bassId = (int) num (kb["bass"], 0);
        s.kickBass.kickHz = num (kb["kickHz"], 0); s.kickBass.bassHz = num (kb["bassHz"], 0);
        s.kickBass.overlap = num (kb["overlap"], 0); s.kickBass.bassOverKickDb = num (kb["bassOverKickDb"], 0);
    }
    if (const auto& vc = a["vocalClarity"]; vc.isObject())
    {
        s.vocal.valid = true; s.vocal.vocalId = (int) num (vc["track"], 0);
        s.vocal.presenceToRestDb = num (vc["presenceToRestDb"], 0); s.vocal.buriedFraction = num (vc["buriedFraction"], 0); s.vocal.vocalToMixDb = num (vc["vocalToMixDb"], 0);
    }
    return true;
}

Knobs readKnobs (const juce::var& st, const juce::var& analysis, const S& s)
{
    Knobs k;
    const auto m = st["mode"].toString();
    k.mode = m == "clean" ? Mode::Clean : m == "mix" ? Mode::Mix : m == "master" ? Mode::Master : Mode::Balance;
    auto knob = [&st] (const char* id) { return juce::jlimit (0.0f, 1.0f, num (st[id], 0.5f)); };
    juce::StringArray names; for (auto& t : s.tracks) names.add (t.name);
    k.direction = st["direction"].toString();
    k.intent = readMixIntent (k.direction, names);
    const auto& d = k.intent;
    k.warmth = juce::jlimit (0.0f, 1.0f, knob ("warmth") + d.warmth * 0.5f);
    k.intensity = knob ("intensity");
    k.space = juce::jlimit (0.0f, 1.0f, knob ("space") + d.space);
    k.w = juce::jlimit (-1.0f, 1.0f, (knob ("warmth") - 0.5f) * 2.0f + d.warmth);
    k.punch = d.punch; k.heard = d.describe();
    // what each part is in the song: the analysis, the person's choice in PARTS, then what the direction says
    for (auto& t : s.tracks)
    {
        Priority p = t.prio;
        if (auto* pr = st["priorities"].getDynamicObject())
            if (auto v = pr->getProperty (juce::String (t.id)); ! v.isVoid()) { auto q = priorityFromId (v.toString()); if (q != Priority::Unknown) p = q; }
        if (auto q = d.priorityFor (t.role, t.name); q != Priority::Unknown) p = q;
        k.prio[t.id] = p;
    }
    const auto g = st["genre"].toString();
    if (g.isEmpty() || g == "automatic") { k.genre = &guessGenre (analysis, k.genreReasons); k.genreGuessed = true; }
    else k.genre = &genreById (g);
    k.targetPreset = st["masterTarget"].toString();
    if (k.targetPreset.isEmpty() || k.targetPreset == "genre") k.targetPreset = k.genre->masterPreset;
    k.targetLufs = k.targetPreset == "custom" ? juce::jlimit (-24.0f, -6.0f, num (st["customLufs"], -14.0f)) : presetLufs (k.targetPreset, -14.0f);
    k.ceiling = juce::jlimit (-3.0f, -0.1f, num (st["ceilingDbtp"], -1.0f));
    k.iterations = juce::jlimit (1, 5, (int) num (st["iterations"], 3));
    k.inFull = (bool) st["inFull"];
    return k;
}

// -----------------------------------------------------------------------------
float usualOffset (Role r, Priority p, const Genre* g)
{
    float o;
    switch (r)
    {
        case Role::LeadVocal:    o = 0.0f; break;
        case Role::BackingVocal: o = -6.0f; break;
        case Role::Kick:         o = -1.0f; break;
        case Role::Drums:        o = -1.0f; break;
        case Role::Snare:        o = -3.5f; break;
        case Role::Bass:         o = -3.0f; break;
        case Role::Percussion:   o = -9.0f; break;
        case Role::HiHat:        o = -11.0f; break;
        case Role::Harmonic:     o = -6.0f; break;
        case Role::Lead:         o = -2.0f; break;
        case Role::Fx:           o = -9.0f; break;
        default:                 o = -7.0f; break;
    }
    if (g != nullptr) if (auto it = g->levelDelta.find (r); it != g->levelDelta.end()) o += it->second;
    switch (p)
    {
        case Priority::Foreground:  o = juce::jmax (o, -2.0f); break;                               // up where the main thing sits
        case Priority::Atmospheric: o = juce::jmin (o - 3.0f, -9.0f); break;                        // behind everything
        case Priority::Foundation:  if (r == Role::HiHat || r == Role::Percussion) o += 3.0f; break; // the groove, not decoration
        default: break;
    }
    return o;
}

const T* levelAnchor (const S& s)
{
    const T* a = s.lead();
    if (a == nullptr) for (auto& t : s.tracks) if (t.usable() && (t.role == Role::Kick || t.role == Role::Drums) && (a == nullptr || t.L > a->L)) a = &t;
    if (a == nullptr) for (auto& t : s.tracks) if (t.usable() && (a == nullptr || t.L > a->L)) a = &t;
    return a;
}

float levelGap (const S& s, const Knobs& k, const T& t)
{
    const T* a = levelAnchor (s);
    if (a == nullptr || a == &t || ! t.usable()) return 0;
    const float refL = a->L - usualOffset (a->role, k.priorityOf (*a), k.genre) - k.wishDb (*a);
    const float target = refL + usualOffset (t.role, k.priorityOf (t), k.genre) + k.wishDb (t);
    const float half = windowHalf (k.priorityOf (t), k.intensity);
    if (t.L < target - half) return target - half - t.L;
    if (t.L > target + half) return target + half - t.L;
    return 0;
}

// -----------------------------------------------------------------------------
EqBuilder::EqBuilder (const T& track, int pos) : t (track), position (pos)
{
    for (auto& f : t.fx)
        if (! f.bypassed && f.type == "builtin:dyneq")
            for (int b = 1; b <= 6; ++b)
            {
                const auto n = juce::String (b);
                if (f.p ("on" + n, 1) > 0.5f && (f.p ("dyn" + n) > 0.5f || std::abs (f.p ("gain" + n)) > 0.01f)) busyFreqs.push_back (f.p ("freq" + n, 1000));
            }
    if (auto* f = t.find ("builtin:dyneq"))
    {
        existing = f;
        for (int b = 1; b <= 6; ++b)
        {
            const auto n = juce::String (b);
            const bool active = f->p ("on" + n, 1) > 0.5f && (f->p ("dyn" + n) > 0.5f || std::abs (f->p ("gain" + n)) > 0.01f);
            const bool automated = t.automatedOther.joinIntoString (" ").contains ("fx:" + juce::String (f->uid) + ":");
            if (! active && ! automated) freeBands.push_back (b);
        }
        existingHpfFree = f->p ("hpf", 20) <= 20.5f;
    }
}

bool EqBuilder::add (const Band& b)
{
    if (bands.size() >= 6) return false;
    for (auto f : busyFreqs) if (std::abs (std::log2 (f / b.freq)) < 0.4f) return false;   // already being worked on there
    for (auto& x : bands) if (x.type == b.type && std::abs (std::log2 (x.freq / b.freq)) < 0.25f) return false;   // one move per spot
    bands.push_back (b);
    return true;
}

void EqBuilder::lowCut (float hz, const juce::String& why) { hpf = juce::jlimit (21.0f, 1000.0f, hz); hpfWhy = why; }

bool EqBuilder::hasBandNear (float hz, float octaves) const
{
    for (auto& x : bands) if (std::abs (std::log2 (x.freq / hz)) < octaves) return true;
    return false;
}

bool EqBuilder::emit (Plan& plan, const juce::String& prefix) const
{
    if (empty()) return false;
    auto describe = [] (const Band& b)
    {
        juce::String s = (b.type == 0 ? "low shelf " : b.type == 2 ? "high shelf " : "") + hzText (b.freq) + " ";
        if (b.dyn) s << "down to " << signedDb (b.range) << " when it gets loud";
        else s << signedDb (b.gain);
        return s;
    };
    // first the free bands of a Dynamic EQ that's already there
    size_t used = 0;
    if (existing != nullptr)
    {
        auto param = [&] (const juce::String& id, float v, const juce::String& why)
        {
            ParamChange c; c.trackId = t.id; c.fxUid = existing->uid; c.param = id; c.value = v; c.why = why;
            plan.params.push_back (c);
        };
        for (; used < bands.size() && used < freeBands.size(); ++used)
        {
            const auto& b = bands[used];
            const auto n = juce::String (freeBands[used]);
            const auto why = prefix + ": " + b.why + " (" + describe (b) + ", in the Dynamic EQ already on the track)";
            param ("on" + n, 1, why); param ("type" + n, (float) b.type, why); param ("freq" + n, b.freq, why); param ("q" + n, b.q, why);
            param ("gain" + n, b.dyn ? 0.0f : b.gain, why); param ("dyn" + n, b.dyn ? 1.0f : 0.0f, why);
            if (b.dyn) { param ("thr" + n, b.thr, why); param ("range" + n, b.range, why); param ("att" + n, b.att, why); param ("rel" + n, b.rel, why); }
        }
        if (hpf > 0 && existingHpfFree)
        {
            param ("hpf", hpf, prefix + ": " + hpfWhy + " (low cut at " + hzText (hpf) + ", in the Dynamic EQ already on the track)");
            if (used >= bands.size()) return false;
        }
        else if (hpf <= 0 && used >= bands.size()) return false;
    }
    FxInsert ins; ins.trackId = t.id; ins.type = "builtin:dyneq"; ins.position = position;
    juce::StringArray whys;
    // switch off the default bands we don't use
    int n = 1;
    for (size_t i = used; i < bands.size(); ++i, ++n)
    {
        const auto& b = bands[i];
        const auto k = juce::String (n);
        ins.params.push_back ({ "type" + k, (float) b.type }); ins.params.push_back ({ "freq" + k, b.freq }); ins.params.push_back ({ "q" + k, b.q });
        ins.params.push_back ({ "gain" + k, b.dyn ? 0.0f : b.gain }); ins.params.push_back ({ "dyn" + k, b.dyn ? 1.0f : 0.0f });
        if (b.dyn) { ins.params.push_back ({ "thr" + k, b.thr }); ins.params.push_back ({ "range" + k, b.range }); ins.params.push_back ({ "att" + k, b.att }); ins.params.push_back ({ "rel" + k, b.rel }); }
        whys.add (b.why + " (" + describe (b) + ")");
    }
    for (; n <= 6; ++n) ins.params.push_back ({ "on" + juce::String (n), 0.0f });
    if (hpf > 0 && ! (existing != nullptr && existingHpfFree)) { ins.params.push_back ({ "hpf", hpf }); whys.insert (0, hpfWhy + " (low cut at " + hzText (hpf) + ")"); }
    ins.why = prefix + ": " + whys.joinIntoString ("; ") + ".";
    plan.inserts.push_back (ins);
    return true;
}

void addTrackVolume (Plan& plan, const T& t, float changeDb, const juce::String& why)
{
    if (t.volAuto || std::abs (changeDb) < 0.3f) return;
    for (auto& c : plan.tracks)
        if (c.trackId == t.id)
        {
            const float base = c.volume ? *c.volume : t.vol;
            c.volume = juce::jlimit (0.0f, 1.5f, base * dbToGain (changeDb));
            c.why = c.why.isEmpty() ? why : c.why + " " + why;
            return;
        }
    TrackChange c; c.trackId = t.id; c.volume = juce::jlimit (0.0f, 1.5f, t.vol * dbToGain (changeDb)); c.why = why;
    plan.tracks.push_back (c);
}

void addTrackPan (Plan& plan, const T& t, float pan, const juce::String& why)
{
    if (t.panAuto) return;
    for (auto& c : plan.tracks)
        if (c.trackId == t.id) { c.pan = pan; c.why = c.why.isEmpty() ? why : c.why + " " + why; return; }
    TrackChange c; c.trackId = t.id; c.pan = pan; c.why = why;
    plan.tracks.push_back (c);
}

void addInsert (Plan& plan, int trackId, const juce::String& type, int position, std::vector<std::pair<juce::String, float>> params, const juce::String& why)
{
    FxInsert f; f.trackId = trackId; f.type = type; f.position = position; f.params = std::move (params); f.why = why;
    plan.inserts.push_back (f);
}

}
