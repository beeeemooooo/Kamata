#pragma once
// The functions of the tree a car's update calls (sim/car_update_stage.h), as the registry runs them: each is a call with the car in a0 and nothing
// else the original does not set. Nothing is in flight in these thunks (the stage holds a ref, a guest pointer here), so there is nothing to store or
// reload between calls. The two updates share every member but the last, which each of them jumps into: `GuestCarCallees` is the common part and
// `PlayerCarCallees` / `ComputerCarCallees` add the ends.
#include <cstdint>

#include "globals_fields.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1 {

class GuestCarCallees {
 public:
  explicit GuestCarCallees(Call& call) : call_(call) {}

  // 0x2D5DB0 on the work record (the global at gp - 0x5928): the first 0xB50 bytes cleared.
  void clearWorkRecord() {
    call_.setArgument(0, globals::scratchAddress(call_));
    call_.setArgument(1, 0);
    call_.setArgument(2, world::kWorkRecordBytes);
    call_.call(0x2D5DB0);
  }

  void spreadOverWheels(std::uint32_t car) { run(0x207F38, car); }
  void springDampers(std::uint32_t car) { run(0x208AC8, car); }
  void corneringPush(std::uint32_t car) { run(0x2023E0, car); }
  void lateralPush(std::uint32_t car) { run(0x204A80, car); }
  void bodyForces(std::uint32_t car) {  // with the second argument zero
    call_.setArgument(1, 0);
    run(0x202708, car);
  }
  void carBody(std::uint32_t car) { run(0x203560, car); }
  void edgeContact(std::uint32_t car) { run(0x20B850, car); }
  void slopeFrames(std::uint32_t car) { run(0x2020B8, car); }
  void sparkTrigger(std::uint32_t car) { run(0x203BD0, car); }
  void wheelParticles(std::uint32_t car) { run(0x203CF8, car); }
  void dumpTimer(std::uint32_t car) { run(0x209658, car); }
  void nodeState(std::uint32_t car) { run(0x204338, car); }
  void lanePlanning(std::uint32_t car) { run(0x205FE8, car); }
  void pulse(std::uint32_t car) { run(0x206158, car); }
  void lookAhead(std::uint32_t car) { run(0x206388, car); }
  void driverInput(std::uint32_t car) { run(0x206C98, car); }
  void clutchLoad(std::uint32_t car) { run(0x206EC0, car); }
  void followAim(std::uint32_t car) { run(0x207060, car); }
  void excursion(std::uint32_t car) { run(0x206A18, car); }
  void revBand(std::uint32_t car) { run(0x206B78, car); }

 protected:
  void run(std::uint32_t address, std::uint32_t car) {
    call_.setArgument(0, car);
    call_.call(address);
  }
  void jump(std::uint32_t address, std::uint32_t car) {
    call_.setArgument(0, car);
    call_.tailCall(address);
  }

  Call& call_;
};

// A player's car: the player's flags are a call, and the update ends by jumping into the countdown (0x204170, the second entry of 0x204018).
class PlayerCarCallees : public GuestCarCallees {
 public:
  using GuestCarCallees::GuestCarCallees;
  void playerFlags(std::uint32_t car) { run(0x203DF0, car); }
  void carCountdown(std::uint32_t car) { jump(0x204170, car); }
};

// A computer driver's car: the update ends by jumping into the player's flags.
class ComputerCarCallees : public GuestCarCallees {
 public:
  using GuestCarCallees::GuestCarCallees;
  void playerFlags(std::uint32_t car) { jump(0x203DF0, car); }
};

}  // namespace kamata::v1
