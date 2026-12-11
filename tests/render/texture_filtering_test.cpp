// The player's texture filtering (src/render/frontend/texture_filtering.h), disc-free, no device: the one mip pass (single and short chains to one texel, the game's levels kept, idempotent, a placeholder left alone,
// an alpha-tested cut-out's coverage kept in the levels it adds), the material flag decision (plain wraps in, region wraps out, point-filtered in, the level count in `maxMipLevel`), the hash drift rule (a flag that is not
// set changes nothing) and that the ray-tracing decision does not make any of it.
#include <cstdio>

#include "check.h"
#include "render/frontend/material.h"
#include "render/frontend/rt_frame.h"
#include "render/frontend/texture_filtering.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

SceneTextureLevel level(std::uint32_t w, std::uint32_t h, std::uint32_t texel) {
  SceneTextureLevel l;
  l.width = w;
  l.height = h;
  l.texels.assign(std::size_t{w} * h, texel);
  return l;
}

std::size_t levelCount(const Scene& scene) {
  std::size_t n = 0;
  for (const SceneTexture& t : scene.textures) n += t.levels.size();
  return n;
}

Material textured(std::uint32_t texture, Wrap u = Wrap::Repeat, Wrap v = Wrap::Repeat) {
  Material m;
  m.texture = TextureId{texture};
  m.wrapU = u;
  m.wrapV = v;
  return m;
}

// The game's cut-out test: alpha over 0x40 (half), as the course's surfaces under `kRaceTest`.
Material cutOut(std::uint32_t texture) {
  Material m = textured(texture);
  m.state.output.alphaTest = {true, Compare::Greater, 0x40, AlphaFail::ColourOnly};
  m.state.shade.textureAlpha = true;
  return m;
}

std::size_t passing(const SceneTextureLevel& l) {
  std::size_t n = 0;
  for (const std::uint32_t t : l.texels) n += static_cast<std::uint32_t>(static_cast<float>(t >> 24) / 255.0f * 128.0f + 0.5f) > 0x40 ? 1 : 0;
  return n;
}

// A fence: 16 x 16 texels, one opaque column in eight (a thin picket), the rest clear.
SceneTexture fence() {
  SceneTexture t;
  SceneTextureLevel l = level(16, 16, 0x00000000u);
  for (std::uint32_t y = 0; y < 16; ++y) {
    for (std::uint32_t x = 0; x < 16; x += 8) l.texels[std::size_t{y} * 16 + x] = 0xFF2080C0u;
  }
  t.levels.push_back(std::move(l));
  return t;
}

void testMipPass() {
  Scene scene;
  SceneTexture single, shortChain, whole, placeholder, noSize;
  single.levels.push_back(level(8, 4, 0xFF804020u));
  shortChain.levels.push_back(level(8, 8, 0xFF111111u));
  shortChain.levels.push_back(level(4, 4, 0xFF222222u));   // the game's own second level: not the box filter of the first
  whole.levels.push_back(level(2, 2, 0xFF333333u));
  whole.levels.push_back(level(1, 1, 0xFF444444u));
  placeholder.levels.push_back({4, 4, {0xFFFFFFFFu}});     // a level whose texels are not width x height
  noSize.levels.push_back({0, 0, {0u}});                   // the cinematic's placeholder
  scene.textures = {single, shortChain, whole, placeholder, noSize};
  // 8 x 4 (one level) gets 4 x 2, 2 x 1, 1 x 1; 8 x 8 with two levels gets 2 x 2 and 1 x 1; the others none.
  const std::uint64_t expected = (4 * 2 + 2 * 1 + 1 * 1 + 2 * 2 + 1 * 1) * 4;
  CHECK(extendTextureMips(scene) == expected);
  CHECK(scene.textures[0].levels.size() == 4 && scene.textures[0].levels[1].width == 4 && scene.textures[0].levels[1].height == 2 && scene.textures[0].levels[3].width == 1 && scene.textures[0].levels[3].height == 1);
  CHECK(scene.textures[0].levels[3].texels[0] == 0xFF804020u);   // a flat picture stays flat down the chain
  CHECK(scene.textures[1].levels.size() == 4 && scene.textures[1].levels[0].texels[0] == 0xFF111111u && scene.textures[1].levels[1].texels[0] == 0xFF222222u);   // the authored levels are kept as they are
  CHECK(scene.textures[1].levels[2].width == 2 && scene.textures[1].levels[2].texels[0] == 0xFF222222u && scene.textures[1].levels[3].width == 1);   // and the chain goes on from the last one
  CHECK(scene.textures[2].levels.size() == 2 && scene.textures[3].levels.size() == 1 && scene.textures[4].levels.size() == 1);   // a full chain and the two placeholders are left alone
  // Idempotent: nothing more to add, nothing changed.
  const std::size_t levels = levelCount(scene);
  const std::uint32_t texel = scene.textures[0].levels[2].texels[0];
  CHECK(extendTextureMips(scene) == 0 && levelCount(scene) == levels && scene.textures[0].levels[2].texels[0] == texel);
}

// The colour is weighted by the alpha (a hidden colour does not darken the edge), the alpha is plain: the pass of the reflections' first test, kept.
void testBoxFilter() {
  Scene scene;
  SceneTexture t;
  SceneTextureLevel l;
  l.width = 2;
  l.height = 1;
  l.texels = {0xFF0000FFu, 0x00000000u};
  t.levels.push_back(l);
  scene.textures = {t};
  CHECK(extendTextureMips(scene) == 4);
  CHECK(scene.textures[0].levels.size() == 2 && scene.textures[0].levels[1].texels[0] == (0x80000000u | 0x000000FFu));
}

// A cut-out keeps its coverage in the levels the pass adds; without a cut-out test the alpha is the plain box filter's.
void testCoverage() {
  Scene plain, cut;
  plain.textures = {fence()};
  plain.materials = {textured(0)};
  cut.textures = {fence()};
  cut.materials = {cutOut(0)};
  extendTextureMips(plain);
  extendTextureMips(cut);
  const SceneTexture& p = plain.textures[0];
  const SceneTexture& c = cut.textures[0];
  CHECK(p.levels.size() == 5 && c.levels.size() == 5);
  // The picket is a quarter of the picture's width at level 1 (two of eight columns opaque): averaged, half covered texels are 128 (64 of 128 in the game's units, and the test is for more): below the test, so the plain pass loses the fence.
  CHECK(passing(p.levels[0]) == 32);
  CHECK(passing(p.levels[1]) == 0);
  // The finest level passes 32 of 256 texels (an eighth); each added level keeps that fraction, rounded up.
  std::size_t kept = 0;
  for (std::size_t l = 1; l < c.levels.size(); ++l) {
    const std::size_t texels = c.levels[l].texels.size();
    const std::size_t want = (32 * texels + 255) / 256;
    kept += passing(c.levels[l]) >= want ? 1 : 0;
    std::uint32_t top = 0;
    for (const std::uint32_t t : c.levels[l].texels) top = std::max(top, t >> 24);
    CHECK(top <= 0xFF);   // (held at the finest level's largest alpha)
  }
  CHECK(kept == c.levels.size() - 1);
  CHECK(c.levels[0].texels == p.levels[0].texels);   // the finest level is never changed
  for (std::size_t l = 1; l < c.levels.size(); ++l) CHECK((c.levels[l].texels[0] & 0x00FFFFFFu) == (p.levels[l].texels[0] & 0x00FFFFFFu));   // only the alpha is scaled
  // A material that blends with no test, or a test the cut-out rule does not name, leaves the alpha plain.
  Scene blended;
  blended.textures = {fence()};
  Material m = textured(0);
  m.state.output.alphaTest = {true, Compare::Less, 0x40, AlphaFail::Keep};
  m.state.shade.textureAlpha = true;
  blended.materials = {m};
  extendTextureMips(blended);
  CHECK(blended.textures[0].levels[1].texels == p.levels[1].texels);
}

void testFlags() {
  Scene scene;
  SceneTexture a, b;
  a.levels.push_back(level(8, 8, 0xFFFFFFFFu));
  b.levels.push_back(level(4, 4, 0xFFFFFFFFu));
  scene.textures = {a, b};
  Material repeat = textured(0), clamp = textured(0, Wrap::Clamp, Wrap::Clamp), mixed = textured(1, Wrap::Repeat, Wrap::Clamp), region = textured(1, Wrap::RegionClamp, Wrap::Repeat), regionV = textured(1, Wrap::Repeat, Wrap::RegionRepeat);
  Material point = textured(1);
  point.magnify = Filter::Nearest;
  point.minify = Filter::Nearest;
  Material mipped = textured(0);
  mipped.mipmapped = true;
  mipped.maxMipLevel = 1;
  mipped.lodBias = 1.5f;
  Material flat;   // no texture
  Material orphan = textured(7);   // names a texture the scene lacks: not touched
  scene.materials = {repeat, clamp, mixed, region, regionV, point, mipped, flat, orphan, cutOut(0)};
  const TextureFilteringStats stats = prepareTextureFiltering(scene);
  CHECK(stats.textured == 9 && stats.anisotropic == 6 && stats.regionWraps == 2 && stats.pointFiltered == 1 && stats.mipmapped == 1 && stats.alphaTested == 1);
  CHECK(stats.mipBytes == (21 + 5) * 4);   // 8 x 8 gets 4 x 4, 2 x 2 and 1 x 1; 4 x 4 gets 2 x 2 and 1 x 1
  for (std::size_t i : {0u, 1u, 2u, 5u, 6u, 9u}) CHECK(scene.materials[i].aniso);
  CHECK(!scene.materials[3].aniso && !scene.materials[4].aniso && !scene.materials[7].aniso && !scene.materials[8].aniso);   // region wraps, no texture, no such texture
  CHECK(scene.materials[0].maxMipLevel == 3 && scene.materials[5].maxMipLevel == 2);   // the last level of the texture's chain as it is now (8 x 8: four levels; 4 x 4: three)
  CHECK(scene.materials[6].maxMipLevel == 3 && scene.materials[6].mipmapped && scene.materials[6].lodBias == 1.5f);   // the game's own fields are left (the shader ignores them for a flagged material)
  // Idempotent.
  const std::vector<Material> before = scene.materials;
  const TextureFilteringStats again = prepareTextureFiltering(scene);
  CHECK(again.mipBytes == 0 && again.anisotropic == stats.anisotropic && scene.materials == before);
}

// A flag that is not set is not in the hash: every pinned scene hash is what it was. Set, it is.
void testHash() {
  Material m = textured(3);
  const std::uint64_t base = hashMaterial(m);
  m.aniso = true;
  CHECK(hashMaterial(m) != base);
  m.aniso = false;
  CHECK(hashMaterial(m) == base);
}

// Texture filtering is the frame builder's own step, not the ray-tracing decision's: `chooseRayTracing` leaves the scene alone whatever `Settings::textureFiltering` says (it makes only the reflections' levels), and the
// pass the builder runs first leaves nothing for the reflections' pass to add.
void testNotTheRayTracingDecisions() {
  Scene scene;
  SceneTexture t;
  t.levels.push_back(level(4, 4, 0xFFFFFFFFu));
  scene.textures = {t};
  scene.materials = {textured(0)};
  Settings on;
  on.textureFiltering = true;
  const RtChoice choice = chooseRayTracing(on, scene, true);
  CHECK(choice.mipBytes == 0 && !choice.options.enabled && scene.textures[0].levels.size() == 1 && !scene.materials[0].aniso);
  const TextureFilteringStats stats = prepareTextureFiltering(scene);
  CHECK(stats.anisotropic == 1 && stats.mipBytes == (2 * 2 + 1) * 4 && scene.textures[0].levels.size() == 3 && scene.materials[0].aniso && scene.materials[0].maxMipLevel == 2);
  CHECK(extendTextureMips(scene) == 0);   // (what the reflections' pass would add)
}

// A menus' scene keeps the game's look for its floor tiles, the platform's glow and the turntable sweep (nearest by the game), and filters its cars and models like a race's materials.
void testMenuFloorKeepsTheGame() {
  Scene scene;
  SceneTexture t;
  t.levels.push_back(level(4, 4, 0xFFFFFFFFu));
  scene.textures = {t, t, t, t};
  scene.materials = {textured(0), textured(1), textured(2), textured(3)};   // a model part, the floor, the platform, the sweep
  scene.menus.floor.present = true;
  scene.menus.floor.material = MaterialId{1};
  scene.menus.floor.hasPlatform = true;
  scene.menus.floor.platform = MaterialId{2};
  scene.menus.sweep.present = true;
  scene.menus.sweep.material = MaterialId{3};
  const TextureFilteringStats stats = prepareTextureFiltering(scene);
  CHECK(stats.anisotropic == 1 && scene.materials[0].aniso && !scene.materials[1].aniso && !scene.materials[2].aniso && !scene.materials[3].aniso);
}

}  // namespace

int main() {
  testMipPass();
  testBoxFilter();
  testCoverage();
  testFlags();
  testHash();
  testNotTheRayTracingDecisions();
  testMenuFloorKeepsTheGame();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
