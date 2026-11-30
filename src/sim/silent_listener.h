#pragma once
// 0x2169E0(0, 0), the branch of a silent state (the word 0x1DC0BD8 set: the attract's demo and a replay), whose camera is the demo camera's (0x2413D8). The race's and the flyover's branches are `storeListener` and
// `storeFlyoverListener` (camera_stage.h). The branch tests 0x241C08 (`demoShotShows`): while a shot makes the picture the listener is the camera's own eye with no speed and the flag's node is the shot's (0x241BB8(1)),
// otherwise it is the car of the race's first place in the car table (0x1DBFD54[0], `Race::allCars[0]`: the call's second argument is 0, so not the car the demo camera follows). The direction is the camera's angles negated
// in both. Throws `SimFault` when the first place names no car of the pool.
#include "sim/camera_state.h"
#include "sim/demo_camera_state.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The flag and node words (`PlayerSecondRecord::listenerSet`, `listenerNode`) the tree reads in the next tick (the sparks' trigger, D446).
void storeSilentListenerSpot(SimState& state, const DemoCameraState& demo);

// The pose the cars' sound reads in the next tick (the table at 0x1E37360, entry 0: 0x1E37370, 0x1E37390, 0x1E373A0), from the camera the demo camera posed this tick: `storeSilentListenerPose` chooses the branch
// and takes the car from the state. The two branches are pure on their own (the lockstep feeds them from the oracle's memory): `shotListenerPose` while a shot shows, `carListenerPose` over the first place's car's
// place (+0x10) and speed (+0xD0) otherwise.
ListenerPose shotListenerPose(const CameraState& camera);
ListenerPose carListenerPose(const CameraState& camera, const core::Vec4& carPosition, const core::Vec4& carVelocity);
void storeSilentListenerPose(ListenerPose& listener, const SimState& state, const CameraState& camera, const DemoCameraState& demo);

// The demo camera's two notice bytes are the listener record's own (0x1E373B9 and 0x1E373BA: `SoundListener::flag` and `jingle`): the camera sets them, the cars' sound reads and clears them. Only
// `stepSilentRaceTick` (race_run.h) uses these, around the cars' sound of a demo's or a replay's tick: it lends them to the record before and takes them back after.
void lendNotices(SimState& state, const DemoCameraState& demo);
void takeNoticesBack(DemoCameraState& demo, const SimState& state);

}  // namespace kamata::sim
