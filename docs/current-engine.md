# Atomsphere current engine specification

Implementation snapshot for technical and musical review, 13 December 2026. This describes the Windows VST3 and the C++ engine in the current workspace, including Musical Director, Journey shapes, thematic returns and ensemble expression. The [original product design](spec.md), [rhythm design](drum-bass.md), and [Conductor design](midi-control.md) include proposals beyond this snapshot.

## 1. Engine model

Atomsphere generates ambient MIDI. The plug-in follows REAPER’s transport and tempo and sends notes and controllers to instruments on other tracks. A typical project routes each Orbital’s source channel to channel 1 of a separate instrument. The plug-in’s audio buffer is silent. Incoming MIDI goes to optional performance controls and is consumed by the plug-in. Harmony comes from Atomsphere’s own generator.

```mermaid
flowchart LR
    A[Preset, key, scale, Tension, Gravity] --> B[Shared chord progression]
    B --> C[Prepared Orbital parts]
    D[Style and take] --> C
    C --> E[Playback filters and note scheduling]
    F[Host position, macros, slot settings, Journey] --> E
    G[Conductor notes and CCs] --> F
    E --> H[Generated MIDI to instruments]
    E --> I[Retrospective MIDI capture]
```

Factory scores share an immutable bank of 512 bars per harmony configuration. Harmonic arc uses a separately prepared score sized to the duration and starting tempo. Its musical grid is 480 ticks per quarter note and four beats per bar. REAPER’s meter is recorded in MIDI capture, while generation bars and Conductor’s bar and phrase quantisation use the engine’s four-beat grid. Endless playback indexes the score modulo its length. Journey applies a separate form over elapsed seconds. Changing the Journey shape does not change the number of bars in the score. [Score and host integration](../src/plugin/PluginProcessor.cpp) · [Timing and note data](../src/core/Ensemble.h)

## 2. Harmony and seeds

- Each preset supplies a tonal centre, scale, harmonic seed, Tension and Gravity. The eight factory presets are Dorian Drift (D Dorian), Lydian Glass (C Lydian), Minor Stillness (A natural minor), Afterglow (E-flat major), Estuary (G Mixolydian), Nightfall (F-sharp natural minor), High Cloud (B-flat Lydian), and Umbra (E Phrygian). Preset selection, root and scale are independent. Explicit root and scale overrides carry across preset changes.
- The harmony engine builds a catalogue of chord shapes and valid voicings for the scale and register. Factory settings use strict scale membership and four Foundation voices in MIDI range 48–72. The first chord favours the tonic when a suitable voicing exists. Subsequent seeded draws weigh chord family, root motion, tonal attraction, target tension, repeat history, and voice leading. The renderer keeps common tones held across chord changes and staggers new voices.
- The default chord duration draw is biased towards four bars, with six- and eight-bar options. An existing chord can extend into the next segment. Tension changes the target used in chord weighting, with an additional repeating 64-bar tension contour. Gravity biases chord roots and tonic returns. Neither changes the selected scale or forces a particular chord.
- **Cycle** defaults to Free. The other modes write 2, 4 or 8 chord slots with four bars per slot unless the CLI sets a fixed chord duration. Each pass reuses the voicings. Evolution bands beginning at 25, 50 and 75 replace one slot after 4, 3 or 2 passes respectively, working backwards from the ending while preserving the first chord. Lower values keep the progression fixed. Substitutions check both neighbours and can be skipped if the register is too constrained. Auto chooses a seeded length and changes length every third scheduled substitution, keeping the first chord. Harmonic arc restarts the opening pattern at Resolution and finishes on the opening chord. The plug-in only includes the Evolution band in the prepared harmony key when a cycle is active. CLI commands accept `--cycle free|2|4|8|auto` and `--evolution 0..100`.
- The preset’s **harmonic seed** and bank take determine the written parts. The **Genesis seed** controls Genesis choices and Journey’s repeatable event selection. Rolling the Genesis seed does not directly write a new harmonic progression. A take change preserves shared harmony. The CLI can explicitly choose its seed when generating MIDI.
- Tension and Gravity are live 0–100 controls with a preset-following state. In the VST3, explicit harmony settings trigger background score preparation. With preset, root and scale held steady, the current score continues until the replacement is ready at a bar boundary. The switch uses the current play position. Changing preset, root or scale can briefly wait for a custom score. Offline rendering waits for requested score preparation.

[Harmony selection and voice leading](../src/core/Harmony.cpp) · [Presets and deterministic parts](../src/core/Ensemble.cpp) · [Custom score worker and playback switching](../src/plugin/PluginProcessor.cpp)

## 3. Orbitals and musical parts

Eight slots can each run any generator, and a generator can be used in more than one slot. The first six slots start enabled. Bass and Drums are optional and start disabled. Each slot has its own enable, solo, MIDI channel, density, octave, velocity trim, lock, variation state, and outbound CC lane. Ranges below are MIDI pitches before octave offsets or drum remapping.

| Default slot and channel | Generator | Range | Current musical behaviour |
| --- | --- | --- | --- |
| 1 | Foundation | 48–72 | Sustained voicings with common tones held across chord changes. Original, Looser and Loosest change timing and velocity while preserving the progression. |
| 2 | Drone | 36–55 | Long tonic pedals, occasional fifths where the scale permits, and an optional octave reinforcement. Original and two seeded alternates. |
| 3 | Particles | 72–96 | Sparse high notes. The pitch draw favours chord tones, avoids immediate pitch repeats, and skips candidates near the Motif in the same prepared score. Selected later notes can shift an octave under Evolution. Original and two seeded alternates. |
| 4 | Motif | 60–84 | Recurring melodic phrases adapted to the chord and scale. Classic, Short phrases, Long phrases, and Call and response. Each style has three takes. |
| 5 | Pulse | 48–67 | Short chord-tone accents. Classic moves among straight, triplet and dotted grids with gaps. Straight, Triplet and Syncopated use authored onset patterns with three takes each and recurring two-bar lulls. |
| 6 | Ethereal | 72–96 | Infrequent high sustains and occasional dyads. It prefers pitch classes shared across the chords a note will span when such pitches exist. Original and two seeded alternates. |
| 7 | Bass | 28–43 | Monophonic roots, pedals, figures, octave moves and occasional approaches to the next chord. Dub, Trip-hop and Progressive define distinct onset and articulation patterns. |
| 8 | Drums | 0–127 | Factory grooves on a remappable General MIDI kit, or a user-imported MIDI template. |

**Pulse Spin** is an opt-in per-slot switch (CLI `--spin`). The three takes cycle through 5, 3 and 7 scale-constrained notes without following chord roots or resetting at bar lines. The Classic, Straight, Triplet and Syncopated grids use eighths, quarters, quarter-note triplets and 3+3+2 eighths respectively. At Evolution 60 and above the second note can change every eighth repeat. Each step has its own recurring Density threshold. Journey uses the Pulse envelope against those thresholds. Spin leaves Bass and Drum colour hits alone so a continuous pattern cannot suppress them on every beat. The score restarts its sequence when playback wraps.

**Motif identity.** Classic chooses one four-note contour for the take. It reanchors it to the current chord on each return, using chord tones for the opening and ending and scale-constrained inner notes. A later phrase can switch one inner pitch when Evolution reaches that note’s threshold. Classic thresholds range from 18 to 74, and slight inner-note timing shifts are built into the score. Named styles use three notes for Short phrases, six over most of a bar for Long phrases, and two groups of three with a lower answering register for Call and response. Each take picks a contour and timing offset. Evolution at 55 can change one inner pitch on later phrases in the named styles.

**Regenerate and Lock variation.** Regenerate cycles the selected part. For Motif and Pulse, it changes the take inside the selected style. Classic retains the original variations for existing projects. For Bass it cycles the three styles, and for factory Drums it advances the groove. A loaded drum template takes precedence over the factory groove. Lock protects a slot against regeneration and Genesis, bypasses Journey’s density and velocity shaping for that slot, and skips the live rhythm collision rule described below. Global Energy, Space, and Evolution still apply. Locked slots release at the Journey end.

**Coordination.** The classic ensemble is built in dependency order. Classic Particles, Pulse and Ethereal check nearby Classic Motif onsets during preparation. These relationships are baked into each classic ensemble take. The renderer can mix takes, and the named Motif styles are prepared independently, so changing the playing Motif does not recalculate those reserved gaps. Runtime rhythm spacing checks the selected Pulse part. [Generators and styles](../src/core/Ensemble.cpp) · [Routes and MIDI ranges](../src/core/Ensemble.h) · [Runtime score selection](../src/plugin/PluginProcessor.cpp)

## 4. Rhythm section and MIDI grooves

**Bass and Drums share a seeded phrase structure.** This gives related statements, answers and breakdowns, with some shared kick and bass accents and some independent attacks. Bass follows the chord timeline and can anticipate upcoming changes. Factory drums organise hits as anchors, figures, colour or fills. Pattern-specific swing and small timing and velocity offsets provide feel. Regular closed, pedal and open hats establish subdivisions, with an accented open hat and gaps in breakdowns. Factory hat subdivisions have Density thresholds so lowering Density can move from sixteenths to eighths or quarters. Four on the Floor preserves the quarter-note kick in Endless at full density.

The ten factory grooves are Sparse, Half-time, Syncopated, Four on the Floor, Trip-hop, Broken Beat, Lazy Shuffle, Dub Ambient, After Hours, and Progressive Ambient. Rhythm presets apply a pair of Bass and Drums choices. Submerged uses Dub and Dub Ambient, After Hours uses Trip-hop bass and the After Hours drum groove, and Emergence uses Progressive bass and Progressive Ambient drums and enables Journey. Individual drum voices can be mapped to another MIDI note or muted.

**Offbeat and Rolling** use the quarter-note grid and pair with Four on the Floor (CLI `--rhythm offbeat` or `--rhythm rolling`). Offbeat follows the chord root at tick 240 of each 480-tick beat. Rolling repeats the tonic at ticks 120, 240 and 360 with the strongest accent at 240. Density thresholds apply even with Steady groove off. The two styles skip extra pickups and legato so the next kick stays clear. Steady groove adds the longer breakdown hold. The per-slot Beat bass parameter overrides Bass style without changing its automation range. Genesis now selects from seven bass styles, so regenerating with an older seed can produce a different bass line.

**Steady groove** is opt-in via the shared switch in Bass and Drums settings or CLI `--steady-groove` with `--rhythm`. For each 128-bar block the seed chooses a shared reduction at bar 64, 96 or 128. The preceding half-bar softens and sheds detail. Bass holds the anchor and the crash follows the reduction. Other eight-bar endings retain their fills. Once per four-bar phrase at most, bass can extend to the next different pitch across a gap of up to three sixteenths. Expression can shorten the connection. Density preserves anchors and timekeepers from 1%. Bass figures enter by written step, drum figures by voice and step, and hat subdivisions in pairs half a bar apart. New steps in Steady groove and Spin fade from half to full velocity over 14 Density points. Decorative gates, rhythm Journey shaping and imported drum templates retain their existing rules.

**Imported drum templates.** Import accepts Standard MIDI File Type 0 or 1 with a PPQ timebase, up to eight 4/4 bars, 256 KiB, and 16 simultaneous notes. It prefers GM channel 10, then tracks named Drums or Percussion, then a single-channel loop. Note times are converted to the engine’s 480 PPQ grid and the loop is rounded up to a whole bar. Relative timing, pitches and base velocities are retained subject to that conversion and overlap cleanup. Playback takes its tempo from the host. Known kit pitches follow the current kit map, while other pitches pass through. A kick or the first hit in the bar acts as the anchor. Softer strokes and other colour hits can be gated by macros and Journey. At Evolution 70 or higher, one eligible quiet ending hit may drop out every fourth repeat. [Factory rhythm and spacing](../src/core/GrooveEngine.cpp) · [MIDI import](../src/core/DrumTemplate.cpp) · [Loop limits](../src/core/DrumTemplate.h)

## 5. Playback controls and interaction

| Control | What it changes |
| --- | --- |
| Energy, default 55 | Passes notes that meet their minimum Energy. Raises built-in drum velocity, with stronger changes on main hits than ghost notes. |
| Space, default 25 | Suppresses notes or phrases above their maximum Space. From 40, it can also make unlocked Bass or factory Drum colour hits yield to a nearby eligible Pulse onset. Imported drum hits bypass that spacing check. |
| Evolution, default 50 | Selects prepared pitch alternatives and can admit fills or suppress an imported repeat detail. It does not continuously compose a new theme. |
| Tension and Gravity | Rebuild the shared harmony and its dependent parts as described above. Each follows the preset until overridden. |
| Orbital Density, default 100 | Passes a stable fraction of the part’s eligible notes, using a hash keyed by slot and event. Motif gates whole phrases together. Factory hats use explicit subdivision thresholds. Density 100 passes this stage and does not create more events or bypass other gates. |
| Velocity trim and octave | Offset note velocity and register. Drums use the kit mapping in place of the pitched octave offset. |

On a note onset, the renderer evaluates macro eligibility and alternate pitch, rhythm spacing, slot density and Journey, and then emits a note with its velocity trims. This means an eligible scheduled note can be lost at several gates. Energy and Space are independent, and high values on both can leave a sparse arrangement with stronger surviving built-in drums. A gate generally affects an onset. Existing held notes follow their scheduled release or the renderer’s stop, restart, mute or tail logic.

The scheduler merges slot events in sample order and handles releases before simultaneous attacks. It tracks shared ownership of MIDI channel and pitch so muting one owner does not cut a note held by another. Transport jumps and certain changes chase already-sounding pitched material. Drum hits wait for their next scheduled onset. Outbound per-slot CC is host-beat synced, with triangle, sine, rising saw, falling saw and square waveforms. When active slots address the same channel and CC, the lowest active slot wins. [Macro and velocity rules](../src/core/Ensemble.cpp) · [Renderer](../src/plugin/PluginProcessor.cpp) · [CC waveforms](../src/core/Modulation.h)

## 6. Journey form

Journey is a timed performance of the current score. Its duration is 1–60 minutes, with a default of 15. It normally follows host time from project zero. Conductor can restart the form from the current play position. Seeking uses the host position. At 15 minutes, the phase boundaries are as follows.

| Phase | Progress | Time in a 15-minute Journey | Behaviour |
| --- | --- | --- | --- |
| Opening | 0–15% | 0:00–2:15 | Foundation and Drone form the bed. Other pitched parts emerge slowly. Bass has occasional anchors from 9%. Drums hold back. |
| Emergence | 15–36% | 2:15–5:24 | More pitched events pass the curve. Bass and drums introduce main figures after their entry thresholds. |
| Expansion | 36–65% | 5:24–9:45 | Pitched layers approach their highest Journey allowance around 54% progress. Bass and Drums allow all scheduled roles, subject to the other gates. |
| Resolution | 65–84% | 9:45–12:36 | Pitched layers thin. Bass and Drums retain anchors and figures and briefly keep some colour. |
| Dissolution | 84–100% | 12:36–15:00 | Decorative notes fade out. Rhythm drops to occasional anchors. The final tail staggers Foundation and Drone releases. |

For pitched layers, Journey uses a smooth curve and a reproducible draw for each event. Classic Motif’s candidate gaps are 4, 5, 6, 8, 10 or 12 four-beat bars. Short phrases uses 3–6 bars. Long phrases and Call and response use 6–9. Ethereal tries an entrance every 9–18 bars, can yield to Classic Motif during score preparation, and often sustains for 2–8 bars. The ordinary Journey gate can skip available phrases. A thematic return has a separate opportunity to use a reserved rhythm. Bass and Drums use role-based phase rules in place of the generic Journey gate. Imported drum hits receive no Journey velocity trim.

**Shape.** Classic retains the original activity curves. Waves, Slow Bloom, Ebb and Flow and Stillness change the relative motion of melodic and rhythmic parts while keeping the five phase boundaries fixed. The editor draws the same Motif and Pulse curves used for performance. Rhythm troughs reduce the kit to selected pulses and anchors. [Shape functions](../src/core/JourneyForm.h)

**Memory.** With Director, Thematic Motif, Journey and Harmonic arc enabled, scores of at least 32 bars can reserve a short return. The processor tracks three audible attacks from one phrase per unlocked Motif slot. A prepared midpoint gesture can quote the first interval if the following note is within five semitones. At Resolution the opening and landing fit the current harmony. A transport seek projects the opening from up to 256 candidate notes using the current gates. Live edits before that seek are unavailable. [Preparation](../src/core/Ensemble.cpp) · [Playback and reconstruction](../src/core/Foreground.h)

**Expression.** The Director uses the enabled dynamics, articulation, Swell and pressure ranges to support the part in focus. The manual CC lane retains its waveform and limits. A manual CC11 assignment suppresses automatic Swell, and shared channels suppress both automatic Swell and pressure. Drums have independent timing, accent and touch settings. [Expression](../src/core/Expression.h) · [Ensemble adjustments](../src/core/EnsembleExpression.h)

The normal tail begins `clamp(8% of duration, 2 s, 16 s)` before the end. At 15 minutes this is the last 16 seconds. Unlocked slots stop starting notes in the tail. Sustained bed voices finish in stages, then MIDI generation stops while the host transport can continue. [Journey curve, role gates and release rules](../src/core/Journey.h) · [Transport and tail scheduling](../src/plugin/PluginProcessor.cpp)

### Reproducible sparsity example

The table is an engine simulation at 64 BPM for 15 minutes, using Lydian Glass with a D root override, Genesis seed 84291, take 1, Density 100, default slot assignments, and unlocked parts. It counts accepted **entrance bars** and the longest gap between sounding notes inside Expansion. It does not measure a particular REAPER project or an instrument’s audible release tail.

| Energy / Space / Evolution | Classic Motif | Short phrases | Ethereal |
| --- | --- | --- | --- |
| 55 / 25 / 50 | 14 total, 6 in Expansion, 59 s gap | 22 total, 13 in Expansion, 44 s gap | 4 total, 3 in Expansion, 130 s gap |
| 71 / 45 / 45 | 14 total, 5 in Expansion, 79 s gap | 24 total, 14 in Expansion, 32 s gap | 7 total, 4 in Expansion, 66 s gap |

## 7. Performance commands and saved state

**Genesis** deterministically chooses variations or takes, density and velocity trim for enabled, unlocked Orbitals. Its shared draws set Energy to 42–66, Space to 22–50, and Evolution to 30–68. An enabled, locked slot protects these three shared macros from Genesis. Genesis uses the chosen palette, keeps routing and explicit harmony settings, and leaves named Motif and Pulse styles selected while choosing their takes. Imported drum templates stay selected. [Genesis rules](../src/core/Genesis.h) · [Slot application](../src/plugin/OrbitalEditor.cpp)

**Conductor** is disabled by default and defaults to MIDI input channel 16 when enabled. Omni accepts all channels. MIDI Learn listens for Note On and CC, surfaces a channel mismatch, and offers to switch the input channel. A profile has up to 64 assignments. Behaviours include triggers, toggles, holds, absolute or velocity-scaled values, steps, and ramps. CC ranges, inversion and pickup are available. Commands can run immediately or at the next beat, four-beat bar, four-bar phrase, chord, or Journey phase. Quantised input needs playback and an available boundary. Stops and transport jumps clear queued work and holds. Panic releases held notes. Momentary controls also time out after 30 seconds.

Targets include Energy, Space, Evolution, Tension, Gravity, Generate, Journey, Genesis seed, and supported per-slot controls such as enable, solo, lock, density, velocity, variation and drum groove/style. Motif and Pulse **Variation** selects the take. Their style selectors are automatable plug-in parameters. Build, Breakdown, Bloom and Dissolve ramp shared macros and selected unlocked parts. Later manual or host automation changes can take authority over MIDI-controlled values. [Target registry](../src/core/Conductor.h) · [Scheduling and mapping behaviour](../src/core/Conductor.cpp) · [Host mirroring](../src/plugin/ConductorParameters.h)

The factory **Keyboard** profile assigns notes 60–67 to Orbital toggles. Notes 68–71 cue Build, Breakdown, Bloom and Dissolve. Notes 72–76 select Panic, Genesis, Regenerate unlocked, Restart Journey and Mark MIDI capture. **Pads** follows the same sequence from note 36. Both use CC 1, 11 and 74 for Energy, Space and Evolution respectively. Tension and Gravity can be learned. [Factory profiles](../src/plugin/ConductorState.cpp)

**Persistence and export.** REAPER project state includes parameters, imported templates, and the active Conductor profile. A `.atomsphere` Universe stores musical configuration and templates. It leaves the current project’s Conductor setup in place. Older state restores the original variations through Classic and follows preset Tension and Gravity when their fields are absent. Retrospective capture stores recent emitted playback in a bounded session-local buffer. Type 1 MIDI export includes separate Orbital tracks, tempo, meter, controllers and capture markers. It represents what the plug-in sent, including live changes. The standalone CLI exports a prepared Foundation or ensemble score and can simulate a Journey without a host. It accepts named Motif and Pulse styles, Journey shape, Director and Natural expression. The separate per-user Universe library holds recent and favourite paths. [Universe format](../src/plugin/UniverseFiles.h) · [Capture and export](../src/core/MidiFile.cpp) · [CLI](../src/cli/Main.cpp)

## 8. Current limits and review questions

Thematic memory covers a short phrase within the current performance. The engine has no cross-project musical memory or automatic sequence of saved Universes. Incoming MIDI controls the performance. It supplies neither held-key harmony nor a live melody line.

For a design review, the following questions connect the implementation to the current musical concern.

1. How should the engine distinguish **phrase frequency** from **note density**? Consider whether an Orbital’s 100% Density should admit existing material or target a useful rate of new phrases.
2. What range of entrance counts and silent gaps should Motif, Ethereal and Pulse aim for in the middle of a 15-minute Journey? Compare phase-specific median and longest gaps, and include time actually sounding for sustained parts.
3. How much of a musical identity should a take keep as chords and phases change? Consider which changes belong to style, take, Evolution, or eventual Memory.
4. Which interactions should depend on the parts actually playing? The current classic score reserves some gaps for its own Classic Motif, even if another take or style is selected or Motif is muted.
5. Can a proposed change preserve seeded replay, old project choices, and safe transport and note cleanup? Identify any score preparation or playback cost it introduces.

Use matched-seed comparisons for musical changes. Compare at least Endless and a 15-minute Journey, with macro settings and Orbital locks recorded. Inspect per-Orbital MIDI alongside the combined arrangement so a fuller ensemble does not hide an inactive part. [Core music checks](../tests/unit/EnsembleTests.cpp) · [Journey and performance checks](../tests/unit/PerformanceTests.cpp) · [REAPER integration tests](../scripts/verify-reaper.ps1)

```powershell
.\scripts\build-windows.ps1 -CoreOnly
ctest --preset windows-x64-core-release
.\scripts\verify-reaper.ps1
.\scripts\verify-reaper.ps1 -Conductor
```

The REAPER scripts require a built VST3 and use a separate profile with Dummy Audio. They check MIDI routing and note cleanup, state restoration, automation and Conductor, Journey release behaviour, and repeatable offline renders. Listening tests with the actual receiving instruments remain the way to assess the arrangement in context.
