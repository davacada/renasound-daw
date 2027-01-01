#include "../Source/BleedRemover.h"
#include "../Source/Sugar/SugarProvider.h"
#include "../Source/Sugar/SugarSandbox.h"
#include "../Source/Sugar/SugarEvaluate.h"
#include <thread>
#include "../Source/UI/VuMeter.h"
#include "FxMatch.h"
#include "../Source/Effects.h"
#include "../Source/Devices.h"
// Headless check: loads a project, renders it, verifies the audio and editing ops.
#include "../Source/AudioEngine.h"
#include "../Source/Pitch.h"
#include "../Source/MixcraftImport.h"
#include "../Source/MidiImport.h"
#include "../Source/AudioFit.h"
#include "../Source/Score.h"
#include "../Source/SoundMatch.h"
#include "../Source/AbletonImport.h"
#include "../Source/Drums.h"
#include "../Source/SoundReplace.h"
#include "../Source/ClipOps.h"
#include "../Source/SynthFx.h"
#include "../Source/Export.h"
#include "../Source/MultiSampler.h"
#include "../Source/SoundInstrument.h"
#include "../Source/RecordedInstruments.h"
#include "../Source/FactoryPresets.h"
#include "../Source/DrumPatterns.h"
#include "../Source/Drums.h"

int lcsTests (int argc, char** argv);   // LcsTest.cpp
int featureTests (int argc, char** argv);   // FeatureTest.cpp
int sugarTests (int argc, char** argv);     // SugarTest.cpp

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 2 && juce::String (argv[1]).startsWith ("--lcs")) return lcsTests (argc, argv);
    if (argc >= 2 && juce::String (argv[1]).startsWith ("--feat")) return featureTests (argc, argv);
    if (argc >= 2 && juce::String (argv[1]).startsWith ("--sugar3")) return sugarTests (argc, argv);
    // RenderTest --drums out.wav : a groove on every kit, one after the other
    if (argc >= 3 && juce::String (argv[1]) == "--drums")
    {
        rs::AudioCache cache;
        rs::Project project (cache);
        rs::AudioEngine engine (project);
        project.bpm = 96;
        // RenderTest --drums out.wav [kit.rskit ...]: kit files given replace the built-in kits
        juce::Array<juce::File> kitFiles;
        for (int i = 3; i < argc; ++i) kitFiles.add (juce::File (argv[i]));
        const int numKits = kitFiles.isEmpty() ? rs::DrumMachine::getKitNames().size() : kitFiles.size();
        for (int k = 0; k < numKits; ++k)
        {
            auto t = project.addTrack (rs::Track::Type::Instrument);
            juce::String e;
            auto slot = engine.createFx ("builtin:drums", nullptr, e);
            auto* dm = dynamic_cast<rs::DrumMachine*> (slot->processor.get());
            if (k < kitFiles.size()) { std::cout << "kit file " << kitFiles[k].getFileName() << " loaded " << dm->loadKitFile (kitFiles[k]) << " -> " << dm->getKitLabel() << "\n"; }
            else dm->loadKit (k);
            project.setInstrument (t->id, slot);
            auto c = project.addMidiClip (t->id, k * 8.0, 8.0);
            for (int bar = 0; bar < 2; ++bar)
            {
                const double b = bar * 4.0;
                auto add = [&] (int note, double at, float vel) { c->notes.push_back ({ note, b + at, 0.2, vel }); };
                add (36, 0, 1.0f); add (36, 1.75, 0.8f); add (36, 2.5, 0.9f);
                add (38, 1, 1.0f); add (38, 3, 1.0f); add (39, 3, 0.7f);
                for (int h = 0; h < 8; ++h) add (h == 7 ? 46 : 42, h * 0.5, h % 2 ? 0.6f : 0.9f);
                if (bar == 1) { add (48, 3.0, 0.9f); add (45, 3.25, 0.9f); add (41, 3.5, 0.9f); add (49, 0, 0.9f); }
                else { add (56, 2.0, 0.6f); add (37, 2.75, 0.7f); add (70, 1.5, 0.5f); }
            }
        }
        juce::String err;
        engine.renderToFile (juce::File (argv[2]), err);
        std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (juce::File (argv[2])));
        juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
        rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
        std::cout << "drums: " << rd->lengthInSamples / rd->sampleRate << " s, peak " << b.getMagnitude (0, b.getNumSamples())
                  << ", rms " << b.getRMSLevel (0, 0, b.getNumSamples()) << "\n";
        return 0;
    }

    // RenderTest --mixcraft project.mx9 out.wav : import a Mixcraft project and render it



    if (argc >= 2 && juce::String (argv[1]) == "--drumshape")
    {
        const double sr = 48000.0;
        auto db = [] (float v) { return juce::Decibels::gainToDecibels (v, -150.0f); };
        auto hit = [sr] (rs::DrumMachine& d, std::function<void (rs::DrumMachine&)> set)
        {
            if (set) set (d);
            d.setPlayConfigDetails (0, 2, sr, 512);
            d.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> out (2, (int) sr);
            out.clear();
            for (int pos = 0; pos < out.getNumSamples(); pos += 512)
            {
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, juce::jmin (512, out.getNumSamples() - pos));
                juce::MidiBuffer m;
                if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 120), 0);
                d.processBlock (view, m);
            }
            return out;
        };
        auto set = [] (rs::DrumMachine& d, const juce::String& id, float v) { auto* p = d.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto report = [&] (const char* name, juce::AudioBuffer<float>& b)
        {
            // length to -40 dB, brightness (zero crossings in the first 30 ms), early vs body level
            const float pk = b.getMagnitude (0, 0, b.getNumSamples());
            int last = 0; for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > pk * 0.01f) last = i;
            int zc = 0; for (int i = 1; i < (int) (0.03 * sr); ++i) if ((b.getSample (0, i - 1) < 0) != (b.getSample (0, i) < 0)) ++zc;
            std::cout << "  " << juce::String (name).paddedRight (' ', 26) << " peak " << juce::String (db (pk), 1) << " dB, length " << juce::String (last / sr * 1000.0, 0)
                      << " ms, first 5 ms " << juce::String (db (b.getMagnitude (0, 0, 240)), 1) << " dB, 30-80 ms " << juce::String (db (b.getMagnitude (0, 1440, 2400)), 1)
                      << " dB, zero crossings/30ms " << zc << "\n";
        };
        std::cout << "808 kick:\n";
        { rs::DrumMachine d; auto b = hit (d, {}); report ("neutral", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "dec0", 25); }); report ("decay 25%", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "tone0", -70); }); report ("tone -70 (darker)", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "tone0", 70); }); report ("tone +70 (brighter)", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "att0", -80); }); report ("attack -80 (soft)", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "att0", 80); }); report ("attack +80 (sharp)", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "drive0", 80); }); report ("drive 80", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "c10", 95); juce::MemoryBlock mb; x.getStateInformation (mb); x.setStateInformation (mb.getData(), (int) mb.getSize()); }); report ("sweep 95 (resynth)", b); }
        { rs::DrumMachine d; auto b = hit (d, [&] (rs::DrumMachine& x) { set (x, "c20", 100); juce::MemoryBlock mb; x.getStateInformation (mb); x.setStateInformation (mb.getData(), (int) mb.getSize()); }); report ("click 100 (resynth)", b); }
        return 0;
    }
    if (argc >= 3 && juce::String (argv[1]) == "--pedals")
    {
        // every guitar pedal over a plucked test signal: no NaNs, sane levels; WAVs to listen to
        juce::ScopedJuceInitialiser_GUI gui;
        const juce::File outDir (argv[2]);
        outDir.createDirectory();
        const double sr = 44100; const int len = (int) (sr * 6), bs = 256;
        juce::AudioBuffer<float> src (2, len);
        src.clear();
        juce::Random rnd (3);
        const double notes[] { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6, 196.0, 110.0 };
        for (int k = 0; k < 8; ++k)
        {
            const int start = (int) (k * 0.7 * sr);
            double ph = 0;
            for (int i = 0; i < (int) (0.65 * sr) && start + i < len; ++i)
            {
                ph += notes[k] / sr; ph -= std::floor (ph);
                const float env = std::exp (-(float) i / (float) (sr * 0.35));
                const float v = 0.5f * env * (float) (2 * ph - 1) * 0.6f + 0.2f * env * (float) std::sin (ph * 6.283) ;
                src.setSample (0, start + i, v); src.setSample (1, start + i, v);
            }
        }
        bool ok = true;
        for (auto id : { "tremolo", "vibe", "octaver", "pitchpedal", "spring", "sustainer", "acoustic", "bassdriver", "analogdelay", "swell", "guitareq" })
        {
            auto fx = rs::createBuiltinFx (id);
            if (fx == nullptr) { std::cout << id << ": MISSING\n"; ok = false; continue; }
            fx->setPlayConfigDetails (2, 2, sr, bs);
            fx->prepareToPlay (sr, bs);
            juce::AudioBuffer<float> out (src);
            juce::MidiBuffer mb;
            for (int pos = 0; pos < len; pos += bs)
            {
                juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, pos, juce::jmin (bs, len - pos));
                fx->processBlock (blk, mb);
            }
            bool nan = false;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) if (! std::isfinite (out.getSample (c, i))) nan = true;
            const float inR = src.getRMSLevel (0, 0, len), outR = out.getRMSLevel (0, 0, len), outP = out.getMagnitude (0, len);
            std::cout << id << ": rms " << juce::Decibels::gainToDecibels (outR) - juce::Decibels::gainToDecibels (inR) << " dB vs in, peak " << outP << (nan ? "  NaN!" : "") << "\n";
            if (nan || outP > 4.0f || outR < 1e-4f) ok = false;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (outDir.getChildFile (juce::String (id) + ".wav")), sr, 2, 16, {}, 0));
            if (w) w->writeFromAudioSampleBuffer (out, 0, len);
        }
        return ok ? 0 : 1;
    }
    if (argc >= 3 && juce::String (argv[1]) == "--synth")
    {
        // every RENASYNTH sound: a C major chord for 1 s, then released
        const double sr = 48000.0;
        const juce::File outDir (argv[2]);
        outDir.createDirectory();
        juce::AudioBuffer<float> all (2, (int) (sr * 1.8) * (int) rs::getSynthPatches().size());
        all.clear();
        for (int i = 0; i < (int) rs::getSynthPatches().size(); ++i)
        {
            auto fx = rs::createBuiltinFx ("synth");
            rs::loadSynthPatch (fx.get(), i);
            fx->setPlayConfigDetails (2, 2, sr, 512);
            fx->prepareToPlay (sr, 512);
            const int len = (int) (sr * 1.8);
            juce::AudioBuffer<float> b (2, len);
            for (int pos = 0; pos < len; pos += 512)
            {
                const int n = juce::jmin (512, len - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                juce::MidiBuffer m;
                if (pos == 0) for (int note : { 48, 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                if (pos <= (int) sr && pos + n > (int) sr) for (int note : { 48, 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOff (1, note), (int) sr - pos);
                fx->processBlock (view, m);
            }
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) finite = finite && std::isfinite (b.getSample (c, k));
            const float peak = b.getMagnitude (0, len), rmsHeld = b.getRMSLevel (0, (int) (sr * 0.2), (int) (sr * 0.6));
            const float tail = b.getMagnitude (0, len - (int) (sr * 0.05), (int) (sr * 0.05));
            std::cout << juce::String (rs::getSynthPatchName (fx.get())).paddedRight (' ', 14) << " peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1)
                      << " dB, held " << juce::String (juce::Decibels::gainToDecibels (rmsHeld), 1) << " dB rms, end " << juce::String (juce::Decibels::gainToDecibels (tail, -120.0f), 1)
                      << " dB" << (finite ? "" : "  NOT FINITE") << "\n";
            for (int c = 0; c < 2; ++c) all.copyFrom (c, i * len, b, c, 0, len);

            if (i == 1 || i == 8 || i == 12 || i == 13)   // a picture of the editor with the sound playing
            {
                std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
                juce::MidiBuffer m;
                for (int note : { 48, 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                juce::AudioBuffer<float> blk (2, 512);
                fx->processBlock (blk, m);
                for (int f = 0; f < 30; ++f) { juce::MidiBuffer none; for (int r = 0; r < 4; ++r) fx->processBlock (blk, none); ed->createComponentSnapshot (ed->getLocalBounds()); juce::Thread::sleep (25); }
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                juce::FileOutputStream os (outDir.getChildFile ("synth" + juce::String (i) + ".png"));
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
        juce::String err;
        rs::exporter::write (all, sr, {}, {}, outDir.getChildFile ("synth-sounds.wav"), err);
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--export")
    {
        // a 2 s, 440 Hz tone written in every format with the song's details and a cover
        const double sr = 48000.0;
        const juce::File dir (argv[2]);
        dir.createDirectory();
        juce::AudioBuffer<float> tone (2, (int) sr * 2);
        for (int i = 0; i < tone.getNumSamples(); ++i) { const float v = 0.5f * (float) std::sin (i * 2.0 * juce::MathConstants<double>::pi * 440.0 / sr); tone.setSample (0, i, v); tone.setSample (1, i, v); }
        juce::Image cover (juce::Image::RGB, 600, 600, true);
        { juce::Graphics g (cover); g.fillAll (juce::Colour (0xffd8a96e)); g.setColour (juce::Colours::black); g.fillEllipse (150, 150, 300, 300); }
        auto coverFile = dir.getChildFile ("cover.png");
        { coverFile.deleteFile(); juce::FileOutputStream os (coverFile); juce::PNGImageFormat().writeImageToStream (cover, os); }
        rs::exporter::SongInfo info { "Golden Hour", "Rena", "Sandstone", "D. Vaca, A. Writer", "D. Vaca", coverFile };
        struct Case { rs::exporter::Format f; int bits; int kbps; double rate; const char* name; };
        for (auto c : { Case { rs::exporter::Format::Wav, 24, 0, 0, "wav24" }, Case { rs::exporter::Format::Wav, 32, 0, 44100, "wav32-441" },
                        Case { rs::exporter::Format::Aiff, 16, 0, 0, "aiff16" }, Case { rs::exporter::Format::Flac, 24, 0, 96000, "flac24-96" },
                        Case { rs::exporter::Format::Ogg, 16, 192, 0, "ogg192" } })
        {
            rs::exporter::Settings st; st.format = c.f; st.bitDepth = c.bits; st.oggKbps = c.kbps; st.sampleRate = c.rate;
            auto f = dir.getChildFile (juce::String (c.name) + rs::exporter::extension (c.f));
            juce::String err;
            const bool ok = rs::exporter::write (tone, sr, st, info, f, err);
            std::cout << c.name << ": " << (ok ? "ok" : err) << " (" << rs::exporter::describe (st) << ") " << f.getSize() << " bytes\n";
        }
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--chanauto")
    {
        // the track's automated filters and pitch, rendered: noise through a closing low-pass, a tone shifted up an octave
        rs::AudioCache cache;
        rs::Project project (cache);
        rs::AudioEngine engine (project);
        project.bpm = 120;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-chanauto");
        dir.createDirectory();
        const double sr = 44100; const int n = (int) (sr * 4);
        auto write = [&] (const juce::String& name, std::function<float (int)> fn)
        {
            auto f = dir.getChildFile (name); f.deleteFile();
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i) { const float v = fn (i); b.setSample (0, i, v); b.setSample (1, i, v); }
            juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (b, 0, n);
            return f;
        };
        juce::Random rnd (3);
        auto noise = write ("noise.wav", [&] (int) { return 0.2f * (rnd.nextFloat() * 2 - 1); });
        auto tone = write ("tone.wav", [&] (int i) { return 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / sr); });
        auto t1 = project.addTrack (rs::Track::Type::Audio);
        project.addAudioClip (t1->id, noise, 0);
        rs::AutomationLane lp = rs::AutomationLane::fromId ("lpcut");
        lp.points = { { 0.0, 1.0f }, { 4.0, 1.0f }, { 4.01, 0.2f }, { 8.0, 0.2f } };   // open for 2 s, then ~80 Hz
        t1->automation.push_back (lp);
        auto t2 = project.addTrack (rs::Track::Type::Audio);
        project.addAudioClip (t2->id, tone, 0);
        rs::AutomationLane pl = rs::AutomationLane::fromId ("pitch");
        pl.points = { { 0.0, 0.5f }, { 4.0, 0.5f }, { 4.01, 1.0f }, { 8.0, 1.0f } };     // +12 after 2 s
        t2->automation.push_back (pl);
        auto out = dir.getChildFile ("out.wav");
        t2->mute = true;   // first the noise alone
        juce::String err;
        engine.renderToFile (out, err);
        auto readBack = [&] (juce::AudioBuffer<float>& b, double& rate)
        {
            std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (out));
            b.setSize (2, (int) rd->lengthInSamples); rate = rd->sampleRate;
            rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
        };
        juce::AudioBuffer<float> b; double rate = 44100;
        readBack (b, rate);
        const float early = juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (0.5 * rate), (int) rate));
        const float late = juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (2.5 * rate), (int) rate));
        std::cout << "low-pass: noise " << early << " dB open, " << late << " dB at ~80 Hz\n";
        t2->mute = false; t1->mute = true;
        engine.renderToFile (out, err);
        readBack (b, rate);
        auto freqAt = [&] (double t0)
        {
            int cross = 0; const int a = (int) (t0 * rate), z = a + (int) (0.5 * rate);
            for (int i = a + 1; i < z; ++i) if (b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0) ++cross;
            return cross / 0.5;
        };
        std::cout << "pitch: " << freqAt (0.5) << " Hz before, " << freqAt (3.0) << " Hz after (want 220 / 440)\n";
        const bool ok = late < early - 15 && std::abs (freqAt (0.5) - 220) < 6 && std::abs (freqAt (3.0) - 440) < 12;
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }
    if (argc >= 2 && juce::String (argv[1]) == "--clipedits")
    {
        // stretch, erase / remove a part, noise reduction, a new clip from a part
        rs::AudioCache cache;
        rs::Project project (cache);
        project.bpm = 120;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-clipedits");
        dir.createDirectory();
        auto f = dir.getChildFile ("tone_noise.wav");
        const double sr = 48000; const int n = (int) (sr * 4);
        juce::AudioBuffer<float> b (2, n);
        juce::Random rnd (7);
        for (int i = 0; i < n; ++i)
        {
            const float tone = (i > sr && i < sr * 3) ? 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sr) : 0.0f;
            const float hiss = 0.02f * (rnd.nextFloat() * 2 - 1);
            b.setSample (0, i, tone + hiss); b.setSample (1, i, tone + hiss);
        }
        f.deleteFile();
        { juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
          auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (b, 0, n); }
        auto t = project.addTrack (rs::Track::Type::Audio);
        auto rmsOf = [] (const rs::Clip& c, double a, double z)
        {
            auto& buf = c.audio->buffer; const double r = c.audio->sampleRate;
            return juce::Decibels::gainToDecibels (buf.getRMSLevel (0, (int) (a * r), (int) ((z - a) * r)));
        };
        bool ok = true;
        // noise reduction, learning from the first half second (hiss only)
        auto c1 = project.addAudioClip (t->id, f, 0);
        const float before = rmsOf (*c1, 0.2, 0.9), toneBefore = rmsOf (*c1, 1.5, 2.5);
        ok &= rs::clipops::reduceNoise (project, c1->id, 0.7f, 0.0, 0.9);
        const float after = rmsOf (*c1, 0.2, 0.9), toneAfter = rmsOf (*c1, 1.5, 2.5);
        std::cout << "noise: hiss " << before << " -> " << after << " dB, tone " << toneBefore << " -> " << toneAfter << " dB\n";
        ok &= after < before - 12 && std::abs (toneAfter - toneBefore) < 1.5f;
        // automatic noise profile
        auto c1b = project.addAudioClip (t->id, f, 20);
        ok &= rs::clipops::reduceNoise (project, c1b->id, 0.5f, 0, 0);
        std::cout << "noise (auto): hiss " << rmsOf (*c1b, 0.2, 0.9) << " dB, tone " << rmsOf (*c1b, 1.5, 2.5) << " dB\n";
        // stretch to 6 s
        auto c2 = project.addAudioClip (t->id, f, 40);
        ok &= rs::clipops::stretch (project, c2->id, 6.0);
        std::cout << "stretch: " << c2->lengthSeconds << " s (want 6), tone " << rmsOf (*c2, 2.0, 4.0) << " dB\n";
        ok &= std::abs (c2->lengthSeconds - 6.0) < 0.05;
        // silence 1.5..2.5, then remove 0..1
        auto c3 = project.addAudioClip (t->id, f, 60);
        ok &= rs::clipops::eraseRange (project, c3->id, 1.5, 2.5, false);
        std::cout << "silence: " << rmsOf (*c3, 1.6, 2.4) << " dB (want very low), length " << c3->lengthSeconds << "\n";
        ok &= rmsOf (*c3, 1.6, 2.4) < -80 && std::abs (c3->lengthSeconds - 4.0) < 0.01;
        ok &= rs::clipops::eraseRange (project, c3->id, 0.0, 1.0, true);
        std::cout << "remove: length " << c3->lengthSeconds << " (want 3)\n";
        ok &= std::abs (c3->lengthSeconds - 3.0) < 0.01;
        // a new clip from 1..2 s of c2
        const int tracksBefore = (int) project.tracks.size();
        const int id = rs::clipops::newClipFromRange (project, c2->id, 1.0, 2.0);
        auto nc = project.findClip (id);
        std::cout << "new clip: " << (nc ? nc->lengthSeconds : -1) << " s at beat " << (nc ? nc->startBeat : -1) << " (want 1 s at 42), tracks " << tracksBefore << " -> " << project.tracks.size() << "\n";
        ok &= nc != nullptr && std::abs (nc->lengthSeconds - 1.0) < 0.01 && std::abs (nc->startBeat - 42.0) < 0.01;
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }
    if (argc >= 2 && juce::String (argv[1]) == "--clipops")
    {
        rs::AudioCache cache;
        rs::Project project (cache);
        project.bpm = 120;   // 0.5 s per beat
        // a ramp file: sample i = i / n, so reversing is easy to check
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-clipops");
        dir.createDirectory();
        auto rampFile = dir.getChildFile ("ramp.wav");
        {
            juce::AudioBuffer<float> b (2, 48000);
            for (int i = 0; i < 48000; ++i) { b.setSample (0, i, i / 48000.0f); b.setSample (1, i, i / 48000.0f); }
            rampFile.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (rampFile.createOutputStream());
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            w->writeFromAudioSampleBuffer (b, 0, 48000);
        }
        auto at = project.addTrack (rs::Track::Type::Audio);
        auto a1 = project.addAudioClip (at->id, rampFile, 0);           // 1 s = 2 beats
        auto a2 = project.addAudioClip (at->id, rampFile, 4);           // beats 4..6
        a1->offsetSeconds = 0.25; a1->lengthSeconds = 0.5;              // middle half of the ramp
        rs::clipops::reverse (project, { a1->id });
        auto& rb = a1->audio->buffer;
        std::cout << "reverse audio: first " << rb.getSample (0, 0) << " (want ~0.75), last " << rb.getSample (0, rb.getNumSamples() - 1)
                  << " (want ~0.25), length " << a1->lengthSeconds << " s, name '" << a1->name << "'\n";

        auto it = project.addTrack (rs::Track::Type::Instrument);
        auto m1 = project.addMidiClip (it->id, 0, 4);
        m1->notes = { { 60, 0.0, 1.0, 0.8f }, { 64, 2.0, 0.5, 0.8f }, { 67, -1.0, 0.5, 0.8f } };   // the last one is trimmed away
        auto m2 = project.addMidiClip (it->id, 8, 4);
        m2->notes = { { 72, 1.0, 1.0, 0.8f } };
        rs::clipops::reverse (project, { m1->id });
        std::cout << "reverse midi:";
        for (auto& n : m1->notes) std::cout << " " << n.pitch << "@" << n.start << "+" << n.length;
        std::cout << "  (want 64@1.5+0.5 60@3+1)\n";

        const auto joined = rs::clipops::join (project, { m1->id, m2->id, a1->id, a2->id });
        std::cout << "join: " << joined.size() << " clips made; instrument track has " << it->clips.size() << " clip(s), audio track " << at->clips.size() << "\n";
        for (auto& c : it->clips)
        {
            std::cout << "  midi clip " << c->startBeat << "+" << c->lengthBeats << ":";
            for (auto& n : c->notes) std::cout << " " << n.pitch << "@" << n.start;
            std::cout << "  (want 0+12: 64@1.5 60@3 72@9)\n";
        }
        for (auto& c : at->clips)
        {
            auto& b = c->audio->buffer;
            const int sr = (int) c->audio->sampleRate;
            std::cout << "  audio clip " << c->startBeat << " len " << c->lengthSeconds << " s (want 3): at 0.1 s " << b.getSample (0, sr / 10)
                      << " (reversed ramp, want ~0.65), at 1.5 s " << b.getSample (0, sr * 3 / 2) << " (gap, want 0), at 2.5 s " << b.getSample (0, sr * 5 / 2) << " (want ~0.5)\n";
        }

        auto cb = rs::clipops::copy (project, { it->clips.front()->id });
        const auto pasted = rs::clipops::paste (project, cb, 16, it->id);
        std::cout << "paste: " << pasted.size() << " clip at " << project.findClip (pasted.front())->startBeat << " with "
                  << project.findClip (pasted.front())->notes.size() << " notes\n";
        dir.deleteRecursively();
        for (auto& c : at->clips) c->audio->file.deleteFile();
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--inputs")
    {
        // two armed audio tracks on different inputs record at once, each from its own input
        struct FakeDevice : juce::AudioIODevice
        {
            FakeDevice() : juce::AudioIODevice ("fake", "fake") {}
            juce::StringArray getOutputChannelNames() override { return { "Out 1", "Out 2" }; }
            juce::StringArray getInputChannelNames() override  { return { "In 1", "In 2", "In 3", "In 4" }; }
            juce::Array<double> getAvailableSampleRates() override { return { 48000.0 }; }
            juce::Array<int> getAvailableBufferSizes() override { return { 512 }; }
            int getDefaultBufferSize() override { return 512; }
            juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
            void close() override {}
            bool isOpen() override { return true; }
            void start (juce::AudioIODeviceCallback*) override {}
            void stop() override {}
            bool isPlaying() override { return true; }
            juce::String getLastError() override { return {}; }
            int getCurrentBufferSizeSamples() override { return 512; }
            double getCurrentSampleRate() override { return 48000.0; }
            int getCurrentBitDepth() override { return 24; }
            juce::BigInteger getActiveOutputChannels() const override { juce::BigInteger b; b.setRange (0, 2, true); return b; }
            juce::BigInteger getActiveInputChannels() const override  { juce::BigInteger b; b.setRange (0, 4, true); return b; }
            int getOutputLatencyInSamples() override { return 0; }
            int getInputLatencyInSamples() override { return 0; }
        } dev;

        rs::AudioCache cache;
        rs::Project project (cache);
        rs::AudioEngine engine (project);
        engine.deviceManager.removeAudioCallback (&engine);
        engine.deviceManager.closeAudioDevice();
        engine.audioDeviceAboutToStart (&dev);
        auto a = project.addTrack (rs::Track::Type::Audio);
        auto b = project.addTrack (rs::Track::Type::Audio);
        auto c = project.addTrack (rs::Track::Type::Audio);
        a->audioInput = 2; a->audioInputStereo = true;  a->armed = true;   // In 3+4
        b->audioInput = 1; b->audioInputStereo = false; b->armed = true;   // In 2
        c->audioInput = -1; c->armed = true;                                // no input: records nothing
        engine.startRecording();
        std::vector<float> chans[4];
        const float* in[4];
        for (int ch = 0; ch < 4; ++ch) { chans[ch].assign (512, 0.1f * (ch + 1)); in[ch] = chans[ch].data(); }
        juce::AudioBuffer<float> out (2, 512);
        for (int i = 0; i < 200; ++i)
            engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
        engine.stop();
        juce::Thread::sleep (300);
        // play just track 2's clip: only its sound (equal left and right) comes out
        if (! b->clips.empty())
        {
            engine.playClip (b->clips[0]->id);
            float l = 0, r = 0;
            for (int i = 0; i < 20; ++i)
            {
                engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
                l = out.getSample (0, 256); r = out.getSample (1, 256);
            }
            std::cout << "play clip: playing id " << engine.getPlayingClipId() << ", out L " << l << " R " << r << " (want equal: only track 2)\n";
            engine.stop();
        }

        // count-in: one bar of clicks before recording starts
        {
            project.countIn = 101;
            a->armed = true; b->armed = c->armed = false;
            const double before = engine.getPositionBeats();
            engine.startRecording();
            int blocks = 0; float clickPeak = 0;
            while (engine.isCountingIn() && blocks < 1000)
            {
                engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
                clickPeak = juce::jmax (clickPeak, out.getMagnitude (0, 0, 512));
                ++blocks;
            }
            std::cout << "count-in: " << blocks * 512 / 48000.0 << " s of clicks (want 2 s at 120 bpm), click level " << clickPeak
                      << ", recording now " << (engine.isRecording() ? "yes" : "no") << ", playhead moved " << engine.getPositionBeats() - before << " beats\n";
            for (int i = 0; i < 40; ++i) engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
            engine.stop();
            project.countIn = 0;
            std::cout << "after count-in take: track 1 has " << a->clips.size() << " clips\n";
            if (a->clips.size() > 1) { a->clips.back()->audio->file.deleteFile(); project.removeClip (a->clips.back()->id); }
        }

        // stems: rendering one track gives only that track
        {
            juce::AudioBuffer<float> all, one;
            juce::String err;
            engine.renderMix (all, 0, true, {}, err);
            engine.renderMix (one, b->id, false, {}, err);
            std::cout << "stem of track 2: L " << one.getSample (0, 4800) << " R " << one.getSample (1, 4800) << " (want equal), full mix L " << all.getSample (0, 4800)
                      << " R " << all.getSample (1, 4800) << " (want different), " << one.getNumSamples() / 48000.0 << " s\n";
        }

        // submix: tracks 1 and 2 grouped; the submix's mute / volume / solo act on both
        {
            juce::AudioBuffer<float> mix;
            juce::String err;
            auto peak = [&] { engine.renderMix (mix, 0, true, {}, err); return mix.getMagnitude (0, 0, juce::jmin (mix.getNumSamples(), 48000)); };
            const float before = peak();
            auto sub = project.addSubmix();
            project.setSubmix (a->id, sub->id);
            project.setSubmix (b->id, sub->id);
            const float grouped = peak();
            sub->mute = true;  const float muted = peak();  sub->mute = false;
            sub->volume = 0.0f; const float silent = peak(); sub->volume = 1.0f;
            c->solo = true; const float otherSolo = peak();
            sub->solo = true; const float subSolo = peak();
            c->solo = false; sub->solo = false;
            int order = 0, ia = -1, ib = -1, is = -1;
            for (auto& t : project.tracks) { if (t == a) ia = order; if (t == b) ib = order; if (t == sub) is = order; ++order; }
            std::cout << "submix: mix " << before << " grouped " << grouped << " (want same), submix muted " << muted << " volume 0 " << silent
                      << " (want only track 3), track 3 solo " << otherSolo << ", + submix solo " << subSolo << " (want more)"
                      << "; order sub " << is << " a " << ia << " b " << ib << "\n";
            project.removeTrack (sub->id);
            std::cout << "submix removed: track 1 sends to " << a->submixId << " (want 0)\n";
        }

        // MIDI recording shows up while it records
        auto inst = project.addTrack (rs::Track::Type::Instrument);
        a->armed = b->armed = c->armed = false;
        inst->armed = true;
        engine.liveInputTrackId = inst->id;
        engine.startRecording();
        engine.keyboardState.noteOn (1, 60, 0.8f);
        for (int i = 0; i < 50; ++i) engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
        {
            rs::AudioEngine::RecordingPreview pv;
            engine.getRecordingPreview (pv);
            std::cout << "recording preview: " << pv.notes.size() << " note(s) so far";
            if (! pv.notes.empty()) std::cout << ", pitch " << pv.notes[0].pitch << " held for " << pv.notes[0].length << " beats";
            std::cout << "\n";
        }
        engine.keyboardState.noteOff (1, 60, 0.0f);
        for (int i = 0; i < 10; ++i) engine.audioDeviceIOCallbackWithContext (in, 4, out.getArrayOfWritePointers(), 2, 512, {});
        engine.stop();
        std::cout << "after recording: instrument track has " << inst->clips.size() << " clip(s) with " << (inst->clips.empty() ? 0 : (int) inst->clips[0]->notes.size()) << " note(s)\n";

        for (auto& t : { a, b, c })
        {
            std::cout << "track " << t->id << " (" << rs::AudioEngine::describeInput (*t) << "): " << t->clips.size() << " clip(s)";
            if (! t->clips.empty() && t->clips[0]->audio != nullptr)
            {
                auto& buf = t->clips[0]->audio->buffer;
                const int mid = buf.getNumSamples() / 2;
                std::cout << ", L " << buf.getSample (0, mid) << " R " << buf.getSample (1, mid) << ", " << buf.getNumSamples() << " samples";
                t->clips[0]->audio->file.deleteFile();
            }
            std::cout << "\n";
        }
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--bleed")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto r = rs::bleed::removePlayback (juce::File (argv[2]), juce::File (argv[3]));
        std::cout << "removed " << r.removed << " bleed " << r.bleedDb << " dB after " << r.afterDb << " dB delay " << r.delayMs << " ms digital " << r.looksDigital << "\n";
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--ribbonstuck")
    {
        // voices must stop: a quick stab (keys up inside the chord window), and a held chord when the transport stops
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000;
        for (int scenario = 0; scenario < 3; ++scenario)
        {
            auto fx = rs::createBuiltinFx ("ribbon");
            fx->setPlayConfigDetails (2, 2, sr, 480); fx->prepareToPlay (sr, 480);
            if (scenario == 2) fx->state.getParameter ("hold")->setValueNotifyingHost (1.0f);
            fx->state.getParameter ("revmix")->setValueNotifyingHost (0.0f);
            fx->state.getParameter ("dlymix")->setValueNotifyingHost (0.0f);
            juce::AudioBuffer<float> b (2, 480);
            float late = 0;
            for (int blk = 0; blk < 600; ++blk)   // 6 s
            {
                juce::MidiBuffer m;
                if (blk == 0) for (int n : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
                if (blk == 100) for (int n : { 62, 65, 69 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
                if (scenario == 0 && blk == 101) for (int n : { 60, 64, 67, 62, 65, 69 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);   // all up 10 ms later
                if (scenario == 1 && blk == 150) for (int n : { 60, 64, 67, 62, 65, 69 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                if (scenario == 2 && blk == 150) m.addEvent (juce::MidiMessage::allNotesOff (1), 0);   // the transport stops
                b.clear(); fx->processBlock (b, m);
                if (blk > 450) late = juce::jmax (late, b.getMagnitude (0, 480));
            }
            std::cout << (scenario == 0 ? "quick stab" : scenario == 1 ? "keys let go" : "hold chord, then stop") << ": level 4.5 s later "
                      << juce::Decibels::gainToDecibels (late) << " dB\n";
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--partpaste")
    {
        // a Ribbon chord progression; beats 4-12 copied as a part and pasted at beat 20: does the copy play like the original?
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache;
        rs::Project project (cache);
        project.bpm = 120;
        auto t = project.addTrack (rs::Track::Type::Instrument);
        auto c = project.addMidiClip (t->id, 0, 16);
        const std::vector<std::vector<int>> prog { { 55, 58, 62, 65 }, { 51, 58, 62, 67 }, { 48, 55, 62, 63, 70 }, { 50, 54, 60, 66, 69 },
                                                   { 55, 58, 62, 65 }, { 52, 56, 59, 63 }, { 57, 61, 64, 68 }, { 50, 57, 62, 66 } };
        for (size_t k = 0; k < prog.size(); ++k)
            for (int p : prog[k]) { rs::MidiNote n; n.pitch = p; n.start = k * 2.0; n.length = 2.0; n.velocity = 0.8f; c->notes.push_back (n); }
        auto cb = rs::clipops::copyRange (project, { t->id }, 4.0, 12.0);
        std::cout << "copied " << cb.items.size() << " clip(s), span " << cb.span;
        for (auto& it : cb.items) std::cout << ", start " << it.clip.startBeat << " len " << it.clip.lengthBeats << " notes " << it.clip.notes.size();
        std::cout << "\n";
        rs::clipops::paste (project, cb, 20.0, t->id);
        rs::AudioEngine engine (project);
        juce::String e;
        if (auto slot = engine.createFx ("builtin:ribbon", nullptr, e)) project.setInstrument (t->id, slot);
        juce::AudioBuffer<float> out; juce::String err;
        engine.renderMix (out, 0, false, {}, err);
        const double sr = engine.getSampleRate(), spb = 0.5;
        auto rms = [&] (double beat) { const int a0 = (int) (beat * spb * sr); return juce::Decibels::gainToDecibels (out.getRMSLevel (0, a0, (int) (0.25 * spb * sr))); };
        std::cout << "beat   original  copy\n";
        for (double b = 4.0; b < 12.0; b += 0.5) std::cout << b << "  " << rms (b) << "  " << rms (b + 16.0) << "\n";
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--chase")
    {
        // a chord held 8 beats, cut at beat 4 with the left half deleted: the right half must still sound from beat 4
        juce::ScopedJuceInitialiser_GUI gui;
        for (int scenario = 0; scenario < 3; ++scenario)
        {
            rs::AudioCache cache;
            rs::Project project (cache);
            project.bpm = 120;
            auto t = project.addTrack (rs::Track::Type::Instrument);
            auto c = project.addMidiClip (t->id, 0, 8);
            for (int p : { 60, 64, 67 }) { rs::MidiNote n; n.pitch = p; n.start = 0; n.length = 8; n.velocity = 0.8f; c->notes.push_back (n); }
            if (scenario == 0) { project.splitClip (c->id, 4); project.removeClip (c->id); }
            else if (scenario == 1) { c->startBeat = 4; c->lengthBeats = 4; for (auto& n : c->notes) n.start = -4; }   // its start trimmed to beat 4
            rs::AudioEngine engine (project);
            juce::String e;
            if (auto slot = engine.createFx ("builtin:ribbon", nullptr, e)) project.setInstrument (t->id, slot);
            juce::AudioBuffer<float> out; juce::String err;
            engine.renderMix (out, 0, false, {}, err);
            const double sr = engine.getSampleRate();
            if (scenario == 2)
            {
                // and playback started in the middle of the chord (beat 4), as the live engine plays it
                engine.setPositionBeats (4.0);
                engine.play();
                juce::AudioBuffer<float> live (2, 512); double sum = 0; int count = 0;
                for (int blk = 0; blk < (int) (1.5 * sr / 512); ++blk)
                {
                    live.clear();
                    engine.audioDeviceIOCallbackWithContext (nullptr, 0, live.getArrayOfWritePointers(), 2, 512, {});
                    if (blk > (int) (0.3 * sr / 512)) { sum += live.getRMSLevel (0, 0, 512); ++count; }
                }
                std::cout << "play pressed at beat 4, inside the chord: level " << juce::Decibels::gainToDecibels (sum / juce::jmax (1, count)) << " dB\n";
            }
            const int a0 = (int) (2.05 * sr), a1 = (int) (3.9 * sr);
            std::cout << (scenario == 0 ? "cut, left deleted" : scenario == 1 ? "start trimmed" : "untouched (control)") << ": level beats 4-8 = "
                      << juce::Decibels::gainToDecibels (out.getRMSLevel (0, a0, juce::jmax (1, juce::jmin (a1, out.getNumSamples()) - a0))) << " dB " << err << "\n";
        }
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--hornface")
    {
        // a horn's face while it plays a held note: --hornface <id> <out.png>
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000;
        auto fx = rs::createBuiltinFx (argv[2]);
        fx->setPlayConfigDetails (2, 2, sr, 480); fx->prepareToPlay (sr, 480);
        std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
        juce::AudioBuffer<float> b (2, 480);
        const int note = juce::String (argv[2]) == "trombone" ? 58 : juce::String (argv[2]) == "sax" ? 63 : 70;
        for (int blk = 0; blk < 70; ++blk)
        {
            juce::MidiBuffer m;
            if (blk == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
            fx->processBlock (b, m);
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::File f (argv[3]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--vu")
    {
        // the VU meter at a quiet, a 0 VU and a clipping level: --vu <out.png>
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache;
        rs::Project project (cache);
        juce::Image all (juce::Image::ARGB, 3 * 280, 80, true);
        juce::Graphics g (all);
        // a kick-and-bass heavy mix, a bright mix with a hot top, and a full-scale clip
        const float gains[3][4] { { 0.5f, 0.2f, 0.05f, 0.01f }, { 0.15f, 0.1f, 0.15f, 0.12f }, { 0.6f, 0.3f, 0.3f, 0.3f } };
        juce::Random rnd (3);
        for (int k = 0; k < 3; ++k)
        {
            rs::VuMeter vu (project);
            vu.setBounds (0, 0, 128, 36);
            project.scopeRate = 48000.0;
            for (int step = 0; step < 30; ++step)
            {
                for (int i = 0; i < rs::Project::scopeSize; ++i)
                {
                    const double t = (step * rs::Project::scopeSize + i) / 48000.0;
                    project.scope[(size_t) i] = gains[k][0] * (float) std::sin (6.2832 * 60 * t) + gains[k][1] * (float) std::sin (6.2832 * 220 * t)
                                              + gains[k][2] * (float) std::sin (6.2832 * 1800 * t) + gains[k][3] * (rnd.nextFloat() * 2 - 1);
                }
                project.masterMeterL = k == 2 ? 1.0f : 0.5f;
                vu.update(); juce::Thread::sleep (25);
            }
            auto img = vu.createComponentSnapshot (vu.getLocalBounds(), true, 2.0f);
            g.drawImageAt (img, k * 280, 0);
        }
        juce::File f (argv[2]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (all, os);
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--chain")
    {
        // run a stereo file through built-in effects: --chain <in.wav> <out.wav> "eq lowCut=90 highGain=2" "limiter gain=6" ...
        juce::ScopedJuceInitialiser_GUI gui;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[2])));
        if (r == nullptr) { std::cerr << "can't read\n"; return 1; }
        const double sr = r->sampleRate; const int len = (int) r->lengthInSamples;
        juce::AudioBuffer<float> buf (2, len + (int) sr);   // a second of tail
        buf.clear();
        r->read (&buf, 0, len, 0, true, true);
        if (r->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, len);
        std::vector<std::unique_ptr<rs::BuiltinFx>> chain;
        for (int k = 4; k < argc; ++k)
        {
            juce::StringArray tok; tok.addTokens (argv[k], " ", "");
            auto fx = rs::createBuiltinFx (tok[0]);
            if (fx == nullptr) { std::cerr << "no fx " << tok[0] << "\n"; return 1; }
            for (int t = 1; t < tok.size(); ++t)
            {
                auto* p = dynamic_cast<juce::RangedAudioParameter*> (fx->state.getParameter (tok[t].upToFirstOccurrenceOf ("=", false, false)));
                if (p == nullptr) { std::cerr << "no param " << tok[t] << "\n"; return 1; }
                p->setValueNotifyingHost (p->convertTo0to1 (tok[t].fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
            }
            fx->setPlayConfigDetails (2, 2, sr, 512); fx->prepareToPlay (sr, 512);
            chain.push_back (std::move (fx));
        }
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        for (int pos = 0; pos < buf.getNumSamples(); pos += 512)
        {
            const int n = juce::jmin (512, buf.getNumSamples() - pos);
            b.setSize (2, n, false, false, true);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, buf, c, pos, n);
            for (auto& fx : chain) fx->processBlock (b, m);
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, pos, b, c, 0, n);
        }
        juce::File out (argv[3]); out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (out.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        w->writeFromAudioSampleBuffer (buf, 0, len);
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--stemproject")
    {
        // a project with one audio track per WAV in a folder: --stemproject <folder> <out.renasound>
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        project.bpm = 105;
        auto files = juce::File (argv[2]).findChildFiles (juce::File::findFiles, false, "*.wav");
        files.sort();
        for (auto& f : files)
        {
            if (f.getFileName().contains ("Mix")) continue;
            auto t = project.addTrack (rs::Track::Type::Audio);
            t->name = f.getFileNameWithoutExtension().fromFirstOccurrenceOf (" - ", false, false).fromFirstOccurrenceOf (" ", false, false);
            t->volume = 0.8f;
            project.addAudioClip (t->id, f, 0);
        }
        std::cout << "saved " << project.save (juce::File (argv[3])) << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--fxparams")
    {
        // list a built-in effect's parameters: --fxparams <id> [id...]
        juce::ScopedJuceInitialiser_GUI gui;
        for (int k = 2; k < argc; ++k)
        {
            auto fx = rs::createBuiltinFx (argv[k]);
            if (fx == nullptr) { std::cout << argv[k] << ": none\n"; continue; }
            std::cout << argv[k] << ":";
            for (auto* p : fx->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    const auto& rg = r->getNormalisableRange();
                    std::cout << " " << r->getParameterID() << "[" << rg.start << ".." << rg.end << "=" << r->convertFrom0to1 (r->getDefaultValue()) << "]";
                }
            std::cout << "\n";
        }
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sugardir")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        std::cout << rs::sugar::describeDirection (argv[2]).joinIntoString (" | ") << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sugarsafety")
    {
        // --sugarsafety <project>: cancellation, stale proposals, project switching, hostile instructions,
        // repeated processing, missing audio, unavailable effects
        juce::ScopedJuceInitialiser_GUI gui;
        int failures = 0;
        auto check = [&failures] (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n"; if (! ok) ++failures; };
        const juce::File projFile (argv[2]);
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        if (! project.load (projFile)) { std::cerr << "can't load\n"; return 1; }
        engine.prepareAllOffline();
        auto provider = rs::sugar::createLocalProvider();
        rs::sugar::Settings st; st.mode = rs::sugar::Mode::Clean;
        const auto fp0 = rs::sugar::fingerprint (project);

        // 1. cancellation half-way through, then the same sandbox still works
        {
            rs::sugar::Sandbox box (project, engine.getSampleRate());
            rs::sugar::Evaluator ev (box, *provider, [] (double x, const juce::String&) { return x < 0.4; });
            rs::sugar::EvalResult r;
            const bool ok = ev.run (st, {}, r);
            check (! ok && r.cancelled, "cancelled run stops and says so (" + r.error + ")");
            check (rs::sugar::fingerprint (project) == fp0, "the project is untouched after cancelling");
            rs::sugar::Evaluator ev2 (box, *provider, {});
            rs::sugar::EvalResult r2;
            const bool ran = ev2.run (st, {}, r2);
            check (ran && ! r2.plan.empty(), "the same sandbox runs again afterwards (" + juce::String (r2.plan.count()) + " changes)");
        }
        // 2. missing audio and unavailable effects show up as warnings
        rs::sugar::Sandbox box (project, engine.getSampleRate());
        rs::sugar::Evaluator ev (box, *provider, {});
        rs::sugar::EvalResult res;
        check (ev.run (st, {}, res), "Clean runs on a project with a missing plugin and a deleted file");
        const auto warnings = res.before.warnings.joinIntoString (" | ");
        std::cout << "    warnings: " << warnings << "\n";
        check (warnings.contains ("not available"), "the unavailable plugin is reported");
        check (warnings.contains ("no longer on disk"), "the deleted audio file is reported");
        bool mutedTouched = false;
        for (auto& c : res.plan.tracks) mutedTouched |= c.trackId == 6;
        for (auto& f : res.plan.inserts) mutedTouched |= f.trackId == 6;
        check (! mutedTouched, "the muted track is left alone");

        // 3. hostile and broken instructions
        {
            const juce::String fp = res.before.fingerprint;
            const std::vector<std::pair<juce::String, juce::String>> cases {
                { "not JSON", "{ this is not json" },
                { "wrong schema", R"J({"schema":"sugar.instructions/9","tracks":[{"trackId":1,"volume":0.5}]})J" },
                { "text where numbers go", R"J({"schema":"sugar.instructions/1","tracks":[{"trackId":"one","volume":"loud"}]})J" },
                { "out of range", R"J({"schema":"sugar.instructions/1","tracks":[{"trackId":1,"volume":9},{"trackId":2,"pan":-4}]})J" },
                { "unknown effect", R"J({"schema":"sugar.instructions/1","effects":[{"trackId":1,"type":"builtin:doesnotexist"}]})J" },
                { "plugin insert", R"J({"schema":"sugar.instructions/1","effects":[{"trackId":1,"type":"plugin:Evil"}]})J" },
                { "unknown parameter", R"J({"schema":"sugar.instructions/1","effects":[{"trackId":1,"type":"builtin:eq","params":{"rm -rf":1}}]})J" },
                { "parameter on a missing effect", R"J({"schema":"sugar.instructions/1","parameters":[{"trackId":1,"fxUid":424242,"param":"gain","value":1}]})J" },
                { "parameter on the unavailable plugin", R"J({"schema":"sugar.instructions/1","parameters":[{"trackId":3,"fxUid":9001,"param":"mix","value":1}]})J" },
                { "muted track", R"J({"schema":"sugar.instructions/1","tracks":[{"trackId":6,"volume":0.2}]})J" },
                { "no such track", R"J({"schema":"sugar.instructions/1","tracks":[{"trackId":777,"volume":0.2}]})J" },
                { "for another project", R"J({"schema":"sugar.instructions/1","basedOn":"0000-other","tracks":[{"trackId":1,"volume":0.5}]})J" } };
            for (auto& [name, json] : cases)
            {
                juce::StringArray problems;
                auto plan = rs::sugar::Plan::fromJson (json, problems);
                auto v = rs::sugar::validate (plan, project, engine, st);
                check (v.accepted.empty() && (problems.size() + v.rejected.size()) > 0, name + ": nothing accepted (" + (problems.isEmpty() ? (v.rejected.isEmpty() ? juce::String ("?") : v.rejected[0]) : problems[0]) + ")");
            }
            juce::String big = R"J({"schema":"sugar.instructions/1","tracks":[)J";
            for (int i = 0; i < 2000; ++i) big << (i ? "," : "") << R"J({"trackId":1,"volume":0.5})J";
            big << "]}";
            juce::StringArray problems;
            auto plan = rs::sugar::Plan::fromJson (big, problems);
            check ((int) plan.tracks.size() <= 512 && problems.size() > 0, "2000 instructions are cut at 512");
            auto v = rs::sugar::validate (plan, project, engine, st);
            check (v.accepted.tracks.size() == 1, "duplicates for one track: only the first is kept");
            check (rs::sugar::fingerprint (project) == fp0, "nothing in the hostile set changed the project");
        }

        // 4. a proposal goes stale when the project changes, and doesn't fit another project
        {
            project.tracks[0]->volume *= 0.9f;
            auto v = rs::sugar::validate (res.plan, project, engine, st);
            check (v.accepted.empty() && v.rejected[0].contains ("different version"), "after a fader move, the old proposal is refused");
            project.tracks[0]->volume /= 0.9f;
            auto v2 = rs::sugar::validate (res.plan, project, engine, st);
            check (! v2.accepted.empty(), "put back exactly, it fits again");
            rs::AudioCache cache2; rs::Project other (cache2);
            rs::AudioEngine engine2 (other);
            other.load (juce::File ("/tmp/sg/StemDemo.renasound"));
            auto v3 = rs::sugar::validate (res.plan, other, engine2, st);
            check (v3.accepted.empty(), "the proposal is refused by a different project");
        }

        // 5. repeated processing: Clean on the cleaned project finds (almost) nothing left
        {
            auto v = rs::sugar::validate (res.plan, project, engine, st);
            rs::sugar::Applier ap; juce::String err;
            ap.apply (v.accepted, project, engine, err);
            engine.prepareAllOffline();
            const int first = v.accepted.count();
            rs::sugar::Sandbox box2 (project, engine.getSampleRate());
            rs::sugar::Evaluator ev2 (box2, *provider, {});
            rs::sugar::EvalResult r2;
            ev2.run (st, {}, r2);
            int newEffects = (int) r2.plan.inserts.size();
            std::cout << "    first Clean: " << first << " changes; second Clean on the result: " << r2.plan.count() << " changes, " << newEffects << " new effects\n";
            for (auto& f : r2.plan.inserts) std::cout << "      + " << f.why << "\n";
            for (auto& c : r2.plan.params) std::cout << "      ~ " << c.param << " " << c.why << "\n";
            check (newEffects <= 1 && r2.plan.count() < first / 2, "running Clean again doesn't stack processors");
            ap.undo (project);
            check (rs::sugar::fingerprint (project) == fp0, "undo after all that restores the project");
        }
        std::cout << (failures == 0 ? "all safety checks passed\n" : juce::String (failures) + " FAILED\n");
        return failures == 0 ? 0 : 1;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--sugar2")
    {
        // --sugar2 <project> <balance|clean|mix|master|full> [genre] [target] [outdir] [direction]
        // the whole Sugar 0.2 pipeline, headless: sandbox evaluation, then apply to the real project, A/B, undo
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        engine.prepareAllOffline();
        const juce::String modeS (argv[3]);
        rs::sugar::Settings st;
        st.mode = modeS == "clean" ? rs::sugar::Mode::Clean : modeS == "mix" ? rs::sugar::Mode::Mix : modeS == "master" ? rs::sugar::Mode::Master
                : modeS == "full" ? rs::sugar::Mode::Full : rs::sugar::Mode::Balance;
        if (argc >= 5) st.genre = argv[4];
        if (argc >= 6) st.masterTarget = argv[5];
        const juce::File outDir (argc >= 7 ? juce::File (argv[6]) : juce::File ("/tmp/sugar2"));
        outDir.createDirectory();
        if (argc >= 8) st.direction = argv[7];
        const auto fp0 = rs::sugar::fingerprint (project);
        auto provider = rs::sugar::createLocalProvider();
        rs::sugar::Sandbox box (project, engine.getSampleRate());
        int lastPct = -10;
        rs::sugar::Evaluator ev (box, *provider, [&lastPct] (double x, const juce::String& what)
        {
            const int pct = (int) (x * 100);
            if (pct >= lastPct + 10) { lastPct = pct; std::cout << "  [" << pct << "%] " << what << "\n" << std::flush; }
            return true;
        });
        rs::sugar::EvalResult res;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! ev.run (st, {}, res)) { std::cerr << "failed: " << res.error << "\n"; return 1; }
        std::cout << "evaluated in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s\n";
        std::cout << "summary: " << res.plan.summary << "\n";
        for (auto& sl : res.stages)
        {
            std::cout << "stage " << rs::sugar::modeId (sl.mode) << ": " << sl.rounds << " round(s), master " << juce::String (sl.lufs, 1) << " LUFS " << juce::String (sl.truePeak, 1) << " dBTP\n";
            for (auto& n : sl.notes) std::cout << "    " << n << "\n";
        }
        for (auto& n : res.plan.notes) std::cout << "  note: " << n << "\n";
        for (auto& r : res.rejected) std::cout << "  rejected: " << r << "\n";
        for (auto& c : res.plan.tracks) std::cout << "  track " << c.trackId << (c.volume ? " vol " + juce::String (*c.volume, 3) : juce::String()) << (c.pan ? " pan " + juce::String (*c.pan, 2) : juce::String()) << " | " << c.why << "\n";
        for (auto& f : res.plan.inserts)
        {
            std::cout << "  + " << f.trackId << " " << f.type << " @" << f.position << " {";
            for (auto& kv : f.params) std::cout << kv.first << "=" << juce::String (kv.second, 2) << " ";
            std::cout << "} | " << f.why << "\n";
        }
        for (auto& c : res.plan.params) std::cout << "  ~ " << c.trackId << " fx" << c.fxUid << "." << c.param << "=" << c.value << " | " << c.why << "\n";
        if (res.plan.master.volume) std::cout << "  master volume " << *res.plan.master.volume << " | " << res.plan.master.why << "\n";
        auto show = [] (const char* label, const rs::sugar::SessionAnalysis& a)
        {
            auto& m = a.master;
            std::cout << label << " " << juce::String (m.loudness, 2) << " LUFS, TP " << juce::String (m.truePeakDb, 2) << ", LRA " << juce::String (m.loudnessRange, 1)
                      << ", crest " << juce::String (m.crestDb, 1) << ", corr " << juce::String (m.correlation, 2) << ", mono " << juce::String (m.monoLossTotalDb, 2)
                      << (a.vocal.valid ? ", vocal " + juce::String (a.vocal.presenceToRestDb, 1) + " dB" : juce::String())
                      << (a.kickBass.valid ? ", kick/bass " + juce::String (a.kickBass.overlap, 2) : juce::String()) << ", masking " << (int) a.masking.size() << "\n";
            if (a.kickBass.valid)
                if (auto* k = a.find (a.kickBass.kickId)) if (auto* b = a.find (a.kickBass.bassId))
                    std::cout << "  low end: kick " << juce::String (k->postLoudness, 1) << " LUFS, bass " << juce::String (b->postLoudness, 1) << " LUFS (bass - kick "
                              << juce::String (b->postLoudness - k->postLoudness, 1) << " LU); at the kick's hits the bass is " << juce::String (a.kickBass.bassOverKickDb, 1)
                              << " dB against it (median)\n";
            std::cout << "  bands";
            for (int b = 0; b < rs::sugar::numBands; ++b) std::cout << " " << juce::String (m.bands[b], 1);
            std::cout << "\n";
        };
        show ("before:", res.before);
        show ("after: ", res.after);
        for (auto& t : res.before.tracks)
            if (auto* a = res.after.find (t.id); a != nullptr && std::abs (a->postLoudness - t.postLoudness) > 0.05f)
                std::cout << "  " << t.name.paddedRight (' ', 18) << juce::String (t.postLoudness, 1) << " -> " << juce::String (a->postLoudness, 1) << " LUFS\n";
        std::cout << "real project untouched during evaluation: " << (rs::sugar::fingerprint (project) == fp0 ? "yes" : "NO") << "\n";
        outDir.getChildFile ("analysis.json").replaceWithText (res.before.toJson());
        outDir.getChildFile ("instructions.json").replaceWithText (res.plan.toJson());
        outDir.getChildFile ("evaluation.json").replaceWithText (juce::JSON::toString (res.toEvaluationVar (st), false));

        // apply to the real project, render it, and compare with what the sandbox measured
        auto v = rs::sugar::validate (res.plan, project, engine, st);
        std::cout << "validated against the real project: " << v.accepted.count() << " of " << res.plan.count() << " (" << v.rejected.size() << " rejected)\n";
        for (auto& r : v.rejected) std::cout << "  rejected: " << r << "\n";
        rs::sugar::Applier ap; juce::String err;
        if (! ap.apply (v.accepted, project, engine, err)) { std::cerr << "apply failed: " << err << "\n"; return 1; }
        engine.prepareAllOffline();
        auto renderMeasure = [&] (const char* label, const juce::String& wavName)
        {
            rs::sugar::SessionAnalysis a; juce::String e;
            rs::sugar::Sandbox b2 (project, engine.getSampleRate());
            juce::AudioBuffer<float> mix;
            b2.getEngine().analysing = true;   // the true peaks as they are (no safety clipper), like Sugar measures
            b2.getEngine().renderMix (mix, 0, true, {}, e);
            b2.getEngine().analysing = false;
            if (wavName.isNotEmpty())
            {
                auto f = outDir.getChildFile (wavName); f.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
                if (auto* w = wav.createWriterFor (os.get(), engine.getSampleRate(), 2, 32, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (mix, 0, mix.getNumSamples()); }
            }
            rs::sugar::analyse (b2.getEngine(), b2.getProject(), a, {}, e);
            std::cout << label << " " << juce::String (a.master.loudness, 2) << " LUFS, TP " << juce::String (a.master.truePeakDb, 2) << "\n";
            return a.master.loudness;
        };
        const float applied = renderMeasure ("real project with the plan (B):", "after.wav");
        std::cout << "  matches the sandbox's measurement: " << (std::abs (applied - res.after.master.loudness) < 0.1f ? "yes" : "NO") << "\n";
        ap.showB (false, project);
        const float a = renderMeasure ("A (switched back):", "before.wav");
        std::cout << "  A matches before: " << (std::abs (a - res.before.master.loudness) < 0.1f ? "yes" : "NO") << "\n";
        ap.showB (true, project);
        std::cout << "undo offered: " << (ap.canUndo (project) ? "yes" : "no");
        ap.undo (project);
        std::cout << ", restores the project exactly: " << (rs::sugar::fingerprint (project) == fp0 ? "yes" : "NO") << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sugaran")
    {
        // --sugaran <project> [out.json]: Sugar 0.2's analysis, done in the sandbox, printed
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        rs::sugar::Sandbox box (project, engine.getSampleRate());
        rs::sugar::SessionAnalysis an; juce::String err;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! rs::sugar::analyse (box.getEngine(), box.getProject(), an, {}, err)) { std::cerr << err << "\n"; return 1; }
        std::cout << "analysed in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s\n";
        auto& m = an.master;
        std::cout << "master " << m.loudness << " LUFS, TP " << m.truePeakDb << ", LRA " << m.loudnessRange << ", stMax " << m.shortTermMax << ", corr " << m.correlation
                  << ", mono loss " << m.monoLossTotalDb << " dB\n";
        for (auto& t : an.tracks)
        {
            auto& p = t.pre;
            std::cout << "  " << t.name.paddedRight (' ', 18) << rs::sugar::roleId (t.role) << " | lvl p50 " << juce::String (p.levelP50, 1) << " p90 " << juce::String (p.levelP90, 1)
                      << " | low " << (int) p.lowEdgeHz << "Hz pk " << (int) p.lowPeakHz << " | sib " << juce::String (p.sibilanceDb, 1) << "@" << (int) p.sibilantHz
                      << " | noise " << juce::String (p.noiseFloorDb, 1) << " snr " << juce::String (p.snrDb, 1) << " c" << juce::String (p.noiseConfidence, 2)
                      << " | dc " << juce::String (p.dcOffsetDb, 0) << " | res";
            for (auto& r : p.resonances) std::cout << " " << (int) r.hz << "(+" << juce::String (r.excessDb, 1) << "," << juce::String (r.persistence, 2) << ")";
            std::cout << " | mono " << juce::String (p.monoLossTotalDb, 1) << "\n";
        }
        auto name = [&] (int id) { auto* t = an.find (id); return t ? t->name : juce::String (id); };
        for (auto& mk : an.masking) std::cout << "  masking " << name (mk.a) << " / " << name (mk.b) << " in " << rs::sugar::bandName (mk.band) << ": " << juce::String (mk.fraction * 100, 0) << "% (" << juce::String (mk.levelDiffDb, 1) << " dB)\n";
        if (an.kickBass.valid) std::cout << "  kick/bass " << name (an.kickBass.kickId) << " " << (int) an.kickBass.kickHz << " Hz / " << name (an.kickBass.bassId) << " " << (int) an.kickBass.bassHz << " Hz: overlap " << an.kickBass.overlap << ", bass over kick " << an.kickBass.bassOverKickDb << " dB\n";
        if (an.vocal.valid) std::cout << "  vocal " << name (an.vocal.vocalId) << ": presence vs rest " << an.vocal.presenceToRestDb << " dB, buried " << an.vocal.buriedFraction << ", to mix " << an.vocal.vocalToMixDb << "\n";
        std::cout << "  sections:"; for (auto& sct : an.sections) std::cout << " " << juce::String (sct.loudness, 1); std::cout << "\n";
        for (auto& w : an.warnings) std::cout << "  warning: " << w << "\n";
        if (argc >= 4) juce::File (argv[3]).replaceWithText (an.toJson());
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sandbox")
    {
        // --sandbox <project>: the sandbox copy must sound exactly like the real project, and rendering it must
        // leave the real project untouched (and unlocked: the live callback keeps playing meanwhile)
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        if (argc >= 4 && juce::String (argv[3]) == "withfx")
        {
            // instruments and effects with tails and state: a Ribbon chord part, a drum machine, reverb, delay, compressor
            juce::String e;
            auto t = project.addTrack (rs::Track::Type::Instrument);
            auto c = project.addMidiClip (t->id, 0, 32);
            for (int k = 0; k < 8; ++k) for (int pch : { 60, 64, 67 }) { rs::MidiNote n; n.pitch = pch + (k % 2) * 2; n.start = k * 4.0; n.length = 3.5; n.velocity = 0.8f; c->notes.push_back (n); }
            juce::StringArray only; if (auto* env = std::getenv ("SB_FX")) only.addTokens (env, ",", "");
            auto want = [&only] (const char* id) { return only.isEmpty() || only.contains (juce::String (id).fromFirstOccurrenceOf (":", false, false)); };
            if (auto slot = engine.createFx (want ("builtin:ribbon") ? "builtin:ribbon" : "builtin:synth", nullptr, e)) project.setInstrument (t->id, slot);
            for (auto* id : { "builtin:reverb", "builtin:delay", "builtin:chorus" }) if (want (id)) if (auto slot = engine.createFx (id, nullptr, e)) project.addFx (t->id, slot);
            for (auto* id : { "builtin:compressor", "builtin:punch" }) if (want (id)) if (auto slot = engine.createFx (id, nullptr, e)) project.addFx (project.tracks.front()->id, slot);
            if (want ("builtin:buscomp")) if (auto slot = engine.createFx ("builtin:buscomp", nullptr, e)) project.addFx (-1, slot);
        }
        engine.prepareAllOffline();
        const auto fpBefore = rs::sugar::fingerprint (project);
        juce::AudioBuffer<float> a, b; juce::String err;
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! engine.renderMix (a, 0, true, {}, err)) { std::cerr << err << "\n"; return 1; }
        std::cout << "live render " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s\n";
        if (std::getenv ("SB_TWICE"))
        {
            juce::AudioBuffer<float> a2; engine.renderMix (a2, 0, true, {}, err);
            double d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < juce::jmin (a.getNumSamples(), a2.getNumSamples()); ++i) d = juce::jmax (d, (double) std::abs (a.getSample (c, i) - a2.getSample (c, i)));
            std::cout << "the real project rendered twice differs by " << juce::Decibels::gainToDecibels (d, -200.0) << " dBFS\n";
        }
        t0 = juce::Time::getMillisecondCounterHiRes();
        rs::sugar::Sandbox box (project, engine.getSampleRate());
        std::cout << "sandbox built in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) << " s\n";
        // while the sandbox renders on another thread, the live project's lock must stay free
        std::atomic<bool> done { false }; int lockChecks = 0, lockBusy = 0;
        std::thread th ([&] { box.getEngine().renderMix (b, 0, true, {}, err); done = true; });
        while (! done) { ++lockChecks; if (! project.lock.tryEnter()) ++lockBusy; else project.lock.exit(); juce::Thread::sleep (5); }
        th.join();
        double maxDiff = 0, peak = 0;
        const int n = juce::jmin (a.getNumSamples(), b.getNumSamples());
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { maxDiff = juce::jmax (maxDiff, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); peak = juce::jmax (peak, (double) std::abs (a.getSample (c, i))); }
        std::cout << "lengths " << a.getNumSamples() << " / " << b.getNumSamples() << ", largest difference " << juce::Decibels::gainToDecibels (maxDiff, -200.0)
                  << " dBFS (peak " << juce::Decibels::gainToDecibels (peak) << ")\n";
        std::cout << "level: real " << juce::Decibels::gainToDecibels (a.getRMSLevel (0, 0, a.getNumSamples())) << " dB, sandbox " << juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples())) << " dB RMS\n";
        std::cout << "live lock busy " << lockBusy << " of " << lockChecks << " checks while the sandbox rendered\n";
        // a trial: change the copy, then reset it
        {
            auto& p = box.getProject();
            for (auto& t : p.tracks) t->volume *= 0.5f;
            juce::String e2;
            if (! p.tracks.empty()) if (auto s = box.getEngine().createFx ("builtin:eq", nullptr, e2)) p.addFx (p.tracks.front()->id, s);
            box.reset();
        }
        std::cout << "sandbox reset matches the real project: " << (rs::sugar::fingerprint (box.getProject()) == fpBefore ? "yes" : "NO") << "\n";
        std::cout << "real project untouched: " << (rs::sugar::fingerprint (project) == fpBefore ? "yes" : "NO") << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sugar")
    {
        // Sugar end to end: --sugar <folder of stems or a .renasound> [direction text]
        // builds a session (one audio track per WAV, or the given project), analyses, proposes, validates,
        // applies, checks A/B and undo, and writes analysis.json / instructions.json next to the input.
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        juce::File in (argv[2]);
        if (in.isDirectory())
        {
            project.bpm = 105;
            for (auto& f : in.findChildFiles (juce::File::findFiles, false, "*.wav"))
            {
                if (f.getFileName().contains ("Mix")) continue;
                auto t = project.addTrack (rs::Track::Type::Audio);
                t->name = f.getFileNameWithoutExtension().fromFirstOccurrenceOf (" - ", false, false).fromFirstOccurrenceOf (" ", false, false);
                t->volume = 1.0f;
                project.addAudioClip (t->id, f, 0);
            }
            std::sort (project.tracks.begin(), project.tracks.end(), [] (auto& x, auto& y) { return x->id < y->id; });
            // a real-life detail: the lead's volume automated would be left alone; muted tracks stay muted
            for (auto& t : project.tracks) if (t->name == "Audio 5") t->mute = true;
        }
        else if (! project.load (in)) { std::cerr << "can't load\n"; return 1; }
        // wait for the audio files to load
        for (int i = 0; i < 200; ++i) { bool ready = true; for (auto& t : project.tracks) for (auto& c : t->clips) ready = ready && c->audio != nullptr; if (ready) break; juce::Thread::sleep (50); }
        std::cout << project.tracks.size() << " tracks, " << project.getEndBeat() << " beats\n";

        rs::sugar::SessionAnalysis an; juce::String err;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        if (! rs::sugar::analyse (engine, project, an, [] (double) { return true; }, err)) { std::cerr << "analysis failed: " << err << "\n"; return 1; }
        std::cout << "analysed in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s; master " << an.master.loudness << " LUFS, " << an.master.truePeakDb << " dBTP\n";
        for (auto& t : an.tracks)
            std::cout << "  " << t.name.paddedRight (' ', 22) << " " << juce::String (t.postLoudness, 1).paddedLeft (' ', 6) << " LUFS  active " << juce::String (t.pre.active, 2)
                      << "  trans " << juce::String (t.pre.transientDb, 1) << "  role " << rs::sugar::roleId (t.role) << " (" << juce::String (t.roleConfidence, 2) << ") " << t.roleReasons.joinIntoString ("; ") << "\n";
        const auto dir = in.isDirectory() ? in : in.getParentDirectory();
        dir.getChildFile ("sugar-analysis.json").replaceWithText (juce::JSON::toString (an.toVar(), false));

        rs::sugar::Settings settings;
        if (argc >= 4) settings.direction = argv[3];
        auto provider = rs::sugar::createLocalProvider();
        const auto json = provider->propose (an.toJson(), juce::JSON::toString (settings.toVar()), err);
        if (json.isEmpty()) { std::cerr << "propose failed: " << err << "\n"; return 1; }
        dir.getChildFile ("sugar-instructions.json").replaceWithText (json);
        juce::StringArray problems;
        auto plan = rs::sugar::Plan::fromJson (json, problems);
        auto v = rs::sugar::validate (plan, project, engine, settings);
        std::cout << "plan: " << plan.summary << "\n  accepted " << v.accepted.count() << ", rejected " << v.rejected.size() << ", parse problems " << problems.size() << "\n";
        for (auto& r : v.rejected) std::cout << "  rejected: " << r << "\n";
        for (auto& c : v.accepted.tracks)
            std::cout << "  " << c.trackName.paddedRight (' ', 22) << (c.volume ? " vol " + juce::String (20 * std::log10 (*c.volume / c.fromVolume), 1) + " dB" : juce::String())
                      << (c.pan ? " pan " + juce::String (c.fromPan, 2) + " -> " + juce::String (*c.pan, 2) : juce::String()) << "  | " << c.why << "\n";
        if (v.accepted.master.volume) std::cout << "  master " << v.accepted.master.fromVolume << " -> " << *v.accepted.master.volume << " | " << v.accepted.master.why << "\n";

        // apply, A/B, undo
        auto snapshot = [&project] { juce::String s; for (auto& t : project.tracks) s << t->volume << "/" << t->pan << ";"; return s + juce::String (project.masterVolume); };
        const auto before = snapshot();
        rs::sugar::Applier ap;
        if (! ap.apply (v.accepted, project, engine, err)) { std::cerr << "apply failed: " << err << "\n"; return 1; }
        const auto after = snapshot();
        ap.showB (false, project); const bool aMatches = snapshot() == before;
        ap.showB (true, project);  const bool bMatches = snapshot() == after;
        const bool canUndo = ap.canUndo (project);
        ap.undo (project);
        std::cout << "A = before: " << aMatches << ", B = after: " << bMatches << ", undo offered: " << canUndo << ", undo restores: " << (snapshot() == before) << "\n";

        // the mix before and after, measured the same way
        rs::sugar::Applier ap2; ap2.apply (v.accepted, project, engine, err);
        rs::sugar::SessionAnalysis an2;
        rs::sugar::analyse (engine, project, an2, [] (double) { return true; }, err);
        std::cout << "after Sugar: master " << an2.master.loudness << " LUFS, " << an2.master.truePeakDb << " dBTP\n";
        for (size_t i = 0; i < an.tracks.size(); ++i)
            if (std::abs (an2.tracks[i].postLoudness - an.tracks[i].postLoudness) > 0.2f)
                std::cout << "  " << an.tracks[i].name.paddedRight (' ', 22) << juce::String (an.tracks[i].postLoudness, 1) << " -> " << juce::String (an2.tracks[i].postLoudness, 1) << " LUFS\n";

        // hostile instructions are refused
        const char* bad = R"J({"schema":"sugar.instructions/1","provider":"test","tracks":[{"trackId":99999,"volume":1},{"trackId":1,"volume":9},{"trackId":1,"pan":"left"}],
            "effects":[{"trackId":1,"type":"plugin:/Applications/Evil.vst3"},{"trackId":1,"type":"builtin:eq","params":{"lowCut":1e9}},{"trackId":1,"type":"builtin:eq","params":{"system(rm -rf)":1}}],
            "parameters":[{"trackId":1,"fxUid":424242,"param":"x","value":1}],"master":{"volume":-3}})J";
        juce::StringArray badProblems;
        auto badPlan = rs::sugar::Plan::fromJson (bad, badProblems);
        auto bv = rs::sugar::validate (badPlan, project, engine, settings);
        std::cout << "hostile plan: accepted " << bv.accepted.count() << ", rejected " << bv.rejected.size() << ", parse problems " << badProblems.size() << "\n";
        for (auto& r : bv.rejected) std::cout << "  - " << r << "\n";
        for (auto& r : badProblems) std::cout << "  ~ " << r << "\n";
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--instset")
    {
        // change parameters inside a saved instrument / effect state: --instset <type> <state-file> k=v ... (prints the new state)
        juce::ScopedJuceInitialiser_GUI gui;
        std::unique_ptr<juce::AudioProcessor> proc;
        juce::AudioProcessorValueTreeState* apvts = nullptr;
        const auto type = juce::String (argv[2]).fromFirstOccurrenceOf ("builtin:", false, false);
        if (type == "drums") { auto d = std::make_unique<rs::DrumMachine>(); apvts = &d->state; proc = std::move (d); }
        else if (auto f = rs::createBuiltinFx (type)) { apvts = &f->state; proc = std::move (f); }
        if (proc == nullptr) { std::cerr << "no fx\n"; return 1; }
        auto* fx = proc.get();
        juce::MemoryBlock mb; mb.fromBase64Encoding (juce::File (argv[3]).loadFileAsString().trim());
        fx->setStateInformation (mb.getData(), (int) mb.getSize());
        for (int k = 4; k < argc; ++k)
        {
            const auto kv = juce::String (argv[k]);
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts->getParameter (kv.upToFirstOccurrenceOf ("=", false, false)));
            if (p == nullptr) { std::cerr << "no param " << kv << "\n"; return 1; }
            std::cerr << kv.upToFirstOccurrenceOf ("=", false, false) << ": " << p->getCurrentValueAsText() << " -> ";
            p->setValueNotifyingHost (p->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
            std::cerr << p->getCurrentValueAsText() << "\n";
        }
        juce::MemoryBlock out; fx->getStateInformation (out);
        std::cout << out.toBase64Encoding() << "\n";
        return 0;
    }

    if (argc >= 5 && juce::String (argv[1]) == "--rendertrack")
    {
        // render one track of a project on its own (its effects, volume and pan): --rendertrack <project> <track name> <out.wav>
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        if (! project.load (juce::File (argv[2]))) { std::cerr << "can't load\n"; return 1; }
        int id = -1; size_t best = 0;
        for (auto& t : project.tracks) if (t->name == juce::String (argv[3]) && (id < 0 || t->clips.size() > best)) { id = t->id; best = t->clips.size(); }
        if (id < 0) { std::cerr << "no track\n"; return 1; }
        juce::AudioBuffer<float> out; juce::String err;
        if (! engine.renderMix (out, id, false, {}, err)) { std::cerr << err << "\n"; return 1; }
        juce::File f (argv[4]); f.deleteFile();
        juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (engine.getSampleRate()).withNumChannels (2).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::cout << "rendered " << out.getNumSamples() / engine.getSampleRate() << " s at " << engine.getSampleRate() << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--loadcheck")
    {
        // load a project and list each track's volume and effects: --loadcheck <file.renasound>
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache; rs::Project project (cache);
        rs::AudioEngine engine (project);
        std::cout << "loaded " << project.load (juce::File (argv[2])) << ", master volume " << project.masterVolume << ", master fx " << project.masterFx.size() << "\n";
        for (auto& t : project.tracks)
        {
            std::cout << "  " << t->name << " vol " << t->volume << " fx:";
            for (auto& f : t->fx) std::cout << " " << f->type << (f->processor ? "" : "(missing)");
            std::cout << "\n";
        }
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--fxstate")
    {
        // the saved state of a built-in effect with some settings: --fxstate <id> name=value ... (prints it as a project stores it)
        juce::ScopedJuceInitialiser_GUI gui;
        auto fx = rs::createBuiltinFx (argv[2]);
        if (fx == nullptr) { std::cerr << "no fx\n"; return 1; }
        for (int k = 3; k < argc; ++k)
        {
            const auto kv = juce::String (argv[k]);
            const auto name = kv.upToFirstOccurrenceOf ("=", false, false);
            const float v = kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (fx->state.getParameter (name));
            if (p == nullptr) { std::cerr << "no param " << name << "\n"; return 1; }
            p->setValueNotifyingHost (p->convertTo0to1 (v));
        }
        juce::MemoryBlock mb; fx->getStateInformation (mb);
        std::cout << mb.toBase64Encoding() << "\n";
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--midirec")
    {
        // MIDI recording from the keyboard: from stop with a count-in, and punched in while playing
        juce::ScopedJuceInitialiser_GUI gui;
        for (int scenario = 0; scenario < 2; ++scenario)
        {
            rs::AudioCache cache;
            rs::Project project (cache);
            project.bpm = 120; project.countIn = 101;
            auto t = project.addTrack (rs::Track::Type::Instrument);
            t->armed = true;
            rs::AudioEngine engine (project);
            juce::String e;
            if (auto slot = engine.createFx ("builtin:trumpet", nullptr, e)) project.setInstrument (t->id, slot);
            engine.liveInputTrackId = t->id;
            engine.resolveMidiInputs();
            const double sr = engine.getSampleRate();
            juce::AudioBuffer<float> live (2, 480);
            double clock = 0;
            auto run = [&] (double seconds)
            {
                for (int k = 0; k < (int) (seconds * sr / 480); ++k) { engine.audioDeviceIOCallbackWithContext (nullptr, 0, live.getArrayOfWritePointers(), 2, 480, {}); clock += 480 / sr; }
            };
            if (scenario == 0)
            {
                // a key pressed a little early, during the last count-in beat
                engine.setPositionBeats (4.0); engine.startRecording(); run (1.9);
                engine.keyboardState.noteOn (1, 55, 0.8f); run (0.3); engine.keyboardState.noteOff (1, 55, 0.0f);
            }
            else
            {
                // a key already held as record is pressed
                engine.setPositionBeats (0); engine.play(); run (1.5);
                engine.keyboardState.noteOn (1, 55, 0.8f); run (0.15);
                engine.startRecording(); run (0.2); engine.keyboardState.noteOff (1, 55, 0.0f);
            }
            const double recAt = engine.getPositionBeats();
            for (int n = 0; n < 4; ++n)
            {
                run (0.1);
                engine.keyboardState.noteOn (1, 60 + n * 2, 0.8f); run (0.3);
                engine.keyboardState.noteOff (1, 60 + n * 2, 0.0f);
            }
            run (0.4);
            engine.stop();
            std::cout << (scenario == 0 ? "from stop, count-in: " : "punch-in while playing: ") << "recording began at beat " << recAt << "\n";
            for (auto& c : t->clips)
            {
                std::cout << "  clip at beat " << c->startBeat << ", " << c->notes.size() << " notes:";
                for (auto& n : c->notes) std::cout << " " << n.pitch << "@" << (c->startBeat + n.start);
                std::cout << "\n";
            }
            if (t->clips.empty()) std::cout << "  NO CLIP\n";
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--punchin")
    {
        // record pressed while the song plays (with a 1-bar count-in set): the take must start where the playhead was
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache;
        rs::Project project (cache);
        project.bpm = 120; project.countIn = 101;
        auto t = project.addTrack (rs::Track::Type::Audio);
        t->audioInput = 0; t->armed = true;
        rs::AudioEngine engine (project);
        const double sr = engine.getSampleRate();
        juce::AudioBuffer<float> live (2, 480), inBuf (2, 480);
        inBuf.clear();
        const float* ins[2] = { inBuf.getReadPointer (0), inBuf.getReadPointer (1) };
        auto run = [&] (double seconds)
        {
            for (int k = 0; k < (int) (seconds * sr / 480); ++k)
                engine.audioDeviceIOCallbackWithContext (ins, 2, live.getArrayOfWritePointers(), 2, 480, {});
        };
        engine.setPositionBeats (0); engine.play();
        run (1.5);
        const double pressed = engine.getPositionBeats();
        engine.startRecording();
        std::cout << "record pressed at beat " << pressed << ", counting in: " << engine.isCountingIn() << ", recording: " << engine.isRecording() << "\n";
        run (2.0);
        engine.stop();
        juce::Thread::sleep (300);
        for (auto& c : t->clips) std::cout << "take placed at beat " << c->startBeat << ", length " << c->lengthSeconds << " s\n";
        if (t->clips.empty()) std::cout << "no take\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--endtest")
    {
        // 1) the transport stops by itself once the last clip's sound is gone; 2) a muted clip is silent;
        // 3) saves a small project with horns to look at: --endtest <out.renasound>
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache;
        rs::Project project (cache);
        project.bpm = 120;
        auto t = project.addTrack (rs::Track::Type::Instrument);
        auto c = project.addMidiClip (t->id, 0, 4);
        const int line[] { 58, 60, 62, 65, 67, 65, 62, 60 };
        for (int k = 0; k < 8; ++k) { rs::MidiNote n; n.pitch = line[k]; n.start = k * 0.5; n.length = 0.45; n.velocity = 0.85f; c->notes.push_back (n); }
        c->name = "Trombone line";
        rs::AudioEngine engine (project);
        juce::String e;
        if (auto slot = engine.createFx ("builtin:trombone", nullptr, e)) project.setInstrument (t->id, slot);
        const double sr = engine.getSampleRate();
        engine.setPositionBeats (0); engine.play();
        juce::AudioBuffer<float> live (2, 480);
        double stoppedAt = -1; int samples = 0, sinceTick = 0;
        while (samples < sr * 20)
        {
            live.clear();
            engine.audioDeviceIOCallbackWithContext (nullptr, 0, live.getArrayOfWritePointers(), 2, 480, {});
            samples += 480; sinceTick += 480;
            if (sinceTick >= (int) (0.05 * sr)) { sinceTick = 0; engine.updateClipPlayback(); }
            if (! engine.isPlaying()) { stoppedAt = samples / sr; break; }
        }
        std::cout << "clip ends at 2.0 s; the transport stopped at " << stoppedAt << " s (playhead at beat " << engine.getPositionBeats() << ")\n";
        // pressed play past the end: keeps going (nothing to wait for)
        engine.setPositionBeats (10); engine.play();
        for (int k = 0; k < 40; ++k) { engine.audioDeviceIOCallbackWithContext (nullptr, 0, live.getArrayOfWritePointers(), 2, 480, {}); if (k % 5 == 0) engine.updateClipPlayback(); }
        std::cout << "play pressed past the end: still playing = " << engine.isPlaying() << "\n";
        engine.stop();

        juce::AudioBuffer<float> out; juce::String err;
        engine.renderMix (out, 0, false, {}, err);
        std::cout << "unmuted render level: " << juce::Decibels::gainToDecibels (out.getRMSLevel (0, 0, out.getNumSamples())) << " dB\n";
        c->muted = true;
        engine.renderMix (out, 0, false, {}, err);
        std::cout << "muted render level: " << juce::Decibels::gainToDecibels (out.getRMSLevel (0, 0, juce::jmax (1, out.getNumSamples()))) << " dB\n";

        // a second clip and a sax track, for the screenshots
        auto c2 = project.addMidiClip (t->id, 6, 4);
        for (int k = 0; k < 8; ++k) { rs::MidiNote n; n.pitch = line[7 - k]; n.start = k * 0.5; n.length = 0.45; n.velocity = 0.8f; c2->notes.push_back (n); }
        c2->name = "Trombone answer";
        auto t2 = project.addTrack (rs::Track::Type::Instrument);
        if (auto slot = engine.createFx ("builtin:sax", nullptr, e)) project.setInstrument (t2->id, slot);
        auto c3 = project.addMidiClip (t2->id, 2, 8);
        for (int k = 0; k < 6; ++k) { rs::MidiNote n; n.pitch = 63 + (k % 3) * 2; n.start = k * 1.25; n.length = 1.0; n.velocity = 0.8f; c3->notes.push_back (n); }
        c3->name = "Sax";
        std::cout << "saved " << project.save (juce::File (argv[2])) << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--ribbonface")
    {
        // plays a progression in real time while drawing Ribbon's face, so the ribbons have history
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000;
        auto fx = rs::createBuiltinFx ("ribbon");
        fx->setPlayConfigDetails (2, 2, sr, 480); fx->prepareToPlay (sr, 480);
        if (argc > 3) for (auto& pr : rs::factoryPresets ("ribbon")) if (pr.name == juce::String (argv[3])) rs::applyFactoryPreset (*fx, pr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
        const std::vector<std::vector<int>> prog { { 55, 58, 62, 65 }, { 51, 58, 62, 67 }, { 48, 55, 62, 63, 70 }, { 50, 54, 60, 66, 69 }, { 55, 58, 62, 65 }, { 52, 56, 59, 63 } };
        juce::AudioBuffer<float> b (2, 480);
        const int blocksPerChord = 100;   // 1 s each
        juce::Image img;
        for (int blk = 0; blk < (int) prog.size() * blocksPerChord - 20; ++blk)
        {
            juce::MidiBuffer m;
            const int c = blk / blocksPerChord, inChord = blk % blocksPerChord;
            if (inChord == 0) { if (c > 0) for (int note : prog[(size_t) c - 1]) m.addEvent (juce::MidiMessage::noteOff (1, note), 0); for (int note : prog[(size_t) c]) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 1); }
            fx->processBlock (b, m);
            if (blk % 3 == 0) { img = ed->createComponentSnapshot (ed->getLocalBounds()); juce::Thread::sleep (29); }
        }
        juce::File f (argv[2]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--chords")
    {
        // a chord progression played legato: --chords <device id> <out.wav> [preset...] (each preset plays it in turn)
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000, beat = 0.5;
        const std::vector<std::vector<int>> prog { { 55, 58, 62, 65 }, { 51, 58, 62, 67 }, { 48, 55, 62, 63, 70 }, { 50, 54, 60, 66, 69 },
                                                   { 55, 58, 62, 65 }, { 52, 56, 59, 63 }, { 57, 61, 64, 68 }, { 50, 57, 62, 66 } };
        std::vector<juce::String> presets;
        for (int k = 4; k < argc; ++k) presets.push_back (argv[k]);
        if (presets.empty()) presets.push_back ({});
        const int len = (int) (sr * (prog.size() * 2 * beat + 2.5));
        juce::AudioBuffer<float> all (2, len * (int) presets.size()); all.clear();
        for (size_t pi = 0; pi < presets.size(); ++pi)
        {
            auto fx = rs::createBuiltinFx (argv[2]);
            fx->setPlayConfigDetails (2, 2, sr, 512); fx->prepareToPlay (sr, 512);
            for (auto& pr : rs::factoryPresets (argv[2])) if (pr.name == presets[pi]) rs::applyFactoryPreset (*fx, pr);
            juce::AudioBuffer<float> b (2, len); b.clear();
            for (int pos = 0; pos < len; pos += 512)
            {
                const int n = juce::jmin (512, len - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                juce::MidiBuffer m;
                for (size_t c = 0; c < prog.size(); ++c)
                {
                    const int on = (int) (c * 2 * beat * sr), off = (int) ((c + 1) * 2 * beat * sr) - 1;
                    for (int note : prog[c])
                    {
                        if (on >= pos && on < pos + n) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), on - pos);
                        if (off >= pos && off < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, note), off - pos);
                    }
                }
                fx->processBlock (view, m);
            }
            std::cout << (presets[pi].isEmpty() ? juce::String ("(default)") : presets[pi]) << " peak " << juce::Decibels::gainToDecibels (b.getMagnitude (0, len))
                      << " rms " << juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, len)) << "\n";
            for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) pi * len, b, c, 0, len);
        }
        juce::WavAudioFormat wav; juce::File f (argv[3]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--horn")
    {
        // a salsa-ish horn line in the instrument's range: --horn <id> <out.wav> [preset...] (each preset plays it in turn)
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000, beat = 60.0 / 100.0;
        struct N { double at, len; int note; float vel; };
        const std::vector<N> line { { 0, 0.45, 0, 0.9f }, { 0.5, 0.45, 2, 0.7f }, { 1, 0.45, 4, 0.8f }, { 1.5, 1.4, 7, 1.0f },
                                    { 3, 0.25, 9, 0.6f }, { 3.5, 0.25, 7, 0.6f }, { 4, 2.9, 4, 0.95f },
                                    { 7.5, 0.4, 2, 0.7f }, { 8, 0.4, 4, 0.75f }, { 8.5, 0.4, 5, 0.8f }, { 9, 0.4, 7, 0.85f }, { 9.5, 0.4, 9, 0.9f },
                                    { 10, 0.95, 12, 1.0f }, { 11, 0.2, 12, 0.5f }, { 11.5, 2.4, 11, 0.8f }, { 14, 1.8, 7, 0.45f } };
        const juce::String id (argv[2]);
        const int root = id == "trombone" ? 50 : id == "sax" ? 58 : 64;
        std::vector<juce::String> presets;
        for (int k = 4; k < argc; ++k) presets.push_back (argv[k]);
        if (presets.empty()) presets.push_back ({});
        const int len = (int) (sr * (16.5 * beat + 1.5));
        juce::AudioBuffer<float> all (2, len * (int) presets.size()); all.clear();
        for (size_t pi = 0; pi < presets.size(); ++pi)
        {
            auto fx = rs::createBuiltinFx (id);
            fx->setPlayConfigDetails (2, 2, sr, 512); fx->prepareToPlay (sr, 512);
            if (presets[pi].isNotEmpty())
            {
                bool found = false;
                for (auto& pr : rs::factoryPresets (id)) if (pr.name == presets[pi]) { rs::applyFactoryPreset (*fx, pr); found = true; }
                if (! found) std::cout << "no preset " << presets[pi] << "\n";
            }
            juce::AudioBuffer<float> b (2, 512);
            for (int pos = 0; pos < len; pos += 512)
            {
                juce::MidiBuffer m;
                for (auto& n : line)
                {
                    const int on = (int) (n.at * beat * sr), off = (int) ((n.at + n.len) * beat * sr);
                    if (on >= pos && on < pos + 512) m.addEvent (juce::MidiMessage::noteOn (1, root + n.note, n.vel), on - pos);
                    if (off >= pos && off < pos + 512) m.addEvent (juce::MidiMessage::noteOff (1, root + n.note), off - pos);
                }
                fx->processBlock (b, m);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) pi * len + pos, b, c, 0, juce::jmin (512, len - pos));
            }
            double e = 0; for (int i = 0; i < len; ++i) e += (double) all.getSample (0, (int) pi * len + i) * all.getSample (0, (int) pi * len + i);
            std::cout << (presets[pi].isEmpty() ? juce::String ("(default)") : presets[pi]) << ": rms " << juce::Decibels::gainToDecibels (std::sqrt (e / len)) << " dB, peak "
                      << juce::Decibels::gainToDecibels (all.getMagnitude ((int) pi * len, len)) << " dB\n";
        }
        juce::File out (argv[3]); out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (out.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--phrase")
    {
        // a low bass phrase (the end of the user's song "Voda"): --phrase <device id> <out.wav> [preset]
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000;
        const double on[] { 0.0, 0.125, 0.479, 0.966, 1.288, 1.766, 2.253, 2.575, 2.697, 3.061, 3.547, 3.672, 3.872, 3.994, 4.348, 4.839 };
        const int nt[] { 30, 30, 37, 30, 30, 37, 30, 30, 30, 37, 30, 30, 30, 30, 37, 25 };
        auto fx = rs::createBuiltinFx (argv[2]);
        fx->setPlayConfigDetails (2, 2, sr, 512); fx->prepareToPlay (sr, 512);
        if (argc > 4) for (auto& pr : rs::factoryPresets (argv[2])) if (pr.name == juce::String (argv[4])) rs::applyFactoryPreset (*fx, pr);
        const int len = (int) (sr * 6.5);
        juce::AudioBuffer<float> b (2, len); b.clear();
        for (int pos = 0; pos < len; pos += 512)
        {
            const int n = juce::jmin (512, len - pos);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
            juce::MidiBuffer m;
            for (int k = 0; k < 16; ++k)
            {
                const double next = k < 15 ? on[k + 1] : on[k] + 0.4;
                const int a0 = (int) (on[k] * sr), a1 = (int) ((juce::jmin (next - 0.02, on[k] + 0.3)) * sr);
                if (a0 >= pos && a0 < pos + n) m.addEvent (juce::MidiMessage::noteOn (1, nt[k], 0.8f), a0 - pos);
                if (a1 >= pos && a1 < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, nt[k]), a1 - pos);
            }
            fx->processBlock (view, m);
        }
        juce::WavAudioFormat wav; juce::File f (argv[3]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, len);
        std::cout << "peak " << juce::Decibels::gainToDecibels (b.getMagnitude (0, len)) << "\n";
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--nsdemo")
    {
        // Nightshift's club presets, each playing a little phrase that suits it (120 BPM)
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000, beat = 0.5;
        struct N { double at, len; int note; };
        const std::vector<N> chords { { 0, 3.8, 57 }, { 0, 3.8, 60 }, { 0, 3.8, 64 }, { 4, 3.8, 53 }, { 4, 3.8, 57 }, { 4, 3.8, 60 } };
        const std::vector<N> melody { { 0, 1, 69 }, { 1, 0.5, 72 }, { 1.5, 1.5, 76 }, { 3, 1, 74 }, { 4, 1.5, 72 }, { 5.5, 0.5, 71 }, { 6, 2, 69 } };
        std::vector<N> bass, plucks;
        for (int i = 0; i < 16; ++i) bass.push_back ({ i * 0.5, 0.35, (i < 8 ? 45 : 41) + ((i % 4) == 3 ? 12 : 0) });
        std::vector<N> line, hold { { 0, 3.9, 33 }, { 4, 3.9, 29 } };
        const int ln[] { 33, 33, 45, 33, 36, 33, 43, 31, 29, 29, 41, 29, 31, 29, 43, 31 };
        for (int i = 0; i < 16; ++i) line.push_back ({ i * 0.5, 0.3, ln[i] });
        const int pl[] { 69, 72, 76, 72, 74, 72, 69, 67 };
        for (int i = 0; i < 8; ++i) plucks.push_back ({ i * 1.0 + (i % 2) * 0.5, 0.4, pl[i] });
        std::vector<std::pair<juce::String, const std::vector<N>*>> plan {
            { "Anthem Supersaw", &chords }, { "Gated Chords", &chords }, { "Club Pluck", &plucks }, { "Rolling Bass Arp", &chords },
            { "Slide Lead", &melody }, { "Scoop Lead", &melody }, { "Clean Organ", &chords }, { "Wobble Pad", &chords },
            { "Noise Riser", &chords }, { "Rising Arp FX", &chords }, { "Sweep Bass", &bass }, { "Euphoria Arp", &chords }, { "Drifting Pan Pad", &chords } };
        if (argc > 3)
        {
            // just these presets: "Name" plays the chords, "Name@line" a bass line, "Name@hold" long low notes, "Name@melody"
            plan.clear();
            for (int k = 3; k < argc; ++k)
            {
                const juce::String arg (argv[k]);
                const auto pat = arg.fromLastOccurrenceOf ("@", false, false);
                const std::vector<N>* which = &chords;
                if (arg.contains ("@")) which = pat == "line" ? &line : pat == "hold" ? &hold : pat == "melody" ? &melody : pat == "bass" ? &bass : &chords;
                plan.push_back ({ arg.upToLastOccurrenceOf ("@", false, false).isEmpty() ? arg : (arg.contains ("@") ? arg.upToLastOccurrenceOf ("@", false, false) : arg), which });
            }
        }
        const int len = (int) (sr * 8 * beat + sr * 1.5);
        juce::AudioBuffer<float> all (2, len * (int) plan.size()); all.clear();
        auto list = rs::factoryPresets ("nightshift");
        for (size_t pi = 0; pi < plan.size(); ++pi)
        {
            auto fx = rs::createBuiltinFx ("nightshift");
            fx->setPlayConfigDetails (2, 2, sr, 512); fx->prepareToPlay (sr, 512);
            for (auto& pr : list) if (pr.name == plan[pi].first) rs::applyFactoryPreset (*fx, pr);
            juce::AudioBuffer<float> b (2, len);
            for (int pos = 0; pos < len; pos += 512)
            {
                const int n = juce::jmin (512, len - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                juce::MidiBuffer m;
                for (auto& e : *plan[pi].second)
                {
                    const int on = (int) (e.at * beat * sr), off = (int) ((e.at + e.len) * beat * sr);
                    if (on >= pos && on < pos + n) m.addEvent (juce::MidiMessage::noteOn (1, e.note, 0.85f), on - pos);
                    if (off >= pos && off < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, e.note), off - pos);
                }
                fx->processBlock (view, m);
            }
            std::cout << plan[pi].first << " peak " << juce::Decibels::gainToDecibels (b.getMagnitude (0, len)) << "\n";
            for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) pi * len, b, c, 0, len);
        }
        juce::WavAudioFormat wav; juce::File f (argv[2]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        return 0;
    }

    if (argc >= 4 && juce::String (argv[1]) == "--inst")
    {
        // every factory preset of an instrument: a chord, then a low note; levels and a WAV to listen to
        juce::ScopedJuceInitialiser_GUI gui;
        const juce::String instId (argv[2]);
        const double sr = 48000; const int len = (int) (sr * 2.5);
        auto list = rs::factoryPresets (instId);
        if (list.empty()) list.push_back ({ "Default", {} });
        juce::AudioBuffer<float> all (2, len * (int) list.size());
        all.clear();
        bool ok = true;
        for (size_t pi = 0; pi < list.size(); ++pi)
        {
            auto fx = rs::createBuiltinFx (instId);
            fx->setPlayConfigDetails (2, 2, sr, 512);
            fx->prepareToPlay (sr, 512);
            rs::applyFactoryPreset (*fx, list[pi]);
            juce::AudioBuffer<float> b (2, len);
            for (int pos = 0; pos < len; pos += 512)
            {
                const int n = juce::jmin (512, len - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                juce::MidiBuffer m;
                if (pos == 0) for (int note : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                const int offAt = (int) (sr * 1.0), lowAt = (int) (sr * 1.3), lowOff = (int) (sr * 2.0);
                if (offAt >= pos && offAt < pos + n) for (int note : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOff (1, note), offAt - pos);
                if (lowAt >= pos && lowAt < pos + n) m.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), lowAt - pos);
                if (lowOff >= pos && lowOff < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, 36), lowOff - pos);
                fx->processBlock (view, m);
            }
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) finite = finite && std::isfinite (b.getSample (c, k));
            const float peak = b.getMagnitude (0, len);
            std::cout << list[pi].name << ": peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB, held "
                      << juce::String (juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (sr * 0.3), (int) (sr * 0.5))), 1) << " dB rms" << (finite ? "" : " NOT FINITE") << "\n";
            ok &= finite && peak < 2.0f && peak > 0.01f;
            for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) pi * len, b, c, 0, len);
        }
        juce::WavAudioFormat wav;
        juce::File f (argv[3]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        return ok ? 0 : 1;
    }
    if (argc >= 3 && juce::String (argv[1]) == "--prism")
    {
        // every Prism preset: a chord, then a low note; levels and a WAV to listen to
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int len = (int) (sr * 2.5);
        const auto& list = rs::factoryPresets ("prism");
        juce::AudioBuffer<float> all (2, len * (int) list.size());
        all.clear();
        bool ok = true;
        for (size_t pi = 0; pi < list.size(); ++pi)
        {
            auto fx = rs::createBuiltinFx ("prism");
            fx->setPlayConfigDetails (2, 2, sr, 512);
            fx->prepareToPlay (sr, 512);
            rs::applyFactoryPreset (*fx, list[pi]);
            juce::AudioBuffer<float> b (2, len);
            for (int pos = 0; pos < len; pos += 512)
            {
                const int n = juce::jmin (512, len - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                juce::MidiBuffer m;
                if (pos == 0) for (int note : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                const int offAt = (int) (sr * 1.0), lowAt = (int) (sr * 1.3), lowOff = (int) (sr * 2.0);
                if (offAt >= pos && offAt < pos + n) for (int note : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOff (1, note), offAt - pos);
                if (lowAt >= pos && lowAt < pos + n) m.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), lowAt - pos);
                if (lowOff >= pos && lowOff < pos + n) m.addEvent (juce::MidiMessage::noteOff (1, 36), lowOff - pos);
                fx->processBlock (view, m);
            }
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < len; ++k) finite = finite && std::isfinite (b.getSample (c, k));
            const float peak = b.getMagnitude (0, len);
            std::cout << list[pi].name << ": peak " << juce::Decibels::gainToDecibels (peak) << " dB, held " << juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (sr * 0.3), (int) (sr * 0.5))) << " dB rms" << (finite ? "" : " NOT FINITE") << "\n";
            ok &= finite && peak < 2.0f && peak > 0.01f;
            for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) pi * len, b, c, 0, len);
        }
        juce::WavAudioFormat wav;
        juce::File f (argv[2]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        return ok ? 0 : 1;
    }
    if (argc >= 2 && juce::String (argv[1]) == "--checkpresets")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        juce::StringArray ids;
        for (auto& i : rs::getBuiltinFxList()) ids.add (i.id);
        for (auto id : { "synth", "organ", "epiano", "acid", "kick", "vocoder", "sampler", "multisampler", "prism", "twin", "nightshift", "sketch", "rave", "patchbay", "ribbon", "trombone", "trumpet", "mutedtrumpet", "sax" }) ids.add (id);
        int bad = 0, total = 0, none = 0;
        for (auto& id : ids)
        {
            auto fx = rs::createBuiltinFx (id);
            if (! fx) continue;
            const auto& list = rs::factoryPresets (id);
            if (list.empty()) { std::cout << "no presets: " << id << "\n"; ++none; }
            for (auto& pr : list)
            {
                ++total;
                for (auto& [pid, v] : pr.values)
                {
                    auto* r = dynamic_cast<juce::RangedAudioParameter*> (fx->state.getParameter (pid));
                    if (r == nullptr) { std::cout << id << " / " << pr.name << ": no parameter " << pid << "\n"; ++bad; continue; }
                    auto rg = r->getNormalisableRange();
                    if (v < rg.start - 1e-4f || v > rg.end + 1e-4f) { std::cout << id << " / " << pr.name << ": " << pid << "=" << v << " out of " << rg.start << ".." << rg.end << "\n"; ++bad; }
                }
            }
        }
        std::cout << total << " presets, " << bad << " problems, " << none << " devices without presets\n";
        return bad == 0 ? 0 : 1;
    }
    if (argc >= 2 && juce::String (argv[1]) == "--params")
    {
        // every built-in device's parameters, for writing presets
        juce::ScopedJuceInitialiser_GUI gui;
        juce::StringArray ids;
        for (auto& i : rs::getBuiltinFxList()) ids.add (i.id);
        for (auto id : { "synth", "organ", "epiano", "acid", "kick", "vocoder", "sampler", "multisampler", "prism", "twin", "nightshift", "sketch", "rave", "patchbay" }) ids.add (id);
        for (auto& id : ids)
        {
            auto fx = rs::createBuiltinFx (id);
            if (! fx) continue;
            std::cout << id << " (" << (int) rs::factoryPresets (id).size() << " presets):";
            for (auto* p : fx->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    std::cout << " " << r->getParameterID();
                    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (r)) std::cout << "[" << c->choices.joinIntoString ("|") << "]=" << c->getIndex();
                    else { auto rg = r->getNormalisableRange(); std::cout << "(" << rg.start << ".." << rg.end << "=" << r->convertFrom0to1 (r->getDefaultValue()) << ")"; }
                }
            std::cout << "\n";
        }
        return 0;
    }
    if (argc >= 4 && juce::String (argv[1]) == "--sfzdemo")
    {
        // a short piece on an SFZ instrument: arpeggios over the whole range, chords, the sustain pedal
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        auto fx = rs::createMultiSampler();
        fx->setPlayConfigDetails (2, 2, sr, block);
        fx->prepareToPlay (sr, block);
        juce::String err;
        if (! rs::multiSamplerLoadNow (fx.get(), juce::File (argv[2]), err)) { std::cout << "load failed: " << err << "\n"; return 1; }
        struct Ev { double t; juce::MidiMessage m; };
        std::vector<Ev> ev;
        const double beat = 60.0 / 96.0;
        double t = 0.2;
        auto note = [&] (int n, double at, double len, float v) { ev.push_back ({ at, juce::MidiMessage::noteOn (1, n, v) }); ev.push_back ({ at + len, juce::MidiMessage::noteOff (1, n) }); };
        // C major arpeggios rising through the range, staccato then legato
        for (int oct = 0; oct < 6; ++oct)
            for (int k : { 0, 4, 7 }) { note (24 + oct * 12 + k, t, beat * 0.45, 0.75f); t += beat * 0.5; }
        t += beat;
        // a chord progression with the pedal: C  Am  F  G  C
        const std::vector<std::vector<int>> chords { { 48, 60, 64, 67, 72 }, { 45, 57, 60, 64, 69 }, { 41, 57, 60, 65, 69 }, { 43, 55, 59, 62, 67 }, { 36, 48, 55, 60, 64, 72 } };
        for (size_t c = 0; c < chords.size(); ++c)
        {
            ev.push_back ({ t - 0.02, juce::MidiMessage::controllerEvent (1, 64, 0) });
            ev.push_back ({ t + 0.05, juce::MidiMessage::controllerEvent (1, 64, 127) });
            for (size_t i = 0; i < chords[c].size(); ++i) note (chords[c][i], t + i * 0.012, beat * 1.5, c == 4 ? 0.85f : 0.65f);
            t += c == 4 ? beat * 8 : beat * 2;
        }
        ev.push_back ({ t, juce::MidiMessage::controllerEvent (1, 64, 0) });
        const int len = (int) ((t + 1.0) * sr);
        juce::AudioBuffer<float> out (2, len);
        out.clear();
        std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.t < b.t; });
        size_t e = 0;
        for (int pos = 0; pos < len; pos += block)
        {
            const int n = juce::jmin (block, len - pos);
            juce::MidiBuffer m;
            while (e < ev.size() && (int) (ev[e].t * sr) < pos + n) { m.addEvent (ev[e].m, juce::jmax (0, (int) (ev[e].t * sr) - pos)); ++e; }
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
            fx->processBlock (view, m);
        }
        std::cout << "peak " << out.getMagnitude (0, len) << "\n";
        juce::WavAudioFormat wav;
        juce::File f (argv[3]); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer (out, 0, len);
        return 0;
    }
    if (argc >= 3 && juce::String (argv[1]) == "--msamp")
    {
        // the Multi Sampler on a real folder (argv[2]), then on a made-up SFZ
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        bool ok = true;
        auto freqOf = [&] (const juce::AudioBuffer<float>& b, int from, int to)
        {
            int crossings = 0; double first = -1, last = 0;
            juce::AudioBuffer<float> m (1, to - from);
            for (int i = from; i < to; ++i) m.setSample (0, i - from, b.getSample (0, i) + b.getSample (1, i));
            // a gentle low-pass so harmonics don't add crossings
            float lp = 0; for (int i = 0; i < m.getNumSamples(); ++i) { lp += 0.08f * (m.getSample (0, i) - lp); m.setSample (0, i, lp); }
            for (int i = 1; i < m.getNumSamples(); ++i)
                if (m.getSample (0, i - 1) <= 0 && m.getSample (0, i) > 0)
                {
                    const double t = i - 1 + m.getSample (0, i - 1) / (m.getSample (0, i - 1) - m.getSample (0, i));
                    if (first < 0) first = t; else ++crossings;
                    last = t;
                }
            return crossings > 0 ? sr * crossings / (last - first) : 0.0;
        };
        auto fx = rs::createMultiSampler();
        fx->setPlayConfigDetails (2, 2, sr, block);
        fx->prepareToPlay (sr, block);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        juce::String loadErr;
        if (! rs::multiSamplerLoadNow (fx.get(), juce::File (argv[2]), loadErr)) { std::cout << "load failed: " << loadErr << "\n"; return 1; }
        auto in = rs::multiSamplerInstrument (fx.get());
        if (in == nullptr) { std::cout << "load failed\n"; return 1; }
        std::cout << "loaded \"" << in->name << "\" in " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s: " << in->samples << " sounds, "
                  << in->zones.size() << " zones, " << in->velocityLayers << " layers, " << in->roundRobins << " round robins, " << in->bytes / (1024 * 1024) << " MB, octave correction " << in->octaveCorrection << "\n";
        for (int a = 0; a < in->articulations.size(); ++a)
        {
            int zones = 0, lo = 127, hi = 0, rel = 0;
            for (auto& z : in->zones) if (z.articulation == a) { ++zones; lo = juce::jmin (lo, z.loKey); hi = juce::jmax (hi, z.hiKey); rel += z.release; }
            std::cout << "  artic " << a << " \"" << in->articulations[a] << "\" zones " << zones << " (release " << rel << ") keys " << lo << "-" << hi
                      << " keyswitch " << (a < (int) in->keyswitches.size() ? in->keyswitches[(size_t) a] : -1) << "\n";
        }
        auto play = [&] (std::vector<std::tuple<double, int, float, bool>> events, double seconds)
        {
            juce::AudioBuffer<float> out (2, (int) (sr * seconds));
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                juce::MidiBuffer m;
                for (auto& [t, note, vel, on] : events)
                {
                    const int at = (int) (t * sr);
                    if (at >= pos && at < pos + len) m.addEvent (on ? juce::MidiMessage::noteOn (1, note, vel) : juce::MidiMessage::noteOff (1, note), at - pos);
                }
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                fx->processBlock (view, m);
            }
            return out;
        };
        auto* rsFx = dynamic_cast<rs::BuiltinFx*> (fx.get());
        auto zoneNow = [&] { for (auto& v : rsFx->getParameters()) juce::ignoreUnused (v); return 0; };
        juce::ignoreUnused (zoneNow);
        // 1) A3 (57) mf: the right pitch
        {
            auto out = play ({ { 0.0, 57, 0.6f, true }, { 1.0, 57, 0.6f, false } }, 1.6);
            auto pitchOf = [&] (const juce::AudioBuffer<float>& b) { juce::AudioBuffer<float> seg (2, (int) (sr * 0.9)); for (int c = 0; c < 2; ++c) seg.copyFrom (c, 0, b, c, 0, seg.getNumSamples()); return rs::msamp::detectPitchHz (seg, sr); };
            const double f = pitchOf (out);
            std::cout << "A3 plays at " << f << " Hz (220 expected), peak " << out.getMagnitude (0, out.getNumSamples()) << "\n";
            ok = ok && std::abs (1200 * std::log2 (f / 220.0)) < 30;
            // between two sampled notes: a note one semitone up is transposed
            auto out2 = play ({ { 0.0, 58, 0.6f, true }, { 1.0, 58, 0.6f, false } }, 1.6);
            const double f2 = pitchOf (out2);
            std::cout << "A#3 plays at " << f2 << " Hz (233.1 expected)\n";
            ok = ok && std::abs (1200 * std::log2 (f2 / 233.08)) < 30;
        }
        // 2) round robins: the same note again uses the next take; soft and loud use different layers
        {
            auto startNote = [&] (int note, float vel)
            {
                juce::AudioBuffer<float> b (2, block);
                juce::MidiBuffer none;
                for (int r = 0; r < 300; ++r) { juce::MidiBuffer m; if (r == 0) m.addEvent (juce::MidiMessage::allSoundOff (1), 0); fx->processBlock (b, r == 0 ? m : none); }
                juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, note, vel), 0);
                fx->processBlock (b, m);
                auto z = rs::multiSamplerSoundingZones (fx.get());
                juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, note), 0);
                fx->processBlock (b, off);
                return z.empty() ? juce::String ("(none)") : in->zones[(size_t) z.back()].name;
            };
            juce::StringArray takes;
            for (int k = 0; k < 4; ++k) takes.add (startNote (57, 0.6f));
            std::cout << "A3 four times: " << takes.joinIntoString (" | ") << "\n";
            ok = ok && takes[0] != takes[1] && takes[0] == takes[2];
            const auto soft = startNote (57, 0.15f), loud = startNote (57, 1.0f);
            std::cout << "soft: " << soft << "   loud: " << loud << "\n";
            ok = ok && soft != loud;
        }
        // 3) release sounds and keyswitches: play, let go, a release sound follows
        {
            auto out = play ({ { 0.0, 57, 0.7f, true }, { 0.5, 57, 0.7f, false } }, 1.5);
            const float after = out.getRMSLevel (0, (int) (sr * 0.7), (int) (sr * 0.5));
            std::cout << "after letting go: " << juce::Decibels::gainToDecibels (after) << " dB rms (release sounds)\n";
            for (int a = 0; a < in->articulations.size(); ++a)
            {
                const int ks = in->keyswitches[(size_t) a];
                if (ks < 0) continue;
                auto o = play ({ { 0.0, ks, 0.8f, true }, { 0.01, ks, 0.8f, false }, { 0.05, 57, 0.7f, true }, { 0.8, 57, 0.7f, false } }, 1.2);
                std::cout << "  keyswitch " << ks << " -> artic " << rsFx->param ("artic") << " (" << in->articulations[a] << "): " << juce::Decibels::gainToDecibels (o.getRMSLevel (0, 0, o.getNumSamples())) << " dB\n";
                ok = ok && (int) rsFx->param ("artic") == a;
            }
        }
        // 4) a little phrase for listening: sustain melody, then spiccato, then pizzicato
        {
            auto setArt = [&] (const juce::String& name) { for (int a = 0; a < in->articulations.size(); ++a) if (in->articulations[a].startsWithIgnoreCase (name)) { auto* p = rsFx->state.getParameter ("artic"); p->setValueNotifyingHost (p->convertTo0to1 ((float) a)); return; } };
            juce::AudioBuffer<float> all (2, (int) (sr * 14)); all.clear();
            int at = 0;
            auto append = [&] (const juce::AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) all.copyFrom (c, at, b, c, 0, juce::jmin (b.getNumSamples(), all.getNumSamples() - at)); at += b.getNumSamples(); };
            setArt ("Sustain");
            const int mel[] { 62, 66, 69, 74, 73, 69, 71, 66 };
            std::vector<std::tuple<double, int, float, bool>> ev;
            for (int k = 0; k < 8; ++k) { ev.push_back ({ k * 0.55, mel[k], 0.45f + 0.06f * k, true }); ev.push_back ({ k * 0.55 + 0.5, mel[k], 0.5f, false }); }
            append (play (ev, 5.2));
            setArt ("Spicc");
            ev.clear();
            for (int k = 0; k < 16; ++k) { const int nn = mel[k % 8]; ev.push_back ({ k * 0.17, nn, 0.7f, true }); ev.push_back ({ k * 0.17 + 0.12, nn, 0.7f, false }); }
            append (play (ev, 3.6));
            setArt ("Pizz");
            ev.clear();
            for (int k = 0; k < 8; ++k) { ev.push_back ({ k * 0.3, mel[k] - 5, 0.8f, true }); ev.push_back ({ k * 0.3 + 0.2, mel[k] - 5, 0.8f, false }); }
            append (play (ev, 3.6));
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < all.getNumSamples(); ++i) finite = finite && std::isfinite (all.getSample (c, i));
            const float pk = all.getMagnitude (0, all.getNumSamples());
            if (pk > 0) all.applyGain (0.7f / pk);
            juce::String err;
            if (argc > 3) rs::exporter::write (all, sr, {}, {}, juce::File (argv[3]), err);
            std::cout << "phrase rendered, peak before normalising " << pk << (finite ? "" : " NON-FINITE") << "\n";
            ok = ok && finite;
        }
        if (argc > 4)   // a picture of the panel with notes held
        {
            if (auto* p = rsFx->state.getParameter ("artic")) p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
            std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
            juce::MidiBuffer m;
            for (auto [nn, vv] : { std::pair { 62, 0.9f }, { 69, 0.5f }, { 74, 0.2f } }) m.addEvent (juce::MidiMessage::noteOn (1, nn, vv), 0);
            juce::AudioBuffer<float> b (2, block);
            fx->processBlock (b, m);
            for (int f = 0; f < 10; ++f) { juce::MidiBuffer none; fx->processBlock (b, none); ed->createComponentSnapshot (ed->getLocalBounds()); juce::Thread::sleep (40); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File pf (argv[4]); pf.deleteFile();
            juce::FileOutputStream os (pf);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        // 5) SFZ: keyswitched articulations, round robins (seq), a release trigger, a loop, #define
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-sfz-test");
            dir.deleteRecursively();
            dir.getChildFile ("samples").createDirectory();
            auto tone = [&] (const juce::String& name, double hz, double secs, float amp)
            {
                juce::AudioBuffer<float> b (1, (int) (sr * secs));
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr));
                juce::WavAudioFormat wav;
                auto f = dir.getChildFile ("samples").getChildFile (name);
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.release(), sr, 1, 24, {}, 0));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            tone ("c4_a.wav", 261.63, 1.0, 0.5f); tone ("c4_b.wav", 261.63, 1.0, 0.25f);
            tone ("g4.wav", 392.0, 1.0, 0.5f); tone ("stac_c4.wav", 261.63, 0.15, 0.5f); tone ("rel.wav", 1000.0, 0.2, 0.3f);
            dir.getChildFile ("test.sfz").replaceWithText (
                "// a test instrument\n#define $LOWKEY c3\n<control> default_path=samples/\n"
                "<global> ampeg_release=0.25\n"
                "<group> sw_last=c1 sw_label=Long\n"
                "<region> sample=c4_a.wav lokey=$LOWKEY hikey=e4 pitch_keycenter=c4 seq_length=2 seq_position=1 loop_mode=loop_continuous loop_start=1000 loop_end=10175\n"
                "<region> sample=c4_b.wav lokey=$LOWKEY hikey=e4 pitch_keycenter=c4 seq_length=2 seq_position=2\n"
                "<region> sample=g4.wav lokey=f4 hikey=b5 pitch_keycenter=67\n"
                "<region> sample=rel.wav lokey=c3 hikey=b5 trigger=release volume=-6\n"
                "<group> sw_last=d1 sw_label=Short\n"
                "<region> sample=stac_c4.wav lokey=c3 hikey=b5 pitch_keycenter=c4\n");
            auto sfx = rs::createMultiSampler();
            sfx->setPlayConfigDetails (2, 2, sr, block);
            sfx->prepareToPlay (sr, block);
            juce::String e;
            const bool loaded = rs::multiSamplerLoadNow (sfx.get(), dir.getChildFile ("test.sfz"), e);
            auto sin = rs::multiSamplerInstrument (sfx.get());
            if (! loaded || sin == nullptr) { std::cout << "sfz load failed: " << e << "\n"; ok = false; }
            else
            {
                std::cout << "sfz: " << sin->zones.size() << " zones, articulations " << sin->articulations.joinIntoString (", ") << ", keyswitches " << sin->keyswitches[0] << " " << sin->keyswitches[1]
                          << ", round robins " << sin->roundRobins << ", release " << dynamic_cast<rs::BuiltinFx*> (sfx.get())->param ("release") << " ms\n";
                ok = ok && sin->zones.size() == 5 && sin->articulations.size() == 2 && sin->keyswitches[0] == 24 && sin->keyswitches[1] == 26 && sin->roundRobins == 2;
                // held for 2 s: the looping take keeps sounding past its 1 s length, the other one stops
                auto holdNote = [&] (int note)
                {
                    juce::AudioBuffer<float> out (2, (int) (sr * 2.0));
                    for (int pos = 0; pos < out.getNumSamples(); pos += block)
                    {
                        juce::MidiBuffer m;
                        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
                        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, juce::jmin (block, out.getNumSamples() - pos));
                        sfx->processBlock (view, m);
                    }
                    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, note), 0);
                    juce::AudioBuffer<float> tail (2, (int) (sr * 1.0));
                    juce::MidiBuffer none;
                    for (int pos = 0; pos < tail.getNumSamples(); pos += block) { juce::AudioBuffer<float> view (tail.getArrayOfWritePointers(), 2, pos, juce::jmin (block, tail.getNumSamples() - pos)); sfx->processBlock (view, pos == 0 ? off : none); }
                    return std::make_pair (out.getRMSLevel (0, (int) (sr * 1.3), (int) (sr * 0.5)), rs::msamp::detectPitchHz (tail, sr));
                };
                const auto first = holdNote (60), second = holdNote (60);
                std::cout << "  take 1 (loops) after 1.3 s: " << juce::Decibels::gainToDecibels (first.first) << " dB, take 2 (no loop): " << juce::Decibels::gainToDecibels (second.first, -120.0f) << " dB; release sound at " << second.second << " Hz\n";
                ok = ok && first.first > 0.05f && second.first < 0.001f && std::abs (second.second - 1000) < 20;
                // keyswitch to "Short": a 0.15 s note
                juce::AudioBuffer<float> b (2, (int) (sr * 0.6));
                for (int pos = 0; pos < b.getNumSamples(); pos += block)
                {
                    juce::MidiBuffer m;
                    if (pos == 0) { m.addEvent (juce::MidiMessage::noteOn (1, 26, 0.9f), 0); m.addEvent (juce::MidiMessage::noteOn (1, 62, 0.9f), 10); }
                    juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                    sfx->processBlock (view, m);
                }
                const float early = b.getRMSLevel (0, 0, (int) (sr * 0.1)), late = b.getRMSLevel (0, (int) (sr * 0.3), (int) (sr * 0.2));
                std::cout << "  keyswitch d1 -> " << sin->articulations[(int) dynamic_cast<rs::BuiltinFx*> (sfx.get())->param ("artic")] << ": " << juce::Decibels::gainToDecibels (early) << " dB then " << juce::Decibels::gainToDecibels (late, -120.0f) << " dB\n";
                ok = ok && early > 0.05f && late < 0.001f;
            }
            dir.deleteRecursively();
        }
        std::cout << (ok ? "MSAMP OK\n" : "MSAMP FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--sf2")
    {
        // the Multi Sampler with a General MIDI SoundFont (argv[2]); argv[3] = a small synth bank; argv[4] = demo wav; argv[5] = picture
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        bool ok = true;
        auto fx = rs::createMultiSampler();
        fx->setPlayConfigDetails (2, 2, sr, block);
        fx->prepareToPlay (sr, block);
        struct Ev { double t; int note; float vel; bool on; };
        auto play = [&] (std::vector<Ev> ev, double secs)
        {
            juce::AudioBuffer<float> out (2, (int) (sr * secs));
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                juce::MidiBuffer m;
                for (auto& e : ev) { const int at = (int) (e.t * sr); if (at >= pos && at < pos + len) m.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, e.vel) : juce::MidiMessage::noteOff (1, e.note), at - pos); }
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                fx->processBlock (view, m);
            }
            return out;
        };
        auto seg = [&] (const juce::AudioBuffer<float>& b, double from, double len) { juce::AudioBuffer<float> x (2, (int) (sr * len)); for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, b, c, (int) (sr * from), x.getNumSamples()); return x; };
        auto rms = [&] (const juce::AudioBuffer<float>& b, double from, double len) { return juce::jmax (b.getRMSLevel (0, (int) (sr * from), (int) (sr * len)), b.getRMSLevel (1, (int) (sr * from), (int) (sr * len))); };
        auto loadPreset = [&] (const juce::File& f, const juce::String& prefix) -> int
        {
            juce::String e;
            if (! rs::multiSamplerLoadNow (fx.get(), f, e, 0)) { std::cout << "load failed: " << e << "\n"; return -1; }
            auto in = rs::multiSamplerInstrument (fx.get());
            for (int i = 0; i < in->sf2Presets.size(); ++i) if (in->sf2Presets[i].startsWith (prefix)) { rs::multiSamplerLoadNow (fx.get(), f, e, i); return i; }
            return -1;
        };
        const juce::File gm (argv[2]);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int piano = loadPreset (gm, "000:000");
        auto in = rs::multiSamplerInstrument (fx.get());
        if (in == nullptr) return 1;
        std::cout << "GM bank: " << in->sf2Presets.size() << " presets, first \"" << in->sf2Presets[0] << "\"; piano preset " << piano << " \"" << in->name << "\" " << in->zones.size()
                  << " zones, " << in->velocityLayers << " layers, " << in->bytes / (1024 * 1024) << " MB, in " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s\n";
        {
            auto soft = play ({ { 0.0, 60, 0.3f, true }, { 1.5, 60, 0.3f, false } }, 2.0);
            auto hard = play ({ { 0.0, 60, 1.0f, true }, { 1.5, 60, 1.0f, false } }, 2.0);
            const double f = rs::msamp::detectPitchHz (seg (hard, 0.1, 0.6), sr);
            std::cout << "piano C4: " << f << " Hz, soft " << juce::Decibels::gainToDecibels (rms (soft, 0.02, 0.3)) << " dB, hard " << juce::Decibels::gainToDecibels (rms (hard, 0.02, 0.3)) << " dB, after release " << juce::Decibels::gainToDecibels (rms (hard, 1.9, 0.1), -120.0f) << " dB\n";
            ok = ok && std::abs (1200 * std::log2 (f / 261.63)) < 15 && rms (hard, 0.02, 0.3) > rms (soft, 0.02, 0.3) * 1.5 && rms (hard, 1.9, 0.1) < rms (hard, 1.4, 0.1) * 0.7f;
            auto a4 = play ({ { 0.0, 69, 0.8f, true }, { 1.0, 69, 0.8f, false } }, 1.3);
            const double fa = rs::msamp::detectPitchHz (seg (a4, 0.1, 0.6), sr);
            std::cout << "piano A4: " << fa << " Hz\n";
            ok = ok && std::abs (1200 * std::log2 (fa / 440.0)) < 15;
        }
        {
            const int strings = loadPreset (gm, "000:048");
            auto in2 = rs::multiSamplerInstrument (fx.get());
            auto held = play ({ { 0.0, 64, 0.8f, true }, { 5.5, 64, 0.8f, false } }, 6.5);
            int shortest = 1 << 30; bool looped = false;
            for (auto& z : in2->zones) { shortest = juce::jmin (shortest, z.sample->buffer.getNumSamples()); looped = looped || z.loopEnd > 0; }
            std::cout << "strings (" << strings << " \"" << in2->name << "\"): loops " << looped << ", still sounding at 5 s: " << juce::Decibels::gainToDecibels (rms (held, 5.0, 0.4)) << " dB; release envelope " << fx->state.getParameter ("release")->getCurrentValueAsText() << "\n";
            ok = ok && looped && rms (held, 5.0, 0.4) > 0.01f;
        }
        {
            const int drums = loadPreset (gm, "128:000");
            auto in3 = rs::multiSamplerInstrument (fx.get());
            auto d = play ({ { 0.0, 36, 1.0f, true }, { 0.1, 36, 1.0f, false }, { 0.5, 38, 1.0f, true }, { 0.6, 38, 1.0f, false }, { 1.0, 42, 1.0f, true }, { 1.1, 42, 1.0f, false } }, 1.5);
            std::cout << "drums (" << drums << " \"" << in3->name << "\", " << in3->zones.size() << " zones): kick " << juce::Decibels::gainToDecibels (rms (d, 0.0, 0.2)) << " dB, snare " << juce::Decibels::gainToDecibels (rms (d, 0.5, 0.2)) << " dB, hat " << juce::Decibels::gainToDecibels (rms (d, 1.0, 0.1)) << " dB\n";
            ok = ok && drums >= 0 && rms (d, 0.0, 0.2) > 0.02f && rms (d, 0.5, 0.2) > 0.02f && rms (d, 1.0, 0.1) > 0.005f;
        }
        if (argc > 3)
        {
            const juce::File small (argv[3]);
            juce::String e;
            const bool loadedSmall = rs::multiSamplerLoadNow (fx.get(), small, e, 0);
            if (! loadedSmall) std::cout << "small bank preset 0: " << e << "\n";
            auto in4 = rs::multiSamplerInstrument (fx.get());
            int playable = 0;
            int failed = 0;
            for (int i = 0; in4 && i < in4->sf2Presets.size(); ++i)
            {
                if (! rs::multiSamplerLoadNow (fx.get(), small, e, i)) { if (failed++ < 3) std::cout << "  preset " << i << ": " << e << "\n"; continue; }
                auto o = play ({ { 0.0, 60, 0.8f, true }, { 0.5, 60, 0.8f, false } }, 0.8);
                bool fin = true; for (int c = 0; c < 2; ++c) for (int k = 0; k < o.getNumSamples(); ++k) fin = fin && std::isfinite (o.getSample (c, k));
                if (fin && rms (o, 0.0, 0.5) > 0.001f) ++playable;
                ok = ok && fin;
            }
            std::cout << "small bank: " << (in4 ? in4->sf2Presets.size() : 0) << " presets, " << playable << " sound\n";
        }
        if (argc > 4)
        {
            // a little demo: piano chords, strings and drums
            juce::AudioBuffer<float> mix (2, (int) (sr * 8)); mix.clear();
            auto addPart = [&] (const juce::String& prefix, std::vector<Ev> ev, float gain)
            {
                loadPreset (gm, prefix);
                auto o = play (ev, 8.0);
                for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, o, c, 0, o.getNumSamples(), gain);
            };
            std::vector<Ev> pianoEv, strEv, drumEv;
            const int chords[4][4] { { 48, 60, 64, 67 }, { 45, 57, 60, 64 }, { 41, 57, 60, 65 }, { 43, 55, 59, 62 } };
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    for (int k = 0; k < 4; ++k) { const double t = c * 2.0 + r * 0.5; pianoEv.push_back ({ t, chords[c][k] + (k == 0 ? 0 : 12), 0.55f + 0.1f * (r == 0), true }); pianoEv.push_back ({ t + 0.45, chords[c][k] + (k == 0 ? 0 : 12), 0.5f, false }); }
            for (int c = 0; c < 4; ++c) for (int k = 1; k < 4; ++k) { strEv.push_back ({ c * 2.0, chords[c][k], 0.6f, true }); strEv.push_back ({ c * 2.0 + 1.95, chords[c][k], 0.6f, false }); }
            for (int b = 0; b < 16; ++b)
            {
                const double t = b * 0.5;
                drumEv.push_back ({ t, b % 2 == 0 ? 36 : 38, 0.9f, true }); drumEv.push_back ({ t + 0.1, b % 2 == 0 ? 36 : 38, 0.9f, false });
                drumEv.push_back ({ t, 42, 0.6f, true }); drumEv.push_back ({ t + 0.05, 42, 0.6f, false });
                drumEv.push_back ({ t + 0.25, 42, 0.45f, true }); drumEv.push_back ({ t + 0.3, 42, 0.45f, false });
            }
            addPart ("000:000", pianoEv, 0.8f);
            addPart ("000:048", strEv, 0.5f);
            addPart ("128:000", drumEv, 0.7f);
            const float pk = mix.getMagnitude (0, mix.getNumSamples());
            if (pk > 0) mix.applyGain (0.8f / pk);
            juce::String err;
            rs::exporter::write (mix, sr, {}, {}, juce::File (argv[4]), err);
            std::cout << "demo written\n";
        }
        if (argc > 5)
        {
            loadPreset (gm, "000:000");
            std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
            juce::MidiBuffer m;
            for (int nn : { 48, 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, nn, (uint8_t) 100), 0);
            juce::AudioBuffer<float> b (2, block);
            fx->processBlock (b, m);
            for (int f = 0; f < 5; ++f) { juce::MidiBuffer none; fx->processBlock (b, none); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File pf (argv[5]); pf.deleteFile();
            juce::FileOutputStream os (pf);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        std::cout << (ok ? "SF2 OK\n" : "SF2 FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--keysdemo")
    {
        // short listening demos of the Organ, Electric Piano and Acid Bass (into the folder argv[2])
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        const juce::File dir (argv[2]); dir.createDirectory();
        auto setP = [] (rs::BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        struct Ev { double t; juce::MidiMessage m; };
        auto render = [&] (rs::BuiltinFx& fx, std::vector<Ev> ev, double secs, juce::AudioPlayHead* head = nullptr, rs::BuiltinFx* after = nullptr)
        {
            juce::AudioBuffer<float> out (2, (int) (sr * secs));
            out.clear();
            fx.setPlayConfigDetails (2, 2, sr, block); fx.prepareToPlay (sr, block);
            if (after) { after->setPlayConfigDetails (2, 2, sr, block); after->prepareToPlay (sr, block); }
            fx.setPlayHead (head);
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                juce::MidiBuffer m;
                for (auto& e : ev) { const int at = (int) (e.t * sr); if (at >= pos && at < pos + len) m.addEvent (e.m, at - pos); }
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                if (head) static_cast<void> (0);
                fx.processBlock (view, m);
                if (after) { juce::MidiBuffer none; after->processBlock (view, none); }
            }
            fx.setPlayHead (nullptr);
            const float pk = out.getMagnitude (0, out.getNumSamples());
            if (pk > 0) out.applyGain (0.8f / pk);
            return out;
        };
        auto save = [&] (const juce::AudioBuffer<float>& b, const char* name) { juce::String e; rs::exporter::write (b, sr, {}, {}, dir.getChildFile (name), e); };
        auto on = [] (double t, int n, int v) { return Ev { t, juce::MidiMessage::noteOn (1, n, (uint8_t) v) }; };
        auto off = [] (double t, int n) { return Ev { t, juce::MidiMessage::noteOff (1, n) }; };
        {
            // organ: a gospel-ish phrase, the rotary speeding up half way (mod wheel)
            auto org = rs::createOrgan();
            static_cast<rs::BuiltinFx&> (*org);
            for (int i = 0; i < 9; ++i) setP (*org, (juce::String ("db") + juce::String (i + 1)).toRawUTF8(), (float) ("888600000"[i] - '0'));
            std::vector<Ev> ev;
            const int chords[4][4] { { 48, 60, 64, 67 }, { 53, 60, 65, 69 }, { 55, 62, 67, 71 }, { 48, 60, 64, 72 } };
            for (int c = 0; c < 4; ++c) for (int k = 0; k < 4; ++k) { ev.push_back (on (c * 1.5, chords[c][k], 100)); ev.push_back (off (c * 1.5 + 1.4, chords[c][k])); }
            const int run[] { 72, 74, 76, 79, 81, 79, 76, 74, 72 };
            for (int k = 0; k < 9; ++k) { ev.push_back (on (6.0 + k * 0.15, run[k], 100)); ev.push_back (off (6.0 + k * 0.15 + 0.12, run[k])); }
            ev.push_back (on (7.5, 48, 100)); ev.push_back (on (7.5, 60, 100)); ev.push_back (on (7.5, 64, 100)); ev.push_back (on (7.5, 67, 100)); ev.push_back (on (7.5, 72, 100));
            ev.push_back ({ 3.0, juce::MidiMessage::controllerEvent (1, 1, 127) });
            for (int nn : { 48, 60, 64, 67, 72 }) ev.push_back (off (10.0, nn));
            save (render (*org, ev, 11.0), "organ.wav");
        }
        {
            // electric piano: soft then hard chords, with the shimmer reverb behind
            auto ep = rs::createEPiano();
            auto rev = rs::createShimmer();
            setP (*rev, "mix", 22); setP (*rev, "shimmer", 30);
            std::vector<Ev> ev;
            const int chords[4][4] { { 50, 60, 65, 69 }, { 55, 59, 65, 69 }, { 48, 59, 64, 67 }, { 45, 57, 64, 67 } };
            for (int c = 0; c < 4; ++c) for (int k = 0; k < 4; ++k) { ev.push_back (on (c * 1.6 + k * 0.02, chords[c][k], 45 + 25 * (c % 2))); ev.push_back (off (c * 1.6 + 1.5, chords[c][k])); }
            const int mel[] { 72, 74, 76, 77, 76, 72, 74, 69 };
            for (int k = 0; k < 8; ++k) { ev.push_back (on (6.4 + k * 0.3, mel[k], 115)); ev.push_back (off (6.4 + k * 0.3 + 0.25, mel[k])); }
            save (render (*ep, ev, 10.0, nullptr, rev.get()), "epiano.wav");
        }
        {
            // acid bass: its own pattern, 4 bars at 128 bpm, the filter opening up
            struct Head : juce::AudioPlayHead
            {
                double ppq = 0;
                juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (128.0); p.setPpqPosition (ppq); p.setIsPlaying (true); return p; }
            } head;
            auto ab = rs::createAcidBass();
            setP (*ab, "seq", 1);
            juce::AudioBuffer<float> out (2, (int) (sr * 7.5)); out.clear();
            ab->setPlayConfigDetails (2, 2, sr, block); ab->prepareToPlay (sr, block); ab->setPlayHead (&head);
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                head.ppq = pos / sr * 128.0 / 60.0;
                const float t = (float) pos / out.getNumSamples();
                setP (*ab, "cutoff", 15.0f + 45.0f * t); setP (*ab, "envmod", 40.0f + 40.0f * t);
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                juce::MidiBuffer none;
                ab->processBlock (view, none);
            }
            ab->setPlayHead (nullptr);
            const float pk = out.getMagnitude (0, out.getNumSamples()); if (pk > 0) out.applyGain (0.8f / pk);
            save (out, "acid.wav");
        }
        std::cout << "demos written\n";
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--keys")
    {
        // Organ, Electric Piano, Acid Bass and the fourth set of effects
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        bool ok = true;
        auto setP = [] (rs::BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        struct Ev { double t; int note; float vel; bool on; };
        auto render = [&] (rs::BuiltinFx& fx, std::vector<Ev> ev, double secs, juce::AudioBuffer<float>* input = nullptr)
        {
            juce::AudioBuffer<float> out (2, (int) (sr * secs));
            out.clear();
            if (input) for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, *input, c, 0, juce::jmin (input->getNumSamples(), out.getNumSamples()));
            fx.setPlayConfigDetails (2, 2, sr, block);
            fx.prepareToPlay (sr, block);
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                juce::MidiBuffer m;
                for (auto& e : ev) { const int at = (int) (e.t * sr); if (at >= pos && at < pos + len) m.addEvent (e.on ? juce::MidiMessage::noteOn (1, e.note, e.vel) : juce::MidiMessage::noteOff (1, e.note), at - pos); }
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                fx.processBlock (view, m);
            }
            return out;
        };
        auto seg = [&] (const juce::AudioBuffer<float>& b, double from, double len) { juce::AudioBuffer<float> s (2, (int) (sr * len)); for (int c = 0; c < 2; ++c) s.copyFrom (c, 0, b, c, (int) (sr * from), s.getNumSamples()); return s; };
        auto pitch = [&] (const juce::AudioBuffer<float>& b, double from) { return rs::msamp::detectPitchHz (seg (b, from, 0.5), sr); };
        auto rms = [&] (const juce::AudioBuffer<float>& b, double from, double len) { return b.getRMSLevel (0, (int) (sr * from), (int) (sr * len)); };
        auto finite = [&] (const juce::AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; };
        // the energy at one frequency (a single DFT bin)
        auto energyAt = [&] (const juce::AudioBuffer<float>& b, double from, double len, double hz)
        {
            double re = 0, im = 0; const int a = (int) (sr * from), n = (int) (sr * len);
            for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n); const double v = 0.5 * (b.getSample (0, a + i) + b.getSample (1, a + i)) * w; re += v * std::cos (juce::MathConstants<double>::twoPi * hz * i / sr); im += v * std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); }
            return std::sqrt (re * re + im * im) / n;
        };

        // ---- ORGAN ----
        {
            auto org = rs::createOrgan();
            for (int i = 0; i < 9; ++i) setP (*org, (juce::String ("db") + juce::String (i + 1)).toRawUTF8(), i == 2 ? 8.0f : 0.0f);   // only the 8'
            setP (*org, "perc", 0); setP (*org, "rotary", 0); setP (*org, "vibrato", 0); setP (*org, "drive", 0); setP (*org, "click", 0); setP (*org, "tone", 100);
            auto b = render (*org, { { 0.05, 60, 0.8f, true }, { 1.0, 60, 0.8f, false } }, 1.3);
            const double f = pitch (b, 0.3);
            const double fund = energyAt (b, 0.3, 0.5, 261.63), h2 = energyAt (b, 0.3, 0.5, 523.25), h3 = energyAt (b, 0.3, 0.5, 784.9);
            std::cout << "organ 8' only, C4: " << f << " Hz, 2nd harmonic " << juce::Decibels::gainToDecibels ((float) (h2 / fund)) << " dB, 3rd " << juce::Decibels::gainToDecibels ((float) (h3 / fund)) << " dB; after release " << juce::Decibels::gainToDecibels (rms (b, 1.1, 0.15), -120.0f) << " dB\n";
            ok = ok && std::abs (f - 261.63) < 1.5 && h2 / fund < 0.05 && rms (b, 1.1, 0.15) < 1e-4f && finite (b);
            // 16' and 5 1/3' land an octave below and a fifth above
            for (int i = 0; i < 9; ++i) setP (*org, (juce::String ("db") + juce::String (i + 1)).toRawUTF8(), i == 0 || i == 1 ? 8.0f : 0.0f);
            auto b2 = render (*org, { { 0.05, 60, 0.8f, true } }, 0.8);
            std::cout << "organ 16' + 5 1/3': at 130.8 Hz " << energyAt (b2, 0.3, 0.4, 130.81) << ", at 392 Hz " << energyAt (b2, 0.3, 0.4, 392.0) << ", at 261.6 Hz " << energyAt (b2, 0.3, 0.4, 261.63) << "\n";
            ok = ok && energyAt (b2, 0.3, 0.4, 130.81) > 0.01 && energyAt (b2, 0.3, 0.4, 392.0) > 0.01 && energyAt (b2, 0.3, 0.4, 261.63) < 0.002;
            // percussion: the 3rd harmonic (2 2/3') rings out on a detached note, not on a legato one
            for (int i = 0; i < 9; ++i) setP (*org, (juce::String ("db") + juce::String (i + 1)).toRawUTF8(), i == 2 ? 8.0f : 0.0f);
            setP (*org, "perc", 1); setP (*org, "percharm", 1);
            auto b3 = render (*org, { { 0.05, 60, 0.8f, true }, { 0.6, 64, 0.8f, true } }, 1.2);
            const double p0 = energyAt (b3, 0.06, 0.1, 784.9), p1 = energyAt (b3, 0.45, 0.1, 784.9), p2 = energyAt (b3, 0.62, 0.1, 1244.5);
            std::cout << "organ percussion: 3rd harmonic at the start " << p0 << ", 0.4 s later " << p1 << ", legato note's percussion " << p2 << "\n";
            ok = ok && p0 > p1 * 4 && p2 < p0 * 0.25;
            // full drawbars, a chord, rotary on: wide stereo, finite
            for (int i = 0; i < 9; ++i) setP (*org, (juce::String ("db") + juce::String (i + 1)).toRawUTF8(), 8.0f);
            setP (*org, "rotary", 2); setP (*org, "vibrato", 6); setP (*org, "drive", 60); setP (*org, "click", 80);
            auto b4 = render (*org, { { 0.0, 48, 1.0f, true }, { 0.0, 60, 1.0f, true }, { 0.0, 64, 1.0f, true }, { 0.0, 67, 1.0f, true }, { 0.0, 72, 1.0f, true } }, 1.5);
            double diff = 0; for (int i = 0; i < b4.getNumSamples(); ++i) diff += std::abs (b4.getSample (0, i) - b4.getSample (1, i));
            std::cout << "organ full + chord + rotary: peak " << b4.getMagnitude (0, b4.getNumSamples()) << ", L/R differ by " << diff / b4.getNumSamples() << "\n";
            ok = ok && finite (b4) && b4.getMagnitude (0, b4.getNumSamples()) < 1.5f && diff / b4.getNumSamples() > 0.005;
        }
        // ---- ELECTRIC PIANO ----
        {
            auto ep = rs::createEPiano();
            setP (*ep, "tremdepth", 0);
            auto soft = render (*ep, { { 0.0, 57, 0.25f, true }, { 2.5, 57, 0.25f, false } }, 3.0);
            auto hard = render (*ep, { { 0.0, 57, 1.0f, true }, { 2.5, 57, 1.0f, false } }, 3.0);
            const double f = pitch (soft, 0.4);
            // brightness: harmonics over the fundamental
            auto bright = [&] (const juce::AudioBuffer<float>& b) { return (energyAt (b, 0.05, 0.3, 440.0) + energyAt (b, 0.05, 0.3, 660.0)) / energyAt (b, 0.05, 0.3, 220.0); };
            std::cout << "epiano A3: " << f << " Hz; soft " << juce::Decibels::gainToDecibels (rms (soft, 0.05, 0.3)) << " dB, hard " << juce::Decibels::gainToDecibels (rms (hard, 0.05, 0.3))
                      << " dB; harmonics soft " << bright (soft) << " hard " << bright (hard) << "; decays " << juce::Decibels::gainToDecibels (rms (hard, 2.0, 0.3) / rms (hard, 0.1, 0.3))
                      << " dB by 2 s; after release " << juce::Decibels::gainToDecibels (rms (hard, 2.85, 0.1), -120.0f) << " dB\n";
            ok = ok && std::abs (f - 220.0) < 2 && rms (hard, 0.05, 0.3) > rms (soft, 0.05, 0.3) * 2 && bright (hard) > bright (soft) * 1.3
                    && rms (hard, 2.0, 0.3) < rms (hard, 0.1, 0.3) && rms (hard, 2.85, 0.1) < rms (hard, 2.0, 0.3) * 0.05 && finite (hard);
            setP (*ep, "model", 1);
            auto reed = render (*ep, { { 0.0, 57, 0.9f, true }, { 1.0, 57, 0.9f, false } }, 1.3);
            std::cout << "epiano reed A3: " << pitch (reed, 0.2) << " Hz\n";
            ok = ok && std::abs (pitch (reed, 0.2) - 220.0) < 2 && finite (reed);
        }
        // ---- ACID BASS ----
        {
            auto ab = rs::createAcidBass();
            setP (*ab, "seq", 0);
            auto b = render (*ab, { { 0.0, 45, 0.6f, true }, { 0.5, 45, 0.6f, false } }, 0.8);
            std::cout << "acid A2: " << pitch (b, 0.05) << " Hz, after release " << juce::Decibels::gainToDecibels (rms (b, 0.6, 0.1), -120.0f) << " dB\n";
            ok = ok && std::abs (pitch (b, 0.05) - 110.0) < 2 && rms (b, 0.6, 0.1) < 1e-3f;
            // legato slides into the next note (measured on a plain tone)
            setP (*ab, "reso", 0); setP (*ab, "envmod", 0); setP (*ab, "cutoff", 100);
            auto s = render (*ab, { { 0.0, 45, 0.6f, true }, { 0.3, 52, 0.6f, true }, { 0.6, 45, 0.6f, false }, { 0.6, 52, 0.6f, false } }, 0.8);
            const double pa = rs::msamp::detectPitchHz (seg (s, 0.02, 0.26), sr), pb = rs::msamp::detectPitchHz (seg (s, 0.36, 0.24), sr);
            std::cout << "acid slide: " << pa << " Hz then " << pb << " Hz\n";
            ok = ok && std::abs (pb - 164.8) < 4 && std::abs (pa - 110) < 2;
            // the sequencer, running with the song (a fake playhead at 120 bpm)
            struct Head : juce::AudioPlayHead
            {
                double ppq = 0; bool playing = true;
                juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (120.0); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
            } head;
            setP (*ab, "seq", 1);
            setP (*ab, "reso", 0); setP (*ab, "envmod", 0); setP (*ab, "cutoff", 100);   // a plain tone, to measure its pitch
            ab->setPlayHead (&head);
            ab->setPlayConfigDetails (2, 2, sr, block);
            ab->prepareToPlay (sr, block);
            juce::AudioBuffer<float> out (2, (int) (sr * 2.0));
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                head.ppq = pos / sr * 2.0;   // 120 bpm = 2 beats a second
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                juce::MidiBuffer none;
                ab->processBlock (view, none);
            }
            // two bars of 16ths: 32 steps in 2 s; the first step plays the root (C2 = 65.4 Hz by default, root 36)
            const double first = rs::msamp::detectPitchHz (seg (out, 0.0, 0.11), sr);
            const float restLvl = rms (out, 5 * 0.125 + 0.02, 0.08);   // step 6 is a rest
            std::cout << "acid sequencer: step 1 at " << first << " Hz, a rest step " << juce::Decibels::gainToDecibels (restLvl, -120.0f) << " dB, the pattern " << juce::Decibels::gainToDecibels (rms (out, 0, 2.0)) << " dB\n";
            ok = ok && std::abs (first - 65.4) < 2 && restLvl < rms (out, 0, 2.0) * 0.2f && finite (out);
            ab->setPlayHead (nullptr);
        }
        // ---- MULTIBAND: flat when nothing is compressed, and only the loud band is pulled down ----
        {
            auto mb = rs::createMultiband();
            for (auto id : { "ratio1", "ratio2", "ratio3" }) setP (*mb, id, 1);
            float worst = 0;
            for (double hz : { 60.0, 220.0, 700.0, 3200.0, 9000.0 })
            {
                juce::AudioBuffer<float> in (2, (int) sr);
                for (int i = 0; i < in.getNumSamples(); ++i) { const float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); in.setSample (0, i, v); in.setSample (1, i, v); }
                auto out = render (*mb, {}, 1.0, &in);
                worst = juce::jmax (worst, std::abs (juce::Decibels::gainToDecibels (rms (out, 0.5, 0.4) / rms (in, 0.5, 0.4))));
            }
            std::cout << "multiband with ratio 1: flat within " << worst << " dB\n";
            ok = ok && worst < 0.2f;
            setP (*mb, "ratio1", 8); setP (*mb, "thr1", -30); setP (*mb, "ratio3", 1);
            juce::AudioBuffer<float> in (2, (int) sr);
            for (int i = 0; i < in.getNumSamples(); ++i) { const float v = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 60 * i / sr) + 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 6000 * i / sr); in.setSample (0, i, v); in.setSample (1, i, v); }
            auto out = render (*mb, {}, 1.0, &in);
            const double low = energyAt (out, 0.5, 0.4, 60) / energyAt (in, 0.5, 0.4, 60), high = energyAt (out, 0.5, 0.4, 6000) / energyAt (in, 0.5, 0.4, 6000);
            std::cout << "multiband: low band " << juce::Decibels::gainToDecibels ((float) low) << " dB, high band " << juce::Decibels::gainToDecibels ((float) high) << " dB\n";
            ok = ok && low < 0.5 && std::abs (juce::Decibels::gainToDecibels ((float) high)) < 0.5f;
        }
        // ---- SHIMMER: an octave appears in the tail ----
        {
            double oct[2];
            for (int pass = 0; pass < 2; ++pass)
            {
                auto sh = rs::createShimmer();
                setP (*sh, "shimmer", pass == 0 ? 0.0f : 100.0f); setP (*sh, "mix", 100);
                juce::AudioBuffer<float> in (2, (int) (sr * 3)); in.clear();
                for (int i = 0; i < (int) (sr * 0.3); ++i) { const float v = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 330 * i / sr); in.setSample (0, i, v); in.setSample (1, i, v); }
                auto out = render (*sh, {}, 3.0, &in);
                oct[pass] = energyAt (out, 1.0, 1.0, 660) / juce::jmax (1e-9, energyAt (out, 1.0, 1.0, 330));
                ok = ok && finite (out) && out.getMagnitude (0, out.getNumSamples()) < 2.0f;
            }
            std::cout << "shimmer: octave in the tail without " << oct[0] << ", with " << oct[1] << "\n";
            ok = ok && oct[1] > oct[0] * 5;
        }
        // ---- TUNER ----
        for (double hz : { 82.41, 110.0, 440.0, 329.63, 1046.5 })
        {
            auto tu = rs::createTuner();
            juce::AudioBuffer<float> in (2, (int) sr);
            for (int i = 0; i < in.getNumSamples(); ++i) { const float v = 0.3f * (float) (std::sin (juce::MathConstants<double>::twoPi * hz * i / sr) + 0.4 * std::sin (2 * juce::MathConstants<double>::twoPi * hz * i / sr)); in.setSample (0, i, v); in.setSample (1, i, v); }
            auto out = render (*tu, {}, 1.0, &in);
            const double got = tu->meterValue.load();
            std::cout << "tuner " << hz << " Hz -> " << got << " Hz (" << 1200 * std::log2 (got / hz) << " cents)\n";
            ok = ok && std::abs (1200 * std::log2 (got / hz)) < 2;
        }
        // ---- VOCAL REMOVER: a centred tone goes, a tone on one side stays (and the other way round) ----
        for (int mode = 0; mode < 2; ++mode)
        {
            auto vr = rs::createVocalRemover();
            setP (*vr, "mode", (float) mode);
            juce::AudioBuffer<float> in (2, (int) (sr * 1.5));
            for (int i = 0; i < in.getNumSamples(); ++i)
            {
                const float c = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 440 * i / sr), side = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 660 * i / sr);
                in.setSample (0, i, c + side); in.setSample (1, i, c);
            }
            auto out = render (*vr, {}, 1.5, &in);
            const int lat = vr->getLatencySamples();
            const double centre = energyAt (out, 0.8, 0.5, 440) / energyAt (in, 0.8 - lat / sr, 0.5, 440), side = energyAt (out, 0.8, 0.5, 660) / energyAt (in, 0.8 - lat / sr, 0.5, 660);
            std::cout << "vocal remover (" << (mode ? "keep centre" : "remove centre") << "): centre tone " << juce::Decibels::gainToDecibels ((float) centre, -100.0f) << " dB, side tone " << juce::Decibels::gainToDecibels ((float) side, -100.0f) << " dB\n";
            ok = ok && (mode == 0 ? (centre < 0.1 && side > 0.7) : (centre > 0.7 && side < 0.2));
        }
        // ---- ANALYSER passes sound through untouched ----
        {
            auto an = rs::createAnalyzer();
            juce::AudioBuffer<float> in (2, (int) sr);
            juce::Random r (3);
            for (int i = 0; i < in.getNumSamples(); ++i) { in.setSample (0, i, r.nextFloat() - 0.5f); in.setSample (1, i, r.nextFloat() - 0.5f); }
            auto out = render (*an, {}, 1.0, &in);
            float d = 0; for (int i = 0; i < in.getNumSamples(); ++i) d = juce::jmax (d, std::abs (out.getSample (0, i) - in.getSample (0, i)));
            std::cout << "analyser changes the sound by " << d << "\n";
            ok = ok && d < 1e-6f;
        }
        // Mixcraft's instruments find their RENASOUND counterparts
        for (auto [name, want] : { std::pair<const char*, const char*> { "VB3 Organ", "organ" }, { "Combo Organ Model F", "organ" }, { "Combo Organ Model V", "organ" },
                                   { "Lounge Lizard Electric Piano", "epiano" }, { "Alien 303 Bass Synthesizer", "acid" }, { "Messiah Version 2", "" },
                                   { "MinimogueVA", "" }, { "Acoustica Studio Drums", "drums" } })
        {
            const auto got = rs::mixcraftCounterpart (name);
            std::cout << "mixcraft \"" << name << "\" -> " << (got.isEmpty() ? juce::String ("(RENASYNTH / drums)") : got) << "\n";
            ok = ok && got == want;
        }
        std::cout << (ok ? "KEYS OK\n" : "KEYS FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--faces")
    {
        // a picture of every RENASOUND device's window
        juce::ScopedJuceInitialiser_GUI gui;
        juce::File out (argv[2]); out.createDirectory();
        juce::StringArray ids;
        for (auto& i : rs::getBuiltinFxList()) ids.add (i.id);
        for (auto id : { "synth", "organ", "epiano", "acid", "kick", "vocoder", "sampler", "multisampler", "prism", "twin", "nightshift", "sketch", "rave", "patchbay" }) ids.add (id);
        auto shoot = [&] (juce::AudioProcessor& p, const juce::String& name)
        {
            p.setPlayConfigDetails (2, 2, 48000, 512);
            p.prepareToPlay (48000, 512);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditorAndMakeActive());
            if (ed == nullptr) { std::cout << name << ": no editor\n"; return; }
            ed->setVisible (true);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = out.getChildFile (name + ".png"); f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::cout << name << " " << ed->getWidth() << "x" << ed->getHeight() << "\n";
        };
        for (auto& id : ids)
            if (auto fx = rs::createBuiltinFx (id)) shoot (*fx, id);
        { rs::DrumMachine dm; dm.loadKit (0); shoot (dm, "drums"); }
        return 0;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--demo21")
    {
        // audio previews of 0.21: the new drum kits, synth sounds, and effects
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 480;
        juce::File out (argv[2]); out.createDirectory();
        auto write = [&] (const juce::AudioBuffer<float>& b, const juce::String& name)
        {
            auto f = out.getChildFile (name); f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            juce::WavAudioFormat wav;
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (16)))
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            std::cout << "wrote " << f.getFullPathName() << "\n";
        };
        // plays notes (beats) on an instrument
        auto play = [&] (juce::AudioProcessor& inst, const std::vector<rs::MidiNote>& notes, double bpm, double beats, int channel)
        {
            const double spb = sr * 60.0 / bpm;
            juce::AudioBuffer<float> b (2, (int) (beats * spb + sr)); b.clear();
            inst.setPlayConfigDetails (2, 2, sr, block);
            inst.prepareToPlay (sr, block);
            for (int pos = 0; pos < b.getNumSamples(); pos += block)
            {
                juce::MidiBuffer m;
                for (auto& n : notes)
                {
                    const int on = (int) (n.start * spb), off = (int) ((n.start + n.length) * spb);
                    if (on >= pos && on < pos + block) m.addEvent (juce::MidiMessage::noteOn (channel, n.pitch, n.velocity), on - pos);
                    if (off >= pos && off < pos + block) m.addEvent (juce::MidiMessage::noteOff (channel, n.pitch), off - pos);
                }
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                inst.processBlock (view, m);
            }
            return b;
        };
        auto join = [&] (std::vector<juce::AudioBuffer<float>> parts, double gapSecs)
        {
            int total = 0; for (auto& p : parts) total += p.getNumSamples() + (int) (gapSecs * sr);
            juce::AudioBuffer<float> b (2, total); b.clear();
            int at = 0;
            for (auto& p : parts) { for (int c = 0; c < 2; ++c) b.copyFrom (c, at, p, c, 0, p.getNumSamples()); at += p.getNumSamples() + (int) (gapSecs * sr); }
            const float pk = b.getMagnitude (0, b.getNumSamples());
            if (pk > 0.9f) b.applyGain (0.9f / pk);
            return b;
        };
        auto pattern = [] (const juce::String& name) { for (auto& p : rs::drumpatterns::all()) if (p.name == name) return p; return rs::drumpatterns::all().front(); };
        auto repeatNotes = [] (const rs::drumpatterns::Pattern& p, int times)
        {
            std::vector<rs::MidiNote> v;
            for (int t = 0; t < times; ++t) for (auto n : p.notes) { n.start += t * p.bars * 4.0; v.push_back (n); }
            return v;
        };

        // 1. the new kits, each with a pattern that suits it
        {
            std::vector<juce::AudioBuffer<float>> parts;
            const std::pair<const char*, const char*> kitPat[] { { "Electro", "Breakbeat" }, { "Techno", "Techno" }, { "Boom Bap", "Boom Bap" },
                                                                 { "Reggaeton", "Dembow" }, { "Acoustic", "Rock" }, { "Industrial", "Half-Time" }, { "Chiptune", "Drum & Bass" } };
            for (auto [kit, pat] : kitPat)
            {
                rs::DrumMachine dm;
                dm.loadKit (rs::DrumMachine::getKitNames().indexOf (kit));
                auto p = pattern (pat);
                const int reps = p.bars == 1 ? 2 : 1;
                parts.push_back (play (dm, repeatNotes (p, reps), juce::jmin (p.bpm, 130.0), p.bars * 4.0 * reps, 10));
                std::cout << "  kit " << kit << " + pattern " << pat << "\n";
            }
            write (join (parts, 0.2), "new-drum-kits-and-patterns.wav");
        }
        // 2. new RENASYNTH sounds
        {
            std::vector<juce::AudioBuffer<float>> parts;
            const std::vector<rs::MidiNote> chordProg {
                { 45, 0, 1.9f, 0.8f, {} }, { 57, 0, 1.9f, 0.7f, {} }, { 60, 0, 1.9f, 0.7f, {} }, { 64, 0, 1.9f, 0.7f, {} },
                { 41, 2, 1.9f, 0.8f, {} }, { 57, 2, 1.9f, 0.7f, {} }, { 60, 2, 1.9f, 0.7f, {} }, { 65, 2, 1.9f, 0.7f, {} } };
            const std::vector<rs::MidiNote> melody { { 64, 0, 0.5f, 0.8f, {} }, { 67, 0.5, 0.5f, 0.8f, {} }, { 69, 1, 0.75f, 0.8f, {} }, { 72, 2, 1.5f, 0.9f, {} } };
            const std::vector<rs::MidiNote> bassline { { 45, 0, 0.4f, 0.9f, {} }, { 45, 0.5, 0.4f, 0.7f, {} }, { 57, 1, 0.4f, 0.8f, {} }, { 45, 1.5, 0.4f, 0.7f, {} },
                                                       { 41, 2, 0.4f, 0.9f, {} }, { 41, 2.5, 0.4f, 0.7f, {} }, { 53, 3, 0.4f, 0.8f, {} }, { 43, 3.5, 0.4f, 0.7f, {} } };
            const std::vector<rs::MidiNote> held { { 57, 0, 3.8f, 0.8f, {} }, { 60, 0, 3.8f, 0.8f, {} }, { 64, 0, 3.8f, 0.8f, {} } };
            const std::pair<const char*, int> tour[] { { "Glass Pad", 0 }, { "String Ensemble", 0 }, { "FM E-Piano", 0 }, { "Sync Lead", 1 }, { "FM Lead", 1 },
                                                       { "Reese Bass", 2 }, { "FM Bass", 2 }, { "Trance Pluck", 1 }, { "Arp Up 1/16", 3 }, { "Trance Gate", 3 },
                                                       { "Up-Down Bells", 3 }, { "Kalimba", 1 } };
            for (auto [name, kind] : tour)
            {
                int idx = -1;
                for (int i = 0; i < (int) rs::getSynthPatches().size(); ++i) if (rs::getSynthPatches()[(size_t) i].name == name) idx = i;
                auto fx = rs::createBuiltinFx ("synth");
                rs::loadSynthPatch (fx.get(), idx);
                const auto& notes = kind == 0 ? chordProg : kind == 1 ? melody : kind == 2 ? bassline : held;
                parts.push_back (play (*fx, notes, 110, 4.0, 1));
                std::cout << "  synth " << name << "\n";
            }
            write (join (parts, 0.15), "new-synth-sounds.wav");
        }
        // 3. the effects on a little loop: dry, then each one
        {
            rs::DrumMachine dm; dm.loadKit (0);
            auto loop = play (dm, repeatNotes (pattern ("House"), 2), 120, 8.0, 10);
            auto synth = rs::createBuiltinFx ("synth");
            rs::loadSynthPatch (synth.get(), 3);
            const std::vector<rs::MidiNote> bass { { 36, 0, 0.4f, 0.9f, {} }, { 36, 1.5, 0.4f, 0.8f, {} }, { 39, 2.5, 0.4f, 0.8f, {} }, { 36, 4, 0.4f, 0.9f, {} },
                                                   { 36, 5.5, 0.4f, 0.8f, {} }, { 43, 6.5, 0.4f, 0.8f, {} }, { 41, 7.0, 0.8f, 0.8f, {} } };
            auto b2 = play (*synth, bass, 120, 8.0, 1);
            for (int c = 0; c < 2; ++c) loop.addFrom (c, 0, b2, c, 0, juce::jmin (loop.getNumSamples(), b2.getNumSamples()), 0.7f);
            std::vector<juce::AudioBuffer<float>> parts { loop };
            const std::pair<const char*, const char*> chain[] { { "flanger", "Jet Plane" }, { "autofilter", "Wobble Bass" }, { "autofilter", "Sixteenth Steps" },
                                                                { "distortion", "Drum Smash (Multiband)" }, { "glitch", "IDM Mess" }, { "glitch", "Tape Stops" } };
            for (auto [id, preset] : chain)
            {
                auto fx = rs::createBuiltinFx (id);
                for (auto& pr : rs::factoryPresets (id)) if (pr.name == preset) rs::applyFactoryPreset (*fx, pr);
                auto b = loop;
                fx->setPlayConfigDetails (2, 2, sr, block);
                fx->prepareToPlay (sr, block);
                juce::MidiBuffer m;
                for (int pos = 0; pos < b.getNumSamples(); pos += block)
                {
                    juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                    fx->processBlock (view, m);
                }
                parts.push_back (b);
                std::cout << "  " << id << ": " << preset << "\n";
            }
            write (join (parts, 0.3), "new-effects.wav");
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--drums2")
    {
        // every kit's every pad sounds; every pattern plays inside its bars
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 480;
        bool ok = true;
        const auto kits = rs::DrumMachine::getKitNames();
        for (int k = 0; k < kits.size(); ++k)
        {
            rs::DrumMachine dm;
            dm.setPlayConfigDetails (0, 2, sr, block);
            dm.prepareToPlay (sr, block);
            dm.loadKit (k);
            int silent = 0; float worst = 0;
            for (int pad = 0; pad < rs::DrumMachine::numPads; ++pad)
            {
                juce::AudioBuffer<float> b (2, (int) sr); b.clear();
                for (int pos = 0; pos < b.getNumSamples(); pos += block)
                {
                    juce::MidiBuffer m;
                    if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (10, dm.getPadNote (pad), 0.9f), 0);
                    juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, block);
                    dm.processBlock (view, m);
                }
                const float pk = b.getMagnitude (0, b.getNumSamples());
                bool finite = true;
                for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (0, i));
                if (pk < 0.02f || ! finite) ++silent;
                worst = juce::jmax (worst, pk);
            }
            std::cout << "kit " << kits[k] << ": " << (rs::DrumMachine::numPads - silent) << "/16 pads sound, loudest " << worst << "\n";
            ok = ok && silent == 0 && worst < 2.0f;
        }
        for (auto& p : rs::drumpatterns::all())
        {
            bool inside = ! p.notes.empty();
            for (auto& n : p.notes) inside = inside && n.start >= 0 && n.start + n.length <= p.bars * 4.0 + 1.0e-6 && n.velocity > 0;
            std::cout << "pattern " << p.name << " (" << p.genre << "): " << p.notes.size() << " hits" << (inside ? "" : "  BAD") << "\n";
            ok = ok && inside;
        }
        std::cout << (ok ? "drums2 OK\n" : "drums2 FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--synth2")
    {
        // every RENASYNTH sound plays cleanly; the arpeggiator steps in time; sync / ring / FM change the sound
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 480;
        bool ok = true;
        auto render = [&] (juce::AudioProcessor& fx, double secs, std::vector<int> notes, double holdSecs)
        {
            juce::AudioBuffer<float> b (2, (int) (sr * secs)); b.clear();
            fx.setPlayConfigDetails (2, 2, sr, block);
            fx.prepareToPlay (sr, block);
            for (int pos = 0; pos < b.getNumSamples(); pos += block)
            {
                juce::MidiBuffer m;
                if (pos == 0) for (int nn : notes) m.addEvent (juce::MidiMessage::noteOn (1, nn, 0.8f), 7);
                if (pos <= (int) (holdSecs * sr) && pos + block > (int) (holdSecs * sr)) for (int nn : notes) m.addEvent (juce::MidiMessage::noteOff (1, nn), 0);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                fx.processBlock (view, m);
            }
            return b;
        };
        const auto& patches = rs::getSynthPatches();
        std::map<juce::String, int> perCat;
        for (int i = 0; i < (int) patches.size(); ++i)
        {
            auto fx = rs::createBuiltinFx ("synth");
            rs::loadSynthPatch (fx.get(), i);
            auto b = render (*fx, 3.5, { 48, 55, 60, 64 }, 2.5);
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < b.getNumSamples(); ++k) finite = finite && std::isfinite (b.getSample (c, k));
            const float pk = b.getMagnitude (0, b.getNumSamples()), rms = b.getRMSLevel (0, 0, b.getNumSamples());
            const bool good = finite && pk <= 1.01f && rms > 0.003f;
            ++perCat[patches[(size_t) i].category];
            if (! good) std::cout << "  " << patches[(size_t) i].name << ": BAD peak " << pk << " rms " << rms << (finite ? "" : " NaN") << "\n";
            ok = ok && good;
        }
        std::cout << patches.size() << " sounds:";
        for (auto& [c, nnn] : perCat) std::cout << " " << c << " " << nnn << ",";
        std::cout << "\n";
        ok = ok && rs::getSynthCategories().size() == (int) perCat.size();

        // the arpeggiator: 1/16 notes at 120 bpm = 8 a second
        {
            int idx = -1;
            for (int i = 0; i < (int) patches.size(); ++i) if (patches[(size_t) i].name == "Arp Up 1/16") idx = i;
            auto fx = rs::createBuiltinFx ("synth");
            rs::loadSynthPatch (fx.get(), idx);
            if (auto* p = fx->state.getParameter ("dlymix")) p->setValueNotifyingHost (0);
            auto b = render (*fx, 2.0, { 60, 64, 67 }, 2.0);
            // count the attacks: the level jumps up by 10 dB within 10 ms
            int attacks = 0;
            const int w = 240;
            float prev = 0;
            for (int k = 0; k + w <= b.getNumSamples(); k += w)
            {
                const float r = b.getRMSLevel (0, k, w);
                if (r > 0.01f && r > prev * 3.0f) ++attacks;
                prev = r;
            }
            std::cout << "arp: " << attacks << " notes in 2 s (want about 16)\n";
            ok = ok && attacks >= 13 && attacks <= 18;
        }
        // osc 2 modes change the sound
        {
            auto spectrumDiff = [&] (int mode)
            {
                auto fx = rs::createBuiltinFx ("synth");
                rs::loadSynthPatch (fx.get(), 0);
                if (auto* p = fx->state.getParameter ("o2mod")) p->setValueNotifyingHost (p->convertTo0to1 ((float) mode));
                if (auto* p = fx->state.getParameter ("o2semi")) p->setValueNotifyingHost (p->convertTo0to1 (7));
                return render (*fx, 1.0, { 48 }, 1.0);
            };
            auto off = spectrumDiff (0);
            for (int mode : { 1, 2, 3 })
            {
                auto b = spectrumDiff (mode);
                float d = 0;
                for (int k = 24000; k < 48000; ++k) d += std::abs (b.getSample (0, k) - off.getSample (0, k));
                d /= 24000.0f;
                std::cout << "osc 2 mode " << mode << ": differs by " << d << "\n";
                ok = ok && d > 0.005f;
            }
        }
        std::cout << (ok ? "synth2 OK\n" : "synth2 FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--fx5")
    {
        // Flanger, Auto Filter, Distortion, Glitch: each preset runs cleanly, and each effect does what it says
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 480;
        bool ok = true;
        auto setP = [] (rs::BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto run = [&] (rs::BuiltinFx& fx, juce::AudioBuffer<float>& buf)
        {
            fx.setPlayConfigDetails (2, 2, sr, block);
            fx.prepareToPlay (sr, block);
            juce::MidiBuffer m;
            for (int pos = 0; pos < buf.getNumSamples(); pos += block)
            {
                const int n = juce::jmin (block, buf.getNumSamples() - pos);
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
                fx.processBlock (view, m);
            }
        };
        auto sine = [&] (double hz, float amp, double secs)
        {
            juce::AudioBuffer<float> b (2, (int) (sr * secs));
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            return b;
        };
        // music-ish: a saw chord plus noise hits on the beat (120 bpm)
        auto music = [&] (double secs)
        {
            juce::AudioBuffer<float> b (2, (int) (sr * secs));
            juce::Random r (5);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float v = 0;
                for (double f : { 110.0, 138.6, 164.8 }) v += 0.12f * (float) (2.0 * std::fmod (f * i / sr, 1.0) - 1.0);
                const double tb = std::fmod (i / sr, 0.5);
                v += 0.5f * (r.nextFloat() * 2 - 1) * (float) std::exp (-tb / 0.03);
                b.setSample (0, i, v); b.setSample (1, i, v * 0.9f);
            }
            return b;
        };
        auto rmsOf = [&] (const juce::AudioBuffer<float>& b, int from, int to) { return b.getRMSLevel (0, from, to - from); };
        auto goertzel = [&] (const juce::AudioBuffer<float>& b, int from, int to, double f)
        {
            const double w = juce::MathConstants<double>::twoPi * f / sr, c = 2 * std::cos (w);
            double s1 = 0, s2 = 0;
            for (int i = from; i < to; ++i) { const double s0 = b.getSample (0, i) + c * s1 - s2; s2 = s1; s1 = s0; }
            return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / ((to - from) * 0.5);
        };
        auto healthy = [&] (const juce::AudioBuffer<float>& b, juce::String& why)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i))) { why = "not finite"; return false; }
            const float pk = b.getMagnitude (0, b.getNumSamples());
            if (pk > 4.0f) { why = "peak " + juce::String (pk); return false; }
            if (b.getRMSLevel (0, 0, b.getNumSamples()) < 1.0e-4f) { why = "silent"; return false; }
            return true;
        };

        // every effect, default and every preset, on the music
        for (auto id : { "flanger", "autofilter", "distortion", "glitch", "organ", "epiano" })
        {
            const bool instrument = juce::String (id) == "organ" || juce::String (id) == "epiano";
            auto presets = rs::factoryPresets (id);
            std::cout << id << ": " << presets.size() << " presets\n";
            presets.insert (presets.begin(), rs::FactoryPreset { "(default)", {} });
            for (auto& pr : presets)
            {
                auto fx = rs::createBuiltinFx (id);
                rs::applyFactoryPreset (*fx, pr);
                juce::AudioBuffer<float> b;
                if (instrument)
                {
                    b.setSize (2, (int) (sr * 2)); b.clear();
                    fx->setPlayConfigDetails (2, 2, sr, block);
                    fx->prepareToPlay (sr, block);
                    for (int pos = 0; pos < b.getNumSamples(); pos += block)
                    {
                        juce::MidiBuffer m;
                        if (pos == 0) for (int nn : { 48, 55, 60, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, nn, 0.8f), 0);
                        if (pos == block * 120) for (int nn : { 48, 55, 60, 64 }) m.addEvent (juce::MidiMessage::noteOff (1, nn), 0);
                        juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                        fx->processBlock (view, m);
                    }
                }
                else { b = music (4.0); run (*fx, b); }
                juce::String why;
                const bool good = healthy (b, why);
                ok = ok && good;
                if (! good) std::cout << "   " << pr.name << ": BAD (" << why << ")\n";
            }
        }

        // Flanger, still at 1 ms, half wet: 500 Hz cancels, 1 kHz doesn't
        {
            auto f = rs::createBuiltinFx ("flanger");
            setP (*f, "depth", 0); setP (*f, "delay", 1.0f); setP (*f, "feedback", 0); setP (*f, "mix", 50);
            auto a = sine (500, 0.5f, 1.0); run (*f, a);
            auto f2 = rs::createBuiltinFx ("flanger");
            setP (*f2, "depth", 0); setP (*f2, "delay", 1.0f); setP (*f2, "feedback", 0); setP (*f2, "mix", 50);
            auto c = sine (1000, 0.5f, 1.0); run (*f2, c);
            const float r500 = rmsOf (a, 24000, 48000) / 0.3536f, r1k = rmsOf (c, 24000, 48000) / 0.3536f;
            std::cout << "flanger notch: 500 Hz x" << r500 << ", 1 kHz x" << r1k << "\n";
            ok = ok && r500 < 0.1f && r1k > 0.9f;
        }
        // Auto Filter as a still low-pass at 300 Hz: 100 Hz passes, 3 kHz is 20 dB down or more
        {
            auto mk = [&] { auto f = rs::createBuiltinFx ("autofilter"); setP (*f, "source", 2); setP (*f, "type", 0); setP (*f, "freq", 300); setP (*f, "range", 0); setP (*f, "reso", 0); return f; };
            auto f1 = mk(); auto lo = sine (100, 0.5f, 1.0); run (*f1, lo);
            auto f2 = mk(); auto hi = sine (3000, 0.5f, 1.0); run (*f2, hi);
            const float dLo = juce::Decibels::gainToDecibels (rmsOf (lo, 24000, 48000) / 0.3536f), dHi = juce::Decibels::gainToDecibels (rmsOf (hi, 24000, 48000) / 0.3536f);
            std::cout << "autofilter LP: 100 Hz " << dLo << " dB, 3 kHz " << dHi << " dB\n";
            ok = ok && dLo > -3 && dHi < -20;
            // the envelope source opens the filter when it's loud
            auto f3 = rs::createBuiltinFx ("autofilter");
            setP (*f3, "source", 1); setP (*f3, "type", 0); setP (*f3, "freq", 200); setP (*f3, "range", 5); setP (*f3, "sens", 80);
            auto loud = sine (2000, 0.5f, 1.0); run (*f3, loud);
            const float dLoud = juce::Decibels::gainToDecibels (rmsOf (loud, 24000, 48000) / 0.3536f);
            std::cout << "autofilter envelope: loud 2 kHz " << dLoud << " dB (opened)\n";
            ok = ok && dLoud > -12;
        }
        // Distortion: a clean sine gets harmonics; multiband still passes the whole sound
        {
            auto f = rs::createBuiltinFx ("distortion"); setP (*f, "type", 0); setP (*f, "drive", 24);
            auto a = sine (200, 0.5f, 1.0); run (*f, a);
            const double h1 = goertzel (a, 24000, 48000, 200), h3 = goertzel (a, 24000, 48000, 600);
            std::cout << "distortion: 3rd harmonic " << juce::Decibels::gainToDecibels (h3 / h1) << " dB below the note\n";
            ok = ok && h3 / h1 > 0.05;
            auto m = rs::createBuiltinFx ("distortion"); setP (*m, "bands", 1); setP (*m, "drive", 0);
            auto s1 = sine (100, 0.3f, 1.0); run (*m, s1);
            auto m2 = rs::createBuiltinFx ("distortion"); setP (*m2, "bands", 1); setP (*m2, "drive", 0);
            auto s2 = sine (5000, 0.3f, 1.0); run (*m2, s2);
            const float g1 = juce::Decibels::gainToDecibels (rmsOf (s1, 24000, 48000) / 0.2121f), g2 = juce::Decibels::gainToDecibels (rmsOf (s2, 24000, 48000) / 0.2121f);
            std::cout << "distortion multiband at 0 dB drive: 100 Hz " << g1 << " dB, 5 kHz " << g2 << " dB\n";
            ok = ok && std::abs (g1 - g2) < 2.5f;
        }
        // Glitch: nothing happens at chance 0; plenty happens at 100
        {
            auto f = rs::createBuiltinFx ("glitch"); setP (*f, "chance", 0);
            auto a = music (3.0); auto orig = a; run (*f, a);
            float diff = 0;
            for (int i = 0; i < a.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (a.getSample (0, i) - orig.getSample (0, i)));
            auto g = rs::createBuiltinFx ("glitch"); setP (*g, "chance", 100);
            auto b = music (3.0); run (*g, b);
            float diff2 = 0;
            for (int i = 0; i < b.getNumSamples(); ++i) diff2 = juce::jmax (diff2, std::abs (b.getSample (0, i) - orig.getSample (0, i)));
            std::cout << "glitch: chance 0 changes " << diff << ", chance 100 changes " << diff2 << "\n";
            ok = ok && diff < 1.0e-5f && diff2 > 0.1f;
        }
        std::cout << (ok ? "fx5 OK\n" : "fx5 FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--fx2")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const double sr = 48000; const int block = 512;
        auto setP = [] (rs::BuiltinFx& fx, const char* id, float v)
        {
            auto* p = fx.state.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        auto run = [&] (rs::BuiltinFx& fx, juce::AudioBuffer<float>& buf)
        {
            fx.setPlayConfigDetails (2, 2, sr, block);
            fx.prepareToPlay (sr, block);
            juce::MidiBuffer m;
            for (int pos = 0; pos < buf.getNumSamples(); pos += block)
            {
                const int n = juce::jmin (block, buf.getNumSamples() - pos);
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, n);
                fx.processBlock (view, m);
            }
        };
        auto sine = [&] (double hz, float amp, double secs)
        {
            juce::AudioBuffer<float> b (2, (int) (sr * secs));
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            return b;
        };
        auto freqOf = [&] (const juce::AudioBuffer<float>& b, int from, int to)
        {
            int crossings = 0; double first = -1, last = 0;
            for (int i = from + 1; i < to; ++i)
                if (b.getSample (0, i - 1) <= 0 && b.getSample (0, i) > 0)
                {
                    const double t = i - 1 + b.getSample (0, i - 1) / (b.getSample (0, i - 1) - b.getSample (0, i));
                    if (first < 0) first = t; else ++crossings;
                    last = t;
                }
            return crossings > 0 ? sr * crossings / (last - first) : 0.0;
        };
        bool ok = true;

        // Auto-Tune: 452 Hz (A4 +47 cents) -> 440, and 425 Hz (-60 cents, nearer G#) -> 415.3
        for (double in : { 452.0, 425.0, 262.0 })
        {
            auto fx = rs::createAutoTune();
            setP (*fx, "speed", 0);
            setP (*fx, "humanize", 0);
            auto b = sine (in, 0.5f, 2.0);
            run (*fx, b);
            const double out = freqOf (b, (int) (sr * 1.0), (int) (sr * 2.0));
            const double want = 440.0 * std::pow (2.0, std::round (12.0 * std::log2 (in / 440.0)) / 12.0);
            const double cents = 1200.0 * std::log2 (out / want);
            std::cout << "autotune " << in << " Hz -> " << out << " Hz (want " << want << ", " << cents << " cents)\n";
            ok = ok && std::abs (cents) < 10.0;
        }
        // Auto-Tune in C major: 277 Hz (C#4) must go to C or D
        {
            auto fx = rs::createAutoTune();
            setP (*fx, "speed", 0); setP (*fx, "humanize", 0); setP (*fx, "scale", 1);
            auto b = sine (280.0, 0.5f, 2.0);
            run (*fx, b);
            const double out = freqOf (b, (int) sr, (int) (sr * 2));
            std::cout << "autotune C major 280 Hz -> " << out << " Hz\n";
            ok = ok && (std::abs (out - 261.6) < 3 || std::abs (out - 293.7) < 3);
        }
        // Voice Cleaner with nothing removed should give the input back (delayed by its latency)
        {
            auto fx = rs::createVoiceCleaner();
            setP (*fx, "noise", 0); setP (*fx, "reverb", 0);
            auto b = sine (330.0, 0.5f, 1.0);
            auto ref = b;
            run (*fx, b);
            const int lat = fx->getLatencySamples();
            double err = 0, e2 = 0;
            for (int i = 8192; i < b.getNumSamples(); ++i) { const double d = b.getSample (0, i) - ref.getSample (0, i - lat); err += d * d; e2 += ref.getSample (0, i - lat) * ref.getSample (0, i - lat); }
            const double ratio = b.getRMSLevel (0, 8192, b.getNumSamples() - 8192) / ref.getRMSLevel (0, 8192, b.getNumSamples() - 8192);
            std::cout << "voiceclean unity: gain " << ratio << " error " << juce::Decibels::gainToDecibels ((float) std::sqrt (err / e2)) << " dB\n";
            ok = ok && std::abs (ratio - 1.0) < 0.02;
        }
        // Voice Cleaner removes steady noise between words
        {
            auto fx = rs::createVoiceCleaner();
            setP (*fx, "noise", 100); setP (*fx, "reverb", 0);
            juce::AudioBuffer<float> b (2, (int) (sr * 3));
            juce::Random r (3);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const bool talk = (i / (int) (sr * 0.5)) % 2 == 1;
                const float v = 0.03f * (r.nextFloat() * 2 - 1) + (talk ? 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 220 * i / sr) : 0.0f);
                b.setSample (0, i, v); b.setSample (1, i, v);
            }
            run (*fx, b);
            const int lat = fx->getLatencySamples();
            const float gap = b.getRMSLevel (0, (int) (sr * 2.1) + lat, (int) (sr * 0.3));   // a pause: noise only
            const float talk = b.getRMSLevel (0, (int) (sr * 2.6) + lat, (int) (sr * 0.3));
            std::cout << "voiceclean noise in pause: " << juce::Decibels::gainToDecibels (gap) << " dB (was " << juce::Decibels::gainToDecibels (0.03f / std::sqrt (3.0f)) << "), voice " << juce::Decibels::gainToDecibels (talk) << " dB\n";
            ok = ok && gap < 0.03f / std::sqrt (3.0f) * 0.5f && talk > 0.25f;
        }
        // Voice Cleaner shortens a reverb tail: tone bursts, each followed by a 1.2 s decaying "room"
        {
            float tails[2];
            for (int pass = 0; pass < 2; ++pass)
            {
                auto fx = rs::createVoiceCleaner();
                setP (*fx, "noise", 0); setP (*fx, "reverb", pass == 0 ? 0.0f : 100.0f);
                juce::AudioBuffer<float> b (2, (int) (sr * 4));
                juce::Random r (5);
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const double t = std::fmod (i / sr, 2.0);
                    const float dry = t < 0.3 ? 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 300 * i / sr) : 0.0f;
                    const float room = (float) (0.12 * std::exp (-6.9 * juce::jmax (0.0, t - 0.3) / 1.2)) * (r.nextFloat() * 2 - 1) * (t > 0.02 ? 1.0f : 0.0f);
                    b.setSample (0, i, dry + room); b.setSample (1, i, dry + room);
                }
                run (*fx, b);
                tails[pass] = b.getRMSLevel (0, (int) (sr * 2.45) + fx->getLatencySamples(), (int) (sr * 0.6));
            }
            std::cout << "voiceclean reverb tail: " << juce::Decibels::gainToDecibels (tails[1] / tails[0]) << " dB with Reverb at 100%\n";
            ok = ok && tails[1] < tails[0] * 0.5f;
        }
        // Bus compressor reduces gain on a loud signal
        {
            auto fx = rs::createBusCompressor();
            setP (*fx, "threshold", -20); setP (*fx, "ratio", 4);
            auto b = sine (100, 0.5f, 1.0);
            run (*fx, b);
            std::cout << "buscomp GR " << fx->meterValue.load() << " dB, out rms " << juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) sr / 2, (int) sr / 2)) << " dB\n";
            ok = ok && fx->meterValue.load() < -3.0f;
        }
        // Limiter never goes past the ceiling
        {
            auto fx = rs::createLimiter();
            setP (*fx, "gain", 12); setP (*fx, "ceiling", -1);
            juce::AudioBuffer<float> b (2, (int) sr);
            juce::Random r (1);
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = (r.nextFloat() * 2 - 1) * (i % 9000 < 200 ? 1.0f : 0.2f); b.setSample (0, i, v); b.setSample (1, i, v); }
            run (*fx, b);
            const float pk = b.getMagnitude (0, b.getNumSamples());
            std::cout << "limiter peak " << juce::Decibels::gainToDecibels (pk) << " dB (ceiling -1)\n";
            ok = ok && pk <= juce::Decibels::decibelsToGain (-1.0f) + 1e-4f;
        }
        // Sub bass adds energy an octave down
        {
            auto fx = rs::createSubBass();
            setP (*fx, "dry", 0);
            auto b = sine (110, 0.5f, 1.0);
            run (*fx, b);
            const double f = freqOf (b, (int) (sr * 0.5), (int) sr);
            std::cout << "subbass 110 Hz -> " << f << " Hz, level " << juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) sr / 2, (int) sr / 2)) << " dB\n";
            ok = ok && std::abs (f - 55) < 2;
        }
        // Color EQ flat at zero gains, every character
        for (int ch = 0; ch < 4; ++ch)
        {
            auto fx = rs::createColorEq();
            setP (*fx, "model", (float) ch);
            float worst = 0;
            for (double hz : { 50.0, 200.0, 1000.0, 5000.0, 15000.0 }) worst = juce::jmax (worst, std::abs (juce::Decibels::gainToDecibels ((float) fx->getMagnitudeForFrequency (hz))));
            std::cout << "coloreq character " << ch << " flat within " << worst << " dB\n";
        }
        // everything new stays finite and sensible on noise + tone
        for (auto id : { "autotune", "buscomp", "coloreq", "voiceclean", "rotary", "deesser", "bitcrusher", "dubdelay", "limiter", "ringmod", "subbass" })
        {
            auto fx = rs::createBuiltinFx (id);
            juce::AudioBuffer<float> b (2, (int) (sr * 2));
            juce::Random r (7);
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.1f * (r.nextFloat() * 2 - 1) + 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 200 * i / sr); b.setSample (0, i, v); b.setSample (1, i, v * 0.9f); }
            const float inRms = b.getRMSLevel (0, 0, b.getNumSamples());
            run (*fx, b);
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (c, i));
            const float outRms = b.getRMSLevel (0, 0, b.getNumSamples()), pk = b.getMagnitude (0, b.getNumSamples());
            std::cout << "  " << id << ": " << juce::Decibels::gainToDecibels (outRms / inRms) << " dB vs input, peak " << pk << (finite ? "" : " NON-FINITE") << "\n";
            ok = ok && finite && pk < 4.0f;
        }
        // RENASYNTH mod matrix: on "Vibrato Lead" the mod wheel brings in the vibrato
        {
            int idx = -1;
            for (int i = 0; i < (int) rs::getSynthPatches().size(); ++i) if (juce::String (rs::getSynthPatches()[(size_t) i].name) == "Vibrato Lead") idx = i;
            double spread[2] {};
            for (int pass = 0; pass < 2; ++pass)
            {
                auto fx = rs::createBuiltinFx ("synth");
                rs::loadSynthPatch (fx.get(), idx);
                setP (*fx, "o2level", 0); setP (*fx, "o1wave", 0); setP (*fx, "o1shape", 0); setP (*fx, "glide", 0); setP (*fx, "ftype", 1); setP (*fx, "cutoff", 20000);   // a plain sine, to measure
                fx->setPlayConfigDetails (2, 2, sr, block);
                fx->prepareToPlay (sr, block);
                juce::AudioBuffer<float> b (2, (int) (sr * 2));
                for (int pos = 0; pos < b.getNumSamples(); pos += block)
                {
                    juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                    juce::MidiBuffer m;
                    if (pos == 0) { m.addEvent (juce::MidiMessage::controllerEvent (1, 1, pass == 0 ? 0 : 127), 0); m.addEvent (juce::MidiMessage::noteOn (1, 69, 0.8f), 0); }
                    fx->processBlock (view, m);
                }
                double lo = 1e9, hi = 0;
                for (int w = 0; w < 20; ++w) { const int a = (int) (sr * (0.5 + w * 0.06)); const double f = freqOf (b, a, a + (int) (sr * 0.03)); lo = juce::jmin (lo, f); hi = juce::jmax (hi, f); }
                spread[pass] = 1200.0 * std::log2 (hi / lo);
            }
            std::cout << "synth vibrato: mod wheel off " << spread[0] << " cents, full " << spread[1] << " cents\n";
            ok = ok && spread[0] < 5 && spread[1] > 40;
        }
        // the ladder at full resonance stays in bounds, and the matrix can't push anything to NaN
        {
            auto fx = rs::createBuiltinFx ("synth");
            setP (*fx, "ftype", 4); setP (*fx, "reso", 100); setP (*fx, "cutoff", 800); setP (*fx, "unison", 7);
            setP (*fx, "m1src", 1); setP (*fx, "m1dst", 2); setP (*fx, "m1amt", 100);
            setP (*fx, "m2src", 9); setP (*fx, "m2dst", 3); setP (*fx, "m2amt", -100);
            setP (*fx, "m3src", 6); setP (*fx, "m3dst", 12); setP (*fx, "m3amt", 100);
            setP (*fx, "lfodepth", 0); setP (*fx, "lforate", 7);
            fx->setPlayConfigDetails (2, 2, sr, block);
            fx->prepareToPlay (sr, block);
            juce::AudioBuffer<float> b (2, (int) (sr * 2));
            for (int pos = 0; pos < b.getNumSamples(); pos += block)
            {
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                juce::MidiBuffer m;
                if (pos == 0) for (int n : { 36, 48, 55, 60, 64, 67, 72, 84 }) m.addEvent (juce::MidiMessage::noteOn (1, n, 1.0f), 0);
                fx->processBlock (view, m);
            }
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (c, i));
            std::cout << "synth ladder at full resonance: peak " << b.getMagnitude (0, b.getNumSamples()) << (finite ? "" : " NON-FINITE") << "\n";
            ok = ok && finite;
        }
        // Widener: the phase guard eases off a signal that cancels in mono; mono check really is mono
        {
            auto fx = rs::createWidener();
            juce::AudioBuffer<float> b (2, (int) sr);
            for (int i = 0; i < b.getNumSamples(); ++i) { const float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 300 * i / sr); b.setSample (0, i, v); b.setSample (1, i, -0.8f * v); }
            run (*fx, b);
            const float guardG = dynamic_cast<rs::BuiltinFx*> (fx.get()) != nullptr ? fx->state.getParameter ("guard")->getValue() : 0.0f;
            juce::ignoreUnused (guardG);
            auto fx2 = rs::createWidener();
            setP (*fx2, "monoCheck", 1);
            juce::AudioBuffer<float> c (2, (int) sr);
            juce::Random r (2);
            for (int i = 0; i < c.getNumSamples(); ++i) { c.setSample (0, i, r.nextFloat() - 0.5f); c.setSample (1, i, r.nextFloat() - 0.5f); }
            run (*fx2, c);
            float diff = 0;
            for (int i = 0; i < c.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (c.getSample (0, i) - c.getSample (1, i)));
            // what's left of the side signal with the guard on, compared with off
            auto fx3 = rs::createWidener();
            setP (*fx3, "guard", 0);
            juce::AudioBuffer<float> b2 (2, (int) sr);
            for (int i = 0; i < b2.getNumSamples(); ++i) { const float v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 300 * i / sr); b2.setSample (0, i, v); b2.setSample (1, i, -0.8f * v); }
            run (*fx3, b2);
            auto sideOf = [] (juce::AudioBuffer<float>& x) { double e = 0; for (int i = x.getNumSamples() / 2; i < x.getNumSamples(); ++i) { const double sd = x.getSample (0, i) - x.getSample (1, i); e += sd * sd; } return std::sqrt (e); };
            const double ratio = sideOf (b) / sideOf (b2);
            std::cout << "widener guard keeps " << juce::Decibels::gainToDecibels ((float) ratio) << " dB of an out-of-phase side, mono check L-R " << diff << "\n";
            ok = ok && ratio < 0.5 && diff < 1e-6f;
            // ordinary stereo at full width: the guard should not touch it
            float outs[2];
            for (int g2 = 0; g2 < 2; ++g2)
            {
                auto w = rs::createWidener();
                setP (*w, "width", 200); setP (*w, "guard", (float) g2);
                juce::AudioBuffer<float> x (2, (int) sr);
                juce::Random rr (4);
                float lpL = 0, lpR = 0;
                for (int i = 0; i < x.getNumSamples(); ++i)
                {
                    const float common = rr.nextFloat() - 0.5f, own = rr.nextFloat() - 0.5f;
                    lpL += 0.2f * (common + 0.35f * own - lpL); lpR += 0.2f * (common - 0.35f * own - lpR);
                    x.setSample (0, i, lpL); x.setSample (1, i, lpR);
                }
                run (*w, x);
                outs[g2] = x.getRMSLevel (0, 0, x.getNumSamples());
            }
            std::cout << "widener guard on ordinary stereo at 200%: " << juce::Decibels::gainToDecibels (outs[1] / outs[0]) << " dB difference\n";
            ok = ok && std::abs (juce::Decibels::gainToDecibels (outs[1] / outs[0])) < 0.5f;
        }
        // Kick: the Big Room setting is longer, louder in the tail, and stays finite
        {
            float tails[2] {}; float peaks[2] {};
            for (int pass = 0; pass < 2; ++pass)
            {
                auto fx = rs::createKickSynth();
                if (pass == 1) setP (*fx, "hold", 110), setP (*fx, "tail", 65), setP (*fx, "room", 30), setP (*fx, "punch", 75), setP (*fx, "decay", 700);
                fx->setPlayConfigDetails (2, 2, sr, block);
                fx->prepareToPlay (sr, block);
                juce::AudioBuffer<float> b (2, (int) sr);
                for (int pos = 0; pos < b.getNumSamples(); pos += block)
                {
                    juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, juce::jmin (block, b.getNumSamples() - pos));
                    juce::MidiBuffer m;
                    if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);
                    fx->processBlock (view, m);
                }
                tails[pass] = b.getRMSLevel (0, (int) (sr * 0.15), (int) (sr * 0.2));
                peaks[pass] = b.getMagnitude (0, b.getNumSamples());
                for (int i = 0; i < b.getNumSamples(); ++i) ok = ok && std::isfinite (b.getSample (0, i));
            }
            std::cout << "kick tail (150-350 ms): classic " << juce::Decibels::gainToDecibels (tails[0]) << " dB, big room " << juce::Decibels::gainToDecibels (tails[1]) << " dB, peaks " << peaks[0] << " / " << peaks[1] << "\n";
            ok = ok && tails[1] > tails[0] * 2 && peaks[1] < 2.0f;
        }
        // Vocoder: both characters respond to a vowel-ish modulator and stay finite
        for (int ch = 0; ch < 2; ++ch)
        {
            auto fx = rs::createVocoder();
            setP (*fx, "character", (float) ch);
            auto* user = dynamic_cast<rs::SidechainUser*> (fx.get());
            fx->setPlayConfigDetails (2, 2, sr, block);
            fx->prepareToPlay (sr, block);
            juce::AudioBuffer<float> out (2, (int) sr), mod (2, block);
            juce::Random r (9);
            long long n = 0;
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                const int len = juce::jmin (block, out.getNumSamples() - pos);
                for (int i = 0; i < len; ++i, ++n)
                {
                    const bool ess = (n / 12000) % 4 == 3;   // every 4th quarter second: an "sss"
                    const float v = ess ? 0.2f * (r.nextFloat() * 2 - 1) : 0.3f * (float) (std::sin (n * 0.04) + 0.6 * std::sin (n * 0.17) + 0.3 * std::sin (n * 0.33));
                    mod.setSample (0, i, v); mod.setSample (1, i, v);
                }
                user->sidechain = &mod;
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
                juce::MidiBuffer m;
                if (pos == 0) for (int note : { 48, 55, 60, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
                fx->processBlock (view, m);
                user->sidechain = nullptr;
            }
            bool finite = true;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (c, i));
            const float rms = out.getRMSLevel (0, 0, out.getNumSamples());
            std::cout << "vocoder " << (ch ? "vintage" : "modern") << ": " << juce::Decibels::gainToDecibels (rms) << " dB rms, peak " << out.getMagnitude (0, out.getNumSamples()) << (finite ? "" : " NON-FINITE") << "\n";
            ok = ok && finite && rms > 0.01f;
        }
        std::cout << (ok ? "FX2 OK\n" : "FX2 FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--faces")
    {
        // renders every effect faceplate while music-like audio runs through it
        const double sr = 48000.0;
        const juce::File outDir (argv[2]);
        outDir.createDirectory();
        juce::StringArray ids { "eq", "tubeeq", "compressor", "reverb", "delay", "noisegate", "gater", "phaser", "chorus" };
        if (argc > 3) { ids.clear(); for (int a = 3; a < argc; ++a) ids.add (argv[a]); }
        for (auto& idStr : ids)
        {
            const char* id = idStr.toRawUTF8();
            auto fx = rs::createBuiltinFx (id);
            const bool sung = idStr == "autotune" || idStr == "tuner", bass = idStr == "subbass";
            const bool instrument = idStr == "organ" || idStr == "epiano" || idStr == "acid";
            const bool stereo = idStr == "vocalremove" || idStr == "analyzer";
            double ph = 0, ph2 = 0;
            auto set = [&] (const char* p, float v) { if (auto* q = fx->state.getParameter (p)) q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            if (juce::String (id) == "eq") { set ("lowGain", 4); set ("midGain", -5); set ("midFreq", 900); set ("highGain", 3); set ("lowCut", 40); }
            if (juce::String (id) == "tubeeq") { set ("lowBoost", 6); set ("lowAtten", 3); set ("highBoost", 5); set ("drive", 6); }
            if (juce::String (id) == "compressor") { set ("threshold", -24); set ("ratio", 4); set ("makeup", 4); }
            if (juce::String (id) == "reverb") { set ("size", 70); set ("damping", 35); set ("predelay", 20); }
            if (juce::String (id) == "delay") { set ("sync", 0); set ("time", 320); set ("feedback", 55); set ("pingpong", 1); }
            if (juce::String (id) == "noisegate") { set ("threshold", -38); }
            if (juce::String (id) == "gater") { set ("pattern", 2); set ("length", 70); }
            if (idStr == "autotune") { set ("scale", 1); set ("key", 2); }
            if (idStr == "buscomp") { set ("threshold", -22); set ("ratio", 4); }
            if (idStr == "coloreq") { set ("model", 1); set ("lowgain", 4); set ("midgain", -3); set ("highgain", 5); set ("hpf", 40); }
            if (idStr == "deesser") { set ("threshold", -40); }
            if (idStr == "bitcrusher") { set ("bits", 5); set ("rate", 3000); set ("drive", 12); }
            if (idStr == "limiter") { set ("gain", 10); }
            if (idStr == "rotary") { set ("speed", 1); }
            if (idStr == "acid") { set ("seq", 0); }
            if (idStr == "multiband") { set ("thr1", -30); set ("thr2", -28); set ("thr3", -40); }
            if (idStr == "shimmer") { set ("mix", 60); }
            fx->setPlayConfigDetails (2, 2, sr, 512);
            fx->prepareToPlay (sr, 512);
            std::unique_ptr<juce::AudioProcessorEditor> ed (fx->createEditor());
            juce::Random rnd (3);
            long long n = 0;
            for (int frame = 0; frame < (sung ? 120 : 40); ++frame)
            {
                for (int b = 0; b < 3; ++b)   // ~32 ms of audio per frame
                {
                    juce::AudioBuffer<float> buf (2, 512);
                    for (int i = 0; i < 512; ++i, ++n)
                    {
                        const double t = std::fmod ((double) n / sr, 0.5);
                        const float env = t < 0.3 ? (float) std::exp (-t / 0.12) : 0.0f;
                        const double hz = sung ? 290.0 * std::pow (2.0, (0.6 * std::sin (n / sr * 0.9) + 0.08 * std::sin (n / sr * 30.0)) / 12.0)
                                               : bass ? 70.0 : 152.8;
                        ph += hz / sr;
                        const float tone = (float) std::sin (ph * juce::MathConstants<double>::twoPi);
                        const float v = sung ? 0.4f * tone + 0.003f * (rnd.nextFloat() * 2 - 1)
                                             : env * (0.5f * tone + 0.15f * (rnd.nextFloat() * 2 - 1)) + 0.002f * (rnd.nextFloat() * 2 - 1);
                        ph2 += 523.25 / sr;
                        const float other = stereo ? 0.25f * (float) std::sin (ph2 * juce::MathConstants<double>::twoPi) : 0.0f;
                        buf.setSample (0, i, instrument ? 0.0f : v + other); buf.setSample (1, i, instrument ? 0.0f : v);
                    }
                    juce::MidiBuffer mb;
                    if (instrument)
                    {
                        // a chord on the keys (the bass: a short line)
                        const long long start = n - 512;
                        const int frameNo = (int) (start / 512);
                        if (idStr == "acid") { static const int line[] { 36, 36, 48, 39, 36, 43, 46, 36 }; if (frameNo % 6 == 0) { mb.addEvent (juce::MidiMessage::noteOn (1, line[(frameNo / 6) % 8], (uint8_t) ((frameNo / 6) % 3 == 0 ? 120 : 80)), 0); } if (frameNo % 6 == 4) for (int k = 0; k < 128; ++k) mb.addEvent (juce::MidiMessage::noteOff (1, k), 0); }
                        else if (frameNo == 0) for (int note : { 48, 55, 60, 64, 67, 71 }) mb.addEvent (juce::MidiMessage::noteOn (1, note, (uint8_t) 105), 0);
                    }
                    fx->processBlock (buf, mb);
                }
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                if (frame == (sung ? 119 : 39) || frame == 31)
                {
                    juce::FileOutputStream os (outDir.getChildFile (juce::String (id) + (frame == 31 ? "_a" : "") + ".png"));
                    os.setPosition (0); os.truncate();
                    juce::PNGImageFormat().writeImageToStream (img, os);
                }
                juce::Thread::sleep (30);
            }
            std::cout << id << " " << ed->getWidth() << "x" << ed->getHeight() << "\n";
            ed.reset();
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--devices")
    {
        const double sr = 48000.0;
        auto set = [] (rs::BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto prep = [sr] (rs::BuiltinFx& fx) { fx.setPlayConfigDetails (2, 2, sr, 512); fx.prepareToPlay (sr, 512); };
        auto process = [] (rs::BuiltinFx& fx, juce::AudioBuffer<float>& all, juce::MidiBuffer* midiAll = nullptr)
        {
            for (int pos = 0; pos < all.getNumSamples(); pos += 512)
            {
                const int len = juce::jmin (512, all.getNumSamples() - pos);
                juce::AudioBuffer<float> view (all.getArrayOfWritePointers(), 2, pos, len);
                juce::MidiBuffer mb;
                if (midiAll != nullptr) mb.addEvents (*midiAll, pos, len, -pos);
                fx.processBlock (view, mb);
            }
        };
        auto db = [] (float v) { return juce::Decibels::gainToDecibels (v, -150.0f); };
        auto finite = [] (juce::AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; };

        // drum-ish hits: noise bursts with a 150 ms decay, 4 per second
        juce::AudioBuffer<float> hits (2, (int) sr * 2);
        {
            juce::Random rnd (1);
            for (int i = 0; i < hits.getNumSamples(); ++i)
            {
                const double t = std::fmod (i / sr, 0.25);
                const float v = (rnd.nextFloat() * 2 - 1) * 0.1f * (float) std::exp (-t / 0.05);
                hits.setSample (0, i, v); hits.setSample (1, i, v);
            }
        }
        auto peakToRms = [&] (juce::AudioBuffer<float>& b) { return db (b.getMagnitude (0, 0, b.getNumSamples())) - db (b.getRMSLevel (0, 0, b.getNumSamples())); };
        {
            auto punch = rs::createBuiltinFx ("punch");
            set (*punch, "attack", 0); set (*punch, "hdr", 0);
            prep (*punch); juce::AudioBuffer<float> a (hits); process (*punch, a);
            std::cout << "punch neutral: crest " << peakToRms (a) << " dB (input " << peakToRms (hits) << ")\n";
            set (*punch, "attack", 100); prep (*punch); juce::AudioBuffer<float> b (hits); process (*punch, b);
            std::cout << "punch attack +100: crest " << peakToRms (b) << " dB (more = punchier)\n";
            set (*punch, "attack", 0); set (*punch, "sustain", 100); prep (*punch); juce::AudioBuffer<float> c (hits); process (*punch, c);
            std::cout << "punch sustain +100: crest " << peakToRms (c) << " dB (less = more body)\n";
            set (*punch, "sustain", 0); set (*punch, "hdr", 100); prep (*punch); juce::AudioBuffer<float> d (hits); process (*punch, d);
            auto tail = [&] (juce::AudioBuffer<float>& b) { return db (b.getRMSLevel (0, (int) (0.40 * sr), (int) (0.08 * sr))); };
            std::cout << "punch HDR 100: quiet tail " << tail (hits) << " -> " << tail (d) << " dB, peak " << db (hits.getMagnitude (0, 0, hits.getNumSamples()))
                      << " -> " << db (d.getMagnitude (0, 0, d.getNumSamples())) << " dB, finite " << finite (d) << "\n";
        }
        {
            // a stereo pad: different sines left and right plus a shared one
            juce::AudioBuffer<float> st (2, (int) sr);
            for (int i = 0; i < st.getNumSamples(); ++i)
            {
                const double t = i / sr;
                const float m = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440 * t);
                st.setSample (0, i, m + 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * 660 * t));
                st.setSample (1, i, m + 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * 770 * t));
            }
            auto wide = rs::createBuiltinFx ("widener");
            prep (*wide); juce::AudioBuffer<float> o (st); process (*wide, o);
            double err = 0, ref = 0, cIn = 0, cOut = 0, lIn = 0, rIn = 0, lO = 0, rO = 0;
            for (int i = 4800; i < st.getNumSamples(); ++i)
            {
                const double mi = st.getSample (0, i) + st.getSample (1, i), mo = o.getSample (0, i) + o.getSample (1, i);
                err += (mi - mo) * (mi - mo); ref += mi * mi;
                cIn += st.getSample (0, i) * st.getSample (1, i); lIn += st.getSample (0, i) * st.getSample (0, i); rIn += st.getSample (1, i) * st.getSample (1, i);
                cOut += o.getSample (0, i) * o.getSample (1, i); lO += o.getSample (0, i) * o.getSample (0, i); rO += o.getSample (1, i) * o.getSample (1, i);
            }
            std::cout << "widener: mono sum difference " << db ((float) std::sqrt (err / ref)) << " dB (lower = mono-safe), correlation "
                      << cIn / std::sqrt (lIn * rIn) << " -> " << cOut / std::sqrt (lO * rO) << "\n";
        }
        {
            auto amp = rs::createBuiltinFx ("amp");
            for (int ch = 0; ch < 3; ++ch)
            {
                set (*amp, "channel", (float) ch); prep (*amp);
                juce::AudioBuffer<float> g (2, (int) sr);
                for (int i = 0; i < g.getNumSamples(); ++i) { const float v = 0.25f * (float) std::sin (2 * juce::MathConstants<double>::pi * 220 * i / sr); g.setSample (0, i, v); g.setSample (1, i, v); }
                process (*amp, g);
                // harmonic content: energy outside 220 Hz via a crude correlation
                double re = 0, im = 0, tot = 0;
                for (int i = (int) sr / 2; i < (int) sr; ++i)
                {
                    const double ph = 2 * juce::MathConstants<double>::pi * 220 * i / sr;
                    re += g.getSample (0, i) * std::cos (ph); im += g.getSample (0, i) * std::sin (ph); tot += g.getSample (0, i) * g.getSample (0, i);
                }
                const double fund = (re * re + im * im) * 2.0 / (sr / 2) * 2.0 / (sr / 2);
                const double meanSq = tot / (sr / 2);
                std::cout << "amp channel " << ch << ": out " << db (g.getRMSLevel (0, (int) sr / 2, (int) sr / 2) * 1.414f) << " dB, distortion "
                          << juce::roundToInt (100.0 * std::sqrt (juce::jmax (0.0, meanSq - fund * 0.5) / meanSq)) << "%, finite " << finite (g) << "\n";
            }
        }
        {
            auto kick = rs::createBuiltinFx ("kick");
            prep (*kick);
            juce::AudioBuffer<float> k (2, (int) sr);
            k.clear();
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 0);
            process (*kick, k, &m);
            // zero crossings between 150 and 250 ms give the settled pitch
            int zc = 0; for (int i = (int) (0.15 * sr); i < (int) (0.25 * sr); ++i) if ((k.getSample (0, i - 1) < 0) != (k.getSample (0, i) < 0)) ++zc;
            std::cout << "kick: peak " << db (k.getMagnitude (0, 0, (int) sr)) << " dB, pitch at 200 ms ~" << zc / 2.0 / 0.1 << " Hz (tune 50), level at 600 ms "
                      << db (k.getMagnitude (0, (int) (0.6 * sr), 2400)) << " dB\n";
        }
        {
            auto voc = rs::createBuiltinFx ("vocoder");
            auto* sc = dynamic_cast<rs::SidechainUser*> (voc.get());
            prep (*voc);
            juce::AudioBuffer<float> mod (2, 512);
            const int total = (int) sr;
            juce::AudioBuffer<float> out (2, total);
            juce::MidiBuffer chord;
            for (int nn : { 48, 55, 60, 64 }) chord.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 100), 0);
            float voicedRms = 0, silentRms = 0;
            for (int pass = 0; pass < 2; ++pass)
            {
                prep (*voc);
                sc->sidechainTrackId = 99;
                double ph = 0;
                for (int pos = 0; pos < total; pos += 512)
                {
                    // the "voice": a 140 Hz pulse train (glottal-ish), present only on pass 0
                    for (int i = 0; i < 512; ++i)
                    {
                        ph += 140.0 / sr; if (ph >= 1) ph -= 1;
                        const float v = pass == 0 ? (ph < 0.08 ? 0.6f : -0.05f) : 0.0f;
                        mod.setSample (0, i, v); mod.setSample (1, i, v);
                    }
                    sc->sidechain = &mod;
                    juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, juce::jmin (512, total - pos));
                    juce::MidiBuffer mb;
                    if (pos == 0) mb = chord;
                    voc->processBlock (view, mb);
                }
                (pass == 0 ? voicedRms : silentRms) = out.getRMSLevel (0, total / 2, total / 2);
            }
            std::cout << "vocoder: chord + voice " << db (voicedRms * 1.414f) << " dB, chord + silence " << db (silentRms * 1.414f) << " dB\n";
        }
        {
            // sampler: the built-in sound is C4; C5 should sound an octave up
            auto smp = rs::createBuiltinFx ("sampler");
            prep (*smp);
            juce::AudioBuffer<float> o (2, (int) sr);
            o.clear();
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 110), 0);
            m.addEvent (juce::MidiMessage::noteOff (1, 72), (int) (sr * 0.5));
            process (*smp, o, &m);
            int zc = 0; for (int i = (int) (0.1 * sr); i < (int) (0.3 * sr); ++i) if ((o.getSample (0, i - 1) < 0) != (o.getSample (0, i) < 0)) ++zc;
            std::cout << "sampler: C5 pitch ~" << zc / 2.0 / 0.2 << " Hz (expect 523), peak " << db (o.getMagnitude (0, 0, (int) sr))
                      << " dB, after release " << db (o.getMagnitude (0, (int) (0.95 * sr), 2400)) << " dB\n";
        }
        if (argc >= 3)
        {
            // master track automation: volume fades to silence over the song
            rs::AudioCache cache;
            rs::Project project (cache);
            rs::AudioEngine engine (project);
            project.load (juce::File (argv[2]));
            project.showMaster = true;
            rs::AutomationLane lane = rs::AutomationLane::fromId ("volume");
            lane.points = { { 0.0, rs::AutomationLane::volumeToValue (0.9f) }, { 8.0, 0.0f }, { 16.0, 0.0f } };
            project.master->automation.push_back (lane);
            auto f = juce::File (argv[2]).getSiblingFile ("master-auto.wav");
            juce::String err;
            engine.renderToFile (f, err);
            std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (f));
            juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);
            const int spb = (int) (rd->sampleRate * 60.0 / project.bpm);
            std::cout << "master automation: rms beats 0-1 " << db (b.getRMSLevel (0, 0, spb)) << " dB, beats 4-5 " << db (b.getRMSLevel (0, 4 * spb, spb))
                      << " dB, beats 9-10 " << db (b.getRMSLevel (0, 9 * spb, spb)) << " dB\n";
            auto saved = juce::File (argv[2]).getSiblingFile ("master-test.renasound");
            project.save (saved);
            rs::Project p2 (cache);
            p2.load (saved);
            std::cout << "master reload: shown " << p2.showMaster << ", lanes " << p2.master->automation.size() << "\n";
        }
        if (argc >= 3)
        {
            // through the engine: the Pads track plays a vocoder listening to the (muted) drum loop track
            rs::AudioCache cache;
            rs::Project project (cache);
            rs::AudioEngine engine (project);
            if (! project.load (juce::File (argv[2]))) { std::cout << "load failed\n"; return 1; }
            rs::TrackPtr pads, drums;
            for (auto& t : project.tracks) { if (t->name == "Pads") pads = t; if (t->name == "Drums") drums = t; }
            juce::String err;
            auto slot = engine.createFx ("builtin:vocoder", nullptr, err);
            project.setInstrument (pads->id, slot);
            auto* sc = dynamic_cast<rs::SidechainUser*> (slot->processor.get());
            drums->mute = true;
            for (auto& t : project.tracks) if (t != pads && t != drums) t->mute = true;
            for (int pass = 0; pass < 2; ++pass)
            {
                sc->sidechainTrackId = pass == 0 ? drums->id : 0;
                auto f = juce::File (argv[2]).getSiblingFile (pass == 0 ? "vocoder_engine.wav" : "vocoder_none.wav");
                engine.renderToFile (f, err);
                std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (f));
                juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                std::cout << "engine vocoder " << (pass == 0 ? "listening to Drums (muted)" : "no modulator") << ": peak " << db (b.getMagnitude (0, 0, b.getNumSamples())) << " dB\n";
            }
            // save / reload keeps the modulator choice
            sc->sidechainTrackId = drums->id;
            auto saved = juce::File (argv[2]).getSiblingFile ("vocoder-test.renasound");
            project.save (saved);
            project.load (saved);
            for (auto& t : project.tracks)
                if (t->name == "Pads" && t->instrument)
                    if (auto* u = dynamic_cast<rs::SidechainUser*> (t->instrument->processor.get()))
                        std::cout << "reloaded vocoder modulator track id " << u->sidechainTrackId.load() << " (expect " << drums->id << ")\n";
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--studioeq")
    {
        const double sr = 48000.0;
        auto set = [] (rs::BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        // run a sine through, report output level (dBFS, last half) and the 2nd harmonic
        auto run = [sr] (rs::BuiltinFx& fx, double freq, float amp, double* h2 = nullptr)
        {
            fx.setPlayConfigDetails (2, 2, sr, 512);
            fx.prepareToPlay (sr, 512);
            const int total = (int) sr;
            juce::AudioBuffer<float> all (2, total);
            juce::MidiBuffer mb;
            for (int pos = 0; pos < total; pos += 512)
            {
                juce::AudioBuffer<float> b (2, 512);
                for (int i = 0; i < 512; ++i)
                {
                    const float x = amp * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (pos + i) / sr);
                    b.setSample (0, i, x); b.setSample (1, i, x);
                }
                fx.processBlock (b, mb);
                all.copyFrom (0, pos, b, 0, 0, juce::jmin (512, total - pos));
            }
            const float rms = all.getRMSLevel (0, total / 2, total / 2);
            if (h2 != nullptr)
            {
                // correlate with the 2nd harmonic
                double re = 0, im = 0;
                for (int i = total / 2; i < total; ++i)
                {
                    const double ph = juce::MathConstants<double>::twoPi * 2 * freq * i / sr;
                    re += all.getSample (0, i) * std::cos (ph); im += all.getSample (0, i) * std::sin (ph);
                }
                *h2 = juce::Decibels::gainToDecibels ((float) (2.0 * std::sqrt (re * re + im * im) / (total / 2)) / amp, -150.0f);
            }
            return juce::Decibels::gainToDecibels (rms * 1.41421356f, -150.0f);
        };

        auto dyn = rs::createBuiltinFx ("dyneq");
        std::cout << "dynamic eq, flat:            1k -6 dB in -> " << run (*dyn, 1000, 0.5f) << "\n";
        set (*dyn, "gain3", 6.0f); set (*dyn, "freq3", 1000.0f);
        std::cout << "static +6 dB bell at 1k:     1k -6 dB in -> " << run (*dyn, 1000, 0.5f) << "   (expect 0)\n";
        set (*dyn, "gain3", 0.0f); set (*dyn, "dyn3", 1.0f); set (*dyn, "thr3", -30.0f); set (*dyn, "range3", -12.0f);
        std::cout << "dynamic cut, thr -30 range -12:\n";
        std::cout << "   loud 1k  (-6 dB in)  -> " << run (*dyn, 1000, 0.5f) << "   (expect -18)\n";
        std::cout << "   quiet 1k (-40 dB in) -> " << run (*dyn, 1000, 0.01f) << "   (expect -40)\n";
        std::cout << "   loud 80 Hz (-6 dB in)-> " << run (*dyn, 80, 0.5f) << "   (other frequencies untouched: expect about -6)\n";
        set (*dyn, "range3", 9.0f);
        std::cout << "dynamic boost, range +9: loud 1k -> " << run (*dyn, 1000, 0.5f) << "   (expect +3)\n";
        set (*dyn, "dyn3", 0.0f); set (*dyn, "hpf", 200.0f);
        std::cout << "low cut 200 Hz: 50 Hz -> " << run (*dyn, 50, 0.5f) << "  (12 dB/oct: expect about -30)\n";

        auto tube = rs::createBuiltinFx ("tubeeq");
        set (*tube, "drive", 0.0f);
        set (*tube, "lowBoost", 10.0f); set (*tube, "lowAtten", 10.0f);
        std::cout << "tube eq 60 Hz, boost 10 + atten 10 (drive off):\n";
        for (double f : { 30.0, 45.0, 60.0, 130.0, 300.0, 1000.0 })
            std::cout << "   " << f << " Hz: measured " << run (*tube, f, 0.1f) + 20.0f << " dB, curve "
                      << juce::Decibels::gainToDecibels ((float) tube->getMagnitudeForFrequency (f)) << " dB\n";
        set (*tube, "lowBoost", 0.0f); set (*tube, "lowAtten", 0.0f); set (*tube, "highBoost", 6.0f);
        std::cout << "high boost 6 at 10k: 10k " << run (*tube, 10000, 0.1f) + 20.0f << " dB, 1k " << run (*tube, 1000, 0.1f) + 20.0f << " dB\n";
        set (*tube, "highBoost", 0.0f);
        for (float d : { 0.0f, 3.0f, 7.0f, 10.0f })
        {
            set (*tube, "drive", d);
            double h2q = 0, h2l = 0;
            const float quiet = run (*tube, 200, 0.03f, &h2q), loud = run (*tube, 200, 0.7f, &h2l);
            std::cout << "tube drive " << d << ": quiet in -30.5 -> " << quiet << ", loud in -3.1 -> " << loud
                      << ", 2nd harmonic (loud) " << h2l << " dB\n";
        }
        return 0;
    }

    // RenderTest --match [gm.sf2] [mixcraft projects...]: sound matching from names, notes, MIDI files
    // RenderTest --score outdir: engrave test parts to PNG (screen drawing) and PDF (print)
    if (argc >= 3 && juce::String (argv[1]) == "--score")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        namespace sc = rs::score;
        const juce::File dir (argv[2]);
        dir.createDirectory();
        bool ok = true;
        auto expect = [&ok] (const juce::String& what, bool cond) { std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n"; ok = ok && cond; };

        auto note = [] (int p, double s, double l) { rs::MidiNote n; n.pitch = p; n.start = s; n.length = l; return n; };
        // a melody in G major: quarters, eighths, sixteenths, a dotted quarter, a tie over the bar, a C# (accidental), a rest
        sc::Part melody; melody.name = "Flute";
        double t = 0;
        for (auto [p, l] : std::vector<std::pair<int, double>> { { 67, 1 }, { 71, 0.5 }, { 74, 0.5 }, { 72, 0.25 }, { 71, 0.25 }, { 69, 0.25 }, { 67, 0.25 }, { 66, 1 },
                                                                 { 67, 1.5 }, { 69, 0.5 }, { 71, 1 }, { 73, 1 }, { 74, 3 }, { -1, 1 }, { 79, 0.75 }, { 78, 0.25 }, { 76, 2 }, { 74, 2 } })
        {
            if (p > 0) melody.notes.push_back (note (p, t, l));
            t += l;
        }
        melody.notes.push_back (note (67, 16, 6));   // held over a bar line
        sc::Part piano; piano.name = "Piano";
        for (int bar = 0; bar < 6; ++bar)
        {
            static const int roots[6] = { 43, 48, 50, 43, 40, 50 };
            const int r = roots[bar];
            piano.notes.push_back (note (r, bar * 4.0, 2)); piano.notes.push_back (note (r + 7, bar * 4.0 + 2, 2));
            for (int k : { 12, 16, 19 }) piano.notes.push_back (note (r + 12 + k, bar * 4.0, 1.5));
            for (int k : { 12, 16, 19 }) piano.notes.push_back (note (r + 12 + k, bar * 4.0 + 2, 2));
        }
        piano.notes.push_back (note (72, 1.5, 0.5)); piano.notes.push_back (note (74, 1.5, 0.5));   // a second (heads either side)
        piano.notes.back().lyric = "la";
        sc::Part drums; drums.name = "Drums"; drums.drums = true;
        for (int i = 0; i < 16; ++i)
        {
            drums.notes.push_back (note (42, i * 0.5, 0.25));
            if (i % 4 == 0) drums.notes.push_back (note (36, i * 0.5, 0.25));
            if (i % 4 == 2) drums.notes.push_back (note (38, i * 0.5, 0.25));
        }
        drums.notes.push_back (note (49, 0, 1));

        // triplets, a second voice, lyrics and dynamics
        sc::Part song; song.name = "Voice";
        {
            auto add = [&] (int p, double st, double l, float v, const char* ly) { auto n = note (p, st, l); n.velocity = v; n.lyric = ly; song.notes.push_back (n); };
            // bar 1: quarter, a triplet of eighths, two eighths, quarter (soft)
            add (67, 0, 1, 0.3f, "Hap-"); add (69, 1, 1.0 / 3, 0.3f, "py"); add (71, 1 + 1.0 / 3, 1.0 / 3, 0.32f, "birth-"); add (72, 1 + 2.0 / 3, 1.0 / 3, 0.35f, "day");
            add (74, 2, 0.5, 0.4f, "to"); add (72, 2.5, 0.5, 0.45f, "you,"); add (71, 3, 1, 0.5f, "dear");
            // bar 2: a held note under a moving line (two voices), getting louder
            add (60, 4, 4, 0.5f, ""); add (67, 4, 1, 0.45f, "friend,"); add (69, 5, 1, 0.6f, "it's"); add (71, 6, 1, 0.75f, "your"); add (72, 7, 1, 0.9f, "day");
            // bar 3: quarter-note triplet feel inside one beat (2:1) and loud
            add (74, 8, 2.0 / 3, 0.9f, ""); add (72, 8 + 2.0 / 3, 1.0 / 3, 0.9f, ""); add (71, 9, 3, 0.9f, "");
        }
        sc::Part swingPart; swingPart.name = "Sax";
        for (int i = 0; i < 8; ++i) { swingPart.notes.push_back (note (67 + (i % 4), i * 1.0, 0.6)); swingPart.notes.push_back (note (69 + (i % 3), i * 1.0 + 2.0 / 3, 0.3)); }

        {
            sc::Options so;
            sc::Engraver eng (song, so, 4, 100, 12);
            std::cout << "  song: " << eng.tripletBeats() << " triplet beats\n";
            expect ("triplets found (bar 1 beat 2 and bar 3 beat 1)", eng.tripletBeats() == 2);
            sc::Engraver sw (swingPart, so, 4, 140, 8);
            expect ("swing found", sw.swingUsed() && sw.tripletBeats() == 0);
            sc::Options straight; straight.swing = 0;
            sc::Engraver sw2 (swingPart, straight, 4, 140, 8);
            std::cout << "  straight: " << sw2.tripletBeats() << " triplet beats\n"; expect ("without swing: written as triplets", ! sw2.swingUsed() && sw2.tripletBeats() == 8);
        }

        // articulations, slurs and chord symbols
        sc::Part line; line.name = "Clarinet";
        {
            auto add = [&] (int p, double st, double l, float v) { auto n = note (p, st, l); n.velocity = v; line.notes.push_back (n); };
            // bar 1: four short (staccato) quarters, the third one accented
            add (67, 0, 0.25, 0.6f); add (71, 1, 0.25, 0.6f); add (74, 2, 0.25, 0.95f); add (71, 3, 0.25, 0.6f);
            // bar 2: a legato run of eighths (slurred)
            for (int i = 0; i < 6; ++i) add (72 - i, 4 + i * 0.5, 0.5, 0.6f);
            add (65, 7, 1, 0.6f);
        }
        {
            sc::Options o; sc::Engraver eng (line, o, 4, 100, 24);
            expect ("staccato found", (eng.marks (0) & sc::Engraver::staccato) && (eng.marks (1) & sc::Engraver::staccato));
            expect ("accent found", (eng.marks (2) & sc::Engraver::accent) && ! (eng.marks (1) & sc::Engraver::accent));
            expect ("slur over the legato run", (eng.marks (5) & sc::Engraver::slurred) && ! (eng.marks (0) & sc::Engraver::slurred));
            std::vector<rs::MidiNote> harmony = piano.notes;
            eng.setHarmony (harmony, {});
            std::cout << "  chord symbols: " << eng.numChordSymbols() << "\n";
            expect ("a chord symbol per bar of the piano (6)", eng.numChordSymbols() == 6);
            sc::Engraver eng2 (piano, o, 4, 96, 32);
            std::map<double, juce::String> typed { { 4.0, "Cmaj7" }, { 8.0, "-" } };
            eng2.setHarmony (harmony, typed);
            expect ("typed chords: one replaced, one hidden (5)", eng2.numChordSymbols() == 5);
            expect ("transposed chord symbol", sc::transposeChordSymbol ("Am7/G", 2, false) == "Bm7/A" && sc::transposeChordSymbol ("F", 2, true) == "G");
        }

        struct Case { sc::Part part; sc::Options opt; const char* file; int expectClef; int expectKey; };
        sc::Options o;
        sc::Options bb = o; bb.transpose = 2;
        std::vector<Case> cases = { { melody, o, "melody", 1, 1 }, { piano, o, "piano", 3, 1 }, { drums, o, "drums", 5, 0 }, { melody, bb, "melody-bb", 1, 3 },
                                    { song, o, "song", 1, 0 }, { swingPart, o, "swing", 1, -2 }, { line, o, "line", 1, -1 } };
        for (auto& cs : cases)
        {
            sc::Engraver eng (cs.part, cs.opt, 4, 96, 32);
            eng.setHarmony (piano.notes, {});
            sc::Engraver::PageSpec spec;
            spec.width = 900; spec.height = 0; spec.margin = 30; spec.staffSpace = 8;
            spec.title = "Test Song"; spec.subtitle = "made with RENASOUND"; spec.footer = false;
            eng.layout (spec);
            const int h = (int) eng.pageHeight (0);
            juce::Image img (juce::Image::RGB, 900, h, true);
            {
                juce::Graphics g (img);
                g.fillAll (juce::Colour (0xfffbf8f1));
                sc::GraphicsCanvas canvas (g);
                eng.drawPage (canvas, 0, juce::Colour (0xff1a1a1a));
                // the playhead at beat 5
                juce::Point<float> pt; float ph = 0;
                if (eng.beatToPoint (5.0, pt, ph)) { g.setColour (juce::Colours::orange); g.fillRect (pt.x - 1, pt.y, 2.0f, ph); }
            }
            auto f = dir.getChildFile (juce::String (cs.file) + ".png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::cout << "  " << cs.file << ": clef " << eng.clefUsed() << ", key " << eng.keyFifths() << ", " << eng.numBars() << " bars\n";
            expect (juce::String (cs.file) + " clef", eng.clefUsed() == cs.expectClef);
            expect (juce::String (cs.file) + " key", eng.keyFifths() == cs.expectKey);
            juce::Point<float> pt; float ph;
            expect (juce::String (cs.file) + " beat <-> point", eng.beatToPoint (4.0, pt, ph) && std::abs (eng.pointToBeat (pt + juce::Point<float> (1, ph / 2)) - 4.0) < 0.6);

            // the same on A4 pages, as a PDF
            sc::PdfDocument pdf (595.28f, 841.89f);
            sc::Engraver::PageSpec ps;
            ps.title = "Test Song"; ps.subtitle = "made with RENASOUND";
            eng.layout (ps);
            for (int pg = 0; pg < eng.numPages(); ++pg) eng.drawPage (pdf.newPage(), pg, juce::Colours::black);
            auto pf = dir.getChildFile (juce::String (cs.file) + ".pdf");
            expect (juce::String (cs.file) + " pdf saved", pdf.save (pf, "Test Song"));
        }
        std::cout << (ok ? "SCORE OK\n" : "SCORE FAILED\n");
        return ok ? 0 : 1;
    }

    // RenderTest --fit [audio files...]: tempo / key detection and stretching
    if (argc >= 2 && juce::String (argv[1]) == "--recorded")
    {
        // the recorded instruments (built in + made): each loads and plays in tune
        juce::ScopedJuceInitialiser_GUI gui;
        bool ok = true; int builtIns = 0;
        for (auto& inst : rs::recorded::list())
        {
            builtIns += inst.builtIn ? 1 : 0;
            const double sr = 48000; const int block = 512;
            auto fx = rs::createMultiSampler();
            fx->setPlayConfigDetails (2, 2, sr, block);
            fx->prepareToPlay (sr, block);
            juce::String err;
            const bool loaded = rs::multiSamplerLoadNow (fx.get(), inst.sfz, err);
            std::cout << inst.name << (inst.builtIn ? " (built in)" : "") << ": " << inst.sfz.getFullPathName() << "  preview " << inst.firstSample().existsAsFile()
                      << "  source " << (rs::multiSamplerSource (fx.get()) == inst.sfz) << (loaded ? "" : "  LOAD FAILED " + err) << "\n";
            ok = ok && loaded && inst.firstSample().existsAsFile();
            for (int note : { 48, 60, 72 })
            {
                // a fresh sampler per note, so the last one's ringing tail isn't in the way
                fx = rs::createMultiSampler();
                fx->setPlayConfigDetails (2, 2, sr, block);
                fx->prepareToPlay (sr, block);
                rs::multiSamplerLoadNow (fx.get(), inst.sfz, err);
                juce::AudioBuffer<float> out (2, (int) (sr * 1.2)); out.clear();
                for (int pos = 0; pos < out.getNumSamples(); pos += block)
                {
                    juce::MidiBuffer m;
                    if (pos == block * 20) m.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                    if (pos == block * 20) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                    juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, juce::jmin (block, out.getNumSamples() - pos));
                    fx->processBlock (view, m);
                }
                auto ad = std::make_shared<rs::AudioData>(); ad->sampleRate = sr; ad->buffer = out;
                const auto an = rs::soundinst::analyse (*ad, "");
                const double got = an.hits.empty() ? 0 : an.hits.front().midi;
                const bool good = std::abs (got - note) < 0.1;
                ok = ok && good;
                std::cout << "   " << rs::soundinst::noteName (note) << " peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " hits " << an.hits.size() << " -> " << juce::String (got, 2) << (good ? "" : "  <-- WRONG") << "\n";
            }
        }
        ok = ok && builtIns == 2;
        std::cout << (ok ? "recorded OK\n" : "recorded FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 3 && juce::String (argv[1]) == "--mkinst")
    {
        // make an instrument from recordings (argv[2..]), then play it and check the pitches
        juce::ScopedJuceInitialiser_GUI gui;
        rs::AudioCache cache;
        std::vector<std::pair<rs::AudioDataPtr, rs::soundinst::Analysis>> src;
        for (int i = 2; i < argc; ++i)
        {
            juce::File f (argv[i]);
            auto a = cache.load (f);
            if (a == nullptr) { std::cout << "couldn't read " << argv[i] << "\n"; return 1; }
            auto an = rs::soundinst::analyse (*a, f.getFileNameWithoutExtension());
            std::cout << f.getFileName() << ": " << an.summary() << "  (noise " << an.noiseDb << " dB, name says root " << an.rootFromName << " class " << an.pitchClassFromName << ")\n";
            for (auto& h : an.hits)
                std::cout << "   hit " << h.start / a->sampleRate << "-" << h.end / a->sampleRate << " s  midi " << h.midi << (h.pitched ? "" : " (no clear pitch)")
                          << "  peak " << h.peakDb << " dB" << (h.sustained ? "  held" : "  dies away") << "\n";
            src.push_back ({ a, an });
        }
        rs::soundinst::Options opt;
        opt.name = juce::SystemStats::getEnvironmentVariable ("RS_INST_NAME", "Test Instrument");
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs_mkinst");
        if (auto d = juce::SystemStats::getEnvironmentVariable ("RS_INST_DIR", {}); d.isNotEmpty()) dir = juce::File (d);
        else dir.deleteRecursively();
        auto res = rs::soundinst::make (src, opt, dir);
        if (res.error.isNotEmpty()) { std::cout << "make failed: " << res.error << "\n"; return 1; }
        std::cout << res.sfz.loadFileAsString() << res.description << "\n";

        const double sr = 48000; const int block = 512;
        auto fx = rs::createMultiSampler();
        fx->setPlayConfigDetails (2, 2, sr, block);
        fx->prepareToPlay (sr, block);
        juce::String err;
        if (! rs::multiSamplerLoadNow (fx.get(), res.sfz, err)) { std::cout << "load failed: " << err << "\n"; return 1; }
        bool ok = true;
        juce::AudioBuffer<float> all (2, (int) (sr * 1.2 * 7));
        all.clear();
        int k = 0;
        for (int note : { 36, 48, 55, 60, 64, 72, 84 })
        {
            juce::AudioBuffer<float> out (2, (int) (sr * 1.2));
            out.clear();
            for (int pos = 0; pos < out.getNumSamples(); pos += block)
            {
                juce::MidiBuffer m;
                if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
                if (pos == block * 40) m.addEvent (juce::MidiMessage::noteOff (1, note), 0);
                juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, juce::jmin (block, out.getNumSamples() - pos));
                fx->processBlock (view, m);
            }
            for (int c = 0; c < 2; ++c) all.copyFrom (c, k * out.getNumSamples(), out, c, 0, out.getNumSamples());
            ++k;
            juce::AudioBuffer<float> seg (2, (int) (sr * 0.3));
            for (int c = 0; c < 2; ++c) seg.copyFrom (c, 0, out, c, (int) (sr * 0.06), seg.getNumSamples());
            auto ad = std::make_shared<rs::AudioData>(); ad->sampleRate = sr; ad->buffer = out;
            const auto an = rs::soundinst::analyse (*ad, "");
            const double got = an.hits.empty() ? 0 : an.hits.front().midi;
            const bool good = std::abs (got - note) < 0.1;
            ok = ok && good;
            std::cout << "  key " << rs::soundinst::noteName (note) << " plays " << juce::String (got, 2) << " peak " << juce::String (juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())), 1)
                      << " dB" << (good ? "" : "   <-- WRONG") << "\n";
        }
        if (argc >= 3)
        {
            auto wavOut = dir.getChildFile ("played.wav");
            std::unique_ptr<juce::OutputStream> os (wavOut.createOutputStream());
            juce::WavAudioFormat wav;
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (16)))
                w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
            std::cout << "played: " << wavOut.getFullPathName() << "\n";
        }
        std::cout << (ok ? "mkinst OK\n" : "mkinst FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--fit")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        namespace af = rs::audiofit;
        bool ok = true;
        auto expect = [&ok] (const juce::String& what, bool cond) { std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n"; ok = ok && cond; };

        // names
        bool mn = false;
        expect ("bpm from 'Funky Loop 120bpm Am'", af::bpmFromName ("Funky Loop 120bpm Am") == 120);
        expect ("bpm from '128_BPM_Bass'", af::bpmFromName ("128_BPM_Bass") == 128);
        expect ("bpm from 'bpm95 groove'", af::bpmFromName ("bpm95 groove") == 95);
        expect ("no bpm in 'Drum Loop'", af::bpmFromName ("Drum Loop") == 0);
        expect ("key from 'Funky Loop 120bpm Am'", af::keyFromName ("Funky Loop 120bpm Am", mn) == 9 && mn);
        expect ("key from 'Pad_C#min_90'", af::keyFromName ("Pad_C#min_90", mn) == 1 && mn);
        expect ("key from 'Keys Gbmaj'", af::keyFromName ("Keys Gbmaj", mn) == 6 && ! mn);
        expect ("key from 'Strings F minor'", af::keyFromName ("Strings F minor", mn) == 5 && mn);
        expect ("no key in 'Bass Drum Big'", af::keyFromName ("Bass Drum Big", mn) == -1);
        expect ("no key in 'Acoustic Guitar'", af::keyFromName ("Acoustic Guitar", mn) == -1);
        expect ("A minor -> C major song: 0 (same notes)", af::semitonesBetween (9, true, 0, false) == 0);
        expect ("A minor -> C minor song: +3", af::semitonesBetween (9, true, 0, true) == 3);
        expect ("E major -> D major: -2", af::semitonesBetween (4, false, 2, false) == -2);

        // a made-up loop: 2 bars at 100 BPM, kick / hat / snare and an A minor chord pattern
        const double sr = 44100, bpm = 100;
        const int len = (int) std::round (8 * 60.0 / bpm * sr);
        rs::AudioData loop; loop.sampleRate = sr; loop.buffer.setSize (2, len); loop.buffer.clear();
        auto add = [&] (int at, std::function<float (double)> f, double dur)
        {
            for (int i = 0; i < (int) (dur * sr) && at + i < len; ++i) { const float v = f (i / sr); loop.buffer.addSample (0, at + i, v); loop.buffer.addSample (1, at + i, v); }
        };
        juce::Random rnd (3);
        for (int b = 0; b < 16; ++b)
        {
            const int at = (int) std::round (b * 0.5 * 60.0 / bpm * sr);
            add (at, [&] (double t) { return 0.15f * (rnd.nextFloat() * 2 - 1) * (float) std::exp (-t * 60); }, 0.08);   // hat
            if (b % 4 == 0) add (at, [] (double t) { return 0.8f * (float) (std::sin (2 * M_PI * (50 + 100 * std::exp (-t * 25)) * t) * std::exp (-t * 8)); }, 0.4);
            if (b % 4 == 2) add (at, [&] (double t) { return 0.4f * (rnd.nextFloat() * 2 - 1) * (float) std::exp (-t * 18); }, 0.2);
        }
        for (int bar = 0; bar < 2; ++bar)
            for (int chord = 0; chord < 2; ++chord)
            {
                const int at = (int) std::round ((bar * 4 + chord * 2) * 60.0 / bpm * sr);
                static const std::vector<int> chords[4] = { { 45, 57, 60, 64, 69 }, { 50, 57, 62, 65, 69 }, { 45, 57, 60, 64, 69 }, { 40, 56, 59, 64, 68 } };   // Am Dm Am E
                const auto notes = chords[bar * 2 + chord];
                add (at, [notes] (double t) { float v = 0; for (int n : notes) v += (float) std::sin (2 * M_PI * 440.0 * std::pow (2.0, (n - 69) / 12.0) * t); return 0.06f * v * (float) std::exp (-t * 0.6); }, 2 * 60.0 / bpm);
            }
        const auto an = af::analyse (loop, "My Loop");
        std::cout << "  detected " << an.bpm << " BPM (confidence " << an.tempoConfidence << "), loop " << an.isLoop << " (" << an.bars << " bars), key "
                  << af::keyName (an.key, an.minor) << " (" << an.keyConfidence << ")\n";
        expect ("tempo 100", std::abs (an.bpm - 100.0) < 0.5);
        expect ("a 2-bar loop", an.isLoop && an.bars == 2);
        expect ("A minor", an.key == 9 && an.minor);

        // stretch to 120 BPM and up 3 semitones: a 440 Hz tone becomes 523 Hz, the loop 2 bars at 120
        rs::AudioData tone; tone.sampleRate = sr; tone.buffer.setSize (2, (int) sr * 2);
        for (int i = 0; i < tone.buffer.getNumSamples(); ++i) { const float v = 0.5f * (float) std::sin (2 * M_PI * 440.0 * i / sr); tone.buffer.setSample (0, i, v); tone.buffer.setSample (1, i, v); }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto st = af::render (tone, 100.0 / 120.0, 3.0);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        if (st != nullptr)
        {
            const double hz = rs::msamp::detectPitchHz (st->buffer, sr);
            std::cout << "  stretched tone: " << st->getLengthSeconds() << " s (want " << 2.0 * 100 / 120 << "), " << hz << " Hz (want 523.3), " << ms << " ms\n";
            expect ("length scaled", std::abs (st->getLengthSeconds() - 2.0 * 100 / 120) < 0.002);
            expect ("pitch +3 semitones", std::abs (1200 * std::log2 (hz / 523.25)) < 8);
            // the stretched level stays steady (no WSOLA gaps)
            float mn = 1e9f, mx = 0;
            for (int b = 4; b < 30; ++b) { const float r = st->buffer.getRMSLevel (0, b * 2048, 2048); mn = std::min (mn, r); mx = std::max (mx, r); }
            expect ("steady level after stretching (" + juce::String (mn, 3) + " .. " + juce::String (mx, 3) + ")", mn > 0.3f && mx < 0.4f);
        }
        auto fitted = af::render (loop, 100.0 / 120.0, 0.0);
        if (fitted != nullptr)
        {
            const auto an2 = af::analyse (*fitted, "");
            std::cout << "  the loop at 120: " << an2.bpm << " BPM, " << fitted->getLengthSeconds() << " s\n";
            expect ("stretched loop reads as 120", std::abs (an2.bpm - 120.0) < 0.6);
        }

        // planning against a song
        {
            rs::AudioCache cache; rs::Project project (cache);
            project.bpm = 120;
            bool adopt = false;
            auto f0 = af::plan (an, project, adopt, true);
            expect ("empty song adopts the loop's tempo", adopt && ! f0.tempo);
            auto t = project.addTrack (rs::Track::Type::Instrument);
            auto c = project.addMidiClip (t->id, 0, 8);
            for (int i = 0; i < 8; ++i) for (int n : { 60, 63, 67 }) c->notes.push_back ({ n + (i % 2 ? 5 : 0), i * 1.0, 1.0, 0.8f });   // C minor-ish
            auto f1 = af::plan (an, project, adopt, true);
            std::cout << "  plan: " << f1.description << "\n";
            expect ("loop stretched to the song's 120", ! adopt && f1.tempo && std::abs (f1.stretch - 100.0 / 120.0) < 1e-6);
            expect ("and moved to C minor (+3)", f1.key && f1.semitones == 3);
        }

        for (int i = 2; i < argc; ++i)
        {
            rs::AudioCache cache;
            if (auto d = cache.load (juce::File (argv[i])))
            {
                const auto t1 = juce::Time::getMillisecondCounterHiRes();
                const auto a = af::analyse (*d, juce::File (argv[i]).getFileNameWithoutExtension());
                std::cout << "  " << juce::File (argv[i]).getFileName() << ": " << a.bpm << " BPM (" << a.tempoConfidence << (a.tempoFromName ? ", from name" : "") << "), loop "
                          << a.isLoop << " " << a.bars << " bars, key " << af::keyName (a.key, a.minor) << " (" << a.keyConfidence << "), "
                          << (juce::Time::getMillisecondCounterHiRes() - t1) << " ms\n";
            }
        }
        std::cout << (ok ? "FIT OK\n" : "FIT FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--match")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        namespace sm = rs::soundmatch;
        bool ok = true;
        auto expect = [&ok] (const juce::String& what, bool cond) { std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n"; ok = ok && cond; };

        // ---- names ----
        struct T { const char* text; int gm; };
        for (auto t : { T { "Acoustic Piano", 0 }, T { "Grand Piano", 0 }, T { "Sub Bass", 39 }, T { "Fretless Bass", 35 }, T { "Bassoon", 70 },
                        T { "Warm Strings", 48 }, T { "String Ensemble", 48 }, T { "Guzheng Height", 107 }, T { "Drum Machine Kit 1", 128 },
                        T { "Percussion - Drum Kits", 128 }, T { "Rhodes Mk1", 4 }, T { "Alien 303", 38 }, T { "Choir Aahs", 52 },
                        T { "Alto Sax", 65 }, T { "Church Organ", 19 }, T { "Nylon Guitar", 24 }, T { "Big Supersaw Lead", 90 },
                        T { "Nightlife", -1 }, T { "MIDI 3", -1 }, T { "Bass Drum", 128 } })
        {
            const int g = sm::gmFromText (t.text);
            expect (juce::String (t.text) + " -> " + (g >= 0 ? sm::gmName (g) : "(nothing)"), g == t.gm);
        }

        // ---- notes ----
        std::vector<sm::NoteInfo> bass, pad, lead, drums, keys, bassInDrumRange;
        for (int i = 0; i < 32; ++i) bass.push_back ({ 36 + (i % 4) * 2, i * 0.5, 0.45, 0.8f });
        for (int i = 0; i < 8; ++i) for (int k : { 60, 64, 67, 71 }) pad.push_back ({ k, i * 4.0, 3.9, 0.6f });
        for (int i = 0; i < 32; ++i) lead.push_back ({ 72 + (i % 5), i * 0.5, 0.45, 0.8f });
        for (int i = 0; i < 16; ++i) { drums.push_back ({ 42, i * 0.5, 0.1, 0.7f }); if (i % 4 == 0) drums.push_back ({ 36, i * 0.5, 0.1, 1.0f }); if (i % 4 == 2) drums.push_back ({ 38, i * 0.5, 0.1, 1.0f }); }
        for (int i = 0; i < 16; ++i) for (int k : { 60, 64, 67 }) keys.push_back ({ k + (i % 3), i * 1.0, 0.5, 0.7f });
        for (int i = 0; i < 32; ++i) bassInDrumRange.push_back ({ 36 + (i % 3) * 2 + (i % 5 == 0 ? 6 : 0), i * 0.25, 0.2, 0.8f });
        expect ("bass line -> " + juce::String (sm::gmName (sm::gmFromNotes (bass))), sm::gmFromNotes (bass) == 33 || sm::gmFromNotes (bass) == 38);
        expect ("long chords -> " + juce::String (sm::gmName (sm::gmFromNotes (pad))), sm::gmFromNotes (pad) == 89);
        expect ("high single notes -> " + juce::String (sm::gmName (sm::gmFromNotes (lead))), sm::gmFromNotes (lead) == 81);
        expect ("drum pattern -> " + juce::String (sm::gmName (sm::gmFromNotes (drums))), sm::gmFromNotes (drums) == 128);
        expect ("short chords -> " + juce::String (sm::gmName (sm::gmFromNotes (keys))), sm::gmFromNotes (keys) == 0);
        expect ("busy bass in the drum range isn't drums", ! sm::notesLookLikeDrums (bassInDrumRange));

        // ---- choices without a SoundFont ----
        auto choose = [] (const char* preset, std::vector<sm::NoteInfo> notes = {}, int gm = -1, bool gmDrums = false)
        {
            sm::Hints h; h.preset = preset; h.notes = std::move (notes); h.gmProgram = gm; h.gmDrums = gmDrums;
            const auto c = sm::match (h);
            std::cout << "    " << sm::describe (h, c) << "  [" << (c.type.isEmpty() ? juce::String ("synth patch ") + juce::String (c.synthPatch) : c.type) << "]\n";
            return c;
        };
        sm::setGmSoundFont ({});
        expect ("piano -> Electric Piano device", choose ("Acoustic Piano").type == "builtin:epiano");
        expect ("drum kit -> RENASOUND Drums", choose ("Drum Machine Kit 1").type == "builtin:drums");
        expect ("sub bass -> RENASYNTH Sub Bass", choose ("Sub Bass").synthPatch == 6);
        expect ("guzheng -> Pluck", choose ("Guzheng Height").synthPatch == 2);
        expect ("Alien 303 -> Acid Bass", choose ("Alien 303").type == "builtin:acid");
        expect ("church organ -> Organ", choose ("Church Organ").type == "builtin:organ");
        expect ("unknown preset playing chords -> Soft Pad", choose ("Nightlife", pad).synthPatch == 1);
        expect ("unknown preset playing a drum beat -> drums", choose ("Nightlife", drums).type == "builtin:drums");
        expect ("GM program 48 -> Warm Strings", choose ("", {}, 48).synthPatch == 11);
        expect ("GM drum channel -> drums", choose ("", {}, -1, true).type == "builtin:drums");

        // ---- installed plugin ----
        {
            juce::PluginDescription d; d.name = "Nightlife"; d.isInstrument = true; d.pluginFormatName = "VST3"; d.fileOrIdentifier = "/x/Nightlife.vst3";
            sm::setInstalledPlugins ({ d });
            expect ("installed plugin is used", [&] { sm::Hints h; h.device = "Nightlife"; h.preset = "Nightlife"; return sm::match (h).type == "plugin"; }());
            sm::setInstalledPlugins ({});
        }

        // ---- a MIDI file ----
        {
            juce::MidiFile mf; mf.setTicksPerQuarterNote (480);
            juce::MidiMessageSequence meta; meta.addEvent (juce::MidiMessage::tempoMetaEvent (500000 * 120 / 96), 0); meta.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
            mf.addTrack (meta);
            auto part = [&] (const char* name, int ch, int program, const std::vector<sm::NoteInfo>& notes)
            {
                juce::MidiMessageSequence q;
                q.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0);
                if (program >= 0) q.addEvent (juce::MidiMessage::programChange (ch, program), 0);
                for (auto& n : notes)
                {
                    q.addEvent (juce::MidiMessage::noteOn (ch, n.pitch, n.velocity), (4.0 + n.start) * 480);
                    q.addEvent (juce::MidiMessage::noteOff (ch, n.pitch), (4.0 + n.start + n.length) * 480);
                }
                q.updateMatchedPairs();
                mf.addTrack (q);
            };
            part ("Piano", 1, 0, keys); part ("Bass", 2, 33, bass); part ("Strings", 3, 48, pad); part ("Drums", 10, -1, drums); part ("Track 5", 4, -1, lead);
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-match-test.mid");
            { f.deleteFile(); juce::FileOutputStream out (f); mf.writeTo (out); }
            expect ("is a MIDI file", rs::isMidiFile (f));
            auto imp = rs::importMidiFile (f);
            std::cout << "  midi import ok=" << imp.ok << " " << imp.error << " | " << imp.summary << "\n";
            for (auto& n : imp.notes) std::cout << "    " << n << "\n";
            expect ("5 tracks at 96 BPM", imp.ok && imp.numTracks == 5 && std::abs (imp.bpm - 96.0) < 0.01);
            if (imp.ok)
            {
                rs::AudioCache cache; rs::Project project (cache); rs::AudioEngine engine (project);
                project.fromXml (*imp.project);
                juce::StringArray kinds;
                for (auto& t : project.tracks)
                    kinds.add (t->name + "=" + (t->instrument != nullptr && t->instrument->processor != nullptr ? t->instrument->processor->getName() : juce::String ("?")));
                std::cout << "  loaded: " << kinds.joinIntoString (", ") << "\n";
                expect ("clip starts on bar 2", project.tracks.size() == 5 && std::abs (project.tracks[0]->clips[0]->startBeat - 4.0) < 1e-6);
                expect ("drums track got drums", project.tracks.size() == 5 && project.tracks[3]->instrument != nullptr
                        && project.tracks[3]->instrument->type == "builtin:drums");
                juce::String err;
                auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-match-test.wav");
                const bool r = engine.renderToFile (wav, err);
                std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (wav));
                if (r && rd != nullptr)
                {
                    juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
                    rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
                    std::cout << "  rendered " << rd->lengthInSamples / rd->sampleRate << " s, rms " << b.getRMSLevel (0, 0, b.getNumSamples()) << "\n";
                    expect ("MIDI file plays", b.getRMSLevel (0, 0, b.getNumSamples()) > 0.01);
                }
                // merging into a song
                auto xml = project.toXml();
                int id = 5000;
                const int added = rs::appendImportedTracks (*xml, *imp.project, 8.0, id);
                project.fromXml (*xml);
                expect ("merged: 10 tracks, new clips 8 beats later", added == 5 && project.tracks.size() == 10
                        && std::abs (project.tracks[5]->clips[0]->startBeat - 12.0) < 1e-6);
            }
        }

        // ---- with a General MIDI SoundFont ----
        if (argc >= 3 && juce::File (argv[2]).hasFileExtension ("sf2"))
        {
            const juce::File font (argv[2]);
            std::cout << "  " << font.getFileName() << " is a General MIDI bank: " << (sm::isGeneralMidiBank (font) ? "yes" : "no") << "\n";
            sm::setGmSoundFont (font);
            const auto piano = choose ("Acoustic Piano");
            expect ("piano -> SoundFont piano", piano.type == "builtin:multisampler");
            expect ("organ still -> RENASOUND Organ", choose ("Church Organ").type == "builtin:organ");
            const auto kit = choose ("", {}, -1, true);
            expect ("drums -> SoundFont kit", kit.type == "builtin:multisampler");
            sm::setGmSoundFont ({});
        }

        // ---- real Mixcraft projects ----
        for (int i = 3; i < argc; ++i)
        {
            auto imp = rs::importMixcraftProject (juce::File (argv[i]));
            std::cout << "  " << juce::File (argv[i]).getFileName() << ": " << imp.summary << "\n";
            for (auto& n : imp.notes) std::cout << "    " << n << "\n";
            expect ("every instrument track matched", imp.ok && (imp.numMatchedSounds > 0 || imp.numMidiClips == 0));
        }
        std::cout << (ok ? "MATCH OK\n" : "MATCH FAILED\n");
        return ok ? 0 : 1;
    }

    if (argc >= 2 && juce::String (argv[1]) == "--fxnames")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        for (auto* n : { "FabFilter Pro-Q 3", "FabFilter Pro-C 2", "FabFilter Pro-L 2", "FabFilter Pro-R", "Valhalla VintageVerb", "ValhallaDelay", "Waves CLA-76",
                         "Waves L2", "Waves C4", "Waves SSL G-Master Buss Compressor", "Soundtoys Decapitator", "Soundtoys EchoBoy", "OTT", "LFOTool",
                         "Kickstart 2", "iZotope RX 10 De-click", "Antares Auto-Tune Pro", "TAL-Vocoder-2", "Ozone Imager", "Waves H-Delay", "TDR Nova",
                         "TDR Kotelnikov", "Pultec EQP-1A", "Classic Flanger", "Classic Phaser", "Classic Reverb", "Classic Auto-Filter", "Classic Gate",
                         "Classic Limiter", "Classic EQ", "Mixcraft Vocal Tuner", "SPAN", "Voxengo Boogex", "Trance Gate", "TAL-Chorus-LX", "RC-20 Retro Color",
                         "Space Echo", "TAL-Dub-X", "Spring Reverb", "Rotary Speaker", "VocalZap", "Sausage Fattener", "Wahman", "Twin Delay", "UpStereo" })
            std::cout << n << " -> " << rs::fxmatch::builtinFor (n) << "\n";
        return 0;
    }
    if (argc >= 4 && juce::String (argv[1]) == "--mixcraft")
    {
        auto imp = juce::File (argv[2]).hasFileExtension ("als") ? rs::importAbletonProject (juce::File (argv[2]))
                                                                 : rs::importMixcraftProject (juce::File (argv[2]));
        std::cout << "mixcraft import ok=" << imp.ok << " " << imp.error << " | " << imp.summary
                  << " | notes " << imp.numNotes << " | missing " << imp.missingFiles.size() << ": "
                  << imp.missingFiles.joinIntoString (", ").substring (0, 300) << " | " << imp.notes.joinIntoString (" / ") << "\n";
        if (! imp.ok) return 1;
        if (auto libs = juce::SystemStats::getEnvironmentVariable ("RS_LIBRARY", {}); libs.isNotEmpty())
        {
            juce::Array<juce::File> folders;
            for (auto& d : juce::StringArray::fromTokens (libs, ";", "")) folders.add (juce::File (d));
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto rep = rs::soundreplace::findAndPlace (imp, folders);
            std::cout << "stand-ins in " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0) << " ms\n";
            for (auto& r : rep)
                std::cout << "  MISSING " << r.missing << "  = " << r.what << "\n      -> " << (r.with == juce::File() ? juce::String ("(nothing close)") : r.with.getFileName())
                          << (r.exact ? "  EXACT" : "") << "  [" << r.because << "]  clips " << r.clipsPlaced << "\n";
            std::cout << "notes: " << imp.notes.joinIntoString (" / ") << "\n";
        }
        rs::AudioCache cache;
        rs::Project project (cache);
        rs::AudioEngine engine (project);
        project.fromXml (*imp.project);
        int clips = 0, fades = 0;
        for (auto& t : project.tracks)
        {
            std::cout << "  " << (t->type == rs::Track::Type::Audio ? "audio " : "instr ") << t->name << "  vol " << t->volume
                      << " pan " << t->pan << (t->mute ? " MUTED" : "") << "  clips " << t->clips.size();
            for (auto& l : t->automation) std::cout << "  [lane " << l.getId() << " " << l.points.size() << " pts, v@8=" << l.valueAt (8.0) << "]";
            std::cout << "\n";
            for (auto& f : t->fx)
            {
                std::cout << "      fx " << f->type << (f->processor != nullptr ? "" : " (NOT LOADED)") << (f->bypassed.load() ? " bypassed" : "");
                if (f->processor != nullptr)
                    for (auto* prm : f->processor->getParameters())
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && std::abs (rp->getValue() - rp->getDefaultValue()) > 0.001f)
                            std::cout << " " << rp->getParameterID() << "=" << rp->getCurrentValueAsText();
                std::cout << "\n";
            }
            for (auto& c : t->clips) { ++clips; fades += c->fadeInSeconds > 0; }
        }
        for (auto& f : project.masterFx) std::cout << "  master fx " << f->type << (f->processor != nullptr ? "" : " (NOT LOADED)") << "\n";
        std::cout << "loaded clips " << clips << ", crossfades " << fades << ", bpm " << project.bpm << ", end beat " << project.getEndBeat() << "\n";
        juce::String err;
        const bool rendered = engine.renderToFile (juce::File (argv[3]), err);
        std::unique_ptr<juce::AudioFormatReader> rd (cache.formats.createReaderFor (juce::File (argv[3])));
        if (rendered && rd != nullptr)
        {
            juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
            rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
            std::cout << "rendered " << rd->lengthInSamples / rd->sampleRate << " s, peak " << b.getMagnitude (0, b.getNumSamples())
                      << ", rms " << b.getRMSLevel (0, 0, b.getNumSamples()) << "\n";
        }
        else std::cout << "render failed: " << err << "\n";
        return 0;
    }

    if (argc < 3) { std::cerr << "usage: RenderTest project.renasound out.wav\n"; return 2; }

    // ---- pitch editor DSP: a voice-like test signal with three notes ----
    {
        const double sr = 44100.0;
        auto voice = std::make_shared<rs::AudioData>();
        voice->sampleRate = sr;
        voice->buffer.setSize (2, (int) (sr * 3.0));
        voice->buffer.clear();
        const float notesMidi[] = { 57.0f, 60.3f, 63.8f };   // A3, C4 a bit sharp, E4 a bit flat
        double phase = 0;
        juce::Random rnd (1);
        for (int i = 0; i < voice->buffer.getNumSamples(); ++i)
        {
            const double t = i / sr;
            const int n = (int) (t / 1.0);
            const double inNote = t - n;
            const float env = inNote < 0.85 ? (float) juce::jmin (1.0, inNote / 0.02) : 0.0f;   // gaps between notes
            const double midi = notesMidi[n] + 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * t);  // vibrato
            const double f = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
            phase += f / sr;
            float v = 0;
            for (int h = 1; h < 12; ++h) v += (float) (std::sin (2 * juce::MathConstants<double>::pi * phase * h) / h) * (h == 3 || h == 4 ? 1.6f : 1.0f);
            v *= 0.2f * env;
            voice->buffer.setSample (0, i, v);
            voice->buffer.setSample (1, i, v);
        }
        auto an = rs::pitchdsp::analyse (*voice);
        std::cout << "pitch: found " << an->notes.size() << " notes:";
        for (auto& n : an->notes) std::cout << " " << n.detected << " (" << n.start / sr << "-" << n.end / sr << "s)";
        std::cout << "\n";

        auto notes = an->notes;
        if (notes.size() == 3)
        {
            notes[0].shift = 2.0f;                                                    // A3 -> B3
            notes[1].shift = rs::pitchdsp::snapToScale (notes[1].detected, 0, 0) - notes[1].detected;   // to C4
            notes[2].shift = rs::pitchdsp::snapToScale (notes[2].detected, 0, 0) - notes[2].detected;   // to E4
            notes[2].drift = 1.0f;                                                    // and flatten its vibrato
            auto out = rs::pitchdsp::render (*voice, *an, notes);
            auto an2 = rs::pitchdsp::analyse (*out);
            std::cout << "after edit:";
            for (auto& n : an2->notes) std::cout << " " << n.detected;
            // vibrato depth of the last note before / after
            auto depth = [] (const rs::PitchAnalysis& a, double t0, double t1)
            {
                float lo = 200, hi = 0;
                for (int f = a.frameAt ((juce::int64) (t0 * 44100)); f < a.frameAt ((juce::int64) (t1 * 44100)); ++f)
                    if (a.voiced (f)) { lo = std::min (lo, a.pitch[(size_t) f]); hi = std::max (hi, a.pitch[(size_t) f]); }
                return hi - lo;
            };
            std::cout << "\nvibrato on 3rd note: before " << depth (*an, 2.2, 2.7) << " st, after " << depth (*an2, 2.2, 2.7)
                      << " st;  level before " << voice->buffer.getRMSLevel (0, 0, voice->buffer.getNumSamples())
                      << " after " << out->buffer.getRMSLevel (0, 0, out->buffer.getNumSamples()) << "\n";
            juce::WavAudioFormat wav;
            for (auto [name, buf] : { std::pair<const char*, juce::AudioBuffer<float>*> { "pitch_before.wav", &voice->buffer }, { "pitch_after.wav", &out->buffer } })
            {
                std::unique_ptr<juce::OutputStream> os (juce::File (argv[2]).getSiblingFile (name).createOutputStream());
                juce::File (argv[2]).getSiblingFile (name).deleteFile();
                os = juce::File (argv[2]).getSiblingFile (name).createOutputStream();
                auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (16));
                w->writeFromAudioSampleBuffer (*buf, 0, buf->getNumSamples());
            }
        }
    }

    rs::AudioCache cache;
    rs::Project project (cache);
    rs::AudioEngine engine (project);

    if (! project.load (juce::File (argv[1]))) { std::cerr << "load failed\n"; return 1; }
    std::cout << "tracks: " << project.tracks.size() << "  end beat: " << project.getEndBeat() << "\n";

    juce::String err;
    if (! engine.renderToFile (juce::File (argv[2]), err)) { std::cerr << "render failed: " << err << "\n"; return 1; }

    std::unique_ptr<juce::AudioFormatReader> r (cache.formats.createReaderFor (juce::File (argv[2])));
    juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    std::cout << "rendered seconds: " << r->lengthInSamples / r->sampleRate
              << "  peak: " << b.getMagnitude (0, b.getNumSamples())
              << "  rms 0-4s: " << b.getRMSLevel (0, 0, (int) (4 * r->sampleRate)) << "\n";

    // per-track solo renders to check each one makes sound
    for (auto& t : project.tracks)
    {
        for (auto& o : project.tracks) o->solo = (o == t);
        auto f = juce::File (argv[2]).getSiblingFile ("solo_" + t->name + ".wav");
        engine.renderToFile (f, err);
        std::unique_ptr<juce::AudioFormatReader> rr (cache.formats.createReaderFor (f));
        juce::AudioBuffer<float> bb (2, (int) rr->lengthInSamples);
        rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, true);
        std::cout << "  " << t->name << " peak " << bb.getMagnitude (0, bb.getNumSamples()) << "\n";
    }
    for (auto& o : project.tracks) o->solo = false;

    // editing + undo
    auto midi = project.tracks[1]->clips[0];
    const auto notesBefore = midi->notes.size();
    project.beginEdit();
    auto right = project.splitClip (midi->id, 8.0);
    std::cout << "split: left notes " << project.findClip (midi->id)->notes.size() << ", right notes " << (right ? right->notes.size() : 0) << "\n";
    project.undo();
    std::cout << "after undo: clips " << project.tracks[1]->clips.size() << ", notes " << project.findClip (midi->id)->notes.size()
              << " (was " << notesBefore << ")\n";
    project.redo();
    std::cout << "after redo: clips " << project.tracks[1]->clips.size() << "\n";

    // ---- simulated recording: feed fake input into the audio callback ----
    auto vocals = project.tracks[3];
    auto pads = project.tracks[1];
    pads->armed = true;
    engine.liveInputTrackId = pads->id;
    engine.setPositionBeats (4.0);
    engine.startRecording();
    std::cout << "recording: " << engine.isRecording() << "\n";

    const int block = 512;
    std::vector<float> inL (block), inR (block), outL (block), outR (block);
    const float* ins[] = { inL.data(), inR.data() };
    float* outs[] = { outL.data(), outR.data() };
    double phase = 0;
    for (int b = 0; b < 44100 * 2 / block; ++b)
    {
        for (int i = 0; i < block; ++i) { inL[(size_t) i] = inR[(size_t) i] = 0.5f * (float) std::sin (phase); phase += 2 * juce::MathConstants<double>::pi * 440.0 / 44100.0; }
        if (b == 10) engine.keyboardState.noteOn (1, 64, 0.9f);
        if (b == 60) engine.keyboardState.noteOff (1, 64, 0.0f);
        engine.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, {});
    }
    engine.stop();
    std::cout << "after stop: vocals clips " << vocals->clips.size();
    if (! vocals->clips.empty() && vocals->clips[0]->audio != nullptr)
        std::cout << " start " << vocals->clips[0]->startBeat << " len " << vocals->clips[0]->lengthSeconds << "s peak "
                  << vocals->clips[0]->audio->buffer.getMagnitude (0, vocals->clips[0]->audio->buffer.getNumSamples())
                  << " file " << vocals->clips[0]->audio->file.getFileName();
    std::cout << "\npads clips " << pads->clips.size();
    if (pads->clips.size() > 2)
    {
        auto& c = pads->clips.back();
        std::cout << " new clip start " << c->startBeat << " notes " << c->notes.size();
        if (! c->notes.empty()) std::cout << " pitch " << c->notes[0].pitch << " at " << c->notes[0].start << " len " << c->notes[0].length;
    }
    std::cout << "\n";
    if (! vocals->clips.empty() && vocals->clips[0]->audio != nullptr) vocals->clips[0]->audio->file.deleteFile();

    // ---- every built-in effect, alone on the drums, then all on the master ----
    auto drums = project.tracks[0];
    for (auto& t : project.tracks) t->solo = (t == drums);
    for (auto& info : rs::getBuiltinFxList())
    {
        juce::String e;
        auto slot = engine.createFx ("builtin:" + info.id, nullptr, e);
        project.addFx (drums->id, slot);
        auto f = juce::File (argv[2]).getSiblingFile ("fx_" + info.id + ".wav");
        engine.renderToFile (f, e);
        std::unique_ptr<juce::AudioFormatReader> rr (cache.formats.createReaderFor (f));
        juce::AudioBuffer<float> bb (2, (int) rr->lengthInSamples);
        rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, true);
        bool finite = true;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < bb.getNumSamples(); ++i) finite = finite && std::isfinite (bb.getSample (ch, i));
        const int tail = (int) (rr->sampleRate * 8.5);
        std::cout << "  fx " << info.name << ": peak " << bb.getMagnitude (0, bb.getNumSamples())
                  << " rms " << bb.getRMSLevel (0, 0, (int) (4 * rr->sampleRate))
                  << " tail-rms " << bb.getRMSLevel (0, tail, bb.getNumSamples() - tail)
                  << (finite ? "" : " NON-FINITE!") << "\n";
        project.removeFx (drums->id, slot);
    }
    for (auto& t : project.tracks) t->solo = false;

    // settings persist through save / load, and undo keeps the same effect object
    {
        juce::String e;
        auto eq = engine.createFx ("builtin:eq", nullptr, e);
        dynamic_cast<rs::BuiltinFx*> (eq->processor.get())->state.getParameter ("lowGain")->setValueNotifyingHost (0.9f);
        project.addFx (drums->id, eq);
        project.addFx (-1, engine.createFx ("builtin:reverb", nullptr, e));
        auto saved = juce::File (argv[2]).getSiblingFile ("fx-test.renasound");
        project.save (saved);
        project.beginEdit();
        project.tracks[0]->volume = 0.1f;
        project.undo();
        std::cout << "undo kept same EQ object: " << (project.tracks[0]->fx.size() == 1 && project.tracks[0]->fx[0] == eq) << "\n";
        rs::Project p2 (cache);
        p2.createFx = project.createFx;
        p2.load (saved);
        auto* eq2 = dynamic_cast<rs::BuiltinFx*> (p2.tracks[0]->fx[0]->processor.get());
        std::cout << "reloaded: track fx " << p2.tracks[0]->fx.size() << ", master fx " << p2.masterFx.size()
                  << ", EQ low gain " << eq2->param ("lowGain") << " dB\n";
    }

    // ---- pitch edits survive save / load ----
    {
        auto clip = project.tracks[0]->clips[0];
        clip->pitch.active = true;
        clip->pitch.key = 9;
        clip->pitch.notes.push_back ({ 1000, 9000, 57.2f, 1.8f, 0.5f, 0.7f });
        auto saved = juce::File (argv[2]).getSiblingFile ("pitch-test.renasound");
        project.save (saved);
        rs::Project p4 (cache);
        p4.load (saved);
        auto& pe = p4.tracks[0]->clips[0]->pitch;
        std::cout << "pitch reload: active " << pe.active << " key " << pe.key << " notes " << pe.notes.size()
                  << " shift " << (pe.notes.empty() ? 0 : pe.notes[0].shift) << " same hash " << (pe.hash() == clip->pitch.hash()) << "\n";
        clip->pitch = {};
    }

    // ---- automation: fade the drums in over 4 bars, pan them hard left, automate an EQ ----
    {
        auto drumsT = project.tracks[0];
        for (auto& t : project.tracks) t->solo = (t == drumsT);
        drumsT->fx.clear();
        juce::String e;
        auto eq = engine.createFx ("builtin:eq", nullptr, e);
        project.addFx (drumsT->id, eq);
        rs::AutomationLane vol;            vol.points = { { 0.0, 0.0f }, { 16.0, rs::AutomationLane::volumeToValue (1.0f) } };
        rs::AutomationLane pan;            pan.kind = rs::AutomationLane::Kind::Pan; pan.points = { { 0.0, 0.0f } };
        auto eqLane = rs::AutomationLane::fromId ("fx:" + juce::String (eq->uid) + ":0");   // EQ low cut
        eqLane.points = { { 0.0, 0.0f }, { 16.0, 0.0f } };
        drumsT->automation = { vol, pan, eqLane };
        auto f = juce::File (argv[2]).getSiblingFile ("automation.wav");
        engine.renderToFile (f, e);
        std::unique_ptr<juce::AudioFormatReader> rr (cache.formats.createReaderFor (f));
        juce::AudioBuffer<float> bb (2, (int) rr->lengthInSamples);
        rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, true);
        const int sec = (int) rr->sampleRate;
        std::cout << "automation: L rms 0-1s " << bb.getRMSLevel (0, 0, sec) << ", 3-4s " << bb.getRMSLevel (0, 3 * sec, sec)
                  << ", 7-8s " << bb.getRMSLevel (0, 7 * sec, sec) << "; R rms 7-8s " << bb.getRMSLevel (1, 7 * sec, sec) << "\n";
        auto saved = juce::File (argv[2]).getSiblingFile ("auto-test.renasound");
        project.save (saved);
        rs::Project p5 (cache);
        p5.createFx = project.createFx;
        p5.load (saved);
        auto& a = p5.tracks[0]->automation;
        std::cout << "automation reload: lanes " << a.size() << (a.size() == 3 ? (" ids " + a[0].getId() + ", " + a[1].getId() + ", " + a[2].getId()) : juce::String())
                  << ", fx uid kept " << (p5.tracks[0]->fx.size() == 1 && p5.tracks[0]->getAutomationParameter (a[2]) != nullptr) << "\n";
        drumsT->automation.clear();
        drumsT->fx.clear();
        for (auto& t : project.tracks) t->solo = false;
    }

    // ---- third-party VST3 plugin (path given as 3rd argument) ----
    if (argc > 3)
    {
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* fmt : engine.pluginHost.formats.getFormats())
            fmt->findAllTypesForFile (found, argv[3]);
        std::cout << "plugin descriptions found: " << found.size() << "\n";
        if (! found.isEmpty())
        {
            juce::String e;
            auto slot = engine.createFx ("plugin", found[0], e);
            std::cout << "loaded plugin: " << (slot != nullptr ? slot->getName() : "FAILED " + e) << "\n";
            if (slot != nullptr)
            {
                project.tracks[0]->fx.clear();
                project.masterFx.clear();
                drums = project.tracks[0];   // the undo above rebuilt the track objects
                for (auto& t : project.tracks) t->solo = (t == drums);
                const float before = [&] {
                    auto f = juce::File (argv[2]).getSiblingFile ("vst_before.wav"); engine.renderToFile (f, e);
                    std::unique_ptr<juce::AudioFormatReader> rr (cache.formats.createReaderFor (f));
                    juce::AudioBuffer<float> bb (2, (int) rr->lengthInSamples); rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, true);
                    return bb.getRMSLevel (0, 0, bb.getNumSamples()); }();
                project.addFx (drums->id, slot);
                auto f = juce::File (argv[2]).getSiblingFile ("vst_after.wav"); engine.renderToFile (f, e);
                std::unique_ptr<juce::AudioFormatReader> rr (cache.formats.createReaderFor (f));
                juce::AudioBuffer<float> bb (2, (int) rr->lengthInSamples); rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, true);
                std::cout << "rms without plugin " << before << ", with plugin " << bb.getRMSLevel (0, 0, bb.getNumSamples()) << "\n";

                // plugin state round-trip through a saved project
                auto saved = juce::File (argv[2]).getSiblingFile ("vst-test.renasound");
                project.save (saved);
                rs::Project p3 (cache);
                p3.createFx = project.createFx;
                p3.load (saved);
                std::cout << "reloaded plugin: " << (p3.tracks[0]->fx.empty() ? "none" : p3.tracks[0]->fx[0]->getName()) << "\n";
            }
        }
    }
    return 0;
}
