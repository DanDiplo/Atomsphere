#include "plugin/OrbitalEditor.h"
#include "plugin/DrumTemplateStore.h"
#include "plugin/ConductorParameters.h"
#include "core/Genesis.h"
#include "plugin/TakeRecorder.h"
#include "core/Modulation.h"
#include "core/Journey.h"
#include "core/Foreground.h"
#include "core/GrooveEngine.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace
{
using namespace atomsphere;
using namespace atomsphere::plugin;
constexpr auto stateType = "AtomsphereState";
constexpr auto generateId = "generateNotes";
constexpr auto ccProbeId = "sendTestCc";
constexpr auto presetId = "preset";
constexpr auto energyId = "energy";
constexpr auto spaceId = "space";
constexpr auto evolutionId = "evolution";
constexpr int scoreBars = 512;
constexpr double sampleTolerance = 1.0e-6;

juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout parameters;
    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { generateId, 1 }, "Generate notes", true));
    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ccProbeId, 1 }, "Send test CC1", false));

    juce::StringArray choices;
    for (const auto& preset : ensemblePresets())
        choices.add(displayText(preset.name));
    parameters.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { presetId, 1 }, "Preset", choices, 0));
    juce::StringArray roots { "Preset root" };
    for (const auto* name : rootNames)
        roots.add(name);
    juce::StringArray modes { "Preset scale" };
    for (const auto& scale : scales())
        modes.add(displayText(scale.name));
    parameters.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { rootOverrideId, 2 }, "Tonal root", roots, 0));
    parameters.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { scaleOverrideId, 2 }, "Scale", modes, 0));

    const PerformanceControls defaults;
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { energyId, 1 }, "Energy", 0, 100, defaults.energy));
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { spaceId, 1 }, "Space", 0, 100, defaults.space));
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { evolutionId, 1 }, "Evolution", 0, 100, defaults.evolution));
    const auto harmonyText = juce::AudioParameterIntAttributes()
        .withStringFromValueFunction([](int value, int) {
            return value == usePresetHarmony ? juce::String("Preset") : juce::String(value);
        })
        .withValueFromStringFunction([](const juce::String& value) {
            return value.trim().equalsIgnoreCase("Preset") ? usePresetHarmony : value.getIntValue();
        });
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { tensionId, 3 }, "Tension", usePresetHarmony, 100, usePresetHarmony, harmonyText));
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { gravityId, 3 }, "Gravity", usePresetHarmony, 100, usePresetHarmony, harmonyText));
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { "genesisSeed", 1 }, "Genesis seed", 0, 999999, 84291));
    parameters.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "captureLength", 1 }, "Capture window",
        juce::StringArray { "Last 5 min", "Last 10 min", "Last 30 min", "Last 60 min" }, 0));
    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "reducedMotion", 1 }, "Reduced motion", false));
    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "journeyEnabled", 1 }, "Journey", false));
    parameters.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID { "journeyMinutes", 1 }, "Journey minutes", 1, 60, defaultJourneyMinutes));

    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { conductorEnabledId, 1 }, "Conductor enabled", false));
    juce::StringArray midiChannels { "Omni" };
    for (int channel = 1; channel <= 16; ++channel)
        midiChannels.add("Channel " + juce::String(channel));
    parameters.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { conductorChannelId, 1 }, "Conductor input channel", midiChannels, 16));

    juce::StringArray types;
    for (const auto& route : layerRoutes)
        types.add(displayText(route.name));
    juce::StringArray variations;
    for (int i = 1; i <= orbitalVariations; ++i)
        variations.add(juce::String(i));
    juce::StringArray waveforms;
    for (const auto* name : modulationShapeNames)
        waveforms.add(name);
    juce::StringArray drumGrooves { "Use legacy variation" };
    juce::StringArray drumRhythms { "Use Drum groove" };
    juce::StringArray motifStyles, pulseStyles;
    for (const auto* name : motifStyleNames)
        motifStyles.add(name);
    for (const auto* name : pulseStyleNames)
        pulseStyles.add(name);
    for (int index = 0; index < drumGrooveCount; ++index)
        (index < legacyDrumGrooveCount ? drumGrooves : drumRhythms).add(drumGrooveNames[index]);

    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
    {
        const bool populated = slot < defaultLayerCount;
        const int channel = static_cast<int>(slot + 1);
        const int type = slot < layerRoutes.size() ? static_cast<int>(slot) : static_cast<int>(Layer::drone);
        const auto prefix = "Orbital " + juce::String(static_cast<int>(slot + 1)) + " ";
        const auto id = [slot](Setting setting) { return juce::ParameterID { parameterId(slot, setting), 1 }; };
        parameters.add(std::make_unique<juce::AudioParameterBool>(id(Setting::enabled), prefix + "Enabled", populated));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(id(Setting::type), prefix + "Generator", types, type));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::channel), prefix + "MIDI channel", 1, 16, channel));
        parameters.add(std::make_unique<juce::AudioParameterBool>(id(Setting::solo), prefix + "Solo", false));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::density), prefix + "Density", 0, 100, 100));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::octave), prefix + "Octave", -2, 2, 0));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::velocity), prefix + "Velocity trim", -24, 24, 0));
        parameters.add(std::make_unique<juce::AudioParameterBool>(id(Setting::locked), prefix + "Lock variation", false));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(id(Setting::variation), prefix + "Variation", variations, 0));
        parameters.add(std::make_unique<juce::AudioParameterBool>(id(Setting::ccEnabled), prefix + "CC modulation", false));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::ccNumber), prefix + "CC number", 1, 119, 1));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::ccMinimum), prefix + "CC low", 0, 127, 32));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::ccMaximum), prefix + "CC high", 0, 127, 96));
        parameters.add(std::make_unique<juce::AudioParameterInt>(id(Setting::ccPeriod), prefix + "CC period", 1, 128, 32));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(id(Setting::ccShape), prefix + "CC waveform", waveforms, 0));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(id(Setting::drumGroove), prefix + "Drum groove", drumGrooves, 0));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(id(Setting::drumRhythm), prefix + "Drum style", drumRhythms, 0));
        for (std::size_t voice = 0; voice < drumVoices.size() - 1; ++voice)
            parameters.add(std::make_unique<juce::AudioParameterInt>(id(drumMappingSetting(voice)),
                prefix + drumVoices[voice].name + " MIDI note", -1, 127, drumVoices[voice].pitch));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { parameterId(slot, Setting::motifStyle), 4 }, prefix + "Motif style", motifStyles, 0));
        parameters.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { parameterId(slot, Setting::pulseStyle), 4 }, prefix + "Pulse style", pulseStyles, 0));
        parameters.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { parameterId(slot, Setting::thematicMotif), 5 }, prefix + "Thematic Motif", false));
        parameters.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { parameterId(slot, Setting::particleReplies), 6 }, prefix + "Reply to Motif", false));
    }
    parameters.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { directorId, 7 }, "Musical Director", false));
    // Append new parameters so existing host automation retains its indices and ranges.
    static_assert(drumVoices.back().pitch == drumCrash);
    juce::StringArray bassStyles { "Use Variation" };
    for (int i = orbitalVariations; i < bassStyleCount; ++i)
        bassStyles.add(bassStyleNames[i]);
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
    {
        const auto prefix = "Orbital " + juce::String(static_cast<int>(slot + 1)) + " ";
        parameters.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { parameterId(slot, Setting::bassStyle), 8 }, prefix + "Bass style", bassStyles, 0));
        parameters.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { parameterId(slot, Setting::crash), 8 }, prefix + "Crash MIDI note", -1, 127, drumCrash));
    }
    return parameters;
}

struct PresetScores
{
    std::array<EnsembleScore, orbitalVariations> variations;
    std::array<LayerScore, bassStyleCount> bassStyles;
    std::array<LayerScore, drumGrooveNames.size()> drumGrooves;
    std::array<std::array<LayerScore, orbitalVariations>, motifStyleNames.size() - 1> motifStyles;
    std::array<std::array<LayerScore, orbitalVariations>, motifStyleNames.size()> thematicMotifs;
    std::array<std::array<LayerScore, orbitalVariations>, pulseStyleNames.size() - 1> pulseStyles;

    const LayerScore& layer(Layer type, int variation, int style, bool thematic = false) const noexcept
    {
        if (type == Layer::bass)
            return bassStyles[variation];
        if (type == Layer::drums)
            return drumGrooves[variation];
        if (type == Layer::motif && thematic)
            return thematicMotifs[style][variation];
        if (style > 0)
        {
            if (type == Layer::motif)
                return motifStyles[style - 1][variation];
            if (type == Layer::pulse)
                return pulseStyles[style - 1][variation];
        }
        return variations[variation].layers[static_cast<std::size_t>(type)];
    }
};

PresetScores composeScores(const Preset& preset)
{
    auto settings = preset.harmony;
    settings.bars = scoreBars;
    const auto harmony = compose(settings);
    PresetScores scores{};
    for (int i = 0; i < orbitalVariations; ++i)
    {
        auto& variation = scores.variations[i];
        variation = composeEnsemble(preset, harmony, i);
        scores.bassStyles[i] = std::move(variation.layers[static_cast<std::size_t>(Layer::bass)]);
        scores.drumGrooves[i] = std::move(variation.layers[static_cast<std::size_t>(Layer::drums)]);
        for (std::size_t style = 1; style < motifStyleNames.size(); ++style)
            scores.motifStyles[style - 1][i] = composeMotifStyle(preset, harmony, static_cast<MotifStyle>(style), i);
        for (std::size_t style = 0; style < motifStyleNames.size(); ++style)
            scores.thematicMotifs[style][i] = composeThematicMotif(preset, harmony, static_cast<MotifStyle>(style), i);
        for (std::size_t style = 1; style < pulseStyleNames.size(); ++style)
            scores.pulseStyles[style - 1][i] = composePulseStyle(preset, harmony, static_cast<PulseStyle>(style), i);
    }
    for (int i = orbitalVariations; i < bassStyleCount; ++i)
        scores.bassStyles[i] = composeBassStyle(preset, harmony, static_cast<BassStyle>(i));
    for (int i = orbitalVariations; i < drumGrooveCount; ++i)
        scores.drumGrooves[i] = composeDrumGroove(preset, harmony, static_cast<DrumGroove>(i));
    return scores;
}

const std::vector<PresetScores>& scoreBank()
{
    static const auto bank = []
    {
        std::vector<PresetScores> scores;
        for (const auto& preset : ensemblePresets())
            scores.push_back(composeScores(preset));
        return scores;
    }();
    return bank;
}

class CustomScores final : private juce::Thread
{
public:
    explicit CustomScores(PerformanceStatus& status)
        : Thread("Atomsphere harmony"), performance(status) {}

    ~CustomScores() override
    {
        signalThreadShouldExit();
        notify();
        waitForThreadToExit(-1);
        delete offered.load();
        delete retired.load();
        delete waiting;
        delete active;
    }

    void start() { startThread(juce::Thread::Priority::low); }

    void request(const Tonality& selection) noexcept
    {
        requestedKey.store(selection.isFactory() ? -1 : selection.customKey(), std::memory_order_relaxed);
    }

    const PresetScores* get(Tonality selection, bool offline)
    {
        const auto* result = takeAvailable(selection);
        if (result != nullptr || !offline)
            return result;

        // An offline render can start before the worker has read restored state.
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 10'000.0;
        while (failedKey.load(std::memory_order_relaxed) != selection.customKey()
               && juce::Time::getMillisecondCounterHiRes() < deadline)
        {
            juce::Thread::sleep(2);
            if ((result = takeAvailable(selection)) != nullptr)
                break;
        }
        return result;
    }

private:
    struct Score { Tonality selection; PresetScores variations; };

    const PresetScores* takeAvailable(Tonality selection)
    {
        if (active != nullptr && active->selection == selection)
            return &active->variations;
        if (retired.load(std::memory_order_acquire) == nullptr)
        {
            if (waiting == nullptr || waiting->selection != selection)
                if (auto* next = offered.exchange(nullptr, std::memory_order_acq_rel))
                    retired.store(std::exchange(waiting, next), std::memory_order_release);
            if (waiting != nullptr && waiting->selection == selection && retired.load(std::memory_order_acquire) == nullptr)
            {
                retired.store(std::exchange(active, std::exchange(waiting, nullptr)), std::memory_order_release);
                return &active->variations;
            }
        }
        return nullptr;
    }

    void run() override
    {
        using Status = PerformanceStatus::HarmonyState;
        int lastKey = -1;
        while (!threadShouldExit())
        {
            delete retired.exchange(nullptr, std::memory_order_acq_rel);
            const int key = requestedKey.load(std::memory_order_relaxed);
            if (key != lastKey)
            {
                lastKey = key;
                failedKey.store(-1, std::memory_order_relaxed);
                if (key < 0)
                    performance.harmonyState.store(Status::ready, std::memory_order_relaxed);
                else
                {
                    performance.harmonyState.store(Status::preparing, std::memory_order_relaxed);
                    try
                    {
                        const auto selection = Tonality::fromCustomKey(key);
                        auto palette = ensemblePresets()[selection.preset];
                        palette.harmony.root = selection.root;
                        palette.harmony.scale = scales()[selection.scale];
                        palette.harmony.tension = selection.tension;
                        palette.harmony.gravity = selection.gravity;
                        auto score = std::make_unique<Score>(Score { selection, composeScores(palette) });
                        delete offered.exchange(score.release(), std::memory_order_acq_rel);
                        performance.harmonyState.store(Status::ready, std::memory_order_relaxed);
                    }
                    catch (const std::exception&)
                    {
                        failedKey.store(key, std::memory_order_relaxed);
                        performance.harmonyState.store(Status::unavailable, std::memory_order_relaxed);
                    }
                }
            }
            wait(25);
        }
    }

    PerformanceStatus& performance;
    std::atomic<Score*> offered { nullptr }, retired { nullptr };
    std::atomic<int> requestedKey { -1 };
    std::atomic<int> failedKey { -1 };
    Score* waiting = nullptr;
    Score* active = nullptr;
};

struct Routing
{
    int type = 0;
    int channel = 1;
    int octave = 0;
    int variation = 0;
    bool enabled = false;
    int style = 0;
    bool thematic = false;
    std::array<int, drumVoices.size()> kit{};
    std::uint64_t templateRevision = 0;
    bool operator==(const Routing&) const = default;
};

struct Playback
{
    Routing route;
    int density = 100;
    int velocityTrim = 0;
    bool locked = false;
    bool replies = false;
    const PreparedDrumTemplate* drumTemplate = nullptr;
};

struct PlayingParts
{
    const LayerScore* pulse = nullptr;
    MusicalDirector director;
    bool directed = false;
};

struct Modulation
{
    int channel = 0;
    int number = 0;
    int minimum = 0;
    int maximum = 0;
    int period = 0;
    ModulationShape shape = ModulationShape::triangle;
    bool operator==(const Modulation&) const = default;
};

struct HeldNote
{
    std::size_t index = 0;
    int pitch = -1;
    int channel = 1;
};

struct PendingBoundary
{
    const LayerScore* score;
    NoteBoundary boundary;
    std::size_t slot;
    int sample;
    std::int64_t tick;
};

class AtomsphereProcessor final : public juce::AudioProcessor, private ConductorActions, private juce::Timer
{
    using Position = juce::Optional<juce::AudioPlayHead::PositionInfo>;

public:
    AtomsphereProcessor()
        : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
            for (std::size_t setting = 0; setting < slotSettings; ++setting)
                slotParameters[slot][setting] = state.getRawParameterValue(parameterId(slot, static_cast<Setting>(setting)));
        customScores.start();
        startTimerHz(30);
    }

    ~AtomsphereProcessor() override { stopTimer(); }
    const juce::String getName() const override { return "Atomsphere"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool hasEditor() const override { return true; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    juce::AudioProcessorEditor* createEditor() override
    {
        return new OrbitalEditor(*this, state, activity, recorder, performance, drumTemplates, conductorState);
    }

    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        const auto output = layout.getMainOutputChannelSet();
        return layout.getMainInputChannelSet().isDisabled()
            && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay(double sampleRate, int) override
    {
        samplesPerSecond = sampleRate;
        sliceMidi.ensureSize(16'384);
        barMidi.ensureSize(16'384);
        releaseResources();
    }

    void releaseResources() override
    {
        recorder.closeHeldNotes();
        active = {};
        owners = {};
        nextTick.reset();
        conductor.reset();
        conductorNextBeat.reset();
        journeyOrigin.reset();
        startJourneyOnPlay = false;
        activity.store(0, std::memory_order_relaxed);
        performance.chord.store(nullptr, std::memory_order_relaxed);
        performance.phase.store(-1, std::memory_order_relaxed);
    }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();
        const auto samples = audio.getNumSamples();
        if (samples == 0)
        {
            midi.clear();
            return;
        }

        const auto* playHead = getPlayHead();
        const auto position = playHead != nullptr ? playHead->getPosition()
                                                  : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
        const bool enabled = read(conductorEnabled) != 0;
        if (enabled != conductorActive)
        {
            conductor.reset();
            conductorNextBeat.reset();
            journeyOrigin.reset();
            startJourneyOnPlay = false;
            if (enabled)
                conductor.rebase();
            conductorActive = enabled;
        }
        if (enabled)
        {
            if (rebaseConductor.exchange(false, std::memory_order_acq_rel))
                conductor.rebase();
            conductorParameters.sync(conductor);
        }
        if (enabled || conductorState.learning.load(std::memory_order_relaxed) >= 0)
            renderWithConductor(samples, position, midi);
        else
        {
            midi.clear();
            publishConductorStatus();
            renderSlice(samples, position, midi);
        }
    }

    void renderSlice(int samples, const Position& position, juce::MidiBuffer& midi)
    {
        const double beat = position ? position->getPpqPosition().orFallback(0.0) : 0.0;
        const double tempo = position ? position->getBpm().orFallback(0.0) : 0.0;
        if (!position || !position->getIsPlaying() || !std::isfinite(beat) || std::abs(beat) > 1.0e9
            || !std::isfinite(tempo) || tempo <= 0.0 || tempo > 1000.0 || !std::isfinite(samplesPerSecond)
            || samplesPerSecond < 1000.0)
        {
            renderSegment(samples, position, midi);
            return;
        }

        const double beatStep = tempo / (60.0 * samplesPerSecond);
        for (int offset = 0; offset < samples;)
        {
            const double at = beat + offset * beatStep;
            const double nextBar = (std::floor((at + beatStep * sampleTolerance) / beatsPerBar) + 1) * beatsPerBar;
            const double toBar = (nextBar - at) / beatStep;
            const int length = toBar < samples - offset
                ? std::max(1, static_cast<int>(std::ceil(toBar - sampleTolerance))) : samples - offset;
            if (offset == 0)
                renderSegment(length, position, midi);
            else
            {
                barMidi.clear();
                renderSegment(length, positionAtSample(position, offset, beatStep), barMidi);
                midi.addEvents(barMidi, 0, -1, offset);
            }
            offset += length;
        }
    }

    void renderSegment(int samples, const Position& position, juce::MidiBuffer& midi)
    {
        const TakeRecorder::Block capture(recorder, !isNonRealtime());
        if (std::exchange(markCaptureRequested, false))
            recorder.event(0, captureMarker);
        const bool panicked = std::exchange(panicRequested, false);
        if (panicked)
            for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
                stopSlot(slot, midi, 0);
        if (!position || !position->getIsPlaying() || effective(Control::generate, generate) == 0)
        {
            pendingHarmony.reset();
            customScores.request(currentTonality());
            stop(midi);
            return;
        }

        const auto ppq = position->getPpqPosition();
        const auto bpm = position->getBpm();
        if (!ppq || !bpm || !std::isfinite(*ppq) || std::abs(*ppq) > 1.0e9 || !std::isfinite(*bpm)
            || *bpm <= 0.0 || *bpm > 1000.0 || !std::isfinite(samplesPerSecond) || samplesPerSecond < 1000.0)
        {
            stop(midi);
            return;
        }

        const double begin = *ppq * ticksPerBeat;
        const double step = *bpm * ticksPerBeat / (60.0 * samplesPerSecond);
        const bool continuous = nextTick && std::abs(begin - *nextTick) <= 2.0 * step;
        const auto first = static_cast<std::int64_t>(std::floor(begin - step + step * sampleTolerance)) + 1;
        const auto firstPlayable = std::max<std::int64_t>(0, first);
        const auto bar = firstPlayable / ticksPerBar;
        const auto requested = currentTonality();
        const bool samePresetAndKey = playingScores != nullptr && requested.samePresetAndKey(playingTonality);
        if (!continuous || !samePresetAndKey || requested == playingTonality || requested.isFactory())
            pendingHarmony.reset();
        customScores.request(pendingHarmony.value_or(requested));
        if (requested != playingTonality && (!samePresetAndKey || !continuous || bar != previousBar))
        {
            const auto candidate = pendingHarmony.value_or(requested);
            const auto* available = candidate.isFactory() ? &scores[candidate.preset] : customScores.get(candidate, isNonRealtime());
            if (available != nullptr)
            {
                playingScores = available;
                playingTonality = candidate;
                pendingHarmony.reset();
            }
            else if (samePresetAndKey && continuous)
                pendingHarmony = candidate; // Give moving controls a stable value to prepare for the next bar.
        }
        const bool newBar = bar != previousBar;
        previousBar = bar;
        if (playingScores == nullptr || !requested.samePresetAndKey(playingTonality))
        {
            stop(midi);
            return;
        }
        const auto& variations = playingScores->variations;
        const int cycleLength = variations.front().totalTicks;
        const PerformanceControls controls { effective(Control::energy, energy), effective(Control::space, space),
                                             effective(Control::evolution, evolution) };
        const bool probeCc1 = read(ccProbe) != 0;
        const bool inJourney = effective(Control::journey, journeyEnabled) != 0;
        JourneyBlock journey;
        int playableSamples = samples;
        if (inJourney)
        {
            const auto hostSeconds = position->getTimeInSeconds();
            const auto hostSamples = position->getTimeInSamples();
            if ((!hostSeconds && !hostSamples) || (hostSeconds && !std::isfinite(*hostSeconds)))
            {
                stop(midi);
                return;
            }
            journey = { (hostSeconds ? *hostSeconds : *hostSamples / samplesPerSecond) - journeyOrigin.value_or(0.0),
                        60.0 * read(journeyMinutes), 60.0 / (*bpm * ticksPerBeat),
                        static_cast<std::uint32_t>(effective(Control::seed, genesisSeed)) };
            if (journey.seconds >= journey.duration)
            {
                stop(midi);
                performance.journeyPercent.store(100, std::memory_order_relaxed);
                performance.phase.store(static_cast<int>(JourneyPhase::dissolution), std::memory_order_relaxed);
                return;
            }
            const double progress = std::max(0.0, journey.seconds / journey.duration);
            performance.journeyPercent.store(static_cast<int>(progress * 100.0), std::memory_order_relaxed);
            performance.phase.store(static_cast<int>(journeyPhase(progress)), std::memory_order_relaxed);
            const double untilEnd = (journey.duration - journey.seconds) * samplesPerSecond;
            if (untilEnd < samples)
                playableSamples = std::clamp(static_cast<int>(std::ceil(untilEnd - sampleTolerance)), 0, samples);
        }
        else
            performance.phase.store(-1, std::memory_order_relaxed);
        if (begin >= 0)
        {
            const auto& chords = variations.front().chords;
            const int bar = static_cast<int>(std::fmod(begin, cycleLength)) / ticksPerBar;
            const auto chord = std::prev(std::ranges::upper_bound(chords, bar, {}, &ChordSpan::startBar));
            performance.chord.store(displayChord(chord->chord), std::memory_order_relaxed);
        }
        else
        {
            performance.chord.store(nullptr, std::memory_order_relaxed);
        }
        performance.tempoTenths.store(static_cast<int>(std::lround(*bpm * 10.0)), std::memory_order_relaxed);
        const auto signature = position->getTimeSignature();
        const int numerator = signature ? std::clamp(signature->numerator, 1, 255) : 4;
        const unsigned denominator = signature ? static_cast<unsigned>(std::max(1, signature->denominator)) : 4u;
        const int denominatorPower = std::has_single_bit(denominator) ? std::min(7, std::countr_zero(denominator)) : 2;
        const auto tempo = static_cast<unsigned>(std::clamp(std::llround(60'000'000.0 / std::max(3.58, *bpm)), 1LL, 0xff'ffffLL));
        recorder.timing(playableSamples, samplesPerSecond, step, tempo, numerator, denominatorPower);
        const bool harmonyChanged = playingTonality != previousTonality;
        const bool restart = !continuous || !playingTonality.samePresetAndKey(previousTonality)
            || inJourney != wasInJourney || (inJourney && journey.seed != currentJourneySeed);
        previousTonality = playingTonality;
        wasInJourney = inJourney;
        currentJourneySeed = journey.seed;
        nextTick = begin + samples * step;

        const auto last = static_cast<std::int64_t>(std::floor(begin + (playableSamples - 1 + sampleTolerance) * step));
        const auto playbacks = readSlots(drumTemplates.play());
        PlayingParts parts;
        parts.directed = read(directorEnabled) != 0;
        parts.director.chords = variations.front().chords;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const auto& playback = playbacks[slot];
            const auto& route = playback.route;
            if (!route.enabled || playback.density == 0)
                continue;
            const auto layer = static_cast<Layer>(route.type);
            if (parts.directed || layer == Layer::motif)
            {
                const auto& score = playback.drumTemplate ? playback.drumTemplate->score
                    : playingScores->layer(layer, route.variation, route.style, route.thematic);
                parts.director.parts[slot] = { layer, &score, playback.density, route.octave, playback.locked };
            }
            if (layer == Layer::pulse && !parts.pulse && controls.space >= 40 && playback.density >= 50)
                parts.pulse = &playingScores->layer(layer, route.variation, route.style);
        }
        if (parts.directed && (newBar || restart || harmonyChanged || !wasDirected))
        {
            auto clock = journey;
            clock.seconds += (firstPlayable - begin) * journey.secondsPerTick;
            const auto direction = parts.director.at(static_cast<int>(firstPlayable % cycleLength), controls, clock);
            performance.focus.store(direction.focus, std::memory_order_relaxed);
        }
        wasDirected = parts.directed;
        const bool inTail = inJourney && journey.seconds >= journeyTailStart(journey.duration);

        std::array<bool, orbitalSlots> changed{};
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const auto routing = playbacks[slot].route;
            changed[slot] = restart || routing != previousRouting[slot]
                || (harmonyChanged && routing.type != static_cast<int>(Layer::drums));
            if (changed[slot])
                stopSlot(slot, midi, 0);
            previousRouting[slot] = routing;
        }
        const auto lead = std::ranges::find_if(playbacks, [](const auto& playback) {
            return playback.route.enabled && playback.route.type == static_cast<int>(Layer::motif) && playback.density > 0;
        });
        const auto responder = std::ranges::find_if(playbacks, [](const auto& playback) {
            return playback.route.enabled && playback.replies && !playback.locked && playback.density > 0;
        });
        const auto leadSlot = static_cast<std::size_t>(lead - playbacks.begin());
        const auto replySlot = static_cast<std::size_t>(responder - playbacks.begin());
        if (leadSlot != replyLead || replySlot != replyOrbital || (leadSlot < orbitalSlots && changed[leadSlot])
            || (replySlot < orbitalSlots && changed[replySlot]))
            particleReplies = {};
        replyLead = leadSlot;
        replyOrbital = replySlot;
        const unsigned cc1Channels = playableSamples > 0
            ? modulate(playbacks, restart, begin, step, firstPlayable, last, playableSamples, midi) : 0;
        const auto sendProbe = [probeCc1, cc1Channels](const Routing& route)
        {
            return probeCc1 && (cc1Channels & (1u << (route.channel - 1))) == 0;
        };

        // These slots can share a MIDI destination, so merge their events before updating note ownership.
        std::array<PendingBoundary, 256> pending{};
        std::size_t count = 0;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const auto routing = playbacks[slot].route;
            if (!routing.enabled)
                continue;
            const auto* drumTemplate = playbacks[slot].drumTemplate;
            const auto& track = drumTemplate != nullptr ? drumTemplate->score
                : playingScores->layer(static_cast<Layer>(routing.type), routing.variation, routing.style, routing.thematic);
            const int trackCycle = drumTemplate != nullptr ? drumTemplate->cycleTicks : cycleLength;
            if (!panicked && changed[slot] && first >= 0 && playableSamples > 0 && (!inTail || playbacks[slot].locked)
                && routing.type != static_cast<int>(Layer::drums))
                chase(track, slot, static_cast<int>(first % cycleLength), playbacks[slot], controls, journey, parts, sendProbe(routing), midi);
            if (firstPlayable > last)
                continue;

            // Preceding-cycle releases can share a tick with the next cycle's first note-ons.
            const auto firstCycle = std::max<std::int64_t>(0, firstPlayable - 1) / trackCycle * trackCycle;
            for (auto cycle = firstCycle; cycle <= last; cycle += trackCycle)
            {
                auto event = std::ranges::lower_bound(track.boundaries, firstPlayable - cycle, {}, &NoteBoundary::tick);
                for (; event != track.boundaries.end() && event->tick <= last - cycle; ++event)
                {
                    if (count == pending.size())
                    {
                        stop(midi);
                        return;
                    }
                    const auto sample = static_cast<int>(std::ceil((cycle + event->tick - begin) / step - sampleTolerance));
                    pending[count++] = { &track, *event, slot, std::clamp(sample, 0, samples - 1), cycle + event->tick };
                }
            }
        }

        auto scheduled = std::span(pending).first(count);
        std::ranges::sort(scheduled, [](const auto& a, const auto& b) {
            if (a.sample != b.sample) return a.sample < b.sample;
            if (a.boundary.onset != b.boundary.onset) return a.boundary.onset < b.boundary.onset;
            if (a.slot != b.slot) return a.slot < b.slot;
            return a.boundary.note < b.boundary.note;
        });
        for (const auto& event : scheduled)
        {
            releaseJourneyTail(playbacks, journey, event.sample, midi);
            const auto& playback = playbacks[event.slot];
            const auto layer = static_cast<Layer>(playback.route.type);
            if (event.boundary.onset)
            {
                if (!panicked || event.sample > 0)
                    startNote(*event.score, event.boundary.note, event.slot, event.sample,
                              playback, controls, journey, parts, 0, sendProbe(playback.route), midi, event.tick);
            }
            else if (playback.locked || !sustainsThroughJourneyTail(layer) || !inJourney
                     || journey.seconds + event.sample / samplesPerSecond < journeyTailStart(journey.duration))
                endNote(event.boundary.note, event.slot, event.sample, midi);
        }
        if (playableSamples > 0)
            releaseJourneyTail(playbacks, journey, playableSamples - 1, midi);
        if (playableSamples < samples)
        {
            stop(midi, playableSamples);
            performance.journeyPercent.store(100, std::memory_order_relaxed);
            performance.phase.store(static_cast<int>(JourneyPhase::dissolution), std::memory_order_relaxed);
        }
        publishActivity();
    }

    void processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        const TakeRecorder::Block capture(recorder, !isNonRealtime());
        audio.clear();
        midi.clear();
        conductor.reset();
        conductorNextBeat.reset();
        journeyOrigin.reset();
        startJourneyOnPlay = false;
        if (audio.getNumSamples() > 0)
            stop(midi);
    }

    void getStateInformation(juce::MemoryBlock& data) override
    {
        if (const auto xml = state.copyState().createXml())
        {
            appendDrumTemplates(*xml, drumTemplates.snapshot());
            xml->createNewChildElement(conductorTag)->addTextElement(encodeConductorProfile(conductorState.snapshot()));
            copyXmlToBinary(*xml, data);
        }
    }

    void setStateInformation(const void* data, int size) override
    {
        if (const auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName(stateType))
            try
            {
                auto templates = decodeDrumTemplates(*xml);
                auto profile = factoryControls(false);
                if (const auto* child = xml->getChildByName(conductorTag))
                {
                    auto decoded = decodeConductorProfile(child->getAllSubText());
                    if (!decoded)
                        return;
                    profile = std::move(*decoded);
                }
                xml->deleteAllChildElementsWithTagName(conductorTag);
                xml->deleteAllChildElementsWithTagName(drumTemplateTag);
                auto restored = juce::ValueTree::fromXml(*xml);
                const auto restoreDefaultIfMissing = [&](const juce::String& id, int value) {
                    if (!restored.getChildWithProperty("id", id).isValid())
                    {
                        juce::ValueTree parameter("PARAM");
                        parameter.setProperty("id", id, nullptr);
                        parameter.setProperty("value", value, nullptr);
                        restored.appendChild(parameter, nullptr);
                    }
                };
                for (const auto* id : { tensionId, gravityId })
                    restoreDefaultIfMissing(id, usePresetHarmony);
                restoreDefaultIfMissing(directorId, 0);
                for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
                {
                    restoreDefaultIfMissing(parameterId(slot, Setting::crash), drumCrash);
                    for (const auto style : { Setting::motifStyle, Setting::pulseStyle, Setting::thematicMotif,
                                              Setting::particleReplies, Setting::bassStyle })
                        restoreDefaultIfMissing(parameterId(slot, style), 0);
                }
                conductorParameters.discard();
                state.replaceState(restored);
                drumTemplates.replace(std::move(templates));
                conductorState.replace(profile);
                rebaseConductor.store(true, std::memory_order_release);
            }
            catch (const std::exception&)
            {
                // A corrupt project chunk leaves the last valid state playable.
            }
    }

private:
    Position positionAtSample(Position position, int offset, double beatStep) const
    {
        if (offset != 0 && position)
        {
            if (const auto ppq = position->getPpqPosition())
                position->setPpqPosition(*ppq + offset * beatStep);
            if (const auto seconds = position->getTimeInSeconds())
                position->setTimeInSeconds(*seconds + offset / samplesPerSecond);
            if (const auto sample = position->getTimeInSamples())
                position->setTimeInSamples(*sample + offset);
        }
        return position;
    }

    void timerCallback() override
    {
        if (!isNonRealtime())
            conductorParameters.flush();
    }

    void valueChanged(ControlTarget target, int value, int hostValue) noexcept override
    {
        if (!isNonRealtime())
            conductorParameters.publish(target, value, hostValue);
    }

    void publishConductorStatus() noexcept
    {
        if (conductorActive)
            for (std::size_t index = 0; index < controlValueCount; ++index)
            {
                const auto kind = index / orbitalSlots;
                const auto slot = index % orbitalSlots;
                if (slot == 0 || controlInfo[kind].perSlot)
                    conductorState.effective[index].store(conductor.value({ static_cast<Control>(kind), static_cast<int>(slot) }),
                                                          std::memory_order_relaxed);
            }
        conductorState.active.store(conductorActive, std::memory_order_relaxed);
        conductorState.pending.store(static_cast<int>(conductor.pending()), std::memory_order_relaxed);
        const auto target = conductor.nextPending();
        conductorState.nextTarget.store(target ? static_cast<int>(target->index()) : -1, std::memory_order_relaxed);
        conductorState.ramps.store(static_cast<int>(conductor.rampCount()), std::memory_order_relaxed);
        conductorState.overflow.store(conductor.overflowed(), std::memory_order_relaxed);
    }

    std::optional<double> nextChordBeat(double beat)
    {
        const auto selected = currentTonality();
        const auto* palette = selected.samePresetAndKey(playingTonality) ? playingScores
            : selected.isFactory() ? &scores[selected.preset] : nullptr;
        if (palette == nullptr || beat < 0.0)
            return {};
        const auto& score = palette->variations.front();
        const double length = score.totalTicks / static_cast<double>(ticksPerBeat);
        const double cycle = std::floor(beat / length) * length;
        const int bar = static_cast<int>((beat - cycle) / beatsPerBar);
        const auto next = std::ranges::upper_bound(score.chords, bar, {}, &ChordSpan::startBar);
        return cycle + (next == score.chords.end() ? length : next->startBar * beatsPerBar);
    }

    void renderWithConductor(int samples, const Position& position, juce::MidiBuffer& midi)
    {
        const int channel = read(conductorChannel);
        const bool profileChanged = conductorState.copyMappings(mappingVersion, mappingCache, mappingCount);
        if (profileChanged || channel != configuredChannel)
        {
            conductor.configure(std::span(mappingCache).first(mappingCount), channel);
            configuredChannel = channel;
        }
        if (conductorState.cancel.exchange(false, std::memory_order_acq_rel))
            conductor.cancelPending();

        const double secondsPerSample = 1.0 / std::max(samplesPerSecond, 1000.0);
        const double beat = position ? position->getPpqPosition().orFallback(0.0) : 0.0;
        const double tempo = position ? position->getBpm().orFallback(0.0) : 0.0;
        const bool playing = position && position->getIsPlaying() && position->getPpqPosition()
            && std::isfinite(beat) && std::abs(beat) <= 1.0e9
            && std::isfinite(tempo) && tempo > 0.0 && tempo <= 1000.0;
        const double beatStep = playing ? tempo * secondsPerSample / 60.0 : 0.0;
        const double songSeconds = position ? position->getTimeInSeconds().orFallback(
            position->getTimeInSamples().orFallback(0) * secondsPerSample) : 0.0;

        const bool jump = playing && (!conductorNextBeat || std::abs(beat - *conductorNextBeat) > 2.0 * beatStep);
        if (jump || (!playing && conductorNextBeat))
        {
            conductor.reset();
            if (isNonRealtime())
            {
                conductor.rebase();
                conductorParameters.sync(conductor);
            }
            journeyOrigin.reset();
        }
        if (playing && startJourneyOnPlay)
        {
            journeyOrigin = songSeconds;
            startJourneyOnPlay = false;
        }
        conductorNextBeat = playing ? std::optional<double>(beat + samples * beatStep) : std::nullopt;

        struct AtSample { int sample; ControlInput input; };
        std::array<AtSample, 256> inputs;
        std::size_t count = 0;
        bool overrun = false;
        const bool learning = conductorState.learning.load(std::memory_order_acquire) >= 0;
        std::optional<ControlInput> lastFiltered;
        for (const auto event : midi)
        {
            if (event.numBytes < 3)
                continue;
            const int type = event.data[0] & 0xf0;
            const int sourceChannel = (event.data[0] & 15) + 1;
            if (type != 0x80 && type != 0x90 && type != 0xb0)
                continue;
            const ControlInput input { type == 0xb0 ? MidiControlType::cc : MidiControlType::note,
                sourceChannel, event.data[1], event.data[2], type == 0x80 || (type == 0x90 && event.data[2] == 0) };
            // Learn from the incoming MIDI before applying the performance channel filter.
            if (learning)
            {
                conductorState.observe(input, true);
                continue;
            }
            if (channel != 0 && sourceChannel != channel)
            {
                lastFiltered = input;
                continue;
            }
            lastFiltered.reset();
            if (count == inputs.size())
            {
                overrun = true;
                break;
            }
            inputs[count++] = { std::clamp(event.samplePosition, 0, samples - 1), input };
        }
        midi.clear();
        const ControlClock origin { playing ? beat : 0.0, std::isfinite(songSeconds) ? songSeconds : 0.0,
                                    conductorElapsed, playing };
        conductorElapsed += samples * secondsPerSample;
        if (overrun)
        {
            conductor.reset();
            panicRequested = conductorActive;
            publishConductorStatus();
            conductorState.overflow.store(true, std::memory_order_relaxed);
            renderSlice(samples, position, midi);
            return;
        }

        std::size_t nextInput = 0;
        for (int offset = 0; offset < samples;)
        {
            auto clock = origin;
            clock.beat += offset * beatStep;
            clock.seconds += offset * secondsPerSample;
            clock.elapsed += offset * secondsPerSample;
            conductor.advance(clock);
            while (nextInput < count && inputs[nextInput].sample == offset)
            {
                const auto input = inputs[nextInput++].input;
                if (conductorState.observe(input, true) || !conductorActive)
                    continue;
                if (clock.playing)
                {
                    clock.nextChord = nextChordBeat(clock.beat);
                    clock.nextPhase.reset();
                    if (conductor.value({ Control::journey }) != 0)
                    {
                        const double duration = 60.0 * read(journeyMinutes);
                        const double start = journeyOrigin.value_or(0.0);
                        const auto next = std::ranges::upper_bound(journeyPhaseEnds, (clock.seconds - start) / duration + 1.0e-8);
                        if (next != journeyPhaseEnds.end())
                            clock.nextPhase = start + *next * duration;
                    }
                }
                conductor.receive(input, clock);
            }
            const int next = std::min(nextInput < count ? inputs[nextInput].sample : samples,
                                      std::max(offset + 1, conductor.nextSample(origin, beatStep, secondsPerSample, samples)));
            sliceMidi.clear();
            renderSlice(next - offset, positionAtSample(position, offset, beatStep), sliceMidi);
            midi.addEvents(sliceMidi, 0, -1, offset);
            offset = next;
        }
        if (lastFiltered)
            conductorState.observe(*lastFiltered, false);
        publishConductorStatus();
    }

    void regenerate(int slot) noexcept
    {
        if (conductor.value({ Control::lock, slot }) != 0)
            return;
        if (read(slot, Setting::type) == static_cast<int>(Layer::drums))
        {
            const auto* templates = drumTemplates.play();
            if (templates != nullptr && (*templates)[slot])
                return;
            const int current = static_cast<int>(drumGrooveFor(conductor.value({ Control::drumGroove, slot }),
                conductor.value({ Control::variation, slot }), conductor.value({ Control::drumStyle, slot })));
            setGroove(slot, (current + 1) % drumGrooveCount);
        }
        else if (read(slot, Setting::type) == static_cast<int>(Layer::bass))
        {
            const int current = bassStyleFor(conductor.value({ Control::variation, slot }),
                                             conductor.value({ Control::bassStyle, slot }));
            setBassStyle(slot, (current + 1) % bassStyleCount);
        }
        else
            conductor.set({ Control::variation, slot }, (conductor.value({ Control::variation, slot }) + 1) % orbitalVariations);
    }

    void setBassStyle(int slot, int style) noexcept
    {
        if (style < orbitalVariations)
            conductor.set({ Control::variation, slot }, style);
        conductor.set({ Control::bassStyle, slot }, std::max(0, style - orbitalVariations + 1));
    }

    void setGroove(int slot, int groove) noexcept
    {
        if (groove < legacyDrumGrooveCount)
        {
            conductor.set({ Control::drumGroove, slot }, groove + 1);
            conductor.set({ Control::drumStyle, slot }, 0);
        }
        else
            conductor.set({ Control::drumStyle, slot }, groove - legacyDrumGrooveCount + 1);
    }

    void conductGenesis() noexcept
    {
        GenesisSettings settings;
        settings.preset = read(preset);
        settings.controls = { conductor.value({ Control::energy }), conductor.value({ Control::space }),
                              conductor.value({ Control::evolution }) };
        for (int slot = 0; slot < static_cast<int>(orbitalSlots); ++slot)
            settings.slots[slot] = { static_cast<Layer>(read(slot, Setting::type)), conductor.value({ Control::enabled, slot }) != 0,
                conductor.value({ Control::lock, slot }) != 0, conductor.value({ Control::variation, slot }),
                conductor.value({ Control::density, slot }), conductor.value({ Control::velocity, slot }) };
        const auto result = generateUniverse(settings, static_cast<std::uint32_t>(conductor.value({ Control::seed })));
        conductor.set({ Control::energy }, result.controls.energy);
        conductor.set({ Control::space }, result.controls.space);
        conductor.set({ Control::evolution }, result.controls.evolution);
        const auto* templates = drumTemplates.play();
        for (int slot = 0; slot < static_cast<int>(orbitalSlots); ++slot)
        {
            const auto& part = result.slots[slot];
            if (!part.enabled || part.locked)
                continue;
            if (part.type == Layer::drums)
            {
                if (templates == nullptr || !(*templates)[slot])
                    setGroove(slot, part.variant);
            }
            else if (part.type == Layer::bass)
                setBassStyle(slot, part.variant);
            else
                conductor.set({ Control::variation, slot }, part.variant);
            conductor.set({ Control::density, slot }, part.density);
            conductor.set({ Control::velocity, slot }, part.velocity);
        }
    }

    void gesture(Control command, const ControlClock& clock) noexcept
    {
        const auto ramp = [&](ControlTarget target, int value, double beats)
        {
            conductor.startRamp(target, value, beats, true, {}, clock);
        };
        switch (command)
        {
            case Control::build: ramp({ Control::energy }, 75, 8); ramp({ Control::space }, 25, 8); ramp({ Control::evolution }, 65, 16); break;
            case Control::breakdown: ramp({ Control::energy }, 35, 4); ramp({ Control::space }, 65, 4); break;
            case Control::bloom: ramp({ Control::energy }, 66, 8); ramp({ Control::evolution }, 75, 8); break;
            case Control::dissolve: ramp({ Control::energy }, 20, 16); ramp({ Control::space }, 90, 16); break;
            default: return;
        }
        for (int slot = 0; slot < static_cast<int>(orbitalSlots); ++slot)
        {
            if (conductor.value({ Control::lock, slot }) || !conductor.value({ Control::enabled, slot }))
                continue;
            const auto layer = static_cast<Layer>(read(slot, Setting::type));
            const bool rhythm = layer == Layer::bass || layer == Layer::drums || layer == Layer::pulse;
            if (command == Control::breakdown && rhythm)
                ramp({ Control::density, slot }, 25, 4);
            if (command == Control::build && rhythm)
                ramp({ Control::density, slot }, 85, 8);
            if (command == Control::bloom && (layer == Layer::ethereal || layer == Layer::particles))
                ramp({ Control::density, slot }, 94, 8);
            if (command == Control::dissolve && !sustainsThroughJourneyTail(layer))
                ramp({ Control::density, slot }, 0, 16);
        }
    }

    void execute(ControlTarget target, const ControlClock& clock) noexcept override
    {
        conductorState.lastCommand.store(static_cast<int>(target.control), std::memory_order_relaxed);
        switch (target.control)
        {
            case Control::panic: panicRequested = true; break;
            case Control::markCapture: markCaptureRequested = true; break;
            case Control::genesis: conductGenesis(); break;
            case Control::rollSeed:
                conductor.set({ Control::seed }, (static_cast<std::uint32_t>(conductor.value({ Control::seed })) * 1664525u
                                               + 1013904223u) % 1'000'000u);
                break;
            case Control::regenerateSelected: regenerate(conductorState.selectedSlot.load(std::memory_order_relaxed)); break;
            case Control::regenerateAll:
                for (int slot = 0; slot < static_cast<int>(orbitalSlots); ++slot)
                    regenerate(slot);
                break;
            case Control::restartJourney:
                conductor.set({ Control::journey }, 1);
                if (clock.playing)
                {
                    journeyOrigin = clock.seconds;
                    nextTick.reset();
                }
                else
                    startJourneyOnPlay = true;
                break;
            default: gesture(target.control, clock); break;
        }
    }

    static int read(const std::atomic<float>& parameter) noexcept
    {
        return static_cast<int>(parameter.load(std::memory_order_relaxed));
    }

    int read(std::size_t slot, Setting setting) const noexcept
    {
        return read(*slotParameters[slot][static_cast<std::size_t>(setting)]);
    }

    int effective(Control control, const std::atomic<float>& fallback) const noexcept
    {
        return conductorActive ? conductor.value({ control }) : read(fallback);
    }

    int effective(Control control, std::size_t slot, Setting fallback) const noexcept
    {
        return conductorActive ? conductor.value({ control, static_cast<int>(slot) }) : read(slot, fallback);
    }

    std::array<Playback, orbitalSlots> readSlots(const DrumTemplates* templates) const
    {
        std::array<Playback, orbitalSlots> result{};
        std::array<bool, orbitalSlots> solo{};
        bool anySolo = false;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const bool enabled = effective(Control::enabled, slot, Setting::enabled) != 0;
            const int type = read(slot, Setting::type);
            const int variation = effective(Control::variation, slot, Setting::variation);
            const int pattern = type == static_cast<int>(Layer::drums)
                ? static_cast<int>(drumGrooveFor(effective(Control::drumGroove, slot, Setting::drumGroove), variation,
                                                effective(Control::drumStyle, slot, Setting::drumRhythm)))
                : type == static_cast<int>(Layer::bass) ? bassStyleFor(variation, effective(Control::bassStyle, slot, Setting::bassStyle))
                : variation;
            const int style = type == static_cast<int>(Layer::motif) ? read(slot, Setting::motifStyle)
                : type == static_cast<int>(Layer::pulse) ? read(slot, Setting::pulseStyle) : 0;
            const bool thematic = type == static_cast<int>(Layer::motif) && read(slot, Setting::thematicMotif) != 0;
            const bool replies = type == static_cast<int>(Layer::particles) && read(slot, Setting::particleReplies) != 0;
            solo[slot] = enabled && effective(Control::solo, slot, Setting::solo) != 0;
            anySolo |= solo[slot];
            result[slot] = { { type, read(slot, Setting::channel), read(slot, Setting::octave), pattern, enabled, style, thematic },
                             effective(Control::density, slot, Setting::density), effective(Control::velocity, slot, Setting::velocity),
                             effective(Control::lock, slot, Setting::locked) != 0, replies };
            if (enabled && type == static_cast<int>(Layer::drums))
            {
                for (std::size_t voice = 0; voice < drumVoices.size(); ++voice)
                    result[slot].route.kit[voice] = read(slot, drumMappingSetting(voice));
                if (templates != nullptr && (*templates)[slot] != nullptr)
                {
                    result[slot].drumTemplate = (*templates)[slot].get();
                    result[slot].route.templateRevision = result[slot].drumTemplate->revision;
                    result[slot].route.variation = 0;
                }
            }
        }
        if (anySolo)
            for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
                result[slot].route.enabled = solo[slot];
        return result;
    }

    void sendController(std::size_t slot, int channel, int cc, int value, int sample, juce::MidiBuffer& midi)
    {
        midi.addEvent(juce::MidiMessage::controllerEvent(channel, cc, value), sample);
        recorder.event(sample, captureMessage(0xb0 | (channel - 1), cc, value, static_cast<unsigned>(slot)));
    }

    unsigned modulate(const std::array<Playback, orbitalSlots>& playbacks, bool restart, double begin, double step,
                      std::int64_t first, std::int64_t last, int samples, juce::MidiBuffer& midi)
    {
        std::array<Modulation, orbitalSlots> lanes{};
        unsigned cc1Channels = 0;
        int budget = 16;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            if (!playbacks[slot].route.enabled || read(slot, Setting::ccEnabled) == 0 || last < 0)
            {
                modulationLanes[slot] = {};
                continue;
            }
            const int low = read(slot, Setting::ccMinimum);
            const int high = read(slot, Setting::ccMaximum);
            const Modulation lane { playbacks[slot].route.channel, read(slot, Setting::ccNumber),
                                    std::min(low, high), std::max(low, high), read(slot, Setting::ccPeriod),
                                    static_cast<ModulationShape>(read(slot, Setting::ccShape)) };
            const auto preceding = std::span(lanes).first(slot);
            if (std::ranges::any_of(preceding, [&](const auto& earlier) {
                return earlier.channel == lane.channel && earlier.number == lane.number;
            }))
            {
                modulationLanes[slot] = {};
                continue;
            }
            lanes[slot] = lane;
            if (lane.number == 1)
                cc1Channels |= 1u << (lane.channel - 1);
            if (restart || lane != modulationLanes[slot])
                lastModulationValue[slot] = -1;
            modulationLanes[slot] = lane;
            if (first > last)
                continue;

            const auto sendAt = [&](std::int64_t tick)
            {
                const int value = modulationValue(tick, lane.period, lane.minimum, lane.maximum, lane.shape);
                if (value == lastModulationValue[slot] || budget == 0)
                    return;
                const auto sample = static_cast<int>(std::ceil((tick - begin) / step - sampleTolerance));
                sendController(slot, lane.channel, lane.number, value, std::clamp(sample, 0, samples - 1), midi);
                lastModulationValue[slot] = value;
                --budget;
            };
            if (lastModulationValue[slot] < 0)
                sendAt(first);
            const int interval = modulationInterval(lane.period, lane.shape);
            int points = 0;
            for (auto tick = (first + interval - 1) / interval * interval;
                 tick <= last && budget > 0 && points < 16; tick += interval, ++points)
                sendAt(tick);
        }
        return cc1Channels;
    }

    void startNote(const LayerScore& track, std::size_t index, std::size_t slot, int sample,
                   const Playback& playback, const PerformanceControls& controls, const JourneyBlock& journey,
                   PlayingParts& parts, int chaseTicks, bool sendCc, juce::MidiBuffer& midi, std::int64_t tick = -1)
    {
        const auto& note = track.notes[index];
        int original = performancePitch(note, controls);
        if (original < 0)
            return;
        const auto layer = static_cast<Layer>(playback.route.type);
        if (!playback.locked && !rhythmNoteHasSpace(note, layer, parts.pulse, controls))
            return;
        // Gate whole Motif phrases together. Other types can thin individual note attacks.
        const int anchor = layer == Layer::motif ? motifPhraseStart(note) : note.start;
        const auto key = performanceKey(layer, note, index);
        if (!passesDensity(key, slot, playback.density, note.minimumDensity))
            return;

        int attack = performanceVelocity(note, layer, controls);
        if (journey.duration > 0.0)
        {
            if (!playback.locked && journey.seconds + sample / samplesPerSecond >= journeyTailStart(journey.duration))
                return;
            const double onset = journey.seconds + sample / samplesPerSecond
                - (chaseTicks + note.start - anchor) * journey.secondsPerTick;
            const auto shaped = journeyPerformanceNote(layer, note, slot, journey.seed, key,
                                                      std::max(0.0, onset) / journey.duration, playback.locked);
            if (!shaped.play)
                return;
            if (shaped.pitchOverride >= 0)
                original = shaped.pitchOverride;
            attack = shaped.velocityFor(note, attack);
        }

        int pitch = original + playback.route.octave * 12;
        if (layer == Layer::drums)
        {
            const auto voice = std::ranges::find(drumVoices, original, &DrumVoice::pitch);
            if (voice == drumVoices.end() && !note.importedDrumHit)
                return;
            pitch = voice == drumVoices.end() ? original
                : playback.route.kit[static_cast<std::size_t>(voice - drumVoices.begin())];
        }
        if (pitch < 0 || pitch > 127)
            return;

        bool replying = false;
        if (tick >= 0 && slot == replyOrbital)
        {
            const int reply = particleReplies.pitchFor(note, tick, original, controls.space, playingScores->variations.front().chords);
            const int transposed = reply + playback.route.octave * 12;
            replying = reply >= 0 && transposed >= 0 && transposed <= 127;
            if (replying)
                pitch = transposed;
        }

        int velocity = std::clamp(attack + playback.velocityTrim
                                  - (replying ? particleReplyVelocityTrim : 0), 1, 127);
        if (!playback.locked && !note.importedDrumHit
            && (parts.directed || note.timekeeper || layer == Layer::particles || layer == Layer::ethereal))
        {
            auto atNote = journey;
            atNote.seconds += sample / samplesPerSecond - chaseTicks * journey.secondsPerTick;
            const auto direction = parts.directed ? parts.director.at(note.start, controls, atNote) : Direction{};
            if (parts.directed && !chaseTicks)
                performance.focus.store(direction.focus, std::memory_order_relaxed);
            velocity = parts.director.performanceAttack(direction, layer, note, pitch, velocity, replying, controls, atNote);
            if (velocity == 0)
                return;
        }

        for (auto& held : active[slot])
        {
            if (held.pitch >= 0)
                continue;
            const int channel = playback.route.channel;
            const bool emitted = owners[channel - 1][pitch]++ == 0;
            if (emitted)
            {
                origin[channel - 1][pitch] = static_cast<unsigned char>(slot);
                if (sendCc)
                    sendController(slot, channel, 1, 64, sample, midi);
                midi.addEvent(juce::MidiMessage::noteOn(channel, pitch, static_cast<juce::uint8>(velocity)), sample);
                recorder.event(sample, captureMessage(0x90 | (channel - 1), pitch, velocity, static_cast<unsigned>(slot)));
                if (tick >= 0 && slot == replyLead && replyOrbital < orbitalSlots)
                    particleReplies.hearMotif(track, index, tick, original);
                if (replying)
                    particleReplies.answered(tick);
            }
            held = { index, pitch, channel };
            return;
        }
    }

    void releaseJourneyTail(const std::array<Playback, orbitalSlots>& playbacks, const JourneyBlock& journey,
                            int throughSample, juce::MidiBuffer& midi)
    {
        if (journey.duration <= 0.0 || journey.seconds + throughSample / samplesPerSecond < journeyTailStart(journey.duration))
            return;
        struct Release { HeldNote* note; int sample; };
        std::array<Release, orbitalSlots * maximumDrumTemplatePolyphony> releases;
        std::size_t count = 0;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const auto& playback = playbacks[slot];
            const auto layer = static_cast<Layer>(playback.route.type);
            if (playback.locked)
                continue;
            for (std::size_t voice = 0; voice < active[slot].size(); ++voice)
            {
                auto& held = active[slot][voice];
                if (held.pitch < 0)
                    continue;
                const double offset = (journeyReleaseTime(journey.duration, layer, voice) - journey.seconds) * samplesPerSecond;
                if (offset <= throughSample + sampleTolerance)
                    releases[count++] = { &held, static_cast<int>(std::ceil(std::max(0.0, offset - sampleTolerance))) };
            }
        }
        // A shared pitch releases at the last owner's deadline, even if the host sends a large block.
        const auto due = std::span(releases).first(count);
        if (count > 1)
            std::ranges::sort(due, {}, &Release::sample);
        for (const auto& release : due)
            releaseNote(*release.note, midi, release.sample);
    }

    void endNote(std::size_t index, std::size_t slot, int sample, juce::MidiBuffer& midi)
    {
        for (auto& held : active[slot])
            if (held.pitch >= 0 && held.index == index)
                releaseNote(held, midi, sample);
    }

    void chase(const LayerScore& track, std::size_t slot, int tick, const Playback& playback,
               const PerformanceControls& controls, const JourneyBlock& journey, PlayingParts& parts,
               bool sendCc, juce::MidiBuffer& midi)
    {
        auto note = std::ranges::lower_bound(track.notes, tick - track.longestNote, {}, &PerformanceNote::start);
        for (; note != track.notes.end() && note->start < tick; ++note)
            if (note->end > tick)
                startNote(track, static_cast<std::size_t>(note - track.notes.begin()), slot, 0, playback, controls,
                          journey, parts, tick - note->start, sendCc, midi);
    }

    void releaseNote(HeldNote& held, juce::MidiBuffer& midi, int sample)
    {
        if (--owners[held.channel - 1][held.pitch] == 0)
        {
            midi.addEvent(juce::MidiMessage::noteOff(held.channel, held.pitch), sample);
            recorder.event(sample, captureMessage(0x80 | (held.channel - 1), held.pitch, 0, origin[held.channel - 1][held.pitch]));
        }
        held.pitch = -1;
    }

    void stopSlot(std::size_t slot, juce::MidiBuffer& midi, int sample)
    {
        for (auto& held : active[slot])
            if (held.pitch >= 0)
                releaseNote(held, midi, sample);
    }

    void stop(juce::MidiBuffer& midi, int sample = 0)
    {
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
            stopSlot(slot, midi, sample);
        nextTick.reset();
        particleReplies = {};
        activity.store(0, std::memory_order_relaxed);
        performance.chord.store(nullptr, std::memory_order_relaxed);
        performance.phase.store(-1, std::memory_order_relaxed);
    }

    void publishActivity()
    {
        unsigned mask = 0;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
            if (std::ranges::any_of(active[slot], [](const auto& held) { return held.pitch >= 0; }))
                mask |= 1u << slot;
        activity.store(mask, std::memory_order_relaxed);
    }

    const std::vector<PresetScores>& scores = scoreBank();
    juce::AudioProcessorValueTreeState state { *this, nullptr, stateType, makeParameters() };
    const std::atomic<float>& generate = *state.getRawParameterValue(generateId);
    const std::atomic<float>& ccProbe = *state.getRawParameterValue(ccProbeId);
    const std::atomic<float>& preset = *state.getRawParameterValue(presetId);
    const std::atomic<float>& rootOverride = *state.getRawParameterValue(rootOverrideId);
    const std::atomic<float>& scaleOverride = *state.getRawParameterValue(scaleOverrideId);
    const std::atomic<float>& energy = *state.getRawParameterValue(energyId);
    const std::atomic<float>& space = *state.getRawParameterValue(spaceId);
    const std::atomic<float>& evolution = *state.getRawParameterValue(evolutionId);
    const std::atomic<float>& tension = *state.getRawParameterValue(tensionId);
    const std::atomic<float>& gravity = *state.getRawParameterValue(gravityId);
    const std::atomic<float>& journeyEnabled = *state.getRawParameterValue("journeyEnabled");
    const std::atomic<float>& directorEnabled = *state.getRawParameterValue(directorId);
    const std::atomic<float>& journeyMinutes = *state.getRawParameterValue("journeyMinutes");
    const std::atomic<float>& genesisSeed = *state.getRawParameterValue("genesisSeed");
    const std::atomic<float>& conductorEnabled = *state.getRawParameterValue(conductorEnabledId);
    const std::atomic<float>& conductorChannel = *state.getRawParameterValue(conductorChannelId);
    std::array<std::array<const std::atomic<float>*, slotSettings>, orbitalSlots> slotParameters{};
    std::array<std::array<HeldNote, maximumDrumTemplatePolyphony>, orbitalSlots> active{};
    std::array<std::array<unsigned char, 128>, 16> owners{};
    std::array<std::array<unsigned char, 128>, 16> origin{};
    std::array<Routing, orbitalSlots> previousRouting{};
    ParticleReplies particleReplies;
    std::size_t replyLead = orbitalSlots, replyOrbital = orbitalSlots;
    std::array<Modulation, orbitalSlots> modulationLanes{};
    std::array<int, orbitalSlots> lastModulationValue{};
    TakeRecorder recorder;
    DrumTemplateStore drumTemplates;
    ConductorState conductorState;
    ConductorParameters conductorParameters { state };
    Conductor conductor { *this };
    juce::MidiBuffer sliceMidi, barMidi;
    std::array<ControlMapping, maximumControlMappings> mappingCache;
    std::size_t mappingCount = 0;
    unsigned mappingVersion = 0;
    int configuredChannel = -1;
    std::atomic<bool> rebaseConductor { false };
    bool conductorActive = false, panicRequested = false, markCaptureRequested = false, startJourneyOnPlay = false;
    double conductorElapsed = 0.0;
    std::optional<double> conductorNextBeat, journeyOrigin;
    std::atomic<unsigned> activity { 0 };
    PerformanceStatus performance;
    juce::Optional<double> nextTick;
    double samplesPerSecond = 0.0;
    Tonality previousTonality { -1, 0, 0, 0, 0 }, playingTonality = previousTonality;
    std::optional<Tonality> pendingHarmony;
    const PresetScores* playingScores = nullptr;
    std::int64_t previousBar = -1;
    bool wasInJourney = false;
    bool wasDirected = false;
    std::uint32_t currentJourneySeed = 0;
    Tonality currentTonality() const
    {
        return tonality(read(preset), read(rootOverride), read(scaleOverride),
                        effective(Control::tension, tension), effective(Control::gravity, gravity));
    }
    CustomScores customScores { performance };
};
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AtomsphereProcessor();
}
