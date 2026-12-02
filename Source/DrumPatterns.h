#pragma once
#include "Model.h"

// =============================================================================
//  Drum patterns: ready-made grooves for a drum track, one or two bars long,
//  written on the General MIDI drum notes RENASOUND Drums plays.
//  Right-click an empty spot on a drum track: New drum pattern here.
// =============================================================================

namespace rs::drumpatterns
{

struct Pattern
{
    juce::String name, genre;
    int bars = 1;
    double bpm = 120;                 // the tempo it's meant for (just a hint)
    std::vector<MidiNote> notes;      // beats from the start, 4 beats a bar
};

const std::vector<Pattern>& all();

} // namespace rs::drumpatterns
