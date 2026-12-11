#pragma once
// The bounds of the alpha a scene item's pixels carry, worked out once from the scene's own data (its vertices and the texels its coordinates can reach), with no device: what `planSteps` and the pipelines read to draw an item in fewer and cheaper steps than its material's (`makeItemSteps`, pipelines.h).
//
// A course texture is a page of the game's texture memory, and a material is blended and alpha-tested when anything in its page or in any vertex of the course is translucent (`convertCourseMaterial`); most draws read a
// corner of the page where every texel's alpha is one.
#include "render/execute/step_plan.h"
#include "render/frontend/scene.h"

namespace kamata::render {

// The bounds of scene.hlsl's `alpha` over every pixel of `item` of `mesh`, drawn with its own material by a world or a sky pass (no tint, no light: the vertex's alpha, times the texel's where the material reads it, or the
// texel's alone for a decal). The texels are the ones the item's coordinates can reach at every level the material reads, through its wraps (the rules of `texture_crop`: a clamp clips, a region clamp clips to the
// region, a repeat that comes near an edge and a region repeat reach the whole axis), with the bilinear read's neighbours. A window glass's redraw, whose coordinates are shifted each frame, reaches the whole
// texture. Says nothing (`AlphaBounds{}`) for an item it cannot bound: a material, texture or index the scene lacks, a level with no texels.
AlphaBounds itemAlphaBounds(const Scene& scene, const SceneMesh& mesh, const MeshItem& item);

}  // namespace kamata::render
