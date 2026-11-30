#include "host/live/results_shot.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <memory>
#include <string>

#include "core/hash.h"
#include "core/library_random.h"
#include "host/control_script.h"
#include "host/live/device_support.h"
#include "host/live/menu_shot_rig.h"
#include "host/menu_flow_screen.h"
#include "host/menu_setup.h"
#include "host/prepared_race.h"
#include "host/results_jump.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host::live {

namespace {

int run(const RaceOptions& options) {
  const std::optional<ResultsScene> named = options.jump ? resultsSceneOf(*options.jump) : std::nullopt;
  if (!named) return reportError("--jump names no results scene");
  const ResultsScene scene = *named;
  auto made = makeMenuSetup(options, discPath(options), "");
  if (!made.ok()) return reportError(made.error);
  MenuSetup& setup = *made.value;

  MenuFlowScreen menus({.tables = *setup.data->tables, .layers = nullptr, .colours = setup.data->art.colours.words, .record = setup.record, .screen = "runner_grand_prix", .quiet = true, .textBank = setup.data->textBank.get()});
  core::LibraryRandomStream random{1};
  std::uint64_t flowTick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, flowTick};
  menus.step({}, context);   // the menus' first tick, which builds the record the jump then sets
  auto jumped = ResultsJump::make(menus, *setup.data->pauseLayers, scene);
  if (!jumped.ok()) return reportError(jumped.error);
  ResultsJump& jump = *jumped.value;

  auto rig = MenuShotRig::make(options, *setup.data, true, true);
  if (!rig.ok()) return reportError(rig.error);

  const std::uint64_t last = *std::max_element(options.shotList.begin(), options.shotList.end());
  for (std::uint64_t tick = 0; tick <= last; ++tick) {
    context.tick = ++flowTick;
    const ui::menu::MenuResult result = jump.step(scriptedControls(options.script, tick), context);
    if (result.kind == ui::menu::MenuResultKind::Unported) return reportError("the results' tick " + std::to_string(tick) + " reached a part that is not ported (state " + std::to_string(result.payload[2]) + ")");
    if (result.kind == ui::menu::MenuResultKind::Exit && result.code != 1) return reportError("the results ended at their tick " + std::to_string(tick) + " (code " + std::to_string(result.code) + ")");
    if (std::find(options.shotList.begin(), options.shotList.end(), tick) == options.shotList.end()) continue;
    const MenuScenePicture& picture = *std::get<const MenuScenePicture*>(jump.picture());
    const std::string path = MenuShotRig::seriesPath(options.out, std::to_string(tick));
    const auto shot = rig.value->shoot(picture, path);
    if (!shot.ok()) return reportError(shot.error);
    float cameraZ = 0.0f, yaw = 0.0f;   // the scene's camera z and the award's angle, for a comparison with the oracle's camera block 0x1DE0E10
    for (const view::MenuSceneRequest& r : picture.frame->scenes) {
      if (r.kind == view::kindOf(view::MenuSceneKind::CarCamera)) cameraZ = std::bit_cast<float>(r.words[view::car_camera_word::kZ]);
      if (r.kind == view::kindOf(view::MenuSceneKind::ResultsTrophy)) yaw = std::bit_cast<float>(r.words[view::results_trophy_word::kYaw]);
    }
    std::printf("results shot: tick %llu (state %u, scene counter %u, %zu scene requests, camera z %.4f, yaw %.4f) %s pixel hash %s\n", static_cast<unsigned long long>(tick), jump.state(),
                menus.state().block[ui::menu::word::kTimer18], picture.frame->scenes.size(), cameraZ, yaw, path.c_str(), core::toHex16(shot.value.hash).c_str());
  }
  return 0;
}

}  // namespace

int runResultsShot(const RaceOptions& options, FailureSlot& failures) { return guarded(run, options, failures); }

}  // namespace kamata::host::live
