#pragma once
#include <JuceHeader.h>

namespace rs::theme
{
    // The colours every part of RENASOUND paints with. They change when a theme is chosen (see palettes() below);
    // "Black Sandstone" is the default: warm near-black stone, sand-coloured accents.
    inline juce::Colour bg        { 0xff0c0b0a };
    inline juce::Colour panel     { 0xff141210 };
    inline juce::Colour panelHi   { 0xff1d1a17 };
    inline juce::Colour lane      { 0xff100f0d };
    inline juce::Colour laneAlt   { 0xff141210 };
    inline juce::Colour grid      { 0xff26221e };
    inline juce::Colour gridBar   { 0xff3a342d };
    inline juce::Colour text      { 0xffeee5d6 };
    inline juce::Colour textDim   { 0xff978b7b };
    inline juce::Colour accent    { 0xffd8a96e };   // sand
    inline juce::Colour accent2   { 0xff8fbfa8 };   // sage
    inline juce::Colour record    { 0xffe5484d };
    inline juce::Colour playhead  { 0xffffffff };
    inline juce::Colour pointer   { 0xffffffff };   // knob pointers
    inline bool monoType = false;                     // a typewriter / terminal font

    struct Palette
    {
        const char* id;
        const char* name;
        const char* mood;     // one line for the theme picker
        juce::uint32 bg, panel, panelHi, lane, laneAlt, grid, gridBar, text, textDim, accent, accent2, record, playhead;
        juce::uint32 grainTint = 0xfff2dcc0;
        float grain = 0.09f;  // how strong the stone / paper / film grain is
        bool mono = false;
        bool light = false;
        const char* scene = nullptr;   // a painted landscape behind the whole window (Scenes.h); the panels are see-through
    };

    inline const std::vector<Palette>& palettes()
    {
        static const std::vector<Palette> p {
            { "sandstone", "Black Sandstone", "Warm stone, sand and sage. The original.",
              0xff0c0b0a, 0xff141210, 0xff1d1a17, 0xff100f0d, 0xff141210, 0xff26221e, 0xff3a342d, 0xffeee5d6, 0xff978b7b, 0xffd8a96e, 0xff8fbfa8, 0xffe5484d, 0xffffffff },
            { "midnight", "Midnight Studio", "Late night: navy glass, cyan meters.",
              0xff070a12, 0xff0d1220, 0xff151c2e, 0xff0a0f1a, 0xff0e1422, 0xff1d2638, 0xff2c3a55, 0xffe3ebf7, 0xff7f8ba3, 0xff4fd1e8, 0xffb38cff, 0xffff4d6d, 0xffffffff, 0xffb8d4ff, 0.06f },
            { "synthwave", "Synthwave", "1986 at sunset: purple haze, pink and cyan.",
              0xff120a1e, 0xff1a0f2b, 0xff26163d, 0xff150c23, 0xff1b102c, 0xff33204f, 0xff4e2f75, 0xfff6e8ff, 0xffa58bc4, 0xffff4fb3, 0xff3ee6ff, 0xffffd23f, 0xffffffff, 0xffff9de2, 0.07f },
            { "tape", "Tape Machine", "Walnut, brown leather and mustard VU needles.",
              0xff17110c, 0xff201811, 0xff2b2017, 0xff1a130d, 0xff1f1711, 0xff3a2c20, 0xff54402e, 0xfff3e3c8, 0xffa8916f, 0xffe8b13a, 0xffc96f45, 0xffd9412f, 0xfffff1d0, 0xffffd9a0, 0.11f },
            { "forest", "Moss & Amber", "A cabin studio: dark pine, moss and lamplight.",
              0xff090d0a, 0xff0f1510, 0xff172018, 0xff0b110c, 0xff101711, 0xff1f2b21, 0xff304233, 0xffe4eedf, 0xff86998a, 0xffe7a64a, 0xff8fd07e, 0xffe5604d, 0xffffffff, 0xffcfe8c0, 0.08f },
            { "ocean", "Deep Ocean", "Sonar blues and bioluminescent teal.",
              0xff04101a, 0xff081a28, 0xff0e2436, 0xff061521, 0xff0a1b2a, 0xff143246, 0xff1f4a66, 0xffdff3ff, 0xff7ba3bd, 0xff2ee6c5, 0xff5aa9ff, 0xffff6b6b, 0xffffffff, 0xff9fe8ff, 0.06f },
            { "ember", "Ember", "Charcoal and glowing coals.",
              0xff0d0908, 0xff15100e, 0xff1f1714, 0xff110c0b, 0xff16100e, 0xff2b201c, 0xff42302a, 0xfff6e6dc, 0xffa38a7e, 0xffff7a2f, 0xffffc857, 0xffff3b3b, 0xffffe0c0, 0xffffb38a, 0.10f },
            { "arctic", "Arctic", "Blue ice, steel and northern light.",
              0xff0b0f13, 0xff12181e, 0xff1a222a, 0xff0e1318, 0xff12181e, 0xff233039, 0xff344652, 0xffe8f1f6, 0xff8a9aa6, 0xff8fd3ff, 0xff7cf2b0, 0xffff5c7a, 0xffffffff, 0xffe0f4ff, 0.05f },
            { "sakura", "Sakura Night", "Plum dusk and cherry blossom.",
              0xff120b10, 0xff1a1018, 0xff241722, 0xff150d13, 0xff1b1119, 0xff33212f, 0xff4b3045, 0xfff9e9f2, 0xffaf8ea4, 0xffff8fc4, 0xffffd1a8, 0xffff4f6d, 0xffffffff, 0xffffc6e2, 0.07f },
            { "graphite", "Graphite", "Pure greys and one white light. Nothing else.",
              0xff0b0b0b, 0xff131313, 0xff1c1c1c, 0xff0f0f0f, 0xff141414, 0xff262626, 0xff3a3a3a, 0xffededed, 0xff8c8c8c, 0xfff2f2f2, 0xffa8a8a8, 0xffff4d4d, 0xffffffff, 0xffffffff, 0.06f },
            { "terminal", "Terminal", "Green phosphor and a typewriter font.",
              0xff020502, 0xff050b05, 0xff0a140a, 0xff030803, 0xff061006, 0xff0f2410, 0xff1a3d1b, 0xff9dff9a, 0xff4fa64d, 0xff39ff6a, 0xffd6ff3a, 0xffff5a3a, 0xffc8ffc6, 0xff7dff8a, 0.08f, true },
            { "desktop95", "Desktop 95", "Battleship grey, navy and teal. Try it with Retro 95.",
              0xff808080, 0xffc0c0c0, 0xffd4d0c8, 0xffb8b8b8, 0xffc4c4c4, 0xff9a9a9a, 0xff7a7a7a, 0xff000000, 0xff404040, 0xff000080, 0xff008000, 0xffc00000, 0xff000000, 0xffffffff, 0.0f, false, true },
            { "clay", "Soft Clay", "One warm stone-grey material with a terracotta accent.",
              0xffe4dfd8, 0xffe4dfd8, 0xffe8e3dc, 0xffdfd9d1, 0xffe2ddd5, 0xffd2cbc1, 0xffbfb6aa, 0xff2b2724, 0xff8b827a, 0xffbd5a3e, 0xff8f948a, 0xffc8423a, 0xff2b2724, 0xffffffff, 0.02f, false, true },
            { "charcoal", "Charcoal Clay", "Soft Clay in the dark: graphite putty and a warm ember.",
              0xff2a2c30, 0xff2a2c30, 0xff2f3135, 0xff26282b, 0xff2b2d31, 0xff383b40, 0xff474b51, 0xffe8e4de, 0xff8f9298, 0xffe58a62, 0xff9bb39f, 0xffe5484d, 0xffe8e4de, 0xffffffff, 0.02f },
            { "adding", "Adding Machine", "Walnut body, bottle-green keys, a red total key and paper tape.",
              0xff2a221c, 0xff2f2620, 0xff22302a, 0xff272019, 0xff2b231c, 0xff3b3027, 0xff4d4035, 0xfff1e8d6, 0xffb49a7c, 0xffc8352b, 0xff4a3c31, 0xffd23a2e, 0xfff6f0e0, 0xfff1d9b8, 0.07f },
            { "gameboy", "Game Boy", "Four greens on a pea-soup screen.",
              0xff9bbc0f, 0xff8bac0f, 0xff9bbc0f, 0xff9bbc0f, 0xff8bac0f, 0xff7a9a0e, 0xff306230, 0xff0f380f, 0xff306230, 0xff306230, 0xff0f380f, 0xff0f380f, 0xff0f380f, 0xff0f380f, 0.04f, false, true },
            { "aqua", "Aqua", "Brushed white, sky-blue gel and a candy-red record.",
              0xffe6e9ee, 0xfff1f3f6, 0xffffffff, 0xfff7f8fa, 0xffeef1f5, 0xffd6dce4, 0xffb7c1cd, 0xff1d2733, 0xff6b7887, 0xff2f8cff, 0xff41c4ff, 0xffff3b30, 0xff1d2733, 0xff9fb3c8, 0.0f, false, true },
            { "lilac", "Lilac Clay", "Lavender putty with peach and mint.",
              0xffe4e0ee, 0xffeae6f3, 0xfff3f0f9, 0xffdfdaea, 0xffe6e2f0, 0xffcfc8de, 0xffb8afcc, 0xff3e3852, 0xff8a83a0, 0xff8b6cf0, 0xfff2a07b, 0xffe4537a, 0xff3e3852, 0xffffffff, 0.03f, false, true },
            { "suma", "Suma Pop", "White paper, black ink, sunshine yellow, bubblegum pink, mint and sky.",
              0xffffffff, 0xffffffff, 0xffffffff, 0xfffbfbfa, 0xfff4f4f1, 0xffe4e4df, 0xffcacac4, 0xff111111, 0xff5a5a5a, 0xffffcc33, 0xff6fd47e, 0xffff7aa8, 0xff111111, 0xff888888, 0.0f, false, true },
            { "bauhaus", "Bauhaus", "Cream paper with blue, yellow and red blocks.",
              0xfff0ebe0, 0xfff8f4eb, 0xffe8e1d2, 0xffeee8dc, 0xfff4efe5, 0xffd8d0bf, 0xffbdb3a0, 0xff161616, 0xff6b655b, 0xff2459d6, 0xffffbf1f, 0xffe8413b, 0xff161616, 0xff8a7660, 0.05f, false, true },
            { "pop", "Pop Night", "Black with bold pop-art blocks.",
              0xff111111, 0xff181818, 0xff222222, 0xff141414, 0xff191919, 0xff2c2c2c, 0xff3f3f3f, 0xfff5f5f5, 0xff9a9a9a, 0xff3a86ff, 0xffffbe0b, 0xffff006e, 0xffffffff, 0xffffffff, 0.04f },
            { "bluehour", "Blue Hour", "A valley city at dusk: twilight sky, lit towers, a green-lit dome, a train streaking past.",
              0x400b1422, 0x48122036, 0xcc1b2d48, 0x200e192b, 0x34122034, 0x6022344f, 0xa035507a, 0xffeef3fb, 0xffa9b9d3, 0xffffb347, 0xff8ef08a, 0xffff6f5b, 0xfffff1d6, 0xffffc6a0, 0.05f, false, false, "bluehour" },
            { "cloudforest", "Cloud Forest", "Sunrise over jungle ridges: a burning sun, mist in the valleys, ferns lit from behind.",
              0x400c110b, 0x48151a11, 0xcc2a2a1a, 0x200f150e, 0x34141a10, 0x602a3120, 0xa05a4528, 0xfffff1e0, 0xffd8c3a3, 0xffff8a2b, 0xffb5e06a, 0xffe0453a, 0xffffe0a8, 0xffffb070, 0.06f, false, false, "cloudforest" },
            { "paper", "Paper", "Daylight: warm paper, graphite and a red pencil.",
              0xffe9e3d8, 0xfff3eee6, 0xfffbf8f2, 0xffefe9df, 0xffe7e0d4, 0xffd6cdbf, 0xffbdb2a2, 0xff2a2520, 0xff7a6f63, 0xffc2452d, 0xff3b7d8c, 0xffd7263a, 0xff2a2520, 0xff8a7660, 0.10f, false, true },
        };
        return p;
    }

    inline int& currentIndex() { static int i = 0; return i; }
    inline const Palette& current() { return palettes()[(size_t) currentIndex()]; }

    // grain tiled over the whole window at low strength (stone, film or paper, depending on the theme)
    inline juce::Image& grainImage() { static juce::Image img; return img; }
    inline void makeGrain (juce::Colour tint, float amount)
    {
        juce::Image im (juce::Image::ARGB, 192, 192, true);
        juce::Random rnd (42);
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x)
            {
                const float n = rnd.nextFloat();
                const auto c = n > 0.5f ? tint : juce::Colour (0xff000000);
                im.setPixelAt (x, y, c.withAlpha (std::abs (n - 0.5f) * amount));
            }
        grainImage() = im;
    }
    inline const juce::Image& grain()
    {
        if (! grainImage().isValid()) makeGrain (juce::Colour (0xfff2dcc0), 0.09f);
        return grainImage();
    }

    // Sets every theme colour from a palette (no repainting: see LookAndFeel::useTheme).
    inline void setPalette (int index)
    {
        index = juce::jlimit (0, (int) palettes().size() - 1, index);
        currentIndex() = index;
        const auto& p = palettes()[(size_t) index];
        bg = juce::Colour (p.bg); panel = juce::Colour (p.panel); panelHi = juce::Colour (p.panelHi);
        lane = juce::Colour (p.lane); laneAlt = juce::Colour (p.laneAlt); grid = juce::Colour (p.grid); gridBar = juce::Colour (p.gridBar);
        text = juce::Colour (p.text); textDim = juce::Colour (p.textDim); accent = juce::Colour (p.accent); accent2 = juce::Colour (p.accent2);
        record = juce::Colour (p.record); playhead = juce::Colour (p.playhead);
        pointer = p.light ? juce::Colour (p.text) : juce::Colours::white;
        monoType = p.mono;
        makeGrain (juce::Colour (p.grainTint), p.grain);
    }

    inline int indexOf (const juce::String& id)
    {
        for (size_t i = 0; i < palettes().size(); ++i) if (id == palettes()[i].id) return (int) i;
        return 0;
    }

    // The chosen theme is kept in a small file next to RENASOUND's other settings.
    inline juce::File themeFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Renasound").getChildFile ("theme.txt");
    }

    // Components that were given theme colours (setColour) when they were made: swap old theme colours for the new
    // ones, keeping each colour's transparency, so a theme change shows everywhere at once.
    inline void retint (juce::Component& c, const std::vector<std::pair<juce::uint32, juce::uint32>>& map)
    {
        auto& props = c.getProperties();
        for (int i = 0; i < props.size(); ++i)
        {
            const auto name = props.getName (i).toString();
            if (! name.startsWith ("jcclr_")) continue;
            const auto argb = (juce::uint32) (int) props.getValueAt (i);
            const auto rgb = argb & 0x00ffffffu;
            for (auto& [from, to] : map)
                if ((from & 0x00ffffffu) == rgb)
                {
                    props.set (props.getName (i), (int) ((argb & 0xff000000u) | (to & 0x00ffffffu)));
                    break;
                }
        }
        for (auto* child : c.getChildren()) retint (*child, map);
    }

    enum class Style;
    inline bool fontLight();   // Soft Clay: never bold
    inline bool styleWantsMono();
    inline bool fontHeavy();   // Colour Block: always bold
    inline juce::Font font (float h, bool bold = false)
    {
        if (fontLight()) bold = false;
        if (fontHeavy()) bold = true;
        if (monoType || styleWantsMono())
            return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h * 0.94f, bold ? juce::Font::bold : juce::Font::plain));
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }


    // =========================================================================
    //  STYLES: not just colours but shapes. Each style draws every button, knob,
    //  fader, menu, clip and panel its own way; any style goes with any colours.
    // =========================================================================
    enum class Style { Studio, Hardware, Flat, Glass, Retro, Sticker, Hairline, Clay, Block, Keycap, Pixel, Aqua, Tiles };
    inline Style style = Style::Studio;

    struct StyleInfo { Style s; const char* id; const char* name; const char* mood; };
    inline const std::vector<StyleInfo>& styles()
    {
        static const std::vector<StyleInfo> v {
            { Style::Studio,   "studio",   "Studio",     "Soft and borderless. The original." },
            { Style::Hardware, "hardware", "Hardware",   "Metal knobs, bevelled keys, real fader caps." },
            { Style::Flat,     "flat",     "Brutalist",  "Square, heavy outlines, nothing soft." },
            { Style::Glass,    "glass",    "Neon Glass", "See-through panels and glowing edges." },
            { Style::Retro,    "retro",    "Retro 95",   "Grey bevels, like a computer from 1995." },
            { Style::Sticker,  "sticker",  "Sticker",    "Chunky, outlined, with drop shadows." },
            { Style::Hairline, "hairline", "Hairline",   "Thin lines only. Quiet and precise." },
            { Style::Clay,     "clay",     "Soft Clay",  "Pressed out of one soft material: light and shade, no lines." },
            { Style::Block,    "block",    "Colour Block", "Bold blocks, thick black outlines, hard shadows." },
            { Style::Keycap,   "keycap",   "Keycaps",    "Chunky adding-machine keys with a lip; a paper tape for the time." },
            { Style::Pixel,    "pixel",    "Pixel",      "8-bit: stepped corners, two-pixel borders, square everything." },
            { Style::Tiles,    "tiles",    "Colour Tiles", "Flat colour tiles on black, with a four-colour stripe." },
            { Style::Aqua,     "aqua",     "Aqua Gel",   "Glossy candy pills and orbs, like a 2001 desktop." },
        };
        return v;
    }
    inline const StyleInfo& currentStyle() { for (auto& i : styles()) if (i.s == style) return i; return styles().front(); }

    inline float radius()
    {
        switch (style)
        {
            case Style::Hardware: return 3.0f;
            case Style::Flat:     return 0.0f;
            case Style::Glass:    return 9.0f;
            case Style::Retro:    return 0.0f;
            case Style::Sticker:  return 9.0f;
            case Style::Hairline: return 3.0f;
            case Style::Clay:     return 16.0f;
            case Style::Block:    return 12.0f;
            case Style::Keycap:   return 7.0f;
            case Style::Pixel:    return 0.0f;
            case Style::Aqua:     return 9.0f;
            case Style::Tiles:    return 3.0f;
            default:              return 5.0f;
        }
    }

    inline void bevel (juce::Graphics& g, juce::Rectangle<float> r, bool sunken, float strength = 1.0f)
    {
        const auto light = juce::Colours::white.withAlpha (0.45f * strength), dark = juce::Colours::black.withAlpha (0.65f * strength);
        g.setColour (sunken ? dark : light);
        g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.0f);
        g.fillRect (r.getX(), r.getY(), 1.0f, r.getHeight());
        g.setColour (sunken ? light : dark);
        g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
        g.fillRect (r.getRight() - 1.0f, r.getY(), 1.0f, r.getHeight());
    }

    // a soft, blurred-looking shadow under a rounded shape (layers of growing, fading outlines)
    inline void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float rad, float strength = 1.0f, float dy = 4.0f, float spread = 8.0f)
    {
        const int layers = 8;
        for (int i = layers; i >= 1; --i)
        {
            const float t = (float) i / (float) layers;
            g.setColour (juce::Colours::black.withAlpha (0.035f * strength * (1.0f - t * 0.7f)));
            g.fillRoundedRectangle (r.translated (0.0f, dy * t).expanded (spread * t), rad + spread * t);
        }
    }

    // Soft Clay: a shape pushed up out of the surface (light from the top left, shade to the bottom right)...
    inline void clayRaised (juce::Graphics& g, juce::Rectangle<float> r, float rad, float depth = 1.0f)
    {
        const int layers = 7;
        for (int i = layers; i >= 1; --i)
        {
            const float t = (float) i / (float) layers;
            const float d = 5.0f * depth * t, spread = 6.0f * depth * t;
            const bool dark = panel.getPerceivedBrightness() < 0.4f;
            g.setColour (juce::Colours::white.withAlpha ((dark ? 0.022f : 0.10f) * (1.0f - t * 0.6f)));
            g.fillRoundedRectangle (r.translated (-d, -d).expanded (spread), rad + spread);
            g.setColour (juce::Colours::black.withAlpha ((dark ? 0.13f : 0.045f) * (1.0f - t * 0.6f)));
            g.fillRoundedRectangle (r.translated (d, d).expanded (spread), rad + spread);
        }
    }
    // ...or pressed into it (shade inside along the top left, light along the bottom right)
    inline void clayInset (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill)
    {
        g.setColour (fill.darker (0.03f));
        g.fillRoundedRectangle (r, rad);
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (r, rad);
        g.reduceClipRegion (clip);
        for (int i = 1; i <= 6; ++i)
        {
            const float t = (float) i;
            const bool dark = panel.getPerceivedBrightness() < 0.4f;
            g.setColour (juce::Colours::black.withAlpha (dark ? 0.09f : 0.035f));
            g.drawRoundedRectangle (r.translated (t * 0.6f, t * 0.6f).expanded (t * 0.5f), rad + t, t * 1.2f);
            g.setColour (juce::Colours::white.withAlpha (dark ? 0.018f : 0.09f));
            g.drawRoundedRectangle (r.translated (-t * 0.6f, -t * 0.6f).expanded (t * 0.5f), rad + t, t * 1.2f);
        }
    }

    // Colour Block: a hard black shadow, a fill and a thick black outline
    inline void blockShape (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill, bool pressed = false, float shadow = 4.0f)
    {
        auto body = r.withTrimmedRight (shadow).withTrimmedBottom (shadow);
        if (pressed) body.translate (shadow * 0.75f, shadow * 0.75f);
        else
        {
            g.setColour (juce::Colour (0xff111111));
            g.fillRoundedRectangle (body.translated (shadow, shadow), rad);
        }
        g.setColour (fill);
        g.fillRoundedRectangle (body, rad);
        g.setColour (juce::Colour (0xff111111));
        g.drawRoundedRectangle (body.reduced (1.25f), rad, 2.5f);
    }

    // Keycaps: a key with a darker base showing below its top face; pressed, the face sinks onto the base
    inline void keycap (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour face, bool pressed, float lip = 4.0f)
    {
        auto base = r.withTrimmedTop (lip);
        g.setColour (face.darker (0.55f));
        g.fillRoundedRectangle (base, rad);
        auto top = r.withTrimmedBottom (lip);
        if (pressed) top.translate (0.0f, lip * 0.7f);
        g.setColour (face);
        g.fillRoundedRectangle (top, rad);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) top.getY() + 1, top.getX() + rad, top.getRight() - rad);
    }
    // a recessed well that keys sit in
    inline void well (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill)
    {
        g.setColour (fill.darker (0.25f));
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.25f), r.getX(), r.getY(), juce::Colours::transparentBlack, r.getX(), r.getY() + 8.0f, false));
        g.fillRoundedRectangle (r, rad);
    }

    // Pixel: a rectangle with stepped (pixelated) corners and a two-pixel border
    inline juce::Path pixelRect (juce::Rectangle<float> r, float step = 2.0f)
    {
        juce::Path p;
        const float x = std::round (r.getX()), y = std::round (r.getY()), R = std::round (r.getRight()), B = std::round (r.getBottom());
        p.startNewSubPath (x + 2 * step, y);
        p.lineTo (R - 2 * step, y); p.lineTo (R - 2 * step, y + step); p.lineTo (R - step, y + step); p.lineTo (R - step, y + 2 * step); p.lineTo (R, y + 2 * step);
        p.lineTo (R, B - 2 * step); p.lineTo (R - step, B - 2 * step); p.lineTo (R - step, B - step); p.lineTo (R - 2 * step, B - step); p.lineTo (R - 2 * step, B);
        p.lineTo (x + 2 * step, B); p.lineTo (x + 2 * step, B - step); p.lineTo (x + step, B - step); p.lineTo (x + step, B - 2 * step); p.lineTo (x, B - 2 * step);
        p.lineTo (x, y + 2 * step); p.lineTo (x + step, y + 2 * step); p.lineTo (x + step, y + step); p.lineTo (x + 2 * step, y + step);
        p.closeSubPath();
        return p;
    }
    inline void pixelBox (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour border)
    {
        auto outer = pixelRect (r);
        g.setColour (border);
        g.fillPath (outer);
        g.setColour (fill);
        g.fillPath (pixelRect (r.reduced (2.0f)));
    }

    // Aqua: a glossy gel shape: colour, a bright band across the top half, a soft glow at the bottom
    inline void gel (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill, bool pressed = false)
    {
        const auto base = pressed ? fill.darker (0.15f) : fill;
        g.setGradientFill (juce::ColourGradient (base.darker (0.12f), r.getX(), r.getY(), base.brighter (0.25f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        auto shine = r.reduced (r.getHeight() * 0.12f, 1.5f).withHeight (r.getHeight() * 0.48f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.85f), shine.getX(), shine.getY(),
                                                 juce::Colours::white.withAlpha (0.12f), shine.getX(), shine.getBottom(), false));
        g.fillRoundedRectangle (shine, juce::jmin (rad, shine.getHeight() * 0.5f));
        g.setColour (base.darker (0.45f).withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }
    inline void orb (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill)
    {
        g.setGradientFill (juce::ColourGradient (fill.brighter (0.35f), r.getCentreX(), r.getBottom(), fill.darker (0.25f), r.getCentreX(), r.getY(), true));
        g.fillEllipse (r);
        auto shine = r.reduced (r.getWidth() * 0.2f, r.getHeight() * 0.08f).withHeight (r.getHeight() * 0.42f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.9f), shine.getX(), shine.getY(),
                                                 juce::Colours::white.withAlpha (0.1f), shine.getX(), shine.getBottom(), false));
        g.fillEllipse (shine);
        g.setColour (fill.darker (0.5f).withAlpha (0.7f));
        g.drawEllipse (r.reduced (0.5f), 1.0f);
    }

    // Colour Block: four bold colours, handed out by what a thing is
    inline juce::Colour blockColour (int i)
    {
        const juce::Colour c[] { accent, record, accent2, juce::Colour (0xff6cb4ff) };   // yellow, pink, green, blue
        return c[((i % 4) + 4) % 4];
    }
    inline juce::Colour blockFor (const juce::String& label)
    {
        const auto t = label.trim().toUpperCase();
        if (t == "M") return accent;                    // yellow
        if (t == "S") return juce::Colour (0xff6cb4ff); // blue
        if (t == "R") return record;                    // pink
        int h = 0;
        for (auto ch : t) h = h * 31 + (int) ch;
        return blockColour (std::abs (h));
    }
    inline juce::Colour inkOn (juce::Colour fill)   // dark or light text, whichever reads on it
    {
        return fill.getPerceivedBrightness() > 0.6f ? juce::Colour (0xff141414) : juce::Colours::white;
    }

    // A panel, strip, clip body or button face, drawn in the current style.
    inline void surface (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, bool raised = true, bool highlighted = false)
    {
        const float rad = juce::jmin (radius(), r.getHeight() * 0.5f, r.getWidth() * 0.5f);
        switch (style)
        {
            case Style::Hardware:
                g.setGradientFill (juce::ColourGradient (fill.brighter (raised ? 0.22f : 0.0f), r.getX(), r.getY(),
                                                         fill.darker (raised ? 0.25f : 0.1f), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, rad);
                g.setColour (juce::Colours::white.withAlpha (raised ? 0.14f : 0.04f));
                g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + rad, r.getRight() - rad);
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
                break;
            case Style::Flat:
                g.setColour (fill);
                g.fillRect (r);
                g.setColour (highlighted ? accent : text.withAlpha (0.75f));
                g.drawRect (r, raised ? 2.0f : 1.0f);
                break;
            case Style::Glass:
                g.setColour (fill.withAlpha (0.55f));
                g.fillRoundedRectangle (r, rad);
                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), r.getX(), r.getY(),
                                                         juce::Colours::transparentWhite, r.getX(), r.getY() + r.getHeight() * 0.5f, false));
                g.fillRoundedRectangle (r, rad);
                g.setColour ((highlighted ? accent : accent2).withAlpha (highlighted ? 0.25f : 0.10f));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, 4.0f);
                g.setColour ((highlighted ? accent : accent2).withAlpha (highlighted ? 0.9f : 0.45f));
                g.drawRoundedRectangle (r.reduced (1.5f), rad, 1.0f);
                break;
            case Style::Retro:
                g.setColour (fill);
                g.fillRect (r);
                bevel (g, r, ! raised);
                if (raised) bevel (g, r.reduced (1.0f), false, 0.4f);
                if (highlighted) { g.setColour (accent); g.drawRect (r.reduced (2.0f), 1.0f); }
                break;
            case Style::Sticker:
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                if (raised) g.fillRoundedRectangle (r.translated (3.0f, 3.0f).withTrimmedRight (3.0f).withTrimmedBottom (3.0f), rad);
                g.setColour (fill);
                g.fillRoundedRectangle (r.withTrimmedRight (raised ? 3.0f : 0.0f).withTrimmedBottom (raised ? 3.0f : 0.0f), rad);
                g.setColour (highlighted ? accent : juce::Colours::black.withAlpha (0.9f));
                g.drawRoundedRectangle (r.withTrimmedRight (raised ? 3.0f : 0.0f).withTrimmedBottom (raised ? 3.0f : 0.0f).reduced (1.0f), rad, 2.0f);
                break;
            case Style::Hairline:
                g.setColour (fill.withAlpha (0.35f));
                g.fillRoundedRectangle (r, rad);
                g.setColour (highlighted ? accent : text.withAlpha (0.22f));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
                break;
            case Style::Clay:
            {
                if (raised)
                {
                    auto body = r.reduced (4.0f);
                    clayRaised (g, body, rad, 0.8f);
                    g.setColour (fill);
                    g.fillRoundedRectangle (body, rad);
                }
                else clayInset (g, r, rad, fill);
                if (highlighted) { g.setColour (accent.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (raised ? 4.5f : 1.0f), rad, 1.5f); }
                break;
            }
            case Style::Block:
                blockShape (g, r, rad, highlighted ? fill.interpolatedWith (accent, 0.35f) : fill, false, raised ? 4.0f : 3.0f);
                break;
            case Style::Tiles:
                g.setColour (highlighted ? fill.interpolatedWith (juce::Colour (0xff6cb4ff), 0.18f) : fill);
                g.fillRoundedRectangle (r, rad);
                if (highlighted) { g.setColour (juce::Colour (0xff6cb4ff)); g.fillRect (r.withWidth (3.0f)); }
                break;
            case Style::Keycap:
                well (g, r, 10.0f, fill);
                if (highlighted) { g.setColour (accent.withAlpha (0.8f)); g.drawRoundedRectangle (r.reduced (1.0f), 10.0f, 1.5f); }
                break;
            case Style::Pixel:
                pixelBox (g, r, fill, highlighted ? accent : text);
                break;
            case Style::Aqua:
            {
                g.setColour (fill);
                g.fillRoundedRectangle (r, rad);
                // brushed pinstripes
                g.setColour (juce::Colours::black.withAlpha (0.025f));
                for (float y = r.getY() + 2; y < r.getBottom() - 2; y += 3.0f) g.drawHorizontalLine ((int) y, r.getX() + 2, r.getRight() - 2);
                g.setColour (highlighted ? accent : juce::Colours::black.withAlpha (0.18f));
                g.drawRoundedRectangle (r.reduced (0.5f), rad, highlighted ? 1.8f : 1.0f);
                break;
            }
            default:
                g.setColour (fill);
                g.fillRoundedRectangle (r, rad);
                if (highlighted) { g.setColour (accent); g.drawRoundedRectangle (r.reduced (1.0f), rad, 2.0f); }
                break;
        }
    }

    // Looks: a colour theme and a style that belong together
    struct Look { const char* name; const char* mood; const char* palette; const char* style; };
    inline const std::vector<Look>& looks()
    {
        static const std::vector<Look> v {
            { "Original",      "The RENASOUND you know: black sandstone and sand.", "sandstone", "studio" },
            { "Playdough",     "Soft Clay colours, pillowy shapes.",           "clay",      "clay" },
            { "Pop Tiles",     "Black, with flat colour tiles and a stripe.",  "pop",       "tiles" },
            { "Blade",         "Midnight Studio in neon glass.",               "midnight",  "glass" },
            { "Windows 95",    "Desktop 95 with grey bevels.",                 "desktop95", "retro" },
            { "Paper Tape",    "An adding machine: keys, walnut and a paper roll.", "adding", "keycap" },
            { "Dark Clay",     "Soft Clay in charcoal, with an ember glow.",    "charcoal",  "clay" },
            { "Blue Hour",     "Live inside a valley city at dusk: towers, a lit dome, a passing train.", "bluehour", "glass" },
            { "Cloud Forest",  "Live inside a jungle sunrise: burning sun, misty ridges, ferns.",     "cloudforest", "studio" },
        };
        return v;
    }

    inline int styleIndexOf (const juce::String& id)
    {
        for (size_t i = 0; i < styles().size(); ++i) if (id == styles()[i].id) return (int) i;
        return 0;
    }

    // On Mac, pop-up menus are drawn inside the window they belong to, not as windows of their own:
    // macOS could leave a closed menu's window behind on screen, frozen over the app.
    inline juce::Component* menuParentFor (const juce::PopupMenu::Options& o)
    {
        if (auto* p = o.getParentComponent()) return p;
       #if JUCE_MAC
        if (auto* t = o.getTargetComponent()) return t->getTopLevelComponent();
        if (auto* w = juce::TopLevelWindow::getActiveTopLevelWindow()) return w;
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i); w != nullptr && w->isShowing()) return w;
       #endif
        return nullptr;
    }

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel() { refresh(); }
        juce::Component* getParentComponentForMenuOptions (const juce::PopupMenu::Options& o) override { return menuParentFor (o); }

        // (re)applies the current theme's colours to every control kind
        void refresh()
        {
            setColourScheme ({ panel, bg, panelHi, grid, text, accent, juce::Colours::white, accent, text });

            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, accent);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, bg);
            setColour (juce::Slider::thumbColourId, accent);
            setColour (juce::Slider::trackColourId, accent.withAlpha (0.7f));
            setColour (juce::Slider::backgroundColourId, grid);
            setColour (juce::Slider::rotarySliderFillColourId, accent);
            setColour (juce::Slider::rotarySliderOutlineColourId, grid);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxBackgroundColourId, panelHi);
            setColour (juce::Label::textColourId, text);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::TabbedButtonBar::tabOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TabbedButtonBar::frontOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
            setColour (juce::ScrollBar::thumbColourId, gridBar);
            setColour (juce::TableHeaderComponent::backgroundColourId, panelHi);
            setColour (juce::TableHeaderComponent::textColourId, text);
            setColour (juce::TableHeaderComponent::outlineColourId, bg);
            setColour (juce::TableHeaderComponent::highlightColourId, accent.withAlpha (0.3f));
            setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, accent);
            setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.3f));
        }

        // ---- buttons -------------------------------------------------------
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            const auto onCol = b.findColour (juce::TextButton::buttonOnColourId);
            switch (style)
            {
                case Style::Hardware:
                {
                    auto face = on ? onCol.withMultipliedSaturation (0.8f).darker (0.15f) : panelHi.brighter (0.12f);
                    if (down) face = face.darker (0.2f);
                    surface (g, r.reduced (0.5f), face, ! down && ! on);
                    if (on)
                    {
                        // a lit LED strip on the key
                        g.setColour (onCol.brighter (0.4f).withAlpha (0.9f));
                        g.fillRoundedRectangle (r.withSizeKeepingCentre (juce::jmin (14.0f, r.getWidth() * 0.5f), 2.5f).withY (r.getY() + 3.0f), 1.2f);
                    }
                    break;
                }
                case Style::Flat:
                    if (on) { g.setColour (onCol); g.fillRect (r); }
                    else if (over || down) { g.setColour (text.withAlpha (down ? 0.18f : 0.1f)); g.fillRect (r); }
                    g.setColour (on ? onCol : text.withAlpha (over ? 0.9f : 0.55f));
                    g.drawRect (r, 1.5f);
                    break;
                case Style::Glass:
                {
                    const float rad = juce::jmin (radius(), r.getHeight() * 0.5f);
                    g.setColour ((on ? onCol : text).withAlpha (on ? 0.18f : over ? 0.08f : 0.03f));
                    g.fillRoundedRectangle (r, rad);
                    if (on || over)
                    {
                        g.setColour ((on ? onCol : text).withAlpha (on ? 0.25f : 0.1f));
                        g.drawRoundedRectangle (r.reduced (0.5f), rad, 3.5f);
                    }
                    g.setColour ((on ? onCol : text).withAlpha (on ? 0.95f : over ? 0.45f : 0.18f));
                    g.drawRoundedRectangle (r.reduced (1.5f), rad, 1.0f);
                    break;
                }
                case Style::Retro:
                    g.setColour (on ? panelHi.brighter (0.05f) : panelHi.brighter (0.12f));
                    g.fillRect (r);
                    bevel (g, r, down || on);
                    if (on) { g.setColour (onCol); g.fillRect (r.reduced (3.0f).removeFromBottom (2.0f)); }
                    break;
                case Style::Sticker:
                {
                    auto face = on ? onCol : over ? panelHi.brighter (0.2f) : panelHi.brighter (0.08f);
                    const float rad = juce::jmin (radius(), r.getHeight() * 0.5f);
                    if (! down) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (2.0f, 2.0f).withTrimmedRight (2.0f).withTrimmedBottom (2.0f), rad); }
                    auto body = down ? r.translated (2.0f, 2.0f).withTrimmedRight (2.0f).withTrimmedBottom (2.0f) : r.withTrimmedRight (2.0f).withTrimmedBottom (2.0f);
                    g.setColour (face);
                    g.fillRoundedRectangle (body, rad);
                    g.setColour (juce::Colours::black.withAlpha (0.9f));
                    g.drawRoundedRectangle (body.reduced (0.8f), rad, 1.6f);
                    break;
                }
                case Style::Clay:
                {
                    const float rad = juce::jmin (radius() * 0.75f, r.getHeight() * 0.42f);
                    auto body = r.reduced (3.0f);
                    if (on)
                    {
                        // the one coloured key, like "=": solid colour, raised
                        clayRaised (g, body, rad, 0.5f);
                        g.setColour (onCol.withAlpha (1.0f));
                        g.fillRoundedRectangle (body, rad);
                    }
                    else if (down) clayInset (g, body, rad, panel);
                    else
                    {
                        clayRaised (g, body, rad, over ? 0.65f : 0.5f);
                        g.setColour (panel);
                        g.fillRoundedRectangle (body, rad);
                    }
                    break;
                }
                case Style::Block:
                {
                    const auto col = b.getProperties()["compact"] ? accent : blockFor (b.getButtonText());
                    const float rad = juce::jmin (radius() * 0.8f, (r.getHeight() - 3.0f) * 0.5f);
                    blockShape (g, r, rad, on ? col : over ? panelHi.darker (0.04f) : panelHi, down, r.getHeight() < 26.0f ? 2.5f : 3.5f);
                    break;
                }
                case Style::Tiles:
                {
                    const auto col = b.getProperties()["compact"] ? accent : blockFor (b.getButtonText());
                    auto face = on ? col : col.interpolatedWith (panelHi, 0.72f);
                    if (over && ! on) face = face.brighter (0.15f);
                    if (down) face = face.darker (0.2f);
                    g.setColour (face);
                    g.fillRoundedRectangle (r.reduced (1.0f), 3.0f);
                    break;
                }
                case Style::Keycap:
                {
                    const auto face = on ? onCol : over ? panelHi.brighter (0.08f) : panelHi;
                    keycap (g, r.reduced (1.0f), juce::jmin (radius(), r.getHeight() * 0.3f), face, down, r.getHeight() < 26.0f ? 3.0f : 4.0f);
                    break;
                }
                case Style::Pixel:
                {
                    auto body = down ? r.translated (2.0f, 2.0f) : r;
                    if (! down) { g.setColour (text); g.fillPath (pixelRect (r.translated (2.0f, 2.0f))); }
                    pixelBox (g, body.withTrimmedRight (2.0f).withTrimmedBottom (2.0f), on ? onCol : over ? panelHi.darker (0.06f) : panelHi, text);
                    break;
                }
                case Style::Aqua:
                {
                    const float rad = (r.getHeight() - 2.0f) * 0.5f;
                    gel (g, r.reduced (1.0f), rad, on ? onCol : juce::Colour (0xfff4f6f9).interpolatedWith (panelHi, 0.3f), down);
                    break;
                }
                case Style::Hairline:
                    if (on) { g.setColour (onCol); g.fillRect (r.removeFromBottom (1.5f).reduced (4.0f, 0.0f)); }
                    else if (over || down) { g.setColour (text.withAlpha (0.35f)); g.fillRect (r.removeFromBottom (1.0f).reduced (4.0f, 0.0f)); }
                    break;
                default:
                    if (on)
                    {
                        g.setColour (onCol.withAlpha (down ? 0.32f : over ? 0.26f : 0.2f));
                        g.fillRoundedRectangle (r, 5.0f);
                    }
                    else if (down || over)
                    {
                        g.setColour (text.withAlpha (down ? 0.10f : 0.055f));
                        g.fillRoundedRectangle (r, 5.0f);
                    }
                    break;
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down) override
        {
            const bool on = b.getToggleState();
            auto c = on ? b.findColour (juce::TextButton::buttonOnColourId).brighter (0.25f) : b.findColour (juce::TextButton::textColourOffId);
            if ((style == Style::Flat || style == Style::Sticker) && on) c = bg.getPerceivedBrightness() < 0.5f ? bg : text;
            if (style == Style::Hardware && on) c = juce::Colours::white;
            if (style == Style::Block) c = juce::Colour (0xff111111);
            if (style == Style::Keycap) c = on ? inkOn (b.findColour (juce::TextButton::buttonOnColourId)) : text;
            if (style == Style::Pixel) c = on ? inkOn (b.findColour (juce::TextButton::buttonOnColourId)) : text;
            if (style == Style::Aqua) c = on ? juce::Colours::white : text;
            if (style == Style::Tiles) c = on ? inkOn (b.getProperties()["compact"] ? accent : blockFor (b.getButtonText())) : text;
            if (style == Style::Clay) c = on ? inkOn (b.findColour (juce::TextButton::buttonOnColourId)) : text.withAlpha (0.72f);
            if (! b.isEnabled()) c = c.withMultipliedAlpha (0.4f);
            else if (over && ! on) c = c.brighter (0.15f);
            g.setColour (c);
            g.setFont (getTextButtonFont (b, b.getHeight()));
            auto r = b.getLocalBounds().reduced (4, 2);
            if (style == Style::Sticker) { r = r.withTrimmedRight (2).withTrimmedBottom (2); if (down) r.translate (2, 2); }
            if (style == Style::Block) { const int sh = b.getHeight() < 26 ? 2 : 3; r = r.withTrimmedRight (sh).withTrimmedBottom (sh); if (down) r.translate (sh, sh); }
            if (style == Style::Keycap) { const int lip = b.getHeight() < 26 ? 3 : 4; r = r.withTrimmedBottom (lip); if (down) r.translate (0, (int) (lip * 0.7f)); }
            if (style == Style::Pixel) { r = r.withTrimmedRight (2).withTrimmedBottom (2); if (down) r.translate (2, 2); }
            if (style == Style::Retro && (down || on)) r.translate (1, 1);
            const auto t = (style == Style::Flat || style == Style::Keycap || style == Style::Pixel) ? b.getButtonText().toUpperCase() : b.getButtonText();
            g.drawFittedText (t, r, juce::Justification::centred, 1);
        }

        // ---- menus ---------------------------------------------------------
        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            const bool over = box.isMouseOver (true);
            switch (style)
            {
                case Style::Studio:
                    g.setColour (over ? text.withAlpha (0.07f) : text.withAlpha (0.035f));
                    g.fillRoundedRectangle (r, 5.0f);
                    break;
                case Style::Retro:
                    g.setColour (bg.brighter (0.06f)); g.fillRect (r); bevel (g, r, true);
                    { auto btn = r.removeFromRight (18.0f).reduced (2.0f); g.setColour (panelHi.brighter (0.12f)); g.fillRect (btn); bevel (g, btn, false); }
                    break;
                case Style::Hairline:
                    g.setColour (text.withAlpha (over ? 0.45f : 0.22f));
                    g.fillRect (r.removeFromBottom (1.0f));
                    break;
                case Style::Clay:
                    clayInset (g, r, juce::jmin (10.0f, r.getHeight() * 0.5f), panel);
                    break;
                case Style::Block:
                    blockShape (g, r, juce::jmin (8.0f, r.getHeight() * 0.4f), panelHi, false, 2.5f);
                    break;
                case Style::Keycap:  well (g, r, 6.0f, panel); break;
                case Style::Tiles:   g.setColour (panelHi); g.fillRoundedRectangle (r, 3.0f); break;
                case Style::Pixel:   pixelBox (g, r, panelHi, text); break;
                case Style::Aqua:    gel (g, r, r.getHeight() * 0.5f, juce::Colour (0xfff4f6f9).interpolatedWith (panelHi, 0.3f)); break;
                default:
                    surface (g, r, over ? panelHi.brighter (0.08f) : panelHi, style == Style::Hardware || style == Style::Sticker);
                    break;
            }
            juce::Path arrow;
            const float cx = (float) w - (style == Style::Sticker ? 16.0f : 14.0f), cy = (float) h * 0.5f - (style == Style::Sticker ? 1.0f : 0.0f);
            arrow.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
            g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.8f : 0.3f));
            g.fillPath (arrow);
        }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
            g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
            switch (style)
            {
                case Style::Retro:    bevel (g, r, false); bevel (g, r.reduced (1.0f), false, 0.4f); break;
                case Style::Flat:     g.setColour (text.withAlpha (0.8f)); g.drawRect (r, 2.0f); break;
                case Style::Sticker:  g.setColour (juce::Colours::black); g.drawRect (r, 2.0f); break;
                case Style::Glass:    g.setColour (accent2.withAlpha (0.5f)); g.drawRect (r, 1.0f); break;
                case Style::Hardware: g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRect (r, 1.0f);
                                      g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawHorizontalLine (1, 1.0f, (float) w - 1); break;
                case Style::Hairline: g.setColour (text.withAlpha (0.2f)); g.drawRect (r, 1.0f); break;
                case Style::Block:    g.setColour (juce::Colour (0xff111111)); g.drawRect (r, 2.5f); break;
                case Style::Clay:     g.setColour (juce::Colours::white.withAlpha (0.4f)); g.drawRect (r, 1.0f); break;
                case Style::Pixel:    g.setColour (text); g.drawRect (r, 2.0f); break;
                case Style::Keycap:   g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRect (r, 1.0f); break;
                case Style::Aqua:     g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawRect (r, 1.0f); break;
                default: break;
            }
        }

        // ---- knobs ---------------------------------------------------------
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.5f);
            const float size = juce::jmin (r.getWidth(), r.getHeight());
            auto box = r.withSizeKeepingCentre (size, size);
            float ring = juce::jlimit (2.0f, 4.0f, size * 0.11f);
            if (style == Style::Flat) ring = juce::jlimit (3.0f, 6.0f, size * 0.16f);
            if (style == Style::Hairline) ring = 1.0f;
            const auto c = box.getCentre();
            const float radius_ = size * 0.5f - ring * 0.5f;

            const bool bipolar = juce::approximatelyEqual (s.getMinimum(), -s.getMaximum());
            const float angle = startAngle + pos * (endAngle - startAngle);
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            const auto fill = s.isEnabled() ? s.findColour (juce::Slider::rotarySliderFillColourId) : grid;
            const auto cap = style == Style::Flat ? juce::PathStrokeType::butt : juce::PathStrokeType::rounded;

            auto arc = [&] (float a0, float a1, float rad, float thick, juce::Colour col)
            {
                if (std::abs (a1 - a0) < 0.01f) return;
                juce::Path p;
                p.addCentredArc (c.x, c.y, rad, rad, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1), true);
                g.setColour (col);
                g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, cap));
            };

            if (style == Style::Hardware)
            {
                // a machined metal knob: knurled skirt, brushed cap, a black pointer line; the value as a thin arc outside
                arc (startAngle, endAngle, radius_, 1.6f, juce::Colours::black.withAlpha (0.5f));
                arc (from, angle, radius_, 1.8f, fill);
                const float bodyR = radius_ - 3.0f;
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.fillEllipse (c.x - bodyR + 1, c.y - bodyR + 2, bodyR * 2, bodyR * 2);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8d8dc), c.x, c.y - bodyR, juce::Colour (0xff55575c), c.x, c.y + bodyR, false));
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                for (int k = 0; k < 24; ++k)
                {
                    const float a = angle + k * juce::MathConstants<float>::twoPi / 24.0f;
                    g.drawLine (juce::Line<float> (c.getPointOnCircumference (bodyR * 0.82f, a), c.getPointOnCircumference (bodyR, a)), 0.8f);
                }
                const float capR = bodyR * 0.72f;
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f2f4), c.x - capR, c.y - capR, juce::Colour (0xff8a8c92), c.x + capR, c.y + capR, false));
                g.fillEllipse (c.x - capR, c.y - capR, capR * 2, capR * 2);
                g.setColour (juce::Colour (0xff141414));
                g.drawLine (juce::Line<float> (c.getPointOnCircumference (capR * 0.25f, angle), c.getPointOnCircumference (bodyR * 0.95f, angle)), juce::jmax (1.5f, size * 0.07f));
                return;
            }

            if (style == Style::Retro)
            {
                arc (from, angle, radius_, ring, fill);
                const float bodyR = radius_ - ring;
                g.setColour (panelHi.brighter (0.12f));
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
                juce::Path hi, lo;
                hi.addCentredArc (c.x, c.y, bodyR - 0.5f, bodyR - 0.5f, 0.0f, -2.36f, 0.79f, true);
                lo.addCentredArc (c.x, c.y, bodyR - 0.5f, bodyR - 0.5f, 0.0f, 0.79f, 3.93f, true);
                g.setColour (juce::Colours::white.withAlpha (0.5f)); g.strokePath (hi, juce::PathStrokeType (1.0f));
                g.setColour (juce::Colours::black.withAlpha (0.7f)); g.strokePath (lo, juce::PathStrokeType (1.0f));
                const auto tip = c.getPointOnCircumference (bodyR * 0.62f, angle);
                g.setColour (text);
                g.fillRect (juce::Rectangle<float> (3.0f, 3.0f).withCentre (tip));
                return;
            }

            if (style == Style::Glass)
            {
                arc (startAngle, endAngle, radius_, ring, text.withAlpha (0.08f));
                arc (from, angle, radius_, ring * 3.0f, fill.withAlpha (0.18f));   // the glow
                arc (from, angle, radius_, ring, fill);
                const float bodyR = radius_ - ring * 1.4f;
                g.setColour (panelHi.withAlpha (0.5f));
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
                g.setColour (fill.withAlpha (0.35f));
                g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2, 1.0f);
                g.setColour (fill.brighter (0.4f));
                g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (c.getPointOnCircumference (bodyR * 0.65f, angle)));
                return;
            }

            if (style == Style::Sticker)
            {
                const float bodyR = radius_ - 1.5f;
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                g.fillEllipse (c.x - bodyR + 2, c.y - bodyR + 2, bodyR * 2, bodyR * 2);
                g.setColour (fill);
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
                // the unfilled part of the range as a darker wedge
                juce::Path rest;
                rest.addPieSegment (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2, juce::jmax (angle, from), endAngle, 0.0f);
                g.setColour (panelHi.brighter (0.1f));
                g.fillPath (rest);
                if (bipolar && angle > from) { juce::Path left; left.addPieSegment (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2, startAngle, from, 0.0f); g.fillPath (left); }
                g.setColour (juce::Colours::black);
                g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2, 1.8f);
                g.drawLine (juce::Line<float> (c, c.getPointOnCircumference (bodyR, angle)), 2.2f);
                return;
            }

            if (style == Style::Clay)
            {
                // a soft dome pushed up out of the surface, with a thin coloured track pressed in around it
                arc (startAngle, endAngle, radius_, 2.0f, juce::Colours::black.withAlpha (0.08f));
                arc (from, angle, radius_, 2.0f, fill);
                const float bodyR = radius_ - 4.0f;
                auto ball = juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c);
                clayRaised (g, ball, bodyR, 0.45f);
                g.setColour (panel);
                g.fillEllipse (ball);
                g.setColour (fill);
                g.fillEllipse (juce::Rectangle<float> (juce::jmax (3.0f, size * 0.1f), juce::jmax (3.0f, size * 0.1f)).withCentre (c.getPointOnCircumference (bodyR * 0.62f, angle)));
                return;
            }

            if (style == Style::Keycap)
            {
                // a round key: darker base below, a face with a cream line
                arc (from, angle, radius_, 2.0f, fill);
                const float bodyR = radius_ - 4.0f;
                auto base = juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c).translated (0, 2.0f);
                g.setColour (panelHi.darker (0.55f)); g.fillEllipse (base);
                auto face = base.translated (0, -3.0f);
                g.setColour (panelHi); g.fillEllipse (face);
                g.setColour (text);
                g.drawLine (juce::Line<float> (face.getCentre().getPointOnCircumference (bodyR * 0.2f, angle), face.getCentre().getPointOnCircumference (bodyR * 0.85f, angle)), 2.0f);
                return;
            }

            if (style == Style::Pixel)
            {
                // an octagon dial with a square pointer, and the value as a row of pixel ticks
                const float bodyR = radius_ - 3.0f;
                juce::Path oct;
                for (int k = 0; k < 8; ++k)
                {
                    const auto pnt = c.getPointOnCircumference (bodyR, k * juce::MathConstants<float>::twoPi / 8.0f + juce::MathConstants<float>::pi / 8.0f);
                    if (k == 0) oct.startNewSubPath (std::round (pnt.x), std::round (pnt.y)); else oct.lineTo (std::round (pnt.x), std::round (pnt.y));
                }
                oct.closeSubPath();
                g.setColour (panelHi); g.fillPath (oct);
                g.setColour (text); g.strokePath (oct, juce::PathStrokeType (2.0f));
                const int ticks = 9;
                for (int k = 0; k < ticks; ++k)
                {
                    const float a = startAngle + (endAngle - startAngle) * (float) k / (float) (ticks - 1);
                    const bool lit = bipolar ? (a >= juce::jmin (from, angle) - 0.01f && a <= juce::jmax (from, angle) + 0.01f) : a <= angle + 0.01f;
                    g.setColour (lit ? fill : text.withAlpha (0.25f));
                    g.fillRect (juce::Rectangle<float> (2.0f, 2.0f).withCentre (c.getPointOnCircumference (radius_ + 0.5f, a)));
                }
                g.setColour (text);
                g.fillRect (juce::Rectangle<float> (3.0f, 3.0f).withCentre (c.getPointOnCircumference (bodyR * 0.55f, angle)));
                return;
            }

            if (style == Style::Aqua)
            {
                arc (startAngle, endAngle, radius_, 2.5f, juce::Colours::black.withAlpha (0.12f));
                arc (from, angle, radius_, 2.5f, fill);
                const float bodyR = radius_ - 4.0f;
                orb (g, juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c), juce::Colour (0xffdfe5ec));
                g.setColour (fill.darker (0.2f));
                g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (c.getPointOnCircumference (bodyR * 0.6f, angle)));
                return;
            }

            if (style == Style::Block)
            {
                // a white disc with a thick outline and a hard shadow, the value as a coloured slice
                const float bodyR = radius_ - 1.5f;
                auto disc = juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c).translated (-1.0f, -1.0f);
                g.setColour (juce::Colour (0xff111111));
                g.fillEllipse (disc.translated (2.5f, 2.5f));
                g.setColour (panelHi);
                g.fillEllipse (disc);
                if (std::abs (angle - from) > 0.01f)
                {
                    juce::Path wedge;
                    wedge.addPieSegment (disc.getX(), disc.getY(), disc.getWidth(), disc.getHeight(), juce::jmin (from, angle), juce::jmax (from, angle), 0.0f);
                    g.setColour (fill);
                    g.fillPath (wedge);
                }
                g.setColour (juce::Colour (0xff111111));
                g.drawEllipse (disc, 2.0f);
                g.drawLine (juce::Line<float> (disc.getCentre(), disc.getCentre().getPointOnCircumference (bodyR, angle)), 2.2f);
                return;
            }

            if (style == Style::Tiles)
            {
                // a dark dot inside a thick yellow ring; the value in blue
                arc (startAngle, endAngle, radius_ - 1.0f, 4.0f, accent.withAlpha (0.35f));
                arc (from, angle, radius_ - 1.0f, 4.0f, juce::Colour (0xff6cb4ff));
                const float bodyR = radius_ - 5.0f;
                g.setColour (panelHi.darker (0.3f));
                g.fillEllipse (juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c));
                g.setColour (accent);
                g.fillEllipse (juce::Rectangle<float> (3.5f, 3.5f).withCentre (c.getPointOnCircumference (bodyR * 0.55f, angle)));
                return;
            }

            if (style == Style::Hairline)
            {
                arc (startAngle, endAngle, radius_, 1.0f, text.withAlpha (0.22f));
                arc (from, angle, radius_, 2.0f, fill);
                g.setColour (text);
                g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (c.getPointOnCircumference (radius_ - 4.0f, angle)));
                return;
            }

            // Studio and Brutalist: a body with a pointer, a track ring and a value arc
            arc (startAngle, endAngle, radius_, ring, style == Style::Flat ? text.withAlpha (0.25f) : grid.brighter (0.25f));
            arc (from, angle, radius_, ring, fill);
            const float bodyR = radius_ - ring * 0.9f;
            if (style == Style::Flat)
            {
                g.setColour (panel);
                g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
                g.setColour (text);
                g.drawLine (juce::Line<float> (c, c.getPointOnCircumference (bodyR, angle)), juce::jmax (2.0f, size * 0.1f));
                return;
            }
            g.setColour (panelHi.brighter (0.12f));
            g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
            g.setColour (bg.withAlpha (0.6f));
            g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);
            const auto tip = c.getPointOnCircumference (bodyR * 0.85f, angle);
            const auto base = c.getPointOnCircumference (bodyR * 0.2f, angle);
            g.setColour (pointer.withAlpha (0.9f));
            g.drawLine ({ base, tip }, juce::jmax (1.5f, size * 0.07f));
        }

        // ---- faders --------------------------------------------------------
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                               juce::Slider::SliderStyle st, juce::Slider& s) override
        {
            if (st != juce::Slider::LinearHorizontal && st != juce::Slider::LinearVertical)
            {
                juce::LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, st, s);
                return;
            }
            const bool vert = st == juce::Slider::LinearVertical;
            const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
            const auto fill = s.isEnabled() ? s.findColour (juce::Slider::trackColourId).withAlpha (1.0f) : grid;
            const float trackW = style == Style::Flat ? 6.0f : style == Style::Sticker ? 8.0f : style == Style::Hairline ? 1.0f
                               : style == Style::Clay ? 10.0f : style == Style::Block ? 10.0f
                               : style == Style::Tiles ? 8.0f : style == Style::Keycap ? 6.0f : style == Style::Pixel ? 6.0f : style == Style::Aqua ? 7.0f
                               : style == Style::Hardware || style == Style::Retro ? 5.0f : 4.0f;
            auto track = vert ? area.withSizeKeepingCentre (trackW, area.getHeight()) : area.withSizeKeepingCentre (area.getWidth(), trackW);
            const float start = vert ? area.getBottom() : area.getX();
            auto valueRect = vert ? track.withTop (sliderPos) : track.withRight (sliderPos);
            juce::ignoreUnused (start);

            // the groove
            switch (style)
            {
                case Style::Hardware: g.setColour (juce::Colours::black.withAlpha (0.8f)); g.fillRoundedRectangle (track, 2.0f);
                                      g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (track.expanded (1.0f), 2.5f, 1.0f); break;
                case Style::Retro:    g.setColour (bg); g.fillRect (track); bevel (g, track, true); break;
                case Style::Flat:     g.setColour (text.withAlpha (0.18f)); g.fillRect (track); break;
                case Style::Sticker:  g.setColour (panel); g.fillRoundedRectangle (track, trackW * 0.5f);
                                      g.setColour (juce::Colours::black); g.drawRoundedRectangle (track, trackW * 0.5f, 1.5f); break;
                case Style::Hairline: g.setColour (text.withAlpha (0.25f)); g.fillRect (track); break;
                case Style::Glass:    g.setColour (text.withAlpha (0.08f)); g.fillRoundedRectangle (track, 2.0f); break;
                case Style::Clay:     clayInset (g, track, trackW * 0.5f, panel); break;
                case Style::Keycap:   g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (track, 3.0f); break;
                case Style::Pixel:    g.setColour (text); g.fillRect (track); g.setColour (panel); g.fillRect (track.reduced (2.0f)); break;
                case Style::Aqua:     g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (track, trackW * 0.5f);
                                      g.setColour (juce::Colours::black.withAlpha (0.2f)); g.drawRoundedRectangle (track, trackW * 0.5f, 1.0f); break;
                case Style::Block:    g.setColour (panelHi); g.fillRoundedRectangle (track, trackW * 0.5f);
                                      g.setColour (juce::Colour (0xff111111)); g.drawRoundedRectangle (track, trackW * 0.5f, 2.0f); break;
                case Style::Tiles:    g.setColour (accent.withAlpha (0.32f)); g.fillRect (track); break;
                default:              g.setColour (grid); g.fillRoundedRectangle (track, 2.0f); break;
            }
            // the value
            if (style != Style::Hardware && style != Style::Retro)
            {
                if (style == Style::Glass) { g.setColour (fill.withAlpha (0.2f)); g.fillRoundedRectangle (valueRect.expanded (vert ? 3.0f : 0.0f, vert ? 0.0f : 3.0f), 3.0f); }
                g.setColour (fill);
                if (style == Style::Flat || style == Style::Pixel) g.fillRect (style == Style::Pixel ? valueRect.reduced (2.0f) : valueRect);
                else if (style == Style::Aqua) gel (g, valueRect, trackW * 0.5f, fill);
                else if (style == Style::Tiles) { g.setColour (juce::Colour (0xff6cb4ff)); g.fillRect (valueRect); }
                else if (style == Style::Block) { g.fillRoundedRectangle (valueRect, trackW * 0.5f); g.setColour (juce::Colour (0xff111111)); g.drawRoundedRectangle (valueRect, trackW * 0.5f, 2.0f); }
                else if (style == Style::Clay) g.fillRoundedRectangle (valueRect.reduced (3.0f), (trackW - 6.0f) * 0.5f);
                else g.fillRoundedRectangle (valueRect, juce::jmin (trackW * 0.5f, 2.0f));
            }
            // the thumb / fader cap
            const auto pt = vert ? juce::Point<float> (area.getCentreX(), sliderPos) : juce::Point<float> (sliderPos, area.getCentreY());
            switch (style)
            {
                case Style::Hardware:
                case Style::Retro:
                {
                    // a fader cap with grip lines
                    auto capR = vert ? juce::Rectangle<float> (juce::jmin (area.getWidth(), 26.0f), 12.0f).withCentre (pt)
                                     : juce::Rectangle<float> (10.0f, juce::jmin (area.getHeight(), 18.0f)).withCentre (pt);
                    if (style == Style::Hardware)
                    {
                        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (capR.translated (0, 2), 2.0f);
                        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe4e4e6), capR.getX(), capR.getY(), juce::Colour (0xff5c5e63), capR.getX(), capR.getBottom(), false));
                        g.fillRoundedRectangle (capR, 2.0f);
                        g.setColour (juce::Colour (0xff111111));
                        if (vert) g.fillRect (capR.withSizeKeepingCentre (capR.getWidth() - 4.0f, 1.6f));
                        else      g.fillRect (capR.withSizeKeepingCentre (1.6f, capR.getHeight() - 4.0f));
                    }
                    else
                    {
                        g.setColour (panelHi.brighter (0.12f)); g.fillRect (capR); bevel (g, capR, false);
                        g.setColour (juce::Colours::black.withAlpha (0.6f));
                        if (vert) g.fillRect (capR.withSizeKeepingCentre (capR.getWidth() - 6.0f, 1.0f));
                        else      g.fillRect (capR.withSizeKeepingCentre (1.0f, capR.getHeight() - 6.0f));
                    }
                    break;
                }
                case Style::Flat:
                {
                    auto t = juce::Rectangle<float> (vert ? 16.0f : 8.0f, vert ? 8.0f : 16.0f).withCentre (pt);
                    g.setColour (text); g.fillRect (t);
                    break;
                }
                case Style::Sticker:
                {
                    auto t = juce::Rectangle<float> (16.0f, 16.0f).withCentre (pt);
                    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (t.translated (2, 2));
                    g.setColour (fill); g.fillEllipse (t);
                    g.setColour (juce::Colours::black); g.drawEllipse (t, 1.8f);
                    break;
                }
                case Style::Clay:
                {
                    auto t = juce::Rectangle<float> (18.0f, 18.0f).withCentre (pt);
                    clayRaised (g, t, 9.0f, 0.45f);
                    g.setColour (panel); g.fillEllipse (t);
                    break;
                }
                case Style::Keycap:
                {
                    auto t = vert ? juce::Rectangle<float> (juce::jmin (area.getWidth(), 24.0f), 16.0f).withCentre (pt)
                                  : juce::Rectangle<float> (12.0f, juce::jmin (area.getHeight(), 20.0f)).withCentre (pt);
                    keycap (g, t, 3.0f, panelHi.brighter (0.05f), false, 3.0f);
                    g.setColour (text.withAlpha (0.8f));
                    if (vert) g.fillRect (t.withTrimmedBottom (3.0f).withSizeKeepingCentre (t.getWidth() - 8.0f, 1.5f));
                    break;
                }
                case Style::Pixel:
                {
                    auto t = juce::Rectangle<float> (vert ? 16.0f : 10.0f, vert ? 10.0f : 16.0f).withCentre (pt);
                    pixelBox (g, t, panelHi, text);
                    break;
                }
                case Style::Tiles:
                {
                    auto t = vert ? juce::Rectangle<float> (juce::jmin (area.getWidth(), 22.0f), 9.0f).withCentre (pt)
                                  : juce::Rectangle<float> (9.0f, juce::jmin (area.getHeight(), 18.0f)).withCentre (pt);
                    g.setColour (record); g.fillRect (t);
                    break;
                }
                case Style::Aqua:
                {
                    orb (g, juce::Rectangle<float> (16.0f, 16.0f).withCentre (pt), juce::Colour (0xffe9edf2));
                    break;
                }
                case Style::Block:
                {
                    auto t = juce::Rectangle<float> (18.0f, 18.0f).withCentre (pt);
                    g.setColour (juce::Colour (0xff111111)); g.fillEllipse (t.translated (2.5f, 2.5f));
                    g.setColour (panelHi); g.fillEllipse (t);
                    g.setColour (juce::Colour (0xff111111)); g.drawEllipse (t, 2.2f);
                    break;
                }
                case Style::Hairline:
                {
                    g.setColour (text);
                    if (vert) g.fillRect (juce::Rectangle<float> (14.0f, 2.0f).withCentre (pt));
                    else      g.fillRect (juce::Rectangle<float> (2.0f, 12.0f).withCentre (pt));
                    break;
                }
                case Style::Glass:
                {
                    auto t = juce::Rectangle<float> (14.0f, 14.0f).withCentre (pt);
                    g.setColour (fill.withAlpha (0.25f)); g.fillEllipse (t.expanded (4.0f));
                    g.setColour (fill.brighter (0.3f)); g.fillEllipse (t);
                    break;
                }
                default:
                {
                    auto t = juce::Rectangle<float> (12.0f, 12.0f).withCentre (pt);
                    g.setColour (s.findColour (juce::Slider::thumbColourId));
                    g.fillEllipse (t);
                    break;
                }
            }
        }

        juce::Font getTextButtonFont (juce::TextButton& b, int h) override
        {
            return font (b.getProperties()["compact"] ? 12.5f : juce::jmin (14.0f, h * 0.55f), true);
        }

        // ---- tabs ----------------------------------------------------------
        void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (2.0f, 4.0f);
            const bool front = b.isFrontTab();
            switch (style)
            {
                case Style::Studio:
                    if (front || over) { g.setColour (front ? panelHi : panelHi.withAlpha (0.5f)); g.fillRoundedRectangle (r, 5.0f); }
                    break;
                case Style::Hairline:
                    break;
                case Style::Retro:
                    g.setColour (front ? panelHi.brighter (0.12f) : panelHi); g.fillRect (r); bevel (g, r, ! front);
                    break;
                case Style::Block:
                    if (front) blockShape (g, r, 10.0f, blockFor (b.getButtonText()), false, 3.0f);
                    break;
                case Style::Clay:
                    if (front) { clayRaised (g, r.reduced (3.0f), 10.0f, 0.4f); g.setColour (panel); g.fillRoundedRectangle (r.reduced (3.0f), 10.0f); }
                    break;
                case Style::Keycap:  keycap (g, r, 6.0f, front ? panelHi.brighter (0.06f) : panel, ! front, 3.0f); break;
                case Style::Pixel:   if (front || over) pixelBox (g, r, front ? accent : panelHi, text); break;
                case Style::Aqua:    if (front) gel (g, r, r.getHeight() * 0.5f, accent); break;
                case Style::Tiles:   if (front) { g.setColour (accent); g.fillRoundedRectangle (r.reduced (2.0f), 3.0f); } break;
                default:
                    if (front || over) surface (g, r, front ? panelHi.brighter (0.06f) : panelHi.withAlpha (0.6f), front && (style == Style::Hardware || style == Style::Sticker), front && style != Style::Flat);
                    break;
            }
            g.setColour (front ? (style == Style::Block ? juce::Colour (0xff111111) : style == Style::Aqua ? juce::Colours::white
                                  : (style == Style::Pixel || style == Style::Tiles) ? inkOn (accent) : text) : textDim);
            g.setFont (font (13.0f, true));
            auto tr = r;
            if ((style == Style::Sticker || style == Style::Block) && front) tr = tr.withTrimmedRight (3.0f).withTrimmedBottom (3.0f);
            g.drawText (style == Style::Flat ? b.getButtonText().toUpperCase() : b.getButtonText(), tr, juce::Justification::centred);
            if (front && (style == Style::Studio || style == Style::Hairline))
            {
                g.setColour (accent);
                g.fillRect (r.getX() + 10, r.getBottom() - 2, r.getWidth() - 20, style == Style::Hairline ? 1.0f : 2.0f);
            }
        }

        // ---- scrollbars ----------------------------------------------------
        void drawScrollbar (juce::Graphics& g, juce::ScrollBar& sb, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override
        {
            if (style != Style::Retro && style != Style::Flat && style != Style::Sticker)
            {
                juce::LookAndFeel_V4::drawScrollbar (g, sb, x, y, w, h, vertical, thumbStart, thumbSize, over, down);
                return;
            }
            auto thumb = vertical ? juce::Rectangle<float> ((float) x, (float) thumbStart, (float) w, (float) thumbSize)
                                  : juce::Rectangle<float> ((float) thumbStart, (float) y, (float) thumbSize, (float) h);
            if (style == Style::Retro) { g.setColour (panelHi.brighter (0.12f)); g.fillRect (thumb); bevel (g, thumb, false); }
            else if (style == Style::Flat) { g.setColour (text.withAlpha (over || down ? 0.7f : 0.45f)); g.fillRect (thumb.reduced (1.0f)); }
            else { g.setColour (accent); g.fillRoundedRectangle (thumb.reduced (1.0f), 4.0f); g.setColour (juce::Colours::black); g.drawRoundedRectangle (thumb.reduced (1.0f), 4.0f, 1.5f); }
        }
    };

    inline void setStyleIndex (int i)
    {
        style = styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, i)].s;
    }
    inline void loadSavedTheme()
    {
        const auto f = themeFile();
        juce::StringArray lines;
        if (f.existsAsFile()) lines.addLines (f.loadFileAsString());
        setPalette (indexOf (lines[0].trim()));
        setStyleIndex (styleIndexOf (lines[1].trim()));
    }
    inline void saveTheme()
    {
        const auto f = themeFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText (juce::String (current().id) + "\n" + currentStyle().id + "\n");
    }

    inline bool fontLight() { return style == Style::Clay; }
    inline bool fontHeavy() { return style == Style::Block || style == Style::Tiles || style == Style::Keycap || style == Style::Pixel; }
    inline bool styleWantsMono() { return style == Style::Keycap || style == Style::Pixel; }
}
