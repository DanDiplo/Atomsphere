#include "plugin/OrbitalParameters.h"
#include "plugin/ConductorState.h"
#include "plugin/UniverseBrowser.h"
#include "core/MidiFile.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace atomsphere::plugin;

void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

auto openEditor(juce::AudioProcessor& processor)
{
    const auto close = [&processor](juce::AudioProcessorEditor* editor) {
        processor.editorBeingDeleted(editor);
        delete editor;
    };
    auto* editor = processor.createEditorAndMakeActive();
    check(editor != nullptr, "Cannot open editor.");
    return std::unique_ptr<juce::AudioProcessorEditor, decltype(close)>(editor, close);
}

juce::Button& button(juce::Component& editor, const juce::String& text)
{
    for (auto* child : editor.getChildren())
        if (auto* item = dynamic_cast<juce::Button*>(child); item && item->getButtonText() == text)
            return *item;
    throw std::runtime_error("Missing button " + text.toStdString());
}

void saveLayout(juce::Component& editor, const juce::String& name)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", "");
    if (folder.isEmpty())
        return;
    const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
    juce::FileOutputStream stream(juce::File(folder).getChildFile(name + ".png"));
    stream.setPosition(0);
    stream.truncate();
    check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save editor layout.");
}

void doubleClick(juce::Component& row)
{
    const auto point = row.getLocalBounds().getCentre().toFloat();
    for (int count = 1; count <= 2; ++count)
    {
        const juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, &row, &row, {}, point, {}, count, false);
        row.mouseDown(event);
        if (count == 2)
            row.mouseDoubleClick(event);
        row.mouseUp(event);
    }
}

juce::RangedAudioParameter& parameter(juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* item : processor.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(item); p && p->getParameterID() == id)
            return *p;
    throw std::runtime_error("Missing parameter " + id.toStdString());
}

struct Transport final : juce::AudioPlayHead
{
    PositionInfo position;
    juce::Optional<PositionInfo> getPosition() const override { return position; }
};

void testExpressionPlayback()
{
    Transport head;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    processor->setPlayHead(&head);
    processor->prepareToPlay(48000, 2048);
    const auto set = [&](std::size_t slot, Setting setting, int value) {
        auto& p = parameter(*processor, parameterId(slot, setting));
        p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(value)));
    };
    for (std::size_t slot = 0; slot < atomsphere::orbitalSlots; ++slot)
        set(slot, Setting::enabled, 1);
    using Event = std::array<int, 4>;
    const auto play = [&](int blockSize, int first = 0, int duration = 24000 * 33)
    {
        std::vector<Event> events;
        juce::AudioBuffer<float> audio(2, blockSize);
        juce::MidiBuffer midi;
        head.position.setBpm(120.0);
        for (int start = first; start <= duration; start += audio.getNumSamples())
        {
            head.position.setIsPlaying(start < duration);
            head.position.setPpqPosition(start / 24000.0);
            audio.setSize(2, start == duration ? 1 : std::min(blockSize, duration - start), false, false, true);
            midi.clear();
            processor->processBlock(audio, midi);
            for (const auto meta : midi)
                events.push_back({ start + meta.samplePosition, meta.data[0], meta.data[1], meta.numBytes == 3 ? meta.data[2] : -1 });
        }
        return events;
    };
    const auto dry = play(2048);
    check(std::ranges::none_of(dry, [](auto e) { return e[1] >= 0xb0; }), "Default emitted expression.");
    {
        auto editor = openEditor(*processor);
        check(button(*editor, "Save MIDI capture").isEnabled(), "Playback was not available for export.");
        bool duration = false;
        for (auto* child : editor->getChildren())
            if (auto* label = dynamic_cast<juce::Label*>(child))
                duration |= label->getText() == "0:16 available to save";
        check(duration, "Capture preview did not reflect played time.");
        button(*editor, "Chords").setToggleState(true, juce::sendNotificationSync);
        bool preview = false;
        for (auto* child : editor->getChildren())
            if (child->getTitle() == "Chord guide")
                preview = child->getDescription().startsWith("At cursor ") && child->getDescription().contains("Next ");
        check(preview, "A stopped transport with a valid position lost the chord preview.");
    }
    // Put Motion in the bass slot. Check the developed phrase after seeking
    // with a different block size, including polyphonic releases.
    set(6, Setting::solo, 1);
    set(6, Setting::type, static_cast<int>(atomsphere::Layer::motion));
    auto& evolution = parameter(*processor, "evolution");
    const auto initialEvolution = evolution.getValue();
    evolution.setValueNotifyingHost(1);
    std::vector<Event> previous;
    for (int style = 0; style < atomsphere::motionStyleNames.size(); ++style)
    {
        set(6, Setting::motionStyle, style);
        constexpr int seek = 96000; // Include the first possible ornament.
        constexpr int end = 64 * 96000;
        auto continuous = play(2048, 0, end);
        // A seek chases keys which continuous playback is already holding.
        // Allow those attacks alone. Everything after them must match.
        std::vector<int> held;
        for (const auto& e : continuous)
            if (e[0] < seek)
            {
                std::erase(held, e[2]);
                if ((e[1] & 0xf0) == 0x90 && e[3] > 0)
                    held.push_back(e[2]);
            }
        std::erase_if(continuous, [](auto e) { return e[0] < seek; });
        for (const auto& e : continuous)
            if (e[0] == seek)
                std::erase(held, e[2]);
        auto sought = play(511, seek, end);
        std::erase_if(sought, [&](auto e) {
            return e[0] == seek && (e[1] & 0xf0) == 0x90 && std::ranges::find(held, e[2]) != held.end();
        });
        check(!continuous.empty() && continuous != previous && continuous == sought,
              "Motion style or seek playback failed.");
        check(std::ranges::all_of(continuous, [](auto e) { return (e[1] & 15) == 6; }), "Motion changed the slot channel.");
        const auto later = std::ranges::lower_bound(continuous, 41 * 96000, {}, [](auto e) { return e[0]; });
        check(std::ranges::equal(std::ranges::subrange(later, continuous.end()), play(127, 41 * 96000, end)),
              "Motion lost the contrasting reply after a late seek.");
        previous = std::move(continuous);
    }
    // A half-speed traversal crosses a bar line. Compare after chasing
    // its ringing notes, including a concurrently routed triplet part.
    processor->setNonRealtime(true);
    set(7, Setting::type, static_cast<int>(atomsphere::Layer::motion));
    set(7, Setting::solo, 1);
    set(7, Setting::motionRate, static_cast<int>(atomsphere::MotionRate::triplet));
    for (int rate = 1; rate < static_cast<int>(atomsphere::motionRateNames.size()); ++rate)
    {
        set(6, Setting::motionRate, rate);
        auto whole = play(2048);
        auto sought = play(511, 96000);
        const auto attacks = [](auto& events) {
            std::erase_if(events, [](auto e) { return e[0] <= 96000 || (e[1] & 0xf0) != 0x90; });
        };
        attacks(whole);
        attacks(sought);
        check(!whole.empty() && whole == sought, "Rate changed Motion on a seek.");
        check(std::ranges::any_of(whole, [](auto e) { return e[1] == 0x97; }), "Missing concurrent triplet slot.");
    }
    set(7, Setting::solo, 0);
    set(7, Setting::motionRate, 0);
    set(7, Setting::type, static_cast<int>(atomsphere::Layer::drums));
    set(6, Setting::motionRate, 0);
    processor->setNonRealtime(false);
    // Bring the pad and melody back in. Compare Motion alone on channel 7
    // so the chased pad chord does not count as a new attack after a seek.
    set(0, Setting::solo, 1);
    set(3, Setting::solo, 1);
    auto& directorSwitch = parameter(*processor, directorId);
    const auto initialDirector = directorSwitch.getValue();
    const auto motionEvents = [&](int start) {
        auto events = play(start ? 511 : 2048, start, 48 * 96000);
        std::erase_if(events, [](auto e) { return e[0] < 41 * 96000 || (e[1] & 15) != 6; });
        return events;
    };
    // Keep the original Shimmer handoff check. Give the accompaniment styles a busy
    // second slot so the test also covers bars with no Motif attacks.
    for (auto style : { atomsphere::MotionStyle::shimmer, atomsphere::MotionStyle::rhapsody, atomsphere::MotionStyle::fragments,
                        atomsphere::MotionStyle::afterimage, atomsphere::MotionStyle::constellation })
    {
        set(6, Setting::motionStyle, static_cast<int>(style));
        if (style != atomsphere::MotionStyle::shimmer)
        {
            set(7, Setting::type, static_cast<int>(atomsphere::Layer::motion));
            set(7, Setting::solo, 1);
            set(7, Setting::motionRate, static_cast<int>(atomsphere::MotionRate::twice));
            processor->setNonRealtime(true);
        }
        directorSwitch.setValueNotifyingHost(0);
        const auto undirected = motionEvents(0);
        directorSwitch.setValueNotifyingHost(1);
        const auto directed = motionEvents(0);
        check(!directed.empty() && directed != undirected, "Directed Motion did not respond to the ensemble.");
        check(directed == motionEvents(41 * 96000), "Directed Motion changed on seek.");
        set(6, Setting::locked, 1);
        check(motionEvents(0) == undirected, "The Director altered locked Motion.");
        set(6, Setting::locked, 0);
    }
    // Answer must hear Motion with the Director off too. Compare a seek at
    // a bar line, and confirm that removing Motion changes the reply bars.
    set(7, Setting::type, static_cast<int>(atomsphere::Layer::motion));
    set(7, Setting::motionStyle, static_cast<int>(atomsphere::MotionStyle::phase));
    set(7, Setting::motionRate, 0);
    set(6, Setting::type, static_cast<int>(atomsphere::Layer::bass));
    set(6, Setting::answerBass, 1);
    for (float directed : { 0.0f, 1.0f })
    {
        directorSwitch.setValueNotifyingHost(directed);
        set(7, Setting::solo, 1);
        const auto answered = motionEvents(0);
        check(!answered.empty() && answered == motionEvents(41 * 96000), "Answer bass changed on a seek.");
        // Phase rests can fall on the usual phrase ending, so compare the
        // whole passage instead of just the bars around the seek.
        const auto line = [&] {
            auto events = play(2048, 0, 48 * 96000);
            std::erase_if(events, [](auto e) { return (e[1] & 15) != 6; });
            return events;
        };
        const auto accompanied = line();
        set(7, Setting::solo, 0);
        check(line() != accompanied, "Answer bass ignored Motion.");
    }
    set(6, Setting::answerBass, 0);
    // Each new style should reach the MIDI output, and repeat in small blocks.
    for (const auto [layer, key] : { std::pair { atomsphere::Layer::drone, Setting::droneStyle },
                                    std::pair { atomsphere::Layer::ethereal, Setting::etherealStyle } })
    {
        set(7, Setting::type, static_cast<int>(layer));
        set(7, Setting::solo, 1);
        std::vector<decltype(play(2048))> versions;
        for (int style = 0; style < 3; ++style)
        {
            set(7, key, style);
            const auto output = play(2048);
            check(!output.empty() && output == play(127), "A sustained style depends on block size.");
            check(std::ranges::find(versions, output) == versions.end(), "A sustained style did not change playback.");
            versions.push_back(output);
        }
        set(7, key, 0);
        set(7, Setting::solo, 0);
    }
    set(7, Setting::type, static_cast<int>(atomsphere::Layer::drums));
    set(7, Setting::handPercussion, 1);
    set(7, Setting::solo, 1);
    const auto hands = play(2048);
    check(hands == play(127) && std::ranges::any_of(hands, [](auto e) { return e[1] == 0x97 && e[2] == atomsphere::drumShaker; })
          && std::ranges::none_of(hands, [](auto e) { return e[1] == 0x97 && e[2] == atomsphere::drumKick; }),
          "Hand Percussion failed to reach the slot.");
    set(7, Setting::handPercussion, 0);
    set(7, Setting::solo, 0);
    set(7, Setting::motionRate, 0);
    processor->setNonRealtime(false);
    set(0, Setting::solo, 0);
    set(3, Setting::solo, 0);
    directorSwitch.setValueNotifyingHost(initialDirector);
    set(6, Setting::type, static_cast<int>(atomsphere::Layer::bass));
    evolution.setValueNotifyingHost(initialEvolution);
    // Dub's two supporting steps enter at 33 and 48. Check the first
    // figure's velocity in actual plug-in MIDI, including a tiny buffer.
    set(6, Setting::solo, 1);
    parameter(*processor, steadyGrooveId).setValueNotifyingHost(1);
    const auto firstBar = [&](int density) {
        set(6, Setting::density, density);
        std::vector<int> velocities;
        for (const auto& event : play(127))
            if (event[0] < 96000 && event[1] == 0x96)
                velocities.push_back(event[3]);
        return velocities;
    };
    const auto anchor = firstBar(1), soft = firstBar(33), middle = firstBar(40), full = firstBar(47);
    check(firstBar(0).empty() && anchor.size() == 1 && anchor == firstBar(32)
          && soft.size() == 2 && middle.size() == 2 && full.size() == 2 && firstBar(48).size() == 3
          && soft[0] == anchor[0] && soft[1] < middle[1] && middle[1] < full[1],
          "Steady bass did not build gradually with Density.");
    set(6, Setting::beatBass, 1);
    check(firstBar(100).size() == 4, "Offbeat did not sit between all four kicks.");
    set(6, Setting::beatBass, 2);
    check(firstBar(36).size() == 4 && firstBar(54).size() == 8 && firstBar(100).size() == 12,
          "Rolling bass lost its graduated subdivisions.");
    set(6, Setting::beatBass, 0);
    set(6, Setting::density, 100);
    set(6, Setting::solo, 0);
    parameter(*processor, steadyGrooveId).setValueNotifyingHost(0);
    for (std::size_t slot = 0; slot < atomsphere::orbitalSlots; ++slot)
        for (auto setting : expressionSettings)
            set(slot, setting, 80);
    const auto shaped = play(2048);
    check(shaped == play(127), "Expression depends on buffer size.");
    int pressure = 0, volume = -1, peaks = 0, swells = 0, attacks = 0;
    std::array<std::array<int, 128>, 16> active{};
    for (const auto& e : shaped)
    {
        const auto channel = e[1] & 15;
        if (e[1] == 0xd0) { pressure = e[2]; peaks += pressure > 0; }
        if (e[1] == 0xb0 && e[2] == 11) { volume = e[3]; swells += volume < 127; }
        if ((e[1] & 0xf0) == 0x90)
        {
            ++attacks;
            check(++active[channel][e[2]] == 1, "Double attack.");
        }
        if ((e[1] & 0xf0) == 0x80)
            check(--active[channel][e[2]] == 0, "Orphan release.");
    }
    check(peaks > 2 && swells > 2 && pressure == 0 && volume == 127, "Expression missing or not neutral at stop.");
    check(active == decltype(active){} && attacks > 0 && attacks * 2 == dry.size(), "Changed note count or stuck notes.");
    set(7, Setting::solo, 1);
    set(7, Setting::drumRhythm, 1);
    const auto groove = play(2048);
    for (int feel : { -80, 80 })
    {
        for (auto setting : drumExpressionSettings)
            set(7, setting, setting == Setting::drumFeel ? feel : 45);
        const auto expressive = play(2048);
        check(expressive == play(127), "Drum expression depends on block size.");
        check(groove.size() == expressive.size() && !groove.empty(), "Drum expression changed event count.");
        int shifted = 0, accented = 0;
        for (int pitch = 0; pitch < 128; ++pitch)
        {
            std::vector<Event> before, after;
            const auto match = [pitch](auto e) { return e[2] == pitch; };
            std::ranges::copy_if(groove, std::back_inserter(before), match);
            std::ranges::copy_if(expressive, std::back_inserter(after), match);
            check(before.size() == after.size(), "Drum expression changed pitches.");
            for (std::size_t i = 0; i < after.size(); ++i)
            {
                check(after[i][1] == before[i][1] && after[i][1] == (i % 2 ? 0x87 : 0x97),
                      "Unexpected drum controller, overlapping stroke or unbalanced note.");
                const int delta = after[i][0] - before[i][0];
                if (pitch == atomsphere::drumKick || i % 2)
                    check(!delta, "Kick or release moved.");
                shifted += delta * feel > 0;
                accented += after[i][3] != before[i][3];
            }
        }
        check(shifted && accented, "No drum timing or dynamics change.");
    }
    for (auto setting : drumExpressionSettings)
        set(7, setting, 0);
    check(groove == play(127), "Reset failed to restore the original drum groove.");
    set(7, Setting::solo, 0);
    set(1, Setting::channel, 1);
    const auto shared = play(2048);
    check(std::ranges::none_of(shared, [](auto e) { return e[1] == 0xb0 || e[1] == 0xd0; }), "Shared channel affected.");
    set(1, Setting::channel, 2);
    set(0, Setting::ccNumber, 11);
    set(0, Setting::ccEnabled, 1);
    const auto custom = play(2048);
    check(std::ranges::none_of(custom, [](auto e) { return e[1] == 0xb0 && e[2] == 11 && e[3] > 96; }), "CC11 collision.");
    processor->releaseResources();
    processor->setPlayHead(nullptr);
}

void testJourneyRender(atomsphere::JourneyShape shape, int palette = 6, int bpm = 64, int bufferSize = 4096, bool steady = false,
                       atomsphere::HarmonicCycle cycle = atomsphere::HarmonicCycle::free)
{
    using namespace atomsphere;
    constexpr int bars = 240, rate = 48000;
    const int samplesPerBeat = rate * 60 / bpm;
    const int duration = bars * beatsPerBar * samplesPerBeat;
    check(rate * 60 % bpm == 0 && bars * beatsPerBar % bpm == 0, "Test requires integral beats and minutes.");
    auto preset = ensemblePresets()[palette];
    preset.harmony.harmonicArc = true;
    preset.harmony.cycle = cycle;
    preset.harmony.cycleBand = cycleEvolutionBand(70);
    preset.harmony.bars = bars;
    const auto harmony = compose(preset.harmony);
    auto score = composeEnsemble(preset, harmony, 0);
    score.layers[3] = composeThematicMotif(preset, harmony, MotifStyle::classic, 0);
    if (steady)
        score.layers[4] = composeSpin(preset, harmony, PulseStyle::classic, 0);
    score.layers[6] = composeBassStyle(preset, harmony, BassStyle::dubBounce, steady);
    score.layers[7] = composeDrumGroove(preset, harmony, DrumGroove::dubAmbient, steady);
    EnsembleExport options { true, true, 84291, true, true, JourneyShape::classic, true, naturalDrums(DrumGroove::dubAmbient) };
    options.shape = shape;
    options.includeMotion = true;
    const auto bytes = encodeEnsembleMidi(score, { 67, 30, 70 }, bpm, options);
    juce::MemoryInputStream stream(bytes.data(), bytes.size(), false);
    juce::MidiFile midi;
    check(midi.readFrom(stream) && midi.getNumTracks() == 10, "Cannot read expressive MIDI export.");
    using Event = std::array<int, 4>;
    const auto event = [](int tick, const juce::MidiMessage& m) {
        const auto* data = m.getRawData();
        return Event { tick, data[0], data[1], m.getRawDataSize() == 3 ? data[2] : -1 };
    };
    std::vector<Event> expected;
    for (int i = 1; i < midi.getNumTracks(); ++i)
        for (auto* e : *midi.getTrack(i))
            if (!e->message.isMetaEvent())
                expected.push_back(event(juce::roundToInt(e->message.getTimeStamp()), e->message));
    std::ranges::sort(expected);

    Transport head;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    processor->setPlayHead(&head);
    processor->setNonRealtime(true);
    processor->prepareToPlay(rate, 4096);
    const auto set = [&](const juce::String& id, int value) {
        auto& p = parameter(*processor, id);
        p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(value)));
    };
    set("preset", palette);
    set("journeyMinutes", bars * beatsPerBar / bpm);
    set("energy", 67);
    set("space", 30);
    set("evolution", 70);
    set("journeyEnabled", 1);
    set(journeyShapeId, static_cast<int>(shape));
    set(arcId, 1);
    set(cycleId, static_cast<int>(cycle));
    set(directorId, 1);
    set(steadyGrooveId, steady);
    set(parameterId(4, Setting::spin), steady);
    set(parameterId(3, Setting::thematicMotif), 1);
    set(parameterId(2, Setting::particleReplies), 1);
    set(parameterId(6, Setting::bassStyle), 1);
    set(parameterId(7, Setting::drumRhythm), 1);
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
    {
        set(parameterId(slot, Setting::enabled), 1);
        const auto p = naturalExpression(static_cast<Layer>(slot));
        const auto d = options.drums;
        const auto values = slot == 7 ? std::array { d.dynamics, d.humanise, d.feel, d.accent, d.finesse }
                                     : std::array { p.dynamics, p.humanise, p.articulation, p.swell, p.aftertouch };
        for (std::size_t i = 0; i < values.size(); ++i)
            set(parameterId(slot, (slot == 7 ? drumExpressionSettings : expressionSettings)[i]), values[i]);
    }
    const auto play = [&](int first, int end, int blockSize) {
        juce::AudioBuffer<float> audio(2, blockSize);
        juce::MidiBuffer buffer;
        std::vector<Event> events;
        head.position.setBpm(bpm);
        for (int sample = first; sample <= end; sample += audio.getNumSamples())
        {
            head.position.setIsPlaying(sample < end);
            head.position.setPpqPosition(static_cast<double>(sample) / samplesPerBeat);
            head.position.setTimeInSeconds(static_cast<double>(sample) / rate);
            audio.setSize(2, sample == end ? 1 : std::min(blockSize, end - sample), false, false, true);
            buffer.clear();
            processor->processBlock(audio, buffer);
            if (first > 0 && shape == JourneyShape::waves && palette == 6 && bpm == 64 && sample < 590 * rate
                && sample + audio.getNumSamples() >= 590 * rate)
            {
                auto editor = openEditor(*processor);
                button(*editor, "A > B").onClick();
                juce::MemoryBlock snapshot;
                processor->getStateInformation(snapshot);
                auto project = juce::AudioProcessor::getXmlFromBinary(snapshot.getData(), static_cast<int>(snapshot.getSize()));
                auto* comparison = project ? project->getChildByName("UniverseComparison") : nullptr;
                check(comparison != nullptr, "Missing Universe comparison.");
                const auto universe = comparison->getAllSubText();
                const auto xml = juce::XmlDocument::parse(universe);
                check(xml != nullptr && xml->getChildByAttribute("id", journeyShapeId) != nullptr
                      && xml->getChildByAttribute("id", journeyShapeId)->getIntAttribute("value") == 1,
                      "Missing Waves shape in saved Universe.");
                editor.reset();
                auto reopened = openEditor(*processor);
                if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
                {
                    check(juce::File(folder).getChildFile("High-Cloud-Waves.atomsphere").replaceWithText(universe),
                          "Cannot save example Universe.");
                    saveLayout(*reopened, "live");
                    reopened->setSize(940, 650);
                    button(*reopened, "Compact").setToggleState(true, juce::sendNotificationSync);
                    saveLayout(*reopened, "playing");
                }
                auto& chords = button(*reopened, "Chords");
                chords.setToggleState(true, juce::sendNotificationSync);
                check(!button(*reopened, "Live").getToggleState() && !button(*reopened, "Conductor").getToggleState(),
                      "Performance tabs were not exclusive.");
                bool found = false;
                for (auto* child : reopened->getChildren())
                    if (child->isVisible() && child->getTitle() == "Chord guide")
                        found = child->getDescription().startsWith("Now Bbmaj9, ")
                             && child->getDescription().contains("Bb   D   F   A   C. Next ");
                check(found, "The chord display lost the actual harmony after a seek.");
                if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
                {
                    for (int width : { 940, 1100 })
                    {
                        if (width == 1100)
                        {
                            button(*reopened, "Compact").setToggleState(false, juce::sendNotificationSync);
                            reopened->setSize(width, 790);
                        }
                        const auto image = reopened->createComponentSnapshot(reopened->getLocalBounds());
                        juce::FileOutputStream stream(juce::File(folder).getChildFile("chords-" + juce::String(width) + ".png"));
                        stream.setPosition(0);
                        stream.truncate();
                        check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save chord guide.");
                    }
                }
                button(*reopened, "Conductor").setToggleState(true, juce::sendNotificationSync);
                check(!chords.getToggleState(), "Conductor did not replace the chord guide.");
                saveLayout(*reopened, "conductor");
                button(*reopened, "Live").setToggleState(true, juce::sendNotificationSync);
                check(!button(*reopened, "Conductor").getToggleState(), "Could not return to the Live view.");
            }
            for (auto e : buffer)
                events.push_back(event(juce::roundToInt((sample + e.samplePosition) * (double(ticksPerBeat) / samplesPerBeat)), e.getMessage()));
        }
        std::ranges::sort(events);
        return events;
    };
    const auto before = std::chrono::steady_clock::now();
    const auto rendered = play(0, duration, bufferSize);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - before);
    std::cout << preset.id << " " << journeyShapeNames[static_cast<int>(shape)] << " " << bpm << " BPM, "
              << rendered.size() << " MIDI events in " << ms.count() << "ms including score preparation and sort.\n";
    processor->setNonRealtime(false);
    const auto seek = play(155 * 4 * samplesPerBeat, 161 * 4 * samplesPerBeat, 127);
    const auto returns = [](const auto& events) {
        std::vector<Event> notes;
        for (const auto& e : events)
            if (e[1] == 0x93 && e[0] >= 156 * ticksPerBar && e[0] < 160 * ticksPerBar)
                notes.push_back(e);
        return notes;
    };
    check((palette != 6 || returns(expected).size() == 3) && returns(rendered) == returns(expected) && returns(rendered) == returns(seek),
          "Resolution memory differs after seek or in MIDI export.");
    if (expected != rendered)
    {
        std::vector<Event> diff;
        std::ranges::set_symmetric_difference(expected, rendered, std::back_inserter(diff));
        std::cerr << "Different events: " << diff.size() << "\n";
        for (std::size_t i = 0; i < std::min<std::size_t>(diff.size(), 12); ++i)
            std::cerr << diff[i][0] << " " << diff[i][1] << " " << diff[i][2] << " " << diff[i][3] << "\n";
        check(false, "MIDI export differed from plug-in playback.");
    }
    processor->releaseResources();
    processor->setPlayHead(nullptr);
}

void profilePerformance()
{
    using namespace atomsphere;
    using Clock = std::chrono::steady_clock;
    const auto micros = [](auto start) {
        return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
    };
    CaptureHistory history(4096);
    for (int i = 0; i < 4096; ++i)
        history.push({ i, i * 1000, captureMessage(0xb0, 11, i % 128) });
    history.publish(4096, 4'096'000);
    for (bool cached : { false, true })
    {
        CaptureHistory::Reader reader;
        const auto start = Clock::now();
        for (int frame = 0; frame < 3000; ++frame)
        {
            if (frame % 2 == 0)
                history.push({ frame, frame * 1000, captureMessage(0xb0, 11, frame % 128) });
            history.publish(frame, frame * 1000);
            if (cached)
                history.refresh(reader, 4096);
            else
                reader.view = history.snapshot(4096);
            check(reader.view.events.size() == 4096 && reader.view.endTick == frame, "Display benchmark dropped data.");
        }
        std::cout << "3,000 display snapshots (" << (cached ? "incremental" : "full") << ") " << micros(start) << " us\n";
    }
    Transport head;
    head.position.setIsPlaying(true);
    head.position.setBpm(96);
    std::array<std::unique_ptr<juce::AudioProcessor>, 4> players;
    constexpr int samples = 128, rate = 48000;
    juce::AudioBuffer<float> audio(2, samples);
    juce::MidiBuffer buffer;
    buffer.ensureSize(4096);
    for (auto& player : players)
    {
        player.reset(createPluginFilter());
        player->setPlayHead(&head);
        player->prepareToPlay(rate, samples);
        parameter(*player, directorId).setValueNotifyingHost(1);
        for (int i = 0; i < 8; ++i)
            parameter(*player, parameterId(i, Setting::enabled)).setValueNotifyingHost(1);
        for (int i = 0; i < 7; ++i)
            for (auto setting : expressionSettings)
                parameter(*player, parameterId(i, setting)).setValueNotifyingHost(0.50f);
    }
    const auto start = Clock::now();
    int events = 0;
    for (int sample = 0; sample < rate * 60; sample += samples)
    {
        head.position.setPpqPosition(sample * 96.0 / (rate * 60));
        head.position.setTimeInSeconds(double(sample) / rate);
        for (auto& player : players)
        {
            buffer.clear();
            player->processBlock(audio, buffer);
            events += buffer.getNumEvents();
        }
    }
    std::cout << "4 instances, 60 s, 128 samples, " << events << " events, " << micros(start) << " us\n";
    check(events > 0, "Empty performance benchmark.");
    for (auto& player : players)
    {
        player->releaseResources();
        player->setPlayHead(nullptr);
    }
}

void testLibrary()
{
    juce::TemporaryFile index(".xml");
    const auto file = index.getFile();
    const auto first = file.getSiblingFile("Studio & live/Sea.atomsphere");
    const auto other = file.getSiblingFile("Studio/Sea.atomsphere");
    using Action = UniverseLibrary::Action;
    check(UniverseLibrary(file).update(first, Action::toggleFavourite), "Cannot favourite a Universe.");
    check(UniverseLibrary(file).update(other) && UniverseLibrary(file).update(first), "Cannot remember recent Universes.");
    const auto entries = UniverseLibrary(file).entries;
    check(entries.size() == 2 && entries[0].file == first && entries[0].favourite && entries[1].file == other,
          "Library mixed up folders or lost a favourite.");
    using View = UniverseLibrary::View;
    const auto favourites = UniverseLibrary(file).matching(View::favourites, " seA ");
    check(favourites.size() == 1 && favourites.front().file == first, "Favourite filter missed the selected file.");
    check(UniverseLibrary(file).matching(View::recent, "& LIVE").size() == 1, "Folder search failed.");
    check(UniverseLibrary(file).update(other, Action::toggleFavourite) && UniverseLibrary(file).entries.front().file == first,
          "Changing favourites reordered recent files.");
    check(UniverseLibrary(file).update(other, Action::forget) && UniverseLibrary(file).entries.size() == 1,
          "Cannot forget a missing file.");
}

void testUniverseBrowser()
{
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    auto editor = openEditor(*processor);
    editor->setSize(940, 650);
    button(*editor, "Compact").setToggleState(true, juce::sendNotificationSync);
    check(!button(*editor, "Harmonic arc").isVisible() && !button(*editor, "Save MIDI capture").isEnabled(),
          "Endless playback should start with no Journey details or exportable capture.");

    juce::TemporaryFile index(".xml");
    UniverseLibrary library(index.getFile());
    auto base = juce::File::getCurrentWorkingDirectory();
    while (base != base.getParentDirectory())
        base = base.getParentDirectory();
    base = base.getChildFile("Music/Universes");
    const auto cloud = base.getChildFile("Ambient/High Cloud.atomsphere");
    const auto tides = base.getChildFile("Dub/Dub Tides.atomsphere");
    check(library.update(base.getChildFile("Ambient/Slow Bloom.atomsphere"))
          && library.update(cloud, UniverseLibrary::Action::toggleFavourite)
          && library.update(tides), "Cannot create test library.");
    const auto folders = library.matching(UniverseLibrary::View::folders, "");
    check(folders.size() == 3 && folders.front().file == cloud && folders.back().file == tides, "Incorrect folder order.");
    using Command = UniverseBrowser::Command;
    std::vector<std::pair<Command, juce::File>> commands;
    UniverseBrowser browser(library, [&](Command action, juce::File file) { commands.emplace_back(action, file); });
    browser.setSize(490, 314);
    juce::CallOutBox callout(browser, button(*editor, "Universes"), editor.get());
    check(editor->getLocalBounds().contains(callout.getBounds()), "Universe browser cropped in Compact.");
    if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        juce::FileOutputStream stream(juce::File(folder).getChildFile("universes.png"));
        stream.setPosition(0);
        stream.truncate();
        check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save browser layout.");
    }
    juce::TextEditor* search = nullptr;
    for (auto* child : browser.getChildren())
        if (auto* field = dynamic_cast<juce::TextEditor*>(child))
            search = field;
    check(search != nullptr, "Missing Universe search.");
    button(browser, "Favourites").setToggleState(true, juce::sendNotificationSync);
    search->setText("Dub", false);
    search->onTextChange();
    check(!button(browser, "Load selected").isEnabled(), "No results still allows loading.");
    search->onReturnKey();
    button(browser, "Recent").setToggleState(true, juce::sendNotificationSync);
    button(browser, "Add favourite").onClick();
    check(UniverseLibrary(index.getFile()).entries.front().favourite, "Favourite not saved.");
    check(commands.empty(), "Browsing triggered an editor action.");
    search->onReturnKey();
    check(commands.size() == 1 && commands.back() == std::pair{ Command::load, tides }, "Enter loaded the wrong item.");
    button(browser, "Forget").onClick();
    check(UniverseLibrary(index.getFile()).entries.size() == 2 && !button(browser, "Load selected").isEnabled(),
          "Forgotten Universe still available.");
    search->setText("", false);
    search->onTextChange();
    button(browser, "Load selected").onClick();
    check(commands.size() == 2 && commands.back() == std::pair{ Command::load, cloud }, "Explicit load failed.");
}

juce::ComboBox& motionTakeMenu(juce::Component& editor)
{
    for (auto* child : editor.getChildren())
        if (auto* box = dynamic_cast<juce::ComboBox*>(child); box && box->getTitle() == "Motion take")
            return *box;
    throw std::runtime_error("Missing Motion take selector.");
}

void testOrbitalSettings()
{
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    auto editor = openEditor(*processor);
    editor->setSize(940, 650);
    const auto set = [&](int slot, Setting key, int value) {
        auto& p = parameter(*processor, parameterId(slot, key));
        p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(value)));
    };
    const auto label = [&](const juce::String& text) {
        for (auto* child : editor->getChildren())
            if (auto* item = dynamic_cast<juce::Label*>(child); item && item->isVisible() && item->getText() == text)
                return true;
        return false;
    };
    const auto checkLayout = [&] {
        std::vector<juce::Rectangle<int>> bounds;
        for (auto* child : editor->getChildren())
        {
            if (!child->isVisible() || !(dynamic_cast<juce::Button*>(child) || dynamic_cast<juce::ComboBox*>(child)
                || dynamic_cast<juce::Slider*>(child) || dynamic_cast<juce::Label*>(child)))
                continue;
            const auto box = child->getBounds();
            check(!box.isEmpty() && editor->getLocalBounds().contains(box), "Missing or clipped Orbital control.");
            for (const auto other : bounds)
                check(!box.intersects(other), "Overlapping Orbital controls.");
            bounds.push_back(box);
        }
    };
    auto& motif = button(*editor, "Orbital 04, Motif, Ch 4");
    const auto row = motif.getBounds();
    set(3, Setting::motifStyle, 3);
    doubleClick(motif);
    check(motif.getBounds() == row && label("ORBITAL 04") && label("Take 1 of 3"), "Missing part context.");
    check(button(*editor, "Expression").getToggleState() && button(*editor, "Thematic").isVisible()
          && !button(*editor, "Rhythm presets").isVisible(), "Unexpected initial Motif controls.");
    button(*editor, "Thematic").setToggleState(true, juce::sendNotificationSync);
    button(*editor, "Natural").onClick();
    checkLayout();
    saveLayout(*editor, "motif");

    auto& particles = button(*editor, "Orbital 03, Particles, Ch 3");
    particles.onClick();
    check(button(*editor, "Reply to Motif").isVisible() && !button(*editor, "Thematic").isVisible(),
          "Reply and Thematic should follow the selected generator.");
    checkLayout();
    set(3, Setting::locked, 1);
    motif.onClick();
    check(label("Locked   Take 1 of 3") && !button(*editor, "Thematic").isEnabled()
          && !button(*editor, "Regenerate").isEnabled(), "Locked Motif allowed a variation edit.");
    set(3, Setting::locked, 0);
    set(3, Setting::ccNumber, 11);
    set(3, Setting::ccEnabled, 1);
    // Changing the performance tab triggers the same refresh as the live editor timer.
    button(*editor, "Chords").setToggleState(true, juce::sendNotificationSync);
    check(label("CC11 overrides Swell") && label("Swell paused") && label("Aftertouch"),
          "CC11 should only suppress Swell.");
    button(*editor, "CC settings").setToggleState(true, juce::sendNotificationSync);
    checkLayout();
    saveLayout(*editor, "cc");
    set(3, Setting::ccEnabled, 0);
    set(0, Setting::channel, 4);
    particles.onClick();
    motif.onClick();
    check(button(*editor, "CC settings").getToggleState() && label("Shared channel"), "Lost tab or channel status.");
    button(*editor, "Expression").setToggleState(true, juce::sendNotificationSync);
    check(label("Swell paused") && label("Aftertouch paused"), "Shared output did not flag the two paused gestures.");
    set(3, Setting::solo, 1);
    button(*editor, "Live").setToggleState(true, juce::sendNotificationSync);
    check(!label("Shared channel") && label("Swell (CC11)") && label("Aftertouch"), "Solo left a stale channel conflict.");

    button(*editor, "Orbital 07, Bass, Ch 7, Off").onClick();
    auto& originalStyle = parameter(*processor, parameterId(6, Setting::bassStyle));
    auto& beatStyle = parameter(*processor, parameterId(6, Setting::beatBass));
    originalStyle.setValueNotifyingHost(1);
    check(originalStyle.convertFrom0to1(1) == 2 && beatStyle.getValue() == 0, "Bass automation range changed.");
    button(*editor, "Regenerate").onClick();
    check(beatStyle.getValue() == 0.5f, "Ambient Flow should advance to Offbeat.");
    button(*editor, "Regenerate").onClick();
    check(beatStyle.getValue() == 1, "Offbeat should advance to Rolling.");
    button(*editor, "Regenerate").onClick();
    auto& answering = parameter(*processor, parameterId(6, Setting::answerBass));
    check(answering.getValue() == 1 && beatStyle.getValue() == 1, "Rolling should advance to Answer.");
    button(*editor, "Regenerate").onClick();
    check(answering.getValue() == 0 && beatStyle.getValue() == 0 && originalStyle.getValue() == 0,
          "Answer should wrap back to Dub.");
    button(*editor, "Steady groove").setToggleState(true, juce::sendNotificationSync);
    check(parameter(*processor, steadyGrooveId).getValue() == 1, "Steady groove control did not update the parameter.");
    check(button(*editor, "Rhythm presets").isVisible() && label("Octave"), "Bass tools missing.");
    button(*editor, "Orbital 08, Drums, Ch 8, Off").onClick();
    check(button(*editor, "Steady groove").getToggleState(), "Bass and Drums must share Steady groove.");
    check(!label("Octave") && label("Feel") && button(*editor, "Rhythm presets").isVisible(), "Incorrect drum controls.");
    checkLayout();
    set(0, Setting::channel, 1);
    set(3, Setting::solo, 0);
    set(7, Setting::enabled, 1);
    set(7, Setting::motionStyle, static_cast<int>(atomsphere::MotionStyle::constellation));
    set(7, Setting::motionRate, 3);
    // A generator can be reassigned in any slot. Vary it without changing the selection.
    for (const auto width : { 940, 1100, 1500 })
    {
        editor->setSize(width, width == 940 ? 650 : width == 1100 ? 790 : 1050);
        for (int i = 0; i < static_cast<int>(atomsphere::layerRoutes.size()); ++i)
        {
            set(7, Setting::type, i);
            button(*editor, "Live").onClick();
            const auto layer = static_cast<atomsphere::Layer>(i);
            check(label("ORBITAL 08") && label("Octave") == (layer != atomsphere::Layer::drums)
                  && button(*editor, "Steady groove").isVisible() == (layer == atomsphere::Layer::bass || layer == atomsphere::Layer::drums)
                  && button(*editor, "Spin").isVisible() == (layer == atomsphere::Layer::pulse)
                  && button(*editor, "Suspensions").isVisible() == (layer == atomsphere::Layer::foundation)
                  && button(*editor, "Thematic").isVisible() == (layer == atomsphere::Layer::motif)
                  && button(*editor, "Reply to Motif").isVisible() == (layer == atomsphere::Layer::particles)
                  && button(*editor, "Rhythm presets").isVisible() == (layer == atomsphere::Layer::bass || layer == atomsphere::Layer::drums),
                  "Reassigning a generator left stale controls.");
            checkLayout();
            bool showingMotion = false;
            for (auto* child : editor->getChildren())
                if (child->getTitle() == "Motion rate")
                    showingMotion = child->isVisible();
            check(motionTakeMenu(*editor).isVisible() == showingMotion, "Stale Motion take selector.");
            check(showingMotion == (layer == atomsphere::Layer::motion), "Wrong Motion selector visibility.");
            if (showingMotion)
                saveLayout(*editor, "motion-" + juce::String(width));
            button(*editor, "CC settings").setToggleState(true, juce::sendNotificationSync);
            checkLayout();
            button(*editor, "Expression").setToggleState(true, juce::sendNotificationSync);
        }
    }
    const auto styleMenu = [&](const juce::String& title) -> juce::ComboBox& {
        for (auto* child : editor->getChildren())
            if (auto* box = dynamic_cast<juce::ComboBox*>(child); box && box->getTitle() == title)
                return *box;
        throw std::runtime_error("Missing style selector.");
    };
    set(7, Setting::variation, 0);
    for (const auto [layer, key, title] : { std::tuple { atomsphere::Layer::drone, Setting::droneStyle, "Drone style" },
                                          std::tuple { atomsphere::Layer::ethereal, Setting::etherealStyle, "Ethereal style" } })
    {
        set(7, Setting::type, static_cast<int>(layer));
        button(*editor, "Live").onClick();
        auto& styles = styleMenu(title);
        auto& saved = parameter(*processor, parameterId(7, key));
        check(styles.isVisible() && styles.getNumItems() == 3 && styles.getSelectedId() == 1 && label("Take 1 of 3"),
              "Sustained style should start on Classic, take 1.");
        styles.setSelectedItemIndex(2, juce::sendNotificationSync);
        button(*editor, "Regenerate").onClick();
        button(*editor, "Live").onClick();
        check(saved.getValue() == 1 && styles.getSelectedId() == 3 && label("Take 2 of 3"), "Regenerate changed the style instead of its take.");
        checkLayout();
        saveLayout(*editor, layer == atomsphere::Layer::drone ? "drone" : "ethereal");
        set(7, Setting::locked, 1);
        button(*editor, "Live").onClick();
        check(!styles.isEnabled(), "A locked Orbital allowed a style change.");
        set(7, Setting::locked, 0);
        set(7, key, 0);
        set(7, Setting::variation, 0);
    }
    set(7, Setting::type, static_cast<int>(atomsphere::Layer::motion));
    button(*editor, "Live").onClick();
    auto& menu = motionTakeMenu(*editor);
    auto& variation = parameter(*processor, parameterId(7, Setting::variation));
    const auto value = [&] { return static_cast<int>(variation.convertFrom0to1(variation.getValue())); };
    for (int style = 0; style < static_cast<int>(atomsphere::motionStyleNames.size()); ++style)
    {
        const int before = value();
        set(7, Setting::motionStyle, style);
        button(*editor, "Live").onClick();
        check(menu.getNumItems() == 3 && menu.getSelectedItemIndex() == before && value() == before
              && menu.getTooltip().startsWith(atomsphere::motionStyleNames[style]), "Changing Motion style lost the take.");
        for (int i = 0; i < 3; ++i)
        {
            const auto name = menu.getItemText(i).fromLastOccurrenceOf(juce::String::charToString(0xb7), false, false).trim();
            check(name.isNotEmpty() && menu.getTooltip().contains(name), "Motion take missing its description.");
            menu.setSelectedItemIndex(i, juce::sendNotificationSync);
            check(value() == i && menu.getText() == menu.getItemText(i), "Direct take selection failed.");
        }
        button(*editor, "Regenerate").onClick();
        check(value() == 0 && menu.getSelectedId() == 1, "Regenerate lost sync with the named take.");
    }
    set(7, Setting::variation, 2);
    check(menu.getText().endsWith("Quick Turn"), "Host variation failed to update the take.");
    set(7, Setting::locked, 1);
    button(*editor, "Live").onClick();
    check(!menu.isEnabled(), "A locked Motion allowed take selection.");
    set(7, Setting::locked, 0);
    button(*editor, "Orbital settings").setToggleState(false, juce::sendNotificationSync);
    check(!menu.isVisible(), "Motion take remained visible after closing settings.");
    check(!label("OUTPUT") && !label("ORBITAL 08") && label("ENERGY"), "Closing settings left controls over the macros.");
}

void testMotionUniverse()
{
    using namespace atomsphere;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    const auto set = [&](Setting key, int value) {
        auto& p = parameter(*processor, parameterId(7, key));
        p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(value)));
    };
    set(Setting::type, static_cast<int>(Layer::motion));
    set(Setting::motionStyle, static_cast<int>(MotionStyle::bloom));
    set(Setting::motionRate, static_cast<int>(MotionRate::dotted));
    set(Setting::variation, 1);
    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    auto project = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    check(project != nullptr, "Invalid Motion session.");
    // Load the shipped pre-Motion Universe through the comparison slot.
    const auto example = juce::File(__FILE__).getSiblingFile("../../examples/High-Cloud-Waves.atomsphere");
    check(example.existsAsFile(), "Missing High Cloud example.");
    project->deleteAllChildElementsWithTagName("UniverseComparison");
    project->createNewChildElement("UniverseComparison")->addTextElement(example.loadFileAsString());
    juce::AudioProcessor::copyXmlToBinary(*project, saved);
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    auto editor = openEditor(*processor);
    auto& type = parameter(*processor, parameterId(7, Setting::type));
    auto& style = parameter(*processor, parameterId(7, Setting::motionStyle));
    auto& rate = parameter(*processor, parameterId(7, Setting::motionRate));
    button(*editor, "B").onClick();
    check(type.convertFrom0to1(type.getValue()) == static_cast<int>(Layer::drums) && style.getValue() == 0 && rate.getValue() == 0,
          "The older Universe lost Drums or inherited Motion settings.");
    button(*editor, "A").onClick();
    check(type.convertFrom0to1(type.getValue()) == static_cast<int>(Layer::motion) && style.convertFrom0to1(style.getValue()) == static_cast<int>(MotionStyle::bloom) && rate.getValue() == 1,
          "Motion and Bloom did not survive the Universe round trip.");
    doubleClick(button(*editor, "Orbital 08, Motion, Ch 8, Off"));
    check(motionTakeMenu(*editor).getText().endsWith("Descending"), "Universe lost the named Bloom take.");
    editor.reset();
    auto reopened = openEditor(*processor);
    doubleClick(button(*reopened, "Orbital 08, Motion, Ch 8, Off"));
    check(motionTakeMenu(*reopened).getText().endsWith("Descending"), "Reopening lost the named Motion take.");
}

void testMotionSlot()
{
    using namespace atomsphere;
    constexpr std::size_t slot = 8;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    const auto value = [&](Setting setting) {
        auto& p = parameter(*processor, parameterId(slot, setting));
        return static_cast<int>(p.convertFrom0to1(p.getValue()));
    };
    check(value(Setting::enabled) == 0 && value(Setting::type) == static_cast<int>(Layer::motion) && value(Setting::channel) == 9,
          "Slot 9 should start with Motion on channel 9, switched off.");
    // Every new parameter follows the ones which existing projects already use.
    const auto& all = processor->getParameters();
    const int first = all.size() - static_cast<int>(slotSettings);
    for (int i = 0; i < all.size(); ++i)
        check(dynamic_cast<juce::RangedAudioParameter&>(*all[i]).getParameterID().startsWith("orbital9") == (i >= first),
              "Slot 9 moved an existing host parameter.");
    {
        auto editor = openEditor(*processor);
        button(*editor, "Orbital 09, Motion, Ch 9, Off").onClick();
        check(button(*editor, "Orbital 09, Motion, Ch 9, Off").getToggleState(), "Slot 9 cannot be selected.");
        editor->setSize(1100, 790);
        const auto set = [&](Setting key, int choice) {
            auto& p = parameter(*processor, parameterId(slot, key));
            p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(choice)));
        };
        set(Setting::enabled, 1);
        set(Setting::motionStyle, static_cast<int>(MotionStyle::constellation));
        set(Setting::motionRate, static_cast<int>(MotionRate::triplet));
        doubleClick(button(*editor, "Orbital 07, Bass, Ch 7, Off"));
        button(*editor, "Live").onClick();
        button(*editor, "Orbital 09, Motion, Ch 9").onClick();
        check(motionTakeMenu(*editor).isVisible(), "Slot 9 lost its Motion controls.");
        saveLayout(*editor, "motion-slot");
    }
    {
        // The manual shows the newer parts in the slots where players will find them.
        std::unique_ptr<juce::AudioProcessor> example(createPluginFilter());
        const auto set = [&](std::size_t index, Setting key, int choice) {
            auto& p = parameter(*example, parameterId(index, key));
            p.setValueNotifyingHost(p.convertTo0to1(static_cast<float>(choice)));
        };
        set(1, Setting::droneStyle, static_cast<int>(DroneStyle::tide));
        for (const std::size_t index : { 6, 7, 8 })
            set(index, Setting::enabled, 1);
        set(6, Setting::answerBass, 1);
        set(7, Setting::handPercussion, 1);
        set(8, Setting::motionStyle, static_cast<int>(MotionStyle::phase));
        auto editor = openEditor(*example);
        editor->setSize(940, 650);
        doubleClick(button(*editor, "Orbital 02, Drone, Ch 2"));
        button(*editor, "Live").onClick();
        saveLayout(*editor, "drone-tide");
        button(*editor, "Orbital 07, Bass, Ch 7").onClick();
        button(*editor, "Live").onClick();
        saveLayout(*editor, "answer-bass");
    }

    juce::MemoryBlock current;
    processor->getStateInformation(current);
    auto project = juce::AudioProcessor::getXmlFromBinary(current.getData(), static_cast<int>(current.getSize()));
    check(project != nullptr, "Cannot read the project.");
    std::vector<std::pair<juce::RangedAudioParameter*, float>> defaults;
    for (std::size_t setting = 0; setting < slotSettings; ++setting)
    {
        const auto id = parameterId(slot, static_cast<Setting>(setting));
        project->removeChildElement(project->getChildByAttribute("id", id), true);
        defaults.emplace_back(&parameter(*processor, id), parameter(*processor, id).getDefaultValue());
    }
    const auto example = juce::File(__FILE__).getSiblingFile("../../examples/High-Cloud-Waves.atomsphere").loadFileAsString();
    check(!example.contains("orbital9"), "The example must stay an eight-slot Universe.");
    project->deleteAllChildElementsWithTagName("UniverseComparison");
    project->createNewChildElement("UniverseComparison")->addTextElement(example);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary(*project, old);
    const auto dirty = [&] {
        for (auto& [p, original] : defaults)
            p->setValueNotifyingHost(original > 0.5f ? 0.0f : 1.0f);
    };
    const auto reset = [&] {
        return std::ranges::all_of(defaults, [](const auto& item) { return std::abs(item.first->getValue() - item.second) < 1.0e-5f; });
    };
    dirty();
    processor->setStateInformation(old.getData(), static_cast<int>(old.getSize()));
    check(reset(), "An older project inherited settings in slot 9.");
    auto editor = openEditor(*processor);
    dirty();
    button(*editor, "B").onClick();
    check(reset(), "An older Universe inherited settings in slot 9.");

    // The factory notes already in use keep their jobs.
    for (const bool pads : { false, true })
    {
        const auto profile = factoryControls(pads);
        const int base = pads ? 36 : 60;
        const auto target = [&](int note) {
            const auto entries = profile.entries();
            const auto it = std::ranges::find_if(entries, [&](const auto& m) { return m.type == MidiControlType::note && m.number == note; });
            check(it != entries.end(), "Missing factory control.");
            return it->target;
        };
        check(target(base) == ControlTarget { Control::enabled, 0 } && target(base + 7) == ControlTarget { Control::enabled, 7 }
              && target(base + 8) == ControlTarget { Control::build } && target(base + 16) == ControlTarget { Control::markCapture }
              && target(base + 17) == ControlTarget { Control::enabled, 8 }, "A factory Conductor note moved.");
    }

    Tonality largest { static_cast<int>(ensemblePresets().size()) - 1, 11, static_cast<int>(scales().size()) - 1, 100, 100,
                       maxBars, static_cast<HarmonicCycle>(cycleNames.size() - 1), 3 };
    largest.rates.fill(static_cast<MotionRate>(motionRateNames.size() - 1));
    check(largest.customKey() > 0 && Tonality::fromCustomKey(largest.customKey()) == largest, "Nine Motion rates overflow the score key.");
}

void testComparison()
{
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    auto& arc = parameter(*processor, arcId);
    auto& journey = parameter(*processor, "journeyEnabled");
    auto& energy = parameter(*processor, "energy");
    auto& motion = parameter(*processor, "reducedMotion");
    check(arc.getValue() == 0, "Arc should default off.");
    journey.setValueNotifyingHost(1);
    energy.setValueNotifyingHost(0.41f);
    juce::MemoryBlock snapshot;
    {
        auto editor = openEditor(*processor);
        check(button(*editor, "A").getToggleState() && button(*editor, "Harmonic arc").isEnabled(), "Initial comparison controls.");
        button(*editor, "B").onClick();
        check(energy.getValue() == 0.41f, "First switch must clone A.");
        button(*editor, "Orbital settings").setToggleState(true, juce::sendNotificationSync);
        button(*editor, "Expression").setToggleState(true, juce::sendNotificationSync);
        check(button(*editor, "Natural").isVisible(), "Cannot access Expression.");
        button(*editor, "Natural").onClick();
        auto& swell = parameter(*processor, parameterId(0, Setting::swell));
        check(swell.getValue() > 0, "Natural did not apply.");
        button(*editor, "CC settings").setToggleState(true, juce::sendNotificationSync);
        check(!button(*editor, "Expression").getToggleState() && button(*editor, "CC modulation").isVisible()
              && !button(*editor, "Natural").isVisible() && swell.getValue() > 0, "CC tab changed expression.");
        button(*editor, "Expression").setToggleState(true, juce::sendNotificationSync);
        check(!button(*editor, "CC modulation").isVisible(), "Expression did not hide the CC controls.");
        editor->setSize(940, 650);
        saveLayout(*editor, "expression");
        auto& rhythm = parameter(*processor, parameterId(7, Setting::drumRhythm));
        rhythm.setValueNotifyingHost(rhythm.convertTo0to1(1));
        button(*editor, "Orbital 08, Drums, Ch 8, Off").onClick();
        check(button(*editor, "Kit mapping").isVisible() && button(*editor, "MIDI template").isVisible()
              && button(*editor, "Natural").isVisible(), "Missing drum tools.");
        auto& feel = parameter(*processor, parameterId(7, Setting::drumFeel));
        button(*editor, "Natural").onClick();
        check(feel.getValue() > 0.5f && parameter(*processor, parameterId(7, Setting::swell)).getValue() == 0,
              "Dub Natural affected the wrong parameters.");
        saveLayout(*editor, "drums");
        button(*editor, "Reset").onClick();
        check(feel.getValue() == 0.5f && swell.getValue() > 0, "Drum Reset altered pitched settings.");
        rhythm.setValueNotifyingHost(1);
        button(*editor, "Natural").onClick();
        check(feel.getValue() < 0.5f, "Progressive Natural did not apply negative Feel.");
        arc.setValueNotifyingHost(1);
        parameter(*processor, cycleId).setValueNotifyingHost(0.5f);
        parameter(*processor, journeyShapeId).setValueNotifyingHost(0.75f);
        parameter(*processor, steadyGrooveId).setValueNotifyingHost(1);
        energy.setValueNotifyingHost(0.73f);
        motion.setValueNotifyingHost(1);
        processor->getStateInformation(snapshot);
        button(*editor, "A").onClick();
        check(swell.getValue() == 0, "Expression leaked from B to A.");
        check(arc.getValue() == 0 && energy.getValue() == 0.41f && motion.getValue() == 1, "A lost its edits or reset motion.");
    }
    std::unique_ptr<juce::AudioProcessor> restored(createPluginFilter());
    restored->setStateInformation(snapshot.getData(), static_cast<int>(snapshot.getSize()));
    auto editor = openEditor(*restored);
    auto& restoredArc = parameter(*restored, arcId);
    auto& shape = parameter(*restored, journeyShapeId);
    check(parameter(*restored, steadyGrooveId).getValue() == 1, "Lost steady groove on reload.");
    check(parameter(*restored, cycleId).getValue() == 0.5f, "Lost chord cycle on reload.");
    check(shape.getValue() == 0.75f, "Lost Journey shape on reload.");
    auto& restoredEnergy = parameter(*restored, "energy");
    check(parameter(*restored, parameterId(0, Setting::swell)).getValue() > 0, "Lost Expression on reload.");
    check(parameter(*restored, parameterId(7, Setting::drumFeel)).getValue() < 0.5f, "Lost drum Feel on reload.");
    check(button(*editor, "B").getToggleState() && restoredArc.getValue() == 1 && restoredEnergy.getValue() == 0.73f,
          "Active B did not survive project reload.");
    button(*editor, "A").onClick();
    check(parameter(*restored, steadyGrooveId).getValue() == 0, "Steady groove leaked across snapshots.");
    check(parameter(*restored, cycleId).getValue() == 0, "Harmonic cycle leaked across snapshots.");
    check(shape.getValue() == 0, "Journey shape leaked across snapshots.");
    check(parameter(*restored, parameterId(7, Setting::drumFeel)).getValue() == 0.5f, "Drum Feel leaked across snapshots.");
    check(restoredArc.getValue() == 0 && restoredEnergy.getValue() == 0.41f, "Inactive A did not survive project reload.");
    button(*editor, "A > B").onClick();
    button(*editor, "B").onClick();
    check(restoredArc.getValue() == 0 && restoredEnergy.getValue() == 0.41f, "Copy to B failed.");
    if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
        for (const auto width : { 940, 1100 })
        {
            editor->setSize(width, width == 940 ? 650 : 790);
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            juce::FileOutputStream stream(juce::File(folder).getChildFile(juce::String(width) + ".png"));
            stream.setPosition(0);
            stream.truncate();
            check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save layout.");
        }
    editor->setSize(940, 650);
    auto& compact = button(*editor, "Compact");
    compact.setToggleState(true, juce::sendNotificationSync);
    check(editor->getHeight() == 426 && !button(*editor, "Genesis").isVisible(), "Compact view failed to collapse.");
    auto& settings = button(*editor, "Orbital settings");
    auto& drums = button(*editor, "Orbital 08, Drums, Ch 8, Off");
    auto& foundation = button(*editor, "Orbital 01, Foundation, Ch 1");
    doubleClick(drums);
    check(settings.getToggleState() && button(*editor, "Kit mapping").isVisible(), "Double-click did not open drums.");
    doubleClick(foundation);
    check(settings.getToggleState() && !button(*editor, "Kit mapping").isVisible(), "Switching Orbitals closed the panel.");
    doubleClick(foundation);
    check(!settings.getToggleState() && compact.getToggleState() && editor->getHeight() == 426,
          "Double-clicking the selected Orbital did not restore Compact.");
    saveLayout(*editor, "compact");
    button(*editor, "Orbital settings").setToggleState(true, juce::sendNotificationSync);
    check(!compact.getToggleState() && editor->getHeight() == 650 && button(*editor, "Expression").isVisible(),
          "Orbital settings did not restore the full editor.");

    // A project saved before Journey shapes existed can be loaded over
    // an instance which already has a non-default shape selected.
    auto legacy = juce::AudioProcessor::getXmlFromBinary(snapshot.getData(), static_cast<int>(snapshot.getSize()));
    check(legacy != nullptr, "Invalid comparison snapshot.");
    legacy->removeChildElement(legacy->getChildByAttribute("id", journeyShapeId), true);
    legacy->removeChildElement(legacy->getChildByAttribute("id", steadyGrooveId), true);
    legacy->removeChildElement(legacy->getChildByAttribute("id", cycleId), true);
    parameter(*restored, cycleId).setValueNotifyingHost(1);
    const auto beatId = parameterId(6, Setting::beatBass);
    legacy->removeChildElement(legacy->getChildByAttribute("id", beatId), true);
    parameter(*restored, beatId).setValueNotifyingHost(1);
    for (const auto& id : { parameterId(6, Setting::answerBass), parameterId(7, Setting::handPercussion),
                            parameterId(1, Setting::droneStyle), parameterId(5, Setting::etherealStyle) })
    {
        legacy->removeChildElement(legacy->getChildByAttribute("id", id), true);
        parameter(*restored, id).setValueNotifyingHost(1);
    }
    const auto spinId = parameterId(4, Setting::spin);
    legacy->removeChildElement(legacy->getChildByAttribute("id", spinId), true);
    parameter(*restored, spinId).setValueNotifyingHost(1);
    const auto motionStyleId = parameterId(7, Setting::motionStyle);
    legacy->removeChildElement(legacy->getChildByAttribute("id", motionStyleId), true);
    parameter(*restored, motionStyleId).setValueNotifyingHost(1);
    const auto suspensionsId = parameterId(0, Setting::suspensions);
    legacy->removeChildElement(legacy->getChildByAttribute("id", suspensionsId), true);
    parameter(*restored, suspensionsId).setValueNotifyingHost(1);
    parameter(*restored, steadyGrooveId).setValueNotifyingHost(1);
    juce::MemoryBlock oldProject;
    juce::AudioProcessor::copyXmlToBinary(*legacy, oldProject);
    shape.setValueNotifyingHost(1);
    restored->setStateInformation(oldProject.getData(), static_cast<int>(oldProject.getSize()));
    check(parameter(*restored, beatId).getValue() == 0 && parameter(*restored, spinId).getValue() == 0
          && parameter(*restored, suspensionsId).getValue() == 0
          && parameter(*restored, motionStyleId).getValue() == 0
          && parameter(*restored, parameterId(6, Setting::answerBass)).getValue() == 0
          && parameter(*restored, parameterId(7, Setting::handPercussion)).getValue() == 0
          && parameter(*restored, parameterId(1, Setting::droneStyle)).getValue() == 0
          && parameter(*restored, parameterId(5, Setting::etherealStyle)).getValue() == 0
          && parameter(*restored, steadyGrooveId).getValue() == 0,
          "Older projects inherited rhythm switches.");
    check(parameter(*restored, cycleId).getValue() == 0, "Older projects must use Free harmony.");
    check(shape.getValue() == 0 && restoredArc.getValue() == 1, "Older projects must open in Classic.");
}
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI juce;
    try
    {
        testLibrary();
        testUniverseBrowser();
        testOrbitalSettings();
        std::cout << "PASS: Orbital settings layouts, generator tools, channel sharing and CC11 priority.\n";
        testMotionUniverse();
        testMotionSlot();
        testComparison();
        testExpressionPlayback();
        if (juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_PROFILE", "") == "1")
            profilePerformance();
        for (int i = 0; i < atomsphere::journeyShapeNames.size(); ++i)
            testJourneyRender(static_cast<atomsphere::JourneyShape>(i));
        testJourneyRender(atomsphere::JourneyShape::classic, 6, 64, 511, true);
        testJourneyRender(atomsphere::JourneyShape::classic, 0, 64, 511, true, atomsphere::HarmonicCycle::four);
        constexpr std::array tempi { 60, 80, 96, 120, 160 };
        for (int i = 0; i < atomsphere::ensemblePresets().size(); ++i)
            testJourneyRender(static_cast<atomsphere::JourneyShape>(i % 5), i, tempi[i % 5], 511);
        std::cout << "PASS: Pitched and drum expression, block timing, note ownership, stop and shared channels.\n";
        std::cout << "PASS: A/B switching, project restore, copy and shared motion settings.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
