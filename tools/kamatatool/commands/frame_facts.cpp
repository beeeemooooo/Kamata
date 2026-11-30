#include "commands/frame_facts.h"

#include <algorithm>

#include "core/rotation.h"
#include "sim/car_draw_frame.h"

namespace kamata::tool {

namespace {

namespace geo = assets::geometry;

// The middle of the box of a block's first pass.
core::Vec4 blockCentre(const geo::CourseBlock& block) {
  float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
  for (const geo::CourseVertex& v : block.passes[0].mesh.vertices) {
    for (int a = 0; a < 3; ++a) {
      lo[a] = std::min(lo[a], v.position[a]);
      hi[a] = std::max(hi[a], v.position[a]);
    }
  }
  if (block.passes[0].mesh.vertices.empty()) return {0.0f, 0.0f, 0.0f, 1.0f};
  return {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f, 1.0f};
}

}  // namespace

view::ViewFacts makeFrameFacts(const FrameSource& source, const FrameFactsOptions& options) {
  view::ViewFacts facts{};
  const geo::CourseVisibility& visibility = source.assets.course.geometry.visibility;
  const geo::VisibilityList& list = visibility.list(options.section, options.octant);
  const std::size_t count = std::min({list.blocks.size(), options.maxBlocks, static_cast<std::size_t>(view::kMaxDrawnBlocks)});
  facts.course.blockCount = static_cast<std::uint16_t>(count);
  for (std::size_t i = 0; i < count; ++i) facts.course.blocks[i] = {list.blocks[i], 0};

  const core::Vec4 middle = count > 0 ? blockCentre(source.assets.course.geometry.blocks[list.blocks[0]]) : core::Vec4{};
  facts.camera.pose = core::rotationY(options.yaw);
  const core::Vec4 offset = core::transform(facts.camera.pose, options.eyeOffset);
  facts.camera.pose.row[3] = {middle.x + offset.x, middle.y + offset.y, middle.z + offset.z + options.step, 1.0f};
  facts.camera.verticalFieldOfView = 0.9f;
  facts.camera.horizontalFieldOfView = 1.2f;
  facts.camera.nearDistance = 4.0f;
  facts.camera.farDistance = 60000.0f;
  facts.camera.cut = 1;

  facts.carCount = static_cast<std::uint8_t>(std::min<std::size_t>(kFrameCars, source.assets.carModels.size()));
  for (std::uint8_t i = 0; i < facts.carCount; ++i) {
    view::CarFacts& car = facts.cars[i];
    const core::Mat4 heading = core::rotationY(options.yaw);
    const core::Vec4 place = core::transform(heading, {(static_cast<float>(i) - 1.0f) * 60.0f, 0.0f, 40.0f + 50.0f * static_cast<float>(i), 0.0f});
    const core::Vec4 position = {facts.camera.pose.row[3].x + place.x, facts.camera.pose.row[3].y + 40.0f, facts.camera.pose.row[3].z + place.z + 80.0f, 1.0f};
    // The pose and the wheels' anchors in the form the race's adapter makes them (view.md 1): `bodyMatrix` turns by minus its angle, so the heading goes in negated; the position is in
    // the course's units; a frame car's wheels hang at the build's height.
    const sim::BuiltCar& built = source.cars[i].built;
    const sim::CarDrawFrame frame = sim::carDrawFrame({0.0f, 0.0f - options.yaw, 0.0f, 1.0f}, position, built, {built.wheels[0].rideVector.y, built.wheels[1].rideVector.y, built.wheels[2].rideVector.y, built.wheels[3].rideVector.y});
    car.pose = frame.pose;
    for (unsigned w = 0; w < view::kWheelsPerCar; ++w) car.wheels[w].anchor = frame.wheelAnchors[w];
    car.model = i;
    car.detail = i;
    car.visible = true;
    car.cut = 1;
  }
  facts.light.count = 1;
  facts.light.directional[0] = {{0.3f, -0.8f, 0.5f, 0.0f}, {0.6f, 0.6f, 0.6f}};
  facts.light.ambient = {0.45f, 0.45f, 0.45f};
  facts.fog = {3000.0f, 20000.0f, {0.55f, 0.65f, 0.85f}, 3000.0f};   // the ramp starts at the near word here (hand-made facts)
  return facts;
}

}  // namespace kamata::tool
