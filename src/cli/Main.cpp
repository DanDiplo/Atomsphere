#include "core/Harmony.h"
#include "core/MidiFile.h"
#include "core/Journey.h"
#include "core/DrumTemplate.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>

namespace
{
using namespace atomsphere;

struct Options
{
    HarmonySettings harmony;
    std::filesystem::path output;
    std::filesystem::path report;
    int minutes = 0;
    int seeds = 100;
    bool allScales = false;
};

void printUsage()
{
    std::cout
        << "Atomsphere standalone Foundation engine\n\n"
        << "  atomsphere_cli generate --output example.mid [--report chords.csv] [options]\n"
        << "  atomsphere_cli ensemble --output ensemble.mid [--preset <id>]\n"
        << "      [--bars 128] [--bpm 64] [--energy 55] [--space 25] [--evolution 50]\n"
        << "      [--steady-groove] [--rhythm submerged|after-hours|emergence|dub-bounce|ambient-flow|offbeat|rolling|open-hands] [--drums \"Four on the Floor\"]\n"
        << "      [--drum-template loop.mid]\n"
        << "      [--motif-style \"Short phrases\"] [--pulse-style Triplet] [--spin] [--suspensions]\n"
        << "      [--motion-style Cascade|Weave|Bloom|Pendulum|Nocturne|Shimmer|Rhapsody|Fragments|Afterimage|Constellation|Phase] [--motion-take 1..3] [--motion-rate Normal|Half|Double|Triplet|Dotted]\n"
        << "      [--drone-style Classic|Tide|\"Shifting Pedal\"] [--drone-take 1..3]\n"
        << "      [--ethereal-style Classic|Veil|Descent] [--ethereal-take 1..3]\n"
        << "      [--motif-take 1] [--pulse-take 1] [--thematic-motif] [--particle-replies]\n"
        << "      [--journey [--harmonic-arc]] [--director] [--report rhythm.csv] [--seed N]\n"
        << "      [--journey-shape classic|waves|slow-bloom|ebb-and-flow|stillness]\n"
        << "      [--natural]  Apply Natural expression to every active part\n"
        << "  atomsphere_cli simulate --report metrics.csv [--seeds 100] [--all-scales] [options]\n\n"
        << "  --key D             Root name (C through B, # or b accepted)\n"
        << "  --scale dorian      One of:";
    for (const auto& scale : scales())
        std::cout << ' ' << scale.name;
    std::cout
        << "\n  --bpm 64            Tempo from 20 to 240 BPM\n"
        << "  --bars 80           Duration in 4/4 bars (simulation defaults to 60 minutes)\n"
        << "  --minutes N         Duration rounded to the nearest whole bar\n"
        << "  --seed 84291        Reproducible unsigned 32-bit seed\n"
        << "  --cycle free|2|4|8|auto  Repeat harmony, with changes set by --evolution 0..100\n"
        << "  --chord-bars variable   Variable, or 1/2/4/8/16/32 bars\n"
        << "  --voices 4 --low 48 --high 72\n"
        << "  --gravity 65 --tension 35   Percentages\n"
        << "  --stagger-ms 120    Maximum spread of a chord's new note onsets\n"
        << "  --pedal-point       Keep the tonic as the lowest voice\n"
        << "  --borrow-chords     Allow occasional chords with one out-of-scale tone\n"
        << "\n  Ensemble preset IDs:";
    for (const auto& preset : ensemblePresets())
        std::cout << ' ' << preset.id;
    std::cout << '\n';
}

template <typename Number>
Number number(std::string_view text, std::string_view option)
{
    Number value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end)
        throw std::invalid_argument("Invalid number for " + std::string(option));
    return value;
}

int parseKey(std::string_view key)
{
    constexpr std::array natural { 9, 11, 0, 2, 4, 5, 7 }; // A to G
    if (key.empty() || key.size() > 2)
        throw std::invalid_argument("Use a key name such as D, F# or Eb.");
    const char letter = key.front() >= 'a' && key.front() <= 'g'
        ? static_cast<char>(key.front() - 'a' + 'A') : key.front();
    if (letter < 'A' || letter > 'G' || (key.size() == 2 && key.back() != '#' && key.back() != 'b'))
        throw std::invalid_argument("Use a key name such as D, F# or Eb.");

    const int accidental = key.size() == 1 ? 0 : (key.back() == '#' ? 1 : -1);
    return (natural[letter - 'A'] + accidental + 12) % 12;
}

HarmonicCycle parseCycle(std::string_view value)
{
    constexpr std::array<std::string_view, 5> ids { "free", "2", "4", "8", "auto" };
    const auto match = std::ranges::find(ids, value);
    if (match == ids.end())
        throw std::invalid_argument("Unknown harmonic cycle " + std::string(value));
    return static_cast<HarmonicCycle>(match - ids.begin());
}

Options parse(int argc, char** argv, bool simulate)
{
    Options options;
    auto& settings = options.harmony;
    settings.cycleBand = cycleEvolutionBand(PerformanceControls{}.evolution);
    bool explicitBars = false;
    bool explicitMinutes = false;
    for (int i = 2; i < argc; ++i)
    {
        const std::string_view option = argv[i];
        if (option == "--pedal-point") { settings.pedalPoint = true; continue; }
        if (option == "--borrow-chords") { settings.strictScale = false; continue; }
        if (simulate && option == "--all-scales") { options.allScales = true; continue; }
        if (i + 1 == argc)
            throw std::invalid_argument("Missing value for " + std::string(option));
        const std::string_view value = argv[++i];

        if (!simulate && option == "--output")          options.output = value;
        else if (option == "--report")                   options.report = value;
        else if (option == "--key")                      settings.root = parseKey(value);
        else if (option == "--seed")                     settings.seed = number<std::uint32_t>(value, option);
        else if (option == "--bpm")                      settings.bpm = number<int>(value, option);
        else if (option == "--voices")                   settings.voices = number<int>(value, option);
        else if (option == "--low")                      settings.low = number<int>(value, option);
        else if (option == "--high")                     settings.high = number<int>(value, option);
        else if (option == "--gravity")                  settings.gravity = number<int>(value, option);
        else if (option == "--tension")                  settings.tension = number<int>(value, option);
        else if (option == "--stagger-ms")               settings.staggerMs = number<int>(value, option);
        else if (simulate && option == "--seeds")        options.seeds = number<int>(value, option);
        else if (option == "--cycle") settings.cycle = parseCycle(value);
        else if (option == "--evolution")
        {
            const auto evolution = number<int>(value, option);
            if (evolution < 0 || evolution > 100)
                throw std::invalid_argument("Evolution must be 0 to 100.");
            settings.cycleBand = cycleEvolutionBand(evolution);
        }
        else if (option == "--chord-bars")               settings.chordBars = value == "variable" ? 0 : number<int>(value, option);
        else if (option == "--bars")
        {
            explicitBars = true;
            settings.bars = number<int>(value, option);
        }
        else if (option == "--minutes")
        {
            explicitMinutes = true;
            options.minutes = number<int>(value, option);
        }
        else if (option == "--scale")
        {
            const auto scale = std::ranges::find(scales(), value, &Scale::name);
            if (scale == scales().end())
                throw std::invalid_argument("Unknown scale " + std::string(value));
            settings.scale = *scale;
        }
        else
            throw std::invalid_argument("Unknown option " + std::string(option));
    }

    if (explicitBars && explicitMinutes)
        throw std::invalid_argument("Specify duration with either --bars or --minutes.");
    if ((explicitMinutes && options.minutes <= 0) || options.seeds <= 0)
        throw std::invalid_argument("Minutes and seeds must be positive.");
    if (settings.bpm < 20 || settings.bpm > 240)
        throw std::invalid_argument("Use 20 to 240 BPM.");
    if (simulate && !explicitBars && !explicitMinutes)
        options.minutes = 60;
    if (options.minutes > 0)
    {
        const auto bars = (static_cast<std::int64_t>(options.minutes) * settings.bpm + 2) / beatsPerBar;
        if (bars > maxBars)
            throw std::invalid_argument("Duration is longer than the supported 14,000 bars.");
        settings.bars = static_cast<int>(bars);
    }
    return options;
}

std::ofstream openOutput(const std::filesystem::path& path, std::ios::openmode mode = std::ios::out)
{
    std::ofstream stream(path, mode);
    if (!stream)
        throw std::runtime_error("Could not open " + path.string() + " for writing.");
    stream.exceptions(std::ios::failbit | std::ios::badbit);
    return stream;
}

bool sameFile(const std::filesystem::path& left, const std::filesystem::path& right)
{
    std::error_code error;
    return std::filesystem::absolute(left).lexically_normal() == std::filesystem::absolute(right).lexically_normal()
        || std::filesystem::equivalent(left, right, error);
}

void writeMidi(const std::filesystem::path& path, const std::vector<std::uint8_t>& midi)
{
    auto output = openOutput(path, std::ios::out | std::ios::binary);
    output.write(reinterpret_cast<const char*>(midi.data()), static_cast<std::streamsize>(midi.size()));
    output.close();
}

DrumTemplate loadDrumTemplate(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input)
        throw std::runtime_error("Could not open " + path.string() + " for reading.");
    const auto size = input.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(maximumDrumMidiBytes))
        throw std::invalid_argument("Choose a MIDI loop file no larger than 256 KB.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Could not read " + path.string() + '.');
    return readDrumTemplate(bytes);
}

void generate(const Options& options)
{
    if (options.output.empty())
        throw std::invalid_argument("Generate requires --output.");
    if (!options.report.empty() && sameFile(options.output, options.report))
        throw std::invalid_argument("The MIDI and chord report must have different paths.");

    const auto& settings = options.harmony;
    const auto composition = compose(settings);
    writeMidi(options.output, encodeMidi(composition, settings.bpm));
    if (!options.report.empty())
    {
        if (sameFile(options.output, options.report))
            throw std::invalid_argument("The MIDI and chord report must have different paths.");
        auto report = openOutput(options.report);
        report << "start_bar,bars,chord,voicing\n";
        for (const auto& span : composition.chords)
        {
            report << span.startBar + 1 << ',' << span.bars << ',' << chordName(span.chord) << ',';
            std::string_view separator;
            for (const int pitch : span.voicing.notes())
            {
                report << separator << pitch;
                separator = " ";
            }
            report << '\n';
        }
        report.close();
    }
    std::cout << "Wrote " << options.output.string() << " (" << settings.bars << " bars, "
              << settings.bpm << " BPM, " << composition.chords.size() << " chord spans)\n";
}

void reportRhythm(const std::filesystem::path& path, const EnsembleScore& score, const PerformanceControls& controls,
                  int bpm, EnsembleExport options)
{
    const auto bass = renderEnsembleLayer(score, Layer::bass, controls, bpm, options);
    const auto drums = renderEnsembleLayer(score, Layer::drums, controls, bpm, options);
    auto report = openOutput(path);
    report << "start_bar,bars,bass_notes,bass_roots,bass_fifths,bass_octaves,bass_non_chord,bass_pickups,"
              "bass_offbeat,bass_ms_mean,kicks,exact_pairs,pocket_pairs,bass_only,kick_only,"
              "silent_rhythm_bars,bass_repeated_bars,drum_repeated_bars,bass_pitch_counts,drum_voice_counts,"
              "bass_interval_counts,bass_duration_ticks_counts,drum_velocity_counts\n";
    const auto counts = [](const auto& histogram)
    {
        std::string result;
        for (const auto& [value, count] : histogram)
            result += (result.empty() ? "" : " ") + std::to_string(value) + ":" + std::to_string(count);
        return result;
    };
    for (int start = 0; start < score.totalTicks; start += 8 * ticksPerBar)
    {
        const int end = std::min(score.totalTicks, start + 8 * ticksPerBar);
        const int bars = (end - start) / ticksPerBar;
        const auto window = [&](const auto& notes)
        {
            return std::ranges::subrange(std::ranges::lower_bound(notes, start, {}, &MidiEvent::tick),
                                         std::ranges::lower_bound(notes, end, {}, &MidiEvent::tick));
        };
        std::array<std::vector<int>, 8> bassBars, drumBars;
        std::map<int, int> bassPitches, drumPitches, intervals, durations, drumVelocities;
        std::vector<int> bassOnsets, kickOnsets;
        int roots = 0, fifths = 0, octaves = 0, nonChord = 0, pickups = 0, offbeats = 0, totalDuration = 0;
        int previousPitch = -1;
        for (auto event = window(bass).begin(); event != bass.end() && event->tick < end; ++event)
        {
            if (event->velocity == 0)
                continue;
            bassOnsets.push_back(event->tick);
            const auto bar = event->tick / ticksPerBar;
            const auto chord = std::prev(std::ranges::upper_bound(score.chords, bar, {}, &ChordSpan::startBar));
            const auto following = std::next(chord);
            const int degree = (event->pitch % 12 - chord->chord.root + 12) % 12;
            roots += degree == 0;
            fifths += degree == 7;
            int lowRoot = layerRoutes[static_cast<std::size_t>(Layer::bass)].low;
            lowRoot += (chord->chord.root - lowRoot % 12 + 12) % 12;
            octaves += degree == 0 && event->pitch >= lowRoot + 12;
            nonChord += !containsPitch(chord->chord.pitchClasses, event->pitch);
            pickups += following != score.chords.end() && following->startBar == bar + 1
                && event->tick % ticksPerBar >= ticksPerBar - ticksPerBeat / 2 - 16
                && degree != 0 && event->pitch % 12 == following->chord.root;
            const int beatOffset = event->tick % ticksPerBeat;
            offbeats += beatOffset > 32 && beatOffset < ticksPerBeat - 32;
            ++bassPitches[event->pitch];
            if (previousPitch >= 0)
                ++intervals[event->pitch - previousPitch];
            previousPitch = event->pitch;
            // The bass is monophonic, so its next boundary releases this note.
            const int duration = std::next(event)->tick - event->tick;
            totalDuration += duration;
            ++durations[duration];
            bassBars[bar - start / ticksPerBar].push_back((event->tick % ticksPerBar + 20) / 40);
        }
        for (const auto event : window(drums))
        {
            if (event.velocity == 0)
                continue;
            ++drumPitches[event.pitch];
            ++drumVelocities[event.velocity];
            drumBars[(event.tick - start) / ticksPerBar].push_back((event.tick % ticksPerBar + 20) / 40 * 128 + event.pitch);
            if (event.pitch == 35 || event.pitch == drumKick)
                kickOnsets.push_back(event.tick);
        }
        int exact = 0, pairs = 0;
        auto kick = kickOnsets.begin();
        for (const int onset : bassOnsets)
        {
            kick = std::lower_bound(kick, kickOnsets.end(), onset - 16);
            if (kick != kickOnsets.end() && *kick <= onset + 16)
            {
                exact += *kick == onset;
                ++pairs;
                ++kick;
            }
        }
        int silent = 0, bassRepeats = 0, drumRepeats = 0;
        for (int bar = 0; bar < bars; ++bar)
        {
            silent += bassBars[bar].empty() && drumBars[bar].empty();
            bassRepeats += !bassBars[bar].empty() && std::find(bassBars.begin(), bassBars.begin() + bar, bassBars[bar]) != bassBars.begin() + bar;
            drumRepeats += !drumBars[bar].empty() && std::find(drumBars.begin(), drumBars.begin() + bar, drumBars[bar]) != drumBars.begin() + bar;
        }
        const double meanMs = bassOnsets.empty() ? 0.0 : 60'000.0 * totalDuration / (bpm * ticksPerBeat * bassOnsets.size());
        report << start / ticksPerBar + 1 << ',' << bars << ',' << bassOnsets.size() << ',' << roots << ',' << fifths << ','
               << octaves << ',' << nonChord << ',' << pickups << ',' << offbeats << ',' << std::fixed << std::setprecision(1) << meanMs << ','
               << kickOnsets.size() << ',' << exact << ',' << pairs << ',' << bassOnsets.size() - pairs << ',' << kickOnsets.size() - pairs << ','
               << silent << ',' << bassRepeats << ',' << drumRepeats << ',' << counts(bassPitches) << ',' << counts(drumPitches) << ','
               << counts(intervals) << ',' << counts(durations) << ',' << counts(drumVelocities) << '\n';
    }
}

void generateEnsemble(int argc, char** argv)
{
    const auto presets = ensemblePresets();
    const Preset* preset = &presets.front();
    PerformanceControls controls;
    int bars = 128;
    int bpm = 64;
    std::filesystem::path output, report, drumMidi;
    const RhythmPreset* rhythm = nullptr;
    std::optional<DrumGroove> drums;
    std::optional<std::uint32_t> seed;
    MotifStyle motifStyle = MotifStyle::classic;
    PulseStyle pulseStyle = PulseStyle::classic;
    DroneStyle droneStyle = DroneStyle::classic;
    EtherealStyle etherealStyle = EtherealStyle::classic;
    int droneTake = 1, etherealTake = 1;
    MotionRate motionRate = MotionRate::normal;
    MotionStyle motionStyle = MotionStyle::cascade;
    int motifTake = 1, pulseTake = 1, motionTake = 1;
    bool spin = false;
    bool suspensions = false;
    bool steady = false;
    bool thematicMotif = false;
    bool harmonicArc = false;
    HarmonicCycle cycle = HarmonicCycle::free;
    EnsembleExport options;
    const auto styleIndex = [](std::string_view name, std::span<const char* const> names) {
        const auto found = std::ranges::find(names, name, [](const char* value) { return std::string_view(value); });
        if (found == names.end())
            throw std::invalid_argument("Unknown melodic style " + std::string(name));
        return found - names.begin();
    };
    for (int i = 2; i < argc; ++i)
    {
        const std::string_view option = argv[i];
        if (option == "--journey") { options.journey = true; continue; }
        if (option == "--harmonic-arc") { harmonicArc = true; continue; }
        if (option == "--director") { options.director = true; continue; }
        if (option == "--natural") { options.natural = true; continue; }
        if (option == "--spin") { spin = true; continue; }
        if (option == "--suspensions") { suspensions = true; continue; }
        if (option == "--steady-groove") { steady = true; continue; }
        if (option == "--thematic-motif") { thematicMotif = true; continue; }
        if (option == "--particle-replies") { options.particleReplies = true; continue; }
        if (i + 1 == argc)
            throw std::invalid_argument("Missing value for " + std::string(option));
        const std::string_view value = argv[++i];
        if (option == "--output")         output = value;
        else if (option == "--report")    report = value;
        else if (option == "--seed")      seed = number<std::uint32_t>(value, option);
        else if (option == "--drum-template") drumMidi = value;
        else if (option == "--bars")      bars = number<int>(value, option);
        else if (option == "--bpm")       bpm = number<int>(value, option);
        else if (option == "--energy")    controls.energy = number<int>(value, option);
        else if (option == "--space")     controls.space = number<int>(value, option);
        else if (option == "--cycle") cycle = parseCycle(value);
        else if (option == "--evolution") controls.evolution = number<int>(value, option);
        else if (option == "--motif-style") motifStyle = static_cast<MotifStyle>(styleIndex(value, motifStyleNames));
        else if (option == "--journey-shape")
        {
            const auto choice = std::ranges::find(journeyShapeIds, value);
            if (choice == journeyShapeIds.end())
                throw std::invalid_argument("Unknown Journey shape " + std::string(value));
            options.shape = static_cast<JourneyShape>(choice - journeyShapeIds.begin());
            options.journey = true;
        }
        else if (option == "--pulse-style") pulseStyle = static_cast<PulseStyle>(styleIndex(value, pulseStyleNames));
        else if (option == "--drone-style") droneStyle = static_cast<DroneStyle>(styleIndex(value, droneStyleNames));
        else if (option == "--ethereal-style") etherealStyle = static_cast<EtherealStyle>(styleIndex(value, etherealStyleNames));
        else if (option == "--drone-take") droneTake = number<int>(value, option);
        else if (option == "--ethereal-take") etherealTake = number<int>(value, option);
        else if (option == "--motif-take") motifTake = number<int>(value, option);
        else if (option == "--motion-rate")
        {
            motionRate = static_cast<MotionRate>(styleIndex(value, motionRateNames));
            options.includeMotion = true;
        }
        else if (option == "--motion-style")
        {
            motionStyle = static_cast<MotionStyle>(styleIndex(value, motionStyleNames));
            options.includeMotion = true;
        }
        else if (option == "--motion-take")
        {
            motionTake = number<int>(value, option);
            options.includeMotion = true;
        }
        else if (option == "--pulse-take") pulseTake = number<int>(value, option);
        else if (option == "--rhythm")
        {
            const auto match = std::ranges::find(rhythmPresets, value, &RhythmPreset::id);
            if (match == rhythmPresets.end())
                throw std::invalid_argument("Unknown rhythm preset " + std::string(value));
            rhythm = &*match;
        }
        else if (option == "--drums")
        {
            const auto match = std::ranges::find(drumGrooveNames, value, [](const char* name) { return std::string_view(name); });
            if (match == drumGrooveNames.end())
                throw std::invalid_argument("Unknown drum groove " + std::string(value));
            drums = static_cast<DrumGroove>(match - drumGrooveNames.begin());
        }
        else if (option == "--preset")
        {
            const auto match = std::ranges::find(presets, value, &Preset::id);
            if (match == presets.end())
                throw std::invalid_argument("Unknown ensemble preset " + std::string(value));
            preset = &*match;
        }
        else
            throw std::invalid_argument("Unknown option " + std::string(option));
    }
    if (output.empty() && report.empty())
        throw std::invalid_argument("Ensemble requires --output or --report.");
    if (!report.empty() && !output.empty() && sameFile(output, report))
        throw std::invalid_argument("The MIDI and rhythm report must have different paths.");
    if (drums && !drumMidi.empty())
        throw std::invalid_argument("Specify --drums or --drum-template for the drum part.");
    if (rhythm == nullptr && drumMidi.empty() && (drums || !report.empty()))
        throw std::invalid_argument("A drum override or rhythm report requires --rhythm or --drum-template.");
    if (!drumMidi.empty() && ((!output.empty() && sameFile(drumMidi, output)) || (!report.empty() && sameFile(drumMidi, report))))
        throw std::invalid_argument("The drum template and output must use different paths.");
    if (bpm < 20 || bpm > 240)
        throw std::invalid_argument("Use 20 to 240 BPM.");
    if (motifTake < 1 || motifTake > orbitalVariations || pulseTake < 1 || pulseTake > orbitalVariations
        || motionTake < 1 || motionTake > orbitalVariations)
        throw std::invalid_argument("Motif, Pulse and Motion takes must be 1 to 3.");
    if (droneTake < 1 || droneTake > orbitalVariations || etherealTake < 1 || etherealTake > orbitalVariations)
        throw std::invalid_argument("Drone and Ethereal takes must be 1 to 3.");
    for (const int value : { controls.energy, controls.space, controls.evolution })
        if (value < 0 || value > 100)
            throw std::invalid_argument("Energy, Space and Evolution must be in the range 0 to 100.");

    if (steady && !rhythm)
        throw std::invalid_argument("--steady-groove requires --rhythm.");
    options.includeRhythm = rhythm != nullptr || !drumMidi.empty();
    auto palette = *preset;
    if (harmonicArc && !options.journey)
        throw std::invalid_argument("--harmonic-arc needs --journey.");
    palette.harmony.harmonicArc = harmonicArc;
    palette.harmony.cycle = cycle;
    palette.harmony.cycleBand = cycleEvolutionBand(controls.evolution);
    if (seed)
    {
        palette.harmony.seed = *seed;
        options.journeySeed = *seed;
    }
    palette.harmony.bars = bars;
    const auto harmony = compose(palette.harmony);
    auto score = composeEnsemble(palette, harmony, 0);
    if (options.includeMotion)
        score.layers[static_cast<std::size_t>(Layer::motion)] = composeMotion(palette, harmony, motionStyle, motionTake - 1, motionRate);
    auto& motif = score.layers[static_cast<std::size_t>(Layer::motif)];
    auto& pulse = score.layers[static_cast<std::size_t>(Layer::pulse)];
    if (suspensions)
        score.layers[static_cast<std::size_t>(Layer::foundation)] = composeSuspendedFoundation(palette, harmony, 0);
    if (thematicMotif)
        motif = composeThematicMotif(palette, harmony, motifStyle, motifTake - 1);
    else if (motifStyle != MotifStyle::classic)
        motif = composeMotifStyle(palette, harmony, motifStyle, motifTake - 1);
    else if (motifTake != 1)
        motif = std::move(composeEnsemble(palette, harmony, motifTake - 1).layers[static_cast<std::size_t>(Layer::motif)]);
    if (spin)
        pulse = composeSpin(palette, harmony, pulseStyle, pulseTake - 1);
    else if (pulseStyle != PulseStyle::classic)
        pulse = composePulseStyle(palette, harmony, pulseStyle, pulseTake - 1);
    else if (pulseTake != 1)
        pulse = std::move(composeEnsemble(palette, harmony, pulseTake - 1).layers[static_cast<std::size_t>(Layer::pulse)]);
    auto& drone = score.layers[static_cast<std::size_t>(Layer::drone)];
    auto& ethereal = score.layers[static_cast<std::size_t>(Layer::ethereal)];
    if (droneStyle != DroneStyle::classic)
        drone = composeDroneStyle(palette, harmony, droneStyle, droneTake - 1);
    else if (droneTake != 1)
        drone = std::move(composeEnsemble(palette, harmony, droneTake - 1).layers[static_cast<std::size_t>(Layer::drone)]);
    if (etherealStyle != EtherealStyle::classic)
        ethereal = composeEtherealStyle(palette, harmony, etherealStyle, etherealTake - 1);
    else if (etherealTake != 1)
        ethereal = std::move(composeEnsemble(palette, harmony, etherealTake - 1).layers[static_cast<std::size_t>(Layer::ethereal)]);
    if (rhythm != nullptr)
    {
        if (steady || rhythm->bass != BassStyle::dub)
            score.layers[static_cast<std::size_t>(Layer::bass)] = composeBassStyle(palette, harmony, rhythm->bass, steady);
        if (drumMidi.empty())
        {
            const auto groove = drums.value_or(rhythm->drums);
            options.drums = naturalDrums(groove);
            score.layers[static_cast<std::size_t>(Layer::drums)] = composeDrumGroove(palette, harmony, groove, steady);
        }
    }
    if (!drumMidi.empty())
    {
        const auto imported = loadDrumTemplate(drumMidi);
        options.drums = naturalTemplate;
        score.layers[static_cast<std::size_t>(Layer::drums)] = composeDrumTemplate(imported, score.totalTicks);
        std::cout << "Imported " << imported.hits.size() << " drum hits over " << imported.loopTicks / ticksPerBar << " bars\n";
    }
    if (!output.empty())
        writeMidi(output, encodeEnsembleMidi(score, controls, bpm, options));
    if (!report.empty())
        reportRhythm(report, score, controls, bpm, options);
    std::cout << palette.name << " | " << bars << " bars | " << bpm << " BPM"
              << (rhythm ? " | " + std::string(rhythm->name) : "") << '\n';
}

struct Metrics
{
    int notes = 0;
    int polyphony = 0;
    int outOfScale = 0;
    int outOfRange = 0;
    int retained = 0;
    int semitones = 0;
    int largestLeap = 0;
    int tonicBars = 0;
    int tensionBars = 0;
    std::int64_t soundingTicks = 0;
};

Metrics measure(const Composition& composition, const HarmonySettings& settings)
{
    Metrics metrics;
    const auto scale = scalePitchClasses(settings.root, settings.scale);
    std::array<int, 128> onsets;
    onsets.fill(-1);
    int active = 0;
    for (const auto event : composition.events)
    {
        if (event.velocity > 0)
        {
            if (onsets[event.pitch] != -1)
                throw std::logic_error("Simulation found duplicate note-ons.");
            onsets[event.pitch] = event.tick;
            ++metrics.notes;
            metrics.polyphony = std::max(metrics.polyphony, ++active);
            metrics.outOfScale += !containsPitch(scale, event.pitch);
            metrics.outOfRange += event.pitch < settings.low || event.pitch > settings.high;
        }
        else
        {
            if (onsets[event.pitch] < 0 || onsets[event.pitch] >= event.tick)
                throw std::logic_error("Simulation found an invalid note release.");
            metrics.soundingTicks += event.tick - onsets[event.pitch];
            onsets[event.pitch] = -1;
            --active;
        }
    }
    if (active != 0)
        throw std::logic_error("Simulation found a stuck note.");

    const Voicing* previous = nullptr;
    for (const auto& span : composition.chords)
    {
        metrics.tonicBars += span.chord.root == settings.root ? span.bars : 0;
        metrics.tensionBars += span.chord.tension * span.bars;
        if (previous)
        {
            const auto motion = measureVoiceMotion(*previous, span.voicing);
            metrics.retained += motion.retained;
            metrics.semitones += motion.semitones;
            metrics.largestLeap = std::max(metrics.largestLeap, motion.largestLeap);
        }
        previous = &span.voicing;
    }
    return metrics;
}

void simulate(const Options& options)
{
    if (options.report.empty())
        throw std::invalid_argument("Simulate requires --report.");

    auto report = openOutput(options.report);
    report << "seed,root,scale,bpm,bars,gravity,tension,spans,notes,notes_per_minute,mean_note_seconds,"
              "peak_polyphony,out_of_scale,out_of_range,common_tones_per_transition,"
              "semitones_per_voice_per_transition,largest_leap,tonic_bar_fraction,mean_chord_tension\n";
    report << std::fixed << std::setprecision(4);
    const auto modes = scales();
    std::int64_t notes = 0;
    for (int run = 0; run < options.seeds; ++run)
    {
        auto settings = options.harmony;
        settings.seed += static_cast<std::uint32_t>(run);
        if (options.allScales)
        {
            settings.root = (settings.root + run % 12) % 12;
            settings.scale = modes[(run / 12) % modes.size()];
        }

        const auto composition = compose(settings);
        const auto metrics = measure(composition, settings);
        if (metrics.outOfRange > 0 || (settings.strictScale && metrics.outOfScale > 0))
            throw std::logic_error("Simulation found notes outside the configured pitch constraints.");
        notes += metrics.notes;
        const double minutes = static_cast<double>(settings.bars * beatsPerBar) / settings.bpm;
        const double transitions = static_cast<double>(std::max<std::size_t>(1, composition.chords.size() - 1));
        report << settings.seed << ',' << settings.root << ',' << settings.scale.name << ',' << settings.bpm << ','
               << settings.bars << ',' << settings.gravity << ',' << settings.tension << ','
               << composition.chords.size() << ',' << metrics.notes << ',' << metrics.notes / minutes << ','
               << 60.0 * metrics.soundingTicks / (settings.bpm * ticksPerBeat * static_cast<double>(metrics.notes)) << ','
               << metrics.polyphony << ',' << metrics.outOfScale << ',' << metrics.outOfRange << ','
               << metrics.retained / transitions << ',' << metrics.semitones / (transitions * settings.voices) << ','
               << metrics.largestLeap << ',' << static_cast<double>(metrics.tonicBars) / settings.bars << ','
               << static_cast<double>(metrics.tensionBars) / settings.bars << '\n';
    }
    report.close();
    const double hours = static_cast<double>(options.seeds) * options.harmony.bars * beatsPerBar / (60 * options.harmony.bpm);
    std::cout << "Simulated " << options.seeds << " compositions over " << hours
              << " hours (" << notes << " notes). Report: " << options.report.string() << '\n';
}
}

int main(int argc, char** argv)
{
    const std::string_view command = argc > 1 ? argv[1] : "--help";
    if (command == "--help" || (argc > 2 && std::string_view(argv[2]) == "--help"))
    {
        printUsage();
        return 0;
    }
    try
    {
        if (command == "generate")
            generate(parse(argc, argv, false));
        else if (command == "ensemble")
            generateEnsemble(argc, argv);
        else if (command == "simulate")
            simulate(parse(argc, argv, true));
        else
            throw std::invalid_argument("Use generate, ensemble or simulate. See --help.");
    }
    catch (const std::exception& error)
    {
        std::cerr << "Atomsphere: " << error.what() << '\n';
        return 1;
    }
}
