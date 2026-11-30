#pragma once
// 0x228CF0: the colour table of the car's blocks of types 10 to 16 (the lamps and the marks of the glass; docs/behaviour/car-draw-passes.md 2). The car pass calls it with the car's
// word at +0x4B0 (the index into the players' status table, car.player) before it draws the car, and the car builder takes the vertex colour of those blocks from it (one quadword
// for each type, 0x1DE6540 on). The function copies seven of the status record's words into the table and sets a type to white; the game's graphics chip takes the low byte of each
// word. The status record's words are the lamp's state, which the status slots (0x2289F8) step.
//
// Not written by the function and read from the capture of the oracle's draw (field 4806, every car): the alpha lane of the types 10 to 14 and 16 is 0x80 (one) all the while. The
// alpha of type 15 is the record's ramp word halved (rounded towards zero), the glow's strength.
#include <array>
#include <cstdint>

#include "sim/player_status_record.h"

namespace kamata::sim {

inline constexpr int kLampTypes = 7;          // the types 10 to 16
inline constexpr std::uint8_t kLampOne = 0x80;  // the alpha lane the function leaves in the table: one

struct LampColour {
  std::uint8_t red, green, blue, alpha;
};

using LampTable = std::array<LampColour, kLampTypes>;

inline LampColour lampGrey(std::int32_t word) {
  const auto level = static_cast<std::uint8_t>(word & 0xFF);
  return {level, level, level, kLampOne};
}

inline LampTable lampTable(const PlayerStatus& status) {
  LampTable table;
  table[0] = lampGrey(status.slotFirst);     // type 10, record +0x08
  table[1] = lampGrey(status.slotThird);     // type 11, +0x18
  table[2] = lampGrey(status.slotFourth);    // type 12, +0x1C
  table[3] = lampGrey(status.slotFifth);     // type 13, +0x20
  table[4] = lampGrey(status.slotSecond);    // type 14, +0x0C
  const std::int32_t half = (status.ramp + static_cast<std::int32_t>(static_cast<std::uint32_t>(status.ramp) >> 31)) >> 1;   // the ramp over two, towards zero
  table[5] = {0xFF, 0xFF, 0xFF, static_cast<std::uint8_t>(half & 0xFF)};   // type 15: white, the glow's alpha
  table[6] = lampGrey(status.slotSixth);     // type 16, +0x10
  return table;
}

}  // namespace kamata::sim
