#include "host/live/checking_sink.h"

#include <string>

#include "render/hud/hud_coverage.h"
#include "render/post/plan/resolve_inputs.h"

namespace kamata::host::live {

core::Outcome<std::uint64_t> CheckingSink::draw(const render::CommandStream* stream, SceneId scene) {
  using Result = core::Outcome<std::uint64_t>;
  if (scene == SceneId::Demo) return Result::failure("the checking sink reads the race's picture inputs and has no demo scene");
  const auto fence = inner_.draw(stream, scene);
  const std::uint64_t picture = pictures_++;
  if (!fence.ok() || stream == nullptr) return fence;   // a picture of nothing has no inputs
  const render::PictureInputs read = recorder_.readInputs();
  render::ResolveInputBytes inputs;
  inputs.width = read.width;
  inputs.height = read.height;
  inputs.colour = read.colour;
  inputs.motion = read.motion;
  inputs.reactive = read.reactive;
  inputs.depthPresent = read.depthPresent;
  inputs.jitterExpected = jitterExpected_;
  inputs.jitterX = stream->frame.jitter.x;
  inputs.jitterY = stream->frame.jitter.y;
  if (const core::Status resolve = render::checkResolveInputs(inputs); !resolve.ok()) return Result::failure("picture " + std::to_string(picture) + ": the resolve's inputs: " + resolve.error);
  const render::hud::HudCoverage coverage = render::hud::measureHudCoverage(read.hud, read.width, read.height);
  // A picture whose 2D layer is empty (the race-start flyover has no HUD) must leave the HUD target empty; any other must have the race HUD's coverage.
  const bool noLayer = stream->layer.quads.empty() && stream->layer.triangles.empty();
  if (noLayer && coverage.covered != 0) return Result::failure("picture " + std::to_string(picture) + ": the HUD target: " + std::to_string(coverage.covered) + " pixels have alpha though the 2D layer is empty");
  if (!noLayer)
    if (const core::Status hud = render::hud::checkHudCoverage(coverage); !hud.ok()) return Result::failure("picture " + std::to_string(picture) + ": the HUD target: " + hud.error);
  ++checked_;
  return fence;
}

}  // namespace kamata::host::live
