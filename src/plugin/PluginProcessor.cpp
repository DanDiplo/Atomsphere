#include "plugin/OrbitalEditor.h"
#include "plugin/DrumTemplateStore.h"
#include "plugin/TakeRecorder.h"
#include "core/Modulation.h"
#include "core/Journey.h"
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
        for (std::size_t voice = 0; voice < drumVoices.size(); ++voice)
            parameters.add(std::make_unique<juce::AudioParameterInt>(id(drumMappingSetting(voice)),
                prefix + drumVoices[voice].name + " MIDI note", -1, 127, drumVoices[voice].pitch));
    }
    return parameters;
}

struct PresetScores
{
    std::array<EnsembleScore, orbitalVariations> variations;
    std::array<LayerScore, drumGrooveNames.size()> drumGrooves;
};

PresetScores composeScores(const Preset& preset)
{
    PresetScores scores{};
    for (int i = 0; i < orbitalVariations; ++i)
    {
        auto& variation = scores.variations[i];
        variation = composeEnsemble(preset, scoreBars, i);
        scores.drumGrooves[i] = std::move(variation.layers[static_cast<std::size_t>(Layer::drums)]);
    }
    const int totalTicks = scores.variations.front().totalTicks;
    for (int i = orbitalVariations; i < drumGrooveCount; ++i)
        scores.drumGrooves[i] = composeDrumGroove(preset, totalTicks, static_cast<DrumGroove>(i));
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
    CustomScores(std::function<Tonality()> selection, PerformanceStatus& status)
        : Thread("Atomsphere harmony"), readSelection(std::move(selection)), performance(status) {}

    ~CustomScores() override
    {
        signalThreadShouldExit();
        notify();
        waitForThreadToExit(-1);
        delete offered.load();
        delete retired.load();
        delete active;
    }

    void start() { startThread(juce::Thread::Priority::low); }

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
        // Only the audio thread consumes offers and returns the old active score.
        // Leave another offer queued until the worker has freed the retirement slot.
        if (retired.load(std::memory_order_acquire) == nullptr)
            if (auto* next = offered.exchange(nullptr, std::memory_order_acq_rel))
                retired.store(std::exchange(active, next), std::memory_order_release);
        return active != nullptr && active->selection == selection ? &active->variations : nullptr;
    }

    void run() override
    {
        using Status = PerformanceStatus::HarmonyState;
        int lastKey = -1;
        while (!threadShouldExit())
        {
            delete retired.exchange(nullptr, std::memory_order_acq_rel);
            const auto selection = readSelection();
            const int key = selection.isFactory() ? -1 : selection.customKey();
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
                        auto palette = ensemblePresets()[selection.preset];
                        palette.harmony.root = selection.root;
                        palette.harmony.scale = scales()[selection.scale];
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

    const std::function<Tonality()> readSelection;
    PerformanceStatus& performance;
    std::atomic<Score*> offered { nullptr }, retired { nullptr };
    std::atomic<int> failedKey { -1 };
    Score* active = nullptr;
};

struct Routing
{
    int type = 0;
    int channel = 1;
    int octave = 0;
    int variation = 0;
    bool enabled = false;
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
    const PreparedDrumTemplate* drumTemplate = nullptr;
};

struct JourneyBlock
{
    double seconds = 0.0;
    double duration = 0.0;
    double secondsPerTick = 0.0;
    std::uint32_t seed = 0;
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
};

class AtomsphereProcessor final : public juce::AudioProcessor
{
public:
    AtomsphereProcessor()
        : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
            for (std::size_t setting = 0; setting < slotSettings; ++setting)
                slotParameters[slot][setting] = state.getRawParameterValue(parameterId(slot, static_cast<Setting>(setting)));
        customScores.start();
    }

    const juce::String getName() const override { return "Atomsphere"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool hasEditor() const override { return true; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    juce::AudioProcessorEditor* createEditor() override { return new OrbitalEditor(*this, state, activity, recorder, performance, drumTemplates); }

    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        const auto output = layout.getMainOutputChannelSet();
        return layout.getMainInputChannelSet().isDisabled()
            && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay(double sampleRate, int) override
    {
        samplesPerSecond = sampleRate;
        releaseResources();
    }

    void releaseResources() override
    {
        recorder.closeHeldNotes();
        active = {};
        owners = {};
        nextTick.reset();
        activity.store(0, std::memory_order_relaxed);
        performance.chord.store(nullptr, std::memory_order_relaxed);
        performance.phase.store(-1, std::memory_order_relaxed);
    }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        const TakeRecorder::Block capture(recorder, !isNonRealtime());
        audio.clear();
        midi.clear();
        const auto samples = audio.getNumSamples();
        if (samples == 0)
            return;

        const auto* playHead = getPlayHead();
        const auto position = playHead != nullptr ? playHead->getPosition()
                                                  : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
        if (!position || !position->getIsPlaying() || read(generate) == 0)
        {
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

        const auto selected = currentTonality();
        const auto* selectedScores = selected.isFactory() ? &scores[selected.preset] : customScores.get(selected, isNonRealtime());
        if (selectedScores == nullptr)
        {
            stop(midi);
            return;
        }
        const auto& variations = selectedScores->variations;
        const int cycleLength = variations.front().totalTicks;
        const PerformanceControls controls { read(energy), read(space), read(evolution) };
        const bool probeCc1 = read(ccProbe) != 0;
        const double begin = *ppq * ticksPerBeat;
        const double step = *bpm * ticksPerBeat / (60.0 * samplesPerSecond);
        const bool inJourney = read(journeyEnabled) != 0;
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
            journey = { hostSeconds ? *hostSeconds : *hostSamples / samplesPerSecond,
                        60.0 * read(journeyMinutes), 60.0 / (*bpm * ticksPerBeat),
                        static_cast<std::uint32_t>(read(genesisSeed)) };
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
        const bool restart = !nextTick || std::abs(begin - *nextTick) > 2.0 * step || selected != previousTonality
            || inJourney != wasInJourney || (inJourney && journey.seed != currentJourneySeed);
        previousTonality = selected;
        wasInJourney = inJourney;
        currentJourneySeed = journey.seed;
        nextTick = begin + samples * step;

        const auto first = static_cast<std::int64_t>(std::floor(begin - step + step * sampleTolerance)) + 1;
        const auto last = static_cast<std::int64_t>(std::floor(begin + (playableSamples - 1 + sampleTolerance) * step));
        const auto firstPlayable = std::max<std::int64_t>(0, first);
        const auto playbacks = readSlots(drumTemplates.play());
        const LayerScore* pulse = nullptr;
        if (controls.space >= 40)
            for (const auto& playback : playbacks)
                if (playback.route.enabled && playback.route.type == static_cast<int>(Layer::pulse) && playback.density >= 50)
                {
                    pulse = &variations[playback.route.variation].layers[static_cast<std::size_t>(Layer::pulse)];
                    break;
                }
        const bool inTail = inJourney && journey.seconds >= journeyTailStart(journey.duration);

        std::array<bool, orbitalSlots> changed{};
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const auto routing = playbacks[slot].route;
            changed[slot] = restart || routing != previousRouting[slot];
            if (changed[slot])
                stopSlot(slot, midi, 0);
            previousRouting[slot] = routing;
        }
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
                : routing.type == static_cast<int>(Layer::drums)
                ? selectedScores->drumGrooves[routing.variation] : variations[routing.variation].layers[routing.type];
            const int trackCycle = drumTemplate != nullptr ? drumTemplate->cycleTicks : cycleLength;
            if (changed[slot] && first >= 0 && playableSamples > 0 && (!inTail || playbacks[slot].locked)
                && routing.type != static_cast<int>(Layer::drums))
                chase(track, slot, static_cast<int>(first % cycleLength), playbacks[slot], controls, journey, pulse, sendProbe(routing), midi);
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
                    pending[count++] = { &track, *event, slot, std::clamp(sample, 0, samples - 1) };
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
            const auto& note = event.score->notes[event.boundary.note];
            if (event.boundary.onset)
                startNote(note, event.boundary.note, event.slot, event.sample,
                          playback, controls, journey, pulse, 0, sendProbe(playback.route), midi);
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
        if (audio.getNumSamples() > 0)
            stop(midi);
    }

    void getStateInformation(juce::MemoryBlock& data) override
    {
        if (const auto xml = state.copyState().createXml())
        {
            appendDrumTemplates(*xml, drumTemplates.snapshot());
            copyXmlToBinary(*xml, data);
        }
    }

    void setStateInformation(const void* data, int size) override
    {
        if (const auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName(stateType))
            try
            {
                auto templates = decodeDrumTemplates(*xml);
                xml->deleteAllChildElementsWithTagName(drumTemplateTag);
                state.replaceState(juce::ValueTree::fromXml(*xml));
                drumTemplates.replace(std::move(templates));
            }
            catch (const std::exception&)
            {
                // A corrupt project chunk leaves the last valid state playable.
            }
    }

private:
    static int read(const std::atomic<float>& parameter) noexcept
    {
        return static_cast<int>(parameter.load(std::memory_order_relaxed));
    }

    int read(std::size_t slot, Setting setting) const noexcept
    {
        return read(*slotParameters[slot][static_cast<std::size_t>(setting)]);
    }

    std::array<Playback, orbitalSlots> readSlots(const DrumTemplates* templates) const
    {
        std::array<Playback, orbitalSlots> result{};
        std::array<bool, orbitalSlots> solo{};
        bool anySolo = false;
        for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        {
            const bool enabled = read(slot, Setting::enabled) != 0;
            const int type = read(slot, Setting::type);
            const int variation = read(slot, Setting::variation);
            const int pattern = type == static_cast<int>(Layer::drums)
                ? static_cast<int>(drumGrooveFor(read(slot, Setting::drumGroove), variation, read(slot, Setting::drumRhythm)))
                : variation;
            solo[slot] = enabled && read(slot, Setting::solo) != 0;
            anySolo |= solo[slot];
            result[slot] = { { type, read(slot, Setting::channel), read(slot, Setting::octave), pattern, enabled },
                             read(slot, Setting::density), read(slot, Setting::velocity), read(slot, Setting::locked) != 0 };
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

    void startNote(const PerformanceNote& note, std::size_t index, std::size_t slot, int sample,
                   const Playback& playback, const PerformanceControls& controls, const JourneyBlock& journey,
                   const LayerScore* pulse, int chaseTicks, bool sendCc, juce::MidiBuffer& midi)
    {
        const int original = performancePitch(note, controls);
        if (original < 0)
            return;
        const auto layer = static_cast<Layer>(playback.route.type);
        if (!playback.locked && !rhythmNoteHasSpace(note, layer, pulse, controls))
            return;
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

        // Gate whole Motif phrases together. Other types can thin individual note attacks.
        const auto key = playback.route.type == static_cast<int>(Layer::motif)
            ? static_cast<unsigned>(note.start / ticksPerBar) : static_cast<unsigned>(index);
        unsigned hash = (key + 1u) * 0x9e3779b9u ^ (static_cast<unsigned>(slot) + 1u) * 0x85ebca6bu;
        hash ^= hash >> 16;
        if (note.minimumDensity > 0 ? playback.density < note.minimumDensity
                                    : hash % 100 >= static_cast<unsigned>(playback.density))
            return;

        int journeyTrim = 0;
        if (journey.duration > 0.0)
        {
            if (!playback.locked && journey.seconds + sample / samplesPerSecond >= journeyTailStart(journey.duration))
                return;
            const int phraseOffset = layer == Layer::motif ? note.start % ticksPerBar : 0;
            const double onset = journey.seconds + sample / samplesPerSecond
                - (chaseTicks + phraseOffset) * journey.secondsPerTick;
            const auto shaped = journeyPerformanceNote(layer, note, slot, journey.seed, key,
                                                      std::max(0.0, onset) / journey.duration, playback.locked);
            if (!shaped.play)
                return;
            journeyTrim = shaped.velocityTrim;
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
                const auto velocity = std::clamp(performanceVelocity(note, layer, controls) + playback.velocityTrim + journeyTrim, 1, 127);
                midi.addEvent(juce::MidiMessage::noteOn(channel, pitch, static_cast<juce::uint8>(velocity)), sample);
                recorder.event(sample, captureMessage(0x90 | (channel - 1), pitch, velocity, static_cast<unsigned>(slot)));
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
               const PerformanceControls& controls, const JourneyBlock& journey, const LayerScore* pulse,
               bool sendCc, juce::MidiBuffer& midi)
    {
        auto note = std::ranges::lower_bound(track.notes, tick - track.longestNote, {}, &PerformanceNote::start);
        for (; note != track.notes.end() && note->start < tick; ++note)
            if (note->end > tick)
                startNote(*note, static_cast<std::size_t>(note - track.notes.begin()), slot, 0, playback, controls,
                          journey, pulse, tick - note->start, sendCc, midi);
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
    const std::atomic<float>& journeyEnabled = *state.getRawParameterValue("journeyEnabled");
    const std::atomic<float>& journeyMinutes = *state.getRawParameterValue("journeyMinutes");
    const std::atomic<float>& genesisSeed = *state.getRawParameterValue("genesisSeed");
    std::array<std::array<const std::atomic<float>*, slotSettings>, orbitalSlots> slotParameters{};
    std::array<std::array<HeldNote, maximumDrumTemplatePolyphony>, orbitalSlots> active{};
    std::array<std::array<unsigned char, 128>, 16> owners{};
    std::array<std::array<unsigned char, 128>, 16> origin{};
    std::array<Routing, orbitalSlots> previousRouting{};
    std::array<Modulation, orbitalSlots> modulationLanes{};
    std::array<int, orbitalSlots> lastModulationValue{};
    TakeRecorder recorder;
    DrumTemplateStore drumTemplates;
    std::atomic<unsigned> activity { 0 };
    PerformanceStatus performance;
    juce::Optional<double> nextTick;
    double samplesPerSecond = 0.0;
    Tonality previousTonality { -1, 0, 0 };
    bool wasInJourney = false;
    std::uint32_t currentJourneySeed = 0;
    Tonality currentTonality() const { return tonality(read(preset), read(rootOverride), read(scaleOverride)); }
    CustomScores customScores { [this] { return currentTonality(); }, performance };
};
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AtomsphereProcessor();
}
