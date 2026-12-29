#pragma once
#include <JuceHeader.h>
#include "LcsPerformance.h"

// =============================================================================
//  limón con sal. — who decides what to play
//
//  A provider gets the session ("limon.session/1") and the request
//  ("limon.request/1") as JSON and returns a performance ("limon.performance/1").
//  Whatever comes back goes through the same checks: validation against the song,
//  listening back (evaluation and refinement), a preview, and nothing is added
//  until the person says so.
//
//  Three kinds come built in, and more can be registered without touching the
//  composition engine or the window (registerProviderKind):
//    local      the offline musician (no account, no key, no network)
//    anthropic  Claude models through the Anthropic API (your own key)
//    openai     any server speaking the OpenAI chat API: OpenAI itself, or local
//               models through Ollama or LM Studio (a configurable address and model)
//  An external model may answer with a full performance, or with a composition
//  plan ("limon.plan/1": structured intent, techniques and an intensity curve)
//  that the local composer then plays. External providers are off until they're
//  chosen and switched on; they are sent the musical context only (key, chords,
//  tempo, sections, the parts' roles, the direction and lyrics), never audio.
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
    // a second pass after listening back: the provider sees its performance and what the checks found
    virtual bool canRefine() const { return false; }
    virtual juce::String refine (const juce::String& sessionJson, const juce::String& requestJson, const juce::String& performanceJson,
                                 const juce::String& evaluationJson, juce::String& error) { juce::ignoreUnused (sessionJson, requestJson, performanceJson, evaluationJson); error = "not supported"; return {}; }
    std::function<bool()> shouldStop;   // set by the caller: true when the person cancelled
};

std::unique_ptr<Provider> createLocalProvider();

// ---- kinds of provider (the window lists these) ----
struct ProviderSettings
{
    juce::String kind = "local", model, endpoint;
    bool enabled = false;               // an external provider is used only when this is switched on
    static ProviderSettings load();     // from RENASOUND's own settings (never from a project)
    void save() const;
};

struct ProviderKind
{
    juce::String id, name, description;
    bool local = false, needsKey = false, needsEndpoint = false, keyOptional = false;
    juce::String defaultModel, defaultEndpoint;
    juce::StringArray suggestedModels;
    std::function<std::unique_ptr<Provider> (const ProviderSettings&, const juce::String& apiKey)> create;
};
const std::vector<ProviderKind>& providerKinds();
const ProviderKind* findProviderKind (const juce::String& id);
void registerProviderKind (ProviderKind);   // add another model family

// the provider the settings describe (the local musician when an external one isn't switched on or can't be made)
std::unique_ptr<Provider> createProvider (const ProviderSettings&, const juce::String& apiKey, juce::String& why);

// what an external provider is sent: a short description for the window
juce::String whatIsSent();

}
