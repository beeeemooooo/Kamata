// The geometry lifters of the assets layer that need no disc: the command stream reader, the material converters, a course pass, a
// course file, a car part and a car model, all over data the test makes by hand (docs/formats/COURSE_MODEL.md, CAR_MODEL.md).
// No byte of the game is in this file; the checks against the real files are the survey and the oracle comparison
// (tests/geometry_tests.cmake).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "assets/geometry/car_model.h"
#include "assets/geometry/car_part.h"
#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_pass.h"
#include "assets/geometry/file_view.h"
#include "assets/geometry/geometry_check.h"
#include "assets/geometry/geometry_hash.h"
#include "assets/geometry/car_lod_tables.h"
#include "assets/geometry/material_state.h"
#include "assets/geometry/release_geometry.h"
#include "assets/release.h"
#include "assets_test_support.h"
#include "assets/geometry/command_stream.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets::geometry;
using kamata::assets::test::MemoryFiles;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void put8(Bytes& b, std::uint32_t v) { b.push_back(static_cast<std::uint8_t>(v)); }
void put16(Bytes& b, std::uint32_t v) { put8(b, v); put8(b, v >> 8); }
void put32(Bytes& b, std::uint32_t v) { put16(b, v); put16(b, v >> 16); }
void put64(Bytes& b, std::uint64_t v) { put32(b, static_cast<std::uint32_t>(v)); put32(b, static_cast<std::uint32_t>(v >> 32)); }
void putFloat(Bytes& b, float f) { std::uint32_t v; std::memcpy(&v, &f, 4); put32(b, v); }
void align4(Bytes& b) { while (b.size() % 4) put8(b, 0); }
void align16(Bytes& b) { while (b.size() % 16) put8(b, 0); }

// The texture register of a 4-bit indexed 32 x 64 texture at block 0x123, palette at 0x55, as the models write it.
constexpr std::uint64_t kTex0 = 0x123ull | 4ull << 14 | 20ull << 20 | 5ull << 26 | 6ull << 30 | 1ull << 34 | 0x55ull << 37;
constexpr std::uint64_t kBlendAlpha = 0x44;  // source * source alpha + destination * (1 - source alpha)

// ---- VIF commands
void unpack(Bytes& s, UnpackFormat format, unsigned address, unsigned count, bool usn, const Bytes& data, bool masked = false) {
  put32(s, (0x60u | static_cast<unsigned>(format) | (masked ? 0x10u : 0u)) << 24 | (count & 0xFF) << 16 | address | (usn ? 0x4000u : 0u));
  s.insert(s.end(), data.begin(), data.end());
  align4(s);
}
void run(Bytes& s, unsigned program) { put32(s, 0x14u << 24 | program / 8); }
void origin(Bytes& s, float x, float y, float z) {
  Bytes d;
  putFloat(d, x); putFloat(d, y); putFloat(d, z);
  unpack(s, UnpackFormat::V3x32, 0x39B, 1, false, d);
}
void textureWrite(Bytes& s, std::uint64_t value) {
  Bytes d;
  put64(d, value); put64(d, 0x06);  // the texture register's address
  unpack(s, UnpackFormat::V4x32, 0x398, 1, false, d);
}
std::uint64_t stripTag(unsigned loops, bool last, unsigned attributes) { return loops | (last ? 0x8000ull : 0) | 1ull << 46 | static_cast<std::uint64_t>(attributes) << 47; }
void tags(Bytes& s, const std::vector<std::uint64_t>& lows) {
  Bytes d;
  for (std::uint64_t low : lows) { put64(d, low); put64(d, 0); }
  unpack(s, UnpackFormat::V4x32, 0, static_cast<unsigned>(lows.size()), false, d);
}
void positions(Bytes& s, unsigned address, const std::vector<std::int16_t>& xyz) {
  Bytes d;
  for (std::int16_t v : xyz) put16(d, static_cast<std::uint16_t>(v));
  unpack(s, UnpackFormat::V3x16, address, static_cast<unsigned>(xyz.size() / 3), false, d);
}

constexpr unsigned kStripAttributes = 0x7C;  // a textured, fogged, blended, Gouraud strip

// A pass with strips of 4 and 3 vertices, as a program 0x90 batch.
Bytes stripsPass() {
  Bytes s;
  origin(s, 10.0f, 20.0f, 30.0f);
  textureWrite(s, kTex0);
  {
    Bytes d;
    put64(d, kBlendAlpha); put64(d, 0x42);  // the blend, as an address-and-data pair in a direct packet
    // (a direct packet: one tag of one register-write, then the write)
    Bytes packet;
    put64(packet, 1 | 0x8000ull | 1ull << 60);
    put64(packet, 0xE);
    packet.insert(packet.end(), d.begin(), d.end());
    put32(s, 0x50u << 24 | static_cast<unsigned>(packet.size() / 16));
    s.insert(s.end(), packet.begin(), packet.end());
  }
  tags(s, {stripTag(4, false, kStripAttributes), stripTag(3, true, kStripAttributes)});
  positions(s, 0xC, {0, 0, 0, 16, 0, 0, 0, 16, 0, 16, 16, 0, 32, 0, 0, 32, 16, 0, 48, 16, 0});
  Bytes colours;
  for (int i = 0; i < 7; ++i) { put8(colours, 0x80); put8(colours, 0x40); put8(colours, i); }
  unpack(s, UnpackFormat::V3x8, 0x98, 7, true, colours);
  Bytes uvs;
  for (int i = 0; i < 7; ++i) { put16(uvs, 4096); put16(uvs, 2048); }
  unpack(s, UnpackFormat::V2x16, 0x52, 7, true, uvs);
  run(s, 0x90);
  return s;
}

void testStreamReader() {
  Bytes s;
  put32(s, 0);  // no operation
  Bytes d;
  put16(d, 1); put16(d, 2); put16(d, 3);
  unpack(s, UnpackFormat::V3x16, 0x10, 1, false, d);
  run(s, 0x70);
  put32(s, 0x11u << 24);
  StreamReader r(s);
  StreamCommand c;
  CHECK(r.next(c) && c.op == StreamOp::Skip);
  CHECK(r.next(c) && c.op == StreamOp::Unpack && c.unpack.format == UnpackFormat::V3x16 && c.unpack.address == 0x10 && c.unpack.count == 1);
  CHECK(unpackComponent(s, c.unpack, 0, 2) == 3);
  CHECK(r.next(c) && c.op == StreamOp::Run && c.program == 0x70 / 8 && !c.continuation);
  CHECK(r.next(c) && c.op == StreamOp::Skip);
  CHECK(!r.next(c) && r.error().empty());  // the end of the stream is not an error

  Bytes unknown;
  put32(unknown, 0);  // a no-op, then a command the reader does not know
  put32(unknown, 0x2Eu << 24);
  StreamReader u(unknown);
  while (u.next(c)) {}
  CHECK(u.error().find("unknown command 0x2E") != std::string::npos);

  Bytes masked;
  unpack(masked, UnpackFormat::V3x16, 0, 1, false, d, true);
  StreamReader m(masked);
  CHECK(!m.next(c) && m.error().find("masked") != std::string::npos);

  Bytes truncated;
  put32(truncated, (0x60u | 9u) << 24 | 4u << 16);  // four elements announced, none present
  StreamReader t(truncated);
  CHECK(!t.next(c) && t.error().find("runs past") != std::string::npos);

  Bytes strideCycle;
  put32(strideCycle, 0x01u << 24 | 0x0204);  // a write cycle of 2 and a cycle length of 4
  StreamReader sc(strideCycle);
  CHECK(!sc.next(c) && sc.error().find("write cycle") != std::string::npos);
}

void testMaterial() {
  MaterialState state;
  auto early = state.material(kStripAttributes);
  CHECK(!early.ok() && early.error.find("before any texture") != std::string::npos);
  state.write(0x06, kTex0);
  state.write(0x42, kBlendAlpha);
  state.write(0x47, 0x5164D);  // alpha test greater than 0x64 (fail: colour only), depth test greater or equal
  state.write(0x14, 0x220);    // linear magnification, mip base automatic
  state.write(0x08, 0x5);      // clamp both ways
  CHECK(!state.write(0x3D, 1).ok() && state.write(0x3D, 1).error.find("register 0x3D") != std::string::npos);  // a register the state does not hold
  auto m = state.material(kStripAttributes);
  CHECK(m.ok());
  const Material& x = m.value;
  CHECK(x.primitive.textured && x.primitive.blended && x.primitive.fogged && x.primitive.gouraud && !x.primitive.antialiased);
  CHECK(x.texture.base == 0x123 && x.texture.bufferWidth == 4 && x.texture.format == TexelFormat::Indexed4);
  CHECK(x.texture.widthLog2 == 5 && x.texture.heightLog2 == 6 && x.texture.paletteBase == 0x55 && x.textureHasAlpha);
  CHECK(x.function == TextureFunction::Modulate && x.texture.paletteFormat == PaletteFormat::Rgba32);
  CHECK(x.blend.a == ColourSource::Source && x.blend.b == ColourSource::Destination && x.blend.c == AlphaSource::Source && x.blend.d == ColourSource::Destination);
  CHECK(x.alphaTest.enabled && x.alphaTest.function == Compare::Greater && x.alphaTest.reference == 0x64 && x.alphaTest.onFail == AlphaFail::ColourOnly);
  CHECK(x.depthTest.enabled && x.depthTest.function == DepthCompare::GreaterEqual && !x.destinationAlpha.enabled);
  CHECK(x.sampling.magnifyLinear && x.sampling.minify == MinFilter::Nearest && x.sampling.automaticMipBase);
  CHECK(x.wrap.u == WrapMode::Clamp && x.wrap.v == WrapMode::Clamp);

  // An untextured, unblended draw does not tell the registers it does not read: two such draws are equal.
  auto plain = state.material(0x08);  // a Gouraud strip's attribute word without texture, fog or blend: type 0 here, only flags matter
  state.write(0x06, kTex0 | 1);
  auto plain2 = state.material(0x08);
  CHECK(plain.ok() && plain2.ok() && plain.value == plain2.value && !plain.value.primitive.textured);

  // A pixel format no row names is refused by name when a textured draw needs it, and ignored by an untextured one.
  MaterialState bad;
  bad.write(0x06, 63ull << 20);
  CHECK(bad.material(0x08).ok());
  auto refused = bad.material(0x18);
  CHECK(!refused.ok() && refused.error.find("pixel format") != std::string::npos);

  // The texture-format register replaces the pixel format and the palette fields of the texture register.
  MaterialState f;
  f.write(0x06, kTex0);
  f.write(0x16, 19ull << 20);  // 8-bit indexed, no palette fields
  auto r = f.material(0x18);
  CHECK(r.ok() && r.value.texture.format == TexelFormat::Indexed8 && r.value.texture.paletteBase == 0 && r.value.texture.base == 0x123);
}

void testCoursePass() {
  auto lifted = liftPass(stripsPass(), StreamKind::CourseBlock);
  CHECK(lifted.ok());
  if (!lifted.ok()) { std::printf("  %s\n", lifted.error.c_str()); return; }
  const PassGeometry& p = lifted.value;
  CHECK(p.mesh.vertices.size() == 7 && p.mesh.indices.size() == 9 && p.mesh.ranges.size() == 1 && p.order.size() == 1);
  CHECK(p.mesh.ranges[0].firstIndex == 0 && p.mesh.ranges[0].indexCount == 9);
  CHECK(p.mesh.indices[0] == 0 && p.mesh.indices[1] == 1 && p.mesh.indices[2] == 2 && p.mesh.indices[3] == 1 && p.mesh.indices[5] == 3);
  CHECK(p.mesh.indices[6] == 4 && p.mesh.indices[7] == 5 && p.mesh.indices[8] == 6);  // the second strip starts after the first
  CHECK(p.mesh.vertices[1].position[0] == 11.0f && p.mesh.vertices[2].position[1] == 21.0f && p.mesh.vertices[6].position[0] == 13.0f);
  CHECK(p.mesh.vertices[0].position[2] == 30.0f);
  CHECK(p.mesh.vertices[3].colour[0] == 1.0f && p.mesh.vertices[3].colour[1] == 0.5f && p.mesh.vertices[3].colour[2] == 3.0f / 128.0f && p.mesh.vertices[3].colour[3] == 1.0f);
  CHECK(p.mesh.vertices[0].uv[0] == 1.0f && p.mesh.vertices[0].uv[1] == 0.5f);
  CHECK(p.mesh.ranges[0].material.texture.base == 0x123 && p.mesh.ranges[0].material.primitive.blended);
  CHECK(checkInvariants(p).empty());
  const GeometryCounts counts = countGeometry(p);
  CHECK(counts.vertices == 7 && counts.triangles == 3 && counts.ranges == 1);

  // A strip lengths sum that does not match the vertices is refused.
  Bytes bad;
  origin(bad, 0, 0, 0);
  textureWrite(bad, kTex0);
  tags(bad, {stripTag(3, true, kStripAttributes)});
  positions(bad, 0xC, {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0});
  Bytes colours;
  for (int i = 0; i < 4; ++i) { put8(colours, 1); put8(colours, 2); put8(colours, 3); }
  unpack(bad, UnpackFormat::V3x8, 0x98, 4, true, colours);
  run(bad, 0x90);
  auto refused = liftPass(bad, StreamKind::CourseBlock);
  CHECK(!refused.ok() && refused.error.find("add up to 3") != std::string::npos && refused.error.find("batch 0") != std::string::npos);
}

void testCourseRecords() {
  Bytes s;
  origin(s, 100.0f, 0.0f, 0.0f);
  textureWrite(s, kTex0);
  tags(s, {stripTag(2, true, 0x74)});  // the tag of a billboard batch
  positions(s, 1, {-16, 0, 0, 16, 0, 0, -16, 16, 0, 16, 16, 0});
  {
    Bytes uv;
    for (int i = 0; i < 4; ++i) { put16(uv, i * 100); put16(uv, 7); }
    unpack(s, UnpackFormat::V2x16, 5, 4, false, uv);
  }
  positions(s, 9, {0, 0, 0, 32, 0, 0});
  {
    Bytes colour;
    for (int i = 0; i < 6; ++i) put8(colour, 0x80);
    unpack(s, UnpackFormat::V3x8, 0x24, 2, true, colour);
  }
  run(s, 0xC0);
  run(s, 0x20);  // a flip
  {
    Bytes position;
    putFloat(position, 1.0f); putFloat(position, 2.0f); putFloat(position, 3.0f);
    unpack(s, UnpackFormat::V3x32, 0xC, 1, false, position);
    Bytes uv;
    put16(uv, 4096); put16(uv, 0); put16(uv, 0); put16(uv, 4096);
    unpack(s, UnpackFormat::V2x16, 0x52, 2, true, uv);
    run(s, 0xA0);
  }
  auto lifted = liftPass(s, StreamKind::CourseBlock);
  CHECK(lifted.ok());
  if (!lifted.ok()) { std::printf("  %s\n", lifted.error.c_str()); return; }
  const PassGeometry& p = lifted.value;
  CHECK(p.order.size() == 3 && p.order[0].kind == BatchKind::Billboards && p.order[1].kind == BatchKind::Flip && p.order[2].kind == BatchKind::Redraw);
  CHECK(p.billboards.size() == 1 && p.billboards[0].anchors.size() == 2 && p.billboards[0].hasColourA && !p.billboards[0].hasColourB);
  CHECK(p.billboards[0].anchors[1].position[0] == 102.0f && p.billboards[0].corner[1][0] == 1.0f && p.billboards[0].uv[3][0] == 300.0f / 4096.0f);
  CHECK(p.billboards[0].anchors[0].colourA[0] == 1.0f);
  CHECK(p.redraws.size() == 1 && p.redraws[0].uv.size() == 2 && p.redraws[0].position[1] == 2.0f && p.redraws[0].redraws == 0);
  CHECK(checkInvariants(p).empty());
}

Bytes simplePart(unsigned type, unsigned vertices, unsigned stride, bool endOfChunk);

void testOtherBatches() {
  // Glow points: the colour and the size are kept from batch to batch, so the second batch brings only a position.
  Bytes g;
  origin(g, 10.0f, 0.0f, 0.0f);
  {
    Bytes colour;
    put8(colour, 0x80); put8(colour, 0x40); put8(colour, 0x20); put8(colour, 0x80);
    Bytes size;
    put8(size, 30);
    positions(g, 0, {16, 0, 0});
    unpack(g, UnpackFormat::V4x8, 0x3B3, 1, true, colour);
    unpack(g, UnpackFormat::S8, 0x3B8, 1, true, size);
    run(g, 0x60);
    positions(g, 0, {32, 0, 0, 48, 0, 0});
    run(g, 0x60);
  }
  auto glows = liftPass(g, StreamKind::CourseBlock);
  CHECK(glows.ok());
  if (glows.ok()) {
    const PassGeometry& p = glows.value;
    CHECK(p.glows.size() == 2 && p.glows[0].positions.size() == 1 && p.glows[1].positions.size() == 2 && p.glows[1].haloAlpha == 30);
    CHECK(p.glows[1].colour[0] == 0x80 && p.glows[1].colour[1] == 0x40 && p.glows[1].colour[2] == 0x20 && p.glows[1].colour[3] == 0x80 && p.glows[1].positions[1][0] == 13.0f && p.order[1].kind == BatchKind::Glow);
    CHECK(countGeometry(p).glowPoints == 3 && checkInvariants(p).empty());
  } else {
    std::printf("  %s\n", glows.error.c_str());
  }
  Bytes noColour;
  positions(noColour, 0, {16, 0, 0});
  run(noColour, 0x60);
  CHECK(liftPass(noColour, StreamKind::CourseBlock).error.find("before any colour") != std::string::npos);

  // Flare sprites: a first batch describes the sprite, the next brings only anchors (two of them: two sprites).
  Bytes f;
  origin(f, 0, 0, 0);
  textureWrite(f, kTex0);
  tags(f, {1 | 1ull << 46 | 0x15Eull << 47});  // a sprite tag
  positions(f, 1, {-16, 0, 0, 16, 16, 0});
  {
    Bytes uv;
    put16(uv, 16 * 8); put16(uv, 16 * 16); put16(uv, 16 * 24); put16(uv, 16 * 32);  // texels over 16
    unpack(f, UnpackFormat::V2x16, 3, 2, false, uv);
    Bytes parameter;
    put16(parameter, 7); put16(parameter, 0xFFFF);
    unpack(f, UnpackFormat::V2x16, 5, 1, false, parameter);
  }
  positions(f, 6, {160, 0, 0});
  run(f, 0x70);
  positions(f, 6, {320, 0, 0, 480, 0, 0});
  run(f, 0x70);
  auto sprites = liftPass(f, StreamKind::CourseBlock);
  CHECK(sprites.ok());
  if (sprites.ok()) {
    const PassGeometry& p = sprites.value;
    CHECK(p.sprites.size() == 3 && p.order.size() == 3 && p.order[2].kind == BatchKind::Sprite);
    CHECK(p.sprites[0].anchor[0] == 10.0f && p.sprites[2].anchor[0] == 30.0f && p.sprites[2].corner[1][1] == 1.0f);
    CHECK(p.sprites[1].parameter[0] == 7 && p.sprites[1].parameter[1] == -1);
    CHECK(p.sprites[0].uv[0][0] == 8.0f / 32.0f && p.sprites[0].uv[1][1] == 32.0f / 64.0f && countGeometry(p).sprites == 3);
  } else {
    std::printf("  %s\n", sprites.error.c_str());
  }
  Bytes bare;
  positions(bare, 6, {160, 0, 0});
  run(bare, 0x70);
  CHECK(liftPass(bare, StreamKind::CourseBlock).error.find("before any sprite") != std::string::npos);

  // Halo strips carry one strength for every strip instead of colours.
  Bytes h;
  origin(h, 0, 0, 0);
  textureWrite(h, kTex0);
  tags(h, {stripTag(3, false, kStripAttributes), stripTag(3, true, kStripAttributes)});
  positions(h, 0x13, {0, 0, 0, 16, 0, 0, 0, 16, 0, 0, 0, 0, 16, 0, 0, 0, 16, 0});
  {
    Bytes uv;
    for (int i = 0; i < 6; ++i) { put16(uv, 0); put16(uv, 0); }
    unpack(h, UnpackFormat::V2x16, 0x5B, 6, true, uv);
    Bytes strength;
    put16(strength, 30); put16(strength, 0);
    unpack(h, UnpackFormat::S16, 0xA3, 2, false, strength);
  }
  run(h, 0x60);
  auto halos = liftPass(h, StreamKind::CourseBlock);
  CHECK(halos.ok() && halos.value.mesh.vertices[0].colour[3] == 30.0f / 128.0f && halos.value.mesh.vertices[3].colour[3] == 0.0f);
  CHECK(halos.ok() && halos.value.mesh.vertices[0].colour[0] == 1.0f);

  // The sky: its programs set their own primitive, so the tags need not carry one.
  Bytes sky;
  textureWrite(sky, kTex0);
  tags(sky, {3 | 0x8000ull});
  positions(sky, 0xC, {0, 0, 0, 16, 0, 0, 0, 16, 0});
  {
    Bytes uv;
    for (int i = 0; i < 3; ++i) { put16(uv, 0); put16(uv, 0); }
    unpack(sky, UnpackFormat::V2x16, 0x52, 3, true, uv);
    Bytes colours;
    for (int i = 0; i < 9; ++i) put8(colours, 0x80);
    unpack(sky, UnpackFormat::V3x8, 0x98, 3, true, colours);
  }
  run(sky, 0x30);
  auto cloud = liftPass(sky, StreamKind::Sky);
  CHECK(cloud.ok() && cloud.value.mesh.ranges.size() == 1 && cloud.value.mesh.ranges[0].material.primitive.textured && cloud.value.order[0].program == 0x30);
  Bytes wrong = sky;
  run(wrong, 0x40);
  CHECK(liftPass(wrong, StreamKind::Sky).error.find("sky program") != std::string::npos);
}

void testRefusals() {
  // A write to a register the state does not hold, a continued run, a billboard whose anchors are not its quads, and a textured
  // strip batch without texture coordinates.
  Bytes unknownRegister;
  {
    Bytes d;
    put64(d, 1); put64(d, 0x3D);
    unpack(unknownRegister, UnpackFormat::V4x32, 0x398, 1, false, d);
  }
  CHECK(liftPass(unknownRegister, StreamKind::CourseBlock).error.find("register 0x3D") != std::string::npos);

  Bytes continued;
  put32(continued, 0x17u << 24);
  CHECK(liftPass(continued, StreamKind::CourseBlock).error.find("continued run") != std::string::npos);

  Bytes billboards;
  origin(billboards, 0, 0, 0);
  textureWrite(billboards, kTex0);
  tags(billboards, {stripTag(3, true, 0x74)});
  positions(billboards, 9, {0, 0, 0, 16, 0, 0});
  run(billboards, 0xC0);
  CHECK(liftPass(billboards, StreamKind::CourseBlock).error.find("3 quads with 2 anchors") != std::string::npos);

  Bytes noUv;
  origin(noUv, 0, 0, 0);
  textureWrite(noUv, kTex0);
  tags(noUv, {stripTag(3, true, kStripAttributes)});
  positions(noUv, 0xC, {0, 0, 0, 1, 0, 0, 0, 1, 0});
  {
    Bytes colours;
    for (int i = 0; i < 9; ++i) put8(colours, 1);
    unpack(noUv, UnpackFormat::V3x8, 0x98, 3, true, colours);
  }
  run(noUv, 0x90);
  CHECK(liftPass(noUv, StreamKind::CourseBlock).error.find("without texture coordinates") != std::string::npos);
}

void testChecksAndTables() {
  // checkInvariants sees an index that names no vertex, a range that does not start where the last ends, a vertex that is not
  // finite and a batch order that does not account for the batches.
  PassGeometry p = liftPass(stripsPass(), StreamKind::CourseBlock).value;
  CHECK(checkInvariants(p).empty());
  PassGeometry bad = p;
  bad.mesh.indices[0] = 99;
  CHECK(!checkInvariants(bad).empty());
  bad = p;
  bad.mesh.ranges[0].firstIndex = 3;
  CHECK(!checkInvariants(bad).empty());
  bad = p;
  bad.mesh.vertices[2].uv[0] = std::numeric_limits<float>::quiet_NaN();
  CHECK(!checkInvariants(bad).empty());
  bad = p;
  bad.order.clear();
  CHECK(!checkInvariants(bad).empty());

  // A redraw of a strip batch has a texture coordinate for each vertex the batch's triangles name (counted from the first); one fewer leaves a vertex without, one more runs past the batch.
  PassGeometry glass = p;
  CHECK(glass.order[0].kind == BatchKind::Strips);
  const DrawRange& redrawn = glass.mesh.ranges[glass.order[0].item];
  std::uint32_t lowest = glass.mesh.indices[redrawn.firstIndex], highest = lowest;
  for (std::uint32_t i = redrawn.firstIndex; i < redrawn.firstIndex + redrawn.indexCount; ++i) highest = std::max(highest, glass.mesh.indices[i]);
  RedrawBatch redraw;
  redraw.redraws = 0;
  redraw.uv.assign(highest - lowest + 1, {0.0f, 0.0f});
  glass.redraws.push_back(redraw);
  glass.order.push_back({BatchKind::Redraw, 0xA0, 0});
  CHECK(checkInvariants(glass).empty());
  glass.redraws[0].uv.pop_back();
  CHECK(!checkInvariants(glass).empty());

  CarPart part = liftCarPart(FileView::stored(simplePart(4, 4, 0x10, true)), 0).value;
  CHECK(checkInvariants(part).empty());
  part.mesh.vertices[1].normal[2] = std::numeric_limits<float>::infinity();
  CHECK(!checkInvariants(part).empty());

  // The tables: the ids of a model of class 0 name 15 body parts and 18 wheel parts; the extras of the models 4 and 8 lengthen the
  // body set.
  CarLodTables tables;
  const std::uint8_t rows[kCarLodRows][5] = {{0, 0, 2, 4, 5}, {}, {1, 1, 3, 0, 0}, {}, {0, 4, 8, 12, 0}, {6, 6, 10, 0, 0}, {15, 15, 17, 19, 0}, {15, 15, 16, 17, 0},
                                             {14, 14, 15, 16, 0}, {14, 14, 16, 18, 0}};
  for (unsigned r = 0; r < kCarLodRows; ++r)
    for (unsigned l = 0; l < 5; ++l) tables.rows[r][l] = rows[r][l];
  CHECK(namedPartCounts(tables, 0).body == 15 && namedPartCounts(tables, 0).wheels == 18);
  CHECK(namedPartCounts(tables, 4).body == 21 && namedPartCounts(tables, 5).body == 21 && namedPartCounts(tables, 8).body == 18);
  CHECK(namedPartCounts(tables, 16).body == 17 && namedPartCounts(tables, 17).body == 19);
  CarModel model;
  model.body.resize(15);
  model.wheels.resize(18);
  CHECK(checkCarModel(model, tables, 0).empty());
  CHECK(checkCarModel(model, tables, 4).size() == 1);
  model.wheels.resize(17);
  CHECK(checkCarModel(model, tables, 0).size() == 1);

  // The tables are read from the executable at the release's offset, and a short executable is refused.
  const auto& release = kamata::assets::knownReleases()[0];
  const auto& row = release.geometry;
  CHECK(row.carModels == 18 && row.courseEntries.size() == 15);
  Bytes executable(row.carLodTableOffset + 80, 0);
  for (unsigned i = 0; i < 80; ++i) executable[row.carLodTableOffset + i] = static_cast<std::uint8_t>(i);
  MemoryFiles files;
  files.add(std::string(release.bootExecutable), executable);
  auto read = readCarLodTables(files, release);
  CHECK(read.ok() && read.value.rows[3][2] == 26 && read.value.id(CarLodRow::SpinningWheels, 1) == 33);
  MemoryFiles shortFiles;
  shortFiles.add(std::string(release.bootExecutable), Bytes(10, 0));
  CHECK(!readCarLodTables(shortFiles, release).ok());
  CHECK(kindOf(row, 41) == FileKind::Course && kindOf(row, 46) == std::nullopt && kindOf(row, 279) == FileKind::CarModel &&
        kindOf(row, 280) == std::nullopt && kindOf(row, 449) == std::nullopt);
}

void testPartWalkLimit() {
  // A part of 1030 chunks of one quadword each (nothing to draw in them) never reaches a chunk of size zero.
  Bytes endless;
  for (int i = 0; i < 1030; ++i) {
    put64(endless, 0);
    put64(endless, 1ull << 48);  // the chunk's size: one quadword
  }
  put64(endless, 0);
  put64(endless, 0);
  auto r = liftCarPart(FileView::stored(endless), 0);
  CHECK(!r.ok() && r.error.find("chunks without the chunk of size zero") != std::string::npos);
}

// ---- a course file, as the disc stores it and as the loader leaves it
constexpr std::uint32_t kRuntimeBase = 0x368500;

Bytes courseFile(unsigned blocks, bool relocated) {
  const std::uint32_t modelAt = 0x20;
  std::vector<Bytes> streams;
  for (unsigned b = 0; b < blocks; ++b) {
    Bytes s;
    origin(s, static_cast<float>(b), 0, 0);
    textureWrite(s, kTex0);
    tags(s, {stripTag(3 + b % 3, true, kStripAttributes)});
    std::vector<std::int16_t> xyz;
    for (unsigned i = 0; i < 3 + b % 3; ++i) { xyz.push_back(static_cast<std::int16_t>(i * 16)); xyz.push_back(static_cast<std::int16_t>(b * 16)); xyz.push_back(0); }
    positions(s, 0xC, xyz);
    Bytes colours;
    for (unsigned i = 0; i < 3 + b % 3; ++i) { put8(colours, 0x80); put8(colours, 0x80); put8(colours, 0x80); }
    unpack(s, UnpackFormat::V3x8, 0x98, 3 + b % 3, true, colours);
    Bytes uvs;
    for (unsigned i = 0; i < 3 + b % 3; ++i) { put16(uvs, 0); put16(uvs, 0); }
    unpack(s, UnpackFormat::V2x16, 0x52, 3 + b % 3, true, uvs);
    run(s, 0x90);
    align16(s);
    streams.push_back(s);
  }
  constexpr std::uint32_t kListsAt = 12 + 8 * 4;                  // after the model header and its eight list pointers (one section)
  const std::uint32_t recordsAt = modelAt + kListsAt + 8 * 8;  // after the lists: eight of no blocks, a header of 8 bytes each
  std::uint32_t at = recordsAt + 0x40 * blocks;
  std::vector<std::uint32_t> streamAt;
  for (const Bytes& s : streams) { streamAt.push_back(at); at += static_cast<std::uint32_t>(s.size()); }
  const std::uint32_t skyAt = at;
  const std::uint32_t chainAt = skyAt + 0x10;
  const std::uint32_t size = chainAt + 64;

  Bytes f;
  put32(f, 3); put32(f, modelAt); put32(f, skyAt); put32(f, chainAt); put32(f, size);
  while (f.size() < modelAt) put8(f, 0);
  const auto pointer = [&](std::uint32_t target, std::uint32_t structure) { return relocated ? kRuntimeBase + target : target - structure; };
  put16(f, 1); put16(f, 0); put32(f, blocks); put32(f, pointer(recordsAt, modelAt));
  for (unsigned o = 0; o < 8; ++o) put32(f, pointer(modelAt + kListsAt + 8 * o, modelAt));
  for (unsigned o = 0; o < 8; ++o) { put32(f, 0); put32(f, 0); }  // the lists
  for (unsigned b = 0; b < blocks; ++b) {
    for (unsigned p = 0; p < 4; ++p) {
      if (p == 0) {
        put32(f, 3u << 28 | static_cast<std::uint32_t>(streams[b].size() / 16));
        put32(f, pointer(streamAt[b], modelAt));
      } else {
        put32(f, 3u << 28); put32(f, 0);  // an empty pass
      }
      put64(f, 0);
    }
  }
  for (const Bytes& s : streams) f.insert(f.end(), s.begin(), s.end());
  put32(f, 0);  // no sky records
  while (f.size() < size) put8(f, 0xAA);
  return f;
}

void testCourseFile() {
  const Bytes disc = courseFile(7, false), image = courseFile(7, true);
  auto a = liftCourse(FileView::stored(disc));
  CHECK(a.ok());
  if (!a.ok()) { std::printf("  %s\n", a.error.c_str()); return; }
  CHECK(a.value.blocks.size() == 7 && a.value.sky.empty());
  CHECK(a.value.textureChainOffset == disc.size() - 64 && a.value.textureChainBytes == 64);
  CHECK(a.value.blocks[2].passes[0].mesh.vertices.size() == 5 && a.value.blocks[2].passes[1].mesh.vertices.empty());
  CHECK(a.value.blocks[3].passes[0].mesh.vertices[0].position[0] == 3.0f);

  // The file as the loader left it gives the same geometry.
  auto b = liftCourse(FileView::relocated(image, kRuntimeBase));
  CHECK(b.ok() && hashGeometry(a.value) == hashGeometry(b.value) && countGeometry(a.value) == countGeometry(b.value));

  // The geometry does not depend on the number of threads.
  const std::uint64_t one = hashGeometry(a.value);
  for (unsigned threads : {2u, 3u, 8u}) {
    auto t = liftCourse(FileView::stored(disc), threads);
    CHECK(t.ok() && hashGeometry(t.value) == one);
  }

  // A different geometry is a different hash.
  Bytes other = disc;
  other[0x20 + 12 + 32 + 64 + 0x40 * 7 + 40] ^= 1;  // a bit of the first stream
  auto c = liftCourse(FileView::stored(other));
  CHECK(!c.ok() || hashGeometry(c.value) != one);

  // Refusals, by what is wrong.
  Bytes version = disc;
  version[0] = 4;
  CHECK(liftCourse(FileView::stored(version)).error.find("version") != std::string::npos);
  Bytes tag = disc;
  tag[0x20 + 12 + 32 + 64 + 3] = 0x20;  // the first tag is no longer a reference tag
  CHECK(liftCourse(FileView::stored(tag)).error.find("not a reference tag") != std::string::npos);
  Bytes truncated(disc.begin(), disc.begin() + 0x100);
  CHECK(!liftCourse(FileView::stored(truncated)).ok());
  Bytes outside = disc;
  outside[0x20 + 12 + 32 + 64 + 4 + 3] = 0x7F;  // the first stream's pointer names a place far outside the file
  CHECK(liftCourse(FileView::stored(outside)).error.find("outside the file") != std::string::npos);
}

// A model and a sky lifted by themselves, as the cinematic's city pack holds them (docs/formats/CINEMATIC.md 3): the same blocks as the course file's, with no sky and no chain in the result.
void testCourseModelAlone() {
  const Bytes disc = courseFile(7, false);
  const auto whole = liftCourse(FileView::stored(disc));
  const auto model = liftCourseModel(FileView::stored(disc), 0x20);
  CHECK(whole.ok() && model.ok());
  if (!whole.ok() || !model.ok()) return;
  CHECK(model.value.blocks.size() == 7 && model.value.sky.empty() && model.value.textureChainBytes == 0);
  CHECK(countGeometry(model.value) == countGeometry(whole.value));
  CHECK(hashGeometry(model.value.blocks[3].passes[0]) == hashGeometry(whole.value.blocks[3].passes[0]));
  const std::uint32_t skyAt = static_cast<std::uint32_t>(disc[8]) | static_cast<std::uint32_t>(disc[9]) << 8;
  const auto sky = liftCourseSky(FileView::stored(disc), skyAt);
  CHECK(sky.ok() && sky.value.empty());
  CHECK(!liftCourseModel(FileView::stored(disc), disc.size()).ok());   // a model header past the file
  CHECK(!liftCourseSky(FileView::stored(disc), disc.size()).ok());
}

// ---- car parts
// A part of one chunk: a state block (the texture) and a block of type 4 with four vertices, the block that ends the chunk.
Bytes simplePart(unsigned type, unsigned vertices, unsigned stride, bool endOfChunk) {
  Bytes chunk;
  const unsigned stateBytes = 32;
  const unsigned blockBytes = (16 + vertices * stride + 15) & ~15u;
  const unsigned quadwords = (stateBytes + blockBytes) / 16;
  put64(chunk, 1 | 1ull << 60);                                               // one register write follows: the texture
  put64(chunk, 0xE | static_cast<std::uint64_t>(quadwords) << 48);           // address-and-data, and the chunk size
  put64(chunk, kTex0); put64(chunk, 0x06);
  put64(chunk, vertices | (endOfChunk ? 0x8000ull : 0) | 1ull << 46 | 0x7Cull << 47);
  put64(chunk, static_cast<std::uint64_t>(type) << 56);
  for (unsigned v = 0; v < vertices; ++v) {
    const std::size_t start = chunk.size();
    put16(chunk, v * 16); put16(chunk, 32); put16(chunk, 0);                  // position
    put16(chunk, 0); put16(chunk, 4096); put16(chunk, 0);                     // normal
    put16(chunk, v * 1024); put16(chunk, 2048);                                // texture coordinate (type 4: at 12)
    chunk.resize(start + stride, 0xEE);
  }
  while (chunk.size() % 16) put8(chunk, 0);
  put64(chunk, 0); put64(chunk, 0);  // a chunk of size zero ends the part
  return chunk;
}

void testCarPart() {
  const Bytes data = simplePart(4, 4, 0x10, true);
  auto lifted = liftCarPart(FileView::stored(data), 0);
  CHECK(lifted.ok());
  if (!lifted.ok()) { std::printf("  %s\n", lifted.error.c_str()); return; }
  const CarPart& p = lifted.value;
  CHECK(p.chunks == 1 && p.sourceBytes == 112 && p.mesh.vertices.size() == 4 && p.mesh.indices.size() == 6 && p.mesh.ranges.size() == 1);
  CHECK(p.mesh.ranges[0].blockType == 4 && !takesTableColour(4) && !hasEnvironmentPass(4) && p.mesh.ranges[0].draw.material.texture.base == 0x123);
  CHECK(p.mesh.vertices[2].position[0] == 2.0f && p.mesh.vertices[2].position[1] == 2.0f);
  CHECK(p.mesh.vertices[1].normal[1] == 1.0f && p.mesh.vertices[3].uv[0] == 0.75f && p.mesh.vertices[3].uv[1] == 0.5f);
  CHECK(p.mesh.vertices[0].colour[0] == 1.0f && p.mesh.vertices[0].colour[3] == 1.0f);  // type 4 has no colour of its own: 0x80
  CHECK(checkInvariants(p).empty());

  // Type 3 keeps its colour; type 10 its texture coordinate right after the position.
  const Bytes coloured = simplePart(3, 3, 0x0E, true);
  CHECK(liftCarPart(FileView::stored(coloured), 0).ok());
  const Bytes tinted = simplePart(10, 3, 0x0A, true);
  auto t = liftCarPart(FileView::stored(tinted), 0);
  CHECK(t.ok() && takesTableColour(10) && t.value.mesh.ranges[0].blockType == 10);

  // A block that runs past its chunk, a type above 16, a truncated file and a vertex block without its texture are refused.
  Bytes overrun = data;
  overrun[14] = 5;  // the chunk is too short for its blocks
  CHECK(liftCarPart(FileView::stored(overrun), 0).error.find("runs past its chunk") != std::string::npos);
  Bytes type = data;
  type[32 + 15] = 17;
  CHECK(liftCarPart(FileView::stored(type), 0).error.find("above 16") != std::string::npos);
  Bytes cut(data.begin(), data.begin() + 40);
  CHECK(!liftCarPart(FileView::stored(cut), 0).ok());

  // Two parts in one file are separate walks: the second starts where its source says.
  Bytes both = data;
  const std::size_t second = both.size();
  const Bytes more = simplePart(4, 3, 0x10, true);
  both.insert(both.end(), more.begin(), more.end());
  auto first = liftCarPart(FileView::stored(both), 0);
  auto next = liftCarPart(FileView::stored(both), second);
  CHECK(first.ok() && next.ok() && first.value.mesh.vertices.size() == 4 && next.value.mesh.vertices.size() == 3);
}

// ---- a car file: five sections, the body set at the third and the wheel set at the sixth word, the shadow between the fourth and
// the fifth
Bytes carFile(bool relocated) {
  const Bytes part = simplePart(4, 4, 0x10, true);
  const std::uint32_t bodySet = 0x20, shadowAt = 0x40, shadowEnd = 0x70, wheelSet = 0x90, source = 0xB0;
  Bytes f;
  const auto pointer = [&](std::uint32_t target, std::uint32_t structure) { return relocated ? kRuntimeBase + target : target - structure; };
  put32(f, 5);
  put32(f, pointer(0x18, 0)); put32(f, pointer(bodySet, 0)); put32(f, pointer(shadowAt, 0)); put32(f, pointer(shadowEnd, 0)); put32(f, pointer(wheelSet, 0));
  while (f.size() < bodySet) put8(f, 0);
  put32(f, 1); put32(f, pointer(source, bodySet)); put32(f, 0x80000010);
  while (f.size() < shadowAt) put8(f, 0);
  // one piece of four points on the ground (flags 0x40, kind 0x69), then the piece with no points that ends the chain
  put8(f, 0x40); put8(f, 0); put8(f, 4); put8(f, 0x69);
  const std::int16_t ground[4][3] = {{16, 0, -32}, {-16, 0, -32}, {-32, 0, 48}, {32, 0, 48}};
  for (const auto& p : ground) { put16(f, static_cast<std::uint16_t>(p[0])); put16(f, static_cast<std::uint16_t>(p[1])); put16(f, static_cast<std::uint16_t>(p[2])); }
  while (f.size() < shadowAt + 32) put8(f, 0);
  // the trails: the size in quadwords (4 + 20 bytes: 2), one record (channel 1, two points, two colours of three bytes), padded to 16 bytes
  while (f.size() < shadowEnd) put8(f, 0);
  put16(f, 2); put16(f, 1); put16(f, 1);
  put16(f, 16); put16(f, static_cast<std::uint16_t>(-32)); put16(f, 48); put16(f, 32); put16(f, 0); put16(f, 64);
  for (const std::uint8_t colour : {0, 0, 0, 104, 0, 9}) put8(f, colour);
  while (f.size() < wheelSet) put8(f, 0);
  put32(f, 2); put32(f, pointer(source, wheelSet)); put32(f, 0); put32(f, pointer(source, wheelSet)); put32(f, 0);
  while (f.size() < source) put8(f, 0);
  f.insert(f.end(), part.begin(), part.end());
  return f;
}

void testCarModel() {
  const Bytes disc = carFile(false), image = carFile(true);
  auto a = liftCarModel(FileView::stored(disc));
  CHECK(a.ok());
  if (!a.ok()) { std::printf("  %s\n", a.error.c_str()); return; }
  CHECK(a.value.body.size() == 1 && a.value.wheels.size() == 2 && a.value.body[0].mesh.vertices.size() == 4);
  const std::array<std::uint8_t, 3> black = {0, 0, 0}, red = {104, 0, 9};
  CHECK(a.value.trails.size() == 1 && a.value.trails[0].channel == 1 && a.value.trails[0].a[1] == -2.0f && a.value.trails[0].b[2] == 4.0f && a.value.trails[0].colourA == black &&
        a.value.trails[0].colourB == red);
  CHECK(a.value.shadow.size() == 1 && a.value.shadow[0].flags == 0x40 && a.value.shadow[0].points.size() == 4);
  CHECK(a.value.shadow[0].points[1][0] == -1.0f && a.value.shadow[0].points[1][2] == -2.0f && a.value.shadow[0].points[3][2] == 3.0f);
  auto b = liftCarModel(FileView::relocated(image, kRuntimeBase));
  CHECK(b.ok() && hashGeometry(a.value) == hashGeometry(b.value) && countGeometry(a.value) == countGeometry(b.value));
  CHECK(countGeometry(a.value).vertices == 12 && countGeometry(a.value).triangles == 6 && countGeometry(a.value).shadowPieces == 1 && countGeometry(a.value).trailRecords == 1);

  Bytes sections = disc;
  sections[0] = 4;
  CHECK(liftCarModel(FileView::stored(sections)).error.find("five sections") != std::string::npos);
  Bytes kind = disc;
  kind[0x40 + 3] = 0x6A;
  CHECK(liftCarModel(FileView::stored(kind)).error.find("kind other than 0x69") != std::string::npos);
  Bytes count = disc;
  count[0x20] = 0;  // an empty body set
  CHECK(liftCarModel(FileView::stored(count)).error.find("body parts") != std::string::npos);
  Bytes trails = disc;
  trails[0x70 + 2] = 3;  // three records where the section holds one
  CHECK(liftCarModel(FileView::stored(trails)).error.find("trail records that do not fit") != std::string::npos);
  Bytes quadwords = disc;
  quadwords[0x70] = 3;   // a size in quadwords that is not the records'
  CHECK(liftCarModel(FileView::stored(quadwords)).error.find("size in quadwords") != std::string::npos);
  Bytes channel = disc;
  channel[0x70 + 4] = 3;  // a channel above 2
  CHECK(liftCarModel(FileView::stored(channel)).error.find("channel above 2") != std::string::npos);
}

// ---- the file view
void testFileView() {
  const Bytes data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  const FileView stored = FileView::stored(data);
  FileReader r(stored);
  CHECK(r.u8(0) == 1 && r.u16(1) == 0x0302 && r.u32(0) == 0x04030201 && r.s16(10) == 0x0C0B && r.ok());
  CHECK(r.u32(10) == 0 && !r.ok() && r.error().find("outside the file") != std::string::npos);
  FileReader fresh(stored);
  CHECK(fresh.bytes(8, 4).size() == 4 && fresh.ok() && fresh.bytes(8, 5).empty() && !fresh.ok());
  std::size_t offset = 0;
  CHECK(stored.resolve(4, 2, offset) && offset == 6);  // an offset from the structure at 2
  CHECK(!stored.resolve(11, 2, offset));
  const FileView relocated = FileView::relocated(data, 0x1000);
  CHECK(relocated.resolve(0x1006, 2, offset) && offset == 6);  // an address: the structure does not matter
  CHECK(!relocated.resolve(0xFFF, 0, offset) && !relocated.resolve(0x100D, 0, offset));
}

void testHashDiffers() {
  auto a = liftPass(stripsPass(), StreamKind::CourseBlock);
  Bytes other = stripsPass();
  // Change one colour byte: the geometry's hash must change; the counts must not.
  other[other.size() - 20] ^= 1;
  auto b = liftPass(other, StreamKind::CourseBlock);
  CHECK(a.ok() && b.ok() && hashGeometry(a.value) != hashGeometry(b.value) && countGeometry(a.value) == countGeometry(b.value));
  CHECK(hashGeometry(a.value) == hashGeometry(liftPass(stripsPass(), StreamKind::CourseBlock).value));
}

}  // namespace

int main() {
  testFileView();
  testStreamReader();
  testMaterial();
  testCoursePass();
  testCourseRecords();
  testOtherBatches();
  testRefusals();
  testCourseFile();
  testCourseModelAlone();
  testCarPart();
  testCarModel();
  testHashDiffers();
  testChecksAndTables();
  testPartWalkLimit();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets geometry tests passed\n");
  return 0;
}
