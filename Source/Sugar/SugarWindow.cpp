#include "SugarWindow.h"
#include "../UI/AppContext.h"
#include "../UI/Theme.h"
#include "../AudioEngine.h"

// =============================================================================
//  sugar. — the window
//
//  A boutique-plugin faceplate: graphite chassis, brushed rose-metal trim, a
//  mint and pink spectrum screen, three machined knobs, four modes, A/B, undo,
//  and one big lit ADD SUGAR button. Nothing is ever applied straight away:
//  Sugar listens, proposes, and waits for the person to accept.
// =============================================================================
namespace rs::sugar
{

namespace
{
    namespace col
    {
        const juce::Colour chassisTop (0xff26272c), chassisBottom (0xff17181b);
        const juce::Colour graphite (0xff1d1e22), screen (0xff0c0e10);
        const juce::Colour rose (0xffe0aea5), roseDeep (0xffa8726b), roseLight (0xfff6d5cd);
        const juce::Colour mint (0xff7df5c8), pink (0xffff7eb6);
        const juce::Colour text (0xffe9e3e1), textDim (0xff8f8a8c);
        const juce::Colour amber (0xffffc35a), red (0xffff5a5a);
    }

    juce::Font face (float size, bool bold = false) { return theme::font (size, bold); }

    void drawSpacedText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float spacing, juce::Justification j)
    {
        const auto& f = g.getCurrentFont();
        std::vector<float> widths;
        float w = 0;
        for (int i = 0; i < s.length(); ++i) { widths.push_back (juce::GlyphArrangement::getStringWidth (f, s.substring (i, i + 1))); w += widths.back() + spacing; }
        w -= spacing;
        float x = j.testFlags (juce::Justification::horizontallyCentred) ? r.getCentreX() - w * 0.5f : j.testFlags (juce::Justification::right) ? r.getRight() - w : r.getX();
        for (int i = 0; i < s.length(); ++i)
        {
            g.drawText (s.substring (i, i + 1), juce::Rectangle<float> (x, r.getY(), widths[(size_t) i] + 4, r.getHeight()), juce::Justification::centredLeft, false);
            x += widths[(size_t) i] + spacing;
        }
    }

    // brushed metal: fine horizontal lines over a gradient
    void brushed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour a, juce::Colour b, float corner)
    {
        g.setGradientFill (juce::ColourGradient (a, r.getX(), r.getY(), b, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        juce::Random rnd (7);
        g.saveState();
        juce::Path clip; clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.045f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        }
        g.restoreState();
    }

    // ---- the knobs ----
    struct SugarLook : public juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
            const float size = juce::jmin (r.getWidth(), r.getHeight());
            r = r.withSizeKeepingCentre (size, size);
            const auto c = r.getCentre();
            const float ang = a0 + pos * (a1 - a0);
            const bool on = s.isEnabled();
            // the ring
            juce::Path track; track.addCentredArc (c.x, c.y, size * 0.5f - 2, size * 0.5f - 2, 0, a0, a1, true);
            g.setColour (juce::Colours::black.withAlpha (0.6f)); g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (on)
            {
                juce::Path val; val.addCentredArc (c.x, c.y, size * 0.5f - 2, size * 0.5f - 2, 0, a0, ang, true);
                g.setGradientFill (juce::ColourGradient (col::mint, r.getX(), r.getBottom(), col::pink, r.getRight(), r.getY(), false));
                g.strokePath (val, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            // ticks
            for (int i = 0; i <= 10; ++i)
            {
                const float t = a0 + (a1 - a0) * i / 10.0f;
                const auto p1 = c.getPointOnCircumference (size * 0.5f + 3, t), p2 = c.getPointOnCircumference (size * 0.5f + (i % 5 == 0 ? 8.0f : 6.0f), t);
                g.setColour (col::textDim.withAlpha (0.5f)); g.drawLine ({ p1, p2 }, 1.0f);
            }
            // the machined body
            auto body = r.reduced (size * 0.13f);
            g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (body.translated (0, 3).expanded (1));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4b52), body.getX(), body.getY(), juce::Colour (0xff141518), body.getRight(), body.getBottom(), false));
            g.fillEllipse (body);
            auto cap = body.reduced (body.getWidth() * 0.12f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3b41), cap.getCentreX(), cap.getY(), juce::Colour (0xff222327), cap.getCentreX(), cap.getBottom(), false));
            g.fillEllipse (cap);
            // concentric brushing
            for (float rr = cap.getWidth() * 0.5f; rr > 2.0f; rr -= 1.6f)
            {
                g.setColour (juce::Colours::white.withAlpha (0.018f + 0.012f * std::sin (rr * 1.7f)));
                g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.8f);
            }
            g.setColour (col::rose.withAlpha (0.55f)); g.drawEllipse (cap, 1.2f);
            // the pointer
            const auto p0 = c.getPointOnCircumference (cap.getWidth() * 0.12f, ang), p1 = c.getPointOnCircumference (cap.getWidth() * 0.44f, ang);
            g.setColour (on ? col::roseLight : col::textDim); g.drawLine ({ p0, p1 }, 2.6f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (1.0f);
            const bool on = b.getToggleState();
            const bool enabled = b.isEnabled();
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xff3a2c2e) : juce::Colour (0xff2a2b30), r.getX(), r.getY(),
                                                     on ? juce::Colour (0xff241b1d) : juce::Colour (0xff1b1c20), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (on ? col::pink.withAlpha (0.9f) : col::rose.withAlpha (enabled ? (over ? 0.6f : 0.35f) : 0.15f));
            g.drawRoundedRectangle (r, 7.0f, on ? 1.6f : 1.0f);
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (r, 7.0f); }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (face (12.5f, true));
            g.setColour (b.getToggleState() ? col::pink : b.isEnabled() ? col::text : col::textDim.withAlpha (0.6f));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }
    };

    // ---- the big lit button ----
    class SugarButton : public juce::Button
    {
    public:
        SugarButton() : juce::Button ("ADD SUGAR") {}
        float glow = 0;     // 0..1, breathing
        juce::String label { "ADD SUGAR" };
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (12.0f);
            const bool on = isEnabled();
            const float lit = on ? 0.55f + 0.45f * glow + (over ? 0.15f : 0.0f) : 0.15f;
            // halo
            for (int i = 6; i >= 1; --i)
            {
                g.setColour (col::pink.withAlpha (0.045f * lit * (7 - i)));
                g.fillRoundedRectangle (r.expanded ((float) i * 2.0f), 18.0f + i);
            }
            g.setGradientFill (juce::ColourGradient (col::pink.withMultipliedBrightness (on ? 1.0f : 0.4f).withAlpha (0.95f), r.getX(), r.getY(),
                                                     col::mint.withMultipliedBrightness (on ? 0.85f : 0.35f).withAlpha (0.95f), r.getRight(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 18.0f);
            // glass
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.35f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.0f), r.getX(), r.getCentreY(), false));
            g.fillRoundedRectangle (r.withHeight (r.getHeight() * 0.5f).reduced (3, 2), 15.0f);
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (r, 18.0f); }
            g.setColour (col::roseLight.withAlpha (0.9f)); g.drawRoundedRectangle (r, 18.0f, 1.4f);
            g.setFont (face (19.0f, true));
            g.setColour (juce::Colour (0xff1a1012).withAlpha (on ? 0.92f : 0.6f));
            drawSpacedText (g, label, r, 2.4f, juce::Justification::centred);
        }
    };
}

// -----------------------------------------------------------------------------
//  The listening job: analyse, ask the engine, check its answer (off the message thread)
// -----------------------------------------------------------------------------
class SugarJob : public juce::Thread
{
public:
    SugarJob (AppContext& c, Provider& p, Settings s) : juce::Thread ("sugar"), ctx (c), provider (p), settings (s) {}
    std::atomic<double> progress { 0 };
    std::atomic<int> stage { 0 };   // 0 listening, 1 thinking, 2 done
    SessionAnalysis analysis;
    Validation result;
    juce::String error, json;
    juce::StringArray problems;
    std::function<void()> onDone;   // called on the message thread

    void run() override
    {
        auto prog = [this] (double p) { progress = p; return ! threadShouldExit(); };
        if (analyse (ctx.engine, ctx.project, analysis, prog, error))
        {
            stage = 1;
            json = provider.propose (analysis.toJson(), juce::JSON::toString (settings.toVar()), error);
            if (json.isNotEmpty())
            {
                auto plan = Plan::fromJson (json, problems);
                result = validate (plan, ctx.project, ctx.engine, settings);
            }
        }
        stage = 2;
        juce::MessageManager::callAsync ([cb = onDone] { if (cb) cb(); });
    }

private:
    AppContext& ctx;
    Provider& provider;
    Settings settings;
};

// -----------------------------------------------------------------------------
//  One proposed change in the review list
// -----------------------------------------------------------------------------
struct Row
{
    enum Kind { Track, Insert, Param, Master } kind;
    int index = 0;           // into the plan's vectors
    bool on = true;
    juce::String title, change, why;
};

class SugarPanel : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    explicit SugarPanel (AppContext& c) : ctx (c), provider (createLocalProvider())
    {
        setLookAndFeel (&look);
        setSize (880, 900);
        auto setupKnob = [this] (juce::Slider& s, const juce::String& tip)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRange (0.0, 1.0); s.setValue (0.5, juce::dontSendNotification); s.setDoubleClickReturnValue (true, 0.5);
            s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            s.setTooltip (tip);
            s.onValueChange = [this] { repaint(); };
            addAndMakeVisible (s);
        };
        setupKnob (warmth, "Warmth: more weight in the kick and bass, softer hats and percussion (Balance)");
        setupKnob (intensity, "Intensity: how far Sugar moves things toward a balanced mix, and how hard the drums hit");
        setupKnob (space, "Space: how wide groups of parts are spread, and how much room effects get");

        const char* modes[] { "BALANCE", "CLEAN", "MIX", "MASTER" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = modeButtons[(size_t) i];
            b.setButtonText (modes[i]);
            b.setClickingTogglesState (false);
            b.setToggleState (i == 0, juce::dontSendNotification);
            b.setEnabled (i == 0);   // only Balance has an engine in 0.1
            b.setTooltip (i == 0 ? "Balance: levels and panning, measured against where each part usually sits" : "Coming in a later Sugar");
            addAndMakeVisible (b);
        }

        for (auto* b : { &aButton, &bButton, &undoButton, &applyButton, &discardButton, &expandButton })
            addAndMakeVisible (*b);
        aButton.setTooltip ("Hear the mix as it was before Sugar");
        bButton.setTooltip ("Hear the mix with Sugar");
        undoButton.setTooltip ("Undo what Sugar applied (one step)");
        aButton.onClick = [this] { applier.showB (false, ctx.project); status = "A  -  before Sugar"; statusColour = col::amber; refresh(); };
        bButton.onClick = [this] { applier.showB (true, ctx.project); status = "B  -  with Sugar"; statusColour = col::pink; refresh(); };
        undoButton.onClick = [this] { if (applier.undo (ctx.project)) { status = "Undone: back to the mix before Sugar"; statusColour = col::textDim; summary.clear(); } refresh(); };
        applyButton.onClick = [this] { applySelected(); };
        discardButton.onClick = [this] { rows.clear(); pending = {}; list.updateContent(); status = "Proposal discarded."; statusColour = col::textDim; refresh(); };
        expandButton.setTooltip ("Write a longer creative direction");
        expandButton.onClick = [this] { expanded = ! expanded; direction.setMultiLine (expanded, true); direction.setReturnKeyStartsNewLine (expanded); resized(); repaint(); };

        direction.setTextToShowWhenEmpty ("Creative direction (optional): \"vocals forward, punchy drums, keep the ukulele\"", col::textDim);
        direction.setFont (face (14.0f));
        direction.setColour (juce::TextEditor::backgroundColourId, col::screen);
        direction.setColour (juce::TextEditor::outlineColourId, col::rose.withAlpha (0.25f));
        direction.setColour (juce::TextEditor::focusedOutlineColourId, col::pink.withAlpha (0.6f));
        direction.setColour (juce::TextEditor::textColourId, col::text);
        direction.setIndents (10, 8);
        direction.onTextChange = [this] { heard = describeDirection (direction.getText()); repaint(); };
        addAndMakeVisible (direction);

        addSugar.onClick = [this] { start(); };
        addAndMakeVisible (addSugar);

        list.setModel (this);
        list.setRowHeight (52);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);
        live.fill (-90.0f);
        refresh();
    }

    ~SugarPanel() override
    {
        stopTimer();
        if (job != nullptr) { job->onDone = nullptr; job->stopThread (60000); }
        setLookAndFeel (nullptr);
    }

    // only alive while the window is showing
    void setActive (bool on)
    {
        if (on) startTimerHz (30);
        else stopTimer();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        // chassis
        g.setGradientFill (juce::ColourGradient (col::chassisTop, 0, 0, col::chassisBottom, 0, r.getBottom(), false));
        g.fillRect (r);
        juce::Random rnd (3);
        for (int y = 0; y < getHeight(); y += 2) { g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.012f)); g.drawHorizontalLine (y, 0, r.getRight()); }
        // rose trim at the top and bottom
        brushed (g, r.withHeight (6), col::roseLight, col::roseDeep, 0);
        brushed (g, r.withTrimmedTop (r.getHeight() - 4), col::rose, col::roseDeep, 0);
        // screws
        for (auto p : { juce::Point<float> (14, 18), { r.getRight() - 14, 18 }, { 14, r.getBottom() - 14 }, { r.getRight() - 14, r.getBottom() - 14 } })
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5b60), p.x - 4, p.y - 4, juce::Colour (0xff202124), p.x + 4, p.y + 4, false));
            g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (p));
            g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawLine (p.x - 3, p.y + 1, p.x + 3, p.y - 1, 1.2f);
        }

        // ---- logo ----
        auto logo = juce::Rectangle<float> (34, 18, 400, 70);
        g.setFont (juce::Font (juce::FontOptions (64.0f, juce::Font::bold)).withExtraKerningFactor (-0.03f));
        juce::GlyphArrangement ga; ga.addLineOfText (g.getCurrentFont(), "sugar", logo.getX(), logo.getY() + 54);
        juce::Path word; ga.createPath (word);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillPath (word, juce::AffineTransform::translation (0, 3));
        g.setGradientFill (juce::ColourGradient (col::roseLight, 0, logo.getY() + 8, col::roseDeep, 0, logo.getY() + 60, false));
        g.fillPath (word);
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.strokePath (word, juce::PathStrokeType (0.8f));
        const float dotX = word.getBounds().getRight() + 6;
        for (int i = 3; i >= 1; --i) { g.setColour (col::mint.withAlpha (0.08f * (4 - i))); g.fillEllipse (juce::Rectangle<float> (12.0f + i * 5, 12.0f + i * 5).withCentre ({ dotX + 6, logo.getY() + 48 })); }
        g.setColour (col::mint); g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ dotX + 6, logo.getY() + 48 }));
        g.setFont (face (11.5f, true)); g.setColour (col::rose.withAlpha (0.85f));
        drawSpacedText (g, "INTELLIGENT SOUND ENGINE", { 38, 86, 400, 16 }, 3.2f, juce::Justification::left);

        // ---- engine status ----
        auto st = juce::Rectangle<float> (r.getRight() - 330, 30, 300, 40);
        g.setColour (col::screen.withAlpha (0.8f)); g.fillRoundedRectangle (st, 8.0f);
        g.setColour (col::rose.withAlpha (0.25f)); g.drawRoundedRectangle (st, 8.0f, 1.0f);
        const float pulse = 0.6f + 0.4f * std::sin (phase * 6.0f);
        const auto led = juce::Rectangle<float> (12, 12).withCentre ({ st.getX() + 20, st.getCentreY() });
        const bool busy = job != nullptr;
        g.setColour (statusColour.withAlpha (busy ? 0.25f * pulse : 0.2f)); g.fillEllipse (led.expanded (5));
        g.setColour (statusColour.withAlpha (busy ? pulse : 1.0f)); g.fillEllipse (led);
        g.setColour (col::text); g.setFont (face (12.5f, true));
        g.drawText (statusTitle(), st.withTrimmedLeft (36).withTrimmedRight (10), juce::Justification::centredLeft);
        g.setFont (face (11.0f)); g.setColour (col::textDim);
        g.drawText (provider->getName() + (provider->isLocal() ? "  -  runs on this computer" : ""), st.translated (0, 42).withHeight (16), juce::Justification::centredRight);

        // ---- spectrum screen ----
        paintScreen (g, screenArea.toFloat());

        // ---- labels ----
        g.setFont (face (11.0f, true)); g.setColour (col::rose.withAlpha (0.8f));
        drawSpacedText (g, "MODE", modeArea.toFloat().withHeight (14).translated (0, -20), 2.0f, juce::Justification::left);
        for (auto [s, name] : { std::pair<juce::Slider*, const char*> { &warmth, "WARMTH" }, { &intensity, "INTENSITY" }, { &space, "SPACE" } })
        {
            auto b = s->getBounds().toFloat();
            g.setFont (face (12.0f, true)); g.setColour (col::text);
            drawSpacedText (g, name, { b.getX(), b.getBottom() + 2, b.getWidth(), 16 }, 2.0f, juce::Justification::centred);
            g.setFont (face (11.0f)); g.setColour (col::textDim);
            g.drawText (juce::String (juce::roundToInt (s->getValue() * 100)) + "%", juce::Rectangle<float> (b.getX(), b.getBottom() + 18, b.getWidth(), 14), juce::Justification::centred);
        }
        if (! heard.isEmpty())
        {
            g.setFont (face (11.5f)); g.setColour (col::mint.withAlpha (0.85f));
            g.drawText ("Heard: " + heard.joinIntoString (", "), direction.getBounds().toFloat().translated (0, (float) direction.getHeight() + 2).withHeight (16), juce::Justification::centredLeft);
        }

        // ---- the review area ----
        auto rv = reviewArea.toFloat();
        g.setColour (col::screen.withAlpha (0.7f)); g.fillRoundedRectangle (rv, 10.0f);
        g.setColour (col::rose.withAlpha (0.2f)); g.drawRoundedRectangle (rv, 10.0f, 1.0f);
        g.setFont (face (11.5f, true)); g.setColour (col::rose);
        const int nOn = (int) std::count_if (rows.begin(), rows.end(), [] (const Row& x) { return x.on; });
        drawSpacedText (g, rows.empty() ? "PROPOSAL" : "PROPOSED CHANGES  " + juce::String (nOn) + " / " + juce::String ((int) rows.size()), rv.reduced (16, 10).withHeight (16), 2.0f, juce::Justification::left);
        if (summary.isNotEmpty())
        {
            g.setFont (face (12.5f)); g.setColour (col::text.withAlpha (0.85f));
            g.drawFittedText (summary, rv.reduced (16, 0).withTrimmedTop (30).withHeight (34).toNearestInt(), juce::Justification::topLeft, 2);
        }
        if (rows.empty())
        {
            g.setFont (face (13.5f)); g.setColour (col::textDim);
            g.drawFittedText (applier.hasResult() ? juce::String ("Sugar is in your mix. Use A / B to compare, or UNDO to take it back.")
                                                  : juce::String ("Press ADD SUGAR. Sugar listens to the whole song (it renders it once, offline), works out which part is which, "
                                                                  "and proposes level and pan changes. Nothing changes until you accept them."),
                              rv.reduced (24, 40).toNearestInt(), juce::Justification::centred, 4);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        for (int i = 1; i < 4; ++i)   // modes without an engine yet
        {
            auto b = modeButtons[(size_t) i].getBounds().toFloat();
            auto tag = juce::Rectangle<float> (40, 15).withCentre ({ b.getRight() - 28, b.getCentreY() });
            g.setColour (col::graphite); g.fillRoundedRectangle (tag, 7.0f);
            g.setColour (col::rose.withAlpha (0.22f)); g.fillRoundedRectangle (tag, 7.0f);
            g.setFont (face (9.0f, true)); g.setColour (col::rose.withAlpha (0.85f)); g.drawText ("SOON", tag, juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 0);
        r.removeFromTop (118);
        screenArea = r.removeFromTop (150);
        r.removeFromTop (34);
        auto controls = r.removeFromTop (178);
        modeArea = controls.removeFromLeft (150);
        auto m = modeArea;
        for (auto& b : modeButtons) { b.setBounds (m.removeFromTop (34)); m.removeFromTop (8); }
        controls.removeFromLeft (20);
        auto right = controls.removeFromRight (250);
        auto knobs = controls.withTrimmedBottom (40);
        const int kw = knobs.getWidth() / 3;
        for (auto* s : { &warmth, &intensity, &space }) s->setBounds (knobs.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 124), juce::jmin (kw, 124)));
        addSugar.setBounds (right.removeFromTop (118));
        right.removeFromTop (8);
        auto abRow = right.removeFromTop (36).reduced (12, 0);
        const int bw = (abRow.getWidth() - 16) / 3;
        aButton.setBounds (abRow.removeFromLeft (bw)); abRow.removeFromLeft (8);
        bButton.setBounds (abRow.removeFromLeft (bw)); abRow.removeFromLeft (8);
        undoButton.setBounds (abRow);
        r.removeFromTop (10);
        auto dirRow = r.removeFromTop (expanded ? 96 : 38);
        expandButton.setBounds (dirRow.removeFromRight (38).withHeight (38));
        dirRow.removeFromRight (6);
        direction.setBounds (dirRow);
        r.removeFromTop (24);
        reviewArea = r.withTrimmedBottom (20);
        auto inner = reviewArea.reduced (12, 10);
        inner.removeFromTop (64);
        auto buttons = inner.removeFromBottom (38);
        applyButton.setBounds (buttons.removeFromRight (200));
        buttons.removeFromRight (8);
        discardButton.setBounds (buttons.removeFromRight (110));
        inner.removeFromBottom (6);
        list.setBounds (inner);
    }

private:
    AppContext& ctx;
    SugarLook look;
    std::unique_ptr<Provider> provider;
    juce::Slider warmth, intensity, space;
    std::array<juce::TextButton, 4> modeButtons;
    juce::TextButton aButton { "A" }, bButton { "B" }, undoButton { "UNDO" }, applyButton { "APPLY SELECTED" }, discardButton { "DISCARD" }, expandButton { "+" };
    juce::TextEditor direction;
    SugarButton addSugar;
    juce::ListBox list;
    juce::Rectangle<int> screenArea, modeArea, reviewArea;
    bool expanded = false;
    float phase = 0;
    juce::StringArray heard;

    std::unique_ptr<SugarJob> job;
    SessionAnalysis lastAnalysis;
    Plan pending;
    std::vector<Row> rows;
    Applier applier;
    juce::String status { "Idle" }, summary;
    juce::Colour statusColour { col::textDim };

    // live spectrum (mint) and the song's measured balance (pink)
    juce::dsp::FFT fft { 11 };
    std::array<float, 4096> fftData {};
    std::array<float, 96> live {}, measured {};
    bool haveMeasured = false;

    juce::String statusTitle() const
    {
        if (job != nullptr)
            return job->stage.load() == 0 ? "LISTENING  " + juce::String (juce::roundToInt (job->progress.load() * 100)) + "%" : juce::String ("THINKING...");
        if (ctx.engine.isRecording()) return "RECORDING  -  SUGAR WAITS";
        return status.toUpperCase();
    }

    void refresh()
    {
        const bool busy = job != nullptr, rec = ctx.engine.isRecording();
        addSugar.setEnabled (! busy && ! rec);
        addSugar.label = busy ? juce::String ("LISTENING...") : juce::String ("ADD SUGAR");
        const bool any = std::any_of (rows.begin(), rows.end(), [] (const Row& x) { return x.on; });
        applyButton.setEnabled (! busy && ! rec && any);
        discardButton.setEnabled (! busy && ! rows.empty());
        aButton.setEnabled (applier.hasResult() && ! rec);
        bButton.setEnabled (applier.hasResult() && ! rec);
        aButton.setToggleState (applier.hasResult() && ! applier.isShowingB(), juce::dontSendNotification);
        bButton.setToggleState (applier.hasResult() && applier.isShowingB(), juce::dontSendNotification);
        undoButton.setEnabled (applier.canUndo (ctx.project) && ! rec);
        for (auto* s : { &warmth, &intensity, &space }) s->setEnabled (! busy);
        direction.setEnabled (! busy);
        repaint();
    }

    Settings currentSettings() const
    {
        Settings s;
        s.mode = Mode::Balance;
        s.warmth = (float) warmth.getValue(); s.intensity = (float) intensity.getValue(); s.space = (float) space.getValue();
        s.direction = direction.getText();
        return s;
    }

    void start()
    {
        if (job != nullptr) return;
        if (ctx.engine.isRecording()) { status = "Recording: Sugar waits"; statusColour = col::amber; refresh(); return; }
        if (ctx.project.getEndBeat() <= 0) { status = "Nothing to listen to yet"; statusColour = col::amber; refresh(); return; }
        if (ctx.engine.isPlaying()) ctx.engine.stop();   // Sugar renders the song offline; playback would be silent anyway
        rows.clear(); pending = {}; summary.clear(); list.updateContent();
        if (applier.hasResult() && ! applier.isShowingB()) applier.showB (true, ctx.project);
        applier.forget();
        job = std::make_unique<SugarJob> (ctx, *provider, currentSettings());
        juce::Component::SafePointer<SugarPanel> safe (this);
        job->onDone = [safe] { if (safe != nullptr) safe->finished(); };
        statusColour = col::amber;
        job->startThread (juce::Thread::Priority::normal);
        refresh();
    }

    void finished()
    {
        if (job == nullptr) return;
        job->stopThread (1000);
        if (job->error.isNotEmpty() && job->result.accepted.empty())
        {
            status = "Error"; statusColour = col::red; summary = job->error;
        }
        else
        {
            lastAnalysis = job->analysis;
            pending = job->result.accepted;
            buildRows();
            summary = pending.summary;
            if (! job->result.rejected.isEmpty()) summary << "  (" << job->result.rejected.size() << " suggestion" << (job->result.rejected.size() == 1 ? " was" : "s were") << " not allowed: " << job->result.rejected[0] << ")";
            status = rows.empty() ? "Balanced already" : "Ready  -  " + juce::String ((int) rows.size()) + " changes";
            statusColour = col::mint;
            // the measured balance of the song, for the screen
            // energy per octave at each band's centre, joined smoothly (log frequency)
            float cx[numBands], cy[numBands];
            for (int b = 0; b < numBands; ++b)
            {
                cx[b] = std::log2 (std::sqrt (bandEdges[b] * bandEdges[b + 1]));
                cy[b] = lastAnalysis.master.bands[b] - 10.0f * std::log10 (std::log2 (bandEdges[b + 1] / bandEdges[b]));
            }
            for (size_t i = 0; i < measured.size(); ++i)
            {
                const float frac = (float) i / (float) (measured.size() - 1);
                const float x = std::log2 (20.0f * std::pow (1000.0f, frac));
                int b = 0; while (b < numBands - 2 && x > cx[b + 1]) ++b;
                const float t = juce::jlimit (0.0f, 1.0f, (x - cx[b]) / (cx[b + 1] - cx[b]));
                const float s = t * t * (3.0f - 2.0f * t);
                measured[i] = cy[b] + (cy[b + 1] - cy[b]) * s;
            }
            haveMeasured = true;
        }
        job.reset();
        list.updateContent();
        refresh();
    }

    void buildRows()
    {
        rows.clear();
        auto db = [] (float a, float b) { const float d = 20.0f * std::log10 (juce::jmax (1.0e-5f, b) / juce::jmax (1.0e-5f, a)); return (d >= 0 ? "+" : "") + juce::String (d, 1) + " dB"; };
        auto panText = [] (float p) { const int v = juce::roundToInt (std::abs (p) * 100); return v == 0 ? juce::String ("C") : juce::String (v) + (p < 0 ? "L" : "R"); };
        auto roleOf = [this] (int id) { if (auto* t = lastAnalysis.find (id)) return juce::String (roleName (t->role)); return juce::String(); };
        for (size_t i = 0; i < pending.tracks.size(); ++i)
        {
            const auto& c = pending.tracks[i];
            juce::String change;
            if (c.volume) change << db (c.fromVolume, *c.volume);
            if (c.pan) change << (change.isEmpty() ? "" : "   ") << "pan " << panText (c.fromPan) << " > " << panText (*c.pan);
            rows.push_back ({ Row::Track, (int) i, true, c.trackName + "  (" + roleOf (c.trackId) + ")", change, c.why });
        }
        for (size_t i = 0; i < pending.inserts.size(); ++i)
            rows.push_back ({ Row::Insert, (int) i, true, pending.inserts[i].trackName, "+ " + pending.inserts[i].type.fromFirstOccurrenceOf ("builtin:", false, false), pending.inserts[i].why });
        for (size_t i = 0; i < pending.params.size(); ++i)
            rows.push_back ({ Row::Param, (int) i, true, pending.params[i].trackName + "  /  " + pending.params[i].fxName,
                              pending.params[i].param + " " + juce::String (pending.params[i].fromValue, 2) + " > " + juce::String (pending.params[i].value, 2), pending.params[i].why });
        if (pending.master.volume)
            rows.push_back ({ Row::Master, 0, true, "Master", db (pending.master.fromVolume, *pending.master.volume), pending.master.why });
    }

    void applySelected()
    {
        Plan chosen;
        chosen.provider = pending.provider; chosen.summary = pending.summary; chosen.mode = pending.mode;
        for (auto& r : rows)
        {
            if (! r.on) continue;
            if (r.kind == Row::Track) chosen.tracks.push_back (pending.tracks[(size_t) r.index]);
            if (r.kind == Row::Insert) chosen.inserts.push_back (pending.inserts[(size_t) r.index]);
            if (r.kind == Row::Param) chosen.params.push_back (pending.params[(size_t) r.index]);
            if (r.kind == Row::Master) chosen.master = pending.master;
        }
        // the project may have changed while the person read the list: check again
        auto v = validate (chosen, ctx.project, ctx.engine, currentSettings());
        juce::String err;
        if (v.accepted.empty() || ! applier.apply (v.accepted, ctx.project, ctx.engine, err))
        {
            status = err.isNotEmpty() ? err : juce::String ("Nothing left to apply"); statusColour = col::amber;
        }
        else
        {
            status = "Applied  -  B"; statusColour = col::pink;
            if (ctx.notify) ctx.notify ("Sugar applied " + juce::String (v.accepted.count()) + " change" + (v.accepted.count() == 1 ? "" : "s") + ". A / B in the Sugar window compares; Undo takes it back.");
            rows.clear(); pending = {};
            list.updateContent();
        }
        refresh();
    }

    // ---- the review list ----
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto& r = rows[(size_t) row];
        auto box = juce::Rectangle<float> (8, (float) h * 0.5f - 8, 16, 16);
        g.setColour (r.on ? col::mint : col::textDim.withAlpha (0.5f)); g.drawRoundedRectangle (box, 4.0f, 1.4f);
        if (r.on) { g.setColour (col::mint); g.fillRoundedRectangle (box.reduced (4), 2.0f); }
        g.setFont (face (13.0f, true)); g.setColour (r.on ? col::text : col::textDim);
        g.drawText (r.title, 34, 2, w - 250, 20, juce::Justification::centredLeft);
        g.setFont (face (13.0f, true)); g.setColour (r.on ? col::pink : col::textDim);
        g.drawText (r.change, w - 220, 2, 212, 20, juce::Justification::centredRight);
        g.setFont (face (11.5f)); g.setColour (col::textDim);
        g.drawFittedText (r.why, 34, 21, w - 42, 30, juce::Justification::topLeft, 2, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawHorizontalLine (h - 1, 8, (float) w - 8);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        rows[(size_t) row].on = ! rows[(size_t) row].on;
        list.repaintRow (row);
        refresh();
    }
    juce::String getTooltipForRow (int row) override { return row >= 0 && row < (int) rows.size() ? rows[(size_t) row].why : juce::String(); }

    // ---- the screen ----
    void timerCallback() override
    {
        phase += 1.0f / 30.0f;
        addSugar.glow = 0.5f + 0.5f * std::sin (phase * 2.2f);
        addSugar.repaint();
        // the live output, while something plays
        const int end = ctx.project.scopePos.load();
        const int n = 2048;
        for (int i = 0; i < n; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (n - 1));
            fftData[(size_t) i] = ctx.project.scope[(size_t) ((end - n + i) & (Project::scopeSize - 1))] * w;
        }
        std::fill (fftData.begin() + n, fftData.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftData.data(), true);
        const double sr = juce::jmax (8000.0, ctx.project.scopeRate.load());
        for (size_t i = 0; i < live.size(); ++i)
        {
            const float frac = (float) i / (float) (live.size() - 1);
            const float hz = 20.0f * std::pow (1000.0f, frac);
            const int k = juce::jlimit (1, n / 2 - 1, (int) (hz * n / sr));
            const float mag = juce::jmax (fftData[(size_t) k], fftData[(size_t) k + 1]);
            const float dbv = 20.0f * std::log10 (mag / (n * 0.25f) + 1.0e-7f) + 4.5f * std::log2 (juce::jmax (20.0f, hz) / 1000.0f);
            live[i] = dbv > live[i] ? dbv : live[i] - 1.2f;
            live[i] = juce::jmax (-90.0f, live[i]);
        }
        if (job != nullptr || ctx.engine.isRecording()) refresh();
        else if (undoButton.isEnabled() != applier.canUndo (ctx.project)) refresh();
        repaint (screenArea.expanded (4));
        repaint (getLocalBounds().removeFromTop (110));
    }

    void paintScreen (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 2), 12.0f);
        g.setColour (col::screen); g.fillRoundedRectangle (r, 12.0f);
        g.setColour (col::rose.withAlpha (0.3f)); g.drawRoundedRectangle (r, 12.0f, 1.2f);
        auto in = r.reduced (14, 12);
        // grid
        g.setFont (face (9.5f));
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = in.getX() + in.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawVerticalLine ((int) x, in.getY(), in.getBottom());
            g.setColour (col::textDim.withAlpha (0.6f));
            g.drawText (hz >= 1000 ? juce::String ((int) (hz / 1000)) + "k" : juce::String ((int) hz), juce::Rectangle<float> (x - 20, in.getBottom() - 12, 40, 12), juce::Justification::centred);
        }
        for (int i = 1; i < 4; ++i) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawHorizontalLine ((int) (in.getY() + in.getHeight() * i / 4.0f), in.getX(), in.getRight()); }
        auto curve = [&] (const std::array<float, 96>& v, float floorDb, float topDb, bool fill, juce::Colour c)
        {
            juce::Path p;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const float x = in.getX() + in.getWidth() * (float) i / (float) (v.size() - 1);
                const float y = juce::jmap (juce::jlimit (floorDb, topDb, v[i]), floorDb, topDb, in.getBottom() - 14, in.getY());
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            if (fill)
            {
                juce::Path f (p); f.lineTo (in.getRight(), in.getBottom() - 14); f.lineTo (in.getX(), in.getBottom() - 14); f.closeSubPath();
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.35f), 0, in.getY(), c.withAlpha (0.02f), 0, in.getBottom(), false));
                g.fillPath (f);
            }
            g.setColour (c.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved));
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
        };
        if (haveMeasured)
        {
            float mx = -200; for (auto v : measured) mx = juce::jmax (mx, v);
            std::array<float, 96> shifted {}; for (size_t i = 0; i < measured.size(); ++i) shifted[i] = measured[i] - mx;
            curve (shifted, -36.0f, 3.0f, false, col::pink);
        }
        curve (live, -84.0f, -12.0f, true, col::mint);
        g.setFont (face (10.5f, true));
        g.setColour (col::mint); g.drawText ("NOW PLAYING", in.withHeight (14), juce::Justification::topLeft);
        if (haveMeasured) { g.setColour (col::pink); g.drawText ("YOUR SONG, MEASURED", in.withHeight (14).withTrimmedLeft (96), juce::Justification::topLeft); }
    }
};

// -----------------------------------------------------------------------------
SugarWindow::SugarWindow (AppContext& ctx)
    : juce::DocumentWindow ("sugar.", juce::Colour (0xff17181b), juce::DocumentWindow::closeButton)
{
    setUsingNativeTitleBar (true);
    panel = new SugarPanel (ctx);
    setContentOwned (panel, true);
    setResizable (false, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    panel->setActive (true);
}

SugarWindow::~SugarWindow() = default;

void SugarWindow::show()
{
    setVisible (true);
    toFront (true);
    panel->setActive (true);
}

void SugarWindow::closeButtonPressed()
{
    panel->setActive (false);   // nothing of Sugar runs while it's closed
    setVisible (false);
}

}
