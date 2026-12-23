#pragma once

#include "core/Ensemble.h"

#include <optional>

namespace atomsphere
{
enum class Control : std::uint8_t {
    energy, space, evolution, generate, journey, seed,
    enabled, solo, lock, density, velocity, variation, drumGroove, drumStyle, tension, gravity, bassStyle, beatBass, answerBass, percussion,
    panic, genesis, rollSeed, regenerateSelected, regenerateAll, restartJourney, build, breakdown, bloom, dissolve, markCapture,
    count
};

struct ControlInfo { const char* id; const char* name; int low, high; bool perSlot, command; };
inline constexpr std::array controlInfo {
    ControlInfo { "energy", "Energy", 0, 100, false, false },
    ControlInfo { "space", "Space", 0, 100, false, false },
    ControlInfo { "evolution", "Evolution", 0, 100, false, false },
    ControlInfo { "generate", "Generate notes", 0, 1, false, false },
    ControlInfo { "journey", "Journey mode", 0, 1, false, false },
    ControlInfo { "seed", "Genesis seed", 0, 999999, false, false },
    ControlInfo { "enabled", "Enabled", 0, 1, true, false },
    ControlInfo { "solo", "Solo", 0, 1, true, false },
    ControlInfo { "lock", "Lock variation", 0, 1, true, false },
    ControlInfo { "density", "Density", 0, 100, true, false },
    ControlInfo { "velocity", "Velocity trim", -24, 24, true, false },
    ControlInfo { "variation", "Variation", 0, orbitalVariations - 1, true, false },
    ControlInfo { "drum-groove", "Drum groove", 0, legacyDrumGrooveCount, true, false },
    ControlInfo { "drum-style", "Drum style", 0, kitGrooveEnd - legacyDrumGrooveCount, true, false },
    ControlInfo { "tension", "Tension", 0, 100, false, false },
    ControlInfo { "gravity", "Gravity", 0, 100, false, false },
    ControlInfo { "bass-style", "Bass style", 0, legacyBassStyleCount - orbitalVariations, true, false },
    ControlInfo { "beat-bass", "Beat bass", 0, beatBassStyleEnd - legacyBassStyleCount, true, false },
    ControlInfo { "answer-bass", "Answer bass", 0, 1, true, false },
    ControlInfo { "hand-percussion", "Hand percussion", 0, 1, true, false },
    ControlInfo { "panic", "Panic", 0, 1, false, true },
    ControlInfo { "genesis", "Generate Universe", 0, 1, false, true },
    ControlInfo { "roll-seed", "Roll seed", 0, 1, false, true },
    ControlInfo { "regenerate-selected", "Regenerate selected Orbital", 0, 1, false, true },
    ControlInfo { "regenerate-all", "Regenerate unlocked Orbitals", 0, 1, false, true },
    ControlInfo { "restart-journey", "Start or restart Journey", 0, 1, false, true },
    ControlInfo { "build", "Build", 0, 1, false, true },
    ControlInfo { "breakdown", "Breakdown", 0, 1, false, true },
    ControlInfo { "bloom", "Bloom", 0, 1, false, true },
    ControlInfo { "dissolve", "Dissolve", 0, 1, false, true },
    ControlInfo { "mark-capture", "Mark MIDI capture", 0, 1, false, true }
};
static_assert(controlInfo.size() == static_cast<std::size_t>(Control::count));

struct ControlTarget
{
    Control control = Control::energy;
    int slot = 0;
    std::size_t index() const noexcept { return static_cast<std::size_t>(control) * orbitalSlots + slot; }
    const ControlInfo& info() const noexcept { return controlInfo[static_cast<std::size_t>(control)]; }
    bool operator==(const ControlTarget&) const = default;
};
inline constexpr auto controlValueCount = static_cast<std::size_t>(Control::panic) * orbitalSlots;

enum class MidiControlType : std::uint8_t { note, cc };
enum class ControlBehaviour : std::uint8_t { trigger, toggle, momentary, absolute, velocity, increment, decrement, ramp };
enum class ControlTiming : std::uint8_t { immediate, beat, bar, phrase, chord, phase };
inline constexpr std::array controlBehaviourNames { "Trigger", "Toggle", "Momentary", "Absolute", "Velocity", "Increment", "Decrement", "Ramp" };
inline constexpr std::array controlTimingNames { "Immediate", "Next beat", "Next bar", "Next phrase", "Next chord", "Next phase" };

struct ControlMapping
{
    MidiControlType type = MidiControlType::cc;
    int channel = 0; // 0 follows the project's input channel.
    int number = 1;
    ControlTarget target;
    ControlBehaviour behaviour = ControlBehaviour::absolute;
    int low = 0, high = 100;
    ControlTiming timing = ControlTiming::immediate;
    double beats = 4.0;
    std::optional<int> returnValue;
    bool enabled = true, invert = false, pickup = false, smooth = true;
    bool operator==(const ControlMapping&) const = default;
};
inline constexpr std::size_t maximumControlMappings = 64;
inline constexpr std::size_t maximumPendingControls = 64;

bool validControlMapping(const ControlMapping&) noexcept;
bool conflictingControls(const ControlMapping&, const ControlMapping&, int inputChannel) noexcept;

struct ControlInput
{
    MidiControlType type;
    int channel, number, value;
    bool release = false;
};

struct ControlClock
{
    double beat = 0.0, seconds = 0.0, elapsed = 0.0;
    bool playing = false;
    std::optional<double> nextChord, nextPhase;
};

// Callbacks run in the audio thread. Changed values are already effective in the engine.
class ConductorActions
{
public:
    virtual ~ConductorActions() = default;
    virtual void valueChanged(ControlTarget target, int value, int hostValue) noexcept = 0;
    virtual void execute(ControlTarget target, const ControlClock&) noexcept = 0;
};

class Conductor
{
public:
    explicit Conductor(ConductorActions& actions) : actions(actions) {}

    void configure(std::span<const ControlMapping>, int inputChannel) noexcept;
    void sync(ControlTarget, int hostValue, bool echoed) noexcept;
    int value(ControlTarget) const noexcept;
    void set(ControlTarget, int value) noexcept;
    void startRamp(ControlTarget, int value, double beats, bool smooth, std::optional<int> returnValue,
                   const ControlClock&) noexcept;
    void receive(ControlInput, const ControlClock&) noexcept;
    void advance(const ControlClock&) noexcept;
    void reset() noexcept;
    void rebase() noexcept;
    void cancelPending() noexcept { pendingCount = 0; }

    std::size_t pending() const noexcept { return pendingCount; }
    std::optional<ControlTarget> nextPending() const noexcept;
    std::size_t rampCount() const noexcept;
    bool overflowed() const noexcept { return overflow; }
    int nextSample(const ControlClock& origin, double beatsPerSample, double secondsPerSample, int limit) const noexcept;

private:
    struct Value { int host = 0, current = 0, momentary = 0; bool known = false, held = false; };
    struct Source { unsigned pressed = 0; bool acquired = false; int previous = -1, momentary = 0; unsigned order = 0; double expires = 0; };
    struct Pending { std::size_t row; int value; double due; bool seconds; };
    struct Ramp
    {
        ControlTarget target;
        double start = 0, end = 0, next = 0;
        int from = 0, to = 0;
        std::optional<int> returnValue;
        bool smooth = true, active = false;
    };

    void invoke(std::size_t row, int value, const ControlClock&) noexcept;
    void schedule(std::size_t row, int value, const ControlClock&) noexcept;
    void refreshHold(ControlTarget) noexcept;
    void cancelRow(std::size_t row) noexcept;
    void rampTo(ControlTarget, int from, int to, double beats, bool smooth, std::optional<int> returnValue, double beat) noexcept;

    ConductorActions& actions;
    std::array<Value, controlValueCount> values{};
    std::array<Source, maximumControlMappings> sources{};
    std::array<ControlMapping, maximumControlMappings> mappings{};
    std::array<Pending, maximumPendingControls> queue{};
    std::array<Ramp, controlValueCount> ramps{};
    std::size_t mappingCount = 0, pendingCount = 0;
    int inputChannel = 16;
    unsigned holdOrder = 0;
    bool overflow = false;
};
}
