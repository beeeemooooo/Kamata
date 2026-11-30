#include "load/engine_bank_load.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "assets/sound/engine_table.h"
#include "assets/sound/sound_table.h"
#include "core/race_mode.h"

namespace kamata::load {
namespace {

// The US release's facts, as D57 keeps the loader's addresses: the two tables of rows (45 rows of ten words each, a model's three classes together).
constexpr std::uint32_t kPlayersRows = 0x311270, kOthersRows = 0x311978, kRowBytes = 0x28;
constexpr std::uint32_t kEngineSection = 2;  // the third section of a bank's table entry
// 0x2A01F0 gives 0x295490 the offset 0x1E when the car it loads for is the second (its third argument is the car's number, left in a2 by 0x299540: the instruction at 0x299684 and 0x299690), else 0.
constexpr std::uint32_t kSecondPlayerOffset = 0x1E;
// 0x299620: the sound loader gives the third car on a Battle Royal's engine (a model of the first six and the first class) when hub +8 is 4. Hub +8 is the difficulty option, a signed byte
// that its writers (the options screen at 0x285A70 and the dispatcher at 0x24F2CC) keep at 2 minus the choice, so the word is not 4 in a race a menu starts; the Battle Royal itself is the
// class word 4 (sim::isBattleRoyal). The test is ported as the original makes it, on the word it reads (k6-modes.md 2).
constexpr std::int32_t kDifficultyWordOfBattleRoyal = 4;

sim::EngineSoundTables::Rows readRows(assets::ImageReader& reader, std::uint32_t at) {
  sim::EngineSoundTables::Rows rows{};
  for (std::size_t model = 0; model < sim::kEngineModels; ++model) {
    for (std::size_t carClass = 0; carClass < sim::kEngineClasses; ++carClass) {
      const std::uint32_t row = at + static_cast<std::uint32_t>(model * sim::kEngineClasses + carClass) * kRowBytes;
      sim::EngineSoundRow& out = rows[model][carClass];
      out.engine = reader.s32(row);
      out.bank = reader.s32(row + 4);
      for (std::size_t n = 0; n < sim::kEngineRowParameters; ++n) out.parameters[n] = reader.s32(row + 8 + 4 * static_cast<std::uint32_t>(n));
    }
  }
  return rows;
}

sim::EngineCurve curveOf(const assets::EngineCurve& in) {
  sim::EngineCurve curve;
  static_assert(assets::kEngineCurvePoints == sim::kEngineCurvePoints);
  curve.revs = in.revs;
  curve.values = in.values;
  return curve;
}

sim::EngineLayer layerOf(const assets::EngineRecord& record) {
  sim::EngineLayer layer;
  layer.tone = record.slot;
  layer.curves.pitchNote = record.pitchNote;
  layer.curves.pitchSpan = record.pitchSpan;
  layer.curves.pitch = curveOf(record.pitch);
  layer.curves.volume = curveOf(record.volume);
  layer.followsSpeed = record.followsSpeed;
  layer.startChance = record.startChance;
  layer.width = record.width;
  layer.lowAt = record.lowAt;
  layer.highAt = record.highAt;
  layer.mixWeight = record.mixWeight;
  layer.fadeWeight = record.fadeWeight;
  return layer;
}

// The two sets of 16 parts of a bank's engine table, the first group's records first.
core::Outcome<sim::EngineBank> bankOf(const assets::EngineTable& table, std::uint32_t firstGroup) {
  using Result = core::Outcome<sim::EngineBank>;
  if (table.records.size() != sim::kEngineSets * sim::kEngineParts) return Result::failure("an engine table of " + std::to_string(table.records.size()) + " records, not two sets of " + std::to_string(sim::kEngineParts));
  sim::EngineBank bank;
  bank.firstGroup = static_cast<std::int32_t>(firstGroup);
  for (std::size_t set = 0; set < sim::kEngineSets; ++set)
    for (std::size_t part = 0; part < sim::kEngineParts; ++part) bank.layers[set][part] = layerOf(table.records[set * sim::kEngineParts + part]);
  return Result::success(std::move(bank));
}

}  // namespace

EngineCarSound loadedCarSound(std::size_t car, const EngineCarSound& sound, const SoundLoadRequest& request) {
  EngineCarSound row = sound;
  if (!sound.active) return row;
  if (car >= 2 && request.mode == core::RaceMode::Duel && request.difficulty == kDifficultyWordOfBattleRoyal) {
    if (row.model >= 6) row.model = static_cast<std::uint8_t>(row.model - 6);
    row.carClass = 0;
  }
  if (row.model > sim::kEngineModels - 1) row.model = sim::kEngineModels - 1;
  if (row.carClass > sim::kEngineClasses - 1) row.carClass = sim::kEngineClasses - 1;
  return row;
}

core::Outcome<sim::EngineSoundTables> readEngineSoundTables(const assets::ExecutableImage& image) {
  assets::ImageReader reader(image);
  sim::EngineSoundTables tables;
  tables.players = readRows(reader, kPlayersRows);
  tables.others = readRows(reader, kOthersRows);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<sim::EngineSoundTables>::failure(status.error);
  return core::Outcome<sim::EngineSoundTables>::success(tables);
}

core::Status loadEngineBanks(const assets::ExecutableImage& image, const SoundLoadRequest& request, const EntryReader& readEntry, sim::SoundData& data) {
  const auto rows = readEngineSoundTables(image);
  if (!rows.ok()) return core::failed("the rows of the cars' engines: " + rows.error);
  data.engineSounds = rows.value;
  data.engineBanks.clear();
  data.engineBankOf = sim::noEngineBanks();
  for (std::size_t car = 0; car < sim::kEngineCars; ++car) {
    const EngineCarSound pick = loadedCarSound(car, request.engineCars[car], request);
    data.carSounds[car] = {pick.active ? std::uint8_t{1} : std::uint8_t{0}, pick.model, pick.carClass};
    if (!pick.active) continue;
    const sim::EngineSoundRow& row = sim::engineSoundRow(data.engineSounds, static_cast<std::int32_t>(car), pick.model, pick.carClass);
    const std::string who = "car " + std::to_string(car) + " (model " + std::to_string(pick.model) + ", class " + std::to_string(pick.carClass) + ")";
    if (row.engine < 0 || static_cast<std::size_t>(row.engine) >= sim::kEngineNumbers) return core::failed(who + " has a row with the engine " + std::to_string(row.engine) + ", which the game's table does not hold");
    if (data.engineBankOf[static_cast<std::size_t>(row.engine)] != -1) continue;
    if (row.bank < 0) return core::failed(who + " has a row with the bank " + std::to_string(row.bank));
    const std::uint32_t bank = static_cast<std::uint32_t>(row.bank);
    const auto pack = readEntry(bank + 1);
    if (!pack.ok()) return core::failed("the table of the engine bank " + std::to_string(bank) + ": " + pack.error);
    const auto source = assets::readSoundBankTable(pack.value);
    if (!source.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + source.error);
    const std::uint32_t offset = car == 1 ? kSecondPlayerOffset : 0;
    if (const core::Status made = makeBankGroups(bank, source.value, data.groups, offset); !made.ok()) return made;
    const auto section = assets::r5PackSection(pack.value, kEngineSection);
    if (!section.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + section.error);
    const auto table = assets::readEngineTable(section.value);
    if (!table.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + table.error);
    auto made = bankOf(table.value, source.value.table.firstSound + offset);
    if (!made.ok()) return core::failed("the engine bank " + std::to_string(bank) + ": " + made.error);
    data.engineBankOf[static_cast<std::size_t>(row.engine)] = static_cast<std::int16_t>(data.engineBanks.size());
    data.engineBanks.push_back(std::move(made.value));
  }
  return core::done();
}

}  // namespace kamata::load
