# Working on Atomsphere

Atomsphere generates MIDI. The instruments receiving it supply the sound. Start with the
[code map and build instructions](CONTRIBUTING.md) and consult the
[current engine specification](docs/current-engine.md) for musical behaviour.

## Preserve the music

- Describe what a musician should hear before changing a generator. Give each Orbital a
  distinct role. Leave room for silence and for other parts to answer a phrase.
- Prefer opt-in changes that preserve existing compositions. Try the existing controls
  before adding a new one.
- Keep generation reproducible. The harmonic seed and take determine written parts.
  The Genesis seed controls variation choices and repeatable Journey events. Changing
  a take should preserve shared harmony.
- For playback changes, compare continuous playback with a seek to the same bar.
  Account for live edits that cannot be reconstructed after a seek.

## Keep the engine portable and playback safe

- Keep shared musical logic in the JUCE-independent C++20 engine under `src/core`.
  The plug-in in `src/plugin` and offline renderer in `src/cli` both consume it.
- Keep allocations, blocking waits, file access and UI work out of the audio callback.
  Follow the score preparation and switching pattern in
  [PluginProcessor.cpp](src/plugin/PluginProcessor.cpp).
- Preserve VST3 identifiers, parameter IDs, saved choice indices, defaults and MIDI
  routing. Test state changes with an older DAW project or Universe.
- Reuse the editor's typography and controls. Check the full editor at 1100 × 790 and
  940 × 650, and Compact at 940 × 426. Check selection changes and reopening the editor.

## Verify the change

For engine or CLI changes, add a focused regression test where practical. From the
repository root, run the same checks as Linux, macOS and Windows CI.

```sh
cmake --preset core
cmake --build --preset core --parallel
ctest --preset core
```

- For plug-in changes, use the `vst3` preset in all three commands to include the
  editor tests. Windows x64 with REAPER is the officially tested host setup.
  For host integration changes, follow the [REAPER checks](CONTRIBUTING.md#check-playback-in-reaper).
- For musical changes, compare the same preset, seeds, tempo, instruments and bars
  before and after. Listen solo and in context. Use the
  [listening examples](docs/performance-guide.md) and keep temporary renders under `build/`.
  Report automated tests, host checks and listening separately.
- Update the [manual](docs/user-manual.md), engine specification and screenshots when
  behaviour or controls change. For documentation alone, check links and formatting.

## Licensing and releases

Follow the [source-available licence](LICENSE.md) and [contributor guidance](CONTRIBUTING.md#before-starting-code-changes).
Preserve third-party notices when changing dependencies or packaging.

Use the project version in [CMakeLists.txt](CMakeLists.txt) for the matching `vX.Y.Z` tag.
The [Windows workflow](.github/workflows/release.yml) builds a draft from a version tag
or manual dispatch. To refresh an untagged draft, supply its release ID. Verify the
downloaded ZIP and checksum before publication. Publish only when explicitly requested.
