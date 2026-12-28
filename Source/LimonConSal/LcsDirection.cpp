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

Direction readDirection (const juce::String& textIn)
{
    Direction d;
    const auto text = fold (textIn);
    if (text.trim().isEmpty()) return d;
    auto has = [&text] (std::initializer_list<const char*> ws) { for (auto* w : ws) if (text.contains (w)) return true; return false; };
    auto heard = [&d] (const juce::String& h) { d.heard.addIfNotAlreadyThere (h); };
    if (has ({ "sparse", "minimal", "simple", "few notes", "pocas notas", "sencill", "minimo", "less busy", "menos notas", "space between" })) { d.density -= 0.4f; heard ("sparser"); }
    if (has ({ "busy", "dense", "complex", "lots of notes", "muchas notas", "complej", "virtuos", "more notes", "mas notas" })) { d.density += 0.4f; heard ("busier"); }
    if (has ({ "high", "higher", "agud", "alto ", "bright register", "up an octave", "una octava arriba" })) { d.registerShift += 7; heard ("higher"); }
    if (has ({ "low", "lower", "deep", "grave", "bajo registro", "down an octave", "una octava abajo" })) { d.registerShift -= 7; heard ("lower"); }
    if (has ({ "staccato", "short notes", "notas cortas", "choppy", "punchy", "cortad" })) { d.articulation -= 0.6f; heard ("short notes"); }
    if (has ({ "legato", "smooth", "flowing", "long notes", "notas largas", "ligad", "suave y largo", "sustained" })) { d.articulation += 0.6f; heard ("legato"); }
    if (has ({ "soft", "quiet", "gentle", "delicate", "suave", "bajito", "delicad" })) { d.dynamics -= 0.5f; heard ("softer"); }
    if (has ({ "loud", "strong", "powerful", "aggressive", "fuerte", "potente", "agresiv" })) { d.dynamics += 0.5f; heard ("stronger"); }
    if (has ({ "dark", "sad", "moody", "triste", "oscur", "melanc" })) { d.brightness -= 0.6f; heard ("darker"); }
    if (has ({ "bright", "happy", "uplifting", "alegre", "brillante", "feliz", "luminos" })) { d.brightness += 0.6f; heard ("brighter"); }
    if (has ({ "tense", "tension", "dissonan", "jazzy", "chromatic", "cromatic", "tenso" })) { d.tension += 0.5f; heard ("more tension"); }
    if (has ({ "syncopat", "sincop", "off-beat", "offbeat", "contratiempo", "funky" })) { d.syncopation += 0.5f; heard ("syncopated"); }
    if (has ({ "on the beat", "straight", "a tiempo", "recto", "cuadrad" })) { d.syncopation -= 0.4f; d.swing = -1; heard ("straight"); }
    if (has ({ "swing", "shuffle", "swung" })) { d.swing = 1; heard ("swung"); }
    if (has ({ "build", "grow", "crescendo", "rise", "crece", "sube", "va creciendo" })) { d.build += 0.7f; heard ("builds"); }
    if (has ({ "fade", "calm down", "wind down", "diminuendo", "se apaga", "baja la energia", "relaja" })) { d.build -= 0.7f; heard ("winds down"); }
    if (has ({ "answer the vocal", "respond", "call and response", "between the vocal", "around the vocal", "responde", "pregunta y respuesta", "entre la voz", "fill the gaps", "rellen" }))
    { d.answerVocal = true; heard ("answers the vocal"); }
    // styles
    struct S { const char* w; const char* id; };
    const S styles[] { { "cumbia", "latin" }, { "salsa", "latin" }, { "latin", "latin" }, { "bachata", "latin" }, { "reggaeton", "reggaeton" }, { "dembow", "reggaeton" },
                       { "perreo", "reggaeton" }, { "pop", "pop" }, { "house", "electronic" }, { "techno", "electronic" }, { "edm", "electronic" }, { "electronic", "electronic" },
                       { "hip hop", "hiphop" }, { "hip-hop", "hiphop" }, { "trap", "hiphop" }, { "rap", "hiphop" }, { "rock", "rock" }, { "punk", "rock" }, { "jazz", "jazz" },
                       { "bossa", "jazz" }, { "folk", "folk" }, { "acoustic", "folk" }, { "ballad", "folk" }, { "balada", "folk" }, { "cinematic", "cinematic" }, { "film", "cinematic" },
                       { "orchestral", "cinematic" }, { "epic", "cinematic" } };
    for (auto& st : styles) if (text.contains (st.w)) { d.style = st.id; heard (juce::String (st.w) + " style"); break; }
    // parts and instruments named
    struct P { const char* w; const char* part; };
    const P parts[] { { "bassline", "bass" }, { "bass line", "bass" }, { "linea de bajo", "bass" }, { "bajo", "bass" }, { "bass", "bass" }, { "chords", "chords" }, { "acordes", "chords" },
                      { "comping", "chords" }, { "pad", "pad" }, { "colchon", "pad" }, { "arpeggio", "arp" }, { "arpegio", "arp" }, { "counter melody", "counter" },
                      { "countermelody", "counter" }, { "contramelodia", "counter" }, { "melody", "melody" }, { "melodia", "melody" }, { "riff", "melody" }, { "hook", "melody" },
                      { "drums", "drums" }, { "beat", "drums" }, { "bateria", "drums" }, { "percussion", "drums" } };
    for (auto& p : parts) if (text.contains (p.w)) { d.part = p.part; heard (juce::String (p.part) + " part"); break; }
    struct I { const char* w; const char* id; };
    const I insts[] { { "muted trumpet", "mutedtrumpet" }, { "trompeta con sordina", "mutedtrumpet" }, { "trumpet", "trumpet" }, { "trompeta", "trumpet" }, { "trombone", "trombone" },
                      { "trombon", "trombone" }, { "sax", "sax" }, { "organ", "organ" }, { "organo", "organ" }, { "rhodes", "epiano" }, { "electric piano", "epiano" }, { "piano electrico", "epiano" },
                      { "e-piano", "epiano" }, { "epiano", "epiano" }, { "piano", "piano" }, { "marimba", "marimba" },
                      { "strings", "twin" }, { "cuerdas", "twin" }, { "synth lead", "rave" }, { "pluck", "rave" }, { "acid", "acid" }, { "808", "acid" }, { "glide", "ribbon" } };
    for (auto& i : insts) if (text.contains (i.w)) { d.instrument = i.id; heard (juce::String (i.id)); break; }
    // an emotional journey: "starts tender ... then joyful ... ends dark" (Spanish too)
    {
        juce::StringArray chunks;
        auto t = text.replace (" then ", "|").replace (" luego ", "|").replace (" despues ", "|").replace (" and ends ", "|").replace (" y termina ", "|")
                     .replace (" until ", "|").replace (" hasta ", "|").replace (" into ", "|").replace (" -> ", "|").replace (" to the end ", "|");
        chunks.addTokens (t, "|", "");
        std::vector<Emotion> found;
        for (auto& c : chunks)
        {
            Emotion e; bool any = false;
            for (auto* n : { "tender", "melancholic", "hopeful", "joyful", "intense", "dark", "dreamy", "romantic", "angry", "playful", "nostalgic", "epic" })
                if (c.contains (n)) { e = emotionByName (n); any = true; break; }
            if (! any) { bool f = false; e = emotionOfText (c, &f); any = f; }
            if (! any)
            {
                if (c.contains ("calm") || c.contains ("tranquil") || c.contains ("quiet") || c.contains ("suave")) { e = emotionByName ("tender"); any = true; }
                else if (c.contains ("explo") || c.contains ("big") || c.contains ("energ") || c.contains ("full")) { e = emotionByName ("epic"); any = true; }
            }
            if (any) found.push_back (e);
        }
        if (found.size() >= 2)
        {
            for (size_t i = 0; i < found.size(); ++i) d.arc.push_back ({ (float) i / (float) (found.size() - 1), found[i] });
            juce::StringArray names; for (auto& e : found) names.add (e.name);
            heard ("a journey: " + names.joinIntoString (" > "));
        }
        else if (found.size() == 1) { d.arc.push_back ({ 0.0f, found[0] }); heard ("feels " + found[0].name); }
    }
    d.density = juce::jlimit (-1.0f, 1.0f, d.density); d.dynamics = juce::jlimit (-1.0f, 1.0f, d.dynamics);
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
