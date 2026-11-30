#include "assets/geometry/geometry_hash.h"

#include <array>

#include "core/float_bits.h"
#include "core/hash.h"

namespace kamata::assets::geometry {
namespace {

// Feeds FNV-1a one little-endian integer at a time.
class Hasher {
 public:
  void u8(std::uint8_t v) { bytes(&v, 1); }
  void u16(std::uint16_t v) { word(v, 2); }
  void u32(std::uint32_t v) { word(v, 4); }
  void f32(float v) { u32(core::floatToBits(v)); }
  void boolean(bool v) { u8(v ? 1 : 0); }
  void size(std::size_t v) { word(v, 8); }
  std::uint64_t value() const { return state_; }

  void material(const Material& m) {
    boolean(m.primitive.gouraud); boolean(m.primitive.textured); boolean(m.primitive.fogged);
    boolean(m.primitive.blended); boolean(m.primitive.antialiased);
    const TextureKey& t = m.texture;
    u16(t.base); u8(t.bufferWidth); u8(static_cast<std::uint8_t>(t.format)); u8(t.widthLog2); u8(t.heightLog2);
    u16(t.paletteBase); u8(static_cast<std::uint8_t>(t.paletteFormat)); boolean(t.paletteLinear); u8(t.paletteOffset);
    u8(static_cast<std::uint8_t>(m.function)); boolean(m.textureHasAlpha);
    const Sampling& s = m.sampling;
    boolean(s.magnifyLinear); u8(static_cast<std::uint8_t>(s.minify)); u8(s.maxMipLevel); boolean(s.lodFromBias); u8(s.lodShift);
    f32(s.lodBias); boolean(s.automaticMipBase);
    const Wrap& w = m.wrap;
    u8(static_cast<std::uint8_t>(w.u)); u8(static_cast<std::uint8_t>(w.v)); u16(w.minU); u16(w.maxU); u16(w.minV); u16(w.maxV);
    const Blend& b = m.blend;
    u8(static_cast<std::uint8_t>(b.a)); u8(static_cast<std::uint8_t>(b.b)); u8(static_cast<std::uint8_t>(b.c));
    u8(static_cast<std::uint8_t>(b.d)); u8(b.fixedAlpha);
    boolean(m.alphaTest.enabled); u8(static_cast<std::uint8_t>(m.alphaTest.function)); u8(m.alphaTest.reference);
    u8(static_cast<std::uint8_t>(m.alphaTest.onFail));
    boolean(m.depthTest.enabled); u8(static_cast<std::uint8_t>(m.depthTest.function));
    boolean(m.destinationAlpha.enabled); boolean(m.destinationAlpha.passWhenSet);
  }

  void ranges(const std::vector<DrawRange>& list) {
    size(list.size());
    for (const DrawRange& r : list) { u32(r.firstIndex); u32(r.indexCount); material(r.material); }
  }

  void indices(const std::vector<std::uint32_t>& list) {
    size(list.size());
    for (std::uint32_t i : list) u32(i);
  }

  void pass(const PassGeometry& p) {
    size(p.mesh.vertices.size());
    for (const CourseVertex& v : p.mesh.vertices) {
      for (float f : v.position) f32(f);
      for (float f : v.colour) f32(f);
      for (float f : v.uv) f32(f);
    }
    indices(p.mesh.indices);
    ranges(p.mesh.ranges);
    size(p.billboards.size());
    for (const BillboardBatch& b : p.billboards) {
      material(b.material);
      for (const auto& c : b.corner) for (float f : c) f32(f);
      for (const auto& c : b.uv) for (float f : c) f32(f);
      boolean(b.hasColourA); boolean(b.hasColourB);
      size(b.anchors.size());
      for (const BillboardAnchor& a : b.anchors) {
        for (float f : a.position) f32(f);
        for (float f : a.colourA) f32(f);
        for (float f : a.colourB) f32(f);
      }
    }
    size(p.redraws.size());
    for (const RedrawBatch& r : p.redraws) {
      for (float f : r.position) f32(f);
      size(r.uv.size());
      for (const auto& uv : r.uv) { f32(uv[0]); f32(uv[1]); }
      u32(static_cast<std::uint32_t>(r.redraws));
    }
    size(p.glows.size());
    for (const GlowBatch& g : p.glows) {
      for (std::uint8_t b : g.colour) u8(b);
      u8(g.haloAlpha);
      size(g.positions.size());
      for (const auto& pos : g.positions)
        for (float f : pos) f32(f);
    }
    size(p.sprites.size());
    for (const SpriteInstance& sp : p.sprites) {
      material(sp.material);
      for (const auto& c : sp.corner)
        for (float f : c) f32(f);
      for (const auto& c : sp.uv)
        for (float f : c) f32(f);
      u16(static_cast<std::uint16_t>(sp.parameter[0]));
      u16(static_cast<std::uint16_t>(sp.parameter[1]));
      for (float f : sp.anchor) f32(f);
    }
    size(p.order.size());
    for (const BatchRef& o : p.order) { u8(static_cast<std::uint8_t>(o.kind)); u16(o.program); u32(o.item); }
  }

  void part(const CarPart& p) {
    size(p.mesh.vertices.size());
    for (const CarVertex& v : p.mesh.vertices) {
      for (float f : v.position) f32(f);
      for (float f : v.normal) f32(f);
      for (float f : v.colour) f32(f);
      for (float f : v.uv) f32(f);
    }
    indices(p.mesh.indices);
    size(p.mesh.ranges.size());
    for (const CarRange& r : p.mesh.ranges) { u32(r.draw.firstIndex); u32(r.draw.indexCount); material(r.draw.material); u8(r.blockType); }
    u32(p.chunks);
    size(p.sourceBytes);
  }

 private:
  void bytes(const void* data, std::size_t n) { state_ = core::fnv1a64(data, n, state_); }
  void word(std::uint64_t v, unsigned count) {
    std::array<std::uint8_t, 8> b{};
    for (unsigned i = 0; i < count; ++i) b[i] = static_cast<std::uint8_t>(v >> (8 * i));
    bytes(b.data(), count);
  }

  std::uint64_t state_ = core::kFnvOffset;
};

}  // namespace

void GeometryCounts::add(const GeometryCounts& o) {
  vertices += o.vertices; triangles += o.triangles; ranges += o.ranges;
  billboards += o.billboards; billboardBatches += o.billboardBatches; redraws += o.redraws; flips += o.flips; glowPoints += o.glowPoints; sprites += o.sprites; shadowPieces += o.shadowPieces; trailRecords += o.trailRecords;
}

GeometryCounts countGeometry(const PassGeometry& pass) {
  GeometryCounts c;
  c.vertices = pass.mesh.vertices.size();
  c.triangles = pass.mesh.indices.size() / 3;
  c.ranges = pass.mesh.ranges.size();
  for (const BillboardBatch& b : pass.billboards) c.billboards += b.anchors.size();
  c.billboardBatches = pass.billboards.size();
  c.redraws = pass.redraws.size();
  for (const BatchRef& o : pass.order) c.flips += o.kind == BatchKind::Flip;
  for (const GlowBatch& g : pass.glows) c.glowPoints += g.positions.size();
  c.sprites = pass.sprites.size();
  return c;
}

GeometryCounts countGeometry(const CourseGeometry& course) {
  GeometryCounts c;
  for (const CourseBlock& b : course.blocks)
    for (const PassGeometry& p : b.passes) c.add(countGeometry(p));
  for (const PassGeometry& p : course.sky) c.add(countGeometry(p));
  return c;
}

GeometryCounts countGeometry(const CarPart& part) {
  GeometryCounts c;
  c.vertices = part.mesh.vertices.size();
  c.triangles = part.mesh.indices.size() / 3;
  c.ranges = part.mesh.ranges.size();
  return c;
}

GeometryCounts countGeometry(const CarModel& model) {
  GeometryCounts c;
  for (const CarPart& p : model.body) c.add(countGeometry(p));
  for (const CarPart& p : model.wheels) c.add(countGeometry(p));
  c.shadowPieces = model.shadow.size();
  c.trailRecords = model.trails.size();
  return c;
}

std::uint64_t hashGeometry(const PassGeometry& pass) {
  Hasher h;
  h.pass(pass);
  return h.value();
}

std::uint64_t hashGeometry(const CourseGeometry& course) {
  Hasher h;
  h.size(course.blocks.size());
  for (const CourseBlock& b : course.blocks)
    for (const PassGeometry& p : b.passes) h.pass(p);
  h.size(course.sky.size());
  for (const PassGeometry& p : course.sky) h.pass(p);
  h.size(course.textureChainOffset);
  h.size(course.textureChainBytes);
  return h.value();
}

std::uint64_t hashGeometry(const CarPart& part) {
  Hasher h;
  h.part(part);
  return h.value();
}

std::uint64_t hashGeometry(const CarModel& model) {
  Hasher h;
  h.size(model.body.size());
  for (const CarPart& p : model.body) h.part(p);
  h.size(model.wheels.size());
  for (const CarPart& p : model.wheels) h.part(p);
  h.size(model.shadow.size());
  for (const ShadowPiece& piece : model.shadow) {
    h.u8(piece.flags);
    h.size(piece.points.size());
    for (const auto& point : piece.points)
      for (float f : point) h.f32(f);
  }
  h.size(model.trails.size());
  for (const TrailRecord& record : model.trails) {
    h.u8(record.channel);
    for (float f : record.a) h.f32(f);
    for (float f : record.b) h.f32(f);
    for (std::uint8_t c : record.colourA) h.u8(c);
    for (std::uint8_t c : record.colourB) h.u8(c);
  }
  return h.value();
}

}  // namespace kamata::assets::geometry
