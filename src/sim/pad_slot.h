#pragma once
// The pad slot of a player (docs/behaviour/simstate.md 3.4, 9.8): the word the original keeps for each player at 0x01DC0BC0 + 4 p, a pointer to the
// halfword the car's pad functions read their buttons and steering byte from. The state holds it as a value of this type, never as an address: the pad
// source (0x2160A0) points it at the player's live pad word or at a word of the player's recording buffer at a frame, and the autopilot (0x211388) at the
// car's own pad word (the high half of `Car::pulsePlanned`, autopilot_stage.h). The encoding is the state's, not the game's: the low two bits say what it
// names, the rest is the index, the frame or the car's ref. 0 is no target (the slot before the first pointing). The loader of the tests and K2's turn it
// into and out of the guest's pointer. A recording slot keeps no player: the buffer is the one of the slot's own player (the slot's index in the race).
#include <cstdint>

namespace kamata::sim {

enum class PadTarget : std::uint32_t { None = 0, Live = 1, Recording = 2, Car = 3 };

struct PadSlot {
  PadTarget target = PadTarget::None;
  std::uint32_t payload = 0;  // the player of a live word, the frame of a recording word, the ref of a car
};

inline constexpr std::uint32_t kPadSlotTargetBits = 2;
// The largest frame a recording slot names: the payload has 30 bits and the loader keeps a margin (a frame counter is a count of ticks).
inline constexpr std::uint32_t kMaxRecordingFrame = (1u << 28) - 1;

constexpr std::uint32_t encodePadSlot(PadSlot slot) {
  return (slot.payload << kPadSlotTargetBits) | static_cast<std::uint32_t>(slot.target);
}

constexpr PadSlot decodePadSlot(std::uint32_t word) {
  return {static_cast<PadTarget>(word & ((1u << kPadSlotTargetBits) - 1u)), word >> kPadSlotTargetBits};
}

}  // namespace kamata::sim
