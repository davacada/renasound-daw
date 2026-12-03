#pragma once
#include <juce_gui_basics/juce_gui_basics.h>   // not JuceHeader.h: it says "using namespace juce", which clashes with the Mac headers

namespace rs
{
// macOS: calls `redraw` whenever the window may have lost its picture: it was uncovered, moved to
// another display or Space, the display or the Mac woke up, the app came back to the front.
// (On other systems this does nothing.) Call once the window is on screen.
void watchWindowForRedraws (juce::Component& window, std::function<void()> redraw);
void stopWatchingWindow (juce::Component& window);
}
