#pragma once
// The start countdown's clock: the argument of the draw routine 0x256B88, which the frame handler 0x212748 calls (through 0x216900) just before the HUD driver. It is the frame counter less
// 0xB4 while the game's mode is above 0 and the counter is under 600, when that is 1 to 0x11A; 0 when the routine does not run or does nothing. The HUD's pictures (the view) and the
// routine's sounds (start_countdown_sound.h) both read it here. docs/behaviour/hud.md 9.14.
#include <cstdint>

#include "sim/race_flow_stage.h"
#include "sim/race_record.h"

namespace kamata::sim {

inline constexpr std::int32_t kCountdownClockEnd = 0x11B;         // the routine draws and asks for its sounds below this clock
inline constexpr std::int32_t kCountdownHandlerFrameLimit = 600;  // 0x212748 calls 0x216900 only while the frame counter is below this

// A pure function of two words of the race.
inline std::int32_t startCountdownClock(const Race& race) {
  if (race.gameMode <= 0 || race.frameCounter >= kCountdownHandlerFrameLimit) return 0;
  const std::int32_t clock = race.frameCounter - kCountdownStartFrame;
  return clock > 0 && clock < kCountdownClockEnd ? clock : 0;
}

}  // namespace kamata::sim
