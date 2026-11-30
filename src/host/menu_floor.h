#pragma once
// The floor of the menus' car scene as the renderer's data (K8 R1 part 2, docs/status/k8/r1.md; K10 car selection): the two tile meshes the car select draws along its list (`0x258CD8` with mode 1: `0x258640`, the 3D draw of a
// glyph, on the menus' second block pack) and the colour table their vertices take their colour from, made once into the static meshes the scene holds (`MenuFloorArt::tileMesh`, `platformGrid`: the tile turned by the
// game's pose, each vertex's colour the table entry it names and whether `0x257F00` fades it). `menuFloorFrame` turns a tick's requests into the frame's (`render::MenuFloorFrame`): the tiles' places and fade steps and the
// platforms' places and sizes, which the frame draws the meshes at. Pure: no GPU, no disc beyond the reader.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/hud/hud_mesh.h"
#include "assets/render_assets.h"
#include "core/outcome.h"
#include "render/frontend/menu_floor_frame.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "view/menu_calls.h"
#include "view/view_facts.h"

namespace kamata::host {

// The tiles the car select draws a tick (the screen's own constant: `ui::menu::select_car::kFloorTilesPerTick`), one request each, the room the frame has for them, and the quads of a platform's side (`0x2669F0`: 8 by 8).
inline constexpr std::uint64_t kMenuFloorTilesPerTick = ui::menu::select_car::kFloorTilesPerTick;
static_assert(kMenuFloorTilesPerTick == render::kMaxMenuFloorTiles, "the frame's room for tiles is the screen's");
inline constexpr int kMenuPlatformQuads = 8;

// The most platforms a frame draws: one for each of the race's cars (the car select's list, the garage's rows); `menuFloorFrame` draws no more.
inline constexpr std::uint64_t kMenuFloorMaxPlatforms = render::kMaxMenuFloorPlatforms;

// The meshes 0 and 1 of the first of the menus' two block packs (`MenuRelease::blockEntries[0]`, the file `0x24C838` state 5 stores as table 1) and the colour table's words (byte 0 red, then green, blue, alpha with 0x80 opaque).
struct MenuFloorArt {
  std::array<assets::HudMesh, 2> tile;
  std::vector<std::uint32_t> colours;
  // What `prepareMenuFloorMeshes` makes of `tile` and `colours`: the tile's triangles in the order they are drawn, and the z of the pose's row 3 before the tile's place is added; and the platform's grid of quads. `menuFloorFrame`
  // reads `tileOriginZ`; the scene's meshes are these (`assets::RenderAssets::menuFloorTile`, `menuPlatformGrid`). An art whose `tile` or `colours` change is prepared again.
  assets::RenderMenuFloorMesh tileMesh;
  assets::RenderMenuFloorMesh platformGrid;
  float tileOriginZ = 0.0f;
  assets::RenderTexture platform;   // the platform glow's 64 by 64 picture (empty when the disc's file does not give it)
  float platformY = 0.0f;           // the height of the platform's quads (the word at gp - 0x7128)
};

// Reads the tile meshes and the platform's picture from the archive; `colours` are the menus' colour table words (`MenuArt::colours`). The platform's picture is the file the car select loads second (the release's `screenLoads[4]`,
// resource 0x2F4): its 64 by 64 four-bit picture and palette lie in the block 0x1A80, where the platform's texture register (`0x2003DA0621411A80`, Fukami's capture of the list) reads them. // A platform file that does not play leaves `platform` empty (logged: the glow is decoration); the platform's height is read from `image`.
core::Outcome<MenuFloorArt> readMenuFloorArt(assets::GameFiles& game, const assets::ExecutableImage& image, std::vector<std::uint32_t> colours);

// Makes `tileMesh`, `tileOriginZ` and `platformGrid` from `art.tile`, `art.colours` and `art.platformY`: each tile corner turned by the tile's pose once, as `core::transform` does it, in the order of its operations, so that a
// tile's world vertices, with the tile's translation added, are the same bits as the ones the whole transform of each tile gave (x and y are the pose's whole, the z its first three terms). `readMenuFloorArt` calls it; call it again
// after changing `tile`, `colours` or `platformY`.
void prepareMenuFloorMeshes(MenuFloorArt& art);

// Fills `out` (cleared first) from the tick's floor tile and platform requests and the list cars' reflection requests (the cars drawn again, lit by `reflectionLight`). Empty when the tick has none. The colour
// entries a tile fades are the ones `0x266F40` fades: 0xC to 0xF and 0x20 to 0x26.
void menuFloorFrame(const MenuFloorArt& art, const view::LightFacts& reflectionLight, const view::MenuCallFrame& frame, render::MenuFloorFrame& out);

}  // namespace kamata::host
