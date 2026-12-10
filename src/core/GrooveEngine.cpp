#include "core/GrooveEngine.h"
#include "core/Random.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace atomsphere
{
namespace
{
using Role = PerformanceNote::Role;
constexpr int subdivision = ticksPerBeat / 4;

struct Phrase
{
    int bar;
    int bars;
    bool alternate;

    bool answer() const { return bars > 1 && bar % bars == bars - 1; }
    bool breakdown() const { return bar % 32 == 31; }
    bool fill() const { return bar % 8 == 7 && !breakdown(); }
};

Phrase phraseAt(int bar, int bars, std::uint32_t seed)
{
    // The same variation decision serves Bass and Drums. The patterns keep their own accents.
    const auto group = static_cast<std::uint32_t>(bar / 8);
    auto draw = seed ^ (group * 0x9e3779b9u);
    draw = (draw ^ (draw >> 16)) * 0x7feb352du;
    const auto variation = static_cast<int>((draw ^ (draw >> 15)) % 3);
    return { bar, bars, group != 0 && variation != 0 };
}

enum class Tone { root, fifth, octave, third, seventh, passing, approach, pickup, pedal, ghost };

struct BassStep
{
    int step;
    int length;
    Tone tone;
    int velocity;
    Role role = Role::figure;
};

constexpr std::array<BassStep, 4> dub {{
    BassStep { 0, 660, Tone::root, 79, Role::anchor }, { 7, 240, Tone::fifth, 64 },
    { 12, 290, Tone::root, 71 }, { 15, 85, Tone::approach, 47, Role::colour }
}};
constexpr std::array<BassStep, 6> tripHop {{
    BassStep { 0, 375, Tone::root, 83, Role::anchor }, { 4, 70, Tone::ghost, 37, Role::colour },
    { 6, 285, Tone::third, 70 }, { 10, 190, Tone::fifth, 76 },
    { 13, 128, Tone::passing, 61 }, { 15, 110, Tone::approach, 56, Role::colour }
}};
constexpr std::array<BassStep, 5> progressive {{
    BassStep { 0, 418, Tone::root, 77, Role::anchor }, { 5, 225, Tone::octave, 67 },
    { 8, 232, Tone::root, 74 }, { 11, 130, Tone::fifth, 64, Role::colour },
    { 14, 154, Tone::seventh, 58, Role::colour }
}};

int nearest(int target, PitchClasses allowed)
{
    const auto& route = layerRoutes[static_cast<std::size_t>(Layer::bass)];
    int best = -1;
    for (int pitch = route.low; pitch <= route.high; ++pitch)
        if (containsPitch(allowed, pitch) && (best < 0 || std::abs(target - pitch) < std::abs(target - best)))
            best = pitch;
    return best;
}

PitchClasses pitchClass(int pitch)
{
    return static_cast<PitchClasses>(1u << ((pitch + 12) % 12));
}

int bassPitch(Tone tone, int direction, int previous, const Chord& chord, const Chord* following, PitchClasses scale)
{
    const auto tones = static_cast<PitchClasses>(chord.pitchClasses & scale);
    const int root = nearest(32, pitchClass(chord.root) & scale);
    const int anchor = root < 0 ? nearest(32, tones) : root;
    const auto chordTone = [&](int interval, int alternate, int target)
    {
        const auto first = tones & pitchClass(chord.root + interval);
        const auto second = tones & pitchClass(chord.root + alternate);
        const int pitch = nearest(target, first != 0 ? first : second);
        return pitch < 0 ? anchor : pitch;
    };
    const auto neighbour = [&](int target, int sign)
    {
        const auto& route = layerRoutes[static_cast<std::size_t>(Layer::bass)];
        for (int pitch = target + sign; pitch >= route.low && pitch <= route.high; pitch += sign)
            if (containsPitch(scale, pitch))
                return pitch;
        return target;
    };
    switch (tone)
    {
        case Tone::root: return anchor;
        case Tone::fifth: return chordTone(7, 6, previous);
        case Tone::octave: return nearest(anchor < 34 ? anchor + 12 : anchor - 12, pitchClass(anchor));
        case Tone::third: return chordTone(3, 4, previous + 3);
        case Tone::seventh: return chordTone(10, 11, previous - 2);
        case Tone::passing: return neighbour(previous, direction);
        case Tone::approach:
        case Tone::pickup:
            if (following != nullptr)
            {
                const int nextRoot = nearest(32, pitchClass(following->root) & scale);
                if (nextRoot >= 0)
                    return tone == Tone::pickup ? nextRoot : neighbour(nextRoot, previous <= nextRoot ? -1 : 1);
            }
            return neighbour(anchor, direction);
        case Tone::pedal: return containsPitch(tones, previous) ? previous : anchor;
        case Tone::ghost: return previous;
    }
    return anchor;
}

struct DrumHit
{
    int step;
    int pitch;
    int velocity;
    Role role = Role::figure;
    int offset = 0;
};

constexpr std::array<DrumHit, 3> sparse {
    DrumHit { 0, 36, 68, Role::anchor }, { 7, 82, 37 }, { 8, 37, 48 }
};
constexpr std::array<DrumHit, 3> halfTime {
    DrumHit { 0, 36, 73, Role::anchor }, { 8, 37, 62, Role::figure, 8 }, { 12, 36, 62 }
};
constexpr std::array<DrumHit, 5> syncopated {
    DrumHit { 2, 36, 74, Role::anchor }, { 7, 37, 59 }, { 10, 36, 65 }, { 13, 37, 48, Role::colour }, { 15, 82, 54 }
};
constexpr std::array<DrumHit, 6> fourOnFloor {
    DrumHit { 0, 36, 78, Role::anchor }, { 4, 36, 70, Role::anchor }, { 4, 37, 53 },
    { 8, 36, 74, Role::anchor }, { 12, 36, 70, Role::anchor }, { 12, 39, 47 }
};
constexpr std::array<DrumHit, 6> laidBack {
    DrumHit { 0, 36, 79, Role::anchor }, { 4, 38, 71, Role::figure, 15 }, { 6, 36, 65 },
    { 9, 37, 32, Role::colour, 7 }, { 12, 38, 75, Role::figure, 16 }, { 15, 36, 55, Role::colour }
};
constexpr std::array<DrumHit, 6> brokenBeat {
    DrumHit { 0, 36, 75, Role::anchor }, { 3, 82, 51 }, { 5, 38, 64 }, { 6, 36, 62 },
    { 11, 36, 64 }, { 13, 39, 61 }
};
constexpr std::array<DrumHit, 6> shuffle {
    DrumHit { 0, 36, 72, Role::anchor }, { 2, 51, 47 }, { 6, 36, 58 },
    { 8, 37, 62, Role::figure, 8 }, { 10, 51, 47 }, { 15, 37, 30, Role::colour }
};
constexpr std::array<DrumHit, 4> ambientDub {
    DrumHit { 0, 36, 74, Role::anchor }, { 8, 37, 60, Role::figure, 9 }, { 11, 36, 58 }, { 15, 82, 32, Role::colour }
};
constexpr std::array<DrumHit, 5> afterHours {
    DrumHit { 0, 36, 82, Role::anchor }, { 4, 38, 72, Role::figure, 15 }, { 5, 36, 64 },
    { 10, 36, 69 }, { 12, 38, 76, Role::figure, 16 }
};
constexpr std::array<DrumHit, 7> ambientProgressive {
    DrumHit { 0, 36, 77, Role::anchor }, { 2, 82, 42 }, { 4, 36, 62, Role::colour },
    { 8, 36, 70 }, { 8, 37, 57, Role::figure, 7 }, { 12, 36, 64 }, { 12, 54, 43, Role::colour }
};

constexpr std::array rimEnding {
    DrumHit { 15, drumRim, 37, Role::fill, 10 }
};
constexpr std::array tomEnding {
    DrumHit { 13, drumRim, 32, Role::fill, 6 }, DrumHit { 15, 45, 48, Role::fill, 12 }
};
constexpr std::array snareEnding {
    DrumHit { 13, 38, 34, Role::fill, 6 }, DrumHit { 15, 38, 48, Role::fill, 13 }
};
constexpr std::array tambourineEnding {
    DrumHit { 15, 54, 42, Role::fill, 5 }
};

struct HatPattern
{
    int spacing;
    int firstStep;
    int openStep;
    int velocity;
    int pedalStep = -1;
    int offset = 0;
    std::array<int, beatsPerBar> beatAccents { 4, -2, 2, -4 };
};

struct DrumPattern
{
    std::span<const DrumHit> hits;
    int bars;
    int swing;
    HatPattern hats;
    std::span<const DrumHit> ending;
    DrumHit pickup { -1, 0, 0 };
};

constexpr std::array<DrumPattern, drumGrooveNames.size()> drumPatterns {{
    { sparse,              4,  0, { 4, 0, 12, 33, 8 }, rimEnding },
    { halfTime,            2,  0, { 2, 0, 14, 38 }, tomEnding, { 7, drumRim, 33, Role::colour, 4 } },
    { syncopated,          2,  0, { 2, 0,  6, 39, 12 }, rimEnding },
    { fourOnFloor,         1,  0, { 2, 0, 10, 41 }, tambourineEnding },
    { laidBack,            2, 25, { 2, 0, 14, 39, -1, -4 }, snareEnding, { 11, 38, 33, Role::colour, 6 } },
    { brokenBeat,          4,  0, { 1, 0, 14, 35, 8, -3, { 3, -3, 5, -2 } }, tomEnding },
    { shuffle,             2, 80, { 2, 0, 14, 36 }, tambourineEnding },
    { ambientDub,          4, 10, { 4, 2, 10, 39, 6, 0, { 2, -4, 4, -2 } }, tomEnding },
    { afterHours,          2, 26, { 2, 0, 14, 40, 8, -5, { 4, -3, 3, -4 } }, snareEnding, { 11, 38, 34, Role::colour, 6 } },
    { ambientProgressive,  8,  0, { 2, 0, 10, 39, 4 }, tomEnding }
}};

bool hat(int pitch) { return pitch == 42 || pitch == 44 || pitch == 46; }
}

std::vector<PerformanceNote> planBass(const Preset& preset, const Composition& harmony, BassStyle style)
{
    const std::array<std::span<const BassStep>, 3> patterns { dub, tripHop, progressive };
    const auto steps = patterns[static_cast<std::size_t>(style)];
    constexpr std::array lengths { 4, 2, 8 };
    constexpr std::array pockets { 0, 9, -5 };
    const auto styleIndex = static_cast<std::size_t>(style);
    const auto scale = preset.harmony.strictScale ? scalePitchClasses(preset.harmony.root, preset.harmony.scale)
                                                : static_cast<PitchClasses>(0xfff);
    auto chord = harmony.chords.begin();
    Random humanise(preset.harmony.seed ^ 0x5a82a9d1u);
    int previous = 32;
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        const auto next = std::next(chord);
        if (next != harmony.chords.end() && next->startBar == bar)
            chord = next;
        const auto following = std::next(chord);
        const auto* nextChord = following != harmony.chords.end() && following->startBar == bar + 1
            ? &following->chord : nullptr;
        const auto phrase = phraseAt(bar, lengths[styleIndex], preset.harmony.seed);
        const int direction = phrase.answer() ? 1 : -1;
        for (auto step : steps)
        {
            if (phrase.breakdown() && step.role != Role::anchor)
                continue;
            if (style == BassStyle::dub && step.step == 12 && bar % 2 == 1)
                continue;
            if (step.tone == Tone::approach && nextChord == nullptr && !phrase.answer())
                continue;
            if (style == BassStyle::progressive && nextChord != nullptr && step.step == 14)
                step.tone = Tone::pickup;
            if (phrase.answer() && phrase.alternate && step.step == 7)
            {
                step.step += 1;
                step.tone = Tone::octave;
            }
            if (style == BassStyle::tripHop && phrase.answer() && step.step == 13)
            {
                ++step.step;
                step.tone = Tone::seventh;
            }
            if (style == BassStyle::progressive && bar % 2 == 1 && step.step == 8)
                step.tone = Tone::pedal;
            if (style == BassStyle::progressive && phrase.answer() && step.step == 11)
                step.step = 10;
            const int offset = step.role == Role::anchor ? 0 : pockets[styleIndex]
                + static_cast<int>(humanise.next(5)) - 2;
            const int start = bar * ticksPerBar + std::max(0, step.step * subdivision + offset);
            const int end = std::min(start + step.length, (bar + 1) * ticksPerBar - 4);
            if (!notes.empty())
                notes.back().end = std::min(notes.back().end, start - (step.tone == Tone::approach ? 0 : 4));
            const int pitch = bassPitch(step.tone, direction, previous, chord->chord, nextChord, scale);
            const auto role = step.role;
            PerformanceNote note { start, end, pitch, step.velocity + static_cast<int>(humanise.next(5)) - 2,
                                   role >= Role::colour ? 43 : role == Role::figure ? 15 : 0,
                                   role >= Role::colour ? 68 : role == Role::figure ? 84 : 100 };
            note.role = role;
            if (phrase.answer() && role == Role::figure && step.tone == Tone::fifth)
            {
                note.evolvedPitch = bassPitch(Tone::third, direction, previous, chord->chord, nextChord, scale);
                note.evolutionThreshold = 60;
            }
            notes.push_back(note);
            previous = pitch;
        }
    }
    return notes;
}

std::vector<PerformanceNote> planDrums(const Preset& preset, int totalTicks, DrumGroove style)
{
    const auto& pattern = drumPatterns.at(static_cast<std::size_t>(style));
    const auto seed = preset.harmony.seed ^ (static_cast<std::uint32_t>(style) * 0x9e3779b9u);
    Random humanise(seed ^ 0xb22a7325u);
    Random hatHumanise(seed ^ 0x9ddf4e23u);
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < totalTicks / ticksPerBar; ++bar)
    {
        const auto phrase = phraseAt(bar, pattern.bars, preset.harmony.seed);
        const auto add = [&](DrumHit hit, int minimumDensity = 0, int minimumEvolution = 0)
        {
            const int swing = hit.step % 4 == 2 ? pattern.swing : 0;
            auto& random = minimumDensity > 0 ? hatHumanise : humanise;
            const int jitter = minimumDensity > 0 || hit.pitch == 82 ? static_cast<int>(random.next(5)) - 2 : 0;
            const int start = bar * ticksPerBar + std::max(0, hit.step * subdivision + hit.offset + swing + jitter);
            const int length = hit.pitch == 46 ? ticksPerBeat / 2 : hit.pitch == drumKick ? 54 : 38;
            PerformanceNote note { start, std::min(start + length, (bar + 1) * ticksPerBar - 1), hit.pitch,
                                   hit.velocity + static_cast<int>(random.next(5)) - 2,
                                   hit.role >= Role::colour ? 40 : hit.role == Role::figure ? 12 : 0,
                                   hit.role >= Role::colour ? 65 : hit.role == Role::figure ? 85 : 100 };
            note.role = hit.role;
            note.minimumEvolution = minimumEvolution;
            note.minimumDensity = minimumDensity;
            notes.push_back(note);
        };

        for (auto hit : pattern.hits)
        {
            if (phrase.breakdown() && hit.role != Role::anchor && style != DrumGroove::fourOnFloor)
                continue;
            if (style == DrumGroove::sparse && (hit.pitch == drumKick || hit.pitch == drumRim) && bar % 2 != 0)
                continue;
            if (style == DrumGroove::sparse && hit.pitch == drumKick && bar % 4 == 2)
                hit.step = 3;
            if (style == DrumGroove::dubAmbient && hit.step == 11 && bar % 2 != 0)
                continue;
            if (style == DrumGroove::afterHours && phrase.answer() && hit.step == 10)
                hit.step = 13;
            if (style == DrumGroove::progressive && phrase.answer() && hit.pitch == drumRim)
                hit.pitch = 39;
            if (style == DrumGroove::progressive && hit.pitch == drumKick && hit.step == 4 && bar % 2 == 0)
                continue;
            add(hit);
        }
        if (phrase.fill())
        {
            for (std::size_t index = 0; index < pattern.ending.size(); ++index)
                add(pattern.ending[index], 0, index + 1 == pattern.ending.size() ? 50 : 68);
        }
        else if (phrase.answer() && !phrase.breakdown() && pattern.pickup.step >= 0)
        {
            add(pattern.pickup);
        }

        if (phrase.breakdown() || (style == DrumGroove::sparse && bar % 2 != 0))
            continue;
        const auto& hats = pattern.hats;
        const int openStep = phrase.answer() && phrase.alternate ? (hats.openStep + 8) % 16 : hats.openStep;
        constexpr std::array accents { 7, -8, 0, -5 };
        constexpr std::array handTiming { 0, 3, -3, 2 };
        for (int step = hats.firstStep; step < 16; step += hats.spacing)
        {
            const int division = (step - hats.firstStep) % 4;
            const bool open = step == openStep && (style != DrumGroove::sparse || bar % 4 == 2);
            const bool pedal = step == hats.pedalStep && bar % 2 == 0;
            const int pitch = open ? 46 : pedal ? 44 : drumHat;
            const int accent = open ? 25 : pedal ? -3 : accents[division];
            const int beat = step / 4;
            const int phraseAccent = phrase.answer() ? (beat < 2 ? -3 : 2) : 0;
            const int density = division % 2 != 0 ? 85 : division == 2 ? 52 : bar % 2 == 0 ? 1 : 26;
            const int velocity = hats.velocity + accent + hats.beatAccents[beat] + phraseAccent;
            add({ step, pitch, velocity, Role::figure, hats.offset + handTiming[division] }, density);
        }
    }

    std::ranges::stable_sort(notes, {}, &PerformanceNote::start);
    // A short gate keeps normal hat voices mutually exclusive and prevents same-voice overlap on fills.
    int previousHat = -1;
    std::array<int, 128> previous;
    previous.fill(-1);
    for (std::size_t index = 0; index < notes.size(); ++index)
    {
        const auto& note = notes[index];
        auto& last = hat(note.pitch) ? previousHat : previous[note.pitch];
        if (last >= 0)
            notes[last].end = std::min(notes[last].end, note.start);
        last = static_cast<int>(index);
    }
    return notes;
}

bool rhythmNoteHasSpace(const PerformanceNote& note, Layer layer, const LayerScore* pulse,
                        const PerformanceControls& controls) noexcept
{
    if (pulse == nullptr || controls.space < 40 || note.role < Role::colour || note.importedDrumHit
        || (layer != Layer::bass && layer != Layer::drums))
        return true;
    constexpr int proximity = 40;
    auto nearby = std::ranges::lower_bound(pulse->notes, note.start - proximity, {}, &PerformanceNote::start);
    for (; nearby != pulse->notes.end() && nearby->start <= note.start + proximity; ++nearby)
        if (performancePitch(*nearby, controls) >= 0)
            return false;
    return true;
}
}
