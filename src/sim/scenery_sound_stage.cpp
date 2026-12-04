#include "sim/scenery_sound_stage.h"

#include "sim/scenery_sound.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {
namespace {

// `ScenerySoundCalls` over the state's sound and the pool: each call is the kernel's with the tables, the generator and the voice start the cars' sound uses (car_sound_step.cpp), and the pool's
// memory and stream.
class StateScenerySounds final : public ScenerySoundCalls {
 public:
  StateScenerySounds(SimState& state, const SimData& data, SceneryPool& pool, const ScenerySoundWorld& world)
      : tables_(state.sound, data.sound), random_(state.libraryRandom), data_(data), pool_(pool), world_(world) {}

  void emit(std::int32_t word, const core::Vec4& place) override {
    const auto panTable = [this](std::uint32_t weight) { return data_.sound.panWeight(weight); };
    const auto start = [&](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
      startSound(tables_, group, pitch, volume, pan, flag, handle, ramp, random_, panTable);
    };
    emitScenerySound(tables_, pool_.sound, world_, word, place, pool_.random, random_, panTable, start);
  }

  void stop(std::int32_t word) override { fadeScenerySound(tables_, word); }

 private:
  StateSoundTables tables_;
  LibraryRandomView random_;
  const SimData& data_;
  SceneryPool& pool_;
  const ScenerySoundWorld& world_;
};

}  // namespace

void stepSceneryWithSound(SceneryPool& pool, const SceneryData& scenery, const SceneryInput& input, SimState& state, const SimData& data, const ListenerPose& listener) {
  if (!data.sound.hearsPlaces()) {
    stepScenery(pool, scenery, input);
    return;
  }
  const ScenerySoundWorld world{.cars = data.sound.cars,
                                .factors = scenery.sound,
                                .soundMode = state.sound.course.soundMode,
                                .listenerOn = state.playerSeconds[0].listenerSet == 1,
                                .listener = {listener.position, listener.velocity},
                                .listenerAngle = listener.direction.y,
                                .reverb = static_cast<std::int32_t>(state.sound.carSound.reverb.first)};
  StateScenerySounds sounds(state, data, pool, world);
  stepScenery(pool, scenery, input, sounds);
}

}  // namespace kamata::sim
