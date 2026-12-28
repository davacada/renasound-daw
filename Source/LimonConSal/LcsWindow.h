#pragma once
#include <JuceHeader.h>

namespace rs { struct AppContext; }

// =============================================================================
//  limón con sal. — the intelligent session musician's window (Dark Citrus)
//
//  Opened with the lemon "limón" button in the top bar, next to Sugar. Made the
//  first time it's opened; while it's closed nothing of it runs (no timers, no
//  threads, no repaints).
// =============================================================================
namespace rs::lcs::ui
{

class Panel;
class Look;

class LcsWindow : public juce::DocumentWindow
{
public:
    explicit LcsWindow (AppContext&);
    ~LcsWindow() override;
    void closeButtonPressed() override;
    void show();

private:
    std::unique_ptr<Look> look;
    Panel* panel = nullptr;
};

}
