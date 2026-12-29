// RenderTest modes for limón con sal (the session musician)
#include <JuceHeader.h>
#include "../Source/Model.h"
#include "../Source/AudioEngine.h"
#include "../Source/Export.h"
#include "../Source/Sugar/SugarSandbox.h"
#include "../Source/LimonConSal/LcsSession.h"
#include "../Source/LimonConSal/LcsEngine.h"
#include "../Source/LimonConSal/LcsProvider.h"
#include <iostream>

namespace
{
    using namespace rs;

    // A song with a known answer: C G Am F (one bar each), bass on the roots, drums with swung hats
    void buildSynthSong (Project& project, AudioEngine& engine, int bars, double swing)
    {
        juce::String e;
        project.bpm = 96; project.beatsPerBar = 4;
        const int prog[][4] { { 60, 64, 67, 72 }, { 59, 62, 67, 71 }, { 57, 60, 64, 69 }, { 57, 60, 65, 69 } };   // C, G/B voicing, Am, F
        const int roots[] { 36, 43, 45, 41 };
        auto keys = project.addTrack (Track::Type::Instrument); keys->name = "Keys";
        if (auto s = engine.createFx ("builtin:epiano", nullptr, e)) project.setInstrument (keys->id, s);
        auto kc = project.addMidiClip (keys->id, 0, bars * 4.0);
        auto bass = project.addTrack (Track::Type::Instrument); bass->name = "Bass";
        if (auto s = engine.createFx ("builtin:acid", nullptr, e)) project.setInstrument (bass->id, s);
        auto bc = project.addMidiClip (bass->id, 0, bars * 4.0);
        auto drums = project.addTrack (Track::Type::Instrument); drums->name = "Drums";
        if (auto s = engine.createFx ("builtin:drums", nullptr, e)) project.setInstrument (drums->id, s);
        auto dc = project.addMidiClip (drums->id, 0, bars * 4.0);
        for (int b = 0; b < bars; ++b)
        {
            const int c = b % 4;
            for (int beat : { 0, 2 })
                for (int p : prog[c]) { MidiNote n; n.pitch = p; n.start = b * 4 + beat; n.length = 1.8; n.velocity = 0.7f; kc->notes.push_back (n); }
            for (int beat = 0; beat < 4; ++beat) { MidiNote n; n.pitch = roots[c] + (beat == 2 ? 7 : 0); n.start = b * 4 + beat; n.length = 0.9; n.velocity = 0.8f; bc->notes.push_back (n); }
            for (int beat = 0; beat < 4; ++beat)
            {
                MidiNote k; k.pitch = beat % 2 == 0 ? 36 : 38; k.start = b * 4 + beat; k.length = 0.25; k.velocity = 0.9f; dc->notes.push_back (k);
                for (double off : { 0.0, swing }) { MidiNote h; h.pitch = 42; h.start = b * 4 + beat + off; h.length = 0.2; h.velocity = off > 0 ? 0.5f : 0.7f; dc->notes.push_back (h); }
            }
        }
    }

    void printSession (const lcs::Session& s)
    {
        std::cout << "key " << s.key.name() << " (confidence " << juce::String (s.keyConfidence, 2) << "), " << s.bpm << " BPM " << s.beatsPerBar << "/4, " << s.lengthBeats << " beats\n";
        std::cout << "chords:";
        for (size_t i = 0; i < s.chords.size() && i < 48; ++i)
            std::cout << " " << s.chords[i].chord.name (s.key.flatsPreferred()) << "@" << s.chords[i].beat << (s.chords[i].confidence < 0.5f ? "?" : "");
        std::cout << "\ngroove (" << s.groove.source << ", conf " << juce::String (s.groove.confidence, 2) << ", swing8 " << juce::String (s.groove.swing8, 3) << ", swing16 "
                  << juce::String (s.groove.swing16, 3) << ")\n";
        auto row = [] (const char* name, const std::vector<float>& v)
        {
            std::cout << "  " << juce::String (name).paddedRight (' ', 6);
            for (auto x : v) std::cout << (x > 0.75f ? "X" : x > 0.4f ? "x" : x > 0.15f ? "." : " ");
            std::cout << "\n";
        };
        row ("all", s.groove.all); row ("kick", s.groove.kick); row ("snare", s.groove.snare); row ("hat", s.groove.hat);
        std::cout << "sections:";
        for (auto& sc : s.sections) std::cout << " " << sc.name << "(" << sc.label << " " << sc.startBeat / s.beatsPerBar << "-" << sc.endBeat / s.beatsPerBar << " e" << juce::String (sc.energy, 2) << ")";
        std::cout << "\ngenre " << s.genreName << "; missing: " << s.missing.joinIntoString (", ") << "; lead vocal " << s.leadVocalId << "\n";
        for (auto& t : s.tracks)
        {
            std::cout << "  " << t.name.paddedRight (' ', 22) << sugar::roleId (t.role) << (t.isMidi ? (t.isDrums ? " drum-midi" : " midi") : " audio") << (t.pitched ? " pitched" : "");
            if (t.notes > 0) std::cout << " | " << t.notes << " notes " << t.lowPitch << "-" << t.highPitch << " poly " << juce::String (t.polyphony, 1) << " vel " << juce::String (t.velocityMean, 2) << " timing " << juce::String (t.timingMs, 1) << "ms";
            std::cout << "\n";
        }
    }
}

int lcsTests (int argc, char** argv)
{
    using namespace rs;
    const juce::String mode (argv[1]);
    if (mode == "--lcssynth" && argc >= 3)
    {
        // --lcssynth <out.renasound> [bars] [swing]
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        buildSynthSong (project, engine, argc >= 4 ? juce::String (argv[3]).getIntValue() : 16, argc >= 5 ? juce::String (argv[4]).getDoubleValue() : 0.6);
        const bool ok = project.save (juce::File (argv[2]));
        std::cout << (ok ? "saved " : "couldn't save ") << argv[2] << "\n";
        return ok ? 0 : 1;
    }
    if (mode == "--lcssynthaudio" && argc >= 3)
    {
        // --lcssynthaudio <folder>: the same song as audio stems (each track rendered alone), and a project of them
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        buildSynthSong (project, engine, 16, 0.6);
        engine.prepareAllOffline();
        juce::File dir (argv[2]); dir.createDirectory();
        AudioCache cache2; Project audio (cache2); AudioEngine engine2 (audio);
        audio.bpm = project.bpm;
        for (auto& t : project.tracks)
        {
            juce::AudioBuffer<float> b; juce::String err;
            engine.renderMix (b, t->id, false, {}, err);
            auto f = dir.getChildFile (t->name + ".wav");
            exporter::Settings st; exporter::SongInfo info;
            if (! exporter::write (b, engine.getSampleRate(), st, info, f, err)) { std::cerr << err << "\n"; return 1; }
            auto at = audio.addTrack (Track::Type::Audio); at->name = t->name;
            audio.addAudioClip (at->id, f, 0);
        }
        const bool ok = audio.save (dir.getChildFile ("synth-audio.renasound"));
        std::cout << (ok ? "saved" : "couldn't save") << "\n";
        return ok ? 0 : 1;
    }
    if (mode == "--lcsintent" && argc >= 3)
    {
        // --lcsintent "<direction>": how the direction is read (structured intent)
        const auto in = lcs::readIntent (juce::String::fromUTF8 (argv[2]));
        for (auto& i : in.items)
            std::cout << "  " << (i.negative ? "AVOID " : "WANT  ") << i.kind << ":" << i.id << (i.target.isNotEmpty() ? " [" + i.target + "]" : juce::String())
                      << (i.amount < 1.0f ? " (a little)" : "") << "   <- \"" << i.heard << "\"\n";
        std::cout << in.describe() << "\n";
        return 0;
    }
    if (mode == "--lcsremote" && argc >= 5)
    {
        // --lcsremote <project> <openai-compatible endpoint> <model> [direction]: the external path, through a plan or a performance
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        engine.prepareAllOffline();
        sugar::Sandbox box (project, engine.getSampleRate());
        lcs::Session s; juce::String err;
        if (! lcs::analyseSession (box.getEngine(), box.getProject(), s, {}, err)) { std::cerr << err << "\n"; return 1; }
        lcs::ProviderSettings ps; ps.kind = "openai"; ps.endpoint = argv[3]; ps.model = argv[4]; ps.enabled = true;
        juce::String why;
        auto provider = lcs::createProvider (ps, "test-key", why);
        std::cout << "provider: " << provider->getName() << (why.isNotEmpty() ? " (" + why + ")" : juce::String()) << "\n";
        lcs::Request r; r.mode = lcs::Mode::Compose; r.startBeat = 0; r.endBeat = 32;
        r.direction = argc >= 6 ? juce::String (argv[5]) : juce::String ("neoclassical piano, avoid repeating arpeggios");
        const auto json = provider->perform (s.toJson(), juce::JSON::toString (r.toVar()), err);
        if (json.isEmpty()) { std::cout << "error: " << err << "\n"; return 1; }
        juce::StringArray problems;
        auto perf = lcs::Performance::fromJson (json, problems);
        auto v = lcs::validate (perf, project);
        std::cout << "answer from: " << perf.provider << "\n" << "parts: " << (int) v.accepted.parts.size() << ", notes: " << v.accepted.noteCount() << ", rejected: " << v.rejected.joinIntoString (" | ") << "\n";
        for (auto& n : perf.notes) std::cout << "  note: " << n << "\n";
        return v.accepted.empty() ? 1 : 0;
    }
    if (mode == "--lcsprojfolder")
    {
        // a new project records into the shared folder until it's saved; then it gets its own folder and its takes move in
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        AudioEngine::setActiveProject (&project);
        AudioEngine::takeUnsavedMedia();
        int failures = 0;
        auto check = [&] (const char* what, bool ok) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n"; if (! ok) ++failures; };
        check ("untitled: recordings go to the shared folder", AudioEngine::getRecordingsFolder() == AudioEngine::getSharedRecordingsFolder());
        auto f = AudioEngine::newMediaFile ("Folder test take");
        {
            juce::AudioBuffer<float> b (2, 4410); b.clear(); b.setSample (0, 100, 0.5f);
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> st (f.createOutputStream());
            auto w = wav.createWriterFor (st, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto t = project.addTrack (Track::Type::Audio);
        project.beginEdit();
        auto c = project.addAudioClip (t->id, f, 0);
        project.beginEdit();   // an undo state that names the file
        t->height = 140;
        const auto where = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-folder-test");
        where.deleteRecursively();
        where.createDirectory();
        juce::StringArray notMoved; juce::String err;
        const auto saved = AudioEngine::saveProjectInOwnFolder (project, where.getChildFile ("My Tune.renasound"), notMoved, err);
        std::cout << "        saved as " << saved.getFullPathName() << "\n";
        check ("the project is in its own folder", saved == where.getChildFile ("My Tune").getChildFile ("My Tune.renasound") && saved.existsAsFile());
        check ("with a Recordings folder", where.getChildFile ("My Tune").getChildFile ("Recordings").isDirectory());
        const auto moved = where.getChildFile ("My Tune").getChildFile ("Recordings").getChildFile ("Folder test take.wav");
        check ("the take made before saving moved in", moved.existsAsFile() && ! f.existsAsFile());
        check ("the clip plays the moved file", c->audio != nullptr && c->audio->file == moved);
        check ("the saved project names the moved file", saved.loadFileAsString().contains (moved.getFullPathName()));
        check ("so does the undo history", [&] { project.undo(); auto c2 = project.findTrack (t->id); return c2 != nullptr && ! c2->clips.empty() && c2->clips[0]->audio != nullptr && c2->clips[0]->audio->file == moved; }());
        check ("saved: recordings now go into the project's folder", AudioEngine::getRecordingsFolder() == moved.getParentDirectory());
        if (auto tt = project.findTrack (t->id)) tt->height = 140;   // (the undo above took it back)
        auto again = AudioEngine::saveProjectInOwnFolder (project, saved, notMoved, err);
        check ("saving into the same folder doesn't nest another one", again == saved);
        check ("a track's height is saved", [&] { AudioCache c3; Project p2 (c3); p2.load (saved); return ! p2.tracks.empty() && p2.tracks[0]->height == 140; }());
        where.deleteRecursively();
        std::cout << (failures == 0 ? "all project folder checks passed\n" : juce::String (failures) + " FAILED\n");
        AudioEngine::setActiveProject (nullptr);
        return failures == 0 ? 0 : 1;
    }
    if (mode == "--lcsvalidate" && argc >= 3)
    {
        // --lcsvalidate <project>: what comes back from a provider is data, checked before it can touch the song
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        engine.prepareAllOffline();
        const auto fp = sugar::fingerprint (project);
        int failures = 0;
        auto check = [&] (const char* what, bool ok) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n"; if (! ok) ++failures; };
        auto note = [] (double pitch, double start, double len, double vel)
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("pitch", pitch); o->setProperty ("start", start); o->setProperty ("length", len); o->setProperty ("velocity", vel);
            return juce::var (o);
        };
        auto part = [] (const juce::String& inst, double a, double b, juce::Array<juce::var> notes)
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("name", "Test"); o->setProperty ("role", "melody"); o->setProperty ("instrument", inst);
            o->setProperty ("startBeat", a); o->setProperty ("endBeat", b); o->setProperty ("notes", notes);
            return juce::var (o);
        };
        auto perf = [] (juce::Array<juce::var> parts, const juce::String& basedOn)
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("schema", "limon.performance/1"); o->setProperty ("mode", "compose");
            if (basedOn.isNotEmpty()) o->setProperty ("basedOn", basedOn);
            o->setProperty ("parts", parts);
            return juce::JSON::toString (juce::var (o));
        };
        auto run = [&] (const juce::String& json, juce::StringArray& problems) { auto p = lcs::Performance::fromJson (json, problems); return lcs::validate (p, project); };
        {
            juce::StringArray pr; auto v = run ("{ not json", pr);
            check ("broken JSON is refused", v.accepted.empty() && pr.size() == 1);
        }
        {
            juce::StringArray pr; auto v = run ("{\"schema\":\"something/9\",\"parts\":[]}", pr);
            check ("an unknown schema is refused", v.accepted.empty() && pr[0].contains ("schema"));
        }
        {
            juce::StringArray pr; auto v = run (perf ({ part ("epiano", 0, 8, { note (60, 0, 1, 0.8) }) }, "0123456789abcdef0123456789abcdef-1"), pr);
            check ("a performance for another version of the song is refused", v.accepted.empty() && v.rejected.size() == 1 && v.rejected[0].contains ("different version"));
        }
        {
            juce::StringArray pr;
            auto v = run (perf ({ part ("epiano", 0, 8, { note (200, 0, 1, 0.8), note (60, -3, 1, 0.8), note (62, 1, 1000, 0.8), note (64, 2, 1, 5.0), note (65, 3, 0, 0.5),
                                                    note (67, 4, 1, 0.7), note (69, 9, 1, 0.7) }) }, fp), pr);
            int n = v.accepted.empty() ? 0 : (int) v.accepted.parts[0].notes.size();
            bool sane = true;
            if (! v.accepted.empty()) for (auto& x : v.accepted.parts[0].notes) sane = sane && x.pitch >= 0 && x.pitch <= 127 && x.start >= 0 && x.length > 0 && x.length <= 64 && x.velocity >= 0 && x.velocity <= 1;
            std::cout << "        " << n << " of 7 hostile notes kept; problems: " << pr.joinIntoString (" | ") << " | " << v.rejected.joinIntoString (" | ") << "\n";
            check ("impossible notes are dropped or clamped, the rest kept", n >= 1 && n <= 4 && sane);
        }
        {
            juce::StringArray pr; auto v = run (perf ({ part ("theremin-9000", 0, 8, { note (60, 0, 1, 0.8) }), part ("epiano", 0, 8, { note (60, 0, 1, 0.8) }) }, fp), pr);
            check ("an unknown instrument is refused, other parts kept", v.accepted.parts.size() == 1 && v.rejected.size() == 1);
        }
        {
            juce::StringArray pr;
            juce::Array<juce::var> one; one.add (part ("epiano", 0, 8, { note (60, 0, 1, 0.8) }));
            auto* o = one[0].getDynamicObject(); o->setProperty ("sourceTrackId", 987654); o->setProperty ("replacesSource", true);
            auto v = run (perf (one, fp), pr);
            check ("a part that follows a track that isn't there is refused", v.accepted.empty() && v.rejected.size() == 1);
        }
        {
            juce::StringArray pr; juce::Array<juce::var> many;
            for (int i = 0; i < 40; ++i) many.add (part ("epiano", 0, 8, { note (60, 0, 1, 0.8) }));
            auto v = run (perf (many, fp), pr);
            check ("no more than 12 parts", v.accepted.parts.size() <= 12);
        }
        {
            juce::StringArray pr; juce::Array<juce::var> lots;
            for (int i = 0; i < 70000; ++i) lots.add (note (60 + i % 12, (i % 8000) * 0.01, 0.01, 0.5));
            auto v = run (perf ({ part ("epiano", 0, 100, lots) }, fp), pr);
            check ("no more than 50000 notes", v.accepted.noteCount() <= 50000);
        }
        {
            juce::StringArray pr; auto v = run (perf ({ part ("epiano", 0, 8, { note (60, 0, 1, 0.8) }) }, {}), pr);
            juce::String err; lcs::Applier ap;
            const int before = (int) project.tracks.size();
            const bool ok = ap.apply (v.accepted, -1, project, engine, err);
            check ("a valid hand-written performance (no basedOn) is added as one new track", ok && (int) project.tracks.size() == before + 1);
            ap.undo (project);
            check ("and undo restores the project exactly", sugar::fingerprint (project) == fp);
        }
        std::cout << (failures == 0 ? "all validation checks passed\n" : juce::String (failures) + " FAILED\n");
        return failures == 0 ? 0 : 1;
    }
    if (mode == "--lcsan" && argc >= 3)
    {
        // --lcsan <project> [out.json]
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        sugar::Sandbox box (project, engine.getSampleRate());
        lcs::Session s; juce::String err;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! lcs::analyseSession (box.getEngine(), box.getProject(), s, {}, err)) { std::cerr << err << "\n"; return 1; }
        std::cout << "listened in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s\n";
        printSession (s);
        if (argc >= 4) juce::File (argv[3]).replaceWithText (s.toJson());
        lcs::Session back; juce::String e2;
        const bool ok = lcs::sessionFromVar (juce::JSON::parse (s.toJson()), back, e2);
        std::cout << "JSON round trip: " << (ok && back.chords.size() == s.chords.size() && back.tracks.size() == s.tracks.size() ? "ok" : "FAILED " + e2) << "\n";
        return 0;
    }
    if (mode == "--lcs" && argc >= 4)
    {
        // --lcs <project> <compose|interpret|humanise|variations|arrange> [key=value ...]
        //   instrument= part= source=<track name> from=<bar> to=<bar> expression= complexity= human= direction= lyrics=<file> emotion= seed= out=<dir>
        AudioCache cache; Project project (cache); AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        engine.prepareAllOffline();
        std::map<juce::String, juce::String> opt;
        for (int i = 4; i < argc; ++i) { juce::String a (argv[i]); opt[a.upToFirstOccurrenceOf ("=", false, false)] = a.fromFirstOccurrenceOf ("=", false, false); }
        const auto fp0 = sugar::fingerprint (project);
        sugar::Sandbox box (project, engine.getSampleRate());
        lcs::Session s; juce::String err;
        if (! lcs::analyseSession (box.getEngine(), box.getProject(), s, {}, err)) { std::cerr << err << "\n"; return 1; }
        std::cout << "key " << s.key.name() << ", style " << s.genreName << ", missing: " << s.missing.joinIntoString (", ") << ", lead vocal " << s.leadVocalId << "\n";
        lcs::Request r;
        r.mode = lcs::modeFromId (argv[3]);
        if (opt.count ("instrument")) r.instrument = opt["instrument"];
        if (opt.count ("part")) r.part = opt["part"];
        if (opt.count ("expression")) r.expression = opt["expression"].getFloatValue();
        if (opt.count ("complexity")) r.complexity = opt["complexity"].getFloatValue();
        if (opt.count ("human")) r.humanFeel = opt["human"].getFloatValue();
        if (opt.count ("density")) r.density = opt["density"].getFloatValue();
        if (opt.count ("improvise")) r.improvise = opt["improvise"].getIntValue() != 0;
        if (opt.count ("direction")) r.direction = opt["direction"];
        if (opt.count ("emotion")) r.emotion = opt["emotion"];
        if (opt.count ("seed")) r.seed = opt["seed"].getLargeIntValue();
        if (opt.count ("lyrics")) r.lyrics = juce::File (opt["lyrics"]).loadFileAsString();
        const double bar = project.beatsPerBar;
        if (opt.count ("from")) r.startBeat = (opt["from"].getDoubleValue() - 1) * bar;
        r.endBeat = opt.count ("to") ? opt["to"].getDoubleValue() * bar : project.getEndBeat();
        if (opt.count ("source"))
            for (auto& t : project.tracks)
                if (t->name == opt["source"])
                {
                    r.sourceTrackId = t->id;
                    r.sourceInstrument = t->instrument != nullptr ? t->instrument->type : juce::String();
                    for (auto& c : t->clips)
                        for (auto& n : c->notes)
                        {
                            const double at = c->startBeat + n.start;
                            if (at >= r.startBeat && at < r.endBeat && n.start < c->lengthBeats) { lcs::Note x; x.pitch = n.pitch; x.start = at; x.length = n.length; x.velocity = n.velocity; r.sourceNotes.push_back (x); }
                        }
                }
        // through JSON, the way any provider would see it
        auto provider = lcs::createLocalProvider();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto json = provider->perform (s.toJson(), juce::JSON::toString (r.toVar()), err);
        std::cout << "performed in " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) << " ms\n";
        if (json.isEmpty()) { std::cerr << "failed: " << err << "\n"; return 1; }
        juce::StringArray problems;
        auto perf = lcs::Performance::fromJson (json, problems);
        for (auto& p : problems) std::cout << "  problem: " << p << "\n";
        std::cout << "summary: " << perf.summary << "\n";
        for (auto& n : perf.notes) std::cout << "  note: " << n << "\n";
        auto v = lcs::validate (perf, project);
        for (auto& x : v.rejected) std::cout << "  rejected: " << x << "\n";
        // musical checks, part by part
        for (auto& p : v.accepted.parts)
        {
            int inKey = 0, strong = 0, strongChord = 0, downRoot = 0, down = 0; int lo = 127, hi = 0; double vsum = 0, vsq = 0;
            for (auto& n : p.notes)
            {
                lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); vsum += n.velocity; vsq += n.velocity * n.velocity;
                if (s.key.inScale (n.pitch)) ++inKey;
                const auto ch = s.chordAt (n.start + 0.01);
                const bool onBeat = std::abs (n.start - std::round (n.start)) < 0.03;
                if (onBeat) { ++strong; if (! ch.valid() || ch.contains (n.pitch)) ++strongChord; }
                if (std::abs (std::fmod (n.start, bar)) < 0.03) { ++down; if (ch.valid() && lcs::mod12 (n.pitch) == ch.bassPc()) ++downRoot; }
            }
            const int nn = (int) p.notes.size();
            const double vm = nn ? vsum / nn : 0, vsd = nn ? std::sqrt (juce::jmax (0.0, vsq / nn - vm * vm)) : 0;
            std::cout << "part \"" << p.name << "\" [" << p.role << ", " << p.instrument << (p.preset.isNotEmpty() ? " / " + p.preset : juce::String()) << (p.alternative >= 0 ? ", alt " + juce::String (p.alternative) : juce::String())
                      << "] " << nn << " notes, " << juce::String (nn / juce::jmax (1.0, (p.endBeat - p.startBeat) / bar), 1) << "/bar, range " << lo << "-" << hi
                      << ", in key " << juce::roundToInt (100.0 * inKey / juce::jmax (1, nn)) << "%, on-beat chord tones " << juce::roundToInt (100.0 * strongChord / juce::jmax (1, strong)) << "%"
                      << (p.role == "bass" ? ", downbeats on the chord's bass " + juce::String (juce::roundToInt (100.0 * downRoot / juce::jmax (1, down))) + "%" : juce::String())
                      << ", velocity " << juce::String (vm, 2) << " +/- " << juce::String (vsd, 2) << "\n    " << p.why << "\n    ";
            int shown = 0;
            for (auto& n : p.notes)
            {
                if (n.start >= p.startBeat + 2 * bar || shown > 40) break;
                std::cout << lcs::pcName (n.pitch, s.key.flatsPreferred()) << (n.pitch / 12 - 1) << "@" << juce::String (n.start - p.startBeat, 2) << (n.lyric.isNotEmpty() ? "'" + n.lyric + "'" : juce::String()) << " ";
                ++shown;
            }
            std::cout << "\n";
        }
        if (opt.count ("out"))
        {
            juce::File dir (opt["out"]); dir.createDirectory();
            dir.getChildFile ("session.json").replaceWithText (s.toJson());
            dir.getChildFile ("request.json").replaceWithText (juce::JSON::toString (r.toVar()));
            dir.getChildFile ("performance.json").replaceWithText (v.accepted.toJson());
        }
        // apply (alternative 0 for variations), check undo
        lcs::Applier ap;
        const int alt = v.accepted.numAlternatives() > 0 ? 0 : -1;
        const int before = (int) project.tracks.size();
        if (! ap.apply (v.accepted, alt, project, engine, err)) { std::cout << "apply failed: " << err << "\n"; return 1; }
        std::cout << "applied: " << (int) project.tracks.size() - before << " new track(s)";
        for (auto id : ap.createdTracks()) if (auto t = project.findTrack (id)) std::cout << " \"" << t->name << "\" (" << (t->instrument ? t->instrument->type : juce::String ("synth")) << ", " << (t->clips.empty() ? 0 : (int) t->clips.front()->notes.size()) << " notes)";
        std::cout << "\n";
        if (opt.count ("out"))
        {
            // the song with the new part, for listening
            sugar::Sandbox b2 (project, engine.getSampleRate());
            juce::AudioBuffer<float> mix; juce::String e2;
            b2.getEngine().prepareAllOffline();
            b2.getEngine().renderMix (mix, 0, true, {}, e2);
            exporter::Settings st; exporter::SongInfo info;
            exporter::write (mix, engine.getSampleRate(), st, info, juce::File (opt["out"]).getChildFile ("with-part.wav"), e2);
            project.save (juce::File (opt["out"]).getChildFile ("with-part.renasound"));
        }
        {
            sugar::Sandbox copy (project, engine.getSampleRate());
            std::cout << "a copy of the project with the part has the same fingerprint: " << (sugar::fingerprint (copy.getProject()) == sugar::fingerprint (project) ? "yes" : "no") << "\n";
        }
        ap.showB (false, project);
        ap.showB (true, project);
        std::cout << "undo offered: " << (ap.canUndo (project) ? "yes" : "no");
        ap.undo (project);
        std::cout << ", restores the project exactly: " << (sugar::fingerprint (project) == fp0 ? "yes" : "NO") << "\n";
        return 0;
    }
    std::cerr << "unknown limón con sal test\n";
    return 1;
}
