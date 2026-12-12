# Atomsphere — Procedural Musical Intelligence Enhancement

## Objective

Improve the musical intelligence of Atomsphere's procedural generation engine, with particular emphasis on melodic development, thematic identity, ensemble interaction, musical memory and long-term composition.

The current harmony engine and revised Bass and Drums implementations are musically successful. Preserve their existing behaviour by default.

The primary concern is that the upper melodic layers, particularly Motif, can be too infrequent, repetitive and limited in their musical development.

Do not introduce LLM integration, external AI services or neural network dependencies.

Refer to the current engine specification dated 11 December 2026 as the authoritative implementation baseline. Earlier product specifications may describe features that have not been implemented.

## Agreed first listening pass

1. Compare the existing Motif and an opt-in **Thematic** mode in a matched 15-minute Journey. Keep the score seed, harmony, tempo, macros, instruments and backing MIDI identical. Count Motif entrances, median and longest gaps, and sounding time before deciding whether the new version needs more activity.
2. Keep each take recognisable. Test short echoes of the opening gesture, alternate endings, and an occasional shared chord tone held into the next bar. Let the final note of a short echo or an alternate ending hang for up to half a beat within the bar. Trade a full phrase for a pair of smaller related gestures where the score already has a long rest. High Space can still suppress the extra entrance. Preserve the existing styles, Density automation, and Regenerate and Lock behaviour.
3. After listening to Motif alone, try an occasional one- or two-note Particle answer based on an eligible Motif statement. Use one shared foreground activity target. Allow long rests and occasional intentional overlap.
4. If those two changes work together, bring a simpler version of the theme back in Journey Resolution. Begin with a prepared theme and planned recall. Defer a memory library and any Memory control until planned recall has earned its place.

Use the prepared-score architecture. The first pass changes Motif only. The Soloist, automated stagnation detection, adaptive runtime planning, and a large candidate-scoring model are outside this pass. Contemplative longer phrases may justify a separate generator after the enhanced Motif has been heard in context.

### First REAPER comparison

Open the [15-minute Motif comparison](../examples/Atomsphere-Motif-AB.rpp) and play from **Audition start** at **5:49**. The top Motif item opens on **B – Original Thematic**. Press `T` once for **C – Thematic with longer endings**, then replay from the marker. Listen to the final note of the first echo at **6:01**. **A – Classic Motif** is also available. The MIDI is embedded, with one shared Motif instrument and seven shared backing tracks. The stock ReaSynth sounds include a simple percussion sketch.

The export uses Lydian Glass, Classic style take 1, 64 BPM and the After Hours rhythm style. All takes use harmony seed `2667`, Journey seed `84291`, Energy `71`, Space `45`, and Evolution `45`.

| Motif during Expansion, 5:24–9:45 | Classic | Original Thematic | Longer endings |
| --- | ---: | ---: | ---: |
| Bars with an entrance | 5 | 7 | 7 |
| MIDI notes | 20 | 20 | 20 |
| Time with a note held | 10.84 s | 10.06 s | 11.93 s |
| Median time between entrances | 48.87 s | 45.00 s | 45.00 s |
| Longest rest | 79.27 s | 58.56 s | 58.10 s |

Over the full Journey, all three takes play 56 Motif notes. Thematic distributes them over 17 entrances compared with 14 for Classic. Take C extends eight phrase endings, adding 3.33 seconds of total MIDI sounding time to take B. All three retain the roughly 3:12 opening rest in Motif. The measurements describe MIDI gates, so the instrument release can extend each note in the mix.

### Particle replies comparison

[Open the 15-minute Particle replies A/B](../examples/Atomsphere-Particle-Replies-AB.rpp) and play from **7:44**. The selected Particles item opens on **A – Original Particles**. Press `T` for **B – Reply to Motif** and replay. Listen just after the Motif ends around **7:53**, then try the second marker for the reply at **8:35**.

The audition reuses the longer-ending Motif take, harmony, macros, and instruments from the earlier comparison. All 56 Motif notes and 78 Particle notes keep their attack and release times. In B, seven Particle notes echo the preceding Motif ending an octave up and six MIDI velocity units softer than the original Particle note.

The Particles Orbital's **Reply to Motif** setting is off by default. An unlocked Particles Orbital can repurpose one of its already scheduled notes between half a beat and four beats after an audible Motif statement, provided the echoed pitch fits the current chord. Replies are at least eight bars apart and give way at high Space. With multiple eligible Orbitals, the first enabled Motif leads and the first enabled, unlocked Particles Orbital with replies on answers.

## 1. Core objectives

The revised engine should:

- Generate more expressive melodic material.
- Distinguish melodic identity from repetition.
- Develop musical ideas over time.
- Recognise when material has become overly familiar.
- Recall earlier musical ideas.
- Coordinate the musical focus of multiple Orbitals.
- Avoid excessive inactivity caused by successive independent playback gates.
- Give Journeys a sense of thematic development and resolution.
- Preserve existing deterministic playback and real-time safety.

The goal is musical sophistication, not simply higher event density.

## 2. Baseline investigation

Before modifying generation algorithms, inspect the current implementation of:

- Ensemble.cpp and Ensemble.h.
- Harmony.cpp.
- GrooveEngine.cpp.
- Journey.h.
- PluginProcessor.cpp.
- Existing simulation and CLI facilities.
- Existing Motif and Pulse style generation.
- Current Energy, Space, Evolution and Density filtering.

Review the distinction between prepared score generation and runtime event filtering.

Instrument the generation pipeline so that diagnostic reports can distinguish:

1. Events originally generated.
2. Events rejected by Energy.
3. Events rejected by Space.
4. Events rejected by runtime coordination.
5. Events rejected by Density.
6. Events rejected by Journey.
7. Events actually emitted.

Report these metrics at both note and phrase level where appropriate.

Do not assume low activity is exclusively caused by any one gate.

Extend the CLI to expose current named Motif and Pulse styles and takes so simulations accurately represent VST3 configurations.

Generate matched-seed baseline MIDI captures and analysis reports before making musical changes.

## 3. Phrase representation

Introduce or extend a reusable musical phrase representation.

A phrase should be capable of describing:

- Stable identifier.
- Parent theme identifier.
- Relative scale or chord degrees.
- Rhythmic positions.
- Note durations.
- Accents.
- Melodic contour.
- Register preferences.
- Harmonic dependencies.
- Phrase role.
- Intended ending.
- Articulation.
- Transformation history.

Support musical phrase roles such as:

- Statement.
- Answer.
- Development.
- Transition.
- Climax.
- Resolution.
- Fragment.
- Rest.

Avoid unnecessary abstraction. Reuse existing core musical structures where practical.

Distinguish the underlying musical identity from its rendered MIDI representation.

## 4. Phrase frequency and density

Separate phrase entrance frequency from internal note density.

Try style-defined entrance frequency before exposing a Frequency parameter. Consider a per-Orbital control if listening reveals a need for independent adjustment.

Frequency should influence:

- Number of phrase opportunities.
- Rest duration.
- Phrase entrance probability.
- Time between statements.

Density or an additional Complexity setting should influence:

- Number of notes within a phrase.
- Ornamentation.
- Internal rhythmic complexity.
- Elaboration.

Preserve existing Density semantics for legacy styles and projects.

Do not silently reinterpret existing automation parameters.

A new melodic style may support enhanced generation semantics, but these must be documented.

Use soft entrance intervals for the combined melodic foreground. Leave the interval open to deliberate rests, sparse presets and high Space.

Account for Journey phase, enabled state, locks, Space, explicit user actions and style.

When an unintended silence exceeds a desirable interval, consider scheduling a new phrase or selecting an available candidate.

Do not insert arbitrary filler notes solely to satisfy an activity metric.

## 5. Thematic engine

Replace or supplement fixed-contour generation with a thematic development engine.

Generate themes containing recognisable melodic and rhythmic characteristics.

Support transformations including:

- Diatonic transposition.
- Interval inversion.
- Sequence.
- Augmentation.
- Diminution.
- Fragmentation.
- Rhythmic displacement.
- Octave displacement.
- Ornamentation.
- Alternate endings.
- Phrase extension.
- Phrase contraction.
- Selected note omission.
- Call and response.

Transformations must be adapted to the current scale, harmony, pitch range and musical context.

Preserve enough of the original theme that the listener can recognise its identity.

Distinguish:

- Theme creation.
- Theme recurrence.
- Theme variation.
- Theme development.
- Theme replacement.

Evolution should influence the frequency and depth of musical transformation, rather than exclusively selecting prepared alternate pitches.

## 6. Motif enhancements

Preserve existing Classic, Short phrases, Long phrases and Call and response styles.

Add an optional enhanced Motif generation mode.

This mode should:

- Maintain a primary thematic identity.
- Generate several recognisably related phrase variations.
- Vary rhythmic as well as melodic characteristics.
- Support alternate endings.
- Adapt phrases across changing harmony.
- Use phrase frequency independently of internal complexity.
- Respond to Journey phase.
- Avoid excessive identical repetition.
- Support meaningful rest periods.

A take should represent a family of related musical material, not merely one contour and a small timing variation.

Regenerate should create or select a new thematic family while preserving the selected style.

Lock variation should preserve the relevant thematic identity and follow documented compatibility semantics.

## 7. Soloist generator

Defer the Soloist until enhanced Motif and melodic coordination have been auditioned. If longer phrases still need a separate part, prototype Contemplative first. Minimalist substantially overlaps with Motif.

The Soloist should function as an expressive melodic musician rather than a conventional arpeggiator or short recurring motif.

Use the existing configurable Orbital slots. Do not require additional MIDI channels or change default routing.

### Musical behaviour

Support:

- Phrases lasting approximately one to eight bars.
- Melodies spanning chord changes.
- Coherent melodic contours.
- Expressive phrase endings.
- Harmonic anticipation.
- Sustained and short notes.
- Repeated melodic fragments.
- Occasional register changes.
- Natural rests.
- Climactic notes.
- Tension followed by melodic resolution.

Default to monophonic output.

Consider occasional dyads only as an explicitly configured later enhancement.

Generate phrases that have a perceptible direction and purpose.

Avoid arbitrary scale traversal and excessively arpeggiated chord-tone sequences.

### Initial Soloist styles

Implement three distinct styles initially:

**Contemplative**

Slow, expressive phrases with spacious rests, relatively stable notes and restrained melodic movement.

**Lyrical**

Longer, song-like melodic phrases, memorable contours, expressive intervals and clear phrase resolutions.

**Minimalist**

Short recurring figures that evolve gradually through rhythmic displacement, note substitution, augmentation and fragmentation.

Additional styles may include Wandering, Flowing, Yearning, Felt Piano and Improvisational, subject to musical evaluation.

### Suggested controls

- Frequency.
- Complexity.
- Phrase length.
- Melodic movement.
- Register.
- Articulation.
- Expressiveness.
- Harmonic adherence.
- Theme retention.

Expose a small number of useful controls initially. Derive remaining behaviour from style defaults and global macros.

## 8. Musical memory

Start with planned thematic recall in the prepared score. Consider bounded musical memory after testing whether that recall is effective.

Maintain a small library of generated themes and selected phrase variations.

An initial capacity of four to eight themes is suggested.

For each theme, retain:

- Stable identifier.
- Original musical representation.
- First-use position.
- Most recent use.
- Use count.
- Selected variations.
- Associated harmonic context.
- Musical character.
- Recent transformation history.

Support three memory scopes:

1. Short-term event and phrase history.
2. Thematic memory.
3. Longer-term structural memory.

Add a Memory macro or equivalent configurable internal behaviour.

Higher Memory should favour recurring and recognisably related material.

Lower Memory should allow greater thematic exploration.

Neither extreme should result in pathological repetition or incoherent randomness.

Support recall of earlier themes in new harmonic contexts.

Journey Resolution should preferentially consider material introduced during Opening or Emergence.

Memory must remain bounded and deterministic.

Define whether memory belongs to the prepared score, runtime state or both. Preserve reproducibility when saving, reloading and seeking.

## 9. Musical Director

Introduce a musical planning component responsible for thematic and arrangement decisions.

The Director should complement the existing Nucleus and Groove Engine.

It should consider:

- Current and upcoming harmony.
- Recent musical activity.
- Available Orbital parts.
- Active generator types and styles.
- Theme history.
- Recent repetition.
- Musical complexity.
- Current foreground focus.
- Register occupancy.
- Journey phase.
- User controls and locks.

The Director should not micromanage individual note scheduling.

It should issue bounded musical intentions such as:

- Introduce a theme.
- Recall a previous theme.
- Develop the current theme.
- Introduce contrasting material.
- Transfer musical focus.
- Simplify supporting parts.
- Schedule a response phrase.
- Create a rest period.
- Request increased melodic complexity.

Use musical boundaries for significant structural decisions.

## 10. Musical attention and ensemble coordination

Introduce a representation of musical foreground, supporting activity and resting layers.

Allow different Orbitals to assume musical prominence at different points in the composition.

A foreground melodic phrase may influence:

- Particle entrance timing.
- Motif or Soloist activity.
- Ethereal entrances.
- Pulse accents.
- Supporting rhythmic complexity.

Avoid modifying the successful Foundation, Bass and Drums generation algorithms unnecessarily in the initial implementation.

Start by coordinating the upper melodic layers around the existing harmony and rhythm section.

Replace or supplement baked-in Classic Motif avoidance rules with coordination that references the selected or actually scheduled parts.

Specifically address the current limitation whereby prepared spacing decisions may refer to a different Motif style or take than the one being played.

Coordination must respect user-enabled states and locks.

Do not use note count alone as a measure of musical prominence.

Use factors including phrase activity, register, duration and melodic complexity.

Since external instrument audio is unavailable to the engine, treat prominence as a MIDI-based musical estimate, not measured loudness.

## 11. Candidate generation and evaluation

Introduce bounded candidate generation for important melodic phrases.

Initially consider generating 8–16 candidates per major phrase decision.

Reject candidates that violate hard constraints:

- Invalid MIDI notes.
- Strict-scale violations.
- Invalid timing.
- Pitch-range violations.
- Unintended note overlaps.
- Invalid note durations.

Evaluate valid candidates using configurable weighted criteria:

- Harmonic compatibility.
- Melodic contour.
- Interval continuity.
- Rhythmic phrasing.
- Thematic identity.
- Appropriate novelty.
- Register suitability.
- Ensemble compatibility.
- Expressive dynamics.
- Suitable phrase endings.

Avoid forcing every candidate to maximise complexity or consonance.

A deliberately simple phrase may be the most appropriate candidate.

Select from sufficiently strong candidates using deterministic weighted randomness.

Evolution may influence selection diversity and transformation depth.

Record diagnostic information explaining candidate scores and selections.

Calibrate scoring through listening tests. Do not treat a high internal score as proof of musical quality.

## 12. Curiosity and musical repetition

Defer adaptive familiarity scoring. Repetition can be expressive when harmony or texture changes around it, so avoid using repetition alone as a trigger for intervention.

Consider:

- Recent theme recurrence.
- Similarity of successive phrases.
- Time since meaningful melodic development.
- Time since a change in foreground focus.
- Time since an important structural transition.
- Recent introduction of contrasting material.

Use these measures to influence the probability and scale of future musical changes.

Possible responses include:

- Small phrase variation.
- Alternate ending.
- Theme elaboration.
- Theme recall.
- New theme introduction.
- Register change.
- Foreground transfer.
- Deliberate rest.

Introduce cooldowns to avoid excessive changes.

Respect ambient styles that intentionally favour sustained repetition.

Evolution should influence sensitivity to stagnation.

Memory should influence whether the response is thematic recall or exploration.

Do not implement boredom as a simplistic rule that continually adds notes.

## 13. Journey thematic development

Preserve the existing Journey phases and transport behaviour.

Extend their musical meaning.

### Opening

Establish primary musical material and introduce a recognisable theme where appropriate.

### Emergence

Develop the initial material and optionally introduce a contrasting theme.

### Expansion

Increase melodic sophistication, phrase interaction and thematic development.

Allow different Orbitals to assume musical focus.

### Resolution

Reintroduce earlier thematic material, simplify the arrangement and favour expressive melodic resolution.

### Dissolution

Fragment and withdraw thematic material.

Preserve existing tail and release safety.

Journey should influence more than event eligibility and velocity.

It should also influence the type of phrase, degree of transformation, thematic recall and arrangement decisions.

Introduce additional Journey forms only after the enhanced default form has been evaluated.

Potential forms include Arch, Waves, Ascension, Suspended, Episodic and Circular.

## 14. Architecture and real-time safety

The current engine uses a prepared 512-bar score bank.

Do not replace this architecture wholesale in the initial enhancement.

Initially implement candidate evaluation, theme development, musical memory and arrangement planning during deterministic score preparation wherever practical.

A possible later architecture is:

- Prepared harmonic timeline.
- Prepared thematic material and phrase candidates.
- Adaptive phrase selection.
- Existing sample-accurate MIDI scheduler.

Runtime decisions must not introduce:

- Heap allocation in the processing callback.
- Blocking locks.
- Unbounded computation.
- Dependence on nondeterministic background-worker completion.
- Invalid note ownership or note cleanup.

Where background preparation is used, preserve the existing valid score until replacement material is ready.

Define a safe and deterministic policy for any adaptive runtime scheduling.

Preserve:

- Seeded replay.
- Offline rendering.
- Host transport synchronisation.
- Seeking and looping behaviour.
- State persistence.
- Existing Conductor functionality.
- Existing automation identifiers.
- MIDI routing.
- Retrospective capture.
- Legacy Universe compatibility.

Do not claim endless non-repeating generation while playback still uses a finite wrapping score bank.

Document any remaining repetition horizon.

## 15. User controls and compatibility

Avoid adding excessive controls to the main interface.

Consider:

- Memory as a global macro.
- Frequency in applicable Orbital settings.
- Complexity in advanced melodic settings.
- Enhanced thematic generation as an explicit style or mode.
- Soloist as an additional selectable generator type.

Existing Universes should retain their previous sound by default.

Provide explicit opt-in to enhanced musical behaviour or suitable new presets.

Preserve old generator identifiers and parameter semantics.

Support migration of saved state.

Do not change the current meaning of Genesis seed, harmonic seed or take selection without explicitly documenting and testing the change.

## 16. Simulation and evaluation

Run matched-seed comparisons between the existing and enhanced engines.

Include:

- Endless playback.
- 15-minute Journeys.
- Longer 30-minute examples.
- Multiple keys and scales.
- Low, medium and high Evolution.
- Low and high Space.
- Different Memory values.
- Different phrase frequency settings.
- Different active Orbital combinations.

Measure:

### Activity

- Generated and accepted phrase counts.
- Entrance intervals.
- Median and longest silent gaps.
- Percentage of time sounding.
- Activity by Journey phase.
- Rejections by each playback gate.

### Melody

- Unique phrase count.
- Exact repetition rate.
- Transposition-invariant similarity.
- Rhythmic variation.
- Melodic interval distribution.
- Phrase duration.
- Register distribution.
- Harmonic adherence.
- Resolution behaviour.

### Thematic development

- Theme creation rate.
- Theme recurrence.
- Transformation frequency.
- Degree of variation.
- Long-term recall.
- Opening-theme recurrence during Resolution.

### Arrangement

- Simultaneous melodic phrase activity.
- Foreground focus distribution.
- Register competition.
- Call-and-response frequency.
- Coordinated rest periods.
- Interaction with Bass, Pulse and Drums.

### Technical

- CPU overhead.
- Score preparation time.
- Memory consumption.
- Deterministic output.
- Different processing block sizes.
- Project reload.
- Seeking.
- Note cleanup.
- Existing Conductor and automation behaviour.

Use matched-seed comparisons to establish whether the enhanced engine produces meaningful improvements rather than simply different output.

## 17. Provisional musical targets

For an engaged ambient preset during Journey Expansion at approximately 64 BPM, start by auditioning foreground opportunities roughly 4–8 bars apart. Use the following as individual-layer comparisons during listening, with space shared across the ensemble:

- Motif entrances generally separated by approximately 4–8 bars.
- Soloist entrances generally separated by approximately 3–6 bars.
- Particles active at appropriate opportunities every 1–4 bars.
- Ethereal entrances generally separated by approximately 6–12 bars.

These are review targets, not universal minimum event quotas.

Compare both entrance counts and sounding durations.

A sustained Ethereal note may appropriately remain active across several phrases.

Allow sparse presets, high Space, deliberate rests, locks and performance gestures to override targets.

Do not force all Orbitals to meet their targets simultaneously at the expense of ensemble quality.

## 18. Listening tests

Generate MIDI examples suitable for evaluation in REAPER.

Provide:

1. Existing Motif versus enhanced Motif.
2. Soloist Contemplative.
3. Soloist Lyrical.
4. Soloist Minimalist.
5. Low versus high Memory.
6. Low versus high Evolution.
7. Existing Journey versus thematic Journey.
8. Independent Orbitals versus coordinated musical attention.
9. A complete 15-minute ambient dub composition.
10. A complete 15-minute progressive ambient composition.

Use the same harmony and comparable rhythm settings wherever practical.

Assess:

- Musical coherence.
- Expressiveness.
- Memorable melodic identity.
- Repetition fatigue.
- Thematic development.
- Appropriate use of silence.
- Ensemble balance.
- Emotional progression.
- Long-term listening interest.

Human listening evaluation is essential.

Do not consider the enhancement successful solely because event statistics improve.

## 19. Implementation milestones

### I0 — Matched baseline

- Inspect current generation architecture.
- Produce a matched-seed REAPER example with shared backing and measure phrase entrances, gaps and sounding time.
- Add deeper gate diagnostics if the comparison reveals unexplained gaps. Include candidates removed during score preparation as well as playback rejections.

### I1 — Phrase frequency and enhanced Motif

- Separate phrase opportunities from internal complexity.
- Introduce related phrase families.
- Add meaningful melodic and rhythmic transformations.
- Compare against existing Motif behaviour.

### I2 — Melodic coordination

- Audition a quiet Particle response that reuses an existing Particle attack after an eligible Motif phrase.
- Compare the original Particles with replies at identical upper-layer sounding time. Use listening feedback to decide whether the one-note replies need more variety.

### I3 — Thematic Journey

- Bring an earlier theme back in simpler form during Resolution.
- Evaluate long-form musical development before adding a Memory parameter.

### Later investigations

- Try a Contemplative Soloist if there is a clear role for longer phrases.
- Revisit memory libraries, larger candidate searches and adaptive runtime planning when a specific listening problem justifies them.

## 20. Final instructions

Do not implement all milestones simultaneously.

Start with baseline diagnostics and the melodic generation improvements.

The existing chord progression engine, Bass and Drums are already musically useful and should not be destabilised unnecessarily.

Prioritise a small number of genuinely expressive melodic styles over a large number of superficially different generators.

Report architectural decisions, simulation results, known limitations and representative MIDI examples after each milestone.

The objective is for Atomsphere to develop musical ideas, recognise their relationships, remember its own past and produce compositions with a coherent sense of musical identity.

It should sound less like eight independent generative instruments and more like an ensemble of musicians playing together.
