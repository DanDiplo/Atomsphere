#pragma once

#include <algorithm>
#include <array>

namespace atomsphere
{
enum class JourneyShape { classic, waves, slowBloom, ebbAndFlow, stillness };
inline constexpr std::array journeyShapeNames { "Classic", "Waves", "Slow Bloom", "Ebb and Flow", "Stillness" };
inline constexpr std::array journeyShapeIds { "classic", "waves", "slow-bloom", "ebb-and-flow", "stillness" };

// The five landmarks stay aligned with the harmonic arc. Shape the energy
// between them, with separate breathing room for melody and rhythm.
struct JourneyMotion
{
    double melody = 1, rhythm = 1;
    double velocity = 0;
};

inline JourneyMotion journeyMotion(JourneyShape shape, double progress) noexcept
{
    const auto rise = [](double x) {
        x = std::clamp(x, 0.0, 1.0);
        return x * x * (3.0 - 2.0 * x);
    };
    const auto dip = [&](double centre, double width) {
        const double x = (progress - centre) / width;
        return rise(1.0 - (x < 0 ? -x : x));
    };
    switch (shape)
    {
        case JourneyShape::waves:
        {
            const double rest = dip(0.33, 0.09) + dip(0.52, 0.085) + dip(0.74, 0.075);
            return { 1 - 0.60 * rest, 1 - 0.84 * rest, -14 * rest };
        }
        case JourneyShape::slowBloom:
        {
            const double bloom = rise((progress - 0.27) / 0.34);
            return { 0.32 + 0.68 * bloom, 0.12 + 0.88 * bloom, -12 * (1 - bloom) + 4 * dip(0.62, 0.10) };
        }
        case JourneyShape::ebbAndFlow:
        {
            const double ebb = dip(0.24, 0.11) + dip(0.46, 0.11) + dip(0.69, 0.12);
            return { 0.56 + 0.44 * ebb, 1 - 0.92 * ebb, -7 * ebb };
        }
        case JourneyShape::stillness: return { 0.46, 0.23, -10 };
        case JourneyShape::classic: return {};
    }
    return {};
}

enum class JourneyPhase { opening, emergence, expansion, resolution, dissolution };
inline constexpr std::array journeyPhaseEnds { 0.15, 0.36, 0.65, 0.84, 1.0 };

inline JourneyPhase journeyPhase(double progress) noexcept
{
    // Reconstructing a phrase onset from different host blocks can put
    // the same boundary a few floating-point units on either side.
    progress += 1e-12;
    if (progress < journeyPhaseEnds[0]) return JourneyPhase::opening;
    if (progress < journeyPhaseEnds[1]) return JourneyPhase::emergence;
    if (progress < journeyPhaseEnds[2]) return JourneyPhase::expansion;
    if (progress < journeyPhaseEnds[3]) return JourneyPhase::resolution;
    return JourneyPhase::dissolution;
}
}
