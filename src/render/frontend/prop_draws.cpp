#include <cassert>

#include "render/frontend/detail/car_environment.h"
#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/prop_parts.h"

namespace kamata::render::detail {

namespace {

constexpr float kFadeOne = 128.0f;   // the fades and the table's alpha: 0x80 is one

// The three lamps' table colours: the types 10, 11 and 12 take the red, green and yellow fade as a grey (the draw `0x221550` writes them into the colour table `0x1DE6540` as (f, f, f, 0x80)); the
// other table types are not written, and are white here.
float lampLevel(const view::PropFacts& props, std::uint8_t tableType) {
  switch (tableType) {
    case view::kFirstTableType: return static_cast<float>(props.redFade);
    case view::kFirstTableType + 1: return static_cast<float>(props.greenFade);
    case view::kFirstTableType + 2: return static_cast<float>(props.yellowFade);
    default: return kFadeOne;
  }
}

core::Vec4 tintOf(const Scene& scene, const view::PropFacts& props, const MeshItem& item) {
  if (item.tableType == 0) return {1.0f, 1.0f, 1.0f, 1.0f};
  const float unit = tableColourUnit(scene, item);
  const float level = lampLevel(props, item.tableType) / unit;
  return {level, level, level, 1.0f};
}

}  // namespace

void addPropDraws(CommandStream& stream, const Scene& scene, const view::PropFacts& props) {
  if (scene.props.places.empty()) return;
  stream.constants.push_back(frameLitConstants(stream.frame));   // the props are lit as the course is: by the scene's light
  stream.constants.back().padding = kLitPropMark;
  const auto constants = static_cast<std::uint32_t>(stream.constants.size() - 1);
  for (const ScenePropPlace& place : scene.props.places) {
    const std::optional<std::uint32_t> part = propPartOf(place.kind, props);
    if (!part) continue;
    assert(*part < scene.props.parts.size());   // `addProps` checked the file holds every part a placement can name
    stream.transforms.push_back({place.pose, place.pose});
    const auto transform = static_cast<std::uint32_t>(stream.transforms.size() - 1);
    const MeshDraws& draws = scene.props.parts[*part];
    for (const MeshItem& item : draws.items) appendDraw(stream, PassKind::Props, draws, animatedItem(scene, props, item), transform, tintOf(scene, props, item), constants);
  }
}

}  // namespace kamata::render::detail
