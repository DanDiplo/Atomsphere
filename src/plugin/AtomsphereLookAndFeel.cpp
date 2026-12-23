#include "plugin/AtomsphereLookAndFeel.h"
#include "core/Ensemble.h"
#include <BinaryData.h>

namespace atomsphere::plugin
{
namespace
{
constexpr float radius = 6.0f;

void surface(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour fill, juce::Colour outline)
{
    bounds = bounds.reduced(0.5f);
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, radius);
    g.setColour(outline);
    g.drawRoundedRectangle(bounds, radius, 1.0f);
}

juce::Colour outlineFor(const juce::Component& component, juce::Colour normal = theme::border)
{
    return component.hasKeyboardFocus(true) ? theme::accent : normal;
}

void drawMenuArrow(juce::Graphics& g, const juce::Component& component)
{
    const float x = static_cast<float>(component.getWidth() - 14);
    const float y = component.getHeight() * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath(x - 4, y - 2);
    arrow.lineTo(x, y + 2);
    arrow.lineTo(x + 4, y - 2);
    g.setColour(component.isEnabled() ? theme::accent : theme::disabled);
    g.strokePath(arrow, juce::PathStrokeType(1.4f));
}
}

juce::Colour theme::generatorColour(std::size_t generator)
{
    // Same order as Layer and layerRoutes.
    constexpr std::array palette { 0xffa99be8, 0xff739ccb, 0xffe6c283, 0xff79c7ac,
                                   0xffd789ad, 0xff8bcddc, 0xffe6a18d, 0xffc8a7e7, 0xffb0b246 };
    static_assert(palette.size() == layerRoutes.size());
    return generator < palette.size() ? juce::Colour(palette[generator]) : disabled;
}

AtomsphereLookAndFeel::AtomsphereLookAndFeel()
    : inter(juce::Typeface::createSystemTypefaceFor(BinaryData::Inter_ttf, BinaryData::Inter_ttfSize)),
      spaceGrotesk(juce::Typeface::createSystemTypefaceFor(BinaryData::SpaceGrotesk_ttf, BinaryData::SpaceGrotesk_ttfSize))
{
    if (inter != nullptr)
        setDefaultSansSerifTypeface(inter);

    setColour(juce::Label::textColourId, theme::text);
    setColour(juce::TextButton::buttonColourId, theme::panel);
    setColour(juce::TextButton::buttonOnColourId, theme::border);
    setColour(juce::TextButton::textColourOffId, theme::text);
    setColour(juce::TextButton::textColourOnId, theme::text);
    setColour(juce::ComboBox::backgroundColourId, theme::panel);
    setColour(juce::ComboBox::textColourId, theme::text);
    setColour(juce::PopupMenu::backgroundColourId, theme::panel);
    setColour(juce::PopupMenu::textColourId, theme::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, theme::accent);
    setColour(juce::PopupMenu::highlightedTextColourId, theme::background);
    setColour(juce::Slider::backgroundColourId, theme::border);
    setColour(juce::Slider::trackColourId, theme::accent);
    setColour(juce::Slider::thumbColourId, theme::text);
    setColour(juce::Slider::textBoxTextColourId, theme::text);
    setColour(juce::Slider::textBoxBackgroundColourId, theme::panel);
    setColour(juce::Slider::textBoxOutlineColourId, theme::border);
    setColour(juce::Slider::textBoxHighlightColourId, theme::accent.withAlpha(0.35f));
    setColour(juce::TextEditor::focusedOutlineColourId, theme::accent);
    setColour(juce::TooltipWindow::backgroundColourId, theme::panel);
    setColour(juce::TooltipWindow::textColourId, theme::text);
    setColour(juce::TooltipWindow::outlineColourId, theme::border);
}

juce::Font AtomsphereLookAndFeel::heading(float height) const
{
    return juce::Font(spaceGrotesk != nullptr ? juce::FontOptions(spaceGrotesk).withHeight(height)
                                              : juce::FontOptions(height, juce::Font::bold));
}

juce::Font AtomsphereLookAndFeel::controls(float height) const
{
    const auto font = inter != nullptr ? juce::FontOptions(inter).withHeight(height) : juce::FontOptions(height);
    return juce::Font(font.withFeatureEnabled(juce::FontFeatureTag { "tnum" }));
}

juce::Font AtomsphereLookAndFeel::getTextButtonFont(juce::TextButton&, int height)
{
    return controls(std::min(14.0f, height * 0.65f));
}

juce::Font AtomsphereLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return controls(14.0f);
}

juce::Slider::SliderLayout AtomsphereLookAndFeel::getSliderLayout(juce::Slider& slider)
{
    if (slider.getProperties().contains("entryOnly"))
    {
        juce::Slider::SliderLayout layout;
        layout.textBoxBounds = slider.getLocalBounds().withSizeKeepingCentre(slider.getTextBoxWidth(), slider.getTextBoxHeight());
        return layout;
    }

    if (slider.getSliderStyle() != juce::Slider::RotaryHorizontalVerticalDrag)
        return juce::LookAndFeel_V4::getSliderLayout(slider);

    const auto bounds = slider.getLocalBounds();
    juce::Slider::SliderLayout layout;
    layout.sliderBounds = bounds;
    layout.textBoxBounds = bounds.withSizeKeepingCentre(slider.getTextBoxWidth(), slider.getTextBoxHeight());
    return layout;
}

juce::Label* AtomsphereLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    if (slider.getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag)
    {
        label->setFont(controls(26.0f));
        label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    }
    return label;
}

void AtomsphereLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                                                bool hovered, bool pressed)
{
    const auto fill = pressed ? colour.darker(0.15f) : hovered ? colour.brighter(0.12f) : colour;
    surface(g, button.getLocalBounds().toFloat(), fill, outlineFor(button));
    if (button.getProperties().contains("menuButton"))
        drawMenuArrow(g, button);
}

void AtomsphereLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool hovered, bool pressed)
{
    auto bounds = button.getLocalBounds();
    const bool on = button.getToggleState();
    if (button.getProperties().contains("primaryAction"))
    {
        const auto fill = on ? theme::accent : theme::panel;
        surface(g, bounds.toFloat(), pressed ? fill.darker(0.15f) : hovered ? fill.brighter(0.10f) : fill, outlineFor(button));
        g.setColour(on ? theme::background : theme::text);
        g.setFont(controls(15.0f));
        g.drawText(on ? "GENERATE ON" : "GENERATE OFF", bounds, juce::Justification::centred);
        return;
    }
    const auto track = bounds.removeFromLeft(33).withSizeKeepingCentre(27, 15).toFloat();
    g.setOpacity(button.isEnabled() ? 1.0f : 0.55f);
    g.setColour(on ? theme::accent : (hovered || pressed ? theme::border.brighter(0.2f) : theme::border));
    g.fillRoundedRectangle(track, track.getHeight() / 2.0f);
    g.setColour(on ? theme::background : theme::muted);
    const auto thumbX = on ? track.getRight() - 12.0f : track.getX() + 3.0f;
    g.fillEllipse(thumbX, track.getY() + 3.0f, 9.0f, 9.0f);
    if (button.hasKeyboardFocus(true))
    {
        g.setColour(theme::accent);
        g.drawRoundedRectangle(track.expanded(2.0f), 9.0f, 1.0f);
    }
    g.setColour(button.isEnabled() ? theme::text : theme::muted);
    g.setFont(controls(13.0f));
    g.drawFittedText(button.getButtonText(), bounds, juce::Justification::centredLeft, 1);
}

void AtomsphereLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool pressed,
                                       int, int, int, int, juce::ComboBox& box)
{
    surface(g, { 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) },
            pressed ? theme::border : theme::panel, outlineFor(box));
    drawMenuArrow(g, box);
}

void AtomsphereLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                                            float startAngle, float endAngle, juce::Slider& slider)
{
    const juce::Rectangle<float> area(static_cast<float>(x), static_cast<float>(y),
                                      static_cast<float>(width), static_cast<float>(height));
    const auto centre = area.getCentre();
    const float r = std::min(53.0f, std::min(area.getWidth(), area.getHeight()) * 0.5f - 5.0f);
    const auto tint = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const float angle = juce::jmap(position, startAngle, endAngle);
    const auto arc = [&](float end, juce::Colour colour)
    {
        juce::Path path;
        path.addCentredArc(centre.x, centre.y, r, r, 0.0f, startAngle, end, true);
        g.setColour(colour);
        g.strokePath(path, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc(endAngle, theme::border);
    if (position > 0.0f)
        arc(angle, tint);
    const auto dial = area.withSizeKeepingCentre((r - 5) * 2, (r - 5) * 2);
    g.setColour(slider.isMouseOverOrDragging() ? theme::border : theme::panel.brighter(0.12f));
    g.fillEllipse(dial);
    g.setColour(outlineFor(slider));
    g.drawEllipse(dial, 1.0f);
}

void OrbitalRow::update(std::size_t index, const juce::String& name, std::size_t type, int channel, juce::Colour tint,
                        bool enabled, bool active, bool solo, bool locked)
{
    const auto channelText = "Ch " + juce::String(channel);
    const auto stateText = !enabled ? juce::String("Off") : solo && locked ? juce::String("Solo / Lock")
                                   : solo ? juce::String("Solo") : locked ? juce::String("Lock") : juce::String{};
    if (generator == name && route == channelText && status == stateText && colour == tint && playing == active)
        return;
    number = juce::String(static_cast<int>(index + 1)).paddedLeft('0', 2);
    generator = name;
    constexpr std::array descriptions { "Harmonic bed", "Tonal anchor", "Scattered notes", "Melodic phrases",
                                       "Rhythmic motion", "Distant textures", "Low-end rhythm", "Drum groove", "Evolving chords" };
    static_assert(descriptions.size() == layerRoutes.size());
    description = enabled ? juce::String(descriptions[type]) : juce::String("Inactive");
    route = channelText;
    status = stateText;
    colour = tint;
    playing = active;
    setButtonText("Orbital " + number + ", " + generator + ", " + route + (status.isEmpty() ? "" : ", " + status));
    repaint();
}

void OrbitalRow::mouseDown(const juce::MouseEvent& event)
{
    // The first mouse-up selects a new row before JUCE sends the double-click.
    if (event.getNumberOfClicks() % 2 == 1)
        selectedAtFirstClick = getToggleState();
    juce::TextButton::mouseDown(event);
}

void OrbitalRow::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.mods.isLeftButtonDown() && event.getNumberOfClicks() % 2 == 0 && onDoubleClick)
        onDoubleClick(selectedAtFirstClick);
}

void OrbitalRow::paintButton(juce::Graphics& g, bool hovered, bool pressed)
{
    const auto selected = getToggleState();
    const auto bounds = getLocalBounds().toFloat();
    const auto fill = theme::panel.interpolatedWith(colour, pressed ? 0.22f : selected || hovered ? 0.12f : 0.0f);
    surface(g, bounds, fill, outlineFor(*this, selected ? colour : theme::border));
    g.setColour(colour.withAlpha(selected || playing ? 1.0f : 0.70f));
    g.fillRoundedRectangle(1.0f, 5.0f, 3.0f, bounds.getHeight() - 10.0f, 1.5f);
    auto row = getLocalBounds().reduced(10, 1);
    auto activity = row.removeFromLeft(11).toFloat();
    g.setColour(playing ? colour : colour.interpolatedWith(theme::panel, 0.35f));
    const float size = playing ? 8.0f : 5.0f;
    g.fillEllipse(activity.withSizeKeepingCentre(size, size));
    const auto* look = dynamic_cast<AtomsphereLookAndFeel*>(&getLookAndFeel());
    g.setFont(look != nullptr ? look->controls(11.0f) : juce::Font(juce::FontOptions(11.0f)));
    g.setColour(theme::muted);
    g.drawText(number, row.removeFromLeft(20), juce::Justification::centredLeft);
    g.drawText(route, row.removeFromRight(33), juce::Justification::centredRight);
    if (status.isNotEmpty())
        g.drawText(status, row.removeFromRight(63), juce::Justification::centredRight);
    const bool twoLines = row.getHeight() >= 34;
    auto name = row.reduced(2, 0);
    auto caption = twoLines ? name.removeFromBottom(name.getHeight() / 2) : juce::Rectangle<int>{};
    g.setColour(colour == theme::disabled ? theme::muted : colour);
    g.setFont(look != nullptr ? look->controls(14.0f) : juce::Font(juce::FontOptions(14.0f)));
    g.drawFittedText(generator, name, twoLines ? juce::Justification::bottomLeft : juce::Justification::centredLeft, 1);
    if (twoLines)
    {
        g.setColour(theme::muted);
        g.setFont(look != nullptr ? look->controls(11.0f) : juce::Font(juce::FontOptions(11.0f)));
        g.drawFittedText(description, caption, juce::Justification::topLeft, 1);
    }
}
}
