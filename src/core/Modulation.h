#pragma once

#include "core/Harmony.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace atomsphere
{
enum class ModulationShape { triangle, sine, risingSaw, fallingSaw, square };
inline constexpr std::array modulationShapeNames { "Triangle", "Sine", "Rising saw", "Falling saw", "Square" };

inline int modulationPeriodTicks(int periodBeats) noexcept
{
    return std::clamp(periodBeats, 1, 128) * ticksPerBeat;
}

inline int modulationInterval(int periodBeats, ModulationShape shape) noexcept
{
    const int period = modulationPeriodTicks(periodBeats);
    return shape == ModulationShape::square ? period / 2 : std::min(ticksPerBeat / 2, period / 16);
}

inline int modulationValue(std::int64_t tick, int periodBeats, int minimum, int maximum,
                           ModulationShape shape = ModulationShape::triangle) noexcept
{
    const int period = modulationPeriodTicks(periodBeats);
    const int phase = static_cast<int>((tick % period + period) % period);
    const int depth = maximum - minimum;
    switch (shape)
    {
        case ModulationShape::sine:
        {
            const double angle = 2.0 * std::numbers::pi * phase / period;
            return minimum + static_cast<int>(std::lround(depth * (1.0 - std::cos(angle)) / 2.0));
        }
        case ModulationShape::square:
            return phase < period / 2 ? minimum : maximum;
        case ModulationShape::risingSaw:
        case ModulationShape::fallingSaw:
        {
            // Hit both CC endpoints before the saw resets on the next beat cycle.
            const int interval = modulationInterval(periodBeats, shape);
            const int lastStep = period / interval - 1;
            const int position = phase / interval;
            const int level = shape == ModulationShape::risingSaw ? position : lastStep - position;
            return minimum + depth * level / lastStep;
        }
        case ModulationShape::triangle:
            break;
    }
    const auto triangle = 2 * std::min(phase, period - phase);
    return minimum + depth * triangle / period;
}
}
