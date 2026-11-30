#pragma once
// 0x216920 and 0x217420 over the player's record (player_sound_record.h): a car copied into the record, and the excursion mark of a computer-driven car on
// top of it. The arithmetic is car_snapshot.h and excursion.h. The cars are read and never written, so the stages take them as `const Car&`.
#include <cstdint>
#include <iterator>
#include <optional>

#include "sim/car_record.h"
#include "sim/car_snapshot.h"
#include "sim/excursion.h"
#include "sim/player_sound_record.h"
#include "sim/race_record.h"

namespace kamata::sim {

// 0x216920. `levelThreshold` is the float of the data section the level is compared with.
inline void stepCarSnapshot(const Car& car, PlayerSoundRecord& record, float levelThreshold) {
  CarSnapshotInputs in{};
  in.level = car.clutch;
  in.levelThreshold = levelThreshold;
  in.scalar = car.revs;
  in.first = car.carPosition;
  in.second = car.angles;
  in.third = car.velocity;
  in.speed = car.speed;
  in.node = static_cast<std::uint16_t>(car.node);
  in.other = static_cast<std::uint16_t>(car.previousNode);
  const CarSnapshot out = makeCarSnapshot(in);
  record.engineSet = out.aboveThreshold ? 1 : 0;
  record.level = out.level;
  record.revs = out.scalar;
  record.position = out.first;
  record.angles = out.second;
  record.velocity = out.third;
  record.speed = out.speed;
  record.node = out.node;
  record.previousNode = out.other;
}

// The refs 0x216920 reads: the entry `index` of the race's list of cars. The original indexes past the list for an index beyond it; ours: nothing, and the caller
// says so.
inline std::optional<std::uint32_t> snapshotRef(const Race& race, std::uint32_t index) {
  if (index >= std::size(race.allCars)) return std::nullopt;
  return race.allCars[index];
}

// The floats and the constants of the excursion mark (the data section's).

// 0x217420: the snapshot of `listed` (the car the race's list names at the player's index plus the number of human players), then the strength byte and
// the excursion mark of `player` (the car of the computer's list). They are the same car in the game; the stage does not care.
inline void stepExcursionMark(const Car& listed, const Car& player, PlayerSoundRecord& record, const ExcursionMarkSetup& setup) {
  stepCarSnapshot(listed, record, setup.levelThreshold);
  if (player.dumpStrength != 0) record.mark = static_cast<std::uint8_t>(player.dumpStrength);
  const ExcursionMark mark = markExcursion(player.excursionValue, player.excursionFlag != 0, setup.mark);
  record.kind = mark.kind;
  if (mark.kind == 0) return;
  record.bodyVolume = mark.amount;
  record.bodyPitch = mark.extent;
}

// The refs 0x217420 reads for the computer-driven car `player`: its entry in the list of all cars (after the human players) and in the list of computers.
// The original indexes past the lists for a player beyond them; ours: nothing, and the caller says so.
struct ExcursionRefs {
  std::uint32_t listed, computer;
};
inline std::optional<ExcursionRefs> excursionRefs(const Race& race, std::uint32_t player) {
  if (race.playerCount < 0 || player >= std::size(race.computerList)) return std::nullopt;
  const std::optional<std::uint32_t> listed = snapshotRef(race, player + static_cast<std::uint32_t>(race.playerCount));
  if (!listed) return std::nullopt;
  return ExcursionRefs{*listed, race.computerList[player]};
}

}  // namespace kamata::sim
