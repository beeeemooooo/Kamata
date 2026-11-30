#pragma once
// The ramps of the sound levels over the records (0x294D40, 0x299418, 0x299438, 0x29A3F0): a ramp is set up to move to a target in a number of steps. Reads and
// writes the fields of the ramp record as the original does and calls the kernel (sound_ramp.h).
#include <cstdint>
#include <optional>

#include "sim/sound_ramp.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_record.h"
#include "sim/sound_tables.h"

namespace kamata::sim {

// 0x294D40: ramp `ramp` to `target` in `frames + 1` steps; nothing for a negative `frames`.
template <SoundTables Tables>
void startSoundRamp(Tables& tables, std::int32_t ramp, std::uint32_t target, std::int32_t frames) {
  SoundRamp& r = tables.ramp(ramp);
  const std::optional<Ramp> started = startRamp(r.current, target, frames);
  if (!started) return;
  r.active = 1;
  r.target = started->target;
  r.step = started->step;
  r.counter = static_cast<std::uint16_t>(started->counter);
}

// 0x299418: ramp `ramp` to 0 in `frames + 1` steps; ramp 2 also holds the music first (`musicHeld` to 1).
template <SoundTables Tables>
void fadeSoundRamp(Tables& tables, std::int32_t ramp, std::int32_t frames) {
  if (holdsMusic(ramp)) tables.globals().musicHeld = 1;
  startSoundRamp(tables, ramp, 0, frames);
}

// 0x29A3F0: every ramp's current value set to its level (not moved: 0x294D20), the ramps 0, 3, 1 and 2 in that order and ramp 4, which is always full. The race's sound reset (0x29A460,
// which the set-up calls) ends with it, and so does the sound's start-up; a run that starts at the race finds the ramps at their levels.
template <SoundTables Tables>
void resetSoundRamps(Tables& tables, const RampLevels& levels) {
  for (const std::int32_t ramp : {0, 3, 1, 2, kFullRamp}) tables.ramp(ramp).current = rampLevel(levels, ramp);
}

// 0x299438: ramp `ramp` to its level (0x299388: `rampLevel`) in `frames + 1` steps; ramp 2 also releases the music first (`musicHeld` to 0; 0x299418 holds it).
template <SoundTables Tables>
void raiseSoundRamp(Tables& tables, const RampLevels& levels, std::int32_t ramp, std::int32_t frames) {
  if (holdsMusic(ramp)) tables.globals().musicHeld = 0;
  startSoundRamp(tables, ramp, rampLevel(levels, ramp), frames);
}

}  // namespace kamata::sim
