#pragma once

#include "plugin/ConductorState.h"

namespace atomsphere::plugin
{
class ConductorParameters
{
public:
    explicit ConductorParameters(juce::AudioProcessorValueTreeState& state)
        : preset(*state.getRawParameterValue("preset"))
    {
        const auto bind = [&](ControlTarget target, const juce::String& id)
        {
            auto& item = bindings[target.index()];
            item.target = target;
            item.parameter = state.getParameter(id);
            item.raw = state.getRawParameterValue(id);
        };
        bind({ Control::energy }, "energy");
        bind({ Control::space }, "space");
        bind({ Control::evolution }, "evolution");
        bind({ Control::tension }, tensionId);
        bind({ Control::gravity }, gravityId);
        bind({ Control::generate }, "generateNotes");
        bind({ Control::journey }, "journeyEnabled");
        bind({ Control::seed }, "genesisSeed");
        constexpr std::array slotControls {
            std::pair { Control::enabled, Setting::enabled }, std::pair { Control::solo, Setting::solo },
            std::pair { Control::lock, Setting::locked }, std::pair { Control::density, Setting::density },
            std::pair { Control::velocity, Setting::velocity }, std::pair { Control::variation, Setting::variation },
            std::pair { Control::drumGroove, Setting::drumGroove }, std::pair { Control::drumStyle, Setting::drumRhythm },
            std::pair { Control::bassStyle, Setting::bassStyle }, std::pair { Control::beatBass, Setting::beatBass },
            std::pair { Control::answerBass, Setting::answerBass }, std::pair { Control::percussion, Setting::handPercussion }
        };
        for (int slot = 0; slot < static_cast<int>(orbitalSlots); ++slot)
            for (const auto& [control, setting] : slotControls)
                bind({ control, slot }, parameterId(slot, setting));
    }

    void sync(Conductor& conductor) noexcept
    {
        for (auto& item : bindings)
            if (item.raw != nullptr)
            {
                const int value = hostValue(item);
                bool ownChange = false;
                if (value != item.observed)
                {
                    ownChange = item.echo.exchange(noValue, std::memory_order_acq_rel) == value;
                    if (!ownChange)
                        item.pending.exchange(0, std::memory_order_acq_rel);
                    item.observed = value;
                }
                conductor.sync(item.target, value, ownChange);
            }
    }

    void publish(ControlTarget target, int value, int hostValue) noexcept
    {
        const auto request = (static_cast<std::uint64_t>(hostValue + bias) << 32)
            | static_cast<std::uint32_t>(value + bias);
        bindings[target.index()].pending.store(request, std::memory_order_release);
    }

    void discard() noexcept
    {
        for (auto& item : bindings)
            item.pending.store(0, std::memory_order_relaxed);
    }

    void flush()
    {
        for (auto& item : bindings)
        {
            const auto request = item.pending.exchange(0, std::memory_order_acq_rel);
            if (request == 0)
                continue;
            const int host = static_cast<int>(request >> 32) - bias;
            const int value = static_cast<int>(static_cast<std::uint32_t>(request)) - bias;
            const int current = hostValue(item);
            if (current == value || (current != host && current != item.echo.load(std::memory_order_relaxed)))
                continue;
            item.echo.store(value, std::memory_order_release);
            item.parameter->setValueNotifyingHost(item.parameter->convertTo0to1(static_cast<float>(value)));
        }
    }

private:
    static constexpr int bias = 128;
    static constexpr int noValue = -1000;
    struct Binding
    {
        ControlTarget target;
        juce::RangedAudioParameter* parameter = nullptr;
        const std::atomic<float>* raw = nullptr;
        std::atomic<std::uint64_t> pending { 0 };
        std::atomic<int> echo { noValue };
        int observed = noValue;
    };
    int hostValue(const Binding& item) const noexcept
    {
        const int value = static_cast<int>(item.raw->load(std::memory_order_relaxed));
        if (value != usePresetHarmony || (item.target.control != Control::tension && item.target.control != Control::gravity))
            return value;
        const auto& harmony = ensemblePresets()[static_cast<int>(preset.load(std::memory_order_relaxed))].harmony;
        return item.target.control == Control::tension ? harmony.tension : harmony.gravity;
    }

    const std::atomic<float>& preset;
    std::array<Binding, controlValueCount> bindings;
};
}
