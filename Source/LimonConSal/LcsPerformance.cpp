#include "LcsPerformance.h"
#include "../RecordedInstruments.h"
#include "../MultiSampler.h"
#include "../Devices.h"
#include "../FactoryPresets.h"
#include "../Sugar/SugarSandbox.h"

namespace rs::lcs
{

const char* modeId (Mode m)
{
    switch (m) { case Mode::Interpret: return "interpret"; case Mode::Humanise: return "humanise"; case Mode::Variations: return "variations"; case Mode::Arrange: return "arrange"; default: return "compose"; }
}

Mode modeFromId (const juce::String& s)
{
    return s == "interpret" ? Mode::Interpret : s == "humanise" || s == "humanize" ? Mode::Humanise : s == "variations" ? Mode::Variations : s == "arrange" ? Mode::Arrange : Mode::Compose;
}

const std::vector<InstrumentInfo>& instruments()
{
    static const std::vector<InstrumentInfo> list {
        { "piano", "Piano", 24, 100, { "piano", "chords", "melody", "arp", "pad" } },          // the recorded grand (RENASOUND's own recording)
        { "marimba", "Marimba", 45, 96, { "arp", "melody", "counter", "chords" } },   // the recorded marimba
        { "epiano", "Electric Piano", 36, 88, { "chords", "pad", "arp", "melody" } },
        { "organ", "Organ", 36, 88, { "chords", "pad" } },
        { "twin", "Twin 80", 36, 88, { "pad", "chords", "melody" } },
        { "ribbon", "Ribbon", 36, 88, { "pad", "chords" } },
        { "prism", "Prism", 36, 96, { "pad", "arp", "melody", "chords" } },
        { "nightshift", "Nightshift", 28, 96, { "arp", "bass", "pad" } },
        { "rave", "Rave", 36, 96, { "melody", "arp", "chords" } },
        { "sketch", "Sketch", 28, 96, { "melody", "bass", "arp" } },
        { "patchbay", "Patchbay", 24, 84, { "bass", "melody" } },
        { "acid", "Acid Bass", 24, 64, { "bass" } },
        { "trumpet", "Trumpet", 54, 84, { "melody", "counter" } },
        { "mutedtrumpet", "Muted Trumpet", 54, 82, { "melody", "counter" } },
        { "trombone", "Trombone", 40, 72, { "counter", "melody", "bass" } },
        { "sax", "Sax", 44, 82, { "melody", "counter" } },
        { "drums", "Drums", 35, 81, { "drums" } } };
    return list;
}

juce::File recordedInstrumentFile (const juce::String& id)
{
    if (id != "piano" && id != "marimba") return {};
    for (auto& r : recorded::list())
        if (r.builtIn && r.name.equalsIgnoreCase (id)) return r.sfz;
    return {};
}

const InstrumentInfo* findInstrument (const juce::String& id)
{
    for (auto& i : instruments()) if (i.id == id) return &i;
    return nullptr;
}

// -----------------------------------------------------------------------------
//  JSON
// -----------------------------------------------------------------------------
namespace
{
    juce::var r3 (double v) { return std::isfinite (v) ? juce::var (std::round (v * 1000.0) / 1000.0) : juce::var(); }
    bool num (const juce::var& v, double& out) { if (v.isDouble() || v.isInt() || v.isInt64()) { out = (double) v; return std::isfinite (out); } return false; }
    juce::String clean (const juce::var& v, int max = 400) { return v.toString().removeCharacters ("\r").substring (0, max); }

    juce::var notesVar (const std::vector<Note>& notes)
    {
        juce::Array<juce::var> a;
        for (auto& n : notes)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("p", n.pitch); o->setProperty ("s", r3 (n.start)); o->setProperty ("l", r3 (n.length)); o->setProperty ("v", r3 (n.velocity));
            if (n.lyric.isNotEmpty()) o->setProperty ("lyric", n.lyric);
            a.add (juce::var (o));
        }
        return a;
    }

    std::vector<Note> notesFrom (const juce::var& v, juce::StringArray& problems, const juce::String& where, int maxNotes)
    {
        std::vector<Note> out;
        auto* a = v.getArray();
        if (a == nullptr) return out;
        int bad = 0;
        for (auto& x : *a)
        {
            if ((int) out.size() >= maxNotes) { problems.add (where + ": more than " + juce::String (maxNotes) + " notes; the rest were left out."); break; }
            // short keys (p, s, l, v) as written here, or the long ones an assistant may use
            auto get = [&x] (const char* k, const char* longK) { return x.hasProperty (k) ? x[k] : x[longK]; };
            const auto vv = get ("v", "velocity");
            double p, s, l, vel = 0.8;
            if (! num (get ("p", "pitch"), p) || ! num (get ("s", "start"), s) || ! num (get ("l", "length"), l) || (! vv.isVoid() && ! num (vv, vel))) { ++bad; continue; }
            if (p < 0 || p > 127 || std::round (p) != p || s < 0 || s > 100000 || l <= 0 || l > 64 || vel < 0 || vel > 1) { ++bad; continue; }
            Note n; n.pitch = (int) p; n.start = s; n.length = l; n.velocity = (float) vel; n.lyric = clean (x["lyric"], 24);
            out.push_back (n);
        }
        if (bad > 0) problems.add (where + ": " + juce::String (bad) + " note" + (bad == 1 ? " wasn't" : "s weren't") + " valid (pitch 0-127, start >= 0, length 0-64 beats, velocity 0-1) and " + (bad == 1 ? "was" : "were") + " left out.");
        return out;
    }
}

juce::var Request::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("schema", "limon.request/1");
    o->setProperty ("mode", modeId (mode));
    o->setProperty ("instrument", instrument);
    o->setProperty ("part", part);
    o->setProperty ("sourceTrackId", sourceTrackId);
    if (! sourceNotes.empty()) o->setProperty ("sourceNotes", notesVar (sourceNotes));
    if (sourceInstrument.isNotEmpty()) o->setProperty ("sourceInstrument", sourceInstrument);
    o->setProperty ("startBeat", r3 (startBeat)); o->setProperty ("endBeat", r3 (endBeat));
    o->setProperty ("expression", r3 (expression)); o->setProperty ("complexity", r3 (complexity)); o->setProperty ("humanFeel", r3 (humanFeel));
    o->setProperty ("density", r3 (density)); o->setProperty ("improvise", improvise);
    o->setProperty ("direction", direction); o->setProperty ("lyrics", lyrics); o->setProperty ("emotion", emotion);
    o->setProperty ("variations", variations); o->setProperty ("seed", seed); o->setProperty ("replaceSource", replaceSource);
    if (! intensity.empty())
    {
        juce::Array<juce::var> k;
        for (auto& [bar, v] : intensity) { juce::Array<juce::var> p; p.add (bar); p.add (v); k.add (p); }
        o->setProperty ("intensity", k);
    }
    if (! intent.isVoid()) o->setProperty ("intent", intent);
    return juce::var (o);
}

Request Request::fromVar (const juce::var& v, juce::StringArray& problems)
{
    Request r;
    if (v["schema"].toString() != "limon.request/1") { problems.add ("Not a limon.request/1."); return r; }
    r.mode = modeFromId (v["mode"].toString());
    r.instrument = clean (v["instrument"], 40); if (r.instrument.isEmpty()) r.instrument = "auto";
    r.part = clean (v["part"], 20); if (r.part.isEmpty()) r.part = "auto";
    r.sourceTrackId = (int) v["sourceTrackId"];
    r.sourceNotes = notesFrom (v["sourceNotes"], problems, "source", 50000);
    r.sourceInstrument = clean (v["sourceInstrument"], 60);
    double d;
    if (num (v["startBeat"], d)) r.startBeat = juce::jlimit (0.0, 100000.0, d);
    if (num (v["endBeat"], d)) r.endBeat = juce::jlimit (r.startBeat, 100000.0, d);
    if (num (v["expression"], d)) r.expression = (float) juce::jlimit (0.0, 1.0, d);
    if (num (v["complexity"], d)) r.complexity = (float) juce::jlimit (0.0, 1.0, d);
    if (num (v["humanFeel"], d)) r.humanFeel = (float) juce::jlimit (0.0, 1.0, d);
    if (num (v["density"], d)) r.density = (float) juce::jlimit (0.0, 1.0, d);
    if (v.hasProperty ("improvise")) r.improvise = (bool) v["improvise"];
    r.direction = clean (v["direction"], 2000); r.lyrics = clean (v["lyrics"], 20000); r.emotion = clean (v["emotion"], 30);
    if (r.emotion.isEmpty()) r.emotion = "auto";
    r.variations = juce::jlimit (1, 5, (int) v["variations"] == 0 ? 3 : (int) v["variations"]);
    r.seed = (juce::int64) v["seed"];
    if (auto* k = v["intensity"].getArray())
        for (auto& p : *k)
            if (p.isArray() && p.size() >= 2 && r.intensity.size() < 256)
                r.intensity.push_back ({ juce::jlimit (0.0, 4096.0, (double) p[0]), (float) juce::jlimit (0.0, 1.0, (double) p[1]) });
    std::sort (r.intensity.begin(), r.intensity.end());
    if (v["intent"].isObject()) r.intent = v["intent"];
    r.replaceSource = v["replaceSource"].isVoid() ? true : (bool) v["replaceSource"];
    return r;
}

juce::var Performance::toVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "limon.performance/1");
    root->setProperty ("provider", provider);
    root->setProperty ("mode", modeId (mode));
    if (basedOn.isNotEmpty()) root->setProperty ("basedOn", basedOn);
    root->setProperty ("summary", summary);
    root->setProperty ("notes", juce::var (notes));
    juce::Array<juce::var> ps;
    for (auto& p : parts)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", p.name); o->setProperty ("role", p.role); o->setProperty ("instrument", p.instrument);
        if (p.preset.isNotEmpty()) o->setProperty ("preset", p.preset);
        if (p.sourceTrackId != 0) o->setProperty ("sourceTrackId", p.sourceTrackId);
        if (p.replacesSource) o->setProperty ("replacesSource", true);
        o->setProperty ("startBeat", r3 (p.startBeat)); o->setProperty ("endBeat", r3 (p.endBeat));
        if (p.alternative >= 0) o->setProperty ("alternative", p.alternative);
        o->setProperty ("why", p.why);
        if (! p.evaluation.isVoid()) o->setProperty ("evaluation", p.evaluation);
        o->setProperty ("notes", notesVar (p.notes));
        ps.add (juce::var (o));
    }
    root->setProperty ("parts", ps);
    return juce::var (root);
}

Performance Performance::fromVar (const juce::var& v, juce::StringArray& problems)
{
    Performance p;
    if (v["schema"].toString() != "limon.performance/1") { problems.add ("Unknown schema \"" + v["schema"].toString().substring (0, 40) + "\" (expected limon.performance/1)."); return p; }
    p.provider = clean (v["provider"], 80); p.summary = clean (v["summary"], 600); p.basedOn = clean (v["basedOn"], 64);
    p.mode = modeFromId (v["mode"].toString());
    if (auto* n = v["notes"].getArray()) for (auto& x : *n) if (p.notes.size() < 32) p.notes.add (clean (x));
    auto* a = v["parts"].getArray();
    if (a == nullptr) { problems.add ("No parts."); return p; }
    int total = 0;
    for (auto& x : *a)
    {
        if (p.parts.size() >= 12) { problems.add ("More than 12 parts: the rest were left out."); break; }
        Part pt;
        pt.name = clean (x["name"], 60); pt.role = clean (x["role"], 20); pt.instrument = clean (x["instrument"], 40); pt.preset = clean (x["preset"], 60);
        pt.sourceTrackId = (int) x["sourceTrackId"]; pt.replacesSource = (bool) x["replacesSource"];
        double d;
        if (! num (x["startBeat"], pt.startBeat) || ! num (x["endBeat"], pt.endBeat) || pt.startBeat < 0 || pt.endBeat <= pt.startBeat || pt.endBeat > 100000)
        { problems.add ((pt.name.isEmpty() ? juce::String ("A part") : pt.name) + ": no valid region (startBeat < endBeat)."); continue; }
        pt.alternative = num (x["alternative"], d) ? juce::jlimit (-1, 4, (int) d) : -1;
        pt.why = clean (x["why"], 600);
        pt.notes = notesFrom (x["notes"], problems, pt.name.isEmpty() ? juce::String ("a part") : pt.name, juce::jmax (0, 50000 - total));
        total += (int) pt.notes.size();
        if (pt.name.isEmpty()) pt.name = juce::String (juce::CharPointer_UTF8 ("lim\xc3\xb3n part"));
        p.parts.push_back (std::move (pt));
    }
    return p;
}

Performance Performance::fromJson (const juce::String& json, juce::StringArray& problems)
{
    juce::var v;
    if (juce::JSON::parse (json, v).failed()) { problems.add ("Not valid JSON."); return {}; }
    return fromVar (v, problems);
}

// -----------------------------------------------------------------------------
//  Validation: data only, checked against the project
// -----------------------------------------------------------------------------
Validation validate (const Performance& perf, Project& project, const juce::String& projectFingerprint)
{
    Validation v;
    auto& out = v.accepted;
    out.provider = perf.provider; out.summary = perf.summary; out.basedOn = perf.basedOn; out.mode = perf.mode; out.notes = perf.notes;
    if (perf.basedOn.isNotEmpty() && perf.basedOn != (projectFingerprint.isNotEmpty() ? projectFingerprint : sugar::fingerprint (project)))
    {
        v.rejected.add (juce::String (juce::CharPointer_UTF8 ("This performance was made for a different version of the project (it changed since lim\xc3\xb3n con sal listened, or it belongs to another project).")));
        return v;
    }
    const double songEnd = project.getEndBeat();
    for (auto p : perf.parts)
    {
        const juce::String who = p.name;
        if (p.notes.empty()) { v.rejected.add (who + ": no notes."); continue; }
        if (p.startBeat > songEnd + 64.0 * project.beatsPerBar) { v.rejected.add (who + ": starts far after the song ends."); continue; }
        if (p.endBeat - p.startBeat > 4096) { v.rejected.add (who + ": longer than 1024 bars."); continue; }
        TrackPtr src = p.sourceTrackId != 0 ? project.findTrack (p.sourceTrackId) : TrackPtr();
        if (p.sourceTrackId != 0 && src == nullptr) { v.rejected.add (who + ": the track it follows (" + juce::String (p.sourceTrackId) + ") isn't in the project."); continue; }
        if (p.instrument == "copy")
        {
            if (src == nullptr || src->type != Track::Type::Instrument) { v.rejected.add (who + ": \"copy\" needs an instrument track to copy from."); continue; }
        }
        else if (findInstrument (p.instrument) == nullptr) { v.rejected.add (who + ": unknown instrument \"" + p.instrument + "\"."); continue; }
        if (p.preset.isNotEmpty() && p.instrument != "copy")
        {
            bool found = false;
            for (auto& fp : factoryPresets (p.instrument)) found = found || fp.name == p.preset;
            if (! found) { v.rejected.add (who + ": preset \"" + p.preset + "\" doesn't exist, the instrument's default sound is used."); p.preset.clear(); }
        }
        if (p.replacesSource && src == nullptr) p.replacesSource = false;
        // notes must lie in the part's region
        int outside = 0;
        std::vector<Note> kept;
        for (auto& n : p.notes)
        {
            if (n.start < p.startBeat - 1.0e-6 || n.start >= p.endBeat) { ++outside; continue; }
            auto m = n; m.length = juce::jmin (m.length, p.endBeat - m.start + 8.0);
            kept.push_back (m);
        }
        if (outside > 0) v.rejected.add (who + ": " + juce::String (outside) + " note" + (outside == 1 ? " lies" : "s lie") + " outside its region and " + (outside == 1 ? "was" : "were") + " left out.");
        if (kept.empty()) continue;
        p.notes = std::move (kept);
        out.parts.push_back (std::move (p));
    }
    return v;
}

// -----------------------------------------------------------------------------
//  Into the project
// -----------------------------------------------------------------------------
bool addToProject (const Performance& perf, int alternative, Project& project, AudioEngine& engine, juce::String& error,
                   std::vector<int>* createdIds, std::vector<std::pair<int, bool>>* mutedSources)
{
    int added = 0;
    for (auto& p : perf.parts)
    {
        if (p.alternative >= 0 && p.alternative != alternative) continue;
        TrackPtr src = p.sourceTrackId != 0 ? project.findTrack (p.sourceTrackId) : TrackPtr();
        FxPtr inst;
        juce::String err;
        if (p.instrument == "copy")
        {
            if (src != nullptr && src->instrument != nullptr)
            {
                inst = engine.createFx (src->instrument->type, src->instrument->type == "plugin" ? &src->instrument->plugin : nullptr, err);
                if (inst != nullptr && inst->processor != nullptr && src->instrument->processor != nullptr)
                {
                    juce::MemoryBlock state;
                    src->instrument->processor->getStateInformation (state);
                    inst->processor->setStateInformation (state.getData(), (int) state.getSize());
                }
            }
        }
        else if (const auto sfz = recordedInstrumentFile (p.instrument); sfz != juce::File())
        {
            // a recorded instrument (Piano, Marimba): the multisampler playing its recording (it loads in the background;
            // renders wait for it)
            inst = engine.createFx ("builtin:multisampler", nullptr, err);
            if (inst != nullptr && inst->processor != nullptr && ! multiSamplerLoad (inst->processor.get(), sfz))
                err = "its recording couldn't be loaded";
        }
        else
        {
            inst = engine.createFx ("builtin:" + p.instrument, nullptr, err);
            if (inst != nullptr && inst->processor != nullptr && p.preset.isNotEmpty())
                for (auto& fp : factoryPresets (p.instrument)) if (fp.name == p.preset) { applyFactoryPreset (*inst->processor, fp); break; }
        }
        auto t = project.addTrack (Track::Type::Instrument);
        if (t == nullptr) { error = "Couldn't add a track."; return false; }
        t->name = p.name;
        if (inst != nullptr) project.setInstrument (t->id, inst);
        else if (p.instrument != "copy" || (src != nullptr && src->instrument != nullptr)) error = "The instrument for " + p.name + " couldn't be made (" + err + "); it plays the track's own synth.";
        if (src != nullptr && p.instrument == "copy") { t->volume = src->volume; t->pan = src->pan; t->submixId = src->submixId; }
        // the recorded piano is a full, loud instrument: a two-handed part starts well under the song (the fader is yours)
        if (p.instrument == "piano") t->volume = p.role == "piano" ? 0.42f : 0.55f;
        // one clip over the part's region; notes relative to it
        const double start = p.startBeat;
        double end = p.endBeat;
        for (auto& n : p.notes) end = juce::jmax (end, n.start + n.length);
        auto clip = project.addMidiClip (t->id, start, juce::jmax (0.25, end - start));
        if (clip != nullptr)
        {
            const juce::ScopedLock sl (project.lock);
            clip->name = p.name;
            clip->lengthBeats = juce::jmax (0.25, p.endBeat - start);
            for (auto& n : p.notes)
            {
                MidiNote m; m.pitch = n.pitch; m.start = n.start - start; m.length = n.length; m.velocity = n.velocity; m.lyric = n.lyric;
                clip->notes.push_back (m);
            }
            std::sort (clip->notes.begin(), clip->notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        }
        if (createdIds) createdIds->push_back (t->id);
        if (p.replacesSource && src != nullptr && ! src->mute)
        {
            if (mutedSources) mutedSources->push_back ({ src->id, src->mute });
            src->mute = true;
        }
        ++added;
    }
    if (added == 0 && error.isEmpty()) error = "Nothing to add.";
    project.changed();
    return added > 0;
}

bool Applier::apply (const Performance& perf, int alternative, Project& project, AudioEngine& engine, juce::String& error)
{
    if (engine.isRecording()) { error = "RENASOUND is recording: nothing is added now."; return false; }
    forget();
    project.beginEdit();   // one undo step for the whole performance
    std::vector<int> ids; std::vector<std::pair<int, bool>> mutes;
    const bool ok = addToProject (perf, alternative, project, engine, error, &ids, &mutes);
    if (! ok) { if (! ids.empty()) project.undo(); return false; }
    created = ids; muted = mutes;
    applied = true; showingB = true;
    serialAfter = project.editSerial;
    return true;
}

bool Applier::canUndo (const Project& p) const { return applied && p.editSerial == serialAfter && p.canUndo(); }

bool Applier::undo (Project& p)
{
    if (! canUndo (p)) return false;
    if (! showingB) showB (true, p);
    p.undo();
    forget();
    return true;
}

void Applier::showB (bool b, Project& p)
{
    if (! applied) return;
    {
        const juce::ScopedLock sl (p.lock);
        for (int id : created) if (auto t = p.findTrack (id)) t->mute = ! b;
        for (auto& [id, was] : muted) if (auto t = p.findTrack (id)) t->mute = b ? true : was;
    }
    showingB = b;
    p.changed();
}

}
