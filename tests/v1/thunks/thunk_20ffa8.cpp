#include "car_io.h"
#include "denormal_count.h"
#include "pad_controls_record.h"
#include "sim/steering_rate_stage.h"
#include "steering_rate_globals.h"
#include "write_changed.h"

namespace kamata::v1 {

namespace {

// The head (0x20FFA8, the player in a0): the pad word, the extra bytes and the live pad word of the player, the signals of scheme 2 in the
// pad record and the throttle flags (pad_controls_record.h). The flags of the two players are two halfwords apart, so the arrays of
// player 0 and 1 are the only ones the original has room for: it runs for the two players of the race.
void padControls(Call& call) {
  const std::uint32_t player = call.argument(0);
  if (player >= 2) {
    call.trap("the pad of a third player: the throttle flags overlap the sorted list of cars");
    return;
  }
  const std::uint32_t gp = call.globalPointer();
  const std::uint32_t word = gp - 0x5930 + 2 * player;
  const std::uint32_t extras = gp - 0x5918 + 2 * player;
  const std::uint32_t live = gp - 0x5914 + 2 * player;
  const std::uint32_t held = kThrottleHeld + 2 * player;
  const std::uint32_t pressed = kThrottlePressed + 2 * player;
  PadInFlight pad(call, pad::recordOf(player));
  const sim::PadStep step = sim::stepPad(padDeviceOf(pad.record()), readPadSetup(call, player), PadTables{call}, call.readU32(kPadsHeld) != 0,
                                         static_cast<std::int16_t>(call.readU16(held)));
  call.writeU16(word, static_cast<std::uint16_t>(step.controls.word));
  call.writeU8(extras, step.controls.extras[0]);
  call.writeU8(extras + 1, step.controls.extras[1]);
  if (step.publish) call.writeU16(live, static_cast<std::uint16_t>(step.controls.word));
  if (step.controls.throttleSignal) pad.record().throttleSignal = *step.controls.throttleSignal;
  if (step.controls.brakeSignal) pad.record().brakeSignal = *step.controls.brakeSignal;
  pad.flush();
  call.writeU16(pressed, static_cast<std::uint16_t>(step.pedal.pressed));
  call.writeU16(held, static_cast<std::uint16_t>(step.pedal.held));
}

constexpr std::uint32_t kAimAtNode = 0x211060;

// Mode 0 (entry 0x210860, the car in a0): sim::stepCarFollowRates. The products the original forms are counted when they are denormal (arithmetic 3.6):
// the lockstep allows the bytes they change.
void followRates(Call& call) {
  const std::uint32_t address = call.argument(0);
  CarInFlight f(call, address);
  const sim::RateFollowOutputs out = sim::stepCarFollowRates(f.car(), globals::timeStep(call), globals::steeringRateConstants(call),
                                                             [&] { return globals::steeringTimeConstant(call, address); });
  countDenormal(out.angleProduct);
  countDenormal(out.targetProduct);
  f.flush();
}

// Mode 1 (entry 0x210958, the car in a0): sim::stepCarDriveRates, with the aim at the car's node (0x211060, called through the registry between the two
// halves: the car is stored first and read again after it).
void driveRates(Call& call) {
  const std::uint32_t address = call.argument(0);
  CarInFlight f(call, address);
  sim::stepCarDriveRates(
      f.car(), globals::timeStep(call), globals::steeringRateConstants(call), [&] { return globals::steeringTimeConstant(call, address); },
      [&] { return globals::steeringRateTuning(call, address); },
      [&](std::int32_t nodes) {
        f.flush();
        call.setArgument(0, address);
        call.setArgument(1, static_cast<std::uint32_t>(nodes));
        call.call(kAimAtNode);
        f.reload();
        return call.floatRegister(0);
      });
  f.flush();
}

}  // namespace

// The three functions held in this one (the generated function switches on the entry): the pad head, mode 0 and mode 1 of the steering
// (the entries 0x210860 and 0x210958 that 0x210F08 jumps into). A body at 0x210E18 behind them is called by nothing (verified in the
// generated sources) and is not ported.
void thunk_20ffa8(Call& call) {
  switch (call.entry()) {
    case 0x20FFA8: padControls(call); break;
    case 0x210860: followRates(call); break;
    case 0x210958: driveRates(call); break;
    default: call.trap("an entry of 0x20FFA8 that is not one of its three functions"); break;
  }
}

}  // namespace kamata::v1
