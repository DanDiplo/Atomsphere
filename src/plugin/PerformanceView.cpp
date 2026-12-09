#include "plugin/PerformanceView.h"
#include "plugin/AtomsphereLookAndFeel.h"

#include <cmath>
#include <numbers>

namespace atomsphere::plugin
{
namespace
{
constexpr std::int64_t window = 16'000'000;
constexpr float fullTurn = 2.0f * std::numbers::pi_v<float>;

void paintPanel(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    bounds = bounds.reduced(0.5f);
    g.setColour(theme::panel);
    g.fillRoundedRectangle(bounds, 9.0f);
    g.setColour(theme::border);
    g.drawRoundedRectangle(bounds, 9.0f, 1.0f);
}

void glow(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour)
{
    g.setGradientFill(juce::ColourGradient(colour, centre, colour.withAlpha(0.0f),
                                          centre.translated(radius, 0.0f), true));
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2, radius * 2);
}
}

PerformanceView::PerformanceView()
{
    setTitle("Nucleus and MIDI field");
    for (auto& orbital : orbitals)
        orbital.colour = theme::disabled;
    notes.reserve(4096);
}

void PerformanceView::update(juce::String nextChord, unsigned activeSlots, const std::array<Orbital, orbitalSlots>& slots,
                             std::size_t selection, const CaptureSnapshot& history, bool live, bool reducedMotion)
{
    const auto end = reducedMotion && live ? history.endMicros / 1'000'000 * 1'000'000 : history.endMicros;
    const auto message = history.events.empty() ? 0u : history.events.back().message;
    const bool newNotes = end != displayEnd || reducedMotion != motionReduced || live != running
        || (!reducedMotion && (eventCount != history.events.size() || lastMessage != message));
    if (!newNotes && chord == nextChord && playing == activeSlots && orbitals == slots && selected == selection)
        return;

    if (newNotes)
        collectPerformanceNotes(history.events, end - window, end, notes);
    eventCount = history.events.size();
    lastMessage = message;
    chord = std::move(nextChord);
    orbitals = slots;
    selected = selection;
    playing = activeSlots;
    displayEnd = end;
    running = live;
    motionReduced = reducedMotion;
    repaint();
}

void PerformanceView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    auto nucleus = area.removeFromLeft(area.getWidth() * 0.43f);
    area.removeFromLeft(12.0f);
    paintNucleus(g, nucleus);
    paintMidiField(g, area);
}

void PerformanceView::paintNucleus(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    paintPanel(g, bounds);
    auto content = bounds.reduced(13.0f, 10.0f);
    const auto& look = static_cast<AtomsphereLookAndFeel&>(getLookAndFeel());
    g.setFont(look.heading(14.0f));
    g.setColour(theme::muted);
    g.drawText("NUCLEUS", content.removeFromTop(19.0f), juce::Justification::centredLeft);
    const auto caption = content.removeFromBottom(20.0f);
    const auto centre = content.getCentre();
    const float outerRadius = 0.46f * std::min(content.getWidth(), content.getHeight());
    const auto radiusFor = [outerRadius](std::size_t slot)
    {
        return outerRadius * (0.31f + 0.69f * static_cast<float>(slot) / (orbitalSlots - 1));
    };
    const bool sounding = playing != 0;
    const auto tint = orbitals[selected].colour.interpolatedWith(theme::accent, 0.53f);
    glow(g, centre, outerRadius * 1.09f, tint.withAlpha(sounding ? 0.19f : 0.09f));
    for (std::size_t slot = 0; slot < orbitals.size(); ++slot)
    {
        const float r = radiusFor(slot);
        const float opacity = slot == selected ? 0.75f : orbitals[slot].colour == theme::disabled ? 0.18f : 0.37f;
        g.setColour(orbitals[slot].colour.withAlpha(opacity));
        g.drawEllipse(centre.x - r, centre.y - r, r * 2, r * 2, slot == selected ? 1.4f : 0.8f);
    }
    if (running)
    {
        const float seconds = static_cast<float>(static_cast<double>(displayEnd % 120'000'000) / 1'000'000.0);
        for (const auto& note : notes)
        {
            if (note.slot >= orbitals.size())
                continue;
            const bool held = note.held && (playing & (1u << note.slot)) != 0;
            const auto age = displayEnd - note.end;
            if (!held && (motionReduced || age >= 700'000))
                continue;
            const float strength = held ? 1.0f : 1.0f - static_cast<float>(age) / 700'000.0f;
            const float baseAngle = fullTurn * (static_cast<float>(note.pitch % 12) / 12.0f + note.slot * 0.093f);
            const float angle = motionReduced ? baseAngle : baseAngle + seconds * fullTurn * (10.0f - note.slot) / 120.0f;
            const auto point = centre.getPointOnCircumference(radiusFor(note.slot), angle);
            const float size = (2.5f + 3.1f * note.velocity / 127.0f) * strength;
            const auto colour = orbitals[note.slot].colour;
            if (!motionReduced)
                glow(g, point, size * 3.4f, colour.withAlpha(0.42f * strength));
            g.setColour(colour.withAlpha(0.91f * strength));
            g.fillEllipse(point.x - size, point.y - size, size * 2, size * 2);
        }
    }
    glow(g, centre, sounding ? 46.0f : 24.0f, tint.withAlpha(sounding ? 0.69f : 0.40f));
    g.setColour(tint);
    g.fillEllipse(centre.x - 10, centre.y - 10, 20, 20);
    g.setColour(theme::text);
    g.fillEllipse(centre.x - 4, centre.y - 4, 8, 8);
    g.setFont(look.controls(13.0f));
    g.setColour(theme::muted);
    g.drawText(chord.isNotEmpty() ? chord : "Waiting for playback", caption, juce::Justification::centred);
}

void PerformanceView::paintMidiField(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    paintPanel(g, bounds);
    auto content = bounds.reduced(13.0f, 10.0f);
    auto heading = content.removeFromTop(22.0f);
    const auto& look = static_cast<AtomsphereLookAndFeel&>(getLookAndFeel());
    g.setColour(theme::muted);
    g.setFont(look.heading(14.0f));
    g.drawText("MIDI FIELD", heading.removeFromLeft(110.0f), juce::Justification::centredLeft);
    g.setFont(look.controls(11.0f));
    g.drawText(running ? "16 SEC / LIVE" : "16 SEC / HISTORY", heading, juce::Justification::centredRight);
    content.removeFromTop(4.0f);
    auto footer = content.removeFromBottom(17.0f);
    const auto nameWidth = std::clamp(content.getWidth() * 0.24f, 48.0f, 88.0f);
    const auto lanes = content.withTrimmedLeft(nameWidth);
    const float row = lanes.getHeight() / static_cast<float>(orbitals.size());
    for (std::size_t slot = 0; slot < orbitals.size(); ++slot)
    {
        const auto y = lanes.getY() + row * static_cast<float>(slot);
        const auto colour = orbitals[slot].colour;
        g.setColour(slot == selected ? theme::panel.interpolatedWith(colour, 0.16f)
                                    : theme::background.withAlpha(slot % 2 == 0 ? 0.35f : 0.58f));
        g.fillRect(content.getX(), y, content.getWidth(), row - 1);
        g.setColour(colour);
        const auto name = juce::String(static_cast<int>(slot + 1)) + "  " + orbitals[slot].name;
        g.drawFittedText(name, juce::Rectangle<float>(content.getX() + 4, y, nameWidth - 8, row).toNearestInt(),
                         juce::Justification::centredLeft, 1, 0.76f);
    }
    for (int tick = 0; tick < 8; ++tick)
    {
        const auto x = lanes.getX() + lanes.getWidth() * tick / 8.0f;
        g.setColour(theme::border.withAlpha(0.55f));
        g.drawVerticalLine(static_cast<int>(x), lanes.getY(), lanes.getBottom());
    }

    const auto timeToX = [&](std::int64_t micros)
    {
        const auto elapsed = std::clamp(micros - (displayEnd - window), std::int64_t{ 0 }, window);
        return lanes.getX() + static_cast<float>(static_cast<double>(elapsed) / window) * lanes.getWidth();
    };
    for (const auto& note : notes)
    {
        if (note.slot >= orbitals.size())
            continue;
        const float x = std::min(timeToX(note.start), lanes.getRight() - 2.0f);
        const float length = std::min(lanes.getRight() - x, std::max(2.0f, timeToX(note.end) - x));
        const float pitchPosition = std::clamp((static_cast<float>(note.pitch) - 24.0f) / 80.0f, 0.0f, 1.0f);
        const float y = lanes.getY() + row * note.slot + 3 + (1.0f - pitchPosition) * (row - 8);
        g.setColour(orbitals[note.slot].colour.withAlpha(0.53f + 0.47f * note.velocity / 127.0f));
        g.fillRoundedRectangle(x, y, length, 3.0f, 1.4f);
    }
    g.setColour(running ? theme::accent : theme::border);
    g.drawVerticalLine(static_cast<int>(lanes.getRight()), lanes.getY(), lanes.getBottom());
    footer.removeFromLeft(nameWidth);
    g.setColour(theme::muted);
    g.drawText("-16 s", footer.removeFromLeft(40.0f), juce::Justification::centredLeft);
    g.drawText("NOW", footer, juce::Justification::centredRight);
}
}
