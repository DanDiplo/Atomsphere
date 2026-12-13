#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace atomsphere
{
inline constexpr std::uint8_t captureTempo = 0xff;
inline constexpr std::uint8_t captureMeter = 0xfe;
inline constexpr std::uint8_t captureReset = 0xfd;
inline constexpr std::uint8_t captureMarker = 0xfc;
// The high bit of a CC's value is unused in MIDI. Mark generated swells so
// a clipped take can restore CC11 without overriding a user's custom CC lane.
inline constexpr std::uint32_t captureSwellFlag = 1u << 23;

struct CaptureEvent
{
    std::int64_t tick = 0;
    std::int64_t micros = 0;
    std::uint32_t message = 0;

    std::uint8_t status() const { return static_cast<std::uint8_t>(message); }
    std::uint8_t data1() const { return static_cast<std::uint8_t>(message >> 8); }
    std::uint8_t data2() const { return static_cast<std::uint8_t>(message >> 16); }
    std::uint8_t slot() const { return static_cast<std::uint8_t>(message >> 24); }
    std::uint32_t tempo() const { return message >> 8; }
};

constexpr std::uint32_t captureMessage(unsigned status, unsigned data1 = 0, unsigned data2 = 0, unsigned slot = 0)
{
    return status | (data1 << 8) | (data2 << 16) | (slot << 24);
}

struct CaptureSnapshot
{
    std::vector<CaptureEvent> events;
    std::int64_t endTick = 0;
    std::int64_t endMicros = 0;
    bool truncated = false;
};

// Single producer on the audio thread. A reader copies a published prefix off the audio thread.
class CaptureHistory
{
public:
    explicit CaptureHistory(std::size_t capacity = 262'144);
    ~CaptureHistory();
    void push(CaptureEvent event) noexcept;
    void publish(std::int64_t tick, std::int64_t micros) noexcept;
    CaptureSnapshot snapshot(std::size_t maximumEvents = static_cast<std::size_t>(-1)) const;
    // A negative value means the reader caught a publish or wrap in progress.
    std::int64_t availableMicros() const noexcept;

    // One cursor per display, never shared with the audio thread. Keep the
    // already copied prefix when only the playhead or a few events changed.
    struct Reader
    {
        CaptureSnapshot view;
        std::uint64_t count = 0;
    };
    void refresh(Reader&, std::size_t maximumEvents) const;

private:
    struct Entry;
    const std::size_t capacity;
    std::unique_ptr<Entry[]> entries;
    std::uint64_t written = 0;
    std::atomic<std::uint64_t> publication { 0 };
    std::atomic<std::uint64_t> publishedCount { 0 };
    std::atomic<std::int64_t> endTick { 0 };
    std::atomic<std::int64_t> endMicros { 0 };
};
}
