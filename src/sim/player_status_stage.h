#pragma once
// 0x203DF0 over the car record and the status record of its player (player_flags.h has the arithmetic and the roles): the flags and the ramp the
// race keeps for the car, updated from the car each tick. The fields are named in docs/behaviour/car-fields.tsv and fields-player-status.md.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/player.h"
#include "sim/player_flags.h"
#include "sim/player_status_record.h"

namespace kamata::sim {

// `courseSub` is the game's state word (`Race::courseSub`): it chooses the ceiling of the ramp.
inline void stepCarPlayerFlags(Car& car, PlayerStatus& status, std::int32_t courseSub, const PlayerFlagsSetup& setup) {
  PlayerFlagsInputs in{};
  in.inputBits = car.nodeBits;
  in.hold = car.bitsHold;
  in.level = car.brakeRamp;
  in.speed = car.speed;
  in.wheelsDown = static_cast<std::int32_t>(car.wheelCounts.wheelsDown);
  in.mode = courseSub;
  in.levelThreshold = setup.levelThreshold;
  in.speedThreshold = setup.speedThreshold;
  in.following = status.following;
  in.ramp = status.ramp;
  const PlayerFlagsResult out = stepPlayerFlags(in);
  car.bitsHold = out.hold;
  if (out.following) status.following = *out.following;
  status.bitFlag = out.bitFlag;
  status.levelFlag = out.levelFlag;
  status.ramp = out.ramp;
}

}  // namespace kamata::sim
