// =============================================================================
//  Boom: how the song sounds somewhere else.
//
//  Put it last on the master and pick a place: a car, a kitchen radio, a phone,
//  earbuds, a club, the room next door... Each place is an approximation built
//  from what those speakers and rooms typically do to sound: how low and how
//  high they reach, the bumps in between, mono or narrow stereo, a small
//  speaker straining when it's loud, the limiter a phone or a Bluetooth speaker
//  puts on, the room around it, and the noise you hear it over.
//
//  Boom is for listening only: mixdowns, exports and RENASOUND's own analyses
//  (which render offline) go straight through it.
// =============================================================================
#include "Effects.h"
#include "DspHelpers.h"
#include "UI/Faceplate.h"
#include "UI/GearKit.h"

namespace rs
{

using namespace facekit;

namespace
{
    using T = BiquadCoefs::Type;
    struct Band { T type; double freq, q, db; };

    struct Place
    {
        const char* name;
        const char* group;
        const char* listenFor;     // what to check there
        std::vector<Band> eq;
        float width;               // 0 = mono, 1 = as it is
        float drive;               // how hard the speaker strains at normal volume
        float squeeze;             // the limiter / DSP that small speakers and phones put on
        float room, roomSize, damping;
        int noise;                 // 0 none, 1 road, 2 crowd, 3 room tone
        float trimDb;              // its own level (the room next door is quieter)
    };

    const std::vector<Place>& places()
    {
        static const std::vector<Place> p {
            { "Off", "", "Boom is off: you're hearing your own speakers.", {}, 1.0f, 0, 0, 0, 0, 0, 0, 0 },
            // ---- car & radio ----
            { "Car", "Car & radio",
              "The cabin swells the low end: does the kick still punch, or do the bass notes boom and hide it? Is the vocal clear over road noise?",
              { { T::HighPass, 35, 0.7, 0 }, { T::LowShelf, 100, 0.8, 7 }, { T::Peak, 240, 1.0, -4 }, { T::Peak, 2600, 1.4, 3 },
                { T::HighShelf, 9000, 0.7, -5 }, { T::LowPass, 15000, 0.7, 0 } },
              0.6f, 0.06f, 0.2f, 0.07f, 0.12f, 0.7f, 1, 0 },
            { "Kitchen radio", "Car & radio",
              "One small speaker and no bass: can you still hear the bass line (its harmonics) and the kick? Does the vocal sit on top without getting harsh?",
              { { T::HighPass, 170, 0.9, 0 }, { T::HighPass, 170, 0.9, 0 }, { T::Peak, 900, 1.0, 5 }, { T::Peak, 3000, 2.0, 3 },
                { T::LowPass, 6500, 0.7, 0 } },
              0.0f, 0.25f, 0.5f, 0.15f, 0.25f, 0.3f, 3, 0 },
            { "Clock radio", "Car & radio",
              "The worst case: only the mids are left. Is the song still recognisable, and do the vocal and the hook come through?",
              { { T::HighPass, 320, 0.8, 0 }, { T::HighPass, 320, 0.8, 0 }, { T::Peak, 1200, 1.0, 6 }, { T::LowPass, 4500, 0.8, 0 },
                { T::LowPass, 4500, 0.8, 0 } },
              0.0f, 0.35f, 0.6f, 0.05f, 0.1f, 0.5f, 0, 0 },
            // ---- phone & laptop ----
            { "Phone speaker", "Phone & laptop",
              "Nothing below about 500 Hz and a limiter on everything: is the bass audible at all? Does the mix pump or turn harsh when it gets busy?",
              { { T::HighPass, 480, 0.75, 0 }, { T::HighPass, 480, 0.75, 0 }, { T::Peak, 1800, 1.0, 6 }, { T::Peak, 4200, 2.0, 4 },
                { T::LowPass, 9000, 0.7, 0 } },
              0.0f, 0.15f, 0.85f, 0, 0, 0, 0, 0 },
            { "Laptop", "Phone & laptop",
              "Thin and narrow: are the low mids too thick or too empty? Do wide sounds disappear when the stereo shrinks?",
              { { T::HighPass, 200, 0.8, 0 }, { T::HighPass, 200, 0.8, 0 }, { T::Peak, 1000, 1.0, 3 }, { T::Peak, 3000, 1.5, -3 },
                { T::Peak, 5500, 1.5, 3 }, { T::LowPass, 13000, 0.7, 0 } },
              0.35f, 0.1f, 0.5f, 0.1f, 0.2f, 0.5f, 3, 0 },
            { "Tablet", "Phone & laptop",
              "A little more body than a phone: do the bass and kick keep their place, and does the top end stay smooth?",
              { { T::HighPass, 240, 0.8, 0 }, { T::HighPass, 240, 0.8, 0 }, { T::Peak, 2500, 1.2, 3 }, { T::LowPass, 12000, 0.7, 0 } },
              0.5f, 0.08f, 0.5f, 0.05f, 0.15f, 0.5f, 0, 0 },
            { "Earbuds", "Phone & laptop",
              "Cheap earbuds lose bass and get bright: are the S sounds and hi-hats sharp? Does the low end vanish?",
              { { T::LowShelf, 130, 0.7, -8 }, { T::Peak, 3000, 1.5, 4 }, { T::Peak, 8000, 2.0, 4 }, { T::LowPass, 16000, 0.7, 0 } },
              1.0f, 0.04f, 0, 0, 0, 0, 0, 0 },
            // ---- headphones & club ----
            { "Studio headphones", "Headphones & club",
              "Close to the truth: listen for small things (clicks, edits, reverb tails, noise) and for how wide everything is.",
              { { T::Peak, 60, 1.0, 1.5 }, { T::Peak, 3000, 1.5, -1 }, { T::HighShelf, 10000, 0.7, 1 } },
              1.0f, 0, 0, 0, 0, 0, 0, 0 },
            { "Bluetooth speaker", "Headphones & club",
              "Boosted bass and a DSP limiter: does the low end make the whole mix duck and pump? Is it still clear when it's loud?",
              { { T::HighPass, 70, 0.8, 0 }, { T::HighPass, 70, 0.8, 0 }, { T::LowShelf, 110, 0.8, 6 }, { T::Peak, 400, 1.0, -3 },
                { T::Peak, 3000, 1.2, 3 }, { T::LowPass, 12000, 0.7, 0 } },
              0.2f, 0.2f, 0.85f, 0.12f, 0.3f, 0.5f, 0, 0 },
            { "Club PA", "Headphones & club",
              "A big sub and a big room: do the kick and bass fight? Is the low end tight, and does the mix hold up in near-mono?",
              { { T::HighPass, 30, 0.7, 0 }, { T::LowShelf, 95, 0.8, 9 }, { T::Peak, 300, 1.0, -2 }, { T::Peak, 2500, 1.0, 2 },
                { T::HighShelf, 12000, 0.7, -4 } },
              0.4f, 0.1f, 0.6f, 0.3f, 0.8f, 0.5f, 2, 0 },
            // ---- rooms ----
            { "Living-room TV", "Rooms",
              "TV speakers favour speech: is the vocal too loud or too quiet against the music? Does it still sound full?",
              { { T::HighPass, 120, 0.8, 0 }, { T::HighPass, 120, 0.8, 0 }, { T::Peak, 2500, 1.0, 3 }, { T::HighShelf, 10000, 0.7, -3 },
                { T::LowPass, 14000, 0.7, 0 } },
              0.5f, 0.05f, 0.4f, 0.18f, 0.4f, 0.6f, 3, 0 },
            { "Bathroom", "Rooms",
              "A phone on the sink in a tiled room: do the reflections smear the rhythm? Does any note ring out too long?",
              { { T::HighPass, 400, 0.75, 0 }, { T::HighPass, 400, 0.75, 0 }, { T::Peak, 1500, 1.0, 5 }, { T::LowPass, 9000, 0.7, 0 } },
              0.0f, 0.12f, 0.7f, 0.45f, 0.45f, 0.1f, 0, 0 },
            { "Big hall", "Rooms",
              "Far away in a reverberant room: do the fast parts blur? Does the low end turn to mud, and does the vocal stay intelligible?",
              { { T::HighPass, 45, 0.7, 0 }, { T::Peak, 200, 0.8, 2 }, { T::HighShelf, 8000, 0.7, -3 } },
              0.5f, 0.05f, 0.3f, 0.5f, 0.95f, 0.4f, 2, -3 },
            { "Next room", "Rooms",
              "Through a wall, only the lows and the loudest mids get through: which parts carry the song when the detail is gone?",
              { { T::LowPass, 420, 0.7, 0 }, { T::LowPass, 420, 0.7, 0 }, { T::LowShelf, 80, 0.8, 4 } },
              0.0f, 0, 0.3f, 0.2f, 0.5f, 0.9f, 3, -12 } };
        return p;
    }

    juce::StringArray placeNames()
    {
        juce::StringArray s;
        for (auto& p : places()) s.add (p.name);
        return s;
    }
}

// =============================================================================
class BoomFx : public BuiltinFx
{
public:
    using BuiltinFx::processBlock;
    BoomFx() : BuiltinFx ("boom", "Boom", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "place", 1 }, "Listen on", placeNames(), 1));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "volume", 1 }, "Volume", juce::StringArray { "Quiet", "Normal", "Loud" }, 1));
        l.add (floatParam ("noise", "Background", Range (0, 100), 0, "%"));
        l.add (floatParam ("amount", "Amount", Range (0, 100), 100, "%"));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "match", 1 }, "Match loudness", true));
        return l;
    }

    double getTailLengthSeconds() const override { return 0.0; }

    void prepareToPlay (double sr, int block) override
    {
        currentSampleRate = sr;
        for (auto& c : chains) c.prepare (sr, block);
        active = 0;
        activePlace = -1;
        activeVolume = -1;
        dry.setSize (2, block);
        other.setSize (2, block);
        inPow = outPow = 1.0e-6;
        matchGain = 1.0f;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        const int n = b.getNumSamples();
        measureIn (b);
        // only for listening: an offline render (a mixdown, an export, an analysis) goes straight through
        if (isNonRealtime()) { measureOut (b); return; }
        if (b.getNumChannels() < 2 || n == 0) return;
        if (dry.getNumSamples() < n) { dry.setSize (2, n, false, false, true); other.setSize (2, n, false, false, true); }

        const int place = juce::roundToInt (param ("place"));
        const int volume = juce::roundToInt (param ("volume"));
        if (place <= 0) { fadeOffIfNeeded (b); measureOut (b); activePlace = 0; return; }

        for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, b, ch, 0, n);

        // a new place or volume: the new chain starts fresh and the old one fades out over this block
        if (place != activePlace || volume != activeVolume)
        {
            const bool crossfade = activePlace > 0;
            const int next = crossfade ? 1 - active : active;
            chains[(size_t) next].configure (places()[(size_t) place], volume, currentSampleRate);
            chains[(size_t) next].reset();
            if (crossfade)
            {
                for (int ch = 0; ch < 2; ++ch) other.copyFrom (ch, 0, b, ch, 0, n);
                chains[(size_t) active].process (other, n, param ("noise") * 0.01f);
                chains[(size_t) next].process (b, n, param ("noise") * 0.01f);
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* w = b.getWritePointer (ch);
                    const auto* o = other.getReadPointer (ch);
                    for (int i = 0; i < n; ++i) { const float t = (float) (i + 1) / (float) n; w[i] = w[i] * t + o[i] * (1.0f - t); }
                }
            }
            else chains[(size_t) next].process (b, n, param ("noise") * 0.01f);
            active = next;
            activePlace = place;
            activeVolume = volume;
        }
        else chains[(size_t) active].process (b, n, param ("noise") * 0.01f);

        // the same loudness as what came in (over about half a second), so you compare sound, not level
        const bool match = param ("match") > 0.5f;
        double pin = 0, pout = 0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* d = dry.getReadPointer (ch);
            const auto* w = b.getReadPointer (ch);
            for (int i = 0; i < n; ++i) { pin += (double) d[i] * d[i]; pout += (double) w[i] * w[i]; }
        }
        const double k = 1.0 - std::exp (-(double) n / (0.5 * currentSampleRate));
        inPow += (pin / (2 * n) - inPow) * k;
        outPow += (pout / (2 * n) - outPow) * k;
        float target = 1.0f;
        if (match && inPow > 1.0e-9 && outPow > 1.0e-12)
            target = juce::jlimit (0.125f, 8.0f, (float) std::sqrt (inPow / outPow));
        target *= juce::Decibels::decibelsToGain (places()[(size_t) place].trimDb);
        const float g0 = matchGain;
        matchGain += (target - matchGain) * 0.25f;
        const float amount = param ("amount") * 0.01f;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* w = b.getWritePointer (ch);
            const auto* d = dry.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float g = g0 + (matchGain - g0) * (float) (i + 1) / (float) n;
                w[i] = d[i] * (1.0f - amount) + w[i] * g * amount;
            }
        }
        wasOn = true;
        measureOut (b);
    }

    // the speaker and room's frequency response for the faceplate (the EQ part, in dB)
    double responseDb (double freq) const
    {
        const int place = juce::roundToInt (param ("place"));
        if (place <= 0) return 0.0;
        double m = 1.0;
        for (auto& band : Chain::bandsFor (places()[(size_t) place], juce::roundToInt (param ("volume"))))
            m *= BiquadCoefs::make (band.type, 48000.0, band.freq, band.q, band.db).magnitude (freq, 48000.0);
        return juce::Decibels::gainToDecibels (m, -60.0);
    }
    std::atomic<float> squeezeDb { 0.0f };   // how much the speaker's limiter is pulling down now

private:
    struct Chain
    {
        std::vector<Biquad> eq;
        float width = 1, drive = 0, squeeze = 0, noiseAmt = 0, threshDb = -6.0f;
        int noiseKind = 0;
        float env = 0, gr = 1;
        juce::Reverb reverb;
        bool useRoom = false;
        juce::Random rnd;
        float brown[2] {}, crowdLfo = 0, crowdPhase = 0;
        Biquad noiseFilter;
        double sr = 44100;
        BoomFx* owner = nullptr;

        void prepare (double rate, int) { sr = rate; reverb.setSampleRate (rate); }

        // the quieter you listen, the less bass and air you hear; loud, small speakers strain
        static std::vector<Band> bandsFor (const Place& p, int volume)
        {
            auto bands = p.eq;
            if (volume == 0) { bands.push_back ({ T::LowShelf, 110, 0.7, -6 }); bands.push_back ({ T::HighShelf, 10000, 0.7, -2 }); }
            return bands;
        }

        void configure (const Place& p, int volume, double rate)
        {
            sr = rate;
            eq.clear();
            for (auto& b : bandsFor (p, volume))
            {
                Biquad q;
                q.c = BiquadCoefs::make (b.type, rate, b.freq, b.q, b.db);
                eq.push_back (q);
            }
            width = p.width;
            drive = p.drive * (volume == 2 ? 2.5f : volume == 0 ? 0.3f : 1.0f);
            squeeze = juce::jlimit (0.0f, 1.0f, p.squeeze * (volume == 2 ? 1.3f : 1.0f));
            // the limiter only works on the peaks, and earlier the louder you play it
            threshDb = volume == 2 ? -12.0f : volume == 0 ? -3.0f : -6.0f;
            noiseKind = p.noise;
            useRoom = p.room > 0.0f;
            juce::Reverb::Parameters rp;
            rp.roomSize = p.roomSize;
            rp.damping = p.damping;
            rp.wetLevel = p.room;
            rp.dryLevel = 1.0f - 0.5f * p.room;
            rp.width = 0.8f;
            reverb.setParameters (rp);
            // the noise colour: road rumble low, a crowd in the mids, room tone soft and wide
            noiseFilter.c = noiseKind == 1 ? BiquadCoefs::make (T::LowPass, rate, 180, 0.7, 0)
                          : noiseKind == 2 ? BiquadCoefs::make (T::BandPass, rate, 900, 0.6, 0)
                                           : BiquadCoefs::make (T::LowPass, rate, 2500, 0.7, 0);
        }

        void reset()
        {
            for (auto& q : eq) q.reset();
            reverb.reset();
            noiseFilter.reset();
            env = 0; gr = 1;
            brown[0] = brown[1] = 0;
        }

        void process (juce::AudioBuffer<float>& b, int n, float noise)
        {
            auto* l = b.getWritePointer (0);
            auto* r = b.getWritePointer (1);
            const float relK = (float) std::exp (-1.0 / (0.15 * sr)), attK = (float) std::exp (-1.0 / (0.004 * sr));
            const float thresh = juce::Decibels::decibelsToGain (threshDb), ratio = 1.0f + squeeze * 9.0f;
            const float pre = 1.0f + drive * 8.0f, post = drive > 0 ? 1.0f / std::tanh (pre) : 1.0f;
            const float noiseGain = noise <= 0.0f ? 0.0f : juce::Decibels::decibelsToGain (-52.0f + 30.0f * noise);
            for (int i = 0; i < n; ++i)
            {
                // the speaker: mono or narrower stereo, then its frequency response
                const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]) * width;
                float a = m + s, z = m - s;
                for (auto& q : eq) { a = q.process (a, 0); z = q.process (z, 1); }
                // its limiter (phones, Bluetooth speakers): fast down, slow back, so busy parts pump
                if (squeeze > 0.0f)
                {
                    const float peak = juce::jmax (std::abs (a), std::abs (z));
                    env = peak > env ? attK * env + (1 - attK) * peak : relK * env + (1 - relK) * peak;
                    const float over = env > thresh ? std::pow (env / thresh, 1.0f / ratio - 1.0f) : 1.0f;
                    gr = over;
                    a *= gr; z *= gr;
                }
                // straining when pushed
                if (drive > 0.0f) { a = std::tanh (a * pre) * post; z = std::tanh (z * pre) * post; }
                // what you hear it over
                if (noiseGain > 0.0f && noiseKind > 0)
                {
                    float nz = rnd.nextFloat() * 2.0f - 1.0f;
                    if (noiseKind == 1) { brown[0] = 0.995f * brown[0] + 0.05f * nz; nz = brown[0] * 4.0f + 0.15f * nz; }
                    if (noiseKind == 2)
                    {
                        crowdPhase += (float) (0.7 / sr);
                        if (crowdPhase > 1.0f) crowdPhase -= 1.0f;
                        nz *= 0.6f + 0.4f * std::sin (juce::MathConstants<float>::twoPi * crowdPhase);
                    }
                    const float nl = noiseFilter.process (nz, 0) * noiseGain;
                    const float nr = noiseFilter.process (rnd.nextFloat() * 2.0f - 1.0f, 1) * noiseGain * (noiseKind == 1 ? 0.6f : 1.0f);
                    a += nl; z += noiseKind == 1 ? nl * 0.8f + nr * 0.4f : nr;
                }
                l[i] = a; r[i] = z;
            }
            if (useRoom) reverb.processStereo (l, r, n);
            if (owner != nullptr) owner->squeezeDb = juce::Decibels::gainToDecibels (gr);
        }
    };

    std::array<Chain, 2> chains;
    int active = 0, activePlace = -1, activeVolume = -1;
    juce::AudioBuffer<float> dry, other;
    double inPow = 1.0e-6, outPow = 1.0e-6;
    float matchGain = 1.0f;
    bool wasOn = false;

    void fadeOffIfNeeded (juce::AudioBuffer<float>&)
    {
        // switching to Off mid-song: the chains start fresh next time (no old reverb tail comes back)
        if (wasOn) { for (auto& c : chains) c.reset(); wasOn = false; activeVolume = -1; }
    }

public:
    void linkChains() { for (auto& c : chains) c.owner = this; }
};

// =============================================================================
//  The faceplate: a dark stage. Tiles with a drawing of each place (coloured by group),
//  the chosen place drawn large with sound rings that move with the music, and what the
//  speaker does to the sound as a glowing curve.
// =============================================================================
namespace
{
    // a simple line drawing of each place, in a square box (stroke it, fill bits of it)
    void drawIcon (juce::Graphics& g, int place, juce::Rectangle<float> r, juce::Colour c, float stroke)
    {
        const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
        auto P = [&] (float fx, float fy) { return juce::Point<float> (x + fx * w, y + fy * h); };
        auto R = [&] (float fx, float fy, float fw, float fh) { return juce::Rectangle<float> (x + fx * w, y + fy * h, fw * w, fh * h); };
        juce::Path p;
        juce::PathStrokeType st (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (c);
        switch (place)
        {
            case 0:   // off: a power sign
                p.addCentredArc (x + w * 0.5f, y + h * 0.55f, w * 0.3f, h * 0.3f, 0, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
                p.startNewSubPath (P (0.5f, 0.18f)); p.lineTo (P (0.5f, 0.5f));
                g.strokePath (p, st);
                break;
            case 1:   // car
                p.startNewSubPath (P (0.06f, 0.66f)); p.lineTo (P (0.06f, 0.5f)); p.lineTo (P (0.22f, 0.46f)); p.lineTo (P (0.34f, 0.28f));
                p.lineTo (P (0.68f, 0.28f)); p.lineTo (P (0.8f, 0.46f)); p.lineTo (P (0.94f, 0.5f)); p.lineTo (P (0.94f, 0.66f)); p.closeSubPath();
                p.startNewSubPath (P (0.38f, 0.33f)); p.lineTo (P (0.38f, 0.46f)); p.startNewSubPath (P (0.62f, 0.33f)); p.lineTo (P (0.62f, 0.46f));
                p.startNewSubPath (P (0.22f, 0.46f)); p.lineTo (P (0.8f, 0.46f));
                g.strokePath (p, st);
                g.fillEllipse (R (0.18f, 0.6f, 0.16f, 0.16f)); g.fillEllipse (R (0.66f, 0.6f, 0.16f, 0.16f));
                break;
            case 2:   // kitchen radio
                p.addRoundedRectangle (R (0.1f, 0.34f, 0.8f, 0.5f), w * 0.06f);
                p.startNewSubPath (P (0.3f, 0.34f)); p.lineTo (P (0.62f, 0.1f));
                g.strokePath (p, st);
                g.drawEllipse (R (0.18f, 0.44f, 0.3f, 0.3f), stroke);
                g.fillEllipse (R (0.28f, 0.54f, 0.1f, 0.1f));
                g.fillRoundedRectangle (R (0.56f, 0.46f, 0.24f, 0.08f), 2); g.fillEllipse (R (0.6f, 0.6f, 0.13f, 0.13f));
                break;
            case 3:   // clock radio
                p.addRoundedRectangle (R (0.08f, 0.3f, 0.84f, 0.46f), h * 0.12f);
                g.strokePath (p, st);
                g.setFont (juce::FontOptions (h * 0.24f, juce::Font::bold));
                g.drawText ("7:00", R (0.12f, 0.36f, 0.5f, 0.34f), juce::Justification::centred);
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) g.fillEllipse (R (0.66f + i * 0.07f, 0.42f + j * 0.08f, 0.035f, 0.035f));
                break;
            case 4:   // phone
                p.addRoundedRectangle (R (0.3f, 0.08f, 0.4f, 0.84f), w * 0.07f);
                g.strokePath (p, st);
                g.fillRoundedRectangle (R (0.43f, 0.14f, 0.14f, 0.035f), 2);
                for (int i = 0; i < 3; ++i) g.fillEllipse (R (0.42f + i * 0.06f, 0.82f, 0.035f, 0.035f));
                break;
            case 5:   // laptop
                p.addRoundedRectangle (R (0.18f, 0.18f, 0.64f, 0.46f), w * 0.03f);
                p.startNewSubPath (P (0.06f, 0.74f)); p.lineTo (P (0.94f, 0.74f)); p.lineTo (P (0.86f, 0.66f)); p.lineTo (P (0.14f, 0.66f)); p.closeSubPath();
                g.strokePath (p, st);
                break;
            case 6:   // tablet
                p.addRoundedRectangle (R (0.16f, 0.12f, 0.68f, 0.76f), w * 0.07f);
                g.strokePath (p, st);
                g.fillEllipse (R (0.47f, 0.8f, 0.06f, 0.06f));
                break;
            case 7:   // earbuds
                for (float off : { 0.0f, 0.4f })
                {
                    juce::Path e;
                    e.addEllipse (R (0.12f + off, 0.2f, 0.28f, 0.28f));
                    e.startNewSubPath (P (0.32f + off, 0.44f)); e.lineTo (P (0.32f + off, 0.82f));
                    g.strokePath (e, st);
                }
                break;
            case 8:   // studio headphones
                p.addCentredArc (x + w * 0.5f, y + h * 0.56f, w * 0.34f, h * 0.38f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (p, st);
                g.fillRoundedRectangle (R (0.08f, 0.5f, 0.18f, 0.32f), w * 0.06f);
                g.fillRoundedRectangle (R (0.74f, 0.5f, 0.18f, 0.32f), w * 0.06f);
                break;
            case 9:   // bluetooth speaker
                p.addRoundedRectangle (R (0.08f, 0.3f, 0.84f, 0.4f), h * 0.2f);
                g.strokePath (p, st);
                for (int i = 0; i < 7; ++i) for (int j = 0; j < 3; ++j) g.fillEllipse (R (0.2f + i * 0.09f, 0.39f + j * 0.08f, 0.035f, 0.035f));
                break;
            case 10:  // club PA: two stacked boxes, a big cone in the bottom one
                p.addRectangle (R (0.22f, 0.06f, 0.56f, 0.34f));
                p.addRectangle (R (0.22f, 0.44f, 0.56f, 0.5f));
                g.strokePath (p, st);
                g.drawEllipse (R (0.32f, 0.5f, 0.36f, 0.36f), stroke);
                g.fillEllipse (R (0.44f, 0.62f, 0.12f, 0.12f));
                g.drawEllipse (R (0.4f, 0.13f, 0.2f, 0.2f), stroke);
                break;
            case 11:  // living-room TV
                p.addRoundedRectangle (R (0.06f, 0.16f, 0.88f, 0.54f), w * 0.03f);
                p.startNewSubPath (P (0.4f, 0.84f)); p.lineTo (P (0.6f, 0.84f));
                p.startNewSubPath (P (0.5f, 0.7f)); p.lineTo (P (0.5f, 0.84f));
                g.strokePath (p, st);
                break;
            case 12:  // bathroom: a tub and drops
                p.startNewSubPath (P (0.06f, 0.5f)); p.lineTo (P (0.94f, 0.5f));
                p.startNewSubPath (P (0.12f, 0.5f)); p.quadraticTo (P (0.14f, 0.8f), P (0.3f, 0.8f)); p.lineTo (P (0.7f, 0.8f)); p.quadraticTo (P (0.86f, 0.8f), P (0.88f, 0.5f));
                p.startNewSubPath (P (0.2f, 0.5f)); p.lineTo (P (0.2f, 0.16f)); p.lineTo (P (0.34f, 0.16f));
                p.startNewSubPath (P (0.26f, 0.8f)); p.lineTo (P (0.22f, 0.9f)); p.startNewSubPath (P (0.74f, 0.8f)); p.lineTo (P (0.78f, 0.9f));
                g.strokePath (p, st);
                g.fillEllipse (R (0.33f, 0.26f, 0.05f, 0.08f)); g.fillEllipse (R (0.4f, 0.34f, 0.05f, 0.08f));
                break;
            case 13:  // big hall: a roof and columns
                p.startNewSubPath (P (0.06f, 0.34f)); p.lineTo (P (0.5f, 0.1f)); p.lineTo (P (0.94f, 0.34f)); p.closeSubPath();
                p.startNewSubPath (P (0.06f, 0.88f)); p.lineTo (P (0.94f, 0.88f));
                for (float cx : { 0.2f, 0.4f, 0.6f, 0.8f }) { p.startNewSubPath (P (cx, 0.4f)); p.lineTo (P (cx, 0.82f)); }
                g.strokePath (p, st);
                break;
            case 14:  // next room: bricks and a note coming through
                for (int row = 0; row < 4; ++row)
                {
                    const float ry = 0.16f + row * 0.18f;
                    p.addRectangle (R (0.08f, ry, 0.84f, 0.18f));
                    for (float bx = (row % 2 ? 0.29f : 0.5f); bx < 0.92f; bx += 0.42f) { p.startNewSubPath (P (bx, ry)); p.lineTo (P (bx, ry + 0.18f)); }
                }
                g.strokePath (p, juce::PathStrokeType (stroke * 0.7f));
                break;
            default: break;
        }
    }
}

class BoomFace : public EffectFace, private juce::AudioProcessorParameter::Listener
{
public:
    explicit BoomFace (BoomFx& f) : EffectFace (f, gear::skin ("boom")), boom (f)
    {
        placeParam = dynamic_cast<juce::AudioParameterChoice*> (f.state.getParameter ("place"));
        placeParam->addListener (this);
        volume = choice ("volume");
        knob ("noise", "Background", juce::Colour (greyC), 58);
        knob ("amount", "Amount", juce::Colour (greyC), 58);
        match = toggle ("match", "Match loudness");
        // light controls: white with a hairline, the chosen one black
        auto lightButton = [] (juce::TextButton& b)
        {
            b.setColour (juce::TextButton::buttonColourId, juce::Colours::white);
            b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (inkC));
            b.setColour (juce::TextButton::textColourOffId, juce::Colour (inkC));
            b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            b.setColour (juce::ComboBox::outlineColourId, juce::Colour (lineC));
        };
        for (auto* c : volume->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) lightButton (*b);
        lightButton (*match);
        for (auto* k : knobs)
        {
            k->slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::white);
            k->slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (inkC));
            k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (lineC));
            k->label.setFont (theme::font (11.0f));
        }
        setSize (1000, 700);
        startTimerHz (40);
    }
    ~BoomFace() override { placeParam->removeListener (this); }

    // clean white: white paper, black lines and type, one red
    static constexpr juce::uint32 paperC = 0xfffafafa, inkC = 0xff111111, greyC = 0xff8a8a8a, lineC = 0xffdedede, redC = 0xffe8402a;

    void paint (juce::Graphics& g) override
    {
        const int place = placeParam->getIndex();
        const auto& p = places()[(size_t) place];
        const juce::Colour paper (paperC), ink (inkC), grey (greyC), line (lineC), red (redC);
        g.fillAll (paper);
        g.setColour (line);
        g.drawRect (getLocalBounds(), 1);

        // the name: lower case, a red dot
        g.setColour (ink);
        g.setFont (juce::FontOptions (34.0f, juce::Font::bold));
        g.drawText ("boom", juce::Rectangle<float> (24, 14, 110, 44), juce::Justification::centredLeft);
        g.setColour (red);
        g.fillEllipse (122, 38, 9, 9);
        g.setColour (grey);
        g.setFont (theme::font (12.0f));
        g.drawText ("How your song sounds out there", juce::Rectangle<float> (150, 24, 320, 30), juce::Justification::centredLeft);

        // the tiles: white with a hairline; the chosen one black
        for (int i = 0; i < (int) tiles.size(); ++i)
        {
            const auto& t = places()[(size_t) i];
            auto r = tiles[(size_t) i];
            const bool sel = i == place, hover = i == hoverTile;
            g.setColour (sel ? ink : juce::Colours::white);
            g.fillRoundedRectangle (r, 8);
            g.setColour (sel ? ink : hover ? ink.withAlpha (0.6f) : line);
            g.drawRoundedRectangle (r, 8, 1.0f);
            auto iconBox = r.withTrimmedBottom (18).reduced (r.getWidth() * 0.28f, 8);
            iconBox = iconBox.withSizeKeepingCentre (juce::jmin (iconBox.getWidth(), iconBox.getHeight()), juce::jmin (iconBox.getWidth(), iconBox.getHeight()));
            drawIcon (g, i, iconBox, sel ? juce::Colours::white : ink, 1.5f);
            g.setColour (sel ? juce::Colours::white : ink.withAlpha (0.85f));
            g.setFont (theme::font (11.0f));
            g.drawText (t.name, r.removeFromBottom (20).reduced (4, 0), juce::Justification::centred, true);
        }
        g.setFont (theme::font (10.5f));
        g.setColour (grey);
        for (auto& [name, hr] : headings) g.drawText (name, hr, juce::Justification::centredLeft);

        // the stage: the place drawn large, thin red rings moving with the music
        const float level = juce::jlimit (0.0f, 1.0f, (boom.outputDb.load() + 48.0f) / 48.0f);
        const auto centre = juce::Point<float> (stage.getCentreX(), stage.getY() + 92);
        g.setColour (line);
        g.drawHorizontalLine ((int) stage.getY(), stage.getX(), stage.getRight());
        if (place > 0)
            for (int k = 0; k < 3; ++k)
            {
                const float ph = std::fmod (ringPhase + k / 3.0f, 1.0f);
                const float radius = 58.0f + ph * 110.0f;
                g.setColour (red.withAlpha ((1.0f - ph) * (0.15f + 0.55f * level)));
                g.drawEllipse (centre.x - radius, centre.y - radius * 0.6f, radius * 2, radius * 1.2f, 1.0f);
            }
        drawIcon (g, place, juce::Rectangle<float> (96, 96).withCentre (centre), ink, 2.5f);
        g.setColour (ink);
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText (place == 0 ? juce::String ("Your own speakers") : juce::String (p.name), stage.withTop (centre.y + 70).withHeight (34), juce::Justification::centred);
        if (place > 0)
        {
            juce::StringArray extras;
            extras.add (p.width < 0.05f ? "mono" : p.width < 0.95f ? "narrower stereo" : "full stereo");
            if (p.room > 0.0f) extras.add (p.room > 0.3f ? "big room" : "room sound");
            if (p.squeeze > 0.5f) extras.add ("limiter");
            if (p.drive > 0.15f) extras.add ("strains when loud");
            g.setColour (grey);
            g.setFont (theme::font (12.0f));
            g.drawText (extras.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  ")), stage.withTop (centre.y + 104).withHeight (18), juce::Justification::centred);
        }
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (theme::font (13.0f));
        g.drawFittedText (p.listenFor, stage.withTop (centre.y + 132).withHeight (48).reduced (24, 0).toNearestInt(), juce::Justification::centredTop, 3);

        // the curve: a thin red line on white
        auto plot = curveArea.reduced (34, 8).withTrimmedBottom (14).withTrimmedTop (10);
        g.setColour (line);
        g.drawHorizontalLine ((int) curveArea.getY(), curveArea.getX(), curveArea.getRight());
        auto yOf = [&] (double db) { return (float) (plot.getCentreY() - juce::jlimit (-30.0, 15.0, db + 7.5) / 45.0 * plot.getHeight()); };
        g.setFont (theme::font (10.0f));
        for (int db : { 12, 0, -12, -24 })
        {
            g.setColour (db == 0 ? grey.withAlpha (0.6f) : line);
            g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
            g.setColour (grey);
            g.drawText (juce::String (db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (plot.getX() - 32, yOf (db) - 6, 26, 12), juce::Justification::right);
        }
        for (double fr : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float fxp = plot.getX() + (float) (std::log (fr / 20.0) / std::log (1000.0)) * plot.getWidth();
            g.setColour (grey);
            g.drawText (fr >= 1000 ? juce::String (fr / 1000.0, 0) + "k" : juce::String ((int) fr), juce::Rectangle<float> (fxp - 20, plot.getBottom() + 2, 40, 12), juce::Justification::centred);
        }
        juce::Path curve, fill;
        for (int px = 0; px <= (int) plot.getWidth(); px += 2)
        {
            const double fr = 20.0 * std::pow (1000.0, px / (double) plot.getWidth());
            const float cxp = plot.getX() + px, cy = yOf (boom.responseDb (fr));
            if (px == 0) { curve.startNewSubPath (cxp, cy); fill.startNewSubPath (cxp, yOf (0)); }
            curve.lineTo (cxp, cy); fill.lineTo (cxp, cy);
        }
        fill.lineTo (plot.getRight(), yOf (0)); fill.closeSubPath();
        g.setColour (red.withAlpha (0.08f));
        g.fillPath (fill);
        g.setColour (red);
        g.strokePath (curve, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (grey);
        g.setFont (theme::font (11.0f));
        g.drawText ("What the speaker does", curveArea.reduced (0, 6).removeFromTop (12), juce::Justification::topLeft);
        if (place > 0 && p.squeeze > 0.0f)
        {
            const float sq = boom.squeezeDb.load();
            g.setColour (sq < -1.0f ? red : grey);
            g.drawText ("Limiter " + juce::String (sq, 1) + " dB", curveArea.reduced (0, 6).removeFromTop (12), juce::Justification::topRight);
        }

        g.setColour (grey);
        g.setFont (theme::font (11.0f));
        g.drawText ("Only for listening: mixdowns and exports go straight through Boom. Put it last on the master.", footer, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (22, 14);
        r.removeFromTop (54);
        footer = r.removeFromBottom (18).toFloat();
        auto controls = r.removeFromBottom (96);
        r.removeFromBottom (8);
        // tiles on the left: Off, then four groups of up to four, one group to a row
        auto left = r.removeFromLeft (470).toFloat();
        r.removeFromLeft (16);
        tiles.assign (places().size(), {});
        headings.clear();
        const char* groups[] { "Car & radio", "Phone & laptop", "Headphones & club", "Rooms" };
        const float tileW = (left.getWidth() - 3 * 8) / 4.0f, tileH = 76;
        for (int gi = 0; gi < 4; ++gi)
        {
            headings.push_back ({ groups[gi], left.removeFromTop (16) });
            auto row = left.removeFromTop (tileH);
            left.removeFromTop (8);
            int k = 0;
            for (int i = 1; i < (int) places().size(); ++i)
                if (juce::String (places()[(size_t) i].group) == groups[gi])
                    tiles[(size_t) i] = juce::Rectangle<float> (row.getX() + k++ * (tileW + 8), row.getY(), tileW, tileH);
        }
        // Off goes into the free slot of the headphones row
        tiles[0] = juce::Rectangle<float> (left.getX() + 3 * (tileW + 8), headings[2].second.getBottom(), tileW, tileH);
        // the stage and the curve on the right
        auto right = r.toFloat();
        curveArea = right.removeFromBottom (150);
        right.removeFromBottom (8);
        stage = right;
        // controls
        auto c = controls.reduced (0, 6);
        volume->setBounds (c.removeFromLeft (300).withSizeKeepingCentre (300, 32));
        c.removeFromLeft (20);
        match->setBounds (c.removeFromLeft (180).withSizeKeepingCentre (180, 32));
        knobs[1]->setBounds (c.removeFromRight (100));
        knobs[0]->setBounds (c.removeFromRight (100));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        int h = -1;
        for (int i = 0; i < (int) tiles.size(); ++i) if (tiles[(size_t) i].contains (e.position)) h = i;
        if (h != hoverTile) { hoverTile = h; repaint(); }
        setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { if (hoverTile >= 0) { hoverTile = -1; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < (int) tiles.size(); ++i)
            if (tiles[(size_t) i].contains (e.position))
            {
                placeParam->beginChangeGesture();
                placeParam->setValueNotifyingHost (placeParam->convertTo0to1 ((float) i));
                placeParam->endChangeGesture();
            }
    }

    void timerCallback() override
    {
        ringPhase = std::fmod (ringPhase + 0.012f, 1.0f);
        repaint();
    }

private:
    BoomFx& boom;
    juce::AudioParameterChoice* placeParam = nullptr;
    Switch* volume = nullptr;
    juce::TextButton* match = nullptr;
    std::vector<juce::Rectangle<float>> tiles;
    std::vector<std::pair<const char*, juce::Rectangle<float>>> headings;
    juce::Rectangle<float> stage, curveArea, footer;
    int hoverTile = -1;
    float ringPhase = 0;

    void parameterValueChanged (int, float) override
    {
        juce::Component::SafePointer<BoomFace> sp (this);
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->repaint(); });
    }
    void parameterGestureChanged (int, bool) override {}
};

std::unique_ptr<BuiltinFx> createBoom()
{
    auto b = std::make_unique<BoomFx>();
    b->linkChains();
    return b;
}

juce::AudioProcessorEditor* createFaceplateBoom (BuiltinFx& fx)
{
    if (auto* p = dynamic_cast<BoomFx*> (&fx)) return new BoomFace (*p);
    return nullptr;
}

} // namespace rs
