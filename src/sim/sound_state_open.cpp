#include "sim/sound_state_open.h"

#include <algorithm>

#include "sim/sim_fault.h"
#include "sim/sound_master.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_stream_init.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

void openSoundState(SoundState& sound, const SoundData& data) {
  if (!data.hasTable()) return;
  const std::vector<SoundGroup>& groups = data.groups;
  if (groups.size() > sound.groups.size()) throw SimFault("set-up: the loader made more sound groups than the table holds");
  std::copy(groups.begin(), groups.end(), sound.groups.begin());
  StateSoundTables tables(sound, data);
  tables.globals().stereo = data.stereo;
  resetSoundRamps(tables, data.rampLevels);  // the ramps at their levels, as the original's sound reset (0x29A460) leaves them before the race
  openStreams(tables, data.streamOptions);   // the loader's streams (D671), the stop-all 0x2965D8 and the set-up 0x2A0E48: three slots open and silent, their voices locked (D683)
}

void applyOptionLevels(SoundState& sound, const SoundData& data) {
  if (!data.hasTable()) return;
  StateSoundTables tables(sound, data);
  for (std::int32_t ramp = 0; ramp < 3; ++ramp) setRampLevel(tables, ramp, rampLevel(data.rampLevels, ramp));
}

}  // namespace kamata::sim
