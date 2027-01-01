#include "GearKit.h"

namespace rs::gear
{

namespace
{
    using E = Enclosure;
    using M = Material;
    using L = Logo;
    using K = KnobStyle;
    juce::Colour C (juce::uint32 c) { return juce::Colour (c); }

    // ---- every device's hardware ----
    const std::map<juce::String, Spec>& table()
    {
        static const std::map<juce::String, Spec> t {
            // EQ & tone
            { "eq",          { E::Rack,     M::BrushedAlu, C (0xffc9ccd0), C (0xff1b2a44), C (0xff2f7bd8), L::Silkscreen, "EQ", "FIVE BAND  /  DRAG THE POINTS", K::Skirted } },
            { "dyneq",       { E::Rack,     M::Own,        C (0xff222222), C (0xffe8eef5), C (0xff4fd0ff), L::Silkscreen, "", "", K::Fluted, true } },
            { "tubeeq",      { E::Rack,     M::Own,        C (0xff3d4a3f), C (0xfff2e6c4), C (0xfff2e6c4), L::Silkscreen, "", "", K::Vintage, true } },
            { "coloreq",     { E::Rack,     M::Own,        C (0xff2b2f36), C (0xfff6f1e8), C (0xfff6f1e8), L::Silkscreen, "", "", K::Glossy, true } },
            // dynamics
            { "compressor",  { E::Rack,     M::Anodized,   C (0xff151517), C (0xfff1f1f1), C (0xffd9d9d9), L::Badge,      "COMPRESSOR", "FEED-FORWARD  /  RMS", K::Fluted } },
            { "buscomp",     { E::Rack,     M::Hammertone, C (0xff55626f), C (0xfff1f4f7), C (0xffb8ff5a), L::Silkscreen, "BUS COMPRESSOR", "GLUE  /  PEAK + BODY", K::Skirted } },
            { "limiter",     { E::Rack,     M::Paint,      C (0xff7d1418), C (0xfffff3f0), C (0xffffffff), L::Stencil,    "LIMITER", "NOTHING GETS PAST THE CEILING", K::ColourCap } },
            { "multiband",   { E::Rack,     M::BrushedAlu, C (0xff6e737a), C (0xfff0f4f8), C (0xff59d0ff), L::Silkscreen, "MULTIBAND COMPRESSOR", "LOW  /  MID  /  HIGH", K::Skirted } },
            { "punch",       { E::Module,   M::Own,        C (0xffe9eae6), C (0xff1d2b2a), C (0xff00a08a), L::Silkscreen, "", "", K::ColourCap, true } },
            { "noisegate",   { E::Stompbox, M::Own,        C (0xff2a2a2a), C (0xffffd400), C (0xffffd400), L::Stencil,    "", "", K::Chrome, true } },
            // vocal
            { "deesser",     { E::Rack,     M::Enamel,     C (0xffeef0f2), C (0xff1b2130), C (0xff2f6bff), L::Silkscreen, "DE-ESSER", "SOFTER  S  AND  T", K::ColourCap } },
            { "autotune",    { E::Rack,     M::Anodized,   C (0xff121418), C (0xffe8f7ff), C (0xff36d1ff), L::Pixel,      "AUTO-TUNE", "LIVE PITCH CORRECTION", K::Fluted } },
            { "voiceclean",  { E::Rack,     M::Paint,      C (0xff1d3b3a), C (0xffe6fff8), C (0xff3ee0b4), L::Badge,      "VOICE CLEANER", "NOISE  /  ROOM  /  VOICE", K::Skirted } },
            { "vocalremove", { E::Desktop,  M::Plastic,    C (0xff3a2140), C (0xfffbe9f6), C (0xffff7ad9), L::Silkscreen, "VOCAL REMOVER", "TAKES OUT WHAT'S IN THE MIDDLE", K::ColourCap } },
            // space
            { "reverb",      { E::Rack,     M::Paint,      C (0xff2a2350), C (0xffece6ff), C (0xffb39dff), L::Chrome,     "Reverb", "THE SPACE AROUND YOUR SOUND", K::Fluted } },
            { "delay",       { E::TapeBox,  M::Enamel,     C (0xffe9dcc0), C (0xff3a2416), C (0xffb3471d), L::Script,     "Tape Delay", "ECHOES IN TIME", K::ChickenHead } },
            { "dubdelay",    { E::TapeBox,  M::Own,        C (0xff1f2a1c), C (0xfff2d27a), C (0xfff2d27a), L::Dymo,       "", "", K::Vintage, true } },
            { "shimmer",     { E::Desktop,  M::Glass,      C (0xff1c1846), C (0xffeeeaff), C (0xffa18cff), L::Chrome,     "Shimmer", "A SPACE THAT RISES", K::Glossy } },
            { "widener",     { E::Module,   M::Own,        C (0xff120d22), C (0xffffffff), C (0xffff4fd8), L::Silkscreen, "", "", K::ColourCap, true } },
            // modulation
            { "chorus",      { E::Stompbox, M::Paint,      C (0xff86cde8), C (0xff102a3a), C (0xff1666a8), L::Script,     "Chorus", "MANY VOICES FROM ONE", K::Chrome } },
            { "phaser",      { E::Stompbox, M::Paint,      C (0xffe9752b), C (0xff1c0f06), C (0xff1c0f06), L::Stencil,    "PHASER", "SWEEPING NOTCHES", K::Chrome } },
            { "rotary",      { E::Cabinet,  M::Own,        C (0xff6b3f22), C (0xfff3e7cf), C (0xffe0a25a), L::Script,     "", "", K::ChickenHead, true } },
            { "ringmod",     { E::Module,   M::Anodized,   C (0xff101211), C (0xffe9ffe9), C (0xff4cff9a), L::Silkscreen, "RING MOD", "METAL  /  BELLS  /  ROBOTS", K::ColourCap } },
            { "gater",       { E::Desktop,  M::Plastic,    C (0xff24272a), C (0xffd8ffe4), C (0xff39ff88), L::Pixel,      "GATER", "TEMPO-SYNCED RHYTHM", K::ColourCap } },
            { "flanger",     { E::Stompbox, M::Sparkle,    C (0xff4a2a86), C (0xfff3eaff), C (0xffc9a8ff), L::Chrome,     "Flanger", "THE JET WHOOSH", K::Chrome } },
            { "autofilter",  { E::Stompbox, M::Paint,      C (0xff1d1a18), C (0xffffd29e), C (0xffff9c3a), L::Script,     "Auto Wah", "SWEEPS, WAH AND MOVEMENT", K::ChickenHead } },
            { "glitch",      { E::Desktop,  M::Plastic,    C (0xff2d2b33), C (0xfff4ecff), C (0xffff2bd6), L::Pixel,      "GLITCH", "STUTTER  REVERSE  TAPE STOP  CHOP", K::ColourCap } },
            // character
            { "amp",         { E::Amp,      M::Own,        C (0xff1b1a18), C (0xfff3ead2), C (0xffb2232a), L::Script,     "", "", K::ChickenHead, true } },
            { "distortion",  { E::Stompbox, M::Paint,      C (0xffb8211c), C (0xfffff6f0), C (0xffffffff), L::Stencil,    "DISTORTION", "DRIVE  /  FUZZ  /  FOLD  /  CRUSH", K::Chrome } },
            { "bitcrusher",  { E::Desktop,  M::Plastic,    C (0xffd6cdb5), C (0xff2b2418), C (0xffd6338f), L::Pixel,      "", "", K::ColourCap, true } },
            { "subbass",     { E::Rack,     M::Anodized,   C (0xff181231), C (0xffece6ff), C (0xff7b5cff), L::Badge,      "SUB BASS", "AN OCTAVE BELOW", K::Glossy } },
            // guitar & bass
            { "tremolo",     { E::Stompbox, M::Paint,      C (0xff2b6e4f), C (0xfff4f0dc), C (0xffffe08a), L::Script,     "Tremolo", "PULSE AND THROB", K::Chrome } },
            { "vibe",        { E::Stompbox, M::Sparkle,    C (0xff6a1b5c), C (0xffffe6f6), C (0xffff9de0), L::Chrome,     "Vibe", "PHOTOCELL CHORUS / VIBRATO", K::Chrome } },
            { "octaver",     { E::Stompbox, M::Hammertone, C (0xff3b4a5c), C (0xffeaf2ff), C (0xff7fd0ff), L::Stencil,    "OCTAVER", "TWO BELOW, ONE ABOVE", K::Skirted } },
            { "pitchpedal",  { E::Stompbox, M::Paint,      C (0xff1e5bd8), C (0xffffffff), C (0xffff4040), L::Badge,      "PITCH SHIFTER", "BEND  /  HARMONY  /  DETUNE", K::ColourCap } },
            { "spring",      { E::Stompbox, M::Enamel,     C (0xfff0e6cc), C (0xff3a2a1a), C (0xffc0392b), L::Script,     "Spring Reverb", "DRIP  /  DWELL  /  TWANG", K::ChickenHead } },
            { "sustainer",   { E::Stompbox, M::Paint,      C (0xff2a63b8), C (0xffffffff), C (0xffffd34a), L::Stencil,    "SUSTAINER", "SQUEEZE AND SUSTAIN", K::Chrome } },
            { "acoustic",    { E::Stompbox, M::Wood,       C (0xff9a6a3a), C (0xfff7ecd8), C (0xffffd38a), L::Script,     "Acoustic", "ELECTRIC TO ACOUSTIC", K::Vintage } },
            { "bassdriver",  { E::Stompbox, M::Anodized,   C (0xff151515), C (0xffe9e9e9), C (0xffff6a2a), L::Badge,      "BASS DRIVER", "DI  /  DRIVE  /  BLEND", K::Skirted } },
            { "analogdelay", { E::Stompbox, M::Sparkle,    C (0xff1b3a5a), C (0xffe8f4ff), C (0xff6fe3ff), L::Chrome,     "Analog Delay", "DARK REPEATS, WARM WOBBLE", K::Chrome } },
            { "swell",       { E::Stompbox, M::Paint,      C (0xfff2c94c), C (0xff2a2410), C (0xffe0482a), L::Script,     "Swell", "VIOLIN-LIKE FADE-INS", K::ChickenHead } },
            { "guitareq",    { E::Stompbox, M::BrushedAlu, C (0xffc9ccd0), C (0xff1b1b1b), C (0xffff3d3d), L::Silkscreen, "GRAPHIC EQ", "SEVEN BANDS FOR GUITAR", K::Skirted } },
            // utility
            { "tuner",       { E::Handheld, M::Plastic,    C (0xff1b1e1c), C (0xffe8f5ec), C (0xff46f28a), L::Silkscreen, "TUNER", "PLAY ONE NOTE", K::Minimal } },
            { "boom",        { E::Desktop,  M::Own,        C (0xfffafafa), C (0xff111111), C (0xffe8402a), L::Silkscreen, "", "", K::Minimal, true } },
            { "analyzer",    { E::Lab,      M::LabBeige,   C (0xffd3cab3), C (0xff2a2620), C (0xff1f7a6b), L::Badge,      "SPECTRUM ANALYSER", "EVERY FREQUENCY, LIVE", K::Fluted } },
            // instruments
            { "synth",       { E::Wedge,    M::Own,        C (0xff0e0f12), C (0xffeceff4), C (0xffff6b5b), L::Silkscreen, "", "", K::Neon, true } },
            { "organ",       { E::Wedge,    M::Own,        C (0xff4a2a17), C (0xfff0e6d8), C (0xffe0a25a), L::Script,     "", "", K::ChickenHead, true } },
            { "epiano",      { E::Amp,      M::Own,        C (0xff3a1714), C (0xfff4e9d8), C (0xffd8524a), L::Script,     "", "", K::Vintage, true } },
            { "prism",       { E::Wedge,    M::Glass,      C (0xff0c2630), C (0xffdff7ff), C (0xff7fe8ff), L::Chrome,     "Prism", "WAVE DESIGNER  /  FOUR PARTIALS", K::Glossy } },
            { "twin",        { E::Wedge,    M::Hammertone, C (0xff2a2622), C (0xfff2e3c6), C (0xffff9a3c), L::Badge,      "TWIN 80", "TWO LAYERS  /  ANALOG POLY", K::Vintage } },
            { "nightshift",  { E::Desktop,  M::Anodized,   C (0xff0b1024), C (0xffbcd6ff), C (0xff3d7bff), L::Chrome,     "Nightshift", "ARPEGGIO  /  STEP FILTER  /  FX", K::Neon } },
            { "sketch",      { E::Desktop,  M::Plastic,    C (0xffe9e4d6), C (0xff2a2a2a), C (0xff2f6bff), L::Script,     "Sketch", "THREE DRAWN OSCILLATORS", K::ColourCap } },
            { "rave",        { E::Wedge,    M::BrushedAlu, C (0xffd9dde3), C (0xff15233a), C (0xff2f8cff), L::Stencil,    "RAVE", "SUPERSAW  /  FM  /  FX RACK", K::Skirted } },
            { "ribbon",      { E::Desktop,  M::Anodized,   C (0xff160d2c), C (0xffe9e2ff), C (0xffff5d8f), L::Script,     "Ribbon", "CHORDS THAT GLIDE", K::Glossy } },
            { "trombone",    { E::Desktop,  M::Hammertone, C (0xff3a2410), C (0xfff6e2b8), C (0xffffb63a), L::Script,     "Trombone", "SLIDE  /  SCOOP  /  FALL", K::Vintage } },
            { "trumpet",     { E::Desktop,  M::Enamel,     C (0xff7a1f16), C (0xfffff1d6), C (0xffffd04a), L::Script,     "Trumpet", "BRIGHT  /  OPEN  /  SINGING", K::Chrome } },
            { "mutedtrumpet",{ E::Desktop,  M::Anodized,   C (0xff10202a), C (0xffd8ecf4), C (0xff6fd3ff), L::Script,     "Muted Trumpet", "HARMON  /  CUP  /  PLUNGER", K::Glossy } },
            { "sax",         { E::Desktop,  M::Sparkle,    C (0xff2a1630), C (0xfff3e4ff), C (0xffe8b04a), L::Script,     "Sax", "BREATH  /  REED  /  GROWL", K::Vintage } },
            { "patchbay",    { E::Module,   M::EuroAlu,    C (0xffcfd3d6), C (0xff141414), C (0xffff4f3a), L::Silkscreen, "PATCHBAY", "SEMI-MODULAR  /  SIX PATCH CABLES", K::Fluted } },
            { "acid",        { E::Desktop,  M::Own,        C (0xffc3c7cc), C (0xffc6ff3d), C (0xffc6ff3d), L::Silkscreen, "", "", K::Neon, true } },
            { "kick",        { E::Module,   M::Own,        C (0xff1c1f36), C (0xffffd36b), C (0xffff3d7f), L::Silkscreen, "", "", K::Glossy, true } },
            { "vocoder",     { E::Rack,     M::Own,        C (0xff101113), C (0xffffb13b), C (0xffffb13b), L::Silkscreen, "", "", K::Vintage, true } },
            { "sampler",     { E::Desktop,  M::Own,        C (0xff8f8d86), C (0xff9dffcf), C (0xff3fe0a0), L::Silkscreen, "", "", K::Glossy, true } },
            { "multisampler",{ E::Rack,     M::Own,        C (0xff1d2230), C (0xffffd27a), C (0xff5fb4ff), L::Silkscreen, "", "", K::Glossy, true } },
            { "drums",       { E::Desktop,  M::Own,        C (0xff2a2824), C (0xffeeeeee), C (0xffff6a3d), L::Silkscreen, "", "", K::Glossy, true } },
            { "multisamplerpanel", { E::None, M::Own } } };
        return t;
    }

    bool isLight (juce::Colour c) { return c.getPerceivedBrightness() > 0.55f; }

    // ---- textures (deterministic) ----
    void brushed (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour base, float strength, int seed)
    {
        juce::ColourGradient grad (base.brighter (0.12f), 0, (float) r.getY(), base.darker (0.15f), 0, (float) r.getBottom(), false);
        grad.addColour (0.5, base);
        g.setGradientFill (grad);
        g.fillRect (r);
        juce::Random rnd (seed);
        for (int y = r.getY(); y < r.getBottom(); ++y)
        {
            const float v = rnd.nextFloat();
            g.setColour ((v > 0.5f ? juce::Colours::white : juce::Colours::black).withAlpha (strength * (0.3f + 0.7f * rnd.nextFloat())));
            const float x0 = (float) r.getX() + rnd.nextFloat() * r.getWidth() * 0.3f;
            g.drawHorizontalLine (y, x0, x0 + r.getWidth() * (0.4f + 0.6f * rnd.nextFloat()));
        }
    }
    void speckle (juce::Graphics& g, juce::Rectangle<int> r, float density, float alpha, int seed, juce::Colour light = juce::Colours::white, juce::Colour dark = juce::Colours::black, float size = 1.2f)
    {
        juce::Random rnd (seed);
        const int n = (int) (r.getWidth() * r.getHeight() * density);
        for (int i = 0; i < n; ++i)
        {
            g.setColour ((rnd.nextBool() ? light : dark).withAlpha (alpha * rnd.nextFloat()));
            g.fillRect ((float) r.getX() + rnd.nextFloat() * r.getWidth(), (float) r.getY() + rnd.nextFloat() * r.getHeight(), size, size);
        }
    }
    void hammertone (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour base, int seed)
    {
        g.setColour (base); g.fillRect (r);
        juce::Random rnd (seed);
        const int n = r.getWidth() * r.getHeight() / 90;
        for (int i = 0; i < n; ++i)
        {
            const float rad = 2.0f + rnd.nextFloat() * 5.0f;
            const float x = (float) r.getX() + rnd.nextFloat() * r.getWidth(), y = (float) r.getY() + rnd.nextFloat() * r.getHeight();
            g.setColour ((rnd.nextBool() ? base.brighter (0.25f) : base.darker (0.25f)).withAlpha (0.25f));
            g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
        }
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.08f), 0, (float) r.getY(), juce::Colours::black.withAlpha (0.15f), 0, (float) r.getBottom(), false);
        g.setGradientFill (sheen); g.fillRect (r);
    }
    void woodGrain (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour base, int seed, bool vertical)
    {
        g.setColour (base); g.fillRect (r);
        juce::Random rnd (seed);
        const int lines = (vertical ? r.getWidth() : r.getHeight()) / 3;
        for (int i = 0; i < lines; ++i)
        {
            juce::Path p;
            const float off = (float) i * 3.0f + rnd.nextFloat() * 2.0f;
            const float wob = 1.0f + rnd.nextFloat() * 4.0f, freq = 0.004f + rnd.nextFloat() * 0.01f, ph = rnd.nextFloat() * 6.0f;
            const int len = vertical ? r.getHeight() : r.getWidth();
            for (int t = 0; t <= len; t += 6)
            {
                const float d = off + wob * std::sin (ph + t * freq) + 1.5f * std::sin (ph * 2 + t * freq * 3.1f);
                const float x = vertical ? (float) r.getX() + d : (float) r.getX() + t;
                const float y = vertical ? (float) r.getY() + t : (float) r.getY() + d;
                if (t == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour ((rnd.nextFloat() < 0.6f ? base.darker (0.5f) : base.brighter (0.3f)).withAlpha (0.12f + rnd.nextFloat() * 0.2f));
            g.strokePath (p, juce::PathStrokeType (0.6f + rnd.nextFloat() * 1.4f));
        }
        juce::ColourGradient lac (juce::Colours::white.withAlpha (0.1f), (float) r.getX(), (float) r.getY(), juce::Colours::black.withAlpha (0.25f), (float) r.getRight(), (float) r.getBottom(), false);
        g.setGradientFill (lac); g.fillRect (r);
    }
    void tolex (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour base, int seed)
    {
        g.setColour (base); g.fillRect (r);
        juce::Random rnd (seed);
        for (int y = r.getY(); y < r.getBottom(); y += 3)
            for (int x = r.getX() + (y / 3 % 2) * 2; x < r.getRight(); x += 4)
            {
                g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f + 0.06f * rnd.nextFloat()));
                g.fillRect ((float) x, (float) y, 2.0f, 1.5f);
            }
    }

    // ---- logos ----
    juce::Font sans (float size, bool bold = true) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
    juce::Font serif (float size) { return juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), size, juce::Font::bold | juce::Font::italic)); }

    void drawSub (juce::Graphics& g, juce::Rectangle<float> area, float x, const Spec& s)
    {
        if (s.sub.isEmpty()) return;
        g.setFont (theme::font (10.0f, true).withExtraKerningFactor (0.06f));
        g.setColour (s.ink.withAlpha (0.72f));
        g.drawText (s.sub, area.withTrimmedLeft (x - area.getX() + 14), juce::Justification::centredLeft);
    }

    void logo (juce::Graphics& g, juce::Rectangle<float> a, const Spec& s)
    {
        switch (s.logo)
        {
            case Logo::Silkscreen:
            {
                const auto f = sans (22.0f).withExtraKerningFactor (0.14f);
                g.setFont (f); g.setColour (s.ink);
                g.drawText (s.name, a, juce::Justification::centredLeft);
                const float w = juce::GlyphArrangement::getStringWidth (f, s.name);
                g.setColour (s.accent);
                g.fillRect (a.getX(), a.getBottom() - 1, juce::jmin (w, 60.0f), 2.0f);
                drawSub (g, a, a.getX() + w, s);
                break;
            }
            case Logo::Script:
            {
                const auto f = serif (30.0f);
                g.setFont (f);
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.drawText (s.name, a.translated (1.5f, 1.5f).expanded (0, 6), juce::Justification::centredLeft);
                g.setColour (s.ink);
                g.drawText (s.name, a.expanded (0, 6), juce::Justification::centredLeft);
                drawSub (g, a, a.getX() + juce::GlyphArrangement::getStringWidth (f, s.name), s);
                break;
            }
            case Logo::Stencil:
            {
                const auto f = sans (25.0f).withExtraKerningFactor (0.06f).withHorizontalScale (0.92f);
                const float w = juce::GlyphArrangement::getStringWidth (f, s.name) + 20;
                auto plate = juce::Rectangle<float> (a.getX(), a.getY() - 2, w, a.getHeight() + 4);
                g.setColour (s.ink);
                g.fillRect (plate);
                g.setColour (s.body);
                g.setFont (f);
                g.drawText (s.name, plate, juce::Justification::centred);
                // the stencil bridges
                g.setColour (s.ink);
                for (float x = plate.getX() + 14; x < plate.getRight() - 6; x += 23) g.fillRect (x, plate.getCentreY() - 1, 2.0f, 2.0f);
                drawSub (g, a, plate.getRight(), s);
                break;
            }
            case Logo::Chrome:
            {
                const auto f = serif (34.0f);
                juce::GlyphArrangement ga;
                ga.addLineOfText (f, s.name, a.getX(), a.getCentreY() + 11);
                juce::Path p; ga.createPath (p);
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.fillPath (p, juce::AffineTransform::translation (1.5f, 2.0f));
                juce::ColourGradient chrome (juce::Colour (0xfffdfdff), 0, a.getY(), juce::Colour (0xff5b6170), 0, a.getBottom() + 6, false);
                chrome.addColour (0.48, juce::Colour (0xffc7ccd8));
                chrome.addColour (0.52, juce::Colour (0xff6f7584));
                chrome.addColour (0.8, juce::Colour (0xffdfe4ee));
                g.setGradientFill (chrome);
                g.fillPath (p);
                g.setColour (s.accent.withAlpha (0.6f));
                g.strokePath (p, juce::PathStrokeType (0.7f));
                drawSub (g, a, a.getX() + juce::GlyphArrangement::getStringWidth (f, s.name), s);
                break;
            }
            case Logo::Badge:
            {
                const auto f = sans (16.0f).withExtraKerningFactor (0.18f);
                const float w = juce::GlyphArrangement::getStringWidth (f, s.name) + 46;
                auto plate = juce::Rectangle<float> (a.getX(), a.getY() - 1, w, a.getHeight() + 2);
                juce::ColourGradient metal (juce::Colour (0xffe8e9ea), 0, plate.getY(), juce::Colour (0xff8d9196), 0, plate.getBottom(), false);
                g.setGradientFill (metal);
                g.fillRoundedRectangle (plate, 4.0f);
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.drawRoundedRectangle (plate, 4.0f, 1.0f);
                screw (g, { plate.getX() + 11, plate.getCentreY() }, 9.0f);
                screw (g, { plate.getRight() - 11, plate.getCentreY() }, 9.0f, 1.9f);
                g.setFont (f);
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.drawText (s.name, plate.translated (0, 1), juce::Justification::centred);
                g.setColour (juce::Colour (0xff1f2226));
                g.drawText (s.name, plate, juce::Justification::centred);
                drawSub (g, a, plate.getRight(), s);
                break;
            }
            case Logo::Dymo:
            {
                const auto f = sans (16.0f).withExtraKerningFactor (0.12f);
                const float w = juce::GlyphArrangement::getStringWidth (f, s.name) + 24;
                g.saveState();
                g.addTransform (juce::AffineTransform::rotation (-0.02f, a.getX(), a.getCentreY()));
                auto tape = juce::Rectangle<float> (a.getX(), a.getCentreY() - 12, w, 24);
                g.setColour (juce::Colour (0xffc22424)); g.fillRoundedRectangle (tape, 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.2f)); g.drawHorizontalLine ((int) tape.getBottom() - 2, tape.getX(), tape.getRight());
                g.setFont (f); g.setColour (juce::Colours::white);
                g.drawText (s.name, tape, juce::Justification::centred);
                g.restoreState();
                drawSub (g, a, a.getX() + w, s);
                break;
            }
            case Logo::Pixel:
            {
                const auto f = juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 20.0f, juce::Font::bold));
                const float w = juce::GlyphArrangement::getStringWidth (f, s.name) + 26;
                auto lcd = juce::Rectangle<float> (a.getX(), a.getY() - 2, w, a.getHeight() + 4);
                g.setColour (juce::Colour (0xff0b0f0a)); g.fillRoundedRectangle (lcd.expanded (2), 4.0f);
                g.setColour (s.accent.withAlpha (0.12f)); g.fillRoundedRectangle (lcd, 3.0f);
                g.setFont (f);
                g.setColour (s.accent.withAlpha (0.35f));
                g.drawText (s.name, lcd.translated (0, 0.5f).expanded (1, 0), juce::Justification::centred);
                g.setColour (s.accent);
                g.drawText (s.name, lcd, juce::Justification::centred);
                // the LCD's dot grid
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                for (float x = lcd.getX(); x < lcd.getRight(); x += 2.0f) g.drawVerticalLine ((int) x, lcd.getY(), lcd.getBottom());
                drawSub (g, a, lcd.getRight(), s);
                break;
            }
        }
    }

    // ---- the panel, cached by device and size ----
    juce::Image renderPanel (const Spec& s, int w, int h, const juce::String& id)
    {
        juce::Image img (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), true);
        juce::Graphics g (img);
        const juce::Rectangle<int> r (0, 0, w, h);
        const int seed = id.hashCode();
        switch (s.material)
        {
            case M::BrushedAlu: brushed (g, r, s.body, 0.07f, seed); break;
            case M::Anodized:
                brushed (g, r, s.body, 0.035f, seed);
                break;
            case M::Paint:
            {
                juce::ColourGradient grad (s.body.brighter (0.1f), 0, 0, s.body.darker (0.25f), (float) w * 0.3f, (float) h, false);
                g.setGradientFill (grad); g.fillRect (r);
                speckle (g, r, 0.25f, 0.06f, seed);
                break;
            }
            case M::Sparkle:
            {
                juce::ColourGradient grad (s.body.brighter (0.2f), 0, 0, s.body.darker (0.35f), (float) w * 0.4f, (float) h, false);
                g.setGradientFill (grad); g.fillRect (r);
                speckle (g, r, 0.08f, 0.55f, seed, juce::Colours::white, s.body.brighter (0.8f), 1.4f);
                break;
            }
            case M::Enamel:
            {
                juce::ColourGradient grad (s.body.brighter (0.06f), 0, 0, s.body.darker (0.1f), 0, (float) h, false);
                g.setGradientFill (grad); g.fillRect (r);
                speckle (g, r, 0.1f, 0.04f, seed);
                g.setColour (juce::Colours::white.withAlpha (0.18f));
                g.fillRect (0, 0, w, 2);
                break;
            }
            case M::Hammertone: hammertone (g, r, s.body, seed); break;
            case M::Plastic:
            {
                juce::ColourGradient grad (s.body.brighter (0.08f), 0, 0, s.body.darker (0.12f), 0, (float) h, false);
                g.setGradientFill (grad); g.fillRect (r);
                speckle (g, r, 0.35f, 0.05f, seed, juce::Colours::white, juce::Colours::black, 1.0f);
                break;
            }
            case M::LabBeige:
            {
                g.setColour (s.body); g.fillRect (r);
                speckle (g, r, 0.3f, 0.05f, seed);
                // a darker band behind the controls, like lab gear
                g.setColour (s.body.darker (0.12f));
                g.fillRect (0, h - 140, w, 140);
                break;
            }
            case M::Glass:
            {
                juce::ColourGradient grad (s.body.brighter (0.25f), 0, 0, s.body.darker (0.7f), 0, (float) h, false);
                g.setGradientFill (grad); g.fillRect (r);
                juce::Path sheen;
                sheen.addTriangle (0, 0, (float) w * 0.55f, 0, 0, (float) h * 0.8f);
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.fillPath (sheen);
                break;
            }
            case M::Wood: woodGrain (g, r, s.body, seed, false); break;
            case M::EuroAlu: brushed (g, r, s.body, 0.04f, seed); break;
            case M::Own: break;
        }
        // panel screws in the corners for racks and Eurorack; not on paint jobs
        if (s.enclosure == E::Lab || s.material == M::Anodized || s.material == M::BrushedAlu || s.material == M::Hammertone || s.material == M::Enamel)
            for (auto pt : { juce::Point<float> (10, 10), { (float) w - 10, 10 }, { 10, (float) h - 10 }, { (float) w - 10, (float) h - 10 } })
                screw (g, pt, 9.0f, pt.x * 0.01f + pt.y * 0.02f);
        logo (g, { 22.0f, 10.0f, (float) w - 44.0f, 30.0f }, s);
        return img;
    }

    struct CacheKey { juce::String id; int w, h; bool operator< (const CacheKey& o) const { return std::tie (id, w, h) < std::tie (o.id, o.w, o.h); } };
    std::map<CacheKey, juce::Image>& cache() { static std::map<CacheKey, juce::Image> c; return c; }
}

// =============================================================================
const Spec& spec (const juce::String& id)
{
    static const Spec none;
    auto it = table().find (id);
    return it != table().end() ? it->second : none;
}

juce::Colour ink (const juce::String& id) { return spec (id).ink.withAlpha (0.85f); }

Skin skin (const juce::String& id)
{
    const auto& s = spec (id);
    const bool light = isLight (s.material == M::Own ? s.body : s.body);
    Skin k;
    k.style = s.knob;
    k.body = s.knob == KnobStyle::Glossy ? s.accent.darker (0.6f) : juce::Colour (0xff1b1b1d);
    k.pointer = s.knob == KnobStyle::Neon || s.knob == KnobStyle::Glossy ? s.ink : juce::Colour (0xfff4f4f4);
    k.arc = s.accent;
    k.arcBg = light ? s.ink.withAlpha (0.18f) : s.ink.withAlpha (0.16f);
    k.text = s.ink;
    k.textDim = s.ink.withAlpha (0.72f);
    k.box = light ? juce::Colour (0xff1e1e1f) : juce::Colour (0xff0d0d0e);
    k.boxText = light ? juce::Colour (0xfff2f2f2) : s.ink;
    return k;
}

void panel (juce::Graphics& g, juce::Rectangle<int> b, const juce::String& id)
{
    const auto& s = spec (id);
    if (s.material == M::Own) return;
    auto& c = cache();
    const CacheKey key { id, b.getWidth(), b.getHeight() };
    auto it = c.find (key);
    if (it == c.end())
    {
        if (c.size() > 64) c.clear();
        it = c.emplace (key, renderPanel (s, b.getWidth(), b.getHeight(), id)).first;
    }
    g.drawImageAt (it->second, b.getX(), b.getY());
}

void bezel (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    // the rim: dark outside, a highlight on the lower edge
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (r.expanded (2.0f), corner + 2.0f, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawHorizontalLine ((int) (r.getBottom() + 3.5f), r.getX() + corner, r.getRight() - corner);
    // glass: a soft reflection fading down from the top
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, r.getY(), juce::Colours::white.withAlpha (0.0f), 0, r.getY() + r.getHeight() * 0.6f, false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (r, corner, 1.2f);
}

void led (juce::Graphics& g, juce::Point<float> c, juce::Colour col, bool on, float size)
{
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + size * 1.6f, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (size * 3.2f, size * 3.2f).withCentre (c));
    }
    g.setColour (juce::Colour (0xff111111));
    g.fillEllipse (juce::Rectangle<float> (size + 3, size + 3).withCentre (c));
    juce::ColourGradient lens (on ? col.brighter (0.8f) : col.darker (0.85f), c.x - size * 0.2f, c.y - size * 0.3f, on ? col : col.darker (0.95f), c.x, c.y + size * 0.5f, true);
    g.setGradientFill (lens);
    g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (c));
}

void screw (juce::Graphics& g, juce::Point<float> c, float size, float angle)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (size + 2, size + 2).withCentre (c.translated (0.5f, 1.0f)));
    juce::ColourGradient head (juce::Colour (0xffe3e5e8), c.x - size * 0.4f, c.y - size * 0.5f, juce::Colour (0xff6a6e74), c.x + size * 0.4f, c.y + size * 0.5f, false);
    g.setGradientFill (head);
    g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (c));
    g.setColour (juce::Colour (0xff3b3e43));
    const auto d = juce::Point<float> (std::cos (angle), std::sin (angle)) * (size * 0.38f);
    g.drawLine ({ c - d, c + d }, 1.4f);
    const auto e = juce::Point<float> (-d.y, d.x);
    g.drawLine ({ c - e, c + e }, 1.4f);
}

// =============================================================================
//  The enclosure
// =============================================================================
namespace
{
    juce::BorderSize<int> marginsFor (Enclosure e)
    {
        switch (e)
        {
            case E::Rack:     return { 8, 36, 8, 36 };
            case E::Stompbox: return { 16, 18, 26, 18 };
            case E::TapeBox:  return { 20, 22, 22, 22 };
            case E::Amp:      return { 34, 16, 18, 16 };
            case E::Module:   return { 18, 6, 18, 6 };
            case E::Desktop:  return { 12, 12, 20, 12 };
            case E::Wedge:    return { 6, 30, 6, 30 };
            case E::Cabinet:  return { 18, 18, 18, 18 };
            case E::Lab:      return { 10, 40, 10, 40 };
            case E::Handheld: return { 18, 18, 18, 18 };
            case E::None:     break;
        }
        return {};
    }

    class GearFrame : public juce::AudioProcessorEditor
    {
    public:
        GearFrame (juce::AudioProcessorEditor* in, const juce::String& deviceId)
            : AudioProcessorEditor (in->processor), inner (in), id (deviceId), sp (spec (deviceId)), m (marginsFor (sp.enclosure))
        {
            addAndMakeVisible (*inner);
            setSize (inner->getWidth() + m.getLeftAndRight(), inner->getHeight() + m.getTopAndBottom());
            inner->setTopLeftPosition (m.getLeft(), m.getTop());
            setResizable (false, false);
        }
        ~GearFrame() override
        {
            // the inner editor isn't the processor's active editor: delete it quietly
            inner.reset();
        }
        void childBoundsChanged (juce::Component* c) override
        {
            if (c == inner.get()) setSize (inner->getWidth() + m.getLeftAndRight(), inner->getHeight() + m.getTopAndBottom());
        }
        void resized() override { inner->setTopLeftPosition (m.getLeft(), m.getTop()); }

        void paint (juce::Graphics& g) override
        {
            if (cached.getWidth() != getWidth() || cached.getHeight() != getHeight())
            {
                cached = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
                juce::Graphics cg (cached);
                drawEnclosure (cg);
            }
            g.drawImageAt (cached, 0, 0);
        }

    private:
        std::unique_ptr<juce::AudioProcessorEditor> inner;
        juce::String id;
        const Spec& sp;
        juce::BorderSize<int> m;
        juce::Image cached;

        juce::Rectangle<float> innerArea() const { return m.subtractedFrom (getLocalBounds()).toFloat(); }

        void drawEnclosure (juce::Graphics& g)
        {
            const auto all = getLocalBounds().toFloat();
            const auto in = innerArea();
            const int seed = id.hashCode();
            switch (sp.enclosure)
            {
                case E::Rack:
                {
                    // ears: the same metal as the panel (or black), with the mounting slots
                    const auto earCol = sp.material == M::BrushedAlu ? sp.body : juce::Colour (0xff1d1e20);
                    for (auto ear : { all.withWidth ((float) m.getLeft()), all.withLeft (all.getRight() - (float) m.getRight()) })
                    {
                        if (sp.material == M::BrushedAlu) brushed (g, ear.toNearestInt(), earCol, 0.07f, seed + 3);
                        else { g.setColour (earCol); g.fillRect (ear); speckle (g, ear.toNearestInt(), 0.1f, 0.05f, seed); }
                        g.setColour (juce::Colours::black.withAlpha (0.35f));
                        g.drawVerticalLine (ear.getX() < 1 ? (int) ear.getRight() - 1 : (int) ear.getX(), 0, all.getBottom());
                        const int holes = juce::jmax (2, (int) (ear.getHeight() / 120.0f) + 1);
                        for (int i = 0; i < holes; ++i)
                        {
                            const float y = ear.getY() + 30 + (ear.getHeight() - 60) * (float) i / (float) juce::jmax (1, holes - 1);
                            auto slot = juce::Rectangle<float> (ear.getCentreX() - 7, y - 4.5f, 14, 9);
                            g.setColour (juce::Colour (0xff060606)); g.fillRoundedRectangle (slot, 4.5f);
                            screw (g, slot.getCentre(), 10.5f, (float) i);
                        }
                    }
                    // top and bottom lips
                    g.setColour (juce::Colour (0xff0c0c0d));
                    g.fillRect (in.getX(), 0.0f, in.getWidth(), (float) m.getTop());
                    g.fillRect (in.getX(), in.getBottom(), in.getWidth(), (float) m.getBottom());
                    g.setColour (juce::Colours::white.withAlpha (0.08f));
                    g.drawHorizontalLine (m.getTop() - 1, in.getX(), in.getRight());
                    break;
                }
                case E::Stompbox:
                {
                    // a die-cast box in the panel's paint, rounded and shadowed, with jacks on the sides and rubber feet
                    g.fillAll (juce::Colour (0xff141414));
                    auto body = all.reduced (2);
                    const auto paint = sp.body;
                    juce::ColourGradient grad (paint.brighter (0.25f), body.getX(), body.getY(), paint.darker (0.5f), body.getRight(), body.getBottom(), false);
                    g.setGradientFill (grad);
                    g.fillRoundedRectangle (body, 18.0f);
                    if (sp.material == M::Sparkle) { g.saveState(); g.reduceClipRegion (body.toNearestInt()); speckle (g, body.toNearestInt(), 0.08f, 0.5f, seed, juce::Colours::white, paint.brighter (0.8f), 1.4f); g.restoreState(); }
                    g.setColour (juce::Colours::white.withAlpha (0.25f));
                    g.drawRoundedRectangle (body.reduced (1.5f), 17.0f, 1.2f);
                    g.setColour (juce::Colours::black.withAlpha (0.45f));
                    g.drawRoundedRectangle (in.expanded (2), 8.0f, 2.0f);
                    // jacks
                    for (auto x : { all.getX() + 1.0f, all.getRight() - 9.0f })
                    {
                        auto jack = juce::Rectangle<float> (x, all.getCentreY() - 18, 8, 36);
                        g.setColour (juce::Colour (0xff2b2b2b)); g.fillRoundedRectangle (jack, 3.0f);
                        g.setColour (juce::Colour (0xffb8bcc2)); g.fillRoundedRectangle (jack.reduced (2, 8), 2.0f);
                    }
                    // the "on" LED, top middle
                    led (g, { all.getCentreX(), (float) m.getTop() * 0.5f }, sp.material == M::Paint && sp.body.getPerceivedBrightness() > 0.5f ? juce::Colour (0xffff2a2a) : juce::Colour (0xffff3030), true, 7.0f);
                    // rubber feet
                    for (auto x : { all.getX() + 40, all.getRight() - 64 })
                    {
                        g.setColour (juce::Colour (0xff0a0a0a));
                        g.fillRoundedRectangle (x, all.getBottom() - 7, 24, 6, 2.5f);
                    }
                    break;
                }
                case E::TapeBox:
                {
                    // a wooden box with the front set in, brass corners
                    woodGrain (g, all.toNearestInt(), juce::Colour (0xff6a3d1f), seed, false);
                    g.setColour (juce::Colours::black.withAlpha (0.55f));
                    g.drawRect (in.expanded (3), 3.0f);
                    for (auto pt : { all.getTopLeft(), all.getTopRight().translated (-22, 0), all.getBottomLeft().translated (0, -22), all.getBottomRight().translated (-22, -22) })
                    {
                        juce::ColourGradient brass (juce::Colour (0xfff0d58a), pt.x, pt.y, juce::Colour (0xff8a6a2a), pt.x + 22, pt.y + 22, false);
                        g.setGradientFill (brass);
                        g.fillRoundedRectangle (pt.x, pt.y, 22, 22, 4.0f);
                        screw (g, pt.translated (11, 11), 6.0f);
                    }
                    break;
                }
                case E::Amp:
                {
                    // tolex all round, a leather handle on top, metal corners
                    tolex (g, all.toNearestInt(), juce::Colour (0xff1a1816), seed);
                    auto handle = juce::Rectangle<float> (all.getCentreX() - 70, 4, 140, (float) m.getTop() - 10);
                    g.setColour (juce::Colour (0xff0c0b0a)); g.fillRoundedRectangle (handle, 10.0f);
                    g.setColour (juce::Colour (0xff2a2622)); g.fillRoundedRectangle (handle.reduced (3, 4), 8.0f);
                    for (auto x : { handle.getX() - 14, handle.getRight() + 2 })
                    {
                        juce::ColourGradient chrome (juce::Colour (0xffeeeeee), x, handle.getY(), juce::Colour (0xff666666), x + 12, handle.getBottom(), false);
                        g.setGradientFill (chrome);
                        g.fillRoundedRectangle (x, handle.getY() + 4, 12, handle.getHeight() - 6, 3.0f);
                    }
                    for (auto pt : { all.getTopLeft(), all.getTopRight().translated (-26, 0), all.getBottomLeft().translated (0, -26), all.getBottomRight().translated (-26, -26) })
                    {
                        juce::ColourGradient chrome (juce::Colour (0xfff2f2f2), pt.x, pt.y, juce::Colour (0xff5a5a5a), pt.x + 26, pt.y + 26, false);
                        g.setGradientFill (chrome);
                        g.fillRoundedRectangle (pt.x, pt.y, 26, 26, 6.0f);
                    }
                    g.setColour (juce::Colour (0xffc9a75a));
                    g.drawRect (in.expanded (3), 2.0f);
                    break;
                }
                case E::Module:
                {
                    // Eurorack: rails top and bottom, the panel's mounting screws in them
                    for (auto rail : { all.withHeight ((float) m.getTop()), all.withTop (all.getBottom() - (float) m.getBottom()) })
                    {
                        brushed (g, rail.toNearestInt(), juce::Colour (0xffa9adb3), 0.06f, seed);
                        g.setColour (juce::Colours::black.withAlpha (0.4f));
                        g.drawHorizontalLine ((int) rail.getCentreY() - 3, rail.getX(), rail.getRight());
                        g.drawHorizontalLine ((int) rail.getCentreY() + 3, rail.getX(), rail.getRight());
                        for (auto x : { rail.getX() + 22, rail.getRight() - 22 }) screw (g, { x, rail.getCentreY() }, 9.0f, x * 0.1f);
                    }
                    g.setColour (juce::Colour (0xff0b0b0b));
                    g.fillRect (all.withWidth ((float) m.getLeft()));
                    g.fillRect (all.withLeft (all.getRight() - (float) m.getRight()));
                    break;
                }
                case E::Desktop:
                {
                    // a moulded plastic case: rounded, lighter rim, rubber feet underneath
                    g.fillAll (juce::Colour (0xff0e0e0f));
                    auto shell = all.withTrimmedBottom (6);
                    const auto col = sp.body;
                    juce::ColourGradient grad (col.brighter (0.2f), 0, shell.getY(), col.darker (0.45f), 0, shell.getBottom(), false);
                    g.setGradientFill (grad);
                    g.fillRoundedRectangle (shell, 14.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.2f));
                    g.drawRoundedRectangle (shell.reduced (1.0f), 13.0f, 1.0f);
                    g.setColour (juce::Colours::black.withAlpha (0.5f));
                    g.drawRoundedRectangle (in.expanded (1.5f), 6.0f, 2.0f);
                    for (auto x : { all.getX() + 30, all.getRight() - 60 })
                    {
                        g.setColour (juce::Colour (0xff050505));
                        g.fillRoundedRectangle (x, all.getBottom() - 8, 30, 8, 3.0f);
                    }
                    // a little brand strip along the bottom
                    g.setColour (sp.accent.withAlpha (0.8f));
                    g.fillRect (in.getX() + 20, in.getBottom() + 6, 40.0f, 3.0f);
                    g.setColour (col.getPerceivedBrightness() > 0.5f ? juce::Colour (0xff222222) : juce::Colour (0xffdddddd));
                    g.setFont (theme::font (9.0f, true).withExtraKerningFactor (0.3f));
                    g.drawText ("RENASOUND", juce::Rectangle<float> (in.getX() + 66, in.getBottom() + 1, 160, 13), juce::Justification::centredLeft);
                    break;
                }
                case E::Wedge:
                {
                    // a keyboard instrument: solid wood cheeks either side
                    g.fillAll (juce::Colour (0xff0b0b0c));
                    for (auto cheek : { all.withWidth ((float) m.getLeft()), all.withLeft (all.getRight() - (float) m.getRight()) })
                    {
                        g.saveState();
                        juce::Path p; p.addRoundedRectangle (cheek.reduced (1, 0), 6.0f);
                        g.reduceClipRegion (p);
                        woodGrain (g, cheek.toNearestInt(), juce::Colour (0xff7a4524), seed, true);
                        g.restoreState();
                        g.setColour (juce::Colours::black.withAlpha (0.5f));
                        g.drawRoundedRectangle (cheek.reduced (1, 0), 6.0f, 1.2f);
                    }
                    break;
                }
                case E::Cabinet:
                {
                    woodGrain (g, all.toNearestInt(), juce::Colour (0xff55301a), seed, false);
                    g.setColour (juce::Colours::black.withAlpha (0.6f));
                    g.drawRoundedRectangle (in.expanded (4), 6.0f, 4.0f);
                    g.setColour (juce::Colour (0xffc9a75a).withAlpha (0.7f));
                    g.drawRoundedRectangle (in.expanded (8), 8.0f, 1.0f);
                    break;
                }
                case E::Lab:
                {
                    // beige lab case with carrying handles bolted to the sides
                    g.setColour (sp.body.darker (0.25f)); g.fillRect (all);
                    for (auto side : { all.withWidth ((float) m.getLeft()), all.withLeft (all.getRight() - (float) m.getRight()) })
                    {
                        auto h = side.reduced (8, 40);
                        juce::ColourGradient chrome (juce::Colour (0xfff0f0f0), h.getX(), 0, juce::Colour (0xff5c5f63), h.getRight(), 0, false);
                        g.setGradientFill (chrome);
                        g.fillRoundedRectangle (h, 8.0f);
                        g.setColour (juce::Colours::black.withAlpha (0.35f));
                        g.drawRoundedRectangle (h, 8.0f, 1.0f);
                        screw (g, { h.getCentreX(), h.getY() + 10 }, 8.0f);
                        screw (g, { h.getCentreX(), h.getBottom() - 10 }, 8.0f, 1.2f);
                    }
                    break;
                }
                case E::Handheld:
                {
                    g.fillAll (juce::Colour (0xff0b0b0b));
                    auto shell = all.reduced (1);
                    juce::ColourGradient grad (juce::Colour (0xff3a3d3b), 0, 0, juce::Colour (0xff121312), 0, shell.getBottom(), false);
                    g.setGradientFill (grad);
                    g.fillRoundedRectangle (shell, 26.0f);
                    g.setColour (juce::Colour (0xff46f28a).withAlpha (0.5f));
                    g.drawRoundedRectangle (shell.reduced (4), 22.0f, 1.0f);
                    break;
                }
                case E::None: break;
            }
        }
    };
}

juce::AudioProcessorEditor* wrap (juce::AudioProcessorEditor* inner, const juce::String& id)
{
    if (inner == nullptr) return nullptr;
    if (spec (id).enclosure == E::None) return inner;
    return new GearFrame (inner, id);
}

} // namespace rs::gear
