#include "BleedRemover.h"
#include <array>

namespace rs::bleed
{

namespace
{
    bool readAll (const juce::File& f, juce::AudioBuffer<float>& out, double& sr)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        if (r == nullptr || r->lengthInSamples <= 0 || r->lengthInSamples > (juce::int64) 48000 * 60 * 30) return false;
        out.setSize ((int) juce::jmax (1u, r->numChannels), (int) r->lengthInSamples);
        r->read (&out, 0, (int) r->lengthInSamples, 0, true, true);
        sr = r->sampleRate;
        return true;
    }

    int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

    // Where `b` (the playback) shows up in `a` (the take), in samples: GCC-PHAT on a quarter-rate copy, then refined.
    int findDelay (const std::vector<float>& a, const std::vector<float>& b, double sr, float& peakQuality)
    {
        const int dec = 4;
        const int n = (int) juce::jmin (a.size(), b.size(), (size_t) (sr * 60)) / dec;
        peakQuality = 0;
        if (n < 2048) return 0;
        const int order = (int) std::log2 (nextPow2 (n * 2));
        const int N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> A ((size_t) N * 2, 0.0f), B ((size_t) N * 2, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            float sa = 0, sb = 0;
            for (int k = 0; k < dec; ++k) { sa += a[(size_t) (i * dec + k)]; sb += b[(size_t) (i * dec + k)]; }
            A[(size_t) i] = sa; B[(size_t) i] = sb;
        }
        fft.performRealOnlyForwardTransform (A.data());
        fft.performRealOnlyForwardTransform (B.data());
        for (int k = 0; k <= N / 2; ++k)
        {
            const std::complex<float> xa (A[(size_t) 2 * k], A[(size_t) 2 * k + 1]), xb (B[(size_t) 2 * k], B[(size_t) 2 * k + 1]);
            auto c = xa * std::conj (xb);
            const float m = std::abs (c);
            c = m > 1.0e-20f ? c / m : std::complex<float>();
            A[(size_t) 2 * k] = c.real(); A[(size_t) 2 * k + 1] = c.imag();
        }
        fft.performRealOnlyInverseTransform (A.data());
        const int maxLag = juce::jmin (N / 2 - 1, (int) (sr / dec * 1.0));   // up to a second late
        int best = 0; float bestV = -1.0e9f; double mean = 0;
        for (int l = 0; l <= maxLag; ++l) { mean += std::abs (A[(size_t) l]); if (A[(size_t) l] > bestV) { bestV = A[(size_t) l]; best = l; } }
        mean /= (maxLag + 1);
        peakQuality = (float) (bestV / juce::jmax (1.0e-12, mean));
        // refine at full rate, +-dec samples, by direct correlation on up to 10 s
        const int m = (int) juce::jmin (a.size(), (size_t) (sr * 10));
        int bestFull = best * dec; double bestC = -1.0e300;
        for (int d = juce::jmax (0, best * dec - dec - 2); d <= best * dec + dec + 2; ++d)
        {
            double c = 0;
            for (int i = d; i < m && i - d < (int) b.size(); ++i) c += (double) a[(size_t) i] * b[(size_t) (i - d)];
            if (c > bestC) { bestC = c; bestFull = d; }
        }
        return bestFull;
    }
}

Result removePlayback (const juce::File& takeFile, const juce::File& playbackFile)
{
    Result res;
    juce::AudioBuffer<float> take, play;
    double sr = 48000, srP = 48000;
    if (! readAll (takeFile, take, sr) || ! readAll (playbackFile, play, srP) || std::abs (sr - srP) > 1.0) return res;
    const int len = take.getNumSamples();
    if (len < (int) (sr * 0.5)) return res;

    // the playback as one signal, and the take as one signal for measuring
    std::vector<float> y ((size_t) len, 0.0f), xm ((size_t) len, 0.0f);
    for (int i = 0; i < juce::jmin (len, play.getNumSamples()); ++i)
        y[(size_t) i] = 0.5f * (play.getSample (0, i) + play.getSample (juce::jmin (1, play.getNumChannels() - 1), i));
    for (int i = 0; i < len; ++i)
        xm[(size_t) i] = 0.5f * (take.getSample (0, i) + take.getSample (juce::jmin (1, take.getNumChannels() - 1), i));
    double ey = 0; for (float v : y) ey += (double) v * v;
    if (ey / len < 1.0e-8) return res;   // nothing was playing

    float quality = 0;
    const int delay = findDelay (xm, y, sr, quality);
    res.delayMs = delay * 1000.0 / sr;
    if (quality < 6.0f) return res;      // no clear echo of the playback in the take

    // the playback lined up with the take, left and right kept apart: a loopback brings each side back on
    // its own, and a mono reference can't predict a stereo song
    const int refs = play.getNumChannels() > 1 ? 2 : 1;
    std::vector<std::vector<float>> ya ((size_t) refs, std::vector<float> ((size_t) len, 0.0f));
    for (int r = 0; r < refs; ++r)
        for (int i = delay; i < len && i - delay < play.getNumSamples(); ++i) ya[(size_t) r][(size_t) i] = play.getSample (r, i - delay);

    // ---- measure the path from playback to take, per frequency ----
    const int order = 12, N = 1 << order, hop = N / 4, bins = N / 2 + 1;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / N));
    const int chans = take.getNumChannels();
    using cd = std::complex<double>;
    // R[k] = E[Y_i conj Y_j] (refs x refs), P[c][k] = E[X_c conj Y_j]
    std::vector<std::array<cd, 4>> R ((size_t) bins, std::array<cd, 4> {});
    std::vector<std::vector<std::array<cd, 2>>> P ((size_t) chans, std::vector<std::array<cd, 2>> ((size_t) bins, std::array<cd, 2> {}));
    std::vector<std::vector<double>> Sxx ((size_t) chans, std::vector<double> ((size_t) bins, 0.0));
    std::vector<float> fx ((size_t) N * 2);
    std::vector<std::vector<float>> fy ((size_t) refs, std::vector<float> ((size_t) N * 2));
    auto frameOf = [&] (const float* src, int at, std::vector<float>& dst)
    {
        std::fill (dst.begin(), dst.end(), 0.0f);
        for (int i = 0; i < N; ++i) if (at + i >= 0 && at + i < len) dst[(size_t) i] = src[at + i] * win[(size_t) i];
    };
    auto bin = [] (const std::vector<float>& f, int k) { return cd (f[(size_t) 2 * k], f[(size_t) 2 * k + 1]); };
    for (int at = -N; at < len; at += hop)
    {
        for (int r = 0; r < refs; ++r) { frameOf (ya[(size_t) r].data(), at, fy[(size_t) r]); fft.performRealOnlyForwardTransform (fy[(size_t) r].data()); }
        for (int k = 0; k < bins; ++k)
            for (int i = 0; i < refs; ++i) for (int j = 0; j < refs; ++j)
                R[(size_t) k][(size_t) (i * 2 + j)] += bin (fy[(size_t) i], k) * std::conj (bin (fy[(size_t) j], k));
        for (int c = 0; c < chans; ++c)
        {
            frameOf (take.getReadPointer (c), at, fx);
            fft.performRealOnlyForwardTransform (fx.data());
            for (int k = 0; k < bins; ++k)
            {
                const cd X = bin (fx, k);
                for (int j = 0; j < refs; ++j) P[(size_t) c][(size_t) k][(size_t) j] += X * std::conj (bin (fy[(size_t) j], k));
                Sxx[(size_t) c][(size_t) k] += std::norm (X);
            }
        }
    }
    double maxR = 0; for (auto& r : R) maxR = juce::jmax (maxR, r[0].real() + r[3].real());
    // H[c][j][k]: how much of playback side j arrives in take channel c, at bin k. Solves P = H R.
    std::vector<std::vector<std::vector<cd>>> H ((size_t) chans, std::vector<std::vector<cd>> (2, std::vector<cd> ((size_t) bins)));
    std::vector<bool> active ((size_t) bins, false);
    for (int k = 0; k < bins; ++k)
    {
        auto r = R[(size_t) k];
        const double tr = r[0].real() + (refs > 1 ? r[3].real() : 0.0);
        if (tr < maxR * 1.0e-7) continue;   // the playback had nothing at this frequency
        active[(size_t) k] = true;
        const double load = tr * 1.0e-3;    // keeps a mono song (left = right) solvable
        for (int c = 0; c < chans; ++c)
        {
            const auto& p = P[(size_t) c][(size_t) k];
            if (refs == 1) { H[(size_t) c][0][(size_t) k] = p[0] / (r[0].real() + load); continue; }
            const cd a = r[0] + load, b = r[1], cc = r[2], d = r[3] + load;   // [[a b][c d]], row i col j
            const cd det = a * d - b * cc;
            // h R = p  ->  h = p R^-1
            H[(size_t) c][0][(size_t) k] = (p[0] * d - p[1] * cc) / det;
            H[(size_t) c][1][(size_t) k] = (p[1] * a - p[0] * b) / det;
        }
    }
    // a real path is short (a loopback is a single tap; a room or a headphone leak dies away in tens of
    // milliseconds): keep the first ~75 ms of the measured response and drop the rest, which is only the
    // voice and other sounds getting in the way of the measurement
    {
        const int keep = (int) (sr * 0.075), pre = 256;
        std::vector<float> buf ((size_t) N * 2);
        for (int c = 0; c < chans; ++c)
            for (int j = 0; j < refs; ++j)
            {
                auto& h = H[(size_t) c][(size_t) j];
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int k = 0; k < bins; ++k) { buf[(size_t) 2 * k] = (float) h[(size_t) k].real(); buf[(size_t) 2 * k + 1] = (float) h[(size_t) k].imag(); }
                fft.performRealOnlyInverseTransform (buf.data());
                for (int i = 0; i < N; ++i)
                {
                    float w = (i < keep || i >= N - pre) ? 1.0f : 0.0f;
                    if (i < keep && i > keep - 256) w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (i - (keep - 256)) / 256.0f);
                    buf[(size_t) i] *= w;
                }
                std::fill (buf.begin() + N, buf.end(), 0.0f);
                fft.performRealOnlyForwardTransform (buf.data());
                for (int k = 0; k < bins; ++k) h[(size_t) k] = active[(size_t) k] ? cd (buf[(size_t) 2 * k], buf[(size_t) 2 * k + 1]) : cd();
            }
    }
    // how much of the take is playback, and how cleanly it's predicted
    double bleedE = 0, takeE = 0;
    for (int c = 0; c < chans; ++c)
        for (int k = 0; k < bins; ++k)
        {
            takeE += Sxx[(size_t) c][(size_t) k];
            if (! active[(size_t) k]) continue;
            // |h R h*|: energy of the predicted playback
            const auto& r = R[(size_t) k];
            const cd h0 = H[(size_t) c][0][(size_t) k], h1 = refs > 1 ? H[(size_t) c][1][(size_t) k] : cd();
            bleedE += (h0 * r[0] * std::conj (h0) + h0 * r[1] * std::conj (h1) + h1 * r[2] * std::conj (h0) + h1 * r[3] * std::conj (h1)).real();
        }
    const double ratio = bleedE / juce::jmax (1.0e-30, takeE);
    res.bleedDb = (float) (10.0 * std::log10 (juce::jmax (1.0e-10, ratio)));
    res.looksDigital = quality > 60.0f;    // one sharp echo, not a smeared room
    if (ratio < 0.003) return res;         // too little playback in the take to be worth touching

    // ---- take the predicted playback out of every frame ----
    juce::AudioBuffer<float> clean (chans, len);
    clean.clear();
    for (int at = -N; at < len; at += hop)
    {
        for (int r = 0; r < refs; ++r) { frameOf (ya[(size_t) r].data(), at, fy[(size_t) r]); fft.performRealOnlyForwardTransform (fy[(size_t) r].data()); }
        for (int c = 0; c < chans; ++c)
        {
            frameOf (take.getReadPointer (c), at, fx);
            fft.performRealOnlyForwardTransform (fx.data());
            for (int k = 0; k < bins; ++k)
            {
                cd v = bin (fx, k);
                for (int j = 0; j < refs; ++j) v -= H[(size_t) c][(size_t) j][(size_t) k] * bin (fy[(size_t) j], k);
                fx[(size_t) 2 * k] = (float) v.real(); fx[(size_t) 2 * k + 1] = (float) v.imag();
            }
            fft.performRealOnlyInverseTransform (fx.data());
            auto* dst = clean.getWritePointer (c);
            for (int i = 0; i < N; ++i)
                if (at + i >= 0 && at + i < len) dst[at + i] += fx[(size_t) i] * win[(size_t) i];
        }
    }
    // the windows overlap 4x with sqrt-Hann in and out: they add up to 2, so halve
    clean.applyGain (0.5f);

    // how much of the playback is left: what the cleaned take still shares with the mono playback
    {
        double sxy = 0, syy2 = 0, sxx = 0;
        for (int i = 0; i < len; i += 2)
        {
            const double v = 0.5 * (clean.getSample (0, i) + clean.getSample (juce::jmin (1, chans - 1), i));
            const double yy = 0.5 * (ya[0][(size_t) i] + ya[(size_t) (refs - 1)][(size_t) i]);
            sxy += v * yy; syy2 += yy * yy; sxx += (double) xm[(size_t) i] * xm[(size_t) i];
        }
        const double g = sxy / juce::jmax (1.0e-30, syy2);
        res.afterDb = (float) (10.0 * std::log10 (juce::jmax (1.0e-10, g * g * syy2 / juce::jmax (1.0e-30, sxx))));
    }

    // keep the original beside it, then write the clean take in its place
    res.original = takeFile.getSiblingFile (takeFile.getFileNameWithoutExtension() + " (with playback).wav");
    res.original.deleteFile();
    if (! takeFile.copyFileTo (res.original)) return res;
    const auto tmp = takeFile.getSiblingFile (takeFile.getFileNameWithoutExtension() + ".cleaning.wav");
    {
        tmp.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (tmp.createOutputStream());
        if (os == nullptr) return res;
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (chans).withBitsPerSample (24));
        if (w == nullptr) return res;
        w->writeFromAudioSampleBuffer (clean, 0, len);
    }
    if (! tmp.moveFileTo (takeFile)) { tmp.deleteFile(); return res; }
    res.removed = true;
    return res;
}

}
