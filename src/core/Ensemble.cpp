#include "core/Ensemble.h"
#include "core/Random.h"
#include "core/GrooveEngine.h"
#include "core/JourneyForm.h"

#include <algorithm>
#include <bit>
#include <cmath>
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

// Hold one departing voice over a chord change and let it fall by a step into an
// arriving chord tone. The held note sounds where its resolution will be, so the
// voice count stays the same. Other voices move as before.
void suspendFoundation(std::vector<PerformanceNote>& notes, const Preset& preset, const Composition& harmony)
{
    Random random(preset.harmony.seed ^ 0x5a59e4d1u);
    constexpr std::array delays { ticksPerBeat, 2 * ticksPerBeat, 2 * ticksPerBeat, 3 * ticksPerBeat };
    for (std::size_t i = 1; i < harmony.chords.size(); ++i)
    {
        // Draw for every change so a skipped change does not shift later choices.
        const bool wanted = random.next(100) < 50;
        const int delay = delays[random.next(static_cast<std::uint32_t>(delays.size()))];
        const auto& from = harmony.chords[i - 1].voicing;
        const auto& span = harmony.chords[i];
        const int boundary = span.startBar * ticksPerBar;
        if (!wanted || span.bars * ticksPerBar < 2 * delay)
            continue;
        const auto contains = [](const Voicing& voicing, int pitch) {
            return std::ranges::find(voicing.notes(), pitch) != voicing.notes().end();
        };
        int held = -1, resolution = -1, best = -1;
        for (const int departing : from.notes())
        {
            if (contains(span.voicing, departing))
                continue;
            for (const int arriving : span.voicing.notes())
            {
                const int step = departing - arriving;
                if (contains(from, arriving) || step < 1 || step > 2)
                    continue;
                // Keep the friction gentle: no semitone or minor ninth against the rest of the chord.
                const bool harsh = std::ranges::any_of(span.voicing.notes(), [&](int other) {
                    const int distance = std::abs(other - departing);
                    return other != arriving && (distance == 1 || distance == 13);
                });
                if (harsh)
                    continue;
                // Prefer a true non-chord tone, then the highest voice, where a suspension is easiest to hear.
                const int score = (containsPitch(span.chord.pitchClasses, departing) ? 0 : 128) + departing;
                if (score > best)
                {
                    best = score;
                    held = departing;
                    resolution = arriving;
                }
            }
        }
        if (held < 0)
            continue;
        const auto tied = std::ranges::find_if(notes, [&](const auto& note) {
            return note.pitch == held && note.end == boundary;
        });
        const auto resolved = std::ranges::find_if(notes, [&](const auto& note) {
            return note.pitch == resolution && note.start >= boundary && note.start < boundary + ticksPerBeat;
        });
        if (tied == notes.end() || resolved == notes.end() || resolved->end <= boundary + delay)
            continue;
        tied->end = boundary + delay;
        resolved->start = boundary + delay;
        resolved->velocity = std::max(40, resolved->velocity - 6);
    }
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

int particlePitch(const LayerRoute& route, const Chord& chord, PitchClasses scale, int last, bool paired, Random& random)
{
    std::array<std::pair<int, int>, 25> choices{};
    int count = 0;
    int total = 0;
    for (int pitch = route.low; pitch <= route.high; ++pitch)
    {
        if (!containsPitch(scale, pitch) || pitch == last)
            continue;
        const int interval = (pitch % 12 - chord.root + 12) % 12;
        const bool chordTone = containsPitch(chord.pitchClasses, pitch);
        int weight = chordTone ? 6 + (interval == 7 || interval == 2 ? 5 : 0) : interval == 2 ? 5 : 1;
        if (paired)
        {
            // Hear two close attacks as one gesture. Let a colour tone lean into a nearby
            // chord tone, but keep the full register available for occasional jumps.
            const int distance = std::abs(pitch - last);
            weight *= distance <= 4 ? 7 : distance <= 7 ? 4 : distance < 12 ? 2 : 1;
            if (distance <= 3 && chordTone && !containsPitch(chord.pitchClasses, last))
                weight *= 3;
        }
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
            const bool paired = !notes.empty() && onset - notes.back().start <= 2 * ticksPerBeat;
            const int pitch = particlePitch(route, chord, scale, lastPitch, paired, random);
            const int slotEnd = slot == 0 && count > 1 ? 950 : ticksPerBar;
            const int end = std::min(onset + 65 + static_cast<int>(random.next(220)), barStart + slotEnd);
            PerformanceNote event { onset, end, pitch, 34 + static_cast<int>(random.next(28)),
                                    first ? 0 : std::clamp(gate, 0, 98), first ? 75 : space };
            if (paired)
                event.velocity = std::max(30, std::min(event.velocity, notes.back().velocity - 4));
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

std::vector<PerformanceNote> styledMotif(const Preset& preset, const Composition& harmony, MotifStyle style, int take)
{
    struct Step { int onset, length; };
    constexpr std::array shortPhrase { Step { 0, 115 }, Step { 240, 145 }, Step { 480, 175 } };
    constexpr std::array longPhrase { Step { 0, 200 }, Step { 240, 200 }, Step { 480, 330 },
                                      Step { 840, 200 }, Step { 1080, 275 }, Step { 1380, 440 } };
    constexpr std::array callAndResponse { Step { 0, 110 }, Step { 180, 125 }, Step { 360, 185 },
                                           Step { 1080, 115 }, Step { 1260, 130 }, Step { 1440, 310 } };
    const std::span<const Step> steps = style == MotifStyle::shortPhrases ? std::span<const Step>(shortPhrase)
        : style == MotifStyle::longPhrases ? std::span<const Step>(longPhrase) : std::span<const Step>(callAndResponse);
    constexpr std::array contours {
        std::array { 0, 3, 7, 3, 5, 0 }, std::array { 0, 7, 5, 7, 2, 0 }, std::array { 0, -3, 2, 2, -5, 0 }
    };
    const auto& contour = contours[(preset.harmony.seed + static_cast<unsigned>(take)) % contours.size()];
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    Random random(preset.harmony.seed ^ (0x7a8cb141u + static_cast<unsigned>(take)));
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    for (int bar = 0, phrase = 0; bar < bars; ++phrase)
    {
        const auto preferred = static_cast<PitchClasses>(chordAt(harmony.chords, bar).pitchClasses & scale);
        const int anchor = nearestPitch(68 + take + static_cast<int>(random.next(5)), route.low + 7, route.high - 7, preferred, preferred);
        const int energy = phrase == 0 ? 0 : 13 + static_cast<int>(random.next(52));
        const int space = phrase == 0 ? 85 : 45 + static_cast<int>(random.next(50));
        const int delay = take * 30;
        for (std::size_t i = 0; i < steps.size(); ++i)
        {
            const auto [onset, length] = steps[i];
            const bool answer = style == MotifStyle::callAndResponse && i >= 3;
            // Answer the opening contour below the original register.
            const int target = answer ? anchor - 5 - contour[i - 3] : anchor + contour[i];
            const bool resolving = i + 1 == steps.size() || (style == MotifStyle::callAndResponse && i == 2);
            const int pitch = nearestPitch(target, route.low, route.high, resolving ? preferred : scale, preferred);
            const int start = bar * ticksPerBar + delay + onset;
            PerformanceNote note { start, start + length, pitch, 48 + static_cast<int>(random.next(10)) + (i == 0 ? 7 : 0), energy, space };
            if (i == 1 && phrase > 0)
            {
                note.evolutionThreshold = 55;
                note.evolvedPitch = nearestPitch(target + (take == 2 ? -3 : 3), route.low, route.high, scale, preferred);
            }
            notes.push_back(note);
        }
        bar += (style == MotifStyle::shortPhrases ? 3 : 6) + static_cast<int>(random.next(4));
    }
    return notes;
}

// Keep the intended contour where possible, but give a landing room to turn back.
// A tied ending may have only one pitch class available, so allow a repeated note.
int landingPitch(int previous, int target, PitchClasses tones, int evolvedPrevious = -1)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    int best = previous;
    int cost = std::numeric_limits<int>::max();
    for (int pitch = route.low; pitch <= route.high; ++pitch)
    {
        if (!containsPitch(tones, pitch))
            continue;
        const int distance = std::abs(pitch - previous);
        const int candidate = 2 * std::abs(pitch - target) + distance
                            + 6 * std::max(0, distance - 7) + (distance == 0 ? 15 : 0)
                            + (pitch == evolvedPrevious ? 8 : 0);
        if (candidate < cost)
        {
            best = pitch;
            cost = candidate;
        }
    }
    return best;
}

// During Expansion a stable chord can support a little extra tension. Approach an
// existing landing by step without moving the opening or delaying the resolution.
void prepareApproach(std::span<PerformanceNote> phrase, PitchClasses scale, const Chord& chord,
                     int tension, Random& random)
{
    auto& approach = phrase[phrase.size() - 2];
    const int before = phrase[phrase.size() - 3].pitch;
    const int landing = phrase.back().pitch;
    const int chance = std::clamp(2 * tension - chord.tension / 2, 0, 85);
    if (static_cast<int>(random.next(100)) >= chance || !containsPitch(chord.pitchClasses, approach.pitch))
        return;
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    const int direction = approach.pitch < landing ? -1 : 1;
    for (const int offset : { direction, 2 * direction, -direction, -2 * direction })
    {
        const int pitch = landing + offset;
        if (pitch < route.low || pitch > route.high || !containsPitch(scale, pitch)
            || containsPitch(chord.pitchClasses, pitch) || pitch == before
            || std::abs(pitch - before) > 5 || std::abs(pitch - approach.pitch) > 4)
            continue;
        approach.expansionPitch = static_cast<std::int8_t>(pitch);
        return;
    }
}

std::vector<PerformanceNote> developMotif(const Preset& preset, const Composition& harmony,
                                          const std::vector<PerformanceNote>& theme, MotifStyle style, int take)
{
    if (theme.size() < 3)
        return theme;
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    constexpr int extraEndingTicks = ticksPerBeat / 2;
    const auto chordTones = [&](int bar) {
        return static_cast<PitchClasses>(chordAt(harmony.chords, bar).pitchClasses & scale);
    };
    Random colour(preset.harmony.seed ^ (0xa640d2b1u + static_cast<unsigned>(take)));
    // Retain one contrasting three-note closing gesture in the written score. Its
    // intervals can return over different chords without relying on playback history.
    struct Turn { int start, step, endOffset; };
    constexpr int memoryBars = 24;
    const Turn opening { theme[0].pitch, theme[1].pitch - theme[0].pitch, 0 };
    Turn answer{};
    int nextRecall = 0;
    int nextEcho = 0;
    const auto shapeStatement = [&](std::span<PerformanceNote> phrase, bool alternate, bool recall) {
        if (phrase.size() < 3)
            return;
        auto& ending = phrase.back();
        const int bar = ending.start / ticksPerBar;
        const auto current = chordTones(bar);
        auto tones = current;
        if (ending.end > (bar + 1) * ticksPerBar)
            tones &= chordTones(bar + 1);

        const auto& previous = phrase[phrase.size() - 2];
        const int before = phrase[phrase.size() - 3].pitch;
        const int target = alternate ? previous.pitch + (previous.pitch >= before ? -2 : 2) : ending.pitch;
        ending.pitch = landingPitch(previous.pitch, target, tones, previous.evolvedPitch);
        if (alternate || ending.pitch <= previous.pitch)
            ending.velocity = std::min(ending.velocity, phrase.front().velocity - 5);

        prepareApproach(phrase, scale, chordAt(harmony.chords, bar), preset.harmony.tension, colour);
        const int step = previous.pitch - before;
        const int finish = ending.pitch - previous.pitch;
        if (!answer.step && step * opening.step < 0 && step * finish < 0
            && std::abs(step) <= 7 && std::abs(finish) <= 7)
        {
            answer = { before, step, ending.pitch - before };
            nextEcho = nextRecall = bar + memoryBars;
        }
        if (!recall)
            return;
        const bool reprise = answer.step && bar >= nextRecall;
        const auto turn = reprise ? answer : opening;
        if (reprise)
            nextRecall = bar + memoryBars;
        const int head = nearestPitch(turn.start, route.low + std::max(5, -turn.step), route.high - 7, current, current);
        const int second = nearestPitch(head + turn.step, route.low, route.high, scale, scale);
        phrase[0].recallPitch = static_cast<std::int8_t>(head);
        phrase[1].recallPitch = static_cast<std::int8_t>(second);
        for (auto& inner : phrase.subspan(2, phrase.size() - 3))
            inner.recallPitch = PerformanceNote::recallRest;
        ending.recallPitch = static_cast<std::int8_t>(landingPitch(second, head + turn.endOffset, tones));
    };
    std::vector<PerformanceNote> notes;
    notes.reserve(theme.size());
    for (std::size_t first = 0, phrase = 0; first < theme.size(); ++phrase)
    {
        const int start = motifPhraseStart(theme[first]);
        const int bar = start / ticksPerBar;
        auto next = first + 1;
        while (next < theme.size() && motifPhraseStart(theme[next]) == start)
            ++next;
        const int nextBar = next == theme.size() ? harmony.totalTicks / ticksPerBar : theme[next].start / ticksPerBar;
        const auto phase = (phrase + static_cast<unsigned>(take)) % 4;
        const bool split = phrase > 0 && next < theme.size() && next - first >= 4 && nextBar - bar >= 7 && phase <= 1;
        const bool dialogue = style == MotifStyle::callAndResponse;
        const auto statementEnd = split ? next - (dialogue ? 3 : 2) : next;
        const auto begin = notes.size();
        for (auto i = first; i < statementEnd; ++i)
        {
            auto note = theme[i];
            note.phraseStart = start;
            if (!split && phrase > 0 && i == next - 1)
            {
                const auto tones = chordTones(bar);
                const int boundary = (bar + 1) * ticksPerBar;
                if (phase == 2)
                {
                    note.velocity = std::max(1, note.velocity - 4);
                    note.end = std::min(note.end + extraEndingTicks, boundary);
                }
                if (phase == 3 && bar + 1 < nextBar && &chordAt(harmony.chords, bar + 1) != &chordAt(harmony.chords, bar))
                {
                    const auto shared = static_cast<PitchClasses>(tones & chordTones(bar + 1));
                    if (shared != 0)
                        note.end = boundary + ticksPerBeat / 3;
                }
            }
            notes.push_back(note);
        }
        // Let complete statements punctuate the recalls, independently of the four-phase cycle.
        const bool recall = phrase % 3 != 1;
        shapeStatement(std::span(notes).subspan(begin), phrase > 0 && phase == 2 && !split, recall);
        if (split)
        {
            const int replyBar = bar + (nextBar - bar) / 2;
            const auto tones = chordTones(replyBar);
            // Move the complete lower answer as a unit. Other styles echo just the head.
            const auto source = dialogue ? statementEnd : first;
            const int ceiling = dialogue ? theme[first].pitch - 1 : route.high;
            const bool quote = !dialogue && answer.step && replyBar >= nextEcho;
            if (quote)
                nextEcho = replyBar + memoryBars;
            const auto anchor = quote
                ? nearestPitch(answer.start, route.low + 7, route.high - 7, tones, tones)
                : nearestPitch(theme[source].pitch, route.low, ceiling, tones, tones);
            const auto replyStart = notes.size();
            for (auto i = statementEnd; i < next; ++i)
            {
                auto note = theme[source + (i - statementEnd)];
                const auto& replaced = theme[i];
                const int duration = std::min(note.end - note.start, replaced.end - replaced.start);
                const int offset = quote && i != statementEnd ? answer.step : note.pitch - theme[source].pitch;
                note.pitch = nearestPitch(anchor + offset, route.low, route.high,
                                          i == statementEnd ? tones : scale, tones);
                note.start += (replyBar - bar) * ticksPerBar;
                note.end = note.start + duration;
                if (i + 1 == next)
                    note.end = std::min(note.end + extraEndingTicks, (replyBar + 1) * ticksPerBar);
                note.velocity = std::max(1, note.velocity - 10);
                note.maximumSpace = std::min(note.maximumSpace, 68);
                note.evolutionThreshold = 101;
                note.phraseStart = replyBar * ticksPerBar;
                notes.push_back(note);
            }
            shapeStatement(std::span(notes).subspan(replyStart), false, false);
        }
        first = next;
    }
    return notes;
}

std::vector<PerformanceNote> styledPulse(const Preset& preset, const Composition& harmony, PulseStyle style, int take)
{
    // Each row is one take on the same rhythmic grid.
    constexpr std::array straight { std::array { 0, 480, 960, 1440 }, std::array { 0, 720, 960, 1680 }, std::array { 240, 480, 1200, 1440 } };
    constexpr std::array triplet { std::array { 0, 320, 800, 1440 }, std::array { 160, 480, 1120, 1440 }, std::array { 0, 640, 800, 1600 } };
    constexpr std::array syncopated { std::array { 0, 360, 840, 1320 }, std::array { 240, 600, 1080, 1680 }, std::array { 120, 480, 1200, 1560 } };
    const auto& pattern = (style == PulseStyle::straight ? straight : style == PulseStyle::triplet ? triplet : syncopated)[take];
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::pulse)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    Random random(preset.harmony.seed ^ (0xe97b529bu + static_cast<unsigned>(take)));
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < bars; ++bar)
    {
        if (bar % 8 >= 6)
            continue;
        const auto& chord = chordAt(harmony.chords, bar);
        const auto tones = static_cast<PitchClasses>(chord.pitchClasses & scale);
        const int pitch = nearestPitch(51 + (chord.root - 3 + 12) % 12, route.low, route.high, tones, tones);
        for (std::size_t i = 0; i < pattern.size(); ++i)
        {
            const int start = bar * ticksPerBar + pattern[i];
            const int energy = i % 2 == 0 ? 0 : 23 + static_cast<int>(random.next(41));
            const int space = i % 2 == 0 ? 92 : 52 + static_cast<int>(random.next(27));
            notes.push_back({ start, start + 80 + static_cast<int>(random.next(44)), pitch,
                              38 + static_cast<int>(random.next(10)) + (i % 2 == 0 ? 9 : 0), energy, space });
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

PitchClasses classOf(int pitch) { return static_cast<PitchClasses>(1u << ((pitch + 12) % 12)); }

// Two long voices take turns. Each enters before the other leaves, so the
// weight moves between root and fifth without a gap or a repeated attack.
std::vector<PerformanceNote> tideDrone(const Preset& preset, const Composition& harmony, int take)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::drone)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    constexpr std::array spacing { 8, 12, 16 };
    constexpr std::array overlap { 4, 4, 6 };
    Random random(preset.harmony.seed ^ 0x5d1c93b7u ^ (0x9e3779b9u * take));
    const auto home = classOf(preset.harmony.root);
    const int tonic = nearestPitch(41, route.low, route.high, home, home);
    // Use the fourth in scales without a fifth. Whole-tone has neither, so take its raised fifth.
    int companion = tonic + (containsPitch(scale, tonic + 7) ? 7 : containsPitch(scale, tonic + 5) ? 5 : 8);
    if (take == 2 && companion - 12 >= route.low)
        companion -= 12; // The third take leans down instead of up.
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    for (int bar = 0, turn = 0; bar < bars; bar += spacing[take], ++turn)
    {
        const bool away = turn % 2 != 0;
        const int end = std::min(bars, bar + spacing[take] + overlap[take]);
        PerformanceNote note { bar * ticksPerBar, end * ticksPerBar, away ? companion : tonic,
                               (away ? 37 : 41) + static_cast<int>(random.next(7)) };
        if (turn % 4 == 3 && tonic + 12 <= route.high)
        {
            note.evolvedPitch = tonic + 12;
            note.evolutionThreshold = 50 + static_cast<int>(random.next(20));
        }
        notes.push_back(note);
    }
    return notes;
}

// Hold one bass note through several chords, then move at a chord change to
// the scale tone which belongs to most of the chords ahead. Return home often.
std::vector<PerformanceNote> shiftingPedal(const Preset& preset, const Composition& harmony, int take)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::drone)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    constexpr std::array shortest { 16, 8, 24 };
    Random random(preset.harmony.seed ^ 0x7a31c40du ^ (0x9e3779b9u * take));
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    int previous = -1;
    for (int bar = 0, section = 0; bar < bars; ++section)
    {
        const auto change = std::ranges::lower_bound(harmony.chords, bar + shortest[take], {}, &ChordSpan::startBar);
        const int end = change == harmony.chords.end() ? bars : change->startBar;
        int pitch = -1, best = -1;
        // One octave, with room above for the reinforcement.
        for (int candidate = route.low; candidate < route.low + 12; ++candidate)
        {
            const int degree = (candidate - preset.harmony.root + 24) % 12;
            if (!containsPitch(scale, candidate) || (section % 4 == 0 && degree != 0) || (section % 4 != 0 && candidate == previous))
                continue;
            int fit = degree == 7 || degree == 5 ? 1 : 0;
            for (int b = bar; b < end; ++b)
                fit += 2 * containsPitch(chordAt(harmony.chords, b).pitchClasses, candidate);
            if (fit > best)
            {
                best = fit;
                pitch = candidate;
            }
        }
        const int start = bar * ticksPerBar;
        bar = end;
        if (pitch == previous && !notes.empty())
        {
            // Coming home from home needs no new attack.
            for (auto& note : notes)
                if (note.end == start)
                    note.end = end * ticksPerBar;
            continue;
        }
        notes.push_back({ start, end * ticksPerBar, pitch, 41 + static_cast<int>(random.next(8)) });
        if (end * ticksPerBar - start > 4 * ticksPerBar)
        {
            const int upper = containsPitch(scale, pitch + 7) ? pitch + 7 : pitch + 12 <= route.high ? pitch + 12 : -1;
            if (upper >= 0)
            {
                PerformanceNote support { start + 2 * ticksPerBar, end * ticksPerBar, upper, 34, 48, 67 };
                support.minimumEvolution = 40;
                notes.push_back(support);
            }
        }
        previous = pitch;
    }
    return notes;
}

PitchClasses sharedTones(const Composition& harmony, int bar, int end, PitchClasses scale)
{
    auto result = scale;
    for (int b = bar; b < end; ++b)
        result &= chordAt(harmony.chords, b).pitchClasses;
    return result;
}

// Two high notes belonging to every chord they cross. The second arrives
// late. One shared key per pair lets Density and Journey keep or rest both.
std::vector<PerformanceNote> veilEthereal(const Preset& preset, const Composition& harmony, int take)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::ethereal)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    constexpr std::array interval { 7, 4, 9 };
    constexpr std::array rests { 3, 5, 7 };
    Random random(preset.harmony.seed ^ 0x2be91f53u ^ (0x9e3779b9u * take));
    const int bars = harmony.totalTicks / ticksPerBar;
    std::vector<PerformanceNote> notes;
    int next = 0, pair = 0;
    for (const auto& chord : harmony.chords)
    {
        if (chord.startBar < next || chord.startBar >= bars)
            continue;
        const int bar = chord.startBar;
        const int start = bar * ticksPerBar + ticksPerBeat * (1 + static_cast<int>(random.next(2)));
        int end = std::min(bars, bar + 3 + static_cast<int>(random.next(4)));
        while (end > bar + 1 && std::popcount(static_cast<unsigned>(sharedTones(harmony, bar, end, scale))) < 3)
            --end;
        const auto tones = sharedTones(harmony, bar, end, scale);
        if (!tones)
            continue;
        const int lower = nearestPitch(77 + static_cast<int>(random.next(6)), route.low, route.high - 9, tones, tones);
        // Keep at least a minor third between the two pitch classes.
        auto partners = tones;
        for (int near = -2; near <= 2; ++near)
            partners &= static_cast<PitchClasses>(~classOf(lower + near));
        if (!partners)
            continue;
        const int upper = nearestPitch(lower + interval[take], lower + 3, route.high, partners, partners);
        if (!containsPitch(partners, upper))
            continue; // No room above in this register.
        const int delay = end - bar > 1 ? ticksPerBeat * (2 + static_cast<int>(random.next(3))) : ticksPerBeat;
        const int energy = pair ? 16 + static_cast<int>(random.next(34)) : 0;
        PerformanceNote first { start, end * ticksPerBar, lower, 31 + static_cast<int>(random.next(9)), energy, 74 };
        PerformanceNote second { start + delay, end * ticksPerBar, upper, 29 + static_cast<int>(random.next(7)), energy, 74 };
        partners &= static_cast<PitchClasses>(~classOf(upper));
        if (partners)
        {
            const int other = nearestPitch(upper + 3, lower + 3, route.high, partners, partners);
            if (containsPitch(partners, other))
            {
                second.evolvedPitch = other;
                second.evolutionThreshold = 45 + static_cast<int>(random.next(30));
            }
        }
        first.densityIndex = second.densityIndex = pair++;
        notes.push_back(first);
        notes.push_back(second);
        next = end + rests[take] + static_cast<int>(random.next(4));
    }
    return notes;
}

// A single line falls by step or small leap, following each chord, and
// settles on a chord tone. Long rests separate the phrases.
std::vector<PerformanceNote> descentEthereal(const Preset& preset, const Composition& harmony, int take)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::ethereal)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    constexpr std::array counts { 5, 4, 6 };
    constexpr std::array beats { 4, 8, 6 };
    Random random(preset.harmony.seed ^ 0x94d07e21u ^ (0x9e3779b9u * take));
    const int bars = harmony.totalTicks / ticksPerBar;
    const int step = beats[take] * ticksPerBeat;
    std::vector<PerformanceNote> notes;
    for (int bar = 1, phrase = 0; bar < bars; ++phrase)
    {
        const int start = bar * ticksPerBar + ticksPerBeat * static_cast<int>(random.next(3));
        const int energy = phrase ? 14 + static_cast<int>(random.next(36)) : 0;
        const int velocity = 34 + static_cast<int>(random.next(8));
        const auto first = notes.size();
        int pitch = 0;
        for (int i = 0; i < counts[take]; ++i)
        {
            const int tick = start + i * step;
            if (tick + step > harmony.totalTicks)
                break;
            const auto chord = static_cast<PitchClasses>(chordAt(harmony.chords, tick / ticksPerBar).pitchClasses & scale);
            const bool landing = i + 1 == counts[take];
            if (i == 0)
                pitch = nearestPitch(89 + static_cast<int>(random.next(6)), route.low + 12, route.high, chord, chord);
            else
            {
                int below = -1;
                for (int p = pitch - 1; p >= std::max(route.low, pitch - (landing ? 9 : 4)) && below < 0; --p)
                    if (containsPitch(chord, p))
                        below = p;
                for (int p = pitch - 1; !landing && p >= route.low && below < 0; --p)
                    if (containsPitch(scale, p))
                        below = p;
                if (below < 0)
                    break;
                pitch = below;
            }
            PerformanceNote note { tick, tick + step, pitch, std::max(28, velocity - i), energy, 73 };
            note.densityIndex = phrase; // Density and Journey treat the line as one gesture.
            notes.push_back(note);
        }
        if (notes.size() == first)
            break;
        // If the line ran out of room, end on its last chord tone. The first note always is one.
        while (!containsPitch(chordAt(harmony.chords, notes.back().start / ticksPerBar).pitchClasses, notes.back().pitch))
            notes.pop_back();
        auto& last = notes.back();
        const int landing = last.start / ticksPerBar;
        // Let the ending ring while it still belongs to the harmony.
        int end = (last.end + ticksPerBar - 1) / ticksPerBar;
        while (end < std::min(bars, landing + 4) && containsPitch(chordAt(harmony.chords, end).pitchClasses, last.pitch))
            ++end;
        last.end = std::max(last.end, std::min(harmony.totalTicks, end * ticksPerBar));
        if (phrase % 2 && notes.size() - first > 1)
        {
            // Turn back up at the end of alternate phrases.
            const int before = notes[notes.size() - 2].pitch;
            const auto chord = chordAt(harmony.chords, landing).pitchClasses;
            for (int p = before + 1; p <= std::min(route.high, before + 7); ++p)
                if (containsPitch(chord, p) && containsPitch(scale, p))
                {
                    last.evolvedPitch = p;
                    last.evolutionThreshold = 48 + static_cast<int>(random.next(28));
                    break;
                }
        }
        bar = end + 4 + take + static_cast<int>(random.next(5));
    }
    return notes;
}

}

LayerScore indexNotes(std::vector<PerformanceNote> notes)
{
    LayerScore score;
    std::ranges::stable_sort(notes, {}, &PerformanceNote::start);
    score.notes = std::move(notes);
    score.boundaries.reserve(score.notes.size() * 2);
    int densityIndex = 0;
    int replies = 0;
    for (std::size_t index = 0; index < score.notes.size(); ++index)
    {
        auto& note = score.notes[index];
        // Motion replies are inserted around an existing score. Neither the
        // original attacks nor optional pickups should change Journey draws.
        if (note.role == PerformanceNote::Role::motionReply)
            ++replies;
        else if (note.role == PerformanceNote::Role::leadIn)
        {
            if (replies && note.densityIndex < 0)
                note.densityIndex = static_cast<int>(index) - replies;
        }
        else
        {
            if (index != static_cast<std::size_t>(densityIndex))
                note.densityIndex = densityIndex;
            ++densityIndex;
        }
        score.boundaries.push_back({ note.start, index, true });
        score.boundaries.push_back({ note.end, index, false });
        score.longestNote = std::max(score.longestNote, note.end - note.start);
    }
    std::ranges::stable_sort(score.boundaries, [](const auto& left, const auto& right) {
        return left.tick == right.tick ? left.onset < right.onset : left.tick < right.tick;
    });
    return score;
}

void ParticleReplies::hearMotif(const LayerScore& motif, std::size_t index, std::int64_t tick, int pitch) noexcept
{
    const auto& note = motif.notes[index];
    const auto phrase = motifPhraseStart(note);
    const bool endsStatement = index >= 2 && motifPhraseStart(motif.notes[index - 2]) == phrase
        && (index + 1 == motif.notes.size() || motifPhraseStart(motif.notes[index + 1]) != phrase);
    motifPitch = endsStatement ? pitch : -1;
    motifEnd = tick + note.end - note.start;
}

int ParticleReplies::pitchFor(const PerformanceNote& particle, std::int64_t tick, int pitch, int space,
                              const std::vector<ChordSpan>& chords) const noexcept
{
    const auto gap = tick - motifEnd;
    if (motifPitch < 0 || space > 68 || tick < nextReply || gap < ticksPerBeat / 2 || gap > 4 * ticksPerBeat)
        return -1;
    const int reply = motifPitch + 12;
    const auto& chord = chordAt(chords, particle.start / ticksPerBar);
    return reply != pitch && containsPitch(chord.pitchClasses, reply) ? reply : -1;
}

void ParticleReplies::answered(std::int64_t tick) noexcept
{
    motifPitch = -1;
    nextReply = tick + 8 * ticksPerBar;
}

std::span<const Preset> ensemblePresets()
{
    return presets;
}

int performancePitch(const PerformanceNote& note, const PerformanceControls& controls) noexcept
{
    if (controls.energy < note.minimumEnergy || controls.space > note.maximumSpace
        || controls.evolution < note.minimumEvolution || controls.evolution > note.maximumEvolution)
        return note.timekeeper ? softPulse(note) : -1;
    return controls.evolution >= note.evolutionThreshold ? note.evolvedPitch : note.pitch;
}

int performanceVelocity(const PerformanceNote& note, Layer layer, const PerformanceControls& controls) noexcept
{
    if (layer != Layer::drums || note.importedDrumHit)
        return note.velocity;
    const int energy = controls.energy - PerformanceControls{}.energy;
    if (note.timekeeper && (controls.energy < note.minimumEnergy || controls.space > note.maximumSpace))
        return std::clamp(std::min(note.velocity, 40) + energy / 5 - 8, 1, 127);
    const int trim = energy / (note.role >= PerformanceNote::Role::colour ? 12 : 5);
    return std::clamp(note.velocity + trim, 1, 127);
}

LayerScore composeMotifStyle(const Preset& preset, const Composition& harmony, MotifStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || style <= MotifStyle::classic
        || static_cast<std::size_t>(style) >= motifStyleNames.size())
        throw std::invalid_argument("Unknown Motif style or take.");
    return indexNotes(styledMotif(preset, harmony, style, take));
}

int Reprise::pitch(std::size_t index, const std::array<int, 3>& statement) const noexcept
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::motif)];
    const int head = nearestPitch(statement[0], route.low + 4, route.high - 5, chord, chord);
    if (index == first)
        return head;
    if (index == first + 1)
        return nearestPitch(head + statement[1] - statement[0], route.low, route.high, scale, scale);
    if (index == end - 1)
        return nearestPitch(head + statement[2] - statement[0], route.low, route.high, chord, chord);
    return PerformanceNote::recallRest;
}

LayerScore composeThematicMotif(const Preset& preset, const Composition& harmony, MotifStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || static_cast<std::size_t>(style) >= motifStyleNames.size())
        throw std::invalid_argument("Unknown Motif style or take.");
    auto performance = preset;
    performance.harmony.seed ^= static_cast<std::uint32_t>(take) * 0x9e3779b9u;
    const auto theme = style == MotifStyle::classic ? motifNotes(performance, harmony)
                                                   : styledMotif(preset, harmony, style, take);
    auto notes = developMotif(preset, harmony, theme, style, take);
    const int bars = harmony.totalTicks / ticksPerBar;
    if (!preset.harmony.harmonicArc || bars < 32 || notes.size() < 3)
        return indexNotes(std::move(notes));

    // Give the returning harmony one short statement. Prefer the take's own
    // rhythm. Only reserve extra gates if the next four bars are empty.
    const int arrival = static_cast<int>(std::ceil(bars * journeyPhaseEnds[2]));
    auto first = std::ranges::lower_bound(notes, arrival * ticksPerBar, {}, &PerformanceNote::start);
    if (first == notes.end() || first->start >= (arrival + 4) * ticksPerBar)
    {
        const int at = (arrival + 1) * ticksPerBar;
        // Unreachable through ordinary Energy settings. Only a remembered
        // statement may open these gates, including in Director projections.
        first = notes.insert(first, { { at + 240, at + 500, 67, 52, 101 },
                                      { at + 600, at + 820, 67, 49, 101 },
                                      { at + 960, at + 1520, 67, 45, 101 } });
    }
    const int start = motifPhraseStart(*first);
    auto end = first;
    while (end != notes.end() && motifPhraseStart(*end) == start)
        ++end;
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    auto chord = static_cast<PitchClasses>(chordAt(harmony.chords, start / ticksPerBar).pitchClasses & scale);
    if (std::prev(end)->end > start + ticksPerBar)
        chord &= chordAt(harmony.chords, start / ticksPerBar + 1).pitchClasses;
    if (end - first < 3 || !chord)
        return indexNotes(std::move(notes));
    const Reprise reprise { static_cast<std::size_t>(first - notes.begin()), static_cast<std::size_t>(end - notes.begin()),
                            harmony.totalTicks, scale, chord };
    auto score = indexNotes(std::move(notes));
    score.reprise = reprise;
    // Borrow just the head of a phrase around the midpoint. Keep the
    // original rhythm and leave room for its own approach and cadence.
    const auto& written = score.notes;
    for (std::size_t i = 1; i + 2 < reprise.first; ++i)
    {
        const int anchor = motifPhraseStart(written[i]);
        if (anchor >= harmony.totalTicks * 0.57)
            break;
        if (anchor < harmony.totalTicks * 0.46 || anchor == motifPhraseStart(written[i - 1])
            || anchor != motifPhraseStart(written[i + 2]) || written[i + 1].expansionPitch >= 0)
            continue;
        const auto tones = static_cast<PitchClasses>(chordAt(harmony.chords, anchor / ticksPerBar).pitchClasses & scale);
        if (tones)
        {
            score.fragment = { i, i + 2, harmony.totalTicks, scale, tones };
            break;
        }
    }
    return score;
}

LayerScore composeSuspendedFoundation(const Preset& preset, const Composition& harmony, int variation)
{
    if (variation < 0 || variation >= orbitalVariations)
        throw std::invalid_argument("Unknown Orbital variation.");
    auto performance = preset;
    performance.harmony.seed ^= static_cast<std::uint32_t>(variation) * 0x9e3779b9u;
    auto notes = foundationNotes(harmony, variation);
    suspendFoundation(notes, performance, harmony);
    return indexNotes(std::move(notes));
}

LayerScore composeSpin(const Preset& preset, const Composition& harmony, PulseStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || static_cast<std::size_t>(style) >= pulseStyleNames.size())
        throw std::invalid_argument("Unknown Spin grid or take.");

    // The pitch cycle runs independently of the grid and chord boundaries.
    constexpr std::array lengths { 5, 3, 7 };
    constexpr int intervals[][7] { { 0, 7, 2, 3, 7 }, { 0, 12, 7 }, { 0, 7, 10, 7, 2, 5, 2 } };
    constexpr int levels[][7] { { 1, 42, 19, 66, 53 }, { 1, 56, 26 }, { 1, 47, 69, 22, 58, 35, 78 } };
    constexpr std::array syncopation { 3, 3, 2 };
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::pulse)];
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const int tonic = route.low + preset.harmony.root;
    const auto pitch = [&](int interval) {
        if (interval == 3 && !containsPitch(scale, tonic + 3))
            interval = 4;
        if (interval == 12 && tonic + 12 > route.high)
            interval = 2;
        int target = tonic + interval;
        if (target > route.high)
            target -= 12;
        return nearestPitch(target, route.low, route.high, scale, scale);
    };
    std::vector<PerformanceNote> notes;
    for (int start = 0, step = 0; start < harmony.totalTicks; ++step)
    {
        const int position = step % lengths[take];
        const int level = levels[take][position];
        const int stride = style == PulseStyle::straight ? ticksPerBeat
            : style == PulseStyle::triplet ? ticksPerBeat * 2 / 3
            : style == PulseStyle::syncopated ? syncopation[step % 3] * ticksPerBeat / 2 : ticksPerBeat / 2;
        const int gate = position == 0 ? stride / 2 : stride / 3;
        PerformanceNote note { start, std::min(start + gate, harmony.totalTicks), pitch(intervals[take][position]),
                               position == 0 ? 53 : 45 - level / 6, level / 3, 100 - level / 3 };
        note.minimumDensity = level;
        // After seven literal repeats, let Evolution turn one inner note.
        if (position == 1 && (step / lengths[take]) % 8 == 7)
        {
            note.evolvedPitch = pitch(5);
            note.evolutionThreshold = 60;
        }
        notes.push_back(note);
        start += stride;
    }
    return indexNotes(std::move(notes));
}

LayerScore composePulseStyle(const Preset& preset, const Composition& harmony, PulseStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || style <= PulseStyle::classic
        || static_cast<std::size_t>(style) >= pulseStyleNames.size())
        throw std::invalid_argument("Unknown Pulse style or take.");
    return indexNotes(styledPulse(preset, harmony, style, take));
}

LayerScore composeDroneStyle(const Preset& preset, const Composition& harmony, DroneStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || style <= DroneStyle::classic
        || static_cast<std::size_t>(style) >= droneStyleNames.size())
        throw std::invalid_argument("Unknown Drone style or take.");
    return indexNotes(style == DroneStyle::tide ? tideDrone(preset, harmony, take) : shiftingPedal(preset, harmony, take));
}

LayerScore composeEtherealStyle(const Preset& preset, const Composition& harmony, EtherealStyle style, int take)
{
    if (take < 0 || take >= orbitalVariations || style <= EtherealStyle::classic
        || static_cast<std::size_t>(style) >= etherealStyleNames.size())
        throw std::invalid_argument("Unknown Ethereal style or take.");
    return indexNotes(style == EtherealStyle::veil ? veilEthereal(preset, harmony, take) : descentEthereal(preset, harmony, take));
}

LayerScore composeBassStyle(const Preset& preset, const Composition& harmony, BassStyle style, bool steady)
{
    if (static_cast<int>(style) < 0 || static_cast<int>(style) >= bassStyleCount)
        throw std::invalid_argument("Unknown bass style.");
    return indexNotes(planBass(preset, harmony, style, steady));
}

LayerScore composeDrumGroove(const Preset& preset, int totalTicks, DrumGroove groove)
{
    return composeDrumGroove(preset, Composition { {}, {}, totalTicks }, groove);
}

LayerScore composeDrumGroove(const Preset& preset, const Composition& harmony, DrumGroove groove, bool steady)
{
    const int index = static_cast<int>(groove);
    if (index < 0 || index >= drumGrooveCount)
        throw std::invalid_argument("Unknown drum groove.");
    return indexNotes(planDrums(preset, harmony, groove, steady));
}

EnsembleScore composeEnsemble(const Preset& preset, int bars, int variation)
{
    auto settings = preset.harmony;
    settings.bars = bars;
    return composeEnsemble(preset, compose(settings), variation);
}

EnsembleScore composeEnsemble(const Preset& preset, const Composition& harmony, int variation)
{
    if (variation < 0 || variation >= orbitalVariations)
        throw std::invalid_argument("Unknown Orbital variation.");
    auto performance = preset;
    performance.harmony.seed ^= static_cast<std::uint32_t>(variation) * 0x9e3779b9u;
    auto motif = motifNotes(performance, harmony);
    auto particles = particleNotes(performance, harmony, motif);
    auto pulse = pulseNotes(performance, harmony, motif);
    auto ethereal = etherealNotes(performance, harmony, motif);
    auto drone = droneNotes(performance, harmony);
    auto bass = composeBassStyle(preset, harmony, static_cast<BassStyle>(variation));
    auto drums = composeDrumGroove(preset, harmony, static_cast<DrumGroove>(variation));
    auto foundation = foundationNotes(harmony, variation);
    return { harmony.totalTicks, harmony.chords, {
        indexNotes(std::move(foundation)), indexNotes(std::move(drone)), indexNotes(std::move(particles)),
        indexNotes(std::move(motif)), indexNotes(std::move(pulse)), indexNotes(std::move(ethereal)),
        std::move(bass), std::move(drums), composeMotion(preset, harmony, MotionStyle::cascade, variation)
    } };
}
}
