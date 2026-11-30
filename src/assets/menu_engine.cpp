#include "assets/menu_engine.h"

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

constexpr std::uint32_t kSections = 2;
constexpr std::size_t kHeaderWords = 4;

template <class T>
core::Outcome<T> failure(const std::string& why) {
  return core::Outcome<T>::failure("a menu model: " + why);
}

// The lift both layouts share: the part set at `setAt` of `view` (its offsets are the view's), its pictures from `chain`.
core::Outcome<RenderMenuModel> liftModel(const geo::FileView& view, std::uint32_t setAt, std::span<const std::uint8_t> chain, unsigned threads) {
  using Result = core::Outcome<RenderMenuModel>;
  auto parts = geo::liftPartSet(view, setAt);
  if (!parts.ok()) return failure<RenderMenuModel>("the part set: " + parts.error);
  RenderMenuModel engine;
  geo::CourseProps props;   // (the texture machinery reads a part list as a props file's)
  props.parts = std::move(parts.value);
  for (const geo::CarPart& part : props.parts) {
    for (const geo::CarRange& range : part.mesh.ranges) {
      if (geo::takesTableColour(range.blockType)) return failure<RenderMenuModel>("a block of type " + std::to_string(range.blockType) + ", which takes a car's table colour");
    }
  }
  auto requests = geo::coursePropsTextureRequests(props);
  if (!requests.ok()) return failure<RenderMenuModel>(requests.error);
  if (requests.value.requests.empty()) {
    engine.parts = std::move(props.parts);
    return Result::success(std::move(engine));
  }
  auto uses = geo::coursePropsTextureCoverage(props);
  if (!uses.ok()) return failure<RenderMenuModel>(uses.error);
  if (uses.value.empty()) return failure<RenderMenuModel>("no texture use for the requested keys");
  const auto box = sampledRectangle(uses.value);
  if (!box.ok()) return failure<RenderMenuModel>(box.error);
  const std::span<const std::uint8_t> chains[] = {chain};
  const auto memory = composeCourseMemory(chains, 0, DirectCodes::Either);
  if (!memory.ok()) return failure<RenderMenuModel>("the texture chain: " + memory.error);
  const auto textures = readCourseTextures(memory.value, requests.value.requests, threads);
  if (!textures.ok()) return failure<RenderMenuModel>("the textures: " + textures.error);
  for (std::size_t i = 0; i < textures.value.size(); ++i) engine.textures.add(textures.value.keys()[i], croppedPicture(textures.value.textures()[i].levels[0], box.value));
  moveTextureCoordinates(props.parts, uses.value[0].width, uses.value[0].height, box.value);
  engine.parts = std::move(props.parts);
  return Result::success(std::move(engine));
}

}  // namespace

core::Outcome<RenderMenuModel> liftMenuEngine(std::span<const std::uint8_t> file, unsigned threads) {
  const geo::FileView view = geo::FileView::stored(file);
  geo::FileReader reader(view);
  const std::uint32_t sections = reader.u32(0), setAt = reader.u32(4), chainAt = reader.u32(8), end = reader.u32(12);
  if (!reader.ok()) return failure<RenderMenuModel>(reader.error());
  if (sections != kSections || setAt < kHeaderWords * 4 || setAt >= chainAt || chainAt >= end || end != file.size()) {
    return failure<RenderMenuModel>("the header (" + std::to_string(sections) + " sections, set at " + std::to_string(setAt) + ", chain at " + std::to_string(chainAt) + ", end " + std::to_string(end) + ") is not the family's");
  }
  return liftModel(view, setAt, file.subspan(chainAt, end - chainAt), threads);
}

core::Outcome<RenderMenuModel> liftMenuModel(std::span<const std::uint8_t> partSet, std::span<const std::uint8_t> chain, unsigned threads) {
  if (chain.empty()) return failure<RenderMenuModel>("the texture chain's entry is empty");
  return liftModel(geo::FileView::stored(partSet), 0, chain, threads);
}

core::Outcome<RenderMenuModel> readMenuModel(GameFiles& game, std::uint32_t first, unsigned threads) {
  const auto set = game.archive().readUnpacked(first);
  if (!set.ok()) return failure<RenderMenuModel>("the part set entry " + std::to_string(first) + ": " + set.error);
  const auto chain = game.archive().readUnpacked(first + 1);
  if (!chain.ok()) return failure<RenderMenuModel>("the texture chain entry " + std::to_string(first + 1) + ": " + chain.error);
  auto model = liftMenuModel(set.value, chain.value, threads);
  if (!model.ok()) return failure<RenderMenuModel>(model.error + " (entries " + std::to_string(first) + " and " + std::to_string(first + 1) + ")");
  return model;
}

}  // namespace kamata::assets
