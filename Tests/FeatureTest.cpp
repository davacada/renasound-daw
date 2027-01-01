// RenderTest modes for tempo changes and markers, sends / returns, audio quantize and tidying recordings
#include <JuceHeader.h>
#include "../Source/Model.h"
#include "../Source/AudioEngine.h"
#include "../Source/ClipOps.h"
#include "../Source/MidiImport.h"
#include "../Source/Effects.h"
#include <iostream>

namespace
{
    using namespace rs;

    bool check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        return ok;
    }

    juce::File writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    // short noise bursts (a percussive hit each) at the given times, over a quiet hum
    juce::AudioBuffer<float> hitsAt (const std::vector<double>& times, double sr, double length)
    {
        juce::AudioBuffer<float> b (2, (int) (length * sr));
        b.clear();
        juce::Random rnd (3);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float hum = 0.01f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * i / sr);
            b.setSample (0, i, hum); b.setSample (1, i, hum);
        }
        for (double t : times)
        {
            const int a = (int) std::lround (t * sr), len = (int) (0.06 * sr);
            for (int i = 0; i < len && a + i < b.getNumSamples(); ++i)
            {
                const float env = std::exp (-(float) i / (float) (0.012 * sr));
                const float v = 0.6f * env * (rnd.nextFloat() * 2.0f - 1.0f);
                b.addSample (0, a + i, v); b.addSample (1, a + i, v);
            }
        }
        return b;
    }

    // the first sample after `from` whose level jumps (an onset), in seconds; -1 if none
    double firstOnset (const juce::AudioBuffer<float>& b, double sr, double from, double to, float threshold = 0.05f)
    {
        for (int i = (int) (from * sr); i < juce::jmin (b.getNumSamples(), (int) (to * sr)); ++i)
            if (std::abs (b.getSample (0, i)) > threshold) return i / sr;
        return -1;
    }
}

int featureTests (int argc, char** argv)
{
    juce::ignoreUnused (argc);
    const juce::String mode (argv[1]);

    if (mode == "--feattempo")
    {
        bool ok = true;
        std::cout << "tempo map\n";
        AudioCache cache; Project p (cache);
        p.bpm = 120;
        p.setTempoAt (8.0, 60.0);
        ok &= check (std::abs (p.secondsAt (8) - 4.0) < 1e-9 && std::abs (p.secondsAt (12) - 8.0) < 1e-9, "120 BPM for 8 beats is 4 s; 4 beats at 60 BPM 4 s more");
        ok &= check (std::abs (p.beatAt (6.0) - 10.0) < 1e-9 && std::abs (p.beatAt (2.0) - 4.0) < 1e-9, "seconds back to beats");
        p.setTempoAt (16.0, 180.0);
        juce::Random rnd (1);
        double worst = 0;
        for (int i = 0; i < 1000; ++i) { const double b = rnd.nextDouble() * 64; worst = juce::jmax (worst, std::abs (p.beatAt (p.secondsAt (b)) - b)); }
        ok &= check (worst < 1e-9, "beats -> seconds -> beats round trip (worst " + juce::String (worst) + ")");
        ok &= check (p.bpmAt (3) == 120 && p.bpmAt (8) == 60 && p.bpmAt (15.9) == 60 && p.bpmAt (40) == 180, "tempo at a beat");
        p.moveTempoChange (16.0, 20.0);
        ok &= check (p.tempoChanges.size() == 2 && p.tempoChanges[1].beat == 20.0, "a change moves");
        p.removeTempoChange (20.0);
        ok &= check (p.tempoChanges.size() == 1, "a change goes");
        p.setTempoAt (0.0, 100.0);
        ok &= check (p.bpm == 100 && p.tempoChanges.size() == 1, "a change at 0 sets the starting tempo");
        p.bpm = 120;

        std::cout << "markers and saving\n";
        const int m1 = p.addMarker (16, "Chorus");
        p.addMarker (0, "Intro");
        ok &= check (p.markers.size() == 2 && p.markers[0].name == "Intro" && p.markers[1].id == m1, "markers sorted by beat");
        auto xml = p.toXml();
        AudioCache cache2; Project q (cache2);
        q.fromXml (*xml);
        ok &= check (q.tempoChanges.size() == 1 && q.tempoChanges[0].bpm == 60 && q.markers.size() == 2 && q.markers[1].name == "Chorus"
                     && q.markers[1].colour == p.markers[1].colour, "tempo changes and markers save and load");
        const int after = q.addMarker (4);
        ok &= check (after > m1, "ids after loading don't clash");

        std::cout << "playing across a tempo change\n";
        AudioCache cache3; Project s (cache3); AudioEngine engine (s);
        s.bpm = 120;
        s.setTempoAt (8.0, 60.0);
        engine.setPositionBeats (10.0);
        ok &= check (std::abs (engine.getPositionBeats() - 10.0) < 1e-9, "the playhead keeps its beat");
        // an audio clip of hits every 0.5 s from 0: placed at beat 10 (6 s into the song, at 60 BPM)
        const double sr = 48000;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-tempo");
        dir.deleteRecursively(); dir.createDirectory();
        auto f = writeWav (dir.getChildFile ("hits.wav"), hitsAt ({ 0.0, 1.0 }, sr, 2.0), sr);
        auto t = s.addTrack (Track::Type::Audio);
        auto c = s.addAudioClip (t->id, f, 10.0);
        ok &= check (std::abs (c->getEndBeat (s.tempo()) - 12.0) < 1e-6, "2 s of audio at 60 BPM covers 2 beats");
        auto c2 = s.addAudioClip (t->id, f, 6.0);   // starts at 120, runs across the change
        ok &= check (std::abs (c2->getEndBeat (s.tempo()) - 9.0) < 1e-6, "across the change: 1 s = 2 beats at 120, then 1 s = 1 beat at 60");
        // MIDI: a note on beat 12 sounds at 8 s
        auto it = s.addTrack (Track::Type::Instrument);
        juce::String e;
        if (auto syn = engine.createFx ("builtin:epiano", nullptr, e)) s.setInstrument (it->id, syn);
        auto mc = s.addMidiClip (it->id, 12.0, 2.0);
        MidiNote n; n.pitch = 72; n.start = 0; n.length = 1; n.velocity = 1.0f; mc->notes.push_back (n);
        engine.prepareAllOffline();
        juce::AudioBuffer<float> out;
        s.findTrack (it->id)->mute = true;
        ok &= engine.renderMix (out, 0, false, {}, e);
        const double rate = engine.getSampleRate();
        const double a1 = firstOnset (out, rate, 0.0, 20.0), a2 = firstOnset (out, rate, 3.5, 20.0), a3 = firstOnset (out, rate, 5.5, 20.0);
        ok &= check (std::abs (a1 - 3.0) < 0.003, "audio clip at beat 6 starts at 3.0 s (got " + juce::String (a1, 4) + ")");
        ok &= check (std::abs (a2 - 4.0) < 0.003, "its second hit plays 1 s later, at 4.0 s (got " + juce::String (a2, 4) + ")");
        ok &= check (std::abs (a3 - 6.0) < 0.003, "audio clip at beat 10 starts at 6.0 s (got " + juce::String (a3, 4) + ")");
        s.findTrack (it->id)->mute = false;
        s.findTrack (t->id)->mute = true;
        ok &= engine.renderMix (out, 0, false, {}, e);
        const double note = firstOnset (out, rate, 0.0, 20.0, 0.01f);
        ok &= check (std::abs (note - 8.0) < 0.01, "MIDI note on beat 12 sounds at 8.0 s (got " + juce::String (note, 4) + ")");
        ok &= check (std::abs (s.secondsAt (s.getEndBeat()) - 10.0) < 1e-6, "the song's length in seconds follows the tempo");

        std::cout << "a MIDI file's tempo changes\n";
        {
            juce::MidiFile mf;
            mf.setTicksPerQuarterNote (480);
            juce::MidiMessageSequence tempo, notes;
            tempo.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);           // 120
            tempo.addEvent (juce::MidiMessage::tempoMetaEvent (1000000), 8 * 480);    // 60 from beat 8
            mf.addTrack (tempo);
            notes.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            notes.addEvent (juce::MidiMessage::noteOff (1, 60), 12 * 480);
            mf.addTrack (notes);
            auto mid = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-tempo.mid");
            { mid.deleteFile(); juce::FileOutputStream os (mid); mf.writeTo (os); }
            auto imp = importMidiFile (mid);
            AudioCache c4; Project m (c4);
            if (imp.ok) m.fromXml (*imp.project);
            ok &= check (imp.ok && m.bpm == 120 && m.tempoChanges.size() == 1 && m.tempoChanges[0].beat == 8.0 && m.tempoChanges[0].bpm == 60,
                         "imported: 120 BPM, then 60 from beat 8");
        }
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--featclipgain")
    {
        // the Editor's Clip box: a clip's own gain, in playback, in a rendered part, and in the project file
        bool ok = true;
        AudioCache cache; Project p (cache); AudioEngine engine (p);
        p.bpm = 120;
        const double sr = 48000;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-clipgain");
        dir.deleteRecursively(); dir.createDirectory();
        juce::AudioBuffer<float> tone (2, (int) (sr * 2));
        for (int i = 0; i < tone.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) tone.setSample (ch, i, 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / sr));
        auto f = writeWav (dir.getChildFile ("tone.wav"), tone, sr);
        auto t = p.addTrack (Track::Type::Audio);
        t->volume = 1.0f;
        auto c = p.addAudioClip (t->id, f, 0);
        juce::String e;
        engine.prepareAllOffline();
        auto rms = [&]
        {
            juce::AudioBuffer<float> out;
            ok &= engine.renderMix (out, 0, false, {}, e);
            const double rate = engine.getSampleRate();
            return out.getRMSLevel (0, (int) (0.5 * rate), (int) (1.0 * rate));
        };
        const float a0 = rms();
        c->gainDb = -6.0f;
        const float a6 = rms();
        ok &= check (std::abs (juce::Decibels::gainToDecibels (a6 / a0) + 6.0f) < 0.05f, "clip gain -6 dB plays 6 dB quieter (" + juce::String (juce::Decibels::gainToDecibels (a6 / a0), 2) + " dB)");
        auto xml = p.toXml();
        AudioCache cache2; Project q (cache2);
        q.fromXml (*xml);
        ok &= check (! q.tracks.empty() && ! q.tracks[0]->clips.empty() && std::abs (q.tracks[0]->clips[0]->gainDb + 6.0f) < 1.0e-4f, "the gain is saved with the project");
        c->gainDb = 0.0f;
        auto xml0 = p.toXml();
        ok &= check (! xml0->toString().contains ("gain=\""), "0 dB isn't written (older versions read the file the same)");
        std::cout << (ok ? "ALL OK" : "SOME FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--featsends")
    {
        bool ok = true;
        AudioCache cache; Project p (cache); AudioEngine engine (p);
        p.bpm = 120;
        const double sr = 48000;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-sends");
        dir.deleteRecursively(); dir.createDirectory();
        juce::AudioBuffer<float> tone (2, (int) (sr * 2));
        for (int i = 0; i < tone.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) tone.setSample (ch, i, 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / sr));
        auto f = writeWav (dir.getChildFile ("tone.wav"), tone, sr);
        auto t = p.addTrack (Track::Type::Audio);
        t->volume = 1.0f;
        p.addAudioClip (t->id, f, 0);
        auto other = p.addTrack (Track::Type::Audio);   // a silent track: the return mustn't open for it
        juce::String e;
        engine.prepareAllOffline();
        auto rms = [&] (bool& good)
        {
            juce::AudioBuffer<float> out;
            good &= engine.renderMix (out, 0, false, {}, e);
            const double rate = engine.getSampleRate();
            return out.getRMSLevel (0, (int) (0.5 * rate), (int) (1.0 * rate));
        };
        const float dry = rms (ok);
        auto r = p.addReturn ("Bus", {});
        ok &= check (r != nullptr && r->isReturn && r->isSubmix && ! r->isGroup(), "a return track");
        p.setSend (t->id, r->id, 0.5f, false);
        engine.prepareAllOffline();
        const float sent = rms (ok);
        ok &= check (std::abs (sent / dry - 1.5f) < 0.01f, "post-fader send at 0.5 adds half again (" + juce::String (sent / dry, 3) + "x)");
        t->volume = 0.0f;
        const float postOnly = rms (ok);
        ok &= check (postOnly < 1.0e-4f, "post-fader: fader down, the send goes too");
        p.setSend (t->id, r->id, 0.5f, true);
        const float preOnly = rms (ok);
        ok &= check (std::abs (preOnly / dry - 0.5f) < 0.01f, "pre-fader: fader down, the send stays (" + juce::String (preOnly / dry, 3) + "x)");
        t->volume = 1.0f;
        t->mute = true;
        ok &= check (rms (ok) < 1.0e-4f, "a muted track sends nothing");
        t->mute = false;
        other->solo = true;
        ok &= check (rms (ok) < 1.0e-4f, "soloing another track closes the return too");
        other->solo = false;
        t->solo = true;
        ok &= check (std::abs (rms (ok) / dry - 1.5f) < 0.01f, "soloing the sending track keeps its return open");
        t->solo = false;
        // saving
        auto xml = p.toXml();
        AudioCache c2; Project q (c2);
        q.fromXml (*xml);
        auto qt = q.findTrack (t->id);
        auto qr = q.findTrack (r->id);
        ok &= check (qt != nullptr && qr != nullptr && qr->isReturn && qt->sends.size() == 1 && qt->sends[0].preFader && std::abs (qt->sends[0].level - 0.5f) < 1e-6,
                     "returns and sends save and load");
        // a return with a reverb: all wet
        auto rev = p.addReturn ("Reverb", "builtin:reverb");
        float mix = -1;
        if (rev != nullptr && ! rev->fx.empty() && rev->fx[0]->processor != nullptr)
            for (auto* prm : rev->fx[0]->processor->getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() == "mix") mix = rp->getValue();
        ok &= check (std::abs (mix - 1.0f) < 1e-4f, "a reverb return comes 100% wet");
        p.setSend (t->id, rev->id, 0.5f, false);
        p.removeTrack (rev->id);
        ok &= check (t->sends.size() == 1, "removing a return removes the sends to it");
        // a group (submix) can't be chosen as a return and the other way round
        auto grp = p.addSubmix ("Group");
        p.setSend (t->id, grp->id, 0.5f, false);
        p.setSubmix (t->id, r->id);
        ok &= check (t->sends.size() == 1 && t->submixId == 0, "sends only go to returns; tracks only play into groups");
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--featquant")
    {
        bool ok = true;
        AudioCache cache; Project p (cache);
        p.bpm = 120;   // a sixteenth = 0.125 s
        const double sr = 48000;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-quant");
        dir.deleteRecursively(); dir.createDirectory();
        AudioEngine::setActiveProject (&p);
        // eighth notes (0.25 s), each a little early or late
        std::vector<double> played;
        const double offs[] = { 0.0, 0.018, -0.012, 0.025, -0.02, 0.01, -0.015, 0.022, 0.0, -0.024, 0.014, -0.008, 0.02, -0.018, 0.012, 0.0 };
        for (int k = 0; k < 16; ++k) played.push_back (0.5 + k * 0.25 + offs[k]);
        auto src = hitsAt (played, sr, 5.0);
        auto found = clipops::findHits (src, sr, 0.5f);
        double worst = 0;
        int matched = 0;
        for (double h : played)
        {
            double best = 1e9;
            for (double x : found) best = juce::jmin (best, std::abs (x - h));
            if (best < 0.01) ++matched;
            worst = juce::jmax (worst, best);
        }
        ok &= check (matched == 16 && (int) found.size() == 16, "finds the 16 hits (found " + juce::String ((int) found.size()) + ", worst " + juce::String (worst * 1000, 1) + " ms)");

        auto f = writeWav (dir.getChildFile ("loose.wav"), src, sr);
        auto t = p.addTrack (Track::Type::Audio);
        auto c = p.addAudioClip (t->id, f, 0);
        auto r = clipops::quantizeAudio (p, c->id, 0.5, 1.0f, 0.5f);
        ok &= check (r.error.isEmpty() && r.hits == 16, "quantize ran (" + juce::String (r.moved) + " moved, mean " + juce::String (r.meanShiftMs, 1) + " ms)");
        ok &= check (std::abs (c->lengthSeconds - 5.0) < 0.001, "the clip keeps its length");
        auto after = clipops::findHits (c->audio->buffer, c->audio->sampleRate, 0.5f);
        worst = 0;
        for (double h : after) worst = juce::jmax (worst, std::abs (h - std::round (h / 0.25) * 0.25));
        ok &= check ((int) after.size() == 16 && worst < 0.003, "every hit on an eighth after (worst " + juce::String (worst * 1000, 2) + " ms off)");
        // the hits keep their attack: peak level about the same as before
        const float peakBefore = src.getMagnitude (0, 0, src.getNumSamples()), peakAfter = c->audio->buffer.getMagnitude (0, 0, c->audio->buffer.getNumSamples());
        ok &= check (std::abs (juce::Decibels::gainToDecibels (peakAfter / peakBefore)) < 1.0f, "the attacks keep their level");

        // half strength: half way
        auto c2 = p.addAudioClip (t->id, f, 20);
        auto r2 = clipops::quantizeAudio (p, c2->id, 0.5, 0.5f, 0.5f);
        auto half = clipops::findHits (c2->audio->buffer, sr, 0.5f);
        double worstHalf = 0;
        for (size_t k = 0; k < half.size() && k < played.size(); ++k)
        {
            const double want = played[k] + 0.5 * (0.5 + k * 0.25 - played[k]);
            worstHalf = juce::jmax (worstHalf, std::abs (half[k] - want));
        }
        ok &= check (r2.error.isEmpty() && half.size() == 16 && worstHalf < 0.003, "50%: each hit half way to the grid (worst " + juce::String (worstHalf * 1000, 2) + " ms off)");

        // under a tempo change: the grid follows the song's tempo
        AudioCache cache2; Project q (cache2);
        q.bpm = 120; q.setTempoAt (4.0, 60.0);   // beats 0-4 take 2 s, then a beat is 1 s
        auto t2 = q.addTrack (Track::Type::Audio);
        // hits meant for beats 4, 5, 6, 7 (2, 3, 4, 5 s), played 20 ms late
        auto loose = hitsAt ({ 2.02, 3.02, 4.02, 5.02 }, sr, 6.0);
        auto f2 = writeWav (dir.getChildFile ("tempo.wav"), loose, sr);
        auto c3 = q.addAudioClip (t2->id, f2, 0);
        auto r3 = clipops::quantizeAudio (q, c3->id, 1.0, 1.0f, 0.5f);
        auto hits3 = clipops::findHits (c3->audio->buffer, sr, 0.5f);
        double worst3 = 0;
        for (size_t k = 0; k < hits3.size(); ++k) worst3 = juce::jmax (worst3, std::abs (hits3[k] - (2.0 + (double) k)));
        ok &= check (r3.error.isEmpty() && hits3.size() == 4 && worst3 < 0.003, "with a tempo change: hits on the beats at 60 BPM (worst " + juce::String (worst3 * 1000, 2) + " ms)");
        AudioEngine::setActiveProject (nullptr);
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--feattidy")
    {
        bool ok = true;
        auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        auto trash = home.getChildFile (".local/share/Trash/files");
        trash.createDirectory();
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rs-feat-tidy");
        dir.deleteRecursively();
        auto folder = dir.getChildFile ("Song");
        auto rec = folder.getChildFile ("Recordings");
        rec.createDirectory();
        const double sr = 48000;
        auto one = hitsAt ({ 0.1 }, sr, 0.5);
        auto used = writeWav (rec.getChildFile ("Take used.wav"), one, sr);
        auto unused = writeWav (rec.getChildFile ("Take unused.wav"), one, sr);
        auto undoOnly = writeWav (rec.getChildFile ("Take undo & redo.wav"), one, sr);
        auto other = writeWav (rec.getChildFile ("Take other project.wav"), one, sr);
        auto held = writeWav (rec.getChildFile ("Take on the clipboard.wav"), one, sr);
        auto notAudio = rec.getChildFile ("notes.txt");
        notAudio.replaceWithText ("keep me");

        AudioCache cache; Project p (cache);
        auto t = p.addTrack (Track::Type::Audio);
        p.addAudioClip (t->id, used, 0);
        auto gone = p.addAudioClip (t->id, undoOnly, 8);
        p.beginEdit();                 // the clip is in the undo history...
        p.removeClip (gone->id);       // ...but not in the song any more
        gone.reset();
        auto clipboardCopy = cache.load (held);   // something else (the clipboard) still holds it
        // another project in the same folder uses one of the takes
        folder.getChildFile ("Song v1.renasound").replaceWithText ("<RENASOUND_PROJECT><TRACK><CLIP file=\"" + other.getFullPathName() + "\"/></TRACK></RENASOUND_PROJECT>");
        ok &= p.save (folder.getChildFile ("Song.renasound"));
        const int moved = AudioEngine::tidyRecordings (p);
        ok &= check (moved == 1 && ! unused.existsAsFile(), "the unused take went (" + juce::String (moved) + " moved)");
        ok &= check (trash.findChildFiles (juce::File::findFiles, false, "Take unused*.wav").size() == 1, "...to the Trash, not deleted");
        ok &= check (used.existsAsFile(), "a take in the song stays");
        ok &= check (undoOnly.existsAsFile(), "a take only Undo can bring back stays (its name has an & in it)");
        ok &= check (other.existsAsFile(), "a take another project in the folder uses stays");
        ok &= check (held.existsAsFile(), "a take something still holds stays");
        ok &= check (notAudio.existsAsFile(), "files that aren't audio stay");
        clipboardCopy.reset();
        // an untitled project has no folder: nothing happens
        AudioCache c2; Project u (c2);
        ok &= check (AudioEngine::tidyRecordings (u) == 0, "an untitled project tidies nothing");
        for (auto& tf : trash.findChildFiles (juce::File::findFiles, false, "Take unused*.wav")) tf.deleteFile();
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }
    if (mode == "--featauto")
    {
        bool ok = true;
        std::cout << "shapes\n";
        AutomationLane lane;
        lane.points = { { 0.0, 0.0f }, { 4.0, 1.0f } };
        ok &= check (std::abs (lane.valueAt (2.0) - 0.5f) < 1e-6f, "straight: half way at the middle");
        lane.points[0].curve = 0.6f;
        const float slow = lane.valueAt (2.0);
        lane.points[0].curve = -0.6f;
        const float fast = lane.valueAt (2.0);
        ok &= check (slow < 0.35f && fast > 0.65f && std::abs (lane.valueAt (4.0) - 1.0f) < 1e-6f && std::abs (lane.valueAt (0.0)) < 1e-6f,
                     "curves bend the middle (" + juce::String (slow, 3) + " / " + juce::String (fast, 3) + ") and keep the ends");
        lane.points[0].curve = 0; lane.points[0].step = true;
        ok &= check (lane.valueAt (3.99) == 0.0f && lane.valueAt (4.0) == 1.0f, "step: holds, then jumps");
        lane.points[0].step = false;

        std::cout << "ranges\n";
        lane.points = { { 0.0, 0.2f }, { 2.0, 0.8f }, { 4.0, 0.4f }, { 8.0, 0.6f } };
        auto shape = lane.copyRange (1.0, 5.0);
        ok &= check (shape.size() == 4 && std::abs (shape.front().value - 0.5f) < 1e-6f && std::abs (shape.back().beat - 4.0) < 1e-9
                     && std::abs (shape.back().value - lane.valueAt (5.0)) < 1e-6f, "copy a range: its ends where they were");
        auto pasted = lane;
        pasted.pasteRange (10.0, shape, 4.0);
        double worst = 0;
        for (double b = 10.0; b <= 14.0; b += 0.125) worst = juce::jmax (worst, (double) std::abs (pasted.valueAt (b) - lane.valueAt (b - 9.0)));
        ok &= check (worst < 1e-5 && std::abs (pasted.valueAt (9.0) - lane.valueAt (9.0)) < 1e-5, "paste it elsewhere: the same shape there, the rest unchanged");
        auto cleared = lane;
        cleared.clearRange (1.0, 5.0);
        ok &= check (std::abs (cleared.valueAt (0.5) - lane.valueAt (0.5)) < 1e-6f && std::abs (cleared.valueAt (6.0) - lane.valueAt (6.0)) < 1e-6f
                     && std::abs (cleared.valueAt (3.0) - (lane.valueAt (1.0) + lane.valueAt (5.0)) * 0.5f) < 1e-5f, "clear a range: outside unchanged, a line across");
        AutomationLane dense;
        for (int i = 0; i <= 64; ++i) dense.points.push_back ({ i * 0.0625, (float) i / 64.0f });
        dense.thin();
        ok &= check (dense.points.size() == 2, "thin: a straight run of 65 points becomes 2");

        std::cout << "with clips\n";
        AudioCache cache; Project p (cache); AudioEngine engine (p);
        auto t = p.addTrack (Track::Type::Instrument);
        auto t2 = p.addTrack (Track::Type::Instrument);
        auto c = p.addMidiClip (t->id, 4.0, 4.0);
        AutomationLane vol = AutomationLane::fromId ("volume");
        vol.points = { { 0.0, 0.5f }, { 4.0, 0.5f }, { 6.0, 1.0f, 0.5f }, { 8.0, 0.5f }, { 16.0, 0.5f } };
        t->automation.push_back (vol);
        AutomationLane fxl = AutomationLane::fromId ("fx:999:0");
        fxl.points = { { 4.0, 0.1f }, { 8.0, 0.9f } };
        t->automation.push_back (fxl);
        auto cb = clipops::copy (p, { c->id }, true);
        ok &= check (cb.items.size() == 1 && cb.items[0].automation.size() == 2, "copying a clip takes the automation under it");
        auto made = clipops::paste (p, cb, 12.0, t->id);
        ok &= check (made.size() == 1 && std::abs (t->automation[0].valueAt (14.0) - t->automation[0].valueAt (6.0)) < 1e-5f
                     && std::abs (t->automation[0].valueAt (13.0) - t->automation[0].valueAt (5.0)) < 1e-5f, "pasting it puts the same bend at the new place");
        auto onOther = clipops::paste (p, cb, 0.0, t2->id);
        ok &= check (onOther.size() == 1 && t2->automation.size() == 1 && t2->automation[0].getId() == "volume",
                     "on another track: volume goes along, the effect lane doesn't (it belongs to this track's effect)");
        auto xml = p.toXml();
        AudioCache c2; Project q (c2);
        q.fromXml (*xml);
        auto qt = q.findTrack (t->id);
        ok &= check (qt != nullptr && std::abs (qt->automation[0].valueAt (5.0) - t->automation[0].valueAt (5.0)) < 1e-5f, "curves and steps save and load");
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--featboom" || mode == "--featboomfile")
    {
        // --featboom: checks;  --featboomfile <in.wav> <place> <out.wav> [volume 0-2] [noise %]
        auto setChoice = [] (BuiltinFx& fx, const char* id, int v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); };
        auto setFloat = [] (BuiltinFx& fx, const char* id, float v) { auto* p = fx.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto run = [] (BuiltinFx& fx, juce::AudioBuffer<float>& b, double sr)
        {
            fx.setRateAndBufferSizeDetails (sr, 512);
            fx.prepareToPlay (sr, 512);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < b.getNumSamples(); pos += 512)
            {
                const int n = juce::jmin (512, b.getNumSamples() - pos);
                juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
                fx.processBlock (view, midi);
            }
        };
        if (mode == "--featboomfile")
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[2])));
            if (rd == nullptr) { std::cout << "can't read\n"; return 1; }
            juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);
            auto fx = createBoom();
            setChoice (*fx, "place", juce::String (argv[3]).getIntValue());
            if (argc >= 6) setChoice (*fx, "volume", juce::String (argv[5]).getIntValue());
            if (argc >= 7) setFloat (*fx, "noise", (float) juce::String (argv[6]).getDoubleValue());
            run (*fx, b, rd->sampleRate);
            writeWav (juce::File (argv[4]), b, rd->sampleRate);
            return 0;
        }
        bool ok = true;
        const double sr = 48000;
        // pink-ish noise plus a low sine, 6 s
        juce::AudioBuffer<float> src (2, (int) (sr * 6));
        juce::Random rnd (9);
        float b0 = 0, b1 = 0, b2 = 0;
        for (int i = 0; i < src.getNumSamples(); ++i)
        {
            const float w = rnd.nextFloat() * 2 - 1;
            b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
            const float pink = (b0 + b1 + b2 + w * 0.1848f) * 0.05f;
            const float sub = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 60.0 * i / sr);
            src.setSample (0, i, pink + sub);
            src.setSample (1, i, pink * 0.6f + sub + 0.05f * (rnd.nextFloat() * 2 - 1));
        }
        auto band = [sr] (const juce::AudioBuffer<float>& b, double lo, double hi)   // energy in a band (last 3 s), dB
        {
            BiquadCoefs h = BiquadCoefs::make (BiquadCoefs::Type::HighPass, sr, lo, 0.7, 0), l = BiquadCoefs::make (BiquadCoefs::Type::LowPass, sr, hi, 0.7, 0);
            Biquad f1, f2, f3, f4; f1.c = f3.c = h; f2.c = f4.c = l;
            double e = 0; const int from = b.getNumSamples() / 2;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float x = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
                x = f4.process (f3.process (f2.process (f1.process (x, 0), 0), 0), 0);
                if (i >= from) e += x * x;
            }
            return 10 * std::log10 (e / (b.getNumSamples() - from) + 1e-20);
        };
        auto rmsDb = [] (const juce::AudioBuffer<float>& b) { const int f = b.getNumSamples() / 2; return juce::Decibels::gainToDecibels (0.5f * (b.getRMSLevel (0, f, f) + b.getRMSLevel (1, f, f))); };
        const double srcLow = band (src, 40, 120), srcMid = band (src, 1500, 3000);
        auto names = juce::StringArray { "Off", "Car", "Kitchen radio", "Clock radio", "Phone speaker", "Laptop", "Tablet", "Earbuds", "Studio headphones",
                                         "Bluetooth speaker", "Club PA", "Living-room TV", "Bathroom", "Big hall", "Next room" };
        for (int place = 1; place < names.size(); ++place)
        {
            auto fx = createBoom();
            setChoice (*fx, "place", place);
            juce::AudioBuffer<float> b (src);
            run (*fx, b, sr);
            const double low = band (b, 40, 120) - srcLow, mid = band (b, 1500, 3000) - srcMid;
            const float lvl = rmsDb (b) - rmsDb (src);
            bool finite = true; float maxDiff = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                finite = finite && std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i));
                if (i > b.getNumSamples() / 2) maxDiff = juce::jmax (maxDiff, std::abs (b.getSample (0, i) - b.getSample (1, i)));
            }
            std::cout << "  " << names[place].paddedRight (' ', 18) << " lows " << juce::String (low, 1) << " dB, mids " << juce::String (mid, 1)
                      << " dB vs the original; level " << juce::String (lvl, 1) << " dB" << (maxDiff < 1e-5f ? ", mono" : "") << "\n";
            ok &= check (finite, names[place] + ": no bad samples");
        }
        // expectations for a few places
        auto measure = [&] (int place, int volume, double& low, double& mid, float& lvl, float& lrDiff)
        {
            auto fx = createBoom();
            setChoice (*fx, "place", place); setChoice (*fx, "volume", volume);
            juce::AudioBuffer<float> b (src);
            run (*fx, b, sr);
            low = band (b, 40, 120) - srcLow; mid = band (b, 1500, 3000) - srcMid; lvl = rmsDb (b) - rmsDb (src);
            lrDiff = 0;
            for (int i = b.getNumSamples() / 2; i < b.getNumSamples(); ++i) lrDiff = juce::jmax (lrDiff, std::abs (b.getSample (0, i) - b.getSample (1, i)));
        };
        double lo, mi; float lv, lr;
        measure (4, 1, lo, mi, lv, lr);
        ok &= check (mi - lo > 25 && lr < 1e-5f, "phone: the low end is 25+ dB down against the mids, and it's mono");
        measure (1, 1, lo, mi, lv, lr);
        ok &= check (lo - mi > 3, "car: the low end comes up against the mids");
        measure (10, 1, lo, mi, lv, lr);
        ok &= check (lo - mi > 4, "club: a big low end");
        measure (14, 1, lo, mi, lv, lr);
        ok &= check (lo - mi > 20 && lv < -9 && lv > -15, "next room: the highs and mids are gone, and it's quieter (" + juce::String (lv, 1) + " dB)");
        measure (2, 1, lo, mi, lv, lr);
        ok &= check (std::abs (lv) < 1.5f, "match loudness: as loud as the original (" + juce::String (lv, 1) + " dB)");
        double qlo, qmi; float qlv, qlr;
        measure (1, 0, qlo, qmi, qlv, qlr);
        measure (1, 1, lo, mi, lv, lr);
        ok &= check ((qlo - qmi) < (lo - mi) - 3, "listening quietly: less bass");
        // offline: nothing happens
        {
            auto fx = createBoom();
            setChoice (*fx, "place", 4);
            fx->setNonRealtime (true);
            juce::AudioBuffer<float> b (src);
            run (*fx, b, sr);
            float diff = 0;
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (b.getSample (ch, i) - src.getSample (ch, i)));
            ok &= check (diff == 0.0f, "in a mixdown / export (offline) it lets the sound straight through");
        }
        // switching places while playing: no click
        {
            auto fx = createBoom();
            setChoice (*fx, "place", 1);
            juce::AudioBuffer<float> tone (2, 512 * 188);
            for (int i = 0; i < tone.getNumSamples(); ++i) for (int ch = 0; ch < 2; ++ch) tone.setSample (ch, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr));
            fx->setRateAndBufferSizeDetails (sr, 512); fx->prepareToPlay (sr, 512);
            juce::MidiBuffer midi;
            float worstJump = 0, last = 0;
            for (int pos = 0; pos < tone.getNumSamples(); pos += 512)
            {
                if (pos == 48000 - 48000 % 512) setChoice (*fx, "place", 4);
                juce::AudioBuffer<float> view (tone.getArrayOfWritePointers(), 2, pos, 512);
                fx->processBlock (view, midi);
                for (int i = 0; i < 512; ++i) { const float v = view.getSample (0, i); if (pos > 4096) worstJump = juce::jmax (worstJump, std::abs (v - last)); last = v; }
            }
            // a 1 kHz sine at this level moves at most ~0.04 a sample; a click would jump much more
            ok &= check (worstJump < 0.12f, "switching from car to phone mid-song doesn't click (largest step " + juce::String (worstJump, 3) + ")");
        }
        std::cout << (ok ? "OK" : "FAILED") << "\n";
        return ok ? 0 : 1;
    }

    if (mode == "--featquantfile" && argc >= 5)
    {
        // --featquantfile <in.wav> <bpm> <out.wav> [grid beats] [strength]: quantize a real recording, report clicks
        AudioCache cache; Project p (cache);
        p.bpm = juce::String (argv[3]).getDoubleValue();
        auto t = p.addTrack (Track::Type::Audio);
        auto c = p.addAudioClip (t->id, juce::File (argv[2]), 0);
        if (c == nullptr) { std::cout << "can't read it\n"; return 1; }
        const auto before = c->audio;
        AudioEngine::setActiveProject (nullptr);
        const double grid = argc >= 6 ? juce::String (argv[5]).getDoubleValue() : 0.25;
        const float strength = argc >= 7 ? (float) juce::String (argv[6]).getDoubleValue() : 1.0f;
        auto r = clipops::quantizeAudio (p, c->id, grid, strength, 0.5f);
        std::cout << "hits " << r.hits << ", moved " << r.moved << ", mean " << r.meanShiftMs << " ms, max " << r.maxShiftMs << " ms " << r.error << "\n";
        auto jumps = [] (const juce::AudioBuffer<float>& b)
        {
            // the biggest sample-to-sample step, and how many steps are 4x over the 99.9th percentile of the original
            std::vector<float> d;
            for (int i = 1; i < b.getNumSamples(); ++i) d.push_back (std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
            return d;
        };
        auto d0 = jumps (before->buffer), d1 = jumps (c->audio->buffer);
        auto pct = d0; std::sort (pct.begin(), pct.end());
        const float p999 = pct[(size_t) (pct.size() * 0.999)];
        int over0 = 0, over1 = 0;
        for (auto v : d0) over0 += v > 2.0f * p999;
        for (auto v : d1) over1 += v > 2.0f * p999;
        std::cout << "steps over 2x the original's 99.9th percentile: before " << over0 << ", after " << over1 << "\n";
        std::cout << "rms before " << before->buffer.getRMSLevel (0, 0, before->buffer.getNumSamples()) << ", after " << c->audio->buffer.getRMSLevel (0, 0, c->audio->buffer.getNumSamples()) << "\n";
        auto offGrid = [&] (const rs::AudioData& a)
        {
            auto h = clipops::findHits (a.buffer, a.sampleRate, 0.5f);
            const double g = grid * 60.0 / p.bpm;
            double sum = 0; int within5 = 0;
            for (double x : h) { const double d = std::abs (x - std::round (x / g) * g) * 1000.0; sum += d; within5 += d < 5.0; }
            std::cout << "  " << h.size() << " hits, mean " << (h.empty() ? 0 : sum / h.size()) << " ms off the grid, " << within5 << " within 5 ms\n";
        };
        if (juce::SystemStats::getEnvironmentVariable ("RS_QDEBUG", {}).isNotEmpty())
        {
            auto h0 = clipops::findHits (before->buffer, before->sampleRate, 0.5f), h1 = clipops::findHits (c->audio->buffer, c->audio->sampleRate, 0.5f);
            const double g = grid * 60.0 / p.bpm;
            for (size_t i = 0; i < h0.size() && i < 40; ++i)
            {
                const double want = std::round (h0[i] / g) * g;
                double near = 1e9; for (double x : h1) if (std::abs (x - want) < std::abs (near - want)) near = x;
                std::cout << juce::String (h0[i], 4) << " -> want " << juce::String (want, 4) << ", found " << juce::String (near, 4) << "  (" << juce::String ((near - want) * 1000, 1) << " ms)\n";
            }
        }
        std::cout << "before:"; offGrid (*before);
        std::cout << "after: "; offGrid (*c->audio);
        c->audio->file.copyFileTo (juce::File (argv[4]));
        return 0;
    }
    std::cout << "unknown mode\n";
    return 2;
}
