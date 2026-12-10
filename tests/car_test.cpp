// The per-car kernels of src/sim (steering, over_rev, pad_feedback, pad_source, engine, gearbox, course): hand-worked values and
// the branches. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp) and the lockstep; these run
// without the game.
#include <array>
#include <string>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

#include "check.h"
#include "core/convert.h"
#include "core/rotation.h"
#include "core/vec4.h"
#include "core/double_math.h"
#include "sim/avoid.h"
#include "sim/car_motion.h"
#include "sim/catch_up.h"
#include "sim/chase.h"
#include "sim/course.h"
#include "sim/car_record.h"
#include "sim/car_update_stage.h"
#include "sim/contact_stage.h"
#include "sim/engine.h"
#include "sim/countdown_stage.h"
#include "sim/engine_data.h"
#include "sim/engine_stage.h"
#include "sim/force_stage.h"
#include "sim/gap_pick.h"
#include "sim/gearbox.h"
#include "sim/gearbox_stage.h"
#include "sim/handling_record.h"
#include "sim/lane.h"
#include "sim/look_ahead.h"
#include "sim/over_rev.h"
#include "sim/pad_feedback.h"
#include "sim/driver_input.h"
#include "sim/pad_source.h"
#include "sim/pad_source_stage.h"
#include "sim/pad_input_stage.h"
#include "sim/pad_vibration_stage.h"
#include "sim/player_sound_stage.h"
#include "sim/player_status_stage.h"
#include "sim/pad_word.h"
#include "sim/pedal_stage.h"
#include "sim/pulse.h"
#include "sim/random.h"
#include "sim/rev_band.h"
#include "sim/steering.h"
#include "sim/steering_angle.h"
#include "sim/rumble_stage.h"
#include "sim/spark_trigger_stage.h"
#include "sim/steering_stage.h"
#include "sim/wheel_particle_stage.h"
#include "sim/steering_tuning.h"
#include "sim/swerve.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

void testSteering() {
  const SteeringTuning tuning{-127.0f, 127.0f, -3.0f, 1.0f};
  // no input: the value is multiplied by dt * 12 (0.25 * 12 = 3); a zero limit gives a zero normalised value
  SteeringResult r = steeringResponse(tuning, 0, 0.25f, 2.0f);
  CHECK(r.value == 6.0f && r.negativeLimit == 0.0f && r.normalised == 0.0f);
  // negative input -10: limit (-127 * 10) / 127 = -10; the value steps to -3, then is held at the limit -10
  r = steeringResponse(tuning, -10, 0.25f, 0.0f);
  CHECK(r.negativeLimit == -10.0f && r.value == -10.0f && r.normalised == 1.0f);
  // a negative input holds the value at most at the limit: value 5 steps to 2, and 2 > -10 clamps it to -10
  r = steeringResponse(tuning, -10, 0.25f, 5.0f);
  CHECK(r.value == -10.0f);
  // positive input 4: limit 4; the value steps to 1 and is raised to the limit (the clamp is from below)
  r = steeringResponse(tuning, 4, 0.25f, 0.0f);
  CHECK(r.positiveLimit == 4.0f && r.value == 4.0f && r.normalised == 1.0f);
  r = steeringResponse(tuning, 4, 0.25f, 9.0f);
  CHECK(r.value == 10.0f);  // 9 + 1 is already above the limit
  // the input is a signed byte
  r = steeringResponse(tuning, -128, 0.25f, 0.0f);
  CHECK(r.negativeLimit == -128.0f);

  // direct (ours, the PC wheel): the value is the bound at once, linear in the input, and zero at the centre
  const SteeringTuning game{2.0f, -2.0f, 0.01f, -0.01f};   // the game's signs: a ramp of 0.01 a tick toward the bound
  r = steeringResponse(game, 64, 1.0f / 60.0f, 0.0f, true);
  CHECK(r.value == r.positiveLimit && std::fabs(r.value + 2.0f * 64.0f / 127.0f) < 1e-6f);
  const float half = steeringResponse(game, 32, 1.0f / 60.0f, 0.0f, true).value;
  CHECK(std::fabs(half * 2.0f - r.value) < 1e-6f);
  CHECK(steeringResponse(game, -64, 1.0f / 60.0f, 0.0f, true).value == -r.value);
  CHECK(steeringResponse(game, 0, 1.0f / 60.0f, 1.5f, true).value == 0.0f);
  CHECK(steeringResponse(game, 64, 1.0f / 60.0f, 0.0f).value == -0.01f);   // without it, the original's ramp
}

void testOverRev() {
  OverRevState s{0.0f, 0.0f, 0.0f};
  const OverRevInputs armed{2, 9500.0f, 10000.0f, 0.5f, 0.0f};
  // 500 above the start (9000): length (500 / 1000) * 3 = 1.5; one tick of 0.5 leaves 1
  s = updateOverRev(s, armed);
  CHECK(s.total == 1.5f && s.remaining == 1.0f && s.progress == 0.0f);
  // not armed: the countdown runs down: progress 1 - 1 / 1.5
  s = updateOverRev(s, {0, 0.0f, 0.0f, 0.5f, 0.0f});
  CHECK(s.remaining == 0.5f && std::fabs(s.progress - 1.0f / 3.0f) < 1e-6f);
  // a positive slip rate ends it at once
  s = updateOverRev(s, {0, 0.0f, 0.0f, 0.1f, 1.0f});
  CHECK(s.remaining == 0.0f && s.progress == 1.0f);
  // idle: nothing changes
  const OverRevState idle = updateOverRev(s, {0, 0.0f, 0.0f, 0.5f, 0.0f});
  CHECK(idle.remaining == 0.0f && idle.progress == 1.0f);
  // far above the ceiling the length saturates at 3 seconds
  s = updateOverRev({0.0f, 0.0f, 0.0f}, {2, 12000.0f, 10000.0f, 0.5f, 0.0f});
  CHECK(s.total == 3.0f && s.remaining == 2.5f);
  // overrunning the end sets the progress to 1
  s = updateOverRev({0.25f, 3.0f, 0.5f}, {0, 0.0f, 0.0f, 0.5f, 0.0f});
  CHECK(s.remaining == 0.0f && s.progress == 1.0f);
}

void testPadFeedback() {
  PadFeedbackInputs in{};
  in.mode = 0;
  in.steering = 64;
  in.scaleMode0 = 1.0f;
  in.scaleMode1 = 1.0f;
  in.signal = 100.0f;
  in.signalThreshold = 5.0f;
  in.hasMotor = true;
  // 64 steps of 1/64 is 1 radian: sin 1 * 12 = 10.09, truncated 10, plus 3
  PadFeedback f = padFeedback(in);
  CHECK(f.kind == 0 && f.strength == 13);
  in.steering = -64;  // the magnitude is used
  CHECK(padFeedback(in).strength == 13);
  in.steering = 127;  // limited to 64 steps
  CHECK(padFeedback(in).strength == 13);
  // mode 1 compares the steering with a reference: the sign of the difference is the kind
  in.mode = 1;
  in.steering = 10;
  in.reference = 20;
  f = padFeedback(in);
  CHECK(f.kind == 1 && f.strength == 4);  // 10 steps: sin(0.15625) * 12 = 1.87 -> 1, plus 3
  in.steering = 20;
  in.reference = 10;
  CHECK(padFeedback(in).kind == 2);
  // other modes: the strongest output; no motor gives none
  in.mode = 2;
  CHECK(padFeedback(in).strength == 15);
  in.hasMotor = false;
  CHECK(padFeedback(in).strength == 0);
  in.hasMotor = true;
  in.signal = 1.0f;  // below the threshold
  f = padFeedback(in);
  CHECK(f.kind == 0 && f.strength == 15);
  in.disabled = true;
  f = padFeedback(in);
  CHECK(f.kind == 0 && f.strength == 0);
  in.disabled = false;
  in.gameMode = 4;  // the game's mode 4 and above: no output
  CHECK(padFeedback(in).strength == 0);
  in.gameMode = 3;
  in.mode = 0;
  in.scaleMode0 = 1000.0f;  // the sine of 1000 radians goes through the long reduction: the strength is the sine's, not a stand-in
  CHECK(padFeedback(in).strength >= 3 - 12 && padFeedback(in).strength <= 3 + 12);
}

// The pad slots as a recorder: the order of the stage's stores is the original's (the slot first, then the word), and the live word is a value.
struct RecordingPads {
  std::string log;
  std::uint16_t live = 0x0F0F;
  void pointAtLive(std::uint32_t player) { log += "live(" + std::to_string(player) + ") "; }
  void pointAtRecording(std::uint32_t player, std::int32_t frame) { log += "recording(" + std::to_string(player) + "," + std::to_string(frame) + ") "; }
  std::uint16_t liveWord(std::uint32_t player) {
    log += "read(" + std::to_string(player) + ") ";
    return live;
  }
  void setLiveWord(std::uint32_t player, std::uint16_t word) {
    live = word;
    log += "setLive(" + std::to_string(player) + "," + std::to_string(word) + ") ";
  }
  void setRecordedWord(std::uint32_t player, std::int32_t frame, std::uint16_t word) {
    log += "record(" + std::to_string(player) + "," + std::to_string(frame) + "," + std::to_string(word) + ") ";
  }
};

void testPadSource() {
  CHECK(padSourceForMode(2) == PadSource::LiveRecorded);
  CHECK(padSourceForMode(5) == PadSource::Cleared && padSourceForMode(6) == PadSource::Cleared && padSourceForMode(8) == PadSource::Cleared);
  CHECK(padSourceForMode(7) == PadSource::Playback);
  CHECK(padSourceForMode(0) == PadSource::Live && padSourceForMode(3) == PadSource::Live && padSourceForMode(9) == PadSource::Live);

  // 0x2160A0 (pad_source_stage.h): the slot is pointed first, then the word is stored; the frames are the race's (recording 11, playback 22)
  const auto run = [](std::int32_t mode, std::uint32_t player) {
    RecordingPads pads;
    stepPadSource(player, {mode, 11, 22}, pads);
    return pads.log;
  };
  CHECK(run(0, 1) == "live(1) " && run(4, 0) == "live(0) ");
  CHECK(run(2, 1) == "live(1) read(1) record(1,11,3855) ");  // 0x0F0F = 3855, the live word at the time
  CHECK(run(5, 0) == "live(0) setLive(0,0) " && run(6, 1) == "live(1) setLive(1,0) " && run(8, 0) == "live(0) setLive(0,0) ");
  CHECK(run(7, 1) == "recording(1,22) ");
}

void testCoursePoint() {
  const kamata::core::Vec4 p = interpolateCoursePoint({0.0f, 0.0f, 0.0f, 7.0f}, {10.0f, 20.0f, 30.0f, 9.0f}, 0.5f);
  CHECK(p.x == 5.0f && p.y == 10.0f && p.z == 15.0f && p.w == 0.0f);  // the w slots do not count
}

void testGearbox() {
  const auto shiftRevs = [](std::int32_t) { return 6000.0f; };
  const auto ratio = [](std::int32_t) { return 1.0f; };
  const auto curve = [](float, float) { return 1.0f; };
  GearboxInputs in{};
  in.constants = {0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
  in.gameMode = 2;
  in.dt = 1.0f / 60.0f;
  in.gearCount = 6;
  in.idle = 1000.0f;
  in.drive = 1.0f;
  // manual: the pad bit 0x4000 is up, 0x8000 down; a change starts a shift
  in.manual = true;
  in.shiftUp = true;
  GearboxState s = updateGearbox({ShiftState::None, 0, 2, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 3 && s.shiftState == ShiftState::Up && s.shiftTimer == 12 && s.engagement == 0.0f);
  in.shiftUp = false;
  in.shiftDown = true;
  s = updateGearbox({ShiftState::None, 0, 2, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 1 && s.shiftState == ShiftState::Down);
  in.shiftUp = true;  // beyond the last gear: clamped, so no change
  s = updateGearbox({ShiftState::None, 0, 5, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 5 && s.shiftState == ShiftState::None && s.shiftTimer == 0);
  in.shiftUp = false;  // below the first
  s = updateGearbox({ShiftState::None, 0, 0, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 0 && s.shiftState == ShiftState::None);
  // a shift runs down: the state is 3 (ending) after the first tick, 0 once the timer is under 11
  in.manual = false;
  in.shiftDown = false;
  s = updateGearbox({ShiftState::Up, 12, 3, 0.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.shiftState == ShiftState::Ending && s.shiftTimer == 11 && s.engagement == 1.0f);
  s = updateGearbox(s, in, shiftRevs, ratio, curve);
  CHECK(s.shiftState == ShiftState::None && s.shiftTimer == 10);
  s = updateGearbox({ShiftState::Up, 1, 3, 0.0f}, in, shiftRevs, ratio, curve);  // the timer runs out
  CHECK(s.shiftState == ShiftState::None && s.shiftTimer == 0 && s.engagement == 1.0f);
  in.gameMode = 1;  // early game modes drop the shift at once
  s = updateGearbox({ShiftState::Down, 9, 3, 0.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.shiftState == ShiftState::None && s.shiftTimer == 9);
  in.gameMode = 2;
  // automatic upshift under load at the gear's limit
  in.load = 1.0f;
  in.revs = 7000.0f;
  in.counter = 4;
  in.slipRate = 1.0f;
  in.boost = 1.0f;
  s = updateGearbox({ShiftState::None, 0, 2, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 3 && s.shiftState == ShiftState::Up && s.engagement == 0.0f);
  in.counter = 3;  // without the counter the gear holds
  s = updateGearbox({ShiftState::None, 0, 2, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 2 && s.shiftState == ShiftState::None);
  // low revs: down to the next gear when the lower-gear limit is passed
  in.revs = 900.0f;
  in.downshiftRevs = 1000.0f;
  in.load = 0.0f;  // not above the load threshold
  s = updateGearbox({ShiftState::None, 0, 2, 1.0f}, in, shiftRevs, ratio, curve);
  CHECK(s.gear == 1 && s.shiftState == ShiftState::Down);
}

void testEngine() {
  EngineInputs in{};
  in.data = {8000.0f, 1000.0f, 0.5f, 1.0f, 1.0f, 1.0f};
  in.constants = {0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
  in.dt = 1.0f;
  in.gearRatio = 1.0f;
  in.gameMode = 2;  // the open engine has its whole inertia
  in.torqueCurve = 100.0f;
  in.revs = 7990.0f;
  in.clutch = 1.0f;
  in.engagement = 0.0f;  // the engine runs free
  // free: the torque is the curve with the clutch (no braking below the redline); the revs it would reach (13990) are held at
  // the redline, and the angular speed follows from the redline
  EngineResult r = updateEngine(in);
  CHECK(r.torque == 100.0f && r.braking == 0.0f && r.angularAcceleration == 100.0f);
  CHECK(r.revs == 8000.0f && r.outputRevs == 4000.0f);
  CHECK(std::fabs(r.angularSpeed - 7000.0f / 60.0f) < 1e-3f);
  // at the redline the curve torque is cut and the braking applies: the revs fall
  in.revs = 8000.0f;
  r = updateEngine(in);
  CHECK(r.torque < 100.0f && r.braking < 0.0f);
  // below the idle the revs are raised to it
  in.revs = 1000.0f;
  in.torqueCurve = -1000.0f;
  r = updateEngine(in);
  CHECK(r.revs == 1000.0f);
}

// The stages over the car and its engine data (engine_stage.h, gearbox_stage.h): the torque curve's twenty-first word is the first gear's ratio, a gear
// outside the tables stops a stage that would read them, and the fields come from the car and go back to it.
EngineData sampleEngineData() {
  EngineData data{};
  data.torqueCurve.fill(100.0f);
  data.gearRatios.fill(1.0f);
  data.driveScale = 1.0f;
  data.gearCount = 6;
  data.redline = 8000.0f;
  data.idle = 1000.0f;
  data.outputScale = 0.5f;
  data.inertia = 1.0f;
  data.drag = 1.0f;
  data.shiftRevs.fill(7000.0f);
  return data;
}

void testEngineStages() {
  // 0x213338: past the last bucket the curve reads its twenty-first word, which is the first gear's ratio
  EngineData data = sampleEngineData();
  Car car{};
  CHECK(torqueCurveAt(data, 2000.0f, car.revs) == 100.0f);  // inside the curve (bucket 3): its own value, the two neighbours being equal
  data.torqueCurve.fill(200.0f);
  data.gearRatios[0] = 190.0f;
  CHECK(torqueCurveAt(data, 1e9f, car.revs) == 190.0f + ((200.0f - 190.0f) * 10000.0f) / 500.0f);
  CHECK(downshiftRevs(data) == data.shiftRevs[kMaxGears - 1]);

  // 0x2133E8: the free-running case of testEngine, through the car's fields
  data = sampleEngineData();
  car = Car{};
  car.revs = 7990.0f;
  car.clutch = 1.0f;
  car.engagement = 0.0f;
  const EngineConstants engineConstants{0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
  const World engineWorld{.timeStep = 1.0f, .gameMode = 2};
  CHECK(stepCarEngine(car, data, engineConstants, engineWorld) == GearTableRead::Done);
  CHECK(car.torque == 100.0f && car.torqueCurve == 100.0f && car.braking == 0.0f && car.angularAcceleration == 100.0f);
  CHECK(car.revs == 8000.0f && car.outputRevs == 4000.0f);
  CHECK(std::fabs(car.angularSpeed - 7000.0f / 60.0f) < 1e-3f);
  // a gear outside the tables: nothing is stored
  car = Car{};
  car.revs = 7990.0f;
  car.gear = kMaxGears;
  CHECK(stepCarEngine(car, data, engineConstants, engineWorld) == GearTableRead::GearOutsideTables && car.revs == 7990.0f && car.torque == 0.0f);

  // 0x212F38: the manual gearbox goes up on the button, starts a shift and lets the engagement go
  const GearboxConstants gearboxConstants{0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
  const World gearboxWorld{.timeStep = 1.0f / 60.0f, .gameMode = 2};
  car = Car{};
  CarBody body{};
  body.manual = 1;
  car.gear = 2;
  car.engagement = 1.0f;
  CHECK(stepCarGearbox(car, body, data, gearboxConstants, gearboxWorld, {true, false}) == GearTableRead::Done);
  CHECK(car.gear == 3u && car.shiftState == static_cast<std::uint32_t>(ShiftState::Up) && car.shiftTimer == 12u && car.engagement == 0.0f);
  // the last gear holds
  car = Car{};
  body.manual = 1;
  car.gear = 5;
  car.engagement = 1.0f;
  CHECK(stepCarGearbox(car, body, data, gearboxConstants, gearboxWorld, {true, false}) == GearTableRead::Done && car.gear == 5u && car.shiftState == 0u);
  // a gear outside the tables stops the automatic gearbox that would read the gear's shift revs; a shift that only ends does not read them
  car = Car{};
  body = CarBody{};  // an automatic gearbox
  car.gear = kMaxGears + 1;
  car.engagement = 1.0f;
  car.load = 1.0f;
  const GearboxConstants loadedConstants{0.5f, 0.0f, 0.0f, 1.0f, 1.0f};
  const World loaded{.timeStep = 1.0f / 60.0f, .gameMode = 2};
  CHECK(stepCarGearbox(car, body, data, loadedConstants, loaded, {false, false}) == GearTableRead::GearOutsideTables && car.gear == kMaxGears + 1 && car.engagement == 1.0f);
  car.shiftState = static_cast<std::uint32_t>(ShiftState::Up);
  car.shiftTimer = 5;
  CHECK(stepCarGearbox(car, body, data, loadedConstants, {.timeStep = loaded.timeStep, .gameMode = 1}, {false, false}) == GearTableRead::Done && car.shiftState == 0u);
}

// The pedal and steering stages over the car (force_stage.h, pedal_stage.h, steering_stage.h): hand-worked values; each reads its fields from the car
// and stores its results back.
void testPedalStages() {
  // 0x210E70: demand ((-2 * 4) * 3) / 6 = -4 against the limit ((4 * 0.5) * 1) * factor
  Car car{};
  car.localAcceleration.z = 2.0f;
  CarBody body{};
  body.mass = 4.0f;
  car.wheels[0].spreadInput.y = 3.0f;
  car.wheels[0].spreadInput.z = 6.0f;
  Handling handling{};
  handling.limitFactor = 2.0f;
  stepCarForceRatio(car, body, handling, 1.0f);
  CHECK(car.ratio == -1.0f);  // the limit is 4: the demand is at it
  handling.limitFactor = 4.0f;
  stepCarForceRatio(car, body, handling, 1.0f);
  CHECK(car.ratio == -0.5f);

  // 0x211178: full throttle level (7), the ramp rises by dt / divisor to the target and the output is its square
  car = Car{};
  const ThrottleConstants throttle{1.0f, 1.0f};
  const World pedalWorld{.timeStep = 0.5f};
  stepCarThrottle(car, 0x0700, throttle, pedalWorld);
  CHECK(car.throttleTarget == 1.0f && car.load == 0.5f && car.clutch == 0.25f);
  car.shiftState = 1;  // mode 1: the output is 0 while the ramp keeps rising
  stepCarThrottle(car, 0x0700, throttle, pedalWorld);
  CHECK(car.load == 1.0f && car.clutch == 0.0f);
  // no throttle bits: mode 2 raises the output by dt / fall to at most 1 and leaves the ramp; any other mode clears both
  car.shiftState = 2;
  car.clutch = 0.5f;
  car.load = 0.3f;
  stepCarThrottle(car, 0, throttle, pedalWorld);
  CHECK(car.throttleTarget == 0.0f && car.clutch == 1.0f && car.load == 0.3f);
  car.shiftState = 0;
  stepCarThrottle(car, 0, throttle, pedalWorld);
  CHECK(car.clutch == 0.0f && car.load == 0.0f);

  // 0x211268: full brake (level 7) with the wheels down: the ramp 0.5, the force ((2 * 3) * 0.5) * 0.5 = 1.5, reversed by a forward velocity
  car = Car{};
  EngineData engine{};
  engine.brakeGain = 2.0f;
  car.wheelCounts.wheelsDown = 4;
  car.speed = 0.5f;
  car.sideForce.z = 10.0f;
  car.localVelocity.z = 1.0f;
  const BrakeForceConstants brake{1.0f, 0.1f, 3.0f};
  stepCarBrakeForce(car, engine, 0x3800, brake, pedalWorld);
  CHECK(car.brakeTarget == 1.0f && car.brakeRamp == 0.5f && car.brakeForce == -1.5f && car.sideForce.z == 8.5f);
  // no wheels down: the ramp moves and the target is stored, the force and the side force are not
  car.wheelCounts.wheelsDown = 0;
  car.brakeForce = 7.0f;
  stepCarBrakeForce(car, engine, 0x3800, brake, pedalWorld);
  CHECK(car.brakeRamp == 1.0f && car.brakeForce == 7.0f && car.sideForce.z == 8.5f);

  // 0x210F08: input 64 with the scales 127 gives the limits 64; the value rises by its step to the positive limit; no input scales the value
  car = Car{};
  car.negativeScale = 127.0f;
  car.positiveScale = 127.0f;
  car.positiveStep = 10.0f;
  std::uint32_t dispatched = 9;
  const auto rate = [&](std::uint32_t mode) { dispatched = mode; };
  stepCarSteeringResponse(car, 64, 0.5f, rate);
  CHECK(car.negativeLimit == 64.0f && car.positiveLimit == 64.0f && car.steeringValue == 64.0f && car.normalised == 1.0f);
  CHECK(dispatched == 0);  // the steering mode 0 asks for its entry of 0x20FFA8 after the car is stored
  car.pulseMode = 1;
  stepCarSteeringResponse(car, 0, 0.5f, rate);
  CHECK(car.steeringValue == 64.0f * (0.5f * 12.0f) && car.negativeLimit == 0.0f && car.normalised == 0.0f && dispatched == 1);
  dispatched = 9;
  car.pulseMode = 2;  // any other mode: the original returns
  stepCarSteeringResponse(car, 0, 0.5f, rate);
  CHECK(dispatched == 9);
}

// The pad record and its stages (pad_input_stage.h, pad_vibration_stage.h), and the over-rev countdown over the car (engine_stage.h): hand-worked
// values that protect the wiring of the record's and the car's fields to the kernels' inputs.
void testPadStages() {
  Pad pad{};
  pad.buttons = 0x8100;
  pad.pressedButtons = 0x0100;
  pad.analog[0] = 7;
  pad.analog[4] = 200;
  pad.wheel = -5;
  CHECK(padInputOf(pad, 1, false) == 0x100 && padInputOf(pad, 1, true) == 0x100);  // input 1 is the button mask 0x100
  CHECK(padInputOf(pad, 6, false) == 0x8000 && padInputOf(pad, 6, true) == 0);     // input 6 is 0x8000: held now, not before
  CHECK(padInputOf(pad, 15, false) == 7 && padInputOf(pad, 23, false) == -5);      // an analog byte, and the wheel
  CHECK(padInputOf(pad, 0, false) == 0 && padInputOf(pad, 36, false) == 0);        // outside 1 to 35
  // 0x20FE78: digital: right 127, left -127, both 0; analog mode 1: the right pressure 200 is halved to 100 and rescaled by the range of row 0
  std::uint32_t asked = 99;
  const auto range = [&asked](std::uint32_t row) {
    asked = row;
    return AxisRange{10, 110};
  };
  pad.buttons = 0x2000;
  CHECK(padSteeringOf(pad, 0, range) == 127 && asked == 99);
  pad.buttons = 0x8000;
  CHECK(padSteeringOf(pad, 0, range) == -127);
  pad.buttons = 0xA000;
  CHECK(padSteeringOf(pad, 1, range) == 0 && asked == 99);
  pad.buttons = 0x2000;
  CHECK(padSteeringOf(pad, 1, range) == (100 - 10) * 127 / (110 - 10) && asked == 0);

  // 0x20F4C8: request 0 raises the peak, requests 1 to 3 select the mode and clear the three counters
  pad = Pad{};
  pad.channelPeak = 3;
  pad.channelFirstCount = pad.channelSecondCount = pad.channelThirdCount = 9;
  applyPadChannel(pad, 0, 2);
  CHECK(pad.channelPeak == 3 && pad.channelFirstCount == 9);
  applyPadChannel(pad, 0, 5);
  CHECK(pad.channelPeak == 5 && pad.channelFirstCount == 9);
  applyPadChannel(pad, 2, 0);
  CHECK(pad.channelMode == 2 && pad.channelFirstCount == 0 && pad.channelSecondCount == 0 && pad.channelThirdCount == 0 && pad.channelPeak == 5);
  // 0x203F78: only while racing (the game's mode 2 or 3) and with the silence word not 1
  askPadChannel(pad, 1, 0, 0, 9);
  CHECK(pad.channelPeak == 5);
  askPadChannel(pad, 2, 1, 0, 9);
  CHECK(pad.channelPeak == 5);
  askPadChannel(pad, 2, 0, 0, 9);
  CHECK(pad.channelPeak == 9);

  // 0x20F770: the strength is a byte and the kind a halfword
  setPadOutput(pad, 70000, 300);
  CHECK(pad.outputKind == 4464 && pad.outputStrength == 44);

  // 0x2115E0, each field of the car in its place: a car in mode 2 asks for the full output without reading the pad. In mode 0 the strength is
  // 3 + trunc(12 * sin(steering * 1/64 * weight0)) = 3 + trunc(12 * sin(1)) = 13 for a steering of 32 and the weight 2; in mode 1 the steering is
  // compared with the car's reference (kind 2 above it, 1 below) and the weight is the other: 3 + trunc(12 * sin(0.5)) = 8. The two weights differ,
  // so a swap shows. A signal under the threshold asks for the full output, a car without the motor for none, and the silence word or a game mode of 4
  // or more for none at all.
  Car car{};
  car.pulseMode = 2;
  car.motor = 1;
  car.speed = 5.0f;
  int reads = 0;
  std::int8_t steering = 32;
  const auto steeringByte = [&reads, &steering]() {
    ++reads;
    return steering;
  };
  const PadVibrationTuning tuning{2.0f, 1.0f, 1.0f};
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputEnabled == 1 && pad.outputKind == 0 && pad.outputStrength == 15 && reads == 0);
  car.pulseMode = 0;
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputKind == 0 && pad.outputStrength == 13 && reads == 1);
  car.pulseMode = 1;
  car.reference = 0;
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputKind == 2 && pad.outputStrength == 8 && reads == 2);
  car.reference = 64;  // the steering is 32 below it: the other kind, the same strength
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputKind == 1 && pad.outputStrength == 8);
  car.speed = 0.5f;  // under the threshold of 1
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputKind == 0 && pad.outputStrength == 15);
  car.speed = 5.0f;
  car.motor = 0;
  stepPadVibration(pad, car, tuning, 2, 0, steeringByte);
  CHECK(pad.outputStrength == 0);
  car.motor = 1;
  stepPadVibration(pad, car, tuning, 2, 1, steeringByte);
  CHECK(pad.outputKind == 0 && pad.outputStrength == 0);
  stepPadVibration(pad, car, tuning, 4, 0, steeringByte);
  CHECK(pad.outputKind == 0 && pad.outputStrength == 0);

  // 0x211500: the revs 8500 over the first gear's shift revs 9000 minus 1000 start the countdown at 1.5 seconds (half of the longest, 3), which one
  // step of 0.5 runs down to 1.0; the other gears' shift revs are not the ceiling
  EngineData engine{};
  engine.shiftRevs.fill(100.0f);
  engine.shiftRevs[0] = 9000.0f;
  car = Car{};
  car.revs = 8500.0f;
  stepCarOverRev(car, engine, {.timeStep = 0.5f, .gameMode = 2});
  CHECK(car.overRevRemaining == 1.0f && car.overRevTotal == 1.5f && car.progressBoost == 0.0f);
}

// The wheel particle asks (wheel_particle_stage.h) and the player's flags (player_status_stage.h): hand-worked values that protect the wiring of the
// car's and the status record's fields to the kernels' inputs.
struct RecordingParticles {
  std::array<int, 8> wheels{};
  int count = 0;
  void spawnWheelParticle(int wheel, bool burst, RandomStream&) {
    CHECK(!burst);
    wheels[static_cast<std::size_t>(count++)] = wheel;
  }
};

void testPlayerStages() {
  // 0x203CF8: a car faster than the first floor asks for each wheel in contact (exactly 1) that is at its limit: wheels 0 and 3 here; the plain
  // variant in pulse mode 1 above the second floor asks again for its rear wheels at their limit: wheel 3 again
  Car car{};
  car.speed = 10.0f;
  const std::uint32_t contact[4] = {1, 0, 1, 1}, atLimit[4] = {1, 1, 0, 1};
  for (std::size_t wheel = 0; wheel < 4; ++wheel) {
    car.wheels[wheel].contact = static_cast<std::int32_t>(contact[wheel]);
    car.wheels[wheel].atLimit = atLimit[wheel];
  }
  CarBody body{};
  body.playerFlag = 0;
  car.pulseMode = 1;
  RandomStream random{1, 65536.0f};
  RecordingParticles particles;
  stepCarWheelParticles(car, body, random, {5.0f, 8.0f}, particles);
  CHECK(particles.count == 3 && particles.wheels[0] == 0 && particles.wheels[1] == 3 && particles.wheels[2] == 3);
  particles = RecordingParticles{};
  body.playerFlag = 1;  // not the plain variant: only the first round
  stepCarWheelParticles(car, body, random, {5.0f, 8.0f}, particles);
  CHECK(particles.count == 2);
  particles = RecordingParticles{};
  car.speed = 4.0f;  // under the first floor, and the variant is not the plain one for the second round
  stepCarWheelParticles(car, body, random, {5.0f, 3.0f}, particles);
  CHECK(particles.count == 0);

  // 0x203DF0: the flag follows the input bits (bit 1) once the hold counter is 0; the third byte is bit 2; the level flag is the brake ramp over a
  // threshold; the ramp word climbs by 16 towards the ceiling of the game state while the car is fast, over the threshold and with wheels down
  car = Car{};
  PlayerStatus status{};
  car.nodeBits = 6;
  car.bitsHold = 0;
  car.brakeRamp = 5.0f;
  car.speed = 20.0f;
  car.wheelCounts.wheelsDown = 4;
  const PlayerFlagsSetup setup{1.0f, 10.0f};
  stepCarPlayerFlags(car, status, 1, setup);
  CHECK(status.following == 2 && status.bitFlag == 1 && status.levelFlag == 1 && status.ramp == 16 && car.bitsHold == 0);
  car.bitsHold = 5;  // the flag already follows the bit: the counter is cleared
  stepCarPlayerFlags(car, status, 1, setup);
  CHECK(status.ramp == 32 && car.bitsHold == 0);
  car.nodeBits = 0;  // the bit gone: the counter runs down first, the flag changes only at 0
  car.bitsHold = 3;
  stepCarPlayerFlags(car, status, 1, setup);
  CHECK(car.bitsHold == 2 && status.following == 2 && status.bitFlag == 0 && status.ramp == 48);
  car.speed = 1.0f;  // slow: the ramp falls by 8
  stepCarPlayerFlags(car, status, 1, setup);
  CHECK(status.ramp == 40);
  // the game state chooses the ceiling: from 0xC0 - 8 the ramp reaches the mode 1 ceiling (0xC0), mode 2 would climb on to 0xC8 (below its 0xFF)
  car.speed = 20.0f;
  status.ramp = 0xC0 - 8;
  stepCarPlayerFlags(car, status, 1, setup);
  CHECK(status.ramp == 0xC0);
  status.ramp = 0xC0 - 8;
  stepCarPlayerFlags(car, status, 2, setup);
  CHECK(status.ramp == 0xC0 - 8 + 16);
}

// The car's rumble (rumble_stage.h) and countdown (countdown_stage.h): hand-worked values that protect the wiring of the car's, the pad's and the
// race's fields to the kernels' inputs.
struct RecordingCountdownCallees {
  std::array<std::pair<std::uint32_t, std::uint32_t>, 4> stores{};
  int storeCount = 0;
  std::array<std::int32_t, 4> sounds{};
  int soundCount = 0;
  void setRecordWord(std::uint32_t index, std::uint32_t value) { stores[static_cast<std::size_t>(storeCount++)] = {index, value}; }
  void requestSound(std::int32_t sound) { sounds[static_cast<std::size_t>(soundCount++)] = sound; }
};

void testRumbleAndCountdown() {
  // 0x204018: the front wheels' rates -4 and the rear's 0 give the means -4 and 0; the smaller, -4, gives the strength trunc(4 * 200 / 10) = 80, which
  // raises the pad's peak of 10 (pairing the wheels across, 0 with 2 and 1 with 3, would give the means -2 and -2 and 40)
  Car car{};
  car.wheels[0].suspension.travelRateChange = -4.0f;
  car.wheels[1].suspension.travelRateChange = -4.0f;
  Pad pad{};
  pad.channelPeak = 10;
  const RumbleLimits limits{0.0f, 0.0f, 10.0f};
  stepCarRumble(car, pad, limits, {2, 0, 0});
  CHECK(pad.channelPeak == 80);
  pad.channelPeak = 90;  // already higher: no request
  stepCarRumble(car, pad, limits, {2, 0, 0});
  CHECK(pad.channelPeak == 90);
  pad.channelPeak = 10;
  stepCarRumble(car, pad, limits, {1, 0, 0});  // not racing
  stepCarRumble(car, pad, limits, {2, 5, 0});  // the input mode is not under 5
  CHECK(pad.channelPeak == 10);
  // the bumps: the edge asks at level 0x78 (mode 2 of the channel), a contact at its impact level (32 is mode 1); the silence word 1 blocks both
  car = Car{};
  pad = Pad{};
  car.againstEdge = 1;
  stepCarRumble(car, pad, limits, {2, 0, 0});
  CHECK(pad.channelMode == 2);
  car.againstEdge = 0;
  car.contacts = 1;
  car.impact = 32;
  stepCarRumble(car, pad, limits, {2, 0, 0});
  CHECK(pad.channelMode == 1);
  pad.channelMode = 0;
  stepCarRumble(car, pad, limits, {2, 0, 1});
  CHECK(pad.channelMode == 0);

  // 0x204170: the slot of the car's variant is cleared, the car's pad word is stored with kind 0; a car whose halfword and word agree and differ from
  // the course's counts one more (value 1), and a slot at 300 gives the first beep and sets the flag
  Race race{};
  race.raceMode = 1;
  race.timeLimit = 1;
  race.gameMode = 3;
  race.reverse = 5;
  car = Car{};
  CarBody countdownBody{};
  countdownBody.variant = 1;
  car.padWord = 0x1234;
  car.movingAlong = 2;
  car.facingAlong = 2;
  race.countdownSlots[1] = 299;
  RecordingCountdownCallees callees;
  CHECK(stepCarCountdown(car, countdownBody, race, callees) == CountdownOutcome::Done);
  CHECK(callees.storeCount == 2 && callees.stores[0] == std::make_pair(0x1234u, 0u) && callees.stores[1] == std::make_pair(0x1234u, 1u));
  CHECK(callees.soundCount == 1 && callees.sounds[0] == kBeepFirst && race.countdownSlots[1] == 300 && race.beepFlag == 1 && race.countdownSlots[0] == 0);
  // the third index is the beep flag itself: it is cleared, counts to 300 and, being nonzero then, asks for the second beep and clears itself
  countdownBody.variant = 2;
  race.beepFlag = 299;
  callees = RecordingCountdownCallees{};
  CHECK(stepCarCountdown(car, countdownBody, race, callees) == CountdownOutcome::Done);
  CHECK(callees.soundCount == 1 && callees.sounds[0] == kBeepSecond && race.beepFlag == 0);
  // the silence word blocks the beep (and no other zero word does: the input mode is 1 here)
  countdownBody.variant = 1;
  race.countdownSlots[1] = 299;
  race.beepFlag = 0;
  race.inputMode = 1;
  race.silence = 1;
  callees = RecordingCountdownCallees{};
  CHECK(stepCarCountdown(car, countdownBody, race, callees) == CountdownOutcome::Done);
  CHECK(callees.soundCount == 0 && race.countdownSlots[1] == 300 && race.beepFlag == 0);
  race.silence = 0;
  // a variant beyond the run: nothing is called or stored
  countdownBody.variant = 3;
  race.beepFlag = 7;
  callees = RecordingCountdownCallees{};
  CHECK(stepCarCountdown(car, countdownBody, race, callees) == CountdownOutcome::SlotOutsideRace && callees.storeCount == 0 && race.beepFlag == 7);
  // the state 3 stops the count after the first store and the clearing of the slot
  countdownBody.variant = 0;
  race.raceMode = 3;
  race.countdownSlots[0] = 50;
  callees = RecordingCountdownCallees{};
  CHECK(stepCarCountdown(car, countdownBody, race, callees) == CountdownOutcome::Done);
  CHECK(callees.storeCount == 1 && callees.soundCount == 0 && race.countdownSlots[0] == 0);
}

// The two updates of a car (car_update_stage.h) and the sparks' trigger (spark_trigger_stage.h): the order of the calls, and hand-worked values for
// the trigger's wiring.
struct RecordingCarCallees {
  std::string log;
  void note(const char* name, std::uint32_t car) { log += std::string(name) + "(" + std::to_string(car) + ") "; }
#define KAMATA_NOTE(member) \
  void member(std::uint32_t car) { note(#member, car); }
  KAMATA_NOTE(spreadOverWheels) KAMATA_NOTE(springDampers) KAMATA_NOTE(corneringPush) KAMATA_NOTE(lateralPush) KAMATA_NOTE(bodyForces)
  KAMATA_NOTE(carBody) KAMATA_NOTE(edgeContact) KAMATA_NOTE(slopeFrames) KAMATA_NOTE(sparkTrigger) KAMATA_NOTE(wheelParticles)
  KAMATA_NOTE(dumpTimer) KAMATA_NOTE(nodeState) KAMATA_NOTE(playerFlags) KAMATA_NOTE(carCountdown) KAMATA_NOTE(lanePlanning) KAMATA_NOTE(pulse)
  KAMATA_NOTE(lookAhead) KAMATA_NOTE(driverInput) KAMATA_NOTE(clutchLoad) KAMATA_NOTE(followAim) KAMATA_NOTE(excursion) KAMATA_NOTE(revBand)
#undef KAMATA_NOTE
};

struct RecordingBurst {
  int count = 0;
  kamata::core::Vec4 origin{}, direction{};
  void operator()(const kamata::core::Vec4& o, const kamata::core::Vec4& d) {
    ++count;
    origin = o;
    direction = d;
  }
};

void testCarUpdates() {
  RecordingCarCallees player;
  stepPlayerCarUpdate(7, player);
  CHECK(player.log == "spreadOverWheels(7) springDampers(7) corneringPush(7) bodyForces(7) carBody(7) edgeContact(7) slopeFrames(7) "
                      "sparkTrigger(7) wheelParticles(7) dumpTimer(7) nodeState(7) playerFlags(7) carCountdown(7) ");
  RecordingCarCallees computer;
  stepComputerCarUpdate(9, 2, computer);  // the mode 2 or more takes the computer drivers' sequence
  CHECK(computer.log == "lanePlanning(9) pulse(9) lookAhead(9) driverInput(9) clutchLoad(9) followAim(9) excursion(9) spreadOverWheels(9) "
                        "springDampers(9) lateralPush(9) bodyForces(9) carBody(9) edgeContact(9) slopeFrames(9) sparkTrigger(9) wheelParticles(9) "
                        "dumpTimer(9) nodeState(9) playerFlags(9) ");
  RecordingCarCallees shortUpdate;
  stepComputerCarUpdate(9, 1, shortUpdate);
  CHECK(shortUpdate.log.rfind("revBand(9) clutchLoad(9) spreadOverWheels(9) ", 0) == 0 && shortUpdate.log.find("lanePlanning") == std::string::npos);
}

void testSparkTrigger() {
  // a fast car (speed 10 over the limit 5) with two wheels down and its wait at 1: the wait runs to 0, and the spot in use at node 100 is near its node
  // 102 (the ring of 80 nodes: 2 away, under an eighth, 10): a burst from its position raised by 0.5 * 16 against its velocity, and the wait is 30
  Car car{};
  car.sparkWait = 1;
  car.wheelCounts.floorHits = 2;
  car.speed = 10.0f;
  car.node = 102;
  car.bodyPosition = {1.0f, 2.0f, 3.0f, 1.0f};
  car.velocity = {4.0f, 5.0f, 6.0f, 0.0f};
  car.groundHeight = 0.5f;
  std::array<PlayerSecondRecord, kPlayerSecondRecords> spots{};
  spots[1].listenerSet = 1;
  spots[1].listenerNode = 100;
  const SparkTriggerConstants setup{5.0f};
  RecordingBurst burst;
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  CHECK(burst.count == 1 && car.sparkWait == 30);
  CHECK(burst.origin.x == 1.0f && burst.origin.y == 2.0f + 0.5f * 16.0f && burst.origin.z == 3.0f);
  CHECK(burst.direction.x == -4.0f && burst.direction.y == -5.0f && burst.direction.z == -6.0f);
  // the first spot counts as well as the second
  car.sparkWait = 1;
  spots[1].listenerSet = 0;
  spots[0].listenerSet = 1;
  spots[0].listenerNode = 100;
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  CHECK(burst.count == 2 && car.sparkWait == 30);
  spots[0].listenerSet = 0;
  spots[1].listenerSet = 1;
  spots[1].listenerNode = 100;
  car.sparkWait = 30;
  // still waiting: it only counts down
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  CHECK(burst.count == 2 && car.sparkWait == 29);
  // a spot not in use, or a spot a long way round the ring (50 nodes away is 30 the short way), or a slow car: no burst, the wait stays 0
  car.sparkWait = 0;
  spots[1].listenerSet = 0;
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  spots[1].listenerSet = 1;
  spots[1].listenerNode = 52;
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  spots[1].listenerNode = 100;
  car.speed = 4.0f;
  stepCarSparkTrigger(car, spots, setup, 80, burst);
  CHECK(burst.count == 2 && car.sparkWait == 0);
}

// The player's sound (player_sound_stage.h): hand-worked values that protect the wiring of the car's, the race's and the records' fields.
struct RecordingSoundCallees {
  int snapshots = 0;
  std::array<std::int32_t, 4> requests{};
  int requestCount = 0;
  int ramps = 0;
  void snapshot(std::uint32_t) { ++snapshots; }
  void requestSound(std::int32_t id) { requests[static_cast<std::size_t>(requestCount++)] = id; }
  void startRamp(std::int32_t, std::int32_t) { ++ramps; }
};

void testPlayerSound() {
  Race race{};
  race.raceMode = 0;
  race.gameMode = 3;
  race.playerCount = 1;
  race.playerList[0] = 7;
  race.lapThreshold = 3;
  race.slipstreamStrength = 4.0f;
  race.steadyTicks[0] = 5;
  Car car{};
  car.pulseMode = 2;  // not a mode that makes a mark
  car.dumpStrength = 0x1AB;
  car.slipstream = 3.0f;
  car.roomLeft = 3.0f;
  car.acrossOverWidth = 1.0f;
  car.againstEdge = 1;
  car.rank = 1;
  car.previousRank = 2;
  car.lap = 1;
  car.wheelCounts.wheelsDown = 4;
  car.wheels[0].contact = 1;
  car.wheels[1].contact = 2;
  PlayerSoundRecord record{};
  PlayerSecondRecord second{};
  const PlayerSoundConstants setup{10.0f, MarkConstants{}};
  RecordingSoundCallees callees;
  const auto carOf = [&car](std::uint32_t ref) -> const Car& {
    CHECK(ref == 7);
    return car;
  };
  CHECK(stepPlayerSound(race, 0, record, second, setup, 100, carOf, callees) == PlayerSoundOutcome::Done);
  // the snapshot first; the strength byte is the low byte of the dump strength; the ratio the car's slipstream over the race's word (3 / 4); the lift
  // (4 - 3) / 2.5; the restart byte 99 for a car against the edge with its restart word zero; wheel 0 in contact 1 sets 0x10 and bit 1, wheel 1 in
  // contact 2 sets 0x20 and bit 0
  CHECK(callees.snapshots == 1);
  CHECK(record.mark == 0xAB && record.damp == 0.75f && record.wheels == 0x33 && record.kind == 0);
  CHECK(second.lift == (4.0f - 3.0f) / 2.5f && second.restart == 99);
  // a better place than the last, under four, odd: the one request; the place changed, so the steady count is reset
  CHECK(callees.requestCount == 1 && callees.requests[0] == kSoundGainedOdd && callees.ramps == 0 && race.steadyTicks[0] == 0);
  // a mark: the pulse mode 0 with the over-rev countdown running and a slip of -500 (half of the 1000 that is the whole mark) at the scale 10 is an
  // over-rev mark of the amount 5 and the extent 0x4000 (the two halfwords differ, so a swap of them shows); a restart word with the lowest set bit 2
  // gives 3 in a race of one player
  car.pulseMode = 0;
  car.overRevRemaining = 3.0f;
  car.slipRate = -500.0f;
  car.restart = 4;
  callees = RecordingSoundCallees{};
  race.steadyTicks[0] = 0;
  CHECK(stepPlayerSound(race, 0, record, second, setup, 100, carOf, callees) == PlayerSoundOutcome::Done);
  CHECK(record.kind == 3 && record.bodyVolume == 5 && record.bodyPitch == 0x4000 && second.restart == 3);
  car.pulseMode = 2;
  // the halfway call and the final call with the ramp: 400 nodes, the course forwards, the car's nodes 190 and 205 either side of the node 200 (200
  // behind the start node 0, which is also half way round), the first lap of three, standing second with two laps finished, the ramp wanted
  car.rank = car.previousRank = 1;
  car.restart = 1;
  car.standing = car.otherStanding = 2;  // the two standings agree, so the steady count is kept and grows
  car.finishedLaps = 2;
  car.previousNode = 190;
  car.node = 205;
  race.reverse = 1;
  race.startNode = 0;
  race.rampWord = 1;
  race.steadyTicks[0] = 4;
  callees = RecordingSoundCallees{};
  CHECK(stepPlayerSound(race, 0, record, second, setup, 400, carOf, callees) == PlayerSoundOutcome::Done);
  CHECK(callees.requestCount == 2 && callees.requests[0] == kSoundHalfwayFirst && callees.requests[1] == kSoundFinal && callees.ramps == 1);
  CHECK(race.halfwayStage == 1 && race.finalCrossingCalled == 1 && race.steadyTicks[0] == 5);
  // a player beyond the race's list: nothing is called
  callees = RecordingSoundCallees{};
  CHECK(stepPlayerSound(race, 2, record, second, setup, 100, carOf, callees) == PlayerSoundOutcome::PlayerOutsideList && callees.snapshots == 0);
  // a course without nodes is the original's break 7, after the records are written
  race.halfwayStage = 0;
  race.finalCrossingCalled = 0;
  record = PlayerSoundRecord{};
  CHECK(stepPlayerSound(race, 0, record, second, setup, 0, carOf, callees) == PlayerSoundOutcome::CourseHasNoNodes && record.mark == 0xAB);
}

// The car contact (contact_stage.h): the stage's own work (the ring and the checks), with a pair that
// the kernel drops for being far apart along the course so that the result is easy to work by hand; car_contact.h's arithmetic has its own tests.
void testContactStages() {
  Race race{};
  race.carCount = 2;
  race.ringCars[0] = 10;
  race.ringCars[1] = 11;
  race.ringCursor = 2;
  Car first{}, second{};
  first.keyByRing = 0;
  second.keyByRing = 1000;  // 1000 along the ring of 5000 is over the folded gap of 800
  CarBody firstBody{}, secondBody{};
  firstBody.carNumber = 5;
  secondBody.carNumber = 3;
  first.apart = 0xFFFFFFFFu;
  second.apart = 0xFFFFFFFFu;
  const ContactConstants constants{};
  std::int32_t ring = 5000;
  const auto carAt = [&](std::uint32_t ref) -> Car& { return ref == 10 ? first : second; };
  const auto bodyAt = [&](std::uint32_t ref) -> const CarBody& { return ref == 10 ? firstBody : secondBody; };
  CHECK(stepCarContacts(10, race, constants, ring, carAt, bodyAt) == ContactOutcome::Done);
  // the pair is dropped (the gap of the keys is over the limit) and each car forgets the other's bit
  CHECK(first.apart == ~(1u << 3) && second.apart == ~(1u << 5));
  // the checks store nothing: too many cars, a starting place beyond the list, a car named twice, a ring of zero (the original's break 7) or of less
  first.apart = second.apart = 0xFFFFFFFFu;
  Race bad = race;
  bad.carCount = kMaxRaceCars + 1;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::CountOutsideRace);
  bad = race;
  bad.carCount = -1;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::CountOutsideRace);
  bad = race;
  bad.ringCursor = 3;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::StartOutsideList);
  bad = race;
  bad.ringCars[1] = 10;  // only the first car is named, twice
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::CarListedTwice);
  bad = race;
  ring = 0;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::KeyRingIsZero);
  ring = -1;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::KeyRingNegative);
  CHECK(first.apart == 0xFFFFFFFFu && second.apart == 0xFFFFFFFFu);
  // the first car alone in the ring has no pair, so a ring of zero does not matter
  bad.carCount = 1;
  bad.ringCursor = 0;
  ring = 0;
  CHECK(stepCarContacts(10, bad, constants, ring, carAt, bodyAt) == ContactOutcome::Done);

  // 0x20CA88: two unit squares 10 apart along x (the second car's matrix moves its points): the first's points are the lanes of the first quad as they
  // are, the second's are moved; the squares do not overlap
  Car left{}, right{};
  CarBody leftBody{}, rightBody{};
  const float corners[4][2] = {{1.0f, 1.0f}, {-1.0f, 1.0f}, {1.0f, -1.0f}, {-1.0f, -1.0f}};
  for (std::size_t i = 0; i < 4; ++i) leftBody.footprint[i] = rightBody.footprint[i] = {corners[i][0], 0.0f, corners[i][1], 1.0f};
  left.carMatrix = kamata::core::identity();
  right.carMatrix = kamata::core::identity();
  right.carMatrix.row[3] = {10.0f, 0.0f, 0.0f, 1.0f};
  CHECK(stepQuadOverlap(left, leftBody, right, rightBody, OverlapThresholds{}) == Overlap::None);
}

// A pair that reaches the passes: close along the ring, the same value, near each other and at one height (the cars' footprints are squares). The pair
// is the last one looked at and the last that went through the passes, and the contact bits the passes made are the lanes' masks.
void testContactPasses() {
  Race race{};
  race.carCount = 2;
  race.ringCars[0] = 10;
  race.ringCars[1] = 11;
  race.ringCursor = 2;
  Car first{}, second{};
  second.keyByRing = 10;
  CarBody firstBody{}, secondBody{};
  firstBody.carNumber = 0;
  secondBody.carNumber = 1;
  const float corners[4][2] = {{-1.0f, 1.0f}, {1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};
  for (std::size_t i = 0; i < 4; ++i) firstBody.footprint[i] = secondBody.footprint[i] = {corners[i][0], 0.0f, corners[i][1], 1.0f};
  first.carMatrix = kamata::core::identity();
  second.carMatrix = kamata::core::identity();
  second.carMatrix.row[3] = {1.0f, 0.0f, 0.0f, 1.0f};
  first.frameRotation = second.frameRotation = kamata::core::identity();
  first.carPosition = {0.0f, 0.0f, 0.0f, 1.0f};
  second.carPosition = {1.0f, 0.0f, 0.0f, 1.0f};
  const ContactConstants constants{};
  std::int32_t ring = 5000;
  const auto carAt = [&](std::uint32_t ref) -> Car& { return ref == 10 ? first : second; };
  const auto bodyAt = [&](std::uint32_t ref) -> const CarBody& { return ref == 10 ? firstBody : secondBody; };
  CHECK(stepCarContacts(10, race, constants, ring, carAt, bodyAt) == ContactOutcome::Done);
  // the ring is walked back from the cursor 2: the second car (entry 1) is the pair and goes through the passes, which leave no pair flagged
  CHECK(first.apart == 0 && second.apart == 0);
}

void testRandom() {
  const RandomStep first = nextRandom(0);
  CHECK(first.state == 0x3039u && first.value == 0);
  const RandomStep second = nextRandom(1);
  CHECK(second.state == 0x41C67EA6u && second.value == 0x41C6u);
  CHECK(kamata::core::randomFraction(32768, 65536.0f) == 0.5f);
}

void testRingAndGap() {
  CHECK(ringOffset(2, 1, true, 5) == 3 && ringOffset(4, 1, true, 5) == 0);
  CHECK(ringOffset(0, 1, false, 5) == 4 && ringOffset(3, 7, false, 5) == 1);
  CHECK(extentGap(10.0f, 4.0f, 20.0f, 6.0f, true) == 16.5f && extentGap(10.0f, 4.0f, 20.0f, 6.0f, false) == 4.5f);
}

void testSteeringTuning() {
  CHECK(speedBlend(2.0f, 0.5f, 0.5f) == 1.5f);
  const Handling data{10.0f, 0.5f, 2.0f, 0.0f, 0.0f, 1.0f};
  // speed 5 of a cap 10: rate (5 / 5) * 0.5, bias (1 - 5 / 10)^2, blend (0.25 * 0.5 + 0.5) * 0.5
  const SteeringTuningValues v = steeringTuningFor(data, 5.0f, 0.0f, 0.5f);
  CHECK(v.rate == 0.5f && v.bias == 0.25f && v.steering.negativeScale == 0.3125f && v.steering.positiveScale == -0.3125f);
  CHECK(v.steering.negativeStep == 0.078125f && v.steering.positiveStep == -0.078125f && v.magnitude == 0.3125f);
  // a positive lateral value moves the blend's parameter: base + gain * lateral = 0.5 + 1 * 0.5 = 1, and a blend at 1 is the rate itself
  CHECK(steeringTuningFor(data, 5.0f, 0.5f, 0.5f).magnitude == 0.5f);
  // above the cap the bias is zero and the rate stops growing
  const SteeringTuningValues fast = steeringTuningFor(data, 50.0f, 0.0f, 0.5f);
  CHECK(fast.bias == 0.0f && fast.rate == 1.0f);
}

void testPulse() {
  // mode 1: a constant step of 0.25 toward the target 1 while grounded; it rests there at the end
  PulseState s{0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f};
  const PulseInputs constant{1, 4, 0.25f, 0.0f, 0.25f};
  s = updatePulse(s, constant);
  CHECK(s.valueB == 0.25f && s.remaining == 0.75f);
  for (int i = 0; i < 3; ++i) s = updatePulse(s, constant);
  CHECK(s.valueB == 1.0f && s.remaining == 0.0f);
  // not grounded: nothing advances
  s = updatePulse({0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f}, {1, 3, 0.25f, 0.0f, 0.25f});
  CHECK(s.valueB == 0.0f && s.remaining == 1.0f);
  // mode 0: a triangular profile; at the middle of a length-1 pulse the step is (2 * 0.5) * 1
  s = updatePulse({10.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f}, {0, 4, 0.25f, 1.0f, 2.0f});
  CHECK(s.valueA == 1.0f && s.remaining == 0.25f);
  s = updatePulse({10.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}, {0, 4, 0.25f, 1.0f, 2.0f});  // the start of the profile: no step
  CHECK(s.valueA == 0.0f && s.remaining == 0.75f);
  // mode 1 between pulses: the cooldown runs out and the pulse is cleared
  s = updatePulse({0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.1f}, {1, 4, 0.25f, 0.0f, 0.25f});
  CHECK(s.remaining == 0.0f && s.valueB == 0.5f);
  // the cooldown runs down to zero between pulses; other modes do nothing
  s = updatePulse({0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f}, {0, 4, 0.25f, 1.0f, 2.0f});
  CHECK(s.cooldown == 0.0f);
  s = updatePulse({0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.1f}, {2, 4, 0.25f, 1.0f, 2.0f});
  CHECK(s.valueA == 1.0f && s.cooldown == 0.1f);
}

void testRevBand() {
  RevBandInputs in{3, 0, 0, 5000.0f, 8000.0f, 2000.0f, 65536.0f};
  // below the threshold: the flags are set and the threshold moves up to the redline minus up to 500 (random value 0 here)
  RevBandState s = updateRevBand({0, 6000.0f, 0}, in);
  CHECK(s.padWord == kThrottleBits && s.threshold == 7500.0f && s.randomState == 0x3039u);
  // above it with the flags set: they are cleared and the threshold goes to the ceiling plus up to 1000
  in.revs = 9000.0f;
  s = updateRevBand({kThrottleBits, 7500.0f, 0}, in);
  CHECK(s.padWord == 0 && s.threshold == 2000.0f);  // the random value is 0 here
  // a car class of 12 or more, or a game mode of 2 or more, is left alone
  in.carClass = 12;
  in.gameMode = 0;
  s = updateRevBand({0, 6000.0f, 7}, in);
  CHECK(s.padWord == 0 && s.threshold == 6000.0f && s.randomState == 7);
  in.carClass = 3;
  in.gameMode = 2;
  s = updateRevBand({0, 6000.0f, 7}, in);
  CHECK(s.padWord == 0 && s.randomState == 7);
  // game mode 1 late in its timer sets the flags whatever happens
  in.carClass = 3;
  in.gameMode = 1;
  in.timer = 0x168;
  in.revs = 7000.0f;
  s = updateRevBand({0, 6000.0f, 0}, in);
  CHECK((s.padWord & kThrottleBits) == kThrottleBits);
}

void testSwerve() {
  const auto length = [](std::int32_t) { return 10.0f; };
  const auto angle = [](std::int32_t i) { return 0.25f * static_cast<float>(i); };
  SwerveInputs in{1.0f, 4, 20.0f, 1, true, 8, 1.0f, 0.5f, 65536.0f};
  // speed 20 for 3 seconds is 60: six nodes of length 10 ahead of node 1
  SwerveState s = planSwerve({false, 0, 0.0f, 0.0f, 0.0f, 0}, in, length, angle);
  CHECK(s.active && s.target == 7 && s.elapsed == 0.0f);
  // the first draw (state 0, value 0) gives the amount: half the angle difference times (0 * scale - offset + 1)
  CHECK(s.amount == (0.25f * 6.0f * 0.5f) * ((0.0f * 1.0f - 0.5f) + 1.0f));
  // the second draw gives the duration: (fraction + 3) - 0.5
  const RandomStep second = nextRandom(nextRandom(0).state);
  CHECK(s.randomState == second.state && s.duration == (kamata::core::randomFraction(second.value, 65536.0f) + 3.0f) - 0.5f);
  // it does nothing when a swerve is under way, off the ground, or without a look-ahead
  SwerveState busy{true, 3, 1.0f, 2.0f, 3.0f, 9};
  CHECK(planSwerve(busy, in, length, angle).randomState == 9);
  in.wheelsDown = 3;
  CHECK(!planSwerve({false, 0, 0.0f, 0.0f, 0.0f, 0}, in, length, angle).active);
  in.wheelsDown = 4;
  in.lookAhead = 0.0f;
  CHECK(!planSwerve({false, 0, 0.0f, 0.0f, 0.0f, 0}, in, length, angle).active);
}

void testDriverInput() {
  DriverInputs in{};
  in.position = 1.0f;
  in.limit = 2.0f;
  in.speed = 10.0f;
  in.brakeAboveSpeed = 100.0f;
  in.slowSpeed = 0.0f;
  // below the limit: both pedals cleared, the throttle full
  DriverInputResult r = updateDriverInput({0xFFFFu, 0}, in);
  CHECK(r.state.padWord == 0xC7FFu && !r.runSwervePlanner);
  // at 1.5 times the limit: the brake is full and the swerve planner runs
  in.position = 3.0f;
  r = updateDriverInput({0xFFFFu, 0}, in);
  CHECK(r.state.padWord == 0xF8FFu && r.runSwervePlanner);
  // crawling with no throttle: full throttle, no brake
  in.speed = 1.0f;
  r = updateDriverInput({0xFFFFu, 0}, in);
  CHECK(throttleLevel(r.state.padWord) == kMaxLevel && brakeLevel(r.state.padWord) == 0);
  // the counter holds the brake and counts down; when it runs out it goes to the lowest value; a negative one counts up
  in.speed = 10.0f;
  r = updateDriverInput({0u, 3}, in);
  CHECK(brakeLevel(r.state.padWord) == kMaxLevel && throttleLevel(r.state.padWord) == 0 && r.state.brakeCounter == 2);
  CHECK(updateDriverInput({0u, 1}, in).state.brakeCounter == -0xF0);
  CHECK(updateDriverInput({0u, -5}, in).state.brakeCounter == -4);
  in.restart = true;
  CHECK(updateDriverInput({0u, 3}, in).state.brakeCounter == -0xF0 + 1);
  in.restart = false;
  // mode 1: a low throttle that falls with the speed below the slow speed, and the brake above the brake speed
  in.position = 1.0f;
  in.mode = 1;
  in.slowSpeed = 30.0f;
  in.slowOffset = 5.0f;
  in.slowScale = 0.5f;  // (10 - 5) * 0.5 = 2.5 -> 2 steps -> level 5 - 2
  CHECK(updateDriverInput({0xFFFFu, 0}, in).state.padWord == 0xC3FFu);
  in.brakeAboveSpeed = 5.0f;
  in.slowSpeed = 0.0f;
  CHECK(updateDriverInput({0xFFFFu, 0}, in).state.padWord == 0xF8FFu);
  // mode 2: a throttle level of 5 or more is cut to 4
  in.mode = 2;
  CHECK(updateDriverInput({0xFFFFu, 0}, in).state.padWord == 0xC4FFu);
}

void testLanes() {
  CHECK(lanePosition(1.0f, 0.0f, 4.0f, 6.0f) == 0.25f);           // 1 / (6 - 2)
  CHECK(lanePosition(-8.0f, 0.0f, 4.0f, 6.0f) == -1.0f);          // clamped to the edge
  CHECK(lanePosition(3.0f, 0.0f, 4.0f, 3.0f) == 1.0f);
  CHECK(lanePosition(-1.0f, 0.0f, 1.5f, 3.0f) == 0.0f);           // no room on that side: the wrong sign counts as zero
  CHECK(std::fabs(nodeFraction(1.0f, 3.0f, 5.0f) - 1.0f / 3.0f) < 1e-6f);
  CHECK(nodeFraction(1.0f, 3.0f, 2.0f) == 1.0f && nodeFraction(-1.0f, 2.0f, 5.0f) == -1.0f);  // no room: plus or minus 1
}

void testPulseSetup() {
  PulseSetup s{{1.0f, 1.0f, 5.0f, 3.0f, 0.0f, 0.0f}, 1, 0.0f, 0.0f};
  const LanePlace lane{1.0f, 0.5f, 4.0f, 6.0f};  // 0.5 across (1 - 0.5) of a room of 6 - 2 = 4... a fraction of 0.125
  // kind 0 from another mode: the pulse starts from the lane position and heads for zero
  PulseSetupResult r = setUpPulse(s, {0, lane, 3.0f, 0.5f});
  CHECK(r.setup.mode == 0 && r.setup.state.targetA == 0.0f && r.setup.state.valueA == 0.125f && r.setup.state.remaining == 1.0f);
  CHECK(r.setup.length == 1.0f && r.setup.rate == -0.125f && r.planned);
  // kind 0 while already in mode 0: nothing, not even the note
  s.mode = 0;
  r = setUpPulse(s, {0, lane, 3.0f, 0.5f});
  CHECK(!r.planned && r.setup.state.remaining == 0.0f);
  // kind 1 from mode 0: the second value starts at the start value (7, not the old 3); the rate is the way to the target (5) over the
  // way plus one, per step
  r = setUpPulse(s, {1, lane, 7.0f, 0.5f});
  CHECK(r.setup.mode == 1 && r.setup.state.valueB == 7.0f && r.setup.state.remaining == 3.0f && r.planned);
  CHECK(std::fabs(r.setup.rate - (-2.0f / 3.0f) * 0.5f) < 1e-6f);
  // any other kind: only the note
  r = setUpPulse(s, {2, lane, 0.0f, 0.5f});
  CHECK(r.planned && r.setup.mode == 0);
}

void testCatchUp() {
  CatchUpInputs in{};
  in.raceMode = kamata::core::RaceMode::PacMan;
  in.score = 1000;
  in.leaderScore = 500;
  in.leadingLimit = 3;
  in.aheadLimit = 3;
  in.carClass = 12;
  // 5 above the leader (500 / 100) is more than the limit of 3: the mode is Leading and the class 12 entry is flagged
  CatchUpResult r = updateCatchUp(in);
  CHECK(r.applies && r.mode == CatchUpMode::Leading && r.flagged);
  in.score = 100;  // 4 below the leader: past the limit the other way: reset
  in.mode = CatchUpMode::Close;
  r = updateCatchUp(in);
  CHECK(r.mode == CatchUpMode::None && !r.flagged);
  in.score = 600;  // 1 above, class 13: Close
  in.carClass = 13;
  in.mode = CatchUpMode::None;
  CHECK(updateCatchUp(in).mode == CatchUpMode::Close);
  in.raceMode = kamata::core::RaceMode::TimeAttack;  // a mode that runs no catch-up logic is left alone
  CHECK(!updateCatchUp(in).applies);
  in.raceMode = kamata::core::RaceMode::Duel;  // mode 1 resets Leading late in the race
  in.mode = CatchUpMode::Leading;
  in.score = 1000;
  in.lap = 2;
  in.lapThreshold = 1;
  CHECK(updateCatchUp(in).mode == CatchUpMode::None);
}

void testChase() {
  ChaseInputs in{};
  in.raceMode = kamata::core::RaceMode::GrandPrix;
  in.opening = 1.0f;
  in.openingThreshold = 0.5f;
  in.closing = 2.0f;  // between 1.5 and 4
  in.carClass = 0xD;
  in.followsLeader = true;
  in.distance = -1000;
  in.lateral = 1.0f;
  in.leaderLateral = 0.0f;
  in.nearSpeed = 5.0f;
  in.speed = 8.0f;
  ChaseResult r = chase(in);
  CHECK(r.firstPulse && r.secondPulse && r.setBrakeCounter && r.brakeCounter == 0x3C);
  in.distance = -5000;  // far behind: no second pulse and no hold
  r = chase(in);
  CHECK(r.firstPulse && !r.secondPulse && !r.setBrakeCounter);
  in.raceMode = kamata::core::RaceMode::TimeAttack;  // modes 2 and 3 and 5 to 8 do nothing
  CHECK(!chase(in).firstPulse);
  in.raceMode = kamata::core::RaceMode::GrandPrix;
  in.closing = 1.0f;  // between 0 and 1.5: no pulse
  CHECK(!chase(in).firstPulse);
  in.closing = -5.0f;  // above -10: a pulse
  CHECK(chase(in).firstPulse);
}

void testAvoid() {
  const AvoidInputs in{5.0f, 5.0f, 0.0f, 0.0f, 0.5f, 0.5f};
  // no neighbours: the bounds are the room minus the margin on each side and nothing is outside them
  AvoidResult r = avoid(in, {}, {});
  CHECK(r.lowerBound == -3.0f && r.upperBound == 3.0f && r.action == AvoidAction::None);
  // a car to the right, close enough (10 * 0.5 < 10): the upper bound moves to its lateral position minus 3, and the lane centre
  // is outside
  const Neighbour right[] = {{10.0f, 10, 2.0f}};
  r = avoid(in, right, {});
  CHECK(r.upperBound == -1.0f && r.action == AvoidAction::HoldPosition && r.holdTarget == 0.0f);
  // too far to count (20 * 0.5 is 10, which is not below the gap of 10): unchanged
  const Neighbour far[] = {{10.0f, 20, 2.0f}};
  CHECK(avoid(in, far, {}).upperBound == 3.0f);
  // a car to the left narrows the lower bound
  const Neighbour left[] = {{10.0f, 10, -2.0f}};
  CHECK(avoid(in, {}, left).lowerBound == 1.0f);
  // the car itself outside the bounds while the lane centre is inside: it returns
  AvoidInputs out = in;
  out.lateral = 3.5f;
  CHECK(avoid(out, {}, {}).action == AvoidAction::ReturnToCentre);
}

void testGapPick() {
  const float one[] = {1.0f};
  // bounds -3 and 3 with a car at 1: the widest gap is 4 from -3 to 1, aimed at -1; with the lane centre at 3 that is 4 away
  GapPick p = pickGap(one, -3.0f, 3.0f, 3.0f, 5.0f, 5.0f);
  CHECK(p.found && std::fabs(p.aim - (-1.0f / 3.0f)) < 1e-6f);
  CHECK(!pickGap(one, -3.0f, 3.0f, 0.0f, 5.0f, 5.0f).found);  // -1 is within 2 of the centre
  const float far[] = {10.0f};
  CHECK(!pickGap(far, -3.0f, 3.0f, 0.0f, 5.0f, 5.0f).found);  // a single car more than 2.5 from the centre is ignored
  CHECK(!pickGap({}, -3.0f, 3.0f, 0.0f, 5.0f, 5.0f).found);
}

void testLookAhead() {
  const auto lane = [](std::int32_t) { return LaneStep{0.0f, 10.0f, 0.0f, 5.0f, 5.0f}; };
  const auto node = [](std::int32_t i) { return SegmentRecord{.angle = i == 58 ? 0.5f : 0.75f, .length = 10.0f, .taper = 0.0f}; };
  LookAheadInputs in{};
  in.speed = 20.0f;
  in.targetAngle = 0.5f;
  in.carAngle = 0.5f;
  in.ascending = true;
  in.node = 50;
  in.nodeCount = 100;
  in.mode = 1;
  in.dt = 1.0f;
  // 20 / 2.5 = 8 nodes ahead of 50 is node 58; two steps of length 10 cover 20: the turns are 0 then 0.5 - 0.75
  LookAheadResult r = lookAhead(in, lane, node);
  CHECK(r.distance == 20.0f && r.leftTurn == -0.25f && r.rightTurn == 0.0f && r.total == 0.25f && r.largest == -0.25f &&
        r.scaled == 0.25f);
  // the distance is limited to 10 .. 100
  in.speed = 500.0f;
  CHECK(lookAhead(in, lane, node).distance == 100.0f);
  in.speed = 1.0f;
  CHECK(lookAhead(in, lane, node).distance == 10.0f);
  // the lane table (mode 0): flat lanes with no spread cover their base length; the turn from the heading 0.5 + 0 to the lane angle 0
  in.mode = 0;
  in.speed = 20.0f;
  in.spread = 0.0f;
  r = lookAhead(in, lane, node);
  CHECK(r.leftTurn == 0.0f && r.rightTurn > 0.49f && r.rightTurn < 0.51f);  // 0.5 turned once, then flat
  // driven backwards: the heading is turned half round (the walk then goes down the table)
  in.mode = 1;
  in.ascending = false;
  const LookAheadResult back = lookAhead(in, lane, node);
  CHECK(back.leftTurn + back.rightTurn != r.leftTurn + r.rightTurn);
}

void testDoubleMath() {
  CHECK(kamata::core::widen(1.5f) == 1.5 && kamata::core::narrow(0.1) == 0.1f && kamata::core::widen(0.1f) != 0.1);
  CHECK(kamata::core::truncateToUint32(2.9f) == 2 && kamata::core::truncateToUint32(-1.0f) == 0 && kamata::core::truncateToUint32(-0.0f) == 0);
  CHECK(kamata::core::truncateToUint32(3.0e9f) == 3000000000u && kamata::core::truncateToUint32(5.0e9f) == 0xFFFFFFFFu);
  CHECK(kamata::core::truncateToUint32(std::bit_cast<float>(0x7FC00000u)) == 0 &&
        kamata::core::truncateToUint32(std::bit_cast<float>(0x7F800000u)) == 0xFFFFFFFFu);
}

void testWheelSpin() {
  WheelSpinInputs in{};
  in.mode = 0;
  in.firstStep = 1.0f;
  in.secondStep = 2.0f;
  in.dt = 0.5f;
  in.unit = 8.0f;
  in.constants = {0.004f, 0.005f, 0.006f, 0.007f};
  // not engaged: both pairs step by the first step times dt, 0.5
  WheelAngles w = spinWheels(in, {0.0f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == 0.5f && w[1] == 0.5f && w[2] == 0.5f && w[3] == 0.5f);
  // engaged and reversing in the mode for both pairs: both turn by minus the second step times dt
  in.mode = kBothMode;
  in.engagement = 1.0f;
  in.reverse = -1.0f;
  w = spinWheels(in, {0.0f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == -1.0f && w[2] == -1.0f);
  // the split mode: the first pair takes the driven step, the second the first step
  in.mode = kSplitMode;
  in.reverse = 1.0f;
  w = spinWheels(in, {0.0f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == 1.0f && w[2] == 0.5f);
  // the dead zones differ by pair and sign: the step 0.006 is above the first pair's positive zone (0.005) and under the second's (0.007)
  in.mode = 0;
  in.engagement = 0.0f;
  in.firstStep = 0.012f;  // times dt 0.5
  w = spinWheels(in, {0.25f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == 0.25f + 0.006f && w[2] == 0.0f);
  // a step beyond a unit is folded back and added: 18 * 0.5 = 9 over 8 is 5, and -9 is -5 (wrapped once like any angle)
  in.firstStep = 18.0f;
  w = spinWheels(in, {0.0f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == kamata::core::wrapOnce(5.0f));
  in.firstStep = -18.0f;
  w = spinWheels(in, {0.0f, 0.0f, 0.0f, 0.0f});
  CHECK(w[0] == kamata::core::wrapOnce(-5.0f));
  using kamata::sim::steering_angle_detail::fold;
  CHECK(fold(9.0f, 8.0f) == 5.0f && fold(-9.0f, 8.0f) == -5.0f && fold(16.0f, 8.0f) == 4.0f && fold(7.0f, 8.0f) == 7.0f);
}

void testSteeringAngle() {
  SteeringAngleInputs in{};
  in.speed = 10.0f;
  in.lateral = 0.2f;
  in.dt = 0.5f;
  in.constants = {0.15f, 0.6f, 0.03f, 0.6f};
  // the target is the lateral value 0.2: the angle moves by (0.2 + 0.2) * 0.5 and the reference is (0.2 / 0.6) * 127 truncated
  SteeringAngleResult r = moveSteeringAngle(in);
  CHECK(r.angle == 0.2f && r.reference == 42 && r.wrapped == 0.2f);
  // a small target (below the minimum) is followed by the small-target rule: the angle moves by (target / 0.2) * dt
  in.lateral = 0.01f;
  r = moveSteeringAngle(in);
  CHECK(std::fabs(r.angle - 0.01f / 0.2f * 0.5f) < 1e-6f);
  // below the speed floor the lateral value does not count; the steering value pulls the target to 15 times its size, up to the
  // maximum, and its sign gives the target's
  in.lateral = 0.5f;
  in.speed = 0.1f;
  in.steeringValue = -0.02f;  // 0.3, below the maximum 0.6
  r = moveSteeringAngle(in);
  CHECK(std::fabs(r.angle - (-0.3f - 0.0f) * 0.5f * 2.0f) < 1e-6f);
  in.steeringValue = -0.5f;  // 7.5, clamped to 0.6
  r = moveSteeringAngle(in);
  CHECK(std::fabs(r.angle - (-0.6f)) < 1e-6f);
}

void testCarMotion() {
  using kamata::core::Vec4;
  const PullRange range{1.0f, 0.25f, -1.0f, 0.5f};
  CHECK(pulledIntoRange(2.0f, range) == 1.75f && pulledIntoRange(-2.0f, range) == -1.5f && pulledIntoRange(1.0f, range) == 1.0f && pulledIntoRange(-1.0f, range) == -1.0f);
  const std::array<PullRange, 3> ranges{range, range, range};
  // the bias goes to the second lane before its pull; the w lane is not touched
  const Vec4 pulled = pulledChange({0.5f, 0.5f, 3.0f, 7.0f}, 1.0f, ranges);
  CHECK(pulled.x == 0.5f && pulled.y == 1.25f && pulled.z == 2.75f && pulled.w == 7.0f);
  // rounded to thousandths: 0.0126 * 1000 is cut to 12, back and scaled by 0.001
  const Vec4 rounded = quantized({0.0126f, -0.0126f, 0.0f, 2.0f}, 0.001f);
  CHECK(rounded.x == 12.0f * 0.001f && rounded.y == -12.0f * 0.001f && rounded.w == 2000.0f * 0.001f);
  CHECK(heldInRange(2.0f, -1.0f, 1.5f) == 1.5f && heldInRange(-2.0f, -1.0f, 1.5f) == -1.0f && heldInRange(0.25f, -1.0f, 1.5f) == 0.25f);
  // below the second mode only the height moves and the horizontal velocity goes to zero; from it the car moves by the whole change
  const Vec4 position{1.0f, 2.0f, 3.0f, 1.0f}, change{0.5f, 0.25f, -0.5f, 0.0f};
  BodyMove moved = movedBody(1, position, 4.0f, 5.0f, change);
  CHECK(moved.position.x == 1.0f && moved.position.y == 2.25f && moved.position.z == 3.0f && moved.velocityX == 0.0f && moved.velocityZ == 0.0f);
  moved = movedBody(2, position, 4.0f, 5.0f, change);
  CHECK(moved.position.x == 1.5f && moved.position.y == 2.25f && moved.position.z == 2.5f && moved.velocityX == 4.0f && moved.velocityZ == 5.0f);
  // frames: with no angles the car's frame is the translation; the way back is the identity
  const BodyFrames frames = bodyFrames({0.0f, 0.0f, 0.0f, 0.0f}, position);
  CHECK(frames.withPosition.row[3].x == 1.0f && frames.withPosition.row[3].y == 2.0f && frames.withPosition.row[3].z == 3.0f && frames.withPosition.row[0].x == 1.0f);
  CHECK(frames.rotationOnly.row[3].x == 0.0f && frames.rotationOnly.row[1].y == 1.0f);
  const BodyUp up = bodyUp(frames.rotationOnly, {0.0f, 1.0f, 0.0f, 0.0f}, 2.0f);
  CHECK(up.up.y == 1.0f && up.forward.y == 2.0f && up.forward.x == 0.0f);
  const BodySpeeds speeds = bodySpeeds(3.0f, 12.0f, 4.0f, 10.0f, 4.0f);
  CHECK(speeds.total == 13.0f && speeds.perHour == (13.0f * 3600.0f) / 1000.0f && speeds.totalRatio == 3.25f && speeds.carValueRatio == 2.5f);
}

}  // namespace

int main() {
  testCarMotion();
  testSteering();
  testOverRev();
  testPadFeedback();
  testPadSource();
  testCoursePoint();
  testGearbox();
  testEngine();
  testEngineStages();
  testPedalStages();
  testPadStages();
  testPlayerStages();
  testRumbleAndCountdown();
  testCarUpdates();
  testSparkTrigger();
  testPlayerSound();
  testContactStages();
  testContactPasses();
  testRandom();
  testRingAndGap();
  testSteeringTuning();
  testPulse();
  testRevBand();
  testSwerve();
  testDriverInput();
  testLanes();
  testPulseSetup();
  testCatchUp();
  testChase();
  testAvoid();
  testGapPick();
  testLookAhead();
  testDoubleMath();
  testWheelSpin();
  testSteeringAngle();
  std::printf(g_failures ? "%d check(s) failed\n" : "car kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
