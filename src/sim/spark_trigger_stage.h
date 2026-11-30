#pragma once
// 0x203BD0 over the car and the players' second records (spark_trigger.h has the arithmetic and the roles): the car's wait runs down; a fast car with
// wheels down near a listener in use throws a burst of sparks backwards from its position and waits again. The burst is the game's (0x2A2CD8): the stage asks for it
// through `startBurst(origin, direction)`, the last thing it does, with the car's wait already stored. The burst draws from the library's random state and never writes
// the car or the records; the simulation emits it as an event (`BoundTree::sparkTrigger`, D450) and keeps no slot.
#include <array>
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/effects.h"
#include "sim/course.h"
#include "sim/player_second_record.h"
#include "sim/spark_trigger.h"

namespace kamata::sim {

// `nodeCount` is the course's node count (`World::nodeCount`, not the key ring `World::ring`).
template <class StartBurst>
void stepCarSparkTrigger(Car& car, const std::array<PlayerSecondRecord, kPlayerSecondRecords>& listeners, const SparkTriggerConstants& constants,
                         std::int32_t nodeCount, StartBurst&& startBurst) {
  car.sparkWait = sparkWaitAfterTick(car.sparkWait);
  if (!sparkBurstAllowed(static_cast<std::int32_t>(car.wheelCounts.floorHits), car.sparkWait, car.speed, constants.speedLimit)) return;
  bool near = false;
  for (const PlayerSecondRecord& listener : listeners) {
    if (listener.listenerSet == 0) continue;
    near = near || sparkListenerNear(ringDifference(listener.listenerNode, static_cast<std::int32_t>(car.node), nodeCount), nodeCount);
  }
  if (!near) return;
  car.sparkWait = kSparkWait;
  const SparkBurstArguments burst = sparkBurstArguments(car.bodyPosition, car.velocity, car.groundHeight);
  startBurst(burst.origin, burst.direction);
}

}  // namespace kamata::sim
