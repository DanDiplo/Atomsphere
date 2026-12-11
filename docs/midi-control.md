# Atomsphere — Conductor MIDI Performance System

## Objective

Implement an optional incoming MIDI control system called Conductor.

Conductor allows musicians to control and perform Atomsphere using external MIDI keyboards, pad controllers, control surfaces and DAW MIDI items.

Incoming MIDI notes are performance commands, not musical notes to be incorporated into the generated harmony.

Preserve Atomsphere's existing autonomous generation behaviour when Conductor is disabled or no MIDI input is received.

## 1. MIDI input

- Configure the JUCE plugin to accept MIDI input while retaining its existing multi-channel MIDI output.
- Inspect the current VST3 configuration and verify MIDI input support in REAPER 7.x.
- Support MIDI note-on, note-off and continuous controller messages.
- Treat note-on with zero velocity as note-off.
- Default to MIDI input channel 16.
- Allow the input channel to be configured, including an Omni option.
- Conductor must be disabled by default for existing projects.
- Consume incoming control messages rather than passing them through to generated instrument tracks.
- Do not interpret incoming notes as chords or harmonic material.
- Prevent MIDI feedback loops.
- Preserve existing plugin identifiers, parameter identifiers and project compatibility.

## 2. Mapping system

Implement a configurable mapping system connecting MIDI messages to internal parameters, commands and gestures.

Each mapping should contain:

- MIDI message type.
- MIDI channel.
- Note number or CC number.
- Target parameter, command or gesture.
- Mapping behaviour.
- Minimum and maximum output values.
- Optional inversion.
- Optional velocity sensitivity.
- Execution quantisation.
- Optional ramp duration.
- Enabled state.

Use stable internal identifiers for mapping targets.

Support mapping multiple MIDI controls to a single target and, where appropriate, a single input to multiple coordinated targets.

Detect and clearly identify conflicting mappings.

## 3. Mapping behaviours

Support:

- One-shot trigger.
- Toggle.
- Momentary while held.
- Absolute parameter value.
- Velocity-scaled parameter value.
- Parameter increment.
- Parameter decrement.
- Parameter ramp.

Continuous MIDI CC mappings should support configurable ranges and inversion.

Support soft takeover or pickup behaviour for physical controls to prevent abrupt parameter jumps.

Relative encoders may be implemented subsequently.

Ensure repeated note-on messages, missing note-offs and transport discontinuities cannot leave momentary controls indefinitely active.

## 4. MIDI Learn

Provide MIDI Learn functionality for compatible parameters and commands.

Suggested interaction:

1. Right-click a parameter or action.
2. Select MIDI Learn.
3. Move a physical control or press a MIDI key.
4. Capture the next suitable MIDI message.
5. Create or update the assignment.
6. Provide visible confirmation.

Allow mappings to be edited and removed.

Provide a timeout and cancellation mechanism.

Learning a MIDI message should not inadvertently execute the action being learned.

Display the assigned MIDI channel and message in tooltips or parameter context menus.

## 5. Continuous parameter control

Initially support existing applicable global macros and Orbital parameters.

Examples include:

- Energy.
- Space.
- Evolution.
- Orbital density.
- Orbital velocity.
- Tension.
- Gravity.
- Memory.
- Humanity.
- Bass melodic movement.
- Groove tightness.
- Drum density.
- Syncopation.

Only expose targets that are actually implemented.

Ensure MIDI-controlled parameters remain consistent with the GUI, state persistence and DAW automation.

Define precedence between incoming MIDI control, DAW automation, Journey evolution and manual adjustments.

Avoid parameter feedback loops and excessive host automation notifications.

For the initial version, MIDI-controlled values should use the existing parameter model wherever practical.

## 6. Discrete musical commands

Provide an extensible command registry.

Initial commands should include, where supported:

- Generate new Universe.
- Roll seed.
- Regenerate selected Orbital.
- Regenerate all unlocked Orbitals.
- Toggle individual Orbital.
- Solo individual Orbital.
- Lock or unlock individual Orbital.
- Freeze or unfreeze harmony.
- Request new harmony.
- Request motif mutation.
- Request bass embellishment.
- Request drum fill.
- Toggle generation.
- Start or restart Journey.
- Export or mark MIDI capture.
- Panic.

Commands must respect existing lock behaviour unless explicitly configured otherwise.

File operations and other potentially blocking actions must be deferred outside the real-time processing callback.

## 7. Musical quantisation

Support execution timing options:

- Immediate.
- Next beat.
- Next bar.
- Next phrase.
- Next chord boundary.
- Next evolution phase.

Use the existing musical clock and scheduling infrastructure.

Commands should be queued until their execution boundary.

Expose pending commands to the GUI.

Provide a way to cancel pending commands.

Prevent incompatible queued commands from creating unexpected musical behaviour.

Define deterministic ordering when multiple commands execute at the same musical position.

Panic should always execute at the earliest safe processing opportunity.

## 8. Parameter ramps

Support gradual transitions triggered by MIDI commands.

Each ramp should specify:

- Target parameter.
- Target value.
- Duration in beats or bars.
- Interpolation curve.
- Optional return value.
- Behaviour if another command affects the same parameter.

Support linear and smooth interpolation initially.

Ramps should operate in musical time, follow host tempo changes and integrate with the existing Journey system.

Avoid abrupt jumps when a ramp is interrupted.

## 9. Performance Gestures

Introduce an extensible Gesture system.

A Gesture represents a coordinated musical intention rather than a single parameter adjustment.

Suggested factory Gestures:

- Emergence.
- Build.
- Breakdown.
- Release.
- Bloom.
- Darken.
- Suspension.
- Rhythmic Shift.
- Dissolve.
- Rebirth.

A Gesture may:

- Ramp multiple parameters.
- Enable or disable Orbitals.
- Request phrase mutations.
- Modify harmonic behaviour.
- Introduce or withdraw rhythmic complexity.
- Apply temporary parameter overrides.
- Queue actions at different musical boundaries.

Gestures should respect locked parameters and Orbitals.

Do not implement them simply as abrupt preset replacements.

Use the existing evolution and Journey infrastructure where possible.

## 10. Mapping profiles

Provide independent MIDI mapping profiles.

Profiles should:

- Be independent of musical Universes.
- Support named save and load operations.
- Use versioned JSON for external export and import.
- Persist active mappings with the DAW project.
- Include factory mappings for keyboard and pad-based performance.
- Remain compatible with existing presets.

Loading a Universe must not silently replace the user's MIDI controller mappings.

Provide a clear distinction between global profile preferences and project-specific mappings.

## 11. User interface

Add a Conductor control to the existing Atomsphere interface.

Reuse the existing celestial minimalist design system.

Provide a dedicated panel containing:

- Conductor enable switch.
- MIDI input channel selection.
- MIDI activity indicator.
- Current mapping profile.
- Mapping table.
- Add, edit and remove mapping actions.
- MIDI Learn.
- Last received MIDI message.
- Pending musical commands.
- Active ramps and Gestures.
- Profile import and export.

Make the panel optional and collapsible.

Do not clutter the primary musical interface when Conductor is disabled.

Provide appropriate visual feedback when MIDI commands are received, queued and executed.

## 12. REAPER integration

Verify incoming MIDI control in REAPER 7.x on Windows.

Test with:

- A physical MIDI keyboard.
- MIDI CC messages from a controller.
- MIDI notes in a REAPER MIDI item.
- MIDI CC events in a REAPER MIDI item.
- Existing eight-channel generated MIDI routing.
- Offline rendering.
- Project save and reload.
- Transport stop, seek and loop.
- DAW automation running alongside Conductor.

VST3 MIDI CC behaviour must be verified with the actual JUCE version and host rather than assumed.

Update the sample REAPER project and documentation with recommended control routing.

## 13. Real-time safety

Maintain all existing real-time safety requirements.

- No blocking locks in the processing callback.
- No dynamic allocation for mapping lookup or command scheduling.
- No file access from real-time processing.
- Use bounded command queues.
- Separate incoming control events from generated MIDI events.
- Preserve sample offsets for incoming messages where available.
- Apply deterministic scheduling.
- Communicate GUI updates through appropriate thread-safe mechanisms.
- Safely handle mapping changes during playback.

Ensure identical seeds, initial state and recorded MIDI control events produce equivalent musical output during deterministic playback and offline rendering.

## 14. Testing

Implement automated tests for:

- MIDI note and CC mapping.
- Channel filtering.
- Toggle and momentary behaviour.
- Velocity scaling.
- Parameter range mapping.
- Pickup behaviour.
- Quantised execution.
- Parameter ramps.
- Gesture scheduling.
- Mapping persistence.
- Conflict handling.
- Missing note-offs.
- Transport discontinuities.
- Simultaneous MIDI commands.
- Queue overflow handling.
- Prevention of control-message leakage.
- Compatibility with existing autonomous generation.

Verify that Conductor does not alter the output of existing Universes when disabled.

## 15. Implementation milestones

### C1 — Technical feasibility

Enable MIDI input and verify note-on, note-off and CC reception in REAPER.

Implement a minimal MIDI activity monitor.

Confirm generated MIDI output remains unaffected.

### C2 — Basic performance mapping

Implement note triggers, CC parameter control, momentary and toggle behaviour, mapping persistence and MIDI Learn.

### C3 — Musical scheduling

Implement quantised commands, pending command feedback and parameter ramps.

### C4 — Conductor interface

Implement the complete mapping panel, profile management and visual feedback.

### C5 — Performance Gestures

Implement coordinated, musically meaningful Gestures integrated with Journey, Harmony and the Orbital system.

### C6 — Validation and refinement

Test live performance, recorded control sequences, offline rendering, automation coexistence and long-running sessions.

Document limitations and provide example REAPER MIDI control items.

## Final objective

Conductor should enable the musician to perform Atomsphere without needing to play conventional musical notes.

The musician should be able to introduce layers, evolve melodies, reshape harmony, alter rhythmic intensity and conduct the development of an entire ambient composition using MIDI performance commands.

The result should feel like conducting a living musical ecosystem rather than remotely operating a collection of software switches.