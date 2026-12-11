#pragma once

#include "core/Conductor.h"
#include "plugin/OrbitalParameters.h"

namespace atomsphere::plugin
{
inline constexpr auto conductorEnabledId = "conductorEnabled";
inline constexpr auto conductorChannelId = "conductorChannel";
inline constexpr auto conductorTag = "ConductorProfile";

struct ConductorProfile
{
    juce::String name;
    std::array<ControlMapping, maximumControlMappings> mappings{};
    std::size_t size = 0;
    auto entries() const { return std::span(mappings).first(size); }
};

juce::String targetName(ControlTarget);
ConductorProfile factoryControls(bool pads);
juce::String encodeConductorProfile(const ConductorProfile&);
std::optional<ConductorProfile> decodeConductorProfile(const juce::String&);

class ConductorState
{
public:
    ConductorProfile snapshot() const;
    void replace(const ConductorProfile&);
    bool copyMappings(unsigned& version, std::array<ControlMapping, maximumControlMappings>&, std::size_t& count) noexcept;

    static int pack(ControlInput) noexcept;
    static ControlInput unpack(int) noexcept;
    bool observe(ControlInput, bool canLearn) noexcept;

    std::atomic<int> selectedSlot { 0 }, latestMidi { 0 }, learning { -1 };
    std::atomic<int> pending { 0 }, nextTarget { -1 }, ramps { 0 }, lastCommand { -1 };
    std::array<std::atomic<int>, controlValueCount> effective{};
    std::atomic<unsigned> midiActivity { 0 };
    std::atomic<bool> active { false };
    std::atomic<bool> cancel { false }, overflow { false };

private:
    juce::SpinLock lock;
    ConductorProfile profile = factoryControls(false);
    std::atomic<unsigned> revision { 1 };
};
}
