#include "SoundReplace.h"
#include "AudioFit.h"
#include <cmath>
#include <map>
#include <set>

namespace rs::soundreplace
{
namespace
{
// ---------------------------------------------------------------------------
//  What kind of sound a name (or a rhythm) points to
// ---------------------------------------------------------------------------
enum class Fam { Unknown, Kick, Snare, Clap, Hat, Cymbal, Perc, Drums, Bass, Guitar, Keys, Synth, Pad, Vocal, Fx };

const char* famName (Fam f)
{
    switch (f)
    {
        case Fam::Kick: return "kick";        case Fam::Snare: return "snare";   case Fam::Clap: return "clap";
        case Fam::Hat: return "hi-hat";       case Fam::Cymbal: return "cymbal"; case Fam::Perc: return "percussion";
        case Fam::Drums: return "drum";       case Fam::Bass: return "bass";     case Fam::Guitar: return "guitar";
        case Fam::Keys: return "keys";        case Fam::Synth: return "synth";   case Fam::Pad: return "pad";
        case Fam::Vocal: return "vocal";      case Fam::Fx: return "effect";     default: return "sound";
    }
}

struct Word { const char* w; Fam f; };
const Word familyWords[] = {
    { "kick", Fam::Kick }, { "kik", Fam::Kick }, { "bd", Fam::Kick }, { "bassdrum", Fam::Kick }, { "bombo", Fam::Kick },
    { "snare", Fam::Snare }, { "snr", Fam::Snare }, { "sd", Fam::Snare }, { "rim", Fam::Snare }, { "rimshot", Fam::Snare }, { "caja", Fam::Snare },
    { "clap", Fam::Clap }, { "clp", Fam::Clap }, { "palmas", Fam::Clap }, { "snap", Fam::Clap },
    { "hat", Fam::Hat }, { "hats", Fam::Hat }, { "hh", Fam::Hat }, { "hihat", Fam::Hat }, { "oh", Fam::Hat }, { "ch", Fam::Hat },
    { "crash", Fam::Cymbal }, { "ride", Fam::Cymbal }, { "cymbal", Fam::Cymbal }, { "plato", Fam::Cymbal }, { "splash", Fam::Cymbal },
    { "perc", Fam::Perc }, { "percussion", Fam::Perc }, { "conga", Fam::Perc }, { "congas", Fam::Perc }, { "bongo", Fam::Perc },
    { "bongos", Fam::Perc }, { "shaker", Fam::Perc }, { "tamb", Fam::Perc }, { "tambourine", Fam::Perc }, { "pandereta", Fam::Perc },
    { "cowbell", Fam::Perc }, { "guiro", Fam::Perc }, { "guira", Fam::Perc }, { "clave", Fam::Perc }, { "claves", Fam::Perc },
    { "tom", Fam::Perc }, { "toms", Fam::Perc }, { "tumba", Fam::Perc }, { "timbal", Fam::Perc }, { "timbales", Fam::Perc },
    { "maracas", Fam::Perc }, { "tabla", Fam::Perc }, { "djembe", Fam::Perc }, { "cajon", Fam::Perc },
    { "drum", Fam::Drums }, { "drums", Fam::Drums }, { "beat", Fam::Drums }, { "break", Fam::Drums }, { "breakbeat", Fam::Drums },
    { "groove", Fam::Drums }, { "top", Fam::Drums }, { "kit", Fam::Drums }, { "bateria", Fam::Drums }, { "tumbao", Fam::Perc },
    { "bass", Fam::Bass }, { "sub", Fam::Bass }, { "808", Fam::Bass }, { "bajo", Fam::Bass }, { "reese", Fam::Bass },
    { "guitar", Fam::Guitar }, { "gtr", Fam::Guitar }, { "guitarra", Fam::Guitar }, { "acoustic", Fam::Guitar }, { "strum", Fam::Guitar },
    { "piano", Fam::Keys }, { "keys", Fam::Keys }, { "rhodes", Fam::Keys }, { "organ", Fam::Keys }, { "epiano", Fam::Keys },
    { "wurli", Fam::Keys }, { "marimba", Fam::Keys }, { "bells", Fam::Keys }, { "bell", Fam::Keys },
    { "synth", Fam::Synth }, { "lead", Fam::Synth }, { "pluck", Fam::Synth }, { "arp", Fam::Synth }, { "stab", Fam::Synth }, { "chord", Fam::Synth }, { "chords", Fam::Synth },
    { "pad", Fam::Pad }, { "pads", Fam::Pad }, { "strings", Fam::Pad }, { "string", Fam::Pad }, { "choir", Fam::Pad },
    { "atmos", Fam::Pad }, { "atmosphere", Fam::Pad }, { "ambient", Fam::Pad }, { "texture", Fam::Pad }, { "drone", Fam::Pad },
    { "vocal", Fam::Vocal }, { "vocals", Fam::Vocal }, { "vox", Fam::Vocal }, { "voice", Fam::Vocal }, { "voz", Fam::Vocal },
    { "acapella", Fam::Vocal }, { "chant", Fam::Vocal }, { "adlib", Fam::Vocal }, { "choral", Fam::Vocal }, { "sing", Fam::Vocal },
    { "fx", Fam::Fx }, { "sfx", Fam::Fx }, { "riser", Fam::Fx }, { "sweep", Fam::Fx }, { "impact", Fam::Fx }, { "whoosh", Fam::Fx },
    { "uplifter", Fam::Fx }, { "downlifter", Fam::Fx }, { "noise", Fam::Fx }, { "reverse", Fam::Fx }, { "boom", Fam::Fx },
};

juce::String plain (juce::String s)
{
    s = s.toLowerCase();
    const char* from[] = { "á","à","â","ä","é","è","ê","ë","í","ì","î","ï","ó","ò","ô","ö","ú","ù","û","ü","ñ","ç","č","š","ž" };
    const char* to[]   = { "a","a","a","a","e","e","e","e","i","i","i","i","o","o","o","o","u","u","u","u","n","c","c","s","z" };
    for (size_t i = 0; i < std::size (from); ++i) s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
    return s;
}

// "KickDrum_09-Hard.wav" -> kick, drum, 09, hard
juce::StringArray wordsOf (const juce::String& name)
{
    juce::String spaced;
    const auto ext = name.fromLastOccurrenceOf (".", false, false);
    const auto n = name.containsChar ('.') && ext.length() <= 5 && ext.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
                   ? name.upToLastOccurrenceOf (".", false, false) : name;
    juce::juce_wchar prev = 0;
    for (auto c : n)
    {
        if (juce::CharacterFunctions::isUpperCase (c) && juce::CharacterFunctions::isLowerCase (prev)) spaced << ' ';
        if (juce::CharacterFunctions::isDigit (c) != juce::CharacterFunctions::isDigit (prev) && prev != 0
            && juce::CharacterFunctions::isLetterOrDigit (prev) && juce::CharacterFunctions::isLetterOrDigit (c)) spaced << ' ';
        spaced << (juce::CharacterFunctions::isLetterOrDigit (c) ? c : (juce::juce_wchar) ' ');
        prev = c;
    }
    juce::StringArray w;
    w.addTokens (plain (spaced), " ", "");
    w.removeEmptyStrings();
    // "hi hat" -> "hihat", "bass drum" -> "bassdrum"
    for (int i = 0; i + 1 < w.size(); ++i)
        if ((w[i] == "hi" && w[i + 1] == "hat") || (w[i] == "bass" && w[i + 1] == "drum")) { w.set (i, w[i] + w[i + 1]); w.remove (i + 1); }
    return w;
}

Fam famFromWords (const juce::StringArray& w, int& strength)
{
    strength = 0;
    std::map<Fam, int> votes;
    for (auto& x : w)
        for (auto& fw : familyWords)
            if (x == fw.w) votes[fw.f] += 2;
    // "bass drum" is a kick, "808 kick" is a kick
    if (votes.count (Fam::Kick) && votes.count (Fam::Bass)) votes.erase (Fam::Bass);
    // "drum loop" + a specific drum: the specific one wins only without "loop"
    Fam best = Fam::Unknown;
    for (auto& [f, v] : votes)
        if (v > strength || (v == strength && f != Fam::Drums)) { best = f; strength = v; }
    return best;
}

bool related (Fam a, Fam b)
{
    auto pair = [&] (Fam x, Fam y) { return (a == x && b == y) || (a == y && b == x); };
    return pair (Fam::Snare, Fam::Clap) || pair (Fam::Hat, Fam::Cymbal) || pair (Fam::Hat, Fam::Perc)
        || pair (Fam::Perc, Fam::Drums) || pair (Fam::Kick, Fam::Bass) || pair (Fam::Keys, Fam::Synth)
        || pair (Fam::Synth, Fam::Pad) || pair (Fam::Kick, Fam::Drums) || pair (Fam::Snare, Fam::Drums);
}

bool meaningful (const juce::String& w)
{
    static const std::set<juce::String> skip { "wav", "aif", "aiff", "mp3", "flac", "ogg", "loop", "loops", "bpm", "the", "a", "and", "of",
                                               "sample", "samples", "one", "shot", "oneshot", "audio", "track", "clip", "copy", "final",
                                               "mix", "dry", "wet", "new", "take", "rec", "recording", "maj", "min", "major", "minor", "x" };
    return w.length() >= 2 && ! w.containsOnly ("0123456789") && skip.count (w) == 0;
}

// ---------------------------------------------------------------------------
//  The missing sound, as best we can tell
// ---------------------------------------------------------------------------
struct Profile
{
    Fam fam = Fam::Unknown;
    int famStrength = 0;
    bool famFromRhythm = false;
    enum class Kind { Hit, Loop, Long } kind = Kind::Hit;
    double bpm = 0;            // its own tempo (0 = unknown)
    bool bpmKnown = false;     // from the name or Live's warp markers (not assumed)
    int key = -1; bool minor = false;
    double beats = 0;          // typical length of one use, in song beats
    juce::String rhythm;       // "on beats 1 and 3"
    juce::StringArray words;
    juce::String what;
};

Profile profileOf (const MissingSound& m, double songBpm, int bpb)
{
    Profile p;
    juce::String names = m.fileName;
    for (auto& u : m.uses) { names << " " << u.clipName; }
    p.words = wordsOf (m.fileName);
    juce::StringArray more;
    for (auto& u : m.uses) { more.addArray (wordsOf (u.clipName)); more.addArray (wordsOf (u.trackName)); }
    int s1 = 0, s2 = 0;
    p.fam = famFromWords (p.words, s1);
    if (p.fam == Fam::Unknown) { p.fam = famFromWords (more, s2); s1 = s2 > 0 ? 1 : 0; }   // track / clip names count, a bit less
    p.famStrength = s1;
    for (auto& w : more) if (meaningful (w)) p.words.addIfNotAlreadyThere (w);

    // tempo and key: the file name says, or Live's warp markers do
    p.bpm = audiofit::bpmFromName (m.fileName);
    p.bpmKnown = p.bpm > 0;
    if (! p.bpmKnown)
        for (auto& u : m.uses)
            if (u.sourceSecPerBeat > 0.05) { p.bpm = 60.0 / u.sourceSecPerBeat; p.bpmKnown = true; break; }
    p.key = audiofit::keyFromName (m.fileName, p.minor);

    // how it's used
    std::vector<MissingUse> uses = m.uses;
    std::sort (uses.begin(), uses.end(), [] (auto& a, auto& b) { return a.startBeat < b.startBeat; });
    std::vector<double> lens;
    for (auto& u : uses) lens.push_back (u.lengthSec);
    std::sort (lens.begin(), lens.end());
    const double medSec = lens.empty() ? 0 : lens[lens.size() / 2];
    p.beats = medSec * songBpm / 60.0;

    bool backToBack = false;
    for (size_t i = 0; i + 1 < uses.size(); ++i)
        if (std::abs (uses[i].startBeat + uses[i].lengthSec * songBpm / 60.0 - uses[i + 1].startBeat) < 0.06) backToBack = true;
    const bool nameSaysLoop = names.containsIgnoreCase ("loop") || audiofit::bpmFromName (m.fileName) > 0;
    const bool wholeBars = std::abs (p.beats / bpb - std::round (p.beats / bpb)) < 0.08 && p.beats >= bpb - 0.1;

    if (medSec < 1.5 && p.beats <= 2.0 && ! nameSaysLoop) p.kind = Profile::Kind::Hit;
    else if (nameSaysLoop || backToBack || (wholeBars && p.beats <= 4 * bpb && p.fam != Fam::Vocal) || (p.fam == Fam::Drums && p.beats <= 8 * bpb))
        p.kind = Profile::Kind::Loop;
    else p.kind = Profile::Kind::Long;
    if (p.kind == Profile::Kind::Loop && p.bpm <= 0) p.bpm = songBpm;   // loops in a song usually play at its tempo

    // a hit's rhythm: where in the bar it falls
    if (p.kind == Profile::Kind::Hit && ! uses.empty())
    {
        int on13 = 0, on24 = 0, offbeat = 0, sixteenth = 0;
        for (auto& u : uses)
        {
            const double pos = std::fmod (u.startBeat, (double) bpb);
            const double frac = pos - std::floor (pos);
            const int beat = (int) std::floor (pos + 1.0e-6);
            if (frac < 0.06 || frac > 0.94) { (beat % 2 == 0 ? on13 : on24)++; }
            else if (std::abs (frac - 0.5) < 0.06) ++offbeat;
            else ++sixteenth;
        }
        const double n = (double) uses.size();
        const double span = juce::jmax ((double) bpb, uses.back().startBeat - uses.front().startBeat + 1.0);
        const double perBar = n / (span / bpb);
        if (on13 / n >= 0.6)                              p.rhythm = "on beats 1 and 3";
        else if (on24 / n >= 0.6)                         p.rhythm = "on beats 2 and 4";
        else if ((offbeat + sixteenth) / n >= 0.5 || perBar >= 6) p.rhythm = perBar >= 6 ? "many times a bar" : "on the off-beats";
        else if ((on13 + on24) / n >= 0.7)                p.rhythm = "on the beat";
        if (p.fam == Fam::Unknown || p.famStrength < 2)
        {
            const Fam byRhythm = on13 / n >= 0.6 ? Fam::Kick : on24 / n >= 0.6 ? Fam::Snare
                               : ((offbeat + sixteenth) / n >= 0.5 || perBar >= 6) ? Fam::Hat : Fam::Unknown;
            if (byRhythm != Fam::Unknown && (p.fam == Fam::Unknown || p.fam == Fam::Drums || p.fam == Fam::Perc))
            {
                p.fam = byRhythm; p.famFromRhythm = true; p.famStrength = 1;
            }
        }
    }

    // in words
    auto bpmText = [] (double b) { return juce::String (b, std::abs (b - std::round (b)) < 0.05 ? 0 : 1) + " BPM"; };
    const juce::String fam = famName (p.fam);
    if (p.kind == Profile::Kind::Hit)
        p.what = juce::String (p.fam == Fam::Unknown ? "a short sound" : "a " + fam + (p.fam == Fam::Fx ? "" : " hit"))
               + (p.rhythm.isNotEmpty() ? " " + p.rhythm : juce::String())
               + (p.famFromRhythm ? " (the rhythm says " + fam + ")" : juce::String());
    else if (p.kind == Profile::Kind::Loop)
    {
        const double bars = p.beats / bpb;
        const auto len = bars >= 0.95 ? juce::String (juce::roundToInt (bars)) + "-bar" : juce::String (juce::roundToInt (p.beats)) + "-beat";
        p.what = "a " + len + " " + (p.fam == Fam::Unknown ? juce::String() : fam + " ") + "loop"
               + (p.bpmKnown ? " at " + bpmText (p.bpm) : juce::String());
    }
    else
        p.what = juce::String ("a longer ") + (p.fam == Fam::Unknown ? "recording" : fam + " part") + " (" + juce::String (juce::roundToInt (p.beats / bpb)) + " bars)";
    if (p.key >= 0) p.what << ", " << audiofit::keyName (p.key, p.minor);
    return p;
}

// ---------------------------------------------------------------------------
//  The Library, indexed by name
// ---------------------------------------------------------------------------
struct Entry
{
    juce::File file;
    juce::String lowerName, lowerStem;
    juce::StringArray words;
    Fam fam = Fam::Unknown; int famStrength = 0;
    double bpm = 0; int key = -1; bool minor = false;
    bool nameLoop = false;
    double seconds = -1;   // read on demand
};

std::vector<Entry> indexLibrary (const juce::Array<juce::File>& folders, const std::function<bool()>& stop)
{
    std::vector<Entry> out;
    std::set<juce::String> seen;
    const juce::String exts ("*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf");
    for (auto& dir : folders)
    {
        if (! dir.isDirectory()) continue;
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, exts, juce::File::findFiles))
        {
            if (stop && stop()) return out;
            if (out.size() > 60000) return out;
            const auto f = e.getFile();
            if (f.isHidden() || ! seen.insert (f.getFullPathName()).second) continue;
            Entry en;
            en.file = f;
            en.lowerName = f.getFileName().toLowerCase();
            en.lowerStem = f.getFileNameWithoutExtension().toLowerCase();
            juce::String context = f.getFileNameWithoutExtension() + " " + f.getParentDirectory().getFileName();
            en.words = wordsOf (f.getFileName());
            int s = 0;
            en.fam = famFromWords (en.words, s);
            if (en.fam == Fam::Unknown)
            {
                // the folder it's in ("Kicks", "Bass Loops")
                auto fw = wordsOf (f.getParentDirectory().getFileName());
                for (auto& w : fw) { if (w.endsWith ("s") && w.length() > 3) w = w.dropLastCharacters (1); }
                en.fam = famFromWords (fw, s);
                s = s > 0 ? 1 : 0;
                for (auto& w : fw) if (meaningful (w)) en.words.addIfNotAlreadyThere (w);
            }
            en.famStrength = s;
            en.bpm = audiofit::bpmFromName (f.getFileName());
            en.key = audiofit::keyFromName (f.getFileName(), en.minor);
            en.nameLoop = context.containsIgnoreCase ("loop") || en.bpm > 0;
            out.push_back (std::move (en));
        }
    }
    return out;
}

double secondsOf (Entry& e, juce::AudioFormatManager& fm)
{
    if (e.seconds >= 0) return e.seconds;
    e.seconds = 0;
    if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (e.file)); r != nullptr && r->sampleRate > 0)
        e.seconds = (double) r->lengthInSamples / r->sampleRate;
    return e.seconds;
}

double tempoCloseness (double a, double b)   // 1 = same (or half / double), 0 = far
{
    if (a <= 0 || b <= 0) return 0.5;
    double d = std::abs (std::log2 (a / b));
    d = juce::jmin (d, std::abs (d - 1.0));
    return juce::jlimit (0.0, 1.0, 1.0 - d / 0.3);
}

double nameScore (const Profile& p, const Entry& e, juce::String& why)
{
    double s = 0;
    if (p.fam != Fam::Unknown && e.fam != Fam::Unknown)
    {
        if (p.fam == e.fam)          { s += 3.0 + 0.5 * juce::jmin (p.famStrength, e.famStrength); why = juce::String ("a ") + famName (e.fam); }
        else if (related (p.fam, e.fam)) { s += 1.2; why = juce::String ("a ") + famName (e.fam) + " (close to a " + famName (p.fam) + ")"; }
        else                         s -= 3.0;
    }
    int common = 0;
    for (auto& w : p.words) if (meaningful (w) && e.words.contains (w)) ++common;
    s += 1.2 * juce::jmin (3, common);
    if (p.kind == Profile::Kind::Loop) s += e.nameLoop ? 1.0 : -0.3;
    if (p.kind == Profile::Kind::Hit && e.nameLoop) s -= 2.0;
    if (p.bpmKnown && e.bpm > 0) s += 1.5 * tempoCloseness (p.bpm, e.bpm) - 0.5;
    if (p.key >= 0 && e.key >= 0) s += (e.key == p.key && e.minor == p.minor) ? 0.8 : -0.2;
    return s;
}

// ---------------------------------------------------------------------------
//  Writing the clips
// ---------------------------------------------------------------------------
juce::XmlElement* findTrack (juce::XmlElement& project, int id)
{
    for (auto* te : project.getChildWithTagNameIterator ("TRACK"))
        if (te->getIntAttribute ("id") == id) return te;
    return nullptr;
}

int maxId (const juce::XmlElement& project)
{
    int m = 0;
    for (auto* te : project.getChildWithTagNameIterator ("TRACK"))
    {
        m = juce::jmax (m, te->getIntAttribute ("id"));
        for (auto* ce : te->getChildWithTagNameIterator ("CLIP")) m = juce::jmax (m, ce->getIntAttribute ("id"));
    }
    return m;
}
} // namespace

juce::String describe (const MissingSound& m, double bpm, int beatsPerBar)
{
    return profileOf (m, bpm, beatsPerBar).what;
}

std::vector<Replacement> findAndPlace (DawImport& imp, const juce::Array<juce::File>& libraryFolders,
                                       std::function<void (double, const juce::String&)> progress,
                                       std::function<bool()> shouldStop)
{
    std::vector<Replacement> report;
    if (imp.project == nullptr || imp.missingSounds.empty()) return report;
    auto say = [&] (double v, const juce::String& t) { if (progress) progress (v, t); };
    auto stop = [&] { return shouldStop && shouldStop(); };

    const double bpm = imp.project->getDoubleAttribute ("bpm", imp.bpm);
    const int bpb = imp.project->getIntAttribute ("beatsPerBar", 4);

    say (0.02, "Looking through your Library...");
    auto lib = indexLibrary (libraryFolders, stop);
    std::map<juce::String, std::vector<size_t>> byName, byStem;
    for (size_t i = 0; i < lib.size(); ++i) { byName[lib[i].lowerName].push_back (i); byStem[lib[i].lowerStem].push_back (i); }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    AudioCache cache;
    std::map<juce::String, int> timesUsed;
    std::map<juce::String, juce::File> fittedFiles;   // candidate path + bpm -> stretched copy
    int nextId = maxId (*imp.project) + 1;
    int placedTotal = 0;
    juce::StringArray stillMissing;

    for (size_t mi = 0; mi < imp.missingSounds.size() && ! stop(); ++mi)
    {
        const auto& m = imp.missingSounds[mi];
        say (0.1 + 0.85 * (double) mi / (double) imp.missingSounds.size(), "Finding a stand-in for " + m.fileName + "...");
        Replacement rep;
        rep.missing = m.fileName;
        const auto p = profileOf (m, bpm, bpb);
        rep.what = p.what;

        // 1. the very same file somewhere in the Library
        int chosen = -1;
        const auto lname = m.fileName.toLowerCase();
        const auto lstem = juce::File::createFileWithoutCheckingPath ("/" + m.fileName).getFileNameWithoutExtension().toLowerCase();
        if (auto it = byName.find (lname); it != byName.end()) chosen = (int) it->second.front();
        else if (auto it2 = byStem.find (lstem); it2 != byStem.end() && lstem.length() >= 3) chosen = (int) it2->second.front();
        if (chosen >= 0) { rep.exact = true; rep.because = "the same file, found in " + lib[(size_t) chosen].file.getParentDirectory().getFileName(); }

        // 2. the most similar sound
        double best = -1.0e9;
        double chosenBpm = 0;
        if (chosen < 0 && ! lib.empty())
        {
            std::vector<std::pair<double, size_t>> ranked;
            ranked.reserve (lib.size());
            for (size_t i = 0; i < lib.size(); ++i)
            {
                juce::String why;
                double s = nameScore (p, lib[i], why);
                s -= 0.7 * timesUsed[lib[i].file.getFullPathName()];
                ranked.push_back ({ s, i });
            }
            const size_t keep = juce::jmin ((size_t) 40, ranked.size());
            std::partial_sort (ranked.begin(), ranked.begin() + (long) keep, ranked.end(), [] (auto& a, auto& b) { return a.first > b.first; });
            ranked.resize (keep);

            // how long each is: a hit for a hit, a loop that's a whole number of bars for a loop
            for (auto& [s, i] : ranked)
            {
                const double sec = secondsOf (lib[i], fm);
                if (sec <= 0.01) { s -= 100; continue; }
                if (p.kind == Profile::Kind::Hit)  s += sec <= 3.0 ? 1.0 : sec > 8.0 ? -2.5 : -0.5;
                if (p.kind == Profile::Kind::Loop)
                {
                    const double eb = lib[i].bpm > 0 ? lib[i].bpm : (p.bpm > 0 ? p.bpm : bpm);
                    const double beats = sec * eb / 60.0;
                    const double bars = beats / bpb;
                    s += (bars >= 0.9 && std::abs (bars - std::round (bars)) < 0.1) ? 1.0 : -0.5;
                    if (sec < 1.0) s -= 2.5;
                }
                if (p.kind == Profile::Kind::Long) s += sec >= p.beats * 60.0 / bpm * 0.6 ? 1.0 : -0.5;
            }
            std::sort (ranked.begin(), ranked.end(), [] (auto& a, auto& b) { return a.first > b.first; });

            // loops: listen to the best few for their tempo (and whether they really loop)
            if (p.kind == Profile::Kind::Loop)
            {
                const size_t listen = juce::jmin ((size_t) 6, ranked.size());
                for (size_t k = 0; k < listen && ! stop(); ++k)
                {
                    auto& e = lib[ranked[k].second];
                    if (e.bpm > 0) continue;
                    if (auto data = cache.load (e.file))
                    {
                        const auto a = audiofit::analyse (*data, e.file.getFileName(), bpb);
                        if (a.bpm > 0 && a.tempoConfidence >= 0.3f) e.bpm = a.bpm;
                        ranked[k].first += (a.isLoop ? 1.0 : -0.5) + (p.bpmKnown ? 1.2 * tempoCloseness (p.bpm, e.bpm) : 0.0);
                    }
                }
                std::sort (ranked.begin(), ranked.end(), [] (auto& a, auto& b) { return a.first > b.first; });
            }

            // a sound we know the kind of only gets a stand-in of that kind (or one its name shares words with)
            auto acceptable = [&] (const Entry& e)
            {
                if (p.fam == Fam::Unknown || p.famStrength < 1) return true;
                if (e.fam == p.fam || related (e.fam, p.fam)) return true;
                int common = 0;
                for (auto& w : p.words) if (meaningful (w) && e.words.contains (w)) ++common;
                return common >= 2;
            };
            while (! ranked.empty() && ! acceptable (lib[ranked.front().second])) ranked.erase (ranked.begin());
            if (! ranked.empty() && ranked.front().first >= 2.0)
            {
                chosen = (int) ranked.front().second;
                best = ranked.front().first;
                juce::String why;
                nameScore (p, lib[(size_t) chosen], why);
                const auto& e = lib[(size_t) chosen];
                juce::StringArray parts;
                if (why.isNotEmpty()) parts.add (why);
                if (p.kind == Profile::Kind::Loop) parts.add ("a loop" + (e.bpm > 0 ? " at " + juce::String (juce::roundToInt (e.bpm)) + " BPM" : juce::String()));
                if (p.kind == Profile::Kind::Hit && p.rhythm.isNotEmpty()) parts.add ("placed " + p.rhythm + " like the original");
                if (e.key >= 0 && e.key == p.key) parts.add ("same key");
                rep.because = parts.joinIntoString (", ");
            }
        }
        juce::ignoreUnused (best);

        if (chosen < 0)
        {
            stillMissing.add (m.fileName);
            report.push_back (rep);
            continue;
        }
        auto& e = lib[(size_t) chosen];
        rep.with = e.file;
        timesUsed[e.file.getFullPathName()]++;
        chosenBpm = e.bpm;

        // loops play at the song's tempo: a stretched copy when the stand-in's tempo differs
        juce::File playFile = e.file;
        double playSec = secondsOf (e, fm);
        if (! rep.exact && p.kind == Profile::Kind::Loop && chosenBpm > 0 && std::abs (chosenBpm / bpm - 1.0) > 0.01)
        {
            const auto keyStr = e.file.getFullPathName() + "@" + juce::String (bpm, 2);
            if (fittedFiles.count (keyStr)) playFile = fittedFiles[keyStr];
            else if (auto data = cache.load (e.file))
            {
                audiofit::Fit fit;
                fit.tempo = true;
                fit.sourceBpm = chosenBpm;
                fit.stretch = chosenBpm / bpm;
                juce::String err;
                const auto out = audiofit::renderToFile (*data, fit, e.file.getFileNameWithoutExtension(), err);
                if (out.existsAsFile()) { playFile = out; fittedFiles[keyStr] = out; }
            }
            if (playFile != e.file)
                if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (playFile)); r != nullptr && r->sampleRate > 0)
                    playSec = (double) r->lengthInSamples / r->sampleRate;
        }
        if (playSec <= 0.01) { stillMissing.add (m.fileName); rep.with = juce::File(); report.push_back (rep); continue; }

        const auto clipName = rep.exact ? juce::String() : juce::String::fromUTF8 ("\xe2\x89\x88 ") + e.file.getFileNameWithoutExtension();
        auto addClip = [&] (juce::XmlElement& te, const MissingUse& u, double start, double offset, double length)
        {
            if (length < 0.005) return;
            auto* ce = te.createNewChildElement ("CLIP");
            ce->setAttribute ("id", nextId++);
            ce->setAttribute ("name", rep.exact ? (u.clipName.isNotEmpty() ? u.clipName : e.file.getFileNameWithoutExtension()) : clipName);
            ce->setAttribute ("start", start);
            ce->setAttribute ("file", playFile.getFullPathName());
            ce->setAttribute ("offset", offset);
            ce->setAttribute ("length", length);
            ++rep.clipsPlaced;
        };

        for (auto& u : m.uses)
        {
            auto* te = findTrack (*imp.project, u.trackId);
            if (te == nullptr) continue;
            if (rep.exact || p.kind == Profile::Kind::Long)
            {
                const double off = juce::jlimit (0.0, juce::jmax (0.0, playSec - 0.01), u.offsetSec);
                addClip (*te, u, u.startBeat, off, juce::jmin (u.lengthSec, playSec - off));
            }
            else if (p.kind == Profile::Kind::Hit)
                addClip (*te, u, u.startBeat, 0.0, juce::jmin (u.lengthSec, playSec));
            else
            {
                // a loop: start at the same place in its cycle as the original did, then repeat to fill the clip
                const double spb = 60.0 / bpm;
                const double srcSpb = u.sourceSecPerBeat > 0.05 ? u.sourceSecPerBeat : (p.bpm > 0 ? 60.0 / p.bpm : spb);
                const double loopBeats = playSec / spb;
                double offBeats = std::fmod (u.offsetSec / srcSpb, juce::jmax (0.25, loopBeats));
                double pos = u.startBeat, left = u.lengthSec;
                int guard = 0;
                while (left > 0.005 && guard++ < 512)
                {
                    const double off = offBeats * spb;
                    const double len = juce::jmin (left, playSec - off);
                    if (len <= 0.005) { offBeats = 0; continue; }
                    addClip (*te, u, pos, off, len);
                    pos += len / spb;
                    left -= len;
                    offBeats = 0;
                }
            }
        }
        placedTotal += rep.clipsPlaced;
        report.push_back (rep);
    }

    // the summary that follows the import
    if (placedTotal > 0)
        imp.summary = imp.summary.replace (juce::String (imp.numAudioClips) + " audio clips", juce::String (imp.numAudioClips + placedTotal) + " audio clips");
    imp.numAudioClips += placedTotal;
    imp.missingFiles = stillMissing;
    int exact = 0, similar = 0;
    for (auto& r : report) { if (r.with == juce::File()) continue; (r.exact ? exact : similar)++; }
    if (exact + similar > 0)
    {
        juce::String t;
        t << "Missing sounds: ";
        if (exact > 0)   t << exact << " found in your Library";
        if (similar > 0) t << (exact > 0 ? ", " : "") << similar << " replaced with the closest sound in your Library (clips marked " << juce::String::fromUTF8 ("\xe2\x89\x88") << ")";
        t << ":";
        for (auto& r : report)
        {
            if (r.with == juce::File()) continue;
            t << "\n  " << r.missing << "  (" << r.what << ")  ->  " << r.with.getFileName();
            if (! r.exact && r.because.isNotEmpty()) t << "  [" << r.because << "]";
        }
        imp.notes.add (t);
    }
    say (1.0, "Done");
    return report;
}

} // namespace rs::soundreplace
