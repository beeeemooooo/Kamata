#pragma once
// The pad channel records the race writes for a player's pad (a record of 0x90 bytes a player at 0x368380: the same table as the
// pad output): 0x20F4C8 applies one request to a record, 0x203F78 turns a game event into such a request. A request of 0 raises
// the record's peak to a level; a request of 1 to 3 selects a mode and clears three counters. Ported from the instruction order; the
// roles are assumed. Pure functions of values; the stages that fill them from a pad record are applyPadChannel and
// askPadChannel (pad_vibration_stage.h).
#include <cstdint>

namespace kamata::sim {

struct PadChannelUpdate {
  bool raisePeak;     // store `peak` in the record
  bool selectMode;    // store `mode` and clear the three counters
  std::uint8_t peak;
  std::int32_t mode;
};

// 0x20F4C8. `request` is compared as the 64-bit register it arrives in: 0 raises the peak when the level is higher than it, 1 to 3
// selects that mode, anything else does nothing.
inline PadChannelUpdate updatePadChannel(std::int64_t request, std::uint8_t level, std::uint8_t currentPeak) {
  PadChannelUpdate out{};
  if (request == 0) {
    if (currentPeak < level) {
      out.raisePeak = true;
      out.peak = level;
    }
  } else if (0 < request && request < 4) {
    out.selectMode = true;
    out.mode = static_cast<std::int32_t>(request);
  }
  return out;
}

struct PadChannelRequest {
  bool send;
  std::int64_t request;
  std::uint32_t level;
};

// 0x203F78: a request for a game event of `kind` and `level`, sent only in the two states of the game that race (`sessionState` 2 or
// 3) and while `held` is not 1. Kind 0 passes the level on as a request 0; kind 1 turns the level into a mode of 1 to 3 (a third of
// the byte range each, 85 levels), and sends the level too.
inline PadChannelRequest requestPadChannel(std::uint32_t sessionState, std::int32_t held, std::int64_t kind, std::uint32_t level) {
  constexpr std::int32_t kLevelsPerMode = 0x55;
  constexpr std::int32_t kHighestMode = 3;
  PadChannelRequest out{};
  if (!(sessionState - 2u < 2u) || held == 1) return out;
  if (kind == 0) {
    out = {true, 0, level};
  } else if (kind == 1) {
    std::int32_t mode = static_cast<std::int32_t>(level - 1u) / kLevelsPerMode + 1;
    if (!(0 < mode)) mode = 1;
    if (!(mode < kHighestMode + 1)) mode = kHighestMode;
    out = {true, mode, level};
  }
  return out;
}

}  // namespace kamata::sim
