#pragma once

#include "plugin/OrbitalParameters.h"
#include "core/PerformanceNotes.h"
#include "core/MusicalDirector.h"
#include "core/ChordGuide.h"

namespace atomsphere::plugin
{
// One audio writer. Readers retry a concurrent publication on the next UI
// refresh. Never expose a pointer into a score that the worker can retire.
class ChordDisplay
{
public:
    void publish(const ChordGuide& guide) noexcept
    {
        if (guide == last)
            return;
        last = guide;
        ++version;
        for (std::size_t i = 0; i < guide.steps.size(); ++i)
        {
            chords[i].store(guide.steps[i].chord);
            beats[i].store(guide.steps[i].beats);
        }
        beat.store(guide.beatInBar);
        atCursor.store(guide.atCursor);
        ++version;
    }

    void read(ChordGuide& result) const noexcept
    {
        const auto before = version.load();
        if (before % 2 != 0)
            return;
        ChordGuide next;
        for (std::size_t i = 0; i < next.steps.size(); ++i)
            next.steps[i] = { chords[i].load(), beats[i].load() };
        next.beatInBar = beat.load();
        next.atCursor = atCursor.load();
        if (version.load() == before)
            result = next;
    }

private:
    ChordGuide last;
    std::atomic<unsigned> version{};
    std::array<std::atomic<const Chord*>, 3> chords{};
    std::array<std::atomic<int>, 3> beats{};
    std::atomic<int> beat{};
    std::atomic<bool> atCursor{};
};

struct PerformanceStatus
{
    enum class Cue { waiting, off, soloMuted, zeroDensity, energy, space, evolution, density, journey, directorRest, range };
    std::array<std::atomic<Cue>, orbitalSlots> lastCue{};
    ChordDisplay harmony;
    std::atomic<int> tempoTenths { 0 };
    std::atomic<int> phase { -1 }; // -1 while stopped or in Endless mode.
    std::atomic<int> journeyPercent { 0 };
    std::atomic<int> elapsedSeconds { 0 };
    std::atomic<Focus> focus { Focus::ensemble };
    enum class HarmonyState { ready, preparing, unavailable };
    std::atomic<HarmonyState> harmonyState { HarmonyState::ready };
};

class PerformanceView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    PerformanceView();
    struct Orbital
    {
        juce::String name;
        juce::Colour colour;
        PerformanceStatus::Cue cue = PerformanceStatus::Cue::waiting;
        bool operator==(const Orbital&) const = default;
    };

    void update(juce::String chord, unsigned activeSlots, const std::array<Orbital, orbitalSlots>&,
                std::size_t selection, const CaptureSnapshot&, bool live, bool reducedMotion);
    void paint(juce::Graphics&) override;
    void setJourney(bool enabled, JourneyShape, int seconds, int elapsed);
    void setChords(bool enabled, const ChordGuide&, const juce::String& idleMessage);

private:
    void paintChords(juce::Graphics&, juce::Rectangle<float>) const;
    bool chordsVisible = false;
    ChordGuide guide;
    juce::String idleText;
    void paintNucleus(juce::Graphics&, juce::Rectangle<float>) const;
    void paintMidiField(juce::Graphics&, juce::Rectangle<float>) const;
    void paintJourney(juce::Graphics&, juce::Rectangle<float>) const;
    int duration = 0, elapsed = 0;
    JourneyShape shape = JourneyShape::classic;
    std::array<juce::Path, 2> activityCurves;
    juce::String chord;
    juce::String controllers;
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
