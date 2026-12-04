#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace rs
{
// A linear slider that only moves when you grab its handle: a click anywhere else on its
// track does nothing (it goes to whatever is underneath), so faders can't jump by accident.
class HandleSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    bool hitTest (int x, int y) override
    {
        if (! isHorizontal() && ! isVertical()) return juce::Slider::hitTest (x, y);
        const float pos = getPositionOfValue (getValue());
        const float grab = (float) getLookAndFeel().getSliderThumbRadius (*this) + 5.0f;
        return isHorizontal() ? std::abs ((float) x - pos) <= grab : std::abs ((float) y - pos) <= grab;
    }

    // whatever the handle is grabbed by, it follows the mouse from there rather than jumping to it
    void mouseDown (const juce::MouseEvent& e) override { setSliderSnapsToMousePosition (false); juce::Slider::mouseDown (e); }
};
}
