#pragma once
#include "AppContext.h"
#include "../Score.h"
#include "EditorInspector.h"

namespace rs
{

// =============================================================================
//  The selected track as sheet music, in the editor
//    Select: click a note (shift for more), drag it up / down the staff,
//            arrows move by a semitone (shift: an octave), Delete removes
//    Add notes: click on the staff to write a note of the chosen length
//    Lyrics: click a note and type; space, Tab or "-" goes to the next note
//  Prints parts as PDF.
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
    bool keyPressed (const juce::KeyPress&) override;

    // print / save as PDF: these tracks, one part after another
    bool savePdf (const juce::File&, const std::vector<int>& trackIds, bool letter, juce::String& error);

private:
    class Sheet;
    class LyricEditor;
    enum class Tool { Select, Add, Lyrics, Chords };

    AppContext& ctx;
    int trackId = -1;
    std::map<int, score::Options> optionsByTrack;
    std::unique_ptr<score::Engraver> engraver;
    score::Part part;                                   // what the engraver shows (with where each note lives)
    std::set<std::pair<int, int>> selection;            // (clip id, note index)
    std::unique_ptr<Sheet> sheet;
    std::unique_ptr<LyricEditor> lyricEditor;
    juce::Viewport viewport;
    juce::Label title, hint;
    juce::TextButton pianoRollButton { "Piano roll" }, printButton { "Print / PDF..." };
    juce::ComboBox rhythm, clef, key, transpose, swing;
    juce::TextButton selectTool { "Select" }, addTool { "Add notes" }, lyricsTool { "Lyrics" }, chordsTool { "Chords" };
    juce::TextButton staccatoButton { "Staccato" }, accentButton { "Accent" }, slurButton { "Slur" }, showButton { "Show..." };
    juce::TextButton lengthButtons[5], dottedButton { "dotted" };
    juce::TextButton scoreOnButton { "Score" };
    EditorSidePanel sidePanel;              // Editor layout B: note, marks, the score's settings, print
    EditorInspector& inspector = sidePanel.inspector;
    InspectorToggle inspectorToggle;
    Tool tool = Tool::Select;
    int addLength = 2;            // index into lengthButtons: whole, half, quarter, eighth, sixteenth
    bool dirty = true;
    double lastPlayhead = -1;
    std::unique_ptr<juce::FileChooser> chooser;

    score::Options& options();
    void rebuild();
    void refreshControls();
    void setTool (Tool);
    void showPrintMenu();
    juce::String songTitle() const;
    juce::String songSubtitle() const;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    // editing
    std::set<int> selectedIndices() const;              // into part.notes
    MidiNote* noteFor (const score::NoteRef&) const;
    int indexOf (const std::pair<int, int>&) const;
    void selectOnly (int partIndex);
    void addNoteAt (juce::Point<float>);
    void transposeSelection (int semitones);
    void moveSelectionBySteps (const std::vector<std::pair<std::pair<int, int>, int>>& originals, int steps);
    void deleteSelection();
    void audition (int pitch);
    void editLyric (int partIndex);
    void commitLyric (const juce::String& text, int moveBy);
    std::pair<int, int> lyricNote { -1, -1 };
    double chordBeat = -1;                  // the chord symbol being typed (song beat), -1 = none
    void editChord (double beat, const juce::String& shown, juce::Rectangle<float> area);
    void commitChord (const juce::String& text, int moveBy);
    void showOptionsMenu();
    std::vector<MidiNote> harmonyNotes() const;   // every pitched track's notes (for chord symbols)
    void toggleStaccato();
    void toggleAccent();
    void toggleSlur();
    double gapAfter (int partIndex) const;  // beats to the next note starting after this one
    double addLengthBeats() const;
};

} // namespace rs
