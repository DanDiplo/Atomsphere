#pragma once

#include "plugin/ConductorState.h"

namespace atomsphere::plugin
{
class MappingForm;

class ConductorPanel final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    ConductorPanel(juce::AudioProcessorValueTreeState&, ConductorState&);
    ~ConductorPanel() override;
    void resized() override;
    void learn(ControlTarget);
    juce::String assignments(ControlTarget) const;

private:
    friend class MappingForm;
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void timerCallback() override;
    void edit(int row, std::optional<ControlTarget> target, bool learn);
    bool saveMapping(int row, const ControlMapping&);
    void updateProfile(const ConductorProfile&);
    void profileMenu();
    void profileFile(bool save);
    void renameProfile();
    int inputChannel() const;

    juce::AudioProcessorValueTreeState& parameters;
    ConductorState& conductor;
    ConductorProfile profile;
    juce::ToggleButton enabled { "Conductor enabled" };
    juce::ComboBox channel;
    juce::Label profileName, received, scheduled;
    juce::ListBox mappings;
    juce::TextButton add { "Add" }, change { "Edit" }, remove { "Remove" }, learnButton { "MIDI Learn" };
    juce::TextButton profiles { "Profiles" }, cancel { "Cancel queued" };
    juce::AudioProcessorValueTreeState::ButtonAttachment enabledAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> channelAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> form;
    unsigned lastMidiActivity = 0;
    double activityUntil = 0.0;
};
}
