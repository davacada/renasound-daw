#pragma once
#include "Model.h"

// =============================================================================
//  MAKE AN INSTRUMENT FROM A SOUND
//    Give it a recording of a note (a marimba C, a sung "ooh", a guitar pluck)
//    and it becomes an instrument the Multi Sampler plays across the keyboard.
//
//    1. find the hits: every separate note in the recording (several hits of
//       the same note become round robins, or soft-to-loud layers)
//    2. find each hit's pitch (to the cent) - the file name helps when it says
//       which note it is
//    3. clean them up: start right at the hit, end where the sound has died
//       away into the room noise, a short fade so nothing clicks, the same
//       level for every take
//    4. sounds that hold (an organ, a sung note) get a seamless loop so a key
//       can be held for as long as you like; sounds that die away (marimba,
//       piano, plucks) ring out naturally when the key is let go
//    5. written as WAV files + an SFZ in Music/Renasound/My Instruments
// =============================================================================

namespace rs::soundinst
{

struct Hit
{
    juce::int64 start = 0, end = 0;   // in the source (samples)
    double midi = 60;                 // the pitch found, e.g. 60.12 = C4 + 12 cents
    bool pitched = true;              // false: no clear pitch (a drum, a noise)
    float peakDb = 0;
    bool sustained = false;           // holds its level (gets a loop) rather than dying away
    double sampleRateHint = 48000;    // the source's rate
};

struct Analysis
{
    std::vector<Hit> hits;            // in the order they're played in the recording
    double sampleRate = 48000;
    float noiseDb = -90;
    int rootFromName = -1;            // a note written in the file name ("Marimba C4" = 60), -1 none
    int pitchClassFromName = -1;      // just a letter ("marimba_C" = 0)
    juce::String summary() const;     // "5 hits of C4 (+12 cents)"
};

Analysis analyse (const AudioData&, const juce::String& fileName);

struct Options
{
    juce::String name;                // the instrument's name
    int rootOverride = -1;            // all hits are this note (-1: the pitch found)
};

struct Result
{
    juce::File sfz;                   // load this in the Multi Sampler
    juce::String error;
    juce::String description;         // what was made, for the message after
    int notes = 0, takes = 0, layers = 1;
    int leftOut = 0;                  // takes not used (cut short)
};

// Several recordings can make one instrument (e.g. C3, C4 and C5 of a marimba).
Result make (const std::vector<std::pair<AudioDataPtr, Analysis>>& sources, const Options&, const juce::File& folder);

juce::File instrumentsFolder();       // Music/Renasound/My Instruments
juce::String noteName (int midi);     // 60 = "C4"

} // namespace rs::soundinst
