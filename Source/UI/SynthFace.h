#pragma once
#include "Faceplate.h"
#include "GearKit.h"
#include <set>

// =============================================================================
//  A faceplate for RENASOUND's character synths: a live screen and sections of
//  knobs, switches and drop-downs placed on a grid (24 columns x 16 rows).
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

struct FaceSection
{
    juce::String title;
    juce::Rectangle<float> grid;                                   // in grid cells
    std::vector<std::pair<const char*, const char*>> knobs;        // parameter id, label
    std::vector<const char*> switches;                             // short choices: buttons in a row
    std::vector<const char*> combos;                               // long choices: drop-downs
    int knobRows = 1;
};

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
        for (auto& sec : sections)
        {
            for (auto& [k, name] : sec.knobs) knob (k, name, lc, 50);
            for (auto* sw : sec.switches) switchesById.push_back ({ sw, choice (sw) });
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
                comboIds.push_back (cb);
                addAndMakeVisible (box);
            }
        }
        setSize (w, h);
        startTimerHz (30);
    }

    void timerCallback() override
    {
        for (int i = 0; i < comboBoxes.size(); ++i)
        {
            const int v = (int) fx.param (comboIds[(size_t) i]);
            if (comboBoxes[i]->getSelectedItemIndex() != v) comboBoxes[i]->setSelectedItemIndex (v, juce::dontSendNotification);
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
        const auto ink = gear::ink (id);
        g.setFont (theme::font (11.5f, true));
        for (auto& [r, t] : titleRects)
        {
            g.setColour (ink);
            g.drawText (t, r, juce::Justification::centredLeft);
            g.setColour (ink.withAlpha (0.25f));
            g.drawHorizontalLine (r.getCentreY(), (float) r.getX() + juce::GlyphArrangement::getStringWidth (theme::font (11.5f, true), t) + 8, (float) r.getRight());
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { dragOnScreen = onScreenDrag != nullptr && screen.contains (e.position); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragOnScreen) return;
        auto r = screen.reduced (10, 8);
        onScreenDrag (fx, { juce::jlimit (0.0f, 0.999f, (e.position.x - r.getX()) / r.getWidth()), juce::jlimit (0.0f, 1.0f, (e.position.y - r.getY()) / r.getHeight()) });
        repaint (screen.toNearestInt());
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (18, 10).withTrimmedTop (40).toFloat();
        const float cw = area.getWidth() / 24.0f, ch = area.getHeight() / 16.0f;
        auto cell = [&] (juce::Rectangle<float> gr)
        {
            return juce::Rectangle<float> (area.getX() + gr.getX() * cw, area.getY() + gr.getY() * ch, gr.getWidth() * cw, gr.getHeight() * ch).reduced (5, 3);
        };
        screen = cell (screenCells);
        titleRects.clear();
        int k = 0, comboIndex = 0;
        for (auto& sec : sections)
        {
            auto r = cell (sec.grid).toNearestInt();
            auto head = r.removeFromTop (16);
            titleRects.push_back ({ head, sec.title });
            if (! sec.switches.empty() || ! sec.combos.empty())
            {
                auto row = r.removeFromTop (22);
                const int parts = (int) (sec.switches.size() + sec.combos.size());
                const int w = row.getWidth() / juce::jmax (1, parts);
                for (auto* sw : sec.switches)
                    for (auto& [sid, s] : switchesById) if (sid == sw) s->setBounds (row.removeFromLeft (w).reduced (2, 0));
                for (size_t c = 0; c < sec.combos.size(); ++c) comboBoxes[comboIndex++]->setBounds (row.removeFromLeft (w).reduced (2, 0));
                r.removeFromTop (4);
            }
            const int nk = (int) sec.knobs.size();
            if (nk > 0)
            {
                const int rows = juce::jlimit (1, nk, sec.knobRows);
                const int perRow = (nk + rows - 1) / rows;
                const int rh = r.getHeight() / rows;
                for (int row = 0; row < rows; ++row)
                {
                    auto rr = r.removeFromTop (rh);
                    const int count = juce::jmin (perRow, nk - row * perRow);
                    const int w = rr.getWidth() / juce::jmax (1, perRow);
                    rr = rr.withSizeKeepingCentre (w * count, rr.getHeight());
                    for (int i = 0; i < count; ++i) knobs[k++]->setBounds (rr.removeFromLeft (w).reduced (1, 0));
                }
            }
        }
    }

private:
    juce::String id;
    std::vector<FaceSection> sections;
    juce::Rectangle<float> screenCells, screen;
    ScreenPainter painter;
    std::vector<std::pair<const char*, Switch*>> switchesById;
    juce::OwnedArray<juce::ComboBox> comboBoxes;
    std::vector<const char*> comboIds;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> titleRects;
    bool dragOnScreen = false;
};

} // namespace rs
