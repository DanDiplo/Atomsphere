#include "plugin/OrbitalEditor.h"
#include "plugin/TakeRecorder.h"
#include "plugin/UniverseFiles.h"
#include "plugin/UniverseBrowser.h"
#include "core/Genesis.h"
#include "core/Expression.h"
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
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 19);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, theme::background);
    slider.setColour(juce::Slider::textBoxOutlineColourId, theme::border);
    slider.setWantsKeyboardFocus(true);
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

struct MotionTake
{
    const char* name;
    const char* character;
};

// Rows follow the saved MotionStyle order. Columns are the existing Variation values.
using Takes = std::array<MotionTake, orbitalVariations>;
constexpr std::array motionTakes {
    Takes {{ { "Rising", "Climb through the chord, then roll back down." },
             { "Skipping", "Leap over a voice and double back to fill the gap." },
             { "Falling", "Start at the top and tumble down before rising again." } }},
    Takes {{ { "Low Thread", "Hold the bass while the inner voices move above it." },
             { "Late Answer", "Keep the low note and let the upper reply arrive later." },
             { "High Thread", "Hold the top note while the lower voices move beneath it." } }},
    Takes {{ { "Unfolding", "Build the chord from the bottom up and release it in stages." },
             { "Descending", "Open with the highest voice and add lower notes in turn." },
             { "Outer Pair", "Sound the two outer voices first, then fill in the middle." } }},
    Takes {{ { "Low Swing", "Return to a low pedal between changing upper notes." },
             { "Wide Swing", "Alternate a low pedal with a wide leap and a closer reply." },
             { "High Swing", "Repeat the high note while the answers move below it." } }},
    Takes {{ { "Cantabile", "Carry a singing upper line over a sustained low note." },
             { "Intimate", "Shorten the bass and start the melody on an inner voice." },
             { "Hesitation", "Wait longer before rolling in the right hand." } }},
    Takes {{ { "Glimmer", "Start inside the chord and reach up to a high bell." },
             { "Ripple", "Dip to the lowest bell before climbing back up." },
             { "Starlight", "Let the highest bell ring while lower notes enter underneath." } }},
    Takes {{ { "Reflective", "Leave space around a lingering broken chord." },
             { "Flowing", "Roll through the chord with occasional quick runs." },
             { "Exploratory", "Reach up first, then answer lower down with wider leaps." } }},
    Takes {{ { "Remnants", "Scatter pieces of a three-note idea across silent bars." },
             { "Recollection", "Gradually rebuild a phrase from a single note." },
             { "Drifting", "Shift entrances and octaves across longer pauses." } }},
    Takes {{ { "Trace", "Let three notes fade to two, then one." },
             { "Halo", "Roll a small chord and recall it in higher, softer tones." },
             { "Undertow", "Let a fading echo overlap the next figure as Evolution rises." } }},
    Takes {{ { "Pinpoints", "Separate widely spaced notes with silence." },
             { "Binary", "Vary the delay between two recurring voices." },
             { "Nebula", "Overlap long notes to form small, softly rolled chords." } }},
    Takes {{ { "Interlock", "Turn five steps against seven until they meet again." },
             { "Slow Drift", "Let two copies of one figure slip a step apart each time." },
             { "Quick Turn", "Leave space around three steps against five." } }}
};
static_assert(motionTakes.size() == motionStyleNames.size());

constexpr std::array captureMinutes { 5, 10, 30, 60 };
constexpr std::array seededVariations { "Original", "Alternate A", "Alternate B" };
constexpr std::array foundationVariations { "Original", "Looser", "Loosest" };
static_assert(seededVariations.size() == orbitalVariations && foundationVariations.size() == orbitalVariations);
}

class HarmonyMacroAttachment
{
public:
    HarmonyMacroAttachment(juce::Slider& dial, juce::Label& indicator, juce::RangedAudioParameter& parameter,
                           juce::RangedAudioParameter& preset, int HarmonySettings::* presetSetting)
        : slider(dial), presetIndicator(indicator), setting(presetSetting),
          valueAttachment(parameter, [this](float value) {
              overrideValue = static_cast<int>(value);
              updateDial();
          }), presetAttachment(preset, [this](float value) {
              presetIndex = static_cast<int>(value);
              updateDial();
          })
    {
        slider.setRange(0, 100, 1);
        slider.onDragStart = [this] {
            dragging = true;
            valueAttachment.beginGesture();
        };
        slider.onValueChange = [this] {
            if (updating)
                return;
            const auto value = static_cast<float>(slider.getValue());
            if (dragging)
                valueAttachment.setValueAsPartOfGesture(value);
            else
                valueAttachment.setValueAsCompleteGesture(value);
        };
        slider.onDragEnd = [this] {
            dragging = false;
            valueAttachment.endGesture();
        };
        presetAttachment.sendInitialUpdate();
        valueAttachment.sendInitialUpdate();
    }

    ~HarmonyMacroAttachment()
    {
        slider.onDragStart = nullptr;
        slider.onValueChange = nullptr;
        slider.onDragEnd = nullptr;
        if (dragging)
            valueAttachment.endGesture();
    }

    void reset()
    {
        if (dragging)
            valueAttachment.setValueAsPartOfGesture(usePresetHarmony);
        else
            valueAttachment.setValueAsCompleteGesture(usePresetHarmony);
    }

private:
    void updateDial()
    {
        const bool followsPreset = overrideValue == usePresetHarmony;
        const int value = followsPreset ? ensemblePresets()[presetIndex].harmony.*setting : overrideValue;
        const juce::ScopedValueSetter<bool> changingDisplay(updating, true);
        slider.setValue(value, juce::sendNotificationSync);
        presetIndicator.setVisible(followsPreset);
    }

    juce::Slider& slider;
    juce::Label& presetIndicator;
    int HarmonySettings::* setting;
    int presetIndex = 0;
    int overrideValue = usePresetHarmony;
    bool updating = false;
    bool dragging = false;
    juce::ParameterAttachment valueAttachment, presetAttachment;
};

OrbitalEditor::OrbitalEditor(juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& parameters,
                             const std::atomic<unsigned>& playing, const TakeRecorder& takes,
                             const PerformanceStatus& nowPlaying, DrumTemplateStore& templates, ConductorState& controls,
                             UniverseComparison& snapshots)
    : AudioProcessorEditor(processor), state(parameters), activity(playing), recorder(takes), performance(nowPlaying),
      drumTemplates(templates), conductor(controls), comparison(snapshots), conductorPanel(state, conductor)
{
    setLookAndFeel(&look);
    title.setText("ATOMSPHERE", juce::dontSendNotification);
    title.setFont(look.heading(30.0f));
    selected.setFont(look.heading(16.0f));
    tonalLabel.setText("TONAL CENTRE / SCALE", juce::dontSendNotification);
    cycleLabel.setText("CYCLE", juce::dontSendNotification);
    harmonyLabel.setText("HARMONY", juce::dontSendNotification);
    tempoLabel.setText("HOST TEMPO", juce::dontSendNotification);
    typeLabel.setText("Generator", juce::dontSendNotification);
    channelLabel.setText("MIDI channel", juce::dontSendNotification);
    variationLabel.setText("Variation", juce::dontSendNotification);
    outputHeading.setText("OUTPUT", juce::dontSendNotification);
    for (auto* label : { &partHeading, &partStatus, &outputHeading, &outputStatus })
    {
        label->setFont(look.controls(13.0f));
        label->setColour(juce::Label::textColourId, theme::muted);
        addChildComponent(*label);
    }
    partStatus.setJustificationType(juce::Justification::centredRight);
    outputStatus.setJustificationType(juce::Justification::centredRight);
    outputStatus.setTitle("MIDI output status");
    seedLabel.setText("GENESIS SEED", juce::dontSendNotification);
    preset.setTitle("Preset");
    rootPicker.setTitle("Tonal root");
    scalePicker.setTitle("Scale");
    cyclePicker.setTitle("Harmonic cycle");
    for (const auto* name : cycleNames)
        cyclePicker.addItem(name, cyclePicker.getNumItems() + 1);
    type.setTitle("Generator");
    channel.setTitle("MIDI channel");
    variation.setTitle("Variation");
    motifStyle.setTitle("Motif style");
    motionRate.setTitle("Motion rate");
    motionRate.setTooltip("Rate of the Motion figure. Half uses quarters, Normal eighths, Double sixteenths, Triplet three steps per beat and Dotted dotted eighths.");
    motionStyle.setTitle("Motion style");
    motionTake.setTitle("Motion take");
    for (int i = 1; i <= orbitalVariations; ++i)
        motionTake.addItem(juce::String(i), i);
    pulseStyle.setTitle("Pulse style");
    droneStyle.setTitle("Drone style");
    etherealStyle.setTitle("Ethereal style");
    drumGroove.setTitle("Drum groove");
    bassStyle.setTitle("Bass style");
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
    for (const auto* name : bassStyleNames)
        bassStyle.addItem(name, bassStyle.getNumItems() + 1);
    for (const auto* groove : drumGrooveNames)
        drumGroove.addItem(groove, drumGroove.getNumItems() + 1);
    for (const auto* name : motifStyleNames)
        motifStyle.addItem(name, motifStyle.getNumItems() + 1);
    for (const auto* name : motionRateNames)
        motionRate.addItem("Rate  " + juce::String(name), motionRate.getNumItems() + 1);
    for (const auto* name : motionStyleNames)
        motionStyle.addItem(name, motionStyle.getNumItems() + 1);
    for (const auto* name : pulseStyleNames)
        pulseStyle.addItem(name, pulseStyle.getNumItems() + 1);
    for (const auto* name : droneStyleNames)
        droneStyle.addItem(name, droneStyle.getNumItems() + 1);
    for (const auto* name : etherealStyleNames)
        etherealStyle.addItem(name, etherealStyle.getNumItems() + 1);

    for (auto* label : { &tonalLabel, &cycleLabel, &harmonyLabel, &tempoLabel, &seedLabel })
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
    addAndMakeVisible(focusStatus);
    for (auto* label : { &focusStatus, &journeyStatus, &captureStatus })
    {
        label->setFont(look.controls(13));
        label->setColour(juce::Label::textColourId, theme::muted);
    }
    for (auto* label : { &title, &selected, &typeLabel, &channelLabel, &variationLabel, &captureStatus, &journeyStatus, &templateName })
        addAndMakeVisible(*label);
    captureWindow.setTitle("Capture window");
    ccShape.setTitle("CC waveform");
    for (const auto* shape : modulationShapeNames)
        ccShape.addItem(shape, ccShape.getNumItems() + 1);
    for (const int minutes : captureMinutes)
        captureWindow.addItem("Last " + juce::String(minutes) + " min", captureWindow.getNumItems() + 1);
    for (auto* box : { &preset, &rootPicker, &scalePicker, &cyclePicker, &type, &channel, &variation, &bassStyle, &drumGroove, &captureWindow, &ccShape })
        addAndMakeVisible(*box);
    addChildComponent(motifStyle);
    addChildComponent(pulseStyle);
    addChildComponent(droneStyle);
    addChildComponent(etherealStyle);
    addChildComponent(motionStyle);
    addChildComponent(motionTake);
    addChildComponent(motionRate);
    addChildComponent(steadyGroove);
    steadyGroove.setTooltip("Keep Bass and factory Drums together as Density falls. New figures enter softly. Imported drums keep their own rhythm.");
    steadyGrooveAttachment = std::make_unique<ButtonAttachment>(state, steadyGrooveId, steadyGroove);
    addChildComponent(spin);
    spin.setTooltip("Repeat a fixed figure over changing chords. Regenerate cycles through five, three and seven notes. Classic uses eighth notes.");
    addChildComponent(suspensions);
    suspensions.setTooltip("Now and then, hold one voice over a chord change and let it fall a step into the new chord.");
    addChildComponent(thematicMotif);
    thematicMotif.setTooltip("Develop this take with occasional fragments, alternate endings and held tones across chord changes.");
    addChildComponent(particleReplies);
    particleReplies.setTooltip("Occasionally use an existing Particle note to answer a Motif phrase.");
    for (auto* button : { &generate, &cc, &enabled, &solo, &locked, &ccEnabled, &reducedMotion, &director, &journey })
        addAndMakeVisible(*button);
    details.setClickingTogglesState(true);
    addAndMakeVisible(details);
    for (auto* button : { &regenerate, &rhythmPreset, &drumKit, &drumTemplateButton, &genesisButton, &rollSeed, &captureButton, &helpButton })
        addAndMakeVisible(*button);
    genesisButton.setColour(juce::TextButton::buttonColourId, theme::accent);
    addAndMakeVisible(arc);
    journeyShape.setTitle("Journey shape");
    journeyShape.setTooltip("Shape the activity of melody and rhythm over the Journey. Locked Orbitals keep their own pattern.");
    for (const auto* name : journeyShapeNames)
        journeyShape.addItem(name, journeyShape.getNumItems() + 1);
    addAndMakeVisible(journeyShape);
    shapeLabel.setText("Shape", juce::dontSendNotification);
    addAndMakeVisible(shapeLabel);
    shapeLabel.setColour(juce::Label::textColourId, theme::muted);
    compact.setClickingTogglesState(true);
    compact.setTooltip("Hide the composition controls during performance. Orbital settings restores the full view.");
    compact.onClick = [this] { setCompact(compact.getToggleState()); };
    addAndMakeVisible(compact);
    library.getProperties().set("menuButton", true);
    library.setTooltip("Open or save a Universe, search recent files and manage favourites.");
    library.onClick = [this] { showLibrary(); };
    addAndMakeVisible(library);
    arc.setTooltip("In Journey, build harmonic tension, recall the opening chords in Resolution and come home at the end.");
    for (auto* side : { &sideA, &sideB })
    {
        side->setColour(juce::TextButton::buttonOnColourId, theme::accent);
        side->setColour(juce::TextButton::textColourOnId, theme::background);
        addAndMakeVisible(*side);
    }
    addAndMakeVisible(copySide);
    sideA.setTooltip("Switch to A and keep your edits on B.");
    sideB.setTooltip("Switch to B and keep your edits on A. The first switch starts with a copy of A.");
    copySide.setTooltip("Overwrite the other side with the current musical settings.");
    sideA.onClick = [this] { selectComparison(false); };
    sideB.onClick = [this] { selectComparison(true); };
    copySide.onClick = [this] {
        comparison.copyToOther(state, drumTemplates);
        showNotice(comparison.isB() ? "Copied B to A" : "Copied A to B");
        getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    };
    genesisButton.setColour(juce::TextButton::textColourOffId, theme::background);
    generate.getProperties().set("primaryAction", true);
    addAndMakeVisible(performanceView);
    addChildComponent(conductorPanel);
    for (auto* tab : { &showLive, &showChords, &showConductor })
    {
        tab->setRadioGroupId(1);
        tab->setClickingTogglesState(true);
        tab->setColour(juce::TextButton::buttonOnColourId, theme::accent);
        tab->setColour(juce::TextButton::textColourOnId, theme::background);
        tab->onClick = [this]
        {
            conductorPanel.setVisible(showConductor.getToggleState());
            performanceView.setVisible(!showConductor.getToggleState());
            refreshEditor();
        };
        addAndMakeVisible(*tab);
    }
    showLive.setToggleState(true, juce::dontSendNotification);
    showLive.setTooltip("See sounding Orbitals and the last 16 seconds of MIDI.");
    showChords.setTooltip("Follow the current chord, the next two chords and the beats until the change.");
    showConductor.setTooltip("View MIDI mappings and performance commands.");
    for (auto* control : std::array<juce::Component*, 10> { &settingSliders[0], &settingSliders[2],
             &enabled, &solo, &locked, &generate, &journey, &regenerate, &genesisButton, &rollSeed })
        control->addMouseListener(this, true);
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

    constexpr std::array macroNames { "Energy", "Space", "Evolution", "Tension", "Gravity" };
    constexpr std::array macroIds { "energy", "space", "evolution", tensionId, gravityId };
    constexpr std::array macroTips {
        "Higher Energy lets more optional notes through. Foundation chords stay steady.",
        "Higher Space leaves more gaps by dropping optional MIDI notes.",
        "Vary Motif and Particles. Chord cycles change after four passes at 25, three at 50 and two at 75.",
        "Higher Tension favours less settled chords. Changes take effect at a bar boundary. Double-click to use the preset value.",
        "Higher Gravity draws the harmony back toward the tonal centre. Changes take effect at a bar boundary. Double-click to use the preset value."
    };
    const std::array macroColours { theme::accent, juce::Colour(0xff8bcddc), juce::Colour(0xffe6c283),
                                    juce::Colour(0xffe19d9e), juce::Colour(0xff9abf9f) };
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
        macroLabels[i].setJustificationType(juce::Justification::centred);
        macroLabels[i].setColour(juce::Label::textColourId, theme::muted);
        addAndMakeVisible(macroSliders[i]);
        macroSliders[i].addMouseListener(this, true);
        macroSliders[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        macroSliders[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 32);
        macroSliders[i].setColour(juce::Slider::rotarySliderFillColourId, macroColours[i]);
        macroSliders[i].setWantsKeyboardFocus(true);
        const auto tip = juce::String(macroTips[i])
                       + "\nDrag to adjust, click the value to type, or double-click the ring to reset.";
        macroSliders[i].setTooltip(tip);
        macroLabels[i].setTooltip(tip);
        addAndMakeVisible(macroLabels[i]);
        if (i < macroAttachments.size())
            macroAttachments[i] = std::make_unique<SliderAttachment>(state, macroIds[i], macroSliders[i]);
    }
    constexpr std::array harmonySettings { &HarmonySettings::tension, &HarmonySettings::gravity };
    for (std::size_t i = 0; i < harmonySettings.size(); ++i)
    {
        const auto macro = macroAttachments.size() + i;
        auto& indicator = harmonyPresetIndicators[i];
        indicator.setText("Preset", juce::dontSendNotification);
        indicator.setTitle("Following preset");
        indicator.setFont(look.controls(11.0f));
        indicator.setColour(juce::Label::textColourId, theme::muted);
        indicator.setJustificationType(juce::Justification::centred);
        indicator.setInterceptsMouseClicks(false, false);
        macroSliders[macro].addChildComponent(indicator);
        harmonyMacroAttachments[i] = std::make_unique<HarmonyMacroAttachment>(macroSliders[macro], indicator,
            *state.getParameter(macroIds[macro]), *state.getParameter("preset"), harmonySettings[i]);
    }
    for (std::size_t i = 0; i < settingSliders.size(); ++i)
    {
        settingLabels[i].setText(settingNames[i], juce::dontSendNotification);
        settingSliders[i].setTitle(settingNames[i]);
        configureSlider(settingSliders[i]);
        settingSliders[i].setTooltip(settingTips[i]);
        addAndMakeVisible(settingLabels[i]);
        addAndMakeVisible(settingSliders[i]);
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
    for (std::size_t i = 0; i < expressionSliders.size(); ++i)
    {
        configureSlider(expressionSliders[i]);
        addChildComponent(expressionLabels[i]);
        addChildComponent(expressionSliders[i]);
    }
    for (auto* button : { &ccPage, &expressionPage, &natural, &resetFeel })
        addChildComponent(button);
    for (auto* tab : { &ccPage, &expressionPage })
    {
        tab->setRadioGroupId(2);
        tab->setClickingTogglesState(true);
        tab->setColour(juce::TextButton::buttonOnColourId, theme::accent);
        tab->setColour(juce::TextButton::textColourOnId, theme::background);
        tab->onClick = [this] { refreshVariationControls(); };
    }
    expressionPage.setToggleState(true, juce::dontSendNotification);
    expressionPage.setTooltip("Edit touch, timing and dynamics. CC modulation continues playing.");
    ccPage.setTooltip("Edit the modulation lane. Expression continues playing.");
    natural.setTooltip("Apply gentle expression tailored to this instrument or drum groove.");
    natural.onClick = [this] { applyExpression(true); };
    resetFeel.setTooltip("Set all five expression amounts to zero for this Orbital.");
    resetFeel.onClick = [this] { applyExpression(false); };
    presetAttachment = std::make_unique<ComboAttachment>(state, "preset", preset);
    cycleAttachment = std::make_unique<ComboAttachment>(state, cycleId, cyclePicker);
    rootAttachment = std::make_unique<ComboAttachment>(state, rootOverrideId, rootPicker);
    scaleAttachment = std::make_unique<ComboAttachment>(state, scaleOverrideId, scalePicker);
    generateAttachment = std::make_unique<ButtonAttachment>(state, "generateNotes", generate);
    ccAttachment = std::make_unique<ButtonAttachment>(state, "sendTestCc", cc);
    seedAttachment = std::make_unique<SliderAttachment>(state, "genesisSeed", seed);
    captureAttachment = std::make_unique<ComboAttachment>(state, "captureLength", captureWindow);
    motionAttachment = std::make_unique<ButtonAttachment>(state, "reducedMotion", reducedMotion);
    directorAttachment = std::make_unique<ButtonAttachment>(state, directorId, director);
    arcAttachment = std::make_unique<ButtonAttachment>(state, arcId, arc);
    journeyShapeAttachment = std::make_unique<ComboAttachment>(state, journeyShapeId, journeyShape);
    journeyAttachment = std::make_unique<ButtonAttachment>(state, "journeyEnabled", journey);
    journeyMinutesAttachment = std::make_unique<SliderAttachment>(state, "journeyMinutes", journeyMinutes);
    preset.setTooltip("Choose the harmonic palette and seeded performance.");
    cyclePicker.setTooltip("Repeat a progression at four bars per chord. Evolution below 25 keeps it fixed. Auto can also change the length.");
    rootPicker.setTooltip("Choose a tonal root or follow the factory preset. A custom root carries across presets.");
    scalePicker.setTooltip("Choose a scale or follow the factory preset. A custom scale carries across presets.");
    generate.setTooltip("Enable MIDI note generation while the host is playing.");
    captureWindow.setTooltip("Choose how much recent playback to include in the MIDI export.");
    captureButton.setTooltip("Export what Atomsphere has played, even when REAPER was not recording.");
    genesisButton.setTooltip("Create seeded variations within the selected preset. Locked Orbitals and routing are preserved.");
    seed.setTooltip("Repeat the same seed to recreate its Genesis choices. The seed also shapes Journey playback.");
    rollSeed.setTooltip("Choose a new seed for the next Genesis or for Journey playback.");
    reducedMotion.setTooltip("Refresh the MIDI timeline in one-second steps.");
    director.setTooltip("Pass the lead between Orbitals and leave space before a returning phrase. Locked parts keep their notes and dynamics.");
    details.setTooltip("Switch between the selected Orbital's settings and the global macros.");
    journey.setTooltip("Shape a finite piece from project time zero. The Genesis seed controls which optional notes play.");
    journeyMinutes.setTooltip("Length from project time zero. Locked Orbitals bypass the Journey shape and release at its end.");
    enabled.setTooltip("Turn the selected Orbital's note output on or off.");
    solo.setTooltip("Play only the enabled Orbitals that have Solo on.");
    locked.setTooltip("Protect this Orbital's variation, density and velocity from Genesis.");
    type.setTooltip("Choose the musical role this Orbital generates.");
    channel.setTooltip("Set the MIDI channel to match the source channel on its REAPER send.");
    drumGroove.setTooltip("Choose a drum pattern. Hand Percussion has no kick, so it can play over another Drums Orbital.");
    bassStyle.setTooltip("Choose a bass line. Try Offbeat or Rolling with Four on the Floor. Rolling holds the tonic as chords change. Answer replies where Motion leaves room.");
    motifStyle.setTooltip("Choose how Motif phrases are shaped. Regenerate changes the take within the selected style.");
    motionStyle.setTooltip("Choose a Motion style. The take menu above describes its three interpretations.");
    pulseStyle.setTooltip("Choose the rhythm of Pulse. Regenerate changes the pattern within the selected style.");
    droneStyle.setTooltip("Tide passes slowly between root and fifth. Shifting Pedal moves the bass note to suit the chords ahead.");
    etherealStyle.setTooltip("Veil holds pairs of high notes. Descent plays a slow falling line.");
    rhythmPreset.setTooltip("Apply a matched pair to Bass and Drums. This can enable both parts.");
    drumKit.setTooltip("Choose the MIDI notes sent to the receiving drum kit.");
    drumTemplateButton.setTooltip("Import a drum loop or return to the factory groove.");
    ccEnabled.setTooltip("Send a beat-synchronised MIDI CC cycle from this Orbital.");
    ccShape.setTooltip("Choose the waveform that moves the CC value between Low and High.");
    cc.setTooltip("Send diagnostic CC1 on note attacks across all Orbitals except channels already modulating CC1.");
    helpButton.setTooltip("Open the Atomsphere quick guide.");

    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        slots[i].setTooltip("Click to select. Double-click to open or close this Orbital's settings.");
        slots[i].onClick = [this, i] { if (i != currentSlot) bindSlot(i); };
        slots[i].onDoubleClick = [this, i](bool wasSelected)
        {
            if (i != currentSlot)
                bindSlot(i);
            showDetails(!wasSelected || !details.getToggleState());
        };
        addAndMakeVisible(slots[i]);
    }
    bassStyle.onChange = [this]
    {
        if (bassStyle.getSelectedId() > 0 && parameterValue(state, currentSlot, Setting::locked) == 0)
            setBassStyle(currentSlot, bassStyle.getSelectedId() - 1);
    };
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
                                             parameterValue(state, currentSlot, Setting::drumRhythm),
                                             parameterValue(state, currentSlot, Setting::handPercussion));
            const int next = (static_cast<int>(groove) + 1) % drumGrooveCount;
            setDrumGroove(currentSlot, next);
            refreshVariationControls();
        }
        else if (parameterValue(state, currentSlot, Setting::type) == static_cast<int>(Layer::bass))
        {
            const int style = bassStyleFor(current, parameterValue(state, currentSlot, Setting::bassStyle),
                                       parameterValue(state, currentSlot, Setting::beatBass),
                                       parameterValue(state, currentSlot, Setting::answerBass));
            setBassStyle(currentSlot, (style + 1) % bassStyleCount);
            refreshVariationControls();
        }
        else
            setParameter(state, parameterId(currentSlot, Setting::variation), (current + 1) % orbitalVariations);
    };
    genesisButton.onClick = [this] { genesis(); };
    rollSeed.onClick = [this] { setParameter(state, "genesisSeed", juce::Random::getSystemRandom().nextInt(1'000'000)); };
    captureButton.onClick = [this] { saveCapture(); };
    details.onClick = [this] { showDetails(details.getToggleState()); };
    helpButton.onClick = [this] { showHelp(); };

    setResizable(true, true);
    setResizeLimits(940, 650, 1500, 1050);
    setSize(1100, 790);
    showDetails(false);
    bindSlot(0);
    displayHistory.view.events.reserve(4096);
    startTimerHz(30);
}

OrbitalEditor::~OrbitalEditor()
{
    if (browser)
        browser->dismiss();
    stopTimer();
    setLookAndFeel(nullptr);
}

void OrbitalEditor::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        return;
    const auto slot = static_cast<int>(currentSlot);
    const std::array targets {
        std::pair<juce::Component*, ControlTarget> { &macroSliders[0], { Control::energy } },
        std::pair<juce::Component*, ControlTarget> { &macroSliders[1], { Control::space } },
        std::pair<juce::Component*, ControlTarget> { &macroSliders[2], { Control::evolution } },
        std::pair<juce::Component*, ControlTarget> { &macroSliders[3], { Control::tension } },
        std::pair<juce::Component*, ControlTarget> { &macroSliders[4], { Control::gravity } },
        std::pair<juce::Component*, ControlTarget> { &settingSliders[0], { Control::density, slot } },
        std::pair<juce::Component*, ControlTarget> { &settingSliders[2], { Control::velocity, slot } },
        std::pair<juce::Component*, ControlTarget> { &enabled, { Control::enabled, slot } },
        std::pair<juce::Component*, ControlTarget> { &solo, { Control::solo, slot } },
        std::pair<juce::Component*, ControlTarget> { &locked, { Control::lock, slot } },
        std::pair<juce::Component*, ControlTarget> { &generate, { Control::generate } },
        std::pair<juce::Component*, ControlTarget> { &journey, { Control::journey } },
        std::pair<juce::Component*, ControlTarget> { &regenerate, { Control::regenerateSelected } },
        std::pair<juce::Component*, ControlTarget> { &genesisButton, { Control::genesis } },
        std::pair<juce::Component*, ControlTarget> { &rollSeed, { Control::rollSeed } }
    };
    for (const auto& [component, target] : targets)
        if (component == event.originalComponent || component->isParentOf(event.originalComponent))
        {
            juce::PopupMenu menu;
            const auto assigned = conductorPanel.assignments(target);
            if (assigned.isNotEmpty())
                menu.addSectionHeader(assigned);
            menu.addItem(1, juce::String(u8"MIDI Learn\u2026"));
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(component),
                [editor = juce::Component::SafePointer(this), target](int choice)
                {
                    if (editor && choice == 1)
                    {
                        editor->showConductor.setToggleState(true, juce::sendNotificationSync);
                        editor->conductorPanel.learn(target);
                    }
                });
            return;
        }
}

void OrbitalEditor::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.mods.isLeftButtonDown())
        for (std::size_t i = 0; i < harmonyMacroAttachments.size(); ++i)
            if (event.originalComponent == &macroSliders[macroAttachments.size() + i])
                harmonyMacroAttachments[i]->reset();
}

void OrbitalEditor::setCompact(bool small)
{
    returnToCompact = false;
    const int target = getHeight() + (small ? -224 : 224);
    compact.setToggleState(small, juce::dontSendNotification);
    for (auto* component : std::array<juce::Component*, 13> { &tonalLabel, &rootPicker, &scalePicker, &cycleLabel, &cyclePicker, &harmonyLabel,
            &harmonyValue, &tempoLabel, &tempoValue, &seedLabel, &seed, &genesisButton, &rollSeed })
        component->setVisible(!small);
    showDetails(false);
    setResizeLimits(940, small ? 426 : 650, 1500, small ? 826 : 1050);
    setSize(getWidth(), target);
}

void OrbitalEditor::showDetails(bool visible)
{
    if (visible && compact.getToggleState())
    {
        setCompact(false);
        returnToCompact = true;
    }
    if (!visible && returnToCompact)
        return setCompact(true);
    details.setToggleState(visible, juce::dontSendNotification);
    for (std::size_t i = 0; i < macroSliders.size(); ++i)
    {
        const bool macros = !visible && !compact.getToggleState();
        macroLabels[i].setVisible(macros);
        macroSliders[i].setVisible(macros);
    }
    for (juce::Component* component : std::array<juce::Component*, 6> {
            &typeLabel, &channelLabel, &variationLabel, &type, &channel, &regenerate })
        component->setVisible(visible);
    for (auto* label : { &partHeading, &partStatus, &outputHeading, &outputStatus })
        label->setVisible(visible);
    for (std::size_t i = 0; i < settingSliders.size(); ++i)
    {
        settingLabels[i].setVisible(visible);
        settingSliders[i].setVisible(visible);
    }
    refreshEditor();
    resized();
}

void OrbitalEditor::refreshVariationControls()
{
    const auto generator = static_cast<Layer>(parameterValue(state, currentSlot, Setting::type));
    const bool isDrums = generator == Layer::drums;
    const bool isBass = generator == Layer::bass;
    const bool isMotif = generator == Layer::motif;
    const bool isPulse = generator == Layer::pulse;
    const bool isMotion = generator == Layer::motion;
    const bool isDrone = generator == Layer::drone;
    const bool isEthereal = generator == Layer::ethereal;
    const bool hasTakes = isMotif || isPulse || isMotion || isDrone || isEthereal;
    const bool showingDetails = details.getToggleState();
    if (editingDrums != isDrums || !expressionAttachments.front())
        bindExpression(isDrums);
    const bool showExpression = showingDetails && expressionPage.getToggleState();
    const bool showCC = showingDetails && ccPage.getToggleState();
    expressionPage.setVisible(showingDetails);
    ccPage.setVisible(showingDetails);
    cc.setVisible(showCC);
    natural.setVisible(showExpression);
    resetFeel.setVisible(showExpression);
    for (std::size_t i = 0; i < expressionSliders.size(); ++i)
    {
        expressionLabels[i].setVisible(showExpression);
        expressionSliders[i].setVisible(showExpression);
    }
    ccEnabled.setVisible(showCC);
    ccShape.setVisible(showCC);
    for (std::size_t i = 0; i < ccSliders.size(); ++i)
    {
        ccLabels[i].setVisible(showCC);
        ccSliders[i].setVisible(showCC);
    }
    const bool editable = !locked.getToggleState();
    const auto imported = isDrums ? drumTemplates.snapshot()[currentSlot] : nullptr;
    const bool rhythm = isBass || isDrums;
    rhythmPreset.setVisible(showingDetails && rhythm);
    steadyGroove.setVisible(showingDetails && rhythm);
    partStatus.setVisible(showingDetails && !rhythm && !isMotion);
    motionTake.setVisible(showingDetails && isMotion);
    motionTake.setEnabled(editable);
    spin.setVisible(showingDetails && isPulse);
    spin.setEnabled(editable);
    suspensions.setVisible(showingDetails && generator == Layer::foundation);
    suspensions.setEnabled(editable);
    regenerate.setEnabled(editable && !imported);
    variation.setEnabled(editable);
    bassStyle.setEnabled(editable);
    drumGroove.setEnabled(editable);
    motifStyle.setEnabled(editable);
    pulseStyle.setEnabled(editable);
    droneStyle.setEnabled(editable);
    etherealStyle.setEnabled(editable);
    motionStyle.setEnabled(editable);
    motionRate.setEnabled(editable);
    thematicMotif.setEnabled(editable);
    thematicMotif.setVisible(showingDetails && isMotif);
    particleReplies.setEnabled(editable);
    particleReplies.setVisible(showingDetails && generator == Layer::particles);
    motifStyle.setVisible(showingDetails && isMotif);
    pulseStyle.setVisible(showingDetails && isPulse);
    droneStyle.setVisible(showingDetails && isDrone);
    etherealStyle.setVisible(showingDetails && isEthereal);
    motionStyle.setVisible(showingDetails && isMotion);
    motionRate.setVisible(showingDetails && isMotion);
    variation.setVisible(showingDetails && !isDrums && !isBass && !hasTakes);
    bassStyle.setVisible(showingDetails && isBass);
    drumGroove.setVisible(showingDetails && isDrums && !imported);
    drumKit.setVisible(showingDetails && isDrums);
    drumTemplateButton.setVisible(showingDetails && isDrums);
    drumTemplateButton.setEnabled(editable);
    templateName.setVisible(showingDetails && imported != nullptr);
    if (imported)
    {
        templateName.setText(imported->name, juce::dontSendNotification);
        templateName.setTooltip(imported->name);
    }
    settingLabels[1].setVisible(showingDetails && !isDrums);
    settingSliders[1].setVisible(showingDetails && !isDrums);
    variationLabel.setText(imported ? "Template" : isDrums ? "Groove" : isBass || hasTakes ? "Style" : "Variation",
                           juce::dontSendNotification);
    const int take = parameterValue(state, currentSlot, Setting::variation) + 1;
    if (showingDetails)
    {
        const auto tint = theme::generatorColour(static_cast<std::size_t>(generator));
        if (partHeading.findColour(juce::Label::textColourId) != tint)
            partHeading.setColour(juce::Label::textColourId, tint);
        auto status = !editable ? juce::String("Locked") : !enabled.getToggleState() ? juce::String("Off") : juce::String{};
        if (isMotion)
        {
            const int style = parameterValue(state, currentSlot, Setting::motionStyle);
            if (style != displayedMotionStyle)
            {
                motionTake.hidePopup();
                displayedMotionStyle = style;
                juce::String tip = juce::String(motionStyleNames[style]) + " takes";
                for (int i = 0; i < orbitalVariations; ++i)
                {
                    const auto& item = motionTakes[style][i];
                    const auto number = juce::String(i + 1);
                    motionTake.changeItemText(i + 1, number + "/" + juce::String(orbitalVariations)
                                                      + " " + juce::String::charToString(0xb7) + " " + item.name);
                    tip << "\n" << number << ". " << item.name << "  " << item.character;
                }
                motionTake.setSelectedId(take, juce::dontSendNotification);
                motionTake.setTooltip(tip);
            }
        }
        else if (hasTakes)
        {
            if (status.isNotEmpty())
                status += "   ";
            status += "Take " + juce::String(take) + " of " + juce::String(orbitalVariations);
        }
        partStatus.setText(status, juce::dontSendNotification);
    }
    regenerate.setTooltip(hasTakes ? "Play the next take in this style."
                        : isDrums ? "Advance to the next factory groove."
                        : isBass ? "Advance to the next bass style."
                        : "Advance to the next variation for the selected Orbital.");
    if (isBass)
    {
        const int style = bassStyleFor(take - 1, parameterValue(state, currentSlot, Setting::bassStyle),
                                       parameterValue(state, currentSlot, Setting::beatBass),
                                       parameterValue(state, currentSlot, Setting::answerBass));
        bassStyle.setSelectedId(style + 1, juce::dontSendNotification);
    }
    else if (!isDrums && !hasTakes && variationGenerator != generator)
    {
        variationGenerator = generator;
        const auto& names = generator == Layer::foundation ? foundationVariations : seededVariations;
        variation.clear(juce::dontSendNotification);
        for (int index = 0; index < orbitalVariations; ++index)
            variation.addItem(names[index], index + 1);
        variation.setSelectedId(parameterValue(state, currentSlot, Setting::variation) + 1, juce::dontSendNotification);
        variation.setTooltip(generator == Layer::foundation ? "Looser and Loosest add progressively more note staggering and velocity variation to the same chords."
            : "Choose a seeded alternate for this part. The alternates share the same harmony and have no fixed density order.");
    }
    if (isDrums)
    {
        const auto groove = drumGrooveFor(parameterValue(state, currentSlot, Setting::drumGroove),
                                         parameterValue(state, currentSlot, Setting::variation),
                                         parameterValue(state, currentSlot, Setting::drumRhythm),
                                         parameterValue(state, currentSlot, Setting::handPercussion));
        if (drumGroove.getSelectedId() != static_cast<int>(groove) + 1)
        {
            drumGroove.setSelectedId(static_cast<int>(groove) + 1, juce::dontSendNotification);
        }
    }
}

void OrbitalEditor::setBassStyle(std::size_t slot, int style)
{
    if (style < orbitalVariations)
        setParameter(state, parameterId(slot, Setting::variation), style);
    if (style < legacyBassStyleCount)
        setParameter(state, parameterId(slot, Setting::bassStyle), std::max(0, style - orbitalVariations + 1));
    if (style < beatBassStyleEnd)
        setParameter(state, parameterId(slot, Setting::beatBass), std::max(0, style - legacyBassStyleCount + 1));
    setParameter(state, parameterId(slot, Setting::answerBass), style == beatBassStyleEnd);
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
    else if (groove < kitGrooveEnd)
        setParameter(state, parameterId(slot, Setting::drumRhythm), groove - legacyDrumGrooveCount + 1);
    setParameter(state, parameterId(slot, Setting::handPercussion), groove == kitGrooveEnd);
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
    menu.addItem(1, juce::String(u8"Import another MIDI loop\u2026"));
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
            editor->setBassStyle(slots[0], static_cast<int>(rhythm.bass));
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
            auto* prompt = new juce::AlertWindow(drumVoices[voice].name,
                                                 juce::String(u8"Enter a MIDI note (0\u2013127) or -1 to turn it off."),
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
    motifStyleAttachment.reset();
    motionTake.hidePopup();
    motionTakeAttachment.reset();
    motionRateAttachment.reset();
    motionStyleAttachment.reset();
    pulseStyleAttachment.reset();
    droneStyleAttachment.reset();
    etherealStyleAttachment.reset();
    spinAttachment.reset();
    suspensionsAttachment.reset();
    thematicMotifAttachment.reset();
    particleRepliesAttachment.reset();
    enabledAttachment.reset();
    soloAttachment.reset();
    lockAttachment.reset();
    ccEnabledAttachment.reset();
    ccShapeAttachment.reset();
    for (auto& attachment : settingAttachments)
        attachment.reset();
    for (auto& attachment : ccSliderAttachments)
        attachment.reset();
    for (auto& attachment : expressionAttachments)
        attachment.reset();

    currentSlot = slot;
    partHeading.setText("ORBITAL " + juce::String(static_cast<int>(slot + 1)).paddedLeft('0', 2), juce::dontSendNotification);
    conductor.selectedSlot.store(static_cast<int>(slot), std::memory_order_relaxed);
    selected.setText("Orbital " + juce::String(static_cast<int>(slot + 1)), juce::dontSendNotification);
    typeAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::type), type);
    channelAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::channel), channel);
    variationAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::variation), variation);
    motifStyleAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::motifStyle), motifStyle);
    motionRateAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::motionRate), motionRate);
    motionTakeAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::variation), motionTake);
    motionStyleAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::motionStyle), motionStyle);
    pulseStyleAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::pulseStyle), pulseStyle);
    droneStyleAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::droneStyle), droneStyle);
    etherealStyleAttachment = std::make_unique<ComboAttachment>(state, parameterId(slot, Setting::etherealStyle), etherealStyle);
    spinAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::spin), spin);
    suspensionsAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::suspensions), suspensions);
    thematicMotifAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::thematicMotif), thematicMotif);
    particleRepliesAttachment = std::make_unique<ButtonAttachment>(state, parameterId(slot, Setting::particleReplies), particleReplies);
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
    refreshEditor();
}

void OrbitalEditor::bindExpression(bool drums)
{
    constexpr std::array pitchedTips {
        "Shape velocity with the beat and the contour of a phrase.",
        "Add repeatable variations in touch and timing. Timing changes take effect next bar.",
        "Increase separation by shortening selected notes. Natural keeps held chords connected.",
        "Shape volume with MIDI Expression (CC11). Paused on a shared channel or when CC modulation uses CC11.",
        "Build channel pressure after the attack and relax it before release. Requires a dedicated channel and a responsive instrument."
    };
    constexpr std::array drumTips {
        "Emphasise strong beats and soften ghost notes and subdivisions.",
        "Vary touch and timing around a steady kick. Timing changes take effect next bar.",
        "Negative plays ahead of the beat. Positive sits behind it. The kick stays put. Changes take effect next bar.",
        "Lift existing strokes at chord changes, Motif entries, fills and eight-bar boundaries.",
        "Vary the touch of alternating hi-hats, shakers and cymbals."
    };
    editingDrums = drums;
    const auto& settings = drums ? drumExpressionSettings : expressionSettings;
    const auto& names = drums ? drumExpressionNames : expressionNames;
    const auto& tips = drums ? drumTips : pitchedTips;
    for (std::size_t i = 0; i < settings.size(); ++i)
    {
        expressionAttachments[i].reset();
        expressionLabels[i].setText(names[i], juce::dontSendNotification);
        auto& slider = expressionSliders[i];
        slider.setTitle(names[i]);
        slider.setTooltip(tips[i]);
        expressionAttachments[i] = std::make_unique<SliderAttachment>(state, parameterId(currentSlot, settings[i]), slider);
    }
}

void OrbitalEditor::applyExpression(bool useNatural)
{
    const auto layer = static_cast<Layer>(parameterValue(state, currentSlot, Setting::type));
    const auto& settings = layer == Layer::drums ? drumExpressionSettings : expressionSettings;
    std::array<int, expressionSettings.size()> values{};
    if (useNatural && layer == Layer::drums)
    {
        const auto groove = drumGrooveFor(parameterValue(state, currentSlot, Setting::drumGroove),
                                         parameterValue(state, currentSlot, Setting::variation),
                                         parameterValue(state, currentSlot, Setting::drumRhythm),
                                         parameterValue(state, currentSlot, Setting::handPercussion));
        const auto d = drumTemplates.snapshot()[currentSlot] ? naturalTemplate : naturalDrums(groove);
        values = { d.dynamics, d.humanise, d.feel, d.accent, d.finesse };
    }
    else if (useNatural)
    {
        const auto p = naturalExpression(layer);
        values = { p.dynamics, p.humanise, p.articulation, p.swell, p.aftertouch };
    }
    for (std::size_t i = 0; i < settings.size(); ++i)
        setParameter(state, parameterId(currentSlot, settings[i]), values[i]);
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
            if (part.enabled && !part.locked && !imported[slot]
                && !parameterValue(state, slot, Setting::handPercussion))
                setDrumGroove(slot, part.variant);
        }
        else if (part.type == Layer::bass)
        {
            if (part.enabled && !part.locked && !parameterValue(state, slot, Setting::answerBass))
                setBassStyle(slot, part.variant);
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
        "Tension changes how settled the harmony sounds. Gravity sets its pull toward the tonal centre. "
        "These harmony changes take effect at a bar boundary. "
        "Drag a dial, click its value to type, or double-click the ring to reset.\n\n"
        "ORBITALS\nDouble-click a card to open or close settings. Choose a style on the left and set the MIDI channel under Output. "
        "Bass and Drums offer paired Rhythm presets. "
        "CC modulation defaults to the mod wheel (CC1). Choose a waveform and cycle length in beats. "
        "Choose CC settings to edit the cycle or try Natural under Expression. On Drums, use Feel to play ahead of or behind the beat. "
        "For pitched parts, map CC11 and channel pressure on the receiving instrument.\n\n"
        "PLAY ALONG\nChoose Chords to see the notes and beats left before the next change. Live brings back the MIDI Field.\n\n"
        "MUSICAL DIRECTOR\nWatch Focus to see which part leads. Breath leaves room before Motif returns. "
        "For a remembered theme, combine the Director with Thematic on Motif and Harmonic arc in Journey mode.\n\n"
        "JOURNEY MODE\nSet the duration and Shape and play from the start. The green curve follows Motif and pink follows Pulse. "
        "Unlocked notes release gradually before the end. Compact hides the editing panels.\n\n"
        "GENESIS AND CAPTURE\nGenesis varies the preset. Save MIDI capture exports playback. "
        "Open Universes in the header to save your setup, open a file or browse your favourites.",
        "Close", this);
}

void OrbitalEditor::showNotice(const juce::String& message)
{
    noticeUntil = juce::Time::getMillisecondCounterHiRes() + 5000;
    captureStatus.setText(message, juce::dontSendNotification);
    captureStatus.setTooltip(message);
}

void OrbitalEditor::refreshCapture()
{
    const auto available = recorder.availableMicros();
    if (available < 0)
        return;
    captureButton.setEnabled(available > 0);
    if (juce::Time::getMillisecondCounterHiRes() < noticeUntil)
        return;
    const auto choice = std::clamp(captureWindow.getSelectedItemIndex(), 0, static_cast<int>(captureMinutes.size() - 1));
    const auto seconds = static_cast<int>(std::min<std::int64_t>(available / 1'000'000, 60 * captureMinutes[choice]));
    const auto detail = available == 0 ? juce::String("Play to capture MIDI")
        : seconds == 0 ? juce::String("Less than a second available")
        : juce::String(seconds / 60) + ":" + juce::String(seconds % 60).paddedLeft('0', 2) + " available to save";
    captureStatus.setText(detail, juce::dontSendNotification);
    captureStatus.setTooltip("The available playback within the selected window. Stopped time is excluded.");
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
             truncated = snapshot.truncated && !snapshot.events.empty()
                      && snapshot.endMicros - snapshot.events.front().micros < captureMinutes[choice] * 60'000'000LL](const juce::FileChooser& dialog)
            {
                if (editor == nullptr)
                    return;
                const auto result = dialog.getResult();
                if (result != juce::File{})
                {
                    const auto midi = result.hasFileExtension("mid;midi") ? result : result.withFileExtension("mid");
                    const bool saved = midi.replaceWithData(bytes.data(), bytes.size());
                    editor->showNotice(saved ? (truncated ? "Saved available capture history." : "Saved " + midi.getFileName())
                                             : "Could not save the MIDI file.");
                }
                editor->chooser.reset();
            });
    }
    catch (const std::exception& error)
    {
        showNotice(juce::String(error.what()));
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
            editor->chooser.reset();
            if (file == juce::File{})
                return;
            if (save && !file.hasFileExtension("atomsphere"))
            {
                const auto target = file.getSiblingFile(file.getFileName() + ".atomsphere");
                // The chooser's overwrite prompt only applied to the original name.
                if (target.exists())
                    editor->showNotice("Select the existing .atomsphere file to replace it.");
                else
                    editor->useUniverse(target, true);
                return;
            }
            editor->useUniverse(file, save);
        });
}

void OrbitalEditor::useUniverse(const juce::File& file, bool save)
{
    const bool ok = save ? file.replaceWithText(encodeUniverse(state, drumTemplates))
                         : file.getSize() > 0 && file.getSize() < maximumUniverseBytes
                           && decodeUniverse(state, drumTemplates, file.loadFileAsString());
    if (ok && !save)
        getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    juce::String message = ok ? (save ? "Saved " : "Opened ") + file.getFileName()
                             : (save ? "Could not save the Universe." : "Invalid or unreadable Universe file.");
    if (ok && !UniverseLibrary{}.update(file))
        message = save ? "Saved, library unchanged" : "Opened, library unchanged";
    showNotice(message);
}

void OrbitalEditor::showLibrary()
{
    if (chooser || browser)
        return;
    using Command = UniverseBrowser::Command;
    const juce::Component::SafePointer<OrbitalEditor> editor(this);
    auto panel = std::make_unique<UniverseBrowser>(UniverseLibrary{}, [editor](Command command, juce::File file)
    {
        if (!editor)
            return;
        if (editor->browser)
            editor->browser->dismiss();
        if (command == Command::close)
            return;
        // Leave the callout's modal state before opening the native chooser.
        juce::MessageManager::callAsync([editor, command, file]
        {
            if (!editor)
                return;
            if (command == Command::load)
                editor->useUniverse(file, false);
            else
                editor->universeFile(command == Command::saveAs);
        });
    });
    panel->setSize(490, std::min(432, getHeight() - 112));
    browser = &juce::CallOutBox::launchAsynchronously(std::move(panel), library, this);
    browser->setDismissalMouseClicksAreAlwaysConsumed(true);
}

void OrbitalEditor::selectComparison(bool b)
{
    if (comparison.isB() == b)
        return;
    if (!comparison.select(b, state, drumTemplates))
    {
        showNotice("Could not load comparison");
        return;
    }
    getAudioProcessor()->updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    refreshEditor();
}

void OrbitalEditor::refreshComparison()
{
    const bool b = comparison.isB();
    if (sideA.getToggleState() == !b && sideB.getToggleState() == b)
        return;
    sideA.setToggleState(!b, juce::dontSendNotification);
    sideB.setToggleState(b, juce::dontSendNotification);
    copySide.setButtonText(b ? "B > A" : "A > B");
}

void OrbitalEditor::timerCallback()
{
    if (isShowing())
        refreshEditor();
}

void OrbitalEditor::refreshOutputStatus(bool sharedChannel)
{
    const bool modulating = ccEnabled.getToggleState();
    const int number = static_cast<int>(ccSliders[0].getValue());
    const bool swell = !editingDrums && parameterValue(state, currentSlot, Setting::swell) > 0;
    const bool pressure = !editingDrums && parameterValue(state, currentSlot, Setting::aftertouch) > 0;
    const bool conflict = sharedChannel && (swell || pressure);
    const bool cc11 = swell && modulating && number == 11;
    const auto text = sharedChannel ? juce::String("Shared channel")
                    : cc11 ? juce::String("CC11 overrides Swell")
                    : modulating ? "CC" + juce::String(number) + " modulation"
                    : juce::String{};
    const auto colour = conflict || cc11 ? juce::Colour(0xffe6c283) : theme::muted;
    if (outputStatus.findColour(juce::Label::textColourId) != colour)
        outputStatus.setColour(juce::Label::textColourId, colour);
    outputStatus.setText(text, juce::dontSendNotification);
    outputStatus.setTooltip(sharedChannel ? "Swell and Aftertouch pause when parts share a channel. Give each part its own MIDI channel."
                          : cc11 ? "Choose another CC number or turn off CC modulation to hear Swell."
                          : modulating ? "CC modulation continues while editing Expression." : "");
    if (!editingDrums)
    {
        // Keep the amounts editable. Only the channel-wide gestures are suppressed.
        expressionLabels[3].setText((sharedChannel && swell) || cc11 ? "Swell paused" : expressionNames[3],
                                    juce::dontSendNotification);
        expressionLabels[4].setText(sharedChannel && pressure ? "Aftertouch paused" : expressionNames[4],
                                    juce::dontSendNotification);
    }
}

void OrbitalEditor::refreshEditor()
{
    refreshComparison();
    refreshCapture();
    const bool inJourney = journey.getToggleState();
    if (journeyMinutes.isVisible() != inJourney)
        layoutFooter();
    const unsigned playing = activity.load(std::memory_order_relaxed);
    const int selectedChannel = channel.getSelectedId();
    int onChannel = 0, solosOnChannel = 0;
    bool anySolo = false;
    std::array<PerformanceView::Orbital, orbitalSlots> orbitals;
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        const auto generator = static_cast<std::size_t>(parameterValue(state, i, Setting::type));
        const int output = parameterValue(state, i, Setting::channel);
        const bool on = parameterValue(state, i, Setting::enabled) != 0;
        const bool soloed = parameterValue(state, i, Setting::solo) != 0;
        anySolo |= on && soloed;
        if (on && output == selectedChannel)
        {
            ++onChannel;
            if (soloed)
                ++solosOnChannel;
        }
        const bool active = (playing & (1u << i)) != 0;
        orbitals[i] = { displayText(layerRoutes[generator].name), on ? theme::generatorColour(generator) : theme::disabled,
                        performance.lastCue[i].load(std::memory_order_relaxed) };
        slots[i].update(i, orbitals[i].name, generator, output, orbitals[i].colour, on, active,
                        soloed, parameterValue(state, i, Setting::locked) != 0);
        slots[i].setToggleState(i == currentSlot, juce::dontSendNotification);
    }
    refreshVariationControls();
    if (details.getToggleState())
        refreshOutputStatus(enabled.getToggleState() && (anySolo ? solo.getToggleState() && solosOnChannel > 1 : onChannel > 1));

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

    performance.harmony.read(chordGuide);
    const auto* chord = chordGuide.atCursor ? nullptr : chordGuide.steps.front().chord;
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
    juce::String journeyText = inJourney ? "Ready" : "Endless playback";
    if (inJourney && phase >= 0 && static_cast<std::size_t>(phase) < phases.size())
    {
        const int percent = performance.journeyPercent.load(std::memory_order_relaxed);
        journeyText = percent == 100 ? juce::String("Journey complete")
            : juce::String(phases[static_cast<std::size_t>(phase)]) + " " + juce::String(percent) + "%";
    }
    if (live && director.getToggleState())
    {
        const auto focus = performance.focus.load(std::memory_order_relaxed);
        focusStatus.setText(juce::String("Focus   ") + focusNames[static_cast<std::size_t>(focus)], juce::dontSendNotification);
    }
    else
        focusStatus.setText(director.getToggleState() ? "Waiting for playback" : "Enable to share the lead", juce::dontSendNotification);
    journeyStatus.setText(journeyText, juce::dontSendNotification);
    performanceView.setJourney(inJourney, static_cast<JourneyShape>(std::max(0, journeyShape.getSelectedItemIndex())),
        static_cast<int>(journeyMinutes.getValue()) * 60, phase < 0 ? 0 : performance.elapsedSeconds.load(std::memory_order_relaxed));

    const auto idle = !generate.getToggleState() ? "Turn Generate on to follow the chords"
                    : harmonyState == PerformanceStatus::HarmonyState::preparing ? "Preparing the progression"
                    : harmonyState == PerformanceStatus::HarmonyState::unavailable ? "Harmony unavailable"
                    : inJourney && phase >= 0 && performance.journeyPercent.load(std::memory_order_relaxed) == 100 ? "Journey complete"
                    : "Press play in your DAW to follow the chords";
    performanceView.setChords(showChords.getToggleState(), chordGuide, idle);
    if (showLive.getToggleState())
    {
        try
        {
            recorder.recentActivity(displayHistory);
            performanceView.update(harmony, playing, orbitals, currentSlot, displayHistory.view,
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
    for (const auto bounds : { contextPanel, controlsPanel, partPanel, outputPanel, expressionPanel,
                               capturePanel, directorPanel, journeyPanel })
        if (!bounds.isEmpty())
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

void OrbitalEditor::layoutContext()
{
    auto context = contextPanel.reduced(12, 5);
    genesisButton.setBounds(context.removeFromRight(130).reduced(0, 5));
    context.removeFromRight(10);
    rollSeed.setBounds(context.removeFromRight(82).reduced(0, 8));
    auto seedCell = context.removeFromRight(116);
    seedLabel.setBounds(seedCell.removeFromTop(18));
    seed.setBounds(seedCell.reduced(3, 1).removeFromLeft(92));
    auto tonalCell = context.removeFromLeft(std::clamp(context.getWidth() / 2, 250, 355)).withTrimmedRight(12);
    tonalLabel.setBounds(tonalCell.removeFromTop(18));
    rootPicker.setBounds(tonalCell.removeFromLeft(104).reduced(2, 1));
    scalePicker.setBounds(tonalCell.reduced(2, 1));
    auto cycleCell = context.removeFromLeft(106).withTrimmedRight(6);
    cycleLabel.setBounds(cycleCell.removeFromTop(18));
    cyclePicker.setBounds(cycleCell.reduced(2, 1));
    const std::array contextLabels { &harmonyLabel, &tempoLabel };
    const std::array contextValues { &harmonyValue, &tempoValue };
    for (std::size_t i = 0; i < contextLabels.size(); ++i)
    {
        auto cell = context.removeFromLeft(context.getWidth() / static_cast<int>(contextLabels.size() - i));
        contextLabels[i]->setBounds(cell.removeFromTop(18));
        contextValues[i]->setBounds(cell);
    }
}

void OrbitalEditor::resized()
{
    constexpr int gap = 12;
    auto area = getLocalBounds().reduced(16, 12);
    auto header = area.removeFromTop(48);
    generate.setBounds(header.removeFromRight(148).reduced(0, 4));
    header.removeFromRight(8);
    helpButton.setBounds(header.removeFromRight(62).reduced(0, 4));
    header.removeFromRight(16);
    library.setBounds(header.removeFromRight(134).reduced(0, 4));
    header.removeFromRight(8);
    preset.setBounds(header.removeFromRight(std::clamp(getWidth() / 4, 190, 268) - 20).reduced(0, 4));
    header.removeFromRight(10);
    copySide.setBounds(header.removeFromRight(52).reduced(1, 7));
    sideB.setBounds(header.removeFromRight(32).reduced(1, 7));
    sideA.setBounds(header.removeFromRight(32).reduced(1, 7));
    title.setBounds(header.withTrimmedLeft(42));
    area.removeFromTop(gap);

    contextPanel = controlsPanel = partPanel = outputPanel = expressionPanel = {};
    if (!compact.getToggleState())
    {
        contextPanel = area.removeFromTop(56);
        layoutContext();
        area.removeFromTop(gap);
        auto controls = area.removeFromTop(148);
        if (details.getToggleState())
            layoutOrbitalSettings(controls);
        else
        {
            controlsPanel = controls;
            layoutControls(controlsPanel.reduced(14, 9));
        }
        area.removeFromTop(8);
    }

    auto footer = area.removeFromBottom(68);
    capturePanel = footer.removeFromLeft(std::clamp(footer.getWidth() / 3, 288, 400));
    footer.removeFromLeft(gap);
    directorPanel = footer.removeFromLeft(std::clamp(footer.getWidth() / 3, 184, 260));
    footer.removeFromLeft(gap);
    journeyPanel = footer;
    layoutFooter();
    area.removeFromBottom(gap);

    auto toolbar = area.removeFromTop(30);
    const int listWidth = std::clamp(getWidth() / 4, 217, 294);
    auto tools = toolbar.removeFromLeft(listWidth + gap).withTrimmedRight(gap);
    compact.setBounds(tools.removeFromRight(86).reduced(1, 2));
    reducedMotion.setBounds(tools);
    auto tabs = toolbar.removeFromRight(std::clamp(toolbar.getWidth() / 3, 211, 280));
    showConductor.setBounds(tabs.removeFromRight(tabs.getWidth() * 42 / 100).reduced(1, 2));
    showLive.setBounds(tabs.removeFromLeft(tabs.getWidth() * 44 / 100).reduced(1, 2));
    showChords.setBounds(tabs.reduced(1, 2));
    selected.setBounds(toolbar.removeFromLeft(71));
    enabled.setBounds(toolbar.removeFromLeft(84));
    solo.setBounds(toolbar.removeFromLeft(58));
    locked.setBounds(toolbar.removeFromLeft(111));
    details.setBounds(toolbar.removeFromLeft(108).reduced(1, 2));
    area.removeFromTop(4);
    auto overview = area.removeFromLeft(listWidth);
    area.removeFromLeft(gap);
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        auto row = overview.removeFromTop(overview.getHeight() / static_cast<int>(slots.size() - i));
        slots[i].setBounds(row.withTrimmedBottom(i + 1 == slots.size() ? 0 : 4));
    }
    performanceView.setBounds(area);
    conductorPanel.setBounds(area);
    repaint();
}

void OrbitalEditor::layoutFooter()
{
    auto capture = capturePanel.reduced(12, 6);
    auto save = capture.removeFromTop(30);
    captureWindow.setBounds(save.removeFromLeft(save.getWidth() / 2 - 8));
    save.removeFromLeft(8);
    captureButton.setBounds(save);
    captureStatus.setBounds(capture);

    auto lead = directorPanel.reduced(10, 6);
    director.setBounds(lead.removeFromTop(30));
    focusStatus.setBounds(lead);

    auto arrangement = journeyPanel.reduced(12, 6);
    auto clock = arrangement.removeFromTop(30);
    journey.setBounds(clock.removeFromLeft(124));
    const bool inJourney = journey.getToggleState();
    for (auto* item : std::array<juce::Component*, 4>{ &arc, &journeyMinutes, &shapeLabel, &journeyShape })
        item->setVisible(inJourney);
    journeyStatus.setJustificationType(inJourney ? juce::Justification::centredRight : juce::Justification::centredLeft);
    if (!inJourney)
    {
        journeyStatus.setBounds(arrangement);
        return;
    }
    journeyMinutes.setBounds(clock.removeFromLeft(111).reduced(1, 2));
    arc.setBounds(clock.removeFromRight(123));
    shapeLabel.setBounds(arrangement.removeFromLeft(52));
    journeyStatus.setBounds(arrangement.removeFromRight(136));
    journeyShape.setBounds(arrangement.reduced(1));
}

void OrbitalEditor::layoutControls(juce::Rectangle<int> area)
{
    for (std::size_t i = 0; i < macroSliders.size(); ++i)
    {
        auto cell = area.removeFromLeft(area.getWidth() / static_cast<int>(macroSliders.size() - i));
        macroLabels[i].setBounds(cell.removeFromBottom(24));
        macroSliders[i].setBounds(cell);
    }
    for (std::size_t i = 0; i < harmonyPresetIndicators.size(); ++i)
        harmonyPresetIndicators[i].setBounds(macroSliders[macroAttachments.size() + i].getLocalBounds()
            .withSizeKeepingCentre(54, 14).translated(0, 22));
}

void OrbitalEditor::layoutOrbitalSettings(juce::Rectangle<int> area)
{
    // Keep the performance display and Orbital list stationary when opening the editor.
    const int width = (area.getWidth() - 20) * 30 / 100;
    partPanel = area.removeFromLeft(width);
    area.removeFromLeft(10);
    outputPanel = area.removeFromLeft(width);
    area.removeFromLeft(10);
    expressionPanel = area;

    auto part = partPanel.reduced(10, 7);
    auto heading = part.removeFromTop(26);
    partHeading.setBounds(heading.removeFromLeft(78));
    motionTake.setBounds(heading.reduced(2, 0));
    heading.removeFromLeft(28);
    partStatus.setBounds(heading);
    steadyGroove.setBounds(heading);
    for (const auto& [label, box] : { std::pair { &typeLabel, &type }, std::pair { &variationLabel, &variation } })
    {
        auto row = part.removeFromTop(35);
        label->setBounds(row.removeFromLeft(78));
        box->setBounds(row.reduced(2, 4));
    }
    for (juce::Component* item : std::array<juce::Component*, 8>{ &drumGroove, &bassStyle, &motifStyle, &pulseStyle,
                                                                         &droneStyle, &etherealStyle, &motionStyle, &templateName })
        item->setBounds(variation.getBounds());
    auto actions = part.reduced(2, 6);
    regenerate.setBounds(actions.removeFromLeft(actions.getWidth() / 2 - 3));
    actions.removeFromLeft(6);
    rhythmPreset.setBounds(actions);
    spin.setBounds(actions);
    motionRate.setBounds(actions);
    suspensions.setBounds(actions);
    thematicMotif.setBounds(actions);
    particleReplies.setBounds(actions);

    auto output = outputPanel.reduced(10, 7);
    auto header = output.removeFromTop(26);
    outputHeading.setBounds(header.removeFromLeft(68));
    outputStatus.setBounds(header);
    auto route = output.removeFromTop(27);
    channelLabel.setBounds(route.removeFromLeft(90));
    channel.setBounds(route.reduced(1, 2));
    // Octave is irrelevant to a drum kit. Its row becomes the two drum tools.
    for (const auto i : { 0, 2, 1 })
    {
        auto row = output.removeFromTop(27);
        if (i == 1)
        {
            auto tools = row.reduced(1, 1);
            drumKit.setBounds(tools.removeFromLeft(tools.getWidth() / 2 - 3));
            drumTemplateButton.setBounds(tools.withTrimmedLeft(6));
        }
        settingLabels[i].setBounds(row.removeFromLeft(86));
        settingSliders[i].setBounds(row);
    }

    auto modulation = expressionPanel.reduced(9, 5);
    auto tabs = modulation.removeFromTop(26);
    const auto tabWidth = std::min(110, (tabs.getWidth() - 165) / 2);
    expressionPage.setBounds(tabs.removeFromLeft(tabWidth).reduced(1, 1));
    ccPage.setBounds(tabs.removeFromLeft(tabWidth).reduced(1, 1));
    tabs.removeFromLeft(8);
    cc.setBounds(tabs);
    natural.setBounds(tabs.removeFromLeft(tabs.getWidth() / 2).reduced(2, 1));
    resetFeel.setBounds(tabs.reduced(2, 1));
    modulation.removeFromTop(2);
    constexpr int rowHeight = 22;
    auto expressionArea = modulation;
    for (std::size_t i = 0; i < expressionSliders.size(); ++i)
    {
        auto row = expressionArea.removeFromTop(rowHeight);
        expressionLabels[i].setBounds(row.removeFromLeft(116));
        expressionSliders[i].setBounds(row);
    }
    auto modulationHeader = modulation.removeFromTop(rowHeight);
    ccEnabled.setBounds(modulationHeader.removeFromLeft(136));
    ccShape.setBounds(modulationHeader.reduced(1, 0));
    for (std::size_t i = 0; i < ccSliders.size(); ++i)
    {
        auto row = modulation.removeFromTop(rowHeight);
        ccLabels[i].setBounds(row.removeFromLeft(116));
        ccSliders[i].setBounds(row);
    }
}
}
