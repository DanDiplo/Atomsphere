#include "core/Ensemble.h"
#include "core/Random.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace atomsphere
{
namespace
{
const auto presets = []
{
    HarmonySettings drift;
    drift.seed = 71;
    auto glass = drift;
    glass.root = 0;
    glass.scale = scales()[4]; // Lydian.
    glass.gravity = 48;
    glass.tension = 48;
    glass.seed = 2667;
    auto stillness = drift;
    stillness.root = 9;
    stillness.scale = scales()[1]; // Natural minor.
    stillness.gravity = 77;
    stillness.tension = 20;
    stillness.seed = 1417;
    const auto palette = [drift](int root, std::size_t scale, int gravity, int tension, std::uint32_t seed)
    {
        auto harmony = drift;
        harmony.root = root;
        harmony.scale = scales()[scale];
        harmony.gravity = gravity;
        harmony.tension = tension;
        harmony.seed = seed;
        return harmony;
    };
    return std::array {
        Preset { "drift", "Dorian Drift", drift, 0 },
        Preset { "glass", "Lydian Glass", glass, -12 },
        Preset { "stillness", "Minor Stillness", stillness, 12 },
        Preset { "afterglow", "Afterglow - Eb Major", palette(3, 0, 72, 24, 5167), 0 },
        Preset { "estuary", "Estuary - G Mixolydian", palette(7, 5, 56, 37, 3719), -8 },
        Preset { "nightfall", "Nightfall - F# Minor", palette(6, 1, 68, 45, 6091), 15 },
        Preset { "high-cloud", "High Cloud - Bb Lydian", palette(10, 4, 50, 41, 2237), -5 },
        Preset { "umbra", "Umbra - E Phrygian", palette(4, 3, 80, 40, 7583), 10 },
    };
}();

std::vector<PerformanceNote> foundationNotes(const Composition& foundation, int variation)
{
    std::vector<PerformanceNote> notes;
    std::array<std::size_t, 128> active{};
    for (const auto event : foundation.events)
    {
        if (event.velocity > 0)
        {
            active[event.pitch] = notes.size();
            notes.push_back({ event.tick, event.tick, event.pitch, event.velocity });
        }
        else
        {
            notes[active[event.pitch]].end = event.tick;
        }
    }
    if (variation > 0)
    {
        for (auto& note : notes)
        {
            note.start = std::min(note.end - 1, note.start + (note.pitch % 5) * variation * 6);
            note.velocity = std::clamp(note.velocity + (note.pitch % 7 - 3) * variation, 45, 75);
        }
    }
    return notes;
}

const Chord& chordAt(const std::vector<ChordSpan>& chords, int bar)
{
    return std::prev(std::ranges::upper_bound(chords, bar, {}, &ChordSpan::startBar))->chord;
}

int nearestPitch(int target, int low, int high, PitchClasses allowed, PitchClasses preferred)
{
    int best = low;
    int cost = std::numeric_limits<int>::max();
    for (int pitch = low; pitch <= high; ++pitch)
    {
        if (!containsPitch(allowed, pitch))
            continue;
        const int candidate = 2 * std::abs(pitch - target) - (containsPitch(preferred, pitch) ? 3 : 0);
        if (candidate < cost)
        {
            best = pitch;
            cost = candidate;
        }
    }
    return best;
}

// The phrase keeps a contour and rhythm. Later occurrences borrow the current chord's anchor.
std::vector<PerformanceNote> motifNotes(const Preset& preset, const Composition& harmony)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    Random random(preset.harmony.seed ^ 0x9811571au);
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    constexpr std::array contours {
        std::array { 0, 4, 2, 7 },
        std::array { 0, 5, 7, 3 },
        std::array { 0, 3, -2, 5 },
    };
    constexpr std::array gapBars { 4, 5, 6, 8, 10, 12 };
    constexpr std::array onsets { 0, 360, 720, 1200 };
    constexpr std::array lengths { 245, 210, 320, 335 };
    const auto& contour = contours[random.next(contours.size())];
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    for (int bar = 0, phrase = 0; bar < bars; ++phrase)
    {
        const auto& chord = chordAt(harmony.chords, bar);
        const auto preferred = static_cast<PitchClasses>(chord.pitchClasses & scale);
        const int registerShift = (bar / 16) % 3 == 1 ? 3 : 0;
        const int anchor = nearestPitch(67 + registerShift, route.low + 2, route.high - 7, preferred, preferred);
        const int mutation = 1 + static_cast<int>(random.next(2));
        const int mutationDirection = random.next(2) == 0 ? -2 : 2;
        const int gate = phrase == 0 ? 0 : 10 + static_cast<int>(random.next(65));
        const int space = phrase == 0 ? 80 : 28 + static_cast<int>(random.next(67));
        const int delay = phrase == 0 ? 240 : 120 + 120 * static_cast<int>(random.next(3));

        for (std::size_t note = 0; note < contour.size(); ++note)
        {
            const int start = bar * ticksPerBar + delay + onsets[note];
            const int end = std::min(start + lengths[note], (bar + 1) * ticksPerBar);
            const bool anchorNote = note == 0 || note + 1 == contour.size();
            const int target = anchor + contour[note];
            const int pitch = nearestPitch(target, route.low, route.high, anchorNote ? preferred : scale, preferred);
            PerformanceNote event { start, end, pitch, 47 + static_cast<int>(random.next(16)), gate, space };
            if (phrase > 0 && static_cast<int>(note) == mutation)
            {
                event.evolvedPitch = nearestPitch(pitch + mutationDirection, route.low, route.high, scale, preferred);
                event.evolutionThreshold = 18 + static_cast<int>(random.next(57));
                // Shift one inner note a little, preserving the timing of the opening and ending.
                const int shift = phrase % 2 == 0 ? 45 : -45;
                event.start += shift;
                event.end += shift;
            }
            notes.push_back(event);
        }
        bar += gapBars[random.next(gapBars.size())];
    }
    return notes;
}

int particlePitch(const LayerRoute& route, const Chord& chord, PitchClasses scale, int last, Random& random)
{
    std::array<std::pair<int, int>, 25> choices{};
    int count = 0;
    int total = 0;
    for (int pitch = route.low; pitch <= route.high; ++pitch)
    {
        if (!containsPitch(scale, pitch) || pitch == last)
            continue;
        const int interval = (pitch % 12 - chord.root + 12) % 12;
        const int weight = containsPitch(chord.pitchClasses, pitch) ? 6 + (interval == 7 || interval == 2 ? 5 : 0)
                         : interval == 2 ? 5 : 1;
        total += weight;
        choices[count++] = { pitch, total };
    }
    if (total == 0)
        return nearestPitch(route.low, route.low, route.high, scale, scale);
    const int draw = static_cast<int>(random.next(total));
    for (int index = 0; index < count; ++index)
        if (draw < choices[index].second)
            return choices[index].first;
    return choices[count - 1].first;
}

std::vector<PerformanceNote> particleNotes(const Preset& preset, const Composition& harmony,
                                           const std::vector<PerformanceNote>& motif)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::particles)];
    Random random(preset.harmony.seed ^ 0xaf82e9d3u);
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    std::vector<PerformanceNote> notes;
    int lastPitch = -1;
    const int bars = harmony.totalTicks / ticksPerBar;
    for (int bar = 0; bar < bars; ++bar)
    {
        if (bar != 0 && random.next(100) < 29)
            continue;
        const auto& chord = chordAt(harmony.chords, bar);
        const int barStart = bar * ticksPerBar;
        const bool first = bar == 0;
        const int count = first ? 1 : (random.next(100) < 44 ? 2 : 1);
        for (int slot = 0; slot < count; ++slot)
        {
            const int offset = first ? 1740 : 110 + slot * 840 + static_cast<int>(random.next(690));
            const int onset = barStart + offset;
            const auto nearby = std::ranges::lower_bound(motif, onset - 120, {}, &PerformanceNote::start);
            if (nearby != motif.end() && nearby->start <= onset + 120)
                continue;
            int gate = static_cast<int>(random.next(70)) + 8 + slot * 9 + preset.particleReserve;
            // Alternate quieter and more active eight-bar sections.
            gate += bar % 16 >= 8 ? 12 : 0;
            const int space = 25 + static_cast<int>(random.next(73));
            const int pitch = particlePitch(route, chord, scale, lastPitch, random);
            const int slotEnd = slot == 0 && count > 1 ? 950 : ticksPerBar;
            const int end = std::min(onset + 65 + static_cast<int>(random.next(220)), barStart + slotEnd);
            PerformanceNote event { onset, end, pitch, 34 + static_cast<int>(random.next(28)),
                                    first ? 0 : std::clamp(gate, 0, 98), first ? 75 : space };
            if (bar > 0 && random.next(5) == 0)
            {
                event.evolvedPitch = pitch + (pitch + 12 <= route.high ? 12 : -12);
                event.evolutionThreshold = 45 + static_cast<int>(random.next(45));
            }
            notes.push_back(event);
            lastPitch = pitch;
        }
    }
    return notes;
}

std::vector<PerformanceNote> droneNotes(const Preset& preset, const Composition& harmony)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::drone)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const int tonic = preset.harmony.root;
    const int fifth = (tonic + 7) % 12;
    constexpr std::array lengths { 8, 12, 16, 16, 24, 32 };
    Random random(preset.harmony.seed ^ 0x282963a1u);
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> pedal;
    std::vector<PerformanceNote> reinforcement;
    for (int bar = 0; bar < bars;)
    {
        const auto& chord = chordAt(harmony.chords, bar);
        const bool useFifth = bar > 0 && containsPitch(scale, fifth)
                           && containsPitch(chord.pitchClasses, fifth) && random.next(100) < 40;
        const int start = bar * ticksPerBar;
        bar = std::min(bars, bar + lengths[random.next(lengths.size())]);
        const int end = bar * ticksPerBar;
        const auto anchor = static_cast<PitchClasses>(1u << (useFifth ? fifth : tonic));
        const int pitch = nearestPitch(41, route.low, route.high, anchor, anchor);
        if (!pedal.empty() && pedal.back().pitch == pitch)
            pedal.back().end = end;
        else
            pedal.push_back({ start, end, pitch, 39 + static_cast<int>(random.next(10)) });

        if (start > 0 && pitch + 12 <= route.high && random.next(100) < 27)
            reinforcement.push_back({ start + ticksPerBar, end, pitch + 12, 34, 48, 67 });
    }
    pedal.insert(pedal.end(), reinforcement.begin(), reinforcement.end());
    return pedal;
}

std::vector<PerformanceNote> pulseNotes(const Preset& preset, const Composition& harmony,
                                        const std::vector<PerformanceNote>& motif)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::pulse)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    Random random(preset.harmony.seed ^ 0x416fa235u);
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        const auto& chord = chordAt(harmony.chords, bar);
        const auto tones = static_cast<PitchClasses>(scale & chord.pitchClasses);
        const int target = 51 + (chord.root - 3 + 12) % 12;
        const int pitch = nearestPitch(target, route.low, route.high, tones, tones);
        if (bar == 0)
        {
            notes.push_back({ 840, 975, pitch, 49 });
            continue;
        }
        if (bar % 16 >= 12 || random.next(100) < 38)
            continue;

        // Straight, triplet and dotted cells with an even distribution of two or three pulses.
        const int phase = bar / 8 % 3;
        constexpr std::array subdivisions { 240, 160, 360 };
        const int subdivision = subdivisions[phase];
        const int steps = ticksPerBar / subdivision;
        const int accents = 2 + (bar / 4 % 2);
        const int rotation = (bar / 8 + (bar % 8 == 7 ? 1 : 0)) % steps;
        for (int step = 0; step < steps; ++step)
        {
            if ((step * accents + rotation * accents) % steps >= accents || random.next(100) < 32)
                continue;
            const int start = bar * ticksPerBar + step * subdivision;
            const auto nearby = std::ranges::lower_bound(motif, start - 115, {}, &PerformanceNote::start);
            if (nearby != motif.end() && nearby->start <= start + 115)
                continue;
            notes.push_back({ start, start + 67 + static_cast<int>(random.next(74)), pitch,
                37 + static_cast<int>(random.next(19)), 22 + static_cast<int>(random.next(55)),
                27 + static_cast<int>(random.next(65)) });
        }
    }
    return notes;
}

std::vector<PerformanceNote> etherealNotes(const Preset& preset, const Composition& harmony,
                                           const std::vector<PerformanceNote>& motif)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::ethereal)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    Random random(preset.harmony.seed ^ 0x82b1264fu);
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < bars; bar += 9 + static_cast<int>(random.next(10)))
    {
        const int start = bar * ticksPerBar + (bar == 0 ? 960 : 240 + 240 * static_cast<int>(random.next(5)));
        const auto nearby = std::ranges::lower_bound(motif, start - 360, {}, &PerformanceNote::start);
        if (bar > 0 && nearby != motif.end() && nearby->start < start + 540)
            continue;
        const int end = std::min(harmony.totalTicks, start + (2 + static_cast<int>(random.next(7))) * ticksPerBar);
        const auto& chord = chordAt(harmony.chords, bar);
        auto candidates = static_cast<PitchClasses>(chord.pitchClasses & scale);
        auto common = candidates;
        for (int sustainedBar = bar + 1; sustainedBar <= (end - 1) / ticksPerBar; ++sustainedBar)
            common &= chordAt(harmony.chords, sustainedBar).pitchClasses;
        if (common != 0)
            candidates = common;

        const auto ninth = static_cast<PitchClasses>(1u << ((chord.root + 2) % 12));
        const int pitch = nearestPitch(85 + static_cast<int>(random.next(7)), route.low, route.high, candidates, ninth);
        notes.push_back({ start, end, pitch, 29 + static_cast<int>(random.next(14)),
                          bar == 0 ? 0 : 18 + static_cast<int>(random.next(47)), bar == 0 ? 80 : 71 });
        candidates &= static_cast<PitchClasses>(~(1u << (pitch % 12)));
        if (bar > 0 && start + ticksPerBeat < end && candidates != 0 && random.next(100) < 25)
        {
            const int second = nearestPitch(pitch + 5, route.low, route.high, candidates, ninth);
            notes.push_back({ start + ticksPerBeat, end, second, 28, 57, 55 });
        }
    }
    return notes;
}

std::vector<PerformanceNote> bassNotes(const Preset& preset, const Composition& harmony)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::bass)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    Random random(preset.harmony.seed ^ 0xa3529d83u);
    // Two-note cells with a sustained first note and a late, shorter answer.
    constexpr std::array rhythms {
        std::array { 240, 1320 }, std::array { 0, 1200 },
        std::array { 360, 1440 }, std::array { 0, 1560 },
    };
    std::vector<PerformanceNote> notes;
    int rhythm = 0;
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        if (bar > 0 && (bar % 8 == 7 || random.next(100) < 16))
            continue;
        if (bar % 4 == 0 || (bar > 0 && random.next(100) < 14))
            rhythm = bar == 0 ? 0 : static_cast<int>(random.next(rhythms.size()));
        const auto& chord = chordAt(harmony.chords, bar);
        const auto chordTones = static_cast<PitchClasses>(chord.pitchClasses & scale);
        const auto root = static_cast<PitchClasses>(1u << chord.root);
        const auto fifth = static_cast<PitchClasses>(1u << ((chord.root + 7) % 12));
        const int rootPitch = nearestPitch(34, route.low, route.high, root & scale ? root : chordTones, root);
        const int answerPitch = bar > 0 && random.next(100) < 45
            ? nearestPitch(rootPitch + 5, route.low, route.high, chordTones, fifth)
            : rootPitch;
        const int barStart = bar * ticksPerBar;
        const auto& cell = rhythms[rhythm];
        const int first = barStart + cell[0];
        const int second = barStart + cell[1];
        const int accent = 49 + static_cast<int>(random.next(9));
        notes.push_back({ first, std::min(first + 490 + static_cast<int>(random.next(240)), second - 100),
                          rootPitch, accent, bar == 0 ? 0 : 18, 85 });
        if (bar == 0 || random.next(100) >= 18)
        {
            const int end = std::min(second + 250 + static_cast<int>(random.next(127)), barStart + ticksPerBar - 60);
            notes.push_back({ second, end, answerPitch, accent - 8, bar == 0 ? 0 : 36, 67 });
        }
    }
    return notes;
}

LayerScore indexNotes(std::vector<PerformanceNote> notes)
{
    LayerScore score;
    std::ranges::stable_sort(notes, {}, &PerformanceNote::start);
    score.notes = std::move(notes);
    score.boundaries.reserve(score.notes.size() * 2);
    for (std::size_t index = 0; index < score.notes.size(); ++index)
    {
        const auto note = score.notes[index];
        score.boundaries.push_back({ note.start, index, true });
        score.boundaries.push_back({ note.end, index, false });
        score.longestNote = std::max(score.longestNote, note.end - note.start);
    }
    std::ranges::stable_sort(score.boundaries, [](const auto& left, const auto& right) {
        return left.tick == right.tick ? left.onset < right.onset : left.tick < right.tick;
    });
    return score;
}
}

std::span<const Preset> ensemblePresets()
{
    return presets;
}

int performancePitch(const PerformanceNote& note, const PerformanceControls& controls) noexcept
{
    if (controls.energy < note.minimumEnergy || controls.space > note.maximumSpace)
        return -1;
    return controls.evolution >= note.evolutionThreshold ? note.evolvedPitch : note.pitch;
}

EnsembleScore composeEnsemble(const Preset& preset, int bars, int variation)
{
    if (variation < 0 || variation >= orbitalVariations)
        throw std::invalid_argument("Unknown Orbital variation.");
    auto settings = preset.harmony;
    settings.bars = bars;
    auto harmony = compose(settings);
    auto performance = preset;
    performance.harmony.seed ^= static_cast<std::uint32_t>(variation) * 0x9e3779b9u;
    auto motif = motifNotes(performance, harmony);
    auto particles = particleNotes(performance, harmony, motif);
    auto pulse = pulseNotes(performance, harmony, motif);
    auto ethereal = etherealNotes(performance, harmony, motif);
    auto drone = droneNotes(performance, harmony);
    auto bass = bassNotes(performance, harmony);
    auto foundation = foundationNotes(harmony, variation);
    return { harmony.totalTicks, std::move(harmony.chords), {
        indexNotes(std::move(foundation)), indexNotes(std::move(drone)), indexNotes(std::move(particles)),
        indexNotes(std::move(motif)), indexNotes(std::move(pulse)), indexNotes(std::move(ethereal)),
        indexNotes(std::move(bass))
    } };
}
}
