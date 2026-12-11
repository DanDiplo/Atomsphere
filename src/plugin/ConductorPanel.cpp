#include "plugin/ConductorPanel.h"
#include "plugin/AtomsphereLookAndFeel.h"

#include <charconv>
#include <cmath>

namespace atomsphere::plugin
{
namespace
{
const juce::String detailSeparator { u8" \u00b7 " };

juce::String describe(MidiControlType type, int channel, int number)
{
    return (channel == 0 ? juce::String("Project channel") : "Ch " + juce::String(channel)) + juce::String(u8"  \u00b7  ")
        + (type == MidiControlType::note ? "Note " : "CC ") + juce::String(number);
}

std::optional<int> readInteger(const juce::TextEditor& editor)
{
    const auto text = editor.getText().trim().toStdString();
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() ? std::optional(value) : std::nullopt;
}

ControlTarget targetAt(int id)
{
    return { static_cast<Control>((id - 1) / orbitalSlots), static_cast<int>((id - 1) % orbitalSlots) };
}
}

class MappingForm final : public juce::Component, private juce::Timer
{
public:
    MappingForm(ConductorPanel& panel, int row, const ControlMapping& mapping, bool startLearning)
        : owner(&panel), row(row)
    {
        constexpr std::array titles { "Message", "Channel", "Target", "Behaviour", "Execution", "Note or CC", "Minimum",
                                     "Maximum", "Ramp beats", "Return value" };
        for (std::size_t index = 0; index < labels.size(); ++index)
        {
            labels[index].setText(titles[index], juce::dontSendNotification);
            addAndMakeVisible(labels[index]);
        }
        for (auto& field : combos)
            addAndMakeVisible(field);
        for (auto& field : values)
            addAndMakeVisible(field);
        for (auto* check : { &enabled, &invert, &pickup, &smooth })
            addAndMakeVisible(*check);
        for (auto* button : { &save, &cancel, &learn })
            addAndMakeVisible(*button);
        addChildComponent(useChannel);
        addAndMakeVisible(status);

        combos[0].addItem("Note", 1);
        combos[0].addItem("CC", 2);
        combos[1].addItem("Follow project channel", 1);
        for (int channel = 1; channel <= 16; ++channel)
            combos[1].addItem("Channel " + juce::String(channel), channel + 1);
        for (std::size_t kind = 0; kind < controlInfo.size(); ++kind)
            for (int slot = 0; slot < (controlInfo[kind].perSlot ? static_cast<int>(orbitalSlots) : 1); ++slot)
            {
                const ControlTarget target { static_cast<Control>(kind), slot };
                combos[2].addItem(targetName(target), static_cast<int>(target.index()) + 1);
            }
        for (std::size_t index = 0; index < controlBehaviourNames.size(); ++index)
            combos[3].addItem(controlBehaviourNames[index], static_cast<int>(index + 1));
        for (std::size_t index = 0; index < controlTimingNames.size(); ++index)
            combos[4].addItem(controlTimingNames[index], static_cast<int>(index + 1));
        combos[0].setSelectedId(static_cast<int>(mapping.type) + 1);
        combos[1].setSelectedId(mapping.channel + 1);
        combos[2].setSelectedId(static_cast<int>(mapping.target.index()) + 1);
        combos[3].setSelectedId(static_cast<int>(mapping.behaviour) + 1);
        combos[4].setSelectedId(static_cast<int>(mapping.timing) + 1);
        values[0].setText(juce::String(mapping.number));
        values[1].setText(juce::String(mapping.low));
        values[2].setText(juce::String(mapping.high));
        values[3].setText(juce::String(mapping.beats, 2));
        if (mapping.returnValue)
            values[4].setText(juce::String(*mapping.returnValue));
        values[4].setTextToShowWhenEmpty("Hold at target", theme::muted);
        enabled.setToggleState(mapping.enabled, juce::dontSendNotification);
        invert.setToggleState(mapping.invert, juce::dontSendNotification);
        pickup.setToggleState(mapping.pickup, juce::dontSendNotification);
        smooth.setToggleState(mapping.smooth, juce::dontSendNotification);
        combos[1].onChange = [this] { updateLearnStatus(); };
        combos[2].onChange = [this]
        {
            const auto& info = targetAt(combos[2].getSelectedId()).info();
            values[1].setText(juce::String(info.low));
            values[2].setText(juce::String(info.high));
            if (info.command)
                combos[3].setSelectedId(1);
        };
        save.onClick = [this] { apply(); };
        cancel.onClick = [this] { close(); };
        useChannel.onClick = [this]
        {
            if (owner && hasChannelMismatch())
            {
                owner->channel.setSelectedId(combos[1].getSelectedId(), juce::sendNotificationSync);
                updateLearnStatus();
            }
        };
        learn.onClick = [this]
        {
            if (waiting)
            {
                stopLearning();
                status.setText("Learn cancelled", juce::dontSendNotification);
            }
            else
                arm();
        };
        setSize(590, 360);
        if (startLearning)
            arm();
    }

    ~MappingForm() override { stopLearning(); }

    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        auto buttons = area.removeFromBottom(31);
        save.setBounds(buttons.removeFromRight(84));
        buttons.removeFromRight(6);
        cancel.setBounds(buttons.removeFromRight(84));
        learn.setBounds(buttons.removeFromLeft(132));
        buttons.removeFromLeft(6);
        useChannel.setBounds(buttons.removeFromLeft(132));
        status.setBounds(area.removeFromBottom(33));
        auto checks = area.removeFromBottom(30);
        for (auto* check : { &enabled, &invert, &pickup, &smooth })
            check->setBounds(checks.removeFromLeft(132));
        auto left = area.removeFromLeft(area.getWidth() / 2).withTrimmedRight(6);
        for (std::size_t index = 0; index < combos.size(); ++index)
        {
            auto rowBounds = left.removeFromTop(43);
            labels[index].setBounds(rowBounds.removeFromTop(17));
            combos[index].setBounds(rowBounds.withTrimmedBottom(2));
            rowBounds = area.removeFromTop(43);
            labels[index + combos.size()].setBounds(rowBounds.removeFromTop(17));
            values[index].setBounds(rowBounds.withTrimmedBottom(3));
        }
    }

private:
    void arm()
    {
        if (!owner)
            return;
        owner->conductor.learning.store(0, std::memory_order_release);
        learned.reset();
        useChannel.setVisible(false);
        deadline = juce::Time::getMillisecondCounterHiRes() + 10'000;
        status.setText("Move a control or press a key. Learn times out in 10 seconds.", juce::dontSendNotification);
        learn.setButtonText("Cancel learn");
        waiting = true;
        startTimerHz(20);
    }

    void stopLearning()
    {
        stopTimer();
        if (owner && (waiting || learned))
            owner->conductor.learning.store(-1, std::memory_order_release);
        waiting = false;
        learned.reset();
        useChannel.setVisible(false);
        learn.setButtonText("MIDI Learn");
    }

    bool hasChannelMismatch() const
    {
        if (!owner || !learned)
            return false;
        const int inputChannel = owner->inputChannel();
        const int selectedChannel = combos[1].getSelectedId() - 1;
        return inputChannel > 0 && selectedChannel > 0 && inputChannel != selectedChannel;
    }

    void updateLearnStatus()
    {
        if (!learned || !owner)
            return;
        const bool filtered = hasChannelMismatch();
        auto message = "Learned " + describe(learned->type, learned->channel, learned->number);
        if (filtered)
        {
            message += ". Conductor is listening on channel " + juce::String(owner->inputChannel()) + ".";
            useChannel.setButtonText("Use channel " + juce::String(combos[1].getSelectedId() - 1));
        }
        status.setText(message, juce::dontSendNotification);
        useChannel.setVisible(filtered);
    }

    void timerCallback() override
    {
        const int capture = owner ? owner->conductor.learning.load(std::memory_order_acquire) : -1;
        if (capture > 0)
        {
            learned = ConductorState::unpack(capture);
            combos[0].setSelectedId(static_cast<int>(learned->type) + 1, juce::dontSendNotification);
            combos[1].setSelectedId(learned->channel + 1, juce::dontSendNotification);
            values[0].setText(juce::String(learned->number));
            updateLearnStatus();
            waiting = false;
            learn.setButtonText("MIDI Learn");
            stopTimer();
        }
        else if (juce::Time::getMillisecondCounterHiRes() >= deadline)
        {
            stopLearning();
            status.setText("No MIDI received. Check the REAPER track's MIDI input and monitoring.", juce::dontSendNotification);
        }
    }

    void apply()
    {
        const auto number = readInteger(values[0]);
        const auto low = readInteger(values[1]);
        const auto high = readInteger(values[2]);
        const auto text = values[3].getText().trim().toStdString();
        double beats = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), beats);
        const auto returnValue = readInteger(values[4]);
        if (!number || !low || !high || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()
            || (values[4].getText().trim().isNotEmpty() && !returnValue))
        {
            status.setText("Enter valid MIDI numbers, ranges and ramp values.", juce::dontSendNotification);
            return;
        }
        const ControlMapping mapping { static_cast<MidiControlType>(combos[0].getSelectedId() - 1), combos[1].getSelectedId() - 1,
            *number, targetAt(combos[2].getSelectedId()), static_cast<ControlBehaviour>(combos[3].getSelectedId() - 1),
            *low, *high, static_cast<ControlTiming>(combos[4].getSelectedId() - 1), beats, returnValue,
            enabled.getToggleState(), invert.getToggleState(), pickup.getToggleState(), smooth.getToggleState() };
        if (!validControlMapping(mapping))
        {
            status.setText("Check the target range and behaviour. Commands use Trigger.", juce::dontSendNotification);
            return;
        }
        if (hasChannelMismatch())
        {
            updateLearnStatus();
            return;
        }
        if (!owner || !owner->saveMapping(row, mapping))
        {
            status.setText("This input already controls that target on an overlapping channel.", juce::dontSendNotification);
            return;
        }
        close();
    }

    void close()
    {
        stopLearning();
        if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
            window->exitModalState(0);
    }

    juce::Component::SafePointer<ConductorPanel> owner;
    int row;
    std::array<juce::ComboBox, 5> combos;
    std::array<juce::TextEditor, 5> values;
    std::array<juce::Label, 10> labels;
    juce::Label status;
    juce::ToggleButton enabled { "Enabled" }, invert { "Invert" }, pickup { "CC pickup" }, smooth { "Smooth ramp" };
    juce::TextButton save { "Save" }, cancel { "Cancel" }, learn { "MIDI Learn" }, useChannel;
    std::optional<ControlInput> learned;
    double deadline = 0;
    bool waiting = false;
};

ConductorPanel::ConductorPanel(juce::AudioProcessorValueTreeState& state, ConductorState& controls)
    : parameters(state), conductor(controls), profile(conductor.snapshot()), mappings("MIDI mappings", this),
      enabledAttachment(state, conductorEnabledId, enabled)
{
    channel.addItem("Omni", 1);
    for (int number = 1; number <= 16; ++number)
        channel.addItem("Channel " + juce::String(number), number + 1);
    channel.setTitle("Conductor MIDI input channel");
    channelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, conductorChannelId, channel);
    addAndMakeVisible(enabled);
    addAndMakeVisible(channel);
    for (auto* label : { &received, &profileName, &scheduled })
        addAndMakeVisible(*label);
    mappings.setColour(juce::ListBox::backgroundColourId, theme::background);
    mappings.setColour(juce::ListBox::outlineColourId, theme::border);
    mappings.setOutlineThickness(1);
    mappings.setRowHeight(25);
    addAndMakeVisible(mappings);
    for (auto* button : { &add, &change, &remove, &learnButton, &profiles, &cancel })
        addAndMakeVisible(*button);
    add.onClick = [this] { edit(-1, {}, false); };
    change.onClick = [this] { if (const int row = mappings.getSelectedRow(); row >= 0) edit(row, {}, false); };
    learnButton.onClick = [this] { edit(mappings.getSelectedRow(), {}, true); };
    remove.onClick = [this]
    {
        auto updated = conductor.snapshot();
        const int row = mappings.getSelectedRow();
        if (row >= 0 && row < static_cast<int>(updated.size))
        {
            std::move(updated.mappings.begin() + row + 1, updated.mappings.begin() + updated.size, updated.mappings.begin() + row);
            --updated.size;
            updateProfile(updated);
        }
    };
    profiles.onClick = [this] { profileMenu(); };
    cancel.onClick = [this] { conductor.cancel.store(true, std::memory_order_release); };
    startTimerHz(12);
}

ConductorPanel::~ConductorPanel()
{
    conductor.learning.store(-1, std::memory_order_release);
    if (form)
        form->exitModalState(0);
    mappings.setModel(nullptr);
}

void ConductorPanel::resized()
{
    auto area = getLocalBounds().reduced(5);
    auto controls = area.removeFromTop(30);
    enabled.setBounds(controls.removeFromLeft(157));
    channel.setBounds(controls.removeFromLeft(120).reduced(2));
    profileName.setBounds(controls);
    auto status = area.removeFromTop(26);
    received.setBounds(status.removeFromLeft(216));
    scheduled.setBounds(status);
    auto buttons = area.removeFromBottom(31);
    const std::array actions { &add, &change, &remove, &learnButton, &profiles, &cancel };
    for (std::size_t index = 0; index < actions.size(); ++index)
        actions[index]->setBounds(buttons.removeFromLeft(buttons.getWidth() / static_cast<int>(actions.size() - index)).reduced(2));
    mappings.setBounds(area.reduced(1, 3));
}

int ConductorPanel::getNumRows() { return static_cast<int>(profile.size); }

int ConductorPanel::inputChannel() const
{
    return static_cast<int>(parameters.getRawParameterValue(conductorChannelId)->load());
}

void ConductorPanel::paintListBoxItem(int row, juce::Graphics& graphics, int width, int height, bool selected)
{
    if (row < 0 || row >= getNumRows())
        return;
    const auto& mapping = profile.mappings[row];
    if (selected)
        graphics.fillAll(theme::panel.brighter(0.16f));
    const auto earlier = profile.entries().first(static_cast<std::size_t>(row));
    const bool conflict = std::ranges::any_of(earlier, [&](const auto& entry) { return conflictingControls(entry, mapping, inputChannel()); });
    graphics.setColour(conflict ? juce::Colours::orange : mapping.enabled ? theme::text : theme::disabled);
    juce::Rectangle<int> line(6, 0, width - 12, height);
    graphics.drawFittedText(describe(mapping.type, mapping.channel, mapping.number), line.removeFromLeft(width / 3), juce::Justification::centredLeft, 1);
    auto target = targetName(mapping.target);
    if (!mapping.target.info().command && conductor.active.load(std::memory_order_relaxed))
        target += detailSeparator + juce::String(conductor.effective[mapping.target.index()].load(std::memory_order_relaxed));
    graphics.drawFittedText(target, line.removeFromLeft(width / 3), juce::Justification::centredLeft, 1);
    juce::String detail = conflict ? "Conflict" : juce::String(controlBehaviourNames[static_cast<std::size_t>(mapping.behaviour)]);
    if (!conflict && mapping.timing != ControlTiming::immediate)
        detail += detailSeparator + juce::String(controlTimingNames[static_cast<std::size_t>(mapping.timing)]);
    graphics.drawFittedText(detail, line, juce::Justification::centredLeft, 1);
}

void ConductorPanel::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) { edit(row, {}, false); }

void ConductorPanel::timerCallback()
{
    if (!isShowing())
        return;
    const auto latest = conductor.snapshot();
    if (latest.name != profile.name || latest.size != profile.size || !std::ranges::equal(latest.entries(), profile.entries()))
    {
        profile = latest;
        mappings.updateContent();
    }
    profileName.setText(profile.name, juce::dontSendNotification);
    const int midi = conductor.latestMidi.load(std::memory_order_relaxed);
    const auto input = ConductorState::unpack(midi);
    const auto activity = conductor.midiActivity.load(std::memory_order_relaxed);
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (activity != lastMidiActivity)
    {
        lastMidiActivity = activity;
        activityUntil = now + 250;
    }
    received.setColour(juce::Label::textColourId, now < activityUntil ? theme::accent : theme::muted);
    const int selectedChannel = inputChannel();
    juce::String message = "Waiting for MIDI";
    if (midi != 0)
    {
        message = describe(input.type, input.channel, input.number) + detailSeparator
            + (input.release ? juce::String("off") : juce::String(input.value));
        if (selectedChannel != 0 && input.channel != selectedChannel)
            message += " (filtered)";
    }
    received.setText(message, juce::dontSendNotification);
    const int pending = conductor.pending.load(std::memory_order_relaxed);
    const int target = conductor.nextTarget.load(std::memory_order_relaxed);
    const int ramps = conductor.ramps.load(std::memory_order_relaxed);
    const int action = conductor.lastCommand.load(std::memory_order_relaxed);
    juce::String detail;
    if (conductor.overflow.load(std::memory_order_relaxed))
        detail = "MIDI queue full";
    else if (pending > 0 && target >= 0)
        detail = "Queued " + juce::String(pending) + detailSeparator + targetName(targetAt(target + 1));
    else if (ramps > 0)
    {
        if (action >= static_cast<int>(Control::build) && action <= static_cast<int>(Control::dissolve))
            detail = juce::String(controlInfo[static_cast<std::size_t>(action)].name) + detailSeparator;
        detail += juce::String(ramps) + (ramps == 1 ? " active ramp" : " active ramps");
    }
    else if (action >= 0)
        detail = controlInfo[static_cast<std::size_t>(action)].name;
    scheduled.setText(detail, juce::dontSendNotification);
    cancel.setEnabled(pending > 0);
    add.setEnabled(profile.size < maximumControlMappings);
    change.setEnabled(mappings.getSelectedRow() >= 0);
    remove.setEnabled(mappings.getSelectedRow() >= 0);
    mappings.repaint();
}

juce::String ConductorPanel::assignments(ControlTarget target) const
{
    juce::StringArray lines;
    const auto active = conductor.snapshot();
    for (const auto& mapping : active.entries())
        if (mapping.enabled && mapping.target == target)
            lines.add(describe(mapping.type, mapping.channel == 0 ? inputChannel() : mapping.channel, mapping.number));
    return lines.joinIntoString(", ");
}

void ConductorPanel::learn(ControlTarget target) { edit(-1, target, true); }

void ConductorPanel::edit(int row, std::optional<ControlTarget> target, bool shouldLearn)
{
    if (form)
        return;
    profile = conductor.snapshot();
    if (target)
        for (std::size_t index = 0; index < profile.size; ++index)
            if (profile.mappings[index].target == *target)
            {
                row = static_cast<int>(index);
                break;
            }
    ControlMapping mapping;
    if (row >= 0 && row < getNumRows())
        mapping = profile.mappings[row];
    else
    {
        if (profile.size == maximumControlMappings)
            return;
        row = -1;
        mapping.target = target.value_or(ControlTarget{});
        mapping.low = mapping.target.info().low;
        mapping.high = mapping.target.info().high;
        if (mapping.target.info().command || mapping.high == 1)
        {
            mapping.type = MidiControlType::note;
            mapping.number = 60;
            mapping.behaviour = mapping.target.info().command ? ControlBehaviour::trigger : ControlBehaviour::toggle;
        }
    }
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = row >= 0 ? "Edit MIDI mapping" : "Add MIDI mapping";
    options.dialogBackgroundColour = theme::panel;
    options.componentToCentreAround = this;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.content.setOwned(new MappingForm(*this, row, mapping, shouldLearn));
    form = options.launchAsync();
}

bool ConductorPanel::saveMapping(int row, const ControlMapping& mapping)
{
    auto result = conductor.snapshot();
    for (std::size_t index = 0; index < result.size; ++index)
        if (static_cast<int>(index) != row && conflictingControls(result.mappings[index], mapping, inputChannel()))
            return false;
    if (row < 0 && result.size < maximumControlMappings)
        row = static_cast<int>(result.size++);
    if (row < 0 || row >= static_cast<int>(result.size))
        return false;
    result.mappings[row] = mapping;
    updateProfile(result);
    mappings.selectRow(row);
    return true;
}

void ConductorPanel::updateProfile(const ConductorProfile& updated)
{
    profile = updated;
    conductor.replace(updated);
    mappings.updateContent();
    parameters.processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
}

void ConductorPanel::profileMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Factory Keyboard");
    menu.addItem(2, "Factory Pads");
    menu.addItem(3, juce::String(u8"Import profile\u2026"));
    menu.addItem(4, juce::String(u8"Export profile\u2026"));
    menu.addItem(5, juce::String(u8"Rename profile\u2026"));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(profiles),
        [panel = juce::Component::SafePointer(this)](int choice)
        {
            if (!panel) return;
            if (choice == 1 || choice == 2) panel->updateProfile(factoryControls(choice == 2));
            if (choice == 3 || choice == 4) panel->profileFile(choice == 4);
            if (choice == 5) panel->renameProfile();
        });
}

void ConductorPanel::profileFile(bool save)
{
    if (chooser)
        return;
    const auto home = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser>(save ? "Export MIDI mapping profile" : "Import MIDI mapping profile",
        save ? home.getChildFile("Atomsphere Conductor.json") : home, "*.json");
    const auto mode = save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                           : juce::FileBrowserComponent::openMode;
    chooser->launchAsync(mode | juce::FileBrowserComponent::canSelectFiles,
        [panel = juce::Component::SafePointer(this), save](const juce::FileChooser& dialog)
        {
            if (!panel)
                return;
            const auto file = dialog.getResult();
            panel->chooser.reset();
            if (file == juce::File{})
                return;
            if (save && file.withFileExtension("json").replaceWithText(encodeConductorProfile(panel->conductor.snapshot())))
                return;
            if (!save && file.getSize() > 0 && file.getSize() <= 128 * 1024)
                if (const auto decoded = decodeConductorProfile(file.loadFileAsString()))
                {
                    panel->updateProfile(*decoded);
                    return;
                }
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Conductor profile",
                save ? "The profile could not be saved." : "Choose a valid Atomsphere Conductor JSON profile.");
        });
}

void ConductorPanel::renameProfile()
{
    auto* alert = new juce::AlertWindow("Rename MIDI profile", {}, juce::MessageBoxIconType::NoIcon, this);
    alert->addTextEditor("name", conductor.snapshot().name, "Name");
    alert->getTextEditor("name")->setInputRestrictions(72);
    alert->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    alert->enterModalState(true, juce::ModalCallbackFunction::create([panel = juce::Component::SafePointer(this), alert](int result)
    {
        if (!panel || result != 1)
            return;
        auto updated = panel->conductor.snapshot();
        const auto name = alert->getTextEditorContents("name").trim();
        if (name.isNotEmpty())
        {
            updated.name = name;
            panel->updateProfile(updated);
        }
    }), true);
}
}
