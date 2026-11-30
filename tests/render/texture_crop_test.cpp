// The texture crop's plan over made-up scenes (render/frontend/texture_crop.h, docs/status/k8/memory.md P1): the rectangle of each texture is the union over every sampler of it, with the border of a
// texel and a half of the chain's last level, its corners aligned to that level and its size a power of two, inside the texture; a texture any sampler of which cannot be bounded is kept whole, and why.
// Every sampler the scene has is walked (the course, the sky, the props, the cars and their shadows, the scenery, the menus' models, the glares and the strips); the reflection maps and the effects'
// materials are kept whole only in a scene that has what reads them.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "render/frontend/texture_crop.h"

using namespace kamata::render;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
      ++g_failures;                                                    \
    }                                                                  \
  } while (0)

// A texture of `size` x `size` with `levels` levels, each texel its own number (level, x, y), so that a crop's texels can be told apart.
SceneTexture texture(std::uint32_t size, std::uint32_t levels) {
  SceneTexture t;
  for (std::uint32_t l = 0; l < levels; ++l) {
    SceneTextureLevel level;
    level.width = level.height = std::max(1u, size >> l);
    for (std::uint32_t y = 0; y < level.height; ++y) {
      for (std::uint32_t x = 0; x < level.width; ++x) level.texels.push_back((l << 24) | (y << 12) | x);
    }
    t.levels.push_back(std::move(level));
  }
  return t;
}

Material material(std::uint32_t texture, Wrap u = Wrap::Clamp, Wrap v = Wrap::Clamp) {
  Material m;
  m.texture = TextureId{texture};
  m.wrapU = u;
  m.wrapV = v;
  return m;
}

// A quad with the corners' coordinates (u0, v0) and (u1, v1), drawn with `materialId`, appended to mesh `meshId` (made when missing); its draws.
MeshDraws quadDraws(Scene& scene, std::uint32_t meshId, float u0, float v0, float u1, float v1, std::uint32_t materialId, bool glass = false) {
  while (scene.meshes.size() <= meshId) scene.meshes.emplace_back();
  SceneMesh& mesh = scene.meshes[meshId];
  const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
  const float us[4] = {u0, u1, u0, u1}, vs[4] = {v0, v0, v1, v1};
  for (int i = 0; i < 4; ++i) {
    SceneVertex vertex;
    vertex.uv[0] = us[i];
    vertex.uv[1] = vs[i];
    mesh.vertices.push_back(vertex);
  }
  const auto first = static_cast<std::uint32_t>(mesh.indices.size());
  for (const std::uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) mesh.indices.push_back(base + k);
  MeshItem item;
  item.firstIndex = first;
  item.indexCount = 6;
  item.material = MaterialId{materialId};
  item.glass = glass;
  return MeshDraws{MeshId{meshId}, {item}};
}

// The same quad as an item of the course's first block (mesh 0).
void quad(Scene& scene, float u0, float v0, float u1, float v1, std::uint32_t materialId, bool glass = false) {
  if (scene.courseBlocks.empty()) scene.courseBlocks.push_back({MeshDraws{MeshId{0}, {}}, MeshDraws{MeshId{0}, {}}});
  const MeshDraws draws = quadDraws(scene, 0, u0, v0, u1, v1, materialId, glass);
  scene.courseBlocks[0][0].items.push_back(draws.items[0]);
}

// The effects' materials of a scene with cars on an untextured material of their own, as the scene's builder makes them (their ids are 0 by default).
void untexturedEffects(Scene& scene) {
  const MaterialId none{static_cast<std::uint32_t>(scene.materials.size())};
  scene.materials.emplace_back();
  scene.smoke = {none, none, none};
  scene.trails.material = scene.sparks.material = none;
}

bool aligned(const CropRect& r, std::uint32_t align) { return r.x % align == 0 && r.y % align == 0 && r.width % align == 0 && r.height % align == 0; }
bool powerOfTwo(std::uint32_t n) { return n != 0 && (n & (n - 1)) == 0; }
bool holds(const std::optional<CropRect>& r, std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1) { return r && r->x <= x0 && r->x + r->width >= x1 && r->y <= y0 && r->y + r->height >= y1; }

void aBoxIsCutWithItsBorder() {
  Scene scene;
  scene.textures.push_back(texture(1024, 3));   // the last level is a texel of 4: the border 6 texels, the corners multiples of 4
  scene.materials.push_back(material(0));
  quad(scene, 0.25f, 0.5f, 0.30f, 0.52f, 0);    // texels 256 to 307.2 by 512 to 532.48
  const TextureCrops crops = planTextureCrops(scene);   // (the reflection maps' and the effects' default ids, 0, keep nothing whole: the scene has no car, scenery or menu model)
  CHECK(crops.size() == 1 && crops[0].rect.has_value());
  if (!crops[0].rect) return;
  const CropRect r = *crops[0].rect;
  CHECK(aligned(r, 4) && powerOfTwo(r.width) && powerOfTwo(r.height));
  CHECK(r.x <= 256 - 6 && r.x + r.width >= 308 + 6 && r.y <= 512 - 6 && r.y + r.height >= 533 + 6);   // the box and its border inside
  CHECK(r == (CropRect{248, 504, 128, 64}));   // (250 to 314 is 68 wide: 128; 506 to 539 is 36 high: 64)
  // The texels of each level: the rectangle shifted right by the level.
  const SceneTexture cut = cropTexture(scene.textures[0], r);
  CHECK(cut.crop == (SceneTextureCrop{248, 504, 1024, 1024}) && cut.levels.size() == 3);
  CHECK(cut.levels[0].width == 128 && cut.levels[0].height == 64 && cut.levels[0].texels[0] == ((0u << 24) | (504u << 12) | 248u));
  CHECK(cut.levels[2].width == 32 && cut.levels[2].height == 16 && cut.levels[2].texels[1 * 32 + 2] == ((2u << 24) | ((504u / 4 + 1) << 12) | (248u / 4 + 2)));
  // A texture whose texels were released is cut to levels of the rectangle's size with no texels: the upload refuses it (never zeros taken for the picture).
  SceneTexture released = scene.textures[0];
  for (SceneTextureLevel& level : released.levels) level.texels.clear();
  const SceneTexture none = cropTexture(released, r);
  CHECK(none.levels.size() == 3 && none.levels[0].width == 128 && none.levels[0].height == 64 && none.levels[0].texels.empty() && none.levels[2].texels.empty());
}

void theUnionIsTheTexturesOverEveryMaterial() {
  Scene scene;
  scene.textures.push_back(texture(256, 1));
  scene.materials = {material(0), material(0, Wrap::RegionClamp, Wrap::Clamp)};
  scene.materials[1].regionMinU = 200;
  scene.materials[1].regionMaxU = 207;
  quad(scene, 0.1f, 0.1f, 0.15f, 0.15f, 0);   // texels 25.6 to 38.4
  quad(scene, 0.0f, 0.12f, 1.0f, 0.13f, 1);   // u clamped to the region's centres, 200.5 to 207.5
  const TextureCrops crops = planTextureCrops(scene);
  CHECK(crops[0].rect.has_value());
  if (!crops[0].rect) return;
  const CropRect r = *crops[0].rect;
  CHECK(r.x <= 24 && r.x + r.width >= 209 && powerOfTwo(r.width));   // both materials' boxes, one texture's rectangle
  CHECK(r.y <= 25 && r.y + r.height >= 40);
}

void aTextureIsKeptWholeForAnySamplerThatCannotBeBounded() {
  Scene scene;
  for (int i = 0; i < 7; ++i) scene.textures.push_back(texture(256, 1));
  scene.materials = {material(0), material(0, Wrap::RegionRepeat, Wrap::Clamp), material(1, Wrap::Repeat, Wrap::Clamp), material(2), material(3), material(4, Wrap::Repeat, Wrap::Clamp)};
  quad(scene, 0.4f, 0.4f, 0.45f, 0.45f, 0);
  quad(scene, 0.4f, 0.4f, 0.45f, 0.45f, 1);       // texture 0 is also read by a region repeat: whole
  quad(scene, 0.4f, 0.4f, 1.5f, 0.45f, 2);        // texture 1: a repeat past the edge
  quad(scene, 0.4f, 0.4f, 0.45f, 0.45f, 3, true); // texture 2: a window glass's redraw, shifted at run time
  quad(scene, 0.4f, 0.4f, 0.45f, 0.45f, 4);
  quad(scene, 0.0f, 0.4f, 0.2f, 0.45f, 5);        // texture 4: a repeat inside the texture whose border reaches the edge: the u axis whole, v cut
  // texture 5: no sampler; texture 6: the whole texture sampled
  scene.materials.push_back(material(6));
  quad(scene, 0.0f, 0.0f, 1.0f, 1.0f, 6);
  scene.cars.emplace_back();   // a car (no parts): it reads the reflection maps and makes the effects
  untexturedEffects(scene);
  scene.reflection.sky = TextureId{3};
  scene.reflection.strips.fill(TextureId{3});   // texture 3: a reflection map (and a mesh's too)
  const TextureCrops crops = planTextureCrops(scene);
  CHECK(!crops[0].rect && crops[0].why == KeptWhole::RegionRepeat);
  CHECK(!crops[1].rect && crops[1].why == KeptWhole::RepeatPastEdge);
  CHECK(!crops[2].rect && crops[2].why == KeptWhole::ShiftedCoordinates);
  CHECK(!crops[3].rect && crops[3].why == KeptWhole::OtherSampler);
  CHECK(crops[4].rect.has_value() && crops[4].rect->x == 0 && crops[4].rect->width == 256 && crops[4].rect->height < 256);
  CHECK(!crops[5].rect && crops[5].why == KeptWhole::Unsampled);
  CHECK(!crops[6].rect && crops[6].why == KeptWhole::NoSmaller);
  // With no car, scenery or menu model nothing reads the reflection maps: texture 3 is cut to its mesh's box.
  scene.cars.clear();
  CHECK(planTextureCrops(scene)[3].rect.has_value());
}

void aRectangleStaysInsideTheTexture() {
  Scene scene;
  scene.textures.push_back(texture(512, 4));   // the last level a texel of 8: the border 12
  scene.materials.push_back(material(0));
  quad(scene, 0.97f, 0.0f, 1.0f, 0.02f, 0);    // at the corner: clamped to the edges, the rectangle's edges are the texture's
  const TextureCrops crops = planTextureCrops(scene);
  CHECK(crops[0].rect.has_value());
  if (!crops[0].rect) return;
  const CropRect r = *crops[0].rect;
  CHECK(r.x + r.width == 512 && r.y == 0 && aligned(r, 8) && powerOfTwo(r.width) && powerOfTwo(r.height));
}

void theGlaresAndStripsAreSamplers() {
  Scene scene;
  scene.textures.push_back(texture(256, 1));
  scene.textures.push_back(texture(256, 1));
  scene.materials = {material(0), material(1)};
  scene.courseLamps.emplace_back();
  SceneGlare glare;
  glare.material = MaterialId{0};
  glare.uv[0][0] = 0.5f, glare.uv[0][1] = 0.5f, glare.uv[1][0] = 0.55f, glare.uv[1][1] = 0.55f;
  scene.courseLamps[0].glares.push_back(glare);
  SceneBlinkStrips strips;
  strips.material = MaterialId{1};
  for (const float u : {0.1f, 0.12f, 0.11f}) {
    SceneVertex v;
    v.uv[0] = u;
    v.uv[1] = u;
    strips.vertices.push_back(v);
  }
  strips.indices = {0, 1, 2};
  scene.courseLamps[0].strips.push_back(strips);
  const TextureCrops crops = planTextureCrops(scene);
  CHECK(holds(crops[0].rect, 126, 126, 143, 143));
  CHECK(holds(crops[1].rect, 24, 24, 33, 33));
}

// Each of the scene's mesh samplers is walked: one texture apiece, read in a box of its own and also, by every sampler, through texture 0, so that texture 0's rectangle is the union of all of them.
void everyMeshSamplerIsWalked() {
  Scene scene;
  constexpr std::uint32_t kSamplers = 7;   // the course, the sky, a prop, a car's part, a car's shadow, a scenery part, a menu model's part
  for (std::uint32_t t = 0; t <= kSamplers; ++t) {
    scene.textures.push_back(texture(1024, 1));
    scene.materials.push_back(material(t));
  }
  // Sampler s reads its own texture s + 1 in [0.05 s, 0.05 s + 0.02] on both axes and texture 0 at the same box.
  const auto box = [](std::uint32_t s) { return 0.05f * static_cast<float>(s); };
  const auto both = [&](std::uint32_t s) {
    MeshDraws own = quadDraws(scene, s, box(s), box(s), box(s) + 0.02f, box(s) + 0.02f, s + 1);
    const MeshDraws shared = quadDraws(scene, s, box(s), box(s), box(s) + 0.02f, box(s) + 0.02f, 0);
    own.items.push_back(shared.items[0]);
    return own;
  };
  scene.courseBlocks.push_back({both(0), MeshDraws{MeshId{0}, {}}});
  scene.sky.push_back(both(1));
  scene.props.parts.push_back(both(2));
  scene.cars.emplace_back();
  SceneCarPart part;
  part.draws = both(3);
  scene.cars[0].levels[1].push_back(part);   // (a level of detail past the first)
  scene.cars[0].shadow = both(4);
  scene.scenery.types.emplace_back();
  scene.scenery.types[0].present = true;
  scene.scenery.types[0].parts.push_back({both(5), MeshDraws{MeshId{5}, {}}});
  scene.menus.models.emplace_back();
  scene.menus.models[0].parts.push_back({both(6), MeshDraws{MeshId{6}, {}}});
  // The scene's reflection maps and effects (it has a car): a picture and an untextured material of their own, as the builder makes them.
  const TextureId picture{static_cast<std::uint32_t>(scene.textures.size())};
  scene.textures.push_back(texture(16, 1));
  scene.reflection.sky = picture;
  scene.reflection.strips.fill(picture);
  untexturedEffects(scene);
  const TextureCrops crops = planTextureCrops(scene);
  CHECK(crops.size() == kSamplers + 2 && !crops[kSamplers + 1].rect && crops[kSamplers + 1].why == KeptWhole::OtherSampler);
  for (std::uint32_t s = 0; s < kSamplers; ++s) {
    const auto lo = static_cast<std::uint32_t>(51.2f * static_cast<float>(s)), hi = static_cast<std::uint32_t>(51.2f * static_cast<float>(s) + 20.48f) + 1;
    CHECK(holds(crops[s + 1].rect, lo, lo, hi, hi));               // its own texture: its box
    CHECK(crops[s + 1].rect && crops[s + 1].rect->width <= 64);   // and no more (a box of 21 texels, its border 1.5)
  }
  CHECK(holds(crops[0].rect, 0, 0, 328, 328) && crops[0].rect->width <= 512);   // texture 0: the union of the seven boxes (0 to 327.7)
}

}  // namespace

int main() {
  aBoxIsCutWithItsBorder();
  theUnionIsTheTexturesOverEveryMaterial();
  aTextureIsKeptWholeForAnySamplerThatCannotBeBounded();
  aRectangleStaysInsideTheTexture();
  theGlaresAndStripsAreSamplers();
  everyMeshSamplerIsWalked();
  if (g_failures == 0) std::printf("render_texture_crop_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
