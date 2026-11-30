#pragma once
// Placing a car on the grid (docs/behaviour/setup-and-seed.md 6.3, batch S3b): 0x219C18 puts the car at its slot of the start line (position and heading
// from the start-line block the course holds, the height from the course under it, the pitch from the way the course runs there, the segment the car is
// in) and ends in 0x20C230, which sets the car's key (its distance along the course from the start node) and runs the frames of the slope (0x2020B8, a
// stage of group B: a callee here). The arithmetic is the original's, in its order; the roles of the words are assumed (the start-line block is disc data:
// StartGrid below).
//
// The stages are functions of the car, the start line, the course (two lookups of its nodes) and `Callees`, the three functions of the tree they call
// (simstate.md 7.3), in the order they are called:
//   heightAt(position, node)       0x20AD40   the height of the course under the position, searching from `node` (a lookup stage, lookup_stage.h)
//   locate(point, node, limit)     0x20AFB0   the segment the point is in, walking from `node` for at most `limit` moves (segment_locate.h)
//   slopeFrames(car)               0x2020B8   the car's frames from the slope (car_frame_stage.h): the callee takes the car the stage holds
// A course of no nodes is the original's `break 7` (a division by zero): the stage stores nothing and returns false (ours, simstate.md 7.4). A segment a
// callee returns or a start node outside the course would make the walk of 0x20C230 run for ever: the stage refuses them too (ours), after the words it has
// already stored (a refusal after the slot step is a failed set-up, not a state to go on from).
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/angle.h"
#include "core/atan.h"
#include "core/convert.h"
#include "core/math_library.h"
#include "core/trig.h"
#include "core/vec4.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/race.h"
#include "sim/start_grid_record.h"

namespace kamata::sim {

// What the original reads of the course and the race record: the number of nodes (a word of the data section, gp - 0x592C), whether the course runs reverse
// (hub +0x10) and the node the keys count from (hub +0x20).
struct PlacementWorld {
  std::int32_t nodeCount;
  bool reverse;
  std::int32_t startNode;
};

// The floats of the game's data section the placement reads (gp - 0x7978 .. - 0x7954). The values are the oracle's, the same in every snapshot. The wraps
// the original does with them (above pi lose 2 pi, below -pi gain 2 pi) are `core::wrapOnce`: the data holds pi, 2 pi and -pi there (checked against the
// disc's ELF by the review of this change).
struct PlacementConstants {
  float headingBias;           // added to a slot's heading before it is wrapped
  float reverseBias;          // added to the heading on a course that runs reverse (pi: the original uses one word as bias and as the wrap's bound)
  float sideReach;             // added to the car's half width to move it off the line along the heading
  std::int32_t locateMoves;    // the moves the walk to the car's segment may make (30, a literal of the code)
};
inline constexpr PlacementConstants kGamePlacementConstants = {core::kHalfPi, core::kPi, 0.2f, 30};
static_assert(kGamePlacementConstants.reverseBias == core::kPi, "the reverse bias is the bound of the wrap that follows it");

// 0x20C230: the car's segment is found again from where it stands, and its key is minus the lengths of the segments walked from the start node to it:
// upwards from the start node, included, to the segment, included, when the course's direction word (`PlacementWorld::reverse`) is zero, and downwards
// from the node before the start node to the segment, included, when it is not (that loop runs at least once: a car on the start node walks the whole
// ring). Then the frames of the slope. `lengthAt(node)` is the first word of the course's record of the segment.
template <class LengthAt, class Callees>
[[nodiscard]] bool placeKey(Car& car, const PlacementWorld& world, const PlacementConstants& constants, LengthAt&& lengthAt, Callees&& callees) {
  const std::int32_t count = world.nodeCount;
  if (count <= 0 || world.startNode < 0 || world.startNode >= count) return false;
  const std::int32_t segment = callees.locate(car.carPosition, static_cast<std::int32_t>(car.node), constants.locateMoves);
  if (segment < 0 || segment >= count) return false;
  car.node = static_cast<std::uint32_t>(segment);
  car.previousNode = static_cast<std::uint32_t>(segment);
  std::int32_t at = world.startNode, key = 0;
  if (!world.reverse) {
    key = core::subtractWrapped(0, lengthAt(at));
    while (at != segment) {
      at = core::addWrapped(at, 1) % count;
      key = core::subtractWrapped(key, lengthAt(at));
    }
  } else {
    do {
      at = core::addWrapped(at, -1);
      at = core::addWrapped(at, count) % count;
      key = core::subtractWrapped(key, lengthAt(at));
    } while (at != segment);
  }
  car.lastKey = static_cast<std::uint32_t>(key);
  car.segmentKey = static_cast<std::uint32_t>(key);
  car.travelled = 0;
  callees.slopeFrames(car);
  return true;
}

// 0x219C18: the car goes to slot `slot` of the start line. `pointAt(node)` is the start of a course segment (a vector), `lengthAt(node)` its first word.
template <class PointAt, class LengthAt, class Callees>
[[nodiscard]] bool placeCar(Car& car, const CarBody& body, std::int32_t slot, const StartGrid& grid, const PlacementWorld& world, const PlacementConstants& constants,
                            PointAt&& pointAt, LengthAt&& lengthAt, Callees&& callees) {
  const std::int32_t count = world.nodeCount;
  if (count <= 0 || slot < 0 || slot >= static_cast<std::int32_t>(grid.slots.size())) return false;
  const StartSlot& place = grid.slots[static_cast<std::size_t>(slot)];
  car.carPosition = {place.x, 0.0f, place.z, 1.0f};
  car.angles.y = core::wrapOnce(place.heading + constants.headingBias);

  std::int32_t node = core::addWrapped(grid.firstWord, grid.secondWord);
  for (std::int32_t i = 0; i < slot; ++i) node = core::addWrapped(node, grid.gaps[static_cast<std::size_t>(i)]);
  node = core::addWrapped(node, count) % count;
  car.node = static_cast<std::uint32_t>(node);

  const float height = callees.heightAt(car.carPosition, node);
  car.carPosition.y = (height + body.rideBias) - body.wheels[0].lift;

  if (world.reverse) {
    car.angles.y = core::wrapOnce(car.angles.y + constants.reverseBias);
  }
  const float heading = car.angles.y;
  car.carPosition.x = car.carPosition.x + core::gameSin(heading) * (body.footprint[1].z + constants.sideReach);
  car.carPosition.z = car.carPosition.z - core::gameCos(heading) * (body.footprint[1].z + constants.sideReach);
  car.bodyPosition = core::scale(car.carPosition, body.rideScale);

  const std::int32_t step = world.reverse ? 1 : -1;
  const std::int32_t next = core::addWrapped(core::addWrapped(node, step), count) % count;
  const core::Vec4 along = core::subtract(pointAt(next), pointAt(node));
  // (the original falls back to the library's sqrtf, 0x2CBC88, when the instruction gives a NaN: only a NaN input does)
  const float flat = core::squareRootInstruction(along.x * along.x + along.z * along.z);
  car.angles.x = core::arctangent2(along.y, flat, core::MathLibraryMode::Xopen).value;

  const std::int32_t found = callees.locate(car.carPosition, node, constants.locateMoves);
  if (found < 0 || found >= count) return false;  // (ours; the car is left written up to here: a refusal after the slot step is a failed set-up)
  car.previousNode = static_cast<std::uint32_t>(found);
  car.node = static_cast<std::uint32_t>(found);
  return placeKey(car, world, constants, lengthAt, callees);
}

}  // namespace kamata::sim
