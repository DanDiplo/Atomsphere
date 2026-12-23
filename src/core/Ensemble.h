#pragma once

#include "core/Harmony.h"

namespace atomsphere
{
inline constexpr int ticksPerBar = ticksPerBeat * beatsPerBar;

enum class Layer : std::size_t { foundation, drone, particles, motif, pulse, ethereal, bass, drums, motion };
inline constexpr std::size_t orbitalSlots = 9;
inline constexpr int orbitalVariations = 3;
enum class MotifStyle { classic, shortPhrases, longPhrases, callAndResponse };
enum class MotionRate { normal, half, twice, triplet, dotted };
inline constexpr std::array motionRateNames { "Normal", "Half", "Double", "Triplet", "Dotted" };
enum class MotionStyle { cascade, weave, bloom, pendulum, nocturne, shimmer, rhapsody, fragments, afterimage, constellation, phase };
inline constexpr std::array motionStyleNames { "Cascade", "Weave", "Bloom", "Pendulum", "Nocturne", "Shimmer", "Rhapsody", "Fragments", "Afterimage", "Constellation", "Phase" };
enum class DroneStyle { classic, tide, shiftingPedal };
inline constexpr std::array droneStyleNames { "Classic", "Tide", "Shifting Pedal" };
enum class EtherealStyle { classic, veil, descent };
inline constexpr std::array etherealStyleNames { "Classic", "Veil", "Descent" };
enum class PulseStyle { classic, straight, triplet, syncopated };
inline constexpr std::array motifStyleNames { "Classic", "Short phrases", "Long phrases", "Call and response" };
inline constexpr std::array pulseStyleNames { "Classic", "Straight", "Triplet", "Syncopated" };
enum class BassStyle { dub, tripHop, progressive, dubBounce, ambientFlow, offbeat, rolling, answer };
inline constexpr std::array bassStyleNames { "Dub", "Trip-hop", "Progressive", "Dub Bounce", "Ambient Flow", "Offbeat", "Rolling", "Answer" };
inline constexpr int legacyBassStyleCount = static_cast<int>(BassStyle::offbeat);
// Each released list keeps its length, so host automation keeps its range.
inline constexpr int beatBassStyleEnd = static_cast<int>(BassStyle::answer);
inline constexpr auto bassStyleCount = static_cast<int>(bassStyleNames.size());
enum class DrumGroove { sparse, halfTime, syncopated, fourOnFloor, tripHop, brokenBeat, lazyShuffle,
                        dubAmbient, afterHours, progressive, handPercussion };
inline constexpr std::array drumGrooveNames {
    "Sparse", "Half-time", "Syncopated", "Four on the Floor", "Trip-hop", "Broken Beat", "Lazy Shuffle",
    "Dub Ambient", "After Hours", "Progressive Ambient", "Hand Percussion"
};
inline constexpr auto drumGrooveCount = static_cast<int>(drumGrooveNames.size());
inline constexpr int legacyDrumGrooveCount = 7;
inline constexpr int kitGrooveEnd = static_cast<int>(DrumGroove::handPercussion);
inline constexpr int drumKick = 36;
inline constexpr int drumRim = 37;
inline constexpr int drumSnare = 38;
inline constexpr int drumHat = 42;
inline constexpr int drumLowTom = 45;
inline constexpr int drumCrash = 49;
inline constexpr int drumTambourine = 54;
inline constexpr int drumShaker = 82;
struct DrumVoice { const char* name; int pitch; };
inline constexpr std::array drumVoices {
    DrumVoice { "Kick", drumKick }, DrumVoice { "Side stick", drumRim }, DrumVoice { "Snare", drumSnare },
    DrumVoice { "Clap", 39 }, DrumVoice { "Closed hi-hat", drumHat }, DrumVoice { "Pedal hi-hat", 44 },
    DrumVoice { "Open hi-hat", 46 }, DrumVoice { "Low tom", 45 }, DrumVoice { "Ride", 51 },
    DrumVoice { "Tambourine", 54 }, DrumVoice { "Shaker", 82 }, DrumVoice { "Crash", drumCrash }
};

struct RhythmPreset { std::string_view id, name; BassStyle bass; DrumGroove drums; };
inline constexpr std::array rhythmPresets {
    RhythmPreset { "submerged", "Submerged", BassStyle::dub, DrumGroove::dubAmbient },
    RhythmPreset { "after-hours", "After Hours", BassStyle::tripHop, DrumGroove::afterHours },
    RhythmPreset { "emergence", "Emergence", BassStyle::progressive, DrumGroove::progressive },
    RhythmPreset { "dub-bounce", "Dub Bounce", BassStyle::dubBounce, DrumGroove::dubAmbient },
    RhythmPreset { "ambient-flow", "Ambient Flow", BassStyle::ambientFlow, DrumGroove::progressive },
    RhythmPreset { "offbeat", "Offbeat", BassStyle::offbeat, DrumGroove::fourOnFloor },
    RhythmPreset { "rolling", "Rolling", BassStyle::rolling, DrumGroove::fourOnFloor },
    RhythmPreset { "open-hands", "Open Hands", BassStyle::answer, DrumGroove::handPercussion }
};

struct LayerRoute
{
    Layer layer;
    std::string_view name;
    int channel;
    int low;
    int high;
    int maxPolyphony;
};

inline constexpr std::array layerRoutes {
    LayerRoute { Layer::foundation, "Foundation", 1, 48, 72, 4 },
    LayerRoute { Layer::drone,      "Drone",      2, 36, 55, 2 },
    LayerRoute { Layer::particles,  "Particles",  3, 72, 96, 1 },
    LayerRoute { Layer::motif,      "Motif",      4, 60, 84, 1 },
    LayerRoute { Layer::pulse,      "Pulse",      5, 48, 67, 1 },
    LayerRoute { Layer::ethereal,   "Ethereal",   6, 72, 96, 2 },
    LayerRoute { Layer::bass,      "Bass",       7, 28, 43, 1 },
    LayerRoute { Layer::drums,     "Drums",      8, 0, 127, 5 },
    LayerRoute { Layer::motion,    "Motion",     9, 48, 84, 4 },
};
inline constexpr auto defaultLayerCount = static_cast<std::size_t>(Layer::bass);

struct PerformanceControls
{
    int energy = 55;
    int space = 25;
    int evolution = 50;
};

struct Preset
{
    std::string_view id;
    std::string_view name;
    HarmonySettings harmony;
    int particleReserve;
};

std::span<const Preset> ensemblePresets();

struct PerformanceNote
{
    int start;
    int end;
    int pitch;
    int velocity;
    int minimumEnergy = 0;
    int maximumSpace = 100;
    int evolvedPitch = -1;
    int evolutionThreshold = 101;
    enum class Role { anchor, figure, colour, fill, leadIn, motionReply };
    Role role = Role::anchor;
    int minimumEvolution = 0;
    int minimumDensity = 0; // Positive thresholds keep recurring figures together.
    bool importedDrumHit = false;
    // Journey can rest an inner note or recall a prepared Motif pitch on the same gate.
    static constexpr int recallRest = -2;
    std::int8_t recallPitch = -1;
    std::int8_t expansionPitch = -1;
    bool timekeeper = false;
    int phraseStart = -1; // A shared gate for all notes in an explicitly planned Motif phrase.
    int densityIndex = -1; // Optional pickups must not reshuffle the underlying pattern.
    int maximumEvolution = 100; // Last setting before a prepared replacement takes over.
    std::int8_t motionGap = 0; // 1 plays where Motion leaves room, -1 where it doesn't.
    bool operator==(const PerformanceNote&) const = default;
};

// The quiet stroke which keeps time when the rest of a groove drops out.
inline int softPulse(const PerformanceNote& note) noexcept
{
    return note.pitch == drumShaker ? drumShaker : drumHat;
}

inline int motifPhraseStart(const PerformanceNote& note) noexcept
{
    return note.phraseStart >= 0 ? note.phraseStart : note.start - note.start % ticksPerBar;
}

inline unsigned performanceKey(Layer layer, const PerformanceNote& note, std::size_t index) noexcept
{
    if (layer == Layer::motif)
        return static_cast<unsigned>(motifPhraseStart(note) / ticksPerBar);
    return note.densityIndex >= 0 ? static_cast<unsigned>(note.densityIndex) : static_cast<unsigned>(index);
}

// A negative pitch means the controls leave this note silent.
int performancePitch(const PerformanceNote& note, const PerformanceControls& controls) noexcept;
int performanceVelocity(const PerformanceNote& note, Layer layer, const PerformanceControls& controls) noexcept;

struct NoteBoundary
{
    int tick;
    std::size_t note;
    bool onset;
    bool operator==(const NoteBoundary&) const = default;
};

struct Reprise
{
    std::size_t first = 0, end = 0;
    int totalTicks = 0;
    PitchClasses scale = 0, chord = 0;
    int pitch(std::size_t index, const std::array<int, 3>& statement) const noexcept;
};

struct LayerScore
{
    std::vector<PerformanceNote> notes;
    std::vector<NoteBoundary> boundaries;
    int longestNote = 0;
    Reprise reprise{};
    Reprise fragment{};
    MotionStyle motionStyle = MotionStyle::cascade;
};

// A reply borrows an existing Particle attack, including its timing and duration.
inline constexpr int particleReplyVelocityTrim = 6;
class ParticleReplies
{
public:
    void hearMotif(const LayerScore&, std::size_t index, std::int64_t tick, int pitch) noexcept;
    int pitchFor(const PerformanceNote& particle, std::int64_t tick, int pitch, int space,
                 const std::vector<ChordSpan>&) const noexcept;
    void answered(std::int64_t tick) noexcept;

private:
    int motifPitch = -1;
    std::int64_t motifEnd = 0;
    std::int64_t nextReply = 0;
};

struct EnsembleScore
{
    int totalTicks;
    std::vector<ChordSpan> chords;
    std::array<LayerScore, layerRoutes.size()> layers;
};

EnsembleScore composeEnsemble(const Preset& preset, int bars, int variation = 0);
EnsembleScore composeEnsemble(const Preset& preset, const Composition& harmony, int variation);
LayerScore composeMotifStyle(const Preset&, const Composition&, MotifStyle, int take);
LayerScore composeThematicMotif(const Preset&, const Composition&, MotifStyle, int take);
// Opt-in Foundation take with occasional prepared suspensions at chord changes.
LayerScore composeSuspendedFoundation(const Preset&, const Composition&, int variation);
LayerScore composeMotion(const Preset&, const Composition&, MotionStyle, int take, MotionRate rate = MotionRate::normal);
LayerScore composeSpin(const Preset&, const Composition&, PulseStyle, int take);
LayerScore composePulseStyle(const Preset&, const Composition&, PulseStyle, int take);
LayerScore composeDroneStyle(const Preset&, const Composition&, DroneStyle, int take);
LayerScore composeEtherealStyle(const Preset&, const Composition&, EtherealStyle, int take);
LayerScore composeBassStyle(const Preset&, const Composition&, BassStyle, bool steady = false);
LayerScore composeDrumGroove(const Preset& preset, int totalTicks, DrumGroove groove);
LayerScore composeDrumGroove(const Preset&, const Composition&, DrumGroove, bool steady = false);
LayerScore indexNotes(std::vector<PerformanceNote> notes);
}
