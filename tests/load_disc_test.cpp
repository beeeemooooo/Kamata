// The loader over the user's own disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD): every course group in both directions makes a course the stages can walk,
// the direction picks its half of the pack, and only group 2 is shifted. Exit 77 (skipped, never passed) without a disc.
//
//   kamata_load_disc_tests
#include <cstdint>
#include <cstdio>
#include <tuple>
#include <cstdlib>
#include <string>

#include "assets/course_pack.h"
#include "assets/game_files.h"
#include "core/float_bits.h"
#include "load/course_load.h"
#include "assets/executable_image.h"
#include "load/race_data_load.h"
#include "check.h"

int g_failures = 0;

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;

constexpr int kExitSkip = 77;

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }

  std::size_t loaded = 0;
  for (std::uint32_t group = 0; group < assets::kCourseGroups; ++group) {
    const auto entry = game.value->archive().readUnpacked(game.value->release().entries.coursePackFirst + group);
    const auto pack = entry.ok() ? assets::parseCoursePack(entry.value, group) : kamata::core::Outcome<assets::CoursePack>::failure(entry.error);
    if (!pack.ok()) {
      std::printf("ERROR: group %u: %s\n", group, pack.error.c_str());
      return 2;
    }
    for (const bool other : {false, true}) {
      const auto made = load::loadCourse(pack.value, {group, other}, image.value);
      if (!made.ok()) {
        std::printf("FAIL group %u direction %d: %s\n", group, other ? 1 : 0, made.error.c_str());
        ++g_failures;
        continue;
      }
      ++loaded;
      const auto& course = made.value.course;
      const std::size_t half = other ? 1 : 0;
      CHECK(course.nodes.size() == pack.value.nodeCount() && course.lanes.size() == pack.value.nodeCount() && course.flags.size() == pack.value.nodeCount());
      CHECK(course.lanes[0].center == pack.value.lanes[half][0].center && course.lanes.back().right == pack.value.lanes[half].back().right);
      CHECK(made.value.startGrid.slots[0].x == pack.value.startGrids[half].slots[0].x);
      std::int64_t ring = 0;
      for (const auto& segment : pack.value.segments) ring += segment.lengthWord;
      CHECK(course.ring == ring);
      // Only group 2 is lowered, at the three nodes: the other nodes are the disc's.
      if (pack.value.nodeCount() > 149) CHECK((course.nodes[149].point.y != pack.value.nodes[149].point[1]) == (group == 2));
      CHECK(course.nodes[0].point.y == pack.value.nodes[0].point[1]);
    }
  }
  CHECK(loaded == 14);

  // The tables of the modes the recordings do not run: the line-up limits of modes 1 and 5, the time limits of mode 0 (with the word at hub +0xC equal to 2) and
  // of mode 4, each for the choices the disc's entries hold (three), with computer cars of the class table.
  const load::EntryReader readEntry = load::archiveEntryReader(*game.value);
  std::size_t races = 0;
  for (std::int32_t choice = 0; choice < 3; ++choice) {
    for (const kamata::core::RaceMode mode : {kamata::core::RaceMode::Duel, kamata::core::RaceMode::PacMan}) {
      const auto race = load::loadRaceData(game.value->release(), image.value, {.mode = mode, .difficulty = choice, .carCount = mode == kamata::core::RaceMode::Duel ? 2 : 5, .playerCount = 1, .computerCars = mode == kamata::core::RaceMode::Duel ? 1 : 4}, readEntry);
      CHECK(race.ok());
      if (!race.ok()) {
        std::printf("FAIL mode %d choice %d: %s\n", kamata::core::word(mode), choice, race.error.c_str());
        continue;
      }
      ++races;
      CHECK(race.value.data->classCount > 0);
      bool any = false;
      for (const auto& limits : race.value.data->lineUp) any = any || limits.leading != 0 || limits.trailing != 0;
      CHECK(any);
    }
    for (std::int32_t group = 0; group < 6; ++group) {
      const auto race = load::loadRaceData(game.value->release(), image.value, {.mode = kamata::core::RaceMode::GrandPrix, .difficulty = choice, .classWord = 2, .group = group, .carCount = 14, .playerCount = 1, .computerCars = 13}, readEntry);
      CHECK(race.ok());
      if (!race.ok()) {
        std::printf("FAIL mode 0 choice %d group %d: %s\n", choice, group, race.error.c_str());
        continue;
      }
      ++races;
      CHECK(race.value.data->timeLimitMinutes > 0);
      std::printf("time limit: choice %d group %d: %u minutes\n", choice, group, race.value.data->timeLimitMinutes);
    }
  }
  CHECK(races == 3 * (2 + 6));

  // The rank table's entries the menu's class and round pick (the table at 0x3054B8, in words: class 0 reads 4 3 2 1, class 2 reads 1 1 1 1): the finish's voice limit and the first-lap sign's rank.
  for (const auto& [menuClass, menuRound, limit] : {std::tuple{0, 0, 4}, {0, 2, 2}, {0, 3, 1}, {2, 0, 1}, {5, 3, 1}}) {
    const load::RaceSelection selection{.carCount = 14, .playerCount = 1, .computerCars = 13, .menuClass = menuClass, .menuRound = menuRound};
    const auto race = load::loadRaceData(game.value->release(), image.value, selection, readEntry);
    CHECK(race.ok() && race.value.data->rules.finishRankLimit == limit);
  }
  CHECK(!load::loadRaceData(game.value->release(), image.value, {.carCount = 14, .playerCount = 1, .computerCars = 13, .menuClass = 6}, readEntry).ok());
  if (g_failures == 0) std::printf("load disc tests passed: %zu courses (7 groups, both directions)\n", loaded);
  return g_failures == 0 ? 0 : 1;
}
