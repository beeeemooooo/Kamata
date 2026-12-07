#pragma once
// One tick of the race camera of a view (the one player's, or either of the two-player race's), as the original runs it after the update tree (census order, docs/research/k3-r0-census.md 1): the view button and
// the look-back button (0x200E28), the driver of the view (0x2123E8, view 0: the pre-race intro while the game's mode is 0, else 0x200518 with the car's pose from
// 0x2001B8, the view from the car, or 0x200338, the look back), the matrix 0x220E10 builds, and the sound's listener (0x2169E0). A pure function over what the stage reads (`CameraInput`, the game's words, and the
// `RaceCameraModeContext` of the modes), so that the V0 and the lockstep can feed it from the original's memory and the simulation from its records (`camera_step.h`).
//
// What it does not do: the intro camera, which the original's driver runs while the game's mode is 0 (`stepIntroCamera`, intro_camera_step.h: here the camera stays as it was). What it refuses (`SimFault`,
// leaving the camera and the modes' state as they were): the demo's and a replay's camera (the listener's second branch and its cameras), and the camera mode 4 (the mode word is only ever toggled between 0 and 1 in
// the released game; modes 1 to 3 are camera_modes.h's, K6 M3d). The chase camera (mode 1, one press of the view button) keeps a filter per view (`RaceCameraModeState`, in the context) and needs the course
// (`RaceCameraGround`, in the context). The demo's and the replay's free view 2 run mode 0 only (`stepDriverView`: the original passes the constant 0 there).
//
// The paused tick (register D1128, debt S2): the view side does not run in a tick that begins paused (`stepViewedRaceTick` returns first), so the chase filter's frozen branch (`chaseFrozen`) is reached by the V0 only.
// The tick that begins the pause runs it (since 2026-12-07), with the pause's tick count 0: the filter's one last step, as the original's. The inputs stay (the function is proved with them).
#include <cstdint>
#include "core/race_mode.h"

#include "sim/camera_car.h"
#include "sim/camera_constants.h"
#include "sim/camera_modes.h"
#include "sim/camera_pose.h"
#include "sim/camera_state.h"
#include "sim/intro_camera.h"
#include "sim/player_second_record.h"
#include "sim/race.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The two buttons of player 0 as the pad step leaves them (`PadControls::extras`: the game's bytes at gp - 0x5918 + 2 p): the view button pressed this tick and the
// look-back button held.
struct CameraPad {
  bool changeView = false;
  bool lookBack = false;
  std::uint16_t held = 0;   // 0x36839C, player 0's held buttons (the race's pad record, `cameraPadOf`; 0 for the second view): read by mode 2 only (button 4 lowers the camera's height word, 1 raises it)
};

// The game's words the camera stage reads.
struct CameraInput {
  std::int32_t view = 0;         // which view this is: 0, or 1 for the second view of the two-player race (it follows `Race::allCars[1]`; its pad is the second player's)
  std::int32_t gameMode = 0;     // the game's mode word (0x1DC0140): 0 before the race, while the intro camera runs; above 0 while racing
  core::RaceMode raceMode = core::RaceMode::GrandPrix;  // the hub's first word (0x1DBFCE0)
  std::int32_t playerCount = 0;  // 0x1DBFD8C
  bool silent = false;           // 0x1DC0BD8: nonzero in a demo or a replay
  float positionScale = 0;       // 16.0, the word the car's first vector is scaled by (`GameConstants::positionScale`, 0x334D60)
  CameraCar car;
  CameraPad pad;
  std::uint32_t padsHeld = 0;    // 0x1DC0150 (`Race::padsHeld`): the pause word; with the next, it freezes the chase camera's filter (camera_modes.h `chaseFrozen`)
  std::int32_t pausedTicks = 0;  // 0x1DC0158 (`Race::pausedTicks`)
};

// What a press of the view button does to the mode word. The game toggles 0 and 1; the host's debug cycle (OURS, `ViewRun::cycleCameraModes`) steps through every ported mode (`kCycledCameraModes`); the extra chase camera
// (OURS, the player's setting, `ViewRun::extraChaseCycle`) puts a second, farther framing of the chase camera between the game's two: the view from the car, the chase camera, the extra chase camera, the view from the car.
enum class ViewButtonRule : std::uint8_t { GameToggle, CycleEveryPorted, ExtraChaseCycle };

// 0x200E28 for player 0: the view button toggles the mode (with `CycleEveryPorted`, ours: steps it to the next ported mode, 0 -> 1 -> 2 -> 3 -> 0), the look-back button sets the flag. Either change is a cut of ours
// (CameraState::cut) and a refresh of the light trails (`lampRefresh`: 0x229020). `extraChase` is the view's extra framing (`RaceCameraModeState::extraChase`): with `ExtraChaseCycle` a press in the chase camera's game
// framing sets it and leaves the mode word as it is (the chase filter goes on: no `viewChanged`), and the press after it toggles as the game does and clears it; the other rules never set it.
inline void applyCameraButtons(CameraState& camera, const CameraInput& in, ViewButtonRule rule, bool& extraChase) {
  if (in.playerCount <= 0) return;
  // In the two-player race the button writes the mode word 0 (`0x200E28`): there is one view from the car, so a press changes nothing (also with the cycle).
  if (in.pad.changeView && in.gameMode > 0 && in.raceMode != core::RaceMode::TwoPlayers) {
    if (rule == ViewButtonRule::ExtraChaseCycle && camera.mode == kChaseCamera && !extraChase) {
      extraChase = true;
    } else {
      if (rule == ViewButtonRule::CycleEveryPorted) camera.mode = (camera.mode + 1) % kCycledCameraModes;
      else camera.mode ^= 1;
      camera.viewChanged = true;
      extraChase = false;
    }
    ++camera.cut;
    ++camera.lampRefresh;
  }
  if (camera.lookingBack != in.pad.lookBack) {
    camera.lookingBack = in.pad.lookBack;
    ++camera.cut;
    ++camera.lampRefresh;
  }
}

// The look-back pose (0x200338) of the car, the pose mode 0 and mode 1 take while the look-back button is held.
inline CameraPose stepLookBack(CameraState& camera, const CameraInput& in, const CameraConstants& constants) {
  camera.lookBackPose = true;
  return lookBackPose(in.car.bodyPosition, in.car.angles, in.car.footprintRear, in.positionScale, constants);
}

// The words every mode of 0x200518 writes first, and the camera's pose and flags it writes last.
inline void beginCameraView(CameraState& camera, const CameraConstants& constants) {
  camera.farDistance = constants.farDistance;
  camera.lookBackPose = false;
  camera.nearDistance = 1.0f;
}

inline void endCameraView(CameraState& camera, const CameraPose& pose) {
  camera.eye = pose.eye;
  camera.angles = pose.angles;
  camera.viewChanged = false;
}

// 0x200518 mode 0, the view from the car (or the look back, while the button is held).
inline CameraPose driverViewPose(CameraState& camera, const CameraInput& in, const CameraConstants& constants) {
  if (camera.lookingBack) return stepLookBack(camera, in, constants);
  camera.focal = in.raceMode == core::RaceMode::TwoPlayers && !in.silent ? constants.twoPlayerFocal : constants.focal;   // 0x2001B8: the two-player word in race mode 6
  return driverPose(in.car.bodyPosition, in.car.angles, in.car.footprintFront, in.positionScale, constants.driverDrop);
}

// 0x200518 with the constant mode 0, which the demo's and the replay's wrappers pass (the original does not read the race's mode word there): the words every mode writes and the view from the car. Keeps no state.
inline void stepDriverView(CameraState& camera, const CameraInput& in, const CameraConstants& constants) {
  beginCameraView(camera, constants);
  endCameraView(camera, driverViewPose(camera, in, constants));
}

// 0x200518 mode 1, the chase camera, over `next` (the copy of the view's state that `stepCameraView` commits when the whole call went through): the filter starts on the tick of the press, the focal length is set before the
// look-back test, and without the look back the filter's step and the ground test pose the camera.
inline CameraPose chaseViewPose(CameraState& camera, const CameraInput& in, const CameraConstants& constants, const RaceCameraModeContext& context, RaceCameraModeState& next) {
  if (camera.viewChanged) startChaseFilter(next.chase, in.car.angles);
  camera.focal = constants.modes.chaseFocal;
  if (camera.lookingBack) return stepLookBack(camera, in, constants);
  const ChaseInput chase{.car = in.car,
                         .positionScale = in.positionScale,
                         .frozen = chaseFrozen(in.padsHeld, in.pausedTicks),
                         .farChase = next.extraChase,
                         .ground = context.ground,
                         .untraced = context.untraced};
  return chasePose(next.chase, camera.angles, chase, constants.modes).pose;
}

// 0x200518 for a view: the words every mode writes, then the mode's pose. `context.state` is the view's state of the chase camera and of mode 2 (race_camera_mode_state.h): written when the call went through. A refusal
// (`SimFault`) leaves it as it was; `camera` is the caller's to restore (`stepCameraStage` does). Mode 4 and the values above it are refused. `mode` is 0x200518's argument: the race word `camera.mode`.
inline void stepCameraView(CameraState& camera, const CameraInput& in, const CameraConstants& constants, std::int32_t mode, const RaceCameraModeContext& context) {
  beginCameraView(camera, constants);
  RaceCameraModeState next = context.state;
  CameraPose pose;
  switch (mode) {
    case kDriverCamera:
      pose = driverViewPose(camera, in, constants);
      break;
    case kChaseCamera:
      pose = chaseViewPose(camera, in, constants, context, next);
      break;
    case kAboveCamera:
      camera.focal = constants.modes.aboveFocal;
      pose = abovePose(in.car.bodyPosition, in.car.angles, camera.angles, next.aboveHeight, constants.modes);
      next.aboveHeight = stepAboveHeight(next.aboveHeight, in.pad.held);
      break;
    case kMirrorCamera:
      camera.focal = constants.modes.mirrorFocal;
      pose = mirrorPose(in.car.bodyPosition, in.car.angles, in.positionScale, constants.modes);
      break;
    default:
      throw SimFault("camera 0x200518: modes 0 to 3 are ported; the follow camera (mode 4: the library's double arctangent) and the values above are not");
  }
  endCameraView(camera, pose);
  context.state = next;
}

// 0x2169E0, the race's branch: the sound emitters read the viewed car's position and speed, and the camera's angles negated.
inline void storeListener(ListenerPose& listener, const CameraCar& car, const core::Vec4& cameraAngles) {
  listener.position = car.carPosition;
  listener.velocity = car.velocity;
  listener.direction = core::scale(cameraAngles, -1.0f);
}

// 0x2169E0, the branch of the race's first mode (the flyover): the listener is the camera's own eye (in 1/16 of a world unit, scaled to world units by the position scale's inverse),
// its angles negated and no speed (the vector with a 1 in its w lane). The flag and node words are written beside it by `storeListenerWords`.
inline void storeFlyoverListener(ListenerPose& listener, const CameraState& camera) {
  listener.position = core::scale(camera.eye, kEyeToCourseUnits);
  listener.direction = core::scale(camera.angles, -1.0f);
  listener.velocity = {0.0f, 0.0f, 0.0f, 1.0f};
}

// 0x2169E0's flag and node, the same in its race and intro branches: the player has a listener, and it is at the viewed car's node. The sparks' trigger reads them in the next tick (D446).
inline void storeListenerWords(PlayerSecondRecord& player, std::uint16_t carNode) {
  player.listenerSet = 1;
  player.listenerNode = carNode;
}

// The tick: `context` is the view's mode context (see `stepCameraView`), `rule` what a press of the view button does.
inline void stepCameraStage(CameraState& camera, const CameraInput& in, const CameraConstants& constants, const RaceCameraModeContext& context, ViewButtonRule rule) {
  if (in.playerCount > 1 && in.raceMode != core::RaceMode::TwoPlayers) throw SimFault("camera: more than one player outside the two-player race has no second view");
  if (in.view != 0 && in.raceMode != core::RaceMode::TwoPlayers) throw SimFault("camera: only the two-player race has a second view (the mirror view of one player is not ported)");
  if (in.silent) throw SimFault("camera: the demo's and a replay's camera is not ported");
  CameraState next = camera;   // a refusal below leaves the camera and the modes' state as they were
  RaceCameraModeState modes = context.state;
  applyCameraButtons(next, in, rule, modes.extraChase);
  const RaceCameraModeContext staged{.state = modes, .ground = context.ground, .untraced = context.untraced};
  if (in.gameMode != 0) {      // while it is 0 the driver runs the intro camera (0x241158: `stepIntroCamera`), not the race camera
    stepCameraView(next, in, constants, next.mode, staged);
    next.worldToView = worldToView(next.angles, next.eye);
    storeListener(next.listener, in.car, next.angles);   // (the second view's is the second record's, `view`)
    if (!next.posed || next.hasOwnNode) {
      next.posed = true;
      next.hasOwnNode = false;
      next.ownNode = 0;
      next.depthOfField = {};
      ++next.cut;              // the first pose of the race is a jump from the intro's
    }
  }
  camera = next;
  context.state = modes;
}

}  // namespace kamata::sim
