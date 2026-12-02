#pragma once
#include "SoundInstrument.h"
#include "UI/TimelineView.h"
#include "UI/PianoRoll.h"
#include "UI/ScoreView.h"
#include "UI/PitchEditor.h"
#include "UI/MixerView.h"
#include "UI/LibraryPanel.h"
#include "UI/DeviceWindow.h"
#include "MixcraftImport.h"
#include "AbletonImport.h"
#include "Updater.h"
#include "UI/MusicalTyping.h"

namespace rs
{

enum CommandIDs
{
    cmdNew = 0x2000, cmdOpen, cmdSave, cmdSaveAs, cmdExport, cmdImport,
    cmdUndo, cmdRedo, cmdDeleteClip, cmdDuplicateClip, cmdSplitClip,
    cmdPlayPause, cmdRecord, cmdToStart, cmdToggleLoop, cmdToggleMetronome,
    cmdAddAudioTrack, cmdAddInstrumentTrack, cmdAudioSettings, cmdZoomIn, cmdZoomOut,
    cmdShowEditor, cmdShowMixer, cmdShowLibrary, cmdPluginManager, cmdTrackEffects, cmdMasterEffects, cmdImportMixcraft,
    cmdCut, cmdCopy, cmdPaste, cmdSelectAll, cmdJoin, cmdReverse, cmdLock, cmdNudgeLeft, cmdNudgeRight, cmdDeselect,
    cmdMakeInstrument, cmdDuplicateTrack, cmdAddLane, cmdMoveTrackUp, cmdMoveTrackDown
};

class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::ApplicationCommandTarget,
                      public juce::MenuBarModel,
                      public juce::ChangeListener,
                      private juce::Timer
{
public:
    // lay out and redraw the whole window (after it was asleep, hidden or moved to another display)
    void repaintEverything() { resized(); repaint(); }

    MainComponent();
    ~MainComponent() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;   // clicking the clock switches bars / time

    juce::ApplicationCommandManager commandManager;
    std::function<void (const juce::String&)> onTitleChanged;

    // Ask to save unsaved changes, then run `then` unless the user cancelled.
    void askToSaveThen (std::function<void()> then);
    bool loadProjectFile (const juce::File&);

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override;

private:
    AudioCache audioCache;
    Project project { audioCache };
    AudioEngine engine { project };
    AppContext ctx { project, engine };
    PitchService pitchService { project };
    theme::LookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    // transport bar
    IconButton toStart { "Return to start", IconButton::Icon::ToStart },
               playButton { "Play", IconButton::Icon::Play },
               stopButton { "Stop", IconButton::Icon::Stop },
               recordButton { "Record", IconButton::Icon::Record },
               loopButton { "Loop", IconButton::Icon::Loop },
               clickButton { "Metronome", IconButton::Icon::Metronome },
               typingButton { "Musical typing", IconButton::Icon::Piano };
    MusicalTyping typing { engine.keyboardState };
    juce::ComboBox countInBox;                // a bar or two of clicks before recording starts
    juce::TextButton snapButton { "Snap" };   // snap to grid, with the grid size next to it
    juce::ComboBox gridBox;
    juce::Label timeDisplay, bpmLabel;
    juce::Slider bpm;
    juce::TextButton mixdown { "Mix down" }, settingsButton { "Audio setup" }, updateButton { "Update" };
    Updater updater;
    bool userAskedForUpdate = false;
    void updaterChanged();
    void updateButtonClicked();

    // views
    TimelineView timeline { ctx };
    PianoRoll pianoRoll { ctx };
    PitchEditor pitchEditor { ctx, pitchService };

    // The Editor tab: piano roll for MIDI clips, pitch editor for audio clips
    ScoreView scoreView { ctx };
    struct EditorPanel : juce::Component
    {
        EditorPanel (juce::Component& a, juce::Component& b, juce::Component& c) : midi (a), audio (b), score (c)
        { addAndMakeVisible (midi); addChildComponent (audio); addChildComponent (score); }
        void showAudio (bool yes) { audioShown = yes; update(); }
        void showScore (bool yes) { scoreShown = yes; update(); }
        void update() { audio.setVisible (audioShown); midi.setVisible (! audioShown && ! scoreShown); score.setVisible (! audioShown && scoreShown); }
        void resized() override { midi.setBounds (getLocalBounds()); audio.setBounds (getLocalBounds()); score.setBounds (getLocalBounds()); }
        juce::Component& midi;
        juce::Component& audio;
        juce::Component& score;
        bool audioShown = false, scoreShown = false;
    } editorPanel { pianoRoll, pitchEditor, scoreView };
    MixerView mixer { ctx };
    LibraryPanel library { ctx };
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    juce::StretchableLayoutManager layout;
    juce::StretchableLayoutResizerBar divider { &layout, 1, false };
    TypingKeyboard keyboard { engine.keyboardState, typing };
    juce::Label keyboardLabel;

    std::vector<std::unique_ptr<DeviceWindow>> deviceWindows;
    std::unique_ptr<PluginManagerWindow> pluginManager;
    juce::Image logo;

    void openDevice (int trackId, FxPtr slot, bool instrument);
    void showInMixer (int trackId);
    void openPluginManager();

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> renameWindow;
    juce::ScopedMessageBox messageBox;

    void timerCallback() override;
    juce::uint32 lastTimerMs = 0;   // a long gap between ticks: the Mac slept or the window was napping
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void updateTitle();
    void record();
    void addTrack (Track::Type);
    void renameTrack (int trackId);
    void importAudio();
    void openProject();
    void importMixcraft (const juce::File&, juce::Array<juce::File> searchFolders);
    void replaceMissingThenApply (std::shared_ptr<DawImport>, const juce::File&, juce::Array<juce::File> folders);
    void applyImport (DawImport&, const juce::File& source);
    void addMidiFile (const juce::File&, double beat);   // into the current song (or as the song, if it's empty)
    juce::String fitClipToSong (int clipId, bool automatic);
    // recordings of a note -> an instrument the Multi Sampler plays (see SoundInstrument.h)
    void makeInstrument (std::vector<std::pair<AudioDataPtr, juce::String>> sounds);
    void chooseSoundForInstrument();
    int loadRecordedInstrument (int trackId, const juce::File& sfz, const juce::String& name);   // the track it's on, -1 if it failed
    std::unique_ptr<juce::AlertWindow> instrumentWindow;

    // File > Open Recent
    juce::RecentlyOpenedFilesList recentFiles;
    void rememberRecent (const juce::File&);
    static constexpr int recentMenuBase = 9000, clearRecentId = 8999;

    // a short note at the top of the timeline that fades away by itself
    class Notice : public juce::Component, private juce::Timer
    {
    public:
        Notice() { setInterceptsMouseClicks (false, false); setAlwaysOnTop (true); }
        void show (const juce::String& t)
        {
            text = t; alpha = 1.0f; shownAt = juce::Time::getMillisecondCounter();
            setVisible (true); repaint(); startTimerHz (30);
        }
        void paint (juce::Graphics& g) override
        {
            g.setOpacity (alpha);
            const auto r = getLocalBounds().toFloat().reduced (1);
            g.setColour (juce::Colour (0xf0202024)); g.fillRoundedRectangle (r, 8);
            g.setColour (juce::Colour (0xffe8a24a).withAlpha (0.8f)); g.drawRoundedRectangle (r, 8, 1.2f);
            g.setColour (juce::Colours::white.withAlpha (0.92f)); g.setFont (juce::FontOptions (13.5f));
            g.drawFittedText (text, getLocalBounds().reduced (14, 6), juce::Justification::centred, 3);
        }
        juce::String text;
    private:
        void timerCallback() override
        {
            const auto age = juce::Time::getMillisecondCounter() - shownAt;
            if (age > 6000) { alpha -= 0.08f; repaint(); }
            if (alpha <= 0) { stopTimer(); setVisible (false); }
        }
        float alpha = 0; juce::uint32 shownAt = 0;
    } notice;
    juce::String suggestedProjectName;   // for "Save" after importing another DAW's project
    void saveProject (bool saveAs, std::function<void (bool)> done = {});
    void exportMixdown();
    void showAudioSettings();
    void showMessage (const juce::String& title, const juce::String& text);
};

} // namespace rs
