#pragma once
// The status report's car lamps (playtest 4, O2, docs/formats/TURNTABLE_PATH.md 3): the lamp record of car 0 (`0x1DE0EF0`, the status table's first record, index 0) as the car path's driver `0x229B38` leaves it at a
// frame, and the colour table `0x228CF0` makes of it. At the path's frame 0 the driver copies the table's three start bytes into the record's flag bytes (+1 the mode, +2 the held flag, +3 the rising flag) and resets
// the record (`0x2288F8`); on each later frame it sets the field (the byte after the mode's: field n is byte 1 + n) of every event of that frame, steps the record (`0x2289F8`, once, over the first record only: the
// table's others are not in use) and writes the table. A function of the frame alone, by replaying the frames; the ported steps are the race's (`sim/status_slot_stage.h`).
#include <array>
#include <cstdint>

#include "assets/turntable_path.h"
#include "view/view_facts.h"

namespace kamata::host {

// `0x228CF0`: the car's colour table of the blocks of types 10 to 16 from the lamp record after the draw of `frame` (`turntableLampRecord`, turntable_lamp_record.h).
std::array<view::TableColour, view::kTableTypes> turntableLampColours(const assets::TurntablePath& path, std::int32_t frame, float ceiling);

}  // namespace kamata::host
