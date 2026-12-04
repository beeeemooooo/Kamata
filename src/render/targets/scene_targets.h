#pragma once
// What a frame's scene passes draw into and the passes after them read (docs/behaviour/render-execute.md 1): scene colour, motion vectors (texture units, from
// the surface now to where it was in the last frame), the reactive mask (1 where the surface blends) and the depth with its stencil (reversed-Z). The executor
// draws into them, the temporal resolve (render/post) reads them, and the readback of a picture reads the colour. Made by the caller, so a change of the render
// size (dynamic resolution) is new targets, not a new executor.
#include <cstdint>
#include <memory>

#include "rhi/gpu.h"

namespace kamata::render {

// The stencil bit that mirrors the top bit of the picture's alpha (the original's destination alpha test reads it): the car passes write it and test it, the scene starts with it set (the depth's
// clear value carries it).
inline constexpr std::uint8_t kMarkStencilBit = 0x80;

// The scene targets' clear values are their own (`texture->desc().clear`): the scene pass reads them from the targets, so that what a target is created with and what it is cleared to cannot drift. The colour
// is cleared to black with alpha one and then filled with the frame's fog colour by the pass's first draw (render/execute/background_fill.h), since the fog colour changes with the course and a clear to it would
// differ from the creation value.
// The scene targets' formats, by slot: what the targets are made with and what every pipeline that draws into them is made for.
inline constexpr rhi::Format kSceneColourFormat = rhi::Format::RGBA16F;
inline constexpr rhi::Format kSceneMotionFormat = rhi::Format::RG16F;
inline constexpr rhi::Format kSceneReactiveFormat = rhi::Format::R8Unorm;
inline constexpr rhi::Format kSceneDepthFormat = rhi::Format::D32S8;
// RT lighting L4: the fourth colour attachment of the scene pass under RT lighting only (the executor makes and owns it; the hosts' targets are three): the light the albedo of a course or object pixel was multiplied by, for the
// dynamic light's pass (docs/status/rt/l4.md).
inline constexpr rhi::Format kSceneLightFormat = rhi::Format::RGBA16F;

struct SceneTargets {
  std::shared_ptr<rhi::Texture> colour;    // RGBA16F
  std::shared_ptr<rhi::Texture> motion;    // RG16F
  std::shared_ptr<rhi::Texture> reactive;  // R8
  std::shared_ptr<rhi::Texture> depth;     // D32S8
  std::uint32_t width = 0, height = 0;
};

// Throws rhi::Error for a device failure.
SceneTargets makeSceneTargets(rhi::Device& device, std::uint32_t width, std::uint32_t height);

// Whether `targets` are the four textures of the formats and the size they claim: the error names the first that is not. The passes that read them check this once, when
// they are made.
const char* sceneTargetsProblem(const SceneTargets& targets);

}  // namespace kamata::render
