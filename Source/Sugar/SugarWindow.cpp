#include "SugarWindow.h"
#include "../UI/AppContext.h"
#include "../UI/Theme.h"
#include "../AudioEngine.h"
#include "../Effects.h"
#include "SugarEvaluate.h"
#include "SugarGenre.h"
#include "SugarIntent.h"

// =============================================================================
//  sugar. — the window
//
//  A boutique-plugin faceplate: graphite chassis, brushed rose-metal trim, a
//  spectrum screen (now playing, before, with Sugar), three machined knobs, five
//  modes, genre and loudness target, A/B with loudness matching, undo, and one
//  big lit ADD SUGAR button. Nothing is ever applied straight away: Sugar
//  listens and tries things in a private copy, and waits for the person to accept.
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
//  The job: Sugar's work on its own thread, in its own sandbox. The sandbox is a
//  copy made here, on the message thread; the person can keep playing, editing
//  and recording the real project while Sugar listens and tries things.
// -----------------------------------------------------------------------------
class SugarJob : public juce::Thread
{
public:
    enum Kind { Run, Listen, Measure };
    SugarJob (Project& live, double sampleRate, Provider& p, Kind k, Settings s, std::map<int, Role> roles, Plan plan)
        : juce::Thread ("sugar"), box (std::make_unique<Sandbox> (live, sampleRate)), provider (p), kind (k), settings (std::move (s)),
          roleOverrides (std::move (roles)), toMeasure (std::move (plan)) {}
    ~SugarJob() override { stopThread (60000); }

    std::atomic<double> progress { 0 };
    juce::String getText() const { const juce::ScopedLock sl (textLock); return text; }
    const Kind kind;
    EvalResult result;
    bool ok = false;
    std::function<void()> onDone;   // called on the message thread

    void run() override
    {
        Evaluator ev (*box, provider, [this] (double x, const juce::String& t)
        {
            progress = x;
            { const juce::ScopedLock sl (textLock); text = t; }
            return ! threadShouldExit();
        });
        if (kind == Run) ok = ev.run (settings, roleOverrides, result);
        else if (kind == Listen) ok = ev.listen (roleOverrides, result.before, result.error);
        else ok = ev.measure (toMeasure, roleOverrides, result.after, result.error);
        if (! ok && (threadShouldExit() || result.error.startsWith ("Cancel"))) result.cancelled = true;
        juce::MessageManager::callAsync ([cb = onDone] { if (cb) cb(); });
    }

private:
    std::unique_ptr<Sandbox> box;
    Provider& provider;
    Settings settings;
    std::map<int, Role> roleOverrides;
    Plan toMeasure;
    juce::CriticalSection textLock;
    juce::String text { "Starting" };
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
        look.setColour (juce::PopupMenu::backgroundColourId, col::graphite);
        look.setColour (juce::PopupMenu::textColourId, col::text);
        look.setColour (juce::PopupMenu::highlightedBackgroundColourId, col::pink.withAlpha (0.25f));
        look.setColour (juce::PopupMenu::highlightedTextColourId, col::roseLight);
        look.setColour (juce::ComboBox::backgroundColourId, col::screen);
        look.setColour (juce::ComboBox::textColourId, col::text);
        look.setColour (juce::ComboBox::outlineColourId, col::rose.withAlpha (0.3f));
        look.setColour (juce::ComboBox::arrowColourId, col::rose);
        look.setColour (juce::TooltipWindow::backgroundColourId, col::graphite);
        setSize (1000, 900);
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
        setupKnob (warmth, "Warmth: tonal balance, low-end weight and saturation (more = warmer, less = brighter)");
        setupKnob (intensity, "Intensity: how strong compression, transients and corrections are, and how far levels move");
        setupKnob (space, "Space: panning spread, stereo width, reverb and delay");

        const char* modes[] { "BALANCE", "CLEAN", "MIX", "MASTER", "FULL SUGAR" };
        const char* tips[] { "Balance: levels and panning, measured against where each part usually sits",
                             "Clean: corrective work only (rumble, DC, mud, harsh resonances, sibilance, noise on voices, uneven vocal level)",
                             "Mix: EQ, dynamics and space, decided from measurements (masking, kick and bass, vocal clarity, transients)",
                             "Master: tone, glue and a true-peak limiter to the loudness target",
                             "Full Sugar: Clean, Balance, Mix, Evaluate and Master in one go; one proposal, one undo step" };
        for (int i = 0; i < 5; ++i)
        {
            auto& b = modeButtons[(size_t) i];
            b.setButtonText (modes[i]);
            b.setClickingTogglesState (false);
            b.setToggleState (i == 0, juce::dontSendNotification);
            b.setTooltip (tips[i]);
            b.onClick = [this, i] { modeIndex = i; for (int k = 0; k < 5; ++k) modeButtons[(size_t) k].setToggleState (k == i, juce::dontSendNotification); refresh(); };
            addAndMakeVisible (b);
        }

        genreBox.addItem ("Genre: Automatic", 1);
        for (size_t i = 0; i < genres().size(); ++i) genreBox.addItem (genres()[i].name, (int) i + 2);
        genreBox.setSelectedId (1, juce::dontSendNotification);
        genreBox.setTooltip ("A starting point for levels, dynamics, space and the loudness target. Your direction and the knobs come first.");
        targetBox.addItem ("Target: from the genre", 1);
        int id = 2;
        for (auto& lp : loudnessPresets()) targetBox.addItem (lp.name + "  " + juce::String (juce::roundToInt (lp.lufs)) + " LUFS", id++);
        targetBox.addItem ("Custom", id);
        targetBox.setSelectedId (1, juce::dontSendNotification);
        targetBox.setTooltip ("Master loudness target (integrated LUFS). A goal: Sugar stops short and says so rather than flatten the song.");
        targetBox.onChange = [this] { customLufs.setVisible (targetBox.getSelectedId() == targetBox.getNumItems()); resized(); };
        customLufs.setSliderStyle (juce::Slider::LinearBar);
        customLufs.setRange (-24.0, -6.0, 0.5); customLufs.setValue (-14.0, juce::dontSendNotification);
        customLufs.setTextValueSuffix (" LUFS");
        customLufs.setColour (juce::Slider::trackColourId, col::pink.withAlpha (0.35f));
        customLufs.setColour (juce::Slider::backgroundColourId, col::screen);
        customLufs.setColour (juce::Slider::textBoxTextColourId, col::text);
        customLufs.setColour (juce::Slider::textBoxOutlineColourId, col::rose.withAlpha (0.3f));
        customLufs.setVisible (false);
        ceilingBox.addItem ("Ceiling -1.0 dBTP", 1); ceilingBox.addItem ("Ceiling -2.0 dBTP", 2); ceilingBox.addItem ("Ceiling -0.5 dBTP", 3); ceilingBox.addItem ("Ceiling -0.3 dBTP", 4);
        ceilingBox.setSelectedId (1, juce::dontSendNotification);
        ceilingBox.setTooltip ("Highest true peak Master allows. -1 dBTP is safe for streaming and lossy encoding.");
        for (int i = 1; i <= 5; ++i) roundsBox.addItem (juce::String (i) + (i == 1 ? " round" : " rounds"), i);
        roundsBox.setSelectedId (3, juce::dontSendNotification);
        roundsBox.setTooltip ("How many times Sugar tries its proposal in private, measures it and improves it");
        for (auto* b : { &genreBox, &targetBox, &ceilingBox, &roundsBox }) addAndMakeVisible (*b);
        addChildComponent (customLufs);

        for (auto* b : { &aButton, &bButton, &undoButton, &matchButton, &applyButton, &discardButton, &expandButton, &listenButton, &importButton, &exportButton, &measureButton,
                         &tabProposal, &tabParts, &tabCompare })
            addAndMakeVisible (*b);
        aButton.setTooltip ("Hear the mix as it was before Sugar");
        bButton.setTooltip ("Hear the mix with Sugar");
        undoButton.setTooltip ("Undo what Sugar applied (one step)");
        matchButton.setTooltip ("Loudness-matched A / B: B plays at A's loudness, so you judge the sound, not the level. Only what you hear; never saved or exported.");
        matchButton.setClickingTogglesState (true);
        matchButton.setToggleState (true, juce::dontSendNotification);
        matchButton.onClick = [this] { refresh(); };
        aButton.onClick = [this] { applier.showB (false, ctx.project); status = "A  -  before Sugar"; statusColour = col::amber; refresh(); };
        bButton.onClick = [this] { applier.showB (true, ctx.project); status = "B  -  with Sugar"; statusColour = col::pink; refresh(); };
        undoButton.onClick = [this] { if (applier.undo (ctx.project)) { status = "Undone: back to the mix before Sugar"; statusColour = col::textDim; summary.clear(); } refresh(); };
        applyButton.onClick = [this] { applySelected(); };
        discardButton.onClick = [this] { rows.clear(); pending = {}; list.updateContent(); status = "Proposal discarded."; statusColour = col::textDim; refresh(); };
        expandButton.setTooltip ("Write a longer creative direction");
        expandButton.onClick = [this] { expanded = ! expanded; direction.setMultiLine (expanded, true); direction.setReturnKeyStartsNewLine (expanded); resized(); repaint(); };
        listenButton.setTooltip ("Listen to the song and show which part Sugar thinks is which, so you can correct it before anything is proposed");
        listenButton.onClick = [this] { startJob (SugarJob::Listen); };
        importButton.setTooltip ("Load instructions (sugar.instructions/1), a session analysis (sugar.analysis) or an evaluation (sugar.evaluation/1) from a JSON file");
        importButton.onClick = [this] { importJson(); };
        exportButton.setTooltip ("Save the session analysis, the proposal or the before / after evaluation as JSON, for another tool or a later look");
        exportButton.onClick = [this] { exportMenu(); };
        measureButton.setTooltip ("Try only the ticked changes in private and measure them (after ticking items off, or for imported instructions)");
        measureButton.onClick = [this] { startJob (SugarJob::Measure); };
        for (auto* t : { &tabProposal, &tabParts, &tabCompare })
        {
            t->setClickingTogglesState (false);
            t->onClick = [this, t] { tab = t == &tabProposal ? 0 : t == &tabParts ? 1 : 2; refresh(); resized(); };
        }

        direction.setTextToShowWhenEmpty ("Creative direction (optional): \"vocals forward, punchy drums, keep the ukulele\"", col::textDim);
        direction.setFont (face (14.0f));
        direction.setColour (juce::TextEditor::backgroundColourId, col::screen);
        direction.setColour (juce::TextEditor::outlineColourId, col::rose.withAlpha (0.25f));
        direction.setColour (juce::TextEditor::focusedOutlineColourId, col::pink.withAlpha (0.6f));
        direction.setColour (juce::TextEditor::textColourId, col::text);
        direction.setIndents (10, 8);
        direction.onTextChange = [this] { readDirectionNow(); };
        addAndMakeVisible (direction);

        addSugar.onClick = [this] { if (job != nullptr) cancel(); else startJob (SugarJob::Run); };
        addAndMakeVisible (addSugar);

        for (auto* l : { &list, &parts })
        {
            l->setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
            l->setOutlineThickness (0);
            addChildComponent (*l);
        }
        list.setModel (this);
        list.setRowHeight (52);
        parts.setModel (&partsModel);
        parts.setRowHeight (30);
        live.fill (-90.0f);
        refresh();
    }

    ~SugarPanel() override
    {
        stopTimer();
        ctx.engine.monitorTrimDb = 0.0f;
        if (job != nullptr) { job->onDone = nullptr; job->signalThreadShouldExit(); job.reset(); }
        setLookAndFeel (nullptr);
    }

    // only alive while the window is showing
    void setActive (bool on)
    {
        if (on) startTimerHz (30);
        else { stopTimer(); ctx.engine.monitorTrimDb = 0.0f; }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        // chassis
        g.setGradientFill (juce::ColourGradient (col::chassisTop, 0, 0, col::chassisBottom, 0, r.getBottom(), false));
        g.fillRect (r);
        juce::Random rnd (3);
        for (int y = 0; y < getHeight(); y += 2) { g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.012f)); g.drawHorizontalLine (y, 0, r.getRight()); }
        brushed (g, r.withHeight (6), col::roseLight, col::roseDeep, 0);
        brushed (g, r.withTrimmedTop (r.getHeight() - 4), col::rose, col::roseDeep, 0);
        for (auto p : { juce::Point<float> (14, 18), { r.getRight() - 14, 18 }, { 14, r.getBottom() - 14 }, { r.getRight() - 14, r.getBottom() - 14 } })
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5b60), p.x - 4, p.y - 4, juce::Colour (0xff202124), p.x + 4, p.y + 4, false));
            g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (p));
            g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawLine (p.x - 3, p.y + 1, p.x + 3, p.y - 1, 1.2f);
        }

        // ---- logo ----
        auto logo = juce::Rectangle<float> (34, 14, 400, 70);
        g.setFont (juce::Font (juce::FontOptions (58.0f, juce::Font::bold)).withExtraKerningFactor (-0.03f));
        juce::GlyphArrangement ga; ga.addLineOfText (g.getCurrentFont(), "sugar", logo.getX(), logo.getY() + 50);
        juce::Path word; ga.createPath (word);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillPath (word, juce::AffineTransform::translation (0, 3));
        g.setGradientFill (juce::ColourGradient (col::roseLight, 0, logo.getY() + 8, col::roseDeep, 0, logo.getY() + 56, false));
        g.fillPath (word);
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.strokePath (word, juce::PathStrokeType (0.8f));
        const float dotX = word.getBounds().getRight() + 6;
        for (int i = 3; i >= 1; --i) { g.setColour (col::mint.withAlpha (0.08f * (4 - i))); g.fillEllipse (juce::Rectangle<float> (12.0f + i * 5, 12.0f + i * 5).withCentre ({ dotX + 6, logo.getY() + 44 })); }
        g.setColour (col::mint); g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ dotX + 6, logo.getY() + 44 }));
        g.setFont (face (11.5f, true)); g.setColour (col::rose.withAlpha (0.85f));
        drawSpacedText (g, "INTELLIGENT SOUND ENGINE", { 38, 76, 400, 16 }, 3.2f, juce::Justification::left);

        // ---- engine status ----
        auto st = juce::Rectangle<float> (r.getRight() - 410, 24, 380, 40);
        g.setColour (col::screen.withAlpha (0.8f)); g.fillRoundedRectangle (st, 8.0f);
        g.setColour (col::rose.withAlpha (0.25f)); g.drawRoundedRectangle (st, 8.0f, 1.0f);
        const float pulse = 0.6f + 0.4f * std::sin (phase * 6.0f);
        const auto led = juce::Rectangle<float> (12, 12).withCentre ({ st.getX() + 20, st.getCentreY() });
        const bool busy = job != nullptr;
        g.setColour (statusColour.withAlpha (busy ? 0.25f * pulse : 0.2f)); g.fillEllipse (led.expanded (5));
        g.setColour (statusColour.withAlpha (busy ? pulse : 1.0f)); g.fillEllipse (led);
        g.setColour (col::text); g.setFont (face (12.5f, true));
        g.drawFittedText (statusTitle(), st.withTrimmedLeft (36).withTrimmedRight (10).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        if (busy)
        {
            auto bar = st.withTrimmedLeft (36).withTrimmedRight (10).removeFromBottom (5).translated (0, -4);
            g.setColour (col::rose.withAlpha (0.15f)); g.fillRoundedRectangle (bar, 2.0f);
            g.setColour (col::pink); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, job->progress.load())), 2.0f);
        }
        g.setFont (face (11.0f)); g.setColour (col::textDim);
        g.drawText (provider->getName() + (provider->isLocal() ? "  -  runs on this computer, no account needed" : ""), st.translated (0, 42).withHeight (16), juce::Justification::centredRight);

        // ---- spectrum screen ----
        paintScreen (g, screenArea.toFloat());

        // ---- labels ----
        g.setFont (face (11.0f, true)); g.setColour (col::rose.withAlpha (0.8f));
        drawSpacedText (g, "MODE", modeArea.toFloat().withHeight (14).translated (0, -18), 2.0f, juce::Justification::left);
        for (auto [s, name] : { std::pair<juce::Slider*, const char*> { &warmth, "WARMTH" }, { &intensity, "INTENSITY" }, { &space, "SPACE" } })
        {
            auto b = s->getBounds().toFloat();
            g.setFont (face (12.0f, true)); g.setColour (col::text);
            drawSpacedText (g, name, { b.getX(), b.getBottom() + 2, b.getWidth(), 16 }, 2.0f, juce::Justification::centred);
            g.setFont (face (11.0f)); g.setColour (col::textDim);
            g.drawText (juce::String (juce::roundToInt (s->getValue() * 100)) + "%", juce::Rectangle<float> (b.getX(), b.getBottom() + 18, b.getWidth(), 14), juce::Justification::centred);
        }
        if (! heard.isEmpty() || ! unheard.isEmpty())
        {
            // what Sugar will do with the direction, before it does anything (the whole list is in the tooltip)
            g.setFont (face (11.5f)); g.setColour (col::mint.withAlpha (0.85f));
            auto line = "Understood: " + (heard.isEmpty() ? juce::String ("nothing it can act on") : heard.joinIntoString ("; "));
            if (! unheard.isEmpty()) line << juce::String (juce::CharPointer_UTF8 ("   \xc2\xb7   not used: ")) << unheard.joinIntoString (", ");
            g.drawFittedText (line, direction.getBounds().translated (0, direction.getHeight() + 2).withHeight (16), juce::Justification::centredLeft, 1, 1.0f);
        }

        // ---- the review area ----
        auto rv = reviewArea.toFloat();
        g.setColour (col::screen.withAlpha (0.7f)); g.fillRoundedRectangle (rv, 10.0f);
        g.setColour (col::rose.withAlpha (0.2f)); g.drawRoundedRectangle (rv, 10.0f, 1.0f);
        if (stale)
        {
            auto banner = rv.reduced (12, 0).withTrimmedTop (46).withHeight (22);
            g.setColour (col::amber.withAlpha (0.15f)); g.fillRoundedRectangle (banner, 6.0f);
            g.setFont (face (12.0f, true)); g.setColour (col::amber);
            g.drawText ("The project changed since Sugar listened: this proposal can't be applied. Press ADD SUGAR again.", banner.reduced (10, 0), juce::Justification::centredLeft);
        }
        if (tab == 0) paintProposal (g, rv);
        else if (tab == 1) paintParts (g, rv);
        else paintCompare (g, contentArea.toFloat());
    }

    void paintProposal (juce::Graphics& g, juce::Rectangle<float> rv)
    {
        if (summary.isNotEmpty() && ! stale)
        {
            g.setFont (face (12.5f)); g.setColour (col::text.withAlpha (0.85f));
            g.drawFittedText (summary, rv.reduced (16, 0).withTrimmedTop (44).withHeight (34).toNearestInt(), juce::Justification::topLeft, 2);
        }
        if (rows.empty())
        {
            g.setFont (face (13.5f)); g.setColour (col::textDim);
            g.drawFittedText (applier.hasResult() ? juce::String ("Sugar is in your mix. Use A / B to compare (MATCH LOUDNESS plays both at the same level), or UNDO to take it back.")
                                                  : juce::String ("Pick a mode and press ADD SUGAR. Sugar copies the project into a private sandbox, listens to the whole song, "
                                                                  "tries its proposal there, measures the result and improves it, then shows you what it would change. "
                                                                  "Your project keeps playing and nothing changes until you apply."),
                              contentArea.reduced (24, 20), juce::Justification::centred, 5);
        }
        const int nOn = (int) std::count_if (rows.begin(), rows.end(), [] (const Row& x) { return x.on; });
        if (! rows.empty())
        {
            g.setFont (face (11.0f, true)); g.setColour (col::rose);
            g.drawText (juce::String (nOn) + " / " + juce::String ((int) rows.size()) + " ticked" + (afterMatchesSelection ? juce::String() : juce::String ("  -  press MEASURE to hear numbers for this selection")),
                        tickedArea.toFloat(), juce::Justification::centredLeft);
        }
    }

    void paintParts (juce::Graphics& g, juce::Rectangle<float> rv)
    {
        g.setFont (face (12.5f)); g.setColour (col::text.withAlpha (0.85f));
        g.drawFittedText (analysed.tracks.empty() ? juce::String ("Press LISTEN: Sugar works out which part is which. Click a part to correct it; your corrections are used by every mode.")
                                                  : juce::String ("What Sugar thinks each part is. Click one to correct it (corrections stay until you close RENASOUND)."),
                          rv.reduced (16, 0).withTrimmedTop (44).withHeight (34).toNearestInt(), juce::Justification::topLeft, 2);
    }

    // ---- before / after ----
    void paintCompare (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const auto& b = evaluation["before"]; const auto& a = evaluation["after"];
        if (! b.isObject())
        {
            g.setFont (face (13.5f)); g.setColour (col::textDim);
            g.drawFittedText ("After Sugar has tried a proposal, the song's numbers before and after are here: loudness, true peak, dynamics, stereo, and where the energy sits.",
                              area.reduced (24, 20).toNearestInt(), juce::Justification::centred, 3);
            return;
        }
        auto left = area.removeFromLeft (area.getWidth() * 0.46f).reduced (8, 4);
        auto right = area.reduced (8, 4);
        auto num = [] (const juce::var& v, const char* k) { return v[k].isVoid() ? std::numeric_limits<float>::quiet_NaN() : (float) (double) v[k]; };
        struct M { const char* key; const char* label; const char* unit; int dec; bool lowerBetter; };
        const M rowsM[] { { "loudnessLufs", "Loudness (integrated)", "LUFS", 1, false }, { "shortTermMaxLufs", "Loudest 3 s", "LUFS", 1, false },
                          { "truePeakDb", "True peak", "dBTP", 1, true }, { "loudnessRangeLu", "Loudness range", "LU", 1, false },
                          { "crestDb", "Peak to average", "dB", 1, false }, { "correlation", "Stereo correlation", "", 2, false },
                          { "monoLossDb", "Lost in mono", "dB", 1, false }, { "vocalPresenceToRestDb", "Vocal over the rest (1-8 kHz)", "dB", 1, false },
                          { "kickBassOverlap", "Kick hits the bass covers", "", 2, true } };
        g.setFont (face (11.0f, true)); g.setColour (col::rose);
        auto head = left.removeFromTop (18);
        g.drawText ("", head, juce::Justification::left);
        g.drawText ("BEFORE", head.withTrimmedLeft (head.getWidth() - 160).withWidth (70), juce::Justification::centredRight);
        g.drawText ("AFTER", head.withTrimmedLeft (head.getWidth() - 80).withWidth (70), juce::Justification::centredRight);
        for (auto& m : rowsM)
        {
            const float vb = num (b, m.key), va = num (a, m.key);
            if (std::isnan (vb) && std::isnan (va)) continue;
            auto row = left.removeFromTop (22);
            g.setFont (face (12.0f)); g.setColour (col::text);
            g.drawText (m.label, row, juce::Justification::centredLeft);
            auto fmt = [&m] (float v) { return std::isnan (v) ? juce::String ("-") : juce::String (v, m.dec) + (m.unit[0] ? juce::String (" ") + m.unit : juce::String()); };
            g.setColour (col::textDim);
            g.drawText (fmt (vb), row.withTrimmedLeft (row.getWidth() - 160).withWidth (70), juce::Justification::centredRight);
            g.setFont (face (12.0f, true)); g.setColour (col::pink);
            g.drawText (fmt (va), row.withTrimmedLeft (row.getWidth() - 80).withWidth (70), juce::Justification::centredRight);
            g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawHorizontalLine ((int) row.getBottom(), row.getX(), row.getRight());
        }
        // where the energy sits, band by band
        g.setFont (face (11.0f, true)); g.setColour (col::rose);
        g.drawText ("ENERGY PER BAND", right.removeFromTop (18), juce::Justification::centredLeft);
        auto bars = right.removeFromTop (150);
        const float bw = bars.getWidth() / numBands;
        for (int i = 0; i < numBands; ++i)
        {
            const float vb = num (b["bandsDb"], bandName (i)), va = num (a["bandsDb"], bandName (i));
            auto col_ = bars.withX (bars.getX() + i * bw).withWidth (bw).reduced (3, 0);
            auto h = [&] (float v) { return std::isnan (v) ? 0.0f : juce::jmap (juce::jlimit (-45.0f, 0.0f, v), -45.0f, 0.0f, 0.0f, col_.getHeight() - 16); };
            auto base = col_.withTrimmedBottom (16);
            g.setColour (col::textDim.withAlpha (0.45f)); g.fillRect (base.withLeft (base.getX()).withWidth (base.getWidth() * 0.45f).withTop (base.getBottom() - h (vb)));
            g.setColour (col::pink.withAlpha (0.85f)); g.fillRect (base.withLeft (base.getX() + base.getWidth() * 0.5f).withWidth (base.getWidth() * 0.45f).withTop (base.getBottom() - h (va)));
            g.setFont (face (9.5f)); g.setColour (col::textDim);
            const float lo = bandEdges[i];
            g.drawText (lo >= 1000 ? juce::String (lo / 1000.0f, lo >= 10000 ? 0 : 0) + "k" : juce::String ((int) lo), col_.removeFromBottom (14), juce::Justification::centred);
        }
        // what Sugar learned while trying
        right.removeFromTop (8);
        juce::StringArray lines;
        if (auto* st = evaluation["stages"].getArray())
            for (auto& s : *st)
            {
                lines.add (s["mode"].toString().toUpperCase() + ": " + juce::String ((int) s["rounds"]) + " round" + ((int) s["rounds"] == 1 ? "" : "s") + ", "
                           + juce::String ((double) s["loudnessLufs"], 1) + " LUFS, " + juce::String ((double) s["truePeakDb"], 1) + " dBTP");
            }
        if (auto* n = evaluation["notes"].getArray()) for (auto& x : *n) lines.add (x.toString());
        g.setFont (face (11.5f)); g.setColour (col::textDim);
        juce::AttributedString as;
        for (auto& l : lines) as.append (l + "\n", face (11.5f), l.startsWithIgnoreCase ("Master stops") || l.startsWith ("Kick and bass") ? col::amber : col::textDim);
        as.draw (g, right);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 0);
        r.removeFromTop (104);
        screenArea = r.removeFromTop (124);
        r.removeFromTop (30);
        auto controls = r.removeFromTop (186);
        modeArea = controls.removeFromLeft (150);
        auto m = modeArea;
        for (auto& b : modeButtons) { b.setBounds (m.removeFromTop (31)); m.removeFromTop (6); }
        controls.removeFromLeft (16);
        auto right = controls.removeFromRight (270);
        auto knobs = controls.withTrimmedBottom (40);
        const int kw = knobs.getWidth() / 3;
        for (auto* s : { &warmth, &intensity, &space }) s->setBounds (knobs.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 120), juce::jmin (kw, 120)));
        addSugar.setBounds (right.removeFromTop (106));
        right.removeFromTop (4);
        auto abRow = right.removeFromTop (32).reduced (12, 0);
        const int bw = (abRow.getWidth() - 16) / 3;
        aButton.setBounds (abRow.removeFromLeft (bw)); abRow.removeFromLeft (8);
        bButton.setBounds (abRow.removeFromLeft (bw)); abRow.removeFromLeft (8);
        undoButton.setBounds (abRow);
        right.removeFromTop (6);
        matchButton.setBounds (right.removeFromTop (30).reduced (12, 0));

        r.removeFromTop (8);
        auto opts = r.removeFromTop (30);
        const int ow = (opts.getWidth() - 30) / 4;
        genreBox.setBounds (opts.removeFromLeft (ow)); opts.removeFromLeft (10);
        auto tgt = opts.removeFromLeft (ow); opts.removeFromLeft (10);
        if (customLufs.isVisible()) { customLufs.setBounds (tgt.removeFromRight (96)); tgt.removeFromRight (6); }
        targetBox.setBounds (tgt);
        ceilingBox.setBounds (opts.removeFromLeft (ow)); opts.removeFromLeft (10);
        roundsBox.setBounds (opts);
        r.removeFromTop (10);
        auto dirRow = r.removeFromTop (expanded ? 90 : 36);
        expandButton.setBounds (dirRow.removeFromRight (36).withHeight (36));
        dirRow.removeFromRight (6);
        direction.setBounds (dirRow);
        r.removeFromTop (22);
        reviewArea = r.withTrimmedBottom (18);
        auto inner = reviewArea.reduced (12, 8);
        auto tabs = inner.removeFromTop (30);
        tabProposal.setBounds (tabs.removeFromLeft (150)); tabs.removeFromLeft (6);
        tabParts.setBounds (tabs.removeFromLeft (110)); tabs.removeFromLeft (6);
        tabCompare.setBounds (tabs.removeFromLeft (150));
        inner.removeFromTop (tab == 2 ? 8 : (stale ? 36 : 40));
        auto buttons = inner.removeFromBottom (34);
        tickedArea = inner.removeFromBottom (tab == 0 ? 24 : 6).withTrimmedLeft (6);
        contentArea = inner;
        list.setBounds (inner);
        parts.setBounds (inner);
        // the buttons that belong to the tab on show
        applyButton.setBounds (buttons.removeFromRight (170)); buttons.removeFromRight (8);
        discardButton.setBounds (buttons.removeFromRight (96)); buttons.removeFromRight (8);
        measureButton.setBounds (buttons.removeFromRight (96));
        if (tab == 1) { listenButton.setBounds (buttons.removeFromLeft (100)); buttons.removeFromLeft (8); }
        importButton.setBounds (buttons.removeFromLeft (96)); buttons.removeFromLeft (8);
        exportButton.setBounds (buttons.removeFromLeft (96));
    }

private:
    AppContext& ctx;
    SugarLook look;
    std::unique_ptr<Provider> provider;
    juce::Slider warmth, intensity, space, customLufs;
    std::array<juce::TextButton, 5> modeButtons;
    int modeIndex = 0, tab = 0;
    juce::ComboBox genreBox, targetBox, ceilingBox, roundsBox;
    juce::TextButton aButton { "A" }, bButton { "B" }, undoButton { "UNDO" }, matchButton { "MATCH LOUDNESS" }, applyButton { "APPLY SELECTED" },
                     discardButton { "DISCARD" }, expandButton { "+" }, listenButton { "LISTEN" }, importButton { "IMPORT" }, exportButton { "EXPORT" },
                     measureButton { "MEASURE" }, tabProposal { "PROPOSAL" }, tabParts { "PARTS" }, tabCompare { "BEFORE / AFTER" };
    juce::TextEditor direction;
    SugarButton addSugar;
    juce::ListBox list, parts;
    juce::Rectangle<int> screenArea, modeArea, reviewArea, contentArea, tickedArea;
    bool expanded = false;
    float phase = 0;
    juce::StringArray heard, unheard;
    MixIntent intentNow;
    std::map<int, Priority> priorityOverrides; // the person's say on what each part is in the song

    void readDirectionNow()
    {
        juce::StringArray names; for (auto& t : analysed.tracks) names.add (t.name);
        intentNow = readMixIntent (direction.getText(), names);
        const auto& i = intentNow;
        heard = i.describe(); unheard = i.unknown;
        juce::String tip;
        if (heard.isEmpty()) tip = "Sugar found nothing it can act on in the direction.";
        else tip = "How Sugar reads the direction (keywords and phrases, not full sentences):\n- " + heard.joinIntoString ("\n- ");
        if (! unheard.isEmpty()) tip << "\nNot used: " << unheard.joinIntoString (", ");
        direction.setTooltip (tip);
        parts.repaint();
        repaint();
    }

    std::unique_ptr<SugarJob> job;
    SessionAnalysis analysed;                 // the latest listening (roles, the "before" curve)
    std::map<int, Role> overrides;            // the person's corrections
    Plan pending;
    std::vector<Row> rows;
    Applier applier;
    juce::String status { "Idle" }, summary;
    juce::Colour statusColour { col::textDim };
    juce::var evaluation;                     // "sugar.evaluation/1" (made here, or imported)
    Settings lastSettings;
    juce::String basedOn;                     // fingerprint the pending proposal was made for
    bool stale = false, afterMatchesSelection = true;
    float beforeLufs = -150, afterLufs = -150;            // for the loudness-matched A / B
    float appliedTrimDb = 0; bool trimValid = false;
    int staleTick = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    // live spectrum (mint), the song before (pink) and after (rose-light)
    juce::dsp::FFT fft { 11 };
    std::array<float, 4096> fftData {};
    std::array<float, 96> live {}, measured {}, measuredAfter {};
    bool haveMeasured = false, haveAfter = false;

    // ---- the parts list ----
    struct PartsModel : public juce::ListBoxModel
    {
        SugarPanel& p;
        explicit PartsModel (SugarPanel& o) : p (o) {}
        int getNumRows() override { return (int) p.analysed.tracks.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
        {
            if (row < 0 || row >= getNumRows()) return;
            const auto& t = p.analysed.tracks[(size_t) row];
            const bool user = p.overrides.count (t.id) > 0;
            const bool userPrio = t.prioritySetByUser;
            const int c1 = w * 28 / 100, c2 = w * 20 / 100, c3 = w * 17 / 100;
            g.setFont (face (13.0f, true)); g.setColour (t.mute ? col::textDim : col::text);
            g.drawText (t.name + (t.mute ? "  (muted)" : t.isSubmix ? "  (submix)" : ""), 12, 0, c1 - 12, h, juce::Justification::centredLeft);
            g.setColour (user ? col::mint : col::pink);
            g.drawText (juce::String (roleName (t.role)) + (user ? "  (yours)" : ""), c1, 0, c2, h, juce::Justification::centredLeft);
            const auto said = userPrio ? Priority::Unknown : p.intentNow.priorityFor (t.role, t.name);   // the direction's say, when the person hasn't set one here
            if (! t.isSubmix && t.pre.active >= 0.01f)
            {
                g.setColour (userPrio || said != Priority::Unknown ? col::mint : col::rose);
                g.drawText (juce::String (priorityName (said != Priority::Unknown ? said : t.priority)).toUpperCase() + (said != Priority::Unknown ? "  (direction)" : userPrio ? "  (yours)" : ""),
                            c1 + c2, 0, c3 + 40, h, juce::Justification::centredLeft);
            }
            g.setFont (face (11.0f)); g.setColour (col::textDim);
            juce::StringArray why; for (auto& r : t.roleReasons) if (! r.startsWith ("clip:")) why.add (r);
            auto text = user ? juce::String ("set by you") : juce::String (juce::roundToInt (t.roleConfidence * 100)) + "% sure: " + why.joinIntoString ("; ");
            if (! t.isSubmix && ! t.priorityReasons.isEmpty()) text << juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) << t.priorityReasons.joinIntoString ("; ");
            g.drawText (text, c1 + c2 + c3 + 40, 0, w - (c1 + c2 + c3 + 40) - 8, h, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawHorizontalLine (h - 1, 8, (float) w - 8);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            if (row < 0 || row >= getNumRows()) return;
            const int id = p.analysed.tracks[(size_t) row].id;
            juce::PopupMenu m;
            m.setLookAndFeel (&p.look);
            const Role all[] { Role::LeadVocal, Role::BackingVocal, Role::Kick, Role::Snare, Role::Drums, Role::HiHat, Role::Percussion, Role::Bass,
                               Role::Harmonic, Role::Lead, Role::Fx, Role::Unknown };
            int k = 1;
            for (auto r : all) m.addItem (k++, juce::String (roleName (r)).substring (0, 1).toUpperCase() + juce::String (roleName (r)).substring (1), true, p.analysed.tracks[(size_t) row].role == r);
            m.addSeparator();
            m.addItem (100, "Let Sugar decide", p.overrides.count (id) > 0);
            // Sugar 0.3: what the part is in the song, separate from what it is
            juce::PopupMenu pm;
            pm.setLookAndFeel (&p.look);
            const Priority prios[] { Priority::Foreground, Priority::Supporting, Priority::Foundation, Priority::Atmospheric };
            const auto cur = p.analysed.tracks[(size_t) row].priority;
            int q = 201;
            for (auto pr : prios) { auto n = juce::String (priorityName (pr)); pm.addItem (q++, n.substring (0, 1).toUpperCase() + n.substring (1), true, cur == pr); }
            pm.addSeparator();
            pm.addItem (200, "Let Sugar decide", p.priorityOverrides.count (id) > 0);
            m.addSeparator();
            m.addSubMenu ("In the song: " + juce::String (priorityName (cur)), pm);
            juce::Component::SafePointer<SugarPanel> safe (&p);
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, id, all, prios] (int choice)
            {
                if (safe == nullptr || choice == 0) return;
                if (choice >= 200)
                {
                    if (choice == 200) safe->priorityOverrides.erase (id);
                    else safe->priorityOverrides[id] = prios[choice - 201];
                    safe->rolesChanged();
                    return;
                }
                if (choice == 100) safe->overrides.erase (id);
                else safe->overrides[id] = all[choice - 1];
                safe->rolesChanged();
            });
        }
    };
    PartsModel partsModel { *this };

    void rolesChanged()
    {
        // corrections take effect at once in the list (and in the next proposal); no listening again
        applyRoleOverrides (analysed, overrides);
        applyPriorityOverrides (analysed, priorityOverrides);
        parts.updateContent(); parts.repaint();
        const int n = (int) (overrides.size() + priorityOverrides.size());
        status = n == 0 ? juce::String ("Parts as Sugar heard them") : juce::String (n) + " correction" + (n == 1 ? "" : "s") + "  -  used by every mode";
        statusColour = col::mint;
        refresh();
    }

    juce::String statusTitle() const
    {
        if (job != nullptr) return job->getText().toUpperCase() + "  " + juce::String (juce::roundToInt (job->progress.load() * 100)) + "%";
        if (ctx.engine.isRecording()) return "RECORDING  -  SUGAR WAITS TO APPLY";
        return status.toUpperCase();
    }

    void refresh()
    {
        const bool busy = job != nullptr, rec = ctx.engine.isRecording();
        addSugar.setEnabled (busy || ! rec);
        addSugar.label = busy ? juce::String ("CANCEL") : modeIndex == 4 ? juce::String ("FULL SUGAR") : juce::String ("ADD SUGAR");
        addSugar.setTooltip (busy ? "Stop: your project hasn't been touched" : "Listen, propose, try it in private, measure, refine: then show the proposal");
        const bool any = std::any_of (rows.begin(), rows.end(), [] (const Row& x) { return x.on; });
        applyButton.setEnabled (! busy && ! rec && any && ! stale);
        discardButton.setEnabled (! busy && ! rows.empty());
        measureButton.setEnabled (! busy && any && ! stale);
        listenButton.setEnabled (! busy);
        importButton.setEnabled (! busy);
        exportButton.setEnabled (! busy && (! analysed.tracks.empty() || ! rows.empty() || evaluation.isObject()));
        aButton.setEnabled (applier.hasResult() && ! rec);
        bButton.setEnabled (applier.hasResult() && ! rec);
        aButton.setToggleState (applier.hasResult() && ! applier.isShowingB(), juce::dontSendNotification);
        bButton.setToggleState (applier.hasResult() && applier.isShowingB(), juce::dontSendNotification);
        undoButton.setEnabled (applier.canUndo (ctx.project) && ! rec);
        for (auto* s : { &warmth, &intensity, &space }) s->setEnabled (! busy);
        for (auto* b : { &genreBox, &targetBox, &ceilingBox, &roundsBox }) b->setEnabled (! busy);
        for (auto& b : modeButtons) b.setEnabled (! busy);
        direction.setEnabled (! busy);
        tabProposal.setToggleState (tab == 0, juce::dontSendNotification);
        tabParts.setToggleState (tab == 1, juce::dontSendNotification);
        tabCompare.setToggleState (tab == 2, juce::dontSendNotification);
        tabProposal.setButtonText (rows.empty() ? "PROPOSAL" : "PROPOSAL  " + juce::String ((int) rows.size()));
        list.setVisible (tab == 0);
        parts.setVisible (tab == 1);
        listenButton.setVisible (tab == 1);
        for (auto* b : { &applyButton, &discardButton, &measureButton }) b->setVisible (tab == 0);
        importButton.setVisible (tab != 1);
        exportButton.setVisible (tab != 1);
        repaint();
    }

    Settings currentSettings() const
    {
        Settings s;
        const Mode modes[] { Mode::Balance, Mode::Clean, Mode::Mix, Mode::Master, Mode::Full };
        s.mode = modes[modeIndex];
        s.warmth = (float) warmth.getValue(); s.intensity = (float) intensity.getValue(); s.space = (float) space.getValue();
        s.direction = direction.getText();
        s.genre = genreBox.getSelectedId() <= 1 ? juce::String ("automatic") : genres()[(size_t) genreBox.getSelectedId() - 2].id;
        const int t = targetBox.getSelectedId();
        if (t <= 1) s.masterTarget = "genre";
        else if (t == targetBox.getNumItems()) { s.masterTarget = "custom"; s.customLufs = (float) customLufs.getValue(); }
        else s.masterTarget = loudnessPresets()[(size_t) t - 2].id;
        const float ceilings[] { -1.0f, -2.0f, -0.5f, -0.3f };
        s.ceilingDbtp = ceilings[juce::jlimit (0, 3, ceilingBox.getSelectedId() - 1)];
        s.iterations = juce::jlimit (1, 5, roundsBox.getSelectedId());
        for (auto& [id, pr] : priorityOverrides) s.priorities[id] = priorityId (pr);
        return s;
    }

    void startJob (SugarJob::Kind kind)
    {
        if (job != nullptr) return;
        if (ctx.project.getEndBeat() <= 0) { status = "Nothing to listen to yet"; statusColour = col::amber; refresh(); return; }
        Plan toMeasure;
        if (kind == SugarJob::Measure) { toMeasure = chosenPlan(); if (toMeasure.empty()) return; }
        if (kind == SugarJob::Run)
        {
            rows.clear(); pending = {}; summary.clear(); list.updateContent(); stale = false;
            if (applier.hasResult() && ! applier.isShowingB()) applier.showB (true, ctx.project);
            applier.forget();
        }
        lastSettings = currentSettings();
        // the roles the person corrected (and, for measuring, the ones the proposal was made with)
        std::map<int, Role> roles = overrides;
        if (kind == SugarJob::Measure) roles = rolesOf (analysed);
        job = std::make_unique<SugarJob> (ctx.project, ctx.engine.getSampleRate(), *provider, kind, lastSettings, roles, toMeasure);
        juce::Component::SafePointer<SugarPanel> safe (this);
        job->onDone = [safe] { if (safe != nullptr) safe->finished(); };
        statusColour = col::amber;
        job->startThread (juce::Thread::Priority::normal);
        refresh();
    }

    void cancel()
    {
        if (job != nullptr) job->signalThreadShouldExit();
    }

    void curveFrom (const Measure& m, std::array<float, 96>& out)
    {
        float cx[numBands], cy[numBands];
        for (int b = 0; b < numBands; ++b)
        {
            cx[b] = std::log2 (std::sqrt (bandEdges[b] * bandEdges[b + 1]));
            cy[b] = m.bands[b] - 10.0f * std::log10 (std::log2 (bandEdges[b + 1] / bandEdges[b])) + (m.loudness > -100.0f ? m.loudness : 0.0f);
        }
        for (size_t i = 0; i < out.size(); ++i)
        {
            const float frac = (float) i / (float) (out.size() - 1);
            const float x = std::log2 (20.0f * std::pow (1000.0f, frac));
            int b = 0; while (b < numBands - 2 && x > cx[b + 1]) ++b;
            const float t = juce::jlimit (0.0f, 1.0f, (x - cx[b]) / (cx[b + 1] - cx[b]));
            const float s = t * t * (3.0f - 2.0f * t);
            out[i] = cy[b] + (cy[b + 1] - cy[b]) * s;
        }
    }

    void finished()
    {
        if (job == nullptr) return;
        auto done = std::move (job);
        done->stopThread (2000);
        auto& res = done->result;
        if (! done->ok)
        {
            status = res.cancelled ? "Stopped  -  your project wasn't touched" : "Error";
            statusColour = res.cancelled ? col::textDim : col::red;
            if (! res.cancelled) summary = res.error;
        }
        else if (done->kind == SugarJob::Listen)
        {
            analysed = res.before;
            for (auto it = overrides.begin(); it != overrides.end();) it = analysed.find (it->first) == nullptr ? overrides.erase (it) : std::next (it);
            for (auto it = priorityOverrides.begin(); it != priorityOverrides.end();) it = analysed.find (it->first) == nullptr ? priorityOverrides.erase (it) : std::next (it);
            applyPriorityOverrides (analysed, priorityOverrides);
            readDirectionNow();
            parts.updateContent();
            curveFrom (analysed.master, measured); haveMeasured = true; haveAfter = false;
            tab = 1;
            status = "Listened  -  " + juce::String ((int) analysed.tracks.size()) + " parts"; statusColour = col::mint;
        }
        else if (done->kind == SugarJob::Measure)
        {
            if (evaluation.isObject())
            {
                EvalResult r; r.before = analysed; r.after = res.after; r.plan = chosenPlan();
                evaluation = r.toEvaluationVar (lastSettings);
            }
            afterLufs = res.after.master.loudness; afterMatchesSelection = true;
            curveFrom (res.after.master, measuredAfter); haveAfter = true;
            status = "Measured: " + juce::String (res.after.master.loudness, 1) + " LUFS, " + juce::String (res.after.master.truePeakDb, 1) + " dBTP"; statusColour = col::mint;
            tab = 2;
        }
        else
        {
            analysed = res.before;
            applyPriorityOverrides (analysed, priorityOverrides);
            parts.updateContent();
            basedOn = res.before.fingerprint;
            // the project may have changed while Sugar worked: check the proposal against it as it is now
            auto v = validate (res.plan, ctx.project, ctx.engine, lastSettings);
            pending = v.accepted;
            stale = ! v.rejected.isEmpty() && v.rejected[0].contains ("different version");
            buildRows();
            evaluation = res.toEvaluationVar (lastSettings);
            beforeLufs = res.before.master.loudness; afterLufs = res.after.master.loudness; afterMatchesSelection = true;
            summary = pending.summary;
            juce::StringArray notAllowed = res.rejected; notAllowed.addArray (v.rejected);
            if (! notAllowed.isEmpty()) summary << "  (" << notAllowed.size() << " suggestion" << (notAllowed.size() == 1 ? " was" : "s were") << " not allowed: " << notAllowed[0] << ")";
            const float d = res.after.master.loudness - res.before.master.loudness;
            status = stale ? juce::String ("The project changed meanwhile") : rows.empty() ? juce::String ("Nothing to change")
                                                                              : "Ready  -  " + juce::String ((int) rows.size()) + " changes, " + (d >= 0 ? "+" : "") + juce::String (d, 1) + " LU";
            statusColour = stale ? col::amber : col::mint;
            curveFrom (res.before.master, measured); haveMeasured = true;
            curveFrom (res.after.master, measuredAfter); haveAfter = true;
            tab = 0;
        }
        list.updateContent();
        refresh();
        resized();
    }

    void buildRows()
    {
        rows.clear();
        auto db = [] (float a, float b) { const float d = 20.0f * std::log10 (juce::jmax (1.0e-5f, b) / juce::jmax (1.0e-5f, a)); return (d >= 0 ? "+" : "") + juce::String (d, 1) + " dB"; };
        auto panText = [] (float p) { const int v = juce::roundToInt (std::abs (p) * 100); return v == 0 ? juce::String ("C") : juce::String (v) + (p < 0 ? "L" : "R"); };
        auto roleOf = [this] (int id) { if (auto* t = analysed.find (id)) return juce::String (roleName (t->role)); return juce::String(); };
        for (size_t i = 0; i < pending.tracks.size(); ++i)
        {
            const auto& c = pending.tracks[i];
            juce::String change;
            if (c.volume) change << db (c.fromVolume, *c.volume);
            if (c.pan) change << (change.isEmpty() ? "" : "   ") << "pan " << panText (c.fromPan) << " > " << panText (*c.pan);
            rows.push_back ({ Row::Track, (int) i, true, c.trackName + "  (" + roleOf (c.trackId) + ")", change, c.why });
        }
        for (size_t i = 0; i < pending.inserts.size(); ++i)
        {
            const auto& f = pending.inserts[i];
            juce::String name = f.type.fromFirstOccurrenceOf ("builtin:", false, false);
            for (auto& fx : getBuiltinFxList()) if (fx.id == name) name = fx.name;
            rows.push_back ({ Row::Insert, (int) i, true, f.trackName, "+ " + name, f.why });
        }
        for (size_t i = 0; i < pending.params.size(); ++i)
            rows.push_back ({ Row::Param, (int) i, true, pending.params[i].trackName + "  /  " + pending.params[i].fxName,
                              pending.params[i].param + " " + juce::String (pending.params[i].fromValue, 2) + " > " + juce::String (pending.params[i].value, 2), pending.params[i].why });
        if (pending.master.volume)
            rows.push_back ({ Row::Master, 0, true, "Master", db (pending.master.fromVolume, *pending.master.volume), pending.master.why });
    }

    Plan chosenPlan() const
    {
        Plan chosen;
        chosen.provider = pending.provider; chosen.summary = pending.summary; chosen.mode = pending.mode; chosen.basedOn = pending.basedOn; chosen.notes = pending.notes;
        for (auto& r : rows)
        {
            if (! r.on) continue;
            if (r.kind == Row::Track) chosen.tracks.push_back (pending.tracks[(size_t) r.index]);
            if (r.kind == Row::Insert) chosen.inserts.push_back (pending.inserts[(size_t) r.index]);
            if (r.kind == Row::Param) chosen.params.push_back (pending.params[(size_t) r.index]);
            if (r.kind == Row::Master) chosen.master = pending.master;
        }
        return chosen;
    }

    void applySelected()
    {
        if (ctx.engine.isRecording()) { status = "Recording: Sugar waits"; statusColour = col::amber; refresh(); return; }
        // the project may have changed while the person read the list: check again (the fingerprint refuses a changed project)
        auto v = validate (chosenPlan(), ctx.project, ctx.engine, lastSettings);
        juce::String err;
        if (! v.rejected.isEmpty() && v.rejected[0].contains ("different version")) { stale = true; status = "The project changed: listen again"; statusColour = col::amber; resized(); refresh(); return; }
        if (v.accepted.empty() || ! applier.apply (v.accepted, ctx.project, ctx.engine, err))
        {
            status = err.isNotEmpty() ? err : juce::String ("Nothing left to apply"); statusColour = col::amber;
        }
        else
        {
            trimValid = afterMatchesSelection && beforeLufs > -100.0f && afterLufs > -100.0f;
            appliedTrimDb = trimValid ? juce::jlimit (-24.0f, 24.0f, beforeLufs - afterLufs) : 0.0f;
            status = "Applied  -  B"; statusColour = col::pink;
            if (ctx.notify) ctx.notify ("Sugar applied " + juce::String (v.accepted.count()) + " change" + (v.accepted.count() == 1 ? "" : "s") + " as one step. A / B in the Sugar window compares; Undo takes it back.");
            rows.clear(); pending = {};
            list.updateContent();
        }
        refresh();
    }

    // ---- JSON in and out (the person picks where) ----
    void exportMenu()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&look);
        m.addItem (1, "Session analysis (sugar.analysis/2)", ! analysed.tracks.empty());
        m.addItem (2, "Proposal (sugar.instructions/1)", ! rows.empty());
        m.addItem (3, "Before / after evaluation (sugar.evaluation/1)", evaluation.isObject());
        juce::Component::SafePointer<SugarPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton), [safe] (int choice)
        {
            if (safe == nullptr || choice == 0) return;
            juce::String json, name = safe->ctx.project.file.getFileNameWithoutExtension();
            if (name.isEmpty()) name = "song";
            if (choice == 1) { json = safe->analysed.toJson(); name << " - sugar analysis.json"; }
            if (choice == 2) { json = safe->chosenPlan().toJson(); name << " - sugar instructions.json"; }
            if (choice == 3) { json = juce::JSON::toString (safe->evaluation, false); name << " - sugar evaluation.json"; }
            safe->chooser = std::make_unique<juce::FileChooser> ("Save Sugar JSON", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name), "*.json");
            safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                        [safe, json] (const juce::FileChooser& fc)
                                        {
                                            if (safe == nullptr || fc.getResult() == juce::File()) return;
                                            const bool ok = fc.getResult().replaceWithText (json);
                                            safe->status = ok ? "Saved " + fc.getResult().getFileName() : juce::String ("Couldn't save the file");
                                            safe->statusColour = ok ? col::mint : col::red;
                                            safe->refresh();
                                        });
        });
    }

    void importJson()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open Sugar JSON", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.json");
        juce::Component::SafePointer<SugarPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().existsAsFile()) safe->importFile (fc.getResult());
        });
    }

    void importFile (const juce::File& f)
    {
        if (f.getSize() > 8 * 1024 * 1024) { status = "That file is too big to be Sugar JSON"; statusColour = col::red; refresh(); return; }
        juce::var v;
        const auto text = f.loadFileAsString();
        if (juce::JSON::parse (text, v).failed() || ! v.isObject()) { status = "Not a JSON file Sugar can read"; statusColour = col::red; refresh(); return; }
        const auto schema = v["schema"].toString();
        const auto fp = fingerprint (ctx.project);
        if (schema == "sugar.evaluation/1")
        {
            evaluation = v;
            status = v["basedOn"].toString() == fp ? juce::String ("Evaluation loaded") : juce::String ("Evaluation loaded (made for another version of the project)");
            statusColour = col::mint; tab = 2;
        }
        else if (schema.startsWith ("sugar.analysis/"))
        {
            // an analysis (from this project, maybe edited by another tool): Sugar's engine proposes from it
            if (v["fingerprint"].toString().isNotEmpty() && v["fingerprint"].toString() != fp) { status = "That analysis is of another version of the project"; statusColour = col::amber; refresh(); return; }
            juce::String err;
            auto s = currentSettings();
            if (s.mode == Mode::Full) s.mode = Mode::Balance;
            const auto json = provider->propose (text, juce::JSON::toString (s.toVar()), err);
            juce::StringArray problems;
            if (json.isEmpty()) { status = err; statusColour = col::red; refresh(); return; }
            usePlan (Plan::fromJson (json, problems), problems, "from the imported analysis");
        }
        else if (schema == "sugar.instructions/1")
        {
            juce::StringArray problems;
            usePlan (Plan::fromVar (v, problems), problems, "imported");
        }
        else { status = "Unknown schema \"" + schema.substring (0, 40) + "\""; statusColour = col::red; }
        list.updateContent();
        refresh();
        resized();
    }

    void usePlan (const Plan& plan, const juce::StringArray& problems, const juce::String& where)
    {
        lastSettings = currentSettings();
        auto v = validate (plan, ctx.project, ctx.engine, lastSettings);
        if (! v.rejected.isEmpty() && v.rejected[0].contains ("different version")) { status = "Made for another version of the project: not used"; statusColour = col::amber; return; }
        if (applier.hasResult() && ! applier.isShowingB()) applier.showB (true, ctx.project);
        applier.forget();
        pending = v.accepted;
        basedOn = pending.basedOn.isNotEmpty() ? pending.basedOn : fingerprint (ctx.project);
        buildRows();
        summary = (pending.summary.isNotEmpty() ? pending.summary : juce::String ("Instructions")) + "  (" + where + "; " + juce::String (pending.count()) + " accepted, "
                  + juce::String (v.rejected.size() + problems.size()) + " not allowed)";
        afterMatchesSelection = false;
        beforeLufs = afterLufs = -150;
        stale = false;
        status = rows.empty() ? juce::String ("Nothing usable in it") : "Loaded  -  press MEASURE to try it";
        statusColour = rows.empty() ? col::amber : col::mint;
        tab = 0;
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
        afterMatchesSelection = false;   // the measured "after" was for another selection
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
        // loudness-matched monitoring: only while B is on, untouched since, and the numbers are for what was applied
        {
            const bool match = matchButton.getToggleState() && trimValid && applier.hasResult() && applier.isShowingB() && applier.canUndo (ctx.project) && ! ctx.engine.isRecording();
            ctx.engine.monitorTrimDb = match ? appliedTrimDb : 0.0f;
        }
        // a proposal for a project that has changed since can't be applied
        if (! rows.empty() && ! stale && job == nullptr && ++staleTick >= 30)
        {
            staleTick = 0;
            if (basedOn.isNotEmpty() && fingerprint (ctx.project) != basedOn) { stale = true; status = "The project changed meanwhile"; statusColour = col::amber; resized(); refresh(); }
        }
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
        repaint (getLocalBounds().removeFromTop (100));
    }

    void paintScreen (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 2), 12.0f);
        g.setColour (col::screen); g.fillRoundedRectangle (r, 12.0f);
        g.setColour (col::rose.withAlpha (0.3f)); g.drawRoundedRectangle (r, 12.0f, 1.2f);
        auto in = r.reduced (14, 12);
        g.setFont (face (9.5f));
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = in.getX() + in.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawVerticalLine ((int) x, in.getY(), in.getBottom());
            g.setColour (col::textDim.withAlpha (0.6f));
            g.drawText (hz >= 1000 ? juce::String ((int) (hz / 1000)) + "k" : juce::String ((int) hz), juce::Rectangle<float> (x - 20, in.getBottom() - 12, 40, 12), juce::Justification::centred);
        }
        for (int i = 1; i < 4; ++i) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawHorizontalLine ((int) (in.getY() + in.getHeight() * i / 4.0f), in.getX(), in.getRight()); }
        auto curve = [&] (const std::array<float, 96>& v, float floorDb, float topDb, bool fill, juce::Colour c, float width)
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
            g.setColour (c.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (width * 3.0f, juce::PathStrokeType::curved));
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved));
        };
        if (haveMeasured)
        {
            // before and after on one scale (the louder of the two at the top), so level changes show too
            float mx = -200; for (auto v : measured) mx = juce::jmax (mx, v);
            if (haveAfter) for (auto v : measuredAfter) mx = juce::jmax (mx, v);
            std::array<float, 96> a {}, b {};
            for (size_t i = 0; i < measured.size(); ++i) { a[i] = measured[i] - mx; b[i] = measuredAfter[i] - mx; }
            curve (a, -40.0f, 3.0f, false, col::pink, 1.6f);
            if (haveAfter) curve (b, -40.0f, 3.0f, false, col::amber, 1.6f);
        }
        curve (live, -84.0f, -12.0f, true, col::mint, 1.6f);
        g.setFont (face (10.5f, true));
        auto tag = [&] (const juce::String& text, float x, juce::Colour c)
        {
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 12;
            auto box = juce::Rectangle<float> (in.getX() + x, in.getY() - 2, w, 16);
            g.setColour (col::screen.withAlpha (0.85f)); g.fillRoundedRectangle (box, 4.0f);
            g.setColour (c); g.drawText (text, box, juce::Justification::centred);
            return x + w + 6;
        };
        float tx = tag ("NOW PLAYING", 0, col::mint);
        if (haveMeasured) tx = tag ("BEFORE", tx, col::pink);
        if (haveAfter) tag ("WITH SUGAR", tx, col::amber);
        if (ctx.engine.monitorTrimDb.load() != 0.0f)
        {
            g.setColour (col::roseLight);
            g.drawText ("B MATCHED " + juce::String (ctx.engine.monitorTrimDb.load(), 1) + " dB", in.withHeight (14), juce::Justification::topRight);
        }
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
