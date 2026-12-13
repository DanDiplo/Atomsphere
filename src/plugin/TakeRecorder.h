#pragma once

#include "core/CaptureHistory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace atomsphere::plugin
{
class TakeRecorder
{
public:
    class Block
    {
    public:
        Block(TakeRecorder& recorder, bool live) : recorder(recorder)
        {
            recorder.count = 0;
            recorder.advancingSamples = 0;
            recorder.recording = live;
        }
        ~Block() { recorder.finish(); }

    private:
        TakeRecorder& recorder;
    };

    void timing(int samples, double rate, double ticksPerSample, unsigned tempo, int numerator, int denominatorPower)
    {
        if (!recording)
            return;
        advancingSamples = samples;
        microsPerSample = 1'000'000.0 / rate;
        step = ticksPerSample;
        const auto signature = captureMessage(captureMeter, static_cast<unsigned>(numerator), static_cast<unsigned>(denominatorPower));
        // Repeat conductor state occasionally so a capacity-trimmed history can still recover it.
        if (tempo != lastTempo || signature != lastMeter || elapsedMicros >= nextTimingCheckpoint)
        {
            event(0, captureTempo | (tempo << 8));
            event(0, signature);
            lastTempo = tempo;
            lastMeter = signature;
            nextTimingCheckpoint = elapsedMicros + 10'000'000.0;
        }
    }

    void event(int sample, std::uint32_t message)
    {
        if (recording && count < pending.size())
        {
            pending[count] = { sample, message, count };
            ++count;
        }
    }

    void closeHeldNotes()
    {
        // Host calls prepare/release with processing suspended.
        if (elapsedMicros > 0.0)
        {
            const auto tick = std::llround(elapsedTicks);
            const auto micros = std::llround(elapsedMicros);
            history.push({ tick, micros, captureReset });
            history.publish(tick, micros);
        }
    }

    CaptureSnapshot snapshot() const { return history.snapshot(); }
    std::int64_t availableMicros() const noexcept { return history.availableMicros(); }
    void recentActivity(CaptureHistory::Reader& reader) const { history.refresh(reader, 4096); }

private:
    struct Pending { int sample; std::uint32_t message; std::size_t order; };

    void finish() noexcept
    {
        if (!recording || (count == 0 && advancingSamples == 0))
            return;
        auto events = std::span(pending).first(count);
        std::ranges::sort(events, [](const auto& a, const auto& b) {
            return a.sample != b.sample ? a.sample < b.sample : a.order < b.order;
        });
        for (const auto event : events)
        {
            const auto offset = std::clamp(event.sample, 0, advancingSamples);
            history.push({ std::llround(elapsedTicks + step * offset),
                           std::llround(elapsedMicros + microsPerSample * offset), event.message });
        }
        elapsedMicros += advancingSamples * microsPerSample;
        elapsedTicks += advancingSamples * step;
        history.publish(std::llround(elapsedTicks), std::llround(elapsedMicros));
    }

    CaptureHistory history;
    std::array<Pending, 1024> pending{};
    std::size_t count = 0;
    int advancingSamples = 0;
    double elapsedTicks = 0.0;
    double elapsedMicros = 0.0;
    double microsPerSample = 0.0;
    double step = 0.0;
    double nextTimingCheckpoint = 0.0;
    unsigned lastTempo = 0;
    std::uint32_t lastMeter = 0;
    bool recording = false;
};
}
