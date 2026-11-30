#pragma once
// The car a view follows, as the race camera, its modes and the sound's listener read it (`Race::allCars[view]`; camera_stage.h, camera_modes.h).
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

// The words of the car the camera and the listener read. The footprint's corners are in the car's own frame, z along the car.
struct CameraCar {
  core::Vec4 bodyPosition;     // +0x0
  core::Vec4 carPosition;      // +0x10
  core::Vec4 angles;           // +0x20
  core::Vec4 velocity;         // +0xD0
  float footprintFront = 0;    // +0x58, the z of the first corner of the footprint (`CarBody::footprint[0]`): the front corner, +2.2 at the stock cars (observed)
  float footprintRear = 0;     // +0x78, the z of the third corner (`footprint[2]`): the rear corner, -2.3
  std::uint32_t node = 0;      // +0x1BC, the whole word: the chase camera's probe starts its segment search there; the listener's node is its low half (`storeListenerWords`)
  float lateral = 0;           // +0x1CC: the chase camera's probe frame is made forwards when it is below zero
};

}  // namespace kamata::sim
