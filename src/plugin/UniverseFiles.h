#pragma once

#include "plugin/OrbitalParameters.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace atomsphere::plugin
{
inline juce::String encodeUniverse(const juce::AudioProcessorValueTreeState& state)
{
    juce::XmlElement root("AtomsphereUniverse");
    root.setAttribute("version", 1);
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
    return root.toString();
}

inline bool decodeUniverse(juce::AudioProcessorValueTreeState& state, const juce::String& text)
{
    const auto root = juce::XmlDocument::parse(text);
    if (root == nullptr || !root->hasTagName("AtomsphereUniverse") || root->getStringAttribute("version") != "1")
        return false;

    std::vector<std::pair<juce::RangedAudioParameter*, float>> changes;
    for (const auto* entry : root->getChildIterator())
    {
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

    for (const auto& [parameter, value] : changes)
    {
        if (parameter->getValue() == value)
            continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
    return !changes.empty();
}
}
