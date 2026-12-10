#pragma once

#include "core/Ensemble.h"

namespace atomsphere
{
inline constexpr std::size_t maximumDrumMidiBytes = 256 * 1024;
inline constexpr int maximumDrumTemplateBars = 8;
inline constexpr int maximumDrumTemplatePolyphony = 16;

struct DrumTemplate
{
    int loopTicks;
    std::vector<PerformanceNote> hits;
    std::size_t alternateOmission;

    int cycleTicks() const noexcept { return 4 * loopTicks; }
};

DrumTemplate readDrumTemplate(std::span<const std::uint8_t> midi);
LayerScore composeDrumTemplate(const DrumTemplate&, int totalTicks);
}
