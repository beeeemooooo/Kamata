#pragma once
// What lights a car of the opening cinematic (docs/behaviour/cinematic.md 3.8; D895, D973): `0x20DFE8` takes the place of the rig's first bone, scales it by 1/16, finds the segment of the
// city's ring with `0x20ADD0` (`locateSegment`), puts the place across and along that segment (`placeOnSegment`) and the race's light of a car (`carLight`, `0x22AC88`) picks the
// matrices from it. Pure: the ring's nodes come as plain values, the light as `LightData`; where they are read from is the host's.
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "core/vec4.h"
#include "sim/constants/course.h"
#include "sim/draw_select_light.h"
#include "sim/segment.h"
#include "sim/segment_locate.h"

namespace kamata::sim {

// A node of the city's ring with the record of the segment that starts at it.
struct CityNode {
  core::Vec4 point;
  std::array<std::int32_t, 3> edgeFirst, edgeSecond;   // the two outer corners' edge offsets (`SearchNode`)
  float roadAngle = 0.0f;
  std::int32_t lengthWord = 0;
  float leftWidth = 0.0f, rightWidth = 0.0f;
};

// The two words `0x20ADD0` reads besides the ring: the walk's scale and threshold and the search's ceiling (`GameConstants::locate`, `PlayerStepConstants::locateCeiling`).
struct CityLightConstants {
  LocateConstants locate;
  float ceiling = 0.0f;
};

class CityCarLight {
 public:
  // Refuses a ring of no more nodes than the walk's moves (the walk then asks for nodes before the table: segment_locate.h) and a segment with a zero length word or width.
  static std::optional<CityCarLight> make(std::vector<CityNode> nodes, const CityLightConstants& constants) {
    if (static_cast<std::int32_t>(nodes.size()) < kLocateMinNodes) return std::nullopt;
    for (const CityNode& node : nodes) {
      if (node.lengthWord == 0 || node.leftWidth == 0.0f || node.rightWidth == 0.0f) return std::nullopt;
    }
    return CityCarLight(std::move(nodes), constants);
  }

  // The segment's node, the place across and along it and the light, of a car whose world place (the rig's bone 0, in the game's units) is (x, z).
  struct Lit {
    std::int32_t node;
    PlaceOnSegment place;
    CarLight light;
  };
  Lit at(const LightData& light, float x, float z) const {
    constexpr float kPositionScale = 0.0625f;   // `0x20DFE8` scales the place by 1/16 before it looks the node up
    const float px = x * kPositionScale, pz = z * kPositionScale;
    const std::int32_t node = locateSegment(px, pz, static_cast<std::int32_t>(nodes_.size()), constants_.ceiling, constants_.locate, [this](std::int32_t index) { return searchNode(index); });
    const CityNode& at = nodes_[static_cast<std::size_t>(node)];
    const PlaceOnSegment place = *placeOnSegment({at.point.x, at.point.y, at.point.z, 0.0f}, at.roadAngle, at.lengthWord, at.leftWidth, at.rightWidth, {px, 0.0f, pz, 0.0f});
    return {node, place, carLight(light, static_cast<std::uint32_t>(node), place.across, place.along)};
  }

  [[nodiscard]] SearchNode searchNode(std::int32_t index) const {
    const CityNode& node = nodes_[static_cast<std::size_t>(index)];
    return {node.point, node.edgeFirst, node.edgeSecond};
  }

 private:
  CityCarLight(std::vector<CityNode> nodes, const CityLightConstants& constants) : nodes_(std::move(nodes)), constants_(constants) {}

  std::vector<CityNode> nodes_;
  CityLightConstants constants_;
};

}  // namespace kamata::sim
