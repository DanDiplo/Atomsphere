#include "core/Harmony.h"
#include "core/JourneyForm.h"
#include "core/Random.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <stdexcept>

namespace atomsphere
{
namespace
{
constexpr int pitchClassCount = 12;
constexpr PitchClasses allPitchClasses = 0x0fff;

constexpr PitchClasses bit(int pitch)
{
    return static_cast<PitchClasses>(1u << (pitch % pitchClassCount));
}

constexpr PitchClasses mask(std::initializer_list<int> pitches)
{
    PitchClasses result = 0;
    for (int pitch : pitches)
        result |= bit(pitch);
    return result;
}

constexpr PitchClasses transpose(PitchClasses pitches, int semitones)
{
    return static_cast<PitchClasses>(((pitches << semitones) | (pitches >> (12 - semitones))) & allPitchClasses);
}

constexpr std::array scaleDefinitions {
    Scale { "major",            mask({ 0, 2, 4, 5, 7, 9, 11 }) },
    Scale { "natural-minor",    mask({ 0, 2, 3, 5, 7, 8, 10 }) },
    Scale { "dorian",           mask({ 0, 2, 3, 5, 7, 9, 10 }) },
    Scale { "phrygian",         mask({ 0, 1, 3, 5, 7, 8, 10 }) },
    Scale { "lydian",           mask({ 0, 2, 4, 6, 7, 9, 11 }) },
    Scale { "mixolydian",       mask({ 0, 2, 4, 5, 7, 9, 10 }) },
    Scale { "locrian",          mask({ 0, 1, 3, 5, 6, 8, 10 }) },
    Scale { "major-pentatonic", mask({ 0, 2, 4, 7, 9 }) },
    Scale { "minor-pentatonic", mask({ 0, 3, 5, 7, 10 }) },
    Scale { "harmonic-minor",   mask({ 0, 2, 3, 5, 7, 8, 11 }) },
    Scale { "melodic-minor",    mask({ 0, 2, 3, 5, 7, 9, 11 }) },
    Scale { "whole-tone",       mask({ 0, 2, 4, 6, 8, 10 }) },
    Scale { "chromatic",        allPitchClasses },
};

struct Shape
{
    std::string_view suffix;
    PitchClasses tones;
    PitchClasses essential;
    int tension;
    int weight;
};

// Essential tones distinguish the chord when a voicing omits a fifth or an extension.
constexpr std::array shapes {
    Shape { "",       mask({ 0, 4, 7 }),            mask({ 0, 4, 7 }),     15, 65 },
    Shape { "m",      mask({ 0, 3, 7 }),            mask({ 0, 3, 7 }),     20, 65 },
    Shape { "dim",    mask({ 0, 3, 6 }),            mask({ 0, 3, 6 }),     79, 22 },
    Shape { "aug",    mask({ 0, 4, 8 }),            mask({ 0, 4, 8 }),     68, 34 },
    Shape { "sus2",   mask({ 0, 2, 7 }),            mask({ 0, 2, 7 }),     28, 60 },
    Shape { "sus4",   mask({ 0, 5, 7 }),            mask({ 0, 5, 7 }),     38, 48 },
    Shape { "6",      mask({ 0, 4, 7, 9 }),         mask({ 0, 4, 9 }),     22, 63 },
    Shape { "m6",     mask({ 0, 3, 7, 9 }),         mask({ 0, 3, 9 }),     42, 62 },
    Shape { "add9",   mask({ 0, 4, 7, 14 }),        mask({ 0, 4, 14 }),    28, 90 },
    Shape { "madd9",  mask({ 0, 3, 7, 14 }),        mask({ 0, 3, 14 }),    35, 90 },
    Shape { "maj7",   mask({ 0, 4, 7, 11 }),        mask({ 0, 4, 11 }),    34, 80 },
    Shape { "m7",     mask({ 0, 3, 7, 10 }),        mask({ 0, 3, 10 }),    29, 86 },
    Shape { "7",      mask({ 0, 4, 7, 10 }),        mask({ 0, 4, 10 }),    52, 46 },
    Shape { "m7b5",   mask({ 0, 3, 6, 10 }),        mask({ 0, 3, 6, 10 }), 63, 32 },
    Shape { "dim7",   mask({ 0, 3, 6, 9 }),         mask({ 0, 3, 6, 9 }),  92, 14 },
    Shape { "maj9",   mask({ 0, 4, 7, 11, 14 }),    mask({ 0, 4, 11, 14 }), 43, 77 },
    Shape { "m9",     mask({ 0, 3, 7, 10, 14 }),    mask({ 0, 3, 10, 14 }), 45, 83 },
    Shape { "9",      mask({ 0, 4, 7, 10, 14 }),    mask({ 0, 4, 10, 14 }), 63, 43 },
    Shape { "m11",    mask({ 0, 3, 7, 10, 14, 17 }), mask({ 0, 3, 10, 17 }), 53, 73 },
    Shape { "maj11",  mask({ 0, 4, 7, 11, 14, 17 }), mask({ 0, 4, 11, 17 }), 73, 38 },
    Shape { "11",     mask({ 0, 4, 7, 10, 14, 17 }), mask({ 0, 10, 17 }),   76, 37 },
    Shape { "5",      mask({ 0, 7 }),               mask({ 0, 7 }),        10, 28 },
    Shape { "quartal", mask({ 0, 5, 10, 15 }),       mask({ 0, 5, 10 }),    49, 51 },
};

struct RatedVoicing
{
    Voicing notes;
    int registerCost;
};

struct Harmony
{
    Chord chord;
    int weight;
    std::vector<RatedVoicing> voicings;
};

void validate(const HarmonySettings& settings)
{
    constexpr std::array durations { 0, 1, 2, 4, 8, 16, 32 };
    if (settings.root < 0 || settings.root > 11 || (settings.scale.intervals & ~allPitchClasses) != 0
        || !containsPitch(settings.scale.intervals, 0))
        throw std::invalid_argument("A scale must include its tonic, and the key must be a pitch class from 0 to 11.");
    if (settings.bpm < 20 || settings.bpm > 240 || settings.bars < 1 || settings.bars > maxBars)
        throw std::invalid_argument("Use 20 to 240 BPM and 1 to 14,000 bars.");
    if (std::ranges::find(durations, settings.chordBars) == durations.end())
        throw std::invalid_argument("Chord length must be variable, or 1, 2, 4, 8, 16 or 32 bars.");
    if (static_cast<std::size_t>(settings.cycle) >= cycleNames.size() || settings.cycleBand < 0 || settings.cycleBand > 3)
        throw std::invalid_argument("Invalid harmonic cycle or evolution band.");
    if (settings.voices < 3 || settings.voices > 5 || settings.low < 0 || settings.high > 127 || settings.high < settings.low
        || settings.high - settings.low + 1 < settings.voices)
        throw std::invalid_argument("Use 3 to 5 voices and a MIDI range wide enough for those voices.");
    if (settings.gravity < 0 || settings.gravity > 100 || settings.tension < 0 || settings.tension > 100
        || settings.staggerMs < 0 || settings.staggerMs > 250)
        throw std::invalid_argument("Gravity and tension must be 0 to 100, and onset stagger 0 to 250 ms.");
}

int registerCost(const Voicing& voicing, int centre, int distinct)
{
    const auto notes = voicing.notes();
    int cost = 2 * std::abs(notes.front() - (centre - 8)) + std::abs(notes.back() - (centre + 7));
    cost += 2 * std::max(0, 10 - (notes.back() - notes.front()));
    cost += 5 * (voicing.size - distinct);
    for (std::size_t i = 1; i < notes.size(); ++i)
    {
        const int gap = notes[i] - notes[i - 1];
        cost += 3 * std::max(0, gap - 10);
        cost += std::max(0, (notes[i - 1] < 55 ? 5 : 3) - gap) * 4;
    }
    return cost;
}

std::vector<RatedVoicing> makeVoicings(const HarmonySettings& settings, PitchClasses tones, PitchClasses essential)
{
    std::vector<int> pitches;
    for (int pitch = settings.low; pitch <= settings.high; ++pitch)
        if (containsPitch(tones, pitch))
            pitches.push_back(pitch);

    std::vector<RatedVoicing> result;
    Voicing voicing;
    voicing.size = settings.voices;
    const int centre = (settings.low + settings.high) / 2;
    const auto visit = [&](auto&& self, int first, int voice, PitchClasses used) -> void
    {
        const int remaining = settings.voices - voice;
        if (std::popcount(static_cast<PitchClasses>(essential & ~used)) > remaining)
            return;
        if (remaining == 0)
        {
            result.push_back({ voicing, registerCost(voicing, centre, std::popcount(used)) });
            return;
        }

        for (int index = first; index <= static_cast<int>(pitches.size()) - remaining; ++index)
        {
            const int pitch = pitches[index];
            if (voice > 0 && pitch - voicing.pitches[0] > 24)
                break;
            if (voice == 0 && settings.pedalPoint && pitch % 12 != settings.root)
                continue;
            voicing.pitches[voice] = pitch;
            self(self, index + 1, voice + 1, used | bit(pitch));
        }
    };
    visit(visit, 0, 0, 0);
    return result;
}

std::vector<Harmony> buildHarmony(const HarmonySettings& settings)
{
    const auto scale = scalePitchClasses(settings.root, settings.scale);
    std::vector<Harmony> result;
    for (int root = 0; root < 12; ++root)
    {
        if (!containsPitch(scale, root))
            continue;
        for (const auto& shape : shapes)
        {
            const auto tones = transpose(shape.tones, root);
            const int borrowed = std::popcount(static_cast<PitchClasses>(tones & ~scale));
            if (borrowed > (settings.strictScale ? 0 : 1))
                continue;
            auto voicings = makeVoicings(settings, tones, transpose(shape.essential, root));
            if (!voicings.empty())
                result.push_back({ { root, shape.suffix, tones, shape.tension + 12 * borrowed },
                                   borrowed == 0 ? shape.weight : std::max(1, shape.weight / 5),
                                   std::move(voicings) });
        }
    }
    if (result.empty())
        throw std::invalid_argument("No voicing fits this scale and range. Widen the range or reduce the voice count.");
    return result;
}

int voicingCost(const RatedVoicing& candidate, const Voicing* previous, int root)
{
    if (previous == nullptr)
        return candidate.registerCost + (candidate.notes.pitches[0] % 12 == root ? 0 : 12);
    const auto motion = measureVoiceMotion(*previous, candidate.notes);
    if (motion.largestLeap > 12)
        return std::numeric_limits<int>::max();
    return candidate.registerCost + 8 * motion.semitones + 8 * std::max(0, motion.largestLeap - 4) - 13 * motion.retained;
}

struct Choice
{
    const Harmony* harmony;
    const Voicing* voicing;
    std::uint32_t weight;
};

Choice chooseHarmony(const std::vector<Harmony>& catalogue, const std::vector<ChordSpan>& history,
                     const std::array<int, 12>& rootUses, const HarmonySettings& settings, int bar, Random& random,
                     const ChordSpan* recall, const ChordSpan* following = nullptr, const ChordSpan* replace = nullptr)
{
    const auto* previous = history.empty() ? nullptr : &history.back();
    const auto* previousVoicing = previous == nullptr ? nullptr : &previous->voicing;
    const bool startOnTonic = previous == nullptr && std::ranges::any_of(catalogue, [&](const auto& harmony) {
        return harmony.chord.root == settings.root;
    });
    const int phase = bar % 64;
    const int wave = (32 - std::abs(32 - phase)) * 3 / 4 - 12;
    const auto section = journeyPhase(static_cast<double>(bar) / settings.bars);
    constexpr std::array tensionShift { -18, -4, 22, -8, -24 };
    const int tension = std::clamp(settings.tension + (settings.harmonicArc
        ? tensionShift[static_cast<std::size_t>(section)] + wave / 2 : wave), 0, 100);
    constexpr std::array movementWeights { 78, 68, 105, 111, 112, 120, 49, 120, 111, 112, 105, 64 };
    constexpr std::array tonalWeights { 225, 56, 100, 111, 105, 122, 46, 127, 91, 102, 104, 64 };

    std::vector<Choice> choices;
    std::uint32_t total = 0;
    for (const auto& harmony : catalogue)
    {
        const auto chord = harmony.chord;
        if (startOnTonic && chord.root != settings.root)
            continue;

        if (settings.cycle != HarmonicCycle::free && !recall
            && ((previous && previous->chord == chord) || (following && following->chord == chord)
                || (replace && replace->chord == chord)
                || (previous && following && previous->chord.root == chord.root && following->chord.root == chord.root)))
            continue;

        const Voicing* best = nullptr;
        int bestCost = std::numeric_limits<int>::max();
        for (const auto& candidate : harmony.voicings)
        {
            if ((previousVoicing != nullptr && candidate.notes == *previousVoicing)
                || (replace && candidate.notes == replace->voicing))
                continue;
            int cost = voicingCost(candidate, previousVoicing, chord.root);
            if (following)
            {
                const auto motion = measureVoiceMotion(candidate.notes, following->voicing);
                if (candidate.notes == following->voicing || motion.largestLeap > 12)
                    continue;
                if (cost != std::numeric_limits<int>::max())
                    cost += 4 * motion.semitones;
            }
            if (cost != std::numeric_limits<int>::max() && recall && candidate.notes == recall->voicing)
                cost += 24; // Prefer a fresh inversion when the voice leading is comparable.
            if (cost < bestCost)
            {
                best = &candidate.notes;
                bestCost = cost;
            }
        }
        if (best == nullptr)
            continue;
        if (recall && chord == recall->chord)
            return { &harmony, best, 1 };

        const int relativeRoot = (chord.root - settings.root + 12) % 12;
        const int tonalBias = 100 + (tonalWeights[relativeRoot] - 100) * settings.gravity / 100;
        int weight = harmony.weight * tonalBias * 20 / (20 + std::abs(chord.tension - tension));
        if (settings.harmonicArc)
        {
            if (section == JourneyPhase::expansion)
            {
                if (chord.tension >= 42 && relativeRoot != 0)
                    weight *= 3;
            }
            else if (section == JourneyPhase::opening || section == JourneyPhase::dissolution)
            {
                if (relativeRoot == 0 || chord.suffix == "sus2" || chord.suffix == "sus4")
                    weight *= 2;
                if (chord.tension > 45)
                    weight /= 4;
            }
        }
        if (previous != nullptr)
        {
            const int rootMotion = (chord.root - previous->chord.root + 12) % 12;
            const auto motion = measureVoiceMotion(previous->voicing, *best);
            weight = weight * movementWeights[rootMotion] / 100;
            weight = weight * (7 + 2 * motion.retained) / (7 + motion.semitones);
            weight = weight * 9 / (9 + 2 * std::max(0, motion.largestLeap - 5));
            weight = weight * 6 / (6 + rootUses[chord.root] / 3);
            if (previous->chord == chord)
                weight /= 6;
            if (history.size() >= 2 && history[history.size() - 2].chord.root == chord.root)
                weight = weight * 3 / 4;
            if (history.size() >= 4 && history[history.size() - 4].chord.root == chord.root)
                weight = weight * 5 / 4;
            if (chord.root == settings.root && (history.size() % 4 == 0 || previous->chord.tension > 60))
                weight = weight * (100 + settings.gravity) / 100;
        }

        const auto weighted = static_cast<std::uint32_t>(std::max(1, weight));
        choices.push_back({ &harmony, best, weighted });
        total += weighted;
    }
    if (choices.empty())
        return { nullptr, nullptr, 0 };

    auto draw = random.next(total);
    for (const auto choice : choices)
    {
        if (draw < choice.weight)
            return choice;
        draw -= choice.weight;
    }
    throw std::logic_error("Harmony weights did not cover the random draw.");
}

// Write each slot once and replay its actual voicing. A substitution must
// connect to both neighbours, including the wrap back to the first chord.
void composeCycles(const HarmonySettings& settings, const std::vector<Harmony>& catalogue, Composition& score)
{
    Random random(settings.seed);
    Random form(settings.seed ^ 0x4e319bcdu);
    const bool automatic = settings.cycle == HarmonicCycle::automatic;
    int size = automatic ? 2 << form.next(3) : 1 << static_cast<int>(settings.cycle);
    const int length = settings.chordBars ? settings.chordBars : 4;
    const int reprise = static_cast<int>(settings.bars * journeyPhaseEnds[2] + 0.5);
    const int home = settings.bars - std::clamp(settings.bars / 8, 1, 24);
    std::array<int, 12> rootUses{};
    std::vector<ChordSpan> pattern, opening;
    int position = 0, passes = 0, changes = 0, mutate = -1;
    bool returning = false;
    for (int bar = 0; bar < settings.bars;)
    {
        const bool ending = settings.harmonicArc && bar >= home && !score.chords.empty();
        if (settings.harmonicArc && !returning && bar >= reprise && !score.chords.empty())
        {
            returning = true;
            if (!opening.empty())
                pattern = opening;
            size = static_cast<int>(pattern.size());
            position = 0;
            mutate = -1;
        }
        int duration = std::min(length, settings.bars - bar);
        if (settings.harmonicArc && !settings.chordBars)
        {
            const int boundary = ending ? settings.bars : returning ? home : reprise;
            if (ending || boundary > bar)
                duration = ending ? settings.bars - bar : std::min(duration, boundary - bar);
        }

        const bool writing = position == static_cast<int>(pattern.size());
        ChordSpan span = ending ? score.chords.front() : writing ? ChordSpan{} : pattern[position];
        if (!ending && (writing || position == mutate))
        {
            const auto* next = position + 1 == size ? &pattern.front() : writing ? nullptr : &pattern[position + 1];
            const auto choice = chooseHarmony(catalogue, score.chords, rootUses, settings, bar, random, nullptr,
                                              next, writing ? nullptr : &span);
            if (choice.voicing)
                span = { bar, duration, choice.harmony->chord, *choice.voicing };
            else if (writing)
                span = score.chords.back(); // A very narrow register may admit only one chord.
            if (writing)
                pattern.push_back(span);
            else
                pattern[position] = span;
        }

        // The arc may interrupt a cycle mid-phrase. Revoice a distant return.
        if (!score.chords.empty() && measureVoiceMotion(score.chords.back().voicing, span.voicing).largestLeap > 12)
        {
            const auto choice = chooseHarmony(catalogue, score.chords, rootUses, settings, bar, random, &span);
            span = choice.voicing ? ChordSpan { bar, duration, choice.harmony->chord, *choice.voicing } : score.chords.back();
        }
        span.startBar = bar;
        span.bars = duration;
        score.chords.push_back(span);
        ++rootUses[span.chord.root];
        bar += duration;
        if (ending)
            continue;
        if (++position < size)
            continue;
        if (opening.empty())
            opening = pattern;
        position = 0;
        mutate = -1;
        if (returning || !settings.cycleBand || ++passes < 5 - settings.cycleBand)
            continue;
        passes = 0;
        ++changes;
        if (automatic && changes % 3 == 0)
        {
            // Keep the opening chord when starting a new phrase length.
            size = size == 4 ? (form.next(2) ? 8 : 2) : 4;
            pattern.resize(1);
        }
        else
            mutate = size - 1 - (changes - 1) % (size - 1);
    }
}

void addFoundation(const HarmonySettings& settings, Composition& composition)
{
    Random performance(settings.seed ^ 0xaf4e7c19u);
    const int stagger = settings.staggerMs * settings.bpm * ticksPerBeat / 60'000;
    Voicing previous;
    for (const auto& span : composition.chords)
    {
        const int boundary = span.startBar * beatsPerBar * ticksPerBeat;
        for (const int pitch : previous.notes())
            if (std::ranges::find(span.voicing.notes(), pitch) == span.voicing.notes().end())
                composition.events.push_back({ boundary, pitch, 0 });

        int onset = 0;
        for (const int pitch : span.voicing.notes())
        {
            if (std::ranges::find(previous.notes(), pitch) != previous.notes().end())
                continue;
            const int velocity = 49 + static_cast<int>(performance.next(16));
            composition.events.push_back({ boundary + onset, pitch, velocity });
            onset += stagger / (settings.voices - 1);
        }
        previous = span.voicing;
    }
    for (const int pitch : previous.notes())
        composition.events.push_back({ composition.totalTicks, pitch, 0 });
}
}

std::span<const Scale> scales()
{
    return scaleDefinitions;
}

PitchClasses scalePitchClasses(int root, const Scale& scale)
{
    return transpose(scale.intervals, (root % 12 + 12) % 12);
}

bool containsPitch(PitchClasses pitches, int pitch)
{
    return pitch >= 0 && (pitches & bit(pitch)) != 0;
}

std::string chordName(const Chord& chord)
{
    constexpr std::array<std::string_view, 12> names {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };
    return std::string(names.at(chord.root)) + std::string(chord.suffix);
}

const Chord* displayChord(const Chord& chord) noexcept
{
    // The editor can retain a display chord while a generated score is replaced.
    static constexpr auto catalogue = []
    {
        std::array<std::array<Chord, shapes.size()>, pitchClassCount> result{};
        for (int root = 0; root < pitchClassCount; ++root)
            for (std::size_t i = 0; i < shapes.size(); ++i)
                result[root][i] = { root, shapes[i].suffix, transpose(shapes[i].tones, root), shapes[i].tension };
        return result;
    }();
    if (chord.root < 0 || chord.root >= pitchClassCount)
        return nullptr;
    const auto& chordTypes = catalogue[chord.root];
    const auto matching = std::ranges::find(chordTypes, chord.suffix, &Chord::suffix);
    return matching == chordTypes.end() ? nullptr : &*matching;
}

VoiceMotion measureVoiceMotion(const Voicing& from, const Voicing& to)
{
    VoiceMotion motion;
    std::array<int, 5> fromUnmatched{};
    std::array<int, 5> toUnmatched{};
    int fromCount = 0;
    int toCount = 0;
    for (int left = 0, right = 0; left < from.size || right < to.size;)
    {
        if (left < from.size && right < to.size && from.pitches[left] == to.pitches[right])
        {
            ++motion.retained;
            ++left;
            ++right;
        }
        else if (right == to.size || (left < from.size && from.pitches[left] < to.pitches[right]))
        {
            fromUnmatched[fromCount++] = from.pitches[left++];
        }
        else
        {
            toUnmatched[toCount++] = to.pitches[right++];
        }
    }
    for (int index = 0; index < std::min(fromCount, toCount); ++index)
    {
        const int move = std::abs(fromUnmatched[index] - toUnmatched[index]);
        motion.semitones += move;
        motion.largestLeap = std::max(motion.largestLeap, move);
    }
    return motion;
}

Composition compose(const HarmonySettings& settings)
{
    validate(settings);
    const auto catalogue = buildHarmony(settings);
    Random random(settings.seed);
    Composition composition;
    composition.totalTicks = settings.bars * beatsPerBar * ticksPerBeat;
    if (settings.cycle != HarmonicCycle::free)
    {
        composeCycles(settings, catalogue, composition);
        addFoundation(settings, composition);
        return composition;
    }
    std::array<int, 12> rootUses{};
    const int reprise = static_cast<int>(settings.bars * journeyPhaseEnds[2] + 0.5);
    const int home = settings.bars - std::clamp(settings.bars / 8, 1, 24);
    std::size_t recalled = 0;

    for (int bar = 0; bar < settings.bars;)
    {
        constexpr std::array variableDurations { 4, 4, 4, 6, 8 };
        const int length = settings.chordBars > 0
            ? settings.chordBars : variableDurations[random.next(static_cast<std::uint32_t>(variableDurations.size()))];
        int duration = std::min(length, settings.bars - bar);
        if (settings.chordBars == 0 && settings.bars - bar - duration == 1)
            ++duration;

        const ChordSpan* recall = nullptr;
        if (settings.harmonicArc)
        {
            // Align variable phrases to the return, then let the final tonic ring
            // through the staggered Journey releases. Respect explicit chord lengths.
            if (settings.chordBars == 0)
            {
                const int boundary = bar < reprise ? reprise : bar < home ? home : settings.bars;
                const int remaining = boundary - bar;
                if (bar >= home || remaining <= duration + 1)
                    duration = remaining;
            }
            if (bar >= home && !composition.chords.empty())
                recall = &composition.chords.front();
            else if (bar >= reprise && recalled < 3 && recalled < composition.chords.size()
                     && composition.chords[recalled].startBar < reprise)
                recall = &composition.chords[recalled++];
        }
        const bool hold = !recall && !composition.chords.empty() && random.next(100) < 13;
        const auto choice = hold ? Choice {} : chooseHarmony(catalogue, composition.chords, rootUses, settings, bar, random, recall);
        if (choice.voicing == nullptr)
        {
            composition.chords.back().bars += duration;
        }
        else
        {
            composition.chords.push_back({ bar, duration, choice.harmony->chord, *choice.voicing });
            ++rootUses[choice.harmony->chord.root];
        }
        bar += duration;
    }
    addFoundation(settings, composition);
    return composition;
}
}
