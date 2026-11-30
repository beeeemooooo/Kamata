#include "load/sound_load.h"

#include <array>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "assets/r5_pack.h"
#include "assets/sound/sound_table.h"
#include "core/race_mode.h"
#include "load/car_sound_load.h"
#include "load/data_tables_load.h"
#include "load/engine_bank_load.h"
#include "load/race_selection.h"
#include "load/sound_clips_load.h"
#include "load/sound_levels_load.h"
#include "load/sound_ranges_load.h"
#include "load/sound_streams_load.h"

namespace kamata::load {
namespace {

// The US release's facts, as D57 keeps the loader's addresses (D620; a second release needs its own row): the archive entries the loader of 0x2998D0 names for the banks; the clips
// are `sound_clips_load.cpp`'s and the ranges' template `sound_ranges_load.cpp`'s.
constexpr std::uint32_t kLargestSoundNumber = 0x3FF;  // 0x295490 gives up past it
constexpr std::uint16_t kBasePitch = 0x3C00;          // the base pitch every group gets
constexpr std::uint32_t kStereoWord = 0x334340;       // the options' stereo word (gp - 0x6330 with gp 0x33A670): the data the executable holds, 1

// The three banks every mode loads (states 3 to 5; the last is not loaded in the demo's mode).
constexpr std::array<std::uint32_t, 3> kCommonBanks = {0x39B, 0x39D, 0x39F};

// The bank a mode loads of its own (the cases of state 2); the demo loads none.
std::optional<std::uint32_t> modeBank(core::RaceMode mode) {
  switch (mode) {
    case core::RaceMode::GrandPrix: return 0x38F;
    case core::RaceMode::Duel: return 0x393;
    case core::RaceMode::TimeAttack: return 0x399;
    case core::RaceMode::FreeRun: return 0x395;
    case core::RaceMode::NinetyNineTrial: return 0x391;
    case core::RaceMode::PacMan: return 0x397;
    case core::RaceMode::TwoPlayers: return 0x393;
    case core::RaceMode::Demo: return std::nullopt;
  }
  return std::nullopt;
}
// The bank the game loads once at its start (0x29C1D8: `0x2A00D8(0x3D9, 0)`): the sounds 0 to 11, among them the group 6 that the HUD's signs start (hud_driver.cpp). A race that begins at the
// race has no start of the game before it, so the loader makes it first, as the original had it before any other bank (the later banks overwrite it where their numbers meet).
constexpr std::uint32_t kStartBank = 0x3D9;

// The banks the mode loads, in the original's order.
std::vector<std::uint32_t> banksOf(const SoundLoadRequest& request) {
  std::vector<std::uint32_t> banks{kStartBank};
  if (const std::optional<std::uint32_t> bank = modeBank(request.mode)) banks.push_back(*bank);
  banks.push_back(kCommonBanks[0]);
  banks.push_back(kCommonBanks[1]);
  if (request.mode != core::RaceMode::Demo) banks.push_back(kCommonBanks[2]);
  return banks;
}

}  // namespace

core::Status makeBankGroups(std::uint32_t bank, const assets::SoundBankTable& source, std::span<sim::SoundGroup> groups, std::uint32_t soundOffset) {
  if (bank > std::numeric_limits<std::uint16_t>::max()) return core::failed("the bank " + std::to_string(bank) + " is not an entry a sample reference can name");
  const assets::SoundBankHeader& header = source.header;
  std::uint32_t sound = source.table.firstSound + soundOffset, tone = 0;
  for (const assets::SoundProgram& program : header.programs) {
    if (program.slot >= header.programCount) {
      return core::failed("the bank " + std::to_string(bank) + " uses the program slot " + std::to_string(program.slot) + " and counts " + std::to_string(header.programCount));
    }
    for (const assets::SoundTone& t : program.tones) {
      if (sound > kLargestSoundNumber) return core::failed("the bank " + std::to_string(bank) + " makes the sound " + std::to_string(sound) + ", past the largest the game's loader makes (0x3FF)");
      if (sound >= groups.size()) return core::failed("the bank " + std::to_string(bank) + " makes the sound " + std::to_string(sound) + ", past the table of " + std::to_string(groups.size()) + " groups");
      const assets::SoundRecord record = tone < source.table.records.size() ? source.table.records[tone] : assets::SoundRecord{};
      sim::SoundGroup& group = groups[sound];
      group = {};
      group.priority = t.priority;
      group.waitLimit = record.attributes;
      group.kind = record.kind;
      group.startKind = t.reverb ? 1 : 0;
      group.pitchSpread = record.pitchSpread;
      group.sample = {static_cast<std::uint16_t>(bank), t.sample};
      group.basePitch = kBasePitch;
      group.volume = t.volume;
      // The tone's note over the fraction above it: a fraction under 128 adds one to the note (as 0x295490 does; the disc's fractions are under 128).
      group.baseNote = static_cast<std::uint16_t>((t.centreFine >= 128 ? t.centreNote : t.centreNote + 1) << 8 | t.centreFine);
      group.envelope = t.envelope;
      ++sound;
      ++tone;
    }
  }
  return core::done();
}

std::uint32_t libraryStateAfterLoad(core::RaceMode mode, std::uint32_t frameWord) {
  // The demo's mode makes no draw: its state is the seed, frame word + 1 [assumed from state 0 running before the mode test, not observed apart from the first call's 11 draws].
  return mode == core::RaceMode::Demo ? frameWord + 1 : sim::drawSoundClipPicks(frameWord).libraryState;
}

core::Outcome<sim::SoundData> loadSoundData(const assets::ExecutableImage& image, const SoundLoadRequest& request, const EntryReader& readEntry) {
  using Result = core::Outcome<sim::SoundData>;
  sim::SoundData data;
  data.enabled = true;
  data.groups.assign(sim::kSoundGroupCount, sim::SoundGroup{});
  data.entries.assign(sim::kSoundEntryCount, sim::SoundEntry{});
  const sim::SoundClipPicks picks = sim::drawSoundClipPicks(request.frameWord);
  data.libraryAfterLoad = libraryStateAfterLoad(request.mode, request.frameWord);
  for (const std::uint32_t bank : banksOf(request)) {
    const auto pack = readEntry(bank + 1);
    if (!pack.ok()) return Result::failure("the table of the sound bank " + std::to_string(bank) + ": " + pack.error);
    const auto source = assets::readSoundBankTable(pack.value);
    if (!source.ok()) return Result::failure("the sound bank " + std::to_string(bank) + ": " + source.error);
    if (const core::Status made = makeBankGroups(bank, source.value, data.groups); !made.ok()) return Result::failure(made.error);
  }
  if (const core::Status made = loadEngineBanks(image, request, readEntry, data); !made.ok()) return Result::failure("the cars' engines: " + made.error);
  if (request.mode != core::RaceMode::Demo) {
    if (const core::Status made = makeClipTable(image, request, picks, data); !made.ok()) return Result::failure("the table of sounds: " + made.error);
  }
  if (const core::Status tail = loadSharedSoundTables(image, data); !tail.ok()) return Result::failure(tail.error);
  auto ranges = loadSoundRanges(image);
  if (!ranges.ok()) return Result::failure("the table of ranges: " + ranges.error);
  data.ranges = ranges.value;
  data.rangeSelector = request.rangeSelector;
  auto cars = loadCarSoundData(image);
  if (!cars.ok()) return Result::failure("the cars' sound: " + cars.error);
  data.cars = std::move(cars.value);
  return Result::success(std::move(data));
}

core::Status loadSharedSoundTables(const assets::ExecutableImage& image, sim::SoundData& data) {
  auto streams = loadStreamExtents(image);
  if (!streams.ok()) return core::failed("the streams: " + streams.error);
  data.streams = std::move(streams.value);
  data.streamOptions = defaultStreamOptions();
  auto levels = loadRampLevels(image);
  if (!levels.ok()) return core::failed("the sound ramps' levels: " + levels.error);
  data.rampLevels = levels.value;
  assets::ImageReader options(image);
  data.stereo = options.u32(kStereoWord);
  if (const core::Status status = options.status(); !status.ok()) return core::failed("the stereo word: " + status.error);
  auto pan = loadPanWeights(image);
  if (!pan.ok()) return core::failed("the pan weights: " + pan.error);
  data.pan = pan.value;
  return core::done();
}

core::Outcome<sim::SoundData> loadMenuSoundData(const assets::ExecutableImage& image, const EntryReader& readEntry) {
  using Result = core::Outcome<sim::SoundData>;
  sim::SoundData data;
  data.enabled = true;
  data.groups.assign(sim::kSoundGroupCount, sim::SoundGroup{});
  data.entries.assign(sim::kSoundEntryCount, sim::SoundEntry{});
  for (const std::uint32_t bank : kMenuBanks) {
    auto groups = loadBankGroups(bank, readEntry);
    if (!groups.ok()) return Result::failure(groups.error);
    for (const BankGroup& g : groups.value) data.groups[g.sound] = g.group;
  }
  if (const core::Status tail = loadSharedSoundTables(image, data); !tail.ok()) return Result::failure(tail.error);
  return Result::success(std::move(data));
}

core::Outcome<std::vector<BankGroup>> loadBankGroups(std::uint32_t bank, const EntryReader& readEntry) {
  using Result = core::Outcome<std::vector<BankGroup>>;
  const auto pack = readEntry(bank + 1);
  if (!pack.ok()) return Result::failure("the table of the sound bank " + std::to_string(bank) + ": " + pack.error);
  const auto source = assets::readSoundBankTable(pack.value);
  if (!source.ok()) return Result::failure("the sound bank " + std::to_string(bank) + ": " + source.error);
  std::vector<sim::SoundGroup> made(sim::kSoundGroupCount);
  if (const core::Status status = makeBankGroups(bank, source.value, made); !status.ok()) return Result::failure(status.error);
  std::size_t tones = 0;
  for (const assets::SoundProgram& program : source.value.header.programs) tones += program.tones.size();
  std::vector<BankGroup> out;
  for (std::size_t i = 0; i < tones; ++i) {
    const std::uint32_t sound = source.value.table.firstSound + static_cast<std::uint32_t>(i);
    if (sound >= made.size()) return Result::failure("the sound bank " + std::to_string(bank) + " makes the sound " + std::to_string(sound) + ", past the table of groups");
    out.push_back({sound, made[sound]});
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::load
