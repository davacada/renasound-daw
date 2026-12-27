#pragma once
#include <JuceHeader.h>
#include "SugarProvider.h"

namespace rs { struct AppContext; }

namespace rs::sugar
{

class SugarPanel;

// The floating Sugar window. Made the first time it's opened; while it's closed nothing of Sugar runs.
class SugarWindow : public juce::DocumentWindow
{
public:
    explicit SugarWindow (AppContext&);
    ~SugarWindow() override;
    void closeButtonPressed() override;
    void show();   // brings it back (and wakes it up) after it was closed

private:
    SugarPanel* panel = nullptr;
};

}
