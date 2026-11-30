#pragma once
// The loader's `SimData` for the race a snapshot holds (K2 gate, docs/K2_PLAN.md section 2, check 2): the words of the hub the snapshot's menu wrote choose the
// race (`selectionOf`), `load::loadRaceData` makes the data from the disc, and the two tables the disc's files do not hold (the sound's entries and ranges,
// docs/formats/EXECUTABLE.md 4, decisions D36 and K4) are taken from the snapshot's `SimData` by agreement until the sound design makes them.
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"
#include "load/disc_game.h"
#include "load/race_data_load.h"
#include "load/race_selection.h"
#include "sim/race_mode_rules.h"
#include "sim/sim_data.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kSnapshotHub = 0x1DBFCE0, kSnapshotPlayerCount = kSnapshotHub + 0xAC, kSnapshotPlayerMenu = kSnapshotHub + 0xC0,
                               kSnapshotPlayerMenuStride = 0x70;

inline std::uint32_t snapshotWord(std::span<const std::uint8_t> ram, std::uint32_t address) {
  return std::uint32_t{ram[address]} | std::uint32_t{ram[address + 1]} << 8 | std::uint32_t{ram[address + 2]} << 16 | std::uint32_t{ram[address + 3]} << 24;
}

// The menu's own words (the save record's halfwords that pick the rank table's entry: load::RaceSelection::menuClass and menuRound), 0x1E2D14A and 0x1E2D14E.
inline constexpr std::uint32_t kMenuClassAddress = 0x1E2D14A, kMenuRoundAddress = 0x1E2D14E;

inline std::int32_t snapshotHalf(std::span<const std::uint8_t> ram, std::uint32_t address) { return static_cast<std::int16_t>(ram[address] | ram[address + 1] << 8); }

// The hub's words that choose the race, read from the snapshot's memory.
inline load::RaceSelection selectionOf(std::span<const std::uint8_t> ram) {
  load::RaceSelection s;
  const auto hub = [&](std::uint32_t at) { return static_cast<std::int32_t>(snapshotWord(ram, kSnapshotHub + at)); };
  s.mode = sim::checkedRaceMode(hub(0));
  s.difficulty = hub(8);
  s.classWord = hub(0xC);
  s.reverse = hub(0x10) != 0;
  s.group = hub(0x18);
  s.courseSub = hub(0x1C);
  s.carCount = hub(0x34);
  s.playerCount = static_cast<std::int32_t>(snapshotWord(ram, kSnapshotPlayerCount));
  s.computerCars = hub(0xB0);
  s.menuClass = snapshotHalf(ram, kMenuClassAddress);
  s.menuRound = snapshotHalf(ram, kMenuRoundAddress);
  for (std::uint32_t p = 0; p < sim::kPlayerSpecCount; ++p) {
    const std::uint32_t menu = kSnapshotPlayerMenu + p * kSnapshotPlayerMenuStride;
    const auto word = [&](std::uint32_t at) { return static_cast<std::int32_t>(snapshotWord(ram, menu + at)); };
    s.players[p] = {word(0), word(4), word(0x10), word(0x14), word(0x18), word(0x1C), word(8)};
    for (std::size_t i = 0; i < 4; ++i) {
      for (std::size_t c = 0; c < 3; ++c) s.players[p].ownColours[i][c] = word(0x30 + 16 * i + 4 * c);
    }
  }
  return s;
}

// The disc the environment names (KAMATA_DISC_FOLDER, else KAMATA_DISC_CHD); empty when neither is set.
inline std::string discFromEnvironment() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  return folder && *folder ? folder : (chd && *chd ? chd : "");
}

// The user's game, opened once (load::DiscGame), for the lockstep and the free runs: the loader's `SimData` with the sound tables taken from the snapshot.
class DiscGame {
 public:
  static core::Outcome<std::unique_ptr<DiscGame>> open(const std::filesystem::path& disc) {
    auto game = load::DiscGame::open(disc);
    if (!game.ok()) return core::Outcome<std::unique_ptr<DiscGame>>::failure(game.error);
    return core::Outcome<std::unique_ptr<DiscGame>>::success(std::unique_ptr<DiscGame>(new DiscGame(std::move(game.value))));
  }

  // The loader's `SimData` for the race `selection` names, with the pad driver's tables and no table of sounds (the run with no sound: SoundData::hasTable).
  core::Outcome<std::unique_ptr<sim::SimData>> raceData(const load::RaceSelection& selection) {
    auto race = game_->raceData(selection);
    if (!race.ok()) return core::Outcome<std::unique_ptr<sim::SimData>>::failure(race.error);
    return core::Outcome<std::unique_ptr<sim::SimData>>::success(std::move(race.value.data));
  }

  // What a viewed run reads beside the data (`sim::stepViewedRaceTick`): the camera's constants and the course's draw data.
  core::Outcome<sim::ViewData> viewData(const load::RaceSelection& selection) { return game_->viewData(selection); }

  // The same, its sound tables taken from `snapshot` (see the file's comment), or, when `sound` is given, made by the sound loader (K4 Q2) for that load.
  core::Outcome<std::unique_ptr<sim::SimData>> raceData(const load::RaceSelection& selection, const sim::SimData& snapshot, const load::SoundLoadRequest* sound = nullptr) {
    auto race = game_->raceData(selection);
    if (!race.ok()) return core::Outcome<std::unique_ptr<sim::SimData>>::failure(race.error);
    if (sound != nullptr) {
      auto made = game_->soundData(*sound);
      if (!made.ok()) return core::Outcome<std::unique_ptr<sim::SimData>>::failure("the sound tables: " + made.error);
      race.value.data->sound = std::move(made.value);
    } else {
      race.value.data->sound.enabled = snapshot.sound.enabled;
      race.value.data->sound.entries = snapshot.sound.entries;
      race.value.data->sound.ranges = snapshot.sound.ranges;
    }
    return core::Outcome<std::unique_ptr<sim::SimData>>::success(std::move(race.value.data));
  }

 private:
  explicit DiscGame(std::unique_ptr<load::DiscGame> game) : game_(std::move(game)) {}

  std::unique_ptr<load::DiscGame> game_;
};

}  // namespace kamata::v1
