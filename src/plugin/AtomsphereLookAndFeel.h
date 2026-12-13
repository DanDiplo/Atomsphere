#pragma once

#include "plugin/OrbitalParameters.h"

namespace atomsphere::plugin
{
namespace theme
{
inline const juce::Colour background { 0xff10131d };
inline const juce::Colour panel { 0xff1a2030 };
inline const juce::Colour border { 0xff31394b };
inline const juce::Colour accent { 0xffab99ea };
inline const juce::Colour text { 0xffe8eaf4 };
inline const juce::Colour muted { 0xffa0a8bf };
inline const juce::Colour disabled { 0xff777e96 };

juce::Colour generatorColour(std::size_t generator);
}

class AtomsphereLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    AtomsphereLookAndFeel();
    juce::Font heading(float height) const;
    juce::Font controls(float height) const;
    juce::Font getTextButtonFont(juce::TextButton&, int height) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool hovered, bool pressed) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool hovered, bool pressed) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool pressed, int, int, int, int, juce::ComboBox&) override;
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float position,
                          float startAngle, float endAngle, juce::Slider&) override;

private:
    juce::Typeface::Ptr inter, spaceGrotesk;
};

class OrbitalRow final : public juce::TextButton
{
public:
    void update(std::size_t index, const juce::String& name, std::size_t type, int channel, juce::Colour tint,
                bool enabled, bool active, bool solo, bool locked);
    std::function<void(bool wasSelected)> onDoubleClick;

private:
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void paintButton(juce::Graphics&, bool hovered, bool pressed) override;
    juce::String number, generator, description, route, status;
    juce::Colour colour;
    bool playing = false;
    bool selectedAtFirstClick = false;
};
}
