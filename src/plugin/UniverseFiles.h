#pragma once

#include "plugin/OrbitalParameters.h"
#include "plugin/DrumTemplateStore.h"
#include "plugin/ConductorState.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace atomsphere::plugin
{
inline juce::String encodeUniverse(const juce::AudioProcessorValueTreeState& state, const DrumTemplateStore& drums)
{
    juce::XmlElement root("AtomsphereUniverse");
    const auto templates = drums.snapshot();
    const bool hasTemplates = std::ranges::any_of(templates, [](const auto& item) { return item != nullptr; });
    root.setAttribute("version", hasTemplates ? 2 : 1);
    for (auto* candidate : state.processor.getParameters())
    {
        if (const auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(candidate))
        {
            if (parameter->getParameterID() == conductorEnabledId || parameter->getParameterID() == conductorChannelId)
                continue;
            auto* entry = root.createNewChildElement("Parameter");
            entry->setAttribute("id", parameter->getParameterID());
            // Store the raw value so later builds can add choices without rescaling old presets.
            entry->setAttribute("value", parameter->convertFrom0to1(parameter->getValue()));
        }
    }
    appendDrumTemplates(root, templates);
    return root.toString();
}

inline bool decodeUniverse(juce::AudioProcessorValueTreeState& state, DrumTemplateStore& drums, const juce::String& text,
                           bool comparison = false)
{
    const auto root = juce::XmlDocument::parse(text);
    if (root == nullptr || !root->hasTagName("AtomsphereUniverse"))
        return false;
    const auto version = root->getStringAttribute("version");
    if (version != "1" && version != "2")
        return false;

    std::vector<std::pair<juce::RangedAudioParameter*, float>> changes;
    for (const auto* entry : root->getChildIterator())
    {
        if (version == "2" && entry->hasTagName(drumTemplateTag))
            continue;
        if (!entry->hasTagName("Parameter"))
            return false;
        const auto id = entry->getStringAttribute("id");
        if (id == conductorEnabledId || id == conductorChannelId)
            continue;
        if (comparison && (id == "generateNotes" || id == "sendTestCc" || id == "reducedMotion" || id == "captureLength"))
            continue;
        auto* parameter = state.getParameter(id);
        if (parameter == nullptr)
            continue;
        const auto value = entry->getStringAttribute("value").toStdString();
        float parsed = 0;
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, parsed);
        const auto range = parameter->getNormalisableRange();
        if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed)
            || parsed < range.start || parsed > range.end
            || std::ranges::any_of(changes, [parameter](const auto& change) { return change.first == parameter; }))
            return false;
        changes.emplace_back(parameter, parameter->convertTo0to1(parsed));
    }

    if (changes.empty())
        return false;

    DrumTemplates templates;
    try
    {
        templates = decodeDrumTemplates(*root);
    }
    catch (const std::exception&)
    {
        return false;
    }

    const auto restoreDefaultIfMissing = [&](juce::RangedAudioParameter* parameter) {
        if (std::ranges::none_of(changes, [parameter](const auto& change) { return change.first == parameter; }))
            changes.emplace_back(parameter, parameter->getDefaultValue());
    };
    for (const auto* id : { tensionId, gravityId, directorId, steadyGrooveId, arcId, cycleId, journeyShapeId })
        restoreDefaultIfMissing(state.getParameter(id));
    // Older Universe files omit newer styles and kit settings, and the whole of slot 9.
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        for (std::size_t setting = slot < originalSlots ? static_cast<std::size_t>(Setting::drumRhythm) : 0; setting < slotSettings; ++setting)
            restoreDefaultIfMissing(state.getParameter(parameterId(slot, static_cast<Setting>(setting))));

    for (const auto& [parameter, value] : changes)
    {
        if (parameter->getValue() == value)
            continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
    drums.replace(std::move(templates));
    return true;
}

// The active side is always the live parameter state. Only its counterpart
// needs storage. No snapshot serialisation or locking runs in processBlock.
class UniverseComparison
{
public:
    static constexpr auto tag = "UniverseComparison";

    bool isB() const noexcept { return activeB.load(std::memory_order_relaxed); }

    bool select(bool b, juce::AudioProcessorValueTreeState& state, DrumTemplateStore& drums)
    {
        const juce::ScopedLock guard(lock);
        if (b == isB())
            return true;
        auto current = encodeUniverse(state, drums);
        if (other.isNotEmpty() && !decodeUniverse(state, drums, other, true))
            return false;
        other = std::move(current);
        activeB.store(b, std::memory_order_relaxed);
        return true;
    }

    void copyToOther(const juce::AudioProcessorValueTreeState& state, const DrumTemplateStore& drums)
    {
        const juce::ScopedLock guard(lock);
        other = encodeUniverse(state, drums);
    }

    void save(juce::XmlElement& project) const
    {
        const juce::ScopedLock guard(lock);
        if (other.isEmpty())
            return;
        auto* saved = project.createNewChildElement(tag);
        saved->setAttribute("activeB", isB());
        saved->addTextElement(other);
    }

    void restore(const juce::XmlElement* saved)
    {
        const juce::ScopedLock guard(lock);
        other = saved ? saved->getAllSubText() : juce::String{};
        activeB.store(saved && saved->getBoolAttribute("activeB"), std::memory_order_relaxed);
    }

private:
    mutable juce::CriticalSection lock;
    std::atomic<bool> activeB { false };
    juce::String other;
};
}
