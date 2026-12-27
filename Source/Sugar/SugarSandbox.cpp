#include "SugarSandbox.h"

namespace rs::sugar
{

Sandbox::Sandbox (Project& live, double sampleRate)
    : copy (live.audioCache), engine (copy, AudioEngine::Offline { sampleRate })
{
    {
        const juce::ScopedLock sl (live.lock);
        base = live.toXml();
    }
    if (base != nullptr) copy.fromXml (*base);
    copy.file = live.file;
    engine.prepareAllOffline();
}

Sandbox::~Sandbox() = default;

void Sandbox::reset()
{
    if (base == nullptr) return;
    copy.fromXml (*base);
    engine.prepareAllOffline();
}

void Sandbox::rebase (const juce::XmlElement& xml)
{
    base = std::make_unique<juce::XmlElement> (xml);
    reset();
}

// -----------------------------------------------------------------------------
juce::String fingerprint (const juce::XmlElement& projectXml)
{
    juce::XmlElement x (projectXml);
    for (auto* a : { "loopEnabled", "loopStart", "loopEnd", "countIn" }) x.removeAttribute (a);
    for (auto* tag : { "SONG", "CHORDS" })
        while (auto* c = x.getChildByName (tag)) x.removeChildElement (c, true);
    // attributes that don't change what the song sounds like
    std::function<void (juce::XmlElement&)> strip = [&strip] (juce::XmlElement& e)
    {
        for (auto* a : { "armed", "audioInput", "audioInputStereo", "midiInput", "colour", "autoName", "visible", "shown", "locked" })
            e.removeAttribute (a);
        for (auto* c : e.getChildIterator()) strip (*c);
    };
    strip (x);
    const auto text = x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
    // two independent 64-bit FNV-1a hashes (forward and backward) plus the length
    juce::uint64 h1 = 1469598103934665603ULL, h2 = 1099511628211ULL * 31;
    const auto utf8 = text.toStdString();
    for (unsigned char ch : utf8) { h1 ^= ch; h1 *= 1099511628211ULL; }
    for (auto it = utf8.rbegin(); it != utf8.rend(); ++it) { h2 ^= (unsigned char) *it; h2 *= 1099511628211ULL; }
    return juce::String::toHexString ((juce::int64) h1).paddedLeft ('0', 16) + juce::String::toHexString ((juce::int64) h2).paddedLeft ('0', 16)
           + "-" + juce::String ((int) utf8.size());
}

juce::String fingerprint (const Project& p)
{
    std::unique_ptr<juce::XmlElement> xml;
    {
        const juce::ScopedLock sl (p.lock);
        xml = p.toXml();
    }
    return xml != nullptr ? fingerprint (*xml) : juce::String();
}

}
