// Which part a prop placement draws (src/render/frontend/prop_parts.h, the rule of the game's `0x221550`) and the draws of the props pass (src/render/frontend/prop_draws.cpp). Disc-free: the scene
// is made here. What each check protects is stated at it.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "assets/render_assets.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/prop_parts.h"

using namespace kamata::render;
namespace view = kamata::view;

namespace {

view::PropFacts state(std::int32_t red, std::int32_t green, std::int32_t yellow, std::int32_t message, std::int32_t sign, bool reverse) {
  view::PropFacts props;
  props.redFade = red;
  props.greenFade = green;
  props.yellowFade = yellow;
  props.message = message;
  props.sign = sign;
  props.reverse = reverse;
  return props;
}

// A scene of two parts (a lamp of table type 10 and a plain one) and three places.
Scene sceneOfProps() {
  Scene scene;
  scene.materials.resize(2);
  scene.materials[1].texture = TextureId{0};   // the lamp is textured: its tint is in units of 128
  MeshDraws lamp;
  lamp.mesh = MeshId{0};
  lamp.items.push_back({0, 6, MaterialId{1}, view::kFirstTableType});
  MeshDraws plain;
  plain.mesh = MeshId{1};
  plain.items.push_back({0, 3, MaterialId{0}, 0});
  scene.props.parts = {plain, plain, plain, plain, plain, plain, plain, plain, lamp};   // part 8 is the lamp
  const kamata::core::Mat4 pose = kamata::core::identity();
  scene.props.places = {{1, pose}, {7, pose}, {2, pose}};
  return scene;
}

// A course whose props file holds `parts` parts of one untextured triangle each, with these placements.
kamata::assets::RenderCourse courseOfProps(std::size_t parts, std::vector<kamata::assets::PropPlacement> placements) {
  kamata::assets::RenderCourse course;
  for (std::size_t i = 0; i < parts; ++i) {
    kamata::assets::geometry::CarPart part;
    part.mesh.vertices.resize(3);
    part.mesh.indices = {0, 1, 2};
    kamata::assets::geometry::CarRange range;
    range.draw.firstIndex = 0;
    range.draw.indexCount = 3;
    range.blockType = 1;
    part.mesh.ranges.push_back(range);
    course.props.parts.push_back(part);
  }
  course.propPlacements = std::move(placements);
  return course;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPropPartsUnit() {
  // The lamps draw while their fade is not 0: the original's gate is `if (fade != 0)`, and a fade the record clamps to 0x10 never reaches 0 once the signal has run.
  CHECK(propPartOf(1, state(0x80, 0x10, 0, -1, -1, false)) == 1u);
  CHECK(propPartOf(1, state(0, 0x10, 0, -1, -1, false)) == std::nullopt);
  CHECK(propPartOf(0, state(0x80, 0, 0, -1, -1, false)) == std::nullopt);
  CHECK(propPartOf(5, state(0, 0x10, 0, -1, -1, false)) == 5u);
  CHECK(propPartOf(4, state(0x80, 0x10, 0, -1, -1, false)) == std::nullopt);   // the yellow lamps are out until the signal blinks
  CHECK(propPartOf(4, state(0, 0x10, 0x40, -1, -1, false)) == 4u);
  CHECK(propPartOf(3, state(0x30, 0, 0, -1, -1, false)) == 3u);   // 1, 3 and 6 go with the red fade, 0, 2 and 5 with the green

  // The board and the sign (7, 0xC) draw the part their id names while the direction word is zero; with no id they draw nothing; with the word set the other records (0x14, 0x15) do.
  CHECK(propPartOf(7, state(0, 0, 0, 8, -1, false)) == 8u);
  CHECK(propPartOf(7, state(0, 0, 0, -1, -1, false)) == std::nullopt);
  CHECK(propPartOf(0xC, state(0, 0, 0, -1, 0x10, false)) == 0x10u);
  CHECK(propPartOf(7, state(0, 0, 0, 8, -1, true)) == std::nullopt);
  CHECK(propPartOf(0x14, state(0, 0, 0, 9, -1, true)) == 9u);
  CHECK(propPartOf(0x14, state(0, 0, 0, 9, -1, false)) == std::nullopt);
  CHECK(propPartOf(0x15, state(0, 0, 0, -1, 0x12, true)) == 0x12u);
  CHECK(propPartOf(0x15, state(0, 0, 0, -1, -1, true)) == std::nullopt);

  // A kind the game's draw handles as the part it drew last is not a placement kind (the loader refuses it), and draws nothing.
  CHECK(isPlacementKind(0) && isPlacementKind(7) && isPlacementKind(0xC) && isPlacementKind(0x14) && isPlacementKind(0x15));
  CHECK(!isPlacementKind(8) && !isPlacementKind(0xB) && !isPlacementKind(0xD) && !isPlacementKind(0x13) && !isPlacementKind(0x16));
  CHECK(propPartOf(8, state(0x80, 0x80, 0x80, 8, 0xC, false)) == std::nullopt);

  // The props pass: the places that draw something, in order, each with its own transform and the one constants entry; the lamp's tint is the fade in the shader's unit.
  const Scene scene = sceneOfProps();
  CommandStream stream;
  stream.frame.lightCount = 1;
  detail::addPropDraws(stream, scene, state(0x40, 0x10, 0, 8, -1, false));   // kind 1 (red lamp, part 1: plain), kind 7 (message 8: the lamp part), kind 2 (green, part 2: plain)
  const auto& draws = stream.draws[static_cast<std::size_t>(PassKind::Props)];
  CHECK(draws.size() == 3);
  CHECK(stream.constants.size() == 1 && stream.constants[0].lightCount == 1);
  CHECK(stream.transforms.size() == 3);
  if (draws.size() == 3) {
    CHECK(draws[0].indexCount == 3 && draws[1].indexCount == 6 && draws[2].indexCount == 3);
    CHECK(draws[1].tint.x == 64.0f / 128.0f && draws[1].tint.y == draws[1].tint.x && draws[1].tint.w == 1.0f);   // table type 10 takes the red fade, 0x40 of 0x80
    CHECK(draws[0].tint.x == 1.0f && draws[0].constants == 0 && draws[1].transform == 1);
  }
  CommandStream none;
  detail::addPropDraws(none, scene, state(0, 0, 0, -1, -1, true));   // a course running in reverse with no lamp lit and no id: nothing is drawn, but the constants are made once for the pass
  CHECK(none.draws[static_cast<std::size_t>(PassKind::Props)].empty());

  // The load: every part is a mesh and its draws, each placement a matrix (the identity turned about y by the yaw, the place in row 3), and what the draw cannot handle is refused.
  {
    namespace detail = kamata::render::detail;
    const detail::TextureTable textures;
    kamata::assets::PropPlacement lamp;
    lamp.kind = 1;
    lamp.yaw = 0.0f;
    lamp.position[0] = 10.0f;
    lamp.position[1] = -20.0f;
    lamp.position[2] = 30.0f;
    detail::SceneBuilder builder;
    const auto made = detail::addProps(builder, courseOfProps(kLastPropPart + 1, {lamp}), textures);
    CHECK(made.ok());
    const SceneProps& props = builder.scene().props;
    CHECK(props.parts.size() == kLastPropPart + 1 && props.places.size() == 1);
    if (props.places.size() == 1) {
      const kamata::core::Mat4& pose = props.places[0].pose;
      CHECK(props.places[0].kind == 1 && pose.row[0].x == 1.0f && pose.row[1].y == 1.0f && pose.row[2].z == 1.0f);
      CHECK(pose.row[3].x == 10.0f && pose.row[3].y == -20.0f && pose.row[3].z == 30.0f && pose.row[3].w == 1.0f);
    }
    kamata::assets::PropPlacement odd = lamp;
    odd.kind = 8;   // the draw's default case: refused
    detail::SceneBuilder refusedKind;
    CHECK(!detail::addProps(refusedKind, courseOfProps(kLastPropPart + 1, {odd}), textures).ok());
    detail::SceneBuilder fewParts;
    CHECK(!detail::addProps(fewParts, courseOfProps(kLastPropPart, {lamp}), textures).ok());   // a sign can name the part kLastPropPart
  }

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("prop parts: ok\n");
  return 0;
}
