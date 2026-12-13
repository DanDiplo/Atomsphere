#include "core/CaptureHistory.h"

#include <algorithm>
#include <stdexcept>

namespace atomsphere
{
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

struct CaptureHistory::Entry
{
    std::atomic<std::uint64_t> sequence { 0 };
    std::atomic<std::int64_t> tick { 0 };
    std::atomic<std::int64_t> micros { 0 };
    std::atomic<std::uint32_t> message { 0 };
};

CaptureHistory::CaptureHistory(std::size_t size)
    : capacity(std::max<std::size_t>(1, size)), entries(std::make_unique<Entry[]>(capacity))
{
}

CaptureHistory::~CaptureHistory() = default;

void CaptureHistory::push(CaptureEvent event) noexcept
{
    auto& entry = entries[written % capacity];
    const auto complete = 2 * (written + 1);
    // Sequentially consistent stamps bracket the atomic payload, including on wraparound.
    entry.sequence.store(complete - 1);
    entry.tick.store(event.tick);
    entry.micros.store(event.micros);
    entry.message.store(event.message);
    entry.sequence.store(complete);
    ++written;
}

void CaptureHistory::publish(std::int64_t tick, std::int64_t micros) noexcept
{
    publication.fetch_add(1);
    publishedCount.store(written);
    endTick.store(tick);
    endMicros.store(micros);
    publication.fetch_add(1);
}

std::int64_t CaptureHistory::availableMicros() const noexcept
{
    const auto stamp = publication.load();
    const auto count = publishedCount.load();
    if (stamp & 1u)
        return -1;
    if (!count)
        return 0;
    const auto first = count > capacity ? count - capacity : 0;
    const auto& entry = entries[first % capacity];
    const auto expected = 2 * (first + 1);
    if (entry.sequence.load() != expected)
        return -1;
    const auto duration = endMicros.load() - entry.micros.load();
    return entry.sequence.load() == expected && publication.load() == stamp ? duration : -1;
}

CaptureSnapshot CaptureHistory::snapshot(std::size_t maximumEvents) const
{
    Reader reader;
    refresh(reader, maximumEvents);
    return std::move(reader.view);
}

void CaptureHistory::refresh(Reader& reader, std::size_t maximumEvents) const
{
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const auto before = publication.load();
        if ((before & 1u) != 0)
            continue;
        const auto count = publishedCount.load();
        const auto tick = endTick.load();
        const auto micros = endMicros.load();
        if (before != publication.load())
            continue;

        auto& result = reader.view;
        result.endTick = tick;
        result.endMicros = micros;
        const auto first = count - std::min<std::uint64_t>(count, std::min(capacity, maximumEvents));
        result.truncated = first != 0;
        const auto previousFirst = reader.count - result.events.size();
        auto next = first;
        if (first >= previousFirst && first < reader.count && reader.count <= count)
        {
            const auto expired = static_cast<std::ptrdiff_t>(first - previousFirst);
            if (expired)
                result.events.erase(result.events.begin(), result.events.begin() + expired);
            next = reader.count;
        }
        else
            result.events.clear();
        result.events.reserve(static_cast<std::size_t>(count - first));
        for (auto i = next; i < count; ++i)
        {
            const auto& entry = entries[i % capacity];
            const auto expected = 2 * (i + 1);
            if (entry.sequence.load() != expected)
            {
                result.events.clear();
                result.truncated = true;
                continue;
            }
            const CaptureEvent event { entry.tick.load(), entry.micros.load(), entry.message.load() };
            if (entry.sequence.load() == expected)
                result.events.push_back(event);
            else
            {
                result.events.clear();
                result.truncated = true;
            }
        }
        reader.count = count;
        return;
    }
    throw std::runtime_error("Capture was updating. Try saving again.");
}
}
