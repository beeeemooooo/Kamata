#pragma once
// The pass that draws the main menu's silhouette (K8; `0x2364F0`, docs/status/k8/playtest-9.md 4): the posed figure's triangles (about 15,000 a tick, `MenuFigureDraw`) rasterised by the GPU into a coverage
// picture of the game's 640 x 448 screen times the HUD layer's scale, which the layer shows through `kBoundPicture0`: a quad in the motion's colour at the fade's alpha, drawn where the builder put it among
// the layer's draws (over the dot lattice, under the lettering). The game draws the parts into a buffer where the first write of a pixel wins and composites it at one alpha; the picture is that buffer's
// coverage (every write is the same white, so the first-write rule needs no depth test), and the quad is the composite, so a pixel is blended once. Records into a command list the caller owns; the picture
// is drawn by `draw`, once a game tick (the figure has no history), and `bind` shows it again.
#include <cstdint>
#include <memory>
#include <optional>

#include "core/outcome.h"
#include "render/frontend/menu_figure_draw.h"
#include "rhi/gpu.h"

namespace kamata::render {

class MenuFigurePass {
 public:
  // `framesInFlight` corner buffers are kept, so a figure may be recorded while the GPU still reads an earlier one. Throws rhi::Error for no frame in flight or a device failure.
  MenuFigurePass(rhi::Device& device, std::uint32_t framesInFlight);
  ~MenuFigurePass();
  MenuFigurePass(const MenuFigurePass&) = delete;
  MenuFigurePass& operator=(const MenuFigurePass&) = delete;

  // Draws `figure` at the HUD layer's scale `layerScale` (`hudLayerScale` of the target) into the picture (`figure.width` times 448, times the scale; made again, after the GPU is past the old one, when either
  // changes), leaves it in the shader-read state and returns its descriptor heap index for `HudPass::record`. `slot` picks the corner buffer (modulo `framesInFlight`). **The corners are written into the mapped
  // buffer when this is called, with no fence:** the caller must have waited for the GPU to finish the last submission that recorded with the same slot. Fails, touching nothing, for a figure over
  // `kMaxMenuFigureTriangles` or a zero scale.
  core::Outcome<std::uint32_t> draw(rhi::CommandList& cl, const MenuFigureDraw& figure, std::uint32_t layerScale, std::uint32_t slot);

  // The picture the last `draw` made, in the shader-read state, with its descriptor heap index, for a frame that shows the same figure again (a draw between two game ticks); nothing when none has been drawn
  // or the scale or `layerWidth` differs from the picture's (the caller then draws).
  std::optional<std::uint32_t> bind(rhi::CommandList& cl, std::uint32_t layerScale, float layerWidth);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
