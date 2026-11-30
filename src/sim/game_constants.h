#pragma once
// The floats and words of the game's data section that the stages read and no code writes (docs/behaviour/simstate.md 7.6): one named record for each
// stage that needs some, in the order the stages were bound. `SimData` holds them; the loader makes them from the disc (K2) and, before that, the test
// from the oracle's snapshot (tests/v1/sim_data_load.h, which reads the same words the thunks read through `gp`). The words that change in play are not
// here: a stage takes those from the `World` of its call (world.h: the race's words, the course's sizes and the time step), so that nothing patches a copy of
// these records and no record of them holds a slot for a word of the race. This header and what it includes hold no stage (checked: scripts/check_data_closure.py).
#include <array>
#include <cstddef>

#include "sim/car_contact.h"
#include "sim/constants/body.h"
#include "sim/constants/course.h"
#include "sim/constants/driver.h"
#include "sim/constants/drivetrain.h"
#include "sim/constants/effects.h"
#include "sim/constants/player.h"
#include "sim/constants/push.h"
#include "sim/constants/rules.h"
#include "sim/creation_constants.h"
#include "sim/excursion.h"
#include "sim/particle_tables.h"
#include "sim/road_alignment.h"
#include "sim/road_lane.h"
#include "sim/segment_search.h"
#include "sim/steering_angle.h"
#include "sim/wheel_rumble.h"

namespace kamata::sim {

// The ceilings the status slots step towards, a float for each value of a slot's index byte (a table of the game's rodata).
inline constexpr std::size_t kStatusCeilingCount = 256;

inline constexpr std::size_t kSurfaceKinds = 16;
inline constexpr std::size_t kClassUnits = 20;  // the table at 0x2E22E0 holds 20 floats (the next table starts at 0x2E2330); the classes the cars take go up to 17 (Pac-Man's four computer cars are class 17: k6-pacman, grid_order.cpp clamps the model at 0x11)

struct GameConstants {
  float positionScale = 0;              // the position is scaled by this into the car's first vector (0x204520)
  ContactConstants contact{};           // 0x20D028 and 0x20CA88
  RoadAlignmentConstants roadAlignment{};  // 0x203A80
  ExcursionMarkSetup excursionMark{};   // 0x217420
  SearchConstants search{};             // 0x20E8F0
  RoadConstants road{};                 // 0x20E300
  std::array<float, kStatusCeilingCount> statusCeilings{};  // 0x2289F8
  CorneringConstants cornering{};       // 0x2023E0
  LateralPushConstants lateralPush{};   // 0x204A80
  TrackConstants track{};               // 0x2020B8 (through 0x20BFB0)
  float timeStep = 0;                   // the length of a tick (`World::timeStep`)
  float carDrawDivisor = 0;             // gp - 0x7A5C: the divisor of the draws of the per-tick car code (0x211C10: lane plan, rev band, swerve, wheels on the
                                        // ground); stages take it from `World::carDrawDivisor`
  float streamDrawDivisor = 0;          // gp - 0x7A64: the divisor of the draws of the game's random streams (0x211B20: the particles, and the creation
                                        // of a car, which seeds its own stream from one of them)
  LanePlanGlobals lanePlan{};           // 0x205FE8
  DriverInputConstants driverInput{};   // 0x206C98
  FollowAimConstants follow{};          // 0x207060
  DrivetrainConstants drivetrain{};     // 0x206EC0 and the player's step
  PlayerStepConstants playerStep{};     // 0x211778 and what it calls
  PlayerSoundConstants playerSound{};   // 0x216CC8
  ParticleTables particles{};           // 0x209140, 0x2093A8, 0x209568
  WheelParticleFloors wheelParticleFloors{};  // 0x203CF8
  DumpTimerConstants dumpTimer{};       // 0x209658
  ExcursionConstants excursion{};       // 0x206A18
  SparkTriggerConstants sparkTrigger{}; // 0x203BD0
  PlayerFlagsSetup playerFlags{};       // 0x203DF0
  BodyForcesConstants bodyForces{};     // 0x202708
  std::array<float, kSurfaceKinds> surfaceKinds{};  // 0x202708: a float for each surface
  AvoidGlobals avoid{};                 // 0x205798
  ChaseConstants chase{};               // 0x205AF0
  ApproachConstants approach{};         // 0x204F90
  PulseTargetSetup pulseTarget{};       // 0x205D38
  BodyStepConstants bodyStep{};         // 0x203560
  float frameQuadScale = 0;             // 0x20B4F8: the scale of the quad's corners
  float edgeDamping = 0;                // 0x20B850
  OrientationLimits orientation{};      // 0x207570
  WheelsGroundConstants wheelsGround{}; // 0x2086A0
  WheelAimConstants wheelAim{};         // 0x201540: the camber and the pitch of the wheel frames (the draw record; docs/behaviour/car-draw-passes.md 8)
  ShadowFrameConstants shadowFrame{};   // 0x201540: the shadow's frame and depth (the draw record's `+4` and `+0x50`; docs/behaviour/car-draw-passes.md 4.4)
  WheelSpinConstants wheelSpin{};       // 0x2078C8
  SteeringAngleConstants steeringAngle{};  // 0x2078C8
  std::array<float, kClassUnits> classUnits{};  // 0x2078C8: a float for each class of car
  DetourConstants detour{};             // 0x204338
  // The set-up's (docs/behaviour/setup-and-seed.md 5 and 6): the placement of a car on the grid, its creation, and the slipstream strength a race starts with.
  LocateConstants locate{};             // 0x20AFB0 (the walk to the car's segment, 0x219C18 and 0x20C230)
  CreationConstants creation{};         // 0x219FF8, 0x21A150
  RulesConstants rules{};               // 0x214D30
  float slipstreamOther = 0, slipstreamFirst = 0, slipstreamSecond = 0;  // 0x213D58: gp - 0x79D0 (hub word +8 not 0 or 1), - 0x79CC (0), - 0x79C8 (1)
};

}  // namespace kamata::sim
