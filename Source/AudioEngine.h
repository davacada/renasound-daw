#pragma once
#include "Model.h"

namespace rs
{

// Finds, remembers and loads third-party plugins (VST3 everywhere, Audio Units on Mac).
class PluginHost
{
public:
    PluginHost();
    ~PluginHost();

    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList knownPlugins;
    std::unique_ptr<juce::PropertiesFile> settings;

    juce::Array<juce::PluginDescription> getEffects() const;
    juce::Array<juce::PluginDescription> getInstruments() const;
    juce::File getDeadMansPedalFile() const;
    void save();
};

// =============================================================================
//  The audio engine: owns the audio device, plays the project, records,
//  plays the metronome, previews library sounds and renders mixdowns.
// =============================================================================
class AudioEngine : public juce::AudioIODeviceCallback,
                    public juce::MidiInputCallback,
                    private juce::ChangeListener,
                    public juce::AudioPlayHead
{
public:
    explicit AudioEngine (Project&);
    // An engine with no audio device, for rendering a private copy of a project (Sugar's sandbox).
    // It never opens hardware, never takes MIDI, and leaves the app-wide hooks alone.
    struct Offline { double sampleRate = 44100.0; };
    AudioEngine (Project&, Offline);
    ~AudioEngine() override;
    bool isOffline() const { return offline; }
    void prepareAllOffline();   // offline engines: get every track and effect ready to render

    // Monitoring only (Sugar's loudness-matched A/B): a gain on what you hear, never on mixdowns or saved settings
    std::atomic<float> monitorTrimDb { 0.0f };

    juce::AudioDeviceManager deviceManager;
    juce::MidiKeyboardState keyboardState;   // on-screen + computer keyboard + MIDI hardware
    PluginHost pluginHost;

    // Builds an effect / instrument slot, ready to process. type is "builtin:<id>" or "plugin".
    FxPtr createFx (const juce::String& type, const juce::PluginDescription*, juce::String& error);

    // AudioPlayHead: lets synced effects and plugins follow RENASOUND's tempo and transport
    juce::Optional<PositionInfo> getPosition() const override;

    // ---- transport (message thread) ----
    void play();
    void stop();
    void togglePlay()               { isPlaying() ? stop() : play(); }

    // plays one clip on its own (the editor's play button); stops at the clip's end
    void playClip (int clipId);
    int getPlayingClipId() const    { return soloClipId.load(); }
    void updateClipPlayback();      // message thread, from a timer: stops at the end of the clip

    // what's being recorded right now, for drawing it as it forms
    struct RecordingPreview
    {
        double startBeat = 0, nowBeat = 0;
        int instrumentTrackId = -1;
        std::vector<MidiNote> notes;                       // absolute beats
        struct Audio { int trackId = -1; std::vector<float> peaks; };
        std::vector<Audio> audio;                          // peaks spread evenly from startBeat to nowBeat
    };
    bool getRecordingPreview (RecordingPreview&);
    void startRecording();
    bool isPlaying() const          { return playing.load(); }
    bool isRecording() const        { return recording.load(); }
    bool isCountingIn() const       { return countInLeft.load() > 0; }
    int countInBeatsLeft() const;   // for the clock while counting in
    double getPositionBeats() const;
    void setPositionBeats (double);

    std::atomic<bool> metronomeOn { false };
    std::atomic<int> liveInputTrackId { -1 };     // which instrument track the keyboard plays

    // ---- inputs (message thread) ----
    juce::StringArray getAudioInputNames() const;                 // hardware inputs of the current device
    juce::StringArray getMidiInputNames() const { return midiInputNames; }
    void resolveMidiInputs();                                     // after a track's MIDI input changed
    static juce::String describeInput (const Track&);             // "1+2", "In 3", "All MIDI", ...

    // ---- library preview ----
    void preview (AudioDataPtr);
    void preview (AudioDataPtr, double startSample);   // from a point (A / B switching keeps the position)
    void stopPreview();
    double getPreviewPosition() const { return previewPos.load(); }   // in the preview's samples, -1 when nothing plays

    // ---- mixdown ----
    bool renderToFile (const juce::File&, juce::String& errorOut);
    // renders the song (or one track, for a stem) into `out` at the engine's sample rate.
    // progress gets 0..1 and can return false to cancel. Safe to call from a background thread.
    bool renderMix (juce::AudioBuffer<float>& out, int soloTrackId, bool withMasterProcessing,
                    const std::function<bool (double)>& progress, juce::String& errorOut);
    // the same for a stretch of the song [startBeat, endBeat), with a short tail (limón con sal's previews)
    bool renderRange (juce::AudioBuffer<float>& out, double startBeat, double endBeat,
                      const std::function<bool (double)>& progress, juce::String& errorOut);
    double getSampleRate() const { return sampleRate; }
private:
    bool renderSpan (juce::AudioBuffer<float>& out, int soloTrackId, bool withMaster, double startBeat, double endBeat,
                     const std::function<bool (double)>& progress, juce::String& error);
public:

    // Where recordings and rendered audio go: the project's own "Recordings" folder (next to its .renasound
    // file, inside the project's folder) once it has been saved; until then the shared Music/Renasound/Recordings,
    // and those files move into the project's folder when it's first saved (see takeUnsavedMedia).
    static juce::File getRecordingsFolder();
    static juce::File getSharedRecordingsFolder();
    static void setActiveProject (const Project*);                 // the one whose file decides the folder
    static juce::File newMediaFile (const juce::String& name);     // a new, unused .wav in that folder (remembered while unsaved)
    static std::vector<juce::File> takeUnsavedMedia();             // the files written while the project had no folder (and forgets them)
    static void adoptUnsavedMedia (const std::vector<juce::File>&); // a recovered untitled song's takes: they move with it when it's saved
    // Saves the project as <name>/<name>.renasound with <name>/Recordings beside it (no extra folder when the chosen
    // place already is a folder of that name). A project saved for the first time takes the recordings made
    // before it had a folder along. Returns the project file, or an empty File (and the reason) when it fails.
    static juce::File projectFileInOwnFolder (const juce::File& chosen);
    static juce::File saveProjectInOwnFolder (Project&, const juce::File& chosen, juce::StringArray& notMoved, juce::String& error);
    // Keeps only the takes the song uses: audio files in the project's Recordings folder that neither the project,
    // its undo history, nor any other project file in its folder mentions (and nothing else holds) go to the
    // Trash / Recycle Bin. Run after saving and after opening. Returns how many went.
    static int tidyRecordings (const Project&);

    // Fired on the message thread when a recording has become a clip.
    std::function<void()> onRecordingFinished;
    std::function<void (const juce::String&)> onNotice;

    // Offline analysis (Sugar): while renderMix runs, each track's audio after its effects and before its
    // fader, every block. Unset (and costing nothing) the rest of the time; never called by the live callback.
    std::function<void (const Track&, const juce::AudioBuffer<float>&, int numSamples, bool audible, float volume, float pan)> analysisTap;
    bool isAnalysing() const { return analysing.load(); }
    std::atomic<bool> analysing { false };
    bool offlineRender = false;   // true only inside renderMix
    bool offline = false;
    float monitorGain = 1.0f;   // audio thread
    std::atomic<bool> removePlaybackFromTakes { true };   // clean the song out of takes when it leaked into the input

    // ---- AudioIODeviceCallback ----
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

private:
    Project& project;

    std::atomic<bool> playing { false }, recording { false };
    double playStartBeat = 0;   // where play was pressed (message thread)
    int quietTicks = 0;         // timer ticks past the song's end with the output silent
    std::atomic<double> positionSeconds { 0 };
    double sampleRate = 44100.0;
    int blockSize = 512;
    bool wasPlaying = false;

    juce::AudioBuffer<float> master;
    // Live MIDI waits for the next audio block and no longer: every note that arrived since the last block
    // plays at the start of this one (a MidiMessageCollector would spread them over the block and add a block of delay).
    struct LiveQueue
    {
        juce::SpinLock lock;
        juce::MidiBuffer pending;
        void addMessageToQueue (const juce::MidiMessage& m) { const juce::SpinLock::ScopedLockType l (lock); pending.addEvent (m, 0); }
        void removeNextBlockOfMessages (juce::MidiBuffer& out, int)
        {
            const juce::SpinLock::ScopedTryLockType l (lock);
            if (! l.isLocked() || pending.isEmpty()) return;   // busy this instant: they play next block
            out.addEvents (pending, 0, -1, 0);
            pending.clear();
        }
        void reset (double) { const juce::SpinLock::ScopedLockType l (lock); pending.clear(); pending.ensureSize (4096); }
    };
    LiveQueue midiCollector;                      // on-screen / computer keyboard and unknown devices
    juce::MidiBuffer liveMidi;                    // what the selected track hears

    // MIDI devices, each with its own queue so a track can listen to just one
    static constexpr int maxMidiDevices = 16;
    juce::StringArray midiInputNames, midiInputIds;
    std::array<LiveQueue, maxMidiDevices> deviceCollectors;
    std::array<juce::MidiBuffer, maxMidiDevices> deviceMidi;
    std::atomic<juce::uint32> claimedDevices { 0 };   // devices given to a particular track
    const juce::MidiBuffer* midiFor (const Track&, int midiSource) const;

    // hardware input channel -> position in the callback's input array (-1 = inactive)
    std::array<int, 64> inputPos {};
    juce::HeapBlock<float> silence;
    void enableAllInputs();
    void changeListenerCallback (juce::ChangeBroadcaster*) override { enableAllInputs(); }

    // recording
    juce::TimeSliceThread writerThread { "Renasound recorder" };
    struct Take { int trackId; int left, right; juce::File file; std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer; std::vector<float> peaks; };
    std::vector<Take> takes;                         // one per armed audio track (message thread)
    // what was sent to the outputs while recording, to find and remove playback that leaks into takes
    juce::File playbackFile;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> playbackWriter;
    juce::AudioFormatWriter::ThreadedWriter* playbackSlot = nullptr;   // audio thread's copy, set under previewLock
    void capturePlayback (float* const* out, int numOut, int numSamples);
    bool capturedThisBlock = false;                                       // audio thread
    juce::AudioFormatWriter::ThreadedWriter* capturePlaybackTo = nullptr;  // audio thread
    struct RecSlot { juce::AudioFormatWriter::ThreadedWriter* writer = nullptr; int left = 0, right = 0; float* peaks = nullptr; int peakCap = 0; };
    std::array<RecSlot, 64> recSlots;                // what the audio thread writes
    std::array<std::atomic<int>, 64> recPeakCount {};
    std::atomic<int> soloClipId { 0 };
    std::atomic<int> renderSoloTrack { 0 };   // mixdown of one stem
    // count-in: clicks before recording starts
    std::atomic<int> countInLeft { 0 };
    int countInTotal = 0, countInBeatLen = 1, ciSamplesLeft = 0;
    double ciPhase = 0;
    bool ciAccent = false;
    juce::AudioBuffer<float> countInBuf;
    double soloClipReturnBeat = 0;
    std::atomic<int> numRecSlots { 0 };
    double recordStartBeat = 0;
    std::atomic<double> recordFirstSec { -1.0 };   // where the first recorded block really was (audio thread)
    int recordInstrumentTrackId = -1;
    int recordMidiSource = -1;
    std::vector<MidiNote> recordedNotes;            // audio thread fills, message thread reads after stop
    std::array<double, 128> heldNoteStart {};
    std::array<float, 128> heldNoteVelocity {};

    // preview
    AudioDataPtr previewData;
    std::atomic<double> previewPos { -1 };
    juce::SpinLock previewLock;
public:
    std::atomic<int> missedBlocks { 0 };   // blocks skipped because the project was being edited (for diagnostics)
    void prepareProcessor (juce::AudioProcessor&);   // ready a processor for this device's rate and block size
private:
    float lastOut[2] {};                    // last output sample, to fade out cleanly if a block is skipped
    bool needsFadeIn = false;

    double metronomePhase = 0;
    int metronomeSamplesLeft = 0;
    bool metronomeAccent = false;

    void processMaster (juce::AudioBuffer<float>& mix, double startSeconds, int numSamples);   // master automation, effects, volume
    void renderBlock (juce::AudioBuffer<float>& out, double startSeconds, int numSamples, bool transportRunning,
                      const juce::MidiBuffer& live, int liveOffset, bool includeLive);
    void renderTrack (Track&, double startSec, int numSamples, bool transportRunning,
                      const juce::MidiBuffer& live, int liveOffset, bool includeLive);
    void renderMetronome (juce::AudioBuffer<float>&, double startSec, int numSamples);
    void captureLiveNotes (const juce::MidiBuffer&, double blockStartSec, int numSamples);
    void finishRecording();
    void allNotesOff();
    void processFx (FxSlot&, juce::AudioBuffer<float>&, juce::MidiBuffer&, int numSamples);
    void processChain (std::vector<FxPtr>&, juce::AudioBuffer<float>&, int numSamples);

    juce::AudioBuffer<float> fxTemp;
    juce::MidiBuffer emptyMidi;
    double playheadSeconds = 0;
    bool playheadRunning = false;
    int maxBlock = 1024;
    // the hardware input of the block being rendered (for monitoring and the track tuners)
    const float* const* liveIn = nullptr;
    int liveNumIn = 0;
    const float* inputChannel (int hw) const;
    void processChannel (Track&, int numSamples, const float* values, const bool* active);
};

} // namespace rs
