#include "core/Ensemble.h"
#include "core/Random.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace atomsphere
{
namespace
{
constexpr int eighth = ticksPerBeat / 2;

// Test both possible pitches of a moving voice. Turning Evolution while a
// decoration rings must not cause a second attack on the same key.
bool roomFor(std::span<const PerformanceNote> bar, int start, int end, int pitch)
{
    for (const auto& n : bar)
        if (n.start < end && n.end > start)
            for (int key : { n.pitch, n.evolvedPitch })
                if (key >= 0 && (key == pitch || std::abs(key - pitch) % 12 == 1))
                    return false;
    return true;
}

constexpr std::array motionSteps { eighth, ticksPerBeat, eighth / 2, ticksPerBeat / 3, eighth * 3 / 2 };

// One step of a repeating hand. Each hand owns two neighbouring chord voices.
struct PhaseStep
{
    int voice = -1; // 0 or 1 within the hand. Negative rests.
    int density = 0;
    bool late = false; // Joins once Evolution passes the phrase threshold.
};
struct PhaseHand
{
    int length;
    std::array<PhaseStep, 9> steps;
};

// Two hands repeat figures of different lengths from the start of the score.
// Neither resets at a bar or chord, so their accents drift apart and meet again.
// Every position follows from the tick alone, which keeps seeks exact.
void phaseHands(const Preset& preset, const Composition& harmony, int take, MotionRate rate,
                std::vector<PerformanceNote>& notes)
{
    using Role = PerformanceNote::Role;
    constexpr PhaseHand figures[][2] {
        { { 5, {{ { 0, 1 }, {}, { 1, 44 }, { 0, 28 }, { 1, 68, true } }} },
          { 7, {{ { 1, 16 }, {}, { 0, 38 }, {}, { 1, 32 }, { 0, 54 }, { 1, 74, true } }} } },
        { { 8, {{ { 0, 1 }, {}, { 1, 36 }, { 0, 48 }, {}, { 1, 26 }, {}, { 0, 68, true } }} },
          { 9, {{ { 0, 16 }, {}, { 1, 40 }, { 0, 54 }, {}, { 1, 32 }, {}, { 0, 74, true }, {} }} } },
        { { 3, {{ { 0, 1 }, {}, { 1, 68, true } }} },
          { 5, {{ { 1, 16 }, {}, { 0, 34 }, {}, { 1, 74, true } }} } }
    };
    const int step = motionSteps.at(static_cast<std::size_t>(rate));
    unsigned mirror = (preset.harmony.seed ^ (0x85ebca6bu * (take + 1))) * 0x9e3779b9u;
    mirror >>= 30;

    for (const auto& chord : harmony.chords)
    {
        const auto keys = chord.voicing.notes();
        if (keys.empty())
            continue;
        // The hands never share a key, even in a thin voicing.
        const int top = static_cast<int>(keys.size()) - 1;
        const int voices[][2] { { 0, top >= 3 ? 1 : 0 }, { top >= 2 ? top - 1 : top, top } };
        const int change = std::min(harmony.totalTicks, (chord.startBar + chord.bars) * ticksPerBar);
        for (int i = (chord.startBar * ticksPerBar + step - 1) / step; i * step < change; ++i)
        {
            const int tick = i * step;
            const int bar = tick / ticksPerBar;
            unsigned seed = preset.harmony.seed ^ (0x9e3779b9u * (bar / 8 + 1)) ^ (0x85ebca6bu * take);
            seed ^= seed >> 16;
            const int threshold = 38 + static_cast<int>(seed % 25);
            for (int hand = 0; hand < (top ? 2 : 1); ++hand)
            {
                // Leave one hand alone now and then. The silent one keeps
                // counting and returns wherever its figure would have reached.
                if (hand ? bar % 16 >= 14 : bar % 64 >= 40 && bar % 64 < 44)
                    continue;
                const auto& figure = figures[take][hand];
                const int position = i % figure.length;
                const auto& now = figure.steps[position];
                if (now.voice < 0)
                    continue;
                // Let a note ring through a rest, up to the next step of its own hand.
                const bool rest = figure.steps[(position + 1) % figure.length].voice < 0;
                const int voice = now.voice ^ static_cast<int>((mirror >> hand) & 1);
                PerformanceNote note { tick, std::min(tick + (rest ? 2 : 1) * step, change) - 12, keys[voices[hand][voice]],
                                       position == 0 ? 72 : now.late ? 48 : 62 - now.density / 6,
                                       now.density / 2, 100 - now.density / 2 };
                note.role = now.late ? Role::colour : now.density == 1 ? Role::anchor : Role::figure;
                note.minimumDensity = now.density;
                // Journey draws once per step of the figure, never per repeat,
                // so it builds and thins the pattern without punching holes.
                note.densityIndex = hand * 9 + position;
                if (now.late)
                    note.minimumEvolution = threshold;
                else if (position && bar % 8 >= 4)
                {
                    // Turn the inner steps over in the second half of a phrase.
                    note.evolvedPitch = keys[voices[hand][1 - voice]];
                    note.evolutionThreshold = threshold;
                }
                notes.push_back(note);
            }
        }
    }
}

// Each four-bar cell remembers two voices and the distance in time between
// them. Resolve those positions against the current inversion on every return.
void constellation(const Preset& preset, std::span<const int> keys, int bar, int take, MotionRate rate,
                   std::vector<PerformanceNote>& notes)
{
    using Role = PerformanceNote::Role;
    const int phase = bar % 8;
    const int section = bar / 8 % 8;
    const bool pinpoints = take == 0;
    const bool binary = take == 1;
    // Keep empty bars empty at every rate. The middle of the cycle recedes
    // to just the two statements of the opening pair.
    if (phase == 7 || (section == 3 && phase % 4 != 0)
        || (pinpoints && (phase == 1 || phase == 5))
        || (binary && phase == 3) || (take == 2 && (phase == 2 || phase == 6)))
        return;

    const int phrase = section == 4 ? 1 : section == 7 ? 0 : section;
    unsigned seed = preset.harmony.seed ^ (0x9e3779b9u * (bar / 64 + 1))
                  ^ (0x85ebca6bu * (take + 1)) ^ (0x7feb352du * (4 * phrase + phase % 4 + 1));
    seed ^= seed >> 16;
    const int top = static_cast<int>(keys.size()) - 1;
    const int lower = top >= 3 && (seed & 1) ? 1 : 0;
    const int upper = top >= 3 && (seed & 2) ? top - 1 : top;
    const int low = keys[lower];
    const int high = keys[upper] + 12;
    const bool descending = (seed & 4) != 0;
    const int step = motionSteps.at(static_cast<std::size_t>(rate));
    const int gap = pinpoints ? step * 2 + step / 2 : binary ? step * (1 + static_cast<int>((seed >> 4) % 3)) / 2
                                                            : step / 3;
    const int room = ticksPerBar - gap - step / 2 - 60;
    const int entrance = phase % 4 == 0 ? 0 : 60 + static_cast<int>((seed >> 9) % 15) * (room - 60) / 14;
    const int start = bar * ticksPerBar;
    const auto play = [&](int tick, int key, int length, int velocity, Role role, int density, int evolution) {
        const bool anchor = role == Role::anchor;
        PerformanceNote n { start + tick, start + std::min(ticksPerBar - 12, tick + length),
                            key, velocity, anchor ? 0 : 18, anchor ? 100 : 76 };
        n.role = role;
        n.minimumDensity = density;
        n.minimumEvolution = evolution;
        notes.push_back(n);
    };

    const int change = 32 + static_cast<int>((seed >> 16) % 23);
    // On the second pass exchange registers without losing the interval.
    const auto point = [&](int tick, bool upperVoice, int length, Role role, int density, int evolution) {
        play(tick, upperVoice ? high : low, length, role == Role::anchor ? 58 : 49, role, density, evolution);
        if (phase >= 4 && section != 7)
        {
            notes.back().evolutionThreshold = change;
            notes.back().evolvedPitch = upperVoice ? low : high;
        }
    };
    const int length = pinpoints ? step : binary ? step + step / 2 : 3 * step;
    point(entrance, descending, length, Role::anchor, 1, 0);
    const bool solitary = pinpoints ? phase % 4 != 0 : !binary && phase == 1;
    point(entrance + gap, !descending, length, Role::figure, 34, solitary ? change : 0);

    // An occasional third point sits inside the interval. Keep it distinct
    // from both possible outer pitches even during live Evolution edits.
    if (top >= 2 && (phase == 4 || (take == 2 && phase % 4 == 0) || (seed >> 24) % 4 == 0))
    {
        const int middle = keys[lower + 1];
        play(entrance + gap + step / 3, middle, length, 41, Role::colour, 66, take == 2 ? 56 : 74);
    }
}

// Reconstruct the originating gesture from its bar, even on a seek. Store
// positions in the voicing so each reflection belongs to the receiving chord.
void afterimage(const Preset& preset, std::span<const int> keys, int bar, int take, MotionRate rate,
                std::vector<PerformanceNote>& notes)
{
    using Role = PerformanceNote::Role;
    const int step = motionSteps.at(static_cast<std::size_t>(rate));
    const int top = static_cast<int>(keys.size()) - 1;
    const int phase = bar % 4;
    const bool halo = take == 1;
    const bool undertow = take == 2;
    const int age = undertow ? bar % 2 : phase;
    const int origin = bar - age;
    const auto idea = [&](int source) {
        unsigned seed = preset.harmony.seed ^ (0x85ebca6bu * (take + 1))
                      ^ (0x9e3779b9u * (source / 64 + 1));
        // Bring the second eight-bar phrase back in the fifth.
        const int position = source % 64;
        seed ^= 0x7feb352du * (1 + (position / 8 == 4 ? position - 24 : position));
        return seed ^ (seed >> 16);
    };
    const auto voice = [&](int source, int index) {
        const bool reverse = (idea(source) & 1) != 0;
        const int inner = (idea(source) & 2) ? 1 : std::max(0, top - 1);
        const int contour[] { 0, std::min(inner, top), top };
        return keys[contour[reverse ? 2 - index : index]];
    };
    const auto play = [&](int tick, int length, int pitch, int velocity, Role role,
                          int density, int evolution = 0) {
        const int start = bar * ticksPerBar;
        const bool echo = role == Role::colour;
        PerformanceNote n { start + tick, start + std::min(ticksPerBar - 12, tick + length),
                            pitch, velocity, echo ? 18 : 0, echo ? 78 : 100 };
        n.role = role;
        n.minimumDensity = density;
        n.minimumEvolution = evolution;
        notes.push_back(n);
    };

    const int spacing = halo ? step / 4 : step;
    const int offset = undertow && origin % 4 ? step : 0;
    const int threshold = 38 + static_cast<int>((idea(origin) >> 8) % 21);
    if (age == 0)
    {
        // Halo lets all three voices ring. Undertow introduces the second
        // statement after the downbeat, beneath the previous high reflection.
        for (int i = 0; i < 3; ++i)
            play(offset + i * spacing, halo ? 3 * step : step - 12, voice(origin, i),
                 65 - 4 * i, i == 0 ? Role::anchor : Role::figure, i == 0 ? 1 : 14 * i);
        if (undertow && phase == 2)
        {
            // If the recalled landing would double the new figure, recall
            // the opposite end of the old gesture so it can keep ringing.
            int old = voice(origin - 2, 2) + 12;
            if (old == voice(origin, 0) || old == voice(origin, 1))
                old = voice(origin - 2, 0) + 12;
            play(0, 3 * step - 12, old, 34, Role::colour, 56, threshold);
        }
    }
    else if (age == 1)
    {
        // Keep the outer notes, then let the second one move independently.
        const int echoStart = undertow ? 0 : spacing;
        play(echoStart, halo ? 2 * step : step - 12, voice(origin, 0), 46, Role::colour, 32);
        play(echoStart + 2 * spacing, step - 12, voice(origin, 2), 41, Role::colour, 44);
        const int changed = voice(origin, 1) + (halo ? 12 : 0);
        notes.back().evolvedPitch = changed == voice(origin, 0) ? voice(origin, 1) : changed;
        notes.back().evolutionThreshold = threshold;
    }
    else if (age == 2)
    {
        play(2 * step, 2 * step - 12, voice(origin, 2), 34, Role::colour, 56);
        notes.back().evolvedPitch = voice(origin, 2) + 12;
        notes.back().evolutionThreshold = threshold;
    }

    // A faint offbeat recollection before the next phrase. Leave every
    // eighth bar free of this extra response.
    if (phase == 3 && bar % 8 != 7)
        play(ticksPerBar - step, step - 12, voice(bar - 3, 1) + 12, 29, Role::colour, 72, 74);
}

// Bits 0, 1 and 2 remember the opening, middle and landing in their
// original rhythmic positions. A missing note leaves its space behind.
void fragments(const Preset& preset, std::span<const int> keys, int bar, int take, MotionRate rate,
               std::vector<PerformanceNote>& notes)
{
    constexpr int statements[][8] {
        { 7, 0, 2, 4, 3, 0, 4, 0 }, // Remnants
        { 1, 0, 3, 0, 5, 0, 7, 0 }, // Recollection
        { 5, 0, 0, 3, 0, 6, 0, 0 }  // Drifting
    };
    constexpr int voices[][3] { { 0, 1, 3 }, { 1, 3, 2 }, { 3, 0, 2 } };
    constexpr int offsets[][3] { { 0, 2, 3 }, { 0, 1, 3 }, { 0, 1, 2 } };
    const int phase = bar % 8;
    const int section = bar / 8 % 8;
    const int original = statements[take][phase];
    if (!original)
        return;

    // Recall the second phrase after 24 bars, then rebuild the theme.
    const int memory = section == 4 ? 1 : section;
    unsigned seed = preset.harmony.seed ^ (0x9e3779b9u * (bar / 64 + 1))
                  ^ (0x85ebca6bu * (take + 1)) ^ (0x7feb352du * memory) ^ (phase * 0x846ca68bu);
    seed ^= seed >> 16;
    const bool vary = section != 0 && section != 7;
    int broken = original;
    if (vary)
    {
        if (section == 3 || (take == 2 && phase == 3))
            broken = phase == 0 ? 1 : 0;
        else if (take == 1)
            broken = phase == 6 ? 7 : phase == 4 ? 3 : 1;
        else
            broken &= ~(1 << (seed % 3));
    }
    // Restore a missing piece at high Evolution, sometimes completing
    // the gesture that was cut short several bars earlier.
    int recalled = broken;
    if (vary && section != 3 && (phase == 6 || (take == 2 && phase == 5)))
        recalled = section == 5 || take == 1 ? 7 : original | 2;

    const int step = motionSteps.at(static_cast<std::size_t>(rate));
    const int room = ticksPerBar - offsets[take][2] * step - 144;
    const int entrance = std::min(room, phase == 0 ? eighth : eighth * (1 + phase % 4));
    const int drift = take == 2 ? static_cast<int>((seed >> 5) % 9) * 96 : (seed & 1) ? 120 : -96;
    const int split = 26 + static_cast<int>((seed >> 8) % 20);
    const int restore = 72 + static_cast<int>((seed >> 16) % 16);
    const int top = static_cast<int>(keys.size()) - 1;
    const int positions[] { 0, std::min(1, top), std::max(0, top - 1), top };
    const auto write = [&](int mask, int low, int high, int delay, bool lift) {
        bool first = true;
        for (int i = 0; i < 3; ++i)
        {
            if (!(mask & (1 << i)))
                continue;
            const int tick = std::clamp(entrance + delay, 60, room) + offsets[take][i] * step;
            const int duration = std::min(ticksPerBar - tick - 12, i == 2 ? 2 * step : step - 12);
            const int key = keys[positions[voices[take][i]]] + (lift && i == 2 ? 12 : 0);
            PerformanceNote n { bar * ticksPerBar + tick, bar * ticksPerBar + tick + duration,
                                key, first ? 58 : 51 - i * 3, first ? 0 : 18, first ? 100 : 78 };
            n.minimumDensity = first ? 1 : i == 1 ? 35 : 52;
            n.role = first ? PerformanceNote::Role::anchor : PerformanceNote::Role::figure;
            n.minimumEvolution = low;
            n.maximumEvolution = high;
            notes.push_back(n);
            first = false;
        }
    };
    if (!vary)
        write(original, 0, 100, 0, false);
    else
    {
        write(original, 0, split - 1, 0, false);
        write(broken, split, restore - 1, drift, false);
        write(recalled, restore, 100, drift, take == 2 || (seed >> 24) % 4 == 0);
    }
}

// A low anchor, an inner voice and a familiar landing. Keep the ornamental
// window clear of the held hand, even if Evolution changes during the bar.
void rhapsody(const Preset& preset, std::span<const int> keys, int bar, int take,
              std::vector<PerformanceNote>& notes)
{
    using Role = PerformanceNote::Role;
    const int start = bar * ticksPerBar;
    const int phase = bar % 8;
    const int section = bar / 8 % 8;
    // Recall the same contour and timing over the new harmony in bars 33-40.
    unsigned idea = preset.harmony.seed ^ (0x85ebca6bu * (take + 1))
                  ^ (0x9e3779b9u * (bar / 64 + 1)) ^ (0x7feb352du * (section == 4 ? 1 : section));
    idea ^= idea >> 16;
    const unsigned shade = (idea ^ (phase * 0x27d4eb2du)) * 0x846ca68bu;
    const bool sparse = section == 3 || section == 6;
    const bool explore = section != 0 && section != 7 && !sparse && phase != 0;
    const int top = static_cast<int>(keys.size()) - 1;
    const int inner = keys[std::min(1, top)];
    const int high = keys[top];
    const int landing = keys[std::max(0, top - 1)];
    const auto play = [&](int tick, int length, int pitch, int velocity, int density, Role role,
                          int evolution = 0, int energy = 0, int space = 100) {
        PerformanceNote n { start + tick, start + tick + length, pitch, velocity, energy, space };
        n.minimumDensity = density;
        n.minimumEvolution = evolution;
        n.role = role;
        notes.push_back(n);
    };

    const bool linger = phase && (shade % 3 == 0 || sparse);
    play(0, take == 1 ? 575 : 810, keys.front(), 55, 1, Role::anchor);
    if (linger)
    {
        auto held = notes.back();
        notes.back().maximumEvolution = 23;
        held.minimumEvolution = 24;
        held.end = start + 1050;
        notes.push_back(held);
    }
    if (phase == 7 || (sparse && phase % 2))
        return;

    // Reflective leaves a beat open. Flowing rolls through the middle.
    // Exploratory reaches up first, then answers from below.
    const int entrance = take == 0 ? 480 : take == 1 ? 240 : 360;
    const int first = take == 2 ? high : inner;
    const int second = take == 2 ? inner : high;
    const int delay = explore ? static_cast<int>((shade >> 8) % 4) * 32 : 0;
    play(entrance, take == 1 ? 220 : 360, first, 52, 21, Role::figure, 0, 8, 92);
    if (take == 1)
        play(480, 210, landing, 48, 46, Role::colour, 0, 24, 76);
    const int turn = (take == 1 ? 720 : 840) + delay;
    play(turn, 310, second, phase == 0 ? 60 : 54 + static_cast<int>(shade % 8), 32, Role::figure, 0, 14, 86);
    if (sparse || (take == 0 && phase % 2 == 0) || (take == 2 && phase == 3))
        return;

    const int end = take == 0 ? 1536 : take == 1 ? 1440 : 1560;
    play(end, take == 1 ? 212 : 300, landing, 53, 42, Role::figure, 0, 18, 82);
    if (take == 1)
        play(1680, 192, inner, 44, 58, Role::colour, 0, 28, 66);
    if (!explore)
        return;

    // A short, scale-wise approach. Keep the last step when thinning a run.
    const bool flourish = phase == 5 || (shade >> 12) % 4 == 0;
    if (flourish)
    {
        const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
        const int direction = landing < 55 || (idea & 1) ? 1 : -1;
        int key = landing;
        for (int i = 1; i <= 3; ++i)
        {
            do { key += direction; } while (key >= 48 && key <= 84 && !containsPitch(scale, key));
            const int tick = end - i * 104;
            if (key < 48 || key > 84 || tick < turn + 324)
                break;
            play(tick, 88, key, 49 - 3 * i, 46 + i * 10, Role::leadIn,
                 i == 1 ? 42 : i == 2 ? 64 : 82, 18 + 9 * i, 75 - i * 8);
        }
    }
    else if (section == 5 || (shade >> 20) % 3 == 0)
        play(1120, 270, keys.front(), 45, 60, Role::colour, 52, 30, 62);

    if (section == 2 || (take == 2 && phase % 2) || (shade >> 24) % 5 == 0)
        play(end + 44, 232, high + 12, 43, 68, Role::colour, take == 2 ? 45 : 58, 36, 54);
}

void embellish(const Preset& preset, const Composition& harmony, MotionStyle style, int take,
               std::vector<PerformanceNote>& notes)
{
    Random random(preset.harmony.seed ^ (0x85ebca6bu * (take + 1)) ^ (0x9e3779b9u * (1u + static_cast<unsigned>(style))));
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const auto& range = layerRoutes[static_cast<std::size_t>(Layer::motion)];
    std::vector<PerformanceNote> extras;
    const auto quiet = [&](int tick, int length, int pitch, int threshold, int velocity) {
        PerformanceNote n { tick, tick + length, pitch, velocity, 36, 58 };
        n.role = PerformanceNote::Role::leadIn;
        n.minimumEvolution = threshold;
        n.minimumDensity = 72;
        extras.push_back(n);
    };

    int next = 1;
    for (const auto& chord : harmony.chords)
    {
        const int change = chord.startBar + chord.bars;
        for (int bar = chord.startBar; bar < change; ++bar)
        {
            if (bar < next || bar % 8 == 0 || (bar % 8 == 7 && bar + 1 != change))
                continue;
            const int end = (bar + 1) * ticksPerBar;
            const auto first = std::ranges::lower_bound(notes, end - ticksPerBar, {}, &PerformanceNote::start);
            const auto last = std::ranges::lower_bound(first, notes.end(), end, {}, &PerformanceNote::start);
            std::span phrase(first, last);
            if (phrase.size() < 2)
                continue;
            const auto choice = random.next(100);
            const int shade = static_cast<int>(random.next(20));
            const auto count = extras.size();
            if (bar + 1 == change && last != notes.end() && last->start == end && choice >= 50)
            {
                // Approach the next downbeat, or carry a departing tone over
                // the change and let it resolve down to the second attack.
                const auto after = std::ranges::lower_bound(last, notes.end(), end + ticksPerBar, {}, &PerformanceNote::start);
                const std::span following(last, after);
                if (choice >= 75 && following.size() > 1 && following[1].evolvedPitch < 0)
                {
                    for (int key : chord.voicing.notes())
                    {
                        const int distance = key - following[1].pitch;
                        if (distance >= 1 && distance <= 2 && roomFor(phrase, end - eighth, end, key)
                            && roomFor(following, end, following[1].start, key))
                        {
                            quiet(end - eighth, eighth + following[1].start - end, key, 71 + shade, 47);
                            break;
                        }
                    }
                }
                if (extras.size() == count && roomFor(phrase, end - 120, end, last->pitch))
                    quiet(end - 120, 90, last->pitch, 61 + shade, 42);
            }
            else if (choice < 35)
            {
                // The two versions share an attack and have mutually exclusive
                // gates. Both releases are indexed for seeks and offline playback.
                for (auto& n : phrase)
                {
                    const int until = std::min(n.end + ticksPerBeat, end - 24);
                    if (n.evolvedPitch >= 0 || n.minimumEvolution || until - n.end < eighth
                        || !roomFor(phrase, n.end, until, n.pitch))
                        continue;
                    auto held = n;
                    // Keep both versions on the same Journey draw. indexNotes
                    // excludes lead-ins when numbering the original attacks.
                    held.role = PerformanceNote::Role::leadIn;
                    held.densityIndex = static_cast<int>(&n - notes.data());
                    held.end = until;
                    held.minimumEvolution = n.evolutionThreshold = 21 + shade;
                    extras.push_back(held);
                    break;
                }
            }
            else if (choice < 44)
            {
                for (auto& n : phrase)
                    if (n.minimumDensity >= 40 && !n.minimumEvolution && n.evolvedPitch < 0)
                    {
                        n.evolutionThreshold = 21 + shade;
                        next = bar + 2;
                        break;
                    }
            }
            else if (choice < 70)
            {
                // A softer repetition, sometimes displaced by an octave.
                for (const auto& n : phrase)
                {
                    if (n.minimumEvolution || n.evolvedPitch >= 0)
                        continue;
                    const int tick = n.end + 48;
                    const int key = n.pitch + (choice < 57 ? 0 : 12);
                    if (tick + 120 <= end - 24 && key <= 72 && roomFor(phrase, tick, tick + 120, key))
                    {
                        quiet(tick, 120, key, 41 + shade, 41);
                        break;
                    }
                }
            }
            else
            {
                // Walk backwards from a stable landing. Keep a passing tone
                // between the voices, or use a short neighbouring grace note.
                for (std::size_t i = 1; i < phrase.size(); ++i)
                {
                    const auto& target = phrase[i];
                    if (target.minimumEvolution || target.evolvedPitch >= 0 || target.minimumDensity > 40)
                        continue;
                    const int from = phrase[i - 1].pitch;
                    const int direction = from < target.pitch ? -1 : 1;
                    const int length = choice < 80 ? 60 : 120;
                    const int tick = target.start - length;
                    int key = target.pitch + direction;
                    if (!containsPitch(scale, key))
                        key += direction;
                    if (key < range.low || key > 72 || !containsPitch(scale, key)
                        || !roomFor(phrase, tick, target.start, key))
                        continue;
                    int second = key + direction;
                    if (!containsPitch(scale, second))
                        second += direction;
                    if (choice >= 93 && std::abs(from - key) > 2 && containsPitch(scale, second)
                        && roomFor(phrase, tick - 90, tick, second))
                    {
                        quiet(tick - 90, 78, second, 81 + shade, 37);
                        quiet(tick, length - 12, key, 81 + shade, 44);
                    }
                    else
                        quiet(tick, length - 12, key, 41 + shade, 44);
                    break;
                }
            }
            if (extras.size() != count)
                next = bar + 2 + static_cast<int>(random.next(3));
        }
    }
    notes.insert(notes.end(), extras.begin(), extras.end());
}

// Stretch a single traversal of the figure, including its internal offsets
// and gates. A new chord always begins with its own voicing, even when the
// previous traversal would have extended past the change.
void applyRate(const Composition& harmony, MotionRate rate, std::vector<PerformanceNote>& notes)
{
    if (rate == MotionRate::normal)
        return;
    const int step = motionSteps.at(static_cast<std::size_t>(rate));
    const int period = step * 8;
    std::ranges::stable_sort(notes, {}, &PerformanceNote::start);
    std::vector<PerformanceNote> result;
    result.reserve(notes.size() * eighth / step);
    int attackIndex = 0;
    for (const auto& chord : harmony.chords)
    {
        const int change = (chord.startBar + chord.bars) * ticksPerBar;
        for (int start = chord.startBar * ticksPerBar; start < change; start += period)
        {
            // Sample the figure at its host bar so the long arc keeps its pace.
            const int source = start - start % ticksPerBar;
            auto it = std::ranges::lower_bound(notes, source, {}, &PerformanceNote::start);
            const auto first = it;
            const int limit = std::min(start + period, change);
            const auto map = [&](int tick) { return start + (tick - source) * step / eighth; };
            for (; it != notes.end() && it->start < source + ticksPerBar; ++it)
            {
                auto n = *it;
                n.start = map(it->start);
                n.end = std::min(map(it->end), limit);
                if (n.start >= n.end)
                    continue;
                // An optional held alternative follows the same Journey draw
                // as its shorter version in this particular traversal.
                if (n.role != PerformanceNote::Role::leadIn)
                    ++attackIndex;
                else if (n.densityIndex >= 0 && it != first)
                    n.densityIndex = attackIndex - 1;
                result.push_back(n);
            }
        }
    }
    notes = std::move(result);
}

// A reply remembers positions in the voicing, not absolute pitches. Keep the
// attack and landing recognisable when the harmony changes underneath them.
void developReplies(const Preset& preset, const Composition& harmony, MotionStyle style, int take,
                    std::vector<PerformanceNote>& notes)
{
    constexpr int entry = 60;
    std::ranges::stable_sort(notes, {}, &PerformanceNote::start);
    std::vector<PerformanceNote> replies;
    for (const auto& chord : harmony.chords)
    {
        const auto keys = chord.voicing.notes();
        if (keys.size() < 4)
            continue;
        const int top = static_cast<int>(keys.size()) - 1;
        for (int bar = chord.startBar; bar < chord.startBar + chord.bars; ++bar)
        {
            // Two statements four bars apart. Leave the opening, middle
            // break and closing eight bars to the original performance.
            const int phrase = bar / 8 % 8;
            if (bar % 4 != 1 || phrase == 0 || phrase == 3 || phrase == 7)
                continue;
            const bool fragment = phrase == 6;
            if (fragment && bar % 8 == 5)
                continue;

            const auto seed = preset.harmony.seed ^ (0x85ebca6bu * (take + 1))
                            ^ (0x9e3779b9u * (bar / 64 + 1)) ^ static_cast<unsigned>(style);
            const bool rising = ((seed * 0x7feb352du) >> 31) != (phrase >= 4);
            const int outside = rising ? 0 : top;
            const int inside = rising ? top - 1 : 1;
            const int beat = bar * ticksPerBar + 3 * ticksPerBeat;
            const auto first = std::ranges::lower_bound(notes, beat - 2 * ticksPerBar, {}, &PerformanceNote::start);
            const auto last = std::ranges::lower_bound(first, notes.end(), beat + ticksPerBeat, {}, &PerformanceNote::start);
            const auto tail = std::ranges::lower_bound(first, last, beat, {}, &PerformanceNote::start);
            const std::span ringing(first, tail);

            // Cascade keeps rolling, Weave answers off the beat above its
            // pedal, and Bloom lets the two voices ring together.
            const bool weave = style == MotionStyle::weave || style == MotionStyle::nocturne;
            const bool bloom = style == MotionStyle::bloom || style == MotionStyle::shimmer;
            const int offset = style == MotionStyle::shimmer ? 60 : weave ? 96 : 0;
            const int landing = style == MotionStyle::shimmer ? 288 : weave ? 336 : bloom ? 180 : 240;
            // If a hold occupies the intended key, choose the nearest free
            // chord voice. Keep the rhythm even when the inversion changes.
            const auto voiceAt = [&](int preferred, int tick, int avoid, int other = -1) {
                int best = -1;
                for (int voice : { 0, 1, top - 1, top })
                {
                    if (voice == avoid || voice == other
                        || !roomFor(ringing, beat + tick, beat + ticksPerBeat, keys[voice]))
                        continue;
                    if (best < 0 || std::abs(voice - preferred) < std::abs(best - preferred))
                        best = voice;
                }
                return best;
            };
            const int firstVoice = voiceAt(weave ? (rising ? 1 : top - 1) : outside, offset, -1);
            const int lastVoice = voiceAt(weave ? (rising ? top : 0) : inside, landing, firstVoice);
            if (firstVoice < 0 || (!fragment && lastVoice < 0))
                continue;

            // Replace the end of the bar instead of piling extra attacks on
            // its existing answer. Earlier notes keep their scheduled release.
            for (auto n = tail; n != last; ++n)
                n->maximumEvolution = std::min(n->maximumEvolution, entry - 1);
            const auto play = [&](int voice, int tick, int duration, int velocity, int threshold, int density) {
                PerformanceNote n { beat + tick, beat + tick + duration, keys[voice], velocity, 24, 78 };
                n.role = PerformanceNote::Role::motionReply;
                n.minimumEvolution = threshold;
                n.minimumDensity = density;
                n.densityIndex = bar * 16 + 9; // Share the Journey draw across the reply.
                replies.push_back(n);
            };
            play(firstVoice, offset, bloom ? 390 : 204, fragment ? 48 : 58, entry, 36);
            if (fragment)
                continue;
            play(lastVoice, landing, ticksPerBeat - landing - 24, 53, entry, 52);
            // The first return adds a connecting voice. The second reaches
            // towards the top of the chord, then falls back to a single note.
            if (phrase == 2 || phrase == 5)
            {
                const int tick = phrase == 2 ? landing - 96 : landing + 60;
                const int middle = weave ? inside : (rising ? 1 : top - 1);
                // A held Bloom voice may still occupy the connecting tone.
                // Wait for its release and answer after the landing instead.
                const int preferred = phrase == 2 ? middle : top;
                const int turn = voiceAt(preferred, tick, firstVoice, lastVoice);
                if (turn >= 0)
                    play(turn, tick, 72, 44, 72, 72);
                else if (const int late = voiceAt(preferred, 360, firstVoice, lastVoice); late >= 0)
                    play(late, 360, 72, 44, 72, 72);
            }
        }
    }
    notes.insert(notes.end(), replies.begin(), replies.end());
}
}

LayerScore composeMotion(const Preset& preset, const Composition& harmony, MotionStyle style, int take, MotionRate rate)
{
    if (take < 0 || take >= orbitalVariations || static_cast<std::size_t>(style) >= motionStyleNames.size())
        throw std::invalid_argument("Unknown Motion style or take.");

    constexpr int step = ticksPerBeat / 2;
    std::vector<PerformanceNote> notes;
    if (style == MotionStyle::phase)
    {
        phaseHands(preset, harmony, take, rate, notes);
        auto part = indexNotes(std::move(notes));
        part.motionStyle = style;
        return part;
    }
    int melodyPitch = 0;
    for (const auto& span : harmony.chords)
    {
        const auto pitches = span.voicing.notes();
        if (pitches.empty())
            continue;
        // Follow the inversion. Use the outer two pairs for five-note voicings.
        const int top = static_cast<int>(pitches.size()) - 1;
        const int voices[] { 0, std::min(1, top), std::max(0, top - 1), top };
        // Give Nocturne a right-hand line that stays close across inversions.
        int melody = take == 1 ? 2 : 3;
        if (style == MotionStyle::nocturne && melodyPitch)
            for (int v : { 2, 3 })
                if (std::abs(pitches[voices[v]] - melodyPitch) < std::abs(pitches[voices[melody]] - melodyPitch))
                    melody = v;
        melodyPitch = pitches[voices[melody]];
        for (int bar = span.startBar; bar < span.startBar + span.bars; ++bar)
        {
            if (style == MotionStyle::constellation)
            {
                constellation(preset, pitches, bar, take, rate, notes);
                continue;
            }
            if (style == MotionStyle::afterimage)
            {
                afterimage(preset, pitches, bar, take, rate, notes);
                continue;
            }
            if (style == MotionStyle::fragments)
            {
                fragments(preset, pitches, bar, take, rate, notes);
                continue;
            }
            if (style == MotionStyle::rhapsody)
            {
                rhapsody(preset, pitches, bar, take, notes);
                continue;
            }
            const int start = bar * ticksPerBar;
            const int phase = bar % 8;
            const auto seed = preset.harmony.seed ^ (0x9e3779b9u * (bar / 8 + 1)) ^ (0x85ebca6bu * take);
            // State the figure, answer it, develop it, then leave room for the return.
            // Each eight-bar phrase has a repeatable threshold for its first change.
            const int answer = 25 + static_cast<int>((seed >> 16) % 21);
            const bool develop = phase >= 4 && phase < 7;
            const int reply = static_cast<int>((seed >> 8) % 3);
            auto add = [&](int position, int voice, int length, int density, int velocity,
                           int minimum = 0, int alternate = -1, int delay = 0)
            {
                const int tick = start + position * step + delay;
                const int pitch = pitches[voices[voice]];
                const int end = std::min(tick + length, start + ticksPerBar - 12);
                if (tick >= end)
                    return;
                PerformanceNote note { tick, end, pitch, velocity };
                note.minimumDensity = density;
                note.minimumEvolution = minimum;
                if (density > 1)
                {
                    note.role = density > 60 ? PerformanceNote::Role::colour : PerformanceNote::Role::figure;
                    note.minimumEnergy = density / 2;
                    note.maximumSpace = 100 - density / 2;
                }
                if (alternate >= 0 && phase >= 2 && phase < 7 && top >= 3)
                {
                    note.evolvedPitch = pitches[voices[alternate]];
                    note.evolutionThreshold = answer;
                }
                // A thinner voicing can map two positions to the very same key.
                for (auto it = notes.rbegin(); it != notes.rend() && it->start >= start; ++it)
                    if (it->pitch == pitch && it->end > tick)
                    {
                        it->end = tick - 12;
                        break;
                    }
                notes.push_back(note);
            };

            if (style == MotionStyle::cascade)
            {
                constexpr int contours[][8] { { 0, 1, 2, 3, 2, 1, 0, 1 },
                                              { 0, 2, 1, 3, 1, 2, 0, 2 },
                                              { 3, 2, 1, 0, 1, 2, 3, 2 } };
                constexpr int levels[] { 1, 44, 26, 18, 52, 65, 36, 74 };
                for (int i = 0; i < (phase == 7 ? 4 : develop ? 8 : 7); ++i)
                {
                    const int voice = contours[take][i];
                    // Change only turning points. Their neighbours are inner voices,
                    // so a live Evolution edit cannot retrigger a ringing key.
                    add(i, voice, step + 72, levels[i], 76 - levels[i] / 4,
                        i == 7 ? answer + 12 * reply : 0,
                        i == 3 || (develop && i == 6 && reply == 2) ? 3 - voice : -1);
                }
            }
            else if (style == MotionStyle::weave)
            {
                const int inner = take == 1 ? 2 : 1;
                add(0, take == 2 ? 3 : 0, step * 7, 1, 65);
                add(1, inner, step + 60, 34, 58, 0, 3 - inner);
                add(take == 1 ? 3 : 2, take == 2 ? 0 : 3, step * 3, 16, 73);
                if (phase != 7)
                {
                    add(4, 3 - inner, step + 60, 42, 62, 0, inner);
                    if (develop)
                        add(6, reply == 0 ? 3 - inner : inner, step, 64, 53, answer + 10 * reply);
                }
            }
            else if (style == MotionStyle::pendulum)
            {
                // A short pedal alternates with an answering voice. Rotate
                // the pedal in the middle of a phrase, keeping beat one firm.
                constexpr int paths[][4] { { 2, 3, 1, 3 }, { 3, 1, 2, 1 }, { 0, 2, 1, 0 } };
                const int pedal = take == 2 ? 3 : 0;
                for (int beat = 0; beat < (phase == 7 ? 2 : 4); ++beat)
                {
                    const int voice = paths[take][beat];
                    add(2 * beat, pedal, 158, beat ? 28 : 1, beat ? 57 : 70, 0,
                        develop && beat ? (take == 2 ? 2 : 1) : -1);
                    // At high Evolution the answer must still move away
                    // from the displaced pedal.
                    const int response = develop ? (take == 2 ? (voice == 1 ? 0 : 1) : (voice == 2 ? 3 : 2))
                                                 : (take == 2 ? (voice + 1) % 3 : 1 + voice % 3);
                    if (beat == 3 && develop)
                        add(7, response, 96, 64, 56, answer, -1, 96);
                    else
                        add(2 * beat + 1, voice, 192, beat == 2 ? 65 : 38, 70 - beat * 3,
                            0, response);
                }
            }
            else if (style == MotionStyle::nocturne)
            {
                // Left hand, softly rolled inner voice, then a singing top
                // note. Let the final bar breathe after the first gesture.
                const int entrance = take == 2 ? 3 : 2;
                const int neighbour = 5 - melody;
                add(0, 0, take == 1 ? 780 : 1060, 1, 56);
                add(entrance, 1, 440, 34, 49);
                add(entrance, melody, take == 2 ? 520 : 610, 16, 74, 0, -1, 32 + take * 9);
                if (phase != 7)
                {
                    if (develop)
                    {
                        // A quiet scale step into the returning right hand.
                        const int target = pitches[voices[melody]];
                        const int dir = neighbour > melody ? 1 : -1;
                        const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
                        int approach = target + dir;
                        if (!containsPitch(scale, approach))
                            approach += dir;
                        const int tick = start + 5 * step + (take == 2 ? 144 : 60);
                        if (approach >= 48 && approach <= 72 && containsPitch(scale, approach)
                            && notes.back().end <= tick)
                        {
                            PerformanceNote grace { tick, start + 6 * step - 12, approach, 43, 32, 66 };
                            grace.minimumDensity = 62;
                            grace.minimumEvolution = answer;
                            grace.role = PerformanceNote::Role::leadIn;
                            notes.push_back(grace);
                        }
                    }
                    add(6, take == 1 ? 1 : neighbour, 404, 42, 61, 0, melody, 24);
                }
            }
            else if (style == MotionStyle::shimmer)
            {
                // Irregular, overlapping bells. The third voice opens the
                // cluster upwards in the middle of the phrase.
                constexpr int order[][4] { { 1, 3, 0, 2 }, { 2, 0, 1, 3 }, { 3, 1, 2, 0 } };
                const auto& line = order[take];
                add(0, line[0], 1100, 1, 55, 0, -1, take * 63);
                const int drift = phase == 0 ? 0 : static_cast<int>((seed >> (phase * 3)) % 100);
                add(2, line[1], 804, 24, 61, 0, -1, 42 + take * 38 + drift);
                if (phase != 7)
                {
                    add(4, line[2], 738, 46, 51, 0, line[3], 86);
                    if (phase >= 2 && top >= 3)
                    {
                        // Both gates start together. The higher setting lets
                        // the new colour ring well into the final beat.
                        auto sustained = notes.back();
                        notes.back().maximumEvolution = answer - 1;
                        notes.back().end = sustained.start + 336;
                        sustained.minimumEvolution = answer;
                        notes.push_back(sustained);
                    }
                    if (develop)
                        add(6, line[0], 306, 70, 45, answer + 16, -1, 94);
                }
            }
            else
            {
                constexpr int orders[][4] { { 0, 1, 2, 3 }, { 3, 2, 1, 0 }, { 0, 3, 1, 2 } };
                constexpr int levels[] { 1, 21, 40, 54 };
                // Sustain each new voice, releasing the first one first. Leave
                // a full beat between gestures, with a longer rest at the cadence.
                for (int i = 0; i < (phase == 7 ? 2 : 4); ++i)
                {
                    const int position = i + (i >= 2 ? 1 : 0);
                    add(position, orders[take][i], (5 - position) * step + i * 80,
                        levels[i], 58 + 5 * i, i == 3 && phase % 2 ? answer : 0);
                }
                if (develop)
                    add(6, orders[take][reply], step, 62, 48, answer + 10 * reply);
            }
        }
    }
    // The new patterns have their own ornaments and release times.
    if (style <= MotionStyle::bloom)
        embellish(preset, harmony, style, take, notes);
    // Later styles scale their own gestures to preserve the gaps between bars.
    if (style <= MotionStyle::rhapsody)
    {
        applyRate(harmony, rate, notes);
        if (style != MotionStyle::rhapsody)
            developReplies(preset, harmony, style, take, notes);
    }
    if (style == MotionStyle::shimmer)
        for (auto& note : notes)
        {
            note.pitch += 12;
            if (note.evolvedPitch >= 0)
                note.evolvedPitch += 12;
        }
    auto part = indexNotes(std::move(notes));
    part.motionStyle = style;
    return part;
}
}
