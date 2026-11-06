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
}

// the music itself: an endless page as wide as the view
class ScoreView::Sheet : public juce::Component
{
public:
    explicit Sheet (ScoreView& o) : owner (o) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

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
        owner.engraver->drawPage (canvas, 0, ink);

        // the playhead
        juce::Point<float> pt; float h = 0;
        if (owner.engraver->beatToPoint (owner.ctx.engine.getPositionBeats(), pt, h))
        {
            g.setColour (theme::accent.withAlpha (0.9f));
            g.fillRect (pt.x - 1.0f, pt.y, 2.0f, h);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // a click on the music moves the playhead there
        if (owner.engraver == nullptr || e.mouseWasDraggedSinceMouseDown()) return;
        const double beat = owner.engraver->pointToBeat (e.position);
        if (beat >= 0) owner.ctx.engine.setPositionBeats (beat);
        repaint();
    }

    ScoreView& owner;
};

ScoreView::ScoreView (AppContext& c) : ctx (c)
{
    sheet = std::make_unique<Sheet> (*this);
    viewport.setViewedComponent (sheet.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    addAndMakeVisible (title);
    title.setFont (theme::font (14.0f, true));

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
    rhythm.setTooltip ("The shortest note written: played notes are rounded to this grid");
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

    ctx.project.addChangeListener (this);
    startTimerHz (20);
}

ScoreView::~ScoreView()
{
    ctx.project.removeChangeListener (this);
}

score::Options& ScoreView::options() { return optionsByTrack[trackId]; }

void ScoreView::showTrack (int id)
{
    if (id != trackId) { trackId = id; dirty = true; viewport.setViewPosition (0, 0); }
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
        title.setText ("Score", juce::dontSendNotification);
        sheet->setSize (viewport.getMaximumVisibleWidth(), viewport.getHeight());
        sheet->repaint();
        return;
    }
    const auto part = score::partForTrack (ctx.project, *t);
    engraver = std::make_unique<score::Engraver> (part, options(), ctx.project.beatsPerBar, ctx.project.bpm, ctx.project.getEndBeat());
    score::Engraver::PageSpec spec;
    spec.width = (float) juce::jmax (520, viewport.getMaximumVisibleWidth());
    spec.height = 0;
    spec.margin = 28;
    spec.staffSpace = 7.5f;
    spec.title = songTitle();
    spec.subtitle = songSubtitle();
    spec.footer = false;
    engraver->layout (spec);
    sheet->setSize ((int) spec.width, juce::jmax (viewport.getHeight(), (int) engraver->pageHeight (0)));
    sheet->repaint();

    static const char* clefNames[] = { "", "treble", "bass", "piano", "guitar", "drums" };
    juce::String info = t->name + "  -  " + clefNames[juce::jlimit (0, 5, engraver->clefUsed())] + " clef";
    if (engraver->clefUsed() != 5)
    {
        const int f = engraver->keyFifths();
        info << ", " << majorNames[f + 7] << " major / " << minorNames[f + 7] << " minor";
    }
    title.setText (info, juce::dontSendNotification);
}

void ScoreView::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (36).reduced (8, 5);
    pianoRollButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (10);
    printButton.setBounds (bar.removeFromRight (120)); bar.removeFromRight (8);
    transpose.setBounds (bar.removeFromRight (190));  bar.removeFromRight (6);
    key.setBounds (bar.removeFromRight (170));        bar.removeFromRight (6);
    clef.setBounds (bar.removeFromRight (140));       bar.removeFromRight (6);
    rhythm.setBounds (bar.removeFromRight (120));     bar.removeFromRight (6);
    title.setBounds (bar);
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
    if (dirty) rebuild();

    // the playhead moves: redraw, and keep it on screen while playing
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

// ---- printing ----------------------------------------------------------------
bool ScoreView::savePdf (const juce::File& file, const std::vector<int>& trackIds, bool letter, juce::String& error)
{
    score::PdfDocument pdf (letter ? 612.0f : 595.28f, letter ? 792.0f : 841.89f);
    int parts = 0;
    for (int id : trackIds)
    {
        auto t = ctx.project.findTrack (id);
        if (t == nullptr || t->type != Track::Type::Instrument) continue;
        const auto part = score::partForTrack (ctx.project, *t);
        if (part.notes.empty() && trackIds.size() > 1) continue;
        auto opts = optionsByTrack.count (id) ? optionsByTrack[id] : score::Options();
        score::Engraver eng (part, opts, ctx.project.beatsPerBar, ctx.project.bpm, ctx.project.getEndBeat());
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
