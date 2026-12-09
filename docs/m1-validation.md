# M1 harmonic engine validation

The C++20 core supports all twelve roots and the thirteen modes in the spec. It builds a catalogue of playable chord shapes, then weights transitions using tonal gravity, a slow tension curve, preceding chords, and voice motion. The voicing search prefers keeping notes at their current pitches, penalises wide spacing and low clusters, and allows a chord to hold when a smooth alternative is unavailable. Foundation only sends note-offs and note-ons for pitches that change, so the instrument can sustain the common tones. The default is strict scale membership.

The CLI exports a Standard MIDI File Type 1 with a tempo and 4/4 meter track and a single polyphonic Foundation track. The standalone build uses the CMake `windows-x64-core` preset and needs neither JUCE nor REAPER.

## Simulation results

| Settings | Simulated hours | Note-ons | Common tones held per transition | Mean semitone movement per voice | Largest leap |
| --- | ---: | ---: | ---: | ---: | ---: |
| One seed per key and scale pair at 64 BPM | 156 | 48,394 | 2.09 | 1.06 | 11 |
| D Dorian, 100 seeds at 48 BPM | 100 | 23,624 | 2.07 | 1.07 | 11 |

Both runs used four voices in the MIDI range 48–72, Gravity 65, Tension 35 and variable chord durations. The reports found zero out-of-scale notes, zero out-of-range notes, balanced note-ons and releases, and peak polyphony of four. Movement pairs the remaining voices in pitch order after matching exact common pitches. The table weights averages by the number of chord changes in each run.

The CTest suite passed across all 156 key and scale pairs and checks common-tone continuity, fixed chord rhythm, pedal-point behaviour, invalid inputs and MIDI export. Two separate CLI runs also produced byte-identical 30-minute MIDI files from seed 84291 at 64 BPM.

Across 32 paired 30-minute D Dorian runs, raising Gravity from 0 to 100 increased the share of bars rooted on the tonic from 20.4% to 32.9%. Raising Tension from 0 to 100 in a separate paired sweep increased the mean chord tension score from 31.3 to 38.3 on the engine's internal scale.

## Listening example

[Atomsphere-Foundation-D-Dorian.mid](../examples/Atomsphere-Foundation-D-Dorian.mid) is five minutes at 64 BPM, with 17 chord spans and 29 note-ons. It opens with a suspended D voicing and returns to D in the closing phrase. Across its chord changes, it holds 2.44 common tones and moves 0.91 semitones per voice on average. Its largest measured leap is five semitones.

The example uses seed 71 and the default four-voice range. REAPER 7.86 x64 imported it as one five-minute MIDI item and produced audio through ReaSynth using the Dummy Audio driver. It is intended for a sustained pad. Musical feel is a listening judgement, while the motion and continuity figures are automated checks.
