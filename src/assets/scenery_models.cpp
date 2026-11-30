#include "assets/scenery_models.h"

#include <algorithm>
#include <string>

#include "assets/geometry/course_props.h"
#include "assets/geometry/course_texture_coverage.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/geometry/file_view.h"
#include "assets/geometry/part_set.h"
#include "assets/scenery_crop.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/course_textures.h"

namespace kamata::assets {
namespace {

namespace geo = assets::geometry;

std::string named(const SceneryTypeRequest& request) { return "scenery type " + std::to_string(request.type); }

template <class T>
core::Outcome<T> failureOf(const SceneryTypeRequest& request, const std::string& why) {
  return core::Outcome<T>::failure(named(request) + ": " + why);
}

// The type's parts as a props file holds them, which is what the texture machinery of the course reads (the requests and the sampled texels).
geo::CourseProps propsOf(const std::vector<geo::CarPart>& set, const SceneryTypeRequest& request) {
  geo::CourseProps props;
  props.parts.assign(set.begin() + request.firstPart, set.begin() + request.firstPart + request.parts);
  return props;
}

// Whether the pack's set has the type's parts and none takes a colour from a table.
core::Status checkParts(const std::vector<geo::CarPart>& set, const SceneryTypeRequest& request) {
  if (request.parts == 0 || std::size_t{request.firstPart} + request.parts > set.size()) {
    return core::failed(named(request) + " draws parts " + std::to_string(request.firstPart) + " to " + std::to_string(request.firstPart + request.parts - 1) + " of a set of " + std::to_string(set.size()));
  }
  for (std::uint32_t i = 0; i < request.parts; ++i) {
    for (const geo::CarRange& range : set[request.firstPart + i].mesh.ranges) {
      if (geo::takesTableColour(range.blockType)) return core::failed(named(request) + " has a block of type " + std::to_string(range.blockType) + ", which takes the car's table colour");
    }
  }
  return core::done();
}

core::Outcome<std::vector<geo::CarPart>> liftParts(const SceneryPack& pack) {
  const auto entry = pack.entry(0);
  if (!entry.ok()) return core::Outcome<std::vector<geo::CarPart>>::failure("the scenery part set: " + entry.error);
  auto parts = geo::liftPartSet(geo::FileView::stored(entry.value), 0);
  if (!parts.ok()) return core::Outcome<std::vector<geo::CarPart>>::failure("the scenery part set: " + parts.error);
  return parts;
}

// The memory a type's chain makes on `fill`.
core::Outcome<gs::ImageMemory> playChain(const SceneryPack& pack, const SceneryTypeRequest& request, std::uint8_t fill) {
  const auto entry = pack.entry(request.textureEntry);
  if (!entry.ok()) return failureOf<gs::ImageMemory>(request, "its texture chain: " + entry.error);
  const std::span<const std::uint8_t> chains[] = {entry.value};
  auto memory = composeCourseMemory(chains, fill, DirectCodes::Either);
  if (!memory.ok()) return failureOf<gs::ImageMemory>(request, "its texture chain (entry " + std::to_string(request.textureEntry) + "): " + memory.error);
  return memory;
}

// What a type's parts ask of the textures: the pictures they name and the texels they sample (the first half of the lift and of the check).
struct TypeNeeds {
  std::vector<geo::TextureRequest> requests;
  std::vector<geo::TextureUse> uses;
};

core::Outcome<TypeNeeds> needsOf(const std::vector<geo::CarPart>& set, const SceneryTypeRequest& request) {
  using Result = core::Outcome<TypeNeeds>;
  if (const core::Status parts = checkParts(set, request); !parts.ok()) return Result::failure(parts.error);
  const geo::CourseProps props = propsOf(set, request);
  auto requests = geo::coursePropsTextureRequests(props);
  if (!requests.ok()) return failureOf<TypeNeeds>(request, requests.error);
  auto uses = geo::coursePropsTextureCoverage(props);
  if (!uses.ok()) return failureOf<TypeNeeds>(request, uses.error);
  return Result::success({std::move(requests.value.requests), std::move(uses.value)});
}

// The type's textures and its parts' coordinates moved into them. A type whose parts are all untextured has no texture and no cut.
core::Status liftType(const SceneryPack& pack, const SceneryTypeRequest& request, unsigned threads, std::vector<geo::CarPart>& set, RenderSceneryType& out) {
  const auto needs = needsOf(set, request);
  if (!needs.ok()) return core::failed(needs.error);
  out = {request.type, request.firstPart, request.parts, request.environment, {}};
  if (needs.value.requests.empty()) return core::done();
  const auto box = sampledRectangle(needs.value.uses);
  if (!box.ok()) return core::failed(named(request) + ": " + box.error);
  const auto memory = playChain(pack, request, 0);
  if (!memory.ok()) return core::failed(memory.error);
  const auto textures = readCourseTextures(memory.value, needs.value.requests, threads);
  if (!textures.ok()) return core::failed(named(request) + ": " + textures.error);
  for (std::size_t i = 0; i < textures.value.size(); ++i) out.textures.add(textures.value.keys()[i], croppedPicture(textures.value.textures()[i].levels[0], box.value));
  // The coordinates of a part are moved once, into the rectangle of the type that draws it: `checkDisjoint` has made sure that no part belongs to two requested types.
  moveTextureCoordinates(std::span<geo::CarPart>(set).subspan(request.firstPart, request.parts), needs.value.uses[0].width, needs.value.uses[0].height, box.value);
  return core::done();
}

core::Status checkAscending(std::span<const SceneryTypeRequest> types) {
  for (std::size_t i = 1; i < types.size(); ++i) {
    if (types[i].type <= types[i - 1].type) return core::failed("the scenery types are not in ascending order (" + std::to_string(types[i - 1].type) + " then " + std::to_string(types[i].type) + ")");
  }
  return core::done();
}

// A part belongs to one type: the coordinates of a part are moved into the rectangle of the type that lifts it, and a second type that moved them again would move them twice (the game's types draw disjoint
// runs of the part set, `sim::kSceneryTypes`).
core::Status checkDisjoint(std::span<const SceneryTypeRequest> types) {
  for (std::size_t i = 0; i < types.size(); ++i) {
    for (std::size_t k = i + 1; k < types.size(); ++k) {
      if (types[i].firstPart < types[k].firstPart + types[k].parts && types[k].firstPart < types[i].firstPart + types[i].parts) {
        return core::failed("the scenery types " + std::to_string(types[i].type) + " and " + std::to_string(types[k].type) + " draw the same part");
      }
    }
  }
  return core::done();
}

}  // namespace

core::Outcome<RenderScenery> liftScenery(const SceneryPack& pack, std::span<const SceneryTypeRequest> types, unsigned threads) {
  using Result = core::Outcome<RenderScenery>;
  if (const core::Status order = checkAscending(types); !order.ok()) return Result::failure(order.error);
  if (const core::Status disjoint = checkDisjoint(types); !disjoint.ok()) return Result::failure(disjoint.error);
  if (types.empty()) return Result::success(RenderScenery{});
  auto set = liftParts(pack);
  if (!set.ok()) return Result::failure(set.error);
  RenderScenery out;
  for (const SceneryTypeRequest& request : types) {
    RenderSceneryType type;
    if (const core::Status lifted = liftType(pack, request, threads, set.value, type); !lifted.ok()) return Result::failure(lifted.error);
    out.types.push_back(std::move(type));
  }
  out.parts = std::move(set.value);
  return Result::success(std::move(out));
}

core::Outcome<std::vector<SceneryTextureCoverage>> checkSceneryTextures(const SceneryPack& pack, std::span<const SceneryTypeRequest> types) {
  using Result = core::Outcome<std::vector<SceneryTextureCoverage>>;
  if (const core::Status order = checkAscending(types); !order.ok()) return Result::failure(order.error);
  auto set = liftParts(pack);
  if (!set.ok()) return Result::failure(set.error);
  std::vector<SceneryTextureCoverage> found;
  for (const SceneryTypeRequest& request : types) {
    const auto needs = needsOf(set.value, request);
    if (!needs.ok()) return Result::failure(needs.error);
    SceneryTextureCoverage coverage;
    coverage.type = request.type;
    coverage.keys = needs.value.requests.size();
    if (!needs.value.requests.empty()) {
      const auto zero = playChain(pack, request, 0x00);
      const auto full = playChain(pack, request, 0xFF);
      if (!zero.ok()) return Result::failure(zero.error);
      if (!full.ok()) return Result::failure(full.error);
      const auto fromZero = readCourseTextures(zero.value, needs.value.requests, 1);
      const auto fromFull = readCourseTextures(full.value, needs.value.requests, 1);
      if (!fromZero.ok()) return failureOf<std::vector<SceneryTextureCoverage>>(request, fromZero.error);
      if (!fromFull.ok()) return failureOf<std::vector<SceneryTextureCoverage>>(request, fromFull.error);
      for (const geo::TextureUse& use : needs.value.uses) {
        const CpuTexture& a = fromZero.value.find(use.key)->levels[0];
        const CpuTexture& b = fromFull.value.find(use.key)->levels[0];
        for (std::uint32_t y = 0; y < use.height; ++y) {
          for (std::uint32_t x = 0; x < use.width; ++x) {
            if (!use.samples(x, y)) continue;
            ++coverage.sampledTexels;
            coverage.unwrittenTexels += a.indices[std::size_t{y} * a.width + x] != b.indices[std::size_t{y} * b.width + x] ? 1 : 0;
          }
        }
        for (std::size_t entry = 0; entry < 16; ++entry) coverage.unwrittenPaletteEntries += a.palette[entry] != b.palette[entry] ? 1 : 0;
      }
    }
    found.push_back(coverage);
  }
  return Result::success(std::move(found));
}

}  // namespace kamata::assets
