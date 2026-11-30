#pragma once
// One pass of a course block, or one sky record, lifted from its stream of vector-unit commands into meshes
// (docs/formats/COURSE_MODEL.md, 3 and 4). A stream is a series of batches. A batch unpacks its vertex data and then runs one
// program, and the program decides what the data is: strips of triangles (the most), camera-facing quads of a few anchors
// (billboards), the redraw of an earlier batch for a light glow, or nothing (a flip of the unit's two buffers). Strips become
// triangles; billboards and redraws stay records, because their corners depend on the camera, and so do the light points and the
// flare sprites of the glow passes.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "assets/geometry/mesh.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

struct BillboardAnchor {
  float position[3] = {};  // world
  float colourA[3] = {};   // the two colours the batch carries, 1.0 is the byte 0x80; the draw blends them by the time of day
  float colourB[3] = {};
};

// Quads that face the camera: for every anchor four corners, offset from the anchor by `corner` turned about the vertical axis
// to face the camera. Drawn as a strip of four.
struct BillboardBatch {
  Material material;
  float corner[4][3] = {};  // offsets, in the quad's own frame
  float uv[4][2] = {};
  bool hasColourA = false;
  bool hasColourB = false;
  std::vector<BillboardAnchor> anchors;
};

// The redraw of the batch `redraws` (an index in the pass's `order`) with new texture coordinates, for a light glow whose
// brightness depends on the angle to the camera.
struct RedrawBatch {
  float position[3] = {};
  std::vector<std::array<float, 2>> uv;
  std::int32_t redraws = -1;  // -1 when no batch precedes it
};

// Points of light for the course's glow (pass 2, docs/behaviour/course-lamps.md 2): the positions the batch lists and the two numbers the batch's unit keeps between batches, so a batch that
// carries none takes the last one's. `colour` is the four bytes as the game has them: the lamp's disc is drawn in the colour's bytes over 255 (an untextured colour) at the alpha byte `colour[3]`
// (over 128); `haloAlpha` (the unit's word 0x3B8, which the lifter first called the size) is the alpha at the centre of the four halo fans (over 128; 30 in every lamp seen).
struct GlowBatch {
  std::uint8_t colour[4] = {};
  std::uint8_t haloAlpha = 0;
  std::vector<std::array<float, 3>> positions;
};

// A flare sprite (pass 3): a rectangle given by two corner offsets from an anchor, a rectangle of the texture, and a parameter pair
// whose meaning the unit's program holds. The shape is kept between batches and a batch may bring only a new anchor.
struct SpriteInstance {
  Material material;
  float corner[2][3] = {};  // offsets from the anchor
  float uv[2][2] = {};      // 0 to 1 across the texture
  std::int16_t parameter[2] = {};
  float anchor[3] = {};     // world
};

enum class BatchKind : std::uint8_t { Strips, Billboards, Redraw, Flip, Glow, Sprite };

// Where a batch's result is, in the order the original draws them.
struct BatchRef {
  BatchKind kind = BatchKind::Strips;
  std::uint16_t program = 0;  // the program's address, as the stream names it
  std::uint32_t item = 0;     // Strips: an index in mesh.ranges; Billboards, Redraw, Glow and Sprite: in their lists; Flip: 0
};

struct PassGeometry {
  Mesh<CourseVertex> mesh;
  std::vector<BillboardBatch> billboards;
  std::vector<RedrawBatch> redraws;
  std::vector<GlowBatch> glows;
  std::vector<SpriteInstance> sprites;
  std::vector<BatchRef> order;
};

// The place in `pass.order` of the strip batch a redraw redraws, when it redraws one: nothing when no batch precedes it, when the batch two before it is not a strip batch (a flip of the unit's buffers) or
// when the redraw names an index the pass does not have (`checkInvariants` reports that last one).
std::optional<std::size_t> redrawnBatch(const PassGeometry& pass, const RedrawBatch& redraw);

// Whether the redraw's texture coordinates are one for each vertex the triangles of `range` name, counted from the first of them (the redraw draws the same triangles with new coordinates), and the
// vertices are all in the mesh. False for a range with no triangles.
bool redrawCovers(const PassGeometry& pass, const DrawRange& range, const RedrawBatch& redraw);

// What the programs of a stream are. A course block's strips carry their primitive in their packet tags; the sky's programs
// set it themselves, so the lifter takes it from the program.
enum class StreamKind : std::uint8_t { CourseBlock, Sky };

// The origin a block's vertices are relative to is set by the stream itself (a 3-float unpack at the unit's address 0x39B).
core::Outcome<PassGeometry> liftPass(std::span<const std::uint8_t> stream, StreamKind kind);

}  // namespace kamata::assets::geometry
