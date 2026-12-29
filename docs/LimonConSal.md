# limón con sal. — the intelligent session musician

limón con sal. plays along with your song. It **listens** to the whole project (harmony, groove, who plays
what, the song's structure, the lead vocal), **writes a part that fits** (or re-plays one of yours), lets you
**hear it inside the song before anything changes**, and **adds it only when you say so**: as ordinary MIDI on new
tracks, in one undo step. Your own tracks are never edited.

It opens from the lemon-yellow **limón** button in the top bar, next to **Sugar**.

Modes, in the order they were built and tested: **Compose**, **Interpret**, **Humanise**, **Variations**, **Arrange**.
Everything works on your computer, with no account, no key and no network. An external reasoning model (Claude
through the Anthropic API, or any OpenAI-compatible server, including local models in Ollama or LM Studio) can be
switched on in **Advanced → Musician**; it gets the same session analysis, and its answers go through the same
validation, listening back, refinement, preview and undo. Another assistant can also take part through the JSON
files described below.

---

## 1. Where things live

All of it is in `Source/LimonConSal/`.

| File | What it does |
|---|---|
| `LcsTheory.h` | Pitch classes, chords (parsing, naming), keys and scales, key estimation (Krumhansl–Kessler), a small seeded random generator |
| `LcsSession.h/.cpp` | **The shared musical intelligence**: listening (`analyseSession`), understanding (`understand`), the session JSON (`limon.session/1`) |
| `LcsPerformance.h/.cpp` | Requests (`limon.request/1`), performances (`limon.performance/1`), **validation**, adding to the project, A/B, undo |
| `LcsEngine.h` | The musician's internal toolkit (shared by every mode) |
| `LcsDirection.cpp` | Reading creative direction, emotions and emotional arcs; lyrics into lines, syllables and stress (English and Spanish) |
| `LcsCompose.cpp` | Styles; choosing a part, an instrument, a register and a preset; bass, chords, pads, arpeggios, melodies, counter-lines, sung lines, drums |
| `LcsIntent.h` | **Structured composition intent**: positive and negative instructions, techniques, qualities, styles, parts, instruments, emotions (read in `LcsDirection.cpp`) |
| `LcsMusic.h` | The phrase-level composer's interface (internal) |
| `LcsPhrase.cpp` | Intensity curves, chord scales, **motifs and their development** (musical memory), phrase planning, melodic lines with chromatic approaches and anticipations, evolving arpeggios |
| `LcsPiano.cpp` | The **two-handed piano composer** (neoclassical textures, inner voices, runs) |
| `LcsEvaluate.cpp` | **Listening back**: the eight checks, and the fixes made in place |
| `LcsTransform.cpp` | Humanising and varying an existing part |
| `LcsPerform.cpp` | The five modes, choosing the best of several takes, and the local provider |
| `LcsProvider.h`, `LcsRemote.cpp` | The provider interface and registry (local, Anthropic, OpenAI-compatible), settings, the external models |
| `LcsCredentials.h/.cpp` | API keys in the macOS Keychain or Windows Credential Manager |
| `LcsTheme.h`, `LcsLook.h/.cpp` | Dark Citrus: every colour and type size, the LookAndFeel, the knobs |
| `LcsWindow.h/.cpp` | The window: the job thread, the preview, every control |

Changes outside that folder:

- `AudioEngine.h/.cpp`
  - `renderRange (buffer, startBeat, endBeat, ...)`: an offline render of part of the song (the previews). `renderMix` now shares its code, unchanged in what it does.
  - `preview (data, startSample)` and `getPreviewPosition()`: start the existing preview player from a point (so A/B keeps its place) and read where it is (the cursor in the display).
- `Sugar/SugarAnalysis.h/.cpp`: `analyse()` takes an extra listener, so limón con sal hears the same single render Sugar analyses (no second pass). A fix too: the instrument-name word lists with accents ("güiro", "batería") were read as Latin-1 and never matched; they're now read as UTF-8.
- `MainComponent.h/.cpp`: the **limón** button and its window.
- `CMakeLists.txt`: the new sources; Instrument Sans (four static instances, SIL Open Font License, licence in `Resources/Fonts/InstrumentSans-OFL.txt`) embedded as binary data.
- `Tests/LcsTest.cpp` (new) and `Tests/RenderTest.cpp`: `--lcssynth`, `--lcssynthaudio`, `--lcsan`, `--lcs`, `--lcsvalidate`, `--lcsintent`, `--lcsremote`.
- `CMakeLists.txt` also links the Security framework (macOS) and Advapi32 (Windows) for the key storage.

The audio engine was not changed to make anything look better: the two additions above are what the preview needs.

---

## 2. How it thinks

One engine serves all five modes. Every mode starts from the same understanding of the song, and every mode's
result goes through the same checks, preview, A/B and undo.

```
 the real project ──copy──▶ sandbox (Sugar's) ──one offline render──▶ listening
                                                                          │
                        ┌─────────────────────────────────────────────────┘
                        ▼
   understanding: key · chords · groove · sections · parts · what's missing · the vocal
                        │   (limon.session/1)
   your request ────────┤   (limon.request/1: mode, part, instrument, region, knobs, direction, lyrics, emotion)
                        ▼
                    provider  (local musician, or another assistant through JSON)
                        │   (limon.performance/1)
                        ▼
   validation against the song ──▶ preview render A (without) and B (with) ──▶ you listen, edit, choose
                        │
                        ▼ only on ADD TO SONG
   new MIDI tracks, one undo step (originals untouched; Humanise / Variations can mute the original)
```

### Listening and understanding (`LcsSession.cpp`)

- **MIDI is read exactly**: every note of every MIDI part, the drum notes, typed chord symbols (the score's chord
  symbols always win over what's heard).
- **Audio is heard** in the same render Sugar analyses:
  - harmony from a whitened, harmonic-salience chroma (16384-point FFT), with a separate bass chroma;
  - rhythm from low / high band onsets (kick, snare, hats) measured against the song's own level.
- **Harmony**: the key (Krumhansl–Kessler profiles, relative major/minor settled by which tonic chord is
  stronger); chords by a Viterbi pass over half-bar windows (seven chord qualities, a bonus for the bass, a
  preference for chords in the key, a cost for changing). Slash chords only when the bass clearly says so.
- **Groove**: where kick, snare and hats land in the bar, how strongly, and the swing (8ths and 16ths), from drum
  MIDI when there is some, else from the audio.
- **Structure**: 4-bar phrases compared by harmony and instrumentation and grouped into sections (A, B, C…; the
  same letter is the same music), with a guess at each one's name (intro, verse, chorus, bridge, outro) and energy.
- **Parts**: Sugar's identification of every track (vocal, drums, bass, harmony, lead…); a drum instrument is
  always the drums, whatever the track is called. From that, **what the song is missing** (bass, harmony,
  melody, drums) and **when the lead vocal sings** (so other lines can answer it rather than talk over it).

### Playing (`LcsCompose.cpp`, `LcsTransform.cpp`, `LcsPerform.cpp`)

- **Style** comes from the genre guess (latin, reggaeton, pop, electronic, hip-hop, rock, jazz, folk, cinematic):
  rhythm patterns for bass and comping, how busy melodies are, syncopation, swing, which instruments suit which role.
- **Instruments**: every built-in instrument, plus RENASOUND's recorded **Piano** and **Marimba** (jazz, folk and cinematic
  songs reach for the piano, Latin arpeggios for the marimba; "piano" or "marimba" in the direction picks them).
- **Bass** locks to the kick, plays the chord's bass note at changes, uses fifths, thirds and approach notes;
  walks in jazz.
- **Chords** are voice-led (each chord moves as little as possible from the last; no semitone clashes inside a
  voicing); extensions grow with Complexity; a chord the listening wasn't sure of is played as its plain triad.
- **Melodies and counter-lines** come from the phrase-level composer (next section). Counter-lines sit where the vocal rests.
- **Arpeggios** are generated bar by bar from the chord (its colours when elaborate), over one to two and a half
  octaves depending on the intensity, in a shape chosen afresh (up, down, up-down, wave, skips, a random walk) at a
  rate set by Density and Complexity; the top of each sweep sings a slow line of its own. When repetition is to be
  avoided (or improvising), no bar takes the shape of either of the two before it.
- **Drums** follow the style; when the song already has drums, a percussion layer is added instead.
- **Humanising** moves notes the way a player would: the song's swing, a little drift and jitter, a laid-back
  backbeat, strummed chords, velocity shaped by the bar and the phrase. A part that's already human gets half.

### The knobs

| Knob | What it changes |
|---|---|
| **Expression** | dynamics, accents, the contour's range (low: even and calm; high: shaped and dramatic) |
| **Complexity** | how elaborate: chord colours, chromatic approach notes, anticipations, how ideas are developed, inner voices, runs, sextuplets, how far a variation goes |
| **Density** | how many notes: from a few with space around them to many (independent of Complexity) |
| **Human Feel** | timing and velocity variation, strums; zero is quantised |

**Improvise** (under the region): through-composed. Phrases are never reused, no bar shape comes back note for
note, and every idea that returns is developed.

Drag up or right to raise, scroll, use the arrow keys (Shift: fine steps; Page Up/Down: big steps; Home/End),
double-click or Delete to go back to 50%.

---

## 2b. Composition intelligence

### Creative direction as structured intent (`LcsIntent.h`, `LcsDirection.cpp`)

The direction is read into a list of intent items, each with a **kind** (technique, quality, style, part,
instrument, emotion), an **id**, whether it is **asked for or refused**, how strongly ("less" is half of "avoid"),
and what it applies to (a hand, or another technique). The reading is **keyword and phrase based** (English and
Spanish); it does not understand sentences. What it does:

- **Negation has a scope.** "avoid", "no", "not", "without", "never", "instead of", "sin", "evita", "nada de",
  "menos" refuse what follows, to the end of the clause (a full stop, "but", "pero", "then", or a comma followed by
  a new instruction such as "use", "add", "toca").
- **Compounds are kept together.** A modifier like "repeating", "same", "predictable", "mechanical", "repetitivo"
  in front of (or, in Spanish, after) a technique becomes *repetition, in that technique*: "avoid repeating
  arpeggios" is **avoid repetition (in the arpeggios)**. The arpeggio itself is neither asked for nor refused, so the
  arpeggio generator is not switched on by the word.
- **Hands**: "in the left hand", "mano derecha" attach to what they describe.
- **Not recognised**: content words it doesn't know are listed, so nobody thinks they were understood.

The window shows the reading **as you type**, under the direction ("Understood: Will play: ... · Will avoid: ... ·
Part · Instrument · Style · Feeling · Not recognised"). `--lcsintent "<text>"` prints it item by item.

### Phrases, motifs and development (`LcsPhrase.cpp`)

- **An intensity curve** drives everything: the section's energy, the feeling (and an emotional journey such as
  "tender, then hopeful, builds to a climax, ends calm"), and, for a piece that is the musician's own (piano,
  neoclassical, improvising), a long arch that grows to a climax about two thirds in and then releases. A plan from
  an external model can draw the curve instead.
- **Phrases of different lengths** (one to five bars; square phrases when Complexity is low), each ending with a
  breath. The breath is longer when calm, when "space"/"silence" is asked for, and shorter when it is refused.
- **Motifs and memory.** A phrase is built from ideas: a new one, or one from memory developed by sequence,
  inversion, retrograde, fragmentation, a new rhythm, ornament, extension, augmentation, diminution or
  displacement (simpler developments at low Complexity). A section that comes back recalls its theme, developed,
  never verbatim. Developed ideas keep the density of the moment (long notes divide, extra weak notes go) and are
  put back on the grid (sixteenths, triplets, sextuplets).
- **Notes**: chord tones (and written colours such as add9 or maj9) on strong beats, the chord's own scale between,
  chromatic approach notes into strong chord tones (with "chromatic", tension, or high Complexity), and
  anticipations of the next chord. Cadences rest on the chord. No more than two of the same note in a row.
- **Dynamics**: each phrase swells and relaxes (more with Expression); higher notes a little louder; the
  intensity of the moment sets the level.

### The two-handed piano (`LcsPiano.cpp`)

Part **Piano (two hands)**, chosen automatically when the direction asks for the piano with a neoclassical style,
improvisation, runs, broken chords or hands.

- **Left hand**, bar by bar, from the intensity: a held bass with open fifths and tenths (calm); flowing broken
  chords in eighths (bass, fifth, tenth...); sixteenth sweeps over an octave and a half; wide sweeps with an octave
  bass at the climax; block chords when asked (or when broken chords and arpeggios are refused). Each bar takes a new
  path (rise, rise-and-fall, wave, skips, turns), never the shape of the two before it when repetition is avoided.
  Notes are held the way the sustain pedal would hold them. The left hand stays at or below middle C.
- **Right hand**: the melody from the phrase composer, with an inner voice under its long notes (thirds and sixths,
  or an independent line in contrary motion when counterpoint is asked for or Complexity is high, never doubling the
  melody's octave), rolled chords at the openings of intense phrases, octaves at the climax, and cascading runs into
  the next phrase: each one different (length, speed, sixteenths or sextuplets, scale or chord tones, direction),
  landing on the next chord, with a crescendo into the landing.
- **Playable**: at most five notes, and an octave (right) or a tenth (left), at once; the checks thin out anything
  wider. A last chord is held at the end when nothing else ends the piece.
- The recorded piano is a full instrument: a two-handed part starts at a lower track volume so it sits under the song.

### Listening back and refinement (`LcsEvaluate.cpp`)

Every performance, from any provider, is checked part by part before it is offered:

| Check | What it measures |
|---|---|
| Rhythm | onsets on sixteenths or sextuplets (not checked for Humanise and Variations, which are meant to move) |
| Variety (repetition) | bars repeated note for note; strict when improvising or when repetition is refused |
| Harmony | strong-beat notes in the chord (colours count) or resolving by step to it; the rest in the key |
| Independence | contrary and oblique motion between top line and bass; parallel fifths and octaves |
| Playability | per hand: five notes, an octave (right) or a tenth (left) at once; one note at a time on wind instruments; the instrument's range |
| Development | how many different bars, how the register and the density move |
| Dynamics | velocity variation, note to note and bar to bar |
| Direction | what can be measured: runs, broken chords, arpeggios (asked for or refused), space, independent voices, block chords, chromatic notes, the instrument, repetition |

**Refinement**: the local musician plays **four takes** and keeps the best; then it fixes what can be fixed in place
(unplayable chords thinned, unresolved strong-beat clashes moved onto the chord, repeated bars changed when
improvising or when repetition is refused). An external model that falls short gets **one refinement round**: it is
sent its answer and the findings, and the new answer is kept only if it scores better. The scores and what remains
appear in the musician's notes ("Listened back to ...").

---

## 3. The modes

| Mode | Plays | Needs |
|---|---|---|
| **Compose** | a new part (Automatic: what the song is missing, or a counter-line when nothing is) | a song with something in it |
| **Interpret** | a sung-style line from **lyrics** (one note per syllable, stressed syllables on the beat, a breath at each line's end, repeated lines sung the same, questions rising), or a part that follows the **emotional progression** you describe ("tender, then joyful", "triste hasta el coro") | lyrics or a few words of direction |
| **Humanise** | a MIDI part of yours, as it would be played | a MIDI track |
| **Variations** | three takes of a MIDI part of yours (rhythm, voicing or melody, developed further) to choose from | a MIDI track |
| **Arrange** | the parts the song is missing, shaped section by section (quiet sections get less, choruses the most) | a song with something in it |

A mode button is only switched on once its mode has been built and tested end to end; all five are.

---

## 4. The window

Top to bottom, as the Dark Citrus design asks:

1. **Branding and status**: the wordmark, and what the analysis found (key, style, chords, sections, the vocal,
   what's missing). When the song changes, it says it'll listen again.
2. **Modes**: Compose, Interpret, Variations, Arrange, Humanise.
3. **The display**: a recessed piano roll with the proposed part over what the song already plays (faint), the
   chord symbols, the bar numbers, and a lemon cursor while the preview plays. Project, tempo and time signature
   on the left; the part, instrument and preset on the right. Click notes to select them (Shift adds, Ctrl/Cmd+A
   all), Delete removes them from the proposal, Space plays. Play, the variation picker (1 2 3) and New take sit
   below it, with the musician's notes on what it played and why.
4. **Expression, Complexity, Human Feel.**
5. **Part** (or **Source track** for Humanise and Variations), **Instrument** (Automatic, the same sound as the
   source, or any built-in instrument), **Timeline region** (whole song, the loop, bars from–to, or any analysed
   section), **Emotion**, and what's in the region (bars, sections, chords).
6. **Creative direction**, and the **Lyrics** editor (opens by itself in Interpret). **Advanced**: mute the
   original when the new part is added, a new take every time (or the same settings play the same part), and the
   JSON export / import.
7. **A/B**, **ADD FLAVOUR**, **Undo**. ADD FLAVOUR shows how far the job has got (click it to cancel); when a
   proposal is ready it becomes **ADD TO SONG**. Before adding, Undo is **Discard**. After adding, A/B mutes the
   new tracks (and brings back a muted original), and Undo takes them out.
8. **The LED** and what's happening: READY TO PLAY, ANALYSING SESSION, FINDING THE GROOVE, COMPOSING, PREVIEW
   READY, PERFORMANCE ADDED, CANCELLED, ERROR. Each one is a real state of the job or the proposal.

It opens at 760×820, can be resized from 620×420 (it scrolls) up to 1600×1600, and draws sharply on high-DPI
screens (the knobs' fixed parts are drawn once per size and pixel density and reused). Nothing repaints while
it's idle; while it's closed nothing of it runs. Every control has a name and help text for screen readers, and
Tab goes through them in order.

---

## 4b. External reasoning models (optional)

**Advanced → Musician** lists the providers. More can be added in code (`registerProviderKind`) without changing the
composition engine or the window.

| Provider | What it needs |
|---|---|
| **Local musician (offline)** | nothing: no account, no key, no network |
| **Claude (Anthropic API)** | your Anthropic API key and a model (suggested: claude-opus-5-5, claude-sonnet-5-5, claude-haiku-5-5; any name can be typed) |
| **OpenAI-compatible API** | a server address and a model: OpenAI (`https://api.openai.com/v1`, with a key), or a local model through Ollama (`http://localhost:11434/v1`) or LM Studio (`http://localhost:1234/v1`, usually no key) |

- **Off until switched on.** Choosing a provider does nothing by itself; **Use it** asks once, showing exactly what
  will be sent. Switched off (or without a model or a key), the local musician plays.
- **What is sent**: the session analysis (key, tempo, chords, sections, groove, the parts' names and roles), the
  request (mode, region, knobs, direction, lyrics; the notes of a MIDI part you ask it to humanise or vary) and how
  the direction was read. **Never audio, never files.**
- **Keys** are stored in the **macOS Keychain** or **Windows Credential Manager** (service "RENASOUND limon con sal"),
  never in a project, a settings file or the source. On other systems a key is kept in memory until RENASOUND quits.
  **Save key** / **Forget**. The provider, model and address are kept in RENASOUND's own settings (`limon.settings`).
- **Test connection** sends a four-bar request and says whether a usable answer came back.
- **Two kinds of answer.** A **composition plan** (`limon.plan/1`: part, instrument, knobs, improvise, structured
  intent items and an intensity curve, plus its reasoning), which the local composer plays, so the result stays in
  time, in the song's harmony and playable; or a **full performance** (`limon.performance/1`), checked by
  `validate()` like an imported file. Either way it is listened back to (and refined once if needed), previewed, and
  added only on ADD TO SONG, in one undo step.
- If the external musician can't answer (no connection, a wrong key, a refusal), the local musician plays and the
  notes say why.

---

## 5. Working with another assistant (JSON)

**Advanced → Export session…** saves one file (you choose where) with:

- `session`: `limon.session/1`, what the analysis found;
- `request`: `limon.request/1`, what the window is set to;
- `instruments`: the instrument ids a part may use, their ranges and what they're good for;
- `about`: a short explanation of what to send back.

An assistant answers with a `limon.performance/1` file; **Advanced → Import performance…** checks it, renders
the preview, and waits for ADD TO SONG like any other proposal. **Export performance…** saves the current
proposal (it can be edited and imported again).

### `limon.performance/1`

```json
{
  "schema": "limon.performance/1",
  "provider": "who made it",
  "mode": "compose",
  "basedOn": "<session.fingerprint, or leave it out>",
  "summary": "one line",
  "notes": ["anything the musician wants you to know"],
  "parts": [
    {
      "name": "Counter-line",
      "role": "counter",
      "instrument": "trombone",
      "preset": "",
      "startBeat": 32, "endBeat": 96,
      "why": "answers the vocal in the verses",
      "notes": [ { "p": 57, "s": 33.5, "l": 0.5, "v": 0.7, "lyric": "" } ]
    }
  ]
}
```

- Note times are **song beats** (beat 0 is the start of the song). `p` pitch 0–127, `s` start, `l` length (beats,
  up to 64), `v` velocity 0–1, `lyric` optional. The long names `pitch`, `start`, `length`, `velocity` are accepted too.
- `instrument`: an id from `instruments`, or `"copy"` with `sourceTrackId` to use that track's own instrument.
  `replacesSource: true` mutes that track when the part is added.
- `alternative`: 0, 1, 2… for variations to choose between (leave it out for parts that are always added).

### What's checked (`validate`)

- the schema, and that it's valid JSON;
- `basedOn`: a performance for another version of the song (or another project) is refused;
- at most 12 parts and 50,000 notes; text fields are cut to a sensible length;
- every note: pitch, start, length and velocity in range, inside its part's region; impossible notes are left out
  and counted;
- the instrument exists; an unknown preset falls back to the instrument's own sound (with a note);
- the track a part follows exists, and is an instrument track when its instrument is copied.

Nothing from a file can change anything but notes on new tracks: no effects, routing, mixer settings, files or
other tracks.

---

## 6. Limits of the local musician

The local musician is a rule-based player, not a language model. Honestly:

- **Words**: the direction is read by keywords and phrases (English and Spanish), now into structured intent with
  negation scopes and compounds (section 2b). It still does not understand sentences, irony, references to other
  songs or composers, or anything outside its word lists (those words are shown as "Not recognised"). An external
  model can reason about the direction more freely; its plan is still played by the same composer.
- **Composition**: phrases, motifs and their development, the piano's textures, runs and inner voices are rules
  and weighted choices, not a learned style. The results vary from take to take; it can still sound
  procedural in places, and the checks measure structure (repetition, harmony, playability...), not beauty.
- **Piano**: one part with both hands (split at middle C), no sustain-pedal events (notes are held instead), no
  tempo rubato (the song's tempo map isn't changed).
- **Lyrics**: syllables and stress come from spelling rules (good for Spanish, approximate for English: "every"
  may get three syllables). It doesn't read meaning, rhyme or metre the way a songwriter does, and it doesn't sing:
  the result is a MIDI line, with each syllable stored on its note (the score shows them).
- **Listening to audio**: chords heard from audio are a best guess (each chord span has a confidence; unsure
  ones are played as plain triads). Section detection on recorded songs is weak; MIDI songs and typed chord
  symbols help a lot. Pads over guessed chords can still brush against the song now and then (about 96% of notes in
  the key on the test song).
- **Style** is a guess from track names and the sound; direction ("cumbia", "jazz", "rock") overrides it.
- A counter-line rests while the vocal sings, so it may enter late.
- Previews are renders of the region (they take a few seconds; long regions take longer). Notes that start before
  the region and ring into it aren't in the preview.

---

## 7. Tests

`RenderTest` (built with `-DRENASOUND_TESTS=ON`):

| Command | Checks |
|---|---|
| `--lcssynth <out.renasound> [bars] [swing]` | builds a known song: C, G/B, Am, F; keys, bass, drums with swung hats |
| `--lcssynthaudio <dir>` | the same song as audio stems |
| `--lcsan <project> [json]` | the analysis, and that the session JSON reads back the same |
| `--lcs <project> <mode> key=value…` | a mode end to end through JSON: validation, musical checks (in key, chord tones on strong beats, the bass on the chord's bass note), applying, A/B, undo restoring the project exactly |
| `--lcsvalidate <project>` | hostile and broken performances: bad JSON, wrong schema, another version of the song, impossible notes, unknown instruments, missing tracks, too many parts and notes; a valid file adds one track and undo restores the project |
| `--lcsintent "<direction>"` | how a direction is read, item by item |
| `--lcsremote <project> <endpoint> <model> [direction]` | the external path against an OpenAI-compatible server (a plan or a performance, validated) |
| `--lcs ... density= improvise=1` | the new knob and the Improvise option |

Results on the test songs (Release build):

| Test | Result |
|---|---|
| Synth song (MIDI) | C major; C G Am F; kick on 1 and 3, snare on 2 and 4; swing 60%; missing: melody |
| Synth song (audio stems) | the same key, chords, kick/snare/hats and swing (chords flagged as less sure) |
| 24-stem cumbia | A major, Latin / Cumbia, the lead vocal found, nothing missing; analysis about 8 s |
| Compose | melody 100% in key, chord tones on 100% of strong beats; bass on the chord's bass at every downbeat |
| Interpret | Spanish lyrics: 68 notes, one syllable each, stressed syllables on beats; English: 56 notes |
| Humanise | keys moved about 9 ms on average, with strums; drums about 5 ms |
| Variations | three different takes of bass, keys, drums and melody |
| Arrange (cumbia) | a pad and a counter-line, shaped by section |
| Every mode | applied as one undo step; undo restores the project exactly |
| `--lcsvalidate` | all checks pass |
| Reading "Avoid repeating arpeggios, no drums" | avoid repetition (in the arpeggios), avoid drums; no arpeggio part chosen |
| Cumbia benchmark (below) | listened back: rhythm 100%, variety 100%, harmony 99%, independence 72-81%, playability 100%, development 100%, dynamics 100%, direction 100% |
| External path (a local mock OpenAI-compatible server returning a plan) | the plan's intensity curve and intent were followed, validated, listened back; the window's Test connection and ADD FLAVOUR worked through it |

In the app (Linux, under a virtual display): every mode end to end, A/B and Undo after adding, the variation
picker, the knobs by mouse, wheel, keyboard and double-click, resizing down to the minimum (it scrolls), drawing
at 2× pixel density, cancelling a job, and quitting while a job runs.

### The Cumbia Sucia benchmark

The 24-stem Cumbia Sucia demo at 105 BPM, with the chord symbols Dadd9 – Amaj9 – F#m7 – Emaj7 (a bar each) typed
over it, bars 1–32, Compose on Piano, Complexity 75%, Expression 75%, Density 55%, Improvise, direction: *"An
elaborate, almost improvised neoclassical piano performance. Flowing broken chords in the left hand, an expressive
melody with an inner voice, cascading runs. Avoid repeating arpeggios. Starts tender, then hopeful, builds to a
climax and ends calm."*

- Read as: will play more elaborate, improvisation, legato, flowing broken chords, more expressive, independent
  voices, runs and cascades, builds; will avoid repetition (in the arpeggios); two hands; piano; neoclassical;
  tender > hopeful.
- Left hand: a held bass with open fifths and tenths (bars 1–6), flowing broken chords (7–14), sixteenth sweeps
  (15–21), wide sweeps with octave bass at the climax (22–23), sweeps again, and flowing broken chords to the end.
- Right hand: nine phrases of different lengths developed by inversion, retrograde, sequence, new rhythms,
  ornaments, extension and displacement, with an inner voice in contrary motion and runs between phrases.
- No bar repeats another note for note; all onsets on sixteenths or sextuplets (apart from rolled chords and the
  inner voice's slight delay); the hands stay within reach.

Typing chord symbols now works like a chord chart: a symbol lasts until the next one (before, it covered only half
a bar and the listening filled the rest), and symbols with colours (add9, maj9, m9, 6, 11, 13) keep them.
