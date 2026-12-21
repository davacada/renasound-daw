#pragma once
#include <JuceHeader.h>

// =============================================================================
//  PLAYBACK BLEED REMOVAL: while recording, RENASOUND also keeps what it was
//  sending to the outputs. If the take turns out to contain that playback
//  (an interface with "loopback" switched on, a routing in its mixer app, a
//  mic hearing headphones or speakers), the playback is found in the take,
//  lined up, and subtracted, leaving the voice. Takes without bleed are left
//  untouched.
//
//  How: the delay between output and input is found by correlation; then the
//  path from playback to take (gain, tone, and up to ~80 ms of room) is
//  measured bin by bin, and the predicted playback is taken out of every frame.
// =============================================================================

namespace rs::bleed
{

struct Result
{
    bool removed = false;
    float bleedDb = -100.0f;      // how loud the playback was in the take, relative to the take
    float afterDb = -100.0f;      // how loud what's left of it is, relative to the take
    double delayMs = 0.0;         // output -> input delay found
    bool looksDigital = false;    // an exact copy (a loopback), rather than a mic hearing speakers or headphones
    juce::File original;          // the take as it was recorded, kept beside it
};

// Cleans `take` in place when it holds a meaningful amount of `playback`. Keeps the original as
// "<take> (with playback).wav". Safe to call from any thread.
Result removePlayback (const juce::File& take, const juce::File& playback);

}
