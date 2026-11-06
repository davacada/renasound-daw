#pragma once
#include "Model.h"

// =============================================================================
//  SCORE: a track's notes as sheet music
//    - notes rounded to a rhythm grid, gaps become rests, long notes are tied
//      over beats and bar lines the way musicians expect to read them
//    - treble, bass, both (piano grand staff) or drum notation, chosen from
//      the notes; key signature from the notes (or chosen); notes spelled in
//      the key with accidentals once per bar
//    - eighths and sixteenths beamed by the beat, empty bars merged into
//      multi-bar rests
//    - transposition for Bb / Eb / F instruments
//  Drawn the same way on screen and into a PDF (for printing), through Canvas.
// =============================================================================

namespace rs::score
{

// ---- where the score is drawn ----
struct Canvas
{
    virtual ~Canvas() = default;
    virtual void setColour (juce::Colour) = 0;
    virtual void fillPath (const juce::Path&) = 0;            // honours the path's winding rule
    virtual void fillRect (juce::Rectangle<float>) = 0;
    virtual void line (float x1, float y1, float x2, float y2, float width) = 0;
    // just: -1 left, 0 centred, 1 right. serif: the music-style face (titles, time signatures)
    virtual void text (const juce::String&, float x, float baseline, float size, bool bold, bool italic, bool serif, int just) = 0;
};

class GraphicsCanvas : public Canvas
{
public:
    explicit GraphicsCanvas (juce::Graphics& gr) : g (gr) {}
    void setColour (juce::Colour c) override { g.setColour (c); }
    void fillPath (const juce::Path& p) override { g.fillPath (p); }
    void fillRect (juce::Rectangle<float> r) override { g.fillRect (r); }
    void line (float x1, float y1, float x2, float y2, float w) override { g.drawLine (x1, y1, x2, y2, w); }
    void text (const juce::String&, float x, float baseline, float size, bool bold, bool italic, bool serif, int just) override;
private:
    juce::Graphics& g;
};

// a small vector PDF writer: pages of lines, filled shapes and text (built-in Helvetica / Times)
class PdfDocument
{
public:
    PdfDocument (float pageWidthPt, float pageHeightPt);
    ~PdfDocument();
    Canvas& newPage();
    bool save (const juce::File&, const juce::String& title) const;
    int numPages() const { return (int) pages.size(); }
    float width() const { return w; }
    float height() const { return h; }
private:
    class PageCanvas;
    float w, h;
    std::vector<std::unique_ptr<PageCanvas>> pages;
};

// ---- what to engrave ----
struct Options
{
    int grid = 2;           // shortest note in ticks of a 32nd: 1 = 1/32, 2 = 1/16, 4 = 1/8
    int clef = 0;           // 0 automatic, 1 treble, 2 bass, 3 piano (both), 4 treble 8vb (guitar), 5 drums
    int key = 99;           // 99 automatic, else fifths -7..7 (major key; minor keys share their relative major's signature)
    int transpose = 0;      // written = sounding + transpose (Bb instrument +2, Eb alto +9, F horn +7)
    bool multiRests = true;
};

struct Part
{
    juce::String name;                 // the track's name
    std::vector<MidiNote> notes;       // song beats
    bool drums = false;
};

Part partForTrack (const Project&, const Track&);
juce::String transposeName (int semitones);   // "Bb instrument", "Concert pitch" ...

class Engraver
{
public:
    Engraver (const Part&, const Options&, int beatsPerBar, double bpm, double songEndBeat);

    struct PageSpec
    {
        float width = 595, height = 842;     // the page (or the screen view: height 0 = one endless page)
        float margin = 42;
        float staffSpace = 6.5f;             // distance between two staff lines
        juce::String title, subtitle;        // shown at the top of the first page
        bool footer = true;                  // page numbers / "part" line at the bottom
    };
    void layout (const PageSpec&);
    int numPages() const { return (int) pageSystems.size(); }
    float pageHeight (int page) const;       // for an endless page: the height it needs
    void drawPage (Canvas&, int page, juce::Colour ink) const;

    // screen helpers (endless page): where a song beat is drawn, and which beat is at a point
    bool beatToPoint (double beat, juce::Point<float>& top, float& height) const;
    double pointToBeat (juce::Point<float>) const;   // -1 if not on the music

    // what was decided automatically
    int keyFifths() const { return keyFifths_; }
    int clefUsed() const { return clef_; }
    int numBars() const { return numBars_; }

    // the part's description for headers
    juce::String partLabel() const;

private:
    struct Head { int step = 0; int alter = 0; bool showAccidental = false; bool tiedFromPrev = false; bool tieToNext = false; int pitch = 60; bool cross = false; };
    struct Event
    {
        int tick = 0;          // in the bar, 32nds
        int dur = 8;           // notatable value in 32nds (incl. a dot)
        int base = 8;          // the value without its dot
        bool dotted = false;
        bool rest = true;
        bool barRest = false;  // a whole empty bar
        std::vector<Head> heads;
        // set while drawing
        mutable float x = 0;
        mutable bool stemUp = true;
        mutable float stemEndY = 0;
        mutable bool beamed = false;
    };
    struct Bar
    {
        std::vector<Event> staff[2];
        bool empty = true;
        int multiRest = 0;     // > 1: this bar stands for that many empty bars
        int index = 0;         // first bar it shows (0-based)
    };
    struct SlotX { int tick; float x; };
    struct PlacedBar { int bar; float x, width; std::vector<SlotX> slots; };
    struct System
    {
        std::vector<PlacedBar> bars;
        float y = 0;           // top line of the top staff
        float headerWidth = 0;
        bool first = false;
    };

    Part part;
    Options opt;
    int bpb = 4, numBars_ = 1;
    double bpm = 120;
    int keyFifths_ = 0, clef_ = 1;
    int keyAlter[7] {};
    int staffCount = 1;
    std::vector<Bar> bars;
    PageSpec spec;
    std::vector<System> systems;
    std::vector<std::vector<int>> pageSystems;
    float endlessHeight = 0;

    int barTicks() const { return bpb * 8; }
    void build();
    std::vector<Event> eventsFor (const std::vector<MidiNote>&, int barIndex, bool drumStaff) const;
    void spell (int pitch, int& step, int& alter) const;
    float staffGap() const;           // between the two staves of a grand staff
    float systemHeight() const;
    int bottomStep (int staffIndex) const;
    int staffClef (int staffIndex) const;   // 1 treble, 2 bass, 4 treble 8vb, 5 drums
    float headerWidthFor (bool first) const;
    float barMinWidth (const Bar&, std::vector<std::pair<int, float>>& slotWidths) const;
    void drawSystem (Canvas&, const System&, float yOffset, juce::Colour ink) const;
    void drawStaffEvents (Canvas&, const Bar&, int staffIndex, const PlacedBar&, float staffTop, float sp, juce::Colour ink,
                          std::vector<std::pair<juce::Point<float>, int>>& openTies, float systemRight) const;
};

} // namespace rs::score
