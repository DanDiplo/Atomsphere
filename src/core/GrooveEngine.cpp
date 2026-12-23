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
    bool breakdown;

    bool answer() const { return bars > 1 && bar % bars == bars - 1; }
    bool fill() const { return bar % 8 == 7 && !breakdown; }
};

Phrase phraseAt(int bar, int bars, std::uint32_t seed, bool steady)
{
    // The same variation decision serves Bass and Drums. The patterns keep their own accents.
    const auto group = static_cast<std::uint32_t>(bar / 8);
    auto draw = seed ^ (group * 0x9e3779b9u);
    draw = (draw ^ (draw >> 16)) * 0x7feb352du;
    const auto variation = static_cast<int>((draw ^ (draw >> 15)) % 3);
    // One shared breath per 128 bars, at a phrase boundary away from the opening.
    auto breath = seed ^ (static_cast<unsigned>(bar / 128) * 0x85ebca6bu) ^ 0x6ac39e57u;
    breath = (breath ^ (breath >> 16)) * 0x7feb352du;
    const int boundary = steady ? 32 * (2 + static_cast<int>((breath ^ (breath >> 15)) % 3)) : 32;
    return { bar, bars, group != 0 && variation != 0, (bar % (steady ? 128 : 32)) + 1 == boundary };
}

enum class LeadIn { none, single, pair };

// Bass and drums consult the same harmony and seed, even when chosen independently.
// Leave at least eight bars between gestures and keep the breakdown clear.
std::vector<LeadIn> chordLeadIns(const Composition& harmony, std::uint32_t seed)
{
    std::vector<LeadIn> result(harmony.totalTicks / ticksPerBar);
    Random choice(seed ^ 0x3d29ad71u);
    int nextAllowed = 4;
    for (std::size_t i = 1; i < harmony.chords.size(); ++i)
    {
        const auto& arrival = harmony.chords[i];
        const int bar = arrival.startBar;
        if (bar < nextAllowed || bar >= static_cast<int>(result.size()) || bar % 32 == 0
            || arrival.chord.root == harmony.chords[i - 1].chord.root)
            continue;
        const auto draw = choice.next(4);
        if (draw == 0)
            continue;
        result[bar - 1] = draw == 1 ? LeadIn::pair : LeadIn::single;
        nextAllowed = bar + 8;
    }
    return result;
}

void coordinatePickup(PerformanceNote& note, bool extra)
{
    note.role = Role::leadIn;
    note.minimumEnergy = 43;
    note.maximumSpace = 65;
    note.minimumEvolution = extra ? 68 : 45;
    note.minimumDensity = extra ? 75 : 50;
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

// Leave beat three clear for the side stick. The first bar leans into the late
// Dub Ambient kick, then the answer hangs back over the missing kick.
constexpr std::array<BassStep, 4> dubBounce {{
    BassStep { 0, 462, Tone::root, 80, Role::anchor }, { 6, 158, Tone::fifth, 65 },
    { 10, 62, Tone::ghost, 38, Role::colour }, { 11, 398, Tone::root, 76 }
}};
constexpr std::array<BassStep, 4> dubAnswer {{
    BassStep { 0, 588, Tone::root, 77, Role::anchor }, { 7, 94, Tone::third, 58 },
    { 10, 306, Tone::fifth, 70 }, { 15, 88, Tone::approach, 52, Role::colour }
}};
// A 3+3+2 eighth-note figure, displaced in the second bar to make room
// for the quarter-note kick and to anticipate the next harmony.
constexpr std::array<BassStep, 4> ambientFlow {{
    BassStep { 0, 610, Tone::root, 75, Role::anchor }, { 6, 465, Tone::fifth, 66 },
    { 12, 228, Tone::third, 61 }, { 15, 78, Tone::passing, 44, Role::colour }
}};
constexpr std::array<BassStep, 4> flowAnswer {{
    BassStep { 0, 486, Tone::root, 73, Role::anchor }, { 5, 354, Tone::third, 59 },
    { 10, 357, Tone::fifth, 68 }, { 14, 200, Tone::seventh, 54, Role::colour }
}};

struct BassPattern
{
    std::span<const BassStep> first, second;
    int bars, offset;
};
constexpr std::array<BassPattern, legacyBassStyleCount> bassPatterns {{
    { dub, dub, 4, 0 }, { tripHop, tripHop, 2, 9 }, { progressive, progressive, 8, -5 },
    { dubBounce, dubAnswer, 4, 10 }, { ambientFlow, flowAnswer, 8, -4 }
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

// Approach the existing pickup (or the next root) by one scale step. Only use
// an actual gap, so turning Evolution down restores the full original gates.
void addBassLeadIn(std::vector<PerformanceNote>& notes, int bar, int offset, const Chord& next, PitchClasses scale)
{
    const int start = bar * ticksPerBar + 13 * subdivision + offset;
    const auto following = std::ranges::lower_bound(notes, start, {}, &PerformanceNote::start);
    if (following == notes.begin() || std::prev(following)->end > start - 2
        || (following != notes.end() && following->start < start + 100))
        return;
    const int root = nearest(32, pitchClass(next.root) & scale);
    if (root < 0)
        return;
    const int target = following == notes.end() ? root : following->pitch;
    const int previous = std::prev(following)->pitch;
    const auto& range = layerRoutes[static_cast<std::size_t>(Layer::bass)];
    const int direction = previous < target || (previous == target && target < root) ? -1 : 1;
    for (int sign : { direction, -direction })
    {
        int pitch = target + sign;
        while (pitch >= range.low && pitch <= range.high && !containsPitch(scale, pitch))
            pitch += sign;
        if (pitch < range.low || pitch > range.high || pitch == previous || std::abs(pitch - previous) > 5
            || (pitch == root && target != root))
            continue;
        PerformanceNote note { start, start + 94, pitch, 49 };
        coordinatePickup(note, false);
        notes.insert(following, note);
        return;
    }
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

// A two-bar conversation between low tom and rim. The tom answers later in
// the second bar. No kick, snare, hats or cymbals, so a full kit can join it.
constexpr std::array<DrumHit, 5> handCall {
    DrumHit { 0, drumLowTom, 66, Role::anchor }, { 3, drumRim, 45, Role::figure, 4 }, { 6, drumRim, 53, Role::figure, 6 },
    { 10, drumLowTom, 54, Role::figure, 5 }, { 12, drumTambourine, 42, Role::colour }
};
constexpr std::array<DrumHit, 5> handAnswer {
    DrumHit { 0, drumLowTom, 61, Role::anchor }, { 3, drumRim, 47, Role::figure, 4 }, { 7, drumLowTom, 50, Role::figure, 5 },
    { 10, drumRim, 55, Role::figure, 6 }, { 14, drumTambourine, 40, Role::colour, 3 }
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
    { ambientProgressive,  8,  0, { 2, 0, 10, 39, 4 }, tomEnding },
    { handCall,            4,  0, { 1, 0, -1, 34, -1, -2, { 3, -2, 2, -3 } }, tomEnding }
}};

// Both lines leave the quarter-note kick clear. The offbeat carries
// the accent even when softer sixteenths disappear at low Density.
std::vector<PerformanceNote> beatBass(const Preset& preset, const Composition& harmony, bool rolling, bool steady)
{
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const int tonic = nearest(32, pitchClass(preset.harmony.root));
    const int fifth = nearest(tonic + 7, pitchClass(tonic + 7) & scale);
    auto chord = harmony.chords.begin();
    std::vector<PerformanceNote> notes;
    constexpr std::array accents { 4, -3, 1, -5 };
    constexpr std::array levels { 1, 28, 14, 36 };
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        if (std::next(chord) != harmony.chords.end() && std::next(chord)->startBar == bar)
            ++chord;
        const auto phrase = phraseAt(bar, 4, preset.harmony.seed, steady);
        const int root = rolling ? tonic : bassPitch(Tone::root, 1, tonic, chord->chord, nullptr, scale);
        for (int beat = 0; beat < beatsPerBar; ++beat)
        {
            const int tick = bar * ticksPerBar + beat * ticksPerBeat;
            if (phrase.breakdown)
            {
                PerformanceNote hold { tick + 2 * subdivision, tick + (steady ? ticksPerBar - 4 : 2 * subdivision + 180), root, 69 };
                hold.minimumDensity = 1;
                notes.push_back(hold);
                break;
            }
            const auto add = [&](int step, int gate, int velocity, int density) {
                const int start = tick + step * subdivision;
                PerformanceNote n { start, start + gate, root, velocity + accents[beat] };
                n.role = density == 1 ? Role::anchor : Role::figure;
                n.minimumDensity = density;
                if (step != 2)
                {
                    n.minimumEnergy = step == 1 ? 35 : 48;
                    n.maximumSpace = step == 1 ? 75 : 60;
                }
                // A single turn at the phrase end, with the same timing.
                if (phrase.answer() && beat == 3 && step == (rolling ? 3 : 2))
                {
                    n.evolvedPitch = rolling ? (fifth >= 0 ? fifth : tonic)
                        : bassPitch(Tone::fifth, 1, root, chord->chord, nullptr, scale);
                    n.evolutionThreshold = 60;
                }
                notes.push_back(n);
            };
            if (rolling)
                add(1, 73, 47, 46 + (beat % 2) * 8);
            add(2, rolling ? 96 : 182, rolling ? 66 : 72, levels[beat]);
            if (rolling)
                add(3, 61, 40, 66 + (beat % 2) * 12);
        }
    }
    return notes;
}

// Every bar has two versions with the same first note: a held root for when
// Motion is busy, or a shorter one followed by a reply. Playback picks one
// from the Motion parts in use, so the line follows any style, take or rate.
std::vector<PerformanceNote> answerBass(const Preset& preset, const Composition& harmony, bool steady)
{
    constexpr std::array<BassStep, 2> rising {{ { 10, 216, Tone::fifth, 68 }, { 13, 200, Tone::third, 61 } }};
    constexpr std::array<BassStep, 2> falling {{ { 9, 290, Tone::third, 65 }, { 12, 300, Tone::fifth, 63 } }};
    const auto scale = preset.harmony.strictScale ? scalePitchClasses(preset.harmony.root, preset.harmony.scale)
                                                : static_cast<PitchClasses>(0xfff);
    auto chord = harmony.chords.begin();
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        if (std::next(chord) != harmony.chords.end() && std::next(chord)->startBar == bar)
            ++chord;
        const auto following = std::next(chord);
        const auto* nextChord = following != harmony.chords.end() && following->startBar == bar + 1 ? &following->chord : nullptr;
        const auto phrase = phraseAt(bar, 4, preset.harmony.seed, steady);
        const int start = bar * ticksPerBar;
        const int root = bassPitch(Tone::root, 1, 32, chord->chord, nullptr, scale);
        const auto add = [&](int tick, int length, int pitch, int velocity, Role role, int density, int gap) {
            PerformanceNote n { start + tick, start + tick + length, pitch, velocity,
                                role == Role::colour ? 43 : role == Role::figure ? 15 : 0,
                                role == Role::colour ? 68 : role == Role::figure ? 84 : 100 };
            n.role = role;
            n.minimumDensity = density;
            n.motionGap = static_cast<std::int8_t>(gap);
            notes.push_back(n);
        };
        if (phrase.breakdown)
        {
            add(0, steady ? ticksPerBar - 4 : 1640, root, 74, Role::anchor, 1, 0);
            continue;
        }
        add(0, 1640, root, 77, Role::anchor, 1, -1);
        add(0, 820, root, 77, Role::anchor, 1, 1);
        for (const auto& step : (bar / 4 % 2 != 0) != phrase.alternate ? falling : rising)
        {
            const bool first = step.step < 12;
            add(step.step * subdivision + 6, step.length, bassPitch(step.tone, 1, root, chord->chord, nullptr, scale),
                step.velocity, Role::figure, first ? 26 : 44, 1);
            // Turn the end of every other reply without changing its rhythm.
            if (!first && bar / 4 % 2)
            {
                notes.back().evolvedPitch = bassPitch(Tone::seventh, 1, root, chord->chord, nullptr, scale);
                notes.back().evolutionThreshold = 60;
            }
        }
        if (nextChord)
            add(15 * subdivision, 96, bassPitch(Tone::approach, 1, root, chord->chord, nextChord, scale), 50, Role::colour, 60, 0);
    }
    return notes;
}

bool hat(int pitch) { return pitch == 42 || pitch == 44 || pitch == 46; }
}

std::vector<PerformanceNote> planBass(const Preset& preset, const Composition& harmony, BassStyle style, bool steady)
{
    if (style == BassStyle::offbeat || style == BassStyle::rolling)
        return beatBass(preset, harmony, style == BassStyle::rolling, steady);
    if (style == BassStyle::answer)
        return answerBass(preset, harmony, steady);
    const auto& pattern = bassPatterns.at(static_cast<std::size_t>(style));
    const auto leads = chordLeadIns(harmony, preset.harmony.seed);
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
        const auto phrase = phraseAt(bar, pattern.bars, preset.harmony.seed, steady);
        const int direction = phrase.answer() ? 1 : -1;
        for (auto step : bar % 2 == 0 ? pattern.first : pattern.second)
        {
            const int writtenStep = step.step;
            if (phrase.breakdown && step.role != Role::anchor)
                continue;
            if (style == BassStyle::dub && step.step == 12 && bar % 2 == 1)
                continue;
            if (step.tone == Tone::approach && nextChord == nullptr && !phrase.answer())
                continue;
            if ((style == BassStyle::progressive || style == BassStyle::ambientFlow) && nextChord != nullptr && step.step == 14)
                step.tone = Tone::pickup;
            if (style == BassStyle::dubBounce && phrase.answer() && phrase.alternate && step.step == 10)
                step.tone = Tone::octave;
            if (style == BassStyle::ambientFlow && step.step == 15 && !phrase.alternate)
                continue;
            if (style == BassStyle::dub && phrase.answer() && phrase.alternate && step.step == 7)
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
            const int offset = step.role == Role::anchor ? 0 : pattern.offset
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
            if (steady)
            {
                if (role == Role::anchor)
                    note.minimumDensity = 1;
                else if (role == Role::figure)
                {
                    // Keep each figure at the same level on every repeat.
                    // Early answers enter before the tail of the bar.
                    note.minimumDensity = 12 + 3 * writtenStep;
                }
                if (phrase.breakdown)
                    note.end = (bar + 1) * ticksPerBar;
            }
            notes.push_back(note);
            previous = pitch;
        }
        if (nextChord && leads[bar] != LeadIn::none)
            addBassLeadIn(notes, bar, pattern.offset, *nextChord, scale);
    }
    // Connect one pair near a phrase ending. Never bridge a pickup or
    // overlap voices, even when a later gate suppresses the second attack.
    if (steady)
    {
        int connected = -1;
        for (std::size_t i = 1; i < notes.size(); ++i)
        {
            auto& from = notes[i - 1];
            const auto& to = notes[i];
            const int bar = from.start / ticksPerBar;
            const int gap = to.start - from.end;
            if (bar % 4 == 3 && bar != connected && from.role <= Role::figure && to.role <= Role::figure
                && from.pitch != to.pitch && gap > 0 && gap <= 3 * subdivision)
            {
                from.end = to.start;
                connected = bar;
            }
        }
    }
    return notes;
}

std::vector<PerformanceNote> planDrums(const Preset& preset, const Composition& harmony, DrumGroove style, bool steady)
{
    const auto& pattern = drumPatterns.at(static_cast<std::size_t>(style));
    const bool hands = style == DrumGroove::handPercussion;
    const auto leads = chordLeadIns(harmony, preset.harmony.seed);
    const auto seed = preset.harmony.seed ^ (static_cast<std::uint32_t>(style) * 0x9e3779b9u);
    Random humanise(seed ^ 0xb22a7325u);
    Random hatHumanise(seed ^ 0x9ddf4e23u);
    Random accentsHumanise(seed ^ 0x445dc753u);
    Random pickupHumanise(seed ^ 0xb31cf52bu);
    std::vector<PerformanceNote> notes;
    for (int bar = 0; bar < harmony.totalTicks / ticksPerBar; ++bar)
    {
        const auto barStart = notes.size();
        const auto phrase = phraseAt(bar, pattern.bars, preset.harmony.seed, steady);
        const bool easing = steady && bar % 32 == 30
            && phraseAt(bar + 1, pattern.bars, preset.harmony.seed, steady).breakdown;
        const bool reduced = phrase.breakdown || (style == DrumGroove::sparse && bar % 2 != 0);
        const auto add = [&](DrumHit hit, Random& random, int minimumDensity = 0, int minimumEvolution = 0, bool timekeeper = false)
        {
            if (easing && hit.step >= 8)
            {
                if (hit.role >= Role::colour || minimumDensity >= 52)
                    return;
                hit.velocity -= 6;
            }
            const int swing = hit.step % 4 == 2 ? pattern.swing : 0;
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
            if (steady && hit.role <= Role::figure)
            {
                if (minimumDensity > 1)
                {
                    // Bring in alternating subdivisions in pairs half a bar apart.
                    const int position = (hit.step - pattern.hats.firstStep) % 8;
                    constexpr std::array hatLevels { 1, 68, 49, 80, 18, 74, 60, 86 };
                    note.minimumDensity = hatLevels[position];
                }
                else if (!minimumDensity)
                {
                    const int base = hit.pitch == drumKick ? 16 : hit.pitch == drumRim || hit.pitch == drumSnare ? 23 : 36;
                    note.minimumDensity = hit.role == Role::anchor ? 1 : base + 2 * hit.step;
                }
            }
            note.timekeeper = timekeeper;
            if (hit.pitch == drumRim && hit.role == Role::figure && !phrase.breakdown && !hands)
                note.expansionPitch = drumSnare;
            notes.push_back(note);
        };

        for (auto hit : hands && bar % 2 ? std::span<const DrumHit>(handAnswer) : pattern.hits)
        {
            if (phrase.breakdown && hit.role != Role::anchor && style != DrumGroove::fourOnFloor)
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
            add(hit, humanise);
        }
        if (phrase.fill())
        {
            for (std::size_t index = 0; index < pattern.ending.size(); ++index)
                add(pattern.ending[index], humanise, 0, index + 1 == pattern.ending.size() ? 50 : 68);
        }
        else if (phrase.answer() && !phrase.breakdown && pattern.pickup.step >= 0)
        {
            add(pattern.pickup, humanise);
        }

        // An existing phrase ending already answers the bass. Else tuck a soft
        // stroke into an unoccupied sixteenth, avoiding kick, rim and shaker flams.
        if (leads[bar] != LeadIn::none && !phrase.fill())
        {
            const auto freeStep = [&](int step) {
                const int tick = bar * ticksPerBar + step * subdivision;
                return std::none_of(notes.begin() + barStart, notes.end(), [tick](const auto& n) {
                    return std::abs(n.start - tick) < subdivision / 2;
                });
            };
            const bool snare = style == DrumGroove::tripHop || style == DrumGroove::afterHours
                            || style == DrumGroove::brokenBeat;
            const bool early = freeStep(13);
            if (early || freeStep(15))
            {
                add({ early ? 13 : 15, snare ? drumSnare : drumRim, 36, Role::leadIn, snare ? 12 : 6 }, pickupHumanise);
                coordinatePickup(notes.back(), false);
                if (early && leads[bar] == LeadIn::pair && style != DrumGroove::sparse && freeStep(15))
                {
                    add({ 15, 45, 41, Role::leadIn, 9 }, pickupHumanise);
                    coordinatePickup(notes.back(), true);
                }
            }
        }

        // Keep extra strokes on their own stream so the rest of the kit stays in its pocket.
        if (bar > 0 && bar % 32 == 0 && (!steady || phraseAt(bar - 1, pattern.bars, preset.harmony.seed, true).breakdown))
            add({ 0, hands ? drumTambourine : drumCrash, style == DrumGroove::sparse ? 44 : 55, Role::colour }, accentsHumanise, 0, 30);
        else if (bar % 32 == 16 && phrase.alternate && style != DrumGroove::lazyShuffle && !hands)
            add({ 0, 51, 46, Role::colour }, accentsHumanise, 0, 60);

        const auto& hats = pattern.hats;
        const int openStep = phrase.answer() && phrase.alternate ? (hats.openStep + 8) % 16 : hats.openStep;
        constexpr std::array accents { 7, -8, 0, -5 };
        constexpr std::array handTiming { 0, 3, -3, 2 };
        for (int step = hats.firstStep; step < 16; step += hats.spacing)
        {
            const bool timekeeper = (step - hats.firstStep) % 8 == 0;
            if (reduced)
            {
                if (timekeeper)
                    add({ step, hands ? drumShaker : drumHat, hats.velocity - (step < 8 ? 5 : 10), Role::figure, hats.offset },
                        accentsHumanise, 1, 0, true);
                continue;
            }
            const int division = (step - hats.firstStep) % 4;
            const bool open = !hands && step == openStep && (style != DrumGroove::sparse || bar % 4 == 2);
            const bool pedal = step == hats.pedalStep && bar % 2 == 0;
            const int pitch = hands ? drumShaker : open ? 46 : pedal ? 44 : drumHat;
            const int accent = open ? 25 : pedal ? -3 : accents[division];
            const int beat = step / 4;
            const int phraseAccent = phrase.answer() ? (beat < 2 ? -3 : 2) : 0;
            const int density = division % 2 != 0 ? 85 : division == 2 ? 52 : timekeeper || (!steady && bar % 2 == 0) ? 1 : 26;
            const int velocity = hats.velocity + accent + hats.beatAccents[beat] + phraseAccent;
            add({ step, pitch, velocity, Role::figure, hats.offset + handTiming[division] }, hatHumanise, density, 0, timekeeper);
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
        // A continuous Spin line must not reserve every eighth note against the groove.
        if (!nearby->minimumDensity && performancePitch(*nearby, controls) >= 0)
            return false;
    return true;
}
}
