#pragma once
// The replay's free view 3 (docs/behaviour/demo-camera.md 6a; the game's 0x21EFA8, called by 0x2413D8 with the followed car and a flag that is set on the tick the view is switched to): the camera follows the car along
// the course from behind. It stands where the smoothed heading puts it behind the car, is put on the course's own quad (0x20AFB0, 0x242038, 0x241EA8: the lateral place held inside the road), takes its height from
// the road's edge (0x21ED90) and from the car's own height, and aims at the car with a smoothed pitch. The pad turns the heading by a drift angle, which the idle step moves by itself in a demo and
// after a pause. A pure stage over what it reads (`FreeViewTrackInput`) so that the V0 feeds it from the original's memory. Its words (0x334A94 .. 0x334AA0, 0x333B60: `FreeViewTrackState`) are not in `SimState`.
// It writes what 0x21EFA8 writes: the focal length, the eye's x, y and z (not w) and the angles' x (the pitch), y (the heading) and z (zero; not w).
// The eye's height and the pitch are smoothed from the camera's own words (`CameraState::eye.y` and `angles.x`), which the other views write too: entering this view without a cut smooths from what the last view
// left there, as the game does. The function writes the state and the camera before one of its helpers can throw (a course with no nodes is checked first, a node outside the course is not), so a caller that needs
// all-or-nothing steps a copy of both (`stepDemoCameraStage` does).
// [code] only in the recordings: the pad branches (the pad is idle in `k6-replay-cam`: the drift comes from the idle step alone); the V0 fuzzes the scheme and the buttons. Which of the demo and reverse words the
// replay's recordings have is for the caller to give (`FreeViewTrackInput::demo`, `reverse`).
#include <cstdint>

#include "core/angle.h"
#include "core/atan.h"
#include "core/trig.h"
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/camera_state.h"
#include "sim/course_camera_point.h"
#include "sim/course_data.h"
#include "sim/course_place.h"
#include "sim/free_track_constants.h"
#include "sim/free_view_pad.h"
#include "sim/free_view_track_state.h"
#include "sim/segment_locate.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The words of the followed car, the race and the pad that 0x21EFA8 reads.
struct FreeViewTrackInput {
  core::Vec4 bodyPosition;       // +0x00 .. +0x08 (`pfVar1[0..2]`): the car's first vector, in the eye's units (x, y and z are read)
  core::Vec4 carPosition;        // +0x10 and +0x18 (`pfVar1[4]` and `[6]`): the car's position in world units (x and z are read)
  std::int32_t node = 0;         // +0x1BC: the car's course node
  float fraction = 0.0f;         // +0x1D0: the car's place along the node's span
  float wheelFrontZ = 0.0f;      // +0x98: `CarBody::wheelPoints[0].z` (the wheel base is this less the next word)
  float wheelRearZ = 0.0f;       // +0xB8: `CarBody::wheelPoints[2].z`
  bool demo = false;             // the race mode word (0x1DBFCE0) is 8: the demo and the course preview
  bool reverse = false;          // 0x1DBFCF0: the course runs in reverse
  float timeStep = 0.0f;         // 0x334D64
  FreeViewPad pad;               // player 0's pad, as view 2 reads it
  bool cut = false;              // a cut of this tick (0x2413D8's flag): the view was switched to, or the pad switched the followed car; the smoothed words start afresh
};

namespace free_view_track_detail {

using free_view_pad_detail::kFallButton;
using free_view_pad_detail::kFallPressure;
using free_view_pad_detail::kRiseButton;
using free_view_pad_detail::kRisePressure;

inline constexpr float kTurnQuantum = 0.0078125f;       // 1/128: a rescaled stick or wheel reading (-127 to 127) to a share of the rate
inline constexpr float kAxisQuantum = 0.00390625f;      // 1/256: scheme 4's reading to a share of the rate
inline constexpr std::int32_t kIdleTicks = 0x4B0;       // the ticks the idle step waits after a turn or a cut
inline constexpr float kMinimumDistance = 3.0f;         // the camera's least distance behind the car, world units
inline constexpr std::int32_t kStartNodeCycle = 16;     // the demo's start drift repeats every 16 nodes
inline constexpr float kStartHalving = 0.0625f;         // 1/16: and takes this share of twice the spread
inline constexpr std::int32_t kWalkShift = 4;           // the walk to the segment makes `count / 16` moves (0x20AFB0's limit)
inline constexpr float kPlaceScale = 16.0f;             // the position and the course's points, and the eye's height, are scaled by this between world units and the eye's
inline constexpr float kEdgeDrop = 2.0f;                // the eye stands this far above the road's edge, in course units (the game's y runs down, so it is subtracted)
inline constexpr float kReachSquared = 6400.0f;         // 80 squared, in the eye's units (5 world units): within it the car's height less half the root of the slack caps the eye's height
inline constexpr float kReachShare = 0.5f;              // the height lost per unit of root of the reach's slack
inline constexpr float kHeightSnapBelow = -8.0f;        // the eye's height follows the new one by a sixteenth of the gap, but a gap below this...
inline constexpr float kHeightSnapIn = 8.0f;            // ...puts it this far from the new height
inline constexpr float kHeightSnapAbove = 16.0f;        // and a gap above this puts it this far from the new height
inline constexpr float kHeightFollow = 0.0625f;
inline constexpr float kHeadingFollow = 0.0625f;        // the smoothed heading follows the aimed one by a sixteenth of the gap
inline constexpr float kPitchFollow = 0.125f;           // the pitch by an eighth

// The cut: the drift starts from the car's place in a demo (else zero), the drift step flips its sign, the idle counter and the distance are set (0x21EFA8's first block, `param_2 != 0`).
inline void startAtCut(FreeViewTrackState& state, const FreeViewTrackInput& in, const FreeTrackConstants& track) {
  if (in.demo) {
    const float spread = static_cast<float>(in.node % kStartNodeCycle) * track.startSpread;   // the game's integer code gives node mod 16 with the sign of the node
    state.drift = (spread + spread) * kStartHalving - track.startSpread;
  } else {
    state.drift = 0.0f;
  }
  state.driftStep = state.driftStep < 0.0f ? track.driftStepPositive : track.driftStepNegative;
  state.idle = kIdleTicks;
  const float distance = (in.wheelFrontZ - in.wheelRearZ) * track.distanceScale;
  state.distance = distance < kMinimumDistance ? kMinimumDistance : distance;
}

// The drift the wheel (scheme 3) turns by this tick: the wheel's position less its rest, rescaled, negated, times the turn rate and the time step (the rate times the step first).
inline float driftFromWheel(const FreeViewPad& pad, float timeStep, const FreeTrackConstants& track) {
  const std::int32_t axis = wheelReading(pad);
  return -(static_cast<float>(axis) * kTurnQuantum) * (timeStep * track.stickFallRate);
}

// The analog stick's (scheme 2): button 4 turns up by the stick's byte 12, button 8 down by byte 13 (the later one wins when both are held).
inline float driftFromStick(const FreeViewPad& pad, float timeStep, const FreeTrackConstants& track) {
  float drift = 0.0f;
  if ((pad.reading.buttons & kRiseButton) != 0) drift = (static_cast<float>(stickPressure(pad, kRisePressure)) * kTurnQuantum) * (timeStep * track.stickRiseRate);
  if ((pad.reading.buttons & kFallButton) != 0) drift = -(static_cast<float>(stickPressure(pad, kFallPressure)) * kTurnQuantum) * (timeStep * track.stickFallRate);
  return drift;
}

// Scheme 4's: the axis word negated and scaled, times the rate, held between the two bounds (no time step). The word is one the simulation's pad record does not keep: the caller refuses
// `FreeViewPad::unmodelledAxis` with this scheme before (`stepDemoCameraStage`), so this does not.
inline float driftFromAxis(const FreeViewPad& pad, const FreeTrackConstants& track) {
  const float drift = -(static_cast<float>(pad.axis) * kAxisQuantum) * track.axisRate;
  if (track.axisUpper < drift) return track.axisUpper;
  if (drift < track.axisLower) return track.axisLower;
  return drift;
}

// The digital buttons': a fixed turn for each of the two buttons (the later one wins when both are held).
inline float driftFromButtons(const FreeViewPad& pad, const FreeTrackConstants& track) {
  float drift = 0.0f;
  if ((pad.reading.buttons & kRiseButton) != 0) drift = track.digitalRise;
  if ((pad.reading.buttons & kFallButton) != 0) drift = track.digitalFall;
  return drift;
}

inline float driftFromPad(const FreeViewPad& pad, float timeStep, const FreeTrackConstants& track) {
  switch (schemeOf(pad)) {
    case FreeViewScheme::Wheel: return driftFromWheel(pad, timeStep, track);
    case FreeViewScheme::Stick: return driftFromStick(pad, timeStep, track);
    case FreeViewScheme::Axis: return driftFromAxis(pad, track);
    case FreeViewScheme::Digital: break;
  }
  return driftFromButtons(pad, track);
}

// The drift after this tick's pad turn: a turn adds to it and starts the idle wait (the drift step takes the turn's direction); with no turn the idle step is added at once in a demo and when the wait is over,
// and the wait counts down otherwise. Then the drift is brought back by one turn.
inline void turnDrift(FreeViewTrackState& state, float turn, bool demo, const FreeTrackConstants& track) {
  if (0.0f < turn) {
    state.drift = state.drift + turn;
    state.idle = kIdleTicks;
    state.driftStep = track.driftStepAfterRise;
  } else if (turn < 0.0f) {
    state.drift = state.drift + turn;
    state.idle = kIdleTicks;
    state.driftStep = track.driftStepAfterFall;
  } else if (demo || state.idle == 0) {
    state.drift = state.drift + state.driftStep;
  } else {
    --state.idle;
  }
  state.drift = wrapTurn(state.drift, track.driftWrap);
}

// The heading the camera aims to stand along: the course's heading at the car (0x20C790: the segment angles of the car's node and the next, blended by the fraction; the segment record's `angle`, +0x18), negated and turned
// by a quarter turn (one way on a reverse course, the other on a forward one), brought back by one turn, the drift added and brought back again.
inline float aimedHeading(const Course& course, const FreeViewTrackInput& in, float drift, const FreeTrackConstants& track) {
  const CourseView view(course);
  const float from = view.segmentRecord(in.node).angle;
  const float to = view.segmentRecord((in.node + 1) % course.count()).angle;
  const float heading = core::interpolateAngle(from, to, in.fraction);
  const float turned = in.reverse ? -heading + track.headingTurnReverse : -heading - track.headingTurnForward;
  return wrapTurn(wrapTurn(turned, track.headingWrap) + drift, track.aimedWrap);
}

// The smoothed heading: it starts at the aimed one on a cut; else it follows the aimed one by a sixteenth of the gap (the gap brought back by one turn), but stays within a quarter turn of it (a gap beyond puts it
// that far from the aimed heading); then it is brought back by one turn.
inline void followHeading(FreeViewTrackState& state, float aimed, bool cut, const FreeTrackConstants& track) {
  if (cut) {
    state.heading = aimed;
    return;
  }
  const float gap = wrapTurn(aimed - state.heading, track.followWrap);
  if (track.followLimit < gap) state.heading = aimed - track.followLimit;
  else if (gap < track.followLimitNegative) state.heading = aimed + track.followLimit;
  else state.heading = state.heading + gap * kHeadingFollow;
  state.heading = wrapTurn(state.heading, track.smoothedWrap);
}

// Where the eye stands: x and z in the eye's units, and the height of the road's edge there (the course's units).
struct CourseEye {
  float x = 0.0f, z = 0.0f;
  float edgeHeight = 0.0f;
};

// The eye's place: behind the car along the smoothed heading (sin and cos of it, world units), the course segment it is in (0x20AFB0, walking from the car's node), its place in that segment's quad (0x242038 on the
// position scaled by 16) with the lateral offset held within the road, the course point there (0x241EA8) scaled by 16, and the road's edge height there (0x21ED90).
inline CourseEye eyeOnCourse(const FreeViewTrackState& state, const FreeViewTrackInput& in, const FreeTrackConstants& track, const CameraConstants& constants, const Course& course, const LocateConstants& locate) {
  const float behindX = in.carPosition.x - core::gameSin(state.heading) * state.distance;
  const float behindZ = in.carPosition.z - core::gameCos(state.heading) * state.distance;
  const std::int32_t count = course.count();
  const std::int32_t limit = count >> kWalkShift;   // the game rounds a negative count toward zero before the shift; the count is positive here (the empty course is refused before)
  const CourseView view(course);
  const std::int32_t node = walkToSegment(behindX, behindZ, in.node, limit, count, locate, [&view](std::int32_t at) { return view.searchNode(at); });
  const core::Vec4 position = core::scale(core::Vec4{behindX, 0.0f, behindZ, 0.0f}, kPlaceScale);
  const CoursePlace place = coursePlaceOf(course, track.quadLaneScale, position, node);
  float lateral = place.lateral;
  if (lateral < track.lateralLow) lateral = track.lateralLow;
  else if (track.lateralHigh < lateral) lateral = track.lateralHigh;
  const core::Vec4 point = core::scale(courseCameraPoint(course, constants, static_cast<float>(node) + place.fraction, lateral), kPlaceScale);
  const core::Vec4 edge = courseEdgePoint(course, track.edgeScaleNegative, track.edgeScalePositive, place.fraction, lateral, node);
  return {point.x, point.z, edge.y};
}

// The eye's height before smoothing: the road's edge height less two course units, in the eye's units, but not below (a larger y: the game's y runs down) the car's height less half the root of the slack of the reach
// (6400 less the car's squared distance from the eye, when that is above zero).
inline float eyeHeightWanted(float edgeHeight, float carHeight, float distanceSquared) {
  float ceiling = carHeight;
  const float slack = kReachSquared - distanceSquared;
  if (0.0f < slack) ceiling = ceiling - core::squareRootInstruction(slack) * kReachShare;
  const float wanted = (edgeHeight - kEdgeDrop) * kPlaceScale;
  return ceiling < wanted ? ceiling : wanted;
}

// The height the eye takes: the wanted one on a cut; else it follows by a sixteenth of the gap (wanted less previous), but a gap below -8 puts it 8 past the wanted height, and a gap above 16 puts it 16 short of it.
inline float eyeHeightSmoothed(float wanted, float previous, bool cut) {
  if (cut) return wanted;
  const float gap = wanted - previous;
  if (gap < kHeightSnapBelow) return wanted + kHeightSnapIn;
  if (kHeightSnapAbove < gap) return wanted - kHeightSnapAbove;
  return previous + gap * kHeightFollow;
}

// The pitch: the new one on a cut; else it follows by an eighth of the gap (brought back by one turn), but a gap below the lower limit puts it `pitchSnapIn` past the new pitch and one above the upper limit puts it
// that far short of it; then it is brought back by one turn.
inline float pitchFollowed(float pitch, float previous, bool cut, const FreeTrackConstants& track) {
  if (cut) return pitch;
  const float gap = wrapTurn(pitch - previous, track.pitchFollowWrap);
  float followed;
  if (gap < track.pitchLimitNegative) followed = pitch + track.pitchSnapIn;
  else if (track.pitchLimit < gap) followed = pitch - track.pitchLimit;
  else followed = previous + gap * kPitchFollow;
  return wrapTurn(followed, track.pitchWrap);
}

}  // namespace free_view_track_detail

// 0x21EFA8: one tick of the view, with the words `constants.freeTrack` and the camera's own. Writes the focal length, the eye (x, y, z) and the angles (x, y, z = 0) of `camera` and the five words of `state`. Refuses a
// course with no nodes. Scheme 4 (the pad's axis word, which the simulation's pad record does not keep) is refused by the caller (`stepDemoCameraStage`), not here.
inline void stepFreeViewTrack(FreeViewTrackState& state, CameraState& camera, const FreeViewTrackInput& in, const CameraConstants& constants, const Course& course, const LocateConstants& locate) {
  using namespace free_view_track_detail;
  const FreeTrackConstants& track = constants.freeTrack;
  if (course.count() <= 0) throw SimFault("free view 3 (0x21EFA8): a course with no nodes");
  camera.focal = track.focal;
  if (in.cut) startAtCut(state, in, track);
  turnDrift(state, driftFromPad(in.pad, in.timeStep, track), in.demo, track);
  followHeading(state, aimedHeading(course, in, state.drift, track), in.cut, track);
  const CourseEye place = eyeOnCourse(state, in, track, constants, course, locate);
  camera.eye.x = place.x;
  camera.eye.z = place.z;
  const float apartX = in.bodyPosition.x - place.x, apartZ = in.bodyPosition.z - place.z;
  const float distanceSquared = apartX * apartX + apartZ * apartZ;
  const float horizontal = core::squareRootInstruction(distanceSquared);   // (the original's fallback for a NaN root, a call of sqrtf, is not part of it)
  camera.eye.y = eyeHeightSmoothed(eyeHeightWanted(place.edgeHeight, in.bodyPosition.y, distanceSquared), camera.eye.y, in.cut);
  float rise = in.bodyPosition.y - camera.eye.y;
  if (in.demo) rise = rise + track.demoAimLift;
  camera.angles.y = core::arctangent2(apartX, apartZ, core::MathLibraryMode::Xopen).value;
  camera.angles.z = 0.0f;
  const float pitch = -core::arctangent2(rise, horizontal, core::MathLibraryMode::Xopen).value;
  camera.angles.x = pitchFollowed(pitch, camera.angles.x, in.cut, track);
}

}  // namespace kamata::sim
