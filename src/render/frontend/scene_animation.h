#pragma once
// The animated props' textures in the scene (D65; docs/formats/COURSE_MODEL.md 9, `sim::animatedPropsChoice`). Built once at load after the textures are cut to the rectangles their draws sample:
//   1. the triangles of the course's blocks, sky and props whose texels (in the texture's own coordinates) fall in a patch's box are split off their mesh items into items of their own, in the same draw order,
//      each of a material of its own, an animated base (`SceneAnimatedMaterial`): a copy of the item's material that no other item names;
//   2. for each such material and each chain of its patch, a material that names the picture the chain makes of the rectangle those triangles read (`assets::expandVariantRect`: the base texture's texels with the
//      chain's runs and colours over them, cut by the crop rule, `cropAxis`), or the animated base itself where the chain leaves the picture as it is.
// Nothing changes at run time: a frame draws `SceneAnimation::choose` of the material. No material reads both patches (a triangle that does is refused), so every picture is cut to the few texels its patch takes.
#include "assets/render_assets.h"
#include "assets/texture/course_texture_table.h"
#include "assets/texture/course_texture_variants.h"
#include "core/status.h"
#include "render/frontend/scene.h"
#include "render/frontend/texture_crop_stats.h"

namespace kamata::render {

// Adds the animation of `variants` to `scene`, whose first `textures.size()` textures are the course's (in the keys' order, cut by `applyTextureCrops`). `translucent` is each course texture's translucency as the
// materials' state was chosen from it (`detail::TextureTable::translucent`): a variant that has a translucent texel its base picture has none of is refused, because the state of its material would be wrong. The variants'
// textures are counted in `stats`. Fails, the scene left part done, for a triangle that reads both patches, a glare or a blinking strip that reads a patch (they are not animated), and a rectangle the expansion
// refuses. Adds nothing for a course with no variants.
core::Status addAnimatedVariants(Scene& scene, const assets::CourseTextures& textures, const assets::CourseTextureVariants& variants, const std::vector<bool>& translucent, TextureCropStats& stats, CropOptions crop = {});

}  // namespace kamata::render
