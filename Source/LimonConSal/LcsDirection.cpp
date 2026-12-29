#include "LcsEngine.h"

// =============================================================================
//  limón con sal. — reading words: creative direction, emotions, lyrics
//
//  The local musician reads English and Spanish (and anything written with the
//  same keywords). It understands words, not meaning: "make it darker", "pocas
//  notas", "builds to the chorus", "answer the vocal". Lyrics are split into
//  syllables with Spanish rules (accents, diphthongs, consonant clusters) or an
//  English approximation, and each word gets a stressed syllable.
// =============================================================================
namespace rs::lcs
{

Emotion emotionByName (const juce::String& n)
{
    struct E { const char* name; float v, a; };
    static const E list[] {
        { "neutral", 0.0f, 0.0f }, { "tender", 0.35f, -0.5f }, { "melancholic", -0.6f, -0.4f }, { "hopeful", 0.5f, 0.15f },
        { "joyful", 0.8f, 0.6f }, { "intense", -0.1f, 0.9f }, { "dark", -0.7f, 0.3f }, { "dreamy", 0.2f, -0.65f },
        { "romantic", 0.5f, -0.2f }, { "angry", -0.6f, 0.85f }, { "playful", 0.6f, 0.45f }, { "nostalgic", -0.25f, -0.3f }, { "epic", 0.3f, 0.95f } };
    for (auto& e : list) if (n.equalsIgnoreCase (e.name)) return { e.v, e.a, e.name };
    return { 0, 0, "neutral" };
}

namespace
{
    struct Word { const char* w; const char* emotion; };
    // words that colour a feeling (English and Spanish)
    const Word lexicon[] {
        { "happy", "joyful" }, { "joy", "joyful" }, { "dance", "joyful" }, { "dancing", "joyful" }, { "bailar", "joyful" }, { "baila", "joyful" }, { "bailando", "joyful" },
        { "alegre", "joyful" }, { "alegria", "joyful" }, { "alegría", "joyful" }, { "feliz", "joyful" }, { "fiesta", "joyful" }, { "party", "joyful" }, { "smile", "joyful" },
        { "sonrisa", "joyful" }, { "sun", "joyful" }, { "sol", "joyful" }, { "celebrate", "joyful" }, { "gozar", "joyful" },
        { "love", "romantic" }, { "amor", "romantic" }, { "kiss", "romantic" }, { "beso", "romantic" }, { "besos", "romantic" }, { "heart", "tender" }, { "corazon", "tender" },
        { "corazón", "tender" }, { "gentle", "tender" }, { "dulce", "tender" }, { "sweet", "tender" }, { "soft", "tender" }, { "piel", "romantic" }, { "querer", "romantic" },
        { "sad", "melancholic" }, { "triste", "melancholic" }, { "tears", "melancholic" }, { "lagrimas", "melancholic" }, { "lágrimas", "melancholic" }, { "llorar", "melancholic" },
        { "lloro", "melancholic" }, { "cry", "melancholic" }, { "alone", "melancholic" }, { "goodbye", "melancholic" }, { "adios", "melancholic" }, { "adiós", "melancholic" },
        { "miss", "nostalgic" }, { "extraño", "nostalgic" }, { "rain", "melancholic" }, { "lluvia", "melancholic" }, { "remember", "nostalgic" }, { "recuerdo", "nostalgic" },
        { "fire", "intense" }, { "fuego", "intense" }, { "burn", "intense" }, { "quema", "intense" }, { "wild", "intense" }, { "loco", "intense" }, { "loca", "intense" },
        { "crazy", "intense" }, { "scream", "angry" }, { "grita", "angry" }, { "hate", "angry" }, { "odio", "angry" }, { "rabia", "angry" },
        { "dark", "dark" }, { "oscuro", "dark" }, { "shadow", "dark" }, { "sombra", "dark" }, { "death", "dark" }, { "muerte", "dark" }, { "noche", "dreamy" }, { "night", "dreamy" },
        { "hope", "hopeful" }, { "esperanza", "hopeful" }, { "tomorrow", "hopeful" }, { "mañana", "hopeful" }, { "fly", "hopeful" }, { "volar", "hopeful" }, { "free", "hopeful" },
        { "libre", "hopeful" }, { "light", "hopeful" }, { "luz", "hopeful" }, { "dream", "dreamy" }, { "sueño", "dreamy" }, { "soñar", "dreamy" }, { "stars", "dreamy" }, { "estrellas", "dreamy" },
        { "play", "playful" }, { "juego", "playful" }, { "jugar", "playful" }, { "rise", "epic" }, { "victory", "epic" }, { "gloria", "epic" } };

    juce::String fold (juce::String s)   // lower case, without accents (for matching)
    {
        s = s.toLowerCase();
        const char* from[] { "á", "é", "í", "ó", "ú", "ü", "ñ" }; const char* to[] { "a", "e", "i", "o", "u", "u", "n" };
        for (int i = 0; i < 7; ++i) s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
        return s;
    }
}

Emotion emotionOfText (const juce::String& text, bool* found)
{
    std::map<juce::String, int> count;
    juce::StringArray words; words.addTokens (text.toLowerCase(), juce::String (juce::CharPointer_UTF8 (" \t\n,.;:!?\xc2\xa1\xc2\xbf\"'()-")), "");
    for (auto& w : words)
        for (auto& e : lexicon)
            if (fold (w) == fold (juce::String (juce::CharPointer_UTF8 (e.w)))) ++count[e.emotion];
    if (found) *found = ! count.empty();
    if (count.empty()) return emotionByName ("neutral");
    // the average of the feelings named, labelled by the strongest
    float v = 0, a = 0; int n = 0; juce::String top; int topN = 0;
    for (auto& [name, c] : count) { auto e = emotionByName (name); v += e.valence * c; a += e.arousal * c; n += c; if (c > topN) { topN = c; top = name; } }
    return { v / n, a / n, top };
}

Emotion Direction::at (float pos, const Emotion& fallback) const
{
    if (arc.empty()) return fallback;
    if (pos <= arc.front().first) return arc.front().second;
    for (size_t i = 0; i + 1 < arc.size(); ++i)
        if (pos <= arc[i + 1].first)
        {
            const float t = (pos - arc[i].first) / juce::jmax (1.0e-3f, arc[i + 1].first - arc[i].first);
            return { arc[i].second.valence + t * (arc[i + 1].second.valence - arc[i].second.valence),
                     arc[i].second.arousal + t * (arc[i + 1].second.arousal - arc[i].second.arousal), t < 0.5f ? arc[i].second.name : arc[i + 1].second.name };
        }
    return arc.back().second;
}

// -----------------------------------------------------------------------------
//  Intent: what the direction asks for, positive and negative (keyword and phrase based)
// -----------------------------------------------------------------------------
namespace
{
    struct Lex { const char* kind; const char* id; float sign; std::vector<const char*> phrases; };   // (a vector: an initializer_list would dangle)
    // a phrase is words matched as stems ("arpeg" matches arpeggio, arpeggios, arpegio); a trailing $ means the whole word
    const std::vector<Lex>& lexiconOfIntent()
    {
        static const std::vector<Lex> l {
            // ---- techniques ----
            { "technique", "broken-chords", 1, { "broken chord", "acordes partidos", "acorde partido", "acordes rotos", "alberti", "flowing chord", "acordes fluidos" } },
            { "technique", "arpeggio", 1, { "arpeg", "arpegg" } },
            { "technique", "runs", 1, { "run$", "runs$", "cascad", "scale run", "escalas$", "corrida", "glissand", "flourish", "fioritura", "torrent" } },
            { "technique", "ostinato", 1, { "ostinat" } },
            { "technique", "chromatic", 1, { "chromat", "cromat", "passing note", "notas de paso" } },
            { "technique", "counterpoint", 1, { "counterpoint", "contrapunt", "independent voice", "independent line", "voces independientes", "two voices", "dos voces", "polyphon", "polifon", "inner voice", "voz interior" } },
            { "technique", "block-chords", 1, { "block chord", "acordes plaque", "stab", "acordes en bloque" } },
            { "technique", "octaves", 1, { "octaves$", "octavas$", "in octaves", "en octavas" } },
            { "technique", "ornaments", 1, { "ornament", "trill", "trino", "grace note", "adorno", "mordent", "apoyatura" } },
            { "technique", "silence", 1, { "silence", "silenc", "space$", "espacio", "rest$", "rests$", "breath", "respir", "pausa", "pause", "room to breathe" } },
            { "technique", "improvisation", 1, { "improvis", "improv$", "freeform", "free form", "free-form", "jam$", "spontan", "espontan" } },
            { "technique", "rubato", 1, { "rubato", "free time", "tempo libre" } },
            { "technique", "development", 1, { "develop", "desarroll", "motif", "motivo", "theme$", "themes$", "tema$", "evolv", "evolucion", "evolution", "through-compos", "through compos", "variation", "variacion" } },
            { "technique", "crossing", 1, { "cross hand", "hand cross", "crossing hand", "cruce de manos", "cruzando las manos" } },
            { "technique", "pedal-tone", 1, { "pedal point", "pedal tone", "drone", "bordon", "nota pedal" } },
            { "technique", "call-response", 1, { "call and response", "answer the vocal", "respond", "pregunta y respuesta", "between the vocal", "around the vocal", "entre la voz", "fill the gap", "rellen" } },
            { "technique", "repetition", 1, { "repetition", "repeti", "repeat", "repet", "loop$", "loops$", "loopy" } },
            // ---- qualities (sign: which way the words push) ----
            { "quality", "density", 1, { "busy", "dense", "lots of notes", "muchas notas", "more notes", "mas notas", "virtuos", "full of notes", "notey" } },
            { "quality", "density", -1, { "sparse", "minimal", "few notes", "pocas notas", "minimo", "spacious", "airy" } },
            { "quality", "complexity", 1, { "complex", "complej", "intricate", "elaborate", "elaborad", "sophistic", "rich harmon", "rica armon", "advanced" } },
            { "quality", "complexity", -1, { "simple", "sencill", "basic", "basico", "plain" } },
            { "quality", "register", 1, { "high$", "higher", "agud", "up an octave", "una octava arriba", "upper register" } },
            { "quality", "register", -1, { "low$", "lower", "deep", "grave", "down an octave", "una octava abajo", "low register" } },
            { "quality", "articulation", 1, { "legato", "smooth", "flowing", "long notes", "notas largas", "ligad", "sustained", "fluid", "fluido" } },
            { "quality", "articulation", -1, { "staccato", "short notes", "notas cortas", "choppy", "punchy", "cortad", "detached" } },
            { "quality", "dynamics", 1, { "loud", "strong", "powerful", "aggressive", "fuerte", "potente", "agresiv", "forte$" } },
            { "quality", "dynamics", -1, { "soft", "quiet", "gentle", "delicate", "suave", "bajito", "delicad", "piano dynamic", "pianissimo" } },
            { "quality", "brightness", 1, { "bright", "uplifting", "brillante", "luminos" } },
            { "quality", "brightness", -1, { "darker", "moody", "oscur", "somber", "sombri" } },
            { "quality", "tension", 1, { "tense", "tension", "dissonan", "jazzy", "tenso", "disonan" } },
            { "quality", "syncopation", 1, { "syncopat", "sincop", "off-beat", "offbeat", "contratiempo", "funky" } },
            { "quality", "straight", 1, { "on the beat", "straight", "a tiempo", "cuadrad" } },
            { "quality", "swing", 1, { "swing", "shuffle", "swung" } },
            { "quality", "build", 1, { "build", "grow", "crescendo", "rise", "crece", "sube", "va creciendo", "intensif", "gradual", "climax", "climax$", "culmin", "peak$" } },
            { "quality", "build", -1, { "fade", "calm down", "wind down", "diminuendo", "se apaga", "baja la energia", "relaja" } },
            { "quality", "expression", 1, { "expressive", "expresiv", "emotional", "emotiv", "dynamic$", "dinamic" } },
            // ---- styles ----
            { "style", "neoclassical", 1, { "neoclassic", "neo-classic", "neoclasic", "neo classic", "modern classical", "clasico moderno", "classical", "clasic", "contemporary piano" } },
            { "style", "latin", 1, { "cumbia", "salsa", "latin", "bachata", "tropical" } },
            { "style", "reggaeton", 1, { "reggaeton", "dembow", "perreo" } },
            { "style", "pop", 1, { "pop$" } },
            { "style", "electronic", 1, { "house$", "techno", "edm$", "electronic", "electronica" } },
            { "style", "hiphop", 1, { "hip hop", "hip-hop", "trap$", "rap$" } },
            { "style", "rock", 1, { "rock$", "punk" } },
            { "style", "jazz", 1, { "jazz", "bossa" } },
            { "style", "folk", 1, { "folk", "acoustic", "ballad", "balada" } },
            { "style", "cinematic", 1, { "cinematic", "film$", "orchestral", "cinematograf", "soundtrack", "banda sonora" } },
            // ---- parts ----
            { "part", "piano", 1, { "two hand", "two-hand", "both hands", "dos manos", "piano solo", "solo piano", "left hand", "right hand", "mano izquierda", "mano derecha" } },
            { "part", "bass", 1, { "bassline", "bass line", "linea de bajo", "bajo$", "bass$" } },
            { "part", "chords", 1, { "chords$", "acordes$", "comping" } },
            { "part", "pad", 1, { "pad$", "pads$", "colchon" } },
            { "part", "counter", 1, { "counter melody", "countermelody", "counter-melody", "contramelodia", "counter line", "counter-line" } },
            { "part", "melody", 1, { "melody", "melodia", "riff$", "hook$", "tune$" } },
            { "part", "drums", 1, { "drums", "beat$", "bateria", "percussion", "percusion" } },
            // ---- instruments ----
            { "instrument", "mutedtrumpet", 1, { "muted trumpet", "trompeta con sordina" } },
            { "instrument", "trumpet", 1, { "trumpet", "trompeta" } },
            { "instrument", "trombone", 1, { "trombone", "trombon" } },
            { "instrument", "sax", 1, { "sax" } },
            { "instrument", "organ", 1, { "organ", "organo" } },
            { "instrument", "epiano", 1, { "rhodes", "electric piano", "piano electrico", "e-piano", "epiano", "wurli" } },
            { "instrument", "piano", 1, { "piano$", "grand piano", "acoustic piano", "piano de cola" } },
            { "instrument", "marimba", 1, { "marimba" } },
            { "instrument", "twin", 1, { "strings", "cuerdas" } },
            { "instrument", "rave", 1, { "synth lead", "pluck" } },
            { "instrument", "acid", 1, { "acid", "808" } },
            { "instrument", "ribbon", 1, { "glide" } },
        };
        return l;
    }

    // modifiers that make "repeating X" mean "repetition, in X"
    bool isRepetitionModifier (const juce::String& w)
    {
        for (auto* m : { "repeat", "repetit", "repeti", "repet", "same", "predictab", "predecib", "mechanic", "mecanic", "boring", "aburrid", "static", "estatic", "monoton", "loop", "identical", "identic", "cyclic", "ciclic" })
            if (w.startsWith (m)) return true;
        return false;
    }
    bool isNegator (const juce::String& w, float& amount)
    {
        amount = 1.0f;
        for (auto* n : { "no", "not", "dont", "never", "avoid", "avoiding", "without", "stop", "sin", "nunca", "evita", "evitar", "evitando", "nada", "ni", "skip", "instead", "rather", "lugar", "vez", "nor", "refrain", "except" })
            if (w == n) return true;
        for (auto* n : { "less", "fewer", "menos", "reduce", "reduc", "fewer" })
            if (w.startsWith (n)) { amount = 0.5f; return true; }
        return false;
    }
    bool isClauseStart (const juce::String& w)
    {
        for (auto* p : { "but", "pero", "however", "though", "although", "sino", "then", "luego", "despues", "use", "add", "play", "make", "let", "keep", "with", "usa", "toca", "haz", "deja", "con", "more", "mas", "and then", "focus", "prefer", "include", "want", "quiero" })
            if (w == p) return true;
        return false;
    }

    juce::String techniqueLabel (const juce::String& id)
    {
        if (id == "broken-chords") return "flowing broken chords"; if (id == "arpeggio") return "arpeggios"; if (id == "runs") return "runs and cascades";
        if (id == "counterpoint") return "independent voices"; if (id == "block-chords") return "block chords"; if (id == "silence") return "space and silence";
        if (id == "improvisation") return "improvisation"; if (id == "development") return "thematic development"; if (id == "crossing") return "hand crossings";
        if (id == "pedal-tone") return "pedal tones"; if (id == "call-response") return "answering the vocal"; if (id == "chromatic") return "chromatic passing notes";
        return id;
    }
    juce::String qualityLabel (const juce::String& id, bool up)
    {
        if (id == "density") return up ? "more notes" : "fewer notes"; if (id == "complexity") return up ? "more elaborate" : "simpler";
        if (id == "register") return up ? "higher" : "lower"; if (id == "articulation") return up ? "legato" : "short notes";
        if (id == "dynamics") return up ? "stronger" : "softer"; if (id == "brightness") return up ? "brighter" : "darker"; if (id == "tension") return up ? "more tension" : "less tension";
        if (id == "syncopation") return up ? "syncopated" : "less syncopated"; if (id == "straight") return up ? "straight, on the beat" : "not straight";
        if (id == "swing") return up ? "swung" : "not swung"; if (id == "build") return up ? "builds" : "winds down"; if (id == "expression") return up ? "more expressive" : "less expressive";
        return id;
    }
}

bool Intent::wants (const juce::String& kind, const juce::String& id) const
{
    for (auto& i : items) if (i.kind == kind && i.id == id && ! i.negative) return true;
    return false;
}

bool Intent::avoids (const juce::String& kind, const juce::String& id, const juce::String& target) const
{
    for (auto& i : items) if (i.kind == kind && i.id == id && i.negative && (target.isEmpty() || i.target.isEmpty() || i.target == target)) return true;
    return false;
}

float Intent::amountOf (const juce::String& kind, const juce::String& id) const
{
    float a = 0;
    for (auto& i : items) if (i.kind == kind && i.id == id) a += (i.negative ? -1.0f : 1.0f) * i.amount;
    return a;
}

juce::String Intent::first (const juce::String& kind) const
{
    for (auto& i : items) if (i.kind == kind && ! i.negative) return i.id;
    return {};
}

juce::String Intent::describe() const
{
    juce::StringArray will, avoid, inst, style, feel, parts;
    for (auto& i : items)
    {
        juce::String label;
        if (i.kind == "technique") label = techniqueLabel (i.id);
        else if (i.kind == "quality") label = qualityLabel (i.id, (i.amount >= 0) != i.negative);
        else label = i.id;
        if (i.target == "lh") label << " (left hand)"; else if (i.target == "rh") label << " (right hand)";
        else if (i.target.isNotEmpty()) label << " (in the " << techniqueLabel (i.target) << ")";
        if (i.kind == "instrument") { (i.negative ? avoid : inst).addIfNotAlreadyThere (i.negative ? "the " + label : findInstrument (i.id) != nullptr ? findInstrument (i.id)->name : label); continue; }
        if (i.kind == "style") { (i.negative ? avoid : style).addIfNotAlreadyThere (label); continue; }
        if (i.kind == "emotion") { (i.negative ? avoid : feel).addIfNotAlreadyThere (i.negative ? "feeling " + label : label); continue; }
        if (i.kind == "part") { (i.negative ? avoid : parts).addIfNotAlreadyThere (i.id == "piano" ? juce::String ("two hands") : label); continue; }
        if (i.kind == "quality") { will.addIfNotAlreadyThere (label); continue; }   // the label already says which way
        (i.negative ? avoid : will).addIfNotAlreadyThere ((i.negative && i.amount < 1.0f ? "less " : "") + label);
    }
    juce::StringArray out;
    if (! will.isEmpty()) out.add ("Will play: " + will.joinIntoString (", "));
    if (! avoid.isEmpty()) out.add ("Will avoid: " + avoid.joinIntoString (", "));
    if (! parts.isEmpty()) out.add ("Part: " + parts.joinIntoString (", "));
    if (! inst.isEmpty()) out.add ("Instrument: " + inst.joinIntoString (", "));
    if (! style.isEmpty()) out.add ("Style: " + style.joinIntoString (", "));
    if (! feel.isEmpty()) out.add ("Feeling: " + feel.joinIntoString (" > "));
    if (! unknownWords.isEmpty()) out.add ("Not recognised: " + unknownWords.joinIntoString (", "));
    return out.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  "));
}

juce::var Intent::toVar() const
{
    juce::Array<juce::var> a;
    for (auto& i : items)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("kind", i.kind); o->setProperty ("id", i.id); o->setProperty ("negative", i.negative);
        o->setProperty ("amount", i.amount); if (i.target.isNotEmpty()) o->setProperty ("target", i.target);
        o->setProperty ("heard", i.heard);
        a.add (juce::var (o));
    }
    auto* o = new juce::DynamicObject();
    o->setProperty ("items", a);
    o->setProperty ("reading", "keyword and phrase based (English, Spanish)");
    return juce::var (o);
}

Intent Intent::fromVar (const juce::var& v)
{
    Intent in;
    if (auto* a = v["items"].getArray())
        for (auto& x : *a)
        {
            IntentItem i;
            i.kind = x["kind"].toString().substring (0, 20); i.id = x["id"].toString().substring (0, 40);
            i.negative = (bool) x["negative"]; i.amount = juce::jlimit (0.0f, 2.0f, x.hasProperty ("amount") ? (float) (double) x["amount"] : 1.0f);
            i.target = x["target"].toString().substring (0, 40); i.heard = x["heard"].toString().substring (0, 80);
            if (i.kind.isNotEmpty() && i.id.isNotEmpty() && in.items.size() < 64) in.items.push_back (i);
        }
    return in;
}

Intent readIntent (const juce::String& textIn)
{
    Intent in;
    // words and clause marks; apostrophes go ("don't" -> "dont")
    auto text = fold (textIn).replace ("'", "").replace (juce::CharPointer_UTF8 ("\xe2\x80\x99"), "");
    struct Tok { juce::String w; bool boundaryBefore = false; bool commaBefore = false; };
    std::vector<Tok> toks;
    {
        juce::String cur; bool boundary = true, comma = false;
        auto flush = [&] { if (cur.isNotEmpty()) { toks.push_back ({ cur, boundary, comma }); boundary = comma = false; cur.clear(); } };
        for (auto c : text)
        {
            if (juce::CharacterFunctions::isLetterOrDigit (c) || c == '-' || c == '#') { cur << juce::String::charToString (c); continue; }
            flush();
            if (c == '.' || c == ';' || c == '!' || c == '?' || c == '\n' || c == ':' || c == '(' || c == ')') boundary = true;
            else if (c == ',' || c == '/') comma = true;
            else if (c == '>') boundary = true;   // "->"
        }
        flush();
    }
    if (toks.empty()) return in;
    const auto& lex = lexiconOfIntent();
    // match a phrase at token i: each word a stem (or the whole word, with $)
    auto matchAt = [&toks] (size_t i, const juce::String& phrase) -> int
    {
        juce::StringArray ws; ws.addTokens (phrase, " ", "");
        if (i + (size_t) ws.size() > toks.size()) return 0;
        for (int k = 0; k < ws.size(); ++k)
        {
            auto w = ws[k];
            const bool whole = w.endsWith ("$");
            if (whole) w = w.dropLastCharacters (1);
            const auto& t = toks[i + (size_t) k].w;
            if (whole ? t != w : ! t.startsWith (w)) return 0;
            if (k > 0 && toks[i + (size_t) k].boundaryBefore) return 0;
        }
        return ws.size();
    };

    bool neg = false; float negAmount = 1; juce::String hand;
    std::set<size_t> used;
    for (size_t i = 0; i < toks.size(); ++i)
    {
        const auto& w = toks[i].w;
        if (toks[i].boundaryBefore || isClauseStart (w) || (toks[i].commaBefore && (isClauseStart (w) || ! neg))) { neg = false; hand = {}; }
        if (toks[i].boundaryBefore) hand = {};
        float a = 1;
        if (isNegator (w, a)) { neg = true; negAmount = a; if (i + 1 < toks.size() && toks[i + 1].w == "too") negAmount = 0.5f; continue; }
        if (w == "left" || w == "izquierda") { if (i + 1 < toks.size() && (toks[i + 1].w.startsWith ("hand") || toks[i + 1].w.startsWith ("mano"))) hand = "lh"; }
        if (w == "right" || w == "derecha") { if (i + 1 < toks.size() && (toks[i + 1].w.startsWith ("hand") || toks[i + 1].w.startsWith ("mano"))) hand = "rh"; }
        if (w == "mano" && i + 1 < toks.size()) { if (toks[i + 1].w == "izquierda") hand = "lh"; else if (toks[i + 1].w == "derecha") hand = "rh"; }
        if (used.count (i)) continue;

        // "repeating arpeggios" / "arpegios repetitivos": repetition, in the arpeggios (the arpeggio itself isn't asked for or refused)
        if (isRepetitionModifier (w))
        {
            juce::String target;
            for (size_t k = i + 1; k < juce::jmin (toks.size(), i + 4) && ! toks[k].boundaryBefore; ++k)
            {
                for (auto& e : lex)
                    if (juce::String (e.kind) == "technique" || juce::String (e.kind) == "part")
                        for (auto* ph : e.phrases)
                            if (const int n = matchAt (k, ph); n > 0 && juce::String (e.id) != "repetition") { target = e.id; for (int q = 0; q < n; ++q) used.insert (k + (size_t) q); break; }
                if (target.isNotEmpty()) break;
                if (toks[k].w.startsWith ("pattern") || toks[k].w.startsWith ("patron") || toks[k].w.startsWith ("phrase") || toks[k].w.startsWith ("frase")) { target = "phrases"; used.insert (k); break; }
            }
            // ...and the Spanish order: "arpegios repetitivos"
            if (target.isEmpty() && i > 0)
                for (auto& e : lex)
                    if ((juce::String (e.kind) == "technique" || juce::String (e.kind) == "part") && juce::String (e.id) != "repetition")
                        for (auto* ph : e.phrases) if (matchAt (i - 1, ph) == 1) { target = e.id; break; }
            if (target.isNotEmpty())
            {
                // drop the noun's own item if it was taken before the modifier (Spanish order)
                in.items.erase (std::remove_if (in.items.begin(), in.items.end(), [&] (const IntentItem& x) { return x.id == target && x.heard == toks[i - (i > 0 ? 1 : 0)].w && (x.kind == "technique" || x.kind == "part"); }), in.items.end());
                in.items.push_back ({ "technique", "repetition", neg, neg ? negAmount : 1.0f, target, w + " " + target });
                continue;
            }
        }
        // the longest phrase that matches here
        const Lex* best = nullptr; int bestN = 0;
        for (auto& e : lex)
            for (auto* ph : e.phrases)
                if (const int n = matchAt (i, ph); n > bestN) { bestN = n; best = &e; }
        if (best != nullptr)
        {
            for (int q = 0; q < bestN; ++q) used.insert (i + (size_t) q);
            juce::String heardWords;
            for (int q = 0; q < bestN; ++q) heardWords << (q > 0 ? " " : "") << toks[i + (size_t) q].w;
            IntentItem it { best->kind, best->id, neg, neg ? negAmount : 1.0f, hand, heardWords };
            if (juce::String (best->kind) == "quality" && best->sign < 0) { it.negative = ! it.negative; }   // "sparse" = density down; "not sparse" = up
            // "piano" as a dynamic ("play piano" after soft words) is rare: an instrument it is
            in.items.push_back (it);
            i += (size_t) bestN - 1;
            continue;
        }
        // feelings: the named ones and the words that colour one
        {
            bool found = false;
            for (auto* n : { "tender", "melancholic", "melanc", "hopeful", "joyful", "intense", "dark", "dreamy", "romantic", "angry", "playful", "nostalgic", "epic", "sad", "triste",
                             "happy", "alegre", "calm", "tranquil", "peaceful", "nostalg", "esperanz", "sombr", "oniric", "sereno", "serene", "longing", "anhel" })
                if (w.startsWith (n))
                {
                    juce::String e = n;
                    if (e == "melanc" || e == "sad" || e == "triste") e = "melancholic"; else if (e == "happy" || e == "alegre") e = "joyful";
                    else if (e == "calm" || e == "tranquil" || e == "peaceful" || e == "sereno" || e == "serene") e = "tender";
                    else if (e == "nostalg" || e == "longing" || e == "anhel") e = "nostalgic"; else if (e == "esperanz") e = "hopeful"; else if (e == "sombr") e = "dark"; else if (e == "oniric") e = "dreamy";
                    in.items.push_back ({ "emotion", e, neg, neg ? negAmount : 1.0f, {}, w });
                    found = true; break;
                }
            if (! found)
            {
                bool f = false; const auto e = emotionOfText (w, &f);
                if (f) { in.items.push_back ({ "emotion", e.name, neg, neg ? negAmount : 1.0f, {}, w }); found = true; }
            }
            if (found) continue;
        }
        static const juce::StringArray stop { "with", "that", "this", "these", "there", "their", "should", "would", "could", "make", "made", "like", "play", "plays", "playing", "into", "from",
            "have", "more", "some", "very", "much", "just", "also", "almost", "about", "over", "under", "each", "every", "time", "times", "part", "song", "music", "piece", "notes", "note",
            "hand", "hands", "left", "right", "keep", "want", "something", "while", "where", "when", "which", "para", "como", "pero", "muy", "toda", "todo", "algo", "cada", "sobre",
            "entre", "hasta", "desde", "esta", "este", "quiero", "haga", "hacer", "mano", "manos", "izquierda", "derecha", "then", "luego", "despues", "starts", "start", "ends", "end",
            "begin", "becoming", "become", "gradually", "slowly", "always", "sound", "sounds", "feel", "feels", "feeling", "performance", "really", "little", "bit", "lots", "full",
            "maybe", "please", "around", "through", "through-composed", "using", "uses", "elaborate", "both", "less", "inside", "within", "throughout" };
        if (w.length() >= 5 && ! stop.contains (w) && in.unknownWords.size() < 8) in.unknownWords.addIfNotAlreadyThere (w);
    }
    return in;
}

Direction readDirection (const juce::String& textIn, const Intent* extra)
{
    Direction d;
    d.intent = readIntent (textIn);
    if (extra != nullptr) for (auto& i : extra->items) d.intent.items.push_back (i);
    const auto& in = d.intent;
    if (in.empty()) return d;
    auto q = [&in] (const char* id) { return juce::jlimit (-1.5f, 1.5f, in.amountOf ("quality", id)); };
    d.density = juce::jlimit (-1.0f, 1.0f, 0.4f * q ("density"));
    d.complexity = juce::jlimit (-1.0f, 1.0f, 0.35f * q ("complexity"));
    d.registerShift = 7.0f * juce::jlimit (-1.0f, 1.0f, q ("register"));
    d.articulation = 0.6f * juce::jlimit (-1.0f, 1.0f, q ("articulation"));
    d.dynamics = juce::jlimit (-1.0f, 1.0f, 0.5f * q ("dynamics"));
    d.brightness = 0.6f * juce::jlimit (-1.0f, 1.0f, q ("brightness"));
    d.tension = 0.5f * juce::jlimit (-1.0f, 1.0f, q ("tension")) + (in.wants ("technique", "chromatic") ? 0.2f : 0.0f);
    d.syncopation = 0.5f * juce::jlimit (-1.0f, 1.0f, q ("syncopation")) - 0.4f * juce::jmax (0.0f, q ("straight"));
    d.build = 0.7f * juce::jlimit (-1.0f, 1.0f, q ("build"));
    d.expression = 0.4f * juce::jlimit (-1.0f, 1.0f, q ("expression"));
    if (q ("swing") > 0) d.swing = 1; else if (q ("straight") > 0 || q ("swing") < 0) d.swing = -1;
    d.answerVocal = in.wants ("technique", "call-response");
    d.style = in.first ("style");
    d.instrument = in.first ("instrument");
    d.part = in.first ("part");
    // a technique can imply a part, when none was named and it isn't refused
    if (d.part.isEmpty() && in.wants ("technique", "arpeggio") && d.instrument != "piano") d.part = "arp";
    if (d.part.isEmpty() && (in.wants ("technique", "broken-chords") || in.wants ("technique", "crossing")) && (d.instrument == "piano" || d.instrument.isEmpty())) d.part = "piano";
    if (d.part.isEmpty() && d.instrument == "piano" && (d.style == "neoclassical" || in.wants ("technique", "runs") || in.wants ("technique", "counterpoint"))) d.part = "piano";
    d.improvise = in.wants ("technique", "improvisation");
    d.heard.add (in.describe());

    // an emotional journey: "starts tender ... then joyful ... ends dark" (Spanish too); refused feelings never count
    {
        const auto text = fold (textIn);
        juce::StringArray chunks;
        auto t = text.replace (" then ", "|").replace (" luego ", "|").replace (" despues ", "|").replace (" and ends ", "|").replace (" y termina ", "|")
                     .replace (" until ", "|").replace (" hasta ", "|").replace (" into ", "|").replace ("->", "|").replace (" to the end ", "|")
                     .replace (" becoming ", "|").replace (" gradually ", "|").replace (" volviendose ", "|");
        chunks.addTokens (t, "|", "");
        std::vector<Emotion> found;
        for (auto& c : chunks)
        {
            const auto ci = readIntent (c);
            const auto e = ci.first ("emotion");
            if (e.isNotEmpty()) found.push_back (emotionByName (e));
            else if (c.contains ("explo") || c.contains ("big ") || c.contains ("climax") || c.contains ("energ")) found.push_back (emotionByName ("epic"));
        }
        if (found.size() >= 2)
            for (size_t i = 0; i < found.size(); ++i) d.arc.push_back ({ (float) i / (float) (found.size() - 1), found[i] });
        else if (found.size() == 1) d.arc.push_back ({ 0.0f, found[0] });
    }
    return d;
}

// -----------------------------------------------------------------------------
//  Lyrics: lines, syllables, stress
// -----------------------------------------------------------------------------
juce::StringArray lyricLines (const juce::String& lyrics)
{
    juce::StringArray lines; lines.addLines (lyrics);
    juce::StringArray out;
    for (auto& l : lines) if (l.trim().isNotEmpty() && ! l.trim().startsWith ("[")) out.add (l.trim());   // [Chorus] labels aren't sung
    return out;
}

namespace
{
    bool isVowel (juce::juce_wchar c, bool spanish)
    {
        const juce::String v = spanish ? juce::String (juce::CharPointer_UTF8 ("aeiouáéíóúü")) : juce::String ("aeiouy");
        return v.containsChar (juce::CharacterFunctions::toLowerCase (c));
    }
    bool isStrong (juce::juce_wchar c) { return juce::String (juce::CharPointer_UTF8 ("aeoáéíóú")).containsChar (juce::CharacterFunctions::toLowerCase (c)); }
    bool isAccented (juce::juce_wchar c) { return juce::String (juce::CharPointer_UTF8 ("áéíóú")).containsChar (juce::CharacterFunctions::toLowerCase (c)); }

    // Spanish: diphthongs stay together; one consonant between vowels goes with the next, clusters split by rule
    juce::StringArray syllablesSpanish (const juce::String& word)
    {
        juce::StringArray out;
        const auto w = word.toLowerCase();
        const int n = w.length();
        std::vector<std::pair<int, int>> groups;
        for (int i = 0; i < n; )
        {
            if (! isVowel (w[i], true)) { ++i; continue; }
            int j = i + 1;
            while (j < n && isVowel (w[j], true))
            {
                // two strong vowels are a hiatus (an accented í / ú counts as strong): a new syllable
                const bool hiatus = isStrong (w[j - 1]) && isStrong (w[j]);
                if (hiatus) break;
                ++j;
            }
            groups.push_back ({ i, j });
            i = j;
        }
        if (groups.size() <= 1) { out.add (word); return out; }
        auto inseparable = [] (const juce::String& two)
        {
            static const char* pairs[] { "pr", "br", "tr", "dr", "cr", "gr", "fr", "pl", "bl", "cl", "gl", "fl", "ch", "ll", "rr", "kr", "tl" };
            for (auto* p : pairs) if (two == p) return true;
            return false;
        };
        int cut = 0;
        for (size_t g = 0; g + 1 < groups.size(); ++g)
        {
            const int a = groups[g].second, b = groups[g + 1].first;   // consonants between: [a, b)
            const int nc = b - a;
            int split = a;
            if (nc == 0) split = a;
            else if (nc == 1) split = a;
            else if (nc == 2) split = inseparable (w.substring (a, b)) ? a : a + 1;
            else split = inseparable (w.substring (b - 2, b)) ? b - 2 : b - 1;
            out.add (word.substring (cut, split));
            cut = split;
        }
        out.add (word.substring (cut));
        return out;
    }

    // English, roughly: vowel groups, a silent final e, VCV -> V-CV, VCCV -> VC-CV
    juce::StringArray syllablesEnglish (const juce::String& word)
    {
        juce::StringArray out;
        const auto w = word.toLowerCase();
        const int n = w.length();
        std::vector<std::pair<int, int>> groups;
        for (int i = 0; i < n; )
        {
            if (! isVowel (w[i], false) || (w[i] == 'y' && i == 0)) { ++i; continue; }
            int j = i + 1; while (j < n && isVowel (w[j], false)) ++j;
            groups.push_back ({ i, j }); i = j;
        }
        // a final "e" (not "-le", not "-ee") is silent
        if (groups.size() > 1 && w.endsWith ("e") && ! w.endsWith ("le") && ! w.endsWith ("ee") && groups.back().first == n - 1) groups.pop_back();
        if (groups.size() > 1 && (w.endsWith ("es") || w.endsWith ("ed")) && groups.back().first == n - 2 && ! w.endsWith ("ted") && ! w.endsWith ("ded") && ! w.endsWith ("ses") && ! w.endsWith ("ches"))
            groups.pop_back();
        if (groups.size() <= 1) { out.add (word); return out; }
        int cut = 0;
        for (size_t g = 0; g + 1 < groups.size(); ++g)
        {
            const int a = groups[g].second, b = groups[g + 1].first;
            const int nc = b - a;
            int split = nc <= 1 ? a : a + nc / 2;
            if (nc == 2 && (w.substring (a, b) == "th" || w.substring (a, b) == "sh" || w.substring (a, b) == "ch" || w.substring (a, b) == "ph" || w.substring (a, b) == "ck")) split = nc == 2 && w.substring (a, b) == "ck" ? b : a;
            out.add (word.substring (cut, split));
            cut = split;
        }
        out.add (word.substring (cut));
        return out;
    }

    bool functionWord (const juce::String& w)
    {
        static const juce::StringArray f { "the", "a", "an", "of", "to", "and", "in", "on", "at", "for", "is", "it", "my", "your", "i", "you", "we", "me", "but", "or", "with", "from",
                                            "can", "will", "just", "so", "do", "be", "are", "was", "am", "as", "if", "our", "their", "his", "her", "its", "were", "has", "had",
                                            "de", "la", "el", "los", "las", "y", "que", "en", "un", "una", "mi", "tu", "su", "me", "te", "se", "lo", "le", "por", "con", "a", "al", "del", "no", "si", "es" };
        return f.contains (w.toLowerCase());
    }
}

std::vector<Syllable> syllabify (const juce::String& lyrics, bool* spanishOut)
{
    std::vector<Syllable> out;
    // Spanish when it looks like it: accents, ñ, ¿¡, or its little words
    int es = 0, en = 0;
    {
        juce::StringArray all; all.addTokens (lyrics.toLowerCase(), " \t\n,.;:!?\"()", "");
        for (auto& w : all)
        {
            if (w.containsAnyOf (juce::CharPointer_UTF8 ("áéíóúñ¿¡"))) es += 2;
            if (juce::StringArray { "que", "de", "la", "el", "y", "mi", "tu", "amor", "corazon", "los", "las", "una", "por", "con", "para", "como", "pero", "yo", "eres", "quiero" }.contains (fold (w))) ++es;
            if (juce::StringArray { "the", "and", "you", "i", "my", "love", "is", "it", "of", "to", "me", "we", "your", "baby", "on", "in" }.contains (w)) ++en;
        }
    }
    const bool spanish = es > en;
    if (spanishOut) *spanishOut = spanish;
    juce::StringArray rawLines; rawLines.addLines (lyrics);
    int line = 0, stanza = 0;
    bool lastWasBlank = false;
    for (auto& l0 : rawLines)
    {
        const auto l = l0.trim();
        if (l.isEmpty() || l.startsWith ("["))
        {
            if (! out.empty() && ! lastWasBlank) { out.back().stanzaEnd = true; ++stanza; }
            lastWasBlank = true;
            continue;
        }
        lastWasBlank = false;
        juce::StringArray words; words.addTokens (l, " \t", "");
        for (auto& wRaw : words)
        {
            juce::String w = wRaw.retainCharacters (juce::CharPointer_UTF8 ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZáéíóúüñÁÉÍÓÚÜÑ'"));
            if (w.isEmpty()) continue;
            auto sy = spanish ? syllablesSpanish (w) : syllablesEnglish (w);
            // stress
            int stress = 0;
            if (spanish)
            {
                stress = -1;
                for (int i = 0; i < sy.size(); ++i) if (sy[i].containsAnyOf (juce::CharPointer_UTF8 ("áéíóú"))) stress = i;
                if (stress < 0)
                {
                    const auto lw = w.toLowerCase();
                    const auto last = lw.getLastCharacter();
                    stress = (isVowel (last, true) || last == 'n' || last == 's') ? juce::jmax (0, sy.size() - 2) : sy.size() - 1;
                }
            }
            else
            {
                static const juce::StringArray prefixes { "a", "be", "de", "re", "un", "ex", "in", "pre", "for", "with", "to", "a" };
                stress = sy.size() >= 2 && prefixes.contains (sy[0].toLowerCase()) ? 1 : sy.size() >= 4 ? sy.size() - 3 : 0;
            }
            const bool fw = sy.size() == 1 && functionWord (w);
            for (int i = 0; i < sy.size(); ++i)
            {
                Syllable s;
                s.text = sy[i] + (i + 1 < sy.size() ? "-" : "");
                s.stressed = i == stress && ! fw;
                s.wordStart = i == 0; s.wordEnd = i + 1 == sy.size();
                s.line = line; s.stanza = stanza;
                out.push_back (s);
            }
        }
        if (! out.empty() && out.back().line == line) out.back().lineEnd = true;
        ++line;
    }
    if (! out.empty()) out.back().stanzaEnd = true;
    return out;
}

}
