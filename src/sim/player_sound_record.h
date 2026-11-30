#pragma once
// The record of a player: one of the 0x90-byte records of the table the player's sound reads, the two human players first and the computer-driven cars
// after them. The snapshot of the car (0x216920, and 0x217420 for the computers) writes the state of the car into it in the form in which the game keeps it
// for a replay or a ghost (assumed from what is copied); the race writes into it what the sound makes its marks and its strength of: the surface under the
// car, the mark of a slide or an excursion, the strength of the dump and the progress along the course. The table is docs/behaviour/fields-player-sound.md,
// the field map tests/v1/thunks/player_sound_map.h.
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct PlayerSoundRecord {
  float damp;                  // the car's slipstream over the race's word (assumed: a progress along the course), unless the race mode is 6; the rain's sound reads it as how damp the car is (named for that use)
  float level;                 // the snapshot's level (the car's clutch)
  core::Vec4 position, angles, velocity;  // the snapshot's three vectors
  float speed;                 // the snapshot's speed
  std::uint16_t bodyPitch;     // the mark's extent (0x4000 for a mark that has one); the car's own voices read it as their pitch
  std::uint16_t bodyVolume;    // the mark's amount; the car's own voices read it as their volume
  std::uint16_t revs;          // the snapshot's float of the car's revs as a 16-bit integer
  std::uint16_t node;          // the car's segment
  std::uint16_t previousNode;  // the segment it was in before
  std::uint8_t wheels;         // the mask of the surfaces the wheels are on
  std::uint8_t kind;           // 0 none, 2 an excursion, 3 an over-rev (the kind of the car's own voices)
  std::uint8_t mark;           // the low byte of the car's dump strength, when it is not zero
  std::uint8_t engineSet;      // the snapshot's level is over the threshold
  std::uint8_t surface;        // the vibration a landing asks the pad for (0x202708: the byte at +0x4E of this player's record or of the computer-driven car's)
  std::uint8_t tailPadding[1]; // not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

}  // namespace kamata::sim
