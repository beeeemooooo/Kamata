#include "load/grid_order.h"

#include <string>

#include "core/byte_io.h"
#include "core/race_mode.h"

namespace kamata::load {
namespace {

// The record of the class table that a computer car's entry is made from: 0x114 bytes a record, and the words the entry takes at these offsets from its start.
// (The class table's record holds the colour at +0x100 and the number at +0x104: the reverse of the entry's order.)
constexpr std::size_t kRecordBytes = 0x114, kModelInRecord = 0xF4, kBodyVariantInRecord = 0xF8, kPartSetInRecord = 0xFC, kColourInRecord = 0x100, kNumberInRecord = 0x104;

constexpr std::int32_t kFirstLaterClass = 6;        // from this menu class on a class is a later model (0x21ACE0)
constexpr std::int32_t kLastMenuClass = 0x7F;       // a menu has far fewer classes; this only keeps the arithmetic inside 32 bits
constexpr std::int32_t kLastOrdinaryModel = 0x10, kLastModel = 0x11;  // a class that passes the first is given the second
constexpr std::int32_t kLastModelWithNumber = 11;   // a car of a model from 12 up has no number word (-1)
constexpr std::int32_t kModelsPerGroup = 6;         // the models run in groups of six; the rearrangement pairs a model with the one two on
constexpr std::int32_t kFirstUnrearrangedGroup = 6; // the course groups from this on keep the grid as it is
constexpr std::int64_t kPacManFirstRecord = 8, kTwoPlayerRecordsPerClass = 4;

std::int32_t wordOf(std::span<const std::uint8_t> table, std::size_t offset) {
  core::ByteReader reader(table.subspan(offset, 4));
  return static_cast<std::int32_t>(reader.u32());
}

// The first record of the class table that the computer cars of a mode take (`0x21AAB8`); wide, so that an extreme word cannot wrap.
std::int64_t firstRecord(const RaceSelection& selection) {
  switch (selection.mode) {
    case core::RaceMode::Duel: return selection.classWord;
    case core::RaceMode::TwoPlayers: return (std::int64_t{selection.classWord} - 1) * kTwoPlayerRecordsPerClass;
    case core::RaceMode::PacMan: return kPacManFirstRecord;
    case core::RaceMode::GrandPrix:
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun:
    case core::RaceMode::NinetyNineTrial:
    case core::RaceMode::Demo: return 0;
  }
  return 0;
}

CarEntry entryOfRecord(std::span<const std::uint8_t> table, std::size_t record) {
  const std::size_t at = record * kRecordBytes;
  CarEntry entry;
  entry.model = wordOf(table, at + kModelInRecord);
  entry.bodyVariant = wordOf(table, at + kBodyVariantInRecord);
  entry.partSet = wordOf(table, at + kPartSetInRecord);
  entry.colour = wordOf(table, at + kColourInRecord);
  entry.number = entry.model <= kLastModelWithNumber ? wordOf(table, at + kNumberInRecord) : -1;
  return entry;
}

// `0x21A958` for a race of the first mode: the cars after the first whose model is the first car's take its variant; when there are none, the cars of the
// model that is paired with it (two on, in its group of six) become that model with its variant.
void giveCarsThePlayersVariant(GridEntries& entries, std::int32_t carCount) {
  const CarEntry first = entries[0];
  bool shared = false;
  for (std::int32_t k = 1; k < carCount; ++k) {
    CarEntry& entry = entries[static_cast<std::size_t>(k)];
    if (entry.model == first.model) {
      entry.bodyVariant = first.bodyVariant;
      shared = true;
    }
  }
  if (shared) return;
  const std::int32_t paired = (first.model % kModelsPerGroup + 2) % kModelsPerGroup + (first.model / kModelsPerGroup) * kModelsPerGroup;
  for (std::int32_t k = 1; k < carCount; ++k) {
    CarEntry& entry = entries[static_cast<std::size_t>(k)];
    if (entry.model == paired) {
      entry.model = first.model;
      entry.bodyVariant = first.bodyVariant;
    }
  }
}

}  // namespace

core::Outcome<MenuModel> modelOfMenuChoice(const PlayerMenu& menu) {
  using Result = core::Outcome<MenuModel>;
  if (menu.carClass < 0 || menu.carClass > kLastMenuClass) return Result::failure("the menu class " + std::to_string(menu.carClass) + " is not one of the menu's");
  if (menu.carClass < kFirstLaterClass) return Result::success({menu.variant > 0 ? menu.carClass * 2 + 1 : menu.carClass * 2, std::nullopt});
  const std::int32_t model = menu.carClass + kFirstLaterClass;
  if (model > kLastOrdinaryModel) return Result::success({kLastModel, menu.carClass - 0xB});
  return Result::success({model, std::nullopt});
}

core::Outcome<GridEntries> gridEntries(const RaceSelection& selection, std::span<const std::uint8_t> classTable) {
  using Result = core::Outcome<GridEntries>;
  GridEntries entries{};
  for (std::int32_t p = 0; p < selection.playerCount; ++p) {
    const PlayerMenu& menu = selection.players[static_cast<std::size_t>(p)];
    const auto chosen = modelOfMenuChoice(menu);
    if (!chosen.ok()) return Result::failure("player " + std::to_string(p) + ": " + chosen.error);
    CarEntry& entry = entries[static_cast<std::size_t>(p)];
    entry.model = chosen.value.model;
    entry.bodyVariant = menu.bodyVariant;
    entry.partSet = menu.partSet;
    entry.colour = chosen.value.colour.value_or(menu.colour);
    entry.number = entry.model <= kLastModelWithNumber ? menu.number : -1;
  }
  const std::int64_t first = firstRecord(selection), records = static_cast<std::int64_t>(classTable.size() / kRecordBytes);
  if (selection.computerCars > 0 && (first < 0 || first + selection.computerCars > records)) {
    return Result::failure("the class table's " + std::to_string(records) + " records do not hold the " + std::to_string(selection.computerCars) + " computer cars from record " + std::to_string(first));
  }
  for (std::int32_t c = 0; c < selection.computerCars; ++c) {
    entries[static_cast<std::size_t>(selection.playerCount + c)] = entryOfRecord(classTable, static_cast<std::size_t>(first + c));
  }
  if (selection.mode == core::RaceMode::GrandPrix && selection.group < kFirstUnrearrangedGroup && selection.carCount > 0) giveCarsThePlayersVariant(entries, selection.carCount);
  return Result::success(entries);
}

}  // namespace kamata::load
