// The texture crop on the GPU (docs/status/k8/memory.md P1; render/frontend/texture_crop.h and scene.hlsl's `sampleTexture`), on every hardware adapter with the debug layer on: a scene of textured quads drawn with
// its textures whole and again with each cut to the rectangle its draws sample gives the same colour target, bit for bit (the half floats read back as they are). The quads read: a magnified corner of a
// mipmapped texture next to the rectangle's border, the same texture minified to its last level (the border of a texel and a half of that level), a clamp at the texture's corner, a region clamp, two
// repeating axes (the hardware's wrap) inside the texture and a repeat beside a clamp (the shader's own wrap). Every texture must be cut, so that each read goes through the crop.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/hash.h"
#include "frame_submit.h"
#include "render/execute/executor.h"
#include "render/execute/readback.h"
#include "render/frontend/build_frame.h"
#include "render/frontend/texture_crop.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace view = kamata::view;
namespace rhi = kamata::rhi;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
      ++g_failures;                                                    \
    }                                                                  \
  } while (0)

constexpr std::uint32_t kSize = 128;
constexpr std::uint32_t kCutTextures = 6;   // the textures the quads read (each must be cut)
constexpr std::uint32_t kTextureSize = 1024, kLevels = 5;   // the last level is a texel of 16 (the border 24, the corners multiples of 16)

// A texture whose every texel of every level is its own colour (opaque), so that a read of a wrong texel shows.
SceneTexture noisy(std::uint32_t seed) {
  SceneTexture t;
  for (std::uint32_t l = 0; l < kLevels; ++l) {
    SceneTextureLevel level;
    level.width = level.height = kTextureSize >> l;
    for (std::uint32_t y = 0; y < level.height; ++y) {
      for (std::uint32_t x = 0; x < level.width; ++x) {
        const std::uint32_t words[4] = {seed, l, x, y};
        const std::uint64_t h = kamata::core::fnv1a64(words, sizeof words, kamata::core::kFnvOffset);
        level.texels.push_back(static_cast<std::uint32_t>(h & 0x00FFFFFFu) | 0xFF000000u);
      }
    }
    t.levels.push_back(std::move(level));
  }
  return t;
}

Material linear(std::uint32_t texture, Wrap u, Wrap v, bool mipmapped) {
  Material m;
  m.texture = TextureId{texture};
  m.magnify = m.minify = Filter::Linear;
  m.mipmapped = mipmapped;
  m.maxMipLevel = mipmapped ? kLevels - 1 : 0;
  m.wrapU = u;
  m.wrapV = v;
  return m;
}

void quad(SceneMesh& mesh, std::vector<MeshItem>& items, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, std::uint32_t material) {
  const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
  const float xs[4] = {x0, x1, x0, x1}, ys[4] = {y0, y0, y1, y1}, us[4] = {u0, u1, u0, u1}, vs[4] = {v0, v0, v1, v1};
  for (int i = 0; i < 4; ++i) {
    SceneVertex v;
    v.position[0] = xs[i];
    v.position[1] = ys[i];
    v.position[2] = 10.0f;
    v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 1.0f;
    v.uv[0] = us[i];
    v.uv[1] = vs[i];
    mesh.vertices.push_back(v);
  }
  const auto first = static_cast<std::uint32_t>(mesh.indices.size());
  for (const std::uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) mesh.indices.push_back(base + k);
  items.push_back({first, 6, MaterialId{material}});
}

Scene makeScene() {
  Scene scene;
  for (std::uint32_t t = 0; t < kCutTextures; ++t) scene.textures.push_back(noisy(t));
  scene.materials = {linear(0, Wrap::Clamp, Wrap::Clamp, true), linear(1, Wrap::Clamp, Wrap::Clamp, false), linear(2, Wrap::RegionClamp, Wrap::Clamp, false), linear(3, Wrap::Repeat, Wrap::Repeat, true),
                     linear(4, Wrap::Repeat, Wrap::Clamp, false), linear(5, Wrap::Clamp, Wrap::Clamp, true)};
  scene.materials[2].regionMinU = 96;
  scene.materials[2].regionMaxU = 127;
  SceneMesh mesh;
  std::vector<MeshItem> items;
  quad(mesh, items, -5.0f, -5.0f, -0.5f, -0.5f, 0.40f, 0.40f, 0.41f, 0.41f, 0);   // magnified: about 10 texels over 50 pixels
  quad(mesh, items, 0.0f, 0.0f, 0.4f, 0.4f, 0.40f, 0.40f, 0.70f, 0.70f, 0);       // the same texture minified to its last level: 307 texels over 5 pixels
  quad(mesh, items, 0.5f, -5.0f, 5.0f, -0.5f, 0.90f, 0.00f, 1.00f, 0.10f, 1);     // a clamp at the texture's corner
  quad(mesh, items, -5.0f, 0.5f, -0.5f, 5.0f, 0.30f, 0.30f, 0.60f, 0.35f, 2);     // a region clamp: u held to texels 96 to 127
  quad(mesh, items, 0.5f, 0.5f, 2.5f, 2.5f, 0.30f, 0.30f, 0.60f, 0.60f, 3);       // two repeating axes inside the texture (the hardware's wrap), minified
  quad(mesh, items, 3.0f, 0.5f, 5.0f, 5.0f, 0.20f, 0.20f, 0.30f, 0.90f, 4);       // a repeat beside a clamp (the shader's own wrap)
  // A box whose edges are on the last level's texels and whose size is a power of two (texels 384 to 512): only the border keeps the bilinear reads' neighbours in the rectangle (a rectangle of the box
  // alone draws other texels at its edges, at the first levels and at the last).
  quad(mesh, items, 0.5f, 3.0f, 2.5f, 5.0f, 0.375f, 0.375f, 0.5f, 0.5f, 5);
  quad(mesh, items, -0.4f, 0.0f, -0.1f, 0.3f, 0.375f, 0.375f, 0.5f, 0.5f, 5);
  scene.meshes.push_back(std::move(mesh));
  MeshDraws draws;
  draws.mesh = MeshId{0};
  draws.items = std::move(items);
  scene.courseBlocks.push_back({draws, MeshDraws{MeshId{0}, {}}});
  return scene;   // (no car, scenery or menu model: the reflection maps' and the effects' default ids keep nothing whole)
}

std::unique_ptr<view::ViewFacts> makeFacts() {
  auto owned = std::make_unique<view::ViewFacts>();
  view::ViewFacts& f = *owned;
  f.camera.pose = kamata::core::identity();
  f.camera.verticalFieldOfView = 1.0f;
  f.camera.horizontalFieldOfView = 2.0f * std::atan(std::tan(0.5f) * 597.0f / 448.0f);
  f.camera.nearDistance = 1.0f;
  f.camera.farDistance = 1000.0f;
  f.camera.cut = 1;
  f.course.blockCount = 1;
  f.course.blocks[0] = {0, 0};
  f.light.ambient = {1.0f, 1.0f, 1.0f};
  return owned;
}

// The scene drawn once into fresh targets: the colour target's half floats as they are.
std::vector<std::uint8_t> drawn(rhi::Device& device, const Scene& scene) {
  Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  settings.jitter = false;
  Executor executor(device, scene, 1);
  const SceneTargets targets = makeSceneTargets(device, kSize, kSize);
  Layer2d layer;
  const auto facts = makeFacts();
  const auto frame = std::make_unique<kamata::core::Outcome<FrameResult>>(buildFrame({*facts, *facts, 1.0f, 0, layer}, {}, settings, scene));
  CHECK(frame->ok());
  if (!frame->ok()) return {};
  const auto fence = kamata::tool::submitStream(device, executor, frame->value.stream, targets, 0);
  CHECK(fence.ok());
  if (!fence.ok()) return {};
  device.wait(fence.value);
  return readTexture(device, *targets.colour);
}

int runOn(std::size_t adapter) {
  rhi::DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    const bool unsupported = e.code == rhi::kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? 77 : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  const int failuresBefore = g_failures;
  try {
    const Scene whole = makeScene();
    const TextureCrops crops = planTextureCrops(whole);
    Scene cut = whole;
    CHECK(crops.size() == kCutTextures);
    for (std::size_t t = 0; t < std::min<std::size_t>(kCutTextures, crops.size()); ++t) {
      CHECK(crops[t].rect.has_value());   // every texture the quads read is read through its crop
      if (crops[t].rect) cut.textures[t] = cropTexture(whole.textures[t], *crops[t].rect);
    }
    const std::vector<std::uint8_t> a = drawn(*device, whole), b = drawn(*device, cut);
    CHECK(!a.empty() && a == b);
    std::size_t differ = 0;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); i += 8) differ += std::memcmp(&a[i], &b[i], 8) != 0 ? 1 : 0;
    std::printf("    whole %016llx, cut %016llx, %zu pixels differ\n", static_cast<unsigned long long>(kamata::core::fnv1a64(a.data(), a.size())),
                static_cast<unsigned long long>(kamata::core::fnv1a64(b.data(), b.size())), differ);
    // The picture is not empty: the quads drew.
    std::size_t lit = 0;
    for (std::size_t i = 0; i < a.size(); i += 8) lit += (a[i] | a[i + 1] | a[i + 2] | a[i + 3]) != 0 ? 1 : 0;
    CHECK(lit > kSize * kSize / 4);
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("  ERROR %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  const std::vector<std::string> adapters = rhi::Device::adapters();
  if (adapters.empty()) {
    std::printf("no hardware adapter\n");
    return 77;
  }
  int worst = 77;
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter %zu:\n", i);
    const int code = runOn(i);
    if (code == 1) worst = 1;
    if (code == 0 && worst == 77) worst = 0;
  }
  std::printf("render_texture_crop_gpu: %s\n", worst == 0 ? "ok" : "not ok or skipped");
  return worst;
}
