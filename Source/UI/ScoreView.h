#pragma once
#include "AppContext.h"
#include "../Score.h"

namespace rs
{

// =============================================================================
//  The selected track as sheet music, in the editor; prints parts as PDF
// =============================================================================
class ScoreView : public juce::Component,
                  public juce::ChangeListener,
                  private juce::Timer
{
public:
    explicit ScoreView (AppContext&);
    ~ScoreView() override;

    void showTrack (int trackId);
    std::function<void()> onShowPianoRoll;
    std::function<void (const juce::String&)> notify;
    std::function<juce::String()> fallbackTitle;   // an unsaved import's name

    void resized() override;
    void paint (juce::Graphics&) override;

    // print / save as PDF: these tracks (empty = the one shown), one part after another
    bool savePdf (const juce::File&, const std::vector<int>& trackIds, bool letter, juce::String& error);

private:
    class Sheet;
    AppContext& ctx;
    int trackId = -1;
    std::map<int, score::Options> optionsByTrack;
    std::unique_ptr<score::Engraver> engraver;
    std::unique_ptr<Sheet> sheet;
    juce::Viewport viewport;
    juce::Label title;
    juce::TextButton pianoRollButton { "Piano roll" }, printButton { "Print / PDF..." };
    juce::ComboBox rhythm, clef, key, transpose;
    bool dirty = true;
    double lastPlayhead = -1;
    std::unique_ptr<juce::FileChooser> chooser;

    score::Options& options();
    void rebuild();
    void refreshControls();
    void showPrintMenu();
    juce::String songTitle() const;
    juce::String songSubtitle() const;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
};

} // namespace rs
