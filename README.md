<p align="center"><img src="Resources/icon.png" width="110" alt="RENASOUND"></p>

# RENASOUND

A Mixcraft-style music DAW for **macOS and Windows**, written in C++ with JUCE.

![RENASOUND](docs/screenshot.png)

## What's new in 0.50: a tidier Editor, and Sugar reads your direction

- **The Editor, reorganised.** The piano roll, the audio (pitch) editor and the score now share one layout: the clip, the tools, the grid and Notes / Score along the top; every setting in a side panel of boxes you open and close (hide the whole panel with the button at the top right).
- **Audio clips:** the amber Selection box (Silence, Remove) shows only while part of the clip is selected; Pitch; and Clip (Warp, Noise reduction, Quantize audio, Render to new clip) with a new **clip Gain**, saved with the project.
- **MIDI clips:** Sound; Notes with new **Velocity** (louder, softer, even, humanise, set) and **Transpose** menus; and **Selected notes**, with their pitch and one velocity slider for all of them.
- **Sugar 0.3, first stage.** The creative direction is read into rules, and the window shows what it understood (and which words it didn't use) before anything runs. "Keep the kick punchy" now looks after the kick's punch instead of leaving the kick alone; "keep the vocal level", "keep the guitar's natural sound", "keep the reverb", "don't compress", "dry", "separate the kick and bass", "the piano is the star", "pads in the background" and Spanish phrases each mean what they say.
- **What each part is in the song:** foreground, supporting, rhythmic foundation or atmosphere, shown and changeable in PARTS.
- **Level before EQ:** parts sit in a window rather than on a target; a part that's lost because it's too quiet comes up on its fader before anything is cut around it, and the bass keeps the genre's distance to the kick instead of being thinned. On the Cumbia Sucia test (bass 7 dB down), Full Sugar brought it from 7.3 to 1.4 LU under the kick without cutting the bass.

## What's new in 0.49: Boom

- **Boom** (effects > Utility): hear your song in a car, on a kitchen or clock radio, a phone, laptop, tablet, earbuds, studio headphones, a Bluetooth speaker, a club PA, a living-room TV, a bathroom, a big hall or through the wall. Each place shapes the range, stereo, limiter, strain and room the way those speakers typically do (approximations, not measurements of real models), with what to listen for there.
- Quiet / Normal / Loud, background noise (road, crowd, room), amount, and loudness matching so you compare sound, not level.
- Put it last on the master: it's only for listening, so mixdowns and exports go straight through it.

## What's new in 0.48

- **Autosave every 5 minutes** (File menu, on by default): a saved song is saved where it is; an untitled one goes to a recovery file that RENASOUND offers to open if it closed before you saved.
- **Only the takes the song uses are kept**: after saving and when a song opens, recordings nothing uses (not the song, not Undo, not another project in its folder) go to the Trash / Recycle Bin.
- **Markers and tempo changes**: two rows under the bar numbers. M adds a marker at the playhead, Alt+Left/Right jumps between them; double-click the tempo row for a tempo change. MIDI and the grid stay on their beats, audio keeps its speed. MIDI files keep their tempo changes.
- **Send / return tracks**: "+ Track" > Return adds a shared reverb, delay or empty return; each mixer strip has SENDS (right-click for pre-fader). Soloing a track keeps its returns open.
- **Audio quantize**: right-click an audio clip > Quantize audio: moves the hits onto the grid (1/4 to 1/32, triplets) with a strength, stretching the audio between them. Works best on clearly separated hits.
- **Better automation**: select points (Shift-drag a box, Shift-click), move them together, arrow keys, copy / paste, type exact values (double-click); a curve handle in the middle of each line to bend it; steps; freehand drawing (Cmd/Ctrl-drag); shapes (rise, fall, sine, triangle, saw, square) from the right-click menu; automation moves, copies and goes with its clips (Edit menu).

## What's new in 0.47: limón con sal. composes

- **Two-handed piano**: a new part, Piano (two hands), with flowing broken chords, an expressive melody with an inner voice, rolled chords and cascading runs, growing to a climax and settling.
- **Phrases that develop**: phrases of different lengths built from ideas the musician remembers and develops (sequence, inversion, retrograde, fragments, new rhythms, ornaments). Returning sections are varied, never copied. Chromatic passing notes, anticipations and intentional silence.
- **Improvise**: through-composed, no phrase comes back as it was. **Density** is a new knob, separate from Complexity.
- **Your direction, read as intent**: what you ask for and what you refuse, shown as you type ("avoid repeating arpeggios" avoids repetition, it doesn't add arpeggios). Still keyword-based: unknown words are listed.
- **Listening back**: every part is checked for rhythm, repetition, harmony, voice independence, playability, development, dynamics and the direction; four takes are played and the best kept, then refined.
- **Optional external AI** (off until switched on): Claude through the Anthropic API, or any OpenAI-compatible server, including Ollama and LM Studio. Keys in the macOS Keychain or Windows Credential Manager. Never sends audio. The offline musician still needs no account.
- Typed chord symbols last until the next one and keep their colours (add9, maj9...).

## What's new in 0.46: timeline, project folders, Piano and Marimba

- **The playhead lands on the grid lines you see**: a click on the ruler or the timeline snaps to the nearest bar, beat or finer line, depending on how far you're zoomed in (with Snap on), and it's drawn exactly on the line.
- **Taller or shorter tracks**: drag the bottom edge of a track (in its header or in the timeline). Short tracks put their buttons beside the name. Saved with the project.
- **New tracks go under the selected track**, not at the end.
- **Dragging scrolls**: drag a track header, a selection box or clips to the edge of the view and it scrolls (up, down and sideways).
- **Select several tracks**: Shift+click for a range, Cmd/Ctrl+click to add or remove one. Drag, duplicate, mute or delete them together.
- **Each track's volume shows in dB** beside its volume bar.
- **Every project gets its own folder**: File > New asks for a name and makes `Name/Name.renasound` with a `Recordings` folder inside, where its recordings go. A project saved for the first time takes the recordings made before along into its folder.
- **The pan knobs (and the track volume bars) don't move when you scroll** past them: only a drag moves them.
- **Piano and Marimba are in the main instrument list** (under RENASOUND INSTRUMENTS), and a track shows their name. limón con sal. can play them too.
- **The recorded Piano is better in tune**: both takes of every note now play at the same pitch, keeping the piano's natural stretch tuning.

## What's new in 0.45: limón con sal. — the intelligent session musician

- A new **limón** button (lemon yellow, next to Sugar) opens **limón con sal.**, a session musician that listens to your song (key, chords, groove, sections, which parts play, what's missing, when the vocal sings) and plays along.
- Five modes: **Compose** (a new part that fits), **Interpret** (lyrics, emotions and your words become a sung-style line, English and Spanish), **Humanise** (a MIDI part played like a person would), **Variations** (three takes to choose from) and **Arrange** (the song's missing parts, section by section).
- Three knobs (Expression, Complexity, Human Feel), instrument and part pickers, a timeline region (whole song, loop, bars or an analysed section), creative direction and a lyrics editor.
- Hear it first: the preview plays the song with and without the new part (A/B). Nothing changes until **ADD TO SONG**; the part lands as ordinary MIDI on new tracks, in one undo step, and your own tracks are never edited.
- Works with other assistants: export the analysed session as JSON and import a performance back; it's checked against the song before it can play.
- Everything runs on your computer. Details and limits: `docs/LimonConSal.md`.
- Fixed: Sugar now recognises instrument names with accents ("güiro", "batería").

## What's new in 0.44: Sugar 0.2 — Clean, Mix, Master and Full Sugar

- **Every Sugar mode works now:** Balance, **Clean** (rumble, DC, mud, harsh resonances, sibilance, noise on vocals, uneven vocal level), **Mix** (kick/bass separation, masking, vocal clarity, compression, transients, width, reverb, delay) and **Master** (tone, glue, true-peak limiting to a loudness target).
- **Full Sugar** runs Clean, Balance, Mix and Master in one go and gives you one proposal and one undo step.
- **Sugar tries before it proposes.** It copies your project into a private sandbox, applies its idea there, measures the result and improves it (up to 5 rounds). Your project keeps playing and is never touched until you apply.
- **Genres** (Automatic, Latin / Cumbia, Reggaeton, Pop, Electronic, Hip-hop, Rock, Jazz, Folk / Acoustic, Cinematic, Custom) set the starting point. **Loudness targets:**
  - Dynamic −16, Streaming −14, Balanced −12, Modern −10 or Loud −8 LUFS, or your own;
  - a true-peak ceiling (−1 dBTP by default);
  - Sugar stops short of a target, and says why, rather than flatten your song.
- **PARTS** shows what Sugar thinks each track is, and you can correct it. **BEFORE / AFTER** shows loudness, true peak, dynamics, stereo and the energy per band.
- **MATCH LOUDNESS** plays A and B at the same level, so you hear the difference, not the volume. It only affects what you hear.
- **Import and export** Sugar's analysis, proposals and evaluations as JSON (you choose where).
- A proposal for a project that has changed since can't be applied.
- The **Limiter** has a new **True Peak** switch (off on your existing projects, so they sound the same).

## What's new in 0.43: sugar. — the intelligent sound engine

- New **Sugar** button (right after Mix down) opens Sugar, a mixing assistant in its own plugin-style window.
- **ADD SUGAR** listens to the whole song (offline), works out which track is the lead vocal, drums, bass, backing vocals and so on, and proposes level and pan changes, each with its reason.
- Nothing changes until you tick the changes you want and press **APPLY SELECTED** (one undo step). **A / B** compares before and after; **UNDO** takes it back.
- **Warmth**, **Intensity** and **Space** shape the decisions; a creative direction box understands plain phrases like "vocals a bit louder, keep the ukulele".
- Balance works now; Clean, Mix and Master are coming. Sugar runs on your computer, needs no internet, never touches recordings, effects, muted tracks or automation, and waits while you record.
- For developers: docs/Sugar.md describes the analysis data, the instruction format and how to plug in another decision engine.

## What's new in 0.42: MIDI recording fixes, "=" back to start

- **=** takes the playhead back to the start of the song (Home and Return still do too).
- A recorded MIDI clip now starts where the playhead was, not back at the bar line.
- No more missing keys: notes played just before the count-in ends land on the first beat, a key already held when recording starts is kept, and no note is lost while the screen updates.
- With several instrument tracks armed, the keys record onto the one the keyboard plays; with none armed, they record onto it anyway (and RENASOUND tells you).

## What's new in 0.41: an LED spectrum beside the clock

- Beside the clock, the song's sound as a 16-band LED spectrum (lows left, highs right), green to yellow to red, with peak LEDs that hang a moment and a clip light (click it to clear).

## What's new in 0.40: horns, clip buttons, punch-in

- Four new instruments: **Trombone**, **Trumpet**, **Muted Trumpet** and **Sax**. Blow harder (velocity) for a brighter horn; scoops into notes, falls, breath, growl, a late vibrato, Harmon / cup / plunger mutes and a section of up to six players. Eight presets each.
- Every clip has its own play button (hear that clip on its own) and mute button.
- The playhead stops by itself when the last clip's sound has ended.
- Delete removes the selected clip, or the track whose header you clicked last (Undo brings it back).
- Pressing record while the song plays starts recording right there, with no count-in, and the take lines up exactly.
- When a vocal take picks up the song playing back (an interface's loopback, leaky headphones), RENASOUND takes it out and keeps the original beside it.

## What's new in 0.39: Ribbon lets go

- Ribbon's voices no longer keep ringing after a quick chord, and a held chord stops when the song stops or a loop jumps back.
- Selecting part of a clip selects its track, so a copied part pastes back onto the same instrument.

## What's new in 0.38: held notes keep playing

- Cutting a MIDI clip in the middle of a held chord keeps the chord going in the right-hand half (and the same for deleting, cutting or copying a selected part).
- Pressing play, jumping, or looping back into the middle of held notes now plays them straight away, for every instrument.
- Trimming a MIDI clip's start past the beginning of a chord no longer silences it.
- A chord on the very first beat no longer gets cut off in mixdowns.

## What's new in 0.37: Ribbon, chords that glide

- A new instrument, Ribbon: play a chord, then the next, and every voice slides to the nearest note of the new chord instead of jumping. Bigger chords split voices off their neighbours; smaller ones fold voices into the nearest note.
- Its screen draws every voice as a ribbon of light through time and names the chord you're holding.
- Glide time and shape, a chord window, hold chord, two kinds of voice leading, drift, seven waves, sub, unison, filter, amp envelope, chorus, delay and reverb.
- 21 presets, from strings, bells and organ to plucks, sine echoes and deep pads.

## What's new in 0.36: imported effects come across

- Importing a Mixcraft project or an Ableton Live set now brings its effects (on tracks, instruments and the master): the same plugin if it's installed, otherwise the RENASOUND effect that does the same job.
- Live's own devices bring their main settings (compressor, glue, limiter, gate, EQ Eight bands, reverb, delay, width, dry/wet, on/off); Mixcraft's Pro Studio Reverb brings its settings.
- The import report lists what each effect became, and any it couldn't match.

## What's new in 0.35: landscapes, part copy and paste, quieter faders

- Two new looks that paint a whole landscape behind the app: Blue Hour (a valley city at dusk, with a cathedral, a passing train and palms) and Cloud Forest (sunrise over jungle ridges, mist and ferns).
- A selected part of a clip can be copied, cut, pasted at the playhead and deleted, with Cmd/Ctrl + C, X, V and the Delete key (including the Mac's delete key), or from its right-click menu.
- Clicking in the arrangement puts the playhead where you clicked, to the nearest 1/16, like in the editor.
- Soloing a track fades all the others; a muted track fades too.
- RENASYNTH is in the instrument list with the other RENASOUND instruments.
- Volume faders only move when you grab their handle.

## What's new in 0.34: Patchbay's deep sub

- Patchbay's low-pass filter is now a steep 24 dB one, like a modular's, so low notes come out round and deep.
- A fresh Patchbay starts as "Deep Water Sub", a soft, swelling sub bass.
- 10 more sub presets built on it: Round Sub Pluck, Long Deep Sub, Growl Sub, Sub Kick Drop, Octave Sub, Sliding Sub, Velocity Sub, Wobble Sub, Breathing Sub Pad and Pulse Sub.

## What's new in 0.33: calmer synth panels, and Nightshift grows up

- The six character synths (Twin 80, Nightshift, Sketch, Rave, Patchbay, Prism) are laid out in colour-coded sections: orange for sound, yellow for filter, blue for envelopes, green for movement, purple for effects, grey for output.
- Envelopes are shapes you drag by their corners; filters are curves with a dot you drag (sideways for cutoff, up for resonance). Double-click a corner or dot to reset it.
- Less-used settings sit in each section's MORE drawer, so far fewer knobs are on screen at once.
- Prism: drag the coloured partial bars on its screen to set their levels.
- Nightshift:
  - an ON/OFF button for the arpeggio
  - Poly / Mono / Legato play modes, glide, and a pitch bend into each note
  - the LFO can move cutoff, pitch, volume or pan
  - the 16 steps can gate the volume as well as move the filter
  - 20 new presets: pads, gated chords, plucks, sliding leads, risers and seven new basses

## What's new in 0.32: no more frozen menus on Mac

- On Mac, drop-down and right-click menus now open inside the RENASOUND window instead of as separate windows, so a closed menu can no longer be left frozen on screen.
- Any open menu closes when you switch to another app, and the window redraws.

## What's new in 0.31: six new character synths

Six new instruments in the instrument menu, each with its own sound engine, its own panel and its own presets:

- **Prism**: design a wave from four partials (A to D): how loud each is, which harmonic it sits on (or between, for bells) and its phase; the screen draws the wave as you turn the knobs. Shape, stack, a filter with its own envelope, pitch envelope, three LFOs, chorus, delay and reverb. 10 presets (Torch Bass, Glass Pad, Bell Choir...).
- **Twin 80**: two full analog layers on every note, upper and lower, each with saw, pulse with PWM, noise, high-pass and low-pass filters and its own envelopes; ring mod, sub oscillator, vintage drift (every voice wanders a little), ensemble chorus, delay and reverb, and a VU meter. 8 presets (Deep Pulse Pad, Brass Section 80, PWM Choir, Funky Clav...).
- **Nightshift**: three oscillators with unison, a 24 dB filter, an arpeggiator and a 16-step filter sequencer that run in time with the song (draw the steps with the mouse), swing, decimator, chorus, phaser, delay and reverb. 8 presets (Night Drive Arp, Filter Sequence, Trance Runner, Lo-Fi Arp...).
- **Sketch**: three oscillators that morph through eight drawn waves (Sine, Round, Saw, Square, Scribble, Hollow, Bumps, Buzz), each with its own tone, bits and crush; two LFOs that can move pitch, filter, shape, volume or pan; stereo enhance, delay and reverb. Drawn in pencil on paper. 7 presets (Drafted Lead, Cloud Chords, Crushed Pad...).
- **Rave**: three oscillators with a 9-voice supersaw and FM, a 24 dB filter with a mod envelope, a synced LFO, and an FX rack that lights up: gater with trance patterns, chorus, phaser, flanger, drive, a delay with separate left and right times, reverb and EQ. 8 presets (Overtone Lead, Hands Up, Gated Anthem Pad...).
- **Patchbay**: a semi-modular voice: two VCOs from 32' to 2' (with sync), noise, a driven VCF, two envelopes, LFO and sample & hold, and six patch cables you route from any source (LFO, S&H, envelopes, VCO 2, noise, velocity, mod wheel, key) to any destination; the cables hang across the screen. 7 presets (Heavy Bass, 32' Square Bass, S&H Bleeps, Drone Patch...).

## What's new in 0.30: edit parts of clips in the timeline, smarter multi-note editing, filter and pitch automation

- **Select part of a clip in the timeline**: drag in the lower half of a clip (the cursor becomes a text cursor) to select a part of it; drag up or down to take in more tracks. Press Delete to cut just that part out. Right-click it for Delete, Split at its edges, or Loop. Drag the upper half (or the name) to move a clip as before.
- **Editing many notes at once** in the piano roll: moving or stretching a group, every note does what the one in your hand does and lands on its own nearest grid line, long notes too.
- **New automation lanes on every track**: Low-pass cutoff and resonance, High-pass cutoff and resonance, and Pitch (up or down an octave). They do nothing until you add points, so you can sweep a filter in, or bend a track's pitch, in any song.
- Cleaner pitch shifting: the Pitch Shifter pedal, the Acoustic 12-string and the new pitch automation line up their grains, so tones stay clean instead of wobbling.

## What's new in 0.29: warp, noise reduction, editing parts of a clip, triplets

- **Warp by dragging**: hold Shift and drag either edge of an audio clip to stretch it to a new length (a new tempo), keeping its pitch. A frame shows where it will end and by how much.
- **Warp menu** (in the audio editor and a clip's right-click menu): fit to the song's tempo, stretch from a tempo you know, to exactly 1-16 bars, twice as long, half as long, or 2/3 (a triplet feel).
- **Noise reduction** (audio editor and clip menu): Light, Medium or Strong. Select a part with only the noise in it first (the hiss before you start singing, say) and it learns that noise; otherwise it finds it in the quiet parts.
- **Edit part of a clip**: in the audio editor, drag on the waveform along the bottom to select a part (Shift-click to extend it), then Silence it, Remove it (the rest closes up), or make it a new clip. Noise reduction learns from the selection.
- **Render to a new clip**: the clip (or the selected part) as it plays, with pitch edits and fades, on a new audio track right below.
- **Triplets**: 1/4T, 1/8T and 1/16T in the grid (timeline and piano roll), and quantize to triplets.

## What's new in 0.28: live monitoring and a tuner on every audio track

- **Monitor** (the headphones next to M): hear what's coming into the track's input live, through its effects, volume and pan, whether the song is playing or not. Use headphones, or a mic will feed back through the speakers. Projects always open with monitoring off.
- **Tuner** (the tuning fork next to it): the track's volume bar turns into a tuner while it's on: the note you play on the left, and a needle that turns green when you're in tune (orange when sharp, red when flat). Click it again for the volume bar.

## The window always draws completely

- Fixed: on Mac, after RENASOUND had been open for a while, parts of the window could go blank (the logo, transport, buttons, tabs and keyboard), coming back only where the mouse passed. RENASOUND now redraws the whole window whenever macOS may have dropped its picture (uncovered, another display or Space, waking up, coming back to the front), and quietly redraws it a band at a time in the background, so anything lost comes back within a few seconds on its own.

## What's new in 0.27: presets in every effect

- Every RENASOUND effect and instrument now comes with ready-made presets in the preset bar above it ("RENASOUND PRESETS"): EQs, compressors (Vocal, Bass Guitar, Kick & Snare, Premastering...), Bus Compressor, Limiter (Master CD, Very Hot...), Multiband, Punch, Noise Gate, De-esser, Auto-Tune, Voice Cleaner, Vocal Remover, Reverb, Delays, Shimmer, Widener, Chorus, Phaser, Rotary, Ring Mod, Gater, Amp, Bit Crusher, Sub Bass, Acid Bass, Kick Synth and Vocoder: 358 presets in all.
- RENASYNTH's 64 sounds are in its preset bar too (and the arrows step through them).

## What's new in 0.26: guitar and bass pedals

A new **Guitar & Bass** group in the effects menu (with the Amp), every pedal with its own presets:

- **Tremolo**: sine, triangle, square or harmonic (lows and highs pulsing in turn), free or in time with the song, panning in stereo.
- **Vibe**: a photocell phaser with a throbbing lamp, chorus or vibrato.
- **Octaver**: one and two octaves below, tracked from the note you play, and one above.
- **Pitch Shifter**: Bend (a pedal from 0 to the interval: dive bombs, octave screams, drop tuning), Harmony (a second voice a set interval away) or Detune (a wide double).
- **Spring Reverb**: the drip and boing of an amp's spring tank: dwell, decay, tension, tone, drip.
- **Sustainer**: a compressor pedal: fast or slow, sustain, tone, blend.
- **Acoustic**: makes an electric guitar sound acoustic: Dreadnought, Jumbo, Small body, Nylon or 12-string, with body size, resonance and top.
- **Bass Driver**: a bass DI with drive, blend, presence and a three-band EQ with a sweepable mid.
- **Analog Delay**: dark, warm repeats that wobble and can run away; free or in time.
- **Swell**: fades every note in, like a violin or a volume pedal.
- **Graphic EQ**: seven bands for guitar and bass.
- **Piano** re-recorded: every C from C1 to C7, two takes of each, so every key plays from a sample at most half an octave away and sounds like a real piano all the way up and down. Letting go of a key damps the note; hold the sustain pedal to let it ring.
- **Flanger** and **Auto Filter** got 26 more presets (Electric Guitar #1 to #9, Spacy Cymbal, Wah-wah, Talk To Me...).

## What's new in 0.25: themes

Click the **palette icon** next to Update (or View > Themes...). Pick one of seven looks; the whole app changes at once and is remembered. Each look changes how everything is drawn, not only its colours: buttons, knobs, faders, menus, tabs, clips, track headers and mixer strips.

- **Original**: the RENASOUND you know: black sandstone with sand-coloured accents (the default).
- **Playdough**: everything pressed out of one soft, light clay: raised keys, an inset time display, one terracotta accent.
- **Pop Tiles**: black, with flat colour tiles (M yellow, S blue, R red), a four-colour stripe under the top bar, blue faders with pink handles.
- **Blade**: midnight blue in neon glass: see-through panels, glowing edges and arcs.
- **Windows 95**: grey bevels and navy highlights.
- **Paper Tape**: an adding machine: walnut body, chunky bottle-green keys that press down, a red key, the time printed on a strip of paper tape, typewriter letters.
- **Dark Clay**: the soft clay look in charcoal, with an ember-orange glow.

Device faceplates keep their own hardware look, and tracks keep the colours you gave them.

## What's new in 0.24: submixes, + Track menu, long volume faders

- **Library sounds follow the song's tempo:** a loop dragged from the Library (or Finder) onto the timeline is stretched to the timeline's tempo, also in an empty song (it no longer changes the song's tempo). A tempo in the file name counts even when the beat is hard to hear.
- **+ Track menu:** Audio track, Instrument track, Vocoder, Sampler and Submix now live in one "+ Track" menu next to "+ Master".
- **Submixes:** group tracks and mix them together. + Track > Submix makes one with the selected track already in it; right-click any track > Send to submix (or drag a track right under a submix) to add more. The submix has its own volume, pan, mute, solo, effects and automation; soloing it plays its tracks. Its tracks sit indented under it with its colour on their left edge.
- **Track headers:** the volume is now a long horizontal fader under the track's buttons, reaching across to the effects column, with the pan knob next to it.

## What's new in 0.23.1: playing feels instant

- **Less delay between MIDI and sound:** notes from your keyboard, MIDI devices and the on-screen keyboard now play at the start of the next audio block instead of being spread over it, which removes a whole block of delay.
- **Small audio buffer by default:** RENASOUND switches the audio buffer to 256 samples (about 5 ms) once; you can still choose another size in Audio setup.
- **Audio setup shows the delay** from key to sound in milliseconds, with a tip when it's high (and a reminder that Bluetooth/AirPlay outputs always add a big delay).

## What's new in 0.23: lanes, duplicate track, stand-ins for missing sounds

- **Lanes:** press **K** (or right-click a track > Add lane) to give the selected track another lane. Drag clips between lanes and tracks; every lane plays, and each extra lane has its own mute and remove buttons.
- **Duplicate track:** select a track and press **Cmd+D** (Ctrl+D on Windows), or hold **Option** (Alt) and drag the track's header to where the copy should go. The copy has the same instrument, effects, automation, lanes and clips. Dragging a header without Option moves the track.
- **Move tracks:** drag a track by its header (or by the colour bar on its left, which shows a grip) up or down; in the mixer, drag a strip by its name sideways. **Option+Up / Option+Down** (Alt on Windows) and the right-click menus move the selected track one place.
- **Track colours:** click the colour bar on the left of a track (or the top of its mixer strip), or right-click > Colour..., and pick one of 24 colours or "More colours..." for any colour. Clips and automation follow the track's colour.
- **Count-in:** the menu next to the metronome now offers just 0, 1 bar or 2 bars.
- **Mono or stereo recording:** the small arrow next to an audio track's **R** button (or right-clicking R) chooses Stereo or Mono and which input to record from.
- **Missing sounds in Mixcraft / Ableton projects:** choose **Use my Library** and RENASOUND finds the same file anywhere in your Library, or puts the closest sound in its place. It works out what each missing sound was from its name, its tempo (from the name or Live's warp markers) and where it plays (a short sound on beats 1 and 3 is a kick, on 2 and 4 a snare, on the off-beats a hi-hat; a long one repeated back to back is a loop), then picks a sound of the same kind and fits loops to the song's tempo. Stand-ins are marked with an approximately-equal sign and listed after the import.

## What's new in 0.22: search instruments and effects

- **Search instruments...** at the top of the instrument menu: type to find any RENASYNTH sound, drum kit (yours too), recorded instrument, organ or electric piano preset, or plugin instrument.
- **Search effects...** at the top of the effect menu: finds built-in effects and plugins, also by what they do ("echo" finds Delay, "stutter" finds Glitch).
- Arrow keys move, Enter picks, Escape closes. Accents and capitals don't matter; several words narrow the list.

## What's new in 0.21: new effects, a bigger synth, more presets, kits and patterns

- **Flanger**: the jet whoosh, classic or through-zero, free or in time with the song. 12 presets.
- **Auto Filter**: a resonant filter (low-pass, band-pass, high-pass, notch or wah) moved by an LFO, by how loud you play (auto-wah), by a pedal, or by random steps in time. 14 presets.
- **Distortion**: overdrive, tube, fuzz, hard clip, rectify, fold and crush, oversampled, on the whole sound or three bands. 14 presets.
- **Glitch**: stutters, reverses, tape stops, chops, pitch jumps and half-speed in time with the song, the same on every playback (change the Variation for another take). 10 presets.
- **RENASYNTH** grew: osc 2 can sync to, ring-modulate or FM osc 1; an arpeggiator (up, down, up-down, random, as played, chord; 1/4 to 1/32, up to 4 octaves); chorus and tempo delay built in. 64 sounds now, in 8 groups (Leads, Pads, Bass, Keys, Plucks, Brass & Strings, Arps, FX).
- **Presets** for RENASOUND's own devices now show in the preset bar above them ("RENASOUND PRESETS"), before yours. Organ (14) and Electric Piano (12) presets, also in the instrument menu.
- **Every device looks like its own piece of gear**: distortion, chorus, phaser, flanger and the auto-wah are stompboxes; EQs, compressors, reverb and the samplers sit in rack units with ears; the tape delay lives in a wooden box; the amp and electric piano in tolex with a handle; Eurorack modules, desktop boxes with rubber feet, a lab analyser, a handheld tuner, wood cheeks on the synth and organ. Brushed aluminium, anodised black, hammertone, sparkle paint, cream enamel; chrome, skirted, fluted and coloured-cap knobs; logos in silkscreen, script, stencil, chrome, badges, label tape and LCDs.
- **Drums**: seven new kits (Electro, Techno, Boom Bap, Reggaeton, Acoustic, Industrial, Chiptune) and 16 ready-made patterns: right-click an empty spot on a drum track, "New drum pattern here".

## What's new in 0.20: recorded instruments built in

- **Marimba** and **Piano**, made from real recordings, now come with RENASOUND. Pick them from an instrument track's menu (Recorded instruments), or find them at the top of the Library.
- The **Library** lists every recorded instrument, the built-in ones and the ones you make: click one to hear it, drag it onto the timeline for a new track that plays it (or onto an instrument track to swap its sound). "Instruments" in the folder menu shows just these.
- Instruments you make with "Make an instrument from a sound" show up in the menu and the Library straight away.

## What's new in 0.19: make an instrument from a sound

- **Make an instrument from a sound**: record a note (a marimba C, a sung "ooh", a guitar pluck) and play it on every key. Right-click an audio clip, "Make an instrument from this sound...", or File > Make Instrument from a Sound... (pick several recordings, e.g. C3, C4 and C5, for a more natural range).
  - Finds every hit in the recording and its pitch to the cent (the file name helps: "Marimba C4").
  - Several hits of the same note take turns (round robins), so repeated notes sound natural; hits played clearly softer and louder become velocity layers.
  - Trims each hit to the attack, ends it where it dies away into the room noise, fades so nothing clicks, and evens out the level.
  - Sounds that die away (marimba, piano, plucks) ring on when you let go; sounds that hold (organ, voice) get a seamless loop.
  - Saved in Music/Renasound/My Instruments as WAV files and an SFZ, and played by the Multi Sampler on a new track.
- Fixed: on Mac, clicking Update closed RENASOUND but never installed the new version or reopened it (the install script was written with Windows line endings, so macOS couldn't run it). Builds before 0.19 need this one update installed by hand from the releases page; after that, Update works by itself.

## What's new in 0.18.1: no more half-drawn window on Mac

- Fixed: on Mac the window could sometimes show up half drawn (no header, transport, tabs or keyboard) after the Mac slept, the screen changed, or the window sat behind others. The window is now drawn in step with macOS, and it redraws completely whenever you come back to it.

## What's new in 0.18: articulations, slurs and chord symbols

- **Staccato and accents**: a note played short with space after it gets a staccato dot (and is written at its full value, not "note + rest"). A note played clearly harder than its neighbours gets an accent. Both sit on the side away from the stem.
- **Slurs**: three or more single notes played legato (each held into the next) get a slur, up to a bar long. It goes on the side away from the stems and is cut at the edge where a phrase runs into the next line.
- **Chord symbols** above the staff (Am7, G/B, Cmaj7, Dsus4 ...), worked out from the harmony of the whole song, every pitched track, every half bar. Inversions are shown when the third or seventh is in the bass, and symbols follow the part's transposition.
- **Chords tool**: click above the staff and type a symbol. Space or Tab goes to the next slot, and a typed chord holds until the bar line. "-" hides a symbol, and an empty one brings back the one RENASOUND found. Typed chords are saved with the project.
- **Staccato / Accent / Slur buttons**: they act on the selected notes by changing how they're played (shorter, harder, held into the next note), so the score and the sound always agree. Press again to take it off.
- **Show...**: turn triplets, dynamics, articulations, slurs, chord symbols, lyrics and multi-bar rests on or off for each part.

## What's new in 0.17: a fuller score, and you can edit it

- **Edit in the score**:
  - **Select**: click a note (shift-click for more) and drag it up or down the staff; it moves through the key's notes. The arrow keys move it by a semitone (shift: an octave), and Delete removes it. Left / right steps through the notes.
  - **Add notes**: pick a length (1/1 to 1/16, dotted if you like) and click on the staff. The note lands on its own rhythm (quarters on the beat, eighths on the half beat) at the pitch you clicked, in the key. Right-click a note to remove it. Keys 1 to 5 pick the length, "." makes it dotted.
  - **Lyrics**: click a note (or double-click it, or press L) and type the syllable. Space or Tab goes to the next note, "-" splits a word across notes (the hyphen is drawn between them), and shift+Tab goes back. Lyrics are saved with the project.
  - Every change is one undo step and you hear each note as you write or move it.
- **Two voices on a staff**: where one line holds while another moves (a sustained chord under a melody, a pedal note), each gets its own rhythm, the upper with stems up and the lower with stems down.
- **Triplets**: found beat by beat when the notes fall in threes, drawn with a "3" (and a bracket when they aren't beamed).
- **Swing**: swung (long-short) eighths are written as even eighths under a "Swing" marking. It's automatic; set it to straight to see them as triplets instead.
- **Dynamics**: pp to ff from how hard the notes are played, marked where the level changes, with hairpins where a bar gets louder or softer.

## What's new in 0.16: sheet music and Open Recent

- **Score**: in the editor, press **Score** (next to Quantize) to see the track as sheet music.
  - Played notes are rounded to a rhythm (1/8, 1/16 or 1/32), and the gaps become rests. Long notes are tied over beats and bar lines the way musicians read them, and a note let go a hair early is still written legato.
  - The clef is chosen from the notes: treble, bass, both staves for piano parts, or drum notation (kick, snare, hi-hats, cymbals and toms in their usual places). You can also pick it, including guitar's octave-down treble clef.
  - The key signature comes from the notes (or pick it), and notes are spelled in the key with accidentals once per bar.
  - Eighths and sixteenths are beamed by the beat. Runs of empty bars become multi-bar rests.
  - **Transpose for**: Bb instruments (trumpet, clarinet, tenor sax), Eb alto and baritone sax, F horn, or an octave up for guitar and bass.
  - The playhead runs through the music while it plays. Click anywhere in the music to move the playhead there.
- **Print / PDF**: makes a PDF of this part, or of every part each on its own pages, on A4 or US Letter. Each part has the song's title, the part's name, the tempo and page numbers. The PDF opens straight away, so you can print it or send it to the band.
- **File > Open Recent**: the last 12 projects, MIDI files and imported Mixcraft / Ableton projects you opened or saved (also in the Dock / taskbar's recent list). "Clear the list" empties it.

## What's new in 0.15: imports match the sound

- **Projects (Mixcraft, Ableton Live)**: every instrument track now gets the closest sound RENASOUND can find, and the import report lists what each track got and why.
  - The same plugin, if it's installed on this computer (with its settings, when Mixcraft saved them in a form RENASOUND can read).
  - Otherwise from the names: the preset ("Acoustic Piano", "Sub Bass", "Guzheng Height"), the track, Mixcraft's category ("Keyboard - Piano", "Percussion - Drum Kits") and the instrument. About 270 instrument words and names are recognised, from "rhodes" and "wurli" to "pizzicato", "koto" and "808".
  - Otherwise from the notes the track plays: low single notes are a bass, long chords a pad, short chords keys, high single notes a lead, and a drum-map pattern drums.
  - Ableton's Simpler, Sampler and Drum Rack tracks bring their own samples: the Multi Sampler plays the very same samples, mapped the same way.
- **MIDI files (.mid)**: open one as a new song, or drop it into a song (its parts land on the bar you drop them on). Each part gets the instrument the file asks for (General MIDI), channel 10 gets drums, and the tempo, time signature, volume and pan come along.
- **Your General MIDI SoundFont**: load a full General MIDI .sf2 once in the Multi Sampler and RENASOUND remembers it. From then on, imported pianos, guitars, strings, brass and drum kits use its real sampled instruments.
- **Audio loops fit the song**:
  - Dropping or importing a loop detects its tempo (from the file name, like "Funk 100bpm Am", or by listening to the beat) and its key, then stretches it to the song's tempo and moves it to the song's key. A note says what changed; one undo brings back the original.
  - The first loop in an empty song sets the song's tempo instead.
  - Any audio clip: right-click, then "Fit to the song's tempo and key". The stretch keeps the pitch and the attack of drums.

## What's new in 0.14.2

- **Option-drag to duplicate** (Alt on Windows): hold Option and drag a clip on the timeline, or notes in the piano roll, to drag out a copy and leave the original where it was. Free (unsnapped) dragging moved to Command (Ctrl on Windows).
- **Click to move the playhead**: a plain click anywhere in the editor's timeline (on a clip, in the piano roll, in the pitch editor) moves the playhead there.
- **Steadier playback**:
  - Swapping a sample, drum kit, sample library or SoundFont while the song plays no longer frees the old one on the audio thread (that could cause a dropout); it's released a moment later in the background.
  - When the project is being edited at the exact moment the audio needs it, playback now waits a fraction of a millisecond instead of skipping the block, and if it does have to skip, it fades out and back in instead of clicking.
  - The Tuner, Multi Sampler, Organ and Acid Bass no longer allocate memory while playing.
  - Fixed an arithmetic overflow in the pitch-edit check (found with sanitiser builds; every test was run under AddressSanitizer and UBSan).

## What's new in 0.14.1

- Fixed: closing a device's window and opening it again showed a plain list of controls instead of its panel (instruments, effects and plugins).

## What's new in 0.14

- **Three new instruments**, each with its own live panel:
  - **Organ**: 91 phase-locked tonewheels (chords beat like the real thing) with 9 drawbars you pull out, percussion (second or third, fast or slow, single-trigger), key click, vibrato / chorus, drive and the built-in rotary speaker (the mod wheel switches it to fast). Two combo-organ voices too, and one-click registrations (Jazz, Gospel, Full ...).
  - **Electric Piano**: tine or reed, built from decaying partials through a pickup that barks when you play hard; bell, decay, release, tone, drive, and autopan (tines) or tremolo (reeds). The panel shows every tine vibrating.
  - **Acid Bass**: saw or square into a squelchy four-pole filter with accent and slide, and a 16-step sequencer that follows the song (a held key transposes it), or play it from the keys (legato slides, hard notes accent).
- **Five new effects**: **Multiband Compressor** (three bands, crossovers you drag), **Shimmer Reverb** (octaves or fifths rising, or falling, inside the reverb), **Tuner**, **Spectrum Analyser**, and **Vocal Remover** (take out, or keep only, what's in the centre of a mix).
- **Multi Sampler plays SoundFonts (.sf2)**: every preset of the bank in a menu, with its zones, velocity layers, loops, tuning, stereo pairs and envelope. Load your own General MIDI bank for pianos, strings, brass, guitars and drum kits.
- **Mixcraft projects**: tracks that used Mixcraft's VB3 or Combo organs, Lounge Lizard electric piano or Alien 303 now open with the RENASOUND Organ, Electric Piano or Acid Bass, set up to match.

## What's new in 0.13

- **Eleven new effects**, each with its own live panel, and the add-effect menu is now grouped (EQ & Tone, Dynamics, Vocal, Space, Modulation, Character):
  - **Auto-Tune**: live pitch correction to a key and scale (or your own notes), with retune speed, humanize, amount and transpose, and a graph of your pitch and the corrected one.
  - **Voice Cleaner**: takes background noise and room reverb out of a voice (it learns the noise by itself, or hold *Learn noise*), with "What's removed" to hear the difference.
  - **Bus Compressor** (glue for a mix or group, with a gain-reduction history and a delta listen) and **Color EQ** (four EQ characters, saturation, auto-gain, draggable curve).
  - **De-esser, Limiter, Rotary** (spinning speaker), **Dub Delay** (tape echo that can run away), **Bit Crusher, Ring Mod, Sub Bass**.
- **RENASYNTH** gets a **mod matrix** (4 slots: LFOs, envelopes, velocity, note, mod wheel, aftertouch or random, to 15 destinations, with a live amount bar), a **second LFO**, and three filter types: **Ladder**, **Warm LP** and **Notch**. Three new sounds use them: Acid Ladder, Evolving Pad, Vibrato Lead (mod wheel adds the vibrato).
- **Multi Sampler**, a new instrument for real sampled instruments: zones, velocity layers, round robins, articulations (buttons or keyswitches) and release sounds. Load a folder and it maps the sounds by their names ("Violin A3 mf RR2", "Cis2", "Eb4", "pp", "ff", "RR1"), listens to them to fix libraries that number octaves differently, and puts each articulation on its own keyswitch. Also opens **SFZ** instruments, and reads **NCW** sample files, so a sample library you own can be played straight from its folder (pick the folder or its .nki). Nothing is copied.
- **Stereo Widener**: Phase Guard (eases the width back if the sound starts cancelling in mono) and Mono Check. **Kick Synth**: Hold, Tail Drive and Room, plus a one-click **Big Room** setting. **Vocoder**: a **Vintage** character (10 broad bands, voiced/unvoiced switching, ensemble).
- Value boxes under the knobs now take each panel's own colours.

## What's new in 0.12

- **Your Ableton Live sounds in the Library:** RENASOUND finds an installed Live's Core Library, Packs and User Library (also where Live's settings say they've been moved) and lists their samples under ABLETON LIVE, with a menu entry per pack. Nothing is copied: the sounds are used where they are, through your own Live licence.
- **One click plays a sound** in the Library (the arrow keys do too, as you move through the list).
- The Library scans in the background, so big sample collections don't freeze the app, and search also matches folder names.

## What's new in 0.11.1

- An instrument or effect always opens in its one window, which stays above RENASOUND (but not above other apps).
- Opening an instrument makes the keyboard play it, and the computer keyboard (musical typing) and shortcuts keep working while its window is in front.

## What's new in 0.11

- **RENASYNTH**, RENASOUND's own synth, on every instrument track: two oscillators (sine, triangle, saw, square, noise, each with a shape control), sub and noise, up to 7 unison voices with detune and stereo width, glide, a resonant filter (24 / 12 dB low-pass, high-pass, band-pass) with drive, key tracking and its own envelope, an amp envelope, and an LFO for pitch, filter, volume, shape or pan. Twelve starting sounds. Its panel draws everything live: the waveforms, the voices fanning out, the filter curve moving with the envelope, the envelopes (drag their points), the LFO and the output. Older projects keep their sound.
- **Click the instrument name** on a track to open its panel; the arrow picks another instrument.
- **Count-in** next to the metronome: 1 to 4 clicks, 1 bar or 2 bars before recording starts.
- **Mix down window:** song, artist, album, writers, producers and a cover picture (embedded in WAV, AIFF and FLAC); WAV, AIFF, FLAC or Ogg Vorbis; 16 / 24 / 32-bit float or 128 to 320 kbps; 44.1 to 96 kHz; a stereo mix or **stems** (a file per track, optionally with the full mix).

## What's new in 0.10.2

- Mac: the Update button's installer is sturdier (handles macOS running the app from a temporary copy, copies before swapping, opens the installer window if it can't replace the app) and logs to ~/Library/Logs/RENASOUND Update.log.

## What's new in 0.10.1

- **.renasound project files have their own icon** on Mac and Windows, and double-clicking one opens it in RENASOUND.
- The Update button shows the version you're running.

## What's new in 0.10: the timeline

- **Select clips** by clicking, Shift/Cmd-click to add, or drag a box on an empty part of the lanes (mouse or trackpad). The box also highlights that stretch of time.
- **Grab and move** every selected clip together, along the timeline or onto other tracks.
- **Trim from both sides:** drag either edge. Trimmed MIDI notes come back if you drag the edge out again.
- **Cut, copy, paste, duplicate, split, join into one clip, reverse, lock, rename** from the right-click menu or the keyboard (Cmd+X / C / V / D / J / R / L, S to split, arrows to nudge, Esc to deselect).
- **Snap** button and grid size next to the piano button; hold Alt to place freely.
- **L** loops the highlighted area (or the selected clips).
- **Recording shows as it happens:** MIDI notes and audio waveforms draw while you record.
- **Instrument tracks are named after their instrument** until you rename them.
- **Editors:** a ruler to move the playhead, and a play button that plays just that clip.

## What's new in 0.9.2

- The **Update** button now downloads from the public [renasound-releases](https://github.com/davacada/renasound-releases) repo, so it works while this code stays private. Install 0.9.2 by hand once; after that, Update does it for you.

## What's new in 0.9

- **New faceplates for the built-in effects**, each with its own look and live graphics:
  - **Compressor:** a VU needle for gain reduction, the dynamics curve with the live level riding on it, and gain reduction over time.
  - **Reverb:** a 3D room shaped by Size and Width, with walls that soften with Damping and wavefronts that start after the pre-delay.
  - **Delay:** every echo as a bar in time, left and right for ping-pong, getting duller with Tone.
  - **EQ:** draggable band points on the curve. **Tube EQ:** enamel panel, a glowing tube and a small curve screen.
  - **Noise Gate:** level against the threshold with an open / closed light. **Gater:** the step pattern with a playhead. **Phaser:** sweeping notches. **Chorus:** drifting voices.
- **Presets on every device** (built-in effects and instruments, and plugins): a preset bar with Save, Delete, Default and previous / next. Presets live in Music/RENASOUND/Presets.
- **Musical typing:** the piano button next to BPM lets the computer keyboard play the selected instrument (A to ; white keys, W E T Y U O P black keys, Z / X octave, C / V velocity).
- **An input on each channel:** audio tracks record from any input or stereo pair of your interface, and several armed tracks record at once; instrument tracks can listen to all MIDI or to one controller.

## What's new in 0.8

**Look:** "black sandstone": warm near-black with a fine stone grain, sand accents, and borderless buttons that only light up on hover or when switched on.

**Update button** (next to Audio setup): checks GitHub for a newer build at start-up; one click downloads it, installs it and restarts RENASOUND.

**Arrangement**
- **+ Audio, + Instrument, + Vocoder, + Sampler, + Master** above the tracks. + Vocoder adds a Vocoder track already listening to your vocal track; + Sampler adds a Sampler track ready to play; + Master shows the master track for master volume and master-effect automation.
- Every track has an **automation** icon between S and R.
- Click the **clock** to switch between bars.beats.16ths and minutes:seconds (the ruler follows).
- **Trackpad gestures** like Adobe's apps: pinch to zoom, two-finger swipe to scroll, Option/Cmd + scroll to zoom (add Shift in the editors for note height) - in the timeline, piano roll and pitch editor.

**Piano roll**
- Tools: **Select** (V: click / box-select, move, resize), **Edit** (E: drag up/down for velocity, edges for length), **Draw** (D: click to write, drag for length).
- **Right-click menu**: cut, copy, paste here, duplicate, delete, select all / none, quantize, transpose, velocity (set, softer, louder, humanize), length (double, halve, grid, legato), tool and grid. Keys: Cmd+A/C/X/V/D, Delete, arrows (Shift = octave).

**Sampler** (new instrument): drop any sound (file or Library) and play it across the keyboard. Keys / One-shot / Drum modes, 16 voices, draggable start/end, loop, ADSR, filter, velocity; starts with a built-in "Glass Keys" sound.

**RENASOUND Drums, redesigned and shapeable**: glowing pads coloured by family with waveform thumbnails, a screen that draws the selected pad's sound and shape. Every pad: Level, Tune, Pan, **Decay, Tone, Attack, Drive** (also on your own samples). Synthesised kits add **character** controls that rebuild the sound: Sweep / Click (kick, toms), Snappy / Body (snares), Snappy / Spread (clap), Ring / Metal (hats, cymbals).

## What's new in 0.7.1

- **Instrument picker on every instrument track**: the instrument's name sits under the track name; click it to choose a RENASOUND synth sound, a drum kit (including your own kits), Kick Synth, Vocoder or a plugin, or to open the instrument's window. **+ Instrument** asks which instrument the new track should play.
- **Your sample packs in the Library**: kit folders (e.g. a "Renasound kits" folder in Music, Documents or Documents/Music) appear in the Library automatically, and the folder menu lists each subfolder (Kicks, Congas, Shakers...) so you can browse by type. Drag any sound onto the timeline.

## What's new in 0.7: five new devices, each with its own faceplate, and your own drum kits

![The new devices](docs/devices.png)

Each device has its own look, in the spirit of its kind of gear (all original designs):

- **Punch** (effect, clean "lab" panel): transient shaper and HDR enhancer. **Attack** adds or softens snap, **Sustain** brings up or tucks the body, **HDR** lifts quiet detail without touching the peaks, **Crisp** adds top-end bite, with Gentle / Punchy / Smash modes, Mix and a live in/out/gain history. A soft ceiling stops boosted hits from clipping.
- **Stereo Widener** (effect, neon panel): Width (0-200%), **Spread** (a delayed copy of the middle added to the sides only, so it widens but cancels out completely in mono), **Bass Mono** keeps the lows centred, plus a goniometer and correlation meter.
- **Amp** (effect, amp head with tolex and a cream panel): Clean / Crunch / Lead channels (4x oversampled), Gain, Bass, Middle, Treble, Presence, Master, a noise Gate and cabinets (1x12 Open, 2x12 Combo, 4x12 Closed, or none).
- **Kick Synth** (instrument, neon pink): pitch-swept kick with Tune, Pitch, Sweep, Decay, Punch, Click, Click Tone, Drive and Level, an optional Key Track (C2 plays the Tune frequency), a live waveform and pitch view, and a Play button.
- **Vocoder** (instrument, wood-and-amber hardware look): 20 bands, 8-voice carrier synth. Put it on an instrument track, pick your vocal track as the **Modulator**, and play chords on the vocoder's track. Mute the vocal track if you only want the robot voice; the vocoder still hears it. Saw/Pulse, Ensemble, Noise, Formant shift, Attack, Release, Sibilance and Level, with band meters.

Instruments are in the instrument menu under **RENASOUND INSTRUMENTS**; effects are in **+ Add effect**.

**Your own drum kits.** RENASOUND Drums now reads kit files (`.rskit`), small XML files that name a sample for each pad (relative to the kit file) with its level, tune and pan. Kits appear under **YOUR KITS** in the kit menu and as **Drums: <kit>** in the instrument menu. RENASOUND looks in `Music/RENASOUND Kits`, `Documents/RENASOUND Kits` and any folder you add with **Add kits folder...** in the kit menu. Samples stay where they are and are never copied into RENASOUND, so sample packs whose licence forbids including them in software can still be used in your music.

```xml
<RENASOUND_KIT name="Tribal">
  <PAD note="36" file="ProducerSpot-Tribal-Drums/Kicks/Tribal-Kick-73.wav" level="0" tune="0" pan="0"/>
  ...
</RENASOUND_KIT>
```

Under the hood: tracks can now listen to other tracks (sidechain routing), the engine orders tracks so the source runs first, and the choice is saved with the project.

## What's new in 0.6: Dynamic EQ and Tube EQ

Two studio EQs join the effect list (**+ Add effect**):

**Dynamic EQ** (in the style of a 6-band dynamic EQ like Waves F6). Six bands — each a low shelf, bell or high shelf — plus low cut, high cut and output, drawn over a live spectrum analyser.

- drag a numbered point to set its frequency and gain, scroll over it for Q, double-click to switch it off
- turn on **Dynamic** for a band and it reacts to the level in its own frequency range: above the **Threshold** it moves by up to its **Range** (negative = cut when loud, e.g. taming harsh "s" sounds or a boomy note; positive = boost when loud), with its own **Attack** and **Release**. The shaded area shows how far a band can move, and the line shows where it is right now
- the band panel shows the band's live level while you set the threshold

**Tube EQ** (in the spirit of the classic passive tube EQs like the Pultec EQP-1A). Stepped **Low Freq** (20/30/60/100 Hz) with separate **Low Boost** and **Low Atten** — turn both up for the famous tight-low-end trick: a bump at the bottom and a dip just above it. **High Freq** (3k–16k) bell with **Bandwidth**, a **High Atten** shelf (5k/10k/20k), and a **Tube Drive** stage (oversampled) that adds warmth and mostly 2nd-harmonic colour on loud parts while leaving quiet material at unity.

Every knob on both can be automated.

## What's new in 0.5: pan, automation, drums, Ableton Live sets

**Pan knobs** on every track header and mixer strip. Drag up/down, double-click to centre; the arc fills from the middle so you can see at a glance which side a track sits on.

**Automation, Mixcraft-style.** Click the **A** button on a track (or right-click the header > *Add automation lane...*) and pick what to automate: Volume, Pan, any knob of the track's instrument, or any knob of any effect on the track (built-in or VST/AU). Lanes open under the track:

- click to add a point (it snaps to the grid; hold Shift for free placement), drag points to move them
- double-click, Alt-click or right-click a point to delete it
- the lane header shows the parameter, its current value, **Clear** and **x** (remove lane); **A** shows/hides all lanes
- while playing, the faders, pan knobs and effect knobs follow the automation; it's saved with the project, included in undo, and used in mixdowns

**RENASOUND Drums**, a built-in drum machine. Pick it from the instrument menu (*RENASOUND DRUMS* section) on any instrument track. Five synthesised kits — **808, 909, Trap, Lo-Fi, House** — with 16 pads on General MIDI drum notes (kick C2/36, snare D2/38, clap, rim, closed/open hats that choke each other, three toms, crash, ride, cowbell, tambourine, shaker, clave, second snare), so any GM drum MIDI file plays correctly. In the pad window:

- click a pad to hear it; drop any audio file onto a pad to replace that sound
- **Load sample folder...** builds a kit from a folder of one-shots (it matches names like kick, snare, hat, clap...)
- per-pad Level, Tune and Pan, plus Kit Volume — all of them automatable
- the piano roll shows pad names on the keys for drum tracks

Drum tracks in imported Mixcraft and Ableton projects come in on RENASOUND Drums automatically.

**Ableton Live sets (.als)** open with *File > Open*, *File > Import Ableton Live or Mixcraft project...*, or by dragging onto the timeline (Live 9 to 12). It brings across the tempo, audio and MIDI tracks with names, volume, pan and on/off, arrangement clips with their positions, loops and trims, every MIDI note, track volume/pan automation, and — if the arrangement is empty — the Session view's scenes laid out one after another. Drum Racks and Impulse become RENASOUND Drums (Impulse slots are remapped to GM notes). Live's own instruments and effects can't come across, and warped audio plays at its original speed because RENASOUND doesn't time-stretch yet; missing samples can be located the same way as for Mixcraft.

## What's new in 0.4: open Mixcraft projects

**File > Open** (or **File > Import Mixcraft project...**, or just drag the file onto the timeline) opens Mixcraft **.mx9 / .mx10** projects, and probably neighbouring versions too. Mixcraft's format is undocumented, so this was worked out from real projects. It brings across:

- the tempo, every audio and MIDI track with its name, volume, pan and mute
- audio clips in the right places with their trims, and crossfades where clips overlap
- MIDI clips with all their notes (looped clips are unrolled)

Mixcraft's built-in instruments and effects only exist inside Mixcraft, so instrument tracks get a matching RENASOUND synth sound (swap it for any plugin), and automation isn't copied. If audio files aren't next to the project, RENASOUND lists them and lets you point to the folder that has them (it searches subfolders). Save afterwards to keep it as a .renasound project.

## What's new in 0.3: pitch editing

Double-click any audio clip of a single voice or instrument (vocals, sax, bass...) and the **Editor** tab shows its notes as blobs, Melodyne-style. RENASOUND finds the notes by itself the first time (a few seconds in the background).

- **Drag a note** up or down: it lands exactly on a semitone (hold **Alt** to move it freely). A faint outline shows where it was sung.
- **Double-click a note** to put it right on the nearest note of the scale.
- **Snap to scale** fixes the selected notes (or all of them) in one click. Pick the song's **key** and **Major / Minor / Chromatic** first.
- **PITCH** slider: pull notes partway toward the scale (0-100%) for a natural result.
- **DRIFT** slider: flatten the wobble inside each note (100% = dead straight, the "auto-tune" sound).
- **Cmd/Ctrl-click** a note to split it where two notes were joined. **Shift-click** or drag a box to select several; **Up / Down** arrows move selected notes a semitone (Shift: an octave). **Reset** removes the edits; **A/B** lets you compare with the original.
- The white line inside each blob is the pitch you'll hear after your edits.
- The new audio is made in the background with PSOLA re-synthesis, which keeps the voice sounding like itself. Edits are saved in the project and work with undo.

Works best on clean, dry, single-voice recordings. Chords, backing vocals in the same clip and very noisy takes won't be split into notes properly.

## What's new in 0.2

- **Effects on every track and on the master bus, right on the mixer's channel strips.** Each strip lists its effects: click **+** to add one, click an effect's name to open its controls, click its light to bypass it, drag it up or down to change the order, and hover + click **x** (or right-click) to remove it. Instrument tracks show their instrument at the top of the strip: click it to open it, or the arrow to change it. The same effect list also sits on every track header in the timeline, next to M / S / R, and works the same way.
  - **EQ**: low cut, low shelf, mid bell, high shelf, high cut, with a live response curve
  - **Compressor**: threshold, ratio, attack, release, makeup, mix, with a gain-reduction meter
  - **Reverb**: size, damping, width, pre-delay, low cut, mix
  - **Delay**: tempo-synced (1/4, 1/8, dotted, triplet...) or free time, feedback, tone, ping-pong
  - **Noise Gate** and **Gater** (rhythmic, tempo-synced volume chopping with patterns)
  - **Phaser** and **Chorus**
- **Third-party plugins**: VST3 on Mac and Windows, plus Audio Units on Mac. Open **File > Plugins** (or *Scan for plugins...* in any add menu), press **Scan / options...** and choose your plugin format to scan. Plugins then show up next to the built-in effects, grouped by maker. Plugin windows open inside the channel window.
- **Plugin instruments**: click the arrow next to an instrument track's sound on its mixer strip to swap the built-in synth for any VST3 / AU instrument.
- Effects and plugin settings are saved in the project and survive undo / redo. Tempo-synced effects and plugins follow RENASOUND's tempo and transport.
- New RENASOUND logo and app icon.

## What's in version 0.1

- **Multitrack timeline**: audio and instrument tracks; drag clips to move them (even between tracks), drag a clip's right edge to trim it, right-click for split / duplicate / delete. Waveforms and note previews are drawn on the clips.
- **Recording**: arm a track (**R**) and press record. Audio tracks record from your mic or audio interface; instrument tracks record what you play on a MIDI keyboard, the on-screen piano or your computer keyboard. Pressing record with nothing armed arms the selected track for you, like Mixcraft.
- **Instruments**: a built-in synth with 7 sounds (Saw Lead, Soft Pad, Pluck, Bass, E-Piano, Square Keys, Sub Bass). Double-click an instrument lane to create a MIDI clip and edit it in the **piano roll** (click to add notes, drag to move / resize, right-click or double-click to delete, Quantize).
- **Mixer**: volume fader, pan, mute, solo and stereo meters per track, plus a master strip with a soft clipper so overs don't crackle.
- **Library**: every take you record is saved to `Music/Renasound/Recordings` and shows up here automatically. Add your own folders of loops and samples too. Double-click to preview, drag onto the timeline to use.
- **Transport**: play / pause, stop (press twice to go back to the start), loop (shift-drag in the ruler to set the region), metronome, tempo.
- Undo / redo, save / open `.renasound` projects, import WAV / AIFF / FLAC / MP3, **Mix down** to a WAV file.

### Shortcuts (Cmd on Mac, Ctrl on Windows)

| Key | Action | Key | Action |
|---|---|---|---|
| Space | Play / pause | R | Record |
| Home / Enter | Back to start | L | Loop on/off |
| C | Metronome | S | Split clip at playhead |
| Delete | Delete clip | Cmd+D | Duplicate clip |
| Cmd+Z / Cmd+Shift+Z | Undo / redo | Cmd+T / Cmd+Shift+T | Add audio / instrument track |
| Cmd+I | Import audio | Cmd+E | Mix down |
| Cmd + mouse wheel | Zoom | Cmd+1 / 2 / 3 | Editor / Mixer / Library |
| Cmd+F | Add effect to selected track | Cmd+Shift+F | Add effect to master |
| Cmd+Shift+P | Plugin manager | | |

Click the on-screen piano first to play it with your computer keys (A W S E D F T G Y H U J K).

## Getting the app

### Easiest: let GitHub build it for you

1. Put this folder in a new GitHub repository and push it.
2. Open the repo's **Actions** tab. The *Build* workflow compiles the Mac and Windows versions (about 10 minutes).
3. Download **Renasound-macOS** or **Renasound-Windows** from the finished run.

The Mac app isn't signed by Apple yet, so the first time, macOS may refuse to open it. Fix it once in Terminal:

```
xattr -cr /Applications/RENASOUND.app
```

### Build it yourself on a Mac

Install Xcode from the App Store and CMake (`brew install cmake`), then in this folder:

```
cmake -B build -G Xcode
cmake --build build --config Release
open build/Renasound_artefacts/Release/RENASOUND.app
```

To work on the code in Xcode, open `build/Renasound.xcodeproj`. The first configure downloads JUCE automatically.

### Build it yourself on Windows

Install Visual Studio 2022 (with "Desktop development with C++") and CMake, then:

```
cmake -B build
cmake --build build --config Release
build\Renasound_artefacts\Release\RENASOUND.exe
```

Or open `build\Renasound.sln` in Visual Studio. For low-latency recording on Windows, pick an ASIO driver for your interface in **Audio setup** (ASIO needs Steinberg's ASIO SDK enabled in the build; WASAPI works out of the box).

## Project layout

```
Source/
  Main.cpp            app + window + menu bar
  MainComponent.*     transport bar, layout, commands, file handling
  Model.*             project data: tracks, clips, notes, undo, save/load
  AudioEngine.*       playback, recording, metronome, preview, mixdown, plugin hosting
  Effects.*           the built-in effects and their knob editor
  StudioEq.cpp        Dynamic EQ (with its own editor and analyser) and Tube EQ
  Devices.*           Punch, Stereo Widener, Amp, Kick Synth, Vocoder, Sampler and their faceplates
  Faceplates.cpp      the faceplates of the original effects (EQ, compressor, reverb ...)
  Fx2.cpp             Auto-Tune, Bus Compressor, Color EQ, Voice Cleaner
  Fx3.cpp             Rotary, De-esser, Bit Crusher, Dub Delay, Limiter, Ring Mod, Sub Bass
  Fx4.cpp             Multiband Compressor, Shimmer Reverb, Tuner, Spectrum Analyser, Vocal Remover
  Keys.cpp            Organ, Electric Piano, Acid Bass
  ReleasePool.h       frees replaced samples and instruments away from the audio thread
  SoundMatch.*        picks the closest sound for imported tracks (plugins, names, General MIDI, notes)
  MidiImport.*        reads MIDI files
  AudioFit.*          tempo and key detection, time-stretch and pitch-shift to fit audio to the song
  Score.*             sheet music: rhythm, spelling, beaming, page layout; draws on screen and into PDF
  UI/ScoreView.*      the Score view in the editor and printing
  SynthFx.cpp         RENASYNTH: oscillators, filters, envelopes, 2 LFOs, mod matrix, its panel
  MultiSampler.*      the Multi Sampler: name mapping, SFZ, SoundFont (SF2), zones / layers / round robins, its panel
  NcwReader.h         reads NCW sample files
  Export.*            mixdown files: WAV / AIFF / FLAC / Ogg, tags and cover art
  DspHelpers.h        biquad filters and parameter helpers
  Pitch.*             note detection (YIN), PSOLA pitch shifting, background service
  MixcraftImport.*    reads Mixcraft .mx projects
  AbletonImport.*     reads Ableton Live .als sets
  Drums.*             RENASOUND Drums: synthesised kits, pads, pad editor
  Synth.h             the built-in synth and its presets
  UI/                 timeline, piano roll, mixer, effect slots (InsertList, shared by headers and strips), library, device windows, pitch editor, theme
Resources/            logo and app icon
Tests/RenderTest.cpp  headless test (cmake -DRENASOUND_TESTS=ON)
```

## Ideas for next versions

Plugin delay compensation · effect presets · sends / aux buses · loop tempo-stretching · recording latency compensation · bundled open-source instruments · step sequencer for the drum machine.

Known limits: plugins load on the main thread (big ones can take a second), AUv3-only plugins aren't supported yet, and plugin latency isn't compensated.

## License note

RENASOUND is built on [JUCE](https://juce.com), which is free under the AGPLv3 (your source must stay open if you distribute the app) or under JUCE's commercial licence (see juce.com for its tiers). Check which fits before you sell or publish it.
