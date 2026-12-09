# **Atomsphere — Product and Technical Specification**

**Small particles. Infinite soundscapes.**

The specification assumes:

- Windows x64 and REAPER 7.x as the primary development and testing environment.
- C++ with JUCE and CMake.
- VST3 as the initial plugin format.
- MIDI-only generation, with external VST instruments providing sound.
- No external AI services or LLM dependencies.
- A standalone, independently testable musical generation engine.

# ATOMSPHERE

## Product and Technical Specification — v0.1

**Product:** Atomsphere\
**Developer:** Diplo Audio\
**Tagline:** Small particles. Infinite soundscapes.\
**Category:** Generative MIDI composition instrument\
**Primary host:** REAPER 7.x on Windows\
**Initial plugin format:** VST3 x64

---

# 1. Product vision

Atomsphere is a generative MIDI composition engine designed to produce evolving, multi-layered ambient music.

Rather than generating audio directly, Atomsphere generates harmonically interconnected MIDI performances across multiple channels. These channels can drive separate virtual instruments within a DAW, allowing the musician to choose their own sonic palette.

The experience should be closer to conducting a continuously evolving musical ecosystem than programming a conventional sequencer.

Atomsphere should be capable of producing music that remains engaging over extended periods, potentially hours, without sounding excessively repetitive, chaotic, mechanical or aimless.

## 1.1 Design philosophy

The following principles should guide all development:

- Evolution rather than constant randomisation.
- Musical coherence rather than mathematical complexity for its own sake.
- Silence is an important musical event.
- Repetition creates identity.
- Variation creates interest.
- Harmony provides a shared context for otherwise independent musical layers.
- The user conducts the composition rather than programming every note.
- Generative behaviour should be predictable enough to control, but unpredictable enough to surprise.
- The software should encourage experimentation and happy accidents.

Atomsphere is not intended to be a conventional arpeggiator, step sequencer, random note generator or synthesiser.

---

# 2. Technical environment

## 2.1 Target platform

- Windows 11 x64.
- Visual Studio 2026.
- Modern C++ (C++20 or later where appropriate).
- JUCE framework.
- CMake build configuration.
- VST3 plugin format.
- REAPER 7.x as the reference DAW.

The implementation should remain reasonably portable to other platforms and plugin formats.

Potential future targets include CLAP, macOS and Audio Units. These are not initial requirements.

## 2.2 Environment preparation

Before implementation:

1. Inspect the available development environment.
2. Identify the installed MSVC compiler, Windows SDK, CMake and Git versions.
3. Report any missing prerequisites.
4. Select and pin a compatible stable version of JUCE.
5. Verify JUCE and VST3 licensing requirements.
6. Establish reproducible build scripts.
7. Configure source control exclusions for dependencies and generated build output.

Do not make unnecessary system-wide changes or require administrator privileges without explaining why.

## 2.3 Build targets

The solution should eventually produce:

- Atomsphere.vst3 — the primary plugin.
- Atomsphere CLI — headless generation and testing utility.
- Atomsphere Standalone — optional MIDI-generating desktop application.
- Automated unit and integration test executables.

The standalone application may send MIDI to available Windows MIDI output devices. It is not required to generate audio.

---

# 3. Architecture

The musical generation engine must be independent of JUCE and the VST3 implementation.

Suggested logical structure:

```
Atomsphere/
  src/
    core/
      harmony/
      generation/
      evolution/
      memory/
      modulation/
      scheduling/
      state/
      midi/
    plugin/
    ui/
    standalone/
    cli/
  tests/
    unit/
    integration/
    simulation/
  presets/
  templates/
    reaper/
  scripts/
  docs/
  CMakeLists.txt
  README.md
```

## 3.1 Core components

| Component          | Responsibility                              |
| ------------------ | ------------------------------------------- |
| HarmonicEngine     | Scale, chord and progression generation     |
| VoiceLeadingEngine | Smooth transitions between chord voicings   |
| OrbitalEngine      | Independent layer generation                |
| EvolutionEngine    | Gradual musical transformation              |
| MusicalMemory      | Motif and progression retention             |
| ModulationEngine   | Slowly evolving MIDI CC output              |
| MusicalClock       | Tempo, beats, bars and transport position   |
| EventScheduler     | Accurate MIDI event scheduling              |
| RandomEngine       | Seeded, deterministic randomness            |
| StateManager       | Configuration and runtime state persistence |
| MidiCapture        | Recording and MIDI file export              |
| AnalysisEngine     | Musical diagnostics and simulation metrics  |

These names are suggestions rather than rigid class requirements.

Avoid unnecessary architectural abstraction. Prefer small, testable components with clear responsibilities.

---

# 4. Musical model

Atomsphere consists of a central harmonic engine, known conceptually as the **Nucleus**, surrounded by independent MIDI-generating layers known as **Orbitals**.

The Nucleus determines the musical context.

Orbitals interpret that context according to their individual musical roles.

An Orbital must never generate notes in complete isolation from the overall harmonic environment unless explicitly configured to do so.

## 4.1 Terminology

| Term      | Meaning                              |
| --------- | ------------------------------------ |
| Nucleus   | Central harmonic engine              |
| Orbital   | Independent musical layer            |
| Particle  | Individual musical event             |
| Gravity   | Attraction towards the tonal centre  |
| Energy    | Musical activity and density         |
| Entropy   | Randomness and unpredictability      |
| Evolution | Rate of musical transformation       |
| Memory    | Retention and reuse of musical ideas |
| Universe  | Complete saved configuration         |
| Genesis   | Generate a new configuration         |

Use this terminology selectively in the interface. Standard musical terminology should remain available through labels, descriptions and tooltips.

---

# 5. The Nucleus: harmonic engine

The Nucleus is responsible for ensuring that all generated layers belong to a coherent harmonic environment.

## 5.1 Key selection

Support all twelve chromatic root notes.

Use appropriate enharmonic display names where practical.

## 5.2 Scales and modes

Initial supported scales:

- Major (Ionian)
- Natural minor (Aeolian)
- Dorian
- Phrygian
- Lydian
- Mixolydian
- Locrian
- Major pentatonic
- Minor pentatonic
- Harmonic minor
- Melodic minor
- Whole tone
- Chromatic

Represent scales using interval collections relative to a root pitch.

The engine should support additional user-defined scales in a future version.

## 5.3 Chord generation

Generate chords appropriate to the selected scale and harmonic settings.

Supported chord structures should include:

- Major and minor triads.
- Diminished and augmented triads where appropriate.
- Suspended second and fourth chords.
- Added sixth chords.
- Added ninth chords.
- Major and minor seventh chords.
- Dominant seventh chords.
- Ninth and eleventh chords.
- Open fifths.
- Quartal voicings.
- Incomplete or implied chords.

Chord complexity must not simply determine the number of simultaneously sounding notes.

For example, a minor ninth chord may be represented by four carefully selected pitches rather than all five constituent pitches.

## 5.4 Chord progression generation

Avoid choosing every chord independently at random.

Use a weighted harmonic transition system that considers:

- Current chord.
- Previous chords.
- Selected scale.
- Tonal centre.
- Chord frequency.
- Harmonic tension.
- Voice-leading cost.
- Recent repetition.
- Available tension and resolution opportunities.

Transition probabilities should be influenced by the user's macro controls.

The progression generator should support:

- Slowly changing tonal progressions.
- Modal vamps.
- Pedal-point harmony.
- Non-functional ambient harmony.
- Repeated progressions with gradual substitutions.
- Extended periods of harmonic stability.
- Occasional movement away from and back towards the tonal centre.

Do not overuse conventional pop progressions or cadences.

Ambient harmony should often feel suspended rather than constantly moving towards resolution.

## 5.5 Harmonic rhythm

Configurable chord durations:

- 1 bar.
- 2 bars.
- 4 bars.
- 8 bars.
- 16 bars.
- 32 bars.
- Variable duration.

Default to relatively slow harmonic movement.

Variable duration should use musically meaningful boundaries rather than arbitrary timing.

The engine should occasionally extend an existing chord rather than always replacing it.

## 5.6 Voice leading

Voice leading is a core requirement, not an optional enhancement.

When transitioning between chords:

1. Generate candidate voicings and inversions.
2. Compare candidate pitches with existing sounding pitches.
3. Prefer retaining common tones.
4. Minimise unnecessary pitch movement.
5. Penalise excessive register changes.
6. Respect the Orbital's pitch range.
7. Avoid overly dense clusters in low registers.
8. Preserve sufficient harmonic identity.

A possible scoring model:

```
Voicing cost =
    total pitch movement
  + register violation penalty
  + excessive spacing penalty
  + low-register clustering penalty
  + unnecessary duplication penalty
  - common tone retention reward
```

The final algorithm should be evaluated musically and not solely by numerical cost.

Where possible, sustain common tones across chord changes without issuing unnecessary note-off and note-on messages.

## 5.7 Gravity

Gravity represents attraction towards the tonal centre.

At high Gravity:

- Tonic and related harmonies are favoured.
- Harmonic excursions tend to resolve.
- Drones favour root and fifth relationships.
- Melodies feel strongly anchored.

At low Gravity:

- The engine explores more distant scale degrees.
- Modal and ambiguous harmonies become more common.
- Resolution becomes less important.
- Tonal centres may become less obvious.

Low Gravity should not automatically mean random chromatic notes.

## 5.8 Tension

Tension governs harmonic instability and dissonance.

Increasing Tension may introduce:

- Suspended harmony.
- Extended chord tones.
- Seconds and sevenths.
- Controlled chromatic passing notes.
- Borrowed chords, if enabled.
- Delayed resolution.

Tension should normally develop gradually and have opportunities to dissipate.

Strict-scale mode must prevent out-of-scale notes unless explicitly overridden.

---

# 6. Orbitals: musical layers

The full implementation should support up to eight active Orbitals initially, with an architecture capable of supporting up to sixteen MIDI channels.

Provide six default Orbital types.

Each Orbital should have:

- Unique identifier.
- Editable name.
- Generator type.
- MIDI output channel.
- Enable, mute and solo controls.
- Independent seed or random stream.
- Octave and pitch range.
- Density.
- Velocity range.
- Note duration range.
- Timing character.
- Harmonic adherence.
- Evolution rate.
- Activation probability.
- Lock and regenerate controls.
- Optional MIDI CC modulation.

Multiple Orbitals may eventually use the same generator type. Do not hardcode the architecture around exactly six fixed tracks.

## 6.1 Foundation

**Role:** Provide the primary harmonic bed.

Default MIDI channel: 1.

Typical instrument: Warm polyphonic pad.

Behaviour:

- Generate sustained chords.
- Use three to five voices by default.
- Select inversions using voice leading.
- Retain common tones across chord changes.
- Optionally stagger individual note onsets.
- Support slow chord arpeggiation.
- Allow partial chord voicings.
- Occasionally omit a voice for variation.
- Support overlapping chord releases where musically appropriate.

Suggested defaults:

- MIDI pitch range: 48–72.
- Velocity: 45–75.
- Chord duration: 4–8 bars.
- Polyphony: 3–5.
- Onset variation: 0–250 milliseconds.

The Foundation should be slow, stable and spacious.

## 6.2 Drone

**Role:** Provide tonal anchoring and sustained texture.

Default MIDI channel: 2.

Typical instrument: Deep atmospheric synth or bowed texture.

Behaviour:

- Prefer root, fifth and selected chord tones.
- Sustain notes across multiple chord changes.
- Support pedal-point harmony.
- Change very infrequently.
- Occasionally introduce octave or harmonic reinforcement.
- Avoid unnecessary retriggering.
- Respond to harmonic changes only when musically appropriate.

Suggested defaults:

- MIDI pitch range: 36–55.
- Velocity: 30–60.
- Duration: 8–32 bars.
- Polyphony: 1–2.

A drone may remain unchanged for several minutes.

## 6.3 Particles

**Role:** Provide sparse, decorative musical events.

Default MIDI channel: 3.

Typical instrument: Bells, plucks, mallets or granular textures.

Behaviour:

- Generate isolated notes and occasional small clusters.
- Favour chord extensions, fifths and compatible scale tones.
- Use probabilistic event timing.
- Allow long periods of inactivity.
- Occasionally generate short bursts.
- Avoid constant metronomic patterns.
- Support octave displacement.
- Consider recent events to avoid excessive repetition.

Suggested defaults:

- MIDI pitch range: 72–96.
- Velocity: 25–80.
- Average event rate: 0.5–2 events per bar.
- Duration: 0.1–2 beats.

Use a controlled stochastic process with minimum spacing and burst limits.

A higher density should make Particles more active without turning them into a continuous stream of notes.

## 6.4 Motif

**Role:** Provide musical identity through recognisable melodic fragments.

Default MIDI channel: 4.

Typical instrument: Felt piano or soft electric piano.

Behaviour:

- Generate short melodic phrases of approximately two to eight notes.
- Store phrases in MusicalMemory.
- Repeat phrases at irregular but musically meaningful intervals.
- Adapt phrases to the current harmony.
- Gradually mutate pitch, rhythm and contour.
- Allow motifs to disappear and return later.
- Preserve enough of the original structure to remain recognisable.

Possible mutation operations:

- Transpose within the scale.
- Change one note.
- Reverse a fragment.
- Expand or contract intervals.
- Alter note duration.
- Remove a note.
- Add an ornamental note.
- Move a note by an octave.
- Displace the rhythmic starting point.

Suggested defaults:

- MIDI pitch range: 60–84.
- Velocity: 40–75.
- Phrase length: 2–8 notes.
- Recurrence interval: 4–16 bars.

Avoid creating an endlessly repeating conventional arpeggio.

## 6.5 Pulse

**Role:** Provide gentle rhythmic momentum.

Default MIDI channel: 5.

Typical instrument: Muted synth, soft bass or atmospheric percussion.

Behaviour:

- Generate understated rhythmic patterns.
- Support straight, dotted and triplet subdivisions.
- Allow probabilistic step omissions.
- Support Euclidean rhythm generation.
- Introduce subtle syncopation.
- Occasionally shift rhythmic phase.
- Allow extended inactive periods.
- Adapt rhythmic activity to overall Energy.

Suggested defaults:

- MIDI pitch range: 48–67.
- Velocity: 30–65.
- Subdivision: quarter notes or eighth notes.
- Low trigger probability.
- Short note durations.

Provide an optional fixed-pitch mode for percussion instruments.

Pulse should not dominate the ambient character unless deliberately configured to do so.

## 6.6 Ethereal

**Role:** Provide distant, atmospheric melodic textures.

Default MIDI channel: 6.

Typical instrument: Shimmering pad, choir or reverberant texture.

Behaviour:

- Generate infrequent high-register sustained notes.
- Prefer compatible upper chord extensions.
- Occasionally generate dyads.
- Use long and overlapping note durations.
- Slowly emerge and recede.
- Avoid competing excessively with Particles or Motif.

Suggested defaults:

- MIDI pitch range: 72–96.
- Velocity: 25–55.
- Duration: 2–8 bars.
- Polyphony: 1–2.

Ethereal should feel like an occasional atmospheric presence rather than a constant lead instrument.

---

# 7. Interaction between Orbitals

Independent layers must nevertheless form a coherent ensemble.

Implement awareness of:

- Currently sounding notes.
- Overall event density.
- Recent activity in other layers.
- Register occupancy.
- Current harmonic context.
- Current evolution phase.
- Recent melodic events.

## 7.1 Register management

Default Orbitals should occupy complementary pitch ranges.

The engine should optionally discourage multiple Orbitals from playing excessive numbers of notes within the same register.

Do not prohibit overlapping pitches entirely; octave doubling and shared tones are often musically desirable.

## 7.2 Call and response

Introduce optional relationships between compatible Orbitals.

Examples:

- Particles respond shortly after a Motif phrase.
- Ethereal emerges during a prolonged period of Drone stability.
- Motif becomes less active when Pulse becomes more prominent.
- Foundation reduces its complexity during a particularly busy passage.

These relationships should be probabilistic, not rigidly scripted.

## 7.3 Silence management

Silence must be treated as part of the composition.

Support:

- Per-Orbital rest periods.
- Phrase gaps.
- Periods where only the Foundation and Drone remain active.
- Gradual introduction and withdrawal of layers.
- Occasional near-silence.
- Configurable minimum ensemble activity.

Avoid situations where every Orbital is constantly producing notes.

---

# 8. Evolution engine

Evolution should be the defining characteristic of Atomsphere.

The music should change at several interconnected timescales.

## 8.1 Micro evolution

Timescale: Seconds.

Controls small variations in:

- Velocity.
- Timing.
- Note duration.
- Articulation.
- Individual note selection.
- Ornamental events.

## 8.2 Meso evolution

Timescale: Approximately 30 seconds to 5 minutes.

Controls:

- Motif mutation.
- Chord substitutions.
- Changes in note density.
- Register shifts.
- Changes in rhythmic patterns.
- Layer activation.
- Changes in chord complexity.

## 8.3 Macro evolution

Timescale: Approximately 5–30 minutes or longer.

Controls:

- Overall harmonic character.
- Ensemble activity.
- Tension and release.
- Long-term melodic memory.
- Changes in dominant musical layers.
- Gradual transformation of the composition.

Macro evolution should be continuous where possible rather than consisting entirely of abrupt configuration changes.

## 8.4 Evolution phases

Consider an internal model of musical phases:

| Phase       | Character                                |
| ----------- | ---------------------------------------- |
| Dormant     | Minimal activity and space               |
| Emergence   | Layers gradually become active           |
| Expansion   | Increasing harmonic and melodic activity |
| Drift       | Exploration and variation                |
| Suspension  | Stability and repetition                 |
| Dissolution | Layers gradually retreat                 |
| Renewal     | New musical material emerges             |

These phases should not produce an obvious repeating structural loop.

Phase durations and transitions should be seeded and configurable.

The user should be able to disable automatic macro evolution.

## 8.5 Evolution continuity

Avoid large jumps in multiple musical parameters simultaneously.

Use bounded changes, interpolation and appropriate smoothing.

For example, a gradual increase in Energy might increase Particle activity over several bars, introduce an additional Foundation voice at the next chord change and activate Pulse later.

It should not simply cause every Orbital to become busy at once.

---

# 9. Musical memory

MusicalMemory should retain selected previous musical ideas.

Store:

- Chord progressions.
- Individual chord voicings.
- Melodic motifs.
- Rhythmic patterns.
- Register preferences.
- Recent musical activity.
- Previous evolutionary states.

Memory should be bounded and must not grow indefinitely.

## 9.1 Memory behaviour

At low Memory settings:

- New material appears frequently.
- Previously used ideas recur less often.

At high Memory settings:

- Recognisable motifs return.
- Previous progressions are revisited.
- Evolution feels more gradual.
- Musical identity is maintained over longer periods.

Memory should not simply repeat exact MIDI sequences.

When recalling a motif, the engine may adapt it to the current scale, chord, register and rhythmic context.

## 9.2 Locking

Allow the user to lock:

- Current harmony.
- Chord progression.
- Individual motif.
- Rhythmic pattern.
- Individual Orbital configuration.
- Entire evolutionary state.

A locked musical structure may still receive timing and velocity humanisation unless separately disabled.

---

# 10. Global performance macros

Provide a small set of high-level controls that influence the entire composition.

All macros should use normalised internal values, displayed as percentages or meaningful descriptive ranges.

| Macro     | Low setting              | High setting            |
| --------- | ------------------------ | ----------------------- |
| Energy    | Sparse and subdued       | Active and layered      |
| Evolution | Stable and slow          | Rapid transformation    |
| Tension   | Consonant and resolved   | Complex and unresolved  |
| Gravity   | Harmonically exploratory | Strongly tonal          |
| Entropy   | Predictable              | Unpredictable           |
| Space     | Continuous activity      | Long gaps and silence   |
| Memory    | Novel material           | Recurring musical ideas |
| Humanity  | Mechanically precise     | Organic and expressive  |

## 10.1 Distinction between macros

Avoid having several controls that effectively do the same thing.

Energy controls the amount of activity during active passages.

Space controls the frequency and duration of inactive periods.

Evolution controls how quickly existing musical structures change.

Entropy controls the unpredictability of those changes.

Memory controls the tendency to reuse previous material.

Tension controls harmonic instability.

Gravity controls tonal attraction.

Humanity controls performance variation rather than structural randomness.

Macro interactions must be documented and independently tested.

## 10.2 Parameter automation

Expose global macros and important Orbital parameters as DAW-automatable parameters.

Use stable parameter identifiers.

Parameter automation must not cause:

- Stuck notes.
- Sudden unintended bursts.
- Invalid MIDI events.
- Audio-thread blocking.
- Excessive structural regeneration.

Where appropriate, defer structural parameter changes to the next beat, bar or chord boundary.

---

# 11. Timing and transport

## 11.1 Tempo

Atomsphere is optimised for ambient tempos, typically 30–80 BPM.

Support a wider practical tempo range, initially 20–240 BPM.

In host-synchronised mode, the DAW tempo takes precedence.

Presets may contain a recommended BPM but must not automatically change the host's tempo.

## 11.2 Host synchronisation

Read available host playhead information:

- Playing or stopped state.
- Tempo.
- PPQ musical position.
- Time signature.
- Sample position.
- Loop state where available.

Schedule MIDI events with sample offsets relative to the current processing block.

Do not assume a fixed audio block size.

## 11.3 Transport events

Correctly handle:

- Play.
- Stop.
- Pause.
- Resume.
- Seeking forwards and backwards.
- Loop boundaries.
- Tempo changes.
- Time signature changes.
- Offline rendering.

Detect discontinuities in host position and apply appropriate state reconstruction or reset behaviour.

Never leave notes sounding indefinitely after a transport discontinuity.

## 11.4 Timing character

Support:

- Grid-locked timing.
- Humanised timing.
- Free or probabilistic timing.
- Optional swing.

Humanisation must respect note boundaries and prevent events from being scheduled outside the valid processing range.

## 11.5 Free-running mode

A future mode may operate independently of host playback using its own internal clock.

Verify host behaviour before implementing this in the VST3.

The standalone application may use its own internal transport.

---

# 12. Deterministic randomness

Every Universe should have a reproducible random seed.

Requirements:

- Identical seeds and configurations should reproduce identical musical structures.
- Use independent random streams for separate Orbitals.
- Separate harmonic, melodic, timing and evolution random streams where appropriate.
- Muting an Orbital should not unintentionally alter the harmonic sequence.
- Regenerating one Orbital should not regenerate all other Orbitals.
- Rendering with different audio block sizes should produce equivalent musical event sequences.

Do not seed the engine from wall-clock time during deterministic playback.

Provide:

- Editable seed.
- Randomise seed.
- Copy seed.
- Regenerate individual Orbital.
- Regenerate entire Universe.

The initial implementation should guarantee reproducibility when playback starts from the beginning.

For arbitrary seeking and looping, explicitly define whether the engine reconstructs historical state or starts a new local evolution. Do not claim deterministic seeking until it has been implemented and tested.

A future solution may use deterministic musical epochs and periodic state checkpoints.

---

# 13. MIDI implementation

Atomsphere is a MIDI-generating plugin with no initial audio synthesis engine.

## 13.1 MIDI messages

Support:

- Note on.
- Note off.
- Velocity.
- Channel-specific MIDI CC messages, subject to host and format support.
- MIDI panic and note cleanup.

Potential future support:

- Pitch bend.
- Channel pressure.
- Polyphonic aftertouch.
- MPE.

## 13.2 Channel routing

Default mapping:

| MIDI channel | Orbital    |
| ------------ | ---------- |
| 1            | Foundation |
| 2            | Drone      |
| 3            | Particles  |
| 4            | Motif      |
| 5            | Pulse      |
| 6            | Ethereal   |

The user should be able to reassign MIDI channels.

Correctly handle multiple Orbitals assigned to the same channel, including overlapping instances of the same note.

## 13.3 Note lifecycle

Implement robust note tracking.

Maintain awareness of:

- Channel.
- Pitch.
- Note ownership.
- Scheduled note-off time.
- Active note state.

Define a consistent policy for overlapping notes on the same MIDI channel and pitch.

Avoid cutting off another Orbital's note accidentally.

Immediately release affected notes when:

- An Orbital is muted.
- An Orbital is disabled.
- Its output channel changes.
- Playback stops.
- A Universe is replaced.
- A panic command is issued.
- A relevant transport discontinuity occurs.

## 13.4 REAPER compatibility

The first plugin milestone must verify actual multi-channel MIDI routing in REAPER 7.x.

Do not assume that declaring MIDI output in JUCE guarantees correct behaviour in every host.

Test:

- Plugin discovery.
- Playback without an audio input.
- Generated MIDI notes.
- Independent MIDI channels.
- Host tempo synchronisation.
- Recorded MIDI output.
- Offline rendering.
- MIDI CC output.
- Project state persistence.

VST3 has limitations concerning the representation of traditional MIDI messages. If CC output is not supported reliably through the chosen implementation, document the limitation and investigate CLAP as an alternative format.

Do not block the initial note-generation milestone on MIDI CC support.

## 13.5 REAPER template

Provide a sample .RPP project or track template.

Structure:

```
Atomsphere
  -> Foundation instrument
  -> Drone instrument
  -> Particles instrument
  -> Motif instrument
  -> Pulse instrument
  -> Ethereal instrument
```

Configure sends with audio disabled and channel-specific MIDI routing:

- Channel 1 to destination channel 1.
- Channel 2 to destination channel 1.
- Channel 3 to destination channel 1.
- Channel 4 to destination channel 1.
- Channel 5 to destination channel 1.
- Channel 6 to destination channel 1.

Do not require commercial third-party instruments for the example project.

Include instructions for using REAPER's bundled instruments or substituting the user's preferred VSTi plugins.

---

# 14. MIDI modulation

Although Atomsphere does not generate audio, it should eventually influence the evolution of external synthesiser sounds.

## 14.1 Modulation destinations

Allow users to assign MIDI CC numbers to modulation generators.

Suggested defaults:

| CC | Conventional purpose     |
| -- | ------------------------ |
| 1  | Modulation               |
| 7  | Channel volume           |
| 10 | Pan                      |
| 11 | Expression               |
| 74 | Brightness/filter cutoff |

Actual interpretation depends on the receiving instrument.

CC transmission should be opt-in to avoid unexpected changes to users' synth patches.

## 14.2 Modulation sources

Support:

- Slow sine LFO.
- Triangle LFO.
- Random smooth curves.
- Bounded random walk.
- Evolution phase.
- Harmonic tension.
- Energy.
- Orbital activity.

Allow modulation periods ranging from several seconds to many minutes.

## 14.3 Modulation parameters

- MIDI channel.
- CC number.
- Minimum and maximum values.
- Depth.
- Speed.
- Shape.
- Phase.
- Smoothing.
- Update frequency.

Avoid flooding the MIDI stream with unnecessary controller messages.

Send only meaningful changes, subject to a configurable rate limit.

---

# 15. Operating modes

## 15.1 Endless Mode

Primary operating mode.

Continuously generate music until playback is stopped.

No predetermined ending.

Maintain long-term variation, recurring ideas and periods of stability.

## 15.2 Journey Mode

Generate a gradual transition between two saved configurations.

Example:

```
Start: Deep Space
End: First Light
Duration: 20 minutes
```

Interpolate compatible parameters.

Handle discrete changes such as scale, key or generator type at appropriate musical boundaries rather than numerically interpolating them.

## 15.3 Composition Mode

Generate a piece of a specified duration.

Suggested structure:

- Introduction.
- Emergence.
- Development.
- Expansion.
- Resolution.
- Dissolution.

The output should be suitable for recording or exporting as MIDI.

## 15.4 Conductor Mode

Allow incoming MIDI notes or chords to influence the harmonic engine.

Possible behaviours:

- Played notes establish the tonal centre.
- Played chords override generated harmony.
- Orbitals adapt to the user's harmony.
- Releasing the chord returns control to the harmonic engine.

Use explicit input handling to avoid unintended MIDI feedback loops.

Endless Mode is required for the initial version. Other operating modes are later milestones.

---

# 16. Capture and export

A distinguishing feature should be retrospective capture.

The user may leave Atomsphere running and discover a particularly pleasing passage.

Capture should allow that passage to be recovered without having started recording in advance.

## 16.1 Capture buffer

Provide configurable capture history:

- Last 5 minutes.
- Last 10 minutes.
- Last 30 minutes.
- Last 60 minutes, subject to resource limits.

Store MIDI events and necessary timing metadata in bounded memory.

Capture must not introduce real-time memory allocation or blocking operations in the processing callback.

## 16.2 MIDI export

Export standard multitrack MIDI files.

Each Orbital should become a separately named track where practical.

Include:

- MIDI channels.
- Note events.
- Supported controller events.
- Tempo information.
- Time signature.
- Track names.

Correctly handle notes that begin before or end after the capture boundary.

Ensure exported notes have valid termination events.

## 16.3 Offline generation

The CLI should support generating compositions without a DAW.

Example proposed commands:

```
atomsphere generate --preset "Deep Space"
  --seed 84291 --minutes 30 --bpm 45
  --output deep-space.mid
```

```
atomsphere simulate --preset "Deep Space"
  --seeds 100 --minutes 60 --report report.json
```

Actual command syntax may be refined during implementation.

Use standard MIDI file format 1 for multitrack export.

Offline generation is required early in development, even if retrospective capture is implemented later.

---

# 17. Presets and Universes

A Universe represents a complete Atomsphere configuration.

Store:

- Key and scale.
- Global macros.
- Seed.
- Recommended tempo.
- Harmony configuration.
- Orbital configurations.
- Modulation assignments.
- Evolution configuration.
- Lock states.
- Optional musical memory.

Distinguish between a reusable preset configuration and a saved performance state.

Presets should be versioned and portable.

Use human-readable JSON for external preset files.

Use versioned, host-compatible state serialisation for DAW project persistence.

## 17.1 Factory presets

Provide at least the following initial presets.

| Preset             | Recommended BPM | Mode             | Character                    |
| ------------------ | --------------- | ---------------- | ---------------------------- |
| Deep Space         | 40              | Dorian           | Vast and sparse              |
| Forgotten Memories | 55              | Natural minor    | Nostalgic and melancholic    |
| First Light        | 60              | Lydian           | Airy and uplifting           |
| Submerged          | 45              | Minor pentatonic | Fluid and mysterious         |
| Cathedral          | 40              | Dorian           | Grand and contemplative      |
| Dark Matter        | 35              | Phrygian         | Ominous and unsettling       |
| Glacial            | 30              | Major pentatonic | Extremely sparse             |
| Lost Transmission  | 65              | Harmonic minor   | Fragmented and eerie         |
| Bioluminescence    | 55              | Mixolydian       | Organic and shimmering       |
| Entropy            | 50              | Chromatic        | Experimental and unstable    |
| Event Horizon      | 40              | Phrygian         | Dark and slowly intensifying |
| Pale Blue Dot      | 50              | Major            | Fragile and reflective       |

Presets must differ meaningfully in generator behaviour, not simply in key or scale.

## 17.2 Genesis

Provide a Genesis function that creates a new, musically coherent Universe.

Randomisation should:

- Respect valid parameter ranges.
- Generate complementary Orbital registers.
- Avoid excessive default density.
- Maintain appropriate harmonic relationships.
- Preserve locked settings.
- Produce useful starting points.

Genesis must not simply randomise every parameter independently.

---

# 18. User interface

## 18.1 Visual identity

Product name: **Atomsphere**.

The visual identity should combine:

- Ambient music.
- Scientific visualisation.
- Atomic structures.
- Astronomical imagery.
- Minimalist contemporary audio software.

Suggested aesthetic:

- Deep navy or charcoal backgrounds.
- Restrained purple, cyan, amber and teal accents.
- Clean typography.
- Subtle glows.
- Fine orbital lines.
- Smooth, restrained animation.

Avoid excessive skeuomorphism, generic imitation of hardware synthesisers or distracting animated backgrounds.

The application should feel contemplative, sophisticated and musical.

## 18.2 Main interface

Suggested layout:

```
+-------------------------------------------------------+
| ATOMSPHERE       Universe      Seed     Genesis       |
+-------------------------------------------------------+
| Key | Scale | Current Chord | Tempo | Transport      |
+----------------------------+--------------------------+
|                            | Energy      Evolution    |
|        NUCLEUS             | Tension     Gravity      |
|                            | Entropy     Space        |
|   Animated Orbital Field   | Memory      Humanity     |
|                            |                          |
+----------------------------+--------------------------+
| Orbital    CH   Activity   Density   Mute Solo Lock  |
| Foundation  1   --------   [====]                    |
| Drone       2   --------   [==  ]                    |
| Particles   3   -- - ---   [=== ]                    |
| Motif       4   --- ----   [==  ]                    |
| Pulse       5   - - - -    [=   ]                    |
| Ethereal    6   --------   [==  ]                    |
+-------------------------------------------------------+
| Evolution phase | Timeline | Capture | Panic         |
+-------------------------------------------------------+
```

## 18.3 Orbital visualisation

Create a central animated representation of the Nucleus and Orbitals.

Possible visual behaviour:

- The Nucleus represents the current harmonic state.
- Orbitals use distinct colours.
- Particle activity corresponds to generated note events.
- Particle brightness corresponds approximately to velocity.
- Sustained notes produce longer-lived visual activity.
- Inactive Orbitals gradually fade.
- Harmonic transitions alter the central visual state.
- Evolution is reflected through subtle changes over time.

The visualisation must reflect real musical activity rather than being purely decorative.

It must not influence generation timing or create feedback into the musical engine.

Provide an option to reduce or disable animation.

## 18.4 Orbital editor

Selecting an Orbital should open detailed settings for:

- Generator type.
- Channel.
- Pitch range.
- Velocity.
- Density.
- Duration.
- Timing.
- Harmonic adherence.
- Evolution.
- Memory.
- Modulation.

Use progressive disclosure to avoid overwhelming the main interface with controls.

## 18.5 Musical feedback

Display useful information:

- Current chord.
- Current scale.
- Next planned chord where available.
- Evolution phase.
- Active notes.
- Orbital activity.
- Current transport position.
- Seed.
- Locked musical structures.

A compact rolling MIDI timeline should provide visual feedback for each Orbital.

## 18.6 Usability

- Resizable interface.
- High-DPI support.
- Consistent keyboard and mouse interaction.
- Tooltips for non-obvious terminology.
- Appropriate contrast.
- Clearly distinguished enabled and disabled controls.
- Reset-to-default behaviour for parameters.
- No mandatory animation.
- Visual activity must remain responsive during long sessions.

The initial milestones may use a simple functional GUI.

Do not prioritise visual polish ahead of musical quality.

---

# 19. Real-time safety

Even though Atomsphere generates MIDI rather than audio, its VST3 processing callback is still part of a real-time audio processing environment.

The real-time callback must avoid:

- Heap allocation.
- Blocking mutexes.
- Disk access.
- Network requests.
- JSON serialisation.
- Unbounded computation.
- Logging that can block.
- Direct GUI operations.

Use appropriate preallocated buffers and bounded data structures.

Consider a separation between:

- Real-time MIDI event dispatch.
- Bounded musical generation and scheduling.
- Background preparation and analysis.
- Message-thread interface updates.

Do not make musical output dependent on nondeterministic background thread completion.

Ensure that offline rendering remains deterministic even when the host processes faster than real time.

If lookahead is used, define a safe fallback for scheduling exhaustion.

Keep GUI visualisation data separate from authoritative musical state.

---

# 20. Testing strategy

Successful compilation is not sufficient evidence of completion.

Testing must cover both technical correctness and musical behaviour.

## 20.1 Unit tests

Test:

- All supported scales and roots.
- Chord construction.
- Chord membership.
- Strict-scale enforcement.
- Chord transition weighting.
- Voice-leading candidate selection.
- Pitch range constraints.
- Motif mutation.
- Deterministic random streams.
- Note scheduling.
- Note ownership.
- Note-off handling.
- State serialisation.
- MIDI file generation.
- Preset loading.
- Macro parameter mapping.

## 20.2 Integration tests

Test:

- Multiple simultaneous Orbitals.
- Harmony transitions during sustained notes.
- Muting and soloing.
- Channel changes.
- Seed changes.
- Preset replacement.
- Transport stops.
- Tempo changes.
- Seeking.
- Looping.
- Different processing block sizes.
- Parameter automation during playback.
- Very low and high densities.
- Extreme parameter combinations.

## 20.3 Plugin validation

Integrate pluginval or another suitable validation tool.

Automate:

- VST3 loading.
- Plugin instantiation.
- Parameter handling.
- State save and restore.
- Repeated processing.
- Editor opening and closing.
- Multiple plugin instances.
- Plugin destruction and recreation.

Plugin validation does not replace actual REAPER compatibility testing.

## 20.4 Musical simulation

Implement a headless simulator capable of generating many hours of music without requiring real-time playback.

Run simulations across:

- Every factory preset.
- Numerous random seeds.
- Different keys and scales.
- Multiple tempos.
- Extreme and intermediate macro values.
- Different Orbital combinations.

Start with at least 100 seeds per implemented preset and 60 simulated minutes per seed.

For twelve presets, this would produce 1,200 simulated hours.

## 20.5 Musical metrics

Generate analysis reports containing:

| Metric                        | Purpose                                     |
| ----------------------------- | ------------------------------------------- |
| Notes per minute by Orbital   | Detect excessively busy or inactive layers  |
| Average note duration         | Check each generator's musical character    |
| Polyphony                     | Detect unintended accumulation              |
| Pitch distribution            | Detect register imbalance                   |
| Out-of-scale note rate        | Verify harmonic constraints                 |
| Chord-tone adherence          | Verify shared harmonic context              |
| Voice-leading movement        | Detect excessively abrupt chord transitions |
| Common-tone retention         | Measure harmonic continuity                 |
| Chord distribution            | Detect progression bias                     |
| Chord transition distribution | Detect repetitive or implausible movement   |
| Motif recurrence              | Verify musical memory                       |
| Motif similarity              | Measure recognisable variation              |
| Inactive periods              | Evaluate use of silence                     |
| Simultaneous layer activity   | Detect overcrowding                         |
| Note-on/note-off balance      | Detect stuck notes                          |
| CC event rate                 | Detect excessive modulation traffic         |
| Seed reproducibility          | Verify deterministic generation             |

Additional metrics may include pitch-class entropy, repetition rates and harmonic tension proxies.

Avoid treating these metrics as substitutes for human musical judgement.

## 20.6 Macro sensitivity tests

Verify that changing a macro has its intended effect.

Examples:

- Increasing Energy should generally increase active musical event density.
- Increasing Space should generally increase inactive periods.
- Increasing Memory should increase recurrence of identifiable musical material.
- Increasing Gravity should increase tonal anchoring.
- Increasing Evolution should accelerate structural change.
- Increasing Entropy should increase variability.
- Increasing Humanity should increase performance variation without destroying timing coherence.
- Increasing Tension should increase measurable harmonic complexity or instability.

Evaluate trends across multiple seeds rather than expecting every individual run to be monotonically related.

## 20.7 Hard correctness requirements

The following are defects, not acceptable musical variation:

- Invalid MIDI note numbers.
- Invalid velocities or channels.
- Stuck notes.
- Negative event durations.
- Events outside valid processing blocks.
- Unbounded memory growth.
- Non-deterministic output from equivalent seeded runs.
- Crashes.
- Deadlocks.
- Real-time callback blocking.
- Unexpected out-of-scale notes in strict-scale mode.

## 20.8 Musical listening tests

Generate representative MIDI examples for human evaluation.

Include:

- 5-minute demonstrations.
- 15-minute evolving compositions.
- 30-minute continuous ambient sessions.
- High and low Energy comparisons.
- High and low Memory comparisons.
- High and low Evolution comparisons.
- Examples demonstrating motif mutation.
- Examples demonstrating smooth voice leading.

Human evaluation should consider:

- Musical coherence.
- Emotional character.
- Pleasantness.
- Repetition fatigue.
- Sense of progression.
- Use of silence.
- Interaction between Orbitals.
- Long-term listening interest.

If the output is musically dull, do not attempt to solve the problem simply by adding more randomisation or more notes.

Review the underlying musical generation algorithms.

---

# 21. Performance requirements

Atomsphere should be a lightweight plugin relative to conventional synthesisers.

Targets:

- Low CPU usage during normal six-Orbital generation.
- Bounded memory consumption.
- No unnecessary audio buffers or DSP processing.
- No audible host processing interruptions.
- Stable performance during extended sessions.
- Efficient operation during offline rendering.
- No meaningful increase in processing overhead when the editor is open, beyond reasonable visualisation costs.

Benchmark:

- One active instance.
- Multiple simultaneous instances.
- All Orbitals enabled.
- Maximum practical event density.
- Automation of multiple parameters.
- Long-running sessions.
- Small host processing block sizes.

Establish numerical performance thresholds after measuring the initial implementation on the development machine.

Report the hardware, host settings and methodology used.

---

# 22. Development milestones

## M0 — Environment and technical feasibility

**Goal:** Establish that the fundamental plugin architecture works in REAPER.

Deliver:

- Verified development prerequisites.
- JUCE and CMake project.
- Reproducible build scripts.
- Minimal VST3 plugin.
- Basic functional editor.
- Generated test notes on at least three MIDI channels.
- Host playback and tempo synchronisation.
- Proper note cleanup.
- REAPER routing template.
- Initial plugin validation.

Acceptance criteria:

- REAPER discovers and loads the plugin.
- Three independent receiving instrument tracks produce sound from their assigned channels.
- Playback starts and stops correctly.
- No stuck notes remain.
- The plugin saves and restores its initial state.

Investigate CC compatibility during this milestone, but do not require it for note-generation acceptance.

Do not build the full generative engine before confirming fundamental host compatibility.

## M1 — Core harmonic engine

**Goal:** Produce musically coherent ambient chord progressions without requiring a DAW.

Deliver:

- Independent core library.
- Key and scale system.
- Chord generation.
- Weighted harmonic transitions.
- Voice leading.
- Seeded random generation.
- Foundation generator.
- MIDI file export.
- CLI utility.
- Unit tests.
- Initial simulation reports.

Acceptance criteria:

- Generate deterministic 30-minute chord sequences.
- Strict-scale behaviour is correct.
- Chord voicings remain within configured ranges.
- Voice leading produces musically sensible transitions.
- Generated files can be imported into REAPER.
- Human listening review is possible before moving forward.

## M2 — Musical ecosystem

**Goal:** Create the first genuinely useful generative ambient composition engine.

Deliver:

- Foundation.
- Particles.
- Motif.
- Shared harmonic awareness.
- Orbital configuration.
- MusicalMemory.
- Micro and meso evolution.
- Global performance macros.
- Initial presets.
- Plugin integration.
- Basic activity visualisation.

Acceptance criteria:

- All three layers can drive separate instruments.
- Motifs recur and mutate recognisably.
- Particles remain harmonically appropriate.
- Layer interactions avoid excessive density.
- Long-form examples demonstrate meaningful evolution.
- Macro changes have measurable intended effects.

This milestone should receive substantial musical playtesting.

## M3 — Full Orbital system

**Goal:** Expand Atomsphere into a complete multi-layer instrument.

Deliver:

- Drone.
- Pulse.
- Ethereal.
- Configurable Orbital slots.
- Register management.
- Call and response.
- Macro evolution.
- Evolution phases.
- Locking and individual regeneration.
- Full factory preset collection.
- Long-duration simulation testing.

Acceptance criteria:

- Six default Orbitals operate coherently.
- Music remains varied without excessive activity.
- Extended playback does not degrade performance.
- Muting or regenerating one layer does not unnecessarily disturb others.
- Presets produce distinct musical characters.

## M4 — Performance and sound evolution

Deliver:

- MIDI CC modulation where supported.
- Genesis.
- Improved parameter automation.
- Retrospective MIDI capture.
- Universe management.
- Enhanced deterministic rendering.
- Advanced transport handling.

Acceptance criteria:

- Captured MIDI is exportable and correctly structured.
- User-assigned modulation works in the reference host and compatible instruments.
- Saved Universes restore reliably.
- Project reload and offline rendering behaviour are documented and tested.

## M5 — Production interface

Deliver:

- Complete custom GUI.
- Central Orbital visualisation.
- Orbital editor.
- Rolling MIDI activity timeline.
- Preset browser.
- Responsive resizing.
- High-DPI support.
- Tooltips and help.
- Reduced-motion setting.

Acceptance criteria:

- GUI accurately reflects generated musical activity.
- Controls are understandable without extensive documentation.
- Interface does not compromise real-time performance.

## M6 — Advanced composition features

Deliver as appropriate:

- Journey Mode.
- Composition Mode.
- Conductor Mode.
- Standalone application.
- Additional plugin formats.
- User-defined scales.
- Additional Orbital generators.
- Extended preset library.

These features are optional extensions, not prerequisites for the first usable release.

---

# 23. Definition of done

For each milestone, provide:

1. Implemented features.
2. Files and architectural changes.
3. Build instructions.
4. Automated test results.
5. Musical simulation results where applicable.
6. Generated example MIDI files where applicable.
7. Known limitations.
8. Technical decisions and their rationale.
9. Outstanding defects.
10. Recommended next steps.

Do not claim that an integration has been verified unless it has actually been tested.

Distinguish clearly between:

- Automated verification.
- Simulation results.
- Host integration testing.
- Human musical listening evaluation.

Maintain documentation throughout development.

---

# 24. Initial instruction to Codex

Review this complete specification before writing implementation code.

Begin with milestone M0.

Inspect the development environment and establish the smallest viable JUCE VST3 implementation that proves multi-channel MIDI generation works in REAPER.

Create a development plan and document any technical concerns, particularly around VST3 MIDI output, controller support, transport synchronisation and deterministic offline rendering.

Identify decisions requiring clarification, but make sensible and documented defaults where possible.

Do not attempt to implement the entire specification in a single development pass.

After establishing technical feasibility, proceed towards the independent harmonic engine and offline MIDI generation.

The ultimate measure of success is not the number of features implemented.

It is whether Atomsphere can generate ambient compositions that a musician genuinely enjoys listening to, exploring and recording.

**Small particles. Infinite soundscapes.**

## **How I'd develop and evaluate it with Codex**

There are three areas I'd pay particularly close attention to as the project progresses.

[How to create a lush ambient chord progression | MusicRadar](https://images.openai.com/static-rsc-4/_oj8MgsbWdck4uvrRFzxlcSFYzudD5NID3nfB5ubu5dJmQWIDqsPrjZNEwuleBE0xjdWUmWgCoFnUE0pY1IdoNKSYzdPZMWay7_zmyWs9ZXaOhP7K70JZrMqo-V7AvG4wFObLQBwOnboH3GwmTqnLkn7-mPlLePNymEn9WlyDb4?purpose=inline)

**1. Musical quality**

Before developing the full interface, have Codex generate a collection of 15-minute MIDI compositions. Load them into REAPER with some of your favourite synth patches and assess whether they are musically engaging.

[Atom, abstract scientific background](https://images.openai.com/static-rsc-4/xSWmZokkPZkocLw26CDg5Vek5XfSD8nqD1ez2xOdwcvk7R0W8XvDUps3tzDZsywhmIv0mMcByRv2gkPLYH_MDVsQnmlBwyDiPjrx_x5vvh-Cks5iVPsJnPp4_b6wYb2aYuGurcgAQhrf9tWMIxBvGnxksoq99QRuTaQX2GgUF1xxtib3KACGOJ2ZgLe9FdQS?purpose=inline)

**2. Long-term evolution**

Concentrate particularly on the Memory and Evolution algorithms. These are what could elevate Atomsphere above an ordinary generative sequencer.

[Combobulator: Datamind Audio (2024) by Jacob Crider on Dribbble](https://images.openai.com/static-rsc-4/uxAnhIK3vj-4nD4eYjr2oDZJQkaaTrKyFx1WSKkAvSY66Tbsy9_65ApxnJO7rbIfUJ_eydVJ2CVp7tCK5rozz7jF2XjWpsoCvPDcOknkLF-P-bCBY82XOqd7L8hOan5x3XQyUQfUwIpZADEtbfn2PtHKLwSakP7e8_PRlVy9f0M?purpose=inline)

**3. Playability**

Make the macro controls expressive enough that you can sit in front of REAPER and effectively perform a piece of ambient music without playing a single key.

## **Recommended initial scope**

Although the specification is quite ambitious, I wouldn't get Codex to implement everything immediately.

M0

**Technical proof of concept**

VST3, REAPER and MIDI routing

Start here

M1

**Harmonic intelligence**

Chords, voice leading and MIDI export

M2

**First playable Atomsphere**

Foundation, Particles, Motif and evolution

First substantial musical playtesting milestone

M3

**Full musical ecosystem**

Six Orbitals and long-term development

M4

**Performance features**

Modulation, capture and Universes

M5

**Production interface**

Visualisation and polished UX

M6

**Advanced features**

Journey, Conductor and Composition modes

I've made a few provisional decisions in the specification, particularly around pitch ranges, default velocities, evolutionary timescales and the number of Orbitals. These are starting points for musical experimentation, not immutable requirements.

The main unresolved technical question is VST3 MIDI controller output. That's deliberately included in the initial feasibility investigation.
