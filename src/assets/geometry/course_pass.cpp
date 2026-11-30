#include "assets/geometry/course_pass.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <string>

#include "assets/geometry/command_stream.h"
#include "assets/geometry/material_state.h"
#include "assets/geometry/register_writes.h"
#include "assets/geometry/units.h"
#include "core/byte_io.h"

namespace kamata::assets::geometry {
namespace {

// Where the streams put what the programs read, in the unit's memory (docs/formats/COURSE_MODEL.md, 3). The strip programs take
// their data in the order it is unpacked, so only the addresses that mean something on their own are named.
constexpr std::uint16_t kOriginAddress = 0x39B;   // the block's origin, three floats
constexpr std::uint16_t kTextureAddress = 0x398;  // the texture register as an address-and-data pair
constexpr std::uint16_t kTagAddress = 0;          // the packet tags of the strips
constexpr std::uint16_t kRedrawPosition = 0xC;    // the redraw's position, three floats
constexpr std::uint16_t kRedrawUv = 0x52;         // its texture coordinates
constexpr std::uint16_t kBillboardCorners = 1;    // four corner offsets
constexpr std::uint16_t kBillboardUv = 5;         // four texture coordinates
constexpr std::uint16_t kBillboardAnchors = 9;
constexpr std::uint16_t kBillboardColourA = 0x24;
constexpr std::uint16_t kBillboardColourB = 0x3F;
constexpr std::uint16_t kGlowPositions = 0;   // the light points of a glow batch
constexpr std::uint16_t kGlowColour = 0x3B3;  // their colour, four bytes, and
constexpr std::uint16_t kGlowHaloAlpha = 0x3B8;   // the alpha at the centre of their halo, one byte
constexpr std::uint16_t kSpriteCorners = 1;   // two corner offsets
constexpr std::uint16_t kSpriteUv = 3;        // two texture coordinates
constexpr std::uint16_t kSpriteParameter = 5;
constexpr std::uint16_t kSpriteAnchor = 6;

constexpr std::uint16_t kProgramFlip = 0x20;  // a course block's: runs nothing, flips the unit's buffers
constexpr std::uint16_t kProgramSkyGradient = 0x20;
constexpr std::uint16_t kProgramSkyCloud = 0x30;
constexpr std::uint16_t kProgramGlow = 0x60;    // without tags: points of light; with tags: strips
constexpr std::uint16_t kProgramSprite = 0x70;  // with sprite tags, or with an anchor only: a flare sprite; with strip tags: strips
constexpr std::uint16_t kProgramRedraw = 0xA0;
constexpr std::uint16_t kProgramBillboards = 0xC0;

// What the programs that set their own primitive draw with: the strips of the billboards, the sky's gradient and its clouds
// (strip, and blended; the gradient is Gouraud shaded, the clouds are textured). Observed in the original's draws, not read from
// the programs' code.
constexpr std::uint32_t kBillboardAttributes = 0x74;
constexpr std::uint32_t kSkyGradientAttributes = 0x4C;
constexpr std::uint32_t kSkyCloudAttributes = 0x5C;

constexpr unsigned kBillboardCornerCount = 4;
constexpr unsigned kSpriteCornerCount = 2;

// The strips a batch's tags describe: their lengths, and the primitive they all share.
struct StripTags {
  std::vector<std::uint32_t> lengths;
  std::uint32_t attributes = 0;
};

class Lifter {
 public:
  Lifter(std::span<const std::uint8_t> stream, StreamKind kind) : stream_(stream), kind_(kind), reader_(stream) {}

  core::Outcome<PassGeometry> run();

 private:
  core::Status batch(const StreamCommand& run);
  core::Status strips(std::uint16_t program);
  core::Outcome<StripTags> readStripTags(const Unpack& tags, std::uint16_t program) const;
  void appendStrips(const StripTags& tags, const Unpack& pos, const Unpack* colour, const Unpack* uv, const Unpack* strength);
  core::Status billboards();
  core::Status redraw();
  core::Status glow();
  core::Status sprite(const Unpack* tag);
  core::Status fail(const std::string& what) const;

  const Unpack* find(UnpackFormat format, std::uint16_t address) const;
  const Unpack* findAfter(const Unpack& first, UnpackFormat format) const;
  std::uint64_t u64At(std::size_t at) const { return core::readLe64(stream_, at); }
  float floatAt(const Unpack& u, unsigned component) const {
    return std::bit_cast<float>(static_cast<std::uint32_t>(unpackComponent(stream_, u, 0, component)));
  }
  float position(const Unpack& u, std::size_t element, unsigned component) const {
    return static_cast<float>(unpackComponent(stream_, u, element, component)) * kPositionUnit;
  }
  float scaled(const Unpack& u, std::size_t element, unsigned component, float unit) const {
    return static_cast<float>(unpackComponent(stream_, u, element, component)) * unit;
  }

  // What the unit's memory keeps from one batch to the next: the quad of the billboards, the colour of the glow points and the
  // shape of the flare sprites.
  struct BillboardState {
    float corner[kBillboardCornerCount][3] = {};
    float uv[kBillboardCornerCount][2] = {};
  };
  struct GlowState {
    bool haveColour = false, haveHaloAlpha = false;
    std::uint8_t colour[4] = {};
    std::uint8_t haloAlpha = 0;
  };
  struct SpriteState {
    bool have = false;
    std::uint32_t attributes = 0;
    float corner[kSpriteCornerCount][3] = {};
    std::int32_t uvTexels[2][2] = {};  // texels with four fraction bits
    std::int16_t parameter[2] = {};
  };

  std::span<const std::uint8_t> stream_;
  StreamKind kind_;
  StreamReader reader_;
  PassGeometry out_;
  MaterialState material_;
  float origin_[3] = {0, 0, 0};
  BillboardState billboard_;
  GlowState glowState_;
  SpriteState spriteState_;
  std::vector<Unpack> pending_;  // the unpacks since the last run
  std::size_t batchIndex_ = 0;
};

core::Status Lifter::fail(const std::string& what) const {
  char where[48];
  std::snprintf(where, sizeof where, "batch %zu: ", batchIndex_);
  return core::failed(where + what);
}

const Unpack* Lifter::find(UnpackFormat format, std::uint16_t address) const {
  for (const Unpack& u : pending_)
    if (u.format == format && u.address == address) return &u;
  return nullptr;
}

// The first unpack of `format` that comes after `first` in the stream and has as many elements.
const Unpack* Lifter::findAfter(const Unpack& first, UnpackFormat format) const {
  for (const Unpack& u : pending_)
    if (u.dataOffset > first.dataOffset && u.format == format && u.count == first.count) return &u;
  return nullptr;
}

core::Outcome<PassGeometry> Lifter::run() {
  using Result = core::Outcome<PassGeometry>;
  StreamCommand command;
  while (reader_.next(command)) {
    switch (command.op) {
      case StreamOp::Unpack: {
        const Unpack& u = command.unpack;
        if (u.format == UnpackFormat::V3x32 && u.address == kOriginAddress && u.count == 1) {
          for (unsigned c = 0; c < 3; ++c) origin_[c] = floatAt(u, c);
        } else if (u.format == UnpackFormat::V4x32 && u.address == kTextureAddress && u.count == 1) {
          if (auto s = material_.write(stream_[u.dataOffset + 8], u64At(u.dataOffset)); !s.ok()) return Result::failure(fail(s.error).error);
        } else {
          pending_.push_back(u);
        }
        break;
      }
      case StreamOp::Direct:
        if (auto s = applyRegisterWrites(stream_.subspan(command.dataOffset, command.dataBytes), material_); !s.ok()) return Result::failure(fail(s.error).error);
        break;
      case StreamOp::Run:
        if (auto s = batch(command); !s.ok()) return Result::failure(s.error);
        pending_.clear();
        ++batchIndex_;
        break;
      case StreamOp::Skip: break;
    }
  }
  if (!reader_.error().empty()) return Result::failure(reader_.error());
  return Result::success(std::move(out_));
}

core::Status Lifter::batch(const StreamCommand& run) {
  if (run.continuation) return fail("a continued run of a program, which no stream has been seen to use");
  const auto program = static_cast<std::uint16_t>(run.program * 8u);
  if (kind_ == StreamKind::Sky) {
    if (program != kProgramSkyGradient && program != kProgramSkyCloud) return fail("sky program " + std::to_string(program) + " is not one the lifter names");
    return strips(program);
  }
  switch (program) {
    case kProgramFlip: out_.order.push_back({BatchKind::Flip, program, 0}); return core::done();
    case kProgramRedraw: return redraw();
    case kProgramBillboards: return billboards();
    default: break;
  }
  const Unpack* tag = find(UnpackFormat::V4x32, kTagAddress);
  if (!tag) {
    if (program == kProgramGlow) return glow();
    if (program == kProgramSprite) return sprite(nullptr);
    return strips(program);  // names what is missing
  }
  if (program == kProgramSprite && decodePrimitive(tagPrimitive(u64At(tag->dataOffset)).attributes).type == kSprite) return sprite(tag);
  return strips(program);
}

// The strips: the tags' loop counts up to the one that ends the batch, and the primitive they all carry.
core::Outcome<StripTags> Lifter::readStripTags(const Unpack& tags, std::uint16_t program) const {
  using Result = core::Outcome<StripTags>;
  StripTags out;
  for (std::uint32_t t = 0; t < tags.count; ++t) {
    const std::uint64_t low = u64At(tags.dataOffset + 16u * t);
    const TagPrimitive prim = tagPrimitive(low);
    std::uint32_t attributes = prim.attributes;
    if (kind_ == StreamKind::Sky) {
      attributes = program == kProgramSkyCloud ? kSkyCloudAttributes : kSkyGradientAttributes;
    } else if (!prim.present) {
      return Result::failure(fail("a strip tag that carries no primitive").error);
    }
    if (decodePrimitive(attributes).type != kTriangleStrip) return Result::failure(fail("a strip tag whose primitive is not a triangle strip").error);
    if (t == 0) out.attributes = attributes;
    if (attributes != out.attributes) return Result::failure(fail("strip tags of one batch with different primitives").error);
    out.lengths.push_back(static_cast<std::uint32_t>(low & 0x7FFFu));
    if (low & 0x8000u) break;
  }
  return Result::success(std::move(out));
}

core::Status Lifter::strips(std::uint16_t program) {
  const Unpack* tags = find(UnpackFormat::V4x32, kTagAddress);
  const Unpack* pos = nullptr;
  for (const Unpack& u : pending_)
    if (u.format == UnpackFormat::V3x16) { pos = &u; break; }
  if (!tags || !pos) return fail("a strip batch (program " + std::to_string(program) + ") without its tags or positions");

  auto described = readStripTags(*tags, program);
  if (!described.ok()) return core::failed(described.error);
  std::uint32_t total = 0;
  for (std::uint32_t length : described.value.lengths) total += length;
  if (total != pos->count) return fail("strip lengths add up to " + std::to_string(total) + ", the unpack holds " + std::to_string(pos->count) + " vertices");

  // A batch carries a colour for every vertex, or (the halo quads of pass 3) one scalar for every strip: white, and how much of it.
  const Unpack* colour = findAfter(*pos, UnpackFormat::V3x8);
  const Unpack* strength = nullptr;
  if (!colour) {
    for (const Unpack& u : pending_)
      if (u.dataOffset > pos->dataOffset && u.format == UnpackFormat::S16 && u.count == described.value.lengths.size()) { strength = &u; break; }
    if (!strength) return fail("a strip batch with neither colours nor a strength for each strip");
  }
  const Unpack* uv = findAfter(*pos, UnpackFormat::V2x16);

  auto material = material_.material(described.value.attributes);
  if (!material.ok()) return fail(material.error);
  if (material.value.primitive.textured && !uv) return fail("a textured strip batch without texture coordinates");

  const auto firstIndex = static_cast<std::uint32_t>(out_.mesh.indices.size());
  appendStrips(described.value, *pos, colour, uv, strength);
  out_.order.push_back({BatchKind::Strips, program, static_cast<std::uint32_t>(out_.mesh.ranges.size())});
  out_.mesh.ranges.push_back({firstIndex, static_cast<std::uint32_t>(out_.mesh.indices.size()) - firstIndex, material.value});
  return core::done();
}

void Lifter::appendStrips(const StripTags& tags, const Unpack& pos, const Unpack* colour, const Unpack* uv, const Unpack* strength) {
  const auto base = static_cast<std::uint32_t>(out_.mesh.vertices.size());
  std::size_t strip = 0, endOfStrip = tags.lengths.empty() ? 0 : tags.lengths[0];
  for (std::uint32_t v = 0; v < pos.count; ++v) {
    while (v >= endOfStrip && strip + 1 < tags.lengths.size()) endOfStrip += tags.lengths[++strip];
    CourseVertex x{};
    for (unsigned c = 0; c < 3; ++c) x.position[c] = origin_[c] + position(pos, v, c);
    if (colour) {
      for (unsigned c = 0; c < 3; ++c) x.colour[c] = scaled(*colour, v, c, kColourUnit);
      x.colour[3] = 1.0f;
    } else {
      for (unsigned c = 0; c < 3; ++c) x.colour[c] = 1.0f;
      x.colour[3] = scaled(*strength, strip, 0, kColourUnit);
    }
    if (uv) {
      for (unsigned c = 0; c < 2; ++c) x.uv[c] = scaled(*uv, v, c, kUvUnit);
    }
    out_.mesh.vertices.push_back(x);
  }
  std::uint32_t first = base;
  for (const std::uint32_t length : tags.lengths) {
    appendStripTriangles(out_.mesh.indices, first, length);
    first += length;
  }
}

core::Status Lifter::billboards() {
  const Unpack* tag = find(UnpackFormat::V4x32, kTagAddress);
  const Unpack* anchors = find(UnpackFormat::V3x16, kBillboardAnchors);
  for (const Unpack& u : pending_) {
    if (u.format == UnpackFormat::V3x16 && u.address >= kBillboardCorners && u.address + u.count <= kBillboardCorners + kBillboardCornerCount) {
      for (unsigned k = 0; k < u.count; ++k)
        for (unsigned c = 0; c < 3; ++c) billboard_.corner[u.address - kBillboardCorners + k][c] = position(u, k, c);
    } else if (u.format == UnpackFormat::V2x16 && u.address >= kBillboardUv && u.address + u.count <= kBillboardUv + kBillboardCornerCount) {
      for (unsigned k = 0; k < u.count; ++k)
        for (unsigned c = 0; c < 2; ++c) billboard_.uv[u.address - kBillboardUv + k][c] = scaled(u, k, c, kUvUnit);
    }
  }
  if (!tag || !anchors) return fail("a billboard batch without its tag or anchors");
  const Unpack* colourA = find(UnpackFormat::V3x8, kBillboardColourA);
  const Unpack* colourB = find(UnpackFormat::V3x8, kBillboardColourB);
  const auto quads = static_cast<std::uint32_t>(u64At(tag->dataOffset) & 0x7FFFu);
  if (quads == 0 || quads != anchors->count) return fail("a billboard batch of " + std::to_string(quads) + " quads with " + std::to_string(anchors->count) + " anchors");
  if ((colourA && colourA->count != quads) || (colourB && colourB->count != quads)) return fail("billboard colours that are not one for each anchor");

  auto material = material_.material(kBillboardAttributes);
  if (!material.ok()) return fail(material.error);
  BillboardBatch b;
  b.material = material.value;
  std::copy(&billboard_.corner[0][0], &billboard_.corner[0][0] + kBillboardCornerCount * 3, &b.corner[0][0]);
  std::copy(&billboard_.uv[0][0], &billboard_.uv[0][0] + kBillboardCornerCount * 2, &b.uv[0][0]);
  b.hasColourA = colourA != nullptr;
  b.hasColourB = colourB != nullptr;
  for (std::uint32_t a = 0; a < quads; ++a) {
    BillboardAnchor anchor{};
    for (unsigned c = 0; c < 3; ++c) anchor.position[c] = origin_[c] + position(*anchors, a, c);
    for (unsigned c = 0; c < 3; ++c) {
      if (colourA) anchor.colourA[c] = scaled(*colourA, a, c, kColourUnit);
      if (colourB) anchor.colourB[c] = scaled(*colourB, a, c, kColourUnit);
    }
    b.anchors.push_back(anchor);
  }
  out_.order.push_back({BatchKind::Billboards, kProgramBillboards, static_cast<std::uint32_t>(out_.billboards.size())});
  out_.billboards.push_back(std::move(b));
  return core::done();
}

core::Status Lifter::redraw() {
  const Unpack* pos = find(UnpackFormat::V3x32, kRedrawPosition);
  const Unpack* uv = find(UnpackFormat::V2x16, kRedrawUv);
  if (!pos || pos->count != 1 || !uv) return fail("a redraw batch without its position or texture coordinates");
  RedrawBatch r{};
  for (unsigned c = 0; c < 3; ++c) r.position[c] = floatAt(*pos, c);
  for (std::uint32_t k = 0; k < uv->count; ++k) r.uv.push_back({scaled(*uv, k, 0, kUvUnit), scaled(*uv, k, 1, kUvUnit)});
  // It redraws the batch two before it: the unit has two buffers and a redraw kicks the one the earlier run left in the same
  // half (a flip counts as a run).
  if (out_.order.size() >= 2) r.redraws = static_cast<std::int32_t>(out_.order.size() - 2);
  out_.order.push_back({BatchKind::Redraw, kProgramRedraw, static_cast<std::uint32_t>(out_.redraws.size())});
  out_.redraws.push_back(std::move(r));
  return core::done();
}

core::Status Lifter::glow() {
  const Unpack* points = find(UnpackFormat::V3x16, kGlowPositions);
  if (!points) return fail("a glow batch without its positions");
  const Unpack* colour = find(UnpackFormat::V4x8, kGlowColour);
  const Unpack* haloAlpha = find(UnpackFormat::S8, kGlowHaloAlpha);
  if (colour && colour->count == 1) {
    for (unsigned c = 0; c < 4; ++c) glowState_.colour[c] = static_cast<std::uint8_t>(unpackComponent(stream_, *colour, 0, c));
    glowState_.haveColour = true;
  }
  if (haloAlpha && haloAlpha->count == 1) {
    glowState_.haloAlpha = static_cast<std::uint8_t>(unpackComponent(stream_, *haloAlpha, 0, 0));
    glowState_.haveHaloAlpha = true;
  }
  if (!glowState_.haveColour || !glowState_.haveHaloAlpha) return fail("a glow batch before any colour and halo alpha");
  GlowBatch batch{};
  std::copy(glowState_.colour, glowState_.colour + 4, batch.colour);
  batch.haloAlpha = glowState_.haloAlpha;
  for (std::uint32_t k = 0; k < points->count; ++k) {
    batch.positions.push_back({origin_[0] + position(*points, k, 0), origin_[1] + position(*points, k, 1), origin_[2] + position(*points, k, 2)});
  }
  out_.order.push_back({BatchKind::Glow, kProgramGlow, static_cast<std::uint32_t>(out_.glows.size())});
  out_.glows.push_back(std::move(batch));
  return core::done();
}

core::Status Lifter::sprite(const Unpack* tag) {
  if (tag) spriteState_.attributes = tagPrimitive(u64At(tag->dataOffset)).attributes;
  if (const Unpack* corners = find(UnpackFormat::V3x16, kSpriteCorners); corners && corners->count == kSpriteCornerCount) {
    for (unsigned k = 0; k < kSpriteCornerCount; ++k)
      for (unsigned c = 0; c < 3; ++c) spriteState_.corner[k][c] = position(*corners, k, c);
  }
  if (const Unpack* uv = find(UnpackFormat::V2x16, kSpriteUv); uv && uv->count == 2) {
    for (unsigned k = 0; k < 2; ++k)
      for (unsigned c = 0; c < 2; ++c) spriteState_.uvTexels[k][c] = unpackComponent(stream_, *uv, k, c);
  }
  if (const Unpack* parameter = find(UnpackFormat::V2x16, kSpriteParameter); parameter && parameter->count == 1) {
    for (unsigned c = 0; c < 2; ++c) spriteState_.parameter[c] = static_cast<std::int16_t>(unpackComponent(stream_, *parameter, 0, c));
  }
  if (tag) spriteState_.have = true;
  if (!spriteState_.have) return fail("a sprite batch before any sprite was described");
  const Unpack* anchors = find(UnpackFormat::V3x16, kSpriteAnchor);
  if (!anchors) return fail("a sprite batch without its anchors");

  auto material = material_.material(spriteState_.attributes);
  if (!material.ok()) return fail(material.error);
  if (!material.value.primitive.textured) return fail("a sprite that is not textured");
  SpriteInstance s{};
  s.material = material.value;
  std::copy(&spriteState_.corner[0][0], &spriteState_.corner[0][0] + kSpriteCornerCount * 3, &s.corner[0][0]);
  // The sprite's texture coordinates are texels with four fraction bits; they are given over the texture here like every other.
  const float width = static_cast<float>(1u << s.material.texture.widthLog2), height = static_cast<float>(1u << s.material.texture.heightLog2);
  for (unsigned k = 0; k < 2; ++k) {
    s.uv[k][0] = static_cast<float>(spriteState_.uvTexels[k][0]) / 16.0f / width;
    s.uv[k][1] = static_cast<float>(spriteState_.uvTexels[k][1]) / 16.0f / height;
  }
  s.parameter[0] = spriteState_.parameter[0];
  s.parameter[1] = spriteState_.parameter[1];
  for (std::uint32_t a = 0; a < anchors->count; ++a) {  // a run draws the sprite once at every anchor
    for (unsigned c = 0; c < 3; ++c) s.anchor[c] = origin_[c] + position(*anchors, a, c);
    out_.order.push_back({BatchKind::Sprite, kProgramSprite, static_cast<std::uint32_t>(out_.sprites.size())});
    out_.sprites.push_back(s);
  }
  return core::done();
}

}  // namespace

std::optional<std::size_t> redrawnBatch(const PassGeometry& pass, const RedrawBatch& redraw) {
  if (redraw.redraws < 0 || static_cast<std::size_t>(redraw.redraws) >= pass.order.size()) return std::nullopt;
  const BatchRef& base = pass.order[static_cast<std::size_t>(redraw.redraws)];
  if (base.kind != BatchKind::Strips || base.item >= pass.mesh.ranges.size()) return std::nullopt;
  return static_cast<std::size_t>(redraw.redraws);
}

bool redrawCovers(const PassGeometry& pass, const DrawRange& range, const RedrawBatch& redraw) {
  const auto& m = pass.mesh;
  if (range.indexCount == 0 || range.firstIndex + range.indexCount > m.indices.size()) return false;
  const std::uint32_t first = m.indices[range.firstIndex];
  if (first + redraw.uv.size() > m.vertices.size()) return false;
  for (std::uint32_t i = range.firstIndex; i < range.firstIndex + range.indexCount; ++i) {
    if (m.indices[i] < first || m.indices[i] >= first + redraw.uv.size()) return false;
  }
  return true;
}

core::Outcome<PassGeometry> liftPass(std::span<const std::uint8_t> stream, StreamKind kind) { return Lifter(stream, kind).run(); }

}  // namespace kamata::assets::geometry
