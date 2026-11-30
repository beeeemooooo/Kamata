#pragma once
// The glow of the logo's field drawn on the GPU (docs/behaviour/render-logo.md 2): one full-screen draw whose pixel shader is `foldGlow` (logo_glow.h) over the picture before this one. It is recorded into the
// field's pass between the model's base list and its environment list, where the game draws the glow; the pipeline blends nothing (the shader holds the whole fold).
#include <cstdint>
#include <memory>

#include "rhi/gpu.h"

namespace kamata::render {

class LogoGlowDraw {
 public:
  explicit LogoGlowDraw(rhi::Device& device);

  // Records the glow into the pass the caller has begun on `target`: the picture `before` (entry `picture` of the descriptor set at `heapBase`, the same size as `target`) read through the nine copies' maths,
  // `vertexAlpha` the copies' vertex alpha byte, `scale` the whole multiple of the 640 x 448 screen the pictures are.
  void record(rhi::CommandList& cl, std::uint32_t heapBase, std::uint32_t picture, std::uint32_t scale, std::uint32_t vertexAlpha, const rhi::Texture& target);

 private:
  std::shared_ptr<rhi::Pipeline> pipeline_;
};

}  // namespace kamata::render
