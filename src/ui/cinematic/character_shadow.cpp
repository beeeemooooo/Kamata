#include "ui/cinematic/character_shadow.h"

namespace kamata::ui {

core::Mat4 shadowFlattening(float planeScale, const core::Vec4& light) {
  // The plane's normal is (0, planeScale, 0); the game's expression is kept in its order: `(p1 * x + p2 * y) + p3 * z`, `-1 / d`, and each entry as the factor times the product written there.
  const float p1 = 0.0f, p2 = planeScale, p3 = 0.0f;
  const float d = (p1 * light.x + p2 * light.y) + p3 * light.z;
  const float f = -1.0f / d;
  core::Mat4 m{};
  m.row[0].x = f * (p1 * light.x - d);
  m.row[0].y = f * p1 * light.y;
  m.row[0].z = f * p1 * light.z;
  m.row[0].w = 0.0f;
  m.row[1].x = f * p2 * light.x;
  m.row[1].y = f * (p2 * light.y - d);
  m.row[1].z = f * p2 * light.z;
  m.row[1].w = 0.0f;
  m.row[2].x = f * p3 * light.x;
  m.row[2].y = f * p3 * light.y;
  m.row[2].z = f * (p3 * light.z - d);
  m.row[2].w = 0.0f;
  m.row[3].x = f * -light.x;
  m.row[3].y = f * -light.y;
  m.row[3].z = f * -light.z;
  m.row[3].w = f * -d;
  return m;
}

std::vector<core::Mat4> shadowPositionMatrices(std::span<const core::Mat4> skins, float placementY, const core::Vec4& light, const core::Mat4& view, const core::Mat4& clip) {
  const core::Mat4 flat = shadowFlattening(1.0f / placementY, light);
  std::vector<core::Mat4> out;
  out.reserve(skins.size());
  for (const core::Mat4& skin : skins) out.push_back(core::rotateRows(clip, core::rotateRows(view, core::rotateRows(flat, skin))));
  return out;
}

}  // namespace kamata::ui
