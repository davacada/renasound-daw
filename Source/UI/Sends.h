#pragma once
#include "AppContext.h"

// =============================================================================
//  Sends and returns: the menus shared by the timeline (a track's menu, "+ Track")
//  and the mixer (a strip's SENDS "+").
// =============================================================================

namespace rs::sends
{

inline juce::String levelText (float gain)
{
    return gain <= 0.0001f ? juce::String ("-inf") : juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB";
}

// a new return track (with a reverb or a delay, or empty); `fromTrackId` (if any) sends to it at -6 dB
inline int addReturn (AppContext& ctx, const juce::String& name, const juce::String& fxType, int fromTrackId = 0)
{
    auto& p = ctx.project;
    p.beginEdit();
    auto r = p.addReturn (name, fxType);
    if (r == nullptr) return 0;
    if (fromTrackId != 0) p.setSend (fromTrackId, r->id, 0.5f, false);
    if (ctx.notify)
        ctx.notify (fromTrackId != 0 ? "\"" + r->name + "\" added; this track sends to it. Send more tracks from their menu or the mixer."
                                     : "\"" + r->name + "\" added. Send tracks to it from their menu or the mixer's SENDS.");
    return r->id;
}

inline void addReturnItems (juce::PopupMenu& m, AppContext& ctx, int fromTrackId)
{
    m.addItem ("New return with a reverb", [&ctx, fromTrackId] { addReturn (ctx, "Reverb", "builtin:reverb", fromTrackId); });
    m.addItem ("New return with a delay", [&ctx, fromTrackId] { addReturn (ctx, "Delay", "builtin:delay", fromTrackId); });
    m.addItem ("New empty return", [&ctx, fromTrackId] { addReturn (ctx, {}, {}, fromTrackId); });
}

// a track's sends: each return (ticked when it sends there), before / after the fader, and new returns
inline juce::PopupMenu menuFor (AppContext& ctx, const TrackPtr& track)
{
    juce::PopupMenu m;
    auto& p = ctx.project;
    if (track == nullptr || track->isReturn || track->isMaster) return m;
    bool any = false;
    for (auto& r : p.tracks)
    {
        if (! r->isReturn) continue;
        any = true;
        const Send* s = p.findSend (*track, r->id);
        juce::PopupMenu one;
        one.addItem (s != nullptr ? "Stop sending" : "Send to it (-6 dB)", [&p, tid = track->id, rid = r->id, on = s != nullptr]
        {
            p.beginEdit();
            p.setSend (tid, rid, on ? -1.0f : 0.5f, false);
        });
        if (s != nullptr)
        {
            one.addItem ("Before the fader (pre)", true, s->preFader, [&p, tid = track->id, rid = r->id, level = s->level, pre = s->preFader]
            {
                p.beginEdit();
                p.setSend (tid, rid, level, ! pre);
            });
            one.addSeparator();
            for (float db : { 0.0f, -3.0f, -6.0f, -12.0f, -18.0f })
                one.addItem (juce::String (db, 0) + " dB", true, std::abs (juce::Decibels::gainToDecibels (s->level) - db) < 0.05f,
                             [&p, tid = track->id, rid = r->id, db, pre = s->preFader]
                {
                    p.beginEdit();
                    p.setSend (tid, rid, juce::Decibels::decibelsToGain (db), pre);
                });
        }
        m.addSubMenu (r->name + (s != nullptr ? "   " + levelText (s->level) + (s->preFader ? " pre" : "") : juce::String()), one, true, nullptr, s != nullptr);
    }
    if (any) m.addSeparator();
    addReturnItems (m, ctx, track->id);
    return m;
}

} // namespace rs::sends
