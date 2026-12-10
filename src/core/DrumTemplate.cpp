#include "core/DrumTemplate.h"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace atomsphere
{
namespace
{
class MidiReader
{
public:
    explicit MidiReader(std::span<const std::uint8_t> data) : remaining(data) {}

    std::span<const std::uint8_t> take(std::size_t count)
    {
        if (count > remaining.size())
            throw std::invalid_argument("The MIDI file ends inside a header or event.");
        const auto prefix = remaining.first(count);
        remaining = remaining.subspan(count);
        return prefix;
    }

    std::uint32_t integer(std::size_t count)
    {
        std::uint32_t value = 0;
        for (const auto byte : take(count))
            value = (value << 8) | byte;
        return value;
    }

    int variable()
    {
        int value = 0;
        for (int count = 0; count < 4; ++count)
        {
            const auto byte = integer(1);
            value = (value << 7) | static_cast<int>(byte & 127);
            if (byte < 128)
                return value;
        }
        throw std::invalid_argument("The MIDI file contains an invalid variable-length value.");
    }

    std::span<const std::uint8_t> chunk(std::string_view name)
    {
        if (!std::ranges::equal(take(4), name))
            throw std::invalid_argument("Expected a standard MIDI file with MIDI track chunks.");
        return take(integer(4));
    }

    bool empty() const noexcept { return remaining.empty(); }
    bool nextIsStatus() const noexcept { return !empty() && remaining.front() >= 128; }

private:
    std::span<const std::uint8_t> remaining;
};

struct RawHit { std::int64_t start, end; int channel, pitch, velocity; };
struct RawTrack { std::vector<RawHit> hits; std::int64_t end = 0; bool drums = false; };

RawTrack readTrack(MidiReader reader, int ppq, int& remainingEvents)
{
    RawTrack track;
    std::array<std::array<int, 128>, 16> held;
    for (auto& channel : held)
        channel.fill(-1);
    int status = 0;
    while (!reader.empty())
    {
        if (--remainingEvents < 0)
            throw std::invalid_argument("The MIDI file contains too many events for a drum loop.");
        track.end += reader.variable();
        if (reader.nextIsStatus())
            status = static_cast<int>(reader.integer(1));
        if (status == 0xff)
        {
            const auto type = reader.integer(1);
            const auto data = reader.take(reader.variable());
            status = 0;
            if (type == 0x2f)
                break;
            if (type == 0x58 && (data.size() != 4 || data[0] != 4 || data[1] != 2))
                throw std::invalid_argument("Drum templates use a 4/4 MIDI loop.");
            if (type == 3)
            {
                const auto name = std::string_view(reinterpret_cast<const char*>(data.data()), data.size());
                track.drums |= name == "Drums" || name == "Percussion";
            }
            continue;
        }
        if (status == 0xf0 || status == 0xf7)
        {
            reader.take(reader.variable());
            status = 0;
            continue;
        }
        if (status < 0x80 || status >= 0xf0)
            throw std::invalid_argument("The MIDI file contains an invalid track event.");

        const int type = status >> 4;
        const int channel = status & 15;
        const int pitch = static_cast<int>(reader.integer(1));
        const int value = type == 0xc || type == 0xd ? 0 : static_cast<int>(reader.integer(1));
        if (pitch >= 128 || value >= 128)
            throw std::invalid_argument("The MIDI file contains an invalid note or controller value.");
        if (type != 8 && type != 9)
            continue;

        auto& last = held[channel][pitch];
        if (last >= 0)
        {
            track.hits[last].end = track.end;
            last = -1;
        }
        if (type == 9 && value > 0)
        {
            last = static_cast<int>(track.hits.size());
            track.hits.push_back({ track.end, -1, channel, pitch, value });
        }
    }
    for (auto& hit : track.hits)
        if (hit.end < 0)
            hit.end = std::min(hit.start + std::max(1, ppq / 8), track.end);
    return track;
}

bool kick(int pitch) noexcept { return pitch == 35 || pitch == drumKick; }
}

DrumTemplate readDrumTemplate(std::span<const std::uint8_t> midi)
{
    if (midi.empty() || midi.size() > maximumDrumMidiBytes)
        throw std::invalid_argument("Choose a MIDI loop file no larger than 256 KB.");
    MidiReader file(midi);
    MidiReader header(file.chunk("MThd"));
    const auto format = header.integer(2);
    const auto trackCount = header.integer(2);
    const int ppq = static_cast<int>(header.integer(2));
    if (format > 1 || trackCount == 0 || trackCount > 32 || (format == 0 && trackCount != 1) || ppq <= 0 || ppq >= 0x8000)
        throw std::invalid_argument("Choose a standard Type 0 or Type 1 MIDI file with a PPQ timebase.");

    unsigned channels = 0;
    bool namedDrums = false;
    int remainingEvents = 16'384;
    std::vector<RawTrack> tracks;
    for (std::uint32_t index = 0; index < trackCount; ++index)
    {
        auto track = readTrack(MidiReader(file.chunk("MTrk")), ppq, remainingEvents);
        namedDrums |= track.drums && !track.hits.empty();
        for (const auto& hit : track.hits)
            channels |= 1u << hit.channel;
        tracks.push_back(std::move(track));
    }
    constexpr unsigned gmDrums = 1u << 9;
    if (channels == 0)
        throw std::invalid_argument("The MIDI file contains no drum notes.");
    if ((channels & gmDrums) == 0 && !namedDrums && !std::has_single_bit(channels))
        throw std::invalid_argument("Use GM drum channel 10, a track named Drums or Percussion, or a single-channel loop.");

    constexpr int maxTicks = maximumDrumTemplateBars * ticksPerBar;
    const auto rescale = [ppq](std::int64_t tick) { return (tick * ticksPerBeat + ppq / 2) / ppq; };
    std::vector<PerformanceNote> imported;
    std::int64_t loopEnd = 0;
    for (const auto& track : tracks)
    {
        for (const auto& hit : track.hits)
        {
            if (channels & gmDrums ? hit.channel != 9 : namedDrums && !track.drums)
                continue;
            const auto start = rescale(hit.start);
            const auto end = std::max(start + 1, rescale(hit.end));
            loopEnd = std::max({ loopEnd, rescale(track.end), end });
            if (loopEnd > maxTicks)
                throw std::invalid_argument("Drum templates support loops of up to eight 4/4 bars.");
            imported.push_back({ static_cast<int>(start), static_cast<int>(end), hit.pitch, hit.velocity });
        }
    }

    std::ranges::stable_sort(imported, {}, &PerformanceNote::start);
    DrumTemplate result { static_cast<int>((loopEnd + ticksPerBar - 1) / ticksPerBar) * ticksPerBar, {}, 0 };
    std::array<int, 128> previous, peak{};
    previous.fill(-1);
    for (auto note : imported)
    {
        auto& last = previous[note.pitch];
        if (last >= 0)
        {
            auto& prior = result.hits[last];
            if (prior.start == note.start)
            {
                prior.velocity = std::max(prior.velocity, note.velocity);
                prior.end = std::max(prior.end, note.end);
                peak[note.pitch] = std::max(peak[note.pitch], prior.velocity);
                continue;
            }
            prior.end = std::min(prior.end, note.start);
        }
        note.importedDrumHit = true;
        peak[note.pitch] = std::max(peak[note.pitch], note.velocity);
        last = static_cast<int>(result.hits.size());
        result.hits.push_back(note);
    }

    using Role = PerformanceNote::Role;
    std::array<int, maximumDrumTemplateBars> anchors;
    anchors.fill(-1);
    result.alternateOmission = result.hits.size();
    int quietest = 128;
    for (std::size_t index = 0; index < result.hits.size(); ++index)
    {
        auto& note = result.hits[index];
        auto& anchor = anchors[note.start / ticksPerBar];
        if (anchor < 0 || (kick(note.pitch) && !kick(result.hits[anchor].pitch)))
            anchor = static_cast<int>(index);
        const bool quiet = note.velocity + 14 <= peak[note.pitch];
        note.role = quiet || (note.pitch > 46 && note.pitch != 51) ? Role::colour : Role::figure;
        if (quiet && note.start >= result.loopTicks - ticksPerBar && note.velocity < quietest)
        {
            result.alternateOmission = index;
            quietest = note.velocity;
        }
    }
    for (const auto anchor : anchors)
        if (anchor >= 0)
            result.hits[anchor].role = Role::anchor;
    if (result.alternateOmission < result.hits.size() && result.hits[result.alternateOmission].role == Role::anchor)
        result.alternateOmission = result.hits.size();

    int sounding = 0;
    for (const auto& boundary : indexNotes(result.hits).boundaries)
    {
        sounding += boundary.onset ? 1 : -1;
        if (sounding > maximumDrumTemplatePolyphony)
            throw std::invalid_argument("The loop contains more than 16 simultaneous drum notes.");
    }
    return result;
}

LayerScore composeDrumTemplate(const DrumTemplate& drumTemplate, int totalTicks)
{
    std::vector<PerformanceNote> notes;
    for (int start = 0, repeat = 0; start < totalTicks; start += drumTemplate.loopTicks, ++repeat)
        for (std::size_t index = 0; index < drumTemplate.hits.size(); ++index)
        {
            auto hit = drumTemplate.hits[index];
            hit.start += start;
            if (hit.start >= totalTicks)
                break;
            hit.end = std::min(hit.end + start, totalTicks);
            if (hit.role == PerformanceNote::Role::colour)
            {
                hit.minimumEnergy = 35;
                hit.maximumSpace = 75;
            }
            if (repeat % 4 == 3 && index == drumTemplate.alternateOmission)
                hit.evolutionThreshold = 70;
            notes.push_back(hit);
        }
    return indexNotes(std::move(notes));
}
}
