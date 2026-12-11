#include "render/frontend/texture_filtering.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <future>
#include <optional>
#include <thread>
#include <vector>

namespace kamata::render {

namespace {

// One level from the one above it: the box of its four texels (fewer at an odd edge), the colour weighted by the alpha so that a cut-out's hidden colour (a texel of alpha 0 holds whatever the picture's maker left)
// does not darken its edge, the alpha plain.
SceneTextureLevel halve(const SceneTextureLevel& up) {
  SceneTextureLevel out;
  out.width = std::max(up.width / 2, 1u);
  out.height = std::max(up.height / 2, 1u);
  out.texels.resize(std::size_t{out.width} * out.height);
  for (std::uint32_t y = 0; y < out.height; ++y) {
    for (std::uint32_t x = 0; x < out.width; ++x) {
      std::uint32_t colour[3] = {0, 0, 0}, alphaSum = 0, plain[3] = {0, 0, 0}, count = 0;
      for (std::uint32_t dy = 0; dy < 2; ++dy) {
        for (std::uint32_t dx = 0; dx < 2; ++dx) {
          const std::uint32_t sx = std::min(x * 2 + dx, up.width - 1), sy = std::min(y * 2 + dy, up.height - 1);
          const std::uint32_t texel = up.texels[std::size_t{sy} * up.width + sx];
          const std::uint32_t alpha = texel >> 24;
          for (unsigned c = 0; c < 3; ++c) {
            const std::uint32_t v = (texel >> (8 * c)) & 0xFFu;
            colour[c] += v * alpha;
            plain[c] += v;
          }
          alphaSum += alpha;
          ++count;
        }
      }
      std::uint32_t rgb = 0;
      for (unsigned c = 0; c < 3; ++c) {
        const std::uint32_t v = alphaSum != 0 ? (colour[c] + alphaSum / 2) / alphaSum : (plain[c] + count / 2) / count;
        rgb |= v << (8 * c);
      }
      out.texels[std::size_t{y} * out.width + x] = rgb | (((alphaSum + count / 2) / count) << 24);
    }
  }
  return out;
}

// Whether the pass can extend the texture: it has levels, and each holds the texels its size says (a placeholder of the scene's, a level of no size, is left alone).
bool holdsPictures(const SceneTexture& texture) {
  if (texture.levels.empty()) return false;
  return std::all_of(texture.levels.begin(), texture.levels.end(), [](const SceneTextureLevel& l) { return l.width != 0 && l.height != 0 && l.texels.size() == std::size_t{l.width} * l.height; });
}

bool reachesOneTexel(const SceneTexture& texture) { return texture.levels.back().width <= 1 && texture.levels.back().height <= 1; }

// The alpha test of a cut-out as the scene shader makes it (`alphaTestPasses`): the texel's alpha byte is one in 255, the game's alpha one in 128 (rounded), and the test is of that.
struct CutOut {
  Compare compare = Compare::Greater;
  std::uint8_t reference = 0;
  bool passes(std::uint32_t alphaByte) const {
    const auto a = static_cast<std::uint32_t>(static_cast<float>(alphaByte) / 255.0f * 128.0f + 0.5f);
    return compare == Compare::Greater ? a > reference : a >= reference;
  }
};

// The test each texture is cut out by: of the materials that read the texture's alpha under a Greater or GreaterEqual test (what the fences, trees and crowds have), the strictest one (the highest reference: a
// Greater r is a GreaterEqual r + 1), so that the coverage kept is the one every tested reader keeps at least. The other tests (never, always, the less-than forms) are no cut-out a distance could thin out.
// What this does not see: a blended reader of the texture with no alpha test shows the scaled alpha too (a haze a little denser in the coarse levels, never in the first), and the vertex's alpha is taken
// to be one (the pass has the texture alone: a lamp's or a fade's vertex alpha moves where the test is crossed, not the texture's coverage).
std::vector<std::optional<CutOut>> cutOutsOf(const Scene& scene) {
  std::vector<std::optional<CutOut>> out(scene.textures.size());
  const auto threshold = [](const CutOut& c) { return static_cast<int>(c.reference) + (c.compare == Compare::Greater ? 1 : 0); };
  for (const Material& m : scene.materials) {
    if (m.texture == kNoTexture || static_cast<std::size_t>(m.texture) >= out.size()) continue;
    std::optional<CutOut>& slot = out[static_cast<std::size_t>(m.texture)];
    const AlphaTestState& test = m.state.output.alphaTest;
    if (!(test.enabled && m.state.shade.textureAlpha && (test.compare == Compare::Greater || test.compare == Compare::GreaterEqual))) continue;
    const CutOut found{test.compare, test.reference};
    if (!slot || threshold(found) > threshold(*slot)) slot = found;
  }
  return out;
}

std::size_t passingTexels(const SceneTextureLevel& level, const CutOut& test) {
  std::array<bool, 256> passes{};
  for (std::uint32_t a = 0; a < 256; ++a) passes[a] = test.passes(a);
  return static_cast<std::size_t>(std::count_if(level.texels.begin(), level.texels.end(), [&](std::uint32_t t) { return passes[t >> 24]; }));
}

// Scales the alpha of `level` up (never down) so that as many of its texels pass `test` as the finest level's fraction says (`target`, of this level's texels, at least one when the finest level has any): a box filter turns
// a thin cut-out's alpha down to a haze below the test, and the far fence would vanish. The alpha is held at `ceiling` (the finest level's largest) so that the bounds the pipelines take from the finest level stay true.
void keepCoverage(SceneTextureLevel& level, const CutOut& test, std::size_t target, std::uint32_t ceiling) {
  std::array<std::size_t, 256> histogram{};
  for (const std::uint32_t t : level.texels) ++histogram[t >> 24];
  const auto scaled = [&](std::uint32_t a, float s) { return std::min(ceiling, static_cast<std::uint32_t>(static_cast<float>(a) * s + 0.5f)); };
  const auto count = [&](float s) {
    std::size_t n = 0;
    for (std::uint32_t a = 0; a < 256; ++a) {
      if (test.passes(scaled(a, s))) n += histogram[a];
    }
    return n;
  };
  if (count(1.0f) >= target) return;
  constexpr float kMostScale = 64.0f;
  float low = 1.0f, high = kMostScale;   // (`low` fails the target, `high` is the largest scale tried)
  if (count(high) >= target) {
    for (int step = 0; step < 24; ++step) {
      const float mid = 0.5f * (low + high);
      (count(mid) >= target ? high : low) = mid;
    }
  }
  std::array<std::uint8_t, 256> table{};
  for (std::uint32_t a = 0; a < 256; ++a) table[a] = static_cast<std::uint8_t>(scaled(a, high));
  for (std::uint32_t& t : level.texels) t = (t & 0x00FFFFFFu) | (std::uint32_t{table[t >> 24]} << 24);
}

// The rest of the chain of one texture, down to one texel. `cutOut`: the test whose coverage the new levels keep.
std::uint64_t extend(SceneTexture& texture, const std::optional<CutOut>& cutOut) {
  const std::size_t before = texture.levels.size();
  const std::size_t finestTexels = texture.levels[0].texels.size();
  std::size_t finestPassing = 0;
  std::uint32_t ceiling = 0;
  if (cutOut) {
    finestPassing = passingTexels(texture.levels[0], *cutOut);
    for (const std::uint32_t t : texture.levels[0].texels) ceiling = std::max(ceiling, t >> 24);
  }
  SceneTextureLevel raw = texture.levels.back();   // (the box filter reads the unscaled level above: the coverage is not compounded from level to level)
  while (raw.width > 1 || raw.height > 1) {
    raw = halve(raw);
    SceneTextureLevel level = raw;
    if (cutOut && finestPassing != 0) {
      const std::size_t target = (finestPassing * level.texels.size() + finestTexels - 1) / finestTexels;
      keepCoverage(level, *cutOut, target, ceiling);
    }
    texture.levels.push_back(std::move(level));
  }
  std::uint64_t bytes = 0;
  for (std::size_t l = before; l < texture.levels.size(); ++l) bytes += texture.levels[l].texels.size() * 4;
  return bytes;
}

bool plainWrap(Wrap wrap) { return wrap == Wrap::Repeat || wrap == Wrap::Clamp; }

}  // namespace

std::uint64_t extendTextureMips(Scene& scene) {
  std::vector<SceneTexture*> todo;
  for (SceneTexture& texture : scene.textures) {
    if (holdsPictures(texture) && !reachesOneTexel(texture)) todo.push_back(&texture);
  }
  if (todo.empty()) return 0;
  const std::vector<std::optional<CutOut>> cutOuts = cutOutsOf(scene);
  const SceneTexture* const first = scene.textures.data();
  const unsigned workers = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
  std::atomic<std::size_t> next{0};
  std::vector<std::future<std::uint64_t>> jobs;
  for (unsigned w = 0; w < workers; ++w) {
    jobs.push_back(std::async(std::launch::async, [&] {
      std::uint64_t bytes = 0;
      for (std::size_t i = next++; i < todo.size(); i = next++) bytes += extend(*todo[i], cutOuts[static_cast<std::size_t>(todo[i] - first)]);
      return bytes;
    }));
  }
  std::uint64_t added = 0;
  for (auto& job : jobs) added += job.get();
  return added;
}

TextureFilteringStats enableAnisotropicFiltering(Scene& scene) {
  TextureFilteringStats stats;
  // A menus' scene keeps the game's own look for the art it draws that is not a car or a model part: the floor's tiles and the platform's glow (TEX1 nearest by the game, `scene_menu_floor.cpp`) and the turntable sweep's overlay.
  std::vector<bool> keepsTheGame(scene.materials.size(), false);
  const auto keep = [&](bool present, MaterialId id) {
    if (present && static_cast<std::size_t>(id) < keepsTheGame.size()) keepsTheGame[static_cast<std::size_t>(id)] = true;
  };
  keep(scene.menus.floor.present, scene.menus.floor.material);
  keep(scene.menus.floor.present && scene.menus.floor.hasPlatform, scene.menus.floor.platform);
  keep(scene.menus.sweep.present, scene.menus.sweep.material);
  for (std::size_t i = 0; i < scene.materials.size(); ++i) {
    Material& m = scene.materials[i];
    if (m.texture == kNoTexture) continue;
    if (keepsTheGame[i]) continue;
    ++stats.textured;
    if (static_cast<std::size_t>(m.texture) >= scene.textures.size() || !holdsPictures(scene.textures[static_cast<std::size_t>(m.texture)])) continue;
    if (!plainWrap(m.wrapU) || !plainWrap(m.wrapV)) {   // the region modes are the game's own arithmetic on the texel number: the sampler cannot read them
      ++stats.regionWraps;
      continue;
    }
    m.aniso = true;
    m.maxMipLevel = static_cast<std::uint8_t>(std::min<std::size_t>(scene.textures[static_cast<std::size_t>(m.texture)].levels.size() - 1, 255));
    ++stats.anisotropic;
    if (m.magnify != Filter::Linear && m.minify != Filter::Linear) ++stats.pointFiltered;
    if (m.mipmapped) ++stats.mipmapped;
    if (m.state.output.alphaTest.enabled) ++stats.alphaTested;
  }
  return stats;
}

TextureFilteringStats prepareTextureFiltering(Scene& scene) {
  const std::uint64_t added = extendTextureMips(scene);
  TextureFilteringStats stats = enableAnisotropicFiltering(scene);
  stats.mipBytes = added;
  return stats;
}

}  // namespace kamata::render
