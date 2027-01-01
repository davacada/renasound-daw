#include "ScoreView.h"
#include "Theme.h"

namespace rs
{

namespace
{
    const juce::Colour paper { 0xfffbf8f1 };
    const juce::Colour ink   { 0xff1b1a18 };

    // key menu: id = fifths + 100 (major name / its relative minor)
    const char* const majorNames[15] = { "Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#" };
    const char* const minorNames[15] = { "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
    const int transposeValues[] = { 0, 2, 9, 7, 12, 14, 21, -12 };
    const char* const lengthNames[5] = { "1/1", "1/2", "1/4", "1/8", "1/16" };
    const double lengthBeats[5] = { 4.0, 2.0, 1.0, 0.5, 0.25 };

    // a canvas that draws nothing: lays the notes out so they can be clicked before the first paint
    struct NullCanvas : score::Canvas
    {
        void setColour (juce::Colour) override {}
        void fillPath (const juce::Path&) override {}
        void fillRect (juce::Rectangle<float>) override {}
        void line (float, float, float, float, float) override {}
        void text (const juce::String&, float, float, float, bool, bool, bool, int) override {}
    };
}

// ---- typing lyrics under the notes ----
class ScoreView::LyricEditor : public juce::TextEditor
{
public:
    explicit LyricEditor (ScoreView& o) : owner (o)
    {
        setJustification (juce::Justification::centred);
        setFont (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 15.0f, juce::Font::plain));
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::TextEditor::outlineColourId, theme::accent);
        setColour (juce::TextEditor::focusedOutlineColourId, theme::accent);
        setIndents (2, 1);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        // space / Tab: the next note; "-": a syllable of a longer word, then the next note;
        // Return: done; Escape: leave it as it was; shift+Tab: the note before
        if (owner.chordBeat >= 0)
        {
            // chord symbols: space / Tab the next slot, shift+Tab the one before, Return done
            if (k == juce::KeyPress::spaceKey || (k.getKeyCode() == juce::KeyPress::tabKey && ! k.getModifiers().isShiftDown()))
            { owner.commitChord (getText().trim(), 1); return true; }
            if (k.getKeyCode() == juce::KeyPress::tabKey) { owner.commitChord (getText().trim(), -1); return true; }
            if (k == juce::KeyPress::returnKey) { owner.commitChord (getText().trim(), 0); return true; }
            if (k == juce::KeyPress::escapeKey) { owner.chordBeat = -1; setVisible (false); owner.viewport.getViewedComponent()->grabKeyboardFocus(); return true; }
            return juce::TextEditor::keyPressed (k);
        }
        if (k == juce::KeyPress::spaceKey || (k.getKeyCode() == juce::KeyPress::tabKey && ! k.getModifiers().isShiftDown()))
        { owner.commitLyric (getText().trim(), 1); return true; }
        if (k.getKeyCode() == juce::KeyPress::tabKey) { owner.commitLyric (getText().trim(), -1); return true; }
        if (k.getTextCharacter() == '-') { owner.commitLyric (getText().trim() + "-", 1); return true; }
        if (k == juce::KeyPress::returnKey) { owner.commitLyric (getText().trim(), 0); return true; }
        if (k == juce::KeyPress::escapeKey) { owner.lyricNote = { -1, -1 }; setVisible (false); owner.viewport.getViewedComponent()->grabKeyboardFocus(); return true; }
        return juce::TextEditor::keyPressed (k);
    }
    void focusLost (FocusChangeType) override
    {
        if (isVisible() && owner.chordBeat >= 0) owner.commitChord (getText().trim(), 0);
        else if (isVisible() && owner.lyricNote.first >= 0) owner.commitLyric (getText().trim(), 0);
    }
    ScoreView& owner;
};

// ---- the music itself: an endless page as wide as the view ----
class ScoreView::Sheet : public juce::Component
{
public:
    explicit Sheet (ScoreView& o) : owner (o) { setWantsKeyboardFocus (true); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (paper);
        if (owner.engraver == nullptr)
        {
            g.setColour (ink.withAlpha (0.5f));
            g.setFont (theme::font (15.0f));
            g.drawText ("Select an instrument track (or one of its clips) to see its notes as sheet music.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        score::GraphicsCanvas canvas (g);
        owner.engraver->drawPage (canvas, 0, ink, owner.selectedIndices(), theme::accent.darker (0.15f));

        juce::Point<float> pt; float h = 0;
        if (owner.engraver->beatToPoint (owner.ctx.engine.getPositionBeats(), pt, h))
        {
            g.setColour (theme::accent.withAlpha (0.9f));
            g.fillRect (pt.x - 1.0f, pt.y, 2.0f, h);
        }

        // where a new note would go
        if (owner.tool == Tool::Add && hover.x >= 0)
        {
            int pitch = 0; double beat = 0;
            if (owner.engraver->pointToNote (hover, pitch, beat))
            {
                g.setColour (theme::accent.withAlpha (0.55f));
                g.fillEllipse (hover.x - 6, hover.y - 4.5f, 12, 9);
                g.setFont (theme::font (12.0f, true));
                g.drawText (juce::MidiMessage::getMidiNoteName (pitch, true, true, 4), (int) hover.x + 10, (int) hover.y - 22, 60, 16, juce::Justification::left);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        hover = e.position;
        if (owner.tool == Tool::Add) repaint();
        const bool overNote = owner.engraver != nullptr && owner.engraver->noteAt (e.position) >= 0;
        setMouseCursor (owner.tool == Tool::Chords ? juce::MouseCursor::IBeamCursor
                        : owner.tool == Tool::Add ? juce::MouseCursor::CrosshairCursor
                        : overNote ? (owner.tool == Tool::Lyrics ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::UpDownResizeCursor)
                        : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        dragging = false;
        dragOrigins.clear();
        if (owner.engraver == nullptr) return;
        const int n = owner.engraver->noteAt (e.position);

        if (owner.tool == Tool::Add)
        {
            if (! e.mods.isPopupMenu()) owner.addNoteAt (e.position);
            else if (n >= 0) { owner.selectOnly (n); owner.deleteSelection(); }   // right-click removes
            return;
        }
        if (owner.tool == Tool::Lyrics)
        {
            if (n >= 0) owner.editLyric (n);
            return;
        }
        if (owner.tool == Tool::Chords)
        {
            double beat = 0; juce::String shown; juce::Rectangle<float> area;
            if (owner.engraver->chordSlotAt (e.position, beat, shown, area)) owner.editChord (beat, shown, area);
            return;
        }
        if (n >= 0)
        {
            const auto ref = std::make_pair (owner.part.refs[(size_t) n].clipId, owner.part.refs[(size_t) n].index);
            if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                if (owner.selection.count (ref)) owner.selection.erase (ref); else owner.selection.insert (ref);
            }
            else if (! owner.selection.count (ref)) owner.selectOnly (n);
            for (auto& r : owner.selection)
                if (auto* mn = owner.noteFor ({ r.first, r.second })) dragOrigins.push_back ({ r, mn->pitch });
            if (! e.mods.isShiftDown()) owner.audition (owner.part.notes[(size_t) n].pitch);
            repaint();
        }
        else if (! e.mods.isShiftDown())
        {
            owner.selection.clear();
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (owner.tool != Tool::Select || dragOrigins.empty()) return;
        const float halfSpace = 7.5f / 2;
        const int steps = juce::roundToInt (-e.getDistanceFromDragStartY() / halfSpace);
        if (! dragging && steps == 0) return;
        if (! dragging) { owner.ctx.project.beginEdit(); dragging = true; }
        if (steps != lastSteps) { owner.moveSelectionBySteps (dragOrigins, steps); lastSteps = steps; }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging)
        {
            dragging = false; lastSteps = 0;
            if (! owner.selection.empty())
                if (auto* mn = owner.noteFor ({ owner.selection.begin()->first, owner.selection.begin()->second })) owner.audition (mn->pitch);
            return;
        }
        // a click on the music (not a note) moves the playhead there
        if (owner.engraver == nullptr || e.mouseWasDraggedSinceMouseDown() || owner.tool != Tool::Select) return;
        if (owner.engraver->noteAt (e.position) >= 0) return;
        const double beat = owner.engraver->pointToBeat (e.position);
        if (beat >= 0) owner.ctx.engine.setPositionBeats (beat);
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (owner.engraver == nullptr || owner.tool == Tool::Add) return;
        if (const int n = owner.engraver->noteAt (e.position); n >= 0) owner.editLyric (n);
    }

    bool keyPressed (const juce::KeyPress& k) override { return owner.keyPressed (k); }

    ScoreView& owner;
    juce::Point<float> hover { -1, -1 };
    bool dragging = false;
    int lastSteps = 0;
    std::vector<std::pair<std::pair<int, int>, int>> dragOrigins;   // (note, pitch when the drag began)
};

ScoreView::ScoreView (AppContext& c) : ctx (c)
{
    sheet = std::make_unique<Sheet> (*this);
    viewport.setViewedComponent (sheet.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    lyricEditor = std::make_unique<LyricEditor> (*this);
    sheet->addChildComponent (*lyricEditor);

    addAndMakeVisible (title);
    title.setFont (theme::font (14.0f, true));
    addAndMakeVisible (hint);
    hint.setFont (theme::font (12.0f));
    hint.setColour (juce::Label::textColourId, theme::textDim);

    addAndMakeVisible (pianoRollButton);
    pianoRollButton.setTooltip ("Back to the piano roll");
    pianoRollButton.onClick = [this] { if (onShowPianoRoll) onShowPianoRoll(); };

    addAndMakeVisible (printButton);
    printButton.setTooltip ("Make a PDF of this part (or every part) to print or send to other musicians");
    printButton.onClick = [this] { showPrintMenu(); };

    addAndMakeVisible (rhythm);
    rhythm.addItem ("Rhythm: 1/8", 4);
    rhythm.addItem ("Rhythm: 1/16", 2);
    rhythm.addItem ("Rhythm: 1/32", 1);
    rhythm.setTooltip ("The shortest straight note written: played notes are rounded to this grid (triplets are found by themselves)");
    rhythm.onChange = [this] { options().grid = rhythm.getSelectedId(); dirty = true; };

    addAndMakeVisible (clef);
    clef.addItem ("Clef: automatic", 1);
    clef.addItem ("Treble", 2);
    clef.addItem ("Bass", 3);
    clef.addItem ("Piano (both)", 4);
    clef.addItem ("Guitar (treble 8vb)", 5);
    clef.addItem ("Drums", 6);
    clef.onChange = [this] { options().clef = clef.getSelectedId() - 1; dirty = true; };

    addAndMakeVisible (key);
    key.addItem ("Key: automatic", 1);
    for (int f = -7; f <= 7; ++f)
        key.addItem (juce::String (majorNames[f + 7]) + " major / " + minorNames[f + 7] + " minor"
                     + (f == 0 ? juce::String() : "  (" + juce::String (std::abs (f)) + (f > 0 ? juce::String (" #") : juce::String (" b")) + ")"), f + 100);
    key.onChange = [this] { options().key = key.getSelectedId() == 1 ? 99 : key.getSelectedId() - 100; dirty = true; };

    addAndMakeVisible (transpose);
    for (int i = 0; i < (int) std::size (transposeValues); ++i)
        transpose.addItem (transposeValues[i] == -12 ? juce::String ("Octave down") : score::transposeName (transposeValues[i]), i + 1);
    transpose.setTooltip ("Write the part for a transposing instrument (a Bb trumpet reads a tone higher than it sounds)");
    transpose.onChange = [this] { options().transpose = transposeValues[transpose.getSelectedId() - 1]; dirty = true; };

    addAndMakeVisible (swing);
    swing.addItem ("Swing: automatic", 3);
    swing.addItem ("Straight", 1);
    swing.addItem ("Swing", 2);
    swing.setTooltip ("Swung eighths (long-short) are written as plain eighths with \"Swing\" on top");
    swing.onChange = [this] { options().swing = swing.getSelectedId() - 1; dirty = true; };

    addAndMakeVisible (showButton);
    showButton.setTooltip ("What the score shows: triplets, dynamics, articulations, slurs, chord symbols, lyrics");
    showButton.onClick = [this] { showOptionsMenu(); };

    // tools
    for (auto* b : { &selectTool, &addTool, &lyricsTool, &chordsTool })
    {
        addAndMakeVisible (*b);
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, theme::accent.withAlpha (0.85f));
    }
    selectTool.setTooltip ("Select notes: drag them up or down the staff, arrows move by a semitone (shift: octave), Delete removes");
    addTool.setTooltip ("Click on the staff to write a note of the length chosen next to it");
    lyricsTool.setTooltip ("Click a note and type its syllable. Space or Tab goes to the next note, \"-\" splits a word across notes");
    selectTool.onClick = [this] { setTool (Tool::Select); };
    addTool.onClick = [this] { setTool (Tool::Add); };
    lyricsTool.onClick = [this] { setTool (Tool::Lyrics); };
    chordsTool.setTooltip ("Click above the staff and type a chord symbol (Am7, F/C ...). Space or Tab goes to the next slot; \"-\" hides one; empty brings back the one RENASOUND found");
    chordsTool.onClick = [this] { setTool (Tool::Chords); };
    for (auto* b : { &staccatoButton, &accentButton, &slurButton }) addAndMakeVisible (*b);
    staccatoButton.setTooltip ("Staccato on / off for the selected notes (plays them short)");
    accentButton.setTooltip ("Accent on / off for the selected notes (plays them harder)");
    slurButton.setTooltip ("Slur the selected notes (plays them legato), or take the slur off");
    staccatoButton.onClick = [this] { toggleStaccato(); };
    accentButton.onClick = [this] { toggleAccent(); };
    slurButton.onClick = [this] { toggleSlur(); };
    for (int i = 0; i < 5; ++i)
    {
        auto& b = lengthButtons[i];
        b.setButtonText (lengthNames[i]);
        b.setColour (juce::TextButton::buttonOnColourId, theme::accent.withAlpha (0.6f));
        b.setTooltip ("Length of the notes you add");
        b.onClick = [this, i] { addLength = i; setTool (Tool::Add); };
        addAndMakeVisible (b);
    }
    addAndMakeVisible (dottedButton);
    dottedButton.setClickingTogglesState (true);
    dottedButton.setColour (juce::TextButton::buttonOnColourId, theme::accent.withAlpha (0.6f));
    dottedButton.setTooltip ("Dotted: half as long again");

    // top bar: Notes / Score, like the piano roll
    pianoRollButton.setButtonText ("Notes");
    pianoRollButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    addAndMakeVisible (scoreOnButton);
    scoreOnButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    scoreOnButton.setToggleState (true, juce::dontSendNotification);
    scoreOnButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    scoreOnButton.setColour (juce::TextButton::textColourOnId, theme::inkOn (theme::accent));

    // the side panel
    auto& note = inspector.add ("Adding notes");
    inspector.addRow (note, { { &lengthButtons[0], 0 }, { &lengthButtons[1], 0 }, { &lengthButtons[2], 0 }, { &lengthButtons[3], 0 }, { &lengthButtons[4], 0 } });
    inspector.addRow (note, { { &dottedButton, 0 } });
    auto& marks = inspector.add ("Marks");
    inspector.addRow (marks, { { &staccatoButton, 0 }, { &accentButton, 0 }, { &slurButton, 0 } });
    auto& sc = inspector.add ("Score");
    inspector.addRow (sc, { { &rhythm, 0 } }, "Rhythm");
    inspector.addRow (sc, { { &swing, 0 } }, "Swing");
    inspector.addRow (sc, { { &clef, 0 } }, "Clef");
    inspector.addRow (sc, { { &key, 0 } }, "Key");
    inspector.addRow (sc, { { &transpose, 0 } }, "Written");
    inspector.addRow (sc, { { &showButton, 0 } });
    auto& print = inspector.add ("Print");
    inspector.addRow (print, { { &printButton, 0 } });
    auto& tips = inspector.add ("How to");
    inspector.addRow (tips, { { &hint, 0 } }, {}, 64);
    hint.setJustificationType (juce::Justification::topLeft);
    hint.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (sidePanel);
    addAndMakeVisible (inspectorToggle);
    inspectorToggle.onClick = [this] { resized(); };

    ctx.project.addChangeListener (this);
    setWantsKeyboardFocus (true);
    setTool (Tool::Select);
    startTimerHz (20);
}

ScoreView::~ScoreView()
{
    ctx.project.removeChangeListener (this);
}

score::Options& ScoreView::options() { return optionsByTrack[trackId]; }

void ScoreView::showTrack (int id)
{
    if (id != trackId) { trackId = id; dirty = true; selection.clear(); viewport.setViewPosition (0, 0); }
    refreshControls();
}

void ScoreView::refreshControls()
{
    auto& o = options();
    rhythm.setSelectedId (o.grid, juce::dontSendNotification);
    clef.setSelectedId (o.clef + 1, juce::dontSendNotification);
    key.setSelectedId (o.key == 99 ? 1 : o.key + 100, juce::dontSendNotification);
    for (int i = 0; i < (int) std::size (transposeValues); ++i)
        if (transposeValues[i] == o.transpose) transpose.setSelectedId (i + 1, juce::dontSendNotification);
    swing.setSelectedId (o.swing + 1, juce::dontSendNotification);
}

void ScoreView::setTool (Tool t)
{
    tool = t;
    selectTool.setToggleState (t == Tool::Select, juce::dontSendNotification);
    addTool.setToggleState (t == Tool::Add, juce::dontSendNotification);
    lyricsTool.setToggleState (t == Tool::Lyrics, juce::dontSendNotification);
    chordsTool.setToggleState (t == Tool::Chords, juce::dontSendNotification);
    for (int i = 0; i < 5; ++i) lengthButtons[i].setToggleState (t == Tool::Add && i == addLength, juce::dontSendNotification);
    hint.setText (t == Tool::Chords ? "Click above the staff and type a chord. Space / Tab: next. \"-\" hides one."
                : t == Tool::Add    ? "Click on the staff to write a note. Right-click a note to remove it."
                : t == Tool::Lyrics ? "Click a note, type, then space / Tab for the next note (\"-\" splits a word)."
                                    : "Drag notes up or down. Arrows: semitone (shift: octave). Delete removes. Double-click: lyric.",
                  juce::dontSendNotification);
    if (lyricEditor != nullptr && lyricEditor->isVisible())
    {
        if (chordBeat >= 0 && t != Tool::Chords) commitChord (lyricEditor->getText().trim(), 0);
        else if (lyricNote.first >= 0 && t != Tool::Lyrics) commitLyric (lyricEditor->getText().trim(), 0);
    }
    sheet->repaint();
}

juce::String ScoreView::songTitle() const
{
    if (ctx.project.song.title.isNotEmpty()) return ctx.project.song.title;
    if (ctx.project.file != juce::File()) return ctx.project.file.getFileNameWithoutExtension();
    if (fallbackTitle) if (auto t = fallbackTitle(); t.isNotEmpty()) return t;
    return "Untitled";
}

juce::String ScoreView::songSubtitle() const
{
    const auto& s = ctx.project.song;
    if (s.writers.isNotEmpty()) return "Music by " + s.writers;
    if (s.artist.isNotEmpty()) return s.artist;
    return {};
}

void ScoreView::rebuild()
{
    dirty = false;
    auto t = ctx.project.findTrack (trackId);
    if (t == nullptr || t->type != Track::Type::Instrument)
    {
        engraver.reset();
        part = {};
        title.setText ("Score", juce::dontSendNotification);
        sheet->setSize (viewport.getMaximumVisibleWidth(), viewport.getHeight());
        sheet->repaint();
        return;
    }
    part = score::partForTrack (ctx.project, *t);
    engraver = std::make_unique<score::Engraver> (part, options(), ctx.project.beatsPerBar, ctx.project.bpm, ctx.project.getEndBeat());
    engraver->setHarmony (harmonyNotes(), ctx.project.chordSymbols);
    score::Engraver::PageSpec spec;
    spec.width = (float) juce::jmax (520, viewport.getMaximumVisibleWidth());
    spec.height = 0;
    spec.margin = 28;
    spec.staffSpace = 7.5f;
    spec.title = songTitle();
    spec.subtitle = songSubtitle();
    spec.footer = false;
    engraver->layout (spec);
    NullCanvas nc;
    engraver->drawPage (nc, 0, ink);   // (so the notes can be clicked straight away)
    sheet->setSize ((int) spec.width, juce::jmax (viewport.getHeight(), (int) engraver->pageHeight (0)));
    sheet->repaint();

    // drop selected notes that no longer exist
    for (auto it = selection.begin(); it != selection.end();)
        if (noteFor ({ it->first, it->second }) == nullptr) it = selection.erase (it); else ++it;

    static const char* clefNames[] = { "", "treble", "bass", "piano", "guitar", "drums" };
    juce::String info = t->name + "  -  " + clefNames[juce::jlimit (0, 5, engraver->clefUsed())] + " clef";
    if (engraver->clefUsed() != 5)
    {
        const int f = engraver->keyFifths();
        info << ", " << majorNames[f + 7] << " major / " << minorNames[f + 7] << " minor";
    }
    if (engraver->swingUsed()) info << ", swing";
    title.setText (info, juce::dontSendNotification);
}

void ScoreView::resized()
{
    auto r = getLocalBounds();
    // top bar (Editor layout B): the part | tools | Notes / Score | side panel
    auto bar = r.removeFromTop (36).reduced (8, 5);
    inspectorToggle.setBounds (bar.removeFromRight (30).withSizeKeepingCentre (30, 24)); bar.removeFromRight (10);
    scoreOnButton.setBounds (bar.removeFromRight (64));
    pianoRollButton.setBounds (bar.removeFromRight (64)); bar.removeFromRight (14);
    chordsTool.setBounds (bar.removeFromRight (66)); bar.removeFromRight (4);
    lyricsTool.setBounds (bar.removeFromRight (64)); bar.removeFromRight (4);
    addTool.setBounds (bar.removeFromRight (86)); bar.removeFromRight (4);
    selectTool.setBounds (bar.removeFromRight (70)); bar.removeFromRight (10);
    title.setBounds (bar);

    const bool side = inspectorToggle.getToggleState() && getWidth() > 700;
    sidePanel.setVisible (side);
    if (side) sidePanel.setBounds (r.removeFromRight (EditorInspector::preferredWidth));
    viewport.setBounds (r);
    dirty = true;
}

void ScoreView::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
}

void ScoreView::changeListenerCallback (juce::ChangeBroadcaster*) { dirty = true; }

void ScoreView::timerCallback()
{
    if (! isShowing()) return;
    if (dirty && ! sheet->dragging) rebuild();

    const double beat = ctx.engine.getPositionBeats();
    if (std::abs (beat - lastPlayhead) > 1.0e-4)
    {
        lastPlayhead = beat;
        sheet->repaint();
        juce::Point<float> pt; float h = 0;
        if (engraver != nullptr && ctx.engine.isPlaying() && engraver->beatToPoint (beat, pt, h))
        {
            const int top = viewport.getViewPositionY(), vh = viewport.getViewHeight();
            if (pt.y < top || pt.y + h > top + vh)
                viewport.setViewPosition (0, juce::jmax (0, (int) pt.y - 20));
        }
    }
}

// ---- editing ------------------------------------------------------------------
MidiNote* ScoreView::noteFor (const score::NoteRef& r) const
{
    auto c = ctx.project.findClip (r.clipId);
    if (c == nullptr || r.index < 0 || r.index >= (int) c->notes.size()) return nullptr;
    return &c->notes[(size_t) r.index];
}

int ScoreView::indexOf (const std::pair<int, int>& ref) const
{
    for (int i = 0; i < (int) part.refs.size(); ++i)
        if (part.refs[(size_t) i].clipId == ref.first && part.refs[(size_t) i].index == ref.second) return i;
    return -1;
}

std::set<int> ScoreView::selectedIndices() const
{
    std::set<int> out;
    for (auto& r : selection) if (const int i = indexOf (r); i >= 0) out.insert (i);
    return out;
}

void ScoreView::selectOnly (int i)
{
    selection.clear();
    if (i >= 0 && i < (int) part.refs.size()) selection.insert ({ part.refs[(size_t) i].clipId, part.refs[(size_t) i].index });
    sheet->repaint();
}

double ScoreView::addLengthBeats() const
{
    return lengthBeats[addLength] * (dottedButton.getToggleState() ? 1.5 : 1.0);
}

void ScoreView::audition (int pitch)
{
    ctx.engine.liveInputTrackId = trackId;
    ctx.engine.keyboardState.noteOn (1, pitch, 0.75f);
    auto* ks = &ctx.engine.keyboardState;
    juce::Timer::callAfterDelay (280, [ks, pitch] { ks->noteOff (1, pitch, 0.0f); });
}

void ScoreView::addNoteAt (juce::Point<float> p)
{
    if (engraver == nullptr) return;
    int pitch = 60; double beat = 0;
    if (! engraver->pointToNote (p, pitch, beat)) return;
    // a new note lands on its own rhythm: quarters on the beat, eighths on the half beat ...
    const double unit = std::min (1.0, lengthBeats[addLength]);
    const double barStartBeat = std::floor (beat / ctx.project.beatsPerBar + 1.0e-9) * ctx.project.beatsPerBar;
    beat = barStartBeat + std::min (std::round ((beat - barStartBeat) / unit) * unit, ctx.project.beatsPerBar - unit);
    auto t = ctx.project.findTrack (trackId);
    if (t == nullptr) return;

    // into the clip that covers that beat, or a new clip for the bar
    ClipPtr target;
    for (auto& c : t->clips)
        if (c->type == Clip::Type::Midi && beat >= c->startBeat - 1.0e-9 && beat < c->startBeat + c->lengthBeats - 1.0e-9) target = c;
    ctx.project.beginEdit();
    if (target == nullptr)
    {
        const double barStart = std::floor (beat / ctx.project.beatsPerBar) * ctx.project.beatsPerBar;
        target = ctx.project.addMidiClip (trackId, barStart, ctx.project.beatsPerBar);
        if (target == nullptr) return;
    }
    MidiNote n;
    n.pitch = pitch;
    n.start = beat - target->startBeat;
    n.length = addLengthBeats();
    n.velocity = 0.75f;
    {
        const juce::ScopedLock sl (ctx.project.lock);
        target->notes.push_back (n);
        if (n.start + n.length > target->lengthBeats)   // the clip grows to hold it, a bar at a time
            target->lengthBeats = std::ceil ((n.start + n.length) / ctx.project.beatsPerBar) * ctx.project.beatsPerBar;
    }
    selection = { { target->id, (int) target->notes.size() - 1 } };
    ctx.project.changed();
    audition (pitch);
    rebuild();
}

void ScoreView::transposeSelection (int semitones)
{
    if (selection.empty()) return;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (auto& r : selection)
            if (auto* n = noteFor ({ r.first, r.second })) n->pitch = juce::jlimit (0, 127, n->pitch + semitones);
    }
    ctx.project.changed();
    if (auto* n = noteFor ({ selection.begin()->first, selection.begin()->second })) audition (n->pitch);
    rebuild();
}

void ScoreView::moveSelectionBySteps (const std::vector<std::pair<std::pair<int, int>, int>>& originals, int steps)
{
    if (engraver == nullptr) return;
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (auto& [ref, pitch] : originals)
            if (auto* n = noteFor ({ ref.first, ref.second })) n->pitch = engraver->movePitchBySteps (pitch, steps);
    }
    ctx.project.changed();
    rebuild();
}

void ScoreView::deleteSelection()
{
    if (selection.empty()) return;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        // per clip, highest index first so the others stay valid
        std::map<int, std::vector<int>, std::less<int>> byClip;
        for (auto& r : selection) byClip[r.first].push_back (r.second);
        for (auto& [clipId, idx] : byClip)
            if (auto c = ctx.project.findClip (clipId))
            {
                std::sort (idx.rbegin(), idx.rend());
                for (int i : idx) if (i >= 0 && i < (int) c->notes.size()) c->notes.erase (c->notes.begin() + i);
            }
    }
    selection.clear();
    ctx.project.changed();
    rebuild();
}

bool ScoreView::keyPressed (const juce::KeyPress& k)
{
    if (lyricEditor->isVisible()) return false;
    const auto code = k.getKeyCode();
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) { deleteSelection(); return true; }
    if (code == juce::KeyPress::upKey)   { transposeSelection (k.getModifiers().isShiftDown() ? 12 : 1); return true; }
    if (code == juce::KeyPress::downKey) { transposeSelection (k.getModifiers().isShiftDown() ? -12 : -1); return true; }
    if (code == juce::KeyPress::escapeKey) { selection.clear(); setTool (Tool::Select); return true; }
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        // the note before / after the selected one
        auto sel = selectedIndices();
        if (part.notes.empty()) return true;
        int i = sel.empty() ? 0 : (code == juce::KeyPress::rightKey ? *sel.rbegin() + 1 : *sel.begin() - 1);
        i = juce::jlimit (0, (int) part.notes.size() - 1, i);
        selectOnly (i);
        audition (part.notes[(size_t) i].pitch);
        return true;
    }
    // 1-5 pick the length of added notes, "." dotted, N add tool, L lyrics
    const auto ch = k.getTextCharacter();
    if (ch >= '1' && ch <= '5') { addLength = ch - '1'; setTool (Tool::Add); return true; }
    if (ch == '.') { dottedButton.setToggleState (! dottedButton.getToggleState(), juce::dontSendNotification); return true; }
    if (ch == 'n' || ch == 'N') { setTool (Tool::Add); return true; }
    if (ch == 'l' || ch == 'L') { if (! selection.empty()) editLyric (*selectedIndices().begin()); else setTool (Tool::Lyrics); return true; }
    if (ch == 's' || ch == 'S') { setTool (Tool::Select); return true; }
    return false;
}

// ---- lyrics -------------------------------------------------------------------
void ScoreView::editLyric (int i)
{
    if (engraver == nullptr || i < 0 || i >= (int) part.notes.size()) return;
    // the top note of a chord carries the syllable
    for (int j = i + 1; j < (int) part.notes.size() && std::abs (part.notes[(size_t) j].start - part.notes[(size_t) i].start) < 1.0e-6; ++j) i = j;
    juce::Rectangle<float> head; float baseline = 0;
    if (! engraver->notePosition (i, head, baseline)) return;
    lyricNote = { part.refs[(size_t) i].clipId, part.refs[(size_t) i].index };
    selection = { lyricNote };
    if (tool != Tool::Lyrics) setTool (Tool::Lyrics);
    auto* n = noteFor ({ lyricNote.first, lyricNote.second });
    lyricEditor->setText (n != nullptr ? n->lyric.trimCharactersAtEnd ("-") : juce::String(), false);
    const int w = 90;
    lyricEditor->setBounds ((int) head.getCentreX() - w / 2, (int) baseline - 17, w, 23);
    lyricEditor->setVisible (true);
    lyricEditor->grabKeyboardFocus();
    lyricEditor->selectAll();
    viewport.setViewPosition (viewport.getViewPositionX(), juce::jlimit (0, juce::jmax (0, sheet->getHeight() - viewport.getViewHeight()),
                              juce::jmax (viewport.getViewPositionY(), (int) baseline + 40 - viewport.getViewHeight())));
    sheet->repaint();
}

void ScoreView::commitLyric (const juce::String& text, int moveBy)
{
    const auto ref = lyricNote;
    lyricNote = { -1, -1 };
    lyricEditor->setVisible (false);
    if (auto* n = noteFor ({ ref.first, ref.second }))
    {
        if (n->lyric != text)
        {
            ctx.project.beginEdit();
            { const juce::ScopedLock sl (ctx.project.lock); n->lyric = text; }
            ctx.project.changed();
            rebuild();
        }
    }
    if (moveBy == 0) { sheet->grabKeyboardFocus(); return; }

    // the next (or previous) note in time: the top note of the next chord
    int i = indexOf (ref);
    if (i < 0) return;
    const double t0 = part.notes[(size_t) i].start;
    int target = -1;
    if (moveBy > 0)
    {
        for (int j = 0; j < (int) part.notes.size(); ++j)
            if (part.notes[(size_t) j].start > t0 + 1.0e-6) { target = j; break; }
    }
    else
    {
        for (int j = (int) part.notes.size() - 1; j >= 0; --j)
            if (part.notes[(size_t) j].start < t0 - 1.0e-6) { target = j; break; }
        if (target >= 0)   // the first note of that chord: editLyric moves to its top
            while (target > 0 && std::abs (part.notes[(size_t) target - 1].start - part.notes[(size_t) target].start) < 1.0e-6) --target;
    }
    if (target >= 0) editLyric (target);
    else sheet->grabKeyboardFocus();
}

// ---- what the score shows ---------------------------------------------------------
void ScoreView::showOptionsMenu()
{
    auto& o = options();
    juce::PopupMenu m;
    m.addItem (1, "Triplets", true, o.triplets);
    m.addItem (2, "Dynamics (pp - ff, hairpins)", true, o.dynamics);
    m.addItem (3, "Articulations (staccato, accents)", true, o.articulations);
    m.addItem (4, "Slurs", true, o.slurs);
    m.addItem (5, "Chord symbols", true, o.chords);
    m.addItem (6, "Lyrics", true, o.lyrics);
    m.addItem (7, "Multi-bar rests", true, o.multiRests);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&showButton), [this] (int r)
    {
        auto& op = options();
        switch (r)
        {
            case 1: op.triplets = ! op.triplets; break;
            case 2: op.dynamics = ! op.dynamics; break;
            case 3: op.articulations = ! op.articulations; break;
            case 4: op.slurs = ! op.slurs; break;
            case 5: op.chords = ! op.chords; break;
            case 6: op.lyrics = ! op.lyrics; break;
            case 7: op.multiRests = ! op.multiRests; break;
            default: return;
        }
        dirty = true;
    });
}

std::vector<MidiNote> ScoreView::harmonyNotes() const
{
    std::vector<MidiNote> out;
    for (auto& t : ctx.project.tracks)
    {
        if (t->type != Track::Type::Instrument || t->mute) continue;
        const auto p = score::partForTrack (ctx.project, *t);
        if (p.drums) continue;
        out.insert (out.end(), p.notes.begin(), p.notes.end());
    }
    return out;
}

// ---- articulations: set by changing how the notes are played --------------------
double ScoreView::gapAfter (int i) const
{
    const double t0 = part.notes[(size_t) i].start;
    for (auto& n : part.notes) if (n.start > t0 + 1.0e-3) return n.start - t0;
    return 1.0;
}

void ScoreView::toggleStaccato()
{
    const auto sel = selectedIndices();
    if (sel.empty() || engraver == nullptr) { if (notify) notify ("Select some notes first (Select tool)."); return; }
    bool allOn = true;
    for (int i : sel) if (! (engraver->marks (i) & score::Engraver::staccato)) allOn = false;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (int i : sel)
            if (auto* n = noteFor (part.refs[(size_t) i]))
            {
                const double gap = std::min (1.0, gapAfter (i));
                n->length = allOn ? gap * 0.95 : std::max (0.06, std::min (n->length, gap * 0.3));
            }
    }
    ctx.project.changed();
    rebuild();
}

void ScoreView::toggleAccent()
{
    const auto sel = selectedIndices();
    if (sel.empty() || engraver == nullptr) { if (notify) notify ("Select some notes first (Select tool)."); return; }
    bool allOn = true;
    for (int i : sel) if (! (engraver->marks (i) & score::Engraver::accent)) allOn = false;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (int i : sel)
        {
            // how hard the neighbours are played
            float sum = 0; int count = 0;
            for (int j = 0; j < (int) part.notes.size(); ++j)
                if (! sel.count (j) && std::abs (part.notes[(size_t) j].start - part.notes[(size_t) i].start) <= 2.0) { sum += part.notes[(size_t) j].velocity; ++count; }
            const float around = count > 0 ? sum / count : 0.65f;
            if (auto* n = noteFor (part.refs[(size_t) i]))
                n->velocity = allOn ? around : juce::jlimit (0.0f, 1.0f, std::max (around + 0.3f, 0.8f));
        }
    }
    ctx.project.changed();
    rebuild();
}

void ScoreView::toggleSlur()
{
    const auto sel = selectedIndices();
    if (sel.size() < 3 || engraver == nullptr) { if (notify) notify ("Select three or more notes in a row to slur them."); return; }
    bool allOn = true;
    for (int i : sel) if (! (engraver->marks (i) & score::Engraver::slurred)) allOn = false;
    std::vector<int> order (sel.begin(), sel.end());
    std::sort (order.begin(), order.end(), [this] (int a, int b) { return part.notes[(size_t) a].start < part.notes[(size_t) b].start; });
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (size_t k = 0; k + 1 < order.size(); ++k)
        {
            const double next = part.notes[(size_t) order[k + 1]].start - part.notes[(size_t) order[k]].start;
            if (next <= 1.0e-3) continue;
            if (auto* n = noteFor (part.refs[(size_t) order[k]]))
                n->length = allOn ? next * 0.75 : next + 0.02;   // legato: held into the next note
        }
    }
    ctx.project.changed();
    rebuild();
}

// ---- chord symbols ---------------------------------------------------------------
void ScoreView::editChord (double beat, const juce::String& shown, juce::Rectangle<float> area)
{
    if (lyricEditor->isVisible() && lyricNote.first >= 0) commitLyric (lyricEditor->getText().trim(), 0);
    chordBeat = beat;
    lyricEditor->setText (shown, false);
    lyricEditor->setBounds (area.toNearestInt().withSizeKeepingCentre (juce::jmax (80, area.toNearestInt().getWidth()), 24));
    lyricEditor->setVisible (true);
    lyricEditor->grabKeyboardFocus();
    lyricEditor->selectAll();
    sheet->repaint();
}

void ScoreView::commitChord (const juce::String& typedText, int moveBy)
{
    const double beat = chordBeat;
    chordBeat = -1;
    lyricEditor->setVisible (false);
    if (beat < 0 || engraver == nullptr) return;

    // typed for the part as written: store it at concert pitch
    const bool flats = engraver->keyFifths() < 0;
    juce::String text = typedText.removeCharacters (" ");
    if (text.isNotEmpty() && text != "-") text = score::transposeChordSymbol (text, -options().transpose, flats);

    auto it = ctx.project.chordSymbols.find (beat);
    const juce::String before = it != ctx.project.chordSymbols.end() ? it->second : juce::String();
    if (text != before)
    {
        ctx.project.beginEdit();
        {
            const juce::ScopedLock sl (ctx.project.lock);
            if (text.isEmpty()) ctx.project.chordSymbols.erase (beat);   // empty: back to the one found from the notes
            else ctx.project.chordSymbols[beat] = text;
        }
        ctx.project.changed();
        rebuild();
    }
    if (moveBy == 0) { sheet->grabKeyboardFocus(); return; }

    // the next / previous slot: find where it is drawn by asking the layout at the slot's beat
    const double next = beat + moveBy * engraver->chordStep();
    juce::Point<float> pt; float h = 0;
    if (next >= 0 && engraver->beatToPoint (next + 1.0e-4, pt, h))
    {
        double b2 = 0; juce::String shown; juce::Rectangle<float> area;
        if (engraver->chordSlotAt ({ pt.x + 1.0f, pt.y }, b2, shown, area) && std::abs (b2 - next) < 1.0e-6)
        { editChord (b2, shown, area); return; }
    }
    sheet->grabKeyboardFocus();
}

// ---- printing ----------------------------------------------------------------
bool ScoreView::savePdf (const juce::File& file, const std::vector<int>& trackIds, bool letter, juce::String& error)
{
    score::PdfDocument pdf (letter ? 612.0f : 595.28f, letter ? 792.0f : 841.89f);
    const auto harmony = harmonyNotes();
    int parts = 0;
    for (int id : trackIds)
    {
        auto t = ctx.project.findTrack (id);
        if (t == nullptr || t->type != Track::Type::Instrument) continue;
        const auto part = score::partForTrack (ctx.project, *t);
        if (part.notes.empty() && trackIds.size() > 1) continue;
        auto opts = optionsByTrack.count (id) ? optionsByTrack[id] : score::Options();
        score::Engraver eng (part, opts, ctx.project.beatsPerBar, ctx.project.bpm, ctx.project.getEndBeat());
        eng.setHarmony (harmony, ctx.project.chordSymbols);
        score::Engraver::PageSpec spec;
        spec.width = pdf.width(); spec.height = pdf.height();
        spec.title = songTitle(); spec.subtitle = songSubtitle();
        eng.layout (spec);
        for (int p = 0; p < eng.numPages(); ++p) eng.drawPage (pdf.newPage(), p, juce::Colours::black);
        ++parts;
    }
    if (parts == 0) { error = "There are no notes to print."; return false; }
    if (! pdf.save (file, songTitle())) { error = "Couldn't write " + file.getFullPathName(); return false; }
    return true;
}

void ScoreView::showPrintMenu()
{
    auto t = ctx.project.findTrack (trackId);
    std::vector<int> all;
    for (auto& tr : ctx.project.tracks)
        if (tr->type == Track::Type::Instrument && ! score::partForTrack (ctx.project, *tr).notes.empty()) all.push_back (tr->id);

    juce::PopupMenu m;
    m.addSectionHeader ("Make a PDF to print or share");
    if (t != nullptr && t->type == Track::Type::Instrument) m.addItem (1, "This part: " + t->name + " (A4)");
    if (t != nullptr && t->type == Track::Type::Instrument) m.addItem (2, "This part: " + t->name + " (US Letter)");
    m.addSeparator();
    m.addItem (3, "All " + juce::String ((int) all.size()) + " parts, each on its own pages (A4)", ! all.empty());
    m.addItem (4, "All " + juce::String ((int) all.size()) + " parts, each on its own pages (US Letter)", ! all.empty());

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&printButton), [this, all] (int r)
    {
        if (r <= 0) return;
        std::vector<int> ids = r <= 2 ? std::vector<int> { trackId } : all;
        const bool letter = r == 2 || r == 4;
        juce::String name = songTitle();
        if (r <= 2) if (auto tr = ctx.project.findTrack (trackId)) name << " - " << tr->name;
        auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (name) + ".pdf");
        chooser = std::make_unique<juce::FileChooser> ("Save the sheet music as a PDF", start, "*.pdf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, ids, letter] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (! f.hasFileExtension ("pdf")) f = f.withFileExtension ("pdf");
            juce::String error;
            if (! savePdf (f, ids, letter, error)) { if (notify) notify ("Couldn't make the PDF: " + error); return; }
            // open it: Preview / the PDF viewer prints it
            f.startAsProcess();
            if (notify) notify ("Saved \"" + f.getFileName() + "\" and opened it: print it from there, or send it to the band.");
        });
    });
}

} // namespace rs
