#pragma once
// The player's "Texture filtering" choice (kamata.ini `texture_filtering`, `Settings::textureFiltering`): the world's textures (the course, the sky, the cars, the scenery and the props: every material the scene shader reads)
// read through the 16x anisotropic sampler at the hardware's gradient-based level of detail, trilinear over full mip chains down to one texel. Two steps, both made once by the scene's load and only there, before
// the scene is uploaded (`chooseRayTracing`, rt_frame.h, is that place; ray-traced reflections need the same mip levels and share the pass):
//   1. `extendTextureMips`: every texture's chain is extended to 1 x 1 (the game's own levels stay as they are);
//   2. `enableAnisotropicFiltering`: every textured material whose wraps the sampler can do gets `Material::aniso`.
// The HUD, the menus and every other shader are untouched (they are point-filtered and do not read the scene's materials).
#include <cstddef>
#include <cstdint>

#include "render/frontend/scene.h"

namespace kamata::render {

// Gives every texture of the scene the rest of its chain down to one texel (a texture with one level, or a short chain: the levels after the last one it has), each level the box filter of the one above it, the colour
// weighted by the alpha so that a cut-out's hidden colour does not darken its edge. The levels the game made stay as they are, and a texture that holds a placeholder (a level whose texels are not width x height, or a
// level of no size) is left alone. Idempotent: a chain that reaches one texel is not touched, so a second call adds nothing.
//
// Alpha-tested cut-outs (the fences, the trees and the crowds: a texture that a material under a Greater or GreaterEqual alpha test reads) keep their coverage: in each level the pass adds, the alpha is scaled up (never
// down, and not past the finest level's own largest alpha) until the fraction of texels that pass the test is the finest level's (the first alpha-tested material's test, when a texture is read under several), so that a
// distant fence does not thin out into nothing. The texels of the levels the game made are never changed. Returns the bytes added.
std::uint64_t extendTextureMips(Scene& scene);

// What `enableAnisotropicFiltering` found, for the log line and the tests: the counts are of the scene's textured materials.
struct TextureFilteringStats {
  std::size_t textured = 0;         // textured materials
  std::size_t anisotropic = 0;      // those that got `Material::aniso`
  std::size_t regionWraps = 0;      // left out: a region wrap mode on either axis (the sampler cannot do those)
  std::size_t pointFiltered = 0;    // of `anisotropic`: the game reads them point-filtered (neither its magnifying nor its minifying filter is linear)
  std::size_t mipmapped = 0;        // of `anisotropic`: the game reads mip levels of them
  std::size_t alphaTested = 0;      // of `anisotropic`: under an alpha test
  std::uint64_t mipBytes = 0;       // what `extendTextureMips` added, when it was made with this call (`prepareTextureFiltering`)
};

// Sets `Material::aniso` on every textured material of the scene whose two wraps are plain repeat or clamp (the point-filtered ones too: see docs/behaviour/render-frontend.md, Sampling), with `maxMipLevel` the last level
// of its texture's chain as the scene holds it now, so call it after `extendTextureMips`. Idempotent.
TextureFilteringStats enableAnisotropicFiltering(Scene& scene);

// Both steps, for a scene whose load chose texture filtering: the pass and the flags, the pass's added bytes in the result.
TextureFilteringStats prepareTextureFiltering(Scene& scene);

}  // namespace kamata::render
