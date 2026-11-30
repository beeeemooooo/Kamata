// The opening's picture pack over the user's disc (docs/formats/MENU_INTRO.md 2): 13 pictures, their sizes and the sprite sheets' cells. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>

#include "assets/executable_image.h"
#include "assets/file_system.h"
#include "assets/game_files.h"
#include "assets/menu/menu_intro.h"
#include "assets/menu/menu_intro_tables.h"
#include "check.h"
#include "disc_env.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

struct Size {
  std::uint32_t width, height;
};

// The pictures' sizes: the timeline's records name 640 by 448, 768 by 636, 640 by 256 (five times) and 640 by 512; the sheets (3 to 7) are the cells the sprite tables cut.
constexpr Size kPictureSizes[kIntroPictureCount] = {{640, 448}, {768, 636}, {640, 512}, {128, 584}, {228, 336}, {724, 748}, {256, 16}, {296, 420}, {640, 256}, {640, 256}, {640, 256}, {640, 256}, {640, 256}};

bool hasCell(const PackedPicture& picture, std::uint32_t palette, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h) {
  for (const PackedCell& cell : picture.cells)
    if (cell.paletteBlock == palette && cell.x == x && cell.y == y && cell.width == w && cell.height == h) return true;
  return false;
}

}  // namespace

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("KAMATA_SKIP: no disc\n");
    return 77;
  }
  auto game = GameFiles::open(std::filesystem::path(disc));
  if (!game.ok()) {
    std::printf("FAIL: %s\n", game.error.c_str());
    return 1;
  }
  const auto begin = std::chrono::steady_clock::now();
  auto pictures = readIntroPictures(*game.value);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
  CHECK(pictures.ok());
  if (!pictures.ok()) {
    std::printf("FAIL: %s\n", pictures.error.c_str());
    return 1;
  }
  std::size_t bytes = 0;
  for (std::uint32_t i = 0; i < kIntroPictureCount; ++i) {
    const PackedPicture& picture = pictures.value.pictures[i];
    bytes += picture.sheet.rgba.size();
    CHECK(picture.sheet.width == kPictureSizes[i].width && picture.sheet.height == kPictureSizes[i].height);
    if (picture.sheet.width != kPictureSizes[i].width || picture.sheet.height != kPictureSizes[i].height)
      std::printf("picture %u is %u by %u, expected %u by %u\n", i, picture.sheet.width, picture.sheet.height, kPictureSizes[i].width, kPictureSizes[i].height);
    CHECK(picture.sheet.rgba.size() == std::size_t{picture.sheet.width} * picture.sheet.height * 4);
    CHECK(!picture.cells.empty());
  }
  // The plate is the first cell of picture 7 (palette block 0x1ED0, 296 by 56 at (0, 364)); the sheet of 4 and 7 carry the bodies' cells.
  CHECK(hasCell(pictures.value.pictures[7], 0x1ED0, 0, 364, 296, 56));
  CHECK(pictures.value.pictures[3].cells.size() == 32);
  // The bodies' tables: every record's texture word names a cell that holds its window (the reader refuses otherwise), and the sheets are the ones the bodies draw from.
  auto exe = readWholeFile(game.value->files(), game.value->release().bootExecutable);
  CHECK(exe.ok());
  if (exe.ok()) {
    auto image = ExecutableImage::parse(std::move(exe.value));
    CHECK(image.ok());
    if (image.ok()) {
      auto tables = readIntroTables(image.value, game.value->release(), pictures.value);
      CHECK(tables.ok());
      if (tables.ok()) {
        const IntroTables& t = tables.value;
        CHECK(t.grow[0].grow.picture == 3 && t.grow[17].settled.picture == 3);
        CHECK(t.pairs[0].sprite.picture == 4 && t.pairs[7].sprite.picture == 4);
        CHECK(t.labels[0].sprite.picture == 4 && t.panels[0].sprite.picture == 5 && t.corner.sprite.picture == 5);
        CHECK(t.closing.picture == 6 && t.plate.picture == 7);
        CHECK(std::fabs(t.growStep - 1.0f / 15.0f) < 1e-6f && std::fabs(t.colourStep - 1.0f / 120.0f) < 1e-6f);
        CHECK(t.travelFrom[0] == 4256 && t.travelTo[3] == 7520);
        CHECK(t.panels[0].width == 7296 && t.panels[1].y == 720);
      } else {
        std::printf("FAIL: %s\n", tables.error.c_str());
      }
    }
  }
  std::printf("assets_menu_intro_disc: %zu bytes of pictures, read in %.1f ms\n", bytes, ms);
  if (g_failures != 0) {
    std::printf("assets_menu_intro_disc: %d failures\n", g_failures);
    return 1;
  }
  return 0;
}
