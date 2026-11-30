#include "commands/frame_source.h"

#include <string>
#include <vector>

#include "load/disc_game.h"
#include "sim/car_build.h"

namespace kamata::tool {

core::Outcome<FrameSource> loadFrameSource(const std::filesystem::path& disc, std::size_t courseIndex, unsigned threads) {
  using Result = core::Outcome<FrameSource>;
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure(game.error);
  const assets::ReleaseInfo& release = game.value->release();
  if (courseIndex >= release.geometry.courseEntries.size()) {
    return Result::failure("course " + std::to_string(courseIndex) + " is not on this release (" + std::to_string(release.geometry.courseEntries.size()) + " courses)");
  }
  // The course's group is its file's place among the groups' files.
  const std::uint32_t entry = release.geometry.courseEntries[courseIndex];
  const std::uint32_t group = (entry - release.entries.courseFileFirst) / release.entries.coursesPerGroup;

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
