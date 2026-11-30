#include "sim/sound_flush_step.h"

#include "sim/sound_flush_stage.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

void stepSoundFlush(SimState& state, const SimData& data, const SoundReport& report, Events& events) {
  if (!data.sound.hasTable()) return;
  StateSoundTables tables(state.sound, data.sound);
  flushSound(tables, report, [&](std::uint32_t i) { return data.sound.pan[i]; }, [&](const SoundEvent& event) { events.sound.push_back(event); });
}

}  // namespace kamata::sim
