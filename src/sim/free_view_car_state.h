#pragma once
// What the replay's free view 2 (free_view_car.h; the game's 0x200F60 and 0x201028) keeps from one tick to the next, in its own include-light header so that the records that hold it (`DemoCameraState`)
// do not pull the stage's includes. The words (0x1DBFCA0 .. 0x1DBFCBC) are not in `SimState`.
#include <cstdint>

namespace kamata::sim {

// 0x1DBFCA0 .. 0x1DBFCBC.
struct FreeViewCarState {
  std::int32_t car = 0;            // 0x1DBFCA0: the car (the place in the race's list) the filter was last stepped for
  std::uint32_t counter = 0;       // 0x1DBFCA8: the frame word of the last tick: the filter restarts when this tick is not the next one
  float cap = 0.0f;                // 0x1DBFCB0: the filter's first word (the angle again, or scheme 4's rate)
  float angle = 0.0f;              // 0x1DBFCB4: the turn about the car's up axis
  float spare[2] = {0.0f, 0.0f};   // 0x1DBFCB8, 0x1DBFCBC: the game's two words, cleared with the others and read by nothing
};

}  // namespace kamata::sim
