#pragma once
#include <JuceHeader.h>
#include "DspHelpers.h"
#include <map>
#include "Synth.h"
#include "Effects.h"

// =============================================================================
//  Project data model.
//  All edits from the UI happen under Project::lock; the audio thread only
//  try-locks it, so a long edit can never stall audio for long.
//  Positions on the timeline are in beats; audio material is in seconds.
// =============================================================================

namespace rs
{

struct AudioData
{
    juce::AudioBuffer<float> buffer;    // always 2 channels
    double sampleRate = 44100.0;
    juce::File file;
    std::vector<float> peaks;           // min/max pairs for drawing, 1 pair per 256 samples
    static constexpr int peakBlock = 256;

    double getLengthSeconds() const { return buffer.getNumSamples() / sampleRate; }
};

using AudioDataPtr = std::shared_ptr<const AudioData>;

// Loads files once and shares the buffers between clips, undo states and previews.
class AudioCache
{
public:
    AudioCache();
    AudioDataPtr load (const juce::File&);
    // a file has moved: the loaded audio keeps playing, under its new name
    void relocate (const juce::File& from, const juce::File& to);
    // whether something besides the cache holds the loaded audio of a file (a clip, the clipboard, a preview)
    bool isHeld (const juce::File&) const;
    juce::AudioFormatManager formats;

private:
    std::map<juce::String, AudioDataPtr> cache;
    juce::CriticalSection cacheLock;
};

struct MidiNote
{
    int pitch = 60;
    double start = 0;       // beats, relative to clip start
    double length = 1;      // beats
    float velocity = 0.8f;
    juce::String lyric;     // a sung syllable under this note in the score ("love", "hap-" ...)
};

// A sung / played note found in an audio clip, and how the user changed it.
// Positions are in samples of the clip's source file.
struct PitchNote
{
    juce::int64 start = 0, end = 0;
    float detected = 60.0f;    // the note's centre pitch as sung (MIDI note number, fractional)
    float shift = 0.0f;        // semitones the user moved it
    float drift = 0.0f;        // 0..1: how much wobble around the centre is flattened
    float level = 0.5f;        // loudness 0..1, for drawing
};

struct PitchEdit
{
    bool active = false;       // notes have been detected for this clip
    bool bypass = false;       // A/B: play the original
    int key = 0;               // 0 = C ... 11 = B
    int scale = 0;             // 0 major, 1 minor, 2 chromatic
    std::vector<PitchNote> notes;

    bool hasChanges() const
    {
        for (auto& n : notes) if (std::abs (n.shift) > 0.001f || n.drift > 0.001f) return true;
        return false;
    }
    juce::int64 hash() const
    {
        juce::uint64 h = 1469598103934665603ULL;   // (unsigned: wraps around by design)
        auto mix = [&h] (juce::int64 v) { h = (h ^ (juce::uint64) v) * 1099511628211ULL; };
        for (auto& n : notes)
        {
            mix (n.start); mix (n.end);
            mix ((juce::int64) std::lround (n.shift * 1000.0f));
            mix ((juce::int64) std::lround (n.drift * 1000.0f));
        }
        return (juce::int64) h;
    }
};

// -----------------------------------------------------------------------------
// Tempo: the song's first tempo (Project::bpm) and the changes after it, each from a beat on.
// The timeline counts in beats, so MIDI, the grid and markers don't move when the tempo changes;
// audio keeps its real speed, so an audio clip covers more or fewer beats.
struct TempoChange
{
    double beat = 0;   // > 0
    double bpm = 120;
};

struct TempoMap
{
    double bpm = 120;                                  // from beat 0
    const std::vector<TempoChange>* changes = nullptr; // sorted by beat, all after 0

    double bpmAt (double beat) const
    {
        double b = bpm;
        if (changes != nullptr)
            for (auto& c : *changes) { if (c.beat > beat) break; b = c.bpm; }
        return b;
    }
    double secondsAt (double beat) const   // seconds from the start of the song to a beat
    {
        double sec = 0, from = 0, b = bpm;
        if (changes != nullptr)
            for (auto& c : *changes)
            {
                if (c.beat >= beat) break;
                sec += (c.beat - from) * 60.0 / b;
                from = c.beat; b = c.bpm;
            }
        return sec + (beat - from) * 60.0 / b;
    }
    double beatAt (double seconds) const   // the beat a time in the song falls on
    {
        double sec = 0, from = 0, b = bpm;
        if (changes != nullptr)
            for (auto& c : *changes)
            {
                const double secAtChange = sec + (c.beat - from) * 60.0 / b;
                if (secAtChange > seconds) break;
                sec = secAtChange; from = c.beat; b = c.bpm;
            }
        return from + (seconds - sec) * b / 60.0;
    }
    bool constant() const { return changes == nullptr || changes->empty(); }
};

// A named place in the song (verse, chorus...), shown above the timeline
struct Marker
{
    int id = 0;
    double beat = 0;
    juce::String name;
    juce::Colour colour;
};

// A send: part of a track's sound goes to a return track (reverb, delay...) as well as on to its fader
struct Send
{
    int returnId = 0;
    float level = 0.5f;     // linear gain, 0..1.5
    bool preFader = false;  // before the track's volume and pan (a monitor mix) or after (follows the fader)
};

struct Clip
{
    enum class Type { Audio, Midi };

    Type type = Type::Audio;
    int id = 0;
    juce::String name;
    double startBeat = 0;
    bool locked = false;        // can't be moved, trimmed or deleted until unlocked
    bool muted = false;         // silent in the song (its own play button still plays it)
    int lane = 0;               // which of the track's lanes it sits in (all lanes play, unless a lane is muted)

    // Audio clips
    AudioDataPtr audio;
    double offsetSeconds = 0;   // trimmed from the start of the file
    double lengthSeconds = 0;
    double fadeInSeconds = 0, fadeOutSeconds = 0;   // e.g. crossfades between overlapping clips
    float gainDb = 0;           // the clip's own level (the Editor's Clip box), before the track's effects

    // Pitch editing (audio clips)
    PitchEdit pitch;
    AudioDataPtr pitchRendered;            // the corrected audio, made in the background
    juce::int64 pitchRenderedHash = 0;     // which edits pitchRendered was made from

    // What playback should use: the corrected audio when there are edits, else the original
    const AudioData* getPlaybackAudio() const
    {
        if (pitch.active && ! pitch.bypass && pitch.hasChanges() && pitchRendered != nullptr)
            return pitchRendered.get();
        return audio.get();
    }

    // MIDI clips (notes outside 0..lengthBeats are kept but not played, so trimming isn't destructive)
    double lengthBeats = 4;
    std::vector<MidiNote> notes;

    // audio keeps its real length in seconds, so how many beats it covers depends on the tempo where it is
    double getLengthBeats (const TempoMap& t) const
    {
        if (type != Type::Audio) return lengthBeats;
        if (t.constant()) return lengthSeconds * t.bpm / 60.0;
        return t.beatAt (t.secondsAt (startBeat) + lengthSeconds) - startBeat;
    }
    double getEndBeat (const TempoMap& t) const { return startBeat + getLengthBeats (t); }
};

using ClipPtr = std::shared_ptr<Clip>;

// One slot in an effect chain (or a track's plugin instrument): a built-in
// effect or a third-party VST3 / AU plugin.
struct FxSlot
{
    FxSlot();
    int uid = 0;                                     // stable id, so automation can find this slot
    juce::String type;                               // "builtin:<id>" or "plugin"
    juce::PluginDescription plugin;                  // for plugins
    std::unique_ptr<juce::AudioProcessor> processor; // nullptr if the plugin is missing on this computer
    std::atomic<bool> bypassed { false };
    juce::MemoryBlock missingState;                  // kept so a missing plugin's settings aren't lost

    juce::String getName() const
    {
        if (type == "plugin") return (processor == nullptr ? "Missing: " : "") + plugin.name;
        return processor != nullptr ? processor->getName() : type;
    }
    juce::String identity() const { return type == "plugin" ? "plugin:" + plugin.createIdentifierString() : type; }
};

using FxPtr = std::shared_ptr<FxSlot>;

// ---------------------------------------------------------------------------
//  Automation: a lane of points (beat, value 0..1) that drives one parameter.
// ---------------------------------------------------------------------------
struct AutomationPoint
{
    double beat = 0;
    float value = 0.5f;
    // the shape of the line from this point to the next: curve -1..1 bends it (0 = straight),
    // step holds this value until the next point, then jumps
    float curve = 0.0f;
    bool step = false;

    // how far along a segment the value is, 0..1, at 0..1 of the way through it
    static float shaped (float t, float curve)
    {
        if (std::abs (curve) < 1.0e-3f) return t;
        const float k = curve * 6.0f;
        return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
    }
};

struct AutomationLane
{
    enum class Kind { Volume, Pan, Effect, Instrument, Channel };
    // Channel: the track's own filters and pitch (paramIndex)
    enum ChannelParam { LowPassCutoff = 0, LowPassResonance, HighPassCutoff, HighPassResonance, Pitch, numChannelParams };
    static const char* channelId (int i)   { static const char* ids[] { "lpcut", "lpres", "hpcut", "hpres", "pitch" }; return ids[juce::jlimit (0, 4, i)]; }
    static const char* channelName (int i) { static const char* n[] { "Low-pass cutoff", "Low-pass resonance", "High-pass cutoff", "High-pass resonance", "Pitch" }; return n[juce::jlimit (0, 4, i)]; }
    // where a channel lane sits when it's doing nothing (filters open, pitch unchanged)
    static float channelDefault (int i)    { return i == LowPassCutoff ? 1.0f : i == Pitch ? 0.5f : 0.0f; }
    static float valueToHz (float v)       { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, v)); }
    static float valueToSemitones (float v) { return (v - 0.5f) * 24.0f; }

    Kind kind = Kind::Volume;
    int fxUid = 0;            // Effect: which slot
    int paramIndex = 0;       // Effect / Instrument: which parameter
    bool visible = true;
    std::vector<AutomationPoint> points;   // kept sorted by beat

    juce::String getId() const;            // "volume", "pan", "fx:<uid>:<param>", "inst:<param>"
    static AutomationLane fromId (const juce::String&);
    bool sameTarget (const AutomationLane& o) const { return kind == o.kind && fxUid == o.fxUid && paramIndex == o.paramIndex; }

    float valueAt (double beat) const
    {
        if (points.empty()) return -1.0f;
        if (beat <= points.front().beat) return points.front().value;
        if (beat >= points.back().beat) return points.back().value;
        auto it = std::upper_bound (points.begin(), points.end(), beat, [] (double b, const AutomationPoint& p) { return b < p.beat; });
        const auto& b = *it;
        const auto& a = *(it - 1);
        if (a.step) return a.value;
        const double t = (beat - a.beat) / juce::jmax (1.0e-9, b.beat - a.beat);
        return a.value + (b.value - a.value) * AutomationPoint::shaped ((float) t, a.curve);
    }

    // ---- editing parts of a lane (the caller holds the project lock) ----
    void sortPoints() { std::stable_sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.beat < b.beat; }); }
    // the shape between two beats, relative to `from` (with points at both ends, so it starts and ends where it did)
    std::vector<AutomationPoint> copyRange (double from, double to) const;
    // takes the points between two beats out; the lane outside keeps its values (a straight line joins them)
    void clearRange (double from, double to);
    // puts a shape (beats relative to `at`) over at..at+length, replacing what was there; outside keeps its values
    void pasteRange (double at, const std::vector<AutomationPoint>& shape, double length);
    // removes points that a straight line through their neighbours already gives (within `tolerance`)
    void thin (float tolerance = 0.006f);

    // value <-> the parameter's own units
    static float volumeToValue (float gain) { return std::sqrt (juce::jlimit (0.0f, 1.5f, gain) / 1.5f); }
    static float valueToVolume (float v)    { return 1.5f * v * v; }
    static float panToValue (float pan)     { return (pan + 1.0f) * 0.5f; }
    static float valueToPan (float v)       { return v * 2.0f - 1.0f; }
};

struct Track
{
    enum class Type { Audio, Instrument };

    Track();

    Type type = Type::Audio;
    int id = 0;
    juce::String name;
    juce::Colour colour;
    float volume = 0.8f;    // linear gain, 0..1.5
    float pan = 0.0f;       // -1..1
    bool mute = false, solo = false, armed = false;
    bool autoName = false;   // the name follows the chosen instrument until the user renames the track
    std::vector<ClipPtr> clips;

    // Lanes: a track can stack its clips in several rows (layers, alternative takes). All of them play
    // together; a muted lane is silent.
    int numLanes = 1;
    // how tall each of its clip lanes is in the timeline (drag the bottom of the track to change it)
    static constexpr int defaultHeight = 78, minHeight = 40, maxHeight = 320;
    int height = defaultHeight;
    std::atomic<juce::uint32> mutedLanes { 0 };   // bit n = lane n muted
    bool laneMuted (int lane) const { return lane > 0 && lane < 32 && (mutedLanes.load() >> lane & 1u) != 0; }

    // Where the track records from.
    //   Audio tracks: a hardware input (first channel, 0-based; -1 = none), mono or a stereo pair.
    //   Instrument tracks: "" = follows the selection (on-screen / computer keyboard and every MIDI
    //   device that isn't given to another track), "none", or a MIDI device's name.
    int audioInput = 0;
    bool audioInputStereo = true;
    juce::String midiInput;
    std::atomic<int> midiInputIndex { -1 };   // resolved by the engine: -1 follows selection, -2 none, >= 0 device

    // Instrument tracks: the built-in synth, or a plugin instrument if `instrument` is set
    std::unique_ptr<RenaSynth> synth;
    FxPtr instrument;
    std::atomic<bool> pendingNotesOff { false };
    double midiCursor = -1.0;   // audio thread: where the last block of this track's MIDI ended (-1 = not playing)

    // Insert effects, processed in order before the fader
    std::vector<FxPtr> fx;

    // The master track (Project::master) isn't in the track list; its effects are the master bus's
    bool isMaster = false;

    // Submixes: a submix track has no clips of its own; the tracks sent to it (submixId) are mixed together
    // into its bus, then go through its effects, volume and pan to the master, as a group.
    bool isSubmix = false;
    int submixId = 0;                    // the submix this track plays into (0 = straight to the master)
    // Returns: a return track is a kind of submix (no clips, a bus, effects, fader) that tracks don't play into
    // but send part of their sound to (Send), usually for a shared reverb or delay. It plays to the master.
    bool isReturn = false;
    std::vector<Send> sends;             // (any track but a return)
    bool isGroup() const { return isSubmix && ! isReturn; }
    juce::AudioBuffer<float> bus;        // (audio thread) what its tracks sent it this block
    std::vector<FxPtr>* externalFx = nullptr;
    const std::vector<FxPtr>& effects() const { return externalFx != nullptr ? *externalFx : fx; }

    // Automation lanes shown under the track
    std::vector<AutomationLane> automation;
    std::atomic<float> autoVolume { -1.0f }, autoPan { -2.0f };   // what automation is doing right now (for the UI)
    FxSlot* findFx (int uid) const { for (auto& f : effects()) if (f->uid == uid) return f.get(); return nullptr; }
    juce::AudioProcessorParameter* getAutomationParameter (const AutomationLane&) const;

    // Written by the audio thread, read by meters
    std::atomic<float> meterL { 0 }, meterR { 0 };

    // Per-track scratch, owned by the audio thread
    juce::AudioBuffer<float> scratch;

    // Audio tracks, live: hear the input through the track (its effects, volume and pan) while playing or
    // stopped, and/or a tuner listening to it. Not saved: a project never opens with the mics live.
    std::atomic<bool> monitor { false }, tunerOn { false };
    std::shared_ptr<juce::AudioProcessor> tuner;   // a RENASOUND Tuner, made when the tuner is first switched on
    juce::AudioBuffer<float> inScratch;            // (audio thread) this block's input

    // (audio thread) the track's own low-pass / high-pass filters and pitch shifter, for automation
    struct ChannelState
    {
        float lp[2][2] {}, hp[2][2] {};
        float lpHz = 20000, hpHz = 20;
        GrainShifter shifter;
        float shMix = 0, semis = 0;
    } chan;
    juce::MidiBuffer midiScratch;
    juce::AudioBuffer<float> sidechainOut;   // this track's audio, kept when another track listens to it
};

using TrackPtr = std::shared_ptr<Track>;

// Automation that goes with clips: when clips move, copy or go, the automation under them does too
namespace autoops
{
    struct Piece { juce::String laneId; std::vector<AutomationPoint> points; };   // beats relative to the clip's start
    // volume, pan and the channel's own filters and pitch exist on every track; effect and instrument lanes
    // belong to their track's own devices, so they only go along on the same track
    inline bool movesBetweenTracks (const juce::String& laneId) { return ! laneId.startsWith ("fx:") && ! laneId.startsWith ("inst:"); }
    std::vector<Piece> copy (const Track&, double from, double to);
    bool anyIn (const Track&, double from, double to);
    void clear (Track&, double from, double to);
    void paste (Track&, const std::vector<Piece>&, double at, double length, bool sameTrack);
}

// -----------------------------------------------------------------------------
class Project : public juce::ChangeBroadcaster
{
public:
    explicit Project (AudioCache&);

    juce::CriticalSection lock;

    double bpm = 120.0;                    // the tempo at the start of the song
    std::vector<TempoChange> tempoChanges;  // later tempos, sorted by beat (all > 0)
    TempoMap tempo() const { return { bpm, &tempoChanges }; }
    double bpmAt (double beat) const { return tempo().bpmAt (beat); }
    double secondsAt (double beat) const { return tempo().secondsAt (beat); }
    double beatAt (double seconds) const { return tempo().beatAt (seconds); }
    // a tempo from a beat on (a change at 0, or 0 itself, sets the first tempo); replaces one at the same beat
    void setTempoAt (double beat, double newBpm);
    void removeTempoChange (double beat);
    void moveTempoChange (double fromBeat, double toBeat);
    // the tempo that is in force at a beat, and where it starts (0 = the song's first tempo)
    double tempoStartAt (double beat) const;

    std::vector<Marker> markers;            // sorted by beat
    int addMarker (double beat, const juce::String& name = {});
    void removeMarker (int id);
    Marker* findMarker (int id);
    void sortMarkers();
    // the song's details and how it was last mixed down (the Mix down window)
    struct SongDetails
    {
        juce::String title, artist, album, writers, producers, coverPath;
        int format = 0, bitDepth = 24, oggKbps = 256;   // format: 0 WAV, 1 AIFF, 2 FLAC, 3 Ogg
        double sampleRate = 0;                           // 0 = the project's rate
        bool stems = false, stemsWithMix = true;
    } song;
    int countIn = 0;   // clicks before recording starts: 0 none, 1-4 clicks, 101 = 1 bar, 102 = 2 bars
    int countInBeats() const { return countIn > 100 ? (countIn - 100) * beatsPerBar : 0; }   // only whole bars (1 or 2)
    int beatsPerBar = 4;
    bool loopEnabled = false;
    double loopStart = 0, loopEnd = 16;   // beats
    std::map<double, juce::String> chordSymbols;   // chord symbols typed in the score, by song beat ("-" hides a found one)
    std::vector<TrackPtr> tracks;
    float masterVolume = 0.9f;
    std::vector<FxPtr> masterFx;
    std::atomic<float> masterMeterL { 0 }, masterMeterR { 0 };
    std::atomic<float> masterRmsL { 0 }, masterRmsR { 0 };   // the last block's loudness
    // the latest master output (mono), for the LED spectrum beside the clock: written by the audio thread
    static constexpr int scopeSize = 4096;
    std::array<float, scopeSize> scope {};
    std::atomic<int> scopePos { 0 };
    std::atomic<double> scopeRate { 48000.0 };

    // The master track: shown in the timeline with "+ Master", for master volume / effect automation
    TrackPtr master;
    bool showMaster = false;

    juce::File file;                      // where it was last saved
    bool dirty = false;

    // ---- editing helpers (all take the lock themselves) ----
    TrackPtr addTrack (Track::Type);
    void removeTrack (int trackId);
    // a copy of a track (instrument, effects, automation, clips, lanes) placed at insertIndex
    // (-1 = right after the original); returns the new track's id, or -1
    int duplicateTrack (int trackId, int insertIndex = -1);
    // a new submix (placed at insertIndex in the track list, -1 = at the end)
    TrackPtr addSubmix (const juce::String& name = {}, int insertIndex = -1);
    // send a track into a submix (0 = none); the track moves under the submix's other tracks
    void setSubmix (int trackId, int submixId);
    TrackPtr submixOf (const Track&) const;   // the submix it plays into, or nullptr
    // a new return track (with an effect when fxType isn't empty), placed at the end
    TrackPtr addReturn (const juce::String& name, const juce::String& fxType = {});
    // a track's send to a return: level < 0 removes it; adds one if there's none
    void setSend (int trackId, int returnId, float level, bool preFader);
    const Send* findSend (const Track&, int returnId) const;
    void moveTrack (int trackId, int newIndex);
    // a new track goes right under another (the selected one); nothing happens when there's none
    void placeTrackUnder (int trackId, int aboveTrackId);
    // audio files have moved (into the project's folder): clips, loaded audio and the undo history follow
    void relocateMedia (const std::vector<std::pair<juce::File, juce::File>>& moves);
    ClipPtr addAudioClip (int trackId, const juce::File&, double startBeat);
    ClipPtr addMidiClip (int trackId, double startBeat, double lengthBeats);
    void removeClip (int clipId);
    ClipPtr duplicateClip (int clipId);
    ClipPtr splitClip (int clipId, double atBeat);   // returns the right-hand part
    ClipPtr addClipCopy (int trackId, const Clip&, double startBeat);   // a copy with a new id (paste)
    int newId() { return nextId++; }

    // effects: trackId -1 means the master bus
    void addFx (int trackId, FxPtr, int index = -1);
    void removeFx (int trackId, const FxPtr&);
    void moveFx (int trackId, const FxPtr&, int newIndex);   // moves it to newIndex in its chain
    void setInstrument (int trackId, FxPtr pluginOrNull);
    std::vector<FxPtr>* getFxChain (int trackId);

    // Set by the engine: builds a slot (and its processor) from a type id / plugin description.
    std::function<FxPtr (const juce::String& type, const juce::PluginDescription*, juce::String& error)> createFx;

    TrackPtr findTrack (int trackId) const;
    // whether a track can be heard with the current mute and solo buttons (as the engine decides)
    bool isHeard (const Track&) const;
    ClipPtr findClip (int clipId, TrackPtr* ownerOut = nullptr) const;
    double getEndBeat() const;

    // ---- undo / redo: snapshot-based ----
    // Call before making a change. Saves the current state so it can be restored.
    void beginEdit();
    // every file path mentioned by the project and its undo / redo history (to tell which recordings are still used)
    juce::String allStatesText() const;
    void undo();
    void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    // goes up with every edit, undo and redo: lets a tool tell whether its own change is still the last one
    juce::uint64 editSerial = 0;
    bool canRedo() const { return ! redoStack.empty(); }

    // ---- files ----
    std::unique_ptr<juce::XmlElement> toXml() const;
    void fromXml (const juce::XmlElement&);
    bool save (const juce::File&);
    bool load (const juce::File&);
    void loadImported (const juce::XmlElement&);   // a project converted from another DAW: untitled, unsaved
    void clear();

    // Called when a structural change happened (tracks/clips) so views rebuild
    void changed() { dirty = true; sendChangeMessage(); }

    std::function<void (Track&)> onTrackCreated;   // engine uses this to prepare synths

    AudioCache& audioCache;

private:
    int nextId = 1;
    std::vector<juce::String> undoStack, redoStack;
    void restoreFrom (const juce::String& xmlText);
    static void fxToXml (const FxSlot&, juce::XmlElement& parent, const char* tag);
    FxPtr fxFromXml (const juce::XmlElement&, FxPtr reuse);
};

juce::Colour trackColourFor (int index);

} // namespace rs
