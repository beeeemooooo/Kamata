#pragma once
// 0x203DF0: the per-player record the race keeps for a car (a record of 0x2C bytes a player: three flag bytes and a ramp word),
// updated from the car each tick. One flag follows a bit of the car's input bits, after a hold counter has run down; one is a bit of
// the same word; one says a level of the car is over a threshold; the ramp word climbs by 16 towards a ceiling while the car is fast,
// has that flag and has wheels down, and falls by 8 otherwise. Ported from the instruction order; the roles are assumed (the ramp looks
// like the volume of a sound). Pure function of values; the stage that fills it from the car and
// the status record is stepCarPlayerFlags (player_status_stage.h).
#include <cstdint>
#include <optional>

namespace kamata::sim {

struct PlayerFlagsInputs {
  std::uint32_t inputBits;   // the car's input bits
  std::int32_t hold;         // the car's hold counter
  float level;
  float speed;
  std::int32_t wheelsDown;
  std::int32_t mode;         // a game word: 1, 2 or other choose the ramp's ceiling (a raw int, as the debt register says)
  float levelThreshold, speedThreshold;
  std::int8_t following;     // the record's first flag byte (signed, as the original loads it)
  std::int32_t ramp;
};

struct PlayerFlagsResult {
  std::optional<std::int8_t> following;  // the new first flag, when it changes
  std::int32_t hold;
  std::uint8_t bitFlag;         // the record's third byte
  std::uint8_t levelFlag;       // the record's second byte
  std::int32_t ramp;
};

inline PlayerFlagsResult stepPlayerFlags(const PlayerFlagsInputs& in) {
  constexpr std::int32_t kRampUp = 0x10, kRampDown = 8;
  PlayerFlagsResult out{};
  out.hold = in.hold;
  const std::int32_t wanted = static_cast<std::int32_t>(in.inputBits & 2u);
  if (in.following == wanted) {
    out.hold = 0;
  } else if (in.hold == 0) {
    out.following = static_cast<std::int8_t>(in.inputBits & 2u);
  } else {
    out.hold = static_cast<std::int32_t>(static_cast<std::uint32_t>(in.hold) - 1u);
  }
  out.bitFlag = static_cast<std::uint8_t>((in.inputBits & 4u) >> 2);
  out.levelFlag = in.levelThreshold < in.level ? 1 : 0;
  const bool loud = in.speedThreshold <= in.speed && out.levelFlag != 0 && in.wheelsDown != 0;
  out.ramp = in.ramp;
  if (!loud) {
    out.ramp = in.ramp < kRampDown ? 0 : in.ramp - kRampDown;
    return out;
  }
  const std::int32_t ceiling = in.mode == 1 ? 0xC0 : in.mode == 2 ? 0xFF : 0x80;
  out.ramp = ceiling - kRampUp < in.ramp ? ceiling : in.ramp + kRampUp;
  return out;
}

}  // namespace kamata::sim
