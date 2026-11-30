#pragma once
// The logo's model drawn into the logo's picture (docs/behaviour/render-logo.md 4): the vertex buffer of the five parts, the two pipelines of the game's car builder's two lists (a base list that writes the plate's
// depth, an environment list that adds the sphere picture at the ambient weight) and the root constants of a part's draw. `LogoPass` owns one and records the two lists into the field's pass in the game's order: the base list first, the glow, then the environment list; the picture's depth buffer is the pass's.
#include <cstdint>
#include <memory>

#include "render/frontend/logo_draw.h"
#include "render/frontend/logo_model.h"
#include "rhi/gpu.h"

namespace kamata::render {

class LogoModelDraw {
 public:
  // Uploads the model's triangles and makes the pipelines. `imageCount` is the number of pictures the pass holds: the model's sphere picture is one of them. Throws rhi::Error for a model whose sphere is not one
  // of the pictures or whose parts do not lie in its vertices, or a device failure.
  LogoModelDraw(rhi::Device& device, const LogoModel& model, std::uint32_t imageCount);

  // Both record the parts `draw` names into the pass the caller has begun on `target` with a depth buffer (cleared with it). `heapBase` is the base of the pass's descriptor set (the sphere is entry
  // `LOGO_SLOT_IMAGE + environmentImage`), and `scale` the whole multiple of the 640 x 448 screen the picture is: a field pixel is `scale` columns and `2 * scale` rows.
  void recordBase(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target);
  void recordEnvironment(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target);

 private:
  enum class List { Base, Environment };
  void record(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target, List list);
  std::array<LogoModelPart, kLogoParts> parts_;
  LogoScene scene_;
  std::uint32_t ambientWeight_ = 0;   // the scene's ambient over 0x80, a whole number (checked at construction)
  std::uint32_t environmentImage_;
  std::shared_ptr<rhi::Buffer> vertices_;
  std::shared_ptr<rhi::Pipeline> base_, environment_;
};

}  // namespace kamata::render
