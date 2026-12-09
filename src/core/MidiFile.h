#pragma once

#include "core/Ensemble.h"
#include "core/CaptureHistory.h"

namespace atomsphere
{
// Standard MIDI File Type 1, with a tempo track and one Foundation performance track.
std::vector<std::uint8_t> encodeMidi(const Composition& composition, int bpm);
std::vector<std::uint8_t> encodeEnsembleMidi(const EnsembleScore& score, const PerformanceControls& controls, int bpm);
std::vector<std::uint8_t> encodeCapturedMidi(const CaptureSnapshot& snapshot, int minutes);
}
