#pragma once
#include "AppContext.h"

namespace rs
{

// =============================================================================
//  The arrangement: ruler, track headers and clip lanes (Mixcraft's main view)
// =============================================================================
class TimelineView : public juce::Component,
                     public juce::ChangeListener,
                     public juce::ScrollBar::Listener,
                     public juce::FileDragAndDropTarget,
                     public juce::DragAndDropTarget,
                     private juce::Timer
{
public:
    explicit TimelineView (AppContext&);
    ~TimelineView() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scaleFactor) override;   // trackpad pinch

    // the "+ Audio" / "+ Instrument" buttons above the track headers
    juce::TextButton addAudioButton { "+ Audio" }, addInstrumentButton { "+ Instrument" },
                     addVocoderButton { "+ Vocoder" }, addSamplerButton { "+ Sampler" }, addMasterButton { "+ Master" };
    juce::TextButton addTrackButton { "+ Track" };   // opens a menu: Audio, Instrument, Vocoder, Sampler, Submix
    void addSubmixTrack();

    void rebuild();
    void zoom (float factor, int aroundX = -1);
    void zoomToFit();   // show the whole song
    double getSnap() const;       // 0 when snap is off
    double playheadSnap() const;  // where a click puts the playhead: the nearest grid line on screen (0 with snap off)
    double visibleGridStep() const;   // the spacing of the lines drawn at this zoom
    double getGridStep() const;   // the grid, whether or not snapping is on

    // clip editing, shared by the right-click menus and the keyboard commands
    bool hasClipSelection() const { return ! ctx.getSelectedClips().empty(); }
    void deleteSelection();
    void deleteTrack (int trackId);
    // the tracks selected with Shift / Cmd+click on their headers (or just the selected one)
    void deleteSelectedTracks();
    void duplicateSelectedTracks();
    void moveSelectedTracks (int gapIndex);   // 0 = above the first track, n = below the last
    void deletePart();   // cuts the selected part (a range on some tracks) out of their clips
    void duplicateSelection();
    void splitSelection (double beat);
    void cutSelection();
    void copySelection();
    void pasteAt (double beat);
    void joinSelection();
    void reverseSelection();
    void toggleLockSelection();
    void selectAll();
    void nudgeSelection (int direction);   // by one grid step
    void loopSelection();                  // loop the highlighted area, or the selected clips
    void renameClip (int clipId);
    void deselectPoints();   // lets go of selected automation points

    // automation that goes with clips (when ctx.automationFollowsClips): where clips were, before an edit
    struct ClipSpan { int clipId; int trackId; double from, to; };
    std::vector<ClipSpan> spansOf (const std::vector<int>& clipIds) const;
    void automationAfterMove (const std::vector<ClipSpan>& before, bool copies);   // the clips are where they are now
    void automationAfterRemove (const std::vector<ClipSpan>& removed);

    // markers and tempo changes (the two rows under the bar ruler)
    void addMarkerAt (double beat, bool askName);
    void renameMarker (int markerId);
    void editTempoAt (double beat, bool existingChange);   // asks for the BPM; a change at `beat`, or the tempo there
    void jumpToMarker (bool next);

    // geometry
    // rulerHeight: the bar ruler and, under it, the marker and tempo rows
    static constexpr int headerWidth = 340, barRulerHeight = 30, stripRowHeight = 15, rulerHeight = barRulerHeight + 2 * stripRowHeight, laneHeight = 56;
    int laneH (int row) const;   // the height of each clip lane of a row (the track's own, dragged by its bottom edge)
    double pixelsPerBeat = 28.0;
    double scrollX = 0;   // pixels
    int scrollY = 0;      // pixels

    float beatToX (double beat) const      { return (float) (beat * pixelsPerBeat - scrollX); }   // inside lanes area
    double xToBeat (float x) const         { return (x + scrollX) / pixelsPerBeat; }
    // rows: every track, then the master track when it's shown (Project::showMaster)
    int numRows() const;
    TrackPtr rowTrack (int row) const;
    // each row: the track's clip row, followed by its visible automation lanes
    int trackTop (int trackIndex) const;            // in content pixels (before scrolling)
    int trackFullHeight (int trackIndex) const;
    // a track's clip lanes: each is trackHeight tall, stacked; automation lanes follow them
    int numClipLanes (int trackIndex) const;
    int clipRowHeight (int trackIndex) const { return laneH (trackIndex) * numClipLanes (trackIndex); }
    // every clip lane of every track in one list, top to bottom (for dragging clips across tracks and lanes)
    int globalLane (int trackIndex, int lane) const;
    bool fromGlobalLane (int global, int& trackIndex, int& lane) const;
    // lanes: add one to a track / remove one (its clips go with it)
    void addClipLane (int trackId);
    void removeClipLane (int trackId, int lane);
    // tracks: a copy (Cmd+D / Option-drag on the header)
    void duplicateTrack (int trackId, int insertIndex = -1);
    int contentHeight() const;
    // dragging the bottom edge of a track makes it taller or shorter
    int resizeRowAt (int yInLanes) const;   // the row whose bottom edge is under y, or -1
    void beginRowResize (int row);
    void dragRowResize (int dyPixels);
    void endRowResize();
    int resizingRow = -1, resizeStartHeight = 0;
    // while dragging near (or past) an edge of the lanes, scroll that way; true when it moved
    bool autoScrollWhileDragging (juce::Point<int> posInLanes, bool horizontally = true);
    juce::Point<int> toLanes (const juce::Component* from, juce::Point<int>) const;
    struct RowHit { int track = -1; int lane = -1; int laneTop = 0; int clipLane = 0; };   // lane = index into Track::automation, -1 = clip row (clipLane says which)
    RowHit rowAt (int yInLanes) const;
    int trackIndexAtY (int yInLanes) const { return rowAt (yInLanes).track; }

    // drag & drop
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    bool isInterestedInDragSource (const SourceDetails&) override { return true; }
    void itemDropped (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override { dropIndicatorBeat = -1; repaint(); }

    AppContext& ctx;

private:
    class Ruler;
    class SongStrip;
    class Lanes;
    class TrackHeader;
    class LaneHeader;
    class ClipLaneHeader;

    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<SongStrip> strip;
    juce::Label stripLabel;
    std::unique_ptr<Lanes> lanes;
    juce::OwnedArray<TrackHeader> headers;
    juce::Component headerHolder;
    juce::ScrollBar hScroll { false }, vScroll { true };
    std::unique_ptr<juce::AlertWindow> renameWindow;
    double dropIndicatorBeat = -1;
    int dropIndicatorTrack = -1;
    int trackDropLine = -1;     // Option-dragging a track header: where the copy will go (track index), -1 = none
    friend class TrackHeader;

    void importFilesAt (const juce::StringArray& files, int xInThis, int yInThis);
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void timerCallback() override;
    void updateScrollBars();
    void layoutHeaders();
};

} // namespace rs
