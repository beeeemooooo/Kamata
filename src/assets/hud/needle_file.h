#pragma once
// The needle file of a HUD kind (docs/formats/HUD.md 5): what turns the engine's revs into the angle of the tachometer's pointer, and the pointer itself as a
// mesh of coloured triangle strips; and the hub where the pointer turns, which is not in the file but in the executable, one row per kind.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "assets/hud/hud_files.h"
#include "assets/hud/hud_mesh.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

// The pointer's mesh is a HUD mesh (hud_mesh.h): the vertex's colour index is into the HUD's colour table, the offset for the lit pointer being the draw's.
using HudNeedleVertex = HudMeshVertex;
using HudNeedleStrip = HudMeshStrip;

// The revs-to-angle rule: the angle is `(revs - low) * slope` in radians below `high` (the slope below `low` is its own), and the part of the way above `high`
// goes at a third slope (`needleAngle`, render/hud).
struct HudNeedleRule {
  std::uint16_t low = 0, high = 0;  // the revs where the slopes change
  float slopeBelow = 0.0f;          // radians per rev below `low`
  float slopeMiddle = 0.0f;         // from `low` to `high`
  float slopeAbove = 0.0f;          // above `high`
};

struct HudNeedleFile {
  HudNeedleRule rule;
  std::vector<HudNeedleStrip> strips;
};

// Reads a needle file's unpacked bytes. Fails, saying what is wrong, for a file too short for its header, a pack that is not one (its offsets fall or lie past the file),
// a pack with no mesh, a mesh with no strip or a strip that runs past the mesh. Only the first mesh of the file's pack is read (the game's drawing takes index 0); the
// words no draw reads (0x14, 0x24 to 0x2F, the second halfword of the mesh) are not.
core::Outcome<HudNeedleFile> readHudNeedleFile(std::span<const std::uint8_t> bytes);

// Where the pointer turns, from the executable's table of hubs (the game's loader copies the row over the needle file's own first row): the screen position in the
// 640 x 448 space and the factor that turns the file's sixteenths into pixels. The row's fourth word is read by nothing.
struct HudNeedleHub {
  float x = 0.0f, y = 0.0f, scale = 0.0f;
};

// The hub of the kind `files` describes; refused for a kind that loads a tachometer file, which has no pointer.
core::Outcome<HudNeedleHub> readHudNeedleHub(const ExecutableImage& image, const HudRelease& release, const HudFiles& files);

}  // namespace kamata::assets
