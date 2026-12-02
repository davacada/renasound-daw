#pragma once
#include "Faceplate.h"

// =============================================================================
//  GEAR KIT: every RENASOUND device dressed as its own kind of hardware.
//    - the enclosure around it (GearFrame): rack ears, a stompbox's die-cast
//      body, a tape echo's wooden box, an amp's tolex and handle, a Eurorack
//      module's rails, a desktop box with rubber feet, a keyboard's wood cheeks
//    - the panel it's built on (gear::panel): brushed aluminium, anodised black,
//      powder-coated paint, sparkle paint, cream enamel, lab beige, glass...
//      with a logo in the device's own style (silkscreen, script, stencil,
//      chrome, an engraved badge, label tape, an LCD)
//    - knobs to match (chrome, skirted, fluted, coloured caps...)
//  Panels are drawn once per size and cached, so busy faces stay cheap.
// =============================================================================

namespace rs::gear
{

enum class Enclosure { None, Rack, Stompbox, TapeBox, Amp, Module, Desktop, Wedge, Cabinet, Lab, Handheld };
enum class Material { Own, BrushedAlu, Anodized, Paint, Sparkle, Enamel, Hammertone, Plastic, LabBeige, Glass, Wood, EuroAlu };
enum class Logo { Silkscreen, Script, Stencil, Chrome, Badge, Dymo, Pixel };

struct Spec
{
    Enclosure enclosure = Enclosure::None;
    Material material = Material::Own;
    juce::Colour body { 0xff1c1c1c };     // the panel's colour (paint, plastic, enamel)
    juce::Colour ink { 0xffeeeeee };      // printing on the panel: labels, logo
    juce::Colour accent { 0xffff8f3a };   // the logo's second colour, LEDs
    Logo logo = Logo::Silkscreen;
    juce::String name, sub;               // the logo
    KnobStyle knob = KnobStyle::Vintage;
    bool ownInterior = false;             // the face keeps its own panel (wood, tolex...): only the enclosure is added
};

const Spec& spec (const juce::String& deviceId);
Skin skin (const juce::String& deviceId);       // knobs and buttons that suit the panel
juce::Colour ink (const juce::String& deviceId); // label colour on the panel

// the panel with its logo, in the face's own bounds (call first in paint)
void panel (juce::Graphics&, juce::Rectangle<int> bounds, const juce::String& deviceId);
// a screen set into the panel: a dark bezel and a glass reflection on top of what's drawn inside
void bezel (juce::Graphics&, juce::Rectangle<float> screen, float corner = 8.0f);
void led (juce::Graphics&, juce::Point<float> centre, juce::Colour, bool on, float size = 9.0f);
void screw (juce::Graphics&, juce::Point<float> centre, float size = 10.0f, float angle = 0.6f);

// the enclosure around a device's editor; owns it
juce::AudioProcessorEditor* wrap (juce::AudioProcessorEditor* inner, const juce::String& deviceId);

} // namespace rs::gear
