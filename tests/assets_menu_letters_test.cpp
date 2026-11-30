// The 3D letters' reader over made-up data (docs/formats/MENU_LETTERS.md): a pack of 94 glyph meshes turned into triangles, the glyph lookup's space and its refusals. No byte of the game is in it; the
// match against the game's own files is assets_menu_letters_disc.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/menu/menu_letters.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
  b.push_back(static_cast<std::uint8_t>(v));
  b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
  put16(b, static_cast<std::uint16_t>(v));
  put16(b, static_cast<std::uint16_t>(v >> 16));
}

// A mesh: glyph `g` has one strip of `3 + g % 3` vertices (x = 10 g + k, y = -k, z 0, colour 64), and glyph 5 a second strip of three.
std::vector<std::uint8_t> meshOf(std::uint32_t g) {
  std::vector<std::uint8_t> m;
  const std::uint16_t strips = g == 5 ? 2 : 1;
  put16(m, strips);
  put16(m, 2);
  for (std::uint16_t s = 0; s < strips; ++s) {
    const std::uint32_t count = s == 0 ? 3 + g % 3 : 3;
    put32(m, count);
    for (std::uint32_t k = 0; k < count; ++k) {
      put16(m, static_cast<std::uint16_t>(10 * g + k));
      put16(m, static_cast<std::uint16_t>(-static_cast<std::int16_t>(k)));
      put16(m, 0);
      put16(m, 64);
    }
  }
  return m;
}

std::vector<std::uint8_t> packOf(std::uint32_t meshes) {
  std::vector<std::vector<std::uint8_t>> sections;
  for (std::uint32_t g = 0; g < meshes; ++g) sections.push_back(meshOf(g));
  std::vector<std::uint8_t> pack;
  put32(pack, meshes);
  std::uint32_t offset = 4 + 4 * meshes;
  for (const auto& s : sections) {
    put32(pack, offset);
    offset += static_cast<std::uint32_t>(s.size());
  }
  for (const auto& s : sections) pack.insert(pack.end(), s.begin(), s.end());
  return pack;
}

void testGlyphs() {
  const auto glyphs = readMenuLetterGlyphs(packOf(kLetterGlyphs));
  CHECK(glyphs.ok() && glyphs.value.size() == kLetterGlyphs);
  if (!glyphs.ok()) return;
  CHECK(glyphs.value[0].strips == 1 && glyphs.value[0].triangles.size() == 1);   // 3 vertices: one triangle
  CHECK(glyphs.value[2].triangles.size() == 3);                                    // 5 vertices: three
  CHECK(glyphs.value[5].strips == 2 && glyphs.value[5].triangles.size() == 4);   // 5 + 3 vertices: three, then one
  const MenuLetterTriangle& t = glyphs.value[2].triangles[1];                      // corners 1, 2, 3 of the strip
  CHECK(t.corners[0].x == 21 && t.corners[1].x == 22 && t.corners[2].x == 23 && t.corners[2].y == -3 && t.corners[0].colourIndex == 64);
  const MenuLetterTriangle& second = glyphs.value[5].triangles[3];                 // the second strip starts again
  CHECK(second.corners[0].x == 50 && second.corners[2].x == 52);
  CHECK(!readMenuLetterGlyphs(packOf(kLetterGlyphs - 1)).ok());                    // the wrong count
  std::vector<std::uint8_t> cut = packOf(kLetterGlyphs);
  cut.resize(cut.size() - 4);                                                      // the last glyph's strip runs past the pack
  CHECK(!readMenuLetterGlyphs(cut).ok());
}

// The same reader for a pack of another count (the round models of entry 764 are eight): every section read, the count not checked, a cut pack refused.
void testMeshPack() {
  const auto eight = readMenuMeshPack(packOf(8));
  CHECK(eight.ok() && eight.value.size() == 8);
  if (eight.ok() && eight.value.size() == 8) CHECK(eight.value[7].triangles.size() == 2 && eight.value[5].strips == 2);
  const auto none = readMenuMeshPack(packOf(0));
  CHECK(none.ok() && none.value.empty());
  std::vector<std::uint8_t> cut = packOf(8);
  cut.resize(cut.size() - 5);
  CHECK(!readMenuMeshPack(cut).ok());
}

void testLookup() {
  MenuLetters letters;
  auto glyphs = readMenuLetterGlyphs(packOf(kLetterGlyphs));
  CHECK(glyphs.ok());
  letters.fonts[0].glyphs = glyphs.value;
  const auto a = menuLetterGlyph(letters, 0, '"');                                 // character 0x22: glyph 1
  CHECK(a.ok() && a.value == &letters.fonts[0].glyphs[1]);
  const auto space = menuLetterGlyph(letters, 0, ' ');
  CHECK(space.ok() && space.value == nullptr);
  const auto tilde = menuLetterGlyph(letters, 0, '~');
  CHECK(tilde.ok() && tilde.value == &letters.fonts[0].glyphs[kLetterGlyphs - 1]);
  CHECK(!menuLetterGlyph(letters, 0, 0x7F).ok());   // past the table
  CHECK(!menuLetterGlyph(letters, 0, '\n').ok());
  CHECK(!menuLetterGlyph(letters, 1, 'A').ok());    // a slot with no meshes
  CHECK(!menuLetterGlyph(letters, 5, 'A').ok());    // not a font
  CHECK(!menuLetterGlyph(letters, -1, 'A').ok());
}

}  // namespace

int main() {
  testGlyphs();
  testMeshPack();
  testLookup();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
