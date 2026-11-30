#pragma once
// The words of the game's data that the forces on a car's body read (0x202708), named once (docs/behaviour/simstate.md 7.6): the sixteen constants
// below gp; the course's words (the slipstream's strength, the rubber band, the direction) and the race's mode and count are the world's (world_reader.h).
#include <cstdint>

#include "globals_fields.h"
#include "sim/forces_stage.h"
#include "world_globals.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kKindTable = 0x2E22D0;  // a float for each surface kind (static data of the game)
inline constexpr std::uint32_t kRubberBandSwitch = world::kCourse + 0x368;   // nonzero: the catch-up boost counts
inline constexpr std::uint32_t kSlipstreamStrength = world::kCourse + 0x36C;  // a float
inline constexpr std::uint32_t kWorldCount = world::kWorld + 0xC;

inline sim::BodyForcesConstants bodyForcesConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const auto global = [&](std::uint32_t below) { return call.readFloat(gp - below); };
  sim::BodyForcesConstants setup{};
  setup.slipstream = {global(0x7DDC), global(0x7DD8), global(0x7DD0), global(0x7DD4)};
  setup.catchUp = {global(0x7DCC), global(0x7DC8)};
  setup.drag = {global(0x7DC4), global(0x7DC0), global(0x7DBC)};
  setup.rolling = {global(0x7DB8), global(0x7DB4), global(0x7DB0)};
  setup.landingLift = global(0x7DAC);
  setup.landingWheelAdd = global(0x7DA8);
  setup.torqueFactor = global(0x7DA4);
  setup.damping = {global(0x7DA0), global(0x7D9C)};
  return setup;
}

}  // namespace kamata::v1::globals
