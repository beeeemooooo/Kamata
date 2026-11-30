#include "render/frontend/depth_of_field.h"

#include <string>

#include "render/frontend/detail/dof_bands.h"

namespace kamata::render {

namespace {

float reversedDepth(float distance, float nearPlane, float farPlane) { return (nearPlane * farPlane) / ((farPlane - nearPlane) * distance) - nearPlane / (farPlane - nearPlane); }

}  // namespace

core::Outcome<DepthOfField> planDepthOfField(const view::DepthOfFieldFacts& facts, const view::CameraFacts& camera) {
  using Result = core::Outcome<DepthOfField>;
  const float farStart = facts.rect[0], nearStart = facts.rect[1], farLength = facts.rect[2], nearLength = facts.rect[3];
  const bool farBandOn = farLength > 0.0f, nearBandOn = nearLength > 0.0f;
  if (facts.roundTrips == 0 || !(farBandOn || nearBandOn)) return Result::success(DepthOfField{});
  if (!(facts.projectionNear > 0.0f && facts.projectionFar > facts.projectionNear && camera.nearDistance > 0.0f && camera.farDistance > camera.nearDistance)) {
    return Result::failure("the depth of field has no usable planes: its projection's are " + std::to_string(facts.projectionNear) + " and " + std::to_string(facts.projectionFar) + ", the camera's " +
                           std::to_string(camera.nearDistance) + " and " + std::to_string(camera.farDistance));
  }
  const detail::DofProjection projection = detail::dofProjection(facts.projectionNear, facts.projectionFar);
  DepthOfField out;
  out.roundTrips = facts.roundTrips;
  const auto convert = [&](const detail::DofOps& ops, std::uint32_t& count, std::array<float, kDofBandsPerSide>& depth, std::array<float, kDofBandsPerSide>& alpha) {
    count = ops.count;
    for (std::uint32_t i = 0; i < ops.count; ++i) {
      depth[i] = reversedDepth(detail::dofViewDistanceOf(projection, ops.op[i].z), camera.nearDistance, camera.farDistance);
      alpha[i] = static_cast<float>(ops.op[i].alpha) / kGameAlphaOne;
    }
  };
  if (farBandOn) {
    const std::uint32_t z0 = detail::dofDepthOf(projection, farStart), z1 = detail::dofDepthOf(projection, farStart + farLength);
    convert(detail::farBand(z0, z1), out.farCount, out.farDepth, out.farAlpha);
  }
  if (nearBandOn) {
    const std::uint32_t z0 = detail::dofDepthOf(projection, nearStart), z1 = detail::dofDepthOf(projection, nearStart - nearLength);
    convert(detail::nearBand(z0, z1), out.nearCount, out.nearDepth, out.nearAlpha);
  }
  return Result::success(out);
}

}  // namespace kamata::render
