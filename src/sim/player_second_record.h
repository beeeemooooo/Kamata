#pragma once
// The second record of a player: one of the 0x70-byte records of a table of two (one for each player of the race) that the sparks' trigger (0x203BD0)
// and the player's sound (0x216CC8) both reach. It holds the player's listener (the flag and the node of the car the view follows, which the camera
// driver's store 0x2169E0 writes after each tick: D446) and what the sound makes of the player's lift and restart; the members are what the functions do with it. The table is docs/behaviour/fields-player-second.md, the field map
// tests/v1/thunks/player_second_map.h.
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::size_t kPlayerSecondRecords = 2;

struct PlayerSecondRecord {
  float lift;               // the lift fraction of the player's car, 0 to 1, negated by its side (0x216CC8)
  std::uint16_t listenerNode;  // the node of the car the view follows, at the end of the tick before (0x2169E0 writes it after the tree; the sparks' trigger 0x203BD0 reads it)
  std::uint8_t listenerSet;    // nonzero: the player has a listener, which the sparks' trigger counts
  std::uint8_t restart;     // the number of the lowest set bit of the car's restart word, or 99 (0x216CC8)
};

}  // namespace kamata::sim
