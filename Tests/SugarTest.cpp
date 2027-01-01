// RenderTest modes for Sugar 0.3: how the creative direction is read, priorities and the level window
#include <JuceHeader.h>
#include "../Source/Sugar/SugarIntent.h"
#include "../Source/Sugar/SugarLocal.h"
#include "../Source/Sugar/SugarPlan.h"
#include "../Source/Sugar/SugarProvider.h"
#include <iostream>

namespace
{
    using namespace rs::sugar;

    bool check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        return ok;
    }

    const IntentRule* ruleFor (const MixIntent& i, RuleKind k, Role r, const juce::String& name = {})
    {
        return i.find (k, r, name);
    }

    bool intentTests()
    {
        bool ok = true;
        const juce::StringArray none;
        auto read = [&] (const char* text, const juce::StringArray& names = {})
        {
            auto i = readMixIntent (juce::String (juce::CharPointer_UTF8 (text)), names);
            std::cout << "  \"" << juce::String (juce::CharPointer_UTF8 (text)) << "\"  ->  " << i.describe().joinIntoString (" | ") << "\n";
            return i;
        };

        std::cout << "direction -> rules\n";
        {
            auto i = read ("keep the kick punchy");
            ok &= check (! i.excluded (Role::Kick, "kick"), "\"keep the kick punchy\" does not leave the kick alone");
            auto* r = ruleFor (i, RuleKind::Punch, Role::Kick);
            ok &= check (r != nullptr && r->keepOnly, "... it looks after the kick's punch");
            ok &= check (i.allows (Role::Kick, "kick", Proc::Level) && i.allows (Role::Kick, "kick", Proc::Transient) && i.allows (Role::Kick, "kick", Proc::CorrectiveEq),
                         "... and the kick can still be levelled, shaped and corrected");
        }
        {
            auto i = read ("leave the bass alone");
            ok &= check (i.excluded (Role::Bass, "bass"), "\"leave the bass alone\" excludes the bass");
            bool nothing = true;
            for (auto p : { Proc::Level, Proc::Pan, Proc::CorrectiveEq, Proc::ToneEq, Proc::Cut, Proc::Dynamics, Proc::Transient, Proc::Space, Proc::Width, Proc::Saturation })
                nothing = nothing && ! i.allows (Role::Bass, "bass", p);
            ok &= check (nothing, "... nothing at all is allowed on it");
            ok &= check (i.allows (Role::Kick, "kick", Proc::Cut), "... the kick is not affected");
        }
        {
            auto i = read ("keep the vocal level");
            ok &= check (! i.allows (Role::LeadVocal, "vox", Proc::Level) && i.allows (Role::LeadVocal, "vox", Proc::ToneEq) && ! i.excluded (Role::LeadVocal, "vox"),
                         "\"keep the vocal level\": fader protected, EQ still allowed");
        }
        {
            auto i = read ("don't turn the vocal down");
            ok &= check (! i.allows (Role::LeadVocal, "vox", Proc::Level), "\"don't turn the vocal down\" protects its level");
        }
        {
            auto i = read ("keep the guitar's natural sound");
            ok &= check (i.has (RuleKind::PreserveCharacter, Role::Harmonic, "gtr") && ! i.allows (Role::Harmonic, "gtr", Proc::ToneEq) && ! i.allows (Role::Harmonic, "gtr", Proc::Dynamics)
                             && i.allows (Role::Harmonic, "gtr", Proc::Level) && i.allows (Role::Harmonic, "gtr", Proc::CorrectiveEq),
                         "\"natural sound\": no tone EQ or compression, but level and corrective EQ are fine");
        }
        {
            auto i = read ("keep the reverb on the vocals");
            ok &= check (i.has (RuleKind::ProtectEffects, Role::LeadVocal, "v") && ! i.allows (Role::LeadVocal, "v", Proc::Space) && ! i.allows (Role::LeadVocal, "v", Proc::ChangeExistingFx)
                             && i.allows (Role::LeadVocal, "v", Proc::Level),
                         "\"keep the reverb on the vocals\": effects protected, the vocal can still move");
        }
        {
            auto i = read ("don't compress the drums");
            ok &= check (! i.allows (Role::Kick, "k", Proc::Dynamics) && ! i.allows (Role::Snare, "s", Proc::Dynamics) && i.allows (Role::Kick, "k", Proc::Level),
                         "\"don't compress the drums\": no dynamics on any drum, levels fine");
        }
        {
            auto i = read ("don't cut the bass");
            ok &= check (! i.allows (Role::Bass, "b", Proc::Cut) && i.allows (Role::Bass, "b", Proc::ToneEq) && ! i.excluded (Role::Bass, "b"), "\"don't cut the bass\": no cuts, the rest allowed");
        }
        {
            auto i = read ("vocals up a bit, bass down 2 dB");
            ok &= check (std::abs (i.levelDb (Role::LeadVocal, "v") - 1.5f) < 0.01f && std::abs (i.levelDb (Role::Bass, "b") + 2.0f) < 0.01f, "amounts: \"a bit\" = +1.5, \"2 dB\" = -2");
        }
        {
            auto i = read ("the kick and bass are fighting");
            auto* r = ruleFor (i, RuleKind::Resolve, Role::Kick);
            ok &= check (r != nullptr && r->other.matches (Role::Bass, "b") && i.allows (Role::Bass, "b", Proc::Level), "\"fighting\": separate kick and bass (nothing excluded)");
        }
        {
            auto i = read ("the piano is the star, pads in the background");
            ok &= check (i.priorityFor (Role::Harmonic, "piano") == Priority::Foreground, "\"the star\" -> foreground");
            auto j = read ("pads in the background");
            ok &= check (j.priorityFor (Role::Harmonic, "pad") == Priority::Atmospheric && std::abs (j.levelDb (Role::Harmonic, "pad")) < 0.01f,
                         "\"in the background\" -> atmosphere, not a level cut");
        }
        {
            auto i = read ("bass louder and kick punchy");
            auto* p = ruleFor (i, RuleKind::Punch, Role::Kick);
            ok &= check (i.levelDb (Role::Bass, "b") > 1.0f && i.levelDb (Role::Kick, "k") == 0.0f && p != nullptr && ! p->keepOnly, "\"and\" with two wishes: each part gets its own");
        }
        {
            auto i = read ("leave the guitar and the piano alone");
            ok &= check (i.excluded (Role::Harmonic, "guitar") && i.rules.size() == 2, "\"leave the guitar and the piano alone\": both");
        }
        {
            auto i = read ("make the kick and snare punchy");
            ok &= check (i.has (RuleKind::Punch, Role::Kick, "k") && i.has (RuleKind::Punch, Role::Snare, "s"), "\"kick and snare punchy\": both get the quality");
        }
        {
            auto i = read ("keep the low end tight");
            ok &= check (i.has (RuleKind::Tight, Role::Kick, "k") && i.has (RuleKind::Tight, Role::Bass, "b") && ! i.excluded (Role::Bass, "b"), "\"keep the low end tight\": kick and bass, controlled, not excluded");
        }
        {
            auto i = read ("keep the ukulele");
            ok &= check (i.excluded (Role::Harmonic, "uke"), "a bare \"keep X\" still means as it is");
        }
        {
            auto i = read ("dry vocals");
            ok &= check (! i.allows (Role::LeadVocal, "v", Proc::Space) && i.allows (Role::LeadVocal, "v", Proc::Dynamics), "\"dry vocals\": no reverb or delay");
        }
        {
            auto i = read ("no toques el bajo, la voz más presente");
            auto* p = ruleFor (i, RuleKind::Presence, Role::LeadVocal);
            ok &= check (i.excluded (Role::Bass, "bajo") && p != nullptr && ! p->keepOnly, "Spanish: \"no toques el bajo\", \"la voz más presente\"");
        }
        {
            juce::StringArray names { "Guitar 1", "Guitar 2" };
            auto i = read ("Guitar 2 up", names);
            ok &= check (i.levelDb (Role::Harmonic, "Guitar 2") > 1.0f && i.levelDb (Role::Harmonic, "Guitar 1") == 0.0f, "a track by its name, not every guitar");
        }
        {
            auto i = read ("make it shimmer like glass");
            ok &= check (i.rules.empty() && i.unknown.contains ("shimmer"), "words it can't use are listed, not guessed");
        }
        {
            auto i = read ("keep the kick punchy and the bass warm, separate them");
            ok &= check (i.has (RuleKind::Punch, Role::Kick, "k") && i.has (RuleKind::Weight, Role::Bass, "b") && ! i.excluded (Role::Kick, "k") && ! i.excluded (Role::Bass, "b"),
                         "the Cumbia brief: kick punch and bass weight both looked after");
        }
        return ok;
    }

    bool windowTests()
    {
        bool ok = true;
        std::cout << "priorities and the level window\n";
        using namespace rs::sugar::local;
        ok &= check (usualOffset (Role::Harmonic, Priority::Foreground, nullptr) > usualOffset (Role::Harmonic, Priority::Supporting, nullptr), "a foreground part sits higher than the same part supporting");
        ok &= check (usualOffset (Role::Harmonic, Priority::Atmospheric, nullptr) <= -9.0f, "atmosphere sits behind");
        ok &= check (usualOffset (Role::Percussion, Priority::Foundation, nullptr) > usualOffset (Role::Percussion, Priority::Supporting, nullptr), "percussion that drives the groove sits higher");

        S s;
        T v; v.id = 1; v.name = "Vox"; v.role = Role::LeadVocal; v.L = -18; v.m.active = 0.6f; s.tracks.push_back (v);
        T b; b.id = 2; b.name = "Bass"; b.role = Role::Bass; b.L = -27; b.m.active = 0.9f; s.tracks.push_back (b);
        T p; p.id = 3; p.name = "Piano"; p.role = Role::Harmonic; p.L = -24.5f; p.m.active = 0.9f; s.tracks.push_back (p);
        Knobs k; k.intensity = 0.5f;
        for (auto& t : s.tracks) k.prio[t.id] = t.role == Role::LeadVocal ? Priority::Foreground : t.role == Role::Bass ? Priority::Foundation : Priority::Supporting;
        const float gb = levelGap (s, k, s.tracks[1]);
        ok &= check (gb > 3.5f && gb < 4.5f, "bass 9 LU under the vocal (usual -3, window 2 wide): " + juce::String (gb, 1) + " dB to come up");
        ok &= check (std::abs (levelGap (s, k, s.tracks[2])) < 0.01f, "piano inside its window: no move");
        k.prio[3] = Priority::Foreground;
        ok &= check (levelGap (s, k, s.tracks[2]) > 2.0f, "the same piano as the foreground: it should come up");
        k.intent = readMixIntent ("bass down 3 dB", {});
        ok &= check (levelGap (s, k, s.tracks[1]) < 2.0f, "the person's wish moves the window");
        k.intent = readMixIntent ("keep the bass level", {});
        ok &= check (! k.may (s.tracks[1], Proc::Level), "a protected level can't move");
        return ok;
    }
}

int sugarTests (int argc, char** argv)
{
    juce::ignoreUnused (argc);
    const juce::String mode (argv[1]);
    if (mode == "--sugar3intent")
    {
        bool ok = intentTests();
        ok &= windowTests();
        std::cout << (ok ? "ALL OK" : "SOME FAILED") << "\n";
        return ok ? 0 : 1;
    }
    if (mode == "--sugar3propose" && argc >= 4)
    {
        // --sugar3propose <analysis.json> <mode> [direction]: the local engine's first proposal for a saved analysis (no audio)
        juce::ScopedJuceInitialiser_GUI gui;
        Settings st; const juce::String m (argv[3]);
        st.mode = m == "clean" ? Mode::Clean : m == "mix" ? Mode::Mix : m == "master" ? Mode::Master : Mode::Balance;
        if (argc >= 5) st.direction = juce::String (juce::CharPointer_UTF8 (argv[4]));
        auto provider = createLocalProvider();
        juce::String err;
        const auto json = provider->propose (juce::File (argv[2]).loadFileAsString(), juce::JSON::toString (st.toVar()), err);
        if (json.isEmpty()) { std::cout << "error: " << err << "\n"; return 1; }
        juce::StringArray problems;
        const auto plan = Plan::fromJson (json, problems);
        std::cout << plan.summary << "\n";
        for (auto& n : plan.notes) std::cout << "  note: " << n << "\n";
        for (auto& t : plan.tracks) std::cout << "  track " << t.trackId << (t.volume ? " vol " + juce::String (*t.volume, 3) : juce::String()) << (t.pan ? " pan " + juce::String (*t.pan, 2) : juce::String()) << " | " << t.why << "\n";
        for (auto& f : plan.inserts) std::cout << "  + " << f.trackId << " " << f.type << " | " << f.why << "\n";
        return 0;
    }
    std::cout << "unknown sugar test\n";
    return 2;
}
