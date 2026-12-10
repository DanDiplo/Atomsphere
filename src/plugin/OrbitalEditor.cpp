#include "plugin/OrbitalEditor.h"
#include "plugin/TakeRecorder.h"
#include "plugin/UniverseFiles.h"
#include "core/Genesis.h"
#include "core/Journey.h"
#include "core/MidiFile.h"
#include "core/Modulation.h"

namespace atomsphere::plugin
{
namespace
{
void configureSlider(juce::Slider& slider)
{
    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
}

void setParameter(juce::AudioProcessorValueTreeState& state, const juce::String& id, int value)
{
    auto* parameter = state.getParameter(id);
    const float normalised = parameter->convertTo0to1(static_cast<float>(value));
    if (parameter->getValue() == normalised)
        return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(normalised);
    parameter->endChangeGesture();
}

constexpr std::array captureMinutes { 5, 10, 30, 60 };
}

OrbitalEditor::OrbitalEditor(juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& parameters,
                             const std::atomic<unsigned>& playing, const TakeRecorder& takes,
                             const PerformanceStatus& nowPlaying, DrumTemplateStore& templates)
    : AudioProcessorEditor(processor), state(parameters), activity(playing), recorder(takes), performance(nowPlaying), drumTemplates(templates)
{
    setLookAndFeel(&look);
    title.setText("ATOMSPHERE", juce::dontSendNotification);
    title.setFont(look.heading(30.0f));
    selected.setFont(look.heading(16.0f));
    orbitalsLabel.setText("ORBITALS", juce::dontSendNotification);
    tonalLabel.setText("TONAL CENTRE / SCALE", juce::dontSendNotification);
    harmonyLabel.setText("HARMONY", juce::dontSendNotification);
    tempoLabel.setText("HOST TEMPO", juce::dontSendNotification);
    typeLabel.setText("Generator", juce::dontSendNotification);
    channelLabel.setText("MIDI channel", juce::dontSendNotification);
    variationLabel.setText("Variation", juce::dontSendNotification);
    seedLabel.setText("GENESIS SEED", juce::dontSendNotification);
    preset.setTitle("Preset");
    rootPicker.setTitle("Tonal root");
    scalePicker.setTitle("Scale");
    type.setTitle("Generator");
    channel.setTitle("MIDI channel");
    variation.setTitle("Variation");
    drumGroove.setTitle("Drum groove");
    for (const auto& item : ensemblePresets())
        preset.addItem(displayText(item.name), preset.getNumItems() + 1);
    rootPicker.addItem("Preset root", 1);
    for (const auto* root : rootNames)
        rootPicker.addItem(root, rootPicker.getNumItems() + 1);
    scalePicker.addItem("Preset scale", 1);
    for (const auto& scale : scales())
        scalePicker.addItem(displayText(scale.name).replaceCharacter('-', ' '), scalePicker.getNumItems() + 1);
    for (const auto& route : layerRoutes)
        type.addItem(displayText(route.name), type.getNumItems() + 1);
    for (int i = 1; i <= 16; ++i)
        channel.addItem(juce::String(i), i);
    for (int i = 1; i <= orbitalVariations; ++i)
        variation.addItem(juce::String(i), i);
    for (const auto* groove : drumGrooveNames)
        drumGroove.addItem(groove, drumGroove.getNumItems() + 1);

    for (auto* label : { &orbitalsLabel, &tonalLabel, &harmonyLabel, &tempoLabel, &seedLabel })
    {
        label->setFont(look.controls(11.0f));
        label->setColour(juce::Label::textColourId, theme::muted);
        addAndMakeVisible(*label);
    }
    for (auto* label : { &harmonyValue, &tempoValue })
    {
        label->setFont(look.heading(17.0f));
        addAndMakeVisible(*label);
    }
    journeyStatus.setJustificationType(juce::Justification::centredRight);
    for (auto* label : { &title, &selected, &typeLabel, &channelLabel, &variationLabel, &captureStatus, &journeyStatus, &templateName })
        addAndMakeVisible(*label);
    captureWindow.setTitle("Capture window");
    ccShape.setTitle("CC waveform");
    for (const auto* shape : modulationShapeNames)
        ccShape.addItem(shape, ccShape.getNumItems() + 1);
    for (const int minutes : captureMinutes)
        captureWindow.addItem("Last " + juce::String(minutes) + " min", captureWindow.getNumItems() + 1);
    for (auto* box : { &preset, &rootPicker, &scalePicker, &type, &channel, &variation, &drumGroove, &captureWindow, &ccShape })
        addAndMakeVisible(*box);
    for (auto* button : { &generate, &cc, &enabled, &solo, &locked, &ccEnabled, &details, &reducedMotion, &journey })
        addAndMakeVisible(*button);
    for (auto* button : { &regenerate, &rhythmPreset, &drumKit, &drumTemplateButton, &genesisButton, &rollSeed, &captureButton, &saveUniverse, &openUniverse, &helpButton })
        addAndMakeVisible(*button);
    genesisButton.setColour(juce::TextButton::buttonColourId, theme::accent);
    genesisButton.setColour(juce::TextButton::textColourOffId, theme::background);
    generate.getProperties().set("primaryAction", true);
    addAndMakeVisible(performanceView);
    seed.setTitle("Genesis seed");
    seed.getProperties().set("entryOnly", true);
    addAndMakeVisible(seed);
    seed.setSliderStyle(juce::Slider::IncDecButtons);
    seed.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 92, 24);
    seed.setWantsKeyboardFocus(true);
    journeyMinutes.setTitle("Journey duration in minutes");
    journeyMinutes.setSliderStyle(juce::Slider::IncDecButtons);
    journeyMinutes.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 55, 22);
    journeyMinutes.setTextValueSuffix(" min");
    addAndMakeVisible(journeyMinutes);

    constexpr std::array macroNames { "Energy", "Space", "Evolution" };
    constexpr std::array macroIds { "energy", "space", "evolution" };
    constexpr std::array macroTips {
        "Higher Energy lets more optional notes through. Foundation chords stay steady.",
        "Higher Space leaves more gaps by dropping optional MIDI notes.",
        "Higher Evolution brings in more alternate Motif pitches and octave shifts in Particles."
    };
    const std::array macroColours { theme::accent, juce::Colour(0xff8bcddc), juce::Colour(0xffe6c283) };
    constexpr std::array settingNames { "Density", "Octave", "Velocity trim" };
    constexpr std::array settingTips {
        "How much of this Orbital's part gets through.",
        "Shift this Orbital up or down in octaves.",
        "Add or subtract MIDI velocity from this Orbital's notes."
    };
    for (std::size_t i = 0; i < macroSliders.size(); ++i)
    {
        macroLabels[i].setText(juce::String(macroNames[i]).toUpperCase(), juce::dontSendNotification);
        macroSliders[i].setTitle(macroNames[i]);
        settingLabels[i].setText(settingNames[i], juce::dontSendNotification);
        settingSliders[i].setTitle(settingNames[i]);
        macroLabels[i].setJustificationType(juce::Justification::centred);
        macroLabels[i].setColour(juce::Label::textColourId, theme::muted);
        addAndMakeVisible(macroSliders[i]);
        macroSliders[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        macroSliders[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 32);
        macroSliders[i].setColour(juce::Slider::rotarySliderFillColourId, macroColours[i]);
        const auto& parameter = *state.getParameter(macroIds[i]);
        macroSliders[i].setDoubleClickReturnValue(true, parameter.convertFrom0to1(parameter.getDefaultValue()));
        macroSliders[i].setWantsKeyboardFocus(true);
        const auto tip = juce::String(macroTips[i])
                       + "\nDrag to adjust, click the value to type, or double-click the ring to reset.";
        macroSliders[i].setTooltip(tip);
        macroLabels[i].setTooltip(tip);
        configureSlider(settingSliders[i]);
        settingSliders[i].setTooltip(settingTips[i]);
        addAndMakeVisible(macroLabels[i]);
        addAndMakeVisible(settingLabels[i]);
        addAndMakeVisible(settingSliders[i]);
        macroAttachments[i] = std::make_unique<SliderAttachment>(state, macroIds[i], macroSliders[i]);
    }
    constexpr std::array modulationNames { "CC number", "Low", "High", "Cycle (beats)" };
    constexpr std::array modulationTips {
        "The MIDI CC number sent on this Orbital's output channel. CC1 is the mod wheel.",
        "Minimum MIDI CC value for this cycle.",
        "Maximum MIDI CC value for this cycle.",
        "Length of one modulation cycle in REAPER beats."
    };
    for (std::size_t i = 0; i < ccSliders.size(); ++i)
    {
        ccLabels[i].setText(modulationNames[i], juce::dontSendNotification);
        ccSliders[i].setTitle(modulationNames[i]);
        configureSlider(ccSliders[i]);
        ccSliders[i].setTooltip(modulationTips[i]);
        addAndMakeVisible(ccLabels[i]);
        addAndMakeVisible(ccSliders[i]);
    }
    presetAttachment = std::make_unique<ComboAttachment>(state, "preset", preset);
    rootAttachment = std::make_unique<ComboAttachment>(state, rootOverrideId, rootPicker);
    scaleAttachment = std::make_unique<ComboAttachment>(state, scaleOverrideId, scalePicker);
    generateAttachment = std::make_unique<ButtonAttachment>(state, "generateNotes", generate);
    ccAttachment = std::make_unique<ButtonAttachment>(state, "sendTestCc", cc);
    seedAttachment = std::make_unique<SliderAttachment>(state, "genesisSeed", seed);
    captureAttachment = std::make_unique<ComboAttachment>(state, "captureLength", captureWindow);
    motionAttachment = std::make_unique<ButtonAttachment>(state, "reducedMotion", reducedMotion);
    journeyAttachment = std::make_unique<ButtonAttachment>(state, "journeyEnabled", journey);
    journeyMinutesAttachment = std::make_unique<SliderAttachment>(state, "journeyMinutes", journeyMinutes);
    preset.setTooltip("Choose the harmonic palette and seeded performance.");
    rootPicker.setTooltip("Choose a tonal root or follow the factory preset. A custom root carries across presets.");
    scalePicker.setTooltip("Choose a scale or follow the factory preset. A custom scale carries across presets.");
    generate.setTooltip("Enable MIDI note generation while the host is playing.");
    captureWindow.setTooltip("Choose how much recent playback to include in the MIDI export.");
    captureButton.setTooltip("Export what Atomsphere has played, even when REAPER was not recording.");
    genesisButton.setTooltip("Create seeded variations within the selected preset. Locked Orbitals and routing are preserved.");
    seed.setTooltip("Repeat the same seed to recreate its Genesis choices. The seed also shapes Journey playback.");
    rollSeed.setTooltip("Choose a new seed for the next Genesis or for Journey playback.");
    reducedMotion.setTooltip("Refresh the MIDI timeline in one-second steps.");
    saveUniverse.setTooltip("Save this configuration as a named file for reuse in other projects.");
    openUniverse.setTooltip("Apply a configuration previously saved by Atomsphere.");
    details.setTooltip("Show the selected Orbital's routing, variation, and modulation settings.");
    journey.setTooltip("Shape a finite piece from project time zero. The Genesis seed controls which optional notes play.");
    journeyMinutes.setTooltip("Length from project time zero. Locked Orbitals bypass the Journey shape and release at its end.");
    enabled.setTooltip("Turn the selected Orbital's note output on or off.");
    solo.setTooltip("Play only the enabled Orbitals that have Solo on.");
    locked.setTooltip("Protect this Orbital's variation, density and velocity from Genesis.");
    type.setTooltip("Choose the musical role this Orbital generates.");
    channel.setTooltip("Set the MIDI channel to match the source channel on its REAPER send.");
    variation.setTooltip("Choose a numbered variation of this part.");
    drumGroove.setTooltip("Choose a drum pattern. Regenerate advances to the next groove.");
    regenerate.setTooltip("Advance to the next variation for the selected Orbital.");
    ccEnabled.setTooltip("Send a beat-synchronised MIDI CC cycle from this Orbital.");
    ccShape.setTooltip("Choose the waveform that moves the CC value between Low and High.");
    cc.setTooltip("Send diagnostic CC1 values with note attacks to test your MIDI routing.");
    helpButton.setTooltip("Open the Atomsphere quick guide.");

    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        slots[i].setTooltip("Click to select. Double-click to open this Orbital's settings.");
        slots[i].onClick = [this, i] { if (i != currentSlot) bindSlot(i); };
        slots[i].onDoubleClick = [this, i]
        {
            if (i != currentSlot)
                bindSlot(i);
            showDetails(true);
        };
        addAndMakeVisible(slots[i]);
    }
    drumGroove.onChange = [this]
    {
        if (drumGroove.getSelectedId() > 0 && parameterValue(state, currentSlot, Setting::locked) == 0)
            setDrumGroove(currentSlot, drumGroove.getSelectedId() - 1);
    };
    rhythmPreset.onClick = [this] { selectRhythmPreset(); };
    drumKit.onClick = [this] { editDrumKit(); };
    drumTemplateButton.onClick = [this] { showDrumTemplateMenu(); };
    regenerate.onClick = [this]
    {
        if (parameterValue(state, currentSlot, Setting::locked) != 0)
            return;
        const int current = parameterValue(state, currentSlot, Setting::variation);
        if (parameterValue(state, currentSlot, Setting::type) == static_cast<int>(Layer::drums))
        {
            const auto groove = drumGrooveFor(parameterValue(state, currentSlot, Setting::drumGroove), current,
                                             parameterValue(state, currentSlot, Setting::drumRhythm));
            const int next = (static_cast<int>(groove) + 1) % drumGrooveCount;
            setDrumGroove(currentSlot, next);
            refreshVariationControls();
        }
        else
            setParameter(state, parameterId(currentSlot, Setting::variation), (current + 1) % orbitalVariations);
    };
    genesisButton.onClick = [this] { genesis(); };
    rollSeed.onClick = [this] { setParameter(state, "genesisSeed", juce::Random::getSystemRandom().nextInt(1'000'000)); };
    captureButton.onClick = [this] { saveCapture(); };
    saveUniverse.onClick = [this] { universeFile(true); };
    openUniverse.onClick = [this] { universeFile(false); };
    details.onClick = [this] { showDetails(details.getToggleState()); };
    helpButton.onClick = [this] { showHelp(); };

    setResizable(true, true);
    setResizeLimits(940, 650, 1500, 1050);
    setSize(1100, 790);
    showDetails(false);
    bindSlot(0);
    startTimerHz(30);
}

OrbitalEditor::~OrbitalEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void OrbitalEditor::showDetails(bool visible)
{
    details.setToggleState(visible, juce::dontSendNotification);
    for (std::size_t i = 0; i < macroSliders.size(); ++i)
    {
        macroLabels[i].setVisible(!visible);
        macroSliders[i].setVisible(!visible);
    }
    for (juce::Component* component : std::array<juce::Component*, 9> {
            &typeLabel, &channelLabel, &variationLabel, &type, &channel, &regenerate, &ccEnabled, &cc, &ccShape })
        component->setVisible(visible);
    rhythmPreset.setVisible(visible);
    for (std::size_t i = 0; i < settingSliders.size(); ++i)
    {
        settingLabels[i].setVisible(visible);
        settingSliders[i].setVisible(visible);
    }
    for (std::size_t i = 0; i < ccSliders.size(); ++i)
    {
        ccLabels[i].setVisible(visible);
        ccSliders[i].setVisible(visible);
    }
    refreshVariationControls();
    resized();
}

void OrbitalEditor::refreshVariationControls()
{
    const auto generator = static_cast<Layer>(parameterValue(state, currentSlot, Setting::type));
    const bool isDrums = generator == Layer::drums;
    const bool isBass = generator == Layer::bass;
    const bool editable = !locked.getToggleState();
    const auto imported = isDrums ? drumTemplates.snapshot()[currentSlot] : nullptr;
    regenerate.setEnabled(editable && !imported);
    variation.setEnabled(editable);
    drumGroove.setEnabled(editable);
    variation.setVisible(details.getToggleState() && !isDrums);
    drumGroove.setVisible(details.getToggleState() && isDrums && !imported);
    drumKit.setVisible(details.getToggleState() && isDrums);
    drumTemplateButton.setVisible(details.getToggleState() && isDrums);
    drumTemplateButton.setEnabled(editable);
    templateName.setVisible(details.getToggleState() && imported != nullptr);
    if (imported)
    {
        templateName.setText(imported->name, juce::dontSendNotification);
        templateName.setTooltip(imported->name);
    }
    settingSliders[1].setEnabled(!isDrums);
    variationLabel.setText(imported ? "Template" : isDrums ? "Groove" : isBass ? "Style" : "Variation", juce::dontSendNotification);
    if (showingBassStyles != isBass)
    {
        showingBassStyles = isBass;
        variation.clear(juce::dontSendNotification);
        for (int index = 0; index < orbitalVariations; ++index)
            variation.addItem(isBass ? juce::String(bassStyleNames[index]) : juce::String(index + 1), index + 1);
        variation.setSelectedId(parameterValue(state, currentSlot, Setting::variation) + 1, juce::dontSendNotification);
    }
    if (isDrums)
    {
        const auto groove = drumGrooveFor(parameterValue(state, currentSlot, Setting::drumGroove),
                                         parameterValue(state, currentSlot, Setting::variation),
                                         parameterValue(state, currentSlot, Setting::drumRhythm));
        if (drumGroove.getSelectedId() != static_cast<int>(groove) + 1)
        {
            drumGroove.setSelectedId(static_cast<int>(groove) + 1, juce::dontSendNotification);
        }
    }
}

void OrbitalEditor::setDrumGroove(std::size_t slot, int groove)
{
    if (drumTemplates.snapshot()[slot])
    {
        drumTemplates.set(slot, nullptr);
        getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    }
    if (groove < legacyDrumGrooveCount)
    {
        setParameter(state, parameterId(slot, Setting::drumGroove), groove + 1);
        setParameter(state, parameterId(slot, Setting::drumRhythm), 0);
    }
    else
        setParameter(state, parameterId(slot, Setting::drumRhythm), groove - legacyDrumGrooveCount + 1);
}

void OrbitalEditor::showDrumTemplateMenu()
{
    const auto slot = currentSlot;
    if (!drumTemplates.snapshot()[slot])
    {
        importDrumTemplate(slot);
        return;
    }
    juce::PopupMenu menu;
    menu.addItem(1, "Import another MIDI loop…");
    menu.addItem(2, "Use factory groove");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(drumTemplateButton),
        [editor = juce::Component::SafePointer(this), slot](int choice)
        {
            if (!editor || parameterValue(editor->state, slot, Setting::locked))
                return;
            if (choice == 1)
                editor->importDrumTemplate(slot);
            if (choice == 2)
            {
                editor->drumTemplates.set(slot, nullptr);
                editor->getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
                editor->refreshVariationControls();
            }
        });
}

void OrbitalEditor::importDrumTemplate(std::size_t slot)
{
    if (chooser)
        return;
    chooser = std::make_unique<juce::FileChooser>("Import a MIDI drum loop",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.mid;*.midi");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [editor = juce::Component::SafePointer(this), slot](const juce::FileChooser& dialog)
        {
            if (!editor)
                return;
            const auto file = dialog.getResult();
            editor->chooser.reset();
            if (file == juce::File{} || parameterValue(editor->state, slot, Setting::locked)
                || parameterValue(editor->state, slot, Setting::type) != static_cast<int>(Layer::drums))
                return;
            try
            {
                juce::FileInputStream stream(file);
                if (!stream.openedOk())
                    throw std::invalid_argument("Could not open the MIDI file.");
                juce::MemoryBlock midi;
                stream.readIntoMemoryBlock(midi, maximumDrumMidiBytes + 1);
                auto groove = prepareDrumTemplate(file.getFileNameWithoutExtension(), std::move(midi));
                editor->drumTemplates.set(slot, std::move(groove));
                setParameter(editor->state, parameterId(slot, Setting::enabled), 1);
                editor->getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
                editor->refreshVariationControls();
            }
            catch (const std::exception& error)
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                    "Could not import drum loop", juce::String(error.what()));
            }
        });
}

void OrbitalEditor::selectRhythmPreset()
{
    juce::PopupMenu menu;
    for (std::size_t index = 0; index < rhythmPresets.size(); ++index)
        menu.addItem(static_cast<int>(index + 1), displayText(rhythmPresets[index].name));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(rhythmPreset),
        [editor = juce::Component::SafePointer(this)](int choice)
        {
            if (!editor || choice == 0)
                return;
            auto& state = editor->state;
            auto slots = std::array { orbitalSlots, orbitalSlots };
            for (std::size_t index = 0; index < slots.size(); ++index)
            {
                const auto generator = index == 0 ? Layer::bass : Layer::drums;
                const auto type = static_cast<int>(generator);
                for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
                    if (parameterValue(state, slot, Setting::type) == type && parameterValue(state, slot, Setting::enabled))
                    {
                        slots[index] = slot;
                        break;
                    }
                const auto preferred = static_cast<std::size_t>(generator);
                if (slots[index] == orbitalSlots && !parameterValue(state, preferred, Setting::enabled)
                    && (index == 0 || preferred != slots[0]))
                    slots[index] = preferred;
                if (slots[index] == orbitalSlots || parameterValue(state, slots[index], Setting::locked))
                {
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Rhythm preset",
                        "Use an unlocked Bass and Drums Orbital or free up their default slots 7 and 8.");
                    return;
                }
            }
            const auto& rhythm = rhythmPresets[static_cast<std::size_t>(choice - 1)];
            setParameter(state, parameterId(slots[0], Setting::type), static_cast<int>(Layer::bass));
            setParameter(state, parameterId(slots[0], Setting::variation), static_cast<int>(rhythm.bass));
            setParameter(state, parameterId(slots[1], Setting::type), static_cast<int>(Layer::drums));
            editor->setDrumGroove(slots[1], static_cast<int>(rhythm.drums));
            for (const auto slot : slots)
                setParameter(state, parameterId(slot, Setting::enabled), 1);
            if (rhythm.bass == BassStyle::progressive)
                setParameter(state, "journeyEnabled", 1);
            editor->bindSlot(slots[0]);
        });
}

void OrbitalEditor::editDrumKit()
{
    juce::PopupMenu menu;
    for (std::size_t voice = 0; voice < drumVoices.size(); ++voice)
    {
        const int pitch = parameterValue(state, currentSlot, drumMappingSetting(voice));
        menu.addItem(static_cast<int>(voice + 1), juce::String(drumVoices[voice].name)
                     + " / " + (pitch < 0 ? juce::String("Off") : juce::String(pitch)));
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(drumKit),
        [editor = juce::Component::SafePointer(this), slot = currentSlot](int choice)
        {
            if (!editor || choice == 0)
                return;
            const auto voice = static_cast<std::size_t>(choice - 1);
            const auto setting = drumMappingSetting(voice);
            auto* prompt = new juce::AlertWindow(drumVoices[voice].name, "Enter a MIDI note (0–127) or -1 to turn it off.",
                                                 juce::MessageBoxIconType::NoIcon, editor.getComponent());
            prompt->addTextEditor("note", juce::String(parameterValue(editor->state, slot, setting)), "MIDI note");
            prompt->getTextEditor("note")->setInputRestrictions(3, "-0123456789");
            prompt->addButton("Apply", 1, juce::KeyPress(juce::KeyPress::returnKey));
            prompt->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            prompt->enterModalState(true, juce::ModalCallbackFunction::create([editor, prompt, slot, setting](int result)
            {
                if (!editor || result != 1)
                    return;
                const auto value = prompt->getTextEditorContents("note").toStdString();
                int pitch = 0;
                const auto end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, pitch);
                if (parsed.ec == std::errc{} && parsed.ptr == end && pitch >= -1 && pitch <= 127)
                    setParameter(editor->state, parameterId(slot, setting), pitch);
                else
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Kit mapping", "Enter -1 or a MIDI note from 0 to 127.");
            }), true);
        });
}

void OrbitalEditor::bindSlot(std::size_t slot)
{
    typeAttachment.reset();
    channelAttachment.reset();
    variationAttachment.reset();
    enabledAttachment.reset();
    soloAttachment.reset();
    lockAttachment.reset();
    ccEnabledAttachment.reset();
    ccShapeAttachment.reset();
    for (auto& attachment : settingAttachments)
        attachment.reset();
    for (auto& attachment : ccSliderAttachments)
        attachment.reset();

    currentSlot = slot;
    selected.setText("Orbital " + juce::String(static_cast<int>(slot + 1)), juce::dontSendNotification);
    typeAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::type), type);
    channelAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::channel), channel);
    variationAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::variation), variation);
    enabledAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::enabled), enabled);
    soloAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::solo), solo);
    lockAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::locked), locked);
    ccEnabledAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::ccEnabled), ccEnabled);
    ccShapeAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::ccShape), ccShape);
    constexpr std::array controls { Setting::density, Setting::octave, Setting::velocity };
    for (std::size_t i = 0; i < controls.size(); ++i)
        settingAttachments[i] = std::make_unique<SliderAttachment>(state, parameterId(slot, controls[i]), settingSliders[i]);
    constexpr std::array modulation { Setting::ccNumber, Setting::ccMinimum, Setting::ccMaximum, Setting::ccPeriod };
    for (std::size_t i = 0; i < modulation.size(); ++i)
        ccSliderAttachments[i] = std::make_unique<SliderAttachment>(state, parameterId(slot, modulation[i]), ccSliders[i]);
    timerCallback();
}

void OrbitalEditor::genesis()
{
    const auto read = [this](const juce::String& id) { return static_cast<int>(state.getRawParameterValue(id)->load()); };
    GenesisSettings settings;
    settings.preset = read("preset");
    settings.controls = { read("energy"), read("space"), read("evolution") };
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
        settings.slots[slot] = { static_cast<Layer>(parameterValue(state, slot, Setting::type)),
                                 parameterValue(state, slot, Setting::enabled) != 0,
                                 parameterValue(state, slot, Setting::locked) != 0,
                                 parameterValue(state, slot, Setting::variation), parameterValue(state, slot, Setting::density),
                                 parameterValue(state, slot, Setting::velocity) };
    const auto generated = generateUniverse(settings, static_cast<std::uint32_t>(read("genesisSeed")));
    const auto imported = drumTemplates.snapshot();
    setParameter(state, "energy", generated.controls.energy);
    setParameter(state, "space", generated.controls.space);
    setParameter(state, "evolution", generated.controls.evolution);
    for (std::size_t slot = 0; slot < orbitalSlots; ++slot)
    {
        const auto& part = generated.slots[slot];
        if (part.type == Layer::drums)
        {
            if (part.enabled && !part.locked && !imported[slot])
                setDrumGroove(slot, part.variant);
        }
        else
            setParameter(state, parameterId(slot, Setting::variation), part.variant);
        setParameter(state, parameterId(slot, Setting::density), part.density);
        setParameter(state, parameterId(slot, Setting::velocity), part.velocity);
    }
}

void OrbitalEditor::showHelp()
{
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::NoIcon, "Atomsphere quick guide",
        "PLAY\nChoose a preset, leave Generate on and press Play. Use Tonal Centre / Scale to choose your own key.\n\n"
        "SHAPE THE PERFORMANCE\nEnergy adds notes. Space leaves gaps. Evolution varies Motif and Particles pitches. "
        "Drag a dial, click its value to type, or double-click the ring to reset.\n\n"
        "ORBITALS\nDouble-click a card to edit it. On REAPER sends, map the Orbital's MIDI channel to channel 1 of its instrument. "
        "CC modulation defaults to the mod wheel (CC1). Choose a waveform and cycle length in beats.\n\n"
        "JOURNEY MODE\nEnable Journey mode, set the duration and play from the start of the project. "
        "The arrangement builds and thins out. Unlocked notes release gradually before the end while REAPER keeps playing.\n\n"
        "GENESIS AND CAPTURE\nGenesis varies your current preset. Save MIDI capture exports playback. Save Universe stores your setup.",
        "Close", this);
}

void OrbitalEditor::saveCapture()
{
    if (chooser)
        return;
    try
    {
        const auto snapshot = recorder.snapshot();
        const auto choice = std::clamp(captureWindow.getSelectedItemIndex(), 0, static_cast<int>(captureMinutes.size() - 1));
        auto bytes = encodeCapturedMidi(snapshot, captureMinutes[choice]);
        chooser = std::make_unique<juce::FileChooser>(
            "Save retrospective MIDI capture",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Atomsphere Capture.mid"), "*.mid");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::warnAboutOverwriting,
            [editor = juce::Component::SafePointer<OrbitalEditor>(this), bytes = std::move(bytes),
             truncated = snapshot.truncated](const juce::FileChooser& dialog)
            {
                if (editor == nullptr)
                    return;
                const auto result = dialog.getResult();
                if (result != juce::File{})
                {
                    const auto midi = result.hasFileExtension("mid;midi") ? result : result.withFileExtension("mid");
                    const bool saved = midi.replaceWithData(bytes.data(), bytes.size());
                    editor->captureStatus.setText(saved ? (truncated ? "Saved available capture history." : "Saved " + midi.getFileName())
                                                       : "Could not save the MIDI file.", juce::dontSendNotification);
                }
                editor->chooser.reset();
            });
    }
    catch (const std::exception& error)
    {
        captureStatus.setText(juce::String(error.what()), juce::dontSendNotification);
    }
}

void OrbitalEditor::universeFile(bool save)
{
    if (chooser)
        return;
    const auto home = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser>(save ? "Save Atomsphere Universe" : "Open Atomsphere Universe",
        save ? home.getChildFile("Atomsphere Universe.atomsphere") : home, "*.atomsphere");
    const auto mode = save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                           : juce::FileBrowserComponent::openMode;
    chooser->launchAsync(mode | juce::FileBrowserComponent::canSelectFiles,
        [editor = juce::Component::SafePointer<OrbitalEditor>(this), save](const juce::FileChooser& dialog)
        {
            if (editor == nullptr)
                return;
            const auto file = dialog.getResult();
            if (file != juce::File{})
            {
                bool ok;
                if (save)
                    ok = file.replaceWithText(encodeUniverse(editor->state, editor->drumTemplates));
                else
                    ok = file.getSize() > 0 && file.getSize() < maximumUniverseBytes
                        && decodeUniverse(editor->state, editor->drumTemplates, file.loadFileAsString());
                if (ok && !save)
                    editor->getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
                editor->captureStatus.setText(ok ? (save ? "Saved " : "Opened ") + file.getFileName()
                                                   : (save ? "Could not save the Universe." : "Invalid or unreadable Universe file."),
                                              juce::dontSendNotification);
            }
            editor->chooser.reset();
        });
}

void OrbitalEditor::timerCallback()
{
    const unsigned playing = activity.load(std::memory_order_relaxed);
    std::array<PerformanceView::Orbital, orbitalSlots> orbitals;
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        const auto generator = static_cast<std::size_t>(parameterValue(state, i, Setting::type));
        const int output = parameterValue(state, i, Setting::channel);
        const bool on = parameterValue(state, i, Setting::enabled) != 0;
        const bool active = (playing & (1u << i)) != 0;
        orbitals[i] = { displayText(layerRoutes[generator].name), on ? theme::generatorColour(generator) : theme::disabled };
        slots[i].update(i, orbitals[i].name, generator, output, orbitals[i].colour, on, active,
                        parameterValue(state, i, Setting::solo) != 0, parameterValue(state, i, Setting::locked) != 0);
        slots[i].setToggleState(i == currentSlot, juce::dontSendNotification);
    }
    refreshVariationControls();
    journeyMinutes.setEnabled(journey.getToggleState());

    const auto presets = ensemblePresets();
    const auto presetIndex = std::clamp(static_cast<int>(state.getRawParameterValue("preset")->load()),
                                        0, static_cast<int>(presets.size()) - 1);
    const auto& tonalCentre = presets[static_cast<std::size_t>(presetIndex)].harmony;
    const auto rootText = juce::String(rootNames[tonalCentre.root]) + " (preset)";
    const auto scaleText = displayText(tonalCentre.scale.name).replaceCharacter('-', ' ') + " (preset)";
    for (const auto& [picker, text] : { std::pair { &rootPicker, rootText }, std::pair { &scalePicker, scaleText } })
    {
        if (picker->getItemText(0) == text)
            continue;
        const bool followsPreset = picker->getSelectedId() == 1;
        picker->changeItemText(1, text);
        if (followsPreset)
            picker->setSelectedId(1, juce::dontSendNotification);
    }

    const auto* chord = performance.chord.load(std::memory_order_relaxed);
    const auto tempo = performance.tempoTenths.load(std::memory_order_relaxed);
    const auto harmony = chord != nullptr ? displayText(chordName(*chord)) : juce::String{};
    const auto harmonyState = performance.harmonyState.load(std::memory_order_relaxed);
    const auto status = harmonyState == PerformanceStatus::HarmonyState::preparing ? "Preparing"
                      : harmonyState == PerformanceStatus::HarmonyState::unavailable ? "Unavailable" : "Ready";
    harmonyValue.setText(harmony.isNotEmpty() ? harmony : juce::String(status), juce::dontSendNotification);
    const bool live = chord != nullptr && tempo > 0;
    tempoValue.setText(live ? juce::String(tempo / 10.0, tempo % 10 == 0 ? 0 : 1) + " BPM"
                           : juce::String("Stopped"), juce::dontSendNotification);
    const auto phase = performance.phase.load(std::memory_order_relaxed);
    constexpr std::array phases { "Opening", "Emergence", "Expansion", "Resolution", "Dissolution" };
    juce::String journeyText;
    if (phase >= 0 && static_cast<std::size_t>(phase) < phases.size())
    {
        const int percent = performance.journeyPercent.load(std::memory_order_relaxed);
        journeyText = percent == 100 ? juce::String("Journey complete")
            : juce::String(phases[static_cast<std::size_t>(phase)]) + " " + juce::String(percent) + "%";
    }
    journeyStatus.setText(journeyText, juce::dontSendNotification);

    if (performanceView.isShowing())
    {
        try
        {
            performanceView.update(harmony, playing, orbitals, currentSlot, recorder.recentActivity(),
                                   live, reducedMotion.getToggleState());
        }
        catch (const std::runtime_error&)
        {
            // A concurrent capture publish can race this read. The next refresh catches up.
        }
    }
}

void OrbitalEditor::paint(juce::Graphics& graphics)
{
    graphics.fillAll(theme::background);
    graphics.setColour(theme::panel);
    for (const auto bounds : { contextPanel, controlsPanel, footerPanel })
        graphics.fillRoundedRectangle(bounds.toFloat(), 9.0f);

    const auto logo = title.getBounds().toFloat().getCentre().withX(static_cast<float>(title.getX() - 24));
    graphics.setColour(theme::accent);
    for (const float angle : { 0.65f, -0.65f })
    {
        juce::Path orbit;
        orbit.addEllipse(logo.x - 19.0f, logo.y - 8.5f, 38.0f, 17.0f);
        orbit.applyTransform(juce::AffineTransform::rotation(angle, logo.x, logo.y));
        graphics.strokePath(orbit, juce::PathStrokeType(1.0f));
    }
    graphics.fillEllipse(logo.x - 3.5f, logo.y - 3.5f, 7.0f, 7.0f);
}

void OrbitalEditor::resized()
{
    constexpr int gap = 12;
    auto area = getLocalBounds().reduced(16, 12);
    auto header = area.removeFromTop(48);
    generate.setBounds(header.removeFromRight(148).reduced(0, 4));
    header.removeFromRight(8);
    saveUniverse.setBounds(header.removeFromRight(114).reduced(0, 4));
    header.removeFromRight(8);
    openUniverse.setBounds(header.removeFromRight(114).reduced(0, 4));
    header.removeFromRight(8);
    preset.setBounds(header.removeFromRight(std::clamp(getWidth() / 5, 175, 250)).reduced(0, 4));
    title.setBounds(header.withTrimmedLeft(42));
    area.removeFromTop(gap);

    contextPanel = area.removeFromTop(56);
    auto context = contextPanel.reduced(12, 5);
    genesisButton.setBounds(context.removeFromRight(130).reduced(0, 5));
    context.removeFromRight(10);
    rollSeed.setBounds(context.removeFromRight(82).reduced(0, 8));
    auto seedCell = context.removeFromRight(116);
    seedLabel.setBounds(seedCell.removeFromTop(18));
    seed.setBounds(seedCell.reduced(3, 1).removeFromLeft(92));
    auto tonalCell = context.removeFromLeft(std::clamp(context.getWidth() * 3 / 5, 250, 355)).withTrimmedRight(12);
    tonalLabel.setBounds(tonalCell.removeFromTop(18));
    rootPicker.setBounds(tonalCell.removeFromLeft(87).reduced(2, 1));
    scalePicker.setBounds(tonalCell.reduced(2, 1));
    const std::array contextLabels { &harmonyLabel, &tempoLabel };
    const std::array contextValues { &harmonyValue, &tempoValue };
    for (std::size_t i = 0; i < contextLabels.size(); ++i)
    {
        auto cell = context.removeFromLeft(context.getWidth() / static_cast<int>(contextLabels.size() - i));
        contextLabels[i]->setBounds(cell.removeFromTop(18));
        contextValues[i]->setBounds(cell);
    }
    area.removeFromTop(gap);

    controlsPanel = area.removeFromTop(148);
    layoutControls(controlsPanel.reduced(14, 9));
    area.removeFromTop(8);

    footerPanel = area.removeFromBottom(58);
    area.removeFromBottom(gap);
    auto footer = footerPanel.reduced(10, 4);
    auto footerActions = footer.removeFromTop(31);
    captureWindow.setBounds(footerActions.removeFromLeft(139).reduced(2));
    captureButton.setBounds(footerActions.removeFromLeft(148).reduced(2));
    helpButton.setBounds(footerActions.removeFromLeft(62).reduced(2));
    reducedMotion.setBounds(footerActions.removeFromRight(133));
    journeyMinutes.setBounds(footerActions.removeFromRight(88).reduced(2));
    journey.setBounds(footerActions.removeFromRight(119));
    journeyStatus.setBounds(footer.removeFromRight(327).reduced(3, 0));
    captureStatus.setBounds(footer);

    auto toolbar = area.removeFromTop(30);
    const int listWidth = std::clamp(getWidth() / 4, 217, 294);
    orbitalsLabel.setBounds(toolbar.removeFromLeft(listWidth + gap));
    selected.setBounds(toolbar.removeFromLeft(86));
    enabled.setBounds(toolbar.removeFromLeft(89));
    solo.setBounds(toolbar.removeFromLeft(62));
    locked.setBounds(toolbar.removeFromLeft(132));
    details.setBounds(toolbar.removeFromRight(137));
    area.removeFromTop(4);
    auto overview = area.removeFromLeft(listWidth);
    area.removeFromLeft(gap);
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        auto row = overview.removeFromTop(overview.getHeight() / static_cast<int>(slots.size() - i));
        slots[i].setBounds(row.withTrimmedBottom(i + 1 == slots.size() ? 0 : 4));
    }
    performanceView.setBounds(area);
    repaint();
}

void OrbitalEditor::layoutControls(juce::Rectangle<int> area)
{
    if (!details.getToggleState())
    {
        for (std::size_t i = 0; i < macroSliders.size(); ++i)
        {
            auto cell = area.removeFromLeft(area.getWidth() / static_cast<int>(macroSliders.size() - i));
            macroLabels[i].setBounds(cell.removeFromBottom(24));
            macroSliders[i].setBounds(cell);
        }
        return;
    }

    // The selected Orbital editor uses the controls panel, leaving the performance display visible.
    const int width = (area.getWidth() - 28) / 3;
    auto routing = area.removeFromLeft(width);
    area.removeFromLeft(14);
    auto voicing = area.removeFromLeft(width);
    area.removeFromLeft(14);
    auto modulation = area;
    constexpr int rowHeight = 26;
    for (const auto& [label, box] : { std::pair { &typeLabel, &type }, std::pair { &channelLabel, &channel },
                                      std::pair { &variationLabel, &variation } })
    {
        auto row = routing.removeFromTop(rowHeight);
        label->setBounds(row.removeFromLeft(90));
        box->setBounds(row.reduced(2));
    }
    drumGroove.setBounds(variation.getBounds());
    templateName.setBounds(variation.getBounds());
    auto rhythmRow = routing.removeFromTop(rowHeight);
    regenerate.setBounds(rhythmRow.removeFromLeft(rhythmRow.getWidth() / 2).reduced(2));
    rhythmPreset.setBounds(rhythmRow.reduced(2));
    for (std::size_t i = 0; i < settingSliders.size(); ++i)
    {
        auto row = voicing.removeFromTop(rowHeight);
        settingLabels[i].setBounds(row.removeFromLeft(86));
        settingSliders[i].setBounds(row);
    }
    auto outputRow = voicing.removeFromTop(rowHeight);
    cc.setBounds(outputRow.removeFromLeft(outputRow.getWidth() / 2));
    drumKit.setBounds(outputRow.reduced(2));
    drumTemplateButton.setBounds(voicing.removeFromTop(rowHeight).reduced(2));
    auto modulationHeader = modulation.removeFromTop(rowHeight);
    ccEnabled.setBounds(modulationHeader.removeFromLeft(125));
    ccShape.setBounds(modulationHeader.reduced(2, 1));
    for (std::size_t i = 0; i < ccSliders.size(); ++i)
    {
        auto row = modulation.removeFromTop(rowHeight);
        ccLabels[i].setBounds(row.removeFromLeft(95));
        ccSliders[i].setBounds(row);
    }
}
}
