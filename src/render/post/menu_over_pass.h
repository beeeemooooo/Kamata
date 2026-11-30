#pragma once
// An RGBA8 picture drawn over an output (docs/behaviour/race-flow-host.md 4): a menu's layer (premultiplied), drawn into the HUD target by the HUD pass, is put over the picture the loop has just drawn
// (the frozen race behind the pause menu), or over black; or a scene picture (opaque: its alpha is not read) is laid over another with a constant alpha, the status report's dissolve between two car shots
// (docs/behaviour/render-post.md). The blend is (one, one minus source alpha) on the colour of the picture times the alpha; the output's alpha stays.
#include <cstdint>
#include <memory>

#include "core/status.h"
#include "rhi/gpu.h"

namespace kamata::render {

class MenuOverPass {
 public:
  // What the picture's alpha means: `Premultiplied` the colour already holds its coverage (a menu's layer); `Opaque` the picture covers everything and only the pass's alpha says how much of it shows.
  enum class Source : std::uint8_t { Premultiplied, Opaque };
  // `picture` is RGBA8 and sampled (`UseShaderRead`). Throws rhi::Error for a device failure or a picture that is not RGBA8.
  MenuOverPass(rhi::Device& device, std::shared_ptr<rhi::Texture> picture, Source source = Source::Premultiplied);
  ~MenuOverPass();
  MenuOverPass(const MenuOverPass&) = delete;
  MenuOverPass& operator=(const MenuOverPass&) = delete;

  // Appends the pass to `cl` (open, the caller's): the picture (which the caller has drawn) over `output` (RGBA8, the picture's size), which keeps what is under it, at `alpha` (0 to 1). Fails, touching nothing, for another size or format or an alpha outside 0 to 1 (or a NaN).
  core::Status record(rhi::CommandList& cl, rhi::Texture& output, float alpha = 1.0f);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
