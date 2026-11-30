#include "commands/frame_census_command.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <tuple>

#include "command.h"
#include "commands/frame_source.h"

namespace kamata::tool {
namespace {

namespace geo = assets::geometry;

// The part of a material that picks a draw state: everything but the texture, its wrap and its sampling.
using StateKey = std::tuple<bool, bool, bool, bool, bool, int, int, int, int, int, int, int, int, bool, bool, bool, int>;

StateKey stateOf(const geo::Material& m) {
  return {m.primitive.gouraud, m.primitive.textured, m.primitive.fogged, m.primitive.blended, m.primitive.antialiased, static_cast<int>(m.blend.a), static_cast<int>(m.blend.b),
          static_cast<int>(m.blend.c), static_cast<int>(m.blend.d), m.blend.fixedAlpha, m.alphaTest.enabled, static_cast<int>(m.alphaTest.function), m.alphaTest.reference,
          m.alphaTest.enabled && m.alphaTest.onFail != geo::AlphaFail::Keep, m.destinationAlpha.enabled, m.depthTest.enabled,
          static_cast<int>(m.depthTest.function) * 8 + static_cast<int>(m.alphaTest.onFail)};
}

struct Box {
  float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
  void grow(const float* p) {
    for (int a = 0; a < 3; ++a) {
      lo[a] = std::min(lo[a], p[a]);
      hi[a] = std::max(hi[a], p[a]);
    }
  }
};

// What the draw states of a course's passes 0 and 1 and its sky are (the pipeline set must cover them), counted over the lifted ranges.
class MaterialCensus {
 public:
  explicit MaterialCensus(const assets::CourseTextures& textures) : textures_(textures) {}

  void note(const geo::Material& m) {
    ++ranges_;
    ++states_[stateOf(m)];
    if (!m.primitive.textured) return;
    if (hasTranslucentTexels(m.texture)) {
      ++translucentRanges_;
      ++translucentByState_[std::to_string(m.primitive.blended) + " blend " + std::to_string(static_cast<int>(m.blend.a)) + std::to_string(static_cast<int>(m.blend.d)) + " atest " +
                            std::to_string(m.alphaTest.enabled) + " ztest " + std::to_string(m.depthTest.enabled)];
    }
    ++wraps_[std::to_string(static_cast<int>(m.wrap.u)) + "," + std::to_string(static_cast<int>(m.wrap.v))];
    ++samplings_[std::string(m.sampling.magnifyLinear ? "magL" : "magN") + " min" + std::to_string(static_cast<int>(m.sampling.minify)) + (m.sampling.lodFromBias ? " fixedLod" : " slopeLod") +
                 " maxMip" + std::to_string(m.sampling.maxMipLevel)];
  }

  void print(std::size_t course, std::size_t blocks) const {
    std::printf("course %zu: %zu blocks, %zu ranges of passes 0 and 1 and the sky\n", course, blocks, ranges_);
    std::printf("state: gouraud textured fogged blended aa | blend a b c d fixedAlpha | atest enabled func ref failsNotKeep | destAlpha | ztest | z*8+onFail : count\n");
    for (const auto& [key, count] : states_) {
      const auto& [g, t, f, b, aa, ba, bb, bc, bd, bfix, ate, atf, atr, atfail, da, zt, zfn] = key;
      std::printf("  %d %d %d %d %d | %d %d %d %d %d | %d %d %d %d | %d | %d | %d : %zu\n", g, t, f, b, aa, ba, bb, bc, bd, bfix, ate, atf, atr, atfail, da, zt, zfn, count);
    }
    std::size_t translucentTextures = 0;
    for (const geo::TextureKey& key : textures_.keys()) translucentTextures += hasTranslucentTexels(key) ? 1 : 0;
    std::printf("textures %zu, with a texel whose alpha is below one: %zu; ranges using one: %zu\n", textures_.size(), translucentTextures, translucentRanges_);
    for (const auto& [name, count] : translucentByState_) std::printf("  translucent texture, primitive blended=%s : %zu\n", name.c_str(), count);
    for (const auto& [name, count] : wraps_) std::printf("wrap u,v %s : %zu\n", name.c_str(), count);
    for (const auto& [name, count] : samplings_) std::printf("sampling %s : %zu\n", name.c_str(), count);
  }

 private:
  // (the first level's, as the census always counted)
  bool hasTranslucentTexels(const geo::TextureKey& key) const {
    const assets::CourseTexture* texture = textures_.find(key);
    return texture != nullptr && !texture->levels.empty() && assets::hasTranslucentTexel(texture->levels[0]);
  }

  const assets::CourseTextures& textures_;
  std::map<StateKey, std::size_t> states_;
  std::map<std::string, std::size_t> wraps_, samplings_, translucentByState_;
  std::size_t ranges_ = 0, translucentRanges_ = 0;
};

void printPasses(const geo::CourseGeometry& course) {
  std::size_t triangles[4] = {}, emptyBlocks[4] = {};
  for (const geo::CourseBlock& block : course.blocks) {
    for (std::size_t pass = 0; pass < 4; ++pass) {
      triangles[pass] += block.passes[pass].mesh.indices.size() / 3;
      emptyBlocks[pass] += block.passes[pass].mesh.indices.empty() ? 1 : 0;
    }
  }
  for (std::size_t pass = 0; pass < 4; ++pass) std::printf("pass %zu: %zu triangles, %zu empty blocks\n", pass, triangles[pass], emptyBlocks[pass]);
}

void printBoxes(const FrameSource& source) {
  Box course;
  for (const geo::CourseBlock& block : source.assets.course.geometry.blocks) {
    for (std::size_t pass = 0; pass < 2; ++pass) {
      for (const geo::CourseVertex& v : block.passes[pass].mesh.vertices) course.grow(v.position);
    }
  }
  std::printf("course vertex box: x %g..%g y %g..%g z %g..%g\n", course.lo[0], course.hi[0], course.lo[1], course.hi[1], course.lo[2], course.hi[2]);
  Box car;
  if (source.assets.carModels.empty()) return;
  for (const geo::CarPart& part : source.assets.carModels.begin()->second.body) {
    for (const geo::CarVertex& v : part.mesh.vertices) car.grow(v.position);
  }
  std::printf("car 0 body box: x %g..%g y %g..%g z %g..%g\n", car.lo[0], car.hi[0], car.lo[1], car.hi[1], car.lo[2], car.hi[2]);
}

void printCars(const FrameSource& source) {
  for (unsigned row = 0; row < geo::kCarLodRows; ++row) {
    std::printf("lod row %u:", row);
    for (unsigned level = 0; level < 8; ++level) std::printf(" %u", source.assets.carLod.rows[row][level]);
    std::printf("\n");
  }
  for (const auto& [m, car] : source.assets.carModels) {
    std::printf("car model %d: body parts %zu wheel parts %zu shadow pieces %zu; body part 0 vertices %zu; wheel part 0 vertices %zu\n", m, car.body.size(), car.wheels.size(),
                car.shadow.size(), car.body.empty() ? 0 : car.body[0].mesh.vertices.size(), car.wheels.empty() ? 0 : car.wheels[0].mesh.vertices.size());
  }
}

}  // namespace

int runFrameCensus(std::span<const std::string_view> args) {
  if (args.empty() || args.size() > 2) {
    std::fprintf(stderr, "usage: kamatatool frame-census <disc: CHD or folder> [course index]\n");
    return kExitError;
  }
  const std::size_t courseIndex = args.size() == 2 ? static_cast<std::size_t>(std::atoi(std::string(args[1]).c_str())) : 0;
  auto source = loadFrameSource(std::string(args[0]), courseIndex, 1);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", source.error.c_str());
    return kExitError;
  }
  const geo::CourseGeometry& course = source.value.assets.course.geometry;
  MaterialCensus census(source.value.assets.courseTextures);
  for (const geo::CourseBlock& block : course.blocks) {
    for (std::size_t pass = 0; pass < 2; ++pass) {
      for (const geo::DrawRange& range : block.passes[pass].mesh.ranges) census.note(range.material);
    }
  }
  for (const geo::PassGeometry& sky : course.sky) {
    for (const geo::DrawRange& range : sky.mesh.ranges) census.note(range.material);
  }
  census.print(courseIndex, course.blocks.size());
  printPasses(course);
  printBoxes(source.value);
  printCars(source.value);
  return kExitOk;
}

}  // namespace kamata::tool
