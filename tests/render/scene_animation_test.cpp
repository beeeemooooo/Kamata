// The animated props' textures in the scene (render/frontend/scene_animation.h, D65): the triangles that read a patch are split off their mesh item, in draw order, into items of an animated base material;
// each variant picture is the base texture's texels with a chain's runs over them, cut to the box those triangles read (not the page); a chain that leaves the picture as it is is the base itself; a triangle that
// reads both patches, a glare that reads one, and a variant with a translucent texel its base has none of are refused. Over a made-up 64 x 32 texture whose palette makes each texel's index its own colour.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/texture/texture_rect.h"
#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/scene_animation.h"
#include "sim/animated_props.h"

using namespace kamata::render;
namespace assets = kamata::assets;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
      ++g_failures;                                                    \
    }                                                                  \
  } while (0)

// The sim's choice ranges are the scene's variants (the sim and the scene do not include each other).
static_assert(kamata::sim::kAnimatedSmallFrames == static_cast<std::int32_t>(variantCount(AnimatedPatch::Small)) && kamata::sim::kAnimatedBigPictures == static_cast<std::int32_t>(variantCount(AnimatedPatch::Big)));

constexpr std::uint32_t kWidth = 64, kHeight = 32, kSmallRow = 4, kBigRow = 20;

assets::geometry::TextureKey theKey() {
  assets::geometry::TextureKey key;
  key.base = 0x2000;
  key.bufferWidth = 2;
  key.format = assets::geometry::TexelFormat::Indexed4;
  key.widthLog2 = 6;
  key.heightLog2 = 5;
  return key;
}

assets::CourseTexture baseTexture() {
  assets::CpuTexture level;
  level.width = kWidth;
  level.height = kHeight;
  level.indexed = true;
  level.indices.assign(std::size_t{kWidth} * kHeight, 1);
  for (std::uint32_t i = 0; i < 256; ++i) level.palette[i] = 0x80000000u | i;   // opaque: the expanded texel is 0xFF000000 | index
  assets::CourseTexture texture;
  texture.levels.push_back(std::move(level));
  return texture;
}

assets::IndexRun strip(std::uint32_t row, std::uint8_t value) {
  assets::IndexRun run;
  run.offset = row * kWidth;
  run.indices.assign(32, value);
  return run;
}

// The small patch's chain c puts index c on row 4 (and chain 8 leaves the page as it is: no run), the big patch's chain c puts 100 + c on row 20.
assets::CourseTextureVariants variantsOfStrips() {
  assets::CourseTextureVariants variants;
  assets::CourseTextureVariants::Page page;
  page.page = theKey();
  for (std::uint32_t group = 0; group < 2; ++group) page.patches[group].resize(assets::kPropGroupChains[group] - 1);
  for (std::uint32_t c = 1; c < assets::kPropSmallChains - 1; ++c) page.patches[0][c - 1].runs.push_back(strip(kSmallRow, static_cast<std::uint8_t>(c)));
  for (std::uint32_t c = 1; c < assets::kPropBigChains; ++c) page.patches[1][c - 1].runs.push_back(strip(kBigRow, static_cast<std::uint8_t>(100 + c)));
  variants.pages.push_back(std::move(page));
  return variants;
}

// A quad over the texels [0, 32) x [row0, row1) of the texture, appended to mesh 0; its first index.
std::uint32_t quad(Scene& scene, std::uint32_t row0, std::uint32_t row1) {
  SceneMesh& mesh = scene.meshes[0];
  const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
  const float us[4] = {0.0f, 0.5f, 0.0f, 0.5f}, vs[4] = {float(row0) / kHeight, float(row0) / kHeight, float(row1) / kHeight, float(row1) / kHeight};
  for (int i = 0; i < 4; ++i) {
    SceneVertex vertex;
    vertex.uv[0] = us[i];
    vertex.uv[1] = vs[i];
    mesh.vertices.push_back(vertex);
  }
  const auto first = static_cast<std::uint32_t>(mesh.indices.size());
  for (const std::uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) mesh.indices.push_back(base + k);
  return first;
}

struct Fixture {
  assets::CourseTextures textures;
  Scene scene;
  std::vector<bool> translucent = {false};
  TextureCropStats stats;
  Fixture() {
    textures.add(theKey(), baseTexture());
    scene.textures.push_back(detail::toSceneTexture(assets::expandTexture(baseTexture())));
    scene.meshes.emplace_back();
    Material m;
    m.texture = TextureId{0};
    m.wrapU = m.wrapV = Wrap::Clamp;
    scene.materials.push_back(m);
  }
  // One item over the quads of the rows given, in that order, in course block 0 pass 0.
  void item(std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> rows) {
    if (scene.courseBlocks.empty()) scene.courseBlocks.emplace_back();
    MeshItem item;
    item.material = MaterialId{0};
    bool first = true;
    for (const auto& [row0, row1] : rows) {
      const std::uint32_t at = quad(scene, row0, row1);
      if (first) item.firstIndex = at;
      first = false;
      item.indexCount += 6;
    }
    scene.courseBlocks[0][0].mesh = MeshId{0};
    scene.courseBlocks[0][0].items.push_back(item);
  }
  // The texel (x, y) of the first level of the page, as the scene's texture `id` holds it (cut or whole).
  std::uint32_t texel(TextureId id, std::uint32_t x, std::uint32_t y) const {
    const SceneTexture& texture = scene.textures[static_cast<std::size_t>(id)];
    const std::uint32_t ox = texture.crop.cropped() ? texture.crop.x : 0, oy = texture.crop.cropped() ? texture.crop.y : 0;
    return texture.levels[0].texels[std::size_t{y - oy} * texture.levels[0].width + (x - ox)];
  }
  TextureId textureOf(MaterialId id) const { return scene.materials[static_cast<std::size_t>(id)].texture; }
};

void testSplitAndVariants() {
  Fixture f;
  f.item({{kSmallRow, kSmallRow + 2}, {28, 31}, {kBigRow, kBigRow + 4}});   // the icon's quad, a quad no patch reaches, the board's quad: one item of the mesh
  const assets::CourseTextureVariants variants = variantsOfStrips();
  CHECK(addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok());

  // The item is three, in the same order; the middle keeps its material, the others have an animated base of their own.
  const std::vector<MeshItem>& items = f.scene.courseBlocks[0][0].items;
  CHECK(items.size() == 3 && items[0].indexCount == 6 && items[1].indexCount == 6 && items[2].indexCount == 6);
  CHECK(items[0].firstIndex + 6 == items[1].firstIndex && items[1].firstIndex + 6 == items[2].firstIndex);
  CHECK(items[1].material == MaterialId{0} && items[0].material != MaterialId{0} && items[2].material != MaterialId{0});
  CHECK(f.scene.animation.materials.size() == 2 && f.scene.animation.variants.size() == 8 + 14);
  const MaterialId icon = items[0].material, board = items[2].material;
  const std::uint32_t opaque = 0xFF000000u;

  // The icon's frames: frame c puts index c on row 4; frame 8 leaves the page as it is, so it is the animated base itself (no material of its own); the default is the base.
  CHECK(f.scene.animation.choose(icon, 0, 14) == icon);
  for (std::int32_t c = 1; c <= 7; ++c) {
    const MaterialId chosen = f.scene.animation.choose(icon, c, 9);   // the board's picture does not matter to it
    CHECK(chosen != icon && f.texel(f.textureOf(chosen), 0, kSmallRow) == (opaque | static_cast<std::uint32_t>(c)));
  }
  CHECK(f.scene.animation.choose(icon, 8, 0) == icon);
  // The board's pictures: every track's, cut to the rows its triangles read (a few rows of the page, not all 32).
  for (std::int32_t b = 1; b <= 14; ++b) {
    const MaterialId chosen = f.scene.animation.choose(board, 5, b);
    CHECK(chosen != board && f.texel(f.textureOf(chosen), 0, kBigRow) == (opaque | (100u + static_cast<std::uint32_t>(b))));
    const SceneTexture& texture = f.scene.textures[static_cast<std::size_t>(f.textureOf(chosen))];
    CHECK(texture.crop.cropped() && texture.levels[0].height < kHeight);
  }
  // A material that is no animated base, and the middle item's, are drawn as they are.
  CHECK(f.scene.animation.choose(MaterialId{0}, 3, 4) == MaterialId{0} && f.scene.animation.choose(items[1].material, 3, 4) == items[1].material);
  CHECK(f.stats.variantTextures == 7 + 14 && f.stats.variantBytes > 0);

  // The draw of a frame takes the chosen material.
  kamata::view::PropFacts props;
  props.smallFrame = 4;
  MeshItem item = items[0];
  CHECK(detail::animatedItem(f.scene, props, item).material == f.scene.animation.choose(icon, 4, 0));
  Scene plain;
  CHECK(detail::animatedItem(plain, props, item).material == item.material);

  // The ranges the game has: 0 to 8 and 0 to 14.
  CHECK(SceneAnimation::inRange(0, 0) && SceneAnimation::inRange(8, 14) && !SceneAnimation::inRange(9, 0) && !SceneAnimation::inRange(0, 15) && !SceneAnimation::inRange(-1, 0) && !SceneAnimation::inRange(0, -1));
  CHECK(variantCount(AnimatedPatch::Small) + 1 == assets::kPropSmallChains && variantCount(AnimatedPatch::Big) + 1 == assets::kPropBigChains);

  // The hash sees the animation; a scene without it hashes as before.
  Scene again = plain;
  CHECK(hashScene(plain) == hashScene(again) && hashScene(f.scene) != hashScene(plain));
}

void testRefusals() {
  const assets::CourseTextureVariants variants = variantsOfStrips();
  {   // a triangle that reads both patches
    Fixture f;
    f.item({{kSmallRow, kBigRow + 4}});
    const auto done = addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats);
    CHECK(!done.ok());
  }
  {   // a glare that reads a patch is not animated, so it is refused
    Fixture f;
    f.item({{28, 31}});
    SceneBlockLamps lamps;
    SceneGlare glare;
    glare.material = MaterialId{0};
    glare.uv[0][0] = 0.0f;
    glare.uv[1][0] = 0.5f;
    glare.uv[0][1] = float(kBigRow) / kHeight;
    glare.uv[1][1] = float(kBigRow + 2) / kHeight;
    lamps.glares.push_back(glare);
    f.scene.courseLamps.push_back(lamps);
    CHECK(!addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok());
  }
  {   // a variant with a translucent texel (game alpha 0x40) its base has none of: refused, and allowed when the base was translucent
    assets::CourseTextureVariants translucentChain = variantsOfStrips();
    translucentChain.pages[0].patches[0][4].runs[0] = strip(kSmallRow, 200);
    assets::CourseTexture base = baseTexture();
    base.levels[0].palette[200] = 0x40000000u | 200u;
    Fixture f;
    f.textures.add(theKey(), base);
    f.item({{kSmallRow, kSmallRow + 2}});
    CHECK(!addAnimatedVariants(f.scene, f.textures, translucentChain, f.translucent, f.stats).ok());
    Fixture g;
    g.textures.add(theKey(), base);
    g.item({{kSmallRow, kSmallRow + 2}});
    g.translucent = {true};
    CHECK(addAnimatedVariants(g.scene, g.textures, translucentChain, g.translucent, g.stats).ok());
  }
  {   // no variants, no change
    Fixture f;
    f.item({{kSmallRow, kSmallRow + 2}});
    CHECK(addAnimatedVariants(f.scene, f.textures, assets::CourseTextureVariants{}, f.translucent, f.stats).ok() && f.scene.animation.empty() && f.scene.courseBlocks[0][0].items.size() == 1 && f.scene.materials.size() == 1);
  }
}

// An item over the small patch's quad (the icon's rows), appended to `draws` (mesh 0).
void patchItemIn(Fixture& f, MeshDraws& draws, bool glass = false) {
  MeshItem item;
  item.material = MaterialId{0};
  item.firstIndex = quad(f.scene, kSmallRow, kSmallRow + 2);
  item.indexCount = 6;
  item.glass = glass;
  draws.mesh = MeshId{0};
  draws.items.push_back(item);
}

// S5: every sampler `planTextureCrops` lists that names a course texture is either animated (the course's blocks and both passes, the sky, the props) or refused (the cars' parts, environment passes and shadows, the
// scenery's parts and environment passes, the menus' models, a window glass's redraw, the glares and the strips): none is left showing the default all race.
void testEverySamplerIsHandled() {
  const assets::CourseTextureVariants variants = variantsOfStrips();
  const auto animated = [&](const char* what, auto place) {
    Fixture f;
    f.scene.courseBlocks.emplace_back();   // (block 0: the fixture's own items go in its pass 0)
    patchItemIn(f, place(f.scene));
    const auto done = addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats);
    if (!done.ok()) std::printf("%s: %s\n", what, done.error.c_str());
    CHECK(done.ok() && !f.scene.animation.empty());
    CHECK(f.scene.animation.materials.size() == 1 && f.scene.animation.choose(MaterialId{0}, 0, 0) == MaterialId{0});
    CHECK(f.scene.animation.choose(f.scene.animation.materials[0].base, 1, 0) != f.scene.animation.materials[0].base);
  };
  animated("course pass 0", [](Scene& s) -> MeshDraws& { return s.courseBlocks[0][0]; });
  animated("course pass 1", [](Scene& s) -> MeshDraws& { return s.courseBlocks[0][1]; });
  animated("sky", [](Scene& s) -> MeshDraws& { return s.sky.emplace_back(); });
  animated("props", [](Scene& s) -> MeshDraws& { return s.props.parts.emplace_back(); });

  const auto refused = [&](const char* what, auto place) {
    Fixture f;
    f.scene.courseBlocks.emplace_back();
    patchItemIn(f, place(f.scene));
    const auto done = addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats);
    if (done.ok()) std::printf("%s: not refused\n", what);
    CHECK(!done.ok());
  };
  refused("car part draws", [](Scene& s) -> MeshDraws& { return s.cars.emplace_back().levels[0].emplace_back().draws; });
  refused("car part environment", [](Scene& s) -> MeshDraws& { return s.cars.emplace_back().levels[0].emplace_back().environment; });
  refused("car part, second level", [](Scene& s) -> MeshDraws& { return s.cars.emplace_back().levels[1].emplace_back().draws; });
  refused("car shadow", [](Scene& s) -> MeshDraws& { return s.cars.emplace_back().shadow; });
  refused("scenery draws", [](Scene& s) -> MeshDraws& {
    s.scenery.types.emplace_back().parts.emplace_back();
    return s.scenery.types.back().parts.back().draws;
  });
  refused("scenery environment", [](Scene& s) -> MeshDraws& {
    s.scenery.types.emplace_back().parts.emplace_back();
    return s.scenery.types.back().parts.back().environment;
  });
  refused("menus' model draws", [](Scene& s) -> MeshDraws& { return s.menus.models.emplace_back().parts.emplace_back().draws; });
  refused("menus' model environment", [](Scene& s) -> MeshDraws& { return s.menus.models.emplace_back().parts.emplace_back().environment; });
  {   // a window glass's redraw item reads a patch: its coordinates are shifted at run time, so it cannot be animated
    Fixture f;
    f.scene.courseBlocks.emplace_back();
    patchItemIn(f, f.scene.courseBlocks[0][0], /*glass=*/true);
    CHECK(!addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok());
  }
  {   // a blinking strip that reads a patch
    Fixture f;
    f.item({{28, 31}});
    SceneBlockLamps lamps;
    SceneBlinkStrips strips;
    strips.material = MaterialId{0};
    for (int i = 0; i < 3; ++i) {
      SceneVertex vertex;
      vertex.uv[0] = i == 1 ? 0.5f : 0.0f;
      vertex.uv[1] = float(kBigRow + (i == 2 ? 2 : 0)) / kHeight;
      strips.vertices.push_back(vertex);
      strips.indices.push_back(static_cast<std::uint32_t>(i));
    }
    lamps.strips.push_back(strips);
    f.scene.courseLamps.push_back(lamps);
    CHECK(!addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok());
  }
}

// S8: two materials that name the same texture (they differ in their state, not their picture) share the pictures made for it: one scene texture a variant, not one a material.
void testSharedTexturePictures() {
  const assets::CourseTextureVariants variants = variantsOfStrips();
  Fixture f;
  Material second = f.scene.materials[0];
  second.wrapU = Wrap::Repeat;   // another state of the same texture
  f.scene.materials.push_back(second);
  f.item({{kSmallRow, kSmallRow + 2}});
  f.scene.courseBlocks.emplace_back();
  MeshItem other;
  other.material = MaterialId{1};
  other.firstIndex = quad(f.scene, kSmallRow, kSmallRow + 2);
  other.indexCount = 6;
  f.scene.courseBlocks[1][0].mesh = MeshId{0};
  f.scene.courseBlocks[1][0].items.push_back(other);
  const std::size_t before = f.scene.textures.size();
  CHECK(addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok());
  CHECK(f.scene.animation.materials.size() == 2);
  const MaterialId a = f.scene.animation.materials[0].base, b = f.scene.animation.materials[1].base;
  CHECK(a != b);
  for (std::int32_t chain = 1; chain < kamata::sim::kAnimatedSmallFrames; ++chain) {
    const MaterialId va = f.scene.animation.choose(a, chain, 0), vb = f.scene.animation.choose(b, chain, 0);
    if (va != a) CHECK(va != vb && f.textureOf(va) == f.textureOf(vb));   // two materials, one picture
  }
  // The small patch's chains that change the page (the eight with a run) are eight pictures, not sixteen.
  CHECK(f.scene.textures.size() - before <= static_cast<std::size_t>(kamata::sim::kAnimatedSmallFrames));
}

// S6: a material that repeats on an axis keeps the axis whole where the repeat would cross its edge; the same triangles under a clamp are cut to a few rows. The patch's strip is on row 0, so its box with the
// border reaches the edge the repeat would cross.
void testRepeatKeepsTheAxis() {
  assets::CourseTextureVariants variants;
  assets::CourseTextureVariants::Page page;
  page.page = theKey();
  for (std::uint32_t group = 0; group < 2; ++group) page.patches[group].resize(assets::kPropGroupChains[group] - 1);
  for (std::uint32_t c = 1; c < assets::kPropSmallChains - 1; ++c) page.patches[0][c - 1].runs.push_back(strip(0, static_cast<std::uint8_t>(c)));
  for (std::uint32_t c = 1; c < assets::kPropBigChains; ++c) page.patches[1][c - 1].runs.push_back(strip(kBigRow, static_cast<std::uint8_t>(100 + c)));
  variants.pages.push_back(std::move(page));
  const auto heightOfFrame1 = [&](Wrap wrap) {
    Fixture f;
    f.scene.materials[0].wrapU = f.scene.materials[0].wrapV = wrap;
    f.item({{0, 1}});
    if (!addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats).ok() || f.scene.animation.materials.empty()) return 0u;
    const MaterialId chosen = f.scene.animation.choose(f.scene.animation.materials[0].base, 1, 0);
    return f.scene.textures[static_cast<std::size_t>(f.textureOf(chosen))].levels[0].height;
  };
  const std::uint32_t clamped = heightOfFrame1(Wrap::Clamp), repeated = heightOfFrame1(Wrap::Repeat);
  CHECK(clamped > 0 && clamped < kHeight);   // a few rows
  CHECK(repeated == kHeight);                // the whole axis
}

// Texture filtering (`CropOptions::wholeRepeatAxes`): a variant read under a repeat that does not cross the edge is cut to a few rows, unless the player's filtering is on, which keeps it whole and counts it.
void testFilteringKeepsRepeatingVariantsWhole() {
  const assets::CourseTextureVariants variants = variantsOfStrips();
  const auto heightOfFrame1 = [&](bool filtering, std::size_t& whole) {
    Fixture f;
    f.scene.materials[0].wrapU = f.scene.materials[0].wrapV = Wrap::Repeat;
    f.item({{kSmallRow, kSmallRow + 2}});
    if (!addAnimatedVariants(f.scene, f.textures, variants, f.translucent, f.stats, CropOptions{filtering}).ok() || f.scene.animation.materials.empty()) return 0u;
    whole = f.stats.keptWhole[static_cast<std::size_t>(KeptWhole::FilteredRepeat)];
    const MaterialId chosen = f.scene.animation.choose(f.scene.animation.materials[0].base, 1, 0);
    return f.scene.textures[static_cast<std::size_t>(f.textureOf(chosen))].levels[0].height;
  };
  std::size_t offWhole = 0, onWhole = 0;
  const std::uint32_t off = heightOfFrame1(false, offWhole), on = heightOfFrame1(true, onWhole);
  CHECK(off > 0 && off < kHeight && offWhole == 0);
  CHECK(on == kHeight && onWhole > 0);
}

}  // namespace

int main() {
  testSplitAndVariants();
  testRefusals();
  testEverySamplerIsHandled();
  testSharedTexturePictures();
  testRepeatKeepsTheAxis();
  testFilteringKeepsRepeatingVariantsWhole();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("scene animation: all checks passed\n");
  return 0;
}
