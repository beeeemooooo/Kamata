#pragma once
// The race camera's state, held BESIDE `SimState` (K3 plan 3.2; docs/behaviour/view.md 9): what the game's camera block and its mode words keep from one tick to the next
// and what the picture and the sound read of it. `sim::step` and the replay hashes of K1 do not see it; `stepCamera` runs after the tick, as the original's camera driver
// (0x2123E8) runs after the update tree. Every word is the game's own, at the end of the tick, in the game's units: the eye is in 1/16 of a world unit (like the car's
// first vector, `Car::bodyPosition`), angles are in radians, the game's y runs down.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

// The camera mode word of the game (0x1DC0B14). What a race reaches is mode 0, the view from the car (the eye is about a world unit from the car's position: assumed from
// that geometry to be the driver's view), and mode 1, the chase camera (its eye is behind the car, through a filtered heading); the pad's view button toggles between them.
inline constexpr std::int32_t kDriverCamera = 0;
inline constexpr std::int32_t kChaseCamera = 1;
inline constexpr std::int32_t kAboveCamera = 2;    // a camera above the car (nothing in the released game writes the word 2)
inline constexpr std::int32_t kMirrorCamera = 3;   // the rear-mirror style pose (`0x2123E8` asks for it for a second view of the single-player race, behind an option word the owner's settings leave off)
// (Mode 4, a follow camera, is not ported.)
// The modes the debug cycle of the view button goes through (`ViewButtonRule::CycleEveryPorted`, ours): 0 up to the last ported one, then back to 0. Mode 4 is left out until it is ported: porting it makes this one constant 5.
inline constexpr std::int32_t kCycledCameraModes = kMirrorCamera + 1;

// The sound's listener pose, as 0x2169E0 stores it for the sound emitters (the table at 0x1E37360, stride 0x70, entry 0): K4's input, read by nothing in the tree. The
// position and speed are the viewed car's, the direction the camera's own. The entry's flag and node, which the tree does read, are `SimState`'s (D447: `PlayerSecondRecord`).
struct ListenerPose {
  core::Vec4 position;        // 0x1E37370: the car's position, in world units
  core::Vec4 direction;       // 0x1E37390: the camera's angles, negated
  core::Vec4 velocity;        // 0x1E373A0: the car's velocity
};

// What the flyover's camera step leaves for the picture's depth of field (0x2429D0 through 0x240CB0; docs/behaviour/depth-of-field.md): the round trips (0: none this tick), the near and far planes of the
// depth of field's own projection (it has its own: the focal length times a ratio, and a far word) and the rectangle's four numbers after the shot's switches have shaped them, in the camera's units: the
// far band starts at `rect[0]` and runs `rect[2]` away from the camera, the near band starts at `rect[1]` and runs `rect[3]` towards it.
struct DepthOfFieldRecord {
  std::int32_t roundTrips = 0;
  float projectionNear = 0.0f, projectionFar = 0.0f;
  std::array<float, 4> rect{};
};

struct CameraState {
  std::int32_t mode = kDriverCamera;  // 0x1DC0B14
  bool viewChanged = false;           // 0x1DC0B1C: the view button toggled the mode this tick; 0x200518 clears it at its end, so it is false at the end of every tick
                                      // the stage completes (it is the original's word, kept so that the lockstep compares it)
  bool lookingBack = false;           // 0x1DC0B24 (the game keeps 0.0 or 1.0): the pad's look-back button is held
  bool lookBackPose = false;          // 0x1DC0B2C: this tick's pose is the look-back one (0x200338 sets it, 0x200518 clears it first)
  float focal = 0;                    // 0x1DE0CB0, the projection's first word: the look-back camera does not write it, so it is state
  float nearDistance = 0;             // 0x1DE0CCC
  float farDistance = 0;              // 0x1DE0CD0
  core::Vec4 angles;                  // 0x1DE0E10: the camera's angles about x, y and z (w follows the car's), the car's own negated for the driver's view
  core::Vec4 eye;                     // 0x1DE0E20: the camera's position, w lane included
  core::Mat4 worldToView;             // 0x1DE0CE0: what 0x220C88 builds from the angles and the eye
  ListenerPose listener;
  // Ours, not the game's: `posed` is false until the first tick of the race (the intro camera is K6's: until then every word above is zero, and the adapter says so); the
  // first race tick sets it and adds one to `cut`, as does every change of mode or of the look-back button (the original refreshes the lamps' flags at those two events,
  // 0x229020, S4's). `view::CameraFacts::cut` is this counter (docs/behaviour/view.md 6, 9).
  bool posed = false;
  std::uint32_t cut = 0;
  // Ours: the pose is a path camera's (the flyover's `stepIntroCamera` or the demo's `stepDemoCameraStage`), not the race's, and `ownNode` is the course node it stands at (the game's words 0x1D691B8 for the
  // flyover and 0x1D691BC for the demo, 0x241BB8's answers): the draw selection takes it in place of the viewed car's node while the flag is set. The first race pose clears the flag and counts a cut: the
  // picture jumps from the flyover's camera to the driver's.
  bool hasOwnNode = false;
  std::int32_t ownNode = 0;
  // Ours: the count of the events at which the original refreshes the light trails' rings (0x229020 from 0x200E28: a press of the view button in a race, and every change of the look-back
  // button). Unlike `cut` it does not count the race's first pose, at which the original does not refresh (docs/behaviour/render-trails.md 1.3).
  std::uint32_t lampRefresh = 0;
  // Ours: this tick's depth of field (the flyover's shots only: every pose of the race clears it).
  DepthOfFieldRecord depthOfField;
};

}  // namespace kamata::sim
