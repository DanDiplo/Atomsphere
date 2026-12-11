#include "core/Genesis.h"
#include "core/Journey.h"
#include "core/MidiFile.h"
#include "core/Modulation.h"
#include "core/PerformanceNotes.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace atomsphere;

void check(bool condition, std::string_view message)
{
    if (!condition)
        throw std::runtime_error(std::string(message));
}

bool hasBytes(const std::vector<std::uint8_t>& file, std::initializer_list<std::uint8_t> bytes)
{
    return std::search(file.begin(), file.end(), bytes.begin(), bytes.end()) != file.end();
}

void testCapture()
{
    CaptureHistory history(4);
    for (int i = 0; i < 7; ++i)
        history.push({ i, i * 1000, captureMessage(0xb0, 74, i) });
    history.publish(7, 7000);
    const auto retained = history.snapshot();
    check(retained.truncated && retained.events.size() == 4 && retained.events.front().tick == 3
          && retained.endMicros == 7000, "The capture ring kept an invalid prefix after wrapping.");

    CaptureSnapshot take;
    const auto at = [](int seconds) {
        return std::int64_t { std::min(100, seconds) } * ticksPerBeat
            + std::int64_t { std::max(0, seconds - 100) } * ticksPerBeat * 2;
    };
    const auto add = [&](int seconds, std::uint32_t message) {
        take.events.push_back({ at(seconds), seconds * 1'000'000LL, message });
    };
    add(0, captureTempo | (1'000'000u << 8));
    add(0, captureMessage(captureMeter, 3, 2));
    add(1, captureMessage(0x91, 48, 55, 0));
    add(24, captureMessage(0xb1, 11, 32, 0));
    add(40, captureMessage(0xb1, 11, 73, 0));
    add(60, captureMessage(0x81, 48, 0, 0));
    add(100, captureTempo | (500'000u << 8));
    add(100, captureMessage(captureMeter, 5, 2));
    add(170, captureMarker);
    add(200, captureMessage(0x94, 84, 60, 2));
    take.endTick = at(330);
    take.endMicros = 330'000'000;
    const auto encoded = encodeCapturedMidi(take, 5);
    check(encoded.at(9) == 1 && encoded.at(11) == 3, "Expected a conductor track and two occupied Orbital tracks.");
    check(hasBytes(encoded, { 0x00, 0xb1, 11, 32, 0x00, 0x91, 48, 55 }), "Capture lost boundary controller or held-note state.");
    check(hasBytes(encoded, { 0xb1, 11, 73 }) && hasBytes(encoded, { 0x81, 48, 0 }), "Capture lost emitted controller or note-off.");
    check(hasBytes(encoded, { 0x94, 84, 60 }) && hasBytes(encoded, { 0x84, 84, 0 }), "Export did not close the final held note.");
    check(hasBytes(encoded, { 0xff, 0x51, 3, 0x0f, 0x42, 0x40 })
       && hasBytes(encoded, { 0xff, 0x51, 3, 0x07, 0xa1, 0x20 }), "Capture lost the tempo change.");
    check(hasBytes(encoded, { 0xff, 0x58, 4, 3, 2, 24, 8 })
       && hasBytes(encoded, { 0xff, 0x58, 4, 5, 2, 24, 8 }), "Capture lost the meter change.");
    check(hasBytes(encoded, { 0xff, 0x06, 16, 'C', 'o', 'n', 'd', 'u', 'c', 't', 'o', 'r' }),
          "Capture export lost the Conductor marker.");
}

void testPerformanceNoteSpans()
{
    const std::array events {
        CaptureEvent { 0, 1, captureMessage(0x90, 60, 72, 0) },
        CaptureEvent { 0, 2, captureMessage(0x91, 60, 61, 1) },
        CaptureEvent { 0, 3, captureMessage(0x92, 60, 70, 2) },
        CaptureEvent { 0, 4, captureMessage(0x82, 60, 0, 2) },
        CaptureEvent { 0, 5, captureMessage(0xb0, 60, 0, 0) },
        CaptureEvent { 0, 7, captureMessage(0x90, 60, 0, 0) },
        CaptureEvent { 0, 8, captureReset },
        CaptureEvent { 0, 9, captureMessage(0x96, 42, 80, 6) },
        CaptureEvent { 0, 13, captureMessage(0x86, 42, 0, 6) }
    };
    std::vector<CapturedNote> visible;
    collectPerformanceNotes(events, 6, 12, visible);
    check(visible.size() == 3, "The field lost a note crossing the window or retained an expired one.");
    check(visible[0].start == 1 && visible[0].end == 7 && !visible[0].held,
          "The field did not pair the note with its zero-velocity release.");
    check(visible[1].slot == 1 && visible[1].end == 8 && !visible[1].held,
          "The field conflated channels sharing the same pitch or missed a capture reset.");
    check(visible[2].slot == 6 && visible[2].pitch == 42 && visible[2].velocity == 80
          && visible[2].end == 12 && visible[2].held, "The field did not extend a held note to the live edge.");
    collectPerformanceNotes(events, 10, 14, visible);
    check(visible.size() == 1 && visible[0].end == 13 && !visible[0].held, "Released notes kept extending.");
}

void testGenesis()
{
    GenesisSettings settings;
    settings.preset = 2;
    settings.controls = { 81, 30, 76 };
    settings.slots[0] = { Layer::foundation, true, true, 2, 93, 7 };
    settings.slots[1] = { Layer::pulse, true, false, 0, 100, 0 };
    const auto first = generateUniverse(settings, 5150);
    const auto again = generateUniverse(settings, 5150);
    check(first.slots == again.slots, "Genesis changed for the same seed.");
    check(first.slots[0] == settings.slots[0] && first.slots[1] != settings.slots[1],
          "Genesis did not preserve a locked slot or update the unlocked slot.");
    check(first.preset == settings.preset && first.controls.energy == settings.controls.energy
          && first.controls.space == settings.controls.space && first.controls.evolution == settings.controls.evolution,
          "Genesis disturbed shared harmony or macros with a locked slot.");
    settings.slots[0].locked = false;
    const auto unlocked = generateUniverse(settings, 5150);
    check(unlocked.slots[1] == first.slots[1], "Unlocking one slot shifted another slot's random stream.");
    check(generateUniverse(settings, 84291).preset == settings.preset,
          "Genesis switched Minor Stillness with the default seed and no locked Orbitals.");
}

void testJourney()
{
    check(journeyPhase(0.0) == JourneyPhase::opening && journeyPhase(0.5) == JourneyPhase::expansion
          && journeyPhase(0.95) == JourneyPhase::dissolution, "Journey phase transitions are incorrect.");
    int seedDifferences = 0;
    for (const double duration : { 60.0, 600.0 })
    {
        const auto tail = journeyTailStart(duration);
        const auto first = journeyReleaseTime(duration, Layer::foundation, 0);
        const auto last = journeyReleaseTime(duration, Layer::foundation, 3);
        const auto drone = journeyReleaseTime(duration, Layer::drone, 0);
        check(tail < first && first < last && last < drone && drone < duration,
              "Foundation and Drone release times did not leave space before the Journey end.");
    }
    for (std::uint32_t key = 0; key < 256; ++key)
    {
        const auto opening = journeyNote(Layer::motif, 3, 17, key, 0.05, false);
        const auto middle = journeyNote(Layer::motif, 3, 17, key, 0.54, false);
        const auto ending = journeyNote(Layer::motif, 3, 17, key, 0.99, false);
        const auto locked = journeyNote(Layer::motif, 3, 17, key, 0.05, true);
        check(!opening.play && middle.play && !ending.play && middle.velocityTrim > ending.velocityTrim,
              "The Journey did not shape the motif around the expanded middle.");
        check(locked.play && locked.velocityTrim == 0, "Journey changed a locked Orbital.");
        check(!journeyNote(Layer::foundation, 0, 17, key, 1.0, true).play, "Locked Orbital played past the end.");
        check(!journeyNote(Layer::drums, 7, 17, key, 0.05, false).play
           && journeyNote(Layer::drums, 7, 17, key, 0.54, false).play
           && !journeyNote(Layer::drums, 7, 17, key, 0.98, false).play,
              "Drums did not follow the opening, expansion and dissolution.");
        const auto entering = journeyNote(Layer::particles, 2, 17, key, 0.20, false);
        check(entering.play == journeyNote(Layer::particles, 2, 17, key, 0.20, false).play,
              "Journey changed with the same seed.");
        seedDifferences += entering.play != journeyNote(Layer::particles, 2, 18, key, 0.20, false).play;
    }
    check(seedDifferences > 0, "The Journey seed did not affect the developing texture.");
}
}

int main()
{
    try
    {
        check(modulationValue(0, 4, 32, 96) == 32
           && modulationValue(480, 4, 32, 96) == 64
           && modulationValue(960, 4, 32, 96) == 96
           && modulationValue(1920, 4, 32, 96) == 32, "Modulation does not follow the requested beat period.");
        using Shape = ModulationShape;
        check(modulationValue(60, 1, 0, 100, Shape::sine) == 15
           && modulationValue(240, 1, 0, 100, Shape::sine) == 100
           && modulationValue(480, 1, 0, 100, Shape::sine) == 0, "Sine modulation lost its curve or endpoints.");
        check(modulationValue(239, 1, 32, 96, Shape::square) == 32
           && modulationValue(240, 1, 32, 96, Shape::square) == 96
           && modulationValue(-1, 1, 32, 96, Shape::square) == 96
           && modulationValue(480, 1, 32, 96, Shape::square) == 32, "Square modulation missed an edge.");
        for (int beats = 1; beats <= 128; ++beats)
        {
            const int period = modulationPeriodTicks(beats);
            const int interval = modulationInterval(beats, Shape::risingSaw);
            check(period % interval == 0 && period / interval >= 16, "A fast ramp was undersampled.");
            check(modulationValue(0, beats, 32, 96, Shape::risingSaw) == 32
               && modulationValue(period - interval, beats, 32, 96, Shape::risingSaw) == 96
               && modulationValue(period, beats, 32, 96, Shape::risingSaw) == 32
               && modulationValue(0, beats, 32, 96, Shape::fallingSaw) == 96
               && modulationValue(period - interval, beats, 32, 96, Shape::fallingSaw) == 32,
                  "A saw ramp missed its endpoint or reset.");
        }
        testCapture();
        testPerformanceNoteSpans();
        testGenesis();
        testJourney();
        std::cout << "PASS: beat-synced CC, capture wrap and clipping, tempo and meter, Genesis and Journey.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
