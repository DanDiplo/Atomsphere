#pragma once

#include "core/Expression.h"
#include "core/MusicalDirector.h"

namespace atomsphere
{
// Only spend expressive range the player has enabled. CC11 and pressure
// remain independent of explicit modulation lanes and never exceed their limits.
inline int ensembleVolume(std::int64_t tick, Layer layer, int depth, Focus focus) noexcept
{
    const int base = expressionVolume(tick, layer, depth);
    if (layer != Layer::foundation || focus != Focus::motif)
        return base;
    const int position = static_cast<int>(tick % ticksPerBar);
    const double weight = std::min(1.0, std::min(position, ticksPerBar - position) / (0.5 * ticksPerBeat));
    return std::max(127 - static_cast<int>(std::lround(0.6 * depth)), base - static_cast<int>(std::lround(0.18 * depth * weight)));
}

inline int ensemblePressure(Layer layer, int peak, Focus focus, const JourneyBlock& clock) noexcept
{
    if (!peak || clock.duration <= 0.0)
        return peak;
    const double progress = clock.seconds / clock.duration;
    const auto activity = journeyEnvelope(layer, progress, clock.shape).density / 100.0;
    const double strength = layer == Layer::particles && focus == Focus::particles ? 1.0 : 0.58 + 0.42 * activity;
    return static_cast<int>(std::lround(peak * strength));
}

inline int ensembleTouch(Layer layer, int dynamics, Focus focus, const JourneyBlock& clock) noexcept
{
    if (!dynamics)
        return 0;
    if (layer == Layer::particles && focus == Focus::particles)
        return (8 * dynamics + 50) / 100;
    if (layer == Layer::drums && clock.duration > 0)
    {
        const double progress = clock.seconds / clock.duration;
        const auto activity = journeyEnvelope(layer, progress, clock.shape).density / 100.0;
        return -static_cast<int>(std::lround(0.13 * dynamics * (1 - activity)));
    }
    return 0;
}

inline void relaxBass(NoteFeel& feel, const JourneyBlock& clock) noexcept
{
    if (feel.trim && clock.duration > 0)
    {
        const double progress = clock.seconds / clock.duration;
        const auto activity = journeyEnvelope(Layer::bass, progress, clock.shape).density;
        feel.trim = static_cast<int>(std::lround(feel.trim * activity / 100.0));
    }
}
}
