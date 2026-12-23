#include "plugin/ConductorState.h"
#include <limits>

namespace atomsphere::plugin
{
namespace
{
constexpr std::array behaviours { "trigger", "toggle", "momentary", "absolute", "velocity", "increment", "decrement", "ramp" };
constexpr std::array timings { "immediate", "beat", "bar", "phrase", "chord", "phase" };

std::optional<int> integer(const juce::var& value)
{
    if (!value.isInt() && !value.isInt64())
        return {};
    const auto number = static_cast<juce::int64>(value);
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
        return {};
    return static_cast<int>(number);
}
}

juce::String targetName(ControlTarget target)
{
    const juce::String name(target.info().name);
    return target.info().perSlot ? "Orbital " + juce::String(target.slot + 1) + " " + name : name;
}

ConductorProfile factoryControls(bool pads)
{
    ConductorProfile result;
    result.name = pads ? "Pads" : "Keyboard";
    int note = pads ? 36 : 60;
    const auto toggleSlots = [&](std::size_t first, std::size_t last) {
        for (; first < last; ++first)
            result.mappings[result.size++] = { MidiControlType::note, 0, note++, { Control::enabled, static_cast<int>(first) },
                                               ControlBehaviour::toggle, 0, 1 };
    };
    toggleSlots(0, originalSlots);
    constexpr std::array commands { Control::build, Control::breakdown, Control::bloom, Control::dissolve,
                                    Control::panic, Control::genesis, Control::regenerateAll, Control::restartJourney,
                                    Control::markCapture };
    for (const auto command : commands)
    {
        const auto timing = command == Control::panic || command == Control::restartJourney || command == Control::markCapture
            ? ControlTiming::immediate : ControlTiming::bar;
        result.mappings[result.size++] = { MidiControlType::note, 0, note++, { command }, ControlBehaviour::trigger, 0, 1, timing };
    }
    toggleSlots(originalSlots, orbitalSlots); // After the commands, so their notes don't move.
    constexpr std::array faders { std::pair { 1, Control::energy }, std::pair { 11, Control::space }, std::pair { 74, Control::evolution } };
    for (const auto [number, target] : faders)
    {
        ControlMapping mapping { MidiControlType::cc, 0, number, { target } };
        mapping.pickup = true;
        result.mappings[result.size++] = mapping;
    }
    return result;
}

juce::String encodeConductorProfile(const ConductorProfile& profile)
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("version", 1);
    root->setProperty("name", profile.name);
    juce::Array<juce::var> entries;
    for (const auto& mapping : profile.entries())
    {
        auto item = std::make_unique<juce::DynamicObject>();
        item->setProperty("message", mapping.type == MidiControlType::note ? "note" : "cc");
        item->setProperty("channel", mapping.channel);
        item->setProperty("number", mapping.number);
        item->setProperty("target", mapping.target.info().id);
        item->setProperty("orbital", mapping.target.info().perSlot ? mapping.target.slot + 1 : 0);
        item->setProperty("behaviour", behaviours[static_cast<std::size_t>(mapping.behaviour)]);
        item->setProperty("minimum", mapping.low);
        item->setProperty("maximum", mapping.high);
        item->setProperty("timing", timings[static_cast<std::size_t>(mapping.timing)]);
        item->setProperty("beats", mapping.beats);
        if (mapping.returnValue)
            item->setProperty("return", *mapping.returnValue);
        item->setProperty("enabled", mapping.enabled);
        item->setProperty("invert", mapping.invert);
        item->setProperty("pickup", mapping.pickup);
        item->setProperty("smooth", mapping.smooth);
        entries.add(juce::var(item.release()));
    }
    root->setProperty("mappings", entries);
    return juce::JSON::toString(juce::var(root.release()));
}

std::optional<ConductorProfile> decodeConductorProfile(const juce::String& text)
{
    if (text.length() > 128 * 1024)
        return {};
    const auto data = juce::JSON::parse(text);
    const auto* root = data.getDynamicObject();
    if (root == nullptr || integer(root->getProperty("version")) != 1)
        return {};
    const auto* entries = root->getProperty("mappings").getArray();
    if (entries == nullptr || entries->size() > static_cast<int>(maximumControlMappings))
        return {};
    ConductorProfile result;
    result.name = root->getProperty("name").toString().trim().substring(0, 72);
    if (result.name.isEmpty())
        return {};
    for (const auto& entry : *entries)
    {
        const auto* item = entry.getDynamicObject();
        if (item == nullptr)
            return {};
        const auto id = item->getProperty("target").toString().toStdString();
        const auto control = std::ranges::find(controlInfo, std::string_view(id), [](const auto& info) { return std::string_view(info.id); });
        const auto behaviour = item->getProperty("behaviour").toString().toStdString();
        const auto timing = item->getProperty("timing").toString().toStdString();
        const auto action = std::ranges::find(behaviours, std::string_view(behaviour), [](const char* key) { return std::string_view(key); });
        const auto boundary = std::ranges::find(timings, std::string_view(timing), [](const char* key) { return std::string_view(key); });
        const auto type = item->getProperty("message").toString();
        const auto orbital = integer(item->getProperty("orbital"));
        const auto channel = integer(item->getProperty("channel"));
        const auto number = integer(item->getProperty("number"));
        const auto low = integer(item->getProperty("minimum"));
        const auto high = integer(item->getProperty("maximum"));
        const auto beats = item->getProperty("beats");
        const auto returnValue = integer(item->getProperty("return"));
        if (control == controlInfo.end() || action == behaviours.end() || boundary == timings.end()
            || (type != "note" && type != "cc") || !orbital || !channel || !number || !low || !high
            || (control->perSlot ? (*orbital < 1 || *orbital > static_cast<int>(orbitalSlots)) : *orbital != 0)
            || (!beats.isDouble() && !integer(beats)) || (item->hasProperty("return") && !returnValue))
            return {};
        for (const auto* key : { "enabled", "invert", "pickup", "smooth" })
            if (!item->getProperty(key).isBool())
                return {};
        const ControlMapping mapping {
            type == "note" ? MidiControlType::note : MidiControlType::cc, *channel, *number,
            { static_cast<Control>(control - controlInfo.begin()), control->perSlot ? *orbital - 1 : 0 },
            static_cast<ControlBehaviour>(action - behaviours.begin()), *low, *high,
            static_cast<ControlTiming>(boundary - timings.begin()), static_cast<double>(beats), returnValue,
            static_cast<bool>(item->getProperty("enabled")), static_cast<bool>(item->getProperty("invert")),
            static_cast<bool>(item->getProperty("pickup")), static_cast<bool>(item->getProperty("smooth"))
        };
        if (!validControlMapping(mapping))
            return {};
        result.mappings[result.size++] = mapping;
    }
    return result;
}

ConductorProfile ConductorState::snapshot() const
{
    const juce::SpinLock::ScopedLockType guard(lock);
    return profile;
}

void ConductorState::replace(const ConductorProfile& replacement)
{
    const juce::SpinLock::ScopedLockType guard(lock);
    profile = replacement;
    revision.fetch_add(1, std::memory_order_release);
}

bool ConductorState::copyMappings(unsigned& version, std::array<ControlMapping, maximumControlMappings>& destination,
                                  std::size_t& count) noexcept
{
    if (version == revision.load(std::memory_order_acquire))
        return false;
    const juce::SpinLock::ScopedTryLockType guard(lock);
    if (!guard.isLocked())
        return false;
    version = revision.load(std::memory_order_relaxed);
    count = profile.size;
    std::ranges::copy(profile.entries(), destination.begin());
    return true;
}

int ConductorState::pack(ControlInput input) noexcept
{
    return input.channel | (input.number << 5) | (input.value << 12)
        | (static_cast<int>(input.type) << 19) | (static_cast<int>(input.release) << 20);
}

ControlInput ConductorState::unpack(int value) noexcept
{
    return { static_cast<MidiControlType>((value >> 19) & 1), value & 31, (value >> 5) & 127,
             (value >> 12) & 127, ((value >> 20) & 1) != 0 };
}

bool ConductorState::observe(ControlInput input, bool canLearn) noexcept
{
    const int message = pack(input);
    latestMidi.store(message, std::memory_order_relaxed);
    midiActivity.fetch_add(1, std::memory_order_relaxed);
    int expected = 0;
    if (canLearn && !input.release)
        learning.compare_exchange_strong(expected, message, std::memory_order_relaxed);
    return learning.load(std::memory_order_relaxed) >= 0;
}
}
