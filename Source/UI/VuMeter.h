#pragma once
#include <JuceHeader.h>
#include "../Model.h"
#include "Theme.h"

namespace rs
{

// =============================================================================
//  The LED spectrum beside the clock: the master output split into bands from
//  the lows (left) to the highs (right), each a column of LEDs, green to yellow
//  to red, with a peak LED that hangs a moment before it falls. A clip light
//  sits on the right and stays on until it's clicked.
// =============================================================================
class VuMeter : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    static constexpr int numBands = 16, numLeds = 10;

    explicit VuMeter (Project& p) : project (p), fft (fftOrder)
    {
        setTooltip ("The song's sound, lows on the left, highs on the right.\nThe light on the right shows clipping: click it to clear.");
        bars.fill (0.0f); caps.fill (0.0f); capHold.fill (0.0);
        window.resize (fftSize);
        for (int i = 0; i < fftSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (fftSize - 1));
        startTimerHz (40);
    }

    void update() { timerCallback(); }   // one tick by hand (tests)

    void mouseDown (const juce::MouseEvent&) override { clipped = false; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float rad = juce::jmin (theme::radius(), 9.0f);
        g.setColour (theme::bg);
        g.fillRoundedRectangle (r, rad);
        g.setColour (theme::text.withAlpha (0.14f));
        g.drawRoundedRectangle (r, rad, 1.0f);

        auto face = r.reduced (6.0f, 4.0f);
        auto clipArea = face.removeFromRight (8.0f);
        face.removeFromRight (4.0f);

        const float colW = face.getWidth() / numBands;
        const float ledH = face.getHeight() / numLeds;
        const float gapX = juce::jmax (1.0f, colW * 0.22f), gapY = juce::jmax (1.0f, ledH * 0.3f);
        for (int b = 0; b < numBands; ++b)
        {
            const int lit = (int) std::round (bars[(size_t) b] * numLeds);
            const int cap = juce::jlimit (0, numLeds - 1, (int) std::ceil (caps[(size_t) b] * numLeds) - 1);
            for (int k = 0; k < numLeds; ++k)
            {
                auto led = juce::Rectangle<float> (face.getX() + b * colW + gapX * 0.5f, face.getBottom() - (k + 1) * ledH + gapY * 0.5f,
                                                   colW - gapX, ledH - gapY);
                const auto c = ledColour (k);
                const bool on = k < lit || (k == cap && caps[(size_t) b] > 0.05f);
                g.setColour (on ? c : c.withAlpha (0.13f));
                g.fillRoundedRectangle (led, 1.0f);
                if (on && k >= lit) { g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (led.expanded (0.8f), 1.5f); }   // the hanging peak glows a little
            }
        }

        // clip light
        auto led = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ clipArea.getCentreX(), clipArea.getY() + 4.0f });
        g.setColour (clipped ? juce::Colour (0xffff3030) : theme::text.withAlpha (0.12f));
        g.fillEllipse (led);
        if (clipped) { g.setColour (juce::Colour (0x66ff3030)); g.fillEllipse (led.expanded (3.0f)); }
        g.setColour (theme::text.withAlpha (0.35f));
        g.setFont (theme::font (7.5f, true));
        g.drawText ("CLIP", juce::Rectangle<float> (clipArea.getCentreX() - 12, led.getBottom() + 2, 24, 9).toNearestInt(), juce::Justification::centred);
    }

private:
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder;
    Project& project;
    juce::dsp::FFT fft;
    std::vector<float> window;
    std::array<float, fftSize * 2> work {};
    std::array<float, numBands> bars {}, caps {};
    std::array<double, numBands> capHold {};
    double lastMs = 0;
    bool clipped = false, idle = false;

    static juce::Colour ledColour (int k)
    {
        if (k >= numLeds - 2) return juce::Colour (0xffff4040);   // red
        if (k >= numLeds - 4) return juce::Colour (0xffffc83a);   // yellow
        return juce::Colour (0xff3fe07a);                         // green
    }

    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = lastMs > 0 ? (float) juce::jlimit (0.0, 0.2, (now - lastMs) * 0.001) : 0.025f;
        lastMs = now;
        if (juce::jmax (project.masterMeterL.load(), project.masterMeterR.load()) >= 0.999f && ! clipped) { clipped = true; repaint(); }

        // the newest fftSize samples of the master, windowed
        const int end = project.scopePos.load();
        for (int i = 0; i < fftSize; ++i)
            work[(size_t) i] = project.scope[(size_t) ((end - fftSize + i) & (Project::scopeSize - 1))] * window[(size_t) i];
        std::fill (work.begin() + fftSize, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);

        // bands spaced evenly by octave, 40 Hz to 16 kHz
        const double sr = juce::jmax (8000.0, project.scopeRate.load());
        const double lo = 40.0, hi = juce::jmin (16000.0, sr * 0.45);
        const double norm = (double) fftSize * fftSize * 0.375 / 4.0;   // a full-scale sine reads 0 dB
        bool anyLit = false;
        for (int b = 0; b < numBands; ++b)
        {
            const double f0 = lo * std::pow (hi / lo, (double) b / numBands), f1 = lo * std::pow (hi / lo, (double) (b + 1) / numBands);
            int k0 = (int) std::floor (f0 * fftSize / sr), k1 = (int) std::ceil (f1 * fftSize / sr);
            k0 = juce::jlimit (1, fftSize / 2 - 1, k0); k1 = juce::jlimit (k0 + 1, fftSize / 2, k1);
            double sum = 0;
            for (int k = k0; k < k1; ++k) sum += (double) work[(size_t) k] * work[(size_t) k];
            const double fc = std::sqrt (f0 * f1);
            // a gentle tilt so a normal mix looks level across the bands
            const float db = (float) (10.0 * std::log10 (sum / norm + 1.0e-12) + 1.5 * std::log2 (fc / 1000.0));
            const float target = juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f);   // -54 dB .. 0 dB over the ten LEDs
            // fast up, slower down (about 30 dB a second), the peak LED hangs 0.7 s then drops
            auto& v = bars[(size_t) b];
            v = target > v ? v + (target - v) * 0.7f : juce::jmax (target, v - dt * 0.55f);
            auto& c = caps[(size_t) b];
            if (v >= c) { c = v; capHold[(size_t) b] = now + 700.0; }
            else if (now > capHold[(size_t) b]) c = juce::jmax (v, c - dt * 0.6f);
            anyLit = anyLit || c > 0.01f;
        }
        if (anyLit || ! idle) repaint();
        idle = ! anyLit;
    }
};

}
