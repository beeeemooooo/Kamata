#pragma once
// The race camera's modes 1 to 3 of 0x200518 (the driver of a view; mode 0 and the look back are camera_pose.h's): the chase camera (mode 1: the only other mode the released game reaches, the view button toggles 0 <-> 1),
// the camera above the car (mode 2) and the mirror view (mode 3). Nothing in the released game's race selects the mode word 2; mode 3 is what 0x2123E8 asks for a second view of the single-player race, behind the option
// word 0x333B34. Mode 4 (0x200c8c, a follow camera whose heading is the library's double arctangent 0x2CB4C8) is not ported.
// One small pure function for each mode over the car's words and the mode's own state (race_camera_mode_state.h), in the original's order of operations, with the original's lanes: the camera's angles and eye are
// 4-lane vectors and each mode says which lanes it writes. V0 against the generated function: tests/v4/camera_v0.cpp. The bodies are in camera_modes.cpp; this header holds what a caller needs to hand them (it
// does not include the course's or the segment frame's headers).
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "sim/camera_car.h"
#include "sim/camera_pose.h"
#include "sim/race_camera_constants.h"
#include "sim/race_camera_mode_state.h"
#include "sim/segment_frame_record.h"
#include "sim/segment_search.h"

namespace kamata::sim {

struct Course;

// ---- What the modes are handed ----

// What 0x20B4F8 needs for the chase camera's ground test (`stepSegmentFrame`, run on the frame record the original keeps at +0x880 of its work record): the course and its constants. The record itself is a local copy
// here (see `RaceCameraUntracedWords`): the next update clears the first 0xB50 bytes of the work record for every car (0x204488, 0x207268; docs/behaviour/simstate.md 8.7) before anything reads it, and the contact's
// own call (0x20B850) uses a record of its own in `BoundTree::edgeContact`, so nothing of it reaches `SimState`. `raceCameraGroundOf` (camera_step.h) makes it from the data.
struct RaceCameraGround {
  const Course* course = nullptr;
  SearchConstants search{};
  float quadScale = 0.0f;                          // 0x20B4F8: the scale of the quad's corners (`GameConstants::frameQuadScale`)
  const std::vector<float>* atanTable = nullptr;   // the game's arctangent table (`SimData::atanTable`)
};

// The two words of the original's memory that the mode reads and no record of ours models (register rows D1128): ZERO IN THE SIMULATION; the V0 and the lockstep feed the original's.
struct RaceCameraUntracedWords {
  // What the ground test READS of the frame record's old words: the depth of the side it does not remake and the corners it keeps when nothing is marked. The original has the words the tick's last car update left there
  // (or zero, when it cleared them and made no frame).
  SegmentFrameRecord frameLeftover{};
  // The word at sp + 0x2C of 0x200518's frame, which the chase filter's vector add takes as its fourth lane (`ChaseFilter::fourthLane`): the stack word is the constant 0x01DBEF90 in the recording (a hub address read as a
  // float); the simulation has no model of the stack and adds 0, so its fourth lane, the camera angles' w lane and the sound listener's direction w differ from the original's in chase mode.
  float chaseStackWord = 0.0f;
};

// What the mode dispatch is handed beyond the game's words (`CameraInput`): the view's own state of the chase filter and mode 2's height (written through `state`; a refusal leaves it as it was), the course for the
// chase camera's ground test and the two untraced words.
struct RaceCameraModeContext {
  RaceCameraModeState& state;
  RaceCameraGround ground;
  RaceCameraUntracedWords untraced;
};

// ---- Mode 1, the chase camera ----

struct ChaseInput {
  const CameraCar& car;
  float positionScale = 0.0f;
  bool frozen = false;       // the pads are held and the pause has run a tick: the filter and the camera's angles stand still (0x1DC0150 not zero and 0x1DC0158 above zero)
  bool farChase = false;     // OURS: the extra chase camera's framing (`chasePose`); false is the game's camera
  const RaceCameraGround& ground;
  const RaceCameraUntracedWords& untraced;
};

struct ChaseResult {
  CameraPose pose;
  SegmentFrameRecord frame;   // the frame record as the call leaves it (the V0 compares it; nothing of ours reads it)
};

// OURS (the owner's extra chase camera, 2026-12-07, retuned the same day to the owner's reference, the PS2 "Chase Cam Fix" patch `patch=1,EE,00200974,byte,02`): that byte turns the eye offset's
// `sub.s $f0,$f0,$f2` at 0x200974 into `mul.s`, so the eye stands at the rear footprint corner times the distance behind (pulled in by the ground test as before) instead of the corner minus it. Stock (-2.3, 2.7):
// 6.21 behind instead of 5.0, at the game's height; the probe and the eye's drop are the game's. Per car, through its own corner.

// The game's pause test of the mode (0x200600): the pads held (0x1DC0150) and the pause's tick count above zero (0x1DC0158).
inline bool chaseFrozen(std::uint32_t padsHeld, std::int32_t pausedTicks) { return padsHeld != 0 && pausedTicks > 0; }

// The first tick of the mode (the view button's press): the filter takes the car's angles about x and y, the third word is zero.
inline void startChaseFilter(ChaseFilter& filter, const core::Vec4& carAngles) {
  filter.x = carAngles.x;
  filter.z = 0.0f;
  filter.y = carAngles.y;
}

// The filter's step (not taken while frozen): the difference of the car's angles about x and y from the filter's (0x211C68, wrapped once by the library's pi), wrapped by the mode's words, scaled (x by 0.125,
// y by `chaseTurnYScale`, z by 0.125 of zero), added to the filter (all four lanes, the fourth with `stackWord`) and each word wrapped again. The camera's angles are the filter negated, all four lanes.
core::Vec4 stepChaseFilter(ChaseFilter& filter, const core::Vec4& carAngles, const RaceCameraConstants& k, float stackWord);

// 0x200518 mode 1 without the look back: `anglesBefore` is the camera's angles word as the last tick left it (a frozen tick keeps them and turns the offsets by them). The first offset (behind and below the car,
// by the rear footprint corner) goes through the turn to the probe point, the car's position moved by it; the ground test's depths pull the eye in when one is below zero; the eye is the car's body position moved by
// the second offset turned and scaled by the position scale. Throws `SimFault` for a ground with no course, no arctangent table or a course with no nodes, and for a probe point in no segment.
ChaseResult chasePose(ChaseFilter& filter, const core::Vec4& anglesBefore, const ChaseInput& in, const RaceCameraConstants& k);

// ---- Mode 2, the camera above the car ----

// 0x200518 mode 2: the angles about x is the word 0x332728 as it is, the one about y the car's heading negated and brought back by the mode's words, the one about z zero put through its own (the comparison
// runs on the words); the w lane stays. The eye is the car's body position (four lanes) raised by `height`: the game's y runs down, so `height` is subtracted from y. Then the held buttons change the height: button 4 lowers it by 1.0, and
// button 1 raises it by 1.0 (from the lowered value when both are held).
CameraPose abovePose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, const core::Vec4& anglesBefore, float height, const RaceCameraConstants& k);

inline constexpr std::uint16_t kAboveLowerButton = 4;   // 0x36839C (player 0's held buttons): lowers the camera's height word by 1.0 a tick
inline constexpr std::uint16_t kAboveRaiseButton = 1;   // and this raises it by 1.0

inline float stepAboveHeight(float height, std::uint16_t held) {
  if ((held & kAboveLowerButton) != 0) height = height - 1.0f;
  if ((held & kAboveRaiseButton) != 0) height = height + 1.0f;
  return height;
}

// ---- Mode 3, the mirror view ----

// 0x200518 mode 3: the identity moved by an offset along z (`mirrorBack` times the position scale), turned about z, x and y by the car's angles negated (0x2CA5E0, 0x2CA680, 0x2CA720), and its translation row (the
// origin through the matrix) added to the body position: the eye. The camera's angles are the car's, the heading turned by the first word of `mirrorYaw` and wrapped, the angles about x and z negated and the whole
// vector (w lane too) times -1: (x, -wrapped heading, z, -w). The eye is raised by the position scale times `mirrorDrop`: the game's y runs down, so the word is subtracted from y (as `driverDrop` and `lookBackDrop` are).
CameraPose mirrorPose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, float positionScale, const RaceCameraConstants& k);

}  // namespace kamata::sim
