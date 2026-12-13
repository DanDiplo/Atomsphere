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
constexpr auto liveTip = "The selected Orbital shows its last rest reason and recent CC or channel pressure (AT). The timeline previews Motif (green) and Pulse (pink) activity.";

juce::String beatLength(int beats)
{
    const int bars = beats / beatsPerBar;
    const int extra = beats % beatsPerBar;
    juce::String length;
    if (bars)
        length << bars << (bars == 1 ? " bar" : " bars");
    if (extra)
        length << (bars ? " + " : "") << extra << (extra == 1 ? " beat" : " beats");
    return length;
}

juce::String chordTones(const Chord& chord)
{
    juce::StringArray names;
    // Spell each tone by its degree so, for example, a Bb minor third is Db.
    constexpr std::string_view letters = "CDEFGAB";
    constexpr std::array natural { 0, 2, 4, 5, 7, 9, 11 };
    constexpr std::array degrees { 0, 1, 1, 2, 2, 3, 4, 4, 4, 5, 6, 6 };
    const auto root = letters.find(rootNames[chord.root][0]);
    const auto addTone = [&](int interval)
    {
        const int pitch = (chord.root + interval) % 12;
        if (!containsPitch(chord.pitchClasses, pitch))
            return;
        const int degree = interval == 9 && chord.suffix == "dim7" ? 6 : degrees[interval];
        const auto letter = (root + degree) % letters.size();
        const int accidental = (pitch - natural[letter] + 18) % 12 - 6;
        names.add(juce::String::charToString(letters[letter])
                  + juce::String::repeatedString(accidental < 0 ? "b" : "#", std::abs(accidental)));
    };
    // Keep ninths and elevenths above the seventh, suspended tones in the triad.
    const bool extended = chord.suffix.ends_with("9") || chord.suffix.ends_with("11");
    for (int interval = 0; interval < 12; ++interval)
        if (!extended || (interval != 2 && interval != 5))
            addTone(interval);
    if (extended)
    {
        addTone(2);
        addTone(5);
    }
    return names.joinIntoString("   ");
}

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
    setTooltip(liveTip);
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
    if (newNotes || selected != selection)
    {
        controllers.clear();
        bool cc = false, pressure = false;
        for (auto it = history.events.rbegin(); live && it != history.events.rend() && !(cc && pressure); ++it)
        {
            if (it->micros < end - 2'000'000 || it->status() == captureReset)
                break;
            if (it->slot() != selection)
                continue;
            if (!cc && (it->status() & 0xf0) == 0xb0)
            {
                controllers << "  CC" << int(it->data1()) << " " << (it->data2() & 127);
                cc = true;
            }
            if (!pressure && (it->status() & 0xf0) == 0xd0)
            {
                controllers << "  AT " << int(it->data1());
                pressure = true;
            }
        }
    }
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

void PerformanceView::setJourney(bool enabled, JourneyShape form, int seconds, int current)
{
    const int length = enabled ? seconds : 0;
    if (duration == length && shape == form && elapsed == current)
        return;
    if (enabled && (shape != form || activityCurves[0].isEmpty()))
    {
        // Store unit curves. Moving the playhead or resizing the host window
        // only changes the drawing transform.
        for (std::size_t line = 0; line < activityCurves.size(); ++line)
        {
            auto& path = activityCurves[line];
            path.clear();
            for (int step = 0; step <= 160; ++step)
            {
                const auto density = journeyEnvelope(line == 0 ? Layer::motif : Layer::pulse, step / 160.0, form).density;
                const float y = 1.0f - static_cast<float>(density / 100.0);
                if (step == 0) path.startNewSubPath(0, y);
                else path.lineTo(step / 160.0f, y);
            }
        }
    }
    duration = length;
    shape = form;
    elapsed = current;
    repaint();
}

void PerformanceView::paintJourney(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    paintPanel(g, bounds);
    const auto& look = static_cast<AtomsphereLookAndFeel&>(getLookAndFeel());
    auto area = bounds.reduced(12, 6);
    auto clock = area.removeFromLeft(82);
    const auto time = [](int seconds) { return juce::String(seconds / 60) + ":" + juce::String(seconds % 60).paddedLeft('0', 2); };
    g.setColour(theme::text);
    g.setFont(look.heading(17));
    g.drawText(time(elapsed), clock.removeFromTop(22), juce::Justification::centredLeft);
    g.setFont(look.controls(11));
    g.setColour(theme::muted);
    g.drawText("of " + time(duration), clock, juce::Justification::centredLeft);
    const auto labels = area.removeFromTop(16);
    const float progress = std::clamp(static_cast<float>(elapsed) / duration, 0.0f, 1.0f);
    constexpr std::array names { "Opening", "Emergence", "Expansion", "Resolution", "Dissolution" };
    float left = area.getX();
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        const float right = area.getX() + area.getWidth() * static_cast<float>(journeyPhaseEnds[i]);
        g.setColour(theme::border);
        g.drawVerticalLine(juce::roundToInt(left), labels.getY(), area.getBottom());
        g.setColour(i == static_cast<std::size_t>(journeyPhase(progress)) ? theme::text : theme::muted);
        g.drawText(names[i], labels.withX(left).withWidth(right - left), juce::Justification::centred);
        left = right;
    }
    const auto transform = juce::AffineTransform::scale(area.getWidth(), area.getHeight() - 5)
                               .translated(area.getX(), area.getY() + 3);
    for (std::size_t i = 0; i < activityCurves.size(); ++i)
    {
        g.setColour(theme::generatorColour(static_cast<std::size_t>(i == 0 ? Layer::motif : Layer::pulse)));
        g.strokePath(activityCurves[i], juce::PathStrokeType(1.5f), transform);
    }
    const float cursor = area.getX() + area.getWidth() * progress;
    g.setColour(theme::text);
    g.drawVerticalLine(juce::roundToInt(cursor), area.getY(), area.getBottom());
    g.fillEllipse(cursor - 2.5f, area.getY() - 1, 5, 5);
}

void PerformanceView::setChords(bool enabled, const ChordGuide& next, const juce::String& idleMessage)
{
    if (enabled == chordsVisible && (!enabled || (guide == next && idleText == idleMessage)))
        return;
    chordsVisible = enabled;
    guide = next;
    idleText = idleMessage;
    setTitle(enabled ? "Chord guide" : "Nucleus and MIDI field");
    setTooltip(enabled ? "Follow the current chord and the next two changes. The dots mark beats in Atomsphere's four-beat bar. Notes show chord tones." : liveTip);
    juce::String description;
    if (enabled)
    {
        if (!guide.steps[0].chord)
            description = idleText;
        const std::array labels { guide.atCursor ? "At cursor " : "Now ", "Next ", "Then " };
        for (std::size_t i = 0; i < guide.steps.size(); ++i)
            if (const auto& step = guide.steps[i]; step.chord)
                description << labels[i] << juce::String(chordName(*step.chord)) << ", "
                            << beatLength(step.beats) << (i == 0 ? " left. " : ". ")
                            << chordTones(*step.chord) << ". ";
    }
    setDescription(description);
    repaint();
}

void PerformanceView::paintChords(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto& look = static_cast<AtomsphereLookAndFeel&>(getLookAndFeel());
    const auto highlight = theme::generatorColour(static_cast<std::size_t>(Layer::motif));
    if (!guide.steps[0].chord)
    {
        paintPanel(g, area);
        g.setColour(theme::text);
        g.setFont(look.heading(24));
        g.drawText(idleText, area.translated(0, -13), juce::Justification::centred);
        g.setFont(look.controls(15));
        g.setColour(theme::muted);
        g.drawText("The current chord, its notes and the next two changes will appear here.",
                   area.translated(0, 16), juce::Justification::centred);
        return;
    }

    const std::array labels { guide.atCursor ? "AT CURSOR" : "NOW", "NEXT", "THEN" };
    const float unit = (area.getWidth() - 20) / 10;
    const float scale = std::clamp(std::min(area.getHeight() / 172, area.getWidth() / 660), 1.0f, 1.55f);
    for (std::size_t i = 0; i < guide.steps.size(); ++i)
    {
        const auto& step = guide.steps[i];
        const bool current = i == 0;
        auto box = area.removeFromLeft(current ? 4 * unit : i == 1 ? 3 * unit : area.getWidth());
        area.removeFromLeft(10);
        paintPanel(g, box);
        if (current)
        {
            g.setColour(highlight.withAlpha(0.08f));
            g.fillRoundedRectangle(box, 9);
            g.setColour(highlight.withAlpha(0.8f));
            g.drawRoundedRectangle(box.reduced(1), 8, 1.5f);
        }
        auto content = box.reduced(15 * scale, 12 * scale);
        auto heading = content.removeFromTop(20 * scale);
        g.setFont(look.controls(13 * scale));
        g.setColour(current ? highlight : theme::muted);
        g.drawText(labels[i], heading, juce::Justification::centredLeft);
        if (current)
            for (int b = 0; b < beatsPerBar; ++b)
            {
                const auto centre = heading.getRight() - (5 + 16 * (beatsPerBar - b - 1)) * scale;
                const bool here = b + 1 == guide.beatInBar;
                g.setColour(here ? highlight : theme::muted.withAlpha(0.35f));
                const float radius = (here ? 5.0f : 3.0f) * scale;
                g.fillEllipse(centre - radius, heading.getCentreY() - radius, radius * 2, radius * 2);
            }
        if (!step.chord)
        {
            g.setFont(look.heading(18 * scale));
            g.setColour(theme::muted);
            g.drawText(i == 1 || guide.steps[1].chord ? "End of Journey" : "", box, juce::Justification::centred);
            continue;
        }
        const auto footer = content.removeFromBottom(23 * scale);
        g.setColour(current ? highlight : theme::muted);
        g.setFont(look.controls(15 * scale));
        g.drawText(beatLength(step.beats) + (current ? " left" : ""), footer, juce::Justification::centredLeft);
        const float tonesHeight = 24 * scale;
        const float nameHeight = std::min(content.getHeight() - tonesHeight, (current ? 66.0f : 48.0f) * scale);
        auto group = content.withSizeKeepingCentre(content.getWidth(), nameHeight + tonesHeight);
        g.setColour(i == 2 ? theme::text.withAlpha(0.78f) : theme::text);
        g.setFont(look.heading(nameHeight));
        g.drawFittedText(juce::String(chordName(*step.chord)), group.removeFromTop(nameHeight).toNearestInt(),
                         juce::Justification::centredLeft, 1, 0.6f);
        g.setColour(current ? highlight : theme::muted);
        g.setFont(look.controls((current ? 18.0f : 16.0f) * scale));
        g.drawFittedText(chordTones(*step.chord), group.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }
}

void PerformanceView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    if (duration > 0)
    {
        paintJourney(g, area.removeFromBottom(54));
        area.removeFromBottom(8);
    }
    if (chordsVisible)
        return paintChords(g, area);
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
    auto heading = content.removeFromTop(19.0f);
    g.drawText("NUCLEUS", heading.removeFromLeft(70), juce::Justification::centredLeft);
    if (running)
    {
        constexpr std::array reasons { "Waiting", "Off", "Solo muted", "Density 0", "Energy", "Space", "Evolution",
                                       "Density", "Journey", "Director", "Out of range" };
        const auto& current = orbitals[selected];
        const char* state = (playing & (1u << selected)) ? "Playing" : reasons[static_cast<std::size_t>(current.cue)];
        g.setColour(current.colour);
        g.setFont(12.0f);
        g.drawText(juce::String(state) + controllers, heading, juce::Justification::centredRight);
    }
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
