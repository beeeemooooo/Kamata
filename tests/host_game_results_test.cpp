// The game's own results after a race (K8 H4, docs/status/k8/h4.md): `host::GameResults` over the menus' state, after the race screen has run r4 (`KAMATA_R4_REPLAY`) to its own finish with the lap threshold at 0 from
// the start (the same race walk W9c finishes on the oracle; here the place is Kamata's own, 10th as on the oracle). What it shows:
//   - the race's end moves the career's odometer once (`0x2144C0`'s `0x24D008`, D1631's end);
//   - the results' first entry after a finish is the analysis replay (exit `Replay`), and the Replay leads back to the results, which then run (R0, R2, R1 over the race's words: the ordinal, no `Unported`);
//   - RETRY (Cross) ends as `Restart` with a chance spent and the retry flag set (walk W9c proves the screen's own words; this proves the host's wiring);
//   - QUIT GP (Down, Down, Cross, Up, Cross, the leave) ends as `Next` with the block at the runner's state 0x11, and the menus' next tick enters the main menu (the runner's hand-back, written from the decompile);
//   - REPLAY (Down, Cross: R2's unported fade) ends as `Replay`.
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

// The recording with its start block's lap threshold set to `laps`, carried on with idle pads to `length` ticks (as host_race_finish_test.cpp).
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
  if (host::discPath(options).empty() || r4 == nullptr || *r4 == 0) {
    std::printf("no disc or no KAMATA_R4_REPLAY: skipped\n");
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
  for (const Case& c : cases) {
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
    while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
      context.tick = ++tick;
      status = screen.step({}, context);
    }
    CHECK(status == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Finished && !failure.any());
    CHECK(menus.record().career_distance > distanceBefore);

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
    std::uint64_t replayTicks = 0, overlaid = 0, overlayQuads = 0, notDrawn = 0, unresolved = 0;
    bool more = true;
    do {
      context.tick = ++tick;
      ++replayTicks;
      more = replay.step({}, context) == flow::ScreenStatus::Running;
      // Every replay tick after the start draws the overlay over the race: its layer has quads and leaves no call undrawn but its tail packet (`0x25FFB4`: four register writes, TEX1, ALPHA, TEST and ZBUF of
      // the second context, which draw nothing; the pause's tail is counted the same way) and, at its first tick, the panel at scale 0 (the counter's 0 over 24: a sprite of no size), and no text unresolved but
      // the exit line on the two ticks it is typed to nothing (the counter's 0x18 and 0x19).
      if (const host::MenuScenePicture* overlay = replay.race().gameOverlay) {
        ++overlaid;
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
    } while (more && replayTicks < 20000);
    std::printf("host_game_results: %s: the overlay drew on %llu of %llu replay ticks (%llu quads; %llu calls not drawn besides the tail, %llu texts unresolved)\n", c.name,
                static_cast<unsigned long long>(overlaid), static_cast<unsigned long long>(replayTicks), static_cast<unsigned long long>(overlayQuads), static_cast<unsigned long long>(notDrawn),
                static_cast<unsigned long long>(unresolved));
    CHECK(!failure.any());
    CHECK(overlaid + 1 == replayTicks && overlayQuads > 0 && notDrawn == 0 && unresolved == 2);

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
