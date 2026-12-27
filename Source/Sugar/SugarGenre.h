#pragma once
#include <JuceHeader.h>
#include "SugarAnalysis.h"

// =============================================================================
//  sugar. — genres and loudness targets
//
//  A genre is a starting point, not a rule: it moves where parts sit against the
//  lead, how much dynamics processing and stereo space the mix gets, and which
//  loudness target Master starts from. The creative direction and the knobs
//  always win over it.
// =============================================================================
namespace rs::sugar
{

struct Genre
{
    juce::String id, name;
    std::map<Role, float> levelDelta;      // LU added to Balance's usual place for that kind of part
    float compression = 0.5f;              // 0..1: how much dynamics processing suits it
    float punch = 0.5f;                    // 0..1: how much transient emphasis on kick / snare
    float transientTarget = 10.0f;         // dB: kick / snare hits this far over what's around them
    float width = 0.5f;                    // 0..1: stereo spread
    float reverb = 0.5f;                   // 0..1: how much room
    float delay = 0.5f;                    // 0..1: vocal delays
    float lowEnd = 0.0f;                   // -1..1: weight of the low end (master tone)
    float air = 0.0f;                      // -1..1: top end (master tone)
    juce::String masterPreset;             // "dynamic", "streaming", "balanced", "modern", "loud"
};

const std::vector<Genre>& genres();                 // Automatic is not in the list (see guessGenre)
const Genre& genreById (const juce::String& id);    // unknown ids fall back to Pop
// "automatic": a rough guess from names, tempo and the measurements, with the reasons
const Genre& guessGenre (const juce::var& analysis, juce::StringArray& reasons);

struct LoudnessPreset { juce::String id, name; float lufs; };
const std::vector<LoudnessPreset>& loudnessPresets();   // Dynamic -16 ... Loud -8 (Custom is any number)
float presetLufs (const juce::String& id, float fallback);

// Tonal balance a finished master of this genre usually has: share of energy per band (dB), see docs/Sugar.md
std::array<float, numBands> tonalTarget (const Genre&);

}
