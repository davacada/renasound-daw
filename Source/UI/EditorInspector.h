#pragma once
#include "Theme.h"

namespace rs
{

// =============================================================================
//  The Editor tab's side panel: the settings of what's being edited, in
//  labelled boxes that open and close with a click on their heading.
//  The editors own the controls; the inspector only shows and lays them out.
// =============================================================================
class EditorInspector : public juce::Component
{
public:
    static constexpr int preferredWidth = 290;

    struct Item { juce::Component* c = nullptr; int width = 0; };          // width 0: fill what's left of the row
    struct Row  { juce::String label; std::vector<Item> items; int height = 26; };
    struct Section
    {
        juce::String name, info;        // info: grey text at the heading's right ("5.1 - 8.2")
        bool open = true, shown = true, highlight = false;
        std::vector<Row> rows;
        juce::Rectangle<int> box, header;
    };

    Section& add (const juce::String& name)
    {
        sections.push_back (std::make_unique<Section>());
        sections.back()->name = name;
        return *sections.back();
    }

    void addRow (Section& s, std::vector<Item> items, const juce::String& label = {}, int height = 26)
    {
        for (auto& i : items)
            if (i.c != nullptr)
            {
                addAndMakeVisible (i.c);
                if (auto* sl = dynamic_cast<juce::Slider*> (i.c)) sl->setScrollWheelEnabled (false);   // the wheel scrolls the panel
            }
        s.rows.push_back ({ label, std::move (items), height });
    }

    void show (Section& s, bool yes)      { if (s.shown != yes) { s.shown = yes; changedLayout(); } }
    void changedLayout() { if (onLayoutChange) onLayoutChange(); resized(); repaint(); }
    void setInfo (Section& s, const juce::String& t) { if (s.info != t) { s.info = t; repaint(); } }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 10);
        for (auto& sp : sections)
        {
            auto& s = *sp;
            const bool visible = s.shown;
            for (auto& row : s.rows) for (auto& i : row.items) if (i.c != nullptr) i.c->setVisible (visible && s.open);
            if (! visible) { s.box = s.header = {}; continue; }
            int h = 28;
            if (s.open) { for (auto& row : s.rows) h += row.height + 6; h += 4; }
            s.box = r.removeFromTop (h);
            r.removeFromTop (8);
            auto inner = s.box.reduced (10, 0);
            s.header = inner.removeFromTop (28);
            if (! s.open) continue;
            for (auto& row : s.rows)
            {
                auto line = inner.removeFromTop (row.height);
                inner.removeFromTop (6);
                if (row.label.isNotEmpty()) line.removeFromLeft (labelWidth);
                int fixed = 0, fills = 0;
                for (auto& i : row.items) { if (i.width > 0) fixed += i.width; else ++fills; }
                const int gaps = 6 * juce::jmax (0, (int) row.items.size() - 1);
                const int fillW = fills > 0 ? juce::jmax (20, (line.getWidth() - fixed - gaps) / fills) : 0;
                for (auto& i : row.items)
                {
                    const int w = i.width > 0 ? juce::jmin (i.width, line.getWidth()) : fillW;
                    if (i.c != nullptr) i.c->setBounds (line.removeFromLeft (w));
                    line.removeFromLeft (6);
                }
            }
        }
    }

    // how tall everything is with the sections open or closed as they are
    int neededHeight() const
    {
        int h = 20;
        for (auto& sp : sections)
        {
            if (! sp->shown) continue;
            h += 28 + 8;
            if (sp->open) { for (auto& row : sp->rows) h += row.height + 6; h += 4; }
        }
        return h;
    }
    std::function<void()> onLayoutChange;   // a section opened or closed, or appeared: the holder resizes

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::panel);
        g.fillRect (getLocalBounds());
        g.setColour (theme::text.withAlpha (0.08f));
        g.drawVerticalLine (0, 0.0f, (float) getHeight());
        for (auto& sp : sections)
        {
            auto& s = *sp;
            if (s.box.isEmpty()) continue;
            auto b = s.box.toFloat();
            g.setColour (s.highlight ? theme::accent.withAlpha (0.10f) : theme::text.withAlpha (0.03f));
            g.fillRoundedRectangle (b, 7.0f);
            g.setColour (s.highlight ? theme::accent.withAlpha (0.55f) : theme::text.withAlpha (0.12f));
            g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, 1.0f);
            auto h = s.header;
            g.setFont (theme::font (11.0f, true));
            g.setColour (s.highlight ? theme::accent : theme::textDim);
            g.drawText (s.name.toUpperCase(), h, juce::Justification::centredLeft);
            g.setFont (theme::font (11.0f));
            g.setColour (theme::textDim.withAlpha (0.8f));
            auto right = h.removeFromRight (16);
            if (! s.highlight) g.drawText (s.open ? juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xbe")) : juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb8")), right, juce::Justification::centredRight);
            if (s.info.isNotEmpty()) g.drawText (s.info, h, juce::Justification::centredRight);
            if (! s.open) continue;
            g.setFont (theme::font (10.5f, true));
            g.setColour (theme::textDim);
            auto inner = s.box.reduced (10, 0);
            inner.removeFromTop (28);
            for (auto& row : s.rows)
            {
                auto line = inner.removeFromTop (row.height);
                inner.removeFromTop (6);
                if (row.label.isNotEmpty()) g.drawText (row.label.toUpperCase(), line.removeFromLeft (labelWidth), juce::Justification::centredLeft);
            }
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        for (auto& sp : sections)
            if (sp->header.contains (e.getPosition()) && ! sp->highlight)
            {
                sp->open = ! sp->open;
                changedLayout();
                return;
            }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        bool over = false;
        for (auto& sp : sections) over = over || (sp->header.contains (e.getPosition()) && ! sp->highlight);
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    static constexpr int labelWidth = 62;
    std::vector<std::unique_ptr<Section>> sections;
};

// The side panel as the editors show it: the inspector in a scrolling view, so nothing is cut off in a short Editor
class EditorSidePanel : public juce::Component
{
public:
    EditorSidePanel()
    {
        view.setViewedComponent (&inspector, false);
        view.setScrollBarsShown (true, false);
        view.setScrollBarThickness (8);
        addAndMakeVisible (view);
        inspector.onLayoutChange = [this] { fit(); };
    }
    EditorInspector inspector;
    void resized() override { view.setBounds (getLocalBounds()); fit(); }
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
private:
    juce::Viewport view;
    void fit()
    {
        const int w = getWidth() - (inspector.neededHeight() > getHeight() ? 8 : 0);
        inspector.setSize (juce::jmax (0, w), juce::jmax (getHeight(), inspector.neededHeight()));
    }
};

// The small "hide / show the side panel" button in the editors' top bar
struct InspectorToggle : juce::Button
{
    InspectorToggle() : juce::Button ("Side panel") { setTooltip ("Show or hide the side panel (settings for this clip)"); setClickingTogglesState (true); setToggleState (true, juce::dontSendNotification); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (theme::text.withAlpha (over ? 0.5f : 0.3f));
        g.drawRoundedRectangle (b, 5.0f, 1.0f);
        auto side = b.reduced (4.0f).removeFromRight (b.getWidth() * 0.32f);
        g.setColour (getToggleState() ? theme::accent : theme::textDim);
        g.fillRoundedRectangle (side, 2.0f);
    }
};

} // namespace rs
