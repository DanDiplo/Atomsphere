#include "core/Harmony.h"
#include "core/MidiFile.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace atomsphere;

void check(bool condition, std::string_view message)
{
    if (!condition)
        throw std::runtime_error(std::string(message));
}

template <typename Action>
void checkRejected(Action action)
{
    try { action(); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected an invalid argument to be rejected.");
}

bool hasNote(const Voicing& voicing, int pitch)
{
    return std::ranges::find(voicing.notes(), pitch) != voicing.notes().end();
}

void checkComposition(const Composition& composition, const HarmonySettings& settings)
{
    const auto scale = scalePitchClasses(settings.root, settings.scale);
    check(!composition.chords.empty(), "No chords were generated.");
    int nextBar = 0;
    const Voicing* previous = nullptr;
    for (const auto& span : composition.chords)
    {
        check(span.startBar == nextBar && span.bars > 0, "Chord spans do not cover consecutive bars.");
        nextBar += span.bars;
        const auto notes = span.voicing.notes();
        check(span.voicing.size == settings.voices, "A chord has the wrong number of voices.");
        check(std::ranges::is_sorted(notes) && std::ranges::adjacent_find(notes) == notes.end(),
              "Voicing pitches must be ordered and distinct.");
        check(notes.front() >= settings.low && notes.back() <= settings.high, "A voicing is out of range.");
        check(!settings.pedalPoint || notes.front() % 12 == settings.root, "The pedal tonic was lost.");
        for (const int pitch : notes)
        {
            check(containsPitch(span.chord.pitchClasses, pitch), "A note is outside its chord.");
            check(!settings.strictScale || containsPitch(scale, pitch), "A strict-scale note is out of scale.");
        }
        if (previous)
        {
            check(measureVoiceMotion(*previous, span.voicing).largestLeap <= 12, "A voice jumped more than an octave.");
            const int boundary = span.startBar * ticksPerBeat * beatsPerBar;
            for (const int pitch : previous->notes())
            {
                if (!hasNote(span.voicing, pitch))
                    continue;
                check(std::ranges::none_of(composition.events, [&](const auto event) {
                    return event.pitch == pitch && event.tick >= boundary && event.tick <= boundary + ticksPerBeat / 4;
                }), "A common tone was cut off or retriggered at a chord boundary.");
            }
        }
        previous = &span.voicing;
    }
    check(nextBar == settings.bars, "Unexpected composition duration.");
    check(composition.totalTicks == settings.bars * ticksPerBeat * beatsPerBar, "Incorrect MIDI length.");

    std::array<int, 128> starts;
    starts.fill(-1);
    int lastTick = 0;
    for (const auto event : composition.events)
    {
        check(event.tick >= lastTick && event.tick <= composition.totalTicks, "MIDI events are out of order.");
        check(event.pitch >= settings.low && event.pitch <= settings.high, "MIDI note is out of range.");
        check(event.velocity >= 0 && event.velocity <= 127, "Invalid MIDI velocity.");
        if (event.velocity > 0)
        {
            check(starts[event.pitch] == -1, "Found a note-on before the previous note released.");
            starts[event.pitch] = event.tick;
        }
        else
        {
            check(starts[event.pitch] >= 0 && starts[event.pitch] < event.tick, "Invalid note-off.");
            starts[event.pitch] = -1;
        }
        lastTick = event.tick;
    }
    check(lastTick == composition.totalTicks, "The last chord did not end with the composition.");
    check(std::ranges::all_of(starts, [](int onset) { return onset == -1; }), "Found a stuck note.");
}

void testScales()
{
    constexpr std::array expectedMasks {
        0xab5, 0x5ad, 0x6ad, 0x5ab, 0xad5, 0x6b5, 0x56b,
        0x295, 0x4a9, 0x9ad, 0xaad, 0x555, 0xfff
    };
    check(scales().size() == expectedMasks.size(), "Unexpected mode count.");
    for (int root = 0; root < 12; ++root)
    {
        for (std::size_t index = 0; index < scales().size(); ++index)
        {
            const auto pitchClasses = scalePitchClasses(root, scales()[index]);
            for (int interval = 0; interval < 12; ++interval)
            {
                const bool expected = (expectedMasks[index] & (1 << interval)) != 0;
                check(containsPitch(pitchClasses, 60 + root + interval) == expected, "Incorrect scale transposition.");
            }
            HarmonySettings settings;
            settings.root = root;
            settings.scale = scales()[index];
            settings.bars = 24;
            settings.seed += static_cast<std::uint32_t>(root * scales().size() + index);
            checkComposition(compose(settings), settings);
        }
    }
}

void testVoiceLeading()
{
    const Voicing before { { 48, 55, 60, 64 }, 4 };
    const Voicing after { { 48, 55, 62, 65 }, 4 };
    const auto motion = measureVoiceMotion(before, after);
    check(motion.retained == 2 && motion.semitones == 3 && motion.largestLeap == 2, "Incorrect voice motion.");

    HarmonySettings settings;
    settings.bars = 480; // Exactly 30 minutes at the default tempo.
    const auto take = compose(settings);
    const auto repeat = compose(settings);
    checkComposition(take, settings);
    check(take.chords == repeat.chords && take.events == repeat.events, "A repeated seed changed the performance.");
    const auto midi = encodeMidi(take, settings.bpm);
    constexpr std::array<std::uint8_t, 14> header { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 1, 224 };
    check(std::ranges::equal(header, std::span(midi).first(header.size())), "Incorrect format 1 MIDI header.");
    check(midi == encodeMidi(repeat, settings.bpm), "The MIDI export is nondeterministic.");
    ++settings.seed;
    check(take.chords != compose(settings).chords, "Changing the seed did not change the progression.");

    int retained = 0;
    int semitones = 0;
    for (std::size_t i = 1; i < take.chords.size(); ++i)
    {
        const auto transition = measureVoiceMotion(take.chords[i - 1].voicing, take.chords[i].voicing);
        retained += transition.retained;
        semitones += transition.semitones;
    }
    const auto transitions = static_cast<int>(take.chords.size()) - 1;
    check(transitions > 20 && retained >= transitions, "The reference sequence did not retain enough common tones.");
    check(semitones <= 3 * settings.voices * transitions, "The reference sequence moved more than three semitones per voice per change.");
}

void testCycles()
{
    for (const auto& preset : ensemblePresets())
    {
        auto settings = preset.harmony;
        settings.bars = 240;
        const auto free = compose(settings);
        settings.cycleBand = 3;
        check(compose(settings).events == free.events, "Evolution changed Free harmony.");
        for (const auto mode : { HarmonicCycle::two, HarmonicCycle::four, HarmonicCycle::eight, HarmonicCycle::automatic })
        {
            settings.cycle = mode;
            settings.harmonicArc = false;
            settings.bars = 240;
            for (int band = 0; band < 4; ++band)
            {
                settings.cycleBand = band;
                const auto score = compose(settings);
                checkComposition(score, settings);
                const auto& spans = score.chords;
                check(spans.size() == 60 && spans == compose(settings).chords, "Cycle timing or seed changed.");
                if (mode == HarmonicCycle::automatic)
                    continue;
                const int size = 1 << static_cast<int>(mode);
                for (int i = size; i < static_cast<int>(spans.size()); ++i)
                {
                    const int pass = i / size;
                    const int period = 5 - band;
                    const bool change = band && pass % period == 0
                        && i % size == size - 1 - (pass / period - 1) % (size - 1);
                    check((spans[i].chord != spans[i - size].chord) == change, "Cycle changed the wrong chord.");
                    check((spans[i].voicing != spans[i - size].voicing) == change, "Unexpected cycle voicing change.");
                }
            }
            settings.harmonicArc = true;
            const auto arc = compose(settings);
            checkComposition(arc, settings);
            const auto start = std::ranges::find(arc.chords, 156, &ChordSpan::startBar);
            check(start != arc.chords.end() && start->chord == arc.chords.front().chord
                  && arc.chords.back().chord == arc.chords.front().chord, "Cycle lost the Journey return.");
            for (int bars : { 1, 2, 7, 15, 33, 513 })
            {
                settings.bars = bars;
                checkComposition(compose(settings), settings);
            }
        }
    }
}

void testHarmonicArc()
{
    int middle = 0, edges = 0, revoiced = 0;
    for (const auto& preset : ensemblePresets())
    {
        auto settings = preset.harmony;
        settings.bars = 240;
        const auto classic = compose(settings);
        settings.harmonicArc = true;
        const auto arc = compose(settings);
        checkComposition(arc, settings);
        check(arc.chords != classic.chords && arc.events == compose(settings).events, "Arc must be distinct and repeatable.");
        const auto& spans = arc.chords;
        const auto returnAt = std::ranges::find(spans, 156, &ChordSpan::startBar);
        check(spans.end() - returnAt >= 3, "Missing harmonic reprise.");
        for (int i = 0; i < 3; ++i)
        {
            check(returnAt[i].chord == spans[i].chord, "The opening progression did not return.");
            revoiced += returnAt[i].voicing != spans[i].voicing;
        }
        check(spans.front().chord.root == settings.root && spans.back().chord == spans.front().chord,
              "Journey did not return to the opening harmony.");
        for (int bar = 0; bar < 36; ++bar)
        {
            const auto tension = [&](int b) {
                return std::prev(std::ranges::upper_bound(spans, b, {}, &ChordSpan::startBar))->chord.tension;
            };
            edges += tension(bar) + tension(204 + bar);
            middle += 2 * tension(100 + bar);
        }
        for (int bars : { 1, 4, 16, 31, 513 })
        {
            settings.bars = bars;
            checkComposition(compose(settings), settings);
        }
    }
    check(middle > edges && revoiced > 0, "The arc lacked harmonic contrast or fresh voicings.");
    std::cout << "Revoiced " << revoiced << " of 24 recalled chords. Mean tension, middle and edges: "
              << middle / 576.0 << " / " << edges / 576.0 << '\n';
}

void testSettingsAndExportValidation()
{
    HarmonySettings settings;
    settings.bars = 34;
    settings.chordBars = 2;
    settings.low = 45;
    settings.high = 76;
    settings.voices = 5;
    settings.pedalPoint = true;
    const auto pedal = compose(settings);
    checkComposition(pedal, settings);
    check(std::ranges::all_of(pedal.chords, [](const auto& chord) { return chord.bars % 2 == 0; }),
          "A fixed chord rhythm changed away from the configured boundary.");

    settings.high = std::numeric_limits<int>::min();
    checkRejected([&] { compose(settings); });
    settings = {};
    settings.high = settings.low + 3;
    settings.voices = 5;
    checkRejected([&] { compose(settings); });

    auto incomplete = pedal;
    incomplete.events.pop_back();
    checkRejected([&] { encodeMidi(incomplete, settings.bpm); });
}
}

int main()
{
    try
    {
        testScales();
        testVoiceLeading();
        testCycles();
        testHarmonicArc();
        testSettingsAndExportValidation();
        std::cout << "PASS: all 156 key/scale pairs, deterministic 30-minute MIDI, "
                     "voice-leading continuity, fixed rhythm, pedal point, and invalid inputs.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
