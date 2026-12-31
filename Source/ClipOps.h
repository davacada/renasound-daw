#pragma once
#include "Model.h"

// =============================================================================
//  Clip editing that goes beyond moving numbers around: reversing and joining
//  (audio is rendered to a new file in the Recordings folder), and the clipboard.
//  Every function takes the project lock itself; call project.beginEdit() first.
// =============================================================================

namespace rs::clipops
{

// Reverses audio clips (a new reversed file) and MIDI clips (notes mirrored). Locked clips are skipped.
// Returns how many clips were reversed.
int reverse (Project&, const std::vector<int>& clipIds);

// Joins the clips into one per track: MIDI notes are merged, audio is mixed into a new file.
// Returns the ids of the joined clips.
std::vector<int> join (Project&, const std::vector<int>& clipIds);

// ---- audio clip editing (each renders a new file next to the recordings; the original file is kept) ----

// Time-stretches an audio clip to a new length in seconds, keeping its pitch (warp). Pitch edits are baked in.
bool stretch (Project&, int clipId, double newLengthSeconds);

// What happens to part of an audio clip. `from` / `to` are seconds from the clip's start.
//   Silence: that part goes quiet (short fades so it doesn't click)
//   Remove:  that part is cut out and the rest closes the gap
bool eraseRange (Project&, int clipId, double from, double to, bool removeAndClose);

// Noise reduction: learns the noise from `noiseFrom..noiseTo` (seconds from the clip's start; a part with
// only the hiss or hum in it), or by itself from the quietest moments if that's empty; then takes it out of
// the clip (or only out of `from..to` if given). strength: 0..1
bool reduceNoise (Project&, int clipId, float strength, double noiseFrom, double noiseTo, double from = -1, double to = -1);

// Audio quantize: finds the hits (onsets) in an audio clip and moves them onto the grid, `gridBeats` apart
// (0.25 = sixteenths, 1/3 = eighth triplets), `strength` of the way (0..1). The audio between hits is
// time-stretched (WSOLA, same pitch) to fill the new spaces, so nothing is doubled or left silent; each hit
// keeps its attack. sensitivity 0..1: how faint a hit still counts. A new file; the original is kept.
struct QuantizeResult { int hits = 0, moved = 0; double meanShiftMs = 0, maxShiftMs = 0; juce::String error; };
QuantizeResult quantizeAudio (Project&, int clipId, double gridBeats, float strength, float sensitivity = 0.5f);
// the hits in some audio, in seconds from its start (the start of each attack)
std::vector<double> findHits (const juce::AudioBuffer<float>&, double sampleRate, float sensitivity);

// A new clip with part of a clip (or all of it), as it plays: pitch edits and fades included. It goes on a new
// audio track right below, at the same place in the song. Returns the new clip's id (or -1).
int newClipFromRange (Project&, int clipId, double from, double to);

// Copies of clips with the track they came from, positioned relative to the earliest one
struct Clipboard
{
    struct Item
    {
        int trackId; int trackIndex; Clip clip;
        std::vector<autoops::Piece> automation;   // the track's automation under the clip (when it goes with clips)
        double length = 0;                        // in beats, where it was copied from
    };
    std::vector<Item> items;
    double span = 0;   // beats from the first start to the last end
    bool empty() const { return items.empty(); }
};

// withAutomation: the automation under each clip goes along (pasted with it)
Clipboard copy (const Project&, const std::vector<int>& clipIds, bool withAutomation = false);
// Copies of just the part of clips between two beats on some tracks (a range selection), trimmed to it.
// Positions are relative to the range's start, so pasting keeps the gaps; the span is the whole range.
Clipboard copyRange (const Project&, const std::vector<int>& trackIds, double from, double to, bool withAutomation = false);
// Pastes at a beat. Clips go back to the tracks they came from; if they all came from one
// track and another track of the same kind is selected, they go there. Returns the new ids.
std::vector<int> paste (Project&, const Clipboard&, double atBeat, int selectedTrackId);

} // namespace rs::clipops
