#pragma once

#include "core/CaptureHistory.h"

#include <algorithm>
#include <array>
#include <span>

namespace atomsphere
{
struct CapturedNote
{
    std::int64_t start;
    std::int64_t end;
    unsigned slot;
    unsigned pitch;
    unsigned velocity;
    bool held;
};

// The recorder logs one physical MIDI voice for a shared channel and pitch. Use
// that identity for pairing, and retain the originating slot for display.
inline void collectPerformanceNotes(std::span<const CaptureEvent> events, std::int64_t first,
                                    std::int64_t last, std::vector<CapturedNote>& notes)
{
    notes.clear();
    std::array<int, 16 * 128> open;
    open.fill(-1);
    const auto close = [&](int& index, std::int64_t end)
    {
        if (index < 0)
            return;
        auto& note = notes[static_cast<std::size_t>(index)];
        note.end = end;
        note.held = false;
        index = -1;
    };

    for (const auto& event : events)
    {
        if (event.micros > last)
            break;
        if (event.status() == captureReset)
        {
            for (auto& index : open)
                close(index, event.micros);
            continue;
        }
        const auto command = event.status() & 0xf0;
        if ((command != 0x90 && command != 0x80) || event.data1() >= 128)
            continue;
        auto& index = open[(event.status() & 0x0f) * 128 + event.data1()];
        close(index, event.micros);
        if (command == 0x90 && event.data2() != 0)
        {
            index = static_cast<int>(notes.size());
            notes.push_back({ event.micros, last, event.slot(), event.data1(), event.data2(), true });
        }
    }
    std::erase_if(notes, [first](const CapturedNote& note) { return note.end < first; });
}
}
