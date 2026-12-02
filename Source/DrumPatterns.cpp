#include "DrumPatterns.h"

namespace rs::drumpatterns
{

namespace
{
    // GM drum notes, the way RENASOUND Drums' pads answer them
    enum : int { Kick = 36, Rim = 37, Snare = 38, Clap = 39, LowTom = 41, ClosedHat = 42, MidTom = 45, OpenHat = 46,
                 HighTom = 48, Crash = 49, Ride = 51, Tamb = 54, Cowbell = 56, Shaker = 70, Clave = 75 };

    // One line per drum. Each character is a step: X loud, x normal, o soft (a ghost note), anything else silent.
    // The steps fill the pattern's bars evenly, so 16 per bar = sixteenths, 32 = thirty-seconds, 12 = eighth triplets.
    struct Line { int note; const char* steps; };

    Pattern make (const char* name, const char* genre, int bars, double bpm, double swing, std::initializer_list<Line> lines)
    {
        Pattern p;
        p.name = name; p.genre = genre; p.bars = bars; p.bpm = bpm;
        const double total = bars * 4.0;
        for (auto& l : lines)
        {
            const juce::String s (l.steps);
            const juce::String steps = s.removeCharacters (" |");
            const int count = steps.length();
            if (count == 0) continue;
            const double step = total / count;
            for (int i = 0; i < count; ++i)
            {
                const auto c = steps[i];
                float vel = 0;
                if (c == 'X') vel = 0.95f; else if (c == 'x') vel = 0.72f; else if (c == 'o') vel = 0.42f;
                if (vel <= 0) continue;
                MidiNote n;
                n.pitch = l.note;
                n.start = i * step;
                // swing pushes every second sixteenth late
                if (swing > 0 && std::abs (step - 0.25) < 1.0e-6 && (i % 2) == 1) n.start += swing * 0.25;
                n.length = juce::jmin (step, 0.25) * 0.9;
                n.velocity = vel;
                p.notes.push_back (n);
            }
        }
        std::sort (p.notes.begin(), p.notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        return p;
    }
}

const std::vector<Pattern>& all()
{
    static const std::vector<Pattern> list {
        make ("House", "Dance", 1, 124, 0, {
            { Kick,      "X---X---X---X---" },
            { Clap,      "----X-------X---" },
            { OpenHat,   "--X---X---X---X-" },
            { ClosedHat, "o-o-o-o-o-o-o-o-" },
            { Shaker,    "-o-o-o-o-o-o-o-o" } }),
        make ("Techno", "Dance", 1, 130, 0, {
            { Kick,      "X---X---X---X---" },
            { Clap,      "----x-------x---" },
            { OpenHat,   "--X---X---X---X-" },
            { ClosedHat, "xoxoxoxoxoxoxoxo" },
            { Rim,       "------x--x----x-" } }),
        make ("Disco", "Dance", 1, 118, 0, {
            { Kick,      "X---X---X---X---" },
            { Snare,     "----X-------X---" },
            { OpenHat,   "--X---X---X---X-" },
            { ClosedHat, "x-o-x-o-x-o-x-o-" },
            { Tamb,      "--x---x---x---x-" } }),
        make ("Trap", "Hip-Hop", 2, 140, 0, {
            { Kick,      "X------X--X----- | X-----X-X-------" },
            { Clap,      "--------X------- | --------X-------" },
            { ClosedHat, "x-x-x-x-x-x-x-x-x-x-x-x-xxxxxxxx | x-x-x-x-x-x-x-x-x-x-xxx-x-x-x-x-" },
            { OpenHat,   "---------------- | ------------x---" } }),
        make ("Boom Bap", "Hip-Hop", 1, 90, 0.18, {
            { Kick,      "X------x-X------" },
            { Snare,     "----X-------X---" },
            { ClosedHat, "x-x-x-x-x-x-x-x-" },
            { OpenHat,   "--------------x-" } }),
        make ("Lo-Fi", "Hip-Hop", 1, 80, 0.25, {
            { Kick,      "X-----x---X--x--" },
            { Snare,     "----X-------X---" },
            { ClosedHat, "x-o-x-o-x-o-x-o-" },
            { Rim,       "-----------o----" } }),
        make ("Dembow", "Latin", 1, 95, 0, {
            { Kick,      "X---X---X---X---" },
            { Snare,     "---X--X----X--X-" },
            { ClosedHat, "x-x-x-x-x-x-x-x-" },
            { Shaker,    "oooooooooooooooo" } }),
        make ("Bossa Nova", "Latin", 2, 130, 0, {
            { Kick,      "X--xX--xX--xX--x | X--xX--xX--xX--x" },
            { Rim,       "X--X--X---X--X-- | --X--X---X--X---" },
            { ClosedHat, "x-x-x-x-x-x-x-x- | x-x-x-x-x-x-x-x-" } }),
        make ("Afrobeat", "Latin", 1, 105, 0.1, {
            { Kick,      "X-----X-X---x---" },
            { Rim,       "---x---x-x----x-" },
            { Shaker,    "xoxoxoxoxoxoxoxo" },
            { Cowbell,   "X-x-X-x-XX-x-X-x" } }),
        make ("Rock", "Band", 2, 120, 0, {
            { Kick,      "X-------X-X----- | X-------X-X---x-" },
            { Snare,     "----X-------X--- | ----X-------X---" },
            { ClosedHat, "x-x-x-x-x-x-x-x- | x-x-x-x-x-x-x-x-" },
            { Crash,     "X--------------- | ----------------" } }),
        make ("Funk", "Band", 1, 100, 0.08, {
            { Kick,      "X-x-------X--x--" },
            { Snare,     "----X--o-o--X--o" },
            { ClosedHat, "XoxoXoxoXoxoXoxo" } }),
        make ("Breakbeat", "Band", 2, 110, 0.1, {
            { Kick,      "X-X-------X----- | X-X-------x--X--" },
            { Snare,     "----X--x-x--X--- | ----X--x-x--X-o-" },
            { ClosedHat, "x-x-x-x-x-x-x-x- | x-x-x-x-x-x-x-x-" },
            { OpenHat,   "---------------- | --------------x-" } }),
        make ("Drum & Bass", "Dance", 2, 172, 0, {
            { Kick,      "X---------X----- | X-------X-X-----" },
            { Snare,     "----X-------X--- | ----X-------X--o" },
            { ClosedHat, "x-x-x-x-x-x-x-x- | x-x-x-x-x-x-x-x-" },
            { Ride,      "--x---x---x---x- | --x---x---x---x-" } }),
        make ("Half-Time", "Dance", 2, 140, 0, {
            { Kick,      "X------x--X----- | X---------x-----" },
            { Snare,     "--------X------- | --------X-------" },
            { ClosedHat, "x-x-x-x-x-x-x-x- | x-x-x-x-xxx-x-x-" } }),
        make ("Shuffle", "Band", 1, 96, 0, {
            { Kick,      "X--X--X--X--" },
            { Snare,     "---X-----X--" },
            { Ride,      "x-xx-xx-xx-x" } }),
        make ("Tom Fill", "Fills", 1, 120, 0, {
            { HighTom,   "X-x-x-x---------" },
            { MidTom,    "--------X-x-x---" },
            { LowTom,    "------------X-x-" },
            { Kick,      "X-------X-------" } }) };
    return list;
}

} // namespace rs::drumpatterns
