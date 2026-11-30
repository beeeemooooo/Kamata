#pragma once
// The menus' car scene's floor for one frame (K8 R1 part 2, docs/status/k8/r1.md; K10 car selection): the floor tiles `0x266F40` draws after the cars (`0x258CD8` with mode 1, `0x258640`) and the platform glows it draws
// before them (`0x2669F0`), as the requests of the tick (a place, a fade step), and the cars it draws a second time under the floor, mirrored. The tile's and the platform's triangles are static meshes of the scene
// (`Scene::menus.floor`, made once at load); the frame builder makes one draw of the `MenuFloor` pass for each request, at a transform of its own, and the mirrored cars' draws in the cars' own passes. Plain data.
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "view/view_facts.h"

namespace kamata::render {

// A car of the frame's facts drawn again as its reflection in the floor (`0x266F40` draws the list car, sets the second light set `0x266730` and draws it again through the screen matrix turned by the mirror
// `y' = -y - 1`, `0x2CA250` over an identity with its y scale and y translation -1). The mirror is applied to the car's world matrices; the lighting is the game's (the normals lit by the world's lights before the mirror),
// so `light` is the second set with its directions' y negated: the mirrored normals are lit as the car's own are.
struct MenuMirroredCar {
  std::uint8_t slot = 0;        // the car in the frame's facts (it must be drawn there)
  view::LightFacts light;
};

// The map a menu model's environment pass reads (playtest 4): the engines' (entry 745: the car select's and the garage's engines, the status report's new engine) or the awards' (748: trophies and medals).
enum class MenuModelMap : std::uint8_t { Engine, Award };

// A model of the menus drawn this frame (K8 R1 part 4, playtest 4): the scene's model of that slot (`Scene::menus.models`: an engine or an award), every part at `world` (the game sets one matrix for the whole model,
// `0x266E00`, `0x22A0D0`), lit by `light` as a scenery object is.
struct MenuModelFrame {
  std::uint32_t slot = 0;
  core::Mat4 world;
  view::LightFacts light;
  MenuModelMap map = MenuModelMap::Engine;
};

// One floor tile of the frame (`0x258CD8`'s request): the z of the pose's translation (the pose record's, with the tile's own place added) and the fade step `0x257F00` takes off the alpha of the colour entries it fades.
struct MenuFloorTile {
  float translationZ = 0.0f;
  std::int32_t step = 0;
};

// One platform glow of the frame (`0x2669F0`): the place of its grid's middle (x, z; the height is the mesh's) and the side of one quad.
struct MenuFloorPlatform {
  float x = 0.0f, z = 0.0f, size = 0.0f;
};

// What a frame holds at most (the car select's tiles a tick, the platforms the race's cars give) and so the transforms it needs of the floor: each tile and each platform has one.
inline constexpr std::uint32_t kMaxMenuFloorTiles = 15;
inline constexpr std::uint32_t kMaxMenuFloorPlatforms = view::kMaxCars;

struct MenuFloorFrame {
  std::vector<MenuFloorPlatform> platforms;   // the platform glows, drawn before the tiles in the scene's platform material (`Scene::menus.floor.hasPlatform`)
  std::vector<MenuFloorTile> tiles;           // the floor's tiles in the order the game draws them (the first at the back)
  std::vector<MenuMirroredCar> mirrored;   // the cars drawn again under the floor, in the order of their requests
  std::vector<MenuModelFrame> models;      // the engines and awards the tick draws, in the order of their requests
};

}  // namespace kamata::render
