#include "plugin/OrbitalParameters.h"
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

juce::Button& button(juce::AudioProcessorEditor& editor, const juce::String& text)
{
    for (auto* child : editor.getChildren())
        if (auto* item = dynamic_cast<juce::Button*>(child); item && item->getButtonText() == text)
            return *item;
    throw std::runtime_error("Missing button " + text.toStdString());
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
    const auto play = [&](int blockSize)
    {
        std::vector<Event> events;
        juce::AudioBuffer<float> audio(2, blockSize);
        juce::MidiBuffer midi;
        constexpr int duration = 24000 * 33;
        head.position.setBpm(120.0);
        for (int start = 0; start <= duration; start += audio.getNumSamples())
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
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditorAndMakeActive());
        check(button(*editor, "A").getToggleState() && button(*editor, "Harmonic arc").isEnabled(), "Initial comparison controls.");
        button(*editor, "B").onClick();
        check(energy.getValue() == 0.41f, "First switch must clone A.");
        button(*editor, "Orbital settings").setToggleState(true, juce::sendNotificationSync);
        button(*editor, "Expression").setToggleState(true, juce::sendNotificationSync);
        check(button(*editor, "Natural").isVisible(), "Cannot access Expression.");
        button(*editor, "Natural").onClick();
        auto& swell = parameter(*processor, parameterId(0, Setting::swell));
        check(swell.getValue() > 0, "Natural did not apply.");
        if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
        {
            editor->setSize(940, 650);
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            juce::FileOutputStream stream(juce::File(folder).getChildFile("expression.png"));
            stream.setPosition(0);
            stream.truncate();
            check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save Expression layout.");
        }
        auto& rhythm = parameter(*processor, parameterId(7, Setting::drumRhythm));
        rhythm.setValueNotifyingHost(rhythm.convertTo0to1(1));
        button(*editor, "Orbital 08, Drums, Ch 8, Off").onClick();
        check(button(*editor, "Kit mapping").isVisible() && button(*editor, "MIDI template").isVisible()
              && button(*editor, "Natural").isVisible(), "Missing drum tools.");
        auto& feel = parameter(*processor, parameterId(7, Setting::drumFeel));
        button(*editor, "Natural").onClick();
        check(feel.getValue() > 0.5f && parameter(*processor, parameterId(7, Setting::swell)).getValue() == 0,
              "Dub Natural affected the wrong parameters.");
        if (const auto folder = juce::SystemStats::getEnvironmentVariable("ATOMSPHERE_TEST_IMAGES", ""); folder.isNotEmpty())
        {
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            juce::FileOutputStream stream(juce::File(folder).getChildFile("drums.png"));
            stream.setPosition(0);
            stream.truncate();
            check(juce::PNGImageFormat().writeImageToStream(image, stream), "Unable to save drum layout.");
        }
        button(*editor, "Reset").onClick();
        check(feel.getValue() == 0.5f && swell.getValue() > 0, "Drum Reset altered pitched settings.");
        rhythm.setValueNotifyingHost(1);
        button(*editor, "Natural").onClick();
        check(feel.getValue() < 0.5f, "Progressive Natural did not apply negative Feel.");
        arc.setValueNotifyingHost(1);
        energy.setValueNotifyingHost(0.73f);
        motion.setValueNotifyingHost(1);
        processor->getStateInformation(snapshot);
        button(*editor, "A").onClick();
        check(swell.getValue() == 0, "Expression leaked from B to A.");
        check(arc.getValue() == 0 && energy.getValue() == 0.41f && motion.getValue() == 1, "A lost its edits or reset motion.");
    }
    std::unique_ptr<juce::AudioProcessor> restored(createPluginFilter());
    restored->setStateInformation(snapshot.getData(), static_cast<int>(snapshot.getSize()));
    std::unique_ptr<juce::AudioProcessorEditor> editor(restored->createEditorAndMakeActive());
    auto& restoredArc = parameter(*restored, arcId);
    auto& restoredEnergy = parameter(*restored, "energy");
    check(parameter(*restored, parameterId(0, Setting::swell)).getValue() > 0, "Lost Expression on reload.");
    check(parameter(*restored, parameterId(7, Setting::drumFeel)).getValue() < 0.5f, "Lost drum Feel on reload.");
    check(button(*editor, "B").getToggleState() && restoredArc.getValue() == 1 && restoredEnergy.getValue() == 0.73f,
          "Active B did not survive project reload.");
    button(*editor, "A").onClick();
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
}
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI juce;
    try
    {
        testComparison();
        testExpressionPlayback();
        std::cout << "PASS: Pitched and drum expression, block timing, note ownership, stop and shared channels.\n";
        std::cout << "PASS: A/B switching, project restore, copy and shared motion settings.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
