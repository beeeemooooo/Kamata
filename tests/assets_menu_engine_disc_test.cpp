// The four menu engines' lift over the user's disc (K8 R1 part 4, docs/formats/MENU_ENGINE.md): engines 0, 1, 6 and 11 (R5.ALL entries `menuEngineFirst + n`) lift with their parts, ranges and eight-bit pictures
// in the counts observed on this disc (26 to 40 parts, 822 to 1352 ranges, 17 or 18 pictures), every range finds its picture, and the lift is the same on one thread and on four. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>

#include "assets/game_files.h"
#include "assets/geometry/car_draw_parts.h"
#include "assets/geometry/car_lod_tables.h"
#include "assets/menu_engine.h"
#include "assets/render_assets_build.h"
#include "assets/texture/cpu_texture.h"
#include "check.h"
#include "disc_env.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

struct Counts {
  std::size_t parts, ranges, pictures;
};

std::size_t rangesOf(const RenderMenuModel& engine) {
  std::size_t ranges = 0;
  for (const geometry::CarPart& part : engine.parts) ranges += part.mesh.ranges.size();
  return ranges;
}

constexpr std::uint64_t kCarMapDigest = 0xa65463bed3fc2b79ull, kEngineMapDigest = 0xf62e678f94d63f75ull;   // observed on this disc, 2026-11-21
constexpr std::uint64_t kAwardMapDigest = 0xa6fa7325150c03d8ull;   // entry 748, observed on this disc, 2026-11-21 (playtest 4)

// FNV-1a over a picture's size and texels.
std::uint64_t digestOf(const RenderTexture& picture) {
  std::uint64_t h = 0xcbf29ce484222325ull;
  const auto mix = [&](std::uint32_t word) {
    for (int b = 0; b < 4; ++b) h = (h ^ ((word >> (8 * b)) & 0xFFu)) * 0x100000001b3ull;
  };
  mix(picture.width);
  mix(picture.height);
  for (const std::vector<std::uint32_t>& level : picture.levels) {
    for (const std::uint32_t texel : level) mix(texel);
  }
  return h;
}

// The ranges the environment pass draws again (blocks of types 6 to 9: `0x266E00`'s pass, docs/formats/MENU_ENGINE.md 3).
std::size_t environmentRangesOf(const RenderMenuModel& engine) {
  std::size_t ranges = 0;
  for (const geometry::CarPart& part : engine.parts) {
    for (const geometry::CarRange& range : part.mesh.ranges) ranges += geometry::hasEnvironmentPass(range.blockType) ? 1 : 0;
  }
  return ranges;
}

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
  for (const std::uint32_t n : {0u, 1u, 6u, 11u}) {
    const auto file = game.value->archive().readUnpacked(game.value->release().entries.menuEngineFirst + n);
    CHECK(file.ok());
    if (!file.ok()) continue;
    const auto one = liftMenuEngine(file.value, 1);
    const auto four = liftMenuEngine(file.value, 4);
    CHECK(one.ok() && four.ok());
    if (!one.ok() || !four.ok()) {
      std::printf("engine %u: %s\n", n, (one.ok() ? four.error : one.error).c_str());
      continue;
    }
    const RenderMenuModel& engine = one.value;
    const std::size_t ranges = rangesOf(engine);
    std::printf("engine %u: %zu parts, %zu ranges (%zu with the environment pass), %zu pictures\n", n, engine.parts.size(), ranges, environmentRangesOf(engine), engine.textures.size());
    const Counts want = n == 0 ? Counts{37, 1317, 17} : n == 1 ? Counts{26, 1352, 17} : n == 6 ? Counts{35, 822, 18} : Counts{40, 1154, 18};   // observed on this disc, 2026-11-14
    CHECK(engine.parts.size() == want.parts && ranges == want.ranges && engine.textures.size() == want.pictures);
    CHECK(environmentRangesOf(engine) == ranges);   // every range is a block of types 6 to 9: the whole engine is drawn again in the environment pass (observed on this disc, 2026-11-21)
    if (n == 0) {
      // Engine 0's strengths (`CarPart::reflectionStrength`), part by part: the fixed alphas of the environment runs in the oracle's GS capture of the colour page (pt3-w1-cap2, GS field 2347), in the same order.
      // The other engines' are not pinned: no capture shows them.
      const std::vector<std::uint8_t> want0 = {0x80, 0x80, 0x20, 0x80, 0x80, 0x80, 0x80, 0x40, 0x40, 0x20, 0x80, 0x40, 0x80, 0x40, 0x00, 0x80, 0x40, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
                                               0x80, 0x80, 0x80, 0x00, 0x40, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
      std::vector<std::uint8_t> strengths;
      for (const geometry::CarPart& part : engine.parts) strengths.push_back(part.reflectionStrength);
      CHECK(strengths == want0);
    }
    for (const auto& [key, picture] : engine.textures.all()) {
      CHECK(!picture.levels.empty() && picture.width > 0 && picture.height > 0 && picture.width <= 512 && picture.height <= 512);
      CHECK(picture.levels[0].size() == std::size_t{picture.width} * picture.height);
      const RenderTexture* other = four.value.textures.find(key);
      CHECK(other != nullptr && other->width == picture.width && other->height == picture.height && other->levels == picture.levels);   // the thread count changes nothing
    }
    CHECK(four.value.parts.size() == engine.parts.size() && rangesOf(four.value) == ranges && four.value.textures.size() == engine.textures.size());
  }
  // Playtest 4: the models stored as two entries (a bare part set, then its texture chain; docs/formats/MENU_ENGINE.md 4). The status report's new engine n is 0x24A + 2 n, 0x24B + 2 n; the awards' model n
  // (trophies and medals) 0x280 + 2 n, 0x281 + 2 n.
  const auto liftPair = [&](std::uint32_t first) { return readMenuModel(*game.value, first, 4); };
  // The 22 new engines (0 to 21) lift, and engines 0, 1, 6 and 11 are the car select's same models (the counts above).
  for (std::uint32_t n = 0; n < 22; ++n) {
    const auto engine = liftPair(0x24A + 2 * n);
    CHECK(engine.ok());
    if (!engine.ok()) {
      std::printf("new engine %u: %s\n", n, engine.error.c_str());
      continue;
    }
    CHECK(!engine.value.parts.empty() && rangesOf(engine.value) > 0 && environmentRangesOf(engine.value) == rangesOf(engine.value));
    const auto same = [&](std::size_t parts, std::size_t ranges, std::size_t pictures) { return engine.value.parts.size() == parts && rangesOf(engine.value) == ranges && engine.value.textures.size() == pictures; };
    if (n == 0) CHECK(same(37, 1317, 17));
    if (n == 1) CHECK(same(26, 1352, 17));
    if (n == 6) CHECK(same(35, 822, 18));
    if (n == 11) CHECK(same(40, 1154, 18));
  }
  // The awards 0 to 15 lift (16 on are not the family's models), every range drawn again in the environment pass; the standings' trophies (models 10 to 15) pinned as observed on this disc, 2026-11-21.
  constexpr Counts kTrophies[] = {{6, 227, 3}, {8, 192, 4}, {10, 396, 7}, {6, 229, 4}, {3, 221, 3}, {7, 290, 9}};
  for (std::uint32_t n = 0; n < 16; ++n) {
    const auto award = liftPair(0x280 + 2 * n);
    CHECK(award.ok());
    if (!award.ok()) {
      std::printf("award %u: %s\n", n, award.error.c_str());
      continue;
    }
    std::string strengths;   // each part's environment strength (the fixed alpha its ALPHA 0x68 run adds the map at)
    for (const geometry::CarPart& part : award.value.parts) strengths += " " + std::to_string(part.reflectionStrength);
    std::printf("award %u: %zu parts, %zu ranges, %zu pictures, strengths%s\n", n, award.value.parts.size(), rangesOf(award.value), award.value.textures.size(), strengths.c_str());
    CHECK(rangesOf(award.value) > 0 && environmentRangesOf(award.value) == rangesOf(award.value));
    if (n >= 10) {
      const Counts& want = kTrophies[n - 10];
      CHECK(award.value.parts.size() == want.parts && rangesOf(award.value) == want.ranges && award.value.textures.size() == want.pictures);
    }
  }
  // The menus' two environment maps (docs/formats/MENU_REFLECTION.md): entries 744 and 745 read through the register 0x2003D00621311A80, each 256 x 256 with one level, in the digests of this disc (the cars' map is
  // byte for byte the picture Fukami's capture of the list uploads before the environment run: docs/status/k8/playtest-3-sheen.md).
  {
    RenderAssets maps;
    const core::Status read = addRenderMenuReflection(*game.value, maps);
    CHECK(read.ok());
    if (!read.ok()) std::printf("menu reflection: %s\n", read.error.c_str());
    for (const RenderTexture* picture : {&maps.menuReflection.car, &maps.menuReflection.engine, &maps.menuReflection.award}) {
      CHECK(picture->width == 256 && picture->height == 256 && picture->levels.size() == 1 && picture->levels[0].size() == 256u * 256u);
    }
    if (read.ok()) {
      const std::uint64_t car = digestOf(maps.menuReflection.car), engine = digestOf(maps.menuReflection.engine), award = digestOf(maps.menuReflection.award);
      std::printf("menu reflection maps: car %016llx, engine %016llx, award %016llx\n", static_cast<unsigned long long>(car), static_cast<unsigned long long>(engine), static_cast<unsigned long long>(award));
      CHECK(car == kCarMapDigest && engine == kEngineMapDigest);
      CHECK(award == kAwardMapDigest);
    }
    // The turntable's sweep picture (entry 747 through 0x2003DA0E65321A80, docs/behaviour/menus/status_report.md, "The turntable sweep"): 512 x 512, black, alpha = the palette index (0 to 97, expanded with 0x80 as 255); the oracle's
    // capture of the same upload (pt4-w7-cap, `local/pt4/o3/pic747.py`) gave texel (0, 0) alpha 97, the largest 97 and 90.2 % of the texels above 0x40.
    // The sweep's shell and underbody (`0x2282D0`'s body parts 0 and 1) are level 0's of the executable's level tables.
    const auto lod = geometry::readCarLodTables(game.value->files(), game.value->release());
    CHECK(lod.ok());
    if (lod.ok()) CHECK(lod.value.id(geometry::CarLodRow::Body, 0) == kTurntableSweepShell && lod.value.id(geometry::CarLodRow::Underbody, 0) == kTurntableSweepUnderbody);
    CHECK(maps.turntableSweep.levels.empty());   // the menus' maps alone do not read it: only a set that draws the turntable does
    const core::Status swept = addRenderTurntableSweep(*game.value, maps);
    CHECK(swept.ok());
    if (!swept.ok()) std::printf("turntable sweep: %s\n", swept.error.c_str());
    const RenderTexture& sweep = maps.turntableSweep;
    CHECK(sweep.width == 512 && sweep.height == 512 && sweep.levels.size() == 1 && sweep.levels[0].size() == 512u * 512u);
    if (sweep.levels.size() == 1 && sweep.levels[0].size() == 512u * 512u) {
      const std::uint32_t full = expandGameColour(97u << 24) >> 24, half = expandGameColour(0x40u << 24) >> 24;
      std::size_t above = 0, coloured = 0;
      std::uint32_t largest = 0;
      for (const std::uint32_t texel : sweep.levels[0]) {
        above += (texel >> 24) > half ? 1 : 0;
        coloured += (texel & 0xFFFFFFu) != 0 ? 1 : 0;
        largest = std::max(largest, texel >> 24);
      }
      std::printf("turntable sweep: %zu of %zu texels above 0x40, %zu coloured, largest alpha %u\n", above, sweep.levels[0].size(), coloured, largest);
      CHECK((sweep.levels[0][0] >> 24) == full && largest == full && coloured == 0);
      CHECK(above * 1000 / sweep.levels[0].size() == 902);
    }
  }
  if (g_failures == 0) std::printf("menu engine disc tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
