// The cars' sound in the tick over a state of the default preset (src/sim/car_sound_step.h; docs/behaviour/car-sound.md 4.4, D68): a run with no table of sounds, and a run with a table
// but no cars' constants (`CarSoundData::loaded` is 0), has no cars' sound: the tick changes no byte of the state and hands out no event, whatever the listener it is given. The
// stage over made data is checked by V4 (tests/v4/v4_sound_cars.cpp) against the oracle.
#include <cstdint>
#include <cstdio>
#include <memory>

#include "check.h"
#include "sim/car_sound_step.h"
#include "sim/sim_data.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sim_state.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

CarSoundInput listenerAway() {
  CarSoundInput input;
  input.listener.position = {10.0f, 2.0f, -30.0f, 1.0f};
  input.listener.velocity = {1.0f, 0.0f, 2.0f, 0.0f};
  input.listener.direction = {0.1f, 0.2f, 0.0f, 0.0f};
  input.chaseCamera = true;
  input.focalLength = 400.0f;
  return input;
}

void withoutConstants() {
  auto state = std::make_unique<SimState>();
  state->sound.listeners[0].flag = 1;  // something the stage would clear, were it to run
  state->sound.carRecords[0].active = 1;
  const std::uint64_t before = stateHash(*state);
  Events events;
  auto data = std::make_unique<SimData>();
  stepCarSoundTick(*state, *data, listenerAway(), events);  // no table of sounds at all
  CHECK(stateHash(*state) == before && events.sound.empty());
  data->sound.enabled = true;  // a table, and no constants of the cars' sound
  CHECK(data->sound.cars.loaded == 0);
  stepCarSoundTick(*state, *data, listenerAway(), events);
  CHECK(stateHash(*state) == before && events.sound.empty());
}


// The music's level follows the options while an announcer sound is the noted one (0x2A0590, mode 0), unless the game's word `SoundGlobals::musicHeld` is 1: ramp 2's fade raises
// it and `raiseSoundRamp` of ramp 2 clears it (D724). Through the whole tick, with the ramp's own record as the witness.
void theMusicIsHeldByRampTwosFade() {
  auto data = std::make_unique<SimData>();
  data->sound.enabled = true;
  data->sound.cars.loaded = 1;
  data->sound.rampLevels.selector[2] = 1;   // the options' setting of the music ramp and the level it picks (one set of words: `soundLevelOptionsOf`)
  data->sound.rampLevels.table[2][1] = 0x4000;
  auto sim = std::make_unique<SimState>();
  sim->sound.globals.soundId = 0x136;   // an announcer sound is the one the game noted
  StateSoundTables tables(sim->sound, data->sound);
  Events events;

  stepCarSoundTick(*sim, *data, listenerAway(), events);
  CHECK(tables.ramp(2).active == 1 && tables.ramp(2).target == 0x4000 && sim->sound.globals.musicHeld == 0);  // moves toward the options' level

  *sim = SimState{};
  sim->sound.globals.soundId = 0x136;
  fadeSoundRamp(tables, 2, 9);
  CHECK(sim->sound.globals.musicHeld == 1);
  tables.ramp(2).active = 0;  // only the held word keeps the tick from moving it now
  stepCarSoundTick(*sim, *data, listenerAway(), events);
  CHECK(tables.ramp(2).active == 0 && tables.ramp(2).target == 0 && tables.ramp(2).counter == 10);

  raiseSoundRamp(tables, data->sound.rampLevels, 2, 9);
  CHECK(sim->sound.globals.musicHeld == 0);
  tables.ramp(2).active = 0;
  tables.ramp(2).counter = 0;
  stepCarSoundTick(*sim, *data, listenerAway(), events);
  CHECK(tables.ramp(2).active == 1 && tables.ramp(2).target == 0x4000 && tables.ramp(2).counter == 0x1F);
}

}  // namespace

int main() {
  withoutConstants();
  theMusicIsHeldByRampTwosFade();
  if (g_failures == 0) std::printf("car sound step tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
