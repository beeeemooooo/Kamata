#pragma once
// The cars and the race that the stages over the player's record (player_snapshot_stage.h) read, in guest memory: the race record, the player's record
// (player_sound_map.h) and the cars the stage is given, held in one call without sharing a byte (simstate.md 7.5). The cars are read and never stored.
#include "car_map.h"
#include "player_sound_map.h"
#include "race_in_flight.h"

namespace kamata::v1 {

namespace player_snapshot {
inline constexpr std::uint32_t kLevelThresholdFromGp = 0x79C0;  // the float the snapshot's level is compared with
inline constexpr std::uint32_t kExcursionLimitFromGp = 0x79AC, kExcursionFloorFromGp = 0x79A8, kExcursionScaleFromGp = 0x79A4;  // 0x217420's constants
}  // namespace player_snapshot

class PlayerSnapshotCalls {
 public:
  PlayerSnapshotCalls(Call& call, std::uint32_t recordAddress) : race_(call), record_(call, recordAddress) { race_.guard().add(recordAddress, kPlayerSoundMap); }

  bool ok() const { return race_.ok(); }
  const sim::Race& race() { return race_.race(); }
  sim::PlayerSoundRecord& record() { return record_.record(); }
  // The car a ref of the lists names (a guest address); two refs to one car give one object.
  const sim::Car& carAt(std::uint32_t ref) { return race_.carAt(ref); }
  void flush() { record_.flush(); }

 private:
  RaceCarsInFlight<sim::Car, kCarMap> race_;
  PlayerSoundInFlight record_;
};

}  // namespace kamata::v1
