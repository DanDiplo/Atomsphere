#include "core/MidiFile.h"
#include "core/Journey.h"
#include "core/Foreground.h"
#include "core/MusicalDirector.h"
#include "core/DrumTemplate.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace atomsphere;
constexpr auto foundation = static_cast<std::size_t>(Layer::foundation);
constexpr auto particles = static_cast<std::size_t>(Layer::particles);
constexpr auto motif = static_cast<std::size_t>(Layer::motif);

void check(bool condition, std::string_view message)
{
    if (!condition)
        throw std::runtime_error(std::string(message));
}

int audible(const LayerScore& score, const PerformanceControls& controls)
{
    return static_cast<int>(std::ranges::count_if(score.notes, [&](const auto& note) {
        return performancePitch(note, controls) >= 0;
    }));
}

void checkTracks(const EnsembleScore& score, const Preset& preset, const PerformanceControls& controls)
{
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    for (std::size_t i = 0; i < layerRoutes.size(); ++i)
    {
        const auto& route = layerRoutes[i];
        const auto& track = score.layers[i];
        std::array<bool, 128> held{};
        int tick = 0;
        int voices = 0;
        check(!track.notes.empty(), "A layer had no scheduled notes.");
        for (const auto boundary : track.boundaries)
        {
            check(boundary.tick >= tick && boundary.tick <= score.totalTicks, "Unsorted or invalid score tick.");
            tick = boundary.tick;
            const auto& note = track.notes.at(boundary.note);
            check(note.end > note.start && note.velocity > 0 && note.velocity <= 127, "Invalid note duration or velocity.");
            const auto pitch = performancePitch(note, controls);
            if (pitch < 0)
                continue;
            const bool validPitch = route.layer == Layer::drums
                ? std::ranges::find(drumVoices, pitch, &DrumVoice::pitch) != drumVoices.end() : containsPitch(scale, pitch);
            check(pitch >= route.low && pitch <= route.high && validPitch, "Note out of scale, kit or layer range.");
            check(held[pitch] != boundary.onset, "Same-pitch overlap or orphan note release.");
            held[pitch] = boundary.onset;
            voices += boundary.onset ? 1 : -1;
            check(voices <= route.maxPolyphony, "Layer exceeded its intended polyphony.");
        }
        check(voices == 0, "Layer left a note active at the end of the score.");
    }
}

void checkDrumGrooves()
{
    const auto& preset = ensemblePresets().front();
    constexpr int bars = 16;
    constexpr int totalTicks = bars * ticksPerBar;
    std::vector<std::vector<int>> kickPatterns;
    for (int index = 0; index < drumGrooveCount; ++index)
    {
        const auto groove = static_cast<DrumGroove>(index);
        const auto score = composeDrumGroove(preset, totalTicks, groove);
        check(score.notes == composeDrumGroove(preset, totalTicks, groove).notes, "Drum groove is nondeterministic.");
        std::vector<int> kicks;
        for (const auto& note : score.notes)
            if (note.pitch == drumKick)
                kicks.push_back(note.start);
        check(!kicks.empty() && std::ranges::find(kickPatterns, kicks) == kickPatterns.end(),
              "Two drum grooves have the same kick pattern.");
        if (groove == DrumGroove::fourOnFloor)
        {
            check(kicks.size() == bars * beatsPerBar, "Four on the Floor missed a kick.");
            for (std::size_t beat = 0; beat < kicks.size(); ++beat)
                check(kicks[beat] == static_cast<int>(beat) * ticksPerBeat, "Four on the Floor missed the quarter-note grid.");
        }
        kickPatterns.push_back(std::move(kicks));
    }
}

void checkMelodicStyles()
{
    const auto& preset = ensemblePresets().front();
    auto settings = preset.harmony;
    settings.bars = 40;
    const auto harmony = compose(settings);
    const auto scale = scalePitchClasses(settings.root, settings.scale);
    const auto checkPart = [&](const LayerScore& part) {
        int previousEnd = 0;
        for (const auto& note : part.notes)
        {
            const int pitch = performancePitch(note, { 100, 0, 100 });
            check(note.start >= previousEnd && note.end > note.start && note.end <= harmony.totalTicks,
                  "A named style has overlapping notes or extends beyond its score.");
            check(containsPitch(scale, pitch), "A named style played an out-of-scale pitch.");
            previousEnd = note.end;
        }
    };
    for (int take = 0; take < orbitalVariations; ++take)
    {
        const auto shortPhrase = composeMotifStyle(preset, harmony, MotifStyle::shortPhrases, take);
        const auto longPhrase = composeMotifStyle(preset, harmony, MotifStyle::longPhrases, take);
        const auto dialogue = composeMotifStyle(preset, harmony, MotifStyle::callAndResponse, take);
        for (const auto* part : { &shortPhrase, &longPhrase, &dialogue })
            checkPart(*part);
        check(shortPhrase.notes[2].end < 2 * ticksPerBeat && shortPhrase.notes[3].start >= ticksPerBar,
              "Short phrases filled the bar.");
        check(longPhrase.notes[5].end > 3 * ticksPerBeat && longPhrase.notes[5].start - longPhrase.notes[4].end < 120,
              "Long phrases did not sustain activity through the bar.");
        check(dialogue.notes[3].start - dialogue.notes[2].end >= ticksPerBeat
              && dialogue.notes[3].pitch < dialogue.notes[0].pitch, "Call and response lost its gap or lower answer.");
        check(dialogue.notes == composeMotifStyle(preset, harmony, MotifStyle::callAndResponse, take).notes,
              "The same Motif take did not reproduce its notes.");
        check(dialogue.notes != composeMotifStyle(preset, harmony, MotifStyle::callAndResponse, (take + 1) % orbitalVariations).notes,
              "A new Motif take did not change the phrase.");

        const auto straight = composePulseStyle(preset, harmony, PulseStyle::straight, take);
        const auto triplet = composePulseStyle(preset, harmony, PulseStyle::triplet, take);
        const auto syncopated = composePulseStyle(preset, harmony, PulseStyle::syncopated, take);
        for (const auto* part : { &straight, &triplet, &syncopated })
            checkPart(*part);
        check(std::ranges::all_of(straight.notes, [](auto note) { return note.start % (ticksPerBeat / 2) == 0; }),
              "Straight Pulse left its grid.");
        check(std::ranges::all_of(triplet.notes, [](auto note) { return note.start % (ticksPerBeat / 3) == 0; })
              && std::ranges::any_of(triplet.notes, [](auto note) { return note.start % (ticksPerBeat / 2) != 0; }),
              "Triplet Pulse lost its subdivisions.");
        check(std::ranges::any_of(syncopated.notes, [](auto note) { return note.start % (ticksPerBeat / 2) != 0; }),
              "Syncopated Pulse lost its off-grid accents.");
        check(straight.notes == composePulseStyle(preset, harmony, PulseStyle::straight, take).notes,
              "The same Pulse take did not reproduce its notes.");
        check(triplet.notes != composePulseStyle(preset, harmony, PulseStyle::triplet, (take + 1) % orbitalVariations).notes,
              "A new Pulse take did not change the pattern.");
    }
}

void checkThematicMotif()
{
    const auto& preset = ensemblePresets()[1];
    auto settings = preset.harmony;
    settings.bars = 240;
    const auto harmony = compose(settings);
    const auto scale = scalePitchClasses(settings.root, settings.scale);
    const auto classic = composeEnsemble(preset, harmony, 0).layers[motif];
    const auto thematic = composeThematicMotif(preset, harmony, MotifStyle::classic, 0);
    auto calm = preset;
    calm.harmony.tension = 0;
    const auto settled = composeThematicMotif(calm, harmony, MotifStyle::classic, 0);
    check(std::ranges::none_of(settled.notes, [](const auto& n) { return n.expansionPitch >= 0; }),
          "Zero Tension introduced new passing tones.");
    check(thematic.notes.size() == classic.notes.size(), "Thematic Motif changed the prepared note budget.");
    check(thematic.notes == composeThematicMotif(preset, harmony, MotifStyle::classic, 0).notes,
          "Thematic Motif did not reproduce the same take.");
    check(thematic.notes != composeThematicMotif(preset, harmony, MotifStyle::classic, 1).notes,
          "Regeneration did not change the thematic take.");
    const auto classicStarts = [&](int tick) {
        return std::ranges::any_of(classic.notes, [tick](const auto& note) { return motifPhraseStart(note) == tick; });
    };
    const auto echo = std::ranges::find_if(thematic.notes, [&](const auto& note) { return !classicStarts(note.phraseStart); });
    check(echo != thematic.notes.end() && std::next(echo) != thematic.notes.end(), "Missing thematic echo.");
    const auto& echoEnding = *std::next(echo);
    check(echoEnding.phraseStart == echo->phraseStart && echoEnding.end - echoEnding.start > echo->end - echo->start
          && echoEnding.end <= echo->phraseStart + ticksPerBar, "A thematic echo must linger on its last note within the bar.");
    check(std::ranges::any_of(thematic.notes, [&](const auto& note) {
        const auto original = std::ranges::lower_bound(classic.notes, note.start, {}, &PerformanceNote::start);
        return original != classic.notes.end() && original->start == note.start && original->end < note.end
            && note.end <= note.phraseStart + ticksPerBar;
    }), "No full thematic phrase ended with an extended note.");
    for (std::size_t style = 0; style < motifStyleNames.size(); ++style)
        for (int take = 0; take < orbitalVariations; ++take)
        {
            const auto part = composeThematicMotif(preset, harmony, static_cast<MotifStyle>(style), take);
            int previousEnd = 0;
            for (const auto& note : part.notes)
            {
                check(note.start >= previousEnd && note.end > note.start && note.end <= harmony.totalTicks,
                      "Thematic Motif overlaps a note or leaves the score.");
                check(note.phraseStart >= 0 && note.phraseStart <= note.start && containsPitch(scale, note.pitch)
                      && containsPitch(scale, performancePitch(note, { 100, 0, 100 })), "Invalid thematic note or phrase anchor.");
                if (note.end > note.phraseStart + ticksPerBar)
                {
                    const int nextBar = note.phraseStart / ticksPerBar + 1;
                    const auto next = std::ranges::lower_bound(harmony.chords, nextBar, {}, &ChordSpan::startBar);
                    check(next != harmony.chords.end() && next->startBar == nextBar
                          && containsPitch(next->chord.pitchClasses, note.pitch)
                          && containsPitch(std::prev(next)->chord.pitchClasses, note.pitch),
                          "A held thematic note was not common to both chords.");
                }
                previousEnd = note.end;
            }
        }
}

void checkParticleReplies()
{
    const auto& preset = ensemblePresets()[1];
    auto settings = preset.harmony;
    settings.bars = 240;
    const auto harmony = compose(settings);
    auto score = composeEnsemble(preset, harmony, 0);
    score.layers[motif] = composeThematicMotif(preset, harmony, MotifStyle::classic, 0);
    const PerformanceControls controls { 71, 45, 45 };
    const EnsembleExport baseline { .journey = true };
    const EnsembleExport withReplies { .journey = true, .particleReplies = true };
    const auto ordinary = renderEnsembleLayer(score, Layer::particles, controls, 64, baseline);
    const auto answered = renderEnsembleLayer(score, Layer::particles, controls, 64, withReplies);
    check(answered != ordinary && answered.size() == ordinary.size(), "Replies must repurpose existing Particle notes.");
    const auto audibleMotif = renderEnsembleLayer(score, Layer::motif, controls, 64, baseline);
    int previousReply = -8 * ticksPerBar;
    for (std::size_t i = 0; i < answered.size(); ++i)
    {
        const auto& event = answered[i];
        check(event.tick == ordinary[i].tick && (event.velocity > 0) == (ordinary[i].velocity > 0),
              "A Particle reply changed the attack or release timing.");
        if (event == ordinary[i] || event.velocity == 0)
            continue;
        const auto ending = std::ranges::lower_bound(audibleMotif, event.tick, {}, &MidiEvent::tick);
        check(ending != audibleMotif.begin(), "Particles replied before Motif played.");
        const auto& lead = *std::prev(ending);
        check(lead.velocity == 0 && event.pitch == lead.pitch + 12 && event.velocity < ordinary[i].velocity
              && event.tick - lead.tick >= ticksPerBeat / 2 && event.tick - lead.tick <= 4 * ticksPerBeat
              && event.tick - previousReply >= 8 * ticksPerBar, "A Particle reply broke the phrase or spacing rules.");
        previousReply = event.tick;
    }
    check(renderEnsembleLayer(score, Layer::motif, controls, 64, withReplies) == audibleMotif, "Replies modified Motif.");
    const PerformanceControls highSpace { 71, 75, 45 };
    check(renderEnsembleLayer(score, Layer::particles, highSpace, 64, withReplies)
          == renderEnsembleLayer(score, Layer::particles, highSpace, 64, baseline), "Replies leaked through high Space.");
    score.layers[motif] = {};
    const auto solo = renderEnsembleLayer(score, Layer::particles, controls, 64, baseline);
    check(renderEnsembleLayer(score, Layer::particles, controls, 64, withReplies) == solo, "Particles replied to an absent Motif.");
    check(solo.size() == ordinary.size(), "Coordination changed the number of Particle notes.");
    for (std::size_t i = 0; i < solo.size(); ++i)
        check(solo[i].tick == ordinary[i].tick && solo[i].pitch == ordinary[i].pitch && solo[i].velocity >= ordinary[i].velocity,
              "Coordination changed Particle timing, pitch or raised the accompaniment.");
}

void checkForeground()
{
    PerformanceNote lead { 480, 840, 74, 55, 40, 70 };
    lead.recallPitch = PerformanceNote::recallRest;
    const auto track = indexNotes({ lead });
    std::array parts { PartView { Layer::motif, &track }, PartView {} };
    const auto trim = [&](Layer type, int tick, PerformanceControls controls = {}, JourneyBlock clock = {}) {
        return foregroundTrim(parts, type, tick, 76, 60, controls, clock);
    };
    const int near = trim(Layer::particles, 480);
    check(foregroundTrim(parts, Layer::particles, 480, 76, 12, {}, {}) == 4,
          "A quiet supporting note lost more than a third of its velocity.");
    check(near > 0 && trim(Layer::ethereal, 120) > 0 && trim(Layer::particles, 120) == 0
          && trim(Layer::particles, 840) == 0 && trim(Layer::bass, 480) == 0,
          "Foreground masking escaped its instrument or timing window.");
    check(trim(Layer::particles, 480, { 39, 25, 50 }) == 0 && trim(Layer::particles, 480, { 55, 71, 50 }) == 0,
          "An inaudible Motif reduced Particle velocity.");
    parts[1] = parts[0];
    check(trim(Layer::particles, 480) == near, "Multiple Motifs compounded the reduction.");
    parts[1].density = 0;
    parts[0].octave = -1;
    check(trim(Layer::particles, 480) < near, "The actual Motif register did not affect spacing.");
    parts[0].density = 0;
    check(trim(Layer::particles, 480) == 0, "A silent slot occupied the foreground.");
    parts[0].density = 100;
    const JourneyBlock clock { 76, 100, 1.0 / ticksPerBeat, 84291 };
    check(trim(Layer::particles, 480, {}, clock) == 0, "A Journey rest occupied the foreground.");
    parts[0].locked = true;
    check(trim(Layer::particles, 480, {}, clock) > 0, "A locked Motif lost its foreground.");
}

void checkMusicalDirector()
{
    constexpr int entry = 8 * ticksPerBar;
    const auto theme = indexNotes({ { entry, entry + 100, 67, 55, 40 }, { entry + 240, entry + 400, 71, 51, 40 },
                                    { entry + 960, entry + 1200, 69, 50, 40 } });
    const auto pulse = indexNotes({ { 0, 80, 55, 40 }, { ticksPerBar, ticksPerBar + 80, 55, 40 },
                                    { entry - 120, entry - 60, 55, 40 } });
    const auto reply = indexNotes({ { entry + ticksPerBar, entry + ticksPerBar + 120, 86, 44 } });
    const auto sustain = indexNotes({ { 10 * ticksPerBar, 12 * ticksPerBar, 88, 42 } });
    MusicalDirector setup;
    setup.parts[0] = { Layer::pulse, &pulse };
    setup.parts[2] = { Layer::particles, &reply };
    setup.parts[5] = { Layer::ethereal, &sustain };
    setup.parts[7] = { Layer::motif, &theme };
    auto director = setup;
    const auto first = director.at(0, {}, {});
    const auto second = director.at(ticksPerBar, {}, {});
    check(first.focus == Focus::pulse && second.focus == Focus::pulse && first.lift < second.lift,
          "Pulse did not build across a melodic gap.");
    const auto breath = director.at(entry - 120, {}, {});
    const auto statement = director.at(entry, {}, {});
    check(breath.focus == Focus::breath && statement.focus == Focus::motif && statement.returning,
          "The Director missed a return across an eight-bar boundary.");
    check(director.at(entry + ticksPerBar, {}, {}).focus == Focus::particles
          && director.at(entry + 2 * ticksPerBar, {}, {}).focus == Focus::ethereal, "Missing melodic handoff.");
    check(director.at(entry - 120, {}, {}) == breath && director.at(entry, {}, {}) == statement,
          "Seeking changed the arrangement.");
    auto detail = pulse.notes.back();
    check(breath.velocity(Layer::pulse, detail, 40) == 0 && breath.velocity(Layer::particles, detail, 40, true) == 40
          && breath.velocity(Layer::bass, detail, 40) == 40 && breath.velocity(Layer::drums, detail, 40) == 40,
          "A breath must keep explicit replies and rhythm anchors.");
    detail.role = PerformanceNote::Role::fill;
    check(breath.velocity(Layer::drums, detail, 40) == 0, "A fill masked the returning melody.");
    detail.importedDrumHit = true;
    check(breath.velocity(Layer::drums, detail, 40) == 40, "The Director edited an imported hit.");
    auto muted = setup;
    muted.parts[7].density = 0;
    auto quiet = setup;
    auto opening = setup;
    const JourneyBlock clock { 30.0, 900.0, 1.0 / 512, 84291 };
    check(muted.at(entry - 120, {}, {}).focus == Focus::pulse
          && quiet.at(entry - 120, { 30, 25, 50 }, {}).focus == Focus::pulse
          && opening.at(entry, {}, clock).focus != Focus::motif, "A filtered phrase took the lead.");
    auto locked = setup;
    locked.parts[7].locked = true;
    check(locked.at(entry, {}, clock).focus == Focus::motif, "The Director ignored an audible locked phrase.");
    MusicalDirector solo;
    solo.parts[7] = setup.parts[7];
    check(solo.at(entry, {}, {}) == Direction{}, "The Director altered a solo performance.");

    const auto score = composeEnsemble(ensemblePresets()[1], 240);
    const EnsembleExport off { .includeRhythm = true, .journey = true, .particleReplies = true };
    auto on = off;
    on.director = true;
    const auto midi = encodeEnsembleMidi(score, {}, 64, on);
    check(midi != encodeEnsembleMidi(score, {}, 64, off) && midi == encodeEnsembleMidi(score, {}, 64, on),
          "The Director had no effect or changed on replay.");
    for (const auto layer : { Layer::foundation, Layer::drone })
        check(renderEnsembleLayer(score, layer, {}, 64, on) == renderEnsembleLayer(score, layer, {}, 64, off),
              "The Director changed the sustained bed.");
}

void checkRememberedReturns()
{
    const PerformanceControls controls { 67, 30, 70 };
    int statements = 0, cases = 0, fragments = 0;
    for (auto preset : ensemblePresets())
    {
        preset.harmony.harmonicArc = true;
        preset.harmony.bars = 240;
        const auto harmony = compose(preset.harmony);
        auto score = composeEnsemble(preset, harmony, 0);
        for (std::size_t style = 0; style < motifStyleNames.size(); ++style)
        for (int take = 0; take < orbitalVariations; ++take)
        {
            auto& track = score.layers[motif];
            track = composeThematicMotif(preset, harmony, static_cast<MotifStyle>(style), take);
            const auto& cue = track.reprise;
            if (!cue.end)
                continue;
            check(cue.first + 3 <= cue.end && cue.end <= track.notes.size(), "Invalid return span.");
            const auto firstTick = track.notes[cue.first].start;
            check(firstTick >= 156 * ticksPerBar && firstTick < 160 * ticksPerBar, "Late or premature return.");
            for (std::size_t s = 0; s < journeyShapeNames.size(); ++s)
            {
                const auto shape = static_cast<JourneyShape>(s);
                const auto seed = 84291u + 7919u * static_cast<unsigned>(cases++);
                const JourneyBlock clock { 0, 900, 900.0 / score.totalTicks, seed, shape };
                PartView lead { Layer::motif, &track, 100, 0, false, true };
                const auto events = renderEnsembleLayer(score, Layer::motif, controls, 64,
                    { .journey = true, .journeySeed = seed, .director = true, .shape = shape });
                MotifMemory heard;
                auto note = track.notes.begin();
                for (const auto& event : events)
                {
                    if (event.tick >= firstTick || heard.count == 3)
                        break;
                    if (!event.velocity)
                        continue;
                    while (note != track.notes.end() && note->start < event.tick)
                        ++note;
                    check(note != track.notes.end() && note->start == event.tick, "Unprepared Motif attack.");
                    heard.hear(*note, event.pitch);
                }
                if (heard.count != 3)
                {
                    check(lead.recalled(motif, cue.first, controls, clock) == -1, "Invented an unheard statement.");
                    continue;
                }
                ++statements;
                const auto& fragment = track.fragment;
                if (fragment.end && lead.recalled(motif, fragment.first, controls, clock) >= 0)
                {
                    const auto& first = track.notes[fragment.first];
                    const auto anchor = motifPhraseStart(first);
                    const auto gate = journeyNote(Layer::motif, motif, seed, performanceKey(Layer::motif, first, fragment.first),
                                                  double(anchor) / score.totalTicks, false, shape);
                    for (auto i = fragment.first; i < fragment.end; ++i)
                    {
                        const auto attack = std::ranges::find_if(events, [&](const auto& e) {
                            return e.velocity && e.tick == track.notes[i].start;
                        });
                        check(gate.play == (attack != events.end()), "Midpoint quote changed the phrase rhythm.");
                        if (gate.play)
                            check(attack->pitch == fragment.pitch(i, heard.pitches), "Midpoint quote lost the opening contour.");
                    }
                    fragments += gate.play;
                }
                for (auto i = cue.first; i < cue.end; ++i)
                {
                    const auto expected = cue.pitch(i, heard.pitches);
                    check(lead.recalled(motif, i, controls, clock) == expected, "Seek changed the remembered contour.");
                    const auto attack = std::ranges::find_if(events, [&](const auto& e) {
                        return e.velocity && e.tick == track.notes[i].start;
                    });
                    check(expected < 0 ? attack == events.end() : attack != events.end() && attack->pitch == expected,
                          "Resolution did not play the remembered three-note statement.");
                    if (i == cue.first || i == cue.end - 1)
                        check(containsPitch(cue.chord, expected), "A remembered phrase missed its chord.");
                }
                lead.reconstruct = false;
                check(lead.recalled(motif, cue.first, controls, clock) == -1, "Live playback inferred a muted statement.");
                lead.memory = heard;
                lead.locked = true;
                check(lead.recalled(motif, cue.first, controls, clock) == -1, "Lock did not protect the Motif.");
                lead.locked = false;
                lead.density = 0;
                check(lead.recalled(motif, cue.first, controls, clock) == -1, "Remembered a silent slot.");
            }
        }
    }
    check(cases >= 400 && statements > cases * 9 / 10, "Too few audible returns across palettes and Journey shapes.");
    check(fragments > 20 && fragments < statements, "Expansion fragments became absent or ubiquitous.");
}

void checkThematicResolution()
{
    int recalled = 0, intact = 0, answers = 0, approaches = 0, contrasts = 0;
    for (const auto& preset : ensemblePresets())
    {
        auto settings = preset.harmony;
        settings.bars = 240;
        const auto harmony = compose(settings);
        const auto scale = scalePitchClasses(settings.root, settings.scale);
        auto score = composeEnsemble(preset, harmony, 0);
        for (std::size_t style = 0; style < motifStyleNames.size(); ++style)
        {
            const auto type = static_cast<MotifStyle>(style);
            auto& part = score.layers[motif];
            part = composeThematicMotif(preset, harmony, type, 0);
            const auto& notes = part.notes;
            const PerformanceControls controls { 100, 0, 100 };
            const auto events = renderEnsembleLayer(score, Layer::motif, controls, 64, { .journey = true });
            std::size_t event = 0;
            int lastContrast = -24;
            for (std::size_t first = 0; first < notes.size();)
            {
                const int anchor = notes[first].phraseStart;
                auto next = first + 1;
                while (next < notes.size() && notes[next].phraseStart == anchor)
                    ++next;
                const auto size = next - first;
                if (type == MotifStyle::callAndResponse)
                {
                    check(size == 3 || size == 6, "A split left an incomplete call or answer.");
                    if (size == 3 && first % 6 == 0)
                    {
                        check(first + 5 < notes.size() && notes[first + 5].phraseStart == notes[next].phraseStart
                              && notes[next].pitch < notes[first].pitch, "A call lost its lower three-note answer.");
                        ++answers;
                    }
                }
                const auto progress = static_cast<double>(anchor) / harmony.totalTicks;
                const auto key = static_cast<unsigned>(anchor / ticksPerBar);
                const auto gate = journeyNote(Layer::motif, motif, 84291, key, progress, false);
                const bool recall = progress >= 0.65 && notes[first].recallPitch >= 0;
                if (notes[first].recallPitch >= 0 && (notes[first + 1].recallPitch - notes[first].recallPitch)
                    * (notes[1].pitch - notes[0].pitch) < 0)
                {
                    const int bar = anchor / ticksPerBar;
                    check(bar >= 24 && bar - lastContrast >= 24, "The contrasting turn returned too soon.");
                    lastContrast = bar;
                    contrasts += recall && gate.play;
                }
                if (gate.play && progress >= 0.65 && size >= 4)
                    recall ? ++recalled : ++intact;
                for (auto i = first; i < next; ++i)
                {
                    const auto& note = notes[i];
                    const auto locked = journeyPerformanceNote(Layer::motif, note, motif, 84291, key, 0.75, true);
                    check(locked.play && locked.pitchOverride < 0, "Journey altered a locked Motif.");
                    if (!gate.play || (recall && i >= first + 2 && i + 1 < next))
                        continue;
                    int pitch = recall ? note.recallPitch : performancePitch(note, controls);
                    if (journeyPhase(progress) == JourneyPhase::expansion && note.expansionPitch >= 0)
                    {
                        const auto chord = std::prev(std::ranges::upper_bound(harmony.chords, static_cast<int>(key),
                                                                             {}, &ChordSpan::startBar));
                        pitch = note.expansionPitch;
                        check(i + 2 == next && !containsPitch(chord->chord.pitchClasses, pitch)
                              && std::abs(pitch - notes[i + 1].pitch) <= 2, "Unresolved Expansion colour.");
                        ++approaches;
                    }
                    check(pitch >= layerRoutes[motif].low && pitch <= layerRoutes[motif].high && containsPitch(scale, pitch),
                          "Journey recall left the Motif register or scale.");
                    if (size >= 3 && i + 1 == next)
                        for (int bar = note.start / ticksPerBar; bar <= (note.end - 1) / ticksPerBar; ++bar)
                        {
                            const auto chord = std::prev(std::ranges::upper_bound(harmony.chords, bar, {}, &ChordSpan::startBar));
                            check(containsPitch(chord->chord.pitchClasses, pitch), "A cadence left its supporting chord.");
                        }
                    check(event + 1 < events.size() && events[event].tick == note.start && events[event].pitch == pitch
                          && events[event].velocity > 0 && events[event + 1] == MidiEvent { note.end, pitch, 0 },
                          "Journey broke a phrase gate or released the wrong pitch.");
                    event += 2;
                }
                first = next;
            }
            check(event == events.size(), "Extra notes in Journey recall.");
        }
    }
    check(recalled && intact && answers, "Expected recalls, complete statements and delayed answers.");
    check(approaches && contrasts, "Journey lacked harmonic approaches or contrasting returns.");
}

void checkHiHatPulse()
{
    const auto& preset = ensemblePresets().front();
    constexpr int bars = 33;
    struct HatCase { DrumGroove groove; int hitsPerBar, spacing, swing, first; };
    for (const auto [groove, hitsPerBar, spacing, swing, first] : {
             HatCase { DrumGroove::dubAmbient, 4, 480, 10, 240 },
             HatCase { DrumGroove::afterHours, 8, 240, 26, 0 },
             HatCase { DrumGroove::brokenBeat, 16, 120, 0, 0 } })
    {
        const auto score = composeDrumGroove(preset, bars * ticksPerBar, groove);
        std::array<int, bars> hits{}, quarters{}, eighths{}, opens{};
        int previousEnd = 0;
        int quietestOpen = 127, loudestClosed = 0;
        for (const auto& note : score.notes)
        {
            if (note.pitch != drumHat && note.pitch != 44 && note.pitch != 46)
                continue;
            const int bar = note.start / ticksPerBar;
            const int gridTick = first + hits[bar] * (bar == 31 ? ticksPerBar / 2 : spacing);
            const int offset = gridTick % ticksPerBeat == ticksPerBeat / 2 ? swing : 0;
            check(std::abs(note.start % ticksPerBar - gridTick - offset) <= 10, "A hi-hat hit fell outside its pocket.");
            check(note.start >= previousEnd && note.end > note.start, "Hi-hat voices overlapped or played a zero-length note.");
            check(performancePitch(note, {}) >= 0, "A normal hat pulse was gated out at default controls.");
            previousEnd = note.end;
            ++hits[bar];
            quarters[bar] += note.minimumDensity <= 45;
            eighths[bar] += note.minimumDensity <= 70;
            opens[bar] += note.pitch == 46;
            if (note.pitch == 46)
                quietestOpen = std::min(quietestOpen, note.velocity);
            else
                loudestClosed = std::max(loudestClosed, note.velocity);
        }
        check(quietestOpen > loudestClosed, "Open hi-hats lost their accent.");
        for (int bar = 0; bar < bars; ++bar)
        {
            if (bar == 31)
                check(hits[bar] == 2 && opens[bar] == 0, "The breakdown lost its quiet half-bar pulse.");
            else
                check(hits[bar] == hitsPerBar && quarters[bar] == 4 && eighths[bar] == std::min(8, hitsPerBar)
                      && opens[bar] == 1, "Hi-hat accents or density broke the subdivision.");
        }
    }
}

void checkDrumContinuity()
{
    constexpr int bars = 100;
    constexpr auto slot = static_cast<std::size_t>(Layer::drums);
    const auto& preset = ensemblePresets().front();
    const PerformanceControls thin { 8, 95, 70 };
    for (int i = 0; i < drumGrooveCount; ++i)
    {
        const auto groove = static_cast<DrumGroove>(i);
        EnsembleScore score { bars * ticksPerBar, {}, {} };
        auto& kit = score.layers[slot];
        kit = composeDrumGroove(preset, score.totalTicks, groove);
        std::array<int, bars> ticks{}, crashes{};
        for (const auto& note : kit.notes)
        {
            const int bar = note.start / ticksPerBar;
            if (note.timekeeper)
            {
                check(performancePitch(note, thin) == drumHat && performanceVelocity(note, Layer::drums, thin) <= 32,
                      "An exposed timekeeping hit should be a soft closed hat.");
                check(passesDensity(0, slot, 1, note.minimumDensity) && !passesDensity(0, slot, 0, note.minimumDensity),
                      "The pulse should follow Density down to silence.");
                ++ticks[bar];
            }
            if (note.pitch == drumCrash || (note.pitch == 51 && note.start % ticksPerBar == 0))
            {
                check(note.start % ticksPerBar == 0 && bar > 0 && bar % 32 == (note.pitch == drumCrash ? 0 : 16)
                      && performancePitch(note, thin) < 0 && performancePitch(note, { 80, 25, 0 }) < 0,
                      "A cymbal accent crowded the phrase or ignored the controls.");
                crashes[bar] += note.pitch == drumCrash;
            }
        }
        std::array<int, bars> journeyHats{};
        for (const auto& event : renderEnsembleLayer(score, Layer::drums, thin, 64, { true, true }))
            if (event.velocity && event.pitch == drumHat)
                ++journeyHats[event.tick / ticksPerBar];
        for (int bar = 0; bar < bars; ++bar)
        {
            check(ticks[bar] == 2 && journeyHats[bar] == (bar >= 15 && bar < 90 ? 2 : 0),
                  "Journey lost the pulse or played through its silent edges.");
            check(crashes[bar] == (bar > 0 && bar % 32 == 0 ? 1 : 0), "Expected one crash after each breakdown.");
        }
    }
}

void checkDrumPhrasing()
{
    using Role = PerformanceNote::Role;
    const auto& preset = ensemblePresets().front();
    const auto score = composeDrumGroove(preset, 32 * ticksPerBar, DrumGroove::afterHours);
    const auto& notes = score.notes;
    int pickups = 0, simpleEndings = 0, expandedEndings = 0;
    for (const auto& note : notes)
    {
        const int bar = note.start / ticksPerBar;
        if (note.role == Role::colour && note.pitch == 38)
        {
            const auto accent = std::ranges::find_if(notes, [&](const auto& hit) {
                return hit.pitch == 38 && hit.role == Role::figure && hit.start == bar * ticksPerBar + 3 * ticksPerBeat + 16;
            });
            check(bar % 2 == 1 && accent != notes.end() && accent->start - note.start > 0
                  && accent->start - note.start < ticksPerBeat / 2 && accent->velocity > note.velocity + 25,
                  "A ghost note lost its relationship to the following backbeat.");
            const PerformanceControls highEnergy { 95, 25, 50 };
            const int ghostLift = performanceVelocity(note, Layer::drums, highEnergy) - note.velocity;
            const int backbeatLift = performanceVelocity(*accent, Layer::drums, highEnergy) - accent->velocity;
            check(ghostLift > 0 && backbeatLift > ghostLift, "Energy did not preserve the touch of the ghost note.");
            ++pickups;
        }
        if (note.role == Role::fill)
        {
            check(bar % 8 == 7 && bar != 31, "A fill spilled out of a phrase ending or into the breakdown.");
            simpleEndings += performancePitch(note, {}) >= 0;
            expandedEndings += performancePitch(note, { 55, 25, 70 }) >= 0;
        }
    }
    check(pickups == 12 && simpleEndings == 3 && expandedEndings == 6,
          "Phrase development lost its ghost notes or restrained fill progression.");
}

void checkMotifAndParticles(const EnsembleScore& score)
{
    const auto& phrases = score.layers[motif].notes;
    check(phrases.size() % 4 == 0 && phrases.size() >= 16, "The motif did not recur.");
    int mutated = 0;
    for (std::size_t i = 0; i < phrases.size(); i += 4)
    {
        const auto start = phrases[i].start;
        check(phrases[i + 3].start - start == 1200, "Motif lost its outer rhythm.");
        check(std::abs(phrases[i + 1].start - start - 360) <= 45
           && std::abs(phrases[i + 2].start - start - 720) <= 45, "Motif variation abandoned the original rhythm.");
        for (auto note = i; note < i + 4; ++note)
            mutated += phrases[note].evolvedPitch >= 0 && phrases[note].evolvedPitch != phrases[note].pitch;
        if (i > 0)
        {
            const auto gap = (start / ticksPerBar) - (phrases[i - 4].start / ticksPerBar);
            check(gap >= 4 && gap <= 12, "Motif did not recur at the intended spacing.");
        }
    }
    check(mutated > 0, "Motif Evolution never changed a pitch.");

    const auto& decorations = score.layers[particles].notes;
    int chordTones = 0;
    int pairs = 0, wide = 0;
    int lastPitch = -1;
    int previous = -ticksPerBeat;
    for (const auto& note : decorations)
    {
        const auto chord = std::prev(std::ranges::upper_bound(score.chords, note.start / ticksPerBar, {}, &ChordSpan::startBar));
        chordTones += containsPitch(chord->chord.pitchClasses, note.pitch);
        if (lastPitch >= 0 && note.start - previous <= 2 * ticksPerBeat)
        {
            ++pairs;
            wide += std::abs(note.pitch - lastPitch) >= 12;
            check(note.pitch != lastPitch, "A paired Particle repeated the same pitch.");
        }
        lastPitch = note.pitch;
        check(note.start - previous >= 150, "Particles were too close together.");
        const auto nearby = std::ranges::lower_bound(phrases, note.start - 120, {}, &PerformanceNote::start);
        check(nearby == phrases.end() || nearby->start > note.start + 120, "A Particle stepped on a motif onset.");
        previous = note.start;
    }
    check(chordTones * 2 > static_cast<int>(decorations.size()), "Particles did not favour the current chord.");
    check(wide > 0 && wide * 4 < pairs, "Close Particle gestures lost their balance of local motion and leaps.");

}

void checkSpin()
{
    constexpr std::array lengths { 5, 3, 7 };
    for (auto preset : ensemblePresets())
    {
        preset.harmony.bars = 32;
        const auto harmony = compose(preset.harmony);
        const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
        for (int take = 0; take < orbitalVariations; ++take)
            for (std::size_t grid = 0; grid < pulseStyleNames.size(); ++grid)
            {
                const auto score = composeSpin(preset, harmony, static_cast<PulseStyle>(grid), take);
                const auto& notes = score.notes;
                check(!notes.empty() && notes.front().start == 0, "Missing Spin entrance.");
                int end = 0;
                for (std::size_t i = 0; i < notes.size(); ++i)
                {
                    const auto& n = notes[i];
                    const auto& first = notes[i % lengths[take]];
                    check(n.pitch == first.pitch && n.minimumDensity == first.minimumDensity
                          && n.velocity == first.velocity, "Spin reset at a bar or chord change.");
                    check(n.start >= end && n.end > n.start && n.end <= harmony.totalTicks,
                          "Spin note overlaps or exceeds the score.");
                    end = n.end;
                    for (const int evolution : { 0, 100 })
                    {
                        const int pitch = performancePitch(n, { 100, 0, evolution });
                        check(pitch >= 48 && pitch <= 67 && containsPitch(scale, pitch), "Spin left its register or scale.");
                    }
                    check(journeyPerformanceNote(Layer::pulse, n, 4, 17, static_cast<unsigned>(i), 0.35, false).play
                          == (n.minimumDensity <= 66), "Journey punched a random hole in Spin.");
                }
                check(end > harmony.totalTicks - ticksPerBar, "Spin stopped early.");
            }
    }
}

void checkSteadyGroove()
{
    auto preset = ensemblePresets().front();
    preset.harmony.bars = 256;
    const auto harmony = compose(preset.harmony);
    using Role = PerformanceNote::Role;
    std::vector<int> breaths;
    for (int style = 0; style < bassStyleCount; ++style)
    {
        const auto bass = composeBassStyle(preset, harmony, static_cast<BassStyle>(style), true);
        std::vector<int> holds;
        int lastEnd = -1, joins = 0, anchors = 0;
        std::array<bool, 101> levels{};
        for (const auto& note : bass.notes)
        {
            check(note.start >= lastEnd && note.end > note.start, "Steady bass overlaps or has an empty gate.");
            if (note.start == lastEnd && note.role == Role::figure)
                ++joins;
            lastEnd = note.end;
            if (note.role == Role::anchor)
            {
                ++anchors;
                check(note.minimumDensity == 1, "Bass anchor can drop out.");
                if (note.end - note.start > ticksPerBar - (style >= legacyBassStyleCount ? ticksPerBeat / 2 : 0) - 10)
                    holds.push_back(note.start / ticksPerBar);
            }
            if (note.role == Role::figure)
            {
                const int level = note.minimumDensity;
                check(level > 1 && level <= 86 && !passesDensity(42, 6, level - 1, level)
                      && passesDensity(42, 6, level, level), "Unexpected figure threshold.");
                levels[level] = true;
                check(densityAttack(80, level, level) == 40 && densityAttack(80, level + 7, level) == 60
                      && densityAttack(80, level + 14, level) == 80, "Density did not ease the figure in.");
            }
        }
        check(std::ranges::count(levels, true) >= 2, "Bass figures all enter together.");
        check(anchors == 256 && (style >= legacyBassStyleCount ? joins == 0 : joins > 0 && joins <= 64),
              "Unexpected bass anchor count or articulation.");
        check(holds.size() == 2 && holds[0] < 128 && holds[1] >= 128, "Unexpected breakdown rate.");
        if (style == 0)
            breaths = holds;
        check(holds == breaths, "Bass styles disagree on breakdowns.");
    }
    for (int style = 0; style < drumGrooveCount; ++style)
    {
        const auto drums = composeDrumGroove(preset, harmony, static_cast<DrumGroove>(style), true);
        std::vector<int> returns;
        for (const auto& note : drums.notes)
        {
            if (note.role == Role::anchor)
                check(note.minimumDensity == 1, "Kick can drop out at reduced density.");
            if (note.pitch == drumCrash)
                returns.push_back(note.start / ticksPerBar - 1);
        }
        if (breaths.back() == 255)
            returns.push_back(255);
        check(returns == breaths, "Drums and bass disagree on returns.");
    }
}

void checkRhythmPresets()
{
    auto preset = ensemblePresets().front();
    preset.harmony.chordBars = 4;
    constexpr int bars = 80;
    constexpr auto bassType = static_cast<std::size_t>(Layer::bass);
    constexpr auto drumsType = static_cast<std::size_t>(Layer::drums);
    const PerformanceControls controls { 75, 25, 70 };
    preset.harmony.bars = bars;
    const auto harmony = compose(preset.harmony);
    for (const auto& rhythm : rhythmPresets)
    {
        auto score = composeEnsemble(preset, harmony, 0);
        score.layers[bassType] = composeBassStyle(preset, harmony, rhythm.bass);
        const auto& line = score.layers[bassType].notes;
        check(line == composeBassStyle(preset, harmony, rhythm.bass).notes, "Bass style was not repeatable.");
        if (rhythm.bass == BassStyle::dubBounce || rhythm.bass == BassStyle::ambientFlow)
        {
            const auto attack = [&](int bar, int step) {
                const int grid = bar * ticksPerBar + step * ticksPerBeat / 4;
                return std::ranges::any_of(line, [grid](const auto& note) { return std::abs(note.start - grid) <= 12; });
            };
            if (rhythm.bass == BassStyle::dubBounce)
                check(attack(0, 11) && !attack(1, 11) && attack(1, 10) && !attack(0, 8),
                      "Dub Bounce lost its late kick or crowded the side stick.");
            else
                check(attack(0, 6) && attack(0, 12) && attack(1, 5) && attack(1, 10),
                      "Ambient Flow lost its rolling figure or answer.");
            check(std::ranges::count_if(line, [](const auto& n) { return n.start / ticksPerBar == 31; }) == 1,
                  "The bass played through the drum breakdown.");
        }
        score.layers[drumsType] = composeDrumGroove(preset, harmony, rhythm.drums);
        checkTracks(score, preset, controls);
        const auto bass = renderEnsembleLayer(score, Layer::bass, controls, 64);
        const auto drums = renderEnsembleLayer(score, Layer::drums, controls, 64);
        std::vector<int> bassTimes, kicks;
        std::array<bool, 128> pitches{}, voices{};
        int pickups = 0;
        for (const auto& note : bass)
        {
            if (note.velocity == 0)
                continue;
            bassTimes.push_back(note.tick);
            pitches[note.pitch] = true;
            const int bar = note.tick / ticksPerBar;
            const auto current = std::prev(std::ranges::upper_bound(score.chords, bar, {}, &ChordSpan::startBar));
            const auto next = std::next(current);
            if (next != score.chords.end() && next->startBar == bar + 1 && next->chord.root != current->chord.root
                && note.tick % ticksPerBar >= 1600 && note.pitch % 12 == next->chord.root)
                ++pickups;
        }
        for (const auto& note : drums)
            if (note.velocity > 0)
            {
                voices[note.pitch] = true;
                if (note.pitch == drumKick)
                    kicks.push_back(note.tick);
            }
        const auto together = std::ranges::count_if(bassTimes, [&](int tick) { return std::ranges::binary_search(kicks, tick); });
        if (rhythm.bass == BassStyle::offbeat || rhythm.bass == BassStyle::rolling)
        {
            const bool rolling = rhythm.bass == BassStyle::rolling;
            check(together == 0 && kicks.size() == bars * beatsPerBar, "Bass landed on the four-to-the-floor kick.");
            for (int bar = 0; bar < bars; ++bar)
            {
                const int count = bar % 32 == 31 ? 1 : rolling ? 12 : 4;
                check(std::ranges::count_if(bassTimes, [bar](int tick) { return tick / ticksPerBar == bar; }) == count,
                      "Unexpected gap or extra pickup in beat bass.");
            }
            for (const auto& n : line)
            {
                const int offset = n.start % ticksPerBeat;
                check((offset == 240 || (rolling && (offset == 120 || offset == 360)))
                      && n.end < n.start - offset + ticksPerBeat, "Bass left its subdivision or crossed the kick.");
                const int bar = n.start / ticksPerBar;
                const auto chord = std::prev(std::ranges::upper_bound(score.chords, bar, {}, &ChordSpan::startBar));
                check(n.pitch % 12 == (rolling ? preset.harmony.root : chord->chord.root), "Wrong bass root.");
                check((performancePitch(n, { 0, 100, 0 }) >= 0) == (offset == 240), "Sparse controls lost the offbeat.");
            }
            continue;
        }
        check(together > 0 && together < std::ssize(kicks) && together < std::ssize(bassTimes),
              "Rhythm preset needs both shared attacks and independent Bass and kick notes.");
        check(std::ranges::count(pitches, true) > 3 && std::ranges::count(voices, true) >= 5,
              "Rhythm preset did not use its pitch and kit vocabulary.");
        if (rhythm.bass == BassStyle::progressive || rhythm.bass == BassStyle::ambientFlow)
        {
            check(pickups > 0, "The bass did not anticipate harmony changes.");
            const EnsembleExport journey { true, true };
            const auto midi = encodeEnsembleMidi(score, controls, 64, journey);
            check(midi.at(11) == 9 && midi == encodeEnsembleMidi(score, controls, 64, journey),
                  "Expected repeatable Journey MIDI including both rhythm tracks.");
            const auto performance = renderEnsembleLayer(score, Layer::drums, controls, 64, journey);
            std::array<std::array<bool, 128>, 5> phaseVoices{};
            for (const auto& note : performance)
                if (note.velocity > 0)
                    phaseVoices[static_cast<std::size_t>(journeyPhase(static_cast<double>(note.tick) / score.totalTicks))][note.pitch] = true;
            check(std::ranges::count(phaseVoices[0], true) == 0 && std::ranges::count(phaseVoices[4], true) == 2
                  && phaseVoices[4][drumHat] && phaseVoices[4][drumKick]
                  && std::ranges::count(phaseVoices[1], true) < std::ranges::count(phaseVoices[2], true),
                  "Journey did not introduce and withdraw drum voices.");
        }
    }
}

void checkChordPickups()
{
    using Role = PerformanceNote::Role;
    auto preset = ensemblePresets().front();
    preset.harmony.bars = 240;
    const auto harmony = compose(preset.harmony);
    const auto scale = scalePitchClasses(preset.harmony.root, preset.harmony.scale);
    const auto verify = [&](const PerformanceNote& note) {
        const int bar = note.start / ticksPerBar;
        const auto chord = std::ranges::lower_bound(harmony.chords, bar + 1, {}, &ChordSpan::startBar);
        check(chord != harmony.chords.end() && chord != harmony.chords.begin() && chord->startBar == bar + 1
              && chord->chord.root != std::prev(chord)->chord.root && bar % 32 != 31,
              "Pickup without a root change or inside a breakdown.");
        check(note.start % ticksPerBar >= 3 * ticksPerBeat && note.end < (bar + 1) * ticksPerBar
              && note.velocity <= 50 && performancePitch(note, { 80, 25, 80 }) >= 0
              && performancePitch(note, { 80, 25, 20 }) < 0 && performancePitch(note, { 80, 90, 80 }) < 0
              && !passesDensity(0, 0, 35, note.minimumDensity), "Pickup ignored timing or performance controls.");
        for (const auto phase : { 0.1, 0.3, 0.5, 0.7, 0.9 })
            check(journeyPerformanceNote(Layer::drums, note, 7, 0, 0, phase, false).play == (phase == 0.5),
                  "A pickup escaped Expansion.");
    };
    int shared = 0;
    for (const auto& rhythm : rhythmPresets)
    {
        const auto drums = composeDrumGroove(preset, harmony, rhythm.drums);
        const auto plain = composeDrumGroove(preset, harmony.totalTicks, rhythm.drums);
        const auto bass = composeBassStyle(preset, harmony, rhythm.bass);
        std::size_t original = 0;
        int lastBar = -8, strokes = 0, runs = 0;
        for (std::size_t i = 0; i < drums.notes.size(); ++i)
        {
            const auto& hit = drums.notes[i];
            if (hit.role != Role::leadIn)
            {
                const auto& base = plain.notes.at(original);
                check(hit.start == base.start && hit.pitch == base.pitch && hit.velocity == base.velocity
                      && performanceKey(Layer::drums, hit, i) == original, "A fill reshuffled the underlying groove.");
                ++original;
                continue;
            }
            verify(hit);
            const int bar = hit.start / ticksPerBar;
            if (bar != lastBar)
            {
                check(bar - lastBar >= 8 && bar % 8 != 7, "A lead-in crowded another fill.");
                lastBar = bar;
                strokes = 0;
            }
            check(++strokes <= 2, "Too many strokes in the lead-in.");
        }
        check(original == plain.notes.size() && lastBar >= 0, "Missing groove or change fills.");
        for (std::size_t i = 1; i < bass.notes.size(); ++i)
        {
            const auto& note = bass.notes[i];
            if (note.role != Role::leadIn)
                continue;
            verify(note);
            ++runs;
            const auto& previous = bass.notes[i - 1];
            const auto& next = bass.notes.at(i + 1);
            check(note.start > previous.end && note.end < next.start && containsPitch(scale, note.pitch)
                  && std::abs(note.pitch - previous.pitch) <= 5 && note.pitch != previous.pitch
                  && std::abs(next.pitch - note.pitch) <= 3 && note.pitch != next.pitch, "Bass run lost its stepwise approach.");
            shared += std::ranges::any_of(drums.notes, [&](const auto& hit) {
                return hit.role == Role::leadIn && std::abs(note.start - hit.start) < 20;
            });
        }
        if (rhythm.bass == BassStyle::offbeat || rhythm.bass == BassStyle::rolling)
            check(runs == 0, "A lead-in interrupted the repeating bass pattern.");
        else
            check(runs > 0, "Bass never led into a chord change.");
    }
    check(shared > 0, "Bass and drums did not coordinate any pickups.");
}

void checkDrumResponses()
{
    const auto kit = composeDrumGroove(ensemblePresets().front(), ticksPerBar, DrumGroove::dubAmbient);
    const auto stick = *std::ranges::find(kit.notes, drumRim, &PerformanceNote::pitch);
    const auto hat = *std::ranges::find(kit.notes, true, &PerformanceNote::timekeeper);
    const auto shape = [&](const auto& hit, double progress, bool locked = false) {
        return journeyPerformanceNote(Layer::drums, hit, 7, 0, 0, progress, locked);
    };
    const auto main = shape(stick, 0.5);
    check(main.play && main.pitchOverride == drumSnare && main.velocityFor(stick, 60) < 60
          && shape(stick, 0.3).pitchOverride < 0 && shape(stick, 0.65).pitchOverride < 0
          && shape(stick, 0.5, true).pitchOverride < 0, "The light snare must give way to the rim.");
    auto imported = stick;
    imported.importedDrumHit = true;
    check(shape(imported, 0.5).pitchOverride < 0, "Journey revoiced an imported side stick.");

    const auto phrase = indexNotes({ { 240, 360, 67, 64, 60 }, { 600, 720, 69, 54, 60 } });
    MusicalDirector director;
    director.parts[1] = director.parts[3] = { Layer::motif, &phrase };
    const auto attack = [&](const auto& hit, int energy) {
        return director.performanceAttack({}, Layer::drums, hit, hit.pitch, 50, false, { energy, 25, 50 }, {});
    };
    check(attack(hat, 65) == 54 && attack(hat, 55) == 50 && attack(stick, 65) == 50,
          "Only one first-hat accent should accompany an audible Motif entry.");
    director.parts[1].density = director.parts[3].density = 0;
    check(attack(hat, 65) == 50, "A muted Motif triggered an accent.");
    const auto entry = indexNotes({ { ticksPerBar + 240, ticksPerBar + 360, 67, 64, 60 } });
    director.parts[3] = { Layer::motif, &entry };
    check(director.drumAccent(ticksPerBar, hat, { 65, 25, 50 }, {}) > 0
          && director.drumAccent(ticksPerBar, hat, { 55, 25, 50 }, {}) == 0, "Accent ignored audible Motif gate.");
    const std::array<ChordSpan, 2> changes { ChordSpan { 0, 2, { 0, "", 1, 0 }, {} },
                                             ChordSpan { 2, 2, { 5, "", 32, 0 }, {} } };
    director.chords = changes;
    check(director.drumAccent(2 * ticksPerBar, hat, {}, {}) > 0 && director.drumAccent(3 * ticksPerBar, hat, {}, {}) == 0
          && director.drumAccent(8 * ticksPerBar, hat, {}, {}) > 0, "Chord or phrase accent missed.");
}

void checkDrumTemplate()
{
    constexpr auto drums = static_cast<std::size_t>(Layer::drums);
    const std::vector<PerformanceNote> hits {
        { 7, 62, 36, 98 }, { 248, 353, 42, 57 }, { 492, 548, 38, 79 },
        { 962, 1018, 36, 86 }, { 1391, 1412, 38, 28 }, { 1701, 1743, 56, 61 }
    };
    EnsembleScore loop { ticksPerBar, {}, {} };
    loop.layers[foundation] = indexNotes({ { 0, ticksPerBeat, 48, 60 } });
    loop.layers[drums] = indexNotes(hits);
    const auto bytes = encodeEnsembleMidi(loop, {}, 64, { true });
    const auto imported = readDrumTemplate(bytes);
    check(imported.loopTicks == ticksPerBar && imported.hits.size() == hits.size(), "Drum loop selection or length changed.");
    for (std::size_t index = 0; index < hits.size(); ++index)
    {
        const auto& expected = hits[index];
        const auto& note = imported.hits[index];
        check(note.start == expected.start && note.end == expected.end && note.pitch == expected.pitch
              && note.velocity == expected.velocity, "Drum import changed a note's onset, gate, pitch or accent.");
    }

    EnsembleScore score { 64 * ticksPerBar, {}, {} };
    score.layers[drums] = composeDrumTemplate(imported, score.totalTicks);
    const EnsembleExport journey { true, true };
    const PerformanceControls controls { 95, 45, 75 };
    const auto rendered = renderEnsembleLayer(score, Layer::drums, controls, 64, journey);
    score.layers[motif] = composeEnsemble(ensemblePresets().front(), 64).layers[motif];
    auto directed = journey;
    directed.director = true;
    check(renderEnsembleLayer(score, Layer::drums, controls, 64, directed) == rendered,
          "Musical Director changed the imported groove.");
    std::array<int, 64> onsets{};
    for (const auto& event : rendered)
    {
        if (event.velocity == 0)
            continue;
        const int bar = event.tick / ticksPerBar;
        ++onsets[bar];
        check(std::ranges::any_of(hits, [&](const auto& note) {
            return note.start == event.tick % ticksPerBar && note.pitch == event.pitch && note.velocity == event.velocity;
        }), "Journey altered a surviving template hit's timing or velocity.");
    }
    check(onsets[0] == 0 && onsets[20] < onsets[24] && onsets[24] == 6 && onsets[27] == 5
          && onsets[55] == 0 && onsets[56] == 1 && onsets[63] == 0,
          "Imported groove failed to develop, vary its phrase, and dissolve through Journey.");
    check(bytes.size() > 1, "No MIDI bytes to test truncation.");
    bool rejected = false;
    try { (void) readDrumTemplate(std::span(bytes).first(bytes.size() - 1)); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "A truncated drum template was accepted.");
}
}

int main()
{
    try
    {
        checkDrumGrooves();
        checkMelodicStyles();
        checkThematicMotif();
        checkThematicResolution();
        checkRememberedReturns();
        checkParticleReplies();
        checkForeground();
        checkMusicalDirector();
        checkHiHatPulse();
        checkDrumContinuity();
        checkDrumPhrasing();
        checkSpin();
        checkSteadyGroove();
        checkRhythmPresets();
        checkChordPickups();
        checkDrumResponses();
        checkDrumTemplate();
        auto custom = ensemblePresets().front();
        for (int root = 0; root < 12; ++root)
        {
            custom.harmony.root = root;
            for (const auto& scale : scales())
            {
                custom.harmony.scale = scale;
                custom.harmony.bars = 16;
                const auto harmony = compose(custom.harmony);
                const auto score = composeEnsemble(custom, harmony, 0);
                const auto allowed = scalePitchClasses(root, scale);
                const auto& range = layerRoutes[static_cast<std::size_t>(Layer::bass)];
                for (auto style : { BassStyle::dubBounce, BassStyle::ambientFlow })
                {
                    const auto bass = composeBassStyle(custom, harmony, style);
                    int end = 0;
                    for (const auto& note : bass.notes)
                    {
                        check(note.start >= end && note.end > note.start && note.end <= harmony.totalTicks,
                              "A syncopated bass note overlapped or crossed the end of the score.");
                        end = note.end;
                        for (const int pitch : { note.pitch, performancePitch(note, { 100, 0, 100 }) })
                            check(pitch >= range.low && pitch <= range.high && containsPitch(allowed, pitch),
                                  "A syncopated bass note left its register or scale.");
                    }
                }
                check(!score.chords.empty(), "An editable root and scale combination produced no harmony.");
                for (const auto& span : score.chords)
                {
                    check((span.chord.pitchClasses & ~allowed) == 0, "A custom chord left the selected scale.");
                    check(displayChord(span.chord) != nullptr && *displayChord(span.chord) == span.chord,
                          "A custom chord had no stable display name.");
                }
            }
        }
        for (const auto& preset : ensemblePresets())
        {
            const auto score = composeEnsemble(preset, 512);
            const auto again = composeEnsemble(preset, 512);
            const auto midi = encodeEnsembleMidi(score, {}, 64);
            check(midi == encodeEnsembleMidi(again, {}, 64), "Ensemble export was nondeterministic.");
            check(midi.at(11) == 7, "Expected a conductor track and six named MIDI tracks.");
            checkTracks(score, preset, {});
            checkTracks(score, preset, { 100, 0, 100 });
            for (int variant = 1; variant < orbitalVariations; ++variant)
            {
                const auto alternate = composeEnsemble(preset, 512, variant);
                check(alternate.chords == score.chords, "A variation changed the shared harmony.");
                checkTracks(alternate, preset, { 100, 0, 100 });
                for (std::size_t type = 0; type < layerRoutes.size(); ++type)
                    check(alternate.layers[type].notes != score.layers[type].notes, "An Orbital variation made no change.");
            }
            checkMotifAndParticles(score);

            for (const auto i : { particles, motif })
            {
                const auto& track = score.layers[i];
                check(audible(track, { 20, 25, 50 }) < audible(track, { 85, 25, 50 }), "Energy did not increase activity.");
                check(audible(track, { 55, 80, 50 }) < audible(track, { 55, 20, 50 }), "Space did not suppress activity.");
            }
            check(audible(score.layers[foundation], { 0, 100, 100 }) == audible(score.layers[foundation], {}),
                  "Decorative layer macros interrupted Foundation.");
            std::cout << preset.name << " | 512 bars | default note-ons "
                      << audible(score.layers[foundation], {}) << " / " << audible(score.layers[particles], {}) << " / "
                      << audible(score.layers[motif], {}) << " | Particles at Energy 20/85 "
                      << audible(score.layers[particles], { 20, 25, 50 }) << " / "
                      << audible(score.layers[particles], { 85, 25, 50 }) << " | Particles at Space 20/80 "
                      << audible(score.layers[particles], { 55, 20, 50 }) << " / "
                      << audible(score.layers[particles], { 55, 80, 50 }) << '\n';
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
