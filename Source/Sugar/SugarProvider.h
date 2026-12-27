#pragma once
#include <JuceHeader.h>
#include "SugarPlan.h"

// =============================================================================
//  sugar. — decision engines
//
//  A Provider turns a session analysis into mixing instructions. The interface is
//  JSON in, JSON out on purpose: an external model (local LLM, a cloud API, a
//  script on another machine) only has to read "sugar.analysis/1" and write
//  "sugar.instructions/1". Whatever comes back goes through rs::sugar::validate()
//  before anyone sees it, so a provider can never do more than the schema allows.
// =============================================================================
namespace rs::sugar
{

class Provider
{
public:
    virtual ~Provider() = default;
    virtual juce::String getName() const = 0;      // shown in the window ("Sugar local engine")
    virtual bool supports (Mode) const = 0;        // which modes it can do
    virtual bool isLocal() const = 0;              // runs on this computer, no network

    // Called on Sugar's background thread (never the audio thread, never holding the project lock).
    // analysisJson: "sugar.analysis/1"; settingsJson: Settings::toVar(). Returns "sugar.instructions/1" JSON,
    // or an empty string and an error.
    virtual juce::String propose (const juce::String& analysisJson, const juce::String& settingsJson, juce::String& error) = 0;
};

// Sugar 0.1's built-in engine: Balance (gain staging, volume, panning). Works offline.
std::unique_ptr<Provider> createLocalProvider();

// What the local engine understood from the creative direction text (shown back to the person)
juce::StringArray describeDirection (const juce::String& direction);

}
