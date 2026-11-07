#pragma once
#include "Model.h"
#include <set>

// =============================================================================
//  SCORE: a track's notes as sheet music
//    - notes rounded to a rhythm grid; triplets found beat by beat; swung
//      eighths written straight under "Swing"; gaps become rests; long notes
//      tied over beats and bar lines the way musicians expect to read them
//    - two voices on a staff where one line holds while another moves
//    - treble, bass, both (piano grand staff) or drum notation, chosen from
//      the notes; key signature from the notes (or chosen); notes spelled in
//      the key with accidentals once per bar
//    - beams by the beat, multi-bar rests, dynamics (pp..ff and hairpins) from
//      how hard the notes are played, lyrics under the notes
//    - staccato / accents and slurs from how the notes are played, chord
//      symbols from the whole song's harmony (or typed)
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
    int grid = 2;           // shortest straight note: 1 = 1/32, 2 = 1/16, 4 = 1/8
    int clef = 0;           // 0 automatic, 1 treble, 2 bass, 3 piano (both), 4 treble 8vb (guitar), 5 drums
    int key = 99;           // 99 automatic, else fifths -7..7 (major key; minor keys share their relative major's signature)
    int transpose = 0;      // written = sounding + transpose (Bb instrument +2, Eb alto +9, F horn +7)
    bool multiRests = true;
    bool triplets = true;   // find triplets beat by beat
    int swing = 2;          // 0 straight, 1 swing (long-short eighths written as even eighths), 2 find out from the notes
    bool dynamics = true;   // pp .. ff and hairpins from how hard the notes are played
    bool lyrics = true;
    bool articulations = true;   // staccato dots and accents, from how the notes are played
    bool slurs = true;           // over legato phrases
    bool chords = true;          // chord symbols above the staff, from the whole song's harmony
};

struct NoteRef { int clipId = -1; int index = -1; };   // where a part's note lives in the project

struct Part
{
    juce::String name;                 // the track's name
    std::vector<MidiNote> notes;       // song beats
    std::vector<NoteRef> refs;         // one per note
    bool drums = false;
};

Part partForTrack (const Project&, const Track&);
juce::String transposeName (int semitones);   // "Bb instrument", "Concert pitch" ...
juce::String transposeChordSymbol (const juce::String&, int semitones, bool flats);   // "Am7/G" up 2 = "Bm7/A"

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
    void drawPage (Canvas&, int page, juce::Colour ink, const std::set<int>& selectedNotes = {}, juce::Colour highlight = juce::Colours::orange) const;

    // screen helpers (endless page)
    bool beatToPoint (double beat, juce::Point<float>& top, float& height) const;
    double pointToBeat (juce::Point<float>) const;                 // -1 if not on the music
    int noteAt (juce::Point<float>) const;                         // the part's note under a point (after drawing), -1 if none
    bool notePosition (int note, juce::Rectangle<float>& head, float& lyricBaseline) const;
    // a point on a staff: the sounding pitch written there (in the key) and the beat (on the rhythm grid)
    bool pointToNote (juce::Point<float>, int& pitch, double& beat) const;
    // a sounding pitch moved up / down the staff by lines and spaces (in the key)
    int movePitchBySteps (int pitch, int steps) const;

    // what was decided automatically
    int keyFifths() const { return keyFifths_; }
    int clefUsed() const { return clef_; }
    int numBars() const { return numBars_; }
    bool swingUsed() const { return swing_; }
    int tripletBeats() const;

    // articulations found for a note (bits): what the score shows
    enum Mark { staccato = 1, accent = 2, slurred = 4 };
    int marks (int note) const { return note >= 0 && note < (int) noteMarks_.size() ? noteMarks_[(size_t) note] : 0; }

    // chord symbols: worked out from the notes of the whole song (all pitched tracks), with the ones typed in on top.
    // Call before layout().
    void setHarmony (const std::vector<MidiNote>& songNotes, const std::map<double, juce::String>& typedChords);
    double chordStep() const { return bpb % 2 == 0 && bpb >= 4 ? bpb / 2.0 : (double) bpb; }   // a symbol per half bar (or bar)
    // the chord slot above the staff at a point: its song beat, the symbol shown there, and where it's drawn
    bool chordSlotAt (juce::Point<float>, double& beat, juce::String& shown, juce::Rectangle<float>& area) const;
    int numChordSymbols() const;

    // the part's description for headers
    juce::String partLabel() const;

    static constexpr int Q = 24;   // ticks per quarter note: 32nds (3) and triplets (8) both fit

private:
    struct Head
    {
        int step = 0, alter = 0, pitch = 60;
        bool showAccidental = false, tiedFromPrev = false, tieToNext = false, cross = false;
        int note = -1;                 // index into part.notes
        juce::String lyric;            // on the first piece of the note only
        int marks = 0;                 // staccato / accent (first piece only)
    };
    struct Event
    {
        int tick = 0;          // in the bar
        int dur = 24;          // real length in ticks
        int base = 24;         // the value it's written as, without its dot (triplet eighth = 12)
        bool dotted = false, tuplet = false;
        int voice = 0;         // 0 upper (stems up when there are two), 1 lower
        bool rest = true, barRest = false;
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
        bool twoVoices[2] {};
        bool empty = true;
        int multiRest = 0;     // > 1: this bar stands for that many empty bars
        int index = 0;         // first bar it shows (0-based)
        juce::String dynamic;  // "mf" at dynamicTick
        int dynamicTick = 0;
        int hairpin = 0;       // +1 getting louder through the bar, -1 softer
        std::vector<std::pair<int, juce::String>> chords;   // (tick in the bar, symbol)
    };
    struct SlotX { int tick; float x; };
    struct PlacedBar { int bar; float x, width; std::vector<SlotX> slots; };
    struct System
    {
        std::vector<PlacedBar> bars;
        float y = 0;           // top line of the top staff
        float headerWidth = 0;
        bool first = false;
        mutable float chordY = 0;   // the chord symbols' baseline (set while drawing)
    };
    struct HitHead { juce::Rectangle<float> box; int note; float lyricY; bool stemUp; float middleY; };

    Part part;
    Options opt;
    int bpb = 4, numBars_ = 1;
    double bpm = 120;
    int keyFifths_ = 0, clef_ = 1;
    bool swing_ = false, hasLyrics = false, hasDynamics = false;
    int keyAlter[7] {};
    int staffCount = 1;
    std::vector<bool> tripletBeat;
    std::vector<Bar> bars;
    PageSpec spec;
    std::vector<System> systems;
    std::vector<std::vector<int>> pageSystems;
    float endlessHeight = 0;
    mutable std::vector<HitHead> hits;
    mutable float sysLyricY = 0, sysDynamicY = 0;   // for the system being drawn: below its lowest notes
    std::vector<int> noteMarks_;
    std::vector<std::vector<int>> slurs;            // notes joined by a slur, in order
    bool hasChords = false, merged = false;
    void mergeRests();
    float aboveRoom() const;
    float xForTick (const PlacedBar&, double tick) const;

    int barTicks() const { return bpb * Q; }
    void build();
    void spell (int pitch, int& step, int& alter) const;
    float staffGap() const;           // between the two staves of a grand staff
    float belowRoom() const;          // under the last staff: lyrics and dynamics
    float systemHeight() const;
    int bottomStep (int staffIndex) const;
    int staffClef (int staffIndex) const;   // 1 treble, 2 bass, 5 drums
    float headerWidthFor (bool first) const;
    float barMinWidth (const Bar&, std::vector<std::pair<int, float>>& slotWidths) const;
    float lyricY (int staffIndex, float staffTop) const;
    float dynamicY (int staffIndex, float staffTop) const;
    void drawSystem (Canvas&, const System&, juce::Colour ink, const std::set<int>&, juce::Colour) const;
    void drawStaffEvents (Canvas&, const Bar&, int staffIndex, const PlacedBar&, float staffTop, float sp, juce::Colour ink,
                          std::vector<std::pair<juce::Point<float>, int>>& openTies, const std::set<int>&, juce::Colour) const;
};

} // namespace rs::score
