#include "SugarEvaluate.h"

namespace rs::sugar
{

std::map<int, Role> rolesOf (const SessionAnalysis& a)
{
    std::map<int, Role> r;
    for (auto& t : a.tracks) r[t.id] = t.role;
    return r;
}

Evaluator::Evaluator (Sandbox& b, Provider& p, Progress pr) : box (b), provider (p), progress (std::move (pr)) {}

bool Evaluator::analyseNow (SessionAnalysis& out, const std::map<int, Role>& roles, juce::String& error)
{
    auto cb = [this] (double x) { return progress == nullptr || progress (progLo + (progHi - progLo) * x, progText); };
    if (! analyse (box.getEngine(), box.getProject(), out, cb, error)) return false;
    if (! roles.empty()) applyRoleOverrides (out, roles);
    return true;
}

bool Evaluator::listen (const std::map<int, Role>& roles, SessionAnalysis& out, juce::String& error)
{
    box.reset();
    progLo = 0; progHi = 1; progText = "Listening";
    return analyseNow (out, roles, error);
}

bool Evaluator::measure (const Plan& plan, const std::map<int, Role>& roles, SessionAnalysis& after, juce::String& error)
{
    box.reset();
    if (! plan.empty())
    {
        Applier ap;
        if (! ap.apply (plan, box.getProject(), box.getEngine(), error)) { box.reset(); return false; }
    }
    progLo = 0; progHi = 1; progText = "Measuring";
    const bool ok = analyseNow (after, roles, error);
    box.reset();
    return ok;
}

bool Evaluator::runStage (Mode mode, const Settings& settings, const std::map<int, Role>& roles, const SessionAnalysis& before, Plan& out,
                          SessionAnalysis& after, StageLog& log, juce::StringArray& rejected, std::vector<int>& insertedUids, EvalResult& res)
{
    log.mode = mode;
    auto sv = settings.toVar();
    if (auto* o = sv.getDynamicObject()) { o->setProperty ("mode", modeId (mode)); o->setProperty ("inFull", settings.mode == Mode::Full); }
    const auto settingsJson = juce::JSON::toString (sv, true);
    const auto stageName = juce::String (modeId (mode)).substring (0, 1).toUpperCase() + juce::String (modeId (mode)).substring (1);
    const double lo = progLo, hi = progHi;
    const int rounds = juce::jlimit (1, 5, settings.iterations);

    juce::String err;
    const auto beforeJson = before.toJson();
    const auto json = provider.propose (beforeJson, settingsJson, err);
    if (json.isEmpty()) { res.error = stageName + ": " + (err.isNotEmpty() ? err : juce::String ("no proposal")); return false; }
    juce::StringArray problems;
    Plan p = Plan::fromJson (json, problems);
    for (auto& x : problems) rejected.add (stageName + ": " + x);
    box.reset();
    {
        auto v = validate (p, box.getProject(), box.getEngine(), settings);
        for (auto& x : v.rejected) rejected.add (stageName + ": " + x);
        p = v.accepted;
    }
    log.summary = p.summary;

    for (int round = 0; round < rounds; ++round)
    {
        box.reset();
        insertedUids.clear();
        if (! p.empty())
        {
            Applier ap;
            if (! ap.apply (p, box.getProject(), box.getEngine(), err)) { res.error = stageName + ": " + err; return false; }
            insertedUids = ap.getInsertedUids();
        }
        progLo = lo + (hi - lo) * round / rounds; progHi = lo + (hi - lo) * (round + 1) / rounds;
        progText = stageName + (rounds > 1 ? ": trying it (round " + juce::String (round + 1) + ")" : juce::String (": trying it"));
        if (! analyseNow (after, roles, err)) { if (err.startsWith ("Cancel")) res.cancelled = true; res.error = err; return false; }
        log.rounds = round + 1;
        log.lufs = after.master.loudness; log.truePeak = after.master.truePeakDb;
        if (round == rounds - 1 || p.empty()) break;
        const auto next = provider.refine (beforeJson, after.toJson(), p.toJson(), settingsJson, round, log.notes, err);
        if (next.isEmpty()) break;
        juce::StringArray pr;
        const Plan proposed = Plan::fromJson (next, pr);
        for (auto& x : pr) rejected.add (stageName + ": " + x);
        box.reset();
        auto v = validate (proposed, box.getProject(), box.getEngine(), settings);
        for (auto& x : v.rejected) rejected.addIfNotAlreadyThere (stageName + ": " + x);
        p = v.accepted;
        p.intentDb = proposed.intentDb; p.intentSet = proposed.intentSet; p.targetCapped = proposed.targetCapped;   // the engine's own bookkeeping
    }
    // the sandbox is left with the final plan applied (Full Sugar's next stage starts from here)
    out = p;
    return true;
}

bool Evaluator::run (const Settings& settings, const std::map<int, Role>& overrides, EvalResult& res)
{
    res = {};
    juce::String err;
    const bool full = settings.mode == Mode::Full;
    const auto original = std::make_unique<juce::XmlElement> (box.getBase());
    box.reset();
    progLo = 0; progHi = full ? 0.1 : 0.25; progText = "Listening";
    if (! analyseNow (res.before, overrides, err)) { res.cancelled = err.startsWith ("Cancel"); res.error = err; return false; }
    const auto roles = rolesOf (res.before);

    std::vector<Mode> stages;
    if (full) stages = { Mode::Clean, Mode::Balance, Mode::Mix, Mode::Master };
    else stages = { settings.mode };
    const std::vector<double> weight = full ? std::vector<double> { 0.2, 0.1, 0.25, 0.25 } : std::vector<double> { 0.75 };

    std::vector<Plan> plans;
    std::vector<std::vector<int>> uids;
    SessionAnalysis cur = res.before;
    double at = progHi;
    for (size_t i = 0; i < stages.size(); ++i)
    {
        progLo = at; progHi = at + weight[i]; at = progHi;
        Plan p; SessionAnalysis after; StageLog log; std::vector<int> ins;
        if (! runStage (stages[i], settings, roles, cur, p, after, log, res.rejected, ins, res))
        {
            box.rebase (*original);
            return false;
        }
        res.stages.push_back (log);
        plans.push_back (p); uids.push_back (ins);
        cur = after;
        if (full && i + 1 < stages.size())
            if (auto xml = box.getProject().toXml()) box.rebase (*xml);   // the next stage starts from this one's result
    }

    if (! full)
    {
        res.plan = plans.front();
        res.after = cur;
    }
    else
    {
        // one plan for the original project, checked by trying it once more from the start
        box.rebase (*original);
        Plan merged = mergeStages (plans, uids);
        merged.basedOn = res.before.fingerprint;
        auto v = validate (merged, box.getProject(), box.getEngine(), settings);
        for (auto& x : v.rejected) res.rejected.add ("Full Sugar: " + x);
        res.plan = v.accepted;
        progLo = at; progHi = 1.0; progText = "Evaluate: the whole proposal";
        Applier ap;
        if (! res.plan.empty() && ! ap.apply (res.plan, box.getProject(), box.getEngine(), err)) { res.error = err; box.reset(); return false; }
        if (! analyseNow (res.after, roles, err)) { res.cancelled = err.startsWith ("Cancel"); res.error = err; box.reset(); return false; }
        if (std::abs (res.after.master.loudness - cur.master.loudness) > 0.5f)
            res.plan.notes.add ("Note: the stages together measured " + juce::String (res.after.master.loudness, 1) + " LUFS, the last stage alone "
                                + juce::String (cur.master.loudness, 1) + " LUFS.");
    }
    res.plan.basedOn = res.before.fingerprint;
    box.reset();
    if (progress) progress (1.0, "Done");
    return true;
}

// -----------------------------------------------------------------------------
Plan mergeStages (const std::vector<Plan>& stages, const std::vector<std::vector<int>>& insertedUids)
{
    Plan out;
    out.mode = Mode::Full;
    std::map<int, size_t> uidToInsert;
    juce::StringArray summaries;
    for (size_t s = 0; s < stages.size(); ++s)
    {
        const auto& p = stages[s];
        if (out.provider.isEmpty()) out.provider = p.provider;
        if (out.identification.empty()) out.identification = p.identification;
        for (size_t i = 0; i < p.inserts.size(); ++i)
        {
            out.inserts.push_back (p.inserts[i]);
            if (s < insertedUids.size() && i < insertedUids[s].size() && insertedUids[s][i] > 0) uidToInsert[insertedUids[s][i]] = out.inserts.size() - 1;
        }
        for (auto& c : p.params)
        {
            if (auto it = uidToInsert.find (c.fxUid); it != uidToInsert.end())
            {
                auto& ins = out.inserts[it->second];
                bool found = false;
                for (auto& kv : ins.params) if (kv.first == c.param) { kv.second = c.value; found = true; }
                if (! found) ins.params.push_back ({ c.param, c.value });
                if (c.why.isNotEmpty() && ! ins.why.contains (c.why)) ins.why << " " << c.why;   // one reason per change, not one per parameter
                continue;
            }
            bool replaced = false;
            for (auto& x : out.params) if (x.fxUid == c.fxUid && x.param == c.param) { x = c; replaced = true; }
            if (! replaced) out.params.push_back (c);
        }
        for (auto& c : p.tracks)
        {
            bool merged = false;
            for (auto& x : out.tracks)
                if (x.trackId == c.trackId)
                {
                    if (c.volume) x.volume = c.volume;
                    if (c.pan) x.pan = c.pan;
                    // sentences end in ". " (a "." inside "+4.0 dB" is not the end of one)
                    juce::StringArray parts; parts.addTokens ((c.why + " ").replace (". ", "\x01"), "\x01", ""); parts.trim(); parts.removeEmptyStrings();
                    for (auto& sentence : parts) if (! x.why.contains (sentence)) x.why << " " << sentence << (sentence.endsWithChar ('.') ? "" : ".");
                    merged = true;
                }
            if (! merged) out.tracks.push_back (c);
        }
        if (p.master.volume) out.master = p.master;
        for (auto& n : p.notes) out.notes.addIfNotAlreadyThere (n);
        if (p.summary.isNotEmpty()) summaries.add (p.summary);
    }
    out.summary = "Full Sugar. " + summaries.joinIntoString (" ");
    return out;
}

// -----------------------------------------------------------------------------
namespace
{
    juce::var r1 (float v) { return std::isfinite (v) ? juce::var (std::round (v * 10.0f) / 10.0f) : juce::var(); }

    juce::var summaryOf (const SessionAnalysis& a)
    {
        auto* o = new juce::DynamicObject();
        const auto& m = a.master;
        o->setProperty ("loudnessLufs", r1 (m.loudness));
        o->setProperty ("truePeakDb", r1 (m.truePeakDb));
        o->setProperty ("peakDb", r1 (m.peakDb));
        o->setProperty ("shortTermMaxLufs", r1 (m.shortTermMax));
        o->setProperty ("loudnessRangeLu", r1 (m.loudnessRange));
        o->setProperty ("crestDb", r1 (m.crestDb));
        o->setProperty ("correlation", std::round (m.correlation * 1000.0f) / 1000.0f);
        o->setProperty ("monoLossDb", r1 (m.monoLossTotalDb));
        auto* b = new juce::DynamicObject();
        for (int i = 0; i < numBands; ++i) b->setProperty (bandName (i), r1 (m.bands[i]));
        o->setProperty ("bandsDb", juce::var (b));
        if (a.vocal.valid) o->setProperty ("vocalPresenceToRestDb", r1 (a.vocal.presenceToRestDb));
        if (a.kickBass.valid) o->setProperty ("kickBassOverlap", r1 (a.kickBass.overlap));
        o->setProperty ("maskingPairs", (int) a.masking.size());
        return juce::var (o);
    }
}

juce::var EvalResult::toEvaluationVar (const Settings& settings) const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schema", "sugar.evaluation/1");
    root->setProperty ("basedOn", before.fingerprint);
    root->setProperty ("project", before.projectName);
    root->setProperty ("settings", settings.toVar());
    root->setProperty ("before", summaryOf (before));
    root->setProperty ("after", summaryOf (after));
    juce::Array<juce::var> st;
    for (auto& s : stages)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("mode", modeId (s.mode)); o->setProperty ("rounds", s.rounds); o->setProperty ("summary", s.summary);
        o->setProperty ("notes", juce::var (s.notes)); o->setProperty ("loudnessLufs", r1 (s.lufs)); o->setProperty ("truePeakDb", r1 (s.truePeak));
        st.add (juce::var (o));
    }
    root->setProperty ("stages", st);
    juce::Array<juce::var> tr;
    for (auto& t : before.tracks)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", t.id); o->setProperty ("name", t.name); o->setProperty ("role", roleId (t.role));
        o->setProperty ("beforeLufs", r1 (t.postLoudness));
        if (auto* a = after.find (t.id)) o->setProperty ("afterLufs", r1 (a->postLoudness));
        tr.add (juce::var (o));
    }
    root->setProperty ("tracks", tr);
    root->setProperty ("notes", juce::var (plan.notes));
    root->setProperty ("rejected", juce::var (rejected));
    return juce::var (root);
}

}
