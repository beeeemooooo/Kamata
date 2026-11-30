#pragma once
// The car select's additions to the kit (U1b car select part 2, docs/status/k8/requests/u1b-car-scene.md): the scene requests of the screen's 3D parts, the pulse fade `0x259FB8` and the colour fill `0x21E968`.
// Free functions over `MenuKit&` in `kit::ext::car`, added to the build by the screen's own CMakeLists.txt. The 3D parts are requests only: the screen never draws them (K6 builds them from the words).
#include <cstdint>
#include <cstring>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::car {

// The requests' kinds are the registry's (view/menu_scene_kinds.h, K8 R1), which also names each kind's words: the camera of the list (`0x266F40`), one floor tile (`0x258CD8`), the platform under a car
// (`0x2669F0`, colour 0x75), a list car and its reflection (`0x201540` on the car object `0x1DB2AB0 + place * 0xEE0`; `0x266730` mirrors), the car of the colour and the gearbox choice (`0x266810`, `0x266E00`)
// and the engine page's car (`0x268BD8`).
inline constexpr std::uint16_t kSceneCamera = view::kindOf(view::MenuSceneKind::CarCamera);
inline constexpr std::uint16_t kSceneFloorTile = view::kindOf(view::MenuSceneKind::CarFloorTile);
inline constexpr std::uint16_t kScenePlatform = view::kindOf(view::MenuSceneKind::CarPlatform);
inline constexpr std::uint16_t kSceneListCar = view::kindOf(view::MenuSceneKind::CarListCar);
inline constexpr std::uint16_t kSceneListSet = view::kindOf(view::MenuSceneKind::CarListSet);
inline constexpr std::uint16_t kSceneChoiceCar = view::kindOf(view::MenuSceneKind::CarChoiceCar);
inline constexpr std::uint16_t kSceneEngine = view::kindOf(view::MenuSceneKind::CarEngineCar);
inline constexpr std::uint16_t kSceneEngineSet = view::kindOf(view::MenuSceneKind::CarEngineSet);

inline std::uint32_t bits(float value) {
  std::uint32_t v;
  std::memcpy(&v, &value, sizeof v);
  return v;
}
inline float real(std::uint32_t word) {
  float v;
  std::memcpy(&v, &word, sizeof v);
  return v;
}

// `0x21E968(r, g, b, alpha)`: the colour fill the 3D scene starts from (the fade of the list's first 60 ticks). Not logged: a direct packet of kind 0x21E968 with the four values.
void sceneFill(MenuKit& kit, Site site, std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t alpha);

// `0x259FB8`: the flash fill of a choice. `level` and `falling` are the game's words at gp - 0x68D8 and gp - 0x68D4 (kept by the screen). The level rises by 0x20 a call until 0x80, then falls by 0x10 until 0; the
// fill's alpha is the level. Returns true on the call that brings the level back to 0. Makes the two draw-state calls and the fill the game makes.
bool pulseFade(MenuKit& kit, std::int32_t& level, std::uint32_t& falling);

}  // namespace kamata::ui::menu::kit::ext::car
