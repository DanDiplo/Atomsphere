#pragma once

#include "core/Ensemble.h"

#include <algorithm>

namespace atomsphere
{
inline constexpr int defaultJourneyMinutes = 15;
enum class JourneyPhase { opening, emergence, expansion, resolution, dissolution };

inline JourneyPhase journeyPhase(double progress) noexcept
{
    if (progress < 0.15) return JourneyPhase::opening;
    if (progress < 0.36) return JourneyPhase::emergence;
    if (progress < 0.65) return JourneyPhase::expansion;
    if (progress < 0.84) return JourneyPhase::resolution;
    return JourneyPhase::dissolution;
}

struct JourneyDecision
{
    bool play;
    int velocityTrim;
};

inline JourneyDecision journeyNote(Layer layer, std::size_t slot, std::uint32_t seed, std::uint32_t eventKey,
                                  double progress, bool locked) noexcept
{
    if (progress < 0.0 || progress >= 1.0)
        return { false, 0 };
    if (locked)
        return { true, 0 };

    struct Point { double progress; std::array<int, layerRoutes.size()> density; int velocity; };
    constexpr std::array form {
        Point { 0.00, { 100, 100,   0,   0,   0,   0,   0 }, -12 },
        Point { 0.12, { 100, 100,  18,   0,   0,  28,  12 }, -10 },
        Point { 0.35, { 100, 100,  80,  90,  66,  84,  85 },  -2 },
        Point { 0.54, { 100, 100, 100, 100, 100, 100, 100 },   5 },
        Point { 0.70, { 100, 100,  88,  76,  60,  86,  76 },   0 },
        Point { 0.85, { 100, 100,  30,  32,   0,  50,  31 },  -9 },
        Point { 0.96, { 100, 100,   0,   0,   0,   0,   0 }, -16 },
        Point { 1.00, { 100, 100,   0,   0,   0,   0,   0 }, -20 },
    };
    const auto following = std::ranges::upper_bound(form, progress, {}, &Point::progress);
    const auto& after = *following;
    const auto& before = *std::prev(following);
    const double fraction = (progress - before.progress) / (after.progress - before.progress);
    const double curve = fraction * fraction * (3.0 - 2.0 * fraction);
    const auto type = static_cast<std::size_t>(layer);
    const double density = before.density[type] + curve * (after.density[type] - before.density[type]);
    const int trim = static_cast<int>(before.velocity + curve * (after.velocity - before.velocity));

    auto draw = seed ^ ((static_cast<std::uint32_t>(slot) + 1u) * 0x9e3779b9u) ^ (eventKey * 0x85ebca6bu);
    draw ^= draw >> 16;
    draw *= 0x7feb352du;
    draw ^= draw >> 15;
    return { draw % 10'000 < density * 100.0, trim };
}
}
