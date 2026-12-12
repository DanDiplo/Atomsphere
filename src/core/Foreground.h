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

struct MotifPart
{
    const LayerScore* score = nullptr;
    std::size_t slot = 0;
    int density = 100;
    int octave = 0;
    bool locked = false;
};

// Evaluate the selected takes at the supporting attack, including on a seek. Keep the
// strongest overlap only: two Motif slots shouldn't duck the same attack twice.
inline int foregroundTrim(std::span<const MotifPart> parts, Layer layer, int tick, int pitch, int velocity,
                          const PerformanceControls& controls, const JourneyBlock& atNote) noexcept
{
    if (layer != Layer::particles && layer != Layer::ethereal)
        return 0;
    const int lead = layer == Layer::ethereal ? ticksPerBeat : ticksPerBeat / 3;
    int trim = 0;
    for (const auto& part : parts)
    {
        if (!part.score || part.density == 0)
            continue;
        const auto& notes = part.score->notes;
        auto it = std::ranges::lower_bound(notes, tick - part.score->longestNote, {}, &PerformanceNote::start);
        for (; it != notes.end() && it->start <= tick + lead; ++it)
        {
            if (it->end <= tick)
                continue;
            int melody = performancePitch(*it, controls);
            const int anchor = motifPhraseStart(*it);
            const auto key = static_cast<unsigned>(anchor / ticksPerBar);
            if (melody < 0 || !passesDensity(key, part.slot, part.density, it->minimumDensity))
                continue;
            if (atNote.duration > 0.0)
            {
                const double start = atNote.seconds + (it->start - tick) * atNote.secondsPerTick;
                if (start >= atNote.duration || (!part.locked && start >= journeyTailStart(atNote.duration)))
                    continue;
                const double time = atNote.seconds + (anchor - tick) * atNote.secondsPerTick;
                const auto shaped = journeyPerformanceNote(Layer::motif, *it, part.slot, atNote.seed, key,
                                                           std::max(0.0, time) / atNote.duration, part.locked);
                if (!shaped.play)
                    continue;
                if (shaped.pitchOverride >= 0)
                    melody = shaped.pitchOverride;
            }
            melody += 12 * part.octave;
            if (melody < 0 || melody > 127)
                continue;
            const bool close = std::abs(melody - pitch) <= 5;
            const bool together = std::abs(it->start - tick) <= ticksPerBeat / 4;
            trim = std::max(trim, 4 + controls.space / 20 + (close ? 5 : 0) + (together ? 4 : 0));
        }
    }
    return std::min(trim, velocity / 3);
}
}
