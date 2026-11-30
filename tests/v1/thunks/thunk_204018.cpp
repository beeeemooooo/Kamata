#include "car_io.h"
#include "pad_globals.h"
#include "pad_map.h"
#include "race_in_flight.h"
#include "sim/countdown_stage.h"
#include "sim/rumble_stage.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {

constexpr std::uint32_t kCountdownEntry = 0x204170;

// The functions of the tree the countdown calls, as the registry runs them (simstate.md 7.3): the car and the race are stored before the call and
// read again after it, in place, because the function may have written either.
class GuestCountdownCallees {
 public:
  GuestCountdownCallees(Call& call, CarInFlight& car, RaceInFlight& race) : call_(call), car_(car), race_(race) {}

  // 0x255E68: the table index (the car's pad word) and the value stored.
  void setRecordWord(std::uint32_t index, std::uint32_t value) {
    call_.setArgument(0, index);
    call_.setArgument(1, value);
    run(0x255E68);
  }
  // 0x2A0A50: the sound, with the game's constants 0xFFFF and 0 for the other two arguments.
  void requestSound(std::int32_t sound) {
    call_.setArgument(0, static_cast<std::uint32_t>(sound));
    call_.setArgument(1, 0xFFFF);
    call_.setArgument(2, 0);
    run(0x2A0A50);
  }

 private:
  void run(std::uint32_t address) {
    car_.flush();
    race_.flush();
    call_.call(address);
    car_.reload();
    race_.reload();
  }

  Call& call_;
  CarInFlight& car_;
  RaceInFlight& race_;
};

// The second entry, 0x204170, sim::stepCarCountdown on the car in a0 and the race record (race_in_flight.h). The slot is the car's variant
// (+0x1B4) in the run of the two players' counts and the beep flag.
void countdown(Call& call) {
  const std::uint32_t carAddress = call.argument(0);
  CarInFlight car(call, carAddress);
  RaceInFlight race(call, kRaceAddress);
  if (rangesOverlap(carAddress, kCarBlockBytes, kRaceAddress, kRaceBlockBytes)) call.trap("the car and the race record overlap: a stage would see two copies of the same bytes");
  GuestCountdownCallees callees(call, car, race);
  if (sim::stepCarCountdown(car.car(), car.body(), race.record(), callees) == sim::CountdownOutcome::SlotOutsideRace) {
    call.trap("countdown: the car's variant is beyond the run of the race's countdown slots (the original indexes past them)");
    return;
  }
  race.flush();
}

// The first entry, sim::stepCarRumble on the car in a0 and the pad record of the player in a1 (pad_map.h). The mode, the input mode and the silence
// word are the race record's (read as plain words, not as the record, and before the gate: the original reads none of them while the rumble is
// inactive, which only widens the access census); the three limits are the floats at gp - 0x7D24, gp - 0x7D20 and gp - 0x7D1C.
void rumble(Call& call) {
  const std::uint32_t carAddress = call.argument(0), player = call.argument(1);
  CarInFlight car(call, carAddress);
  PadInFlight pad = padOf(call, player, carAddress);
  const auto word = [&](std::uint32_t offsetInRace) { return call.readU32(kRaceAddress + offsetInRace); };
  const sim::RumbleGate gate{static_cast<std::int32_t>(word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, gameMode))),
                             static_cast<std::int32_t>(word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, inputMode))),
                             word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, silence))};
  sim::stepCarRumble(car.car(), pad.record(), globals::rumbleLimits(call), gate);
  pad.flush();
}

}  // namespace

// One function, entered at 0x204018 (the player's car and index) or at 0x204170 (the car only).
void thunk_204018(Call& call) {
  if (call.entry() == kCountdownEntry) countdown(call);
  else rumble(call);
}

}  // namespace kamata::v1
