#pragma once

#include "core/Harmony.h"

namespace atomsphere
{
inline constexpr int ticksPerBar = ticksPerBeat * beatsPerBar;

enum class Layer : std::size_t { foundation, drone, particles, motif, pulse, ethereal, bass };
inline constexpr std::size_t orbitalSlots = 8;
inline constexpr int orbitalVariations = 3;

struct LayerRoute
{
    Layer layer;
    std::string_view name;
    int channel;
    int low;
    int high;
    int maxPolyphony;
};

inline constexpr std::array layerRoutes {
    LayerRoute { Layer::foundation, "Foundation", 1, 48, 72, 4 },
    LayerRoute { Layer::drone,      "Drone",      2, 36, 55, 2 },
    LayerRoute { Layer::particles,  "Particles",  3, 72, 96, 1 },
    LayerRoute { Layer::motif,      "Motif",      4, 60, 84, 1 },
    LayerRoute { Layer::pulse,      "Pulse",      5, 48, 67, 1 },
    LayerRoute { Layer::ethereal,   "Ethereal",   6, 72, 96, 2 },
    LayerRoute { Layer::bass,      "Bass",       7, 28, 43, 1 },
};
inline constexpr auto defaultLayerCount = static_cast<std::size_t>(Layer::bass);

struct PerformanceControls
{
    int energy = 55;
    int space = 25;
    int evolution = 50;
};

struct Preset
{
    std::string_view id;
    std::string_view name;
    HarmonySettings harmony;
    int particleReserve;
};

std::span<const Preset> ensemblePresets();

struct PerformanceNote
{
    int start;
    int end;
    int pitch;
    int velocity;
    int minimumEnergy = 0;
    int maximumSpace = 100;
    int evolvedPitch = -1;
    int evolutionThreshold = 101;
    bool operator==(const PerformanceNote&) const = default;
};

// A negative pitch means the controls leave this note silent.
int performancePitch(const PerformanceNote& note, const PerformanceControls& controls) noexcept;

struct NoteBoundary
{
    int tick;
    std::size_t note;
    bool onset;
    bool operator==(const NoteBoundary&) const = default;
};

struct LayerScore
{
    std::vector<PerformanceNote> notes;
    std::vector<NoteBoundary> boundaries;
    int longestNote = 0;
};

struct EnsembleScore
{
    int totalTicks;
    std::vector<ChordSpan> chords;
    std::array<LayerScore, layerRoutes.size()> layers;
};

EnsembleScore composeEnsemble(const Preset& preset, int bars, int variation = 0);
}
