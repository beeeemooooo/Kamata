#pragma once
// The update tree bound to its stages (docs/behaviour/simstate.md 8.5 to 8.9): every function of the update tree runs its stage over the state
// and the data, in the order and with the callees the original has. The root is `tick()`.
//
// Rules for the binders (bound_tree*.cpp): a binder is a few lines (find the records a ref names, call the stage, pass it the lookups of the course and the
// constants of `SimData`, and the object itself as the callees: its members have the names the stages ask for); it holds no copy of a record across a call of
// another function of the tree; and it has no state of its own. A bound function is `final`.
#include <cstdint>
#include <optional>

#include "sim/car_record.h"
#include "sim/cars_by_ref.h"
#include "sim/course_data.h"
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/world.h"
#include "core/vec4.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

class ReplayTape;   // the replay tape (replay_tape.h): a handle only here
struct RoadRecord;
struct SearchRecord;
namespace bound {
struct BodyCallees;
}

// The functions of the update tree (docs/behaviour/simstate.md 8.5 to 8.9, docs/ledger/conversion-groups.md), one member each, named after what the original
// does and with the address of the original in the comment. A function calls the ones below it through the object that holds them (the callee structs of
// bound_support.h and the binders' files), never directly, so that the stages stay templates over their callees.
class BoundTree final {
 public:
  BoundTree(SimState& state, const SimData& data, Events& events, ReplayTape* tape = nullptr) : state_(state), data_(data), events_(events), course_(data.course), tape_(tape) {}

  // The update of one tick (0x2045E8). Throws `SimFault` when a function does; the state is then not one to go on from.
  void tick();

  // The root's members, in the order the root calls them (update_stage.h).
  void neighboursOfAllCars();                                   // 0x215BD8
  void playerStep(std::uint32_t car, std::uint32_t index);      // 0x211778
  void carUpdate(std::uint32_t car);                            // 0x204488
  void playerSound(std::uint32_t index);                        // 0x216CC8
  void rumble(std::uint32_t car, std::uint32_t index);          // 0x204018, first entry: the car's rumble on its player's pad
  void computerCarUpdate(std::uint32_t car);                    // 0x207268
  void excursionMark(std::uint32_t index);                      // 0x217420
  void carsInTurn();                                            // 0x204520
  void rankCars();                                              // 0x215758
  void statusSlots();                                           // 0x2289F8

  // Below the cars in turn (car_ring_stage.h).
  void clearRestarts();                                         // 0x20C840
  void orderCars();                                             // 0x20C890
  void contacts(std::uint32_t car);                             // 0x20D028
  void roadAlignment(std::uint32_t car);                        // 0x203A80

  // Below a car's update (car_update_stage.h), in the order the two updates call them. The player's update ends in `carCountdown`, a computer driver's in
  // `playerFlags`. The stages that use the work record each make a zero one at the call (behaviour/scratch-census.md): the record is in no state.
  void spreadOverWheels(std::uint32_t car);                     // 0x207F38
  void springDampers(std::uint32_t car);                        // 0x208AC8
  void corneringPush(std::uint32_t car);                        // 0x2023E0 (a player's car)
  void lateralPush(std::uint32_t car);                          // 0x204A80 (a computer driver's car)
  void bodyForces(std::uint32_t car);                           // 0x202708, called with its second argument zero
  void carBody(std::uint32_t car);                              // 0x203560
  void edgeContact(std::uint32_t car);                          // 0x20B850
  void slopeFrames(std::uint32_t car);                          // 0x2020B8
  void sparkTrigger(std::uint32_t car);                         // 0x203BD0
  void wheelParticles(std::uint32_t car);                       // 0x203CF8
  void dumpTimer(std::uint32_t car);                            // 0x209658
  void nodeState(std::uint32_t car);                            // 0x204338
  void playerFlags(std::uint32_t car);                          // 0x203DF0
  void carCountdown(std::uint32_t car);                         // 0x204170 (the second entry of 0x204018)
  void lanePlanning(std::uint32_t car);                         // 0x205FE8
  void pulse(std::uint32_t car);                                // 0x206158
  void lookAhead(std::uint32_t car);                            // 0x206388
  void driverInput(std::uint32_t car);                          // 0x206C98
  void clutchLoad(std::uint32_t car);                           // 0x206EC0
  void followAim(std::uint32_t car);                            // 0x207060
  void excursion(std::uint32_t car);                            // 0x206A18
  void revBand(std::uint32_t car);                              // 0x206B78

  // Below the lane planning (lane_plan_stage.h), in the order it calls them.
  void avoidance(std::uint32_t car);                            // 0x205798
  void approachingCars(std::uint32_t car);                      // 0x204F90
  std::optional<float> gapPlanner(std::uint32_t car);           // 0x205348: the gap's aim, nothing when there is none
  void setUpPulse(std::uint32_t car, std::int32_t kind);        // 0x204DB8
  void chase(std::uint32_t car);                                // 0x205AF0
  void catchUp(std::uint32_t car);                              // 0x205E90
  void pulseTarget(std::uint32_t car);                          // 0x205D38

  // Below the car's body step (body_stage.h), in the order it calls them (those that take the work record are private, below), and the one the wheels call.
  void segmentChange(std::uint32_t car);                        // 0x20C358
  void wheelAngles(std::uint32_t car);                          // 0x2078C8
  void steeringTuning(std::uint32_t car);                       // 0x20A0B8 (the second entry of 0x20A090)
  void wheelTravel(std::uint32_t car, std::size_t wheel);       // 0x2084D0

  // Below the player's step (player_step_stage.h), in the order it calls them. The pad word they read is the one the player's pad slot names, read again
  // before each; the car is a ref, the player an index of the race's list of players.
  void autopilot(std::uint32_t player);                         // 0x211388 (the car is the player's in the race's list)
  void padSource(std::uint32_t player);                         // 0x2160A0
  void clearPad(std::uint32_t player);                          // the halfword the slot names, set to zero (inline in 0x211778)
  void overRev(std::uint32_t car);                              // 0x211500, first entry
  void engine(std::uint32_t car);                               // 0x2133E8
  void gearbox(std::uint32_t car, std::uint32_t player);        // 0x212F38 (reads the player's pad word)
  void throttle(std::uint32_t car, std::uint32_t player);       // 0x211178
  void brakeForce(std::uint32_t car, std::uint32_t player);     // 0x211268
  void forceLimit(std::uint32_t car);                           // 0x210E70
  void steering(std::uint32_t car, std::uint32_t player);       // 0x210F08, with the entries of 0x20FFA8 it jumps into
  void padFeedback(std::uint32_t car, std::uint32_t player);    // 0x2115E0, the second entry of 0x211500
  float aimAtNode(std::uint32_t car, std::int32_t nodes);       // 0x211060: the angle to the point `nodes` ahead
  float groundBelow(const core::Vec4& probe);                   // 0x20ACE8 (with 0x20A270): the height of the ground below a point

  // Below the player's sound (player_sound_stage.h) and the countdown (countdown_stage.h): the snapshot of the car, the requests of sounds and of the sound
  // ramp, and the store of the pad driver's word.
  void playerSnapshot(std::uint32_t player);                    // 0x216920
  void requestSound(std::int32_t id);                           // 0x2A0A50, with the game's volume and ramp
  [[nodiscard]] std::uint16_t playerPadWord(std::uint32_t player) { return padWordOf(player); }  // the halfword the player's pad slot names (0x2144C0 hands it to the car)
  void startRamp(std::int32_t ramp, std::int32_t frames);       // 0x299418
  void setRecordWord(std::uint32_t index, std::uint32_t value); // 0x255E68

  // The course look-up and the sound the status slots end in.
  float lookUpHeight(const core::Vec4& position, std::int32_t node);  // 0x20AD40: the height of the road under a position, from a node
  void fadeTrails();                                            // 0x229168 (the second entry of 0x229138)

 private:
  friend struct bound::BodyCallees;  // the body step's callees are the only callers of these four
  void orientationStep(std::uint32_t car, const core::Vec4& change);  // 0x207570
  void wheelsOnGround(std::uint32_t car);                       // 0x2086A0
  void attitude(std::uint32_t car);                             // 0x203398
  void wheelPoint(std::uint32_t car, std::size_t wheel);       // 0x208308
  [[nodiscard]] Car& carAt(std::uint32_t ref);
  [[nodiscard]] const CarBody& bodyAt(std::uint32_t ref) const;  // the body of the car a ref names (`SimData::carBodies`)
  // The world of this call (world.h): the state's words and the course's sizes now, with the game's time step.
  [[nodiscard]] World world() const;
  // The lookup of the bodies of cars by ref (read-only), over the data.
  [[nodiscard]] auto bodies() const {
    return [this](std::uint32_t ref) -> const CarBody& { return bodyAt(ref); };
  }
  // The lookup of cars by ref the stages take, over this state.
  [[nodiscard]] auto cars() {
    return [this](std::uint32_t ref) -> Car& { return carAt(ref); };
  }
  [[nodiscard]] float atanEntry(std::int32_t index) const;
  // The arctangent table the stages take as a lookup.
  [[nodiscard]] auto table() const {
    return [this](std::int32_t index) { return atanEntry(index); };
  }
  [[nodiscard]] const CarSpec& specAt(std::uint32_t ref) const;
  [[nodiscard]] const EngineData& engineAt(std::uint32_t ref) const;
  [[nodiscard]] const Handling& handlingAt(std::uint32_t ref) const;
  // The halfword the player's pad slot names, and its writer (docs/behaviour/simstate.md 9.8: the slot is a `PadSlot`, pad_slot.h). A slot that names none, a live
  // word of a player the state has no pad for, or a recording when the tick has no tape, is a refusal.
  template <class OnLive, class OnCar>
  auto viaPadSlot(std::uint32_t player, OnLive&& onLive, OnCar&& onCar);  // defined in bound_tree_player.cpp, the one place that decodes a slot
  [[nodiscard]] std::uint16_t padWordOf(std::uint32_t player);
  void setPadWordOf(std::uint32_t player, std::uint16_t word);
  // The steering byte of the pad word: its low byte, signed.
  [[nodiscard]] std::int8_t steeringByteOf(std::uint32_t player) { return static_cast<std::int8_t>(padWordOf(player) & 0xFFu); }
  void steeringRate(std::uint32_t car, std::uint32_t mode);
  // 0x20AD90 on a point, a direction and a segment: the height of the road, and the road record it leaves (course look-up, bound_tree_course.cpp).
  float courseLookUp(RoadRecord& road, SearchRecord& search);
  // 0x20E8F0 on a search record: the segment the point is in (nothing when it is in none). Refuses a course of no nodes (the original breaks on the division).
  std::optional<std::int32_t> segmentSearch(SearchRecord& search);
  [[nodiscard]] std::int32_t flaggedNode(std::int32_t first, std::int32_t second, std::uint32_t bit) const;
  void requireCarsFit(const char* function) const;

  SimState& state_;
  const SimData& data_;
  Events& events_;
  CourseView course_;
  ReplayTape* tape_;   // the caller's tape (replay_tape.h), or none: the recording's words are stored into it and the playback reads from it; a binder holds the handle, not state
};

}  // namespace kamata::sim
