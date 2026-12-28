#pragma once
#include "LcsTheme.h"

// =============================================================================
//  limón con sal. — the LookAndFeel for its window (nothing outside it changes;
//  Sugar and the rest of RENASOUND keep their own looks)
//
//  Buttons say what kind they are with the "lcs" property: "mode", "flavour",
//  "secondary" (the default), "chip". Rotary sliders are drawn as the hardware
//  knobs; the parts that never move (ring, grip, centre, light) are drawn once per
//  size and pixel scale and reused.
// =============================================================================
namespace rs::lcs::ui
{

class Look : public juce::LookAndFeel_V4
{
public:
    Look();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (size::button, Weight::SemiBold); }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (size::body); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override { return font (size::body); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool sep, bool active, bool highlighted, bool ticked, bool sub,
                            const juce::String& text, const juce::String& key, const juce::Drawable*, const juce::Colour*) override;

    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    juce::Font getLabelFont (juce::Label&) override { return font (size::body); }

    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 9; }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

    // how far along a busy ADD FLAVOUR is (0..1, < 0 when not busy): drawn as a fill inside the button
    static void setProgress (juce::Button& b, double x) { b.getProperties().set ("lcsProgress", x); b.repaint(); }

private:
    const juce::Image& knobFace (int pixels);
    std::map<int, juce::Image> knobCache;
};

// A knob: drag (up / right raises), wheel, arrow keys (Shift: fine), Page Up / Down (big steps),
// Home / End, double-click or Delete to reset. Shows its name above and the percentage below.
class Knob : public juce::Component
{
public:
    struct KeySlider : juce::Slider
    {
        bool keyPressed (const juce::KeyPress&) override;
        double def = 0.5;
    };

    Knob (const juce::String& name, const juce::String& help, double defaultValue);
    KeySlider slider;
    std::function<void()> onChange;
    void resized() override;
    void paint (juce::Graphics&) override;
    float get() const { return (float) slider.getValue(); }
    void set (double v) { slider.setValue (v, juce::dontSendNotification); repaint(); }

private:
    juce::String title;
};

}
