# Atomsphere User Manual

[Project overview](../README.md) · [Listening examples](performance-guide.md) · [Troubleshooting](#troubleshooting)

Atomsphere generates ambient MIDI as your DAW plays. Its eight **Orbitals** can play sustained harmony, drones, melodies, rhythmic accents, bass and drums. They share the same harmonic palette, and you can route each one to a different instrument. The instruments supply the sound, envelopes and effects. Atomsphere follows the host tempo and phrases in 4/4.

## Contents

- [Get started in REAPER](#get-started-in-reaper)
  - [Play along with Chords](#play-along-with-chords)
  - [Monitor MIDI with Live](#monitor-midi-with-live)
- [Use Atomsphere in another DAW](#use-atomsphere-in-another-daw)
- [Shape the harmony and activity](#shape-the-harmony-and-activity)
- [Set up your Orbitals](#set-up-your-orbitals)
  - [Shape expression](#shape-expression)
  - [Send MIDI CC modulation](#send-midi-cc-modulation)
- [Add bass and drums](#add-bass-and-drums)
- [Play a Journey](#play-a-journey)
- [Perform with Conductor](#perform-with-conductor)
- [Save settings and export MIDI](#save-settings-and-export-midi)
- [Generate MIDI from the command line](#generate-midi-from-the-command-line)
- [Troubleshooting](#troubleshooting)

## Get started in REAPER

### Load the VST3

The setup below uses 64-bit REAPER on Windows. If you already have the Atomsphere VST3 bundle, start at step 2.

1. To build from source, follow the [Windows build requirements](../README.md#build-the-vst3-on-windows) and run `./scripts/build-windows.ps1` in PowerShell from the Atomsphere folder.
2. In REAPER, open **Options → Preferences → Plug-ins → VST**. Add the folder containing the `Atomsphere.vst3` bundle to the scan paths and rescan. For a Release build from this repository, that folder is `build/windows-x64/Atomsphere_artefacts/Release/VST3`.
3. Open the [six-Orbital starter project](../templates/reaper/Atomsphere-M3.rpp). Open **FX** on the **Atomsphere** track and select the plug-in. Check that **Generate** is on and press **Play** in REAPER.
4. Listen to the six ReaSynth tracks. Try raising **Space** to leave more room between events, then select **Motif** and use **Solo** to hear its phrases on their own. Turn Solo off to hear the full arrangement again.

Replace the ReaSynth instances with instruments of your choice. Try a polyphonic pad for Foundation, a mellow sustained patch for Drone, and a pluck for Particles. Use the instrument's release and reverb settings to shape how the notes fade.

You can also audition the [eight-minute Dorian Drift MIDI example](../examples/Atomsphere-Dorian-Drift-Six-Orbitals.mid) directly. Import it to separate tracks at 64 BPM and assign an instrument to each part.

### Route MIDI in your own project

1. Insert Atomsphere on a source track. Add an instrument on a separate receiving track for each part you want to hear.
2. Open the source track's routing window and add a send to the receiving track. Set **Audio** to **None**. For Foundation at its default setting, set **MIDI** to **1 → 1**. For Drone, use **2 → 1**. Repeat with each Orbital's output channel on the left and the instrument's listening channel on the right.
3. Press **Play** and check that each instrument receives its part. If you change an Orbital's **MIDI channel**, update the left-hand channel on its REAPER send. Use a separate output channel for each part you want to mix independently.

### Read the performance view

Use **Live**, **Chords** and **Conductor** above the performance area to switch views. Changing views preserves the music, routing and MIDI assignments. **Live** is the default when you open the editor.

![Live view with eight Orbital rows at left, the Nucleus in the middle and the MIDI Field at right](interface/08-live.png)

This example uses [High Cloud · Waves](../examples/High-Cloud-Waves.atomsphere). Follow the coral Bass row across to lane 7 to see where its notes line up with the shorter drum hits in lane 8. The timeline below shows how far the piece has progressed through the Journey.

Click **Compact** above the Orbital list to hide the harmony controls and macros. Click it again to restore the full view. Opening Orbital settings temporarily expands a compact window. Closing settings returns it to Compact.

### Play along with Chords

![Compact view showing B-flat major nine followed by B-flat and Fsus2, with two bars and three beats remaining](interface/05-chords.png)

Select **Chords** to replace the Nucleus and MIDI Field with a chord chart. With the transport stopped, **At cursor** previews your starting point if the host supplies a position and the score is ready. Keep Generate on. Hosts that pause plug-in processing while stopped may need playback to refresh the display.

During playback, **Now** shows the chord symbol, its chord tones and the number of bars and beats left, including the current beat. The highlighted dot marks the beat in Atomsphere's four-beat bar. **Next** and **Then** show the following two chords and how long each lasts. The note names cover the chord, including tones that a particular voicing may omit. Try holding a note that the current and next chords share.

The guide follows the prepared progression and updates when you seek or a new harmony takes effect. In Endless it wraps to the start. In Journey it stops at the end of the piece. Upcoming changes assume the current tempo and progression. DAW loop points and future automation can change what actually plays.

### Monitor MIDI with Live

While the transport runs, the Nucleus shows the selected Orbital's activity. **Waiting** means the part is between attacks. **Solo muted** means another Orbital has Solo enabled. **Energy**, **Space**, **Density**, **Evolution**, **Journey** or **Director** identifies why the last attack was skipped. Recent controller values and channel pressure (**AT**) appear alongside the status. They show the MIDI sent by Atomsphere. The receiving instrument controls how it sounds.

The panel above the macro dials shows the current harmony and host tempo. The **Nucleus** visualises sounding Orbitals, and the **MIDI Field** shows the last 16 seconds of note activity in numbered lanes. Click an Orbital to select its lane and controls. **Reduced motion** beside **Compact** holds the particle positions steady and refreshes the timeline once per second. **Help** in the header opens a quick guide inside the plug-in.

## Use Atomsphere in another DAW

REAPER is the tested host and the bundled projects are REAPER templates. In another Windows DAW, look for support for loading 64-bit VST3 plug-ins and routing a plug-in's generated MIDI to an instrument. To route the full ensemble in one instance, the DAW also needs to preserve the MIDI output channels and let you route each channel to its own instrument.

Start with one instrument. Load Atomsphere, solo Foundation, route the plug-in's MIDI output to the instrument, then turn on **Generate notes** and start the transport. Once that works, add the other Orbitals and route them by channel if your DAW supports it.

Ableton Live, for example, exposes a VST plug-in's MIDI output but merges the channels when routing between tracks. For separate instruments in a host that merges channels, try one Atomsphere instance per instrument with only the intended Orbital enabled. You can also export the ensemble as a MIDI file and import its parts as separate tracks. [Ableton's MIDI output guide](https://help.ableton.com/hc/en-us/articles/209070189-Accessing-the-MIDI-output-of-a-VST-plug-in)

## Shape the harmony and activity

Choose a factory preset to start with its harmonic palette. Under **Tonal Centre / Scale**, you can change the root and scale independently. Each custom choice stays in effect when you switch presets. Choose the entry marked **(preset)** in either selector to follow the selected preset again.

| Factory preset | Tonality |
| --- | --- |
| Dorian Drift | D Dorian |
| Lydian Glass | C Lydian |
| Minor Stillness | A natural minor |
| Afterglow | E-flat major |
| Estuary | G Mixolydian |
| Nightfall | F-sharp natural minor |
| High Cloud | B-flat Lydian |
| Umbra | E Phrygian |

| Control | What happens as you turn it up |
| --- | --- |
| **Energy** | More optional notes and stronger accents come through. Foundation chords stay steady. |
| **Space** | Optional events thin out, leaving longer gaps. |
| **Evolution** | More variations surface, including alternate Motif notes, Particle octave shifts and drum fills. |
| **Tension** | The harmony favours less settled chords. |
| **Gravity** | The harmony is drawn more strongly towards the tonal centre. |

Drag a dial or click its value to enter a number from 0 to 100. Double-click a dial's ring to reset it. On **Tension** and **Gravity**, this restores the preset value and shows the **Preset** indicator. Harmony changes take over at a bar boundary once ready.

### Repeat a chord progression

Choose **Cycle** beside the scale in the full editor. **Free** keeps the original unfolding harmony and is the default for existing projects. **2 chords**, **4 chords** and **8 chords** repeat a progression with four bars per chord. **Auto** chooses one of those lengths from the harmonic seed and can change it after several repeats.

Try **Dorian Drift**, **4 chords**, **Evolution 50** and **64 BPM**. Each pass lasts one minute. The chords and voicings repeat for three passes. On the fourth, the ending changes. That new version repeats before an inner chord changes. Bass, Pulse and the other Orbitals keep their own rhythms.

| Evolution | When the progression changes |
| --- | --- |
| 0–24 | Keep repeating the same chords |
| 25–49 | After four passes |
| 50–74 | After three passes |
| 75–100 | After two passes |

**Harmonic arc** brings back the opening progression at Resolution and holds the opening chord at the end. This can shorten a cycle. Changes to Cycle or the Evolution range prepare a new score at the current song position, so the result can change from the next available bar.

[Compare fixed and evolving harmony in REAPER](../examples/Atomsphere-Harmonic-Cycle-AB.rpp). Press **T** on Foundation and replay from **3:37.5**. At **3:45**, A ends the progression on Dsus2 and B uses Am. At **6:30**, B changes the third chord. Both takes share Rolling bass, Spin, Drone and Drums to isolate the harmony.

### Create a variation with Genesis

Enter a **Genesis seed** and click **Genesis** to choose variations for the current palette. Use the same seed and starting setup to repeat those choices. **Roll seed** supplies a different seed for the next Genesis and also changes the seed used by Journey. Genesis preserves MIDI routing and locked Orbitals. With an enabled Orbital locked, it also preserves the global macros.

## Set up your Orbitals

Click a slot to access **Enabled**, **Solo** and **Lock variation**. Double-click it to open its settings. Double-click the selected slot again to return to the macros, or select another slot to keep editing. The **Orbital settings** button also opens and closes the panel. The slot numbers identify the parts in the interface. The **MIDI channel** setting determines where each part is sent.

![Orbital 4 set to Motif with Thematic enabled and Natural expression](interface/07-orbital-motif.png)

- **Left** – Choose the generator and a variation, style or groove. Motif offers **Thematic**, Particles offers **Reply to Motif** and Pulse offers **Spin**. Bass and Drums share the **Steady groove** switch. For Motif and Pulse the heading shows which take you are editing.
- **Output** – Set the channel, density, velocity trim and octave. For Drums, the panel replaces Octave with **Kit mapping** and **MIDI template**.
- **Right** – Start with **Expression** or choose **CC settings**. Changing Orbitals keeps the same tab open.

| Slot | Default channel | Generator | Part |
| --- | ---: | --- | --- |
| 1 | 1 | Foundation | Sustained chords that hold shared tones across changes |
| 2 | 2 | Drone | Low pedal tones and occasional octave reinforcement |
| 3 | 3 | Particles | Sparse high notes drawn from the harmony |
| 4 | 4 | Motif | Recurring melodic phrases with variations |
| 5 | 5 | Pulse | Rhythmic accents with shifting subdivisions |
| 6 | 6 | Ethereal | Slowly arriving high notes and occasional two-note voicings |
| 7 | 7 | Bass | Optional monophonic bass line |
| 8 | 8 | Drums | Optional percussion using a factory groove or imported MIDI loop |

Slots 7 and 8 start disabled in a fresh instance. You can assign any generator to a slot and use the same generator in multiple slots. If any enabled Orbitals are soloed, only those Orbitals play.

- **Density** controls how much of the selected part comes through.
- **Octave** transposes the part in octaves. For drum pitches, use **Kit mapping**.
- **Velocity trim** adds or subtracts MIDI velocity. Use the receiving instrument or mixer for audio gain.
- **Regenerate** advances to the next variation, take, style or groove for the selected generator.
- **Lock variation** keeps the current variation and protects the part from Genesis and arrangement changes made by Journey and Musical Director. Locked Orbitals still release at the Journey end.

### Choose a style or take

| Generator | Choices |
| --- | --- |
| Foundation | **Original**, **Looser** and **Loosest** progressively spread chord entrances and vary attack velocities. |
| Drone, Particles, Ethereal | **Original**, **Alternate A** and **Alternate B** give different seeded versions over the same harmony. |
| Motif | **Classic**, **Short phrases**, **Long phrases**, **Call and response**. Each has three takes. |
| Pulse | **Classic**, **Straight**, **Triplet**, **Syncopated**. Each has three takes. |
| Bass and Drums | See [Add bass and drums](#add-bass-and-drums). |

Turn on **Thematic** for Motif to develop fragments and alternate endings across the performance. Turn on **Reply to Motif** for Particles to occasionally echo a Motif ending an octave higher and a little quieter. Unlocked Particles and Ethereal also soften around nearby Motif notes.

### Spin a repeating Pulse figure

Double-click Pulse, enable the Orbital and tick **Spin**. Start with **Classic** at 70% Density and Evolution below 60. A five-note pattern repeats in eighth notes. Its accent moves across the beat, and the pitches stay in the selected scale as the chords change. In D Dorian the first take plays D, A, E, F, A.

**Regenerate** cycles through five, three and seven notes. **Straight** slows the grid to quarter notes, **Triplet** plays three notes over two beats and **Syncopated** spaces attacks by 3, 3 and 2 eighth notes. Raise Evolution to 60 or more to change the second note every eighth cycle. Reduce Density for a sparser version of the same figure. Journey adds and removes repeating steps as it unfolds.

[Compare Classic and Spin in REAPER](../examples/Atomsphere-Pulse-Spin-AB.rpp). Play from **5:45**, then press **T** on the selected Pulse item and replay. Try **7:45** to hear the pattern carry the quieter bar at **7:56**. Both takes share seven backing tracks, including Dub Bounce with Steady groove.

### Shape expression

Double-click an Orbital and open **Expression**. **Natural** sets a starting point for that part. **Reset** clears its expression. On pitched parts, Dynamics shapes velocity, Humanise varies touch and timing, Note length shortens selected releases, Swell moves CC11 and Aftertouch sends channel pressure. Drums have their own Dynamics, Humanise, Feel, Accent and Finesse controls.

With **Musical Director** enabled, try **Natural** on Foundation, Particles, Bass and Drums. Foundation can dip under a Motif, Particles can brighten when they lead, and quieter passages can soften drum attacks and let bass notes ring longer. Pressure follows the activity of the part. These changes stay within the expression settings you enable. Lock variation protects an Orbital from these Director adjustments.

If **Output** shows **Shared channel**, give the part its own MIDI channel to hear Swell and Aftertouch. Soloing a part also removes the conflict if no other soloed part shares its channel. If **CC11 overrides Swell** appears, choose a different CC number or switch off CC modulation. The affected amounts stay editable while paused.

### Send MIDI CC modulation

![The CC settings tab with CC11 enabled. The Output panel warns that CC11 overrides Swell.](interface/07-orbital-cc.png)

Choose **CC settings** beside **Expression**. Switching tabs leaves both types of modulation running, so you can keep a filter moving while shaping a phrase. **Test CC1 across Orbitals** is a routing diagnostic shared by all parts. It skips channels already modulating CC1.

In **Orbital settings → CC settings**, enable **CC modulation**. Choose the **CC number**, **Low** and **High** values, a **Cycle (beats)** length and a waveform. The five shapes are Triangle, Sine, Rising saw, Falling saw and Square. New settings default to CC1 and Triangle. Set up the receiving instrument to use that CC, for example to move a filter or add vibrato. If two active Orbitals send the same CC on the same channel, the lower-numbered Orbital supplies the modulation.

## Add bass and drums

Use the [Bass starter project](../templates/reaper/Atomsphere-Bass.rpp) for an existing **7 → 1** send, then enable **Orbital 7**. For drums, choose **Drums** in **Orbital 8**, enable it and create an **8 → 1** MIDI-only send to a drum instrument listening on channel 1. The [Conductor project](../templates/reaper/Atomsphere-Conductor.rpp) already has all eight sends. Replace its Drums track's ReaSynth with a drum kit. For straight playback, mute the **Conductor | MIDI controls** track.

### Bass styles and rhythm presets

Bass plays a single note at a time, between MIDI notes 28 and 43 before octave transposition. **Dub** leaves room for sustained anchors and offbeat replies. **Trip-hop** adds laid-back passing and ghost notes. **Progressive** uses a repeating line with octave movement and pickups. **Dub Bounce** answers the late kick, and **Ambient Flow** groups eighth notes in a rolling 3+3+2 pattern.

For a hypnotic bass line, choose either style directly in Bass or use its **Rhythm preset** to pair it with **Four on the Floor**. Both follow the host beat. Neither analyses the kick track. A short-release bass sound keeps the gaps clear.

- **Offbeat** plays the current chord root halfway between each pair of kicks. Try 64 BPM and Density around 50%.
- **Rolling** holds the key’s tonic while the chords move. Start at 40% Density for a short offbeat. Raise it to 60% to add a quiet sixteenth before each offbeat, then to 92% for another after it. Use Energy of at least 48 and Space of 60 or less to hear all three notes per beat.

Both styles keep the same positions as Density changes. At Evolution 60 or more, the final note of a four-bar phrase can briefly move to the fifth. For host automation, **Beat bass** selects Offbeat or Rolling. Set it to **Use Bass style** to return to the existing Bass style and Variation controls.

[Compare both lines in REAPER](../examples/Atomsphere-Beat-Bass-AB.rpp). Play from **6:52** and press **T** on the selected Bass item to switch takes. Around **7:00**, Offbeat follows the change from D to G and Rolling stays on D. Both takes share the same seven backing tracks at 64 BPM.

For a more continuous rhythm, double-click Bass or Drums and tick **Steady groove** beside the Orbital heading. This switches all Bass and factory Drums together without changing your chosen styles. Imported drum loops keep their own phrasing. The setting defaults to off.

Try lowering Density as the groove plays. At any nonzero Density, core kicks and bass anchors survive the Density control. Supporting notes enter individually at repeatable points. Each starts at roughly half strength and reaches full velocity over the next 14 Density points. For example, try Dub bass at 25%, 33%, 47% and 48% to hear the anchor, the first soft answer, its full attack and the next answer. Journey can still thin the arrangement. Bass occasionally connects two notes without MIDI overlap. Before a rare quieter bar the kit softens, then the bass holds through the bar.

[Open the 15-minute Steady groove comparison](../examples/Atomsphere-Steady-Groove-AB.rpp). Both rhythm items are selected. Play from **5:45**, press **T** to switch both from A (Classic) to B (Steady groove), then replay. Listen for the pattern continuing at **5:56**. Try **7:45** to hear how B handles the quieter bar at **7:56**. The six backing parts are identical. ReaSynth provides a simple percussion sketch.

Open **Rhythm presets** in the settings for Bass or Drums to apply a matched Bass and Drums pair. It uses the first enabled slot for each generator or enables its default slot if available. Unlock both parts before applying a preset, and check that both sends match their output channels.

| Rhythm preset | Bass | Drums |
| --- | --- | --- |
| Submerged | Dub | Dub Ambient |
| After Hours | Trip-hop | After Hours |
| Emergence | Progressive | Progressive Ambient. This preset also enables Journey at the current duration. |
| Dub Bounce | Dub Bounce | Dub Ambient |
| Ambient Flow | Ambient Flow | Progressive Ambient |
| Offbeat | Offbeat | Four on the Floor |
| Rolling | Rolling | Four on the Floor |

### Factory drums and kit mapping

![Drums with Dub Ambient selected. Kit mapping and MIDI template sit under Output, and Expression includes Feel, Accent and Finesse.](interface/07-orbital-drums.png)

Here Orbital 8 is **Off**. You can prepare the groove and kit before switching **Enabled** on to hear it.

Choose a **Groove** in the Drums settings. The available grooves are **Sparse**, **Half-time**, **Syncopated**, **Four on the Floor**, **Trip-hop**, **Broken Beat**, **Lazy Shuffle**, **Dub Ambient**, **After Hours** and **Progressive Ambient**. Increase **Evolution** for more variations and occasional fills. **Energy**, **Space** and **Density** affect which details come through. Density at zero silences the part.

The default kit uses General MIDI note numbers, including 36 for kick, 37 for side stick, 38 for snare, 42 for closed hi-hat and 49 for crash. To use a different kit layout, open **Kit mapping**, select a voice and enter a MIDI note from 0 to 127. Enter `-1` to mute that voice.

### Import a drum loop

1. Open an unlocked **Drums** Orbital and choose **MIDI template**.
2. Select a Type 0 or Type 1 `.mid` or `.midi` file containing a 4/4 loop of up to eight bars. Atomsphere reads channel 10 if present, then tracks named **Drums** or **Percussion**, or a single-channel loop.
3. Play the project. The loop follows the host tempo and retains the timing, accents and pitches of its hits. Kit mapping and velocity trim still apply. Journey introduces the main hits and quieter details in stages.

The loop is embedded in the project or Universe when saved. To switch back, select **MIDI template → Use factory groove**.

## Play a Journey

With **Journey mode** off, Atomsphere plays in **Endless** mode while the transport runs. To play a piece with a definite ending, turn on **Journey mode** in the footer. This reveals the duration, **Harmonic arc** and **Shape**. Set the duration from 1 to 60 minutes and play from the start of the project. The phase and percentage appear beside **Shape**. The default duration is 15 minutes.

The phase and progress display follows project time as you seek. In **Opening**, Foundation and Drone set the scene. More Orbitals enter during **Emergence**, and **Expansion** brings the fullest arrangement. **Resolution** simplifies the parts, and **Dissolution** releases the remaining notes in stages. The DAW keeps playing after the Journey ends, so allow time for the instruments' release and reverb tails.

### Choose a Journey shape

Use **Shape** below the Journey switch. The timeline previews the activity of Motif in green and Pulse in pink. Actual notes also depend on the score, controls and locks. All five shapes share the same phase boundaries.

| Shape | What to listen for |
| --- | --- |
| Classic | The original rise into Expansion and gradual release. Older projects load with this shape. |
| Waves | Three dips in activity, with the rhythm pulling back further than the melody. |
| Slow Bloom | A longer restrained opening and a late lift towards the end of Expansion. |
| Ebb and Flow | The melody steps forward as the rhythm recedes. |
| Stillness | Sparse melodic entries and a light rhythmic pulse with room for sustained voices. |

### Bring back a theme

1. Enable **Journey mode**, **Harmonic arc** and **Musical Director**. Use a steady tempo and at least 32 bars.
2. Double-click **Motif** (Orbital 4 by default), turn on **Thematic** and leave **Lock variation** off. Optionally enable **Reply to Motif** on Particles.
3. Play from the start. Atomsphere remembers the first three attacks it hears within one Motif phrase. A suitable phrase near the middle can borrow the first interval without adding attacks. At Resolution the idea can return more softly, with its first and last notes fitted to the returning chord. If the next four bars are empty, the score reserves space for a short statement.

For a quick check use **High Cloud**, **Waves**, 15 minutes at 64 BPM, Energy 67, Space 30, Evolution 70 and the default seed. Start listening at 9:45. The return lands around 9:49. Seeking reconstructs the earlier phrase using the current controls. It cannot reconstruct manual changes made earlier in playback. Save a MIDI capture to preserve a live performance.

### Pass the lead with Musical Director

Turn on **Musical Director** beside **Journey mode** to let parts take turns in the foreground. It works in Endless and Journey. The **Focus** readout shows which part leads the current bar. Around a returning Motif, you may hear Particles or Ethereal answer, Pulse take over during a melodic gap, or a **Breath** leave space just before the return. Foundation, Drone, rhythm anchors, locked Orbitals and imported drum loops retain their usual parts.

To hear the change, open the [Afterglow Director comparison](../examples/Atomsphere-Musical-Director-AB.rpp) and play from **8:00**. Take A has the Director off. With the six upper items selected, press **T** to switch to take B, then replay from **8:00**. Listen around **8:06** for Pulse and Particles to give way before the Motif returns.

## Perform with Conductor

Conductor turns incoming notes and CC messages into performance commands. Source them from a MIDI item, keyboard, pad controller or control surface.

![Conductor before enabling it, with channel 16 selected and keyboard notes 60 to 67 assigned to the eight Orbitals](interface/09-conductor.png)

1. Open **Conductor** and turn on **Conductor enabled**. The default input is channel 16. Choose **Omni** to accept all channels or select your controller's channel.
2. For live input, select your device under **Input: MIDI** on the Atomsphere track, arm the track and turn on record monitoring. For a recorded control part, place the item on the Atomsphere track or send it there from a separate MIDI-only track. Keep the routing one-way to the instrument tracks.
3. Select **Profiles → Factory Keyboard** or **Factory Pads** and press **Play**. If a control fails to respond, check the incoming message and channel in the Conductor monitor. The [Conductor project](../templates/reaper/Atomsphere-Conductor.rpp) includes a recorded control item and a monitored **Atomsphere | Generate** track you can arm for a live controller.

| Factory command | Keyboard notes | Pad notes | Timing |
| --- | ---: | ---: | --- |
| Toggle Orbitals 1–8 | 60–67 | 36–43 | Immediate |
| Build, Breakdown, Bloom, Dissolve | 68–71 | 44–47 | Next bar |
| Panic | 72 | 48 | Immediate |
| Genesis | 73 | 49 | Next bar |
| Regenerate unlocked Orbitals | 74 | 50 | Next bar |
| Restart Journey | 75 | 51 | Immediate |
| Mark MIDI capture | 76 | 52 | Immediate |

Both profiles map **CC1** to Energy, **CC11** to Space and **CC74** to Evolution. Move the physical control through the current value to pick it up. Panic releases Atomsphere's held notes and clears queued commands. Restart Journey starts the Journey clock at the current play position. Use the host transport to start playback.

### Assign your own controls

Right-click a supported control and choose **MIDI Learn**, then move a fader or press a key. Check the detected channel and accept the channel change if the current filter would block the assignment. Use **Add**, **Edit** and **Remove** in the Conductor panel to manage the mapping table.

Mappings can set a value, toggle, act while held, use note velocity, step a parameter or ramp it over time. You can set a value range, invert it or set a return value for a ramp. Commands can run immediately or wait for the next beat, bar, four-bar phrase, chord change or Journey phase, depending on the available boundaries. **Cancel queued** clears pending actions. Stopping or seeking clears queued commands, held controls and unfinished ramps. A conflicting assignment is flagged in the table and the first matching assignment for that target takes priority.

## Save settings and export MIDI

| What you want to keep | What to use |
| --- | --- |
| The full session, including instruments, routing and Conductor mappings | Save the REAPER project. |
| Atomsphere settings to reuse in another project | Use **Universes → Save as…** to create an `.atomsphere` file, then **Universes → Open file…** on another instance. |
| A Conductor mapping profile to reuse or share | Use **Conductor → Profiles → Export profile** to save JSON, then **Import profile** to load it. |
| The MIDI you just heard | Use **Save MIDI capture**. |

A Universe includes the preset, harmony choices, macros, Genesis seed, Orbital settings, imported drum loops, Journey settings and Musical Director switch. Opening it applies those settings to the current instance. Its Conductor profile stays with the project, and its sends and instruments are managed in REAPER.

Open **Universes** in the header. **Recent** shows files you have opened or saved. **By folder** sorts those same files by folder and name. Search by name or folder in any view. Selecting a row leaves playback settings alone. Double-click a row, press Enter in the search box or list, or click **Load selected** to apply it to the selected A/B side.

![Universes browser with example files, a star beside a favourite and a separate Load selected button](interface/06-universes.png)

Use **Add favourite** to keep a file in **Favourites**. **Remove favourite** leaves it in **Recent**. **Forget** removes the listing and keeps the file on disk. The index holds up to 64 files and keeps favourites when older entries roll off. It stays on this computer, separate from A/B snapshots and projects.

### Capture a performance after playing it

1. Play the project. Atomsphere keeps a rolling history even when REAPER's record button is off.
2. Choose **Last 5 min**, **Last 10 min**, **Last 30 min** or **Last 60 min**, then click **Save MIDI capture**. The footer shows the available playback within that window, subject to buffer capacity. The button becomes available once playback has been captured. Export it before closing the project.
3. Import the resulting Type 1 MIDI file and expand it to separate tracks. Import the tempo map if you want to preserve the captured timing. Assign instruments to the imported tracks and check their listening channels.

Capture contains named Orbital tracks, notes, CC messages, tempo and meter. Stops are omitted, and loops and seeks appear in the order you heard them. If you trigger **Mark MIDI capture** in Conductor, the marker is written when you export the capture.

## Generate MIDI from the command line

The CLI can make MIDI directly from the command line. To build it on Windows from the repository root, run `./scripts/build-windows.ps1 -CoreOnly`. Then try these PowerShell commands.

```powershell
$atomsphere = './build/windows-x64-core/Release/atomsphere_cli.exe'
& $atomsphere generate --key D --scale dorian --bpm 64 --minutes 5 --seed 71 --output foundation.mid
& $atomsphere ensemble --preset afterglow --bars 240 --bpm 64 --journey --director --rhythm after-hours --output afterglow.mid
& $atomsphere ensemble --preset high-cloud --bars 240 --bpm 64 --energy 67 --space 30 --evolution 70 --rhythm dub-bounce --journey-shape waves --harmonic-arc --director --thematic-motif --particle-replies --natural --output waves.mid
& $atomsphere --help
```

`generate` writes the Foundation harmony. `ensemble` writes multiple Orbitals and accepts options such as `--rhythm`, `--drum-template`, `--journey` and `--director`. The second command makes a 15-minute Journey at 64 BPM. Import the output into your DAW and assign instruments as you would for a MIDI capture.

`--journey-shape` enables Journey and accepts `classic`, `waves`, `slow-bloom`, `ebb-and-flow` or `stillness`. `--natural` applies each active part's Natural expression, including drum timing for a selected groove and CC11 and channel pressure on pitched tracks. Omit it for note-only export. Use MIDI capture for individual slider settings, live modulation and custom routing.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Atomsphere is missing from the FX list | Check that the folder containing the whole VST3 bundle is in REAPER's scan paths, then rescan. |
| The plug-in is open and I hear silence | Press **Play**, check that **Generate** is on and verify that an Orbital is enabled. If the MIDI Field shows activity, check the MIDI send, instrument input channel and track mute state. |
| Only one part plays | Clear unwanted Orbital **Solo** selections. Check that each receiving track has a send from the intended Orbital's output channel. |
| The drums sound like pitched notes | Replace the template's ReaSynth with a drum instrument. If the wrong voices play, adjust **Kit mapping**. |
| The root or scale stays the same after changing presets | Choose the entry marked **(preset)** in either selector in the relevant selector. Double-click Tension or Gravity to restore those preset values as well. |
| Journey is quiet after I seek | Check the phase and progress. Return to the start for the whole Journey, or turn Journey mode off to keep generating indefinitely. |
| A drum loop import fails | Export the pattern as a short 4/4 Standard MIDI File with a drum track named **Drums** or **Percussion**, channel 10 notes, or a single MIDI channel. |
| A Conductor mapping does nothing | Check **Conductor enabled**, track monitoring and the displayed MIDI input channel. For CC pickup, sweep through the current value. For a queued mapping, let playback reach its assigned boundary. |
| The export contains less MIDI than I expected | Choose a longer capture window if available. The file is limited to the playback still in the rolling buffer. |
