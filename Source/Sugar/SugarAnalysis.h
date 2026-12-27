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
};

struct SessionAnalysis
{
    juce::String projectName;
    double bpm = 120, lengthSeconds = 0, sampleRate = 44100;
    float masterVolume = 1;
    juce::StringArray masterEffects;
    Measure master;                             // what comes out of RENASOUND
    std::vector<TrackAnalysis> tracks;
    juce::Time when;

    const TrackAnalysis* find (int id) const { for (auto& t : tracks) if (t.id == id) return &t; return nullptr; }
    juce::var toVar() const;
    juce::String toJson() const { return juce::JSON::toString (toVar(), false); }
};

// Renders and measures the session. Call off the message thread; it takes the project lock while it
// renders (as a mixdown does). `progress` gets 0..1 and returns false to cancel.
bool analyse (AudioEngine&, Project&, SessionAnalysis& out, const std::function<bool (double)>& progress, juce::String& error);

// Fills in role / confidence / reasons from names, instruments and the measurements
void identifyRoles (SessionAnalysis&);

}
