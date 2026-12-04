#include "commands/frame_source.h"

#include <string>
#include <vector>

#include "load/disc_game.h"
#include "sim/car_build.h"

namespace kamata::tool {

namespace {

// The course's group is its file's place among the groups' files.
core::Outcome<std::uint32_t> courseGroupOf(const assets::ReleaseInfo& release, std::size_t courseIndex) {
  if (courseIndex >= release.geometry.courseEntries.size()) {
    return core::Outcome<std::uint32_t>::failure("course " + std::to_string(courseIndex) + " is not on this release (" + std::to_string(release.geometry.courseEntries.size()) + " courses)");
  }
  const std::uint32_t entry = release.geometry.courseEntries[courseIndex];
  if (entry < release.entries.courseFileFirst) return core::Outcome<std::uint32_t>::failure("course " + std::to_string(courseIndex) + "'s entry lies before the course files");
  return core::Outcome<std::uint32_t>::success((entry - release.entries.courseFileFirst) / release.entries.coursesPerGroup);
}

}  // namespace

core::Outcome<assets::RenderAssets> loadAssetsOfAllModels(const std::filesystem::path& disc, std::size_t courseIndex, unsigned threads, std::int32_t colour, std::uint32_t number) {
  using Result = core::Outcome<assets::RenderAssets>;
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure(game.error);
  const assets::ReleaseInfo& release = game.value->release();
  const auto group = courseGroupOf(release, courseIndex);
  if (!group.ok()) return Result::failure(group.error);
  std::vector<assets::RaceCarRequest> cars(release.geometry.carModels);
  for (std::size_t i = 0; i < cars.size(); ++i) { cars[i].model = static_cast<std::int32_t>(i); cars[i].colour = colour; cars[i].number = number; }
  return game.value->raceRenderAssets(courseIndex, group.value, cars, threads, {});
}

core::Outcome<FrameSource> loadFrameSource(const std::filesystem::path& disc, std::size_t courseIndex, unsigned threads) {
  using Result = core::Outcome<FrameSource>;
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure(game.error);
  const assets::ReleaseInfo& release = game.value->release();
  const auto groupOfCourse = courseGroupOf(release, courseIndex);
  if (!groupOfCourse.ok()) return Result::failure(groupOfCourse.error);
  const std::uint32_t group = groupOfCourse.value;

  std::vector<assets::RaceCarRequest> cars(kFrameCars);
  for (std::int32_t i = 0; i < kFrameCars; ++i) { cars[static_cast<std::size_t>(i)].model = i; cars[static_cast<std::size_t>(i)].number = static_cast<std::uint32_t>(i + 1); }
  auto assets = game.value->raceRenderAssets(courseIndex, group, cars, threads, {});   // (the frame tools draw no scenery)
  if (!assets.ok()) return Result::failure(assets.error);
  FrameSource source{std::move(assets.value), {}};
  for (std::int32_t i = 0; i < kFrameCars; ++i) {
    const auto model = game.value->carModel(i);
    if (!model.ok()) return Result::failure(model.error);
    source.cars[static_cast<std::size_t>(i)].built = sim::buildCarGeometry(model.value, sim::kGameCarBuildConstants, i);
  }
  return Result::success(std::move(source));
}

}  // namespace kamata::tool
