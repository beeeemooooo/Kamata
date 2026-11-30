// sim::CityCarLight (the cinematic cars' light, D895 and D973): over a made-up straight ring of 128 nodes (10 long, 10 wide) `at` finds the node `locateSegment` finds, puts
// the place as `placeOnSegment` does and lights with `carLight`; a ring the walk cannot serve, or a segment with a zero width, is refused.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "sim/city_car_light.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr std::int32_t kNodes = 128;
constexpr float kLargest = 3.4028235e38f;
const CityLightConstants kConstants{{1.0f, 0.0f}, kLargest};

std::vector<CityNode> ring(std::int32_t count) {
  std::vector<CityNode> nodes;
  for (std::int32_t i = 0; i < count; ++i) {
    nodes.push_back({{10.0f * static_cast<float>(i), 0.0f, 0.0f, 0.0f}, {0, 0, -5}, {0, 0, 5}, 0.0f, 1000, 5.0f, 5.0f});
  }
  return nodes;
}

LightData light() {
  LightData data;
  data.directions.push_back(kamata::core::Mat4{});
  data.colours.push_back(kamata::core::Mat4{});
  data.runsA = {0, static_cast<std::uint8_t>(kNodes)};
  data.runsB = data.runsA;
  for (auto& station : data.stations) station.assign(kNodes / 2, 0x88);
  data.tintScale = {1.0f, 1.0f, 1.0f, 1.0f};
  data.nodeCount = kNodes;
  return data;
}

void testAtEqualsTheKernels() {
  const auto city = CityCarLight::make(ring(kNodes), kConstants);
  CHECK(city.has_value());
  const LightData data = light();
  const std::vector<CityNode> nodes = ring(kNodes);
  const auto reader = [&](std::int32_t i) { return SearchNode{nodes[static_cast<std::size_t>(i)].point, nodes[static_cast<std::size_t>(i)].edgeFirst, nodes[static_cast<std::size_t>(i)].edgeSecond}; };
  for (const float px : {15.0f, 125.0f, 335.0f, 645.0f, 319.0f, 639.0f}) {
    const float x = px * 16.0f, z = 1.0f * 16.0f;   // the game's units: `at` scales by 1/16
    const CityCarLight::Lit lit = city->at(data, x, z);
    const std::int32_t expected = locateSegment(px, 1.0f, kNodes, kLargest, kConstants.locate, reader);
    CHECK(lit.node == expected);
    CHECK(lit.node == static_cast<std::int32_t>(px / 10.0f));   // the straight ring: a point is in segment i when i * 10 <= x <= i * 10 + 10   // 319 and 639 are just behind the start of nodes 32 and 64: the segment before, as D895 had assumed
    const auto place = placeOnSegment(nodes[static_cast<std::size_t>(expected)].point, 0.0f, 1000, 5.0f, 5.0f, {px, 0.0f, 1.0f, 0.0f});
    CHECK(place.has_value());
    CHECK(lit.place.along == place->along && lit.place.across == place->across);
    const CarLight direct = carLight(data, static_cast<std::uint32_t>(expected), place->across, place->along);
    CHECK(lit.light.tint == direct.tint);
  }
}

void testRefusals() {
  CHECK(!CityCarLight::make(ring(kLocateMinNodes - 1), kConstants).has_value());   // as many nodes as the walk has moves: it would ask for nodes before the table
  CHECK(CityCarLight::make(ring(kLocateMinNodes), kConstants).has_value());
  std::vector<CityNode> flat = ring(kNodes);
  flat[7].rightWidth = 0.0f;
  CHECK(!CityCarLight::make(flat, kConstants).has_value());
  std::vector<CityNode> noLength = ring(kNodes);
  noLength[3].lengthWord = 0;
  CHECK(!CityCarLight::make(noLength, kConstants).has_value());
}

}  // namespace

int main() {
  testAtEqualsTheKernels();
  testRefusals();
  if (g_failures != 0) {
    std::printf("%d failures\n", g_failures);
    return 1;
  }
  std::printf("city car light: ok\n");
  return 0;
}
