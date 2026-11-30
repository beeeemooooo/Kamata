#pragma once
// The cars' sound over the simulation's state (car_sound_tick.h): what a tick runs after the pad step and before the sound flush when the run has sound (`SoundData::hasTable`), as
// the original's main loop does (0x29F990, then the flush 0x294F08). It reads the cars' sound records (`PlayerSoundRecord`, which the snapshot of the car writes, and the sound's
// part `SoundState::carRecords`), the camera's pose for the listener, the course and the constants of `SoundData::cars`, makes the voices, handles and keys of the cars' sound in
// `SoundState` (for the flush to turn into events) and the requests it makes (the announcer's queue, the crash's) as the game's other requests are made, handing their events to the
// tick's `Events`. D68: a run with no table of sounds makes none of it and draws nothing.
#include "sim/camera_state.h"
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// What the tick gives the cars' sound beside the state: the pose the camera stored for the listener at the end of the tick before (`CameraState::listener`: 0x2169E0), whether the
// camera is the chase camera (the mode word 0x1DC0B14 is 1: the engines' mix reads it) and the camera's focal length (the view's box).
struct CarSoundInput {
  ListenerPose listener;
  bool chaseCamera = false;
  float focalLength = 0;
};

CarSoundInput carSoundInputOf(const CameraState& camera);

// Runs the cars' sound for one tick (nothing without a table of sounds or without the loader's constants: `CarSoundData::loaded`). Throws `SimFault` when a table of the sound state or the data does not hold what the cars' sound names (an engine without a bank, a node outside
// the course).
void stepCarSoundTick(SimState& state, const SimData& data, const CarSoundInput& input, Events& events);

}  // namespace kamata::sim
