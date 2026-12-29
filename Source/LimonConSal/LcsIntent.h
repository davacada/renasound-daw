#pragma once
#include <JuceHeader.h>

// =============================================================================
//  limón con sal. — what the creative direction asks for, as structured intent
//
//  The local reading is keyword- and phrase-based (English and Spanish): it does
//  not understand sentences. What it does do is keep apart
//
//    positive instructions   "flowing broken chords in the left hand"
//    negative instructions   "avoid repeating arpeggios", "no drums", "sin acordes"
//    instrument targets      "on piano", "marimba"
//    style descriptions      "neoclassical", "cumbia"
//    musical techniques      arpeggios, runs, counterpoint, silence, chromaticism...
//    emotional intentions    "melancholic, then hopeful"
//
//  so that "avoid repeating arpeggios" is read as *avoid repetition (in the
//  arpeggios)*, and never switches the arpeggio generator on because the word
//  "arpeggio" appears. The window shows this reading before anything is played.
// =============================================================================
namespace rs::lcs
{

struct IntentItem
{
    juce::String kind;      // "technique", "quality", "style", "part", "instrument", "emotion", "mode"
    juce::String id;        // e.g. "arpeggio", "runs", "repetition", "density", "neoclassical", "piano", "melancholic"
    bool negative = false;  // asked to avoid / reduce
    float amount = 1.0f;    // 0.5 for "less" / "a little", 1 for "avoid" / "lots of"
    juce::String target;    // what it applies to: "arpeggio" (for "repeating arpeggios"), "lh" / "rh" (a hand)
    juce::String heard;     // the words it came from
};

struct Intent
{
    std::vector<IntentItem> items;
    juce::StringArray unknownWords;   // content words the reading didn't recognise (shown, so nobody thinks it understood them)

    // asked for (positive), asked to avoid (negative); `target` empty = any
    bool wants (const juce::String& kind, const juce::String& id) const;
    bool avoids (const juce::String& kind, const juce::String& id, const juce::String& target = {}) const;
    float amountOf (const juce::String& kind, const juce::String& id) const;   // +amount for wanted, -amount for avoided, 0 neither
    juce::String first (const juce::String& kind) const;                        // the first positive item of a kind ("" if none)
    bool empty() const { return items.empty(); }

    // one or two lines for the window: "Will play: ... · Will avoid: ... · Instrument: ... · Style: ... · Feeling: ..."
    juce::String describe() const;
    juce::var toVar() const;
    static Intent fromVar (const juce::var&);
};

Intent readIntent (const juce::String& text);

}
