#include "host/live/menus_shot.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>

#include "core/hash.h"
#include "host/control_script.h"
#include "host/live/deterministic_run.h"
#include "host/live/device_support.h"
#include "host/live/ending_picture_writer.h"
#include "host/live/menu_scene_painter.h"
#include "host/live/menu_shot_rig.h"
#include "host/live/mode_band_pictures.h"
#include "host/live/pause_shot.h"
#include "host/live/results_shot.h"
#include "host/live/turntable_shot.h"
#include "host/results_scene.h"
#include "host/turntable_jump.h"
#include "host/menu_race_start.h"
#include "host/menu_run.h"
#include "host/menu_setup.h"
#include "host/menu_sound.h"
#include "host/prepared_race.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"

namespace kamata::host::live {

namespace {

// What `--shots` keeps while the run goes on.
struct ListShots {
  std::unique_ptr<MenuShotRig> rig;   // declared before the band, which uses its recorder
  std::optional<ModeBandPictures> band;
  std::optional<EndingPictureWriter> ending;
};

// `--shots`: the device is made first so that a tick of the list can be drawn as the run passes it. Returns 0, or the exit code of the failure.
int openListShots(const RaceOptions& options, MenuSetup& setup, MenuRun& menus, ListShots& list) {
  auto rig = MenuShotRig::make(options, *setup.data, !options.shotAsync, true);
  if (!rig.ok()) return reportError(rig.error);
  list.rig = std::move(rig.value);
  // K8 G2: the asynchronous pictures are the window's: the garage's car loads wait for the painter's set (a picture of every tick of the wait must be listed, or the wait is held until the next one).
  if (options.shotAsync) menus.screen().useCarGate(list.rig->painter.get());
  if (setup.data->band) list.band.emplace(*list.rig->recorder, *setup.data->band);
  if (setup.data->endingPictures) list.ending.emplace(*list.rig->recorder, *setup.data->endingPictures);
  return 0;
}

// One listed tick: the picture drawn and written, with its hash and the mode band's request printed. Returns 0, or the exit code of the failure.
int drawListedTick(const RaceOptions& options, MenuRun& menus, ListShots& list, std::uint64_t tick) {
  const ScreenPicture picture = menus.picture();   // the ending's while it runs (K8)
  const MenuScenePicture& scene = *std::get<const MenuScenePicture*>(picture);
  if (list.band) list.band->sync(*scene.frame);   // the band's sheet holds the picture this frame names before the painter draws the layer
  if (list.ending) list.ending->sync(*scene.frame);   // and the ending's slots theirs
  const std::string path = MenuShotRig::seriesPath(options.out, std::to_string(tick));
  const auto drawBegan = std::chrono::steady_clock::now();
  const auto shot = list.rig->shoot(scene, path);
  if (!shot.ok()) return reportError(shot.error);
  if (options.shotTimes) std::printf("shots: tick %llu draw, readback and write %.2f ms (the CPU time of the picture's own drawing, the scene's build included when the picture waits for it; a repeat of a tick in the window does not build the layer again)\n", static_cast<unsigned long long>(tick), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - drawBegan).count());
  const std::optional<ModeBandRequest> band = MenuModeBand::requestOf(*scene.frame);
  std::printf("shots: tick %llu (group %u, screen %u, state %u) %s pixel hash %s", static_cast<unsigned long long>(tick), menus.screen().state().block[ui::menu::word::kGroup], menus.screen().state().block[ui::menu::word::kScreen],
              menus.screen().state().block[ui::menu::word::kState], path.c_str(), core::toHex16(shot.value.hash).c_str());
  if (band) std::printf(", mode band item %u frame %u%s", band->item, band->frame, band->swapped ? " swapped" : "");
  if (list.rig->painter->lastSceneTimes() != nullptr) std::printf(", 3D scene %llu draws, weight %llu", static_cast<unsigned long long>(list.rig->painter->lastSceneDraws()), static_cast<unsigned long long>(list.rig->painter->lastSceneWeight()));
  std::printf("\n");
  return 0;
}

// K8 U6: the course card's trail lasts from tick to tick (`0x27E0B8`'s two frame buffers): a tick of the card that is not listed still advances it, so that a listed tick shows the trail of the run.
int advanceCourseTrail(const RaceOptions& options, const MenuRun& menus, ListShots& list) {
  const ScreenPicture picture = menus.picture();   // the ending's while it runs (K8)
  const auto* scene = std::get_if<const MenuScenePicture*>(&picture);
  if (scene == nullptr || *scene == nullptr || (*scene)->layers == nullptr || (*scene)->frame == nullptr) return 0;
  const render::menu::MenuLayerResult built = (*scene)->layers->build(*(*scene)->frame, render::menu::menuLayerWidth(options.width, options.height));
  if (!built.trail.drawn && !built.trail.reset) return 0;
  const auto fence = list.rig->recorder->draw(built.layer, built.trail, built.figure, true, true, *list.rig->target, rhi::UseCopySrc);
  return fence.ok() ? 0 : reportError(fence.error);
}

int run(const RaceOptions& options) {
  auto made = makeMenuSetup(options, discPath(options), "");
  if (!made.ok()) return reportError(made.error);
  MenuSetup& setup = *made.value;
  auto sound = makeMenuSound(*setup.data->game, setup.data->image);   // the menus' timeline follows the music's readiness, so a run with no device has the sound too (K8 A1)
  if (!sound.ok()) return reportError(sound.error);

  MenuRun menus({.tables = *setup.data->tables,
                 .layers = setup.data->layers.get(),
                 .colours = setup.data->art.colours.words,
                 .record = setup.record,
                 .recordLoaded = setup.recordLoaded,
                 .browse = options.browse,
                 .screen = options.menuScreen,
                 .store = setup.store.get(),
                 .sound = sound.value.get(),
                 .textBank = setup.data->textBank.get(),
                 .readEntry = load::archiveEntryReader(*setup.data->game),
                 .logStates = options.logStates,
                 .turntableFrames = setup.data->turntableFrames.get()});
  const std::uint64_t last = std::max(*options.shot, options.shotList.empty() ? std::uint64_t{0} : *std::max_element(options.shotList.begin(), options.shotList.end()));
  // `--shots`: the pictures of several ticks of one run, each written to `<--out without .png>-<tick>.png` (the device is made first so that a tick of the list can be drawn as the run passes it).
  ListShots list;
  if (!options.shotList.empty()) {
    if (const int bad = openListShots(options, setup, menus, list); bad != 0) return bad;
  }
  bool ended = false;
  for (std::uint64_t tick = 0; tick <= last && !ended; ++tick) {
    const ControlState controls = scriptedControls(options.script, tick);
    ended = menus.step(controls) && tick < last;   // a menus exit before the shot's tick: the picture would be of nothing
    if (options.shotRace && menus.screen().chosenRace()) break;   // the race the player chose: the menus' part is done
    if (std::find(options.shotList.begin(), options.shotList.end(), tick) != options.shotList.end()) {
      if (const int bad = drawListedTick(options, menus, list, tick); bad != 0) return bad;
    } else if (list.rig) {
      if (const int bad = advanceCourseTrail(options, menus, list); bad != 0) return bad;
    }
  }
  if (list.band && list.band->stats().writes != 0) {
    const ModeBandPictures::Stats& band = list.band->stats();
    std::printf("shots: %s\n", band.summary().c_str());
  }
  if (!options.shotList.empty()) return ended ? reportError("--shots: the menus ended first") : 0;
  if (ended) return reportError("--shot " + std::to_string(last) + ": the menus ended first (exit " + std::to_string(static_cast<int>(menus.screen().exit())) + ")");

  if (options.shotRace) {   // K8 H1: the picture is the chosen race's tick N, on the deterministic run (the menus' own device is not made)
    if (!menus.screen().chosenRace()) return reportError("--shot-race: the menus chose no race in " + std::to_string(last + 1) + " ticks (the last screen: group " + std::to_string(menus.screen().state().block[ui::menu::word::kGroup]) + ", screen " +
                                                          std::to_string(menus.screen().state().block[ui::menu::word::kScreen]) + ", state " + std::to_string(menus.screen().state().block[ui::menu::word::kState]) + ")");
    RaceOptions race = options;
    race.shot = *options.shotRace;
    race.menus = false;   // the race alone from here
    std::printf("menus shot: the menus chose the race at their tick %llu: %s; running it to its tick %llu\n", static_cast<unsigned long long>(menus.ticks() - 1), describeMenuRace(*menus.screen().chosenChoice()).c_str(),
                static_cast<unsigned long long>(*options.shotRace));
    if (!options.raceScript.empty() || !options.raceShotList.empty()) return runPausedRaceShot(*menus.screen().chosenRace(), race, setup, menus.screen().record());   // the player's race screen, with the game's pause (K8 H3)
    return runDeterministicRaceOf(*menus.screen().chosenRace(), race);
  }

  auto rig = MenuShotRig::make(options, *setup.data, true, false);
  if (!rig.ok()) return reportError(rig.error);
  render::MenuRecorder& recorder = *rig.value->recorder;

  const ScreenPicture picture = menus.picture();
  const MenuScenePicture& scene = *std::get<const MenuScenePicture*>(picture);
  if (setup.data->band) ModeBandPictures(recorder, *setup.data->band).sync(*scene.frame);
  if (setup.data->endingPictures) EndingPictureWriter(recorder, *setup.data->endingPictures).sync(*scene.frame);
  const auto shot = rig.value->shoot(scene, options.out);
  if (!shot.ok()) return reportError(shot.error);
  const render::menu::MenuLayerResult& built = shot.value.built;
  if (built.trail.drawn) std::printf("menus shot: WARNING: the course card's trail holds this tick alone (the device is made after the run): use --shots for the trail of the run\n");

  const view::MenuCallFrame& frame = menus.screen().frame();
  std::printf("menus shot: tick %llu (group %u, screen %u, state %u), %zu calls, %zu scene requests, %zu quads, %zu triangles, %zu not drawn (%zu text runs without text, %zu sprites without a picture), %llu sounds counted, the career is %s\n",
              static_cast<unsigned long long>(last), menus.screen().state().block[ui::menu::word::kGroup], menus.screen().state().block[ui::menu::word::kScreen], menus.screen().state().block[ui::menu::word::kState],
              frame.calls.size(), frame.scenes.size(), built.layer.quads.size(), built.layer.triangles.size(), [&] { std::size_t n = 0; for (const auto& kv : built.stats.notDrawn) n += kv.second; return n; }(), built.stats.unresolvedText,
              built.stats.spritesWithoutPicture, static_cast<unsigned long long>(menus.screen().services().sounds()), setup.loaded.c_str());
  if (setup.data->tables->misses() != 0) std::printf("menus shot: WARNING: %d reads of the executable or strings were not answered (the first: %s): some text is wrong or missing\n", setup.data->tables->misses(), setup.data->tables->firstMiss().c_str());
  std::printf("shot: %s, %ux%u on %s, pixel hash %s, frame hash %s\n", options.out.c_str(), options.width, options.height, rig.value->device->adapterName().c_str(),
              core::toHex16(shot.value.hash).c_str(), core::toHex16(view::hashMenuCallFrame(frame)).c_str());
  if (rig.value->painter->lastSceneTimes() != nullptr) std::printf("menus shot: 3D scene %llu draws, weight %llu\n", static_cast<unsigned long long>(rig.value->painter->lastSceneDraws()), static_cast<unsigned long long>(rig.value->painter->lastSceneWeight()));
  return 0;
}

}  // namespace

int runMenusShot(const RaceOptions& options, FailureSlot& failures) {
  if (options.jump) {
    if (resultsSceneOf(*options.jump)) return runResultsShot(options, failures);   // playtest 4 (O4) and the results scenes: a results' picture with no race
    if (const auto phase = turntablePhaseOf(*options.jump)) return runTurntableShot(options, *phase, failures);   // playtest 4 (O3): the status report's turntable, with no flow
  }
  return guarded(run, options, failures);
}

}  // namespace kamata::host::live
