#pragma once

#include "core/Foreground.h"

namespace atomsphere
{
enum class Focus { ensemble, motif, particles, ethereal, pulse, breath };
inline constexpr std::array focusNames { "Ensemble", "Motif", "Particles", "Ethereal", "Pulse", "Breath" };

struct Direction
{
    Focus focus = Focus::ensemble;
    bool returning = false;
    int contrast = 0;
    int lift = 0;

    // Zero means rest. Only new attacks can be affected.
    int velocity(Layer, const PerformanceNote&, int original, bool replying = false, int foregroundTrim = 0) const noexcept;
    bool operator==(const Direction&) const = default;
};

// One instance per render segment or CLI track. The score views never outlive their
// owner. Reconstruct the same section directly on a seek, without replaying history.
class MusicalDirector
{
public:
    std::array<PartView, orbitalSlots> parts{};
    std::span<const ChordSpan> chords;

    Direction at(int tick, const PerformanceControls&, JourneyBlock atTick) noexcept;
    int drumAccent(int tick, const PerformanceNote&, const PerformanceControls&, const JourneyBlock&) const noexcept;

    int performanceAttack(const Direction&, Layer, const PerformanceNote&, int pitch, int velocity,
                          bool replying, const PerformanceControls&, const JourneyBlock&) const noexcept;

private:
    static constexpr int sectionBars = 8;
    int section = -1;
    std::array<Direction, sectionBars> plan{};
    void arrange(const PerformanceControls&, const JourneyBlock& atSection) noexcept;
    bool motifEnters(int tick, const PerformanceControls&, const JourneyBlock&) const noexcept;
};
}
