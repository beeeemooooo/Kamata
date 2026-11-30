#include "host/light_facts.h"

namespace kamata::host {

view::LightFacts lightFactsOf(const core::Mat4& directions, const core::Mat4& colours) {
  static_assert(view::kMaxLights >= 3, "the original lights a car with three lights");
  view::LightFacts out;
  out.count = 3;
  const auto lane = [](const core::Vec4& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; };
  for (int i = 0; i < 3; ++i) {
    out.directional[static_cast<std::size_t>(i)].direction = {lane(directions.row[0], i), lane(directions.row[1], i), lane(directions.row[2], i), 0.0f};
    const core::Vec4& colour = colours.row[i];
    out.directional[static_cast<std::size_t>(i)].colour = {colour.x, colour.y, colour.z};
  }
  const core::Vec4& ambient = colours.row[3];
  out.ambient = {ambient.x, ambient.y, ambient.z};
  return out;
}

}  // namespace kamata::host
