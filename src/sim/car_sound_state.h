#pragma once
// What the cars' sound keeps between ticks beside the voices, as plain records with no padding (SimState is hashed by its bytes: sim_state.h): the master volume's fade and the
// words of the main loop's sound call, the sound's part of each car's record and the two listeners' (docs/behaviour/car-sound.md 3 and 5, slice Q3d-2). The rest of a car's record
// is the player's sound record (player_sound_record.h), which the snapshot of the car writes. The roles are assumed from the arithmetic; the words' places in the game are in the
// V1 test layer's field maps, not here.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

// The master volume's fade (0x1D9C680, 0x1D9C684, 0x1D9C688): the direction (-1 out, 1 in, anything else none: a signed byte in the original, kept as a word), the ticks it takes
// and how many have passed.
struct MasterFade {
  std::int32_t direction = 0;
  std::int32_t count = 0, step = 0;
};

// The reverb depths the first view's course node gave (the two words at gp - 0x5620): written by 0x29F3A0 once a tick and read by nothing in the closure of the cars' sound; kept so that
// the state holds the game's words (V4 compares them).
struct NodeReverb {
  std::uint32_t first = 0, second = 0;
};

// What the main loop's sound call keeps: the fade, whether the race's sound is on (the word at gp - 0x62AC), the byte that lets every car sound its marks and the last reverb depths.
struct CarSoundState {
  MasterFade fade;
  std::int32_t running = 0;
  std::int32_t marksEverywhere = 0;  // the byte at 0x1E36811, as a word: every car sounds its marks, not only those near the first listener (an option: written by 0x214D30 when a lap is made, D719)
  NodeReverb reverb;
};

// The sound's part of a car's record (the 0x90 bytes from 0x1E36820 a car, 20 of them): whether the car sounds, its model and class bytes (the rows of the engines' tables are
// picked by them), and what the hearing of the car by the listener writes from +0x60 (the car's motion a tick before, its distance, closing speed, offsets, pan, pitch offset
// and the two loudness factors).
struct CarSoundRecord {
  core::Vec4 motion;
  float distance = 0, closing = 0, azimuth = 0, elevation = 0, loudness = 0, markLoudness = 0;
  std::int32_t pan = 0, pitchOffset = 0;
  std::uint8_t active = 0, model = 0, carClass = 0;
  std::uint8_t tailPadding = 0;  // not a field: the byte the alignment would leave unnamed, so that a copy, a comparison and a hash see it
};

// A listener's record (0x70 bytes from 0x1E37360, two of them; the player's second record, player_second_record.h, holds the words the player's code writes: whether the view is on
// (`listenerSet`), its node, the marker of a landing or contact it noted (`restart`: 99 a landing, 0xFF none) and the value the tyres read as the listener's speed (`lift`)): the place
// and velocity the camera stored (0x2169E0), where the listener was a tick before, the view's angles, the cut and shot notices of the demo camera (cleared by the sound), and the
// half-extents of the view's box.
struct SoundListener {
  core::Vec4 position, previous, velocity;
  float elevationAngle = 0, angle = 0, halfWidthAngle = 0, halfHeightAngle = 0;
  std::uint8_t flag = 0, jingle = 0;
  std::array<std::uint8_t, 2> tailPadding{};
};

}  // namespace kamata::sim
