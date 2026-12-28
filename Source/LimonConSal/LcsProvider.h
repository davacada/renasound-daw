#pragma once
#include <JuceHeader.h>
#include "LcsPerformance.h"

// =============================================================================
//  limón con sal. — who decides what to play
//
//  A provider gets the session ("limon.session/1") and the request
//  ("limon.request/1") as JSON and returns a performance ("limon.performance/1").
//  RENASOUND checks whatever comes back (validate()) and lets the person hear it
//  before anything is added. The local provider needs no network and no account;
//  an external assistant can do the same through export / import of these files.
// =============================================================================
namespace rs::lcs
{

class Provider
{
public:
    virtual ~Provider() = default;
    virtual juce::String getName() const = 0;
    virtual bool isLocal() const = 0;
    // called on a background thread; never touches the project
    virtual juce::String perform (const juce::String& sessionJson, const juce::String& requestJson, juce::String& error) = 0;
};

std::unique_ptr<Provider> createLocalProvider();

}
