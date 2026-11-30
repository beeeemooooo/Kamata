// The 3D letters over the user's disc (docs/formats/MENU_LETTERS.md): the three packs' counts, the tables, and the name entry's title laid out from them as `0x283C80` and `0x259420` lay it out,
// whose extent must be the stock frame's (tick 1404 of walk W1: "NEW  ENTRY" covers x 187 to 390 and y 14 to 28 of the 597 by 448 frame, x 200.0 to 419.8 in the 640-wide screen). Skipped (77)
// without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

#include "assets/executable_image.h"
#include "assets/file_system.h"
#include "assets/game_files.h"
#include "assets/menu/menu_letters.h"
#include "assets/menu/menu_models.h"
#include "check.h"
#include "disc_env.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kTitleScaleBelowGlobalPointer = 0x6E6C;   // `0x283C80` stores the float at gp - 0x6E6C as the pose's scale (0.5098)
constexpr float kTitleX = 320.0f, kTitleY = 29.0f;               // its literals 0x43A00000 and 0x41E80000

struct Extent {
  float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
};

// `0x2596B8` centres (x plus minus half its sum), then `0x259420` with mode 0xB000 (font 0, no slant, the pose at rest: angles and lift zero) through `0x2589B8`.
Extent layTitle(const MenuLetters& letters, const std::string& text, float scale) {
  const MenuLetterFont& font = letters.fonts[0];
  float sum = 0.0f;
  for (std::size_t i = 1; i < text.size(); ++i) sum += (font.advance[static_cast<std::size_t>(text[i] - 0x20)] + kLetterAdvanceConstant / 2) * scale / 16.0f;
  sum += (font.terminatorAdvance + kLetterAdvanceConstant / 2) * scale / 16.0f;
  float x = kTitleX - 0.5f * sum;
  Extent e;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto glyph = menuLetterGlyph(letters, 0, text[i]);
    CHECK(glyph.ok());
    if (glyph.ok() && glyph.value != nullptr)
      for (const MenuLetterTriangle& t : glyph.value->triangles)
        for (const MenuLetterCorner& c : t.corners) {
          const float px = x + scale * static_cast<float>(c.x) / 16.0f;
          const float py = kTitleY + scale * letters.verticalSqueeze * static_cast<float>(c.y) / 16.0f;
          e.minX = std::min(e.minX, px); e.maxX = std::max(e.maxX, px);
          e.minY = std::min(e.minY, py); e.maxY = std::max(e.maxY, py);
        }
    if (i + 1 < text.size())
      x += (font.advance[static_cast<std::size_t>(text[i] - 0x20)] + font.advance[static_cast<std::size_t>(text[i + 1] - 0x20)] + kLetterAdvanceConstant) * scale * kLetterAdvanceUnit;
  }
  return e;
}

bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

}  // namespace

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = GameFiles::open(std::filesystem::path(disc));
  CHECK(game.ok());
  if (!game.ok()) return 1;
  auto bytes = readWholeFile(game.value->files(), game.value->release().bootExecutable);
  CHECK(bytes.ok());
  if (!bytes.ok()) return 1;
  auto image = ExecutableImage::parse(std::move(bytes.value));
  CHECK(image.ok());
  if (!image.ok()) return 1;
  const auto letters = readMenuLetters(*game.value, image.value);
  if (!letters.ok()) std::printf("readMenuLetters: %s\n", letters.error.c_str());
  CHECK(letters.ok());
  if (!letters.ok()) return 1;
  const MenuLetters& l = letters.value;

  // The packs: 94 glyphs each, the vertices the strips hold (triangles + 2 a strip), every colour index 64 and every z 0.
  const std::uint32_t expectedEntries[kLetterFontSlots] = {511, 0, 512, 513, 0};
  const std::uint32_t expectedVertices[kLetterFontSlots] = {4650, 0, 4873, 5672, 0};
  for (std::int32_t f = 0; f < kLetterFontSlots; ++f) {
    const MenuLetterFont& font = l.fonts[static_cast<std::size_t>(f)];
    CHECK(font.entry == expectedEntries[f]);
    CHECK(font.glyphs.size() == (expectedEntries[f] != 0 ? kLetterGlyphs : 0u));
    std::uint32_t vertices = 0;
    bool plain = true;
    for (const MenuLetterGlyph& g : font.glyphs) {
      vertices += static_cast<std::uint32_t>(g.triangles.size()) + 2 * g.strips;
      for (const MenuLetterTriangle& t : g.triangles)
        for (const MenuLetterCorner& c : t.corners) plain = plain && c.colourIndex == 64 && c.z == 0;
    }
    std::printf("font %d: entry %u, %zu glyphs, %u vertices\n", f, font.entry, font.glyphs.size(), vertices);
    CHECK(vertices == expectedVertices[f]);
    CHECK(plain);
  }
  // The tables: font 0's space, E and N, its terminator word, font 4's space, the squeeze.
  CHECK(l.fonts[0].advance[0] == 100.0f && l.fonts[0].advance['E' - 0x20] == 722.0f && l.fonts[0].advance['N' - 0x20] == 718.0f);
  CHECK(l.fonts[0].terminatorAdvance == 545.0f);
  CHECK(l.fonts[4].advance[0] == 10.0f);
  CHECK(near(l.verticalSqueeze, 0.92f, 1e-6f));

  // The name entry's title against the stock frame.
  ImageReader reader(image.value);
  const float scale = reader.f32(game.value->release().loader.globalPointer - kTitleScaleBelowGlobalPointer);
  CHECK(reader.status().ok() && near(scale, 0.5098f, 1e-5f));
  const Extent e = layTitle(l, "NEW  ENTRY", scale);
  std::printf("NEW  ENTRY: x %.2f to %.2f, y %.2f to %.2f (640 by 448)\n", e.minX, e.maxX, e.minY, e.maxY);
  CHECK(near(e.minX, 200.0f, 0.5f) && near(e.maxX, 419.8f, 0.5f) && near(e.minY, 13.1f, 0.5f) && near(e.maxY, 29.0f, 0.5f));
  // In the 597-wide frame the stock title covers x 187 to 390 (pixel centres): within a pixel of the layout.
  CHECK(near(e.minX * 597.0f / 640.0f, 187.0f, 1.0f) && near(e.maxX * 597.0f / 640.0f, 390.5f, 1.5f));
  // The round models (entry 764, MENU_MODELS.md): eight meshes in the letters' layout, flat (z 0, colour index 64); the disc of 120 triangles and the thin ring of 192 are the class screen's.
  const auto models = readMenuModels(*game.value, image.value);
  if (!models.ok()) std::printf("readMenuModels: %s\n", models.error.c_str());
  CHECK(models.ok());
  if (models.ok()) {
    const std::size_t expectedTriangles[8] = {120, 192, 192, 192, 147, 192, 205, 179};
    CHECK(models.value.entry == 764 && models.value.meshes.size() == 8 && near(models.value.verticalSqueeze, 0.92f, 1e-6f));
    for (std::size_t i = 0; i < models.value.meshes.size() && i < 8; ++i) {
      CHECK(models.value.meshes[i].triangles.size() == expectedTriangles[i]);
      for (const MenuLetterTriangle& t : models.value.meshes[i].triangles)
        for (const MenuLetterCorner& c : t.corners) CHECK(c.colourIndex == 64 && c.z == 0);
    }
    if (models.value.meshes.size() == 8) {
      // The thin ring (mesh 3): every corner between radius 1421 and 1536 sixteenths of a unit of the centre; the disc (mesh 0) reaches 1536 and has the centre as a corner.
      float inner = 1e9f, outer = 0.0f;
      for (const MenuLetterTriangle& t : models.value.meshes[3].triangles)
        for (const MenuLetterCorner& c : t.corners) {
          const float r = std::sqrt(static_cast<float>(c.x) * static_cast<float>(c.x) + static_cast<float>(c.y) * static_cast<float>(c.y));
          inner = std::min(inner, r);
          outer = std::max(outer, r);
        }
      CHECK(near(inner, 1421.0f, 3.0f) && near(outer, 1536.0f, 3.0f));
    }
  }
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
