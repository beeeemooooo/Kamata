#pragma once
// Which cars the draw hands to the car pass (docs/behaviour/draw-select.md 3; ledger `docs/ledger/select-ledger.tsv`): 0x218968, one view, hands cars to 0x201540, whose first act
// is to store 1 in the car's particle permission (+0xD7E, `Car::particlesAllowed`). A pure function over the words the original reads; nothing here knows an address.
// Every car of the computer list goes; the viewer too unless the viewer is lit by 0x22AC88 alone, which is the case when the game is racing (mode above 0) and the camera is
// the driver's seat (camera mode 0, or the look-back pose on). `viewer` and the entries of `others` are pool indices. A car the draw does not hand over keeps its permission as
// the update left it (the tree clears it every tick, 0x2045B0).
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/race.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

struct ParticleViewInput {
  std::int32_t gameMode = 0;
  std::int32_t cameraMode = 0;       // 0x1DC0B14
  bool lookBackPose = false;         // 0x1DC0B2C
  std::int32_t viewer = -1;          // the car of view 0
  std::array<std::int32_t, kMaxRaceCars> others{};
  std::int32_t otherCount = 0;
};

inline bool viewerIsHandedToCarPass(const ParticleViewInput& in) { return in.gameMode < 1 || (in.cameraMode != 0 && !in.lookBackPose); }

// The cars the draw hands to the car pass, in the order it hands them (the viewer first when it goes, then the computer list): pool indices.
struct HandedCars {
  std::array<std::int32_t, kMaxRaceCars + 1> cars{};
  std::int32_t count = 0;
};

inline HandedCars handedCarOrder(const ParticleViewInput& in) {
  HandedCars handed;
  const auto add = [&](std::int32_t car) {
    if (car < 0 || car >= kMaxRaceCars) throw SimFault("draw select 0x218968: a car the draw hands over is not in the pool");
    handed.cars[static_cast<std::size_t>(handed.count++)] = car;
  };
  if (viewerIsHandedToCarPass(in)) add(in.viewer);
  if (in.otherCount < 0 || in.otherCount > kMaxRaceCars) throw SimFault("draw select 0x218968: more other cars than the pool holds");
  for (std::int32_t i = 0; i < in.otherCount; ++i) add(in.others[static_cast<std::size_t>(i)]);
  return handed;
}

// The cars of an order as a mask by pool index.
inline std::array<bool, kMaxRaceCars> handedMask(const HandedCars& order) {
  std::array<bool, kMaxRaceCars> handed{};
  for (std::int32_t i = 0; i < order.count; ++i) handed[static_cast<std::size_t>(order.cars[static_cast<std::size_t>(i)])] = true;
  return handed;
}

inline std::array<bool, kMaxRaceCars> handedToCarPass(const ParticleViewInput& in) { return handedMask(handedCarOrder(in)); }

}  // namespace kamata::sim
