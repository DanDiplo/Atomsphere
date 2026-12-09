#include "core/Harmony.h"
#include "core/MidiFile.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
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

Options parse(int argc, char** argv, bool simulate)
{
    Options options;
    auto& settings = options.harmony;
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

void generateEnsemble(int argc, char** argv)
{
    const auto presets = ensemblePresets();
    const Preset* preset = &presets.front();
    PerformanceControls controls;
    int bars = 128;
    int bpm = 64;
    std::filesystem::path output;
    for (int i = 2; i < argc; i += 2)
    {
        const std::string_view option = argv[i];
        if (i + 1 == argc)
            throw std::invalid_argument("Missing value for " + std::string(option));
        const std::string_view value = argv[i + 1];
        if (option == "--output")         output = value;
        else if (option == "--bars")      bars = number<int>(value, option);
        else if (option == "--bpm")       bpm = number<int>(value, option);
        else if (option == "--energy")    controls.energy = number<int>(value, option);
        else if (option == "--space")     controls.space = number<int>(value, option);
        else if (option == "--evolution") controls.evolution = number<int>(value, option);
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
    if (output.empty())
        throw std::invalid_argument("Ensemble requires --output.");
    if (bpm < 20 || bpm > 240)
        throw std::invalid_argument("Use 20 to 240 BPM.");
    for (const int value : { controls.energy, controls.space, controls.evolution })
        if (value < 0 || value > 100)
            throw std::invalid_argument("Energy, Space and Evolution must be in the range 0 to 100.");

    const auto score = composeEnsemble(*preset, bars);
    writeMidi(output, encodeEnsembleMidi(score, controls, bpm));
    std::cout << "Wrote " << output.string() << " (" << preset->name << ", " << bars << " bars, "
              << bpm << " BPM, six Orbital tracks)\n";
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
