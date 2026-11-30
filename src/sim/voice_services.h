#pragma once
// What the cars' sound asks of the sound code together: the tables, the library's random generator, the pan weights and the voice start (0x2963F0), as one bundle that is handed
// down instead of four arguments each. The voice start is a callable of the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan,
// the flag, the handle (0: none) and the ramp; the simulation's is `startSound` (sound_start_stage.h), the V0 harness's goes through the generated function.
#include <cstdint>

#include "sim/sound_record.h"
#include "sim/sound_tables.h"

namespace kamata::sim {

template <SoundTables Tables, class Random, class PanTable, class Start>
struct VoiceServices {
  Tables& tables;
  Random& random;
  PanTable panTable;
  Start start;
};

// The start of an engine's voice (0x29AC38's): the flag and the ramp are 0.
template <class Services>
auto engineVoiceStart(Services& services) {
  return [&services](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, HandleRef handle) { services.start(group, pitch, volume, pan, 0, handle, 0); };
}

}  // namespace kamata::sim
