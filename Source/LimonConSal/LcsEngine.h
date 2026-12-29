#pragma once
#include "LcsSession.h"
#include "LcsPerformance.h"
#include "LcsIntent.h"

// =============================================================================
//  limón con sal. — the session musician's mind (shared by every mode)
//
//    LcsDirection.cpp   reading creative direction, emotions, and lyrics (syllables, stress)
//    LcsCompose.cpp     playing parts: bass, chords, pad, arpeggio, melody, counter-line, drums
//    LcsTransform.cpp   humanising and varying a part that exists
//    LcsPerform.cpp     the modes: Compose, Interpret, Humanise, Variations, Arrange; the provider
//
//  Every mode works from the same understanding of the song (Session) and the same
//  musical rules: notes that fit the chord sounding at that moment, rhythms that sit
//  in the song's groove, ranges an instrument really has, phrases that breathe.
// =============================================================================
namespace rs::lcs
{

// ---- what the words say ----
struct Emotion { float valence = 0, arousal = 0; juce::String name; };   // -1..1 each
Emotion emotionByName (const juce::String&);

struct Direction
{
    Intent intent;                          // the structured reading everything below comes from
    float density = 0, registerShift = 0, articulation = 0, dynamics = 0, brightness = 0, syncopation = 0, build = 0, tension = 0;
    float complexity = 0, expression = 0;
    bool improvise = false;
    int swing = 0;                         // -1 straight, 0 the song's, 1 swung
    bool answerVocal = false;
    juce::String style, part, instrument;  // when the words name them
    std::vector<std::pair<float, Emotion>> arc;   // emotion along the region (0..1), when the words describe one
    juce::StringArray heard;
    Emotion at (float pos, const Emotion& fallback) const;
};
Direction readDirection (const juce::String& text, const Intent* extra = nullptr);   // extra: items from a plan

struct Syllable { juce::String text; bool stressed = false, wordStart = false, wordEnd = false, lineEnd = false, stanzaEnd = false; int line = 0, stanza = 0; };
std::vector<Syllable> syllabify (const juce::String& lyrics, bool* spanish = nullptr);
juce::StringArray lyricLines (const juce::String& lyrics);      // non-empty lines, in order
Emotion emotionOfText (const juce::String& text, bool* found = nullptr);

// ---- style: how a genre's parts usually move ----
struct Style
{
    juce::String id, name;
    std::array<float, 16> bass {}, comp {};   // where bass and chords like to land in a 4/4 bar (sixteenths)
    float compLength = 0.8f;                   // chord notes: fraction of the gap to the next hit
    float bassLength = 0.85f;
    float melodyDensity = 0.5f;                // notes per beat-ish, before Complexity
    float syncopation = 0.3f;
    float swing = 0.5f;
    bool walking = false;                      // jazz bass
    juce::String bassInst, chordsInst, padInst, melodyInst, counterInst, arpInst;
};
const Style& styleFor (const juce::String& genreId);

// ---- one piece of work ----
struct Ctx
{
    const Session& s;
    const Request& r;
    Direction dir;
    const Style* style = nullptr;
    Rng rng { 1 };
    double start = 0, end = 0;               // region (beats)
    Emotion base;                            // the request's emotion (or a neutral one)
    // the knobs, already moved by the direction
    float expression = 0.5f, complexity = 0.5f, humanFeel = 0.5f;
    float density = 0.5f;                    // how many notes (independent of complexity)
    bool improvise = false;                  // through-composed: phrases develop, never come back verbatim
    float intensityAt (double beat) const;   // the emotional intensity along the region, 0..1 (LcsPhrase.cpp)
    juce::StringArray notes;                 // for the person

    Ctx (const Session& session, const Request& request) : s (session), r (request) {}
    Emotion emotionAt (double beat) const;
    float energyAt (double beat) const;       // section energy, 0..1
    Chord chordAt (double beat) const;
    double bar() const { return s.beatsPerBar; }
};

struct Range { int low = 48, high = 84; int centre() const { return (low + high) / 2; } };
Range rangeFor (const juce::String& instrument, const juce::String& role);
juce::String presetFor (const juce::String& instrument, const juce::String& role);
juce::String chooseInstrument (const Ctx&, const juce::String& role);
juce::String choosePart (const Ctx&);

// ---- parts (LcsCompose.cpp); all notes in song beats, within [from, to) ----
struct PartParams { float density = 0.5f, velocity = 1.0f; int registerShift = 0; juce::uint64 seed = 1; };
std::vector<Note> playBass (Ctx&, double from, double to, const Range&, const PartParams&);
std::vector<Note> playChords (Ctx&, double from, double to, const Range&, const PartParams&, bool sustained);
std::vector<Note> playArp (Ctx&, double from, double to, const Range&, const PartParams&);
std::vector<Note> playMelody (Ctx&, double from, double to, const Range&, const PartParams&, bool counter);
std::vector<Note> playDrums (Ctx&, double from, double to, const PartParams&);
std::vector<Note> singLyrics (Ctx&, double from, double to, const Range&, const std::vector<Syllable>&, juce::StringArray& notes);
std::vector<Note> playRole (Ctx&, const juce::String& role, double from, double to, const Range&, const PartParams&);

// ---- existing parts (LcsTransform.cpp) ----
bool looksLikeDrums (const std::vector<Note>&, const juce::String& instrument);
std::vector<Note> humanise (Ctx&, const std::vector<Note>&, bool drums, float amount, juce::StringArray& notes);
std::vector<Note> vary (Ctx&, const std::vector<Note>&, bool drums, int kind, float distance, juce::String& label, float& changed);
// light humanising of what the musician itself wrote (the Human Feel knob)
void feel (Ctx&, std::vector<Note>&, bool drums);

// ---- the modes (LcsPerform.cpp) ----
Performance perform (const Session&, const Request&);

// clamps, sorts and tidies a part: no overlapping same-pitch notes, inside the region and the range
void tidy (std::vector<Note>&, double from, double to, int low = 0, int high = 127);

}
