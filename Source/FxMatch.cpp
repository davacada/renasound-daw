#include "FxMatch.h"
#include "SoundMatch.h"
#include "Effects.h"

namespace rs::fxmatch
{

namespace
{
    // letters and digits only, lower case: "TB_BusCompressor_v3" -> "tbbuscompressorv3"
    juce::String key (const juce::String& s)
    {
        juce::String k;
        for (auto c : s.toLowerCase()) if (juce::CharacterFunctions::isLetterOrDigit (c)) k << juce::String::charToString (c);
        return k;
    }

    // What each kind of effect is called, most specific first. Matched against the effect's name with
    // spaces, dashes and underscores removed, so "Pro Studio Reverb", "ProStudioReverb" and "pro-studio_reverb" are the same.
    struct Rule { const char* id; std::vector<const char*> words; };
    const std::vector<Rule>& rules()
    {
        static const std::vector<Rule> r {
            // pitch and voice
            { "autotune",    { "vocaltuner", "pitchcorrect", "gsnap", "autotune", "wavestune", "melodyne", "graillon", "tunerealtime", "antares", "mautotune", "pitchcorrection", "vocalign" } },
            { "deesser",     { "deesser", "deess", "sibilan" } },
            { "voiceclean",  { "noisereduc", "denois", "voiceclean", "dehum", "declick", "rx" } },
            { "vocalremove", { "vocalzap", "vocalremov", "karaoke", "centercancel" } },
            { "pitchpedal",  { "pitchshift", "shifter", "harmoni", "whammy", "pitchpedal" } },
            { "octaver",     { "octaver", "octave" } },
            // dynamics
            { "dyneq",       { "f6", "nova", "dynamiceq", "dyneq", "proq3dyn", "dynamics eq" } },
            { "multiband",   { "promb", "multiband", "mbcomp", "ott", "c4", "c6", "l3", "multipressor", "mbdynamics" } },
            { "limiter",     { "limit", "barricade", "maximiz", "l1", "l2", "proL", "loudmax", "brickwall", "clipper" } },
            { "buscomp",     { "kotelnikov", "buscomp", "buscompressor", "glue", "ssl", "masterbus", "mixbus", "drumbus" } },
            { "punch",       { "transient", "punch", "drumbuss", "transientshaper", "trans x", "smack" } },
            { "gater",       { "gater", "trancegate", "sidechain", "volumeshaper", "lfotool", "kickstart", "duck" } },
            { "noisegate",   { "prog", "noisegate", "gate", "expander" } },
            { "compressor",  { "proc2", "proc3", "compress", "comp", "dynamics", "1176", "la2a", "la3a", "cla", "fet", "opto", "vca", "leveler", "squeez" } },
            // EQ
            { "tubeeq",      { "pultec", "eqp1a", "tubeeq", "pasiveq", "passiveeq" } },
            { "guitareq",    { "graphiceq", "geq", "graphic" } },
            { "eq",          { "eq", "equaliz", "equalis", "filtereq", "channeleq", "parametric", "proq", "tonestack", "bassbooster" } },
            // space
            { "dubdelay",    { "dubdelay", "dub", "tapeecho", "spaceecho", "re201" } },
            { "analogdelay", { "analogdelay", "bbd", "bucketbrigade", "echo" } },
            { "shimmer",     { "shimmer" } },
            { "spring",      { "spring" } },
            { "reverb",      { "pror", "reverb", "verb", "hall", "plate", "room", "ambience", "space", "supermassive", "convol", "chamber" } },
            { "delay",       { "delay", "pingpong", "repeat", "echoes", "multitap" } },
            // modulation
            { "chorus",      { "chorus", "ensemble", "dimension" } },
            { "flanger",     { "flang" } },
            { "phaser",      { "phaser", "phase90", "phasing" } },
            { "rotary",      { "rotary", "leslie" } },
            { "tremolo",     { "tremolo", "autopan", "panner", "pantool" } },
            { "vibe",        { "univibe", "vibe" } },
            { "ringmod",     { "ringmod", "frequencyshift", "freqshift" } },
            { "glitch",      { "glitch", "stutter", "beatrepeat", "buffer" } },
            { "autofilter",  { "wahman", "autofilter", "wah", "filter", "envelopefollow", "sweep" } },
            // colour
            { "amp",         { "amp", "amplifikation", "guitarrig", "boogex", "cabinet", "cab", "tonex", "bias" } },
            { "bitcrusher",  { "bitcrush", "crush", "redux", "decimat", "lofi", "bit", "erosion" } },
            { "distortion",  { "fattener", "rc20", "retrocolor", "distort", "overdrive", "saturat", "drive", "fuzz", "decapitator", "tube", "tape", "vinyl", "warmth", "exciter", "roar", "pedal" } },
            { "subbass",     { "subbass", "lowender", "rbass", "maxxbass", "subharmonic" } },
            { "widener",     { "widen", "wider", "stereo", "imager", "width", "haas", "spread", "utility", "stereogain", "microshift" } },
            // tools
            { "tuner",       { "tuner" } },
            { "analyzer",    { "analy", "spectrum", "rta", "span", "meter", "scope" } },
        };
        return r;
    }

    // makers' names say nothing about what an effect does ("FabFilter" isn't a filter): left out before matching
    juce::String withoutMaker (const juce::String& name)
    {
        auto n = " " + name.toLowerCase().replaceCharacters ("-_.()/", "      ") + " ";
        for (auto* maker : { "fabfilter", "waves", "soundtoys", "izotope", "tal", "tdr", "voxengo", "acoustica", "mixcraft", "native instruments",
                             "arturia", "plugin alliance", "bx", "uad", "universal audio", "slate digital", "slate", "xfer", "toneboosters", "tb",
                             "melda", "kilohearts", "polyverse", "baby audio", "brainworx", "eventide", "softube", "klanghelm", "valhalla", "ik multimedia",
                             "cableguys", "nicky romero", "sonible", "oeksound", "airwindows", "mda", "ableton", "steinberg", "image line", "imageline",
                             "fl studio", "logic", "u he", "goodhertz", "newfangled", "minimal audio", "output", "spitfire", "tokyo dawn" })
            n = n.replace (" " + juce::String (maker) + " ", " ");
        auto rest = n.trim();
        // the maker glued to the name: "ValhallaDelay", "FabFilterProQ"
        for (auto* maker : { "fabfilter", "valhalla", "soundtoys", "izotope", "voxengo", "toneboosters", "kilohearts", "tokyodawn" })
            if (rest.startsWith (maker) && rest.length() > (int) std::strlen (maker) + 2) { rest = rest.substring ((int) std::strlen (maker)); break; }
        return rest.isNotEmpty() ? rest : name;
    }

    bool builtinExists (const juce::String& id)
    {
        for (auto& i : getBuiltinFxList()) if (i.id == id) return true;
        return false;
    }

    juce::String builtinName (const juce::String& id)
    {
        for (auto& i : getBuiltinFxList()) if (i.id == id) return i.name;
        return id;
    }
}

juce::String builtinFor (const juce::String& fullName)
{
    const auto effectName = withoutMaker (fullName);
    const auto k = key (effectName);
    if (k.isEmpty()) return {};
    for (auto& r : rules())
        for (auto* w : r.words)
        {
            const auto wk = key (w);
            // short words ("eq", "c4", "rx", "l1") must be the whole name or a separate word in it
            if (wk.length() <= 3)
            {
                const auto words = juce::StringArray::fromTokens (effectName.toLowerCase().replaceCharacters ("-_.()/", "      "), " ", {});
                bool hit = k == wk;
                for (auto& word : words) hit = hit || key (word) == wk;
                if (hit && builtinExists (r.id)) return r.id;
            }
            else if (k.contains (wk) && builtinExists (r.id))
                return r.id;
        }
    return {};
}

Choice match (const Wanted& w)
{
    Choice c;
    c.bypassed = w.bypassed;

    // 1. the same plugin, installed here
    if (w.kind.isEmpty() && key (w.name).length() >= 3)
    {
        const auto want = key (w.name);
        for (auto& d : soundmatch::installedPlugins())
            if (! d.isInstrument && (key (d.name) == want || key (d.descriptiveName) == want))
            {
                c.type = "plugin";
                c.plugin = d;
                c.state = w.pluginState;
                c.label = d.name + (w.pluginState.getSize() > 0 ? " (installed)" : " (installed, default settings)");
                return c;
            }
    }

    // 2. the RENASOUND effect that does the same job
    const auto id = w.kind.isNotEmpty() ? w.kind : builtinFor (w.name);
    if (id.isEmpty() || ! builtinExists (id)) return c;
    auto fx = createBuiltinFx (id);
    if (fx == nullptr) return c;
    for (auto& [pid, v] : w.settings)
        if (auto* p = fx->state.getParameter (pid))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    fx->getStateInformation (c.state);
    c.type = "builtin:" + id;
    c.label = builtinName (id);
    return c;
}

void addToXml (const Choice& c, juce::XmlElement& parent)
{
    if (c.type.isEmpty()) return;
    auto* e = parent.createNewChildElement ("FX");
    e->setAttribute ("type", c.type);
    e->setAttribute ("bypass", c.bypassed);
    e->setAttribute ("state", c.state.getSize() > 0 ? c.state.toBase64Encoding() : juce::String());
    if (c.type == "plugin")
        if (auto d = c.plugin.createXml()) e->addChildElement (d.release());
}

void Tally::add (const Wanted& w, const Choice& c)
{
    if (c.type.isEmpty()) { unmatched.addIfNotAlreadyThere (w.name); return; }
    for (auto& [from, to] : replaced) if (from == w.name && to == c.label) return;
    replaced.push_back ({ w.name, c.label });
}

juce::StringArray Tally::reportLines() const
{
    juce::StringArray lines;
    if (! replaced.empty())
    {
        juce::StringArray parts;
        for (auto& [from, to] : replaced) parts.add (from == to ? from : from + " -> " + to);
        lines.add ("Effects: " + parts.joinIntoString (", "));
    }
    if (! unmatched.isEmpty())
        lines.add ("Effects with no RENASOUND match (left out): " + unmatched.joinIntoString (", "));
    return lines;
}

} // namespace rs::fxmatch
