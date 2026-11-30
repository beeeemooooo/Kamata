#pragma once
// The update of one car, in the two forms the game has: a player's car (0x204488) and a computer driver's (0x207268). Each is a sequence of the
// functions of the tree on the car, in the order of the original (docs/behaviour/simstate.md 7.3.1, 8.6): the stage decides nothing but the one
// branch of the computer driver's (car_update.h `computerDriven`, by the game's mode word, which the caller passes: the original reads it after the clear
// of the work record, which writes nothing else) and calls the members of `Callees` in the order listed. The original starts each update by clearing the work
// record (0x2D5DB0); that call is not a member here: no stage reads a word another left (docs/behaviour/scratch-census.md), so each stage of `sim::step` holds its
// own zero record. The
// car is a ref the stage passes on unresolved, as the root's stage does (update_stage.h): a callee knows what it names (a guest pointer in V1, an index
// plus one in `sim::step`). The members are named after what each function does:
//
//   spreadOverWheels(car)  0x207F38   the direction the car keeps spread over its four wheels
//   springDampers(car)     0x208AC8   the four wheels' springs and dampers
//   corneringPush(car)     0x2023E0   (a player's car only)
//   lateralPush(car)       0x204A80   (a computer driver's car only)
//   bodyForces(car)        0x202708   the forces on the body, with the second argument zero
//   carBody(car)           0x203560   the body's step
//   edgeContact(car)       0x20B850   the contact with the course's edge
//   slopeFrames(car)       0x2020B8   the frames from the slope
//   sparkTrigger(car)      0x203BD0   the sparks' trigger
//   wheelParticles(car)    0x203CF8   the wheels that ask for a particle
//   dumpTimer(car)         0x209658   the dump timer
//   nodeState(car)         0x204338   the bits of the node the car is on
//   playerFlags(car)       0x203DF0   the flags of the car's player (a computer driver's update ends by jumping into it: nothing follows)
//   carCountdown(car)      0x204170   the car's countdown (a player's update ends by jumping into it: nothing follows)
// and, for the computer driver's two sequences:
//   lanePlanning(car) 0x205FE8, pulse(car) 0x206158, lookAhead(car) 0x206388, driverInput(car) 0x206C98, clutchLoad(car) 0x206EC0,
//   followAim(car) 0x207060, excursion(car) 0x206A18 (the longer sequence, game mode 2 or more) and revBand(car) 0x206B78, clutchLoad(car) (the shorter).
// The symbol of 0x207268 also holds a function at 0x207360 that nothing calls (the generated code has no entry for it): not converted.
#include <cstdint>

#include "sim/car_update.h"

namespace kamata::sim {

template <class Callees>
void stepPlayerCarUpdate(std::uint32_t car, Callees&& callees) {
  callees.spreadOverWheels(car);
  callees.springDampers(car);
  callees.corneringPush(car);
  callees.bodyForces(car);
  callees.carBody(car);
  callees.edgeContact(car);
  callees.slopeFrames(car);
  callees.sparkTrigger(car);
  callees.wheelParticles(car);
  callees.dumpTimer(car);
  callees.nodeState(car);
  callees.playerFlags(car);
  callees.carCountdown(car);
}

// `gameMode` is the game's mode word (the race record's `gameMode`).
template <class Callees>
void stepComputerCarUpdate(std::uint32_t car, std::int32_t gameMode, Callees&& callees) {
  if (computerDriven(gameMode)) {
    callees.lanePlanning(car);
    callees.pulse(car);
    callees.lookAhead(car);
    callees.driverInput(car);
    callees.clutchLoad(car);
    callees.followAim(car);
    callees.excursion(car);
  } else {
    callees.revBand(car);
    callees.clutchLoad(car);
  }
  callees.spreadOverWheels(car);
  callees.springDampers(car);
  callees.lateralPush(car);
  callees.bodyForces(car);
  callees.carBody(car);
  callees.edgeContact(car);
  callees.slopeFrames(car);
  callees.sparkTrigger(car);
  callees.wheelParticles(car);
  callees.dumpTimer(car);
  callees.nodeState(car);
  callees.playerFlags(car);
}

}  // namespace kamata::sim
