#pragma once
#include <JuceHeader.h>

// =============================================================================
//  Recorded instruments: real recordings the Multi Sampler plays across the keyboard.
//    - built in: Marimba and Piano ship inside RENASOUND (unpacked on first use)
//    - yours: everything made with "Make an instrument from a sound"
//      (Music/Renasound/My Instruments)
//  Listed in an instrument track's menu and in the Library.
// =============================================================================

namespace rs::recorded
{

struct Instrument
{
    juce::String name;
    juce::File sfz;
    bool builtIn = false;
    juce::File firstSample() const;   // to preview it
};

std::vector<Instrument> list();       // built-in first, then yours (by name)

} // namespace rs::recorded
