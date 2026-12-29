#pragma once
#include "LcsEngine.h"

// =============================================================================
//  limón con sal. — phrase-level composition (internal to the engine)
//
//    LcsPhrase.cpp   intensity, chord scales, motifs and their development (musical
//                    memory), phrase planning, melodic lines, evolving arpeggios
//    LcsPiano.cpp    the two-handed piano composer (neoclassical textures)
//    LcsEvaluate.cpp listening back: checks a performance and refines it
// =============================================================================
namespace rs::lcs
{

std::vector<ChordSpan> chordSpans (Ctx&, double from, double to);   // the chords to follow (LcsCompose.cpp)

// ---- harmony helpers ----
std::array<int, 7> chordScale (const Key&, const Chord&);          // the key's scale, bent to fit the chord's own notes
int scaleMove (const std::array<int, 7>& scale, int pitch, int steps);
int nearestChordTone (const Chord&, int near, bool colours, int lo, int hi);
bool isStrongBeat (double beat, double beatsPerBar);

// ---- motifs and memory ----
struct MNote { double at = 0, len = 0.5; int step = 0; float accent = 0; };
struct Motif
{
    std::vector<MNote> notes;
    double length = 4;
    juce::String origin;          // "new", "sequence", "inversion", ... (for the notes to the person)
    juce::String signature() const;
};

class MotifMemory
{
public:
    Motif make (Rng&, double length, float density, float complexity, float syncopation, const Emotion&, double grid) const;
    Motif develop (const Motif&, Rng&, float complexity, int ops) const;
    void remember (const Motif& m, const juce::String& tag) { items.push_back ({ m, tag }); }
    bool empty() const { return items.empty(); }
    const Motif* recall (Rng&, const juce::String& tag = {}) const;   // a tagged one (a section's theme) or a recent one
    std::map<juce::String, int> opsUsed;                                // which developments were used
private:
    struct Item { Motif m; juce::String tag; };
    std::vector<Item> items;
};

// ---- phrases ----
struct PhrasePlan
{
    double start = 0, end = 0;   // beats
    float intensity = 0.5f;      // 0..1
    double restAfter = 0;        // breath (beats) at the end, inside [start, end)
    int index = 0;
    juce::String section;        // the section's label (A, B...) and its phrase number
    bool climax = false;
};
std::vector<PhrasePlan> planPhrases (Ctx&, double from, double to, Rng&);

struct LineOptions
{
    Range range;
    bool counter = false, avoidVocal = false;
    float velocity = 1.0f, densityScale = 1.0f;
    juce::uint64 seed = 1;
    int registerShift = 0;
    bool forPiano = false;        // the right hand: phrases leave room for the left, runs allowed
};
struct LineResult
{
    std::vector<Note> notes;
    std::vector<int> phraseOf;    // for each note, the phrase it belongs to
    juce::StringArray story;      // what the line did, for the notes to the person
};
LineResult composeLine (Ctx&, double from, double to, const LineOptions&, const std::vector<PhrasePlan>& plan, MotifMemory&);

std::vector<Note> composeArp (Ctx&, double from, double to, const Range&, const PartParams&);
std::vector<Note> playPiano (Ctx&, double from, double to, const PartParams&, juce::StringArray& story);

// ---- listening back ----
struct Evaluation
{
    float rhythm = 1, repetition = 1, harmony = 1, independence = 1, playability = 1, development = 1, dynamics = 1, compliance = 1;
    float overall = 1;
    juce::StringArray problems;
    juce::var toVar() const;
    juce::String summary() const;     // one line: "rhythm 98% · repetition 91% · ..."
    bool needsRefinement() const;
};
Evaluation evaluate (const Session&, const Intent&, const Part&, bool improvise, bool humanTiming = false);
// fixes what can be fixed in place: unplayable stretches, clashes on strong beats, literal repeats (improvising)
void refineInPlace (const Session&, const Intent&, Part&, bool improvise, juce::StringArray& fixes);

}
