#include "FactoryPresets.h"
#include "Effects.h"

namespace rs
{

namespace
{
    using P = FactoryPreset;

    // ---- Flanger: mode 0 classic / 1 through-zero; sync 0 free, 3 = 1 bar, 4 = 1/2, 5 = 1/4, 6 = 1/8 ----
    const std::vector<P> flanger {
        { "Jet Plane",          { { "rate", 0.12f }, { "depth", 85 }, { "delay", 0.6f }, { "feedback", 80 }, { "stereo", 90 }, { "tone", 14000 }, { "mix", 50 } } },
        { "Slow Sweep",         { { "rate", 0.08f }, { "depth", 70 }, { "delay", 1.2f }, { "feedback", 40 }, { "stereo", 120 }, { "mix", 50 } } },
        { "Through-Zero Tape",  { { "mode", 1 }, { "rate", 0.1f }, { "depth", 70 }, { "delay", 0.4f }, { "feedback", 0 }, { "stereo", 30 }, { "mix", 50 } } },
        { "Through-Zero Jet",   { { "mode", 1 }, { "rate", 0.15f }, { "depth", 80 }, { "delay", 0.4f }, { "feedback", 55 }, { "tone", 9000 }, { "mix", 50 } } },
        { "Metal Robot",        { { "rate", 0.05f }, { "depth", 4 }, { "delay", 6 }, { "feedback", 90 }, { "stereo", 0 }, { "mix", 50 } } },
        { "Quarter-Note Swirl", { { "sync", 5 }, { "depth", 60 }, { "feedback", 60 }, { "stereo", 180 }, { "mix", 50 } } },
        { "One-Bar Rise",       { { "sync", 3 }, { "shape", 1 }, { "depth", 90 }, { "feedback", 70 }, { "mix", 50 } } },
        { "Subtle Shimmer",     { { "rate", 0.6f }, { "depth", 25 }, { "delay", 2 }, { "feedback", 20 }, { "mix", 30 } } },
        { "Hollow (Negative)",  { { "rate", 0.2f }, { "depth", 60 }, { "feedback", -75 }, { "mix", 50 } } },
        { "Vibrato",            { { "rate", 6 }, { "depth", 15 }, { "delay", 3 }, { "feedback", 0 }, { "stereo", 0 }, { "mix", 100 } } },
        { "Drum Bus Whoosh",    { { "sync", 4 }, { "depth", 75 }, { "feedback", 65 }, { "tone", 10000 }, { "mix", 45 } } },
        { "Wide Stereo",        { { "rate", 0.25f }, { "depth", 40 }, { "feedback", 30 }, { "stereo", 180 }, { "mix", 40 } } } };

    // ---- Auto Filter: source 0 LFO / 1 envelope / 2 pedal / 3 random steps; type 0 LP 1 BP 2 HP 3 notch 4 wah;
    //      shape 0 sine 1 tri 2 saw up 3 saw down 4 square 5 random; sync as above, 7 = 1/16, 11 = 1/8 triplet ----
    const std::vector<P> autofilter {
        { "Wah Pedal",            { { "source", 2 }, { "type", 4 }, { "freq", 380 }, { "range", 2.6f }, { "reso", 70 }, { "pedal", 50 } } },
        { "Auto-Wah Funk",        { { "source", 1 }, { "type", 4 }, { "freq", 350 }, { "range", 2.8f }, { "reso", 75 }, { "sens", 65 }, { "attack", 5 }, { "release", 120 } } },
        { "Envelope Bass Quack",  { { "source", 1 }, { "type", 0 }, { "freq", 150 }, { "range", 4 }, { "reso", 70 }, { "sens", 70 }, { "attack", 3 }, { "release", 180 }, { "drive", 20 } } },
        { "Quarter-Note Sweep",   { { "source", 0 }, { "sync", 5 }, { "type", 0 }, { "freq", 300 }, { "range", 4 }, { "reso", 50 } } },
        { "One-Bar Rise",         { { "sync", 3 }, { "shape", 2 }, { "type", 0 }, { "freq", 120 }, { "range", 6 }, { "reso", 45 } } },
        { "Half-Bar High-Pass",   { { "sync", 4 }, { "shape", 3 }, { "type", 2 }, { "freq", 120 }, { "range", 4.5f }, { "reso", 35 } } },
        { "Sixteenth Steps",      { { "source", 3 }, { "sync", 7 }, { "type", 1 }, { "freq", 300 }, { "range", 4 }, { "reso", 60 }, { "glide", 10 } } },
        { "Random Glide",         { { "source", 3 }, { "sync", 6 }, { "type", 0 }, { "freq", 250 }, { "range", 4 }, { "reso", 55 }, { "glide", 70 } } },
        { "Stereo Wobble",        { { "sync", 6 }, { "type", 0 }, { "freq", 200 }, { "range", 4 }, { "reso", 60 }, { "stereo", 90 } } },
        { "Wobble Bass",          { { "sync", 11 }, { "type", 0 }, { "freq", 120 }, { "range", 5 }, { "reso", 72 }, { "drive", 40 } } },
        { "Telephone",            { { "source", 2 }, { "type", 1 }, { "freq", 1000 }, { "range", 0 }, { "reso", 35 }, { "drive", 25 } } },
        { "Notch Sweep",          { { "sync", 4 }, { "type", 3 }, { "freq", 300 }, { "range", 5 }, { "reso", 30 } } },
        { "Pumping High-Pass",    { { "sync", 5 }, { "shape", 3 }, { "type", 2 }, { "freq", 60 }, { "range", 3.5f }, { "reso", 25 }, { "glide", 5 } } },
        { "Talking Lead",         { { "source", 0 }, { "sync", 6 }, { "shape", 1 }, { "type", 4 }, { "freq", 450 }, { "range", 2.2f }, { "reso", 80 }, { "mix", 85 } } } };

    // ---- Distortion: type 0 overdrive 1 tube 2 fuzz 3 hard clip 4 rectify 5 fold 6 crush; bands 0 single 1 multiband ----
    const std::vector<P> distortion {
        { "Warm Overdrive",          { { "type", 0 }, { "drive", 12 }, { "tone", -10 } } },
        { "Tube Saturation",         { { "type", 1 }, { "drive", 9 }, { "bias", 20 }, { "tone", -5 } } },
        { "Crunch Guitar",           { { "type", 0 }, { "drive", 24 }, { "lowcut", 150 }, { "tone", 15 } } },
        { "Fuzz Pedal",              { { "type", 2 }, { "drive", 30 }, { "bias", 25 }, { "tone", -20 }, { "lowcut", 80 } } },
        { "Hard Clipper",            { { "type", 3 }, { "drive", 6 } } },
        { "Octave Rectifier",        { { "type", 4 }, { "drive", 20 }, { "tone", 10 } } },
        { "Wavefolder Lead",         { { "type", 5 }, { "drive", 18 } } },
        { "8-Bit Crush",             { { "type", 6 }, { "drive", 30 } } },
        { "Bass Grit (Multiband)",   { { "bands", 1 }, { "type", 1 }, { "drive", 18 }, { "xlow", 150 }, { "xhigh", 2500 }, { "dlow", 15 }, { "dmid", 100 }, { "dhigh", 50 } } },
        { "Drum Smash (Multiband)",  { { "bands", 1 }, { "type", 0 }, { "drive", 20 }, { "dlow", 60 }, { "dmid", 90 }, { "dhigh", 40 }, { "mix", 70 } } },
        { "Vocal Edge",              { { "type", 1 }, { "drive", 10 }, { "lowcut", 200 }, { "tone", 25 }, { "mix", 45 } } },
        { "Broken Speaker",          { { "type", 3 }, { "drive", 36 }, { "lowcut", 400 }, { "tone", -40 } } },
        { "Parallel Grit",           { { "type", 0 }, { "drive", 30 }, { "mix", 30 } } },
        { "Growl (Multiband Fold)",  { { "bands", 1 }, { "type", 5 }, { "drive", 30 }, { "dlow", 10 }, { "dmid", 100 }, { "dhigh", 80 } } } };

    // ---- Glitch: grid 0 1/4, 1 1/8, 2 1/16; repeat 0 1/4 .. 4 1/64, 5 mixed ----
    const std::vector<P> glitch {
        { "Gentle Stutters",   { { "chance", 20 }, { "prepeat", 80 }, { "preverse", 10 }, { "ptape", 0 }, { "pchop", 10 }, { "ppitch", 0 }, { "phalf", 0 } } },
        { "Beat Repeat 1/16",  { { "grid", 2 }, { "chance", 40 }, { "repeat", 2 }, { "prepeat", 100 }, { "preverse", 0 }, { "ptape", 0 }, { "pchop", 0 }, { "ppitch", 0 }, { "phalf", 0 } } },
        { "Rolls (1/32)",      { { "grid", 1 }, { "chance", 30 }, { "repeat", 3 }, { "prepeat", 100 }, { "preverse", 0 }, { "ptape", 0 }, { "pchop", 0 }, { "ppitch", 0 }, { "phalf", 0 } } },
        { "Reverse Swells",    { { "grid", 0 }, { "chance", 30 }, { "prepeat", 0 }, { "preverse", 100 }, { "ptape", 0 }, { "pchop", 0 }, { "ppitch", 0 }, { "phalf", 0 } } },
        { "Tape Stops",        { { "grid", 0 }, { "chance", 25 }, { "prepeat", 0 }, { "preverse", 0 }, { "ptape", 100 }, { "pchop", 0 }, { "ppitch", 0 }, { "phalf", 0 }, { "smooth", 60 } } },
        { "Chopper",           { { "grid", 1 }, { "chance", 50 }, { "prepeat", 0 }, { "preverse", 0 }, { "ptape", 0 }, { "pchop", 100 }, { "ppitch", 0 }, { "phalf", 0 } } },
        { "Pitch Jumps",       { { "chance", 35 }, { "prepeat", 30 }, { "preverse", 0 }, { "ptape", 0 }, { "pchop", 0 }, { "ppitch", 100 }, { "phalf", 0 } } },
        { "Half-Time Drops",   { { "grid", 0 }, { "chance", 25 }, { "prepeat", 0 }, { "preverse", 0 }, { "ptape", 0 }, { "pchop", 0 }, { "ppitch", 0 }, { "phalf", 100 }, { "smooth", 50 } } },
        { "IDM Mess",          { { "grid", 2 }, { "chance", 60 }, { "repeat", 5 }, { "prepeat", 70 }, { "preverse", 40 }, { "ptape", 10 }, { "pchop", 40 }, { "ppitch", 40 }, { "phalf", 10 } } },
        { "Chaos",             { { "grid", 1 }, { "chance", 70 }, { "repeat", 5 }, { "prepeat", 50 }, { "preverse", 50 }, { "ptape", 50 }, { "pchop", 50 }, { "ppitch", 50 }, { "phalf", 50 } } } };


    // ---- Organ: drawbars db1..db9 (16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1'), 0..8; model 0 tonewheel 1 combo F 2 combo V;
    //      vibrato 0 off 1-3 V1-V3 4-6 C1-C3; rotary 0 off 1 slow 2 fast ----
    std::vector<std::pair<const char*, float>> bars (std::initializer_list<int> d, std::vector<std::pair<const char*, float>> rest)
    {
        static const char* ids[] { "db1", "db2", "db3", "db4", "db5", "db6", "db7", "db8", "db9" };
        std::vector<std::pair<const char*, float>> v;
        int i = 0;
        for (int x : d) v.push_back ({ ids[i++], (float) x });
        v.insert (v.end(), rest.begin(), rest.end());
        return v;
    }
    const std::vector<P> organ {
        { "Full Gospel",        bars ({ 8, 8, 8, 8, 8, 8, 8, 8, 8 }, { { "perc", 0 }, { "vibrato", 6 }, { "rotary", 2 }, { "drive", 45 }, { "click", 50 } }) },
        { "Jazz Ballad",        bars ({ 8, 8, 8, 0, 0, 0, 0, 0, 0 }, { { "perc", 1 }, { "percharm", 1 }, { "percvol", 1 }, { "vibrato", 6 }, { "rotary", 1 }, { "drive", 15 }, { "click", 30 } }) },
        { "Percussive Jazz",    bars ({ 8, 8, 8, 0, 0, 0, 0, 0, 0 }, { { "perc", 1 }, { "percharm", 0 }, { "vibrato", 6 }, { "rotary", 0 }, { "drive", 20 } }) },
        { "Rock Grind",         bars ({ 8, 8, 8, 8, 0, 0, 0, 0, 0 }, { { "perc", 0 }, { "vibrato", 0 }, { "rotary", 2 }, { "drive", 70 }, { "click", 60 }, { "tone", 70 } }) },
        { "Blues Shuffle",      bars ({ 8, 8, 6, 8, 0, 0, 0, 0, 0 }, { { "perc", 1 }, { "percharm", 1 }, { "rotary", 1 }, { "drive", 35 } }) },
        { "Soft Flute",         bars ({ 0, 0, 8, 0, 0, 0, 0, 0, 0 }, { { "perc", 0 }, { "vibrato", 2 }, { "rotary", 1 }, { "drive", 5 }, { "click", 15 }, { "tone", 45 } }) },
        { "Mellow Background",  bars ({ 0, 0, 6, 4, 0, 0, 0, 0, 0 }, { { "perc", 0 }, { "vibrato", 5 }, { "rotary", 1 }, { "drive", 5 }, { "tone", 35 }, { "click", 10 } }) },
        { "Reggae Bubble",      bars ({ 0, 0, 8, 8, 0, 0, 0, 0, 0 }, { { "perc", 1 }, { "percharm", 0 }, { "vibrato", 0 }, { "rotary", 0 }, { "drive", 10 }, { "click", 70 } }) },
        { "Screaming Lead",     bars ({ 8, 8, 8, 8, 8, 8, 0, 0, 8 }, { { "perc", 0 }, { "rotary", 2 }, { "drive", 85 }, { "tone", 75 } }) },
        { "Church Principals",  bars ({ 8, 6, 8, 6, 8, 6, 4, 4, 0 }, { { "perc", 0 }, { "vibrato", 0 }, { "rotary", 0 }, { "drive", 0 }, { "click", 10 }, { "tone", 45 } }) },
        { "Theatre Tremolo",    bars ({ 8, 6, 8, 6, 6, 6, 6, 4, 0 }, { { "perc", 0 }, { "vibrato", 3 }, { "rotary", 2 }, { "drive", 10 } }) },
        { "Combo Surf",         bars ({ 8, 0, 8, 8, 0, 8, 0, 0, 0 }, { { "model", 1 }, { "perc", 0 }, { "vibrato", 3 }, { "rotary", 0 }, { "drive", 20 } }) },
        { "Combo Garage",       bars ({ 8, 0, 8, 8, 8, 8, 0, 0, 0 }, { { "model", 2 }, { "perc", 0 }, { "vibrato", 2 }, { "rotary", 0 }, { "drive", 45 } }) },
        { "Thin Combo Lead",    bars ({ 0, 0, 8, 8, 0, 8, 0, 0, 8 }, { { "model", 1 }, { "perc", 0 }, { "vibrato", 1 }, { "rotary", 0 }, { "tone", 75 } }) } };

    // ---- Electric Piano: model 0 tine 1 reed ----
    const std::vector<P> epiano {
        { "Classic Tine",     { } },
        { "Bell Ballad",      { { "bell", 75 }, { "bark", 15 }, { "decay", 130 }, { "tremdepth", 20 }, { "tone", 65 }, { "drive", 5 } } },
        { "Funky Bark",       { { "bell", 40 }, { "bark", 85 }, { "drive", 45 }, { "velocity", 90 }, { "tremdepth", 0 } } },
        { "Reed Classic",     { { "model", 1 }, { "bark", 55 }, { "bell", 25 }, { "tremrate", 5.5f }, { "tremdepth", 45 }, { "drive", 30 } } },
        { "Reed Soul",        { { "model", 1 }, { "bark", 70 }, { "drive", 45 }, { "tremdepth", 25 }, { "tone", 60 } } },
        { "Dreamy Tremolo",   { { "tremrate", 3 }, { "tremdepth", 80 }, { "bell", 60 }, { "decay", 150 }, { "release", 400 } } },
        { "Soft Felt",        { { "bell", 15 }, { "bark", 5 }, { "tone", 30 }, { "velocity", 50 }, { "drive", 0 }, { "tremdepth", 10 } } },
        { "Dirty Stage",      { { "bark", 70 }, { "drive", 70 }, { "tone", 70 }, { "tremdepth", 20 } } },
        { "Fast Tremolo Pop", { { "tremrate", 8 }, { "tremdepth", 55 }, { "bell", 55 } } },
        { "Lo-Fi Keys",       { { "tone", 25 }, { "drive", 35 }, { "decay", 70 }, { "bell", 30 }, { "tremdepth", 30 } } },
        { "Long Sustain",     { { "decay", 200 }, { "release", 800 }, { "tremdepth", 15 } } },
        { "Reed Lo-Fi",       { { "model", 1 }, { "tone", 30 }, { "drive", 55 }, { "decay", 80 }, { "tremrate", 6.5f }, { "tremdepth", 60 } } } };

    const std::vector<P> none;
}

const std::vector<FactoryPreset>& factoryPresets (const juce::String& id)
{
    if (id == "flanger")    return flanger;
    if (id == "autofilter") return autofilter;
    if (id == "distortion") return distortion;
    if (id == "glitch")     return glitch;
    if (id == "organ")      return organ;
    if (id == "epiano")     return epiano;
    return none;
}

void applyFactoryPreset (juce::AudioProcessor& proc, const FactoryPreset& preset)
{
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) rp->setValueNotifyingHost (rp->getDefaultValue());
    if (auto* fx = dynamic_cast<BuiltinFx*> (&proc))
        for (auto& [id, v] : preset.values)
            if (auto* rp = fx->state.getParameter (id))
                rp->setValueNotifyingHost (rp->convertTo0to1 (rp->getNormalisableRange().snapToLegalValue (v)));
}

} // namespace rs
