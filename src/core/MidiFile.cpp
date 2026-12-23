#include "core/MidiFile.h"
#include "core/DrumTemplate.h"
#include "core/Journey.h"
#include "core/Foreground.h"
#include "core/MusicalDirector.h"
#include "core/EnsembleExpression.h"
#include "core/GrooveEngine.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace atomsphere
{
namespace
{
using Bytes = std::vector<std::uint8_t>;

void bigEndian(Bytes& bytes, std::uint32_t value, int width)
{
    for (int shift = (width - 1) * 8; shift >= 0; shift -= 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

void delta(Bytes& bytes, int ticks)
{
    if (ticks < 0 || ticks > 0x0fff'ffff)
        throw std::invalid_argument("Invalid MIDI delta time.");

    for (int shift = 21; shift > 0; shift -= 7)
        if (ticks >> shift)
            bytes.push_back(static_cast<std::uint8_t>(0x80 | ((ticks >> shift) & 0x7f)));
    bytes.push_back(static_cast<std::uint8_t>(ticks & 0x7f));
}

void chunk(Bytes& bytes, std::string_view tag, const Bytes& data)
{
    bytes.insert(bytes.end(), tag.begin(), tag.end());
    bigEndian(bytes, static_cast<std::uint32_t>(data.size()), 4);
    bytes.insert(bytes.end(), data.begin(), data.end());
}

void trackName(Bytes& track, std::string_view name)
{
    track.insert(track.end(), { 0, 0xff, 0x03 });
    delta(track, static_cast<int>(name.size()));
    track.insert(track.end(), name.begin(), name.end());
}

void endTrack(Bytes& track, int remainingTicks)
{
    delta(track, remainingTicks);
    track.insert(track.end(), { 0xff, 0x2f, 0 });
}

Bytes fileHeader(int tracks)
{
    Bytes file;
    Bytes header;
    bigEndian(header, 1, 2);
    bigEndian(header, tracks, 2);
    bigEndian(header, ticksPerBeat, 2);
    chunk(file, "MThd", header);
    return file;
}

void tempoEvent(Bytes& track, unsigned tempo)
{
    track.insert(track.end(), { 0xff, 0x51, 3 });
    bigEndian(track, tempo, 3);
}

void meterEvent(Bytes& track, std::uint8_t numerator, std::uint8_t denominatorExponent)
{
    track.insert(track.end(), { 0xff, 0x58, 4, numerator, denominatorExponent, 24, 8 });
}

Bytes midiHeader(int totalTicks, int bpm, int tracks)
{
    if (bpm < 20 || bpm > 240)
        throw std::invalid_argument("Use 20 to 240 BPM for MIDI export.");
    if (totalTicks <= 0 || totalTicks > maxBars * ticksPerBar)
        throw std::invalid_argument("The composition length is outside the supported MIDI export range.");

    auto file = fileHeader(tracks);
    Bytes conductor;
    trackName(conductor, "Atomsphere");
    delta(conductor, 0);
    tempoEvent(conductor, static_cast<unsigned>((60'000'000 + bpm / 2) / bpm));
    delta(conductor, 0);
    meterEvent(conductor, beatsPerBar, 2);
    endTrack(conductor, totalTicks);
    chunk(file, "MTrk", conductor);
    return file;
}

void addTrack(Bytes& file, const std::vector<MidiEvent>& events, int totalTicks, std::string_view name, int channel,
              Layer layer = Layer::foundation, int bpm = 64, EnsembleExport options = {}, std::span<const Focus> focus = {})
{
    Bytes performance;
    trackName(performance, name);
    int lastTick = 0;
    std::array<bool, 128> active{};
    const auto expression = options.natural ? naturalExpression(layer) : Expression{};
    std::vector<int> ends;
    if (expression.controllers())
    {
        std::array<int, 128> releases{};
        ends.resize(events.size());
        for (std::size_t i = events.size(); i-- > 0;)
        {
            const auto& e = events[i];
            if (e.pitch < 0 || e.pitch > 127)
                throw std::invalid_argument("Invalid MIDI pitch.");
            if (e.velocity == 0)
                releases[e.pitch] = e.tick;
            else
                ends[i] = releases[e.pitch];
        }
    }
    int volume = -1, pressure = 0, next = 0;
    std::vector<PressureVoice> voices;
    const auto emit = [&](int tick, int swell, int touch)
    {
        if (swell != volume)
        {
            delta(performance, tick - lastTick);
            performance.insert(performance.end(), { static_cast<std::uint8_t>(0xb0 + channel - 1), 11, static_cast<std::uint8_t>(swell) });
            volume = swell;
            lastTick = tick;
        }
        if (touch != pressure)
        {
            delta(performance, tick - lastTick);
            performance.insert(performance.end(), { static_cast<std::uint8_t>(0xd0 + channel - 1), static_cast<std::uint8_t>(touch) });
            pressure = touch;
            lastTick = tick;
        }
    };
    const auto advance = [&](int through)
    {
        const double step = 60.0 / (bpm * ticksPerBeat);
        for (; next <= through && next < totalTicks; next += expressionInterval)
        {
            const auto lead = focus.empty() ? Focus::ensemble : focus[next / ticksPerBar];
            const JourneyBlock clock { next * step, options.journey ? totalTicks * step : 0.0, step, options.journeySeed, options.shape };
            const int peak = options.director ? ensemblePressure(layer, expression.aftertouch, lead, clock) : expression.aftertouch;
            int value = 0;
            for (const auto& v : voices)
                value = std::max(value, v.value(next, peak));
            emit(next, ensembleVolume(next, layer, expression.swell, lead), value);
        }
    };
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const auto event = events[i];
        if (event.tick < lastTick || event.tick > totalTicks || event.pitch < 0 || event.pitch > 127
            || event.velocity < 0 || event.velocity > 127)
            throw std::invalid_argument("Invalid MIDI note event.");

        const bool noteOn = event.velocity > 0;
        if (active[event.pitch] == noteOn)
            throw std::invalid_argument("MIDI note events overlap or have an unmatched release.");
        active[event.pitch] = noteOn;
        if (expression.controllers())
        {
            advance(event.tick);
            if (noteOn)
                voices.push_back({ event.tick, ends[i], event.velocity });
            else
            {
                std::erase_if(voices, [&](const auto& voice) { return voice.end <= event.tick; });
                if (voices.empty())
                    emit(event.tick, volume, 0);
            }
        }
        delta(performance, event.tick - lastTick);
        performance.insert(performance.end(), {
            static_cast<std::uint8_t>((noteOn ? 0x90 : 0x80) | (channel - 1)),
            static_cast<std::uint8_t>(event.pitch), static_cast<std::uint8_t>(event.velocity)
        });
        lastTick = event.tick;
    }
    for (const bool isActive : active)
        if (isActive)
            throw std::invalid_argument("MIDI export found a note without a release.");
    if (expression.controllers())
    {
        advance(totalTicks);
        emit(totalTicks, 127, 0);
    }
    endTrack(performance, totalTicks - lastTick);
    chunk(file, "MTrk", performance);
}
}

std::vector<std::uint8_t> encodeMidi(const Composition& composition, int bpm)
{
    auto file = midiHeader(composition.totalTicks, bpm, 2);
    addTrack(file, composition.events, composition.totalTicks, "Foundation", 1);
    return file;
}

static std::vector<MidiEvent> performLayer(const EnsembleScore& score, Layer type, const PerformanceControls& controls,
                                          int bpm, EnsembleExport options, std::vector<Focus>* focus)
{
    const auto slot = static_cast<std::size_t>(type);
    const auto& layer = score.layers[slot];
    const auto* pulse = &score.layers[static_cast<std::size_t>(Layer::pulse)];
    const double secondsPerTick = 60.0 / (bpm * ticksPerBeat);
    const double duration = score.totalTicks * secondsPerTick;
    const double tailStart = journeyTailStart(duration);
    std::array<int, maximumDrumTemplatePolyphony> heldUntil{};
    std::vector<MidiEvent> events;
    events.reserve(layer.boundaries.size());
    const auto expression = options.natural ? naturalExpression(type) : Expression{};
    auto sourceOptions = options;
    sourceOptions.natural = false; // Replies follow score time, before humanisation.
    const auto audibleMotif = options.particleReplies && type == Layer::particles
        ? renderEnsembleLayer(score, Layer::motif, controls, bpm, sourceOptions) : std::vector<MidiEvent>{};
    const auto& motif = score.layers[static_cast<std::size_t>(Layer::motif)];
    MusicalDirector director;
    director.chords = score.chords;
    const auto count = options.includeRhythm ? static_cast<std::size_t>(Layer::motion) : defaultLayerCount;
    for (std::size_t i = 0; i < count; ++i)
        if (!score.layers[i].notes.empty())
            director.parts[i] = { layerRoutes[i].layer, &score.layers[i] };
    if (options.includeMotion)
    {
        constexpr auto motion = static_cast<std::size_t>(Layer::motion);
        director.parts[motion] = { Layer::motion, &score.layers[motion] };
    }
    auto& lead = director.parts[static_cast<std::size_t>(Layer::motif)];
    lead.remember = options.director && options.journey && motif.reprise.end != 0;
    auto heard = audibleMotif.begin();
    ParticleReplies replies;
    for (std::size_t index = 0; index < layer.notes.size(); ++index)
    {
        const auto& note = layer.notes[index];
        const JourneyBlock atNote { note.start * secondsPerTick, options.journey ? duration : 0.0,
                                    secondsPerTick, options.journeySeed, options.shape };
        const int recall = director.parts[slot].recalled(slot, index, controls, atNote);
        int pitch = recall == -1 ? performancePitch(note, controls) : recall;
        if (pitch < 0 || !rhythmNoteHasSpace(note, type, pulse, controls)
            || !fitsMotion(note, director.parts, controls, atNote))
            continue;
        int end = note.end;
        int velocity = performanceVelocity(note, type, controls);
        if (options.journey)
        {
            const double onset = note.start * secondsPerTick;
            if (onset >= tailStart)
                continue;
            const int anchorTick = type == Layer::motif ? motifPhraseStart(note) : note.start;
            const unsigned key = performanceKey(type, note, index);
            const auto decision = journeyPerformanceNote(type, note, slot, options.journeySeed, key,
                                                          static_cast<double>(anchorTick) / score.totalTicks, false, options.shape, recall);
            if (!decision.play)
                continue;
            if (decision.pitchOverride >= 0)
                pitch = decision.pitchOverride;
            velocity = std::clamp(decision.velocityFor(note, velocity), 1, 127);
            const auto voice = std::ranges::find_if(heldUntil, [&](int tick) { return tick <= note.start; });
            if (voice == heldUntil.end())
                continue;
            if (end * secondsPerTick >= tailStart)
            {
                const double deadline = journeyReleaseTime(duration, type,
                    static_cast<std::size_t>(voice - heldUntil.begin())) / secondsPerTick;
                // Expressive exports use capture's nearest-tick rounding for
                // timed tail releases. Keep the original note-only files stable.
                const int release = std::clamp(static_cast<int>(options.natural ? std::round(deadline) : std::ceil(deadline)),
                                               note.start + 1, score.totalTicks);
                end = sustainsThroughJourneyTail(type) ? release : std::min(end, release);
            }
            *voice = end;
        }
        for (; heard != audibleMotif.end() && heard->tick <= note.start; ++heard)
            if (heard->velocity > 0)
            {
                const auto source = std::ranges::lower_bound(motif.notes, heard->tick, {}, &PerformanceNote::start);
                replies.hearMotif(motif, static_cast<std::size_t>(source - motif.notes.begin()), heard->tick, heard->pitch);
            }
        const int reply = replies.pitchFor(note, note.start, pitch, controls.space, score.chords);
        if (reply >= 0)
        {
            pitch = reply;
            velocity = std::max(1, velocity - particleReplyVelocityTrim);
            replies.answered(note.start);
        }
        const auto direction = options.director ? director.at(note.start, controls, atNote) : Direction{};
        velocity = director.performanceAttack(direction, type, note, pitch, velocity, reply >= 0, controls, atNote, layer.motionStyle, slot);
        if (velocity == 0)
            continue;
        if (type == Layer::motif && lead.remember && index < motif.reprise.first)
            lead.memory.hear(note, pitch);
        int start = note.start;
        if (options.natural)
        {
            auto feel = type == Layer::drums ? drumFeel(layer, index, options.drums) : noteFeel(layer, index, type, expression);
            if (options.director && !note.importedDrumHit)
            {
                feel.velocity += ensembleTouch(type, type == Layer::drums ? options.drums.dynamics : expression.dynamics,
                                               direction.focus, atNote);
                if (type == Layer::bass)
                    relaxBass(feel, atNote);
            }
            if (type == Layer::drums)
                feel.velocity += (director.drumAccent(start, note, controls, atNote) * options.drums.accent + 50) / 100;
            start += feel.delay;
            if (feel.trim)
                end = std::min(end, note.end - feel.trim);
            if (end <= start || (options.journey && start * secondsPerTick >= tailStart))
                continue;
            velocity = std::clamp(velocity + feel.velocity, 1, 127);
        }
        events.push_back({ start, pitch, velocity });
        events.push_back({ end, pitch, 0 });
    }
    std::ranges::stable_sort(events, [](const auto& left, const auto& right) {
        return left.tick == right.tick ? (left.velocity == 0) > (right.velocity == 0) : left.tick < right.tick;
    });
    if (focus && options.director && expression.controllers())
        for (int tick = 0; tick < score.totalTicks; tick += ticksPerBar)
            focus->push_back(director.at(tick, controls, { tick * secondsPerTick, options.journey ? duration : 0.0,
                                                         secondsPerTick, options.journeySeed, options.shape }).focus);
    return events;
}

std::vector<MidiEvent> renderEnsembleLayer(const EnsembleScore& score, Layer type, const PerformanceControls& controls,
                                          int bpm, EnsembleExport options)
{
    return performLayer(score, type, controls, bpm, options, nullptr);
}

std::vector<std::uint8_t> encodeEnsembleMidi(const EnsembleScore& score, const PerformanceControls& controls,
                                             int bpm, EnsembleExport options)
{
    const auto tracks = options.includeRhythm ? static_cast<std::size_t>(Layer::motion) : defaultLayerCount;
    auto file = midiHeader(score.totalTicks, bpm, 1 + static_cast<int>(tracks) + options.includeMotion);
    for (std::size_t index = 0; index < tracks + options.includeMotion; ++index)
    {
        const auto& route = layerRoutes[index == tracks ? static_cast<std::size_t>(Layer::motion) : index];
        std::vector<Focus> focus;
        const auto notes = performLayer(score, route.layer, controls, bpm, options, &focus);
        addTrack(file, notes, score.totalTicks, route.name, route.channel, route.layer, bpm, options, focus);
    }
    return file;
}

std::vector<std::uint8_t> encodeCapturedMidi(const CaptureSnapshot& snapshot, int minutes)
{
    if (minutes < 1 || minutes > 60)
        throw std::invalid_argument("Select a capture length of up to 60 minutes.");
    if (snapshot.events.empty())
        throw std::invalid_argument("Play Atomsphere to capture a performance.");

    const auto minimumTime = std::max<std::int64_t>(snapshot.events.front().micros, snapshot.endMicros - minutes * 60'000'000LL);
    unsigned tempo = 500'000;
    auto meter = captureMessage(captureMeter, 4, 2);
    auto anchor = snapshot.events.front();
    for (const auto& event : snapshot.events)
    {
        if (event.micros > minimumTime)
            break;
        if (event.status() == captureTempo && event.tempo() != 0)
            tempo = event.tempo();
        if (event.status() == captureMeter)
            meter = event.message;
        anchor = event;
    }
    const auto firstTick = std::min(snapshot.endTick, anchor.tick + (minimumTime - anchor.micros) * ticksPerBeat / tempo);
    const auto length = snapshot.endTick - firstTick;
    if (length < 0 || length >= 0x0fff'ffff)
        throw std::invalid_argument("The captured passage exceeds the MIDI timing range.");
    const auto total = std::max(1, static_cast<int>(length));

    struct TrackEvent { int tick; std::uint32_t message; };
    struct Note { std::int64_t start = 0; int velocity = 0; std::size_t slot = 0; };
    std::array<std::vector<TrackEvent>, orbitalSlots> tracks;
    std::array<std::array<Note, 128>, 16> active{};
    constexpr int pressure = 120; // One channel-pressure value alongside the 120 ordinary CCs.
    std::array<std::array<std::uint32_t, pressure + 1>, 16> priorControllers{};
    std::array<bool, 16> swelling{};
    Bytes conductor;
    trackName(conductor, "Atomsphere capture");
    delta(conductor, 0);
    tempoEvent(conductor, tempo);
    delta(conductor, 0);
    meterEvent(conductor, CaptureEvent { 0, 0, meter }.data1(), CaptureEvent { 0, 0, meter }.data2());
    int lastConductor = 0;

    const auto closeNote = [&](int channel, int pitch, std::int64_t end)
    {
        auto& note = active[channel][pitch];
        const auto start = std::max(firstTick, note.start);
        if (note.velocity > 0 && end > start)
        {
            tracks[note.slot].push_back({ static_cast<int>(start - firstTick),
                captureMessage(0x90 | channel, pitch, note.velocity) });
            tracks[note.slot].push_back({ static_cast<int>(end - firstTick),
                captureMessage(0x80 | channel, pitch, 0) });
        }
        note.velocity = 0;
    };
    const auto closeAll = [&](std::int64_t end)
    {
        for (int channel = 0; channel < 16; ++channel)
        {
            for (int pitch = 0; pitch < 128; ++pitch)
                closeNote(channel, pitch, end);
            auto& message = priorControllers[channel][pressure];
            const CaptureEvent last { 0, 0, message };
            if (end >= firstTick && last.data1() > 0)
                tracks[last.slot()].push_back({ static_cast<int>(end - firstTick), captureMessage(0xd0 | channel) });
            message = 0;
            if (swelling[channel])
            {
                const CaptureEvent swell { 0, 0, priorControllers[channel][11] };
                if (end >= firstTick)
                    tracks[swell.slot()].push_back({ static_cast<int>(end - firstTick), captureMessage(0xb0 | channel, 11, 127) });
                priorControllers[channel][11] = 0;
                swelling[channel] = false;
            }
        }
    };
    bool initialControllersAdded = false;
    const auto addInitialControllers = [&]
    {
        if (!initialControllersAdded)
        {
            for (const auto& controllers : priorControllers)
                for (const auto message : controllers)
                    if (message != 0)
                        tracks[CaptureEvent { 0, 0, message }.slot()].push_back({ 0, message });
            initialControllersAdded = true;
        }
    };
    for (auto event : snapshot.events)
    {
        const auto status = event.status();
        const int channel = status & 15;
        if ((status & 0xf0) == 0xb0 && event.data1() == 11 && event.slot() < orbitalSlots)
        {
            const bool swell = (event.message & captureSwellFlag) != 0;
            event.message &= ~captureSwellFlag;
            swelling[channel] = swell && event.data2() < 127;
        }
        const auto tick = std::min(event.tick, snapshot.endTick);
        if (tick >= firstTick)
            addInitialControllers();

        if (status == captureTempo || status == captureMeter)
        {
            if (tick < firstTick)
                continue;
            const int at = static_cast<int>(tick - firstTick);
            if (status == captureTempo && event.tempo() > 0 && event.tempo() != tempo)
            {
                delta(conductor, at - lastConductor);
                tempoEvent(conductor, event.tempo());
                tempo = event.tempo();
                lastConductor = at;
            }
            else if (status == captureMeter && meter != event.message)
            {
                delta(conductor, at - lastConductor);
                meterEvent(conductor, event.data1(), event.data2());
                meter = event.message;
                lastConductor = at;
            }
        }
        else if (status == captureReset)
        {
            closeAll(tick);
        }
        else if (status == captureMarker && tick >= firstTick)
        {
            const int at = static_cast<int>(tick - firstTick);
            constexpr std::string_view name = "Conductor marker";
            delta(conductor, at - lastConductor);
            conductor.insert(conductor.end(), { 0xff, 0x06, static_cast<std::uint8_t>(name.size()) });
            conductor.insert(conductor.end(), name.begin(), name.end());
            lastConductor = at;
        }
        else if (event.slot() < orbitalSlots && event.data1() < 128 && event.data2() < 128)
        {
            if ((status & 0xf0) == 0x80 || (status & 0xf0) == 0x90)
            {
                closeNote(channel, event.data1(), tick);
                if ((status & 0xf0) == 0x90 && event.data2() > 0)
                    active[channel][event.data1()] = { tick, event.data2(), event.slot() };
            }
            else if (((status & 0xf0) == 0xb0 && event.data1() < 120) || (status & 0xf0) == 0xd0)
            {
                priorControllers[channel][(status & 0xf0) == 0xd0 ? pressure : event.data1()] = event.message;
                if (tick >= firstTick)
                    tracks[event.slot()].push_back({ static_cast<int>(tick - firstTick), event.message });
            }
        }
    }
    addInitialControllers();
    closeAll(snapshot.endTick);

    const auto used = std::ranges::count_if(tracks, [](const auto& track) { return !track.empty(); });
    if (used == 0)
        throw std::invalid_argument("There are no MIDI notes or controllers in this capture window.");
    endTrack(conductor, total - lastConductor);
    auto file = fileHeader(static_cast<int>(1 + used));
    chunk(file, "MTrk", conductor);
    for (std::size_t slot = 0; slot < tracks.size(); ++slot)
    {
        auto& notes = tracks[slot];
        if (notes.empty())
            continue;
        std::ranges::stable_sort(notes, [](const auto& a, const auto& b) {
            if (a.tick != b.tick) return a.tick < b.tick;
            return (a.message & 0xf0) != 0x90 && (b.message & 0xf0) == 0x90;
        });
        Bytes track;
        trackName(track, "Orbital " + std::to_string(slot + 1));
        int lastTick = 0;
        for (const auto& item : notes)
        {
            delta(track, item.tick - lastTick);
            const CaptureEvent event { 0, 0, item.message };
            track.insert(track.end(), { event.status(), event.data1() });
            if ((event.status() & 0xf0) != 0xd0)
                track.push_back(event.data2());
            lastTick = item.tick;
        }
        endTrack(track, total - lastTick);
        chunk(file, "MTrk", track);
    }
    return file;
}
}
