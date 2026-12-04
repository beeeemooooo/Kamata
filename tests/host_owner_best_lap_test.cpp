// What this test shows, exactly (src/sim/record_defaults.h, docs/behaviour/rules.md 3, hud.md 2; owner finding 2026-11-13, K5 finding 8): the owner's own drive of three laps (`KAMATA_OWNER_K5_REPLAY`,
// `owner-k5-3laps.krpl`: 56,206 / 53,643 / 53,987 ms) with the best lap's start value 0, which the host's start blocks held before the fix (the rules beat the record with `time <= bestLap`, so no lap
// could), and with the executable's default record for the race's own course, class and round (`sim::defaultBestLap`, 59,765 ms for the owner's race). The HUD's best-lap row (`hud.bestLap`, which is
// `Race::bestLap`) and the race's `bestChanged` are read after every tick: with the record the row shows it from the first tick, the first lap (under it) replaces it, the second replaces that and the third,
// at 53,987 ms, does not (it is slower than the second). With 0 the row never moves. The cars' dynamics do not depend on the word, so the same recording runs both ways. Skipped, never passed, without the disc
// or the variable (exit 77). No window, no device.
//
// The run with 0 is also the K5 gate's "driven finish with lap times" (until the test review of 2026-11-24 the test host_owner_k5_finish, which ran the same recording; its start block holds 0, checked
// below, so the run is the recording as it is: no lap threshold poked, no idle pads added). src/host/player_race_flow_screen.h, `RaceSession::resultsFacts`; race-flow-host.md 1, 2 and 7: the race
// screen goes to `Finished` (replay hash 24d0241d8a556f44 since D1090; 0942e4615be7663a in the game's own log of the drive, 5e35e773ef65ee6d after PR 388's flush, see BASELINES "K5 open findings"), and the
// session holds the facts the game's results read: the place, the three laps and their times. `host_game_results`'s r4 case (the threshold at 0, no lap run) cannot give this. The lap times are not pinned there (they are the
// owner's driving): present, each above 0, their sum equal to the total and near the race's own time.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "core/replay.h"
#include "flow/screen.h"
#include "host/file_bytes.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_failure.h"
#include "host/race_stage.h"
#include "host/race_start.h"
#include "sim/race_outcome.h"
#include "sim/record_defaults.h"

int g_failures = 0;

using namespace kamata;

namespace {

class NoControls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return none; }
  std::optional<host::ControlState> none;
};

// The recording with its start block's best lap word set to `bestLap` (none: to the executable's record for the block's own race), written to `path`; the word the block held goes to `held`.
bool prepared(const std::string& source, std::optional<std::int32_t> bestLap, const std::string& path, std::int32_t& held, std::int32_t& record) {
  const auto bytes = host::readFileBytes(source);
  CHECK(bytes.ok());
  if (!bytes.ok()) return false;
  auto replay = core::decodeReplay(bytes.value);
  CHECK(replay.ok());
  if (!replay.ok()) return false;
  auto start = host::decodeRaceStart(replay.value.header.race_start);
  CHECK(start.ok());
  if (!start.ok()) return false;
  held = start.value.config.bestLap;
  const auto& c = start.value.config;
  record = sim::defaultBestLap(c.mode, c.surfaceWord, start.value.selection.menuClass, start.value.selection.menuRound).value_or(-1);
  start.value.config.bestLap = bestLap.value_or(record);
  replay.value.header.race_start = host::encodeRaceStart(start.value);
  const auto encoded = core::encodeReplay(replay.value);
  CHECK(encoded.ok());
  return encoded.ok() && host::writeFileBytes(path, encoded.value).ok();
}

struct Lap {
  std::uint64_t tick;
  std::int32_t race, hud, previous;
  bool changed;
};

// The end of the race and its results (the K5 gate's driven finish): the screen ended at Finished after the race's own end of about 240 ticks, the stage closed with every tick recorded, and the facts the game's
// results read: the place, three laps of three, each lap present, their sum the total and near the race's own time, the best lap one of the three.
void checkFinishAndResults(host::RaceStage& stage, const host::PlayerRaceFlowScreen& screen, const host::RaceFailure& failure, flow::ScreenStatus status, std::uint64_t endBegan) {
  std::printf("the race screen ended (status %d) after %llu of %llu ticks, the end began at tick %llu\n", static_cast<int>(status), static_cast<unsigned long long>(stage.ticks()),
              static_cast<unsigned long long>(stage.source().ticks()), static_cast<unsigned long long>(endBegan));
  CHECK(status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
  CHECK(stage.closed() && stage.recordedTicks() == stage.ticks());
  CHECK(stage.session().outcome() == sim::RaceOutcome::Finished);
  CHECK(endBegan != 0 && stage.ticks() - endBegan >= 230 && stage.ticks() - endBegan <= 250);   // the race shows 240 ticks of its own end (race-flow.md 1)

  const host::RaceSession::ResultsFacts facts = stage.session().resultsFacts();
  const std::uint32_t lapsDone = facts.finishLap - 1;   // the laps before the lap the first player was in at the end
  std::printf("results: place %u, laps %u of %u, race time %u ms\n", facts.finishRank + 1, lapsDone, facts.lapCount, facts.raceTime);
  CHECK(stage.session().outcome() == sim::RaceOutcome::Finished && facts.finishRank < 14);
  CHECK(facts.lapCount == 3 && lapsDone == 3);
  std::int64_t sum = 0;
  bool lapsPresent = true;
  for (std::uint32_t lap = 0; lap < lapsDone; ++lap) {
    std::printf("  lap %u: %u ms\n", lap + 1, facts.lapTimes[lap]);
    lapsPresent = lapsPresent && facts.lapTimes[lap] > 0;
    sum += facts.lapTimes[lap];
  }
  CHECK(lapsPresent);
  CHECK(sum == facts.raceTime);
  // The race's time is its ticks at 60 a second up to the start of its own end, less the countdown before the green: the laps' sum lies between that and the ticks up to the end's beginning.
  const std::int64_t raceMs = static_cast<std::int64_t>(endBegan) * 1000 / 60;
  std::printf("laps sum %lld ms, the race's ticks up to its end %lld ms\n", static_cast<long long>(sum), static_cast<long long>(raceMs));
  CHECK(sum < raceMs && sum > raceMs * 8 / 10);
  const sim::Race& race = stage.session().state().race;
  CHECK(race.bestLapNumber >= 1 && race.bestLapNumber <= 3 && race.bestLapMilliseconds[0] > 0 && static_cast<std::uint32_t>(race.bestLapMilliseconds[0]) <= facts.lapTimes[0] + facts.lapTimes[1] + facts.lapTimes[2]);   // the best lap is one of the three
}

// Runs the race screen to its end and gives, for each tick at which the player's lap counter moved, the race's best lap, the HUD's, the one before and `bestChanged`; `first` is the HUD's value at tick 1.
// With `finish`, the end of the race and its results are checked as well (checkFinishAndResults).
bool run(const std::string& path, const std::string& disc, std::vector<Lap>& laps, std::int32_t& first, bool finish) {
  host::RaceOptions options;
  options.threads = 8;
  options.replay = path;
  const core::CounterClock clock;
  auto race = host::prepareRace(options, disc, clock);
  CHECK(race.ok());
  if (!race.ok()) {
    std::printf("%s\n", race.error.c_str());
    return false;
  }
  host::RaceStage stage(std::move(race.value), nullptr, true);
  host::SingleRace races(stage);
  NoControls controls;
  host::RaceFailure failure;
  host::NeverPause never;
  host::PlayerRaceFlowScreen screen(races, controls, failure, never);
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};
  flow::ScreenStatus status = flow::ScreenStatus::Running;
  std::uint32_t lap = 0;
  std::int32_t before = 0;
  std::uint64_t endBegan = 0;
  first = -1;
  while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
    status = screen.step({}, context);
    const sim::Race& r = stage.session().state().race;
    if (endBegan == 0 && r.gameMode >= 4) endBegan = stage.ticks();   // the tick the race says its own end began
    if (first < 0) first = stage.session().current().views[0].hud.bestLap;
    const std::uint32_t now = stage.session().state().cars[0].lap;
    if (now != lap) {
      laps.push_back({stage.ticks(), r.bestLap, stage.session().current().views[0].hud.bestLap, before, r.bestChanged != 0});
      lap = now;
    }
    before = r.bestLap;
  }
  if (finish) checkFinishAndResults(stage, screen, failure, status, endBegan);
  return status == flow::ScreenStatus::Done && !failure.any();
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const char* path = std::getenv("KAMATA_OWNER_K5_REPLAY");
  const std::string disc = host::discPath(options);
  if (disc.empty() || path == nullptr || *path == 0 || !std::filesystem::exists(path)) {
    std::printf("no disc, or no KAMATA_OWNER_K5_REPLAY, or no such file: skipped\n");
    return 77;
  }
  const std::filesystem::path dir = std::filesystem::temp_directory_path();
  const std::string none = (dir / "kamata_best_lap_none.krpl").string(), record = (dir / "kamata_best_lap_record.krpl").string();
  std::int32_t held = 0, theRecord = 0, unused = 0;
  if (!prepared(path, 0, none, held, theRecord) || !prepared(path, std::nullopt, record, unused, theRecord)) return 1;
  std::printf("the recording's start block holds best lap %d; the executable's record for its race is %d\n", held, theRecord);
  CHECK(held == 0 && theRecord == 59765);

  std::vector<Lap> without, with;
  std::int32_t firstWithout = -1, firstWith = -1;
  CHECK(run(none, disc, without, firstWithout, true));   // the start value 0 the recording holds: the recording as it is, so also the driven finish and its results
  CHECK(run(record, disc, with, firstWith, false));
  for (const Lap& l : without) std::printf("start 0: tick %llu race.bestLap %d hud %d (before %d) changed %d\n", static_cast<unsigned long long>(l.tick), l.race, l.hud, l.previous, l.changed);
  for (const Lap& l : with) std::printf("record  : tick %llu race.bestLap %d hud %d (before %d) changed %d\n", static_cast<unsigned long long>(l.tick), l.race, l.hud, l.previous, l.changed);

  // Start value 0 (what the host held): the row never moves (the finding).
  CHECK(firstWithout == 0);
  for (const Lap& l : without) CHECK(l.race == 0 && l.hud == 0);
  // The record: the row shows it from the first tick; lap 1 (56,206 ms) replaces it, lap 2 (53,643 ms) replaces that, lap 3 (53,987 ms) is slower and leaves it. The laps the counter moves at are the
  // start (1), the second, the third and the finish (4): the best lap read at those ticks.
  CHECK(firstWith == 59765);
  CHECK(with.size() == 4);
  if (with.size() == 4) {
    CHECK(with[0].race == 59765 && with[0].hud == 59765 && !with[0].changed);
    CHECK(with[1].previous == 59765 && with[1].race == 56206 && with[1].hud == 56206 && with[1].changed);
    CHECK(with[2].previous == 56206 && with[2].race == 53643 && with[2].hud == 53643 && with[2].changed);
    CHECK(with[3].previous == 53643 && with[3].race == 53643 && with[3].hud == 53643 && !with[3].changed);
  }
  std::error_code ignored;
  std::filesystem::remove(none, ignored);
  std::filesystem::remove(record, ignored);
  return g_failures == 0 ? 0 : 1;
}
