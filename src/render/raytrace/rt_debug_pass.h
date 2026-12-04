#pragma once
// The check picture of the ray-traced world (K9 RT1): a ray from the camera through every pixel into the frame's top-level structure, drawn as the distance to the first hit, the instance hit or the material hit,
// into a picture of its own. It is a dev view, not a feature: it shows that the structure matches the scene (the cars, the props and the course where the facts put them, the off-screen objects aside). Never made
// unless a tool or a dev flag asks for it.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "render/frontend/command_stream.h"
#include "render/raytrace/ray_trace_scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

// `Material` colours by the geometry's row (a hash of the material id); `Classes` (RT M4, `--rt-view materials` of the tools) colours by the material class the runtime table gives the material's texture.
enum class RtDebugView : std::uint8_t { None, Distance, Instance, Material, Classes };

class RtDebugPass {
 public:
  explicit RtDebugPass(rhi::Device& device);
  ~RtDebugPass();
  RtDebugPass(const RtDebugPass&) = delete;
  RtDebugPass& operator=(const RtDebugPass&) = delete;

  // Traces `frame`'s camera rays (its unjittered view-projection) into unit `unit`'s structure, whose build the list has already recorded, and writes the picture of `view` at `width` x `height` (made at the first use and
  // again when the size changes: the caller has waited for the GPU before a change). Outside a render pass.
  void record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, RtDebugView view, std::uint32_t width, std::uint32_t height);

  // The Classes view's data (RT M4): one packed RGBA8 colour per material of the scene in place (`rtMaterialPalette`), which goes to a buffer of this pass's own, made here and only here: a renderer that never asks for the
  // Classes view holds none. An empty palette drops the buffer (the view then draws olive, `kNoDataColour`, everywhere). The old buffer is retired after the lists submitted so far (so no recorded but unsubmitted list may have used the pass: the contract of a scene swap).
  void setMaterialPalette(std::vector<std::uint32_t> palette);

  // One picture per frame unit (a size change retires the old one after the lists submitted so far). The picture of the unit last recorded (RGBA8, the copy-source state is the reader's: `readTexture`); null before the first `record`.
  std::shared_ptr<rhi::Texture> picture() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// The inverse of a game row matrix (`world = clip * inverse`), in double and rounded: for the camera's rays. A singular matrix gives the zero matrix.
core::Mat4 rtInverse(const core::Mat4& m);

}  // namespace kamata::render
