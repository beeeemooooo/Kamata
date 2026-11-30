#include "assets/geometry/car_part.h"

#include <cstdio>
#include <string>

#include "assets/geometry/material_state.h"
#include "assets/geometry/register_writes.h"
#include "assets/geometry/units.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::size_t kMaxChunks = 1024;       // a part is a few dozen chunks; more is a walk that has lost its way
constexpr std::size_t kQuadword = 16;
constexpr std::size_t kChunkSizeAt = 0xE;      // the chunk's size in quadwords, in the first block's header
constexpr std::size_t kTypeAt = 15;            // the block's type, in its header
constexpr std::uint64_t kEndOfChunk = 0x8000;  // the header's last-block bit

// What a vertex of each block type holds and where, in bytes from the vertex's start (the position is always at 0).
struct Layout {
  std::uint8_t stride;
  std::int8_t normal;  // -1: none
  std::int8_t colour;  // -1: none; an RGBA of four bytes
  std::int8_t alpha;   // -1: none; a single byte, the colour being white
  std::int8_t uv;      // -1: none
};
constexpr Layout kLayouts[kLastBlockType + 1] = {
    {0, -1, -1, -1, -1},    // 0: not a vertex block
    {0x0A, -1, 6, -1, -1},  // 1: position, colour
    {0x10, 6, 12, -1, -1},  // 2: position, normal, colour
    {0x0E, -1, 6, -1, 10},  // 3: position, colour, texture coordinate
    {0x10, 6, -1, -1, 12},  // 4: position, normal, texture coordinate
    {0x12, 6, -1, 16, 12},  // 5: ... and alpha
    {0x10, 6, -1, -1, 12},  // 6: as 4, with an environment pass
    {0x12, 6, -1, 16, 12},  // 7: as 5, with an environment pass
    {0x10, 6, -1, -1, 12},  // 8
    {0x10, 6, -1, -1, 12},  // 9
    {0x0A, -1, -1, -1, 6},  // 10 to 16: position, texture coordinate
    {0x0A, -1, -1, -1, 6}, {0x0A, -1, -1, -1, 6}, {0x0A, -1, -1, -1, 6},
    {0x0A, -1, -1, -1, 6}, {0x0A, -1, -1, -1, 6}, {0x0A, -1, -1, -1, 6},
};

std::string refuse(std::size_t at, const std::string& what) {
  char where[48];
  std::snprintf(where, sizeof where, " at offset 0x%zX", at);
  return "part source: " + what + where;
}

class PartLifter {
 public:
  PartLifter(const FileView& file, std::size_t sourceAt) : file_(file), r_(file), sourceAt_(sourceAt) {}

  core::Outcome<CarPart> run();

 private:
  // What one block took: its bytes (padded to a quadword) and whether it is the last of its chunk.
  struct Step {
    std::size_t bytes = 0;
    bool lastOfChunk = false;
  };
  core::Outcome<Step> liftBlock(std::size_t block, std::size_t chunkEnd);
  core::Status liftVertices(std::size_t block, std::uint64_t header, std::size_t vertices, std::uint8_t type);
  CarVertex readVertex(std::size_t at, const Layout& layout);

  FileView file_;
  FileReader r_;
  std::size_t sourceAt_;
  MaterialState state_;
  CarPart part_;
};

core::Outcome<CarPart> PartLifter::run() {
  using Result = core::Outcome<CarPart>;
  std::size_t chunkAt = sourceAt_;
  bool ended = false;
  for (std::size_t chunk = 0; chunk < kMaxChunks && !ended; ++chunk) {
    if (chunkAt + kQuadword > file_.size()) break;  // the file ends where the source does
    const std::size_t quadwords = r_.u8(chunkAt + kChunkSizeAt);
    if (!r_.ok()) return Result::failure(r_.error());
    if (quadwords == 0) {
      ended = true;
      break;
    }
    const std::size_t chunkEnd = chunkAt + quadwords * kQuadword;
    if (chunkEnd > file_.size()) return Result::failure(refuse(chunkAt, "a chunk that runs past the file"));
    for (std::size_t block = chunkAt; block + kQuadword <= chunkEnd;) {
      auto step = liftBlock(block, chunkEnd);
      if (!step.ok()) return Result::failure(step.error);
      block += step.value.bytes;
      if (step.value.lastOfChunk) break;
    }
    ++part_.chunks;
    chunkAt = chunkEnd;
  }
  if (!ended && chunkAt + kQuadword <= file_.size()) {
    return Result::failure(refuse(chunkAt, "more than " + std::to_string(kMaxChunks) + " chunks without the chunk of size zero that ends a part"));
  }
  part_.sourceBytes = chunkAt - sourceAt_;
  return Result::success(std::move(part_));
}

core::Outcome<PartLifter::Step> PartLifter::liftBlock(std::size_t block, std::size_t chunkEnd) {
  using Result = core::Outcome<Step>;
  const std::uint64_t header = r_.u64(block);
  const std::size_t vertices = header & 0x7FFFu;
  const std::uint8_t type = r_.u8(block + kTypeAt);
  if (!r_.ok()) return Result::failure(r_.error());
  if (type > kLastBlockType) return Result::failure(refuse(block, "a block of a type above 16"));

  std::size_t bytes = kQuadword;
  if (type == 0) {
    bytes += vertices * kQuadword;  // draw state, as packets of register writes
    if (block + bytes > chunkEnd) return Result::failure(refuse(block, "a state block that runs past its chunk"));
    if (auto s = applyRegisterWrites(r_.bytes(block, bytes), state_); !s.ok()) return Result::failure(refuse(block, s.error));
  } else {
    bytes += vertices * kLayouts[type].stride;
    if (block + bytes > chunkEnd) return Result::failure(refuse(block, "a vertex block that runs past its chunk"));
    if (auto s = liftVertices(block, header, vertices, type); !s.ok()) return Result::failure(s.error);
  }
  return Result::success({(bytes + kQuadword - 1) & ~(kQuadword - 1), (header & kEndOfChunk) != 0});
}

CarVertex PartLifter::readVertex(std::size_t at, const Layout& layout) {
  CarVertex x{};
  for (unsigned c = 0; c < 3; ++c) x.position[c] = static_cast<float>(r_.s16(at + 2 * c)) * kPositionUnit;
  if (layout.normal >= 0) {
    for (unsigned c = 0; c < 3; ++c) x.normal[c] = static_cast<float>(r_.s16(at + layout.normal + 2 * c)) * kNormalUnit;
  }
  for (unsigned c = 0; c < 4; ++c) x.colour[c] = 1.0f;
  if (layout.colour >= 0) {
    for (unsigned c = 0; c < 4; ++c) x.colour[c] = static_cast<float>(r_.u8(at + layout.colour + c)) * kColourUnit;
  }
  if (layout.alpha >= 0) x.colour[3] = static_cast<float>(r_.u8(at + layout.alpha)) * kColourUnit;
  if (layout.uv >= 0) {
    for (unsigned c = 0; c < 2; ++c) x.uv[c] = static_cast<float>(r_.s16(at + layout.uv + 2 * c)) * kUvUnit;
  }
  return x;
}

core::Status PartLifter::liftVertices(std::size_t block, std::uint64_t header, std::size_t vertices, std::uint8_t type) {
  const TagPrimitive primitive = tagPrimitive(header);
  if (!primitive.present) return core::failed(refuse(block, "a vertex block whose tag carries no primitive"));
  if (decodePrimitive(primitive.attributes).type != kTriangleStrip) return core::failed(refuse(block, "a vertex block that is not a triangle strip"));
  auto material = state_.material(primitive.attributes);
  if (!material.ok()) return core::failed(refuse(block, material.error));

  const Layout& layout = kLayouts[type];
  const auto base = static_cast<std::uint32_t>(part_.mesh.vertices.size());
  const auto firstIndex = static_cast<std::uint32_t>(part_.mesh.indices.size());
  for (std::size_t v = 0; v < vertices; ++v) part_.mesh.vertices.push_back(readVertex(block + kQuadword + v * layout.stride, layout));
  if (!r_.ok()) return core::failed(r_.error());
  appendStripTriangles(part_.mesh.indices, base, static_cast<std::uint32_t>(vertices));
  part_.mesh.ranges.push_back({{firstIndex, static_cast<std::uint32_t>(part_.mesh.indices.size()) - firstIndex, material.value}, type});
  return core::done();
}

}  // namespace

core::Outcome<CarPart> liftCarPart(const FileView& file, std::size_t sourceAt) { return PartLifter(file, sourceAt).run(); }

}  // namespace kamata::assets::geometry
