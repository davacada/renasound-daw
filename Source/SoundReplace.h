#pragma once
#include "MixcraftImport.h"

// =============================================================================
//  STAND-INS FOR MISSING SOUNDS
//  When a Mixcraft or Ableton project uses audio that isn't on this computer,
//  RENASOUND works out what each missing sound was and puts the closest sound
//  from your Library in its place:
//
//    what it was   the names (file, clip, track: "Kick 09", "Conga loop 98bpm"),
//                  its tempo (in the name, or from Live's warp markers), its key,
//                  how long each use is, and its rhythm on the timeline: a short
//                  sound on beats 1 and 3 is a kick, on 2 and 4 a snare or clap,
//                  every off-beat a hi-hat; a long sound repeated back to back is
//                  a loop of that many bars
//    where it looks  every folder in the Library (your recordings, folders you
//                  added, your kit folders, Ableton's library) and any folder you
//                  point to
//    what it picks   the same file if it's anywhere there (any folder, any
//                  format); otherwise the most similar: same kind of sound, a loop
//                  for a loop and a hit for a hit, a close tempo, the same key
//    how it fits   loops are stretched to the song's tempo and lined up with the
//                  original's place in its bar; hits play from their start
// =============================================================================

namespace rs::soundreplace
{

struct Replacement
{
    juce::String missing;          // the missing file's name
    juce::String what;             // "a kick on beats 1 and 3", "a 2-bar conga loop at 98 BPM"
    juce::File with;               // empty = nothing close enough
    bool exact = false;            // the very same file, found elsewhere
    juce::String because;          // "same file name", "a kick, 120 BPM"
    int clipsPlaced = 0;
};

// Puts stand-ins into imp.project for imp.missingSounds; fills imp.notes and updates the counts.
// Runs on a background thread (no UI); progress gets 0..1 and a short status. shouldStop is polled.
std::vector<Replacement> findAndPlace (DawImport& imp, const juce::Array<juce::File>& libraryFolders,
                                       std::function<void (double, const juce::String&)> progress = {},
                                       std::function<bool()> shouldStop = {});

// What the missing sound probably was (for the report), from its names and how it was used.
juce::String describe (const MissingSound&, double bpm, int beatsPerBar = 4);

} // namespace rs::soundreplace
