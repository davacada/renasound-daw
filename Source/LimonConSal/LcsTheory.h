#pragma once
#include <JuceHeader.h>

// =============================================================================
//  limón con sal. — music theory the engine shares
//
//  Pitch classes, scales, chord qualities and their names, parsing chord symbols,
//  chord templates for recognition, and voice-leading helpers.
// =============================================================================
namespace rs::lcs
{

enum class Quality { Major, Minor, Dom7, Maj7, Min7, Dim, Sus4, Power, None };

inline const char* qualitySuffix (Quality q)
{
    switch (q)
    {
        case Quality::Major: return ""; case Quality::Minor: return "m"; case Quality::Dom7: return "7"; case Quality::Maj7: return "maj7";
        case Quality::Min7: return "m7"; case Quality::Dim: return "dim"; case Quality::Sus4: return "sus4"; case Quality::Power: return "5";
        default: return "N";
    }
}

// intervals above the root (semitones)
inline std::vector<int> qualityIntervals (Quality q)
{
    switch (q)
    {
        case Quality::Major: return { 0, 4, 7 };   case Quality::Minor: return { 0, 3, 7 };
        case Quality::Dom7:  return { 0, 4, 7, 10 }; case Quality::Maj7: return { 0, 4, 7, 11 };
        case Quality::Min7:  return { 0, 3, 7, 10 }; case Quality::Dim: return { 0, 3, 6 };
        case Quality::Sus4:  return { 0, 5, 7 };   case Quality::Power: return { 0, 7 };
        default: return {};
    }
}

inline bool isMinorish (Quality q) { return q == Quality::Minor || q == Quality::Min7 || q == Quality::Dim; }

inline juce::String pcName (int pc, bool flats = false)
{
    static const char* sharp[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flat[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return (flats ? flat : sharp)[((pc % 12) + 12) % 12];
}

inline int mod12 (int x) { return ((x % 12) + 12) % 12; }

// colour tones written in a chord symbol (add9, maj9, m9, 6, 11, 13): the quality stays the core chord
enum ChordExt { extAdd9 = 1, extNinth = 2, extEleventh = 4, extThirteenth = 8, extSixth = 16 };

struct Chord
{
    int root = 0, bass = -1;            // pitch classes (bass -1 = the root)
    Quality quality = Quality::None;
    int ext = 0;                        // ChordExt bits, from a typed symbol (the listening hears the core chord)
    bool valid() const { return quality != Quality::None; }
    int bassPc() const { return bass >= 0 ? bass : root; }
    std::vector<int> pcs() const { std::vector<int> v; for (int i : qualityIntervals (quality)) v.push_back (mod12 (root + i)); return v; }
    // the core chord plus its written colours (9ths, 11ths, 13ths, 6ths)
    std::vector<int> colourPcs() const
    {
        auto v = pcs();
        if (ext & (extAdd9 | extNinth)) v.push_back (mod12 (root + 2));
        if (ext & extEleventh) v.push_back (mod12 (root + 5));
        if (ext & (extThirteenth | extSixth)) v.push_back (mod12 (root + 9));
        return v;
    }
    bool contains (int pc) const { for (int p : pcs()) if (p == mod12 (pc)) return true; return false; }
    bool containsColour (int pc) const { for (int p : colourPcs()) if (p == mod12 (pc)) return true; return false; }
    juce::String name (bool flats = false) const
    {
        if (! valid()) return "N";
        juce::String q = qualitySuffix (quality);
        if (ext & extNinth)
        {
            if (quality == Quality::Maj7) q = "maj9"; else if (quality == Quality::Min7) q = "m9"; else if (quality == Quality::Dom7) q = "9";
            else q << "add9";
        }
        if (ext & extSixth) q << "6";
        if (ext & extAdd9) q << "add9";
        if (ext & extEleventh) q << (quality == Quality::Min7 || quality == Quality::Dom7 ? "(11)" : "add11");
        if (ext & extThirteenth) q << "(13)";
        auto s = pcName (root, flats) + q;
        if (bass >= 0 && bass != root) s << "/" << pcName (bass, flats);
        return s;
    }
    bool operator== (const Chord& o) const { return root == o.root && quality == o.quality && bassPc() == o.bassPc() && ext == o.ext; }
};

// "Am7", "F#", "Bbmaj7/D", "Gsus4", "C5", "Edim" (anything else: invalid)
inline Chord parseChord (juce::String s)
{
    Chord c;
    s = s.trim();
    if (s.isEmpty() || s == "-" || s == "N") return c;
    static const char* names[] { "C", "D", "E", "F", "G", "A", "B" };
    static const int pcs[] { 0, 2, 4, 5, 7, 9, 11 };
    auto readNote = [&] (const juce::String& t, int& pos) -> int
    {
        if (pos >= t.length()) return -1;
        int pc = -1;
        for (int i = 0; i < 7; ++i) if (juce::CharacterFunctions::toUpperCase (t[pos]) == names[i][0]) pc = pcs[i];
        if (pc < 0) return -1;
        ++pos;
        while (pos < t.length() && (t[pos] == '#' || t[pos] == 'b')) { pc += t[pos] == '#' ? 1 : -1; ++pos; }
        return mod12 (pc);
    };
    int pos = 0;
    c.root = readNote (s, pos);
    if (c.root < 0) return {};
    auto rest = s.substring (pos);
    juce::String slash;
    if (rest.contains ("/")) { slash = rest.fromFirstOccurrenceOf ("/", false, false); rest = rest.upToFirstOccurrenceOf ("/", false, false); }
    // case matters for one thing: "M7" / "M9" is major
    if (rest.startsWith ("M7") || rest.startsWith ("M9")) rest = "maj" + rest.substring (1);
    rest = rest.toLowerCase();
    // colours first (they don't change the core chord)
    if (rest.contains ("add9") || rest.contains ("add2") || rest.contains ("(9)")) c.ext |= extAdd9;
    if (rest.startsWith ("maj9") || rest.startsWith ("ma9") || rest.startsWith ("m9") || rest.startsWith ("min9") || rest.startsWith ("9")
        || rest.startsWith ("maj13") || rest.startsWith ("m11") || rest.startsWith ("11") || rest.startsWith ("13") || rest.startsWith ("m13")) c.ext |= extNinth;
    if (rest.contains ("11")) c.ext |= extEleventh;
    if (rest.contains ("13")) c.ext |= extThirteenth;
    if ((rest.startsWith ("6") || rest.startsWith ("m6") || rest.contains ("69")) && ! rest.contains ("b6")) c.ext |= extSixth;
    if (rest.contains ("6/9") || rest.contains ("69")) c.ext |= extAdd9;
    if (rest.startsWith ("maj9") || rest.startsWith ("ma9") || rest.startsWith ("maj13")) rest = "maj7" + rest.substring (4);
    else if (rest.startsWith ("m9") || rest.startsWith ("min9") || rest.startsWith ("m11") || rest.startsWith ("m13")) rest = "m7";
    else if (rest.startsWith ("9") || rest.startsWith ("11") || rest.startsWith ("13")) rest = "7";
    else if (rest.startsWith ("add") || rest.startsWith ("6") || rest.startsWith ("2")) rest = "";
    else if (rest.startsWith ("m6")) rest = "m";
    if (rest.startsWith ("maj7") || rest.startsWith ("ma7") || rest == "m7+" ) c.quality = Quality::Maj7;
    else if (rest.startsWith ("m7") || rest.startsWith ("min7") || rest.startsWith ("-7")) c.quality = Quality::Min7;
    else if (rest.startsWith ("dim") || rest.startsWith ("o") || rest.startsWith ("m7b5")) c.quality = Quality::Dim;
    else if (rest.startsWith ("m") || rest.startsWith ("min") || rest.startsWith ("-")) c.quality = Quality::Minor;
    else if (rest.startsWith ("sus")) c.quality = Quality::Sus4;
    else if (rest.startsWith ("5")) c.quality = Quality::Power;
    else if (rest.startsWith ("7") || rest.startsWith ("9") || rest.startsWith ("13")) c.quality = Quality::Dom7;
    else c.quality = Quality::Major;
    if (slash.isNotEmpty()) { int p2 = 0; c.bass = readNote (slash, p2); }
    return c;
}

// ---- keys and scales ----
struct Key
{
    int tonic = 0;
    bool minor = false;
    std::array<int, 7> scale() const
    {
        static const int maj[] { 0, 2, 4, 5, 7, 9, 11 }, mnr[] { 0, 2, 3, 5, 7, 8, 10 };
        std::array<int, 7> s {};
        for (int i = 0; i < 7; ++i) s[(size_t) i] = mod12 (tonic + (minor ? mnr[i] : maj[i]));
        return s;
    }
    bool inScale (int pc) const { for (int p : scale()) if (p == mod12 (pc)) return true; return false; }
    juce::String name() const { return pcName (tonic, flatsPreferred()) + (minor ? " minor" : " major"); }
    bool flatsPreferred() const
    {
        static const bool majFlat[] { false, true, false, true, false, true, true, false, true, false, true, false };
        return majFlat[(size_t) (minor ? mod12 (tonic + 3) : tonic)];
    }
};

// the scale degree (0..6) of a pitch class in a key, or -1
inline int degreeOf (const Key& k, int pc) { auto s = k.scale(); for (int i = 0; i < 7; ++i) if (s[(size_t) i] == mod12 (pc)) return i; return -1; }

// nearest pitch to `near` (MIDI) with pitch class pc, kept inside lo..hi when possible
inline int nearestPitch (int pc, int near, int lo = 0, int hi = 127)
{
    int best = -1, bestD = 1000;
    for (int p = juce::jmax (0, lo); p <= juce::jmin (127, hi); ++p)
        if (mod12 (p) == mod12 (pc) && std::abs (p - near) < bestD) { bestD = std::abs (p - near); best = p; }
    if (best < 0) { best = near - mod12 (near) + mod12 (pc); while (best < lo) best += 12; while (best > hi) best -= 12; }
    return juce::jlimit (0, 127, best);
}

// the next scale tone above (dir > 0) or below a pitch
inline int scaleStep (const Key& k, int pitch, int dir)
{
    int p = pitch;
    for (int i = 0; i < 3; ++i) { p += dir > 0 ? 1 : -1; if (k.inScale (p)) return p; }
    return pitch + (dir > 0 ? 2 : -2);
}

// Krumhansl-Kessler key profiles
inline Key estimateKey (const std::array<double, 12>& chroma, float* confidence = nullptr)
{
    static const double maj[] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&chroma] (const double* prof, int shift)
    {
        double mx = 0, my = 0; for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) i]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) { const double x = chroma[(size_t) mod12 (i + shift)] - mx, y = prof[i] - my; sxy += x * y; sxx += x * x; syy += y * y; }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
    };
    double best = -2, second = -2; Key k;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            const double r = corr (m ? mnr : maj, t);
            if (r > best) { second = best; best = r; k.tonic = t; k.minor = m == 1; }
            else if (r > second) second = r;
        }
    if (confidence != nullptr) *confidence = (float) juce::jlimit (0.0, 1.0, (best - second) * 4.0 + juce::jmax (0.0, best) * 0.5);
    return k;
}

// diatonic chords of a key (triads), used as a prior for recognition and as material for composing
inline std::vector<Chord> diatonicChords (const Key& k)
{
    std::vector<Chord> out;
    const auto s = k.scale();
    for (int i = 0; i < 7; ++i)
    {
        const int r = s[(size_t) i], third = mod12 (s[(size_t) ((i + 2) % 7)] - r), fifth = mod12 (s[(size_t) ((i + 4) % 7)] - r);
        Chord c; c.root = r;
        c.quality = third == 4 && fifth == 7 ? Quality::Major : third == 3 && fifth == 7 ? Quality::Minor : Quality::Dim;
        out.push_back (c);
    }
    return out;
}

// ---- deterministic randomness (same seed, same performance) ----
class Rng
{
public:
    explicit Rng (juce::uint64 seed) : s (seed * 2862933555777941757ULL + 3037000493ULL) { if (s == 0) s = 88172645463325252ULL; }
    juce::uint64 next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    double uni() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }      // 0..1
    double range (double a, double b) { return a + (b - a) * uni(); }
    int below (int n) { return n <= 0 ? 0 : (int) (next() % (juce::uint64) n); }
    bool chance (double p) { return uni() < p; }
    double gauss() { double u = juce::jmax (1e-12, uni()), v = uni(); return std::sqrt (-2.0 * std::log (u)) * std::cos (juce::MathConstants<double>::twoPi * v); }
private:
    juce::uint64 s;
};

}
