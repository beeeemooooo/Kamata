#pragma once
// The words of a camera state in the order the lockstep tests compare them, with the name of each, as bits (test code only; shared by camera_lockstep and demo_camera_lockstep).
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "core/vec4.h"
#include "sim/camera_state.h"

namespace kamata::v4 {

using core::Vec4;

// The words of a camera state in the order they are compared, with the name of each, as bits.
struct Compared {
  std::vector<std::pair<std::string, std::uint32_t>> words;
};

inline std::uint32_t bitsOf(float f) {
  std::uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

inline void addVec(Compared& c, const std::string& name, const Vec4& v) {
  c.words.push_back({name + ".x", bitsOf(v.x)});
  c.words.push_back({name + ".y", bitsOf(v.y)});
  c.words.push_back({name + ".z", bitsOf(v.z)});
  c.words.push_back({name + ".w", bitsOf(v.w)});
}

inline Compared compared(const kamata::sim::CameraState& s, bool withListener = true) {
  Compared c;
  c.words.push_back({"mode", static_cast<std::uint32_t>(s.mode)});
  c.words.push_back({"viewChanged", s.viewChanged ? 1u : 0u});
  c.words.push_back({"lookingBack", s.lookingBack ? 1u : 0u});
  c.words.push_back({"lookBackPose", s.lookBackPose ? 1u : 0u});
  c.words.push_back({"focal", bitsOf(s.focal)});
  c.words.push_back({"near", bitsOf(s.nearDistance)});
  c.words.push_back({"far", bitsOf(s.farDistance)});
  addVec(c, "angles", s.angles);
  addVec(c, "eye", s.eye);
  for (int row = 0; row < 4; ++row) addVec(c, "worldToView.row" + std::to_string(row), s.worldToView.row[row]);
  if (!withListener) return c;
  addVec(c, "listener.position", s.listener.position);
  addVec(c, "listener.direction", s.listener.direction);
  addVec(c, "listener.velocity", s.listener.velocity);
  return c;
}

}  // namespace kamata::v4
