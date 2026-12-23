#pragma once

#include "core/Ensemble.h"
#include "core/Random.h"

namespace atomsphere
{
struct GenesisSlot
{
    Layer type = Layer::foundation;
    bool enabled = false;
    bool locked = false;
    int variant = 0;
    int density = 100;
    int velocity = 0;
    bool operator==(const GenesisSlot&) const = default;
};

struct GenesisSettings
{
    int preset = 0;
    PerformanceControls controls;
    std::array<GenesisSlot, orbitalSlots> slots{};
};

inline GenesisSettings generateUniverse(GenesisSettings settings, std::uint32_t seed)
{
    Random random(seed ^ 0x3b9a792du);
    bool keepSharedControls = false;
    for (const auto& slot : settings.slots)
        keepSharedControls |= slot.enabled && slot.locked;

    // Preserve the original macro draws for existing seeds.
    (void) random.next(3); // The original generator drew from three palettes.
    if (!keepSharedControls)
    {
        settings.controls.energy = 42 + static_cast<int>(random.next(25));
        settings.controls.space = 22 + static_cast<int>(random.next(29));
        settings.controls.evolution = 30 + static_cast<int>(random.next(39));
    }

    for (std::size_t index = 0; index < settings.slots.size(); ++index)
    {
        // Seed each Orbital separately so locking another slot cannot shift this one's choices.
        Random part(seed ^ ((static_cast<std::uint32_t>(index) + 1u) * 0x9e3779b9u));
        auto& slot = settings.slots[index];
        if (!slot.enabled || slot.locked)
            continue;
        // Keep the original lists so an existing seed makes the same choices.
        const auto count = slot.type == Layer::drums ? kitGrooveEnd
                         : slot.type == Layer::bass ? beatBassStyleEnd : orbitalVariations;
        slot.variant = static_cast<int>(part.next(static_cast<std::uint32_t>(count)));
        const bool bed = slot.type == Layer::foundation || slot.type == Layer::drone;
        slot.density = bed ? 100 : 62 + static_cast<int>(part.next(32));
        slot.velocity = static_cast<int>(part.next(11)) - (bed ? 5 : 8);
    }
    return settings;
}
}
