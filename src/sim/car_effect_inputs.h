#pragma once
// What the cars' effect functions read of the game's two records, as values (docs/behaviour/car-sound.md 3, slice Q3c-4): a car's sound record (0x90 bytes at 0x1E36820 and its
// tail from +0x60, which the hearing of the car by each listener writes: `CarSoundCalls::hear`) and a listener's record (0x70 bytes at 0x1E37370). Only the fields the effects read, by meaning;
// no layout. The roles are assumed from the arithmetic.
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

// A car's sound record, as one listener hears it.
struct EffectCar {
  std::uint8_t active = 0;          // +0: the car sounds (the loops over the cars skip a car whose byte is zero)
  std::uint8_t model = 0;           // +1 (the engine's rows are picked by it and the class byte)
  std::uint8_t carClass = 0;        // +2 (the engine's rows are picked by the model and this byte)
  std::uint8_t engineSet = 0;       // +3: the set of the engine's layers that sounds
  float level = 0;                  // +4: the snapshot's level (the engine's volume reads it)
  std::uint16_t revs = 0;           // +8: the engine's revs
  std::uint16_t node = 0;           // +0xA: the course node the car is in
  std::uint16_t previousNode = 0;   // +0xC
  core::Vec4 position, velocity;    // +0x10, +0x30
  float heading = 0;                // +0x24: the car's heading, as the cone of its sound is measured from it
  float speed = 0;                  // +0x40
  std::uint8_t kind = 0;            // +0x49: 2 and 3 sound the car's own voices, 3 its wind too
  std::uint16_t bodyPitch = 0, bodyVolume = 0;  // +0x4A, +0x4C: the pitch and volume of the car's own voices
  std::uint8_t wheels = 0;          // +0x48: the surfaces under the wheels (the low nibble the kind of road, bit 4 the left wheels and bit 5 the right on it)
  std::uint8_t surface = 0;         // +0x4E: what the wheels are on (1 and 2 are the kinds the surface sound tells apart)
  std::uint8_t mark = 0;            // +0x4F: the strength of a mark (a slide, a bump) waiting to be sounded; the sound clears it
  core::Vec4 motion;                // +0x60: the car's motion for the hearing of cars against each other (a velocity less the other's gives the closing)
  float damp = 0;                   // +0x50: how damp the car is (the rain's sound is the share of it that is not)
  float distance = 0;               // +0x70: the car's distance from the listener (0x2A1748)
  float closing = 0;                // +0x74: how fast it closes (the Doppler step's relative speed)
  float azimuth = 0, elevation = 0;  // +0x78, +0x7C: its direction from the listener's view: the heading's offset (the hearing's `viewDelta`) and the elevation
  std::int32_t pitchOffset = 0;     // +0x84: the pitch word the hearing of the car moved its sound by (the Doppler step)
  std::int32_t pan = 0;             // +0x80: its pan as the listener hears it
  float loudness = 0;               // +0x88
  float markLoudness = 0;           // +0x8C
};

// What `EffectListener::noted` holds when nothing is noted, and when a landing is (any other value is the number of the car contacted).
inline constexpr std::uint8_t kNotedNone = 0xFF, kNotedLanding = 0x63;

// A listener's record.
struct EffectListener {
  bool active = false;              // the byte 0x10 before +0: the view is on (the main loop's sound call works on the listeners whose byte is 1)
  core::Vec4 position;              // +0
  core::Vec4 previous;              // +0x10: where the listener was a tick before
  core::Vec4 velocity;              // +0x30: its velocity (the hearing's)
  float elevationAngle = 0;         // +0x20: the view's angle about the horizontal (the hearing's offset of the elevation)
  float angle = 0;                  // +0x24: the view's angle
  float speed = 0;                  // +0x40: the car the view follows, its speed
  std::uint16_t node = 0;           // +0x44: its course node
  std::uint8_t noted = 0;           // +0x48: the contact or landing the listener noted for the sound (the player's second record's `restart`): kNotedLanding, kNotedNone, else the car the view is against
  std::uint8_t flag = 0;            // +0x49: set when the listener jumped (its velocity is then the still vector); the main loop's sound call clears it
  std::uint8_t jingle = 0;          // +0x4A: the replay's jingle that is asked (0x29F558)
  float halfWidthAngle = 0, halfHeightAngle = 0;  // +0x4C, +0x50: the angles the half-width and the half-height of the view's box make (the edge of the view)
};

}  // namespace kamata::sim
