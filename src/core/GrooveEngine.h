#pragma once

#include "core/Ensemble.h"

namespace atomsphere
{
// These scores are planned off the audio thread and replayed by the existing scheduler.
std::vector<PerformanceNote> planBass(const Preset&, const Composition&, BassStyle);
std::vector<PerformanceNote> planDrums(const Preset&, const Composition&, DrumGroove);
bool rhythmNoteHasSpace(const PerformanceNote&, Layer, const LayerScore* pulse, const PerformanceControls&) noexcept;
}
