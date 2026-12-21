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
        { "Wide Stereo",        { { "rate", 0.25f }, { "depth", 40 }, { "feedback", 30 }, { "stereo", 180 }, { "mix", 40 } }  },
        // the Classic Flanger's programs, rebuilt by ear on this flanger
        { "Electric Guitar #1", { { "rate", 0.25f }, { "depth", 50 }, { "delay", 1.0f }, { "feedback", 40 }, { "stereo", 90 }, { "mix", 50 } } },
        { "Electric Guitar #2", { { "rate", 0.5f }, { "depth", 65 }, { "delay", 0.8f }, { "feedback", 60 }, { "stereo", 90 }, { "mix", 50 } } },
        { "Electric Guitar #3", { { "rate", 0.1f }, { "depth", 85 }, { "delay", 0.5f }, { "feedback", 75 }, { "tone", 10000 }, { "mix", 50 } } },
        { "Electric Guitar #4", { { "rate", 0.3f }, { "depth", 60 }, { "delay", 1.2f }, { "feedback", -60 }, { "mix", 50 } } },
        { "Electric Guitar #5", { { "rate", 1.5f }, { "depth", 35 }, { "delay", 3.0f }, { "feedback", 20 }, { "stereo", 120 }, { "mix", 45 } } },
        { "Electric Guitar #6", { { "sync", 5 }, { "shape", 1 }, { "depth", 70 }, { "feedback", 55 }, { "mix", 50 } } },
        { "Electric Guitar #7", { { "mode", 1 }, { "rate", 0.15f }, { "depth", 75 }, { "delay", 0.5f }, { "feedback", 30 }, { "mix", 50 } } },
        { "Electric Guitar #8", { { "rate", 0.2f }, { "depth", 30 }, { "delay", 0.3f }, { "feedback", 85 }, { "tone", 8000 }, { "mix", 50 } } },
        { "Electric Guitar #9", { { "sync", 3 }, { "depth", 90 }, { "delay", 0.7f }, { "feedback", 70 }, { "stereo", 180 }, { "mix", 50 } } },
        { "Waving String Pad",  { { "rate", 0.07f }, { "depth", 60 }, { "delay", 2.5f }, { "feedback", 35 }, { "stereo", 150 }, { "tone", 9000 }, { "mix", 45 } } },
        { "Spacy Cymbal",       { { "rate", 0.09f }, { "depth", 90 }, { "delay", 0.4f }, { "feedback", 82 }, { "stereo", 120 }, { "tone", 16000 }, { "mix", 60 } } },
        { "Bucket on Head",     { { "rate", 0.05f }, { "depth", 10 }, { "delay", 4.0f }, { "feedback", 88 }, { "stereo", 0 }, { "tone", 4000 }, { "mix", 60 } } } };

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
        { "Talking Lead",         { { "source", 0 }, { "sync", 6 }, { "shape", 1 }, { "type", 4 }, { "freq", 450 }, { "range", 2.2f }, { "reso", 80 }, { "mix", 85 } }  },
        // the Classic Auto-Filter's programs, rebuilt by ear on this filter
        { "Psychedelic Drops",    { { "source", 0 }, { "sync", 4 }, { "shape", 3 }, { "type", 0 }, { "freq", 150 }, { "range", 5 }, { "reso", 75 }, { "stereo", 60 } } },
        { "Hightech Drumloop",    { { "source", 3 }, { "sync", 7 }, { "type", 1 }, { "freq", 600 }, { "range", 3.5f }, { "reso", 65 }, { "glide", 15 } } },
        { "Wah-wah",              { { "source", 1 }, { "type", 4 }, { "freq", 400 }, { "range", 2.5f }, { "reso", 70 }, { "sens", 60 }, { "attack", 8 }, { "release", 150 } } },
        { "Vibrating Wah",        { { "source", 0 }, { "sync", 0 }, { "rate", 6 }, { "type", 4 }, { "freq", 600 }, { "range", 1.2f }, { "reso", 75 } } },
        { "Panning Notch",        { { "source", 0 }, { "sync", 0 }, { "rate", 0.4f }, { "type", 3 }, { "freq", 500 }, { "range", 3 }, { "reso", 40 }, { "stereo", 180 } } },
        { "Panning Peak",         { { "source", 0 }, { "sync", 0 }, { "rate", 0.5f }, { "type", 1 }, { "freq", 700 }, { "range", 3 }, { "reso", 70 }, { "stereo", 180 }, { "mix", 70 } } },
        { "Bau-wau",              { { "source", 1 }, { "type", 0 }, { "freq", 180 }, { "range", 4 }, { "reso", 80 }, { "sens", 75 }, { "attack", 15 }, { "release", 250 } } },
        { "Wob-wau",              { { "source", 0 }, { "sync", 6 }, { "type", 0 }, { "freq", 150 }, { "range", 4.5f }, { "reso", 78 }, { "drive", 30 } } },
        { "Sweeping High-Pass",   { { "source", 0 }, { "sync", 3 }, { "shape", 2 }, { "type", 2 }, { "freq", 40 }, { "range", 6 }, { "reso", 40 } } },
        { "Outside Headphones",   { { "source", 2 }, { "type", 0 }, { "freq", 600 }, { "range", 0 }, { "reso", 10 } } },
        { "Mouth Harp",           { { "source", 1 }, { "type", 1 }, { "freq", 500 }, { "range", 2 }, { "reso", 85 }, { "sens", 80 }, { "attack", 2 }, { "release", 60 } } },
        { "Alien Communication",  { { "source", 3 }, { "sync", 7 }, { "type", 4 }, { "freq", 800 }, { "range", 3 }, { "reso", 90 }, { "glide", 50 } } },
        { "It's a Bird",          { { "source", 0 }, { "sync", 0 }, { "rate", 8 }, { "type", 1 }, { "freq", 2500 }, { "range", 1.5f }, { "reso", 85 }, { "stereo", 90 }, { "mix", 80 } } },
        { "Talk To Me",           { { "source", 1 }, { "type", 4 }, { "freq", 300 }, { "range", 3.5f }, { "reso", 85 }, { "sens", 80 }, { "attack", 3 }, { "release", 300 } } } };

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


    // ---- guitar & bass pedals. Sync: 0 free, 3 = 1 bar, 4 = 1/2, 5 = 1/4, 6 = 1/8, 7 = 1/16, 9 = 1/8 dotted, 11 = 1/8 triplet ----
    const std::vector<P> tremolo {
        { "Surf Amp",            { { "shape", 0 }, { "rate", 6.5f }, { "depth", 55 } } },
        { "Slow Throb",          { { "shape", 0 }, { "rate", 2.2f }, { "depth", 70 } } },
        { "Harmonic Brownface",  { { "shape", 3 }, { "rate", 4.5f }, { "depth", 80 } } },
        { "Stutter 1/16",        { { "shape", 2 }, { "sync", 7 }, { "depth", 100 } } },
        { "Helicopter",          { { "shape", 2 }, { "rate", 12 }, { "depth", 90 } } },
        { "Pan Trem 1/8",        { { "shape", 0 }, { "sync", 6 }, { "depth", 85 }, { "stereo", 180 } } },
        { "Triangle Pulse 1/8T", { { "shape", 1 }, { "sync", 11 }, { "depth", 65 } } } };
    const std::vector<P> vibe {
        { "Classic Chorus",      { { "mode", 0 }, { "rate", 1.6f }, { "intensity", 70 } } },
        { "Slow Swirl",          { { "mode", 0 }, { "rate", 0.6f }, { "intensity", 85 } } },
        { "Fast Vibrato",        { { "mode", 1 }, { "rate", 6.5f }, { "intensity", 55 } } },
        { "Seasick",             { { "mode", 1 }, { "rate", 1.2f }, { "intensity", 100 } } },
        { "Quarter-Note Pulse",  { { "mode", 0 }, { "sync", 5 }, { "intensity", 75 } } } };
    const std::vector<P> octaver {
        { "Sub Octave",          { { "dry", 100 }, { "sub1", 70 }, { "sub2", 0 }, { "up", 0 } } },
        { "Synth Bass",          { { "dry", 0 }, { "sub1", 90 }, { "sub2", 40 }, { "up", 0 }, { "tone", 450 } } },
        { "Organ Octaves",       { { "dry", 90 }, { "sub1", 60 }, { "sub2", 30 }, { "up", 40 }, { "tone", 1200 } } },
        { "Octave Up Fuzz",      { { "dry", 60 }, { "sub1", 0 }, { "up", 100 } } },
        { "Huge Low End",        { { "dry", 100 }, { "sub1", 50 }, { "sub2", 60 }, { "tone", 300 } } } };
    const std::vector<P> pitchpedal {
        { "Dive Bomb",           { { "mode", 0 }, { "pitch", -24 }, { "pedal", 100 } } },
        { "Octave Up Scream",    { { "mode", 0 }, { "pitch", 12 }, { "pedal", 100 } } },
        { "Octave Down",         { { "mode", 1 }, { "pitch", -12 }, { "mix", 70 } } },
        { "Octave Up Harmony",   { { "mode", 1 }, { "pitch", 12 }, { "mix", 50 } } },
        { "Fifth Above",         { { "mode", 1 }, { "pitch", 7 }, { "mix", 55 } } },
        { "Fourth Below",        { { "mode", 1 }, { "pitch", -5 }, { "mix", 55 } } },
        { "Third Above",         { { "mode", 1 }, { "pitch", 4 }, { "mix", 50 } } },
        { "Subtle Double",       { { "mode", 2 }, { "detune", 9 }, { "mix", 60 } } },
        { "Wide Detune",         { { "mode", 2 }, { "detune", 22 }, { "mix", 80 } } },
        { "Drop Tune (Down 2)",  { { "mode", 0 }, { "pitch", -2 }, { "pedal", 100 } } } };
    const std::vector<P> spring {
        { "Surf Drip",           { { "dwell", 80 }, { "decay", 3.0f }, { "tension", 40 }, { "tone", 5500 }, { "drip", 85 }, { "mix", 50 } } },
        { "Amp Spring",          { { "dwell", 45 }, { "decay", 2.2f }, { "tension", 55 }, { "tone", 4000 }, { "drip", 35 }, { "mix", 30 } } },
        { "Dark Tank",           { { "dwell", 50 }, { "decay", 3.5f }, { "tension", 30 }, { "tone", 2200 }, { "drip", 15 }, { "mix", 35 } } },
        { "Boingy",              { { "dwell", 90 }, { "decay", 4.5f }, { "tension", 85 }, { "tone", 6000 }, { "drip", 70 }, { "mix", 45 } } },
        { "Short Slapback Spring", { { "dwell", 35 }, { "decay", 0.9f }, { "tension", 60 }, { "tone", 4500 }, { "drip", 40 }, { "mix", 25 } } } };
    const std::vector<P> sustainer {
        { "Country Squeeze",     { { "attack", 0 }, { "sustain", 70 }, { "tone", 20 } } },
        { "Funk Snap",           { { "attack", 1 }, { "sustain", 55 }, { "tone", 30 } } },
        { "Endless Lead",        { { "attack", 0 }, { "sustain", 95 }, { "tone", 10 }, { "level", -3 } } },
        { "Parallel Glue",       { { "attack", 1 }, { "sustain", 60 }, { "blend", 50 } } },
        { "Bass Even-Out",       { { "attack", 1 }, { "sustain", 50 }, { "tone", -20 } } } };
    const std::vector<P> acoustic {
        { "Dreadnought Strum",   { { "body", 0 }, { "reso", 65 }, { "top", 10 } } },
        { "Big Jumbo",           { { "body", 1 }, { "size", 30 }, { "reso", 75 } } },
        { "Parlour Fingerpick",  { { "body", 2 }, { "size", -20 }, { "reso", 55 }, { "top", 20 } } },
        { "Nylon Classical",     { { "body", 3 }, { "reso", 70 }, { "top", -20 } } },
        { "12-String Jangle",    { { "body", 4 }, { "reso", 55 }, { "top", 30 }, { "stereo", 50 } } },
        { "Piezo Fix",           { { "body", 0 }, { "reso", 40 }, { "top", -30 }, { "mix", 70 } } } };
    const std::vector<P> bassdriver {
        { "Clean DI",            { { "drive", 10 }, { "blend", 40 }, { "bass", 2 }, { "treble", 1 } } },
        { "Motown Warm",         { { "drive", 25 }, { "blend", 60 }, { "bass", 5 }, { "mid", 2 }, { "midfreq", 500 }, { "treble", -6 }, { "presence", 10 } } },
        { "Rock Growl",          { { "drive", 60 }, { "blend", 75 }, { "bass", 3 }, { "mid", 4 }, { "midfreq", 900 }, { "treble", 3 }, { "presence", 45 } } },
        { "Slap Bright",         { { "drive", 15 }, { "blend", 50 }, { "bass", 4 }, { "mid", -6 }, { "midfreq", 700 }, { "treble", 7 }, { "presence", 60 } } },
        { "Fuzz Bass",           { { "drive", 95 }, { "blend", 60 }, { "bass", 4 }, { "mid", 3 }, { "treble", 0 }, { "presence", 50 }, { "level", -6 } } },
        { "Reggae Deep",         { { "drive", 15 }, { "blend", 50 }, { "bass", 8 }, { "mid", -3 }, { "midfreq", 400 }, { "treble", -9 }, { "presence", 0 } } } };
    const std::vector<P> analogdelay {
        { "Slapback",            { { "time", 110 }, { "repeats", 10 }, { "tone", 3500 }, { "mod", 10 }, { "mix", 40 } } },
        { "Warm 1/4",            { { "sync", 5 }, { "repeats", 40 }, { "tone", 2800 }, { "mod", 25 }, { "mix", 35 } } },
        { "Dotted Eighth",       { { "sync", 9 }, { "repeats", 45 }, { "tone", 3200 }, { "mod", 20 }, { "mix", 35 } } },
        { "Ambient Wash",        { { "time", 650 }, { "repeats", 75 }, { "tone", 1800 }, { "mod", 55 }, { "mix", 45 } } },
        { "Runaway",             { { "time", 280 }, { "repeats", 105 }, { "tone", 2400 }, { "mod", 35 }, { "mix", 45 } } },
        { "Seasick Chorus Echo", { { "time", 380 }, { "repeats", 35 }, { "tone", 2600 }, { "mod", 100 }, { "mix", 35 } } } };
    const std::vector<P> swell {
        { "Violin",              { { "sens", -40 }, { "rise", 350 }, { "mix", 100 } } },
        { "Slow Pad",            { { "sens", -45 }, { "rise", 1500 }, { "mix", 100 } } },
        { "Soft Attack",         { { "sens", -40 }, { "rise", 90 }, { "mix", 100 } } },
        { "Half Swell",          { { "sens", -40 }, { "rise", 600 }, { "mix", 60 } } } };
    const std::vector<P> guitareq {
        { "Flat",                { } },
        { "Mid Boost Lead",      { { "b3", 2 }, { "b4", 6 }, { "b5", 4 } } },
        { "Scooped Metal",       { { "b1", 4 }, { "b2", 2 }, { "b3", -4 }, { "b4", -7 }, { "b5", -3 }, { "b6", 3 }, { "b7", 4 } } },
        { "Bright Clean",        { { "b1", -2 }, { "b5", 2 }, { "b6", 4 }, { "b7", 5 } } },
        { "Tight Low End",       { { "b1", -5 }, { "b2", -2 }, { "b4", 2 } } },
        { "Bass Punch",          { { "b1", 5 }, { "b2", 2 }, { "b3", -3 }, { "b5", 3 }, { "b6", 2 } } },
        { "Telephone",           { { "b1", -15 }, { "b2", -10 }, { "b4", 8 }, { "b5", 6 }, { "b6", -6 }, { "b7", -15 } } } };

    // ================= every other RENASOUND device =================
    // ---- EQ ----
    const std::vector<P> eq {
        { "Full Reset",          { } },
        { "More Air",            { { "highFreq", 10000 }, { "highGain", 4.5f } } },
        { "Warm Vocal",          { { "lowCut", 90 }, { "lowFreq", 200 }, { "lowGain", 2 }, { "midFreq", 3000 }, { "midGain", -2 }, { "midQ", 1.2f }, { "highFreq", 9000 }, { "highGain", 1.5f } } },
        { "Radio",               { { "lowCut", 400 }, { "midFreq", 1800 }, { "midGain", 6 }, { "midQ", 1.0f }, { "highCut", 4000 } } },
        { "Punchy Mix",          { { "lowFreq", 80 }, { "lowGain", 3 }, { "midFreq", 350 }, { "midGain", -2.5f }, { "midQ", 1.0f }, { "highFreq", 8000 }, { "highGain", 2 } } },
        { "Boomer",              { { "lowFreq", 70 }, { "lowGain", 7 }, { "midFreq", 250 }, { "midGain", -3 } } },
        { "Kick Click",          { { "lowCut", 30 }, { "lowFreq", 60 }, { "lowGain", 4 }, { "midFreq", 400 }, { "midGain", -5 }, { "midQ", 1.5f }, { "highFreq", 4000 }, { "highGain", 4 } } },
        { "Snare Crack",         { { "lowCut", 80 }, { "lowFreq", 200 }, { "lowGain", 2 }, { "midFreq", 900 }, { "midGain", -3 }, { "highFreq", 5000 }, { "highGain", 4 } } },
        { "Acoustic Guitar",     { { "lowCut", 80 }, { "midFreq", 250 }, { "midGain", -3 }, { "midQ", 1.2f }, { "highFreq", 10000 }, { "highGain", 3 } } },
        { "Bass Definition",     { { "lowCut", 35 }, { "lowFreq", 80 }, { "lowGain", 2 }, { "midFreq", 800 }, { "midGain", 3 }, { "midQ", 1.0f }, { "highCut", 8000 } } },
        { "De-Mud",              { { "midFreq", 300 }, { "midGain", -4 }, { "midQ", 1.0f } } },
        { "Low Cut Only",        { { "lowCut", 100 } } } };
    const std::vector<P> dyneq {
        { "Flat",                { } },
        { "Tame Harsh Vocal",    { { "dyn4", 1 }, { "freq4", 3200 }, { "q4", 2.0f }, { "thr4", -30 }, { "range4", -6 }, { "dyn5", 1 }, { "freq5", 7000 }, { "q5", 2.5f }, { "thr5", -32 }, { "range5", -6 }, { "hpf", 80 } } },
        { "Boomy Bass Control",  { { "dyn1", 1 }, { "type1", 1 }, { "freq1", 120 }, { "q1", 1.5f }, { "thr1", -24 }, { "range1", -6 } } },
        { "Mix Smoother",        { { "dyn2", 1 }, { "freq2", 300 }, { "q2", 1.0f }, { "thr2", -28 }, { "range2", -3 }, { "dyn5", 1 }, { "freq5", 4500 }, { "q5", 1.5f }, { "thr5", -30 }, { "range5", -3 } } },
        { "Kick Duck in Bass",   { { "dyn1", 1 }, { "type1", 1 }, { "freq1", 60 }, { "q1", 2.0f }, { "thr1", -20 }, { "range1", -8 }, { "att1", 2 }, { "rel1", 80 } } },
        { "Air When Quiet",      { { "dyn6", 1 }, { "freq6", 11000 }, { "thr6", -30 }, { "range6", 4 }, { "gain6", 0 } } } };
    const std::vector<P> tubeeq {
        { "Flat",                { } },
        { "Low End Trick",       { { "lowFreq", 1 }, { "lowBoost", 5 }, { "lowAtten", 4 } } },
        { "Silky Top",           { { "highFreq", 5 }, { "highBoost", 4 }, { "bandwidth", 7 } } },
        { "Vocal Sheen",         { { "lowFreq", 3 }, { "lowAtten", 2 }, { "highFreq", 4 }, { "highBoost", 3.5f }, { "bandwidth", 6 } } },
        { "Warm Bus",            { { "lowFreq", 2 }, { "lowBoost", 3 }, { "highFreq", 4 }, { "highBoost", 2 }, { "drive", 5 } } },
        { "Kick Thump",          { { "lowFreq", 2 }, { "lowBoost", 6 }, { "lowAtten", 3 }, { "highFreq", 2 }, { "highBoost", 3 } } },
        { "Dark and Driven",     { { "attenFreq", 0 }, { "highAtten", 5 }, { "drive", 8 } } } };
    const std::vector<P> coloreq {
        { "Clean",               { } },
        { "Silk Vocal",          { { "model", 0 }, { "hpf", 80 }, { "lowfreq", 200 }, { "lowgain", -2 }, { "midfreq", 3000 }, { "midgain", 2 }, { "highfreq", 12000 }, { "highgain", 3 } } },
        { "Punch Drums",         { { "model", 1 }, { "lowfreq", 70 }, { "lowgain", 4 }, { "midfreq", 450 }, { "midgain", -3 }, { "highfreq", 6000 }, { "highgain", 3 }, { "outsat", 1 } } },
        { "Tilt Brighter",       { { "model", 2 }, { "lowgain", -2 }, { "highgain", 3 } } },
        { "Bloom Warmth",        { { "model", 3 }, { "lowfreq", 120 }, { "lowgain", 3 }, { "highgain", -1 }, { "eqsat", 1 }, { "outsat", 2 } } },
        { "Iron Bass",           { { "model", 1 }, { "hpf", 30 }, { "lowfreq", 80 }, { "lowgain", 3 }, { "midfreq", 700 }, { "midgain", 2 }, { "outsat", 3 } } },
        { "Tape Master",         { { "model", 0 }, { "hpf", 20 }, { "lowgain", 1 }, { "highgain", 1.5f }, { "outsat", 1 } } } };
    // ---- dynamics ----
    const std::vector<P> compressor {
        { "Vocal",               { { "threshold", -20 }, { "ratio", 3.5f }, { "attack", 8 }, { "release", 120 }, { "makeup", 5 } } },
        { "Vocal definition",    { { "threshold", -24 }, { "ratio", 5 }, { "attack", 3 }, { "release", 80 }, { "makeup", 8 } } },
        { "Acoustic Guitar",     { { "threshold", -18 }, { "ratio", 3 }, { "attack", 15 }, { "release", 150 }, { "makeup", 4 } } },
        { "Sustained Guitar",    { { "threshold", -30 }, { "ratio", 8 }, { "attack", 5 }, { "release", 400 }, { "makeup", 12 } } },
        { "Bass Guitar",         { { "threshold", -20 }, { "ratio", 4 }, { "attack", 10 }, { "release", 180 }, { "makeup", 5 } } },
        { "Bass Attack",         { { "threshold", -22 }, { "ratio", 5 }, { "attack", 30 }, { "release", 100 }, { "makeup", 6 } } },
        { "Mix Down",            { { "threshold", -12 }, { "ratio", 2 }, { "attack", 30 }, { "release", 250 }, { "makeup", 2 } } },
        { "Hard Compression",    { { "threshold", -30 }, { "ratio", 12 }, { "attack", 1 }, { "release", 60 }, { "makeup", 14 } } },
        { "Premastering",        { { "threshold", -10 }, { "ratio", 1.8f }, { "attack", 25 }, { "release", 300 }, { "makeup", 1.5f } } },
        { "Drums",               { { "threshold", -20 }, { "ratio", 4 }, { "attack", 20 }, { "release", 90 }, { "makeup", 5 } } },
        { "Kick & Snare",        { { "threshold", -18 }, { "ratio", 6 }, { "attack", 25 }, { "release", 70 }, { "makeup", 5 } } },
        { "Parallel Smash",      { { "threshold", -35 }, { "ratio", 20 }, { "attack", 1 }, { "release", 80 }, { "makeup", 15 }, { "mix", 40 } } } };
    const std::vector<P> buscomp {
        { "Mix Glue",            { { "threshold", -14 }, { "ratio", 2 }, { "attack", 30 }, { "relpeak", 200 }, { "relrms", 600 }, { "makeup", 2 } } },
        { "Drum Bus Punch",      { { "threshold", -18 }, { "ratio", 4 }, { "attack", 10 }, { "relpeak", 100 }, { "relrms", 300 }, { "schp", 120 }, { "makeup", 4 } } },
        { "Drum Bus Smash",      { { "threshold", -26 }, { "ratio", 10 }, { "attack", 1 }, { "relpeak", 60 }, { "makeup", 9 }, { "mix", 50 } } },
        { "Gentle Master",       { { "threshold", -8 }, { "ratio", 1.5f }, { "knee", 12 }, { "attack", 30 }, { "relpeak", 300 }, { "relrms", 800 }, { "makeup", 1 } } },
        { "Vocal Bus",           { { "threshold", -16 }, { "ratio", 3 }, { "attack", 5 }, { "relpeak", 120 }, { "schp", 150 }, { "makeup", 3 } } },
        { "Pumping",             { { "threshold", -24 }, { "ratio", 8 }, { "knee", 0 }, { "attack", 5 }, { "relpeak", 250 }, { "relrms", 250 }, { "schp", 20 }, { "makeup", 6 } } },
        { "Bass + Kick Lock",    { { "threshold", -18 }, { "ratio", 3 }, { "attack", 15 }, { "relpeak", 90 }, { "schp", 30 }, { "link", 100 }, { "makeup", 3 } } } };
    const std::vector<P> limiter {
        { "Master CD",           { { "gain", 4 }, { "ceiling", -0.3f }, { "release", 80 } } },
        { "Very Hot",            { { "gain", 10 }, { "ceiling", -0.1f }, { "release", 40 } } },
        { "Streaming Safe",      { { "gain", 3 }, { "ceiling", -1 }, { "release", 100 } } },
        { "Transparent Catch",   { { "gain", 0 }, { "ceiling", -0.5f }, { "release", 200 } } },
        { "Drum Crush",          { { "gain", 14 }, { "ceiling", -1 }, { "release", 20 } } } };
    const std::vector<P> multiband {
        { "Master Glue",         { { "thr1", -18 }, { "ratio1", 2 }, { "thr2", -16 }, { "ratio2", 1.8f }, { "thr3", -18 }, { "ratio3", 2 }, { "attack", 20 }, { "release", 200 } } },
        { "Tight Low End",       { { "xlow", 150 }, { "thr1", -24 }, { "ratio1", 5 }, { "gain1", 2 }, { "thr2", -40 }, { "ratio2", 1 }, { "thr3", -40 }, { "ratio3", 1 } } },
        { "Tame Highs",          { { "xhigh", 5000 }, { "thr1", -40 }, { "ratio1", 1 }, { "thr2", -40 }, { "ratio2", 1 }, { "thr3", -28 }, { "ratio3", 4 } } },
        { "Vocal Control",       { { "xlow", 250 }, { "xhigh", 4000 }, { "thr1", -24 }, { "ratio1", 3 }, { "thr2", -20 }, { "ratio2", 2.5f }, { "thr3", -26 }, { "ratio3", 4 } } },
        { "Loud and Even",       { { "thr1", -28 }, { "ratio1", 4 }, { "gain1", 3 }, { "thr2", -26 }, { "ratio2", 4 }, { "gain2", 3 }, { "thr3", -28 }, { "ratio3", 4 }, { "gain3", 3 }, { "attack", 5 }, { "release", 120 } } },
        { "Radio Smash",         { { "thr1", -35 }, { "ratio1", 10 }, { "gain1", 6 }, { "thr2", -35 }, { "ratio2", 10 }, { "gain2", 6 }, { "thr3", -35 }, { "ratio3", 10 }, { "gain3", 6 }, { "attack", 2 }, { "release", 60 }, { "output", -3 } } } };
    const std::vector<P> punch {
        { "Snappy Drums",        { { "attack", 60 }, { "sustain", -10 }, { "mode", 1 } } },
        { "Tighten Room",        { { "attack", 20 }, { "sustain", -60 }, { "mode", 0 } } },
        { "Fatten Sustain",      { { "attack", 0 }, { "sustain", 50 }, { "mode", 0 } } },
        { "Smash It",            { { "attack", 80 }, { "sustain", 30 }, { "hdr", 60 }, { "mode", 2 }, { "output", -4 } } },
        { "Detail (HDR)",        { { "attack", 15 }, { "hdr", 70 }, { "crisp", 40 } } },
        { "Soft Pluck",          { { "attack", -50 }, { "sustain", 20 }, { "mode", 0 } } },
        { "Crisp Acoustic",      { { "attack", 35 }, { "crisp", 60 }, { "hdr", 30 } } } };
    const std::vector<P> noisegate {
        { "Gentle Hiss Gate",    { { "threshold", -55 }, { "ratio", 4 }, { "attack", 2 }, { "release", 250 } } },
        { "Tight Drums",         { { "threshold", -35 }, { "ratio", 50 }, { "attack", 0.2f }, { "release", 60 } } },
        { "Guitar Amp Noise",    { { "threshold", -50 }, { "ratio", 20 }, { "attack", 1 }, { "release", 150 } } },
        { "Vocal Breaths",       { { "threshold", -45 }, { "ratio", 6 }, { "attack", 3 }, { "release", 200 } } },
        { "Hard Chop",           { { "threshold", -25 }, { "ratio", 50 }, { "attack", 0.1f }, { "release", 15 } } } };
    // ---- vocal ----
    const std::vector<P> deesser {
        { "Gentle",              { { "freq", 6500 }, { "threshold", -24 }, { "range", 6 } } },
        { "Male Vocal",          { { "freq", 5000 }, { "threshold", -28 }, { "range", 10 } } },
        { "Female Vocal",        { { "freq", 7500 }, { "threshold", -28 }, { "range", 10 } } },
        { "Strong",              { { "freq", 6500 }, { "threshold", -36 }, { "range", 16 } } },
        { "Whole Signal",        { { "freq", 6000 }, { "threshold", -28 }, { "range", 8 }, { "mode", 1 } } },
        { "Tame Cymbals",        { { "freq", 9000 }, { "threshold", -30 }, { "range", 8 } } } };
    const std::vector<P> autotune {
        { "Natural",             { { "scale", 1 }, { "speed", 80 }, { "humanize", 40 }, { "amount", 80 } } },
        { "Hard Tune",           { { "scale", 1 }, { "speed", 0 }, { "humanize", 0 }, { "amount", 100 } } },
        { "Chromatic Fix",       { { "scale", 0 }, { "speed", 50 }, { "humanize", 30 } } },
        { "Minor Key Hard",      { { "key", 9 }, { "scale", 2 }, { "speed", 0 }, { "humanize", 0 } } },
        { "Pentatonic Glide",    { { "scale", 4 }, { "speed", 25 }, { "humanize", 15 } } },
        { "Octave Down Robot",   { { "scale", 0 }, { "speed", 0 }, { "humanize", 0 }, { "transpose", -12 } } } };
    const std::vector<P> voiceclean {
        { "Light Clean",         { { "noise", 35 }, { "reverb", 15 }, { "smooth", 40 } } },
        { "Noisy Room",          { { "noise", 80 }, { "reverb", 30 }, { "smooth", 60 } } },
        { "Echoey Room",         { { "noise", 40 }, { "reverb", 75 }, { "smooth", 55 } } },
        { "Phone Recording",     { { "noise", 70 }, { "reverb", 50 }, { "voice", 3 }, { "smooth", 70 } } },
        { "Maximum",             { { "noise", 100 }, { "reverb", 90 }, { "smooth", 80 } } } };
    const std::vector<P> vocalremove {
        { "Karaoke",             { { "mode", 0 }, { "amount", 100 }, { "width", 25 }, { "low", 120 }, { "high", 10000 } } },
        { "Keep the Bass",       { { "mode", 0 }, { "amount", 100 }, { "width", 30 }, { "low", 250 }, { "high", 9000 } } },
        { "Gentle Duck",         { { "mode", 0 }, { "amount", 60 }, { "width", 30 } } },
        { "Acapella (Centre)",   { { "mode", 1 }, { "amount", 100 }, { "width", 20 }, { "low", 150 }, { "high", 12000 } } } };
    // ---- space ----
    const std::vector<P> reverb {
        { "Small Room",          { { "size", 25 }, { "damping", 55 }, { "predelay", 5 }, { "mix", 18 } } },
        { "Vocal Plate",         { { "size", 50 }, { "damping", 35 }, { "predelay", 30 }, { "lowcut", 250 }, { "mix", 22 } } },
        { "Big Hall",            { { "size", 85 }, { "damping", 45 }, { "predelay", 40 }, { "mix", 30 } } },
        { "Drum Room",           { { "size", 35 }, { "damping", 60 }, { "predelay", 0 }, { "lowcut", 200 }, { "mix", 25 } } },
        { "Cathedral",           { { "size", 100 }, { "damping", 30 }, { "predelay", 60 }, { "mix", 40 } } },
        { "Dark Chamber",        { { "size", 60 }, { "damping", 85 }, { "predelay", 20 }, { "mix", 25 } } },
        { "Bright Ambience",     { { "size", 40 }, { "damping", 10 }, { "predelay", 10 }, { "lowcut", 400 }, { "mix", 20 } } },
        { "Mono Spring-ish",     { { "size", 30 }, { "damping", 40 }, { "width", 0 }, { "mix", 25 } } },
        { "Wash (100% Wet)",     { { "size", 95 }, { "damping", 50 }, { "predelay", 80 }, { "mix", 100 } } } };
    const std::vector<P> delay {
        { "Slapback",            { { "sync", 0 }, { "time", 100 }, { "feedback", 5 }, { "mix", 25 } } },
        { "Quarter Echo",        { { "sync", 1 }, { "feedback", 35 }, { "mix", 25 } } },
        { "Dotted Eighth",       { { "sync", 3 }, { "feedback", 40 }, { "tone", 6000 }, { "mix", 28 } } },
        { "Ping-Pong 1/8",       { { "sync", 2 }, { "feedback", 45 }, { "pingpong", 1 }, { "mix", 30 } } },
        { "Triplet Bounce",      { { "sync", 4 }, { "feedback", 35 }, { "pingpong", 1 }, { "mix", 25 } } },
        { "Long Dark Tail",      { { "sync", 6 }, { "feedback", 70 }, { "tone", 2500 }, { "mix", 30 } } },
        { "Vocal Throw",         { { "sync", 1 }, { "feedback", 50 }, { "tone", 4000 }, { "pingpong", 1 }, { "mix", 35 } } } };
    const std::vector<P> dubdelay {
        { "Classic Dub",         { { "sync", 2 }, { "feedback", 70 }, { "tone", 2000 }, { "wow", 25 }, { "drive", 35 }, { "mix", 40 } } },
        { "Runaway",             { { "sync", 2 }, { "feedback", 105 }, { "tone", 1800 }, { "wow", 30 }, { "drive", 50 }, { "mix", 45 } } },
        { "Tape Slap",           { { "sync", 0 }, { "time", 120 }, { "feedback", 20 }, { "tone", 4000 }, { "wow", 15 }, { "mix", 30 } } },
        { "Warbly Quarter",      { { "sync", 1 }, { "feedback", 55 }, { "tone", 2500 }, { "wow", 70 }, { "mix", 35 } } },
        { "Dark Eighths",        { { "sync", 3 }, { "feedback", 60 }, { "tone", 900 }, { "drive", 40 }, { "mix", 35 } } } };
    const std::vector<P> shimmer {
        { "Heavenly",            { { "size", 85 }, { "decay", 10 }, { "shimmer", 55 }, { "interval", 0 }, { "mix", 40 } } },
        { "Subtle Sparkle",      { { "size", 60 }, { "decay", 4 }, { "shimmer", 25 }, { "mix", 25 } } },
        { "Fifths Cloud",        { { "size", 80 }, { "decay", 8 }, { "shimmer", 50 }, { "interval", 1 }, { "mix", 35 } } },
        { "Deep Down",           { { "size", 90 }, { "decay", 12 }, { "shimmer", 45 }, { "interval", 2 }, { "damp", 4000 }, { "mix", 35 } } },
        { "Endless Pad",         { { "size", 100 }, { "decay", 30 }, { "shimmer", 70 }, { "interval", 3 }, { "mix", 60 } } } };
    const std::vector<P> widener {
        { "Subtle Wide",         { { "width", 120 }, { "spread", 20 } } },
        { "Wide",                { { "width", 160 }, { "spread", 45 } } },
        { "Huge (Mono Safe)",    { { "width", 200 }, { "spread", 70 }, { "guard", 1 } } },
        { "Narrow",              { { "width", 60 }, { "spread", 0 } } },
        { "Mono",                { { "width", 0 }, { "spread", 0 } } },
        { "Wide, Tight Bass",    { { "width", 170 }, { "spread", 40 }, { "bassMono", 250 } } } };
    // ---- modulation ----
    const std::vector<P> chorus {
        { "Classic Chorus",      { { "rate", 0.8f }, { "depth", 40 }, { "delay", 8 }, { "mix", 45 } } },
        { "Lush Pad",            { { "rate", 0.3f }, { "depth", 70 }, { "delay", 15 }, { "mix", 50 } } },
        { "Subtle Doubler",      { { "rate", 0.4f }, { "depth", 15 }, { "delay", 20 }, { "mix", 35 } } },
        { "Eighties Guitar",     { { "rate", 1.2f }, { "depth", 50 }, { "delay", 6 }, { "feedback", 15 }, { "mix", 50 } } },
        { "Vibrato",             { { "rate", 5 }, { "depth", 30 }, { "delay", 4 }, { "mix", 100 } } },
        { "Metallic",            { { "rate", 0.5f }, { "depth", 40 }, { "delay", 3 }, { "feedback", 70 }, { "mix", 50 } } } };
    const std::vector<P> phaser {
        { "Slow Swirl",          { { "rate", 0.2f }, { "depth", 70 }, { "centre", 900 }, { "feedback", 40 }, { "mix", 50 } } },
        { "Funky Guitar",        { { "rate", 1.2f }, { "depth", 60 }, { "centre", 1200 }, { "feedback", 55 }, { "mix", 50 } } },
        { "Deep Space",          { { "rate", 0.08f }, { "depth", 100 }, { "centre", 700 }, { "feedback", 75 }, { "mix", 55 } } },
        { "Fast Bubble",         { { "rate", 5 }, { "depth", 45 }, { "centre", 1500 }, { "feedback", 30 }, { "mix", 50 } } },
        { "Keys Shimmer",        { { "rate", 0.5f }, { "depth", 40 }, { "centre", 2500 }, { "feedback", -40 }, { "mix", 40 } } } };
    const std::vector<P> rotary {
        { "Slow Chorale",        { { "speed", 0 }, { "drive", 15 } } },
        { "Fast Tremolo",        { { "speed", 1 }, { "drive", 25 } } },
        { "Gritty Fast",         { { "speed", 1 }, { "drive", 70 }, { "width", 90 } } },
        { "Brake",               { { "speed", 2 } } },
        { "Quick Ramp",          { { "speed", 0 }, { "ramp", 90 }, { "drive", 30 } } } };
    const std::vector<P> ringmod {
        { "Robot Voice",         { { "freq", 60 }, { "wave", 0 }, { "mix", 100 } } },
        { "Bells",               { { "freq", 780 }, { "wave", 0 }, { "mix", 60 } } },
        { "Dalek",               { { "freq", 30 }, { "wave", 1 }, { "mix", 100 } } },
        { "Sweeping Metal",      { { "freq", 400 }, { "lforate", 0.2f }, { "lfodepth", 80 }, { "mix", 70 } } },
        { "Square Fuzz",         { { "freq", 220 }, { "wave", 2 }, { "mix", 50 } } } };
    const std::vector<P> gater {
        { "Trance Gate 1/16",    { { "rate", 2 }, { "pattern", 0 }, { "depth", 100 }, { "length", 50 } } },
        { "Off-Beat Pump",       { { "rate", 1 }, { "pattern", 1 }, { "depth", 80 }, { "length", 60 }, { "smooth", 8 } } },
        { "Gallop",              { { "rate", 2 }, { "pattern", 2 }, { "depth", 100 }, { "length", 45 } } },
        { "Stutter 1/32",        { { "rate", 3 }, { "pattern", 3 }, { "depth", 100 }, { "length", 40 } } },
        { "Soft Pulse",          { { "rate", 1 }, { "pattern", 0 }, { "depth", 50 }, { "length", 70 }, { "smooth", 20 } } },
        { "Triplet Chop",        { { "rate", 4 }, { "pattern", 0 }, { "depth", 100 }, { "length", 50 } } } };
    // ---- character ----
    const std::vector<P> amp {
        { "Sparkling Clean",     { { "channel", 0 }, { "gain", 3 }, { "bass", 5 }, { "mid", 4 }, { "treble", 7 }, { "presence", 6 }, { "cab", 2 } } },
        { "Jazz Clean",          { { "channel", 0 }, { "gain", 4 }, { "bass", 6 }, { "mid", 6 }, { "treble", 3 }, { "presence", 3 }, { "cab", 1 } } },
        { "Blues Crunch",        { { "channel", 1 }, { "gain", 4 }, { "bass", 5 }, { "mid", 7 }, { "treble", 6 }, { "presence", 5 }, { "cab", 2 } } },
        { "Classic Rock",        { { "channel", 1 }, { "gain", 7 }, { "bass", 6 }, { "mid", 6 }, { "treble", 6 }, { "presence", 6 }, { "cab", 3 } } },
        { "Lead Solo",           { { "channel", 2 }, { "gain", 7 }, { "bass", 5 }, { "mid", 7 }, { "treble", 6 }, { "presence", 6 }, { "cab", 3 }, { "gate", -70 } } },
        { "Metal Rhythm",        { { "channel", 2 }, { "gain", 9 }, { "bass", 7 }, { "mid", 3 }, { "treble", 7 }, { "presence", 7 }, { "cab", 3 }, { "gate", -55 } } },
        { "Bass Amp",            { { "channel", 0 }, { "gain", 5 }, { "bass", 7 }, { "mid", 5 }, { "treble", 4 }, { "presence", 3 }, { "cab", 3 } } },
        { "Direct (No Cab)",     { { "channel", 1 }, { "gain", 5 }, { "cab", 0 } } } };
    const std::vector<P> bitcrusher {
        { "8-Bit Console",       { { "bits", 8 }, { "rate", 22050 } } },
        { "Lo-Fi Sampler",       { { "bits", 12 }, { "rate", 26000 }, { "tone", 9000 } } },
        { "Crunchy Drums",       { { "bits", 6 }, { "rate", 16000 }, { "drive", 6 }, { "mix", 60 } } },
        { "Walkie-Talkie",       { { "bits", 5 }, { "rate", 8000 }, { "tone", 3500 }, { "drive", 8 } } },
        { "Destroyed",           { { "bits", 2 }, { "rate", 3000 }, { "drive", 12 } } } };
    const std::vector<P> subbass {
        { "Gentle Sub",          { { "level", 40 }, { "tune", 120 } } },
        { "808 Weight",          { { "level", 80 }, { "tune", 100 }, { "smooth", 70 } } },
        { "Kick Sub",            { { "level", 60 }, { "tune", 90 }, { "smooth", 40 } } },
        { "Sub Only",            { { "level", 90 }, { "tune", 140 }, { "dry", 0 } } } };
    // ---- instruments ----
    const std::vector<P> acid {
        { "Classic Squelch",     { { "cutoff", 30 }, { "reso", 75 }, { "envmod", 60 }, { "decay", 450 }, { "accent", 60 } } },
        { "Deep Rumble",         { { "cutoff", 15 }, { "reso", 50 }, { "envmod", 30 }, { "decay", 800 }, { "drive", 40 } } },
        { "Screaming Square",    { { "wave", 1 }, { "cutoff", 45 }, { "reso", 90 }, { "envmod", 80 }, { "decay", 300 }, { "drive", 60 } } },
        { "Rubber Bass",         { { "cutoff", 20 }, { "reso", 60 }, { "envmod", 45 }, { "decay", 250 }, { "accent", 40 } } },
        { "Distorted Acid",      { { "cutoff", 35 }, { "reso", 85 }, { "envmod", 70 }, { "decay", 600 }, { "drive", 90 }, { "volume", -10 } } },
        { "Play the Keys",       { { "seq", 0 }, { "cutoff", 30 }, { "reso", 70 }, { "envmod", 55 } } } };
    const std::vector<P> kick {
        { "808 Boom",            { { "tune", 45 }, { "pitch", 18 }, { "sweep", 60 }, { "decay", 1200 }, { "click", 15 }, { "punch", 20 } } },
        { "909 Punch",           { { "tune", 55 }, { "pitch", 30 }, { "sweep", 35 }, { "decay", 400 }, { "click", 60 }, { "punch", 70 }, { "drive", 30 } } },
        { "Techno Thud",         { { "tune", 48 }, { "pitch", 24 }, { "sweep", 40 }, { "decay", 500 }, { "click", 40 }, { "punch", 60 }, { "drive", 50 }, { "room", 20 } } },
        { "Hard Clicky",         { { "tune", 60 }, { "pitch", 36 }, { "sweep", 20 }, { "decay", 300 }, { "click", 90 }, { "clickTone", 6000 }, { "punch", 80 } } },
        { "Long Sub Tail",       { { "tune", 40 }, { "pitch", 14 }, { "sweep", 80 }, { "decay", 1800 }, { "tail", 60 }, { "click", 10 } } },
        { "Distorted Gabber",    { { "tune", 55 }, { "pitch", 40 }, { "sweep", 30 }, { "decay", 600 }, { "click", 70 }, { "drive", 100 }, { "level", -6 } } },
        { "Tuned (Plays Notes)", { { "keyTrack", 1 }, { "decay", 900 }, { "click", 25 } } } };
    const std::vector<P> vocoder {
        { "Classic Robot",       { { "tone", 25 }, { "ensemble", 30 }, { "noise", 10 }, { "sibilance", 35 } } },
        { "Vintage Strings",     { { "character", 1 }, { "tone", 15 }, { "ensemble", 80 }, { "release", 200 } } },
        { "Clear Speech",        { { "tone", 45 }, { "ensemble", 10 }, { "sibilance", 70 }, { "attack", 2 }, { "release", 40 } } },
        { "Deep Voice",          { { "formant", -6 }, { "tone", 10 }, { "ensemble", 40 } } },
        { "Chipmunk",            { { "formant", 7 }, { "tone", 50 }, { "ensemble", 20 } } },
        { "Whisper",             { { "noise", 80 }, { "tone", 40 }, { "sibilance", 80 } } } };

    // ---- Prism: partials a..d (gain %, harmonic, phase), shape, stack, filter, envelopes, LFOs, fx ----
    const std::vector<P> prism {
        { "Torch Bass",       { { "again", 100 }, { "aratio", 1 }, { "bgain", 60 }, { "bratio", 2 }, { "cgain", 35 }, { "cratio", 3 }, { "dgain", 20 }, { "dratio", 4 },
                                { "shape", 35 }, { "octave", -1 }, { "cutoff", 900 }, { "reso", 30 }, { "fenv", 45 }, { "fd", 250 }, { "fs", 10 },
                                { "aa", 2 }, { "ad", 400 }, { "as", 80 }, { "ar", 150 }, { "chorus", 15 }, { "revmix", 5 }, { "volume", -6 } } },
        { "Glass Pad",        { { "again", 100 }, { "aratio", 1 }, { "bgain", 40 }, { "bratio", 2.01f }, { "cgain", 30 }, { "cratio", 4.02f }, { "dgain", 20 }, { "dratio", 6 },
                                { "stack", 3 }, { "spread", 14 }, { "width", 90 }, { "cutoff", 6000 }, { "aa", 800 }, { "ad", 1000 }, { "as", 85 }, { "ar", 2000 },
                                { "wobrate", 0.2f }, { "wobdepth", 20 }, { "chorus", 50 }, { "dlymix", 20 }, { "dlytime", 4 }, { "revmix", 45 }, { "revsize", 85 }, { "volume", -10 } } },
        { "Bell Choir",       { { "again", 100 }, { "aratio", 1 }, { "bgain", 55 }, { "bratio", 2.76f }, { "cgain", 40 }, { "cratio", 5.4f }, { "dgain", 25 }, { "dratio", 8.93f },
                                { "aa", 1 }, { "ad", 2200 }, { "as", 0 }, { "ar", 1800 }, { "revmix", 40 }, { "revsize", 75 }, { "volume", -9 } } },
        { "Hollow Lead",      { { "again", 100 }, { "aratio", 1 }, { "bgain", 50 }, { "bratio", 3 }, { "cgain", 30 }, { "cratio", 5 }, { "dgain", 18 }, { "dratio", 7 },
                                { "shape", 20 }, { "glide", 70 }, { "cutoff", 5000 }, { "aa", 4 }, { "as", 90 }, { "ar", 250 }, { "vibrate", 5.5f }, { "vibdepth", 15 },
                                { "dlymix", 25 }, { "dlytime", 2 }, { "revmix", 20 }, { "volume", -10 } } },
        { "Partial Organ",    { { "again", 100 }, { "aratio", 1 }, { "bgain", 80 }, { "bratio", 2 }, { "cgain", 60 }, { "cratio", 3 }, { "dgain", 45 }, { "dratio", 4 },
                                { "aa", 3 }, { "ad", 100 }, { "as", 100 }, { "ar", 60 }, { "tremrate", 6.5f }, { "tremdepth", 20 }, { "chorus", 40 }, { "volume", -11 } } },
        { "Plucked Glass",    { { "again", 100 }, { "aratio", 1 }, { "bgain", 45 }, { "bratio", 3 }, { "cgain", 35 }, { "cratio", 6.02f }, { "dgain", 25 }, { "dratio", 10 },
                                { "cutoff", 1500 }, { "fenv", 70 }, { "fa", 0.5f }, { "fd", 300 }, { "fs", 0 }, { "aa", 1 }, { "ad", 700 }, { "as", 0 }, { "ar", 600 },
                                { "dlymix", 30 }, { "dlytime", 2 }, { "dlyfb", 45 }, { "revmix", 25 }, { "volume", -8 } } },
        { "Sine Sub Bass",    { { "again", 100 }, { "aratio", 1 }, { "bgain", 12 }, { "bratio", 2 }, { "cgain", 0 }, { "dgain", 0 }, { "octave", -1 }, { "shape", 10 },
                                { "aa", 2 }, { "ad", 200 }, { "as", 100 }, { "ar", 120 }, { "chorus", 0 }, { "revmix", 0 }, { "volume", -4 } } },
        { "Odd Square Lead",  { { "again", 100 }, { "aratio", 1 }, { "bgain", 33 }, { "bratio", 3 }, { "cgain", 20 }, { "cratio", 5 }, { "dgain", 14 }, { "dratio", 7 },
                                { "stack", 2 }, { "spread", 12 }, { "cutoff", 4000 }, { "reso", 25 }, { "glide", 40 }, { "aa", 3 }, { "as", 85 }, { "ar", 200 },
                                { "dlymix", 20 }, { "dlytime", 2 }, { "volume", -10 } } },
        { "Brassy Partials",  { { "again", 100 }, { "aratio", 1 }, { "bgain", 50 }, { "bratio", 2 }, { "cgain", 33 }, { "cratio", 3 }, { "dgain", 25 }, { "dratio", 4 },
                                { "shape", 25 }, { "stack", 3 }, { "spread", 10 }, { "cutoff", 800 }, { "fenv", 55 }, { "fa", 60 }, { "fd", 500 }, { "fs", 40 },
                                { "aa", 30 }, { "as", 85 }, { "ar", 300 }, { "revmix", 15 }, { "volume", -10 } } },
        { "Laser Drop",       { { "again", 100 }, { "aratio", 1 }, { "bgain", 60 }, { "bratio", 1.5f }, { "cgain", 30 }, { "cratio", 3.5f }, { "dgain", 0 },
                                { "penv", 24 }, { "pdecay", 400 }, { "shape", 40 }, { "aa", 1 }, { "ad", 900 }, { "as", 0 }, { "ar", 400 }, { "dlymix", 30 }, { "volume", -8 } } } };

    // ---- Twin 80: u* upper layer, l* lower layer (saw, sqr, pw, pwm, noise, oct, det, hpf, lpf, res, fenv, key, fa..fr, va..vr, level, pan) ----
    const std::vector<P> twin {
        { "Deep Pulse Pad",   { { "usaw", 70 }, { "usqr", 0 }, { "ulpf", 1600 }, { "ures", 25 }, { "ufenv", 25 }, { "ufa", 700 }, { "ufd", 1500 }, { "ufs", 50 }, { "uva", 600 }, { "uvs", 90 }, { "uvr", 1600 },
                                { "lsaw", 0 }, { "lsqr", 80 }, { "lpwm", 55 }, { "loct", -1 }, { "llpf", 1100 }, { "lres", 30 }, { "lfenv", 20 }, { "lva", 400 }, { "lvs", 90 }, { "lvr", 1600 },
                                { "lforate", 0.5f }, { "drift", 35 }, { "ensemble", 60 }, { "dlymix", 22 }, { "dlytime", 5 }, { "revmix", 35 }, { "revsize", 80 } } },
        { "Brass Section 80", { { "usaw", 90 }, { "ulpf", 700 }, { "ures", 15 }, { "ufenv", 55 }, { "ufa", 60 }, { "ufd", 450 }, { "ufs", 35 }, { "uva", 30 }, { "uvs", 85 }, { "uvr", 300 },
                                { "lsaw", 70 }, { "lsqr", 0 }, { "ldet", -9 }, { "llpf", 900 }, { "lfenv", 45 }, { "lfa", 90 }, { "lva", 40 }, { "lvr", 300 }, { "ensemble", 30 }, { "revmix", 15 } } },
        { "Analog Strings",   { { "usaw", 80 }, { "uhpf", 250 }, { "ulpf", 4000 }, { "ufenv", 0 }, { "uva", 350 }, { "uvs", 95 }, { "uvr", 1200 }, { "udet", 9 },
                                { "lsaw", 60 }, { "lsqr", 40 }, { "lpwm", 40 }, { "ldet", -9 }, { "llpf", 2500 }, { "lfenv", 0 }, { "lva", 450 }, { "lvs", 95 }, { "lvr", 1400 },
                                { "lforate", 0.6f }, { "ensemble", 85 }, { "revmix", 30 } } },
        { "PWM Choir",        { { "usaw", 0 }, { "usqr", 80 }, { "upwm", 70 }, { "ulpf", 1400 }, { "ures", 35 }, { "uva", 500 }, { "uvs", 90 }, { "uvr", 1500 },
                                { "lsaw", 0 }, { "lsqr", 70 }, { "lpwm", 60 }, { "loct", 1 }, { "lhpf", 600 }, { "llpf", 2200 }, { "lva", 700 }, { "lvr", 1800 },
                                { "lforate", 0.4f }, { "ensemble", 70 }, { "revmix", 40 }, { "revsize", 85 } } },
        { "Funky Clav",       { { "usaw", 0 }, { "usqr", 90 }, { "upw", 20 }, { "uhpf", 400 }, { "ulpf", 1500 }, { "ures", 45 }, { "ufenv", 60 }, { "ufd", 160 }, { "ufs", 0 },
                                { "uva", 1 }, { "uvd", 350 }, { "uvs", 0 }, { "uvr", 120 }, { "lon", 0 }, { "ensemble", 0 }, { "revmix", 8 } } },
        { "Ring Bells",       { { "usaw", 0 }, { "usqr", 60 }, { "uvd", 1200 }, { "uvs", 10 }, { "uvr", 900 }, { "ulpf", 6000 }, { "lsaw", 0 }, { "lsqr", 60 }, { "loct", 1 }, { "ldet", 12 },
                                { "lvd", 1200 }, { "lvs", 10 }, { "lvr", 900 }, { "llpf", 6000 }, { "ring", 70 }, { "dlymix", 30 }, { "dlytime", 7 }, { "revmix", 30 } } },
        { "Sub Bass Duo",     { { "usaw", 80 }, { "ulpf", 600 }, { "ures", 30 }, { "ufenv", 40 }, { "ufd", 250 }, { "ufs", 15 }, { "uva", 2 }, { "uvs", 80 }, { "uvr", 120 },
                                { "lon", 0 }, { "sub", 70 }, { "ensemble", 0 }, { "revmix", 0 }, { "voices", 1 }, { "glide", 60 }, { "volume", 2 } } },
        { "Lush Lead",        { { "usaw", 90 }, { "ulpf", 3000 }, { "ures", 25 }, { "ufenv", 30 }, { "uva", 5 }, { "uvs", 90 }, { "uvr", 300 }, { "udet", 8 },
                                { "lsaw", 80 }, { "ldet", -8 }, { "llpf", 3000 }, { "lva", 5 }, { "lvr", 300 }, { "vib", 12 }, { "lforate", 5.5f }, { "glide", 80 }, { "voices", 1 },
                                { "dlymix", 25 }, { "dlytime", 7 }, { "revmix", 20 }, { "volume", -5 } } } };
    // ---- Nightshift ----
    const std::vector<P> nightshift {
        { "Night Drive Arp",  { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", 1 }, { "unison", 3 }, { "cutoff", 1600 }, { "reso", 40 }, { "fenv", 45 }, { "arp", 1 }, { "arprate", 1 }, { "arpoct", 2 }, { "seqdepth", 50 } } },
        { "Filter Sequence",  { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", -1 }, { "o3level", 0 }, { "cutoff", 700 }, { "reso", 65 }, { "fenv", 20 }, { "arp", 3 }, { "arprate", 1 }, { "arpoct", 1 },
                                { "arpgate", 75 }, { "seqdepth", 90 } } },
        { "90s Dance",        { { "o1wave", 3 }, { "o2wave", 2 }, { "o2oct", 1 }, { "unison", 1 }, { "cutoff", 3200 }, { "reso", 25 }, { "fenv", 30 }, { "arp", 1 }, { "arprate", 1 }, { "arpoct", 2 },
                                { "arpgate", 45 }, { "seqdepth", 20 }, { "chorus", 35 }, { "dlymix", 22 } } },
        { "Trance Runner",    { { "o1wave", 2 }, { "o2wave", 2 }, { "o2fine", 12 }, { "unison", 7 }, { "detune", 45 }, { "width", 95 }, { "cutoff", 4000 }, { "fenv", 30 }, { "fd", 180 },
                                { "arp", 3 }, { "arprate", 1 }, { "arpoct", 3 }, { "seqdepth", 30 }, { "dlymix", 35 }, { "dlyfb", 55 }, { "revmix", 30 } } },
        { "Wobble Steps",     { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", -1 }, { "cutoff", 400 }, { "reso", 60 }, { "lfodepth", 70 }, { "lfosync", 5 }, { "arp", 5 }, { "arprate", 0 },
                                { "arpgate", 95 }, { "seqdepth", 0 }, { "decimix", 25 }, { "decibits", 8 } } },
        { "Phase Arp",        { { "o1wave", 3 }, { "o2wave", 2 }, { "o2fine", 30 }, { "cutoff", 2600 }, { "arp", 4 }, { "arprate", 2 }, { "arpoct", 2 }, { "phaser", 70 }, { "seqdepth", 40 },
                                { "dlymix", 25 } } },
        { "Night Pad",        { { "o1wave", 2 }, { "o2wave", 2 }, { "o2fine", 9 }, { "unison", 5 }, { "detune", 35 }, { "cutoff", 1400 }, { "aa", 700 }, { "as", 90 }, { "ar", 1800 }, { "fa", 900 },
                                { "fd", 2000 }, { "arp", 0 }, { "seqdepth", 35 }, { "chorus", 50 }, { "revmix", 45 } } },
        { "Lo-Fi Arp",        { { "o1wave", 1 }, { "o2wave", 3 }, { "o2oct", 1 }, { "cutoff", 2400 }, { "arp", 2 }, { "arprate", 1 }, { "arpoct", 2 }, { "decimix", 70 }, { "decibits", 6 }, { "swing", 30 },
                                { "seqdepth", 25 } }  },
        // ---- the kinds of sound a club synth is used for: pads, gated chords, plucks, leads that slide, basses, risers ----
        { "Anthem Supersaw", { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 12 }, { "o2level", 75 }, { "o3wave", 2 }, { "o3oct", 1 }, { "o3level", 30 },
                                { "unison", 7 }, { "detune", 65 }, { "width", 100 }, { "cutoff", 9000 }, { "reso", 10 }, { "fenv", 15 }, { "fa", 1 }, { "fd", 600 }, { "fs", 70 }, { "key", 20 },
                                { "aa", 8 }, { "ad", 500 }, { "as", 95 }, { "ar", 600 }, { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 25 },
                                { "dlymix", 18 }, { "dlytime", 7 }, { "revmix", 30 }, { "revsize", 75 }, { "volume", -18 } } },
        { "Gated Chords",     { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 12 }, { "o2level", 70 }, { "o3wave", 3 }, { "o3oct", -1 }, { "o3level", 20 },
                                { "unison", 7 }, { "detune", 45 }, { "width", 90 }, { "cutoff", 3800 }, { "reso", 20 }, { "fenv", 0 },
                                { "aa", 2 }, { "as", 100 }, { "ar", 200 }, { "arp", 0 }, { "seqdest", 1 }, { "seqdepth", 100 }, { "st1", 100 }, { "st2", 0 }, { "st3", 100 }, { "st4", 100 }, { "st5", 0 }, { "st6", 100 }, { "st7", 100 }, { "st8", 0 }, { "st9", 100 }, { "st10", 0 }, { "st11", 100 }, { "st12", 100 }, { "st13", 0 }, { "st14", 100 }, { "st15", 100 }, { "st16", 0 },
                                { "chorus", 20 }, { "dlymix", 12 }, { "dlytime", 7 }, { "dlyfb", 20 }, { "revmix", 14 }, { "volume", -15 } } },
        { "Club Pluck",       { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", 0 }, { "o2fine", 6 }, { "o2level", 55 }, { "o3level", 0 }, { "unison", 3 }, { "detune", 25 },
                                { "cutoff", 500 }, { "reso", 30 }, { "fenv", 75 }, { "fa", 0.5f }, { "fd", 220 }, { "fs", 0 }, { "fr", 200 },
                                { "aa", 1 }, { "ad", 350 }, { "as", 0 }, { "ar", 250 }, { "arp", 0 }, { "seqdepth", 0 },
                                { "dlymix", 30 }, { "dlytime", 7 }, { "dlyfb", 40 }, { "revmix", 25 }, { "volume", -5 } } },
        { "Rolling Bass Arp", { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", -1 }, { "o2fine", 0 }, { "o2level", 60 }, { "o3level", 0 }, { "unison", 1 },
                                { "cutoff", 700 }, { "reso", 35 }, { "fenv", 50 }, { "fd", 150 }, { "fs", 0 }, { "aa", 1 }, { "ad", 200 }, { "as", 60 }, { "ar", 80 },
                                { "arp", 1 }, { "arprate", 1 }, { "arpoct", 1 }, { "arpgate", 60 }, { "seqdepth", 30 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 5 }, { "volume", -8 } } },
        { "Slide Lead",       { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 8 }, { "o2level", 80 }, { "o3level", 0 }, { "unison", 3 }, { "detune", 20 },
                                { "mono", 2 }, { "glide", 120 }, { "cutoff", 3500 }, { "reso", 20 }, { "fenv", 15 }, { "aa", 5 }, { "as", 90 }, { "ar", 300 },
                                { "arp", 0 }, { "seqdepth", 0 }, { "dlymix", 25 }, { "dlytime", 7 }, { "revmix", 25 }, { "volume", -8 } } },
        { "Scoop Lead",       { { "o1wave", 3 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 5 }, { "o2level", 60 }, { "o3level", 0 }, { "unison", 1 },
                                { "mono", 1 }, { "glide", 60 }, { "penv", -5 }, { "ptime", 180 }, { "cutoff", 4000 }, { "reso", 15 }, { "fenv", 10 },
                                { "aa", 3 }, { "as", 85 }, { "ar", 250 }, { "arp", 0 }, { "seqdepth", 0 }, { "dlymix", 28 }, { "dlytime", 7 }, { "revmix", 22 }, { "volume", -8 } } },
        { "Clean Organ",      { { "o1wave", 0 }, { "o2wave", 3 }, { "o2oct", 1 }, { "o2fine", 0 }, { "o2level", 25 }, { "o3wave", 1 }, { "o3oct", -1 }, { "o3level", 40 }, { "unison", 1 },
                                { "cutoff", 12000 }, { "reso", 0 }, { "fenv", 0 }, { "key", 0 }, { "aa", 5 }, { "as", 100 }, { "ar", 120 },
                                { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 15 }, { "volume", -16 } } },
        { "Wobble Pad", { { "o1wave", 3 }, { "o2wave", 1 }, { "o2oct", 1 }, { "o2fine", 4 }, { "o2level", 45 }, { "o3level", 0 }, { "unison", 2 }, { "detune", 15 }, { "width", 60 },
                                { "cutoff", 3200 }, { "reso", 30 }, { "fenv", 0 }, { "aa", 250 }, { "as", 95 }, { "ar", 900 },
                                { "lfowave", 1 }, { "lfosync", 10 }, { "lfodest", 1 }, { "lfodepth", 8 }, { "arp", 0 }, { "seqdepth", 0 },
                                { "chorus", 0 }, { "phaser", 60 }, { "dlymix", 15 }, { "dlytime", 8 }, { "revmix", 30 }, { "volume", -12 } } },
        { "Noise Riser",      { { "o1wave", 4 }, { "o1level", 100 }, { "o2level", 0 }, { "o3level", 0 }, { "unison", 1 }, { "ftype", 2 }, { "cutoff", 1500 }, { "reso", 40 }, { "fenv", 0 }, { "key", 0 },
                                { "lfowave", 2 }, { "lfosync", 13 }, { "lfodest", 0 }, { "lfodepth", 100 }, { "aa", 50 }, { "as", 100 }, { "ar", 800 },
                                { "arp", 0 }, { "seqdest", 1 }, { "seqdepth", 60 }, { "st1", 100 }, { "st2", 35 }, { "st3", 70 }, { "st4", 35 }, { "st5", 100 }, { "st6", 35 }, { "st7", 70 }, { "st8", 35 }, { "st9", 100 }, { "st10", 35 }, { "st11", 70 }, { "st12", 35 }, { "st13", 100 }, { "st14", 35 }, { "st15", 70 }, { "st16", 35 }, { "chorus", 0 }, { "width", 100 },
                                { "dlymix", 20 }, { "revmix", 50 }, { "revsize", 85 }, { "volume", -3 } } },
        { "Rising Arp FX",    { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", 1 }, { "o2level", 40 }, { "o3level", 0 }, { "unison", 3 }, { "detune", 20 }, { "cutoff", 3000 }, { "fenv", 30 }, { "fd", 150 },
                                { "lfowave", 2 }, { "lfosync", 13 }, { "lfodest", 1 }, { "lfodepth", 100 }, { "arp", 1 }, { "arprate", 1 }, { "arpoct", 3 }, { "arpgate", 50 },
                                { "seqdepth", 0 }, { "dlymix", 40 }, { "dlytime", 7 }, { "dlyfb", 50 }, { "revmix", 35 } } },
        // ---- basses ----
        { "Deep Saw Bass",    { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 5 }, { "o2level", 60 }, { "o3wave", 0 }, { "o3oct", -1 }, { "o3level", 60 }, { "unison", 1 },
                                { "mono", 1 }, { "cutoff", 3000 }, { "reso", 5 }, { "fenv", 0 }, { "key", 0 }, { "aa", 2 }, { "as", 100 }, { "ar", 150 },
                                { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", -4 } } },
        { "Offbeat Roller",   { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", -1 }, { "o2fine", 0 }, { "o2level", 40 }, { "o3level", 0 }, { "unison", 1 }, { "mono", 1 },
                                { "cutoff", 500 }, { "reso", 30 }, { "fenv", 55 }, { "fd", 120 }, { "fs", 0 }, { "key", 30 }, { "aa", 1 }, { "ad", 200 }, { "as", 60 }, { "ar", 60 },
                                { "arp", 5 }, { "arprate", 1 }, { "arpoct", 1 }, { "arpgate", 70 }, { "seqdest", 1 }, { "seqdepth", 100 }, { "st1", 0 }, { "st2", 100 }, { "st3", 100 }, { "st4", 100 }, { "st5", 0 }, { "st6", 100 }, { "st7", 100 }, { "st8", 100 }, { "st9", 0 }, { "st10", 100 }, { "st11", 100 }, { "st12", 100 }, { "st13", 0 }, { "st14", 100 }, { "st15", 100 }, { "st16", 100 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", 1 } } },
        { "Octave Bass",      { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", 0 }, { "o2fine", 0 }, { "o2level", 70 }, { "o3level", 0 }, { "unison", 1 }, { "mono", 1 },
                                { "cutoff", 1400 }, { "reso", 25 }, { "fenv", 40 }, { "fd", 200 }, { "fs", 20 }, { "key", 30 }, { "aa", 1 }, { "as", 80 }, { "ar", 60 },
                                { "arp", 1 }, { "arprate", 0 }, { "arpoct", 2 }, { "arpgate", 55 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", 4 } } },
        { "Wobble Bass",      { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", -1 }, { "o2fine", 0 }, { "o2level", 60 }, { "o3level", 0 }, { "unison", 1 }, { "mono", 1 },
                                { "cutoff", 250 }, { "reso", 55 }, { "fenv", 0 }, { "key", 20 }, { "lfowave", 0 }, { "lfosync", 5 }, { "lfodest", 0 }, { "lfodepth", 75 },
                                { "aa", 1 }, { "as", 100 }, { "ar", 100 }, { "arp", 0 }, { "seqdepth", 0 }, { "decimix", 15 }, { "decibits", 10 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", -6 } } },
        { "Reese Bass",       { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 0 }, { "o2fine", 18 }, { "o2level", 90 }, { "o3wave", 0 }, { "o3oct", -1 }, { "o3level", 50 },
                                { "unison", 2 }, { "detune", 30 }, { "width", 30 }, { "mono", 1 }, { "glide", 30 }, { "cutoff", 1200 }, { "reso", 15 }, { "fenv", 0 }, { "key", 30 },
                                { "aa", 2 }, { "as", 100 }, { "ar", 150 }, { "arp", 0 }, { "seqdepth", 0 }, { "phaser", 25 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", -5 } } },
        { "Pluck Bass",       { { "o1wave", 2 }, { "o2wave", 3 }, { "o2oct", -1 }, { "o2fine", 0 }, { "o2level", 50 }, { "o3level", 0 }, { "unison", 1 }, { "mono", 1 },
                                { "cutoff", 250 }, { "reso", 35 }, { "fenv", 70 }, { "fd", 180 }, { "fs", 0 }, { "key", 40 }, { "aa", 1 }, { "ad", 400 }, { "as", 30 }, { "ar", 80 },
                                { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", 2 } } },
        { "Sub Bass",         { { "o1wave", 0 }, { "o2wave", 1 }, { "o2oct", 1 }, { "o2fine", 0 }, { "o2level", 15 }, { "o3level", 0 }, { "unison", 1 }, { "mono", 2 }, { "glide", 20 },
                                { "cutoff", 600 }, { "reso", 0 }, { "fenv", 0 }, { "key", 0 }, { "aa", 3 }, { "as", 100 }, { "ar", 120 },
                                { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", -1 } } },
        { "Sweep Bass",       { { "o1wave", 2 }, { "o1oct", 0 }, { "o2wave", 3 }, { "o2oct", -1 }, { "o2fine", 0 }, { "o2level", 50 }, { "o3level", 0 }, { "unison", 1 },
                                { "mono", 1 }, { "glide", 40 }, { "cutoff", 300 }, { "reso", 45 }, { "fenv", 60 }, { "fd", 400 }, { "fs", 10 }, { "key", 30 },
                                { "aa", 1 }, { "as", 90 }, { "ar", 120 }, { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 0 }, { "dlymix", 0 }, { "revmix", 0 }, { "volume", -2 } } },
        { "Euphoria Arp",     { { "o1wave", 2 }, { "o2wave", 2 }, { "o2oct", 1 }, { "o2fine", 7 }, { "o2level", 45 }, { "o3level", 0 }, { "unison", 5 }, { "detune", 35 }, { "width", 85 },
                                { "cutoff", 2500 }, { "reso", 25 }, { "fenv", 40 }, { "fd", 160 }, { "fs", 20 }, { "arp", 3 }, { "arprate", 1 }, { "arpoct", 2 }, { "arpgate", 40 },
                                { "seqdepth", 20 }, { "dlymix", 35 }, { "dlytime", 7 }, { "dlyfb", 45 }, { "revmix", 30 } } },
        { "Drifting Pan Pad", { { "o1wave", 0 }, { "o2wave", 1 }, { "o2oct", 1 }, { "o2fine", 6 }, { "o2level", 50 }, { "o3wave", 1 }, { "o3oct", -1 }, { "o3level", 45 }, { "unison", 3 }, { "detune", 20 },
                                { "cutoff", 900 }, { "reso", 10 }, { "fenv", 35 }, { "fa", 1500 }, { "fd", 3000 }, { "fs", 30 }, { "key", 10 }, { "aa", 1200 }, { "as", 90 }, { "ar", 2500 },
                                { "lfowave", 0 }, { "lfosync", 11 }, { "lfodest", 3 }, { "lfodepth", 70 }, { "arp", 0 }, { "seqdepth", 0 }, { "chorus", 45 },
                                { "dlymix", 25 }, { "dlytime", 9 }, { "dlyfb", 50 }, { "revmix", 60 }, { "revsize", 95 }, { "volume", -9 } } } };
    // ---- Sketch: shape 0 Sine 1 Round 2 Saw 3 Square 4 Scribble 5 Hollow 6 Bumps 7 Buzz ----
    const std::vector<P> sketch {
        { "Drafted Lead",     { { "o1shape", 2 }, { "o2shape", 4 }, { "o2det", 8 }, { "o3shape", 3 }, { "o3oct", -1 }, { "cutoff", 2400 }, { "reso", 35 }, { "fenv", 35 }, { "glide", 60 }, { "voices", 1 },
                                { "dlymix", 22 } } },
        { "Cloud Chords",     { { "o1shape", 0 }, { "o2shape", 3 }, { "o2oct", 1 }, { "o2vol", 40 }, { "o2bits", 6 }, { "o3shape", 3 }, { "o3crush", 30 }, { "cutoff", 2000 }, { "fenv", 25 }, { "fd", 700 },
                                { "aa", 15 }, { "ad", 700 }, { "as", 70 }, { "ar", 700 }, { "dlymix", 25 }, { "revmix", 30 } } },
        { "Crushed Pad",      { { "o1shape", 5 }, { "o1bits", 5 }, { "o2shape", 6 }, { "o2crush", 45 }, { "o3vol", 0 }, { "cutoff", 1800 }, { "aa", 800 }, { "as", 90 }, { "ar", 1500 },
                                { "l2depth", 50 }, { "l2rate", 0.15f }, { "revmix", 45 }, { "revsize", 80 } } },
        { "Scribble Bass",    { { "o1shape", 4 }, { "o1oct", -1 }, { "o2shape", 3 }, { "o2oct", -2 }, { "o2vol", 60 }, { "o3vol", 0 }, { "cutoff", 700 }, { "reso", 35 }, { "fenv", 40 },
                                { "fd", 220 }, { "fs", 10 }, { "voices", 1 }, { "glide", 30 }, { "enhance", 0 } } },
        { "Hollow Glide",     { { "o1shape", 5 }, { "o2shape", 5 }, { "o2det", -12 }, { "o3vol", 0 }, { "glide", 180 }, { "voices", 1 }, { "l1depth", 12 }, { "l1rate", 5.5f }, { "dlymix", 20 }, { "volume", -4 } } },
        { "Morphing Keys",    { { "o1shape", 1 }, { "o2shape", 6 }, { "o2oct", 1 }, { "o3vol", 0 }, { "l2dest", 2 }, { "l2depth", 60 }, { "l2rate", 0.3f }, { "aa", 3 }, { "ad", 900 }, { "as", 40 },
                                { "ar", 500 }, { "revmix", 25 } } },
        { "8-Bit Buzz",       { { "o1shape", 7 }, { "o1bits", 4 }, { "o1crush", 55 }, { "o2vol", 0 }, { "o3vol", 0 }, { "cutoff", 8000 }, { "voices", 1 }, { "aa", 1 }, { "as", 100 }, { "ar", 60 },
                                { "enhance", 0 }, { "volume", -5 } } } };
    // ---- Rave: o*wave 0 Sine 1 Saw 2 Square 3 Triangle 4 Supersaw ----
    const std::vector<P> rave {
        { "Overtone Lead",    { { "o1wave", 4 }, { "o2wave", 4 }, { "o2oct", 1 }, { "o2level", 55 }, { "o3wave", 2 }, { "o3oct", -2 }, { "o3level", 40 }, { "cutoff", 5000 }, { "fenv", 20 },
                                { "dlymix", 30 }, { "revmix", 30 } } },
        { "Hands Up",         { { "o1wave", 4 }, { "o2wave", 4 }, { "o2fine", 15 }, { "o3level", 0 }, { "unison", 9 }, { "detune", 50 }, { "cutoff", 7000 }, { "dlymix", 25 }, { "revmix", 25 },
                                { "eqhigh", 3 } } },
        { "Trance Pluck",     { { "o1wave", 4 }, { "o2wave", 1 }, { "o2oct", 1 }, { "o2level", 35 }, { "o3level", 0 }, { "cutoff", 900 }, { "reso", 25 }, { "fenv", 70 }, { "ma", 0.5f }, { "md", 180 }, { "ms", 0 },
                                { "ad", 280 }, { "as", 0 }, { "ar", 250 }, { "dlymix", 40 }, { "dlyfb", 50 }, { "revmix", 30 }, { "volume", -8 } } },
        { "Gated Anthem Pad", { { "o1wave", 4 }, { "o2wave", 4 }, { "o2oct", 1 }, { "o2level", 40 }, { "o3level", 0 }, { "cutoff", 3500 }, { "aa", 60 }, { "as", 100 }, { "ar", 500 }, { "gate", 90 },
                                { "gaterate", 1 }, { "gatepat", 2 }, { "chorus", 30 }, { "revmix", 35 } } },
        { "Rolling Bass",     { { "o1wave", 1 }, { "o2wave", 2 }, { "o2oct", -1 }, { "o2level", 50 }, { "o3level", 0 }, { "cutoff", 500 }, { "reso", 35 }, { "fenv", 40 }, { "md", 120 }, { "ms", 10 },
                                { "ad", 150 }, { "as", 40 }, { "ar", 60 }, { "gate", 70 }, { "gatepat", 1 }, { "dlymix", 0 }, { "revmix", 0 }, { "voices", 1 }, { "volume", 0 } } },
        { "FM Stab",          { { "o1wave", 0 }, { "o2wave", 0 }, { "o2oct", 1 }, { "o2level", 0 }, { "fm", 65 }, { "o3level", 0 }, { "cutoff", 8000 }, { "ad", 400 }, { "as", 0 }, { "ar", 300 },
                                { "drive", 35 }, { "dlymix", 30 }, { "revmix", 25 }, { "volume", -8 } } },
        { "Flanged Sweep",    { { "o1wave", 4 }, { "o2level", 0 }, { "o3level", 0 }, { "cutoff", 2000 }, { "lfodepth", 60 }, { "lfosync", 11 }, { "aa", 400 }, { "as", 100 }, { "ar", 1500 },
                                { "flanger", 70 }, { "revmix", 40 } } },
        { "Driven Supersaw",  { { "o1wave", 4 }, { "o2wave", 4 }, { "o2oct", -1 }, { "o2level", 50 }, { "o3level", 0 }, { "cutoff", 4500 }, { "reso", 20 }, { "drive", 55 }, { "eqlow", 3 },
                                { "dlymix", 20 }, { "revmix", 20 } } } };
    // ---- Patchbay: c*src 0 Off 1 LFO 2 S&H 3 Env1 4 Env2 5 VCO2 6 Noise 7 Velocity 8 Mod wheel 9 Key;
    //                c*dst 0 VCO1 pitch 1 VCO2 pitch 2 PW 3 Cutoff 4 Reso 5 VCA 6 LFO rate 7 Pan; ranges 0 32' .. 4 2' ----
    // ---- Ribbon: chords that glide ----
    // ---- Horns: mute 0 open / 1 Harmon / 2 cup / 3 plunger; voices 1 = a solo player (legato), more = a section ----
    const std::vector<P> trombone {
        { "Salsa Bone",        { } },
        { "Ballad Bone",       { { "bright", 30 }, { "dynamics", 50 }, { "bite", 10 }, { "scoop", 15 }, { "breath", 18 }, { "vib", 25 }, { "vibrate", 4.8f }, { "aa", 60 }, { "ar", 380 },
                                 { "glide", 140 }, { "revmix", 38 }, { "revsize", 75 } } },
        { "Bone Section",      { { "voices", 3 }, { "spread", 55 }, { "bright", 62 }, { "bite", 55 }, { "vib", 8 }, { "revmix", 28 } } },
        { "Big Band Blast",    { { "bright", 85 }, { "dynamics", 90 }, { "bite", 80 }, { "scoop", 20 }, { "growl", 12 }, { "voices", 4 }, { "spread", 40 }, { "fall", 35 }, { "revmix", 30 } } },
        { "Slide Glide",       { { "glide", 450 }, { "scoop", 60 }, { "bite", 20 }, { "bright", 48 }, { "vib", 30 }, { "vibdelay", 500 } } },
        { "Plunger Wah Bone",  { { "mute", 3 }, { "growl", 30 }, { "bright", 70 }, { "bite", 40 }, { "scoop", 45 }, { "vib", 10 }, { "volume", 2 } } },
        { "Dark Bass Bone",    { { "size", 60 }, { "bright", 25 }, { "dynamics", 60 }, { "bite", 35 }, { "breath", 8 }, { "vib", 5 }, { "ar", 90 }, { "revmix", 15 } } },
        { "Falling Shouts",    { { "fall", 75 }, { "bite", 70 }, { "bright", 75 }, { "scoop", 25 }, { "growl", 18 }, { "ar", 260 } } } };

    const std::vector<P> trumpet {
        { "Mariachi Gold",     { } },
        { "Salsa Lead",        { { "vib", 10 }, { "bright", 80 }, { "bite", 70 }, { "scoop", 15 }, { "fall", 30 }, { "revmix", 20 } } },
        { "Jazz Ballad",       { { "bright", 42 }, { "dynamics", 55 }, { "bite", 15 }, { "breath", 22 }, { "vib", 30 }, { "vibrate", 5.0f }, { "vibdelay", 450 }, { "aa", 45 },
                                 { "ar", 300 }, { "glide", 60 }, { "revmix", 40 }, { "revsize", 75 } } },
        { "Horn Section Hits", { { "voices", 4 }, { "spread", 45 }, { "bright", 82 }, { "bite", 85 }, { "vib", 0 }, { "fall", 20 }, { "ar", 70 } } },
        { "Fanfare",           { { "voices", 3 }, { "spread", 30 }, { "bright", 90 }, { "dynamics", 85 }, { "bite", 60 }, { "vib", 12 }, { "revmix", 45 }, { "revsize", 85 } } },
        { "Soft Flugel",       { { "size", 45 }, { "bright", 22 }, { "dynamics", 40 }, { "bite", 5 }, { "breath", 26 }, { "scoop", 10 }, { "vib", 18 }, { "aa", 70 }, { "ar", 420 },
                                 { "revmix", 36 } } },
        { "Shake And Fall",    { { "vib", 75 }, { "vibrate", 8.5f }, { "vibdelay", 120 }, { "fall", 80 }, { "bite", 60 }, { "ar", 280 } } },
        { "Piccolo Brilliance",{ { "size", -60 }, { "bright", 88 }, { "bite", 40 }, { "vib", 15 }, { "scoop", 8 }, { "revmix", 30 } } } };

    const std::vector<P> mutedtrumpet {
        { "Harmon Night",      { } },
        { "Harmon Up Close",   { { "breath", 35 }, { "bright", 35 }, { "bite", 20 }, { "vib", 0 }, { "revmix", 10 }, { "dlymix", 18 }, { "dlytime", 8 } } },
        { "Cup Mute Croon",    { { "mute", 2 }, { "bright", 50 }, { "vib", 25 }, { "vibrate", 5.0f }, { "bite", 25 }, { "revmix", 30 } } },
        { "Talking Plunger",   { { "mute", 3 }, { "growl", 20 }, { "bright", 70 }, { "scoop", 35 }, { "vib", 10 } } },
        { "Muted Section",     { { "voices", 3 }, { "spread", 40 }, { "mute", 2 }, { "bright", 60 }, { "bite", 50 } } },
        { "Smoky Club",        { { "breath", 40 }, { "bright", 30 }, { "dynamics", 45 }, { "glide", 80 }, { "vib", 12 }, { "vibdelay", 600 }, { "aa", 55 }, { "ar", 350 },
                                 { "revmix", 42 }, { "revsize", 70 } } },
        { "Harmon Echo",       { { "bite", 35 }, { "dlymix", 35 }, { "dlytime", 7 }, { "dlyfb", 45 }, { "revmix", 30 } } },
        { "Wah Doo Section",   { { "mute", 3 }, { "voices", 4 }, { "spread", 50 }, { "bright", 65 }, { "bite", 45 } } } };

    const std::vector<P> sax {
        { "Tenor Breath",      { } },
        { "Alto Bright",       { { "size", -40 }, { "bright", 68 }, { "breath", 22 }, { "vib", 25 }, { "vibrate", 5.6f }, { "bite", 35 } } },
        { "Soul Growl",        { { "growl", 45 }, { "bright", 72 }, { "dynamics", 85 }, { "bite", 45 }, { "scoop", 45 }, { "fall", 25 }, { "revmix", 25 } } },
        { "Baritone Low",      { { "size", 80 }, { "bright", 42 }, { "breath", 25 }, { "bite", 40 }, { "vib", 8 }, { "ar", 90 }, { "revmix", 15 } } },
        { "Soprano Sweet",     { { "size", -80 }, { "bright", 45 }, { "breath", 18 }, { "vib", 32 }, { "vibrate", 5.8f }, { "scoop", 15 }, { "revmix", 40 } } },
        { "Late Night Ballad", { { "bright", 32 }, { "dynamics", 55 }, { "breath", 50 }, { "bite", 10 }, { "vib", 35 }, { "vibdelay", 450 }, { "aa", 60 }, { "ar", 450 },
                                 { "glide", 70 }, { "revmix", 45 }, { "revsize", 80 } } },
        { "Sax Section",       { { "voices", 4 }, { "spread", 45 }, { "bright", 58 }, { "bite", 45 }, { "vib", 12 } } },
        { "Honker",            { { "growl", 70 }, { "bright", 85 }, { "dynamics", 95 }, { "bite", 75 }, { "size", 20 }, { "fall", 40 }, { "breath", 15 } } } };

    const std::vector<P> ribbon {
        { "Morning Glide",    { } },
        { "Velvet Strings",   { { "wave", 0 }, { "unison", 5 }, { "detune", 50 }, { "width", 95 }, { "sub", 10 }, { "cutoff", 2000 }, { "reso", 5 }, { "glide", 600 },
                                { "aa", 700 }, { "ad", 1200 }, { "as", 90 }, { "ar", 1800 }, { "vib", 22 }, { "vibrate", 5.5f }, { "chorus", 60 }, { "dlymix", 0 },
                                { "revmix", 50 }, { "revsize", 88 }, { "volume", -5 } } },
        { "Glass Ribbons",    { { "wave", 5 }, { "unison", 1 }, { "sub", 0 }, { "cutoff", 14000 }, { "reso", 0 }, { "key", 0 }, { "glide", 300 }, { "aa", 2 }, { "ad", 1400 },
                                { "as", 15 }, { "ar", 1500 }, { "vib", 0 }, { "chorus", 10 }, { "dlymix", 35 }, { "dlyfb", 45 }, { "revmix", 40 }, { "volume", 0 } } },
        { "Organ Drift",      { { "wave", 4 }, { "unison", 1 }, { "sub", 40 }, { "cutoff", 8000 }, { "reso", 0 }, { "glide", 200 }, { "curve", 1 }, { "aa", 5 }, { "ad", 300 },
                                { "as", 100 }, { "ar", 80 }, { "vib", 40 }, { "vibrate", 6.8f }, { "chorus", 70 }, { "dlymix", 0 }, { "revmix", 15 }, { "volume", -7 } } },
        { "Slow Morph",       { { "wave", 2 }, { "unison", 3 }, { "detune", 20 }, { "sub", 0 }, { "cutoff", 6000 }, { "reso", 0 }, { "glide", 2500 }, { "hold", 1 },
                                { "aa", 1500 }, { "as", 100 }, { "ar", 4000 }, { "drift", 60 }, { "vib", 0 }, { "chorus", 20 }, { "dlymix", 30 }, { "dlyfb", 50 },
                                { "revmix", 70 }, { "revsize", 95 }, { "volume", -9 } } },
        { "Quick Slides",     { { "wave", 1 }, { "unison", 1 }, { "sub", 0 }, { "cutoff", 1200 }, { "reso", 45 }, { "key", 70 }, { "glide", 90 }, { "curve", 2 },
                                { "aa", 1 }, { "ad", 280 }, { "as", 0 }, { "ar", 220 }, { "vib", 0 }, { "chorus", 0 }, { "dlymix", 30 }, { "dlyfb", 40 }, { "revmix", 18 },
                                { "volume", -2 } } },
        { "Sine Dream",       { { "wave", 3 }, { "unison", 1 }, { "sub", 50 }, { "cutoff", 12000 }, { "reso", 0 }, { "glide", 700 }, { "aa", 40 }, { "ad", 2500 }, { "as", 40 },
                                { "ar", 2500 }, { "vib", 8 }, { "chorus", 0 }, { "dlymix", 45 }, { "dlyfb", 55 }, { "revmix", 35 }, { "volume", -9 } } },
        { "Reed Choir",       { { "wave", 6 }, { "unison", 4 }, { "detune", 30 }, { "sub", 0 }, { "cutoff", 900 }, { "reso", 55 }, { "key", 60 }, { "glide", 450 },
                                { "aa", 250 }, { "as", 90 }, { "ar", 1100 }, { "vib", 35 }, { "vibrate", 4.8f }, { "chorus", 30 }, { "dlymix", 0 }, { "revmix", 45 }, { "volume", -6 } } },
        { "Held Ribbons",     { { "wave", 1 }, { "unison", 3 }, { "detune", 18 }, { "sub", 25 }, { "cutoff", 700 }, { "reso", 15 }, { "key", 30 }, { "hold", 1 }, { "glide", 500 },
                                { "aa", 300 }, { "as", 95 }, { "ar", 3000 }, { "vib", 0 }, { "chorus", 40 }, { "dlymix", 0 }, { "revmix", 45 }, { "volume", -11 } } },
        { "Crossing Lines",   { { "leading", 1 }, { "wave", 0 }, { "unison", 2 }, { "detune", 8 }, { "sub", 0 }, { "cutoff", 9000 }, { "reso", 5 }, { "glide", 700 },
                                { "aa", 10 }, { "as", 90 }, { "ar", 500 }, { "vib", 0 }, { "chorus", 15 }, { "dlymix", 35 }, { "dlyfb", 35 }, { "revmix", 25 }, { "volume", -6 } } },
        { "Dark Pad Glide",   { { "wave", 0 }, { "unison", 5 }, { "detune", 35 }, { "sub", 70 }, { "cutoff", 380 }, { "reso", 35 }, { "key", 10 }, { "glide", 900 },
                                { "aa", 800 }, { "as", 90 }, { "ar", 2500 }, { "chorus", 30 }, { "dlymix", 0 }, { "revmix", 45 }, { "volume", -10 } } },
        // the first set, kept under their own names
        { "Silk Strings",     { { "wave", 0 }, { "unison", 5 }, { "detune", 40 }, { "width", 90 }, { "cutoff", 2400 }, { "glide", 600 }, { "aa", 400 }, { "ar", 1600 },
                                { "vib", 18 }, { "vibrate", 5.2f }, { "chorus", 45 }, { "revmix", 45 }, { "revsize", 85 }, { "volume", -6 } } },
        { "Glass Pad",        { { "wave", 5 }, { "unison", 2 }, { "detune", 12 }, { "sub", 0 }, { "cutoff", 9000 }, { "glide", 300 }, { "aa", 30 }, { "ad", 1800 }, { "as", 55 },
                                { "ar", 1400 }, { "chorus", 20 }, { "dlymix", 25 }, { "revmix", 40 }, { "volume", -4 } } },
        { "Chapel Organ",     { { "wave", 4 }, { "unison", 1 }, { "sub", 35 }, { "cutoff", 7000 }, { "reso", 0 }, { "glide", 250 }, { "curve", 1 }, { "aa", 15 }, { "as", 100 },
                                { "ar", 250 }, { "vib", 25 }, { "vibrate", 6.5f }, { "chorus", 50 }, { "revmix", 25 }, { "volume", -6 } } },
        { "Slow Saw Morph",   { { "wave", 0 }, { "unison", 3 }, { "detune", 30 }, { "cutoff", 1400 }, { "reso", 20 }, { "glide", 2200 }, { "hold", 1 }, { "aa", 900 },
                                { "ar", 2500 }, { "drift", 35 }, { "chorus", 35 }, { "revmix", 55 }, { "revsize", 92 }, { "volume", -7 } } },
        { "Square Slides",    { { "wave", 1 }, { "unison", 2 }, { "detune", 15 }, { "cutoff", 4200 }, { "glide", 110 }, { "curve", 2 }, { "aa", 8 }, { "ad", 600 }, { "as", 70 },
                                { "ar", 400 }, { "dlymix", 22 }, { "revmix", 25 }, { "volume", -8 } } },
        { "Sine Pad",         { { "wave", 3 }, { "unison", 2 }, { "detune", 10 }, { "sub", 25 }, { "cutoff", 12000 }, { "glide", 700 }, { "aa", 250 }, { "ar", 1800 },
                                { "vib", 12 }, { "chorus", 30 }, { "dlymix", 20 }, { "revmix", 50 }, { "volume", -7 } } },
        { "Reed Ensemble",    { { "wave", 6 }, { "unison", 4 }, { "detune", 22 }, { "cutoff", 3000 }, { "reso", 10 }, { "glide", 450 }, { "aa", 180 }, { "ar", 1100 },
                                { "vib", 30 }, { "vibrate", 4.6f }, { "chorus", 40 }, { "revmix", 45 }, { "volume", -6 } } },
        { "Held Saw Pad",     { { "hold", 1 }, { "glide", 500 }, { "aa", 300 }, { "ar", 3000 }, { "revmix", 45 }, { "volume", -6 } } },
        { "Crossing Triangles", { { "leading", 1 }, { "wave", 2 }, { "unison", 3 }, { "glide", 650 }, { "cutoff", 5000 }, { "aa", 120 }, { "ar", 1200 }, { "revmix", 40 }, { "volume", -6 } } },
        { "Deep Saw Pad",     { { "wave", 0 }, { "unison", 5 }, { "detune", 35 }, { "sub", 45 }, { "cutoff", 700 }, { "reso", 25 }, { "key", 20 }, { "glide", 900 },
                                { "aa", 600 }, { "ar", 2200 }, { "chorus", 30 }, { "revmix", 50 }, { "volume", -7 } } } };

    const std::vector<P> patchbay {
        { "Deep Water Sub", { { "v1wave", 1 }, { "v1range", 2 }, { "mix2", 0 }, { "cutoff", 48 }, { "reso", 45 }, { "e1amt", 5 }, { "e2a", 110 }, { "e2d", 420 }, { "e2s", 10 }, { "e2r", 90 }, { "c1amt", 0 }, { "c2amt", 0 }, { "voices", 1 }, { "volume", 2 } } },
        { "Round Sub Pluck",  { { "e2a", 3 }, { "e2d", 250 }, { "e2s", 0 }, { "e2r", 60 }, { "volume", 5 } } },
        { "Long Deep Sub",    { { "e2a", 60 }, { "e2d", 1200 }, { "e2s", 70 }, { "e2r", 250 } } },
        { "Growl Sub",        { { "drive", 75 }, { "cutoff", 75 }, { "reso", 55 }, { "v2wave", 0 }, { "v2range", 2 }, { "v2det", 0 }, { "mix2", 15 } } },
        { "Sub Kick Drop",    { { "cutoff", 60 }, { "e1a", 1 }, { "e1d", 90 }, { "e1s", 0 }, { "e1r", 50 }, { "e1amt", 30 },
                                { "c3src", 3 }, { "c3dst", 0 }, { "c3amt", 100 }, { "e2a", 1 }, { "e2d", 700 }, { "e2s", 0 }, { "e2r", 200 } } },
        { "Octave Sub",       { { "v2wave", 1 }, { "v2range", 1 }, { "v2det", 0 }, { "mix2", 45 }, { "cutoff", 45 } } },
        { "Sliding Sub",      { { "glide", 140 } } },
        { "Velocity Sub",     { { "c2amt", 45 }, { "reso", 50 }, { "velocity", 80 } } },
        { "Wobble Sub",       { { "c1src", 1 }, { "c1dst", 3 }, { "c1amt", 45 }, { "lfowave", 0 }, { "lforate", 3 }, { "cutoff", 60 }, { "reso", 60 }, { "e2d", 600 }, { "e2s", 80 }, { "volume", -2 } } },
        { "Breathing Sub Pad",{ { "voices", 6 }, { "e2a", 600 }, { "e2d", 1500 }, { "e2s", 80 }, { "e2r", 1200 }, { "c1src", 1 }, { "c1dst", 5 }, { "c1amt", 35 },
                                { "lfowave", 0 }, { "lforate", 0.4f }, { "v2wave", 0 }, { "v2range", 2 }, { "v2det", 8 }, { "mix2", 30 }, { "cutoff", 140 }, { "volume", -2 } } },
        { "Pulse Sub",        { { "c1src", 1 }, { "c1dst", 2 }, { "c1amt", 60 }, { "lforate", 0.8f }, { "cutoff", 90 }, { "reso", 30 } } },
        { "Heavy Bass",       { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 1 }, { "v1range", 0 }, { "v2wave", 0 }, { "v2range", 1 }, { "v2det", 6 }, { "mix2", 55 }, { "cutoff", 450 }, { "reso", 45 }, { "drive", 60 },
                                { "e1amt", 45 }, { "e1d", 300 }, { "e1s", 20 }, { "voices", 1 }, { "c1src", 0 }, { "c2src", 7 }, { "c2dst", 3 }, { "c2amt", 30 } } },
        { "32' Square Bass",  { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 1 }, { "v1range", 0 }, { "v2wave", 1 }, { "v2range", 1 }, { "mix2", 40 }, { "cutoff", 800 }, { "reso", 20 }, { "e1amt", 20 }, { "voices", 1 }, { "c1src", 0 } } },
        { "Sync Lead",        { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 0 }, { "v1range", 2 }, { "v2wave", 0 }, { "v2range", 3 }, { "v2sync", 1 }, { "mix1", 30 }, { "mix2", 80 }, { "cutoff", 3000 }, { "glide", 60 }, { "voices", 1 },
                                { "c1src", 3 }, { "c1dst", 1 }, { "c1amt", 40 }, { "c2src", 8 }, { "c2dst", 0 }, { "c2amt", 5 } } },
        { "S&H Bleeps",       { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 3 }, { "v1range", 3 }, { "mix2", 0 }, { "cutoff", 1500 }, { "reso", 70 }, { "lforate", 8 }, { "e2d", 150 }, { "e2s", 0 },
                                { "c1src", 2 }, { "c1dst", 3 }, { "c1amt", 70 }, { "c2src", 2 }, { "c2dst", 0 }, { "c2amt", 20 } } },
        { "Modular Perc",     { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 3 }, { "v1range", 2 }, { "mix2", 0 }, { "mixnoise", 30 }, { "vcftype", 1 }, { "cutoff", 1200 }, { "reso", 70 }, { "e1amt", 80 }, { "e1d", 90 }, { "e1s", 0 },
                                { "e2a", 0.5f }, { "e2d", 140 }, { "e2s", 0 }, { "e2r", 90 }, { "c1src", 2 }, { "c1dst", 3 }, { "c1amt", 30 } } },
        { "Drone Patch",      { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 0 }, { "v1range", 1 }, { "v2wave", 0 }, { "v2range", 2 }, { "v2det", 702 / 100.0f }, { "cutoff", 700 }, { "reso", 55 }, { "e2a", 1500 }, { "e2r", 2500 },
                                { "lforate", 0.08f }, { "c1src", 1 }, { "c1dst", 3 }, { "c1amt", 50 }, { "c2src", 1 }, { "c2dst", 7 }, { "c2amt", 60 } } },
        { "Wobble Patch",     { { "v1range", 1 }, { "mix2", 50 }, { "cutoff", 900 }, { "reso", 40 }, { "e1amt", 50 }, { "e2a", 2 }, { "e2d", 400 }, { "e2s", 90 }, { "e2r", 200 }, { "c1amt", 30 }, { "c2amt", 25 }, { "voices", 10 }, { "volume", -8 }, { "v1wave", 0 }, { "v1range", 1 }, { "v2wave", 1 }, { "v2range", 1 }, { "mix2", 60 }, { "cutoff", 300 }, { "reso", 55 }, { "drive", 45 }, { "lforate", 4 }, { "voices", 1 },
                                { "c1src", 1 }, { "c1dst", 3 }, { "c1amt", 80 }, { "c2src", 8 }, { "c2dst", 6 }, { "c2amt", 60 } } } };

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
    if (id == "tremolo") return tremolo;
    if (id == "vibe") return vibe;
    if (id == "octaver") return octaver;
    if (id == "pitchpedal") return pitchpedal;
    if (id == "spring") return spring;
    if (id == "sustainer") return sustainer;
    if (id == "acoustic") return acoustic;
    if (id == "bassdriver") return bassdriver;
    if (id == "analogdelay") return analogdelay;
    if (id == "swell") return swell;
    if (id == "guitareq") return guitareq;
    if (id == "prism") return prism;
    if (id == "twin") return twin;
    if (id == "nightshift") return nightshift;
    if (id == "sketch") return sketch;
    if (id == "rave") return rave;
    if (id == "patchbay") return patchbay;
    if (id == "ribbon") return ribbon;
    if (id == "trombone") return trombone;
    if (id == "trumpet") return trumpet;
    if (id == "mutedtrumpet") return mutedtrumpet;
    if (id == "sax") return sax;
    if (id == "eq") return eq;
    if (id == "dyneq") return dyneq;
    if (id == "tubeeq") return tubeeq;
    if (id == "coloreq") return coloreq;
    if (id == "compressor") return compressor;
    if (id == "buscomp") return buscomp;
    if (id == "limiter") return limiter;
    if (id == "multiband") return multiband;
    if (id == "punch") return punch;
    if (id == "noisegate") return noisegate;
    if (id == "deesser") return deesser;
    if (id == "autotune") return autotune;
    if (id == "voiceclean") return voiceclean;
    if (id == "vocalremove") return vocalremove;
    if (id == "reverb") return reverb;
    if (id == "delay") return delay;
    if (id == "dubdelay") return dubdelay;
    if (id == "shimmer") return shimmer;
    if (id == "widener") return widener;
    if (id == "chorus") return chorus;
    if (id == "phaser") return phaser;
    if (id == "rotary") return rotary;
    if (id == "ringmod") return ringmod;
    if (id == "gater") return gater;
    if (id == "amp") return amp;
    if (id == "bitcrusher") return bitcrusher;
    if (id == "subbass") return subbass;
    if (id == "acid") return acid;
    if (id == "kick") return kick;
    if (id == "vocoder") return vocoder;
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
