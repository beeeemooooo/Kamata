#pragma once
// Each scene texture cut to the rectangle its draws sample (docs/status/k8/memory.md P1). A course's texture is mostly a page of the game's texture memory named under one of a hundred palettes and
// sampled in a small corner of it; the scene kept every page whole, under every palette (about 1.3 GB a race, about 6 % of it ever read).
//
// The rectangle of a texture is the union, over every sampler of it, of the texel boxes its coordinates cover: the meshes' items (the course's blocks, the sky, the props, the cars and their shadows, the
// scenery, the menus' models), the course's glares (`SceneGlare::uv`) and blinking strips (their vertices). Each sampler's box is taken in the texture's own texel space through its material's wrap per
// axis: a clamp clips it to the texture, a region clamp to the region (the shader clamps to the region's texels' centres), a repeat must stay inside the texture. The texture is kept whole, and said why,
// when any of its samplers cannot be bounded so: a region repeat (the game's bitwise rule), a repeat past an edge on either axis, a coordinate shifted at run time (a window glass's redraw), a sampler
// outside the meshes, glares and strips (the reflection maps, the effects, the character, the menu floor and its platform, the turntable sweep), or no sampler at all. `planTextureCrops` walks every
// field of `Scene` (a structured binding: a new field does not compile until it is handled or said to sample nothing).
//
// The rectangle is the box with a border, aligned so that every mip level crops alike: the border is one texel and a half of the chain's last level (2^(levels - 1) texels of the first, times 1.5), the
// corners are multiples of 2^(levels - 1), and the size is a power of two (so that the shader's move from the texture's texel space to the rectangle's is exact in float), inside the texture; an axis whose
// box with its border reaches an edge that a repeat would cross is kept whole. The coordinates and the region words are not changed: the shader works in the texture's own texel space as before and
// moves to the rectangle at the read (`SceneTexture::crop`, the material row's crop words).
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "assets/texture/course_texture_table.h"
#include "core/outcome.h"
#include "render/frontend/scene.h"
#include "render/frontend/texture_crop_stats.h"

namespace kamata::render {

struct CropRect {
  std::uint32_t x = 0, y = 0, width = 0, height = 0;   // in the first level's texels
  bool operator==(const CropRect&) const = default;
};

// One texture's plan: its rectangle, or none and why it is kept whole.
struct TextureCrop {
  std::optional<CropRect> rect;
  KeptWhole why = KeptWhole::Unsampled;   // meaningful where `rect` is none
};
using TextureCrops = std::vector<TextureCrop>;   // by texture id

// The rectangle of each of the scene's textures, from its levels' sizes (texels need not be there), its materials and every sampler of it (above).
TextureCrops planTextureCrops(const Scene& scene, CropOptions options = {});

// The planner's own rule for one axis, exported so that anything else cut from a texture is cut alike (the animated variants, `addAnimatedVariants`): the texels [lo, hi] of an axis `size` texels long with
// `levels` mip levels, widened by `cropBorder(levels)` and aligned, as a power-of-two extent inside the axis (the axis whole when a repeat would cross its edge, or the last levels have stopped halving).
double cropBorder(std::uint32_t levels);   // a bilinear read's neighbour at every level, with room for the read's rounding: 1.5 texels of the chain's last level
void cropAxis(double lo, double hi, bool repeats, std::uint32_t size, std::uint32_t levels, std::uint32_t& origin, std::uint32_t& extent);

// A scene texture whose texels the scene does not hold yet: the course's, indexed in the assets (`assets::RenderAssets::courseTextures`), by the scene's texture id.
struct IndexedTexture {
  TextureId id{};
  const assets::CourseTexture* texture = nullptr;
};

// Plans the scene's crops and applies them: each indexed texture is expanded in its rectangle (or whole, when it is kept whole: `assets::expandTextureRect`), each other texture cut to its
// rectangle (`cropTexture`); what that did is returned. Fails, the scene left part done, for an indexed texture whose id the scene lacks, whose scene texture already holds texels or whose levels'
// sizes are not the scene's, and for a rectangle the expansion refuses.
core::Outcome<TextureCropStats> applyTextureCrops(Scene& scene, std::span<const IndexedTexture> indexed, CropOptions options = {});

// The texels of `texture`'s levels inside `rect` (each level's: the rectangle shifted right by the level), and the crop recorded (`SceneTexture::crop`). A level that holds no texels (released)
// gives a level of the rectangle's size with none (the upload refuses it, as it does the whole texture's).
SceneTexture cropTexture(const SceneTexture& texture, const CropRect& rect);

}  // namespace kamata::render
