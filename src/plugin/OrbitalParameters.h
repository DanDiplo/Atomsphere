#pragma once

#include "core/Ensemble.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>

namespace atomsphere::plugin
{
enum class Setting : std::size_t {
    enabled, type, channel, solo, density, octave, velocity, locked, variation,
    ccEnabled, ccNumber, ccMinimum, ccMaximum, ccPeriod, ccShape, count
};
inline constexpr auto slotSettings = static_cast<std::size_t>(Setting::count);
inline constexpr auto rootOverrideId = "rootOverride";
inline constexpr auto scaleOverrideId = "scaleOverride";
inline constexpr std::array rootNames { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

struct Tonality
{
    int preset;
    int root;
    int scale;
    bool operator==(const Tonality&) const = default;
    int customKey() const { return (preset * static_cast<int>(rootNames.size()) + root) * static_cast<int>(scales().size()) + scale; }
    bool isFactory() const
    {
        const auto& palette = ensemblePresets()[preset].harmony;
        return root == palette.root && scales()[scale].name == palette.scale.name;
    }
};

inline Tonality tonality(int preset, int rootOverride, int scaleOverride)
{
    const auto palettes = ensemblePresets();
    const auto scalesAvailable = scales();
    preset = std::clamp(preset, 0, static_cast<int>(palettes.size()) - 1);
    const auto& harmony = palettes[preset].harmony;
    const auto factoryScale = std::ranges::find(scalesAvailable, harmony.scale.name, &Scale::name);
    const int root = rootOverride > 0 ? std::clamp(rootOverride - 1, 0, 11) : harmony.root;
    const int scale = scaleOverride > 0 ? std::clamp(scaleOverride - 1, 0, static_cast<int>(scalesAvailable.size()) - 1)
        : static_cast<int>(factoryScale - scalesAvailable.begin());
    return { preset, root, scale };
}

inline juce::String displayText(std::string_view text)
{
    return juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

inline juce::String parameterId(std::size_t slot, Setting setting)
{
    // Keep the enabled parameters recognised by saved M2 instances.
    constexpr std::array legacyEnabled { "foundationEnabled", "", "particlesEnabled", "motifEnabled" };
    if (setting == Setting::enabled && slot < legacyEnabled.size() && *legacyEnabled[slot] != '\0')
        return legacyEnabled[slot];
    constexpr std::array suffixes { "Enabled", "Type", "Channel", "Solo", "Density", "Octave", "Velocity", "Lock", "Variation",
                                    "CcEnabled", "CcNumber", "CcMinimum", "CcMaximum", "CcPeriod", "CcShape" };
    return "orbital" + juce::String(static_cast<int>(slot + 1)) + suffixes.at(static_cast<std::size_t>(setting));
}

inline int parameterValue(const juce::AudioProcessorValueTreeState& state, std::size_t slot, Setting setting)
{
    return static_cast<int>(state.getRawParameterValue(parameterId(slot, setting))->load(std::memory_order_relaxed));
}
}
