#pragma once
#include "SugarProvider.h"
#include "SugarSandbox.h"

// =============================================================================
//  sugar. — evaluation
//
//  analyse -> plan -> validate -> try it in the sandbox -> measure -> compare ->
//  refine (up to N rounds) -> present. Full Sugar runs Clean, Balance, Mix and
//  Master that way one after another, each stage starting from the previous
//  stage's result, and hands back one plan for the whole thing (applied as one
//  undo step). The real project is never touched until the person applies.
// =============================================================================
namespace rs::sugar
{

struct StageLog
{
    Mode mode = Mode::Balance;
    int rounds = 0;
    juce::String summary;
    juce::StringArray notes;            // what each round changed
    float lufs = -150, truePeak = -150; // the master after this stage
};

struct EvalResult
{
    Plan plan;                          // the proposal (validated against the sandbox copy of the project)
    juce::StringArray rejected;         // what validation threw out, all stages
    SessionAnalysis before, after;      // the session as it was, and with the whole plan
    std::vector<StageLog> stages;
    juce::String error;
    bool cancelled = false;
    juce::var toEvaluationVar (const Settings&) const;   // "sugar.evaluation/1"
};

class Evaluator
{
public:
    // progress: 0..1 and a short text; return false to cancel. Called on the evaluating thread.
    using Progress = std::function<bool (double, const juce::String&)>;
    Evaluator (Sandbox&, Provider&, Progress);

    // Everything for settings.mode (Full = all four stages). Runs on a background thread.
    bool run (const Settings&, const std::map<int, Role>& roleOverrides, EvalResult&);
    // Listen to the project as it is (no plan): for the role list and the "before" numbers
    bool listen (const std::map<int, Role>& roleOverrides, SessionAnalysis&, juce::String& error);
    // Try a plan as it stands (after the person ticked items off) and measure it
    bool measure (const Plan&, const std::map<int, Role>& roles, SessionAnalysis& after, juce::String& error);

private:
    Sandbox& box;
    Provider& provider;
    Progress progress;
    double progLo = 0, progHi = 1;
    juce::String progText;
    bool analyseNow (SessionAnalysis&, const std::map<int, Role>& roles, juce::String& error);
    bool runStage (Mode, const Settings&, const std::map<int, Role>& roles, const SessionAnalysis& before, Plan& out, SessionAnalysis& after,
                   StageLog&, juce::StringArray& rejected, std::vector<int>& insertedUids, EvalResult&);
};

// Rolls the stages of Full Sugar into one plan for the original project. Effects a stage added are referred to
// by the uids they had in the sandbox (insertedUids, per stage); later changes to them are folded into the insert.
Plan mergeStages (const std::vector<Plan>& stages, const std::vector<std::vector<int>>& insertedUids);

std::map<int, Role> rolesOf (const SessionAnalysis&);

}
