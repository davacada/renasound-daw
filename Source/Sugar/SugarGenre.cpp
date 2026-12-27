#include "SugarGenre.h"

namespace rs::sugar
{

const std::vector<Genre>& genres()
{
    using R = Role;
    static const std::vector<Genre> list {
        { "latin", "Latin / Cumbia", { { R::Percussion, 2.5f }, { R::HiHat, 1.0f }, { R::Harmonic, 0.5f }, { R::Kick, -1.0f }, { R::Bass, 0.5f }, { R::Lead, 0.5f } },
          0.5f, 0.5f, 9.0f, 0.6f, 0.5f, 0.6f, 0.2f, 0.1f, "balanced" },
        { "reggaeton", "Reggaeton", { { R::Kick, 1.0f }, { R::Drums, 1.0f }, { R::Snare, 1.5f }, { R::Bass, 1.0f }, { R::Percussion, -0.5f }, { R::Harmonic, -1.0f } },
          0.7f, 0.7f, 12.0f, 0.5f, 0.35f, 0.6f, 0.6f, 0.2f, "modern" },
        { "pop", "Pop", { { R::BackingVocal, 0.5f } },
          0.6f, 0.5f, 10.0f, 0.6f, 0.5f, 0.5f, 0.1f, 0.3f, "modern" },
        { "electronic", "Electronic", { { R::Kick, 1.5f }, { R::Drums, 1.5f }, { R::Bass, 1.5f }, { R::Harmonic, 1.0f }, { R::BackingVocal, 0.5f }, { R::Fx, 2.0f } },
          0.7f, 0.6f, 12.0f, 0.8f, 0.6f, 0.5f, 0.6f, 0.4f, "modern" },
        { "hiphop", "Hip-hop", { { R::Kick, 1.0f }, { R::Snare, 1.0f }, { R::Bass, 2.0f }, { R::Harmonic, -2.0f }, { R::Percussion, -1.0f } },
          0.6f, 0.7f, 12.0f, 0.4f, 0.3f, 0.4f, 0.7f, 0.0f, "modern" },
        { "rock", "Rock", { { R::Kick, -0.5f }, { R::Snare, 2.0f }, { R::Bass, -0.5f }, { R::Harmonic, 3.0f }, { R::HiHat, 1.0f } },
          0.6f, 0.6f, 10.0f, 0.6f, 0.45f, 0.3f, 0.1f, 0.1f, "balanced" },
        { "jazz", "Jazz", { { R::Kick, -4.0f }, { R::Drums, -3.0f }, { R::Snare, -3.0f }, { R::Bass, -0.5f }, { R::Harmonic, 3.0f }, { R::Lead, 1.0f }, { R::HiHat, 2.0f } },
          0.2f, 0.3f, 0.0f, 0.5f, 0.55f, 0.2f, -0.3f, 0.0f, "dynamic" },
        { "folk", "Folk / Acoustic", { { R::Kick, -3.0f }, { R::Drums, -3.0f }, { R::Snare, -2.5f }, { R::Bass, -1.5f }, { R::Harmonic, 3.0f }, { R::BackingVocal, 1.0f } },
          0.35f, 0.3f, 0.0f, 0.5f, 0.5f, 0.3f, -0.3f, 0.1f, "streaming" },
        { "cinematic", "Cinematic", { { R::Harmonic, 4.0f }, { R::Fx, 4.0f }, { R::Percussion, 3.0f }, { R::Kick, -2.0f }, { R::Lead, 2.0f } },
          0.2f, 0.3f, 0.0f, 0.9f, 0.8f, 0.4f, 0.0f, 0.0f, "dynamic" },
        { "custom", "Custom", {},
          0.5f, 0.5f, 10.0f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, "streaming" } };
    return list;
}

const Genre& genreById (const juce::String& id)
{
    for (auto& g : genres()) if (g.id == id) return g;
    return genres()[2];   // pop
}

const std::vector<LoudnessPreset>& loudnessPresets()
{
    static const std::vector<LoudnessPreset> p { { "dynamic", "Dynamic", -16.0f }, { "streaming", "Streaming", -14.0f }, { "balanced", "Balanced", -12.0f },
                                                 { "modern", "Modern", -10.0f }, { "loud", "Loud", -8.0f } };
    return p;
}

float presetLufs (const juce::String& id, float fallback)
{
    for (auto& p : loudnessPresets()) if (p.id == id) return p.lufs;
    return fallback;
}

// -----------------------------------------------------------------------------
//  Automatic: points for each genre from what the session gives away
// -----------------------------------------------------------------------------
const Genre& guessGenre (const juce::var& a, juce::StringArray& reasons)
{
    std::map<juce::String, float> score;
    std::map<juce::String, juce::StringArray> why;
    auto add = [&] (const juce::String& g, float pts, const juce::String& w) { score[g] += pts; if (w.isNotEmpty()) why[g].addIfNotAlreadyThere (w); };

    juce::String names = " " + a["project"].toString().toLowerCase() + " ";
    std::map<Role, int> roles;
    float lowShare = -150;
    if (auto* arr = a["tracks"].getArray())
        for (auto& t : *arr)
        {
            names << t["name"].toString().toLowerCase() << " " << t["instrument"].toString().toLowerCase() << " ";
            if (! (bool) t["mute"] && (double) t["preFader"]["active"] > 0.02) ++roles[roleFromId (t["identification"]["role"].toString())];
        }
    {
        const auto& b = a["master"]["output"]["bandsDb"];
        const double sub = std::pow (10.0, (double) b["sub"] / 10.0), bass = std::pow (10.0, (double) b["bass"] / 10.0);
        lowShare = (float) (10.0 * std::log10 (sub + bass + 1e-12));
    }
    const double bpm = (double) a["bpm"];
    auto inRange = [bpm] (double lo, double hi) { return (bpm >= lo && bpm <= hi) || (bpm >= lo * 2 && bpm <= hi * 2); };
    auto nameHas = [&] (std::initializer_list<const char*> words) { for (auto* w : words) if (names.contains (w)) return true; return false; };

    // names say the most
    if (nameHas ({ "cumbia", "guiro", "güiro", "conga", "bongo", "timbal", "accordion", "acordeon", "salsa", "bachata", "merengue", "latin" })) add ("latin", 3.0f, "Latin instruments or words in the names");
    if (nameHas ({ "reggaeton", "dembow", "perreo", "trap latino" })) add ("reggaeton", 3.0f, "reggaeton / dembow in the names");
    if (nameHas ({ "808", "rap", "trap", "boom bap", "hip hop", "hiphop" })) add ("hiphop", 2.5f, "rap / 808 in the names");
    if (nameHas ({ "synth", "techno", "house", "edm", "drop", "riser", "arp" })) add ("electronic", 1.5f, "synths and electronic words in the names");
    if (nameHas ({ "guitar", "gtr", "distortion", "amp", "overdrive" })) add ("rock", 1.0f, "guitars in the names");
    if (nameHas ({ "upright", "double bass", "brush", "ride", "sax", "trumpet", "jazz", "swing" })) add ("jazz", 1.5f, "jazz instruments in the names");
    if (nameHas ({ "acoustic", "ukulele", "ukelele", "ukilele", "banjo", "mandolin", "fiddle", "folk" })) add ("folk", 1.5f, "acoustic instruments in the names");
    if (nameHas ({ "strings", "orchestra", "choir", "score", "cinematic", "trailer", "brass", "timpani" })) add ("cinematic", 1.5f, "orchestral words in the names");

    // what plays
    const int drums = roles[Role::Kick] + roles[Role::Snare] + roles[Role::Drums] + roles[Role::HiHat];
    const bool vocals = roles[Role::LeadVocal] + roles[Role::BackingVocal] > 0;
    if (drums == 0) { add ("folk", 1.5f, "no drums"); add ("cinematic", vocals ? 0.5f : 1.5f, "no drums"); add ("jazz", 0.5f, "no drums"); }
    if (roles[Role::Percussion] >= 2) add ("latin", 1.5f, "several percussion parts");
    if (lowShare > -4.0f && drums > 0) { add ("reggaeton", 1.0f, "a heavy low end"); add ("hiphop", 1.0f, "a heavy low end"); add ("electronic", 1.0f, "a heavy low end"); }
    if (lowShare < -9.0f) { add ("folk", 1.0f, "a light low end"); add ("jazz", 1.0f, "a light low end"); add ("rock", 0.5f, "a light low end"); }
    if (! vocals && drums > 0) add ("electronic", 1.0f, "instrumental with drums");

    // tempo
    if (drums > 0 && inRange (86, 104)) { add ("reggaeton", 1.0f, juce::String (juce::roundToInt (bpm)) + " BPM (reggaeton tempo)"); add ("latin", 0.5f, "a Latin tempo"); }
    if (drums > 0 && inRange (118, 132)) add ("electronic", 1.0f, juce::String (juce::roundToInt (bpm)) + " BPM (dance tempo)");
    if (drums > 0 && (inRange (70, 95))) add ("hiphop", 0.5f, "a hip-hop tempo");
    add ("pop", 1.0f, "");   // the neutral choice when nothing stands out

    juce::String best = "pop"; float bestScore = 0;
    for (auto& [g, s] : score) if (s > bestScore) { best = g; bestScore = s; }
    if (best == "pop") reasons = { "nothing points clearly to a style: Pop, the neutral starting point" };
    else reasons = why[best];
    return genreById (best);
}

// -----------------------------------------------------------------------------
//  Tonal targets. The base is the average of two commercial reggaeton masters as
//  Sugar's own analysis measures them (see docs/Sugar.md); other genres tilt it by
//  their low-end and air settings. Master only nudges toward it, never matches it.
// -----------------------------------------------------------------------------
std::array<float, numBands> tonalTarget (const Genre& g)
{
    // 20-60, 60-120, 120-250, 250-500, 500-1k, 1-2k, 2-4k, 4-8k, 8-12k, 12-20k Hz
    std::array<float, numBands> t { -6.3f, -3.9f, -10.2f, -11.8f, -10.4f, -12.0f, -18.2f, -20.4f, -24.4f, -32.2f };
    const float lowFromBase = g.lowEnd - 0.6f, airFromBase = g.air - 0.2f;   // the base is reggaeton (0.6 / 0.2)
    t[0] += 5.0f * lowFromBase; t[1] += 3.5f * lowFromBase; t[2] += 1.0f * lowFromBase;
    t[7] += 2.0f * airFromBase; t[8] += 3.0f * airFromBase; t[9] += 3.0f * airFromBase;
    return t;
}

}
