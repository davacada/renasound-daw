#pragma once
#include "AppContext.h"
#include "../ClipOps.h"

// =============================================================================
//  Audio clip editing menus shared by the timeline (a clip's menu) and the
//  audio editor: warp (stretch to a tempo or a length) and noise reduction.
//  Each runs at once with a wait cursor, as one undo step, then calls `done`.
// =============================================================================

namespace rs::audioedit
{

// runs an edit as one undo step, with a wait cursor; tells the user what happened
inline void run (AppContext& ctx, std::function<bool()> op, const juce::String& message, std::function<void()> done = {})
{
    ctx.project.beginEdit();
    juce::MouseCursor::showWaitCursor();
    const bool ok = op();
    juce::MouseCursor::hideWaitCursor();
    if (ctx.notify) ctx.notify (ok ? message : juce::String ("That didn't work on this clip"));
    if (done) done();
}

inline void stretchTo (AppContext& ctx, int clipId, double newSeconds, const juce::String& what, std::function<void()> done)
{
    run (ctx, [&ctx, clipId, newSeconds] { return clipops::stretch (ctx.project, clipId, newSeconds); }, what, std::move (done));
}

// asks for the tempo the audio was played at, then stretches it to the song's tempo
inline void askSourceTempo (AppContext& ctx, int clipId, std::function<void()> done)
{
    auto w = std::make_shared<std::unique_ptr<juce::AlertWindow>>();
    *w = std::make_unique<juce::AlertWindow> ("Warp to the song's tempo",
                                              "What tempo was this played at? It will be stretched to "
                                              + juce::String (ctx.project.bpm, 1) + " BPM, keeping its pitch.",
                                              juce::MessageBoxIconType::NoIcon);
    (*w)->addTextEditor ("bpm", juce::String (ctx.project.bpm, 1), "BPM:");
    (*w)->addButton ("Warp", 1, juce::KeyPress (juce::KeyPress::returnKey));
    (*w)->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    (*w)->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, clipId, w, done] (int r)
    {
        const double src = (*w)->getTextEditorContents ("bpm").getDoubleValue();
        if (r != 1 || src < 20.0 || src > 400.0) return;
        auto c = ctx.project.findClip (clipId);
        if (c == nullptr) return;
        const double ratio = src / ctx.project.bpm;
        stretchTo (ctx, clipId, c->lengthSeconds * ratio,
                   "Warped from " + juce::String (src, 1) + " to " + juce::String (ctx.project.bpm, 1) + " BPM", done);
    }));
}

inline juce::PopupMenu warpMenu (AppContext& ctx, int clipId, std::function<void()> done = {})
{
    juce::PopupMenu m;
    auto c = ctx.project.findClip (clipId);
    const bool ok = c != nullptr && c->type == Clip::Type::Audio && ! c->locked;
    m.addSectionHeader ("Stretch, keeping the pitch");
    m.addItem ("Fit to the song's tempo (detect it)", ok && ctx.fitClipToSong != nullptr, false, [&ctx, clipId, done]
    {
        ctx.project.beginEdit();
        juce::MouseCursor::showWaitCursor();
        const auto what = ctx.fitClipToSong (clipId, false);
        juce::MouseCursor::hideWaitCursor();
        if (what.isNotEmpty() && ctx.notify) ctx.notify (what);
        if (done) done();
    });
    m.addItem ("From a tempo I know...", ok, false, [&ctx, clipId, done] { askSourceTempo (ctx, clipId, done); });
    m.addSeparator();
    const double secPerBar = 60.0 / ctx.project.bpm * ctx.project.beatsPerBar;
    for (int bars : { 1, 2, 4, 8, 16 })
        m.addItem ("Exactly " + juce::String (bars) + (bars == 1 ? " bar" : " bars"), ok, false, [&ctx, clipId, bars, secPerBar, done]
        {
            stretchTo (ctx, clipId, bars * secPerBar, "Stretched to " + juce::String (bars) + (bars == 1 ? " bar" : " bars"), done);
        });
    m.addSeparator();
    if (c != nullptr)
    {
        const double len = c->lengthSeconds;
        m.addItem ("Twice as long (half speed)", ok, false, [&ctx, clipId, len, done] { stretchTo (ctx, clipId, len * 2.0, "Half speed", done); });
        m.addItem ("Half as long (double speed)", ok, false, [&ctx, clipId, len, done] { stretchTo (ctx, clipId, len * 0.5, "Double speed", done); });
        m.addItem ("Triplet feel (2/3 as long)", ok, false, [&ctx, clipId, len, done] { stretchTo (ctx, clipId, len * 2.0 / 3.0, "Stretched to 2/3", done); });
    }
    return m;
}

// noiseFrom..noiseTo: seconds from the clip's start of a part with only the noise in it (empty: found by itself)
inline juce::PopupMenu noiseMenu (AppContext& ctx, int clipId, double noiseFrom, double noiseTo, std::function<void()> done = {})
{
    juce::PopupMenu m;
    auto c = ctx.project.findClip (clipId);
    const bool ok = c != nullptr && c->type == Clip::Type::Audio && ! c->locked;
    const bool learn = noiseTo > noiseFrom;
    m.addSectionHeader (learn ? "Learn the noise from the selection" : "Finds the noise in the quiet parts");
    for (auto [name, amount] : { std::pair { "Light", 0.3f }, { "Medium", 0.6f }, { "Strong", 0.9f } })
        m.addItem (juce::String (name) + (learn ? " (whole clip)" : ""), ok, false, [&ctx, clipId, amount, noiseFrom, noiseTo, n = juce::String (name), done]
        {
            run (ctx, [&ctx, clipId, amount, noiseFrom, noiseTo] { return clipops::reduceNoise (ctx.project, clipId, amount, noiseFrom, noiseTo); },
                 n + " noise reduction done", done);
        });
    if (! learn)
    {
        m.addSeparator();
        m.addItem ("Tip: select a part with only the noise first", false, false, [] {});
    }
    return m;
}

} // namespace rs::audioedit
