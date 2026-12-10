#pragma once
// The pass that draws the 2D layer (`render::Layer2d`, render-layer2d.md) into the HUD target (R4's `makeHudTarget`, render-post.md 4): the HUD's pictures uploaded once, a quad
// per instance read from a buffer, blending by the quad's mode into a premultiplied target. It records into a command list the caller owns, as the post passes do, and clears the
// target (a frame with nothing to draw still clears). The layer's coordinates are the game's 640 x 448 screen, shown 4:3 at the target's height and centred (render-layer2d.md 2).
#include <cstdint>
#include <memory>
#include <span>

#include "assets/hud/hud_art.h"
#include "core/status.h"
#include "render/frontend/layer2d.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The HUD's pictures on the GPU, with the descriptor set a pass reads them through: uploaded once and shared by every `HudPass` of a frame recorder (the HUD's pass and the pre-grade layer's, D912).
class HudSheets {
 public:
  // Uploads `sheets` (texture id `kFirstHudTexture + i` is sheet i). Throws rhi::Error for a device failure or for sheets that do not fit.
  HudSheets(rhi::Device& device, std::span<const assets::HudSheet> sheets);
  ~HudSheets();
  HudSheets(const HudSheets&) = delete;
  HudSheets& operator=(const HudSheets&) = delete;

  std::size_t count() const;
  std::uint32_t baseIndex() const;   // the descriptor set's first slot, which the pass's shader reads the sheets from

  // Writes `sheet` over sheet `index` (K8 H2: the menus' mode band is one sheet that changes with the frame): the same size as the sheet it replaces, waited for on the GPU. **The caller has seen to it that no
  // submission that draws with these sheets is still in flight.** Throws rhi::Error for an index or size that does not fit or a device failure.
  void replace(std::size_t index, const assets::HudSheet& sheet);

  // Hands the textures and the descriptor set to the device's retire queue, freed once the GPU is past `afterFence` (`Device::mark` when the last list that may draw with them was submitted): the sheets
  // a pass stops using (`HudPass::useSheets`) stay alive for the frames still in flight. The object must not be drawn with afterwards.
  void retire(std::uint64_t afterFence) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class HudPass {
 public:
  // Makes the pipelines of a pass that draws with `sheets` (shared: the pass keeps them alive). `framesInFlight` quad buffers are kept, so a frame may be recorded while the GPU still reads an earlier one.
  HudPass(rhi::Device& device, std::shared_ptr<const HudSheets> sheets, std::uint32_t framesInFlight);
  // Uploads `sheets` for this pass alone (texture id `kFirstHudTexture + i` is sheet i) and makes the pipelines. `framesInFlight` quad buffers are kept, so a frame may be recorded while the GPU
  // still reads an earlier one. Throws rhi::Error for a device failure or for sheets that do not fit.
  HudPass(rhi::Device& device, std::span<const assets::HudSheet> sheets, std::uint32_t framesInFlight);
  ~HudPass();
  HudPass(const HudPass&) = delete;
  HudPass& operator=(const HudPass&) = delete;

  // Draws with `sheets` from the next `record` on (playtest 2 A: the player's next race has other HUD pictures, its course's map). The pipelines and the quad buffers stay: the sheets are read through the bindless
  // heap index `record` passes. The caller retires the old sheets (`HudSheets::retire`) for the frames in flight.
  void useSheets(std::shared_ptr<const HudSheets> sheets);

  // The layer's own pictures go (retired: a frame in flight may still read them) until the next `record` makes them again (memory audit 2026-12-10, C). The layer is drawn whole every record.
  void releaseLayerPictures();

  // Appends the pass for `layer` to `cl` (open, the caller's), drawing into `hud` (RGBA8; the pass puts it in the render-target state). `frame` picks the quad buffer (modulo
  // `framesInFlight`). **The quads are written into the mapped buffer when this is called, with no fence:** the caller must have waited for the GPU to finish the last submission that recorded with the same `frame % framesInFlight`, and records once per slot per submission (the host's frame recorder passes its own slot index, so its slot count must be `framesInFlight`). The triangles are drawn among the quads by their `quadsBefore` (Layer2d: after every quad by default), from a second buffer written the same way, textured as the quads are when they name a sheet. Fails, touching nothing, for a layer over the quad or triangle capacity, a layer whose triangles are out of order (`trianglesInOrder`) or a quad or triangle that names a texture the pass does not hold.
  // `boundPictures` (Layer2d version 5): the descriptor heap index of each bound picture the layer may name (`kBoundPicture0` is [0]); the caller has put each in the shader-read state and keeps it alive
  // until the submission is done. A layer naming a bound picture past the span is refused.
  core::Status record(rhi::CommandList& cl, rhi::Texture& hud, const Layer2d& layer, std::uint32_t frame, std::span<const std::uint32_t> boundPictures = {});

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
