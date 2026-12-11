#include "render/execute/alpha_bounds.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <span>

namespace kamata::render {

namespace {

constexpr double kAnisotropy = 16.0;   // the player's texture filtering's ratio (the device's `anisotropy`, device_support.cpp)

// The texels an axis of a draw reaches, in the whole texture's first-level texels; `whole`: every texel of the axis (not bounded). `repeats`: the read wraps round the axis's ends.
struct AxisReach {
  double lo = 0.0, hi = 0.0;
  bool whole = false;
  bool repeats = false;
};

AxisReach reachOf(Wrap wrap, double lo, double hi, double size, std::uint16_t regionMin, std::uint16_t regionMax) {
  lo *= size;
  hi *= size;
  switch (wrap) {
    case Wrap::Repeat: return {lo, hi, lo < 0.0 || hi > size, true};
    case Wrap::Clamp: return {std::clamp(lo, 0.0, size), std::clamp(hi, 0.0, size), false, false};
    case Wrap::RegionClamp: return {std::clamp(lo, regionMin + 0.5, regionMax + 0.5), std::clamp(hi, regionMin + 0.5, regionMax + 0.5), false, false};   // the shader clamps to the region's texels' centres
    case Wrap::RegionRepeat: break;   // the game's bitwise rule: not bounded here
  }
  return {0.0, 0.0, true, false};
}

// The texels [first, last] of a held level's axis that `reach` reads at level `level`: the bilinear read's two texels with one more each side for the rounding, in the level's own texels, moved from the whole texture's
// to the held rectangle's (`origin`: the crop's corner at this level; `full`: the whole axis at this level; `held`: the texels the level holds). A repeating axis that comes that near an end reads the whole axis.
// `spread`: more texels each side. An anisotropic read (`Material::aniso`) takes its taps along the major axis, up to half the anisotropy (8 texels) either side of the pixel's centre at the level it reads, and the
// corner `origin` is cut short by a level beyond the game's chain (the crop's corner is a multiple of the game's last level, `crop >> level` truncates past it): the held range is widened by both.
void heldRange(const AxisReach& reach, std::uint32_t level, std::uint32_t full, std::uint32_t origin, std::uint32_t held, double spread, std::uint32_t& first, std::uint32_t& last) {
  first = 0;
  last = held - 1;
  if (reach.whole) return;
  const double scale = 1.0 / static_cast<double>(1u << level);
  const double lo = std::floor(reach.lo * scale - 1.5 - spread), hi = std::floor(reach.hi * scale + 1.5 + spread);
  if (reach.repeats && (lo < 0.0 || hi > static_cast<double>(full) - 1.0)) return;
  const double a = std::max(lo - origin, 0.0), b = std::min(hi - origin, static_cast<double>(held) - 1.0);
  if (a > b) return;   // (outside what is held: nothing known, the whole axis)
  first = static_cast<std::uint32_t>(a);
  last = static_cast<std::uint32_t>(b);
}

struct ByteRange {
  std::uint32_t lo = 255, hi = 0;
};

// The range of the alpha bytes (255 is one) of the texels `u` x `v` can reach, over every level the material reads. None for a level that holds no texels.
std::optional<ByteRange> texelAlphaRange(const SceneTexture& texture, const Material& m, const AxisReach& u, const AxisReach& v) {
  if (texture.levels.empty()) return std::nullopt;
  const std::size_t lastLevel = m.mipmapped || m.aniso ? std::min<std::size_t>(m.maxMipLevel, texture.levels.size() - 1) : 0;
  const std::uint32_t fullWidth = texture.crop.cropped() ? texture.crop.fullWidth : texture.levels[0].width, fullHeight = texture.crop.cropped() ? texture.crop.fullHeight : texture.levels[0].height;
  const double spread = m.aniso ? kAnisotropy / 2.0 + 1.0 : 0.0;   // (the taps' reach, and the corner's truncation)
  ByteRange range;
  for (std::size_t l = 0; l <= lastLevel; ++l) {
    const SceneTextureLevel& level = texture.levels[l];
    if (level.width == 0 || level.height == 0 || !holdsLevel(texture.storage, level)) return std::nullopt;   // (a compressed texture's alpha is its plane: exact, so the bounds are the same)
    const auto shift = static_cast<std::uint32_t>(l);
    std::uint32_t x0, x1, y0, y1;
    heldRange(u, shift, std::max(1u, fullWidth >> shift), texture.crop.x >> shift, level.width, spread, x0, x1);
    heldRange(v, shift, std::max(1u, fullHeight >> shift), texture.crop.y >> shift, level.height, spread, y0, y1);
    for (std::uint32_t y = y0; y <= y1; ++y) {
      const std::size_t row = std::size_t{y} * level.width;
      for (std::uint32_t x = x0; x <= x1; ++x) {
        const std::uint32_t alpha = texelAlpha(texture.storage, level, row + x);
        range.lo = std::min(range.lo, alpha);
        range.hi = std::max(range.hi, alpha);
      }
    }
  }
  return range;
}

// The item's vertices: the range of their alphas and the box of their texture coordinates. False for an item with no vertex or an index past the mesh's.
struct VertexFacts {
  float alphaLo = std::numeric_limits<float>::infinity(), alphaHi = -std::numeric_limits<float>::infinity();
  double u0 = std::numeric_limits<double>::infinity(), u1 = -std::numeric_limits<double>::infinity(), v0 = u0, v1 = u1;
};
bool vertexFactsOf(const SceneMesh& mesh, const MeshItem& item, VertexFacts& facts) {
  if (item.indexCount == 0 || item.firstIndex > mesh.indices.size() || item.indexCount > mesh.indices.size() - item.firstIndex) return false;
  for (const std::uint32_t index : std::span<const std::uint32_t>(mesh.indices).subspan(item.firstIndex, item.indexCount)) {
    if (index >= mesh.vertices.size()) return false;
    const SceneVertex& vertex = mesh.vertices[index];
    if (!(std::isfinite(vertex.colour[3]) && std::isfinite(vertex.uv[0]) && std::isfinite(vertex.uv[1]))) return false;
    facts.alphaLo = std::min(facts.alphaLo, vertex.colour[3]);
    facts.alphaHi = std::max(facts.alphaHi, vertex.colour[3]);
    facts.u0 = std::min(facts.u0, double{vertex.uv[0]});
    facts.u1 = std::max(facts.u1, double{vertex.uv[0]});
    facts.v0 = std::min(facts.v0, double{vertex.uv[1]});
    facts.v1 = std::max(facts.v1, double{vertex.uv[1]});
  }
  return true;
}

float saturated(float x) { return std::clamp(x, 0.0f, 1.0f); }

}  // namespace

AlphaBounds itemAlphaBounds(const Scene& scene, const SceneMesh& mesh, const MeshItem& item) {
  if (item.material == kNoMaterial || static_cast<std::size_t>(item.material) >= scene.materials.size()) return {};
  const Material& m = scene.materials[static_cast<std::size_t>(item.material)];
  VertexFacts facts;
  if (!vertexFactsOf(mesh, item, facts)) return {};
  // scene.hlsl, the world's path: an untextured surface and one whose texture's alpha is not read carry the vertex's alpha; a decal the texel's; the others the product, held at one.
  if (m.texture == kNoTexture || !m.state.shade.textureAlpha) return {saturated(facts.alphaLo), saturated(facts.alphaHi)};
  if (static_cast<std::size_t>(m.texture) >= scene.textures.size()) return {};
  const SceneTexture& texture = scene.textures[static_cast<std::size_t>(m.texture)];
  if (texture.levels.empty()) return {};
  const double width = texture.crop.cropped() ? texture.crop.fullWidth : texture.levels[0].width, height = texture.crop.cropped() ? texture.crop.fullHeight : texture.levels[0].height;
  constexpr AxisReach kWholeAxis{0.0, 0.0, true, false};   // a window glass's redraw: its coordinates are shifted each frame (`Draw::uvShift`)
  const std::optional<ByteRange> texels = item.glass ? texelAlphaRange(texture, m, kWholeAxis, kWholeAxis)
                                                     : texelAlphaRange(texture, m, reachOf(m.wrapU, facts.u0, facts.u1, width, m.regionMinU, m.regionMaxU), reachOf(m.wrapV, facts.v0, facts.v1, height, m.regionMinV, m.regionMaxV));
  if (!texels) return {};
  const float lo = static_cast<float>(texels->lo) / 255.0f, hi = static_cast<float>(texels->hi) / 255.0f;
  if (m.state.shade.function == TextureFunction::Decal) return {lo, hi};
  return {saturated(lo * std::max(facts.alphaLo, 0.0f)), saturated(hi * std::max(facts.alphaHi, 0.0f))};
}

}  // namespace kamata::render
