#include "render/frontend/detail/scene_parts.h"

#include "render/frontend/pass_behaviour.h"

namespace kamata::render::detail {

namespace {

// The floor tiles' material (`0x258640`, the menus' 3D draw of a glyph or a tile: PRIM 0x24C, a Gouraud triangle strip, no texture, alpha blending on, context 2): the vertex colour is the byte as it is (units of 255) and its
// alpha the table entry's less the tile's step (over 128); ALPHA_2 is `(Cs - Cd) As + Cd` (`0x2581B8(0, 1, 0, 1, 0)`), TEST_2 the race's alpha test (greater than 0x40, a pixel that fails keeps its colour and writes no depth) with the
// depth test greater or equal and written (`0x258080(1, 6, 0x40, 1, 0, 0, 1, 2)`). No fog.
Material menuFloorMaterial() {
  Material m;
  m.texture = kNoTexture;
  OutputState& output = m.state.output;
  output.blend = behaviour::kSourceOver;
  output.alphaTest = behaviour::kRaceTest;
  output.depth = {Compare::GreaterEqual, true};
  output.write = {true, true, false};
  m.state.shade.vertexColour = VertexColourUnit::Over255;
  return m;
}

// The platform glow's material (`0x2669F0`: a textured Gouraud triangle strip, context 2, alpha blending on): the picture's texels modulated by the vertex colour (colour table entry 0x75, over 128), the texture's alpha
// read (TCC 1) and sampled nearest (TEX1_2 is 0, the packet's own write); ALPHA_2 `(Cs - Cd) As + Cd` and the same test and depth state as the tiles (TEST_2 0x5140D: alpha greater than 0x40 with the depth test greater or equal, written).
// The grid's s and t run from 0 to a quarter of the 256 texels' width, so the picture here is the 64 by 64 the glow is, whole. No fog.
Material platformMaterial(TextureId texture) {
  Material m;
  m.texture = texture;
  m.magnify = m.minify = Filter::Nearest;
  m.wrapU = m.wrapV = Wrap::Clamp;
  OutputState& output = m.state.output;
  output.blend = behaviour::kSourceOver;
  output.alphaTest = behaviour::kRaceTest;
  output.depth = {Compare::GreaterEqual, true};
  output.write = {true, true, false};
  m.state.shade.function = TextureFunction::Modulate;
  m.state.shade.textureAlpha = true;
  return m;
}

// A static mesh of the floor as the scene's vertices: a corner the frame fades takes the flag in `colourB.x` and the colour entry's alpha byte in `colourB.y`, which the vertex shader's `MODE_MENU_FLOOR` reads (the step is
// the draw's tint alpha).
SceneMesh toSceneMesh(const assets::RenderMenuFloorMesh& floor) {
  SceneMesh mesh;
  mesh.vertices.reserve(floor.vertices.size());
  for (const assets::RenderMenuFloorVertex& v : floor.vertices) {
    SceneVertex out;
    for (std::size_t k = 0; k < 3; ++k) out.position[k] = v.position[k];
    for (std::size_t k = 0; k < 4; ++k) out.colour[k] = v.colour[k];
    out.uv[0] = v.uv[0];
    out.uv[1] = v.uv[1];
    out.colourB[0] = v.fades ? 1.0f : 0.0f;
    out.colourB[1] = v.alphaByte;
    mesh.vertices.push_back(out);
  }
  mesh.indices = floor.indices;
  return mesh;
}

}  // namespace

void addMenuFloor(SceneBuilder& builder, const assets::RenderAssets& assets) {
  Scene& scene = builder.scene();
  SceneMenuFloor& floor = scene.menus.floor;
  floor.present = true;
  floor.material = builder.addMaterial(menuFloorMaterial());
  if (!assets.menuFloorTile.indices.empty()) {
    floor.tile = builder.addMesh(toSceneMesh(assets.menuFloorTile));
    floor.tileIndexCount = static_cast<std::uint32_t>(assets.menuFloorTile.indices.size());
  }
  if (assets.menuPlatform.levels.empty()) return;
  const auto texture = static_cast<std::uint32_t>(scene.textures.size());
  scene.textures.push_back(toSceneTexture(assets.menuPlatform));
  floor.hasPlatform = true;
  floor.platform = builder.addMaterial(platformMaterial(TextureId{texture}));
  if (assets.menuPlatformGrid.indices.empty()) return;
  floor.platformGrid = builder.addMesh(toSceneMesh(assets.menuPlatformGrid));
  floor.platformIndexCount = static_cast<std::uint32_t>(assets.menuPlatformGrid.indices.size());
}

}  // namespace kamata::render::detail
