#pragma once
#include "AppContext.h"
#include "Theme.h"

namespace rs::trackcolours
{
// The swatches offered for a track: 24 colours that read well on the dark timeline, in rainbow order, two shades each.
inline const juce::Array<juce::Colour>& palette()
{
    static const juce::Array<juce::Colour> p {
        juce::Colour (0xffe8504f), juce::Colour (0xffef6a3a), juce::Colour (0xfff0943a), juce::Colour (0xffe9b949),
        juce::Colour (0xffd8d45a), juce::Colour (0xffa6cf4e), juce::Colour (0xff5fbf62), juce::Colour (0xff3fbf9a),
        juce::Colour (0xff3cb7c4), juce::Colour (0xff4a9fe0), juce::Colour (0xff5b7cf0), juce::Colour (0xff7d6af0),
        juce::Colour (0xff9e63e6), juce::Colour (0xffc25fd6), juce::Colour (0xffe05aa9), juce::Colour (0xffe8577a),
        juce::Colour (0xffa8564f), juce::Colour (0xffb08460), juce::Colour (0xff8f9a5c), juce::Colour (0xff5f8f7a),
        juce::Colour (0xff5d7f9e), juce::Colour (0xff7a6f9e), juce::Colour (0xff9a8f86), juce::Colour (0xffc9c3b8),
    };
    return p;
}

// A grid of swatches; click one to colour the track. "More colours" opens a full picker.
class Picker : public juce::Component
{
public:
    Picker (AppContext& c, int id) : ctx (c), trackId (id)
    {
        addAndMakeVisible (more);
        more.onClick = [this] { showFull(); };
        setSize (cols * cell + 2 * pad, rows() * cell + 2 * pad + 34);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        auto t = ctx.project.findTrack (trackId);
        const auto& p = palette();
        for (int i = 0; i < p.size(); ++i)
        {
            auto r = swatch (i).toFloat().reduced (3.0f);
            g.setColour (p[i]);
            g.fillRoundedRectangle (r, 4.0f);
            const bool current = t != nullptr && t->colour.getARGB() == p[i].getARGB();
            if (current || i == hover)
            {
                g.setColour (current ? juce::Colours::white : juce::Colours::white.withAlpha (0.5f));
                g.drawRoundedRectangle (r.expanded (1.5f), 5.0f, current ? 2.0f : 1.2f);
            }
        }
    }

    void resized() override { more.setBounds (pad, getHeight() - 30, getWidth() - 2 * pad, 24); }

    void mouseMove (const juce::MouseEvent& e) override { const int h = indexAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.getPosition());
        if (i < 0) return;
        apply (palette()[i]);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }

private:
    static constexpr int cols = 8, cell = 30, pad = 8;
    int rows() const { return (palette().size() + cols - 1) / cols; }
    juce::Rectangle<int> swatch (int i) const { return { pad + (i % cols) * cell, pad + (i / cols) * cell, cell, cell }; }
    int indexAt (juce::Point<int> p) const { for (int i = 0; i < palette().size(); ++i) if (swatch (i).contains (p)) return i; return -1; }

    void apply (juce::Colour c)
    {
        auto t = ctx.project.findTrack (trackId);
        if (t == nullptr || t->colour == c) return;
        ctx.project.beginEdit();
        t->colour = c;
        ctx.project.dirty = true;
        ctx.project.changed();
        repaint();
    }

    struct Full : juce::Component, juce::ChangeListener
    {
        Full (AppContext& c, int id, juce::Colour start) : ctx (c), trackId (id)
        {
            sel.setCurrentColour (start, juce::dontSendNotification);
            sel.setColour (juce::ColourSelector::backgroundColourId, theme::panel);
            sel.addChangeListener (this);
            addAndMakeVisible (sel);
            setSize (300, 320);
        }
        void resized() override { sel.setBounds (getLocalBounds()); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            // one undo step for the whole drag: begin once, then just set
            auto t = ctx.project.findTrack (trackId);
            if (t == nullptr) return;
            if (! started) { ctx.project.beginEdit(); started = true; }
            t->colour = sel.getCurrentColour().withAlpha (1.0f);
            ctx.project.dirty = true;
            ctx.project.changed();
        }
        AppContext& ctx;
        int trackId;
        juce::ColourSelector sel { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders };
        bool started = false;
    };

    void showFull()
    {
        auto t = ctx.project.findTrack (trackId);
        if (t == nullptr) return;
        auto area = getScreenBounds();
        auto full = std::make_unique<Full> (ctx, trackId, t->colour);
        // the full picker outlives this grid's box: give it its own
        juce::CallOutBox::launchAsynchronously (std::move (full), area, nullptr);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }

    AppContext& ctx;
    int trackId;
    int hover = -1;
    juce::TextButton more { "More colours..." };
};

inline void show (AppContext& ctx, int trackId, juce::Component* target)
{
    if (ctx.project.findTrack (trackId) == nullptr || target == nullptr) return;
    juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (ctx, trackId), target->getScreenBounds(), nullptr);
}

inline void show (AppContext& ctx, int trackId, juce::Rectangle<int> screenArea)
{
    if (ctx.project.findTrack (trackId) == nullptr) return;
    juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (ctx, trackId), screenArea, nullptr);
}
} // namespace rs::trackcolours
