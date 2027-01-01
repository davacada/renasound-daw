# sugar. — the intelligent sound engine (Sugar 0.3, in progress)

Sugar is RENASOUND's mixing and mastering assistant. It **listens** to the whole song, **works out which part
is which** (and lets you correct it), **proposes** changes with a reason for each, **tries the proposal in a
private copy of the project, measures the result and improves it**, and **applies only what you accept**, as one
undo step, with a loudness-matched A/B.

Modes: **Balance**, **Clean**, **Mix**, **Master** and **Full Sugar** (Clean → Balance → Mix → Evaluate → Master).
Everything runs on your computer. There is no account, no API key and no network code.

---

## 1. Where things live

| File | What it does |
|---|---|
| `Source/Sugar/SugarAnalysis.h/.cpp` | Session analysis (`sugar.analysis/2`): per-track and master measurements, cross-track relations, role identification and corrections |
| `Source/Sugar/SugarSandbox.h/.cpp` | The sandbox: a private copy of the project with its own engine that never opens the audio device; project fingerprints |
| `Source/Sugar/SugarPlan.h/.cpp` | Instructions (`sugar.instructions/1`): parsing, **validation**, applying, A/B, undo |
| `Source/Sugar/SugarProvider.h` | The decision-engine interface (`propose`, and the optional `refine` for evaluation) |
| `Source/Sugar/SugarEvaluate.h/.cpp` | Evaluation loop, Full Sugar, merging stages into one plan, `sugar.evaluation/1` |
| `Source/Sugar/SugarGenre.h/.cpp` | Genre profiles, the automatic guess, loudness presets, tonal targets |
| `Source/Sugar/SugarLocal.h/.cpp` | Shared parts of the local engine (reading the analysis, knobs, the EQ builder) |
| `Source/Sugar/SugarBalance.cpp` | Balance and the provider itself |
| `Source/Sugar/SugarIntent.h/.cpp` | 0.3: the creative direction read into rules (`MixIntent`), and what each part is in the song (`Priority`) |
| `Source/Sugar/SugarClean.cpp` | Clean |
| `Source/Sugar/SugarMix.cpp` | Mix |
| `Source/Sugar/SugarMaster.cpp` | Master |
| `Source/Sugar/SugarRefine.cpp` | What one evaluation round changes, per mode |
| `Source/Sugar/SugarWindow.h/.cpp` | The window |

Changes outside `Source/Sugar/`:

- `AudioEngine.h/.cpp`
  - an **offline engine** (`AudioEngine (Project&, Offline)`) for the sandbox: no device, no MIDI, no global hooks;
  - `prepareAllOffline()`;
  - `monitorTrimDb`, the loudness-matching gain, applied to **what you hear only** (the live output), never to mixdowns, stems or the project;
  - `analysisTap` now also gets the fader and pan.
- `Fx3.cpp`, the **Limiter**: a new **True Peak** switch (4× oversampled detection, 0.15 dB of margin). It is off by default, so projects made before 0.44 sound exactly the same.
- `Tests/RenderTest.cpp`: `--sandbox`, `--sugaran`, `--sugar2`, `--sugarsafety`, `--fxparams`.

The project file format is unchanged: Sugar only changes what a person could change by hand (faders, pans, the
master fader, built-in effects and their settings).

---

## 2. How a run works

```
ADD SUGAR (or FULL SUGAR)
  └─ on the message thread: Sandbox (a copy of the project as it is now: same audio, copies of the effects)
  └─ SugarJob thread, inside the sandbox only:
       1. listen       one offline render of the copy measures every track and the master   → SessionAnalysis
       2. roles        identifyRoles(), then your corrections (PARTS tab)
       3. propose      Provider::propose (analysis JSON, settings JSON)                      → instructions
       4. validate     against the copy (same ids and values as your project)
       5. try          apply to the copy, render, measure
       6. refine       Provider::refine (before, after, plan) → a better plan, back to 5 (1..5 rounds, default 3)
     Full Sugar: steps 3-6 for Clean, Balance, Mix and Master in turn, each stage starting from the previous
     stage's result; then one merged plan is tried once more from the original ("Evaluate").
  └─ the window: the proposal (each change with its reason), BEFORE / AFTER numbers, notes
APPLY SELECTED   validate() against your project as it is now; refused if it changed (fingerprint);
                 then Applier::apply(): one undo step
A / B            switches only what Sugar changed; MATCH LOUDNESS plays B at A's measured loudness
UNDO             one step, while Sugar's change is still the latest edit
```

Rules that always hold:

- **Your project is never modified, locked or silenced while Sugar works.** You can keep playing, editing and recording. (Measured: the
  project lock was never held during a sandbox render; the sandbox renders bit-identically to the project.)
- **Recordings are never touched.** Sugar changes mixer settings and adds built-in effects; audio files and clips are never written.
- **Recording blocks changes.** While RENASOUND records, APPLY, A/B and UNDO are disabled, and `validate()` / `apply()` refuse.
- **Mutes, routing, submixes, automation and creative decisions are respected:**
  - muted tracks are left alone;
  - automated faders, pans and parameters are left alone (a part whose fader is automated gets its level back from its effect instead);
  - submix routing isn't changed;
  - existing effects are never removed, reordered or bypassed. Sugar uses the free bands of a Dynamic EQ that's already there, and
    doesn't add a second compressor, de-esser, reverb, delay, widener or limiter where one is already working.
- **Stale proposals can't be applied.** Every analysis and plan carries the project's fingerprint (tracks, clips, routing, faders,
  effects and their settings, automation; not selection, loop or record arming). If the project changed since Sugar listened,
  or the plan belongs to another project, the window shows it and APPLY is refused.
- **Cancel** stops a run at any point. Your project hasn't been touched, and the sandbox is thrown away.
- While the window is closed, nothing of Sugar runs, and the loudness-matching gain is 0 dB.

---

## 3. Modes

### Balance
Levels and pans against where each kind of part usually sits relative to the lead (see 0.1's rules, now with
genre offsets). Details in section 7.

### Clean: corrective only
Clean doesn't make taste decisions. It only fixes problems it measures. All of it uses RENASOUND's own effects,
in front of the track's own chain.

| Problem | Measured as | Done with |
|---|---|---|
| Rumble under a part | 1 % of the energy below 80 % of the part's usual low cut (vocal 80 Hz, a deep voice 60 Hz, backing 110 Hz, hats 250 Hz; percussion, keys and horns from their own lowest strong frequency) | Dynamic EQ low cut |
| Subsonic energy, DC offset | energy below 18 Hz; mean > −50 dBFS | low cut at 21–25 Hz. **Kick, bass and drums never get more than this.** |
| Mud (low voices only) | 250–500 Hz over 500 Hz–2 kHz by more than 2–3 dB, in a voice whose fundamental sits under 250 Hz (in high voices, guitars, ukuleles or congas this range *is* the fundamental, so it's left alone) | dynamic cut, at most 3 dB, only when loud |
| Harshness | 2–4 kHz over 500 Hz–1 kHz (vocals, keys, lead instruments) | dynamic cut at 3.2 kHz |
| Resonances | a sixth-octave standing ≥ 5 dB out of its neighbourhood in ≥ 40 % of the song, 1.5–8 kHz (and 200–600 Hz on vocals), at most 12 dB | narrow dynamic cuts. If a cut takes more than 3 dB off the whole part, the evaluation removes it: that peak was the part, not a resonance. |
| Sibilance (vocals) | 95th percentile of (5–10 kHz − 0.3–4 kHz) per frame, peak frequency | De-esser at the measured frequency; the evaluation checks it removed 3–10 dB |
| Background noise (vocals) | steady (±1.5 dB for 0.5 s), flat-spectrum sound well under the music in quiet stretches | Voice Cleaner. Quiet notes are peaky, tails fall and breaths are short, so none of them count. Instruments are reported, not gated. |
| Uneven vocal level | loudness range > 7 LU over windows where the part plays throughout | gentle compressor (2–3:1), fader makes up the level |

Every processed part keeps its loudness (the evaluation sets the fader back, or the effect's own output when the fader is automated).
Clean doesn't make true peaks worse than they were. Running Clean twice doesn't stack processors: tested, the second run found nothing.

### Mix: tone, dynamics and space
- **EQ**
  - **Kick and bass separation:** when the bass is within 6 dB of the kick on more than 35 % of kick hits, the bass gets a cut at the
    kick's measured fundamental, and the kick a cut at the bass's. The evaluation deepens it (to −4.5 dB at most), and says so when a
    sidechain would be the better tool.
  - **Masking:** when two parts are both a real share of the mix in a band and within 6 dB of each other for 12 % of the song or more,
    the less important part gets a complementary cut (kick, bass and lead vocal are never the ones cut in their own range).
  - **Vocal clarity:** a buried lead vocal (its 1–8 kHz under everything else there) gets presence, and the evaluation brings it up
    to 3 dB if it's still buried.
  - **Tone:** Warmth shapes chords / keys and lead instruments with shelves. With Warmth turned down, the vocal gets air when it lacks it.
- **Dynamics**
  - **Vocals:** compression from their loud phrases. Attack comes from consonants (8 or 15 ms), release from syllables per second.
  - **Bass:** compression when notes jump. Release is an eighth note at the song's tempo.
  - **Kick and snare:** transient shaping toward the genre's punch target.
  - **Submixes** of drums or vocals get bus compression.
- **Space**
  - **Pans:** the centre parts are held; groups all in the middle are spread.
  - **Width:** only on parts that are already stereo and safe in mono (bass stays mono under 150 Hz, the mono guard is on).
  - **Reverb:** on the parts that gain most, at most 4–12 by Space. Pre-delay is a 64th note on vocals, and low cut 200–250 Hz.
  - **Delay:** a dotted-eighth vocal echo where the genre uses one.
  - Parts that cancel in mono are reported.

The knobs:
- **Warmth:** tonal balance, low-end weight.
- **Intensity:** strength of compression, transients and corrections.
- **Space:** pan spread, width, reverb, delay.

### Master
- **Measures:** integrated and short-term loudness, sample and true peak, loudness range, crest (peak to average), band balance,
  correlation, mono loss, and the master effects already there.
- **Tone:** shelves and bells only where the mix is more than 2.5 dB away from the genre's tonal target. At most ±2.5 dB.
  The base target is the average of two commercial reggaeton masters as Sugar measures them; other genres tilt it by their
  low-end and air settings.
- **Glue:** gentle bus compression (1.3–3:1, 30 ms attack, sidechain high-pass at 90 Hz). Not added if a compressor is already there.
- **Limiter:** RENASOUND's Limiter in **true-peak** mode, with the ceiling from the window (−1 dBTP by default). An existing
  built-in Limiter is used instead of adding one. A limiter plugin is left alone (and Sugar says the target is up to you).
- **Targets** (integrated LUFS):
  - Dynamic −16, Streaming −14, Balanced −12, Modern −10, Loud −8;
  - Custom, any value from −24 to −6;
  - "from the genre".
- **Evaluation:**
  - The limiter gain is corrected until the measured loudness is within 0.3 LU of the target.
  - The ceiling is checked against the measured true peak.
  - **The dynamics guard:** if limiting takes more than 3 + 4 × Intensity dB of the mix's peak-to-average (+1 dB on Loud), the
    gain comes back and Sugar says how far short of the target it stopped, and why. Loudness-range collapse is reported too.
- The master fader goes to unity (it comes after the master effects, so the ceiling holds). It goes lower only if the song is already louder than the target.

### Full Sugar
Clean → Balance → Mix → Master. Each stage is evaluated in the sandbox, starting from the previous stage's result.
The stages are merged into **one plan** for your project:
- a change to an effect an earlier stage added is folded into that effect's settings;
- later level and pan decisions replace earlier ones.

The merged plan is tried once more from the original and measured ("Evaluate"). It's applied as **one undo step**.
Each mode is also available on its own.

---

## 4. Genres

**Automatic, Latin / Cumbia, Reggaeton, Pop, Electronic, Hip-hop, Rock, Jazz, Folk / Acoustic, Cinematic, Custom.**

A genre moves:
- where parts sit against the lead (Balance offsets);
- how much compression and punch;
- the transient target for kick and snare;
- stereo width, reverb, vocal delay;
- the master's tonal tilt (low end, air) and its default loudness target.

It's a starting point: the creative direction and the knobs win.

**Automatic** is a scored guess, and the reasons are shown in the notes:
- words in the track, instrument and project names;
- what plays (no drums, several percussion parts, instrumental with drums);
- how heavy the low end is;
- the tempo.

When nothing stands out, it picks Pop, the neutral profile.

---

## 5. The analysis: `sugar.analysis/2`

Everything in `/1`, plus the fields below. All levels are real measurements of the rendered audio.

| Where | Field | Meaning |
|---|---|---|
| root | `fingerprint` | the project as it was listened to |
| root | `beatsPerBar` | |
| root | `sections` | `{ bars, list: [ { fromSec, toSec, loudnessLufs, bandsDb } ] }`: the master phrase by phrase (4 bars) |
| root | `masking` | `[ { a, b, band, fraction, aOverBDb } ]`: pairs covering each other (top 16) |
| root | `kickBass` | `{ kick, bass, kickHz, bassHz, overlap, bassOverKickDb }` |
| root | `vocalClarity` | `{ track, presenceToRestDb, buriedFraction, vocalToMixDb }` |
| root | `warnings` | missing audio files, effects not available on this computer, DC offset |
| master | `effectDetails` | every master effect: `uid`, `type`, `name`, `bypassed`, and `params` (built-ins: every parameter, in its own units) |
| tracks[] | `effectDetails` | same, per track |
| tracks[] | `identification.setByUser` | |
| tracks[] | `warnings` | |
| `preFader` and master `output` | `shortTermMaxLufs`, `loudnessRangeLu` | |
| | `levelsDb {p10,p50,p90,p99}` | 10 ms RMS of the active parts |
| | `dcOffsetDb` | |
| | `noise {floorDb, snrDb, confidence}` | |
| | `sibilance {p95Db, medianDb, peakHz, bandP50Db, bandP90Db}` | |
| | `spectrum {lowEdgeHz, highEdgeHz, lowPeakHz, bandP50Db, bandP90Db}` | |
| | `resonances [ {hz, excessDb, persistence} ]` | |
| | `mono {totalLossDb, bandLossDb}` | |
| | `sectionsLufs` | |

Band ids are named in `bands` with their edges (20, 60, 120, 250, 500, 1k, 2k, 4k, 8k, 12k, 20k Hz).
Frames are 4096-point FFTs every 2048 samples.

**Role corrections:**
1. Tracks you correct in the PARTS tab carry your role with `setByUser: true`.
2. Masking, kick/bass and vocal clarity are worked out again from the stored frames, without listening again.
3. "Let Sugar decide" restores Sugar's own guess.

---

## 6. The instructions: `sugar.instructions/1` (unchanged, two optional fields)

```jsonc
{
  "schema": "sugar.instructions/1",
  "provider": "Sugar local engine 0.2",
  "mode": "mix",                                    // balance | clean | mix | master | full
  "basedOn": "1a2b…-48213",                         // optional: the project fingerprint it was made for
  "notes": [ "Master stops about 1.2 LU short of -10 LUFS: ..." ],   // optional, shown to the person
  "summary": "...",
  "identification": [ ... ],
  "tracks":     [ { "trackId": 2, "volume": 0.4, "pan": -0.3, "why": "..." } ],
  "effects":    [ { "trackId": 113, "type": "builtin:dyneq", "position": 0, "params": { "hpf": 80, "freq1": 3200, ... }, "why": "..." } ],
  "parameters": [ { "trackId": "master", "fxUid": 48, "param": "gain", "value": 4.5, "why": "..." } ],
  "master":     { "volume": 1.0, "why": "..." },
  "state":      { "intentDb": { "33": 0 }, "intentSet": true, "targetCapped": false }   // optional: an engine's own bookkeeping between rounds
}
```

**Validation** refuses, with a reason you can read:
- **the whole plan**, when `basedOn` doesn't match the project;
- anything while recording;
- unknown tracks, effects or parameters;
- values out of range (rejected, not clamped), and non-numbers;
- unknown schemas;
- more than 512 instructions;
- effects that aren't RENASOUND built-ins, and parameter changes on plugins;
- muted tracks, and automated targets;
- a second change for the same track or parameter;
- more than 5 new effects on one track (6 on the master).

Nothing in a plan is ever executed: it is data, checked, shown, and applied only through these operations.

### `sugar.evaluation/1`
`{ schema, basedOn, project, settings, before, after, stages[], tracks[], notes, rejected }`:
- `before` and `after` hold loudness, short-term max, true peak, peak, loudness range, crest, correlation, mono loss, bands,
  vocal clarity, kick/bass overlap and the number of masking pairs;
- `stages` lists the rounds of each mode with the master after it;
- `tracks` has each part's loudness before and after.

### Import and export (the window's IMPORT / EXPORT, you pick the file)
- **Export:** the session analysis, the proposal (only the ticked changes) or the evaluation.
- **Import instructions:** validated against your project (refused if made for another version), shown as a proposal.
  MEASURE tries them in the sandbox.
- **Import an analysis:** Sugar's engine proposes from it, if it's of this project.
- **Import an evaluation:** shown in BEFORE / AFTER.

---

## 7. Writing a decision engine

Implement `rs::sugar::Provider`:
- `propose (analysisJson, settingsJson, error)` returns instructions.
- `refine (beforeJson, afterJson, planJson, settingsJson, iteration, notes, error)` is optional. It returns a better plan, or an empty string when it's done.

`settingsJson` is `Settings::toVar()`:

```json
{ "mode": "mix", "warmth": 0.5, "intensity": 0.5, "space": 0.5, "direction": "...", "allowAutomatedChanges": false,
  "genre": "automatic", "masterTarget": "genre", "customLufs": -14, "ceilingDbtp": -1, "iterations": 3, "inFull": false }
```

Both are called on Sugar's thread, never with the project. Whatever comes back is validated, tried in the sandbox
and shown before anything is applied. An external engine can also be used without code: export the analysis,
let it write instructions, import them.

---

## 8. Measurement accuracy

Sugar's loudness and true-peak code, checked against two independent meters on the same files
(`ffmpeg ebur128 peak=true` and `pyloudnorm`):

| File | Sugar | ffmpeg | pyloudnorm |
|---|---|---|---|
| Stem mix before | −16.28 LUFS, LRA 12.0 | −16.3, LRA 12.0 | −16.31 |
| Stem mix after Master (Balanced) | −11.76 LUFS, −1.15 dBTP, LRA 11.4 | −11.8, −1.1 dBTP, LRA 11.5 | −11.80 |
| Reference 1 (commercial master) | −14.31 LUFS, −3.18 dBTP, LRA 6.9 | −14.3, −3.2 dBTP, LRA 6.9 | −14.35 |
| Reference 2 (commercial master) | −6.40 LUFS, +3.76 dBTP, LRA 2.8 | −6.4, +3.7 dBTP, LRA 2.8 | −6.45 |

Agreement is within 0.05 LU and 0.1 dB TP. LRA is an EBU-style approximation (3 s windows every 100 ms, the same gates) and agreed within 0.1 LU here.

**The sandbox against the real project:**
- **Audio tracks:** the sandbox's render is bit-identical.
- **Instruments, and effects with free-running modulation (synths, chorus, delays):** RENASOUND's own mixdowns already differ
  slightly from one render to the next. The sandbox differs from the project by the same amount (in the test, the overall level
  matched within 0.004 dB).
- **Applied plans:** in every `--sugar2` run, the real project measured exactly what the sandbox measured.

---

## 8b. Sugar 0.3, stage 1: intent, musical hierarchy and adaptive balance

### The direction, read into rules

The creative direction is read into a list of rules (`MixIntent`, `Source/Sugar/SugarIntent.cpp`). Each rule names a part,
or a kind of part, or a track by its own name, and says **what about it** the person cares about:

| Said | Rule | What it allows and stops |
|---|---|---|
| "leave the bass alone", "don't touch", "no toques", a bare "keep the ukulele" | Exclude | nothing at all changes on that part |
| "keep the vocal level", "don't turn the vocal down" | ProtectLevel | the fader stays; compensation after processing goes to the effect's own output instead |
| "keep the guitar's natural sound / character / tone" | PreserveCharacter | no tone EQ, compression, transient shaping, saturation or widening; level, pan and corrective EQ still allowed |
| "keep the reverb on the vocals", "keep its effects" | ProtectEffects | no new space effects, no changes to the ones it has |
| "don't EQ / cut / compress", "dry vocals" | NoEq / NoCuts / NoDynamics / NoSpace | only that kind of processing |
| "vocals up a bit", "bass down 2 dB" | Level | +1.5 dB for "a bit", ±2.5 dB by default, ±4 for "a lot", or the dB said |
| "more present / clearer / forward / melodic" | Presence | level first, then a presence boost |
| "keep the kick punchy" | Punch (keep) | the kick's punch is looked after: it is **not** excluded, it can still be levelled and corrected, it gets no EQ cut at the bass's fundamental, and Punch is added only if it measures short of the genre |
| "more weight / warm / fat" | Weight | a shelf, never a cut elsewhere; the bass gets no cut at the kick |
| "tight / controlled" | Tight | compression welcome where parts jump |
| "kick and bass are fighting", "separate them", "distinguishable" | Resolve | those two are checked first, with a lower masking threshold |
| "the piano is the star", "pads in the background", "the percussion drives the groove" | SetPriority | foreground / atmosphere / rhythmic foundation |

Clauses are split on punctuation, "but" and "then", and on "and" / "y" only when both halves say something of
their own ("keep the kick punchy and the bass warm" is two rules, and the second one keeps the verb "keep";
"leave the guitar and the piano alone" is one rule for both). "Them" after a clause that named two parts means
those two. Spanish and English words are both read. Words that were not used are listed.

**What this is and isn't:** a keyword and phrase reader with clause splitting and negation. It doesn't understand
sentences. That's why the window shows, under the direction box, exactly what it understood (and which words it
didn't use) before anything runs, and the proposal's first note repeats it.

### What each part is in the song

Each part gets a **priority**, separate from what it is: foreground, supporting, rhythmic foundation or atmosphere
(`assignPriorities`, in the analysis):

- the lead vocal is foreground;
- kick, snare, drums and bass are the rhythmic foundation;
- hats and percussion are foundation when they hit often with clear attacks (≥ 2 a second, ≥ 6 dB), otherwise supporting;
- a lead instrument is foreground when there's no lead vocal;
- chords / keys are atmosphere when sustained and soft-edged, the foreground when they're the loudest melodic part and nothing else leads, otherwise supporting;
- effects parts are atmosphere.

The reasons are in the PARTS tab, where a click on a part sets it (a submenu next to the role). A priority said in
the direction shows there too, marked "(direction)". Order of say: the analysis, then the PARTS tab, then the direction.

### Adaptive balance: windows, level first

- **Windows, not targets.** Balance gives each part a window (±1.5 LU, ±1.0 for the foreground, a little wider at low
  Intensity) around where that kind of part usually sits against the anchor, moved by its priority (foreground
  up where the main thing is, atmosphere at least 9 LU behind, foundation percussion 3 LU up) and by the person's
  level wishes. A part inside its window doesn't move; a part outside moves toward the nearest edge, not the centre.
- **Kick and bass keep their distance.** When the kick hits its limit, the bass follows so the two keep the genre's
  usual distance instead of the bass being left under the kick.
- **Level before EQ (Mix).** A part that is lost because it is too quiet for what it is comes up on its fader
  before anything is cut from the parts around it:
  - a vocal under its window comes up (at most 3 dB), and presence EQ is added only for what's still missing;
  - in masking, the part that matters more comes up first when it's under its window; otherwise the one that matters less gets the cut;
  - a bass more than 2 LU further under the kick than the genre has it comes up (at most 4 dB) and then gets no cut at the kick.
- **Kick and bass without thinning the bass.** The bass gets a dip at the kick's fundamental only when it is as loud as the kick on the kick's hits (median ≥ -1 dB), and the dip is dynamic (only while the bass is loud there), so its weight stays. When the kick already leads, Sugar says so and cuts nothing.
- **After processing.** The evaluation re-measures every part and compensates (fader, or the effect's output for protected or automated faders), and a bass that measures under its window after processing gets level, not a deeper cut. These are K-weighted loudness measurements (LUFS), not hearing.

### Benchmark: Cumbia Sucia (measured)

The Cumbia Sucia session (24 tracks) with the bass pulled 7 dB down, Full Sugar, genre Latin / Cumbia, direction
"a clean, controlled, powerful modern Latin mix; keep the kick punchy and the bass melodic, clearly distinguishable kick and bass":

| | bass − kick (LU) | bass at the kick's hits (median) | EQ cuts on the bass | EQ cuts on the kick |
|---|---|---|---|---|
| before | -7.3 | -6.7 dB | | |
| Full Sugar, with the direction | -1.4 | -1.7 dB | none (only the 25 Hz subsonic filter from Clean) | none |
| Full Sugar, no direction | -0.9 | -1.4 dB | none (only the 25 Hz subsonic filter) | -1.5 dB at the bass's 95 Hz |

The bass got +5.2 dB of fader (Balance kept it with the kick instead of pulling it down with everything else); the
kick kept its punch. On the same session balanced first and the bass 11 dB down, Mix alone raised the bass +4 dB
(bass − kick from -6.0 to -2.0 LU) and cut nothing from it.

Sugar can't hear whether the kick and bass *sound* distinguishable. What it measures is the loudness distance
between them and the bass's level at the kick's hits. The benchmark shows it now solves this case with level
rather than cuts. It doesn't show that the result sounds right: that still needs a listen.

## 9. Tests (RenderTest)

| Mode | What it checks |
|---|---|
| `--sandbox <project>` | The sandbox renders bit-identically to the project, never takes the project's lock, resets exactly, and leaves the project untouched. |
| `--sugaran <project> [out.json]` | Prints the 0.2 analysis. |
| `--sugar2 <project> <balance\|clean\|mix\|master\|full> [genre] [target] [outdir] [direction]` | The whole pipeline: evaluation in the sandbox; the project untouched meanwhile; validation against the real project; applying; a render of the real project matching the sandbox's measurement; A equal to before; undo restoring the project's fingerprint exactly. Writes `analysis.json`, `instructions.json`, `evaluation.json`, `before.wav` and `after.wav`. |
| `--sugar3intent` | 0.3: 21 directions read into rules (exclusion vs protecting a level vs keeping a quality, "and" lists, Spanish, track names, unknown words), the priority offsets and the level window. |
| `--sugar3propose <analysis.json> <mode> [direction]` | 0.3: the local engine's first proposal for a saved analysis, printed (no audio). |
| `--sugarsafety <project>` | Cancellation (and the same sandbox working afterwards); a missing plugin and a deleted audio file reported; muted tracks left alone; 12 hostile or broken instruction sets refused; 2000 instructions capped; a fader move making a proposal stale (and fitting again when put back); a different project refusing it; Clean run twice adding nothing; undo restoring the project. |

---

## 10. Known limits (0.2)

- Masking is measured; the answers are level, a static complementary cut, or (kick and bass) a dynamic dip. Sidechain comes with Unmask (0.3, stage 2).
- The direction reader (0.3) is keywords and phrases with clauses and negation, not sentence understanding. What it understood is always shown.
- Master mode still judges tone against the genre's tonal target by itself (it cut 2.5 dB of lows on the benchmark): mastering intelligence is 0.3 stage 7.
- Sections are fixed 4-bar phrases from the tempo. There are no verse/chorus labels and no per-section automation.
- Resonance, mud and harshness detection are measured heuristics. Sustained notes can look like resonances: the evaluation removes
  cuts that turn out to be the part itself, but a careful listen is still worth it.
- Noise reduction is only proposed on vocals. Instruments with noise are reported.
- Plugin effects are inspected by name only (their settings aren't read or changed).
- Masking and vocal clarity use the faders' static values: automated faders are flagged, not followed.
- The genre guess is a simple scored guess. Pick the genre when it matters.
- Sugar's ears are measurements. Its proposals are a starting point for your own listening, not a replacement for it.
