#pragma once
// What the triangles of a scene item say of how it may be drawn, from the mesh alone, with no device (K13 performance round 6): whether the item overlaps itself in one plane, which `makeItemSteps` asks before it draws a
// band pair whole and then marks it (`planSteps`'s `tiesInPlane`, step_plan.h).
#include <cstddef>

#include "render/frontend/scene.h"

namespace kamata::render {

// The most triangles of an item whose pairs are all looked at; a larger item (none of a course's: the largest whole-then-mark item has 58) is taken as overlapping.
inline constexpr std::size_t kMostOverlapTriangles = 8192;

// Whether two triangles of `item` lie in one plane and cover a common part of it (more than a shared edge or corner), in the mesh's own space: their pixels there have the same depth, so which of them is left depends on
// the order and the steps they are drawn in, and `planSteps` keeps the band pair for the item. The mesh's space is the world's for the items this is asked of (the course's and the sky's are drawn with the identity,
// course_draws.cpp), and any one transform of the whole item keeps what is of one plane so. Says yes rather than no: planes nearer than a ten-thousandth of the item's farthest coordinate count as one, any common area
// counts (a corner that is on another triangle's edge only to a rounding may), and so does an item it cannot read (an index past the mesh's, a corner that is not finite) or will not (more than `kMostOverlapTriangles`).
// Triangles that only cross each other are not looked for: they share a line, not an area.
bool itemOverlapsItselfInPlane(const SceneMesh& mesh, const MeshItem& item);

}  // namespace kamata::render
