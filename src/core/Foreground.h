#pragma once

#include "core/Journey.h"

#include <cstdlib>

namespace atomsphere
{
inline bool passesDensity(unsigned key, std::size_t slot, int density, int minimum) noexcept
{
    if (minimum > 0)
        return density >= minimum;
    unsigned hash = (key + 1u) * 0x9e3779b9u ^ (static_cast<unsigned>(slot) + 1u) * 0x85ebca6bu;
    hash ^= hash >> 16;
    return hash % 100 < static_cast<unsigned>(density);
}

// Fade a newly admitted step from half strength to its written velocity.
// Anchors and timekeepers keep their weight at every positive density.
inline int densityAttack(int velocity, int density, int threshold) noexcept
{
    if (threshold <= 1)
        return velocity;
    const int remaining = std::clamp(threshold + 14 - density, 0, 14);
    return velocity - velocity * remaining / 28;
}

struct MotifMemory
{
    std::array<int, 3> pitches{};
    int start = -1;
    int count = 0;

    void hear(const PerformanceNote& note, int pitch) noexcept
    {
        if (count == 3)
            return;
        if (start != motifPhraseStart(note))
        {
            start = motifPhraseStart(note);
            count = 0;
        }
        pitches[count++] = pitch;
    }
};

struct PartView
{
    Layer layer = Layer::foundation;
    const LayerScore* score = nullptr;
    int density = 100;
    int octave = 0;
    bool locked = false;
    bool remember = false;
    MotifMemory memory{};
    bool reconstruct = true;

    int recalled(std::size_t slot, std::size_t index, const PerformanceControls& controls,
                 const JourneyBlock& clock) const noexcept
    {
        if (!remember || locked || !score || !density || clock.duration <= 0)
            return -1;
        const bool fragment = index < score->reprise.first;
        const auto& cue = fragment ? score->fragment : score->reprise;
        if (index < cue.first || index >= cue.end)
            return -1;
        const auto& notes = score->notes;
        // A fragment may colour an existing phrase, never open a closed gate.
        if (fragment && (performancePitch(notes[cue.first], controls) < 0
                      || performancePitch(notes[cue.first + 1], controls) < 0))
            return -1;
        const auto quote = [&](const MotifMemory& heard) {
            if (heard.start >= motifPhraseStart(notes[cue.first]))
                return -1;
            if (fragment)
            {
                const int join = performancePitch(notes[cue.end], controls);
                const int second = cue.pitch(cue.first + 1, heard.pitches);
                if (join < 0 || std::abs(second - join) > 5)
                    return -1;
            }
            return cue.pitch(index, heard.pitches);
        };
        if (memory.count == 3)
            return quote(memory);
        if (!reconstruct)
            return -1;

        // A transport seek can skip the original statement. Reconstruct its
        // first three eligible attacks from the same score, seed and gates.
        MotifMemory source;
        const auto begin = std::ranges::lower_bound(notes, cue.totalTicks * 0.12, {}, &PerformanceNote::start);
        const auto limit = std::min(cue.first, static_cast<std::size_t>(begin - notes.begin()) + 256);
        for (auto i = static_cast<std::size_t>(begin - notes.begin()); i < limit; ++i)
        {
            const auto& note = notes[i];
            const int pitch = performancePitch(note, controls);
            const auto key = performanceKey(Layer::motif, note, i);
            if (pitch < 0 || !passesDensity(key, slot, density, note.minimumDensity))
                continue;
            const auto progress = static_cast<double>(motifPhraseStart(note)) / cue.totalTicks;
            const auto decision = journeyPerformanceNote(Layer::motif, note, slot, clock.seed, key, progress, false, clock.shape);
            if (decision.play)
                source.hear(note, decision.pitchOverride >= 0 ? decision.pitchOverride : pitch);
            if (source.count == 3)
                return quote(source);
        }
        return -1;
    }
};

// Both the short overlap check and the Director project the same playback gates.
inline int projectedPitch(const PartView& part, std::size_t slot, std::size_t index,
                          const PerformanceControls& controls, const JourneyBlock& clock, int tick) noexcept
{
    const auto& note = part.score->notes[index];
    const bool motif = part.layer == Layer::motif;
    const int anchor = motif ? motifPhraseStart(note) : note.start;
    const auto key = performanceKey(part.layer, note, index);
    const int recall = part.recalled(slot, index, controls, clock);
    int pitch = recall == -1 ? performancePitch(note, controls) : recall;
    if (pitch < 0 || !passesDensity(key, slot, part.density, note.minimumDensity))
        return -1;
    if (clock.duration > 0)
    {
        const double start = clock.seconds + (note.start - tick) * clock.secondsPerTick;
        if (start >= (part.locked ? clock.duration : journeyTailStart(clock.duration)))
            return -1;
        const double time = clock.seconds + (anchor - tick) * clock.secondsPerTick;
        const auto decision = journeyPerformanceNote(part.layer, note, slot, clock.seed, key,
                                                    std::max(0.0, time) / clock.duration, part.locked, clock.shape, recall);
        if (!decision.play)
            return -1;
        if (decision.pitchOverride >= 0)
            pitch = decision.pitchOverride;
    }
    pitch += 12 * part.octave;
    return pitch >= 0 && pitch <= 127 ? pitch : -1;
}

// Choose between the two prepared versions of an answering bass bar. Reply in
// the bar of each four whose second half has the least Motion, and wherever
// Motion clearly drops back. This reads the score alone, so a seek agrees.
inline bool fitsMotion(const PerformanceNote& note, std::span<const PartView> parts,
                       const PerformanceControls& controls, const JourneyBlock& atNote) noexcept
{
    if (!note.motionGap)
        return true;
    constexpr int group = 4;
    const int bar = note.start / ticksPerBar;
    const int first = bar - bar % group;
    std::array<int, group> attacks{};
    for (std::size_t slot = 0; slot < parts.size(); ++slot)
    {
        const auto& part = parts[slot];
        if (part.layer != Layer::motion || !part.score || !part.density)
            continue;
        const auto& notes = part.score->notes;
        for (int i = 0; i < group; ++i)
        {
            const int end = (first + i + 1) * ticksPerBar;
            auto it = std::ranges::lower_bound(notes, end - ticksPerBar / 2, {}, &PerformanceNote::start);
            for (; it != notes.end() && it->start < end; ++it)
                attacks[i] += projectedPitch(part, slot, static_cast<std::size_t>(it - notes.begin()), controls, atNote, note.start) >= 0;
        }
    }
    int quietest = 0, busiest = 0;
    for (int i = 0; i < group; ++i)
    {
        busiest = std::max(busiest, attacks[i]);
        if (attacks[i] <= attacks[quietest])
            quietest = i;
    }
    const int here = bar - first;
    const bool open = here == quietest || (busiest && attacks[here] * 3 <= busiest);
    return open == (note.motionGap > 0);
}

// Evaluate the selected takes at the supporting attack, including on a seek. Keep the
// strongest overlap only: two Motif slots shouldn't duck the same attack twice.
inline int foregroundTrim(std::span<const PartView> parts, Layer layer, int tick, int pitch, int velocity,
                          const PerformanceControls& controls, const JourneyBlock& atNote) noexcept
{
    if (layer != Layer::particles && layer != Layer::ethereal)
        return 0;
    const int lead = layer == Layer::ethereal ? ticksPerBeat : ticksPerBeat / 3;
    int trim = 0;
    for (std::size_t slot = 0; slot < parts.size(); ++slot)
    {
        const auto& part = parts[slot];
        if (part.layer != Layer::motif || !part.score || part.density == 0)
            continue;
        const auto& notes = part.score->notes;
        auto it = std::ranges::lower_bound(notes, tick - part.score->longestNote, {}, &PerformanceNote::start);
        for (; it != notes.end() && it->start <= tick + lead; ++it)
        {
            if (it->end <= tick)
                continue;
            const int melody = projectedPitch(part, slot, static_cast<std::size_t>(it - notes.begin()), controls, atNote, tick);
            if (melody < 0)
                continue;
            const bool close = std::abs(melody - pitch) <= 5;
            const bool together = std::abs(it->start - tick) <= ticksPerBeat / 4;
            trim = std::max(trim, 4 + controls.space / 20 + (close ? 5 : 0) + (together ? 4 : 0));
        }
    }
    return std::min(trim, velocity / 3);
}
}
