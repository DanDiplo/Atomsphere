#include "core/Conductor.h"

#include <algorithm>
#include <cmath>

namespace atomsphere
{
namespace
{
constexpr double tolerance = 1.0e-8;
constexpr double holdTimeout = 30.0;
constexpr double rampStepsPerBeat = 24.0;

double nextMultiple(double beat, double interval) noexcept
{
    return (std::floor(beat / interval + tolerance) + 1.0) * interval;
}

int effectiveChannel(const ControlMapping& mapping, int inputChannel) noexcept
{
    return mapping.channel == 0 ? inputChannel : mapping.channel;
}

int scaled(const ControlMapping& mapping, int value) noexcept
{
    const int amount = mapping.invert ? 127 - value : value;
    return mapping.low + static_cast<int>(std::lround((mapping.high - mapping.low) * amount / 127.0));
}
}

bool validControlMapping(const ControlMapping& mapping) noexcept
{
    if (static_cast<std::size_t>(mapping.target.control) >= controlInfo.size()
        || static_cast<unsigned>(mapping.type) > static_cast<unsigned>(MidiControlType::cc)
        || static_cast<std::size_t>(mapping.behaviour) >= controlBehaviourNames.size()
        || static_cast<std::size_t>(mapping.timing) >= controlTimingNames.size())
        return false;
    const auto& info = mapping.target.info();
    return mapping.channel >= 0 && mapping.channel <= 16 && mapping.number >= 0 && mapping.number < 128
        && mapping.target.slot >= 0 && mapping.target.slot < (info.perSlot ? static_cast<int>(orbitalSlots) : 1)
        && mapping.low >= info.low && mapping.high <= info.high && mapping.low <= mapping.high
        && (!info.command || mapping.behaviour == ControlBehaviour::trigger)
        && (mapping.behaviour != ControlBehaviour::velocity || mapping.type == MidiControlType::note)
        && std::isfinite(mapping.beats) && mapping.beats >= 0.25 && mapping.beats <= 64.0
        && (!mapping.returnValue || (*mapping.returnValue >= info.low && *mapping.returnValue <= info.high));
}

bool conflictingControls(const ControlMapping& a, const ControlMapping& b, int inputChannel) noexcept
{
    const int first = effectiveChannel(a, inputChannel);
    const int second = effectiveChannel(b, inputChannel);
    return a.enabled && b.enabled && a.type == b.type && a.number == b.number && a.target == b.target
        && (first == 0 || second == 0 || first == second);
}

void Conductor::configure(std::span<const ControlMapping> profile, int channel) noexcept
{
    reset();
    inputChannel = channel;
    mappingCount = 0;
    for (const auto& mapping : profile)
    {
        if (mappingCount == mappings.size())
            break;
        if (validControlMapping(mapping) && !std::ranges::any_of(std::span(mappings).first(mappingCount), [&](const auto& previous) {
                return conflictingControls(previous, mapping, inputChannel);
            }))
            mappings[mappingCount++] = mapping;
    }
}

void Conductor::sync(ControlTarget target, int hostValue, bool echoed) noexcept
{
    const auto index = target.index();
    auto& value = values[index];
    if (!value.known || (value.host != hostValue && !echoed))
    {
        value.current = hostValue;
        ramps[index].active = false;
        for (std::size_t row = 0; row < mappingCount; ++row)
            if (mappings[row].target == target)
            {
                sources[row].acquired = false;
                sources[row].previous = -1;
            }
    }
    value.known = true;
    value.host = hostValue;
}

int Conductor::value(ControlTarget target) const noexcept
{
    const auto& state = values[target.index()];
    return state.held ? state.momentary : state.current;
}

void Conductor::set(ControlTarget target, int value) noexcept
{
    const auto index = target.index();
    auto& state = values[index];
    ramps[index].active = false;
    state.current = std::clamp(value, target.info().low, target.info().high);
    // Also publish a return to the host value, which can supersede an unflushed change.
    actions.valueChanged(target, state.current, state.host);
}

void Conductor::startRamp(ControlTarget target, int value, double beats, bool smooth, std::optional<int> returnValue,
                          const ControlClock& clock) noexcept
{
    if (!clock.playing)
        return;
    rampTo(target, this->value(target), std::clamp(value, target.info().low, target.info().high), beats, smooth,
           returnValue, clock.beat);
}

void Conductor::rampTo(ControlTarget target, int from, int to, double beats, bool smooth,
                       std::optional<int> returnValue, double beat) noexcept
{
    ramps[target.index()] = { target, beat, beat + beats, nextMultiple(beat, 1.0 / rampStepsPerBeat),
                             from, to, returnValue, smooth, true };
}

void Conductor::refreshHold(ControlTarget target) noexcept
{
    auto& state = values[target.index()];
    unsigned latest = 0;
    for (std::size_t row = 0; row < mappingCount; ++row)
        if (mappings[row].target == target && sources[row].order > latest)
        {
            state.momentary = sources[row].momentary;
            latest = sources[row].order;
        }
    state.held = latest != 0;
}

void Conductor::cancelRow(std::size_t row) noexcept
{
    const auto entries = std::span(queue).first(pendingCount);
    pendingCount = static_cast<std::size_t>(std::ranges::remove_if(entries, [row](const Pending& item) {
        return item.row == row;
    }).begin() - entries.begin());
}

void Conductor::invoke(std::size_t row, int intensity, const ControlClock& clock) noexcept
{
    const auto& mapping = mappings[row];
    auto& source = sources[row];
    const auto target = mapping.target;
    const int current = value(target);
    if (target.info().command)
    {
        if (target.control == Control::panic)
            reset();
        actions.execute(target, clock);
        return;
    }
    if ((target.control == Control::variation || target.control == Control::bassStyle || target.control == Control::beatBass
         || target.control == Control::answerBass || target.control == Control::percussion
         || target.control == Control::drumGroove || target.control == Control::drumStyle)
        && value({ Control::lock, target.slot }) != 0)
        return;
    const int on = mapping.invert ? mapping.low : mapping.high;
    const int off = mapping.invert ? mapping.high : mapping.low;
    switch (mapping.behaviour)
    {
        case ControlBehaviour::trigger: set(target, on); break;
        case ControlBehaviour::toggle: set(target, current == on ? off : on); break;
        case ControlBehaviour::momentary:
            if (source.pressed != 0)
            {
                source.momentary = on;
                source.order = ++holdOrder;
                refreshHold(target);
            }
            break;
        case ControlBehaviour::absolute:
        case ControlBehaviour::velocity: set(target, scaled(mapping, intensity)); break;
        case ControlBehaviour::increment: set(target, std::clamp(current + (mapping.invert ? -1 : 1), mapping.low, mapping.high)); break;
        case ControlBehaviour::decrement: set(target, std::clamp(current + (mapping.invert ? 1 : -1), mapping.low, mapping.high)); break;
        case ControlBehaviour::ramp:
            startRamp(target, mapping.type == MidiControlType::cc ? scaled(mapping, intensity) : on,
                      mapping.beats, mapping.smooth, mapping.returnValue, clock);
            break;
    }
}

void Conductor::schedule(std::size_t row, int intensity, const ControlClock& clock) noexcept
{
    const auto& mapping = mappings[row];
    if (mapping.timing == ControlTiming::immediate || mapping.target.control == Control::panic)
    {
        invoke(row, intensity, clock);
        return;
    }
    if (!clock.playing)
        return;

    std::optional<double> due;
    switch (mapping.timing)
    {
        case ControlTiming::beat: due = nextMultiple(clock.beat, 1.0); break;
        case ControlTiming::bar: due = nextMultiple(clock.beat, beatsPerBar); break;
        case ControlTiming::phrase: due = nextMultiple(clock.beat, 4.0 * beatsPerBar); break;
        case ControlTiming::chord: due = clock.nextChord; break;
        case ControlTiming::phase: due = clock.nextPhase; break;
        case ControlTiming::immediate: break;
    }
    if (!due)
        return;
    // A newer fader value replaces its earlier value at the same grid line.
    if (mapping.behaviour == ControlBehaviour::absolute || mapping.behaviour == ControlBehaviour::ramp)
        for (auto& item : std::span(queue).first(pendingCount))
            if (item.row == row && item.due == *due)
            {
                item.value = intensity;
                return;
            }
    if (pendingCount == queue.size())
    {
        overflow = true;
        return;
    }
    queue[pendingCount++] = { row, intensity, *due, mapping.timing == ControlTiming::phase };
}

void Conductor::receive(ControlInput input, const ControlClock& clock) noexcept
{
    if (input.channel < 1 || input.channel > 16 || input.number < 0 || input.number >= 128
        || input.value < 0 || input.value >= 128 || (inputChannel != 0 && input.channel != inputChannel))
        return;
    for (std::size_t row = 0; row < mappingCount; ++row)
    {
        const auto& mapping = mappings[row];
        const int channel = effectiveChannel(mapping, inputChannel);
        if (!mapping.enabled || mapping.type != input.type || mapping.number != input.number
            || (channel != 0 && channel != input.channel))
            continue;

        auto& source = sources[row];
        const bool continues = input.type == MidiControlType::cc
            && (mapping.behaviour == ControlBehaviour::absolute || mapping.behaviour == ControlBehaviour::ramp);
        if (continues)
        {
            if (mapping.pickup && !source.acquired)
            {
                const int current = std::clamp(value(mapping.target), mapping.low, mapping.high);
                const int mapped = scaled(mapping, input.value);
                const bool crossed = source.previous != -1
                    && std::min(scaled(mapping, source.previous), mapped) <= current
                    && std::max(scaled(mapping, source.previous), mapped) >= current;
                source.previous = input.value;
                if (!crossed && mapped != current)
                    continue;
                source.acquired = true;
            }
            schedule(row, input.value, clock);
            continue;
        }
        const unsigned bit = 1u << (input.channel - 1);
        const bool release = input.type == MidiControlType::note ? input.release || input.value == 0 : input.value < 64;
        if (release)
        {
            source.pressed &= ~bit;
            if (mapping.behaviour == ControlBehaviour::momentary && source.pressed == 0)
            {
                cancelRow(row);
                source.order = 0;
                refreshHold(mapping.target);
            }
            continue;
        }
        if ((source.pressed & bit) != 0)
            continue;
        const bool first = source.pressed == 0;
        source.pressed |= bit;
        source.expires = clock.elapsed + holdTimeout;
        if (first || mapping.behaviour != ControlBehaviour::momentary)
            schedule(row, mapping.behaviour == ControlBehaviour::absolute ? 127 : input.value, clock);
        if (mapping.target.control == Control::panic)
            return;
    }
}

void Conductor::advance(const ControlClock& clock) noexcept
{
    for (std::size_t row = 0; row < mappingCount; ++row)
    {
        auto& source = sources[row];
        if (source.pressed != 0 && source.expires <= clock.elapsed + tolerance)
        {
            source.pressed = 0;
            if (mappings[row].behaviour == ControlBehaviour::momentary)
            {
                cancelRow(row);
                source.order = 0;
                refreshHold(mappings[row].target);
            }
        }
    }
    if (!clock.playing)
        return;

    for (auto& ramp : ramps)
        if (ramp.active && std::min(ramp.end, ramp.next) <= clock.beat + tolerance)
        {
            if (ramp.end <= clock.beat + tolerance)
            {
                if (const auto returnValue = ramp.returnValue)
                {
                    values[ramp.target.index()].current = ramp.to;
                    rampTo(ramp.target, ramp.to, *returnValue, ramp.end - ramp.start, ramp.smooth, {}, ramp.end);
                }
                else
                    set(ramp.target, ramp.to);
            }
            else
            {
                const double fraction = std::clamp((ramp.next - ramp.start) / (ramp.end - ramp.start), 0.0, 1.0);
                const double position = ramp.smooth ? fraction * fraction * (3.0 - 2.0 * fraction) : fraction;
                values[ramp.target.index()].current = static_cast<int>(std::lround(ramp.from + (ramp.to - ramp.from) * position));
                ramp.next = nextMultiple(clock.beat, 1.0 / rampStepsPerBeat);
            }
        }
    for (std::size_t index = 0; index < pendingCount;)
    {
        const auto item = queue[index];
        if (item.due > (item.seconds ? clock.seconds : clock.beat) + tolerance)
        {
            ++index;
            continue;
        }
        std::move(queue.begin() + index + 1, queue.begin() + pendingCount, queue.begin() + index);
        --pendingCount;
        invoke(item.row, item.value, clock);
    }
}

void Conductor::reset() noexcept
{
    pendingCount = 0;
    overflow = false;
    sources = {};
    holdOrder = 0;
    for (std::size_t index = 0; index < values.size(); ++index)
    {
        values[index].held = false;
        if (ramps[index].active)
            values[index].current = values[index].host;
        ramps[index].active = false;
    }
}

void Conductor::rebase() noexcept
{
    reset();
    for (auto& value : values)
        value.known = false;
}

std::optional<ControlTarget> Conductor::nextPending() const noexcept
{
    if (pendingCount > 0)
        return mappings[queue.front().row].target;
    return std::nullopt;
}

std::size_t Conductor::rampCount() const noexcept
{
    return static_cast<std::size_t>(std::ranges::count(ramps, true, &Ramp::active));
}

int Conductor::nextSample(const ControlClock& origin, double beatStep, double secondStep, int limit) const noexcept
{
    double sample = limit;
    for (const auto& source : std::span(sources).first(mappingCount))
        if (source.pressed != 0)
            sample = std::min(sample, (source.expires - origin.elapsed) / secondStep);
    if (origin.playing && beatStep > 0.0)
    {
        for (const auto& item : std::span(queue).first(pendingCount))
            sample = std::min(sample, item.seconds ? (item.due - origin.seconds) / secondStep
                                                   : (item.due - origin.beat) / beatStep);
        for (const auto& ramp : ramps)
            if (ramp.active)
                sample = std::min(sample, (std::min(ramp.end, ramp.next) - origin.beat) / beatStep);
    }
    return std::clamp(static_cast<int>(std::ceil(std::max(0.0, sample - tolerance))), 0, limit);
}
}
