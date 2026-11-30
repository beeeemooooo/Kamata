// The options' volume steps in a race and in its recording (src/host/race_start.h, replay_recorder.h, tick_step.h; docs/formats/REPLAY.md 2.1, 2.4 and 2.5, version 4): a race that starts at other volumes and has them
// changed in a tick (the pause's sound page) is recorded as a version 4 file, and the file replays to the same hash; the steps matter (the same race with no change has another hash); a race at the default
// volumes is a version 3 file as it always was. Skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER (exit code 77). No window and no device.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "core/clock.h"
#include "core/replay.h"
#include "host/default_race.h"
#include "host/file_bytes.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint64_t kTicks = 600, kChangeAt = 300;
const core::LiveSoundSteps kStart{5, 9, 3}, kChanged{12, 2, 7};

struct Run {
  std::uint64_t hash = 0;
  std::vector<std::uint8_t> file;
};

// A race that starts at `start`'s steps and has `change` put in force at tick `kChangeAt` (the way the pause's resume does), recorded.
std::optional<Run> record(const host::RaceOptions& options, const std::string& disc, const core::Clock& clock, const core::LiveSoundSteps& start, std::optional<core::LiveSoundSteps> change) {
  host::RaceStart designed = host::defaultRaceStart();
  designed.soundSteps = start;
  auto race = host::prepareRaceOf(designed, host::Vibration::Off, options, disc, clock);
  CHECK(race.ok());
  if (!race.ok()) return std::nullopt;
  auto stage = std::make_unique<host::RaceStage>(std::move(race.value), nullptr, true);
  for (std::uint64_t t = 0; t < kTicks; ++t) {
    const host::TickResult result = stage->tick(std::nullopt, std::nullopt, t == kChangeAt ? change : std::nullopt);
    CHECK(result.kind == host::TickKind::Stepped);
    if (result.kind != host::TickKind::Stepped) return std::nullopt;
    CHECK(result.soundSteps.has_value() == (t == kChangeAt && change && *change != start));
  }
  Run run;
  run.hash = stage->replay().value();
  const auto bytes = stage->recording();
  CHECK(bytes.ok());
  if (bytes.ok()) run.file = bytes.value;
  stage->close();
  if (!bytes.ok()) return std::nullopt;
  return run;
}

std::optional<std::uint64_t> replayHash(host::RaceOptions options, const std::string& disc, const core::Clock& clock, const std::filesystem::path& file) {
  options.replay = file.string();
  auto race = host::prepareRace(options, disc, clock);
  CHECK(race.ok());
  if (!race.ok()) return std::nullopt;
  auto stage = std::make_unique<host::RaceStage>(std::move(race.value), nullptr, false);
  std::optional<std::uint64_t> hash;
  while (stage->ticks() < kTicks) {
    const host::TickResult result = stage->tick(std::nullopt, std::nullopt);
    CHECK(result.kind == host::TickKind::Stepped);
    if (result.kind != host::TickKind::Stepped) break;
  }
  if (stage->ticks() == kTicks) hash = stage->replay().value();
  return hash;
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  const std::filesystem::path work = std::filesystem::temp_directory_path() / "kamata_race_volumes_test";
  std::filesystem::remove_all(work);
  std::filesystem::create_directories(work);

  // At other volumes, changed in the race: version 4 with the tick record of four bytes, and it replays equal.
  const auto changed = record(options, disc, clock, kStart, kChanged);
  CHECK(changed.has_value());
  if (!changed) return 1;
  const auto decoded = core::decodeReplay(changed->file);
  CHECK(decoded.ok() && decoded.value.header.version == core::kReplayVersionSteps && decoded.value.header.tick_record_size == 4 && decoded.value.header.race_start.size() == 4 * host::kRaceStartWordsWithSteps);
  CHECK(host::writeFileBytes((work / "changed.krpl").string(), changed->file).ok());
  const auto replayed = replayHash(options, disc, clock, work / "changed.krpl");
  CHECK(replayed && *replayed == changed->hash);

  // The steps matter: the same race with no change has another hash (the effects' ramp is in the state); its file is version 4 with the start block's steps only (tick record of one byte).
  const auto unchanged = record(options, disc, clock, kStart, std::nullopt);
  CHECK(unchanged && unchanged->hash != changed->hash);
  if (unchanged) {
    const auto plain = core::decodeReplay(unchanged->file);
    CHECK(plain.ok() && plain.value.header.version == core::kReplayVersionSteps && plain.value.header.tick_record_size == 1);
    CHECK(host::writeFileBytes((work / "plain.krpl").string(), unchanged->file).ok());
    const auto again = replayHash(options, disc, clock, work / "plain.krpl");
    CHECK(again && *again == unchanged->hash);
  }

  // At the defaults: a version 3 file with a start block of 70 words and a tick record of one byte, as before.
  const auto defaults = record(options, disc, clock, core::kDefaultSoundSteps, std::nullopt);
  CHECK(defaults.has_value());
  if (defaults) {
    const auto old = core::decodeReplay(defaults->file);
    CHECK(old.ok() && old.value.header.version == core::kReplayVersion && old.value.header.tick_record_size == 1 && old.value.header.race_start.size() == 4 * host::kRaceStartWords);
    CHECK(host::writeFileBytes((work / "default.krpl").string(), defaults->file).ok());
    const auto again = replayHash(options, disc, clock, work / "default.krpl");
    CHECK(again && *again == defaults->hash);
  }
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
