#pragma once
#include "Scenes.h"
#include "Theme.h"

namespace rs
{
// A gallery of themes: each card is a little RENASOUND painted in that theme's colours.
// Clicking a card switches the whole app to it at once.
class ThemePicker : public juce::Component
{
public:
    ThemePicker (std::function<void (int)> onPick, std::function<void (int)> onStyle)
        : pick (std::move (onPick)), pickStyle (std::move (onStyle))
    {
        for (auto* b : { &looksTab, &coloursTab, &styleTab })
        {
            addChildComponent (*b);   // one gallery for now: the six looks
            b->setClickingTogglesState (true);
            b->setRadioGroupId (77);
        }
        looksTab.setToggleState (true, juce::dontSendNotification);
        looksTab.onClick = [this] { page = Page::Looks; repaint(); };
        coloursTab.onClick = [this] { page = Page::Colours; repaint(); };
        styleTab.onClick = [this] { page = Page::Styles; previews.clear(); repaint(); };
        setSize (cols * (cardW + gap) + gap, ((int) theme::looks().size() + cols - 1) / cols * (cardH + gap) + gap + 50);
    }

    void resized() override
    {
        looksTab.setBounds (gap, 8, 80, 26);
        coloursTab.setBounds (gap + 86, 8, 86, 26);
        styleTab.setBounds (gap + 178, 8, 80, 26);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.5f));
        g.drawText (page == Page::Styles ? "How everything is drawn: buttons, knobs, faders, clips."
                  : page == Page::Looks ? "Pick a look. The whole app changes at once."
                                        : "Colours for everything. Device faceplates keep their hardware look.",
                    gap, 8, getWidth() - 2 * gap, 26, juce::Justification::centredLeft);
        if (page == Page::Looks)
        {
            for (int i = 0; i < (int) theme::looks().size(); ++i)
            {
                const auto& lk = theme::looks()[(size_t) i];
                const auto& pal = theme::palettes()[(size_t) theme::indexOf (lk.palette)];
                const bool cur = theme::currentIndex() == theme::indexOf (lk.palette) && juce::String (theme::currentStyle().id) == juce::String (lk.style);
                paintLookCard (g, lk, pal, card (i), cur, i == hover);
            }
            return;
        }
        if (page == Page::Styles)
        {
            for (int i = 0; i < (int) theme::styles().size(); ++i)
                paintStyleCard (g, i, card (i), theme::styles()[(size_t) i].s == theme::style, i == hover);
            return;
        }
        const auto& all = theme::palettes();
        for (int i = 0; i < (int) all.size(); ++i)
            paintCard (g, all[(size_t) i], card (i), i == theme::currentIndex(), i == hover);
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = indexAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.getPosition());
        if (i < 0) return;
        if (page == Page::Looks)
        {
            const auto& lk = theme::looks()[(size_t) i];
            if (pick) pick (theme::indexOf (lk.palette));
            if (pickStyle) pickStyle (theme::styleIndexOf (lk.style));
            previews.clear(); repaint();
            return;
        }
        if (page == Page::Styles)
        {
            if (i < (int) theme::styles().size() && pickStyle) { pickStyle (i); previews.clear(); repaint(); }
            return;
        }
        if (i != theme::currentIndex() && pick) { pick (i); previews.clear(); repaint(); }
    }

private:
    static constexpr int cols = 3, cardW = 250, cardH = 176, gap = 14;

    juce::Rectangle<int> card (int i) const { return { gap + (i % cols) * (cardW + gap), 44 + gap / 2 + (i / cols) * (cardH + gap), cardW, cardH }; }
    int indexAt (juce::Point<int> p) const
    {
        const int n = page == Page::Styles ? (int) theme::styles().size() : page == Page::Looks ? (int) theme::looks().size() : (int) theme::palettes().size();
        for (int i = 0; i < n; ++i) if (card (i).contains (p)) return i;
        return -1;
    }

    // a few real controls, drawn in a style (to picture it on its card)
    struct Sample : juce::Component
    {
        Sample()
        {
            for (auto* b : { &play, &mute, &solo }) { addAndMakeVisible (*b); b->setClickingTogglesState (true); }
            play.setToggleState (true, juce::dontSendNotification);
            for (auto* k : { &knob1, &knob2 })
            {
                addAndMakeVisible (*k);
                k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                k->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            }
            knob1.setRange (0, 1); knob1.setValue (0.7);
            knob2.setRange (-1, 1); knob2.setValue (-0.4);
            addAndMakeVisible (fader); fader.setSliderStyle (juce::Slider::LinearVertical); fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.setRange (0, 1); fader.setValue (0.65);
            addAndMakeVisible (hfader); hfader.setSliderStyle (juce::Slider::LinearHorizontal); hfader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            hfader.setRange (0, 1); hfader.setValue (0.45);
            setSize (cardW - 16, cardH - 52);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4);
            auto right = r.removeFromRight (34);
            fader.setBounds (right);
            auto row = r.removeFromTop (24);
            play.setBounds (row.removeFromLeft (52)); row.removeFromLeft (6);
            mute.setBounds (row.removeFromLeft (26)); row.removeFromLeft (4);
            solo.setBounds (row.removeFromLeft (26));
            r.removeFromTop (6);
            auto knobs = r.removeFromTop (44);
            knob1.setBounds (knobs.removeFromLeft (44)); knobs.removeFromLeft (8);
            knob2.setBounds (knobs.removeFromLeft (44));
            clipArea = knobs.reduced (6, 4).toFloat();
            r.removeFromTop (6);
            hfader.setBounds (r.removeFromTop (18));
        }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::panel);
            // a little clip
            auto c = clipArea;
            const float rad = theme::radius();
            if (theme::style == theme::Style::Sticker) { g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (c.translated (3, 3), rad); }
            g.setColour (theme::accent2.withMultipliedBrightness (0.6f).withAlpha (theme::style == theme::Style::Glass || theme::style == theme::Style::Hairline ? 0.45f : 0.9f));
            g.fillRoundedRectangle (c, rad);
            g.setColour (theme::accent2.withAlpha (theme::style == theme::Style::Hairline ? 0.6f : 0.95f));
            g.fillRoundedRectangle (c.withHeight (9.0f), juce::jmin (rad, 4.0f));
            g.setColour (theme::accent2.brighter (0.3f));
            for (float x = c.getX() + 3; x < c.getRight() - 3; x += 2.5f)
            {
                const float h = (c.getHeight() - 14.0f) * (0.25f + 0.75f * std::abs (std::sin (x * 0.4f)));
                g.fillRect (x, c.getCentreY() + 4.0f - h / 2, 1.2f, h);
            }
            auto edge = theme::style == theme::Style::Sticker || theme::style == theme::Style::Flat ? juce::Colours::black : juce::Colours::black.withAlpha (0.4f);
            if (theme::style == theme::Style::Glass) edge = theme::accent2.brighter (0.4f);
            g.setColour (edge);
            g.drawRoundedRectangle (c.reduced (0.5f), rad, theme::style == theme::Style::Sticker || theme::style == theme::Style::Flat ? 2.0f : 1.0f);
        }
        juce::TextButton play { "Play" }, mute { "M" }, solo { "S" };
        juce::Slider knob1, knob2, fader, hfader;
        juce::Rectangle<float> clipArea;
    };

    juce::Image previewFor (int i)
    {
        if (previews.size() != theme::styles().size()) previews.assign (theme::styles().size(), {});
        auto& img = previews[(size_t) i];
        if (! img.isValid())
        {
            const auto saved = theme::style;
            theme::style = theme::styles()[(size_t) i].s;
            Sample sample;
            sample.setLookAndFeel (&getLookAndFeel());
            sample.resized();
            img = sample.createComponentSnapshot (sample.getLocalBounds(), true, 2.0f);
            sample.setLookAndFeel (nullptr);
            theme::style = saved;
        }
        return img;
    }

    // a look: the colour card, with its style named on a tag
    void paintLookCard (juce::Graphics& g, const theme::Look& lk, const theme::Palette& pal, juce::Rectangle<int> r, bool current, bool over)
    {
        theme::Palette shown = pal;
        shown.name = lk.name;
        shown.mood = lk.mood;
        paintCard (g, shown, r, current, over);
        const auto& st = theme::styles()[(size_t) theme::styleIndexOf (lk.style)];
        auto tag = juce::Rectangle<float> ((float) r.getRight() - 96.0f, (float) r.getBottom() - 40.0f, 86.0f, 16.0f);
        g.setColour (juce::Colour (pal.accent));
        g.fillRoundedRectangle (tag, 8.0f);
        g.setColour (juce::Colour (pal.light ? pal.panel : pal.bg).withAlpha (1.0f));
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (juce::String (st.name).toUpperCase(), tag, juce::Justification::centred);
    }

    void paintStyleCard (juce::Graphics& g, int i, juce::Rectangle<int> r, bool current, bool over)
    {
        const auto& info = theme::styles()[(size_t) i];
        const auto rf = r.toFloat();
        g.setColour (theme::panel);
        g.fillRoundedRectangle (rf, 8.0f);
        auto img = previewFor (i);
        auto area = r.reduced (8).withTrimmedBottom (44);
        g.drawImage (img, area.toFloat(), juce::RectanglePlacement::centred);
        auto label = r.removeFromBottom (44).reduced (10, 4);
        g.setColour (theme::text);
        g.setFont (theme::font (14.5f, true));
        g.drawText (info.name, label.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.5f));
        g.drawText (info.mood, label, juce::Justification::centredLeft, true);
        g.setColour (current ? theme::accent : over ? theme::text.withAlpha (0.5f) : theme::gridBar);
        g.drawRoundedRectangle (rf.reduced (1.0f), 8.0f, current ? 3.0f : 1.0f);
    }

    static void paintCard (juce::Graphics& g, const theme::Palette& p, juce::Rectangle<int> r, bool current, bool over)
    {
        auto c = [] (juce::uint32 v) { return juce::Colour (v); };
        const auto rf = r.toFloat();
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (rf, 8.0f);
        g.reduceClipRegion (clip);

        // window (a scene theme shows its landscape behind)
        if (p.scene != nullptr) g.drawImage (scenes::thumbnail (p.scene, r.getWidth(), r.getHeight()), rf);
        g.setColour (c (p.bg));
        g.fillRect (r);
        auto mock = r.reduced (8).withTrimmedBottom (44);
        // top bar: logo, transport, time
        auto top = mock.removeFromTop (16);
        g.setColour (c (p.text));
        g.fillRoundedRectangle (top.removeFromLeft (30).reduced (0, 4).toFloat(), 2.0f);
        top.removeFromLeft (8);
        for (int k = 0; k < 3; ++k) { g.setColour (k == 2 ? c (p.record) : c (p.textDim)); g.fillEllipse (top.removeFromLeft (10).reduced (1, 3).toFloat()); }
        top.removeFromLeft (6);
        g.setColour (c (p.panelHi));
        auto time = top.removeFromLeft (40).reduced (0, 2);
        g.fillRoundedRectangle (time.toFloat(), 2.0f);
        g.setColour (c (p.accent));
        g.fillRect (time.reduced (5, 4));
        mock.removeFromTop (4);
        // headers + lanes
        auto headers = mock.removeFromLeft (52);
        const int rows = 4, rh = mock.getHeight() / rows;
        const juce::uint32 clipCols[] { p.accent, p.accent2, p.record, p.accent };
        for (int k = 0; k < rows; ++k)
        {
            auto hr = headers.removeFromTop (rh).reduced (0, 1);
            g.setColour (c (k == 1 ? p.panelHi : p.panel));
            g.fillRect (hr);
            g.setColour (c (clipCols[k]));
            g.fillRect (hr.removeFromLeft (3));
            g.setColour (c (p.text).withAlpha (0.8f));
            g.fillRect (hr.reduced (6, 0).removeFromTop (rh / 2).withTrimmedTop (5).withWidth (22).withHeight (3));
            g.setColour (c (p.accent).withAlpha (0.7f));
            g.fillRect (hr.reduced (6, 0).withTrimmedTop (rh - 9).withHeight (2));

            auto lr = mock.withY (mock.getY() + k * rh).withHeight (rh);
            g.setColour (c (k % 2 ? p.laneAlt : p.lane));
            g.fillRect (lr);
            // a clip or two
            const int x0 = lr.getX() + 8 + k * 14, w = 60 + (k % 2) * 30;
            auto clipR = juce::Rectangle<int> (x0, lr.getY() + 2, w, rh - 4);
            g.setColour (c (clipCols[k]).withAlpha (p.light ? 0.85f : 0.75f));
            g.fillRoundedRectangle (clipR.toFloat(), 2.0f);
            g.setColour (c (clipCols[k]).darker (p.light ? 0.3f : 0.6f));
            for (int x = clipR.getX() + 3; x < clipR.getRight() - 3; x += 3)
            {
                const float hgt = (float) (rh - 10) * (0.3f + 0.7f * std::abs (std::sin ((float) x * 0.37f + (float) k)));
                g.fillRect ((float) x, (float) clipR.getCentreY() - hgt / 2, 1.5f, hgt);
            }
        }
        // bar lines and playhead
        g.setColour (c (p.gridBar).withAlpha (0.6f));
        for (int x = mock.getX() + 40; x < mock.getRight(); x += 40) g.drawVerticalLine (x, (float) mock.getY(), (float) mock.getBottom());
        g.setColour (c (p.playhead));
        g.drawVerticalLine (mock.getX() + 118, (float) mock.getY() - 2, (float) mock.getBottom());

        // name and mood
        auto label = r.removeFromBottom (44).reduced (10, 4);
        g.setColour (c (p.panel));
        g.fillRect (label.expanded (10, 4));
        g.setColour (c (p.text));
        g.setFont (p.mono ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::bold))
                          : juce::Font (juce::FontOptions (14.5f, juce::Font::bold)));
        g.drawText (p.name, label.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (c (p.textDim));
        g.setFont (juce::Font (juce::FontOptions (11.5f)));
        g.drawText (p.mood, label, juce::Justification::centredLeft, true);

        // outline: the current theme, or the one under the mouse
        g.setColour (current ? c (p.accent) : over ? c (p.text).withAlpha (0.5f) : c (p.gridBar));
        g.drawRoundedRectangle (rf.reduced (1.0f), 8.0f, current ? 3.0f : 1.0f);
        if (current)
        {
            auto badge = juce::Rectangle<float> (rf.getRight() - 30, rf.getY() + 8, 22, 22);
            g.setColour (c (p.accent));
            g.fillEllipse (badge);
            juce::Path tick; tick.startNewSubPath (badge.getX() + 6, badge.getCentreY()); tick.lineTo (badge.getX() + 10, badge.getCentreY() + 4); tick.lineTo (badge.getRight() - 5, badge.getY() + 7);
            g.setColour (c (p.bg).withAlpha (1.0f));
            g.strokePath (tick, juce::PathStrokeType (2.2f));
        }
    }

    std::function<void (int)> pick, pickStyle;
    int hover = -1;
    enum class Page { Looks, Colours, Styles } page = Page::Looks;
    std::vector<juce::Image> previews;
    juce::TextButton looksTab { "Looks" }, coloursTab { "Colours" }, styleTab { "Style" };
};
} // namespace rs
