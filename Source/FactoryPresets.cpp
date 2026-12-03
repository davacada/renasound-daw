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
