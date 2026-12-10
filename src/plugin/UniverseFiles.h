#pragma once

#include "plugin/OrbitalParameters.h"
#include "plugin/DrumTemplateStore.h"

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
            auto* entry = root.createNewChildElement("Parameter");
            entry->setAttribute("id", parameter->getParameterID());
            // Store the raw value so later builds can add choices without rescaling old presets.
            entry->setAttribute("value", parameter->convertFrom0to1(parameter->getValue()));
        }
    }
    appendDrumTemplates(root, templates);
    return root.toString();
}

inline bool decodeUniverse(juce::AudioProcessorValueTreeState& state, DrumTemplateStore& drums, const juce::String& text)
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
        auto* parameter = state.getParameter(entry->getStringAttribute("id"));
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

    // Universe files from before the rhythm update did not store a style override or kit mapping.
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        for (std::size_t setting = static_cast<std::size_t>(Setting::drumRhythm); setting < slotSettings; ++setting)
        {
            auto* parameter = state.getParameter(parameterId(slot, static_cast<Setting>(setting)));
            if (std::ranges::none_of(changes, [parameter](const auto& change) { return change.first == parameter; }))
                changes.emplace_back(parameter, parameter->getDefaultValue());
        }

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
}
