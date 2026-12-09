#include "core/MidiFile.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace atomsphere;
constexpr auto foundation = static_cast<std::size_t>(Layer::foundation);
constexpr auto particles = static_cast<std::size_t>(Layer::particles);
constexpr auto motif = static_cast<std::size_t>(Layer::motif);

void check(bool condition, std::string_view message)
{
    if (!condition)
        throw std::runtime_error(std::string(message));
}

int audible(const LayerScore& score, const PerformanceControls& controls)
{
    return static_cast<int>(std::ranges::count_if(score.notes, [&](const auto& note) {
        return performancePitch(note, controls) >= 0;
    }));
}

void checkTracks(const EnsembleScore& score, const Preset& preset, const PerformanceControls& controls)
{
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    for (std::size_t i = 0; i < layerRoutes.size(); ++i)
    {
        const auto& route = layerRoutes[i];
        const auto& track = score.layers[i];
        std::array<bool, 128> held{};
        int tick = 0;
        int voices = 0;
        check(!track.notes.empty(), "A layer had no scheduled notes.");
        for (const auto boundary : track.boundaries)
        {
            check(boundary.tick >= tick && boundary.tick <= score.totalTicks, "Unsorted or invalid score tick.");
            tick = boundary.tick;
            const auto& note = track.notes.at(boundary.note);
            check(note.end > note.start && note.velocity > 0 && note.velocity <= 127, "Invalid note duration or velocity.");
            const auto pitch = performancePitch(note, controls);
            if (pitch < 0)
                continue;
            check(pitch >= route.low && pitch <= route.high && containsPitch(scale, pitch), "Note out of scale or layer range.");
            check(held[pitch] != boundary.onset, "Same-pitch overlap or orphan note release.");
            held[pitch] = boundary.onset;
            voices += boundary.onset ? 1 : -1;
            check(voices <= route.maxPolyphony, "Layer exceeded its intended polyphony.");
        }
        check(voices == 0, "Layer left a note active at the end of the score.");
    }
}

void checkMotifAndParticles(const EnsembleScore& score)
{
    const auto& phrases = score.layers[motif].notes;
    check(phrases.size() % 4 == 0 && phrases.size() >= 16, "The motif did not recur.");
    int mutated = 0;
    for (std::size_t i = 0; i < phrases.size(); i += 4)
    {
        const auto start = phrases[i].start;
        check(phrases[i + 3].start - start == 1200, "Motif lost its outer rhythm.");
        check(std::abs(phrases[i + 1].start - start - 360) <= 45
           && std::abs(phrases[i + 2].start - start - 720) <= 45, "Motif variation abandoned the original rhythm.");
        for (auto note = i; note < i + 4; ++note)
            mutated += phrases[note].evolvedPitch >= 0 && phrases[note].evolvedPitch != phrases[note].pitch;
        if (i > 0)
        {
            const auto gap = (start / ticksPerBar) - (phrases[i - 4].start / ticksPerBar);
            check(gap >= 4 && gap <= 12, "Motif did not recur at the intended spacing.");
        }
    }
    check(mutated > 0, "Motif Evolution never changed a pitch.");

    const auto& decorations = score.layers[particles].notes;
    int chordTones = 0;
    int previous = -ticksPerBeat;
    for (const auto& note : decorations)
    {
        const auto chord = std::prev(std::ranges::upper_bound(score.chords, note.start / ticksPerBar, {}, &ChordSpan::startBar));
        chordTones += containsPitch(chord->chord.pitchClasses, note.pitch);
        check(note.start - previous >= 150, "Particles were too close together.");
        const auto nearby = std::ranges::lower_bound(phrases, note.start - 120, {}, &PerformanceNote::start);
        check(nearby == phrases.end() || nearby->start > note.start + 120, "A Particle stepped on a motif onset.");
        previous = note.start;
    }
    check(chordTones * 2 > static_cast<int>(decorations.size()), "Particles did not favour the current chord.");

    const auto& bass = score.layers[static_cast<std::size_t>(Layer::bass)].notes;
    int offbeats = 0;
    int previousEnd = -1;
    for (const auto& note : bass)
    {
        const auto chord = std::prev(std::ranges::upper_bound(score.chords, note.start / ticksPerBar, {}, &ChordSpan::startBar));
        check(containsPitch(chord->chord.pitchClasses, note.pitch), "Bass left the current chord.");
        check(note.start > previousEnd && note.end - note.start >= ticksPerBeat / 2,
              "Bass notes did not leave a gap or sustain long enough.");
        previousEnd = note.end;
        offbeats += note.start % ticksPerBeat != 0;
    }
    check(bass.size() > 150 && offbeats > 100, "Bass did not develop a syncopated line.");
}
}

int main()
{
    try
    {
        auto custom = ensemblePresets().front();
        for (int root = 0; root < 12; ++root)
        {
            custom.harmony.root = root;
            for (const auto& scale : scales())
            {
                custom.harmony.scale = scale;
                const auto score = composeEnsemble(custom, 16);
                const auto allowed = scalePitchClasses(root, scale);
                check(!score.chords.empty(), "An editable root and scale combination produced no harmony.");
                for (const auto& span : score.chords)
                {
                    check((span.chord.pitchClasses & ~allowed) == 0, "A custom chord left the selected scale.");
                    check(displayChord(span.chord) != nullptr && *displayChord(span.chord) == span.chord,
                          "A custom chord had no stable display name.");
                }
            }
        }
        for (const auto& preset : ensemblePresets())
        {
            const auto score = composeEnsemble(preset, 512);
            const auto again = composeEnsemble(preset, 512);
            const auto midi = encodeEnsembleMidi(score, {}, 64);
            check(midi == encodeEnsembleMidi(again, {}, 64), "Ensemble export was nondeterministic.");
            check(midi.at(11) == 7, "Expected a conductor track and six named MIDI tracks.");
            checkTracks(score, preset, {});
            checkTracks(score, preset, { 100, 0, 100 });
            for (int variant = 1; variant < orbitalVariations; ++variant)
            {
                const auto alternate = composeEnsemble(preset, 512, variant);
                check(alternate.chords == score.chords, "A variation changed the shared harmony.");
                checkTracks(alternate, preset, { 100, 0, 100 });
                for (std::size_t type = 0; type < layerRoutes.size(); ++type)
                    check(alternate.layers[type].notes != score.layers[type].notes, "An Orbital variation made no change.");
            }
            checkMotifAndParticles(score);

            for (const auto i : { particles, motif })
            {
                const auto& track = score.layers[i];
                check(audible(track, { 20, 25, 50 }) < audible(track, { 85, 25, 50 }), "Energy did not increase activity.");
                check(audible(track, { 55, 80, 50 }) < audible(track, { 55, 20, 50 }), "Space did not suppress activity.");
            }
            check(audible(score.layers[foundation], { 0, 100, 100 }) == audible(score.layers[foundation], {}),
                  "Decorative layer macros interrupted Foundation.");
            std::cout << preset.name << " | 512 bars | default note-ons "
                      << audible(score.layers[foundation], {}) << " / " << audible(score.layers[particles], {}) << " / "
                      << audible(score.layers[motif], {}) << " | Particles at Energy 20/85 "
                      << audible(score.layers[particles], { 20, 25, 50 }) << " / "
                      << audible(score.layers[particles], { 85, 25, 50 }) << " | Particles at Space 20/80 "
                      << audible(score.layers[particles], { 55, 20, 50 }) << " / "
                      << audible(score.layers[particles], { 55, 80, 50 }) << '\n';
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
