#include <optional>

#include "car_io.h"
#include "player_globals.h"
#include "player_second_map.h"
#include "player_sound_map.h"
#include "race_in_flight.h"
#include "sim/player_sound_stage.h"
#include "thunk.h"

namespace kamata::v1 {

// The blocks of the race and the two players' tables share no byte (the tables are two records each, the players' cars are checked when they are asked for).
static_assert(!rangesOverlap(kRaceAddress, kRaceBlockBytes, player_sound::kTableBase, player_sound::kStride * sim::kPlayerSecondRecords) &&
                  !rangesOverlap(kRaceAddress, kRaceBlockBytes, player_second::kTableBase, player_second::kStride * sim::kPlayerSecondRecords) &&
                  !rangesOverlap(player_sound::kTableBase, player_sound::kStride * sim::kPlayerSecondRecords, player_second::kTableBase,
                                 player_second::kStride * sim::kPlayerSecondRecords));

namespace {

constexpr std::uint32_t kSnapshot = 0x216920, kRequestSound = 0x2A0A50, kStartRamp = 0x299418;

// The records of the player's sound in flight, with the car the race's list names once the stage has asked for it. The functions the stage calls
// may write any of them, so each call stores them first and reads them again after it, in place (simstate.md 7.3).
struct PlayerSoundRecords {
  Call& call;
  RaceInFlight race;
  PlayerSoundInFlight record;
  PlayerSecondInFlight second;
  std::optional<CarInFlight> car;

  PlayerSoundRecords(Call& c, std::uint32_t player)
      : call(c), race(c, kRaceAddress), record(c, player_sound::recordOf(player)), second(c, player_second::recordOf(player)) {}

  void flush() {
    race.flush();
    record.flush();
    second.flush();
    if (car) car->flush();
  }
  void reload() {
    race.reload();
    record.reload();
    second.reload();
    if (car) car->reload();
  }
  // The car a ref of the race's list names: its guest address, held read-only beside the other records (a clash of the blocks traps).
  const sim::Car& carOf(std::uint32_t address) {
    if (!car) {
      if (rangesOverlap(address, kCarBlockBytes, kRaceAddress, kRaceBlockBytes) ||
          rangesOverlap(address, kCarBlockBytes, record.address(), player_sound::kStride) ||
          rangesOverlap(address, kCarBlockBytes, second.address(), player_second::kStride))
        call.trap("the player's car and a record of its sound overlap: a stage would see two copies of the same bytes");
      car.emplace(call, address);
    }
    return car->car();
  }
};

class GuestPlayerSoundCallees {
 public:
  explicit GuestPlayerSoundCallees(PlayerSoundRecords& records) : records_(records), call_(records.call) {}

  // 0x216920: the snapshot of the car into the player's sound record (record, player).
  void snapshot(std::uint32_t player) {
    call_.setArgument(0, records_.record.address());
    call_.setArgument(1, player);
    run(kSnapshot);
  }
  // 0x2A0A50: the id with the game's volume and ramp.
  void requestSound(std::int32_t id) {
    call_.setArgument(0, static_cast<std::uint32_t>(id));
    call_.setArgument(1, sim::kRequestVolume);
    call_.setArgument(2, sim::kRequestRamp);
    run(kRequestSound);
  }
  // 0x299418: the original jumps into it, nothing follows.
  void startRamp(std::int32_t ramp, std::int32_t frames) {
    records_.flush();
    call_.setArgument(0, static_cast<std::uint32_t>(ramp));
    call_.setArgument(1, static_cast<std::uint32_t>(frames));
    call_.tailCall(kStartRamp);
  }

 private:
  void run(std::uint32_t address) {
    records_.flush();
    call_.call(address);
    records_.reload();
  }

  PlayerSoundRecords& records_;
  Call& call_;
};

}  // namespace

// sim::stepPlayerSound for the player in a0: the race record (race_in_flight.h), the player's sound record (player_sound_map.h) and second record
// (player_second_map.h) and the player's car, which the race's list names. The floats are player_globals.h's. The calls are the registry's (the snapshot of the car, the
// requests of sounds and, last, a jump into the ramp).
void thunk_216cc8(Call& call) {
  const std::uint32_t player = call.argument(0);
  if (sim::kPlayerSecondRecords <= player) {
    call.trap("the player is beyond the race's list of players (the original indexes past it)");
    return;
  }
  PlayerSoundRecords records(call, player);
  const sim::PlayerSoundConstants constants = globals::playerSoundConstants(call);
  GuestPlayerSoundCallees callees(records);
  const sim::PlayerSoundOutcome outcome =
      sim::stepPlayerSound(records.race.record(), player, records.record.record(), records.second.record(), constants, globals::nodeCount(call),
                           [&records](std::uint32_t ref) -> const sim::Car& { return records.carOf(ref); }, callees);
  records.flush();
  if (outcome == sim::PlayerSoundOutcome::PlayerOutsideList) call.trap("the player is beyond the race's list of players");
  if (outcome == sim::PlayerSoundOutcome::CourseHasNoNodes) call.trap("break 7: the course has no nodes");
}

}  // namespace kamata::v1
