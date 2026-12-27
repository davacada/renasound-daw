# sugar. — the intelligent sound engine (Sugar 0.1)

Sugar is RENASOUND's mixing assistant. It **listens** to the whole song (one offline render), **works out
which part is which**, **proposes** changes with a reason for each one, and **applies only what the person
accepts**, as one undo step with an A/B comparison.

Sugar 0.1 ships one working mode, **Balance** (gain staging, volume and panning). Clean, Mix and Master are
shown in the window as "soon".

---

## 1. Where things live

| File | What it does |
|---|---|
| `Source/Sugar/SugarAnalysis.h/.cpp` | Session analysis: the measurements, track metadata, role identification, `sugar.analysis/1` JSON |
| `Source/Sugar/SugarPlan.h/.cpp` | Mixing instructions: the `sugar.instructions/1` schema, parsing, **validation**, applying, A/B, undo |
| `Source/Sugar/SugarProvider.h` | The decision-engine interface (`rs::sugar::Provider`) |
| `Source/Sugar/SugarBalance.cpp` | Sugar's local engine: Balance, the knobs, the creative-direction reader |
| `Source/Sugar/SugarWindow.h/.cpp` | The floating window (faceplate, spectrum screen, knobs, modes, A/B, undo, review list) |

Changes outside `Source/Sugar/` (small, and inactive unless Sugar is listening):

- `AudioEngine.h/.cpp`: `analysisTap` (a callback that is only set while Sugar analyses), `analysing` and
  `offlineRender` flags. While Sugar analyses, the mixdown's safety soft-clipper is skipped so real peaks are measured.
- `Model.h/.cpp`: `Project::editSerial`, a counter that goes up on every edit, undo and redo. Sugar's
  UNDO button only works while Sugar's own change is still the latest.
- `MainComponent.h/.cpp`: the **Sugar** button (right after **Mix down**) and the window.
- `CMakeLists.txt`: the new sources.
- `Tests/RenderTest.cpp`: `--sugar`, `--sugardir` and `--stemproject` test modes.

The project file format is unchanged: Sugar only changes things a person could change by hand (faders,
pans, the master fader, built-in effects and their parameters), so a project mixed with Sugar opens in
any RENASOUND.

---

## 2. How a run works

```
ADD SUGAR
  └─ SugarJob (its own thread)
       1. analyse()   one offline render (AudioEngine::renderMix, as a mixdown does) measures every track
                      after its effects and before its fader, and the master output   → SessionAnalysis
       2. identifyRoles()                                                              → role + confidence + reasons
       3. Provider::propose (analysis JSON, settings JSON)                             → instructions JSON
       4. Plan::fromJson() + validate() against the project as it is now               → Validation
  └─ the window lists every accepted change (with its reason); the person ticks what they want
APPLY SELECTED
  └─ validate() again (the project may have changed), then Applier::apply(): Project::beginEdit() (one undo step),
     changes made under Project::lock, new effects created outside the lock and added with Project::addFx
A / B   Applier::showB(): switches only the values Sugar changed; anything changed by hand since is left alone
UNDO    Applier::undo(): Project::undo(), only if Sugar's step is still the last edit (editSerial)
```

Rules that always hold:

- Nothing runs on the real-time audio thread. The render takes the project lock the way a mixdown does
  (the live output is silent for those seconds); playback is stopped first.
- Nothing happens while RENASOUND is **recording**: ADD SUGAR, APPLY, A/B and UNDO are disabled, and
  `validate()` / `Applier::apply()` refuse.
- **Recordings are never touched.** Sugar changes mixer settings only.
- **Muted tracks** are left alone. **Automated** volume, pan and effect parameters are left alone unless
  `Settings::allowAutomatedChanges` is set (the 0.1 window never sets it).
- Existing effects are never removed or reordered; new ones are added after them (or at a given index).
- Nothing is applied without the person pressing APPLY SELECTED.
- While the window is closed, Sugar has no timer, no thread and no tap: it costs nothing.

---

## 3. The analysis: `sugar.analysis/1`

```jsonc
{
  "schema": "sugar.analysis/1",
  "project": "Cumbia Sucia", "bpm": 105, "lengthSeconds": 117.7, "sampleRate": 44100,
  "bands": [ { "id": "sub", "fromHz": 20, "toHz": 60 }, ... ],          // the 10 bands used below
  "master": {
    "volume": 0.9, "effects": [ "builtin:buscomp", "builtin:limiter" ],
    "output": { /* a Measure, with truePeakDb */ }
  },
  "tracks": [ {
    "id": 113, "name": "Audio 4", "kind": "audio" | "instrument" | "submix",
    "instrument": "builtin:drums",                                       // instrument tracks
    "effects": [ "builtin:reverb (bypassed)", "builtin:dyneq" ], "effectUids": [ 47, 49 ],
    "volume": 1.0, "volumeDb": 0.0, "pan": 0.0, "mute": false, "solo": false,
    "submixId": 0,                                                       // 0 = plays straight into the master
    "automation": { "volume": false, "pan": false, "other": [ "fx:49:3", "lpcut" ] },
    "clips": 2,
    "preFader": { /* a Measure: after the track's effects, before its fader */ },
    "postFaderLoudnessLufs": -27.6,                                      // preFader loudness + fader (+ its submix fader)
    "identification": { "role": "leadVocal", "confidence": 0.6, "reasons": [ "sounds like a voice ...", "the most present vocal: the lead" ] }
  } ]
}
```

A **Measure**:

| Field | Meaning |
|---|---|
| `loudnessLufs` | integrated, gated loudness (ITU-R BS.1770 K-weighting, 400 ms blocks, absolute and relative gates) |
| `peakDb` | sample peak, dBFS |
| `truePeakDb` | 4× oversampled peak, dBTP (master only) |
| `rmsDb` | RMS over the parts with sound |
| `crestDb` | peak minus RMS |
| `dynamicRangeLu` | short-term (3 s) loudness, 95th minus 10th percentile |
| `active` | fraction of the song with sound (100 ms chunks above −60 dBFS) |
| `correlation` | stereo L/R correlation, −1..1 |
| `sideToMidDb` | side energy against mid energy (very negative = mono) |
| `transientDb` | median jump of the hits above the 30 ms before them (10 ms envelope) |
| `onsetsPerSecond` | how often it hits, per second of sound |
| `bandsDb` | each band's share of the energy, dB relative to the total |

Roles: `leadVocal`, `backingVocal`, `kick`, `snare`, `drums`, `percussion`, `hihat`, `bass`, `harmonic`,
`leadInstrument`, `fx`, `unknown`. Identification uses track and clip names (English and Spanish), the
instrument, the effect chain (auto-tune or de-esser suggests a vocal; delay-only chains on short phrases
suggest vocal throws) and the sound (syllable-rate onsets with presence and no sub suggest a voice; low
end with hits suggests a kick). There is exactly one lead vocal: the most present one.

---

## 4. The instructions: `sugar.instructions/1`

```jsonc
{
  "schema": "sugar.instructions/1",
  "provider": "Sugar local engine 0.1",
  "mode": "balance",                                // balance | clean | mix | master
  "summary": "Balanced around the lead vocal: ...",
  "identification": [ { "trackId": 113, "role": "leadVocal", "why": "..." } ],   // optional, informative
  "tracks": [
    { "trackId": 2,  "volume": 0.4, "why": "Kick: +12.7 LU against the lead vocal ..." },  // linear gain 0..1.5
    { "trackId": 44, "volumeChangeDb": -3.0, "pan": -0.3, "why": "..." }                   // or a change in dB (±48)
  ],
  "effects": [                                      // insert a RENASOUND built-in effect
    { "trackId": 113, "type": "builtin:eq", "position": -1, "params": { "lowCut": 90, "highGain": 2 }, "why": "..." },
    { "trackId": "master", "type": "builtin:limiter", "params": { "ceiling": -1 }, "why": "..." }
  ],
  "parameters": [                                   // adjust a built-in effect that's already there
    { "trackId": 113, "fxUid": 48, "param": "threshold", "value": -24, "why": "..." }
  ],
  "master": { "volume": 0.8, "why": "..." }         // the master fader, linear 0..1.5
}
```

Values are always in the parameter's own units (dB, Hz, %, ms, as shown in RENASOUND). The ids of a built-in
effect's parameters are its RENASOUND parameter ids (for example `eq`: `lowCut`, `lowFreq`, `lowGain`,
`midFreq`, `midGain`, `midQ`, `highFreq`, `highGain`).

**Validation** (`rs::sugar::validate`) refuses, with a reason the person can read:

- anything while recording;
- unknown tracks, effects (`fxUid`) or parameters;
- volumes outside 0..1.5, pans outside −1..1, parameter values outside the parameter's range (rejected, not clamped);
- non-numeric values, unknown schemas, more than 512 instructions;
- effects that aren't RENASOUND built-ins (no plugins, no paths, no names that aren't on the built-in list);
- parameter changes on plugins;
- muted tracks; automated volume / pan / parameters (unless allowed);
- a second change for the same track.

Text fields are cut to 400 characters and control characters are removed. **Nothing in a plan is ever
executed**: it is read as data, checked, shown, and applied only through the operations above.

---

## 5. Adding a decision engine

Implement `rs::sugar::Provider` (`Source/Sugar/SugarProvider.h`):

```cpp
class MyProvider : public rs::sugar::Provider
{
public:
    juce::String getName() const override { return "My engine"; }
    bool supports (rs::sugar::Mode m) const override { return m == rs::sugar::Mode::Balance; }
    bool isLocal() const override { return false; }   // say so if it calls a network service

    // On Sugar's background thread. Never touch the project or the engine here.
    juce::String propose (const juce::String& analysisJson, const juce::String& settingsJson, juce::String& error) override
    {
        // read "sugar.analysis/1", decide, return "sugar.instructions/1"
    }
};
```

`settingsJson` is `Settings::toVar()`:

```json
{ "mode": "balance", "warmth": 0.5, "intensity": 0.5, "space": 0.5,
  "direction": "vocals forward, punchy drums, keep the ukulele", "allowAutomatedChanges": false }
```

Then make `SugarPanel` create your provider instead of (or next to) `createLocalProvider()`. An external
model (a local LLM or a cloud API) fits the same way: send the two JSON documents, return the
instructions. Everything it returns still goes through `validate()` and the person's confirmation.
Sugar 0.1 has no network code and needs no API key.

---

## 6. The local Balance engine

1. **Reference.** The lead vocal, else the kick or drums, else the loudest part.
2. **Targets.** Where each kind of part usually sits, in LU against the lead vocal:
   lead vocal 0, kick / drums −1, lead instrument −2, bass −3, snare −3.5, backing vocal −6,
   chords / keys −6, percussion −9, effects −9, hats −11, unidentified −7.
   A group of parts with the same role sits a little lower each (up to −4.5 LU), so the group as a whole lands where one part would.
3. **Corrections.** Each part moves `(target − measured) × strength × trust`, where strength comes from
   Intensity (35–100 %), trust comes from the identification confidence, and the move is capped
   (3–9 dB by Intensity, 3 dB for unidentified parts). Moves under 1 dB are skipped. A fader never goes past its top (1.5).
4. **Knobs.**
   - **Warmth:** kick and bass up to ±2 dB, hats ∓2 dB, percussion ∓1 dB, vocals ∓0.5 dB.
   - **Intensity:** strength and cap, and drums up to ±1.5 dB.
   - **Space:** effects up to ±2 dB, backing vocals ±1 dB, and how wide groups are spread.
5. **Pans.**
   - The lead vocal, kick, snare and bass are brought halfway back to the centre if they're more than 25 % off it.
   - Groups of two or more backing vocals, chords / keys, percussion or hats that all sit in the middle are
     spread left/right, 20–70 % depending on Space.
   - Existing pans that aren't in the middle are kept.
6. **Creative direction.** Simple phrases are understood, for example:
   - "vocals a bit louder" and "drums way up, less hats";
   - "more bass", "wider" / "narrower", "warmer", "brighter", "punchy";
   - "keep / leave / don't touch the ukulele", or any track name.

   What was understood is shown under the text field ("Heard: …").
7. **Master.** The master fader makes up the level the track changes took away, so the song stays about as
   loud as before. If the master's true peak would go over −1 dBTP, it is held under it instead.

---

## 7. Tests

`RenderTest --sugar <folder of stems | project.renasound> ["direction"]` runs everything end to end:

- builds the session and analyses it;
- prints every track's loudness, role and reasons;
- writes `sugar-analysis.json` and `sugar-instructions.json`;
- validates, applies, and checks that A equals the mix before, B equals the mix after, and UNDO restores it;
- re-analyses to confirm the levels moved as planned;
- feeds a hostile plan (unknown track, out-of-range values, a plugin path, an unknown parameter, an unknown effect, a negative master volume) and checks that every item is refused.

`RenderTest --sugardir "text"` prints what the direction reader understood.

---

## 8. Known limits (0.1)

- Only **Balance** works. Clean (EQ / de-essing), Mix (effects and space) and Master (loudness) come later.
  The schema can already carry effects and parameters, and the validator already checks them.
- Roles come from names, effects and the sound. Tracks called "Audio 7" with plain recordings can be
  misread, for example a vocal throw read as a backing vocal. The review list shows what Sugar thinks each track is.
- Balance works on integrated loudness: it does not yet look at sections (verse / chorus) or at masking
  between parts.
- While Sugar listens, the project is locked as during a mixdown: edits made in the main window wait until it's done.
- Submix faders are not changed; tracks inside a submix are balanced with the submix's fader taken into account.
