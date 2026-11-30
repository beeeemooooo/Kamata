#pragma once
// What the steps that end in a particle or a pulse (sim/dump_timer_stage.h, pulse_target_stage.h, excursion_stage.h) need from outside the car, for a
// V1 thunk (behaviour/simstate.md 7.3.2). The game's first random stream is a record in flight, like the car: read at the start, stored by `flush`
// when a draw changed it, read again by `reload` after a function that may have drawn. The particles and the pulse set-up are the port's guest helpers
// (particle_record.h, pulse_record.h) run in this process between a flush of the car and of the stream and a reload of the stream; a spawn writes the
// particle ring, its slot words and the stream, never the car, so only the pulse set-up reloads the car too.
#include "car_io.h"
#include "particle_record.h"
#include "pulse_record.h"

namespace kamata::v1 {

class FirstRandomInFlight {
 public:
  FirstRandomInFlight(Call& call, std::uint32_t car) : call_(call) {
    if (rangesOverlap(car, kCarBlockBytes, call.globalPointer() - random_memory::kFirstState, sizeof(std::uint32_t)))
      call.trap("the car and the game's random state share a byte: a stage would see two copies of the same bytes");
    reload();
  }
  sim::RandomStream& stream() { return stream_; }
  void flush() {
    if (stream_.state == loadedState_) return;
    random_memory::writeFirst(call_, stream_);
    loadedState_ = stream_.state;
  }
  void reload() {
    stream_ = random_memory::readFirst(call_);
    loadedState_ = stream_.state;
  }

 private:
  Call& call_;
  sim::RandomStream stream_{};
  std::uint32_t loadedState_ = 0;
};

// The particle sink of the stages: the particles of the car at `car`, drawing from the stream in flight (the stage passes that stream by reference).
class ParticleSpawns {
 public:
  ParticleSpawns(Call& call, CarInFlight& records, FirstRandomInFlight& random, std::uint32_t car) : call_(call), records_(records), random_(random), car_(car) {}

  void throwBodyBurst(sim::RandomStream& random) {
    around(random, [&] { throwBodyBurstFromCar(call_, car_); });
  }
  void spawnWheelParticle(int wheel, bool burst, sim::RandomStream& random) {
    around(random, [&] { spawnWheelParticleOnCar(call_, car_, static_cast<std::uint32_t>(wheel), burst); });
  }

 private:
  template <class Spawn>
  void around(sim::RandomStream& random, Spawn&& spawn) {
    if (&random != &random_.stream()) {
      call_.trap("a particle was asked to draw from a stream that is not the one in flight");
      return;
    }
    records_.flush();
    random_.flush();
    spawn();
    random_.reload();
  }

  Call& call_;
  CarInFlight& records_;
  FirstRandomInFlight& random_;
  std::uint32_t car_;
};

// 0x204DB8 on the car: the pulse set-up works on the car and draws from the stream, so both are flushed before it and read again after it.
inline void setUpPulseInFlight(Call& call, CarInFlight& records, FirstRandomInFlight& random, std::uint32_t car, int kind) {
  records.flush();
  random.flush();
  setUpPulseOnCar(call, car, static_cast<std::int32_t>(kind));
  random.reload();
  records.reload();
}

// The class's number of the dump timer's table: the fifth word of the class's row.
inline float dumpClassValue(Call& call, std::int32_t carClass) {
  return call.readFloat(particle_memory::kClassTable + static_cast<std::uint32_t>(carClass) * particle_memory::kClassStride + particle_memory::kClassValueInRow);
}

}  // namespace kamata::v1
