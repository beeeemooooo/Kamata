#pragma once
// The scenery's step with its positional sound (docs/behaviour/scenery-objects.md 7): `0x239740` and `0x23A290` as `stepScenery` steps them, with their calls of `0x2A1DA0` and `0x2A2398` made on the state's
// sound tables (scenery_sound.h). The scenery is the view side's (`ViewRun::scenery`); its sound is the state's: the voices it starts and moves are in `SimState::sound` and so in the state's hash, as the
// original's are in its memory (the draw that makes them runs after the tree, and the cars' sound of the next tick fades and flushes them). Only the step of a viewed tick calls it (the original's draw;
// the coupling is register row D2038).
#include "sim/camera_state.h"
#include "sim/scenery.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// One field of the scenery (`stepScenery`) with the sound calls on the state: the first listener is `listener`, the pose the camera stored this tick (0x2169E0 runs before the draw), its flag the state's
// (`PlayerSecondRecord::listenerSet`); the emitter's memory and the birds' draws are the pool's (`SceneryPool::sound`, `SceneryPool::random`). A run whose sound does not hear places
// (`SoundData::hearsPlaces`: no table, or the V1 layer's data with no cars' constants) steps the scenery with no sound.
void stepSceneryWithSound(SceneryPool& pool, const SceneryData& scenery, const SceneryInput& input, SimState& state, const SimData& data, const ListenerPose& listener);

}  // namespace kamata::sim
