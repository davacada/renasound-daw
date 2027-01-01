#pragma once
#include <JuceHeader.h>
#include "SugarAnalysis.h"

// =============================================================================
//  sugar. — mixing intent (Sugar 0.3)
//
//  The creative direction, read into rules about parts of the mix. Each rule says
//  WHAT about a part the person cares about, so "keep the kick punchy" (look after
//  its punch) is not "leave the kick alone" (touch nothing), and neither is "keep
//  the kick's level" (don't move its fader) or "keep the kick's effects".
//
//  This is a keyword and phrase reader (English and Spanish), with clauses,
//  negation and "and" lists. It does not understand sentences: what it read is
//  always shown back, and words it didn't use are listed.
// =============================================================================
namespace rs::sugar
{

// What a rule is about
enum class RuleKind
{
    Exclude,            // touch nothing at all on it
    ProtectLevel,       // don't move its fader / its loudness in the mix
    PreserveCharacter,  // keep its sound: no tone EQ, compression, transient shaping, saturation or widening
    ProtectEffects,     // don't change (or double up) the effects it already has
    NoEq, NoCuts, NoDynamics, NoSpace,   // specific processing it shouldn't get
    Level,              // louder / quieter by `amountDb`
    Presence,           // more present / clearer / forward (level first, then tone)
    Punch,              // keep or add punch (transients)
    Weight,             // low-end weight / body
    Tight,              // controlled, even (dynamics are welcome)
    Resolve,            // these parts fight: separate them (`target` and `other`)
    SetPriority         // what the part is in the song (`priority`)
};

// Which parts a rule is about: kinds of part, a track by name, or everything
struct IntentTarget
{
    std::vector<Role> roles;
    juce::String name;      // a track's name, lower case
    juce::String label;     // how it was said ("the kick", "Guitar 2")
    bool everything = false;
    bool matches (Role r, const juce::String& trackName) const;
    bool empty() const { return roles.empty() && name.isEmpty() && ! everything; }
};

struct IntentRule
{
    RuleKind kind = RuleKind::Level;
    IntentTarget target, other;     // other: for Resolve (empty = "the rest of the mix")
    float amountDb = 0;             // Level
    bool keepOnly = false;          // "keep X punchy": look after what's there (don't reduce), add only if it lacks it
    Priority priority = Priority::Unknown;
    juce::String heard;             // the words it came from
};

// Kinds of processing, for asking "may Sugar do this to that part?"
enum class Proc { Level, Pan, CorrectiveEq, ToneEq, Cut, Dynamics, Transient, Space, Width, Saturation, ChangeExistingFx };

struct MixIntent
{
    std::vector<IntentRule> rules;
    float space = 0, warmth = 0, punch = 0;     // global character words (-1..1 / dB of punch)
    bool control = false, power = false;        // "controlled / tight", "powerful" said of the whole mix
    juce::StringArray unknown;                  // content words it didn't use

    bool allows (Role, const juce::String& trackName, Proc) const;
    bool excluded (Role r, const juce::String& n) const { return has (RuleKind::Exclude, r, n); }
    bool has (RuleKind, Role, const juce::String& trackName) const;
    const IntentRule* find (RuleKind, Role, const juce::String& trackName) const;
    float levelDb (Role, const juce::String& trackName) const;        // the sum of the Level rules that apply
    Priority priorityFor (Role, const juce::String& trackName) const; // Unknown = not said
    juce::StringArray describe() const;                               // one line per rule, for people
    juce::var toVar() const;
};

// Reads the creative direction. `trackNames` lets a track be named directly ("Guitar 2 up").
MixIntent readMixIntent (const juce::String& text, const juce::StringArray& trackNames);

}
