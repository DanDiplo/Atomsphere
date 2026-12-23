# Atomsphere — UI redesign brief

**Small particles. Infinite soundscapes.**  
Target: existing JUCE VST3 MIDI generator, Windows x64 / REAPER 7.x.

## Objective
Redesign the working plugin into a distinctive, professional musical instrument. Preserve existing musical behaviour, parameter IDs, automation, state persistence and MIDI routing. This is a presentation and usability project, not a rewrite of the generation engine.

## Original editor
The original editor used generic controls, uniform grey buttons and a compact view of Orbital activity and recent MIDI.

## Proposed interface
![Main interface concept](01-main-interface.png)

The mock-up is illustrative and includes simulated playback data and some proposed features. Inspect the actual implementation before deciding which controls to expose. Do not add non-functional controls merely to match the reference. In particular, Tension, Gravity, Memory, harmony readouts and Panic should appear only if supported or implemented as separately agreed enhancements.

## Design direction: celestial minimalism
Combine premium audio software, scientific visualisation and ambient generative art. Sophisticated, spacious, organic and contemplative. Avoid imitation hardware, excessive borders, exaggerated gradients and distracting animation.

| Token | Colour |
|---|---|
| Main background | `#10131D` |
| Panel | `#1A2030` |
| Primary accent | `#AB99EA` |
| Primary text | `#E8EAF4` |
| Secondary text | `#929AB1` |
| Borders | `#31394B` |
| Foundation | `#A99BE8` |
| Drone | `#739CCB` |
| Particles | `#E6C283` |
| Motif | `#79C7AC` |
| Pulse | `#D789AD` |
| Ethereal | `#8BCDDC` |
| Bass | `#E6A18D` |
| Drums | `#C8A7E7` |
| Motion | `#B0B246` |
| Disabled | `#777E96` |

Use Space Grotesk for branding and prominent headings, Inter for ordinary controls, and tabular numerals for values, subject to licensing. Centralise palette, typography, spacing and corner radii as design tokens. Use a consistent icon style. Prefer subtle surfaces over outlines everywhere.

## JUCE implementation
Create a custom `LookAndFeel_V4` implementation. Build reusable components for rotary macros with integrated values, toggle switches, primary/secondary buttons, preset selectors, orbital cards, activity and status indicators, headings, tooltips and numeric editors. Preserve existing parameter attachments and automation. No web views or browser dependencies. Use JUCE Graphics and custom component painting initially; introduce GPU dependencies only if justified by profiling.

## Layout
Target approximately 1100 × 790 logical pixels initially; make the editor resizable with sensible minimum dimensions. Adapt to Windows DPI scaling. Use JUCE FlexBox, Grid or another maintainable responsive approach.

1. **Header:** branding, preset selector, open/save Universe, generation state.
2. **Musical context:** available key, scale, chord, tempo, evolution and seed. Retain precise seed entry and roll action; remove unnecessary increment/decrement buttons if equivalent access remains.
3. **Performance macros:** large rotary controls with visible values, starting with existing Energy, Space and Evolution. Additional macros only if supported.
4. **Orbitals:** nine slots with clear selection and active/inactive state.
5. **Nucleus:** large animated representation of musical activity.
6. **MIDI Field:** wide rolling MIDI history.
7. **Footer:** capture duration/export, Journey mode and duration, settings, reduced motion and available panic control.

Keep detailed Orbital configuration in a contextual editor or expandable panel. All current controls must remain accessible, including enable, solo and lock variation, seed roll, Genesis, Journey and capture.

## Controls and Orbitals
![Controls and Orbital cards](02-controls-and-orbitals.png)

Replace grey selector buttons with colour-coded cards. Include name, generator type or short subtitle, MIDI channel, enabled state, actual MIDI activity, mute/solo and lock where applicable. Keep inactive slots visible but subdued. Clicking a card selects it and opens detailed configuration. Distinguish disabled, muted, selected, soloed and locked states using labels/icons in addition to colour. Use the same layer colours in the timeline and Nucleus; assign duplicate generator slots distinguishable identities if necessary.

Rotary controls should support dragging, precise numerical entry, reset to default, keyboard interaction and DAW automation. Creative actions such as Genesis should have stronger visual emphasis than opening or saving files. Use clear hover, focus, pressed and disabled states.

## Nucleus visualisation
![Nucleus visual reference](03-nucleus.png)

Make this the signature visual feature. Render a luminous central nucleus with coloured orbital paths and particles. Keep animation calm and restrained. The reference is a static recreation of the animated concept, not a source of actual MIDI activity.

| Musical event | Visual response |
|---|---|
| Note on | Particle appears or brightens |
| Velocity | Brightness and size |
| Note duration | Particle lifetime |
| Pitch | Position or radial displacement |
| Chord change | Subtle nucleus colour transition |
| Energy | Overall intensity |
| Tension (if available) | Orbital eccentricity |
| Evolution | Gradual trajectory changes |
| Silence | Particles fade |

Use subtle trails, glow and smooth interpolation. Aim for approximately 30 FPS; preserve reduced-motion mode and stop unnecessary animation when hidden. Show a calm idle state rather than invented activity. Visualisation must never influence musical generation. Consider an enlarged Observatory mode later.

## MIDI Field
![MIDI field visual reference](04-midi-field.png)

Replace the basic grid with a scientific signal monitor / piano-roll hybrid: named lanes, consistent colours, subtle time grid, note duration, velocity-dependent opacity, pitch-dependent vertical position within lanes where practical, and a clear live playback edge. Consider selectable 16-second, 60-second and 5-minute views where history supports them. Clicking a lane may select its Orbital. Clip notes correctly at the history boundaries and represent sustained notes accurately. Provide an intentional idle state.

## Genesis and feedback
Genesis should feel like a creative action. When invoked, briefly contract/expand the Nucleus or show a restrained ripple; update the seed and regenerated layers, with locked layers unchanged according to existing musical semantics. Respect reduced motion. Provide clear feedback for capture/export, preset changes, toggling and parameter adjustments. Avoid modal dialogs for routine parameter editing.

## Performance and thread safety
All drawing and animation must run outside the real-time callback. Do not introduce allocation, blocking locks, disk access or GUI calls into real-time MIDI processing. Use bounded, thread-safe event transport or snapshots. Cache expensive static graphics; repaint only affected areas when practical. Verify behaviour with editor open and closed, during long playback, and during offline rendering. Visualisation must be observational and never affect output or timing.

## Accessibility and usability
Readable text and appropriate contrast; keyboard interaction; visible focus; useful tooltips; labels as well as colours; precise numeric entry; reduced motion; high-DPI rendering; all controls reachable at minimum editor size. Keep the main performance screen uncluttered.

## Implementation phases
- **UI1 — Design system:** inspect current UI, implement tokens, font handling and LookAndFeel; restyle existing controls without changing behaviour.
- **UI2 — Layout and controls:** reorganise functional regions, implement macro knobs and Orbital cards, retain all existing features.
- **UI3 — Musical visualisation:** enhance Nucleus and MIDI Field using actual events; implement idle and reduced-motion states.
- **UI4 — Refinement:** responsive resizing, typography, alignment, accessibility, hover states and profiling. Test in REAPER at several Windows scaling settings.

## Acceptance criteria
- Cohesive and distinctive professional instrument appearance.
- All existing functionality and state available; no fake controls.
- Intuitive live performance workflow and consistent Orbital colours.
- Nucleus and MIDI Field accurately reflect musical events.
- Parameter IDs, automation and project state remain compatible.
- No regression in MIDI generation, timing, stability or note cleanup.
- No real-time performance regression; test with editor open/closed.
- Provide idle and active screenshots after significant milestones, along with test results and known limitations.

## Later ideas (not required for initial redesign)
- Observatory Mode: immersive enlarged Nucleus.
- Universe Browser: preset constellations with generated orbital identities.
- Performance Field: XY pad for morphing combinations of performance macros.

## Instructions to Codex
Read this brief and inspect the existing plugin before changing code. Treat the visuals as design references, not pixel-perfect requirements. Start with UI1; report implementation decisions, existing components that can be reused and any unsupported features before exposing new controls. Deliver incrementally and verify in REAPER. Prioritise custom controls, colour-coded Orbitals and Nucleus visualisation.

## UI1 implementation

The existing editor uses a shared celestial palette and a JUCE LookAndFeel with embedded Inter Medium and Space Grotesk. The VST3 bundle includes both font licences. [Inter 4.1 release](https://github.com/rsms/inter/releases/tag/v4.1)

Energy, Space and Evolution support drag, keyboard adjustment, direct numeric entry and double-click reset.

Orbital rows show generator, output channel, activity and Off, Solo or Lock status. Generator colours follow the assigned role across the rows, Nucleus and MIDI field. Bass uses a muted coral. The parameter attachments and MIDI routing are the same as before.

## Performance layout and live MIDI

The default editor size is 1100 × 790. Selecting an Orbital highlights its card, Nucleus ring and MIDI lane. **Orbital settings** opens the routing and modulation editor in the macro area and keeps both live displays visible.

The MIDI Field shows the last 16 seconds by Orbital. The horizontal bars show emitted note durations. Pitch sets the vertical position within a lane, and velocity affects brightness. The Nucleus uses the same note history and active Orbital state. Reduced motion keeps particle positions fixed and refreshes the timeline in one-second steps.

## Playing and editing in the current build

![Compact Chords view during a High Cloud performance](05-chords.png)

**Live**, **Chords** and **Conductor** share one area. A tab changes what the musician sees. A switch such as Solo or Journey mode changes the performance. Fixed tab names keep the active view visible, including when moving between CC settings and Expression. This follows the [NN/g guidance on related views](https://www.nngroup.com/articles/tabs-used-right/).

Two plug-in references informed the design. [Scaler 3's Main Track](https://downloads.scalermusic.com/Scaler-3_User_Guide.pdf#page=13) places the progression in reading order. [FabFilter Pro-Q's piano display](https://www.fabfilter.com/help/pro-q/using/overview) lets a musician change how the same space is used. For Atomsphere, the performance task is anticipating the next change while playing with both hands. The current chord gets the largest type and a fixed position. Each card shows chord tones and timing. The Journey timeline stays in place.

Double-click the selected Orbital to open or close its editor. A different row switches the editor to that part. The visible Orbital settings button offers the same action without a double-click. Compact temporarily expands for editing and restores its previous height when the panel closes.

### Footer and Universes

The footer stays visible in Compact. The left panel shows the MIDI available for export within the chosen window. The centre panel shows which part the Musical Director has brought forward. The right panel shows Endless playback until Journey mode is enabled, then reveals duration, Harmonic arc, Shape and progress. Reduced motion sits beside Compact.

![Universes browser in Compact with example files](06-universes.png)

**Universes** in the header groups file commands with search, recent files and favourites. One click selects a row for inspection. Double-click, Enter or **Load selected** applies it to the current A/B side. **Forget** removes the listing and leaves the file on disk. The screenshot uses a temporary index with sample names.

### Orbital settings

![Drums with kit mapping, MIDI template and expression controls](07-orbital-drums.png)

The three panels replace the macro row without moving the Orbital list or the performance display. Musical choices stay on the left, output in the centre and Expression or CC settings on the right. The left heading echoes the selected part's colour and number. Changing the generator in a slot also changes its tools.

![Modulation on CC11 takes priority over Swell](07-orbital-cc.png)

The output panel flags shared channels and CC11 conflicts. The Expression tab names each paused gesture. The player can adjust its stored amount before changing the routing.

### Next usability checks

- Ask a player to join mid-piece without touching the mouse. Check that the countdown is legible at playing distance and that the beat dots distinguish the downbeat.
- Ask a new user to save a setup, export the last five minutes and recall a favourite. Check that they can distinguish the two save actions and browse without interrupting playback.
- Try the smallest supported window at high display scaling. Prioritise readable chord symbols, the current Orbital and the next change over secondary labels.
