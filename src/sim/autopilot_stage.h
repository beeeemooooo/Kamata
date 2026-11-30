#pragma once
// 0x211388 over the car record: the autopilot of a player's car (autopilot_steer.h has the arithmetic; the aim is aim_stage.h's nodeAimInputs). The
// fields are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/aim_stage.h"
#include "sim/autopilot_steer.h"
#include "sim/car_record.h"

namespace kamata::sim {

// The game's words of 0x211388: the low half of the word that says which way the course runs (the car takes it as its own direction), the number of
// nodes and the float the car's sideways value is scaled by while it aims.
struct AutopilotGlobals {
  std::uint16_t courseDirection;
  std::int32_t nodeCount;
  float widthScale;
};

// The car's own pad word: the high half of the word at +0xE48 (`pulsePlanned`: the computer driver's flag of a planned pulse and the autopilot's pad word
// share the bytes; a player's car runs only one of them). Its low byte is the steering byte.
inline std::uint16_t autopilotPadWord(const Car& car) { return static_cast<std::uint16_t>(car.pulsePlanned >> 16); }
inline void setAutopilotPadWord(Car& car, std::uint16_t word) { car.pulsePlanned = (car.pulsePlanned & 0xFFFFu) | (static_cast<std::uint32_t>(word) << 16); }

// 0x211388 for the car of a player: its direction takes the course's, the aim is taken 18 nodes ahead with its sideways value scaled, and the steering
// byte of its own pad word follows (autopilot_steer.h); the flag bits of the word are cleared. The pointer to the car's pad word that the original also
// stores in the player's pad slot is the caller's (the slot is the race's, not the car's). Returns false on a course of no nodes; the direction is stored by
// then, as in the original.
template <AimCourse Course, class Table, class GroundAt>
bool stepCarAutopilot(Car& car, const AutopilotGlobals& globals, Course&& course, Table table, GroundAt groundAt) {
  car.movingAlong = globals.courseDirection;
  if (globals.nodeCount == 0) return false;
  const std::uint16_t word = autopilotPadWord(car);
  const std::int8_t steering = autopilotSteering(nodeAimInputs(car, kAutopilotLookAhead, globals.nodeCount, course), globals.widthScale, car.travelAngle,
                                                 static_cast<std::int8_t>(word & 0xFFu), table, groundAt);
  setAutopilotPadWord(car, clearAutopilotPadFlags(static_cast<std::uint16_t>((word & 0xFF00u) | static_cast<std::uint8_t>(steering))));
  return true;
}

}  // namespace kamata::sim
