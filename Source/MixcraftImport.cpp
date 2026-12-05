#include "MixcraftImport.h"
#include "Effects.h"
#include "FxMatch.h"
#include "SoundMatch.h"

namespace rs
{

namespace
{
    // Mixcraft positions are in ticks of 1/500 beat; lengths / offsets in milliseconds.
    constexpr double ticksPerBeat = 500.0;

    // Bounds-checked reads: the file comes from outside, so never trust it.
    struct Reader
    {
        const juce::uint8* data;
        size_t size;

        bool has (size_t off, size_t n) const { return off <= size && n <= size - off; }
        double f64 (size_t off) const
        {
            if (! has (off, 8)) return 0.0;
            double v; std::memcpy (&v, data + off, 8);
            return std::isfinite (v) ? v : 0.0;
        }
        juce::int32 i32 (size_t off) const
        {
            if (! has (off, 4)) return 0;
            juce::int32 v; std::memcpy (&v, data + off, 4);
            return v;
        }
        juce::uint32 u32 (size_t off) const { return (juce::uint32) i32 (off); }
        juce::String str (size_t off, size_t maxLen) const
        {
            if (! has (off, 1)) return {};
            maxLen = juce::jmin (maxLen, size - off);
            size_t n = 0;
            while (n < maxLen && data[off + n] != 0) ++n;
            return juce::String::createStringFromData (data + off, (int) n).trim();
        }
        juce::String id (size_t off) const { return has (off, 4) ? juce::String ((const char*) data + off, 4) : juce::String(); }
    };

    struct Chunk { juce::String id; size_t body = 0, size = 0; };

    // Flattens the RIFF tree into the order chunks appear in (that's the order Mixcraft relies on).
    void collectChunks (const Reader& r, size_t off, size_t end, std::vector<Chunk>& out, int depth)
    {
        while (off + 8 <= end && depth < 12)
        {
            const auto cid = r.id (off);
            const size_t size = r.u32 (off + 4);
            if (size > end - off - 8) break;   // corrupt / truncated
            if (cid == "RIFF" || cid == "LIST")
            {
                out.push_back ({ "LIST:" + r.id (off + 8), off + 12, size });   // marks where a list starts (e.g. a track's instrument)
                collectChunks (r, off + 12, off + 8 + size, out, depth + 1);
            }
            else
                out.push_back ({ cid, off + 8, size });
            off += 8 + size + (size & 1);
        }
    }

    struct AudioClipIn  { double startBeat, lengthSec, offsetSec, fileLenSec; juce::String path, relPath, name; };
    struct NoteIn       { int pitch; double start, length; float velocity; };
    struct MidiClipIn   { double startBeat, lengthBeats, loopBeats; std::vector<NoteIn> notes; };
    struct FxIn { juce::String name; juce::MemoryBlock state; std::map<juce::String, float> settings; };

    // An effect in a Mixcraft chain: its name, its VST3 settings when Mixcraft kept them in JUCE's format,
    // and for Mixcraft's own reverb, its main settings
    FxIn effectFrom (const Reader& r, const Chunk& c)
    {
        FxIn f;
        f.name = r.str (c.body + 88, 200);
        // the chunk as text, with its zero bytes blanked so the settings after them can be found
        juce::MemoryBlock raw (r.data + c.body, juce::jmin (c.size, (size_t) 4000000));
        for (size_t i = 0; i < raw.getSize(); ++i) if (raw[i] == 0) raw[i] = ' ';
        const juce::String body = raw.toString();
        const int x0 = body.indexOf ("<?xml"), x1 = body.indexOf ("</VST3PluginState>");
        if (x0 >= 0 && x1 > x0)
            if (auto xml = juce::parseXML (body.substring (x0, x1 + 18)))
                juce::AudioProcessor::copyXmlToBinary (*xml, f.state);
        if (const int s0 = body.indexOf ("<ProStudioReverbSettings"); s0 >= 0)
        {
            auto attr = [&] (const char* a) -> double
            {
                const auto at = body.indexOf (s0, juce::String (a) + "=\"");
                if (at < 0) return -1;
                return body.substring (at + (int) std::strlen (a) + 2).upToFirstOccurrenceOf ("\"", false, false).getDoubleValue();
            };
            if (const double t = attr ("mReverbTime"); t >= 0)       f.settings["size"] = (float) juce::jlimit (5.0, 100.0, 20.0 + t * 80.0);
            if (const double pd = attr ("mPreDelay"); pd >= 0)       f.settings["predelay"] = (float) juce::jlimit (0.0, 150.0, pd < 1.0 ? pd * 1000.0 : pd);
            if (const double hc = attr ("mHighCutFrequency"); hc >= 0) f.settings["damping"] = (float) juce::jlimit (0.0, 100.0, (1.0 - hc) * 100.0);
            if (const double m = attr ("mMix"); m >= 0)              f.settings["mix"] = (float) juce::jlimit (0.0, 100.0, m * 100.0);
        }
        return f;
    }

    struct TrackIn
    {
        bool midi = false;
        juce::String name, instrument;
        juce::String category, icon, device;   // "Keyboard - Piano", "_drumkit.png", "Acoustica Studio Drums"
        juce::MemoryBlock deviceState;         // a VST3 instrument's settings, when Mixcraft kept them in JUCE's format
        double volume = 1.0, pan = 0.0;
        bool mute = false;
        std::vector<FxIn> fx, instrumentFx;    // the track's effects; the instrument's own effects (they come first)
        std::vector<AudioClipIn> audio;
        std::vector<MidiClipIn> midiClips;
    };

    std::vector<NoteIn> notesFromEvents (const Reader& r, const Chunk& c)
    {
        // 16-byte records: double time (ticks, from clip start), then a MIDI message
        struct Ev { double beat; int status, d1, d2; };
        std::vector<Ev> evs;
        for (size_t i = 0; i + 16 <= c.size; i += 16)
        {
            const size_t o = c.body + i;
            evs.push_back ({ r.f64 (o) / ticksPerBeat, r.data[o + 8], r.data[o + 9], r.data[o + 10] });
        }
        std::vector<NoteIn> notes;
        std::map<int, std::pair<double, int>> held;   // pitch -> start, velocity
        for (auto& e : evs)
        {
            const int type = e.status & 0xF0;
            const int pitch = e.d1 & 0x7F;
            if (type == 0x90 && e.d2 > 0)
            {
                if (auto it = held.find (pitch); it != held.end())   // retrigger: close the old one
                    notes.push_back ({ pitch, it->second.first, juce::jmax (0.01, e.beat - it->second.first), it->second.second / 127.0f });
                held[pitch] = { e.beat, e.d2 };
            }
            else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
            {
                if (auto it = held.find (pitch); it != held.end())
                {
                    notes.push_back ({ pitch, it->second.first, juce::jmax (0.01, e.beat - it->second.first), it->second.second / 127.0f });
                    held.erase (it);
                }
            }
        }
        for (auto& [pitch, h] : held)
            notes.push_back ({ pitch, h.first, 0.25, h.second / 127.0f });
        return notes;
    }

    // Finds audio files by name across folders, built once per import.
    struct FileFinder
    {
        std::map<juce::String, juce::File> byName;   // lower-case file name -> file

        void scan (const juce::File& folder, int maxFiles = 60000)
        {
            if (! folder.isDirectory()) return;
            int n = 0;
            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                const auto f = entry.getFile();
                byName.emplace (f.getFileName().toLowerCase(), f);
                if (++n > maxFiles) break;
            }
        }

        juce::File find (const juce::String& winPath, const juce::String& relPath, const juce::File& projectDir) const
        {
            // 1) the original absolute path (works when opened on the same Windows PC)
            if (juce::File::isAbsolutePath (winPath) && juce::File (winPath).existsAsFile()) return juce::File (winPath);
            // 2) the path relative to the project, as Mixcraft stores it
            if (relPath.isNotEmpty())
            {
                auto rel = relPath.replaceCharacter ('\\', '/');
                while (rel.startsWithChar ('/')) rel = rel.substring (1);
                auto f = projectDir.getChildFile (rel);
                if (f.existsAsFile()) return f;
            }
            // 3) the same file name anywhere in the folders we scanned
            const auto name = winPath.fromLastOccurrenceOf ("\\", false, false).fromLastOccurrenceOf ("/", false, false).toLowerCase();
            if (auto it = byName.find (name); it != byName.end()) return it->second;
            return {};
        }
    };
}

bool isMixcraftProject (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return false;
    char header[12] {};
    in.read (header, 12);
    return std::memcmp (header, "RIFF", 4) == 0 && std::memcmp (header + 8, "MXC", 3) == 0;
}

MixcraftImport importMixcraftProject (const juce::File& projectFile, const juce::Array<juce::File>& extraSearchFolders)
{
    MixcraftImport result;

    juce::MemoryBlock mb;
    if (! projectFile.loadFileAsData (mb) || mb.getSize() < 16)
    {
        result.error = "Couldn't read the file.";
        return result;
    }
    const Reader r { (const juce::uint8*) mb.getData(), mb.getSize() };
    if (r.id (0) != "RIFF" || ! r.id (8).startsWith ("MXC"))
    {
        result.error = "This isn't a Mixcraft project (or it's from a version RENASOUND doesn't know yet).";
        return result;
    }

    std::vector<Chunk> chunks;
    collectChunks (r, 0, mb.getSize(), chunks, 0);

    // ---- walk the chunks in order: a track header is followed by its clips ----
    std::vector<TrackIn> tracks;
    double bpm = 0;
    MidiClipIn* openMidiClip = nullptr;
    bool instrumentListOpen = false;
    std::vector<FxIn> masterFx;
    std::vector<FxIn>* fxList = nullptr;   // the effect chain being read (the master's before the first track)

    for (auto& c : chunks)
    {
        if ((c.id == "TrkA" || c.id == "TrkM") && c.size >= 560)
        {
            TrackIn t;
            t.midi = c.id == "TrkM";
            if (t.midi)
            {
                t.instrument = r.str (c.body + 12, 250);
                t.icon = r.str (c.body + 268, 250);
                t.category = r.str (c.body + 568, 250);
                if (t.category.startsWithChar ('<')) t.category = {};   // "<ALL>"
                t.name = r.str (c.body + 828, 250);
                if (t.name.isEmpty()) t.name = t.instrument;
            }
            else
                t.name = r.str (c.body + 8, 250);
            t.volume = r.f64 (c.body + 528);
            t.pan = r.f64 (c.body + 536);
            t.mute = r.i32 (c.body + 544) == 1;
            if (! (t.volume >= 0.0 && t.volume <= 4.0)) t.volume = 1.0;
            if (! (t.pan >= -1.0 && t.pan <= 1.0)) t.pan = 0.0;
            tracks.push_back (t);
            openMidiClip = nullptr;
            instrumentListOpen = false;
            fxList = nullptr;
        }
        else if (c.id == "LIST:EfxL")
            fxList = tracks.empty() ? &masterFx : &tracks.back().fx;
        else if (c.id == "LIST:Eifx" && ! tracks.empty())
            fxList = &tracks.back().instrumentFx;
        else if (c.id == "LIST:EisL" && ! tracks.empty() && tracks.back().midi)
        {
            instrumentListOpen = true;   // the next device is this track's instrument
            fxList = nullptr;
        }
        else if (c.id == "EfxD" && ! instrumentListOpen && fxList != nullptr && c.size > 300)
            fxList->push_back (effectFrom (r, c));
        else if (c.id == "EfxD" && instrumentListOpen)
        {
            instrumentListOpen = false;
            auto& t = tracks.back();
            t.device = r.str (c.body + 88, 200);
            // VST3 instruments: Mixcraft keeps their settings as JUCE-style XML, which a JUCE host can hand straight back
            const juce::String body = juce::String::createStringFromData (r.data + c.body, (int) juce::jmin (c.size, (size_t) 4000000));
            const int x0 = body.indexOf ("<?xml"), x1 = body.indexOf ("</VST3PluginState>");
            if (x0 >= 0 && x1 > x0)
                if (auto xml = juce::parseXML (body.substring (x0, x1 + 18)))
                    juce::AudioProcessor::copyXmlToBinary (*xml, t.deviceState);
        }
        else if (c.id == "ClpA" && ! tracks.empty() && c.size >= 880)
        {
            AudioClipIn a;
            a.path = r.str (c.body + 8, 256);
            a.relPath = r.str (c.body + 268, 256);
            a.name = r.str (c.body + 600, 256);
            a.startBeat = r.f64 (c.body + 536) / ticksPerBeat;
            a.lengthSec = r.f64 (c.body + 544) / 1000.0;
            a.offsetSec = r.f64 (c.body + 552) / 1000.0;
            a.fileLenSec = r.f64 (c.body + 568) / 1000.0;
            if (a.path.isNotEmpty() && a.startBeat >= 0 && a.lengthSec > 0 && a.offsetSec >= 0 && a.lengthSec < 36000)
                tracks.back().audio.push_back (a);
        }
        else if (c.id == "ClhM" && ! tracks.empty() && c.size >= 32)
        {
            MidiClipIn m;
            m.startBeat = r.f64 (c.body + 8) / ticksPerBeat;
            m.lengthBeats = r.f64 (c.body + 16) / ticksPerBeat;
            m.loopBeats = r.f64 (c.body + 24) / ticksPerBeat;
            if (m.startBeat >= 0 && m.lengthBeats > 0 && m.lengthBeats < 100000)
            {
                tracks.back().midiClips.push_back (m);
                openMidiClip = &tracks.back().midiClips.back();
            }
            else openMidiClip = nullptr;
        }
        else if (c.id == "CleM" && openMidiClip != nullptr)
        {
            openMidiClip->notes = notesFromEvents (r, c);
            openMidiClip = nullptr;
        }
        else if (c.id == "TEnv" && c.size >= 96)
        {
            // tempo is stored normalised: 0..1 maps to 40..400 BPM; the last envelope is the tempo track
            const double v = r.f64 (c.body + 88);
            const double candidate = 40.0 + 360.0 * v;
            if (candidate >= 20.0 && candidate <= 400.0) bpm = candidate;
        }
    }

    if (bpm <= 0) bpm = 120.0;
    bpm = std::round (bpm * 1000.0) / 1000.0;
    result.bpm = bpm;

    // ---- find the audio files ----
    const auto projectDir = projectFile.getParentDirectory();
    FileFinder finder;
    finder.scan (projectDir);
    for (auto& f : extraSearchFolders) finder.scan (f);

    // ---- build the RENASOUND project ----
    auto root = std::make_unique<juce::XmlElement> ("RENASOUND_PROJECT");
    root->setAttribute ("version", 1);
    root->setAttribute ("bpm", bpm);
    root->setAttribute ("beatsPerBar", 4);
    root->setAttribute ("masterVolume", 0.9);
    root->setAttribute ("importedFrom", "Mixcraft");

    int nextId = 1;
    std::set<juce::String> missing;
    static const juce::uint32 colours[] = { 0xffff6b4a, 0xff3ec7a5, 0xff6c8cff, 0xffffc247, 0xffd16bff, 0xff4ac1ff, 0xffff6fa8, 0xff9bd65a };
    fxmatch::Tally fxTally;

    for (auto& t : tracks)
    {
        if (t.audio.empty() && t.midiClips.empty()) continue;   // Mixcraft keeps lots of empty tracks around

        auto* te = root->createNewChildElement ("TRACK");
        te->setAttribute ("id", nextId++);
        te->setAttribute ("type", t.midi ? "instrument" : "audio");
        auto name = t.name;
        if (name.isEmpty() || name == "Audio Track")
            name = ! t.audio.empty() ? t.audio.front().name : (t.instrument.isNotEmpty() ? t.instrument : juce::String ("Track"));
        te->setAttribute ("name", name.isNotEmpty() ? name : juce::String ("Track"));
        te->setAttribute ("colour", juce::Colour (colours[(size_t) result.numTracks % std::size (colours)]).toString());
        te->setAttribute ("volume", juce::jlimit (0.0, 1.5, t.volume));
        te->setAttribute ("pan", t.pan);
        te->setAttribute ("mute", t.mute);
        if (t.midi)
        {
            // the closest sound: the same plugin if installed, else from the preset / category / instrument names, else the notes
            soundmatch::Hints h;
            h.trackName = t.name; h.preset = t.instrument; h.category = t.category; h.device = t.device; h.icon = t.icon;
            h.pluginState = t.deviceState;
            for (auto& m : t.midiClips)
                for (auto& n : m.notes) h.notes.push_back ({ n.pitch, m.startBeat + n.start, n.length, n.velocity });
            const auto choice = soundmatch::match (h);
            soundmatch::applyToTrackXml (choice, *te);
            result.notes.add ("\"" + name + "\": " + soundmatch::describe (h, choice));
            ++result.numMatchedSounds;
        }
        ++result.numTracks;

        // the track's effects: the same plugins if installed, else RENASOUND's effect for the job
        for (auto* chain : { &t.instrumentFx, &t.fx })
            for (auto& f : *chain)
            {
                fxmatch::Wanted w; w.name = f.name; w.settings = f.settings; w.pluginState = f.state;
                const auto choice = fxmatch::match (w);
                fxmatch::addToXml (choice, *te);
                fxTally.add (w, choice);
            }

        if (! t.midi)
        {
            // crossfade clips that overlap, as Mixcraft does
            auto clips = t.audio;
            std::sort (clips.begin(), clips.end(), [] (auto& a, auto& b) { return a.startBeat < b.startBeat; });
            std::vector<double> fadeIn (clips.size(), 0.0), fadeOut (clips.size(), 0.0);
            for (size_t i = 0; i + 1 < clips.size(); ++i)
            {
                const double endSec = clips[i].startBeat * 60.0 / bpm + clips[i].lengthSec;
                const double nextStartSec = clips[i + 1].startBeat * 60.0 / bpm;
                const double overlap = endSec - nextStartSec;
                if (overlap > 0.005 && overlap < juce::jmin (clips[i].lengthSec, clips[i + 1].lengthSec) * 0.9)
                {
                    fadeOut[i] = overlap;
                    fadeIn[i + 1] = overlap;
                }
            }

            for (size_t i = 0; i < clips.size(); ++i)
            {
                auto& a = clips[i];
                const auto file = finder.find (a.path, a.relPath, projectDir);
                if (! file.existsAsFile())
                {
                    const auto fileName = a.path.fromLastOccurrenceOf ("\\", false, false).fromLastOccurrenceOf ("/", false, false);
                    missing.insert (fileName);
                    MissingUse u;
                    u.trackId = te->getIntAttribute ("id");
                    u.startBeat = a.startBeat; u.offsetSec = a.offsetSec; u.lengthSec = a.lengthSec;
                    u.clipName = a.name; u.trackName = name;
                    auto it = std::find_if (result.missingSounds.begin(), result.missingSounds.end(), [&] (auto& m) { return m.fileName == fileName; });
                    if (it == result.missingSounds.end()) { result.missingSounds.push_back ({ fileName, {} }); it = result.missingSounds.end() - 1; }
                    it->uses.push_back (u);
                    continue;
                }
                auto* ce = te->createNewChildElement ("CLIP");
                ce->setAttribute ("id", nextId++);
                ce->setAttribute ("name", a.name.isNotEmpty() ? a.name : file.getFileNameWithoutExtension());
                ce->setAttribute ("start", a.startBeat);
                ce->setAttribute ("file", file.getFullPathName());
                ce->setAttribute ("offset", a.offsetSec);
                ce->setAttribute ("length", a.lengthSec);
                if (fadeIn[i] > 0)  ce->setAttribute ("fadeIn", fadeIn[i]);
                if (fadeOut[i] > 0) ce->setAttribute ("fadeOut", fadeOut[i]);
                ++result.numAudioClips;
            }
        }
        else
        {
            for (auto& m : t.midiClips)
            {
                auto* ce = te->createNewChildElement ("CLIP");
                ce->setAttribute ("id", nextId++);
                ce->setAttribute ("name", name);
                ce->setAttribute ("start", m.startBeat);
                ce->setAttribute ("lengthBeats", m.lengthBeats);

                // a clip longer than its loop repeats the loop
                const double loop = (m.loopBeats > 0.01 && m.loopBeats < m.lengthBeats - 0.01) ? m.loopBeats : 1.0e9;
                for (double base = 0; base < m.lengthBeats; base += loop)
                {
                    for (auto& n : m.notes)
                    {
                        const double s = base + n.start;
                        if (n.start >= juce::jmin (loop, m.lengthBeats) || s >= m.lengthBeats) continue;
                        auto* ne = ce->createNewChildElement ("NOTE");
                        ne->setAttribute ("p", n.pitch);
                        ne->setAttribute ("s", s);
                        ne->setAttribute ("l", juce::jmin (n.length, m.lengthBeats - s));
                        ne->setAttribute ("v", n.velocity);
                        ++result.numNotes;
                    }
                    if (loop >= 1.0e8) break;
                }
                ++result.numMidiClips;
            }
        }
    }

    // the master's effects
    if (! masterFx.empty())
    {
        auto* me = root->createNewChildElement ("MASTERFX");
        for (auto& f : masterFx)
        {
            fxmatch::Wanted w; w.name = f.name; w.settings = f.settings; w.pluginState = f.state;
            const auto choice = fxmatch::match (w);
            fxmatch::addToXml (choice, *me);
            fxTally.add (w, choice);
        }
    }
    result.notes.addArray (fxTally.reportLines());

    for (auto& m : missing) result.missingFiles.add (m);
    result.project = std::move (root);
    result.ok = true;
    result.summary = juce::String (result.numTracks) + " tracks, " + juce::String (result.numAudioClips) + " audio clips, "
                   + juce::String (result.numMidiClips) + " MIDI clips at " + (std::abs (bpm - std::round (bpm)) < 0.001 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 2)) + " BPM";
    return result;
}

juce::String mixcraftCounterpart (const juce::String& name)
{
    soundmatch::Hints h;
    h.device = name;
    const auto c = soundmatch::match (h);
    if (c.because == "a default") return {};   // nothing recognised
    for (auto* t : { "organ", "epiano", "acid", "drums" })
        if (c.type == juce::String ("builtin:") + t) return t;
    return {};
}

} // namespace rs
