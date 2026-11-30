#pragma once
// The race-start flyover's camera (docs/behaviour/intro-camera.md; the camera half of the original's 0x241158): which shot a counter is in (0x241CD8), how far through it (0x241D80), the eased
// blend of its two keyframes (0x242830, 0x242540) or its one (0x2427C0), the five kinds of point a keyframe holds (0x242750), and the pose and projection words the camera is left with
// (0x242450). Pure functions; the stage that runs them each tick is `intro_camera_step.h`. Expressions keep the original's order, with the vector unit's operations as plain float.
#include <cstddef>
#include <cstdint>

#include "core/atan.h"
#include "core/convert.h"
#include "core/math_library.h"
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/course_camera_point.h"
#include "sim/course_data.h"
#include "sim/intro_path.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The car a keyframe's points can be relative to: the words 0x242750 reads of its record.
struct IntroCar {
  core::Vec4 position;       // +0x00 (in the eye's units, 1/16 of a world unit)
  core::Mat4 matrix;         // +0x3E0
  std::int32_t node = 0;     // +0x1BC
  float fraction = 0;        // +0x1D0
};

// The scale a place on the course is brought to the eye's units by (the immediate 0x4180 of 0x2426E0: 16.0), and its inverse (0x3D80 of 0x241158: 1/16, the eye brought to world units for the node search).
inline constexpr float kCourseToEyeUnits = 16.0f, kEyeToCourseUnits = 0.0625f;

// 0x241CD8: the shot that `counter` is in: the first whose end frame is above it, and the last when none is.
inline std::size_t introShotAt(const IntroPath& path, std::int32_t counter) {
  if (path.shots.empty()) throw SimFault("flyover camera: the camera path has no shots");
  std::size_t low = 0, high = path.shots.size();
  for (std::size_t step = 0; step < path.shots.size() && low < high; ++step) {
    const std::size_t middle = (low + high) / 2;
    if (counter < path.shots[middle].endFrame) high = middle;
    else low = middle + 1;
  }
  return low < path.shots.size() ? low : path.shots.size() - 1;
}

// 0x241D80: how far through its shot `counter` is, from 0 to 1: the ticks since the shot began over its length less one (a shot of one tick is at 0 on its tick), and 1 from its end frame on.
inline float introShotParameter(const IntroEntry& shot, std::int32_t counter) {
  if (!(counter < shot.endFrame)) return 1.0f;
  std::int32_t length = shot.duration - 1;
  if (!(0 < length)) length = 1;
  const float t = static_cast<float>(counter + shot.duration - shot.endFrame) / static_cast<float>(length);
  if (t < 0.0f) return 0.0f;
  return 1.0f < t ? 1.0f : t;
}

// 0x241D38 and the clamp after it (0x241258): the node the search starts from: the shot's hint truncated and held to the course's nodes.
inline std::int32_t introNodeHint(const PathShot& shot, std::int32_t nodeCount) {
  const std::int32_t hint = core::truncateToInt32(shot.nodeHint);
  return hint < 0 ? 0 : (hint > nodeCount - 1 ? nodeCount - 1 : hint);
}

// 0x242540: the shot's ease: a cubic of the parameter with the shot's two shaping words, cut to 0 and 1. With both words 0 it is the parameter.
inline float introEase(float t, float shapeA, float shapeB) {
  if (1.0f < t) return 1.0f;
  if (t < 0.0f) return 0.0f;
  const float a = shapeA + 1.0f, b = shapeB + 2.0f;
  const float rest = 1.0f - t;
  const float tt = t * t, rr = rest * rest;
  const float cubed = tt * t, restSquaredT = rr * t, tSquaredRest = tt * rest;
  const float eased = (cubed + restSquaredT * a) + tSquaredRest * b;
  if (eased < 0.0f) return 0.0f;
  return 1.0f < eased ? 1.0f : eased;
}

// 0x242750: the point a keyframe's `key` gives, by its kind. The w lane is whatever the kind leaves (the camera overwrites it).
inline core::Vec4 introPoint(IntroPointKind kind, const core::Vec4& key, const IntroCar& car, const Course& course, const CameraConstants& constants) {
  switch (kind) {
    case IntroPointKind::Car: return core::add(car.position, key);   // 0x2CA438
    case IntroPointKind::CarTurned: {                                // 0x242608: the key turned by the car's matrix (w 0: no translation), then the car's position added to x, y and z
      core::Vec4 turned = core::transform(car.matrix, {key.x, key.y, key.z, 0.0f});
      turned.x = turned.x + car.position.x;
      turned.y = turned.y + car.position.y;
      turned.z = turned.z + car.position.z;
      return turned;
    }
    case IntroPointKind::Absolute: return key;
    case IntroPointKind::Course: {                                   // 0x2426E0: the place at node key.x, offset key.z, brought to the eye's units, the height added
      core::Vec4 point = core::scale(courseCameraPoint(course, constants, key.x, key.z), kCourseToEyeUnits);
      point.w = 0.0f;
      point.y = point.y + key.y;
      return point;
    }
    case IntroPointKind::CourseOfCar: {                              // 0x242658: as Course, with the node counted from the car's own
      const float node = (static_cast<float>(car.node) + car.fraction) + key.x;
      core::Vec4 point = core::scale(courseCameraPoint(course, constants, node, key.z), kCourseToEyeUnits);
      point.w = 0.0f;
      point.y = point.y + key.y;
      return point;
    }
  }
  throw SimFault("flyover camera: a point kind the game's table does not have");
}

// What 0x242BA0 leaves in the camera record: the eye, the target, the focal length and the roll (the record's w lanes, which it sets to 1, nothing reads).
struct IntroView {
  core::Vec4 eye, target;
  float focal = 0, roll = 0;
};

// 0x242830 and 0x2427C0: the shot at its parameter `t`. A shot that does not move is its first keyframe, copied. A moving shot blends each of its eye and its target from the first keyframe's
// to the second's by the eased parameter, after both are resolved to points; where both ends are course places the (node, height, offset) triples are blended first and the blend resolved
// (0x242830's equal-kind path for kind 3: only kind 3). The focal length and the roll blend the same way.
inline IntroView introShotView(const PathShot& shot, float t, const IntroCar& car, const Course& course, const CameraConstants& constants) {
  const auto place = [&](IntroPointKind a, IntroPointKind b, const core::Vec4& keyA, const core::Vec4& keyB, float eased) {
    if (a == b && b == IntroPointKind::Course) return introPoint(IntroPointKind::Course, core::blend(keyB, keyA, eased), car, course, constants);
    return core::blend(introPoint(b, keyB, car, course, constants), introPoint(a, keyA, car, course, constants), eased);
  };
  IntroView view;
  if (!shot.moving) {
    view.eye = introPoint(shot.from.eyeKind, shot.from.eye, car, course, constants);
    view.target = introPoint(shot.from.targetKind, shot.from.target, car, course, constants);
    view.focal = shot.from.eye.w;
    view.roll = shot.from.target.w;
  } else {
    const float eased = introEase(t, shot.easeA, shot.easeB);
    view.eye = place(shot.from.eyeKind, shot.to.eyeKind, shot.from.eye, shot.to.eye, eased);
    view.target = place(shot.from.targetKind, shot.to.targetKind, shot.from.target, shot.to.target, eased);
    const core::Vec4 lens = core::blend({shot.to.eye.w, shot.to.target.w, 0.0f, 0.0f}, {shot.from.eye.w, shot.from.target.w, 0.0f, 0.0f}, eased);   // the focal length and the roll
    view.focal = lens.x;
    view.roll = lens.y;
  }
  return view;
}

// The words 0x242450 leaves of a view: the pitch and heading from the eye to the target (the pitch negated), the roll, the eye, and the projection's focal length and near plane.
struct IntroPose {
  float pitch = 0, yaw = 0, roll = 0;
  core::Vec4 eye;
  float focal = 0, nearDistance = 0;
};

inline IntroPose introPoseOf(const IntroView& view, float nearRatio) {
  const float dx = view.target.x - view.eye.x, dz = view.target.z - view.eye.z, dy = view.target.y - view.eye.y;
  IntroPose pose;
  pose.pitch = -core::arctangent2(dy, core::horizontalLength(dx, dz), core::MathLibraryMode::Xopen).value;
  pose.yaw = core::arctangent2(dx, dz, core::MathLibraryMode::Xopen).value;
  pose.roll = view.roll;
  pose.eye = view.eye;
  pose.focal = view.focal;
  pose.nearDistance = view.focal * nearRatio;
  return pose;
}

}  // namespace kamata::sim
