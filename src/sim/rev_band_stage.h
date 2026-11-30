#pragma once
// 0x206B78 over the car record: the computer driver's throttle band against the revs (rev_band.h has the arithmetic). The fields it reads and
// writes are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/rev_band.h"
#include "sim/world.h"

namespace kamata::sim {

// `engineOf(ref)` gives the engine data the car's `engineData` reference names (read as the original does, whatever the class).
template <class EngineOf>
void stepCarRevBand(Car& car, const CarBody& body, const World& world, EngineOf engineOf) {
  const EngineBand engine = engineOf(body.engineData);
  const RevBandState state{car.padWord, car.revThreshold, car.randomState};
  const RevBandInputs in{static_cast<std::int32_t>(body.carClass), world.gameMode, world.frameCounter, car.revs, engine.redline, engine.downshiftRevs,
                         world.carDrawDivisor};
  const RevBandState out = updateRevBand(state, in);
  car.padWord = out.padWord;
  car.revThreshold = out.threshold;
  car.randomState = out.randomState;
}

}  // namespace kamata::sim
