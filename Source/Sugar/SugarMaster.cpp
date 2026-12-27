#include "SugarLocal.h"

// =============================================================================
//  sugar. — Master: the finished mix, ready to release
//
//  Gentle tone correction toward where finished masters of the genre usually sit
//  (never more than 2.5 dB anywhere), optional glue compression, and a true-peak
//  limiter to the loudness target under the ceiling (-1 dBTP by default). The
//  target is a goal: the evaluation stops short of it, and says so, when getting
//  there would flatten the song.
// =============================================================================
namespace rs::sugar::local
{

namespace
{
    T masterAsTrack (const S& s)
    {
        T t; t.id = -1; t.name = "Master"; t.kind = "master"; t.m = s.master; t.fx = s.masterFx; t.vol = s.masterVolume;
        return t;
    }
    bool isLimiter (const Fx& f) { return ! f.bypassed && (f.type == "builtin:limiter" || f.type.containsIgnoreCase ("limit") || f.type.containsIgnoreCase ("maximi")); }
}

Plan proposeMaster (const S& s, const Knobs& k)
{
    Plan plan;
    plan.mode = Mode::Master;
    const Genre& g = *k.genre;
    const T master = masterAsTrack (s);
    const auto& m = s.master;
    if (m.loudness < -70.0f) { plan.summary = "Master: the song is silent."; return plan; }
    const float scale = 0.6f + 0.6f * k.intensity;

    // ---- tone: only where the mix is clearly away from the genre's usual balance ----
    {
        const auto target = tonalTarget (g);
        float dev[numBands];
        for (int b = 0; b < numBands; ++b) dev[b] = m.bands[b] - target[(size_t) b];
        std::vector<float> mids { dev[3], dev[4], dev[5], dev[6], dev[7] };
        std::sort (mids.begin(), mids.end());
        for (auto& d : dev) d -= mids[2];   // compare shapes, not levels
        auto powAvg = [&] (std::initializer_list<int> bs) { double e = 0, f = 0; for (int b : bs) { e += std::pow (10.0, m.bands[b] / 10.0); f += std::pow (10.0, (target[(size_t) b] + mids[2]) / 10.0); } return (float) (10.0 * std::log10 (e / f)); };
        EqBuilder eq (master, -1);
        auto move = [&] (int type, float hz, float q, float d, float limit, const juce::String& what)
        {
            if (std::abs (d) <= limit) return;
            const float gain = -juce::jlimit (-2.5f, 2.5f, (std::abs (d) - limit + 1.0f) * 0.5f * scale * (d > 0 ? 1.0f : -1.0f));
            if (std::abs (gain) < 0.5f) return;
            EqBuilder::Band b; b.type = type; b.freq = hz; b.q = q; b.gain = gain;
            b.why = what + " is " + signedDb (d) + " against " + g.name + " masters";
            eq.add (b);
        };
        if (! master.hasAny ({ "eq", "dyneq", "tubeeq", "coloreq" }) || master.find ("builtin:dyneq") != nullptr)
        {
            move (0, 100.0f, 0.7f, powAvg ({ 0, 1 }), 2.5f, "the low end (20-120 Hz)");
            move (1, 300.0f, 0.8f, powAvg ({ 2, 3 }), 2.5f, "120-500 Hz");
            move (1, 3000.0f, 0.8f, dev[6], 2.5f, "2-4 kHz");
            move (2, 10000.0f, 0.7f, powAvg ({ 8, 9 }), 3.0f, "the air (8-20 kHz)");
            if (eq.count() > 0) eq.emit (plan, "Master tone");
        }
        else plan.notes.add ("Master: your own EQ is on the master, so Sugar leaves the tone to it.");
    }

    // ---- glue ----
    const bool hasComp = master.hasAny ({ "buscomp", "compressor", "multiband" });
    if (! hasComp && (k.targetPreset != "dynamic" || k.intensity > 0.6f) && g.compression * (0.4f + k.intensity) >= 0.2f)
    {
        const float ratio = juce::jlimit (1.3f, 3.0f, 1.5f + 1.2f * g.compression * k.intensity);
        const float above = 3.0f - 2.0f * k.intensity;
        addInsert (plan, -1, "builtin:buscomp", -1,
                   { { "threshold", juce::jlimit (-40.0f, 0.0f, m.p50 + above) }, { "ratio", ratio }, { "knee", 6.0f }, { "attack", 30.0f }, { "relpeak", 100.0f }, { "relrms", 300.0f },
                     { "schp", 90.0f }, { "link", 100.0f }, { "makeup", 0.0f }, { "mix", 100.0f } },
                   "Master glue: " + juce::String (ratio, 1) + ":1 from " + signedDb (above) + " over the song's median level, 30 ms attack so the hits pass, the low end below 90 Hz doesn't drive it.");
    }
    else if (hasComp) plan.notes.add ("Master: there's already a compressor on the master, so no glue was added.");

    // ---- loudness ----
    const float pre = m.loudness - gainToDb (juce::jmax (0.01f, s.masterVolume));   // before the master fader
    const float release = k.targetPreset == "dynamic" || k.targetPreset == "streaming" ? 150.0f : 80.0f;
    const Fx* limiter = nullptr;
    for (auto& f : master.fx) if (isLimiter (f)) limiter = &f;
    float gain = juce::jlimit (0.0f, 24.0f, k.targetLufs - pre);
    if (limiter != nullptr && ! limiter->builtin)
    {
        plan.notes.add ("Master: a limiter plugin is on the master; Sugar can't set it, so the loudness target is left to you.");
    }
    else if (limiter != nullptr)
    {
        auto param = [&] (const juce::String& id, float v, const juce::String& why) { ParamChange c; c.trackId = -1; c.fxUid = limiter->uid; c.param = id; c.value = v; c.why = why; plan.params.push_back (c); };
        param ("truepeak", 1.0f, "Master: true-peak detection on your Limiter, so nothing goes over " + juce::String (k.ceiling, 1) + " dBTP after conversion.");
        param ("ceiling", k.ceiling, "Master: ceiling " + juce::String (k.ceiling, 1) + " dBTP.");
        param ("gain", gain, "Master: " + signedDb (gain) + " into your Limiter toward " + juce::String (k.targetLufs, 0) + " LUFS (" + k.targetPreset + ").");
    }
    else
    {
        addInsert (plan, -1, "builtin:limiter", -1, { { "gain", gain }, { "ceiling", k.ceiling }, { "release", release }, { "truepeak", 1.0f } },
                   "Master: true-peak limiter, " + signedDb (gain) + " toward " + juce::String (k.targetLufs, 0) + " LUFS (" + k.targetPreset + "), ceiling " + juce::String (k.ceiling, 1) + " dBTP.");
    }
    // the master fader comes after the master effects: at unity the ceiling holds; lower only when the song is already louder than the target
    {
        float mv = 1.0f;
        if (pre > k.targetLufs + 0.3f) mv = dbToGain (k.targetLufs - pre);
        if (std::abs (gainToDb (mv / juce::jmax (0.01f, s.masterVolume))) >= 0.1f)
        {
            plan.master.volume = juce::jlimit (0.0f, 1.5f, mv);
            plan.master.why = mv < 1.0f ? "The song is already " + signedDb (pre - k.targetLufs) + " over the target: the master fader brings it down."
                                        : "Master fader to unity: it comes after the limiter, so the ceiling holds exactly.";
        }
    }
    plan.summary << "Master (" << g.name << ", " << juce::String (k.targetLufs, 0) << " LUFS, ceiling " << juce::String (k.ceiling, 1) << " dBTP): from "
                 << juce::String (m.loudness, 1) << " LUFS / " << juce::String (m.truePeak, 1) << " dBTP.";
    return plan;
}

}
