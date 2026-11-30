#pragma once
// The words of the game's data section the creation of the cars reads (docs/behaviour/setup-and-seed.md 6.1 and 6.2; sim/car_creation.h), in a header of their
// own because `GameConstants` holds them and the stages that use them hold `SimData`.
#include <cstdint>

namespace kamata::sim {

// The model whose wheels the creation lowers (the original compares the entry's model number with 14).
inline constexpr std::int32_t kLoweredCarClass = 14;

// The floats of the game's data section the creation reads (gp - 0x7950 .. - 0x7934; the values are the oracle's, the same in every snapshot). The wheels of a
// lowered model have their lift reduced by `playerLowering` for a player's car and by `computerLowering` for a computer-driven one (two different words); the
// heading plus `headingBias`, brought back into [-pi, pi] by one turn, is where the computer driver's excursion starts; the threshold of its revs is the
// engine's idle revs plus a draw times `revSpread`.
struct CreationConstants {
  float playerLowering;    // gp - 0x7950
  float computerLowering;  // gp - 0x794C
  float headingBias;       // gp - 0x7948
  float revSpread;         // gp - 0x7934
};

}  // namespace kamata::sim
