#pragma once
// The status record of a player: one record of the players' status table (up to 16 players or voices). The race keeps three flag
// bytes and a ramp word for each player's car (0x203DF0); the first byte is an index, negative for the first record that is not in use, which ends
// the list (status_slot.h); the slot words of 0x2289F8 and the catch-up flag of the computer drivers (0x205E90, which writes it) are members too. The table is
// docs/behaviour/fields-player-status.md, the field map tests/v1/thunks/player_status_map.h.
#include <cstdint>

namespace kamata::sim {

struct PlayerStatus {
  std::int32_t ramp;       // climbs by 16 towards a ceiling while the car is fast with the flag set and wheels down, falls by 8 otherwise (the volume of a sound, assumed)
  // The state of the slot 0x2289F8 steps (status_slot.h): six levels that move by fixed steps and stay in 0 to 255, a counter and an amount.
  std::int32_t slotFirst, slotSecond, slotSixth, slotCounter, slotThird, slotFourth, slotFifth;  // +0x08, +0x0C, +0x10, +0x14, +0x18, +0x1C, +0x20
  float slotAmount;        // +0x24
  std::int8_t index;       // an index, negative: the end of the list; the slot's ceiling is looked up by it
  std::int8_t following;   // follows a bit of the car's input bits after a hold counter has run down; 0x2289F8 reads it as the slot's mode
  std::uint8_t levelFlag;  // the car's level is over a threshold; the slot is held
  std::uint8_t bitFlag;    // a bit of the car's input bits; the slot's fifth level rises
  std::uint8_t catchUp;    // the catch-up flag of the computer drivers (0x205E90 writes it); the slot pulses
  std::uint8_t tailPadding[3];  // not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

}  // namespace kamata::sim
