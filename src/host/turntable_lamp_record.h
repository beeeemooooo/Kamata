#pragma once
// The status report car's lamp record (playtest 4, O2): see host/turntable_lamps.h. Its own header: it holds a simulation type, which the view's types in turntable_lamps.h may not share a file with (CheckLayering).
#include <cstdint>

#include "assets/turntable_path.h"
#include "sim/player_status_record.h"

namespace kamata::host {

// The record after the draw of `frame` (0 or more) of the car path. `ceiling`: the table's ceiling for the record's index (`MenuSceneLook::lampCeiling`). The ramp word (+0x28, which only the race writes) is 0.
sim::PlayerStatus turntableLampRecord(const assets::TurntablePath& path, std::int32_t frame, float ceiling);

}  // namespace kamata::host
