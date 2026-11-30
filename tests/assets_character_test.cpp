// The character reader (src/assets/cinematic_character.h) over a part set and tracks made here: one skinned part of two skin groups (3 and 2 vertices, the second group's block 16-aligned after the first) and one
// rigid part of two vertices. No byte of the game is in it; the real counts (44 parts, 34 skinned, 64 groups, 9,893 skinned vertices) are the disc test's. What is protected: the part record's fields where the
// study found them, the groups' tiling after the records, the vertex sum, the bone bound, the normals' scale and length, and the tracks' sizes (the header, frames x bones x 6, padded to 16).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "assets/detail/character_mode_registers.h"
#include "assets/cinematic_character_shots.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void put16(Bytes& out, std::size_t at, std::uint32_t v) {
  out[at] = static_cast<std::uint8_t>(v);
  out[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void put32(Bytes& out, std::size_t at, std::uint32_t v) {
  put16(out, at, v & 0xFFFF);
  put16(out, at + 2, v >> 16);
}

struct PartSet {
  Bytes bytes = Bytes(336, 0);
  static constexpr std::size_t kGroups = 112, kPosA = 176, kNormA = 224, kPosB = 272, kNormB = 288;
  PartSet() {
    put16(bytes, 0, 0x5946);
    put16(bytes, 2, 2);
    // Part 0: skinned, 2 groups, 5 vertices.
    const std::size_t a = 16;
    put16(bytes, a + 0, 1);
    put16(bytes, a + 10, 2);
    put16(bytes, a + 12, 5);
    put16(bytes, a + 14, 5);
    put32(bytes, a + 16, 16);
    put32(bytes, a + 20, 16);
    put32(bytes, a + 24, kPosA);
    put32(bytes, a + 28, kNormA);
    put16(bytes, a + 32, kGroups);
    // Part 1: rigid, 2 vertices.
    const std::size_t b = 16 + 0x30;
    put16(bytes, b + 12, 2);
    put16(bytes, b + 14, 2);
    put32(bytes, b + 16, 16);
    put32(bytes, b + 20, 16);
    put32(bytes, b + 24, kPosB);
    put32(bytes, b + 28, kNormB);
    // The groups: bones (3, 7, none, none) and (7, 9, none, none).
    const std::size_t g0 = kGroups, g1 = kGroups + 32;
    const std::uint16_t bones0[4] = {3, 7, 0xFFFF, 0xFFFF}, bones1[4] = {7, 9, 0xFFFF, 0xFFFF};
    for (int i = 0; i < 4; ++i) {
      put16(bytes, g0 + 2 * static_cast<std::size_t>(i), bones0[i]);
      put16(bytes, g1 + 2 * static_cast<std::size_t>(i), bones1[i]);
    }
    put16(bytes, g0 + 8, 3);
    put16(bytes, g0 + 10, 3);
    put16(bytes, g0 + 16, 0);
    put16(bytes, g0 + 24, 0);
    put16(bytes, g1 + 8, 2);
    put16(bytes, g1 + 10, 2);
    put16(bytes, g1 + 16, 32);
    put16(bytes, g1 + 24, 32);
    // Positions: vertex v of the part (in group order) is (v, 2v, -v); the normals (1, 0, 0) scaled.
    const auto vertex = [&](std::size_t pos, std::size_t norm, int v) {
      put16(bytes, pos, static_cast<std::uint32_t>(v));
      put16(bytes, pos + 2, static_cast<std::uint32_t>(2 * v));
      put16(bytes, pos + 4, static_cast<std::uint32_t>(-v) & 0xFFFF);
      put16(bytes, norm, 4096);
    };
    for (int v = 0; v < 3; ++v) vertex(kPosA + 6 * static_cast<std::size_t>(v), kNormA + 6 * static_cast<std::size_t>(v), v);
    for (int v = 0; v < 2; ++v) vertex(kPosA + 32 + 6 * static_cast<std::size_t>(v), kNormA + 32 + 6 * static_cast<std::size_t>(v), 3 + v);
    for (int v = 0; v < 2; ++v) vertex(kPosB + 6 * static_cast<std::size_t>(v), kNormB + 6 * static_cast<std::size_t>(v), 10 + v);
  }
};

void testParts() {
  PartSet good;
  const auto parts = readCharacterParts(good.bytes, 64);
  CHECK(parts.ok());
  if (parts.ok()) {
    CHECK(parts.value.size() == 2 && parts.value[0].skinned && !parts.value[1].skinned);
    const CharacterPart& a = parts.value[0];
    CHECK(a.groups.size() == 2 && a.groups[0].vertexCount == 3 && a.groups[1].vertexCount == 2 && a.groups[0].bones[1] == 7 && a.groups[0].bones[2] == 0xFFFF && a.groups[1].bones[1] == 9);
    CHECK(a.positions.size() == 5 && a.positions[2][0] == 2 && a.positions[2][1] == 4 && a.positions[2][2] == -2 && a.positions[3][0] == 3);   // the second group's vertices are after the first's
    CHECK(a.normals[4][0] == 1.0f && a.normals[4][1] == 0.0f);
    CHECK(parts.value[1].positions.size() == 2 && parts.value[1].positions[1][0] == 11 && parts.value[1].groups.empty());
  }
  {
    PartSet p;
    put16(p.bytes, 0, 0x5945);
    CHECK(!readCharacterParts(p.bytes, 64).ok());                 // not a part set
  }
  {
    PartSet p;
    put16(p.bytes, 16 + 14, 6);
    CHECK(!readCharacterParts(p.bytes, 64).ok());                 // the two vertex counts differ
    PartSet q;
    put16(q.bytes, 16 + 12, 6);
    put16(q.bytes, 16 + 14, 6);
    CHECK(!readCharacterParts(q.bytes, 64).ok());                 // the groups hold 5, not 6
  }
  {
    PartSet p;
    put16(p.bytes, PartSet::kGroups + 2, 64);
    CHECK(!readCharacterParts(p.bytes, 64).ok() && readCharacterParts(p.bytes, 65).ok());   // bone 64 of 64
  }
  {
    PartSet p;
    put16(p.bytes, 16 + 32, PartSet::kGroups + 32);
    CHECK(!readCharacterParts(p.bytes, 64).ok());                 // the groups do not follow the records
  }
  {
    PartSet p;
    put16(p.bytes, PartSet::kNormA, 2048);
    CHECK(!readCharacterParts(p.bytes, 64).ok());                 // a normal of length one half
  }
  {
    PartSet p;
    put32(p.bytes, 16 + 0x30 + 24, 330);
    CHECK(!readCharacterParts(p.bytes, 64).ok());                 // a rigid part's vertices pass the end
  }
}

// Strips, texture coordinates and weights over a rigid part of two vertices (one strip of two records ending its batch) and the skinned part of PartSet with weights between the normals.
void testGeometry() {
  Bytes rigid(256, 0);
  put16(rigid, 0, 0x5946);
  put16(rigid, 2, 1);
  put16(rigid, 16 + 4, 1);     // one strip
  put16(rigid, 16 + 6, 1);     // in one batch
  put16(rigid, 16 + 8, 2);     // two texture coordinates
  put16(rigid, 16 + 12, 2);
  put16(rigid, 16 + 14, 2);
  put32(rigid, 16 + 16, 160);  // the strips
  put32(rigid, 16 + 20, 192);  // the texture coordinates
  put32(rigid, 16 + 24, 128);  // the positions
  put32(rigid, 16 + 28, 144);  // the normals
  put16(rigid, 144, 4096);
  put16(rigid, 144 + 6, 4096);
  put16(rigid, 160, 2);        // the strip's first record: two vertices
  put16(rigid, 160 + 2, 0);
  put16(rigid, 160 + 8, 0x8000);   // the second record ends the batch
  put16(rigid, 160 + 10, 1);
  put16(rigid, 160 + 12, 1);
  put16(rigid, 160 + 14, 1);
  put32(rigid, 192, 4146);
  put32(rigid, 192 + 4, 12756);
  put32(rigid, 192 + 8, 4143);
  put32(rigid, 192 + 12, 12761);
  auto parts = readCharacterParts(rigid, 64);
  CHECK(parts.ok());
  if (!parts.ok()) return;
  CHECK(readCharacterGeometry(rigid, parts.value).ok());
  const CharacterPart& p = parts.value[0];
  CHECK(p.strips.size() == 1 && p.strips[0].records.size() == 2 && p.strips[0].endsBatch && p.strips[0].records[1].position == 1 && p.strips[0].records[1].texcoord == 1);
  CHECK(p.texcoords.size() == 2 && p.texcoords[1][0] == 4143 && p.texcoords[1][1] == 12761);
  {
    Bytes bad = rigid;
    put16(bad, 160 + 10, 5);   // a normal index beyond the vertices
    auto q = readCharacterParts(bad, 64);
    CHECK(q.ok() && !readCharacterGeometry(bad, q.value).ok());
  }
  {
    Bytes bad = rigid;
    put16(bad, 160 + 8, 0);    // no record ends the batch
    auto q = readCharacterParts(bad, 64);
    CHECK(q.ok() && !readCharacterGeometry(bad, q.value).ok());
  }
  {
    Bytes bad = rigid;
    put16(bad, 16 + 6, 2);     // two batches counted, one found
    auto q = readCharacterParts(bad, 64);
    CHECK(q.ok() && !readCharacterGeometry(bad, q.value).ok());
  }
  // The weights of the skinned part: four bytes a vertex that sum to 252 to 255.
  PartSet skinned;
  put32(skinned.bytes, PartSet::kGroups + 20, 304);
  put32(skinned.bytes, PartSet::kGroups + 32 + 20, 316);
  for (std::size_t v = 0; v < 5; ++v) {
    skinned.bytes[304 + 4 * v] = 200;
    skinned.bytes[304 + 4 * v + 1] = 55;
  }
  auto set = readCharacterParts(skinned.bytes, 64);
  CHECK(set.ok() && readCharacterGeometry(skinned.bytes, set.value).ok());
  if (set.ok()) CHECK(set.value[0].weights.size() == 5 && set.value[0].weights[4][0] == 200 && set.value[0].weights[4][1] == 55 && set.value[1].weights.empty());
  skinned.bytes[304 + 4 * 3 + 1] = 40;   // 240
  auto low = readCharacterParts(skinned.bytes, 64);
  CHECK(low.ok() && !readCharacterGeometry(skinned.bytes, low.value).ok());
  // The texture register's fields.
  const CharacterTexture t = decodeTexture(0x20043586A5321A80ull);
  CHECK(t.pictureBlock == 0x1A80 && t.widthLog2 == 9 && t.heightLog2 == 10 && t.hasAlpha && t.paletteBlock == 0x21AC);
}

void testTracks() {
  // A rotation track of 2 bones and 2 frames: a header of 8, 24 bytes of angles, padded to 16.
  Bytes rotation(32, 0);
  put16(rotation, 0, 2);
  put16(rotation, 2, 2);
  put16(rotation, 8, 100);
  put16(rotation, 8 + 22, 0xFFFF);
  const auto r = readRotationTrack(rotation, 2);
  CHECK(r.ok() && r.value.frames == 2 && r.value.angles.size() == 4 && r.value.angles[0][0] == 100 && r.value.angles[3][2] == -1);
  CHECK(!readRotationTrack(rotation, 3).ok());                       // another bone count
  CHECK(!readRotationTrack(Bytes(40, 0), 2).ok());                    // not padded to 16
  Bytes rig(32, 0);
  put16(rig, 0, 2);
  put16(rig, 2, 2);
  CHECK(readRotationTrack(rig, 2).ok());                               // 8 + 24 = 32: the car rigs' tracks have the same header (the game's one function reads them)
  // A translation track of 3 entries and 2 frames: 16 and 96 bytes.
  Bytes translation(112, 0);
  put16(translation, 0, 3);
  put16(translation, 2, 2);
  put32(translation, 16 + 4, 0x3F800000);   // 1.0 in the first entry's y
  const auto t = readTranslationTrack(translation, 3);
  CHECK(t.ok() && t.value.offsets.size() == 6 && t.value.offsets[0][1] == 1.0f);
  Bytes nan = translation;
  put32(nan, 16, 0x7FC00000);
  CHECK(!readTranslationTrack(nan, 3).ok());
  CHECK(!readTranslationTrack(Bytes(100, 0), 3).ok());
  // Rest offsets and the hierarchy words.
  Bytes rest(16 + 2 * 16, 0);
  put16(rest, 0, 2);
  put32(rest, 16 + 16 + 4, 0xC1A00000);   // -20.0
  const auto o = readRestOffsets(rest, 2);
  CHECK(o.ok() && o.value[1][1] == -20.0f && !readRestOffsets(rest, 3).ok());
  Bytes words(32, 0);                       // 8 + 2 bones x 8 = 24, padded to 32
  put16(words, 0, 2);
  put16(words, 8, 0xFFFF);                  // bone 0 is the root
  put16(words, 8 + 2, 0);                   // bone 1 hangs on bone 0
  put16(words, 8 + 4, 1);                   // the flags
  put16(words, 8 + 6, 0);
  const auto h = readHierarchy(words, 2);
  CHECK(h.ok() && h.value.parent[0] == -1 && h.value.parent[1] == 0 && h.value.offsetFromTrack[0] == 1 && h.value.offsetFromTrack[1] == 0 && !readHierarchy(words, 4).ok());
  put16(words, 8 + 2, 1);
  CHECK(!readHierarchy(words, 2).ok());     // a parent that is not an earlier bone
}


// The draw modes decoded from the blocks of `0x232328` (docs/formats/CINEMATIC.md 7.7) and the shot rules' invariants: a shot is a character shot or a car shot, never both, and the hide-later tick is set only for the two shots
// that switch.
void testDrawModes() {
  const CharacterDrawMode& opaque = characterDrawMode(0);
  CHECK(opaque.alphaTest.enabled && opaque.alphaTest.function == AlphaTestFunction::Greater && opaque.alphaTest.reference == 0x50 && opaque.alphaTest.onFail == AlphaFailAction::ColourOnly);
  CHECK(opaque.blend.a == BlendInput::Source && opaque.blend.b == BlendInput::Destination && opaque.blend.c == BlendFactor::Constant && opaque.blend.d == BlendInput::Destination && opaque.blend.constant == 0x7F);
  CHECK(opaque.depthTest && opaque.depthFunction == DepthFunction::GreaterEqual && opaque.depthWrite && opaque.setDestinationAlpha && !opaque.destinationAlpha.enabled);
  const CharacterDrawMode& edge = characterDrawMode(1);
  CHECK(edge.blend.c == BlendFactor::SourceAlpha && edge.alphaTest.onFail == AlphaFailAction::ColourAndAlphaOnly && edge.setDestinationAlpha);
  CHECK(characterDrawMode(2).alphaTest.enabled && characterDrawMode(2).alphaTest.function == AlphaTestFunction::Always && !characterDrawMode(2).setDestinationAlpha);
  CHECK(characterDrawMode(3).blend.constant == 0 && characterDrawMode(3).blend.c == BlendFactor::Constant);
  CHECK(characterDrawMode(4).alphaTest.reference == 0x50 && !characterDrawMode(4).setDestinationAlpha && characterDrawMode(4).blend.c == BlendFactor::SourceAlpha);
  const CharacterDrawMode& shadow = characterDrawMode(5);
  CHECK(shadow.destinationAlpha.enabled && shadow.destinationAlpha.mustBeSet && shadow.constantColour && shadow.colour[3] == 0x50 && shadow.colour[0] == 0x50);
  CHECK(shadow.blend.a == BlendInput::Destination && shadow.blend.b == BlendInput::Zero && shadow.blend.d == BlendInput::Zero && shadow.blend.constant == 0x40 && shadow.depthWrite);
  CHECK(characterModeRegisters(0).size() == 6 && characterModeRegisters(5).size() == 4 && characterModeRegisters(6).empty());

  for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
    const CharacterShotRule& rule = characterShotRule(shot);
    CHECK(!(rule.character && rule.carA >= 0));
    CHECK(rule.hideLaterAt == 0 || shot == 2 || shot == 4);
    if (rule.character) CHECK(rule.animation >= 1 && rule.animation <= 18);
  }
  CHECK(characterShotRule(40).character == false);
}

}  // namespace

int main() {
  testParts();
  testGeometry();
  testTracks();
  testDrawModes();
  if (g_failures == 0) std::printf("assets_character_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
