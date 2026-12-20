#include "ClipOps.h"
#include "AudioEngine.h"
#include "AudioFit.h"

namespace rs::clipops
{

namespace
{
    juce::File writeWav (const juce::AudioBuffer<float>& b, double sampleRate, const juce::String& name)
    {
        auto f = AudioEngine::getRecordingsFolder().getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav");
        f.getParentDirectory().createDirectory();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (f.createOutputStream());
        if (stream == nullptr) return {};
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr) return {};
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        writer.reset();
        return f;
    }

    juce::String withoutSuffix (juce::String n, const juce::String& suffix)
    {
        return n.endsWith (suffix) ? n.dropLastCharacters (suffix.length()) : n + suffix;
    }
}

namespace
{
    // the part of a clip that plays (pitch edits included), as a buffer
    bool playedAudio (const Clip& c, juce::AudioBuffer<float>& out, double& sr)
    {
        const AudioData* d = c.getPlaybackAudio();
        if (d == nullptr) return false;
        sr = d->sampleRate;
        const auto& src = d->buffer;
        const int s0 = juce::jlimit (0, src.getNumSamples(), (int) std::lround (c.offsetSeconds * sr));
        const int n = juce::jlimit (0, src.getNumSamples() - s0, (int) std::lround (c.lengthSeconds * sr));
        if (n <= 0) return false;
        out.setSize (2, n);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, 0, src, juce::jmin (ch, src.getNumChannels() - 1), s0, n);
        return true;
    }

    // puts new audio in a clip (the whole file, from its start); keeps fades that still fit
    bool replaceAudio (Project& p, Clip& c, const juce::AudioBuffer<float>& b, double sr, const juce::String& name)
    {
        const auto file = writeWav (b, sr, name);
        auto data = file.existsAsFile() ? p.audioCache.load (file) : nullptr;
        if (data == nullptr) return false;
        const juce::ScopedLock sl (p.lock);
        c.audio = data;
        c.offsetSeconds = 0;
        c.lengthSeconds = b.getNumSamples() / sr;
        c.fadeInSeconds = juce::jmin (c.fadeInSeconds, c.lengthSeconds * 0.5);
        c.fadeOutSeconds = juce::jmin (c.fadeOutSeconds, c.lengthSeconds * 0.5);
        c.pitch = {};
        c.pitchRendered = nullptr;
        c.name = name;
        return true;
    }

    juce::String base (const juce::String& name)
    {
        for (auto suffix : { " (stretched)", " (edited)", " (clean)", " (part)" })
            if (name.endsWith (suffix)) return name.dropLastCharacters ((int) std::strlen (suffix));
        return name;
    }
}

bool stretch (Project& p, int clipId, double newLen)
{
    auto c = p.findClip (clipId);
    if (c == nullptr || c->locked || c->type != Clip::Type::Audio || newLen <= 0.01) return false;
    juce::AudioBuffer<float> b;
    double sr = 44100;
    if (! playedAudio (*c, b, sr)) return false;
    AudioData src;
    src.buffer = std::move (b);
    src.sampleRate = sr;
    auto out = audiofit::render (src, newLen / src.getLengthSeconds(), 0.0);
    if (out == nullptr) return false;
    const bool ok = replaceAudio (p, *c, out->buffer, out->sampleRate, base (c->name) + " (stretched)");
    if (ok) p.changed();
    return ok;
}

bool eraseRange (Project& p, int clipId, double from, double to, bool removeAndClose)
{
    auto c = p.findClip (clipId);
    if (c == nullptr || c->locked || c->type != Clip::Type::Audio) return false;
    juce::AudioBuffer<float> b;
    double sr = 44100;
    if (! playedAudio (*c, b, sr)) return false;
    const int n = b.getNumSamples();
    const int a = juce::jlimit (0, n, (int) std::lround (from * sr)), z = juce::jlimit (0, n, (int) std::lround (to * sr));
    if (z - a < 16) return false;
    const int fade = juce::jmin ((int) (0.005 * sr), (z - a) / 4);
    if (removeAndClose)
    {
        if (a == 0 && z == n) return false;   // nothing would be left
        juce::AudioBuffer<float> out (2, n - (z - a));
        for (int ch = 0; ch < 2; ++ch)
        {
            out.copyFrom (ch, 0, b, ch, 0, a);
            out.copyFrom (ch, a, b, ch, z, n - z);
        }
        // a short crossfade at the join
        const int xf = juce::jmin (fade, a, n - z);
        for (int ch = 0; ch < 2 && xf > 0; ++ch)
            for (int i = 0; i < xf; ++i)
            {
                const float t = (float) (i + 1) / (float) (xf + 1);
                const float before = b.getSample (ch, a + i), after = b.getSample (ch, z + i);
                out.setSample (ch, a + i, before * (1.0f - t) + after * t);
            }
        if (! replaceAudio (p, *c, out, sr, base (c->name) + " (edited)")) return false;
    }
    else
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = a; i < z; ++i)
            {
                float g = 0.0f;
                if (i - a < fade) g = 1.0f - (float) (i - a) / (float) fade;
                else if (z - i < fade) g = 1.0f - (float) (z - i) / (float) fade;
                b.setSample (ch, i, b.getSample (ch, i) * g);
            }
        if (! replaceAudio (p, *c, b, sr, base (c->name) + " (edited)")) return false;
    }
    p.changed();
    return true;
}

bool reduceNoise (Project& p, int clipId, float strength, double noiseFrom, double noiseTo, double from, double to)
{
    auto c = p.findClip (clipId);
    if (c == nullptr || c->locked || c->type != Clip::Type::Audio) return false;
    juce::AudioBuffer<float> b;
    double sr = 44100;
    if (! playedAudio (*c, b, sr)) return false;
    const int n = b.getNumSamples();

    constexpr int order = 11, N = 1 << order, hop = N / 4, bins = N / 2 + 1;
    juce::dsp::FFT fft (order);
    std::vector<float> win (N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N));   // sqrt-Hann both ways
    const int frames = (n + N) / hop + 1;
    auto frameStart = [&] (int f) { return f * hop - N; };

    // ---- the noise's spectrum ----
    std::vector<float> noise ((size_t) bins, 0.0f);
    {
        std::vector<float> buf ((size_t) N * 2);
        std::vector<std::pair<float, int>> energy;
        std::vector<std::vector<float>> mags;
        const int nf0 = noiseTo > noiseFrom ? juce::jmax (0, (int) (noiseFrom * sr) / hop) : 0;
        const int nf1 = noiseTo > noiseFrom ? juce::jmin (frames, (int) (noiseTo * sr) / hop + 1) : frames;
        for (int f = nf0; f < nf1; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const int s = frameStart (f) + i;
                if (s >= 0 && s < n) buf[(size_t) i] = 0.5f * (b.getSample (0, s) + b.getSample (1, s)) * win[(size_t) i];
            }
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float e = 0;
            for (int k = 0; k < bins; ++k) e += buf[(size_t) k] * buf[(size_t) k];
            energy.push_back ({ e, (int) mags.size() });
            mags.emplace_back (buf.begin(), buf.begin() + bins);
        }
        if (mags.empty()) return false;
        // from a chosen part: all of it. By itself: the quietest tenth (but not dead silence)
        std::sort (energy.begin(), energy.end());
        int first = 0, count = (int) energy.size();
        if (! (noiseTo > noiseFrom))
        {
            while (first < count - 1 && energy[(size_t) first].first < 1.0e-12f) ++first;
            count = juce::jmax (1, (count - first) / 10);
        }
        else first = 0;
        for (int i = first; i < first + count && i < (int) energy.size(); ++i)
            for (int k = 0; k < bins; ++k) noise[(size_t) k] += mags[(size_t) energy[(size_t) i].second][(size_t) k];
        for (auto& v : noise) v /= (float) count;
    }

    // ---- take it out: a smoothed spectral gate per channel ----
    const float over = 1.0f + 3.0f * strength;                                  // how far above the noise counts as signal
    const float floorGain = juce::Decibels::decibelsToGain (-8.0f - 24.0f * strength);
    const int r0 = from >= 0 && to > from ? juce::jlimit (0, n, (int) (from * sr)) : 0;
    const int r1 = from >= 0 && to > from ? juce::jlimit (0, n, (int) (to * sr)) : n;
    juce::AudioBuffer<float> out (2, n);
    out.clear();
    std::vector<float> buf ((size_t) N * 2), gain ((size_t) bins), prevGain ((size_t) bins, 1.0f), sm ((size_t) bins);
    for (int ch = 0; ch < 2; ++ch)
    {
        std::fill (prevGain.begin(), prevGain.end(), 1.0f);
        for (int f = 0; f < frames; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const int s = frameStart (f) + i;
                if (s >= 0 && s < n) buf[(size_t) i] = b.getSample (ch, s) * win[(size_t) i];
            }
            fft.performRealOnlyForwardTransform (buf.data());
            for (int k = 0; k < bins; ++k)
            {
                const float re = buf[(size_t) (2 * k)], im = buf[(size_t) (2 * k + 1)];
                const float mag = std::sqrt (re * re + im * im);
                const float nz = noise[(size_t) k] * over;
                const float g = mag > 1.0e-9f ? (mag * mag) / (mag * mag + nz * nz) : 0.0f;   // Wiener-like
                gain[(size_t) k] = g;
            }
            // smooth across frequency (no "musical" twinkles), then over time: quick to open, slower to close
            for (int k = 0; k < bins; ++k)
            {
                float acc = 0; int cnt = 0;
                for (int d = -2; d <= 2; ++d) if (k + d >= 0 && k + d < bins) { acc += gain[(size_t) (k + d)]; ++cnt; }
                sm[(size_t) k] = acc / (float) cnt;
            }
            for (int k = 0; k < bins; ++k)
            {
                float g = sm[(size_t) k];
                g = g > prevGain[(size_t) k] ? g : prevGain[(size_t) k] * 0.6f + g * 0.4f;
                prevGain[(size_t) k] = g;
                g = juce::jmax (floorGain, g);
                buf[(size_t) (2 * k)] *= g;
                buf[(size_t) (2 * k + 1)] *= g;
            }
            fft.performRealOnlyInverseTransform (buf.data());
            for (int i = 0; i < N; ++i)
            {
                const int s = frameStart (f) + i;
                if (s >= 0 && s < n) out.addSample (ch, s, buf[(size_t) i] * win[(size_t) i] * 0.5f);   // sqrt-Hann^2 at 75% overlap sums to 2
            }
        }
    }
    // only the chosen part changes (with short crossfades at its edges)
    if (r0 > 0 || r1 < n)
    {
        const int xf = juce::jmin ((int) (0.01 * sr), (r1 - r0) / 4);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                float t = 0;
                if (i >= r0 && i < r1)
                {
                    t = 1;
                    if (i - r0 < xf) t = (float) (i - r0) / (float) xf;
                    else if (r1 - i < xf) t = (float) (r1 - i) / (float) xf;
                }
                out.setSample (ch, i, b.getSample (ch, i) * (1.0f - t) + out.getSample (ch, i) * t);
            }
    }
    if (! replaceAudio (p, *c, out, sr, base (c->name) + " (clean)")) return false;
    p.changed();
    return true;
}

int newClipFromRange (Project& p, int clipId, double from, double to)
{
    TrackPtr owner;
    auto c = p.findClip (clipId, &owner);
    if (c == nullptr || owner == nullptr || c->type != Clip::Type::Audio) return -1;
    juce::AudioBuffer<float> b;
    double sr = 44100;
    if (! playedAudio (*c, b, sr)) return -1;
    const int n = b.getNumSamples();
    const int a = from >= 0 && to > from ? juce::jlimit (0, n, (int) std::lround (from * sr)) : 0;
    const int z = from >= 0 && to > from ? juce::jlimit (0, n, (int) std::lround (to * sr)) : n;
    if (z - a < 16) return -1;
    juce::AudioBuffer<float> part (2, z - a);
    for (int ch = 0; ch < 2; ++ch) part.copyFrom (ch, 0, b, ch, a, z - a);
    // the clip's fades, as they sound
    const double len = c->lengthSeconds;
    for (int i = 0; i < z - a; ++i)
    {
        const double t = (a + i) / sr;
        float g = 1.0f;
        if (c->fadeInSeconds > 0 && t < c->fadeInSeconds) g *= (float) std::sin (juce::MathConstants<double>::halfPi * t / c->fadeInSeconds);
        if (c->fadeOutSeconds > 0 && len - t < c->fadeOutSeconds) g *= (float) std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, len - t) / c->fadeOutSeconds);
        if (g < 1.0f) for (int ch = 0; ch < 2; ++ch) part.setSample (ch, i, part.getSample (ch, i) * g);
    }
    const bool whole = a == 0 && z == n;
    const auto name = base (c->name) + (whole ? " (rendered)" : " (part)");
    const auto file = writeWav (part, sr, name);
    if (! file.existsAsFile()) return -1;

    int index = 0;
    for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i] == owner) index = i;
    auto t = p.addTrack (Track::Type::Audio);
    {
        const juce::ScopedLock sl (p.lock);
        t->name = owner->name + (whole ? " (rendered)" : " (part)");
        t->colour = owner->colour;
        t->submixId = owner->submixId;
        t->audioInput = owner->audioInput;
        t->audioInputStereo = owner->audioInputStereo;
    }
    p.moveTrack (t->id, index + 1);
    const double startBeat = c->startBeat + (a / sr) * p.bpm / 60.0;
    auto nc = p.addAudioClip (t->id, file, startBeat);
    if (nc == nullptr) return -1;
    { const juce::ScopedLock sl (p.lock); nc->name = name; }
    return nc->id;
}

int reverse (Project& p, const std::vector<int>& ids)
{
    int done = 0;
    for (int id : ids)
    {
        TrackPtr owner;
        auto c = p.findClip (id, &owner);
        if (c == nullptr || c->locked) continue;

        if (c->type == Clip::Type::Midi)
        {
            const juce::ScopedLock sl (p.lock);
            const double len = c->lengthBeats;
            // a note [s, e) becomes [len - e, len - s)
            std::vector<MidiNote> out;
            for (auto n : c->notes)
            {
                if (n.start < 0 || n.start >= len) continue;
                const double s = n.start, e = juce::jmin (len, n.start + n.length);
                n.start = len - e;
                n.length = e - s;
                out.push_back (n);
            }
            std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start; });
            c->notes = out;
            c->name = withoutSuffix (c->name, " (reversed)");
            ++done;
            continue;
        }

        if (c->audio == nullptr) continue;
        const auto& src = c->audio->buffer;
        const double sr = c->audio->sampleRate;
        const int s0 = juce::jlimit (0, src.getNumSamples(), (int) std::lround (c->offsetSeconds * sr));
        const int n = juce::jlimit (0, src.getNumSamples() - s0, (int) std::lround (c->lengthSeconds * sr));
        if (n <= 0) continue;
        juce::AudioBuffer<float> rev (2, n);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* in = src.getReadPointer (ch, s0);
            auto* out = rev.getWritePointer (ch);
            for (int i = 0; i < n; ++i) out[i] = in[n - 1 - i];
        }
        const auto newName = withoutSuffix (c->name, " (reversed)");
        const auto file = writeWav (rev, sr, newName);
        auto data = file.existsAsFile() ? p.audioCache.load (file) : nullptr;
        if (data == nullptr) continue;

        const juce::ScopedLock sl (p.lock);
        c->audio = data;
        c->offsetSeconds = 0;
        c->lengthSeconds = n / sr;
        std::swap (c->fadeInSeconds, c->fadeOutSeconds);
        c->pitch = {};
        c->pitchRendered = nullptr;
        c->name = newName;
        ++done;
    }
    if (done > 0) p.changed();
    return done;
}

std::vector<int> join (Project& p, const std::vector<int>& ids)
{
    // group the clips by track
    std::map<int, std::vector<ClipPtr>> byTrack;
    for (int id : ids)
    {
        TrackPtr owner;
        if (auto c = p.findClip (id, &owner); c != nullptr && owner != nullptr && ! c->locked)
            byTrack[owner->id].push_back (c);
    }

    std::vector<int> made;
    const double spb = 60.0 / p.bpm;
    for (auto& [trackId, clips] : byTrack)
    {
        if (clips.size() < 2) continue;
        std::sort (clips.begin(), clips.end(), [] (auto& a, auto& b) { return a->startBeat < b->startBeat; });
        double start = 1.0e9, end = 0;
        for (auto& c : clips) { start = juce::jmin (start, c->startBeat); end = juce::jmax (end, c->getEndBeat (p.bpm)); }

        auto joined = std::make_shared<Clip>();
        joined->type = clips.front()->type;
        joined->name = clips.front()->name;
        joined->startBeat = start;

        if (joined->type == Clip::Type::Midi)
        {
            joined->lengthBeats = end - start;
            for (auto& c : clips)
                for (auto n : c->notes)
                {
                    if (n.start < 0 || n.start >= c->lengthBeats) continue;   // trimmed away
                    n.length = juce::jmin (n.length, c->lengthBeats - n.start);
                    n.start += c->startBeat - start;
                    joined->notes.push_back (n);
                }
            std::sort (joined->notes.begin(), joined->notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        }
        else
        {
            // mix every clip (with its fades and pitch edits) into one file
            const double sr = clips.front()->audio != nullptr ? clips.front()->audio->sampleRate : 48000.0;
            const int total = (int) std::ceil ((end - start) * spb * sr) + 1;
            juce::AudioBuffer<float> mix (2, total);
            mix.clear();
            for (auto& c : clips)
            {
                const AudioData* data = c->getPlaybackAudio();
                if (data == nullptr) continue;
                const auto& src = data->buffer;
                const int at = (int) std::lround ((c->startBeat - start) * spb * sr);
                const int n = (int) std::lround (c->lengthSeconds * sr);
                for (int i = 0; i < n && at + i < total; ++i)
                {
                    const double t = i / sr;
                    const double sp = (c->offsetSeconds + t) * data->sampleRate;
                    const int k = (int) sp;
                    if (k < 0 || k + 1 >= src.getNumSamples()) continue;
                    const float frac = (float) (sp - k);
                    float g = 1.0f;
                    if (c->fadeInSeconds > 0 && t < c->fadeInSeconds) g *= (float) std::sin (juce::MathConstants<double>::halfPi * t / c->fadeInSeconds);
                    if (c->fadeOutSeconds > 0 && c->lengthSeconds - t < c->fadeOutSeconds)
                        g *= (float) std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, c->lengthSeconds - t) / c->fadeOutSeconds);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        auto* s = src.getReadPointer (ch);
                        mix.addSample (ch, at + i, g * (s[k] + frac * (s[k + 1] - s[k])));
                    }
                }
            }
            const auto file = writeWav (mix, sr, joined->name + " (joined)");
            joined->audio = file.existsAsFile() ? p.audioCache.load (file) : nullptr;
            if (joined->audio == nullptr) continue;
            joined->name = joined->name + " (joined)";
            joined->offsetSeconds = 0;
            joined->lengthSeconds = (end - start) * spb;
        }

        {
            const juce::ScopedLock sl (p.lock);
            auto t = p.findTrack (trackId);
            if (t == nullptr) continue;
            for (auto& c : clips)
                t->clips.erase (std::remove (t->clips.begin(), t->clips.end(), c), t->clips.end());
            joined->id = p.newId();
            t->clips.push_back (joined);
        }
        made.push_back (joined->id);
    }
    if (! made.empty()) p.changed();
    return made;
}

Clipboard copy (const Project& p, const std::vector<int>& ids)
{
    Clipboard cb;
    double first = 1.0e9, last = 0;
    for (int id : ids)
    {
        TrackPtr owner;
        if (auto c = p.findClip (id, &owner); c != nullptr && owner != nullptr)
        {
            int index = 0;
            for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i] == owner) index = i;
            cb.items.push_back ({ owner->id, index, *c });
            first = juce::jmin (first, c->startBeat);
            last = juce::jmax (last, c->getEndBeat (p.bpm));
        }
    }
    for (auto& it : cb.items) it.clip.startBeat -= first;   // relative to the earliest clip
    cb.span = cb.items.empty() ? 0 : last - first;
    return cb;
}

Clipboard copyRange (const Project& p, const std::vector<int>& trackIds, double from, double to)
{
    Clipboard cb;
    if (to <= from) return cb;
    const double spb = 60.0 / p.bpm;
    for (int tid : trackIds)
    {
        auto t = p.findTrack (tid);
        if (t == nullptr) continue;
        int index = 0;
        for (int i = 0; i < (int) p.tracks.size(); ++i) if (p.tracks[(size_t) i] == t) index = i;
        const juce::ScopedLock sl (p.lock);
        for (auto& src : t->clips)
        {
            const double s = src->startBeat, e = src->getEndBeat (p.bpm);
            if (e <= from + 1.0e-9 || s >= to - 1.0e-9) continue;
            Clip c = *src;
            const double a = juce::jmax (from, s), b = juce::jmin (to, e);
            const double cutStart = a - s;                     // beats trimmed off the front
            if (c.type == Clip::Type::Audio)
            {
                c.offsetSeconds += cutStart * spb;
                c.lengthSeconds = (b - a) * spb;
                c.fadeInSeconds = a > s ? 0.0 : juce::jmin (c.fadeInSeconds, c.lengthSeconds);
                c.fadeOutSeconds = b < e ? 0.0 : juce::jmin (c.fadeOutSeconds, c.lengthSeconds);
            }
            else
            {
                std::vector<MidiNote> keep;
                for (auto n : c.notes)
                {
                    if (n.start >= cutStart + (b - a) - 1.0e-9 || n.start + n.length <= cutStart + 1.0e-9) continue;   // outside the part
                    if (n.start < cutStart) { n.length -= cutStart - n.start; n.start = cutStart; }   // held into the part: from its start
                    n.start -= cutStart;
                    n.length = juce::jmin (n.length, (b - a) - n.start);
                    keep.push_back (n);
                }
                c.notes = keep;
                c.lengthBeats = b - a;
            }
            c.startBeat = a - from;
            cb.items.push_back ({ t->id, index, c });
        }
    }
    cb.span = to - from;
    return cb;
}

std::vector<int> paste (Project& p, const Clipboard& cb, double atBeat, int selectedTrackId)
{
    std::vector<int> made;
    if (cb.empty()) return made;

    bool oneTrack = true;
    for (auto& it : cb.items) oneTrack = oneTrack && it.trackId == cb.items.front().trackId;
    auto selected = p.findTrack (selectedTrackId);

    for (auto& it : cb.items)
    {
        int target = it.trackId;
        if (oneTrack && selected != nullptr && (selected->type == Track::Type::Audio) == (it.clip.type == Clip::Type::Audio))
            target = selected->id;
        if (p.findTrack (target) == nullptr && it.trackIndex < (int) p.tracks.size())
            target = p.tracks[(size_t) it.trackIndex]->id;   // the track was deleted: use the one in its place
        if (auto c = p.addClipCopy (target, it.clip, atBeat + it.clip.startBeat))
            made.push_back (c->id);
    }
    return made;
}

} // namespace rs::clipops
