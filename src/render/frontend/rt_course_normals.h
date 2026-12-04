#pragma once
// RT lighting L2a, piece 1: the course's vertex normals, made once at load (docs/status/rt/l1.md section 3; the game's course meshes carry a zero normal). Area-weighted, welded by exact position across every block, and split at
// a crease (`kRtCreaseCosine`). The course's strips keep the game's alternating winding, so the sign of a face's normal is not known: the normals are used as **lines** (a normal and its negative are the same), every face at
// a position is aligned to the first one before it is added, and the bake is two-sided (one light value for the side the stored normal points to, one for the other). Plain data, no graphics API.
//
// A mesh vertex holds one normal. The positions are welded across meshes (a block's seam keeps one smoothing group), but the vertices are not duplicated (the scene and its hash stay as they are): a vertex whose own faces
// straddle a crease takes the smoothing group of the largest of its faces by area, and is counted in `straddlingVertices` (the stats are logged at load).
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render {

struct CourseNormalStats {
  std::uint64_t vertices = 0;             // the vertices of the meshes that were given normals
  std::uint64_t weldedPositions = 0;
  std::uint64_t splitPositions = 0;       // positions whose faces fall in more than one smoothing group
  std::uint64_t straddlingVertices = 0;   // vertices whose own faces fall in more than one group (they take the largest's)
  std::uint64_t triangles = 0;
  std::uint64_t degenerateTriangles = 0;
};

// The core: unit normals for `positions`, given the triangles as indices into them (3 to a triangle); a position no non-degenerate triangle uses gets (0, 0, 0). `positions` holds each mesh vertex of the set; equal
// positions (bit for bit) are welded. Deterministic: the order of the triangles is the only order used.
std::vector<std::array<float, 3>> weldedVertexNormals(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, float creaseCosine, CourseNormalStats* stats = nullptr);

// Sets `SceneVertex::normal` of every vertex of the course's meshes (`scene.courseBlocks`): the triangles of the items that are not billboards (a billboard's `normal` is its corner offset: it stays). A vertex of a billboard-only
// range, or of no triangle, keeps the zero normal. Returns the stats. Call it once, before the scene is uploaded (the vertices are copied there).
CourseNormalStats addCourseNormals(Scene& scene, float creaseCosine);

}  // namespace kamata::render
