// The developer's win key (`--dev-win-key`, register D2013; docs/status/k8/v8-dev-win.md; src/sim/dev_win.h, host/race_stage.h). The designed default race (a Grand Prix, idle pads) is run through the race screen:
//   - WITHOUT the option the key does nothing: the key is held through the race and the race is not won (its outcome stays Running, the stage is not marked won);
//   - WITH the option, the key in the racing phase ends the race as a finish in first place by the race's own rules (`RaceOutcome::Finished`, `finishRank` 0, `finishLap` the laps plus one), the lap times are
//     all above 0 and add up to the race time, and the race is not recorded (`recordedTicks` 0, `recording` fails: no last_race.krpl);
//   - the key before the racing phase (the flyover) is refused and changes nothing;
//   - an opponent already past the line does not take the first place (the key moves the player a ring past the furthest car);
//   - no analysis replay is offered after a key win (the results come straight after the finish); REPLAY chosen on the results list is refused and the results stay (the menus' class in progress is kept), then
//   - the results then run on the menus' Grand Prix runner over a fresh career (the game's initialiser's record): NEXT leaves the results and the career's record has taken the race (its race count, the odometer or the round's best moved).
// Skipped, never passed, without the disc (exit 77). No window, no device.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>

#include "check.h"
#include "core/clock.h"
#include "flow/screen.h"
#include "host/game_results.h"
#include "host/menu_flow_screen.h"
#include "career/new_record.h"
#include "host/menu_pad_driver.h"
#include "host/menu_record_defaults.h"
#include "host/replay_flow_screen.h"
#include "host/menu_setup.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_failure.h"
#include "host/race_modes.h"
#include "host/race_stage.h"
#include "sim/bound_support.h"
#include "sim/course_data.h"
#include "sim/rules_view.h"
#include "sim/race_outcome.h"
#include "sanitizer_budget.h"

int g_failures = 0;

using namespace kamata;

namespace {

class Controls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return now; }
  std::optional<host::ControlState> now = host::ControlState{};
};

class OneRace final : public host::PlayerRaces {
 public:
  explicit OneRace(host::RaceStage& stage) : stage_(stage) {}
  host::RaceStage& stage() override { return stage_; }
  void load(const host::RaceStart&) override {}
  core::Status reload() override { return core::done(); }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  void ended(flow::ScreenExit) override {}

 private:
  host::RaceStage& stage_;
};

// What the race screen did with a race over `ticks` ticks of the key `held` from `from` on (a game mode: 3 is racing; 0, the flyover): the screen's status at the end.
struct RaceRun {
  flow::ScreenStatus status = flow::ScreenStatus::Running;
  std::uint64_t ticks = 0;
  bool pressed = false;
};

RaceRun run(host::PlayerRaceFlowScreen& screen, host::RaceStage& stage, Controls& controls, flow::ScreenContext& context, std::uint64_t& tick, bool press, std::int32_t pressInMode, std::uint64_t limit) {
  RaceRun out;
  while (out.status == flow::ScreenStatus::Running && out.ticks < limit) {
    const sim::Race& race = stage.session().state().race;
    const bool ready = race.gameMode == pressInMode;
    host::ControlState now;
    now.devWin = press && ready;
    out.pressed = out.pressed || now.devWin;
    controls.now = now;
    context.tick = ++tick;
    out.status = screen.step({}, context);
    ++out.ticks;
  }
  return out;
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  auto made = host::makeMenuSetup(options, host::discPath(options), "");
  CHECK(made.ok());
  if (!made.ok()) return 1;
  host::MenuSetup& setup = *made.value;

  // 1. Without the option: the key held through the whole racing phase does nothing.
  {
    const core::CounterClock clock;
    auto race = host::prepareRace(options, host::discPath(options), clock);
    CHECK(race.ok());
    if (!race.ok()) return 1;
    host::RaceStage stage(std::move(race.value), nullptr, true, false);
    OneRace races(stage);
    Controls controls;
    host::RaceFailure failure;
    host::NeverPause never;
    host::PlayerRaceFlowScreen screen(races, controls, failure, never);
    core::LibraryRandomStream random{1};
    std::uint64_t tick = 0;
    flow::ScreenContext context{random};
    const RaceRun ran = run(screen, stage, controls, context, tick, true, sim::kModeRacing, test::forSanitized<std::uint64_t>(1500, 1000));   // (ASan: the racing phase starts at about tick 800; 200 ticks of the held key show it does nothing)
    test::announceShortForm("host_dev_win", "the held key without the option is watched for 200 racing ticks instead of 700");
    std::printf("host_dev_win: without the option: the key pressed %d, %llu ticks, outcome %d\n", ran.pressed ? 1 : 0, static_cast<unsigned long long>(ran.ticks), static_cast<int>(stage.session().outcome()));
    CHECK(ran.pressed);
    CHECK(stage.session().outcome() == sim::RaceOutcome::Running && !stage.devWon() && !failure.any());
  }

  // 2. With the option: refused in the flyover, then a win in the racing phase.
  const core::CounterClock clock;
  auto race = host::prepareRace(options, host::discPath(options), clock);
  CHECK(race.ok());
  if (!race.ok()) return 1;
  host::RaceStage stage(std::move(race.value), nullptr, true, true);
  OneRace races(stage);
  Controls controls;
  host::RaceFailure failure;
  host::NeverPause never;
  host::PlayerRaceFlowScreen screen(races, controls, failure, never);
  career::Record career;
  screen.useRecord(&career);
  core::LibraryRandomStream random{1};
  std::uint64_t tick = 0;
  flow::ScreenContext context{random};
  const RaceRun early = run(screen, stage, controls, context, tick, true, sim::kModeFlyover, 5);   // the key in the flyover: refused
  CHECK(early.pressed && !stage.devWon() && stage.session().outcome() == sim::RaceOutcome::Running);
  RaceRun ran = run(screen, stage, controls, context, tick, true, sim::kModeRacing, 3000);
  const host::RaceSession::ResultsFacts facts = stage.session().resultsFacts();
  std::printf("host_dev_win: with the option: pressed %d, status %d after %llu ticks, outcome %d, rank %u, lap %u of %u, time %u\n", ran.pressed ? 1 : 0, static_cast<int>(ran.status),
              static_cast<unsigned long long>(ran.ticks), static_cast<int>(stage.session().outcome()), facts.finishRank, facts.finishLap, facts.lapCount, facts.raceTime);
  CHECK(ran.status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
  CHECK(stage.devWon() && stage.session().outcome() == sim::RaceOutcome::Finished);
  CHECK(facts.finishRank == 0 && facts.finishLap == facts.lapCount + 1);
  CHECK(facts.winner == 0 && facts.secondFinishLap == 0);   // D1948: a one-player race has no second player's lap word and no two-player winner
  {   // D1948: the facts are the sim's words of the finished race (finishKey 0x1DC0A0C, the best lap's sections 0x1DC0998, the shown sections 0x1DC04B4), and the player's key at the finish is not zero
    const sim::Race& race = stage.session().state().race;
    CHECK(facts.distance == static_cast<std::uint32_t>(race.finishKey[0]) && facts.distance != 0);
    for (std::size_t k = 0; k < 3; ++k) {
      CHECK(facts.sectorsRun[k] == static_cast<std::uint32_t>(race.bestLapSections[k]));
      CHECK(facts.sectorsShown[k] == static_cast<std::uint32_t>(race.bestSectionSpans[k]));
    }
    std::printf("host_dev_win: finishKey %u, sections run %u %u %u, shown %u %u %u\n", facts.distance, facts.sectorsRun[0], facts.sectorsRun[1], facts.sectorsRun[2], facts.sectorsShown[0], facts.sectorsShown[1], facts.sectorsShown[2]);
  }
  {   // A two-player race by hand: the winner is player 1 when its place is not worse (race-flow.md 3); the second player's lap word is finishLap[1]; another mode never names a winner
    auto hand = std::make_unique<sim::SimState>();
    hand->race.raceMode = core::word(core::RaceMode::TwoPlayers);
    hand->race.finishRank[0] = 1;
    hand->race.finishRank[1] = 0;
    hand->race.finishLap[1] = 4;
    hand->race.finishKey[0] = 12345;
    hand->race.bestLapSections[0] = 17733;
    hand->race.bestSectionSpans[1] = 19222;
    const host::RaceSession::ResultsFacts two = host::RaceSession::resultsFactsOf(*hand, sim::RaceConfig{});
    CHECK(two.winner == 1 && two.secondFinishLap == 4 && two.distance == 12345 && two.sectorsRun[0] == 17733 && two.sectorsShown[1] == 19222);
    hand->race.finishRank[0] = 0;
    hand->race.finishRank[1] = 1;
    CHECK(host::RaceSession::resultsFactsOf(*hand, sim::RaceConfig{}).winner == 0);
    hand->race.raceMode = core::word(core::RaceMode::TimeAttack);
    hand->race.finishRank[1] = 0;
    CHECK(host::RaceSession::resultsFactsOf(*hand, sim::RaceConfig{}).winner == 0);
  }
  std::uint32_t sum = 0;
  for (std::uint32_t lap = 0; lap < facts.lapCount; ++lap) {
    CHECK(facts.lapTimes[lap] >= 59000 && facts.lapTimes[lap] <= 61000);   // a minute each: the laps that were not driven (the finish tick counts a frame more in the last one)
    sum += facts.lapTimes[lap];
  }
  CHECK(sum <= facts.raceTime && facts.raceTime < sum + 100 && facts.raceTime > 0);   // the sum of the laps the car finished, and the tick's one frame of the lap after the last (the game's own sum of `lap` laps)
  CHECK(stage.recordedTicks() == 0 && !stage.recording().ok());

  // 2b. The other modes by their slugs: those with a finish by laps are won (first place, a finish by the rules); the others refuse the key and the race goes on.
  struct ModeCase {
    const char* slug;
    bool won;
  };
  for (const ModeCase c : {ModeCase{"oval", true}, ModeCase{"duel", true}, ModeCase{"battle-royal", true}, ModeCase{"time-attack", true}, ModeCase{"free-run", false}, ModeCase{"trial-99", false},
                            ModeCase{"pac-man", false}, ModeCase{"two-players", false}}) {
    host::RaceOptions modeOptions = options;
    modeOptions.mode = host::raceModeIndexOf(c.slug);
    CHECK(modeOptions.mode.has_value());
    const core::CounterClock modeClock;
    auto modeRace = host::prepareRace(modeOptions, host::discPath(modeOptions), modeClock);
    CHECK(modeRace.ok());
    if (!modeRace.ok()) return 1;
    host::RaceStage modeStage(std::move(modeRace.value), nullptr, true, true);
    OneRace modeRaces(modeStage);
    Controls modeControls;
    host::RaceFailure modeFailure;
    host::NeverPause modeNever;
    host::PlayerRaceFlowScreen modeScreen(modeRaces, modeControls, modeFailure, modeNever);
    core::LibraryRandomStream modeRandom{1};
    std::uint64_t modeTick = 0;
    flow::ScreenContext modeContext{modeRandom};
    const RaceRun modeRan = run(modeScreen, modeStage, modeControls, modeContext, modeTick, true, sim::kModeRacing, c.won ? 3000 : 1200);
    const host::RaceSession::ResultsFacts modeFacts = modeStage.session().resultsFacts();
    std::printf("host_dev_win: %s: pressed %d, won %d, outcome %d, rank %u, lap %u of %u\n", c.slug, modeRan.pressed ? 1 : 0, modeStage.devWon() ? 1 : 0, static_cast<int>(modeStage.session().outcome()),
                modeFacts.finishRank, modeFacts.finishLap, modeFacts.lapCount);
    CHECK(modeRan.pressed && !modeFailure.any() && modeStage.devWon() == c.won);
    if (c.won) CHECK(modeStage.session().outcome() == sim::RaceOutcome::Finished && modeFacts.finishRank == 0 && modeFacts.finishLap == modeFacts.lapCount + 1);
    else CHECK(modeStage.session().outcome() == sim::RaceOutcome::Running);
  }

  // 2c. An opponent that is already past the finish line (its key moved a lap and a half forward, in the state, as a test's hand): the player is still first, with the margin of a ring.
  {
    const core::CounterClock aheadClock;
    auto aheadRace = host::prepareRace(options, host::discPath(options), aheadClock);
    CHECK(aheadRace.ok());
    if (!aheadRace.ok()) return 1;
    host::RaceStage aheadStage(std::move(aheadRace.value), nullptr, true, true);
    OneRace aheadRaces(aheadStage);
    Controls aheadControls;
    host::RaceFailure aheadFailure;
    host::NeverPause aheadNever;
    host::PlayerRaceFlowScreen aheadScreen(aheadRaces, aheadControls, aheadFailure, aheadNever);
    core::LibraryRandomStream aheadRandom{1};
    std::uint64_t aheadTick = 0;
    flow::ScreenContext aheadContext{aheadRandom};
    while (aheadStage.session().state().race.gameMode != sim::kModeRacing && aheadTick < 3000) {
      aheadContext.tick = ++aheadTick;
      aheadScreen.step({}, aheadContext);
    }
    auto& aheadState = const_cast<sim::SimState&>(aheadStage.session().state());   // (a test's hand on the state: no API moves a car)
    const std::int32_t ring = sim::CourseView(aheadStage.session().data().course).ring();
    sim::Car& opponent = sim::bound::poolCar(aheadState, static_cast<std::uint32_t>(aheadState.race.allCars[aheadState.race.playerList[0] == aheadState.race.allCars[0] ? 1 : 0]));
    const std::int32_t shift = static_cast<std::int32_t>(aheadStage.session().state().race.lapThreshold) * ring + ring / 2;
    opponent.segmentKey += static_cast<std::uint32_t>(shift);
    opponent.trackKey += static_cast<std::uint32_t>(shift);
    const RaceRun aheadRan = run(aheadScreen, aheadStage, aheadControls, aheadContext, aheadTick, true, sim::kModeRacing, 3000);
    const host::RaceSession::ResultsFacts aheadFacts = aheadStage.session().resultsFacts();
    std::printf("host_dev_win: opponent ahead: status %d, outcome %d, rank %u\n", static_cast<int>(aheadRan.status), static_cast<int>(aheadStage.session().outcome()), aheadFacts.finishRank);
    CHECK(aheadStage.devWon() && aheadStage.session().outcome() == sim::RaceOutcome::Finished && aheadFacts.finishRank == 0);
  }

  // 3. The results over a new entry's career (the game's own initialiser's record): the analysis replay the game shows after every finish (it replays the drive the tape holds, not the jump), then the game's
  // page takes the win: the round's best times are the race's.
  const auto defaults = host::gameRecordDefaultsOf(host::discPath(options));
  CHECK(defaults.ok());
  if (!defaults.ok()) return 1;
  const auto entry = career::make_new_record(defaults.value, {.long_name = "DEV", .short_name = "DEV", .difficulty = 0});
  CHECK(entry.ok());
  if (!entry.ok()) return 1;
  host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = entry.value, .controls = &controls, .screen = "runner_grand_prix", .quiet = true});
  flow::ScreenContext menuContext{random, flow::ScreenExit::Menus, tick};
  menus.step({}, menuContext);
  menus.startRaceWords();
  const career::Record before = menus.record();
  host::GameResults results({.menus = menus, .races = races, .layers = *setup.data->pauseLayers, .failure = failure, .hasReplay = true, .quiet = true});
  // No analysis replay is offered for a won-by-key race (the tape holds the drive as it was: it would play ten minutes of it), so the results follow the finish at once.
  CHECK(!stage.session().replayOffered());
  host::MenuPadDriver pads;
  menuContext.entered = flow::ScreenExit::Finished;
  tick += 5;
  flow::ScreenStatus status = flow::ScreenStatus::Running;
  std::uint64_t t = 0;
  bool replayRefusedStayed = false;
  std::uint64_t replayedAt = 0;
  for (; t < 2000 && status == flow::ScreenStatus::Running; ++t) {
    host::ControlState now{};
    if (t == 40) now.down = true;       // REPLAY (the second row): a race won by the key has none
    if (t == 100) now.confirm = true;
    if (replayedAt != 0 && t == replayedAt + 60) now.up = true;        // back to NEXT
    if (replayedAt != 0 && t == replayedAt + 120) now.confirm = true;
    flow::ScreenInput input;
    input.pads = pads.step(now);
    menuContext.tick = ++tick;
    status = results.step(input, menuContext);
    if (status == flow::ScreenStatus::Done && results.exit() == flow::ScreenExit::Replay && replayedAt == 0) {
      // REPLAY chosen: the replay screen of a key-won race ends at once and the results go on where they were (not the menus' main menu: the class in progress is kept).
      host::ReplayFlowScreen replay(races, controls, failure);
      replayRefusedStayed = replay.step({}, menuContext) == flow::ScreenStatus::Done && !failure.any();
      replayedAt = t;
      menuContext.entered = flow::ScreenExit::Replay;
      status = flow::ScreenStatus::Running;
    }
  }
  const career::Record& after = menus.record();
  std::printf("host_dev_win: results ended at tick %llu exit %d; place %u of %u; races %u -> %u, round 0 best lap %u -> %u, total %u -> %u\n", static_cast<unsigned long long>(t),
              static_cast<int>(results.exit()), results.facts().finishPosition + 1, results.facts().position, before.race_count, after.race_count, before.gp_round_best[0].best_lap,
              after.gp_round_best[0].best_lap, before.gp_round_best[0].best_total, after.gp_round_best[0].best_total);
  CHECK(replayRefusedStayed);
  CHECK(status == flow::ScreenStatus::Done && results.exit() == flow::ScreenExit::Next && !failure.any());
  CHECK(results.facts().finishPosition == 0 && results.facts().lapTimes[0] == facts.lapTimes[0]);
  CHECK(after.race_count == before.race_count + 1 && !(after == before));   // the history rule took the race (`career/rules/history.cpp`)
  // The race's times meet the round's records (`results_gp_standings`, the list's fade-in; the new entry's records are the game's defaults, 3:00.765 for the round and 59.765 for its best lap): the race's total (3:00.0, three
  // laps of a minute) beats the first and becomes the record, the lap (1:00.0) does not beat the second. The points and the class clear are the standings' states after the last round: not run here.
  CHECK(before.gp_round_best[0].best_total > facts.raceTime && after.gp_round_best[0].best_total == facts.raceTime && after.gp_round_best[0].best_lap == before.gp_round_best[0].best_lap);
  return g_failures == 0 ? 0 : 1;
}
