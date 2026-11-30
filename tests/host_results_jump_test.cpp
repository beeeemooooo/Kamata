// The results scenes (docs/status/k8/results-scenes.md): the Duel's winner page, the Eat It trophy and the 99 Trial's hundred-lap trophy reached with no race (host/results_jump.h), over the owner's disc. Each scene's
// results are stepped from their first tick with the player's Cross pressed once at tick 60 (NEXT on the list; the Duel's winner page needs none):
//   - the results reach the scene's state (the Duel 0xC, Eat It and the 99 Trial 0xD) with no `Unported` and no exit;
//   - the scene's first tick draws one award (`ResultsTrophy`) whose model `menuAwardIndices` names (the Duel's medal 3, the 99 Trial's trophy 8, Eat It's 9) and one camera, with the awards-only plan of it;
//   - the scene's counter (`0x1E30818`) steps once a tick from 0;
//   - the fade of the scene's first tick lies under what the page drew before it and over what it drew after it (the 2D layer's chain order).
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
#include "render/menu/menu_layer.h"
#include "ui/menu/kit/menu_state.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint64_t kNextAt = 60, kLimit = 2000;

struct Case {
  const char* name;
  host::ResultsScene scene;
  std::uint32_t sceneState;
  std::uint32_t model;
  std::uint32_t fadeSite;   // the page's fade from black (`0x21E968`)
};

void runCase(host::MenuSetup& setup, const Case& c) {
  host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = career::Record{}, .screen = "runner_grand_prix", .quiet = true});
  core::LibraryRandomStream random{1};
  std::uint64_t flowTick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, flowTick};
  menus.step({}, context);
  auto jumped = host::ResultsJump::make(menus, *setup.data->pauseLayers, c.scene);
  CHECK(jumped.ok());
  if (!jumped.ok()) return;
  host::ResultsJump& jump = *jumped.value;

  host::ControlState cross;
  cross.confirm = true;
  std::uint64_t sceneAt = 0;
  for (std::uint64_t tick = 0; tick < kLimit && sceneAt == 0; ++tick) {
    context.tick = ++flowTick;
    const ui::menu::MenuResult result = jump.step(tick == kNextAt ? cross : host::ControlState{}, context);
    CHECK(result.kind == ui::menu::MenuResultKind::Stay);
    if (result.kind != ui::menu::MenuResultKind::Stay) {
      std::printf("%s: the results answered %d (code %u) at tick %llu, state %X\n", c.name, static_cast<int>(result.kind), result.code, static_cast<unsigned long long>(tick), jump.state());
      return;
    }
    if (jump.state() == c.sceneState) sceneAt = tick;
  }
  CHECK(sceneAt != 0);
  if (sceneAt == 0) return;
  // The scene's first tick drew already (the state moved before the page): the award and its camera; then two more ticks for the counter.
  const view::MenuCallFrame& frame = menus.frame();
  std::size_t trophies = 0, cameras = 0;
  for (const view::MenuSceneRequest& r : frame.scenes) {
    trophies += r.kind == view::kindOf(view::MenuSceneKind::ResultsTrophy);
    cameras += r.kind == view::kindOf(view::MenuSceneKind::CarCamera);
  }
  // The fades `0x21E968` of the scene's first tick in the page's real 2D layer (results-scenes.md 6.2). The tick has two: the state handler's black (alpha 0x80, its first call, which the chain draws last: over
  // the whole page) and the page's fade from black (`c.fadeSite`). Each lies under what was called before it and over what was called after it; for the page's fade: the class box, the information line and
  // the list over it. (The box `0x252CC0` called after it draws nothing while the fade shows: its gauge starts at t - 300 or t - 210, after the fade's 90 ticks; render_menu_builder_unit has that order.)
  const render::menu::MenuLayerResult layer = setup.data->pauseLayers->build(frame, 640.0f);
  std::size_t fills = 0, over = 0, under = 0;
  bool pageFade = false;
  for (std::size_t f = 0; f < layer.pieces.size(); ++f) {
    if (!layer.pieces[f].coversLaterCalls) continue;
    ++fills;
    const bool page = layer.pieces[f].call < frame.calls.size() && frame.calls[layer.pieces[f].call].site == c.fadeSite;
    pageFade = pageFade || page;
    for (std::size_t i = 0; i < layer.pieces.size(); ++i) {
      if (layer.pieces[i].chain < layer.pieces[f].chain) {
        CHECK(i > f);
        over += page && i > f ? 1 : 0;
      }
      if (layer.pieces[i].chain > layer.pieces[f].chain) {
        CHECK(i < f);
        under += page && i < f ? 1 : 0;
      }
    }
  }
  std::printf("%s: the scene's first tick: %zu fills; the page's fade: %zu pieces over it, %zu under it\n", c.name, fills, over, under);
  CHECK(fills == 2 && pageFade && over > 0);
  const std::uint32_t counterAtScene = menus.state().block[ui::menu::word::kTimer18];
  std::size_t later = 0;
  for (int i = 0; i < 2; ++i) {
    context.tick = ++flowTick;
    CHECK(jump.step(host::ControlState{}, context).kind == ui::menu::MenuResultKind::Stay);
    later += menus.frame().scenes.size();
  }
  const std::uint32_t counterLater = menus.state().block[ui::menu::word::kTimer18];
  const view::MenuCallFrame& last = menus.frame();
  const std::vector<std::uint32_t> awards = host::menuAwardIndices(last);
  host::MenuPlanMemory memory;
  const std::optional<host::MenuCarPlan> plan = host::menuTickPlan(last, memory);
  std::printf("%s: the scene (state %X) from tick %llu, %zu award and %zu camera requests at its first tick, award model %u, counter %u then %u\n", c.name, c.sceneState, static_cast<unsigned long long>(sceneAt), trophies, cameras,
              awards.empty() ? 0u : awards[0], counterAtScene, counterLater);
  CHECK(trophies == 1 && cameras == 1 && later == 4);
  CHECK(awards.size() == 1 && awards[0] == c.model);
  CHECK(plan.has_value() && plan->awards == awards && plan->rows.empty());
  CHECK(counterLater == counterAtScene + 2);
}

// The lost Duel (`duel-lost`, run `rs-duellost-a`): the choice page 0xD with no `Unported` and no exit by tick 120, no award and no camera request (the page has no scene), and its list in the 2D layer.
void runLostDuel(host::MenuSetup& setup) {
  host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = career::Record{}, .screen = "runner_grand_prix", .quiet = true});
  core::LibraryRandomStream random{1};
  std::uint64_t flowTick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, flowTick};
  menus.step({}, context);
  auto jumped = host::ResultsJump::make(menus, *setup.data->pauseLayers, host::ResultsScene::DuelLost);
  CHECK(jumped.ok());
  if (!jumped.ok()) return;
  host::ResultsJump& jump = *jumped.value;
  for (std::uint64_t tick = 0; tick < 120; ++tick) {
    context.tick = ++flowTick;
    CHECK(jump.step(host::ControlState{}, context).kind == ui::menu::MenuResultKind::Stay);
  }
  CHECK(jump.state() == 0xD);
  CHECK(menus.frame().scenes.empty());
  CHECK(menus.state().block[ui::menu::word::kSelV] == 2);   // EXIT selected at the fade's first step, as `rs-duellost-a` shows it
  const render::menu::MenuLayerResult layer = setup.data->pauseLayers->build(menus.frame(), 640.0f);
  std::printf("duel-lost: state %X at tick 120, %zu scene requests, %zu pieces\n", jump.state(), menus.frame().scenes.size(), layer.pieces.size());
  CHECK(!layer.pieces.empty());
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
  runLostDuel(*made.value);
  for (const Case& c : {Case{"duel", host::ResultsScene::DuelWin, 0xC, 3, 0x26D5E4}, Case{"duel-fifth", host::ResultsScene::DuelFifthWin, 0xC, 7, 0x26D5E4}, Case{"eat-it", host::ResultsScene::EatItWin, 0xD, 9, 0x272EAC}, Case{"trial99", host::ResultsScene::TrialHundred, 0xD, 8, 0x2712C0}})
    runCase(*made.value, c);
  return g_failures == 0 ? 0 : 1;
}
