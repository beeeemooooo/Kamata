#include "sim/camera_modes.h"

#include <cstddef>
#include <cstdint>

#include "core/angle.h"
#include "core/rotation.h"
#include "sim/bound_support.h"
#include "sim/course_data.h"
#include "sim/course_segment_search.h"
#include "sim/search_record.h"
#include "sim/segment_frame_stage.h"
#include "sim/sim_fault.h"
#include "sim/wrap_bounds.h"

namespace kamata::sim {

namespace {

constexpr float kChaseTurnXScale = 0.125f;   // the immediate 0x3E00 the x turn (and the z one, 0) is scaled by

// The one check of the chase camera's ground: a course, its arctangent table, and at least one node to search.
void requireGround(const RaceCameraGround& ground) {
  if (ground.course == nullptr || ground.atanTable == nullptr) throw SimFault("camera mode 1: the chase camera's ground test needs the course (the stage's input has none)");
  if (CourseView(*ground.course).count() <= 0) throw SimFault("camera mode 1: the course has no nodes");
}

// 0x20B4F8 on the probe point: the frame record with the point, the segment and the key put in and the frame made.
SegmentFrameRecord probeFrame(const RaceCameraGround& ground, const SegmentFrameRecord& leftover, const core::Vec4& position, std::uint32_t node, float lateral) {
  const CourseView course(*ground.course);
  const std::int32_t count = course.count();
  SegmentFrameRecord frame = leftover;
  frame.position = position;
  frame.segment = static_cast<std::int32_t>(node);
  frame.key = lateral;
  SearchRecord search{};
  const FrameWorld world{count, ground.quadScale};
  const std::vector<float>& atan = *ground.atanTable;
  const auto table = [&atan](std::int32_t index) { return bound::entry(atan, static_cast<std::size_t>(index), "camera mode 1", "an index outside the arctangent table"); };
  const auto runSearch = [&] { return searchCourseSegment(search, ground.search, course); };   // as `BoundTree::segmentSearch` does
  if (!stepSegmentFrame(frame, search, world, course, runSearch, table)) throw SimFault("camera mode 1: the probe point is in no segment");
  return frame;
}

// The matrix the chase camera turns its offsets by: the identity turned about z, x and y by the camera's angles themselves (0x2CA5E0, 0x2CA680, 0x2CA720; not negated, and in the order z, x, y).
core::Mat4 turnByAngles(const core::Vec4& angles) {
  return core::rotateRows(core::rotationY(angles.y), core::rotateRows(core::rotationX(angles.x), core::rotateRows(core::rotationZ(angles.z), core::identity())));
}

}  // namespace

core::Vec4 stepChaseFilter(ChaseFilter& filter, const core::Vec4& carAngles, const RaceCameraConstants& k, float stackWord) {
  float turnX = wrapBy(core::angleDifference(carAngles.x, filter.x), k.chaseTurnX);
  float turnY = wrapBy(core::angleDifference(carAngles.y, filter.y), k.chaseTurnY);
  turnX = turnX * kChaseTurnXScale;
  turnY = turnY * k.chaseTurnYScale;
  const float turnZ = 0.0f * kChaseTurnXScale;
  filter.x = wrapBy(filter.x + turnX, k.filterX);
  filter.y = wrapBy(filter.y + turnY, k.filterY);
  filter.z = wrapBy(filter.z + turnZ, k.filterZ);
  filter.fourthLane = filter.fourthLane + stackWord;
  return core::scale({filter.x, filter.y, filter.z, filter.fourthLane}, -1.0f);
}

ChaseResult chasePose(ChaseFilter& filter, const core::Vec4& anglesBefore, const ChaseInput& in, const RaceCameraConstants& k) {
  requireGround(in.ground);
  ChaseResult out;
  out.pose.angles = anglesBefore;
  if (!in.frozen) out.pose.angles = stepChaseFilter(filter, in.car.angles, k, in.untraced.chaseStackWord);
  const core::Mat4 turn = turnByAngles(out.pose.angles);
  const float chaseBehind = k.chaseBehind;
  const core::Vec4 probeOffset{0.0f, k.chaseProbeDrop, (in.car.footprintRear - chaseBehind) - k.chaseProbeExtra, 1.0f};
  const core::Vec4 probe = core::add(in.car.carPosition, core::transform(turn, probeOffset));
  out.frame = probeFrame(in.ground, in.untraced.frameLeftover, probe, in.car.node, in.car.lateral);
  float depth = out.frame.depthForward;
  bool pulled = depth < 0.0f;
  if (!pulled) {
    depth = out.frame.depthBackward;
    pulled = depth < 0.0f;
  }
  float behind = chaseBehind;
  if (pulled) behind = depth * k.chaseDepthPull + behind;
  // 0x200974's sub.s; the extra chase camera is the patched game's mul.s there (camera_modes.h, the far chase framing).
  const float eyeAlong = in.farChase ? in.car.footprintRear * behind : in.car.footprintRear - behind;
  const core::Vec4 eyeOffset{0.0f, k.chaseEyeDrop, eyeAlong, 1.0f};
  out.pose.eye = core::add(in.car.bodyPosition, core::scale(core::transform(turn, eyeOffset), in.positionScale));
  return out;
}

CameraPose abovePose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, const core::Vec4& anglesBefore, float height, const RaceCameraConstants& k) {
  CameraPose pose;
  pose.angles = anglesBefore;
  pose.angles.x = k.abovePitch;
  pose.angles.y = wrapBy(-carAngles.y, k.aboveYaw);
  pose.angles.z = wrapBy(0.0f, k.aboveRoll);
  pose.eye = bodyPosition;
  pose.eye.y = bodyPosition.y - height;
  return pose;
}

CameraPose mirrorPose(const core::Vec4& bodyPosition, const core::Vec4& carAngles, float positionScale, const RaceCameraConstants& k) {
  const core::Vec4 along = core::scale({0.0f, 0.0f, k.mirrorBack, 1.0f}, positionScale);
  core::Mat4 frame = core::translated(core::identity(), along);
  frame = core::rotateRows(core::rotationZ(-carAngles.z), frame);
  frame = core::rotateRows(core::rotationX(-carAngles.x), frame);
  frame = core::rotateRows(core::rotationY(-carAngles.y), frame);
  CameraPose pose;
  pose.eye = core::add(bodyPosition, core::transform(frame, {0.0f, 0.0f, 0.0f, 1.0f}));
  core::Vec4 angles = carAngles;
  angles.y = wrapBy(angles.y + k.mirrorYaw.high, k.mirrorYaw);
  angles.x = -angles.x;
  angles.z = -angles.z;
  pose.angles = core::scale(angles, -1.0f);
  pose.eye.y = pose.eye.y - positionScale * k.mirrorDrop;
  return pose;
}

}  // namespace kamata::sim
