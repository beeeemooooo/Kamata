// The player's step and what it calls: the pad source and the autopilot, the engine, the gearbox, the pedals, the force limit, the steering with the two entries
// of 0x20FFA8, the pad feedback and the rumble (docs/behaviour/simstate.md 8.9).
#include <cstddef>
#include <cstdint>

#include "sim/aim_stage.h"
#include "sim/autopilot_stage.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/replay_tape.h"
#include "sim/cell_stage.h"
#include "sim/engine_stage.h"
#include "sim/force_stage.h"
#include "sim/gearbox_stage.h"
#include "sim/locate_stage.h"
#include "sim/pad_slot.h"
#include "sim/pad_source_stage.h"
#include "sim/pad_vibration_stage.h"
#include "sim/pedal_stage.h"
#include "sim/player_step_stage.h"
#include "sim/rumble_stage.h"
#include "sim/steering_rate_stage.h"
#include "sim/steering_stage.h"

namespace kamata::sim {

using bound::fail;

namespace {

// The pad source's view of the player's slot and words (pad_source_stage.h): the slots and the live words are the state's, the recording buffer's words are
// the recorder's (an event).
class PadSlots {
 public:
  PadSlots(SimState& state, Events& events, ReplayTape* tape) : state_(state), events_(events), tape_(tape) {}

  void pointAtLive(std::uint32_t player) { slot(player) = encodePadSlot({PadTarget::Live, player}); }
  void pointAtRecording(std::uint32_t player, std::int32_t frame) {
    if (frame < 0 || static_cast<std::uint32_t>(frame) > kMaxRecordingFrame) fail("padSource", "a recording frame the pad slot cannot name");
    slot(player) = encodePadSlot({PadTarget::Recording, static_cast<std::uint32_t>(frame)});
  }
  std::uint16_t liveWord(std::uint32_t player) { return live(player); }
  void setLiveWord(std::uint32_t player, std::uint16_t word) { live(player) = word; }
  void setRecordedWord(std::uint32_t player, std::int32_t frame, std::uint16_t word) {
    events_.recordedPads.push_back({player, frame, word});
    if (tape_ != nullptr) tape_->store(player, frame, word);
  }

 private:
  std::uint32_t& slot(std::uint32_t player) {
    if (player >= std::size(state_.race.padPointers)) fail("padSource", "a player beyond the race's two pad slots");
    return state_.race.padPointers[player];
  }
  std::uint16_t& live(std::uint32_t player) {
    if (player >= std::size(state_.words.livePad)) fail("padSource", "a player beyond the two live pad words the state holds");
    return state_.words.livePad[player];
  }

  SimState& state_;
  Events& events_;
  ReplayTape* tape_;
};

// The callees of the player's step, over the tree: the stage's names, the car and the player of the step held.
struct PlayerStepCallees {
  BoundTree& tree;
  std::uint32_t car, player;

  void autopilot(std::uint32_t p) { tree.autopilot(p); }
  void padSource(std::uint32_t p) { tree.padSource(p); }
  void clearPad(std::uint32_t p) { tree.clearPad(p); }
  void overRev() { tree.overRev(car); }
  void engine() { tree.engine(car); }
  void gearbox() { tree.gearbox(car, player); }
  void throttle() { tree.throttle(car, player); }
  void brakeForce() { tree.brakeForce(car, player); }
  void forceLimit() { tree.forceLimit(car); }
  void steering() { tree.steering(car, player); }
  void padFeedback(std::uint32_t p) { tree.padFeedback(car, p); }
};

}  // namespace

// The halfword the player's slot names, handed to `onLive` (a live word of the state) or `onCar` (the car whose own pad word it is): the one place the slot is decoded
// and its refusals are made. A recording's word is the tape's (replay_tape.h; none given is a refusal), a slot that names none or a live word the state lacks is no word.
template <class OnLive, class OnCar>
auto BoundTree::viaPadSlot(std::uint32_t player, OnLive&& onLive, OnCar&& onCar) {
  if (player >= std::size(state_.race.padPointers)) fail("the pad word", "a player beyond the race's two pad slots");
  const PadSlot slot = decodePadSlot(state_.race.padPointers[player]);
  switch (slot.target) {
    case PadTarget::Live:
      if (slot.payload >= std::size(state_.words.livePad)) fail("the pad word", "the slot names a live word the state does not hold");
      return onLive(state_.words.livePad[slot.payload]);
    case PadTarget::Car: return onCar(carAt(slot.payload));
    case PadTarget::Recording:
      if (tape_ == nullptr) fail("the pad word", "the slot names a word of a recording and the tick was given no tape (replay_tape.h)");
      return onLive(tape_->at(player, static_cast<std::int32_t>(slot.payload)));
    case PadTarget::None: break;
  }
  fail("the pad word", "the player's slot names no word");
}

std::uint16_t BoundTree::padWordOf(std::uint32_t player) {
  return viaPadSlot(player, [](std::uint16_t& word) { return word; }, [](const Car& car) { return autopilotPadWord(car); });
}

void BoundTree::setPadWordOf(std::uint32_t player, std::uint16_t word) {
  viaPadSlot(player, [word](std::uint16_t& live) { live = word; }, [word](Car& car) { setAutopilotPadWord(car, word); });
}

void BoundTree::playerStep(std::uint32_t car, std::uint32_t player) {
  stepCarAndPlayer(carAt(car), player, {state_.race.gameMode, state_.race.silence != 0, data_.testing.autodrive}, PlayerStepCallees{*this, car, player});
}

void BoundTree::autopilot(std::uint32_t player) {
  if (player >= std::size(state_.race.playerList)) fail("autopilot", "a player beyond the race's list");
  const std::uint32_t car = state_.race.playerList[player];
  if (player >= std::size(state_.race.padPointers)) fail("autopilot", "a player beyond the race's two pad slots");
  Car& own = carAt(car);  // a player with no car is a refusal before the slot is touched
  state_.race.padPointers[player] = encodePadSlot({PadTarget::Car, car});
  const AutopilotGlobals world{static_cast<std::uint16_t>(state_.race.reverse), course_.count(), data_.constants.playerStep.autopilotWidthScale};
  const bool done = stepCarAutopilot(own, world, bound::AimCourseView(course_), table(), [this](const core::Vec4& probe) { return groundBelow(probe); });
  if (!done) fail("autopilot", "the course has no nodes");
}

void BoundTree::padSource(std::uint32_t player) {
  const PadSourceWorld world{state_.race.inputMode, state_.race.recordingFrame, state_.race.playbackFrame};
  stepPadSource(player, world, PadSlots(state_, events_, tape_));
}

void BoundTree::clearPad(std::uint32_t player) { setPadWordOf(player, 0); }

void BoundTree::overRev(std::uint32_t car) {
  Car& c = carAt(car);
  stepCarOverRev(c, engineAt(bodyAt(car).engineData), world());
}

void BoundTree::engine(std::uint32_t car) {
  Car& c = carAt(car);
  if (stepCarEngine(c, engineAt(bodyAt(car).engineData), data_.constants.drivetrain.engine, world()) == GearTableRead::GearOutsideTables) fail("engine", "the car's gear is not one of the engine data's gears");
}

void BoundTree::gearbox(std::uint32_t car, std::uint32_t player) {
  Car& c = carAt(car);
  if (stepCarGearbox(c, bodyAt(car), engineAt(bodyAt(car).engineData), data_.constants.drivetrain.gearbox, world(), shiftButtonsOf(bodyAt(car), [&] { return padWordOf(player); })) == GearTableRead::GearOutsideTables) fail("gearbox", "a gear is not one of the engine data's gears");
}

void BoundTree::throttle(std::uint32_t car, std::uint32_t player) { stepCarThrottle(carAt(car), padWordOf(player), data_.constants.drivetrain.throttle, world()); }

void BoundTree::brakeForce(std::uint32_t car, std::uint32_t player) {
  Car& c = carAt(car);
  stepCarBrakeForce(c, engineAt(bodyAt(car).engineData), padWordOf(player), data_.constants.drivetrain.brake, world());
}

void BoundTree::forceLimit(std::uint32_t car) {
  Car& c = carAt(car);
  stepCarForceRatio(c, bodyAt(car), handlingAt(bodyAt(car).handling), data_.constants.playerStep.forceLimitScale);
}

void BoundTree::steering(std::uint32_t car, std::uint32_t player) {
  // A player on the analog wheel (pad type 3, the host's PC wheel) steers linearly with no ramp (ours: steering.h `direct`). The type is the
  // pad sample's, which a replay records, so a replay plays back the same response; every other pad keeps the original's.
  constexpr std::uint32_t kAnalogWheelType = 3;
  const bool direct = player < state_.pads.size() && state_.pads[player].scheme == kAnalogWheelType;
  stepCarSteeringResponse(
      carAt(car), steeringByteOf(player), data_.constants.timeStep, [this, car](std::int32_t mode) { steeringRate(car, static_cast<std::uint32_t>(mode)); }, direct);
}

// The entry of 0x20FFA8 the steering mode names: 0x210860 for mode 0, 0x210958 for mode 1.
void BoundTree::steeringRate(std::uint32_t car, std::uint32_t mode) {
  Car& c = carAt(car);
  const SteeringRateConstants& constants = data_.constants.playerStep.steeringRate;
  const auto timeConstant = [&] { return handlingAt(bodyAt(car).handling).timeConstant; };
  if (mode == 0) {
    stepCarFollowRates(c, data_.constants.timeStep, constants, timeConstant);
    return;
  }
  stepCarDriveRates(
      c, data_.constants.timeStep, constants, timeConstant,
      [&] {
        const CarSpec& spec = specAt(bodyAt(car).corneringTuning);
        return SteeringRateTuning{spec.lookAhead, spec.steerBlend, spec.steerMix, spec.steerResponse};
      },
      [this, car](std::int32_t nodes) { return aimAtNode(car, nodes); });
}

void BoundTree::padFeedback(std::uint32_t car, std::uint32_t player) {
  if (player >= state_.pads.size()) fail("padFeedback", "a player beyond the pads the state holds");
  stepPadVibration(state_.pads[player], carAt(car), data_.constants.playerStep.vibration, state_.race.gameMode, state_.race.silence,
                   [this, player] { return steeringByteOf(player); });
}

void BoundTree::rumble(std::uint32_t car, std::uint32_t player) {
  if (player >= state_.pads.size()) fail("rumble", "a player beyond the pads the state holds");
  stepCarRumble(carAt(car), state_.pads[player], data_.constants.playerStep.rumble, {state_.race.gameMode, state_.race.inputMode, state_.race.silence});
}

float BoundTree::aimAtNode(std::uint32_t car, std::int32_t nodes) {
  const std::optional<float> angle = aimAtCarNode(carAt(car), nodes, course_.count(), bound::AimCourseView(course_), table(),
                                                  [this](const core::Vec4& probe) { return groundBelow(probe); });
  if (!angle) fail("aimAtNode", "the course has no nodes");
  return *angle;
}

float BoundTree::groundBelow(const core::Vec4& probe) {
  const std::int32_t count = course_.count();
  if (count <= 0) fail("groundBelow", "the course has no nodes");
  const PlayerStepConstants& constants = data_.constants.playerStep;
  const LocateWorld world{count, constants.locateCeiling, data_.constants.locate};
  RoadRecord road{};
  SearchRecord search{};
  core::Vec4 direction{0.0f, 1.0f, 0.0f, 1.0f};  // the vector the original sets beside the point: straight up
  return stepLocateCell(
      road, direction, probe, world, table(), [this](std::int32_t at) { return course_.searchNode(at); },
      [&] {
        return stepCellSearch(road, search, constants.cell, count, [this](std::int32_t at) { return course_.roadNode(at); },
                              [](std::int32_t at) { return static_cast<std::uint32_t>(at) + 1; });
      });
}

}  // namespace kamata::sim
