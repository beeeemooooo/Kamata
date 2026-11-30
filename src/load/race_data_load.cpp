#include "load/race_data_load.h"

#include <vector>
#include <optional>
#include <string>

#include "assets/course_pack.h"
#include "load/car_body_load.h"
#include "load/car_model_load.h"
#include "load/course_load.h"
#include "load/data_tables_load.h"
#include "load/game_constants_load.h"
#include "load/intro_path_load.h"
#include "load/race_rules_load.h"
#include "load/race_tables_load.h"
#include "load/specification_load.h"

namespace kamata::load {
namespace {

using Bytes = std::vector<std::uint8_t>;

// The unpacked entry `number`, named by what it is for in a failure.
core::Outcome<Bytes> readNamed(const EntryReader& readEntry, std::uint32_t number, const std::string& what) {
  auto entry = readEntry(number);
  if (!entry.ok()) return core::Outcome<Bytes>::failure(what + " (entry " + std::to_string(number) + "): " + entry.error);
  return entry;
}

core::Status named(const std::string& part, const std::string& error) { return core::failed(part + ": " + error); }

// What the executable's file holds: the constants, the arctangent and the pan weights.
core::Status loadExecutableTables(const assets::ExecutableImage& image, const assets::LoaderRelease& row, sim::SimData& data) {
  auto constants = loadGameConstants(image, row);
  if (!constants.ok()) return named("constants", constants.error);
  data.constants = constants.value;
  auto atan = loadAtanTable(image);
  if (!atan.ok()) return named("the arctangent table", atan.error);
  data.atanTable = std::move(atan.value);
  const auto pan = loadPanWeights(image);
  if (!pan.ok()) return named("the pan weights", pan.error);
  data.sound.pan = pan.value;
  return core::done();
}

// The class table of the mode (its fifteen specifications and class count) and the tables the mode hangs on it (line-up limits, time limit). `classTable`
// is left empty for a mode that has none.
core::Status loadClassTables(const assets::ExecutableImage& image, const assets::EntryNumbers& entries, const RaceSelection& selection, const EntryReader& readEntry, Bytes& classTable, sim::SimData& data) {
  const auto number = classTableEntry(image, {selection.mode, selection.difficulty, selection.classWord, selection.group});
  if (!number.ok()) return named("the class table's entry", number.error);
  if (number.value) {
    auto table = readNamed(readEntry, *number.value, "the class table");
    if (!table.ok()) return core::failed(table.error);
    classTable = std::move(table.value);
    const auto classes = loadClassSpecifications(classTable);
    // (entry 143, the Grand Prix's MAXIMUM class on course group 4 at difficulty 1, holds malformed records from 11 on, which a computer car of the race reads: refused, register D1981)
    if (!classes.ok()) return named("the class table (archive entry " + std::to_string(*number.value) + ")", classes.error);
    for (std::size_t c = 0; c < classes.value.size(); ++c) placeSpecification(data, c, classes.value[c]);
    const auto count = classCountOf(classTable);
    if (!count.ok()) return named("the class table", count.error);
    data.classCount = count.value;
  }
  if (const auto at = lineUpEntry(entries, selection.mode, selection.difficulty)) {
    const auto entry = readNamed(readEntry, *at, "the line-up table");
    if (!entry.ok()) return core::failed(entry.error);
    const auto limits = loadLineUp(entry.value);
    if (!limits.ok()) return named("the line-up table", limits.error);
    data.lineUp = limits.value;
  }
  if (const auto place = timeLimitPlace(entries, selection.mode, selection.classWord, selection.difficulty, selection.group)) {
    const auto entry = readNamed(readEntry, place->entry, "the time limits");
    if (!entry.ok()) return core::failed(entry.error);
    const auto minutes = loadTimeLimit(entry.value, *place);
    if (!minutes.ok()) return named("the time limit", minutes.error);
    data.timeLimitMinutes = minutes.value;
    const auto extensions = loadTimeExtensions(entry.value, *place);
    if (!extensions.ok()) return named("the time extensions", extensions.error);
    data.rules.timeExtensions = extensions.value;
  }
  return core::done();
}

core::Status loadPlayerSpecifications(const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  for (std::int32_t p = 0; p < selection.playerCount; ++p) {
    const PlayerMenu& menu = selection.players[static_cast<std::size_t>(p)];
    const auto number = playerSpecEntry(image, {menu.carClass, menu.variant});
    if (!number.ok()) return named("player " + std::to_string(p), number.error);
    const auto entry = readNamed(readEntry, number.value, "the specification of player " + std::to_string(p));
    if (!entry.ok()) return core::failed(entry.error);
    const auto specification = loadPlayerSpecification(entry.value);
    if (!specification.ok()) return named("player " + std::to_string(p), specification.error);
    placeSpecification(data, sim::kClassSpecCount + static_cast<std::size_t>(p), specification.value);
  }
  return core::done();
}

// The model blocks of the cars: one for each model in the race, read once.
core::Status loadCarModels(const assets::GeometryRelease& cars, const GridEntries& entries, std::int32_t carCount, const EntryReader& readEntry, sim::SimData& data) {
  std::vector<std::optional<sim::CarModel>> byModel(cars.carModels);  // by model number
  for (std::int32_t n = 0; n < carCount; ++n) {
    const std::int32_t model = entries[static_cast<std::size_t>(n)].model;
    if (model < 0 || model >= cars.carModels) return core::failed("car " + std::to_string(n) + " has the model " + std::to_string(model) + ", the disc has " + std::to_string(cars.carModels));
    std::optional<sim::CarModel>& known = byModel[static_cast<std::size_t>(model)];
    if (!known) {
      const auto body = readNamed(readEntry, bodyEntryOf(cars, model), "the body of model " + std::to_string(model));
      if (!body.ok()) return core::failed(body.error);
      const auto measures = loadCarModel(body.value);
      if (!measures.ok()) return named("model " + std::to_string(model), measures.error);
      known = measures.value;
    }
    data.carModels[static_cast<std::size_t>(n)] = *known;
    data.carModelNumbers[static_cast<std::size_t>(n)] = static_cast<std::uint8_t>(model);   // `model` is below the disc's model count (checked above)
  }
  return core::done();
}

// The course pack of the group and the course the direction makes of it.
core::Status loadCourseAndStart(const assets::ExecutableImage& image, const assets::EntryNumbers& entries, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  const auto group = static_cast<std::uint32_t>(selection.group);
  const auto bytes = readNamed(readEntry, entries.coursePackFirst + group, "the course pack");
  if (!bytes.ok()) return core::failed(bytes.error);
  const auto pack = assets::parseCoursePack(bytes.value, group);
  if (!pack.ok()) return named("the course pack", pack.error);
  auto course = loadCourse(pack.value, {group, selection.reverse}, image);
  if (!course.ok()) return named("the course", course.error);
  data.course = std::move(course.value.course);
  data.startGrid = course.value.startGrid;
  auto rules = loadRulesData(pack.value, selection, image);
  if (!rules.ok()) return named("the rules' data", rules.error);
  auto extensions = std::move(data.rules.timeExtensions);   // the time limits' loader made them (the course pack's rules data holds the zones, not the table)
  data.rules = std::move(rules.value);
  data.rules.timeExtensions = std::move(extensions);
  return core::done();
}

// How long the race-start flyover is: the end frame of the last shot of the camera path the race plays (docs/formats/CAMERA_PATH.md 1 and 2; the game's clock ends the flyover by it).
core::Status loadIntroLength(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry, sim::SimData& data) {
  const auto file = readRaceCameraPath(release, image, selection, readEntry);
  if (!file.ok()) return core::failed(file.error);
  const auto path = loadIntroPath(file.value);
  if (!path.ok()) return named("the camera path", path.error);
  data.introLength = path.value.shots.back().endFrame;
  return core::done();
}

}  // namespace

core::Outcome<LoadedRace> loadRaceData(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry) {
  using Result = core::Outcome<LoadedRace>;
  if (const core::Status status = validateSelection(selection); !status.ok()) return Result::failure(status.error);

  LoadedRace race;
  race.data = std::make_unique<sim::SimData>();
  sim::SimData& data = *race.data;
  Bytes classTable;
  const auto fail = [](const core::Status& status) { return Result::failure(status.error); };
  if (const auto status = loadExecutableTables(image, release.loader, data); !status.ok()) return fail(status);
  if (const auto status = loadClassTables(image, release.entries, selection, readEntry, classTable, data); !status.ok()) return fail(status);
  if (const auto status = loadPlayerSpecifications(image, selection, readEntry, data); !status.ok()) return fail(status);
  const auto entries = gridEntries(selection, classTable);
  if (!entries.ok()) return Result::failure("the grid: " + entries.error);
  race.entries = entries.value;
  if (const auto status = loadCarModels(release.geometry, race.entries, selection.carCount, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadCourseAndStart(image, release.entries, selection, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadIntroLength(release, image, selection, readEntry, data); !status.ok()) return fail(status);
  if (const auto status = loadCarBodies(selection, race.entries, data); !status.ok()) return Result::failure("the cars' bodies: " + status.error);
  return Result::success(std::move(race));
}

}  // namespace kamata::load
