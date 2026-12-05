#pragma once
#include <JuceHeader.h>

// =============================================================================
//  Reads Mixcraft projects (.mx9 / .mx10, and likely nearby versions) into a
//  RENASOUND project. Mixcraft's format is undocumented: this is worked out
//  from real project files. What comes across:
//    - tempo
//    - audio tracks and MIDI tracks: names, volume, pan, mute
//    - audio clips: position, length, trim, with crossfades where clips overlap
//    - MIDI clips and their notes (looped clips are unrolled)
//  Each instrument track gets the closest sound (SoundMatch.h): the same plugin
//  if it's installed, else from the preset, category and instrument names
//  (Mixcraft's organs, electric pianos and 303 get RENASOUND's Organ, Electric
//  Piano and Acid Bass), else from the notes the track plays.
//  Effects on tracks, instruments and the master get the same plugin if it's
//  installed, else the RENASOUND effect for the job (FxMatch.h).
//  What can't: Melodyne data.
// =============================================================================

namespace rs
{

// The RENASOUND instrument that stands in for a Mixcraft instrument ("organ", "epiano", "acid"), or empty
juce::String mixcraftCounterpart (const juce::String& mixcraftInstrumentName);

// The result of converting another DAW's project (Mixcraft, Ableton Live...)
// An audio clip whose file wasn't found: everything known about how it was used,
// so a stand-in can be found and put in its place (SoundReplace.h).
struct MissingUse
{
    int trackId = 0;               // the TRACK it belongs to in DawImport::project
    double startBeat = 0;          // where it sits in the song
    double offsetSec = 0;          // how far into the file it starts (in the file's own time)
    double lengthSec = 0;          // how long it plays on the timeline
    double sourceSecPerBeat = 0;   // the file's own tempo when known (Live's warp markers), 0 = unknown
    juce::String clipName, trackName;
};

struct MissingSound
{
    juce::String fileName;         // "Kick 09.wav"
    std::vector<MissingUse> uses;
};

struct DawImport
{
    bool ok = false;
    juce::String error;
    std::unique_ptr<juce::XmlElement> project;   // a RENASOUND_PROJECT, ready for Project::fromXml
    juce::StringArray missingFiles;              // audio files that couldn't be found (clips skipped)
    std::vector<MissingSound> missingSounds;     // the same, with how each was used
    juce::String summary;                        // e.g. "12 tracks, 1040 clips"
    int numTracks = 0, numAudioClips = 0, numMidiClips = 0, numNotes = 0, numAutomationLanes = 0, numMatchedSounds = 0;
    double bpm = 120.0;
    juce::String fromApp = "Mixcraft";
    juce::StringArray notes;                     // things the user should know (e.g. "warped clips play unstretched")
};

using MixcraftImport = DawImport;

// Audio files are looked for next to the project, at their original (relative)
// locations, and anywhere inside the extra folders given.
MixcraftImport importMixcraftProject (const juce::File& projectFile, const juce::Array<juce::File>& extraSearchFolders = {});

bool isMixcraftProject (const juce::File&);

} // namespace rs
