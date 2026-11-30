#include <algorithm>
#include <atomic>
#include <future>
#include <thread>

#include "render/frontend/rt_frame.h"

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

void chain(SceneTexture& texture) {
  while (texture.levels.back().width > 1 || texture.levels.back().height > 1) texture.levels.push_back(halve(texture.levels.back()));
}

}  // namespace

std::uint64_t addReflectionMips(Scene& scene) {
  std::vector<SceneTexture*> todo;
  for (SceneTexture& texture : scene.textures) {
    if (texture.levels.size() == 1 && texture.levels[0].texels.size() == std::size_t{texture.levels[0].width} * texture.levels[0].height && (texture.levels[0].width > 1 || texture.levels[0].height > 1)) todo.push_back(&texture);
  }
  const unsigned workers = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
  std::atomic<std::size_t> next{0};
  std::vector<std::future<std::uint64_t>> jobs;
  for (unsigned w = 0; w < workers; ++w) {
    jobs.push_back(std::async(std::launch::async, [&] {
      std::uint64_t bytes = 0;
      for (std::size_t i = next++; i < todo.size(); i = next++) {
        const std::size_t before = todo[i]->levels.size();
        chain(*todo[i]);
        for (std::size_t l = before; l < todo[i]->levels.size(); ++l) bytes += todo[i]->levels[l].texels.size() * 4;
      }
      return bytes;
    }));
  }
  std::uint64_t added = 0;
  for (auto& job : jobs) added += job.get();
  return added;
}

}  // namespace kamata::render
