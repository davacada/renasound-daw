#include "HandleSlider.h"
#include "MixerView.h"
#include "DeviceWindow.h"
#include "InsertList.h"
#include "TrackColours.h"
#include "Sends.h"

namespace rs
{

// =============================================================================
// One send on a strip: how much goes to a return (drag), right-click for pre / post and removing it
class SendSlider : public juce::Slider
{
public:
    SendSlider (AppContext& c, TrackPtr t, int rid) : ctx (c), track (std::move (t)), returnId (rid)
    {
        setSliderStyle (juce::Slider::LinearBar);
        setTextBoxStyle (juce::Slider::TextBoxLeft, true, 0, 0);
        setRange (0.0, 1.5);
        setScrollWheelEnabled (false);
        setDoubleClickReturnValue (true, 0.5);   // -6 dB
        setColour (juce::Slider::trackColourId, theme::accent2.withAlpha (0.45f));
        textFromValueFunction = [this] (double v)
        {
            auto r = ctx.project.findTrack (returnId);
            const Send* s = ctx.project.findSend (*track, returnId);
            return (r != nullptr ? r->name : juce::String ("?")) + "  " + sends::levelText ((float) v) + (s != nullptr && s->preFader ? " PRE" : "");
        };
        valueFromTextFunction = [] (const juce::String& s) { return juce::Decibels::decibelsToGain (s.getDoubleValue()); };
        onDragStart = [this] { ctx.project.beginEdit(); };
        onValueChange = [this]
        {
            const juce::ScopedLock sl (ctx.project.lock);
            for (auto& s : track->sends) if (s.returnId == returnId) s.level = (float) getValue();
            ctx.project.dirty = true;
        };
        setTooltip ("Send to a return: drag to set how much, double-click for -6 dB, right-click for before/after the fader or to remove it");
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) { juce::Slider::mouseDown (e); return; }
        const Send* s = ctx.project.findSend (*track, returnId);
        if (s == nullptr) return;
        juce::PopupMenu m;
        m.addItem ("Before the fader (pre)", true, s->preFader, [&p = ctx.project, tid = track->id, rid = returnId, level = s->level, pre = s->preFader]
                   { p.beginEdit(); p.setSend (tid, rid, level, ! pre); });
        m.addItem ("Remove this send", [&p = ctx.project, tid = track->id, rid = returnId] { p.beginEdit(); p.setSend (tid, rid, -1.0f, false); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void sync()
    {
        if (isMouseButtonDown()) return;
        if (const Send* s = ctx.project.findSend (*track, returnId))
        {
            if (std::abs (getValue() - s->level) > 1.0e-5) setValue (s->level, juce::dontSendNotification);
            updateText();
        }
    }

    AppContext& ctx;
    TrackPtr track;
    const int returnId;
};

class MixerView::Strip : public juce::Component
{
public:
    // track == nullptr means the master strip
    Strip (AppContext& c, TrackPtr t) : ctx (c), track (std::move (t)), inserts (c, track != nullptr ? track->id : -1)
    {
        addAndMakeVisible (fader);
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
        fader.setRange (0.0, 1.5);
        fader.setDoubleClickReturnValue (true, track ? 0.8 : 0.9);
        fader.textFromValueFunction = [] (double v) { return v <= 0.0001 ? juce::String ("-inf") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB"; };
        fader.valueFromTextFunction = [] (const juce::String& s) { return juce::Decibels::decibelsToGain (s.getDoubleValue()); };
        fader.onValueChange = [this]
        {
            const juce::ScopedLock sl (ctx.project.lock);
            if (track) track->volume = (float) fader.getValue();
            else       ctx.project.masterVolume = (float) fader.getValue();
        };

        addAndMakeVisible (insertView);
        insertView.setViewedComponent (&inserts, false);
        insertView.setScrollBarsShown (true, false);
        insertView.setScrollBarThickness (6);

        if (track != nullptr)
        {
            addAndMakeVisible (pan);
            pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            pan.setScrollWheelEnabled (false);   // scrolling the mixer past it mustn't turn it: only a drag does
            pan.setRange (-1.0, 1.0);
            pan.setDoubleClickReturnValue (true, 0.0);
            pan.setTooltip ("Pan (double-click to centre)");
            pan.onValueChange = [this] { const juce::ScopedLock sl (ctx.project.lock); track->pan = (float) pan.getValue(); };

            for (auto* b : { &mute, &solo })
            {
                addAndMakeVisible (b);
                b->setClickingTogglesState (true);
            }
            mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffffb020));
            solo.setColour (juce::TextButton::buttonOnColourId, theme::accent2);
            mute.onClick = [this] { const juce::ScopedLock sl (ctx.project.lock); track->mute = mute.getToggleState(); };
            solo.onClick = [this] { const juce::ScopedLock sl (ctx.project.lock); track->solo = solo.getToggleState(); };

            if (! track->isReturn)
            {
                addAndMakeVisible (addSend);
                addSend.getProperties().set ("compact", true);
                addSend.setTooltip ("Send this track to a return (a shared reverb or delay)");
                addSend.onClick = [this] { sends::menuFor (ctx, track).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addSend)); };
            }
        }
        buildSends();
        sync();
    }

    // one slider per send, rebuilt when the sends change
    void buildSends()
    {
        if (track == nullptr || track->isReturn) return;
        std::vector<int> ids;
        for (auto& s : track->sends)
            if (auto r = ctx.project.findTrack (s.returnId); r != nullptr && r->isReturn) ids.push_back (s.returnId);
        bool same = ids.size() == (size_t) sendSliders.size();
        for (int i = 0; same && i < sendSliders.size(); ++i) same = sendSliders[i]->returnId == ids[(size_t) i];
        if (! same)
        {
            sendSliders.clear();
            for (int id : ids) addAndMakeVisible (sendSliders.add (new SendSlider (ctx, track, id)));
        }
        for (auto* s : sendSliders) s->sync();
    }

    void refresh()
    {
        inserts.refresh();
        buildSends();
        resized();
        repaint();
    }

    void sync()
    {
        // automation drives the fader and pan knob while it plays
        const float av = track ? track->autoVolume.load() : -1.0f;
        if (! fader.isMouseButtonDown())
            fader.setValue (track ? (av >= 0 ? av : track->volume) : ctx.project.masterVolume, juce::dontSendNotification);
        if (track == nullptr) return;
        const float ap = track->autoPan.load();
        if (! pan.isMouseButtonDown()) pan.setValue (ap >= -1.0f ? ap : track->pan, juce::dontSendNotification);
        mute.setToggleState (track->mute, juce::dontSendNotification);
        solo.setToggleState (track->solo, juce::dontSendNotification);
        for (auto* s : sendSliders) s->sync();
        if (const float a = ctx.project.isHeard (*track) ? 1.0f : 0.4f; std::abs (getAlpha() - a) > 0.01f) setAlpha (a);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        r.removeFromTop (26);                       // colour bar + name
        instrumentRow = r.removeFromTop (24);        // instrument (or input label)
        r.removeFromTop (4);
        inputRow = r.removeFromTop (20);             // where the track records from (blank on the master)
        r.removeFromTop (6);
        insertsLabel = r.removeFromTop (14);

        const bool hasSends = track != nullptr && ! track->isReturn;
        const int sendsH = hasSends ? 18 + 19 * sendSliders.size() : 0;
        const int below = (track != nullptr ? 40 : 0) + 72 + sendsH;    // sends, pan row + a usable fader
        const int insertsH = juce::jlimit (InsertList::defaultRowH * 2, juce::jmax (InsertList::defaultRowH * 2, r.getHeight() - below),
                                           inserts.getIdealHeight());
        insertView.setBounds (r.removeFromTop (insertsH));
        inserts.setSize (insertView.getWidth() - (inserts.getIdealHeight() > insertsH ? 7 : 0), inserts.getIdealHeight());
        r.removeFromTop (6);
        sendsLabel = {};
        if (hasSends)
        {
            sendsLabel = r.removeFromTop (16);
            addSend.setBounds (sendsLabel.removeFromRight (22).reduced (0, 1));
            r.removeFromTop (2);
            for (auto* s : sendSliders) { s->setBounds (r.removeFromTop (17)); r.removeFromTop (2); }
        }

        if (track != nullptr)
        {
            auto row = r.removeFromTop (34);
            pan.setBounds (row.removeFromLeft (34));
            row.removeFromLeft (6);
            auto ms = row.withSizeKeepingCentre (row.getWidth(), 22);
            mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0));
            solo.setBounds (ms.reduced (1, 0));
            r.removeFromTop (4);
        }
        meterArea = r.removeFromRight (14).withTrimmedBottom (22);
        fader.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        const bool sel = track != nullptr && ctx.selectedTrackId == track->id;
        theme::surface (g, r.toFloat(), sel ? theme::panelHi.brighter (0.04f) : theme::panelHi, true, sel && theme::style != theme::Style::Studio);
        g.setColour (track ? track->colour : theme::accent);
        if (theme::style == theme::Style::Sticker) r = r.withTrimmedRight (3).reduced (2, 2);
        else if (theme::style == theme::Style::Flat || theme::style == theme::Style::Retro) r = r.reduced (2);
        if (theme::style == theme::Style::Block || theme::style == theme::Style::Tiles) g.fillRect (r.removeFromTop (6));
        else if (theme::style == theme::Style::Clay) g.fillRoundedRectangle (r.reduced (8, 3).removeFromTop (4).toFloat(), 2.0f);
        else g.fillRoundedRectangle (r.removeFromTop (4).toFloat(), juce::jmin (2.0f, theme::radius()));
        if (flash)
        {
            g.setColour (theme::accent);
            g.drawRoundedRectangle (getLocalBounds().reduced (2).toFloat(), 6.0f, 2.0f);
        }

        g.setColour (theme::text);
        g.setFont (theme::font (13.0f, true));
        g.drawText (track ? track->name : juce::String ("MASTER"), getLocalBounds().reduced (8, 0).withTop (8).withHeight (20),
                    juce::Justification::centred, true);

        // instrument slot (instrument tracks) or a quiet label
        auto ir = instrumentRow.toFloat();
        if (track != nullptr && track->type == Track::Type::Instrument)
        {
            const bool hover = instrumentHover;
            g.setColour (hover ? theme::accent.withAlpha (0.28f) : theme::accent.withAlpha (0.16f));
            g.fillRoundedRectangle (ir, 4.0f);
            g.setColour (theme::text);
            g.setFont (theme::font (12.0f, true));
            g.drawText (AppContext::instrumentName (*track), ir.withTrimmedLeft (8).withTrimmedRight (20), juce::Justification::centredLeft, true);
            juce::Path arrow;
            auto a = ir.removeFromRight (18).withSizeKeepingCentre (8, 5);
            arrow.addTriangle (a.getX(), a.getY(), a.getRight(), a.getY(), a.getCentreX(), a.getBottom());
            g.setColour (theme::textDim);
            g.fillPath (arrow);
        }
        else
        {
            g.setColour (theme::textDim);
            g.setFont (theme::font (11.0f, true));
            g.drawText (track == nullptr ? "STEREO OUT" : track->isReturn ? "RETURN" : track->isSubmix ? "SUBMIX" : "AUDIO", ir, juce::Justification::centred);
        }

        if (track != nullptr && track->isReturn)
        {
            int n = 0;
            for (auto& t : ctx.project.tracks) if (ctx.project.findSend (*t, track->id) != nullptr) ++n;
            g.setColour (theme::textDim);
            g.setFont (theme::font (10.5f, true));
            g.drawText (juce::String (n) + (n == 1 ? " track sends" : " tracks send"), inputRow, juce::Justification::centred);
        }
        else if (track != nullptr && track->isSubmix)
        {
            // what plays into it
            int n = 0;
            for (auto& t : ctx.project.tracks) if (t->submixId == track->id && ! t->isSubmix) ++n;
            g.setColour (theme::textDim);
            g.setFont (theme::font (10.5f, true));
            g.drawText (juce::String (n) + (n == 1 ? " track" : " tracks") + " in", inputRow, juce::Justification::centred);
        }
        else if (track != nullptr)
        {
            auto in = inputRow.toFloat();
            g.setColour (inputHover ? theme::text.withAlpha (0.1f) : theme::bg.withAlpha (0.6f));
            g.fillRoundedRectangle (in, 4.0f);
            g.setColour (theme::textDim);
            g.setFont (theme::font (9.5f, true));
            g.drawText ("IN", in.removeFromLeft (24), juce::Justification::centred);
            juce::Path arrow;
            auto a = in.removeFromRight (16).withSizeKeepingCentre (7, 4);
            arrow.addTriangle (a.getX(), a.getY(), a.getRight(), a.getY(), a.getCentreX(), a.getBottom());
            g.fillPath (arrow);
            const auto desc = AudioEngine::describeInput (*track);
            g.setColour (desc == "No input" ? theme::textDim : theme::text);
            g.setFont (theme::font (11.0f, true));
            g.drawText (desc, in, juce::Justification::centredLeft, true);
        }

        g.setColour (theme::textDim);
        g.setFont (theme::font (10.0f, true));
        g.drawText ("EFFECTS", insertsLabel, juce::Justification::centredLeft);
        if (! sendsLabel.isEmpty()) g.drawText (sendSliders.isEmpty() ? "SENDS  (none)" : "SENDS", sendsLabel, juce::Justification::centredLeft);
        if (track != nullptr)
            if (auto sub = ctx.project.submixOf (*track))
            {
                // plays into a submix: its colour down the left edge, and its name by "EFFECTS"
                g.setColour (sub->colour.withAlpha (0.7f));
                g.fillRect (0, 8, 3, getHeight() - 16);
                g.setFont (theme::font (9.5f, true));
                g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92 ") + sub->name.toUpperCase(), insertsLabel, juce::Justification::centredRight, true);
            }

        // stereo meter
        const float l = track ? track->meterL.load() : ctx.project.masterMeterL.load();
        const float rr = track ? track->meterR.load() : ctx.project.masterMeterR.load();
        auto m = meterArea.toFloat();
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = m.removeFromLeft (m.getWidth() / (2 - ch)).reduced (1, 0);
            g.setColour (theme::bg);
            g.fillRect (bar);
            const float lv = juce::jlimit (0.0f, 1.0f, ch == 0 ? l : rr);
            const float db = juce::Decibels::gainToDecibels (lv, -60.0f);
            const float h = bar.getHeight() * juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);
            juce::ColourGradient grad (theme::accent2, 0, bar.getBottom(), theme::record, 0, bar.getY(), false);
            grad.addColour (0.75, juce::Colour (0xffffc247));
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (bar.getBottom() - h));
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool h = isInstrumentTrack() && instrumentRow.contains (e.getPosition());
        if (h != instrumentHover) { instrumentHover = h; repaint (instrumentRow); }
        const bool ih = track != nullptr && inputRow.contains (e.getPosition());
        if (ih != inputHover) { inputHover = ih; repaint (inputRow); }
        setMouseCursor (h || ih ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override { instrumentHover = inputHover = false; repaint(); }

    void showInputMenu()
    {
        juce::PopupMenu m;
        auto& engine = ctx.engine;
        if (track->type == Track::Type::Audio)
        {
            const auto names = engine.getAudioInputNames();
            m.addSectionHeader ("RECORD FROM");
            m.addItem (1, "No input", true, track->audioInput < 0);
            if (names.isEmpty())
                m.addItem (2, "No audio inputs found (check Audio setup)", false);
            if (names.size() > 1)
            {
                m.addSectionHeader ("STEREO");
                for (int i = 0; i + 1 < names.size(); i += 2)
                    m.addItem (200 + i, "In " + juce::String (i + 1) + "+" + juce::String (i + 2) + "   (" + names[i] + " / " + names[i + 1] + ")",
                               true, track->audioInput == i && track->audioInputStereo);
            }
            if (names.size() > 0)
            {
                m.addSectionHeader ("MONO");
                for (int i = 0; i < names.size(); ++i)
                    m.addItem (100 + i, "In " + juce::String (i + 1) + "   (" + names[i] + ")", true, track->audioInput == i && ! track->audioInputStereo);
            }
        }
        else
        {
            const auto names = engine.getMidiInputNames();
            m.addSectionHeader ("PLAY AND RECORD FROM");
            m.addItem (1, "All MIDI (keyboard + devices, when this track is selected)", true, track->midiInput.isEmpty());
            if (names.isEmpty())
                m.addItem (3, "No MIDI devices connected", false);
            else
                m.addSectionHeader ("ONLY THIS DEVICE (always)");
            for (int i = 0; i < names.size(); ++i)
                m.addItem (100 + i, names[i], true, track->midiInput == names[i]);
            m.addSeparator();
            m.addItem (2, "No input", true, track->midiInput == "none");
        }

        juce::Component::SafePointer<Strip> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (inputRow)),
                         [sp] (int id)
        {
            if (sp == nullptr || id == 0) return;
            auto& t = *sp->track;
            auto& c = sp->ctx;
            c.project.beginEdit();
            {
                const juce::ScopedLock sl (c.project.lock);
                if (t.type == Track::Type::Audio)
                {
                    if (id == 1)        t.audioInput = -1;
                    else if (id >= 200) { t.audioInput = id - 200; t.audioInputStereo = true; }
                    else if (id >= 100) { t.audioInput = id - 100; t.audioInputStereo = false; }
                }
                else
                {
                    const auto names = c.engine.getMidiInputNames();
                    if (id == 1)        t.midiInput.clear();
                    else if (id == 2)   t.midiInput = "none";
                    else if (id >= 100) t.midiInput = names[id - 100];
                }
            }
            c.engine.resolveMidiInputs();
            c.project.dirty = true;
            c.project.changed();
        });
    }

    // the top of the strip (colour bar + name): click the bar for colours, right-click for the track menu,
    // drag sideways to move the track
    bool inNameArea (juce::Point<int> p) const { return p.y < 30; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (track == nullptr || ! inNameArea (e.getMouseDownPosition()) || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6) return;
        auto* mv = findParentComponentOfClass<MixerView>();
        if (mv == nullptr) return;
        dragging = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        const int x = e.getEventRelativeTo (&mv->stripHolder).x;
        mv->dropSlot = juce::jlimit (0, mv->strips.size(), (x + MixerView::stripWidth / 2) / MixerView::stripWidth);
        mv->repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto* mv = findParentComponentOfClass<MixerView>();
        if (dragging)
        {
            dragging = false;
            setMouseCursor (juce::MouseCursor::NormalCursor);
            if (mv == nullptr) return;
            const int at = mv->dropSlot;
            mv->dropSlot = -1;
            mv->repaint();
            int from = mv->strips.indexOf (this);
            if (at < 0 || from < 0 || at == from || at == from + 1) return;
            juce::MessageManager::callAsync ([&c = ctx, id = track->id, to = at > from ? at - 1 : at]
            {
                c.project.beginEdit();
                c.project.moveTrack (id, to);
            });
            return;
        }
        if (track != nullptr && ! e.mods.isPopupMenu() && e.getMouseDownPosition().y < 7 && e.getDistanceFromDragStart() < 4)
            trackcolours::show (ctx, track->id, getScreenBounds().withHeight (8));
    }

    void showTrackMenu()
    {
        auto* mv = findParentComponentOfClass<MixerView>();
        const int index = mv != nullptr ? mv->strips.indexOf (this) : -1;
        const int n = (int) ctx.project.tracks.size();
        juce::PopupMenu m;
        m.addItem ("Rename...", [this] { if (ctx.renameTrack) ctx.renameTrack (track->id); });
        m.addItem ("Colour...", [this] { trackcolours::show (ctx, track->id, getScreenBounds().withHeight (30)); });
        m.addSeparator();
        auto move = [&c = ctx, id = track->id] (int to) { c.project.beginEdit(); c.project.moveTrack (id, to); };
        m.addItem ("Move left", index > 0, false, [move, index] { move (index - 1); });
        m.addItem ("Move right", index >= 0 && index < n - 1, false, [move, index] { move (index + 1); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (track != nullptr) ctx.selectTrack (track->id);
        if (track != nullptr && e.mods.isPopupMenu() && inNameArea (e.getPosition())) { showTrackMenu(); return; }
        if (track != nullptr && ! track->isSubmix && inputRow.contains (e.getPosition())) { showInputMenu(); return; }
        if (isInstrumentTrack() && instrumentRow.contains (e.getPosition()))
        {
            // the arrow (or right-click) changes the instrument; the name opens it
            if (e.mods.isPopupMenu() || e.x > instrumentRow.getRight() - 22)
                devicemenus::showInstrumentMenu (ctx, track->id, this);
            else if (ctx.openDevice)
                ctx.openDevice (track->id, track->instrument, true);
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (track != nullptr && e.y < 30 && ctx.renameTrack) ctx.renameTrack (track->id);
    }

    bool isInstrumentTrack() const { return track != nullptr && track->type == Track::Type::Instrument; }

    AppContext& ctx;
    TrackPtr track;
    HandleSlider fader;    // moves only when its handle is grabbed
    juce::Slider pan;
    juce::TextButton mute { "M" }, solo { "S" }, addSend { "+" };
    juce::OwnedArray<SendSlider> sendSliders;
    juce::Rectangle<int> sendsLabel;
    juce::Viewport insertView;
    InsertList inserts;
    juce::Rectangle<int> meterArea, instrumentRow, inputRow, insertsLabel;
    bool instrumentHover = false, inputHover = false, flash = false, dragging = false;
};

// =============================================================================
MixerView::MixerView (AppContext& c) : ctx (c)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true);
    masterStrip = std::make_unique<Strip> (ctx, nullptr);
    addAndMakeVisible (*masterStrip);
    ctx.project.addChangeListener (this);
    rebuild();
    startTimerHz (30);
}

MixerView::~MixerView()
{
    ctx.project.removeChangeListener (this);
}

void MixerView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // only rebuild the strips when the track list itself changed
    bool same = strips.size() == (int) ctx.project.tracks.size();
    for (int i = 0; same && i < strips.size(); ++i)
        same = strips[i]->track == ctx.project.tracks[(size_t) i];

    if (! same) rebuild();
    else
    {
        for (auto* s : strips) s->refresh();
        masterStrip->refresh();
    }
}

void MixerView::rebuild()
{
    strips.clear();
    for (auto& t : ctx.project.tracks)
        stripHolder.addAndMakeVisible (strips.add (new Strip (ctx, t)));
    masterStrip->refresh();
    resized();
}

void MixerView::scrollToTrack (int trackId)
{
    flashTrackId = trackId;
    flashCountdown = 30;   // about a second at 30 Hz
    for (int i = 0; i < strips.size(); ++i)
        if (strips[i]->track->id == trackId)
        {
            const int x = i * stripWidth;
            const int viewX = viewport.getViewPositionX();
            if (x < viewX || x + stripWidth > viewX + viewport.getViewWidth())
                viewport.setViewPosition (juce::jmax (0, x - stripWidth), 0);
        }
}

void MixerView::paintOverChildren (juce::Graphics& g)
{
    if (dropSlot < 0) return;
    const int x = viewport.getX() + dropSlot * stripWidth - viewport.getViewPositionX() - 2;
    g.setColour (theme::accent);
    g.fillRect (x - 1, viewport.getY() + 4, 3, viewport.getHeight() - 8);
}

void MixerView::resized()
{
    auto r = getLocalBounds().reduced (6);
    masterStrip->setBounds (r.removeFromRight (stripWidth + 6));
    r.removeFromRight (8);
    viewport.setBounds (r);

    const int h = r.getHeight() - (strips.size() * stripWidth > r.getWidth() ? viewport.getScrollBarThickness() : 0);
    stripHolder.setSize (juce::jmax (r.getWidth(), strips.size() * stripWidth), h);
    for (int i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (i * stripWidth, 0, stripWidth - 4, h);
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    if (strips.isEmpty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (14.0f));
        g.drawText ("Your tracks' channel strips appear here", viewport.getBounds(), juce::Justification::centred);
    }
}

void MixerView::timerCallback()
{
    if (! isShowing()) return;
    if (flashCountdown > 0) --flashCountdown;
    for (auto* s : strips)
    {
        s->flash = flashCountdown > 0 && (flashCountdown / 5) % 2 == 0 && s->track->id == flashTrackId;
        s->sync();
        s->repaint();
    }
    masterStrip->flash = flashCountdown > 0 && (flashCountdown / 5) % 2 == 0 && flashTrackId < 0;
    masterStrip->sync();
    masterStrip->repaint();
}

} // namespace rs
