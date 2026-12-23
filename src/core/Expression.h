#pragma once

#include "core/Ensemble.h"

#include <algorithm>
#include <cmath>

namespace atomsphere
{
struct Expression
{
    int dynamics = 0;
    int humanise = 0;
    int articulation = 0;
    int swell = 0;
    int aftertouch = 0;

    bool controllers() const noexcept { return swell || aftertouch; }
};

inline Expression naturalExpression(Layer layer) noexcept
{
    switch (layer)
    {
        case Layer::foundation: return { 32, 18, 0, 38, 24 };
        case Layer::drone:      return { 22, 0, 0, 28, 18 };
        case Layer::ethereal:   return { 38, 32, 18, 42, 36 };
        case Layer::motif:      return { 58, 42, 45, 24, 42 };
        case Layer::particles:  return { 50, 50, 38, 18, 16 };
        case Layer::pulse:      return { 32, 18, 35, 12, 12 };
        case Layer::bass:       return { 35, 22, 28, 12, 16 };
        case Layer::motion:     return { 42, 24, 16, 20, 32 };
        case Layer::drums:      return {};
    }
    return {};
}

inline constexpr int maxExpressionDelay = 12;
inline constexpr int maxExpressionTrim = 120;
inline constexpr int expressionInterval = ticksPerBeat / 12;

struct NoteFeel
{
    int delay = 0;
    int trim = 0;
    int velocity = 0;
};

struct DrumExpression
{
    int dynamics = 0;
    int humanise = 0;
    int feel = 0;
    int accent = 0;
    int finesse = 0;
};

inline constexpr DrumExpression naturalDrums(DrumGroove groove) noexcept
{
    // Negative Feel anticipates the beat, positive Feel sits behind the kick.
    switch (groove)
    {
        case DrumGroove::sparse:      return { 28, 22,  10, 28, 35 };
        case DrumGroove::halfTime:    return { 42, 26,  24, 35, 34 };
        case DrumGroove::syncopated:  return { 36, 27, -12, 32, 43 };
        case DrumGroove::fourOnFloor: return { 28, 12,   0, 26, 28 };
        case DrumGroove::tripHop:     return { 46, 32,  32, 34, 46 };
        case DrumGroove::brokenBeat:  return { 46, 34, -16, 38, 50 };
        case DrumGroove::lazyShuffle: return { 38, 32,  20, 30, 48 };
        case DrumGroove::dubAmbient:  return { 38, 25,  38, 32, 40 };
        case DrumGroove::afterHours:  return { 42, 30,  28, 34, 48 };
        case DrumGroove::progressive: return { 32, 14,  -8, 38, 32 };
        case DrumGroove::handPercussion: return { 40, 34, 12, 30, 48 };
    }
    return {};
}

inline constexpr DrumExpression naturalTemplate { 22, 12, 0, 20, 25 };

inline bool drumDetail(int pitch) noexcept
{
    switch (pitch)
    {
        case drumHat: case 44: case 46: case drumCrash: case 51: case 52: case 53:
        case 54: case 55: case 57: case 59: case 70: case 82: return true;
        default: return false;
    }
}

inline NoteFeel drumFeel(const LayerScore& score, std::size_t index, const DrumExpression& amount) noexcept
{
    if (!(amount.dynamics || amount.humanise || amount.feel || amount.finesse))
        return {};
    const auto& n = score.notes[index];
    const bool kick = n.pitch == drumKick || n.pitch == 35;
    const bool detail = drumDetail(n.pitch);
    const bool ghost = (!detail && n.velocity < 45) || n.role == PerformanceNote::Role::leadIn;
    const int position = n.start % ticksPerBar;
    // Read the nearest sixteenth so a swung or slightly late hit retains its role.
    const int step = (position + ticksPerBeat / 8) / (ticksPerBeat / 4);
    const int weight = ghost ? -8 : step == 0 ? 10 : step % 4 == 0 ? 5 : step % 2 == 0 ? -3 : -6;
    auto draw = static_cast<unsigned>(n.start) * 0x9e3779b9u ^ static_cast<unsigned>(n.pitch) * 0x85ebca6bu;
    draw = (draw ^ (draw >> 16)) * 0x7feb352du;
    draw ^= draw >> 15;
    const int touch = static_cast<int>((draw >> 8) % 11) - 5;
    const int hand = step % 2 ? -7 : step % 4 ? (step % 8 == 2 ? 3 : -4) : 5;
    const int colour = detail ? hand + static_cast<int>((draw >> 16) % 9) - 4 : 0;
    const int velocity = (weight * amount.dynamics + touch * amount.humanise + colour * amount.finesse) / 100;
    if (kick)
        return { 0, 0, velocity };

    const int jitter = static_cast<int>(draw % 17) - 8;
    const int timing = amount.feel * maxExpressionDelay + jitter * amount.humanise;
    int offset = std::clamp((timing + (timing < 0 ? -50 : 50)) / 100, -maxExpressionDelay, maxExpressionDelay);
    // Stay inside the bar and keep the original release. Never advance over a
    // release, including in a dense imported loop with back-to-back strokes.
    if (offset < 0)
    {
        offset = std::max(offset, -position);
        auto it = std::ranges::upper_bound(score.boundaries, n.start, {}, &NoteBoundary::tick);
        while (it != score.boundaries.begin() && (--it)->tick > n.start + offset)
            if (!it->onset)
            {
                offset = it->tick - n.start;
                break;
            }
    }
    offset = std::min({ offset, ticksPerBar - 1 - position, (n.end - n.start) / 3 });
    return { offset, 0, velocity };
}

// Address each attack independently so a seek or a different host buffer size
// produces the same performance. Keep rhythmic anchors on the original grid.
inline NoteFeel noteFeel(const LayerScore& score, std::size_t index, Layer layer, const Expression& amount) noexcept
{
    if (layer == Layer::drums || !(amount.humanise || amount.dynamics || amount.articulation))
        return {};
    const auto& n = score.notes[index];
    const bool sustained = layer == Layer::foundation || layer == Layer::drone;
    const bool anchor = (layer == Layer::bass && n.role == PerformanceNote::Role::anchor)
                     || (layer == Layer::pulse && n.start % ticksPerBeat == 0);
    auto draw = static_cast<unsigned>(n.start) * 0x9e3779b9u ^ static_cast<unsigned>(n.pitch) * 0x85ebca6bu;
    draw = (draw ^ (draw >> 16)) * 0x7feb352du;
    draw ^= draw >> 15;
    const int length = n.end - n.start;
    const int delay = anchor ? 0 : std::min({ length / 5, ticksPerBar - 1 - n.start % ticksPerBar,
        static_cast<int>(draw % (maxExpressionDelay + 1)) * amount.humanise / 100 });
    const int beat = n.start % ticksPerBar / ticksPerBeat;
    constexpr std::array accents { 5, -2, 2, -4 };
    int accent = accents[beat];
    bool ending = false;
    if (layer == Layer::motif)
    {
        const bool first = index == 0 || motifPhraseStart(score.notes[index - 1]) != motifPhraseStart(n);
        ending = index + 1 == score.notes.size() || motifPhraseStart(score.notes[index + 1]) != motifPhraseStart(n);
        accent = first ? 4 : ending ? -8 : beat < 2 ? 9 : 2;
    }
    else if (sustained)
    {
        constexpr std::array rise { -5, -1, 5, 2 };
        accent = rise[n.start / (2 * ticksPerBar) % 4];
    }
    // Leave phrase endings connected. Even at full separation, pad voices
    // release at most a sixteenth early and short pickups keep their shape.
    const int separation = 8 + static_cast<int>((draw >> 8) % 22);
    const int gap = sustained ? std::min(length / 10, 30 + separation * 3) : length * separation / 100;
    const int trim = ending ? 0 : std::min(maxExpressionTrim, gap) * amount.articulation / 100;
    const int touch = static_cast<int>((draw >> 16) % 11) - 5;
    return { delay, trim, (accent * amount.dynamics + touch * amount.humanise) / 100 };
}

// CC11 is a slow phrase swell. Channel pressure instead follows the strongest
// sounding voice, building after the attack and relaxing before release.
inline int expressionVolume(std::int64_t tick, Layer layer, int depth) noexcept
{
    const int period = ticksPerBar * (layer == Layer::motif || layer == Layer::pulse ? 2 : 4);
    const int phase = static_cast<int>(tick % period);
    const double x = 2.0 * std::min(phase, period - phase) / period;
    return 127 - static_cast<int>(std::lround(depth * 0.6 * (1.0 - x * x * (3.0 - 2.0 * x))));
}

struct PressureVoice
{
    std::int64_t start = 0, end = 0;
    int velocity = 0;

    int value(std::int64_t tick, int peak) const noexcept
    {
        if (tick <= start || tick >= end || !velocity)
            return 0;
        const double ramp = std::min(0.4 * (end - start), 1.5 * ticksPerBeat);
        const double fraction = std::min(1.0, std::min(tick - start, end - tick) / ramp);
        return static_cast<int>(std::lround(peak * std::min(1.0, velocity / 88.0) * fraction));
    }
};
}
