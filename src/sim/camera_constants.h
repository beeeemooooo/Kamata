#pragma once
// The words of the game's data section the race camera and the picture derived from it read and no code writes (docs/behaviour/view.md 9): the focal length, the eye's
// drops, the look-back heading's turn and wrap, the far plane, and the projection's y scale (read by the adapter for the field of view, not by a stage). They are the game's
// own, from the executable's data section (`load::loadCameraConstants`), never a function of the window or of the renderer's settings (K3 plan, decisions of 2026-11-06). A
// record of its own beside `GameConstants`, because the camera is held beside the simulation's state, not in it.
#include "sim/free_track_constants.h"
#include "sim/race_camera_constants.h"
#include "sim/wrap_bounds.h"

namespace kamata::sim {

// The replay's free view 2's words (0x201028, free_view_car.h): the data section 0x33276C .. 0x3327DC (gp - 0x7F04 .. gp - 0x7E94; gp is 0x33A670), one float at 0x33276C + 4 * index. The angle's
// filter by control scheme: a rise and a fall (the held buttons or the stick's turn rates), and bounds that bring the angle back by a whole turn (`upper` with `upperBy`, `lower` with `lowerBy`).
struct FreeCarConstants {
  float farDistance = 0;      // 0x33276C (index 0): the far plane the stage sets
  float digitalRise = 0;      // 0x332770 (1): the digital buttons' turn rate while the rise button is held
  float digitalFall = 0;      // 0x332774 (2): and while the fall button is
  float digitalUpper = 0;     // 0x332778 (3): the digital angle's upper bound
  float digitalUpperBy = 0;   // 0x33277C (4): what the angle is brought back by above it
  float wheelRate = 0;        // 0x332780 (5): the wheel's turn rate; the same word is the wheel angle's upper bound
  float wheelUpperBy = 0;     // 0x332784 (6): what the wheel angle is brought back by above it
  float wheelLower = 0;       // 0x332788 (7): the wheel angle's lower bound
  float wheelLowerBy = 0;     // 0x33278C (8): what it is brought back by below it
  float stickRise = 0;        // 0x332790 (9): the analog stick's turn rate while the rise button is held
  float stickFall = 0;        // 0x332794 (10): and while the fall button is
  float stickUpper = 0;       // 0x332798 (11): the stick angle's upper bound
  float stickUpperBy = 0;     // 0x33279C (12): what it is brought back by above it
  float lower = 0;            // 0x3327A0 (13): the lower bound of both the digital and the stick angle
  float lowerBy = 0;          // 0x3327A4 (14): what they are brought back by below it
  float axisRate = 0;         // 0x3327A8 (15): scheme 4's rate; the same word is the upper bound of its filter's first word
  float axisUpperBy = 0;      // 0x3327AC (16): what that word is brought back by above it
  float axisLower = 0;        // 0x3327B0 (17): its lower bound
  float axisLowerBy = 0;      // 0x3327B4 (18): what it is brought back by below it
  float capUpper = 0;         // 0x3327B8 (19): the second bound pair of that word
  float capUpperBy = 0;       // 0x3327BC (20)
  float capLower = 0;         // 0x3327C0 (21)
  float capLowerBy = 0;       // 0x3327C4 (22)
  float axisDivisor = 0;      // 0x3327C8 (23): the angle follows that word by the difference times the time step over this
  float angleUpper = 0;       // 0x3327CC (24): scheme 4's angle upper bound
  float angleUpperBy = 0;     // 0x3327D0 (25)
  float angleLower = 0;       // 0x3327D4 (26): and lower bound
  float angleLowerBy = 0;     // 0x3327D8 (27)
  // The word 0x3327DC (index 28) is read by nothing and is not loaded.
};

struct CameraConstants {
  float focal = 0;             // 0x332694: the focal length of a single-player race (530 in the stock game)
  float twoPlayerFocal = 0;    // 0x332690: the focal length of both views of the two-player race (397.5: 0.75 of the above; `0x2001B8` takes it in race mode 6 when the silence word is 0, K6 M2)
  float driverDrop = 0;        // 0x332698: the driver's view is raised by `positionScale * driverDrop` in the eye's y lane (a lower y: the game's y runs down)
  float lookBackDrop = 0;      // 0x33269C: the same for the look-back camera
  WrapBounds lookBackWrap{};   // 0x3326A0 .. 0x3326AC: the look-back heading is turned by `lookBackWrap.high` (the game reads the word 0x3326A0 as the turn and as the bound:
                               // half a turn) and then brought back by these bounds
  float projectionYScale = 0;  // 0x332688: the projection's y scale (0.46 in the game): with the focal length it makes the vertical field of view
  float farDistance = 0;       // 0x3326B0: the far plane, in the eye's units (1/16 of a world unit)
  // The flyover's (docs/behaviour/intro-camera.md): the words its camera reads, the game's own (gp is 0x33A670).
  float laneScaleNegative = 0;  // gp - 0x7408: a place on the course by node and lateral offset scales the offset by this on the negative side of the road (0x241EA8)
  float laneScalePositive = 0;  // gp - 0x7404: and by this on the positive side
  float nodeSearchScale = 0;    // gp - 0x740C: the node search scales the lane points by this (0x241A38)
  float nearRatio = 0;          // gp - 0x73FC: the near plane is the focal length times this (0x242450)
  // The depth of field's (0x2429D0, 0x240F30, 0x240CB0): its rectangle's scale is (distance * `dofDistanceScale` / (focal * `dofFocalScale`)) squared; its projection's near plane is the focal
  // length times `dofNearRatio` and its far plane `dofFar`.
  float dofDistanceScale = 0;   // gp - 0x7418
  float dofFocalScale = 0;      // gp - 0x741C
  float dofNearRatio = 0;       // gp - 0x73F8
  float dofFar = 0;             // gp - 0x7428: 65,535 in the stock game, the race camera's far plane
  // The demo camera's (0x2418E0, docs/behaviour/demo-camera.md): a moving shot's parameter is `(ticks played * demoTickScale) / span`, the span the shot's own word or, when that is 0, `demoDefaultSpan`.
  float demoDefaultSpan = 0;    // gp - 0x7414
  float demoTickScale = 0;      // gp - 0x7410
  // The shake's (0x242C88, shot_shake.h): the random draw's scale and the scale of the target's jitter by the eye's distance to the target.
  float shakeRandomScale = 0;    // gp - 0x73F4
  float shakeDistanceScale = 0;  // gp - 0x73F0
  RaceCameraConstants modes{};  // the race camera's modes 1 to 3 (0x200518, camera_modes.h)
  FreeCarConstants freeCar{};   // the replay's free view 2's words (0x201028, free_view_car.h)
  FreeTrackConstants freeTrack{};   // the replay's free view 3's words (0x21EFA8, free_view_track.h)
};

}  // namespace kamata::sim
