#include "SugarIntent.h"

namespace rs::sugar
{

const char* priorityId (Priority p)
{
    switch (p)
    {
        case Priority::Foreground:  return "foreground";
        case Priority::Supporting:  return "supporting";
        case Priority::Foundation:  return "foundation";
        case Priority::Atmospheric: return "atmospheric";
        default:                    return "unknown";
    }
}

const char* priorityName (Priority p)
{
    switch (p)
    {
        case Priority::Foreground:  return "foreground";
        case Priority::Supporting:  return "supporting";
        case Priority::Foundation:  return "rhythmic foundation";
        case Priority::Atmospheric: return "atmosphere";
        default:                    return "not sure";
    }
}

Priority priorityFromId (const juce::String& s)
{
    for (auto p : { Priority::Foreground, Priority::Supporting, Priority::Foundation, Priority::Atmospheric })
        if (s == priorityId (p)) return p;
    return Priority::Unknown;
}

bool IntentTarget::matches (Role r, const juce::String& trackName) const
{
    if (everything) return true;
    if (name.isNotEmpty() && trackName.toLowerCase().trim() == name) return true;
    return std::find (roles.begin(), roles.end(), r) != roles.end();
}

// =============================================================================
namespace
{
    juce::String U (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    struct Group { std::vector<Role> roles; std::vector<const char*> words; const char* label; bool plural; };

    const std::vector<Group>& groups()
    {
        // most specific first: "lead vocal" before "vocal", "bass drum" before "bass"
        static const std::vector<Group> g {
            { { Role::Kick }, { "bass drum", "kick", "bombo" }, "the kick", false },
            { { Role::LeadVocal }, { "lead vocal", "lead vox", "main vocal", "voz principal", "la voz" }, "the lead vocal", false },
            { { Role::BackingVocal }, { "backing", "bgv", "harmonies", "harmony vocal", "coro", "choir", "doubles", "ad-libs", "adlibs" }, "the backing vocals", true },
            { { Role::LeadVocal, Role::BackingVocal }, { "vocal", "vox", "voice", "voz", "voces", "singer", "rap" }, "the vocals", true },
            { { Role::Snare }, { "snare", "clap", "caja", "redoblante" }, "the snare", false },
            { { Role::Kick, Role::Bass }, { "low end", "low-end", "graves" }, "the low end", false },
            { { Role::Bass }, { "bass", "808", "bajo", "sub" }, "the bass", false },
            { { Role::HiHat }, { "hi-hat", "hihat", "hats", "hat", "shaker", "cymbal", "platillo" }, "the hats", true },
            { { Role::Percussion }, { "percussion", "perc", "conga", "bongo", "timbal", "guiro", "güiro", "guira", "güira", "percusi" }, "the percussion", false },
            { { Role::Kick, Role::Snare, Role::Drums, Role::Percussion, Role::HiHat }, { "drums", "drum", "beat", "bateria", "batería" }, "the drums", true },
            { { Role::Harmonic }, { "guitar", "guitarra", "keys", "piano", "chords", "chord", "pads", "pad", "synth", "ukulele", "ukelele", "strings", "acordeon", "acordeón", "organ" }, "the chords / keys", true },
            { { Role::Lead }, { "horns", "horn", "trumpet", "trompeta", "sax", "brass", "lead instrument", "melody", "melodía", "melodia" }, "the lead instrument", false },
            { { Role::Fx }, { "fx", "risers", "sweeps", "throws" }, "the effects parts", true } };
        return g;
    }

    const std::vector<const char*> everythingWords { "everything", "anything", "the mix", "all of it", "todo", "nothing" };

    bool hasWord (const juce::String& s, const juce::String& w)
    {
        // whole word or the start of one ("punchy" has "punch"); phrases as they are
        for (int i = s.indexOf (w); i >= 0; i = s.indexOf (i + 1, w))
            if (i == 0 || ! juce::CharacterFunctions::isLetterOrDigit (s[i - 1])) return true;
        return false;
    }
    bool wholeWord (const juce::String& s, const juce::String& w)
    {
        for (int i = s.indexOf (w); i >= 0; i = s.indexOf (i + 1, w))
            if ((i == 0 || ! juce::CharacterFunctions::isLetterOrDigit (s[i - 1])) && (i + w.length() >= s.length() || ! juce::CharacterFunctions::isLetterOrDigit (s[i + w.length()])))
                return true;
        return false;
    }
    bool any (const juce::String& s, std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (hasWord (s, U (w))) return true;
        return false;
    }

    // ---- the vocabulary ----
    const std::initializer_list<const char*> negation { "don't", "dont", "do not", "never", "without", "avoid", "no ", "not ", "sin ", "nunca", "evita", "evitar", "ni " };
    const std::initializer_list<const char*> keepVerbs { "keep", "protect", "preserve", "maintain", "hold", "retain", "respect", "mantén", "manten", "mantener", "mantenga", "conserva", "conservar", "cuida", "respeta" };
    const std::initializer_list<const char*> excludeWords { "alone", "don't touch", "dont touch", "do not touch", "untouched", "no toques", "no tocar", "as it is", "as is", "como está", "como esta", "ignore", "skip", "exclude", "leave out" };
    const std::initializer_list<const char*> levelWords { "level", "volume", "loudness", "fader", "as loud", "same level", "nivel", "volumen" };
    const std::initializer_list<const char*> characterWords { "character", "sound", "tone", "natural", "raw", "organic", "vibe", "colour", "color", "timbre", "as recorded", "sonido", "carácter", "caracter", "tono", "crudo", "esencia" };
    const std::initializer_list<const char*> effectsWords { "effects", "fx", "processing", "plugins", "efectos" };
    const std::initializer_list<const char*> eqWords { "eq", "equaliz", "equalis", "ecualiz" };
    const std::initializer_list<const char*> cutWords { "cut", "cuts", "thin", "scoop", "filter", "recort" };
    const std::initializer_list<const char*> dynWords { "compress", "compression", "squash", "limit", "compresi", "comprim" };
    const std::initializer_list<const char*> spaceWords { "reverb", "delay", "echo", "room", "wet", "reverberaci", "eco" };
    const std::initializer_list<const char*> presenceWords { "present", "presence", "forward", "upfront", "up front", "in front", "clear", "clarity", "cut through", "defined", "definition",
                                                             "intelligible", "audible", "heard", "stand out", "shine", "melodic", "articulat", "distinct", "presente", "claro", "clara", "se escuche", "adelante", "al frente", "definido" };
    const std::initializer_list<const char*> punchWords { "punch", "snappy", "snap", "hit hard", "hits hard", "attack", "pegada", "golpe", "contundente" };
    const std::initializer_list<const char*> weightWords { "weight", "heavy", "fat", "body", "full", "warm", "thick", "deep", "powerful", "peso", "gordo", "cuerpo", "cálido", "calido", "potente" };
    const std::initializer_list<const char*> tightWords { "tight", "controlled", "even", "consistent", "steady", "compacto", "controlado", "parejo" };
    const std::initializer_list<const char*> conflictWords { "separate", "separation", "fight", "fighting", "clash", "compete", "competing", "masking", "masks", "mask ", "distinguish", "tell apart",
                                                             "apart", "on top of each other", "room for", "space for", "make room", "separa", "pelean", "pelea", "chocan", "distinguir" };
    const std::initializer_list<const char*> foregroundWords { "the star", "star of", "focus", "centre of attention", "center of attention", "protagonist", "the main", "main thing", "lead the song", "protagonista", "lo principal" };
    const std::initializer_list<const char*> atmosphereWords { "background", "in the back", "ambient", "atmosph", "bed", "subtle", "de fondo", "al fondo", "ambiente" };
    const std::initializer_list<const char*> supportWords { "supporting", "support", "accompan", "acompañ", "acompan" };
    const std::initializer_list<const char*> foundationWords { "foundation", "backbone", "drive the groove", "drives the groove", "holds the groove", "anchor", "la base", "the base" };
    const std::initializer_list<const char*> upWords { "up", "louder", "forward", "more", "boost", "lift", "raise", "higher", "bigger", "loud", "más", "mas", "arriba", "sube", "subir" };
    const std::initializer_list<const char*> downWords { "down", "quieter", "back", "less", "lower", "softer", "behind", "smaller", "reduce", "menos", "abajo", "bajar", "baja" };

    juce::String labelOf (const IntentTarget& t)
    {
        return t.everything ? juce::String ("Everything") : t.label.substring (0, 1).toUpperCase() + t.label.substring (1);
    }

    // the parts a clause talks about, in the order they're said
    std::vector<IntentTarget> targetsIn (const juce::String& clause, const juce::StringArray& trackNames)
    {
        struct Found { int at; IntentTarget t; };
        std::vector<Found> found;
        std::vector<std::pair<int, int>> claimed;
        auto free = [&] (int a, int b) { for (auto& [x, y] : claimed) if (a < y && b > x) return false; return true; };
        auto claim = [&] (const juce::String& word, std::function<IntentTarget()> make)
        {
            for (int i = clause.indexOf (word); i >= 0; i = clause.indexOf (i + 1, word))
            {
                if (i > 0 && juce::CharacterFunctions::isLetterOrDigit (clause[i - 1])) continue;
                if (! free (i, i + word.length())) continue;
                claimed.push_back ({ i, i + word.length() });
                found.push_back ({ i, make() });
                if (found.back().t.name.isEmpty() && ! found.back().t.everything)
                {
                    // the label is the word as it was said ("vocals", not "vocal")
                    int e = i + word.length();
                    while (e < clause.length() && juce::CharacterFunctions::isLetterOrDigit (clause[e])) ++e;
                    const auto said = clause.substring (i, e);
                    const bool article = said.startsWith ("la ") || said.startsWith ("el ") || said.startsWith ("los ") || said.startsWith ("las ") || said.startsWith ("the ");
                    found.back().t.label = article ? said : "the " + said;
                }
                return;
            }
        };
        // a track by its own name first (the longest names first, so "Guitar 2" wins over "Guitar")
        juce::StringArray names;
        for (auto& n : trackNames) if (n.trim().length() >= 3) names.addIfNotAlreadyThere (n.toLowerCase().trim());
        std::sort (names.begin(), names.end(), [] (const juce::String& a, const juce::String& b) { return a.length() > b.length(); });
        for (auto& n : names)
            claim (n, [n, &trackNames]
            {
                IntentTarget t; t.name = n; for (auto& o : trackNames) if (o.toLowerCase().trim() == n) t.label = o;
                // a track called just "bass" or "vocals": the person may mean the track or every part of that kind
                for (auto& g : groups()) for (auto* w : g.words) if (n == U (w)) { t.roles = g.roles; t.label = "the " + n; }
                return t;
            });
        for (auto& g : groups())
            for (auto* w : g.words)
                claim (U (w), [&g, w] { IntentTarget t; t.roles = g.roles; t.label = "the " + U (w); juce::ignoreUnused (g.label); return t; });
        for (auto* w : everythingWords)
            claim (U (w), [] { IntentTarget t; t.everything = true; t.label = "everything"; return t; });
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.at < b.at; });
        // a track named after a kind of part ("Bass") is both: keep the name, drop the duplicate kind right next to it
        std::vector<IntentTarget> out;
        for (auto& f : found) out.push_back (f.t);
        return out;
    }

    float amountIn (const juce::String& c)
    {
        // a number of dB said outright wins ("bass up 2 dB")
        for (int i = 0; i < c.length(); ++i)
            if (juce::CharacterFunctions::isDigit (c[i]))
            {
                int j = i; while (j < c.length() && (juce::CharacterFunctions::isDigit (c[j]) || c[j] == '.')) ++j;
                auto rest = c.substring (j).trimStart();
                if (rest.startsWith ("db")) return juce::jlimit (0.5f, 12.0f, c.substring (i, j).getFloatValue());
                i = j;
            }
        if (any (c, { "a lot", "much", "way ", "really", "mucho", "bastante" })) return 4.0f;
        if (any (c, { "a bit", "slightly", "little", "touch", "tad", "un poco", "poquito" })) return 1.5f;
        return 2.5f;
    }

    // everything one clause says about its parts
    struct Reading { std::vector<IntentRule> rules; bool hasKind = false; };

    Reading readClause (const juce::String& c, const std::vector<IntentTarget>& targets, MixIntent& global)
    {
        Reading r;
        auto add = [&] (RuleKind k, const IntentTarget& t, const juce::String& heard)
        {
            IntentRule rule; rule.kind = k; rule.target = t; rule.heard = heard;
            r.rules.push_back (rule);
            r.hasKind = true;
        };
        const bool neg = any (c, negation);
        const bool keep = any (c, keepVerbs);

        // global character words (no part named)
        if (targets.empty())
        {
            if (any (c, { "wide", "spacious", "stereo", "ancho", "amplio" })) { global.space += neg ? -0.3f : 0.3f; }
            if (any (c, { "narrow", "mono", "centred", "centered" })) global.space -= 0.3f;
            if (any (c, { "warm", "cálid", "calid", "fat" })) global.warmth += neg ? -0.3f : 0.3f;
            if (any (c, { "bright", "airy", "crisp", "brillante" })) global.warmth -= neg ? -0.25f : 0.25f;
            if (any (c, punchWords) && ! neg) global.punch += 1.5f;
            if (any (c, tightWords) && ! neg) global.control = true;
            if (any (c, { "powerful", "potente", "big", "huge", "grande" }) && ! neg) global.power = true;
            return r;
        }

        // ---- two or more parts fighting: separate them ----
        if (any (c, conflictWords))
        {
            IntentRule rule; rule.kind = RuleKind::Resolve; rule.target = targets[0];
            if (targets.size() > 1) rule.other = targets[1];
            rule.heard = c.trim();
            r.rules.push_back (rule); r.hasKind = true;
            return r;
        }

        for (auto& t : targets)
        {
            // what the part is in the song
            Priority pr = Priority::Unknown;
            if (any (c, foregroundWords)) pr = Priority::Foreground;
            else if (any (c, atmosphereWords)) pr = Priority::Atmospheric;
            else if (any (c, foundationWords)) pr = Priority::Foundation;
            else if (any (c, supportWords)) pr = Priority::Supporting;
            if (pr != Priority::Unknown)
            {
                IntentRule rule; rule.kind = RuleKind::SetPriority; rule.target = t; rule.priority = pr; rule.heard = c.trim();
                r.rules.push_back (rule); r.hasKind = true;
            }

            // leave it alone
            if (any (c, excludeWords) || (hasWord (c, "leave") && (c.contains ("alone") || c.contains ("as it") || c.contains ("as is"))))
            {
                add (RuleKind::Exclude, t, c.trim());
                continue;
            }

            // processing it shouldn't get
            bool specific = false;
            if (neg || hasWord (c, "dry") || hasWord (c, "seco") || hasWord (c, "dynamic"))
            {
                if (neg && any (c, eqWords)) { add (RuleKind::NoEq, t, c.trim()); specific = true; }
                if (neg && any (c, cutWords)) { add (RuleKind::NoCuts, t, c.trim()); specific = true; }
                if ((neg && any (c, dynWords)) || (keep && hasWord (c, "dynamic"))) { add (RuleKind::NoDynamics, t, c.trim()); specific = true; }
                if ((neg && any (c, spaceWords)) || hasWord (c, "dry") || hasWord (c, "seco")) { add (RuleKind::NoSpace, t, c.trim()); specific = true; }
            }
            if (specific) continue;

            const bool level = any (c, levelWords);
            const bool character = any (c, characterWords);
            const bool effects = any (c, effectsWords) || (keep && any (c, spaceWords));
            const bool presence = any (c, presenceWords), punch = any (c, punchWords), weight = any (c, weightWords), tight = any (c, tightWords);
            int sign = 0;
            for (auto* w : upWords) if (wholeWord (c, U (w))) sign = 1;
            for (auto* w : downWords) if (wholeWord (c, U (w))) sign = -1;

            // keep / protect / don't change ...
            if (keep || (neg && (sign != 0 || any (c, { "change", "cambi", "touch the level", "move" }))))
            {
                bool any = false;
                if (level || (neg && sign != 0)) { add (RuleKind::ProtectLevel, t, c.trim()); any = true; }
                if (effects) { add (RuleKind::ProtectEffects, t, c.trim()); any = true; }
                if (character) { add (RuleKind::PreserveCharacter, t, c.trim()); any = true; }
                auto quality = [&] (bool on, RuleKind k) { if (on) { add (k, t, c.trim()); r.rules.back().keepOnly = true; any = true; } };
                quality (punch, RuleKind::Punch);
                quality (presence, RuleKind::Presence);
                quality (weight, RuleKind::Weight);
                quality (tight, RuleKind::Tight);
                if (! any && keep && pr == Priority::Unknown) add (RuleKind::Exclude, t, c.trim());   // "keep the ukulele": as it is
                continue;
            }

            // plain wishes: qualities, character, level
            if (character && ! neg) add (RuleKind::PreserveCharacter, t, c.trim());
            if (presence && ! neg) add (RuleKind::Presence, t, c.trim());
            if (punch && ! neg) add (RuleKind::Punch, t, c.trim());
            if (weight && ! neg) add (RuleKind::Weight, t, c.trim());
            if (tight && ! neg) add (RuleKind::Tight, t, c.trim());
            if (sign != 0 && ! (presence && sign > 0 && ! any (c, { "louder", "up", "raise", "sube", "más fuerte" })))
            {
                IntentRule rule; rule.kind = RuleKind::Level; rule.target = t; rule.amountDb = sign * amountIn (c); rule.heard = c.trim();
                r.rules.push_back (rule); r.hasKind = true;
            }
        }
        return r;
    }

    bool hasVerbOrQuality (const juce::String& s)
    {
        for (auto list : { keepVerbs, excludeWords, levelWords, characterWords, presenceWords, punchWords, weightWords, tightWords, upWords, downWords, atmosphereWords, foregroundWords })
            for (auto* w : list) if (hasWord (s, U (w))) return true;
        return any (s, negation) || hasWord (s, "dry");
    }
}

// =============================================================================
MixIntent readMixIntent (const juce::String& text, const juce::StringArray& trackNames)
{
    MixIntent intent;
    auto t = " " + text.toLowerCase().replace (U ("’"), "'").replace ("n't", "n't") + " ";
    // sentences and clauses: punctuation, "but", "then"
    for (auto* sep : { ".", ",", ";", ":", "!", "?", "\n", "(", ")" }) t = t.replace (sep, "|");
    for (auto* sep : { " but ", " pero ", " then ", " luego ", " while ", " mientras " }) t = t.replace (sep, "|");
    juce::StringArray clauses;
    clauses.addTokens (t, "|", "");
    std::vector<IntentTarget> lastTargets;

    for (auto clause : clauses)
    {
        clause = " " + clause.trim() + " ";
        if (clause.trim().isEmpty()) continue;
        // "X and Y": one clause when the second half only names parts ("the kick and snare punchy"),
        // two when it says something of its own ("the kick punchy and the vocal natural")
        juce::StringArray parts;
        {
            juce::String rest = clause;
            for (;;)
            {
                int at = -1, len = 0;
                for (auto* a : { " and ", " y ", " & " })
                {
                    const int i = rest.indexOf (a);
                    if (i >= 0 && (at < 0 || i < at)) { at = i; len = (int) strlen (a); }
                }
                if (at < 0) { parts.add (rest); break; }
                const auto left = rest.substring (0, at), right = rest.substring (at + len);
                // split only if both halves carry their own words (and it isn't "X and Y fight")
                if (hasVerbOrQuality (left) && hasVerbOrQuality (right) && ! any (clause, conflictWords))
                {
                    parts.add (left);
                    // "keep the kick punchy and the bass warm": the second half keeps the verb
                    bool ownVerb = any (right, keepVerbs) || any (right, negation);
                    for (auto list : { upWords, downWords }) for (auto* w : list) ownVerb = ownVerb || wholeWord (right, U (w));
                    const bool leftKeeps = any (left, keepVerbs) && ! any (left, negation);
                    rest = (leftKeeps && ! ownVerb ? " keep " : " ") + right;
                }
                else { parts.add (rest); break; }
            }
        }
        std::vector<Reading> readings;
        std::vector<IntentTarget> clauseTargets;
        for (auto& p : parts)
        {
            const auto c = " " + p.trim() + " ";
            auto targets = targetsIn (c, trackNames);
            // "separate them": the parts the clause before named
            if (targets.empty() && any (c, conflictWords) && lastTargets.size() >= 2) targets = lastTargets;
            for (auto& x : targets) clauseTargets.push_back (x);
            readings.push_back (readClause (c, targets, intent));
        }
        if (! clauseTargets.empty()) lastTargets = clauseTargets;
        // a half that only names parts borrows what its neighbour said ("leave the guitar and the piano alone")
        for (size_t i = 0; i < readings.size(); ++i)
        {
            if (readings[i].hasKind) continue;
            const auto targets = targetsIn (" " + parts[(int) i].trim() + " ", trackNames);
            if (targets.empty()) continue;
            const Reading* from = nullptr;
            for (size_t j = i + 1; j < readings.size() && from == nullptr; ++j) if (readings[j].hasKind) from = &readings[j];
            for (size_t j = i; j-- > 0 && from == nullptr;) if (readings[j].hasKind) from = &readings[j];
            if (from == nullptr) continue;
            std::vector<RuleKind> kinds;
            for (auto& rr : from->rules) if (std::find (kinds.begin(), kinds.end(), rr.kind) == kinds.end()) kinds.push_back (rr.kind);
            for (auto& tg : targets)
                for (auto& rr : from->rules)
                    if (std::find (kinds.begin(), kinds.end(), rr.kind) != kinds.end())
                    {
                        auto copy = rr; copy.target = tg;
                        readings[i].rules.push_back (copy);
                        kinds.erase (std::find (kinds.begin(), kinds.end(), rr.kind));
                    }
        }
        for (auto& rd : readings) for (auto& rr : rd.rules) intent.rules.push_back (rr);
    }

    // words it didn't use (5+ letters, not a part, not in the vocabulary)
    {
        juce::StringArray known;
        for (auto list : { negation, keepVerbs, excludeWords, levelWords, characterWords, effectsWords, eqWords, cutWords, dynWords, spaceWords, presenceWords, punchWords,
                           weightWords, tightWords, conflictWords, foregroundWords, atmosphereWords, supportWords, foundationWords, upWords, downWords })
            for (auto* w : list) { juce::StringArray ws; ws.addTokens (U (w), " ", ""); for (auto& x : ws) known.add (x.trim()); }
        for (auto& g : groups()) for (auto* w : g.words) { juce::StringArray ws; ws.addTokens (U (w), " ", ""); for (auto& x : ws) known.add (x); }
        for (auto* w : { "wide", "spacious", "stereo", "narrow", "centred", "centered", "bright", "airy", "crisp", "leave", "alone", "please", "little", "should", "would", "could",
                         "there", "their", "these", "those", "about", "which", "while", "where", "other", "still", "really", "other", "track", "tracks", "parts", "song", "mix" })
            known.add (w);
        juce::StringArray words;
        words.addTokens (text.toLowerCase(), " ,.;:!?()\n\"'", "");
        for (auto& w : words)
        {
            if (w.length() < 5) continue;
            bool k = false;
            for (auto& x : known) if (x.isNotEmpty() && (w.startsWith (x) || x.startsWith (w))) { k = true; break; }
            for (auto& n : trackNames) if (n.toLowerCase().contains (w)) k = true;
            if (! k) intent.unknown.addIfNotAlreadyThere (w);
        }
    }
    return intent;
}

// =============================================================================
bool MixIntent::has (RuleKind k, Role r, const juce::String& n) const { return find (k, r, n) != nullptr; }

const IntentRule* MixIntent::find (RuleKind k, Role r, const juce::String& n) const
{
    for (auto& rule : rules) if (rule.kind == k && rule.target.matches (r, n)) return &rule;
    return nullptr;
}

bool MixIntent::allows (Role r, const juce::String& n, Proc p) const
{
    if (has (RuleKind::Exclude, r, n)) return false;
    switch (p)
    {
        case Proc::Level:             return ! has (RuleKind::ProtectLevel, r, n);
        case Proc::Pan:               return true;
        case Proc::CorrectiveEq:      return ! has (RuleKind::NoEq, r, n);
        case Proc::ToneEq:            return ! has (RuleKind::NoEq, r, n) && ! has (RuleKind::PreserveCharacter, r, n);
        case Proc::Cut:               return ! has (RuleKind::NoEq, r, n) && ! has (RuleKind::NoCuts, r, n);
        case Proc::Dynamics:          return ! has (RuleKind::NoDynamics, r, n) && ! has (RuleKind::PreserveCharacter, r, n);
        case Proc::Transient:         return ! has (RuleKind::PreserveCharacter, r, n);
        case Proc::Space:             return ! has (RuleKind::NoSpace, r, n) && ! has (RuleKind::ProtectEffects, r, n);
        case Proc::Width:             return ! has (RuleKind::PreserveCharacter, r, n);
        case Proc::Saturation:        return ! has (RuleKind::PreserveCharacter, r, n);
        case Proc::ChangeExistingFx:  return ! has (RuleKind::ProtectEffects, r, n);
    }
    return true;
}

float MixIntent::levelDb (Role r, const juce::String& n) const
{
    float d = 0;
    for (auto& rule : rules) if (rule.kind == RuleKind::Level && rule.target.matches (r, n)) d += rule.amountDb;
    return d;
}

Priority MixIntent::priorityFor (Role r, const juce::String& n) const
{
    // a track named outright wins over its kind
    for (auto& rule : rules) if (rule.kind == RuleKind::SetPriority && rule.target.name.isNotEmpty() && rule.target.matches (r, n)) return rule.priority;
    for (auto& rule : rules) if (rule.kind == RuleKind::SetPriority && rule.target.matches (r, n)) return rule.priority;
    return Priority::Unknown;
}

juce::StringArray MixIntent::describe() const
{
    juce::StringArray out;
    for (auto& r : rules)
    {
        const auto who = labelOf (r.target);
        switch (r.kind)
        {
            case RuleKind::Exclude:           out.add (who + ": leave alone (nothing changes)"); break;
            case RuleKind::ProtectLevel:      out.add (who + ": keep the level (fader stays)"); break;
            case RuleKind::PreserveCharacter: out.add (who + ": keep the sound (no tone EQ, compression or shaping; level may move)"); break;
            case RuleKind::ProtectEffects:    out.add (who + ": keep its effects as they are"); break;
            case RuleKind::NoEq:              out.add (who + ": no EQ"); break;
            case RuleKind::NoCuts:            out.add (who + ": no EQ cuts"); break;
            case RuleKind::NoDynamics:        out.add (who + ": no compression"); break;
            case RuleKind::NoSpace:           out.add (who + ": no reverb or delay"); break;
            case RuleKind::Level:             out.add (who + " " + (r.amountDb >= 0 ? "+" : "") + juce::String (r.amountDb, 1) + " dB"); break;
            case RuleKind::Presence:          out.add (who + (r.keepOnly ? ": keep present" : ": more present (level first, then tone)")); break;
            case RuleKind::Punch:             out.add (who + (r.keepOnly ? ": keep the punch (looked after, not left alone)" : ": more punch")); break;
            case RuleKind::Weight:            out.add (who + (r.keepOnly ? ": keep the weight" : ": more weight / body")); break;
            case RuleKind::Tight:             out.add (who + ": tight and controlled"); break;
            case RuleKind::Resolve:           out.add (who + " and " + (r.other.empty() ? juce::String ("the rest") : r.other.label) + ": separate them"); break;
            case RuleKind::SetPriority:       out.add (who + ": " + priorityName (r.priority)); break;
        }
    }
    if (space > 0.05f) out.add ("wider"); else if (space < -0.05f) out.add ("narrower");
    if (warmth > 0.05f) out.add ("warmer"); else if (warmth < -0.05f) out.add ("brighter");
    if (punch > 0.05f) out.add ("more punch in the drums");
    if (control) out.add ("controlled dynamics overall");
    if (power) out.add ("powerful: low end and drums a little forward");
    return out;
}

juce::var MixIntent::toVar() const
{
    auto kindId = [] (RuleKind k)
    {
        switch (k)
        {
            case RuleKind::Exclude: return "exclude"; case RuleKind::ProtectLevel: return "protectLevel"; case RuleKind::PreserveCharacter: return "preserveCharacter";
            case RuleKind::ProtectEffects: return "protectEffects"; case RuleKind::NoEq: return "noEq"; case RuleKind::NoCuts: return "noCuts";
            case RuleKind::NoDynamics: return "noDynamics"; case RuleKind::NoSpace: return "noSpace"; case RuleKind::Level: return "level";
            case RuleKind::Presence: return "presence"; case RuleKind::Punch: return "punch"; case RuleKind::Weight: return "weight";
            case RuleKind::Tight: return "tight"; case RuleKind::Resolve: return "resolve"; case RuleKind::SetPriority: return "priority";
        }
        return "?";
    };
    auto targetVar = [] (const IntentTarget& t)
    {
        auto* o = new juce::DynamicObject();
        if (t.everything) o->setProperty ("everything", true);
        if (t.name.isNotEmpty()) o->setProperty ("track", t.name);
        juce::StringArray roles; for (auto r : t.roles) roles.add (roleId (r));
        if (! roles.isEmpty()) o->setProperty ("roles", juce::var (roles));
        return juce::var (o);
    };
    juce::Array<juce::var> list;
    for (auto& r : rules)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("kind", kindId (r.kind));
        o->setProperty ("target", targetVar (r.target));
        if (r.kind == RuleKind::Resolve) o->setProperty ("other", targetVar (r.other));
        if (r.kind == RuleKind::Level) o->setProperty ("amountDb", r.amountDb);
        if (r.keepOnly) o->setProperty ("keepOnly", true);
        if (r.kind == RuleKind::SetPriority) o->setProperty ("priority", priorityId (r.priority));
        o->setProperty ("heard", r.heard);
        list.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("rules", list);
    root->setProperty ("control", control); root->setProperty ("power", power);
    root->setProperty ("space", space); root->setProperty ("warmth", warmth); root->setProperty ("punch", punch);
    root->setProperty ("notRecognised", juce::var (unknown));
    root->setProperty ("readBy", "keywords and phrases (not full sentence understanding)");
    return juce::var (root);
}

}
