#include "sim/race_run.h"
#include "sim/replay_run.h"

#include "sim/camera_step.h"
#include "sim/car_draw_frames.h"
#include "sim/draw_select_step.h"
#include "sim/intro_camera_step.h"
#include "sim/light_trails_step.h"
#include "sim/pad_input_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/race_step.h"
#include "sim/replay_step.h"
#include "sim/scenery_input.h"
#include "sim/scenery_sound_stage.h"
#include "sim/silent_listener.h"
#include "sim/sound_flush_step.h"
#include "sim/sound_stream_step.h"

namespace kamata::sim {

void stepRaceTick(SimState& state, const SimData& data, const PadSetups& setups, const TickInput& input, const std::optional<CarSoundInput>& listener, Events& events) {
  state.words.frameWord = input.frameWord;
  stepPadDriver(state, data.pad, setups, input.pads);
  stepSoundStreams(state, data, input.streamProgress, events);  // what the mixer said of the streams since the last tick
  if (listener) stepCarSoundTick(state, data, *listener, events);  // the original's cars' sound (0x29F990) runs after the pad step and before the tree; it ends in the flush
  stepSoundFlush(state, data, input.soundReport, events);
  if (input.replayRequested) {
    if (input.replay == nullptr) throw SimFault("the replay was asked for and the tick has no ReplayRun to play it from");
    startReplay(state, data, events, *input.replay, input.replayFromResults);   // 0x216408 in place of the handler of the results
    return;
  }
  if (input.replay != nullptr && input.replay->playing) {
    stepReplayHandler(state, data, events, *input.replay, input.soundReport);   // the results' Replay: 0x216620 in place of 0x212748
    return;
  }
  stepRace(state, data, events, input.pause, input.replay != nullptr ? &input.replay->tape : nullptr);
}

void stepSilentRaceTick(SimState& state, const SimData& data, const PadSetups& setups, const TickInput& input, ViewRun& run, Events& events) {
  lendNotices(state, run.demo);
  stepRaceTick(state, data, setups, input, carSoundInputOf(run.camera), events);
  takeNoticesBack(run.demo, state);
}

namespace {

// The view and look-back buttons of the player of `view` (0 or 1) as the pad step left them (`GlobalWords::padExtras`, the game's bytes at gp - 0x5918 + 2 p), and for view 0 the held buttons (0x36839C: player 0's
// pad record), which only the race camera's mode 2 reads (a mode the game's race never selects; ours, through the debug cycle).
CameraPad cameraPadOf(const SimState& state, std::int32_t view) {
  const auto at = static_cast<std::size_t>(2 * view);
  return {state.words.padExtras[at] != 0, state.words.padExtras[at + 1] != 0, view == 0 ? padReadingOf(state.pads[0], false).buttons : std::uint16_t{0}};   // (the held buttons, as the replay's camera reads them)
}

}  // namespace

namespace {

// One view's camera, listener, draw selection and light trails (the original's `0x2123E8(view)`, `0x220150(view)`, `0x218968(target)`), over the records of that view. The first view of a race that has not begun
// (`inFlyover`) is posed by the flyover's camera from the tick's clock step.
void stepOneView(SimState& state, const SimData& data, const CarDrawFrames& frames, const ViewData& view, std::int32_t number, CameraState& camera, RaceCameraModeState& modes, DrawSelection& selection, LightTrails& trails, ShakeState& shake,
                 const std::optional<IntroTick>& clock, ViewButtonRule buttonRule) {
  const std::uint32_t lampRefreshBefore = camera.lampRefresh;
  stepCamera(camera, view.camera, state, data, cameraPadOf(state, number), number, modes, buttonRule);
  if (number == 0 && inFlyover(state.race)) {
    if (!clock) throw SimFault("flyover camera: the tick's clock step is missing (the view of a race before its countdown needs it)");
    core::LibraryRandomStream random{state.libraryRandom};   // a shot with the shake draws two values a tick (0x242C88)
    stepIntroCamera(camera, view.intro, view.camera, state, data, clock->poseCounter, random, shake);
    state.libraryRandom = random.state;
  }
  storeListenerSpot(state, number);
  stepDrawSelection(selection, state, data, frames, view.draw, camera, number);
  applyTint(state, selection);
  grantParticles(state, selection);
  stepLightTrails(trails, state, data, frames, view.draw, selection, camera, camera.lampRefresh != lampRefreshBefore, number);
}

// What a press of the view button does in this race (both are ours, set once by `makeViewRun`): the debug cycle outranks the player's extra chase camera; neither, the game's toggle.
ViewButtonRule buttonRuleOf(const ViewRun& run) {
  if (run.cycleCameraModes) return ViewButtonRule::CycleEveryPorted;
  if (run.extraChaseCycle) return ViewButtonRule::ExtraChaseCycle;
  return ViewButtonRule::GameToggle;
}

}  // namespace

void stepView(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, std::optional<IntroTick> clock) {
  if (!isViewed(state)) return;
  const ViewButtonRule buttonRule = buttonRuleOf(run);
  stepOneView(state, data, run.carFrames, view, 0, run.camera, run.modes, run.selection, run.trails, run.shake, clock, buttonRule);
  // The two-player race's second view, after the first (the original draws view 0 completely before view 1).
  if (hasSecondView(state)) stepOneView(state, data, run.carFrames, view, 1, run.second.camera, run.second.modes, run.second.selection, run.second.trails, run.shake, clock, buttonRule);
  // The one-player race's rear mirror (`0x2123E8(1)`, `0x218968(1)`), after the first view. PARKED (docs/status/k8/rear-mirror.md): only its own camera and selection (`ViewRun::rearMirror`).
  if (hasMirrorView(state, run)) {
    stepMirrorCamera(run.second.camera, run.camera, view.camera, state, data);
    stepMirrorDrawSelection(run.second.selection, state, data, run.carFrames, view.draw, run.second.camera);
  }
}

void stepViewedRaceTick(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const TickInput& input, Events& events) {
  const bool replayTick = input.replay != nullptr && input.replay->playing && !input.replayRequested;   // a tick of the replay handler (0x216620), which has a view side of its own
  const bool beganPaused = raceIsPaused(state.race);   // the handler's `if (pause == 0)` branch (0x221528 among its calls) is the tick's, decided at its start
  // The camera of the tick before: the listener the cars' sound hears (in a replay, the pose `stepReplayView` stored, and the replay camera's notice bytes lent as in the demo).
  if (replayTick) stepSilentRaceTick(state, data, setups, input, run, events);
  else stepRaceTick(state, data, setups, input, carSoundInputOf(run.camera), events);
  run.carFrames = carDrawFrames(state, data, run.carFrames.serial);   // the tick's draw frames, made once for the cull, the trails and the picture, whichever branch below the tick takes (D81)
  if (input.replayRequested || replayTick) {
    if (input.replayRequested)
      startReplayView(run);   // the tick the Replay starts (0x216408): it clears the replay camera's words and the trails' rings
    else stepReplayView(state, data, view, run, setups, input.replay->signalInput, events);
    run.handlerFade = IntroFades{};
    run.handlerFade.layers[0] = input.replay->fill;   // 0x216408's whole screen in the start's colour, then 0x216620's fill
    return;
  }
  // The start signal and its counter (`0x221528`, which the handler runs in the branch of a tick that BEGINS unpaused, right after the race's own steps and before the views): the tick that begins a pause steps it, and
  // the resume tick, which began paused, does not [measured] in `k5-pause-a`: the counter 0x334AC0 is 1089 at the tick the pause began, stays 1089 through the paused ticks and the resume tick and is 1090 at the first tick after.
  if (!beganPaused && isViewed(state)) stepStartSignal(run.signal, startSignalInputOf(state, data));
  // A tick that begins paused and stays paused (a retire or a quit tick is one: the pause word stays set) advances nothing of the view side: [measured] in the 159 paused ticks of `k5-pause-a` no word of the cars, the camera's and
  // the trails' ranges changes (BASELINES "K5-A"); [code] 0x2123E8, 0x220150 and 0x218968 do run in a paused tick but have nothing to move (the car is still), and `0x2123E8` is skipped in the retire and quit ticks. Not modelled:
  // the view toggle 0x200E28, which a camera button flips while paused.
  // The tick that BEGINS the pause is not one of them: the Start press sets the pause word inside the handler's unpaused branch, after the tree has moved the cars, and the views run after it (`skipView` is false;
  // race-flow.md 1), so the camera is posed on the car where the tree left it, with the chase filter's last step (the pause's tick count is 0 there: not frozen). Until 2026-12-07 this tick skipped the view side, and the paused
  // picture showed the car one tick ahead of the camera: the chase camera looked farther back at speed (the owner's report).
  // The exception is the scenery: 0x218968 calls 0x239740 in a paused tick too (0x218BB0, after its branches join), whose objects do not step (the pause word) but whose sound follows the voices that
  // play (scenery-objects.md 7.1); the blink counters and the beacon hold, so the picture does not change.
  if (beganPaused && raceIsPaused(state.race)) {
    if (isViewed(state)) stepSceneryWithSound(run.scenery, view.scenery, sceneryInputOf(state), state, data, run.camera.listener);
    return;
  }
  stepView(state, data, view, run, events.intro.empty() ? std::nullopt : std::optional<IntroTick>(events.intro.back()));
  if (!isViewed(state)) return;
  stepSparkLog(run.sparks, events);
  stepSceneryWithSound(run.scenery, view.scenery, sceneryInputOf(state), state, data, run.camera.listener);   // 0x239740, then 0x23A290's steps and their positional sound
  lightScenery(run.scenery, view.draw.light);
}

}  // namespace kamata::sim
