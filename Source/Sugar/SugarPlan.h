#pragma once
#include <JuceHeader.h>
#include <optional>
#include "SugarAnalysis.h"

namespace rs { class AudioEngine; }

// =============================================================================
//  sugar. — mixing instructions ("sugar.instructions/1")
//
//  Whatever makes the decisions (Sugar's own local engine or an external model)
//  hands back a Plan as JSON. Nothing in a plan is executed: it is data, checked
//  field by field against the open project (validate), shown to the person, and
//  only the changes they accept are applied (Applier), as one undo step.
// =============================================================================
namespace rs::sugar
{

enum class Mode { Balance, Clean, Mix, Master, Full };
const char* modeId (Mode);

// What the person asked for: the knobs, the mode and the creative direction
struct Settings
{
    Mode mode = Mode::Balance;
    float warmth = 0.5f, intensity = 0.5f, space = 0.5f;   // 0..1
    juce::String direction;                                 // free text ("vocals forward, wide percussion")
    bool allowAutomatedChanges = false;                     // may it touch parameters that are automated?
    // 0.2
    juce::String genre = "automatic";                       // "automatic" or a genre id (SugarGenre.h)
    juce::String masterTarget = "genre";                    // "genre", a preset id ("streaming" ...) or "custom"
    float customLufs = -14.0f;                              // the target when masterTarget is "custom"
    float ceilingDbtp = -1.0f;                              // true-peak ceiling for Master
    int iterations = 3;                                     // evaluation rounds (1..5)
    // 0.3
    std::map<int, juce::String> priorities;                 // track id -> priority id the person chose (PARTS)
    juce::var toVar() const;
};

struct TrackChange
{
    int trackId = 0;
    std::optional<float> volume, pan;   // absolute (volume: linear gain 0..1.5, pan -1..1)
    bool volumeIsChangeDb = false;      // read from "volumeChangeDb": `volume` holds a change in dB until validate
    juce::String why;
    // filled in by validate (what it was)
    juce::String trackName; float fromVolume = 1, fromPan = 0;
};

struct FxInsert
{
    int trackId = 0;                 // -1 = the master bus
    juce::String type;               // "builtin:<id>" only
    int position = -1;               // index in the chain, -1 = after the existing effects
    std::vector<std::pair<juce::String, float>> params;   // parameter id -> value in the parameter's own units
    juce::String why;
    juce::String trackName;
};

struct ParamChange
{
    int trackId = 0;                 // -1 = master bus
    int fxUid = 0;
    juce::String param;              // parameter id
    float value = 0;                 // the parameter's own units
    juce::String why;
    juce::String trackName, fxName; float fromValue = 0;
};

struct MasterChange
{
    std::optional<float> volume;     // linear 0..1.5
    juce::String why;
    float fromVolume = 1;
};

struct RoleNote { int trackId = 0; juce::String role; juce::String why; };

struct Plan
{
    juce::String provider, summary;
    Mode mode = Mode::Balance;
    std::vector<RoleNote> identification;
    std::vector<TrackChange> tracks;
    std::vector<FxInsert> inserts;
    std::vector<ParamChange> params;
    MasterChange master;
    juce::String basedOn;            // fingerprint of the project the plan was made for ("" = not said)
    juce::StringArray notes;         // what the engine wants the person to know (warnings, targets it stopped short of)
    // evaluation only (not part of the JSON): where each changed part's loudness should end up, in dB against before
    std::map<int, float> intentDb;
    bool intentSet = false, targetCapped = false;

    bool empty() const { return tracks.empty() && inserts.empty() && params.empty() && ! master.volume.has_value(); }
    int count() const { return (int) (tracks.size() + inserts.size() + params.size()) + (master.volume ? 1 : 0); }

    juce::var toVar() const;
    juce::String toJson() const { return juce::JSON::toString (toVar(), false); }
    // Reads a plan; anything malformed is skipped and explained in `problems`. Never throws, never runs anything.
    static Plan fromJson (const juce::String& json, juce::StringArray& problems);
    static Plan fromVar (const juce::var&, juce::StringArray& problems);
};

// Checks every instruction against the project as it is now. Out-of-range values are rejected (not clamped),
// as are unknown tracks/effects/parameters, plugin or non-built-in effects, muted tracks, automated parameters
// (unless allowed), and everything while recording. `accepted` holds what may be offered to the person.
struct Validation
{
    Plan accepted;
    juce::StringArray rejected, warnings;
};
Validation validate (const Plan&, Project&, const AudioEngine&, const Settings&);

// Applies accepted instructions (one undo step), and switches between the mix before (A) and after (B).
class Applier
{
public:
    bool apply (const Plan&, Project&, AudioEngine&, juce::String& error);
    bool hasResult() const { return applied; }
    bool isShowingB() const { return showingB; }
    // A = the mixer as it was, B = with Sugar. Only the values Sugar changed are switched, and any that were
    // changed by hand since are left alone (and dropped from the comparison).
    void showB (bool b, Project&);
    // Undoes the Sugar step, if nothing else was edited after it
    bool canUndo (const Project& p) const { return applied && p.editSerial == serialAfter; }
    bool undo (Project&);
    void forget() { applied = false; showingB = true; items.clear(); insertedUids.clear(); }
    // the effect each insert of the last plan became (0 = couldn't be made), in the plan's order
    const std::vector<int>& getInsertedUids() const { return insertedUids; }

private:
    struct Item
    {
        enum Kind { Volume, Pan, MasterVolume, Param, Insert } kind;
        int trackId = 0, fxUid = 0;
        juce::String param;
        float before = 0, after = 0;
    };
    std::vector<Item> items;
    std::vector<int> insertedUids;
    bool applied = false, showingB = true;
    juce::uint64 serialAfter = 0;
    bool current (const Item&, Project&, float& now) const;
    void set (const Item&, Project&, float v);
};

}
