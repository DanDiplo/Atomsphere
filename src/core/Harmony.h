#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace atomsphere
{
using PitchClasses = std::uint16_t;
inline constexpr int ticksPerBeat = 480;
inline constexpr int beatsPerBar = 4;
inline constexpr int maxBars = 14'000;

struct Scale
{
    std::string_view name;
    PitchClasses intervals;
};

std::span<const Scale> scales();
PitchClasses scalePitchClasses(int root, const Scale& scale);
bool containsPitch(PitchClasses pitchClasses, int pitch);

enum class HarmonicCycle { free, two, four, eight, automatic };
inline constexpr std::array cycleNames { "Free", "2 chords", "4 chords", "8 chords", "Auto" };
inline constexpr int cycleEvolutionBand(int evolution) noexcept
{
    return evolution >= 75 ? 3 : evolution >= 50 ? 2 : evolution >= 25 ? 1 : 0;
}

struct HarmonySettings
{
    int root = 2;
    Scale scale = scales()[2];
    int bpm = 64;
    int bars = 80;
    int chordBars = 0; // Variable, in four to eight bar phrases.
    int voices = 4;
    int low = 48;
    int high = 72;
    int gravity = 65;
    int tension = 35;
    int staggerMs = 120;
    std::uint32_t seed = 84291;
    bool strictScale = true;
    bool pedalPoint = false;
    bool harmonicArc = false;
    HarmonicCycle cycle = HarmonicCycle::free;
    int cycleBand = 0;
};

struct Chord
{
    int root;
    std::string_view suffix;
    PitchClasses pitchClasses;
    int tension;
    bool operator==(const Chord&) const = default;
};

std::string chordName(const Chord& chord);
const Chord* displayChord(const Chord& chord) noexcept;

struct Voicing
{
    std::array<int, 5> pitches{};
    int size = 0;

    std::span<const int> notes() const { return { pitches.data(), static_cast<std::size_t>(size) }; }
    bool operator==(const Voicing&) const = default;
};

struct VoiceMotion
{
    int retained = 0;
    int semitones = 0;
    int largestLeap = 0;
};

// Match exact pitches first, then the remaining voices in pitch order.
VoiceMotion measureVoiceMotion(const Voicing& from, const Voicing& to);

struct ChordSpan
{
    int startBar;
    int bars;
    Chord chord;
    Voicing voicing;
    bool operator==(const ChordSpan&) const = default;
};

struct MidiEvent
{
    int tick;
    int pitch;
    int velocity; // Zero releases the note.
    bool operator==(const MidiEvent&) const = default;
};

struct Composition
{
    std::vector<ChordSpan> chords;
    std::vector<MidiEvent> events;
    int totalTicks = 0;
};

Composition compose(const HarmonySettings& settings);
}
