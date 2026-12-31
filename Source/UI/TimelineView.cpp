#include "HandleSlider.h"
#include "TimelineView.h"
#include "TrackColours.h"
#include "../DrumPatterns.h"
#include "../MidiImport.h"
#include "DeviceWindow.h"
#include "InsertList.h"
#include "../Effects.h"
#include "AudioEditMenus.h"
#include "Sends.h"

namespace rs
{

// =============================================================================
//  Ruler: bar numbers, click to move the playhead, shift-drag to set the loop
// =============================================================================
class TimelineView::Ruler : public juce::Component
{
public:
    explicit Ruler (TimelineView& o) : owner (o) {}

    void paint (juce::Graphics& g) override
    {
        auto& p = owner.ctx.project;
        g.fillAll (theme::panel);

        // loop region
        const float lx0 = owner.beatToX (p.loopStart), lx1 = owner.beatToX (p.loopEnd);
        g.setColour (p.loopEnabled ? theme::accent2.withAlpha (0.35f) : theme::textDim.withAlpha (0.15f));
        g.fillRect (juce::Rectangle<float> (lx0, 0, lx1 - lx0, 9.0f));

        const int bpb = p.beatsPerBar;
        const double firstBeat = std::floor (owner.xToBeat (0));
        const double lastBeat = owner.xToBeat ((float) getWidth()) + 1;
        const int barStep = owner.pixelsPerBeat * bpb < 40 ? (owner.pixelsPerBeat * bpb < 18 ? 8 : 4)
                                                          : (owner.pixelsPerBeat * bpb < 70 ? 2 : 1);
        g.setFont (theme::font (11.5f, true));

        if (owner.ctx.showTime)
        {
            // minutes:seconds, labels at least ~70 px apart
            // with tempo changes, seconds aren't evenly spaced along the beats
            const double secPerBeat = 60.0 / p.bpmAt (juce::jmax (0.0, owner.xToBeat (0)));
            const double pxPerSec = owner.pixelsPerBeat / secPerBeat;
            double step = 1.0;
            for (double cand : { 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0 })
                if (cand * pxPerSec >= 70.0) { step = cand; break; } else step = cand;
            const double t0 = juce::jmax (0.0, std::floor (p.secondsAt (juce::jmax (0.0, owner.xToBeat (0))) / step) * step);
            const double t1 = p.secondsAt (owner.xToBeat ((float) getWidth())) + step;
            for (double t = t0; t <= t1; t += step)
            {
                const float x = owner.beatToX (p.beatAt (t));
                g.setColour (theme::gridBar);
                g.drawVerticalLine ((int) x, 12.0f, (float) getHeight());
                g.setColour (theme::textDim);
                const int whole = (int) t;
                const auto label = juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2)
                                 + (step < 1.0 ? "." + juce::String ((int) std::round ((t - whole) * 10.0)) : juce::String());
                g.drawText (label, (int) x + 4, 11, 60, 16, juce::Justification::centredLeft);
                for (int k = 1; k < 4 && pxPerSec * step > 40; ++k)
                {
                    g.setColour (theme::grid);
                    g.drawVerticalLine ((int) owner.beatToX (p.beatAt (t + step * k / 4.0)), (float) getHeight() - 7, (float) getHeight());
                }
            }
        }
        else
        for (double b = juce::jmax (0.0, firstBeat); b <= lastBeat; b += 1.0)
        {
            const float x = owner.beatToX (b);
            const int beatIndex = (int) b;
            if (beatIndex % bpb == 0)
            {
                const int bar = beatIndex / bpb;
                if (bar % barStep != 0) continue;
                g.setColour (theme::gridBar);
                g.drawVerticalLine ((int) x, 12.0f, (float) getHeight());
                g.setColour (theme::textDim);
                g.drawText (juce::String (bar + 1), (int) x + 4, 11, 40, 16, juce::Justification::centredLeft);
            }
            else if (owner.pixelsPerBeat > 14)
            {
                g.setColour (theme::grid);
                g.drawVerticalLine ((int) x, (float) getHeight() - 7, (float) getHeight());
            }
        }

        // playhead marker, centred on the same pixel column as the grid line it sits on
        const float px = std::floor (owner.beatToX (owner.ctx.engine.getPositionBeats())) + 0.5f;
        juce::Path tri;
        tri.addTriangle (px - 6, (float) getHeight() - 10, px + 6, (float) getHeight() - 10, px, (float) getHeight());
        g.setColour (theme::accent);
        g.fillPath (tri);

        g.setColour (theme::bg);
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStartBeat = owner.ctx.snapBeat (owner.xToBeat ((float) e.x), owner.getSnap());
        if (e.mods.isShiftDown() || e.y < 10)
        {
            settingLoop = true;
            owner.ctx.project.beginEdit();
        }
        else
        {
            settingLoop = false;
            owner.ctx.engine.setPositionBeats (juce::jmax (0.0, owner.ctx.snapBeat (owner.xToBeat ((float) e.x), owner.playheadSnap())));
        }
        owner.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& p = owner.ctx.project;
        const double b = juce::jmax (0.0, owner.ctx.snapBeat (owner.xToBeat ((float) e.x), owner.getSnap()));
        if (settingLoop)
        {
            const juce::ScopedLock sl (p.lock);
            p.loopStart = juce::jmin (dragStartBeat, b);
            p.loopEnd = juce::jmax (dragStartBeat, b);
            if (p.loopEnd - p.loopStart >= owner.getSnap()) p.loopEnabled = true;
        }
        else
        {
            owner.ctx.engine.setPositionBeats (juce::jmax (0.0, owner.ctx.snapBeat (owner.xToBeat ((float) e.x), owner.playheadSnap())));
        }
        owner.repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        auto& p = owner.ctx.project;
        const juce::ScopedLock sl (p.lock);
        p.loopEnabled = ! p.loopEnabled;
        owner.repaint();
    }

private:
    TimelineView& owner;
    double dragStartBeat = 0;
    bool settingLoop = false;
};

// =============================================================================
//  The song strip: markers (top row) and tempo (bottom row), under the bar ruler
// =============================================================================
class TimelineView::SongStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SongStrip (TimelineView& o) : owner (o)
    {
        setTooltip ("Markers (top) and tempo (bottom). Double-click to add one, drag to move it, double-click it to rename "
                    "or change it, right-click for more. M adds a marker at the playhead.");
    }

    static constexpr int rowH = TimelineView::stripRowHeight;

    void paint (juce::Graphics& g) override
    {
        auto& p = owner.ctx.project;
        g.fillAll (theme::panel.darker (0.12f));
        g.setColour (theme::bg);
        g.drawHorizontalLine (rowH, 0, (float) getWidth());
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
        g.setFont (theme::font (10.5f, true));

        // markers: a flag in their colour and their name, up to the next marker
        for (size_t i = 0; i < p.markers.size(); ++i)
        {
            auto& m = p.markers[i];
            const float x = owner.beatToX (m.beat);
            const float nextX = i + 1 < p.markers.size() ? owner.beatToX (p.markers[i + 1].beat) : (float) getWidth() + 200.0f;
            if (nextX < 0 || x > getWidth()) continue;
            const bool sel = m.id == selectedMarker;
            auto flag = juce::Rectangle<float> (x, 1.0f, juce::jmax (8.0f, juce::jmin (nextX - x - 2.0f, 9.0f + 6.5f * (float) m.name.length())), (float) rowH - 2.0f);
            g.setColour (m.colour.withAlpha (sel ? 0.95f : 0.75f));
            g.fillRoundedRectangle (flag, 2.5f);
            g.fillRect (x, 0.0f, 2.0f, (float) getHeight());
            g.setColour (m.colour.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white);
            g.drawText (m.name, flag.reduced (4, 0).toNearestInt(), juce::Justification::centredLeft, true);
        }

        // tempo: the first one at the start, then each change
        auto tag = [&] (double beat, double bpm, bool first)
        {
            const float x = owner.beatToX (beat);
            if (x > getWidth() || x < -80) return;
            const auto text = juce::String (bpm, bpm == std::floor (bpm) ? 0 : 1) + " BPM";
            auto r = juce::Rectangle<float> (x, (float) rowH + 1.0f, 10.0f + 6.0f * (float) text.length(), (float) rowH - 2.0f);
            const bool sel = ! first && std::abs (beat - selectedTempo) < 1.0e-9;
            g.setColour ((first ? theme::textDim : theme::accent2).withAlpha (sel ? 0.9f : 0.55f));
            g.fillRoundedRectangle (r, 2.5f);
            if (! first) g.fillRect (x, (float) rowH, 2.0f, (float) rowH);
            g.setColour (juce::Colours::black);
            g.drawText (text, r.reduced (4, 0).toNearestInt(), juce::Justification::centredLeft, false);
        };
        tag (0.0, p.bpm, true);
        for (auto& c : p.tempoChanges) tag (c.beat, c.bpm, false);
    }

    int markerAt (juce::Point<int> pos) const
    {
        if (pos.y >= rowH) return 0;
        auto& p = owner.ctx.project;
        for (int i = (int) p.markers.size() - 1; i >= 0; --i)
        {
            auto& m = p.markers[(size_t) i];
            const float x = owner.beatToX (m.beat);
            if (pos.x >= x - 3 && pos.x <= x + juce::jmin (90.0f, 9.0f + 6.5f * (float) m.name.length())) return m.id;
        }
        return 0;
    }
    double tempoAt (juce::Point<int> pos) const   // the beat of a tempo change under the mouse, -1 = none
    {
        if (pos.y < rowH) return -1;
        auto& p = owner.ctx.project;
        for (int i = (int) p.tempoChanges.size() - 1; i >= 0; --i)
        {
            const float x = owner.beatToX (p.tempoChanges[(size_t) i].beat);
            if (pos.x >= x - 3 && pos.x <= x + 56) return p.tempoChanges[(size_t) i].beat;
        }
        return -1;
    }
    bool onFirstTempo (juce::Point<int> pos) const
    {
        const float x = owner.beatToX (0.0);
        return pos.y >= rowH && pos.x >= x && pos.x <= x + 56;
    }
    double beatAtMouse (const juce::MouseEvent& e) const
    {
        return juce::jmax (0.0, owner.ctx.snapBeat (owner.xToBeat ((float) e.x), owner.getSnap()));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& ctx = owner.ctx;
        auto& p = ctx.project;
        dragMarker = markerAt (e.getPosition());
        dragTempo = dragMarker == 0 ? tempoAt (e.getPosition()) : -1;
        selectedMarker = dragMarker;
        selectedTempo = dragTempo;
        moved = false;
        if (e.mods.isPopupMenu()) { showMenu (e); repaint(); return; }
        if (dragMarker != 0)
            if (auto* m = p.findMarker (dragMarker)) { grabOffset = owner.xToBeat ((float) e.x) - m->beat; ctx.engine.setPositionBeats (m->beat); }
        if (dragTempo >= 0) grabOffset = owner.xToBeat ((float) e.x) - dragTempo;
        repaint();
        owner.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 3) return;
        auto& p = owner.ctx.project;
        const double b = juce::jmax (0.0, owner.ctx.snapBeat (owner.xToBeat ((float) e.x) - grabOffset, owner.getSnap()));
        if (dragMarker != 0)
        {
            if (! moved) p.beginEdit();
            moved = true;
            {
                const juce::ScopedLock sl (p.lock);
                if (auto* m = p.findMarker (dragMarker)) m->beat = b;
                p.sortMarkers();
            }
            p.dirty = true;
            owner.repaint(); repaint();
        }
        else if (dragTempo >= 0 && b > 0)
        {
            if (! moved) p.beginEdit();
            moved = true;
            const double beat = owner.ctx.engine.getPositionBeats();
            p.moveTempoChange (dragTempo, b);
            owner.ctx.engine.setPositionBeats (beat);
            dragTempo = selectedTempo = b;
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (moved && dragMarker != 0) owner.ctx.project.changed();
        moved = false;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (const int id = markerAt (e.getPosition())) { owner.renameMarker (id); return; }
        if (const double t = tempoAt (e.getPosition()); t >= 0) { owner.editTempoAt (t, true); return; }
        if (onFirstTempo (e.getPosition())) { owner.editTempoAt (0.0, true); return; }
        if (e.y < rowH) owner.addMarkerAt (beatAtMouse (e), true);
        else owner.editTempoAt (beatAtMouse (e), false);
    }

    void showMenu (const juce::MouseEvent& e)
    {
        auto& ctx = owner.ctx;
        auto& p = ctx.project;
        juce::PopupMenu m;
        const double beat = beatAtMouse (e);
        if (const int id = markerAt (e.getPosition()))
        {
            m.addItem ("Rename marker...", [this, id] { owner.renameMarker (id); });
            juce::PopupMenu colours;
            static const std::pair<const char*, juce::uint32> palette[] = { { "Yellow", 0xffffc94a }, { "Blue", 0xff58c4ff }, { "Pink", 0xffff6b8b },
                                                                             { "Green", 0xff7ee08a }, { "Purple", 0xffc38bff }, { "Orange", 0xffff9f43 } };
            for (auto& [name, argb] : palette)
                colours.addItem (name, [&p, id, c = juce::Colour (argb)]
                {
                    p.beginEdit();
                    { const juce::ScopedLock sl (p.lock); if (auto* mk = p.findMarker (id)) mk->colour = c; }
                    p.changed();
                });
            m.addSubMenu ("Colour", colours);
            m.addItem ("Loop from here to the next marker", [&ctx, &p, id]
            {
                const juce::ScopedLock sl (p.lock);
                for (size_t i = 0; i < p.markers.size(); ++i)
                    if (p.markers[i].id == id)
                    {
                        p.loopStart = p.markers[i].beat;
                        p.loopEnd = i + 1 < p.markers.size() ? p.markers[i + 1].beat : juce::jmax (p.markers[i].beat + 4.0, p.getEndBeat());
                        p.loopEnabled = p.loopEnd > p.loopStart;
                    }
                ctx.engine.setPositionBeats (p.loopStart);
            });
            m.addSeparator();
            m.addItem ("Delete marker", [&p, id] { p.beginEdit(); p.removeMarker (id); });
        }
        else if (const double t = tempoAt (e.getPosition()); t >= 0)
        {
            m.addItem ("Change tempo...", [this, t] { owner.editTempoAt (t, true); });
            m.addItem ("Delete tempo change", [&ctx, &p, t]
            {
                const double pos = ctx.engine.getPositionBeats();
                p.beginEdit();
                p.removeTempoChange (t);
                ctx.engine.setPositionBeats (pos);
            });
        }
        else
        {
            m.addItem ("Add marker here", [this, beat] { owner.addMarkerAt (beat, true); });
            m.addItem ("Add tempo change here...", [this, beat] { owner.editTempoAt (beat, false); });
            if (onFirstTempo (e.getPosition())) m.addItem ("Change the starting tempo...", [this] { owner.editTempoAt (0.0, true); });
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    int selectedMarker = 0;
    double selectedTempo = -1;

private:
    TimelineView& owner;
    int dragMarker = 0;
    double dragTempo = -1, grabOffset = 0;
    bool moved = false;
};

// =============================================================================
//  Automation helpers
// =============================================================================
struct AutomationTarget { juce::String id, label; };

static std::vector<AutomationTarget> automationTargets (const Track& t)
{
    std::vector<AutomationTarget> out { { "volume", "Volume" } };
    if (! t.isMaster)
    {
        out.push_back ({ "pan", "Pan" });
        for (int i = 0; i < AutomationLane::numChannelParams; ++i)
            out.push_back ({ AutomationLane::channelId (i), AutomationLane::channelName (i) });
    }
    auto addProcessor = [&out] (juce::AudioProcessor* proc, const juce::String& prefix, const juce::String& owner)
    {
        if (proc == nullptr) return;
        const auto& params = proc->getParameters();
        for (int i = 0; i < juce::jmin (128, params.size()); ++i)
            if (params[i]->isAutomatable())
                out.push_back ({ prefix + juce::String (i), owner + ": " + params[i]->getName (40) });
    };
    if (t.instrument != nullptr) addProcessor (t.instrument->processor.get(), "inst:", t.instrument->getName());
    for (auto& f : t.effects()) addProcessor (f->processor.get(), "fx:" + juce::String (f->uid) + ":", f->getName());
    return out;
}

// value 0..1 shown in the parameter's own units
static juce::String automationValueText (const Track& t, const AutomationLane& lane, float v)
{
    switch (lane.kind)
    {
        case AutomationLane::Kind::Volume:
        {
            const float g = AutomationLane::valueToVolume (v);
            return g < 0.0001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB";
        }
        case AutomationLane::Kind::Pan:
        {
            const int p = juce::roundToInt (std::abs (AutomationLane::valueToPan (v)) * 100.0f);
            return p == 0 ? juce::String ("Centre") : juce::String (p) + (v < 0.5f ? " L" : " R");
        }
        case AutomationLane::Kind::Channel:
        {
            switch (lane.paramIndex)
            {
                case AutomationLane::LowPassCutoff:
                case AutomationLane::HighPassCutoff:
                {
                    const float hz = AutomationLane::valueToHz (v);
                    return hz >= 1000.0f ? juce::String (hz / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
                }
                case AutomationLane::Pitch:
                {
                    const float st = AutomationLane::valueToSemitones (v);
                    return (st > 0.005f ? "+" : "") + juce::String (st, 2) + " st";
                }
                default: return juce::String (juce::roundToInt (v * 100.0f)) + "%";
            }
        }
        case AutomationLane::Kind::Effect:
        case AutomationLane::Kind::Instrument:
        default:
            if (auto* param = t.getAutomationParameter (lane)) return param->getText (v, 12) + " " + param->getLabel();
            return juce::String (juce::roundToInt (v * 100.0f)) + "%";
    }
}

// what to type for a lane's values
static juce::String automationValueHint (const AutomationLane& lane)
{
    switch (lane.kind)
    {
        case AutomationLane::Kind::Volume: return "In dB (for example -6, 0 or -inf)";
        case AutomationLane::Kind::Pan:    return "C for the centre, or 30 L / 30 R (up to 100)";
        case AutomationLane::Kind::Channel:
            if (lane.paramIndex == AutomationLane::LowPassCutoff || lane.paramIndex == AutomationLane::HighPassCutoff) return "In Hz or kHz (20 Hz to 20 kHz)";
            if (lane.paramIndex == AutomationLane::Pitch) return "In semitones (-12 to +12)";
            return "In % (0 to 100)";
        default: return "In the setting's own units";
    }
}

// a typed value (in the parameter's own units) as 0..1; -1 if it can't be read
static float automationValueFromText (const Track& t, const AutomationLane& lane, juce::String text, float current)
{
    text = text.trim().toLowerCase();
    if (text.isEmpty()) return -1.0f;
    const bool hasNumber = text.containsAnyOf ("0123456789");
    const double num = text.retainCharacters ("0123456789.-").getDoubleValue();
    switch (lane.kind)
    {
        case AutomationLane::Kind::Volume:
            if (text.contains ("inf")) return 0.0f;
            if (! hasNumber) return -1.0f;
            return AutomationLane::volumeToValue (juce::Decibels::decibelsToGain ((float) num));
        case AutomationLane::Kind::Pan:
        {
            if (text.startsWith ("c") || text == "0") return 0.5f;
            if (! hasNumber) return -1.0f;
            double amount = juce::jlimit (0.0, 100.0, std::abs (num)) / 100.0;
            const bool left = text.contains ("l") || (! text.contains ("r") && num < 0);
            return AutomationLane::panToValue ((float) (left ? -amount : amount));
        }
        case AutomationLane::Kind::Channel:
        {
            if (! hasNumber) return -1.0f;
            if (lane.paramIndex == AutomationLane::LowPassCutoff || lane.paramIndex == AutomationLane::HighPassCutoff)
            {
                const double hz = juce::jlimit (20.0, 20000.0, num * (text.contains ("k") ? 1000.0 : 1.0));
                return (float) (std::log (hz / 20.0) / std::log (1000.0));
            }
            if (lane.paramIndex == AutomationLane::Pitch) return juce::jlimit (0.0f, 1.0f, (float) num / 24.0f + 0.5f);
            return juce::jlimit (0.0f, 1.0f, (float) num / 100.0f);
        }
        case AutomationLane::Kind::Effect:
        case AutomationLane::Kind::Instrument:
        default:
            if (auto* param = t.getAutomationParameter (lane)) return juce::jlimit (0.0f, 1.0f, param->getValueForText (text));
            return hasNumber ? juce::jlimit (0.0f, 1.0f, (float) num / 100.0f) : -1.0f;
    }
    juce::ignoreUnused (current);
}

static juce::PopupMenu::Item itemWithKey (const juce::String& text, const juce::String& key, bool enabled, std::function<void()> action)
{
    juce::PopupMenu::Item it (text);
    it.shortcutKeyDescription = key;
    it.isEnabled = enabled;
    it.action = std::move (action);
    return it;
}

static void showAddLaneMenu (AppContext& ctx, TrackPtr track, juce::Component* target)
{
    juce::PopupMenu menu, more;
    for (auto& t : automationTargets (*track))
    {
        bool exists = false;
        for (auto& l : track->automation) exists = exists || l.getId() == t.id;
        auto add = [&ctx, track, id = t.id]
        {
            ctx.project.beginEdit();
            {
                const juce::ScopedLock sl (ctx.project.lock);
                auto lane = AutomationLane::fromId (id);
                track->automation.push_back (lane);
            }
            ctx.project.changed();
        };
        const bool channel = AutomationLane::fromId (t.id).kind == AutomationLane::Kind::Channel;
        if (channel && t.id == AutomationLane::channelId (0)) menu.addSeparator();
        if (t.id == "volume" || t.id == "pan" || channel) menu.addItem (t.label, ! exists, false, add);
        else more.addItem (t.label, ! exists, false, add);
    }
    if (more.getNumItems() > 0) menu.addSubMenu ("Effects & instrument", more);
    else menu.addItem ("Add effects or a plugin instrument to automate their settings", false, false, [] {});
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
}

// The header of one automation lane: which parameter, and a remove button.
class TimelineView::LaneHeader : public juce::Component
{
public:
    LaneHeader (TimelineView& o, TrackPtr t, int index) : owner (o), track (std::move (t)), laneIndex (index)
    {
        addAndMakeVisible (target);
        const auto targets = automationTargets (*track);
        int id = 1, selected = 0;
        for (auto& tg : targets)
        {
            target.addItem (tg.label, id);
            if (tg.id == track->automation[(size_t) laneIndex].getId()) selected = id;
            ++id;
        }
        if (selected == 0) target.setText ("(missing parameter)", juce::dontSendNotification);
        else target.setSelectedId (selected, juce::dontSendNotification);
        target.onChange = [this, targets]
        {
            const int i = target.getSelectedId() - 1;
            if (i < 0 || i >= (int) targets.size()) return;
            owner.ctx.project.beginEdit();
            {
                const juce::ScopedLock sl (owner.ctx.project.lock);
                auto& lane = track->automation[(size_t) laneIndex];
                auto fresh = AutomationLane::fromId (targets[(size_t) i].id);
                lane.kind = fresh.kind;
                lane.fxUid = fresh.fxUid;
                lane.paramIndex = fresh.paramIndex;
            }
            owner.ctx.project.changed();
        };

        addAndMakeVisible (remove);
        remove.setTooltip ("Remove this automation lane");
        remove.onClick = [this]
        {
            auto& p = owner.ctx.project;
            auto owningTrack = track;
            const int idx = laneIndex;
            juce::MessageManager::callAsync ([&p, owningTrack, idx]
            {
                p.beginEdit();
                {
                    const juce::ScopedLock sl (p.lock);
                    if (idx < (int) owningTrack->automation.size()) owningTrack->automation.erase (owningTrack->automation.begin() + idx);
                }
                p.changed();
            });
        };
        addAndMakeVisible (clear);
        clear.setTooltip ("Delete every point in this lane");
        clear.onClick = [this]
        {
            owner.ctx.project.beginEdit();
            {
                const juce::ScopedLock sl (owner.ctx.project.lock);
                track->automation[(size_t) laneIndex].points.clear();
            }
            owner.ctx.project.changed();
        };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg.brighter (0.04f));
        g.setColour (track->colour.withAlpha (0.6f));
        g.fillRect (0, 0, 5, getHeight());
        g.setColour (theme::textDim);
        g.setFont (theme::font (10.0f, true));
        g.drawText ("AUTOMATION", 14, 4, 120, 12, juce::Justification::centredLeft);
        const auto& lane = track->automation[(size_t) laneIndex];
        const float v = lane.points.empty() ? -1.0f : lane.valueAt (owner.ctx.engine.getPositionBeats());
        if (v >= 0)
        {
            g.setColour (theme::accent);
            g.drawText (automationValueText (*track, lane, v), getWidth() - 140, 4, 128, 12, juce::Justification::centredRight);
        }
        g.setColour (theme::bg);
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 6).withTrimmedLeft (2);
        r.removeFromTop (14);
        remove.setBounds (r.removeFromRight (24));
        r.removeFromRight (4);
        clear.setBounds (r.removeFromRight (48));
        r.removeFromRight (6);
        target.setBounds (r);
    }

private:
    TimelineView& owner;
    TrackPtr track;
    const int laneIndex;
    juce::ComboBox target;
    juce::TextButton remove { "x" }, clear { "Clear" };
};

// =============================================================================
//  Track header: name, mute / solo / arm, volume, meter
// =============================================================================
// The header of one extra clip lane: its name, mute, and remove.
class TimelineView::ClipLaneHeader : public juce::Component
{
public:
    ClipLaneHeader (TimelineView& o, TrackPtr t, int laneIndex) : owner (o), track (std::move (t)), lane (laneIndex)
    {
        addAndMakeVisible (mute);
        mute.setClickingTogglesState (true);
        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffb020));
        mute.setToggleState (track->laneMuted (lane), juce::dontSendNotification);
        mute.setTooltip ("Mute this lane");
        mute.onClick = [this]
        {
            owner.ctx.project.beginEdit();
            const juce::uint32 bit = 1u << lane;
            track->mutedLanes = mute.getToggleState() ? (track->mutedLanes.load() | bit) : (track->mutedLanes.load() & ~bit);
            owner.ctx.project.changed();
        };
        addAndMakeVisible (remove);
        remove.setTooltip ("Remove this lane (and the clips in it)");
        remove.onClick = [this] { owner.removeClipLane (track->id, lane); };
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::panel.darker (0.12f));
        g.fillRect (getLocalBounds());
        g.setColour (track->colour.withAlpha (0.55f));
        g.fillRect (0, 0, 5, getHeight());
        g.setColour (theme::grid.withAlpha (0.7f));
        for (int x = 5; x < getWidth(); x += 8) g.drawHorizontalLine (0, (float) x, (float) x + 4);
        int clips = 0;
        for (auto& c : track->clips) if (c->lane == lane) ++clips;
        g.setColour (track->laneMuted (lane) ? theme::textDim.withAlpha (0.6f) : theme::textDim);
        g.setFont (theme::font (12.0f, true));
        g.drawText ("LANE " + juce::String (lane + 1), 18, 10, 120, 18, juce::Justification::centredLeft);
        g.setFont (theme::font (11.0f));
        g.drawText (clips == 0 ? juce::String ("Drag clips here, or record") : juce::String (clips) + (clips == 1 ? " clip" : " clips"),
                    18, 28, 200, 16, juce::Justification::centredLeft);
        g.setColour (theme::bg);
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 10).removeFromTop (22);
        remove.setBounds (r.removeFromRight (24));
        r.removeFromRight (4);
        mute.setBounds (r.removeFromRight (24));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        owner.ctx.selectTrack (track->id);
        if (! e.mods.isPopupMenu()) return;
        juce::PopupMenu m;
        m.addItem ("Add lane", [this] { owner.addClipLane (track->id); });
        m.addItem ("Remove lane " + juce::String (lane + 1), [this] { owner.removeClipLane (track->id, lane); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

private:
    TimelineView& owner;
    TrackPtr track;
    int lane;
    juce::TextButton mute { "M" };
    juce::TextButton remove { juce::String::fromUTF8 ("\xc3\x97") };
};

// ---- a small toggle with a drawn icon (monitor: headphones, tuner: tuning fork) ----
class IconToggle : public juce::TextButton
{
public:
    enum class Icon { Headphones, Fork };
    explicit IconToggle (Icon i) : juce::TextButton (""), icon (i) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), over, down);
        const bool on = getToggleState();
        auto ink = on ? theme::inkOn (findColour (juce::TextButton::buttonOnColourId)) : theme::text.withAlpha (over ? 1.0f : 0.8f);
        if (theme::style == theme::Style::Block) ink = juce::Colour (0xff111111);
        auto r = getLocalBounds().toFloat().reduced (5.0f, 5.0f);
        if (theme::style == theme::Style::Block || theme::style == theme::Style::Pixel) r = r.translated (-1.0f, -1.0f);
        if (theme::style == theme::Style::Keycap) r = r.translated (0.0f, -2.0f);
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (d, d);
        g.setColour (ink);
        if (icon == Icon::Headphones)
        {
            juce::Path band;
            band.addCentredArc (r.getCentreX(), r.getCentreY() + d * 0.08f, d * 0.42f, d * 0.42f, 0.0f,
                                -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (band, juce::PathStrokeType (1.4f));
            const float cw = d * 0.24f, ch = d * 0.42f, cy = r.getCentreY() + d * 0.06f;
            g.fillRoundedRectangle (r.getX() + d * 0.04f, cy, cw, ch, 1.5f);
            g.fillRoundedRectangle (r.getRight() - d * 0.04f - cw, cy, cw, ch, 1.5f);
        }
        else
        {
            // a tuning fork: two tines and a stem
            const float cx = r.getCentreX(), top = r.getY(), w = d * 0.36f;
            juce::Path f;
            f.startNewSubPath (cx - w * 0.5f, top);
            f.lineTo (cx - w * 0.5f, top + d * 0.42f);
            f.quadraticTo (cx - w * 0.5f, top + d * 0.62f, cx, top + d * 0.62f);
            f.quadraticTo (cx + w * 0.5f, top + d * 0.62f, cx + w * 0.5f, top + d * 0.42f);
            f.lineTo (cx + w * 0.5f, top);
            f.startNewSubPath (cx, top + d * 0.62f);
            f.lineTo (cx, r.getBottom());
            g.strokePath (f, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
private:
    Icon icon;
};

// ---- the track's tuner, shown where the volume fader was: the note, and a needle that's green when in tune ----
class TrackTunerStrip : public juce::Component, private juce::Timer
{
public:
    explicit TrackTunerStrip (TrackPtr t) : track (std::move (t)) {}
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::bg.withAlpha (0.85f));
        g.fillRoundedRectangle (r, 4.0f);
        float hz = 0, clarity = 0;
        const bool ok = tunerReading (track->tuner.get(), hz, clarity) && hz > 20.0f && clarity > 0.5f;
        if (ok) { held = hz; heldFor = 12; }
        else if (heldFor > 0) --heldFor;
        const bool have = heldFor > 0 && held > 20.0f;
        auto noteArea = r.removeFromLeft (38.0f);
        float cents = 0;
        juce::String name = "--";
        if (have)
        {
            const double m = 69.0 + 12.0 * std::log2 (held / 440.0);
            const int note = (int) std::lround (m);
            cents = (float) ((m - note) * 100.0);
            name = juce::MidiMessage::getMidiNoteName (note, true, true, 4);
        }
        const bool inTune = have && std::abs (cents) < 5.0f;
        const auto good = juce::Colour (0xff3ee07a), off = cents > 0 ? juce::Colour (0xffff9f3a) : juce::Colour (0xffff5a4a);
        g.setColour (have ? (inTune ? good : theme::text) : theme::textDim);
        g.setFont (theme::font (12.5f, true));
        g.drawText (name, noteArea, juce::Justification::centred);
        // the scale: -50 .. +50 cents
        auto scale = r.reduced (4.0f, 3.0f);
        g.setColour (theme::textDim.withAlpha (0.5f));
        for (int c = -50; c <= 50; c += 10)
        {
            const float x = scale.getX() + scale.getWidth() * (c + 50) / 100.0f;
            const float h = c == 0 ? scale.getHeight() : scale.getHeight() * 0.4f;
            g.fillRect (x - 0.5f, scale.getCentreY() - h * 0.5f, c == 0 ? 1.5f : 1.0f, h);
        }
        if (have)
        {
            const float x = scale.getX() + scale.getWidth() * juce::jlimit (0.0f, 1.0f, (cents + 50.0f) / 100.0f);
            g.setColour ((inTune ? good : off).withAlpha (0.3f));
            g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, scale.getHeight() + 2).withCentre ({ x, scale.getCentreY() }), 3.0f);
            g.setColour (inTune ? good : off);
            g.fillRoundedRectangle (juce::Rectangle<float> (3.0f, scale.getHeight() + 2).withCentre ({ x, scale.getCentreY() }), 1.5f);
        }
    }
private:
    TrackPtr track;
    float held = 0;
    int heldFor = 0;
    void timerCallback() override { repaint(); }
};

class TimelineView::TrackHeader : public juce::Component
{
public:
    static constexpr int fxColumnWidth = 128;

    TrackHeader (TimelineView& o, TrackPtr t) : owner (o), track (std::move (t)), inserts (o.ctx, track->id, 17)
    {
        addAndMakeVisible (insertView);
        insertView.setViewedComponent (&inserts, false);
        insertView.setScrollBarsShown (true, false);
        insertView.setScrollBarThickness (5);

        for (auto* b : { &mute, &solo, &arm })
        {
            if (! track->isMaster && ! (b == &arm && track->isSubmix)) addAndMakeVisible (b);
            b->setClickingTogglesState (true);
        }
        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffb020));
        solo.setColour (juce::TextButton::buttonOnColourId, theme::accent2);
        arm.setColour  (juce::TextButton::buttonOnColourId, theme::record);
        mute.setTooltip ("Mute");
        solo.setTooltip ("Solo");

        if (track->type == Track::Type::Instrument)
        {
            addAndMakeVisible (instrumentPicker);
            instrumentPicker.setTooltip ("Click to open the instrument and shape its sound; the arrow chooses another instrument");
            instrumentPicker.onClick = [this]
            {
                // the name opens the instrument's panel, the arrow (or a right-click) picks another one
                const bool onArrow = instrumentPicker.getMouseXYRelative().x > instrumentPicker.getWidth() - 22
                                  || juce::ModifierKeys::currentModifiers.isPopupMenu();
                if (! onArrow && owner.ctx.openDevice) owner.ctx.openDevice (track->id, track->instrument, true);
                else devicemenus::showInstrumentMenu (owner.ctx, track->id, &instrumentPicker);
            };
        }

        addAndMakeVisible (autoButton);
        autoButton.setTooltip ("Automation: add a lane, or show / hide this track's lanes (right-click to add another)");
        autoButton.setName ("Automation");
        autoButton.onClick = [this]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu()) return;
            if (track->automation.empty()) { showAddLaneMenu (owner.ctx, track, &autoButton); return; }
            bool anyVisible = false;
            for (auto& l : track->automation) anyVisible = anyVisible || l.visible;
            {
                const juce::ScopedLock sl (owner.ctx.project.lock);
                for (auto& l : track->automation) l.visible = ! anyVisible;
            }
            owner.ctx.project.changed();
        };

        for (int i = 0; i < (int) track->automation.size(); ++i)
            if (track->automation[(size_t) i].visible)
                addAndMakeVisible (laneHeaders.add (new LaneHeader (owner, track, i)));
        if (! track->isMaster)
            for (int i = 1; i < juce::jlimit (1, 16, track->numLanes); ++i)
            {
                addAndMakeVisible (clipLaneHeaders.add (new ClipLaneHeader (owner, track, i)));
                clipLaneHeaders.getLast()->addMouseListener (this, false);   // its bottom edge resizes the track
            }

        mute.onClick = [this] { const juce::ScopedLock sl (owner.ctx.project.lock); track->mute = mute.getToggleState(); };
        solo.onClick = [this] { const juce::ScopedLock sl (owner.ctx.project.lock); track->solo = solo.getToggleState(); };
        arm.onClick  = [this] { const juce::ScopedLock sl (owner.ctx.project.lock); track->armed = arm.getToggleState(); };
        if (track->type == Track::Type::Audio && ! track->isSubmix)
        {
            addAndMakeVisible (monitorButton);
            addAndMakeVisible (tunerButton);
            addChildComponent (tunerStrip);
            monitorButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
            tunerButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3ee07a));
            monitorButton.setTooltip ("Monitor: hear the input live through this track");
            tunerButton.setTooltip ("Tuner: the volume bar shows the note you play");
            monitorButton.onClick = [this] { track->monitor = monitorButton.getToggleState(); };
            tunerButton.onClick = [this]
            {
                const bool on = tunerButton.getToggleState();
                if (on && track->tuner == nullptr)
                {
                    std::shared_ptr<juce::AudioProcessor> t (createBuiltinFx ("tuner").release());
                    if (t != nullptr)
                    {
                        owner.ctx.engine.prepareProcessor (*t);
                        const juce::ScopedLock sl (owner.ctx.project.lock);
                        track->tuner = t;
                    }
                }
                track->tunerOn = on;
                showTuner (on);
            };
            addAndMakeVisible (armMenu);
            armMenu.setColour (juce::TextButton::textColourOffId, theme::text);
            armMenu.setConnectedEdges (juce::Button::ConnectedOnLeft);
            armMenu.onClick = [this] { showRecordMenu(); };
            arm.setConnectedEdges (juce::Button::ConnectedOnRight);
            arm.addMouseListener (this, false);   // right-click on R opens the menu too
            updateArmTooltip();
        }

        addAndMakeVisible (volume);
        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRange (0.0, 1.5);
        volume.setDoubleClickReturnValue (true, 0.8);
        volume.onValueChange = [this]
        {
            const juce::ScopedLock sl (owner.ctx.project.lock);
            if (track->isMaster) owner.ctx.project.masterVolume = (float) volume.getValue();
            else track->volume = (float) volume.getValue();
        };
        volume.setTooltip ("Volume");

        if (! track->isMaster) addAndMakeVisible (pan);
        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setScrollWheelEnabled (false);      // scrolling the tracks past it mustn't turn it: only a drag does
        volume.setScrollWheelEnabled (false);   // likewise the volume
        pan.setRange (-1.0, 1.0);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setPopupDisplayEnabled (true, true, nullptr);
        pan.textFromValueFunction = [] (double v)
        {
            const int p = juce::roundToInt (std::abs (v) * 100.0);
            return p == 0 ? juce::String ("Centre") : juce::String (p) + (v < 0 ? " L" : " R");
        };
        pan.onValueChange = [this] { const juce::ScopedLock sl (owner.ctx.project.lock); track->pan = (float) pan.getValue(); };
        pan.setTooltip ("Pan (double-click to centre)");

        sync();
    }

    void sync()
    {
        mute.setToggleState (track->mute, juce::dontSendNotification);
        solo.setToggleState (track->solo, juce::dontSendNotification);
        arm.setToggleState (track->armed, juce::dontSendNotification);
        // muted, or not soloed while another track is: the whole header fades back
        if (const float a = owner.ctx.project.isHeard (*track) ? 1.0f : 0.38f; std::abs (getAlpha() - a) > 0.01f) setAlpha (a);
        monitorButton.setToggleState (track->monitor.load(), juce::dontSendNotification);
        if (tunerButton.getToggleState() != track->tunerOn.load())
        {
            tunerButton.setToggleState (track->tunerOn.load(), juce::dontSendNotification);
            showTuner (track->tunerOn.load());
        }
        // when automation is driving them, the controls follow it
        const float av = track->autoVolume.load(), ap = track->autoPan.load();
        if (! volume.isMouseButtonDown())
            volume.setValue (av >= 0 ? av : track->isMaster ? owner.ctx.project.masterVolume : track->volume, juce::dontSendNotification);
        if (! pan.isMouseButtonDown())
            pan.setValue (ap >= -1.0f ? ap : track->pan, juce::dontSendNotification);
        if (track->type == Track::Type::Instrument)
        {
            const auto name = AppContext::instrumentName (*track);
            if (name != instrumentPicker.text) { instrumentPicker.text = name; instrumentPicker.repaint(); }
        }
        const bool hasLanes = ! track->automation.empty();
        bool anyOpen = false;
        for (auto& l : track->automation) anyOpen = anyOpen || l.visible;
        if (autoButton.hasLanes != hasLanes || autoButton.open != anyOpen) { autoButton.hasLanes = hasLanes; autoButton.open = anyOpen; autoButton.repaint(); }
        for (auto* lh : laneHeaders) lh->repaint();
    }

    void resized() override
    {
        auto all = getLocalBounds();
        auto mainArea = all.removeFromTop (rowH());
        for (auto* ch : clipLaneHeaders) ch->setBounds (all.removeFromTop (rowH()));
        for (auto* lh : laneHeaders) lh->setBounds (all.removeFromTop (laneHeight));

        // effects column on the right
        auto fxArea = mainArea.removeFromRight (fxColumnWidth).reduced (6, 5).withTrimmedRight (4);
        insertView.setBounds (fxArea);
        inserts.setSize (fxArea.getWidth() - (inserts.getIdealHeight() > fxArea.getHeight() ? 6 : 0), inserts.getIdealHeight());

        // row 1: the name (painted); row 2: instrument + M S A R; row 3: a long volume bar with its dB and pan beside it,
        // reaching across to the effects column. A short track puts the buttons beside the name, and drops
        // what doesn't fit (the volume, then the instrument; they're in the mixer too).
        auto r = mainArea.reduced (10, juce::jmin (6, (rowH() - 22) / 2)).withTrimmedLeft (6);
        const bool compact = rowH() < Track::defaultHeight - 4;
        juce::Rectangle<int> row;
        if (compact)
        {
            row = r.removeFromTop (22);
            if (r.getHeight() >= 18) { r.removeFromTop (juce::jmax (0, r.getHeight() - 20) / 2); }
        }
        else
        {
            r.removeFromTop (22);
            row = r.removeFromTop (22);
            r.removeFromTop (3);
        }
        auto mixRow = r.removeFromTop (20);
        const bool showMix = mixRow.getHeight() >= 16;
        volume.setVisible (showMix && ! track->tunerOn.load());
        pan.setVisible (showMix && ! track->isMaster);
        instrumentPicker.setVisible (! compact && track->type == Track::Type::Instrument);
        if (! showMix) mixRow = {};
        if (track->isMaster)
        {
            autoButton.setBounds (row.removeFromRight (24));
            row.removeFromRight (6);
        }
        else
        {
            if (track->type == Track::Type::Audio && ! track->isSubmix) { armMenu.setBounds (row.removeFromRight (14)); row.removeFromRight (1); }
            if (! track->isSubmix) { arm.setBounds (row.removeFromRight (24)); row.removeFromRight (3); }
            autoButton.setBounds (row.removeFromRight (24)); row.removeFromRight (3);   // between S and R
        }
        solo.setBounds (row.removeFromRight (24)); row.removeFromRight (3);
        mute.setBounds (row.removeFromRight (24)); row.removeFromRight (3);
        if (track->type == Track::Type::Audio && ! track->isSubmix)
        {
            monitorButton.setBounds (row.removeFromRight (24)); row.removeFromRight (3);
            tunerButton.setBounds (row.removeFromRight (24));
        }
        row.removeFromRight (3);
        nameRight = compact ? row.getRight() : getWidth();
        if (track->type == Track::Type::Instrument && ! compact)
            instrumentPicker.setBounds (row.reduced (0, 2));
        if (! mixRow.isEmpty())
        {
            pan.setBounds (mixRow.removeFromRight (24).expanded (0, 3));
            mixRow.removeFromRight (4);
            dbArea = mixRow.removeFromRight (50);
            mixRow.removeFromRight (2);
        }
        else dbArea = {};
        volume.setBounds (mixRow);
        tunerStrip.setBounds (mixRow.expanded (0, 1));
    }

    // the tuner takes the volume bar's place while it's on
    void showTuner (bool on)
    {
        volume.setVisible (! on && ! dbArea.isEmpty());
        tunerStrip.setVisible (on);
    }

    int rowH() const { return juce::jlimit (Track::minHeight, Track::maxHeight, track->height); }
    juce::Rectangle<int> dbArea;
    int nameRight = 100000;

    void paint (juce::Graphics& g) override
    {
        const bool selected = owner.ctx.isTrackSelected (track->id);
        const auto mainArea = getLocalBounds().removeFromTop (rowH());
        g.setColour (selected ? theme::panelHi : theme::panel);
        g.fillRect (mainArea);
        if (theme::style != theme::Style::Studio)
        {
            g.setColour (theme::bg);
            g.fillRect (mainArea);
            theme::surface (g, mainArea.toFloat().reduced (2.0f, 1.5f).withTrimmedLeft (3.0f), selected ? theme::panelHi : theme::panel, true, selected);
        }
        g.setColour (track->colour);
        g.fillRect (0, 0, overGrip ? 9 : 5, rowH());
        // a track inside a submix: the submix's colour runs down its left edge, and it sits indented
        const auto sub = owner.ctx.project.submixOf (*track);
        if (sub != nullptr)
        {
            g.setColour (sub->colour.withAlpha (0.35f));
            g.fillRect (overGrip ? 9 : 5, 0, 9, rowH());
        }
        if (overGrip)
        {
            // grip: drag to move the track, click to change its colour
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 2; ++col)
                    g.fillEllipse (2.0f + col * 3.5f, rowH() * 0.5f - 6.0f + row * 5.0f, 2.2f, 2.2f);
        }

        // divider before the effects column
        g.setColour (theme::bg.withAlpha (0.6f));
        g.drawVerticalLine (getWidth() - fxColumnWidth, 6.0f, (float) rowH() - 6.0f);

        auto r = mainArea.withTrimmedRight (fxColumnWidth).reduced (10, juce::jmin (6, (rowH() - 22) / 2)).withTrimmedLeft (sub != nullptr ? 14 : 6);
        auto top = r.removeFromTop (20).withTrimmedRight (4);
        if (nameRight < top.getRight()) top.setRight (juce::jmax (top.getX() + 30, nameRight - 6));

        // type icon
        auto icon = top.removeFromLeft (16).toFloat().withSizeKeepingCentre (14, 12);
        g.setColour (theme::textDim);
        if (track->isReturn)
        {
            // an arrow coming back
            juce::Path p;
            p.startNewSubPath (icon.getX(), icon.getY() + 2);
            p.lineTo (icon.getRight() - 3, icon.getY() + 2);
            p.quadraticTo (icon.getRight(), icon.getCentreY(), icon.getRight() - 3, icon.getBottom() - 2);
            p.lineTo (icon.getX() + 3, icon.getBottom() - 2);
            g.strokePath (p, juce::PathStrokeType (1.4f));
            g.fillPath ([&] { juce::Path a; a.addTriangle (icon.getX(), icon.getBottom() - 2, icon.getX() + 4, icon.getBottom() - 5, icon.getX() + 4, icon.getBottom() + 1); return a; }());
            int n = 0;
            for (auto& t : owner.ctx.project.tracks) if (owner.ctx.project.findSend (*t, track->id) != nullptr) ++n;
            g.setFont (theme::font (10.5f, true));
            g.drawText ("RETURN  " + juce::String::fromUTF8 ("\xc2\xb7") + "  " + juce::String (n) + (n == 1 ? " track sends" : " tracks send"),
                        r.getX(), r.getY() + 3, r.getWidth() - 90, 18, juce::Justification::centredLeft);
        }
        else if (track->isSubmix)
        {
            // three lines joining into one
            juce::Path p;
            for (int k = 0; k < 3; ++k) { p.startNewSubPath (icon.getX(), icon.getY() + 1 + k * 5.0f); p.lineTo (icon.getCentreX(), icon.getCentreY()); }
            p.lineTo (icon.getRight(), icon.getCentreY());
            g.strokePath (p, juce::PathStrokeType (1.4f));
            int n = 0;
            for (auto& t : owner.ctx.project.tracks) if (t->submixId == track->id && ! t->isSubmix) ++n;
            g.setFont (theme::font (10.5f, true));
            g.drawText ("SUBMIX  " + juce::String::fromUTF8 ("\xc2\xb7") + "  " + juce::String (n) + (n == 1 ? " track" : " tracks"),
                        r.getX(), r.getY() + 3, r.getWidth() - 90, 18, juce::Justification::centredLeft);
        }
        else if (track->type == Track::Type::Instrument)
        {
            g.drawRoundedRectangle (icon, 2, 1.2f);
            for (int k = 1; k < 4; ++k)
                g.fillRect (icon.getX() + k * icon.getWidth() / 4 - 0.6f, icon.getY(), 1.2f, icon.getHeight() * 0.6f);
        }
        else
        {
            for (int k = 0; k < 5; ++k)
            {
                const float h = icon.getHeight() * (k % 2 ? 0.9f : 0.5f);
                g.fillRect (icon.getX() + k * 3.0f, icon.getCentreY() - h / 2, 1.6f, h);
            }
        }
        top.removeFromLeft (6);
        g.setColour (theme::text);
        g.setFont (theme::font (14.0f, true));
        g.drawText (track->name, top, juce::Justification::centredLeft, true);


        // meter
        auto m = mainArea.withLeft (mainArea.getRight() - 6).reduced (1, 8);
        g.setColour (theme::bg);
        g.fillRect (m);
        const float level = juce::jlimit (0.0f, 1.0f, juce::jmax (track->meterL.load(), track->meterR.load()));
        const int h = (int) (m.getHeight() * std::sqrt (level));
        g.setColour (level > 0.95f ? theme::record : theme::accent2);
        g.fillRect (m.withTop (m.getBottom() - h));

        // the volume in dB, beside its bar
        if (! dbArea.isEmpty() && volume.isVisible())
        {
            const double v = volume.getValue();
            g.setColour (track->autoVolume.load() >= 0 ? theme::accent : theme::textDim);
            g.setFont (theme::font (11.0f, true));
            g.drawText (v <= 0.0001 ? juce::String::fromUTF8 ("-\xe2\x88\x9e dB") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB",
                        dbArea, juce::Justification::centredRight, false);
        }

        g.setColour (theme::bg);
        g.drawHorizontalLine (rowH() - 1, 0, (float) getWidth());
        // the bottom edge can be dragged: a faint grip shows it on hover
        if (overResize)
        {
            g.setColour (theme::accent.withAlpha (0.7f));
            g.fillRect (getWidth() / 2 - 18, owner.clipRowHeight (rowIndex()) - 3, 36, 2);
        }
    }

    int rowIndex() const { for (int i = 0; i < owner.numRows(); ++i) if (owner.rowTrack (i) == track) return i; return -1; }

    bool onResizeEdge (const juce::MouseEvent& e)
    {
        const int y = e.getEventRelativeTo (this).y, edge = owner.clipRowHeight (rowIndex());
        return y >= edge - 4 && y <= edge + 1;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        resizing = false;
        if (! e.mods.isPopupMenu() && (e.eventComponent == this || clipLaneHeaders.contains (dynamic_cast<ClipLaneHeader*> (e.eventComponent)))
            && onResizeEdge (e))
        {
            resizing = true;
            owner.beginRowResize (rowIndex());
            return;
        }
        if (e.eventComponent != this && clipLaneHeaders.contains (dynamic_cast<ClipLaneHeader*> (e.eventComponent))) return;
        if (e.eventComponent == &arm)
        {
            if (e.mods.isPopupMenu()) showRecordMenu();
            return;
        }
        if (e.eventComponent == &autoButton || e.originalComponent == &autoButton)
        {
            if (e.mods.isPopupMenu()) showAddLaneMenu (owner.ctx, track, &autoButton);
            return;
        }
        if (track->isMaster)
        {
            if (! e.mods.isPopupMenu()) return;
            juce::PopupMenu menu;
            menu.addItem ("Add automation lane...", [this] { showAddLaneMenu (owner.ctx, track, &autoButton); });
            menu.addItem ("Add master effect...", [this] { devicemenus::showAddEffectMenu (owner.ctx, -1, &insertView); });
            menu.addSeparator();
            menu.addItem ("Hide master track", [&o = owner] { o.ctx.project.beginEdit(); o.ctx.project.showMaster = false; o.ctx.project.changed(); });
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
            return;
        }
        // Shift+click: the tracks from the selected one to this one; Cmd/Ctrl+click: add or take away this one;
        // a right-click on a selected track keeps the selection, so the menu acts on all of them
        auto& ctx = owner.ctx;
        if (e.mods.isPopupMenu()) { if (! ctx.isTrackSelected (track->id)) ctx.selectTrack (track->id); }
        else if (e.mods.isShiftDown()) ctx.selectTrackRange (track->id);
        else if (e.mods.isCommandDown()) ctx.toggleTrackSelection (track->id);
        else if (! (ctx.isTrackSelected (track->id) && ctx.getSelectedTracks().size() > 1)) ctx.selectTrack (track->id);
        else pendingSingleSelect = true;   // a plain click on one of several: they stay selected if it becomes a drag
        owner.ctx.clearClipSelection();   // so Cmd+D copies the track
        owner.ctx.trackPicked = ! e.mods.isPopupMenu();
        juce::Component::beginDragAutoRepeat (40);
        owner.repaint();
        if (e.mods.isPopupMenu())
        {
            const auto many = ctx.getSelectedTracks();
            if (many.size() > 1)
            {
                juce::PopupMenu menu;
                const auto n = juce::String ((int) many.size());
                menu.addItem ("Duplicate " + n + " tracks", [&o = owner] { o.duplicateSelectedTracks(); });
                menu.addItem ("Mute " + n + " tracks", [&o = owner, many]
                {
                    const juce::ScopedLock sl (o.ctx.project.lock);
                    bool allMuted = true;
                    for (int id : many) if (auto t = o.ctx.project.findTrack (id)) allMuted = allMuted && t->mute;
                    for (int id : many) if (auto t = o.ctx.project.findTrack (id)) t->mute = ! allMuted;
                });
                menu.addSeparator();
                menu.addItem ("Delete " + n + " tracks", [&o = owner] { o.deleteSelectedTracks(); });
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
                return;
            }
            juce::PopupMenu menu;
            menu.addItem ("Rename...", [this] { if (owner.ctx.renameTrack) owner.ctx.renameTrack (track->id); });
            menu.addItem ("Colour...", [this] { trackcolours::show (owner.ctx, track->id, getScreenBounds().removeFromLeft (14).withHeight (rowH())); });
            if (track->type == Track::Type::Instrument)
                menu.addItem ("Choose instrument...", [this] { devicemenus::showInstrumentMenu (owner.ctx, track->id, this); });
            menu.addItem ("Show in mixer", [this] { if (owner.ctx.showInMixer) owner.ctx.showInMixer (track->id); });
            menu.addItem ("Add automation lane...", [this] { showAddLaneMenu (owner.ctx, track, &autoButton); });
            menu.addItem ("Add effect...", [this] { devicemenus::showAddEffectMenu (owner.ctx, track->id, &insertView,
                                                       [this, id = track->id] (FxPtr s) { if (owner.ctx.openDevice) owner.ctx.openDevice (id, s, false); }); });
            menu.addSeparator();
            {
                int index = -1;
                const int n = (int) owner.ctx.project.tracks.size();
                for (int i = 0; i < n; ++i) if (owner.ctx.project.tracks[(size_t) i] == track) index = i;
                auto move = [&o = owner, id = track->id] (int to) { o.ctx.project.beginEdit(); o.ctx.project.moveTrack (id, to); };
                menu.addItem (itemWithKey ("Move up", juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::altModifier, 0).getTextDescriptionWithIcons(),
                                           index > 0, [move, index] { move (index - 1); }));
                menu.addItem (itemWithKey ("Move down", juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::altModifier, 0).getTextDescriptionWithIcons(),
                                           index >= 0 && index < n - 1, [move, index] { move (index + 1); }));
            }
            if (! track->isSubmix)
            {
                juce::PopupMenu sends;
                sends.addItem ("None (straight to the master)", true, track->submixId == 0, [&o = owner, id = track->id]
                               { o.ctx.project.beginEdit(); o.ctx.project.setSubmix (id, 0); });
                for (auto& t : owner.ctx.project.tracks)
                    if (t->isGroup())
                        sends.addItem (t->name, true, track->submixId == t->id, [&o = owner, id = track->id, sid = t->id]
                                       { o.ctx.project.beginEdit(); o.ctx.project.setSubmix (id, sid); });
                sends.addSeparator();
                sends.addItem ("New submix with this track", [&o = owner, id = track->id]
                {
                    auto& p = o.ctx.project;
                    p.beginEdit();
                    int index = -1;
                    for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i]->id == id) index = i;
                    auto sub = p.addSubmix ({}, index);
                    p.setSubmix (id, sub->id);
                });
                menu.addSubMenu ("Send to submix", sends);
            }
            if (! track->isReturn && ! track->isMaster)
                menu.addSubMenu ("Sends (reverb, delay...)", sends::menuFor (owner.ctx, track));
            menu.addItem (itemWithKey ("Add lane", "K", track->numLanes < 16 && ! track->isSubmix, [&o = owner, id = track->id] { o.addClipLane (id); }));
            menu.addItem (itemWithKey ("Duplicate track", juce::KeyPress ('d', juce::ModifierKeys::commandModifier, 0).getTextDescriptionWithIcons(), true,
                                       [&o = owner, id = track->id] { o.duplicateTrack (id); }));
            menu.addSeparator();
            juce::PopupMenu::Item delTrack ("Delete track");
            delTrack.shortcutKeyDescription = juce::KeyPress (juce::KeyPress::deleteKey).getTextDescriptionWithIcons();
            delTrack.action = [&o = owner, id = track->id] { o.deleteTrack (id); };
            menu.addItem (delTrack);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        }
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (! track->isMaster && owner.ctx.renameTrack) owner.ctx.renameTrack (track->id);
    }

    // drag the header: move the track; with Option (Alt) held, drop a copy there instead
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (resizing) { owner.dragRowResize (e.getDistanceFromDragStartY()); return; }
        if (e.eventComponent != this) return;
        if (track->isMaster || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6) return;
        pendingSingleSelect = false;
        // dragged up or down past the view: it scrolls, so the track can go anywhere
        owner.autoScrollWhileDragging (owner.toLanes (this, e.getPosition()), false);
        draggingTrack = true;
        copying = e.mods.isAltDown();
        setMouseCursor (copying ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
        owner.trackDropLine = dropIndexFor (e);
        owner.repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool edge = (e.eventComponent == this || clipLaneHeaders.contains (dynamic_cast<ClipLaneHeader*> (e.eventComponent))) && onResizeEdge (e);
        if (edge != overResize) { overResize = edge; repaint(); }
        if (edge) { e.eventComponent->setMouseCursor (juce::MouseCursor::UpDownResizeCursor); return; }
        if (e.eventComponent != this) { e.eventComponent->setMouseCursor (juce::MouseCursor::NormalCursor); return; }
        const bool grip = ! track->isMaster && e.x < gripWidth && e.y < rowH();
        if (grip != overGrip) { overGrip = grip; repaint(); }
        setMouseCursor (overGrip ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (overGrip || overResize) { overGrip = overResize = false; repaint(); }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (resizing) { resizing = false; owner.endRowResize(); return; }
        if (e.eventComponent != this) return;
        if (pendingSingleSelect) { pendingSingleSelect = false; owner.ctx.selectTrack (track->id); owner.repaint(); }
        // a click (no drag) on the colour bar: choose the track's colour
        if (! draggingTrack && ! e.mods.isPopupMenu() && ! track->isMaster
            && e.mouseDownPosition.x < gripWidth && e.mouseDownPosition.y < rowH() && e.getDistanceFromDragStart() < 4)
        {
            trackcolours::show (owner.ctx, track->id, getScreenBounds().removeFromLeft (gripWidth).withHeight (rowH()));
            return;
        }
        if (! draggingTrack) return;
        draggingTrack = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        const int at = owner.trackDropLine;
        owner.trackDropLine = -1;
        owner.repaint();
        if (at < 0) return;
        if (e.mods.isAltDown() || copying)
        {
            juce::MessageManager::callAsync ([&o = owner, id = track->id, at] { o.duplicateTrack (id, at); });
            return;
        }
        // several tracks selected: they all move there, in their order
        if (owner.ctx.isTrackSelected (track->id) && owner.ctx.getSelectedTracks().size() > 1)
        {
            juce::MessageManager::callAsync ([&o = owner, at] { o.moveSelectedTracks (at); });
            return;
        }
        int from = -1;
        for (int i = 0; i < (int) owner.ctx.project.tracks.size(); ++i) if (owner.ctx.project.tracks[(size_t) i] == track) from = i;
        if (from < 0 || at == from || at == from + 1) return;
        juce::MessageManager::callAsync ([&o = owner, id = track->id, to = at > from ? at - 1 : at]
        {
            o.ctx.project.beginEdit();
            o.ctx.project.moveTrack (id, to);
        });
    }

    // the gap between tracks nearest the mouse: 0 = above the first, n = below the last
    int dropIndexFor (const juce::MouseEvent& e) const
    {
        const int y = e.getEventRelativeTo (&owner).y - rulerHeight + owner.scrollY;
        const int n = (int) owner.ctx.project.tracks.size();
        for (int i = 0; i < n; ++i)
            if (y < owner.trackTop (i) + owner.trackFullHeight (i) / 2) return i;
        return n;
    }

    bool draggingTrack = false, copying = false, overGrip = false, overResize = false, resizing = false, pendingSingleSelect = false;
    static constexpr int gripWidth = 14;

    TimelineView& owner;
    TrackPtr track;
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" };
    juce::TextButton armMenu { juce::String::fromUTF8 ("\xe2\x96\xbe") };   // audio tracks: record in mono or stereo, from which input
    IconToggle monitorButton { IconToggle::Icon::Headphones }, tunerButton { IconToggle::Icon::Fork };   // audio tracks: hear the input, tune
    TrackTunerStrip tunerStrip { track };

    void showRecordMenu()
    {
        if (track->type != Track::Type::Audio) return;
        const auto names = owner.ctx.engine.getAudioInputNames();
        juce::PopupMenu m;
        m.addSectionHeader ("RECORD IN");
        const bool hasInput = track->audioInput >= 0;
        m.addItem (1, "Stereo", names.size() > 1, hasInput && track->audioInputStereo);
        m.addItem (2, "Mono", names.size() > 0, hasInput && ! track->audioInputStereo);
        if (names.isEmpty())
            m.addItem (3, "No audio inputs found (check Audio setup)", false);
        if (names.size() > 1)
        {
            m.addSectionHeader ("STEREO INPUT");
            for (int i = 0; i + 1 < names.size(); i += 2)
                m.addItem (200 + i, "In " + juce::String (i + 1) + "+" + juce::String (i + 2) + "   (" + names[i] + " / " + names[i + 1] + ")",
                           true, track->audioInput == i && track->audioInputStereo);
        }
        if (names.size() > 0)
        {
            m.addSectionHeader ("MONO INPUT");
            for (int i = 0; i < names.size(); ++i)
                m.addItem (100 + i, "In " + juce::String (i + 1) + "   (" + names[i] + ")", true, track->audioInput == i && ! track->audioInputStereo);
        }
        m.addSeparator();
        m.addItem (4, "No input", true, track->audioInput < 0);

        juce::Component::SafePointer<TrackHeader> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&armMenu), [sp, n = names.size()] (int id)
        {
            if (sp == nullptr || id == 0) return;
            auto& t = *sp->track;
            auto& p = sp->owner.ctx.project;
            p.beginEdit();
            {
                const juce::ScopedLock sl (p.lock);
                if (id == 1)        { t.audioInputStereo = true;  t.audioInput = juce::jmax (0, t.audioInput) & ~1; if (t.audioInput + 1 >= n) t.audioInput = 0; }
                else if (id == 2)   { t.audioInputStereo = false; t.audioInput = juce::jmax (0, t.audioInput); }
                else if (id == 4)   t.audioInput = -1;
                else if (id >= 200) { t.audioInput = id - 200; t.audioInputStereo = true; }
                else if (id >= 100) { t.audioInput = id - 100; t.audioInputStereo = false; }
            }
            p.dirty = true;
            p.changed();
            sp->updateArmTooltip();
        });
    }

    void updateArmTooltip()
    {
        if (track->type != Track::Type::Audio) return;
        juce::String in = track->audioInput < 0 ? juce::String ("no input")
                        : track->audioInputStereo ? "In " + juce::String (track->audioInput + 1) + "+" + juce::String (track->audioInput + 2) + " (stereo)"
                                                  : "In " + juce::String (track->audioInput + 1) + " (mono)";
        juce::ignoreUnused (in);
        arm.setTooltip ({});   // no hover text: the arrow (or right-click) shows the input
        armMenu.setTooltip ({});
    }

    // "Automation" with a little envelope curve; lit when the track has lanes
    struct AutoButton : juce::Button
    {
        AutoButton() : juce::Button ("Automation") {}
        bool hasLanes = false, open = false;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            if (open || over || down)
            {
                g.setColour (open ? theme::accent.withAlpha (0.2f) : theme::text.withAlpha (down ? 0.1f : 0.06f));
                g.fillRoundedRectangle (r, 4.0f);
            }
            const auto c = hasLanes ? theme::accent : over ? theme::text : theme::textDim;
            g.setColour (c);
            auto icon = r.withSizeKeepingCentre (14.0f, 11.0f);
            juce::Path curve;
            curve.startNewSubPath (icon.getX(), icon.getBottom());
            curve.lineTo (icon.getX() + icon.getWidth() * 0.35f, icon.getY() + icon.getHeight() * 0.25f);
            curve.lineTo (icon.getX() + icon.getWidth() * 0.65f, icon.getY() + icon.getHeight() * 0.6f);
            curve.lineTo (icon.getRight(), icon.getY());
            g.strokePath (curve, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (auto pt : { juce::Point<float> (icon.getX() + icon.getWidth() * 0.35f, icon.getY() + icon.getHeight() * 0.25f),
                             juce::Point<float> (icon.getX() + icon.getWidth() * 0.65f, icon.getY() + icon.getHeight() * 0.6f) })
                g.fillEllipse (pt.x - 2, pt.y - 2, 4, 4);
        }
    } autoButton;
    juce::OwnedArray<LaneHeader> laneHeaders;
    juce::OwnedArray<ClipLaneHeader> clipLaneHeaders;
    juce::Viewport insertView;
    InsertList inserts;
    HandleSlider volume;   // moves only when its handle is grabbed
    juce::Slider pan;

    // the instrument's name as a pill with an arrow; click to choose another
    struct InstrumentPicker : juce::Button
    {
        InstrumentPicker() : juce::Button ("instrument") {}
        juce::String text;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (down ? theme::accent.withAlpha (0.35f) : over ? theme::grid.brighter (0.25f) : theme::grid);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (over ? theme::text : theme::textDim);
            g.setFont (theme::font (11.5f, true));
            g.drawText (text, r.withTrimmedLeft (8).withTrimmedRight (18), juce::Justification::centredLeft, true);
            juce::Path arrow;
            const float cx = r.getRight() - 10, cy = r.getCentreY();
            arrow.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
            g.fillPath (arrow);
        }
    } instrumentPicker;
};

// =============================================================================
//  Lanes: grid, clips, playhead. Handles moving / resizing / creating clips.
// =============================================================================
class TimelineView::Lanes : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Lanes (TimelineView& o) : owner (o)
    {
        // takes the keys when clicked (selected automation points, a selected part); what it doesn't use goes on up
        setWantsKeyboardFocus (true);
    }

    void paint (juce::Graphics& g) override
    {
        auto& p = owner.ctx.project;
        g.fillAll (theme::lane);

        const int numTracks = (int) p.tracks.size();
        const int numRows = owner.numRows();
        for (int i = 0; i < numRows; ++i)
        {
            const int y = owner.trackTop (i) - owner.scrollY;
            if (y + owner.trackFullHeight (i) < 0 || y > getHeight()) continue;
            auto rt = owner.rowTrack (i);
            const bool sel = owner.ctx.isTrackSelected (rt->id);
            g.setColour (rt->isMaster ? theme::accent.withAlpha (0.06f).overlaidWith (theme::lane) : sel ? theme::laneAlt.brighter (0.04f) : (i % 2 ? theme::laneAlt : theme::lane));
            const int clipRows = owner.clipRowHeight (i);
            g.fillRect (0, y, getWidth(), clipRows);
            if (rt->isReturn)
            {
                g.setColour (rt->colour.withAlpha (0.08f));
                g.fillRect (0, y, getWidth(), clipRows);
                juce::StringArray names;
                for (auto& t : p.tracks)
                    if (auto* s = p.findSend (*t, rt->id)) names.add (t->name + " " + sends::levelText (s->level) + (s->preFader ? " pre" : ""));
                g.setColour (theme::textDim.withAlpha (0.8f));
                g.setFont (theme::font (12.0f));
                g.drawText (names.isEmpty() ? juce::String ("No sends yet: right-click a track > Sends, or use SENDS in the mixer")
                                            : "Sent here: " + names.joinIntoString (", "),
                            12, y + 8, juce::jmax (200, getWidth() - 24), 18, juce::Justification::centredLeft, true);
            }
            else if (rt->isSubmix)
            {
                // a submix has no clips: a tint in its colour, and what plays into it
                g.setColour (rt->colour.withAlpha (0.08f));
                g.fillRect (0, y, getWidth(), clipRows);
                juce::StringArray names;
                for (auto& t : p.tracks) if (t->submixId == rt->id && ! t->isSubmix) names.add (t->name);
                g.setColour (theme::textDim.withAlpha (0.8f));
                g.setFont (theme::font (12.0f));
                g.drawText (names.isEmpty() ? juce::String ("Empty submix: drag tracks right under it, or right-click a track > Send to submix")
                                            : "Mixing: " + names.joinIntoString (", "),
                            12 - (int) 0, y + 8, juce::jmax (200, getWidth() - 24), 18, juce::Justification::centredLeft, true);
            }
            else if (auto sub = p.submixOf (*rt))
            {
                g.setColour (sub->colour.withAlpha (0.05f));
                g.fillRect (0, y, getWidth(), clipRows);
            }
            // extra clip lanes: a faint line between them; a muted lane is shaded
            for (int ln = 1; ln < owner.numClipLanes (i); ++ln)
            {
                const int ly = y + ln * owner.laneH (i);
                if (rt->laneMuted (ln)) { g.setColour (theme::bg.withAlpha (0.45f)); g.fillRect (0, ly, getWidth(), owner.laneH (i)); }
                g.setColour (theme::grid.withAlpha (0.7f));
                for (int x = 0; x < getWidth(); x += 8) g.drawHorizontalLine (ly, (float) x, (float) x + 4);
            }
            g.setColour (theme::bg.brighter (0.02f));   // automation lanes are darker
            g.fillRect (0, y + clipRows, getWidth(), owner.trackFullHeight (i) - clipRows);
        }

        // loop region
        if (p.loopEnabled)
        {
            const float lx0 = owner.beatToX (p.loopStart), lx1 = owner.beatToX (p.loopEnd);
            g.setColour (theme::accent2.withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (lx0, 0, lx1 - lx0, (float) getHeight()));
            g.setColour (theme::accent2.withAlpha (0.45f));
            g.drawVerticalLine ((int) lx0, 0, (float) getHeight());
            g.drawVerticalLine ((int) lx1, 0, (float) getHeight());
        }

        // grid
        const double first = std::floor (owner.xToBeat (0)), last = owner.xToBeat ((float) getWidth()) + 1;
        const double snap = owner.getGridStep();
        double step = juce::jmax (snap, 1.0 / 64.0);
        while (step * owner.pixelsPerBeat < 6.0) step *= 2.0;
        auto on = [] (double v, double unit) { const double q = v / unit; return std::abs (q - std::round (q)) < 1.0e-6; };
        const double b0 = std::ceil (juce::jmax (0.0, first) / step - 1.0e-9) * step;
        for (int k = 0; ; ++k)
        {
            const double b = b0 + k * step;   // counted, not added up, so triplet lines stay exact
            if (b > last) break;
            const float x = owner.beatToX (b);
            const bool bar = on (b, (double) p.beatsPerBar);
            const bool beat = on (b, 1.0);
            if (! bar && ! beat && owner.pixelsPerBeat < 60) continue;
            g.setColour (bar ? theme::gridBar : beat ? theme::grid : theme::grid.withAlpha (0.45f));
            g.drawVerticalLine ((int) x, 0, (float) getHeight());
        }
        // markers and tempo changes, faintly through the lanes
        for (auto& m : p.markers)
        {
            const float x = owner.beatToX (m.beat);
            if (x < 0 || x > getWidth()) continue;
            g.setColour (m.colour.withAlpha (0.35f));
            g.fillRect (x, 0.0f, 1.0f, (float) getHeight());
        }
        for (auto& c : p.tempoChanges)
        {
            const float x = owner.beatToX (c.beat);
            if (x < 0 || x > getWidth()) continue;
            g.setColour (theme::accent2.withAlpha (0.3f));
            for (float y = 0; y < getHeight(); y += 8.0f) g.fillRect (x, y, 1.0f, 4.0f);
        }

        for (int i = 0; i < numRows; ++i)
        {
            g.setColour (theme::bg);
            g.drawHorizontalLine (owner.trackTop (i) + owner.trackFullHeight (i) - owner.scrollY - 1, 0, (float) getWidth());
        }

        // clips
        for (int i = 0; i < numTracks; ++i)
        {
            auto& t = *p.tracks[(size_t) i];
            const int y = owner.trackTop (i) - owner.scrollY;
            if (y + owner.trackFullHeight (i) < 0 || y > getHeight()) continue;
            // a track you can't hear (muted, or not soloed while another is): its clips fade back
            const bool heard = p.isHeard (t);
            if (! heard) g.beginTransparencyLayer (0.3f);
            for (auto& c : t.clips)
                drawClip (g, t, *c, getClipBounds (i, *c));
            if (! heard) g.endTransparencyLayer();
            drawAutomation (g, i);
        }
        if (p.showMaster)
        {
            const int y = owner.trackTop (numTracks) - owner.scrollY;
            g.setColour (theme::accent.withAlpha (0.35f));
            g.setFont (theme::font (11.0f, true));
            g.drawText ("MASTER  -  volume and master effect automation", 10, y, 400, owner.laneH (numTracks), juce::Justification::centredLeft);
            drawAutomation (g, numTracks);
        }

        // the highlighted area (drag on an empty part of the lanes) and the selection box
        if (owner.ctx.hasPartSelection())
        {
            // a part of the clips on these tracks
            const float rx0 = owner.beatToX (owner.ctx.rangeStart), rx1 = owner.beatToX (owner.ctx.rangeEnd);
            for (int i = 0; i < (int) p.tracks.size(); ++i)
            {
                const auto& t = p.tracks[(size_t) i];
                if (std::find (owner.ctx.rangeTracks.begin(), owner.ctx.rangeTracks.end(), t->id) == owner.ctx.rangeTracks.end()) continue;
                auto r = juce::Rectangle<float> (rx0, (float) (owner.trackTop (i) - owner.scrollY), rx1 - rx0, (float) owner.clipRowHeight (i));
                g.setColour (juce::Colours::white.withAlpha (0.16f));
                g.fillRect (r);
                g.setColour (theme::accent);
                g.drawRect (r, 1.5f);
            }
        }
        else if (owner.ctx.hasRange())
        {
            const float rx0 = owner.beatToX (owner.ctx.rangeStart), rx1 = owner.beatToX (owner.ctx.rangeEnd);
            g.setColour (theme::accent.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (rx0, 0, rx1 - rx0, (float) getHeight()));
            g.setColour (theme::accent.withAlpha (0.5f));
            g.drawVerticalLine ((int) rx0, 0, (float) getHeight());
            g.drawVerticalLine ((int) rx1, 0, (float) getHeight());
        }
        if ((mode == Mode::StretchLeft || mode == Mode::StretchRight) && anchor != nullptr && stretchTrack >= 0)
        {
            // where the stretched clip will end up, and by how much
            auto cb = getClipBounds (stretchTrack, *anchor);
            const float x0 = owner.beatToX (stretchStart), x1 = owner.beatToX (stretchStart + stretchLen);
            auto ghost = juce::Rectangle<float> (x0, cb.getY(), x1 - x0, cb.getHeight());
            g.setColour (theme::accent.withAlpha (0.18f));
            g.fillRoundedRectangle (ghost, 4.0f);
            g.setColour (theme::accent);
            g.drawRoundedRectangle (ghost, 4.0f, 2.0f);
            const double origLen = anchor->getLengthBeats (owner.ctx.project.tempo());
            g.setFont (theme::font (12.0f, true));
            g.drawText ("STRETCH " + juce::String (juce::roundToInt (stretchLen / origLen * 100.0)) + "%", ghost.reduced (6, 2).removeFromBottom (16), juce::Justification::bottomRight);
        }
        if (! marquee.isEmpty())
        {
            g.setColour (theme::text.withAlpha (0.08f));
            g.fillRect (marquee);
            g.setColour (theme::text.withAlpha (0.6f));
            g.drawRect (marquee, 1.0f);
        }

        if (owner.ctx.engine.isRecording()) drawRecording (g);

        // drop indicator
        if (owner.dropIndicatorBeat >= 0)
        {
            const float x = owner.beatToX (owner.dropIndicatorBeat);
            g.setColour (theme::accent.withAlpha (0.8f));
            const float y = (float) ((owner.dropIndicatorTrack < numTracks ? owner.trackTop (owner.dropIndicatorTrack) : owner.contentHeight()) - owner.scrollY);
            g.fillRect (x - 1, y, 2.0f, (float) owner.laneH (juce::jmin (owner.dropIndicatorTrack, owner.numRows() - 1)));
        }

        // empty state
        if (numTracks == 0)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::font (16.0f));
            g.drawText ("Add a track with the + buttons above, or drop audio files here",
                        getLocalBounds(), juce::Justification::centred);
        }

        // playhead: on the same pixel column a grid line at that beat is drawn on, so it sits exactly on the line
        const float px = std::floor (owner.beatToX (owner.ctx.engine.getPositionBeats()));
        g.setColour (owner.ctx.engine.isRecording() ? theme::record : theme::playhead.withAlpha (0.9f));
        g.fillRect (px - 0.25f, 0.0f, 1.5f, (float) getHeight());
    }

    juce::Rectangle<float> getClipBounds (int trackIndex, const Clip& c) const
    {
        const float x0 = owner.beatToX (c.startBeat);
        const float x1 = owner.beatToX (c.getEndBeat (owner.ctx.project.tempo()));
        const int lane = juce::jlimit (0, owner.numClipLanes (trackIndex) - 1, c.lane);
        return { x0, (float) (owner.trackTop (trackIndex) + lane * owner.laneH (trackIndex) - owner.scrollY + 3), juce::jmax (4.0f, x1 - x0), (float) owner.laneH (trackIndex) - 7 };
    }

    // ---- automation lanes ----
    float laneValueToY (int laneTop, float v) const { return (float) laneTop + 6.0f + (1.0f - v) * (float) (laneHeight - 12); }
    float laneYToValue (int laneTop, float y) const { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - (float) laneTop - 6.0f) / (float) (laneHeight - 12)); }

    void drawAutomation (juce::Graphics& g, int trackIndex)
    {
        auto tp = owner.rowTrack (trackIndex);
        if (tp == nullptr) return;
        auto& t = *tp;
        int y = owner.trackTop (trackIndex) + owner.clipRowHeight (trackIndex) - owner.scrollY;
        for (int li = 0; li < (int) t.automation.size(); ++li)
        {
            auto& lane = t.automation[(size_t) li];
            if (! lane.visible) continue;
            const int top = y;
            y += laneHeight;
            if (top > getHeight() || top + laneHeight < 0) continue;

            g.setColour (theme::bg);
            g.drawHorizontalLine (top + laneHeight - 1, 0, (float) getWidth());

            if (lane.points.empty())
            {
                // no points yet: a dashed line at the current setting
                float v = 0.5f;
                if (lane.kind == AutomationLane::Kind::Volume) v = AutomationLane::volumeToValue (t.volume);
                else if (lane.kind == AutomationLane::Kind::Pan) v = AutomationLane::panToValue (t.pan);
                else if (lane.kind == AutomationLane::Kind::Channel) v = AutomationLane::channelDefault (lane.paramIndex);
                else if (auto* param = t.getAutomationParameter (lane)) v = param->getValue();
                const float ly = laneValueToY (top, v);
                juce::Path line;
                line.startNewSubPath (0, ly);
                line.lineTo ((float) getWidth(), ly);
                juce::Path dashed;
                const float dashes[] = { 4.0f, 4.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
                g.setColour (t.colour.withAlpha (0.5f));
                g.fillPath (dashed);
                g.setColour (theme::textDim);
                g.setFont (theme::font (11.0f));
                g.drawText ("Click to add points, Cmd/Ctrl-drag to draw, or right-click for shapes", 10, top, 500, laneHeight, juce::Justification::centredLeft);
                continue;
            }

            // filled curve: straight lines, bends and steps
            juce::Path curve, fill;
            const float firstY = laneValueToY (top, lane.points.front().value);
            curve.startNewSubPath (0, firstY);
            for (size_t k = 0; k < lane.points.size(); ++k)
            {
                const auto& pt = lane.points[k];
                const float x0 = owner.beatToX (pt.beat), y0 = laneValueToY (top, pt.value);
                curve.lineTo (x0, y0);
                if (k + 1 >= lane.points.size()) break;
                const auto& nx = lane.points[k + 1];
                const float x1 = owner.beatToX (nx.beat), y1 = laneValueToY (top, nx.value);
                if (x1 < 0 || x0 > getWidth()) continue;
                if (pt.step) curve.lineTo (x1, y0);
                else if (std::abs (pt.curve) > 1.0e-3f)
                {
                    const int steps = juce::jlimit (4, 48, (int) ((x1 - x0) / 4.0f));
                    for (int j = 1; j < steps; ++j)
                    {
                        const float f = (float) j / (float) steps;
                        curve.lineTo (x0 + (x1 - x0) * f, y0 + (y1 - y0) * AutomationPoint::shaped (f, pt.curve));
                    }
                }
            }
            curve.lineTo ((float) getWidth(), laneValueToY (top, lane.points.back().value));
            fill = curve;
            fill.lineTo ((float) getWidth(), (float) (top + laneHeight - 2));
            fill.lineTo (0, (float) (top + laneHeight - 2));
            fill.closeSubPath();
            g.setColour (t.colour.withAlpha (0.14f));
            g.fillPath (fill);
            g.setColour (t.colour.brighter (0.3f));
            g.strokePath (curve, juce::PathStrokeType (1.8f));

            // a curve handle in the middle of each line long enough to grab: drag it to bend the line
            for (int si = 0; si + 1 < (int) lane.points.size(); ++si)
                if (auto hp = curveHandlePos (lane, top, si))
                {
                    const bool on = (autoDrag == AutoDrag::Bend && bendSeg == si && dragLaneTrack == trackIndex && dragLane == li)
                                    || (hoverHandle == si && hoverHandleLane == li && hoverHandleTrack == t.id);
                    g.setColour (theme::lane);
                    g.fillEllipse (hp->x - 3.5f, hp->y - 3.5f, 7.0f, 7.0f);
                    g.setColour (t.colour.brighter (on ? 0.8f : 0.3f).withAlpha (on ? 1.0f : 0.8f));
                    g.drawEllipse (hp->x - 3.5f, hp->y - 3.5f, 7.0f, 7.0f, on ? 2.0f : 1.3f);
                }

            // close together (a drawn line, a shape): smaller dots, so the line shows
            float minGap = 1.0e9f;
            for (size_t k = 1; k < lane.points.size(); ++k)
                minGap = juce::jmin (minGap, (float) ((lane.points[k].beat - lane.points[k - 1].beat) * owner.pixelsPerBeat));
            const float r = minGap < 14.0f ? 2.5f : 4.5f;
            for (int pi = 0; pi < (int) lane.points.size(); ++pi)
            {
                const auto& pt = lane.points[(size_t) pi];
                const float px = owner.beatToX (pt.beat), py = laneValueToY (top, pt.value);
                if (px < -6 || px > getWidth() + 6) continue;
                const bool selected = pointSel.has (t.id, li, pi);
                const bool active = autoDrag == AutoDrag::Move && selected && dragLaneTrack == trackIndex && dragLane == li
                                    && (pi == autoAnchorNow || (autoAnchorNow < 0 && pointSel.points.size() == 1));
                g.setColour (selected ? juce::Colours::white : t.colour.brighter (0.5f));
                g.fillEllipse (px - r, py - r, 2 * r, 2 * r);
                g.setColour (selected ? t.colour.brighter (0.2f) : theme::bg);
                g.drawEllipse (px - r, py - r, 2 * r, 2 * r, selected ? (r > 3 ? 2.0f : 1.0f) : 1.2f);
                if (active || (selected && pointSel.points.size() == 1 && autoDrag == AutoDrag::None))
                {
                    g.setColour (theme::text);
                    g.setFont (theme::font (11.0f, true));
                    g.drawText (automationValueText (t, lane, pt.value), (int) px + 8, (int) py - 16, 120, 14, juce::Justification::centredLeft);
                }
            }
        }
        if (! autoBox.isEmpty())
        {
            g.setColour (theme::text.withAlpha (0.08f));
            g.fillRect (autoBox);
            g.setColour (theme::text.withAlpha (0.6f));
            g.drawRect (autoBox, 1.0f);
        }
    }

    int pointAt (const Track& t, const AutomationLane& lane, int laneTop, juce::Point<int> pos) const
    {
        juce::ignoreUnused (t);
        for (int i = (int) lane.points.size(); --i >= 0;)
        {
            const auto& pt = lane.points[(size_t) i];
            if (juce::Point<float> (owner.beatToX (pt.beat), laneValueToY (laneTop, pt.value)).getDistanceFrom (pos.toFloat()) < 7.0f)
                return i;
        }
        return -1;
    }

    // where a line's curve handle is (the middle of the line), if the line is long and steep enough to bend
    std::optional<juce::Point<float>> curveHandlePos (const AutomationLane& lane, int laneTop, int seg) const
    {
        if (seg < 0 || seg + 1 >= (int) lane.points.size()) return std::nullopt;
        const auto& a = lane.points[(size_t) seg];
        const auto& b = lane.points[(size_t) seg + 1];
        const float x0 = owner.beatToX (a.beat), x1 = owner.beatToX (b.beat);
        if (a.step || x1 - x0 < 28.0f || std::abs (b.value - a.value) < 0.02f) return std::nullopt;
        if (x1 < 0 || x0 > getWidth()) return std::nullopt;
        const double mid = (a.beat + b.beat) * 0.5;
        return juce::Point<float> ((x0 + x1) * 0.5f, laneValueToY (laneTop, lane.valueAt (mid)));
    }
    int curveHandleAt (const AutomationLane& lane, int laneTop, juce::Point<int> pos) const
    {
        for (int si = 0; si + 1 < (int) lane.points.size(); ++si)
            if (auto hp = curveHandlePos (lane, laneTop, si); hp && hp->getDistanceFrom (pos.toFloat()) < 7.0f) return si;
        return -1;
    }
    int hoverHandle = -1, hoverHandleLane = -1, hoverHandleTrack = 0;

    // the line between two points under the mouse: the index of its first point, or -1
    int segmentAt (const AutomationLane& lane, int laneTop, juce::Point<int> pos, float tolerance = 8.0f) const
    {
        const double beat = owner.xToBeat ((float) pos.x);
        for (int i = 0; i + 1 < (int) lane.points.size(); ++i)
            if (beat > lane.points[(size_t) i].beat && beat < lane.points[(size_t) i + 1].beat)
                return std::abs (laneValueToY (laneTop, lane.valueAt (beat)) - (float) pos.y) < tolerance ? i : -1;
        return -1;
    }

    // ---- the automation point selection: points in one lane ----
    struct PointSelection
    {
        int trackId = 0, lane = -1;
        std::set<int> points;
        bool any() const { return lane >= 0 && ! points.empty(); }
        bool has (int trackId_, int lane_, int i) const { return trackId == trackId_ && lane == lane_ && points.count (i) > 0; }
    } pointSel;

    AutomationLane* selectedLane (TrackPtr* trackOut = nullptr)
    {
        auto t = owner.ctx.project.findTrack (pointSel.trackId);
        if (t == nullptr || pointSel.lane < 0 || pointSel.lane >= (int) t->automation.size()) return nullptr;
        if (trackOut != nullptr) *trackOut = t;
        return &t->automation[(size_t) pointSel.lane];
    }
    void clearPointSelection() { if (pointSel.any() || pointSel.lane >= 0) { pointSel = {}; repaint(); } }
    bool hasPointSelection() { return pointSel.any() && selectedLane() != nullptr; }

    // points copied with Cmd+C (beats relative to the first one), for pasting at the playhead
    std::vector<AutomationPoint> pointClipboard;

    enum class AutoDrag { None, Move, Box, Bend, Pencil };
    AutoDrag autoDrag = AutoDrag::None;
    std::vector<AutomationPoint> autoOrig;    // the lane as it was when the drag began
    std::set<int> autoOrigSel, boxStartSel;
    int autoAnchor = -1, bendSeg = -1;
    juce::Point<int> autoDown;
    double pencilLast = -1;
    juce::Rectangle<float> autoBox;
    bool autoMoved = false;

    double autoSnap (double beat, const juce::MouseEvent& e) const
    {
        return juce::jmax (0.0, owner.ctx.snapBeat (beat, e.mods.isShiftDown() ? 0.0 : owner.getSnap()));
    }

    // returns true if the click was in an automation lane
    bool automationMouseDown (const juce::MouseEvent& e)
    {
        auto hit = owner.rowAt (e.y);
        if (hit.track < 0 || hit.lane < 0 || owner.rowTrack (hit.track) == nullptr) return false;
        auto& p = owner.ctx.project;
        auto track = owner.rowTrack (hit.track);
        auto& lane = track->automation[(size_t) hit.lane];
        const int top = hit.laneTop - owner.scrollY;
        owner.ctx.selectTrack (track->id);
        grabKeyboardFocus();
        dragLaneTrack = hit.track;
        dragLane = hit.lane;
        dragLaneTop = hit.laneTop;
        autoDown = e.getPosition();
        autoMoved = false;
        if (pointSel.trackId != track->id || pointSel.lane != hit.lane) { pointSel = {}; pointSel.trackId = track->id; pointSel.lane = hit.lane; }

        const int pi = pointAt (*track, lane, top, e.getPosition());
        const int handle = pi < 0 ? curveHandleAt (lane, top, e.getPosition()) : -1;
        const int seg = pi < 0 ? (handle >= 0 ? handle : segmentAt (lane, top, e.getPosition())) : -1;
        if (handle >= 0 && ! e.mods.isPopupMenu())   // the curve handle: drag it to bend the line
        {
            p.beginEdit();
            autoDrag = AutoDrag::Bend;
            bendSeg = handle;
            autoOrig = lane.points;
            return true;
        }
        if (e.mods.isPopupMenu())
        {
            if (pi >= 0 && pointSel.points.count (pi) == 0) pointSel.points = { pi };
            showAutomationMenu (track, hit.lane, pi, seg, owner.xToBeat ((float) e.x));
            repaint();
            return true;
        }
        if (pi >= 0 && e.mods.isAltDown())   // Alt-click a point: delete it
        {
            p.beginEdit();
            { const juce::ScopedLock sl (p.lock); lane.points.erase (lane.points.begin() + pi); }
            pointSel.points.clear();
            p.changed();
            return true;
        }
        if (pi >= 0)
        {
            if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                if (pointSel.points.count (pi) > 0) { pointSel.points.erase (pi); repaint(); return true; }
                pointSel.points.insert (pi);
            }
            else if (pointSel.points.count (pi) == 0) pointSel.points = { pi };
            beginPointDrag (lane, pi);
            return true;
        }
        if (e.mods.isCommandDown())   // Cmd/Ctrl-drag: draw freehand
        {
            p.beginEdit();
            autoDrag = AutoDrag::Pencil;
            pencilLast = -1;
            pointSel.points.clear();
            pencilTo (lane, top, e.position);
            return true;
        }
        if (e.mods.isShiftDown())   // Shift-drag: box-select points
        {
            autoDrag = AutoDrag::Box;
            boxStartSel = pointSel.points;
            autoBox = {};
            return true;
        }
        if (seg >= 0 && e.mods.isAltDown() && ! lane.points[(size_t) seg].step)   // Alt-drag a line: bend it
        {
            p.beginEdit();
            autoDrag = AutoDrag::Bend;
            bendSeg = seg;
            autoOrig = lane.points;
            return true;
        }
        // a plain click on the lane: a new point there, dragged into place
        p.beginEdit();
        AutomationPoint pt;
        pt.beat = autoSnap (owner.xToBeat ((float) e.x), e);
        pt.value = laneYToValue (top, (float) e.y);
        int ni;
        {
            const juce::ScopedLock sl (p.lock);
            auto it = std::upper_bound (lane.points.begin(), lane.points.end(), pt.beat, [] (double b, const AutomationPoint& a) { return b < a.beat; });
            // a new point in the middle of a curve or step keeps the shape of the line it splits
            if (it != lane.points.begin()) { pt.curve = (it - 1)->curve; pt.step = (it - 1)->step; }
            ni = (int) (lane.points.insert (it, pt) - lane.points.begin());
        }
        pointSel.points = { ni };
        beginPointDrag (lane, ni);
        autoMoved = true;   // adding was the change
        return true;
    }

    void beginPointDrag (const AutomationLane& lane, int anchor)
    {
        autoDrag = AutoDrag::Move;
        autoAnchor = anchor;
        autoOrig = lane.points;
        autoOrigSel = pointSel.points;
        repaint();
    }

    void pencilTo (AutomationLane& lane, int top, juce::Point<float> pos)
    {
        auto& p = owner.ctx.project;
        const double beat = juce::jmax (0.0, owner.xToBeat (pos.x));
        const float v = laneYToValue (top, pos.y);
        const juce::ScopedLock sl (p.lock);
        if (pencilLast >= 0)
        {
            // what the pen passed over is replaced by the new line
            const double a = juce::jmin (pencilLast, beat), b = juce::jmax (pencilLast, beat);
            lane.points.erase (std::remove_if (lane.points.begin(), lane.points.end(), [&] (auto& pt) { return pt.beat > a + 1.0e-6 && pt.beat < b - 1.0e-6; }),
                               lane.points.end());
        }
        lane.points.erase (std::remove_if (lane.points.begin(), lane.points.end(), [&] (auto& pt) { return std::abs (pt.beat - beat) < 1.0e-6; }), lane.points.end());
        lane.points.push_back ({ beat, v });
        lane.sortPoints();
        pencilLast = beat;
    }

    void automationMouseDrag (const juce::MouseEvent& e)
    {
        auto& p = owner.ctx.project;
        auto dragTrack = owner.rowTrack (dragLaneTrack);
        if (dragTrack == nullptr || dragLane < 0 || dragLane >= (int) dragTrack->automation.size()) return;
        auto& lane = dragTrack->automation[(size_t) dragLane];
        const int top = dragLaneTop - owner.scrollY;
        if (e.getDistanceFromDragStart() > 2) autoMoved = true;

        if (autoDrag == AutoDrag::Pencil) { pencilTo (lane, top, e.position); repaint(); return; }
        if (autoDrag == AutoDrag::Box)
        {
            autoBox = juce::Rectangle<float> (autoDown.toFloat(), e.position);
            pointSel.points = boxStartSel;
            for (int i = 0; i < (int) lane.points.size(); ++i)
                if (autoBox.expanded (3).contains (owner.beatToX (lane.points[(size_t) i].beat), laneValueToY (top, lane.points[(size_t) i].value)))
                    pointSel.points.insert (i);
            repaint();
            return;
        }
        if (autoDrag == AutoDrag::Bend)
        {
            if (bendSeg < 0 || bendSeg + 1 >= (int) autoOrig.size() || autoOrig.size() != lane.points.size()) return;
            const auto& a = autoOrig[(size_t) bendSeg];
            const auto& b = autoOrig[(size_t) bendSeg + 1];
            // the middle of the line follows the mouse: at half way the curve gives 1 / (e^(3c) + 1) of the rise
            const float v = laneYToValue (top, (float) e.y);
            const float f = juce::jlimit (0.05f, 0.95f, (v - a.value) / (b.value - a.value));
            const float c = std::log (1.0f / f - 1.0f) / 3.0f;
            const juce::ScopedLock sl (p.lock);
            lane.points[(size_t) bendSeg].curve = juce::jlimit (-1.0f, 1.0f, std::abs (c) < 0.04f ? 0.0f : c);   // snaps straight near the middle
            repaint();
            return;
        }
        if (autoDrag != AutoDrag::Move || autoAnchor < 0 || autoAnchor >= (int) autoOrig.size()) return;

        // every selected point moves by as much as the one being dragged (it snaps; the others keep their spacing)
        const auto& anchor = autoOrig[(size_t) autoAnchor];
        double dBeat = autoSnap (anchor.beat + owner.xToBeat ((float) e.x) - owner.xToBeat ((float) autoDown.x), e) - anchor.beat;
        float dValue = laneYToValue (top, laneValueToY (top, anchor.value) + (float) (e.y - autoDown.y)) - anchor.value;
        for (int i : autoOrigSel) if (i < (int) autoOrig.size()) dBeat = juce::jmax (dBeat, -autoOrig[(size_t) i].beat);
        struct P { AutomationPoint pt; bool sel; };
        std::vector<P> all;
        for (int i = 0; i < (int) autoOrig.size(); ++i)
        {
            auto pt = autoOrig[(size_t) i];
            const bool sel = autoOrigSel.count (i) > 0;
            if (sel) { pt.beat += dBeat; pt.value = juce::jlimit (0.0f, 1.0f, pt.value + dValue); }
            all.push_back ({ pt, sel });
        }
        std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.pt.beat < b.pt.beat; });
        // moved sideways over other points: the selection replaces them (no zig-zag through them)
        if (std::abs (dBeat) > 1.0e-9) dropCovered (all);
        const juce::ScopedLock sl (p.lock);
        lane.points.clear();
        pointSel.points.clear();
        for (int i = 0; i < (int) all.size(); ++i)
        {
            lane.points.push_back (all[(size_t) i].pt);
            if (all[(size_t) i].sel) pointSel.points.insert (i);
        }
        // the dragged point's new place in the list
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(size_t) i].sel && std::abs (all[(size_t) i].pt.beat - (anchor.beat + dBeat)) < 1.0e-9) autoAnchorNow = i;
        repaint();
    }
    int autoAnchorNow = -1;

    template <typename P> static void dropCovered (std::vector<P>& all)
    {
        double lo = 1.0e18, hi = -1.0e18;
        for (auto& a : all) if (a.sel) { lo = juce::jmin (lo, a.pt.beat); hi = juce::jmax (hi, a.pt.beat); }
        all.erase (std::remove_if (all.begin(), all.end(), [&] (auto& a) { return ! a.sel && a.pt.beat >= lo - 1.0e-9 && a.pt.beat <= hi + 1.0e-9; }), all.end());
    }

    void automationMouseUp()
    {
        auto& p = owner.ctx.project;
        if (autoDrag == AutoDrag::Pencil)
            if (auto t = owner.rowTrack (dragLaneTrack); t != nullptr && dragLane < (int) t->automation.size())
            {
                const juce::ScopedLock sl (p.lock);
                t->automation[(size_t) dragLane].thin();
            }
        const bool changedSomething = autoDrag == AutoDrag::Pencil || ((autoDrag == AutoDrag::Move || autoDrag == AutoDrag::Bend) && autoMoved);
        autoDrag = AutoDrag::None;
        autoBox = {};
        autoAnchor = autoAnchorNow = bendSeg = -1;
        dragLaneTrack = dragLane = -1;
        if (changedSomething) p.changed();
        repaint();
    }

    // ---- point editing commands (keys and menus) ----
    void deleteSelectedPoints()
    {
        auto* lane = selectedLane();
        if (lane == nullptr || pointSel.points.empty()) return;
        auto& p = owner.ctx.project;
        p.beginEdit();
        {
            const juce::ScopedLock sl (p.lock);
            for (auto it = pointSel.points.rbegin(); it != pointSel.points.rend(); ++it)
                if (*it < (int) lane->points.size()) lane->points.erase (lane->points.begin() + *it);
        }
        pointSel.points.clear();
        p.changed();
    }

    void copySelectedPoints (bool cut)
    {
        auto* lane = selectedLane();
        if (lane == nullptr || pointSel.points.empty()) return;
        pointClipboard.clear();
        const double first = lane->points[(size_t) *pointSel.points.begin()].beat;
        for (int i : pointSel.points) { auto pt = lane->points[(size_t) i]; pt.beat -= first; pointClipboard.push_back (pt); }
        if (cut) deleteSelectedPoints();
        if (owner.ctx.notify) owner.ctx.notify (juce::String ((int) pointClipboard.size()) + (pointClipboard.size() == 1 ? " point " : " points ") + (cut ? "cut" : "copied")
                                                + ": Cmd/Ctrl+V pastes them at the playhead in this lane");
    }

    bool pastePoints()
    {
        auto* lane = selectedLane();
        if (lane == nullptr || pointClipboard.empty()) return false;
        auto& p = owner.ctx.project;
        const double at = juce::jmax (0.0, owner.ctx.snapBeat (owner.ctx.engine.getPositionBeats(), owner.getSnap()));
        p.beginEdit();
        {
            const juce::ScopedLock sl (p.lock);
            lane->pasteRange (at, pointClipboard, pointClipboard.back().beat);
            pointSel.points.clear();
            for (int i = 0; i < (int) lane->points.size(); ++i)
                if (lane->points[(size_t) i].beat >= at - 1.0e-6 && lane->points[(size_t) i].beat <= at + pointClipboard.back().beat + 1.0e-6) pointSel.points.insert (i);
        }
        p.changed();
        return true;
    }

    void nudgePoints (double dBeat, float dValue)
    {
        auto* lane = selectedLane();
        if (lane == nullptr || pointSel.points.empty()) return;
        auto& p = owner.ctx.project;
        for (int i : pointSel.points) if (lane->points[(size_t) i].beat + dBeat < -1.0e-9) return;
        p.beginEdit();
        {
            const juce::ScopedLock sl (p.lock);
            struct P { AutomationPoint pt; bool sel; };
            std::vector<P> all;
            for (int i = 0; i < (int) lane->points.size(); ++i)
            {
                auto pt = lane->points[(size_t) i];
                const bool sel = pointSel.points.count (i) > 0;
                if (sel) { pt.beat += dBeat; pt.value = juce::jlimit (0.0f, 1.0f, pt.value + dValue); }
                all.push_back ({ pt, sel });
            }
            std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.pt.beat < b.pt.beat; });
            if (std::abs (dBeat) > 1.0e-9) dropCovered (all);
            lane->points.clear(); pointSel.points.clear();
            for (int i = 0; i < (int) all.size(); ++i) { lane->points.push_back (all[(size_t) i].pt); if (all[(size_t) i].sel) pointSel.points.insert (i); }
        }
        p.changed();
    }

    void selectAllPoints()
    {
        if (auto* lane = selectedLane())
        {
            pointSel.points.clear();
            for (int i = 0; i < (int) lane->points.size(); ++i) pointSel.points.insert (i);
            repaint();
        }
    }

    // the shape of the lines starting at the selected points (or at one point)
    void setSegmentShape (int trackId, int laneIndex, std::set<int> starts, float curve, bool step)
    {
        auto& p = owner.ctx.project;
        auto t = p.findTrack (trackId);
        if (t == nullptr || laneIndex >= (int) t->automation.size()) return;
        auto& lane = t->automation[(size_t) laneIndex];
        p.beginEdit();
        {
            const juce::ScopedLock sl (p.lock);
            for (int i : starts) if (i >= 0 && i < (int) lane.points.size()) { lane.points[(size_t) i].curve = curve; lane.points[(size_t) i].step = step; }
        }
        p.changed();
    }

    // types an exact value for the selected points (shown and read in the parameter's own units)
    void askPointValue (TrackPtr track, int laneIndex, int pointIndex)
    {
        if (track == nullptr || laneIndex >= (int) track->automation.size()) return;
        const auto& lane = track->automation[(size_t) laneIndex];
        if (pointIndex < 0 || pointIndex >= (int) lane.points.size()) return;
        auto w = std::make_shared<std::unique_ptr<juce::AlertWindow>>();
        const int n = juce::jmax (1, (int) pointSel.points.size());
        *w = std::make_unique<juce::AlertWindow> (n > 1 ? "Set " + juce::String (n) + " points" : juce::String ("Set the point"),
                                                  automationValueHint (lane), juce::MessageBoxIconType::NoIcon, this);
        (*w)->addTextEditor ("value", automationValueText (*track, lane, lane.points[(size_t) pointIndex].value));
        (*w)->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        (*w)->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Lanes> sp (this);
        (*w)->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w, track, laneIndex, pointIndex] (int r)
        {
            const auto text = (*w)->getTextEditorContents ("value");
            if (sp == nullptr || r != 1 || laneIndex >= (int) track->automation.size()) return;
            auto& lane = track->automation[(size_t) laneIndex];
            const float v = automationValueFromText (*track, lane, text, lane.points[(size_t) pointIndex].value);
            if (v < 0) { if (sp->owner.ctx.notify) sp->owner.ctx.notify ("RENASOUND didn't understand \"" + text + "\""); return; }
            auto& p = sp->owner.ctx.project;
            p.beginEdit();
            {
                const juce::ScopedLock sl (p.lock);
                std::set<int> which = sp->pointSel.has (track->id, laneIndex, pointIndex) ? sp->pointSel.points : std::set<int> { pointIndex };
                for (int i : which) if (i < (int) lane.points.size()) lane.points[(size_t) i].value = v;
            }
            p.changed();
        }));
    }

    // ---- drawing shapes over a stretch of the song ----
    static double& shapeCycle() { static double c = 4.0; return c; }   // beats per cycle, remembered while RENASOUND runs

    std::pair<double, double> shapeRange (const AutomationLane& lane, double atBeat) const
    {
        auto& ctx = owner.ctx;
        if (ctx.hasRange()) return { ctx.rangeStart, ctx.rangeEnd };
        if (pointSel.points.size() >= 2 && &lane == const_cast<Lanes*> (this)->selectedLane())
            return { lane.points[(size_t) *pointSel.points.begin()].beat, lane.points[(size_t) *pointSel.points.rbegin()].beat };
        if (ctx.project.loopEnabled && ctx.project.loopEnd > ctx.project.loopStart) return { ctx.project.loopStart, ctx.project.loopEnd };
        const double bar = (double) ctx.project.beatsPerBar;
        const double from = std::floor (juce::jmax (0.0, atBeat) / bar) * bar;
        return { from, from + 4 * bar };
    }

    void drawShape (TrackPtr track, int laneIndex, int shape, double atBeat)
    {
        auto& p = owner.ctx.project;
        if (track == nullptr || laneIndex >= (int) track->automation.size()) return;
        auto& lane = track->automation[(size_t) laneIndex];
        const auto [from, to] = shapeRange (lane, atBeat);
        if (to - from < 1.0e-3) return;
        float v0 = lane.points.empty() ? 0.5f : lane.valueAt (from);
        if (lane.points.empty())
        {
            if (lane.kind == AutomationLane::Kind::Volume) v0 = AutomationLane::volumeToValue (track->volume);
            else if (lane.kind == AutomationLane::Kind::Pan) v0 = AutomationLane::panToValue (track->pan);
            else if (lane.kind == AutomationLane::Kind::Channel) v0 = AutomationLane::channelDefault (lane.paramIndex);
            else if (auto* param = track->getAutomationParameter (lane)) v0 = param->getValue();
        }
        const float amp = 0.25f, centre = juce::jlimit (amp, 1.0f - amp, v0), lo = centre - amp, hi = centre + amp;
        const double len = to - from, cyc = juce::jlimit (1.0 / 16.0, len, shapeCycle());
        std::vector<AutomationPoint> pts;
        switch (shape)
        {
            case 0: pts = { { 0.0, 0.0f }, { len, v0 } }; break;    // rise: from the bottom to where it is
            case 1: pts = { { 0.0, v0 }, { len, 0.0f } }; break;    // fall: from where it is to the bottom
            default:
                for (double c0 = 0.0; c0 < len - 1.0e-6; c0 += cyc)
                {
                    const double c1 = juce::jmin (len, c0 + cyc);
                    switch (shape)
                    {
                        case 2:   // sine: 12 points a cycle
                            for (int k = 0; k < 12; ++k)
                            {
                                const double ph = k / 12.0;
                                if (c0 + ph * cyc >= len) break;
                                pts.push_back ({ c0 + ph * cyc, centre + amp * (float) std::sin (juce::MathConstants<double>::twoPi * ph) });
                            }
                            break;
                        case 3: pts.push_back ({ c0, lo }); if (c0 + cyc * 0.5 < len) pts.push_back ({ c0 + cyc * 0.5, hi }); break;   // triangle
                        case 4: pts.push_back ({ c0, lo }); pts.push_back ({ c1 - 1.0e-3, hi }); break;                          // saw up
                        case 5: pts.push_back ({ c0, hi }); pts.push_back ({ c1 - 1.0e-3, lo }); break;                          // saw down
                        case 6:                                                                                                // square
                            pts.push_back ({ c0, hi, 0.0f, true });
                            if (c0 + cyc * 0.5 < len) pts.push_back ({ c0 + cyc * 0.5, lo, 0.0f, true });
                            break;
                        default: break;
                    }
                }
                pts.push_back ({ len, shape == 4 ? hi : shape == 5 ? lo : centre });
                break;
        }
        p.beginEdit();
        {
            const juce::ScopedLock sl (p.lock);
            lane.pasteRange (from, pts, len);
        }
        pointSel = {};
        pointSel.trackId = track->id; pointSel.lane = laneIndex;
        for (int i = 0; i < (int) lane.points.size(); ++i)
            if (lane.points[(size_t) i].beat >= from - 1.0e-6 && lane.points[(size_t) i].beat <= to + 1.0e-6) pointSel.points.insert (i);
        p.changed();
    }

    void showAutomationMenu (TrackPtr track, int laneIndex, int pointIndex, int seg, double atBeat)
    {
        auto& p = owner.ctx.project;
        if (track == nullptr || laneIndex >= (int) track->automation.size()) return;
        auto& lane = track->automation[(size_t) laneIndex];
        juce::Component::SafePointer<Lanes> sp (this);
        juce::PopupMenu m;
        const int tid = track->id;
        std::set<int> starts;
        if (pointIndex >= 0) starts = pointSel.has (tid, laneIndex, pointIndex) ? pointSel.points : std::set<int> { pointIndex };
        else if (seg >= 0) starts = { seg };
        if (pointIndex >= 0)
        {
            const int n = (int) starts.size();
            m.addItem (n > 1 ? "Set the value of " + juce::String (n) + " points..." : juce::String ("Set value..."), [sp, track, laneIndex, pointIndex]
                       { if (sp != nullptr) sp->askPointValue (track, laneIndex, pointIndex); });
            m.addItem (n > 1 ? "Delete " + juce::String (n) + " points" : juce::String ("Delete point"), [sp] { if (sp != nullptr) sp->deleteSelectedPoints(); });
            m.addSeparator();
        }
        if (! starts.empty())
        {
            const auto& first = lane.points[(size_t) *starts.begin()];
            juce::PopupMenu shapes;
            auto add = [&] (const juce::String& name, float curve, bool step)
            {
                const bool on = first.step == step && (step || std::abs (first.curve - curve) < 0.05f);
                shapes.addItem (name, true, on, [sp, tid, laneIndex, starts, curve, step] { if (sp != nullptr) sp->setSegmentShape (tid, laneIndex, starts, curve, step); });
            };
            add ("Straight", 0.0f, false);
            add ("Curve: slow, then fast", 0.6f, false);
            add ("Curve: fast, then slow", -0.6f, false);
            add ("Step: hold, then jump", 0.0f, true);
            shapes.addSeparator();
            shapes.addItem ("Tip: drag the handle in the middle of a line to bend it", false, false, [] {});
            m.addSubMenu (pointIndex >= 0 ? "Line to the next point" : "This line", shapes);
            m.addSeparator();
        }
        const auto [from, to] = shapeRange (lane, atBeat);
        const int bpb = p.beatsPerBar;
        auto barText = [bpb] (double b) { return juce::String ((int) (b / bpb) + 1) + (std::fmod (b, (double) bpb) > 1.0e-6 ? "." + juce::String ((int) std::fmod (b, (double) bpb) + 1) : juce::String()); };
        juce::PopupMenu draw;
        draw.addSectionHeader ("Over bars " + barText (from) + " to " + barText (to)
                               + (owner.ctx.hasRange() ? " (the selection)" : pointSel.points.size() >= 2 ? " (the selected points)" : p.loopEnabled ? " (the loop)" : ""));
        const char* names[] = { "Rise (from the bottom)", "Fall (to the bottom)", "Sine", "Triangle", "Saw up", "Saw down", "Square" };
        for (int s = 0; s < 7; ++s)
            draw.addItem (names[s], [sp, track, laneIndex, s, atBeat] { if (sp != nullptr) sp->drawShape (track, laneIndex, s, atBeat); });
        draw.addSeparator();
        juce::PopupMenu speed;
        for (auto [name, beats] : { std::pair { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 bar", 4.0 }, { "2 bars", 8.0 }, { "4 bars", 16.0 } })
            speed.addItem (name, true, std::abs (shapeCycle() - beats) < 1.0e-9, [beats] { shapeCycle() = beats; });
        draw.addSubMenu ("How fast it repeats", speed);
        m.addSubMenu ("Draw a shape", draw);
        m.addSeparator();
        m.addItem ("Select all points in this lane", ! lane.points.empty(), false, [sp] { if (sp != nullptr) sp->selectAllPoints(); });
        m.addItem ("Thin out points (keeps the shape)", lane.points.size() > 2, false, [&p, track, laneIndex]
        {
            if (laneIndex >= (int) track->automation.size()) return;
            p.beginEdit();
            { const juce::ScopedLock sl (p.lock); track->automation[(size_t) laneIndex].thin (0.01f); }
            p.changed();
        });
        m.addItem ("Clear this lane", ! lane.points.empty(), false, [sp, &p, track, laneIndex]
        {
            if (laneIndex >= (int) track->automation.size()) return;
            p.beginEdit();
            { const juce::ScopedLock sl (p.lock); track->automation[(size_t) laneIndex].points.clear(); }
            if (sp != nullptr) sp->pointSel.points.clear();
            p.changed();
        });
        m.addSeparator();
        m.addItem (juce::String::fromUTF8 ("Click: add a point  \xc2\xb7  Middle handle: bend  \xc2\xb7  Shift-drag: select  \xc2\xb7  Cmd/Ctrl-drag: draw  \xc2\xb7  Alt-click: delete"), false, false, [] {});
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    // the play and mute buttons in a clip's title bar (none on clips too narrow to hold them)
    static bool clipButtons (juce::Rectangle<float> clip, juce::Rectangle<float>& play, juce::Rectangle<float>& mute)
    {
        if (clip.getWidth() < 74.0f || clip.getHeight() < 22.0f) return false;
        auto bar = clip.withHeight (16.0f).reduced (3.0f, 1.5f);
        mute = bar.removeFromRight (17.0f);
        bar.removeFromRight (3.0f);
        play = bar.removeFromRight (17.0f);
        return true;
    }

    void drawClipButtons (juce::Graphics& g, const Track& t, const Clip& c, juce::Rectangle<float> r)
    {
        juce::Rectangle<float> play, mute;
        if (! clipButtons (r, play, mute)) return;
        const bool playingThis = owner.ctx.engine.isPlaying() && owner.ctx.engine.getPlayingClipId() == c.id;
        auto button = [&] (juce::Rectangle<float> b, bool lit, juce::Colour litColour)
        {
            g.setColour (lit ? litColour : juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (b, 3.5f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawRoundedRectangle (b.reduced (0.5f), 3.5f, 1.0f);
        };
        // play this clip on its own (stop while it plays)
        button (play, playingThis, juce::Colour (0xff47d16c));
        g.setColour (playingThis ? juce::Colours::black : juce::Colours::white.withAlpha (0.92f));
        if (playingThis) g.fillRect (play.withSizeKeepingCentre (7.0f, 7.0f));
        else
        {
            juce::Path tri;
            const auto cc = play.getCentre();
            tri.addTriangle (cc.x - 3.0f, cc.y - 4.5f, cc.x - 3.0f, cc.y + 4.5f, cc.x + 4.5f, cc.y);
            g.fillPath (tri);
        }
        // mute this clip
        button (mute, c.muted, juce::Colour (0xffffc23a));
        g.setColour (c.muted ? juce::Colours::black : juce::Colours::white.withAlpha (0.92f));
        g.setFont (theme::font (10.5f, true));
        g.drawText ("M", mute, juce::Justification::centred);
        juce::ignoreUnused (t);
    }

    void drawClip (juce::Graphics& g, const Track& t, const Clip& c, juce::Rectangle<float> r)
    {
        if (r.getRight() < 0 || r.getX() > getWidth()) return;
        const auto whole = r;
        if (c.muted) g.beginTransparencyLayer (0.38f);   // a muted clip fades back, its buttons stay clear
        const bool selected = owner.ctx.isClipSelected (c.id);
        auto body = t.colour.withMultipliedSaturation (c.locked ? 0.35f : 0.75f).withMultipliedBrightness (0.55f);

        const auto st = theme::style;
        const float rad = theme::radius();
        if (st == theme::Style::Sticker)
        {
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (r.translated (3.0f, 3.0f), rad);
        }
        if (st == theme::Style::Clay) theme::clayRaised (g, r.reduced (1.0f), juce::jmin (rad, 10.0f), 0.5f);
        if (st == theme::Style::Block)
        {
            g.setColour (juce::Colour (0xff111111));
            g.fillRoundedRectangle (r.translated (3.0f, 3.0f), juce::jmin (rad, 8.0f));
        }
        if (st == theme::Style::Glass) { g.setColour (t.colour.withAlpha (0.18f)); g.drawRoundedRectangle (r.expanded (1.5f), rad + 1.5f, 3.0f); }
        g.setColour (body.withAlpha (st == theme::Style::Glass ? 0.55f : st == theme::Style::Hairline ? 0.35f : 0.9f));
        g.fillRoundedRectangle (r, rad);
        auto title = r.removeFromTop (16.0f);
        g.setColour ((c.locked ? t.colour.withMultipliedSaturation (0.45f) : t.colour).withAlpha (st == theme::Style::Hairline ? 0.55f : 0.9f));
        g.fillRoundedRectangle (title.withHeight (title.getHeight() + 5), rad);
        g.setColour (body.withAlpha (st == theme::Style::Glass ? 0.55f : st == theme::Style::Hairline ? 0.35f : 0.9f));
        g.fillRect (title.withTop (title.getBottom()).withHeight (5.0f));
        if (st == theme::Style::Hardware)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), title.getX(), title.getY(), juce::Colours::transparentWhite, title.getX(), title.getBottom(), false));
            g.fillRoundedRectangle (title, rad);
        }
        if (st == theme::Style::Retro) theme::bevel (g, title.withX (r.getX()).withWidth (r.getWidth()), false, 0.8f);
        if (st == theme::Style::Clay)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.3f), r.getX(), title.getY(), juce::Colours::transparentWhite, r.getX(), title.getY() + 28.0f, false));
            g.fillRoundedRectangle (r.withTop (title.getY()), rad);
        }

        auto titleText = title.reduced (6, 0);
        { juce::Rectangle<float> pb, mb; if (clipButtons (whole, pb, mb)) titleText.setRight (pb.getX() - 3.0f); }
        if (c.locked)
        {
            // padlock
            auto lk = titleText.removeFromRight (12).withSizeKeepingCentre (9, 10);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.fillRoundedRectangle (lk.withTrimmedTop (4), 1.5f);
            juce::Path shackle;
            shackle.addCentredArc (lk.getCentreX(), lk.getY() + 4, 3.0f, 3.2f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (shackle, juce::PathStrokeType (1.4f));
        }
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.setFont (theme::font (11.5f, true));
        g.drawText (c.name + (c.pitch.active && c.pitch.hasChanges() ? (c.pitch.bypass ? "  -  pitch (bypassed)" : "  -  pitch edited") : ""),
                    titleText.toNearestInt(), juce::Justification::centredLeft, true);

        auto content = r.reduced (2, 3);
        g.saveState();
        g.reduceClipRegion (content.toNearestInt());

        if (c.type == Clip::Type::Audio && c.audio != nullptr)
        {
            // waveform from the cached peak overview
            const auto& peaks = c.audio->peaks;
            const int numPeaks = (int) peaks.size() / 2;
            // pixel -> beat -> seconds into the clip (the tempo can change under it)
            const auto& prj = owner.ctx.project;
            const double clipStartSec = prj.secondsAt (c.startBeat);
            auto secondsAtPixel = [&] (double px) { return prj.secondsAt (juce::jmax (0.0, owner.xToBeat ((float) px))) - clipStartSec; };
            const double peaksPerSecond = c.audio->sampleRate / AudioData::peakBlock;
            const float mid = content.getCentreY(), half = content.getHeight() * 0.5f;
            g.setColour (t.colour.brighter (0.4f).withAlpha (0.85f));

            const int px0 = (int) juce::jmax (content.getX(), 0.0f);
            const int px1 = (int) juce::jmin (content.getRight(), (float) getWidth());
            for (int px = px0; px < px1; ++px)
            {
                const double s0 = c.offsetSeconds + secondsAtPixel (px - (r.getX() - owner.beatToX (c.startBeat)));
                const double s1 = c.offsetSeconds + secondsAtPixel (px + 1 - (r.getX() - owner.beatToX (c.startBeat)));
                int p0 = (int) (s0 * peaksPerSecond), p1 = juce::jmax (p0 + 1, (int) (s1 * peaksPerSecond));
                p0 = juce::jlimit (0, numPeaks, p0); p1 = juce::jlimit (0, numPeaks, p1);
                float lo = 0, hi = 0;
                for (int k = p0; k < p1; ++k) { lo = juce::jmin (lo, peaks[(size_t) k * 2]); hi = juce::jmax (hi, peaks[(size_t) k * 2 + 1]); }
                g.drawVerticalLine (px, mid - hi * half, mid - lo * half + 1);
            }
        }
        else if (c.type == Clip::Type::Midi)
            drawNotes (g, c.notes, c.lengthBeats, content, t.colour.brighter (0.5f));
        g.restoreState();

        auto full = r.withTop (title.getY());
        {
            float w = selected ? 2.0f : 1.0f;
            auto edge = juce::Colours::black.withAlpha (0.4f);
            if (st == theme::Style::Sticker || st == theme::Style::Flat) { w = selected ? 3.0f : 2.0f; edge = juce::Colours::black.withAlpha (0.9f); }
            if (st == theme::Style::Glass) edge = t.colour.brighter (0.4f).withAlpha (0.8f);
            if (st == theme::Style::Hairline) edge = t.colour.withAlpha (0.9f);
            if (st == theme::Style::Clay) edge = juce::Colours::transparentBlack;
            if (st == theme::Style::Block) { edge = juce::Colour (0xff111111); w = selected ? 3.5f : 2.5f; }
            g.setColour (selected ? (st == theme::Style::Flat ? theme::text : juce::Colours::white) : edge);
            g.drawRoundedRectangle (full.reduced (0.5f), rad, w);
            if (st == theme::Style::Retro && ! selected) theme::bevel (g, full, false, 0.6f);
        }
        if (selected && ! c.locked)
        {
            // trim handles on both sides
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.fillRoundedRectangle (full.getX() + 2, full.getCentreY() - 9, 3, 18, 1.5f);
            g.fillRoundedRectangle (full.getRight() - 5, full.getCentreY() - 9, 3, 18, 1.5f);
        }
        if (c.muted)
        {
            g.endTransparencyLayer();
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.setFont (theme::font (10.0f, true));
            g.drawText ("MUTED", whole.withTrimmedTop (16).reduced (6, 2), juce::Justification::bottomLeft);
        }
        drawClipButtons (g, t, c, whole);
    }

    void drawNotes (juce::Graphics& g, const std::vector<MidiNote>& notes, double lengthBeats, juce::Rectangle<float> content, juce::Colour col)
    {
        if (notes.empty()) return;
        int lo = 127, hi = 0;
        for (auto& n : notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        lo -= 2; hi += 2;
        const float nh = juce::jmin (6.0f, content.getHeight() / (float) (hi - lo + 1));
        g.setColour (col);
        for (auto& n : notes)
        {
            if (n.start >= lengthBeats || n.start < 0) continue;
            const float x = content.getX() + (float) (n.start * owner.pixelsPerBeat);
            const float w = (float) (juce::jmin (n.length, lengthBeats - n.start) * owner.pixelsPerBeat);
            const float y = content.getBottom() - (float) (n.pitch - lo + 1) / (float) (hi - lo + 1) * content.getHeight();
            g.fillRect (x, y, juce::jmax (1.5f, w - 1), juce::jmax (1.5f, nh - 1));
        }
    }

    // what's being recorded, drawn as it forms
    void drawRecording (juce::Graphics& g)
    {
        AudioEngine::RecordingPreview rec;
        if (! owner.ctx.engine.getRecordingPreview (rec)) return;
        auto& p = owner.ctx.project;
        auto rowOf = [&] (int trackId) { for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i]->id == trackId) return i; return -1; };
        auto box = [&] (int row, double b0, double b1)
        {
            return juce::Rectangle<float> (owner.beatToX (b0), (float) (owner.trackTop (row) - owner.scrollY + 3),
                                           juce::jmax (4.0f, owner.beatToX (b1) - owner.beatToX (b0)), (float) owner.laneH (row) - 7);
        };
        auto frame = [&] (juce::Rectangle<float> r, const juce::String& label)
        {
            g.setColour (theme::record.withAlpha (0.22f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (theme::record.withAlpha (0.9f));
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.5f);
            g.setFont (theme::font (11.0f, true));
            g.drawText (label, r.withHeight (16).reduced (6, 0).toNearestInt(), juce::Justification::centredLeft, true);
        };

        if (const int row = rowOf (rec.instrumentTrackId); row >= 0)
        {
            const double bar = std::floor (rec.startBeat / p.beatsPerBar) * p.beatsPerBar;
            auto r = box (row, bar, juce::jmax (rec.nowBeat, bar + 0.25));
            frame (r, "Recording...");
            std::vector<MidiNote> rel = rec.notes;
            for (auto& n : rel) n.start -= bar;
            drawNotes (g, rel, rec.nowBeat - bar + 1.0, r.withTrimmedTop (16).reduced (2, 3), theme::text);
        }
        for (auto& a : rec.audio)
        {
            const int row = rowOf (a.trackId);
            if (row < 0) continue;
            auto r = box (row, rec.startBeat, juce::jmax (rec.nowBeat, rec.startBeat + 0.05));
            frame (r, "Recording...");
            auto content = r.withTrimmedTop (16).reduced (2, 3);
            const float mid = content.getCentreY(), half = content.getHeight() * 0.5f;
            g.setColour (theme::text.withAlpha (0.85f));
            const int n = (int) a.peaks.size();
            for (int px = 0; px < (int) content.getWidth() && n > 0; ++px)
            {
                const int k0 = px * n / juce::jmax (1, (int) content.getWidth());
                const int k1 = juce::jmax (k0 + 1, (px + 1) * n / juce::jmax (1, (int) content.getWidth()));
                float pk = 0;
                for (int k = k0; k < k1 && k < n; ++k) pk = juce::jmax (pk, a.peaks[(size_t) k]);
                pk = juce::jmin (1.0f, pk);
                g.drawVerticalLine ((int) content.getX() + px, mid - pk * half, mid + pk * half + 1);
            }
        }
    }

    enum class Edge { None, Left, Right };
    struct Hit { TrackPtr track; ClipPtr clip; int trackIndex = -1; Edge edge = Edge::None; };

    Hit hitTestClip (juce::Point<int> pos) const
    {
        Hit h;
        auto& p = owner.ctx.project;
        const auto row = owner.rowAt (pos.y);
        h.trackIndex = row.track;
        if (h.trackIndex < 0 || h.trackIndex >= (int) p.tracks.size() || row.lane >= 0) { h.trackIndex = -1; return h; }
        h.track = p.tracks[(size_t) h.trackIndex];
        for (int k = (int) h.track->clips.size(); --k >= 0;)
        {
            auto& c = h.track->clips[(size_t) k];
            auto b = getClipBounds (h.trackIndex, *c);
            if (b.contains (pos.toFloat()))
            {
                h.clip = c;
                const float grip = juce::jmin (8.0f, b.getWidth() / 4.0f);
                h.edge = pos.x > b.getRight() - grip ? Edge::Right : pos.x < b.getX() + grip ? Edge::Left : Edge::None;
                return h;
            }
        }
        return h;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (auto hit = owner.rowAt (e.y); hit.track >= 0 && hit.lane >= 0 && owner.rowTrack (hit.track) != nullptr)
        {
            auto rt = owner.rowTrack (hit.track);
            auto& lane = rt->automation[(size_t) hit.lane];
            const int top = hit.laneTop - owner.scrollY;
            const int pi = pointAt (*rt, lane, top, e.getPosition());
            const int handle = pi < 0 ? curveHandleAt (lane, top, e.getPosition()) : -1;
            const int seg = pi < 0 ? segmentAt (lane, top, e.getPosition()) : -1;
            if (handle != hoverHandle || hit.lane != hoverHandleLane || rt->id != hoverHandleTrack)
            {
                hoverHandle = handle; hoverHandleLane = hit.lane; hoverHandleTrack = rt->id;
                repaint();
            }
            if (handle >= 0)
            {
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                setTooltip ("Drag to bend this line; double-click to straighten it");
            }
            else if (pi >= 0)
            {
                setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                setTooltip ("Drag to move (Shift: off the grid), Shift-click to add to the selection, double-click to type a value, Alt-click to delete, right-click for more");
            }
            else if (seg >= 0 && e.mods.isAltDown())
            {
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                setTooltip ("Drag up or down to bend this line");
            }
            else
            {
                setMouseCursor (e.mods.isCommandDown() ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
                setTooltip ("Click to add a point. Shift-drag to select points, Cmd/Ctrl-drag to draw, drag a line's middle handle to bend it, right-click for shapes");
            }
            return;
        }
        if (hoverHandle >= 0) { hoverHandle = -1; repaint(); }
        auto h = hitTestClip (e.getPosition());
        if (h.clip == nullptr && owner.resizeRowAt (e.y) >= 0)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            setTooltip ("Drag to make the track taller or shorter");
            return;
        }
        juce::Rectangle<float> pb, mb;
        if (h.clip != nullptr && clipButtons (getClipBounds (h.trackIndex, *h.clip), pb, mb)
            && (pb.expanded (1.5f).contains (e.position) || mb.expanded (1.5f).contains (e.position)))
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip (pb.expanded (1.5f).contains (e.position) ? "Play this clip on its own" : "Mute this clip");
            return;
        }
        setTooltip ({});
        if (h.clip == nullptr)          setMouseCursor (juce::MouseCursor::NormalCursor);
        else if (h.clip->locked)        setMouseCursor (juce::MouseCursor::NormalCursor);
        else if (h.edge != Edge::None)  setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        else if (! e.mods.isAnyModifierKeyDown() && inLowerHalf (h, e.getPosition())) setMouseCursor (juce::MouseCursor::IBeamCursor);   // select a part
        else if (e.mods.isAltDown())    setMouseCursor (juce::MouseCursor::CopyingCursor);   // Option-drag makes a copy
        else                            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    // a selected part of clips: Delete / Backspace (the Mac's delete key), and Cmd/Ctrl + C, X, V,
    // handled right here so they work however the menus treat those keys
    bool keyPressed (const juce::KeyPress& k) override
    {
        auto& ctx = owner.ctx;
        if (hasPointSelection())
        {
            // selected automation points: Delete, Cmd/Ctrl + C, X, V, A, the arrows (sideways by the grid,
            // up and down by a little, more with Shift), Escape lets go
            const auto code = k.getKeyCode();
            const auto mods = k.getModifiers();
            if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && ! mods.isAnyModifierKeyDown()) { deleteSelectedPoints(); return true; }
            if (code == juce::KeyPress::escapeKey) { clearPointSelection(); return true; }
            if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
            {
                const double step = owner.getGridStep() > 0 ? owner.getGridStep() : 0.25;
                nudgePoints (code == juce::KeyPress::leftKey ? -step : step, 0.0f);
                return true;
            }
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
            {
                const float dv = mods.isShiftDown() ? 0.1f : 0.01f;
                nudgePoints (0.0, code == juce::KeyPress::upKey ? dv : -dv);
                return true;
            }
            if (mods.isCommandDown())
            {
                const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) code);
                if (ch == 'c') { copySelectedPoints (false); return true; }
                if (ch == 'x') { copySelectedPoints (true); return true; }
                if (ch == 'v') { pastePoints(); return true; }
                if (ch == 'a') { selectAllPoints(); return true; }
            }
        }
        else if (pointSel.lane >= 0 && ! pointClipboard.empty() && k.getModifiers().isCommandDown()
                 && juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) k.getKeyCode()) == 'v')
        {
            if (pastePoints()) return true;
        }
        if (! ctx.hasPartSelection()) return false;
        const auto code = k.getKeyCode();
        if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && ! k.getModifiers().isAnyModifierKeyDown())
        { owner.deletePart(); return true; }
        if (k.getModifiers().isCommandDown())
        {
            const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) code);
            if (ch == 'c') { owner.copySelection(); return true; }
            if (ch == 'x') { owner.cutSelection(); return true; }
        }
        return false;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragLaneTrack = dragLane = -1;
        autoDrag = AutoDrag::None;
        mode = Mode::None;
        dragging = false;
        selectOnlyOnUp = false;
        duplicateOnDrag = false;
        resizing = false;
        origs.clear();
        // the bottom edge of a track: make it taller or shorter
        if (! e.mods.isPopupMenu() && hitTestClip (e.getPosition()).clip == nullptr)
            if (const int row = owner.resizeRowAt (e.y); row >= 0)
            {
                resizing = true;
                owner.beginRowResize (row);
                return;
            }
        juce::Component::beginDragAutoRepeat (40);   // keeps scrolling while a drag rests at an edge
        if (automationMouseDown (e)) return;
        clearPointSelection();   // a click anywhere else lets go of the selected points
        grabKeyboardFocus();

        auto& ctx = owner.ctx;
        auto& p = ctx.project;
        auto h = hitTestClip (e.getPosition());
        // right-click inside the selected part: what to do with it
        if (e.mods.isPopupMenu() && ctx.hasPartSelection() && h.track != nullptr
            && std::find (ctx.rangeTracks.begin(), ctx.rangeTracks.end(), h.track->id) != ctx.rangeTracks.end())
        {
            const double at = owner.xToBeat ((float) e.x);
            if (at >= ctx.rangeStart && at <= ctx.rangeEnd)
            {
                juce::Component::SafePointer<TimelineView> tv (&owner);
                juce::PopupMenu m;
                m.addSectionHeader ("Selected part");
                const bool mac = (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX) != 0;
                const auto cmdKey = [mac] (const char* k) { return (mac ? juce::String::fromUTF8 ("\xe2\x8c\x98") : juce::String ("Ctrl+")) + k; };
                juce::PopupMenu::Item cutItem ("Cut this part");   cutItem.shortcutKeyDescription = cmdKey ("X"); cutItem.action = [tv] { if (tv) tv->cutSelection(); };
                juce::PopupMenu::Item copyItem ("Copy this part"); copyItem.shortcutKeyDescription = cmdKey ("C"); copyItem.action = [tv] { if (tv) tv->copySelection(); };
                juce::PopupMenu::Item delItem ("Delete this part"); delItem.shortcutKeyDescription = mac ? juce::String::fromUTF8 ("\xe2\x8c\xab") : juce::String ("Delete");
                delItem.action = [tv] { if (tv) tv->deletePart(); };
                m.addItem (cutItem); m.addItem (copyItem); m.addItem (delItem);
                m.addSeparator();
                m.addItem ("Split at its edges", [tv]
                {
                    if (! tv) return;
                    auto& c = tv->ctx;
                    c.project.beginEdit();
                    for (int tid : c.rangeTracks)
                        if (auto t = c.project.findTrack (tid))
                        {
                            std::vector<ClipPtr> clips;
                            { const juce::ScopedLock sl (c.project.lock); clips = t->clips; }
                            for (auto& cl : clips)
                                for (double cut : { c.rangeEnd, c.rangeStart })   // the end first, so the clip keeps the start
                                    if (! cl->locked && cut > cl->startBeat + 1.0e-6 && cut < cl->getEndBeat (c.project.tempo()) - 1.0e-6)
                                        c.project.splitClip (cl->id, cut);
                        }
                    c.rangeStart = c.rangeEnd = -1;
                    c.rangeTracks.clear();
                    tv->repaint();
                });
                m.addItem ("Loop this part", [tv] { if (tv) tv->loopSelection(); });
                m.showMenuAsync ({});
                return;
            }
        }
        ctx.rangeTracks.clear();
        downBeat = owner.xToBeat ((float) e.x);
        downRow = h.trackIndex;
        {
            const auto rh = owner.rowAt (e.y);
            downGlobalLane = (h.trackIndex >= 0 && rh.lane < 0) ? owner.globalLane (h.trackIndex, rh.clipLane) : -1;
        }

        if (h.clip != nullptr && ! e.mods.isPopupMenu())
        {
            juce::Rectangle<float> pb, mb;
            if (clipButtons (getClipBounds (h.trackIndex, *h.clip), pb, mb))
            {
                if (pb.expanded (1.5f).contains (e.position))
                {
                    ctx.engine.playClip (h.clip->id);   // a second press stops it
                    owner.repaint();
                    return;
                }
                if (mb.expanded (1.5f).contains (e.position))
                {
                    p.beginEdit();
                    {
                        const juce::ScopedLock sl (p.lock);
                        h.clip->muted = ! h.clip->muted;
                    }
                    p.changed();
                    if (ctx.notify) ctx.notify (h.clip->muted ? "Clip muted" : "Clip unmuted");
                    owner.repaint();
                    return;
                }
            }
        }
        ctx.trackPicked = false;
        if (h.clip != nullptr)
        {
            if (e.mods.isPopupMenu())
            {
                if (! ctx.isClipSelected (h.clip->id)) ctx.selectClip (h.clip->id);
                owner.repaint();
                showClipMenu (h.clip, downBeat);
                return;
            }
            // Shift + drag an audio clip's edge: stretch it (warp) to a new length, keeping its pitch
            if (e.mods.isShiftDown() && h.edge != Edge::None && h.clip->type == Clip::Type::Audio && ! h.clip->locked)
            {
                ctx.selectClip (h.clip->id);
                anchor = h.clip;
                mode = h.edge == Edge::Left ? Mode::StretchLeft : Mode::StretchRight;
                stretchStart = h.clip->startBeat;
                stretchLen = h.clip->getLengthBeats (p.tempo());
                stretchTrack = h.trackIndex;
                owner.repaint();
                return;
            }
            if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                ctx.toggleClipSelection (h.clip->id);
                owner.repaint();
                return;
            }
            // a plain drag in the lower half of a clip selects a part of it (the upper half moves the clip)
            if (! e.mods.isAnyModifierKeyDown() && h.edge == Edge::None && inLowerHalf (h, e.getPosition()))
            {
                mode = Mode::Part;
                anchor = h.clip;
                const double b = juce::jmax (0.0, ctx.snapBeat (downBeat, owner.getSnap()));
                partDownBeat = b;
                ctx.clearClipSelection();
                ctx.rangeStart = ctx.rangeEnd = b;
                ctx.rangeTracks = { h.track->id };
                // its track becomes the selected one, so a copied part pastes back onto the same instrument
                if (ctx.selectedTrackId != h.track->id) ctx.selectTrack (h.track->id);
                owner.repaint();
                return;
            }
            if (! ctx.isClipSelected (h.clip->id)) ctx.selectClip (h.clip->id);
            else { selectOnlyOnUp = true; ctx.selectedClipId = h.clip->id; if (ctx.onSelectionChanged) ctx.onSelectionChanged(); }

            anchor = h.clip;
            if (h.clip->locked)
            {
                // a locked clip can't move, but a click on it still puts the playhead there
                ctx.engine.setPositionBeats (juce::jmax (0.0, ctx.snapBeat (downBeat, owner.playheadSnap())));
                owner.repaint();
                return;
            }
            mode = h.edge == Edge::Left ? Mode::TrimLeft : h.edge == Edge::Right ? Mode::TrimRight : Mode::Move;
            duplicateOnDrag = mode == Mode::Move && e.mods.isAltDown();   // Option (Alt) + drag: drag copies, the originals stay

            auto remember = [&] (ClipPtr c)
            {
                TrackPtr t;
                p.findClip (c->id, &t);
                int index = -1;
                for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i] == t) index = i;
                origs.push_back ({ c, c->startBeat, c->offsetSeconds, c->lengthSeconds, c->lengthBeats, c->notes, index, c->lane });
            };
            if (mode == Mode::Move)
            {
                for (int id : ctx.getSelectedClips())
                    if (auto c = p.findClip (id); c != nullptr && ! c->locked) remember (c);
            }
            else remember (h.clip);
        }
        else
        {
            if (e.mods.isPopupMenu())
            {
                if (h.track != nullptr)
                {
                    ctx.selectTrack (h.track->id);
                    menuLane = owner.rowAt (e.y).clipLane;
                    showLaneMenu (h.track, owner.ctx.snapBeat (downBeat, owner.getSnap()));
                }
                return;
            }
            if (h.track != nullptr) ctx.selectTrack (h.track->id);
            marqueeStartSelection = e.mods.isShiftDown() ? ctx.getSelectedClips() : std::vector<int>();
            if (! e.mods.isShiftDown()) ctx.clearClipSelection();
            ctx.rangeStart = ctx.rangeEnd = -1;
            ctx.engine.setPositionBeats (juce::jmax (0.0, owner.ctx.snapBeat (downBeat, owner.playheadSnap())));
            mode = Mode::Marquee;
            marquee = {};
            marqueeAnchorBeat = owner.xToBeat ((float) e.x);
            marqueeAnchorY = e.y + owner.scrollY;
        }
        owner.repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (resizing) { owner.dragRowResize (e.getDistanceFromDragStartY()); return; }
        if (autoDrag != AutoDrag::None) { automationMouseDrag (e); return; }
        if (mode == Mode::None || e.mods.isPopupMenu()) return;
        if (! dragging)
        {
            if (e.getDistanceFromDragStart() < 3) return;
            dragging = true;
            selectOnlyOnUp = false;
            if (mode != Mode::Marquee && mode != Mode::Part) owner.ctx.project.beginEdit();
            if (duplicateOnDrag) makeDragCopies();
        }
        // near an edge (or past it): the view scrolls, and the drag carries on into what comes into view
        owner.autoScrollWhileDragging (e.getPosition(), mode != Mode::StretchLeft && mode != Mode::StretchRight);

        auto& ctx = owner.ctx;
        auto& p = ctx.project;
        // Command (Ctrl) while dragging: move freely, off the grid
        const double snap = e.mods.isCommandDown() || e.mods.isCtrlDown() ? 0.0 : owner.getSnap();
        const double raw = owner.xToBeat ((float) e.x) - downBeat;

        if (mode == Mode::Part)
        {
            const double b = juce::jmax (0.0, ctx.snapBeat (owner.xToBeat ((float) e.x), snap));
            ctx.rangeStart = juce::jmin (partDownBeat, b);
            ctx.rangeEnd = juce::jmax (partDownBeat, b);
            // across tracks too, if the drag goes up or down
            const auto rh = owner.rowAt (e.y);
            const int r1 = rh.track >= 0 ? rh.track : downRow;
            ctx.rangeTracks.clear();
            for (int i = juce::jmin (downRow, r1); i <= juce::jmax (downRow, r1); ++i)
                if (i >= 0 && i < (int) p.tracks.size() && ! p.tracks[(size_t) i]->isSubmix) ctx.rangeTracks.push_back (p.tracks[(size_t) i]->id);
            owner.repaint();
            return;
        }
        if (mode == Mode::StretchLeft || mode == Mode::StretchRight)
        {
            if (anchor == nullptr) return;
            const double origLen = anchor->getLengthBeats (p.tempo()), minLen = 0.125;
            if (mode == Mode::StretchRight)
            {
                stretchStart = anchor->startBeat;
                stretchLen = juce::jlimit (juce::jmax (minLen, origLen * 0.25), origLen * 4.0, ctx.snapBeat (anchor->startBeat + origLen + raw, snap) - anchor->startBeat);
            }
            else
            {
                const double end = anchor->startBeat + origLen;
                const double ns = juce::jlimit (juce::jmax (0.0, end - origLen * 4.0), end - juce::jmax (minLen, origLen * 0.25), ctx.snapBeat (anchor->startBeat + raw, snap));
                stretchStart = ns;
                stretchLen = end - ns;
            }
            owner.repaint();
            return;
        }
        if (mode == Mode::Marquee)
        {
            // the corner where the drag began stays put in the song while the view scrolls
            const juce::Point<float> anchor (owner.beatToX ((float) marqueeAnchorBeat), (float) (marqueeAnchorY - owner.scrollY));
            marquee = juce::Rectangle<float> (anchor, e.position);
            double b0 = owner.xToBeat (marquee.getX()), b1 = owner.xToBeat (marquee.getRight());
            ctx.rangeStart = juce::jmax (0.0, ctx.snapBeat (b0, snap));
            ctx.rangeEnd = juce::jmax (ctx.rangeStart, ctx.snapBeat (b1, snap));
            std::vector<int> ids = marqueeStartSelection;
            for (int i = 0; i < (int) p.tracks.size(); ++i)
                for (auto& c : p.tracks[(size_t) i]->clips)
                    if (getClipBounds (i, *c).intersects (marquee)) ids.push_back (c->id);
            ctx.setClipSelection (ids);
            owner.repaint();
            return;
        }

        const juce::ScopedLock sl (p.lock);
        if (mode == Mode::Move)
        {
            const Orig* a = nullptr;
            for (auto& o : origs) if (o.clip == anchor) a = &o;
            if (a == nullptr) return;
            double delta = ctx.snapBeat (a->start + raw, snap) - a->start;
            for (auto& o : origs) delta = juce::jmax (delta, -o.start);   // nothing before the start of the song

            // move between tracks and lanes (every clip shifts by the same number of lanes, onto tracks of its kind)
            int laneDelta = 0;
            if (const auto rh = owner.rowAt (e.y); rh.track >= 0 && rh.track < (int) p.tracks.size() && rh.lane < 0 && downGlobalLane >= 0)
            {
                laneDelta = owner.globalLane (rh.track, rh.clipLane) - downGlobalLane;
                for (auto& o : origs)
                {
                    int ti = -1, ln = 0;
                    if (o.trackIndex < 0 || ! owner.fromGlobalLane (owner.globalLane (o.trackIndex, o.lane) + laneDelta, ti, ln)
                        || p.tracks[(size_t) ti]->type != p.tracks[(size_t) o.trackIndex]->type
                        || p.tracks[(size_t) ti]->isSubmix) { laneDelta = 0; break; }
                }
            }
            for (auto& o : origs)
            {
                o.clip->startBeat = o.start + delta;
                if (o.trackIndex < 0) continue;
                int ti = o.trackIndex, ln = o.lane;
                owner.fromGlobalLane (owner.globalLane (o.trackIndex, o.lane) + laneDelta, ti, ln);
                auto target = p.tracks[(size_t) ti];
                o.clip->lane = ln;
                TrackPtr current;
                p.findClip (o.clip->id, &current);
                if (current != nullptr && target != current)
                {
                    auto& v = current->clips;
                    v.erase (std::remove (v.begin(), v.end(), o.clip), v.end());
                    target->clips.push_back (o.clip);
                    if (o.clip == anchor) { ctx.selectedTrackId = target->id; ctx.selectedTracks = { target->id }; }
                }
            }
        }
        else if (! origs.empty())
        {
            auto& o = origs.front();
            auto& c = *o.clip;
            const double origLen = c.type == Clip::Type::Midi ? o.lenBeats : p.beatAt (p.secondsAt (o.start) + o.lenSec) - o.start;
            const double minLen = juce::jmax (0.0625, snap > 0 ? juce::jmin (snap, 0.25) : 0.0625);
            if (mode == Mode::TrimRight)
            {
                const double newEnd = ctx.snapBeat (o.start + origLen + raw, snap);
                const double lenBeats = juce::jmax (minLen, newEnd - o.start);
                if (c.type == Clip::Type::Midi) c.lengthBeats = lenBeats;
                else if (c.audio != nullptr)    c.lengthSeconds = juce::jmin (p.secondsAt (o.start + lenBeats) - p.secondsAt (o.start), c.audio->getLengthSeconds() - o.offset);
            }
            else   // TrimLeft: the end stays put
            {
                const double end = o.start + origLen;
                double newStart = ctx.snapBeat (o.start + raw, snap);
                newStart = juce::jmin (newStart, end - minLen);
                newStart = juce::jmax (newStart, 0.0);
                if (c.type == Clip::Type::Audio) newStart = juce::jmax (newStart, p.beatAt (juce::jmax (0.0, p.secondsAt (o.start) - o.offset)));   // can't go before the file starts
                const double d = newStart - o.start;
                c.startBeat = newStart;
                if (c.type == Clip::Type::Midi)
                {
                    c.lengthBeats = o.lenBeats - d;
                    c.notes = o.notes;
                    for (auto& n : c.notes) n.start -= d;   // the notes stay where they are in the song
                }
                else
                {
                    const double ds = p.secondsAt (newStart) - p.secondsAt (o.start);
                    c.offsetSeconds = o.offset + ds;
                    c.lengthSeconds = o.lenSec - ds;
                }
            }
        }
        owner.repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (resizing) { resizing = false; owner.endRowResize(); return; }
        if (autoDrag != AutoDrag::None) { automationMouseUp(); return; }
        if (mode == Mode::Part)
        {
            auto& ctx = owner.ctx;
            if (! dragging || ! ctx.hasRange())
            {
                // just a click: select the clip and put the playhead there
                ctx.rangeStart = ctx.rangeEnd = -1;
                ctx.rangeTracks.clear();
                if (anchor != nullptr) ctx.selectClip (anchor->id);
                ctx.engine.setPositionBeats (juce::jmax (0.0, ctx.snapBeat (downBeat, owner.playheadSnap())));
            }
            dragging = false;
            mode = Mode::None;
            anchor = nullptr;
            owner.repaint();
            return;
        }
        if ((mode == Mode::StretchLeft || mode == Mode::StretchRight) && anchor != nullptr)
        {
            const auto& prj = owner.ctx.project;
            const double newSec = prj.secondsAt (stretchStart + stretchLen) - prj.secondsAt (stretchStart);
            if (dragging && std::abs (newSec - anchor->lengthSeconds) > 0.005)
            {
                juce::MouseCursor::showWaitCursor();
                if (clipops::stretch (owner.ctx.project, anchor->id, newSec))
                {
                    { const juce::ScopedLock sl (owner.ctx.project.lock); anchor->startBeat = stretchStart; }
                    owner.ctx.project.changed();
                    if (owner.ctx.notify)
                        owner.ctx.notify ("Stretched to " + juce::String (stretchLen, 2) + " beats (" + juce::String (newSec, 2) + " s), same pitch");
                }
                juce::MouseCursor::hideWaitCursor();
            }
            dragging = false;
            mode = Mode::None;
            anchor = nullptr;
            owner.repaint();
            return;
        }
        if (dragging && mode == Mode::Move && ! origs.empty())
        {
            // the automation under the clips goes with them (or is copied, for Option-drag copies)
            auto& p = owner.ctx.project;
            std::vector<ClipSpan> before;
            for (auto& o : origs)
            {
                if (o.trackIndex < 0 || o.trackIndex >= (int) p.tracks.size()) continue;
                const double end = o.clip->type == Clip::Type::Midi ? o.start + o.lenBeats : p.beatAt (p.secondsAt (o.start) + o.lenSec);
                before.push_back ({ o.clip->id, p.tracks[(size_t) o.trackIndex]->id, o.start, end });
            }
            owner.automationAfterMove (before, duplicateOnDrag);
        }
        if (dragging && mode != Mode::Marquee) owner.ctx.project.changed();
        // a plain click on a clip also puts the playhead there (a click on empty space already does)
        if (! dragging && mode != Mode::Marquee && mode != Mode::None && ! e.mods.isAnyModifierKeyDown())
            owner.ctx.engine.setPositionBeats (juce::jmax (0.0, owner.ctx.snapBeat (downBeat, owner.playheadSnap())));
        if (! dragging && selectOnlyOnUp && anchor != nullptr) owner.ctx.selectClip (anchor->id);
        if (mode == Mode::Marquee && ! dragging) owner.ctx.rangeStart = owner.ctx.rangeEnd = -1;
        marquee = {};
        dragging = false;
        mode = Mode::None;
        origs.clear();
        anchor = nullptr;
        owner.repaint();
    }

    // Option-drag: copies take the originals' place in the drag (and in the selection); the originals stay put
    void makeDragCopies()
    {
        auto& p = owner.ctx.project;
        std::vector<int> ids;
        for (auto& o : origs)
        {
            if (o.trackIndex < 0 || o.trackIndex >= (int) p.tracks.size()) continue;
            Clip src;
            {
                const juce::ScopedLock sl (p.lock);
                src = *o.clip;
            }
            if (auto copy = p.addClipCopy (p.tracks[(size_t) o.trackIndex]->id, src, o.start))
            {
                if (o.clip == anchor) anchor = copy;
                o.clip = copy;
                ids.push_back (copy->id);
            }
        }
        if (! ids.empty())
        {
            owner.ctx.setClipSelection (ids);
            if (anchor != nullptr) owner.ctx.selectedClipId = anchor->id;
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        // double-click an automation point: type its exact value
        if (auto hit = owner.rowAt (e.y); hit.track >= 0 && hit.lane >= 0 && owner.rowTrack (hit.track) != nullptr)
        {
            auto rt = owner.rowTrack (hit.track);
            auto& lane = rt->automation[(size_t) hit.lane];
            if (const int pi = pointAt (*rt, lane, hit.laneTop - owner.scrollY, e.getPosition()); pi >= 0)
                askPointValue (rt, hit.lane, pi);
            else if (const int h = curveHandleAt (lane, hit.laneTop - owner.scrollY, e.getPosition()); h >= 0)
                setSegmentShape (rt->id, hit.lane, { h }, 0.0f, false);   // double-click a curve handle: straight again
            return;
        }
        auto h = hitTestClip (e.getPosition());
        if (h.clip != nullptr)
        {
            if (owner.ctx.openEditor) owner.ctx.openEditor (h.clip->id);
            return;
        }
        if (h.track != nullptr && h.track->type == Track::Type::Instrument)
        {
            auto& p = owner.ctx.project;
            const double bar = std::floor (owner.xToBeat ((float) e.x) / p.beatsPerBar) * p.beatsPerBar;
            p.beginEdit();
            if (auto c = p.addMidiClip (h.track->id, bar, p.beatsPerBar))
            {
                owner.ctx.selectClip (c->id);
                if (owner.ctx.openEditor) owner.ctx.openEditor (c->id);
            }
        }
    }

    void showClipMenu (ClipPtr clip, double atBeat)
    {
        auto& ctx = owner.ctx;
        const auto sel = ctx.getSelectedClips();
        const bool many = sel.size() > 1;
        bool anyUnlocked = false, allLocked = true, joinable = false;
        std::map<int, int> perTrack;
        for (int id : sel)
        {
            TrackPtr t;
            if (auto c = ctx.project.findClip (id, &t))
            {
                anyUnlocked = anyUnlocked || ! c->locked;
                allLocked = allLocked && c->locked;
                if (t != nullptr && ! c->locked) joinable = joinable || ++perTrack[t->id] > 1;
            }
        }
        const auto key = [] (const char* k) { return juce::String (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX ? juce::String::fromUTF8 ("\xe2\x8c\x98") : juce::String ("Ctrl+")) + k; };
        juce::Component::SafePointer<TimelineView> tv (&owner);
        const int id = clip->id;
        const double snapped = ctx.snapBeat (atBeat, owner.getSnap());

        juce::PopupMenu m;
        m.addSectionHeader (many ? juce::String ((int) sel.size()) + " clips" : clip->name);
        m.addItem (clip->type == Clip::Type::Midi ? "Edit notes" : "Edit (pitch, warp, noise, parts)", [tv, id] { if (tv && tv->ctx.openEditor) tv->ctx.openEditor (id); });
        m.addItem (juce::String::fromUTF8 ("\xe2\x96\xb6  Play this clip"), [tv, id] { if (tv) tv->ctx.engine.playClip (id); });
        m.addSeparator();
        juce::PopupMenu::Item cut ("Cut");        cut.shortcutKeyDescription = key ("X"); cut.isEnabled = anyUnlocked; cut.action = [tv] { if (tv) tv->cutSelection(); };
        juce::PopupMenu::Item copy ("Copy");      copy.shortcutKeyDescription = key ("C"); copy.action = [tv] { if (tv) tv->copySelection(); };
        juce::PopupMenu::Item paste ("Paste here"); paste.shortcutKeyDescription = key ("V"); paste.isEnabled = ! ctx.clipboard.empty();
        paste.action = [tv, snapped] { if (tv) tv->pasteAt (snapped); };
        juce::PopupMenu::Item dup ("Duplicate");  dup.shortcutKeyDescription = key ("D"); dup.action = [tv] { if (tv) tv->duplicateSelection(); };
        m.addItem (cut); m.addItem (copy); m.addItem (paste); m.addItem (dup);
        m.addSeparator();
        m.addItem ("Split here", ! clip->locked, false, [tv, id, snapped] { if (tv) { tv->ctx.project.beginEdit(); tv->ctx.project.splitClip (id, snapped); } });
        juce::PopupMenu::Item split ("Split at playhead"); split.shortcutKeyDescription = "S"; split.isEnabled = anyUnlocked;
        split.action = [tv] { if (tv) tv->splitSelection (tv->ctx.engine.getPositionBeats()); };
        m.addItem (split);
        juce::PopupMenu::Item join ("Join into one clip"); join.shortcutKeyDescription = key ("J"); join.isEnabled = joinable;
        join.action = [tv] { if (tv) tv->joinSelection(); };
        m.addItem (join);
        juce::PopupMenu::Item rev ("Reverse"); rev.shortcutKeyDescription = key ("R"); rev.isEnabled = anyUnlocked;
        rev.action = [tv] { if (tv) tv->reverseSelection(); };
        m.addItem (rev);
        juce::PopupMenu::Item lock (allLocked ? "Unlock" : "Lock"); lock.shortcutKeyDescription = key ("L");
        lock.action = [tv] { if (tv) tv->toggleLockSelection(); };
        m.addItem (lock);
        m.addItem ("Rename...", ! many, false, [tv, id] { if (tv) tv->renameClip (id); });
        m.addItem ("Loop this", [tv] { if (tv) tv->loopSelection(); });
        if (clip->type == Clip::Type::Audio)
            m.addItem ("Fit to the song's tempo and key", ! many && ! clip->locked, false, [tv, id]
            {
                if (! tv || ! tv->ctx.fitClipToSong) return;
                if (const auto what = tv->ctx.fitClipToSong (id, false); what.isNotEmpty() && tv->ctx.notify) tv->ctx.notify (what);
            });
        if (clip->type == Clip::Type::Audio && ! many)
        {
            m.addSubMenu ("Warp (stretch, same pitch)", audioedit::warpMenu (ctx, id), ! clip->locked);
            {
                // the selected audio clips, when this one is among them; else just this one
                std::vector<int> targets;
                const auto sel = ctx.getSelectedClips();
                if (std::find (sel.begin(), sel.end(), id) != sel.end())
                    for (int s : sel) if (auto sc = ctx.project.findClip (s); sc != nullptr && sc->type == Clip::Type::Audio) targets.push_back (s);
                if (targets.empty()) targets = { id };
                m.addSubMenu (targets.size() > 1 ? "Quantize audio (" + juce::String ((int) targets.size()) + " clips)" : juce::String ("Quantize audio"),
                              audioedit::quantizeMenu (ctx, targets, owner.getGridStep()), ! clip->locked);
            }
            m.addSubMenu ("Noise reduction", audioedit::noiseMenu (ctx, id, 0, 0), ! clip->locked);
            m.addItem ("Render to a new clip", [tv, id]
            {
                if (! tv) return;
                tv->ctx.project.beginEdit();
                const int nid = clipops::newClipFromRange (tv->ctx.project, id, -1, -1);
                if (nid >= 0) tv->ctx.selectClip (nid);
                if (tv->ctx.notify) tv->ctx.notify (nid >= 0 ? "Rendered to a new track below" : "Couldn't render that clip");
            });
        }
        if (clip->type == Clip::Type::Audio)
            m.addItem ("Make an instrument from this sound...", ! many, false, [tv, id]
            {
                if (tv && tv->ctx.makeInstrumentFromClip) tv->ctx.makeInstrumentFromClip (id);
            });
        m.addSeparator();
        juce::PopupMenu::Item del ("Delete"); del.shortcutKeyDescription = "Delete"; del.isEnabled = anyUnlocked;
        del.action = [tv] { if (tv) tv->deleteSelection(); };
        m.addItem (del);
        m.showMenuAsync ({});
    }

    void showLaneMenu (TrackPtr track, double beat)
    {
        auto& p = owner.ctx.project;
        juce::Component::SafePointer<TimelineView> tv (&owner);
        juce::PopupMenu m;
        m.addItem ("Paste here", ! owner.ctx.clipboard.empty(), false, [tv, beat] { if (tv) tv->pasteAt (beat); });
        if (track->type == Track::Type::Instrument)
        {
            m.addItem ("New MIDI clip here", [this, &p, id = track->id, beat, lane = menuLane]
            {
                p.beginEdit();
                if (auto c = p.addMidiClip (id, beat, p.beatsPerBar))
                {
                    { const juce::ScopedLock sl (p.lock); c->lane = lane; }
                    owner.ctx.selectClip (c->id);
                }
            });
            // a drum track: ready-made grooves, by style
            if (track->instrument != nullptr && track->instrument->type == "builtin:drums")
            {
                juce::PopupMenu patterns;
                juce::StringArray genres;
                for (auto& pat : drumpatterns::all()) genres.addIfNotAlreadyThere (pat.genre);
                for (auto& g : genres)
                {
                    patterns.addSectionHeader (g.toUpperCase());
                    for (int i = 0; i < (int) drumpatterns::all().size(); ++i)
                    {
                        const auto& pat = drumpatterns::all()[(size_t) i];
                        if (pat.genre != g) continue;
                        patterns.addItem (pat.name + (pat.bars > 1 ? "  (2 bars)" : ""), [this, &p, id = track->id, beat, i, lane = menuLane]
                        {
                            const auto& pt = drumpatterns::all()[(size_t) i];
                            const double start = std::floor (beat / p.beatsPerBar + 1.0e-9) * p.beatsPerBar;   // on the bar line
                            p.beginEdit();
                            if (auto c = p.addMidiClip (id, start, pt.bars * 4.0))
                            {
                                {
                                    const juce::ScopedLock sl (p.lock);
                                    c->lane = lane;
                                    c->notes = pt.notes;
                                    c->name = pt.name;
                                }
                                p.changed();
                                owner.ctx.selectClip (c->id);
                            }
                        });
                    }
                }
                m.addSubMenu ("New drum pattern here", patterns);
            }
        }
        else
            m.addItem ("Import audio here...", [this, id = track->id, beat, lane = menuLane]
            {
                chooser = std::make_unique<juce::FileChooser> ("Import audio", juce::File(), owner.ctx.project.audioCache.formats.getWildcardForAllFormats());
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [this, id, beat, lane] (const juce::FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile())
                    {
                        owner.ctx.project.beginEdit();
                        if (auto c = owner.ctx.project.addAudioClip (id, fc.getResult(), beat))
                            if ([&] { const juce::ScopedLock sl (owner.ctx.project.lock); c->lane = lane; return true; }() && owner.ctx.fitClipToSong)
                                if (const auto what = owner.ctx.fitClipToSong (c->id, true); what.isNotEmpty() && owner.ctx.notify) owner.ctx.notify (what);
                    }
                });
            });
        m.addItem ("Select all clips on this track", [tv, track]
        {
            if (! tv) return;
            std::vector<int> ids;
            for (auto& c : track->clips) ids.push_back (c->id);
            tv->ctx.setClipSelection (ids);
            tv->repaint();
        });
        m.addItem ("Loop the highlighted area", owner.ctx.hasRange(), false, [tv] { if (tv) tv->loopSelection(); });
        m.addSeparator();
        m.addItem (itemWithKey ("Add lane", "K", track->numLanes < 16, [tv, id = track->id] { if (tv) tv->addClipLane (id); }));
        if (menuLane > 0)
            m.addItem ("Remove lane " + juce::String (menuLane + 1), [tv, id = track->id, lane = menuLane] { if (tv) tv->removeClipLane (id, lane); });
        m.showMenuAsync ({});
    }

    juce::Rectangle<float> marquee;

private:
    enum class Mode { None, Move, TrimLeft, TrimRight, Marquee, StretchLeft, StretchRight, Part };
    double partDownBeat = 0;
    bool inLowerHalf (const Hit& h, juce::Point<int> pos) const
    {
        const auto b = getClipBounds (h.trackIndex, *h.clip);
        return (float) pos.y > b.getY() + b.getHeight() * 0.5f;
    }
    double stretchStart = 0, stretchLen = 0;   // Shift-dragging an edge: the stretched clip, in beats
    int stretchTrack = -1;
    struct Orig { ClipPtr clip; double start, offset, lenSec, lenBeats; std::vector<MidiNote> notes; int trackIndex; int lane = 0; };
    TimelineView& owner;
    Mode mode = Mode::None;
    std::vector<Orig> origs;
    ClipPtr anchor;
    std::vector<int> marqueeStartSelection;
    double marqueeAnchorBeat = 0;
    int marqueeAnchorY = 0;
    bool resizing = false;
    double downBeat = 0;
    int downRow = -1;
    int downGlobalLane = -1;
    int menuLane = 0;
    bool dragging = false, selectOnlyOnUp = false, duplicateOnDrag = false;
    int dragLaneTrack = -1, dragLane = -1, dragLaneTop = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};

// =============================================================================
TimelineView::TimelineView (AppContext& c) : ctx (c)
{
    ruler = std::make_unique<Ruler> (*this);
    strip = std::make_unique<SongStrip> (*this);
    lanes = std::make_unique<Lanes> (*this);
    addAndMakeVisible (*ruler);
    addAndMakeVisible (*strip);
    addAndMakeVisible (stripLabel);
    stripLabel.setText (juce::String (juce::CharPointer_UTF8 ("MARKERS\nTEMPO")), juce::dontSendNotification);
    stripLabel.setFont (theme::font (9.5f, true));
    stripLabel.setColour (juce::Label::textColourId, theme::textDim);
    stripLabel.setJustificationType (juce::Justification::centredRight);
    stripLabel.setBorderSize ({});
    addAndMakeVisible (*lanes);
    addAndMakeVisible (headerHolder);
    for (auto* b : { &addTrackButton, &addMasterButton })
    {
        addAndMakeVisible (*b);
        b->getProperties().set ("compact", true);
    }
    addTrackButton.setTooltip ("Add a track: audio, instrument, vocoder, sampler or submix");
    addTrackButton.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem ("Audio track", [this] { addAudioButton.triggerClick(); });
        m.addItem ("Instrument track", [this] { addInstrumentButton.triggerClick(); });
        m.addItem ("Vocoder", [this] { addVocoderButton.triggerClick(); });
        m.addItem ("Sampler", [this] { addSamplerButton.triggerClick(); });
        m.addSeparator();
        m.addItem ("Submix (group tracks and mix them together)", [this] { addSubmixTrack(); });
        juce::PopupMenu ret;
        sends::addReturnItems (ret, ctx, 0);
        m.addSubMenu ("Return (a shared reverb or delay tracks send to)", ret);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addTrackButton));
    };
    addVocoderButton.setTooltip ("Add a track with the Vocoder, already listening to your vocal track");
    addSamplerButton.setTooltip ("Add a track with the Sampler, ready to play (drop any sound on it)");
    addMasterButton.setTooltip ("Show or hide the master track, for master volume and effect automation");
    addMasterButton.onClick = [this]
    {
        ctx.project.beginEdit();
        ctx.project.showMaster = ! ctx.project.showMaster;
        ctx.project.changed();
    };
    addAudioButton.setTooltip ("Add an audio track for recording or loops");
    addInstrumentButton.setTooltip ("Add a virtual instrument track you play with MIDI");
    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    hScroll.addListener (this);
    vScroll.addListener (this);
    hScroll.setAutoHide (false);
    lanes->setInterceptsMouseClicks (true, false);

    ctx.project.addChangeListener (this);
    rebuild();
    startTimerHz (30);
}

TimelineView::~TimelineView()
{
    ctx.project.removeChangeListener (this);
}

int TimelineView::numRows() const { return (int) ctx.project.tracks.size() + (ctx.project.showMaster ? 1 : 0); }

TrackPtr TimelineView::rowTrack (int row) const
{
    const int n = (int) ctx.project.tracks.size();
    if (row >= 0 && row < n) return ctx.project.tracks[(size_t) row];
    if (row == n && ctx.project.showMaster) return ctx.project.master;
    return nullptr;
}

int TimelineView::numClipLanes (int i) const
{
    auto t = rowTrack (i);
    return t == nullptr || t->isMaster ? 1 : juce::jlimit (1, 16, t->numLanes);
}

int TimelineView::globalLane (int trackIndex, int lane) const
{
    int g = 0;
    for (int k = 0; k < trackIndex && k < (int) ctx.project.tracks.size(); ++k) g += numClipLanes (k);
    return g + lane;
}

bool TimelineView::fromGlobalLane (int global, int& trackIndex, int& lane) const
{
    if (global < 0) return false;
    for (int k = 0; k < (int) ctx.project.tracks.size(); ++k)
    {
        const int n = numClipLanes (k);
        if (global < n) { trackIndex = k; lane = global; return true; }
        global -= n;
    }
    return false;
}

void TimelineView::addSubmixTrack()
{
    // a new submix right above the selected track, with that track already in it
    auto& p = ctx.project;
    p.beginEdit();
    auto sel = p.findTrack (ctx.selectedTrackId);
    int index = -1;
    for (int i = 0; i < (int) p.tracks.size(); ++i) if (sel != nullptr && p.tracks[(size_t) i] == sel) index = i;
    const bool takeSelected = sel != nullptr && ! sel->isSubmix && ! sel->isMaster && sel->submixId == 0;
    auto sub = p.addSubmix ({}, takeSelected ? index : -1);
    if (takeSelected) p.setSubmix (sel->id, sub->id);
    ctx.selectTrack (sub->id);
}

void TimelineView::addClipLane (int trackId)
{
    auto t = ctx.project.findTrack (trackId);
    if (t == nullptr || t->isMaster || t->isSubmix || t->numLanes >= 16) return;
    ctx.project.beginEdit();
    { const juce::ScopedLock sl (ctx.project.lock); ++t->numLanes; }
    ctx.project.changed();
}

void TimelineView::removeClipLane (int trackId, int lane)
{
    auto t = ctx.project.findTrack (trackId);
    if (t == nullptr || t->numLanes <= 1 || lane < 0 || lane >= t->numLanes) return;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        auto& v = t->clips;
        v.erase (std::remove_if (v.begin(), v.end(), [lane] (const ClipPtr& c) { return c->lane == lane; }), v.end());
        for (auto& c : v) if (c->lane > lane) --c->lane;
        // muted lanes below this one move up too
        const juce::uint32 m = t->mutedLanes.load();
        const juce::uint32 keep = m & ((1u << lane) - 1u);
        t->mutedLanes = keep | ((m >> (lane + 1)) << lane);
        --t->numLanes;
    }
    ctx.project.changed();
}

void TimelineView::duplicateTrack (int trackId, int insertIndex)
{
    ctx.project.beginEdit();
    const int id = ctx.project.duplicateTrack (trackId, insertIndex);
    if (id > 0) ctx.selectTrack (id);
}

int TimelineView::trackFullHeight (int i) const
{
    auto t = rowTrack (i);
    if (t == nullptr) return Track::defaultHeight;
    int h = clipRowHeight (i);
    for (auto& l : t->automation) if (l.visible) h += laneHeight;
    return h;
}

int TimelineView::trackTop (int i) const
{
    int y = 0;
    for (int k = 0; k < i && k < numRows(); ++k) y += trackFullHeight (k);
    return y;
}

int TimelineView::contentHeight() const { return trackTop (numRows()); }

TimelineView::RowHit TimelineView::rowAt (int yInLanes) const
{
    RowHit hit;
    const int y = yInLanes + scrollY;
    if (y < 0) return hit;
    int top = 0;
    const int n = numRows();
    for (int i = 0; i < n; ++i)
    {
        const int h = trackFullHeight (i);
        if (y < top + h)
        {
            hit.track = i;
            const int clipRows = clipRowHeight (i);
            if (y < top + clipRows) hit.clipLane = juce::jlimit (0, numClipLanes (i) - 1, (y - top) / laneH (i));
            if (y >= top + clipRows)
            {
                int laneTop = top + clipRows;
                const auto& trackLanes = rowTrack (i)->automation;
                for (int l = 0; l < (int) trackLanes.size(); ++l)
                {
                    if (! trackLanes[(size_t) l].visible) continue;
                    if (y < laneTop + laneHeight) { hit.lane = l; hit.laneTop = laneTop; break; }
                    laneTop += laneHeight;
                }
            }
            return hit;
        }
        top += h;
    }
    hit.track = (int) ctx.project.tracks.size() + (ctx.project.showMaster ? 1 : 0);   // below the last row
    return hit;
}

double TimelineView::visibleGridStep() const
{
    // the same lines the lanes draw: the grid, doubled until lines are at least 6 px apart; between beats only when zoomed in
    double step = juce::jmax (getGridStep(), 1.0 / 64.0);
    while (step * pixelsPerBeat < 6.0) step *= 2.0;
    if (pixelsPerBeat < 60 && step < 1.0) step = 1.0;
    return step;
}

double TimelineView::playheadSnap() const
{
    // a click puts the playhead on the nearest line you can see: bars when zoomed out, beats, then finer as you zoom in
    return ctx.snapOn ? visibleGridStep() : 0.0;
}

juce::Point<int> TimelineView::toLanes (const juce::Component* from, juce::Point<int> p) const { return lanes->getLocalPoint (from, p); }

int TimelineView::laneH (int row) const
{
    auto t = rowTrack (row);
    return t == nullptr ? Track::defaultHeight : juce::jlimit (Track::minHeight, Track::maxHeight, t->height);
}

int TimelineView::resizeRowAt (int yInLanes) const
{
    // the bottom edge of a track's clip lanes (automation lanes keep their own size)
    const int y = yInLanes + scrollY;
    for (int i = 0; i < numRows(); ++i)
    {
        const int edge = trackTop (i) + clipRowHeight (i);
        if (y >= edge - 3 && y <= edge + 2) return i;   // clips end 4 px above the edge, so this never takes a clip's bottom
        if (edge > y + 4) break;
    }
    return -1;
}

void TimelineView::beginRowResize (int row)
{
    auto t = rowTrack (row);
    if (t == nullptr) { resizingRow = -1; return; }
    resizingRow = row;
    resizeStartHeight = laneH (row);
    ctx.project.beginEdit();
}

void TimelineView::dragRowResize (int dy)
{
    auto t = rowTrack (resizingRow);
    if (t == nullptr) return;
    const int lanesN = juce::jmax (1, numClipLanes (resizingRow));
    const int h = juce::jlimit (Track::minHeight, Track::maxHeight, resizeStartHeight + juce::roundToInt ((float) dy / (float) lanesN));
    if (h == t->height) return;
    t->height = h;
    ctx.project.dirty = true;
    updateScrollBars();
    layoutHeaders();
    repaint();
}

void TimelineView::endRowResize()
{
    if (resizingRow < 0) return;
    resizingRow = -1;
    ctx.project.changed();
}

bool TimelineView::autoScrollWhileDragging (juce::Point<int> inLanes, bool horizontally)
{
    // the nearer the edge (or the further past it), the faster
    auto speed = [] (int over) { return juce::jlimit (-60, 60, (over > 0 ? 1 : -1) * (4 + std::abs (over) / 2)); };
    const int edge = 20;
    int dy = 0, dx = 0;
    if (inLanes.y < edge) dy = speed (inLanes.y - edge);
    else if (inLanes.y > lanes->getHeight() - edge) dy = speed (inLanes.y - (lanes->getHeight() - edge));
    if (horizontally)
    {
        if (inLanes.x < edge && scrollX > 0) dx = speed (inLanes.x - edge);
        else if (inLanes.x > lanes->getWidth() - edge) dx = speed (inLanes.x - (lanes->getWidth() - edge));
    }
    const int maxY = juce::jmax (0, contentHeight() + 40 - lanes->getHeight());   // as far as the scroll bar goes
    const int newY = juce::jlimit (0, juce::jmax (maxY, scrollY), scrollY + dy);
    const double newX = juce::jmax (0.0, scrollX + dx);
    if (newY == scrollY && std::abs (newX - scrollX) < 0.5) return false;
    scrollY = newY;
    scrollX = newX;
    updateScrollBars();
    layoutHeaders();
    repaint();
    return true;
}

double TimelineView::getSnap() const
{
    return ctx.snapOn ? getGridStep() : 0.0;
}

double TimelineView::getGridStep() const
{
    if (ctx.gridBeats > 0) return ctx.gridBeats;
    if (pixelsPerBeat >= 120) return 0.25;
    if (pixelsPerBeat >= 60)  return 0.5;
    if (pixelsPerBeat >= 14)  return 1.0;
    return (double) ctx.project.beatsPerBar;
}

void TimelineView::rebuild()
{
    headers.clear();
    for (int i = 0; i < numRows(); ++i)
        headerHolder.addAndMakeVisible (headers.add (new TrackHeader (*this, rowTrack (i))));
    addMasterButton.setButtonText (ctx.project.showMaster ? juce::String::fromUTF8 ("\xe2\x80\x93 Master") : juce::String ("+ Master"));
    layoutHeaders();
    updateScrollBars();
    repaint();
}

void TimelineView::paintOverChildren (juce::Graphics& g)
{
    if (trackDropLine < 0) return;
    const int n = (int) ctx.project.tracks.size();
    const int y = rulerHeight + (trackDropLine < n ? trackTop (trackDropLine) : trackTop (n)) - scrollY;
    g.setColour (theme::accent);
    g.fillRect (0, y - 1, getWidth() - 12, 3);
    g.fillEllipse (2.0f, (float) y - 4.5f, 9.0f, 9.0f);
}

void TimelineView::layoutHeaders()
{
    for (int i = 0; i < headers.size(); ++i)
        headers[i]->setBounds (0, trackTop (i) - scrollY, headerWidth, trackFullHeight (i));
}

void TimelineView::resized()
{
    auto r = getLocalBounds();
    auto bottom = r.removeFromBottom (12);
    vScroll.setBounds (r.removeFromRight (12).withTrimmedTop (rulerHeight));
    auto top = r.removeFromTop (rulerHeight);
    auto stripRow = top.removeFromBottom (2 * stripRowHeight);
    auto corner = top.removeFromLeft (headerWidth).reduced (4, 3);
    addTrackButton.setBounds (corner.removeFromLeft (76));
    corner.removeFromLeft (4);
    addMasterButton.setBounds (corner.removeFromLeft (76));
    ruler->setBounds (top);
    stripLabel.setBounds (stripRow.removeFromLeft (headerWidth).reduced (8, 0));
    strip->setBounds (stripRow);
    headerHolder.setBounds (r.removeFromLeft (headerWidth));
    lanes->setBounds (r);
    hScroll.setBounds (bottom.withTrimmedLeft (headerWidth).withTrimmedRight (12));
    layoutHeaders();
    updateScrollBars();
}

void TimelineView::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.0f, true));
    juce::ignoreUnused (g);
}

void TimelineView::updateScrollBars()
{
    const double contentBeats = juce::jmax (ctx.project.getEndBeat() + 32.0, xToBeat ((float) lanes->getWidth()) + 8.0, 128.0);
    hScroll.setRangeLimits (0, contentBeats * pixelsPerBeat, juce::dontSendNotification);
    hScroll.setCurrentRange (scrollX, lanes->getWidth(), juce::dontSendNotification);

    const int contentH = contentHeight() + 40;
    scrollY = juce::jlimit (0, juce::jmax (0, contentH - lanes->getHeight()), scrollY);   // fewer or shorter tracks: don't stay scrolled past them
    vScroll.setRangeLimits (0, juce::jmax (contentH, lanes->getHeight()), juce::dontSendNotification);
    vScroll.setCurrentRange (scrollY, lanes->getHeight(), juce::dontSendNotification);
}

void TimelineView::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &hScroll) scrollX = start;
    else                 scrollY = (int) start;
    layoutHeaders();
    repaint();
}

void TimelineView::zoom (float factor, int aroundX)
{
    if (aroundX < 0) aroundX = lanes->getWidth() / 2;
    const double beatAt = xToBeat ((float) aroundX);
    pixelsPerBeat = juce::jlimit (3.0, 400.0, pixelsPerBeat * factor);
    scrollX = juce::jmax (0.0, beatAt * pixelsPerBeat - aroundX);
    updateScrollBars();
    repaint();
}

// ---- clip editing ----
namespace
{
    std::vector<int> unlockedOnly (Project& p, const std::vector<int>& ids)
    {
        std::vector<int> v;
        for (int id : ids) if (auto c = p.findClip (id); c != nullptr && ! c->locked) v.push_back (id);
        return v;
    }
}

void TimelineView::deletePart()
{
    auto& p = ctx.project;
    const double a = ctx.rangeStart, b = ctx.rangeEnd;
    p.beginEdit();
    int changed = 0;
    std::vector<ClipSpan> cut;
    for (int tid : ctx.rangeTracks)
    {
        auto t = p.findTrack (tid);
        if (t == nullptr) continue;
        std::vector<ClipPtr> clips;
        { const juce::ScopedLock sl (p.lock); clips = t->clips; }
        for (auto& c : clips)
        {
            if (c->locked) continue;
            const double s = c->startBeat, e = c->getEndBeat (p.tempo());
            if (e <= a + 1.0e-9 || s >= b - 1.0e-9) continue;
            ++changed;
            cut.push_back ({ c->id, tid, juce::jmax (a, s), juce::jmin (b, e) });
            if (a <= s && b >= e) { p.removeClip (c->id); continue; }      // all of it
            if (a > s && b < e)                                             // the middle: split twice, drop the middle
            {
                if (auto mid = p.splitClip (c->id, a)) { p.splitClip (mid->id, b); p.removeClip (mid->id); }
                continue;
            }
            if (a <= s) { p.splitClip (c->id, b); p.removeClip (c->id); continue; }   // the start
            if (auto right = p.splitClip (c->id, a)) p.removeClip (right->id);       // the end
        }
    }
    automationAfterRemove (cut);
    ctx.rangeStart = ctx.rangeEnd = -1;
    ctx.rangeTracks.clear();
    ctx.clearClipSelection();
    if (ctx.notify) ctx.notify (changed > 0 ? juce::String ("Part deleted") : juce::String ("Nothing there to delete"));
    repaint();
}

void TimelineView::deleteSelection()
{
    if (lanes->hasPointSelection()) { lanes->deleteSelectedPoints(); return; }
    if (ctx.hasPartSelection()) { deletePart(); return; }
    if (ctx.getSelectedClips().empty())
    {
        // no clip selected: the track whose header was clicked last goes
        if (ctx.trackPicked) deleteSelectedTracks();
        return;
    }
    const auto ids = unlockedOnly (ctx.project, ctx.getSelectedClips());
    if (ids.empty()) { if (ctx.notify) ctx.notify ("That clip is locked: unlock it first (Cmd+L)"); return; }
    ctx.project.beginEdit();
    const auto spans = spansOf (ids);
    for (int id : ids) ctx.project.removeClip (id);
    automationAfterRemove (spans);
    ctx.clearClipSelection();
}

void TimelineView::deleteTrack (int trackId)
{
    auto t = ctx.project.findTrack (trackId);
    if (t == nullptr || t->isMaster) return;
    const auto name = t->name;
    ctx.project.beginEdit();
    ctx.project.removeTrack (trackId);
    ctx.trackPicked = false;
    ctx.selectedTrackId = -1;
    ctx.selectedTracks.clear();
    if (ctx.onSelectionChanged) ctx.onSelectionChanged();
    if (ctx.notify) ctx.notify ("Deleted the track \"" + name + "\" (Undo brings it back)");
    repaint();
}

void TimelineView::deleteSelectedTracks()
{
    const auto ids = ctx.getSelectedTracks();
    if (ids.size() <= 1) { deleteTrack (ctx.selectedTrackId); return; }
    ctx.project.beginEdit();   // one undo step for all of them
    for (int id : ids) ctx.project.removeTrack (id);
    ctx.trackPicked = false;
    ctx.selectedTrackId = -1;
    ctx.selectedTracks.clear();
    if (ctx.onSelectionChanged) ctx.onSelectionChanged();
    if (ctx.notify) ctx.notify ("Deleted " + juce::String ((int) ids.size()) + " tracks (Undo brings them back)");
    repaint();
}

void TimelineView::duplicateSelectedTracks()
{
    const auto ids = ctx.getSelectedTracks();
    if (ids.size() <= 1) { if (ctx.project.findTrack (ctx.selectedTrackId) != nullptr) duplicateTrack (ctx.selectedTrackId); return; }
    ctx.project.beginEdit();
    // the copies go together, right under the last selected track, in the same order
    int after = -1;
    for (int i = 0; i < (int) ctx.project.tracks.size(); ++i) if (ctx.project.tracks[(size_t) i]->id == ids.back()) after = i;
    std::set<int> copies;
    int k = 0;
    for (int id : ids)
        if (const int c = ctx.project.duplicateTrack (id, after + 1 + k); c > 0) { copies.insert (c); ++k; }
    if (copies.empty()) return;
    ctx.selectTrack (*copies.begin());
    ctx.selectedTracks = copies;
    repaint();
}

void TimelineView::moveSelectedTracks (int gap)
{
    auto& p = ctx.project;
    const auto ids = ctx.getSelectedTracks();
    std::vector<TrackPtr> block, rest;
    int insertAt = 0;
    for (int i = 0; i < (int) p.tracks.size(); ++i)
    {
        auto& t = p.tracks[(size_t) i];
        if (std::find (ids.begin(), ids.end(), t->id) != ids.end()) block.push_back (t);
        else { if (i < gap) ++insertAt; rest.push_back (t); }
    }
    if (block.empty()) return;
    // a submix moves with its tracks, so it can't be part of a group move: then only the clicked one moves
    for (auto& t : block) if (t->isSubmix) { if (ctx.notify) ctx.notify ("A submix moves with its own tracks: drag it on its own"); return; }
    p.beginEdit();
    // all of them to the end (in order), then one by one into place: each one lands under the one before it
    for (auto& t : block) p.moveTrack (t->id, (int) p.tracks.size() - 1);
    for (int k = 0; k < (int) block.size(); ++k) p.moveTrack (block[(size_t) k]->id, insertAt + k);
    repaint();
}

void TimelineView::duplicateSelection()
{
    const auto ids = ctx.getSelectedClips();
    if (ids.empty()) return;
    ctx.project.beginEdit();
    // the copies go right after the whole selection, keeping their spacing
    const auto cb = clipops::copy (ctx.project, ids, ctx.automationFollowsClips);
    double first = 1.0e9;
    for (int id : ids) if (auto c = ctx.project.findClip (id)) first = juce::jmin (first, c->startBeat);
    ctx.setClipSelection (clipops::paste (ctx.project, cb, first + cb.span, -1));
}

void TimelineView::splitSelection (double beat)
{
    auto ids = unlockedOnly (ctx.project, ctx.getSelectedClips());
    if (ids.empty())   // nothing selected: split whatever is under the playhead on the selected track
        if (auto t = ctx.project.findTrack (ctx.selectedTrackId))
            for (auto& c : t->clips)
                if (! c->locked && beat > c->startBeat && beat < c->getEndBeat (ctx.project.tempo())) ids.push_back (c->id);
    if (ids.empty()) return;
    ctx.project.beginEdit();
    std::vector<int> keep = ids;
    for (int id : ids)
        if (auto right = ctx.project.splitClip (id, beat)) keep.push_back (right->id);
    ctx.setClipSelection (keep);
}

void TimelineView::copySelection()
{
    if (lanes->hasPointSelection()) { lanes->copySelectedPoints (false); return; }
    if (ctx.hasPartSelection())   // a selected part of some clips: just that part
    {
        ctx.clipboard = clipops::copyRange (ctx.project, ctx.rangeTracks, ctx.rangeStart, ctx.rangeEnd, ctx.automationFollowsClips);
        if (ctx.notify) ctx.notify (ctx.clipboard.empty() ? juce::String ("Nothing there to copy") : juce::String ("Part copied"));
        return;
    }
    const auto ids = ctx.getSelectedClips();
    if (! ids.empty()) ctx.clipboard = clipops::copy (ctx.project, ids, ctx.automationFollowsClips);
}

void TimelineView::cutSelection()
{
    if (lanes->hasPointSelection()) { lanes->copySelectedPoints (true); return; }
    if (ctx.hasPartSelection())
    {
        ctx.clipboard = clipops::copyRange (ctx.project, ctx.rangeTracks, ctx.rangeStart, ctx.rangeEnd, ctx.automationFollowsClips);
        if (ctx.clipboard.empty()) return;
        deletePart();
        if (ctx.notify) ctx.notify ("Part cut");
        return;
    }
    const auto ids = unlockedOnly (ctx.project, ctx.getSelectedClips());
    if (ids.empty()) return;
    ctx.clipboard = clipops::copy (ctx.project, ids, ctx.automationFollowsClips);
    ctx.project.beginEdit();
    const auto spans = spansOf (ids);
    for (int id : ids) ctx.project.removeClip (id);
    automationAfterRemove (spans);
    ctx.clearClipSelection();
}

void TimelineView::pasteAt (double beat)
{
    if (lanes->pointSel.lane >= 0 && ! lanes->pointClipboard.empty() && lanes->pastePoints()) return;
    if (ctx.clipboard.empty()) return;
    ctx.project.beginEdit();
    ctx.setClipSelection (clipops::paste (ctx.project, ctx.clipboard, juce::jmax (0.0, beat), ctx.selectedTrackId));
}

void TimelineView::joinSelection()
{
    const auto ids = ctx.getSelectedClips();
    if (ids.size() < 2) return;
    ctx.project.beginEdit();
    const auto made = clipops::join (ctx.project, ids);
    if (! made.empty()) ctx.setClipSelection (made);
}

void TimelineView::reverseSelection()
{
    const auto ids = ctx.getSelectedClips();
    if (ids.empty()) return;
    ctx.project.beginEdit();
    clipops::reverse (ctx.project, ids);
}

void TimelineView::toggleLockSelection()
{
    const auto ids = ctx.getSelectedClips();
    if (ids.empty()) return;
    bool allLocked = true;
    for (int id : ids) if (auto c = ctx.project.findClip (id)) allLocked = allLocked && c->locked;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (int id : ids) if (auto c = ctx.project.findClip (id)) c->locked = ! allLocked;
    }
    ctx.project.changed();
}

void TimelineView::deselectPoints() { lanes->clearPointSelection(); }

void TimelineView::selectAll()
{
    if (lanes->hasPointSelection()) { lanes->selectAllPoints(); return; }
    std::vector<int> ids;
    for (auto& t : ctx.project.tracks) for (auto& c : t->clips) ids.push_back (c->id);
    ctx.setClipSelection (ids);
    repaint();
}

void TimelineView::nudgeSelection (int direction)
{
    if (lanes->hasPointSelection()) { lanes->nudgePoints (getGridStep() * direction, 0.0f); return; }
    const auto ids = unlockedOnly (ctx.project, ctx.getSelectedClips());
    if (ids.empty()) return;
    const double step = getGridStep() * direction;
    for (int id : ids) if (auto c = ctx.project.findClip (id); c != nullptr && c->startBeat + step < -1.0e-9) return;
    ctx.project.beginEdit();
    const auto before = spansOf (ids);
    {
        const juce::ScopedLock sl (ctx.project.lock);
        for (int id : ids) if (auto c = ctx.project.findClip (id)) c->startBeat = juce::jmax (0.0, c->startBeat + step);
    }
    automationAfterMove (before, false);
    ctx.project.changed();
}

void TimelineView::loopSelection()
{
    double a = -1, b = -1;
    if (ctx.hasRange()) { a = ctx.rangeStart; b = ctx.rangeEnd; }
    else
        for (int id : ctx.getSelectedClips())
            if (auto c = ctx.project.findClip (id))
            {
                a = a < 0 ? c->startBeat : juce::jmin (a, c->startBeat);
                b = juce::jmax (b, c->getEndBeat (ctx.project.tempo()));
            }
    if (a < 0 || b <= a) return;
    ctx.project.beginEdit();
    {
        const juce::ScopedLock sl (ctx.project.lock);
        ctx.project.loopStart = a;
        ctx.project.loopEnd = b;
        ctx.project.loopEnabled = true;
    }
    ctx.engine.setPositionBeats (a);
    ctx.project.changed();
}

void TimelineView::renameClip (int clipId)
{
    auto c = ctx.project.findClip (clipId);
    if (c == nullptr) return;
    renameWindow = std::make_unique<juce::AlertWindow> ("Rename clip", "", juce::MessageBoxIconType::NoIcon, this);
    renameWindow->addTextEditor ("name", c->name);
    renameWindow->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this, clipId] (int result)
    {
        const auto name = renameWindow->getTextEditorContents ("name").trim();
        renameWindow.reset();
        if (result != 1 || name.isEmpty()) return;
        if (auto clip = ctx.project.findClip (clipId))
        {
            ctx.project.beginEdit();
            { const juce::ScopedLock sl (ctx.project.lock); clip->name = name; }
            ctx.project.changed();
        }
    }), false);
}

// ---- automation that goes with clips ----
std::vector<TimelineView::ClipSpan> TimelineView::spansOf (const std::vector<int>& ids) const
{
    std::vector<ClipSpan> out;
    for (int id : ids)
    {
        TrackPtr owner;
        if (auto c = ctx.project.findClip (id, &owner); c != nullptr && owner != nullptr)
            out.push_back ({ id, owner->id, c->startBeat, c->getEndBeat (ctx.project.tempo()) });
    }
    return out;
}

void TimelineView::automationAfterMove (const std::vector<ClipSpan>& before, bool copies)
{
    if (! ctx.automationFollowsClips || before.empty()) return;
    auto& p = ctx.project;
    const juce::ScopedLock sl (p.lock);
    struct Job { TrackPtr from, to; double s, e, at; std::vector<autoops::Piece> pieces; };
    std::vector<Job> jobs;
    std::set<int> moving;
    for (auto& b : before) moving.insert (b.clipId);
    for (auto& b : before)
    {
        TrackPtr now;
        auto c = p.findClip (b.clipId, &now);
        auto src = p.findTrack (b.trackId);
        if (c == nullptr || now == nullptr || src == nullptr) continue;
        if (now == src && std::abs (c->startBeat - b.from) < 1.0e-9) continue;   // didn't move
        auto pieces = autoops::copy (*src, b.from, b.to);
        if (! pieces.empty()) jobs.push_back ({ src, now, b.from, b.to, c->startBeat, std::move (pieces) });
    }
    if (! copies)
        for (auto& j : jobs)
        {
            // another clip still there keeps the automation it shares
            bool shared = false;
            for (auto& c : j.from->clips)
                if (moving.count (c->id) == 0 && c->startBeat < j.e - 1.0e-9 && c->getEndBeat (p.tempo()) > j.s + 1.0e-9) shared = true;
            if (! shared) autoops::clear (*j.from, j.s, j.e);
        }
    for (auto& j : jobs) autoops::paste (*j.to, j.pieces, j.at, j.e - j.s, j.from == j.to);
}

void TimelineView::automationAfterRemove (const std::vector<ClipSpan>& removed)
{
    if (! ctx.automationFollowsClips || removed.empty()) return;
    auto& p = ctx.project;
    const juce::ScopedLock sl (p.lock);
    for (auto& r : removed)
    {
        auto t = p.findTrack (r.trackId);
        if (t == nullptr) continue;
        bool shared = false;
        for (auto& c : t->clips) if (c->startBeat < r.to - 1.0e-9 && c->getEndBeat (p.tempo()) > r.from + 1.0e-9) shared = true;
        if (! shared) autoops::clear (*t, r.from, r.to);
    }
}

// ---- markers and tempo ----
void TimelineView::addMarkerAt (double beat, bool askName)
{
    ctx.project.beginEdit();
    const int id = ctx.project.addMarker (beat);
    strip->selectedMarker = id;
    if (askName) renameMarker (id);
}

void TimelineView::renameMarker (int markerId)
{
    auto* m = ctx.project.findMarker (markerId);
    if (m == nullptr) return;
    renameWindow = std::make_unique<juce::AlertWindow> ("Marker", "Its name (Intro, Verse, Chorus...)", juce::MessageBoxIconType::NoIcon, this);
    renameWindow->addTextEditor ("name", m->name);
    renameWindow->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this, markerId] (int result)
    {
        const auto name = renameWindow->getTextEditorContents ("name").trim();
        renameWindow.reset();
        if (result != 1 || name.isEmpty()) return;
        if (auto* mk = ctx.project.findMarker (markerId); mk != nullptr && mk->name != name)
        {
            ctx.project.beginEdit();
            { const juce::ScopedLock sl (ctx.project.lock); if (auto* again = ctx.project.findMarker (markerId)) again->name = name; }
            ctx.project.changed();
        }
    }), false);
}

void TimelineView::editTempoAt (double beat, bool existingChange)
{
    auto& p = ctx.project;
    const bool first = beat < 1.0e-6;
    const double now = p.bpmAt (beat);
    juce::String title = first ? "Starting tempo" : existingChange ? "Tempo change" : "New tempo change";
    const int bar = (int) (beat / p.beatsPerBar) + 1;
    const double inBar = std::fmod (beat, (double) p.beatsPerBar);
    juce::String where = first ? "From the start of the song." : "From bar " + juce::String (bar)
                         + (inBar > 1.0e-6 ? ", beat " + juce::String (inBar + 1.0, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : juce::String()) + ".";
    renameWindow = std::make_unique<juce::AlertWindow> (title, where + " MIDI and the grid stay on their beats; audio keeps its own speed.",
                                                       juce::MessageBoxIconType::NoIcon, this);
    renameWindow->addTextEditor ("bpm", juce::String (now, now == std::floor (now) ? 0 : 2), "BPM:");
    renameWindow->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this, beat] (int result)
    {
        const double v = renameWindow->getTextEditorContents ("bpm").getDoubleValue();
        renameWindow.reset();
        if (result != 1) return;
        if (v < 20.0 || v > 300.0) { if (ctx.notify) ctx.notify ("A tempo between 20 and 300 BPM"); return; }
        const double pos = ctx.engine.getPositionBeats();
        ctx.project.beginEdit();
        ctx.project.setTempoAt (beat, v);
        ctx.engine.setPositionBeats (pos);   // the playhead stays on its beat
        strip->selectedTempo = beat;
    }), false);
}

void TimelineView::jumpToMarker (bool next)
{
    auto& p = ctx.project;
    const double pos = ctx.engine.getPositionBeats();
    double target = next ? -1.0 : 0.0;
    for (auto& m : p.markers)
    {
        if (next && m.beat > pos + 1.0e-6) { target = m.beat; break; }
        if (! next && m.beat < pos - 1.0e-6) target = m.beat;
    }
    if (target < 0) return;
    ctx.engine.setPositionBeats (target);
    const float px = beatToX (target);
    if (px < 0 || px > lanes->getWidth() - 40) { scrollX = juce::jmax (0.0, target * pixelsPerBeat - 60.0); updateScrollBars(); }
    repaint();
}

void TimelineView::zoomToFit()
{
    const double end = juce::jmax (8.0, ctx.project.getEndBeat() + 4.0);
    pixelsPerBeat = juce::jlimit (3.0, 400.0, (lanes->getWidth() > 50 ? lanes->getWidth() - 20 : 900) / end);
    scrollX = 0;
    scrollY = 0;
    updateScrollBars();
    layoutHeaders();
    repaint();
}

void TimelineView::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    // pinch on the trackpad: zoom in / out around the fingers
    zoom (scaleFactor, juce::jmax (0, e.getEventRelativeTo (lanes.get()).x));
}

void TimelineView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // Option or Cmd + scroll zooms (as in Adobe's apps); smooth for trackpads, stepped for wheels
    if (e.mods.isAltDown() || e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;
        zoom (std::exp (juce::jlimit (-0.5f, 0.5f, d * (w.isSmooth ? 2.0f : 1.2f))), juce::jmax (0, e.getEventRelativeTo (lanes.get()).x));
        return;
    }
    float dx = w.deltaX, dy = w.deltaY;
    if (e.mods.isShiftDown()) std::swap (dx, dy);
    scrollX = juce::jmax (0.0, scrollX - dx * 400.0);
    scrollY = juce::jlimit (0, juce::jmax (0, (int) vScroll.getMaximumRangeLimit() - lanes->getHeight()), scrollY - (int) (dy * 300.0f));
    updateScrollBars();
    layoutHeaders();
    repaint();
}

void TimelineView::timerCallback()
{
    // follow the playhead while playing
    if (ctx.engine.isPlaying())
    {
        const float px = beatToX (ctx.engine.getPositionBeats());
        if (px > lanes->getWidth() - 40 || px < 0)
        {
            scrollX = juce::jmax (0.0, ctx.engine.getPositionBeats() * pixelsPerBeat - 60.0);
            updateScrollBars();
        }
    }
    for (auto* h : headers) { h->sync(); h->repaint(); }
    ruler->repaint();
    strip->repaint();
    lanes->repaint();
}

// ---- drag & drop ------------------------------------------------------------
void TimelineView::importFilesAt (const juce::StringArray& files, int x, int y)
{
    auto& p = ctx.project;
    const auto lp = lanes->getLocalPoint (this, juce::Point<int> (x, y));
    double beat = juce::jmax (0.0, ctx.snapBeat (xToBeat ((float) lp.x), getSnap()));
    int ti = trackIndexAtY (lp.y);
    int dropLane = rowAt (lp.y).clipLane;   // dropped on one of the track's lanes
    juce::StringArray fitted;

    // a recorded instrument (from the Library): onto the instrument track it was dropped on, else a new one
    juce::StringArray sounds;
    for (auto& path : files)
    {
        const juce::File f (path);
        if (! f.hasFileExtension ("sfz")) { sounds.add (path); continue; }
        auto target = (ti >= 0 && ti < (int) p.tracks.size()) ? p.tracks[(size_t) ti] : nullptr;
        if (ctx.loadRecordedInstrument)
            ctx.loadRecordedInstrument (target != nullptr && target->type == Track::Type::Instrument ? target->id : -1,
                                        f, f.getParentDirectory().getFileName());
        ti = -1;   // a second one goes on its own track
    }
    if (sounds.size() < files.size())
    {
        dropIndicatorBeat = -1;
        repaint();
        if (sounds.isEmpty()) return;
        importFilesAt (sounds, x, y);
        return;
    }

    p.beginEdit();
    for (auto& path : files)
    {
        juce::File f (path);
        if (! f.existsAsFile()) continue;

        TrackPtr target = (ti >= 0 && ti < (int) p.tracks.size()) ? p.tracks[(size_t) ti] : nullptr;
        if (target == nullptr || target->type != Track::Type::Audio || target->isSubmix)
        {
            const int intoSubmix = target != nullptr && target->isSubmix ? target->id : 0;
            target = p.addTrack (Track::Type::Audio);
            if (intoSubmix != 0) p.setSubmix (target->id, intoSubmix);   // dropped on a submix: a new track inside it
            ti = 0;
            for (int k = 0; k < (int) p.tracks.size(); ++k) if (p.tracks[(size_t) k] == target) ti = k;
            dropLane = 0;
        }
        if (auto c = p.addAudioClip (target->id, f, beat))
        {
            { const juce::ScopedLock sl (p.lock); c->lane = juce::jlimit (0, target->numLanes - 1, dropLane); }
            dropLane = 0;
            ctx.selectClip (c->id);
            // a loop is stretched / moved to fit the song (part of the same undo step)
            if (ctx.fitClipToSong)
                if (const auto what = ctx.fitClipToSong (c->id, true); what.isNotEmpty()) fitted.add (what);
            ++ti;   // several files go onto consecutive tracks
        }
    }
    if (! fitted.isEmpty() && ctx.notify)
        ctx.notify ((fitted.size() > 2 ? fitted.joinIntoString ("\n", 0, 2) + "\n...and " + juce::String (fitted.size() - 2) + " more" : fitted.joinIntoString ("\n"))
                    + "   (undo to keep the original)");
    dropIndicatorBeat = -1;
    repaint();
}

void TimelineView::filesDropped (const juce::StringArray& files, int x, int y)
{
    // a project file (RENASOUND or Mixcraft) opens as a project instead of becoming a clip
    for (auto& path : files)
    {
        const juce::File f (path);
        if (isMidiFile (f) && ctx.addMidiFile)
        {
            // a MIDI file: its parts come in as instrument tracks, at the bar it was dropped on
            const auto lp = lanes->getLocalPoint (this, juce::Point<int> (x, y));
            const double beat = juce::jmax (0.0, std::floor (xToBeat ((float) lp.x) / ctx.project.beatsPerBar) * ctx.project.beatsPerBar);
            ctx.addMidiFile (f, beat);
            return;
        }
        if ((f.hasFileExtension ("renasound") || f.hasFileExtension ("als") || f.getFileExtension().toLowerCase().startsWith (".mx")) && ctx.openProjectFile)
        {
            ctx.openProjectFile (f);
            return;
        }
    }
    importFilesAt (files, x, y);
}

void TimelineView::itemDropped (const SourceDetails& d)
{
    juce::StringArray files;
    files.addTokens (d.description.toString(), "\n", {});
    importFilesAt (files, d.localPosition.x, d.localPosition.y);
}

void TimelineView::itemDragMove (const SourceDetails& d)
{
    const auto lp = lanes->getLocalPoint (this, d.localPosition);
    dropIndicatorBeat = juce::jmax (0.0, ctx.snapBeat (xToBeat ((float) lp.x), getSnap()));
    dropIndicatorTrack = juce::jlimit (0, juce::jmax (0, (int) ctx.project.tracks.size()), trackIndexAtY (lp.y));
    repaint();
}

} // namespace rs
