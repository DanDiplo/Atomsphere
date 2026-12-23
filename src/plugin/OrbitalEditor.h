#pragma once

#include "plugin/AtomsphereLookAndFeel.h"
#include "plugin/PerformanceView.h"
#include "plugin/ConductorPanel.h"

namespace atomsphere::plugin
{
class TakeRecorder;
class DrumTemplateStore;
class HarmonyMacroAttachment;
class UniverseComparison;

class OrbitalEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    OrbitalEditor(juce::AudioProcessor&, juce::AudioProcessorValueTreeState&, const std::atomic<unsigned>&,
                  const TakeRecorder&, const PerformanceStatus&, DrumTemplateStore&, ConductorState&, UniverseComparison&);
    ~OrbitalEditor() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void bindSlot(std::size_t slot);
    void bindExpression(bool drums);
    void applyExpression(bool useNatural);
    void timerCallback() override;
    void refreshEditor();
    void genesis();
    void saveCapture();
    void showNotice(const juce::String&);
    void refreshCapture();
    void layoutFooter();
    void showHelp();
    void universeFile(bool save);
    void useUniverse(const juce::File&, bool save);
    void showLibrary();
    void selectComparison(bool b);
    void refreshComparison();
    void showDetails(bool visible);
    void setCompact(bool);
    void layoutContext();
    void refreshVariationControls();
    void refreshOutputStatus(bool sharedChannel);
    void layoutControls(juce::Rectangle<int>);
    void layoutOrbitalSettings(juce::Rectangle<int>);
    void selectRhythmPreset();
    void editDrumKit();
    void showDrumTemplateMenu();
    void importDrumTemplate(std::size_t slot);
    void setDrumGroove(std::size_t slot, int groove);
    void setBassStyle(std::size_t slot, int style);

    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    juce::AudioProcessorValueTreeState& state;
    const std::atomic<unsigned>& activity;
    const TakeRecorder& recorder;
    const PerformanceStatus& performance;
    DrumTemplateStore& drumTemplates;
    ConductorState& conductor;
    UniverseComparison& comparison;
    AtomsphereLookAndFeel look;
    PerformanceView performanceView;
    ChordGuide chordGuide;
    CaptureHistory::Reader displayHistory;
    ConductorPanel conductorPanel;
    std::size_t currentSlot = 0;
    bool editingDrums = false;
    bool returnToCompact = false;
    juce::Label title, selected, tonalLabel, cycleLabel, harmonyLabel, harmonyValue,
                tempoLabel, tempoValue, typeLabel, channelLabel, variationLabel, seedLabel, captureStatus, journeyStatus, templateName;
    juce::ComboBox preset, rootPicker, scalePicker, cyclePicker, type, channel, variation, bassStyle, drumGroove, captureWindow, ccShape;
    juce::ComboBox motifStyle, pulseStyle, droneStyle, etherealStyle, motionStyle, motionRate, motionTake;
    juce::ComboBox journeyShape;
    juce::Label shapeLabel;
    juce::Label partHeading, partStatus, outputHeading, outputStatus;
    juce::TextButton compact { "Compact" }, library { "Universes" };
    juce::Component::SafePointer<juce::CallOutBox> browser;
    juce::Label focusStatus;
    double noticeUntil = 0;
    juce::Slider seed, journeyMinutes;
    juce::ToggleButton generate { "Generate notes" }, cc { "Test CC1 across Orbitals" };
    juce::ToggleButton enabled { "Enabled" }, solo { "Solo" }, locked { "Lock variation" };
    juce::TextButton regenerate { "Regenerate" };
    juce::TextButton rhythmPreset { "Rhythm presets" }, drumKit { "Kit mapping" };
    juce::TextButton drumTemplateButton { "MIDI template" };
    juce::TextButton ccPage { "CC settings" }, expressionPage { "Expression" }, natural { "Natural" }, resetFeel { "Reset" };
    juce::TextButton genesisButton { "Genesis" }, rollSeed { "Roll seed" }, captureButton { "Save MIDI capture" };
    juce::TextButton helpButton { "Help" };
    juce::TextButton sideA { "A" }, sideB { "B" }, copySide { "A > B" };
    juce::ToggleButton reducedMotion { "Reduced motion" };
    juce::TextButton details { "Orbital settings" };
    juce::TextButton showLive { "Live" }, showChords { "Chords" }, showConductor { "Conductor" };
    juce::ToggleButton director { "Musical Director" }, journey { "Journey mode" };
    juce::ToggleButton arc { "Harmonic arc" };
    juce::ToggleButton ccEnabled { "CC modulation" };
    juce::ToggleButton steadyGroove { "Steady groove" }, spin { "Spin" }, suspensions { "Suspensions" };
    juce::ToggleButton thematicMotif { "Thematic" };
    juce::ToggleButton particleReplies { "Reply to Motif" };
    std::array<OrbitalRow, orbitalSlots> slots;
    std::array<juce::Label, 5> macroLabels;
    std::array<juce::Slider, 5> macroSliders;
    std::array<juce::Label, 2> harmonyPresetIndicators;
    std::array<juce::Label, 3> settingLabels;
    std::array<juce::Slider, 3> settingSliders;
    std::array<juce::Label, 4> ccLabels;
    std::array<juce::Slider, 4> ccSliders;
    std::array<juce::Label, expressionSettings.size()> expressionLabels;
    std::array<juce::Slider, expressionSettings.size()> expressionSliders;
    std::unique_ptr<ComboAttachment> presetAttachment, typeAttachment, channelAttachment, variationAttachment, captureAttachment;
    std::unique_ptr<ComboAttachment> rootAttachment, scaleAttachment, cycleAttachment, ccShapeAttachment;
    std::unique_ptr<ComboAttachment> motifStyleAttachment, pulseStyleAttachment, droneStyleAttachment, etherealStyleAttachment;
    std::unique_ptr<ComboAttachment> motionStyleAttachment, motionRateAttachment, motionTakeAttachment;
    std::unique_ptr<ComboAttachment> journeyShapeAttachment;
    std::unique_ptr<ButtonAttachment> generateAttachment, ccAttachment, enabledAttachment, soloAttachment, lockAttachment,
                                      ccEnabledAttachment, motionAttachment, directorAttachment, journeyAttachment, arcAttachment;
    std::unique_ptr<ButtonAttachment> steadyGrooveAttachment, spinAttachment, suspensionsAttachment, thematicMotifAttachment, particleRepliesAttachment;
    std::unique_ptr<SliderAttachment> seedAttachment, journeyMinutesAttachment;
    std::array<std::unique_ptr<SliderAttachment>, 3> macroAttachments;
    std::array<std::unique_ptr<HarmonyMacroAttachment>, 2> harmonyMacroAttachments;
    std::array<std::unique_ptr<SliderAttachment>, 3> settingAttachments;
    std::array<std::unique_ptr<SliderAttachment>, 4> ccSliderAttachments;
    std::array<std::unique_ptr<SliderAttachment>, expressionSettings.size()> expressionAttachments;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> contextPanel, controlsPanel, capturePanel, directorPanel, journeyPanel;
    juce::Rectangle<int> partPanel, outputPanel, expressionPanel;
    std::optional<Layer> variationGenerator;
    int displayedMotionStyle = -1;
    juce::TooltipWindow tooltips { this };
};
}
