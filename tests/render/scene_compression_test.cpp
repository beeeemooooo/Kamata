// A scene's textures compressed at its load (render/texture_codec/scene_compression.h): which textures the pass compresses and which it leaves; the same bytes on 1 and on 4 threads; the
// crop carried; the encoder's share (a fake giving the processor's blocks, in chunks, told when the load is done), its failure (the processor takes over, saying why), its level limit.
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>

#include "render/texture_codec/scene_compression.h"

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

// A `width` x `height` texture with every level down to 1 x 1, its texels made from `seed` (an alpha of cut-outs).
SceneTexture texture(std::uint32_t width, std::uint32_t height, std::uint32_t seed) {
  SceneTexture t;
  for (std::uint32_t l = 0;; ++l) {
    SceneTextureLevel level;
    level.width = std::max(1u, width >> l);
    level.height = std::max(1u, height >> l);
    for (std::uint32_t y = 0; y < level.height; ++y)
      for (std::uint32_t x = 0; x < level.width; ++x) {
        const std::uint32_t r = (x * 7 + seed * 31) & 255u, g = (y * 5 + l * 40) & 255u, b = (x + y + seed) & 255u, a = (x / 4 + y / 4 + seed) % 3 == 0 ? 0u : 0x80u;
        level.texels.push_back(r | g << 8 | b << 16 | a << 24);
      }
    t.levels.push_back(std::move(level));
    if (t.levels.back().width == 1 && t.levels.back().height == 1) break;
  }
  return t;
}

bool sameBytes(const SceneTexture& a, const SceneTexture& b) {
  if (a.storage != b.storage || a.levels.size() != b.levels.size()) return false;
  for (std::size_t l = 0; l < a.levels.size(); ++l) {
    const SceneTextureLevel &x = a.levels[l], &y = b.levels[l];
    if (x.width != y.width || x.height != y.height || x.texels != y.texels || x.blocks != y.blocks || x.alpha != y.alpha) return false;
  }
  return true;
}

// Three compressible textures, one whose first level's sides are not multiples of 4, and a placeholder without texels.
Scene mixedScene() {
  Scene scene;
  scene.textures = {texture(64, 32, 1), texture(6, 6, 2), texture(16, 16, 3), SceneTexture{}, texture(8, 32, 4)};
  SceneTexture placeholder;
  placeholder.levels.push_back({16, 16, {}, {}, {}});
  scene.textures[3] = placeholder;
  return scene;
}

void passChoosesAndIsThreadFree() {
  std::printf("  passChoosesAndIsThreadFree\n");
  Scene one = mixedScene(), four = mixedScene();
  one.textures[0].crop = {4, 8, 128, 64};
  four.textures[0].crop = {4, 8, 128, 64};
  const std::uint64_t before = textureBytes(one.textures[0]) + textureBytes(one.textures[1]) + textureBytes(one.textures[2]) + textureBytes(one.textures[4]);
  const SceneCompressionStats s = compressSceneTextures(one, {}, 1, nullptr);
  const SceneCompressionStats s4 = compressSceneTextures(four, {}, 4, nullptr);
  CHECK(s.compressed == 3 && s.kept == 2 && s.onEncoder == 0 && s.encoderFailure.empty());
  CHECK(s.bytesBefore == before && s.bytesAfter < s.bytesBefore);
  CHECK(one.textures[0].storage == TextureStorage::Bc7 && one.textures[2].storage == TextureStorage::Bc7 && one.textures[4].storage == TextureStorage::Bc7);
  CHECK(one.textures[1].storage == TextureStorage::Rgba8 && one.textures[3].storage == TextureStorage::Rgba8);
  CHECK(one.textures[1].levels[0].texels.size() == 36);   // (left as it was)
  CHECK(one.textures[0].crop == (SceneTextureCrop{4, 8, 128, 64}));
  for (std::size_t t = 0; t < one.textures.size(); ++t) CHECK(sameBytes(one.textures[t], four.textures[t]));
  CHECK(s4.compressed == s.compressed && s4.bytesAfter == s.bytesAfter);
}

// An encoder that gives each level of `scene` the blocks `encoded` holds for it (the processor's), counting its calls; null `encoded`, or a call past `failAfter`, throws. The levels are looked up
// in a table made before the pass (the pass replaces other textures of `scene` while it is called).
class FakeEncoder final : public TextureEncoder {
 public:
  FakeEncoder(const Scene* scene, const Scene* encoded, std::size_t failAfter = SIZE_MAX, std::uint64_t maxBlocks = UINT64_MAX) : failAfter_(encoded == nullptr ? 0 : failAfter), maxBlocks_(maxBlocks) {
    if (encoded == nullptr) return;
    for (std::size_t t = 0; t < scene->textures.size(); ++t)
      for (std::size_t l = 0; l < scene->textures[t].levels.size() && l < encoded->textures[t].levels.size(); ++l) table_[&scene->textures[t].levels[l]] = encoded->textures[t].levels[l].blocks;
  }
  std::vector<std::vector<std::uint8_t>> encodeColour(std::span<const SceneTextureLevel* const> levels) override {
    if (calls++ >= failAfter_) throw std::runtime_error("the encoder's device is lost");
    std::vector<std::vector<std::uint8_t>> out;
    for (const SceneTextureLevel* level : levels) out.push_back(table_.at(level));
    return out;
  }
  void loadDone() override { ++loadsDone; }
  std::uint64_t maxLevelBlocks() const override { return maxBlocks_; }
  std::atomic<std::size_t> calls{0}, loadsDone{0};

 private:
  const std::size_t failAfter_;
  const std::uint64_t maxBlocks_;
  std::map<const SceneTextureLevel*, std::vector<std::uint8_t>> table_;
};

// The encoder makes the compressible textures (the same bytes as the processor's, the crop carried) and is told when the load is done; one that throws leaves them to the processor, saying why;
// a scene with nothing to compress never calls it.
void encoderMakesTextures() {
  std::printf("  encoderMakesTextures\n");
  Scene cpu = mixedScene();
  cpu.textures[0].crop = {4, 8, 128, 64};
  compressSceneTextures(cpu, {}, 2, nullptr);
  Scene gpu = mixedScene();
  gpu.textures[0].crop = {4, 8, 128, 64};
  FakeEncoder encoder(&gpu, &cpu);
  const SceneCompressionStats a = compressSceneTextures(gpu, {}, 3, &encoder);
  CHECK(a.compressed == 3 && a.onEncoder == 3 && a.encoderFailure.empty() && encoder.calls == 1 && encoder.loadsDone == 1);
  for (std::size_t t = 0; t < cpu.textures.size(); ++t) CHECK(sameBytes(cpu.textures[t], gpu.textures[t]));
  CHECK(gpu.textures[0].crop == (SceneTextureCrop{4, 8, 128, 64}));

  Scene fallback = mixedScene();
  fallback.textures[0].crop = {4, 8, 128, 64};
  FakeEncoder failing(&fallback, nullptr);
  const SceneCompressionStats c = compressSceneTextures(fallback, {}, 3, &failing);
  CHECK(c.compressed == 3 && c.onEncoder == 0 && c.encoderFailure == "the encoder's device is lost" && failing.calls == 1 && failing.loadsDone == 1);
  for (std::size_t t = 0; t < cpu.textures.size(); ++t) CHECK(sameBytes(cpu.textures[t], fallback.textures[t]));

  Scene nothing;
  nothing.textures = {texture(6, 6, 2)};
  FakeEncoder idle(&nothing, &nothing);
  const SceneCompressionStats d = compressSceneTextures(nothing, {}, 2, &idle);
  CHECK(d.compressed == 0 && d.kept == 1 && idle.calls == 0 && idle.loadsDone == 0);
}

// Many chunks (a chunk of a texture or two: the next one encodes while this one's textures are made), the same bytes; the encoder failing at its third call: that chunk and the rest on the
// processor, the same bytes, no further call; a texture with a level over the encoder's limit on the processor.
Scene manyScene() {
  Scene scene;
  for (std::uint32_t t = 0; t < 12; ++t) scene.textures.push_back(texture(16u << (t % 3), 16, t));
  return scene;
}

void chunksAndLimits() {
  std::printf("  chunksAndLimits\n");
  Scene cpu = manyScene();
  compressSceneTextures(cpu, {}, 2, nullptr);
  const std::uint64_t small = textureBytes(manyScene().textures[1]);   // (chunks of one or two textures)

  Scene chunked = manyScene();
  FakeEncoder encoder(&chunked, &cpu);
  const SceneCompressionStats a = compressSceneTextures(chunked, {}, 3, &encoder, small);
  CHECK(a.compressed == 12 && a.onEncoder == 12 && a.encoderFailure.empty() && encoder.calls >= 6 && encoder.loadsDone == 1);
  for (std::size_t t = 0; t < cpu.textures.size(); ++t) CHECK(sameBytes(cpu.textures[t], chunked.textures[t]));

  Scene late = manyScene();
  FakeEncoder failing(&late, &cpu, 2);
  const SceneCompressionStats b = compressSceneTextures(late, {}, 3, &failing, small);
  CHECK(b.compressed == 12 && b.onEncoder > 0 && b.onEncoder < 12 && !b.encoderFailure.empty() && failing.calls == 3 && failing.loadsDone == 1);
  for (std::size_t t = 0; t < cpu.textures.size(); ++t) CHECK(sameBytes(cpu.textures[t], late.textures[t]));

  Scene limited = manyScene();
  FakeEncoder narrow(&limited, &cpu, SIZE_MAX, 16);   // 16 blocks: a 16 x 16 first level, not 32 x 16 or 64 x 16
  const SceneCompressionStats c = compressSceneTextures(limited, {}, 3, &narrow);
  CHECK(c.compressed == 12 && c.onEncoder == 4 && c.encoderFailure.empty() && narrow.calls == 1 && narrow.loadsDone == 1);
  for (std::size_t t = 0; t < cpu.textures.size(); ++t) CHECK(sameBytes(cpu.textures[t], limited.textures[t]));
}

}  // namespace

int main() {
  std::printf("scene compression:\n");
  passChoosesAndIsThreadFree();
  encoderMakesTextures();
  chunksAndLimits();
  std::printf("scene compression: %s\n", g_failures == 0 ? "all checks passed" : "FAILED");
  return g_failures == 0 ? 0 : 1;
}
