#pragma once
// What 0x216CC8 puts in a player's sound record besides the car snapshot (0x216920): a mark (an over-rev or an excursion, with its amount),
// the wheels' surface mask, the strength byte, a ratio, a lift fraction and a restart byte. The roles are assumed from the arithmetic and the
// neighbours (0x217420 writes the same marks for the other players' record). Pure functions of values; the stage that fills
// them from the race and the car is stepPlayerSound (player_sound_stage.h; docs/behaviour/fields-sound.md 11).
#include <bit>
#include <cstdint>
#include <optional>
#include <span>

#include "core/convert.h"
#include "core/race_mode.h"
#include "sim/excursion.h"

namespace kamata::sim {

// The car's pulse mode: 0 marks the over-rev, 1 the excursion, any other leaves the mark as the snapshot left it.
inline constexpr std::uint32_t kMarkOverRevMode = 0;
inline constexpr std::uint32_t kMarkExcursionMode = 1;
inline constexpr std::uint8_t kMarkNone = 0, kMarkExcursion = 2, kMarkOverRev = 3;
inline constexpr std::uint16_t kMarkExtent = 0x4000;
inline constexpr float kOverRevSlipUnit = 1000.0f;  // a slip of this much is the whole mark

struct PlayerMark {
  bool written;      // the kind byte is written (otherwise it stays as it is)
  std::uint8_t kind;
  bool hasAmount;    // the amount and the extent are written with it
  std::uint16_t amount, extent;
};

struct PlayerMarkInputs {
  std::uint32_t pulseMode;
  float overRevRemaining;
  float slipRate;
  float lateral;
  bool excursionAllowed;  // the car's excursion flag is set
  float overRevScale;     // the game's float for the over-rev amount
  MarkConstants excursion;
};

inline PlayerMark playerMark(const PlayerMarkInputs& in) {
  if (in.pulseMode == kMarkOverRevMode) {
    if (in.overRevRemaining == 0.0f) return {true, kMarkNone, false, 0, 0};
    float fraction = (-in.slipRate) / kOverRevSlipUnit;
    if (1.0f < fraction) fraction = 1.0f;
    return {true, kMarkOverRev, true, static_cast<std::uint16_t>(core::truncateToUint32(fraction * in.overRevScale)), kMarkExtent};
  }
  if (in.pulseMode == kMarkExcursionMode) {
    if (!in.excursionAllowed) return {true, kMarkNone, false, 0, 0};
    return {true, kMarkExcursion, true, excursionAmount(in.lateral, in.excursion), kMarkExtent};
  }
  return {false, 0, false, 0, 0};
}

// The surface mask byte: 0x0A while no wheel is down (the car's wheel count is zero), otherwise a bit for each wheel that touches (0x10 for the
// even wheels, 0x20 for the odd) and for what it touches (contact word 2: bit 0, 1: bit 1, 3: bit 2 when the race's third word is 6, else bits
// 0 and 1). The contact words are those of the four wheels.
inline constexpr std::uint8_t kAirborneSurface = 0x0A;
inline constexpr std::int32_t kThirdWordForBit2 = 6;

inline std::uint8_t surfaceMask(std::int32_t wheelsDown, std::span<const std::int32_t, 4> contacts, std::int32_t raceThirdWord) {
  if (wheelsDown == 0) return kAirborneSurface;
  std::uint32_t mask = 0;
  for (std::size_t wheel = 0; wheel < contacts.size(); ++wheel) {
    const std::int32_t contact = contacts[wheel];
    if (contact != 0) mask |= (wheel & 1u) == 0 ? 0x10u : 0x20u;
    if (contact == 2) mask |= 1u;
    else if (contact == 1) mask |= 2u;
    else if (contact == 3) mask |= raceThirdWord == kThirdWordForBit2 ? 4u : 3u;
  }
  return static_cast<std::uint8_t>(mask);
}

// The restart byte (0x216CC8): while the game is in play (not silenced, the game mode below kGameModeBeforeEnd) and the car's restart word is
// not zero, the number of its lowest set bit, plus one when a race word says so; with the restart word zero it is 99 when the car's contact flag
// is set. None: the byte stays.
inline constexpr std::uint8_t kRestartContactByte = 99;
inline constexpr std::int32_t kGameModeBeforeEnd = 5;

inline std::optional<std::uint8_t> restartByte(bool silenced, std::int32_t gameMode, std::uint32_t restartWord, bool contactFlag, bool shifted) {
  if (silenced || !(gameMode < kGameModeBeforeEnd)) return std::nullopt;
  if (restartWord == 0) {
    if (contactFlag) return kRestartContactByte;
    return std::nullopt;
  }
  const auto index = static_cast<std::uint32_t>(std::countr_zero(restartWord));
  return static_cast<std::uint8_t>(shifted ? index + 1 : index);
}

// The strength byte: the low byte of the car's strength word when it is not zero.
inline std::optional<std::uint8_t> strengthByte(std::uint32_t strength) {
  if (strength == 0) return std::nullopt;
  return static_cast<std::uint8_t>(strength);
}

// A ratio the record keeps (assumed: a progress over a total), not kept in the race mode core::RaceMode::TwoPlayers.

inline std::optional<float> recordRatio(core::RaceMode raceMode, float part, float whole) {
  if (raceMode == core::RaceMode::TwoPlayers) return std::nullopt;
  return part / whole;
}

// The lift fraction: (4 - the room left on the car's side) / 2.5, not below 0 and not above 1, negated for a car whose distance across the
// width is negative and again for one whose halfword is set.
inline constexpr float kLiftBase = 4.0f;
inline constexpr float kLiftRange = 2.5f;

inline float liftFraction(float roomLeft, float acrossOverWidth, bool halfwordSet) {
  float fraction = (kLiftBase - roomLeft) / kLiftRange;
  if (fraction < 0.0f) fraction = 0.0f;
  if (1.0f < fraction) fraction = 1.0f;
  if (acrossOverWidth < 0.0f) fraction = -fraction;
  if (halfwordSet) fraction = -fraction;
  return fraction;
}

}  // namespace kamata::sim
