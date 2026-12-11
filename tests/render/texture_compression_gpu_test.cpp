// Compressed scene textures on the GPU (render/texture_codec; gpu_scene.cpp's upload of BC7 blocks and R8 alpha planes; scene.hlsl's `tapGrad` and `tapLevel`), on every hardware adapter with the debug layer
// on. A scene of textured quads (smooth colours, an alpha of cut-outs and a ramp) is drawn three ways: its textures as RGBA8 (A), compressed (B), and as the RGBA8 the codec decodes the compressed ones to (C).
//   - Read with the point filter, B is C bit for bit: the GPU reads the blocks and the planes as the codec wrote them (a BC7 decode is exact, the same on every device).
//   - Read with the linear and the anisotropic filters, B is C within 50 dB (a device may filter a block format at its own precision).
//   - The alpha the draws write is A's: the plane holds the alpha exactly, at every level.
//   - B is A within 35 dB: BC7's colour error on these smooth pictures (the quality figure, not a pin).
//   - A BC7 level under a block (2 x 2, 1 x 1) has the copy layout of the whole block, as in its chain's (issue #27: the runtime's answer for such a level alone is not relied on).
//   - The encoder on the GPU (bc7_gpu_encoder.h): its blocks opaque, the same twice and the same in several submissions as alone, the decoded colour within 3 dB of the processor's encode at every level, the alpha exact.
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
#include "render/execute/bc7_gpu_encoder.h"
#include "render/execute/executor.h"
#include "render/execute/readback.h"
#include "render/frontend/build_frame.h"
#include "render/texture_codec/texture_codec.h"
#include "rhi/error.h"
#ifdef _WIN32
#include "rhi/test_hooks.h"   // the copy layout hook (Direct3D 12)
#endif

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
constexpr std::uint32_t kTextures = 3;
constexpr std::uint32_t kTextureSize = 256;

// A picture with every level down to 1 x 1: smooth colours that differ by texture and level, an alpha of the game's two values (0x80 drawn, 0 cut out) in squares, and a ramp in one corner.
SceneTexture picture(std::uint32_t seed) {
  SceneTexture t;
  for (std::uint32_t l = 0;; ++l) {
    SceneTextureLevel level;
    level.width = level.height = std::max(1u, kTextureSize >> l);
    for (std::uint32_t y = 0; y < level.height; ++y)
      for (std::uint32_t x = 0; x < level.width; ++x) {
        const std::uint32_t X = x << l, Y = y << l;   // the first level's texel
        const std::uint32_t r = (X + seed * 40) & 255u, g = (Y * 3 / 4 + l * 20) & 255u, b = (128 + (X + Y) / 4 + seed * 10) & 255u;
        const std::uint32_t a = X < 64 && Y < 64 ? (X + Y) * 2 : (((X / 16) + (Y / 16) + seed) % 3 == 0 ? 0u : 0x80u);
        level.texels.push_back(r | g << 8 | b << 16 | std::min(a, 255u) << 24);
      }
    t.levels.push_back(std::move(level));
    if (t.levels.back().width == 1) break;
  }
  return t;
}

Material material(std::uint32_t texture, Filter filter, Wrap wrap, bool aniso) {
  Material m;
  m.texture = TextureId{texture};
  m.magnify = m.minify = filter;
  m.mipmapped = filter == Filter::Linear;
  m.maxMipLevel = m.mipmapped || aniso ? 8 : 0;
  m.wrapU = m.wrapV = wrap;
  m.aniso = aniso;
  m.state.shade.textureAlpha = true;   // the draw's alpha is the texture's (no blend, no test: it lands in the colour target as it is)
  return m;
}

void quad(SceneMesh& mesh, std::vector<MeshItem>& items, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, std::uint32_t material, float depth = 10.0f) {
  const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
  const float xs[4] = {x0, x1, x0, x1}, ys[4] = {y0, y0, y1, y1}, us[4] = {u0, u1, u0, u1}, vs[4] = {v0, v0, v1, v1};
  const float zs[4] = {depth, depth, depth * 4.0f, depth * 4.0f};   // (leaning away: the anisotropic quad's footprint is long)
  for (int i = 0; i < 4; ++i) {
    SceneVertex v;
    v.position[0] = xs[i];
    v.position[1] = ys[i];
    v.position[2] = material == 3 ? zs[i] : depth;
    v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 1.0f;
    v.uv[0] = us[i];
    v.uv[1] = vs[i];
    mesh.vertices.push_back(v);
  }
  const auto first = static_cast<std::uint32_t>(mesh.indices.size());
  for (const std::uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) mesh.indices.push_back(base + k);
  items.push_back({first, 6, MaterialId{material}});
}

// `filtered` false: every quad point-sampled at the first level (magnified, so that each texel covers several pixels); true: linear (magnified, and minified through the levels), repeating, and anisotropic.
Scene makeScene(bool filtered) {
  Scene scene;
  for (std::uint32_t t = 0; t < kTextures; ++t) scene.textures.push_back(picture(t));
  SceneMesh mesh;
  std::vector<MeshItem> items;
  if (!filtered) {
    scene.materials = {material(0, Filter::Nearest, Wrap::Clamp, false), material(1, Filter::Nearest, Wrap::Clamp, false), material(2, Filter::Nearest, Wrap::Repeat, false)};
    quad(mesh, items, -5.0f, -5.0f, -0.2f, -0.2f, 0.0f, 0.0f, 0.25f, 0.25f, 0);   // the ramp's corner, magnified
    quad(mesh, items, 0.2f, -5.0f, 5.0f, -0.2f, 0.3f, 0.3f, 0.6f, 0.6f, 1);       // cut-outs
    quad(mesh, items, -5.0f, 0.2f, 5.0f, 5.0f, 0.0f, 0.0f, 1.5f, 0.5f, 2);        // a repeat
  } else {
    scene.materials = {material(0, Filter::Linear, Wrap::Clamp, false), material(1, Filter::Linear, Wrap::Clamp, false), material(2, Filter::Linear, Wrap::Repeat, false), material(2, Filter::Linear, Wrap::Repeat, true)};
    quad(mesh, items, -5.0f, -5.0f, -0.2f, -0.2f, 0.0f, 0.0f, 0.25f, 0.25f, 0);   // magnified
    quad(mesh, items, 0.2f, -5.0f, 2.0f, -0.2f, 0.0f, 0.0f, 1.0f, 1.0f, 1);       // minified through the levels
    quad(mesh, items, 2.2f, -5.0f, 5.0f, -0.2f, 0.0f, 0.0f, 3.0f, 3.0f, 2);       // repeating, minified
    quad(mesh, items, -5.0f, 0.2f, 5.0f, 5.0f, 0.0f, 0.0f, 4.0f, 8.0f, 3);        // anisotropic, leaning away
  }
  scene.meshes.push_back(std::move(mesh));
  MeshDraws draws;
  draws.mesh = MeshId{0};
  draws.items = std::move(items);
  scene.courseBlocks.push_back({draws, MeshDraws{MeshId{0}, {}}});
  return scene;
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

float halfToFloat(std::uint16_t h) {
  const std::uint32_t sign = (h >> 15) & 1u, exponent = (h >> 10) & 31u, mantissa = h & 1023u;
  float v = exponent == 0 ? std::ldexp(static_cast<float>(mantissa), -24) : std::ldexp(static_cast<float>(mantissa | 1024u), static_cast<int>(exponent) - 25);
  return sign ? -v : v;
}

// Two pictures of half floats (four a pixel): the PSNR of their colour (on a scale of 1), whether their alphas are equal, how many pixels differ at all, and how many distinct alphas the first has.
struct Comparison {
  double psnr = 99.0;
  bool alphasEqual = true;
  std::size_t differ = 0;
  std::size_t alphaValues = 0;
};
Comparison compare(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
  Comparison c;
  double sum = 0;
  std::size_t count = 0;
  std::vector<std::uint16_t> alphas;
  for (std::size_t i = 0; i + 8 <= std::min(a.size(), b.size()); i += 8) {
    std::uint16_t pa[4], pb[4];
    std::memcpy(pa, &a[i], 8);
    std::memcpy(pb, &b[i], 8);
    for (int k = 0; k < 3; ++k) {
      const double d = halfToFloat(pa[k]) - halfToFloat(pb[k]);
      sum += d * d;
      ++count;
    }
    c.alphasEqual = c.alphasEqual && pa[3] == pb[3];
    c.differ += std::memcmp(pa, pb, 8) != 0 ? 1 : 0;
    if (std::find(alphas.begin(), alphas.end(), pa[3]) == alphas.end() && alphas.size() < 64) alphas.push_back(pa[3]);
  }
  if (sum > 0 && count > 0) c.psnr = 10.0 * std::log10(static_cast<double>(count) / sum);
  c.alphaValues = alphas.size();
  return c;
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
  if (!device->supports(rhi::Format::BC7, rhi::FormatSample)) {
    std::printf("  SKIP: the device does not sample BC7\n");
    return 77;
  }
  const int failuresBefore = g_failures;
  try {
    // Issue #27: a BC7 level under a block (the 2 x 2 and 1 x 1 levels of a full chain, uploaded one level at a time by gpu_scene.cpp) is laid out as the whole block it is stored in, the
    // same as in the chain's own layout, whatever the runtime would answer for a 2 x 2 BC7 texture (an invalid description: Windows 10's black car select).
    rhi::SubresourceLayout chain[4];
    device->copyLayoutChain(rhi::Format::BC7, 8, 8, 4, 0, chain);
    for (const std::uint32_t side : {4u, 2u, 1u}) {
      const rhi::SubresourceLayout one = device->copyLayout(rhi::Format::BC7, side, side, 0);
      const rhi::SubresourceLayout& inChain = chain[side == 4 ? 1 : side == 2 ? 2 : 3];
      std::printf("    BC7 %u x %u level: layout %u x %u, %u rows, %llu bytes (in the chain %u x %u, %llu bytes)\n", side, side, one.width, one.height, one.rows, static_cast<unsigned long long>(one.bytes), inChain.width,
                  inChain.height, static_cast<unsigned long long>(inChain.bytes));
      CHECK(one.bytes == 16 && one.rows == 1 && one.bytes == inChain.bytes && one.rows == inChain.rows);
      CHECK(one.width == 4 && one.height == 4 && inChain.width == 4 && inChain.height == 4);   // (both backends round a footprint up to the block)
    }
#ifdef _WIN32
    // And when the runtime does answer a level's layout as invalid (all ones, the hook), the scene's upload fails, naming copyLayout, instead of waiting for room in its ring for ever (before the fix the upload never
    // ended, and the window's car select stayed black with nothing in the log).
    {
      Scene compressed = makeScene(true);
      for (SceneTexture& t : compressed.textures) t = compressTexture(t);
      rhi::answerCopyLayoutsAsInvalidForTest(true);
      bool refused = false;
      try {
        Executor executor(*device, compressed, 1);
      } catch (const rhi::Error& e) {
        refused = e.code == rhi::kLimitExceeded && std::string(e.what()).find("copyLayout") != std::string::npos;
        std::printf("    a copy layout answered as invalid: %s\n", e.what());
      } catch (...) {
        rhi::answerCopyLayoutsAsInvalidForTest(false);   // never left on for the checks after
        throw;
      }
      rhi::answerCopyLayoutsAsInvalidForTest(false);
      CHECK(refused);
    }
#endif
    for (const bool filtered : {false, true}) {
      const Scene a = makeScene(filtered);
      Scene b = a, c = a;
      for (std::size_t t = 0; t < a.textures.size(); ++t) {
        CHECK(compressible(a.textures[t]));
        b.textures[t] = compressTexture(a.textures[t]);
        c.textures[t] = decompressTexture(b.textures[t]);
      }
      const std::vector<std::uint8_t> pa = drawn(*device, a), pb = drawn(*device, b), pc = drawn(*device, c);
      CHECK(!pa.empty() && pa.size() == pb.size() && pb.size() == pc.size());
      const Comparison ab = compare(pa, pb), bc = compare(pb, pc);
      std::printf("    %s: RGBA8 %016llx, compressed %016llx, decoded %016llx; compressed vs decoded %.1f dB (%zu pixels differ), vs RGBA8 %.1f dB, alphas %s (%zu values)\n", filtered ? "filtered" : "point",
                  static_cast<unsigned long long>(kamata::core::fnv1a64(pa.data(), pa.size())), static_cast<unsigned long long>(kamata::core::fnv1a64(pb.data(), pb.size())),
                  static_cast<unsigned long long>(kamata::core::fnv1a64(pc.data(), pc.size())), bc.psnr, bc.differ, ab.psnr, ab.alphasEqual ? "equal" : "DIFFER", ab.alphaValues);
      if (!filtered) CHECK(pb == pc);
      else CHECK(bc.psnr >= 50.0);
      CHECK(ab.alphasEqual);
      CHECK(ab.alphaValues >= 3);   // the picture's alpha is the textures': the check above sees it
      CHECK(ab.psnr >= 35.0);
      std::size_t lit = 0;
      for (std::size_t i = 0; i + 8 <= pa.size(); i += 8) lit += (pa[i] | pa[i + 1] | pa[i + 2] | pa[i + 3]) != 0 ? 1 : 0;
      CHECK(lit > kSize * kSize / 4);   // the quads drew
    }
    // The encoder on the GPU (render/execute/bc7_gpu_encoder.h): every block opaque (the alpha is the plane's), the same bytes twice, and within a bound of the processor's encode.
    const Scene a = makeScene(false);
    std::vector<const SceneTextureLevel*> levels;
    for (const SceneTexture& t : a.textures)
      for (const SceneTextureLevel& level : t.levels) levels.push_back(&level);
    Bc7GpuEncoder encoder(*device);
    const std::vector<std::vector<std::uint8_t>> first = encoder.encodeNow(levels), second = encoder.encodeNow(levels);
    CHECK(first.size() == levels.size() && first == second);
    std::size_t l = 0;
    for (const SceneTexture& t : a.textures) {
      std::vector<std::vector<std::uint8_t>> colour;
      for (std::size_t i = 0; i < t.levels.size(); ++i, ++l) {
        CHECK(blocksOpaque(first[l]));
        colour.push_back(first[l]);
      }
      const SceneTexture gpu = compressedFrom(t, std::move(colour)), cpu = compressTexture(t);
      const SceneTexture gpuDecoded = decompressTexture(gpu), cpuDecoded = decompressTexture(cpu);
      for (std::size_t i = 0; i < t.levels.size(); ++i) {
        const auto& src = t.levels[i].texels;
        double gpuError = 0, cpuError = 0;
        bool alphaExact = true;
        for (std::size_t p = 0; p < src.size(); ++p) {
          for (int c = 0; c < 3; ++c) {
            const double s = (src[p] >> (8 * c)) & 255u, g = (gpuDecoded.levels[i].texels[p] >> (8 * c)) & 255u, k = (cpuDecoded.levels[i].texels[p] >> (8 * c)) & 255u;
            gpuError += (s - g) * (s - g);
            cpuError += (s - k) * (s - k);
          }
          alphaExact = alphaExact && (gpuDecoded.levels[i].texels[p] >> 24) == (src[p] >> 24);
        }
        CHECK(alphaExact);
        const double n = 3.0 * static_cast<double>(src.size());
        const auto psnr = [n](double e) { return e == 0 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 * n / e); };
        if (i == 0) std::printf("    GPU encoder, level 0: %.1f dB (the processor's %.1f dB)\n", psnr(gpuError), psnr(cpuError));
        CHECK(psnr(gpuError) >= psnr(cpuError) - 3.0);   // (measured: within 1.4 dB at every level here; a race's textures 45.0 against 45.9 dB)
      }
    }
    // Levels enough for several submissions (three 1024 x 1024: 65536 blocks each), encoded together and one at a time: the same blocks, in order (the encoder's two buffer sets and its read-backs).
    std::vector<SceneTextureLevel> big(3);
    for (std::uint32_t i = 0; i < big.size(); ++i) {
      big[i].width = big[i].height = 1024;
      for (std::uint32_t y = 0; y < 1024; ++y)
        for (std::uint32_t x = 0; x < 1024; ++x) big[i].texels.push_back(((x + i * 50) & 255u) | ((y * 3 + i) & 255u) << 8 | ((x ^ y) & 255u) << 16 | 0xFFu << 24);
    }
    const std::vector<const SceneTextureLevel*> bigLevels = {&big[0], &big[1], &big[2]};
    const std::vector<std::vector<std::uint8_t>> together = encoder.encodeNow(bigLevels);
    CHECK(together.size() == 3);
    for (std::size_t i = 0; i < big.size() && i < together.size(); ++i) {
      const SceneTextureLevel* one = &big[i];
      const std::vector<std::vector<std::uint8_t>> alone = encoder.encodeNow(std::span<const SceneTextureLevel* const>(&one, 1));
      CHECK(alone.size() == 1 && alone[0] == together[i] && together[i].size() == 65536 * 16);
    }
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
  std::printf("render_texture_compression_gpu: %s\n", worst == 0 ? "ok" : "not ok or skipped");
  return worst;
}
