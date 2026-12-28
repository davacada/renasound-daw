#include "LcsLook.h"
#include "BinaryData.h"

namespace rs::lcs::ui
{

// ---------------------------------------------------------------- type
juce::Font font (float height, Weight w)
{
    static juce::Typeface::Ptr faces[4];
    static bool loaded = false;
    if (! loaded)
    {
        loaded = true;
        faces[0] = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansRegular_ttf, (size_t) BinaryData::InstrumentSansRegular_ttfSize);
        faces[1] = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansSemiBold_ttf, (size_t) BinaryData::InstrumentSansSemiBold_ttfSize);
        faces[2] = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansBold_ttf, (size_t) BinaryData::InstrumentSansBold_ttfSize);
        faces[3] = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansBoldItalic_ttf, (size_t) BinaryData::InstrumentSansBoldItalic_ttfSize);
    }
    const int i = (int) w;
    if (faces[i] != nullptr) return juce::Font (juce::FontOptions (faces[i]).withHeight (height));
    // fallback: the system sans in the nearest style
    const int style = w == Weight::Regular ? juce::Font::plain : w == Weight::BoldItalic ? (juce::Font::bold | juce::Font::italic) : juce::Font::bold;
    return juce::Font (juce::FontOptions (height, style));
}

void drawRecess (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    // inner shadow from the top, light catching the lower lip
    juce::ColourGradient sh (juce::Colours::black.withAlpha (0.55f), r.getX(), r.getY(), juce::Colours::transparentBlack, r.getX(), r.getY() + 7, false);
    g.setGradientFill (sh);
    g.fillRoundedRectangle (r, radius);
    g.setColour (col::peel.withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    g.setColour (col::lime.withAlpha (0.18f));
    g.drawLine (r.getX() + radius, r.getBottom() + 0.5f, r.getRight() - radius, r.getBottom() + 0.5f, 1.0f);
}

void drawFaceplate (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    juce::ColourGradient gr (col::peel.brighter (0.08f), r.getX(), r.getY(), col::peel.darker (0.55f), r.getX(), r.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, radius);
    // fine metallic grain: a few faint horizontal lines (cheap, drawn with the panel)
    g.setColour (juce::Colours::white.withAlpha (0.018f));
    for (float y = r.getY() + 2; y < r.getBottom() - 2; y += 3) g.drawHorizontalLine ((int) y, r.getX() + radius, r.getRight() - radius);
    g.setColour (juce::Colours::white.withAlpha (0.07f));   // bevel: lit top edge
    g.drawLine (r.getX() + radius, r.getY() + 0.5f, r.getRight() - radius, r.getY() + 0.5f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

void drawCaps (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r, juce::Colour c, juce::Justification j, float height)
{
    g.setColour (c);
    g.setFont (font (height, Weight::SemiBold).withExtraKerningFactor (0.12f));
    g.drawText (text.toUpperCase(), r, j, true);
}

void drawEmblem (juce::Graphics& g, juce::Rectangle<float> r)
{
    // a lime cut across: rind, pith, eight segments, a few salt grains
    const auto c = r.getCentre();
    const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    g.setColour (col::lime);
    g.fillEllipse (juce::Rectangle<float> (2 * R, 2 * R).withCentre (c));
    g.setColour (col::white.withAlpha (0.85f));
    g.fillEllipse (juce::Rectangle<float> (2 * R * 0.84f, 2 * R * 0.84f).withCentre (c));
    const float inner = R * 0.76f;
    for (int i = 0; i < 8; ++i)
    {
        const float a0 = juce::MathConstants<float>::twoPi * (float) i / 8.0f + 0.07f, a1 = a0 + juce::MathConstants<float>::twoPi / 8.0f - 0.14f;
        juce::Path seg;
        seg.startNewSubPath (c.getPointOnCircumference (R * 0.12f, (a0 + a1) * 0.5f));
        seg.addCentredArc (c.x, c.y, inner, inner, 0, a0, a1);
        seg.closeSubPath();
        g.setColour (i % 2 == 0 ? col::citrus : col::citrus.brighter (0.15f));
        g.fillPath (seg);
    }
    g.setColour (col::lemon);
    g.fillEllipse (juce::Rectangle<float> (R * 0.16f, R * 0.16f).withCentre (c));
    g.setColour (col::white);
    for (auto p : { juce::Point<float> (0.95f, -0.85f), juce::Point<float> (1.12f, -0.62f), juce::Point<float> (0.78f, -1.06f) })
        g.fillRect (juce::Rectangle<float> (R * 0.09f, R * 0.09f).withCentre (c + p * R));
}

// ---------------------------------------------------------------- look
Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, col::obsidian);
    setColour (juce::TextEditor::textColourId, col::white);
    setColour (juce::TextEditor::highlightColourId, col::lime.withAlpha (0.6f));
    setColour (juce::TextEditor::highlightedTextColourId, col::white);
    setColour (juce::CaretComponent::caretColourId, col::lemon);
    setColour (juce::Label::textColourId, col::white);
    setColour (juce::ComboBox::textColourId, col::white);
    setColour (juce::PopupMenu::textColourId, col::white);
    setColour (juce::TooltipWindow::textColourId, col::white);
    setColour (juce::ToggleButton::textColourId, col::muted);
    setColour (juce::ScrollBar::thumbColourId, col::lime);
    setColour (juce::TextButton::textColourOffId, col::muted);
    setColour (juce::TextButton::textColourOnId, col::display);
}

static juce::String kindOf (juce::Button& b) { auto k = b.getProperties()["lcs"].toString(); return k.isEmpty() ? juce::String ("secondary") : k; }

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto kind = kindOf (b);
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState(), enabled = b.isEnabled();
    if (kind == "mode")
    {
        if (b.getProperties()["lcsDisabledMode"])   // not built yet: dashed outline, no fill
        {
            g.setColour (col::graphite.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 4);
            juce::Path p; p.addRoundedRectangle (r.reduced (1), 4);
            juce::Path dashed; const float d[] = { 3, 3 };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, d, 2);
            g.setColour (col::peel); g.fillPath (dashed);
            return;
        }
        if (on)
        {
            juce::ColourGradient gr (col::lemon.brighter (0.1f), r.getX(), r.getY(), col::lemon.darker (0.12f), r.getX(), r.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (r, 4);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (r, 4, 1);
        }
        else
        {
            g.setColour (over ? col::graphite.brighter (0.12f) : col::graphite);
            g.fillRoundedRectangle (r, 4);
            g.setColour (col::peel);
            g.drawRoundedRectangle (r, 4, 1);
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 4, r.getRight() - 4);
        }
        if (b.hasKeyboardFocus (false)) { g.setColour (col::lemon.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (2), 3, 1); }
        return;
    }
    if (kind == "flavour")
    {
        const double prog = b.getProperties().getWithDefault ("lcsProgress", -1.0);
        auto body = r.withTrimmedBottom (3);
        if (down) body = body.translated (0, 2);
        // the lip it sits on (depth)
        g.setColour (enabled ? col::lemon.darker (0.62f) : col::graphite.darker (0.3f));
        g.fillRoundedRectangle (r.withTrimmedTop (3), 6);
        const auto top = ! enabled ? col::lime.darker (0.35f) : prog >= 0 ? col::lemon.darker (0.28f) : over && ! down ? col::lemon.brighter (0.25f) : col::lemon;
        juce::ColourGradient gr (top.brighter (0.12f), body.getX(), body.getY(), top.darker (0.1f), body.getX(), body.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (body, 6);
        if (prog >= 0)
        {
            g.setColour (col::lemon);
            g.fillRoundedRectangle (body.withWidth ((float) (body.getWidth() * juce::jlimit (0.03, 1.0, prog))), 6);
        }
        g.setColour (juce::Colours::white.withAlpha (enabled ? 0.35f : 0.08f));
        g.drawHorizontalLine ((int) body.getY() + 1, body.getX() + 6, body.getRight() - 6);
        if (b.hasKeyboardFocus (false)) { g.setColour (col::display.withAlpha (0.7f)); g.drawRoundedRectangle (body.reduced (3), 4, 1.2f); }
        return;
    }
    if (kind == "chip")
    {
        g.setColour (on ? col::lime : over ? col::peel.brighter (0.2f) : col::peel);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        if (b.hasKeyboardFocus (false)) { g.setColour (col::lemon.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (1), r.getHeight() * 0.5f, 1); }
        return;
    }
    // secondary: dark lime, muted text
    auto body = down ? r.translated (0, 1) : r;
    juce::ColourGradient gr ((on ? col::lime : col::peel).brighter (over && enabled ? 0.18f : 0.06f), body.getX(), body.getY(),
                             (on ? col::lime : col::peel).darker (0.35f), body.getX(), body.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (body, 5);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (body, 5, 1);
    g.setColour (juce::Colours::white.withAlpha (enabled ? 0.06f : 0.02f));
    g.drawHorizontalLine ((int) body.getY() + 1, body.getX() + 5, body.getRight() - 5);
    if (b.hasKeyboardFocus (false)) { g.setColour (col::lemon.withAlpha (0.7f)); g.drawRoundedRectangle (body.reduced (2), 4, 1); }
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    const auto kind = kindOf (b);
    const bool enabled = b.isEnabled();
    auto r = b.getLocalBounds();
    if (kind == "flavour")
    {
        r = r.withTrimmedBottom (3);
        if (down) r = r.translated (0, 2);
        g.setColour (enabled ? col::display : col::muted.withAlpha (0.5f));
        g.setFont (font (size::flavour, Weight::Bold).withExtraKerningFactor (0.1f));
        g.drawText (b.getButtonText(), r, juce::Justification::centred);
        return;
    }
    if (kind == "mode")
    {
        const bool on = b.getToggleState();
        const bool off = b.getProperties()["lcsDisabledMode"];
        g.setColour (off ? col::muted.withAlpha (0.35f) : on ? col::display : col::muted);
        g.setFont (font (size::button, on ? Weight::Bold : Weight::SemiBold).withExtraKerningFactor (0.1f));
        g.drawText (b.getButtonText().toUpperCase(), r, juce::Justification::centred);
        return;
    }
    if (down && kind == "secondary") r = r.translated (0, 1);
    g.setColour (b.getToggleState() ? col::white : enabled ? col::muted : col::muted.withAlpha (0.35f));
    g.setFont (font (kind == "chip" ? size::small : size::button, Weight::SemiBold));
    g.drawText (b.getButtonText(), r.reduced (4, 0), juce::Justification::centred, true);
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds();
    auto box = r.removeFromLeft (r.getHeight()).toFloat().reduced (4);
    drawRecess (g, box, 3, col::display);
    if (b.getToggleState())
    {
        g.setColour (col::lemon);
        g.fillRoundedRectangle (box.reduced (3.5f), 1.5f);
    }
    if (b.hasKeyboardFocus (false)) { g.setColour (col::lemon.withAlpha (0.7f)); g.drawRoundedRectangle (box.expanded (1.5f), 3, 1); }
    g.setColour (b.isEnabled() ? (over ? col::white : col::muted) : col::muted.withAlpha (0.35f));
    g.setFont (font (size::small));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (2), juce::Justification::centredLeft, true);
}

// ---------------------------------------------------------------- knobs
// angles: JUCE's rotary convention (0 = 12 o'clock, clockwise)
static constexpr int kSegments = 32;

const juce::Image& Look::knobFace (int px)
{
    auto it = knobCache.find (px);
    if (it != knobCache.end()) return it->second;
    if (knobCache.size() > 6) knobCache.clear();   // resizing through many sizes: keep a few

    juce::Image img (juce::Image::ARGB, px, px, true);
    juce::Graphics g (img);
    const float d = (float) px, c = d * 0.5f;
    const float ring = d * 0.5f * 0.80f;          // knurled ring radius (the arc sits outside it)
    const float centre = ring * 0.62f;
    juce::Random rnd (7);

    // drop shadow
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillEllipse (c - ring - i * 0.6f + 1.5f, c - ring - i * 0.6f + 3.0f, 2 * (ring + i * 0.6f), 2 * (ring + i * 0.6f));
    }
    // brushed dark green ring
    {
        juce::ColourGradient gr (col::peel.brighter (0.35f), c - ring, c - ring, col::peel.darker (0.6f), c + ring, c + ring, false);
        g.setGradientFill (gr);
        g.fillEllipse (c - ring, c - ring, 2 * ring, 2 * ring);
        for (float rr = centre + 1; rr < ring - 1; rr += juce::jmax (0.6f, d / 240.0f))   // concentric brushing
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.03f + 0.04f * rnd.nextFloat()));
            g.drawEllipse (c - rr, c - rr, 2 * rr, 2 * rr, 0.5f);
        }
    }
    // knurled grip: fine ridges around the rim, lit from the upper left
    {
        const int ridges = 72;
        for (int i = 0; i < ridges; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
            const float light = 0.5f + 0.5f * std::cos (a + juce::MathConstants<float>::pi * 0.25f);   // brightest towards top-left
            const juce::Point<float> o (c, c);
            g.setColour (juce::Colours::white.withAlpha (0.05f + 0.16f * light));
            g.drawLine (juce::Line<float> (o.getPointOnCircumference (ring * 0.86f, a), o.getPointOnCircumference (ring - 0.8f, a)), juce::jmax (0.8f, d / 160.0f));
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            const float a2 = a + juce::MathConstants<float>::twoPi / (float) ridges * 0.5f;
            g.drawLine (juce::Line<float> (o.getPointOnCircumference (ring * 0.86f, a2), o.getPointOnCircumference (ring - 0.8f, a2)), juce::jmax (0.8f, d / 160.0f));
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (c - ring, c - ring, 2 * ring, 2 * ring, 1.0f);
    }
    // matte black centre, slightly domed
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (c - centre - 1.5f, c - centre - 0.5f, 2 * centre + 3, 2 * centre + 3);
        juce::ColourGradient gr (juce::Colour (0xff1b1f19), c - centre * 0.4f, c - centre * 0.6f, col::display, c + centre, c + centre, true);
        g.setGradientFill (gr);
        g.fillEllipse (c - centre, c - centre, 2 * centre, 2 * centre);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawEllipse (c - centre + 0.5f, c - centre + 0.5f, 2 * centre - 1, 2 * centre - 1, 0.8f);
    }
    // directional light over everything
    {
        juce::ColourGradient gr (juce::Colours::white.withAlpha (0.09f), c - ring, c - ring, juce::Colours::black.withAlpha (0.18f), c + ring * 0.7f, c + ring * 0.7f, false);
        g.setGradientFill (gr);
        g.fillEllipse (c - ring, c - ring, 2 * ring, 2 * ring);
    }
    return knobCache[px] = img;
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const float d = (float) juce::jmin (w, h);
    const auto area = juce::Rectangle<float> (d, d).withCentre (juce::Rectangle<int> (x, y, w, h).toFloat().getCentre());
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int px = juce::jmax (8, juce::roundToInt (d * scale));
    g.drawImage (knobFace (px), area, juce::RectanglePlacement::stretchToFit);

    const auto c = area.getCentre();
    const float R = d * 0.5f;
    // segmented arc: lemon up to the value, dark green after
    const float segArc = (end - start) / (float) kSegments;
    const int lit = juce::roundToInt (pos * kSegments);
    for (int i = 0; i < kSegments; ++i)
    {
        const float a0 = start + segArc * (float) i + segArc * 0.18f, a1 = start + segArc * (float) (i + 1) - segArc * 0.18f;
        juce::Path p;
        p.addCentredArc (c.x, c.y, R * 0.92f, R * 0.92f, 0, a0, a1, true);
        g.setColour (i < lit ? (s.isEnabled() ? col::lemon : col::muted) : col::peel.brighter (0.05f));
        g.strokePath (p, juce::PathStrokeType (juce::jmax (2.0f, R * 0.085f), juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }
    // indicator on the centre cap
    const float ang = start + pos * (end - start);
    const float centre = R * 0.80f * 0.62f;
    juce::Line<float> line (c.getPointOnCircumference (centre * 0.28f, ang), c.getPointOnCircumference (centre * 0.92f, ang));
    g.setColour (col::lemon);
    g.drawLine (line, juce::jmax (2.0f, R * 0.06f));
    if (s.hasKeyboardFocus (false))
    {
        g.setColour (col::lemon.withAlpha (0.5f));
        g.drawEllipse (area.reduced (1), 1.0f);
    }
}

// ---------------------------------------------------------------- combo, menus, text
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    drawRecess (g, r, 4, col::graphite);
    if (box.hasKeyboardFocus (true)) { g.setColour (col::lemon.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (1), 3, 1); }
    juce::Path arrow;
    const float ax = (float) w - 15, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (box.isEnabled() ? col::citrus : col::peel);
    g.fillPath (arrow);
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void Look::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::graphite);
    g.setColour (col::peel);
    g.drawRect (0, 0, w, h);
}

void Look::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool highlighted, bool ticked, bool sub,
                              const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (sep)
    {
        g.setColour (col::peel);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (2, 0);
    if (highlighted && active) { g.setColour (col::peel); g.fillRoundedRectangle (r.toFloat(), 3); }
    if (ticked) { g.setColour (col::lemon); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre ({ (float) r.getX() + 10, (float) r.getCentreY() })); }
    g.setColour (active ? (highlighted ? col::white : col::white.withAlpha (0.86f)) : col::muted.withAlpha (0.4f));
    g.setFont (getPopupMenuFont());
    g.drawText (text, r.withTrimmedLeft (20).withTrimmedRight (sub ? 16 : 4), juce::Justification::centredLeft, true);
    if (sub)
    {
        juce::Path p; const float x = (float) r.getRight() - 10, y = (float) r.getCentreY();
        p.addTriangle (x - 2, y - 4, x - 2, y + 4, x + 3, y);
        g.fillPath (p);
    }
}

void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    drawRecess (g, juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), 5, col::graphite);
}

void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& ed)
{
    if (ed.hasKeyboardFocus (true))
    {
        g.setColour (col::lime);
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (1), 5, 1.2f);
    }
}

void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool)
{
    auto thumb = vertical ? juce::Rectangle<int> (x + 2, thumbStart, w - 4, thumbSize) : juce::Rectangle<int> (thumbStart, y + 2, thumbSize, h - 4);
    g.setColour (over ? col::lime : col::peel.brighter (0.2f));
    g.fillRoundedRectangle (thumb.toFloat(), 3);
}

void Look::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (col::graphite);
    g.setColour (col::peel);
    g.drawRect (0, 0, w, h);
    g.setColour (col::white);
    g.setFont (font (size::small));
    g.drawFittedText (text, juce::Rectangle<int> (w, h).reduced (6, 3), juce::Justification::centredLeft, 6);
}

// ---------------------------------------------------------------- knob component
bool Knob::KeySlider::keyPressed (const juce::KeyPress& k)
{
    const double fine = k.getModifiers().isShiftDown() ? 0.01 : 0.05;
    const auto code = k.getKeyCode();
    double v = getValue();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey) v += fine;
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey) v -= fine;
    else if (code == juce::KeyPress::pageUpKey) v += 0.2;
    else if (code == juce::KeyPress::pageDownKey) v -= 0.2;
    else if (code == juce::KeyPress::homeKey) v = 0;
    else if (code == juce::KeyPress::endKey) v = 1;
    else if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) v = def;
    else return juce::Slider::keyPressed (k);
    setValue (juce::jlimit (0.0, 1.0, v), juce::sendNotificationSync);
    return true;
}

Knob::Knob (const juce::String& name, const juce::String& help, double defaultValue) : title (name)
{
    slider.def = defaultValue;
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange (0.0, 1.0, 0.0);
    slider.setValue (defaultValue, juce::dontSendNotification);
    slider.setDoubleClickReturnValue (true, defaultValue);
    slider.setMouseDragSensitivity (180);
    slider.setVelocityBasedMode (false);
    slider.setScrollWheelEnabled (true);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setWantsKeyboardFocus (true);
    slider.setTitle (name);
    slider.setHelpText (help);
    slider.setTooltip (help + "\nDrag, scroll or use the arrow keys (Shift: fine). Double-click to reset.");
    slider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
    slider.onValueChange = [this] { repaint(); if (onChange) onChange(); };
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (18);
    r.removeFromBottom (20);
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    drawCaps (g, title, r.removeFromTop (16), col::muted, juce::Justification::centred);
    auto readout = r.removeFromBottom (18).withSizeKeepingCentre (54, 18);
    drawRecess (g, readout.toFloat(), 3);
    g.setColour (slider.isEnabled() ? col::lemon : col::muted);
    g.setFont (font (size::small, Weight::SemiBold));
    g.drawText (juce::String (juce::roundToInt (slider.getValue() * 100)) + "%", readout, juce::Justification::centred);
}

}
