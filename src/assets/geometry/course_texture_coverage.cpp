#include "assets/geometry/course_texture_coverage.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <map>
#include <string>

namespace kamata::assets::geometry {
namespace {

struct Box {
  float low[2] = {1e30f, 1e30f};
  float high[2] = {-1e30f, -1e30f};
  void add(float u, float v) {
    low[0] = std::min(low[0], u);
    low[1] = std::min(low[1], v);
    high[0] = std::max(high[0], u);
    high[1] = std::max(high[1], v);
  }
};

constexpr std::uint32_t kLargestAxis = 1024;  // the largest texture a register describes

// The texels of an axis of `size` texels that coordinates from `low` to `high` (over the texture) sample under `mode`.
std::bitset<kLargestAxis> axisTexels(float low, float high, std::uint32_t size, WrapMode mode, std::uint16_t regionMin, std::uint16_t regionMax) {
  // The last texel is the one before the edge the high coordinate reaches (a coordinate of exactly 1.0 ends on the last texel).
  const std::int64_t a = static_cast<std::int64_t>(std::floor(low * static_cast<float>(size)));
  const std::int64_t b = std::max(a, static_cast<std::int64_t>(std::ceil(high * static_cast<float>(size))) - 1);
  const std::int64_t n = size;
  std::bitset<kLargestAxis> texels;
  for (std::int64_t t = a; t <= b && !texels.all() && texels.count() < size; ++t) {
    std::int64_t texel = t;
    switch (mode) {
      case WrapMode::Repeat: texel = ((t % n) + n) % n; break;
      case WrapMode::Clamp: texel = std::clamp<std::int64_t>(t, 0, n - 1); break;
      case WrapMode::RegionClamp: texel = std::clamp<std::int64_t>(t, regionMin, regionMax); break;  // clamps into the region
      case WrapMode::RegionRepeat: texel = (t & regionMin) | regionMax; break;  // the mask keeps some bits of the coordinate, the rest are fixed
    }
    texels.set(static_cast<std::size_t>(std::clamp<std::int64_t>(texel, 0, n - 1)));
  }
  return texels;
}

class Collector {
 public:
  // The draw `m` samples the rectangle of texture coordinates `box`.
  void sample(const Material& m, const Box& box) {
    if (!m.primitive.textured) return;
    if (m.texture == TextureKey{}) return;  // the texture register was written as zero: no picture (some props' blocks), nothing to read
    if (m.sampling.maxMipLevel > 0 && !m.sampling.automaticMipBase && error_.empty()) error_ = "a draw that mipmaps with level addresses of its own";
    TextureUse& use = useOf(m);
    const auto us = axisTexels(box.low[0], box.high[0], use.width, m.wrap.u, m.wrap.minU, m.wrap.maxU);
    const auto vs = axisTexels(box.low[1], box.high[1], use.height, m.wrap.v, m.wrap.minV, m.wrap.maxV);
    std::vector<std::uint32_t> columns;
    for (std::uint32_t x = 0; x < use.width; ++x) {
      if (us.test(x)) columns.push_back(x);
    }
    for (std::uint32_t y = 0; y < use.height; ++y) {
      if (!vs.test(y)) continue;
      for (const std::uint32_t x : columns) {
        const std::uint64_t bit = std::uint64_t{y} * use.width + x;
        use.sampled[bit / 64] |= std::uint64_t{1} << (bit % 64);
      }
    }
    use.extraLevels = std::max(use.extraLevels, m.sampling.maxMipLevel);
  }

  void collect(const PassGeometry& pass) {
    collectMesh(pass.mesh, [](const DrawRange& range) -> const DrawRange& { return range; });
    for (const BillboardBatch& batch : pass.billboards) {
      Box box;
      for (const auto& corner : batch.uv) box.add(corner[0], corner[1]);
      sample(batch.material, box);
    }
    for (const SpriteInstance& sprite : pass.sprites) {
      Box box;
      for (const auto& corner : sprite.uv) box.add(corner[0], corner[1]);
      sample(sprite.material, box);
    }
  }

  void collect(const CarPart& part) {
    collectMesh(part.mesh, [](const CarRange& range) -> const DrawRange& { return range.draw; });
  }

  const std::string& error() const { return error_; }

  std::vector<TextureUse> take() {
    std::vector<TextureUse> out;
    out.reserve(uses_.size());
    for (auto& [key, use] : uses_) out.push_back(std::move(use));
    return out;
  }

 private:
  // The triangles of every textured range of `mesh` (`drawOf` gives a range's draw): each samples the rectangle of its coordinates.
  template <class Vertex, class Range, class DrawOf>
  void collectMesh(const Mesh<Vertex, Range>& mesh, DrawOf drawOf) {
    for (const Range& range : mesh.ranges) {
      const DrawRange& draw = drawOf(range);
      if (!draw.material.primitive.textured) continue;
      for (std::uint32_t i = draw.firstIndex; i + 3 <= draw.firstIndex + draw.indexCount; i += 3) {
        Box box;
        for (std::uint32_t k = 0; k < 3; ++k) {
          const Vertex& v = mesh.vertices[mesh.indices[i + k]];
          box.add(v.uv[0], v.uv[1]);
        }
        sample(draw.material, box);
      }
    }
  }

  TextureUse& useOf(const Material& m) {
    auto [at, inserted] = uses_.try_emplace(m.texture);
    if (inserted) {
      at->second.key = m.texture;
      at->second.width = 1u << m.texture.widthLog2;
      at->second.height = 1u << m.texture.heightLog2;
      at->second.sampled.assign((std::size_t{at->second.width} * at->second.height + 63) / 64, 0);
    }
    return at->second;
  }

  std::map<TextureKey, TextureUse> uses_;
  std::string error_;
};

}  // namespace

core::Outcome<std::vector<TextureUse>> courseTextureCoverage(const CourseGeometry& course) {
  Collector collector;
  for (const CourseBlock& block : course.blocks) {
    for (const PassGeometry& pass : block.passes) collector.collect(pass);
  }
  for (const PassGeometry& pass : course.sky) collector.collect(pass);
  if (!collector.error().empty()) return core::Outcome<std::vector<TextureUse>>::failure("course textures: " + collector.error());
  return core::Outcome<std::vector<TextureUse>>::success(collector.take());
}

core::Outcome<std::vector<TextureUse>> coursePropsTextureCoverage(const CourseProps& props) {
  Collector collector;
  for (const CarPart& part : props.parts) collector.collect(part);
  if (!collector.error().empty()) return core::Outcome<std::vector<TextureUse>>::failure("course props textures: " + collector.error());
  return core::Outcome<std::vector<TextureUse>>::success(collector.take());
}

}  // namespace kamata::assets::geometry
