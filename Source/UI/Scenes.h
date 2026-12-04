#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

// =============================================================================
//  Painted backdrops for the scene themes. The whole window sits on top of a
//  landscape, and the panels are see-through enough to let it show:
//    "bluehour"    - a valley city at dusk: twilight sky with a coral streak,
//                    blue mountains, lit towers, a checkered cathedral with a
//                    green-lit dome, an elevated train streaking past, palms.
//    "cloudforest" - sunrise over jungle ridges: a burning sun, layers of hazy
//                    mountains with mist between them, ferns lit from behind.
//  Painted once per window size (it's all drawn in code: nothing copied).
// =============================================================================

namespace rs::scenes
{
using juce::Colour;

inline float ridgeNoise (juce::Random& r, std::vector<float>& v, int n, float rough)
{
    // a smooth random ridge: midpoint displacement
    v.assign ((size_t) n, 0.0f);
    int step = n - 1;
    v[0] = r.nextFloat(); v[(size_t) n - 1] = r.nextFloat();
    float amp = 1.0f;
    while (step > 1)
    {
        for (int i = step / 2; i < n - 1; i += step)
            v[(size_t) i] = 0.5f * (v[(size_t) (i - step / 2)] + v[(size_t) juce::jmin (n - 1, i + step / 2)]) + (r.nextFloat() - 0.5f) * amp;
        step /= 2; amp *= rough;
    }
    return 0;
}

inline juce::Path ridge (juce::Random& r, float w, float h, float baseY, float height, float rough, int pts = 129)
{
    std::vector<float> v; ridgeNoise (r, v, pts, rough);
    float lo = 1e9f, hi = -1e9f; for (float x : v) { lo = juce::jmin (lo, x); hi = juce::jmax (hi, x); }
    juce::Path p; p.startNewSubPath (0, h);
    for (int i = 0; i < pts; ++i)
        p.lineTo (w * i / (float) (pts - 1), baseY - height * (v[(size_t) i] - lo) / juce::jmax (0.001f, hi - lo));
    p.lineTo (w, h); p.closeSubPath();
    return p;
}

inline void glow (juce::Graphics& g, juce::Point<float> c, float radius, Colour col)
{
    g.setGradientFill (juce::ColourGradient (col, c, col.withAlpha (0.0f), c.translated (radius, 0), true));
    g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c));
}

// ---------------------------------------------------------------- Blue Hour
inline void palm (juce::Graphics& g, juce::Point<float> base, float height, float lean, Colour col, juce::Random& r)
{
    const auto top = base.translated (lean * height, -height);
    juce::Path trunk;
    trunk.startNewSubPath (base);
    trunk.quadraticTo (base.translated (lean * height * 0.2f, -height * 0.55f), top);
    g.setColour (col);
    g.strokePath (trunk, juce::PathStrokeType (juce::jmax (2.0f, height * 0.045f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    for (int k = 0; k < 11; ++k)
    {
        const float a = juce::MathConstants<float>::twoPi * k / 11.0f + r.nextFloat() * 0.3f;
        const float len = height * (0.32f + r.nextFloat() * 0.14f);
        const auto tip = top.translated (std::cos (a) * len, std::sin (a) * len * 0.55f + len * 0.35f);
        const auto mid = top.translated (std::cos (a) * len * 0.5f, std::sin (a) * len * 0.35f - len * 0.12f);
        juce::Path frond; frond.startNewSubPath (top); frond.quadraticTo (mid, tip);
        g.strokePath (frond, juce::PathStrokeType (juce::jmax (1.5f, height * 0.03f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int l = 1; l < 9; ++l)   // leaflets
        {
            const float t = l / 9.0f;
            const auto p = top + (mid - top) * (2 * t * (1 - t)) * 1.0f + (tip - top) * (t * t);
            const float d = height * 0.06f * (1.0f - t);
            g.drawLine (p.x, p.y, p.x + std::cos (a + 1.6f) * d, p.y + std::sin (a + 1.6f) * d + d * 0.6f, 1.0f);
            g.drawLine (p.x, p.y, p.x + std::cos (a - 1.6f) * d, p.y + std::sin (a - 1.6f) * d + d * 0.6f, 1.0f);
        }
    }
}

inline void blueHour (juce::Graphics& g, int wi, int hi)
{
    const float w = (float) wi, h = (float) hi;
    juce::Random r (1975);

    // sky: deep twilight overhead, pale steel at the horizon
    juce::ColourGradient sky (Colour (0xff0a1733), 0, 0, Colour (0xff8aa6c6), 0, h * 0.62f, false);
    sky.addColour (0.45, Colour (0xff23477a));
    sky.addColour (0.8, Colour (0xff5f86b4));
    g.setGradientFill (sky); g.fillAll();

    // the coral streak, high on the left
    for (int i = 0; i < 9; ++i)
    {
        juce::Graphics::ScopedSaveState s (g);
        const float cx = w * (0.08f + i * 0.035f), cy = h * (0.06f + i * 0.03f);
        g.addTransform (juce::AffineTransform::rotation (0.42f, cx, cy));
        const auto e = juce::Rectangle<float> (w * (0.22f - i * 0.012f), h * 0.018f).withCentre ({ cx, cy });
        g.setGradientFill (juce::ColourGradient (Colour (0xffff9a74).withAlpha (0.55f - i * 0.04f), e.getCentre(), Colour (0x00ff7a5a), e.getTopRight(), true));
        g.fillEllipse (e);
    }
    // heavy dark clouds rolling in from the right, with lit undersides
    for (int i = 0; i < 70; ++i)
    {
        const float cx = w * (0.4f + r.nextFloat() * 0.65f), cy = h * (0.18f + r.nextFloat() * 0.2f) + (cx / w) * h * -0.05f;
        const float rx = w * (0.04f + r.nextFloat() * 0.07f), ry = rx * (0.45f + r.nextFloat() * 0.25f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff141d30).withAlpha (0.75f), cx, cy - ry * 0.3f, Colour (0xff3b5478).withAlpha (0.55f), cx, cy + ry, false));
        g.fillEllipse (cx - rx, cy - ry, rx * 2, ry * 2);
    }
    for (int i = 0; i < 25; ++i)   // soft lighter clouds on the left
    {
        const float cx = w * (0.1f + r.nextFloat() * 0.35f), cy = h * (0.3f + r.nextFloat() * 0.12f);
        const float rx = w * (0.03f + r.nextFloat() * 0.05f);
        g.setColour (Colour (0xffb9c9de).withAlpha (0.18f));
        g.fillEllipse (cx - rx, cy - rx * 0.5f, rx * 2, rx);
    }

    // mountains: far and near
    g.setColour (Colour (0xff35527a)); g.fillPath (ridge (r, w, h, h * 0.60f, h * 0.09f, 0.55f));
    g.setColour (Colour (0xff22385a)); g.fillPath (ridge (r, w, h, h * 0.65f, h * 0.07f, 0.6f));
    // the hillside city: thousands of tiny lights
    for (int i = 0; i < 900; ++i)
    {
        const float x = r.nextFloat() * w, y = h * (0.63f + r.nextFloat() * 0.07f);
        g.setColour ((r.nextFloat() < 0.75f ? Colour (0xffffc27a) : Colour (0xffe8f2ff)).withAlpha (0.25f + r.nextFloat() * 0.6f));
        g.fillRect (x, y, 1.2f, 1.2f);
    }

    // low town: red-brick blocks
    for (float x = 0; x < w;)
    {
        const float bw = w * (0.015f + r.nextFloat() * 0.03f), bh = h * (0.02f + r.nextFloat() * 0.05f);
        const float base = h * 0.76f;
        g.setColour (Colour (0xff2a2a3c).interpolatedWith (Colour (0xff5a3530), r.nextFloat() * 0.6f));
        g.fillRect (x, base - bh, bw, bh + h * 0.05f);
        for (float wy = base - bh + 3; wy < base; wy += 5)
            for (float wx = x + 2; wx < x + bw - 2; wx += 4)
                if (r.nextFloat() < 0.3f) { g.setColour (Colour (0xffffb75a).withAlpha (0.5f + r.nextFloat() * 0.5f)); g.fillRect (wx, wy, 1.6f, 2.0f); }
        x += bw + 1;
    }

    // towers on the left, windows half lit
    for (int t = 0; t < 6; ++t)
    {
        const float tx = w * (0.0f + t * 0.045f + r.nextFloat() * 0.01f), tw = w * (0.035f + r.nextFloat() * 0.025f);
        const float top = h * (0.28f + r.nextFloat() * 0.25f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff3a4152), tx, top, Colour (0xff1a1f2c), tx + tw, top, false));
        g.fillRect (tx, top, tw, h * 0.8f - top);
        for (float wy = top + 6; wy < h * 0.78f; wy += 7)
            for (float wx = tx + 3; wx < tx + tw - 3; wx += 5)
            {
                const bool lit = r.nextFloat() < 0.45f;
                g.setColour (lit ? Colour (0xffffd99a).withAlpha (0.55f + r.nextFloat() * 0.4f) : Colour (0xff0e1220));
                g.fillRect (wx, wy, 2.6f, 3.6f);
            }
    }

    // the cathedral: checkered stone, lit amber, a green-lit dome
    {
        const float cx = w * 0.52f, base = h * 0.8f, bw = w * 0.26f, bh = h * 0.16f;
        glow (g, { cx, base - bh * 0.6f }, w * 0.2f, Colour (0xffffa040).withAlpha (0.35f));
        auto body = juce::Rectangle<float> (cx - bw / 2, base - bh, bw, bh);
        g.setColour (Colour (0xff3a2318)); g.fillRect (body);
        const float cell = juce::jmax (3.0f, w * 0.004f);
        for (float y = body.getY(); y < body.getBottom(); y += cell)
            for (float x = body.getX(); x < body.getRight(); x += cell)
                if ((((int) ((x - body.getX()) / cell) + (int) ((y - body.getY()) / cell)) & 1) == 0)
                { g.setColour (Colour (0xffe0a15a).withAlpha (0.55f)); g.fillRect (x, y, cell, cell); }
        for (int k = 0; k < 9; ++k)   // arched windows glowing
        {
            const float ax = body.getX() + bw * (0.06f + k * 0.105f), ay = body.getY() + bh * 0.35f;
            juce::Path arch; arch.addRoundedRectangle (ax, ay, bw * 0.05f, bh * 0.38f, bw * 0.025f, bw * 0.025f, true, true, false, false);
            g.setColour (Colour (0xffffc05a)); g.fillPath (arch);
        }
        // the dome
        const float dx = cx + bw * 0.22f, dTop = base - bh * 2.15f;
        g.setColour (Colour (0xff3a2318)); g.fillRect (dx - bw * 0.13f, base - bh * 1.45f, bw * 0.26f, bh * 0.5f);
        glow (g, { dx, dTop + bh * 0.45f }, w * 0.06f, Colour (0xff7dff8a).withAlpha (0.5f));
        g.setGradientFill (juce::ColourGradient (Colour (0xff5d7a5a), dx - bw * 0.1f, dTop, Colour (0xff1c2a22), dx + bw * 0.12f, dTop + bh * 0.7f, false));
        g.fillEllipse (dx - bw * 0.14f, dTop + bh * 0.15f, bw * 0.28f, bh * 0.75f);
        g.setColour (Colour (0xff2a1c16)); g.fillRect (dx - bw * 0.025f, dTop - bh * 0.12f, bw * 0.05f, bh * 0.3f);
        juce::Path spire; spire.addTriangle (dx - bw * 0.02f, dTop - bh * 0.1f, dx + bw * 0.02f, dTop - bh * 0.1f, dx, dTop - bh * 0.42f);
        g.fillPath (spire);
        g.setColour (Colour (0xffb6ffbe)); g.fillEllipse (dx - 2.5f, dTop + bh * 0.42f, 5, 5);
        // little domes along the front
        for (float fx : { cx - bw * 0.42f, cx - bw * 0.12f })
        {
            g.setColour (Colour (0xff2b2a33)); g.fillEllipse (fx - bw * 0.05f, base - bh * 1.18f, bw * 0.1f, bh * 0.36f);
            g.fillRect (fx - bw * 0.05f, base - bh * 1.0f, bw * 0.1f, bh * 0.1f);
        }
    }

    // the elevated metro, with a train streaking past
    {
        const float y0 = h * 0.79f, y1 = h * 0.86f, deck = h * 0.022f;
        juce::Path beam;
        beam.startNewSubPath (0, y0); beam.lineTo (w, y1); beam.lineTo (w, y1 + deck); beam.lineTo (0, y0 + deck); beam.closeSubPath();
        g.setColour (Colour (0xff6c7686)); g.fillPath (beam);
        g.setColour (Colour (0xff2a3140)); g.drawLine (0, y0 + deck, w, y1 + deck, 2.0f);
        for (int p = 0; p < 7; ++p)
        {
            const float px = w * (0.08f + p * 0.15f), py = y0 + (y1 - y0) * px / w + deck;
            g.setColour (Colour (0xff4b6a86)); g.fillRect (px - w * 0.006f, py, w * 0.012f, h - py);
        }
        // the train: a long motion-blurred streak in silver, yellow and green
        for (int band = 0; band < 5; ++band)
        {
            const Colour bc[] { Colour (0xffd8dde4), Colour (0xfff5c242), Colour (0xffeef2f6), Colour (0xff4fae5a), Colour (0xffb9c0c9) };
            juce::Path tr;
            const float th = h * 0.04f, ty0 = y0 - th + band * th / 5.0f, ty1 = y1 - th + band * th / 5.0f;
            tr.startNewSubPath (w * 0.02f, ty0 + (ty1 - ty0) * 0.02f);
            tr.lineTo (w * 0.93f, ty0 + (ty1 - ty0) * 0.93f);
            g.setGradientFill (juce::ColourGradient (bc[band].withAlpha (0.0f), w * 0.02f, 0, bc[band], w * 0.55f, 0, false));
            g.strokePath (tr, juce::PathStrokeType (th / 5.0f + 1.2f));
        }
    }

    // the plaza: wet stone catching the lights
    g.setGradientFill (juce::ColourGradient (Colour (0xff2a3446), 0, h * 0.86f, Colour (0xff4a4f5a), 0, h, false));
    g.fillRect (0.0f, h * 0.88f, w, h * 0.12f);
    for (int i = 0; i < 160; ++i)
    {
        const float x = r.nextFloat() * w, y = h * (0.89f + r.nextFloat() * 0.1f);
        g.setColour (Colour (0xffffc27a).withAlpha (0.15f + r.nextFloat() * 0.35f));
        g.fillEllipse (x, y, 2.5f, 1.2f);
    }
    // palms in the foreground
    for (int p = 0; p < 7; ++p)
        palm (g, { w * (0.04f + p * 0.16f + r.nextFloat() * 0.04f), h * 1.02f }, h * (0.22f + r.nextFloat() * 0.12f), (r.nextFloat() - 0.5f) * 0.3f,
              Colour (0xff0b1c17), r);
}

// ------------------------------------------------------------- Cloud Forest
inline void fern (juce::Graphics& g, juce::Point<float> base, float len, float angle, Colour col, Colour rim, juce::Random& r)
{
    juce::Path stem;
    const auto tip = base.translated (std::cos (angle) * len, std::sin (angle) * len);
    const auto ctrl = base.translated (std::cos (angle) * len * 0.5f, std::sin (angle) * len * 0.5f - len * 0.35f);
    stem.startNewSubPath (base); stem.quadraticTo (ctrl, tip);
    g.setColour (col);
    g.strokePath (stem, juce::PathStrokeType (juce::jmax (1.2f, len * 0.012f)));
    const int n = 22;
    for (int i = 1; i < n; ++i)
    {
        const float t = i / (float) n;
        const auto p = base * ((1 - t) * (1 - t)) + ctrl * (2 * t * (1 - t)) + tip * (t * t);
        const auto d = (ctrl - base) * (2 * (1 - t)) + (tip - ctrl) * (2 * t);
        const float a = std::atan2 (d.y, d.x);
        const float l = len * 0.16f * std::sin (t * juce::MathConstants<float>::pi) * (0.8f + r.nextFloat() * 0.3f);
        for (int side : { -1, 1 })
        {
            const float la = a + side * 1.15f;
            juce::Path leaf;
            const auto e = p.translated (std::cos (la) * l, std::sin (la) * l + l * 0.25f);
            leaf.startNewSubPath (p);
            leaf.quadraticTo (p.translated (std::cos (la - side * 0.3f) * l * 0.6f, std::sin (la - side * 0.3f) * l * 0.6f - l * 0.1f), e);
            leaf.quadraticTo (p.translated (std::cos (la + side * 0.3f) * l * 0.5f, std::sin (la + side * 0.3f) * l * 0.5f), p);
            g.setColour (col); g.fillPath (leaf);
            if (side < 0) { g.setColour (rim.withAlpha (0.35f)); g.strokePath (leaf, juce::PathStrokeType (0.8f)); }
        }
    }
}

inline void cloudForest (juce::Graphics& g, int wi, int hi)
{
    const float w = (float) wi, h = (float) hi;
    juce::Random r (2024);
    const juce::Point<float> sun (w * 0.5f, h * 0.27f);

    // sky: dusky purple-brown overhead, burning orange around the sun
    juce::ColourGradient sky (Colour (0xff2b1a26), 0, 0, Colour (0xffffa94a), 0, h * 0.42f, false);
    sky.addColour (0.35, Colour (0xff6a2f2c));
    sky.addColour (0.7, Colour (0xffd8622a));
    g.setGradientFill (sky); g.fillAll();
    glow (g, sun, w * 0.55f, Colour (0xffff8a2b).withAlpha (0.55f));
    glow (g, sun, w * 0.22f, Colour (0xffffc46a).withAlpha (0.7f));

    // long thin clouds across the sky, dark with burning edges
    for (int i = 0; i < 40; ++i)
    {
        const float cy = h * (0.03f + r.nextFloat() * 0.3f), cx = r.nextFloat() * w;
        const float rx = w * (0.08f + r.nextFloat() * 0.18f), ry = h * (0.006f + r.nextFloat() * 0.014f);
        const float near = 1.0f - juce::jmin (1.0f, std::abs (cy - sun.y) / (h * 0.3f));
        g.setColour (Colour (0xff3a1d22).interpolatedWith (Colour (0xffff7a3a), near * 0.6f).withAlpha (0.55f));
        g.fillEllipse (cx - rx, cy - ry, rx * 2, ry * 2);
        g.setColour (Colour (0xffffb060).withAlpha (0.25f * near));
        g.fillEllipse (cx - rx * 0.9f, cy + ry * 0.2f, rx * 1.8f, ry);
    }

    // the sun itself
    glow (g, sun, h * 0.16f, Colour (0xffffb43a).withAlpha (0.9f));
    glow (g, sun, h * 0.08f, Colour (0xffffd060));
    g.setColour (Colour (0xffffe08a)); g.fillEllipse (juce::Rectangle<float> (h * 0.06f, h * 0.06f).withCentre (sun));

    // layer upon layer of ridges, each darker and greener, with mist between
    const Colour layers[] { Colour (0xffc76a4c), Colour (0xff9a4d42), Colour (0xff6d3a38), Colour (0xff43302e), Colour (0xff2a2a22), Colour (0xff17211a) };
    for (int l = 0; l < 6; ++l)
    {
        const float base = h * (0.40f + l * 0.075f), height = h * (0.06f + l * 0.025f);
        g.setColour (layers[l]); g.fillPath (ridge (r, w, h, base, height, 0.55f + l * 0.02f));
        // mist pooling in the valleys, lit warm from the sun
        for (int m = 0; m < 14; ++m)
        {
            const float mx = r.nextFloat() * w, my = base + h * (0.005f + r.nextFloat() * 0.02f);
            const float mw = w * (0.08f + r.nextFloat() * 0.2f), mh = h * (0.012f + r.nextFloat() * 0.02f);
            g.setGradientFill (juce::ColourGradient (Colour (0xffffd6a8).withAlpha (0.32f - l * 0.03f), mx, my, Colour (0x00ffd6a8), mx + mw * 0.5f, my, true));
            g.fillEllipse (mx - mw * 0.5f, my - mh * 0.5f, mw, mh);
        }
    }
    // a couple of lone trees on the nearest ridge, against the light
    for (int t = 0; t < 3; ++t)
    {
        const float tx = w * (0.42f + t * 0.17f + r.nextFloat() * 0.05f), ty = h * (0.79f + r.nextFloat() * 0.03f);
        g.setColour (Colour (0xff101a12));
        g.drawLine (tx, ty, tx, ty - h * 0.08f, 2.0f);
        for (int k = 0; k < 9; ++k)
            g.fillEllipse (tx - h * 0.03f + r.nextFloat() * h * 0.04f, ty - h * 0.12f + r.nextFloat() * h * 0.04f, h * 0.025f, h * 0.018f);
    }

    // the foreground jungle: ferns and spiky bromeliads, rim-lit orange
    g.setColour (Colour (0xff0d160d)); g.fillRect (0.0f, h * 0.9f, w, h * 0.1f);
    for (int i = 0; i < 46; ++i)
    {
        const float bx = r.nextFloat() * w, by = h * (0.86f + r.nextFloat() * 0.16f);
        const Colour c = Colour (0xff1c3418).interpolatedWith (Colour (0xff3a5a24), r.nextFloat() * 0.6f);
        if (r.nextFloat() < 0.35f)
        {
            for (int s = 0; s < 9; ++s)   // bromeliad: a rosette of blades
            {
                const float a = -juce::MathConstants<float>::pi * (0.15f + 0.7f * s / 8.0f);
                const float len = h * (0.06f + r.nextFloat() * 0.05f);
                juce::Path blade;
                blade.startNewSubPath (bx - 3, by); blade.quadraticTo (bx + std::cos (a) * len * 0.5f, by + std::sin (a) * len * 0.7f, bx + std::cos (a) * len, by + std::sin (a) * len);
                blade.quadraticTo (bx + std::cos (a) * len * 0.5f + 4, by + std::sin (a) * len * 0.6f, bx + 3, by);
                g.setColour (c.brighter (0.2f)); g.fillPath (blade);
                g.setColour (Colour (0xffffa04a).withAlpha (0.3f)); g.strokePath (blade, juce::PathStrokeType (0.7f));
            }
        }
        else
            fern (g, { bx, by }, h * (0.12f + r.nextFloat() * 0.12f), -juce::MathConstants<float>::pi * (0.25f + r.nextFloat() * 0.5f), c, Colour (0xffffa04a), r);
    }
    // grass seed heads catching the light, bottom left
    for (int i = 0; i < 60; ++i)
    {
        const float x = w * r.nextFloat() * 0.25f, y = h * (0.84f + r.nextFloat() * 0.12f);
        g.setColour (Colour (0xffd88a5a).withAlpha (0.5f));
        g.drawLine (x, y, x + r.nextFloat() * 6 - 3, y - h * (0.03f + r.nextFloat() * 0.04f), 1.0f);
    }
}

// small pictures for the theme picker's cards, kept per scene and size
inline juce::Image thumbnail (const juce::String& scene, int w, int h)
{
    static std::map<juce::String, juce::Image> cache;
    const auto key = scene + juce::String (w) + "x" + juce::String (h);
    auto& img = cache[key];
    if (img.isNull() && w > 0 && h > 0)
    {
        // painted at window-like proportions, then shrunk, so it reads as the same landscape
        juce::Image big (juce::Image::RGB, w * 4, h * 4, true);
        { juce::Graphics g (big); if (scene == "bluehour") blueHour (g, w * 4, h * 4); else cloudForest (g, w * 4, h * 4); }
        img = big.rescaled (w, h, juce::Graphics::highResamplingQuality);
    }
    return img;
}

// the cached backdrop for the current scene theme
inline const juce::Image& backdrop (const juce::String& scene, int w, int h)
{
    static juce::Image img;
    static juce::String madeFor;
    if (w <= 0 || h <= 0 || scene.isEmpty()) { img = {}; madeFor = {}; return img; }
    const auto key = scene + juce::String (w) + "x" + juce::String (h);
    if (key != madeFor)
    {
        img = juce::Image (juce::Image::RGB, w, h, true);
        juce::Graphics g (img);
        if (scene == "bluehour") blueHour (g, w, h);
        else if (scene == "cloudforest") cloudForest (g, w, h);
        madeFor = key;
    }
    return img;
}
}
