#pragma once

#include "core/Ensemble.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>

namespace atomsphere::plugin
{
enum class Setting : std::size_t {
    enabled, type, channel, solo, density, octave, velocity, locked, variation,
    ccEnabled, ccNumber, ccMinimum, ccMaximum, ccPeriod, ccShape, drumGroove, drumRhythm,
    kick, rim, snare, clap, closedHat, pedalHat, openHat, lowTom, ride, tambourine, shaker, crash,
    motifStyle, pulseStyle, thematicMotif, particleReplies, bassStyle,
    dynamics, humanise, articulation, swell, aftertouch,
    drumDynamics, drumHumanise, drumFeel, drumAccent, drumFinesse, spin, beatBass, suspensions, motionStyle, motionRate, answerBass, handPercussion, droneStyle, etherealStyle, count
};
inline constexpr std::array expressionSettings { Setting::dynamics, Setting::humanise, Setting::articulation,
                                                 Setting::swell, Setting::aftertouch };
inline constexpr std::array expressionNames { "Dynamics", "Humanise", "Note length", "Swell (CC11)", "Aftertouch" };
inline constexpr std::array drumExpressionSettings { Setting::drumDynamics, Setting::drumHumanise, Setting::drumFeel,
                                                     Setting::drumAccent, Setting::drumFinesse };
inline constexpr std::array drumExpressionNames { "Dynamics", "Humanise", "Feel", "Accent", "Finesse" };
// Projects saved before Motion had its own slot contain these eight.
inline constexpr std::size_t originalSlots = 8;
inline constexpr auto slotSettings = static_cast<std::size_t>(Setting::count);
inline constexpr auto rootOverrideId = "rootOverride";
inline constexpr auto scaleOverrideId = "scaleOverride";
inline constexpr auto tensionId = "tension";
inline constexpr auto gravityId = "gravity";
inline constexpr auto steadyGrooveId = "steadyGroove";
inline constexpr auto directorId = "musicalDirector";
inline constexpr auto cycleId = "harmonicCycle";
inline constexpr auto arcId = "harmonicArc";
inline constexpr auto journeyShapeId = "journeyShape";
inline constexpr int usePresetHarmony = -1;
inline constexpr std::array rootNames { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

struct Tonality
{
    int preset;
    int root;
    int scale;
    int tension;
    int gravity;
    int arcBars = 0;
    HarmonicCycle cycle = HarmonicCycle::free;
    int cycleBand = 0;
    std::array<MotionRate, orbitalSlots> rates{};
    bool sameHarmony(Tonality other) const noexcept
    {
        other.rates = rates;
        return *this == other;
    }
    bool operator==(const Tonality&) const = default;
    bool samePresetAndKey(const Tonality& other) const noexcept
    {
        return preset == other.preset && root == other.root && scale == other.scale;
    }
    std::int64_t customKey() const noexcept
    {
        const std::int64_t harmony = (((preset * 12 + root) * static_cast<int>(scales().size()) + scale) * 101 + tension) * 101 + gravity;
        const auto key = harmony * (maxBars + 1) + arcBars;
        auto encoded = (key * static_cast<int>(cycleNames.size()) + static_cast<int>(cycle)) * 4 + cycleBand;
        // Nine base-five digits still fit alongside the harmony in the worker key.
        // With the eight factory palettes, a tenth would overflow it.
        static_assert(orbitalSlots == 9 && motionRateNames.size() == 5);
        for (auto rate : rates)
            encoded = encoded * 5 + static_cast<int>(rate);
        return encoded;
    }
    static Tonality fromCustomKey(std::int64_t encoded) noexcept
    {
        std::array<MotionRate, orbitalSlots> rates{};
        for (auto it = rates.rbegin(); it != rates.rend(); ++it)
        {
            *it = static_cast<MotionRate>(encoded % 5);
            encoded /= 5;
        }
        const int band = static_cast<int>(encoded % 4);
        encoded /= 4;
        const auto cycle = static_cast<HarmonicCycle>(encoded % static_cast<int>(cycleNames.size()));
        encoded /= static_cast<int>(cycleNames.size());
        const int bars = static_cast<int>(encoded % (maxBars + 1));
        int key = static_cast<int>(encoded / (maxBars + 1));
        const int gravity = key % 101;
        key /= 101;
        const int tension = key % 101;
        key /= 101;
        const int scaleCount = static_cast<int>(scales().size());
        const int scale = key % scaleCount;
        key /= scaleCount;
        return { key / 12, key % 12, scale, tension, gravity, bars, cycle, band, rates };
    }
    bool isFactory() const
    {
        const auto& palette = ensemblePresets()[preset].harmony;
        return rates == std::array<MotionRate, orbitalSlots>{} && cycle == HarmonicCycle::free && arcBars == 0 && root == palette.root && scales()[scale].name == palette.scale.name
            && tension == palette.tension && gravity == palette.gravity;
    }
};

inline Tonality tonality(int preset, int rootOverride, int scaleOverride, int tension, int gravity)
{
    const auto palettes = ensemblePresets();
    const auto scalesAvailable = scales();
    preset = std::clamp(preset, 0, static_cast<int>(palettes.size()) - 1);
    const auto& harmony = palettes[preset].harmony;
    const auto factoryScale = std::ranges::find(scalesAvailable, harmony.scale.name, &Scale::name);
    const int root = rootOverride > 0 ? std::clamp(rootOverride - 1, 0, 11) : harmony.root;
    const int scale = scaleOverride > 0 ? std::clamp(scaleOverride - 1, 0, static_cast<int>(scalesAvailable.size()) - 1)
        : static_cast<int>(factoryScale - scalesAvailable.begin());
    return { preset, root, scale, tension == usePresetHarmony ? harmony.tension : tension,
             gravity == usePresetHarmony ? harmony.gravity : gravity };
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
                                    "CcEnabled", "CcNumber", "CcMinimum", "CcMaximum", "CcPeriod", "CcShape", "DrumGroove",
                                    "DrumRhythm", "Kick", "Rim", "Snare", "Clap", "ClosedHat", "PedalHat", "OpenHat",
                                    "LowTom", "Ride", "Tambourine", "Shaker", "Crash", "MotifStyle", "PulseStyle",
                                    "ThematicMotif", "ParticleReplies", "BassStyle",
                                    "Dynamics", "Humanise", "Articulation", "Swell", "Aftertouch",
                                    "DrumDynamics", "DrumHumanise", "DrumFeel", "DrumAccent", "DrumFinesse", "Spin", "BeatBass", "Suspensions", "MotionStyle", "MotionRate", "AnswerBass", "HandPercussion", "DroneStyle", "EtherealStyle" };
    static_assert(suffixes.size() == slotSettings);
    return "orbital" + juce::String(static_cast<int>(slot + 1)) + suffixes.at(static_cast<std::size_t>(setting));
}

inline int parameterValue(const juce::AudioProcessorValueTreeState& state, std::size_t slot, Setting setting)
{
    return static_cast<int>(state.getRawParameterValue(parameterId(slot, setting))->load(std::memory_order_relaxed));
}

inline Setting drumMappingSetting(std::size_t voice) noexcept
{
    return static_cast<Setting>(static_cast<std::size_t>(Setting::kick) + voice);
}

inline int bassStyleFor(int variation, int extended, int beat, int answer) noexcept
{
    if (answer > 0)
        return beatBassStyleEnd;
    if (beat > 0)
        return legacyBassStyleCount + beat - 1;
    return extended > 0 ? orbitalVariations + extended - 1 : variation;
}

inline DrumGroove drumGrooveFor(int savedGroove, int legacyVariation, int rhythm, int hands) noexcept
{
    if (hands > 0)
        return DrumGroove::handPercussion;
    if (rhythm > 0)
        return static_cast<DrumGroove>(legacyDrumGrooveCount + rhythm - 1);
    // Keep the original parameter's choice count and automation positions.
    return static_cast<DrumGroove>(savedGroove > 0 ? savedGroove - 1 : legacyVariation);
}
}
