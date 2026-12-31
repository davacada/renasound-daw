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
    const auto clip0 = ctx.project.findClip (clipId);
    const double songBpm = ctx.project.bpmAt (clip0 != nullptr ? clip0->startBeat : 0.0);   // the tempo where the clip is
    auto w = std::make_shared<std::unique_ptr<juce::AlertWindow>>();
    *w = std::make_unique<juce::AlertWindow> ("Warp to the song's tempo",
                                              "What tempo was this played at? It will be stretched to "
                                              + juce::String (songBpm, 1) + " BPM, keeping its pitch.",
                                              juce::MessageBoxIconType::NoIcon);
    (*w)->addTextEditor ("bpm", juce::String (songBpm, 1), "BPM:");
    (*w)->addButton ("Warp", 1, juce::KeyPress (juce::KeyPress::returnKey));
    (*w)->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    (*w)->enterModalState (true, juce::ModalCallbackFunction::create ([&ctx, clipId, w, done, songBpm] (int r)
    {
        const double src = (*w)->getTextEditorContents ("bpm").getDoubleValue();
        if (r != 1 || src < 20.0 || src > 400.0) return;
        auto c = ctx.project.findClip (clipId);
        if (c == nullptr) return;
        const double ratio = src / songBpm;
        stretchTo (ctx, clipId, c->lengthSeconds * ratio,
                   "Warped from " + juce::String (src, 1) + " to " + juce::String (songBpm, 1) + " BPM", done);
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
    const double from = c != nullptr ? c->startBeat : 0.0;
    for (int bars : { 1, 2, 4, 8, 16 })
        m.addItem ("Exactly " + juce::String (bars) + (bars == 1 ? " bar" : " bars"), ok, false, [&ctx, clipId, bars, from, done]
        {
            const double secs = ctx.project.secondsAt (from + bars * ctx.project.beatsPerBar) - ctx.project.secondsAt (from);
            stretchTo (ctx, clipId, secs, "Stretched to " + juce::String (bars) + (bars == 1 ? " bar" : " bars"), done);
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

// ---- audio quantize ----
inline float& quantizeStrength()    { static float s = 1.0f; return s; }    // remembered while RENASOUND runs
inline float& quantizeSensitivity() { static float s = 0.5f; return s; }

inline juce::String gridName (double g)
{
    if (std::abs (g - 1.0) < 1e-6) return "1/4";
    if (std::abs (g - 0.5) < 1e-6) return "1/8";
    if (std::abs (g - 0.25) < 1e-6) return "1/16";
    if (std::abs (g - 0.125) < 1e-6) return "1/32";
    if (std::abs (g - 1.0 / 3.0) < 1e-6) return "1/8 triplets";
    if (std::abs (g - 1.0 / 6.0) < 1e-6) return "1/16 triplets";
    return juce::String (g, 3) + " beats";
}

// quantizes every audio clip in `clipIds` (one undo step) and says what happened
inline void quantizeClips (AppContext& ctx, std::vector<int> clipIds, double grid, std::function<void()> done = {})
{
    ctx.project.beginEdit();
    juce::MouseCursor::showWaitCursor();
    int clips = 0, hits = 0, moved = 0;
    double sum = 0;
    juce::String error;
    for (int id : clipIds)
    {
        auto r = clipops::quantizeAudio (ctx.project, id, grid, quantizeStrength(), quantizeSensitivity());
        if (r.error.isNotEmpty()) { error = r.error; continue; }
        ++clips; hits += r.hits; moved += r.moved; sum += r.meanShiftMs * r.moved;
    }
    juce::MouseCursor::hideWaitCursor();
    if (ctx.notify)
    {
        if (clips == 0) ctx.notify (error.isNotEmpty() ? error : juce::String ("Nothing to quantize"));
        else if (moved == 0) ctx.notify ("Already on the " + gridName (grid) + " grid (" + juce::String (hits) + " hits found)");
        else ctx.notify ("Quantized to " + gridName (grid) + ": " + juce::String (moved) + " of " + juce::String (hits) + " hits moved, "
                         + juce::String (sum / moved, 1) + " ms on average" + (quantizeStrength() < 0.999f ? " (" + juce::String (juce::roundToInt (quantizeStrength() * 100)) + "% of the way)" : juce::String()));
    }
    if (done) done();
}

// the menu: which grid, how far, how sensitive. `clipIds`: the clips it works on (the selection, or one clip)
inline juce::PopupMenu quantizeMenu (AppContext& ctx, std::vector<int> clipIds, double currentGrid, std::function<void()> done = {})
{
    juce::PopupMenu m;
    bool ok = false;
    for (int id : clipIds)
        if (auto c = ctx.project.findClip (id); c != nullptr && c->type == Clip::Type::Audio && ! c->locked) ok = true;
    m.addSectionHeader ("Move the hits onto the grid");
    if (currentGrid > 0)
        m.addItem ("The timeline's grid (" + gridName (currentGrid) + ")", ok, false, [&ctx, clipIds, currentGrid, done] { quantizeClips (ctx, clipIds, currentGrid, done); });
    for (double g : { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 })
        m.addItem (gridName (g), ok, false, [&ctx, clipIds, g, done] { quantizeClips (ctx, clipIds, g, done); });
    m.addSeparator();
    juce::PopupMenu strength;
    for (int pct : { 100, 75, 50, 25 })
        strength.addItem (juce::String (pct) + "%" + (pct == 100 ? " (exactly on the grid)" : pct == 50 ? " (tighter, still human)" : ""),
                          true, juce::roundToInt (quantizeStrength() * 100) == pct, [pct] { quantizeStrength() = pct / 100.0f; });
    m.addSubMenu ("Strength: " + juce::String (juce::roundToInt (quantizeStrength() * 100)) + "%", strength);
    juce::PopupMenu sens;
    for (auto [name, v] : { std::pair { "Only the strong hits", 0.2f }, { "Normal", 0.5f }, { "Every little hit", 0.85f } })
        sens.addItem (name, true, std::abs (quantizeSensitivity() - v) < 0.01f, [v] { quantizeSensitivity() = v; });
    m.addSubMenu ("Hits it listens for", sens);
    m.addSeparator();
    m.addItem ("Makes a new file; Undo brings the original back", false, false, [] {});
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
