#pragma once
#include <JuceHeader.h>

// =============================================================================
//  limón con sal. — Dark Citrus: every colour and type size in one place
// =============================================================================
namespace rs::lcs::ui
{
namespace col
{
    const juce::Colour obsidian  { 0xff0c0e0b };   // chassis
    const juce::Colour graphite  { 0xff191d17 };   // inactive controls, text areas
    const juce::Colour peel      { 0xff243b0c };   // dark lime peel: faceplate, borders, inactive arc
    const juce::Colour lime      { 0xff537c16 };   // fresh lime
    const juce::Colour citrus    { 0xff83aa28 };   // notes, LEDs
    const juce::Colour lemon     { 0xfff4dd38 };   // the one bright thing: selection, wordmark, ADD FLAVOUR
    const juce::Colour white     { 0xffdce4d0 };   // soft white text
    const juce::Colour muted     { 0xffa8bd87 };   // secondary text
    const juce::Colour display   { 0xff080b07 };   // recessed displays
    const juce::Colour error     { 0xffe0603a };   // the ERROR LED only
}

enum class Weight { Regular, SemiBold, Bold, BoldItalic };
// Instrument Sans (embedded, SIL OFL); falls back to the system sans if it can't be loaded
juce::Font font (float height, Weight = Weight::Regular);

namespace size
{
    constexpr float wordmark = 40.0f, subtitle = 10.5f, section = 10.5f, body = 13.5f, small = 11.5f, button = 12.5f, flavour = 16.0f;
}

// a recessed panel (displays, text areas): darker inside, a lit lower edge, a shadowed upper edge
void drawRecess (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour fill = col::display);
// the green faceplate behind a group of controls
void drawFaceplate (juce::Graphics&, juce::Rectangle<float>, float radius);
// small uppercase label with letter spacing
void drawCaps (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Colour, juce::Justification = juce::Justification::centredLeft, float height = size::section);
// the citrus cross-section emblem
void drawEmblem (juce::Graphics&, juce::Rectangle<float>);
}
