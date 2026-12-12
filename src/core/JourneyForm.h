#pragma once

#include <array>

namespace atomsphere
{
enum class JourneyPhase { opening, emergence, expansion, resolution, dissolution };
inline constexpr std::array journeyPhaseEnds { 0.15, 0.36, 0.65, 0.84, 1.0 };

inline JourneyPhase journeyPhase(double progress) noexcept
{
    if (progress < journeyPhaseEnds[0]) return JourneyPhase::opening;
    if (progress < journeyPhaseEnds[1]) return JourneyPhase::emergence;
    if (progress < journeyPhaseEnds[2]) return JourneyPhase::expansion;
    if (progress < journeyPhaseEnds[3]) return JourneyPhase::resolution;
    return JourneyPhase::dissolution;
}
}
