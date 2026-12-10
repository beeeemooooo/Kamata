// The scene textures' compressed form (render/texture_codec/texture_codec.h): which textures can be compressed, the alpha kept exact in a plane of every level, the blocks decoding to an
// alpha of 1, the colour within BC7's error, the levels of 2 and 1 texels (partial blocks), a chain that is not square, malformed data refused, the crop carried, and the same bytes from
// the same texels.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <utility>
#include <vector>

#include "render/texture_codec/texture_codec.h"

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

std::uint32_t rgba(std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t a) { return r | g << 8 | b << 16 | a << 24; }
int channel(std::uint32_t c, int k) { return static_cast<int>((c >> (8 * k)) & 255u); }

// A `width` x `height` texture with every level down to 1 x 1, each texel made by `make(level, x, y)`.
template <class Make>
SceneTexture texture(std::uint32_t width, std::uint32_t height, Make make) {
  SceneTexture t;
  for (std::uint32_t l = 0;; ++l) {
    SceneTextureLevel level;
    level.width = std::max(1u, width >> l);
    level.height = std::max(1u, height >> l);
    for (std::uint32_t y = 0; y < level.height; ++y)
      for (std::uint32_t x = 0; x < level.width; ++x) level.texels.push_back(make(l, x, y));
    t.levels.push_back(std::move(level));
    if (t.levels.back().width == 1 && t.levels.back().height == 1) break;
  }
  return t;
}

// A painted texture: smooth colours with a few hard edges, its alpha the game's two values (0x80 drawn, 0 cut out) in a pattern.
SceneTexture painted(std::uint32_t size) {
  return texture(size, size, [](std::uint32_t l, std::uint32_t x, std::uint32_t y) {
    const std::uint32_t r = (x * 7 + l * 30) & 255u, g = (y * 5) & 255u, b = ((x ^ y) & 8u) != 0 ? 200u : 40u;
    return rgba(r, g, b, ((x + y + l) % 3 == 0) ? 0u : 0x80u);
  });
}

// The largest difference of a colour channel and of the alpha between two RGBA8 textures of the same levels, and the RGB PSNR over every level.
struct Difference {
  int colour = 0, alpha = 0;
  double psnr = 99.0;
};
Difference compare(const SceneTexture& a, const SceneTexture& b) {
  Difference d;
  double sum = 0, count = 0;
  for (std::size_t l = 0; l < a.levels.size(); ++l)
    for (std::size_t i = 0; i < a.levels[l].texels.size(); ++i) {
      const std::uint32_t p = a.levels[l].texels[i], q = b.levels[l].texels[i];
      for (int k = 0; k < 3; ++k) {
        const int e = std::abs(channel(p, k) - channel(q, k));
        d.colour = std::max(d.colour, e);
        sum += double(e) * e;
        count += 1;
      }
      d.alpha = std::max(d.alpha, std::abs(channel(p, 3) - channel(q, 3)));
    }
  if (sum > 0) d.psnr = 10.0 * std::log10(255.0 * 255.0 * count / sum);
  return d;
}

bool sameShape(const SceneTexture& a, const SceneTexture& b) {
  if (a.levels.size() != b.levels.size()) return false;
  for (std::size_t l = 0; l < a.levels.size(); ++l)
    if (a.levels[l].width != b.levels[l].width || a.levels[l].height != b.levels[l].height || a.levels[l].texels.size() != b.levels[l].texels.size()) return false;
  return true;
}

bool refusesArgument(void (*call)()) {
  try {
    call();
  } catch (const std::invalid_argument&) {
    return true;
  }
  return false;
}

void whichTexturesCanBeCompressed() {
  const auto flat = [](std::uint32_t, std::uint32_t, std::uint32_t) { return rgba(10, 20, 30, 0x80); };
  CHECK(compressible(texture(8, 8, flat)));
  CHECK(compressible(texture(64, 4, flat)));   // a strip: its levels end at 1 x 1 under a block
  CHECK(!compressible(texture(6, 8, flat)));   // a side that is not a multiple of 4: Direct3D 12 refuses the texture
  CHECK(!compressible(texture(2, 8, flat)));
  CHECK(!compressible(SceneTexture{}));
  SceneTexture released = texture(8, 8, flat);
  released.levels[1].texels.clear();           // a level whose texels were given away
  CHECK(!compressible(released));
  SceneTexture uneven = texture(8, 8, flat);
  uneven.levels[1].width = 3;                  // levels that do not halve
  uneven.levels[1].texels.resize(3 * 4);
  CHECK(!compressible(uneven));
  CHECK(!compressible(compressTexture(texture(8, 8, flat))));   // already compressed
  CHECK(refusesArgument([] { (void)compressTexture(texture(6, 8, [](std::uint32_t, std::uint32_t, std::uint32_t) { return 0u; })); }));
}

void planeKeepsEveryAlpha() {
  const SceneTexture t = painted(64);
  const SceneTexture e = compressTexture(t);
  CHECK(e.storage == TextureStorage::Bc7);
  CHECK(wellFormed(e));
  for (std::size_t l = 0; l < e.levels.size(); ++l) {
    CHECK(e.levels[l].texels.empty());
    CHECK(e.levels[l].alpha.size() == t.levels[l].texels.size());
    for (std::size_t i = 0; i < t.levels[l].texels.size(); ++i) CHECK(texelAlpha(e.storage, e.levels[l], i) == texelAlpha(t.storage, t.levels[l], i));
  }
  const SceneTexture d = decompressTexture(e);   // (refuses a block whose alpha is not 255: so the blocks decode to an alpha of exactly 1)
  CHECK(sameShape(t, d));
  const Difference diff = compare(t, d);
  CHECK(diff.alpha == 0);       // every alpha of every level, the 2 x 2 and 1 x 1 levels included
  CHECK(diff.psnr > 35.0);      // the colour: lossy, within BC7's usual error on hard edges
  // Half of RGBA8: a byte of blocks and a byte of plane a texel. Exactly so, but for the 2 x 2 and 1 x 1 levels, each a whole block of 16 bytes for its 4 and 1 texels (11 bytes more).
  std::uint64_t texels = 0;
  for (const SceneTextureLevel& level : t.levels) texels += level.texels.size();
  CHECK(textureBytes(t) == texels * 4);
  CHECK(textureBytes(e) == texels * 2 + (16 - 4) + (16 - 1));
}

void constantAlphaHasItsPlaneToo() {
  const SceneTexture t = texture(16, 16, [](std::uint32_t l, std::uint32_t x, std::uint32_t y) { return rgba(x * 16, y * 16, l * 40, 0x80); });
  const SceneTexture e = compressTexture(t);
  std::uint64_t blocks = 0;
  for (const SceneTextureLevel& level : e.levels) {
    CHECK(level.alpha.size() == std::size_t{level.width} * level.height);
    blocks += level.blocks.size() / 16;
  }
  CHECK(blocks == 16 + 4 + 1 + 1 + 1);   // 16 x 16, 8 x 8, 4 x 4, 2 x 2 and 1 x 1: the last two are one block each
  CHECK(compare(t, decompressTexture(e)).alpha == 0);
}

void notSquareKeepsItsTexels() {
  // 12 x 20: levels 6 x 10 and 3 x 5 have partial blocks in the middle of the chain; a width taken for a height would misplace every texel.
  const SceneTexture t = texture(12, 20, [](std::uint32_t l, std::uint32_t x, std::uint32_t y) { return rgba((x * 20) & 255u, (y * 12) & 255u, l * 50, (x * 7 + y * 3 + l) & 255u); });
  CHECK(compressible(t));
  const SceneTexture d = decompressTexture(compressTexture(t));
  CHECK(sameShape(t, d));
  const Difference diff = compare(t, d);
  CHECK(diff.alpha == 0);
  CHECK(diff.psnr > 30.0);   // a texel placed in the wrong row would be far from its colour
}

void malformedIsRefused() {
  const SceneTexture good = compressTexture(painted(16));
  CHECK(wellFormed(good));
  CHECK(!wellFormed(painted(16)));            // RGBA8
  SceneTexture shortBlocks = good;
  shortBlocks.levels[0].blocks.pop_back();
  SceneTexture shortPlane = good;
  shortPlane.levels[1].alpha.pop_back();
  SceneTexture missingLevel = good;
  missingLevel.levels[2].width = 3;
  SceneTexture empty;
  empty.storage = TextureStorage::Bc7;
  const std::vector<const SceneTexture*> bads{&shortBlocks, &shortPlane, &missingLevel, &empty};
  for (const SceneTexture* bad : bads) {
    CHECK(!wellFormed(*bad));
    bool refused = false;
    try {
      (void)decompressTexture(*bad);
    } catch (const std::invalid_argument&) {
      refused = true;
    }
    CHECK(refused);
  }
}

void flatBlocksAreExact() {
  // Blocks of one colour each (as most of the game's are): BC7 holds a single colour exactly.
  const SceneTexture t = texture(16, 16, [](std::uint32_t, std::uint32_t x, std::uint32_t y) { return rgba(37 * (x / 4), 91, 255 - 50 * (y / 4), 0xFF); });
  CHECK(compare(t, decompressTexture(compressTexture(t))).colour <= 1);
}

void sameTexelsSameBytes() {
  const SceneTexture t = painted(32);
  const SceneTexture a = compressTexture(t), b = compressTexture(t);
  bool same = a.levels.size() == b.levels.size();
  for (std::size_t l = 0; same && l < a.levels.size(); ++l) same = a.levels[l].blocks == b.levels[l].blocks && a.levels[l].alpha == b.levels[l].alpha;
  CHECK(same);
  // Every quality gives the levels' shapes; a quality past the encoder's top is its top.
  const SceneTexture fast = compressTexture(t, {.quality = 0}), past = compressTexture(t, {.quality = 99}), top = compressTexture(t, {.quality = 4});
  CHECK(sameShape(decompressTexture(fast), t));
  CHECK(past.levels[0].blocks == top.levels[0].blocks);
}

void cropIsCarried() {
  SceneTexture t = painted(16);
  t.crop.x = 32;
  t.crop.y = 48;
  t.crop.fullWidth = 256;
  t.crop.fullHeight = 128;
  const SceneTexture e = compressTexture(t);
  CHECK(e.crop == t.crop);
  CHECK(decompressTexture(e).crop == t.crop);
}

}  // namespace

int main() {
  whichTexturesCanBeCompressed();
  planeKeepsEveryAlpha();
  constantAlphaHasItsPlaneToo();
  notSquareKeepsItsTexels();
  malformedIsRefused();
  flatBlocksAreExact();
  sameTexelsSameBytes();
  cropIsCarried();
  if (g_failures != 0) {
    std::printf("texture codec: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("texture codec: all checks passed\n");
  return 0;
}
