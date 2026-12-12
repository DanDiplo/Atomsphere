#pragma once

#include "plugin/OrbitalParameters.h"
#include "core/PerformanceNotes.h"
#include "core/MusicalDirector.h"

namespace atomsphere::plugin
{
struct PerformanceStatus
{
    std::atomic<const Chord*> chord { nullptr };
    std::atomic<int> tempoTenths { 0 };
    std::atomic<int> phase { -1 }; // -1 while stopped or in Endless mode.
    std::atomic<int> journeyPercent { 0 };
    std::atomic<Focus> focus { Focus::ensemble };
    enum class HarmonyState { ready, preparing, unavailable };
    std::atomic<HarmonyState> harmonyState { HarmonyState::ready };
};

class PerformanceView final : public juce::Component
{
public:
    PerformanceView();
    struct Orbital
    {
        juce::String name;
        juce::Colour colour;
        bool operator==(const Orbital&) const = default;
    };

    void update(juce::String chord, unsigned activeSlots, const std::array<Orbital, orbitalSlots>&,
                std::size_t selection, const CaptureSnapshot&, bool live, bool reducedMotion);
    void paint(juce::Graphics&) override;

private:
    void paintNucleus(juce::Graphics&, juce::Rectangle<float>) const;
    void paintMidiField(juce::Graphics&, juce::Rectangle<float>) const;
    juce::String chord;
    std::vector<CapturedNote> notes;
    std::array<Orbital, orbitalSlots> orbitals;
    std::size_t selected = 0;
    std::size_t eventCount = 0;
    std::uint32_t lastMessage = 0;
    unsigned playing = 0;
    std::int64_t displayEnd = 0;
    bool running = false;
    bool motionReduced = false;
};
}
