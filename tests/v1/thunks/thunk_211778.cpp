#include "car_io.h"
#include "driver_globals.h"
#include "pad_slot_record.h"
#include "sim/player_step_stage.h"

namespace kamata::v1 {

namespace {

constexpr std::uint32_t kPadVibrationSuppressed = 0x1DC0BD8;
// The callees, by the ledger's roles.
constexpr std::uint32_t kPadSource = 0x2160A0, kAutopilot = 0x211388, kOverRev = 0x211500, kPadFeedback = 0x2115E0;
constexpr std::uint32_t kEngine = 0x2133E8, kGearbox = 0x212F38, kInputRamp = 0x211178, kBrakeForce = 0x211268;
constexpr std::uint32_t kForceLimit = 0x210E70, kSteering = 0x210F08;

// The functions of the step, through the registry: the pad input is the player's, the others are converted functions over the same car (the adapter
// stores what the stage has changed, calls, and reads the car again: simstate 7.3). The pad word the later ones read is the one the player's pad slot
// names, read again before each call that takes it, as the original does.
class PlayerStepCallees {
 public:
  PlayerStepCallees(Call& call, CarInFlight& car, std::uint32_t carAddress, std::uint32_t player) : call_(call), car_(car), address_(carAddress), player_(player) {}

  void autopilot(std::uint32_t player) { run(kAutopilot, {player}); }
  void padSource(std::uint32_t player) { run(kPadSource, {player}); }
  void clearPad(std::uint32_t player) {
    car_.flush();
    call_.writeU16(call_.readU32(padSlotAddress(player)), 0);
    car_.reload();
  }
  void overRev() { run(kOverRev, {address_}); }
  void engine() { run(kEngine, {address_}); }
  void gearbox() { run(kGearbox, {address_, padWord()}); }
  void throttle() { run(kInputRamp, {address_, padWord()}); }
  void brakeForce() { run(kBrakeForce, {address_, padWord()}); }
  void forceLimit() { run(kForceLimit, {address_}); }
  void steering() { run(kSteering, {address_, padWord()}); }
  // A jump in the original: nothing is read after it.
  void padFeedback(std::uint32_t player) {
    car_.flush();
    call_.setArgument(0, address_);
    call_.setArgument(1, player);
    call_.tailCall(kPadFeedback);
  }

 private:
  std::uint32_t padWord() { return call_.readU32(padSlotAddress(player_)); }
  void run(std::uint32_t function, std::initializer_list<std::uint32_t> arguments) {
    car_.flush();
    call_.callWith(function, arguments);
    car_.reload();
  }

  Call& call_;
  CarInFlight& car_;
  std::uint32_t address_;
  std::uint32_t player_;
};

}  // namespace

// sim::stepCarAndPlayer for the car in a0 and its player in a1 (the field map: car_map.h): the pad input is chosen (the pad source below the autopilot's
// game mode, the autopilot from it), the pad word is cleared in a game mode of zero or less, then the car's functions run in order and the pad feedback
// follows when the mode and the suppression flag say (a jump into 0x2115E0). The callees run through the registry; the pad pointer is read again
// before each call that takes it, as the original does. Values the original keeps in registers are not kept.
void thunk_211778(Call& call) {
  const std::uint32_t player = call.argument(1);
  CarInFlight car(call, call.argument(0));
  PlayerStepCallees callees(call, car, call.argument(0), player);
  sim::stepCarAndPlayer(car.car(), player, {call.readS32(world::kMode), call.readU32(kPadVibrationSuppressed) != 0}, callees);
  if (!call.tailCalled()) car.flush();
}

}  // namespace kamata::v1
