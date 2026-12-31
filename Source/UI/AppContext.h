#pragma once
#include "../AudioEngine.h"
#include "../ClipOps.h"
#include "../SynthFx.h"
#include "../MultiSampler.h"
#include <set>
#include "Theme.h"

namespace rs
{

// Shared state the views need: the project, the engine and the current selection.
struct AppContext
{
    AppContext (Project& p, AudioEngine& e) : project (p), engine (e) {}

    Project& project;
    AudioEngine& engine;

    int selectedTrackId = -1;
    bool trackPicked = false;   // the track itself was the last thing clicked (its header): Delete removes the track
    bool showTime = false;   // clock and ruler: minutes:seconds instead of bars and beats
    int selectedClipId = -1;

    std::function<void()> onSelectionChanged;      // views listen to this
    // the shortcuts and the musical typing, so they also work while a device window has the focus
    std::vector<juce::KeyListener*> keyListeners;
    std::function<void (int clipId)> openEditor;   // double-click a MIDI clip
    std::function<void (int trackId)> renameTrack;
    std::function<void (int trackId, FxPtr slot, bool instrument)> openDevice;   // a device's editor window
    std::function<void (int trackId)> showInMixer;     // jump to a track's channel strip
    std::function<void()> openPluginManager;
    std::function<void (const juce::File&)> openProjectFile;   // .renasound or another DAW's project
    std::function<void (const juce::File&, double beat)> addMidiFile;   // a .mid dropped into the song
    // fits an audio clip to the song's tempo and key; automatic = only loops, as they're imported.
    // Returns what changed ("Drum Loop: 92 -> 120 BPM"), or empty if nothing needed to.
    std::function<juce::String (int clipId, bool automatic)> fitClipToSong;
    std::function<void (const juce::String&)> notify;   // a short note that fades away
    std::function<void (int clipId)> makeInstrumentFromClip;   // the clip's sound becomes a playable instrument
    std::function<void()> makeInstrumentFromFile;              // the same, from recordings on disk
    // a recorded instrument (an SFZ for the Multi Sampler) on a track; trackId -1 = on a new instrument track
    std::function<void (int trackId, const juce::File& sfz, const juce::String& name)> loadRecordedInstrument;

    // "Soft Pad", or the plugin instrument's name
    static juce::String instrumentName (const Track& t)
    {
        if (t.instrument != nullptr)
        {
            if (auto n = getSynthPatchName (t.instrument->processor.get()); n.isNotEmpty()) return n;   // RENASYNTH: its sound's name
            // a recorded instrument (Piano, Marimba, yours): its own name rather than "Multi Sampler"
            if (t.instrument->type == "builtin:multisampler")
                if (auto src = multiSamplerSource (t.instrument->processor.get()); src != juce::File())
                    return src.isDirectory() ? src.getFileName() : src.getFileNameWithoutExtension();
            return t.instrument->getName();
        }
        if (t.synth == nullptr) return {};
        const auto& presets = getSynthPresets();
        return presets[(size_t) juce::jlimit (0, (int) presets.size() - 1, t.synth->presetIndex.load())].name;
    }

    // ---- track selection: selectedTrackId is the one the rest of the app follows, selectedTracks all of them ----
    std::set<int> selectedTracks;
    bool isTrackSelected (int id) const { return id == selectedTrackId || selectedTracks.count (id) > 0; }
    // the selected tracks, in the order they're in the song
    std::vector<int> getSelectedTracks() const
    {
        std::vector<int> v;
        for (auto& t : project.tracks) if (isTrackSelected (t->id) && ! t->isMaster) v.push_back (t->id);
        return v;
    }
    // Shift+click: every track from the one selected before to this one
    void selectTrackRange (int id)
    {
        int a = -1, b = -1;
        for (int i = 0; i < (int) project.tracks.size(); ++i)
        {
            if (project.tracks[(size_t) i]->id == selectedTrackId) a = i;
            if (project.tracks[(size_t) i]->id == id) b = i;
        }
        if (a < 0 || b < 0) { selectTrack (id); return; }
        std::set<int> range;
        for (int i = juce::jmin (a, b); i <= juce::jmax (a, b); ++i) range.insert (project.tracks[(size_t) i]->id);
        selectTrack (id);   // the one clicked is the one the editor follows
        selectedTracks = range;
        if (onSelectionChanged) onSelectionChanged();
    }
    // Cmd / Ctrl+click: one more track, or one less
    void toggleTrackSelection (int id)
    {
        std::set<int> now = selectedTracks;
        if (selectedTrackId >= 0) now.insert (selectedTrackId);
        if (now.count (id) && now.size() > 1)
        {
            now.erase (id);
            selectTrack (*now.begin());
        }
        else
        {
            now.insert (id);
            selectTrack (id);
        }
        selectedTracks = now;
        if (onSelectionChanged) onSelectionChanged();
    }

    void selectTrack (int id)
    {
        selectedTrackId = id;
        selectedTracks.clear();
        if (id >= 0) selectedTracks.insert (id);
        if (auto t = project.findTrack (id); t != nullptr && t->type == Track::Type::Instrument)
            engine.liveInputTrackId = id;
        if (onSelectionChanged) onSelectionChanged();
    }

    // ---- clip selection: selectedClipId is the one the editor shows, selectedClips all of them ----
    std::set<int> selectedClips;
    bool isClipSelected (int id) const { return selectedClips.count (id) > 0; }

    std::vector<int> getSelectedClips() const
    {
        std::vector<int> v;
        for (int id : selectedClips) if (project.findClip (id) != nullptr) v.push_back (id);
        return v;
    }

    void clearClipSelection()
    {
        selectedClips.clear();
        selectedClipId = -1;
        if (onSelectionChanged) onSelectionChanged();
    }

    void toggleClipSelection (int id)
    {
        if (isClipSelected (id))
        {
            selectedClips.erase (id);
            if (selectedClipId == id) selectedClipId = selectedClips.empty() ? -1 : *selectedClips.begin();
            if (onSelectionChanged) onSelectionChanged();
        }
        else
        {
            selectedClips.insert (id);
            selectedClipId = id;
            TrackPtr owner;
            if (project.findClip (id, &owner) != nullptr && owner != nullptr) selectTrack (owner->id);
            else if (onSelectionChanged) onSelectionChanged();
        }
    }

    void setClipSelection (const std::vector<int>& ids)
    {
        selectedClips = std::set<int> (ids.begin(), ids.end());
        if (! isClipSelected (selectedClipId)) selectedClipId = ids.empty() ? -1 : ids.front();
        if (onSelectionChanged) onSelectionChanged();
    }

    // a highlighted stretch of time (drag on empty lanes); L loops it
    double rangeStart = -1, rangeEnd = -1;
    bool hasRange() const { return rangeEnd > rangeStart && rangeStart >= 0; }
    // a part of the clips on some tracks (drag in the lower half of a clip): Delete cuts just that part out
    std::vector<int> rangeTracks;
    bool hasPartSelection() const { return hasRange() && ! rangeTracks.empty(); }

    // snap to grid (the Snap button next to the piano button): gridBeats 0 = follows the zoom
    bool snapOn = true;
    // moving, copying or deleting clips does the same to the track's automation under them (Edit menu)
    bool automationFollowsClips = true;
    double gridBeats = 0;

    clipops::Clipboard clipboard;

    void selectClip (int clipId)
    {
        selectedClipId = clipId;
        selectedClips.clear();
        if (clipId >= 0) selectedClips.insert (clipId);
        TrackPtr owner;
        if (project.findClip (clipId, &owner) != nullptr && owner != nullptr)
            selectTrack (owner->id);
        else if (onSelectionChanged)
            onSelectionChanged();
    }

    double snapBeat (double beat, double grid) const { return grid <= 0 ? beat : std::round (beat / grid) * grid; }
};

// Small vector-icon button used by the transport bar.
class IconButton : public juce::Button
{
public:
    enum class Icon { Play, Pause, Stop, Record, ToStart, Loop, Metronome, Plus, Piano };

    IconButton (const juce::String& name, Icon i) : juce::Button (name), icon (i) {}

    void setIcon (Icon i) { icon = i; repaint(); }
    juce::Colour onColour = theme::accent;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        // borderless: only a wash on hover, a tint when on
        if (on || down || over)
        {
            g.setColour (on ? onColour.withAlpha (0.2f) : theme::text.withAlpha (down ? 0.1f : 0.055f));
            g.fillRoundedRectangle (r, 6.0f);
        }

        auto c = on ? onColour : theme::text;
        if (icon == Icon::Record) c = on ? juce::Colours::white : theme::record;
        if (on && icon == Icon::Record) { g.setColour (theme::record); g.fillRoundedRectangle (r, 6.0f); }
        g.setColour (c);

        auto ir = r.withSizeKeepingCentre (r.getHeight() * 0.42f, r.getHeight() * 0.42f);
        juce::Path p;
        switch (icon)
        {
            case Icon::Play:   p.addTriangle (ir.getX(), ir.getY(), ir.getX(), ir.getBottom(), ir.getRight(), ir.getCentreY()); break;
            case Icon::Pause:  p.addRectangle (ir.getX(), ir.getY(), ir.getWidth() * 0.35f, ir.getHeight());
                               p.addRectangle (ir.getRight() - ir.getWidth() * 0.35f, ir.getY(), ir.getWidth() * 0.35f, ir.getHeight()); break;
            case Icon::Stop:   p.addRectangle (ir.reduced (1)); break;
            case Icon::Record: p.addEllipse (ir); break;
            case Icon::ToStart:
                p.addRectangle (ir.getX(), ir.getY(), 2.5f, ir.getHeight());
                p.addTriangle (ir.getRight(), ir.getY(), ir.getRight(), ir.getBottom(), ir.getX() + 3, ir.getCentreY()); break;
            case Icon::Plus:
                p.addRectangle (ir.getCentreX() - 1.25f, ir.getY(), 2.5f, ir.getHeight());
                p.addRectangle (ir.getX(), ir.getCentreY() - 1.25f, ir.getWidth(), 2.5f); break;
            case Icon::Loop:
            {
                juce::Path a;
                a.addRoundedRectangle (ir.expanded (1, -1), 4.0f);
                g.strokePath (a, juce::PathStrokeType (2.0f));
                p.addTriangle (ir.getCentreX() - 1, ir.getY() - 4, ir.getCentreX() - 1, ir.getY() + 2, ir.getCentreX() + 4, ir.getY() - 1);
                break;
            }
            case Icon::Piano:
            {
                auto k = r.withSizeKeepingCentre (r.getHeight() * 0.62f, r.getHeight() * 0.46f);
                g.drawRoundedRectangle (k, 2.0f, 1.6f);
                const float w = k.getWidth() / 5.0f;   // C D E F G
                for (int i = 1; i < 5; ++i) g.drawVerticalLine ((int) (k.getX() + w * i), k.getCentreY(), k.getBottom());
                for (int i : { 1, 2, 4 }) g.fillRect (k.getX() + w * i - w * 0.3f, k.getY(), w * 0.6f, k.getHeight() * 0.58f);
                return;
            }
            case Icon::Metronome:
                p.addTriangle (ir.getCentreX(), ir.getY() - 1, ir.getX(), ir.getBottom(), ir.getRight(), ir.getBottom());
                g.fillPath (p);
                g.setColour (theme::panel);
                g.drawLine (ir.getCentreX(), ir.getBottom() - 2, ir.getRight() + 1, ir.getY(), 2.0f);
                g.setColour (c);
                g.drawLine (ir.getCentreX(), ir.getBottom() - 2, ir.getRight() + 1, ir.getY(), 1.5f);
                return;
        }
        g.fillPath (p);
    }

private:
    Icon icon;
};

} // namespace rs
