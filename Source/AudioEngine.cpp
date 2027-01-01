#include <thread>
#include "AudioEngine.h"
#include "BleedRemover.h"
#include "MultiSampler.h"
#include "Export.h"
#include "Devices.h"
#include "Drums.h"

namespace rs
{

// Gentle soft-clipper on the master bus so overs bend instead of crackling.
static void softClip (juce::AudioBuffer<float>& b, int numSamples)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto* d = b.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = d[i], ax = std::abs (x);
            if (ax > 0.8f)
                d[i] = std::copysign (0.8f + 0.2f * std::tanh ((ax - 0.8f) / 0.2f), x);
        }
    }
}

// =============================================================================
//  Plugin host
// =============================================================================
PluginHost::PluginHost()
{
    juce::addDefaultFormatsToManager (formats);

    juce::PropertiesFile::Options opts;
    opts.applicationName = "RENASOUND";
    opts.filenameSuffix = ".settings";
    opts.folderName = "Renasound";
    opts.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (getDeadMansPedalFile().getSiblingFile ("plugins.settings"), opts);

    if (auto xml = settings->getXmlValue ("knownPlugins"))
        knownPlugins.recreateFromXml (*xml);
}

PluginHost::~PluginHost() { save(); }

void PluginHost::save()
{
    if (auto xml = knownPlugins.createXml())
        settings->setValue ("knownPlugins", xml.get());
    settings->saveIfNeeded();
}

juce::File PluginHost::getDeadMansPedalFile() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Renasound");
    dir.createDirectory();
    return dir.getChildFile ("plugin-scan-in-progress.txt");
}

juce::Array<juce::PluginDescription> PluginHost::getEffects() const
{
    juce::Array<juce::PluginDescription> out;
    for (auto& d : knownPlugins.getTypes())
        if (! d.isInstrument) out.add (d);
    return out;
}

juce::Array<juce::PluginDescription> PluginHost::getInstruments() const
{
    juce::Array<juce::PluginDescription> out;
    for (auto& d : knownPlugins.getTypes())
        if (d.isInstrument) out.add (d);
    return out;
}

// =============================================================================
AudioEngine::AudioEngine (Project& p) : project (p)
{
    project.onTrackCreated = [this] (Track& t)
    {
        if (t.synth) t.synth->prepare (sampleRate);
    };
    project.createFx = [this] (const juce::String& type, const juce::PluginDescription* d, juce::String& err)
    {
        return createFx (type, d, err);
    };
    SidechainUser::listTracks = [this]
    {
        juce::Array<std::pair<int, juce::String>> out;
        for (auto& t : project.tracks) out.add ({ t->id, t->name });
        return out;
    };

    writerThread.startThread();

    // 2 inputs (for recording) and 2 outputs; remembers the user's choice between launches.
    auto settingsFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Renasound").getChildFile ("audio-device.xml");
    std::unique_ptr<juce::XmlElement> saved;
    if (settingsFile.existsAsFile()) saved = juce::parseXML (settingsFile);
    deviceManager.initialise (2, 2, saved.get(), true);
    // Playing an instrument should feel instant: a small audio buffer (256 samples, about 5 ms) unless the
    // device can't do it. Done once; a bigger size chosen later in Audio setup is kept.
    if (auto marker = settingsFile.getSiblingFile ("low-latency-1"); ! marker.existsAsFile())
    {
        if (auto* dev = deviceManager.getCurrentAudioDevice(); dev != nullptr && dev->getCurrentBufferSizeSamples() > 256)
        {
            int best = 0;
            for (int b : dev->getAvailableBufferSizes())
                if (b >= 128 && b <= 256 && b > best) best = b;
            if (best > 0)
            {
                auto setup = deviceManager.getAudioDeviceSetup();
                setup.bufferSize = best;
                deviceManager.setAudioDeviceSetup (setup, true);
            }
        }
        marker.getParentDirectory().createDirectory();
        marker.replaceWithText ("RENASOUND set the audio buffer to 256 samples once, for low MIDI latency.\n");
    }
    silence.calloc (16384);
    inputPos.fill (-1);
    enableAllInputs();
    deviceManager.addChangeListener (this);

    for (auto& m : juce::MidiInput::getAvailableDevices())
    {
        deviceManager.setMidiInputDeviceEnabled (m.identifier, true);
        if (midiInputIds.size() < maxMidiDevices) { midiInputIds.add (m.identifier); midiInputNames.add (m.name); }
    }
    deviceManager.addMidiInputDeviceCallback ({}, this);

    deviceManager.addAudioCallback (this);
}

AudioEngine::AudioEngine (Project& p, Offline o) : project (p), offline (true)
{
    project.onTrackCreated = [this] (Track& t) { if (t.synth) t.synth->prepare (sampleRate); };
    project.createFx = [this] (const juce::String& type, const juce::PluginDescription* d, juce::String& err) { return createFx (type, d, err); };
    sampleRate = o.sampleRate;
    blockSize = 512;
    maxBlock = 1024;
    master.setSize (2, blockSize * 2);
    fxTemp.setSize (8, maxBlock);
    silence.calloc (16384);
    inputPos.fill (-1);
}

void AudioEngine::prepareAllOffline()
{
    const juce::ScopedLock sl (project.lock);
    for (auto& t : project.tracks)
    {
        t->scratch.setSize (2, maxBlock);
        t->inScratch.setSize (2, maxBlock);
        if (t->synth) t->synth->prepare (sampleRate);
        if (t->instrument && t->instrument->processor) prepareProcessor (*t->instrument->processor);
        for (auto& f : t->fx) if (f->processor) prepareProcessor (*f->processor);
    }
    for (auto& f : project.masterFx) if (f->processor) prepareProcessor (*f->processor);
}

AudioEngine::~AudioEngine()
{
    if (offline)
    {
        const juce::ScopedLock sl (project.lock);
        for (auto& t : project.tracks) { t->fx.clear(); t->instrument.reset(); }
        project.masterFx.clear();
        project.createFx = nullptr;
        project.onTrackCreated = nullptr;
        return;
    }
    deviceManager.removeChangeListener (this);
    if (recording) finishRecording();
    deviceManager.removeAudioCallback (this);
    deviceManager.removeMidiInputDeviceCallback ({}, this);

    // release every plugin while the plugin host is still alive
    {
        const juce::ScopedLock sl (project.lock);
        for (auto& t : project.tracks) { t->fx.clear(); t->instrument.reset(); }
        project.masterFx.clear();
    }
    project.createFx = nullptr;
    SidechainUser::listTracks = nullptr;

    auto settingsFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("Renasound").getChildFile ("audio-device.xml");
    if (auto xml = deviceManager.createStateXml())
    {
        settingsFile.getParentDirectory().createDirectory();
        xml->writeTo (settingsFile);
    }
    writerThread.stopThread (2000);
}

namespace
{
    const Project* activeProject = nullptr;
    juce::CriticalSection mediaLock;
    std::vector<juce::File> unsavedMedia;
}

void AudioEngine::setActiveProject (const Project* p) { activeProject = p; }

juce::File AudioEngine::getSharedRecordingsFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                   .getChildFile ("Renasound").getChildFile ("Recordings");
    dir.createDirectory();
    return dir;
}

juce::File AudioEngine::getRecordingsFolder()
{
    if (activeProject != nullptr && activeProject->file != juce::File())
    {
        auto dir = activeProject->file.getParentDirectory().getChildFile ("Recordings");
        if (dir.createDirectory()) return dir;
    }
    return getSharedRecordingsFolder();
}

juce::File AudioEngine::newMediaFile (const juce::String& name)
{
    const auto dir = getRecordingsFolder();
    auto f = dir.getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav");
    if (dir == getSharedRecordingsFolder())
    {
        const juce::ScopedLock sl (mediaLock);
        unsavedMedia.push_back (f);
    }
    return f;
}

juce::File AudioEngine::projectFileInOwnFolder (const juce::File& chosen)
{
    auto stem = chosen.getFileNameWithoutExtension().trim();
    const auto name = juce::File::createLegalFileName (stem.isNotEmpty() ? stem : juce::String ("My Song"));
    auto parent = chosen.getParentDirectory();
    // already in a folder of that name (saving again, or the folder was made by hand): don't nest another
    const auto folder = parent.getFileName() == name ? parent : parent.getChildFile (name);
    return folder.getChildFile (name + ".renasound");
}

juce::File AudioEngine::saveProjectInOwnFolder (Project& project, const juce::File& chosen, juce::StringArray& notMoved, juce::String& error)
{
    const bool wasUntitled = project.file == juce::File();
    const auto f = projectFileInOwnFolder (chosen);
    const auto folder = f.getParentDirectory();
    const auto rec = folder.getChildFile ("Recordings");
    if (! folder.createDirectory() || ! rec.createDirectory())
    {
        error = "RENASOUND couldn't make the folder " + folder.getFullPathName();
        return {};
    }
    if (wasUntitled)
    {
        std::vector<std::pair<juce::File, juce::File>> moved;
        for (auto& m : takeUnsavedMedia())
        {
            if (! m.existsAsFile() || m.isAChildOf (folder)) continue;
            const auto to = rec.getNonexistentChildFile (m.getFileNameWithoutExtension(), m.getFileExtension());
            if (m.moveFileTo (to) || (m.copyFileTo (to) && m.deleteFile())) moved.push_back ({ m, to });
            else notMoved.add (m.getFileName());
        }
        project.relocateMedia (moved);
    }
    if (! project.save (f)) { error = "RENASOUND couldn't write " + f.getFullPathName(); return {}; }
    return f;
}

int AudioEngine::tidyRecordings (const Project& project)
{
    if (project.file == juce::File() || ! project.file.existsAsFile()) return 0;
    const auto folder = project.file.getParentDirectory();
    const auto rec = folder.getChildFile ("Recordings");
    if (! rec.isDirectory()) return 0;

    // everything that may still point at a file: the project as it is, its undo / redo history,
    // and every project file in its folder (a copy saved next to it may use takes this one dropped)
    juce::String used = project.allStatesText();
    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.renasound"))
        used << f.loadFileAsString();

    int moved = 0;
    for (auto& f : rec.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"))
    {
        const auto name = f.getFileName();
        if (used.contains (name)) continue;
        const auto escaped = name.replace ("&", "&amp;").replace ("'", "&apos;").replace ("\"", "&quot;").replace ("<", "&lt;").replace (">", "&gt;");
        if (used.contains (escaped)) continue;
        if (project.audioCache.isHeld (f)) continue;
        if (f.moveToTrash()) ++moved;   // never deleted outright: the Trash can give it back
    }
    return moved;
}

void AudioEngine::adoptUnsavedMedia (const std::vector<juce::File>& files)
{
    const juce::ScopedLock sl (mediaLock);
    for (auto& f : files)
        if (std::find (unsavedMedia.begin(), unsavedMedia.end(), f) == unsavedMedia.end()) unsavedMedia.push_back (f);
}

std::vector<juce::File> AudioEngine::takeUnsavedMedia()
{
    const juce::ScopedLock sl (mediaLock);
    auto v = std::move (unsavedMedia);
    unsavedMedia.clear();
    return v;
}

// =============================================================================
//  Transport
// =============================================================================
void AudioEngine::play()
{
    soloClipId = 0;
    playStartBeat = getPositionBeats();
    quietTicks = 0;
    playing = true;
}

int AudioEngine::countInBeatsLeft() const
{
    const int left = countInLeft.load();
    return left <= 0 ? 0 : left / juce::jmax (1, countInBeatLen) + 1;
}

void AudioEngine::stop()
{
    if (countInLeft.load() > 0)   // stopped during the count-in: nothing was recorded
    {
        countInLeft = 0;
        finishRecording();
        return;
    }
    if (soloClipId.load() != 0)
    {
        playing = false;
        soloClipId = 0;
        setPositionBeats (soloClipReturnBeat);
        return;
    }
    if (! playing && ! recording)
    {
        setPositionBeats (0);   // second press of stop returns to the start, like Mixcraft
        return;
    }
    playing = false;
    if (recording) finishRecording();
}

void AudioEngine::playClip (int clipId)
{
    if (recording) return;
    if (soloClipId.load() == clipId && playing) { stop(); return; }   // the button toggles
    auto c = project.findClip (clipId);
    if (c == nullptr) return;
    const double pos = getPositionBeats();
    const double start = (pos > c->startBeat && pos < c->getEndBeat (project.tempo()) - 0.05) ? pos : c->startBeat;
    soloClipReturnBeat = start;
    playing = false;
    setPositionBeats (start);
    soloClipId = clipId;
    playing = true;
}

void AudioEngine::updateClipPlayback()
{
    const int id = soloClipId.load();
    if (id == 0)
    {
        // the song: once the playhead is past the last clip and its sound has died away (reverb tails,
        // released notes), stop there. Not while recording or looping, and not if play started past the end.
        if (! playing || recording || countInLeft.load() > 0 || project.loopEnabled) { quietTicks = 0; return; }
        const double end = project.getEndBeat(), pos = getPositionBeats();
        if (end <= 0 || playStartBeat >= end - 1.0e-6 || pos < end) { quietTicks = 0; return; }
        const float level = juce::jmax (project.masterMeterL.load(), project.masterMeterR.load());
        quietTicks = level < 0.0008f ? quietTicks + 1 : 0;           // about -62 dB
        const double maxTailBeats = 12.0 * project.bpmAt (end) / 60.0;   // never more than 12 s past the end
        if (quietTicks >= 5 || pos > end + maxTailBeats) { quietTicks = 0; playing = false; }
        return;
    }
    auto c = project.findClip (id);
    if (c == nullptr || ! playing || getPositionBeats() >= c->getEndBeat (project.tempo())) stop();
}

bool AudioEngine::getRecordingPreview (RecordingPreview& out)
{
    if (! recording) return false;
    out.startBeat = recordStartBeat;
    out.nowBeat = getPositionBeats();
    out.instrumentTrackId = recordInstrumentTrackId;
    out.notes.clear();
    out.audio.clear();
    const juce::SpinLock::ScopedLockType sl (previewLock);
    out.notes = recordedNotes;
    for (int p = 0; p < 128; ++p)   // notes still held grow up to the playhead
        if (heldNoteStart[(size_t) p] >= 0)
            out.notes.push_back ({ p, heldNoteStart[(size_t) p], juce::jmax (0.05, out.nowBeat - heldNoteStart[(size_t) p]), heldNoteVelocity[(size_t) p] });
    for (int i = 0; i < (int) takes.size() && i < numRecSlots.load(); ++i)
    {
        const int n = juce::jmin (recPeakCount[(size_t) i].load(), (int) takes[(size_t) i].peaks.size());
        out.audio.push_back ({ takes[(size_t) i].trackId, std::vector<float> (takes[(size_t) i].peaks.begin(), takes[(size_t) i].peaks.begin() + n) });
    }
    return true;
}

double AudioEngine::getPositionBeats() const
{
    return project.beatAt (positionSeconds.load());
}

void AudioEngine::setPositionBeats (double beats)
{
    positionSeconds = project.secondsAt (juce::jmax (0.0, beats));
    const juce::ScopedLock sl (project.lock);
    allNotesOff();
}

void AudioEngine::startRecording()
{
    if (recording) return;

    struct Want { int id, left, right; };
    std::vector<Want> wanted;
    recordInstrumentTrackId = -1;
    {
        const juce::ScopedLock sl (project.lock);
        for (auto& t : project.tracks)
        {
            if (! t->armed) continue;
            if (t->type == Track::Type::Audio && t->audioInput >= 0)
                wanted.push_back ({ t->id, t->audioInput, t->audioInput + (t->audioInputStereo ? 1 : 0) });
            if (t->type == Track::Type::Instrument && (recordInstrumentTrackId < 0 || t->id == liveInputTrackId.load()))
            {
                recordInstrumentTrackId = t->id;   // several armed: the one the keyboard is playing wins
                recordMidiSource = t->midiInputIndex.load();
            }
        }
        // nothing armed at all: record the keys onto the instrument the keyboard plays
        if (wanted.empty() && recordInstrumentTrackId < 0)
            if (auto kt = project.findTrack (liveInputTrackId.load()); kt != nullptr && kt->type == Track::Type::Instrument)
            {
                recordInstrumentTrackId = kt->id;
                recordMidiSource = kt->midiInputIndex.load();
                if (onNotice) onNotice ("No track was armed, so the keys record onto \"" + kt->name + "\".");
            }
    }
    if (wanted.empty() && recordInstrumentTrackId < 0)
        return;

    recordStartBeat = getPositionBeats();
    recordFirstSec = -1.0;

    // one file per armed audio track, each from its own input
    takes.clear();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    for (auto& w : wanted)
    {
        Take take { w.id, w.left, w.right, {}, nullptr, {} };
        take.peaks.resize ((size_t) 1 << 19);   // one level per audio block, for drawing the take as it records
        take.file = newMediaFile ("Take " + stamp + (wanted.size() > 1 ? " T" + juce::String (w.id) : juce::String()));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (take.file.createOutputStream());
        if (stream == nullptr) continue;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        if (writer == nullptr) continue;
        take.writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 1 << 18);
        takes.push_back (std::move (take));
    }

    // and the outputs, while it records
    playbackWriter.reset();
    if (! takes.empty() && removePlaybackFromTakes.load())
    {
        playbackFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("renasound-playback", ".wav");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (playbackFile.createOutputStream());
        if (stream != nullptr)
            if (auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24)))
                playbackWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 1 << 18);
    }

    {
        const juce::SpinLock::ScopedLockType sl (previewLock);
        playbackSlot = playbackWriter.get();
        int n = 0;
        for (auto& t : takes)
            if (n < (int) recSlots.size())
            {
                recPeakCount[(size_t) n] = 0;
                recSlots[(size_t) n++] = { t.writer.get(), t.left, t.right, t.peaks.data(), (int) t.peaks.size() };
            }
        numRecSlots = n;
    }

    {
        const juce::SpinLock::ScopedLockType sl (previewLock);
        recordedNotes.clear();
        recordedNotes.reserve (4096);
        heldNoteStart.fill (-1.0);
        for (int p = 0; p < 128; ++p)
            if (keyboardState.isNoteOnForChannels (0xffff, p)) { heldNoteStart[(size_t) p] = recordStartBeat; heldNoteVelocity[(size_t) p] = 0.8f; }
    }

    // already playing: punch in right here, no count-in (the song is the count-in)
    const int beats = playing.load() ? 0 : project.countInBeats();
    if (beats > 0)
    {
        // count in first; the audio thread starts recording when the last click is done
        countInBeatLen = juce::jmax (1, (int) std::lround (60.0 / project.bpmAt (getPositionBeats()) * sampleRate));
        countInTotal = countInBeatLen * beats;
        ciSamplesLeft = 0;
        countInLeft = countInTotal;
        return;
    }
    recording = true;
    playing = true;
}

void AudioEngine::finishRecording()
{
    recording = false;
    const double endBeat = getPositionBeats();
    // the clip goes where the first sample was really recorded (a block after the button press, at most)
    if (const double first = recordFirstSec.load(); first >= 0.0) recordStartBeat = project.beatAt (first);

    {
        const juce::SpinLock::ScopedLockType sl (previewLock);
        numRecSlots = 0;
        playbackSlot = nullptr;
    }
    for (auto& t : takes) t.writer.reset();   // flushes and closes the files
    const bool havePlayback = playbackWriter != nullptr;
    playbackWriter.reset();

    // the song leaking into the input (an interface's loopback, a mic hearing the headphones): take it out
    if (havePlayback)
    {
        juce::StringArray notes;
        for (auto& t : takes)
            if (t.file.existsAsFile() && t.file.getSize() > 100)
            {
                const auto r = bleed::removePlayback (t.file, playbackFile);
                if (r.removed)
                    notes.add ("The take picked up the song playing back (" + juce::String (r.bleedDb, 0) + " dB): RENASOUND took it out.");
            }
        playbackFile.deleteFile();
        if (! notes.isEmpty() && onNotice)
            onNotice (notes[0] + " The original is kept beside it, ending \"(with playback)\". To stop it at the source: switch off \"Loopback\" (or direct monitoring of the computer) in your interface's settings app, and keep the headphones from leaking into the mic.");
    }

    bool added = false;
    project.beginEdit();

    for (auto& t : takes)
    {
        if (t.file.existsAsFile() && t.file.getSize() > 100)
            added = project.addAudioClip (t.trackId, t.file, recordStartBeat) != nullptr || added;
        else
            t.file.deleteFile();   // nothing was recorded (e.g. stopped during the count-in)
    }
    takes.clear();

    if (recordInstrumentTrackId >= 0)
    {
        std::vector<MidiNote> notes;
        {
            const juce::SpinLock::ScopedLockType sl (previewLock);
            notes = recordedNotes;
            for (int p = 0; p < 128; ++p)        // close notes still held when stopping
                if (heldNoteStart[(size_t) p] >= 0)
                    notes.push_back ({ p, heldNoteStart[(size_t) p], endBeat - heldNoteStart[(size_t) p], heldNoteVelocity[(size_t) p] });
        }

        if (! notes.empty())
        {
            // the clip starts where recording started (where the playhead was), not back at the bar line
            double lastEnd = endBeat, firstStart = recordStartBeat;
            for (auto& n : notes) { lastEnd = juce::jmax (lastEnd, n.start + n.length); firstStart = juce::jmin (firstStart, n.start); }
            const double startBar = firstStart;
            const double endBar = juce::jmax (lastEnd, startBar + 0.25);
            if (auto clip = project.addMidiClip (recordInstrumentTrackId, startBar, endBar - startBar))
            {
                const juce::ScopedLock sl (project.lock);
                for (auto n : notes)
                {
                    n.start -= startBar;
                    n.length = juce::jmax (0.05, n.length);
                    clip->notes.push_back (n);
                }
                added = true;
            }
        }
    }

    if (added) project.changed();
    if (onRecordingFinished) onRecordingFinished();
}

void AudioEngine::allNotesOff()
{
    for (auto& t : project.tracks)
    {
        if (t->synth) t->synth->allNotesOff();
        if (t->instrument) t->pendingNotesOff = true;
    }
}

// =============================================================================
//  Preview
// =============================================================================
void AudioEngine::preview (AudioDataPtr data)
{
    const juce::SpinLock::ScopedLockType sl (previewLock);
    previewData = std::move (data);
    previewPos = previewData != nullptr ? 0.0 : -1.0;
}

void AudioEngine::preview (AudioDataPtr data, double startSample)
{
    const juce::SpinLock::ScopedLockType sl (previewLock);
    previewData = std::move (data);
    previewPos = previewData != nullptr ? juce::jlimit (0.0, (double) juce::jmax (0, previewData->buffer.getNumSamples() - 2), startSample) : -1.0;
}

void AudioEngine::stopPreview()
{
    const juce::SpinLock::ScopedLockType sl (previewLock);
    previewPos = -1.0;
    previewData = nullptr;
}

// =============================================================================
//  Device callbacks
// =============================================================================
void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate = device->getCurrentSampleRate();
    blockSize = device->getCurrentBufferSizeSamples();
    master.setSize (2, blockSize * 2);
    midiCollector.reset (sampleRate);
    for (auto& c : deviceCollectors) c.reset (sampleRate);
    for (auto& b : deviceMidi) b.ensureSize (2048);

    {
        const auto active = device->getActiveInputChannels();
        int pos = 0;
        for (int ch = 0; ch < (int) inputPos.size(); ++ch)
            inputPos[(size_t) ch] = active[ch] ? pos++ : -1;
    }

    maxBlock = juce::jmax (1024, blockSize);
    fxTemp.setSize (8, maxBlock);

    const juce::ScopedLock sl (project.lock);
    for (auto& t : project.tracks)
    {
        t->scratch.setSize (2, maxBlock);
        t->inScratch.setSize (2, maxBlock);
        if (t->tuner) prepareProcessor (*t->tuner);
        if (t->synth) t->synth->prepare (sampleRate);
        if (t->instrument && t->instrument->processor) prepareProcessor (*t->instrument->processor);
        for (auto& f : t->fx) if (f->processor) prepareProcessor (*f->processor);
    }
    for (auto& f : project.masterFx) if (f->processor) prepareProcessor (*f->processor);
}

// =============================================================================
//  Effects & plugins
// =============================================================================
void AudioEngine::prepareProcessor (juce::AudioProcessor& p)
{
    p.setPlayHead (this);
    p.setRateAndBufferSizeDetails (sampleRate, maxBlock);
    p.prepareToPlay (sampleRate, maxBlock);
}

FxPtr AudioEngine::createFx (const juce::String& type, const juce::PluginDescription* desc, juce::String& error)
{
    auto slot = std::make_shared<FxSlot>();
    slot->type = type;

    if (type == "builtin:drums")
    {
        slot->processor = std::make_unique<DrumMachine>();
    }
    else if (type.startsWith ("builtin:"))
    {
        slot->processor = createBuiltinFx (type.fromFirstOccurrenceOf (":", false, false));
        if (slot->processor == nullptr) { error = "Unknown effect " + type; return nullptr; }
    }
    else if (type == "plugin" && desc != nullptr)
    {
        slot->plugin = *desc;
        auto instance = pluginHost.formats.createPluginInstance (*desc, sampleRate, maxBlock, error);
        if (instance == nullptr) return nullptr;

        // stereo in / stereo out on the main buses; extra buses (sidechains etc.) off
        instance->disableNonMainBuses();
        juce::AudioProcessor::BusesLayout layout;
        if (instance->getBusCount (true) > 0)  layout.inputBuses.add (juce::AudioChannelSet::stereo());
        if (instance->getBusCount (false) > 0) layout.outputBuses.add (juce::AudioChannelSet::stereo());
        for (int i = 1; i < instance->getBusCount (true); ++i)  layout.inputBuses.add (juce::AudioChannelSet::disabled());
        for (int i = 1; i < instance->getBusCount (false); ++i) layout.outputBuses.add (juce::AudioChannelSet::disabled());
        instance->setBusesLayout (layout);
        slot->processor = std::move (instance);
    }
    else
    {
        error = "Nothing to load";
        return nullptr;
    }

    prepareProcessor (*slot->processor);
    return slot;
}

void AudioEngine::processFx (FxSlot& slot, juce::AudioBuffer<float>& stereo, juce::MidiBuffer& midi, int n)
{
    auto* p = slot.processor.get();
    if (p == nullptr || slot.bypassed.load()) return;

    const int ins = p->getTotalNumInputChannels(), outs = p->getTotalNumOutputChannels();
    const int needed = juce::jmax (ins, outs, 1);

    if (needed == 2)
    {
        juce::AudioBuffer<float> view (stereo.getArrayOfWritePointers(), 2, 0, n);
        p->processBlock (view, midi);
        return;
    }

    // mono or multi-channel plugins: run them in a scratch buffer
    if (fxTemp.getNumChannels() < needed || fxTemp.getNumSamples() < n)
        fxTemp.setSize (juce::jmax (needed, 2), juce::jmax (n, maxBlock), false, false, true);
    juce::AudioBuffer<float> view (fxTemp.getArrayOfWritePointers(), needed, 0, n);
    view.clear();
    if (ins == 1)
    {
        view.copyFrom (0, 0, stereo, 0, 0, n);
        view.applyGain (0, 0, n, 0.5f);
        view.addFrom (0, 0, stereo, 1, 0, n, 0.5f);
    }
    else
        for (int ch = 0; ch < juce::jmin (2, ins); ++ch) view.copyFrom (ch, 0, stereo, ch, 0, n);

    p->processBlock (view, midi);

    if (outs == 1) { stereo.copyFrom (0, 0, view, 0, 0, n); stereo.copyFrom (1, 0, view, 0, 0, n); }
    else           for (int ch = 0; ch < 2; ++ch) stereo.copyFrom (ch, 0, view, ch, 0, n);
}

void AudioEngine::processChain (std::vector<FxPtr>& chain, juce::AudioBuffer<float>& buffer, int n)
{
    for (auto& f : chain)
    {
        emptyMidi.clear();
        processFx (*f, buffer, emptyMidi, n);
    }
}

juce::Optional<juce::AudioPlayHead::PositionInfo> AudioEngine::getPosition() const
{
    PositionInfo info;
    const double ppq = project.beatAt (playheadSeconds);
    const double bpm = project.bpmAt (ppq);
    info.setBpm (bpm);
    info.setTimeSignature (TimeSignature { project.beatsPerBar, 4 });
    info.setTimeInSeconds (playheadSeconds);
    info.setTimeInSamples ((juce::int64) (playheadSeconds * sampleRate));
    info.setPpqPosition (ppq);
    info.setPpqPositionOfLastBarStart (std::floor (ppq / project.beatsPerBar) * project.beatsPerBar);
    info.setIsPlaying (playheadRunning);
    info.setIsRecording (recording.load());
    info.setIsLooping (project.loopEnabled);
    return info;
}

void AudioEngine::audioDeviceStopped() {}

void AudioEngine::handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& m)
{
    const int i = source != nullptr ? midiInputIds.indexOf (source->getIdentifier()) : -1;
    if (i >= 0) deviceCollectors[(size_t) i].addMessageToQueue (m);
    else        midiCollector.addMessageToQueue (m);
}

const juce::MidiBuffer* AudioEngine::midiFor (const Track& t, int source) const
{
    if (source == -1) return t.id == liveInputTrackId.load() ? &liveMidi : nullptr;
    if (source >= 0 && source < midiInputIds.size()) return &deviceMidi[(size_t) source];
    return nullptr;
}

void AudioEngine::resolveMidiInputs()
{
    juce::uint32 claimed = 0;
    const juce::ScopedLock sl (project.lock);
    for (auto& t : project.tracks)
    {
        int idx = -1;
        if (t->midiInput == "none") idx = -2;
        else if (t->midiInput.isNotEmpty())
        {
            idx = midiInputNames.indexOf (t->midiInput);
            if (idx < 0) idx = -2;   // that device isn't connected right now
        }
        t->midiInputIndex = idx;
        if (idx >= 0) claimed |= (1u << idx);
    }
    claimedDevices = claimed;
}

juce::StringArray AudioEngine::getAudioInputNames() const
{
    if (auto* dev = deviceManager.getCurrentAudioDevice()) return dev->getInputChannelNames();
    return {};
}

void AudioEngine::enableAllInputs()
{
    // every hardware input is switched on; each track picks the one it records from
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr) return;
    const int n = juce::jmin (64, dev->getInputChannelNames().size());
    auto setup = deviceManager.getAudioDeviceSetup();
    if (n == 0 || (! setup.useDefaultInputChannels && setup.inputChannels.countNumberOfSetBits() >= n)) return;
    setup.useDefaultInputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange (0, n, true);
    deviceManager.setAudioDeviceSetup (setup, true);
}

juce::String AudioEngine::describeInput (const Track& t)
{
    if (t.type == Track::Type::Audio)
    {
        if (t.audioInput < 0) return "No input";
        return t.audioInputStereo ? "In " + juce::String (t.audioInput + 1) + "+" + juce::String (t.audioInput + 2)
                                  : "In " + juce::String (t.audioInput + 1);
    }
    if (t.midiInput.isEmpty()) return "All MIDI";
    if (t.midiInput == "none") return "No input";
    return t.midiInput;
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                    int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr) juce::FloatVectorOperations::clear (out[ch], numSamples);

    // ---- live MIDI from hardware + on-screen keyboard ----
    liveMidi.clear();
    midiCollector.removeNextBlockOfMessages (liveMidi, numSamples);
    const auto claimed = claimedDevices.load();
    for (int i = 0; i < midiInputIds.size(); ++i)
    {
        auto& dm = deviceMidi[(size_t) i];
        dm.clear();
        deviceCollectors[(size_t) i].removeNextBlockOfMessages (dm, numSamples);
        if ((claimed & (1u << i)) == 0) liveMidi.addEvents (dm, 0, numSamples, 0);   // nobody claimed it: the selected track hears it
    }
    keyboardState.processNextMidiBuffer (liveMidi, 0, numSamples, true);

    // ---- count-in before recording ----
    bool countedIn = false;
    const bool countingInNow = countInLeft.load() > 0;
    if (const int left0 = countInLeft.load(); left0 > 0)
    {
        if (countInBuf.getNumSamples() < numSamples) countInBuf.setSize (1, numSamples, false, false, true);
        auto* c = countInBuf.getWritePointer (0);
        int left = left0;
        for (int i = 0; i < numSamples; ++i)
        {
            float v = 0.0f;
            if (left > 0)
            {
                const int pos = countInTotal - left;
                if (pos % countInBeatLen == 0)
                {
                    ciSamplesLeft = (int) (0.03 * sampleRate);
                    ciPhase = 0;
                    ciAccent = (pos / countInBeatLen) % juce::jmax (1, project.beatsPerBar) == 0;
                }
                --left;
            }
            if (ciSamplesLeft > 0)
            {
                const float env = (float) ciSamplesLeft / (float) (0.03 * sampleRate);
                v = 0.4f * env * env * (float) std::sin (ciPhase);
                ciPhase += juce::MathConstants<double>::twoPi * (ciAccent ? 1600.0 : 1100.0) / sampleRate;
                --ciSamplesLeft;
            }
            c[i] = v;
        }
        countInLeft = left;
        countedIn = true;
        if (left <= 0) { recording = true; playing = true; }   // the count is done: go
    }

    const bool run = playing.load();
    const double startPos = positionSeconds.load();

    // ---- recording ----
    capturedThisBlock = false;
    if (recording && run)
    {
        const juce::SpinLock::ScopedTryLockType sl (previewLock);
        if (sl.isLocked())
        {
            capturedThisBlock = numSamples <= 16384 && numRecSlots.load() > 0;
            if (recordFirstSec.load() < 0.0) recordFirstSec = startPos;   // the take starts exactly here
            capturePlaybackTo = capturedThisBlock ? playbackSlot : nullptr;
            auto chan = [&] (int hw) -> const float*
            {
                const int p = hw >= 0 && hw < (int) inputPos.size() ? inputPos[(size_t) hw] : -1;
                return p >= 0 && p < numIn && in[p] != nullptr ? in[p] : silence.get();
            };
            if (numSamples <= 16384)
                for (int i = 0; i < numRecSlots.load(); ++i)
                {
                    const auto& slot = recSlots[(size_t) i];
                    const float* chans[2] = { chan (slot.left), chan (slot.right) };
                    slot.writer->write (chans, numSamples);
                    const int pc = recPeakCount[(size_t) i].load();
                    if (pc < slot.peakCap)
                    {
                        float pk = 0.0f;
                        for (int k = 0; k < numSamples; ++k) pk = juce::jmax (pk, std::abs (chans[0][k]), std::abs (chans[1][k]));
                        slot.peaks[pc] = pk;
                        recPeakCount[(size_t) i] = pc + 1;
                    }
                }
        }
    }
    // the keys: every block while recording or counting in, waiting for the lock if it must (the UI only
    // holds it for a moment) so no note is ever lost. Notes played during the count-in land on the first beat.
    if (recordInstrumentTrackId >= 0 && ((recording && run) || countingInNow))
    {
        const auto* src = recordMidiSource == -1 ? &liveMidi
                        : recordMidiSource >= 0 && recordMidiSource < midiInputIds.size() ? &deviceMidi[(size_t) recordMidiSource] : nullptr;
        const juce::SpinLock::ScopedLockType sl (previewLock);
        if (src != nullptr) captureLiveNotes (*src, startPos, numSamples);
    }

    // The UI holds the lock only for tiny edits, so wait a moment for it (up to half a millisecond)
    // rather than dropping the whole block. If it's still busy, fade out smoothly instead of clicking.
    bool gotLock = project.lock.tryEnter();
    if (! gotLock)
    {
        const auto t0 = juce::Time::getHighResolutionTicks();
        const auto budget = juce::Time::secondsToHighResolutionTicks (0.0005);
        while (! (gotLock = project.lock.tryEnter()) && juce::Time::getHighResolutionTicks() - t0 < budget)
            std::this_thread::yield();
    }
    if (! gotLock)
    {
        ++missedBlocks;
        const int fade = juce::jmin (numSamples, 128);
        for (int ch = 0; ch < numOut; ++ch)
            if (out[ch] != nullptr)
            {
                const float last = lastOut[juce::jmin (ch, 1)];
                for (int i = 0; i < fade; ++i) out[ch][i] = last * (1.0f - (float) (i + 1) / (float) fade);
            }
        lastOut[0] = lastOut[1] = 0.0f;
        needsFadeIn = true;
        capturePlayback (out, numOut, numSamples);
        return;
    }
    struct Unlocker { juce::CriticalSection& c; ~Unlocker() { c.exit(); } } unlocker { project.lock };

    if (master.getNumSamples() < numSamples) master.setSize (2, numSamples, false, false, true);
    juce::AudioBuffer<float> mix (master.getArrayOfWritePointers(), 2, 0, numSamples);
    mix.clear();

    if (! run && wasPlaying) allNotesOff();
    wasPlaying = run;
    liveIn = in; liveNumIn = numIn;
    struct InputClear { AudioEngine& e; ~InputClear() { e.liveIn = nullptr; e.liveNumIn = 0; } } inputClear { *this };

    if (run)
    {
        double pos = startPos;
        int done = 0;
        while (done < numSamples)
        {
            int n = numSamples - done;
            const double loopStartSec = project.secondsAt (project.loopStart);
            const double loopEndSec   = project.secondsAt (project.loopEnd);
            const bool looping = project.loopEnabled && ! recording && loopEndSec > loopStartSec;

            if (looping && pos < loopEndSec && pos + n / sampleRate > loopEndSec)
                n = juce::jlimit (1, n, (int) std::ceil ((loopEndSec - pos) * sampleRate));

            juce::AudioBuffer<float> sub (master.getArrayOfWritePointers(), 2, done, n);
            renderBlock (sub, pos, n, true, liveMidi, done, true);
            if (metronomeOn) renderMetronome (sub, pos, n);

            pos += n / sampleRate;
            if (looping && pos >= loopEndSec - 1.0e-9)
            {
                pos = loopStartSec;
                allNotesOff();
            }
            done += n;
        }
        // only advance if nobody moved the playhead meanwhile
        double expected = startPos;
        positionSeconds.compare_exchange_strong (expected, pos);
    }
    else
    {
        renderBlock (mix, startPos, numSamples, false, liveMidi, 0, true);
    }

    // ---- master ----
    playheadSeconds = startPos;
    playheadRunning = run;
    processMaster (mix, startPos, numSamples);
    softClip (mix, numSamples);
    if (countedIn)
        for (int ch = 0; ch < 2; ++ch) mix.addFrom (ch, 0, countInBuf, 0, 0, numSamples);
    project.masterMeterL = juce::jmax (mix.getMagnitude (0, 0, numSamples), project.masterMeterL.load() * 0.85f);
    project.masterRmsL = mix.getRMSLevel (0, 0, numSamples);
    project.masterRmsR = mix.getRMSLevel (1, 0, numSamples);
    {
        int sp = project.scopePos.load();
        const float* l = mix.getReadPointer (0); const float* rr = mix.getReadPointer (1);
        for (int i = 0; i < numSamples; ++i) { project.scope[(size_t) sp] = 0.5f * (l[i] + rr[i]); sp = (sp + 1) & (Project::scopeSize - 1); }
        project.scopePos = sp;
        project.scopeRate = sampleRate;
    }
    project.masterMeterR = juce::jmax (mix.getMagnitude (1, 0, numSamples), project.masterMeterR.load() * 0.85f);

    // ---- library preview (not affected by master volume or meters) ----
    {
        const juce::SpinLock::ScopedTryLockType sl (previewLock);
        if (sl.isLocked() && previewData != nullptr && previewPos.load() >= 0)
        {
            double p = previewPos.load();
            const double step = previewData->sampleRate / sampleRate;
            const int len = previewData->buffer.getNumSamples();
            for (int i = 0; i < numSamples; ++i, p += step)
            {
                const int i0 = (int) p;
                if (i0 + 1 >= len) { p = -1; break; }
                const float frac = (float) (p - i0);
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* src = previewData->buffer.getReadPointer (ch);
                    mix.addSample (ch, i, 0.8f * (src[i0] + frac * (src[i0 + 1] - src[i0])));
                }
            }
            previewPos = p;
        }
    }

    if (needsFadeIn)   // coming back after a skipped block: ramp in rather than jump
    {
        for (int ch = 0; ch < 2; ++ch) mix.applyGainRamp (ch, 0, juce::jmin (numSamples, 128), 0.0f, 1.0f);
        needsFadeIn = false;
    }
    if (numSamples > 0) { lastOut[0] = mix.getSample (0, numSamples - 1); lastOut[1] = mix.getSample (1, numSamples - 1); }

    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::copy (out[ch], mix.getReadPointer (juce::jmin (ch, 1)), numSamples);
    // monitoring trim (Sugar's loudness-matched A/B): only what you hear, ramped so it never clicks
    {
        const float target = juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 24.0f, monitorTrimDb.load()));
        if (std::abs (target - monitorGain) > 1.0e-5f || std::abs (monitorGain - 1.0f) > 1.0e-5f)
        {
            for (int ch = 0; ch < numOut; ++ch)
                if (out[ch] != nullptr)
                {
                    const float step = (target - monitorGain) / (float) juce::jmax (1, numSamples);
                    float gg = monitorGain;
                    for (int i = 0; i < numSamples; ++i) { gg += step; out[ch][i] *= gg; }
                }
            monitorGain = target;
        }
    }
    capturePlayback (out, numOut, numSamples);
}

void AudioEngine::capturePlayback (float* const* out, int numOut, int numSamples)
{
    // what went out, sample for sample with what came in this block
    if (! capturedThisBlock) return;
    capturedThisBlock = false;
    const juce::SpinLock::ScopedLockType sl (previewLock);   // held only for moments: the writer can't close meanwhile
    if (playbackSlot == nullptr || playbackSlot != capturePlaybackTo) return;
    const float* chans[2] = { numOut > 0 && out[0] != nullptr ? out[0] : silence.get(),
                              numOut > 1 && out[1] != nullptr ? out[1] : (numOut > 0 && out[0] != nullptr ? out[0] : silence.get()) };
    capturePlaybackTo->write (chans, numSamples);
}

// =============================================================================
//  Rendering
// =============================================================================
void AudioEngine::processMaster (juce::AudioBuffer<float>& mix, double startSec, int numSamples)
{
    auto& m = *project.master;
    const double beat0 = project.beatAt (startSec);
    const double beat1 = project.beatAt (startSec + numSamples / sampleRate);
    float vol0 = project.masterVolume, vol1 = vol0;
    bool volAuto = false;
    for (auto& lane : m.automation)
    {
        if (lane.points.empty()) continue;
        const float v0 = lane.valueAt (beat0), v1 = lane.valueAt (beat1);
        if (lane.kind == AutomationLane::Kind::Volume)
        {
            vol0 = AutomationLane::valueToVolume (v0); vol1 = AutomationLane::valueToVolume (v1); volAuto = true;
        }
        else if (auto* param = m.getAutomationParameter (lane); param != nullptr && std::abs (param->getValue() - v0) > 1.0e-4f)
            param->setValue (v0);
    }
    m.autoVolume = volAuto ? vol1 : -1.0f;
    processChain (project.masterFx, mix, numSamples);
    for (int ch = 0; ch < mix.getNumChannels(); ++ch) mix.applyGainRamp (ch, 0, numSamples, vol0, vol1);
}

void AudioEngine::renderBlock (juce::AudioBuffer<float>& out, double startSec, int numSamples, bool transportRunning,
                               const juce::MidiBuffer& live, int liveOffset, bool includeLive)
{
    bool anySolo = false;
    for (auto& t : project.tracks)
        anySolo = anySolo || t->solo;

    // submixes: each gathers its tracks into its bus this block
    auto submixFor = [this] (const Track& t) -> Track*
    {
        if (t.submixId == 0 || t.isSubmix) return nullptr;
        for (auto& s : project.tracks) if (s->id == t.submixId && s->isGroup()) return s.get();
        return nullptr;
    };
    for (auto& t : project.tracks)
        if (t->isSubmix)
        {
            if (t->bus.getNumSamples() < numSamples) t->bus.setSize (2, juce::jmax (numSamples, maxBlock), false, false, true);
            t->bus.clear();
        }
    // soloing a submix plays its tracks; soloing one of its tracks keeps the submix open
    auto soloed = [&] (const Track& t)
    {
        if (t.solo) return true;
        if (auto* s = submixFor (t); s != nullptr && s->solo) return true;
        if (t.isReturn)   // open for the soloed tracks that send to it
        {
            for (auto& c : project.tracks)
                if (c->solo) for (auto& s : c->sends) if (s.returnId == t.id) return true;
            return false;
        }
        if (t.isSubmix)
            for (auto& c : project.tracks) if (c->solo && c->submixId == t.id && ! c->isSubmix) return true;
        return false;
    };

    // playing one clip on its own: only its track is heard
    const int soloClip = transportRunning ? soloClipId.load() : 0;
    const Track* soloClipTrack = nullptr;
    if (soloClip != 0)
        for (auto& t : project.tracks)
            for (auto& c : t->clips)
                if (c->id == soloClip) soloClipTrack = t.get();

    playheadSeconds = startSec;
    playheadRunning = transportRunning;

    // Devices that listen to another track (vocoder) run after the tracks they
    // listen to, which keep a copy of their audio for them.
    auto listeners = [] (Track& t, std::vector<SidechainUser*>& found)
    {
        found.clear();
        auto check = [&found] (const FxPtr& f)
        {
            if (f != nullptr && f->processor != nullptr)
                if (auto* u = dynamic_cast<SidechainUser*> (f->processor.get()); u != nullptr && u->sidechainTrackId.load() != 0)
                    found.push_back (u);
        };
        check (t.instrument);
        for (auto& f : t.fx) check (f);
    };
    // reused between blocks so the audio thread doesn't allocate once warmed up
    static thread_local std::vector<Track*> order;
    static thread_local std::vector<int> neededSources;
    static thread_local std::vector<SidechainUser*> users;
    order.clear(); neededSources.clear();
    for (auto& tp : project.tracks)
    {
        auto tagOwner = [&tp] (const FxPtr& f)
        {
            if (f != nullptr && f->processor != nullptr)
                if (auto* u = dynamic_cast<SidechainUser*> (f->processor.get())) u->ownerTrackId = tp->id;
        };
        tagOwner (tp->instrument);
        for (auto& f : tp->fx) tagOwner (f);
        listeners (*tp, users);
        if (users.empty()) order.push_back (tp.get());
        for (auto* u : users) neededSources.push_back (u->sidechainTrackId.load());
    }
    for (auto& tp : project.tracks)
    {
        listeners (*tp, users);
        if (! users.empty()) order.push_back (tp.get());
    }
    // submixes after the tracks that play into them
    {
        static thread_local std::vector<Track*> subs;
        subs.clear();
        size_t w = 0;
        for (auto* t : order) { if (t->isSubmix) subs.push_back (t); else order[w++] = t; }
        order.resize (w);
        // groups first (they can send to returns), returns last (everything has sent to them by then)
        std::stable_partition (subs.begin(), subs.end(), [] (Track* t) { return ! t->isReturn; });
        order.insert (order.end(), subs.begin(), subs.end());
    }

    for (auto* tptr : order)
    {
        auto& t = *tptr;
        listeners (t, users);
        for (auto* u : users)
        {
            u->sidechain = nullptr;
            for (auto& src : project.tracks)
                if (src->id == u->sidechainTrackId.load() && src.get() != &t && src->sidechainOut.getNumSamples() >= numSamples)
                    u->sidechain = &src->sidechainOut;
        }

        // ---- automation: read every lane at this point in the song ----
        const double beat0 = project.beatAt (startSec);
        const double beat1 = project.beatAt (startSec + numSamples / sampleRate);
        float vol0 = t.volume, vol1 = t.volume, pan0 = t.pan, pan1 = t.pan;
        bool volAuto = false, panAuto = false;
        float chanV[AutomationLane::numChannelParams];
        bool chanOn[AutomationLane::numChannelParams] {};
        for (int k = 0; k < AutomationLane::numChannelParams; ++k) chanV[k] = AutomationLane::channelDefault (k);
        for (auto& lane : t.automation)
        {
            if (lane.points.empty()) continue;
            const float v0 = lane.valueAt (beat0), v1 = lane.valueAt (beat1);
            switch (lane.kind)
            {
                case AutomationLane::Kind::Volume: vol0 = AutomationLane::valueToVolume (v0); vol1 = AutomationLane::valueToVolume (v1); volAuto = true; break;
                case AutomationLane::Kind::Pan:    pan0 = AutomationLane::valueToPan (v0);    pan1 = AutomationLane::valueToPan (v1);    panAuto = true; break;
                case AutomationLane::Kind::Channel:
                    if (lane.paramIndex >= 0 && lane.paramIndex < AutomationLane::numChannelParams) { chanV[lane.paramIndex] = v1; chanOn[lane.paramIndex] = true; }
                    break;
                case AutomationLane::Kind::Effect:
                case AutomationLane::Kind::Instrument:
                    if (auto* param = t.getAutomationParameter (lane); param != nullptr && std::abs (param->getValue() - v0) > 1.0e-4f)
                        param->setValue (v0);
                    break;
            }
        }
        t.autoVolume = volAuto ? vol1 : -1.0f;
        t.autoPan = panAuto ? pan1 : -2.0f;

        renderTrack (t, startSec, numSamples, transportRunning, live, liveOffset, includeLive);
        if (t.isSubmix)
            for (int ch = 0; ch < 2; ++ch) t.scratch.addFrom (ch, 0, t.bus, ch, 0, numSamples);   // its tracks, mixed
        processChain (t.fx, t.scratch, numSamples);   // insert effects run even when stopped, so tails ring out
        processChannel (t, numSamples, chanV, chanOn);   // the track's automated filters and pitch
        for (auto* u : users) u->sidechain = nullptr;

        if (std::find (neededSources.begin(), neededSources.end(), t.id) != neededSources.end())
        {
            if (t.sidechainOut.getNumSamples() < numSamples) t.sidechainOut.setSize (2, juce::jmax (numSamples, maxBlock), false, false, true);
            for (int ch = 0; ch < 2; ++ch) t.sidechainOut.copyFrom (ch, 0, t.scratch, ch, 0, numSamples);
        }

        const int soloRender = renderSoloTrack.load();
        const bool audible = soloClip != 0   ? &t == soloClipTrack
                           : soloRender != 0 ? t.id == soloRender            // a stem: just this track
                                             : ! t.mute && (! anySolo || soloed (t));
        if (offlineRender && analysisTap) analysisTap (t, t.scratch, numSamples, audible, vol1, pan1);   // Sugar, offline only

        // sends to returns (not when one clip or one stem plays on its own): before or after the fader
        const bool sending = audible && ! t.sends.empty() && ! t.isReturn && soloClip == 0 && soloRender == 0;
        auto sendTo = [&] (bool pre)
        {
            for (auto& s : t.sends)
            {
                if (s.preFader != pre || s.level <= 0.0f) continue;
                for (auto& r : project.tracks)
                    if (r->id == s.returnId && r->isReturn && r->bus.getNumSamples() >= numSamples)
                    {
                        for (int ch = 0; ch < 2; ++ch) r->bus.addFrom (ch, 0, t.scratch, ch, 0, numSamples, s.level);
                        break;
                    }
            }
        };
        if (sending) sendTo (true);

        auto left  = [] (float v, float p) { return v * juce::jmin (1.0f, 1.0f - p); };
        auto right = [] (float v, float p) { return v * juce::jmin (1.0f, 1.0f + p); };
        t.scratch.applyGainRamp (0, 0, numSamples, left (vol0, pan0), left (vol1, pan1));
        t.scratch.applyGainRamp (1, 0, numSamples, right (vol0, pan0), right (vol1, pan1));
        if (sending) sendTo (false);

        const float ml = audible ? t.scratch.getMagnitude (0, 0, numSamples) : 0.0f;
        const float mr = audible ? t.scratch.getMagnitude (1, 0, numSamples) : 0.0f;
        t.meterL = juce::jmax (ml, t.meterL.load() * 0.85f);
        t.meterR = juce::jmax (mr, t.meterR.load() * 0.85f);

        if (audible)
        {
            // into its submix (unless one clip or one stem is playing on its own), else to the master
            auto* sub = (soloClip == 0 && soloRender == 0) ? submixFor (t) : nullptr;
            auto& dest = sub != nullptr ? sub->bus : out;
            for (int ch = 0; ch < 2; ++ch)
                dest.addFrom (ch, 0, t.scratch, ch, 0, numSamples);
        }
    }
}

// The track's own filters and pitch, driven by automation lanes. Off (and costing nothing) until a lane has points.
void AudioEngine::processChannel (Track& t, int n, const float* v, const bool* on)
{
    using A = AutomationLane;
    auto& st = t.chan;
    auto& b = t.scratch;
    const float sr = (float) sampleRate;

    // ---- low-pass and high-pass: state-variable filters, the cutoff gliding across the block ----
    for (int which = 0; which < 2; ++which)
    {
        const bool lowPass = which == 0;
        const int cut = lowPass ? A::LowPassCutoff : A::HighPassCutoff, res = lowPass ? A::LowPassResonance : A::HighPassResonance;
        if (! on[cut] && ! on[res]) { auto& z = lowPass ? st.lp : st.hp; z[0][0] = z[0][1] = z[1][0] = z[1][1] = 0; continue; }
        const float target = juce::jlimit (20.0f, sr * 0.45f, A::valueToHz (v[cut]));
        float& hz = lowPass ? st.lpHz : st.hpHz;
        const float k = 1.4142f * (1.0f - 0.93f * juce::jlimit (0.0f, 1.0f, v[res]));   // 1/Q: resonance up to Q ~10
        auto& z = lowPass ? st.lp : st.hp;
        for (int i0 = 0; i0 < n; i0 += 16)
        {
            hz += 0.25f * (target - hz);   // smooth, no zipper noise
            const float g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (10.0f, sr * 0.45f, hz) / sr);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const int i1 = juce::jmin (n, i0 + 16);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = b.getWritePointer (ch);
                float& ic1 = z[ch][0];
                float& ic2 = z[ch][1];
                for (int i = i0; i < i1; ++i)
                {
                    const float x = d[i];
                    const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                    ic1 = 2.0f * v1 - ic1;
                    ic2 = 2.0f * v2 - ic2;
                    d[i] = lowPass ? v2 : x - k * v1 - v2;
                }
            }
        }
    }

    // ---- pitch: a granular shifter, faded in only while the pitch is away from zero ----
    const float semis = on[A::Pitch] ? A::valueToSemitones (v[A::Pitch]) : 0.0f;
    const bool wanted = std::abs (semis) > 0.02f;
    if (! wanted && st.shMix < 1.0e-4f) { st.shMix = 0; return; }
    if (! st.shifter.isPrepared()) st.shifter.prepare (sampleRate);
    for (int i = 0; i < n; ++i)
    {
        st.semis += 0.002f * (semis - st.semis);
        st.shMix += 0.002f * ((wanted ? 1.0f : 0.0f) - st.shMix);
        const float x0 = b.getSample (0, i), x1 = b.getSample (1, i);
        float y0, y1;
        st.shifter.tick (x0, x1, std::pow (2.0, st.semis / 12.0), y0, y1);
        b.setSample (0, i, x0 + st.shMix * (y0 - x0));
        b.setSample (1, i, x1 + st.shMix * (y1 - x1));
    }
}

const float* AudioEngine::inputChannel (int hw) const
{
    const int p = hw >= 0 && hw < (int) inputPos.size() ? inputPos[(size_t) hw] : -1;
    return liveIn != nullptr && p >= 0 && p < liveNumIn ? liveIn[p] : nullptr;
}

void AudioEngine::renderTrack (Track& t, double startSec, int numSamples, bool transportRunning,
                               const juce::MidiBuffer& live, int liveOffset, bool includeLive)
{
    if (t.scratch.getNumSamples() < numSamples) t.scratch.setSize (2, numSamples, false, false, true);
    t.scratch.clear();

    // ---- live input: monitoring and the tuner ----
    const bool mon = t.monitor.load(), tun = t.tunerOn.load() && t.tuner != nullptr;
    if (includeLive && (mon || tun) && t.type == Track::Type::Audio && ! t.isSubmix && t.audioInput >= 0)
    {
        const float* l = inputChannel (t.audioInput);
        const float* r = t.audioInputStereo ? inputChannel (t.audioInput + 1) : l;
        if (r == nullptr) r = l;
        if (l != nullptr)
        {
            if (t.inScratch.getNumSamples() < numSamples) t.inScratch.setSize (2, numSamples, false, false, true);
            juce::AudioBuffer<float> inBuf (t.inScratch.getArrayOfWritePointers(), 2, 0, numSamples);
            inBuf.copyFrom (0, 0, l + liveOffset, numSamples);
            inBuf.copyFrom (1, 0, r + liveOffset, numSamples);
            if (mon) for (int ch = 0; ch < 2; ++ch) t.scratch.addFrom (ch, 0, inBuf, ch, 0, numSamples);
            if (tun)
            {
                juce::MidiBuffer none;
                t.tuner->processBlock (inBuf, none);
            }
        }
    }

    const auto tm = project.tempo();
    auto secOf = [&tm] (double beat) { return tm.secondsAt (beat); };
    const double endSec = startSec + numSamples / sampleRate;

    if (t.type == Track::Type::Audio)
    {
        if (! transportRunning) return;

        const int soloClip = soloClipId.load();
        for (auto& c : t.clips)
        {
            if (soloClip != 0 && c->id != soloClip) continue;
            if (soloClip == 0 && (t.laneMuted (c->lane) || c->muted)) continue;
            const AudioData* data = c->getPlaybackAudio();
            if (data == nullptr) continue;
            const double cs = secOf (c->startBeat);
            const double ce = cs + c->lengthSeconds;
            if (ce <= startSec || cs >= endSec) continue;

            const auto& src = data->buffer;
            const int srcLen = src.getNumSamples();
            const double ratio = data->sampleRate / sampleRate;
            const int fadeLen = (int) (0.003 * sampleRate);
            const int clipLenSamples = (int) (c->lengthSeconds * sampleRate);
            const float clipGain = c->gainDb == 0.0f ? 1.0f : juce::Decibels::decibelsToGain (c->gainDb);

            const int i0 = juce::jmax (0, (int) std::ceil ((cs - startSec) * sampleRate));
            const int i1 = juce::jmin (numSamples, (int) std::ceil ((ce - startSec) * sampleRate));

            for (int i = i0; i < i1; ++i)
            {
                const double tInClip = startSec + i / sampleRate - cs;
                const double sp = (c->offsetSeconds + tInClip) * data->sampleRate;
                const int s0 = (int) sp;
                if (s0 < 0 || s0 + 1 >= srcLen) continue;
                const float frac = (float) (sp - s0);

                // tiny fades at the clip edges avoid clicks
                const int posInClip = (int) (tInClip * sampleRate);
                float g = clipGain;
                if (posInClip < fadeLen) g *= (float) posInClip / (float) fadeLen;
                else if (clipLenSamples - posInClip < fadeLen) g *= (float) (clipLenSamples - posInClip) / (float) fadeLen;
                // longer fades / crossfades set on the clip (equal-power curves)
                if (c->fadeInSeconds > 0 && tInClip < c->fadeInSeconds)
                    g *= (float) std::sin (juce::MathConstants<double>::halfPi * tInClip / c->fadeInSeconds);
                if (c->fadeOutSeconds > 0 && c->lengthSeconds - tInClip < c->fadeOutSeconds)
                    g *= (float) std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, c->lengthSeconds - tInClip) / c->fadeOutSeconds);

                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* s = src.getReadPointer (ch);
                    t.scratch.addSample (ch, i, g * (s[s0] + frac * (s[s0 + 1] - s[s0])));
                }
            }
            juce::ignoreUnused (ratio);
        }
        return;
    }

    // ---- instrument track ----
    auto& midi = t.midiScratch;
    midi.clear();

    if (! transportRunning) t.midiCursor = -1.0;
    if (transportRunning)
    {
        auto toSample = [&] (double sec) { return juce::jlimit (0, numSamples - 1, (int) ((sec - startSec) * sampleRate)); };
        const int soloClip = soloClipId.load();
        const double endSecBlock = startSec + numSamples / sampleRate;

        // Playback starting (or jumping) in the middle of notes: start the notes that are already held there,
        // so a chord started earlier still sounds. A jump while playing first stops what was sounding.
        if (std::abs (startSec - t.midiCursor) > 0.5 / sampleRate)
        {
            if (t.midiCursor >= 0.0) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            for (auto& c : t.clips)
            {
                if (soloClip != 0 && c->id != soloClip) continue;
                if (soloClip == 0 && (t.laneMuted (c->lane) || c->muted)) continue;
                const double cs = secOf (c->startBeat), ce = secOf (c->startBeat + c->lengthBeats);
                if (startSec <= cs + 1.0e-9 || startSec >= ce) continue;
                for (auto& n : c->notes)
                {
                    const double on = secOf (c->startBeat + juce::jmax (0.0, n.start));
                    const double off = secOf (c->startBeat + juce::jmin (n.start + n.length, c->lengthBeats));
                    if (on < startSec - 1.0e-9 && off > startSec + 1.0e-6)
                        midi.addEvent (juce::MidiMessage::noteOn (1, n.pitch, n.velocity), 0);
                }
            }
        }
        t.midiCursor = endSecBlock;

        // note-offs first so a repeated note retriggers cleanly
        for (int pass = 0; pass < 2; ++pass)
            for (auto& c : t.clips)
            {
                if (soloClip != 0 && c->id != soloClip) continue;
                if (soloClip == 0 && pass == 1 && (t.laneMuted (c->lane) || c->muted)) continue;   // note-offs still go out
                const double cs = secOf (c->startBeat);
                if (cs >= endSec || secOf (c->startBeat + c->lengthBeats) < startSec - 1.0) continue;
                // the block's beats: notes outside them are skipped before working out their times
                const double b0 = tm.beatAt (startSec) - c->startBeat - 1.0e-6, b1 = tm.beatAt (endSec) - c->startBeat + 1.0e-6;

                for (auto& n : c->notes)
                {
                    // trimmed away; a note the clip's start cuts into plays from the clip's start
                    if (n.start >= c->lengthBeats || n.start + n.length <= 0.0) continue;
                    const double nOn = juce::jmax (0.0, n.start), nOff = juce::jmin (n.start + n.length, c->lengthBeats);
                    if ((nOn < b0 || nOn > b1) && (nOff < b0 || nOff > b1)) continue;
                    const double on  = secOf (c->startBeat + nOn);
                    const double off = secOf (c->startBeat + nOff);

                    if (pass == 0 && off >= startSec && off < endSec)
                        midi.addEvent (juce::MidiMessage::noteOff (1, n.pitch), toSample (off));
                    if (pass == 1 && on >= startSec && on < endSec)
                        midi.addEvent (juce::MidiMessage::noteOn (1, n.pitch, n.velocity), toSample (on));
                }
            }
    }

    juce::ignoreUnused (live);
    if (const auto* src = includeLive ? midiFor (t, t.midiInputIndex.load()) : nullptr)
        for (const auto meta : *src)
            if (meta.samplePosition >= liveOffset && meta.samplePosition < liveOffset + numSamples)
                midi.addEvent (meta.getMessage(), meta.samplePosition - liveOffset);

    if (t.instrument != nullptr && t.instrument->processor != nullptr)
    {
        if (t.pendingNotesOff.exchange (false))
        {
            // the stop goes first, so notes starting in this same block (and held notes picked up mid-way) still play
            juce::MidiBuffer first;
            first.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            first.addEvent (juce::MidiMessage::allSoundOff (1), 0);
            first.addEvents (midi, 0, -1, 0);
            midi.swapWith (first);
        }
        processFx (*t.instrument, t.scratch, midi, numSamples);
    }
    else if (t.synth)
    {
        t.synth->render (t.scratch, midi, 0, numSamples);
    }
}

void AudioEngine::renderMetronome (juce::AudioBuffer<float>& out, double startSec, int numSamples)
{
    // the tempo across one block is taken as steady (a change lands on a block boundary at most a few ms late)
    const double beatStart = project.beatAt (startSec);
    const double bps = project.bpmAt (beatStart) / 60.0;
    double prevBeat = beatStart;

    for (int i = 0; i < numSamples; ++i)
    {
        const double beat = beatStart + (i / sampleRate) * bps;
        if ((long long) std::floor (beat) != (long long) std::floor (prevBeat) || (i == 0 && std::abs (beat - std::round (beat)) < 1.0e-9))
        {
            metronomeSamplesLeft = (int) (0.03 * sampleRate);
            metronomePhase = 0;
            metronomeAccent = ((int) std::round (std::floor (beat + 1.0e-9))) % project.beatsPerBar == 0;
        }
        prevBeat = beat;

        if (metronomeSamplesLeft > 0)
        {
            const double f = metronomeAccent ? 1600.0 : 1100.0;
            const float env = (float) metronomeSamplesLeft / (float) (0.03 * sampleRate);
            const float v = 0.35f * env * env * (float) std::sin (metronomePhase);
            metronomePhase += juce::MathConstants<double>::twoPi * f / sampleRate;
            --metronomeSamplesLeft;
            out.addSample (0, i, v);
            out.addSample (1, i, v);
        }
    }
}

void AudioEngine::captureLiveNotes (const juce::MidiBuffer& live, double blockStartSec, int)
{
    for (const auto meta : live)
    {
        const auto m = meta.getMessage();
        // counting in, the playhead stands still: notes played then belong to the first beat
        const double beat = project.beatAt (blockStartSec + (playing.load() ? meta.samplePosition / sampleRate : 0.0));
        const int p = m.getNoteNumber();
        if (m.isNoteOn())
        {
            heldNoteStart[(size_t) p] = beat;
            heldNoteVelocity[(size_t) p] = m.getFloatVelocity();
        }
        else if (m.isNoteOff() && heldNoteStart[(size_t) p] >= 0)
        {
            if (recordedNotes.size() < recordedNotes.capacity())
                recordedNotes.push_back ({ p, heldNoteStart[(size_t) p], beat - heldNoteStart[(size_t) p], heldNoteVelocity[(size_t) p] });
            heldNoteStart[(size_t) p] = -1.0;
        }
    }
}

// =============================================================================
//  Mixdown
// =============================================================================
bool AudioEngine::renderRange (juce::AudioBuffer<float>& out, double startBeat, double endBeat, const std::function<bool (double)>& progress, juce::String& error)
{
    return renderSpan (out, 0, true, startBeat, endBeat, progress, error);
}

bool AudioEngine::renderMix (juce::AudioBuffer<float>& out, int soloTrackId, bool withMaster, const std::function<bool (double)>& progress, juce::String& error)
{
    return renderSpan (out, soloTrackId, withMaster, 0.0, -1.0, progress, error);
}

bool AudioEngine::renderSpan (juce::AudioBuffer<float>& out, int soloTrackId, bool withMaster, double startBeat, double endBeat,
                              const std::function<bool (double)>& progress, juce::String& error)
{
    if (project.getEndBeat() <= 0 && endBeat <= startBeat) { error = "The project is empty."; return false; }
    // sample libraries still loading (just after opening a project): wait for them, up to a minute
    for (int waited = 0; waited < 600; ++waited)
    {
        bool busy = false;
        for (auto& t : project.tracks) if (t->instrument && t->instrument->processor) busy = busy || multiSamplerIsLoading (t->instrument->processor.get());
        if (! busy) break;
        if (progress && ! progress (0.0)) { error = "Cancelled"; return false; }
        juce::Thread::sleep (100);
    }
    const juce::ScopedLock sl (project.lock);   // the live callback goes silent while we render

    const bool span = endBeat > startBeat;
    const double fromSec = span ? project.secondsAt (startBeat) : 0.0;
    const double songSec = project.secondsAt (span ? endBeat : project.getEndBeat()) - fromSec;
    const double totalSec = songSec + (span ? 2.0 : 6.0);   // room for reverb / delay tails, trimmed below
    const auto total = (juce::int64) (totalSec * sampleRate);
    if (total > (juce::int64) std::numeric_limits<int>::max() / 2) { error = "The song is too long to mix down."; return false; }
    out.setSize (2, (int) total);
    out.clear();

    auto forEachProcessor = [this] (auto&& fn)
    {
        for (auto& t : project.tracks)
        {
            if (t->instrument && t->instrument->processor) fn (*t->instrument->processor);
            for (auto& f : t->fx) if (f->processor) fn (*f->processor);
        }
        for (auto& f : project.masterFx) if (f->processor) fn (*f->processor);
    };
    forEachProcessor ([] (juce::AudioProcessor& p) { p.setNonRealtime (true); p.reset(); });
    for (auto& t : project.tracks) if (t->synth) t->synth->allNotesOff();

    allNotesOff();
    renderSoloTrack = soloTrackId;
    offlineRender = true;
    const int block = 512;
    juce::MidiBuffer none;
    for (auto& t : project.tracks)
        if (t->scratch.getNumSamples() < block) t->scratch.setSize (2, block);

    bool cancelled = false;
    for (juce::int64 done = 0; done < total; done += block)
    {
        const int n = (int) std::min<juce::int64> (block, total - done);
        juce::AudioBuffer<float> sub (out.getArrayOfWritePointers(), 2, (int) done, n);
        const double at = fromSec + (double) done / sampleRate;
        renderBlock (sub, at, n, true, none, 0, false);
        playheadSeconds = at;
        if (withMaster) processMaster (sub, at, n);
        if (! analysing.load()) softClip (sub, n);   // Sugar measures the real peaks, before the safety clipper
        if (progress && (done / block) % 64 == 0 && ! progress ((double) done / (double) total)) { cancelled = true; break; }
    }
    renderSoloTrack = 0;
    offlineRender = false;
    allNotesOff();
    forEachProcessor ([] (juce::AudioProcessor& p) { p.reset(); p.setNonRealtime (false); });
    if (cancelled) { error = "Cancelled."; return false; }

    // end where the sound has died away (but never before the song ends)
    int last = (int) (songSec * sampleRate);
    for (int i = out.getNumSamples() - 1; i > last; --i)
        if (std::abs (out.getSample (0, i)) > 1.0e-4f || std::abs (out.getSample (1, i)) > 1.0e-4f) { last = i; break; }
    out.setSize (2, juce::jmin (out.getNumSamples(), last + (int) (0.05 * sampleRate)), true, false, true);
    return true;
}

bool AudioEngine::renderToFile (const juce::File& file, juce::String& error)
{
    stop();
    juce::AudioBuffer<float> mix;
    if (! renderMix (mix, 0, true, {}, error)) return false;
    return exporter::write (mix, sampleRate, {}, {}, file, error);
}

} // namespace rs
