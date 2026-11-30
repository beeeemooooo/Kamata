#include "host/cinematic_car_light.h"

#include <string>
#include <utility>

#include "load/game_constants_load.h"
#include "load/light_data_load.h"
#include "sim/city_car_light.h"
#include "sim/road_lane.h"

namespace kamata::host {

namespace {

constexpr std::uint32_t kCityCourseKey = 6;   // `0x22A7A0(6)`: the key of the table `0x2F57B0` whose light file the set-up loads

sim::CityNode cityNode(const assets::CourseNode& node, const assets::CourseSegment& segment) {
  const auto offsets = [&](std::size_t corner) {
    const auto& o = node.lanePoints[corner].offset;
    return std::array<std::int32_t, 3>{o[0], o[1], o[2]};
  };
  return {core::Vec4{node.point[0], node.point[1], node.point[2], node.point[3]}, offsets(sim::kFirstLanePoint), offsets(sim::kLastLanePoint), segment.roadAngle, segment.lengthWord, segment.leftWidth, segment.rightWidth};
}

}  // namespace

struct CinematicCarLight::Impl {
  sim::LightData light;
  sim::CityCarLight ring;
};

CinematicCarLight::CinematicCarLight(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
CinematicCarLight::~CinematicCarLight() = default;

core::Outcome<std::unique_ptr<CinematicCarLight>> CinematicCarLight::make(assets::GameFiles& game, const assets::ExecutableImage& image, assets::CourseNodeTable nodes) {
  using Result = core::Outcome<std::unique_ptr<CinematicCarLight>>;
  const assets::ReleaseInfo& release = game.release();
  const auto entry = load::lightEntryOf(release, image, kCityCourseKey);
  if (!entry.ok()) return Result::failure("the cars' light: " + entry.error);
  const auto file = game.archive().readUnpacked(entry.value);
  if (!file.ok()) return Result::failure("the cars' light file: " + file.error);
  auto light = load::loadLightData(file.value, image, release.light);
  if (!light.ok()) return Result::failure("the cars' light: " + light.error);
  if (nodes.nodes.empty() || nodes.segments.size() != nodes.nodes.size()) return Result::failure("the city has " + std::to_string(nodes.nodes.size()) + " nodes and " + std::to_string(nodes.segments.size()) + " segments");
  if (light.value.nodeCount != nodes.nodes.size()) return Result::failure("the light file covers " + std::to_string(light.value.nodeCount) + " nodes and the city has " + std::to_string(nodes.nodes.size()));
  const auto constants = load::loadGameConstants(image, release.loader);
  if (!constants.ok()) return Result::failure("the cars' light: " + constants.error);
  std::vector<sim::CityNode> ring;
  ring.reserve(nodes.nodes.size());
  for (std::size_t i = 0; i < nodes.nodes.size(); ++i) ring.push_back(cityNode(nodes.nodes[i], nodes.segments[i]));
  auto city = sim::CityCarLight::make(std::move(ring), {constants.value.locate, constants.value.playerStep.locateCeiling});
  if (!city) return Result::failure("the city's ring has too few nodes for the search or a segment with a length word or a width of 0");
  auto impl = std::make_unique<Impl>(Impl{std::move(light.value), std::move(*city)});
  return Result::success(std::unique_ptr<CinematicCarLight>(new CinematicCarLight(std::move(impl))));
}

CarLightMatrices CinematicCarLight::at(float x, float z) const {
  const sim::CarLight lit = impl_->ring.at(impl_->light, x, z).light;
  return {lit.directions, lit.colours};
}

}  // namespace kamata::host
