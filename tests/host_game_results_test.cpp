// The game's own results after a race (K8 H4, docs/status/k8/h4.md): `host::GameResults` over the menus' state, after the race screen has run r4 (`KAMATA_R4_REPLAY`) to its own finish with the lap threshold at 0 from
// the start (the same race walk W9c finishes on the oracle; here the place is Kamata's own, 10th as on the oracle). What it shows:
//   - the race's end moves the career's odometer once (`0x2144C0`'s `0x24D008`, D1631's end);
//   - the results' first entry after a finish is the analysis replay (exit `Replay`), and the Replay leads back to the results, which then run (R0, R2, R1 over the race's words: the ordinal, no `Unported`);
//   - RETRY (Cross) ends as `Restart` with a chance spent and the retry flag set (walk W9c proves the screen's own words; this proves the host's wiring);
//   - QUIT GP (Down, Down, Cross, Up, Cross, the leave) ends as `Next` with the block at the runner's state 0x11, and the menus' next tick enters the main menu (the runner's hand-back, written from the decompile);
//   - REPLAY (Down, Cross: R2's unported fade) ends as `Replay`.
// The race's own end is checked on the same run (what host_race_finish showed): the end begins about 240 ticks before the screen's, the stage has recorded every tick, no lap is run, the Replay is offered, plays
// with the listener stored every tick and leaves the race's ticks as they were; and a race ended by the pause menu's quit offers no Replay.
// The results' picture is a frame with calls on every tick. Skipped, never passed, without the disc or the variable (exit 77). No window, no device.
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
#include "host/game_replay_overlay.h"
#include "host/game_results.h"
#include "host/menu_flow_screen.h"
#include "host/replay_flow_screen.h"
#include "host/menu_layers.h"
#include "host/menu_pad_driver.h"
#include "host/menu_setup.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_failure.h"
#include "host/race_stage.h"
#include "host/race_start.h"
#include "render/menu/menu_layer.h"
#include "sim/pad_input.h"
#include "sim/pause_choice.h"
#include "sim/race_outcome.h"
#include "sim/silent_listener.h"
#include "sanitizer_budget.h"
#include "ui/menu/kit/menu_state.h"

int g_failures = 0;

using namespace kamata;

namespace {

class Controls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return now; }
  std::optional<host::ControlState> now;
};

class ReloadingRace final : public host::PlayerRaces {
 public:
  explicit ReloadingRace(host::RaceStage& stage) : stage_(stage) {}
  host::RaceStage& stage() override { return stage_; }
  void load(const host::RaceStart&) override {}
  core::Status reload() override {
    ++reloads;
    return core::done();
  }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  void ended(flow::ScreenExit) override {}
  int reloads = 0;

 private:
  host::RaceStage& stage_;
};

// The recording with its start block's lap threshold set to `laps`, carried on with idle pads to `length` ticks (the last record with no button down and no pause choice).
bool prepared(const std::string& source, std::int32_t laps, std::size_t length, const std::string& path) {
  const auto bytes = host::readFileBytes(source);
  if (!bytes.ok()) return false;
  auto replay = core::decodeReplay(bytes.value);
  if (!replay.ok()) return false;
  auto start = host::decodeRaceStart(replay.value.header.race_start);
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

std::uint32_t prefixHalf(const ui::menu::MenuState& state, std::uint32_t address) {
  const std::uint32_t word = state.outside[ui::menu::outside_word::kRecordPrefix + (address - 0x1E2D100) / 4];
  return (word >> ((address & 2u) * 8u)) & 0xFFFFu;
}

struct Tap {
  std::uint64_t tick;   // the results' own tick
  host::ControlState controls;
};

struct Case {
  const char* name;
  std::vector<Tap> taps;
  flow::ScreenExit want;
};

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const char* r4 = std::getenv("KAMATA_R4_REPLAY");
  if (host::discPath(options).empty() || r4 == nullptr || *r4 == 0 || !std::filesystem::exists(r4)) {   // (the build's default names a file under KAMATA_RP_DIR, which may not be there)
    std::printf("no disc or no KAMATA_R4_REPLAY file: skipped\n");
    return 77;
  }
  const std::string file = (std::filesystem::temp_directory_path() / "kamata_h4_results.krpl").string();
  CHECK(prepared(r4, 0, 2000, file));
  options.replay = file;
  auto made = host::makeMenuSetup(options, host::discPath(options), "");
  CHECK(made.ok());
  if (!made.ok()) return 1;
  host::MenuSetup& setup = *made.value;

  host::ControlState down, up, confirm;
  down.down = true;
  up.up = true;
  confirm.confirm = true;
  const std::vector<Case> cases = {{"RETRY", {{100, confirm}}, flow::ScreenExit::Restart},
                                   {"QUIT GP", {{40, down}, {70, down}, {100, confirm}, {160, up}, {200, confirm}}, flow::ScreenExit::Next},
                                   {"REPLAY", {{40, down}, {100, confirm}}, flow::ScreenExit::Replay}};
  test::announceShortForm("host_game_results", "the overlay's layer is built on every replay tick of the RETRY case only (the other cases count the ticks the overlay is present)");
  for (const Case& c : cases) {
    // Building the overlay's layer on each of the replay's ~900 ticks is most of a case under ASan; one case builds it, the others run the same replay without it.
    const bool buildsOverlay = !test::kSanitized || c.want == flow::ScreenExit::Restart;
    const core::CounterClock clock;
    auto race = host::prepareRace(options, host::discPath(options), clock);
    CHECK(race.ok());
    if (!race.ok()) return 1;
    host::RaceStage stage(std::move(race.value), nullptr, true);
    ReloadingRace races(stage);
    Controls controls;
    host::RaceFailure failure;
    host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = career::Record{}, .controls = &controls, .screen = "runner_grand_prix", .quiet = true});
    core::LibraryRandomStream random{1};
    std::uint64_t tick = 0;
    flow::ScreenContext context{random, flow::ScreenExit::Menus, tick};
    menus.step({}, context);   // the menus' first tick: the runner (state 0, then the class and round list)
    menus.startRaceWords();    // the menus' race choice (the runner's states 6 and 8)
    const std::uint32_t distanceBefore = menus.record().career_distance;

    // The race to its finish, with the record lent for the odometer.
    host::NeverPause never;
  host::PlayerRaceFlowScreen screen(races, controls, failure, never);
    screen.useRecord(&menus.record());
    flow::ScreenStatus status = flow::ScreenStatus::Running;
    std::uint64_t modeFiveFrom = 0;
    while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
      context.tick = ++tick;
      status = screen.step({}, context);
      if (modeFiveFrom == 0 && stage.session().state().race.gameMode >= 4) modeFiveFrom = stage.ticks();   // the tick the race says its own end began
    }
    CHECK(status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
    CHECK(menus.record().career_distance > distanceBefore);
    // The race's end as the stage holds it (these were host_race_finish's checks): every tick recorded, the outcome a finish with no lap run (the laps being 0, the finish is at the race's first check), the
    // 240 ticks of the race's own end (race-flow.md 1), and the Replay offered to the player.
    CHECK(stage.closed() && stage.recordedTicks() == stage.ticks());
    CHECK(stage.session().outcome() == sim::RaceOutcome::Finished);
    CHECK(modeFiveFrom != 0 && stage.ticks() - modeFiveFrom >= 230 && stage.ticks() - modeFiveFrom <= 250);
    const host::RaceSession::ResultsFacts finish = stage.session().resultsFacts();
    CHECK(finish.finishRank < 14 && finish.finishLap <= 1);
    CHECK(stage.session().replayOffered());
    const std::uint64_t raceTicks = stage.ticks();
    const std::size_t recordedTicks = stage.recordedTicks();

    host::GameResults results({.menus = menus, .races = races, .layers = *setup.data->pauseLayers, .failure = failure, .hasReplay = true, .quiet = true});
    // The entry after a finish: the analysis replay first.
    context.entered = flow::ScreenExit::Finished;
    context.tick = tick += 5;
    CHECK(results.step({}, context) == flow::ScreenStatus::Done && results.exit() == flow::ScreenExit::Replay);
    CHECK(results.facts().position == 14 && results.facts().finishPosition < 14 && results.facts().lapCount == 0);
    host::ReplayFlowScreen replay(races, controls, failure);
    host::GameReplayOverlay overlay({.menus = menus, .layers = *setup.data->pauseLayers});
    replay.useOverlay(&overlay);   // K8 RP: the game's overlay over the replay
    context.entered = flow::ScreenExit::Replay;
    std::uint64_t replayTicks = 0, overlaid = 0, overlayQuads = 0, notDrawn = 0, unresolved = 0, listenerTicks = 0, listenerApart = 0;
    bool more = true;
    do {
      context.tick = ++tick;
      ++replayTicks;
      more = replay.step({}, context) == flow::ScreenStatus::Running;
      if (replayTicks == 5) CHECK(stage.startReplay(std::nullopt).kind == host::TickKind::Refused && !stage.session().replayOffered());   // not started twice, and not offered while it plays
      // Playtest 4, 1 (D1955 (e)): every tick of the handler stores the listener the cars' sound hears next (`0x2169E0(0, 0)`'s silent branch, after the replay camera): the camera's eye during a shot, else the first place's
      // car. (This proves the wiring; the rule itself against the game is `demo_camera_lockstep --listener`.)
      if (more && stage.session().replayPlaying() && replayTicks > 1) {
        const sim::ViewRun& view = stage.session().viewRun();
        sim::ListenerPose expected;
        sim::storeSilentListenerPose(expected, stage.session().state(), view.camera, view.demo);
        const sim::ListenerPose& stored = view.camera.listener;
        ++listenerTicks;
        const auto same = [](const core::Vec4& a, const core::Vec4& b) { return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w; };
        if (!(same(stored.position, expected.position) && same(stored.direction, expected.direction) && same(stored.velocity, expected.velocity))) ++listenerApart;
      }
      // Every replay tick after the start draws the overlay over the race: its layer has quads and leaves no call undrawn but its tail packet (`0x25FFB4`: four register writes, TEX1, ALPHA, TEST and ZBUF of
      // the second context, which draw nothing; the pause's tail is counted the same way) and, at its first tick, the panel at scale 0 (the counter's 0 over 24: a sprite of no size), and no text unresolved but
      // the exit line on the two ticks it is typed to nothing (the counter's 0x18 and 0x19).
      if (const host::MenuScenePicture* overlay = replay.race().gameOverlay) {
        ++overlaid;
        if (buildsOverlay) {
          const render::menu::MenuLayerResult built = overlay->layers->build(*overlay->frame, 640.0f);
          overlayQuads += built.layer.quads.size();
          for (const auto& [primitive, count] : built.stats.notDrawn) {
            const std::size_t expected = primitive == static_cast<std::uint8_t>(view::MenuPrimitive::DirectPacket) ? (overlaid == 1 ? 2 : 1) : 0;
            const std::size_t odd = count > expected ? count - expected : 0;
            if (odd != 0) std::printf("host_game_results: overlay tick %llu: %zu calls of primitive %u not drawn\n", static_cast<unsigned long long>(overlaid), odd, static_cast<unsigned>(primitive));
            notDrawn += odd;
          }
          unresolved += built.stats.unresolvedText + built.stats.glyphsOutOfRange + built.stats.fillsWithoutRectangle;
        }
      }
    } while (more && replayTicks < 20000);
    std::printf("host_game_results: %s: the overlay drew on %llu of %llu replay ticks (%llu quads; %llu calls not drawn besides the tail, %llu texts unresolved)\n", c.name,
                static_cast<unsigned long long>(overlaid), static_cast<unsigned long long>(replayTicks), static_cast<unsigned long long>(overlayQuads), static_cast<unsigned long long>(notDrawn),
                static_cast<unsigned long long>(unresolved));
    CHECK(!failure.any());
    CHECK(overlaid + 1 == replayTicks);
    if (buildsOverlay) CHECK(overlayQuads > 0 && notDrawn == 0 && unresolved == 2);
    std::printf("host_game_results: %s: replay listener: %llu handler ticks, %llu apart from the silent branch's pose\n", c.name, static_cast<unsigned long long>(listenerTicks), static_cast<unsigned long long>(listenerApart));
    CHECK(listenerTicks > 100 && listenerApart == 0);
    CHECK(!stage.session().replayPlaying() && replayTicks > 100 && replayTicks < 20000);
    CHECK(replay.exit() == flow::ScreenExit::Replay);
    CHECK(stage.ticks() == raceTicks && stage.recordedTicks() == recordedTicks);   // the replay's ticks are not the race's: the recording and the tick count stay what the race made
    CHECK(stage.session().replayOffered() && stage.session().replayStartable());   // back at the results, the choice is offered again (the finish and the mechanism's rule together)

    // Back at the results: the game's page, with the script's taps.
    host::MenuPadDriver pads;
    context.entered = flow::ScreenExit::Replay;
    tick += 3;
    status = flow::ScreenStatus::Running;
    std::uint64_t t = 0;
    bool calls = true;
    for (; t < 1000 && status == flow::ScreenStatus::Running; ++t) {
      host::ControlState now{};
      for (const Tap& tap : c.taps)
        if (tap.tick == t) now = tap.controls;
      flow::ScreenInput input;
      input.pads = pads.step(now);
      context.tick = ++tick;
      status = results.step(input, context);
      if (status == flow::ScreenStatus::Running) calls = calls && !menus.frame().calls.empty();   // (an `Unported` tick draws nothing: R0 withdraws its calls)
    }
    std::printf("host_game_results: %s: the analysis replay %llu ticks, then the results ended at their tick %llu with exit %d (wanted %d); place %u of %u; odometer %u\n", c.name,
                static_cast<unsigned long long>(replayTicks), static_cast<unsigned long long>(t), static_cast<int>(results.exit()), static_cast<int>(c.want), results.facts().finishPosition + 1,
                results.facts().position, menus.record().career_distance);
    CHECK(status == flow::ScreenStatus::Done && results.exit() == c.want && calls && !failure.any());
    const ui::menu::MenuState& state = menus.state();
    if (c.want == flow::ScreenExit::Restart) {
      CHECK(races.reloads == 1 && prefixHalf(state, 0x1E2D140) == 2 && prefixHalf(state, 0x1E2D142) == 1);
    }
    if (c.want == flow::ScreenExit::Next) {
      CHECK(state.block[ui::menu::word::kState] == 0x11 && state.block[ui::menu::blockIndex(0x1E30870)] == 1);
      context.entered = flow::ScreenExit::Next;
      context.tick = tick += 3;
      menus.step({}, context);   // the menus again: the runner's state 0x11 enters the main menu
      CHECK(menus.state().block[ui::menu::word::kGroup] == 2 && menus.state().block[ui::menu::word::kScreen] == 4);
      std::printf("host_game_results: after QUIT GP the menus are at group %u screen %u\n", menus.state().block[ui::menu::word::kGroup], menus.state().block[ui::menu::word::kScreen]);
    }
  }

  // A race that ends WITHOUT a finish (the pause menu's quit; host_race_finish's last case): the race has been left and its tape has begun, so the Replay could start (`replayStartable`), but the results do not
  // offer it (a time-up, a retire and a quit have no REPLAY: the offer is the finish's) and the stage refuses to start it.
  {
    const std::string quitPath = (std::filesystem::temp_directory_path() / "kamata_h4_results_quit.krpl").string();
    if (!preparedQuit(r4, quitPath)) return 1;
    host::RaceOptions quitOptions = options;
    quitOptions.replay = quitPath;
    const core::CounterClock clock;
    auto quitRace = host::prepareRace(quitOptions, host::discPath(quitOptions), clock);
    CHECK(quitRace.ok());
    if (!quitRace.ok()) {
      std::printf("%s\n", quitRace.error.c_str());
      return 1;
    }
    host::RaceStage quitStage(std::move(quitRace.value), nullptr, true);
    host::TickKind last = host::TickKind::Stepped;
    while (quitStage.session().outcome() == sim::RaceOutcome::Running && last == host::TickKind::Stepped && quitStage.ticks() < quitStage.source().ticks()) last = quitStage.tick(std::nullopt, std::nullopt).kind;
    std::printf("host_game_results: the race that is quit ended after %llu ticks (outcome %d)\n", static_cast<unsigned long long>(quitStage.ticks()), static_cast<int>(quitStage.session().outcome()));
    CHECK(quitStage.session().outcome() == sim::RaceOutcome::Quit);
    CHECK(!quitStage.session().replayOffered());
    CHECK(quitStage.session().replayStartable());
    CHECK(quitStage.startReplay(std::nullopt).kind == host::TickKind::Refused && !quitStage.session().replayPlaying());
    std::filesystem::remove(quitPath);
  }

  // K8 R8: a normal Grand Prix race of three laps (the owner's drive, `KAMATA_OWNER_K5_REPLAY`, 1st of 14, as it is: no lap threshold changed) reaches the game's results after its analysis replay: the lap rows are
  // drawn (no `Unported` on any tick, where before R8 the first tick fell back to the main menu), and Cross on NEXT Rd. ends as `Next` with the round passed. Skipped without the variable or the file.
  const char* owner = std::getenv("KAMATA_OWNER_K5_REPLAY");
  if (owner != nullptr && *owner != 0 && std::filesystem::exists(owner)) {
    host::RaceOptions ownerOptions = options;
    ownerOptions.replay = owner;
    const core::CounterClock clock;
    auto race = host::prepareRace(ownerOptions, host::discPath(ownerOptions), clock);
    CHECK(race.ok());
    if (!race.ok()) return 1;
    host::RaceStage stage(std::move(race.value), nullptr, true);
    ReloadingRace races(stage);
    Controls controls;
    host::RaceFailure failure;
    host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = career::Record{}, .controls = &controls, .screen = "runner_grand_prix", .quiet = true});
    core::LibraryRandomStream random{1};
    std::uint64_t tick = 0;
    flow::ScreenContext context{random, flow::ScreenExit::Menus, tick};
    menus.step({}, context);
    menus.startRaceWords();
    host::NeverPause never;
  host::PlayerRaceFlowScreen screen(races, controls, failure, never);
    screen.useRecord(&menus.record());
    flow::ScreenStatus status = flow::ScreenStatus::Running;
    while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
      context.tick = ++tick;
      status = screen.step({}, context);
    }
    CHECK(status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
    host::GameResults results({.menus = menus, .races = races, .layers = *setup.data->pauseLayers, .failure = failure, .hasReplay = true, .quiet = true});
    context.entered = flow::ScreenExit::Finished;
    context.tick = tick += 5;
    CHECK(results.step({}, context) == flow::ScreenStatus::Done && results.exit() == flow::ScreenExit::Replay);
    CHECK(results.facts().lapCount == 3 && results.facts().modeSub == 4 && results.facts().finishPosition == 0 && results.facts().course == 2);
    CHECK(results.facts().lapTimes[0] == 56206 && results.facts().lapTimes[1] == 53643 && results.facts().lapTimes[2] == 53987);
    host::ReplayFlowScreen replay(races, controls, failure);
    context.entered = flow::ScreenExit::Replay;
    std::uint64_t replayTicks = 0;
    do {
      context.tick = ++tick;
      ++replayTicks;
    } while (replay.step({}, context) == flow::ScreenStatus::Running && replayTicks < 20000);
    host::MenuPadDriver pads;
    context.entered = flow::ScreenExit::Replay;
    tick += 3;
    status = flow::ScreenStatus::Running;
    std::uint64_t t = 0;
    bool calls = true;
    for (; t < 1000 && status == flow::ScreenStatus::Running; ++t) {
      host::ControlState now{};
      if (t == 150) now = confirm;
      flow::ScreenInput input;
      input.pads = pads.step(now);
      context.tick = ++tick;
      status = results.step(input, context);
      if (status == flow::ScreenStatus::Running) calls = calls && !menus.frame().calls.empty();
    }
    std::printf("host_game_results: the owner's three laps: the analysis replay %llu ticks, then the results ended at their tick %llu with exit %d; place %u of %u, laps %u\n",
                static_cast<unsigned long long>(replayTicks), static_cast<unsigned long long>(t), static_cast<int>(results.exit()), results.facts().finishPosition + 1, results.facts().position,
                results.facts().lapCount);
    CHECK(status == flow::ScreenStatus::Done && results.exit() == flow::ScreenExit::Next && calls && !failure.any());
  } else {
    std::printf("host_game_results: no KAMATA_OWNER_K5_REPLAY: the three-lap case skipped\n");
  }
  return g_failures == 0 ? 0 : 1;
}
