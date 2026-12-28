#pragma once
#include <JuceHeader.h>
#include "LcsTheory.h"
#include "../Model.h"
#include "../AudioEngine.h"
#include "../Sugar/SugarAnalysis.h"

// =============================================================================
//  limón con sal. — listening to the session ("limon.session/1")
//
//  Before playing a note, the session musician learns the song:
//    harmony     the key, and the chords bar by bar, from what actually sounds:
//                MIDI notes exactly, audio by its pitch content (chroma), the
//                bass line weighting the root; chord symbols typed in the score win
//    rhythm      the groove: where the kick, snare and hats land in the bar, how
//                strongly, and how much swing, from drum audio or drum MIDI
//    parts       who plays what (Sugar's identification), and what's missing
//    MIDI        each MIDI part's register, density, polyphony, dynamics, timing
//    structure   4-bar phrases compared by harmony and instrumentation, grouped
//                into sections (intro / verse / chorus / bridge / outro guesses)
//    the vocal   when the lead vocal sings, so other lines can answer it
//  One offline render of a private copy of the project (shared with Sugar's
//  analysis), never the project itself.
// =============================================================================
namespace rs::lcs
{

struct ChordSpan { double beat = 0, length = 0; Chord chord; float confidence = 0; bool typed = false; };

struct Section
{
    double startBeat = 0, endBeat = 0;
    juce::String label;     // A, B, C ... (same letter = same music)
    juce::String name;      // intro, verse, chorus, bridge, outro, part (a guess)
    float energy = 0;       // 0..1 within the song
};

struct Groove
{
    int stepsPerBar = 16;
    std::vector<float> all, kick, snare, hat;   // 0..1 per sixteenth of the bar
    float swing8 = 0.5f, swing16 = 0.5f;        // where the off-beat lands (0.5 straight, 0.667 triplet)
    float onsetsPerBeat = 0;
    float confidence = 0;
    juce::String source;                        // "drum audio", "drum MIDI", "all parts", "none"
};

struct TrackMusic
{
    int id = 0;
    juce::String name, instrument;
    sugar::Role role = sugar::Role::Unknown;
    bool isMidi = false, isDrums = false, pitched = false, mute = false, isSubmix = false;
    // MIDI parts
    int notes = 0, lowPitch = 0, highPitch = 0, medianPitch = 0;
    float notesPerBeat = 0, polyphony = 0, velocityMean = 0, velocitySd = 0, timingMs = 0, legato = 0;
    std::vector<float> stepHistogram;           // where its notes start in the bar (0..1)
    // all parts
    double firstBeat = 0, lastBeat = 0;
    std::vector<float> activity;                // per beat, 0..1 of the part's own loudest
};

struct Session
{
    juce::String project, fingerprint;
    double bpm = 120, lengthBeats = 0, sampleRate = 44100;
    int beatsPerBar = 4;
    Key key; float keyConfidence = 0;
    std::vector<ChordSpan> chords;
    Groove groove;
    std::vector<Section> sections;
    std::vector<TrackMusic> tracks;
    int leadVocalId = 0;
    std::vector<float> vocalBusy;               // per beat: 0..1 how much the lead vocal sings
    juce::String genre, genreName; juce::StringArray genreReasons;
    juce::StringArray missing;                  // "bass", "harmony", "melody", "drums"
    juce::StringArray warnings;
    // internal (not in the JSON)
    std::vector<std::array<float, 12>> beatChroma;
    std::shared_ptr<struct RawListening> raw;  // what the render heard, per track (so roles can be corrected without listening again)
    sugar::SessionAnalysis sugar;               // Sugar's view of the same session

    Chord chordAt (double beat) const;
    const ChordSpan* spanAt (double beat) const;
    const Section* sectionAt (double beat) const;
    const TrackMusic* find (int id) const { for (auto& t : tracks) if (t.id == id) return &t; return nullptr; }
    float vocalAt (double beat) const { const int b = (int) std::floor (beat); return b >= 0 && b < (int) vocalBusy.size() ? vocalBusy[(size_t) b] : 0.0f; }
    double barLength() const { return beatsPerBar; }

    juce::var toVar() const;
    juce::String toJson() const { return juce::JSON::toString (toVar(), false); }
};

// Listens to `project` (a sandbox copy). progress: 0..1 and the stage ("ANALYSING SESSION", "FINDING THE GROOVE").
bool analyseSession (AudioEngine&, Project&, Session&, const std::function<bool (double, const juce::String&)>& progress, juce::String& error);

// Works out harmony, groove and structure again from what's stored (after the person corrects a role:
// sugar.tracks[].role is the source of truth)
void understand (Session&);

// Reads "limon.session/1" back (for providers and tests). The internal parts stay empty.
bool sessionFromVar (const juce::var&, Session&, juce::String& error);

}
