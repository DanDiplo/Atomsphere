# Atomsphere

**[Download for Windows](https://github.com/DanDiplo/Atomsphere/releases/download/v0.1.0/Atomsphere-0.1.0-Windows-x64.zip)** · VST3 x64 · [v0.1.0 pre-release](https://github.com/DanDiplo/Atomsphere/releases/tag/v0.1.0)

Atomsphere is a generative MIDI plug-in for ambient music. Pick a key and a scale, then press play in your DAW. Atomsphere follows the tempo. Nine parts called **Orbitals** can play chords, drones, melodies, repeating figures, bass and drums together. Route each part to an instrument in your DAW to give it a sound.

**Newer than v0.1.0.** The download has eight Orbitals. The ninth Orbital, Motion, Hand Percussion, the Answer bass, and the Drone and Ethereal styles are in the current source. [Build from source](#build-the-vst3-on-windows) to try them.

[User manual](docs/user-manual.md) · [Listening examples](docs/performance-guide.md) · [Linux and macOS](#build-on-linux-and-macos) · [Windows build](#build-the-vst3-on-windows) · [Contributing](CONTRIBUTING.md)

![Atomsphere playing High Cloud at 64 BPM. The Live view shows nine Orbitals, the Nucleus, the MIDI Field and a Journey timeline.](docs/interface/08-live.png)

## Hear it first

Download three finished mixes by Dan Diplo. Atomsphere generated the MIDI for VPS Avenger 2 (synths) and EZdrummer (drums).

- [Afterglow](https://github.com/DanDiplo/Atomsphere/releases/download/audio-examples-v1/Afterglow.mp3) · Journey · 5:53
- [Dorian Dream](https://github.com/DanDiplo/Atomsphere/releases/download/audio-examples-v1/Dorian_Dream.mp3) · Journey · 6:01
- [Nightfall](https://github.com/DanDiplo/Atomsphere/releases/download/audio-examples-v1/Nightfall.mp3) · Continuous · 6:38

**To try your own sounds**, import the [eight-minute Dorian Drift MIDI file](examples/Atomsphere-Dorian-Drift-Six-Orbitals.mid) into your DAW at 64 BPM. Split the parts onto separate tracks. Try a warm pad on Foundation, a soft pluck on Particles and a lead you can pick out on Motif.

**With the VST3**, start with [the six-instrument REAPER project](templates/reaper/Atomsphere-M3.rpp). Windows x64 with REAPER is the tested setup. For another host, check [MIDI routing requirements](docs/user-manual.md#use-atomsphere-in-another-daw).

1. Extract the Windows ZIP and copy the entire `Atomsphere.vst3` folder to `C:\Program Files\Common Files\VST3` or another folder REAPER scans. Rescan for plug-ins in REAPER.
2. Open the project, check that **Generate** is on and press **Play**. The six ReaSynth tracks supply the sound.
3. Raise **Space** to thin the texture. Solo **Motif**, double-click its row and try **Expression → Natural**. Turn Solo off to hear how it sits with the other parts.

## Play along

Choose **Chords** and switch to **Compact**. The chart shows the current chord, its notes and the time left before the change. Look ahead to the next two chords while you play.

![Compact chord guide with two bars and three beats left on B-flat major nine, followed by B-flat and Fsus2](docs/interface/05-chords.png)

In this example, try holding **F** through all three chords. Then try holding **A** over the first chord and resolving it up to **B♭** as the second chord arrives.

## Shape a performance

- **Develop a theme.** Enable **Thematic** on Motif and **Reply to Motif** on Particles. [Musical Director](docs/performance-guide.md#musical-director) gives the lead room to return.
- **Set two hands drifting.** Turn on Orbital 9 and choose the **Phase** style in Motion. Two short figures slip apart and meet again. [Try the 11 Motion styles](docs/user-manual.md#play-evolving-chords-with-motion).
- **Let the bass reply.** With Motion on, choose **Rhythm presets → Open Hands**. Bass answers in the gaps over tom, side stick and shaker. [Hear how Answer works](docs/user-manual.md#let-the-bass-answer-motion).
- **Slow the background down.** Pair the **Tide** style on Drone with **Descent** on Ethereal. [Drone and Ethereal styles](docs/user-manual.md#choose-a-style-for-drone-and-ethereal).
- **Add a rhythm section.** Open Bass or Drums and try **Rhythm presets → After Hours**. [Route both parts](docs/user-manual.md#add-bass-and-drums) to instruments on their own tracks.
- **Give it an ending.** Load [High Cloud · Waves](examples/High-Cloud-Waves.atomsphere) from **Universes → Open file…**, route its eight parts and start at 64 BPM. Listen for the returning theme around 9:49. [Explore Journey shapes](docs/user-manual.md#choose-a-journey-shape).
- **Keep a take.** Save the setup as a Universe or use **Save MIDI capture** to export the notes and controllers you just heard, even if your DAW wasn’t recording. [Saving and capture](docs/user-manual.md#save-settings-and-export-midi).

## Build on Linux and macOS

See the [Linux and macOS contributor guide](CONTRIBUTING.md#build-and-test-on-linux-and-macos) to build the engine, CLI and tests without JUCE, or try the experimental VST3 build. Windows x64 with REAPER remains the officially tested setup.

## Build the VST3 on Windows

Install Visual Studio 2026 with **Desktop development with C++**, the x64 MSVC tools, a Windows 11 SDK and CMake 4.2 or newer. From the repository root in PowerShell, run

```powershell
.\scripts\build-windows.ps1
```

The script fetches JUCE 9.0.7 and verifies its SHA-256 hash. For an offline build, pass `-JuceArchive <path-to-the-9.0.7-tar.gz>`. The bundle is at `build/windows-x64/Atomsphere_artefacts/Release/VST3/Atomsphere.vst3`.

For standalone MIDI generation, the [command-line tool](docs/user-manual.md#generate-midi-from-the-command-line) builds without JUCE or a DAW.

```powershell
.\scripts\build-windows.ps1 -CoreOnly
.\build\windows-x64-core\Release\atomsphere_cli.exe ensemble --rhythm after-hours --bars 32 --bpm 64 --output after-hours.mid
```

## Contributing

Musicians can help by sharing a reproducible listening example, checking a routing setup or improving the manual. Developers can start with the [contributor guide](CONTRIBUTING.md) and [engine overview](docs/current-engine.md).

## Licensing

**You can sell the music you make with Atomsphere.** This includes recordings, exported MIDI, live performances and commissioned work, with no royalties or credit owed to Atomsphere.

Copyright © 2026 Dan Booth. The [Atomsphere source-available licence](LICENSE.md) allows you to study, modify and share the software free of charge under its terms. Selling the plug-in or engine, bundling it in commercial software or charging for access to a hosted generator requires separate written permission. Third-party components have their own terms.

- [JUCE 9.0.7](https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md) offers AGPLv3 and commercial licensing options. The [bundled VST3 SDK](https://github.com/juce-framework/JUCE/blob/9.0.7/modules/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt) uses the MIT licence.
- [Inter](assets/fonts/Inter-OFL.txt) and [Space Grotesk](assets/fonts/SpaceGrotesk-OFL.txt) include their SIL Open Font Licences.
