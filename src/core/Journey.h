#pragma once

#include "core/Ensemble.h"
#include "core/JourneyForm.h"

#include <algorithm>

namespace atomsphere
{
inline constexpr int defaultJourneyMinutes = 15;
struct JourneyBlock
{
    double seconds = 0.0;
    double duration = 0.0;
    double secondsPerTick = 0.0;
    std::uint32_t seed = 0;
    JourneyShape shape = JourneyShape::classic;
};

struct JourneyDecision
{
    bool play;
    int velocityTrim;
    int pitchOverride = -1;

    int velocityFor(const PerformanceNote& note, int velocity) const noexcept
    {
        // Cap the actual attack after Energy and Space have shaped it.
        if (note.timekeeper && pitchOverride == softPulse(note))
            velocity = std::min(velocity, 38);
        if (note.pitch == drumRim && pitchOverride == drumSnare)
            velocity = velocity * 4 / 5;
        return velocity + velocityTrim;
    }
};

inline double journeyTailStart(double duration) noexcept
{
    return duration - std::clamp(duration * 0.08, 2.0, 16.0);
}

inline bool sustainsThroughJourneyTail(Layer layer) noexcept
{
    return layer == Layer::foundation || layer == Layer::drone;
}

inline double journeyReleaseTime(double duration, Layer layer, std::size_t voice) noexcept
{
    const double start = journeyTailStart(duration);
    const double fraction = layer == Layer::foundation ? 0.30 + 0.125 * voice
                          : layer == Layer::drone ? 0.87 + 0.025 * voice : 0.25;
    return start + fraction * (duration - start);
}

struct JourneyEnvelope { double density; int trim; };

inline JourneyEnvelope journeyEnvelope(Layer layer, double progress, JourneyShape shape) noexcept
{
    progress = std::clamp(progress, 0.0, 1.0);
    struct Point { double progress; std::array<int, layerRoutes.size()> density; int velocity; };
    constexpr std::array form {
        Point { 0.00, { 100, 100,   0,   0,   0,   0,   0,   0,   0 }, -12 },
        Point { 0.12, { 100, 100,  18,   0,   0,  28,  12,   0,  24 }, -10 },
        Point { 0.35, { 100, 100,  80,  90,  66,  84,  85,  70,  76 },  -2 },
        Point { 0.54, { 100, 100, 100, 100, 100, 100, 100, 100, 100 },   5 },
        Point { 0.70, { 100, 100,  88,  76,  60,  86,  76,  65,  74 },   0 },
        Point { 0.85, { 100, 100,  30,  32,   0,  50,  31,  12,  36 }, -12 },
        Point { 0.96, { 100, 100,   0,   0,   0,   0,   0,   0,   0 }, -29 },
        Point { 1.00, { 100, 100,   0,   0,   0,   0,   0,   0,   0 }, -36 },
    };
    const auto following = std::min(form.end() - 1, std::ranges::upper_bound(form, progress, {}, &Point::progress));
    const auto& after = *following;
    const auto& before = *std::prev(following);
    const double fraction = (progress - before.progress) / (after.progress - before.progress);
    const double curve = fraction * fraction * (3.0 - 2.0 * fraction);
    const auto type = static_cast<std::size_t>(layer);
    const auto motion = journeyMotion(shape, progress);
    const double amount = layer == Layer::foundation || layer == Layer::drone ? 1.0
        : layer == Layer::bass || layer == Layer::drums || layer == Layer::pulse ? motion.rhythm : motion.melody;
    const double density = amount * (before.density[type] + curve * (after.density[type] - before.density[type]));
    const int trim = static_cast<int>(before.velocity + curve * (after.velocity - before.velocity) + motion.velocity);
    return { density, trim };
}

inline JourneyDecision journeyNote(Layer layer, std::size_t slot, std::uint32_t seed, std::uint32_t eventKey,
                                  double progress, bool locked, JourneyShape shape = JourneyShape::classic) noexcept
{
    if (progress < 0.0 || progress >= 1.0)
        return { false, 0 };
    if (locked)
        return { true, 0 };
    const auto [density, trim] = journeyEnvelope(layer, progress, shape);
    auto draw = seed ^ ((static_cast<std::uint32_t>(slot) + 1u) * 0x9e3779b9u) ^ (eventKey * 0x85ebca6bu);
    draw ^= draw >> 16;
    draw *= 0x7feb352du;
    draw ^= draw >> 15;
    return { draw % 10'000 < density * 100.0, trim };
}

inline JourneyDecision journeyPerformanceNote(Layer layer, const PerformanceNote& note, std::size_t slot,
                                               std::uint32_t seed, std::uint32_t eventKey,
                                               double progress, bool locked, JourneyShape shape = JourneyShape::classic,
                                               int remembered = -1) noexcept
{
    if (locked || progress < 0.0 || progress >= 1.0)
        return journeyNote(layer, slot, seed, eventKey, progress, locked, shape);

    // Spin builds the same repeating figure step by step instead of
    // rolling an independent probability for every pulse.
    if (layer == Layer::pulse && note.minimumDensity > 0)
    {
        const auto [density, trim] = journeyEnvelope(layer, progress, shape);
        return { density >= note.minimumDensity, trim };
    }
    auto decision = journeyNote(layer, slot, seed, eventKey, progress, false, shape);

    // Use the phrase anchor's phase for the whole gesture, including its last note.
    if (layer == Layer::motif)
    {
        const auto phase = journeyPhase(progress);
        if (phase == JourneyPhase::expansion && remembered >= 0)
            return { decision.play, decision.velocityTrim - 2, remembered };
        if (remembered != -1)
            return { remembered >= 0, decision.velocityTrim - 4, remembered };
        if (phase == JourneyPhase::expansion)
            decision.pitchOverride = note.expansionPitch;
        if (phase >= JourneyPhase::resolution)
        {
            if (note.recallPitch == PerformanceNote::recallRest)
                decision.play = false;
            else
                decision.pitchOverride = note.recallPitch;
        }
        return decision;
    }
    if (layer != Layer::bass && layer != Layer::drums)
        return decision;

    if (note.importedDrumHit)
        decision.velocityTrim = 0;

    using Role = PerformanceNote::Role;
    const int bar = note.start / ticksPerBar;
    const auto phase = journeyPhase(progress);
    // Reduce the kit in layers instead of dropping random beats. Keep a pulse
    // through quiet passages and let the bass mark alternate downbeats.
    if (shape != JourneyShape::classic && phase != JourneyPhase::opening && phase != JourneyPhase::dissolution)
    {
        const double activity = journeyMotion(shape, progress).rhythm;
        if (activity < 0.42)
        {
            const bool pulse = note.timekeeper && note.start % ticksPerBar < ticksPerBeat;
            const bool anchor = note.role == Role::anchor && bar % 2 == 0 && (note.importedDrumHit
                || note.start % ticksPerBar < ticksPerBeat);
            return { pulse || anchor, decision.velocityTrim, pulse ? softPulse(note) : -1 };
        }
        if (activity < 0.72 && note.role > Role::anchor && !note.timekeeper)
            return { false, 0 };
    }
    // Keep the groove's half-bar pulse between the widely spaced entrance and exit kicks.
    if (note.timekeeper && ((phase == JourneyPhase::emergence && progress < 0.22)
                            || (phase == JourneyPhase::dissolution && progress < 0.90)))
        return { true, decision.velocityTrim, softPulse(note) };
    switch (phase)
    {
        case JourneyPhase::opening:
            decision.play = layer == Layer::bass && progress >= 0.09 && note.role == Role::anchor && bar % 4 == 0;
            break;
        case JourneyPhase::emergence:
            decision.play = progress >= (layer == Layer::bass ? 0.18 : 0.22) && note.role <= Role::figure;
            if (!decision.play)
                decision.play = note.role == Role::anchor && bar % 2 == 0;
            break;
        case JourneyPhase::expansion:
            decision.play = true;
            if (layer == Layer::drums && !note.importedDrumHit)
                decision.pitchOverride = note.expansionPitch;
            break;
        case JourneyPhase::resolution:
            decision.play = note.role <= Role::figure || (progress < 0.74 && note.role == Role::colour);
            break;
        case JourneyPhase::dissolution:
            decision.play = note.role == Role::anchor && bar % 4 == 0
                && progress < (layer == Layer::bass ? 0.97 : 0.90);
            break;
    }
    return decision;
}
}
