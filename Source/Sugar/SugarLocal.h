#pragma once
#include "SugarProvider.h"
#include "SugarGenre.h"
#include "SugarIntent.h"

// =============================================================================
//  sugar. — shared parts of the local engine (Clean, Mix, Master, evaluation)
//
//  The local engine reads the analysis as JSON, exactly like an external engine
//  would, into these plain structs, and writes a Plan.
// =============================================================================
namespace rs::sugar::local
{

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (juce::jmax (1.0e-5f, g)); }
inline juce::String signedDb (float db) { return (db >= 0 ? "+" : "") + juce::String (db, 1) + " dB"; }
inline juce::String hzText (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; }
inline float bandCentre (int b) { return std::sqrt (bandEdges[b] * bandEdges[b + 1]); }

struct Fx
{
    int uid = 0;
    juce::String type;     // "builtin:eq" ...
    bool bypassed = false, builtin = false;
    std::map<juce::String, float> params;
    float p (const juce::String& id, float fallback = 0) const { auto it = params.find (id); return it != params.end() ? it->second : fallback; }
};

struct M   // one measurement block ("preFader" / master "output")
{
    float loudness = -150, peak = -150, truePeak = -150, rms = -150, crest = 0, dr = 0, lra = 0, stMax = -150;
    float active = 0, correlation = 1, width = -150, transient = 0, onsets = 0;
    float bands[numBands] {}, bandP50[numBands] {}, bandP90[numBands] {}, monoLoss[numBands] {};
    float p10 = -150, p50 = -150, p90 = -150, p99 = -150;
    float dc = -150, noiseFloor = -150, snr = 0, noiseConf = 0;
    float sib95 = -150, sibMed = -150, sibHz = 0, sibP50 = -150, sibP90 = -150;
    float lowEdge = 0, highEdge = 0, lowPeak = 0, monoTotal = 0;
    std::vector<Resonance> res;
    std::vector<float> sections;
};

struct T
{
    int id = 0; juce::String name, kind, instrument;
    Role role = Role::Unknown; float conf = 0; bool setByUser = false;
    Priority prio = Priority::Unknown;
    float L = -150; float vol = 1, pan = 0; bool volAuto = false, panAuto = false, mute = false, solo = false, isSubmix = false;
    int submixId = 0;
    juce::StringArray automatedOther;
    M m;
    std::vector<Fx> fx;
    bool usable() const { return ! isSubmix && ! mute && m.active >= 0.01f && L > -70.0f; }
    bool isVocal() const { return role == Role::LeadVocal || role == Role::BackingVocal; }
    const Fx* find (const juce::String& type) const { for (auto& f : fx) if (f.type == type && ! f.bypassed) return &f; return nullptr; }
    bool hasAny (std::initializer_list<const char*> types) const { for (auto* x : types) if (find (juce::String ("builtin:") + x) != nullptr) return true; return false; }
};

struct S
{
    juce::String project, fingerprint;
    double bpm = 120, length = 0; int beatsPerBar = 4;
    float masterVolume = 1;
    M master;
    std::vector<Fx> masterFx;
    std::vector<T> tracks;
    std::vector<MaskingPair> masking;
    KickBass kickBass; VocalClarity vocal;
    const T* find (int id) const { for (auto& t : tracks) if (t.id == id) return &t; return nullptr; }
    const T* lead() const { for (auto& t : tracks) if (t.role == Role::LeadVocal && t.usable()) return &t; return nullptr; }
};

bool parse (const juce::var& analysis, S& out, juce::String& error);



// What the person asked for, read once
struct Knobs
{
    Mode mode = Mode::Balance;
    float warmth = 0.5f, intensity = 0.5f, space = 0.5f;   // 0..1, already moved by the direction text
    float w = 0;                                           // warmth as -1..1
    juce::String direction;
    const Genre* genre = nullptr;
    juce::StringArray genreReasons;
    bool genreGuessed = false;
    float targetLufs = -14.0f, ceiling = -1.0f;
    juce::String targetPreset;
    int iterations = 3;
    bool inFull = false;                                   // a stage of Full Sugar (Balance already set levels and pans)
    MixIntent intent;                                      // the direction, read into rules (SugarIntent.h)
    std::map<int, Priority> prio;                          // per track: the analysis, then the person (PARTS), then the direction
    float punch = 0;
    juce::StringArray heard;                               // intent.describe()
    bool kept (const T& t) const { return intent.excluded (t.role, t.name); }
    bool may (const T& t, Proc p) const { return intent.allows (t.role, t.name, p); }
    bool wants (const T& t, RuleKind k) const { return intent.has (k, t.role, t.name); }
    float wishDb (const T& t) const { return intent.levelDb (t.role, t.name); }
    Priority priorityOf (const T& t) const { auto it = prio.find (t.id); return it != prio.end() ? it->second : t.prio; }
};
Knobs readKnobs (const juce::var& settings, const juce::var& analysis, const S&);

// ---- Sugar 0.3: where a part usually sits, and how far off is fine ----
// LU against the lead vocal (0) for this kind of part, moved by what it is in the song
float usualOffset (Role, Priority, const Genre*);
// half the width of the window a part may sit in without a fader move
inline float windowHalf (Priority p, float intensity) { return (p == Priority::Foreground ? 1.0f : 1.5f) + (1.0f - intensity) * 1.0f; }
// The part the levels are measured against: the lead vocal, else the loudest kick / drums, else the loudest part
const T* levelAnchor (const S&);
// How many dB the part would have to move to get back inside its window (0 = inside), against the anchor
float levelGap (const S&, const Knobs&, const T&);

// Collects the EQ moves for one track into as few processors as possible: the free bands of a Dynamic EQ the
// track already has (built-in, switched on) are used first; whatever is left goes into one new Dynamic EQ.
class EqBuilder
{
public:
    EqBuilder (const T& track, int position);
    struct Band { int type = 1; float freq = 1000, gain = 0, q = 1; bool dyn = false; float thr = -24, range = -6, att = 5, rel = 120; juce::String why; };
    bool add (const Band&);               // false when there's no room left (6 bands)
    void lowCut (float hz, const juce::String& why);
    bool empty() const { return bands.empty() && hpf <= 0; }
    int count() const { return (int) bands.size() + (hpf > 0 ? 1 : 0); }
    bool hasBandNear (float hz, float octaves = 0.5f) const;
    bool emit (Plan&, const juce::String& prefix) const;   // true when it added a new effect
    float lowCutHz() const { return hpf; }
private:
    const T& t;
    int position;
    std::vector<Band> bands;
    float hpf = 0; juce::String hpfWhy;
    const Fx* existing = nullptr;
    std::vector<int> freeBands;           // band numbers (1..6) free in `existing`
    std::vector<float> busyFreqs;         // where an EQ on the track already works (nothing is stacked on top)
    bool existingHpfFree = false;
};

// Dynamic EQ detector level for a band of a track (dB, as the Dynamic EQ reads it: a full-scale sine is 0 dB)
inline float detectorLevel (const M& m, float hz, bool loud)
{
    int b = 0; while (b < numBands - 1 && hz >= bandEdges[b + 1]) ++b;
    return (loud ? m.bandP90[b] : m.bandP50[b]) + 3.0f;
}

void addTrackVolume (Plan&, const T&, float changeDb, const juce::String& why);
void addTrackPan (Plan&, const T&, float pan, const juce::String& why);
void addInsert (Plan&, int trackId, const juce::String& type, int position, std::vector<std::pair<juce::String, float>> params, const juce::String& why);

// Engines
Plan proposeClean (const S&, const Knobs&);
Plan proposeMix (const S&, const Knobs&);
Plan proposeMaster (const S&, const Knobs&);
// One step of evaluation: given the plan, the session before and as it measured with the plan, a better plan.
// Returns false when the plan is as good as this engine can make it.
bool refine (Plan&, const S& before, const S& after, const Knobs&, int iteration, juce::StringArray& notes);

}
