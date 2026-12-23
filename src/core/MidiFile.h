#pragma once

#include "core/Ensemble.h"
#include "core/Expression.h"
#include "core/JourneyForm.h"
#include "core/CaptureHistory.h"

namespace atomsphere
{
// Standard MIDI File Type 1, with a tempo track and one Foundation performance track.
std::vector<std::uint8_t> encodeMidi(const Composition& composition, int bpm);
struct EnsembleExport
{
    bool includeRhythm = false;
    bool journey = false;
    std::uint32_t journeySeed = 84291;
    bool particleReplies = false;
    bool director = false;
    JourneyShape shape = JourneyShape::classic;
    bool natural = false;
    DrumExpression drums{};
    bool includeMotion = false;
};

std::vector<MidiEvent> renderEnsembleLayer(const EnsembleScore&, Layer, const PerformanceControls&, int bpm,
                                          EnsembleExport options = {});
std::vector<std::uint8_t> encodeEnsembleMidi(const EnsembleScore&, const PerformanceControls&, int bpm,
                                             EnsembleExport options = {});
std::vector<std::uint8_t> encodeCapturedMidi(const CaptureSnapshot& snapshot, int minutes);
}
