#pragma once
// 0x206388 over the car record: how much the course turns in the stretch ahead of a computer-driven car (look_ahead.h has the arithmetic). The fields it
// reads and writes are named in docs/behaviour/car-fields.tsv; two of the names are the pulse's, for words the pulse and this share: `pulseValue` is the
// spread of the first table's steps and `pulseMode` picks the table.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/look_ahead.h"

namespace kamata::sim {

// The game's words: whether the car drives up the node numbers (the reverse word) and the number of nodes. The kernel's precondition (look_ahead.h) is a course of more nodes than the
// look-ahead reaches back (41); the original traps on none, the V1 thunk does the same before it reads the car, and the course loader will check the rest.
struct LookAheadGlobals {
  bool ascending;
  std::int32_t nodeCount;
};

// `laneAt(index)` is the first table's step (the lane table) and `nodeAt(index)` the second's (the course nodes); they are pure lookups. `dt` is the time step.
template <class LaneAt, class NodeAt>
void stepCarLookAhead(Car& car, const LookAheadGlobals& globals, float dt, LaneAt laneAt, NodeAt nodeAt) {
  LookAheadInputs in{};
  in.speed = car.speed;
  in.targetAngle = car.targetAngle;
  in.carAngle = car.heading;
  in.ascending = globals.ascending;
  in.node = static_cast<std::int32_t>(car.node);
  in.nodeCount = globals.nodeCount;
  in.mode = static_cast<std::int32_t>(car.pulseMode);
  in.spread = car.pulseValue;
  in.lateral = car.lateral;
  in.dt = dt;
  const LookAheadResult out = lookAhead(in, laneAt, nodeAt);
  car.distance = out.distance;
  car.leftTurn = out.leftTurn;
  car.rightTurn = out.rightTurn;
  car.total = out.total;
  car.largest = out.largest;
  car.scaledTurn = out.scaled;
}

}  // namespace kamata::sim
