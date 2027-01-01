#include "SugarLocal.h"

// =============================================================================
//  sugar. — Clean: corrective work only, all of it with RENASOUND's own effects
//
//  Low end nobody hears (rumble under a voice, DC), mud and harsh spots that are
//  measured, not guessed, ringing resonances, sibilance, steady background noise
//  on voices, and vocals whose level jumps around. Everything is an effect added
//  in front of the track's own chain (or a free band of a Dynamic EQ that's
//  already there), so all of it can be switched off, compared and undone.
//
//  What it never does: high-pass a kick or a bass above the subsonic range, treat
//  quiet passages, breaths or reverb tails as noise (the noise measurement needs
//  steady, flat-spectrum sound), or gate instruments.
// =============================================================================
namespace rs::sugar::local
{

namespace
{
    float roleLowCut (const T& t)
    {
        switch (t.role)
        {
            case Role::LeadVocal:    return (t.m.lowPeak > 0 && t.m.lowPeak < 110.0f && t.m.bands[1] > -14.0f) ? 60.0f : 80.0f;
            case Role::BackingVocal: return 110.0f;
            case Role::HiHat:        return 250.0f;
            case Role::Lead:         return 60.0f;
            case Role::Percussion:   return t.m.lowPeak > 0 ? juce::jlimit (40.0f, 100.0f, 0.5f * t.m.lowPeak) : 60.0f;
            case Role::Harmonic:     return t.m.lowPeak > 0 ? juce::jlimit (30.0f, 60.0f, 0.5f * t.m.lowPeak) : 40.0f;
            case Role::Fx:           return 40.0f;
            default:                 return 0.0f;   // kick, bass, drums, unknown: only subsonic / DC
        }
    }

    juce::String partName (const T& t) { return t.name; }
}

Plan proposeClean (const S& s, const Knobs& k)
{
    Plan plan;
    plan.mode = Mode::Clean;
    const float scale = 0.6f + 0.6f * k.intensity;   // how much of each measured problem to take away
    int eqTracks = 0, deEss = 0, noise = 0, comps = 0;
    juce::StringArray skipped;

    for (auto& t : s.tracks)
    {
        if (! t.usable() || k.kept (t)) continue;
        const auto& m = t.m;
        const bool hasLowCut = (t.find ("builtin:eq") && t.find ("builtin:eq")->p ("lowCut", 20) > 25.0f)
                            || (t.find ("builtin:dyneq") && t.find ("builtin:dyneq")->p ("hpf", 20) > 21.0f);
        int position = 0;

        // ---- steady background noise on a voice ----
        const bool eqOk = k.may (t, Proc::CorrectiveEq), cutOk = k.may (t, Proc::Cut), dynOk = k.may (t, Proc::Dynamics);
        if (t.isVocal() && t.kind == "audio" && m.noiseConf >= 0.5f && m.snr > 0 && m.snr < 50.0f)
        {
            if (t.hasAny ({ "voiceclean", "noisegate" })) skipped.add (t.name + ": noise found, but a noise effect is already on it");
            else
            {
                const float amount = juce::jlimit (15.0f, 70.0f, (50.0f - m.snr) * 1.5f * scale);
                addInsert (plan, t.id, "builtin:voiceclean", position++, { { "noise", amount }, { "reverb", 0.0f }, { "voice", 0.0f }, { "smooth", 50.0f }, { "listen", 0.0f } },
                           t.name + ": steady background noise " + juce::String (m.snr, 0) + " dB under the voice (measured in " + juce::String (juce::roundToInt (m.noiseConf * 10)) + " quiet stretches); Voice Cleaner takes it down.");
                ++noise;
            }
        }
        else if (! t.isVocal() && m.noiseConf >= 0.5f && m.snr > 0 && m.snr < 40.0f)
            plan.notes.add (t.name + ": steady noise about " + juce::String (m.snr, 0) + " dB under the part. Clean doesn't gate instruments (their tails would be cut); a Noise Gate by hand may help.");

        // ---- EQ: low end, mud, harshness, resonances ----
        EqBuilder eq (t, position);
        const float cut = roleLowCut (t);
        if (! hasLowCut && cutOk)
        {
            if (cut > 0 && m.lowEdge > 0 && m.lowEdge < 0.8f * cut)
                eq.lowCut (cut, "1% of its energy sits below " + hzText (m.lowEdge) + ", under where a " + juce::String (roleName (t.role)) + " plays");
            else if ((m.lowEdge > 0 && m.lowEdge < 18.0f) || m.dc > -50.0f)
                eq.lowCut (m.dc > -50.0f && m.lowEdge >= 18.0f ? 21.0f : 25.0f, m.dc > -50.0f ? "DC offset (" + juce::String (m.dc, 0) + " dBFS) eats headroom"
                                                                                                : "energy below 20 Hz that nobody hears but the limiter does");
        }
        const bool tonal = t.isVocal() || t.role == Role::Harmonic || t.role == Role::Lead;
        // mud: 250-500 Hz well over the mids that carry the voice. Only for low voices (most of their fundamental
        // lies under 250 Hz): in a high voice, a guitar, a ukulele or a conga, 250-500 Hz *is* the fundamental.
        if (t.isVocal() && m.bands[2] > m.bands[4] && juce::jmax (m.bands[4], m.bands[5]) > -25.0f)
        {
            const float allowance = t.role == Role::LeadVocal ? 3.0f : 2.0f;
            const float excess = m.bands[3] - juce::jmax (m.bands[4], m.bands[5]) - allowance;   // 250-500 against 500 Hz-2 kHz
            if (excess > 0.0f && excess <= 10.0f)
            {
                float f = 350.0f;
                for (auto& r : m.res) if (r.hz >= 200.0f && r.hz <= 500.0f) { f = r.hz; break; }
                EqBuilder::Band b; b.type = 1; b.freq = f; b.q = 1.2f; b.dyn = true;
                b.range = -juce::jmin (3.0f, (1.0f + 0.5f * excess) * scale); b.thr = juce::jlimit (-60.0f, 0.0f, detectorLevel (m, f, false));
                b.att = 10; b.rel = 150;
                b.why = "250-500 Hz is " + juce::String (excess + allowance, 1) + " dB over its mids (mud)";
                eq.add (b);
            }
        }
        // harshness: 2-4 kHz over the mids
        if (tonal)
        {
            const float allowance = t.role == Role::Harmonic ? 2.0f : 0.0f;
            const float excess = m.bands[6] - m.bands[4] - allowance;   // 2-4 kHz against 500 Hz-1 kHz
            if (excess > 0.0f && excess <= 12.0f && m.bands[4] > -30.0f)
            {
                EqBuilder::Band b; b.type = 1; b.freq = 3200.0f; b.q = 1.4f; b.dyn = true;
                b.range = -juce::jmin (4.0f, (1.0f + 0.5f * excess) * scale); b.thr = juce::jlimit (-60.0f, 0.0f, detectorLevel (m, 3200.0f, false));
                b.att = 3; b.rel = 80;
                b.why = "2-4 kHz is " + juce::String (excess + allowance, 1) + " dB over 500 Hz-1 kHz (harsh when it gets loud)";
                eq.add (b);
            }
        }
        // resonances: narrow peaks that stay put while the music moves (notes move, rooms and mics don't)
        if (tonal)
            for (auto& r : m.res)
            {
                const bool harsh = r.hz >= 1500.0f && r.hz <= 8000.0f && r.excessDb <= 12.0f;
                const bool boxy = t.isVocal() && r.hz >= 200.0f && r.hz <= 600.0f && r.excessDb <= 12.0f;
                if (! harsh && ! boxy) continue;
                if (eq.hasBandNear (r.hz, 0.3f)) continue;
                EqBuilder::Band b; b.type = 1; b.freq = r.hz; b.q = harsh ? 6.0f : 4.0f; b.dyn = true;
                b.range = -juce::jmin (harsh ? 6.0f : 4.0f, (harsh ? 0.5f : 0.4f) * r.excessDb * scale);
                b.thr = juce::jlimit (-60.0f, 0.0f, detectorLevel (m, r.hz, false));
                b.att = 2; b.rel = 60;
                b.why = "a resonance at " + hzText (r.hz) + " stands " + juce::String (r.excessDb, 1) + " dB out of its neighbourhood in " + juce::String (juce::roundToInt (r.persistence * 100)) + "% of the song";
                eq.add (b);
            }
        if (! eq.empty() && (! eqOk || ! cutOk)) skipped.add (t.name + ": EQ corrections found, but the direction says " + (eqOk ? "no cuts" : "no EQ") + " on it");
        else if (! eq.empty())
        {
            if (eq.emit (plan, partName (t))) ++position;
            ++eqTracks;
        }

        // ---- sibilance ----
        if (t.isVocal() && m.sib95 > -100.0f && eqOk)
        {
            const float limit = (t.role == Role::LeadVocal ? 3.0f : 1.0f) + (1.0f - k.intensity) * 2.0f;
            if (m.sib95 > limit)
            {
                if (t.hasAny ({ "deesser" })) skipped.add (t.name + ": sibilant, but it already has a De-esser");
                else
                {
                    const float f = m.sibHz >= 4000.0f && m.sibHz <= 10000.0f ? m.sibHz : 6500.0f;
                    addInsert (plan, t.id, "builtin:deesser", position++,
                               { { "freq", f }, { "threshold", juce::jlimit (-50.0f, 0.0f, m.sibP90 + 3.0f) }, { "range", juce::jlimit (3.0f, 9.0f, 3.0f + 5.0f * k.intensity) }, { "mode", 0.0f }, { "listen", 0.0f } },
                               t.name + ": the 's' sounds peak " + juce::String (m.sib95, 1) + " dB over the body of the voice (around " + hzText (f) + "); the De-esser only works on those moments.");
                    ++deEss;
                }
            }
        }

        // ---- a level that jumps around (vocals, lead instruments) ----
        if ((t.isVocal() || t.role == Role::Lead) && m.lra > 7.0f && m.p50 > -60.0f && dynOk)
        {
            if (t.hasAny ({ "compressor", "buscomp", "multiband", "leveler" })) skipped.add (t.name + ": uneven level, but it's already compressed");
            else
            {
                const float release = juce::jlimit (60.0f, 200.0f, (float) (60000.0 / juce::jmax (40.0, s.bpm) / 4.0));
                addInsert (plan, t.id, "builtin:compressor", position++,
                           { { "threshold", juce::jlimit (-60.0f, 0.0f, m.p90 - 6.0f) }, { "ratio", 2.0f + k.intensity }, { "attack", 12.0f }, { "release", release },
                             { "makeup", 0.0f }, { "mix", 100.0f } },
                           t.name + ": its level wanders " + juce::String (m.lra, 1) + " LU from phrase to phrase; a gentle compressor evens it out (the fader makes up the level).");
                ++comps;
            }
        }
    }
    for (auto& x : skipped) plan.notes.add (x);
    plan.summary << "Clean: " << eqTracks << " track" << (eqTracks == 1 ? "" : "s") << " with corrective EQ, " << deEss << " de-essed, " << noise << " denoised, "
                 << comps << " levelled.";
    if (plan.empty()) plan.summary = "Clean: nothing measured needs fixing.";
    return plan;
}

}
