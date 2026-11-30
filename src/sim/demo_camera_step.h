#pragma once
// One tick of the demo's camera (docs/behaviour/demo-camera.md; the game's 0x2413D8, which the demo's per-tick function 0x2191F8 runs in the view driver's place): the two records' shots stepped, the
// car the camera follows (switched at random after 0x4AF ticks), the shot of the record the view names posed by the flyover's keyframe engine, or the race camera's view from the car while the shot is
// not shown, and the course node the picture is made for. A pure stage over what it reads (`DemoCameraInput`), so that the lockstep can feed it from the original's memory. It draws from the C
// library's random stream (one `value()` at each random switch of the followed car, and two a tick while a shot with the shake shows: the stream is the caller's, so the flow can pass the real one), and throws `SimFault`, leaving every
// record as it was, for what is not ported: the free views 2 and 3 with the control scheme 4 (a pad word the record does not keep), a race with no cars or a section with no entries. A shot with the shake on is shaken (shot_shake.h; `shake` is the
// smoothed pair, the caller's like the stream).
// The free view 2 (the replay's free view of the followed car) is ported: free_view_car.h; so is the free view 3 (the track view): free_view_track.h.
#include <cstdint>
#include <span>

#include "core/library_random.h"
#include "core/race_mode.h"
#include "sim/camera_constants.h"
#include "sim/camera_stage.h"
#include "sim/camera_state.h"
#include "sim/constants/course.h"
#include "sim/course_data.h"
#include "sim/demo_camera.h"
#include "sim/demo_camera_state.h"
#include "sim/demo_path.h"
#include "sim/free_view_pad.h"
#include "sim/intro_camera.h"
#include "sim/shot_shake.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The pad words the function reads (0x3683A0, player 0's pressed buttons): the 0x10 button steps the view round, and bits 1 and 2 step the car back or on while a free camera is showing.
struct DemoPad {
  bool nextView = false;
  bool previousCar = false;
  bool nextCar = false;
  FreeViewPad free;   // what both free views steer by (view 2, 0x201028, and view 3, 0x21EFA8): the control scheme and the held buttons and sticks of player 0; idle by default
};

// A car of the race as the function reads it: the race camera's view of it, the words the records and the shots' points read, and the two words of the wrong-way test.
struct DemoCar {
  CameraCar view;                   // the race camera's words (`view.node` is the whole word that `node` is the signed copy of)
  core::Mat4 matrix;                // +0x3E0: what a shot's points turned by the car are turned by
  std::int32_t node = 0;            // +0x1BC
  float fraction = 0.0f;            // +0x1D0
  std::int32_t lap = 0;             // +0x204
  std::uint16_t movingAlong = 0;    // +0x1E4 (`Car::movingAlong`)
  std::int32_t facingAlong = 0;     // +0x1E0 (`Car::facingAlong`)
  float wheelFrontZ = 0.0f;         // +0x98 (`CarBody::wheelPoints[0].z`): the free view 3's wheel base
  float wheelRearZ = 0.0f;          // +0xB8 (`CarBody::wheelPoints[2].z`)

  DemoCarWords words() const { return {node, fraction, lap}; }
  IntroCar intro() const { return {view.bodyPosition, matrix, node, fraction}; }
};

struct DemoCameraInput {
  core::RaceMode raceMode = core::RaceMode::GrandPrix;                // the hub's first word (0x1DBFCE0): only the demo (`core::RaceMode::Demo`) switches cars and re-arms the shots
  std::int32_t reverse = 0;          // the hub's direction word (+0x10)
  float positionScale = 0.0f;               // 16.0, the race camera's
  DemoPad pad;
  std::span<const DemoCar> cars;            // the race's cars in the order of the hub's list (+0x74), `carCount` of them
  std::uint32_t frameWord = 0;              // 0x334DE0, the free view 2's clock
  float timeStep = 0.0f;                    // 0x334D64
  std::span<const float> atanTable;         // the table the free view 2's angles are made with (`SimData::atanTable`)
  LocateConstants locate{};                 // the free view 3's walk to the car's segment (0x20AFB0; `GameConstants::locate`)
};

// Whether the view's own shot makes the picture and not the race camera's view from the car (0x241C08 answering 0): the wrapper's per-car loop and the node read it too. False for the mode 2 (the free view
// of the followed car), though its own picture shows: the game's 0x241C08 answers 1 for the mode 2, so the node is the car's own.
bool demoShotShows(const DemoCameraState& demo);

void stepDemoCameraStage(DemoCameraState& demo, CameraState& camera, const DemoPath& path, const Course& course, const CameraConstants& constants, const DemoCameraInput& in,
                         core::LibraryRandomStream& random, ShakeState& shake);

// The stage over the simulation's records, after `step` of the tick: the cars are `Race::allCars` in order.
void stepDemoCamera(DemoCameraState& demo, CameraState& camera, const DemoPath& path, const CameraConstants& constants, const SimState& state, const SimData& data, const DemoPad& pad,
                    core::LibraryRandomStream& random, ShakeState& shake);

}  // namespace kamata::sim
