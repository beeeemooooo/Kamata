#pragma once
// The CPU-side meshes the geometry lifters produce: vertices, a triangle list, and the ranges of the list that share a material.
// Plain data, no graphics API type; the renderer uploads them. Every value is exactly representable (a position is a 16-bit
// integer over 16, a texture coordinate one over 4096, a colour byte over 128), so a mesh is the same on every host (but for the scenery objects' parts, whose texture coordinates `liftScenery` moves into a cut picture: a division, the same on every host, D528).
//
// Triangles come from strips as the game stores them: a strip of n vertices is the n - 2 triangles (k-2, k-1, k), whose winding
// alternates. The original does not cull by winding (it culls strips at run time, which is not data), so a renderer must not
// either.
#include <cstdint>
#include <vector>

#include "assets/geometry/material.h"

namespace kamata::assets::geometry {

struct CourseVertex {
  float position[3];
  float colour[4];  // red, green, blue, alpha; 1.0 is the byte 0x80
  float uv[2];      // over the texture, 0 to 1 across it
};

struct CarVertex {
  float position[3];  // in the part's own frame
  float normal[3];    // zero where the block type has none
  float colour[4];
  float uv[2];
};

// Triangles [firstIndex, firstIndex + indexCount) of the mesh's index list, drawn with `material`.
struct DrawRange {
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
  Material material;
};

template <class Vertex, class Range = DrawRange>
struct Mesh {
  std::vector<Vertex> vertices;
  std::vector<std::uint32_t> indices;  // three to a triangle
  std::vector<Range> ranges;
};

// The triangles of a strip of `length` vertices that start at vertex `first`.
inline void appendStripTriangles(std::vector<std::uint32_t>& indices, std::uint32_t first, std::uint32_t length) {
  for (std::uint32_t k = 2; k < length; ++k) {
    indices.push_back(first + k - 2);
    indices.push_back(first + k - 1);
    indices.push_back(first + k);
  }
}

}  // namespace kamata::assets::geometry
