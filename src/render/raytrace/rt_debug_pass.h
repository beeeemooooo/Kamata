#pragma once
// The check picture of the ray-traced world (K9 RT1): a ray from the camera through every pixel into the frame's top-level structure, drawn as the distance to the first hit, the instance hit or the material hit,
// into a picture of its own. It is a dev view, not a feature: it shows that the structure matches the scene (the cars, the props and the course where the facts put them, the off-screen objects aside). Never made
// unless a tool or a dev flag asks for it.
#include <cstdint>
#include <memory>

#include "render/frontend/command_stream.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

enum class RtDebugView : std::uint8_t { None, Distance, Instance, Material };

class RtDebugPass {
 public:
  explicit RtDebugPass(rhi::Device& device);
  ~RtDebugPass();
  RtDebugPass(const RtDebugPass&) = delete;
  RtDebugPass& operator=(const RtDebugPass&) = delete;

  // Traces `frame`'s camera rays (its unjittered view-projection) into unit `unit`'s structure, whose build the list has already recorded, and writes the picture of `view` at `width` x `height` (made at the first use and
  // again when the size changes: the caller has waited for the GPU before a change). Outside a render pass.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, RtDebugView view, std::uint32_t width, std::uint32_t height);

  // One picture per frame unit (a size change retires the old one after the lists submitted so far). The picture of the unit last recorded (RGBA8, the copy-source state is the reader's: `readTexture`); null before the first `record`.
  std::shared_ptr<rhi::Texture> picture() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// The inverse of a game row matrix (`world = clip * inverse`), in double and rounded: for the camera's rays. A singular matrix gives the zero matrix.
core::Mat4 rtInverse(const core::Mat4& m);

}  // namespace kamata::render
