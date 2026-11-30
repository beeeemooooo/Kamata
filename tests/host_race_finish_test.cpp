// What this test shows, exactly (src/host/player_race_flow_screen.h, replay_flow_screen.h, `RaceSession::resultsFacts`; race-flow-host.md 1, 2 and 7): the race screen steps r4 (the race recorded on the oracle's own executable,
// `KAMATA_R4_REPLAY`, 3,470 ticks) to the race's own end with **the lap threshold at 0 from the start**, and the session holds the facts the game's results read. The race says its end
// at tick 1,395 (observed, place 10) and the screen ends `Finished` after the 240 ticks of the race's own end; **no lap is driven** (`lapsDone == 0`, so the results have no lap times), the race is a `SingleRace` and there is **no
// `flow::Flow` object**: `Finished` leading to the results mode is covered by `flow_unit` and `host_flow_second_race`. What differs from the oracle's finish recordings (`k5-finish-a`, BASELINES "K5-A"
// and "K6 M0"), which poked the hub's lap threshold to 0 in the middle of the race, at tick 4,000: the end comes at tick 1,395 and not 4,001, in another place, and with no lap run; a poke cannot be made in the host, which has the
// start block only. A driven finish with lap times needs a driver (K6's bots) or a recording of a finished lap. Nothing is forced inside `src/`. The stage has recorded every tick it ran. Skipped, never passed, without the disc or
// the variable (exit 77). No window, no device.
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
#include "host/replay_flow_screen.h"
#include "host/race_start.h"
#include "sim/pad_input.h"
#include "sim/pause_choice.h"
#include "sim/race_outcome.h"
#include "sim/silent_listener.h"

int g_failures = 0;

using namespace kamata;

namespace {

class NoControls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return none; }
  std::optional<host::ControlState> none;   // the pads come from the recording
};

// The pads of a screen that reads them (the results, the replay): whatever the test sets for the tick.
class ScriptedControls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return now; }
  std::optional<host::ControlState> now;
};

// The recording with its start block's lap threshold set to `laps`, carried on with idle pads to `length` ticks (the last record with no button down and no pause choice), written to `path`.
bool prepared(const std::string& source, std::int32_t laps, std::size_t length, const std::string& path) {
  const auto bytes = host::readFileBytes(source);
  CHECK(bytes.ok());
  if (!bytes.ok()) return false;
  auto replay = core::decodeReplay(bytes.value);
  CHECK(replay.ok());
  if (!replay.ok()) return false;
  auto start = host::decodeRaceStart(replay.value.header.race_start);
  CHECK(start.ok());
  if (!start.ok()) return false;
  start.value.config.lapThreshold = laps;
  replay.value.header.race_start = host::encodeRaceStart(start.value);
  const std::size_t own = replay.value.header.tick_record_size, record = replay.value.header.record_size;
  while (replay.value.tickCount() < length) {
    std::vector<std::uint8_t> last(replay.value.inputs.end() - static_cast<std::ptrdiff_t>(replay.value.tickBytes()), replay.value.inputs.end());
    for (std::size_t i = 0; i < own; ++i) last[i] = 0;
    for (std::size_t port = 0; port < replay.value.header.port_count; ++port) last[own + port * record + 2] = last[own + port * record + 3] = 0;
    replay.value.inputs.insert(replay.value.inputs.end(), last.begin(), last.end());
  }
  const auto encoded = core::encodeReplay(replay.value);
  CHECK(encoded.ok());
  return encoded.ok() && host::writeFileBytes(path, encoded.value).ok();
}

// The recording as it is, followed by a race that ends without a finish: one record with player 0's Start down (the race pauses at its end) and one with the pause menu's choice Quit (the paused tick leaves).
// A file that records no pause choice is given a byte for it on every tick first (none). Written to `path`.
bool preparedQuit(const std::string& source, const std::string& path) {
  const auto bytes = host::readFileBytes(source);
  CHECK(bytes.ok());
  if (!bytes.ok()) return false;
  auto replay = core::decodeReplay(bytes.value);
  CHECK(replay.ok());
  if (!replay.ok()) return false;
  core::Replay& r = replay.value;
  if (r.header.tick_record_size == 0) {
    const std::size_t was = r.tickBytes(), ticks = r.tickCount();
    std::vector<std::uint8_t> widened;
    for (std::size_t t = 0; t < ticks; ++t) {
      widened.push_back(0);
      widened.insert(widened.end(), r.inputs.begin() + static_cast<std::ptrdiff_t>(t * was), r.inputs.begin() + static_cast<std::ptrdiff_t>((t + 1) * was));
    }
    r.inputs = std::move(widened);
    r.header.tick_record_size = 1;
  }
  const std::size_t own = r.header.tick_record_size, record = r.header.record_size;
  std::vector<std::uint8_t> idle(r.inputs.end() - static_cast<std::ptrdiff_t>(r.tickBytes()), r.inputs.end());
  for (std::size_t i = 0; i < own; ++i) idle[i] = 0;
  for (std::size_t port = 0; port < r.header.port_count; ++port) idle[own + port * record + 2] = idle[own + port * record + 3] = 0;
  std::vector<std::uint8_t> start = idle, quit = idle;
  start[own + 3] = static_cast<std::uint8_t>(sim::kPadStartButton >> 8);   // player 0's held buttons, high byte
  quit[0] = static_cast<std::uint8_t>(sim::PauseChoice::Quit);
  r.inputs.insert(r.inputs.end(), start.begin(), start.end());
  r.inputs.insert(r.inputs.end(), quit.begin(), quit.end());
  const auto encoded = core::encodeReplay(r);
  CHECK(encoded.ok());
  return encoded.ok() && host::writeFileBytes(path, encoded.value).ok();
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const char* r4 = std::getenv("KAMATA_R4_REPLAY");
  if (host::discPath(options).empty() || r4 == nullptr || *r4 == 0) {
    std::printf("no disc or no KAMATA_R4_REPLAY: skipped\n");
    return 77;
  }
  const std::string oneLap = (std::filesystem::temp_directory_path() / "kamata_r4_finish.krpl").string();
  if (!prepared(r4, 0, 2000, oneLap)) return 1;
  options.replay = oneLap;
  const core::CounterClock clock;
  auto race = host::prepareRace(options, host::discPath(options), clock);
  CHECK(race.ok());
  if (!race.ok()) {
    std::printf("%s\n", race.error.c_str());
    return 1;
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
  std::uint64_t modeFiveFrom = 0;
  while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
    status = screen.step({}, context);
    if (modeFiveFrom == 0 && stage.session().state().race.gameMode >= 4) modeFiveFrom = stage.ticks();   // the tick the race says its own end began
  }
  std::printf("the race screen ended (status %d) after %llu ticks, the end began at tick %llu\n", static_cast<int>(status), static_cast<unsigned long long>(stage.ticks()), static_cast<unsigned long long>(modeFiveFrom));
  CHECK(status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
  CHECK(stage.closed() && stage.recordedTicks() == stage.ticks());
  CHECK(stage.session().outcome() == sim::RaceOutcome::Finished);
  CHECK(modeFiveFrom != 0 && stage.ticks() - modeFiveFrom >= 230 && stage.ticks() - modeFiveFrom <= 250);   // the race shows 240 ticks of its own end (race-flow.md 1)

  const host::RaceSession::ResultsFacts facts = stage.session().resultsFacts();
  std::printf("results: place %u, lap word %u of %u, race time %u ms\n", facts.finishRank + 1, facts.finishLap, facts.lapCount, facts.raceTime);
  CHECK(stage.session().outcome() == sim::RaceOutcome::Finished && facts.finishRank < 14 && facts.finishLap <= 1);   // no lap was run: the finish is at the race's first check, the laps being 0

  // K6 H1c (D1126): the results offer the Replay, the player chooses it (the results' choice is `askReplay`), the replay plays the race from the tape to its end and the race's facts are as they were.
  CHECK(stage.session().replayOffered());
  ScriptedControls pads;
  host::ReplayFlowScreen replayScreen(races, pads, failure);
  stage.askReplay(true);

  const std::uint64_t raceTicks = stage.ticks();
  const std::size_t recorded = stage.recordedTicks();
  flow::ScreenContext fromResults{random};
  fromResults.entered = flow::ScreenExit::Replay;
  pads.now = host::ControlState{};
  std::uint64_t replayTicks = 0, listenerTicks = 0, listenerApart = 0;
  flow::ScreenStatus playing = flow::ScreenStatus::Running;
  while (playing == flow::ScreenStatus::Running && replayTicks < 4000) {
    playing = replayScreen.step({}, fromResults);
    ++replayTicks;
    if (replayTicks == 5) CHECK(stage.startReplay(std::nullopt).kind == host::TickKind::Refused && !stage.session().replayOffered());   // not started twice, and not offered while it plays
    // Playtest 4, 1 (D1955 (e)): every tick of the handler stores the listener the cars' sound hears next (`0x2169E0(0, 0)`'s silent branch, after the replay camera): the camera's eye during a shot, else the first place's car.
    // Before the fix the replay kept the race camera's last pose, so the engines were heard from where the race ended. (This proves the wiring; the rule itself against the game is `demo_camera_lockstep --listener`.)
    if (playing == flow::ScreenStatus::Running && stage.session().replayPlaying() && replayTicks > 1) {
      const sim::ViewRun& view = stage.session().viewRun();
      sim::ListenerPose expected;
      sim::storeSilentListenerPose(expected, stage.session().state(), view.camera, view.demo);
      const sim::ListenerPose& stored = view.camera.listener;
      ++listenerTicks;
      const auto same = [](const core::Vec4& a, const core::Vec4& b) { return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w; };
      if (!(same(stored.position, expected.position) && same(stored.direction, expected.direction) && same(stored.velocity, expected.velocity))) ++listenerApart;
    }
  }
  std::printf("replay listener: %llu handler ticks, %llu apart from the silent branch's pose\n", static_cast<unsigned long long>(listenerTicks), static_cast<unsigned long long>(listenerApart));
  CHECK(listenerTicks > 100 && listenerApart == 0);
  std::printf("the replay played %llu ticks after the race's %llu (failure: %s)\n", static_cast<unsigned long long>(replayTicks), static_cast<unsigned long long>(raceTicks), failure.any() ? failure.message().c_str() : "none");
  CHECK(playing == flow::ScreenStatus::Done && !failure.any() && replayScreen.exit() == flow::ScreenExit::Replay);
  CHECK(!stage.session().replayPlaying());
  CHECK(replayTicks > 100 && replayTicks < 4000);
  CHECK(stage.ticks() == raceTicks && stage.recordedTicks() == recorded);   // the replay's ticks are not the race's: the recording and the tick count stay what the race made

  CHECK(stage.session().replayOffered());   // back at the results, the choice is offered again
  CHECK(stage.session().replayStartable());   // the offer is the finish and the mechanism's rule together
  std::filesystem::remove(oneLap);

  // A race that ends WITHOUT a finish (the pause menu's quit): the race has been left and its tape has begun, so the Replay could start (`replayStartable`), but the results do not offer it (a time-up, a retire and a
  // quit have no REPLAY: the offer is the finish's) and the stage refuses to start it.
  const std::string quitPath = (std::filesystem::temp_directory_path() / "kamata_r4_quit.krpl").string();
  if (!preparedQuit(r4, quitPath)) return 1;
  options.replay = quitPath;
  auto quitRace = host::prepareRace(options, host::discPath(options), clock);
  CHECK(quitRace.ok());
  if (!quitRace.ok()) {
    std::printf("%s\n", quitRace.error.c_str());
    return 1;
  }
  host::RaceStage quitStage(std::move(quitRace.value), nullptr, true);
  host::TickKind last = host::TickKind::Stepped;
  while (quitStage.session().outcome() == sim::RaceOutcome::Running && last == host::TickKind::Stepped && quitStage.ticks() < quitStage.source().ticks()) last = quitStage.tick(std::nullopt, std::nullopt).kind;
  std::printf("the race that is quit ended after %llu ticks (outcome %d)\n", static_cast<unsigned long long>(quitStage.ticks()), static_cast<int>(quitStage.session().outcome()));
  CHECK(quitStage.session().outcome() == sim::RaceOutcome::Quit);
  CHECK(!quitStage.session().replayOffered());
  CHECK(quitStage.session().replayStartable());
  CHECK(quitStage.startReplay(std::nullopt).kind == host::TickKind::Refused && !quitStage.session().replayPlaying());
  std::filesystem::remove(quitPath);
  return g_failures == 0 ? 0 : 1;
}
