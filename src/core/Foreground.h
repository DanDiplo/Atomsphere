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

struct PartView
{
    Layer layer = Layer::foundation;
    const LayerScore* score = nullptr;
    int density = 100;
    int octave = 0;
    bool locked = false;
};

// Both the short overlap check and the Director project the same playback gates.
inline int projectedPitch(const PartView& part, std::size_t slot, std::size_t index,
                          const PerformanceControls& controls, const JourneyBlock& clock, int tick) noexcept
{
    const auto& note = part.score->notes[index];
    const bool motif = part.layer == Layer::motif;
    const int anchor = motif ? motifPhraseStart(note) : note.start;
    const auto key = performanceKey(part.layer, note, index);
    int pitch = performancePitch(note, controls);
    if (pitch < 0 || !passesDensity(key, slot, part.density, note.minimumDensity))
        return -1;
    if (clock.duration > 0)
    {
        const double start = clock.seconds + (note.start - tick) * clock.secondsPerTick;
        if (start >= (part.locked ? clock.duration : journeyTailStart(clock.duration)))
            return -1;
        const double time = clock.seconds + (anchor - tick) * clock.secondsPerTick;
        const auto decision = journeyPerformanceNote(part.layer, note, slot, clock.seed, key,
                                                    std::max(0.0, time) / clock.duration, part.locked);
        if (!decision.play)
            return -1;
        if (decision.pitchOverride >= 0)
            pitch = decision.pitchOverride;
    }
    pitch += 12 * part.octave;
    return pitch >= 0 && pitch <= 127 ? pitch : -1;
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
