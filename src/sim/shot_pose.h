#pragma once
// A shot of the camera path posed: the keyframes blended at a parameter (0x242BA0: 0x2427C0 or 0x242830), the effects record's focal length and depth of field (0x2429D0) and the pose of the camera
// (0x242450). The flyover (intro_camera_step.h) and the demo's camera (demo_camera_step.h) run the same engine over different shots, so this is the one place that composes it. A shot with the shake on
// draws from the C library's random stream (shot_shake.h): every caller gives the shake what it reads and keeps (a null `shake` plays a shot without the jitter and draws nothing: the pose alone).
#include "sim/camera_constants.h"
#include "sim/camera_pose.h"
#include "sim/camera_state.h"
#include "sim/course_data.h"
#include "sim/intro_camera.h"
#include "sim/intro_effects.h"
#include "sim/intro_path.h"
#include "sim/shot_shake.h"

namespace kamata::sim {

struct ShotPose {
  IntroPose pose;
  DepthOfFieldRecord depthOfField;   // the zero record for a shot with none
};

inline ShotPose poseOfShot(const PathShot& shot, float t, const IntroCar& car, const Course& course, const CameraConstants& constants, const ShotShake* shake = nullptr) {
  IntroView view = introShotView(shot, t, car, course, constants);
  ShotPose out;
  if (shot.effects) {   // the effects record: the focal length it may set (the pose takes it), then the depth of field's rectangle
    const float distance = introDistance(view.eye, view.target);
    view.focal = introFocalLength(*shot.effects, view.focal, distance);
    out.depthOfField = introDepthOfField(*shot.effects, view.focal, distance, constants);
    if (shot.effects->shake && shake != nullptr) shakeView(view, shot.effects->shakeLevel, *shake, constants);   // after the distance: the focal length and the rectangle are of the unshaken shot
  }
  out.pose = introPoseOf(view, constants.nearRatio);
  return out;
}

// What 0x242450 and the matrix of 0x220E10 leave in the camera: the angles and the eye's x, y and z (the w lanes are not written), the focal length, the near plane and the world-to-view matrix.
// The far plane is the caller's: neither function writes it.
inline void storeShotPose(CameraState& camera, const IntroPose& pose) {
  camera.angles.x = pose.pitch;
  camera.angles.y = pose.yaw;
  camera.angles.z = pose.roll;
  camera.eye.x = pose.eye.x;
  camera.eye.y = pose.eye.y;
  camera.eye.z = pose.eye.z;
  camera.focal = pose.focal;
  camera.nearDistance = pose.nearDistance;
  camera.worldToView = worldToView(camera.angles, camera.eye);
}

}  // namespace kamata::sim
