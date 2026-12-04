#pragma once
#include "Faceplate.h"
#include "GearKit.h"
#include <set>
#include <array>

// =============================================================================
//  A faceplate for RENASOUND's character synths: a live screen and colour-coded
//  section cards placed on a grid (24 columns x 16 rows).
//    - each card has a colour by what it does (sound, filter, envelope,
//      movement, effects, output); its knobs light up in that colour
//    - envelopes and filters are pictures you drag instead of rows of knobs
//    - rarer settings sit in a card's "MORE" drawer
//  Each synth gives its own screen drawing, skin and layout.
// =============================================================================

namespace rs
{

// parameter ids built at run time ("o1shape"...) kept alive for good, so faces can hold plain pointers to them
inline const char* internId (const juce::String& s)
{
    static std::set<juce::String> pool;
    static juce::CriticalSection lock;
    const juce::ScopedLock sl (lock);
    return pool.insert (s).first->toRawUTF8();
}

using KnobList = std::vector<std::pair<const char*, const char*>>;   // parameter id, label

struct FaceSection
{
    enum class Role { Sound, Filter, Envelope, Motion, Effects, Output };
    enum class Graphic { None, Envelope, Filter };

    juce::String title;
    juce::Rectangle<float> grid;                                   // in grid cells
    KnobList knobs;
    std::vector<const char*> switches;                             // short choices: buttons in a row
    std::vector<const char*> combos;                               // long choices: drop-downs
    int knobRows = 1;

    Role role = Role::Output;
    Graphic graphic = Graphic::None;
    std::array<const char*, 4> gids {};    // envelope: attack, decay, sustain, release / filter: cutoff, resonance, type, high-pass cutoff
    float graphicShare = 0.58f;            // how much of the card the picture takes when it shares it with knobs
    KnobList more;                         // the "MORE" drawer
    juce::Colour ownColour;                // instead of the role's colour (e.g. a patch cable's)
    const char* power = nullptr;           // a choice whose first entry is "Off": the card gets an on/off button

    FaceSection& as (Role r)                                  { role = r; return *this; }
    FaceSection& colour (juce::Colour c)                      { ownColour = c; return *this; }
    FaceSection& extra (KnobList k)                           { more = std::move (k); return *this; }
    FaceSection& share (float s)                              { graphicShare = s; return *this; }
    FaceSection& onOff (const char* choiceId)                 { power = choiceId; return *this; }
    FaceSection& envelope (const char* a, const char* d, const char* s, const char* r)
    {
        graphic = Graphic::Envelope; gids = { a, d, s, r }; if (role == Role::Output) role = Role::Envelope; return *this;
    }
    FaceSection& filter (const char* cut, const char* res, const char* type = nullptr, const char* hpCut = nullptr)
    {
        graphic = Graphic::Filter; gids = { cut, res, type, hpCut }; if (role == Role::Output) role = Role::Filter; return *this;
    }
};

namespace synthface
{
    inline bool lightPanel (const juce::String& id) { return gear::ink (id).getPerceivedBrightness() < 0.45f; }

    inline juce::Colour roleColour (FaceSection::Role r, bool light)
    {
        using R = FaceSection::Role;
        switch (r)
        {
            case R::Sound:    return light ? juce::Colour (0xffd2601c) : juce::Colour (0xffff8a3d);
            case R::Filter:   return light ? juce::Colour (0xffb08300) : juce::Colour (0xffffd23f);
            case R::Envelope: return light ? juce::Colour (0xff1f74c9) : juce::Colour (0xff5fb6ff);
            case R::Motion:   return light ? juce::Colour (0xff23944a) : juce::Colour (0xff63e08a);
            case R::Effects:  return light ? juce::Colour (0xff7c46d6) : juce::Colour (0xffc08cff);
            case R::Output:   break;
        }
        return light ? juce::Colour (0xff5a5d63) : juce::Colour (0xffc9c9c9);
    }

    inline juce::RangedAudioParameter* param (BuiltinFx& fx, const char* id) { return id != nullptr ? fx.state.getParameter (id) : nullptr; }
    inline float norm (BuiltinFx& fx, const char* id) { if (auto* p = param (fx, id)) return p->getValue(); return 0.0f; }
    inline juce::String text (BuiltinFx& fx, const char* id) { if (auto* p = param (fx, id)) return p->getCurrentValueAsText(); return {}; }

    // the dark inset every picture sits in
    inline void inset (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xe6121316)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * i / 4.0f), r.getX() + 4, r.getRight() - 4);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

    // shared drag plumbing: parameter gestures, double-click resets
    class Graph : public juce::Component
    {
    public:
        Graph (BuiltinFx& f, std::array<const char*, 4> ids, juce::Colour c) : fx (f), id (ids), col (c) { setRepaintsOnMouseActivity (true); }
        void setColour (juce::Colour c) { col = c; repaint(); }
        void refresh()
        {
            std::array<float, 4> now {};
            for (int i = 0; i < 4; ++i) now[(size_t) i] = norm (fx, id[(size_t) i]);
            if (now != last) { last = now; repaint(); }
        }
    protected:
        BuiltinFx& fx;
        std::array<const char*, 4> id;
        juce::Colour col;
        std::array<float, 4> last { -1, -1, -1, -1 };
        int grabbed = -1, hover = -1;
        std::set<int> touched;

        void set (int i, float v)
        {
            if (auto* p = param (fx, id[(size_t) i]))
            {
                if (touched.insert (i).second) p->beginChangeGesture();
                p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
            }
        }
        void release() { for (int i : touched) if (auto* p = param (fx, id[(size_t) i])) p->endChangeGesture(); touched.clear(); }
        void resetToDefault (int i) { if (auto* p = param (fx, id[(size_t) i])) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); } }
        void handle (juce::Graphics& g, juce::Point<float> c, bool hot)
        {
            g.setColour (col.withAlpha (hot ? 0.35f : 0.18f)); g.fillEllipse (juce::Rectangle<float> (hot ? 22.0f : 16.0f, hot ? 22.0f : 16.0f).withCentre (c));
            g.setColour (col); g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (c));
            g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawEllipse (juce::Rectangle<float> (10, 10).withCentre (c), 1.6f);
        }
        void mouseUp (const juce::MouseEvent&) override { grabbed = -1; release(); repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    };

    // ADSR you shape by dragging its corners
    class EnvGraph : public Graph
    {
    public:
        using Graph::Graph;

        void paint (juce::Graphics& g) override
        {
            const auto plot = area();
            inset (g, getLocalBounds().toFloat());
            const auto pts = points();
            juce::Path p;
            p.startNewSubPath (plot.getX(), plot.getBottom());
            for (auto& q : pts) p.lineTo (q);
            juce::Path fill (p); fill.lineTo (pts[3].x, plot.getBottom()); fill.closeSubPath();
            g.setColour (col.withAlpha (0.16f)); g.fillPath (fill);
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (int i = 0; i < 4; ++i) handle (g, pts[(size_t) i], i == grabbed || i == hover);

            // the four values under the picture
            const bool twoLines = narrow();
            auto strip = getLocalBounds().toFloat().removeFromBottom (twoLines ? 28.0f : 15.0f).reduced (6, 0);
            g.setFont (theme::font (10.5f, true));
            const char* names[] { "A ", "D ", "S ", "R " };
            const float w = strip.getWidth() / (twoLines ? 2.0f : 4.0f);
            for (int i = 0; i < 4; ++i)
            {
                const bool hot = i == grabbed || i == hover || (i == 2 && (grabbed == 1 || hover == 1));
                g.setColour (hot ? col : juce::Colours::white.withAlpha (0.6f));
                auto cellR = twoLines ? juce::Rectangle<float> (strip.getX() + (i % 2) * w, strip.getY() + (i / 2) * 14.0f, w, 14.0f)
                                      : juce::Rectangle<float> (strip.getX() + i * w, strip.getY(), w, strip.getHeight());
                g.drawText (names[i] + text (fx, id[(size_t) i]), cellR, juce::Justification::centred);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override { const int h = nearest (e.position); if (h != hover) { hover = h; repaint(); } }
        void mouseDown (const juce::MouseEvent& e) override { grabbed = nearest (e.position, 1.0e9f); mouseDrag (e); }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = nearest (e.position);
            if (h == 0) resetToDefault (0);
            if (h == 1) { resetToDefault (1); resetToDefault (2); }
            if (h == 2) resetToDefault (2);
            if (h == 3) resetToDefault (3);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (grabbed < 0) return;
            const auto plot = area();
            const float q = unit(), x = e.position.x, y = e.position.y;
            const auto pts = points();
            const float sus = (plot.getBottom() - y) / plot.getHeight();
            switch (grabbed)
            {
                case 0: set (0, (x - plot.getX()) / q); break;
                case 1: set (1, (x - pts[0].x) / q); set (2, sus); break;
                case 2: set (2, sus); break;
                case 3: set (3, (x - pts[2].x) / q); break;
                default: break;
            }
            repaint();
        }

    private:
        bool narrow() const { return getWidth() < 250; }
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10, 8).withTrimmedBottom (narrow() ? 27.0f : 14.0f); }
        float unit() const { return area().getWidth() / 3.6f; }
        std::array<juce::Point<float>, 4> points() const
        {
            auto& f = const_cast<BuiltinFx&> (fx);
            const auto plot = area();
            const float q = unit();
            const float xa = plot.getX() + norm (f, id[0]) * q;
            const float xd = xa + norm (f, id[1]) * q;
            const float ys = plot.getBottom() - norm (f, id[2]) * plot.getHeight();
            const float xs = xd + q * 0.6f;
            const float xr = xs + norm (f, id[3]) * q;
            return { juce::Point<float> (xa, plot.getY()), { xd, ys }, { xs, ys }, { xr, plot.getBottom() } };
        }
        int nearest (juce::Point<float> at, float within = 16.0f) const
        {
            const auto pts = points();
            int best = -1; float bd = within * within;
            for (int i = 0; i < 4; ++i) { const float d = pts[(size_t) i].getDistanceSquaredFrom (at); if (d < bd) { bd = d; best = i; } }
            return best;
        }
    };

    // a filter's response: drag the dot across for the cutoff, up for the resonance
    class FilterGraph : public Graph
    {
    public:
        using Graph::Graph;

        void paint (juce::Graphics& g) override
        {
            const auto plot = area();
            inset (g, getLocalBounds().toFloat());
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) facekit::logX (f, plot), plot.getY(), plot.getBottom());

            juce::Path p;
            const int n = juce::jmax (2, (int) plot.getWidth());
            for (int i = 0; i <= n; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * i / (float) n;
                const float y = yFor (response (facekit::xToLogF (x, plot)), plot);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            juce::Path fill (p); fill.lineTo (plot.getRight(), plot.getBottom() + 8); fill.lineTo (plot.getX(), plot.getBottom() + 8); fill.closeSubPath();
            g.setColour (col.withAlpha (0.16f)); g.fillPath (fill);
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            handle (g, dot (0), grabbed == 0 || hover == 0);
            if (id[3] != nullptr) handle (g, dot (3), grabbed == 3 || hover == 3);

            g.setFont (theme::font (10.5f, true));
            auto strip = getLocalBounds().toFloat().removeFromBottom (15).reduced (6, 0);
            const bool hot = grabbed >= 0 || hover >= 0;
            g.setColour (hot ? col : juce::Colours::white.withAlpha (0.6f));
            juce::String t = text (fx, id[0]) + "   RES " + text (fx, id[1]);
            if (id[2] != nullptr && getWidth() > 260) t = "DRAG: SIDEWAYS = CUTOFF, UP = RES     " + t;
            if (id[3] != nullptr) t = "HP " + text (fx, id[3]) + "   LP " + t;
            g.drawText (t, strip, juce::Justification::centred);
        }

        void mouseMove (const juce::MouseEvent& e) override { const int h = nearest (e.position); if (h != hover) { hover = h; repaint(); } }
        void mouseDown (const juce::MouseEvent& e) override
        {
            grabbed = nearest (e.position, 1.0e9f);
            startRes = norm (fx, id[1]);
            startY = e.position.y;
            grabOffsetX = grabbed >= 0 ? dot (grabbed).x - e.position.x : 0.0f;
            if (std::abs (grabOffsetX) > 18.0f) grabOffsetX = 0.0f;   // clicked away from the dot: jump there
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = nearest (e.position);
            if (h == 0) { resetToDefault (0); resetToDefault (1); }
            if (h == 3) resetToDefault (3);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (grabbed < 0) return;
            const auto plot = area();
            if (auto* p = param (fx, id[(size_t) grabbed]))
                set (grabbed, p->convertTo0to1 ((float) facekit::xToLogF (e.position.x + grabOffsetX, plot)));
            if (grabbed == 0) set (1, startRes + (startY - e.position.y) / (plot.getHeight() * 1.2f));
            repaint();
        }

    private:
        float startRes = 0, startY = 0, grabOffsetX = 0;
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10, 8).withTrimmedBottom (14); }
        float hz (int i) const { if (auto* p = param (const_cast<BuiltinFx&> (fx), id[(size_t) i])) return p->convertFrom0to1 (p->getValue()); return 1000.0f; }
        float yFor (float db, juce::Rectangle<float> plot) const { return juce::jlimit (plot.getY() - 2, plot.getBottom() + 6, plot.getY() + plot.getHeight() * (0.38f - db / 48.0f)); }
        juce::Point<float> dot (int i) const
        {
            const auto plot = area();
            const float x = facekit::logX (hz (i), plot);
            if (i == 3) return { x, yFor (-3.0f, plot) };
            return { x, yFor (response (hz (0)), plot) };
        }
        int kind() const   // 0 low 24, 1 low 12, 2 band, 3 high, 4 peak
        {
            if (id[2] == nullptr) return 0;
            const auto t = text (const_cast<BuiltinFx&> (fx), id[2]).toLowerCase();
            if (t.contains ("high")) return 3;
            if (t.contains ("band")) return 2;
            if (t.contains ("peak")) return 4;
            if (t.contains ("12")) return 1;
            return 0;
        }
        float response (double f) const
        {
            const double r = f / hz (0);
            const double Q = 0.6 + 9.0 * std::pow (norm (const_cast<BuiltinFx&> (fx), id[1]), 1.6);
            const double den = std::sqrt (juce::square (1.0 - r * r) + juce::square (r / Q));
            double m = 1.0;
            switch (kind())
            {
                case 0: m = (1.0 / den) / std::sqrt (juce::square (1.0 - r * r) + juce::square (r / 0.707)); break;
                case 1: m = 1.0 / den; break;
                case 2: m = (r / Q) / den * std::sqrt (Q); break;
                case 3: m = (r * r) / den; break;
                case 4: m = 1.0 + (r / Q) / den * Q * 0.5; break;
                default: break;
            }
            if (id[3] != nullptr) { const double h = f / hz (3); m *= (h * h) / std::sqrt (juce::square (1.0 - h * h) + juce::square (h / 0.707)); }
            return (float) juce::Decibels::gainToDecibels (m, -60.0);
        }
        int nearest (juce::Point<float> at, float within = 18.0f) const
        {
            int best = -1; float bd = within * within;
            for (int i : { 0, 3 })
            {
                if (i == 3 && id[3] == nullptr) continue;
                const float d = dot (i).getDistanceSquaredFrom (at);
                if (d < bd) { bd = d; best = i; }
            }
            return best;
        }
    };
}

class SynthFace : public EffectFace
{
public:
    using ScreenPainter = std::function<void (juce::Graphics&, juce::Rectangle<float>, BuiltinFx&)>;
    // optional: clicking / dragging on the screen (position 0..1 across and down it)
    std::function<void (BuiltinFx&, juce::Point<float>)> onScreenDrag;

    SynthFace (BuiltinFx& f, const juce::String& skinId, std::vector<FaceSection> s, juce::Rectangle<float> screenGrid,
               ScreenPainter paintScreen, int w, int h)
        : EffectFace (f, gear::skin (skinId)), id (skinId), sections (std::move (s)), screenCells (screenGrid), painter (std::move (paintScreen))
    {
        const auto lc = gear::ink (id);
        const bool light = synthface::lightPanel (id);
        for (auto& sec : sections)
        {
            Card c;
            c.colour = sec.ownColour.isTransparent() ? synthface::roleColour (sec.role, light) : sec.ownColour;
            if (light && c.colour.getPerceivedBrightness() > 0.62f) c.colour = c.colour.darker (0.45f);
            auto sk = look.s;
            sk.arc = c.colour;
            c.look = std::make_unique<SkinLook> (sk);
            for (auto& [k, name] : sec.knobs) { auto* kn = knob (k, name, lc, 50); kn->setLookAndFeel (c.look.get()); c.main.push_back (kn); }
            for (auto& [k, name] : sec.more)  { auto* kn = knob (k, name, lc, 50); kn->setLookAndFeel (c.look.get()); c.extra.push_back (kn); kn->setVisible (false); }
            for (auto* sw : sec.switches) { auto* s2 = choice (sw); s2->setLookAndFeel (c.look.get()); c.switches.push_back (s2); }
            for (auto* cb : sec.combos)
            {
                auto* box = comboBoxes.add (new juce::ComboBox());
                if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (fx.state.getParameter (cb))) box->addItemList (cp->choices, 1);
                const juce::String pid (cb);
                box->onChange = [this, pid, box]
                {
                    if (auto* q = fx.state.getParameter (pid)) q->setValueNotifyingHost (q->convertTo0to1 ((float) box->getSelectedItemIndex()));
                };
                box->setSelectedItemIndex ((int) fx.param (cb), juce::dontSendNotification);
                box->setLookAndFeel (c.look.get());
                comboIds.push_back (cb);
                c.combos.push_back (box);
                addAndMakeVisible (box);
            }
            if (sec.graphic == FaceSection::Graphic::Envelope) c.graph = std::make_unique<synthface::EnvGraph> (fx, sec.gids, c.colour);
            if (sec.graphic == FaceSection::Graphic::Filter)   c.graph = std::make_unique<synthface::FilterGraph> (fx, sec.gids, c.colour);
            if (c.graph != nullptr) addAndMakeVisible (*c.graph);
            cards.push_back (std::move (c));
        }
        setSize (w, h);
        startTimerHz (30);
    }

    ~SynthFace() override
    {
        // the cards' looks go before the knobs do: let go of them first
        for (auto& c : cards)
        {
            for (auto* k : c.main) k->setLookAndFeel (nullptr);
            for (auto* k : c.extra) k->setLookAndFeel (nullptr);
            for (auto* s : c.switches) s->setLookAndFeel (nullptr);
            for (auto* b : c.combos) b->setLookAndFeel (nullptr);
        }
    }

    void timerCallback() override
    {
        for (int i = 0; i < comboBoxes.size(); ++i)
        {
            const int v = (int) fx.param (comboIds[(size_t) i]);
            if (comboBoxes[i]->getSelectedItemIndex() != v) comboBoxes[i]->setSelectedItemIndex (v, juce::dontSendNotification);
        }
        for (auto& c : cards) if (c.graph != nullptr && c.graph->isVisible()) c.graph->refresh();
        for (size_t i = 0; i < cards.size(); ++i)
            if (sections[i].power != nullptr)
            {
                const bool on = isOn (i);
                if (on != cards[i].wasOn) { cards[i].wasOn = on; repaint (cards[i].bounds); }
            }
        repaint (screen.toNearestInt().expanded (2));
    }

    void paint (juce::Graphics& g) override
    {
        gear::panel (g, getLocalBounds(), id);
        g.setColour (juce::Colour (0xff050607));
        g.fillRoundedRectangle (screen, 8.0f);
        if (painter) { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (screen.toNearestInt()); painter (g, screen.reduced (10, 8), fx); }
        gear::bezel (g, screen, 8.0f);

        const bool light = synthface::lightPanel (id);
        for (size_t i = 0; i < cards.size(); ++i)
        {
            const auto& c = cards[i];
            const auto r = c.bounds.toFloat();
            g.setColour (light ? juce::Colours::white.withAlpha (0.42f) : juce::Colours::black.withAlpha (0.26f));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (c.colour.withAlpha (light ? 0.45f : 0.32f));
            g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (r.withHeight (4.0f).toNearestInt());
                g.setColour (c.colour); g.fillRoundedRectangle (r.withHeight (10.0f), 7.0f);
            }
            g.setFont (theme::font (11.5f, true));
            g.setColour (c.colour);
            g.drawText (sections[i].title, c.titleRect, juce::Justification::centredLeft);
            if (! c.powerRect.isEmpty())
            {
                const bool on = isOn (i);
                auto pr = c.powerRect.toFloat();
                g.setColour (on ? c.colour : c.colour.withAlpha (0.14f));
                g.fillRoundedRectangle (pr, pr.getHeight() * 0.5f);
                g.setColour (on ? (c.colour.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white) : c.colour);
                g.setFont (theme::font (10.0f, true));
                g.drawText (on ? "ON" : "OFF", pr, juce::Justification::centred);
            }
            if (! c.moreRect.isEmpty())
            {
                const bool open = c.showMore;
                g.setColour (c.colour.withAlpha (open ? 1.0f : 0.14f));
                g.fillRoundedRectangle (c.moreRect.toFloat(), 4.0f);
                g.setColour (open ? (c.colour.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white) : c.colour);
                g.setFont (theme::font (10.0f, true));
                g.drawText (open ? "BACK" : "MORE", c.moreRect, juce::Justification::centred);
            }
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // a switched-off section fades back
        const bool light = synthface::lightPanel (id);
        for (size_t i = 0; i < cards.size(); ++i)
            if (! cards[i].powerRect.isEmpty() && ! isOn (i))
            {
                auto body = cards[i].bounds.withTrimmedTop (cards[i].titleRect.getBottom() - cards[i].bounds.getY() + 26).toFloat();
                g.setColour ((light ? juce::Colours::white : juce::Colours::black).withAlpha (0.5f));
                g.fillRoundedRectangle (body.reduced (2, 0).withTrimmedBottom (2), 6.0f);
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (size_t i = 0; i < cards.size(); ++i)
            if (cards[i].powerRect.contains (e.getPosition()))
            {
                auto& c = cards[i];
                if (auto* q = fx.state.getParameter (sections[i].power))
                {
                    const int now = (int) fx.param (sections[i].power);
                    if (now > 0) c.lastOn = now;
                    q->beginChangeGesture();
                    q->setValueNotifyingHost (q->convertTo0to1 ((float) (now > 0 ? 0 : juce::jmax (1, c.lastOn))));
                    q->endChangeGesture();
                }
                repaint (c.bounds);
                return;
            }
        for (auto& c : cards)
            if (c.moreRect.contains (e.getPosition()))
            {
                c.showMore = ! c.showMore;
                resized();
                repaint (c.bounds);
                return;
            }
        dragOnScreen = onScreenDrag != nullptr && screen.contains (e.position);
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragOnScreen) return;
        auto r = screen.reduced (10, 8);
        onScreenDrag (fx, { juce::jlimit (0.0f, 0.999f, (e.position.x - r.getX()) / r.getWidth()), juce::jlimit (0.0f, 1.0f, (e.position.y - r.getY()) / r.getHeight()) });
        repaint (screen.toNearestInt());
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        bool overMore = false;
        for (auto& c : cards) overMore |= c.moreRect.contains (e.getPosition()) || c.powerRect.contains (e.getPosition());
        setMouseCursor (overMore ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (18, 10).withTrimmedTop (40).toFloat();
        const float cw = area.getWidth() / 24.0f, ch = area.getHeight() / 16.0f;
        auto cell = [&] (juce::Rectangle<float> gr)
        {
            return juce::Rectangle<float> (area.getX() + gr.getX() * cw, area.getY() + gr.getY() * ch, gr.getWidth() * cw, gr.getHeight() * ch).reduced (4, 3);
        };
        screen = cell (screenCells);
        for (size_t i = 0; i < cards.size(); ++i)
        {
            auto& sec = sections[i];
            auto& c = cards[i];
            c.bounds = cell (sec.grid).toNearestInt();
            auto r = c.bounds.reduced (8, 4).withTrimmedTop (3);
            auto head = r.removeFromTop (18);
            c.moreRect = c.extra.empty() ? juce::Rectangle<int>() : head.removeFromRight (44).reduced (0, 2);
            if (sec.power != nullptr) { if (! c.moreRect.isEmpty()) head.removeFromRight (6); c.powerRect = head.removeFromRight (40).reduced (0, 2); }
            c.titleRect = head;

            for (auto* k : c.main)  k->setVisible (! c.showMore);
            for (auto* k : c.extra) k->setVisible (c.showMore);
            if (c.graph != nullptr) c.graph->setVisible (! c.showMore);

            if (! c.switches.empty() || ! c.combos.empty())
            {
                // switches and drop-downs, wrapping onto a second row when the card is narrow
                std::vector<juce::Component*> parts (c.switches.begin(), c.switches.end());
                parts.insert (parts.end(), c.combos.begin(), c.combos.end());
                const int perRow = juce::jmax (1, juce::jmin ((int) parts.size(), r.getWidth() / 96));
                const int w = juce::jmin (r.getWidth() / perRow, c.switches.empty() ? 230 : 400);
                for (size_t k = 0; k < parts.size(); k += (size_t) perRow)
                {
                    auto row = r.removeFromTop (22);
                    for (size_t j = k; j < juce::jmin (parts.size(), k + (size_t) perRow); ++j) parts[j]->setBounds (row.removeFromLeft (w).reduced (2, 0));
                    r.removeFromTop (4);
                }
            }
            r.removeFromBottom (2);
            if (c.showMore) { placeKnobs (c.extra, r, c.extra.size() > 6 ? 2 : 1); continue; }
            if (c.graph != nullptr)
            {
                auto gr = c.main.empty() ? r : r.removeFromLeft (juce::roundToInt (r.getWidth() * sec.graphicShare));
                c.graph->setBounds (gr.reduced (2, 2));
                r.removeFromLeft (6);
            }
            placeKnobs (c.main, r, sec.knobRows);
        }
    }

private:
    struct Card
    {
        juce::Colour colour;
        std::unique_ptr<SkinLook> look;
        std::vector<Knob*> main, extra;
        std::vector<Switch*> switches;
        std::vector<juce::ComboBox*> combos;
        std::unique_ptr<synthface::Graph> graph;
        juce::Rectangle<int> bounds, titleRect, moreRect, powerRect;
        bool showMore = false;
        int lastOn = 1;
        bool wasOn = true;
    };

    bool isOn (size_t i) const { return sections[i].power == nullptr || fx.param (sections[i].power) > 0.5f; }

    static void placeKnobs (const std::vector<Knob*>& ks, juce::Rectangle<int> r, int rowsWanted)
    {
        const int nk = (int) ks.size();
        if (nk == 0) return;
        const int rows = juce::jlimit (1, nk, rowsWanted);
        const int perRow = (nk + rows - 1) / rows;
        const int rh = r.getHeight() / rows;
        const int w = juce::jmin (r.getWidth() / juce::jmax (1, perRow), 92);
        int k = 0;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = r.removeFromTop (rh);
            const int count = juce::jmin (perRow, nk - row * perRow);
            rr = rr.withSizeKeepingCentre (w * count, juce::jmin (rr.getHeight(), 96));
            for (int i = 0; i < count; ++i) ks[(size_t) k++]->setBounds (rr.removeFromLeft (w).reduced (1, 0));
        }
    }

    juce::String id;
    std::vector<FaceSection> sections;
    std::vector<Card> cards;
    juce::Rectangle<float> screenCells, screen;
    ScreenPainter painter;
    juce::OwnedArray<juce::ComboBox> comboBoxes;
    std::vector<const char*> comboIds;
    bool dragOnScreen = false;
};

} // namespace rs
