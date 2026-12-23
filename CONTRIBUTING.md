# Contributing to Atomsphere

You can help by identifying a musical problem, trying a DAW setup, correcting the [manual](docs/user-manual.md) or changing the code. Please check existing issues first. For a large change, a short description of the musical goal gives others a chance to suggest a smaller test or an existing example.

## Before starting code changes

Read the [Atomsphere source-available licence](LICENSE.md). If you plan to contribute code, discuss the contribution terms with the maintainer before submitting it.

For plug-in changes, check JUCE licence coverage with the maintainer before starting development. The [JUCE 9 agreement](https://juce.com/legal/juce-9-licence/) addresses product ownership and developer seats in sections 1.5–1.8. The standalone engine and CLI can be built without JUCE. Listening reports and manual corrections also need no JUCE build.

## Report what you heard

Give someone else enough information to hear the same thing. A useful report might say

> In High Cloud · Waves at 64 BPM, start at 9:40 and listen to Motif as the piece enters Resolution. Compare a continuous playthrough with a seek to 9:48. Does the same phrase return?

Include the plug-in version or commit, DAW and OS, transport position, preset or Universe, Genesis seed, tempo and relevant switches. For routing problems, include source and destination MIDI channels. If a change depends on the instrument, name the receiving patch or describe its controller mapping.

A few bars of MIDI, a small project or a screenshot can be enough. Remove personal paths and unrelated material. Share only files you have permission to redistribute. A Universe can contain an imported drum loop.

## Find the right code

| Area | Starting point |
| --- | --- |
| Harmony, phrasing, rhythm and Journey | [Core engine](src/core/) and [engine overview](docs/current-engine.md) |
| Host timing, MIDI output and saved state | [PluginProcessor.cpp](src/plugin/PluginProcessor.cpp) and [OrbitalParameters.h](src/plugin/OrbitalParameters.h) |
| Editor and visual feedback | [OrbitalEditor.cpp](src/plugin/OrbitalEditor.cpp) and [PerformanceView.cpp](src/plugin/PerformanceView.cpp) |
| Offline rendering | [Command-line entry point](src/cli/Main.cpp) |
| Regression tests | [CTest executables](tests/unit/) |
| Listening and routing fixtures | [Examples](examples/) and [REAPER templates](templates/reaper/) |

## Build and test on Linux and macOS

Windows x64 with REAPER is the officially tested setup. Linux and macOS contributions are welcome. [CI](.github/workflows/core.yml) builds the engine and CLI and runs four engine test suites on all three platforms. Plug-in builds and DAW playback on Linux and macOS are experimental.

### Start with the engine

Use CMake 3.24 or newer and a C++20 compiler. Check `cmake --version` after installation.

- On Ubuntu 24.04, run `sudo apt install build-essential cmake`.
- On macOS, install the Command Line Tools with `xcode-select --install` and install CMake, for example with `brew install cmake` if you use Homebrew.

From the repository root, run these commands to build, test and generate a MIDI file without JUCE or a DAW.

```sh
cmake --preset core
cmake --build --preset core --parallel
ctest --preset core
./build/core/atomsphere_cli ensemble --rhythm after-hours --bars 32 --bpm 64 --output build/core/after-hours.mid
```

The presets use the default CMake generator. With a multi-configuration generator such as Xcode, the executable is under `build/core/Release/`.

### Try the VST3

Review the [contribution terms](#before-starting-code-changes) first. CMake downloads JUCE 9.0.7 and verifies its checksum. On Ubuntu, install the additional development packages for JUCE.

```sh
sudo apt install pkg-config libasound2-dev libfontconfig1-dev libfreetype-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
  libxrandr-dev libxrender-dev libxi-dev
```

On either platform, run the following from the repository root. Use a graphical session for the editor tests.

```sh
cmake --preset vst3
cmake --build --preset vst3 --parallel 2
ctest --preset vst3
```

The bundle is at `build/vst3/Atomsphere_artefacts/Release/VST3/Atomsphere.vst3`. If you try it in a host, please include your OS, CPU architecture, compiler and host version in your report.

## Build and test on Windows

Use the [Windows toolchain](README.md#build-the-vst3-on-windows) and run PowerShell from the repository root. The build script locates Visual Studio's CMake. For the commands below, make sure `cmake` and `ctest` are also on your PATH. Visual Studio's CMake installation contains both executables in `Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`.

### Engine and CLI

The C++20 engine and its four test suites build independently of JUCE and REAPER.

```powershell
.\scripts\build-windows.ps1 -CoreOnly
ctest --preset windows-x64-core-release
```

Try the [standalone examples](docs/performance-guide.md#standalone-midi-examples) to hear the result. Write temporary renders and reports under `build/` to keep them out of Git.

### Plug-in and editor

The plug-in build preset targets the VST3 bundle. Build the test executables separately in the same build directory before running CTest.

```powershell
.\scripts\build-windows.ps1
cmake --build build/windows-x64 --config Release --target atomsphere_editor_tests atomsphere_core_tests atomsphere_ensemble_tests atomsphere_performance_tests atomsphere_conductor_tests
ctest --test-dir build/windows-x64 -C Release --output-on-failure
```

For a UI change, review the minimum window size (940 × 650), Compact (940 × 426) and the default window (1100 × 790). Check that selecting a different Orbital or changing its generator updates the controls, and that closing the editor restores the previous view.

To regenerate screenshots without opening a DAW, run the editor tests with an output folder. This writes images and a sample Universe into the folder, replacing files of the same names.

```powershell
$env:ATOMSPHERE_TEST_IMAGES = (New-Item -ItemType Directory -Force -Path build/screenshots).FullName
try {
    ctest --test-dir build/windows-x64 -C Release -R '^atomsphere_editor_tests$' --output-on-failure
} finally {
    Remove-Item Env:ATOMSPHERE_TEST_IMAGES
}
```

Review the images before copying them to [docs/interface](docs/interface/). The README uses `live.png` and `chords-940.png`. The manual also uses `motif.png`, `cc.png`, `drums.png`, `universes.png`, `conductor.png`, `motion-slot.png`, `drone-tide.png` and `answer-bass.png`. Keep the existing documentation filenames when updating a view.

### Check playback in REAPER

For host integration changes, build the plug-in and use a 64-bit REAPER installation in its default Windows location. Each script starts a separate instance with its own profile and Dummy Audio under `build/reaper/`. A separate profile may display REAPER's evaluation notice.

```powershell
.\scripts\verify-reaper.ps1
.\scripts\verify-reaper.ps1 -Conductor
```

The first run exercises routing, shared notes, controller output, drum mapping, state recall and Journey playback. The second exercises recorded performance commands. Each compares two offline renders. Use `-UpdateTemplate` only when intentionally replacing the tracked Bass or Conductor project.

## Prepare a pull request

1. Work on a focused branch from the default branch. Explain the problem and what a musician should hear or see after the change.
2. Follow the existing C++ style. Keep file access, UI work, blocking waits and allocations out of the audio callback. Preserve parameter IDs, saved values and MIDI routing. If changing state, test loading an older project or Universe.
3. Add a regression test where practical. For a musical change, compare the same preset, seed, tempo, instruments and bar range. Listen to the affected part solo and in the ensemble. Link the [closest listening example](docs/performance-guide.md) and give a timestamp.
4. Update the manual and relevant screenshots when controls change. For documentation alone, check the rendered Markdown, links and image descriptions. No compiler is needed to fix a typo.
5. Run `git diff --check`, review the files and describe what you tested. Distinguish automated checks from a DAW session or listening test. Mention any checks you could not run.
