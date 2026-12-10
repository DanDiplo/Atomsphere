#pragma once

#include "core/DrumTemplate.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace atomsphere::plugin
{
inline constexpr auto drumTemplateTag = "DrumTemplate";
inline constexpr int maximumUniverseBytes = 4 * 1024 * 1024;

struct PreparedDrumTemplate
{
    std::uint64_t revision;
    juce::String name;
    juce::MemoryBlock midi;
    int cycleTicks;
    LayerScore score;
};

using DrumTemplatePtr = std::shared_ptr<const PreparedDrumTemplate>;
using DrumTemplates = std::array<DrumTemplatePtr, orbitalSlots>;

inline DrumTemplatePtr prepareDrumTemplate(juce::String name, juce::MemoryBlock midi)
{
    static std::atomic<std::uint64_t> nextRevision { 1 };
    const auto source = readDrumTemplate({ static_cast<const std::uint8_t*>(midi.getData()), midi.getSize() });
    const int ticks = source.cycleTicks();
    return std::make_shared<PreparedDrumTemplate>(PreparedDrumTemplate {
        nextRevision.fetch_add(1, std::memory_order_relaxed), name.substring(0, 128), std::move(midi), ticks,
        composeDrumTemplate(source, ticks)
    });
}

class DrumTemplateStore
{
public:
    DrumTemplates snapshot() const
    {
        const juce::ScopedLock lock(controlLock);
        return current;
    }

    void replace(DrumTemplates templates)
    {
        const juce::ScopedLock lock(controlLock);
        publish(std::move(templates));
    }

    void set(std::size_t slot, DrumTemplatePtr drumTemplate)
    {
        const juce::ScopedLock lock(controlLock);
        if (current[slot] == drumTemplate)
            return;
        auto updated = current;
        updated[slot] = std::move(drumTemplate);
        publish(std::move(updated));
    }

    // Only the audio thread uses this pointer and the contents stay alive through the block.
    const DrumTemplates* play() noexcept
    {
        const juce::SpinLock::ScopedTryLockType lock(handoff);
        if (lock.isLocked() && pending != nullptr)
        {
            active.swap(retired);
            active.swap(pending);
        }
        return active.get();
    }

private:
    void publish(DrumTemplates templates)
    {
        auto next = std::make_unique<const DrumTemplates>(templates);
        current = std::move(templates);
        std::unique_ptr<const DrumTemplates> discard;
        {
            const juce::SpinLock::ScopedLockType lock(handoff);
            next.swap(pending);
            discard.swap(retired);
        }
    }

    juce::CriticalSection controlLock;
    DrumTemplates current;
    juce::SpinLock handoff;
    std::unique_ptr<const DrumTemplates> active, pending, retired;
};

inline void appendDrumTemplates(juce::XmlElement& root, const DrumTemplates& templates)
{
    for (std::size_t slot = 0; slot < templates.size(); ++slot)
        if (const auto& item = templates[slot])
        {
            auto* entry = root.createNewChildElement(drumTemplateTag);
            entry->setAttribute("orbital", static_cast<int>(slot + 1));
            entry->setAttribute("name", item->name);
            entry->setAttribute("midi", juce::Base64::toBase64(item->midi.getData(), item->midi.getSize()));
        }
}

inline DrumTemplates decodeDrumTemplates(const juce::XmlElement& root)
{
    DrumTemplates templates;
    for (const auto* entry : root.getChildWithTagNameIterator(drumTemplateTag))
    {
        const auto orbital = entry->getStringAttribute("orbital");
        const int slot = orbital.getIntValue() - 1;
        if (orbital.length() != 1 || slot < 0 || slot >= static_cast<int>(templates.size()) || templates[slot])
            throw std::invalid_argument("Invalid Drum Template slot in saved state.");
        const auto encoded = entry->getStringAttribute("midi");
        if (encoded.isEmpty() || encoded.length() > static_cast<int>(4 * ((maximumDrumMidiBytes + 2) / 3)))
            throw std::invalid_argument("Invalid Drum Template MIDI data size in saved state.");
        juce::MemoryOutputStream midi;
        if (!juce::Base64::convertFromBase64(midi, encoded))
            throw std::invalid_argument("Invalid Drum Template MIDI data in saved state.");
        templates[slot] = prepareDrumTemplate(entry->getStringAttribute("name", "MIDI loop"), midi.getMemoryBlock());
    }
    return templates;
}
}
