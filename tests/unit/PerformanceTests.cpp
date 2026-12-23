#include "core/Genesis.h"
#include "core/ChordGuide.h"
#include "core/Expression.h"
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

void testExpression()
{
    LayerScore score{};
    score.notes = { { 0, 480, 60, 70 }, { 480, 720, 67, 70 }, { 720, 960, 62, 70 } };
    constexpr Expression full { 100, 100, 100, 100, 100 };
    const auto middle = noteFeel(score, 1, Layer::motif, full);
    check(middle.trim > 0 && middle.trim + middle.delay < 240 && middle.velocity > 0, "Motif needs shape and space.");
    check(noteFeel(score, 2, Layer::motif, full).trim == 0, "Motif ending clipped.");
    check(noteFeel(score, 1, Layer::bass, full).delay == 0, "Bass anchor shifted.");
    check(noteFeel(score, 1, Layer::drums, full).velocity == 0, "Drum velocity altered.");
    check(expressionVolume(0, Layer::motif, 100) == 67 && expressionVolume(ticksPerBar, Layer::motif, 100) == 127,
          "Swell outside its range.");
    const PressureVoice voice { 100, 300, 88 };
    check(voice.value(100, 60) == 0 && voice.value(200, 60) == 60 && voice.value(300, 60) == 0,
          "Pressure must return to zero.");
}

void testDrumExpression()
{
    const auto hits = indexNotes({ { 0, 54, drumKick, 80 }, { 120, 158, drumHat, 41 },
                                   { 480, 518, drumSnare, 70 }, { 518, 524, drumSnare, 32 } });
    constexpr DrumExpression early { 100, 0, -100, 0, 0 };
    constexpr DrumExpression late { 100, 0, 100, 0, 0 };
    check(drumFeel(hits, 0, late).delay == 0 && drumFeel(hits, 0, late).velocity > 0, "Kick lost its anchor.");
    check(drumFeel(hits, 2, early).delay < 0 && drumFeel(hits, 2, late).delay > 0, "Feel direction.");
    check(drumFeel(hits, 3, early).delay == 0 && drumFeel(hits, 3, late).velocity < 0, "Overlapping ghost stroke.");
    constexpr DrumExpression finesse { 0, 0, 0, 0, 100 };
    check(drumFeel(hits, 1, finesse).velocity < 0 && drumFeel(hits, 2, finesse).velocity == 0, "Finesse voice selection.");
    check(naturalDrums(DrumGroove::dubAmbient).feel > 0 && naturalDrums(DrumGroove::progressive).feel < 0,
          "Grooves lost their distinctive feel.");
    for (int i = 0; i < drumGrooveCount; ++i)
    {
        const auto groove = static_cast<DrumGroove>(i);
        const auto score = composeDrumGroove(ensemblePresets().front(), 64 * ticksPerBar, groove);
        bool moved = false, shaped = false;
        for (std::size_t index = 0; index < score.notes.size(); ++index)
        {
            const auto& n = score.notes[index];
            const auto dry = drumFeel(score, index, {});
            check(dry.delay == 0 && dry.velocity == 0, "Zeroed drum expression changed the groove.");
            const auto feel = drumFeel(score, index, naturalDrums(groove));
            moved |= feel.delay != 0;
            shaped |= feel.velocity != 0;
            for (const auto amount : { early, late, naturalDrums(groove) })
            {
                const auto offset = drumFeel(score, index, amount).delay;
                check(std::abs(offset) <= maxExpressionDelay && n.start + offset < n.end
                      && (n.start + offset) / ticksPerBar == n.start / ticksPerBar
                      && (n.pitch != drumKick || !offset), "Unsafe drum timing.");
            }
        }
        check(moved && shaped, "Natural left a groove unchanged.");
    }
}

void testCapture()
{
    CaptureHistory history(4);
    check(history.availableMicros() == 0, "Empty history has a duration.");
    for (int i = 0; i < 7; ++i)
        history.push({ i, i * 1000, captureMessage(0xb0, 74, i) });
    history.publish(7, 7000);
    check(history.availableMicros() == 4000, "Available duration included overwritten playback.");
    const auto retained = history.snapshot();
    CaptureHistory::Reader reader;
    history.refresh(reader, 3);
    check(reader.view.events.size() == 3 && reader.view.events.front().tick == 4, "Wrong first display window.");
    const auto* allocation = reader.view.events.data();
    history.publish(8, 8000);
    check(history.availableMicros() == 5000, "Duration did not advance during a rest.");
    history.refresh(reader, 3);
    check(reader.view.endMicros == 8000 && reader.view.events.data() == allocation, "Playhead-only change recopied history.");
    history.push({ 8, 8000, captureReset });
    check(history.availableMicros() < 0, "Unpublished overwrite returned a stale duration.");
    history.publish(9, 9000);
    history.refresh(reader, 3);
    check(reader.view.events.front().tick == 5 && reader.view.events.back().status() == captureReset
          && reader.view.events.data() == allocation, "Display lost events on wrap.");
    history.refresh(reader, 4);
    check(reader.view.events.size() == 4 && reader.view.events.front().tick == 4, "Display did not recover a larger window.");
    for (int i = 9; i <= 14; ++i)
        history.push({ i, i * 1000, captureReset });
    history.publish(15, 15000);
    history.refresh(reader, 3);
    check(reader.view.events.front().tick == 12 && reader.view.events.back().tick == 14, "Display retained a stale prefix.");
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
    add(25, captureMessage(0xd1, 16, 0, 0));
    add(40, captureMessage(0xd1, 42, 0, 0));
    add(40, captureMessage(0xb1, 11, 73, 0));
    add(60, captureMessage(0x81, 48, 0, 0));
    add(100, captureTempo | (500'000u << 8));
    add(100, captureMessage(captureMeter, 5, 2));
    add(170, captureMarker);
    add(200, captureMessage(0x94, 84, 60, 8));
    add(201, captureMessage(0xb4, 11, 109, 8) | captureSwellFlag);
    take.endTick = at(330);
    take.endMicros = 330'000'000;
    const auto encoded = encodeCapturedMidi(take, 5);
    check(encoded.at(9) == 1 && encoded.at(11) == 3, "Expected a conductor track and two occupied Orbital tracks.");
    check(hasBytes(encoded, { 0x00, 0xb1, 11, 32, 0x00, 0xd1, 16, 0x00, 0x91, 48, 55 }), "Capture lost boundary controller or held-note state.");
    check(hasBytes(encoded, { 0xd1, 42, 0, 0xb1, 11, 73 }) && hasBytes(encoded, { 0xd1, 0, 0, 0xff, 0x2f }),
          "Aftertouch must use two bytes and finish at zero.");
    check(hasBytes(encoded, { 0xb1, 11, 73 }) && hasBytes(encoded, { 0x81, 48, 0 }), "Capture lost emitted controller or note-off.");
    check(hasBytes(encoded, { 0x94, 84, 60 }) && hasBytes(encoded, { 0x84, 84, 0 }), "Export did not close the final held note.");
    check(hasBytes(encoded, { 'O', 'r', 'b', 'i', 't', 'a', 'l', ' ', '9' }), "Capture lost the ninth Orbital.");
    check(hasBytes(encoded, { 0xb4, 11, 109 }) && hasBytes(encoded, { 0xb4, 11, 127 }) && !hasBytes(encoded, { 0xb1, 11, 127 }),
          "Only generated CC11 swells should reset at the end of a clip.");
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

void testChordGuide()
{
    const auto score = compose(ensemblePresets()[0].harmony);
    check(score.chords.size() >= 3, "Need three chords for the guide test.");
    const auto& spans = score.chords;
    const auto at = [&](double tick) { return chordGuideAt(spans, score.totalTicks, tick); };
    const int change = spans[1].startBar * ticksPerBar;
    const auto countdown = at(change - 1);
    check(countdown.beatInBar == beatsPerBar && countdown.steps[0].beats == 1
          && countdown.steps[1].chord == displayChord(spans[1].chord)
          && countdown.steps[2].chord == displayChord(spans[2].chord), "Wrong chord change countdown.");
    const auto next = at(change);
    check(next.beatInBar == 1 && next.steps[0].chord == countdown.steps[1].chord
          && next.steps[0].beats == beatsPerBar * spans[1].bars, "Chord guide missed a downbeat.");
    const auto end = at(score.totalTicks - 0.1);
    check(end.steps[1].chord == at(0).steps[0].chord && at(score.totalTicks) == at(0), "Endless did not wrap.");
    const auto last = chordGuideAt(spans, score.totalTicks, change - 120.25, 120.25);
    check(last.steps[0].beats == 1 && !last.steps[1].chord && !last.steps[2].chord, "Preview leaked past Journey end.");
    const auto partial = chordGuideAt(spans, score.totalTicks, change - 10, ticksPerBeat * 2 + 10);
    check(partial.steps[1].beats == 2 && !partial.steps[2].chord, "Last chord duration was not clipped.");
    check(at(-1) == ChordGuide{} && chordGuideAt({}, 0, 0) == ChordGuide{}, "Guide gave a stale count-in chord.");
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
        testExpression();
        testDrumExpression();
        testCapture();
        testPerformanceNoteSpans();
        testGenesis();
        testJourney();
        testChordGuide();
        std::cout << "PASS: beat-synced CC, capture wrap and clipping, tempo and meter, Genesis and Journey.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
