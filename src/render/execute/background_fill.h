#pragma once
// The scene pass's first draw (docs/behaviour/render-execute.md): the scene colour is cleared to its creation value (render/targets/scene_targets.h) and this draw fills it with the frame's background, the fog's
// colour, which changes with the course and so cannot be the creation value. One triangle over the whole picture, the colour target alone written (the motion vectors and the reactive mask keep their clears),
// the depth and stencil untouched. Recorded into the scene pass right after it begins, with the scene's targets attached.
#include <cstdint>
#include <memory>

#include "core/vec4.h"
#include "rhi/gpu.h"

namespace kamata::render {

class BackgroundFill {
 public:
  explicit BackgroundFill(rhi::Device& device);

  // `colour` as the frame's `background`, with the alpha the target was cleared to (the picture's alpha is not changed by the fill).
  void record(rhi::CommandList& cl, const core::Vec4& colour, float alpha, std::uint32_t width, std::uint32_t height) const;

 private:
  std::shared_ptr<rhi::Pipeline> pipeline_;
};

}  // namespace kamata::render
