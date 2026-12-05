#pragma once
#include <JuceHeader.h>

// =============================================================================
//  EFFECT MATCHING: when a Mixcraft project or an Ableton Live set comes in,
//  every effect on its tracks (and on the master) gets a stand-in:
//
//    1. the very same plugin, if it's installed here (with its settings when
//       the file carries them in a form we can read)
//    2. otherwise the RENASOUND effect that does the same job, found from what
//       the effect is (Live's own devices by their type, everything else by its
//       name: "Classic Delay", "F6 Stereo", "TB Barricade", "GSnap Pitch
//       Correction"...), set up as close to the original as the file tells us:
//       Live's devices' main settings, Mixcraft reverb settings, bypass
//    3. otherwise nothing, and the import report says which effects had no match
// =============================================================================

namespace rs::fxmatch
{

struct Wanted
{
    juce::String name;                       // the effect as the other app named it ("Classic Delay", "Compressor2", "FabFilter Pro-Q 3")
    juce::String kind;                       // a RENASOUND effect id when the file already says what it is ("reverb"), else empty
    std::map<juce::String, float> settings;  // RENASOUND parameter id -> value (in the parameter's own units)
    juce::MemoryBlock pluginState;           // the original plugin's settings in JUCE's format, if the file had them
    bool bypassed = false;
};

struct Choice
{
    juce::String type;                // "builtin:<id>", "plugin", or empty = no match
    juce::PluginDescription plugin;   // type == "plugin"
    juce::MemoryBlock state;          // ready for the FX element
    juce::String label;               // "Delay", "FabFilter Pro-Q 3 (installed)"
    bool bypassed = false;
};

Choice match (const Wanted&);

// The RENASOUND effect id that does the job of an effect with this name ("" = none)
juce::String builtinFor (const juce::String& effectName);

// Adds the effect to a RENASOUND_PROJECT <TRACK> or <MASTERFX> element (nothing if there's no match)
void addToXml (const Choice&, juce::XmlElement& parent);

// For the import report: "Classic Delay -> Delay, F6 Stereo -> Dynamic EQ; no match for: TB MultiFX"
struct Tally
{
    std::vector<std::pair<juce::String, juce::String>> replaced;   // from, to
    juce::StringArray unmatched;
    void add (const Wanted& w, const Choice& c);
    juce::StringArray reportLines() const;
};

} // namespace rs::fxmatch
