# Atomsphere performance and listening guide

[Quick start](../README.md) · [User manual](user-manual.md) · [Engine notes](current-engine.md)

For a quick comparison, [download the three finished mixes](https://github.com/DanDiplo/Atomsphere/releases/tag/audio-examples-v1). In **Afterglow** (Journey), compare 0:45 with 3:48. **Dorian Dream** (Journey) builds more gradually. **Nightfall** (Continuous) keeps a steadier level throughout.

Use the included REAPER projects to hear how individual musical choices affect a piece. Each comparison gives you a section to replay and something specific to listen for. Run command-line examples from the repository root.

| What to listen for | Where to start |
| --- | --- |
| Bass pickups, fills and cymbal accents | [Drums](#optional-drums) |
| Space before a returning phrase | [Musical Director](#musical-director) |
| The opening chords coming home | [Harmonic arc](#harmonic-arc) |
| A melody answered by another part | [Orbitals in REAPER](#orbitals-in-reaper) |
| Two hands drifting apart, with a bass that replies | [Motion, Answer bass and Hand Percussion](#motion-answer-bass-and-hand-percussion) |
| A slower background | [Drone and Ethereal styles](#drone-and-ethereal-styles) |
| A complete performance generated offline | [Standalone MIDI examples](#standalone-midi-examples) |

## Play along

Choose **Chords** beside **Live** and **Conductor**. The chart shows the current chord and its notes, the beats left and the next two chords. **Compact** keeps this visible in a smaller window. When the DAW supplies its stopped position, **At cursor** lets you prepare your starting chord. See [Play along with Chords](user-manual.md#play-along-with-chords).

Double-click an Orbital to open its settings and double-click it again to close them. Select another Orbital to edit that part while keeping settings open. The left panel holds the generator and its musical choices. The centre panel sets MIDI output, density, velocity trim and pitch or drum mapping. **Expression** opens first on the right. Switching to **CC settings** keeps both running and the selected tab follows you between Orbitals.

## Compare two Universes

Start with **A** in the header. Click **B** to try a change. The first switch copies A, then each side remembers its own edits whenever you switch. **A > B** replaces B with A and **B > A** replaces A with B. Both sides travel with the DAW project. **Universes → Save as…** exports only the selected side.

Snapshots include harmony, Journey, macros, the Genesis seed, Orbital settings, routing and imported drum templates. Conductor, Generate notes, Test CC1, Reduced motion and the capture window stay shared. Existing DAW automation still applies. For a matched comparison, replay the same section at the same tempo.

## Expression

Double-click **Motif** (Orbital 4 by default), open **Expression** and select **Natural**. This applies a starting point for the selected instrument. Try it on **Foundation** for slower volume swells or on **Bass** for a little variation around the anchors. **Reset** clears the five amounts on this Orbital. **CC settings** switches the view while expression keeps playing.

- **Dynamics** shapes velocity with the beat or phrase. **Humanise** adds repeatable variations in touch and timing. Timing changes take effect at the next bar. Bass anchors and on-beat Pulse attacks stay on the grid.
- **Note length** adds space between notes as you raise it. Motif endings keep their full release. Natural leaves Foundation and Drone gates connected.
- **Swell (CC11)** moves MIDI Expression over two bars for Motif and Pulse, four for other parts. The main volume fader (CC7) stays untouched. **Aftertouch** sends channel pressure that rises after the attack and relaxes before release, following the strongest note in a chord.

Use a separate MIDI channel for each part and map CC11 to gain and channel pressure to a subtle filter or vibrato change on the receiving instrument. Both gestures pause on shared output channels. A custom CC11 modulation lane takes priority over Swell. **Output** shows the reason and **Expression** marks the affected controls as paused. The stored amounts remain editable.

All five amounts default to zero and are saved with the project, Universes and A/B snapshots. **Save MIDI capture** includes the performed notes, swells and pressure. To compare the same passage, copy A to B, select B, apply Natural and replay from the same bar.

### Drum expression

Double-click **Drums** (Orbital 8 by default), enable it, choose **Dub Ambient**, then open **Expression** and press **Natural**. Listen for the rim and hats sitting just behind the kick. Switch to **Progressive Ambient** and press **Natural** again for a tighter feel. Each of the eleven grooves has its own starting values. Imported loops get a lighter touch with Feel centred. Changing grooves keeps your edits until you choose Natural or Reset.

- **Dynamics** brings out strong beats and softens ghost notes and subdivisions.
- **Humanise** varies touch and timing repeatably. **Feel** moves strokes ahead of the beat (negative) or behind it (positive). The kick keeps its original timing. Timing changes take effect at the next bar and stay within 12 ticks at 480 ticks per beat.
- **Accent** lifts existing strokes at chord changes, Motif entries, fills and eight-bar boundaries.
- **Finesse** varies the strength of alternating hats, shakers and cymbals.

Drum expression changes note timing and velocity only. It leaves the kit mapping and the separate CC modulation lane alone. **Reset** restores the original groove, including its built-in swing and accents. Each Orbital remembers pitched and drum expression separately.

## Key, scale and factory presets

Use the two selectors under **Tonal Centre / Scale** to set the root and scale independently. Choose the entry marked **(preset)** in either selector to follow the factory preset again. An explicit choice carries across factory presets. Projects and Universe files store both choices.

The factory list includes Dorian Drift (D Dorian), Lydian Glass (C Lydian), Minor Stillness (A natural minor), Afterglow (E-flat major), Estuary (G Mixolydian), Nightfall (F-sharp natural minor), High Cloud (B-flat Lydian) and Umbra (E Phrygian). **Genesis** makes variations inside the selected tonality.

## Optional ambient Bass

Open [Atomsphere-Bass.rpp](../templates/reaper/Atomsphere-Bass.rpp), select **Orbital 7**, and turn on **Enabled**. The template has a separate Bass instrument track. Its MIDI-only send maps **7 → 1**, so a single-channel synth can receive the part. For an existing project, choose **Bass** in any spare Orbital and add an equivalent send for its output channel.

Bass plays a monophonic line between MIDI notes 28 and 43 before the octave setting. Choose **Dub** for sustained anchors and offbeat replies, **Trip-hop** for a laid-back line with ghost notes and passing tones, or **Progressive** for an ostinato with octave movement and pickups into upcoming chords. Density, octave, velocity trim, and CC modulation apply as on other Orbitals.

For more movement, double-click **Orbital 7** and choose a Bass **Style**. **Dub Bounce** leaves space for the side stick, lands with the late kick and answers it on the next bar. **Ambient Flow** groups eight eighth notes into 3+3+2, shifts the accents in the second bar and leads into chord changes. **Rhythm presets** pairs them with **Dub Ambient** and **Progressive Ambient** drums respectively. The CLI equivalents are `--rhythm dub-bounce` and `--rhythm ambient-flow`.

## Optional Drums

Double-click **Orbital 8**, choose **Drums** as the generator, and turn on **Enabled**. Add a MIDI-only send from channel **8 → 1** to a separate drum instrument in REAPER. The default kit uses General MIDI note numbers. Use **Kit mapping** in the Drums settings to select a voice and enter a MIDI note from 0 to 127, or `-1` to disable it.

Choose a **Groove** or press **Regenerate** to step through the list. Bass and kick share selected accents and leave space for independent notes. **Four on the Floor** keeps a quarter-note kick pattern in Endless playback at full density. **Energy** adds detail, **Space** leaves room for the other Orbitals, and **Evolution** brings in alternate notes and occasional fills. Genesis can choose a different groove, density and velocity trim.

Hi-hats keep a regular subdivision through each groove. Dub Ambient uses offbeat quarters, After Hours uses swung eighths, and Broken Beat uses sixteenths. In breakdowns, two quiet closed hats per bar keep the groove's timing. They also carry the beat between widely spaced kicks as Journey introduces and withdraws the drums. Density at zero silences the part. Imported MIDI keeps its own rests.

A soft crash (GM 49) can mark the return after a 32-bar phrase. At Evolution 60 or higher, a lighter ride (GM 51) can mark selected halfway points. Energy, Space, Density and Journey can thin these accents. Use **Kit mapping → Crash** to remap the note or enter `-1` to mute it.

Half-time and the Trip-hop grooves use quiet pickups into selected backbeats. Increasing Energy brings up the main drum strokes while keeping the ghost notes soft. Evolution adds short phrase-ending fills, with a second hit in some grooves at higher settings. Journey keeps fills for the expansion.

**Chord changes.** Bass and Drums share occasional pickups into a new chord root, at least eight bars apart. The bass can add a scale step into its existing pickup. Drums use one or two quiet strokes, leaving existing eight-bar endings and breakdowns alone. Try **Evolution 50** for the first stroke or **70** for occasional pairs. These pickups need Energy of at least 43, Space of 65 or less and Density of at least 50. Journey reserves them for Expansion. The Director can leave a pickup out during a Breath.

**Motif and backbeat.** The first hat gets a slight lift when a Motif phrase comes in. In Journey's Expansion, the main side stick becomes a light snare (GM 38) and returns to side stick (GM 37) in Resolution. Ghost strokes keep their original voices. Endless keeps its usual backbeat. These changes work with Musical Director on or off and leave imported drum templates alone.

In [Atomsphere-Chord-Pickups-AB.rpp](../examples/Atomsphere-Chord-Pickups-AB.rpp), start at **9:15** and press **T** with both rhythm items selected to compare Dub Bounce before and after. Listen for the pickup at **9:21.8**, the Motif at **9:34.2** and the rim at **9:46.9**. Replace the Drums track's ReaSynth guide with a GM kit for percussion sounds.

Open **Rhythm presets** in the settings for Bass or Drums to apply a matched Bass and Drums pair. **Submerged** pairs Dub bass with offbeat hats and rim shots. **After Hours** pairs melodic Trip-hop bass with swung hats and a delayed snare. **Emergence** pairs a Progressive ostinato with percussion that builds and dissolves, and switches on Journey at the current duration. Presets use the active Bass and Drums slots or enable their default slots 7 and 8 when available. Match the MIDI sends in REAPER to the slots' output channels.

Saved Bass variation values 1, 2 and 3 play Dub, Trip-hop and Progressive. The **Bass style** automation parameter selects **Use Variation**, **Dub Bounce** or **Ambient Flow**. Existing Drum groove automation keeps its original seven choices and positions. The three added grooves use the **Drum style** automation parameter, and older sessions and Universe files open with the default kit mapping.

In [Atomsphere-Rhythm-AB.rpp](../examples/Atomsphere-Rhythm-AB.rpp), press **T** with both rhythm items selected. Takes A and B compare Dub with Dub Bounce. C and D compare Progressive with Ambient Flow. A and C use the earlier drum patterns. Start at **5:48.75** and listen for the breakdown at **5:56.25** and return at **6:00**. Replace the Drums track's pitched ReaSynth guide with a GM kit for drum sounds.

### Import a MIDI drum template

Open a **Drums** Orbital and choose **MIDI template**. Import a Type 0 or Type 1 `.mid` or `.midi` loop of up to eight bars in 4/4. Atomsphere reads GM drum channel 10, a track named Drums or Percussion, or a single-channel loop. The loop follows the host tempo and keeps its MIDI timing, accents and pitches. Existing kit mappings and velocity trim still apply. Pitches outside the factory kit pass through to the drum instrument.

In a Journey, the loop starts with its anchors, brings in the main pattern and softer hits, then sheds those details on the way out. High **Evolution** can leave out one quiet hit at the end of every fourth repeat. Choose **MIDI template → Use factory groove** to return to the factory pattern for that Orbital.

The template travels with a saved REAPER project or Universe file. A Universe containing a MIDI template uses version 2, and Atomsphere still reads version 1 files.

## Motion, Answer bass and Hand Percussion

1. Set Dorian Drift to **100 BPM**. Double-click **Orbital 9**, turn on **Enabled** and choose **Phase**, take 1. Send channel **9 → 1** to a marimba, short piano or pluck.
2. Set Density to 100, Energy to 60, Space to 25 and Evolution to 0. Solo Motion and follow the louder first note of each hand. The hands start together again a little over every four bars.
3. Turn Solo off. In the settings for Bass or Drums, choose **Rhythm presets → Open Hands**. Bass holds under the busier bars and plays two notes where Motion leaves room.
4. Listen to bars 15 and 16. The upper hand rests there, so there is more space for the bass.

Compare **Half** and **Double** under **Rate**, or change to **Cascade** to hear a steadier part with a reply at the end of each four bars. The manual covers [every Motion style](user-manual.md#play-evolving-chords-with-motion) and [how Answer chooses its bars](user-manual.md#let-the-bass-answer-motion).

To hear the same parts without a DAW, use the [Open Hands command](#standalone-midi-examples).

## Drone and Ethereal styles

Try Dorian Drift at 64 BPM with a soft pad on **Drone** and a choir or glass sound on **Ethereal**. Set **Tide** on Drone and **Descent** on Ethereal, then listen for at least 32 bars. Tide swaps between the root and fifth with a long overlap. Descent falls slowly to a held chord tone and rests.

Switch to **Shifting Pedal** and **Veil** to compare. The low note now moves only at chord changes, and the high notes arrive in pairs that belong to every chord they cross. [Style details](user-manual.md#choose-a-style-for-drone-and-ethereal)

## Conductor MIDI controls

Open **Conductor** beside **Orbital settings** and enable it. Conductor defaults to MIDI channel 16. Select **Omni** to receive other channels, and set individual mapping channels where needed. Older projects start with Conductor disabled.

Put the control MIDI on the Atomsphere track before the instrument, or send it from a separate MIDI-only track. [Atomsphere-Conductor.rpp](../templates/reaper/Atomsphere-Conductor.rpp) includes a recorded control item and eight MIDI sends. To play it from a controller enabled in REAPER, arm **Atomsphere | Generate**. The track already monitors all MIDI inputs and Conductor listens in **Omni**. Its Drums track uses ReaSynth as a routing probe and can take a GM drum instrument.

On an existing track, choose **Input: MIDI → your keyboard → All channels**, arm the track and turn on record monitoring. Match Conductor’s input to the channel shown by its MIDI monitor, or choose **Omni**. Keep the control route one-way. Route Atomsphere’s generated channels 1 to 9 to instrument tracks as usual.

The **Keyboard** profile uses MIDI notes 60–67 to toggle Orbitals 1–8. Notes 68–71 cue Build, Breakdown, Bloom and Dissolve at the next bar. Notes 72–76 send Panic, cue Genesis, cue regeneration, restart Journey and mark the MIDI capture. Note 77 toggles Orbital 9. **Pads** uses the same layout starting at MIDI note 36. Both profiles map CC1 to Energy, CC11 to Space and CC74 to Evolution. Move a fader through the current value to pick it up.

Right-click a supported control to see its assignments and open **MIDI Learn**. Learn shows the incoming channel and offers to switch Conductor to that channel when its current filter would block the mapping. The Conductor panel can also add, edit, learn and remove mappings. Mappings can set a range, invert values, toggle, hold, use note velocity, step parameters, or ramp with an optional return value. Each input can control several targets. When the same input and channel overlap for a target, the table marks the extra assignment as a conflict and playback uses the first one.

**Tension** favours more or less harmonically unstable chords. **Gravity** changes the pull toward the tonal centre. Each dial shows its value and displays a small **Preset** label while following the selected preset. Double-click the ring to resume following the preset. Drag, type a value from 0 to 100, automate the host parameter, or right-click the dial to learn a MIDI input. The new harmony takes over at a bar boundary once ready, from the current play position.

Queued controls can run at the next beat, four-beat bar, four-bar phrase, chord change or Journey phase boundary. Chord and phase timing require an available boundary. Transport jumps and stops clear pending commands, momentary controls and unfinished ramps. Panic releases the plug-in’s held notes and clears its queue immediately. Momentary controls also time out after 30 seconds if a release never arrives.

Commands take effect at their MIDI or musical boundary during playback. Completed changes update the existing DAW parameters. A later manual edit or automation change takes authority and rearms CC pickup. The Conductor table shows live values during ramps and momentary holds. Gestures can change shared macros and shape unlocked Orbitals. Active profiles are project-specific, can be named and exported as versioned JSON, and stay in place when opening a Universe.

Conductor’s restart command starts its Journey clock at the current play position. Use the DAW transport to start playback. Map **Mark MIDI capture** to drop a marker into the retrospective MIDI export, then use **Save MIDI capture** to write the file.

## Musical Director

Switch on **Musical Director** beside **Journey mode** in the bottom row. It works in Endless and Journey playback. The **Focus** readout shows which part leads the current bar. With the switch off, including when loading older projects and Universes, playback keeps its previous arrangement.

The Director looks at eight bars at a time. It gives Motif room, lets Particles or Ethereal answer, and brings Pulse forward through melodic gaps. **Breath** signals a pause before a returning phrase. In the last two beats, selected Particle, Pulse, bass and percussion details may rest. Foundation, Drone, rhythm anchors, imported drum templates and locked Orbitals retain their usual performance. Space and Evolution shape the contrast. Thematic and Reply to Motif are optional.

Open the [Afterglow Director comparison](../examples/Atomsphere-Musical-Director-AB.rpp) at **8:00**. Take A has the Director off. Press `T` with the six upper items selected to switch to B, then replay. Listen at **8:06** for Pulse and Particles to drop away just before the three-note Motif returns. Both takes use the same harmony and instruments.

To recreate take B, put `atomsphere_cli` on your path and run the following command.

```powershell
atomsphere_cli ensemble --preset afterglow --bars 240 --bpm 64 --journey --director --energy 71 --space 45 --evolution 45 --motif-style "Short phrases" --motif-take 2 --thematic-motif --particle-replies --rhythm after-hours --output director.mid
```

## Journey mode

Turn on **Journey mode** in the footer and use **Shape** to choose Classic, Waves, Slow Bloom, Ebb and Flow or Stillness. The timeline previews Motif in green and Pulse in pink. The moving marker follows playback. **Compact** hides the editing panels. See the [user manual](user-manual.md#play-a-journey) for details.

Enable **Journey mode**, set a duration, and play from the start of the REAPER project. The default is **15 minutes**. Foundation and Drone begin quietly, the other parts emerge into the middle, and the texture thins towards the end. In the outro, unlocked Orbitals stop starting new notes and the held Foundation and Drone voices release in stages. The receiving instruments supply the release and reverb tails while REAPER continues playing.

Bass begins with occasional anchors. Rhythmic figures and backbeats arrive next, followed by pickups, more percussion voices and phrase endings. During resolution the rhythm section returns to simpler figures, then occasional anchors.

The current preset supplies the harmony. The **Genesis seed** also drives the Journey's note selection. Use **Lock variation** to keep an Orbital's normal density and velocity through the piece. Locked parts still stop at the Journey end. The performance view shows the current phase and progress. Seeking follows the host's project time. The mode and duration are saved in the project and in Universe files.

### Harmonic arc

To try the new arrangement, set the host to **64 BPM** and use **Universes → Open file…** to load [High Cloud · Waves](../examples/High-Cloud-Waves.atomsphere) into a fresh instance. It uses Orbitals 1 to 8, Dub Bounce and Natural expression. Compare Waves with Classic around **7:48** and listen for the returning Motif around **9:49**.

For a musical return, enable **Journey mode**, **Harmonic arc**, **Musical Director** and **Thematic** on an unlocked Motif. With at least 32 bars, a suitable phrase in Expansion can borrow the opening interval. During Resolution the first complete three-note idea heard earlier can return over the home harmony.

Enable **Journey mode**, then **Harmonic arc** alongside it. This optional setting favours open, settled chords early on and more tension in Expansion. At Resolution it brings back up to three opening chords, choosing new voicings where they fit. The last chord returns to the opening harmony. All pitched parts and rhythmic pickups follow the same progression. The default setting is off.

The plug-in prepares the score in the background from the Journey duration and host tempo at playback start or seek. Use a steady tempo for precise alignment with the phases. Live harmony changes can take until the next bar after preparation. For a CLI export, add `--journey --harmonic-arc` to `ensemble` and specify the total number of bars.

Try [Dorian Drift, 15 minutes at 64 BPM](../examples/Atomsphere-Harmonic-Arc-AB.rpp). Start at **9:37.5** and press **T** with all eight items selected to switch from classic harmony to Harmonic arc. On B, compare the opening with **9:45** and **13:30**. The Drums track uses a pitched ReaSynth guide that you can replace with a GM kit.

## The Live view

The editor opens on the performance view. It shows the current chord, host tempo, sounding Orbitals and the last 16 seconds of emitted MIDI note attacks. The numbered timeline lanes match the slots on the left. Select an Orbital to access its enable, solo and lock controls, or turn on **Orbital settings** to edit its MIDI routing, variation and CC modulation.

**Universes → Save as…** creates a named `.atomsphere` file with the current preset, macros, Genesis seed and Orbital settings. **Universes → Open file…** applies that file to the selected A/B side. Search **Recent**, **Favourites** or **By folder**, then double-click a file or choose **Load selected**. Capture history belongs to the current session and can be saved separately as MIDI. Use **Reduced motion** for a timeline that advances in one-second steps.

## Modulation, Genesis and capture

Open [Atomsphere-M4.rpp](../templates/reaper/Atomsphere-M4.rpp) in your usual REAPER installation after rescanning the updated VST3.

- Double-click an Orbital, choose **CC settings** and enable **CC modulation**. New setups default to CC1 (mod wheel) and a triangle waveform. Choose Triangle, Sine, Rising saw, Falling saw or Square, then set the Low, High and cycle length in beats. The receiving instrument uses its own CC mapping. If two active slots share the same output channel and CC number, the lower-numbered slot supplies the modulation.
- Enter a **Genesis seed** and press **Genesis** for reproducible variations within the selected preset. **Roll seed** picks a new seed for the next Genesis. Genesis preserves MIDI routing and locked slots. An enabled, locked slot also protects the global macros.
- Click an Orbital to select it, or double-click to open or close its settings. Hover over a dial to see what it changes. Open **Help** next to **Generate** for a quick guide.
- Play the project normally, then choose a capture window and press **Save MIDI capture**. The footer shows how much playback you can save. Capture keeps up to 5, 10, 30 or 60 minutes of recent playback, subject to the buffer's capacity. The Type 1 file contains notes, controllers, tempo, meter and separate named Orbital tracks. Stopped time is omitted. Loops and seeks are captured in the order heard. Capture history is session-local, so export it before closing the project. The plug-in settings are saved with the project.

## Orbitals in REAPER

Build the VST3 with `.\scripts\build-windows.ps1`. Add `build/windows-x64/Atomsphere_artefacts/Release/VST3` to REAPER's VST scan paths, rescan, then open [Atomsphere-M3.rpp](../templates/reaper/Atomsphere-M3.rpp) and press **Play**. The project uses six separate ReaSynth instances. Each can be replaced with another instrument.

| Layer | Source MIDI channel | Part |
| --- | ---: | --- |
| Foundation | 1 | Sustained chord voicings with held common tones |
| Drone | 2 | Low pedal tones and occasional octave reinforcement |
| Particles | 3 | Sparse high notes that favour the current harmony |
| Motif | 4 | Recurring four-note phrases that adapt and vary |
| Pulse | 5 | Sparse rhythmic accents with shifting subdivisions |
| Ethereal | 6 | Slowly arriving high notes and occasional dyads |

Select an Orbital in the editor to set its generator, MIDI channel, enable, solo, density, octave and velocity trim. Slots 7, 8 and 9 (Bass, Drums and Motion) start disabled. A generator may be used in more than one slot. **Regenerate** cycles the selected slot through its choices, and **Lock variation** holds the selected choice. Foundation offers **Original**, **Looser**, and **Loosest**, with progressively more note staggering and velocity variation. Particles offers **Original**, **Alternate A**, and **Alternate B**, three seeded versions of the part that share the same harmony. Drone and Ethereal have named styles with three takes each. Bass and Drums have named styles and grooves. When you change a slot's output, update the source-channel filter for its REAPER send. The template remaps each source channel to channel 1 on its receiver.

**Motif** offers **Short phrases**, **Long phrases**, and **Call and response**. **Pulse** offers **Straight**, **Triplet**, and **Syncopated**. **Motion** has eleven styles. Each style has three takes. **Regenerate** plays the next take in the selected style, and **Classic** in Motif and Pulse gives you the three original versions. The **Variation** automation parameter and Conductor target select the take for these Orbitals, and for Drone, Ethereal and Motion.

Enable **Thematic** in a Motif Orbital for short echoes, alternate endings and occasional longer final notes. Endings favour nearby chord tones. Call and response can spread the two three-note gestures across separate bars. From Journey Resolution onwards, some phrases return to the opening interval and leave a pause before the last note. Lock variation keeps the full written part. The [earlier REAPER comparison](../examples/Atomsphere-Motif-AB.rpp) covers Classic and the first two Thematic versions.

Nearby Particles now favour smaller intervals and a softer second attack. To compare both changes, open the [15-minute Lydian Glass A/B](../examples/Atomsphere-Musicality-AB.rpp). Play from **10:32** and press `T` with both top items selected to switch from the earlier version to the revision. Replay from the marker to hear the shorter Motif return. Try **8:28** for the ending and Particle reply, then **11:59** for the high Particle pair.

Enable **Reply to Motif** in the Particles Orbital settings to let an existing Particle note occasionally echo a Motif ending an octave higher and a little quieter. The [Particle replies REAPER A/B](../examples/Atomsphere-Particle-Replies-AB.rpp) opens at the marked comparison. Press `T` on the selected Particles item to switch takes.

Unlocked Particles and Ethereal soften when a selected Motif would play nearby. Close pitches and simultaneous attacks make the effect stronger. Space increases it, up to a third of the supporting note's velocity. This works independently of Reply to Motif.

**Thematic** can remember a contrasting three-note ending and bring it back over a different chord at least 24 bars later. During Journey Expansion, Tension can also introduce a scale note just outside the chord that resolves by step. Resolution mixes the remembered gesture with the opening idea. The score plans these returns in advance, so a source phrase can be silent under the current playback settings.

Open the [Dorian Drift comparison](../examples/Atomsphere-Foreground-AB.rpp) at **10:43**. Press `T` with the top three items selected to switch from the previous version to the new one. Listen for E–D, then E–D–E over the softer Ethereal entrance at **11:04**. Try **8:21** for the change in the Expansion cadence. Both takes use Long phrases, take 3, with Thematic enabled.

In Endless mode the factory score repeats after 512 four-beat bars. **Energy** changes decorative activity, **Space** leaves longer gaps, and **Evolution** changes selected motif and particle pitches.

The [six-Orbital Dorian Drift MIDI example](../examples/Atomsphere-Dorian-Drift-Six-Orbitals.mid) contains eight minutes at 64 BPM. Import it as separate tracks with the file tempo, or set the project to 64 BPM first. The CLI's `ensemble` command exports the default six-slot layout. Add `--rhythm` for Bass and Drums or `--motion-style` for Motion.

## Standalone MIDI examples

Import [Atomsphere-Foundation-D-Dorian.mid](../examples/Atomsphere-Foundation-D-Dorian.mid) into REAPER and put a sustained pad on the **Foundation** track. The example is five minutes long at **64 BPM**, with four voices and gently staggered entrances. Import the MIDI tempo map if REAPER offers it, or set the project to 64 BPM before importing.

The standalone C++ core and CLI build without JUCE or a DAW. Run the examples in PowerShell from the repository root. The final example needs a drum loop named `loop.mid`.

```powershell
.\scripts\build-windows.ps1 -CoreOnly

$atomsphere = '.\build\windows-x64-core\Release\atomsphere_cli.exe'
& $atomsphere generate --key D --scale dorian --bpm 64 --minutes 5 --seed 71 --output foundation.mid
& $atomsphere simulate --all-scales --seeds 156 --minutes 60 --report simulation.csv
& $atomsphere ensemble --rhythm after-hours --bars 32 --bpm 64 --output after-hours.mid --report after-hours.csv
& $atomsphere ensemble --rhythm emergence --journey --bars 240 --bpm 64 --output emergence-journey.mid
& $atomsphere ensemble --preset high-cloud --bars 240 --bpm 64 --energy 67 --space 30 --evolution 70 --rhythm dub-bounce --journey-shape waves --harmonic-arc --director --thematic-motif --particle-replies --natural --output high-cloud-waves.mid
& $atomsphere ensemble --bars 64 --bpm 100 --energy 60 --space 25 --evolution 0 --rhythm open-hands --motion-style Phase --output open-hands.mid
& $atomsphere ensemble --bars 64 --bpm 64 --drone-style Tide --ethereal-style Descent --output slow-parts.mid
& $atomsphere ensemble --drum-template loop.mid --journey --bars 300 --bpm 80 --output imported-groove-journey.mid
```

Run `& $atomsphere --help` for the available scales, chord durations, voice count, pitch range, Gravity and Tension. The standalone preset also builds a CTest suite. With Visual Studio's CMake tools on PATH, run `ctest --preset windows-x64-core-release` from the project directory. [M1 validation report](m1-validation.md)

The earlier [M0 routing project](../templates/reaper/Atomsphere-M0.rpp) and [M2 three-layer project](../templates/reaper/Atomsphere-M2.rpp) document the original setups. Use the [six-route M3 project](../templates/reaper/Atomsphere-M3.rpp) with the current VST3.
