#pragma once
#include <JuceHeader.h>
#include "../Model.h"

namespace rs { class AudioEngine; }

// =============================================================================
//  sugar. — session analysis
//
//  One offline render of the whole song measures every track (after its effects,
//  before its fader) and the master output at the same time. Nothing here runs on
//  the real-time audio thread: the render happens on Sugar's own thread, the way a
//  mixdown does, while the live callback stays silent.
//
//  The result is plain data (SessionAnalysis) and can be written as JSON
//  ("sugar.analysis/1", see docs/Sugar.md) for any decision engine.
// =============================================================================
namespace rs::sugar
{

// The bands used everywhere in Sugar (Hz, lower edges; the last band ends at 20 kHz)
inline constexpr int numBands = 10;
inline const float bandEdges[numBands + 1] { 20, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 12000, 20000 };
inline const char* bandName (int b)
{
    static const char* n[] { "sub", "bass", "lowMid", "mid", "upperMid1k", "presence2k", "presence4k", "brilliance", "air", "top" };
    return n[juce::jlimit (0, numBands - 1, b)];
}

// What a track is for, as far as Sugar can tell
enum class Role { Unknown, LeadVocal, BackingVocal, Kick, Snare, Drums, Percussion, HiHat, Bass, Harmonic, Lead, Fx };
const char* roleId (Role);
Role roleFromId (const juce::String&);
const char* roleName (Role);   // for people

struct Resonance { float hz = 0, excessDb = 0, persistence = 0; };

// How much a part matters in this song (Sugar 0.3), separate from what the part is
enum class Priority { Unknown, Foreground, Supporting, Foundation, Atmospheric };
const char* priorityId (Priority);
const char* priorityName (Priority);   // for people
Priority priorityFromId (const juce::String&);

struct Measure
{
    float peakDb = -150, rmsDb = -150;          // sample peak, RMS over the active parts
    float loudness = -150;                      // integrated, gated (BS.1770-style), LUFS
    float truePeakDb = -150;                    // 4x oversampled (master only)
    float crestDb = 0;                          // peak - RMS of the active parts
    float dynamicRange = 0;                     // loudest minus quietest active 3 s window (LU)
    float active = 0;                           // fraction of the song with sound (0..1)
    float correlation = 1;                      // stereo L/R correlation (-1..1)
    float width = 0;                            // side / mid energy, dB (very negative = mono)
    float bands[numBands] {};                   // share of energy per band, dB relative to the total
    float transientDb = 0;                      // how much hits jump above the sound around them (median, dB)
    float onsetsPerSecond = 0;                  // how often it hits
    double kEnergy = 0;                         // mean K-weighted energy (for predicting a mix)

    // ---- Sugar 0.2 ----
    float levelP10 = -150, levelP50 = -150, levelP90 = -150, levelP99 = -150;   // 10 ms RMS of the active parts, dBFS
    float shortTermMax = -150;                  // loudest 3 s window, LUFS
    float loudnessRange = 0;                    // EBU-style LRA (10th..95th percentile of short-term loudness), LU
    float dcOffsetDb = -150;                    // the larger channel's mean, dBFS
    float noiseFloorDb = -150;                  // steady, broadband sound in the quiet parts (-150 = none found)
    float noiseConfidence = 0;                  // 0..1: how sure Sugar is that the floor is noise (not a quiet note or a tail)
    float snrDb = 0;                            // loud level (p90) above the noise floor
    float sibilanceDb = -150;                   // 95th percentile of (5-10 kHz minus 0.3-4 kHz), active frames
    float sibilanceMedianDb = -150;             // the same, median
    float sibilantHz = 0;                       // where the sibilance peaks
    float sibilantBandP50 = -150, sibilantBandP90 = -150;   // 5-10 kHz level, active frames (dB power)
    float lowEdgeHz = 0, highEdgeHz = 0;        // 1 % and 99 % of the energy lie below these
    float lowPeakHz = 0;                        // strongest frequency below 200 Hz (fundamental of a kick / bass)
    std::vector<Resonance> resonances;          // narrow peaks that stay put while the music moves
    float bandP50[numBands] {}, bandP90[numBands] {};   // level per band over the active frames (dB power, mono)
    float monoLossDb[numBands] {};              // what each band loses folded to mono (0 = nothing, -3 = wide, very negative = out of phase)
    float monoLossTotalDb = 0;
    std::vector<float> sections;                // loudness per section (phrases of `phraseBars` bars), LUFS (-150 = silent)
};

struct TrackAnalysis
{
    int id = 0;
    juce::String name;
    bool isSubmix = false, isInstrument = false;
    juce::String instrumentType;                // "builtin:drums", "plugin:<name>", ""
    juce::StringArray effects;                  // the insert chain, in order ("builtin:eq", "plugin:...", ...)
    juce::Array<int> effectUids;
    float volume = 1, pan = 0;
    bool mute = false, solo = false;
    int submixId = 0;                           // where it plays into (0 = master)
    float submixVolume = 1;                     // that submix's fader (1 when none)
    bool volumeAutomated = false, panAutomated = false;
    juce::StringArray automatedParams;          // other automated targets ("fx:<uid>:<param>", "inst:<param>", "lpcut", ...)
    int numClips = 0;
    Measure pre;                                // after its effects, before its fader
    float postLoudness = -150;                  // pre.loudness + fader (+ submix fader)
    Role role = Role::Unknown;
    float roleConfidence = 0;
    juce::StringArray roleReasons;
    bool roleSetByUser = false;
    Role autoRole = Role::Unknown; float autoConfidence = 0; juce::StringArray autoReasons;   // Sugar's own guess, kept while the person's stands

    // ---- Sugar 0.2 ----
    struct FxInfo { int uid = 0; juce::String type, name; bool bypassed = false; bool builtin = false;
                    std::vector<std::pair<juce::String, float>> params; };
    std::vector<FxInfo> fx;                     // every insert, with its settings (built-in effects)
    juce::StringArray warnings;                 // missing files, ...

    // ---- Sugar 0.3 ----
    Priority priority = Priority::Unknown;      // foreground / supporting / rhythmic foundation / atmosphere
    juce::StringArray priorityReasons;
    bool prioritySetByUser = false;
};

// Things only the whole session can tell: who covers whom
struct MaskingPair { int a = 0, b = 0; int band = 0; float fraction = 0; float levelDiffDb = 0; };
struct KickBass { int kickId = 0, bassId = 0; float kickHz = 0, bassHz = 0, overlap = 0, bassOverKickDb = 0; bool valid = false; };
struct VocalClarity { int vocalId = 0; float presenceToRestDb = 0; float buriedFraction = 0; float vocalToMixDb = 0; bool valid = false; };
struct Section { double startSec = 0, endSec = 0; float loudness = -150; float bands[numBands] {}; };

struct FrameStore;   // per-frame band levels of every track (kept so roles can be corrected without listening again)

struct SessionAnalysis
{
    juce::String projectName;
    double bpm = 120, lengthSeconds = 0, sampleRate = 44100;
    float masterVolume = 1;
    juce::StringArray masterEffects;
    Measure master;                             // what comes out of RENASOUND
    std::vector<TrackAnalysis> tracks;
    juce::Time when;

    // ---- Sugar 0.2 ----
    juce::String fingerprint;                   // of the project as it was listened to
    int beatsPerBar = 4, phraseBars = 4;
    std::vector<TrackAnalysis::FxInfo> masterFx;
    std::vector<MaskingPair> masking;
    KickBass kickBass;
    VocalClarity vocal;
    std::vector<Section> sections;              // the master, phrase by phrase
    juce::StringArray warnings;
    std::shared_ptr<FrameStore> frames;

    const TrackAnalysis* find (int id) const { for (auto& t : tracks) if (t.id == id) return &t; return nullptr; }
    juce::var toVar() const;
    juce::String toJson() const { return juce::JSON::toString (toVar(), false); }
};

// Renders and measures the session. Call off the message thread; it takes the project lock while it
// renders (as a mixdown does). `progress` gets 0..1 and returns false to cancel.
// `alsoTap` (optional) hears every track's audio in the same render (limón con sal listens for harmony and groove there)
using TrackTap = std::function<void (const Track&, const juce::AudioBuffer<float>&, int numSamples, float volume, float pan)>;
bool analyse (AudioEngine&, Project&, SessionAnalysis& out, const std::function<bool (double)>& progress, juce::String& error,
              const TrackTap& alsoTap = {});

// Fills in role / confidence / reasons from names, instruments and the measurements
void identifyRoles (SessionAnalysis&);

// The person's corrections: track id -> role. Applied after identification; the cross-track measurements
// (masking, kick/bass, vocal clarity) are worked out again from the stored frames, without listening again.
void applyRoleOverrides (SessionAnalysis&, const std::map<int, Role>&);
// Sugar 0.3: what each part is in the song, from its role and how it sounds (called by identifyRoles and
// applyRoleOverrides); the person's own choices win.
void assignPriorities (SessionAnalysis&);
void applyPriorityOverrides (SessionAnalysis&, const std::map<int, Priority>&);
void relate (SessionAnalysis&);

}
