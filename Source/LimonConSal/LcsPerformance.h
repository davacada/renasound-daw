#pragma once
#include <JuceHeader.h>
#include "LcsTheory.h"
#include "../Model.h"
#include "../AudioEngine.h"

// =============================================================================
//  limón con sal. — what's asked ("limon.request/1") and what's played
//  ("limon.performance/1"), how it's checked, and how it lands in the project
//
//  A performance is one or more parts: MIDI notes for an instrument over a stretch
//  of the song. Applying one adds new instrument tracks (the person's tracks are
//  never edited; a part that re-plays an existing one can mute the original) as one
//  undo step. Everything it adds is ordinary MIDI, editable like any other.
// =============================================================================
namespace rs::lcs
{

enum class Mode { Compose, Interpret, Humanise, Variations, Arrange };
const char* modeId (Mode);
Mode modeFromId (const juce::String&);

struct Note { int pitch = 60; double start = 0, length = 1; float velocity = 0.8f; juce::String lyric; };

struct Request
{
    Mode mode = Mode::Compose;
    juce::String instrument = "auto";   // "auto", a built-in instrument id ("epiano", "drums", ...) or "copy" (the source track's)
    juce::String part = "auto";         // auto, bass, chords, pad, arp, melody, counter, drums
    int sourceTrackId = 0;              // Humanise, Variations (and Interpret / Arrange, to follow a part)
    std::vector<Note> sourceNotes;      // that track's notes in the region, song beats (filled in by RENASOUND)
    juce::String sourceInstrument;      // its instrument id
    double startBeat = 0, endBeat = 0;  // the region
    float expression = 0.5f, complexity = 0.5f, humanFeel = 0.5f;
    float density = 0.5f;          // how many notes (Complexity is how elaborate they are: harmony, rhythm, development)
    bool improvise = false;        // through-composed: no phrase is reused, ideas keep developing
    juce::String direction, lyrics, emotion = "auto";
    int variations = 3;
    juce::int64 seed = 1;
    // from a composition plan (limon.plan/1): an intensity curve (bar from the region's start -> 0..1) and
    // structured intent items added to what the direction says
    std::vector<std::pair<double, float>> intensity;
    juce::var intent;
    bool replaceSource = true;          // Humanise / Variations: mute the original when the new part is added

    juce::var toVar() const;
    static Request fromVar (const juce::var&, juce::StringArray& problems);
};

struct Part
{
    juce::String name, role, instrument, preset;   // instrument: built-in id, or "copy"
    int sourceTrackId = 0;
    bool replacesSource = false;
    double startBeat = 0, endBeat = 0;
    int alternative = -1;              // Variations: which alternative this is (-1: always part of the performance)
    juce::String why;
    std::vector<Note> notes;           // song beats
    juce::var evaluation;              // what listening back found (LcsEvaluate.cpp), when it has been checked
};

struct Performance
{
    juce::String provider, summary, basedOn;
    Mode mode = Mode::Compose;
    juce::StringArray notes;           // what the musician wants the person to know
    std::vector<Part> parts;
    int numAlternatives() const { int n = 0; for (auto& p : parts) n = juce::jmax (n, p.alternative + 1); return n; }
    bool empty() const { return parts.empty(); }
    int noteCount() const { int n = 0; for (auto& p : parts) n += (int) p.notes.size(); return n; }

    juce::var toVar() const;
    juce::String toJson() const { return juce::JSON::toString (toVar(), false); }
    static Performance fromVar (const juce::var&, juce::StringArray& problems);
    static Performance fromJson (const juce::String&, juce::StringArray& problems);
};

// Instruments a part may be written for (and what they're good at)
struct InstrumentInfo { juce::String id, name; int low, high; juce::StringArray goodFor; };
const std::vector<InstrumentInfo>& instruments();
const InstrumentInfo* findInstrument (const juce::String& id);
// "piano" and "marimba" are RENASOUND's recorded instruments: their SFZ (empty for every other id)
juce::File recordedInstrumentFile (const juce::String& id);

// ---- validation ----
struct Validation { Performance accepted; juce::StringArray rejected; };
// against the project as it is: its fingerprint, the source tracks, instruments, presets, ranges
// `projectFingerprint`: the project's fingerprint when it's already known (a sandbox copy checks against the real song's)
Validation validate (const Performance&, Project&, const juce::String& projectFingerprint = {});

// ---- applying ----
class Applier
{
public:
    // `alternative`: which Variations alternative (-1 = all parts, for performances without alternatives)
    bool apply (const Performance&, int alternative, Project&, AudioEngine&, juce::String& error);
    bool hasResult() const { return applied; }
    bool canUndo (const Project&) const;
    bool undo (Project&);
    void showB (bool b, Project&);     // A: the song without the new parts (originals as they were), B: with them
    bool isShowingB() const { return showingB; }
    void forget() { applied = false; showingB = true; created.clear(); muted.clear(); }
    const std::vector<int>& createdTracks() const { return created; }
private:
    bool applied = false, showingB = true;
    juce::uint64 serialAfter = 0;
    std::vector<int> created;
    std::vector<std::pair<int, bool>> muted;   // source tracks this muted, and how they were
};

// Puts a performance into a project directly (used for the sandbox preview, no undo step)
bool addToProject (const Performance&, int alternative, Project&, AudioEngine&, juce::String& error, std::vector<int>* createdIds = nullptr,
                   std::vector<std::pair<int, bool>>* mutedSources = nullptr);

}
