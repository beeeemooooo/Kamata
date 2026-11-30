// The turntable's driver `0x27F8F8` and its loads `0x27E7F8`, `0x27E980` (moved from the status report's files, K8 U5, so that the garage's demo runs the same copy). Sites are the return addresses of the
// original's calls (jal address plus 8): the status report's are proved by W7, the garage's branches by W15d.
#include "ui/menu/kit/ext/turntable.h"

#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu::kit::ext::turntable {

namespace {

// ---- Sites -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Inside 0x27E7F8 and 0x27E980.
constexpr Site kModelLoadA = 0x27E8EC, kModelLoadB = 0x27E93C, kGarageModelLoad = kGarageModelSite, kPaintLoadA = 0x27E9F0, kPaintLoadB = 0x27EA34, kPaintLoadC = 0x27EA6C, kPaintLoadD = kPaintLastSite;
// The driver 0x27F8F8.
constexpr Site kTurnMusicQuery = 0x27F9C4, kTurnMusicStart = 0x27F9D8, kTurnCueA = 0x27F9F8, kTurnQuery = 0x27FA24, kTurnCueB = 0x27FA3C;
constexpr Site kTurnSceneIn = 0x27FA98, kTurnSceneInPose = 0x27FAB4, kTurnTeardownA = 0x27FA74;   // (the second teardown call returns to 0x27FA7C)
constexpr Site kOutMusicQuery = 0x27FAF0, kOutMusicStart = 0x27FB04, kOutPair = 0x27FB0C, kOutSetup = 0x27FB34, kOutQuery = 0x27FB3C, kOutStop = 0x27FB4C, kOutCue = 0x27FB68, kOutFadeIn = 0x27FB80, kOutFadeOut = 0x27FBD0;
constexpr Site kOutRelease = 0x27FC20, kOutQueryB = 0x27FBF4, kOutStopB = 0x27FC08, kOutScene = 0x27FC58, kOutPose = 0x27FC60;

// ---- The game's numbers ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kSoundStart = 0x2A0A50, kSoundPlaying = 0x2A0818, kSoundStop = 0x2A0898;   // the game's functions
constexpr std::uint16_t kScenePad = 0x800;
// The garage's states the functions test (the status report's own states are 1, 2 and 6).
constexpr std::uint32_t kGarageCarLoad = 0x14, kGarageCarTurning = 0x15, kGarageEngineLoad = 0x19, kGarageEngineLeaving = 0x1A, kGarageEngineBack = 0x1B;
// The scene request of the car on its turntable: `words` say which phase, which car and how far (docs/behaviour/menus/status_report.md; `view::turntable_word`).
constexpr std::uint16_t kSceneTurntable = view::kindOf(view::MenuSceneKind::Turntable);
enum Phase : std::uint32_t {
  kPhaseIn = view::turntable_word::kPhaseCar,
  kPhaseOut = view::turntable_word::kPhaseEngine,
  kPhaseOutSetup = view::turntable_word::kPhaseEngineSetup,
  kPhaseTeardown = view::turntable_word::kPhaseTeardown,
};
using runner::kSiteAddition;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

std::int32_t soundAt(MenuKit& kit, Site site, std::uint32_t function, std::initializer_list<std::int32_t> args) { return kit.sound(site, static_cast<SoundFn>(function), args); }
void ensureMusic(MenuKit& kit, Site query, Site start, int track) {
  if (kit.sound(query, SoundFn::MusicQuery, {}) != track) kit.sound(start, SoundFn::MusicStart, {track, 0});
}

// A scene request of the turntable with the words the scenes' worker needs: the phase, the turntable's frame, the car and what the loaders took for it, the colour choice.
void scene(MenuKit& kit, Site site, Phase phase, std::uint32_t frame, std::uint32_t pose) {
  kit.sceneRequest(kSceneTurntable, site);
  const career::Record& record = kit.record();
  kit.context().frame.scenes.back().words = {phase, frame, asWord(record.selected_car), selectedCarHalf(kit, car_table::kModelColumn), selectedCarHalf(kit, car_table::kEngineColumn), pose, asWord(record.colour_slot),
                                             asWord(record.emblem_index)};
}

// Playtest 4: what the turntable's loads read (the car's model and path, its engine's model and path), named from the loads on so that the host builds them while the game's own loads run, with the team's paint.
// K8 U5: and whether the garage's demo runs it (its states, which the functions below test too): the demo returns to the view it left, so the host keeps that view's set while the demo's is drawn.
void sceneSet(MenuKit& kit) {
  const std::uint32_t state = kit.word(word::kState);
  const std::uint32_t garageDemo = state >= kGarageCarLoad && state <= kGarageEngineBack ? 1u : 0u;
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::TurntableSet), kSiteAddition,
                     {asWord(kit.record().selected_car), selectedCarHalf(kit, car_table::kModelColumn), selectedCarHalf(kit, car_table::kEngineColumn), garageDemo});
  runner::teamPaint(kit, kSiteAddition);
}

// 0x27E7F8(model): the car model's load, one step a call; 1 when it is done. The status report's branch: step 0 the library call `0x22C298` (unlogged), step 1 the library load `0x274240` (polled through the
// services), steps 2 and 3 two resource loads, step 4 the end. In the garage's state 0x14 step 0 only moves on and step 1 loads the resource entry 0x2EB (then `0x22C450`, unlogged): the car is the garage's own.
int modelLoad(MenuKit& kit, Steps& steps, std::uint16_t model) {
  const bool garage = kit.word(word::kState) == kGarageCarLoad;
  switch (steps.model) {
    case 0:
      ++steps.model;
      return 0;
    case 1:
      if (garage) {
        if (resourceLoad(kit, kGarageModelLoad, 0x2EB, 1, 2) != 1) return 0;
      } else if (kit.loader(kCarModelSite, LoaderFn::ModelLoad, {model, -1, -1, 0}) != 1) {
        return 0;
      }
      ++steps.model;
      return 0;
    case 2:
      if (resourceLoad(kit, kModelLoadA, 0x2E8, 1, 2) != 1) return 0;
      ++steps.model;   // 0x22C430 (the entry's texture): its argument is a host address, not compared
      return 0;
    case 3:
      if (resourceLoad(kit, kModelLoadB, model + 0x346, 1, 2) == 1) ++steps.model;   // then 0x229700, the path's install (unlogged)
      return 0;
    case 4:
      steps.model = 0;
      return 1;
    default:
      return 0;
  }
}

// 0x27E980(paint): the paint's load, one step a call: the paint's two resource entries (skipped in the garage's state 0x19, where step 0 only moves on: the engine's model is the garage's), then three single
// entries, and the end (`0x27E738`, a library call the trace does not log).
int paintLoad(MenuKit& kit, Steps& steps, std::uint16_t paint) {
  switch (steps.paint) {
    case 0:
      if (kit.word(word::kState) != kGarageEngineLoad && resourceLoad(kit, kPaintLoadA, paint * 2 + 0x24A, 2, 2) != 1) return 0;
      ++steps.paint;
      return 0;
    case 1:
      if (resourceLoad(kit, kPaintLoadB, 0x2E9, 1, 2) != 1) return 0;
      ++steps.paint;
      return 0;
    case 2:
      if (resourceLoad(kit, kPaintLoadC, 0x2EB, 1, 2) != 1) return 0;
      ++steps.paint;
      return 0;
    case 3:
      if (resourceLoad(kit, kPaintLoadD, paint + 0x35B, 1, 2) == 1) ++steps.paint;
      return 0;
    case 4:
      ++steps.paint;
      return 0;
    case 5:
      steps.paint = 0;
      return 1;
    default:
      return 0;
  }
}

}  // namespace

std::uint16_t selectedCarHalf(const MenuKit& kit, std::size_t column) { return car_table::half(kit, static_cast<std::uint32_t>(kit.context().record.selected_car), column); }

TurntableCount turntableCount(const MenuState& state, const career::Record& record, const exe::ExeTables& exe) {
  constexpr std::uint32_t kEngineHalf = 2;
  const bool engine = state.block[word::kFlag] == kEngineHalf;
  return {engine, car_table::half(exe, static_cast<std::uint32_t>(record.selected_car), engine ? car_table::kEngineColumn : car_table::kModelColumn)};
}

// The 2D overlay is `drawIntroPanel` (`0x27EB28`) and `drawLeavingPanel` (`0x27F1A8`); the car itself is scene requests (`0x229B38`, `0x22A4D8` and the set-up calls belong to the scenes; the requests at
// `kTurnSceneIn` and `kOutScene` stand for those scene calls, whose return sites follow the overlay's).
void drive(MenuKit& kit, Steps& steps) {
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& state = kit.word(word::kState);
  const int frames = asInt(kit.state().outside[outside_word::kTurntableFrames]);
  sceneSet(kit);
  if (asInt(counter) == -2) {
    if (modelLoad(kit, steps, selectedCarHalf(kit, car_table::kModelColumn)) != 0) counter = 0xFFFFFFFFu;
    return;
  }
  if (asInt(counter) == -1) {
    if (paintLoad(kit, steps, selectedCarHalf(kit, car_table::kEngineColumn)) != 0) counter = 0;
    return;
  }
  const bool startPressed = (kit.pads().pad[0].pressed & kScenePad) != 0;
  if (flag == 1) {
    if (counter == 0) {
      if (state != kGarageEngineLeaving) ensureMusic(kit, kTurnMusicQuery, kTurnMusicStart, 3);
      if (state != kGarageCarTurning) {
        soundAt(kit, kTurnCueA, kSoundStart, {0x2EE, 0xFFFF, 3});
        kit.word(word::kReturnFlag) = 0;
      }
    }
    if (state != kGarageCarTurning && kit.word(word::kReturnFlag) == 0 && soundAt(kit, kTurnQuery, kSoundPlaying, {}) == 0) {
      soundAt(kit, kTurnCueB, kSoundStart, {0x2EF, 0xFFFF, 3});
      kit.word(word::kReturnFlag) = 1;
    }
    if (!startPressed && asInt(counter) < frames) {
      drawIntroPanel(kit);   // `0x27EB28`
      scene(kit, kTurnSceneIn, kPhaseIn, counter, 0);
      scene(kit, kTurnSceneInPose, kPhaseIn, counter, state == kGarageCarTurning ? kit.word(word::kSelH) : 0);
      ++counter;
    } else {
      scene(kit, kTurnTeardownA, kPhaseTeardown, counter, 0);   // 0x229698 and 0x228850: the intro's scene is dropped
      flag = 2;
      counter = 0;
    }
    return;
  }
  if (flag != 2) return;
  if (counter == 0) {
    ensureMusic(kit, kOutMusicQuery, kOutMusicStart, 3);   // in every state (W15d's 0x1A asks too; the status report's copy tested the state here, which no walk reached)
    kit.sound(kOutPair, SoundFn::MusicPair, {1});
    scene(kit, kOutSetup, kPhaseOutSetup, 0, 0);   // 0x22C440 and 0x22A078: the leaving scene is set up
    if (soundAt(kit, kOutQuery, kSoundPlaying, {}) == 1) soundAt(kit, kOutStop, kSoundStop, {});
    if (state != kGarageEngineLeaving) soundAt(kit, kOutCue, kSoundStart, {0x2F0, 0xFFFF, 3});
  }
  if (sub == 0 && kit.fadeInStep(kOutFadeIn) == 1) sub = 1;
  if (sub == 2 || startPressed || asInt(counter) >= frames - 0x20) {
    if (!kit.fadeOutStep(kOutFadeOut)) {
      sub = 2;
    } else {
      kit.record().new_car_notice = 0;
      ++state;
      sub = 0;
      if (soundAt(kit, kOutQueryB, kSoundPlaying, {}) == 1) soundAt(kit, kOutStopB, kSoundStop, {});
      // Unless the next state is the garage's 0x1B the game releases the car's voice bank (`0x29A010`, which calls `0x2A0368(entry)`: the site is the driver's, the library's own inner call is filtered).
      if (state != kGarageEngineBack) soundAt(kit, kOutRelease, static_cast<std::uint32_t>(SoundFn::BankRelease), {asInt(selectedCarHalf(kit, car_table::kTeamColumn)) * 2 + 0x3A5});
    }
    if (asInt(counter) >= frames) counter = asWord(frames - 1);
  }
  drawLeavingPanel(kit);                                // `0x27F1A8`
  scene(kit, kOutScene, kPhaseOut, counter, 0);
  scene(kit, kOutPose, kPhaseOut, counter, 0);    // 0x22A4D8(counter)
  ++counter;
}

}  // namespace kamata::ui::menu::kit::ext::turntable
