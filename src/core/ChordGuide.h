#pragma once

#include "core/Harmony.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace atomsphere
{
struct ChordGuide
{
    struct Step
    {
        const Chord* chord = nullptr; // Stable catalogue entry, independent of the prepared score.
        int beats = 0;                // Remaining beats for Now, full length for upcoming chords.
        bool operator==(const Step&) const = default;
    };
    std::array<Step, 3> steps{};
    int beatInBar = 0;
    bool atCursor = false;
    bool operator==(const ChordGuide&) const = default;
};

inline ChordGuide chordGuideAt(std::span<const ChordSpan> chords, int cycleTicks, double tick,
                               double ticksToEnd = std::numeric_limits<double>::infinity()) noexcept
{
    ChordGuide guide;
    if (chords.empty() || cycleTicks <= 0 || !std::isfinite(tick) || tick < 0 || !(ticksToEnd > 0))
        return guide;
    const int position = static_cast<int>(std::fmod(tick, cycleTicks));
    const int beat = position / ticksPerBeat;
    const auto after = std::ranges::upper_bound(chords, beat / beatsPerBar, {}, &ChordSpan::startBar);
    if (after == chords.begin())
        return guide;
    auto span = std::prev(after);
    guide.beatInBar = 1 + beat % beatsPerBar;
    int offset = beat - span->startBar * beatsPerBar;
    // Include the current beat. Ignore floating-point residue at the exact
    // end of a Journey so the opening chord never flashes up as a false cue.
    double remaining = std::ceil((ticksToEnd + std::fmod(tick, ticksPerBeat)) / ticksPerBeat - 1.0e-7);
    for (auto& step : guide.steps)
    {
        if (remaining < 1)
            break;
        const int length = span->bars * beatsPerBar - offset;
        step = { displayChord(span->chord), static_cast<int>(std::min<double>(length, remaining)) };
        remaining -= length;
        offset = 0;
        if (++span == chords.end())
            span = chords.begin();
    }
    return guide;
}
}
