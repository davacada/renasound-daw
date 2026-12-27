#pragma once
#include <JuceHeader.h>
#include "../Model.h"
#include "../AudioEngine.h"

// =============================================================================
//  sugar. — the sandbox
//
//  A private copy of the project with its own engine that never opens the audio
//  device. Sugar listens to the session, tries its proposals and measures the
//  result here, so the project you are working on is never locked, changed or
//  silenced while Sugar thinks. Audio files are shared with the real project
//  (read-only, through the same AudioCache), effects and instruments are copies.
//
//  Build it on the message thread (instruments and plugins are created the way
//  opening a project creates them); after that it belongs to one background
//  thread.
// =============================================================================
namespace rs::sugar
{

class Sandbox
{
public:
    // Copies `live` as it is now. Message thread.
    Sandbox (Project& live, double sampleRate);
    ~Sandbox();

    Project& getProject() { return copy; }
    AudioEngine& getEngine() { return engine; }
    const juce::XmlElement& getBase() const { return *base; }

    // Puts the copy back to how the real project was when the sandbox was made (effects added by a trial are
    // removed, every setting restored). Cheap: effects that are still there are reused.
    void reset();
    // Makes `xml` the state reset() returns to (Full Sugar: the next stage starts from the previous result)
    void rebase (const juce::XmlElement& xml);

private:
    Project copy;
    AudioEngine engine;
    std::unique_ptr<juce::XmlElement> base;
};

// What a project is, for telling whether a proposal still fits it: tracks, clips, routing, faders, effects and
// their settings, automation. Things that don't change the sound (selection, loop, record arming, zoom) are left out.
juce::String fingerprint (const Project&);
juce::String fingerprint (const juce::XmlElement& projectXml);

}
