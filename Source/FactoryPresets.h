#pragma once
#include <JuceHeader.h>

// =============================================================================
//  Factory presets: ready-made settings that come with RENASOUND's own devices.
//  Listed in the preset bar above a device, before the presets you saved.
//  Each one starts from the device's defaults and changes only what it lists.
// =============================================================================

namespace rs
{

struct FactoryPreset
{
    juce::String name;
    std::vector<std::pair<const char*, float>> values;   // parameter id, value (in the parameter's own units)
};

// the presets for a RENASOUND device (its id: "flanger", "organ", ...); empty if it has none
const std::vector<FactoryPreset>& factoryPresets (const juce::String& deviceId);

// back to the defaults, then the preset's values
void applyFactoryPreset (juce::AudioProcessor&, const FactoryPreset&);

} // namespace rs
