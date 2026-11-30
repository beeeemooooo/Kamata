#pragma once
// The HUD's own target (docs/behaviour/render-post.md 4): drawn apart from the scene and put over the resolved picture at the end, so that the temporal
// resolve never smears the HUD and an upscaler (K3b) never sees it. RGBA8, the output's size, **premultiplied**: the HUD's pass blends with colour factors
// (source alpha, one minus source alpha) and alpha factors (one, one minus source alpha) for a normal quad, and (source alpha, one) with the alpha left
// as it was for an additive one; the target starts each frame as transparent black, so the colour it ends with already holds its alpha.
#include <cstdint>
#include <memory>

#include "rhi/gpu.h"

namespace kamata::render {

// Throws rhi::Error for a device failure.
std::shared_ptr<rhi::Texture> makeHudTarget(rhi::Device& device, std::uint32_t width, std::uint32_t height);

// The pass that draws the HUD into `hud`: it clears the target to transparent black (a frame with no HUD still clears), so the caller always begins it, with
// no quad when there is nothing to draw. `hud` must be in the render-target state (`use(hud, UseRenderTarget)` before beginPass).
rhi::PassDesc hudPass(rhi::Texture& hud);

}  // namespace kamata::render
