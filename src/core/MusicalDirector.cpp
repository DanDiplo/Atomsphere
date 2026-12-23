#include "core/MusicalDirector.h"

namespace atomsphere
{
namespace
{
bool accompaniment(MotionStyle style) noexcept
{
    return style == MotionStyle::rhapsody || style == MotionStyle::fragments || style == MotionStyle::afterimage
        || style == MotionStyle::constellation;
}

struct Activity
{
    int motif = 0, particles = 0, pulse = 0;
    bool ethereal = false;
    int motion = 0, replies = 0;
    std::array<int, layerRoutes.size()> motionAttacks{};
    bool foundation = false, bass = false;
};

}

Direction MusicalDirector::at(int tick, const PerformanceControls& controls, JourneyBlock clock) noexcept
{
    const int bar = tick / ticksPerBar;
    const int start = bar - bar % sectionBars;
    if (start != section)
    {
        section = start;
        clock.seconds -= (tick - start * ticksPerBar) * clock.secondsPerTick;
        arrange(controls, clock);
    }
    return plan[bar - section];
}

void MusicalDirector::arrange(const PerformanceControls& controls, const JourneyBlock& clock) noexcept
{
    // Read eight bars of context and one bar ahead across section boundaries. Only
    // sparse pitched scores are inspected, never arbitrary imported MIDI or drum rolls.
    constexpr int history = sectionBars;
    std::array<Activity, history + sectionBars + 1> activity{};
    const int start = (section - history) * ticksPerBar;
    const int end = (section + sectionBars + 1) * ticksPerBar;
    int active = 0;
    plan.fill({});
    const bool hasAccompaniment = std::ranges::any_of(parts, [](const PartView& part) {
        return part.layer == Layer::motion && part.score && part.density && !part.locked
            && accompaniment(part.score->motionStyle);
    });
    const bool hasMotion = std::ranges::any_of(parts, [](const PartView& part) {
        return part.layer == Layer::motion && part.score && part.density && !part.locked;
    });
    for (std::size_t slot = 0; slot < parts.size(); ++slot)
    {
        const auto& part = parts[slot];
        if (!part.score || !part.density)
            continue;
        ++active;
        const bool supporting = hasMotion && (part.layer == Layer::foundation || part.layer == Layer::bass);
        const bool motion = part.layer == Layer::motion && (hasAccompaniment || !part.locked);
        if (!supporting && !motion && part.layer != Layer::motif && part.layer != Layer::particles
            && part.layer != Layer::ethereal && part.layer != Layer::pulse)
            continue;
        const auto& notes = part.score->notes;
        const int from = supporting ? section * ticksPerBar - part.score->longestNote : start;
        auto note = std::ranges::lower_bound(notes, from, {}, &PerformanceNote::start);
        for (; note != notes.end() && note->start < end; ++note)
        {
            if (projectedPitch(part, slot, static_cast<std::size_t>(note - notes.begin()), controls, clock, section * ticksPerBar) < 0)
                continue;
            if (supporting)
            {
                // A pad can still be sounding several bars after its attack.
                const int first = std::max(section, note->start / ticksPerBar);
                const int last = std::min(section + sectionBars - 1, (note->end - 1) / ticksPerBar);
                for (int b = first; b <= last; ++b)
                {
                    auto& sounding = activity[history + b - section];
                    sounding.foundation |= part.layer == Layer::foundation;
                    sounding.bass |= part.layer == Layer::bass;
                }
                continue;
            }
            auto& bar = activity[(note->start - start) / ticksPerBar];
            if (motion)
            {
                // Locked neighbours still sound. Neither they nor accompaniment styles
                // can earn the foreground for another Motion part.
                if (hasAccompaniment)
                    ++bar.motionAttacks[slot];
                if (part.locked || accompaniment(part.score->motionStyle))
                    continue;
                ++bar.motion;
                if (note->role == PerformanceNote::Role::motionReply)
                    ++bar.replies;
            }
            if (part.layer == Layer::motif) ++bar.motif;
            if (part.layer == Layer::particles) ++bar.particles;
            if (part.layer == Layer::pulse) ++bar.pulse;
            if (part.layer == Layer::ethereal) bar.ethereal = true;
        }
    }
    if (active < 2)
        return;

    const auto phaseAt = [&](int offset) {
        const double time = clock.seconds + offset * ticksPerBar * clock.secondsPerTick;
        return clock.duration > 0 ? journeyPhase(time / clock.duration) : JourneyPhase::expansion;
    };
    // The decision belongs to the arrival bar, even when its preparation is
    // in the preceding section. Empty history before the start isn't a rest.
    const auto substantialReturn = [&](int offset) {
        const int bar = section + offset;
        if (activity[history + offset].motif < 3 || bar < 4)
            return false;
        int gap = 0;
        while (gap < std::min(history, bar) && !activity[history + offset - gap - 1].motif)
            ++gap;
        if (gap < 4)
            return false;
        const auto change = std::ranges::lower_bound(chords, bar, {}, &ChordSpan::startBar);
        const bool arrival = change != chords.end() && change->startBar == bar;
        return gap == history || arrival || bar % sectionBars == 0 || controls.space >= 60
            || phaseAt(offset) == JourneyPhase::resolution;
    };
    const int arc = section / sectionBars % 4;
    // Reserve one open bar for a recurring ending or a handoff from Motif.
    // An ordinary figure can also lead midway through a quiet section.
    int motionTurn = -1, priority = 0;
    for (int i = 0; hasMotion && i < sectionBars - 1; ++i)
    {
        const auto& now = activity[history + i];
        if (now.motion < 3 || now.motif || substantialReturn(i + 1)
            || phaseAt(i) == JourneyPhase::opening || phaseAt(i) == JourneyPhase::dissolution)
            continue;
        const bool handoff = activity[history + i - 1].motif > 0;
        const int rank = now.replies >= 2 ? 4 + static_cast<int>(handoff)
                       : handoff ? 3 : now.replies ? 2
                       : i == 4 && !now.ethereal && !now.particles && now.pulse < 4 ? 1 : 0;
        if (rank > priority)
        {
            priority = rank;
            motionTurn = i;
        }
    }
    int pulseRun = 0;
    for (int i = 0; i < sectionBars; ++i)
    {
        const int bar = section + i;
        const auto& now = activity[history + i];
        const auto& previous = activity[history + i - 1];
        const auto change = std::ranges::lower_bound(chords, bar, {}, &ChordSpan::startBar);
        const bool arrival = change != chords.end() && change->startBar == bar;
        const auto phase = phaseAt(i);
        const bool relaxed = phase == JourneyPhase::resolution || phase == JourneyPhase::dissolution;
        auto& direction = plan[i];
        direction.foundation = now.foundation;
        direction.bass = now.bass;
        direction.busyPulse = hasMotion && now.pulse >= 4;
        if (hasAccompaniment)
            for (std::size_t slot = 0; slot < parts.size(); ++slot)
                if (now.motionAttacks[slot] >= 5)
                    direction.busyMotionSlots |= 1u << slot;
        direction.contrast = 5 + controls.space / 25 + controls.evolution / 30;

        // Leave room for a substantial return. A two-note echo doesn't warrant
        // stopping the ensemble, and adjacent statements form one conversation.
        if (now.motif)
        {
            direction.focus = Focus::motif;
            direction.returning = substantialReturn(i);
        }
        else if (substantialReturn(i + 1))
            direction.focus = Focus::breath;
        else if (i == motionTurn)
            direction.focus = Focus::motion;
        else if (now.ethereal && (arrival || previous.motif || relaxed || !now.particles))
            direction.focus = Focus::ethereal;
        else if (previous.motif && now.particles)
            direction.focus = Focus::particles;
        else
        {
            // In the open bars, favour a two-bar pulse passage when the part can
            // carry it. Trade the foreground with Particles over the longer arc.
            const auto& partner = activity[history + (i ^ 1)];
            const bool rhythmic = now.pulse && partner.pulse && !partner.motif;
            const bool build = arc == 2 || (clock.duration > 0 && phase == JourneyPhase::expansion && arc != 3);
            const bool pulseTurn = rhythmic && !relaxed && (build || (arc != 3 && (controls.energy >= 60 || i >= 4)));
            if (now.particles && (!pulseTurn || (now.particles > 1 && !build)))
                direction.focus = Focus::particles;
            else if (now.pulse)
                direction.focus = Focus::pulse;
            else if (now.ethereal)
                direction.focus = Focus::ethereal;
        }
        pulseRun = direction.focus == Focus::pulse ? pulseRun + 1 : 0;
        if (phase == JourneyPhase::opening || phase == JourneyPhase::dissolution)
            continue;
        if (direction.focus == Focus::motion)
            direction.lift = now.replies ? 6 : 4;
        else if (direction.returning)
            direction.lift = 6;
        else if (pulseRun)
            direction.lift = std::min(5, pulseRun);
        else if (previous.motif || arrival)
            direction.lift = 3;
        else if (arc == 2 && !relaxed)
            direction.lift = 2;
    }
}

bool MusicalDirector::motifEnters(int tick, const PerformanceControls& controls, const JourneyBlock& clock) const noexcept
{
    const int barStart = tick - tick % ticksPerBar;
    for (std::size_t slot = 0; slot < parts.size(); ++slot)
    {
        const auto& part = parts[slot];
        if (!part.score || part.layer != Layer::motif || !part.density)
            continue;
        const auto& notes = part.score->notes;
        const auto first = std::ranges::lower_bound(notes, barStart, {}, &PerformanceNote::start);
        if (first != notes.end() && first->start < barStart + ticksPerBeat && motifPhraseStart(*first) == barStart
            && projectedPitch(part, slot, static_cast<std::size_t>(first - notes.begin()), controls, clock, tick) >= 0)
            return true;
    }
    return false;
}

int MusicalDirector::drumAccent(int tick, const PerformanceNote& note, const PerformanceControls& controls,
                                const JourneyBlock& clock) const noexcept
{
    const int bar = tick / ticksPerBar;
    const int position = tick % ticksPerBar;
    if (note.role == PerformanceNote::Role::leadIn || note.role == PerformanceNote::Role::fill)
        return 5;
    if (position >= (note.timekeeper ? ticksPerBeat : ticksPerBeat / 8))
        return 0;
    // Use the strongest cue once, even when a new chord and a Motif arrive together.
    if (bar % sectionBars == 0)
        return 12;
    const auto chord = std::ranges::lower_bound(chords, bar, {}, &ChordSpan::startBar);
    if (chord != chords.begin() && chord != chords.end() && chord->startBar == bar
        && chord->chord.pitchClasses != std::prev(chord)->chord.pitchClasses)
        return 10;
    return motifEnters(tick, controls, clock) ? 8 : 0;
}

int MusicalDirector::performanceAttack(const Direction& direction, Layer layer, const PerformanceNote& note,
                                       int pitch, int velocity, bool replying, const PerformanceControls& controls,
                                       const JourneyBlock& clock, MotionStyle style, std::size_t slot) const noexcept
{
    // Lift just the first timekeeping stroke alongside an audible phrase head.
    if (layer == Layer::drums && note.timekeeper && !note.importedDrumHit
        && note.start % ticksPerBar < ticksPerBeat && controls.energy >= 40 && controls.space <= 65
        && (clock.duration <= 0 || (clock.seconds >= 0.22 * clock.duration && clock.seconds < 0.84 * clock.duration))
        && motifEnters(note.start, controls, clock))
        return std::min(127, velocity + 4);
    if (layer == Layer::motion && direction.contrast)
    {
        if (style == MotionStyle::constellation)
        {
            const bool busy = (direction.busyMotionSlots & ~(1u << slot)) != 0;
            if (direction.focus == Focus::breath)
                return 0;
            if (busy || direction.busyPulse || direction.focus == Focus::motif || direction.focus == Focus::motion)
                return note.role == PerformanceNote::Role::anchor ? std::max(1, velocity - direction.contrast) : 0;
            if (direction.focus == Focus::ethereal || direction.focus == Focus::particles)
                return pitch >= 72 || note.role == PerformanceNote::Role::colour ? 0 : velocity;
            return velocity;
        }
        if (style == MotionStyle::afterimage)
        {
            const bool busy = (direction.busyMotionSlots & ~(1u << slot)) != 0;
            if (direction.focus == Focus::breath)
                return 0;
            if (busy || direction.busyPulse || direction.focus == Focus::motif || direction.focus == Focus::motion)
                return note.role == PerformanceNote::Role::colour ? 0 : std::max(1, velocity - direction.contrast);
            return velocity;
        }
        if (style == MotionStyle::fragments)
        {
            const bool busy = (direction.busyMotionSlots & ~(1u << slot)) != 0;
            if (direction.focus == Focus::breath)
                return 0;
            if (busy || direction.busyPulse || direction.focus == Focus::motif || direction.focus == Focus::motion)
                return note.role == PerformanceNote::Role::anchor ? std::max(1, velocity - direction.contrast) : 0;
            return velocity;
        }
        if (style == MotionStyle::rhapsody)
        {
            const bool anchor = note.role == PerformanceNote::Role::anchor;
            const bool detail = note.role != PerformanceNote::Role::figure && !anchor;
            const bool busy = (direction.busyMotionSlots & ~(1u << slot)) != 0;
            const bool yield = direction.focus == Focus::motif || direction.focus == Focus::motion;
            if (direction.focus == Focus::breath && (!anchor || note.start % ticksPerBar != 0))
                return 0;
            if ((busy || yield || direction.busyPulse) && detail)
                return 0;
            if ((busy || yield) && (note.minimumDensity >= 42 || (!anchor && pitch > 67)))
                return 0;
            const int trim = (busy || yield ? direction.contrast : 0) + (direction.bass && pitch < 55 ? 6 : 0);
            return std::max(1, velocity - trim);
        }
        const bool lead = direction.focus == Focus::motion;
        const bool theme = direction.focus == Focus::motif;
        // Held alternatives share the anchor's attack. Only the quiet
        // lead-ins are ornaments, so a hold never loses its downbeat.
        const bool ornament = note.role == PerformanceNote::Role::leadIn && note.velocity < 50;
        const bool answer = note.role == PerformanceNote::Role::motionReply;
        const bool detail = ornament || answer || note.role == PerformanceNote::Role::colour;
        if (direction.focus == Focus::breath && (detail || note.start % ticksPerBar >= 2 * ticksPerBeat))
            return 0;
        if (theme && (ornament || (detail && direction.foundation)))
            return 0;
        if (!lead && direction.busyPulse && (ornament || note.role == PerformanceNote::Role::colour))
            return 0;
        int change = lead ? direction.lift + (answer ? 3 : 0)
                   : theme ? -direction.contrast : direction.focus == Focus::ensemble ? 0 : -direction.contrast / 2;
        if (style == MotionStyle::pendulum)
        {
            const bool pedal = note.start % ticksPerBeat == 0 && !answer;
            if (!lead && direction.busyPulse && pedal && note.minimumDensity > 1)
                return 0;
            change += pedal ? -3 : lead ? 5 : 0;
        }
        else if (style == MotionStyle::nocturne)
        {
            // Keep the left hand behind the right-hand melody.
            if (lead)
                change += note.minimumDensity == 16 ? 7 : answer ? 3 : -4;
            else if (theme && note.minimumDensity == 16)
                change -= 5;
        }
        else if (style == MotionStyle::shimmer)
        {
            if (!lead && (theme || direction.focus == Focus::ethereal) && note.minimumDensity >= 46)
                return 0;
            change += lead ? (answer ? 2 : -2) : -4;
        }
        if (theme && pitch >= 60)
            change -= 4;
        if (direction.bass && pitch < 55)
            change -= 6;
        if (!lead && direction.foundation && note.minimumDensity == 1)
            change -= 4;
        if (!direction.foundation && !detail)
            change += 3;
        return std::clamp(velocity + change, 1, 127);
    }
    const int trim = foregroundTrim(parts, layer, note.start, pitch, velocity, controls, clock);
    return direction.velocity(layer, note, velocity, replying, trim);
}

int Direction::velocity(Layer layer, const PerformanceNote& note, int original, bool replying, int foregroundTrim) const noexcept
{
    if (focus == Focus::ensemble || layer == Layer::foundation || layer == Layer::drone
        || note.importedDrumHit || replying)
        return original - foregroundTrim;
    const bool rhythm = layer == Layer::bass || layer == Layer::drums;
    if (rhythm && note.role == PerformanceNote::Role::anchor)
        return original;
    const bool late = note.start % ticksPerBar >= 2 * ticksPerBeat;
    const bool detail = rhythm && note.role >= PerformanceNote::Role::colour;
    // The local overlap rule and the longer gesture share one velocity budget.
    const auto soften = [original, foregroundTrim](int amount) {
        return original - std::min(std::max(amount, foregroundTrim), original / 3);
    };
    if (focus == Focus::breath)
    {
        if (late && (detail || layer == Layer::pulse || layer == Layer::particles))
            return 0;
        return soften(late ? contrast + 4 : contrast / 2);
    }
    if (rhythm)
        return focus == Focus::motif ? soften(detail ? contrast : contrast / 2) : original;
    const bool leading = (layer == Layer::motif && focus == Focus::motif)
                      || (layer == Layer::ethereal && focus == Focus::ethereal)
                      || (layer == Layer::particles && focus == Focus::particles)
                      || (layer == Layer::pulse && focus == Focus::pulse);
    if (leading && !foregroundTrim)
        return std::min(127, original + (late && returning ? lift / 2 : lift));
    return soften(focus == Focus::motif ? contrast : contrast / 2);
}
}
