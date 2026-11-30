// Playtest 4 (O4): the Grand Prix's standings and points page reached with no race (host/results_jump.h), over the owner's disc. The menus' state the oracle's `pt4-trophy` run had at its NEXT press (class 0, round 3,
// the round won in first place) is stepped through the results' own states with the player's Cross pressed once:
//   - the round list (state 0xB) runs, NEXT passes it, the loads (0xE) and the points page (0xF) follow, with no `Unported` and no exit before the page;
//   - the page's tick draws the class's trophy: a `ResultsTrophy` scene request whose model `menuAwardIndices` names, and a camera request, with the awards-only plan `menuTickPlan` makes of it;
//   - the career took the win (the class's done flag, the progress moved to class 1).
// Skipped (77) without KAMATA_DISC_FOLDER. No window, no device.
#include <cstdint>
#include <cstdio>
#include <optional>

#include "check.h"
#include "core/library_random.h"
#include "flow/screen.h"
#include "host/menu_flow_screen.h"
#include "host/menu_scene_facts.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/results_jump.h"
#include "ui/menu/kit/menu_state.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint32_t kList = 0xB, kLoads = 0xE, kPoints = 0xF;
constexpr std::uint64_t kNextAt = 60, kLimit = 4000;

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

  host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = career::Record{}, .screen = "runner_grand_prix", .quiet = true});
  core::LibraryRandomStream random{1};
  std::uint64_t flowTick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, flowTick};
  menus.step({}, context);
  auto jumped = host::ResultsJump::make(menus, *setup.data->pauseLayers, host::ResultsScene::Standings);
  CHECK(jumped.ok());
  if (!jumped.ok()) return 1;
  host::ResultsJump& jump = *jumped.value;

  host::ControlState cross;
  cross.confirm = true;
  bool listSeen = false, loadsSeen = false;
  std::uint64_t pointsAt = 0;
  for (std::uint64_t tick = 0; tick < kLimit && pointsAt == 0; ++tick) {
    context.tick = ++flowTick;
    const ui::menu::MenuResult result = jump.step(tick == kNextAt ? cross : host::ControlState{}, context);
    CHECK(result.kind != ui::menu::MenuResultKind::Unported);
    CHECK(result.kind == ui::menu::MenuResultKind::Stay);
    if (result.kind != ui::menu::MenuResultKind::Stay) return 1;
    listSeen = listSeen || jump.state() == kList;
    loadsSeen = loadsSeen || jump.state() == kLoads;
    if (jump.state() == kPoints) pointsAt = tick;
  }
  std::printf("host_standings_jump: the list from tick 0, NEXT at %llu, the points page from tick %llu\n", static_cast<unsigned long long>(kNextAt), static_cast<unsigned long long>(pointsAt));
  CHECK(listSeen && loadsSeen && pointsAt > kNextAt);
  if (pointsAt == 0) return 1;

  // The points page's first tick (the loads' last tick only moved the state): the trophy and its camera.
  context.tick = ++flowTick;
  CHECK(jump.step(host::ControlState{}, context).kind == ui::menu::MenuResultKind::Stay);
  CHECK(jump.state() == kPoints);
  const view::MenuCallFrame& frame = menus.frame();
  std::size_t trophies = 0, cameras = 0;
  for (const view::MenuSceneRequest& r : frame.scenes) {
    trophies += r.kind == view::kindOf(view::MenuSceneKind::ResultsTrophy);
    cameras += r.kind == view::kindOf(view::MenuSceneKind::CarCamera);
  }
  CHECK(trophies == 1 && cameras == 1);
  const std::vector<std::uint32_t> awards = host::menuAwardIndices(frame);
  CHECK(awards.size() == 1 && awards[0] == 14);   // class 0's trophy: model 4 + 0xA
  host::MenuPlanMemory memory;
  const std::optional<host::MenuCarPlan> plan = host::menuTickPlan(frame, memory);
  CHECK(plan.has_value());
  if (plan) {
    CHECK(plan->awards == awards);
    CHECK(plan->rows.empty());
  }
  // The career took the win when NEXT passed the last round: the progress on class 1 and one win of class 0 (the done flag is the points page's own decision, later).
  CHECK(menus.record().gp_progress == 1 && menus.record().gp_wins[0] == 1);
  std::printf("host_standings_jump: award model %u, gp_progress %d, class 0 wins %u\n", awards.empty() ? 0u : awards[0], static_cast<int>(menus.record().gp_progress), static_cast<unsigned>(menus.record().gp_wins[0]));
  return g_failures == 0 ? 0 : 1;
}
