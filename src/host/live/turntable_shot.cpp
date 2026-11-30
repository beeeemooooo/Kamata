#include "host/live/turntable_shot.h"

#include <cstdio>
#include <initializer_list>
#include <memory>
#include <string>

#include "core/hash.h"
#include "host/live/device_support.h"
#include "host/live/menu_shot_rig.h"
#include "host/menu_setup.h"
#include "host/prepared_race.h"
#include "host/turntable_jump.h"
#include "view/menu_calls.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host::live {

namespace {

view::MenuSceneRequest request(view::MenuSceneKind kind, std::initializer_list<std::uint32_t> words) {
  view::MenuSceneRequest r;
  r.kind = view::kindOf(kind);
  std::size_t i = 0;
  for (const std::uint32_t w : words) r.words[i++] = w;
  return r;
}

int run(const RaceOptions& options, std::uint32_t phase) {
  auto made = makeMenuSetup(options, discPath(options), "");
  if (!made.ok()) return reportError(made.error);
  MenuSetup& setup = *made.value;
  auto rig = MenuShotRig::make(options, *setup.data, true, true);
  if (!rig.ok()) return reportError(rig.error);

  const bool engine = phase == view::turntable_word::kPhaseEngine;
  view::MenuCallFrame frame;
  MenuScenePicture picture;
  picture.frame = &frame;
  picture.layers = setup.data->layers.get();
  const auto requestsAt = [&](std::uint32_t at) {
    frame.clear();
    frame.scenes.push_back(request(view::MenuSceneKind::TurntableSet, {0, 0, 0}));
    frame.scenes.push_back(request(view::MenuSceneKind::CarPaint, {kTurntableShotPaint[0], kTurntableShotPaint[1], kTurntableShotPaint[2], kTurntableShotPaint[3]}));
    frame.scenes.push_back(request(view::MenuSceneKind::Turntable, {phase, at, 0, 0, 0}));
  };
  requestsAt(0);   // the set is built on the first picture that names it
  if (const auto first = rig.value->shoot(picture, MenuShotRig::seriesPath(options.out, "set")); !first.ok()) return reportError(first.error);
  for (const std::uint64_t at : options.shotList) {
    requestsAt(static_cast<std::uint32_t>(at));
    const std::string path = MenuShotRig::seriesPath(options.out, std::to_string(at));
    const auto shot = rig.value->shoot(picture, path);
    if (!shot.ok()) return reportError(shot.error);
    std::printf("turntable shot: %s frame %llu %s pixel hash %s\n", engine ? "engine" : "car", static_cast<unsigned long long>(at), path.c_str(), core::toHex16(shot.value.hash).c_str());
  }
  return 0;
}

int runCar(const RaceOptions& options) { return run(options, view::turntable_word::kPhaseCar); }
int runEngine(const RaceOptions& options) { return run(options, view::turntable_word::kPhaseEngine); }

}  // namespace

int runTurntableShot(const RaceOptions& options, std::uint32_t phase, FailureSlot& failures) { return guarded(phase == view::turntable_word::kPhaseEngine ? runEngine : runCar, options, failures); }

}  // namespace kamata::host::live
